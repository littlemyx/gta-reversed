#pragma once
// RD-INPUT (tools/standalone/replay_diff/RD_INPUT.md): frame-indexed pad replay of the REPLAY-DIFF harness, port leg. Counterpart of tools/standalone/replay_diff/rd_input.h (original exe).
// Inert unless NOTSA_LOCKSTEP_INPUT=<file.rdin> is set (and NOTSA_LOCKSTEP_OUT, because it is called from the Lockstep tick).
#include <cstdio>
namespace notsa::lockstep {
// k = 0-based traced frame (0 = the arm frame). Writes the held pad state of frame k into pad 0's PCTempJoyState (CPad::UpdatePads of this frame reconciles it into NewState) and logs
// "I k <fnv32 of the injected 48 bytes> <fnv32 of NewState as it was at the tick = the state frame k-1 consumed>" to the trace.
void InputApply(std::FILE* trace, unsigned k);
// RD-MISSION (rdin98, tools/standalone/replay_diff/RD_MISSION.md): frame-indexed stand commands (mission:N), env NOTSA_LOCKSTEP_CMD=<file.rdin.cmd>, inert without it. Called right after InputApply.
void CmdApply(std::FILE* trace, unsigned k);
} // namespace notsa::lockstep
