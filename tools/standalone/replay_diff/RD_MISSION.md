# RD-MISSION: mission start (stand command `mission:N`) fed identically into both REPLAY-DIFF legs (rdin98)

Builds on RD_INPUT.md (pad replay). Inert unless the env var is set. Tooling only (no game code change).

* Script: `.tas` line `N: cmd:mission:<idx>` (tas2input.py syntax, unchanged). `rdin_compile.py script.tas out.rdin` writes `out.rdin` (pad, as before) and the sidecar `out.rdin.cmd` (`<frame> mission:N` per line,
  `#` comments). Frame k = k-th lockstep tick after the arm frame (frame 0 = arm frame). `run.sh --input out.rdin` exports `RD_CMD` / `NOTSA_LOCKSTEP_CMD` = `out.rdin.cmd` when that file exists.
* Position: at the lockstep tick (inside CTimer::Update, before CGame::Process), right after the pad injection of the same tick = the parity "injector pump of frame K, before that frame's CGame::Process".
* Semantics (identical in both legs): `mission:N` = the port's stand command (SDLWrapper.cpp `InjMissionTry` -> MissionDebugModule.cpp `NotsaInjectStartMission`, the "free start" of main.scm mission N):
  fail-first (a running mission is failed: `IsPlayerOnAMission && FailCurrentMission == 0` -> loaded cutscene deleted, `FailCurrentMission = 2`), retried EVERY tick until `FailCurrentMission == 0 && !IsPlayerOnAMission`, then the start.
* Port leg: `source/standalone/LockstepInput.cpp` `CmdApply` (called after `InputApply` in Lockstep.cpp `Tick()`); it calls the port's own `NotsaInjectStartMission`.
* Original leg: `rd_cmd.h` (included by rd_orig.c, call in `tick()` after `rd_input_apply`), the same sequence as calls into exe functions (addresses in the header comment): `IsPlayerOnAMission 0x464D50`,
  `FailCurrentMission 0xA444B0`, `CCutsceneMgr::DeleteCutsceneData 0x4D5ED0`, `CMissionCleanup::Process 0x468560` (this = `MissionCleanUp 0xA90850`), `MultiScriptArray 0xA444C8`, `CFileMgr::ChangeDir 0x538730 / SetDir 0x5387D0 /
  OpenFile 0x538900 / Seek 0x538990 / Read 0x538950 / CloseFile 0x5389D0` (main.scm offset -> `MissionBlock 0xA7A6A0`, 69000 bytes), `WipeLocalVariableMemoryForMissionScript 0x464BB0`, `StartNewScript 0x464C20`,
  script flags +0xC6 / +0xDC and `m_BaseIP` +0x10, `bAlreadyRunningAMissionScript 0xA444B1`, `CGameLogic::ClearSkip 0x441560`, `StopExtraColour 0x55FF20`, `ped+0x78C` (m_pEnex), `ms_entryExitStackPosn 0x96A7C4`, `currArea 0xB72914`.
  `CTimer::Suspend/Resume` of the port path only act with `CTimer::m_sbEnableTimeDebug` (never set in these runs) and are omitted.
* Trace lines (ignored by rd_diff.py): `C k <text>` command / mission-start events (first 8 bytes of the loaded mission block, as the port's `[mission] start` log), `M k onMission failCurrentMission cutsceneLoadStatus` every tick.
* Not done here (the scenario did not need them): warps (`mdped` / `mdwveh` / `mdvset`): same plan = exe `CPed::Teleport`/`SetPosn` calls from the proxy at the tick; the commands are rejected by `rdin_compile.py`.
* Seed / step differ from the parity refs by design: parity refs = rr_start (srand 12345, 20 ms virtual step, 06:30 clock, 1280x720, NOAUDIO RR build, x64/SSE2 portable-math exe) and their hashes (`.hash`, SH1) come from that build;
  the lockstep harness keeps its own pins (RNG re-seed 0x2468ACE1 at the arm point, 16 ms step, frame counter jump, ...) in BOTH legs and compares its own F lines, never the parity hashes.
  The parity refs also start the mission ~frame 0 of rr_start with `mdstat:181:2` + `mdgod`: those driver commands are not part of this scenario.
