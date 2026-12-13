"""uicap.py: is the UI moving at 30 Hz or every frame? Measured from a screen capture (capture.cmd).

  uicap.py cadence <clip.mkv> [--log play-*.log] [--from S] [--to S] [--thr T] [--cells]
      ffmpeg takes |frame - previous frame| and averages it over a 32x18 grid of screen cells, so each captured frame is
      576 numbers: how much each cell changed. Per cell, the frames between two changes are counted (gaps 1/2/3/4/5/6+).
      Something stepped on the game's 30 Hz tick changes every ~4th frame at 116 fps (gaps 3-5); something drawn per frame
      changes every frame (gap 1). The 3D scene behind the UI changes every frame too, so read gaps 3-5: ON should have far
      fewer than OFF. With --log (the play log of the same session) the clip is cut at the F10 toggles ("ui lerp: F10 -> ON")
      and each ON / OFF stretch is reported separately; the clip's start time comes from <clip>.start (written by capture.cmd).
      The dev panel's A/B key (issue 0005) cuts the same way: each "ab: <row> -> <value>" line starts a stretch named after the value.
  uicap.py slowmo <clip.mkv> <out.mp4> --from S --to S [--speed 4]
      The stretch at 1/speed, 1920 wide, with the captured frame number burned in: step through it in a player.
"""
import argparse
import os
import re
import shutil
import subprocess
import sys

# ffmpeg: $FFMPEG, else the one on PATH, else the copy this was written against
FFMPEG = (os.environ.get("FFMPEG") or shutil.which("ffmpeg")
          or r"F:\Downloads\ytp\ffmpeg-n7.0-latest-win64-gpl-7.0\bin\ffmpeg.exe")
GW, GH = 32, 18
CELL = GW * GH


def decode_diffs(clip, t0, t1):
    """Per captured frame: (pts seconds, [576 mean abs diffs of the cells, 0..255 scale])."""
    cmd = [FFMPEG, "-hide_banner", "-nostats", "-loglevel", "info"]
    if t0 is not None:
        cmd += ["-ss", str(t0)]
    if t1 is not None:
        cmd += ["-to", str(t1)]
    cmd += ["-i", clip, "-vf", f"format=gray,tblend=all_mode=difference,scale={GW}:{GH}:flags=area,format=gray16le,showinfo",
            "-fps_mode", "passthrough", "-f", "rawvideo", "-"]
    p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if p.returncode != 0:
        sys.exit("ffmpeg failed:\n" + p.stderr.decode(errors="replace")[-2000:])
    raw = p.stdout
    pts = [float(m) for m in re.findall(rb"pts_time:\s*([0-9.]+)", p.stderr)]
    n = len(raw) // (CELL * 2)
    frames = []
    base = t0 or 0.0
    for i in range(n):
        b = raw[i * CELL * 2:(i + 1) * CELL * 2]
        vals = [(b[2 * k] | (b[2 * k + 1] << 8)) / 257.0 for k in range(CELL)]
        frames.append((base + (pts[i] if i < len(pts) else i / 116.0), vals))
    return frames


def toggles_from_log(log, clip):
    """[(clip seconds, 'ON'/'OFF' or an A/B value)] from the play log's F10 and dev panel "ab:" lines, placed with the log's and the
    clip's start times."""
    m = re.search(r"play-(\d+)\.log$", log)
    start_file = clip + ".start"
    if not m or not os.path.exists(start_file):
        sys.exit("--log needs a play-<unix time>.log and the clip's .start file (capture.cmd writes it)")
    log_t0 = int(m.group(1))
    with open(start_file) as f:
        clip_t0 = float(f.read().strip())
    out = []
    state0 = None
    with open(log, errors="replace") as f:
        for line in f:
            if "ui lerp:" not in line and " ab: " not in line:
                continue
            ts = re.match(r"\[\s*([0-9.]+)", line)
            if not ts:
                continue
            t = log_t0 + float(ts.group(1)) - clip_t0
            ab = re.search(r" ab: .+? -> (\S+)", line)
            if ab:
                out.append((t, ab.group(1)))
                continue
            if "F10 -> ON" in line:
                out.append((t, "ON"))
            elif "F10 -> OFF" in line:
                out.append((t, "OFF"))
            elif "ui lerp: on" in line:
                state0 = (t, "ON")
    if state0:
        out.insert(0, state0)
    return out


