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
#endif
