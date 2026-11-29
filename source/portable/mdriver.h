// MDRIVER-1: generic scripted mission driver for the deterministic RR build (-DGTASA_MDRIVER=ON, needs -DGTASA_STATEHASH=ON). Exists ONLY with the flag: nothing is compiled or hooked without it.
// NOTSA_MDRIVER=<steps file> (format: tools/standalone/mdriver/README.txt) makes the driver watch the mission thread and act through the SAME injector commands a replay route uses
// (`cmd:mdkey`, `cmd:mdped`, `cmd:mdveh`, `cmd:quit`); NOTSA_MDRIVER_OUT=<file> receives every action it performed as injector route lines (`at:<script ms>` + `cmd:...`), so the run replays WITHOUT the driver.
#pragma once
#ifdef NOTSA_MDRIVER
#include <cstdint>
#include <string>
class CRunningScript;
namespace notsa::mdriver {
bool Enabled();
//! once per injector pump (= per frame), after the injector's due events; `clockMs` = the injector's script clock
void Tick(uint64_t clockMs);
//! injector command (`cmd:mdkey:down:return`, `cmd:mdped:x:y:z:h:cam`, `cmd:mdveh:x:y:z`); true when handled
bool Cmd(const char* name, const std::string& args);
//! AD1 generic mode (NOTSA_MDRIVER_TABLE=<driver-classes.tsv>; needs NOTSA_SCMTRACE): every command of a traced thread (called from scmtrace End); cond = -1 / 0 / 1 (value after NOT)
void OnCommand(const CRunningScript* s, const uint8_t* ptr, uint16_t raw, int cond);
//! CR27: a script thread outside the traced tree (streamed script): AuxBegin (true = watch this command, remembers ip/opcode) before ProcessOneCommand, AuxEnd after it (cond = value after NOT, -1 none)
bool AuxBegin(CRunningScript* s);
void AuxEnd(CRunningScript* s, int cond);
//! CR29: a non-root thread of the traced tree (called from OnCommand): its conditions are recorded as aux; AuxGlobalWrite = a global it wrote (scmtrace G row); AuxForget = the thread ended
void AuxTree(CRunningScript* s, const uint8_t* ptr, uint16_t raw, int cond);
void AuxGlobalWrite(const CRunningScript* s, uint32_t off);
void AuxForget(const CRunningScript* s);
//! CR4: pad button (IS_BUTTON_PRESSED numbering) held by `cmd:mdpad:<button>:<frames>` (TS actions.ts key: PadInput.joy[field]=255 for the frames); read by IS_BUTTON_PRESSED
bool PadHeld(int button);
//! PARITY replay (driver off): one frame of the `mdpad` hold countdown, run before the frame's replayed commands (in the recording TickGeneric counts down before the driver emits that frame's commands)
void DecPadHolds();
//! SDL key push implemented by the injector (name: return, w)
void SetKeyPusher(void (*fn)(const char* name, bool down));
//! the injector's own command runner (for `quit`)
void SetCmdRunner(void (*fn)(const std::string& cmd));
}
#endif
