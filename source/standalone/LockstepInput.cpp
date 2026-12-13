#include "StdInc.h"
#if defined(NOTSA_STANDALONE_RUN) && !defined(NOTSA_PORTABLE)
#include "LockstepInput.h"
#include "Pad.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

// RD-INPUT. File format (.rdin, text, written by tools/standalone/replay_diff/rdin_compile.py): '#' comment lines, then one record per line "<frame> <24 int16>" in ascending frame order,
// the 24 values in CControllerState order (LeftStickX ... m_bRadioTrackSkip, see parity FORMAT.md section 2). HOLD semantics: a record stays in force until the next one. Frame 0 = the lockstep arm frame.
namespace notsa::lockstep {
namespace {
static_assert(sizeof(CControllerState) == 48, "CControllerState = 24 int16");
struct Rec { unsigned f; int16 v[24]; };
struct In {
    std::vector<Rec> recs;
    size_t           next{};
    int16            cur[24]{};
    bool             on{};
    In() {
        const char* p = std::getenv("NOTSA_LOCKSTEP_INPUT");
        if (!p || !*p) return;
        FILE* f = std::fopen(p, "r");
        if (!f) { std::fprintf(stderr, "NOTSA_LOCKSTEP_INPUT: cannot open %s\n", p); return; }
        char line[1024];
        while (std::fgets(line, sizeof line, f)) {
            if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;
            Rec r{}; char* q = line; char* e;
            r.f = (unsigned)std::strtoul(q, &e, 10); q = e;
            for (int i = 0; i < 24; i++) { r.v[i] = (int16)std::strtol(q, &e, 10); q = e; }
            recs.push_back(r);
        }
        std::fclose(f);
        on = !recs.empty();
    }
};
In& I() { static In in; return in; }
uint32_t Fnv(const void* p, size_t n) { uint32_t h = 2166136261u; auto b = (const uint8_t*)p; while (n--) { h ^= *b++; h *= 16777619u; } return h; }
} // namespace

void InputApply(std::FILE* trace, unsigned k) {
    auto& in = I();
    if (!in.on) return;
    while (in.next < in.recs.size() && in.recs[in.next].f <= k) { std::memcpy(in.cur, in.recs[in.next].v, sizeof in.cur); in.next++; }
    CPad* pad = CPad::GetPad(0);
    const uint32_t seen = Fnv(&pad->NewState, sizeof(CControllerState));
    std::memcpy(&pad->PCTempJoyState, in.cur, sizeof in.cur);
    std::memset(&CPad::TempKeyState, 0, sizeof CPad::TempKeyState); std::memset(&CPad::TempMouseControllerState, 0, sizeof CPad::TempMouseControllerState); // hermetic pad: the machine's real keyboard / mouse never reach the game
    if (trace) { std::fprintf(trace, "I %u %08x %08x ", k, Fnv(in.cur, sizeof in.cur), seen); for (int i = 0; i < 48; i++) std::fprintf(trace, "%02x", ((const uint8_t*)&pad->NewState)[i]); std::fputc('\n', trace); }
}
} // namespace notsa::lockstep

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// RD-MISSION (rdin98): frame-indexed stand commands, port leg. Counterpart of tools/standalone/replay_diff/rd_cmd.h (original exe, which spells out the same game calls as exe function calls). Inert unless
// NOTSA_LOCKSTEP_CMD=<file.rdin.cmd> is set. File: '#' comments, then "<frame> <name>[:arg..]" per line, ascending; each command runs ONCE at the lockstep tick of its frame (frame 0 = arm frame), right after
// the pad injection and before CGame::Process (the position of the parity injector pump). Commands: mission:N = SDLWrapper.cpp InjMissionTry (fail a running mission first, retry every tick until FailCurrentMission
// is back to 0 and the player is off a mission) -> MissionDebugModule.cpp NotsaInjectStartMission (the "free start" of main.scm mission N; the exact calls are listed in rd_cmd.h).
#include "Scripts/TheScripts.h"
#include "CutsceneMgr.h"
struct NotsaInjectMissionInfo { int32 offset; uint8 bytes[16]; };
bool NotsaInjectStartMission(int32 missionId, NotsaInjectMissionInfo* info); // toolsmenu/DebugModules/Script/MissionDebugModule.cpp
namespace notsa::lockstep {
namespace {
struct CmdRec { unsigned f; char s[120]; };
struct Cmds {
    std::vector<CmdRec> recs;
    size_t              next{};
    int                 pendMission{-1};
    bool                on{};
    Cmds() {
        const char* p = std::getenv("NOTSA_LOCKSTEP_CMD");
        if (!p || !*p) return;
        FILE* f = std::fopen(p, "r");
        if (!f) { std::fprintf(stderr, "NOTSA_LOCKSTEP_CMD: cannot open %s\n", p); return; }
        char line[512];
        while (std::fgets(line, sizeof line, f)) {
            if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;
            CmdRec r{}; char* q = line; char* e;
            r.f = (unsigned)std::strtoul(q, &e, 10); q = e; while (*q == ' ') q++;
            size_t n = std::strcspn(q, "\r\n"); if (n >= sizeof r.s) n = sizeof r.s - 1;
            std::memcpy(r.s, q, n); r.s[n] = 0;
            recs.push_back(r);
        }
        std::fclose(f);
        on = !recs.empty();
    }
};
Cmds& CM() { static Cmds c; return c; }
// same logic as SDLWrapper.cpp InjMissionTry
bool MissionTry(std::FILE* trace, unsigned k, int id) {
    if (CTheScripts::IsPlayerOnAMission() && CTheScripts::FailCurrentMission == 0) {
        const bool cut = CCutsceneMgr::HasLoaded();
        if (cut) CCutsceneMgr::DeleteCutsceneData();
        CTheScripts::FailCurrentMission = 2;
        if (trace) std::fprintf(trace, "C %u mission: a mission is running: failing it first (cutscene deleted=%d)\n", k, (int)cut);
    }
    if (CTheScripts::FailCurrentMission > 0 || CTheScripts::IsPlayerOnAMission()) return false;
    NotsaInjectMissionInfo mi{};
    NotsaInjectStartMission(id, &mi);
    if (trace) std::fprintf(trace, "C %u mission:%d start offset=%d file=1 first=%02x%02x%02x%02x%02x%02x%02x%02x\n", k, id, (int)mi.offset, mi.bytes[0], mi.bytes[1], mi.bytes[2], mi.bytes[3], mi.bytes[4], mi.bytes[5], mi.bytes[6], mi.bytes[7]);
    return true;
}
} // namespace

void CmdApply(std::FILE* trace, unsigned k) {
    auto& c = CM();
    if (!c.on) return;
    while (c.next < c.recs.size() && c.recs[c.next].f <= k) {
        const char* s = c.recs[c.next].s; c.next++;
        if (!std::strncmp(s, "mission:", 8)) { c.pendMission = std::atoi(s + 8); if (trace) std::fprintf(trace, "C %u %s\n", k, s); }
        else if (trace) std::fprintf(trace, "C %u UNKNOWN %s\n", k, s);
    }
    if (c.pendMission >= 0 && MissionTry(trace, k, c.pendMission)) c.pendMission = -1;
    if (trace) std::fprintf(trace, "M %u %d %d %d\n", k, (int)CTheScripts::IsPlayerOnAMission(), (int)CTheScripts::FailCurrentMission, (int)CCutsceneMgr::ms_cutsceneLoadStatus);
}
} // namespace notsa::lockstep
#endif
