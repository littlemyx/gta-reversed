# RD-INPUT: frame-indexed pad replay into both REPLAY-DIFF legs (rdin96)

Pad only (no keyboard, no mouse, no stand commands). Inert unless the env var is set.

* Script: `.tas` (tas2input.py syntax, C:/gta-scratch/parity/tas93/tas2input.py, reused unchanged) -> `rdin_compile.py script.tas out.rdin` -> text `.rdin`:
  `<frame> <24 int16 in CControllerState order>` per change, HOLD semantics, `#` comments. (Own minimal format; the parity .input JSONL is produced on the way as `out.rdin.input`
  and has the same pad fields. `rdin/base.input` supplies the header + zero frame 0.) Frame k = the k-th lockstep tick after the arm frame (frame 0 = the arm frame, i.e. F line index 0).
* Injection point, BOTH legs: at the lockstep tick (inside CTimer::Update, before CGame::Process -> CPad::UpdatePads) the held record is copied into pad 0's `PCTempJoyState`;
  CPad::Update reconciles it into NewState (buttons -> 255, axes kept) and clears the temp states, so the pad of tick k is what frame k's CGame::Process reads (visible in F line k+1).
  - original exe: `rd_input.h` (included by rd_orig.c, call in tick()), env `RD_INPUT=<file>`; PCTempJoyState = pad0 0xB73458 + 0xA8 = 0xB73500 (CPad::Update 0x541C40: Reconcile(NewState, +0x78 key, +0xA8 joy, 0x53F530)).
  - port: `source/standalone/LockstepInput.{h,cpp}` (call after `nf++` in Lockstep.cpp Tick()), env `NOTSA_LOCKSTEP_INPUT=<file>`; writes `CPad::GetPad(0)->PCTempJoyState`.
  - run.sh: `--input <file.rdin>` exports both variables.
* Trace line `I k <fnv32 of the injected 48 bytes> <fnv32 of NewState seen at the tick>` (ignored by rd_diff.py). `rdin_check.py trace` verifies pass-through (seen(k) == injected(k-1): the pad the game consumed is exactly the injected one) and prints the CJ displacement.
* Why PCTempJoyState and not NewState after UpdatePads: no edit of game_sa is needed on the port leg (UpdatePads is inside CGame::Process, no hook point after it), and the temp state is the documented input point of REPLAY_DIFF_PLAN.md section 3. With a real joystick attached the DirectInput ProcessPad would add to it (none on the test machine).
* Hard rules kept: the original runs only through the RD_USERDIR redirect (rd_orig.c), data under C:/gta-scratch/rdin96/, the original exe is a copy of gta_sa_compact.exe (sha256 72ae59e4...); the Documents signature check in run.sh is never skipped (rules v12).