def cadence(frames, thr):
    """Gap histogram over all cells, and per cell, for one stretch of frames."""
    hist = [0] * 7          # index 1..6 (6 = 6+)
    per_cell = [[0] * 7 for _ in range(CELL)]
    last = [None] * CELL
    for i, (_, vals) in enumerate(frames):
        for k in range(CELL):
            if vals[k] > thr:
                if last[k] is not None and i - last[k] <= 30:   # longer: separate events, not one animation
                    g = min(i - last[k], 6)
                    hist[g] += 1
                    per_cell[k][g] += 1
                last[k] = i
    return hist, per_cell


def report(name, frames, thr, cells):
    if len(frames) < 2:
        print(f"{name}: too few frames")
        return
    dur = frames[-1][0] - frames[0][0]
    fps = (len(frames) - 1) / dur if dur > 0 else 0
    hist, per_cell = cadence(frames, thr)
    g1, g2, g35, g6 = hist[1], hist[2], hist[3] + hist[4] + hist[5], hist[6]
    tot = g1 + g2 + g35 + g6
    print(f"{name}: {frames[0][0]:.1f}-{frames[-1][0]:.1f} s, {len(frames)} frames, {fps:.0f} captured fps")
    print(f"  cell changes by gap 1/2/3/4/5/6+: {hist[1]}/{hist[2]}/{hist[3]}/{hist[4]}/{hist[5]}/{hist[6]}"
          f"   gaps 3-5 = {100.0 * g35 / tot if tot else 0:.1f}% (30 Hz stepping), gap 1 = {100.0 * g1 / tot if tot else 0:.1f}%")
    stepped = sorted(((sum(c[3:6]), k) for k, c in enumerate(per_cell)), reverse=True)
    top = [(n, k) for n, k in stepped if n >= 5][:12]
    if top:
        print("  most stepped cells (col,row of 32x18: gaps 3-5 / gap 1): " +
              ", ".join(f"({k % GW},{k // GW}) {n}/{per_cell[k][1]}" for n, k in top))
    if cells:
        print("  gaps 3-5 per cell:")
        for r in range(GH):
            print("   " + " ".join(f"{sum(per_cell[r * GW + c][3:6]):3d}" for c in range(GW)))


def main():
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)
    c = sub.add_parser("cadence")
    c.add_argument("clip")
    c.add_argument("--log")
    c.add_argument("--from", dest="t0", type=float)
    c.add_argument("--to", dest="t1", type=float)
    c.add_argument("--thr", type=float, default=0.15, help="mean abs change (0-255) for a cell to count as changed")
    c.add_argument("--cells", action="store_true", help="print the 32x18 map of stepped changes")
    s = sub.add_parser("slowmo")
    s.add_argument("clip")
    s.add_argument("out")
    s.add_argument("--from", dest="t0", type=float, required=True)
    s.add_argument("--to", dest="t1", type=float, required=True)
    s.add_argument("--speed", type=float, default=4.0)
    a = ap.parse_args()

    if a.cmd == "slowmo":
        vf = (f"scale=1920:-2:flags=area,setpts={a.speed}*(PTS-STARTPTS),"
              "drawtext=fontfile='C\\:/Windows/Fonts/arial.ttf':text='%{frame_num}':x=20:y=20:fontsize=40:fontcolor=white:box=1:boxcolor=black")
        cmd = [FFMPEG, "-hide_banner", "-loglevel", "warning", "-y", "-ss", str(a.t0), "-to", str(a.t1), "-i", a.clip,
               "-vf", vf, "-fps_mode", "passthrough", "-an", "-c:v", "hevc_nvenc", "-bf", "0", "-rc", "constqp", "-qp", "20", a.out]
        sys.exit(subprocess.run(cmd).returncode)

    frames = decode_diffs(a.clip, a.t0, a.t1)
    if not a.log:
        report(os.path.basename(a.clip), frames, a.thr, a.cells)
        return
    marks = toggles_from_log(a.log, a.clip)
    if not marks:
        print("no ui lerp lines in the log: whole clip")
        report(os.path.basename(a.clip), frames, a.thr, a.cells)
        return
    print("lerp state changes (clip seconds): " + ", ".join(f"{t:.1f} {s}" for t, s in marks))
    first = {"ON": "OFF", "OFF": "ON"}.get(marks[0][1], "before")
    edges = [(-1e9, first)] + marks + [(1e9, None)]
    for (ta, st), (tb, _) in zip(edges, edges[1:]):
        part = [f for f in frames if ta + 0.3 <= f[0] < tb - 0.3]   # skip the fuzz around each toggle
        if len(part) > 30:
            report(f"lerp {st}" if st in ("ON", "OFF") else f"ab {st}", part, a.thr, a.cells)


if __name__ == "__main__":
    main()
