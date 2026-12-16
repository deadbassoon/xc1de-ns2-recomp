# Animation: poses and the pose blend

Built from: issue 0075 (AArch64 listing of main+0x19b80..0x1b0d0 and the vtables around main+0xb82600, read 2026-12-15),
`docs/plans/xc1de-perf.md` ("The blend bench", the town profiles). Conventions: [README.md](README.md).
Open: who fills a pose's local array (the animation sampler) and who reads the three matrices; slot 2 of the pose vtable
(`main+0x1b0d0`); the class names are guesses; the other members of the blender object around `+0x18`/`+0xf0`.

## Pose object P (0x48 bytes, vtable main+0xb82670)

- Vtable `main+0xb82670` (the two words before it are 0): slot 0 `main+0x19c80` copy P -> x1 (bone records and local array),
  slot 1 `main+0x19e20` blend, slot 2 `main+0x1b0d0` (not read). The blend is reached only through this vtable (no direct
  call in the lift), from `main+0x19b80` (`blr` at `main+0x19c30`). [read] (0075)
- `[P+0x08]` / `[P+0x10]`: begin / end of the bone record array, 0xe0 bytes a bone; the count is `(end - begin) / 0xe0`.
  `[P+0x28]`: the local transform array, 0xa0 bytes a bone (no count of its own: the blend takes the output's count). [read] (0075)
- Local transform record (0xa0) = three TRS transforms and a uniform scale; every vector is a f32 vec3 in a 16-byte slot, every
  quaternion f32 (x, y, z, w):

  | offset | field | offset | field | offset | field |
  |---|---|---|---|---|---|
  | +0x00 | T0 | +0x30 | T1 | +0x60 | T2 |
  | +0x10 | R0 (quat) | +0x40 | R1 | +0x70 | R2 |
  | +0x20 | S0 | +0x50 | S1 | +0x80 | S2 |
  | +0x90 | k (f32) | +0x94..+0x9f | not read | | |

  The copy (slot 0) copies +0x00..+0x93 (the vec3 slots' fourth word too); the blend reads only the fields above. [read] (0075)
- Bone record (0xe0): +0x00..+0x1f not written by the blend; three 4x4 f32 matrices, column major (4 columns of 16 bytes):
  **+0x20 the blended matrix**, +0x60 the matrix of pose B alone, +0xa0 the matrix of pose A alone (A = `this`, see below). [read] (0075)
- Matrix of a local record: **`M = M2 * (D * (M1 * M0))`** (column vectors), `Mi = T(Ti) * (R(Ri) * S(Si))`, `D = diag(k, k, k, 0)`;
  corrected 2026-12-16 (0075 step 2; the first reading said `((M2*D)*M1)*M0` with `D = diag(k,k,k,1)`: wrong, found by comparing
  every output bit with the lift). Consequences: the last transform's translation T2 is **not** in the result, and row 3 (w) of all
  three output matrices is +0. Every product is a full 4x4 product, column j = `a0*b[0][j]`, then fused `a1*b[1][j]`, `a2*b[2][j]`,
  `a3*b[3][j]` (the compiler kept the `0 * x` terms: they decide the sign of every zero); the 4th column of R and S is (0,0,0,1) (the
  constant at `main+0xa07490`), T's is (tx, ty, tz, 1) and **`Mi`'s own 4th column is T's, taken straight** (no `+ 0` terms, so a
  -0 translation stays -0). A uniform scale `k = +-0` gives zero signs this reading does not reproduce (not seen in play). [measured:
  0 differing bits in 2M random bones incl. signed zeros, 0075 `xc1de_pose_blend_equiv_test`] (0075)
- `R(q)` (single precision, unfused): `x2 = x+x, y2 = y+y, z2 = z+z; xx = x*x2, xy = x*y2, xz = x*z2, yy = y*y2, yz = y*z2,
  zz = z*z2, wx = x2*w, wy = y2*w, wz = w*z2`; columns `(1-(yy+zz), xy+wz, xz-wy, 0)`, `(xy-wz, 1-(xx+zz), yz+wx, 0)`,
  `(xz+wy, yz-wx, 1-(xx+yy), 0)`. [read] (0075)

## The blend, main+0x19e20 (`anim::Pose::Blend`)

Arguments: x0 = pose A (`this`), x1 = output pose O, x2 = pose B, s0 = t; w3 is passed by the caller but not read. Returns
at once when O has no bones. For each bone i < count(O) (A's and B's local arrays are indexed by the same i, re-read from
`[A+0x28]` / `[B+0x28]` after every store): [read] (0075)

1. `u = 1.0f - t` (once). Every T, S and k: `lerp(a, b) = fma(t, b, u * a)` (one fused multiply-add after a plain product).
2. Each of R0, R1, R2: `slerp(Ra, Rb)`:
   - `N(q)`: `s = (x*x + z*z) + (y*y + w*w)` (products rounded, that order); if `s < 1e-5` (`0x3727c5ac`) the quaternion is 0,
     else `q * r` with `e = FRSQRTE(s)` (the Arm estimate table), `r1 = e * FRSQRTS(e, s*e)`, `r = r1 * FRSQRTS(r1, s*r1)`.
   - `na = N(Ra)`, `nb = N(Rb)`, `d = dot(na, nb)` in the same order as `s`. If `d < 0`: `nb = -nb`, `c = -d`, else `c = d`.
   - `theta = acosf(c)` when `c < 1`, else 0 (also for NaN). The pi branch the compiler kept for `c <= 0` cannot be reached.
   - `|theta| < 1e-6` (`0x358637bd`): `q = na*u + nb*t` (two products, one add). Since `acosf(1 - 2^-24)` is ~3.5e-4, this is
     in practice only `c >= 1` (equal or opposite quaternions, or NaN).
   - else `inv = 1/sinf(theta)`, `wa = sinf(u*theta) * inv`, `wb = sinf(theta*t) * inv`, `q = fma(na, wa, nb*wb)`. The result is
     not renormalised (a quaternion under the floor blends into a shortened one).
3. Blended matrix = the matrix (above) of the lerped T/S/k and the slerped R, stored at +0x20; then the matrix of A's record
   at +0xa0 and of B's at +0x60 (same code, no blending).

- `sinf` / `acosf` are the SDK's (sdk+0x7bb2b0, sdk+0x7b4910: float in, double-precision kernels, msun style [guess]) through
  main's import stubs `main+0x9d1360` (import 46) and `main+0x9d1390` (import 49); up to 9 `sinf` and 3 `acosf` calls a bone. [read] (0075)
- Edge cases: t = 0 does not return A exactly (`wa = sinf(theta) * (1/sinf(theta))` can be an ulp off 1; the lerps are exact);
  equal or opposite quaternions take the linear branch; a zero quaternion gives `c = 0`, `theta = pi/2`. [read] (0075)

## The caller, main+0x19b80 (`anim::Blender::BlendSlots`, slot 3 of the vtable at main+0xb82628)

- x0 = blender object Bl; w1, w2, w3 = slot indices (low byte). A = `Bl + 0x18 + w3*0x48`, B = `Bl + 0x18 + w2*0x48`,
  O = `Bl + 0xf0 + w1*0x48` (two arrays of pose objects). `t = (1/30 - s0) / (1/30)` (`0x3d088889`), stored at `[Bl+0x1cc]`;
  t = 0 and w3 = 0 are passed instead when byte `main+0xc260a2` bit 0 is set, or `u32 [Bl+0x1d4] & u32 [[main+0xbce648]]` is 0,
  or bit 1 of `u16 [Bl+0x1e8] | u16 [Bl+0x1ea]` is set. Afterwards `[Bl+8] = O`. [read] (0075)

## Cost (issue 0075)

- Lifted with the fefw-recomp helper headers: 0.735 us a bone in the 2026-12-09 bench (5.3 us before), identical output on
  3000 random poses. [measured] (xc1de-perf.md)
- In game (dev@75edcb6, perf_rotate, 500 Hz sampler): 1.65 ms of CPU a frame in Colony 9, 1.12 in Gaur Plain, spread over the six job threads; 75 % its own body, 16 % the out-of-line FRSQRTE helper, 6-10 % `sinf`/`acosf`. [measured] (0075)
