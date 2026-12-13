#!/usr/bin/env python3
"""Per-agent token cost of Claude Code sessions (numbers and tool names only; no transcript text is printed).

  py -3 tools/dev/agent-cost.py [--session ID] [--all] [--json] [--dir PROJECTDIR]

Layout: <dir>/<session>.jsonl is the main session; <dir>/<session>/subagents/agent-<id>.jsonl (+ .meta.json with
agentType, description, model) are its subagents. A resumed agent keeps its file: 'legs' counts its user prompts.
Tokens: in = fresh input, cc = cache creation, cr = cache read, out = output. Streamed messages are deduplicated by id.
'rd' = Read/Grep/Glob calls, 'sh' = Bash/PowerShell calls (agents explore through the shell too);
'eq' = input-equivalent cost in+1.25cc+0.1cr+5out (list-price ratios).
'pre' = Read/Grep/Glob calls (and Bash calls) before the first Edit/Write.
"""
import argparse, glob, json, os, sys
from datetime import datetime

DEF = os.path.expanduser(r"~\.claude\projects\C--Users-elija-source-xc1de-ns2-recomp")
READ = {"Read", "Grep", "Glob"}
EDIT = {"Edit", "Write", "NotebookEdit"}


def ts(s):
    try:
        return datetime.fromisoformat(s.replace("Z", "+00:00")).timestamp()
    except Exception:
        return None


def scan(path, meta):
    msgs, tools, pre, edited, legs = {}, {}, 0, False, 0
    pre_bash = 0
    t0 = t1 = None
    with open(path, encoding="utf8", errors="replace") as f:
        for line in f:
            try:
                d = json.loads(line)
            except Exception:
                continue
            t = ts(d.get("timestamp") or "")
            if t:
                t0 = t if t0 is None else min(t0, t)
                t1 = t if t1 is None else max(t1, t)
            ty = d.get("type")
            m = d.get("message")
            if ty == "user" and isinstance(m, dict) and not d.get("isMeta"):
                c = m.get("content")
                if isinstance(c, str) or (isinstance(c, list) and not any(
                        isinstance(x, dict) and x.get("type") == "tool_result" for x in c)):
                    legs += 1
            if ty != "assistant" or not isinstance(m, dict):
                continue
            mid = m.get("id") or d.get("uuid")
            u = m.get("usage") or {}
            e = msgs.setdefault(mid, {"model": m.get("model"), "u": u})
            if (u.get("output_tokens") or 0) >= (e["u"].get("output_tokens") or 0):
                e["u"] = u
            for c in m.get("content") or []:
                if isinstance(c, dict) and c.get("type") == "tool_use":
                    n = c.get("name", "?")
                    tools[n] = tools.get(n, 0) + 1
                    if not edited:
                        if n in EDIT:
                            edited = True
                        elif n in READ:
                            pre += 1
                        elif n in ("Bash", "PowerShell"):
                            pre_bash += 1
    tot = {"in": 0, "cc": 0, "cr": 0, "out": 0}
    models = {}
    for e in msgs.values():
        u = e["u"]
        tot["in"] += u.get("input_tokens") or 0
        tot["cc"] += u.get("cache_creation_input_tokens") or 0
        tot["cr"] += u.get("cache_read_input_tokens") or 0
        tot["out"] += u.get("output_tokens") or 0
        models[e["model"]] = models.get(e["model"], 0) + 1
    model = max(models, key=models.get) if models else meta.get("model", "?")
    return {"name": meta.get("description") or meta.get("name") or "main", "type": meta.get("agentType", "main"),
            "model": (model or "?").replace("claude-", ""), **tot, "turns": len(msgs), "legs": legs,
            "tools": tools, "tool_calls": sum(tools.values()), "reads": sum(tools.get(x,0) for x in READ), "shell": tools.get("Bash",0)+tools.get("PowerShell",0), "reads_before_edit": pre if edited else None,
            "bash_before_edit": pre_bash if edited else None, "edited": edited,
            "wall_s": int(t1 - t0) if t0 and t1 else 0}


def session(dirp, sid):
    rows = [scan(os.path.join(dirp, sid + ".jsonl"), {})]
    for p in sorted(glob.glob(os.path.join(dirp, sid, "subagents", "agent-*.jsonl"))):
        mp = p[:-6] + ".meta.json"
        meta = json.load(open(mp, encoding="utf8")) if os.path.exists(mp) else {}
        r = scan(p, meta)
        if r["turns"]:
            rows.append(r)
    return rows


def k(n):
    return f"{n/1000:.0f}k" if n >= 1000 else str(n)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--session")
    ap.add_argument("--all", action="store_true")
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--dir", default=DEF)
    a = ap.parse_args()
    mains = sorted(glob.glob(os.path.join(a.dir, "*.jsonl")), key=os.path.getmtime)
    ids = [os.path.basename(p)[:-6] for p in mains]
    if a.session:
        ids = [i for i in ids if i.startswith(a.session)]
    elif not a.all:
        ids = ids[-1:]
    out = {i: session(a.dir, i) for i in ids}
    if a.json:
        json.dump(out, sys.stdout, indent=1)
        return
    for i, rows in out.items():
        print(f"session {i}")
        print(f"{'agent':38.38} {'type':16.16} {'model':11.11} {'in':>5} {'cc':>6} {'cr':>7} {'out':>6} {'cr%':>4} "
              f"{'turn':>4} {'leg':>3} {'tool':>4} {'rd':>3} {'sh':>4} {'pre':>4} {'eq':>6} {'wall':>5}")
        for r in rows:
            allin = r["in"] + r["cc"] + r["cr"]
            pre = "-" if r["reads_before_edit"] is None else str(r["reads_before_edit"])
            print(f"{r['name']:38.38} {r['type']:16.16} {r['model']:11.11} {k(r['in']):>5} {k(r['cc']):>6} "
                  f"{k(r['cr']):>7} {k(r['out']):>6} {100*r['cr']//max(allin,1):>3}% {r['turns']:>4} {r['legs']:>3} "
                  f"{r['tool_calls']:>4} {r['reads']:>3} {r['shell']:>4} {pre:>4} {k(int(r['in']+1.25*r['cc']+.1*r['cr']+5*r['out'])):>6} {r['wall_s']//60:>4}m")
        s = {x: sum(r[x] for r in rows) for x in ("in", "cc", "cr", "out")}
        print(f"TOTAL in {k(s['in'])} cc {k(s['cc'])} cr {k(s['cr'])} out {k(s['out'])}\n")


main()
