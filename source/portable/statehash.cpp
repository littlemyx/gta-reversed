// RR-1: deterministic record/replay state-hash harness (see statehash.h and .notes/RR_PLAN.md). Compiled only with -DGTASA_STATEHASH=ON.
#include "StdInc.h"

#ifdef NOTSA_STATEHASH
#include "statehash.h"
#include "sh7log.h"
#include "parity.h"
#include "Scripts/TheScripts.h"
#include "TrafficLights.h"
#include "Glass.h"
#include "Audio/AudioEngine.h"
#include "Tasks/TaskTypes/TaskSimpleUseGun.h"
#include "Tasks/TaskTypes/TaskComplexWander.h"
#include "Tasks/TaskComplexSequence.h"
#include "Tasks/TaskTypes/TaskSimpleGoToPoint.h"
#include "Tasks/TaskTypes/TaskComplexGoToPointAndStandStill.h"
#include "CutsceneMgr.h"
#include "Audio/Hardware/AEAudioHardware.h"
#include "Audio/Loaders/AEMP3BankLoader.h"
#include "Scripts/RunningScript.h"
#include "fakerw.h"
#ifdef NOTSA_PORTABLE // RR-3: this file also builds into the Win32 StandaloneRelease variant (-DGTASA_STATEHASH=ON); the portable-only parts are marked
#include <src/gl/rwgl3impl.h>
#ifndef _WIN32 // SH2: the portable build on Windows (PortableWin64) has the real DirectSound and no mach
#include "dsound_al.h"
#include <mach/mach.h>
#endif
#endif

#include <atomic>
#include <new>
#include <thread>
#ifdef _MSC_VER
#include <intrin.h>
#endif
#include <set>
#include <typeinfo>
#include "Audio/Managers/AESoundManager.h"
#include <bit>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "Pools/Pools.h"
#include "DecisionMakers/DecisionMakerTypes.h"
#include "InformGroupEventQueue.h"
#include "InformGroupEvent.h"
#include "Attractors/PedAttractor.h"
#include "Game.h"
#include "Camera.h"
#include "Draw.h"
#include "Occluder.h"
#include "ActiveOccluder.h"
#include "CarGenerator.h"
#include "TheCarGenerators.h"
#include "TimeCycle.h"
#include "CullZones.h"
#include "CutsceneMgr.h"
#include "PedGroups.h"
#include <map>
#include "Hud.h"
#include "Messages.h"
#include "WaterLevel.h"
#include "Tasks/TaskTypes/TaskComplexCarDrive.h"
#include "Tasks/TaskTypes/TaskComplexDriveWander.h"
#include "Tasks/TaskTypes/TaskSimpleCarDrive.h"
#include "Tasks/TaskTypes/TaskSimpleCarDriveTimed.h"
#include "Tasks/TaskManager.h"
#include <format>
#include "Wanted.h"
#include "Bike.h"
#include "Automobile.h"
#include "PedIntelligence.h"
#include "Population.h"
#include "CarCtrl.h"
#include "Streaming.h"
#include "References.h"
#include "Weather.h"
#include "Clock.h"
#include "MenuManager.h"
#include "AERadioTrackManager.h" // BOOTLOG121 sidecar
#include "AudioEngine.h"
#include "AEPedSpeechAudioEntity.h"
#include "AEFrontendAudioEntity.h"
#include "AnimBlendAssociation.h"
#include "Animation/AnimBlendFrameData.h" // BOOTLOG96
#include "IplStore.h" // BOOTLOG79 W rows
#include "IplDef.h"
#include "Tasks/TaskTypes/TaskSimpleStandStill.h" // BOOTLOG71 T rows
#include "Plugins/RpAnimBlendPlugin/RpAnimBlend.h"

// RR: every C++ `new` returns zeroed memory too (the default operator delete is free()). Only the two plain forms are replaced; aligned / nothrow forms keep the library versions.
// (MAC-RR2: must not call notsa::rr::Active(): its Cfg() static holds std::strings, whose first allocation lands back here -> __cxa_guard_acquire "recursive initialization"
// abort at startup. A constant-initialised tri-state read straight from the environment has no guard.)
static int g_rrNewMode = -1;
void* operator new(std::size_t n) {
    if (g_rrNewMode < 0) {
        const char* e = std::getenv("NOTSA_RR");
        g_rrNewMode = (e && e[0] && std::strcmp(e, "0") != 0) ? 1 : 0;
    }
    void* p = g_rrNewMode ? std::calloc(1, n ? n : 1) : std::malloc(n ? n : 1);
    if (!p) { throw std::bad_alloc(); }
    return p;
}
void* operator new[](std::size_t n) { return ::operator new(n); }

#include "loadlog.h"
#include "portable/sh7log.h"
#include "portable/cargenlog.h"
#include "portable/sh12log.h"
#include "portable/sh13log.h"
#include "portable/sh20log.h"
#include "portable/sh27log.h"
#include "Tasks/TaskTypes/TaskSimpleHoldEntity.h"
#include "Tasks/TaskTypes/TaskComplexGangFollower.h"
#include "Tasks/TaskTypes/TaskComplexGotoDoorAndOpen.h"
#include "Tasks/TaskTypes/TaskSimpleGoToPoint.h"
#include "Tasks/TaskTypes/TaskComplexGoToPointAndStandStill.h"
#include "GameLogic.h"
#include "Entity/Vehicle/Bike.h"
#include "Entity/Vehicle/Trailer.h"
extern void (*g_nc68Hook)(const void* camera, float nearClip); // BOOTLOG68: standalone/rw/camera.cpp
extern void (*g_fc21Hook)(const void* camera, float farClip);  // BOOTLOG21 C rows: standalone/rw/camera.cpp
extern void (*g_fl188FrameHook)(int kind, void* frame, int phase); // BOOTLOG188: standalone/rw/frame.cpp
extern void (*g_fl188SyncHook)(int phase);                 // BOOTLOG188: portable/render/camera_gl3.cpp
extern void (*g_fq189VwHook)(const void* cam, float x, float y); // BOOTLOG189: standalone/rw/camera.cpp
extern void Notsa189WinSize(int* w, int* h);                      // BOOTLOG189: portable/render/camera_gl3.cpp
extern void Ak190ChainsOfPed(const CPed* ped, const char* head, std::string& out); // BOOTLOG190: game_sa/Ragdoll/IKChain.cpp
namespace notsa::rr {
uint32_t LoadLogFrameCounter() { return CTimer::GetFrameCounter(); }
namespace {
// ---------------------------------------------------------------- configuration
struct Config {
    bool        active   = false;
    uint32_t    seed     = 12345;
    uint32_t    stepMs   = 20;
    std::string trace, tag;
    uint32_t    maxFrames = 0, detailFrom = 1, detailTo = 0;
    bool        exitAtMax = false;
};
Config& Cfg() {
    static Config c = [] {
        Config c;
        if (const char* e = std::getenv("NOTSA_RR")) { c.active = e[0] && std::strcmp(e, "0") != 0; }
        if (const char* e = std::getenv("NOTSA_RR_STEP_MS")) { c.stepMs = std::max(14, std::atoi(e)); }
        if (const char* e = std::getenv("NOTSA_RR_SEED")) { c.seed = (uint32_t)std::strtoul(e, nullptr, 0); }
        if (const char* e = std::getenv("NOTSA_RR_TRACE")) { c.trace = e; }
        if (const char* e = std::getenv("NOTSA_RR_TAG")) { c.tag = e; }
        if (const char* e = std::getenv("NOTSA_RR_MAXFRAMES")) { c.maxFrames = (uint32_t)std::strtoul(e, nullptr, 0); }
        if (const char* e = std::getenv("NOTSA_RR_EXIT")) { c.exitAtMax = e[0] && std::strcmp(e, "0") != 0; }
        if (const char* e = std::getenv("NOTSA_RR_DETAIL")) { unsigned a = 1, b = 0; if (std::sscanf(e, "%u-%u", &a, &b) >= 1) { if (!b) b = a; c.detailFrom = a; c.detailTo = b; } }
        return c;
    }();
    return c;
}

// virtual clock: starts at 1000 s so no code ever sees a tiny / negative time
std::atomic<uint64_t> g_vns{ 1'000'000'000'000ull };
uint64_t              g_vStartNs = 1'000'000'000'000ull;

// ---------------------------------------------------------------- hashing
// FNV-1a 64 over explicit little-endian bytes (endianness independent). Two accumulators: `e` = exact (floats by bit pattern), `q` = quantised (floats rounded to 1/256, so
// rounding-level drift between x87 and SSE/NEON float shows up in `e` only and a real behavioural divergence in both).
constexpr uint64_t kFnvOff = 0xcbf29ce484222325ull, kFnvPrime = 0x100000001b3ull;

// HASH147: every NaN float is canonicalised to 0x7FC00000 before hashing / printing (NaN sign and payload depend on compiled operand order, not on game behaviour); non-NaN, inf and -0.0 unchanged.
inline float    CanonF(float f) { return f != f ? std::bit_cast<float>(0x7FC00000u) : f; }
inline uint32_t CanonBits(float f) { return std::bit_cast<uint32_t>(CanonF(f)); }

struct Acc {
    uint64_t e = kFnvOff, q = kFnvOff;
    static void Feed(uint64_t& h, uint32_t v) { for (int i = 0; i < 4; i++) { h ^= (v >> (8 * i)) & 0xFF; h *= kFnvPrime; } }
    void U(uint32_t v) { Feed(e, v); Feed(q, v); }
    void F(float f) {
        Feed(e, CanonBits(f));
        Feed(q, std::isfinite(f) && std::fabs(f) < 8e6f ? (uint32_t)(int32_t)std::lround(f * 256.0f) : 0x7FFFFFFFu);
    }
    void Mix(const Acc& o) { Feed(e, (uint32_t)o.e); Feed(e, (uint32_t)(o.e >> 32)); Feed(q, (uint32_t)o.q); Feed(q, (uint32_t)(o.q >> 32)); }
};

// one field sink for the hash and the detail text, so the two can never disagree
struct Sink {
    Acc          acc;
    std::string* det = nullptr; // detail text of the current entity (nullptr: hash only)
    std::string* dump = nullptr; // SH1 verbose dump rows (NOTSA_SH_DUMP): one `frame subsys key field value` row per hashed word, in feed order
    std::string  pfx;            // "frame subsys key" prefix of the dump rows
    void Row(const char* n, const char* val) { *dump += pfx; *dump += ' '; *dump += n; *dump += ' '; *dump += val; *dump += '\n'; }
    void U(const char* n, uint32_t v) { acc.U(v); if (det) { char b[48]; std::snprintf(b, sizeof b, " %s=%x", n, v); *det += b; } if (dump) { char b[24]; std::snprintf(b, sizeof b, "u:%x", v); Row(n, b); } }
    void I(const char* n, int32_t v) { U(n, (uint32_t)v); }
    void F(const char* n, float v0) { const float v = CanonF(v0); acc.F(v); if (det) { char b[48]; std::snprintf(b, sizeof b, " f.%s=%08x", n, std::bit_cast<uint32_t>(v)); *det += b; } if (dump) { char b[48]; std::snprintf(b, sizeof b, "f:%08x:%.9g", std::bit_cast<uint32_t>(v), (double)v); Row(n, b); } }
    void V(const char* n, const CVector& v) { char b[16]; std::snprintf(b, sizeof b, "%sx", n); F(b, v.x); std::snprintf(b, sizeof b, "%sy", n); F(b, v.y); std::snprintf(b, sizeof b, "%sz", n); F(b, v.z); }
};

// ---------------------------------------------------------------- state
FILE*    g_f          = nullptr;
bool     g_recording  = false;
uint32_t g_frame      = 0;   // recorded frames so far (the number of the NEXT frame - 1)
uint32_t g_idleFrames = 0;   // all Idle frames since process start (diagnostics)
bool     g_atexit     = false;

uint32_t RngState() {
#if defined(NOTSA_PORTABLE)
    return ::notsa::msvc_crt::HoldRand();
#elif defined(NOTSA_STANDALONE_RUN)
    return ::notsa::g_RandSeed;
#else
    return 0;
#endif
}
void RngSeed(uint32_t s) { srand(s); }

// SH1: NOTSA_SH_FILE (per-frame hash file), NOTSA_SH_DUMP / NOTSA_SH_DUMP_SUBSYS / NOTSA_SH_DUMP_FILE (verbose dump), see .notes/STATEHASH_SPEC.md
struct ShConfig {
    std::string                 file, dumpFile = "sh_dump.txt";
    std::set<uint32_t>          dumpFrames;
    std::set<std::string>       dumpSubsys;
    bool                        dumpAll = false;
    bool                        parity = false;
};
const ShConfig& ShCfg() {
    static const ShConfig c = [] {
        ShConfig c;
        if (const char* e = std::getenv("NOTSA_SH_FILE")) { c.file = e; }
        if (const char* e = std::getenv("NOTSA_PARITY_HASH")) { c.file = e; c.parity = true; } // PARITY: alias of NOTSA_SH_FILE + the `sc` column
        if (const char* e = std::getenv("NOTSA_SH_DUMP_FILE")) { c.dumpFile = e; }
        if (const char* e = std::getenv("NOTSA_SH_DUMP")) { for (const char* p = e; *p;) { char* end; const auto v = std::strtoul(p, &end, 0); if (end == p) break; c.dumpFrames.insert((uint32_t)v); p = *end ? end + 1 : end; } }
        if (const char* e = std::getenv("NOTSA_SH_DUMP_SUBSYS")) { std::string t = e; for (size_t a = 0; a <= t.size();) { size_t b = t.find(',', a); if (b == std::string::npos) b = t.size(); const auto n = t.substr(a, b - a); if (n == "all") c.dumpAll = true; else if (!n.empty()) c.dumpSubsys.insert(n); a = b + 1; } }
        return c;
    }();
    return c;
}
int                   g_isoDepth = 0;            // >0 inside a RandIsolate scope: rand() calls are neither counted nor logged
bool GpRand() { static const bool v = Active() && std::getenv("NOTSA_RR_GAMEPLAY_RAND") && std::getenv("NOTSA_RR_GAMEPLAY_RAND")[0] == '1'; return v; }
FILE*                 g_sh    = nullptr; // per-frame hash file
FILE*                 g_dumpF = nullptr;
std::atomic<uint64_t> g_randCount{ 0 };  // cumulative rand() calls (main thread on portable builds; every call on the single-state Win32 build); = the rand log's callidx
uint64_t RandCount() { return g_randCount.load(std::memory_order_relaxed); }

void CloseTrace() {
    if (g_sh) { std::fclose(g_sh); g_sh = nullptr; }
    if (g_dumpF) { std::fclose(g_dumpF); g_dumpF = nullptr; }
    if (g_f) { std::fflush(g_f); std::fclose(g_f); g_f = nullptr; }
    g_recording = false;
}

// ---------------------------------------------------------------- per-entity field lists
void PhysicalFields(Sink& s, CPhysical& p) {
    s.U("model", p.m_nModelIndex);
    s.U("status", (uint32_t)p.GetStatus());
    s.V("p", p.GetPosition());
    if (p.m_matrix) { // orientation: the 3 axes of the live matrix
        s.V("r", p.GetRight()); s.V("f", p.GetForward()); s.V("u", p.GetUp());
    } else {
        s.F("hd", p.m_placement.m_fHeading);
    }
    s.V("mv", p.m_vecMoveSpeed);
    s.V("tv", p.m_vecTurnSpeed);
}

void PedFields(Sink& s, CPed& ped) {
    PhysicalFields(s, ped);
    s.U("ptype", (uint32_t)ped.m_nPedType);
    s.U("pstate", (uint32_t)ped.m_nPedState);
    s.U("mstate", (uint32_t)ped.m_nMoveState);
    s.F("hp", ped.m_fHealth);
    s.F("arm", ped.m_fArmour);
    s.F("rot", ped.m_fCurrentRotation);
    s.F("aim", ped.m_fAimingRotation);
    s.I("veh", ped.m_pVehicle ? (int32_t)GetVehiclePool()->GetIndex(ped.m_pVehicle) : -1);
    s.U("invh", ped.bInVehicle ? 1u : 0u);
    auto& w = ped.GetActiveWeapon();
    s.U("wtype", (uint32_t)w.GetType());
    s.U("ammo", (uint32_t)w.GetTotalAmmo());
    uint32_t chain = 0, n = 0; // task type chain (primary tree), 6 deep
    for (auto* t = ped.GetIntelligence()->GetTaskManager().GetActiveTask(); t && n < 6; t = t->GetSubTask(), n++) { chain = chain * 131u + (uint32_t)t->GetTaskType() + 1u; }
    s.U("tasks", chain);
}

void VehicleFields(Sink& s, CVehicle& v) {
    PhysicalFields(s, v);
    s.F("hp", v.m_fHealth);
    s.F("gas", v.m_GasPedal);
    s.F("brk", v.m_BrakePedal);
    s.F("steer", v.m_fSteerAngle);
    s.I("drv", v.m_pDriver ? (int32_t)GetPedPool()->GetIndex(v.m_pDriver) : -1);
    s.U("mission", (uint32_t)v.m_autoPilot.m_nCarMission);
    s.U("tempact", (uint32_t)v.m_autoPilot.m_nTempAction);
    s.U("col", (uint32_t)v.m_nPrimaryColor | ((uint32_t)v.m_nSecondaryColor << 8));
}

void ObjectFields(Sink& s, CObject& o) { PhysicalFields(s, o); }

// BOOTLOG15 (log only, pure queries): extended object state for the objects of interest (model 1385 / 3053, object pool slot 112).
// Used by the dump-only subsystem `obx` (NOTSA_SH_DUMP_SUBSYS=obx) and by the NOTSA_BOOTLOG_OBJ15 live rows (BootLog15Obj).
static bool Obx15Match(const CObject& o, int slot) { return o.m_nModelIndex == 1385 || o.m_nModelIndex == 3053 || slot == 112; }
template<typename E> static void Obx15Fields(E& e, CObject& o, int slot) {
    e.U("slot", (uint32_t)slot); e.U("model", o.m_nModelIndex); e.U("status", (uint32_t)o.GetStatus()); e.U("area", (uint32_t)o.GetAreaCode());
    e.F("px", o.GetPosition().x); e.F("py", o.GetPosition().y); e.F("pz", o.GetPosition().z);
    e.F("mvx", o.m_vecMoveSpeed.x); e.F("mvy", o.m_vecMoveSpeed.y); e.F("mvz", o.m_vecMoveSpeed.z);
    e.F("tvx", o.m_vecTurnSpeed.x); e.F("tvy", o.m_vecTurnSpeed.y); e.F("tvz", o.m_vecTurnSpeed.z);
    e.F("fmx", o.m_vecFrictionMoveSpeed.x); e.F("fmy", o.m_vecFrictionMoveSpeed.y); e.F("fmz", o.m_vecFrictionMoveSpeed.z);
    e.F("forcex", o.m_vecForce.x); e.F("forcey", o.m_vecForce.y); e.F("forcez", o.m_vecForce.z);
    e.F("torqx", o.m_vecTorque.x); e.F("torqy", o.m_vecTorque.y); e.F("torqz", o.m_vecTorque.z);
    e.F("mass", o.m_fMass); e.F("dmgIntensity", o.m_fDamageIntensity); e.F("health", o.m_fHealth);
    e.U("entFlags", o.m_nFlags); e.U("physFlags", o.m_nPhysicalFlags); e.U("objFlags", o.m_nObjectFlags); e.U("objType", o.m_nObjectType);
    e.U("usesCollision", o.m_bUsesCollision); e.U("isStatic", o.m_bIsStatic); e.U("staticWaitingForCol", o.m_bIsStaticWaitingForCollision); e.U("getIsStatic", o.GetIsStatic());
    e.U("wasPostponed", o.m_bWasPostponed); e.U("isStuck", o.m_bIsStuck); e.U("safePos", o.m_bIsInSafePosition); e.U("hasContacted", o.m_bHasContacted); e.U("colProcessed", o.m_bCollisionProcessed);
    e.U("removeFromWorld", o.m_bRemoveFromWorld); e.U("visible", o.m_bIsVisible); e.U("offscreen", o.m_bOffscreen); e.U("dontStream", o.m_bDontStream);
    e.U("applyGravity", o.physicalFlags.bApplyGravity); e.U("collidable", o.physicalFlags.bCollidable); e.U("disableMoveForce", o.physicalFlags.bDisableMoveForce); e.U("disableTurnForce", o.physicalFlags.bDisableTurnForce);
    e.U("disableZ", o.physicalFlags.bDisableZ); e.U("infiniteMass", o.physicalFlags.bInfiniteMass); e.U("dontApplySpeed", o.physicalFlags.bDontApplySpeed); e.U("dontLoadCollision", o.physicalFlags.bDontLoadCollision);
    e.U("attachedToEntity", o.physicalFlags.bAttachedToEntity); e.U("onSolidSurface", o.physicalFlags.bOnSolidSurface); e.U("collisionProof", o.physicalFlags.bCollisionProof); e.U("disableCollisionForce", o.physicalFlags.bDisableCollisionForce);
    e.U("fakePhysics", o.m_nFakePhysics); e.I("attachedToModel", o.m_pAttachedTo ? (int32_t)o.m_pAttachedTo->m_nModelIndex : -1);
    e.U("inMovingListPtr", o.m_pMovingList ? 1u : 0u); e.U("hasControlCode", o.m_pControlCodeList ? 1u : 0u);
    { bool in = false; for (auto* const m : CWorld::ms_listMovingEntityPtrs) { if (m == &o) { in = true; break; } } e.U("inMovingList", in ? 1u : 0u); }
    e.U("isCraneMovingPart", o.IsCraneMovingPart() ? 1u : 0u);
    e.U("hasColModel", o.GetColModel() ? 1u : 0u);
    { // collision store: the ColDefs whose area (margin -110, like CColStore::HasCollisionLoaded) contains the object; loaded = all of them active. Does NOT call HasCollisionLoaded (it sets m_bCollisionIsRequired).
        uint32_t covering = 0, inactive = 0; int32_t firstInactive = -1; const CVector p = o.GetPosition();
        if (auto* pool = CColStore::GetPool()) { for (size_t i = 1; i < (size_t)pool->GetSize(); i++) { auto* def = pool->GetAt(i); if (def && def->m_Area.IsPointInside(CVector2D{ p.x, p.y }, -110.0f)) { covering++; if (!def->m_bActive) { inactive++; if (firstInactive < 0) firstInactive = (int32_t)i; } } } }
        e.U("colDefsCovering", covering); e.U("colDefsInactive", inactive); e.I("colFirstInactive", firstInactive); e.U("colLoadedBelow", inactive == 0 ? 1u : 0u);
    }
}
struct Obx15SinkAdapter { Sink& s; void U(const char* n, uint32_t v) { s.U(n, v); } void I(const char* n, int32_t v) { s.I(n, v); } void F(const char* n, float v) { s.F(n, v); } };
struct Obx15LineAdapter {
    std::string& out;
    void U(const char* n, uint32_t v) { char b[64]; std::snprintf(b, sizeof b, " %s=%x", n, v); out += b; }
    void I(const char* n, int32_t v) { char b[64]; std::snprintf(b, sizeof b, " %s=%d", n, v); out += b; }
    void F(const char* n, float v0) { const float v = CanonF(v0); char b[64]; std::snprintf(b, sizeof b, " %s=%08x/%.9g", n, std::bit_cast<uint32_t>(v), (double)v); out += b; }
};

struct Result { uint32_t n = 0; Acc acc; };

template<typename Pool, typename Fn>
Result HashPool(Pool* pool, const char* kind, bool detail, uint32_t frame, std::string* out, Fn&& fields, const char* sub = nullptr, std::string* dump = nullptr) {
    Result r;
    if (!pool) return r;
    Acc total;
    for (size_t i = 0, sz = (size_t)pool->GetSize(); i < sz; i++) { // slot order = pool order (never pointer order)
        auto* obj = pool->GetAt(i);
        if (!obj) continue;
        std::string det;
        Sink s;
        s.det = detail ? &det : nullptr;
        if (dump && sub) { s.dump = dump; s.pfx = std::to_string(frame) + ' ' + sub + ' ' + std::to_string(i) + ':' + std::to_string((unsigned)obj->m_nModelIndex); }
        s.U("slot", (uint32_t)i);
        fields(s, *obj);
        total.Mix(s.acc);
        r.n++;
        if (detail && out) {
            char b[40];
            std::snprintf(b, sizeof b, "D %u %s %zu", frame, kind, i);
            *out += b; *out += det; *out += '\n';
        }
    }
    r.acc = total;
    return r;
}

std::string Hex(uint64_t v) { char b[20]; std::snprintf(b, sizeof b, "%016llx", (unsigned long long)v); return b; }
std::string HQ(const Acc& a) { return Hex(a.e) + "/" + Hex(a.q); }
std::string HE(const Acc& a) { return Hex(a.e); }

void WriteHeader(uint32_t seed) {
    std::fprintf(g_f, "#RR 1 build=%s seed=%u step_ms=%u float=%s\n", Cfg().tag.empty() ? "unset" : Cfg().tag.c_str(), seed, Cfg().stepMs,
#if defined(NOTSA_PORTABLE)
        "portable"
#else
        "win32"
#endif
    );
    std::fflush(g_f);
}

// ---------------------------------------------------------------- SH4 NOTSA_SH_VEHLOG=<file>: unhashed vehicle + occupant dump at recorded frames 0 and 1 (see veh_f0.README.md next to the log)
// Rows: `frame randCount V ...` per vehicle (pool slot order), `frame randCount O ...` per occupant (driver, then passengers). key=value tokens, floats %.9g, ints decimal.
FILE* VehLogFile() {
    static FILE* f = [] {
        const char* p = std::getenv("NOTSA_SH_VEHLOG");
        FILE* h = p && p[0] ? std::fopen(p, "w") : nullptr;
        if (h) { std::fprintf(h, "# frame randCount V|O key=value... (see veh_f0.README.md); written after the statehash line of the logged frames (NOTSA_SH_VEHLOG_FRAMES, default 0-1); P rows = CCarCtrl::PossiblyRemoveVehicle calls during the frame\n"); }
        return h;
    }();
    return f;
}
// NOTSA_SH_VEHLOG_FRAMES ranges like "0-1,180-205" (default "0-1"); NOTSA_SH_VEHLOG_SLOT (optional) only that vehicle pool slot
bool VehLogFrameWanted(uint32_t frame) {
    static std::vector<std::pair<uint32_t, uint32_t>> r = [] {
        std::vector<std::pair<uint32_t, uint32_t>> v; const char* e = std::getenv("NOTSA_SH_VEHLOG_FRAMES"); std::string s = e && e[0] ? e : "0-1";
        size_t b = 0; while (b <= s.size()) { size_t c = s.find(',', b); if (c == std::string::npos) c = s.size(); const std::string t = s.substr(b, c - b); b = c + 1; if (t.empty()) continue; unsigned lo = 0, hi = 0; if (std::sscanf(t.c_str(), "%u-%u", &lo, &hi) == 2) v.push_back({ lo, hi }); else if (std::sscanf(t.c_str(), "%u", &lo) == 1) v.push_back({ lo, lo }); }
        return v; }();
    for (auto& p : r) if (frame >= p.first && frame <= p.second) return true;
    return false;
}
int VehLogSlot() { static const int s = [] { const char* e = std::getenv("NOTSA_SH_VEHLOG_SLOT"); return e && e[0] ? std::atoi(e) : -1; }(); return s; }
// SH7 NOTSA_SH_PEDMODELLOG=<file> (frames NOTSA_SH_PEDMODELLOG_FRAMES, default "0"): CStreaming::ms_pedsLoaded after the statehash line of the frame
void PedModelRows(uint32_t frame) {
    static FILE* f = [] { const char* p = std::getenv("NOTSA_SH_PEDMODELLOG"); FILE* h = p && p[0] ? std::fopen(p, "w") : nullptr;
        if (h) { std::fprintf(h, "# frame randCount N|M|Z ... | N: n=ms_numPedsLoaded loadedGangs gangCars zoneType popZoneType timeIdx timeOfWeek | M: slot model name loadState groups=popcycle ped groups that contain the model | Z: nextPedToLoadFromGroup[18]\n"); }
        return h; }();
    static int s_lo = -1, s_hi = -1;
    if (!f) return;
    if (s_lo < 0) { const char* e = std::getenv("NOTSA_SH_PEDMODELLOG_FRAMES"); unsigned a = 0, b = 0; if (e && std::sscanf(e, "%u-%u", &a, &b) == 2) { s_lo = (int)a; s_hi = (int)b; } else if (e && std::sscanf(e, "%u", &a) == 1) { s_lo = s_hi = (int)a; } else { s_lo = s_hi = 0; } }
    if ((int)frame < s_lo || (int)frame > s_hi) return;
    const unsigned long long rc = (unsigned long long)RandCount();
    std::fprintf(f, "%u %llu N n=%u loadedGangs=0x%x gangCars=0x%x zoneType=%d popZoneType=%d timeIdx=%d timeOfWeek=%d\n", frame, rc, (unsigned)CStreaming::ms_numPedsLoaded, (unsigned)CStreaming::ms_loadedGangs, (unsigned)CStreaming::ms_loadedGangCars,
        (int)CStreaming::ms_currentZoneType, (int)CPopCycle::m_nCurrentZoneType, (int)CPopCycle::m_nCurrentTimeIndex, (int)CPopCycle::m_nCurrentTimeOfWeek);
    for (unsigned i = 0; i < (unsigned)CStreaming::ms_pedsLoaded.size(); i++) {
        const int id = (int)CStreaming::ms_pedsLoaded[i];
        auto* mi = id >= 0 ? CModelInfo::GetModelInfo(id) : nullptr;
        std::string groups;
        for (int g = 0; g < (int)POPCYCLE_TOTAL_PEDGROUPS; g++) { for (auto m : CPopulation::GetModelsInPedGroup((ePopcyclePedGroup)g)) { if ((int)m == id) groups += std::to_string(g) + ","; } }
        std::fprintf(f, "%u %llu M slot=%u model=%d name=%s%s loadState=%d groups=%s\n", frame, rc, i, id, mi ? mi->GetModelNameAsString().c_str() : "-", i < CStreaming::ms_numPedsLoaded ? "" : " (inactive)", id >= 0 ? (int)CStreaming::GetInfo(id).m_LoadState : -1, groups.empty() ? "-" : groups.c_str());
    }
    std::fprintf(f, "%u %llu Z", frame, rc); for (auto v : CStreaming::ms_NextPedToLoadFromGroup) std::fprintf(f, " %d", (int)v); std::fprintf(f, "\n");
    std::fflush(f);
}
// SH7B NOTSA_SH_FRUSTLOG H row: player right-hand bone world position (CEntity::GetBoneMatrix: pure lookup, no UpdateRpHAnim)
void HandBoneRow(uint32_t frame) {
    FILE* lf = FrustLog();
    if (!lf) return;
    auto* ped = FindPlayerPed();
    if (!ped) return;
    const RwMatrix* m = ped->GetBoneMatrix((RwUInt32)BONE_R_HAND);
    if (m) std::fprintf(lf, "%u %llu H rhand=%.9g,%.9g,%.9g calledPreRender=%d pedpos=%.9g,%.9g,%.9g\n", frame, (unsigned long long)RandCount(), (double)m->pos.x, (double)m->pos.y, (double)m->pos.z, (int)ped->bCalledPreRender, (double)ped->GetPosition().x, (double)ped->GetPosition().y, (double)ped->GetPosition().z);
    else std::fprintf(lf, "%u %llu H rhand=none\n", frame, (unsigned long long)RandCount());
    std::fflush(lf);
}
void VehLogRows(uint32_t frame) {
    static FILE* f = VehLogFile();
    if (!f || !VehLogFrameWanted(frame)) return;
    const unsigned long long rc = (unsigned long long)RandCount();
    const auto NA = [](const CNodeAddress& a) { return std::format("{}.{}", (int)a.m_wAreaId, (int)a.m_wNodeId); };
    const auto LA = [](const CCarPathLinkAddress& a) { return std::format("{}.{}", (int)a.m_wAreaId, (int)a.m_wCarPathLinkId); };
    const auto Name = [](int id) { auto* mi = id >= 0 ? CModelInfo::GetModelInfo(id) : nullptr; return mi ? mi->GetModelNameAsString() : std::string("-"); };
    const auto Vec = [](const CVector& v) { return std::format("{:.9g},{:.9g},{:.9g}", v.x, v.y, v.z); };
    const auto Slot = [](CPed* p) { return p ? (int)GetPedPool()->GetIndex(p) : -1; };
    auto* pool = GetVehiclePool();
    if (!pool) return;
    for (size_t i = 0, sz = (size_t)pool->GetSize(); i < sz; i++) {
        auto* v = pool->GetAt(i);
        if (!v || (VehLogSlot() >= 0 && (int)i != VehLogSlot())) continue;
        const auto& ap = v->m_autoPilot;
        std::string pn;
        for (auto& n : ap.m_aPathFindNodesInfo) { pn += NA(n) + ","; }
        std::string s = std::format("{} {} V slot={} sid={} model={} name={} r={} f={} u={} p={} createdBy={} status={} randomSeed={} forcedRandomRouteSeed={} col={},{},{},{} doorLock={} hp={:.9g} creationTime={} "
            "mv={} tv={} gas={:.9g} brk={:.9g} steer={:.9g} drv={} npass={} ",
            frame, rc, i, StableId(v), (int)v->m_nModelIndex, Name(v->m_nModelIndex), Vec(v->GetRight()), Vec(v->GetForward()), Vec(v->GetUp()), Vec(v->GetPosition()), (int)v->m_nCreatedBy, (int)v->GetStatus(), (unsigned)v->m_nRandomSeed, (int)v->m_nForcedRandomRouteSeed,
            (int)v->m_nPrimaryColor, (int)v->m_nSecondaryColor, (int)v->m_nTertiaryColor, (int)v->m_nQuaternaryColor, (int)v->m_nDoorLock, v->m_fHealth, (unsigned)v->m_nCreationTime,
            Vec(v->m_vecMoveSpeed), Vec(v->m_vecTurnSpeed), v->m_GasPedal, v->m_BrakePedal, v->m_fSteerAngle, Slot(v->m_pDriver), (int)v->m_nNumPassengers);
        s += std::format("ap.currentAddress={} ap.startingRouteNode={} ap.endingRouteNode={} ap.field_C={} ap.speedScaleFactor={} ap.curLink={} ap.nextLink={} ap.prevLink={} ap.smthPrev={} ap.smthCurr={} ap.smthNext={} ap.curLane={} ap.nextLane={} ",
            NA(ap.m_currentAddress), NA(ap.m_startingRouteNode), NA(ap.m_endingRouteNode), (int)ap.field_C, (unsigned)ap.m_nSpeedScaleFactor, LA(ap.m_nCurrentPathNodeInfo), LA(ap.m_nNextPathNodeInfo), LA(ap.m_nPreviousPathNodeInfo),
            (int)ap._smthPrev, (int)ap._smthCurr, (int)ap._smthNext, (int)ap.m_nCurrentLane, (int)ap.m_nNextLane);
        s += std::format("ap.drivingStyle={} ap.carMission={} ap.tempAction={} ap.tempActionTime={} ap.lastUpdateTimeMs={} ap.tempActionMode={} ap.carMissionModeCounter={} ap.timeToStartMission={} ap.timeSwitchedToRealPhysics={} ",
            (int)ap.m_nCarDrivingStyle, (int)ap.m_nCarMission, (int)ap.m_nTempAction, (unsigned)ap.m_nTempActionTime, (unsigned)ap.m_LastUpdateTimeMs, (int)ap.m_ucTempActionMode, (int)ap.m_ucCarMissionModeCounter, (unsigned)ap.m_nTimeToStartMission, (unsigned)ap.m_nTimeSwitchedToRealPhysics);
        s += std::format("ap.speed={:.9g} ap.maxTrafficSpeed={:.9g} ap.cruiseSpeed={} ap.speedMult={:.9g} ap.heliTargetDist={} ap.heliSpeedMult={} ap.carCtrlFlags={} ap.movementFlags={} ap.straightLineDistance={} ap.carFollowDist={} ap.heliTargetDist2={} ",
            ap.m_speed, ap.m_fMaxTrafficSpeed, (int)ap.m_nCruiseSpeed, ap.m_SpeedMult, (int)ap.m_ucHeliTargetDist, (int)ap.m_ucHeliSpeedMult, (int)ap.m_nCarCtrlFlags, (int)ap.m_nMovementFlags, (int)ap.m_nStraightLineDistance, (int)ap.m_ucCarFollowDist, (int)ap.m_ucHeliTargetDist2);
        s += std::format("ap.dest={} ap.pathNodesCount={} ap.pathNodes={} ap.targetEntity={} ap.obstructingEntity={} ap.recordingId={} ap.planeDogfight={} ap.field_96={} ap.field_50={}\n",
            Vec(ap.m_vecDestinationCoors), (int)ap.m_nPathFindNodesCount, pn, ap.m_TargetEntity ? (int)GetVehiclePool()->GetIndex(ap.m_TargetEntity) : -1, ap.m_ObstructingEntity ? (int)StableId(ap.m_ObstructingEntity) : -1,
            (int)ap.m_vehicleRecordingId, (int)ap.m_bPlaneDogfightSomething, (int)ap.field_96, (int)ap.field_50);
        std::fputs(s.c_str(), f);
        const auto Occ = [&](CPed* ped, const std::string& seat) {
            if (!ped) return;
            auto* im = ped->GetIntelligence();
            std::string o = std::format("{} {} O veh={} seat={} slot={} sid={} model={} name={} pedType={} createdBy={} randomSeed={} dmType={} dmTypeInGroup={} hp={:.9g} pos={} bInVehicle={} ", frame, rc, i, seat, Slot(ped), StableId(ped), (int)ped->m_nModelIndex, Name(ped->m_nModelIndex),
                (int)ped->m_nPedType, (int)ped->GetCreatedBy(), (unsigned)ped->m_nRandomSeed, im->m_nDecisionMakerType, im->m_nDecisionMakerTypeInGroup, ped->m_fHealth, Vec(ped->GetPosition()), (int)ped->bInVehicle);
            auto& tm = im->GetTaskManager();
            o += "primary=";
            for (int slotI = 0; slotI < TASK_PRIMARY_MAX; slotI++) {
                o += std::format("{}:", slotI);
                int n = 0;
                for (auto* t = tm.GetTaskPrimary(slotI); t && n < 12; t = t->GetSubTask(), n++) { o += std::format("{}{}", n ? ">" : "", (int)t->GetTaskType()); }
                if (!tm.GetTaskPrimary(slotI)) { o += "-"; }
                o += slotI + 1 < TASK_PRIMARY_MAX ? "," : "";
            }
            o += " secondary=";
            for (int slotI = 0; slotI < TASK_SECONDARY_MAX; slotI++) {
                auto* t = tm.GetTaskSecondary((eSecondaryTask)slotI);
                o += std::format("{}:{}{}", slotI, t ? (int)t->GetTaskType() : -1, slotI + 1 < TASK_SECONDARY_MAX ? "," : "");
            }
            // every field of the car-drive task classes found anywhere in the primary chains
            for (int slotI = 0; slotI < TASK_PRIMARY_MAX; slotI++) {
                for (auto* t = tm.GetTaskPrimary(slotI); t; t = t->GetSubTask()) {
                    const auto ty = t->GetTaskType();
                    const auto Drive = [&](CTaskComplexCarDrive* d, const char* nm) {
                        o += std::format(" [{} veh={} cruiseSpeed={:.9g} desiredModel={} drivingStyle={} asDriver={} origStyle={} origMission={} origSpeed={} carSetUp={}]", nm, d->m_Veh ? (int)GetVehiclePool()->GetIndex(d->m_Veh) : -1, d->m_CruiseSpeed, (int)d->m_DesiredCarModel,
                            (int)d->m_CarDrivingStyle, (int)d->m_bAsDriver, (int)d->m_OriginalDrivingStyle, (int)d->m_OriginalMission, (int)d->m_OriginalSpeed, (int)d->m_bIsCarSetUp);
                    };
                    if (ty == TASK_COMPLEX_CAR_DRIVE) { Drive(static_cast<CTaskComplexCarDrive*>(t), "CarDrive"); }
                    else if (ty == TASK_COMPLEX_CAR_DRIVE_WANDER) { Drive(static_cast<CTaskComplexCarDriveWander*>(t), "CarDriveWander"); }
                    else if (ty == TASK_SIMPLE_CAR_DRIVE || ty == TASK_SIMPLE_CAR_DRIVE_TIMED) {
                        auto* d = static_cast<CTaskSimpleCarDrive*>(t);
                        const auto Tm = [](const CTaskTimer& x) { return std::format("{}/{}/{}/{}", (unsigned)x.m_nStartTime, (int)x.m_nInterval, (int)x.m_bStarted, (int)x.m_bStopped); };
                        o += std::format(" [SimpleCarDrive{} veh={} noDriverTimer={} boppingStartTime={} field_24={} boppingEndTime={} boppingProgress={:.9g} boppingCompletedTimes={} headBoppingStartTime={} headBoppingDirection={} headBoppingOrientation={:.9g} randomHeadBoppingMultiplier={:.9g} headBoppingFactor={:.9g} armBoppingStartTime={} timePassedSinceCarUpSideDown={} copCarStolenTimer={} flags={}",
                            ty == TASK_SIMPLE_CAR_DRIVE_TIMED ? "Timed" : "", d->m_pVehicle ? (int)GetVehiclePool()->GetIndex(d->m_pVehicle) : -1, Tm(d->m_NoDriverTimer), d->m_nBoppingStartTime, d->field_24, d->m_nBoppingEndTime, d->m_fBoppingProgress, d->m_nBoppingCompletedTimes,
                            d->m_nHeadBoppingStartTime, d->m_nHeadBoppingDirection, d->m_fHeadBoppingOrientation, d->m_fRandomHeadBoppingMultiplier, d->m_fHeadBoppingFactor, d->m_nArmBoppingStartTime, d->m_nTimePassedSinceCarUpSideDown, Tm(d->m_copCarStolenTimer),
                            (int)d->m_bHeadBopping | ((int)d->m_bArmBopping << 1) | ((int)d->m_bUpdateCurrentVehicle << 2) | ((int)d->m_b08 << 3) | ((int)d->m_bPassengerAnimBlended << 4) | ((int)d->m_bClosingDoor << 5));
                        if (ty == TASK_SIMPLE_CAR_DRIVE_TIMED) { auto* td = static_cast<CTaskSimpleCarDriveTimed*>(t); o += std::format(" time={} timer={}", td->m_nTime, Tm(td->m_nTimer)); }
                        o += "]";
                    }
                }
            }
            o += "\n";
            std::fputs(o.c_str(), f);
        };
        Occ(v->m_pDriver, "driver");
        for (int p = 0; p < (int)v->m_apPassengers.size(); p++) { Occ(v->m_apPassengers[p], std::to_string(p)); }
    }
    std::fflush(f);
}

// ---------------------------------------------------------------- the per-frame record
void Record() {
    const bool detail = (g_frame >= Cfg().detailFrom && g_frame <= Cfg().detailTo);
    std::string det;
    std::string* d = detail ? &det : nullptr;
    char line[64];
    // SH1 verbose dump (NOTSA_SH_DUMP / NOTSA_SH_DUMP_SUBSYS): rows of every hashed word of this frame
    const auto& sh = ShCfg();
    const bool dumpFrame = sh.dumpFrames.count(g_frame) != 0;
    std::string dumpRows;
    const auto DumpSel = [&](const char* sub) { return dumpFrame && (sh.dumpAll || sh.dumpSubsys.count(sub)); };
    const auto Setup = [&](Sink& s, const char* sub) {
        s.det = d;
        if (DumpSel(sub)) { s.dump = &dumpRows; s.pfx = std::to_string(g_frame) + ' ' + sub + " -"; }
    };

    // timer + clock + rng (integers only)
    Acc tm;
    { Sink s; Setup(s, "tm"); if (d) *d += "D " + std::to_string(g_frame) + " timer";
      s.U("fc", CTimer::GetFrameCounter()); s.U("ms", CTimer::GetTimeInMS()); s.U("msnc", CTimer::GetTimeInMSNonClipped()); s.U("mspause", CTimer::GetTimeInMSPauseMode());
      s.F("step", CTimer::GetTimeStep()); s.F("scale", CTimer::GetTimeScale()); s.U("paused", CTimer::GetIsPaused() ? 1u : 0u);
      if (d) *d += '\n'; tm = s.acc; }
    Acc ck;
    { Sink s; Setup(s, "ck"); if (d) *d += "D " + std::to_string(g_frame) + " clock";
      s.U("h", CClock::GetGameClockHours()); s.U("m", CClock::GetGameClockMinutes()); s.U("s", CClock::GetGameClockSeconds()); s.U("d", CClock::GetGameClockDays());
      s.U("wnew", (uint32_t)CWeather::NewWeatherType); s.U("wold", (uint32_t)CWeather::OldWeatherType);
      if (d) *d += '\n'; ck = s.acc; }
    const uint32_t rng = RngState();
    if (d) { std::snprintf(line, sizeof line, "D %u rng state=%x\n", g_frame, rng); *d += line; }

    // world counters (population / traffic / streaming)
    Acc pop;
    { Sink s; Setup(s, "pop"); if (d) *d += "D " + std::to_string(g_frame) + " pop";
      s.I("peds", CPopulation::ms_nTotalPeds); s.I("civ", CPopulation::ms_nTotalCivPeds); s.I("gang", CPopulation::ms_nTotalGangPeds); s.I("cop", CPopulation::ms_nNumCop);
      s.I("rcars", CCarCtrl::NumRandomCars); s.I("law", CCarCtrl::NumLawEnforcerCars); s.I("mcars", CCarCtrl::NumMissionCars); s.I("parked", CCarCtrl::NumParkedCars);
      s.U("stmem", CStreaming::ms_memoryUsedBytes); s.I("streq", CStreaming::ms_numModelsRequested);
      s.U("npedpool", GetPedPool() ? (uint32_t)GetPedPool()->GetNoOfUsedSpaces() : 0u); s.U("nvehpool", GetVehiclePool() ? (uint32_t)GetVehiclePool()->GetNoOfUsedSpaces() : 0u);
      if (d) *d += '\n'; pop = s.acc; }

    // player (ped 0 of CWorld::Players[0]), wanted level, money; camera
    Acc pl;
    if (auto* p = FindPlayerPed()) {
        Sink s; Setup(s, "pl"); if (d) *d += "D " + std::to_string(g_frame) + " player";
        PedFields(s, *p);
        auto* w = FindPlayerWanted();
        s.I("wl", w ? (int32_t)w->GetWantedLevel() : -1); s.I("chaos", w ? w->m_ChaosLevel : -1);
        s.I("money", FindPlayerInfo().m_nMoney);
        if (d) *d += '\n'; pl = s.acc;
    }
    Acc cam;
    { Sink s; Setup(s, "cam"); if (d) *d += "D " + std::to_string(g_frame) + " camera";
      s.V("p", TheCamera.GetPosition()); s.V("f", TheCamera.GetForward());
      if (d) *d += '\n'; cam = s.acc; }

    // BOOTLOG14 dump-only rows (never hashed: throwaway Sinks; selected by NOTSA_SH_DUMP_SUBSYS=camx / popx, also by `all`)
    if (DumpSel("camx")) {
        Sink s; Setup(s, "camx"); const auto& c = TheCamera.GetActiveCam();
        s.U("activeCam", TheCamera.m_nActiveCam); s.U("mode", (uint32_t)c.m_nMode); s.U("modeToGoTo", (uint32_t)TheCamera.m_nModeToGoTo); s.V("src", c.m_vecSource); s.V("front", c.m_vecFront); s.V("up", c.m_vecUp); s.F("fov", c.m_fFOV); s.F("fovNew", TheCamera.m_fFOVNew);
        uint32_t w[16]; static_assert(sizeof(w) == 0x40); std::memcpy(w, static_cast<const CMatrix*>(&TheCamera.m_mCameraMatrix), sizeof(w));
        for (int i = 0; i < 16; i++) { char n[16]; std::snprintf(n, sizeof n, "mat%d", i); float v; std::memcpy(&v, &w[i], 4); s.F(n, v); } // right,flags,fwd,pad1,up,pad2,pos,pad3 raw words
    }
    if (DumpSel("popx")) {
        Sink s; Setup(s, "popx"); char n[40];
        s.U("bZoneChangeHasHappened", CPopulation::bZoneChangeHasHappened); s.U("countDownToPedsAtStart", CPopulation::m_CountDownToPedsAtStart); s.U("totalMissionPeds", CPopulation::ms_nTotalMissionPeds); s.U("totalPeds", CPopulation::ms_nTotalPeds);
        s.U("totalGangPeds", CPopulation::ms_nTotalGangPeds); s.U("totalCivPeds", CPopulation::ms_nTotalCivPeds); s.U("totalCarPassengerPeds", CPopulation::ms_nTotalCarPassengerPeds); s.U("numDealers", CPopulation::ms_nNumDealers);
        for (size_t i = 0; i < CPopulation::ms_nNumGang.size(); i++) { std::snprintf(n, sizeof n, "numGang%zu", i); s.U(n, CPopulation::ms_nNumGang[i]); }
        s.U("numEmergency", CPopulation::ms_nNumEmergency); s.U("numCop", CPopulation::ms_nNumCop); s.U("numCivFemale", CPopulation::ms_nNumCivFemale); s.U("numCivMale", CPopulation::ms_nNumCivMale);
        s.F("pedDensityMultiplier", CPopulation::PedDensityMultiplier); s.I("allRandomPedsThisType", CPopulation::m_AllRandomPedsThisType); s.U("maxNumberOfPedsInUse", CPopulation::MaxNumberOfPedsInUse); s.U("numberOfPedsInUseInterior", CPopulation::NumberOfPedsInUseInterior);
        s.U("dontCreateRandomGangMembers", CPopulation::m_bDontCreateRandomGangMembers); s.U("onlyCreateRandomGangMembers", CPopulation::m_bOnlyCreateRandomGangMembers); s.U("dontCreateRandomCops", CPopulation::m_bDontCreateRandomCops); s.U("moreCarsAndFewerPeds", CPopulation::m_bMoreCarsAndFewerPeds);
        s.U("inPoliceStation", CPopulation::bInPoliceStation); s.U("numMiamiViceCops", CPopulation::NumMiamiViceCops); s.U("currentWorldZone", CPopulation::CurrentWorldZone);
        s.U("carNumLawEnforcer", CCarCtrl::NumLawEnforcerCars); s.U("carNumParked", CCarCtrl::NumParkedCars); s.U("carNumAmbulancesOnDuty", CCarCtrl::NumAmbulancesOnDuty); s.U("carNumFireTrucksOnDuty", CCarCtrl::NumFireTrucksOnDuty); s.F("carDensityMultiplier", CCarCtrl::CarDensityMultiplier);
        s.I("carNumRandom", CCarCtrl::NumRandomCars); s.I("carNumMission", CCarCtrl::NumMissionCars); s.I("carNumPermanent", CCarCtrl::NumPermanentVehicles); s.I("carCountDownAtStart", CCarCtrl::CountDownToCarsAtStart);
        s.F("pc.numOther_Cars", CPopCycle::m_NumOther_Cars); s.F("pc.numCops_Cars", CPopCycle::m_NumCops_Cars); s.F("pc.numGangs_Cars", CPopCycle::m_NumGangs_Cars); s.F("pc.numDealers_Cars", CPopCycle::m_NumDealers_Cars);
        s.F("pc.numOther_Peds", CPopCycle::m_NumOther_Peds); s.F("pc.numCops_Peds", CPopCycle::m_NumCops_Peds); s.F("pc.numGangs_Peds", CPopCycle::m_NumGangs_Peds); s.F("pc.numDealers_Peds", CPopCycle::m_NumDealers_Peds);
        s.F("pc.percOther", CPopCycle::m_fPercOther); s.F("pc.percCops", CPopCycle::m_fPercCops); s.F("pc.percGangs", CPopCycle::m_fPercGangs); s.F("pc.percDealers", CPopCycle::m_fPercDealers);
        s.U("pc.currentZoneIsGangArea", CPopCycle::m_bCurrentZoneIsGangArea); s.F("pc.currentZoneDodgyness", CPopCycle::m_fCurrentZoneDodgyness); s.I("pc.currentZoneType", CPopCycle::m_nCurrentZoneType);
        s.I("pc.timeOfWeek", CPopCycle::m_nCurrentTimeOfWeek); s.I("pc.timeIndex", CPopCycle::m_nCurrentTimeIndex);
        { char lab[16] = "-"; if (CPopCycle::m_pCurrZone) { std::memcpy(lab, CPopCycle::m_pCurrZone->m_InfoLabel, 8); lab[8] = 0; } s.Row("pc.currZoneLabel", lab); s.U("pc.hasCurrZoneInfo", CPopCycle::m_pCurrZoneInfo ? 1u : 0u); }
        const int ti = CPopCycle::m_nCurrentTimeIndex, tw = CPopCycle::m_nCurrentTimeOfWeek, zt = CPopCycle::m_nCurrentZoneType;
        if (ti >= 0 && ti < 12 && tw >= 0 && tw < 2 && zt >= 0 && zt < (int)eZonePopulationType::COUNT) {
            s.U("pc.nPercOther", CPopCycle::m_nPercOther[ti][tw][zt]); s.U("pc.nPercCops", CPopCycle::m_nPercCops[ti][tw][zt]); s.U("pc.nPercGang", CPopCycle::m_nPercGang[ti][tw][zt]); s.U("pc.nPercDealers", CPopCycle::m_nPercDealers[ti][tw][zt]);
            s.U("pc.nMaxNumCars", CPopCycle::m_nMaxNumCars[ti][tw][zt]); s.U("pc.nMaxNumPeds", CPopCycle::m_nMaxNumPeds[ti][tw][zt]);
            for (int g = 0; g < (int)POPCYCLE_TOTAL_GROUP_PERCS; g++) { std::snprintf(n, sizeof n, "pc.percTypeGroup%d", g); s.U(n, CPopCycle::m_nPercTypeGroup[ti][tw][zt][g]); }
        }
        s.U("st.numPedsLoaded", CStreaming::ms_numPedsLoaded); for (size_t i = 0; i < CStreaming::ms_pedsLoaded.size(); i++) { std::snprintf(n, sizeof n, "st.pedsLoaded%zu", i); s.I(n, (int32_t)CStreaming::ms_pedsLoaded[i]); }
        s.I("st.currentZoneType", CStreaming::ms_currentZoneType); s.I("st.lastCullZone", CStreaming::ms_lastCullZone); s.U("st.loadedGangs", CStreaming::ms_loadedGangs); s.U("st.loadedGangCars", CStreaming::ms_loadedGangCars); s.U("st.numPriorityRequests", CStreaming::ms_numPriorityRequests);
        const auto Grp = [&](const char* nm, CLoadedCarGroup& g) { std::string r; for (auto m : g.GetAllModels()) { r += std::to_string((int)m); r += ','; } s.Row(nm, r.empty() ? "-" : r.c_str()); };
        Grp("st.vehiclesLoaded", CStreaming::ms_vehiclesLoaded); Grp("pop.appropriateLoadedCars", CPopulation::m_AppropriateLoadedCars); Grp("pop.inAppropriateLoadedCars", CPopulation::m_InAppropriateLoadedCars); Grp("pop.loadedBoats", CPopulation::m_LoadedBoats);
        for (size_t i = 0; i < CPopulation::m_LoadedGangCars.size(); i++) { std::snprintf(n, sizeof n, "pop.loadedGangCars%zu", i); Grp(n, CPopulation::m_LoadedGangCars[i]); }
    }

    // BOOTLOG15 dump-only `obx` (extended state of model 1385 / 3053 objects and object slot 112; never hashed)
    if (DumpSel("obx")) {
        if (auto* op = GetObjectPool()) {
            for (size_t i = 0, sz = (size_t)op->GetSize(); i < sz; i++) {
                auto* o = op->GetAt(i);
                if (!o || !Obx15Match(*o, (int)i)) continue;
                Sink s; s.dump = &dumpRows; s.pfx = std::to_string(g_frame) + " obx " + std::to_string(i) + ':' + std::to_string((unsigned)o->m_nModelIndex);
                Obx15SinkAdapter ad{ s }; Obx15Fields(ad, *o, (int)i);
            }
        }
    }

    std::string ents;
    const auto peds = HashPool(GetPedPool(), "ped", detail, g_frame, &ents, PedFields, "pd", DumpSel("pd") ? &dumpRows : nullptr);
    const auto vehs = HashPool(GetVehiclePool(), "veh", detail, g_frame, &ents, VehicleFields, "vh", DumpSel("vh") ? &dumpRows : nullptr);
    const auto objs = HashPool(GetObjectPool(), "obj", detail, g_frame, &ents, ObjectFields, "ob", DumpSel("ob") ? &dumpRows : nullptr);

    // PARITY `sc` (scripts; only with NOTSA_PARITY_HASH, NOT part of `all`): the global variable space words, then every script in the active list (m_pNext order)
    Acc sc;
    if (sh.parity) {
        Sink s; Setup(s, "sc");
        const uint32_t nvar = CTheScripts::GetSizeOfVariableSpace();
        for (uint32_t o = 8; o + 4 <= nvar; o += 4) { uint32_t w; std::memcpy(&w, CTheScripts::ScriptSpace.data() + o, 4); s.U("g", w); }
        for (CRunningScript* t = CTheScripts::pActiveScripts; t; t = t->m_pNext) {
            uint32_t nm[2]; std::memcpy(nm, t->m_szName, 8); s.U("name0", nm[0]); s.U("name1", nm[1]);
            { const uint8_t* sp = CTheScripts::ScriptSpace.data(); const bool in = t->m_IP >= sp && t->m_IP < sp + CTheScripts::ScriptSpace.size(); s.U("ip", (uint32_t)(in ? t->m_IP - sp : t->m_IP - t->m_BaseIP)); } // offset in script space (main.scm / mission block: the global SCM offset), streamed script: from its own base
            s.U("depth", t->m_StackDepth); s.I("wake", t->m_WakeTime);
            s.U("flags", (t->m_IsActive ? 1u : 0u) | (t->m_CondResult ? 2u : 0u) | (t->m_UsesMissionCleanup ? 4u : 0u) | (t->m_NotFlag ? 8u : 0u) | (t->m_ThisMustBeTheOnlyMissionRunning ? 16u : 0u));
            s.U("andor", t->m_AndOrState);
            for (size_t i = 0; i < t->m_LocalVars.size(); i++) { s.U("lv", (t->m_ThisMustBeTheOnlyMissionRunning ? CTheScripts::LocalVariablesForCurrentMission[i] : t->m_LocalVars[i]).uParam); }
        }
        sc = s.acc;
    }
    Acc all;
    Acc rngA;
    { Sink s; Setup(s, "rng"); s.det = nullptr; s.U("state", rng); rngA = s.acc; }
    const Acc* const parts[] = { &tm, &ck, &rngA, &pop, &pl, &cam, &peds.acc, &vehs.acc, &objs.acc };
    for (const Acc* a : parts) { all.Mix(*a); }

    std::string out;
    out.reserve(512);
    out += "F " + std::to_string(g_frame);
    out += " gf=" + std::to_string(CTimer::GetFrameCounter());
    std::snprintf(line, sizeof line, " rng=%08x", rng); out += line;
    out += " tm=" + HE(tm) + " ck=" + HE(ck) + " pop=" + HE(pop);
    out += " pl=" + HQ(pl) + " cam=" + HQ(cam);
    out += " pd=" + std::to_string(peds.n) + ":" + HQ(peds.acc);
    out += " vh=" + std::to_string(vehs.n) + ":" + HQ(vehs.acc);
    out += " ob=" + std::to_string(objs.n) + ":" + HQ(objs.acc);
    out += " all=" + HQ(all) + "\n";
    if (g_sh) { // SH1 per-frame hash file: frame randCount h_tm h_ck h_rng h_pop h_pl h_cam h_pd h_vh h_ob h_all (e hashes)
        std::fprintf(g_sh, "%u %llu %s %s %s %s %s %s %s %s %s %s", g_frame, (unsigned long long)RandCount(), HE(tm).c_str(), HE(ck).c_str(), HE(rngA).c_str(), HE(pop).c_str(), HE(pl).c_str(), HE(cam).c_str(),
            HE(peds.acc).c_str(), HE(vehs.acc).c_str(), HE(objs.acc).c_str(), HE(all).c_str());
        if (sh.parity) { std::fprintf(g_sh, " %s", HE(sc).c_str()); }
        std::fputc('\n', g_sh);
        std::fflush(g_sh);
    }
    PedModelRows(g_frame); // SH7 NOTSA_SH_PEDMODELLOG
    HandBoneRow(g_frame); // SH7B NOTSA_SH_FRUSTLOG H row
    VehLogRows(g_frame); // SH4 NOTSA_SH_VEHLOG: after the statehash line of frames 0/1
    if (dumpFrame && !dumpRows.empty()) {
        if (!g_dumpF) { g_dumpF = std::fopen(sh.dumpFile.c_str(), "w"); }
        if (g_dumpF) { std::fwrite(dumpRows.data(), 1, dumpRows.size(), g_dumpF); std::fflush(g_dumpF); }
    }
    std::fwrite(out.data(), 1, out.size(), g_f);
    if (detail) { std::fwrite(det.data(), 1, det.size(), g_f); std::fwrite(ents.data(), 1, ents.size(), g_f); }
    std::fflush(g_f);
}

void StartRecording(uint32_t seed) {
    BootSidecar121(seed); // BOOTLOG121 (NOTSA_BOOT_SIDECAR, export only): the boot state that rand() decided, BEFORE srand(seed)
    if (g_recording) CloseTrace();
    const auto& path = Cfg().trace;
    if (path.empty()) { NOTSA_LOG_WARN("rr_start: NOTSA_RR_TRACE is not set, nothing is recorded"); return; }
    g_f = std::fopen(path.c_str(), "w");
    if (!g_f) { NOTSA_LOG_ERR("rr_start: cannot open '{}'", path); return; }
    if (!g_atexit) { g_atexit = true; std::atexit([] { CloseTrace(); }); }
    RngSeed(seed);
    if (!ShCfg().file.empty()) {
        g_sh = std::fopen(ShCfg().file.c_str(), "w");
        if (g_sh) { std::fprintf(g_sh, "#SH 2 nan=canon build=%s seed=%u gprand=%d subsys=tm,ck,rng,pop,pl,cam,pd,vh,ob,all%s\n", Cfg().tag.empty() ? "unset" : Cfg().tag.c_str(), seed, GpRand() ? 1 : 0, ShCfg().parity ? ",sc" : ""); std::fflush(g_sh); }
        else { NOTSA_LOG_ERR("rr_start: cannot open NOTSA_SH_FILE '{}'", ShCfg().file); }
    }
    BootLogRow('S'); // SH5 NOTSA_SH_BOOTLOG: the state at the rr_start pump
    g_frame     = 0;
    g_recording = true;
    WriteHeader(seed);
    NOTSA_LOG_INFO("rr_start: recording to '{}' (seed {}, game frame {})", path, seed, CTimer::GetFrameCounter());
}
} // namespace

// ---------------------------------------------------------------- public API
bool     Active() { return Cfg().active; }
uint32_t Seed() { return Cfg().seed; }
uint64_t VirtualNs() { return g_vns.load(std::memory_order_relaxed); }
uint64_t VirtualMs() { return (VirtualNs() - g_vStartNs) / 1'000'000ull; }
bool     Recording() { return g_recording; }
bool VehLogWants(const void* veh) { // SH4: CCarCtrl::PossiblyRemoveVehicle rows: a recording frame in NOTSA_SH_VEHLOG_FRAMES and the slot (if NOTSA_SH_VEHLOG_SLOT is set)
    if (!VehLogFile() || !g_recording || !VehLogFrameWanted(g_frame)) return false;
    return VehLogSlot() < 0 || (veh && (int)GetVehiclePool()->GetIndex(const_cast<CVehicle*>(static_cast<const CVehicle*>(veh))) == VehLogSlot());
}
void VehLogPrv(const void* veh, const std::string& kv) {
    if (!VehLogWants(veh)) return;
    std::fprintf(VehLogFile(), "%u %llu P slot=%d %s\n", g_frame, (unsigned long long)RandCount(), (int)GetVehiclePool()->GetIndex(const_cast<CVehicle*>(static_cast<const CVehicle*>(veh))), kv.c_str()); std::fflush(VehLogFile());
}
int      LoadLogRecFrame() { return g_recording ? (int)g_frame : -1; }
uint64_t RandCountNow() { return RandCount(); }
bool     NoAudio() { static const bool v = Active() && std::getenv("NOTSA_RR_NOAUDIO") && std::getenv("NOTSA_RR_NOAUDIO")[0] == '1'; return v; }
bool     AudioStubs() { static const bool v = NoAudio() && std::getenv("NOTSA_RR_AUDIOSTUBS") && std::getenv("NOTSA_RR_AUDIOSTUBS")[0] == '1'; return v; } // CR5: CR4 NoAudio stand-ins (mission line 3 s, beat-track stepping) only for the all-missions driver

uint32_t StableId(const void* p) {
    if (!p) return 0;
    const auto id = [p](auto* pool, uint32_t tag) -> int64_t { return pool && pool->IsPtrFromPool((const typename std::remove_pointer_t<decltype(pool->GetAt(0))>*)p) ? (int64_t)((tag << 24) | (uint32_t)pool->GetIndex((const typename std::remove_pointer_t<decltype(pool->GetAt(0))>*)p)) : -1; };
    if (const auto v = id(GetPedPool(), 1); v >= 0) return (uint32_t)v;
    if (const auto v = id(GetVehiclePool(), 2); v >= 0) return (uint32_t)v;
    if (const auto v = id(GetObjectPool(), 3); v >= 0) return (uint32_t)v;
    if (const auto v = id(GetBuildingPool(), 4); v >= 0) return (uint32_t)v;
    if (const auto v = id(GetDummyPool(), 5); v >= 0) return (uint32_t)v;
    static unsigned s_Unknown = 0;
    if (s_Unknown++ < 8) { NOTSA_LOG_WARN("rr::StableId: {} is not in a known pool (static data? the offset from the module is used)", p); }
    return 0xF0000000u | ((uint32_t)((uintptr_t)p - (uintptr_t)&StableId) & 0x0FFFFFFFu);
}

// ---------------------------------------------------------------- SH5 debug logs (STATEHASH builds only)
// NOTSA_SH_AUDIOLOG=<file> [NOTSA_SH_AUDIOLOG_FRAMES=54 | a-b,c ...]: audio events and sound requests of the given RECORDED frames (frame column = the rand log's frame column).
//   Row (written when the scope EXITS, so an event row follows the rows of its own sounds; `seq` is the entry order, `depth` the nesting):
//   `frame seq depth kind event owner bank sound x rc0 rc1 draws callers`
//   kind: V CAEVehicleAudioEntity::AddAudioEvent(event,float) | P ...(event,CPhysical*) | D CAEPedAudioEntity::AddAudioEvent | R CAESoundManager::RequestNewSound (event = CAESound::m_Event) | S CAESoundManager::PlaySound (event = EventID)
//   owner = `<pool kind>:<slot>:<model>` of the audio entity's m_Entity (v = vehicle, p = ped, o = object, -:-:- none), bank = bank slot, sound = sound id (R / S rows; -1 for the events), x = the float p1 / volume (events) or the sound position x (R/S)
//   rc0 / rc1 = RandCountNow() at entry / exit, draws = rc1-rc0; callers = return addresses (offsets from StableId, hex) of 4 frames: the first is inside the logged function itself, then its callers
// NOTSA_SH_BOOTLOG=<file>: one row per game frame from the first frame the `until:control` condition holds (kind F, written at OnFrame = end of the simulation part) up to cmd:rr_start (kind S, written when the command runs, i.e. before the Idle of that frame):
//   `kind fc x y z xbits ybits zbits ts tsbits ms msNC rc vms` (CJ position / ms_fTimeStep as %.9g and raw uint32 bits, CTimer ms and NonClipped ms, rand count, virtual ms)
namespace {
struct AudioLogCfg {
    FILE* f = nullptr; std::set<int> frames; bool init = false;
    void Init() {
        if (init) return; init = true;
        const char* p = std::getenv("NOTSA_SH_AUDIOLOG");
        if (!p || !p[0]) return;
        f = std::fopen(p, "w");
        if (!f) return;
        std::fprintf(f, "# frame seq depth kind(V|P|D|R|S) event owner(kind:slot:model) bank sound x rc0 rc1 draws callers(offsets from StableId, hex) | rows are written at scope exit; see sh5.README.md\n");
        const char* fr = std::getenv("NOTSA_SH_AUDIOLOG_FRAMES"); std::string str = fr && fr[0] ? fr : "54";
        size_t i = 0;
        while (i < str.size()) {
            size_t j = str.find(',', i); if (j == std::string::npos) j = str.size();
            const std::string t = str.substr(i, j - i); i = j + 1;
            const size_t d = t.find('-');
            const int a = std::atoi(t.c_str()), b = d == std::string::npos ? a : std::atoi(t.c_str() + d + 1);
            for (int k = a; k <= b && k - a < 100000; k++) frames.insert(k);
        }
    }
};
AudioLogCfg& ALC() { static AudioLogCfg c; c.Init(); return c; }
int g_alDepth = 0, g_alSeq = 0;
}
#ifdef _WIN32
__declspec(noinline)
#endif
AudioLogScope::AudioLogScope(char kind, int event, const void* ae, int bank, int sound, float x) {
    auto& c = ALC();
    if (!c.f || !g_recording || !c.frames.count((int)g_frame) || std::this_thread::get_id() != ::notsa::msvc_crt::MainThreadId()) return;
    m_on = true; m_kind = kind; m_event = event; m_ae = ae; m_bank = bank; m_sound = sound; m_x = x; m_seq = g_alSeq++; m_depth = g_alDepth++; m_rc0 = RandCount();
#ifdef _WIN32
    void* bt[6] = {}; const USHORT n = RtlCaptureStackBackTrace(1, 4, bt, nullptr); // skip = this constructor: bt[0] = return address inside the function that declared the scope
    static const uintptr_t base = (uintptr_t)&StableId;
    for (USHORT i = 0; i < n && i < 4; i++) m_ra[i] = (uintptr_t)bt[i] - base;
#endif
}
AudioLogScope::~AudioLogScope() {
    if (!m_on) return;
    g_alDepth--;
    auto& c = ALC();
    char owner[48] = "-:-:-";
    if (m_ae) {
        if (const CEntity* e = static_cast<const CAEAudioEntity*>(m_ae)->m_Entity) {
            const uint32_t id = StableId(e);
            const char k = (id >> 24) == 1 ? 'p' : (id >> 24) == 2 ? 'v' : (id >> 24) == 3 ? 'o' : '?';
            std::snprintf(owner, sizeof owner, "%c:%u:%d", k, id & 0xFFFFFFu, (int)e->m_nModelIndex);
        }
    }
    const uint64_t rc1 = RandCount();
    std::fprintf(c.f, "%u %d %d %c %d %s %d %d %.9g %llu %llu %llu %llx,%llx,%llx,%llx\n", g_frame, m_seq, m_depth, m_kind, m_event, owner, m_bank, m_sound, (double)m_x,
        (unsigned long long)m_rc0, (unsigned long long)rc1, (unsigned long long)(rc1 - m_rc0), (unsigned long long)m_ra[0], (unsigned long long)m_ra[1], (unsigned long long)m_ra[2], (unsigned long long)m_ra[3]);
    std::fflush(c.f);
}

// SH11 NOTSA_SH_VEHMTX (see sh7log.h): pure reads, logs only vehicles in the listed pool slots at the listed recorded frames
void VehMtxLog(const char* tag, const void* entity) {
    static Sh7Log l = [] { Sh7Log x; x.Init("NOTSA_SH_VEHMTX", "NOTSA_SH_VEHMTX_FRAMES", "0", "# frame randCount M|T tag slot ... | M: all 16 floats of the matrix (right,flags,fwd,pad1,up,pad2,pos,pad3) as bits/%.9g | T: m_vecTurnSpeed x,y,z bits/%.9g"); return x; }();
    static std::set<int> slots = [] { std::set<int> s; const char* e = std::getenv("NOTSA_SH_VEHMTX_SLOTS"); std::string str = e && e[0] ? e : "2,3"; size_t b = 0; while (b <= str.size()) { size_t c = str.find(',', b); if (c == std::string::npos) c = str.size(); if (c > b) s.insert(std::atoi(str.substr(b, c - b).c_str())); b = c + 1; } return s; }();
    FILE* f = l.Get();
    if (!f || !entity || std::this_thread::get_id() != ::notsa::msvc_crt::MainThreadId()) return;
    const auto* ent = static_cast<const CEntity*>(entity);
    if (!ent->GetIsTypeVehicle()) return;
    auto* pool = GetVehiclePool();
    if (!pool) return;
    const int slot = (int)pool->GetIndex(const_cast<CVehicle*>(static_cast<const CVehicle*>(ent)));
    if (!slots.count(slot)) return;
    const unsigned long long rc = (unsigned long long)RandCount();
    if (ent->m_matrix) {
        uint32_t w[16]; static_assert(sizeof(w) == 0x40);
        std::memcpy(w, static_cast<const CMatrix*>(ent->m_matrix), sizeof(w));
        std::fprintf(f, "%d %llu M %s slot=%d", LoadLogRecFrame(), rc, tag, slot);
        for (int i = 0; i < 16; i++) { float v; std::memcpy(&v, &w[i], 4); std::fprintf(f, " %08x/%.9g", w[i], (double)v); }
        std::fprintf(f, "\n");
    } else {
        std::fprintf(f, "%d %llu M %s slot=%d nomatrix\n", LoadLogRecFrame(), rc, tag, slot);
    }
    const auto& ts = static_cast<const CVehicle*>(ent)->m_vecTurnSpeed;
    std::fprintf(f, "%d %llu T %s slot=%d x=%08x/%.9g y=%08x/%.9g z=%08x/%.9g\n", LoadLogRecFrame(), rc, tag, slot, Sh7Bits(ts.x), (double)ts.x, Sh7Bits(ts.y), (double)ts.y, Sh7Bits(ts.z), (double)ts.z);
    std::fflush(f);
}

// SH12 (see sh12log.h): pure reads only
void Sh12Name(int id, char* buf, size_t n) {
    buf[0] = 0;
    if (id < 0) { std::snprintf(buf, n, "inv"); return; }
    if (IsModelDFF(id)) { CBaseModelInfo* mi = CModelInfo::GetModelInfo(id); std::snprintf(buf, n, "dff#%d %s", id, mi ? mi->GetModelNameAsString().c_str() : "-"); }
    else if (IsModelTXD(id)) std::snprintf(buf, n, "txd#%d", ModelIdToTXD(id));
    else if (IsModelCOL(id)) std::snprintf(buf, n, "col#%d", ModelIdToCOL(id));
    else if (IsModelIPL(id)) std::snprintf(buf, n, "ipl#%d %s", ModelIdToIPL(id), CIplStore::GetIplName(ModelIdToIPL(id)));
    else if (IsModelIFP(id)) { const int r = ModelIdToIFP(id); std::snprintf(buf, n, "ifp#%d", r); }
    else std::snprintf(buf, n, "other#%d", id);
}
void Sh12Stack(char* buf, size_t n, int skip) {
    static const uintptr_t base = (uintptr_t)&StableId;
    buf[0] = 0; size_t o = 0;
#ifdef _WIN32
    void* bt[16] = {}; const USHORT c = RtlCaptureStackBackTrace((DWORD)skip + 1, 8, bt, nullptr);
    for (USHORT i = 0; i < c && o + 20 < n; i++) o += (size_t)std::snprintf(buf + o, n - o, "%s%llx", i ? "," : "", (unsigned long long)((uintptr_t)bt[i] - base));
#endif
}
void Sh12StreamState(const char* when) {
    char b[1200]; size_t o = 0;
    o += (size_t)std::snprintf(b + o, sizeof b - o, "S %s numModelsRequested=%d loadingPriority=%d veryBusy=%d numPriorityRequests=%u channelError=%d bLoadingBigModel=%d disableStreaming=%d", when, (int)CStreaming::ms_numModelsRequested, (int)CRenderer::m_loadingPriority, (int)(CRenderer::m_loadingPriority || CStreaming::ms_numModelsRequested > 5), (unsigned)CStreaming::ms_numPriorityRequests, (int)CStreaming::ms_channelError, (int)CStreaming::ms_bLoadingBigModel, (int)CStreaming::ms_disableStreaming);
    for (int c = 0; c < 2; c++) {
        auto& ch = CStreaming::ms_channel[c];
        o += (size_t)std::snprintf(b + o, sizeof b - o, " ch%d={state=%d cdStatus=%d pos=%u/%u sectors=%d tries=%d ids=", c, (int)ch.LoadStatus, (int)ch.m_nCdStreamStatus, (unsigned)ch.pos.Offset, (unsigned)ch.pos.FileID, ch.sectorCount, ch.totalTries);
        for (int i = 0; i < 16; i++) if (ch.modelIds[i] != -1) o += (size_t)std::snprintf(b + o, sizeof b - o, "%d,", ch.modelIds[i]);
        o += (size_t)std::snprintf(b + o, sizeof b - o, "}");
    }
    if (FILE* f = Sh12StreamLog()) { std::fprintf(f, "%d %llu %s %s\n", LoadLogRecFrame(), (unsigned long long)RandCount(), Sh12Stage(), b); std::fflush(f); }
}
static const char* g_sh12Pass = "-";
void Sh12SetPass(const char* p) { g_sh12Pass = p; }
void Sh12SafePos(const char* tag, const void* entity) {
    static Sh7Log l = [] { Sh7Log x; x.Init("NOTSA_SH12_SAFEPOS", "NOTSA_SH12_SAFEPOS_FRAMES", "0", "# frame randCount P tag pass slot pos/move/turn (hex bits/%.9g) + safe/stuck/static/usesCol/contacted/colProcessed/hitWall/postponed/numCollided"); return x; }();
    static std::set<int> slots = [] { std::set<int> s; const char* e = std::getenv("NOTSA_SH12_SAFEPOS_SLOTS"); std::string str = e && e[0] ? e : "3"; size_t b = 0; while (b <= str.size()) { size_t c = str.find(',', b); if (c == std::string::npos) c = str.size(); if (c > b) s.insert(std::atoi(str.substr(b, c - b).c_str())); b = c + 1; } return s; }();
    FILE* f = l.Get();
    if (!f || !entity || std::this_thread::get_id() != ::notsa::msvc_crt::MainThreadId()) return;
    const auto* ent = static_cast<const CEntity*>(entity);
    if (!ent->GetIsTypeVehicle()) return;
    auto* pool = GetVehiclePool(); if (!pool) return;
    auto* veh = const_cast<CVehicle*>(static_cast<const CVehicle*>(ent));
    const int slot = (int)pool->GetIndex(veh);
    if (!slots.count(slot)) return;
    const CVector p = veh->GetPosition(), ms = veh->m_vecMoveSpeed, ts = veh->m_vecTurnSpeed;
    auto H = [](float v) { return Sh7Bits(v); };
    std::fprintf(f, "%d %llu P %s pass=%s slot=%d pos=%08x/%.9g,%08x/%.9g,%08x/%.9g move=%08x/%.9g,%08x/%.9g,%08x/%.9g turn=%08x/%.9g,%08x/%.9g,%08x/%.9g safe=%d stuck=%d static=%d usesCol=%d contacted=%d colProcessed=%d hitWall=%d postponed=%d numCollided=%d\n", LoadLogRecFrame(), (unsigned long long)RandCount(), tag, g_sh12Pass, slot,
        H(p.x), (double)p.x, H(p.y), (double)p.y, H(p.z), (double)p.z, H(ms.x), (double)ms.x, H(ms.y), (double)ms.y, H(ms.z), (double)ms.z, H(ts.x), (double)ts.x, H(ts.y), (double)ts.y, H(ts.z), (double)ts.z,
        (int)veh->m_bIsInSafePosition, (int)veh->m_bIsStuck, (int)veh->m_bIsStatic, (int)veh->m_bUsesCollision, (int)veh->m_bHasContacted, (int)veh->m_bCollisionProcessed, (int)veh->m_bHasHitWall, (int)veh->m_bWasPostponed, (int)veh->m_nNumEntitiesCollided);
    std::fflush(f);
}
void Sh12SafePosAll(const char* tag) {
    auto* pool = GetVehiclePool(); if (!pool) return;
    for (int i = 0; i < pool->GetSize(); i++) if (CVehicle* v = pool->GetAt(i)) Sh12SafePos(tag, v);
}

// SH13 (see sh13log.h): pure reads only
void Sh13Ped(const char* where) {
    FILE* f = Sh13PedLog(); if (!f || std::this_thread::get_id() != ::notsa::msvc_crt::MainThreadId()) return;
    CPlayerPed* p = FindPlayerPed(0); if (!p || !p->m_matrix) return;
    const auto& m = p->GetMatrix();
    auto V = [&](const char* n, const CVector& v) { return std::fprintf(f, " %s=%08x/%.9g,%08x/%.9g,%08x/%.9g", n, Sh7Bits(v.x), (double)v.x, Sh7Bits(v.y), (double)v.y, Sh7Bits(v.z), (double)v.z); };
    std::fprintf(f, "%d %llu %s H %s", LoadLogRecFrame(), (unsigned long long)RandCount(), Sh12Stage(), where);
    V("R", m.GetRight()); V("F", m.GetForward()); V("U", m.GetUp()); V("P", m.GetPosition());
    const float h = p->GetHeading();
    std::fprintf(f, " rot=%08x/%.9g aim=%08x/%.9g heading=%08x/%.9g headingExt=%.17g\n", Sh7Bits(p->m_fCurrentRotation), (double)p->m_fCurrentRotation, Sh7Bits(p->m_fAimingRotation), (double)p->m_fAimingRotation, Sh7Bits(h), (double)h, (double)p->GetHeadingExt());
    std::fflush(f);
}
void Sh13Put(const char* where) {
    FILE* f = Sh13PutLog(); if (!f || std::this_thread::get_id() != ::notsa::msvc_crt::MainThreadId()) return;
    CPlayerPed* p = FindPlayerPed(0); if (!p) return;
    const int fr = LoadLogRecFrame(); const unsigned long long rc = RandCount();
    int n = 0;
    if (p->GetRwObject()) for (auto* a = RpAnimBlendClumpGetFirstAssociation(p->GetRpClump()); a; a = RpAnimBlendGetNextAssociation(a), n++) {
        std::fprintf(f, "%d %llu %s A %s anim=%d group=%d blend=%08x/%.9g delta=%08x/%.9g time=%08x/%.9g speed=%08x/%.9g flags=%#x hier=%p\n", fr, rc, Sh12Stage(), where, (int)a->m_AnimId, (int)a->m_AnimGroupId,
            Sh7Bits(a->m_BlendAmount), (double)a->m_BlendAmount, Sh7Bits(a->m_BlendDelta), (double)a->m_BlendDelta, Sh7Bits(a->m_CurrentTime), (double)a->m_CurrentTime, Sh7Bits(a->m_Speed), (double)a->m_Speed, (unsigned)a->m_Flags, (void*)a->m_BlendHier);
    }
    char b[1500]; size_t o = 0;
    auto chain = [&](CTask* t) { for (int d = 0; t && d < 8 && o + 16 < sizeof b; t = t->GetSubTask(), d++) o += (size_t)std::snprintf(b + o, sizeof b - o, "%s%d", d ? ">" : "", (int)t->GetTaskType()); };
    auto& tm = p->GetIntelligence()->GetTaskManager();
    o += (size_t)std::snprintf(b + o, sizeof b - o, "primary:");
    for (int i = 0; i < TASK_PRIMARY_MAX; i++) if (tm.m_aPrimaryTasks[i]) { o += (size_t)std::snprintf(b + o, sizeof b - o, " [%d]=", i); chain(tm.m_aPrimaryTasks[i]); }
    o += (size_t)std::snprintf(b + o, sizeof b - o, " secondary:");
    for (int i = 0; i < TASK_SECONDARY_MAX; i++) if (tm.m_aSecondaryTasks[i]) { o += (size_t)std::snprintf(b + o, sizeof b - o, " [%d]=", i); chain(tm.m_aSecondaryTasks[i]); }
    std::fprintf(f, "%d %llu %s T %s nAnims=%d pedState=%d %s\n", fr, rc, Sh12Stage(), where, n, (int)p->m_nPedState, b);
    std::fflush(f);
}
// Ryder = the first pool ped with model 290 (pool slot printed in the P row; TS slot 3 numbering may differ)
static CPed* Sh27Find() { auto* pool = GetPedPool(); for (int i = 0; i < pool->GetSize(); i++) { if (auto* q = pool->GetAt(i); q && q->m_nModelIndex == 290) return q; } return nullptr; }
bool Sh27IsRyder(const CPed* ped) { return ped && ped == Sh27Find(); }
void Sh27Foot(const CPed* ped, const char* kind, float a, float b, float c, float d, int i, unsigned long long r0, unsigned long long r1) {
    FILE* f = Sh27Log(); if (!f || std::this_thread::get_id() != ::notsa::msvc_crt::MainThreadId()) return;
    std::fprintf(f, "%d %llu %s F %s i=%d a=%08x/%.9g b=%08x/%.9g c=%08x/%.9g d=%08x/%.9g r0=%llu r1=%llu draws=%llu moveState=%d standing=%d model=%d\n", LoadLogRecFrame(), r1, Sh12Stage(), kind, i,
        Sh7Bits(a), (double)a, Sh7Bits(b), (double)b, Sh7Bits(c), (double)c, Sh7Bits(d), (double)d, r0, r1, r1 - r0, (int)ped->m_nMoveState, (int)ped->bIsStanding, (int)ped->m_nModelIndex);
    std::fflush(f);
}
void Sh27Snap(const char* where, const char* extra) {
    FILE* f = Sh27Log(); if (!f || std::this_thread::get_id() != ::notsa::msvc_crt::MainThreadId()) return;
    CPed* p = Sh27Find(); if (!p) return;
    const int fr = LoadLogRecFrame(); const unsigned long long rc = RandCount();
    std::fprintf(f, "%d %llu %s P %s %spoolSlot=%d model=%d moveState=%d animGroup=%d pedState=%d standing=%d ducking=%d pos=%08x/%.9g,%08x/%.9g,%08x/%.9g head=%08x/%.9g moveSpd=%08x/%.9g,%08x/%.9g offscreen=%d\n", fr, rc, Sh12Stage(), where, extra, (int)GetPedPool()->GetIndex(p), (int)p->m_nModelIndex, (int)p->m_nMoveState, (int)p->m_nAnimGroup, (int)p->m_nPedState,
        (int)p->bIsStanding, (int)p->bIsDucking, Sh7Bits(p->GetPosition().x), (double)p->GetPosition().x, Sh7Bits(p->GetPosition().y), (double)p->GetPosition().y, Sh7Bits(p->GetPosition().z), (double)p->GetPosition().z,
        Sh7Bits(p->m_fCurrentRotation), (double)p->m_fCurrentRotation, Sh7Bits(p->m_vecMoveSpeed.x), (double)p->m_vecMoveSpeed.x, Sh7Bits(p->m_vecMoveSpeed.y), (double)p->m_vecMoveSpeed.y, (int)p->m_bOffscreen);
    int n = 0;
    if (p->GetRwObject()) for (auto* a = RpAnimBlendClumpGetFirstAssociation(p->GetRpClump()); a; a = RpAnimBlendGetNextAssociation(a), n++) {
        std::fprintf(f, "%d %llu %s A %s anim=%d group=%d blend=%08x/%.9g delta=%08x/%.9g time=%08x/%.9g step=%08x/%.9g speed=%08x/%.9g flags=%#x total=%.9g hier=%p\n", fr, rc, Sh12Stage(), where, (int)a->m_AnimId, (int)a->m_AnimGroupId,
            Sh7Bits(a->m_BlendAmount), (double)a->m_BlendAmount, Sh7Bits(a->m_BlendDelta), (double)a->m_BlendDelta, Sh7Bits(a->m_CurrentTime), (double)a->m_CurrentTime, Sh7Bits(a->m_TimeStep), (double)a->m_TimeStep,
            Sh7Bits(a->m_Speed), (double)a->m_Speed, (unsigned)a->m_Flags, a->m_BlendHier ? (double)a->m_BlendHier->m_fTotalTime : -1.0, (void*)a->m_BlendHier);
    }
    char b[1500]; size_t o = 0;
    auto chain = [&](CTask* t) { for (int d = 0; t && d < 8 && o + 16 < sizeof b; t = t->GetSubTask(), d++) o += (size_t)std::snprintf(b + o, sizeof b - o, "%s%d", d ? ">" : "", (int)t->GetTaskType()); };
    auto& tm = p->GetIntelligence()->GetTaskManager();
    o += (size_t)std::snprintf(b + o, sizeof b - o, "primary:");
    for (int i = 0; i < TASK_PRIMARY_MAX; i++) if (tm.m_aPrimaryTasks[i]) { o += (size_t)std::snprintf(b + o, sizeof b - o, " [%d]=", i); chain(tm.m_aPrimaryTasks[i]); }
    o += (size_t)std::snprintf(b + o, sizeof b - o, " secondary:");
    for (int i = 0; i < TASK_SECONDARY_MAX; i++) if (tm.m_aSecondaryTasks[i]) { o += (size_t)std::snprintf(b + o, sizeof b - o, " [%d]=", i); chain(tm.m_aSecondaryTasks[i]); }
    std::fprintf(f, "%d %llu %s T %s nAnims=%d %s\n", fr, rc, Sh12Stage(), where, n, b);
    std::fflush(f);
}
void Sh27Upd(void* clump, float step, bool onScreen, bool post) {
    FILE* f = Sh27Log(); if (!f) return;
    CPed* p = Sh27Find(); if (!p || !p->GetRwObject() || (void*)p->GetRpClump() != clump) return;
    char ex[96]; std::snprintf(ex, sizeof ex, "step=%08x/%.9g onScreen=%d ", Sh7Bits(step), (double)step, (int)onScreen);
    Sh27Snap(post ? "updPost" : "updPre", ex);
}
void Sh20Pad(const char* where) {
    FILE* f = Sh13PutLog(); if (!f || std::this_thread::get_id() != ::notsa::msvc_crt::MainThreadId()) return;
    CPad* pad = CPad::GetPad(0); if (!pad) return;
    std::fprintf(f, "%d %llu %s P %s tri new=%d old=%d mode=%d disableCtrls=%d disableEnterCar=%d\n", LoadLogRecFrame(), (unsigned long long)RandCount(), Sh12Stage(), where,
        (int)pad->NewState.ButtonTriangle, (int)pad->OldState.ButtonTriangle, (int)pad->Mode, (int)pad->DisablePlayerControls, (int)pad->bDisablePlayerEnterCar);
    std::fflush(f);
}
void Sh20Hold(const CTaskSimpleHoldEntity* t, const CPed* ped, int phase) {
    FILE* f = Sh13PutLog(); if (!f || std::this_thread::get_id() != ::notsa::msvc_crt::MainThreadId()) return;
    if (ped != FindPlayerPed(0)) return;
    CPad* pad = FindPlayerPed(0)->GetPadFromPlayer();
    std::fprintf(f, "%d %llu %s H %s phase=%s taskType=%d animGroup=%d exitVehJustDown=%d hasAssoc=%d entityDropped=%d\n", LoadLogRecFrame(), (unsigned long long)RandCount(), Sh12Stage(), phase == 0 ? "ProcessPed" : phase == 1 ? "EventScriptCommandAdded" : "StartAnim",
        phase == 0 ? "enter" : phase == 1 ? "added" : "start", (int)t->GetTaskType(), (int)t->m_nAnimGroupId, pad ? (int)pad->ExitVehicleJustDown() : -1, t->m_pAnimBlendAssociation != nullptr, (int)t->m_bEntityDropped);
    std::fflush(f);
}
void Sh20Event(const CPed* ped) {
    FILE* f = Sh13PutLog(); if (!f || std::this_thread::get_id() != ::notsa::msvc_crt::MainThreadId()) return;
    if (ped != FindPlayerPed(0)) return;
    auto& ig = *ped->GetIntelligence();
    char b[400] = ""; size_t o = 0;
    for (auto* e : ig.GetEventGroup().GetEvents()) if (e && o + 16 < sizeof b) o += (size_t)std::snprintf(b + o, sizeof b - o, " %d", (int)e->GetEventType());
    CTask* pt = ig.GetTaskManager().GetTaskPrimary(TASK_PRIMARY_PRIMARY);
    std::fprintf(f, "%d %llu %s E afterHandleEvents eventCount=%d events:%s primaryPrimary=%d\n", LoadLogRecFrame(), (unsigned long long)RandCount(), Sh12Stage(), (int)ig.GetEventGroup().GetEvents().size(), b, pt ? (int)pt->GetTaskType() : -1);
    std::fflush(f);
}
void Sh20Bmx(const char* where) {
    FILE* f = Sh20BmxLog(); if (!f || std::this_thread::get_id() != ::notsa::msvc_crt::MainThreadId()) return;
    auto* pool = GetVehiclePool(); if (!pool) return;
    auto V3 = [&](const CVector& v) { std::fprintf(f, "%08x/%.9g,%08x/%.9g,%08x/%.9g", Sh7Bits(v.x), (double)v.x, Sh7Bits(v.y), (double)v.y, Sh7Bits(v.z), (double)v.z); };
    auto Fl = [&](float x) { std::fprintf(f, "%08x/%.9g", Sh7Bits(x), (double)x); };
    for (int slot : { 2, 4 }) {
        CVehicle* v = pool->GetAt(slot); if (!v) { std::fprintf(f, "%d %llu %s M %s slot=%d (empty)\n", LoadLogRecFrame(), (unsigned long long)RandCount(), Sh12Stage(), where, slot); continue; }
        if (slot == 4 && v->m_matrix) {
            std::fprintf(f, "%d %llu %s M %s slot=4 model=%d right=", LoadLogRecFrame(), (unsigned long long)RandCount(), Sh12Stage(), where, (int)v->GetModelIndex());
            V3(v->GetMatrix().GetRight()); std::fprintf(f, " fwd="); V3(v->GetMatrix().GetForward()); std::fprintf(f, " up="); V3(v->GetMatrix().GetUp()); std::fprintf(f, " pos="); V3(v->GetMatrix().GetPosition()); std::fprintf(f, "\n");
        }
        if (slot == 2) {
            std::fprintf(f, "%d %llu %s B %s slot=2 model=%d isBike=%d fakePhysics=%d colProcessed=%d status=%d move=", LoadLogRecFrame(), (unsigned long long)RandCount(), Sh12Stage(), where, (int)v->GetModelIndex(), (int)v->IsBike(), (int)v->m_nFakePhysics, (int)v->vehicleFlags.bVehicleColProcessed, (int)v->GetStatus());
            V3(v->m_vecMoveSpeed); std::fprintf(f, " turn="); V3(v->m_vecTurnSpeed);
            std::fprintf(f, " flagsBits=%08x", (unsigned)reinterpret_cast<const uint32*>(&v->vehicleFlags)[0]);
            if (v->IsBike()) { auto* b = v->AsBike(); for (int i = 0; i < 4; i++) { std::fprintf(f, " wheelRatio%d=", i); Fl(b->m_aWheelRatios[i]); } for (int i = 0; i < 4; i++) { std::fprintf(f, " ratioHist%d=", i); Fl(b->m_aRatioHistory[i]); } }
            std::fprintf(f, "\n");
        }
    }
    std::fflush(f);
}
void Sh21Bmx(const CPhysical* self, const char* where, int extra) {
    FILE* f = Sh21BmxPcLog(); if (!f || std::this_thread::get_id() != ::notsa::msvc_crt::MainThreadId()) return;
    auto* pool = GetVehiclePool(); if (!pool) return;
    CVehicle* v = pool->GetAt(2); if (!v || static_cast<const CPhysical*>(v) != self) return;
    auto V3 = [&](const CVector& q) { std::fprintf(f, "%08x/%.9g,%08x/%.9g,%08x/%.9g", Sh7Bits(q.x), (double)q.x, Sh7Bits(q.y), (double)q.y, Sh7Bits(q.z), (double)q.z); };
    std::fprintf(f, "%d %llu %s Z %s%s | move=", LoadLogRecFrame(), (unsigned long long)RandCount(), Sh12Stage(), where, extra == 1 ? "(exit)" : "");
    V3(v->m_vecMoveSpeed); std::fprintf(f, " turn="); V3(v->m_vecTurnSpeed);
    std::fprintf(f, " fake=%d col=%d status=%d dontApply=%d disMove=%d pos=", (int)v->m_nFakePhysics, (int)v->vehicleFlags.bVehicleColProcessed, (int)v->GetStatus(), (int)v->physicalFlags.bDontApplySpeed, (int)v->physicalFlags.bDisableMoveForce);
    V3(v->GetPosition()); std::fprintf(f, "\n"); std::fflush(f);
}
void Sh21Vals(const CPhysical* self, const char* where, float a, float b, float c, float d) {
    FILE* f = Sh21BmxPcLog(); if (!f || std::this_thread::get_id() != ::notsa::msvc_crt::MainThreadId()) return;
    auto* pool = GetVehiclePool(); if (!pool) return;
    CVehicle* v = pool->GetAt(2); if (!v || static_cast<const CPhysical*>(v) != self) return;
    std::fprintf(f, "%d %llu %s Z %s | vals=%08x/%.9g,%08x/%.9g,%08x/%.9g,%08x/%.9g turn=%08x/%.9g,%08x/%.9g,%08x/%.9g\n", LoadLogRecFrame(), (unsigned long long)RandCount(), Sh12Stage(), where,
        Sh7Bits(a), (double)a, Sh7Bits(b), (double)b, Sh7Bits(c), (double)c, Sh7Bits(d), (double)d, Sh7Bits(v->m_vecTurnSpeed.x), (double)v->m_vecTurnSpeed.x, Sh7Bits(v->m_vecTurnSpeed.y), (double)v->m_vecTurnSpeed.y, Sh7Bits(v->m_vecTurnSpeed.z), (double)v->m_vecTurnSpeed.z);
    std::fflush(f);
}
// SH22 R3: pickup object create / free / scan rows
void Sh22Pick(const char* ev, const CPickup* p, const CObject* obj) {
    FILE* f = Sh22PickLog(); if (!f || std::this_thread::get_id() != ::notsa::msvc_crt::MainThreadId() || !p) return;
    char st[200]; Sh12Stack(st, sizeof st, 1);
    const CVector pos = const_cast<CPickup*>(p)->GetPosn();
    const int slot = (int)(p - CPickups::aPickUps.data());
    std::fprintf(f, "%d %u %llu %s %s slot=%d model=%d type=%d pos=%.9g,%.9g,%.9g bits=%08x,%08x,%08x disabled=%d visible=%d obj=%s objModel=%d camera=%.9g,%.9g,%.9g stage=%s callers=%s\n", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), ev, ev[0] == 'C' ? (obj ? "created" : "none") : "freed",
        slot, (int)p->m_nModelIndex, (int)p->m_nPickupType, (double)pos.x, (double)pos.y, (double)pos.z, Sh7Bits(pos.x), Sh7Bits(pos.y), Sh7Bits(pos.z), (int)p->m_nFlags.bDisabled, (int)p->m_nFlags.bVisible, obj ? "yes" : "no", obj ? (int)obj->m_nModelIndex : -1,
        (double)TheCamera.GetPosition().x, (double)TheCamera.GetPosition().y, (double)TheCamera.GetPosition().z, Sh12Stage(), st);
    std::fflush(f);
}
void Sh22PickScan(const char* where) {
    FILE* f = Sh22PickLog(); if (!f || std::this_thread::get_id() != ::notsa::msvc_crt::MainThreadId()) return;
    static const CObject* last[620] = {}; static bool listed = false;
    const int fr = LoadLogRecFrame();
    if (fr >= 0 && !listed && std::strcmp(where, "UpdateStart") == 0) {
        listed = true;
        for (int i = 0; i < 620; i++) {
            auto& p = CPickups::aPickUps[i]; if (p.m_nPickupType == PICKUP_NONE) continue;
            const CVector pos = p.GetPosn();
            std::fprintf(f, "%d %u %llu L slot=%d type=%d model=%d pos=%.9g,%.9g,%.9g disabled=%d visible=%d object=%s objModel=%d\n", fr, (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), i, (int)p.m_nPickupType, (int)p.m_nModelIndex, (double)pos.x, (double)pos.y, (double)pos.z, (int)p.m_nFlags.bDisabled, (int)p.m_nFlags.bVisible, p.m_pObject ? "yes" : "no", p.m_pObject ? (int)p.m_pObject->m_nModelIndex : -1);
        }
        std::fflush(f);
    }
    for (int i = 0; i < 620; i++) {
        auto& p = CPickups::aPickUps[i];
        if (last[i] != p.m_pObject) { // object pointer changed since the previous scan (hooked C/F rows of the same slot+fc explain it; an X without one = an unhooked site)
            const CVector pos = p.GetPosn();
            std::fprintf(f, "%d %u %llu X scan=%s slot=%d type=%d model=%d pos=%.9g,%.9g,%.9g obj %s->%s objModel=%d stage=%s\n", fr, (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), where, i, (int)p.m_nPickupType, (int)p.m_nModelIndex, (double)pos.x, (double)pos.y, (double)pos.z, last[i] ? "yes" : "no", p.m_pObject ? "yes" : "no", p.m_pObject ? (int)p.m_pObject->m_nModelIndex : -1, Sh12Stage());
            last[i] = p.m_pObject;
        }
    }
    std::fflush(f);
}
// SH22 R4
void Sh22Avgn(const CBike* b, const char* where) {
    FILE* f = Sh22AvgnLog(); if (!f || std::this_thread::get_id() != ::notsa::msvc_crt::MainThreadId() || !b) return;
    auto* pool = GetVehiclePool(); if (!pool || pool->GetAt(2) != static_cast<const CVehicle*>(b)) return;
    static int rows = 0; if (rows++ > 20000) return;
    const auto& n = b->m_vecAveGroundNormal;
    std::fprintf(f, "%d %u %llu %s Z %s | avgn=%08x/%.9g,%08x/%.9g,%08x/%.9g contactWheels=%d right.z=%08x/%.9g\n", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), Sh12Stage(), where,
        Sh7Bits(n.x), (double)n.x, Sh7Bits(n.y), (double)n.y, Sh7Bits(n.z), (double)n.z, (int)b->m_nNoOfContactWheels, Sh7Bits(b->GetRight().z), (double)b->GetRight().z);
    std::fflush(f);
}
// SH22 R5
static bool Sh22IsIdle3(const CAnimBlendAssociation* a) { return a && (int)a->m_AnimGroupId == 69 && (int)a->m_AnimId == 3; }
static void Sh22AssocRow(FILE* f, const char* kind, const char* ev, const CAnimBlendAssociation* a) {
    std::fprintf(f, "%d %u %llu %s %s%s%s assoc=%p anim=%d group=%d blend=%08x/%.9g delta=%08x/%.9g time=%08x/%.9g speed=%08x/%.9g flags=%#x\n", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), Sh12Stage(), kind, ev[0] ? " " : "", ev, (const void*)a, (int)a->m_AnimId, (int)a->m_AnimGroupId,
        Sh7Bits(a->m_BlendAmount), (double)a->m_BlendAmount, Sh7Bits(a->m_BlendDelta), (double)a->m_BlendDelta, Sh7Bits(a->m_CurrentTime), (double)a->m_CurrentTime, Sh7Bits(a->m_Speed), (double)a->m_Speed, (unsigned)a->m_Flags);
}
void Sh22IdleEvent(const char* ev, const CAnimBlendAssociation* a) {
    FILE* f = Sh22IdleFile(); if (!f || LoadLogRecFrame() < 0 || !Sh22IsIdle3(a) || std::this_thread::get_id() != ::notsa::msvc_crt::MainThreadId()) return;
    char st[200]; Sh12Stack(st, sizeof st, 1);
    Sh22AssocRow(f, "E", ev, a); std::fprintf(f, "  callers=%s\n", st); std::fflush(f);
}
void Sh22IdleFrame() {
    FILE* f = Sh22IdleFile(); const int fr = LoadLogRecFrame(); if (!f || fr < 20000 || fr > 22550 || std::this_thread::get_id() != ::notsa::msvc_crt::MainThreadId()) return;
    CPlayerPed* p = FindPlayerPed(0); const CAnimBlendAssociation* found = nullptr;
    if (p && p->GetRwObject()) for (auto* a = RpAnimBlendClumpGetFirstAssociation(p->GetRpClump()); a; a = RpAnimBlendGetNextAssociation(a)) if (Sh22IsIdle3(a)) { found = a; break; }
    static const CAnimBlendAssociation* prev = nullptr;
    if (found != prev) { std::fprintf(f, "%d %u %llu %s N %s assoc=%p (was %p)\n", fr, (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), Sh12Stage(), found ? "NEW" : "GONE", (const void*)found, (const void*)prev); prev = found; }
    if (found) Sh22AssocRow(f, "I", "", found); else std::fprintf(f, "%d %u %llu %s I none\n", fr, (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), Sh12Stage());
    std::fflush(f);
}
// SH23 R6: GenerateNewOne rows (script thread + ip, or C++ caller stack)
void Sh23Pick(unsigned modelId, int type, unsigned ammo, unsigned moneyPerDay, bool isEmpty, float x, float y, float z, int slot, unsigned ret) {
    FILE* f = Sh23PickLog(); const int fr = LoadLogRecFrame();
    const void*& hint = Sh23ScriptHint(); const auto* S = (const CRunningScript*)hint; hint = nullptr;
    if (!f || std::this_thread::get_id() != ::notsa::msvc_crt::MainThreadId() || !(CTimer::GetFrameCounter() <= 300 || fr == 0)) return;
    char st[200]; Sh12Stack(st, sizeof st, 1); char who[96];
    if (S) std::snprintf(who, sizeof who, "script=%.8s ip=%#x", (const char*)S->m_szName, (unsigned)(S->m_IP - S->m_BaseIP)); else std::snprintf(who, sizeof who, "script=none");
    const bool created = slot >= 0 && slot < 620 && CPickups::aPickUps[slot].m_pObject;
    std::fprintf(f, "%d %u %llu G %s model=%u type=%d slot=%d ret=%#x pos=%.9g,%.9g,%.9g bits=%08x,%08x,%08x ammo=%u moneyPerDay=%u isEmpty=%d object=%s stage=%s callers=%s\n", fr, (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), who, modelId, type, slot, ret,
        (double)x, (double)y, (double)z, Sh7Bits(x), Sh7Bits(y), Sh7Bits(z), ammo, moneyPerDay, (int)isEmpty, created ? "yes" : "no", Sh12Stage(), st);
    std::fflush(f);
}
// SH23 R7: CJ position per frame
void Sh23Cj() {
    FILE* f = Sh23CjLog(); if (!f || std::this_thread::get_id() != ::notsa::msvc_crt::MainThreadId()) return;
    CPlayerPed* p = FindPlayerPed(0); if (!p) return;
    const CVector pos = p->GetPosition(); const auto& ms = p->m_vecMoveSpeed;
    const CTask* pri = p->GetTaskManager().GetTaskPrimary(TASK_PRIMARY_PRIMARY); const CTask* act = p->GetTaskManager().GetSimplestActiveTask();
    std::fprintf(f, "%d %u %llu %s pos=%.9g,%.9g,%.9g bits=%08x,%08x,%08x heading=%08x/%.9g rot=%08x/%.9g aim=%08x/%.9g moveState=%d primaryTask=%d simplest=%d moveSpeed=%08x/%.9g,%08x/%.9g,%08x/%.9g animShift=%08x/%.9g,%08x/%.9g\n", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), Sh12Stage(),
        (double)pos.x, (double)pos.y, (double)pos.z, Sh7Bits(pos.x), Sh7Bits(pos.y), Sh7Bits(pos.z), Sh7Bits(p->GetHeading()), (double)p->GetHeading(), Sh7Bits(p->m_fCurrentRotation), (double)p->m_fCurrentRotation, Sh7Bits(p->m_fAimingRotation), (double)p->m_fAimingRotation,
        (int)p->m_nMoveState, pri ? (int)pri->GetTaskType() : -1, act ? (int)act->GetTaskType() : -1,
        Sh7Bits(ms.x), (double)ms.x, Sh7Bits(ms.y), (double)ms.y, Sh7Bits(ms.z), (double)ms.z, Sh7Bits(p->m_vecAnimMovingShiftLocal.x), (double)p->m_vecAnimMovingShiftLocal.x, Sh7Bits(p->m_vecAnimMovingShiftLocal.y), (double)p->m_vecAnimMovingShiftLocal.y);
    std::fflush(f);
}
// SH24 R8: m_CountDownToPedsAtStart writes
void Sh24Cd(const char* where, int oldv, int newv) {
    FILE* f = Sh24CdLog(); if (!f || std::this_thread::get_id() != ::notsa::msvc_crt::MainThreadId()) return;
    char st[200]; Sh12Stack(st, sizeof st, 1);
    std::fprintf(f, "%d %u %llu %s W %s old=%d new=%d carsAtStart=%d gameState=%d callers=%s\n", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), Sh12Stage(), where, oldv, newv, (int)CCarCtrl::CountDownToCarsAtStart, (int)CGameLogic::GameState, st);
    std::fflush(f);
}
void Sh24CdFrame() {
    FILE* f = Sh24CdLog(); const int fr = LoadLogRecFrame(); if (!f || fr < 3120 || std::this_thread::get_id() != ::notsa::msvc_crt::MainThreadId()) return;
    std::fprintf(f, "%d %u %llu %s V countDownToPedsAtStart=%d carsAtStart=%d gameState=%d totalPeds=%d\n", fr, (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), Sh12Stage(), (int)CPopulation::m_CountDownToPedsAtStart, (int)CCarCtrl::CountDownToCarsAtStart, (int)CGameLogic::GameState, (int)CPopulation::ms_nTotalPeds);
    std::fflush(f);
}
// SH24 R9: object description (pool + slot, model, matrix + bits, flags)
void Sh24ObjDesc(char* b, size_t n, const CObject* o) {
    if (!o) { std::snprintf(b, n, "obj=null"); return; }
    auto* pool = GetObjectPool();
    const CVector& p = o->GetPosition(); const CVector& r = o->GetRight(); const CVector& fw = o->GetForward(); const CVector& u = o->GetUp();
    uint32_t pf = 0; static_assert(sizeof(o->physicalFlags) == 4); std::memcpy(&pf, &o->physicalFlags, 4);
    std::snprintf(b, n, "obj=%p slot=%d model=%d pos=%.9g,%.9g,%.9g bits=%08x,%08x,%08x right=%.9g,%.9g,%.9g bits=%08x,%08x,%08x fwd=%.9g,%.9g,%.9g bits=%08x,%08x,%08x up=%.9g,%.9g,%.9g bits=%08x,%08x,%08x hasMatrix=%d entFlags=%08x physFlags=%08x bDisableMoveForce=%d bCollidable=%d bDisableCollisionForce=%d bUsesCollision=%d",
        (const void*)o, pool ? (int)pool->GetIndex(const_cast<CObject*>(o)) : -1, (int)o->GetModelIndex(),
        (double)p.x, (double)p.y, (double)p.z, Sh7Bits(p.x), Sh7Bits(p.y), Sh7Bits(p.z), (double)r.x, (double)r.y, (double)r.z, Sh7Bits(r.x), Sh7Bits(r.y), Sh7Bits(r.z),
        (double)fw.x, (double)fw.y, (double)fw.z, Sh7Bits(fw.x), Sh7Bits(fw.y), Sh7Bits(fw.z), (double)u.x, (double)u.y, (double)u.z, Sh7Bits(u.x), Sh7Bits(u.y), Sh7Bits(u.z),
        (int)(o->m_matrix != nullptr), (unsigned)o->m_nFlags, pf, (int)o->physicalFlags.bDisableMoveForce, (int)o->physicalFlags.bCollidable, (int)o->physicalFlags.bDisableCollisionForce, (int)o->m_bUsesCollision);
}
void Sh24Door(const char* ev, const CTaskComplexGotoDoorAndOpen* t, const CPed* ped) {
    FILE* f = Sh24DoorLog(); if (!f || !t || std::this_thread::get_id() != ::notsa::msvc_crt::MainThreadId()) return;
    char b[1200]; Sh24ObjDesc(b, sizeof b, t->m_Object);
    const CVector pp = ped ? ped->GetPosition() : CVector{};
    std::fprintf(f, "%d %u %llu %s D %s task=%p ped=%.9g,%.9g,%.9g bits=%08x,%08x,%08x start(before)=%.9g,%.9g,%.9g end(before)=%.9g,%.9g,%.9g flags=%02x %s\n", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), Sh12Stage(), ev, (const void*)t,
        (double)pp.x, (double)pp.y, (double)pp.z, Sh7Bits(pp.x), Sh7Bits(pp.y), Sh7Bits(pp.z), (double)t->m_Start.x, (double)t->m_Start.y, (double)t->m_Start.z, (double)t->m_End.x, (double)t->m_End.y, (double)t->m_End.z, (unsigned)t->m_nFlags, b);
    std::fflush(f);
}
// per frame: CJ position/aim + primary task chain, GotoDoor start/end bits, GoToPoint target
void Sh24DoorFrame() {
    FILE* f = Sh24DoorLog(); if (!f || std::this_thread::get_id() != ::notsa::msvc_crt::MainThreadId()) return;
    CPlayerPed* p = FindPlayerPed(0); if (!p) return;
    const CVector pos = p->GetPosition();
    char chain[200]; size_t o = 0; chain[0] = 0;
    char extra[500]; extra[0] = 0;
    for (CTask* t = p->GetTaskManager().GetTaskPrimary(TASK_PRIMARY_PRIMARY); t && o + 16 < sizeof chain; t = t->GetSubTask()) {
        o += (size_t)std::snprintf(chain + o, sizeof chain - o, "%s%d", o ? ">" : "", (int)t->GetTaskType());
        if (t->GetTaskType() == TASK_COMPLEX_GOTO_DOOR_AND_OPEN) {
            auto* d = static_cast<CTaskComplexGotoDoorAndOpen*>(t);
            std::snprintf(extra, sizeof extra, " door{obj=%p start=%.9g,%.9g,%.9g bits=%08x,%08x,%08x end=%.9g,%.9g,%.9g bits=%08x,%08x,%08x flags=%02x}", (const void*)d->m_Object, (double)d->m_Start.x, (double)d->m_Start.y, (double)d->m_Start.z, Sh7Bits(d->m_Start.x), Sh7Bits(d->m_Start.y), Sh7Bits(d->m_Start.z),
                (double)d->m_End.x, (double)d->m_End.y, (double)d->m_End.z, Sh7Bits(d->m_End.x), Sh7Bits(d->m_End.y), Sh7Bits(d->m_End.z), (unsigned)d->m_nFlags);
        }
    }
    std::fprintf(f, "%d %u %llu %s F pos=%.9g,%.9g,%.9g bits=%08x,%08x,%08x aim=%08x/%.9g rot=%08x/%.9g moveState=%d chain=%s%s\n", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), Sh12Stage(),
        (double)pos.x, (double)pos.y, (double)pos.z, Sh7Bits(pos.x), Sh7Bits(pos.y), Sh7Bits(pos.z), Sh7Bits(p->m_fAimingRotation), (double)p->m_fAimingRotation, Sh7Bits(p->m_fCurrentRotation), (double)p->m_fCurrentRotation, (int)p->m_nMoveState, chain, extra);
    std::fflush(f);
}
// inside CTaskSimpleGoToPoint::ProcessPed, player only: target, distance vector, normalised direction (+bits), aim result
void Sh24Goto(const CTaskSimpleGoToPoint* t, const CPed* ped, float dx, float dy, float nx, float ny, bool aimSet) {
    FILE* f = Sh24DoorLog(); if (!f || !ped || !ped->IsPlayer() || std::this_thread::get_id() != ::notsa::msvc_crt::MainThreadId()) return;
    const CVector pp = ped->GetPosition(); const CVector& tp = t->m_vecTargetPoint;
    std::fprintf(f, "%d %u %llu %s G target=%.9g,%.9g,%.9g bits=%08x,%08x,%08x ped=%.9g,%.9g,%.9g bits=%08x,%08x,%08x dist=%.9g,%.9g bits=%08x,%08x dir=%.9g,%.9g bits=%08x,%08x radius=%.9g moveState=%d aimSet=%d aimAfter=%08x/%.9g flags=%02x lastPedPos=%.9g,%.9g,%.9g\n", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), Sh12Stage(),
        (double)tp.x, (double)tp.y, (double)tp.z, Sh7Bits(tp.x), Sh7Bits(tp.y), Sh7Bits(tp.z), (double)pp.x, (double)pp.y, (double)pp.z, Sh7Bits(pp.x), Sh7Bits(pp.y), Sh7Bits(pp.z),
        (double)dx, (double)dy, Sh7Bits(dx), Sh7Bits(dy), (double)nx, (double)ny, Sh7Bits(nx), Sh7Bits(ny), (double)t->m_fRadius, (int)t->m_moveState, (int)aimSet, Sh7Bits(ped->m_fAimingRotation), (double)ped->m_fAimingRotation, (unsigned)t->m_GoToPointFlags, (double)t->m_vecLastPedPos.x, (double)t->m_vecLastPedPos.y, (double)t->m_vecLastPedPos.z);
    std::fflush(f);
}
void Sh13VehDump(const char* where) {
    FILE* f = Sh13VehLog(); if (!f || std::this_thread::get_id() != ::notsa::msvc_crt::MainThreadId()) return;
    auto* pool = GetVehiclePool(); if (!pool) return;
    auto V3 = [&](const CVector& v) { std::fprintf(f, "%08x/%.9g,%08x/%.9g,%08x/%.9g", Sh7Bits(v.x), (double)v.x, Sh7Bits(v.y), (double)v.y, Sh7Bits(v.z), (double)v.z); };
    for (int i = 0; i < pool->GetSize(); i++) {
        CVehicle* v = pool->GetAt(i); if (!v) continue;
        CBaseModelInfo* mi = CModelInfo::GetModelInfo(v->GetModelIndex());
        std::fprintf(f, "%d %llu %s V %s slot=%d model=%d name=%s pos=", LoadLogRecFrame(), (unsigned long long)RandCount(), Sh12Stage(), where, i, (int)v->GetModelIndex(), mi ? mi->GetModelNameAsString().c_str() : "-");
        if (v->m_matrix) { V3(v->GetMatrix().GetPosition()); std::fprintf(f, " right="); V3(v->GetMatrix().GetRight()); std::fprintf(f, " fwd="); V3(v->GetMatrix().GetForward()); std::fprintf(f, " up="); V3(v->GetMatrix().GetUp()); } else { V3(v->GetPosition()); std::fprintf(f, " (no matrix)"); }
        std::fprintf(f, " move="); V3(v->m_vecMoveSpeed); std::fprintf(f, " turn="); V3(v->m_vecTurnSpeed);
        std::fprintf(f, " status=%d created=%d driver=%d\n", (int)v->GetStatus(), (int)v->m_nCreatedBy, v->m_pDriver ? (int)GetPedPool()->GetIndex(v->m_pDriver) : -1);
    }
    std::fflush(f);
}
void Sh13PopPoll(const char* where, bool stack) {
    FILE* f = Sh13PopCntLog(); if (!f || std::this_thread::get_id() != ::notsa::msvc_crt::MainThreadId()) return;
    static uint32_t last[32]; static int lastFrame = -2;
    uint32_t cur[32] = {}; int k = 0;
    cur[k++] = CPopulation::ms_nNumCivMale; cur[k++] = CPopulation::ms_nNumCivFemale; cur[k++] = CPopulation::ms_nNumCop; cur[k++] = CPopulation::ms_nNumEmergency; cur[k++] = CPopulation::ms_nNumDealers;
    for (size_t i = 0; i < CPopulation::ms_nNumGang.size() && k < 24; i++) cur[k++] = CPopulation::ms_nNumGang[i];
    cur[k++] = CPopulation::ms_nTotalPeds; cur[k++] = CPopulation::ms_nTotalGangPeds; cur[k++] = CPopulation::ms_nTotalCivPeds; cur[k++] = CPopulation::ms_nTotalCarPassengerPeds; cur[k++] = CPopulation::ms_nTotalMissionPeds; cur[k++] = (uint32_t)CPopulation::m_CountDownToPedsAtStart;
    const int fr = LoadLogRecFrame(); const bool changed = std::memcmp(cur, last, sizeof cur) != 0, first = fr != lastFrame;
    if (!changed && !first) return;
    char st[200] = ""; if (stack || first) Sh12Stack(st, sizeof st, 1);
    std::fprintf(f, "%d %llu %s N %s changed=%d |", fr, (unsigned long long)RandCount(), Sh12Stage(), where, (int)changed);
    for (int i = 0; i < k; i++) std::fprintf(f, " %u", cur[i]);
    std::fprintf(f, " | %s\n", st); std::fflush(f);
    std::memcpy(last, cur, sizeof cur); lastFrame = fr;
}

void Sh13PopPollMark(const char* w) { if (Sh13PopCntLog()) Sh13PopPoll(w, false); }
// BOOTLOG (NOTSA_BOOTLOG_CAM=<file>, NOTSA_BOOTLOG_GCCC2=<file>, NOTSA_BOOTLOG_RAND=lo-hi): boot-time (before rr_start) camera and car-creation rows, log only
static void BootCamRow(FILE* f, const char* tag) {
    const auto& c = TheCamera; const auto pos = c.GetPosition(); const auto fwd = c.GetForward();
    float m[16]; std::memcpy(m, &c.m_mMatInverse, sizeof m); // CMatrix: right,pad,forward,pad,up,pad,pos,pad (16 floats at offset 0)
    std::fprintf(f, "%s fc=%u rand=%llu pos=%.9g,%.9g,%.9g front=%.9g,%.9g,%.9g inv=", tag, CTimer::GetFrameCounter(), (unsigned long long)RandCount(), pos.x, pos.y, pos.z, fwd.x, fwd.y, fwd.z);
    for (int i = 0; i < 16; i++) std::fprintf(f, "%s%.9g", i ? "," : "", m[i]);
    std::fprintf(f, " near=%.9g far=%.9g fov=%.9g aspect=%.9g mirror=%d norms=", CDraw::GetNearClipZ(), CDraw::GetFarClipZ(), CDraw::GetFOV(), CDraw::GetAspectRatio(), (int)c.m_bMirrorActive);
    for (int i = 0; i < 4; i++) std::fprintf(f, "%s%.9g,%.9g,%.9g", i ? ";" : "", c.m_avecFrustumNormals[i].x, c.m_avecFrustumNormals[i].y, c.m_avecFrustumNormals[i].z);
    std::fputc(10, f); std::fflush(f);
}
static FILE* BootLogFile(const char* env, FILE*& f, bool& init) {
    if (!init) { init = true; const char* p = std::getenv(env); if (p && p[0]) f = std::fopen(p, "w"); }
    return (f && !g_recording && std::this_thread::get_id() == ::notsa::msvc_crt::MainThreadId()) ? f : nullptr;
}
void BootLogFrame() { // OnFrame: one row per boot frame (end of the simulation part)
    static FILE* f = nullptr; static bool init = false;
    if (FILE* h = BootLogFile("NOTSA_BOOTLOG_CAM", f, init)) BootCamRow(h, "F");
}
// BOOTLOG2 (NOTSA_BOOTLOG_CUT=<file> fc 380-400, NOTSA_BOOTLOG_CAM2=<file> fc 380-480): cutscene flags, pool counts, ProcessControl list, camera + area, SF LOD streaming requests. Log only.
static bool BootWin(uint32_t lo, uint32_t hi) { const uint32_t fc = CTimer::GetFrameCounter(); return fc >= lo && fc <= hi; }
static FILE* BootLog2File(const char* env, FILE*& f, bool& init, uint32_t lo, uint32_t hi) { FILE* h = BootLogFile(env, f, init); return h && BootWin(lo, hi) ? h : nullptr; }
void BootLogWorld() { // CWorld::Process entry
    static FILE* f = nullptr; static bool init = false;
    if (FILE* h = BootLog2File("NOTSA_BOOTLOG_CUT", f, init, 380, 400)) {
        std::fprintf(h, "W fc=%u rand=%llu csOnly=%d csRunning=%d csProcessing=%d peds=%d vehs=%d cutObjs=%d\n", CTimer::GetFrameCounter(), (unsigned long long)RandCount(), (int)CWorld::bProcessCutsceneOnly, (int)CCutsceneMgr::ms_running, (int)CCutsceneMgr::ms_cutsceneProcessing, (int)GetPedPool()->GetNoOfUsedSpaces(), (int)GetVehiclePool()->GetNoOfUsedSpaces(), (int)std::count_if(CCutsceneMgr::ms_pCutsceneObjects.begin(), CCutsceneMgr::ms_pCutsceneObjects.end(), [](auto* o) { return o != nullptr; }));
        std::fflush(h);
    }
}
void BootLogProc(const void* e) { // CWorld::Process: before ProcessControl of a moving entity
    static FILE* f = nullptr; static bool init = false;
    if (FILE* h = BootLog2File("NOTSA_BOOTLOG_CUT", f, init, 380, 400)) {
        const auto* en = static_cast<const CEntity*>(e);
        const int slot = en->GetIsTypePed() ? (int)GetPedPool()->GetIndex(const_cast<CPed*>(en->AsPed())) : en->GetIsTypeVehicle() ? (int)GetVehiclePool()->GetIndex(const_cast<CVehicle*>(en->AsVehicle())) : -1;
        std::fprintf(h, "P fc=%u rand=%llu %s slot=%d model=%d\n", CTimer::GetFrameCounter(), (unsigned long long)RandCount(), en->GetIsTypePed() ? "ped" : en->GetIsTypeVehicle() ? "veh" : "other", slot, (int)en->m_nModelIndex);
    }
}
void BootLogCam2() { // OnFrame
    static FILE* f = nullptr; static bool init = false;
    if (FILE* h = BootLog2File("NOTSA_BOOTLOG_CAM2", f, init, 380, 480)) {
        const auto pos = TheCamera.GetPosition(); const auto fwd = TheCamera.GetForward();
        std::fprintf(h, "C fc=%u rand=%llu pos=%.9g,%.9g,%.9g front=%.9g,%.9g,%.9g currArea=%d\n", CTimer::GetFrameCounter(), (unsigned long long)RandCount(), pos.x, pos.y, pos.z, fwd.x, fwd.y, fwd.z, (int)CGame::currArea);
        std::fflush(h);
    }
}
void BootLogStream(int modelId, int flags) { // CStreaming::RequestModel of a SF LOD id
    static FILE* f = nullptr; static bool init = false;
    if (FILE* h = BootLog2File("NOTSA_BOOTLOG_CAM2", f, init, 380, 480)) {
        char stk[200]; Sh12Stack(stk, sizeof stk, 0);
        std::fprintf(h, "R fc=%u rand=%llu id=%d flags=%#x area=%d caller=%s\n", CTimer::GetFrameCounter(), (unsigned long long)RandCount(), modelId, flags, (int)CGame::currArea, stk);
        std::fflush(h);
    }
}
// BOOTLOG3 (NOTSA_BOOTLOG_LS2=<file>, fc 475-480): every CPhysical construction (Y rows) and every RequestModel / ConvertBufferToObject of an id < 11339 (Q / V rows), with a caller chain (RVAs relative to StableId) and the rand callidx. Log only.
void BootLogLs2(char kind, int id, int flags) {
    static FILE* f = nullptr; static bool init = false;
    if (FILE* h = BootLog2File("NOTSA_BOOTLOG_LS2", f, init, 475, 480)) {
        char stk[300]; Sh12Stack(stk, sizeof stk, 1); // skip this function: chain starts at the hooked function's caller
        std::fprintf(h, "%c fc=%u rand=%llu id=%d flags=%#x caller=%s\n", kind, CTimer::GetFrameCounter(), (unsigned long long)RandCount(), id, flags, stk);
        std::fflush(h);
    }
}
// BOOTLOG4 (NOTSA_BOOTLOG_MOD=<file>): X/Q/V rows = RemoveModel / RequestModel / ConvertBufferToObject of ids 1315 20645 21237 in fc 289-477 (load state, ms_memoryUsedBytes, ms_numModelsRequested, caller chain); T rows = their load state at each OnFrame;
// E rows = timed-enex srand seed + pool slots (fc 470-480); L rows = building pool state at CStreaming::LoadScene entry (fc 470-480); M rows = main-loop marks (fade alpha / fade status / pauses, fc 384-390). Log only.
static void BootStack(char* buf, size_t n, int skip) { // like Sh12Stack, but up to 14 frames
    static const uintptr_t base = (uintptr_t)&StableId;
    buf[0] = 0; size_t o = 0;
#ifdef _WIN32
    void* bt[20] = {}; const USHORT c = RtlCaptureStackBackTrace((DWORD)skip + 1, 14, bt, nullptr);
    for (USHORT i = 0; i < c && o + 20 < n; i++) o += (size_t)std::snprintf(buf + o, n - o, "%s%llx", i ? "," : "", (unsigned long long)((uintptr_t)bt[i] - base));
#endif
}
static FILE* BootModFile(uint32_t lo, uint32_t hi) { static FILE* f = nullptr; static bool init = false; FILE* h = BootLogFile("NOTSA_BOOTLOG_MOD", f, init); return h && BootWin(lo, hi) ? h : nullptr; }
static bool BootModId(int id) { return id == 1315 || id == 20645 || id == 21237; }
void BootLogMod(char kind, int id, int flags) {
    if (!BootModId(id)) return;
    if (FILE* h = BootModFile(289, 477)) {
        char stk[400]; BootStack(stk, sizeof stk, 1);
        std::fprintf(h, "%c fc=%u rand=%llu id=%d state=%d flags=%#x memUsedBytes=%u numModelsRequested=%d caller=%s\n", kind, CTimer::GetFrameCounter(), (unsigned long long)RandCount(), id, (int)CStreaming::GetInfo(id).m_LoadState, flags, (unsigned)CStreaming::ms_memoryUsedBytes, (int)CStreaming::ms_numModelsRequested, stk);
        std::fflush(h);
    }
}
void BootLogLsPool(const char* tag) {
    if (FILE* h = BootModFile(470, 480)) {
        auto* bp = GetBuildingPool(); int first = -1; for (int i = 0; i < (int)bp->GetSize(); i++) if (bp->IsFreeSlotAtIndex(i)) { first = i; break; }
        std::fprintf(h, "L %s fc=%u rand=%llu bldSize=%d bldUsed=%d bldFirstFree=%d dummyUsed=%d objUsed=%d loadingScene=%d\n", tag, CTimer::GetFrameCounter(), (unsigned long long)RandCount(), (int)bp->GetSize(), (int)bp->GetNoOfUsedSpaces(), first, (int)GetDummyPool()->GetNoOfUsedSpaces(), (int)GetObjectPool()->GetNoOfUsedSpaces(), (int)CStreaming::ms_bLoadingScene);
        std::fflush(h);
    }
}
void BootLogEnex(const void* entity, uint32_t seed) { // CEntity::CreateEffects, just before srand of a timed enex
    if (FILE* h = BootModFile(470, 480)) {
        auto* e = static_cast<const CEntity*>(entity);
        auto* bp = GetBuildingPool(); auto* dp = GetDummyPool(); auto* op = GetObjectPool();
        const int bs = bp->IsPtrFromPool(static_cast<const CBuilding*>(e)) ? (int)bp->GetIndex(static_cast<const CBuilding*>(e)) : -1;
        const int ds = dp->IsPtrFromPool(static_cast<const CDummy*>(e)) ? (int)dp->GetIndex(static_cast<const CDummy*>(e)) : -1;
        const int os = op->IsPtrFromPool(static_cast<const CObject*>(e)) ? (int)op->GetIndex(static_cast<const CObject*>(e)) : -1;
        std::fprintf(h, "E fc=%u rand=%llu seed=%u type=%d model=%d bldSlot=%d dummySlot=%d objSlot=%d loadingScene=%d\n", CTimer::GetFrameCounter(), (unsigned long long)RandCount(), (unsigned)seed, (int)e->GetType(), (int)e->m_nModelIndex, bs, ds, os, (int)CStreaming::ms_bLoadingScene);
        std::fflush(h);
    }
}
void BootLogModFrame() { // OnFrame: load state of the three ids
    if (FILE* h = BootModFile(289, 477)) {
        std::fprintf(h, "T fc=%u rand=%llu", CTimer::GetFrameCounter(), (unsigned long long)RandCount());
        for (int id : { 1315, 20645, 21237 }) std::fprintf(h, " %d:state=%d", id, (int)CStreaming::GetInfo(id).m_LoadState);
        std::fprintf(h, " memUsedBytes=%u numModelsRequested=%d\n", (unsigned)CStreaming::ms_memoryUsedBytes, (int)CStreaming::ms_numModelsRequested);
        std::fflush(h);
    }
}
void BootLogMain(const char* tag) { // main-loop marks (Idle / CGame::Process / CWorld::Process), fc 384-390
    if (FILE* h = BootModFile(384, 390)) {
        std::fprintf(h, "M %s fc=%u rand=%llu fadeAlpha=%.9g fadeFlag=%d fadeStatus=%d userPause=%d codePause=%d menuActive=%d skipProcess=%d csRunning=%d csProcessing=%d\n", tag, CTimer::GetFrameCounter(), (unsigned long long)RandCount(), TheCamera.m_fFadeAlpha, (int)TheCamera.m_nFadeInOutFlag, (int)TheCamera.GetScreenFadeStatus(), (int)CTimer::GetIsUserPaused(), (int)CTimer::GetIsCodePaused(), (int)FrontEndMenuManager.m_bMenuActive, (int)CTimer::bSkipProcessThisFrame, (int)CCutsceneMgr::ms_running, (int)CCutsceneMgr::ms_cutsceneProcessing);
        std::fflush(h);
    }
}
void BootLogTimer() { // CTimer::Update after the frame counter increment: who advances the counter (fc 384-390)
    if (FILE* h = BootModFile(384, 390)) { char stk[400]; BootStack(stk, sizeof stk, 1); std::fprintf(h, "M TimerUpdate fc=%u rand=%llu caller=%s\n", CTimer::GetFrameCounter(), (unsigned long long)RandCount(), stk); std::fflush(h); }
}
static FILE* BootLogCar() { // CCarCtrl::GenerateCarCreationCoors2 entry: the file when the rand count is inside the window (a C row = frame counter + camera is written first)
    static FILE* f = nullptr; static bool init = false; static uint64_t lo = 118000, hi = 121000;
    const bool first = !init; FILE* h = BootLogFile("NOTSA_BOOTLOG_GCCC2", f, init);
    if (first) { if (const char* e = std::getenv("NOTSA_BOOTLOG_RAND")) { unsigned long long a = lo, b = hi; std::sscanf(e, "%llu-%llu", &a, &b); lo = a; hi = b; } }
    if (!h) return nullptr;
    const uint64_t rc = RandCount(); if (rc < lo || rc > hi) return nullptr;
    BootCamRow(h, "C");
    return h;
}
// BOOTLOG6 (NOTSA_BOOTLOG_PICK=<file>, NOTSA_BOOTLOG_PICKRAND=lo-hi default 132560-132615: CLoadedCarGroup::PickRandomCar entered inside that rand window; NOTSA_BOOTLOG_CARGROUP=<file>:
// every change of a named loaded-car group (AddMember / RemoveMember / Clear / ReclassifyLoadedCars) in boot fc 290-485 with a caller chain and the Appropriate / InAppropriate lists). Log only, boot only.
static FILE* Veh16Row(); static void Veh16Group(FILE* h, char kind, const void* group, int model, const char* stk);
FILE* BootLogPick() {
    static FILE* f = nullptr; static bool init = false; static uint64_t lo = 132560, hi = 132615;
    const bool first = !init; FILE* h = BootLogFile("NOTSA_BOOTLOG_PICK", f, init);
    if (first) { if (const char* e = std::getenv("NOTSA_BOOTLOG_PICKRAND")) { unsigned long long a = lo, b = hi; std::sscanf(e, "%llu-%llu", &a, &b); lo = a; hi = b; } }
    if (!h) return nullptr;
    const uint64_t rc = RandCount(); if (rc < lo || rc > hi) return nullptr;
    std::fprintf(h, "B fc=%u rand=%llu\n", CTimer::GetFrameCounter(), (unsigned long long)rc);
    return h;
}
static void BootGrpList(FILE* h, const char* nm, CLoadedCarGroup& g) {
    std::fprintf(h, " %s=", nm);
    for (uint32 i = 0; i < g.CountMembers(); i++) {
        const int m = (int)g.GetMember(i); const auto mi = CModelInfo::GetVehicleModelInfo(m);
        std::fprintf(h, "%s%d:%d:%d:%d:%d", i ? "," : "", m, (int)(int16)mi->m_nFrq, (int)(int8)mi->m_nVehicleClass, (int)(int16)mi->m_nRefCount, (int)(int8)mi->m_nTimesUsed);
    }
}
void BootLogCarGroup(char kind, const void* group, int model) {
    if (FILE* v = Veh16Row()) { char stk16[400]; BootStack(stk16, sizeof stk16, 1); Veh16Group(v, kind, group, model, stk16); } // BOOTLOG16: recorded-frame window
    static FILE* f = nullptr; static bool init = false;
    FILE* h = BootLogFile("NOTSA_BOOTLOG_CARGROUP", f, init);
    if (!h || !BootWin(290, 485)) return;
    const char* nm = "Other"; static char buf[16];
    if (group == &CPopulation::m_AppropriateLoadedCars) nm = "Appropriate";
    else if (group == &CPopulation::m_InAppropriateLoadedCars) nm = "InAppropriate";
    else if (group == &CPopulation::m_LoadedBoats) nm = "Boats";
    else if (group == &CStreaming::ms_vehiclesLoaded) nm = "StreamingVehiclesLoaded";
    else for (size_t i = 0; i < CPopulation::m_LoadedGangCars.size(); i++) if (group == &CPopulation::m_LoadedGangCars[i]) { std::snprintf(buf, sizeof buf, "Gang%zu", i); nm = buf; }
    if (kind != 'C' && !std::strcmp(nm, "Other")) return; // locals (ReclassifyLoadedCars copies) are logged by the 'C' row
    char stk[400]; BootStack(stk, sizeof stk, 1);
    std::fprintf(h, "%c fc=%u rand=%llu group=%s model=%d caller=%s", kind, CTimer::GetFrameCounter(), (unsigned long long)RandCount(), nm, model, stk);
    BootGrpList(h, "app", CPopulation::m_AppropriateLoadedCars); BootGrpList(h, "inapp", CPopulation::m_InAppropriateLoadedCars);
    std::fputc(10, h); std::fflush(h);
}
// BOOTLOG7 (NOTSA_BOOTLOG_SMOKE=<file>, boot fc 700-720). Log only: queries are pure (pool index, task lookup, IsLooking), rand draws are only observed through the RandCount delta.
static FILE* BootSmokeFile() { static FILE* f = nullptr; static bool init = false; FILE* h = BootLogFile("NOTSA_BOOTLOG_SMOKE", f, init); return h && BootWin(700, 720) ? h : nullptr; }
static int BootPedSlot(const void* p) { return p ? (int)GetPedPool()->GetIndex(static_cast<CPed*>(const_cast<void*>(p))) : -1; }
static int BootVehSlot(const void* v) { return v ? (int)GetVehiclePool()->GetIndex(static_cast<CVehicle*>(const_cast<void*>(v))) : -1; }
SmokeScope::SmokeScope(const void* ped, const void* task) : m_ped(ped), m_task(task) { m_on = BootSmokeFile() != nullptr; if (m_on) m_rc0 = RandCount(); }
void SmokeScope::Block(const void* held, int heldModel, bool looking, bool smokeModel) { m_block = true; m_held = held; m_heldModel = heldModel; m_looking = looking; m_smoke = smokeModel; }
SmokeScope::~SmokeScope() {
    if (!m_on) return;
    FILE* h = BootSmokeFile(); if (!h) return;
    const auto* ped = static_cast<const CPed*>(m_ped); const auto* task = static_cast<const CTaskSimpleCarDrive*>(m_task);
    const uint64_t rc1 = RandCount(); const bool rolled = rc1 > m_rc0; // other draws in the same ProcessPed also count, so the delta is printed too
    const char* stop = rolled ? "rolled" : !m_block ? "block_not_reached" : !m_held ? "no_held_entity" : !m_smoke ? "held_not_smoke_model" : m_looking ? "ik_looking" : "roll_not_drawn(?)";
    const auto* holdTask = const_cast<CPed*>(ped)->GetHoldingTask();
    std::fprintf(h, "P fc=%u rand0=%llu rand1=%llu delta=%llu pedSlot=%d pedModel=%d inVeh=%d pedVeh=%d taskVeh=%d task=%p holdTask=%d heldPtr=%p heldModel=%d smokeModel=%d ikLooking=%d blockReached=%d stop=%s\n",
        CTimer::GetFrameCounter(), (unsigned long long)m_rc0, (unsigned long long)rc1, (unsigned long long)(rc1 - m_rc0), BootPedSlot(ped), (int)ped->m_nModelIndex, (int)ped->bInVehicle,
        BootVehSlot(ped->m_pVehicle), BootVehSlot(task->m_pVehicle), m_task, holdTask ? 1 : 0, m_held, m_heldModel, (int)m_smoke, (int)m_looking, (int)m_block, stop);
    std::fflush(h);
}
void BootLogSmokeFrame() { // OnFrame: pool used counts
    if (FILE* h = BootSmokeFile()) { std::fprintf(h, "F fc=%u rand=%llu pedUsed=%d vehUsed=%d\n", CTimer::GetFrameCounter(), (unsigned long long)RandCount(), (int)GetPedPool()->GetNoOfUsedSpaces(), (int)GetVehiclePool()->GetNoOfUsedSpaces()); std::fflush(h); }
}
void BootLogPoolDel(char kind, const void* entity) {
    if (FILE* h = BootSmokeFile()) {
        char stk[400]; BootStack(stk, sizeof stk, 1);
        const auto* e = static_cast<const CEntity*>(entity);
        std::fprintf(h, "D%c fc=%u rand=%llu slot=%d model=%d pedUsed=%d vehUsed=%d caller=%s\n", kind, CTimer::GetFrameCounter(), (unsigned long long)RandCount(), kind == 'P' ? BootPedSlot(entity) : BootVehSlot(entity), (int)e->m_nModelIndex, (int)GetPedPool()->GetNoOfUsedSpaces(), (int)GetVehiclePool()->GetNoOfUsedSpaces(), stk);
        std::fflush(h);
    }
}
void BootLogDriveTask(char kind, const void* task, const void* ped, int priority) {
    if (FILE* h = BootSmokeFile()) {
        char stk[400]; BootStack(stk, sizeof stk, 1);
        std::fprintf(h, "T%c fc=%u rand=%llu task=%p pedSlot=%d priority=%d caller=%s\n", kind, CTimer::GetFrameCounter(), (unsigned long long)RandCount(), task, BootPedSlot(ped), priority, stk);
        std::fflush(h);
    }
}
// BOOTLOG7 busy window (NOTSA_BOOTLOG_BUSY=<file>, fc 290-800): state accumulated by the hooks during one CStreaming::Update and written by BootBusyRow.
static FILE* BootBusyFile() { static FILE* f = nullptr; static bool init = false; FILE* h = BootLogFile("NOTSA_BOOTLOG_BUSY", f, init); return h && BootWin(290, 800) ? h : nullptr; }
static struct { bool counterSeen = false; int before = 0, loaded = 0, desired = 0; bool zone = false, fire350 = false; int oneNew = 0; char stk[3][160] = {}; } g_busy;
void BootBusyCounter(int framesBefore, int loadedCars, int desiredCars, bool haveZone) { if (!BootBusyFile()) return; g_busy.counterSeen = true; g_busy.before = framesBefore; g_busy.loaded = loadedCars; g_busy.desired = desiredCars; g_busy.zone = haveZone; }
void BootBusyFire350() { if (BootBusyFile()) g_busy.fire350 = true; }
void BootBusyOneNewCar() { if (!BootBusyFile()) return; if (g_busy.oneNew < 3) BootStack(g_busy.stk[g_busy.oneNew], sizeof g_busy.stk[0], 1); g_busy.oneNew++; }
void BootBusyRow(bool disabled, bool cutscene, bool seeOutside, bool replayPlayback, float camAbove, bool veryBusy, int loadPrio, int numReq, bool alwaysRan, bool vpRan) {
    if (FILE* h = BootBusyFile()) {
        const bool camLow = camAbove < 50.0f;
        const char* gate = disabled ? "streaming_disabled" : cutscene ? "cutscene_processing" : !seeOutside ? "cant_see_outside" : replayPlayback ? "replay_playback" : !camLow ? "camera_height_ge_50" : "open";
        const char* vp = vpRan ? "ran" : !alwaysRan ? gate : "very_busy";
        std::fprintf(h, "B fc=%u rand=%llu always=%d vp=%d gate=%s vpReason=%s disabled=%d cutscene=%d seeOutside=%d replay=%d camAboveGround=%.9g veryBusy=%d loadingPriority=%d numModelsRequested=%d counter=%s%d loadedCars=%d desired=%d zone=%d fired350=%d oneNewCar=%d",
            CTimer::GetFrameCounter(), (unsigned long long)RandCount(), (int)alwaysRan, (int)vpRan, gate, vp, (int)disabled, (int)cutscene, (int)seeOutside, (int)replayPlayback, camAbove, (int)veryBusy, loadPrio, numReq,
            g_busy.counterSeen ? "" : "na:", g_busy.counterSeen ? g_busy.before : 0, g_busy.loaded, g_busy.desired, (int)g_busy.zone, (int)g_busy.fire350, g_busy.oneNew);
        for (int i = 0; i < g_busy.oneNew && i < 3; i++) std::fprintf(h, " caller%d=%s", i, g_busy.stk[i]);
        std::fputc(10, h); std::fflush(h);
        g_busy = {};
    }
}
FILE* WalkLogFile() {
    static FILE* f = nullptr; static std::set<int> frames; static bool init = false;
    if (!init) {
        init = true;
        const char* p = std::getenv("NOTSA_SH_WALKLOG");
        const char* cg = std::getenv("NOTSA_SH_CARGENLOG");
        if (p && p[0] && cg && !std::strcmp(p, cg)) f = CarGenLog(false, true); // SH11: same file as the car generation log (rows interleave in call order)
        else if (p && p[0]) f = std::fopen(p, "w");
        if (f) {
            std::fprintf(f, "# frame randCount W posn low=(area,node)(area,node) normal=... arg12 arg13 ... | A loaded path areas (once per frame) | S start node | H hop# cur=(a,n) numLinks link next=(a,n) accum(after hop) | X hops accum reason (reason: start_unloaded cur_unloaded dist_230 dead_end dead_end_lead wrong_side 30_nodes ok)\n");
            const char* fr = std::getenv("NOTSA_SH_WALKLOG_FRAMES"); std::string str = fr && fr[0] ? fr : "54";
            size_t i = 0;
            while (i < str.size()) { size_t j = str.find(',', i); if (j == std::string::npos) j = str.size(); const std::string t = str.substr(i, j - i); i = j + 1; const size_t d = t.find('-'); const int a = std::atoi(t.c_str()), b = d == std::string::npos ? a : std::atoi(t.c_str() + d + 1); for (int k = a; k <= b && k - a < 100000; k++) frames.insert(k); }
        }
    }
    if (!g_recording) { if (FILE* b = BootLogCar()) return b; } // BOOTLOG: boot-time calls (before rr_start), only when NOTSA_BOOTLOG_GCCC2 is set
    return (f && g_recording && frames.count((int)g_frame) && std::this_thread::get_id() == ::notsa::msvc_crt::MainThreadId()) ? f : nullptr;
}

// BOOTLOG8 (log only, off by default). NOTSA_BOOTLOG_BMX=<file>: one B row per CBmx (model 481) per OnFrame in boot fc 478-520 and recorded frames 0-2 (pos, fwd.z, speeds, wheel/suspension arrays, mass, COM, bike handling, static flags).
// NOTSA_BOOTLOG_STATIC=<file>: recorded frames 100-170: S = every ped/vehicle per OnFrame with its m_bIsStaticWaitingForCollision, L = CheckIfCollisionHasLoadedForMissionObjects cleared the flag, P = every ProcessControl of a ped/vehicle.
static FILE* Boot8File(const char* env, FILE*& f, bool& init) {
    if (!init) { init = true; const char* p = std::getenv(env); if (p && p[0]) f = std::fopen(p, "w"); }
    return (f && std::this_thread::get_id() == ::notsa::msvc_crt::MainThreadId()) ? f : nullptr;
}
static FILE* Boot8Static() { static FILE* f = nullptr; static bool init = false; FILE* h = Boot8File("NOTSA_BOOTLOG_STATIC", f, init); const int fr = LoadLogRecFrame(); return h && g_recording && fr >= 100 && fr <= 170 ? h : nullptr; }
static void Boot8Ent(FILE* h, const char* tag, const CEntity* e) {
    const bool ped = e->GetIsTypePed();
    const int slot = ped ? (int)GetPedPool()->GetIndex(const_cast<CPed*>(e->AsPed())) : e->GetIsTypeVehicle() ? (int)GetVehiclePool()->GetIndex(const_cast<CVehicle*>(e->AsVehicle())) : -1;
    const auto p = e->GetPosition();
    std::fprintf(h, "%s rf=%d fc=%u rand=%llu %s slot=%d model=%d wait=%d static=%d status=%d pos=%.9g,%.9g,%.9g\n", tag, LoadLogRecFrame(), CTimer::GetFrameCounter(), (unsigned long long)RandCount(),
        ped ? "ped" : e->GetIsTypeVehicle() ? "veh" : "other", slot, (int)e->m_nModelIndex, (int)e->m_bIsStaticWaitingForCollision, (int)e->m_bIsStatic, (int)e->GetStatus(), p.x, p.y, p.z);
    std::fflush(h);
}
void BootLogStaticLeave(const void* e) { if (FILE* h = Boot8Static()) Boot8Ent(h, "L", static_cast<const CEntity*>(e)); } // flag already cleared
void BootLogStaticPC(const void* e) { if (FILE* h = Boot8Static()) { const auto* en = static_cast<const CEntity*>(e); if (en->GetIsTypePed() || en->GetIsTypeVehicle()) Boot8Ent(h, "P", en); } }
void BootLog8Frame() { // OnFrame
    static FILE* bf = nullptr; static bool binit = false;
    if (FILE* h = Boot8File("NOTSA_BOOTLOG_BMX", bf, binit)) {
        const int rf = LoadLogRecFrame(); const uint32_t fc = CTimer::GetFrameCounter();
        if ((!g_recording && fc >= 478 && fc <= 520) || (g_recording && rf >= 0 && rf <= 2)) {
            auto* vp = GetVehiclePool();
            for (int i = 0; vp && i < (int)vp->GetSize(); i++) {
                auto* v = vp->GetAt(i);
                if (!v || v->m_nModelIndex != 481 || !v->IsBike()) continue;
                auto* b = static_cast<CBike*>(v);
                const auto pos = b->GetPosition(); const auto fw = b->GetForward();
                std::fprintf(h, "B rf=%d fc=%u rand=%llu slot=%d model=%d pos=%.9g,%.9g,%.9g fwd=%.9g,%.9g,%.9g fwdz=%.9g move=%.9g,%.9g,%.9g turn=%.9g,%.9g,%.9g", rf, fc, (unsigned long long)RandCount(), i, (int)b->m_nModelIndex,
                    pos.x, pos.y, pos.z, fw.x, fw.y, fw.z, fw.z, b->m_vecMoveSpeed.x, b->m_vecMoveSpeed.y, b->m_vecMoveSpeed.z, b->m_vecTurnSpeed.x, b->m_vecTurnSpeed.y, b->m_vecTurnSpeed.z);
                const auto Arr = [&](const char* n, const auto& a) { std::fprintf(h, " %s=", n); for (size_t k = 0; k < a.size(); k++) std::fprintf(h, "%s%.9g", k ? "," : "", (double)a[k]); };
                Arr("wheelRatios", b->m_aWheelRatios); Arr("ratioHist", b->m_aRatioHistory); Arr("suspLen", b->m_fSuspensionLength); Arr("lineLen", b->m_fLineLength);
                Arr("suspHeights", b->m_aWheelSuspensionHeights); Arr("origHeights", b->m_aWheelOrigHeights);
                std::fprintf(h, " heightAboveRoad=%.9g mass=%.9g turnMass=%.9g com=%.9g,%.9g,%.9g", b->m_fHeightAboveRoad, b->m_fMass, b->m_fTurnMass, b->m_vecCentreOfMass.x, b->m_vecCentreOfMass.y, b->m_vecCentreOfMass.z);
                if (const auto* bh = b->m_BikeHandling) {
                    std::fprintf(h, " bh=%d,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g", bh->m_nVehicleId, bh->m_fLeanFwdCOM, bh->m_fLeanFwdForce, bh->m_fLeanBakCOM, bh->m_fLeanBakForce, bh->m_fMaxLean, bh->m_fFullAnimLean, bh->m_fDesLean,
                        bh->m_fSpeedSteer, bh->m_fSlipSteer, bh->m_fNoPlayerCOMz, bh->m_fWheelieAng, bh->m_fStoppieAng, bh->m_fWheelieSteer, bh->m_fWheelieStabMult, bh->m_fStoppieStabMult);
                }
                std::fprintf(h, " hMass=%.9g hTurnMass=%.9g hCom=%.9g,%.9g,%.9g waitColl=%d isStatic=%d status=%d GetIsStatic=%d extraTrac=%.9g swingArm=%.9g\n", b->m_pHandlingData->m_fMass, b->m_pHandlingData->m_fTurnMass,
                    b->m_pHandlingData->m_vecCentreOfMass.x, b->m_pHandlingData->m_vecCentreOfMass.y, b->m_pHandlingData->m_vecCentreOfMass.z,
                    (int)b->m_bIsStaticWaitingForCollision, (int)b->m_bIsStatic, (int)b->GetStatus(), (int)b->GetIsStatic(), b->m_fExtraTractionMult, b->m_fSwingArmLength);
                std::fflush(h);
            }
        }
    }
    if (FILE* h = Boot8Static()) {
        if (auto* pp = GetPedPool()) for (int i = 0; i < (int)pp->GetSize(); i++) if (auto* e = pp->GetAt(i)) Boot8Ent(h, "S", e);
        if (auto* vp = GetVehiclePool()) for (int i = 0; i < (int)vp->GetSize(); i++) if (auto* e = vp->GetAt(i)) Boot8Ent(h, "S", e);
    }
}
// BOOTLOG9 (log only, off by default). NOTSA_BOOTLOG_F177=<file>; rows are written only in recorded frames NOTSA_BOOTLOG_F177_FRAMES=lo-hi (default 176-177) except the streaming / slot-13 rows (fixed frame lists, see Boot9Frame).
// Row kinds: A = GenerateOneRandomCar entry / exit (exit row: return reason + source line of the return site), C = CCarCtrl::ChooseModel branch values, K = FindObjectsKindaColliding (begin / sector / entity / end),
// PD / VH = ped / vehicle pool listing at the end of the frame, M = CStreaming memory + counters, L = loaded (or otherwise non-idle) models with CdSize, Q = request list, R = ped slot 13 rotation bits.
static FILE* Boot9File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_F177", f, init); }
static bool Boot9Win() {
    static int lo = 176, hi = 177; static bool init = false;
    if (!init) { init = true; if (const char* e = std::getenv("NOTSA_BOOTLOG_F177_FRAMES")) { int a = lo, b = hi; std::sscanf(e, "%d-%d", &a, &b); lo = a; hi = b; } }
    const int fr = LoadLogRecFrame();
    return g_recording && fr >= lo && fr <= hi;
}
static FILE* Boot9Row() { FILE* h = Boot9File(); return h && Boot9Win() ? h : nullptr; }
bool BootLog9On() { return Boot9Row() != nullptr; }
void BootLog9Printf(const char* fmt, ...) {
    FILE* h = Boot9Row(); if (!h) return;
    std::fprintf(h, "rf=%d fc=%u rand=%llu ", LoadLogRecFrame(), CTimer::GetFrameCounter(), (unsigned long long)RandCount());
    va_list ap; va_start(ap, fmt); std::vfprintf(h, fmt, ap); va_end(ap);
    std::fputc(10, h); std::fflush(h);
}
static const char* Boot9Kind(const CEntity* e) { return e->GetIsTypePed() ? "ped" : e->GetIsTypeVehicle() ? "veh" : e->GetIsTypeObject() ? "obj" : e->GetIsTypeBuilding() ? "bld" : "other"; }
static int Boot9Slot(const CEntity* e) {
    return e->GetIsTypePed() ? (int)GetPedPool()->GetIndex(const_cast<CPed*>(e->AsPed())) : e->GetIsTypeVehicle() ? (int)GetVehiclePool()->GetIndex(const_cast<CVehicle*>(e->AsVehicle())) : -1;
}
void BootLog9KcBegin(float x, float y, float z, float radius, bool b2D, int maxCount, int scanCode, int sx0, int sy0, int sx1, int sy1, bool bld, bool veh, bool ped, bool obj, bool dum) {
    BootLog9Printf("K begin point=%.9g,%.9g,%.9g radius=%.9g b2D=%d maxCount=%d scanCode=%d sectors=x%d..%d,y%d..%d lists(bld,veh,ped,obj,dum)=%d%d%d%d%d", x, y, z, radius, (int)b2D, maxCount, scanCode, sx0, sx1, sy0, sy1, (int)bld, (int)veh, (int)ped, (int)obj, (int)dum);
}
void BootLog9KcSector(int x, int y) { BootLog9Printf("K sector %d,%d", x, y); }
void BootLog9KcEnt(const void* entity, float px, float py, float, float radius, float thr, bool b2D, int count, int maxCount) {
    if (!Boot9Row()) return;
    const auto* e = static_cast<const CEntity*>(entity);
    const auto bc = e->GetBoundCentre(); const auto pos = e->GetPosition();
    const float dx = bc.x - px, dy = bc.y - py;
    const float d2 = std::sqrt(dx * dx + dy * dy);
    BootLog9Printf("K ent %s slot=%d model=%d pos=%.9g,%.9g,%.9g boundCentre=%.9g,%.9g,%.9g entRadius=%.9g dist2d=%.9g threshold=%.9g (radius %.9g + entRadius) within2d=%d stored=%d (count %d max %d)",
        Boot9Kind(e), Boot9Slot(e), (int)e->m_nModelIndex, pos.x, pos.y, pos.z, bc.x, bc.y, bc.z, thr - radius, d2, thr, radius, (int)(b2D && d2 < thr), (int)(b2D && d2 < thr && count < maxCount), count, maxCount);
}
void BootLog9KcEnd(int count) { BootLog9Printf("K end count=%d", count); }

static void Boot9Streaming(FILE* h, int rf, bool lists) {
    std::fprintf(h, "M rf=%d fc=%u memoryUsedBytes=0x%x (%u) memoryAvailable=%zu numModelsRequested=%d numPriorityRequests=%u\n", rf, CTimer::GetFrameCounter(), (unsigned)CStreaming::ms_memoryUsedBytes, (unsigned)CStreaming::ms_memoryUsedBytes,
        (size_t)CStreaming::ms_memoryAvailable, (int)CStreaming::ms_numModelsRequested, (unsigned)CStreaming::ms_numPriorityRequests);
    if (!lists) { std::fflush(h); return; }
    int nLoaded = 0; unsigned long long sumLoaded = 0;
    for (int id = 0; id < (int)CStreaming::ms_aInfoForModel.size(); id++) {
        const auto& i = CStreaming::ms_aInfoForModel[id];
        if (i.m_LoadState == LOADSTATE_NOT_LOADED) continue;
        std::fprintf(h, "L rf=%d id=%d state=%d flags=0x%x cdSize=%u img=%d cdOffset=%u inList=%d\n", rf, id, (int)i.m_LoadState, (unsigned)i.m_Flags, (unsigned)i.m_CDSize, (int)i.m_ImgID, (unsigned)i.m_CDOffset, (int)(i.m_NextIndex != -1));
        if (i.m_LoadState == LOADSTATE_LOADED) { nLoaded++; sumLoaded += i.m_CDSize; }
    }
    std::fprintf(h, "M2 rf=%d loadedModels=%d sumCdSizeSectors=%llu\n", rf, nLoaded, sumLoaded);
    int nq = 0;
    for (auto* q = CStreaming::ms_pStartRequestedList->GetNext(); q && q != CStreaming::ms_pEndRequestedList && nq < 30000; q = q->GetNext(), nq++) {
        std::fprintf(h, "Q rf=%d pos=%d id=%d state=%d flags=0x%x cdSize=%u\n", rf, nq, (int)CStreaming::GetModelFromInfo(q), (int)q->m_LoadState, (unsigned)q->m_Flags, (unsigned)q->m_CDSize);
    }
    std::fprintf(h, "M3 rf=%d requestListLength=%d\n", rf, nq);
    std::fflush(h);
}
void BootLog9Frame() { // OnFrame (end of the frame, same moment as the hash / dump of frame rf)
    FILE* h = Boot9File(); if (!h || !g_recording) return;
    const int rf = LoadLogRecFrame();
    if (rf == 0 || rf == 104 || rf == 105 || rf == 111 || rf == 177) Boot9Streaming(h, rf, true);
    else if (rf == 112 || rf == 176) Boot9Streaming(h, rf, false);
    if (rf >= 112 && rf <= 144) {
        if (auto* p = GetPedPool()->GetAt(13)) {
            const auto B = [](float f) { return std::bit_cast<uint32_t>(f); };
            std::fprintf(h, "R rf=%d slot=13 model=%d curRot=%08x (%.9g) aimRot=%08x (%.9g) pos=%08x,%08x,%08x\n", rf, (int)p->m_nModelIndex, B(p->m_fCurrentRotation), (double)p->m_fCurrentRotation, B(p->m_fAimingRotation), (double)p->m_fAimingRotation,
                B(p->GetPosition().x), B(p->GetPosition().y), B(p->GetPosition().z));
            std::fflush(h);
        } else { std::fprintf(h, "R rf=%d slot=13 empty\n", rf); std::fflush(h); }
    }
    if (!Boot9Win()) return;
    auto* pp = GetPedPool(); auto* vp = GetVehiclePool();
    std::fprintf(h, "P rf=%d pedPoolUsed=%d vehPoolUsed=%d\n", rf, pp ? (int)pp->GetNoOfUsedSpaces() : -1, vp ? (int)vp->GetNoOfUsedSpaces() : -1);
    for (int i = 0; pp && i < (int)pp->GetSize(); i++) {
        auto* e = pp->GetAt(i); if (!e) continue;
        const auto pos = e->GetPosition();
        std::fprintf(h, "PD rf=%d slot=%d model=%d pos=%.9g,%.9g,%.9g ptype=%d pstate=%d veh=%d invh=%d isDriverOfThatVeh=%d hp=%.9g\n", rf, i, (int)e->m_nModelIndex, pos.x, pos.y, pos.z, (int)e->m_nPedType, (int)e->m_nPedState,
            e->m_pVehicle ? (int)vp->GetIndex(e->m_pVehicle) : -1, (int)e->bInVehicle, (int)(e->m_pVehicle && e->m_pVehicle->m_pDriver == e), (double)e->m_fHealth);
    }
    for (int i = 0; vp && i < (int)vp->GetSize(); i++) {
        auto* v = vp->GetAt(i); if (!v) continue;
        const auto pos = v->GetPosition();
        std::fprintf(h, "VH rf=%d slot=%d model=%d pos=%.9g,%.9g,%.9g status=%d driver=%d driverModel=%d mission=%d tempact=%d hp=%.9g\n", rf, i, (int)v->m_nModelIndex, pos.x, pos.y, pos.z, (int)v->GetStatus(),
            v->m_pDriver ? (int)pp->GetIndex(v->m_pDriver) : -1, v->m_pDriver ? (int)v->m_pDriver->m_nModelIndex : -1, (int)v->m_autoPilot.m_nCarMission, (int)v->m_autoPilot.m_nTempAction, (double)v->m_fHealth);
    }
    std::fflush(h);
}
// BOOTLOG9: the inputs of one CCamera::IsSphereVisible(point, radius) call inside GenerateCarCreationCoors2 (V rows in the walk log file): sphere centre and radius, the camera matrix / frustum values the test reads (float + hex bits),
// the transformed point and every term of the test (pure re-evaluation of the same arithmetic; the real call's result is `result`).
void BootLog9Vis(FILE* f, const char* tag, const CVector& p, float radius, bool result) {
    const auto B = [](float v) { return std::bit_cast<uint32_t>(v); };
    auto& c = TheCamera;
    std::fprintf(f, "%d %llu V %s result=%d mirror=%d sphere=%.9g,%.9g,%.9g (%08x,%08x,%08x) radius=%.9g (%08x) near=%.9g (%08x) far=%.9g (%08x)\n", LoadLogRecFrame(), (unsigned long long)RandCount(), tag, (int)result, (int)c.m_bMirrorActive,
        p.x, p.y, p.z, B(p.x), B(p.y), B(p.z), radius, B(radius), CDraw::ms_fNearClipZ, B(CDraw::ms_fNearClipZ), CDraw::ms_fFarClipZ, B(CDraw::ms_fFarClipZ));
    const float* m = reinterpret_cast<const float*>(&c.m_mMatInverse);
    std::fprintf(f, "%d %llu V %s matInverse(16 floats: right,flags,up,pad,at,pad,pos,pad)=", LoadLogRecFrame(), (unsigned long long)RandCount(), tag);
    for (int i = 0; i < 16; i++) std::fprintf(f, "%s%.9g(%08x)", i ? "," : "", m[i], B(m[i]));
    std::fprintf(f, "\n%d %llu V %s frustumNormals(x,y,z per plane)=", LoadLogRecFrame(), (unsigned long long)RandCount(), tag);
    for (int i = 0; i < 4; i++) { const auto& n = c.m_avecFrustumNormals[i]; std::fprintf(f, "%s%.9g(%08x),%.9g(%08x),%.9g(%08x)", i ? ";" : "", n.x, B(n.x), n.y, B(n.y), n.z, B(n.z)); }
    CVector pos = p; RwV3dTransformPoints(&pos, &pos, 1, (RwMatrix*)&c.m_mMatInverse);
    const double r = radius, n0 = (double)pos.x * c.m_avecFrustumNormals[0].x + (double)pos.y * c.m_avecFrustumNormals[0].y, n1 = (double)pos.x * c.m_avecFrustumNormals[1].x + (double)pos.y * c.m_avecFrustumNormals[1].y,
        n2 = (double)pos.z * c.m_avecFrustumNormals[2].z + (double)pos.y * c.m_avecFrustumNormals[2].y, n3 = (double)pos.z * c.m_avecFrustumNormals[3].z + (double)pos.y * c.m_avecFrustumNormals[3].y;
    std::fprintf(f, "\n%d %llu V %s camSpace=%.9g,%.9g,%.9g (%08x,%08x,%08x) terms: y+r=%.9g (reject if < near %.9g) y-r=%.9g (reject if > far %.9g) plane0=%.9g plane1=%.9g plane2=%.9g plane3=%.9g (each rejects if > r=%.9g) => main-matrix result %d\n",
        LoadLogRecFrame(), (unsigned long long)RandCount(), tag, pos.x, pos.y, pos.z, B(pos.x), B(pos.y), B(pos.z), pos.y + r, (double)CDraw::ms_fNearClipZ, pos.y - r, (double)CDraw::ms_fFarClipZ, n0, n1, n2, n3, r,
        (int)(!(pos.y + r < CDraw::ms_fNearClipZ) && !(pos.y - r > CDraw::ms_fFarClipZ) && !(n0 > r) && !(n1 > r) && !(n2 > r) && !(n3 > r)));
    std::fflush(f);
}
// BOOTLOG10 (log only, off by default). NOTSA_BOOTLOG_LS10=<file>: every CStreaming::LoadScene call (LS entry / exit rows with the caller chain, point as %.9g + hex bits), detail rows only while recording or in boot fc 360-370:
// P = phase mark, Q = every RequestModel inside the call (phase, id, flags, load state, scanned entity when there is one, caller chain when there is none), AM = AddModelsToRequestList parameters / counters, E = entity that got requested by a sector-list scan
// (type, pool slot, model, position, IPL, area code, sector, flags), X = a "lod*" entity rejected by a sector-list test, B = big building test of RequestBigBuildings, W = watched RequestModel ids (IFP 25638 fight_e, model 3083 md_poster, its TXD and the billboX TXD)
// at boot fc 280-500 with the full caller chain and the scanning context. Pure queries only.
// BOOTLOG11 (log only, off by default). NOTSA_BOOTLOG_SQ11=<file>, rows only while recording in boot fc 1066-1112 (s1 rec 102-148).
static void Veh16Watch(char kind, int id, int flags);
static void Ifp23(char kind, int id, const char* extra); static void Ifp23Snap(); // BOOTLOG23
static void Snd24Frame(); // BOOTLOG24
static FILE* Sq11File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_SQ11", f, init); }
static const char* g_sq11Site = "AddModelsToRequestList";
struct Ls10Cnt { int rej[8] = {}; int req = 0; int big = 0; };
static struct {
    bool active = false, detail = false; int call = 0; const char* phase = "-"; int kind = 0; int sx = -1, sy = -1; const CEntity* ent = nullptr; const char* site = ""; Ls10Cnt c[3]; int xrows = 0, brows = 0, wrows = 0;
    float px = 0, py = 0, radius = 0; int bigTotal = 0, bigArea = 0, bigOk = 0;
} g_l10;
static FILE* L10File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_LS10", f, init); }
static const char* L10Type(const CEntity* e) { switch (e->GetType()) { case ENTITY_TYPE_BUILDING: return "bld"; case ENTITY_TYPE_VEHICLE: return "veh"; case ENTITY_TYPE_PED: return "ped"; case ENTITY_TYPE_OBJECT: return "obj"; case ENTITY_TYPE_DUMMY: return "dum"; default: return "?"; } }
static int L10Slot(const CEntity* e) {
    CEntity* m = const_cast<CEntity*>(e);
    switch (e->GetType()) {
    case ENTITY_TYPE_BUILDING: return (int)GetBuildingPool()->GetIndex(static_cast<CBuilding*>(m));
    case ENTITY_TYPE_OBJECT: return (int)GetObjectPool()->GetIndex(static_cast<CObject*>(m));
    case ENTITY_TYPE_DUMMY: return (int)GetDummyPool()->GetIndex(static_cast<CDummy*>(m));
    default: return -1;
    }
}
static std::string L10ModelName(int id) { auto* mi = CModelInfo::GetModelInfo(id); return mi ? mi->GetModelNameAsString() : std::string("-"); }
static void L10Ent(char* b, size_t n, const CEntity* e) {
    const auto p = e->GetPosition(); auto* ipl = CIplStore::GetInSlot((int)const_cast<CEntity*>(e)->GetIplIndex());
    std::snprintf(b, n, "type=%s pool=%d model=%d name=%s pos=%.9g,%.9g,%.9g ipl=%d(%s) area=%d big=%d dontStream=%d visible=%d sector=%d,%d",
        L10Type(e), L10Slot(e), (int)e->m_nModelIndex, L10ModelName(e->m_nModelIndex).c_str(), p.x, p.y, p.z, (int)const_cast<CEntity*>(e)->GetIplIndex(), ipl ? ipl->name : "-", (int)(uint8)e->GetAreaCode(),
        (int)(e->GetType() == ENTITY_TYPE_BUILDING && static_cast<const CBuilding*>(e)->m_bIsBIGBuilding), (int)e->m_bDontStream, (int)e->m_bIsVisible, g_l10.sx, g_l10.sy);
}
static void L10Pre(FILE* h, const char* kind) { std::fprintf(h, "%s call=%d rf=%d fc=%u rand=%llu ", kind, g_l10.call, LoadLogRecFrame(), CTimer::GetFrameCounter(), (unsigned long long)RandCount()); }
void BootLog10LoadScene(bool entry, float x, float y, float z) {
    { static int s_ls16 = 0; if (entry) s_ls16++; char t[32]; std::snprintf(t, sizeof t, "LS%d_%s", s_ls16, entry ? "entry" : "exit"); BootLog16Snap(t); } // BOOTLOG16
    FILE* h = L10File(); if (!h) return;
    if (entry) {
        const unsigned fc = CTimer::GetFrameCounter();
        g_l10.call++; g_l10.active = true; g_l10.detail = g_recording || (fc >= 360 && fc <= 370); g_l10.phase = "entry"; g_l10.xrows = g_l10.brows = 0; for (auto& c : g_l10.c) c = {}; g_l10.ent = nullptr; g_l10.sx = g_l10.sy = -1;
    }
    char stk[400]; BootStack(stk, sizeof stk, 1);
    const auto B = [](float v) { return std::bit_cast<uint32_t>(v); };
    L10Pre(h, "LS"); std::fprintf(h, "%s point=%.9g,%.9g,%.9g bits=%08x,%08x,%08x detail=%d numModelsRequested=%d memUsed=0x%x currArea=%d canSeeOutside=%d caller=%s\n", entry ? "entry" : "exit", x, y, z, B(x), B(y), B(z), (int)g_l10.detail,
        (int)CStreaming::ms_numModelsRequested, (unsigned)CStreaming::ms_memoryUsedBytes, (int)CGame::currArea, (int)CGame::CanSeeOutSideFromCurrArea(), stk);
    if (!entry) { g_l10.active = false; g_l10.detail = false; }
    std::fflush(h);
}
void BootLog10Phase(const char* name) {
    { char t[64]; std::snprintf(t, sizeof t, "LS_phase:%s", name); BootLog16Snap(t); } // BOOTLOG16
    FILE* h = L10File(); if (!h || !g_l10.active) return;
    g_l10.phase = name; if (!g_l10.detail) return;
    L10Pre(h, "P"); std::fprintf(h, "%s numModelsRequested=%d memUsed=0x%x\n", name, (int)CStreaming::ms_numModelsRequested, (unsigned)CStreaming::ms_memoryUsedBytes); std::fflush(h);
}
void BootLog10Sector(int x, int y) { if (L10File() || Sq11File()) { g_l10.sx = x; g_l10.sy = y; } }
void BootLog10List(int kind) { if (L10File() || Sq11File()) g_l10.kind = kind; }
void BootLog10AM(float px, float py, float radius, float minx, float miny, float maxx, float maxy, int inner, int outer, int psx, int psy, int sx0, int sy0, int sx1, int sy1, bool begin) {
    FILE* h = L10File(); if (!h || !g_l10.active || !g_l10.detail) return;
    if (begin) {
        g_l10.px = px; g_l10.py = py; g_l10.radius = radius; for (auto& c : g_l10.c) c = {};
        L10Pre(h, "AM"); std::fprintf(h, "begin point=%.9g,%.9g radius=%.9g rect=(%.9g,%.9g)-(%.9g,%.9g) innerSq=%d outerSq=%d pointSector=%d,%d sectors=x%d..%d,y%d..%d farClipPlane=%.9g lodMult=%.9g\n", px, py, radius, minx, miny, maxx, maxy, inner, outer, psx, psy, sx0, sx1, sy0, sy1,
            (double)CRenderer::ms_fFarClipPlane, (double)TheCamera.m_fLODDistMultiplier);
    } else {
        static const char* K[3] = { "buildings", "objects", "dummies" }; static const char* R[8] = { "scanCodeCurrent", "loaded", "dontDelete", "notInArea", "dontStreamOrInvisible", "time", "rect", "dist" };
        for (int k = 0; k < 3; k++) { L10Pre(h, "AM"); std::fprintf(h, "end list=%s requested=%d bigBuildingsRequested=%d", K[k], g_l10.c[k].req, g_l10.c[k].big); for (int r = 0; r < 8; r++) std::fprintf(h, " %s=%d", R[r], g_l10.c[k].rej[r]); std::fputc(10, h); }
    }
    std::fflush(h);
}
static void L10Scan(const CEntity* e, int r, FILE* h) { // X row for a "lod*" entity near the point
    if (r < 1 || g_l10.xrows >= 800) return;
    const auto name = L10ModelName(e->m_nModelIndex); if (name.size() < 3 || (std::strncmp(name.c_str(), "lod", 3) != 0 && std::strncmp(name.c_str(), "LOD", 3) != 0)) return;
    const auto p = e->GetPosition(); const double dx = p.x - g_l10.px, dy = p.y - g_l10.py, d = std::sqrt(dx * dx + dy * dy); if (d > 700.0) return;
    g_l10.xrows++; static const char* R[8] = { "scanCodeCurrent", "loaded", "dontDelete", "notInArea", "dontStreamOrInvisible", "time", "rect", "dist" };
    auto* mi = CModelInfo::GetModelInfo(e->m_nModelIndex); char eb[400]; L10Ent(eb, sizeof eb, e);
    L10Pre(h, "X"); std::fprintf(h, "list=%d reject=%s dist2d=%.9g drawDist=%.9g lodMult=%.9g radius=%.9g state=%d %s\n", g_l10.kind, R[r], d, mi ? (double)mi->m_fDrawDistance : -1.0, (double)TheCamera.m_fLODDistMultiplier, (double)g_l10.radius, (int)CStreaming::GetInfo(e->m_nModelIndex).m_LoadState, eb);
}
void BootLog10Rej(int r, const void* entity) { // r 0..7 = reject reason, 8 = requested (E row)
    BootLog146Rej(r, entity); // BOOTLOG146 (log only)
    if (r == 8 && Sq11File()) { g_l10.ent = static_cast<const CEntity*>(entity); g_l10.site = g_sq11Site; } // BOOTLOG11: entity context for the REQ rows, also outside LoadScene
    FILE* h = L10File(); if (!h || !g_l10.active || !g_l10.detail) return;
    const auto* e = static_cast<const CEntity*>(entity); auto& c = g_l10.c[g_l10.kind];
    if (r < 8) { c.rej[r]++; L10Scan(e, r, h); return; }
    c.req++; if (e->GetType() == ENTITY_TYPE_BUILDING && static_cast<const CBuilding*>(e)->m_bIsBIGBuilding) c.big++;
    char eb[400]; L10Ent(eb, sizeof eb, e); L10Pre(h, "E"); std::fprintf(h, "list=%d state=%d %s\n", g_l10.kind, (int)CStreaming::GetInfo(e->m_nModelIndex).m_LoadState, eb);
    g_l10.ent = e; g_l10.site = "AddModelsToRequestList";
}
void BootLog10Ctx(const void* entity, const char* site) { if (L10File() || Sq11File()) { g_l10.ent = static_cast<const CEntity*>(entity); g_l10.site = site ? site : ""; } }
void BootLog10Big(const void* entity, float px, float py, float pz, float farClip, bool result, bool end) {
    FILE* h = L10File(); if (!h || !g_l10.active || !g_l10.detail) return;
    if (end) { L10Pre(h, "B"); std::fprintf(h, "end bigTotal=%d inCurrentArea=%d requested=%d farPlane=%.9g lodMult=%.9g\n", g_l10.bigTotal, g_l10.bigArea, g_l10.bigOk, (double)farClip, (double)TheCamera.m_fLODDistMultiplier); std::fflush(h); return; }
    auto* e = const_cast<CEntity*>(static_cast<const CEntity*>(entity)); if (!e) { g_l10.bigTotal = g_l10.bigArea = g_l10.bigOk = 0; return; }
    g_l10.bigTotal++; const bool area = e->IsInCurrentArea(); if (area) g_l10.bigArea++; if (result) g_l10.bigOk++;
    const auto p = e->GetPosition(); const double dx = p.x - px, dy = p.y - py, d2 = std::sqrt(dx * dx + dy * dy);
    if (!result && d2 > 2500.0) return;
    if (g_l10.brows >= 6000) return;
    g_l10.brows++;
    auto* mi = CModelInfo::GetModelInfo(e->m_nModelIndex); const char* why = result ? "requested" : !area ? "notInArea" : "?";
    double mag = -1, dd = -1, br = -1;
    if (area) {
        auto* ti = mi->GetTimeInfo();
        if (ti && !CClock::GetIsTimeInRange(ti->GetTimeOn(), ti->GetTimeOff())) why = "time";
        else { const CVector dl = p - CVector{ px, py, pz }; mag = std::sqrt((dl.z * dl.z + dl.y * dl.y) + dl.x * dl.x); dd = TheCamera.m_fLODDistMultiplier * mi->m_fDrawDistance; br = mi->GetColModel()->GetBoundRadius(); if (!result) why = (mag > br + farClip) ? "farther_than_boundRadius+farClip" : "drawDist<=dist"; }
    }
    char eb[400]; L10Ent(eb, sizeof eb, e); L10Pre(h, "B"); std::fprintf(h, "result=%d why=%s dist3d=%.9g drawDist*lodMult=%.9g boundRadius=%.9g farClip=%.9g dist2d=%.9g state=%d %s\n", (int)result, why, mag, dd, br, (double)farClip, d2, (int)CStreaming::GetInfo(e->m_nModelIndex).m_LoadState, eb);
}
void BootLog10Req(int id, int flags) {
    FILE* h = L10File(); if (!h) return;
    const unsigned fc = CTimer::GetFrameCounter();
    bool watch = false; const char* wn = ""; int t3083 = -1, tbid = -2;
    if (fc >= 280 && fc <= 500 && g_l10.wrows < 400) {
        auto* m3083 = CModelInfo::GetModelInfo(3083); t3083 = m3083 ? TXDToModelId((int)m3083->m_nTxdIndex) : -1; const int tb = CTxdStore::FindTxdSlot("billbox"); tbid = tb >= 0 ? TXDToModelId(tb) : -2;
        if (id == 25638) { watch = true; wn = "ifp_fight_e"; } else if (id == 3083) { watch = true; wn = "md_poster"; } else if (id == t3083) { watch = true; wn = "txd_of_3083"; } else if (id == tbid) { watch = true; wn = "txd_billbox"; }
        else if (IsModelIFP(id) && fc >= 285 && fc <= 295) { watch = true; wn = "ifp_other"; }
    }
    const bool det = g_l10.active && g_l10.detail;
    if (!watch && !det) return;
    char nm[96]; Sh12Name(id, nm, sizeof nm); char eb[400] = "-"; if (g_l10.ent) L10Ent(eb, sizeof eb, g_l10.ent);
    char stk[400]; stk[0] = 0; if (watch || !g_l10.ent) BootStack(stk, sizeof stk, 1);
    if (watch) { g_l10.wrows++; L10Pre(h, "W"); std::fprintf(h, "%s id=%d %s flags=%#x state=%d txdModelOf3083=%d billboxTxdModel=%d site=%s ent[%s] loadScene=%d caller=%s\n", wn, id, nm, flags, (int)CStreaming::GetInfo(id).m_LoadState, t3083, tbid, g_l10.ent ? g_l10.site : "-", eb, (int)g_l10.active, stk); }
    if (det) { L10Pre(h, "Q"); std::fprintf(h, "phase=%s id=%d %s flags=%#x state=%d%s%s%s\n", g_l10.phase, id, nm, flags, (int)CStreaming::GetInfo(id).m_LoadState, g_l10.ent ? " ent[" : "", g_l10.ent ? eb : "", g_l10.ent ? "]" : ""); if (stk[0]) std::fprintf(h, "  chain=%s\n", stk); }
    std::fflush(h);
}
// BOOTLOG11 (log only, off by default). NOTSA_BOOTLOG_SQ11=<file>; rows only while recording in boot fc 1066-1112 (s1 rec 102-148), `kind fc= rec= rand= ...`:
// F = streaming state (where = update_begin / frame_end: numModelsRequested, IsVeryBusy inputs, m_loadingPriority, memory), R = request list at frame_end (position, id, flags, state), P = m_loadingPriority write (site, old -> new, chain),
// V = CStreaming::IsVeryBusy() call (result, chain), Q = CStreaming::RequestModel (id, flags, state, numModelsRequested before, the entity being scanned and its sector when there is one, the script command being executed, chain),
// X = CStreaming::RemoveModel of a model that is not NOT_LOADED (state, memory, numModelsRequested, script command, chain; the chain shows RemoveLeastUsedModel / MakeSpaceFor / script handler ...). Pure queries only.
static bool Sq11Win() { // BOOTLOG13: NOTSA_BOOTLOG_SQ11_FC=lo-hi widens / moves the boot fc window (default 1066-1112)
    static unsigned lo = 1066, hi = 1112; static bool init = false;
    if (!init) { init = true; if (const char* e = std::getenv("NOTSA_BOOTLOG_SQ11_FC")) std::sscanf(e, "%u-%u", &lo, &hi); }
    const unsigned fc = CTimer::GetFrameCounter(); return g_recording && fc >= lo && fc <= hi;
}
static FILE* Sq11Row() { FILE* h = Sq11File(); return h && Sq11Win() ? h : nullptr; }
static void Sq11Pre(FILE* h, const char* kind) { std::fprintf(h, "%s fc=%u rec=%d rand=%llu ", kind, (unsigned)CTimer::GetFrameCounter(), LoadLogRecFrame(), (unsigned long long)RandCount()); }
static void Sq11Stack(char* buf, size_t n, int skip) { // up to 18 frames; frame 0 = the function that called the BootLog11* hook (skip = 1 drops it)
    static const uintptr_t base = (uintptr_t)&StableId;
    buf[0] = 0; size_t o = 0;
#ifdef _WIN32
    void* bt[24] = {}; const USHORT c = RtlCaptureStackBackTrace((DWORD)skip + 1, 18, bt, nullptr);
    for (USHORT i = 0; i < c && o + 20 < n; i++) o += (size_t)std::snprintf(buf + o, n - o, "%s%llx", i ? "," : "", (unsigned long long)((uintptr_t)bt[i] - base));
#endif
}
static struct { const CRunningScript* s = nullptr; unsigned op = 0; long ipOff = -1; long ipSpace = -1; } g_sq11cmd;
void BootLog11Cmd(const void* script, unsigned op, bool begin) {
    if (!Sq11File()) return;
    if (!begin) { g_sq11cmd = {}; return; }
    const auto* s = static_cast<const CRunningScript*>(script);
    const uint8_t* sp = CTheScripts::ScriptSpace.data();
    g_sq11cmd = { s, op, (long)(s->m_IP - s->m_BaseIP), (s->m_IP >= sp && s->m_IP < sp + CTheScripts::ScriptSpace.size()) ? (long)(s->m_IP - sp) : -1 };
}
static void Sq11Script(char* b, size_t n) {
    if (!g_sq11cmd.s) { std::snprintf(b, n, "-"); return; }
    std::snprintf(b, n, "%.8s op=0x%X ipFromBase=0x%lx ipInScriptSpace=%ld", g_sq11cmd.s->m_szName, g_sq11cmd.op, g_sq11cmd.ipOff, g_sq11cmd.ipSpace);
}
void BootLog11Site(const char* site) { g_sq11Site = site; }
void BootLog11Frame(const char* where) {
    if (where[0] == 'u') Ifp23Snap(); // BOOTLOG23
    if (where[0] == 'u') Snd24Frame(); // BOOTLOG24: CAudioEngine::Service (and so CAESoundManager::Service) does not run under the NoAudio pin
    FILE* h = Sq11Row(); if (!h) return;
    const bool lp = CRenderer::m_loadingPriority; const int nr = (int)CStreaming::ms_numModelsRequested;
    Sq11Pre(h, "F"); std::fprintf(h, "%s numModelsRequested=%d loadingPriority=%d veryBusy=%d numPriorityRequests=%u memUsed=0x%x ms_disableStreaming=%d cutscene=%d\n", where, nr, (int)lp, (int)(lp || nr > 5), (unsigned)CStreaming::ms_numPriorityRequests,
        (unsigned)CStreaming::ms_memoryUsedBytes, (int)CStreaming::ms_disableStreaming, (int)CCutsceneMgr::IsCutsceneProcessing());
    if (where[0] == 'f' || where[0] == 'p') { // frame_end / pre_purge: the whole request list
        int nq = 0;
        for (auto* q = CStreaming::ms_pStartRequestedList->GetNext(); q && q != CStreaming::ms_pEndRequestedList && nq < 30000; q = q->GetNext(), nq++) {
            const int id = (int)CStreaming::GetModelFromInfo(q); char nm[96]; Sh12Name(id, nm, sizeof nm);
            Sq11Pre(h, "R"); std::fprintf(h, "pos=%d id=%d %s state=%d flags=0x%x cdSize=%u\n", nq, id, nm, (int)q->m_LoadState, (unsigned)q->m_Flags, (unsigned)q->m_CDSize);
        }
        Sq11Pre(h, "R"); std::fprintf(h, "listLength=%d\n", nq);
    }
    std::fflush(h);
}
void BootLog11Prio(const char* site, int oldv, int newv) {
    FILE* h = Sq11Row(); if (!h) return;
    char stk[600]; Sq11Stack(stk, sizeof stk, 1);
    char eb[400] = "-"; if (g_l10.ent) L10Ent(eb, sizeof eb, g_l10.ent); // BOOTLOG13: the entity of the render scan that sets the priority (BootLog10Ctx is set before this call)
    Sq11Pre(h, "P"); std::fprintf(h, "site=%s old=%d new=%d numModelsRequested=%d ent[%s] chain=%s\n", site, oldv, newv, (int)CStreaming::ms_numModelsRequested, eb, stk); std::fflush(h);
}
void BootLog11Conv(int id, const char* via) { // BOOTLOG13: C row = a model converted (loaded) with its state before the call
    Veh16Watch('C', id, 0);
    Ifp23('C', id, via);
    FILE* h = Sq11Row(); if (!h) return;
    char nm[96]; Sh12Name(id, nm, sizeof nm); char stk[600]; Sq11Stack(stk, sizeof stk, 1);
    Sq11Pre(h, "C"); std::fprintf(h, "id=%d %s via=%s state=%d flags=0x%x cdSize=%u memUsed=0x%x numModelsRequested=%d loadingPriority=%d chain=%s\n", id, nm, via, (int)CStreaming::GetInfo(id).m_LoadState, (unsigned)CStreaming::GetInfo(id).m_Flags,
        (unsigned)CStreaming::GetInfo(id).m_CDSize, (unsigned)CStreaming::ms_memoryUsedBytes, (int)CStreaming::ms_numModelsRequested, (int)CRenderer::m_loadingPriority, stk); std::fflush(h);
}
void BootLog11Busy(bool result) {
    FILE* h = Sq11Row(); if (!h) return;
    char stk[600]; Sq11Stack(stk, sizeof stk, 1);
    Sq11Pre(h, "V"); std::fprintf(h, "IsVeryBusy=%d loadingPriority=%d numModelsRequested=%d chain=%s\n", (int)result, (int)CRenderer::m_loadingPriority, (int)CStreaming::ms_numModelsRequested, stk); std::fflush(h);
}
void BootLog11Req(int id, int flags) {
    Veh16Watch('Q', id, flags);
    { char e[32]; std::snprintf(e, sizeof e, "reqFlags=%#x", flags); Ifp23('Q', id, e); }
    FILE* h = Sq11Row(); if (!h) return;
    char nm[96]; Sh12Name(id, nm, sizeof nm); char eb[400] = "-"; if (g_l10.ent) L10Ent(eb, sizeof eb, g_l10.ent);
    char sc[160]; Sq11Script(sc, sizeof sc); char stk[600]; Sq11Stack(stk, sizeof stk, 1);
    Sq11Pre(h, "Q"); std::fprintf(h, "id=%d %s flags=%#x state=%d cdSize=%u numModelsRequested=%d site=%s ent[%s] script[%s] chain=%s\n", id, nm, flags, (int)CStreaming::GetInfo(id).m_LoadState, (unsigned)CStreaming::GetInfo(id).m_CDSize, (int)CStreaming::ms_numModelsRequested, g_l10.ent ? g_l10.site : "-", eb, sc, stk); std::fflush(h);
}
void BootLog11Remove(int id) {
    Veh16Watch('X', id, 0);
    Ifp23('X', id, nullptr);
    FILE* h = Sq11Row(); if (!h) return;
    const auto st = CStreaming::GetInfo(id).m_LoadState; if (st == LOADSTATE_NOT_LOADED) return;
    char nm[96]; Sh12Name(id, nm, sizeof nm); char sc[160]; Sq11Script(sc, sizeof sc); char stk[600]; Sq11Stack(stk, sizeof stk, 1);
    Sq11Pre(h, "X"); std::fprintf(h, "id=%d %s state=%d flags=0x%x cdSize=%u memUsed=0x%x numModelsRequested=%d script[%s] chain=%s\n", id, nm, (int)st, (unsigned)CStreaming::GetInfo(id).m_Flags, (unsigned)CStreaming::GetInfo(id).m_CDSize, (unsigned)CStreaming::ms_memoryUsedBytes,
        (int)CStreaming::ms_numModelsRequested, sc, stk); std::fflush(h);
}
// BOOTLOG16 (log only, off by default). NOTSA_BOOTLOG_VEH16=<file>, window NOTSA_BOOTLOG_VEH16_REC=lo-hi (recorded frames, default 832-838). Pure queries only.
// G = snapshot (tag, fc, rec, rand, numModelsRequested, memUsed, the id lists of ms_vehiclesLoaded / Appropriate / InAppropriate / Boats / gang groups, vehicle model ids (400-611) that are LOADED or in another non-NOT_LOADED state),
// K/A/R/C = CLoadedCarGroup Clear / AddMember / RemoveMember / ReclassifyLoadedCars with caller chain, P = PickRandomCar entry with chain.
// NOTSA_BOOTLOG_WATCH16=<id>: Q (RequestModel) / C (ConvertBufferToObject) / X (RemoveModel) rows of that model at any time (boot and recording), same file.
static bool Veh16Win() {
    static int lo = 832, hi = 838; static bool init = false;
    if (!init) { init = true; if (const char* e = std::getenv("NOTSA_BOOTLOG_VEH16_REC")) std::sscanf(e, "%d-%d", &lo, &hi); }
    const int r = LoadLogRecFrame(); return g_recording && r >= lo && r <= hi;
}
static FILE* Veh16File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_VEH16", f, init); }
static FILE* Veh16Row() { FILE* h = Veh16File(); return h && Veh16Win() ? h : nullptr; }
static void Veh16List(FILE* h, const char* nm, CLoadedCarGroup& g) {
    std::fprintf(h, " %s(%u)=", nm, (unsigned)g.CountMembers());
    for (uint32 i = 0; i < g.CountMembers(); i++) std::fprintf(h, "%s%d", i ? "," : "", (int)g.GetMember(i));
}
static const char* Veh16Name(const void* group) {
    static char buf[16];
    if (group == &CPopulation::m_AppropriateLoadedCars) return "Appropriate";
    if (group == &CPopulation::m_InAppropriateLoadedCars) return "InAppropriate";
    if (group == &CPopulation::m_LoadedBoats) return "Boats";
    if (group == &CStreaming::ms_vehiclesLoaded) return "StreamingVehiclesLoaded";
    for (size_t i = 0; i < CPopulation::m_LoadedGangCars.size(); i++) if (group == &CPopulation::m_LoadedGangCars[i]) { std::snprintf(buf, sizeof buf, "Gang%zu", i); return buf; }
    return "Other";
}
static void Veh16Pre(FILE* h, const char* kind) { std::fprintf(h, "%s fc=%u rec=%d rand=%llu ", kind, (unsigned)CTimer::GetFrameCounter(), LoadLogRecFrame(), (unsigned long long)RandCount()); }
static void Veh16Group(FILE* h, char kind, const void* group, int model, const char* stk) {
    const char k[2] = { kind, 0 }; Veh16Pre(h, k);
    std::fprintf(h, "group=%s model=%d caller=%s", Veh16Name(group), model, stk);
    Veh16List(h, "app", CPopulation::m_AppropriateLoadedCars); Veh16List(h, "inapp", CPopulation::m_InAppropriateLoadedCars); Veh16List(h, "vehLoaded", CStreaming::ms_vehiclesLoaded);
    std::fputc(10, h); std::fflush(h);
}
void BootLog16Snap(const char* tag) {
    FILE* h = Veh16Row(); if (!h) return;
    Veh16Pre(h, "G");
    std::fprintf(h, "tag=%s numModelsRequested=%d memUsed=0x%x currArea=%d", tag, (int)CStreaming::ms_numModelsRequested, (unsigned)CStreaming::ms_memoryUsedBytes, (int)CGame::currArea);
    Veh16List(h, "vehLoaded", CStreaming::ms_vehiclesLoaded); Veh16List(h, "app", CPopulation::m_AppropriateLoadedCars); Veh16List(h, "inapp", CPopulation::m_InAppropriateLoadedCars); Veh16List(h, "boats", CPopulation::m_LoadedBoats);
    for (size_t i = 0; i < CPopulation::m_LoadedGangCars.size(); i++) if (!CPopulation::m_LoadedGangCars[i].Empty()) { char nm[16]; std::snprintf(nm, sizeof nm, "gang%zu", i); Veh16List(h, nm, CPopulation::m_LoadedGangCars[i]); }
    int nl = 0; std::string ids, other;
    for (int id = 400; id <= 611; id++) {
        const auto st = (int)CStreaming::GetInfo(id).m_LoadState; if (st == (int)LOADSTATE_NOT_LOADED) continue;
        auto* mi = CModelInfo::GetModelInfo(id); const int ref = mi ? (int)(int16)mi->m_nRefCount : -1;
        char b[48];
        if (st == (int)LOADSTATE_LOADED) { std::snprintf(b, sizeof b, "%s%d:r%d", ids.empty() ? "" : ",", id, ref); ids += b; nl++; }
        else { std::snprintf(b, sizeof b, "%s%d:r%d:s%d", other.empty() ? "" : ",", id, ref, st); other += b; }
    }
    std::fprintf(h, " modelsLoaded(%d)=%s modelsOtherState=%s\n", nl, ids.c_str(), other.c_str()); std::fflush(h);
}
void BootLog16Pick(const void* group, bool notTooMany, bool onlyNormal) {
    FILE* h = Veh16Row(); if (!h) return;
    char stk[400]; BootStack(stk, sizeof stk, 1);
    Veh16Pre(h, "P"); std::fprintf(h, "group=%s notTooMany=%d onlyNormal=%d chain=%s\n", Veh16Name(group), (int)notTooMany, (int)onlyNormal, stk);
    auto& g = *const_cast<CLoadedCarGroup*>(static_cast<const CLoadedCarGroup*>(group)); // member state: id:loadState:streamingFlags:inLoadedList:ref
    Veh16Pre(h, "p"); std::fprintf(h, "members");
    for (uint32 i = 0; i < g.CountMembers(); i++) { const int m = (int)g.GetMember(i); const auto& si = CStreaming::GetInfo(m); auto* mi = CModelInfo::GetModelInfo(m); std::fprintf(h, " %d:s%d:f0x%x:list%d:ref%d", m, (int)si.m_LoadState, (unsigned)si.m_Flags, (int)si.InList(), mi ? (int)(int16)mi->m_nRefCount : -1); }
    std::fputc(10, h); std::fflush(h);
}
void BootLog16Del(int id, bool mission) {
    if (id < 400 || id > 611) return;
    FILE* h = Veh16File(); if (!h) return;
    const auto& si = CStreaming::GetInfo(id); char stk[400]; BootStack(stk, sizeof stk, 1);
    Veh16Pre(h, "D"); std::fprintf(h, "id=%d mission=%d state=%d flags(before)=0x%x inList(before)=%d chain=%s\n", id, (int)mission, (int)si.m_LoadState, (unsigned)si.m_Flags, (int)si.InList(), stk); std::fflush(h);
}
static void Veh16Watch(char kind, int id, int flags) {
    static int w = -2; if (w == -2) { const char* e = std::getenv("NOTSA_BOOTLOG_WATCH16"); w = e && e[0] ? std::atoi(e) : -1; }
    if (w < 0 || id != w) return;
    FILE* h = Veh16File(); if (!h) return;
    char nm[96]; Sh12Name(id, nm, sizeof nm); char sc[160]; Sq11Script(sc, sizeof sc); char stk[600]; Sq11Stack(stk, sizeof stk, 2);
    const char k[2] = { kind, 0 };
    Veh16Pre(h, k); std::fprintf(h, "id=%d %s flags=%#x state=%d sflags=0x%x cdSize=%u memUsed=0x%x numModelsRequested=%d script[%s] chain=%s\n", id, nm, flags, (int)CStreaming::GetInfo(id).m_LoadState, (unsigned)CStreaming::GetInfo(id).m_Flags, (unsigned)CStreaming::GetInfo(id).m_CDSize, (unsigned)CStreaming::ms_memoryUsedBytes, (int)CStreaming::ms_numModelsRequested, sc, stk); std::fflush(h);
}
// BOOTLOG12 (log only, off by default). NOTSA_BOOTLOG_ANIM12=<file>: rows only while recording s1 frames 103-106 (rec = LoadLogRecFrame).
// A = CAnimManager::AddAnimBlockRef / RemoveAnimBlockRef / RemoveAnimBlockRefWithoutDelete (block index + name, RefCnt before -> after, the RefCnt of int_house / int_office / fight_e, chain),
// M = CPlayerPed::ProcessAnimGroups melee block (point = entry / request / exit; m_nMeleeWeaponAnimReferenced and ...Extra, weapon, base combo, fighting style, in-vehicle, the release flags, the same three RefCnts). Pure queries only.
static FILE* Anim12File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_ANIM12", f, init); }
static FILE* Anim12Row() { FILE* h = Anim12File(); if (!h || !g_recording) return nullptr; const int r = LoadLogRecFrame(); return (r >= 103 && r <= 106) ? h : nullptr; }
static void Anim12Watch(char* b, size_t n) {
    static const char* const names[3] = { "int_house", "int_office", "fight_e" }; b[0] = 0; size_t o = 0;
    for (const char* nm : names) {
        const int idx = CAnimManager::GetAnimationBlockIndex(nm);
        const CAnimBlock* blk = idx >= 0 ? &CAnimManager::GetAnimBlocks()[(size_t)idx] : nullptr;
        o += (size_t)std::snprintf(b + o, n - o, "%s%s=%d/loaded%d/ref%d", o ? " " : "", nm, idx, blk ? (int)blk->IsLoaded : -1, blk ? (int)blk->RefCnt : -1);
    }
}
void BootLog12Anim(const char* what, int idx, int before, int after) {
    { char e[96]; std::snprintf(e, sizeof e, "anim=%s refBefore=%d refAfter=%d", what, before, after); Ifp23('A', IFPToModelId(idx), e); } // BOOTLOG23
    FILE* h = Anim12Row(); if (!h) return;
    char w[200]; Anim12Watch(w, sizeof w); char stk[600]; Sq11Stack(stk, sizeof stk, 1);
    const char* nm = (idx >= 0 && idx < (int)CAnimManager::GetAnimBlocks().size()) ? CAnimManager::GetAnimBlocks()[(size_t)idx].Name : "?";
    std::fprintf(h, "A fc=%u rec=%d rand=%llu %s idx=%d %s refBefore=%d refAfter=%d watched[%s] chain=%s\n", (unsigned)CTimer::GetFrameCounter(), LoadLogRecFrame(), (unsigned long long)RandCount(), what, idx, nm, before, after, w, stk); std::fflush(h);
}
void BootLog12Melee(const char* point, unsigned ref, unsigned refExtra, int weaponType, int baseCombo, int fightStyle, int inVehicle, int relW, int relS) {
    FILE* h = Anim12Row(); if (!h) return;
    char w[200]; Anim12Watch(w, sizeof w); char stk[600]; Sq11Stack(stk, sizeof stk, 1);
    std::fprintf(h, "M fc=%u rec=%d rand=%llu %s melee=%u meleeExtra=%u weapon=%d baseCombo=%d fightStyle=%d inVehicle=%d releaseWeapon=%d releaseStyle=%d watched[%s] chain=%s\n", (unsigned)CTimer::GetFrameCounter(), LoadLogRecFrame(), (unsigned long long)RandCount(), point, ref, refExtra, weaponType, baseCombo, fightStyle, inVehicle, relW, relS, w, stk); std::fflush(h);
}
// BOOTLOG13 item 2 (log only, off by default). NOTSA_BOOTLOG_BIKE13=<file> (window NOTSA_BOOTLOG_BIKE13_REC=lo-hi, default 363-366): vehicle pool slot 15 only, `B rec fc rand point | ...`, every float as bits/%.9g.
static FILE* Bike13File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_BIKE13", f, init); }
bool BootLog13BikeOn(const void* bike) {
    static int lo = 363, hi = 366; static bool init = false;
    if (!init) { init = true; if (const char* e = std::getenv("NOTSA_BOOTLOG_BIKE13_REC")) std::sscanf(e, "%d-%d", &lo, &hi); }
    if (!Bike13File() || !g_recording) return false;
    const int r = LoadLogRecFrame(); if (r < lo || r > hi) return false;
    auto* pool = GetVehiclePool(); return pool && bike && (int)pool->GetIndex(const_cast<CVehicle*>(static_cast<const CVehicle*>(bike))) == 15;
}
const char* BootLog13F(float v) { static char ring[32][32]; static unsigned n = 0; char* b = ring[n++ & 31]; std::snprintf(b, 32, "%08x/%.9g", std::bit_cast<uint32_t>(v), (double)v); return b; }
void BootLog13Bike(const void* bike, const char* point, const char* fmt, ...) {
    if (!BootLog13BikeOn(bike)) return;
    FILE* h = Bike13File();
    std::fprintf(h, "B rec=%d fc=%u rand=%llu %s | ", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), point);
    va_list ap; va_start(ap, fmt); std::vfprintf(h, fmt, ap); va_end(ap); std::fputc('\n', h); std::fflush(h);
}
void BootLog13BikeState(const CBike* b, const char* point) {
    if (!BootLog13BikeOn(b)) return;
    const auto& r = b->m_RideAnimData; const auto F = [](float v) { return BootLog13F(v); };
    BootLog13Bike(b, point, "status=%d model=%d side=%d pickedUp=%d wheelieCam=%d fake=%d colProc=%d | BarSteer=%s Lean=%s DesLean=%s LeanFwd=%s AnimLeanLeft=%s AnimLeanFwd=%s steer=%s | moveSpeed=%s,%s,%s turnSpeed=%s,%s,%s | pos=%s,%s,%s | fwd=%s,%s,%s right=%s,%s,%s up=%s,%s,%s | groundRight=%s,%s,%s avgN=%s,%s,%s",
        (int)b->GetStatus(), (int)b->m_nModelIndex, (int)b->bikeFlags.bOnSideStand, (int)b->bikeFlags.bGettingPickedUp, (int)b->bikeFlags.bWheelieForCamera, (int)b->m_nFakePhysics, (int)b->vehicleFlags.bVehicleColProcessed,
        F(r.BarSteerAngle), F(r.LeanAngle), F(r.DesiredLeanAngle), F(r.LeanFwd), F(r.AnimLeanLeft), F(r.AnimLeanFwd), F(b->m_fSteerAngle),
        F(b->m_vecMoveSpeed.x), F(b->m_vecMoveSpeed.y), F(b->m_vecMoveSpeed.z), F(b->m_vecTurnSpeed.x), F(b->m_vecTurnSpeed.y), F(b->m_vecTurnSpeed.z),
        F(b->GetPosition().x), F(b->GetPosition().y), F(b->GetPosition().z), F(b->GetForward().x), F(b->GetForward().y), F(b->GetForward().z), F(b->GetRight().x), F(b->GetRight().y), F(b->GetRight().z), F(b->GetUp().x), F(b->GetUp().y), F(b->GetUp().z),
        F(b->m_vecGroundRight.x), F(b->m_vecGroundRight.y), F(b->m_vecGroundRight.z), F(b->m_vecAveGroundNormal.x), F(b->m_vecAveGroundNormal.y), F(b->m_vecAveGroundNormal.z));
}
// BOOTLOG13 item 3 (log only, off by default). NOTSA_BOOTLOG_PICK13=<file> (window NOTSA_BOOTLOG_PICK13_REC=lo-hi, default 0-2; NOTSA_BOOTLOG_PICK13_SLOT, default 133): the object of CPickups::aPickUps[slot].
// P rows = matrix / flags of that object at CObject::PreRender entry / DoPickUpEffects entry / return points / after UpdateRwMatrix, S rows = per frame summary at OnFrame (call counters of PreRender and DoPickUpEffects).
static FILE* Pick13File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_PICK13", f, init); }
static int Pick13Slot() { static int s = -1; if (s < 0) { const char* e = std::getenv("NOTSA_BOOTLOG_PICK13_SLOT"); s = e ? std::atoi(e) : 133; } return s; }
static struct { int rec = -999; int pre = 0, eff = 0, skipRender = 0; } g_pick13;
static bool Pick13Win() {
    static int lo = 0, hi = 2; static bool init = false;
    if (!init) { init = true; if (const char* e = std::getenv("NOTSA_BOOTLOG_PICK13_REC")) std::sscanf(e, "%d-%d", &lo, &hi); }
    if (!Pick13File() || !g_recording) return false; const int r = LoadLogRecFrame(); return r >= lo && r <= hi;
}
void BootLog13Pick(const CObject* obj, const char* point, const char* extra) {
    if (!obj || !Pick13Win()) return;
    const int slot = Pick13Slot(); auto* op = GetObjectPool(); if (!op || slot < 0 || op->GetAt(slot) != obj) return; // slot = OBJECT pool slot (s1 dump `ob 133:1277`)
    int pk = -1; for (int i = 0; i < (int)CPickups::aPickUps.size(); i++) if (CPickups::aPickUps[(size_t)i].m_pObject == obj) { pk = i; break; }
    FILE* h = Pick13File(); const int rec = LoadLogRecFrame();
    if (g_pick13.rec != rec) g_pick13 = {};
    g_pick13.rec = rec;
    if (!std::strncmp(point, "PreRender:entry", 15)) g_pick13.pre++;
    if (!std::strncmp(point, "DoPickUpEffects:entry", 21)) g_pick13.eff++;
    if (!std::strncmp(point, "DoPickUpEffects:invisible", 25)) g_pick13.skipRender++;
    const auto B = [](float v) { return std::bit_cast<uint32_t>(v); };
    std::fprintf(h, "P rec=%d fc=%u rand=%llu %s objSlot=%d pickupSlot=%d model=%d timeMs=%u | bDoNotRender=%d isPickup=%d usesCollision=%d visible=%d hasPreRenderEffects=%d bonus=%d cost=%d scale=%08x ", rec, (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), point, slot, pk, (int)obj->m_nModelIndex, (unsigned)CTimer::GetTimeInMS(),
        (int)obj->objectFlags.bDoNotRender, (int)obj->objectFlags.bIsPickup, (int)obj->m_bUsesCollision, (int)obj->m_bIsVisible, (int)obj->m_bHasPreRenderEffects, (int)obj->m_nBonusValue, (int)obj->m_wCostValue, B(obj->m_fScale));
    if (obj->m_matrix) {
        uint32_t w[16]; static_assert(sizeof(w) == 0x40); std::memcpy(w, static_cast<const CMatrix*>(obj->m_matrix), sizeof(w));
        std::fprintf(h, "matrix(right,flags,fwd,pad1,up,pad2,pos,pad3):");
        for (int i = 0; i < 16; i++) { float v; std::memcpy(&v, &w[i], 4); std::fprintf(h, " %08x/%.9g", w[i], (double)v); }
    } else {
        std::fprintf(h, "nomatrix placement=%08x,%08x,%08x heading=%08x", B(obj->m_placement.m_vPosn.x), B(obj->m_placement.m_vPosn.y), B(obj->m_placement.m_vPosn.z), B(obj->m_placement.m_fHeading));
    }
    std::fprintf(h, " %s\n", extra ? extra : ""); std::fflush(h);
}
void BootLog13PickFrame() { // OnFrame: per-frame summary + the matrix at the end of the frame (the hash samples after this)
    if (!Pick13Win()) return;
    const int slot = Pick13Slot(); auto* op = GetObjectPool(); if (!op || slot < 0) return;
    CObject* o = op->GetAt(slot); FILE* h = Pick13File(); const int rec = LoadLogRecFrame();
    const int pre = g_pick13.rec == rec ? g_pick13.pre : 0, eff = g_pick13.rec == rec ? g_pick13.eff : 0, skip = g_pick13.rec == rec ? g_pick13.skipRender : 0;
    int pk = -1; for (int i = 0; o && i < (int)CPickups::aPickUps.size(); i++) if (CPickups::aPickUps[(size_t)i].m_pObject == o) { pk = i; break; }
    std::fprintf(h, "S rec=%d fc=%u rand=%llu frame_end objSlot=%d object=%s pickupSlot=%d pickupType=%d model=%d areaCode=%d currArea=%d preRenderCalls=%d doPickUpEffectsCalls=%d invisibleExits=%d\n", rec, (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), slot, o ? "yes" : "no", pk,
        pk >= 0 ? (int)CPickups::aPickUps[(size_t)pk].m_nPickupType : -1, o ? (int)o->m_nModelIndex : -1, o ? (int)(uint8)o->GetAreaCode() : -1, (int)CGame::currArea, pre, eff, skip);
    if (o) BootLog13Pick(o, "frame_end", nullptr);
}
// BOOTLOG14 item 5 (log only, off by default). NOTSA_BOOTLOG_CRIME14=<file> (window NOTSA_BOOTLOG_CRIME14_REC=lo-hi, default 1840-1870): crime reports.
//   `<kind> seq rec fc rand ... | before` at entry and `e seq ... | after` at exit; wl = player WantedLevel, chaos = m_ChaosLevel, mul = m_Multiplier, q = queued crimes of the player's wanted data.
//   K = CCrime::ReportCrime (type, victim entity pool+slot+model, offender ped slot/model/isPlayer, offender pos), R = CWanted::RegisterCrime, I = CWanted::RegisterCrime_Immediately (type, id key, pos, queue before / after),
//   N = CWanted::ReportCrimeNow (type, pos). Pure queries only.
static FILE* Crime14File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_CRIME14", f, init); }
static bool Crime14Win() {
    static int lo = 1840, hi = 1870; static bool init = false;
    if (!init) { init = true; if (const char* e = std::getenv("NOTSA_BOOTLOG_CRIME14_REC")) std::sscanf(e, "%d-%d", &lo, &hi); }
    if (!Crime14File() || !g_recording) return false; const int r = LoadLogRecFrame(); return r >= lo && r <= hi;
}
static void Crime14Ent(char* b, size_t n, const CEntity* e) {
    if (!e) { std::snprintf(b, n, "null"); return; }
    const char* k = "other"; int slot = -1;
    if (e->GetIsTypePed()) { k = "ped"; slot = (int)GetPedPool()->GetIndex(const_cast<CPed*>(static_cast<const CPed*>(e))); }
    else if (e->GetIsTypeVehicle()) { k = "veh"; slot = (int)GetVehiclePool()->GetIndex(const_cast<CVehicle*>(static_cast<const CVehicle*>(e))); }
    else if (e->GetIsTypeObject()) { k = "obj"; slot = (int)GetObjectPool()->GetIndex(const_cast<CObject*>(static_cast<const CObject*>(e))); }
    std::snprintf(b, n, "%s slot=%d model=%d type=%d", k, slot, (int)e->m_nModelIndex, (int)e->GetType());
}
static void Crime14State(char* b, size_t n, const void* wanted) {
    CWanted* pw = FindPlayerWanted(); int q = 0;
    if (pw) for (auto& c : pw->m_CrimesBeingQd) { if (c.m_nCrimeType != CRIME_NONE) q++; }
    std::snprintf(b, n, "wl=%d chaos=%d mul=%08x q=%d%s", pw ? (int)pw->GetWantedLevel() : -1, pw ? (int)pw->m_ChaosLevel : -1, pw ? std::bit_cast<uint32_t>(pw->m_Multiplier) : 0u, q, wanted && wanted != pw ? " (non-player wanted)" : "");
}
static void Crime14Queue(FILE* h) {
    CWanted* pw = FindPlayerWanted(); if (!pw) return; std::fprintf(h, " queue[");
    for (int i = 0; i < 16; i++) { auto& c = pw->m_CrimesBeingQd[i]; if (c.m_nCrimeType != CRIME_NONE) std::fprintf(h, "%d:%d/%08x/rep%d ", i, (int)c.m_nCrimeType, (unsigned)c.m_nCrimeId, (int)c.m_bAlreadyReported); }
    std::fprintf(h, "]");
}
int BootLog14Begin(char kind, int type, const void* victim, const void* by, float x, float y, float z, unsigned id, int flag, const void* wanted) {
    if (!Crime14Win()) return -1;
    static int s_seq = 0; const int seq = ++s_seq; FILE* h = Crime14File();
    char vb[96], ob[96], st[200], stk[600]; Crime14Ent(vb, sizeof vb, static_cast<const CEntity*>(victim)); Crime14Ent(ob, sizeof ob, static_cast<const CEntity*>(by)); Crime14State(st, sizeof st, wanted); Sq11Stack(stk, sizeof stk, 1);
    const CPed* bp = static_cast<const CPed*>(by);
    std::fprintf(h, "%c seq=%d rec=%d fc=%u rand=%llu crime=%d victim[%s] offender[%s player=%d] pos=%08x/%.9g,%08x/%.9g,%08x/%.9g id=%08x flag=%d | before %s chain=%s", kind, seq, LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), type, vb, ob, bp ? (int)bp->IsPlayer() : -1,
        std::bit_cast<uint32_t>(x), (double)x, std::bit_cast<uint32_t>(y), (double)y, std::bit_cast<uint32_t>(z), (double)z, id, flag, st, stk);
    if (kind == 'R' || kind == 'I') Crime14Queue(h);
    std::fputc('\n', h); std::fflush(h); return seq;
}
void BootLog14End(int seq, char kind) {
    if (seq < 0) return; FILE* h = Crime14File(); if (!h) return;
    char st[200]; Crime14State(st, sizeof st, nullptr);
    std::fprintf(h, "e seq=%d kind=%c rec=%d rand=%llu | after %s", seq, kind, LoadLogRecFrame(), (unsigned long long)RandCount(), st);
    if (kind == 'R' || kind == 'I') Crime14Queue(h);
    std::fputc('\n', h); std::fflush(h);
}
// BOOTLOG15 (log only, off by default). NOTSA_BOOTLOG_OBJ15=<file> (window NOTSA_BOOTLOG_OBJ15_REC=lo-hi, default 670-672): live rows of the objects of interest (model 1385 / 3053, object slot 112)
//   `rec fc rand TAG {tag} ...fields...`; tags (set by the callers in CWorld::Process): W = entry of Process, B / A = before / after ProcessControl, P / Q = before / after ProcessControlLogic,
//   K / k = before / after the ProcessCollision of a moving entity that is not in a safe position (k only if it ran). Pure queries only.
static FILE* Obj15File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_OBJ15", f, init); }
static bool Obj15Win() {
    static int lo = 670, hi = 672; static bool init = false;
    if (!init) { init = true; if (const char* e = std::getenv("NOTSA_BOOTLOG_OBJ15_REC")) std::sscanf(e, "%d-%d", &lo, &hi); }
    if (!Obj15File() || !g_recording) return false; const int r = LoadLogRecFrame(); return r >= lo && r <= hi;
}
void BootLog15Obj(const void* entity, const char* tag) {
    if (!entity || !Obj15Win()) return;
    const auto* en = static_cast<const CEntity*>(entity);
    if (!en->GetIsTypeObject()) return;
    auto* o = const_cast<CObject*>(static_cast<const CObject*>(en));
    const int slot = (int)GetObjectPool()->GetIndex(o);
    if (!Obx15Match(*o, slot)) return;
    std::string line; Obx15LineAdapter ad{ line }; Obx15Fields(ad, *o, slot);
    std::fprintf(Obj15File(), "%d %u %llu TAG %s%s\n", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), tag, line.c_str()); std::fflush(Obj15File());
}
void BootLog15ObjAll(const char* tag) {
    if (!Obj15Win()) return;
    if (auto* op = GetObjectPool()) { for (size_t i = 0, sz = (size_t)op->GetSize(); i < sz; i++) { if (auto* o = op->GetAt(i)) BootLog15Obj(o, tag); } }
}
// BOOTLOG18 (log only, off by default, pure queries). NOTSA_BOOTLOG_PLAYER18=<file>, recorded frames NOTSA_BOOTLOG_PLAYER18_REC=lo-hi (default 1494-1497):
//   `rec fc rand P first=0|1 chg=0|1 prev=[previous poll tag] now=[tag] old=x,y,z,rot new=x,y,z,rot ...`; a row is written for the first poll of a recorded frame and whenever the player ped position or m_fCurrentRotation changed since the previous poll.
//   Poll points: every SH10_MARK stage boundary of CGame::Process, after every script command (tag `cmd NAME op=0xNNNN ip=0xNN`), around ProcessControl / ProcessCollision / ProcessShift of every moving entity and between the passes of CWorld::Process.
//   S rows = CPlaceable::SetPosn on the player ped (old/new position, caller chain).
static FILE* P18File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_PLAYER18", f, init); }
static bool P18Win() {
    static int lo = 1494, hi = 1497; static bool init = false;
    if (!init) { init = true; if (const char* e = std::getenv("NOTSA_BOOTLOG_PLAYER18_REC")) std::sscanf(e, "%d-%d", &lo, &hi); }
    if (!P18File() || !g_recording) return false; const int r = LoadLogRecFrame(); return r >= lo && r <= hi;
}
static uint32_t g_p18last[4]; static bool g_p18have = false; static int g_p18rec = -999; static char g_p18prev[160] = "start";
static struct { const CRunningScript* s = nullptr; unsigned op = 0; long ip = -1; } g_p18cmd;
void BootLog18Poll(const char* tag) {
    if (!P18Win()) return;
    auto* ped = FindPlayerPed(0); if (!ped) return;
    const CVector p = ped->GetPosition();
    const uint32_t cur[4] = { std::bit_cast<uint32_t>(p.x), std::bit_cast<uint32_t>(p.y), std::bit_cast<uint32_t>(p.z), std::bit_cast<uint32_t>(ped->m_fCurrentRotation) };
    const int rec = LoadLogRecFrame();
    const bool first = rec != g_p18rec, chg = g_p18have && std::memcmp(cur, g_p18last, sizeof cur) != 0;
    if (first || chg) {
        std::fprintf(P18File(), "%d %u %llu P first=%d chg=%d prev=[%s] now=[%s] old=%08x,%08x,%08x,%08x new=%08x,%08x,%08x,%08x newf=%.9g,%.9g,%.9g,rot %.9g mv=%.9g,%.9g,%.9g status=%d\n", rec, (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), (int)first, (int)chg, g_p18prev, tag,
            g_p18last[0], g_p18last[1], g_p18last[2], g_p18last[3], cur[0], cur[1], cur[2], cur[3], p.x, p.y, p.z, ped->m_fCurrentRotation, ped->m_vecMoveSpeed.x, ped->m_vecMoveSpeed.y, ped->m_vecMoveSpeed.z, (int)ped->GetStatus());
        std::fflush(P18File());
    }
    std::memcpy(g_p18last, cur, sizeof cur); g_p18have = true; g_p18rec = rec; std::snprintf(g_p18prev, sizeof g_p18prev, "%s", tag);
}
void BootLog18Ent(const void* entity, const char* what) {
    if (!P18Win() || !entity) return;
    const auto* en = static_cast<const CEntity*>(entity);
    int slot = -1; const char* k = "other";
    if (en->GetIsTypePed()) { k = "ped"; slot = (int)GetPedPool()->GetIndex(const_cast<CPed*>(en->AsPed())); }
    else if (en->GetIsTypeVehicle()) { k = "veh"; slot = (int)GetVehiclePool()->GetIndex(const_cast<CVehicle*>(en->AsVehicle())); }
    else if (en->GetIsTypeObject()) { k = "obj"; slot = (int)GetObjectPool()->GetIndex(const_cast<CObject*>(static_cast<const CObject*>(en))); }
    char b[160]; std::snprintf(b, sizeof b, "%s %s slot=%d model=%d", what, k, slot, (int)en->m_nModelIndex);
    BootLog18Poll(b);
}
void BootLog18CmdBegin(const void* script, unsigned op) {
    if (!P18Win()) return;
    const auto* s = static_cast<const CRunningScript*>(script); g_p18cmd = { s, op, (long)(s->m_IP - s->m_BaseIP) };
}
void BootLog18CmdEnd() {
    if (!P18Win() || !g_p18cmd.s) return;
    char b[160]; std::snprintf(b, sizeof b, "cmd %.8s op=0x%X ip=0x%lx", g_p18cmd.s->m_szName, g_p18cmd.op, g_p18cmd.ip);
    g_p18cmd = {}; BootLog18Poll(b);
}
void BootLog18SetPosn(const void* placeable, float x, float y, float z) {
    if (!P18Win()) return;
    auto* ped = FindPlayerPed(0); if (!ped || static_cast<const CPlaceable*>(ped) != static_cast<const CPlaceable*>(placeable)) return;
    char st[500]; BootStack(st, sizeof st, 1); const CVector o = ped->GetPosition();
    std::fprintf(P18File(), "%d %u %llu S SetPosn old=%.9g,%.9g,%.9g new=%.9g,%.9g,%.9g lastPoll=[%s] cmd=%s chain=%s\n", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), o.x, o.y, o.z, x, y, z, g_p18prev,
        g_p18cmd.s ? g_p18cmd.s->m_szName : "-", st);
    std::fflush(P18File());
}
// BOOTLOG19 (log only, off by default, pure queries). Item 1: NOTSA_BOOTLOG_GANG19=<file> (ped pool slot NOTSA_BOOTLOG_GANG19_SLOT, default 21; recorded frames NOTSA_BOOTLOG_GANG19_REC=lo-hi default 860-908, task tree NOTSA_BOOTLOG_GANG19_TREE=lo-hi default 893-908):
//   W rows = every write point of CTaskComplexGangFollower::m_Offset (tag = writer, old / new value, m_Arg3C, flags, leader, caller chain, compact task tree), seek rows E/N/C/S/P = CTaskComplexSeekEntity entry / CreateNextSubTask / ControlSubTask entries,
//   seek position results and CreateSubTask(type) of that ped, T rows = task tree + gang follower fields at every frame end.
// Item 2: NOTSA_BOOTLOG_OBJ19=<file> (object pool slot NOTSA_BOOTLOG_OBJ19_SLOT default 102, NOTSA_BOOTLOG_OBJ19_REC=lo-hi default 908-911): K rows = ScanSectorList entry for a sector that shares the object's repeat sector, Z rows = the visibility result of that object in ScanSectorList
//   (site = Renderer.cpp line of the return), F rows = frame-end state of the object (sector, repeat-sector lists that contain it, other lists, pickup slot, scan code).
static FILE* G19File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_GANG19", f, init); }
static int G19Slot() { static int s = -1; if (s < 0) { const char* e = std::getenv("NOTSA_BOOTLOG_GANG19_SLOT"); s = e ? std::atoi(e) : 21; } return s; }
static bool G19RecIn(bool tree) {
    static int lo[2] = { 860, 893 }, hi[2] = { 908, 908 }; static bool init = false;
    if (!init) { init = true; if (const char* e = std::getenv("NOTSA_BOOTLOG_GANG19_REC")) std::sscanf(e, "%d-%d", &lo[0], &hi[0]); if (const char* e = std::getenv("NOTSA_BOOTLOG_GANG19_TREE")) std::sscanf(e, "%d-%d", &lo[1], &hi[1]); }
    const int k = tree ? 1 : 0; const int r = LoadLogRecFrame(); return g_recording && r >= lo[k] && r <= hi[k];
}
static bool G19Win() { return G19File() && G19RecIn(false); }
static CPed* G19Ped() { auto* pp = GetPedPool(); const int s = G19Slot(); return pp && s >= 0 ? pp->GetAt(s) : nullptr; }
static const char* G19TaskName(int t) { static char ring[8][64]; static unsigned n = 0; char* b = ring[n++ & 7]; const auto nm = EnumToString((eTaskType)t); std::snprintf(b, 64, "%d(%s)", t, nm ? *nm : "?"); return b; }
static bool G19Owns(CPed* ped, const void* task) {
    if (!ped) return false;
    auto& tm = ped->GetTaskManager();
    for (auto* t : tm.m_aPrimaryTasks) for (int d = 0; t && d < 16; d++, t = t->GetSubTask()) if (t == task) return true;
    for (auto* t : tm.m_aSecondaryTasks) for (int d = 0; t && d < 16; d++, t = t->GetSubTask()) if (t == task) return true;
    return false;
}
static void G19Gang(std::string& s, const CTaskComplexGangFollower* g) {
    char b[700]; const auto F = [](float v) { return BootLog13F(v); };
    auto* pp = GetPedPool(); const int ls = g->m_Leader && pp ? (int)pp->GetIndex(g->m_Leader) : -1;
    std::snprintf(b, sizeof b, "{off=%s,%s,%s base=%s,%s,%s pedPosn=%s,%s,%s arg3C=%d f38=%s flag4=%d signal=%d useSeek=%d leaderIsPlayer=%d anims=%d leaderSlot=%d leaderMS=%d leaderPos=%s,%s,%s}",
        F(g->m_Offset.x), F(g->m_Offset.y), F(g->m_Offset.z), F(g->m_BaseOffset.x), F(g->m_BaseOffset.y), F(g->m_BaseOffset.z), F(g->m_PedPosn.x), F(g->m_PedPosn.y), F(g->m_PedPosn.z),
        (int)g->m_Arg3C, F(g->m_fArg38), (int)g->m_bFlag4, (int)g->m_bSignalAtLeader, (int)g->m_bUseSeekEntity, (int)g->m_bLeaderIsPlayer, (int)g->m_bAnimsReferenced, ls, g->m_Leader ? (int)g->m_Leader->m_nMoveState : -1,
        g->m_Leader ? F(g->m_Leader->GetPosition().x) : "-", g->m_Leader ? F(g->m_Leader->GetPosition().y) : "-", g->m_Leader ? F(g->m_Leader->GetPosition().z) : "-");
    s += b;
}
static void G19Tree(std::string& s, CPed* ped, bool detail) {
    auto& tm = ped->GetTaskManager(); char b[96];
    const auto chain = [&](const char* lbl, int i, CTask* t) {
        if (!t) return;
        std::snprintf(b, sizeof b, "%s%d:", lbl, i); s += b;
        for (int d = 0; t && d < 16; d++, t = t->GetSubTask()) {
            std::snprintf(b, sizeof b, "%s#%x", G19TaskName((int)t->GetTaskType()), (unsigned)NOTSA_PTR_ID32(t)); s += b;
            if (detail && t->GetTaskType() == TASK_COMPLEX_GANG_FOLLOWER) G19Gang(s, static_cast<const CTaskComplexGangFollower*>(t));
            s += " > ";
        }
        s += " ; ";
    };
    for (int i = 0; i < (int)tm.m_aPrimaryTasks.size(); i++) chain("P", i, tm.m_aPrimaryTasks[(size_t)i]);
    for (int i = 0; i < (int)tm.m_aSecondaryTasks.size(); i++) chain("S", i, tm.m_aSecondaryTasks[(size_t)i]);
}
static void G19Pre(FILE* h, const char* kind, const char* tag) {
    std::fprintf(h, "%s rec=%d fc=%u rand=%llu %s | ", kind, LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), tag);
}
void BootLog19Off(const void* task, const void* ped, const char* tag, float ox, float oy, float oz, float distSq) {
    if (!task || !G19Win()) return;
    const auto* g = static_cast<const CTaskComplexGangFollower*>(task); CPed* p21 = G19Ped();
    const bool ctor = !std::strncmp(tag, "ctor", 4);
    const bool owns = ped ? (p21 && ped == p21) : G19Owns(p21, task);
    if (!owns && !ctor) return;
    FILE* h = G19File(); char stk[500]; BootStack(stk, sizeof stk, 1);
    G19Pre(h, "W", tag);
    std::fprintf(h, "task=%x owner=%s old=%s,%s,%s ", (unsigned)NOTSA_PTR_ID32(task), ctor ? "?(ctor)" : "slot", BootLog13F(ox), BootLog13F(oy), BootLog13F(oz));
    std::fprintf(h, "new=%s,%s,%s changed=%d distSq=%.9g ", BootLog13F(g->m_Offset.x), BootLog13F(g->m_Offset.y), BootLog13F(g->m_Offset.z),
        (int)(std::bit_cast<uint32_t>(ox) != std::bit_cast<uint32_t>(g->m_Offset.x) || std::bit_cast<uint32_t>(oy) != std::bit_cast<uint32_t>(g->m_Offset.y) || std::bit_cast<uint32_t>(oz) != std::bit_cast<uint32_t>(g->m_Offset.z)), distSq);
    std::string s; G19Gang(s, g); std::fprintf(h, "%s chain=%s", s.c_str(), stk);
    if (!ctor && p21) { std::string t; G19Tree(t, p21, false); std::fprintf(h, " tree=%s", t.c_str()); }
    std::fputc('\n', h); std::fflush(h);
}
static const char* g_g19seekTag = "";
void BootLog19Seek(const char* tag, const void* ped, const void* task, const void* subTask, const void* entity, int seekInterval, int scanInterval, float maxD, float radius, float minD, float hDelta, int moveState, int flags, int scanOut, int seekOut) {
    if (!G19Win() || !ped || ped != G19Ped()) return;
    g_g19seekTag = tag; const auto* p = static_cast<const CPed*>(ped); FILE* h = G19File(); const auto F = [](float v) { return BootLog13F(v); };
    const auto* st = static_cast<const CTask*>(subTask); auto* pp = GetPedPool(); const CEntity* en = static_cast<const CEntity*>(entity);
    G19Pre(h, "E", tag);
    std::fprintf(h, "seek=%x sub=%s entity=%s%d seekInterval=%d scanInterval=%d maxEntityDist2D=%s sq=%s moveStateRadius=%s minEntityDist2D=%s hDelta=%s moveState=%d bits(tired,face,achieved,tracking)=%d%d%d%d scanOutOfTime=%d seekOutOfTime=%d ",
        (unsigned)NOTSA_PTR_ID32(task), st ? G19TaskName((int)st->GetTaskType()) : "none", en && en->GetIsTypePed() ? "ped" : "ent", en && en->GetIsTypePed() && pp ? (int)pp->GetIndex(const_cast<CPed*>(static_cast<const CPed*>(en))) : -1,
        seekInterval, scanInterval, F(maxD), F(maxD * maxD), F(radius), F(minD), F(hDelta), moveState, flags & 1, (flags >> 1) & 1, (flags >> 2) & 1, (flags >> 3) & 1, scanOut, seekOut);
    std::fprintf(h, "pedPos=%s,%s,%s pedMS=%d staticCounter=%d inVehicle=%d\n", F(p->GetPosition().x), F(p->GetPosition().y), F(p->GetPosition().z), (int)p->m_nMoveState, (int)const_cast<CPed*>(p)->GetIntelligence()->m_AnotherStaticCounter, (int)p->bInVehicle);
    std::fflush(h);
}
void BootLog19SeekPos(const void* ped, const void* task, float x, float y, float z) {
    if (!G19Win() || !ped || ped != G19Ped()) return;
    const auto* p = static_cast<const CPed*>(ped); FILE* h = G19File(); const auto F = [](float v) { return BootLog13F(v); };
    const float dx = p->GetPosition().x - x, dy = p->GetPosition().y - y; const CVector2D d2{ p->GetPosition().x - x, p->GetPosition().y - y };
    G19Pre(h, "P", g_g19seekTag);
    std::fprintf(h, "seek=%x seekPos=%s,%s,%s dist2DSq(xy)=%s dist2DSq(vec2)=%s\n", (unsigned)NOTSA_PTR_ID32(task), F(x), F(y), F(z), F(dy * dy + dx * dx), F(d2.SquaredMagnitude()));
    std::fflush(h);
}
void BootLog19SeekSub(const void* ped, const void* task, int type) {
    if (!G19Win() || !ped || ped != G19Ped()) return;
    FILE* h = G19File(); char stk[300]; BootStack(stk, sizeof stk, 1); G19Pre(h, "C", g_g19seekTag);
    std::fprintf(h, "seek=%x CreateSubTask(%s) chain=%s\n", (unsigned)NOTSA_PTR_ID32(task), G19TaskName(type), stk); std::fflush(h);
}
// item 2
static FILE* O19File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_OBJ19", f, init); }
static int O19Slot() { static int s = -1; if (s < 0) { const char* e = std::getenv("NOTSA_BOOTLOG_OBJ19_SLOT"); s = e ? std::atoi(e) : 102; } return s; }
static bool O19Win() {
    static int lo = 908, hi = 911; static bool init = false;
    if (!init) { init = true; if (const char* e = std::getenv("NOTSA_BOOTLOG_OBJ19_REC")) std::sscanf(e, "%d-%d", &lo, &hi); }
    if (!O19File() || !g_recording) return false; const int r = LoadLogRecFrame(); return r >= lo && r <= hi;
}
static CObject* O19Obj() { auto* op = GetObjectPool(); const int s = O19Slot(); return op && s >= 0 ? op->GetAt(s) : nullptr; }
static bool g_o19hit = false; static int g_o19sx = 0, g_o19sy = 0;
static int O19Rep(int c) { return (int)((unsigned)c & 15u); }
void BootLog19Sector(int sx, int sy) {
    if (!O19Win()) return; CObject* o = O19Obj(); if (!o) return;
    g_o19sx = sx; g_o19sy = sy;
    const auto p = o->GetPosition(); const int ox = CWorld::GetSectorX(p.x), oy = CWorld::GetSectorY(p.y);
    if (O19Rep(sx) != O19Rep(ox) || O19Rep(sy) != O19Rep(oy)) return;
    FILE* h = O19File(); G19Pre(h, "K", "ScanSectorList:entry");
    std::fprintf(h, "scanSector=%d,%d repeat=%d,%d objectSector=%d,%d objectPos=%s,%s,%s sameSector=%d\n", sx, sy, O19Rep(sx), O19Rep(sy), ox, oy, BootLog13F(p.x), BootLog13F(p.y), BootLog13F(p.z), (int)(sx == ox && sy == oy)); std::fflush(h);
}
// BOOTLOG20 (log only, off by default). NOTSA_BOOTLOG_AUD20=<file>, NOTSA_BOOTLOG_AUD20_REC=lo-hi (default 966-970). See statehash.h.
static FILE* A20File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_AUD20", f, init); }
static bool A20Win() {
    static int lo = 966, hi = 970; static bool init = false;
    if (!init) { init = true; if (const char* e = std::getenv("NOTSA_BOOTLOG_AUD20_REC")) std::sscanf(e, "%d-%d", &lo, &hi); }
    const int r = LoadLogRecFrame(); return A20File() && g_recording && r >= lo && r <= hi;
}
static void A20Ent(char* b, size_t n, const void* entity) {
    if (!entity) { std::snprintf(b, n, "-:-:-"); return; }
    const auto id = StableId(entity);
    const char k = (id >> 24) == 1 ? 'p' : (id >> 24) == 2 ? 'v' : (id >> 24) == 3 ? 'o' : '?';
    std::snprintf(b, n, "%c:%u:%d", k, id & 0xFFFFFFu, (int)static_cast<const CEntity*>(entity)->m_nModelIndex);
}
BootLog20Scope::BootLog20Scope(const char* tag, const void* entity, int type) {
    if (!A20Win()) return;
    m_on = true; m_tag = tag; m_rc0 = RandCount(); char ent[48]; A20Ent(ent, sizeof ent, entity); char stk[400]; BootStack(stk, sizeof stk, 1);
    std::fprintf(A20File(), "B rec=%d fc=%u rand=%llu %s entity=%s type=%d chain=%s\n", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)m_rc0, tag, ent, type, stk); std::fflush(A20File());
}
BootLog20Scope::~BootLog20Scope() {
    if (!m_on) return;
    const uint64_t rc1 = RandCount();
    std::fprintf(A20File(), "E rec=%d fc=%u rand=%llu %s draws=%llu\n", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)rc1, m_tag, (unsigned long long)(rc1 - m_rc0)); std::fflush(A20File());
}
void BootLog20Pt(const char* tag, int line, const void* entity, int a, int b) {
    if (!A20Win()) return;
    char ent[48]; A20Ent(ent, sizeof ent, entity);
    std::fprintf(A20File(), "P rec=%d fc=%u rand=%llu %s line=%d entity=%s a=%d b=%d\n", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), tag, line, ent, a, b); std::fflush(A20File());
}
void BootLog20Audio(const char* tag, int line, int weaponType, int bank, int slot) {
    if (!A20Win()) return;
    auto* ldr = AEAudioHardware.m_pMP3BankLoader; uint32 len = 0;
    const bool haveLoader = ldr != nullptr;
    const bool inited = haveLoader && ldr->GetBankSlotBuffer((eSoundBankSlot)0, len) != nullptr; // null only when the loader is not initialised (or slot 0 is out of range)
    int slotBank = -999, nSlots = -1; bool loaded = false;
    if (inited) { nSlots = (int)ldr->GetBankSlots().size(); if (slot >= 0 && slot < nSlots) { slotBank = (int)ldr->GetBankSlot((eSoundBankSlot)slot).Bank; loaded = ldr->IsSoundBankLoaded((eSoundBank)bank, (eSoundBankSlot)slot); } }
    const bool tune = AudioEngine.IsLoadingTuneActive(); // reads the sound list only
    std::fprintf(A20File(), "A rec=%d fc=%u rand=%llu %s line=%d weaponType=%d bank=%d slot=%d loaderPresent=%d loaderInitialised=%d isSoundBankLoaded=%d slotHoldsBank=%d numSlots=%d disableEffectsLoading=%d loadingTuneActive=%d noAudio=%d\n",
        LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), tag, line, weaponType, bank, slot, (int)haveLoader, (int)inited, (int)loaded, slotBank, nSlots, (int)AEAudioHardware.m_bDisableEffectsLoading, (int)tune, (int)NoAudio()); std::fflush(A20File());
}
void BootLog20Load(char kind, int bank, int slot, int sound) {
    static FILE* f = nullptr; static bool init = false; FILE* h = Boot8File("NOTSA_BOOTLOG_AUD20_LOAD", f, init);
    if (!h) return;
    char stk[500]; BootStack(stk, sizeof stk, 1);
    std::fprintf(h, "%c rec=%d fc=%u rand=%llu ms=%u bank=%d slot=%d sound=%d chain=%s\n", kind, LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), (unsigned)CTimer::GetTimeInMS(), bank, slot, sound, stk); std::fflush(h);
}
void BootLog19Frame() {
    if (FILE* h = G19File(); h && G19RecIn(true)) {
        CPed* p = G19Ped(); auto* pp = GetPedPool();
        G19Pre(h, "T", "frame_end");
        if (!p) { std::fprintf(h, "slot=%d no ped\n", G19Slot()); } else {
            std::string t; G19Tree(t, p, true);
            std::fprintf(h, "slot=%d model=%d pos=%s,%s,%s moveState=%d staticCounter=%d inVehicle=%d tree=%s\n", (int)pp->GetIndex(p), (int)p->m_nModelIndex, BootLog13F(p->GetPosition().x), BootLog13F(p->GetPosition().y), BootLog13F(p->GetPosition().z), (int)p->m_nMoveState,
                (int)p->GetIntelligence()->m_AnotherStaticCounter, (int)p->bInVehicle, t.c_str());
        }
        std::fflush(h);
    }
    if (FILE* h = O19File(); h && O19Win()) {
        CObject* o = O19Obj(); G19Pre(h, "F", "frame_end");
        if (!o) { std::fprintf(h, "slot=%d no object\n", O19Slot()); std::fflush(h); return; }
        const auto p = o->GetPosition(); const int sx = CWorld::GetSectorX(p.x), sy = CWorld::GetSectorY(p.y);
        std::string rl; int nrl = 0;
        for (int y = 0; y < (int)MAX_REPEAT_SECTORS_Y; y++) for (int x = 0; x < (int)MAX_REPEAT_SECTORS_X; x++) { for (auto* q : CWorld::GetRepeatSector(x, y).Objects) { if (q == o) { char b[32]; std::snprintf(b, sizeof b, "(%d,%d)", x, y); rl += b; nrl++; } } }
        bool inMoving = false, inCtl = false, inVis = false;
        for (auto* q : CWorld::ms_listMovingEntityPtrs) { if (q == o) inMoving = true; }
        for (auto* q : CWorld::ms_listObjectsWithControlCode) { if (q == o) inCtl = true; }
        for (auto* q : CRenderer::GetVisibleEntityPtrs()) { if (q == o) inVis = true; }
        int pk = -1; for (int i = 0; i < (int)CPickups::aPickUps.size(); i++) if (CPickups::aPickUps[(size_t)i].m_pObject == o) { pk = i; break; }
        char pks[260] = "pickupSlot=-1";
        if (pk >= 0) { const auto& pu = CPickups::aPickUps[(size_t)pk]; const CVector pp = pu.GetPosn(); std::snprintf(pks, sizeof pks, "pickupSlot=%d pickupType=%d pickupModel=%d pickupAmmo=%u pickupPos=%s,%s,%s", pk, (int)pu.m_nPickupType, (int)pu.m_nModelIndex, (unsigned)pu.m_nAmmo, BootLog13F(pp.x), BootLog13F(pp.y), BootLog13F(pp.z)); }
        std::fprintf(h, "slot=%d model=%d pos=%s,%s,%s sector=%d,%d expectedRepeat=%d,%d inRepeatObjectLists=%d%s area=%d currArea=%d scanCodeCurrent=%d inMovingList=%d inObjectsWithControlCode=%d inVisibleEntityList=%d (nVisible=%d) isVisible=%d usesCol=%d static=%d offscreen=%d doNotRender=%d isPickup=%d hasPreRenderFx=%d %s\n",
            O19Slot(), (int)o->m_nModelIndex, BootLog13F(p.x), BootLog13F(p.y), BootLog13F(p.z), sx, sy, O19Rep(sx), O19Rep(sy), nrl, rl.c_str(), (int)(uint8)o->GetAreaCode(), (int)CGame::currArea, (int)o->IsScanCodeCurrent(), (int)inMoving, (int)inCtl, (int)inVis,
            (int)CRenderer::ms_nNoOfVisibleEntities, (int)o->GetIsVisible(), (int)o->GetUsesCollision(), (int)o->m_bIsStatic, (int)o->m_bOffscreen, (int)o->objectFlags.bDoNotRender, (int)o->objectFlags.bIsPickup, (int)o->m_bHasPreRenderEffects, pks);
        std::fflush(h);
    }
}
// BOOTLOG21 (log only, off by default). See statehash.h.
static FILE* B21File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_B21", f, init); }
static bool B21Win() {
    static int lo = 1034, hi = 1038; static bool init = false;
    if (!init) { init = true; if (const char* e = std::getenv("NOTSA_BOOTLOG_B21_REC")) std::sscanf(e, "%d-%d", &lo, &hi); }
    if (!B21File() || !g_recording) return false; const int r = LoadLogRecFrame(); return r >= lo && r <= hi;
}
static std::vector<std::pair<int, int>> g_b21sec; static bool g_b21scan = false;
static std::vector<std::pair<int, int>> g_b21lod; static bool g_b21lodOn = false;
static void B21Far(const void* cam, float farClip) { // C row: RwCameraSetFarClipPlane
    if (!B21Win()) return; FILE* h = B21File();
    char st[200]; Sh12Stack(st, sizeof st, 1);
    std::fprintf(h, "C rec=%d fc=%u sceneCam=%d far=%s timecycleFar=%s callers=%s\n", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), cam == (const void*)Scene.m_pRwCamera ? 1 : 0,
        BootLog13F(farClip), BootLog13F(CTimeCycle::GetFarClip()), st);
    std::fflush(h);
}
void BootLog21Lod(const void* pts, const void* frustum) { // L row before ScanWorld(ScanBigBuildingList)
    g_b21lodOn = false; if (!B21Win()) return;
    const auto* p = static_cast<const CVector2D*>(pts); const auto* f = static_cast<const CVector*>(frustum); FILE* h = B21File();
    std::fprintf(h, "L rec=%d fc=%u msFarClipPlane=%s camFarPlane=%s timecycleFar=%s lowLodDistScale=%s", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), BootLog13F(CRenderer::ms_fFarClipPlane),
        BootLog13F(TheCamera.m_pRwCamera->farPlane), BootLog13F(CTimeCycle::GetFarClip()), BootLog13F(CRenderer::ms_lowLodDistScale));
    for (int i = 0; i < 5; i++) std::fprintf(h, " world(frustum[%d])=%s,%s,%s", i, BootLog13F(f[i].x), BootLog13F(f[i].y), BootLog13F(f[i].z));
    for (int i = 0; i < 5; i++) std::fprintf(h, " lodPt%d=%s,%s", i, BootLog13F(p[i].x), BootLog13F(p[i].y));
    std::fprintf(h, "\n"); std::fflush(h); g_b21lod.clear(); g_b21lodOn = true;
}
void BootLog21LodSector(int sx, int sy) { if (g_b21lodOn) g_b21lod.emplace_back(sx, sy); }
void BootLog21LodEnd() { // W row: lod sectors ScanBigBuildingList was called with (raw, before its range check), visit order
    if (!g_b21lodOn) return; g_b21lodOn = false; FILE* h = B21File(); if (!h) return;
    std::fprintf(h, "W rec=%d fc=%u lodSectors=%d list:", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (int)g_b21lod.size());
    for (const auto& s : g_b21lod) std::fprintf(h, " %d,%d", s.first, s.second);
    std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog21Scan(const void* pts, const void* frustum) {
    if (!g_fc21Hook && B21File()) g_fc21Hook = &B21Far; // install the RwCameraSetFarClipPlane hook once the log is on
    g_b21scan = false; if (!B21Win()) return;
    const auto* p = static_cast<const CVector2D*>(pts); const auto* f = static_cast<const CVector*>(frustum); FILE* h = B21File();
    const auto cp = TheCamera.GetPosition(); const auto fw = TheCamera.m_mCameraMatrix.GetForward(); const auto* cam = TheCamera.m_pRwCamera;
    std::fprintf(h, "S rec=%d fc=%u rand=%llu camPos=%s,%s,%s camFwd=%s,%s,%s heading=%s rendererCamPos=%s,%s,%s farPlane=%s viewWindow=%s,%s currArea=%d inTheSky=%d\n", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(),
        BootLog13F(cp.x), BootLog13F(cp.y), BootLog13F(cp.z), BootLog13F(fw.x), BootLog13F(fw.y), BootLog13F(fw.z), BootLog13F(CRenderer::ms_fCameraHeading),
        BootLog13F(CRenderer::ms_vecCameraPosition.x), BootLog13F(CRenderer::ms_vecCameraPosition.y), BootLog13F(CRenderer::ms_vecCameraPosition.z), BootLog13F(cam->farPlane), BootLog13F(cam->viewWindow.x), BootLog13F(cam->viewWindow.y), (int)CGame::currArea, (int)CRenderer::ms_bInTheSky);
    static const int idx[5] = { 0, 5, 6, 9, 10 };
    for (int i = 0; i < 5; i++) std::fprintf(h, "P i=%d world(frustum[%d])=%s,%s,%s sector=%s,%s\n", i, idx[i], BootLog13F(f[idx[i]].x), BootLog13F(f[idx[i]].y), BootLog13F(f[idx[i]].z), BootLog13F(p[i].x), BootLog13F(p[i].y));
    std::fflush(h); g_b21sec.clear(); g_b21scan = true;
}
void BootLog21Sector(int sx, int sy) { if (g_b21scan) g_b21sec.emplace_back(sx, sy); }
// BOOTLOG22 (log only, off by default). See statehash.h.
static uint32_t Fx22Key() { // 0 = every system (_NAME=*)
    const char* nm = std::getenv("NOTSA_BOOTLOG_FX22_NAME");
    if (nm && nm[0] == '*' && !nm[1]) return 0;
    return CKeyGen::GetUppercaseKey(nm && *nm ? nm : "cigarette_smoke");
}
static const char* Fx22Name(uint32_t key) { const auto& m = FxNameMap(); const auto it = m.find(key); return it != m.end() ? it->second.c_str() : "?"; }
static FILE* Fx22File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_FX22", f, init); }
void BootLog22Fx(const void* emitter, const void* system, uint32_t nameKey, float curTime, float dt, float count, double visibility, double rateMult, float intensity, float camDist, float minWind, float maxWind, float minRain, float maxRain) {
    static int lo = 2, hi = 27; static uint32_t key = 0; static bool init = false;
    if (!init) {
        init = true;
        if (const char* e = std::getenv("NOTSA_BOOTLOG_FX22_REC")) std::sscanf(e, "%d-%d", &lo, &hi);
        key = Fx22Key();
    }
    FILE* h = Fx22File();
    if (!h || !g_recording || (key && nameKey != key)) return;
    const int r = LoadLogRecFrame();
    if (r < lo || r > hi) return;
    const bool gates = !(CWeather::Wind < minWind) && !(CWeather::Wind > maxWind) && !(CWeather::Rain < minRain) && !(CWeather::Rain > maxRain);
    const int n = (gates && !(intensity < 1.0f)) ? (int)intensity : 0;
    std::fprintf(h, "F rec=%d fc=%u rand=%llu emitter=%p system=%p key=%08x name=%s curTime=%s dt=%s count=%s visibility=%.17g rateMult=%.17g camDist=%s intensityAfter=%s wind=%s rain=%s gates=%d created=%d\n",
        r, (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), emitter, system, (unsigned)nameKey, Fx22Name(nameKey), BootLog13F(curTime), BootLog13F(dt), BootLog13F(count), visibility, rateMult,
        BootLog13F(camDist), BootLog13F(intensity), BootLog13F(CWeather::Wind), BootLog13F(CWeather::Rain), (int)gates, n);
    std::fflush(h);
}
void BootLog22Create(const void* system, uint32_t nameKey, const void* objectMatrix, float x, float y, float z) {
    static uint32_t key = 0; static bool init = false;
    if (!init) { init = true; key = Fx22Key(); }
    FILE* h = Fx22File();
    if (!h || (key && nameKey != key)) return;
    char st[400]; Sh12Stack(st, sizeof st, 1);
    std::fprintf(h, "C rec=%d fc=%u rand=%llu system=%p key=%08x name=%s pos=%s,%s,%s objectMatrix=%p callers=%s\n", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), system, (unsigned)nameKey,
        Fx22Name(nameKey), BootLog13F(x), BootLog13F(y), BootLog13F(z), objectMatrix, st);
    std::fflush(h);
}
// BOOTLOG32 (log only, off by default). See statehash.h.
static FILE* Prt32File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_PRT32", f, init); }
static bool s_prt32Pre = false;
void BootLog32Pre(bool on) { s_prt32Pre = on; }
void BootLog32Prt(const char* tag, const void* prt, const void* system, uint32_t nameKey, const char* names, std::initializer_list<float> v) {
    static int lo = 9600, hi = 9650; static uint32_t key = 0; static bool init = false;
    if (!init) {
        init = true;
        if (const char* e = std::getenv("NOTSA_BOOTLOG_PRT32_REC")) std::sscanf(e, "%d-%d", &lo, &hi);
        const char* nm = std::getenv("NOTSA_BOOTLOG_PRT32_NAME");
        key = (nm && nm[0] == '*' && !nm[1]) ? 0 : CKeyGen::GetUppercaseKey(nm && *nm ? nm : "cigarette_smoke");
    }
    FILE* h = Prt32File();
    if (!h || !g_recording || (key && nameKey != key)) return;
    const int r = LoadLogRecFrame();
    if (r < lo || r > hi) return;
    std::fprintf(h, "Q rec=%d fc=%u rand=%llu %s%s prt=%p system=%p name=%s", r, (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), tag,
        (s_prt32Pre && std::strcmp(tag, "upd") == 0) ? ".pre" : "", prt, system, Fx22Name(nameKey));
    const char* n = names;
    for (float f : v) {
        const char* c = n ? std::strchr(n, ',') : nullptr;
        const int len = n ? (c ? (int)(c - n) : (int)std::strlen(n)) : 0;
        std::fprintf(h, " %.*s=%08x/%.9g", len, n ? n : "", std::bit_cast<uint32_t>(f), (double)f);
        n = c ? c + 1 : nullptr;
    }
    std::fprintf(h, "\n"); std::fflush(h);
}
// BOOTLOG33 (log only, off by default). See statehash.h.
static FILE* Hud33File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_HUD33", f, init); }
static void Hud33Str(char* d, size_t n, const GxtChar* s) {
    size_t i = 0;
    if (s) for (; i + 1 < n && s[i]; i++) { const unsigned char c = (unsigned char)s[i]; d[i] = (c >= 32 && c < 127 && c != '"') ? (char)c : '.'; }
    d[i] = 0;
}
static void Hud33Row(const char* tag, const char* sfx, int v, const char* script) {
    static std::vector<std::pair<int, int>> ranges; static bool init = false; static uint32_t seq = 0;
    if (!init) {
        init = true;
        const char* e = std::getenv("NOTSA_BOOTLOG_HUD33_REC");
        const char* d = e && *e ? e : "4185-4210,4415-4426";
        for (const char* p = d; *p;) { int lo = 0, hi = 0; if (std::sscanf(p, "%d-%d", &lo, &hi) == 2) ranges.emplace_back(lo, hi); while (*p && *p != ',') p++; if (*p) p++; }
    }
    FILE* h = Hud33File();
    if (!h || !g_recording) return;
    const int r = LoadLogRecFrame();
    bool in = false; for (const auto& g : ranges) if (r >= g.first && r <= g.second) in = true;
    if (!in) return;
    char help[25], last[25], bm[25];
    Hud33Str(help, sizeof help, CHud::m_pHelpMessage); Hud33Str(last, sizeof last, CHud::m_pLastHelpMessage);
    const tMessage& m = CMessages::BriefMessages[0];
    Hud33Str(bm, sizeof bm, m.IsValid() ? m.Text : nullptr);
    std::fprintf(h, "H rec=%d fc=%u seq=%u t=%u %s%s v=%d script=%.8s st=%d timer=%d fade=%d perm=%d quick=%d helpTime=%.9g ws=%d help=\"%s\" last=\"%s\" bm0=%d bm0.vis=%u bm0.at=%u bm0.text=\"%s\"\n",
        r, (unsigned)CTimer::GetFrameCounter(), seq++, (unsigned)CTimer::GetTimeInMS(), tag, sfx, v, script ? script : "-", (int)CHud::m_nHelpMessageState, (int)CHud::m_nHelpMessageTimer,
        (int)CHud::m_nHelpMessageFadeTimer, (int)CHud::m_bHelpMessagePermanent, (int)CHud::m_bHelpMessageQuick, (double)CHud::m_fHelpMessageTime, (int)TheCamera.m_bWideScreenOn, help, last,
        (int)m.IsValid(), (unsigned)m.VisibleTime, (unsigned)m.CreatedAtMS, bm);
    std::fflush(h);
}
void BootLog33Hud(const char* tag, int v, const char* script) { Hud33Row(tag, "", v, script); }
Hud33Scope::Hud33Scope(const char* t) : tag(t) { Hud33Row(tag, ".in", -1, nullptr); }
Hud33Scope::~Hud33Scope() { Hud33Row(tag, ".out", -1, nullptr); }
// BOOTLOG23 (log only, off by default). See statehash.h.
static FILE* Ifp23File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_IFP23", f, init); }
static int g_ifp23Lo = RESOURCE_ID_IFP, g_ifp23Hi = RESOURCE_ID_RRR - 1, g_ifp23Rec = 2;
static FILE* Ifp23Row(int id) {
    static bool init = false;
    if (!init) {
        init = true;
        if (const char* e = std::getenv("NOTSA_BOOTLOG_IFP23_IDS")) std::sscanf(e, "%d-%d", &g_ifp23Lo, &g_ifp23Hi);
        if (const char* e = std::getenv("NOTSA_BOOTLOG_IFP23_REC")) std::sscanf(e, "%d", &g_ifp23Rec);
    }
    FILE* h = Ifp23File();
    if (!h || LoadLogRecFrame() > g_ifp23Rec) return nullptr;
    return (id < 0 || (id >= g_ifp23Lo && id <= g_ifp23Hi)) ? h : nullptr;
}
static void Ifp23Block(char* b, size_t n, int id) {
    const int idx = id - RESOURCE_ID_IFP;
    if (idx < 0 || idx >= (int)CAnimManager::GetAnimBlocks().size()) { std::snprintf(b, n, "block=-"); return; }
    const auto& ab = CAnimManager::GetAnimBlocks()[(size_t)idx];
    std::snprintf(b, n, "block=%d name=%.16s isLoaded=%d refCnt=%d numAnims=%d", idx, ab.Name, (int)ab.IsLoaded, (int)ab.RefCnt, (int)ab.NumAnims);
}
static void Ifp23(char kind, int id, const char* extra) {
    FILE* h = Ifp23Row(id); if (!h) return;
    char bk[160]; Ifp23Block(bk, sizeof bk, id); char sc[160]; Sq11Script(sc, sizeof sc); char stk[600]; Sq11Stack(stk, sizeof stk, 2);
    const auto& si = CStreaming::GetInfo(id);
    std::fprintf(h, "%c fc=%u rec=%d rand=%llu id=%d %s state=%d flags=0x%x numModelsRequested=%d %s script[%s] chain=%s\n", kind, (unsigned)CTimer::GetFrameCounter(), LoadLogRecFrame(), (unsigned long long)RandCount(), id,
        extra ? extra : "-", (int)si.m_LoadState, (unsigned)si.m_Flags, (int)CStreaming::ms_numModelsRequested, bk, sc, stk);
    std::fflush(h);
}
static void Ifp23Snap() {
    static int last = -2; static bool boot = false;
    const int r = LoadLogRecFrame();
    if (r < 0 ? boot : r == last) return;
    FILE* h = Ifp23Row(-1); if (!h) return;
    if (r < 0) boot = true; else last = r;
    int n = 0;
    for (int id = g_ifp23Lo; id <= g_ifp23Hi; id++) {
        const auto& si = CStreaming::GetInfo(id);
        if (si.m_LoadState == LOADSTATE_NOT_LOADED) continue;
        char bk[160]; Ifp23Block(bk, sizeof bk, id);
        std::fprintf(h, "S fc=%u rec=%d id=%d state=%d flags=0x%x %s\n", (unsigned)CTimer::GetFrameCounter(), r, id, (int)si.m_LoadState, (unsigned)si.m_Flags, bk); n++;
    }
    std::fprintf(h, "S fc=%u rec=%d count=%d (ids %d-%d not NOT_LOADED)\n", (unsigned)CTimer::GetFrameCounter(), r, n, g_ifp23Lo, g_ifp23Hi);
    std::fflush(h);
}
void BootLog23Block(const char* what, int idx, const char* name) {
    char e[96]; std::snprintf(e, sizeof e, "%s blockName=%.24s", what, name ? name : "-");
    Ifp23('B', IFPToModelId(idx), e);
}
// BOOTLOG24 (log only, off by default). See statehash.h.
static FILE* Snd24File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_SND24", f, init); }
static int g_snd24Lo = 2340, g_snd24Hi = 2349; static std::set<int> g_snd24List;
static bool Snd24Init() {
    static bool init = false;
    if (!init) {
        init = true;
        if (const char* e = std::getenv("NOTSA_BOOTLOG_SND24_REC")) std::sscanf(e, "%d-%d", &g_snd24Lo, &g_snd24Hi);
        const char* l = std::getenv("NOTSA_BOOTLOG_SND24_LIST"); if (!l || !*l) l = "0,2348";
        for (const char* p = l; *p;) { g_snd24List.insert(std::atoi(p)); while (*p && *p != ',') p++; if (*p) p++; }
    }
    return true;
}
static void Snd24Owner(char* b, size_t n, const CAEAudioEntity* ae) {
    if (!ae) { std::snprintf(b, n, "ae=- owner=-"); return; }
    const char* cls = typeid(*ae).name(); if (std::strncmp(cls, "class ", 6) == 0) cls += 6;
    char ow[48] = "-";
    if (const CEntity* e = ae->m_Entity) { const uint32_t id = StableId(e); std::snprintf(ow, sizeof ow, "%c:%u:%d", (id >> 24) == 1 ? 'p' : (id >> 24) == 2 ? 'v' : (id >> 24) == 3 ? 'o' : '?', id & 0xFFFFFFu, (int)e->m_nModelIndex); }
    std::snprintf(b, n, "ae=%s owner=%s", cls, ow);
}
static void Snd24Count(const CAESound* s, int n, int& used, int& phys) { used = phys = 0; for (int i = 0; i < n; i++) if (s[i].m_IsInUse) { used++; if (s[i].m_IsPhysicallyPlaying) phys++; } }
void BootLog24Snap(const void* sounds, int n) {
    FILE* h = Snd24File(); if (!h || !g_recording || !Snd24Init()) return;
    const int r = LoadLogRecFrame();
    const bool list = g_snd24List.count(r) != 0;
    const auto* s = static_cast<const CAESound*>(sounds); int used, phys; Snd24Count(s, n, used, phys);
    static int lastUsed = -1, lastRec = -9;
    if (r == lastRec) return; // once per recorded frame (Service or the streaming frame hook, whichever comes first)
    if (!(r == 0 || (r >= g_snd24Lo && r <= g_snd24Hi) || list || used != lastUsed)) return;
    lastUsed = used; lastRec = r;
    std::fprintf(h, "N rec=%d fc=%u rand=%llu inUse=%d physical=%d slots=%d\n", r, (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), used, phys, n);
    if (list) for (int i = 0; i < n; i++) {
        if (!s[i].m_IsInUse) continue;
        char ow[200]; Snd24Owner(ow, sizeof ow, s[i].m_AudioEntity);
        std::fprintf(h, "L rec=%d slot=%d bank=%d sound=%d event=%d physical=%d %s\n", r, i, (int)s[i].m_BankSlot, (int)s[i].m_SoundID, (int)s[i].m_Event, (int)s[i].m_IsPhysicallyPlaying, ow);
    }
    std::fflush(h);
}
static void Snd24Frame() { BootLog24Snap(AESoundManager.m_VirtuallyPlayingSoundList, (int)MAX_NUM_SOUNDS); }
void BootLog24Req(const void* sound, int slot, const void* sounds, int n) {
    FILE* h = Snd24File(); if (!h || !g_recording || !Snd24Init()) return;
    const int r = LoadLogRecFrame(); if (r < g_snd24Lo || r > g_snd24Hi) return;
    const auto* q = static_cast<const CAESound*>(sound); int used, phys; Snd24Count(static_cast<const CAESound*>(sounds), n, used, phys);
    char ow[200]; Snd24Owner(ow, sizeof ow, q->m_AudioEntity); char stk[600]; Sq11Stack(stk, sizeof stk, 1);
    std::fprintf(h, "R rec=%d fc=%u rand=%llu bank=%d sound=%d event=%d slot=%d %s inUseBefore=%d %s chain=%s\n", r, (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), (int)q->m_BankSlot, (int)q->m_SoundID, (int)q->m_Event,
        slot, slot < 0 ? "REFUSED(table full)" : "granted", used, ow, stk);
    std::fflush(h);
}
// BOOTLOG25 (log only, off by default). See statehash.h.
static FILE* Occl25File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_OCCL", f, init); }
static int g_occl25Lo = 3140, g_occl25Hi = 3180;
static struct { bool on = false, outside = false; int call = 0, rec = -1, walk0 = -1, prev0 = -1, far0 = -1, near0 = -1, walk1 = -1, steps = 0, toNear = 0, toFar = 0, active0 = 0; std::string ev; } g_occl25;
void BootLog25Begin(bool outside, int walk, int prevWalk, int farList, int nearList) {
    static bool init = false;
    if (!init) { init = true; if (const char* e = std::getenv("NOTSA_BOOTLOG_OCCL_REC")) std::sscanf(e, "%d-%d", &g_occl25Lo, &g_occl25Hi); }
    auto& o = g_occl25; o.call++; o.on = false;
    FILE* h = Occl25File(); if (!h) return;
    o.rec = LoadLogRecFrame(); if (o.rec > g_occl25Hi) return;
    o.on = true; o.outside = outside; o.walk0 = walk; o.prev0 = prevWalk; o.far0 = farList; o.near0 = nearList; o.walk1 = walk; o.steps = o.toNear = o.toFar = o.active0 = 0; o.ev.clear();
}
void BootLog25Ev(char kind, int id) {
    auto& o = g_occl25; if (!o.on) return;
    if (kind == 'f' || kind == 'm') o.steps++;
    if (kind == 'm') o.toNear++;
    if (kind == 'x') o.toFar++;
    if (o.rec < g_occl25Lo) return;
    char b[24];
    if (kind == 'p') std::snprintf(b, sizeof b, "+p"); else std::snprintf(b, sizeof b, " %d%c", id, kind);
    o.ev += b;
}
void BootLog25Mid(int walk, int numActive) { auto& o = g_occl25; if (!o.on) return; o.walk1 = walk; o.active0 = numActive; }
void BootLog25End(int numActive) {
    auto& o = g_occl25; if (!o.on) return; o.on = false;
    FILE* h = Occl25File(); if (!h) return;
    std::fprintf(h, "W rec=%d fc=%u call=%d %s walk=%d->%d steps=%d toNear=%d toFar=%d active=%d->%d\n", o.rec, (unsigned)CTimer::GetFrameCounter(), o.call, o.outside ? "out" : "int", o.walk0, o.walk1, o.steps, o.toNear, o.toFar, o.active0, numActive);
    if (o.rec >= g_occl25Lo) {
        const auto cp = TheCamera.GetPosition();
        std::fprintf(h, "P rec=%d fc=%u call=%d rand=%llu far=%d near=%d walk=%d prev=%d cam=%.9g,%.9g,%.9g events:%s | active=%d->%d\n", o.rec, (unsigned)CTimer::GetFrameCounter(), o.call, (unsigned long long)RandCount(), o.far0, o.near0, o.walk0, o.prev0,
            (double)cp.x, (double)cp.y, (double)cp.z, o.ev.c_str(), o.active0, numActive);
    }
    std::fflush(h);
}
// BOOTLOG26 (log only, off by default). See statehash.h.
// BOOTLOG159 CAMSTR (log only, off by default): NOTSA_BOOTLOG_CAMSTR=<file>, NOTSA_BOOTLOG_CAMSTR_REC (default 9499-9506). One shared file for the CAM26 `C` rows and the CT86 rows (both fall back to it when their own env is unset)
static FILE* CamStrFile() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_CAMSTR", f, init); }
static const char* CamStrRecDefault(const char* own) { const char* e = std::getenv("NOTSA_BOOTLOG_CAMSTR_REC"); return e && *e ? e : own; }
static FILE* Cam26File() { static FILE* f = nullptr; static bool init = false; const char* c = std::getenv("NOTSA_BOOTLOG_CAM26"); if (!(c && *c)) return CamStrFile(); return Boot8File("NOTSA_BOOTLOG_CAM26", f, init); }
static bool Cam26In(int& r) {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    if (!init) {
        init = true; const char* e = std::getenv("NOTSA_BOOTLOG_CAM26_REC"); if (!e || !*e) e = CamStrRecDefault(std::getenv("NOTSA_BOOTLOG_CAMSTR") ? "9499-9506" : "3224-3227,3357-3362");
        for (const char* p = e; *p;) { int lo = 0, hi = 0; if (std::sscanf(p, "%d-%d", &lo, &hi) == 2) ranges.emplace_back(lo, hi); while (*p && *p != ',') p++; if (*p) p++; }
    }
    r = LoadLogRecFrame(); bool in = false; for (const auto& g : ranges) in = in || (r >= g.first && r <= g.second); return in;
}
// BOOTLOG28 (log only, off by default). See statehash.h.
static FILE* Buoy28File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_BUOY28", f, init); }
void BootLog28Buoy(const char* tag, const char* names, std::initializer_list<float> v) {
    FILE* h = Buoy28File(); if (!h || !g_recording) return;
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    if (!init) {
        init = true; const char* e = std::getenv("NOTSA_BOOTLOG_BUOY28_REC"); if (!e || !*e) e = "4880-4887";
        for (const char* p = e; *p;) { int lo = 0, hi = 0; if (std::sscanf(p, "%d-%d", &lo, &hi) == 2) ranges.emplace_back(lo, hi); while (*p && *p != ',') p++; if (*p) p++; }
    }
    const int r = LoadLogRecFrame(); bool in = false; for (const auto& g : ranges) in = in || (r >= g.first && r <= g.second); if (!in) return;
    static unsigned lastFc = ~0u; static int seq = 0; const unsigned fc = (unsigned)CTimer::GetFrameCounter(); if (fc != lastFc) { lastFc = fc; seq = 0; }
    std::fprintf(h, "B rec=%d fc=%u seq=%d rand=%llu %s", r, fc, seq++, (unsigned long long)RandCount(), tag);
    const char* n = names;
    for (const float f : v) {
        const char* e = n; while (*e && *e != ',') e++;
        std::fprintf(h, " %.*s=%08x/%.9g", (int)(e - n), n, std::bit_cast<uint32_t>(f), (double)f);
        n = *e ? e + 1 : e;
    }
    std::fprintf(h, "\n"); std::fflush(h);
}
// BOOTLOG30 / BOOTLOG31 (log only, off by default). See statehash.h.
static std::vector<std::pair<int, int>> Boot30Ranges(const char* env, const char* def) {
    std::vector<std::pair<int, int>> ranges; const char* e = std::getenv(env); if (!e || !*e) e = def;
    for (const char* p = e; *p;) { int lo = 0, hi = 0; if (std::sscanf(p, "%d-%d", &lo, &hi) == 2) ranges.emplace_back(lo, hi); while (*p && *p != ',') p++; if (*p) p++; }
    return ranges;
}
static bool Boot30In(const std::vector<std::pair<int, int>>& ranges, int r) { for (const auto& g : ranges) if (r >= g.first && r <= g.second) return true; return false; }
static void Boot30F(FILE* h, const char* n, float f) { std::fprintf(h, " %s=%08x/%.9g", n, std::bit_cast<uint32_t>(f), (double)f); }
static void Boot30V(FILE* h, const char* n, const CVector& v) { std::fprintf(h, " %s=%08x,%08x,%08x/%.9g,%.9g,%.9g", n, std::bit_cast<uint32_t>(v.x), std::bit_cast<uint32_t>(v.y), std::bit_cast<uint32_t>(v.z), (double)v.x, (double)v.y, (double)v.z); }
// BOOTLOG34 / BOOTLOG35 (log only, off by default). See statehash.h.
static FILE* Los34File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_LOS34", f, init); }
static FILE* Cau35File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_CAU35", f, init); }
static bool Boot34In(const char* env, const char* def, std::vector<std::pair<int, int>>& ranges, bool& init) {
    if (!init) {
        init = true;
        const char* e = std::getenv(env); const char* d = e && *e ? e : def;
        for (const char* p = d; *p;) { int lo = 0, hi = 0; if (std::sscanf(p, "%d-%d", &lo, &hi) == 2) ranges.emplace_back(lo, hi); while (*p && *p != ',') p++; if (*p) p++; }
    }
    const int r = LoadLogRecFrame();
    for (const auto& g : ranges) if (r >= g.first && r <= g.second) return true;
    return false;
}
static void Boot34Ent(FILE* h, const char* p, const CEntity* e) {
    if (!e) { std::fprintf(h, " %s=-", p); return; }
    int id = -1;
    if (e->GetIsTypePed()) id = (int)GetPedPool()->GetIndex(static_cast<CPed*>(const_cast<CEntity*>(e)));
    else if (e->GetIsTypeVehicle()) id = (int)GetVehiclePool()->GetIndex(static_cast<CVehicle*>(const_cast<CEntity*>(e)));
    else if (e->GetIsTypeObject()) id = (int)GetObjectPool()->GetIndex(static_cast<CObject*>(const_cast<CEntity*>(e)));
    std::fprintf(h, " %s=t%d:id%d:m%d:sid%08x", p, (int)e->GetType(), id, (int)e->GetModelIndex(), (unsigned)StableId(e));
    Boot30V(h, (std::string(p) + ".pos").c_str(), e->GetPosition());
}
static void Boot34Cp(FILE* h, const CColPoint& cp) {
    Boot30V(h, "cp.pt", cp.m_vecPoint); Boot30V(h, "cp.n", cp.m_vecNormal);
    std::fprintf(h, " cp.sA=%d cp.pA=%d cp.sB=%d cp.pB=%d", (int)cp.m_nSurfaceTypeA, (int)cp.m_nPieceTypeA, (int)cp.m_nSurfaceTypeB, (int)cp.m_nPieceTypeB);
    Boot30F(h, "cp.depth", cp.m_fDepth);
}
void BootLog34Los(const CVector& from, const CVector& to, bool hit, const CColPoint& cp, const CEntity* e, float fraction, int flags, const void* ra) {
    static std::vector<std::pair<int, int>> ranges; static bool init = false, finit = false, all = false; static CVector f0{ 645.98f, -603.78f, 14.92f }; static float nearD = 2.f;
    FILE* h = Los34File();
    if (!h || !g_recording || !Boot34In("NOTSA_BOOTLOG_LOS34_REC", "4425-4428", ranges, init)) return;
    if (!finit) {
        finit = true;
        if (const char* s = std::getenv("NOTSA_BOOTLOG_LOS34_FROM")) { if (s[0] == '*') all = true; else std::sscanf(s, "%f,%f,%f", &f0.x, &f0.y, &f0.z); }
        if (const char* s = std::getenv("NOTSA_BOOTLOG_LOS34_NEAR")) std::sscanf(s, "%f", &nearD);
    }
    if (!all && (from - f0).Magnitude() > nearD) return;
    std::fprintf(h, "L rec=%d fc=%u rand=%llu hit=%d flags=%03x", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), (int)hit, (unsigned)flags);
    Boot30V(h, "from", from); Boot30V(h, "to", to); Boot30F(h, "fraction", fraction); Boot30F(h, "dist", hit ? fraction * (to - from).Magnitude() : 0.f);
    Boot34Ent(h, "E", hit ? e : nullptr);
    if (hit) Boot34Cp(h, cp);
    std::fprintf(h, " ra=%p self=%p\n", ra, (const void*)&BootLog26Ra); std::fflush(h);
}
void BootLog34Impact(const CEntity* firedBy, const CEntity* victim, const CVector& from, const CVector& to, const CColPoint& cp, int incremental, const void* ra) {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    FILE* h = Los34File();
    if (!h || !g_recording || !Boot34In("NOTSA_BOOTLOG_LOS34_REC", "4425-4428", ranges, init)) return;
    std::fprintf(h, "I rec=%d fc=%u rand=%llu inc=%d", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), incremental);
    Boot34Ent(h, "F", firedBy); Boot34Ent(h, "V", victim); Boot30V(h, "from", from); Boot30V(h, "to", to); Boot34Cp(h, cp);
    std::fprintf(h, " ra=%p self=%p\n", ra, (const void*)&BootLog26Ra); std::fflush(h);
}
void BootLog35Cau(const char* tag, const CEntity* a, const CEntity* b, int sA, int sB, const char* names, std::initializer_list<float> v, const void* ra) {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    FILE* h = Cau35File();
    if (!h || !g_recording || !Boot34In("NOTSA_BOOTLOG_CAU35_REC", "7015-7018", ranges, init)) return;
    std::fprintf(h, "C rec=%d fc=%u rand=%llu %s sA=%d sB=%d", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), tag, sA, sB);
    Boot34Ent(h, "A", a); Boot34Ent(h, "B", b);
    const char* n = names;
    for (float f : v) {
        const char* c = n ? std::strchr(n, ',') : nullptr;
        const int len = n ? (c ? (int)(c - n) : (int)std::strlen(n)) : 0;
        std::fprintf(h, " %.*s=%08x/%.9g", len, n ? n : "", std::bit_cast<uint32_t>(f), (double)f);
        n = c ? c + 1 : nullptr;
    }
    if (ra) std::fprintf(h, " ra=%p self=%p", ra, (const void*)&BootLog26Ra);
    std::fprintf(h, "\n"); std::fflush(h);
}
// BOOTLOG36 / BOOTLOG37 / BOOTLOG38 (log only, off by default). See statehash.h.
const CEntity* g_Cross36Ent = nullptr;
const void* g_Hand38Clump = nullptr;
static FILE* Cross36File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_CROSS36", f, init); }
static FILE* Fly37File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_FLY37", f, init); }
static FILE* Hand38File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_HAND38", f, init); }
static const char* g_cross36Fn = "-";
static const void* g_cross36Ra = nullptr;
static int g_cross36Seq = 0;
static unsigned g_cross36Fc = ~0u;
void BootLog36Begin(const char* fn, const void* ra) {
    const unsigned fc = (unsigned)CTimer::GetFrameCounter();
    if (fc != g_cross36Fc) { g_cross36Fc = fc; g_cross36Seq = 0; }
    g_cross36Fn = fn; g_cross36Ra = ra; g_cross36Seq++;
}
void BootLog36Cross(const char* site, uint32_t ccTotal, int32_t cwTotal) {
    static std::vector<std::pair<int, int>> ranges; static bool init = false, first = true;
    FILE* h = Cross36File();
    if (!h || !g_recording || !Boot34In("NOTSA_BOOTLOG_CROSS36_REC", "0-15728", ranges, init)) return;
    const unsigned fc = (unsigned)CTimer::GetFrameCounter();
    if (first) { first = false; std::fprintf(h, "S rec=%d fc=%u cc.before=%u cw=%d\n", LoadLogRecFrame(), fc, ccTotal - 1u, cwTotal); }
    std::fprintf(h, "X rec=%d fc=%u los=%d fn=%s site=%s inc=1 cc=%u cc%%2=%u cw=%d", LoadLogRecFrame(), fc, fc == g_cross36Fc ? g_cross36Seq : 0, g_cross36Fn, site, ccTotal, ccTotal % 2u, cwTotal);
    Boot34Ent(h, "E", g_Cross36Ent);
    std::fprintf(h, " ra=%p self=%p\n", g_cross36Ra, (const void*)&BootLog26Ra); std::fflush(h);
}
static void Boot37M(FILE* h, const std::string& n, const CMatrix& m) {
    Boot30V(h, (n + ".r").c_str(), m.GetRight()); Boot30V(h, (n + ".f").c_str(), m.GetForward()); Boot30V(h, (n + ".u").c_str(), m.GetUp()); Boot30V(h, (n + ".p").c_str(), m.GetPosition());
}
static void Boot37RwM(FILE* h, const std::string& n, const RwMatrix* m) {
    if (!m) { std::fprintf(h, " %s=-", n.c_str()); return; }
    Boot30V(h, (n + ".right").c_str(), CVector{ m->right.x, m->right.y, m->right.z }); Boot30V(h, (n + ".up").c_str(), CVector{ m->up.x, m->up.y, m->up.z });
    Boot30V(h, (n + ".at").c_str(), CVector{ m->at.x, m->at.y, m->at.z }); Boot30V(h, (n + ".pos").c_str(), CVector{ m->pos.x, m->pos.y, m->pos.z });
}
void BootLog37Fly(const char* tag, const CEntity* car, int node, int colType, void* compFrame, const CEntity* obj) {
    static std::vector<std::pair<int, int>> ranges; static bool init = false; static int model = -2;
    FILE* h = Fly37File();
    if (!h || !g_recording || !car || !Boot34In("NOTSA_BOOTLOG_FLY37_REC", "4581-4582", ranges, init)) return;
    if (model == -2) { model = 475; if (const char* s = std::getenv("NOTSA_BOOTLOG_FLY37_MODEL"); s && *s) model = std::atoi(s); }
    if (model >= 0 && car->GetModelIndex() != model) return;
    std::fprintf(h, "F rec=%d fc=%u rand=%llu %s node=%d colType=%d", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), tag, node, colType);
    Boot34Ent(h, "car", car);
    if (car->m_matrix) Boot37M(h, "car.m", *car->m_matrix);
    if (compFrame) { // tag pre: right after the game's own RwFrameGetLTM(compFrame), which synced the hierarchy (so these LTM reads change nothing)
        auto* clump = const_cast<CEntity*>(car)->GetRpClump();
        if (RwFrame* cf = clump ? RpClumpGetFrame(clump) : nullptr) { Boot37RwM(h, "clump.mat", RwFrameGetMatrix(cf)); Boot37RwM(h, "clump.ltm", RwFrameGetLTM(cf)); }
        auto* f = static_cast<RwFrame*>(compFrame);
        Boot37RwM(h, "comp.mat", RwFrameGetMatrix(f)); Boot37RwM(h, "comp.ltm", RwFrameGetLTM(f));
    }
    if (obj) { Boot34Ent(h, "obj", obj); if (obj->m_matrix) Boot37M(h, "obj.m", *obj->m_matrix); }
    std::fprintf(h, "\n"); std::fflush(h);
}
struct Hand38Cfg { int ped = 47; std::vector<uint32_t> bones; };
static const Hand38Cfg& Hand38Config() {
    static const Hand38Cfg c = [] {
        Hand38Cfg x;
        if (const char* s = std::getenv("NOTSA_BOOTLOG_HAND38_PED"); s && *s) x.ped = std::atoi(s);
        const char* b = std::getenv("NOTSA_BOOTLOG_HAND38_BONES"); if (!b || !*b) b = "24,34";
        for (const char* p = b; *p;) { x.bones.push_back((uint32_t)std::atoi(p)); while (*p && *p != ',') p++; if (*p) p++; }
        return x;
    }();
    return c;
}
static bool Hand38Frame() { static std::vector<std::pair<int, int>> ranges; static bool init = false; return Boot34In("NOTSA_BOOTLOG_HAND38_REC", "4939-4939", ranges, init); }
static void Boot38Q(FILE* h, const char* n, const float* q) { std::fprintf(h, " %s=%08x,%08x,%08x,%08x/%.9g,%.9g,%.9g,%.9g", n, std::bit_cast<uint32_t>(q[0]), std::bit_cast<uint32_t>(q[1]), std::bit_cast<uint32_t>(q[2]), std::bit_cast<uint32_t>(q[3]), (double)q[0], (double)q[1], (double)q[2], (double)q[3]); }
bool BootLog38On(uint32_t boneTag) {
    if (!g_Hand38Clump || !g_recording || !Hand38File()) return false;
    const auto& c = Hand38Config();
    if (std::find(c.bones.begin(), c.bones.end(), boneTag) == c.bones.end() || !Hand38Frame()) return false;
    CPed* ped = c.ped >= 0 && c.ped < (int)GetPedPool()->GetSize() ? GetPedPool()->GetAt(c.ped) : nullptr;
    return ped && (const void*)ped->GetRpClump() == g_Hand38Clump;
}
void BootLog38Node(uint32_t boneTag, int i, int animId, float blend, float theta, float invSin, float t, int kfCurr, int kfPrev, const float* q, const float* nextQ) {
    FILE* h = Hand38File(); if (!h) return;
    std::fprintf(h, "N rec=%d fc=%u ped=%d bone=%u i=%d anim=%d kf=%d/%d", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), Hand38Config().ped, boneTag, i, animId, kfCurr, kfPrev);
    Boot30F(h, "blend", blend); Boot30F(h, "theta", theta); Boot30F(h, "invSin", invSin); Boot30F(h, "t", t); Boot38Q(h, "q", q); Boot38Q(h, "nextQ", nextQ);
    std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog38Q(uint32_t boneTag, const char* tag, const float* q) {
    FILE* h = Hand38File(); if (!h) return;
    std::fprintf(h, "Q rec=%d fc=%u ped=%d bone=%u %s", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), Hand38Config().ped, boneTag, tag);
    Boot38Q(h, "q", q); std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog38Mat(const CEntity* ped, const void* hierarchy) {
    FILE* h = Hand38File();
    if (!h || !g_recording || !ped || !hierarchy || !ped->GetIsTypePed()) return;
    const auto& c = Hand38Config();
    if ((int)GetPedPool()->GetIndex(static_cast<CPed*>(const_cast<CEntity*>(ped))) != c.ped || !Hand38Frame()) return;
    auto* hier = static_cast<RpHAnimHierarchy*>(const_cast<void*>(hierarchy));
    RwMatrix* mats = RpHAnimHierarchyGetMatrixArray(hier);
    for (const uint32_t b : c.bones) {
        const RwInt32 idx = RpHAnimIDGetIndex(hier, (RwInt32)b);
        std::fprintf(h, "M rec=%d fc=%u ped=%d bone=%u idx=%d", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), c.ped, b, (int)idx);
        if (mats && idx >= 0) Boot37RwM(h, "m", &mats[idx]);
        std::fprintf(h, "\n");
    }
    std::fflush(h);
}
// BOOTLOG39 (log only, off by default). See statehash.h.
static FILE* Anim39File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_ANIM39", f, init); }
struct Anim39Cfg { int ped = 47; std::vector<int> bones; };
static const Anim39Cfg& Anim39Config() {
    static const Anim39Cfg c = [] {
        Anim39Cfg x;
        if (const char* s = std::getenv("NOTSA_BOOTLOG_ANIM39_PED"); s && *s) x.ped = std::atoi(s);
        const char* b = std::getenv("NOTSA_BOOTLOG_ANIM39_BONES"); if (!b || !*b) b = "24,34";
        for (const char* p = b; *p;) { x.bones.push_back(std::atoi(p)); while (*p && *p != ',') p++; if (*p) p++; }
        return x;
    }();
    return c;
}
static const void* g_anim39Clump = nullptr;
bool BootLog39ClumpOn(const void* clump) {
    g_anim39Clump = nullptr;
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    if (!clump || !g_recording || !Anim39File() || !Boot34In("NOTSA_BOOTLOG_ANIM39_REC", "4931-4940", ranges, init)) return false;
    const int pi = Anim39Config().ped;
    CPed* ped = pi >= 0 && pi < (int)GetPedPool()->GetSize() ? GetPedPool()->GetAt(pi) : nullptr;
    if (!ped || (const void*)ped->GetRpClump() != clump) return false;
    g_anim39Clump = clump;
    return true;
}
void BootLog39Assoc(const char* tag, int i, int animId, int flags, int playing, float blend, float blendDelta, float speed, float assocStep, float curTime, float timeStep, float totalTime, float totalBlend) {
    FILE* h = Anim39File(); if (!h) return;
    std::fprintf(h, "A rec=%d fc=%u ped=%d %s i=%d anim=%d flags=%04x playing=%d", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), Anim39Config().ped, tag, i, animId, flags & 0xffff, playing);
    Boot30F(h, "blend", blend); Boot30F(h, "blendDelta", blendDelta); Boot30F(h, "speed", speed); Boot30F(h, "timeStep", assocStep); Boot30F(h, "currentTime", curTime);
    Boot30F(h, "clump.timeStep", timeStep); Boot30F(h, "totalTime", totalTime); Boot30F(h, "totalBlend", totalBlend);
    std::fprintf(h, "\n"); std::fflush(h);
}
bool BootLog39On(uint32_t boneTag) {
    if (!g_anim39Clump || g_anim39Clump != g_Hand38Clump) return false; // g_Hand38Clump = the clump RpAnimBlendClumpUpdateAnimations is updating
    const auto& b = Anim39Config().bones;
    return std::find(b.begin(), b.end(), -1) != b.end() || std::find(b.begin(), b.end(), (int)boneTag) != b.end();
}
void BootLog39Node(uint32_t boneTag, int i, int animId, int compressed, float remPre, int kfPre, float remPost, int kfCurr, int kfPrev, float kfDt, int kfDtRaw, float t) {
    FILE* h = Anim39File(); if (!h) return;
    std::fprintf(h, "K rec=%d fc=%u ped=%d bone=%u i=%d anim=%d compressed=%d kf.pre=%d", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), Anim39Config().ped, boneTag, i, animId, compressed, kfPre);
    Boot30F(h, "rem.pre", remPre); std::fprintf(h, " kf=%d/%d", kfCurr, kfPrev); Boot30F(h, "rem", remPost); Boot30F(h, "kf.dt", kfDt);
    if (compressed) std::fprintf(h, " kf.dtRaw=%d", kfDtRaw);
    Boot30F(h, "t", t); std::fprintf(h, "\n"); std::fflush(h);
}
// BOOTLOG40 (log only, off by default). See statehash.h.
static FILE* Cache40File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_CACHE40", f, init); }
void BootLog40Cache(const char* tag, int hierIdx, int block, uint32_t hash, const void* ra) {
    static std::vector<std::pair<int, int>> ranges; static bool init = false; static unsigned nU = 0, nE = 0;
    FILE* h = Cache40File(); if (!h) return;
    if (tag[0] == 'U') nU++; else nE++;
    if (g_recording && !Boot34In("NOTSA_BOOTLOG_CACHE40_REC", "0-4939", ranges, init)) return;
    std::fprintf(h, "%s rec=%d fc=%u recording=%d hier=%d block=%d hash=%08x nU=%u nE=%u ra=%p self=%p\n", tag, LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), g_recording ? 1 : 0,
        hierIdx, block, hash, nU, nE, ra, (const void*)&BootLog26Ra);
    std::fflush(h);
}
// BOOTLOG41 (log only, off by default). See statehash.h.
static FILE* Drag41File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_DRAG41", f, init); }
static bool Drag41On(const CEntity* veh) {
    static int lo = 0, hi = -1, slot = -1; static bool init = false;
    if (!init) {
        init = true;
        if (const char* e = std::getenv("NOTSA_BOOTLOG_DRAG41_FC"); e && *e) std::sscanf(e, "%d-%d", &lo, &hi);
        if (const char* e = std::getenv("NOTSA_BOOTLOG_DRAG41_SLOT"); e && *e) slot = std::atoi(e);
    }
    if (!veh || !Drag41File() || !veh->GetIsTypeVehicle()) return false;
    const int fc = (int)CTimer::GetFrameCounter();
    if (fc < lo || fc > hi) return false;
    return slot < 0 || (int)GetVehiclePool()->GetIndex(static_cast<CVehicle*>(const_cast<CEntity*>(veh))) == slot;
}
static void Drag41Head(FILE* h, const char* tag, const CEntity* veh) {
    std::fprintf(h, "%s rec=%d fc=%u slot=%d model=%d status=%d", tag, LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (int)GetVehiclePool()->GetIndex(static_cast<CVehicle*>(const_cast<CEntity*>(veh))), (int)veh->GetModelIndex(), (int)veh->GetStatus());
}
void BootLog41Curve(const CEntity* veh, const CVector& start, const CVector& end, const CVector& startDir, const CVector& endDir, float time, int traversalMs, const CVector& pos, const CVector& speed) {
    if (!Drag41On(veh)) return;
    FILE* h = Drag41File(); Drag41Head(h, "C", veh);
    Boot30V(h, "start", start); Boot30V(h, "end", end); Boot30V(h, "startDir", startDir); Boot30V(h, "endDir", endDir); Boot30F(h, "time", time);
    std::fprintf(h, " traversalMs=%d", traversalMs); Boot30V(h, "pos", pos); Boot30V(h, "speed", speed);
    std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog41Drag(const CEntity* veh, const CVector& target, float len, float frontX, float frontY, int hit, const CVector& colPt, float depth, float rearX, float rearY, float centerX, float centerY, float centerZ) {
    if (!Drag41On(veh)) return;
    FILE* h = Drag41File(); Drag41Head(h, "D", veh);
    Boot30V(h, "target", target); Boot30F(h, "len", len); Boot30F(h, "frontX", frontX); Boot30F(h, "frontY", frontY);
    std::fprintf(h, " hit=%d", hit); if (hit) { Boot30V(h, "colPt", colPt); } Boot30F(h, "depth", depth);
    Boot30F(h, "rearX", rearX); Boot30F(h, "rearY", rearY); Boot30F(h, "centerX", centerX); Boot30F(h, "centerY", centerY); Boot30F(h, "centerZ", centerZ);
    if (veh->m_matrix) Boot37M(h, "m", *veh->m_matrix);
    std::fprintf(h, "\n"); std::fflush(h);
}
// BOOTLOG47 (log only, off by default). See statehash.h.
#ifdef _WIN32
static FILE* VisW47File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_VISW47", f, init); }
static volatile uintptr_t g_w47Addr = 0; static uint8_t g_w47Prev = 0; static unsigned long long g_w47Other = 0; static bool g_w47Armed = false, g_w47Done = false;
static int W47Slot() { static const int s = [] { const char* e = std::getenv("NOTSA_BOOTLOG_VISW47_SLOT"); return e && *e ? std::atoi(e) : 10; }(); return s; }
static int W47Until() { static const int s = [] { const char* e = std::getenv("NOTSA_BOOTLOG_VISW47_UNTIL"); return e && *e ? std::atoi(e) : 2891; }(); return s; }
static LONG CALLBACK VisW47Veh(EXCEPTION_POINTERS* ep) {
    const DWORD code = ep->ExceptionRecord->ExceptionCode;
    CONTEXT* cx = ep->ContextRecord;
    if (code == 0xE0AB0047u) { // arm / disarm request raised by BootLog47Arm on the main thread: the debug registers come back with this context
        cx->ContextFlags |= CONTEXT_DEBUG_REGISTERS;
        if (g_w47Addr) { cx->Dr0 = g_w47Addr; cx->Dr7 = (cx->Dr7 & ~((DWORD64)0xF << 16)) | 1 | ((DWORD64)1 << 16); } // L0, RW0 = 01 (write), LEN0 = 00 (1 byte)
        else { cx->Dr0 = 0; cx->Dr7 &= ~(DWORD64)1; }
        cx->Dr6 = 0;
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    if (code == EXCEPTION_SINGLE_STEP && (cx->Dr6 & 1) && g_w47Addr) {
        cx->Dr6 = 0;
        const uint8_t now = *(const volatile uint8_t*)g_w47Addr;
        if (((now ^ g_w47Prev) & 0x80) == 0) { g_w47Other++; g_w47Prev = now; return EXCEPTION_CONTINUE_EXECUTION; }
        if (FILE* h = VisW47File()) {
            const uintptr_t base = (uintptr_t)&StableId;
            CPed* p = W47Slot() < (int)GetPedPool()->GetSize() ? GetPedPool()->GetAt(W47Slot()) : nullptr;
            std::fprintf(h, "W rec=%d fc=%u slot=%d visible %d->%d byte=%02x->%02x otherWrites=%llu occupied=%d model=%d ref=%d rip=%llx callers=", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), W47Slot(),
                (g_w47Prev >> 7) & 1, (now >> 7) & 1, g_w47Prev, now, g_w47Other, p ? 1 : 0, p ? (int)p->m_nModelIndex : -1, p ? GetPedPool()->GetRef(p) : -1, (unsigned long long)(cx->Rip - base));
            CONTEXT c = *cx; int n = 0;
            for (int i = 0; i < 5 && c.Rip; i++) {
                DWORD64 imageBase = 0; auto* rf = RtlLookupFunctionEntry(c.Rip, &imageBase, nullptr);
                if (i) std::fprintf(h, n++ ? ",%llx" : "%llx", (unsigned long long)(c.Rip - base));
                if (rf) { PVOID hd = nullptr; DWORD64 ef = 0; RtlVirtualUnwind(UNW_FLAG_NHANDLER, imageBase, c.Rip, rf, &c, &hd, &ef, nullptr); } else { c.Rip = *(DWORD64*)c.Rsp; c.Rsp += 8; }
            }
            std::fprintf(h, "\n"); std::fflush(h);
        }
        g_w47Prev = now;
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
void BootLog47Arm() {
    if (g_w47Done || !VisW47File()) return;
    if (g_w47Armed) {
        if (g_recording && LoadLogRecFrame() > W47Until()) { g_w47Addr = 0; RaiseException(0xE0AB0047u, 0, 0, nullptr); g_w47Done = true; std::fprintf(VisW47File(), "# disarmed after rec %d, other writes %llu\n", W47Until(), g_w47Other); std::fflush(VisW47File()); }
        return;
    }
    CPed* pl = FindPlayerPed(); if (!pl) return;
    static bool vehAdded = false; if (!vehAdded) { AddVectoredExceptionHandler(1, VisW47Veh); vehAdded = true; }
    const intptr_t flagsOff = (intptr_t)((const uint8_t*)&pl->m_nFlags - (const uint8_t*)static_cast<CEntity*>(pl));
    const intptr_t slotAddr = (intptr_t)static_cast<CEntity*>(pl) + ((intptr_t)W47Slot() - (intptr_t)GetPedPool()->GetIndex(pl)) * (intptr_t)sizeof(CCopPed);
    g_w47Addr = (uintptr_t)(slotAddr + flagsOff);
    g_w47Prev = *(const volatile uint8_t*)g_w47Addr;
    RaiseException(0xE0AB0047u, 0, 0, nullptr);
    g_w47Armed = true;
    std::fprintf(VisW47File(), "# armed at fc=%u rec=%d: slot %d flags byte at slot+%lld, now %02x (visible %d), slot occupied=%d\n", (unsigned)CTimer::GetFrameCounter(), LoadLogRecFrame(), W47Slot(), (long long)flagsOff, g_w47Prev, (g_w47Prev >> 7) & 1,
        GetPedPool()->GetAt(W47Slot()) ? 1 : 0);
    std::fflush(VisW47File());
}
#else
void BootLog47Arm() {}
#endif
// BOOTLOG55 (log only, off by default). See statehash.h.
static FILE* Far55File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_FAR55", f, init); }
static bool g_far55On = false; static unsigned g_far55Call = 0;
void BootLog55In(const float* v, int n, int currSample, int nextSample, int oldWeather, int newWeather, int fog, const void* weatherBox, const void* farBoxA, const void* farBoxB, int extraOn) {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    g_far55On = g_recording && Far55File() && Boot34In("NOTSA_BOOTLOG_FAR55_REC", "0-0", ranges, init);
    if (!g_far55On) return;
    static const char* const nm[] = { "pointX", "pointY", "pointZ", "hours", "timeT", "interp", "camHeightF", "weatherBoxT", "farBoxAT", "farBoxBT", "underwater", "tunnel", "extraInter" };
    FILE* h = Far55File();
    std::fprintf(h, "I rec=%d fc=%u call=%u currSample=%d nextSample=%d oldWeather=%d newWeather=%d fogReduction=%d weatherBox=%d farBoxA=%d farBoxB=%d extraOn=%d", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), ++g_far55Call,
        currSample, nextSample, oldWeather, newWeather, fog, weatherBox ? 1 : 0, farBoxA ? 1 : 0, farBoxB ? 1 : 0, extraOn);
    for (int i = 0; i < n && i < (int)std::size(nm); i++) Boot30F(h, nm[i], v[i]);
    std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog55Stage(const char* stage, float farClip) {
    if (!g_far55On) return;
    FILE* h = Far55File(); std::fprintf(h, "S rec=%d call=%u %s", LoadLogRecFrame(), g_far55Call, stage); Boot30F(h, "farClip", farClip); std::fprintf(h, "\n"); std::fflush(h);
}
// BOOTLOG53 (log only, off by default). See statehash.h.
static FILE* Tcyc53File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_TCYC53", f, init); }
#ifdef _WIN32
__declspec(noinline)
#endif
void BootLog53Extra(int start, int color, int noInterior) {
    FILE* h = Tcyc53File(); if (!h) return;
    std::fprintf(h, "X rec=%d fc=%u %s color=%d noExtraColorInterior=%d callers=", g_recording ? LoadLogRecFrame() : -1, (unsigned)CTimer::GetFrameCounter(), start ? "StartExtraColour" : "StopExtraColour", color, noInterior);
#ifdef _WIN32
    void* bt[8] = {}; const USHORT n = RtlCaptureStackBackTrace(1, 5, bt, nullptr); const uintptr_t base = (uintptr_t)&StableId;
    for (USHORT i = 0; i < n; i++) std::fprintf(h, i ? ",%llx" : "%llx", (unsigned long long)((uintptr_t)bt[i] - base));
#endif
    std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog53Frame() {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    if (!g_recording || !Tcyc53File() || !Boot34In("NOTSA_BOOTLOG_TCYC53_REC", "0-0", ranges, init)) return;
    FILE* h = Tcyc53File();
    static bool first = true; static uint32_t on = 0, inter = 0; static int col = 0;
    if (first) {
        std::fprintf(h, "Z rec=%d numBoxes=%u\n", LoadLogRecFrame(), (unsigned)CTimeCycle::m_NumBoxes);
        for (unsigned i = 0; i < (unsigned)CTimeCycle::m_NumBoxes && i < 20; i++) {
            const auto& b = CTimeCycle::m_aBoxes[i];
            if (!b.FarClip) continue;
            std::fprintf(h, "Z box=%u farClip=%d lodMult=%u extraColor=%d", i, (int)b.FarClip, (unsigned)b.LodDistMult, b.ExtraColor);
            Boot30V(h, "min", b.Box.m_vecMin); Boot30V(h, "max", b.Box.m_vecMax); Boot30F(h, "strength", b.Strength); Boot30F(h, "falloff", b.Falloff); std::fprintf(h, "\n");
        }
    }
    const uint32_t nOn = (uint32_t)CTimeCycle::m_bExtraColourOn, nInter = std::bit_cast<uint32_t>((float)CTimeCycle::m_ExtraColourInter); const int nCol = (int)CTimeCycle::m_ExtraColour;
    if (first || nOn != on || nInter != inter || nCol != col) {
        std::fprintf(h, "C rec=%d fc=%u extraColourOn=%u extraColour=%d", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), nOn, nCol); Boot30F(h, "extraColourInter", (float)CTimeCycle::m_ExtraColourInter);
        Boot30F(h, "farClip", CTimeCycle::GetFarClip()); std::fprintf(h, "\n");
    }
    std::fflush(h); first = false; on = nOn; inter = nInter; col = nCol;
}
// BOOTLOG54 (log only, off by default). See statehash.h.
static FILE* Wave54File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_WAVE54", f, init); }
static bool g_wave54In = false;
Wave54Scope::Wave54Scope() : prev(g_wave54In) { g_wave54In = true; }
Wave54Scope::~Wave54Scope() { g_wave54In = prev; }
bool BootLog54On() {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    return g_wave54In && g_recording && Wave54File() && Boot34In("NOTSA_BOOTLOG_WAVE54_REC", "0-0", ranges, init);
}
void BootLog54Level(float x, float y, float z, float base, float smallWaves, float bigWaves, float level, int ret) {
    if (!BootLog54On()) return;
    FILE* h = Wave54File();
    std::fprintf(h, "L rec=%d fc=%u ret=%d", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), ret);
    Boot30F(h, "x", x); Boot30F(h, "y", y); Boot30F(h, "z", z); Boot30F(h, "base", base); Boot30F(h, "smallWaves", smallWaves); Boot30F(h, "bigWaves", bigWaves); Boot30F(h, "level", level);
    std::fprintf(h, " waterTimeOffset=%u ms=%u", (unsigned)CWaterLevel::m_nWaterTimeOffset, (unsigned)CTimer::GetTimeInMS()); Boot30F(h, "wavyness", CWeather::Wavyness); std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog54Wave(float fracX, float fracY, int upper, float h0, float h1, float h2) {
    if (!BootLog54On()) return;
    FILE* h = Wave54File();
    std::fprintf(h, "A rec=%d triangle=%s", LoadLogRecFrame(), upper ? "upper" : "lower"); Boot30F(h, "fracX", fracX); Boot30F(h, "fracY", fracY); Boot30F(h, "h0", h0); Boot30F(h, "h1", h1); Boot30F(h, "h2", h2);
    std::fprintf(h, "\n"); std::fflush(h);
}
// BOOTLOG52 (log only, off by default). See statehash.h.
static FILE* Fog52File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_FOG52", f, init); }
void BootLog52Frame() {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    if (!g_recording || !Fog52File() || !Boot34In("NOTSA_BOOTLOG_FOG52_REC", "0-0", ranges, init)) return;
    static bool first = true; static int fog = 0, fp = 0, fc = 0, cut = 0; static uint32_t farBits = 0;
    const int nFog = (int)CTimeCycle::m_FogReduction, nFp = (int)CCullZones::CurrentFlags_Player, nFc = (int)CCullZones::CurrentFlags_Camera, nCut = (int)CCutsceneMgr::ms_running;
    const uint32_t nFar = std::bit_cast<uint32_t>(CTimeCycle::GetFarClip());
    const bool flags = first || nFp != fp || nFc != fc;
    if (!first && nFog == fog && !flags && nCut == cut && nFar == farBits) return;
    FILE* h = Fog52File();
    std::fprintf(h, "F rec=%d fc=%u fogReduction=%d flagsPlayer=%04x flagsCamera=%04x farClip=%08x/%.9g cutscene=%d", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), nFog, nFp & 0xFFFF, nFc & 0xFFFF, nFar, (double)std::bit_cast<float>(nFar), nCut);
    if (flags) { Boot30V(h, "player", FindPlayerCoors()); if (const CVector* g = TheCamera.GetGameCamPosition()) Boot30V(h, "gameCam", *g); }
    std::fprintf(h, "\n"); std::fflush(h);
    first = false; fog = nFog; fp = nFp; fc = nFc; cut = nCut; farBits = nFar;
}
// BOOTLOG51 (log only, off by default). See statehash.h.
static FILE* Race51File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_RACE51", f, init); }
bool BootLog51On(const CEntity* veh) {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    static const int slot = [] { const char* e = std::getenv("NOTSA_BOOTLOG_RACE51_SLOT"); return e && *e ? std::atoi(e) : -1; }();
    if (!veh || !g_recording || !Race51File() || !veh->GetIsTypeVehicle() || !Boot34In("NOTSA_BOOTLOG_RACE51_REC", "0-0", ranges, init)) return false;
    return slot < 0 || (int)GetVehiclePool()->GetIndex(static_cast<CVehicle*>(const_cast<CEntity*>(veh))) == slot;
}
static void Race51Head(FILE* h, char kind, const CEntity* veh) {
    std::fprintf(h, "%c rec=%d fc=%u veh=%d model=%d", kind, LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (int)GetVehiclePool()->GetIndex(static_cast<CVehicle*>(const_cast<CEntity*>(veh))), (int)veh->m_nModelIndex);
}
void BootLog51Bend(const CEntity* veh, int i, int ret, float curSpeed, float orientPre, float limitPre, float orient, float limit) {
    if (!BootLog51On(veh)) return;
    FILE* h = Race51File(); Race51Head(h, 'B', veh);
    std::fprintf(h, " i=%d ret=%d", i, ret); Boot30F(h, "curSpeed", curSpeed); Boot30F(h, "orient.pre", orientPre); Boot30F(h, "limit.pre", limitPre); Boot30F(h, "orient", orient); Boot30F(h, "limit", limit);
    std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog51Main(const CEntity* veh, float curSpeed, const CVector& mv, const CVector& fwd, float outSpeedLimit, int bendLink, float trafficLimit, float speedFactor, int cruise, double targetSpeed, float speedDiff) {
    if (!BootLog51On(veh)) return;
    FILE* h = Race51File(); Race51Head(h, 'S', veh);
    Boot30F(h, "curSpeed", curSpeed); Boot30V(h, "move", mv); Boot30V(h, "fwd", fwd); Boot30F(h, "outSpeedLimit", outSpeedLimit); std::fprintf(h, " bendLink=%04x", bendLink & 0xFFFF);
    Boot30F(h, "trafficLimit", trafficLimit); Boot30F(h, "speedFactor", speedFactor); std::fprintf(h, " cruise=%d targetSpeed.d=%016llx/%.17g", cruise, (unsigned long long)std::bit_cast<uint64_t>(targetSpeed), targetSpeed);
    Boot30F(h, "targetSpeed.f", (float)targetSpeed); Boot30F(h, "speedDiff", speedDiff); std::fprintf(h, "\n"); std::fflush(h);
}
// BOOTLOG50 (log only, off by default). See statehash.h.
#ifdef _WIN32
static FILE* Fov50File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_FOVW50", f, init); }
static volatile uintptr_t g_f50Addr = 0; static uint32_t g_f50Prev = 0; static bool g_f50Armed = false, g_f50Done = false;
static LONG CALLBACK Fov50Veh(EXCEPTION_POINTERS* ep) {
    const DWORD code = ep->ExceptionRecord->ExceptionCode;
    CONTEXT* cx = ep->ContextRecord;
    if (code == 0xE0AB0050u) {
        cx->ContextFlags |= CONTEXT_DEBUG_REGISTERS;
        if (g_f50Addr) { cx->Dr1 = g_f50Addr; cx->Dr7 = (cx->Dr7 & ~((DWORD64)0xF << 20)) | 4 | ((DWORD64)1 << 20) | ((DWORD64)3 << 22); } // L1, RW1 = 01 (write), LEN1 = 11 (4 bytes)
        else { cx->Dr1 = 0; cx->Dr7 &= ~(DWORD64)4; }
        cx->Dr6 = 0;
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    if (code == EXCEPTION_SINGLE_STEP && (cx->Dr6 & 2) && g_f50Addr) {
        cx->Dr6 &= ~(DWORD64)2;
        const uint32_t now = *(const volatile uint32_t*)g_f50Addr;
        if (FILE* h = Fov50File()) {
            const uintptr_t base = (uintptr_t)&StableId;
            std::fprintf(h, "F rec=%d fc=%u fov %08x/%.9g -> %08x/%.9g callers=", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), g_f50Prev, (double)std::bit_cast<float>(g_f50Prev), now, (double)std::bit_cast<float>(now));
            CONTEXT c = *cx;
            for (int i = 0; i < 5 && c.Rip; i++) {
                DWORD64 imageBase = 0; auto* rf = RtlLookupFunctionEntry(c.Rip, &imageBase, nullptr);
                std::fprintf(h, i ? ",%llx" : "%llx", (unsigned long long)(c.Rip - base));
                if (rf) { PVOID hd = nullptr; DWORD64 ef = 0; RtlVirtualUnwind(UNW_FLAG_NHANDLER, imageBase, c.Rip, rf, &c, &hd, &ef, nullptr); } else { c.Rip = *(DWORD64*)c.Rsp; c.Rsp += 8; }
            }
            std::fprintf(h, "\n"); std::fflush(h);
        }
        g_f50Prev = now;
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
void BootLog50Arm() {
    if (g_f50Done || !g_recording || !Fov50File()) return;
    static int lo = 0, hi = -1, cam = 0; static bool init = false;
    if (!init) { init = true; if (const char* e = std::getenv("NOTSA_BOOTLOG_FOVW50_REC"); e && *e) { if (std::sscanf(e, "%d-%d", &lo, &hi) < 2) hi = lo; } if (const char* e = std::getenv("NOTSA_BOOTLOG_FOVW50_CAM"); e && *e) cam = std::atoi(e); }
    const int rec = LoadLogRecFrame();
    if (g_f50Armed && !g_f50Done && g_f50Addr) { const uint32_t m = *(const volatile uint32_t*)g_f50Addr; std::fprintf(Fov50File(), "E rec=%d fc=%u frame end: fov in memory %08x/%.9g (last trapped write %08x)\n", rec, (unsigned)CTimer::GetFrameCounter(), m, (double)std::bit_cast<float>(m), g_f50Prev); std::fflush(Fov50File()); }
    if (!g_f50Armed && rec >= lo - 1 && rec < hi) {
        static bool vehAdded = false; if (!vehAdded) { AddVectoredExceptionHandler(1, Fov50Veh); vehAdded = true; }
        g_f50Addr = (uintptr_t)&TheCamera.m_aCams[cam].m_fFOV; g_f50Prev = *(const volatile uint32_t*)g_f50Addr;
        RaiseException(0xE0AB0050u, 0, 0, nullptr); g_f50Armed = true;
        std::fprintf(Fov50File(), "# armed at the end of rec %d, Cams[%d].m_fFOV = %08x/%.9g\n", rec, cam, g_f50Prev, (double)std::bit_cast<float>(g_f50Prev)); std::fflush(Fov50File());
    } else if (g_f50Armed && rec >= hi) {
        g_f50Addr = 0; RaiseException(0xE0AB0050u, 0, 0, nullptr); g_f50Done = true;
        std::fprintf(Fov50File(), "# disarmed at the end of rec %d\n", rec); std::fflush(Fov50File());
    }
}
#else
void BootLog50Arm() {}
#endif
// BOOTLOG49 (log only, off by default). See statehash.h.
static FILE* Cgen49File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_CGEN49", f, init); }
void BootLog49Frame() {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    if (!g_recording || !Cgen49File() || !Boot34In("NOTSA_BOOTLOG_CGEN49_REC", "0-0", ranges, init)) return;
    FILE* h = Cgen49File();
    std::fprintf(h, "H rec=%d fc=%u ms=%u numCarGens=%u\n", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned)CTimer::GetTimeInMS(), (unsigned)CTheCarGenerators::NumOfCarGenerators);
    for (int i = 0; i < (int)std::size(CTheCarGenerators::CarGeneratorArray); i++) {
        const CCarGenerator& g = CTheCarGenerators::CarGeneratorArray[i];
        if (!g.m_bIsUsed) continue;
        const int16_t* raw = reinterpret_cast<const int16_t*>(&g.m_vecPosn);
        std::fprintf(h, "C rec=%d i=%d model=%d col=%d,%d pos=%d,%d,%d (%.3f,%.3f,%.3f) angle=%d flags=%02x alarm=%u door=%u delay=%u-%u next=%u veh=%d count=%u ipl=%u\n", LoadLogRecFrame(), i, (int)g.m_nModelId,
            (int)g.m_nPrimaryColor, (int)g.m_nSecondaryColor, raw[0], raw[1], raw[2], raw[0] / 8.0, raw[1] / 8.0, raw[2] / 8.0, (int)(signed char)g.m_nAngle, (unsigned)g.m_nFlags, (unsigned)g.m_nAlarmChance,
            (unsigned)g.m_nDoorLockChance, (unsigned)g.m_nMinDelay, (unsigned)g.m_nMaxDelay, (unsigned)g.m_nNextGenTime, (int)g.m_nVehicleHandle, (unsigned)g.m_nGenerateCount, (unsigned)g.m_nIplId);
    }
    std::fflush(h);
}
// BOOTLOG48 (log only, off by default). See statehash.h.
static FILE* Say48File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_SAY48", f, init); }
static void Say48Ent(FILE* h, const char* n, const CEntity* e) {
    if (!e) { std::fprintf(h, " %s=-", n); return; }
    auto* ee = const_cast<CEntity*>(e);
    if (e->GetIsTypePed()) std::fprintf(h, " %s=ped:%d:%d", n, (int)GetPedPool()->GetIndex(static_cast<CPed*>(ee)), (int)e->m_nModelIndex);
    else if (e->GetIsTypeVehicle()) std::fprintf(h, " %s=veh:%d:%d", n, (int)GetVehiclePool()->GetIndex(static_cast<CVehicle*>(ee)), (int)e->m_nModelIndex);
    else std::fprintf(h, " %s=other:%d", n, (int)e->m_nModelIndex);
}
#ifdef _WIN32
__declspec(noinline)
#endif
void BootLog48Say(char stage, const CEntity* posEntity, const CEntity* speaker, int gCtx, int pedless, int rejected) {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    if (!g_recording || !Say48File() || !Boot34In("NOTSA_BOOTLOG_SAY48_REC", "0-0", ranges, init)) return;
    FILE* h = Say48File();
    std::fprintf(h, "%c rec=%d fc=%u rc=%llu gCtx=%d pedless=%d", stage, LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), gCtx, pedless);
    Say48Ent(h, "speaker", speaker); Say48Ent(h, "posEntity", posEntity);
    if (stage == 'D' && posEntity) {
        const CVector cam = TheCamera.GetPosition(), pos = const_cast<CEntity*>(posEntity)->GetPosition();
        Boot30V(h, "cam", cam); Boot30V(h, "pos", pos);
        const float d = CVector::DistSqr(cam, pos); Boot30F(h, "distSqr", d); std::fprintf(h, " rejected=%d", rejected);
    }
    std::fprintf(h, " callers=");
#ifdef _WIN32
    void* bt[8] = {}; const USHORT n = RtlCaptureStackBackTrace(1, 6, bt, nullptr); const uintptr_t base = (uintptr_t)&StableId;
    for (USHORT i = 0; i < n; i++) std::fprintf(h, i ? ",%llx" : "%llx", (unsigned long long)((uintptr_t)bt[i] - base));
#endif
    std::fprintf(h, "\n"); std::fflush(h);
}
// BOOTLOG56 (log only, off by default). See statehash.h.
static FILE* Ik56File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_IK56", f, init); }
#ifdef _WIN32
__declspec(noinline)
#endif
void BootLog56Ik(char stage, const CEntity* ped, const CEntity* target, const char* text, const char* names, std::initializer_list<int> v, float speed) {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    if (!g_recording || !Ik56File() || !Boot34In("NOTSA_BOOTLOG_IK56_REC", "0-0", ranges, init)) return;
    FILE* h = Ik56File();
    std::fprintf(h, "%c rec=%d fc=%u rc=%llu", stage, LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount());
    Say48Ent(h, "ped", ped); Say48Ent(h, "target", target);
    std::fprintf(h, " text=%s", text ? text : "-");
    const char* p = names ? names : "";
    for (const int x : v) {
        const char* q = p; while (*q && *q != ',') q++;
        std::fprintf(h, " %.*s=%d", (int)(q - p), p, x);
        p = *q ? q + 1 : q;
    }
    if (stage == 'L') Boot30F(h, "speed", speed);
    std::fprintf(h, " callers=");
#ifdef _WIN32
    void* bt[8] = {}; const USHORT n = RtlCaptureStackBackTrace(1, 6, bt, nullptr); const uintptr_t base = (uintptr_t)&StableId;
    for (USHORT i = 0; i < n; i++) std::fprintf(h, i ? ",%llx" : "%llx", (unsigned long long)((uintptr_t)bt[i] - base));
#endif
    std::fprintf(h, "\n"); std::fflush(h);
}
// BOOTLOG58 (log only, off by default). See statehash.h.
static FILE* Exh58File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_EXH58", f, init); }
Exh58Scope::Exh58Scope(const CEntity* veh, int offscr) {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    if (!g_recording || !Exh58File() || !Boot34In("NOTSA_BOOTLOG_EXH58_REC", "0-0", ranges, init)) return;
    v = veh; offscreen = offscr; rc0 = RandCount();
    dist = DistanceBetweenPointsSquared(const_cast<CEntity*>(veh)->GetPosition(), TheCamera.GetPosition());
}
#ifdef _WIN32
__declspec(noinline)
#endif
Exh58Scope::~Exh58Scope() {
    if (!v) return;
    FILE* h = Exh58File(); const uint64_t rc1 = RandCount();
    std::fprintf(h, "X rec=%d fc=%u rc0=%llu rc1=%llu draws=%llu", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)rc0, (unsigned long long)rc1, (unsigned long long)(rc1 - rc0));
    Say48Ent(h, "veh", v); std::fprintf(h, " offscreen=%d", offscreen); Boot30F(h, "distSqr", dist);
    std::fprintf(h, " parity=%u stage=%c rev=%d callers=", (unsigned)((CTimer::GetFrameCounter() + v->m_nModelIndex) & 1), stage, rev);
#ifdef _WIN32
    void* bt[6] = {}; const USHORT n = RtlCaptureStackBackTrace(1, 4, bt, nullptr); const uintptr_t base = (uintptr_t)&StableId;
    for (USHORT i = 0; i < n; i++) std::fprintf(h, i ? ",%llx" : "%llx", (unsigned long long)((uintptr_t)bt[i] - base));
#endif
    std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog58Init(const CEntity* veh) {
    FILE* h = Exh58File(); if (!h) return;
    std::fprintf(h, "I rec=%d fc=%u rc=%llu recording=%d", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), g_recording ? 1 : 0);
    Say48Ent(h, "veh", veh); std::fprintf(h, "\n"); std::fflush(h);
}
// BOOTLOG59 (log only, off by default). See statehash.h.
static FILE* Pre59File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_PRE59", f, init); }
static bool Pre59On() { static std::vector<std::pair<int, int>> ranges; static bool init = false; return g_recording && Pre59File() && Boot34In("NOTSA_BOOTLOG_PRE59_REC", "0-0", ranges, init); }
void BootLog59Pre(char list, const CEntity* e) {
    if (!e || !e->GetIsTypeVehicle() || !Pre59On()) return;
    static unsigned lastFc = ~0u; static int seq = 0;
    const unsigned fc = (unsigned)CTimer::GetFrameCounter(); if (fc != lastFc) { lastFc = fc; seq = 0; }
    FILE* h = Pre59File();
    std::fprintf(h, "V rec=%d fc=%u seq=%d list=%c", LoadLogRecFrame(), fc, seq++, list);
    Say48Ent(h, "veh", e); std::fprintf(h, " sid=%08x offscreen=%d", (unsigned)StableId(e), e->m_bOffscreen ? 1 : 0);
    Boot30V(h, "pos", const_cast<CEntity*>(e)->GetPosition());
    std::fprintf(h, "\n"); std::fflush(h);
}
Heli59Scope::Heli59Scope(const CEntity* veh) {
    if (!Pre59On()) return;
    v = veh; rc0 = RandCount();
    dist = DistanceBetweenPointsSquared(TheCamera.GetPosition(), const_cast<CEntity*>(veh)->GetPosition());
}
#ifdef _WIN32
__declspec(noinline)
#endif
Heli59Scope::~Heli59Scope() {
    if (!v) return;
    FILE* h = Pre59File(); const uint64_t rc1 = RandCount();
    const auto* a = static_cast<const CAutomobile*>(v);
    std::fprintf(h, "H rec=%d fc=%u rc0=%llu rc1=%llu", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)rc0, (unsigned long long)rc1);
    Say48Ent(h, "veh", v); Boot30F(h, "distSqr", dist); Boot30F(h, "rotor", a->m_fHeliRotorSpeed);
    std::fprintf(h, " subtype=%d stage=%c dustFx=%d callers=", (int)a->m_nVehicleSubType, stage, a->m_pDustParticle ? 1 : 0);
#ifdef _WIN32
    void* bt[6] = {}; const USHORT n = RtlCaptureStackBackTrace(1, 4, bt, nullptr); const uintptr_t base = (uintptr_t)&StableId;
    for (USHORT i = 0; i < n; i++) std::fprintf(h, i ? ",%llx" : "%llx", (unsigned long long)((uintptr_t)bt[i] - base));
#endif
    std::fprintf(h, "\n"); std::fflush(h);
}
// BOOTLOG61 (log only, off by default). See statehash.h.
static FILE* Fxe61File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_FXENT61", f, init); }
static const CEntity* g_fxe61Ent = nullptr; static const void* g_fxe61Mat = nullptr;
static void Fxe61Pos(FILE* h, const CEntity* e, const void* mat) {
    auto* ee = const_cast<CEntity*>(e);
    std::fprintf(h, " matAlloc=%d", ee->m_matrix ? 1 : 0); Boot30V(h, "placePos", ee->GetPosition());
    if (mat) { const auto* m = static_cast<const RwMatrix*>(mat); Boot30V(h, "rwPos", CVector{ m->pos.x, m->pos.y, m->pos.z }); }
    if (ee->GetRwObject()) { if (RwMatrix* cur = ee->GetModellingMatrix()) std::fprintf(h, " curRwMat=%p", (void*)cur); }
}
void BootLog61Fx(const char* name, const CEntity* e, int hadRw, const void* mat, const CVector& matPos) {
    FILE* h = Fxe61File(); if (!h || !e) return;
    std::fprintf(h, "X rec=%d fc=%u rc=%llu name=%s", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), name ? name : "?");
    Say48Ent(h, "ent", e); std::fprintf(h, " sid=%08x hadRw=%d mat=%p", (unsigned)StableId(e), hadRw, mat); Boot30V(h, "matPos", matPos);
    Fxe61Pos(h, e, nullptr); std::fprintf(h, "\n"); std::fflush(h);
    g_fxe61Ent = e; g_fxe61Mat = mat;
}
#ifdef _WIN32
__declspec(noinline)
#endif
void BootLog61Rw(char kind, const CEntity* e) {
    if (!e || e != g_fxe61Ent) return;
    FILE* h = Fxe61File(); if (!h) return;
    std::fprintf(h, "R%c rec=%d fc=%u rc=%llu", kind, LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount()); Say48Ent(h, "ent", e);
    std::fprintf(h, " rwObj=%p callers=", (void*)const_cast<CEntity*>(e)->GetRwObject());
#ifdef _WIN32
    void* bt[8] = {}; const USHORT n = RtlCaptureStackBackTrace(1, 6, bt, nullptr); const uintptr_t base = (uintptr_t)&StableId;
    for (USHORT i = 0; i < n; i++) std::fprintf(h, i ? ",%llx" : "%llx", (unsigned long long)((uintptr_t)bt[i] - base));
#endif
    std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog61Frame() {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    if (!g_fxe61Ent || !g_recording || !Fxe61File() || !Boot34In("NOTSA_BOOTLOG_FXENT61_REC", "0-0", ranges, init)) return;
    FILE* h = Fxe61File();
    std::fprintf(h, "E rec=%d fc=%u", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter()); Say48Ent(h, "ent", g_fxe61Ent); std::fprintf(h, " mat=%p", g_fxe61Mat);
    Fxe61Pos(h, g_fxe61Ent, g_fxe61Mat); std::fprintf(h, "\n"); std::fflush(h);
}
// BOOTLOG62 (log only, off by default). See statehash.h.
static FILE* Pvl62File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_PVL62", f, init); }
void BootLog62Pvl(const CEntity* veh, const char* tag, const CVector& origin, float endZ, int ret, const CVector& hit, const CVector& normal, int lighting, int surface, const CEntity* ent) {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    static const int model = [] { const char* e = std::getenv("NOTSA_BOOTLOG_PVL62_MODEL"); return e && *e ? std::atoi(e) : 406; }();
    if (!veh || (int)veh->m_nModelIndex != model || !g_recording || !Pvl62File() || !Boot34In("NOTSA_BOOTLOG_PVL62_REC", "0-0", ranges, init)) return;
    FILE* h = Pvl62File();
    std::fprintf(h, "L rec=%d fc=%u %s", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), tag); Say48Ent(h, "veh", veh);
    Boot30V(h, "origin", origin); Boot30F(h, "endZ", endZ); std::fprintf(h, " ret=%d", ret);
    if (ret) {
        Boot30V(h, "hit", hit); Boot30V(h, "normal", normal); std::fprintf(h, " lightingB=0x%02x surfaceB=%d", lighting & 0xff, surface);
        Say48Ent(h, "ent", ent); if (ent) std::fprintf(h, " entSid=%08x", (unsigned)StableId(ent));
    }
    std::fprintf(h, "\n"); std::fflush(h);
}
// BOOTLOG68 (log only, off by default). See statehash.h.
static FILE* Nc68File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_NC68", f, init); }
static bool Nc68Want() { static std::vector<std::pair<int, int>> ranges; static bool init = false; return g_recording && Nc68File() && Boot34In("NOTSA_BOOTLOG_NC68_REC", "0-0", ranges, init); }
static void Nc68Tail(FILE* f) {
    std::fprintf(f, " mode=%d useScript=%d", (int)CCamera::GetActiveCamera().m_nMode, (int)TheCamera.m_bUseNearClipScript); Boot30F(f, "scriptNear", TheCamera.m_fNearClipScript);
}
static void Nc68Set(const void* cam, float nearClip) {
    if (cam != (const void*)Scene.m_pRwCamera || !Nc68Want()) return;
    FILE* f = Nc68File();
    char st[200]; Sh12Stack(st, sizeof st, 1);
    std::fprintf(f, "S rec=%d fc=%u", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter()); Boot30F(f, "near", nearClip); Nc68Tail(f);
    std::fprintf(f, " callers=%s\n", st); std::fflush(f);
}
void BootLog68Final() {
    if (!Nc68File()) return;
    g_nc68Hook = &Nc68Set;
    if (!Nc68Want()) return;
    FILE* f = Nc68File();
    std::fprintf(f, "F rec=%d fc=%u", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter()); Boot30F(f, "near", CDraw::ms_fNearClipZ); Boot30F(f, "far", CDraw::ms_fFarClipZ); Nc68Tail(f);
    std::fprintf(f, "\n"); std::fflush(f);
}
// BOOTLOG67 (log only, off by default). See statehash.h.
static const CEntity* g_sv67Ent = nullptr;
static FILE* Sv67File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_SV67", f, init); }
Sv67Scope::Sv67Scope(const CEntity* e) : prev(g_sv67Ent) { g_sv67Ent = e; }
Sv67Scope::~Sv67Scope() { g_sv67Ent = prev; }
bool Sv67Want() {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    static const int slot = [] { const char* e = std::getenv("NOTSA_BOOTLOG_SV67_SLOT"); return e && *e ? std::atoi(e) : 8; }();
    if (!g_sv67Ent || !g_sv67Ent->GetIsTypePed() || !g_recording || !Sv67File() || !Boot34In("NOTSA_BOOTLOG_SV67_REC", "0-0", ranges, init)) return false;
    auto* pool = GetPedPool();
    return pool && (int)pool->GetIndex(const_cast<CPed*>(static_cast<const CPed*>(g_sv67Ent))) == slot;
}
void BootLog67Sv(const char* which, const CVector& pos, float r, float nearZ, float farZ, const CVector* n, const int* t) {
    FILE* f = Sv67File();
    char st[200]; Sh12Stack(st, sizeof st, 1);
    std::fprintf(f, "V rec=%d fc=%u timeInMS=%u %s", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned)CTimer::GetTimeInMS(), which); Say48Ent(f, "ent", g_sv67Ent);
    Boot30V(f, "pos", pos); Boot30F(f, "r", r); Boot30F(f, "near", nearZ); Boot30F(f, "far", farZ);
    for (int i = 0; i < 4; i++) { char k[4] = { 'n', char('0' + i), 0 }; Boot30V(f, k, n[i]); }
    std::fprintf(f, " tests=%d%d%d%d%d%d callers=%s\n", t[0], t[1], t[2], t[3], t[4], t[5], st); std::fflush(f);
}
// BOOTLOG75 (log only, off by default). See statehash.h.
static FILE* Grp75File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_GRP75", f, init); }
bool Grp75Want() {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    return g_recording && Grp75File() && Boot34In("NOTSA_BOOTLOG_GRP75_REC", "0-0", ranges, init);
}
void BootLog75(const char* tag, const char* fmt, ...) {
    FILE* f = Grp75File(); if (!f) return;
    std::fprintf(f, "%s rec=%d fc=%u rc=%llu ", tag, LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount());
    va_list ap; va_start(ap, fmt); std::vfprintf(f, fmt, ap); va_end(ap);
    std::fputc('\n', f); std::fflush(f);
}
// BOOTLOG74 (log only, off by default). See statehash.h.
static FILE* Pcm74File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_PCM74", f, init); }
static bool g_pcm74 = false;
static bool Pcm74Window() {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    return g_recording && Pcm74File() && Boot34In("NOTSA_BOOTLOG_PCM74_REC", "0-0", ranges, init);
}
static int Pcm74VehSlot(const CEntity* e) { return e && e->GetIsTypeVehicle() ? (int)GetVehiclePool()->GetIndex(static_cast<CVehicle*>(const_cast<CEntity*>(e))) : -2; }
static int Pcm74Env(const char* n, int def) { const char* e = std::getenv(n); return e && *e ? std::atoi(e) : def; }
bool Pcm74Self(const CEntity* self) {
    static const int sa = Pcm74Env("NOTSA_BOOTLOG_PCM74_A", 27);
    if (!self || !Pcm74Window()) return false;
    const int s = Pcm74VehSlot(self); return s != -2 && (sa < 0 || s == sa);
}
bool Pcm74Pair(const CEntity* a, const CEntity* b) {
    static const int sa = Pcm74Env("NOTSA_BOOTLOG_PCM74_A", 27), sb = Pcm74Env("NOTSA_BOOTLOG_PCM74_B", 3);
    if (!a || !b || !Pcm74Window()) return false;
    const int ia = Pcm74VehSlot(a), ib = Pcm74VehSlot(b);
    const auto m = [](int s, int w) { return s != -2 && (w < 0 || s == w); };
    return (m(ia, sa) && m(ib, sb)) || (m(ia, sb) && m(ib, sa));
}
bool Pcm74On() { return g_pcm74; }
Pcm74Scope::Pcm74Scope(bool on) : prev(g_pcm74) { if (on) g_pcm74 = true; }
Pcm74Scope::~Pcm74Scope() { g_pcm74 = prev; }
const char* Pcm74Ent(const CEntity* e) {
    static char buf[4][48]; static int k = 0; char* b = buf[k++ & 3];
    if (!e) { std::snprintf(b, 48, "-"); return b; }
    auto* ee = const_cast<CEntity*>(e);
    if (e->GetIsTypePed()) std::snprintf(b, 48, "ped:%d:%d", (int)GetPedPool()->GetIndex(static_cast<CPed*>(ee)), (int)e->m_nModelIndex);
    else if (e->GetIsTypeVehicle()) std::snprintf(b, 48, "veh:%d:%d", (int)GetVehiclePool()->GetIndex(static_cast<CVehicle*>(ee)), (int)e->m_nModelIndex);
    else if (e->GetIsTypeObject()) std::snprintf(b, 48, "obj:%d:%d", (int)GetObjectPool()->GetIndex(static_cast<CObject*>(ee)), (int)e->m_nModelIndex);
    else if (e->GetIsTypeBuilding()) std::snprintf(b, 48, "bld:%d:%d", (int)GetBuildingPool()->GetIndex(static_cast<CBuilding*>(ee)), (int)e->m_nModelIndex);
    else std::snprintf(b, 48, "other%d:%d", (int)e->GetType(), (int)e->m_nModelIndex);
    return b;
}
void BootLog74(const char* tag, const char* fmt, ...) {
    FILE* f = Pcm74File(); if (!f) return;
    std::fprintf(f, "%s rec=%d fc=%u rc=%llu ", tag, LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount());
    va_list ap; va_start(ap, fmt); std::vfprintf(f, fmt, ap); va_end(ap);
    std::fputc('\n', f); std::fflush(f);
}
// BOOTLOG73 (log only, off by default). See statehash.h.
FILE* Fxf73File(const char* name) {
    static FILE* f = nullptr; static bool fi = false;
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    static const std::string want = [] { const char* e = std::getenv("NOTSA_BOOTLOG_FXF73_NAME"); return std::string(e && *e ? e : "cigarette_smoke"); }();
    if (!g_recording || !Boot8File("NOTSA_BOOTLOG_FXF73", f, fi) || !Boot34In("NOTSA_BOOTLOG_FXF73_REC", "0-0", ranges, init)) return nullptr;
    if (want != "*" && (!name || want != name)) return nullptr;
    return f;
}
// BOOTLOG71 (log only, off by default). See statehash.h.
static FILE* Gf71File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_GF71", f, init); }
bool Gf71Want(const CPed* p) {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    static const std::vector<int> slots = [] { // _SLOT = one ped pool index or a comma list (24,25); -1 = every ped
        std::vector<int> v; const char* e = std::getenv("NOTSA_BOOTLOG_GF71_SLOT");
        if (!e || !*e) { v.push_back(6); return v; }
        for (const char* s = e; *s; ) { v.push_back(std::atoi(s)); while (*s && *s != ',') s++; if (*s) s++; }
        return v;
    }();
    if (!p || !g_recording || !Gf71File() || !Boot34In("NOTSA_BOOTLOG_GF71_REC", "0-0", ranges, init)) return false;
    const int me = Ch69Slot(p);
    for (const int s : slots) if (s < 0 || s == me) return true;
    return false;
}
void BootLog71(const CPed* p, const char* tag, const char* fmt, ...) {
    FILE* f = Gf71File(); if (!f || !p) return;
    std::fprintf(f, "%s rec=%d fc=%u timeInMS=%u rc=%llu slot=%d model=%d ", tag, LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned)CTimer::GetTimeInMS(), (unsigned long long)RandCount(), Ch69Slot(p), (int)p->m_nModelIndex);
    va_list ap; va_start(ap, fmt); std::vfprintf(f, fmt, ap); va_end(ap);
    std::fputc('\n', f); std::fflush(f);
}
// BOOTLOG71 T rows: the task chains of the wanted peds at the start of every OnFrame
static void Gf71Chain(char* out, size_t n, CTask* t) {
    size_t k = std::strlen(out);
    for (; t && k + 80 < n; t = t->GetSubTask()) {
        const int type = (int)t->GetTaskType();
        k += std::snprintf(out + k, n - k, "%s%d", k ? ">" : "", type);
        if (type == TASK_SIMPLE_STAND_STILL) {
            const auto* s = static_cast<const CTaskSimpleStandStill*>(t);
            k += std::snprintf(out + k, n - k, "[t=%d start=%u int=%d on=%d stop=%d el=%d]", s->m_nTime, s->m_timer.m_nStartTime, s->m_timer.m_nInterval, (int)s->m_timer.m_bStarted, (int)s->m_timer.m_bStopped,
                (int)(CTimer::GetTimeInMS() - s->m_timer.m_nStartTime));
        }
    }
}
static void BootLog71Frame() {
    if (!g_recording || !Gf71File()) return;
    auto pool = GetPedPool();
    for (int32 i = 0; i < (int32)pool->GetSize(); i++) {
        CPed* p = pool->GetAt(i);
        if (!p || !Gf71Want(p)) continue;
        char prim[512] = "", sec[256] = "";
        auto& tm = p->GetTaskManager();
        Gf71Chain(prim, sizeof prim, tm.GetActiveTask());
        for (int s = 0; s < TASK_SECONDARY_MAX; s++) if (CTask* t = tm.GetTaskSecondary((eSecondaryTask)s)) { size_t k = std::strlen(sec); std::snprintf(sec + k, sizeof sec - k, "%s%d:%d", k ? "," : "", s, (int)t->GetTaskType()); }
        char grp[160] = "-";
        if (CPedGroup* g = p->GetGroup()) { // the group id, leader slot and the follower slots
            auto& mem = g->GetMembership(); CPed* ld = mem.GetLeader();
            size_t k = std::snprintf(grp, sizeof grp, "%d:L%d:", CPedGroups::GetGroupId(g), ld ? Ch69Slot(ld) : -1);
            for (int m = 0; m < 7 && k + 8 < sizeof grp; m++) if (CPed* q = mem.GetMember(m)) k += std::snprintf(grp + k, sizeof grp - k, "%s%d", grp[k - 1] == ':' ? "" : ",", Ch69Slot(q));
        }
        BootLog71(p, "T", "primary=%s secondary=%s moveState=%d group=%s", prim[0] ? prim : "-", sec[0] ? sec : "-", (int)p->m_nMoveState, grp);
    }
}
// BOOTLOG77 (log only, off by default). See statehash.h.
static FILE* Ik77File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_IK77", f, init); }
bool Ik77Want(const CPed* p) {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    static const int slot = [] { const char* e = std::getenv("NOTSA_BOOTLOG_IK77_SLOT"); return e && *e ? std::atoi(e) : 9; }();
    if (!p || !g_recording || !Ik77File() || !Boot34In("NOTSA_BOOTLOG_IK77_REC", "0-0", ranges, init)) return false;
    return slot < 0 || Ch69Slot(p) == slot;
}
void BootLog77(const CPed* p, const char* tag, const char* fmt, ...) {
    FILE* f = Ik77File(); if (!f || !p) return;
    std::fprintf(f, "%s rec=%d fc=%u timeInMS=%u rc=%llu slot=%d model=%d ", tag, LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned)CTimer::GetTimeInMS(), (unsigned long long)RandCount(), Ch69Slot(p), (int)p->m_nModelIndex);
    va_list ap; va_start(ap, fmt); std::vfprintf(f, fmt, ap); va_end(ap);
    std::fputc('\n', f); std::fflush(f);
}
// BOOTLOG79 (log only, off by default). See statehash.h.
static FILE* Mr79File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_MR79", f, init); }
static const std::vector<int>& Mr79Models() {
    static const std::vector<int> v = [] { std::vector<int> r; const char* e = std::getenv("NOTSA_BOOTLOG_MR79_MODELS"); std::string s = e && *e ? e : "865,866"; size_t b = 0;
        while (b <= s.size()) { size_t c = s.find(',', b); if (c == std::string::npos) c = s.size(); if (c > b) r.push_back(std::atoi(s.substr(b, c - b).c_str())); b = c + 1; } return r; }();
    return v;
}
static bool Mr79On() {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    static bool everRecorded = false;
    static const bool boot = [] { const char* e = std::getenv("NOTSA_BOOTLOG_MR79_BOOT"); return e && *e == '1'; }();
    if (g_recording) everRecorded = true;
    else if (boot && !everRecorded) return Mr79File() != nullptr; // _BOOT=1: every frame before the recording / replay starts (rows have rec=-1)
    return g_recording && Mr79File() && Boot34In("NOTSA_BOOTLOG_MR79_REC", "0-0", ranges, init);
}
bool Mr79Any() { return Mr79On(); }
bool Mr79NAll() { static const bool on = [] { const char* e = std::getenv("NOTSA_BOOTLOG_MR79_NALL"); return e && *e == '1'; }(); return on && Mr79On(); }
bool Mr79MxAll() { static const bool on = [] { const char* e = std::getenv("NOTSA_BOOTLOG_MR79_MXALL"); return e && *e == '1'; }(); return on && Mr79On(); }
static void BootLog79World() { // _WORLD=1: W rows = every building / dummy / object of a wanted model at the start of each _REC frame
    static const bool on = [] { const char* e = std::getenv("NOTSA_BOOTLOG_MR79_WORLD"); return e && *e == '1'; }();
    if (!on || !Mr79On()) return;
    FILE* f = Mr79File(); if (!f) return;
    const auto row = [&](const char* kind, int slot, CEntity* e) {
        bool want = false; for (const int m : Mr79Models()) if (m == (int)e->m_nModelIndex) { want = true; break; }
        if (!want) return;
        const auto& p = e->GetPosition();
        const int ipl = (int)e->GetIplIndex();
        const IplDef* def = ipl > 0 ? CIplStore::GetInSlot(ipl) : nullptr;
        CEntity* lod = e->GetLod();
        std::fprintf(f, "W rec=%d fc=%u model=%d kind=%s slot=%d ent=%p pos=%.3f,%.3f,%.3f ipl=%d", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (int)e->m_nModelIndex, kind, slot, (const void*)e, p.x, p.y, p.z, ipl);
        if (def) std::fprintf(f, ":%s:loaded=%d:req=%d:interior=%d", def->name, (int)def->loaded, (int)def->loadRequested, (int)def->isInterior);
        std::fprintf(f, " area=%d inArea=%d visible=%d big=%d dontStream=%d rw=%d scanCur=%d lod=%d lodChildren=%d state=%d\n", (int)e->GetAreaCode(), e->IsInCurrentArea() ? 1 : 0, e->GetIsVisible() ? 1 : 0,
            (int)e->m_bIsBIGBuilding, (int)e->m_bDontStream, e->GetRwObject() ? 1 : 0, e->IsScanCodeCurrent() ? 1 : 0, lod ? (int)lod->m_nModelIndex : -1, (int)e->GetNumLodChildren(), (int)CStreaming::GetInfo(e->m_nModelIndex).m_LoadState);
    };
    { auto pool = GetBuildingPool(); for (int32 i = 0; i < (int32)pool->GetSize(); i++) if (auto e = pool->GetAt(i)) row("bld", i, e); }
    { auto pool = GetDummyPool(); for (int32 i = 0; i < (int32)pool->GetSize(); i++) if (auto e = pool->GetAt(i)) row("dum", i, e); }
    { auto pool = GetObjectPool(); for (int32 i = 0; i < (int32)pool->GetSize(); i++) if (auto e = pool->GetAt(i)) row("obj", i, e); }
    std::fflush(f);
}
static void BootLog79Links() { // _LINKS=1: K rows = every matrix link of list1 / list2 in list order with its owner, at the start of each _REC frame
    static const bool on = [] { const char* e = std::getenv("NOTSA_BOOTLOG_MR79_LINKS"); return e && *e == '1'; }();
    if (!on || !Mr79On()) return;
    FILE* f = Mr79File(); if (!f) return;
    const auto dump = [&](const char* list, CMatrixLink* head, CMatrixLink* tail) {
        int idx = 0;
        for (CMatrixLink* l = head->m_pNext; l && l != tail; l = l->m_pNext, idx++) {
            std::fprintf(f, "K rec=%d fc=%u list=%s idx=%d link=%p owner=%p", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), list, idx, (const void*)l, (const void*)l->m_pOwner);
            if (auto* e = static_cast<CEntity*>(l->m_pOwner)) {
                const auto& p = l->GetPosition();
                const auto bits = [](float v) { uint32 u; std::memcpy(&u, &v, 4); return u; };
                std::fprintf(f, " type=%d model=%d pos=%08x,%08x,%08x/%.3f,%.3f,%.3f ipl=%d sector=%d,%d static=%d big=%d rw=%d lod=%d", (int)e->GetType(), (int)e->m_nModelIndex, bits(p.x), bits(p.y), bits(p.z), p.x, p.y, p.z,
                    (int)e->GetIplIndex(), CWorld::GetSectorX(p.x), CWorld::GetSectorY(p.y), (int)e->m_bIsStatic, (int)e->m_bIsBIGBuilding, e->GetRwObject() ? 1 : 0, e->GetLod() ? (int)e->GetLod()->m_nModelIndex : -1);
            }
            std::fputc('\n', f);
        }
    };
    dump("1", &gMatrixList.m_head, &gMatrixList.m_tail);
    dump("2", &gMatrixList.m_allocatedListHead, &gMatrixList.m_allocatedListTail);
    std::fflush(f);
}
static void BootLog79VisWatch();
void BootLog79Frame() {
    BootLog79VisWatch();
    BootLog79World();
    BootLog79Links();
    if (!Mr79MxAll()) return;
    BootLog79(-1, "MS", "free=%d list1=%d list2=%d", gMatrixList.GetNumFree(), gMatrixList.GetNumUsed1(), gMatrixList.GetNumUsed2());
}
bool Mr79Want(int id) {
    if (!Mr79On()) return false;
    for (const int m : Mr79Models()) if (m == id) return true;
    return false;
}
int Mr79IdOf(const void* mi) {
    if (!mi || !Mr79On()) return -1;
    for (const int m : Mr79Models()) if ((const void*)CModelInfo::GetModelInfo(m) == mi) return m;
    return -1;
}
bool Mr79Rlu() {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    return g_recording && Mr79File() && Boot34In("NOTSA_BOOTLOG_MR79_RLU", "0-0", ranges, init);
}
void BootLog79(int id, const char* tag, const char* fmt, ...) {
    FILE* f = Mr79File(); if (!f) return;
    std::fprintf(f, "%s rec=%d fc=%u timeInMS=%u rc=%llu model=%d ", tag, LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned)CTimer::GetTimeInMS(), (unsigned long long)RandCount(), id);
    va_list ap; va_start(ap, fmt); std::vfprintf(f, fmt, ap); va_end(ap);
    if (std::strcmp(tag, "L") != 0) { char st[200]; Sh12Stack(st, sizeof st, 1); std::fprintf(f, " callers=%s", st); }
    std::fputc('\n', f); std::fflush(f);
}
void BootLog79VisSet(CEntity* e, const char* site, int before, const char* fmt, ...) {
    if (!e || !Mr79File()) return;
    bool want = false; for (const int m : Mr79Models()) if (m == (int)e->m_nModelIndex) { want = true; break; }
    if (!want) return;
    FILE* f = Mr79File();
    std::fprintf(f, "Z rec=%d fc=%u timeInMS=%u model=%d site=%s ent=%p type=%d ipl=%d visible=%d>%d ", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned)CTimer::GetTimeInMS(), (int)e->m_nModelIndex, site,
        (const void*)e, (int)e->GetType(), (int)e->GetIplIndex(), before, e->GetIsVisible() ? 1 : 0);
    va_list ap; va_start(ap, fmt); std::vfprintf(f, fmt, ap); va_end(ap);
    char st[200]; Sh12Stack(st, sizeof st, 1); std::fprintf(f, " callers=%s\n", st); std::fflush(f);
}
static void BootLog79VisWatch() { // _VISWATCH=1: Y row whenever m_bIsVisible of a building / dummy / object of a wanted model differs from the last frame (first sighting too), boot included
    static const bool on = [] { const char* e = std::getenv("NOTSA_BOOTLOG_MR79_VISWATCH"); return e && *e == '1'; }();
    if (!on) return;
    FILE* f = Mr79File(); if (!f) return;
    static std::map<const void*, int> last;
    const auto check = [&](const char* kind, int slot, CEntity* e) {
        bool want = false; for (const int m : Mr79Models()) if (m == (int)e->m_nModelIndex) { want = true; break; }
        if (!want) return;
        const int v = e->GetIsVisible() ? 1 : 0;
        const auto it = last.find(e);
        if (it != last.end() && it->second == v) return;
        const auto& p = e->GetPosition();
        std::fprintf(f, "Y rec=%d fc=%u timeInMS=%u model=%d kind=%s slot=%d ent=%p pos=%.3f,%.3f,%.3f ipl=%d visible=%d>%d usesCol=%d\n", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned)CTimer::GetTimeInMS(),
            (int)e->m_nModelIndex, kind, slot, (const void*)e, p.x, p.y, p.z, (int)e->GetIplIndex(), it == last.end() ? -1 : it->second, v, (int)e->m_bUsesCollision);
        last[e] = v;
    };
    { auto pool = GetBuildingPool(); for (int32 i = 0; i < (int32)pool->GetSize(); i++) if (auto e = pool->GetAt(i)) check("bld", i, e); }
    { auto pool = GetDummyPool(); for (int32 i = 0; i < (int32)pool->GetSize(); i++) if (auto e = pool->GetAt(i)) check("dum", i, e); }
    { auto pool = GetObjectPool(); for (int32 i = 0; i < (int32)pool->GetSize(); i++) if (auto e = pool->GetAt(i)) check("obj", i, e); }
    std::fflush(f);
}
void BootLog79Vis(CEntity* e, const char* site, int sx, int sy, int vis, float dist, bool req, int stBefore) {
    if (!e || !Mr79File()) return;
    const int model = (int)e->m_nModelIndex;
    CBaseModelInfo* mi = CModelInfo::GetModelInfo(model);
    CEntity* lod = e->GetLod();
    BootLog79(model, "E", "site=%s sector=%d,%d ent=%p type=%d vis=%d dist=%08x/%.9g req=%d state=%d>%d visible=%d onScreen=%d occluded=%d rw=%d lod=%d:%d:%d lodChildren=%d drawDist=%08x/%.9g lodMult=%08x alpha=%d",
        site, sx, sy, (const void*)e, (int)e->GetType(), vis, std::bit_cast<uint32_t>(dist), (double)dist, req ? 1 : 0, stBefore, (int)CStreaming::GetInfo(model).m_LoadState,
        e->GetIsVisible() ? 1 : 0, e->GetIsOnScreen() ? 1 : 0, e->IsEntityOccluded() ? 1 : 0, e->GetRwObject() ? 1 : 0,
        lod ? (int)lod->m_nModelIndex : -1, lod ? (int)lod->GetNumLodChildren() : -1, lod ? (lod->HasLodChildrenRendered() ? 1 : 0) : -1, (int)e->GetNumLodChildren(),
        mi ? std::bit_cast<uint32_t>(mi->m_fDrawDistance) : 0u, mi ? (double)mi->m_fDrawDistance : -1.0, std::bit_cast<uint32_t>(TheCamera.m_fLODDistMultiplier), mi ? (int)mi->m_nAlpha : -1);
}
// BOOTLOG82 (log only, off by default). See statehash.h.
static FILE* Tm82File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_TM82", f, init); }
bool Tm82Want() { static std::vector<std::pair<int, int>> ranges; static bool init = false; return g_recording && Tm82File() && Boot34In("NOTSA_BOOTLOG_TM82_REC", "0-0", ranges, init); }
void BootLog82(const char* fmt, ...) {
    FILE* f = Tm82File(); if (!f) return;
    std::fprintf(f, "T rec=%d fc=%u rc=%llu ", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount());
    va_list ap; va_start(ap, fmt); std::vfprintf(f, fmt, ap); va_end(ap);
    char st[200]; Sh12Stack(st, sizeof st, 1); std::fprintf(f, " callers=%s\n", st); std::fflush(f);
}
// BOOTLOG86 (log only, off by default). See statehash.h.
static FILE* Ct86File() { static FILE* f = nullptr; static bool init = false; const char* c = std::getenv("NOTSA_BOOTLOG_CT86"); if (!(c && *c)) return CamStrFile(); return Boot8File("NOTSA_BOOTLOG_CT86", f, init); }
bool Ct86Want() { static std::vector<std::pair<int, int>> ranges; static bool init = false; const char* c = std::getenv("NOTSA_BOOTLOG_CT86"); const bool own = c && *c; return g_recording && Ct86File() && Boot34In(own ? "NOTSA_BOOTLOG_CT86_REC" : "NOTSA_BOOTLOG_CAMSTR_REC", own ? "0-0" : "9499-9506", ranges, init); }
void BootLog86(const char* tag, const char* fmt, ...) {
    FILE* f = Ct86File(); if (!f) return;
    std::fprintf(f, "%s rec=%d fc=%u rc=%llu ", tag, LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount());
    va_list ap; va_start(ap, fmt); std::vfprintf(f, fmt, ap); va_end(ap);
    char st[200]; Sh12Stack(st, sizeof st, 1); std::fprintf(f, " callers=%s\n", st); std::fflush(f);
}
// BOOTLOG81 (log only, off by default). See statehash.h.
static FILE* Ev81File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_EV81", f, init); }
bool Ev81Want(const CPed* p) {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    static const std::pair<int, int> slots = [] { const char* e = std::getenv("NOTSA_BOOTLOG_EV81_SLOTS"); int lo = -1, hi = 1 << 20; if (e && *e) { lo = hi = std::atoi(e); if (const char* d = std::strchr(e, '-')) hi = std::atoi(d + 1); } return std::make_pair(lo, hi); }();
    if (!p || !g_recording || !Ev81File() || !Boot34In("NOTSA_BOOTLOG_EV81_REC", "0-0", ranges, init)) return false;
    const int s = Ch69Slot(p);
    return s >= slots.first && s <= slots.second;
}
void BootLog81(const CPed* p, const char* tag, const char* fmt, ...) {
    FILE* f = Ev81File(); if (!f || !p) return;
    const auto& pos = p->GetPosition();
    std::fprintf(f, "%s rec=%d fc=%u timeInMS=%u rc=%llu slot=%d model=%d pos=%.3f,%.3f,%.3f ", tag, LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned)CTimer::GetTimeInMS(), (unsigned long long)RandCount(), Ch69Slot(p), (int)p->m_nModelIndex, pos.x, pos.y, pos.z);
    va_list ap; va_start(ap, fmt); std::vfprintf(f, fmt, ap); va_end(ap);
    if (tag[0] == 'A' || tag[0] == 'T') { char st[200]; Sh12Stack(st, sizeof st, 1); std::fprintf(f, " callers=%s", st); }
    std::fputc('\n', f); std::fflush(f);
}
// BOOTLOG92 (log only, off by default). See statehash.h.
static FILE* Los92File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_LOS92", f, init); }
static const CPed* g_los92Ped = nullptr;
static int g_los92Busy = 0;
Los92Scope::Los92Scope(const CPed* p) : prev(g_los92Ped) { g_los92Ped = p; }
Los92Scope::~Los92Scope() { g_los92Ped = prev; }
Los92Busy::Los92Busy() { g_los92Busy++; }
Los92Busy::~Los92Busy() { g_los92Busy--; }
static int Los92PedSlot() { return g_los92Ped ? Ch69Slot(g_los92Ped) : -1; }
bool Los92Want(const float* o, const float* t) {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    static const std::pair<int, int> slots = [] { const char* e = std::getenv("NOTSA_BOOTLOG_LOS92_SLOTS"); int lo = 27, hi = 27; if (e && *e) { lo = hi = std::atoi(e); if (const char* d = std::strchr(e, '-')) hi = std::atoi(d + 1); } return std::make_pair(lo, hi); }();
    if (g_los92Busy || !g_recording || !Los92File() || !Boot34In("NOTSA_BOOTLOG_LOS92_REC", "0-0", ranges, init)) return false;
    for (int i = 0; i < 3; i++) if (std::isnan(o[i]) || std::isnan(t[i])) return true;
    const int s = Los92PedSlot();
    return s >= 0 && s >= slots.first && s <= slots.second;
}
void BootLog92(const float* o, const float* t, const char* flags, int sox, int soy, int stx, int sty, bool result) {
    FILE* f = Los92File(); if (!f) return;
    std::fprintf(f, "L rec=%d fc=%u rc=%llu ped=%d", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), Los92PedSlot());
    if (g_los92Ped) std::fprintf(f, " model=%d", (int)g_los92Ped->m_nModelIndex);
    std::fprintf(f, " from=%08x,%08x,%08x/%.9g,%.9g,%.9g to=%08x,%08x,%08x/%.9g,%.9g,%.9g sec=%d,%d>%d,%d flags=%s res=%d",
        std::bit_cast<uint32_t>(o[0]), std::bit_cast<uint32_t>(o[1]), std::bit_cast<uint32_t>(o[2]), (double)o[0], (double)o[1], (double)o[2],
        std::bit_cast<uint32_t>(t[0]), std::bit_cast<uint32_t>(t[1]), std::bit_cast<uint32_t>(t[2]), (double)t[0], (double)t[1], (double)t[2],
        sox, soy, stx, sty, flags, result ? 1 : 0);
    char st[200]; Sh12Stack(st, sizeof st, 1); std::fprintf(f, " callers=%s\n", st); std::fflush(f);
}
// BOOTLOG96 (log only, off by default). See statehash.h.
static FILE* Ik96File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_IK96", f, init); }
bool Ik96Want(const CPed* p) {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    static const std::pair<int, int> slots = [] { const char* e = std::getenv("NOTSA_BOOTLOG_IK96_SLOTS"); int lo = -1, hi = 1 << 20; if (e && *e) { lo = hi = std::atoi(e); if (const char* d = std::strchr(e, '-')) hi = std::atoi(d + 1); } return std::make_pair(lo, hi); }();
    if (!p || !g_recording || !Ik96File() || !Boot34In("NOTSA_BOOTLOG_IK96_REC", "0-0", ranges, init)) return false;
    const int s = Ch69Slot(p);
    return s >= slots.first && s <= slots.second;
}
void BootLog96(const CPed* p, const char* tag, const char* fmt, ...) {
    FILE* f = Ik96File(); if (!f || !p) return;
    const CPedIK& ik = p->m_pedIK;
    std::fprintf(f, "%s rec=%d fc=%u slot=%d model=%d offscreen=%d updMat=%d torso=%08x,%08x flags=%x", tag, LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), Ch69Slot(p), (int)p->m_nModelIndex,
        (int)p->m_bOffscreen, (int)p->bUpdateMatricesRequired, std::bit_cast<uint32_t>(ik.m_TorsoOrient.m_fYaw), std::bit_cast<uint32_t>(ik.m_TorsoOrient.m_fPitch), (unsigned)ik.m_nFlags);
    const auto q = [&](const char* name, int node) {
        const AnimBlendFrameData* b = p->m_apBones[node];
        if (!b || !b->KeyFrame) { std::fprintf(f, " %s=-", name); return; }
        const RtQuat& r = b->KeyFrame->q;
        std::fprintf(f, " %s=%08x,%08x,%08x,%08x", name, std::bit_cast<uint32_t>(r.imag.x), std::bit_cast<uint32_t>(r.imag.y), std::bit_cast<uint32_t>(r.imag.z), std::bit_cast<uint32_t>(r.real));
    };
    q("spine1", PED_NODE_UPPER_TORSO); q("neck", PED_NODE_NECK); q("head", PED_NODE_HEAD);
    if (*fmt) { std::fputc(' ', f); va_list ap; va_start(ap, fmt); std::vfprintf(f, fmt, ap); va_end(ap); }
    if ((tag[1] == '<' && (tag[0] == 'G' || tag[0] == 'R' || tag[0] == 'A')) || (tag[0] == 'U' && tag[1] == 0)) { char st[200]; Sh12Stack(st, sizeof st, 1); std::fprintf(f, " callers=%s", st); }
    std::fputc('\n', f); std::fflush(f);
}
// BOOTLOG97 (log only, off by default). See statehash.h.
static FILE* Tp97File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_TP97", f, init); }
static bool Tp97Rows() {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    static bool everRecorded = false;
    static const bool boot = [] { const char* e = std::getenv("NOTSA_BOOTLOG_TP97_BOOT"); return e && *e == '1'; }();
    if (g_recording) everRecorded = true;
    else if (boot && !everRecorded) return Tp97File() != nullptr; // rows rec=-1
    return g_recording && Tp97File() && Boot34In("NOTSA_BOOTLOG_TP97_REC", "0-0", ranges, init);
}
static bool Tp97Callers() { static std::vector<std::pair<int, int>> ranges; static bool init = false; return g_recording && Boot34In("NOTSA_BOOTLOG_TP97_CALLERS", "999999999-999999999", ranges, init); }
static int Tp97Slot(const void* t) {
    if (!t) return -1;
    const auto idx = GetTaskPool()->GetIndex(static_cast<const CTask*>(t));
    return (idx >= 0 && idx < (decltype(idx))GetTaskPool()->GetSize()) ? (int)idx : -2; // -2 = not a pool pointer
}
static void Tp97Tail(FILE* f, bool callers) {
    if (callers) { char st[200]; Sh12Stack(st, sizeof st, 1); std::fprintf(f, " callers=%s", st); }
    std::fputc('\n', f); std::fflush(f);
}
void BootLog97New(const void* task, size_t size) {
    if (!task || !Tp97Rows()) return;
    FILE* f = Tp97File();
    std::fprintf(f, "n %d %u %d %zu", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), Tp97Slot(task), size);
    Tp97Tail(f, Tp97Callers());
}
void BootLog97Del(const void* task) {
    if (!task || !Tp97Rows()) return;
    FILE* f = Tp97File();
    std::fprintf(f, "d %d %u %d", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), Tp97Slot(task));
    Tp97Tail(f, Tp97Callers());
}
static void BootLog97Frame() {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    if (!g_recording || !Tp97File() || !Boot34In("NOTSA_BOOTLOG_TP97_SNAP", "999999999-999999999", ranges, init)) return;
    FILE* f = Tp97File(); auto pool = GetTaskPool();
    for (int32 i = 0; i < (int32)pool->GetSize(); i++)
        if (CTask* t = pool->GetAt(i)) std::fprintf(f, "s %d %u %d %d\n", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (int)i, (int)t->GetTaskType());
    std::fflush(f);
}
bool Tp97MonWant() { static std::vector<std::pair<int, int>> ranges; static bool init = false; return g_recording && Tp97File() && Boot34In("NOTSA_BOOTLOG_TP97_MON", "999999999-999999999", ranges, init); }
void BootLog97Mon(const CPed* ped, const void* self, int groupId, const void* groupMain, int groupMainType, const void* stored, int storedId, int differ) {
    FILE* f = Tp97File(); if (!f) return;
    const int ss = Tp97Slot(stored);
    int alloc = -1, nowType = -1;
    if (ss >= 0) { alloc = GetTaskPool()->IsFreeSlotAtIndex(ss) ? 0 : 1; if (alloc) nowType = (int)GetTaskPool()->GetAt(ss)->GetTaskType(); }
    std::fprintf(f, "T %d %u ped=%d self=%d group=%d groupMain=%d/%d stored=%d alloc=%d nowType=%d storedId=%d differ=%d\n", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(),
        ped ? (int)GetPedPool()->GetIndex(ped) : -1, Tp97Slot(self), groupId, Tp97Slot(groupMain), groupMainType, ss, alloc, nowType, storedId, differ);
    std::fflush(f);
}
// BOOTLOG95 (log only, off by default). See statehash.h.
static FILE* Wnt95File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_WNT95", f, init); }
bool Wnt95Want() {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    return g_recording && Wnt95File() && Boot34In("NOTSA_BOOTLOG_WNT95_REC", "0-0", ranges, init);
}
void BootLog95(const CWanted* w, int entered, int countryside, int noDecay, int chaosBefore, unsigned lastBefore, int wantedBefore) {
    FILE* f = Wnt95File(); if (!f || !w) return;
    const CVector pc = FindPlayerCoors();
    CVehicle* pv = FindPlayerVehicle();
    const auto dist = [&](const CVector& a) { const float dx = pc.x - a.x, dy = pc.y - a.y, dz = pc.z - a.z; return (float)std::sqrt(((x87d)dz * dz + (x87d)dy * dy) + (x87d)dx * dx); };
    int presence = 0;
    char rows[4096]; int n = 0; rows[0] = 0;
    auto pedPool = GetPedPool();
    for (auto i = pedPool->GetSize(); i; i--) {
        CPed* p = pedPool->GetAt(i - 1); if (!p) continue;
        const float d = dist(p->GetPosition());
        const bool cop = p->m_nPedType == PED_TYPE_COP, alive = p->IsAlive(), counted = cop && alive && d < 18.0f;
        if (counted) presence++;
        if ((cop || d < 25.0f) && n < (int)sizeof rows - 200)
            n += std::snprintf(rows + n, sizeof rows - n, "P slot=%d model=%d pedType=%d alive=%d dist=%08x/%.9g counted=%d\n", (int)(i - 1), (int)p->m_nModelIndex, (int)p->m_nPedType, alive ? 1 : 0, std::bit_cast<uint32_t>(d), (double)d, counted ? 1 : 0);
    }
    auto vehPool = GetVehiclePool();
    for (auto i = vehPool->GetSize(); i; i--) {
        CVehicle* v = vehPool->GetAt(i - 1); if (!v) continue;
        const float d = dist(v->GetPosition());
        const bool law = v->vehicleFlags.bIsLawEnforcer || v->m_nModelIndex == MODEL_POLMAV;
        const int st = (int)v->GetStatus();
        const bool counted = law && v != pv && st != STATUS_ABANDONED && st != STATUS_WRECKED && d < 18.0f;
        if (counted) presence++;
        if ((law || d < 25.0f) && n < (int)sizeof rows - 200)
            n += std::snprintf(rows + n, sizeof rows - n, "V slot=%d model=%d law=%d status=%d player=%d dist=%08x/%.9g counted=%d\n", (int)(i - 1), (int)v->m_nModelIndex, v->vehicleFlags.bIsLawEnforcer ? 1 : 0, st, v == pv ? 1 : 0, std::bit_cast<uint32_t>(d), (double)d, counted ? 1 : 0);
    }
    std::fprintf(f, "W rec=%d fc=%u timeInMS=%u rc=%llu entered=%d last=%u>%u wanted=%d>%d chaos=%d>%d region=%d countryside=%d canSeeOut=%d area=%d pveh=%d",
        LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned)CTimer::GetTimeInMS(), (unsigned long long)RandCount(), entered, lastBefore, (unsigned)w->m_LastTimeWantedDecreased,
        wantedBefore, (int)w->m_WantedLevel, chaosBefore, (int)w->m_ChaosLevel, (int)CWeather::WeatherRegion, countryside, CGame::CanSeeOutSideFromCurrArea() ? 1 : 0, (int)CGame::currArea, pv ? (int)pv->m_nModelIndex : -1);
    if (pv) std::fprintf(f, "(law=%d heli=%d plane=%d)", pv->IsLawEnforcementVehicle() ? 1 : 0, pv->IsSubHeli() ? 1 : 0, pv->IsSubPlane() ? 1 : 0);
    std::fprintf(f, " noDecay=%d presence=%d pc=%08x,%08x,%08x/%.9g,%.9g,%.9g\n%s", noDecay, presence,
        std::bit_cast<uint32_t>(pc.x), std::bit_cast<uint32_t>(pc.y), std::bit_cast<uint32_t>(pc.z), (double)pc.x, (double)pc.y, (double)pc.z, rows);
    std::fflush(f);
}
// BOOTLOG98 (log only, off by default). See statehash.h.
static FILE* Cr98File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_CR98", f, init); }
bool Cr98Want() { static std::vector<std::pair<int, int>> ranges; static bool init = false; return g_recording && Cr98File() && Boot34In("NOTSA_BOOTLOG_CR98_REC", "0-0", ranges, init); }
static bool g_cr98 = false;
Cr98Scope::Cr98Scope(bool on) : prev(g_cr98) { if (on) g_cr98 = true; }
Cr98Scope::~Cr98Scope() { g_cr98 = prev; }
bool Cr98LosWant() { return g_cr98 && !g_los92Busy && Cr98File(); }
void BootLog98(const char* tag, const char* fmt, ...) {
    FILE* f = Cr98File(); if (!f) return;
    std::fprintf(f, "%s rec=%d fc=%u ", tag, LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter());
    va_list ap; va_start(ap, fmt); std::vfprintf(f, fmt, ap); va_end(ap);
    std::fputc('\n', f); std::fflush(f);
}
void BootLog98Los(const float* o, const float* t, int sox, int soy, int stx, int sty, bool result) {
    BootLog98("L", "from=%08x,%08x,%08x/%.9g,%.9g,%.9g to=%08x,%08x,%08x/%.9g,%.9g,%.9g sec=%d,%d>%d,%d res=%d",
        std::bit_cast<uint32_t>(o[0]), std::bit_cast<uint32_t>(o[1]), std::bit_cast<uint32_t>(o[2]), (double)o[0], (double)o[1], (double)o[2],
        std::bit_cast<uint32_t>(t[0]), std::bit_cast<uint32_t>(t[1]), std::bit_cast<uint32_t>(t[2]), (double)t[0], (double)t[1], (double)t[2], sox, soy, stx, sty, result ? 1 : 0);
}
// BOOTLOG78 (log only, off by default). See statehash.h.
static FILE* Ik78File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_IKT78", f, init); }
static const CPed* g_ik78Ped = nullptr;
const CPed* Ik78Ped() { return g_ik78Ped; }
Ik78Scope::Ik78Scope(const CPed* p) : prev(g_ik78Ped) { g_ik78Ped = p; }
Ik78Scope::~Ik78Scope() { g_ik78Ped = prev; }
bool Ik78Want(const CPed* p) {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    static const std::pair<int, int> slots = [] { const char* e = std::getenv("NOTSA_BOOTLOG_IKT78_SLOTS"); int lo = 14, hi = 22; if (e && *e) { lo = hi = std::atoi(e); if (const char* d = std::strchr(e, '-')) hi = std::atoi(d + 1); } return std::make_pair(lo, hi); }();
    if (!p || !g_recording || !Ik78File() || !Boot34In("NOTSA_BOOTLOG_IKT78_REC", "0-0", ranges, init)) return false;
    const int s = Ch69Slot(p);
    return s >= slots.first && s <= slots.second;
}
void BootLog78(const CPed* p, const char* tag, const char* fmt, ...) {
    FILE* f = Ik78File(); if (!f || !p) return;
    std::fprintf(f, "%s rec=%d fc=%u timeInMS=%u rc=%llu slot=%d model=%d ", tag, LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned)CTimer::GetTimeInMS(), (unsigned long long)RandCount(), Ch69Slot(p), (int)p->m_nModelIndex);
    va_list ap; va_start(ap, fmt); std::vfprintf(f, fmt, ap); va_end(ap);
    if (std::strcmp(tag, "P") != 0) { char st[200]; Sh12Stack(st, sizeof st, 1); std::fprintf(f, " callers=%s", st); }
    std::fputc('\n', f); std::fflush(f);
}
// BOOTLOG70 (log only, off by default). See statehash.h.
static FILE* Los70File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_LOS70", f, init); }
static bool g_los70 = false;
bool Los70On() { return g_los70; }
Los70Scope::Los70Scope(const CPed* a, const CPed* b, const CVector& origin, const CVector& target) : prev(g_los70) {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    static const int sa = [] { const char* e = std::getenv("NOTSA_BOOTLOG_LOS70_A"); return e && *e ? std::atoi(e) : 15; }();
    static const int sb = [] { const char* e = std::getenv("NOTSA_BOOTLOG_LOS70_B"); return e && *e ? std::atoi(e) : 9; }();
    if (!a || !b || !g_recording || !Los70File() || !Boot34In("NOTSA_BOOTLOG_LOS70_REC", "0-0", ranges, init)) return;
    const int ia = Ch69Slot(a), ib = Ch69Slot(b);
    if ((sa >= 0 && ia != sa) || (sb >= 0 && ib != sb)) return;
    g_los70 = true;
    FILE* f = Los70File();
    std::fprintf(f, "H rec=%d fc=%u a=%d b=%d", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), ia, ib); Boot30V(f, "origin", origin); Boot30V(f, "target", target);
    std::fprintf(f, "\n"); std::fflush(f);
}
Los70Scope::~Los70Scope() { g_los70 = prev; }
void BootLog70Ent(const CEntity* e, const char* res) {
    if (!g_los70 || !e) return;
    FILE* f = Los70File();
    auto* ee = const_cast<CEntity*>(e);
    const char* kind = "other"; int slot = -1;
    if (e->GetIsTypeBuilding()) { kind = "building"; slot = (int)GetBuildingPool()->GetIndex(static_cast<CBuilding*>(ee)); }
    else if (e->GetIsTypeObject()) { kind = "object"; slot = (int)GetObjectPool()->GetIndex(static_cast<CObject*>(ee)); }
    else if (e->GetIsTypeDummy()) { kind = "dummy"; }
    std::fprintf(f, "E %s %s type=%d slot=%d model=%d usesCol=%d", res, kind, (int)e->GetType(), slot, (int)e->m_nModelIndex, e->GetUsesCollision() ? 1 : 0);
    Boot30V(f, "pos", e->GetPosition());
    if (res[0] == 'h' || res[0] == 'm') { // TestLineOfSight already read GetMatrix (no allocation here)
        const CMatrix& m = ee->GetMatrix();
        Boot30V(f, "right", m.GetRight()); Boot30V(f, "fwd", m.GetForward()); Boot30V(f, "up", m.GetUp());
        if (const CColModel* cm = ee->GetColModel()) {
            const auto& bb = cm->m_boundBox;
            Boot30V(f, "bbMin", bb.m_vecMin); Boot30V(f, "bbMax", bb.m_vecMax);
            if (cm->m_pColData) std::fprintf(f, " spheres=%d boxes=%d tris=%d", (int)cm->m_pColData->m_nNumSpheres, (int)cm->m_pColData->m_nNumBoxes, (int)cm->m_pColData->m_nNumTriangles);
        }
    }
    std::fprintf(f, "\n"); std::fflush(f);
}
void BootLog70Elem(char kind, int i, int surface, const CVector& s, const CVector& e) {
    if (!g_los70) return;
    FILE* f = Los70File();
    std::fprintf(f, "X %c i=%d surface=%d", kind, i, surface); Boot30V(f, "osStart", s); Boot30V(f, "osEnd", e);
    std::fprintf(f, "\n"); std::fflush(f);
}
// BOOTLOG69 (log only, off by default). See statehash.h.
static FILE* Ch69File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_CHAT69", f, init); }
int Ch69Slot(const CPed* p) { auto* pool = GetPedPool(); return p && pool ? (int)pool->GetIndex(const_cast<CPed*>(p)) : -1; }
bool Ch69Want(const CPed* p) {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    static const int slot = [] { const char* e = std::getenv("NOTSA_BOOTLOG_CHAT69_SLOT"); return e && *e ? std::atoi(e) : -1; }();
    if (!p || !g_recording || !Ch69File() || !Boot34In("NOTSA_BOOTLOG_CHAT69_REC", "0-0", ranges, init)) return false;
    return slot < 0 || Ch69Slot(p) == slot;
}
void BootLog69(const CPed* p, const char* tag, const char* fmt, ...) {
    FILE* f = Ch69File(); if (!f || !p) return;
    std::fprintf(f, "%s rec=%d fc=%u timeInMS=%u rc=%llu slot=%d model=%d ", tag, LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned)CTimer::GetTimeInMS(), (unsigned long long)RandCount(), Ch69Slot(p), (int)p->m_nModelIndex);
    va_list ap; va_start(ap, fmt); std::vfprintf(f, fmt, ap); va_end(ap);
    std::fputc('\n', f); std::fflush(f);
}
// BOOTLOG66 (log only, off by default). See statehash.h.
static FILE* Mp66File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_MP66", f, init); }
void BootLog66Mp(const CPed* p, const char* tag, float dist) {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    static const int slot = [] { const char* e = std::getenv("NOTSA_BOOTLOG_MP66_SLOT"); return e && *e ? std::atoi(e) : 8; }();
    if (!p || !g_recording || !Mp66File() || !Boot34In("NOTSA_BOOTLOG_MP66_REC", "0-0", ranges, init)) return;
    auto* pool = GetPedPool();
    if (!pool || (int)pool->GetIndex(const_cast<CPed*>(p)) != slot) return;
    auto* ped = const_cast<CPed*>(p);
    FILE* f = Mp66File();
    std::fprintf(f, "%s rec=%d fc=%u timeInMS=%u model=%d", tag, LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned)CTimer::GetTimeInMS(), (int)p->m_nModelIndex);
    if (tag[0] == 'E') {
        std::fprintf(f, " player=%d inVeh=%d attached=%d fadeOut=%d pedState=%d deathTime=%u\n", ped->IsPlayer() ? 1 : 0, (int)p->bInVehicle, p->m_pAttachedTo ? 1 : 0, (int)p->bFadeOut, (int)p->m_nPedState, (unsigned)p->m_nDeathTimeMS);
        std::fflush(f); return;
    }
    Boot30F(f, "dist", dist);
    std::fprintf(f, " onScreen=%d", ped->GetIsOnScreen() ? 1 : 0);
    Boot30V(f, "boundCentre", ped->GetBoundCentre()); Boot30F(f, "boundRadius", ped->GetBoundRadius());
    std::fprintf(f, " timeTill=%u cullExtraFar=%d", (unsigned)p->m_nTimeTillWeNeedThisPed, (int)p->bCullExtraFarAway);
    Boot30F(f, "creationMult", (float)CPopulation::PedCreationDistMultiplier()); Boot30F(f, "camGenMult", TheCamera.m_fGenerationDistMultiplier); Boot30F(f, "removalMult", p->m_fRemovalDistMultiplier);
    const uint32_t* mi = reinterpret_cast<const uint32_t*>(&TheCamera.m_mMatInverse);
    std::fprintf(f, " matInv=");
    for (int i = 0; i < 16; i++) std::fprintf(f, "%s%08x", i ? "," : "", mi[i]);
    std::fprintf(f, "\n"); std::fflush(f);
}
// BOOTLOG65 (log only, off by default). See statehash.h.
static FILE* Sl65File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_SL65", f, init); }
void BootLog65Sl(int idx, const char* which, const CEntity* e, const CVector& target, const CVector& bulbPos, const CVector& dir, double rotX, float rotZ, const CVector& fwdRotX, const CVector& upRotX) {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    if (!e || !g_recording || !Sl65File() || !Boot34In("NOTSA_BOOTLOG_SL65_REC", "0-0", ranges, init)) return;
    FILE* f = Sl65File();
    std::fprintf(f, "L rec=%d fc=%u sl=%d %s", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), idx, which); Say48Ent(f, "ent", e);
    Boot30V(f, "target", target); Boot30V(f, "bulbPos", bulbPos); Boot30V(f, "dir", dir);
    std::fprintf(f, " rotX=%016llx/%.17g rotXf=%08x", (unsigned long long)std::bit_cast<uint64_t>(rotX), rotX, std::bit_cast<uint32_t>((float)rotX)); Boot30F(f, "rotZ", rotZ);
    Boot30V(f, "fwdRotX", fwdRotX); Boot30V(f, "upRotX", upRotX);
    CMatrix& m = *const_cast<CEntity*>(e)->m_matrix;
    Boot30V(f, "right", m.GetRight()); Boot30V(f, "fwd", m.GetForward()); Boot30V(f, "up", m.GetUp()); Boot30V(f, "pos", m.GetPosition());
    std::fprintf(f, "\n"); std::fflush(f);
}
// BOOTLOG64 (log only, off by default). See statehash.h.
static FILE* Tm64File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_TM64", f, init); }
void BootLog64Tm(const CPed* p, const char* ev) {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    static const int slot = [] { const char* e = std::getenv("NOTSA_BOOTLOG_TM64_SLOT"); return e && *e ? std::atoi(e) : 20; }();
    if (!p || !g_recording || !Tm64File() || !Boot34In("NOTSA_BOOTLOG_TM64_REC", "0-0", ranges, init)) return;
    auto* pool = GetPedPool();
    if (!pool || (int)pool->GetIndex(const_cast<CPed*>(p)) != slot) return;
    FILE* f = Tm64File();
    char st[200]; Sh12Stack(st, sizeof st, 1);
    std::fprintf(f, "T rec=%d fc=%u %s model=%d mstate=%d", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), ev, (int)p->m_nModelIndex, (int)p->m_nMoveState);
    Boot30V(f, "pos", p->GetPosition());
    if (p->GetIntelligence()) {
        const CTaskManager& tm = p->GetTaskManager();
        const auto chain = [f](const char* k, int i, CTask* t) {
            if (!t) return;
            std::fprintf(f, " %s%d=", k, i);
            for (int d = 0; t && d < 12; d++, t = t->GetSubTask()) std::fprintf(f, "%s%d", d ? ">" : "", (int)t->GetTaskType());
        };
        for (int i = 0; i < TASK_PRIMARY_MAX; i++) chain("p", i, tm.m_aPrimaryTasks[i]);
        for (int i = 0; i < TASK_SECONDARY_MAX; i++) chain("s", i, tm.m_aSecondaryTasks[i]);
    }
    std::fprintf(f, " callers=%s\n", st); std::fflush(f);
}
// BOOTLOG63 (log only, off by default). See statehash.h.
static FILE* PedCol63File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_PEDCOL63", f, init); }
void BootLog63PedCol(const void* clumpV, const void* colModelV, const void* hierarchyV) {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    static const int model = [] { const char* e = std::getenv("NOTSA_BOOTLOG_PEDCOL63_MODEL"); return e && *e ? std::atoi(e) : 108; }();
    if (!clumpV || !colModelV || !g_recording || !PedCol63File() || !Boot34In("NOTSA_BOOTLOG_PEDCOL63_REC", "0-0", ranges, init)) return;
    auto* const clump = (RpClump*)clumpV; auto* const cm = (const CColModel*)colModelV; auto* const h = (RpHAnimHierarchy*)hierarchyV;
    CPed* ped = nullptr;
    auto* pool = GetPedPool();
    for (int i = 0; pool && i < pool->GetSize(); i++) { if (auto* q = pool->GetAt(i); q && (const void*)q->GetRwObject() == clumpV) { ped = q; break; } }
    if (!ped || (int)ped->m_nModelIndex != model) return;
    FILE* f = PedCol63File();
    char st[200]; Sh12Stack(st, sizeof st, 1);
    std::fprintf(f, "C rec=%d fc=%u", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter()); Say48Ent(f, "ped", ped);
    std::fprintf(f, " usesCol=%d", ped->GetUsesCollision() ? 1 : 0); Say48Ent(f, "attachedTo", ped->m_pAttachedTo);
    Boot30V(f, "pedPos", ped->GetPosition());
    if (RwFrame* fr = RpClumpGetFrame(clump)) Boot30V(f, "clumpPos", *(const CVector*)&RwFrameGetMatrix(fr)->pos);
    if (h) {
        const int idx = RpHAnimIDGetIndex(h, 3);
        std::fprintf(f, " bone3idx=%d", idx);
        if (idx >= 0) Boot30V(f, "bone3Pos", *(const CVector*)&RpHAnimHierarchyGetMatrixArray(h)[idx].pos);
        Boot30V(f, "mat3Pos", *(const CVector*)&RpHAnimHierarchyGetMatrixArray(h)[3].pos);
    }
    if (cm->m_pColData) {
        for (int i = 0; i < (int)cm->m_pColData->m_nNumSpheres; i++) {
            const auto& s = cm->m_pColData->m_pSpheres[i];
            char n[8]; std::snprintf(n, sizeof n, "s%d", i); Boot30V(f, n, s.m_vecCenter); std::snprintf(n, sizeof n, "r%d", i); Boot30F(f, n, s.m_fRadius);
        }
    }
    std::fprintf(f, " callers=%s\n", st); std::fflush(f);
}
// BOOTLOG57 (log only, off by default). See statehash.h.
static FILE* Occ57File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_OCC57", f, init); }
static bool g_occ57On = false;
static std::vector<int> g_occ57Ids; // occluder id per active slot (interior ids are 10000 + index)
static const std::vector<int>& Occ57Models() {
    static std::vector<int> m; static bool init = false;
    if (!init) {
        init = true; const char* e = std::getenv("NOTSA_BOOTLOG_OCC57_MODELS"); if (!e || !*e) e = "7422,7505,7917";
        for (const char* p = e; *p;) { m.push_back(std::atoi(p)); while (*p && *p != ',') p++; if (*p) p++; }
    }
    return m;
}
void BootLog57Begin() {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    g_occ57On = g_recording && Occ57File() && Boot34In("NOTSA_BOOTLOG_OCC57_REC", "0-0", ranges, init);
    g_occ57Ids.clear();
    if (!g_occ57On) return;
    FILE* h = Occ57File();
    const CMatrix& vm = TheCamera.m_mViewMatrix;
    std::fprintf(h, "C rec=%d fc=%u", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter());
    Boot30V(h, "vRight", vm.GetRight()); Boot30V(h, "vForward", vm.GetForward()); Boot30V(h, "vUp", vm.GetUp()); Boot30V(h, "vPos", vm.GetPosition());
    Boot30V(h, "camPos", TheCamera.GetPosition()); Boot30F(h, "fov", CDraw::ms_fFOV);
    Boot30F(h, "scrW", (float)SCREEN_WIDTH); Boot30F(h, "scrH", (float)SCREEN_HEIGHT);
    std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog57Occ(int interior, int idx, int ok, const void* active) {
    if (!g_occ57On) return;
    FILE* h = Occ57File();
    const auto* a = static_cast<const CActiveOccluder*>(active);
    std::fprintf(h, "O rec=%d fc=%u occ=%d interior=%d ok=%d slot=%d dist=%d", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), idx, interior, ok, (int)g_occ57Ids.size(), (int)(int16)a->m_DistToCam);
    Boot30V(h, "centerScr", COccluder::CenterOnScreen);
    Boot30F(h, "minX", COccluder::MinXInOccluder); Boot30F(h, "maxX", COccluder::MaxXInOccluder); Boot30F(h, "minY", COccluder::MinYInOccluder); Boot30F(h, "maxY", COccluder::MaxYInOccluder);
    const int lines = (int)(int8)a->m_LinesUsed;
    std::fprintf(h, " lines=%d", lines);
    for (int i = 0; i < lines && i < 6; i++) {
        const auto& l = a->m_Lines[i];
        std::fprintf(h, " L%d=%08x,%08x,%08x,%08x,%08x/%.9g,%.9g,%.9g,%.9g,%.9g", i, std::bit_cast<uint32_t>(l.Origin.x), std::bit_cast<uint32_t>(l.Origin.y), std::bit_cast<uint32_t>(l.Dir.x), std::bit_cast<uint32_t>(l.Dir.y),
            std::bit_cast<uint32_t>(l.Length), (double)l.Origin.x, (double)l.Origin.y, (double)l.Dir.x, (double)l.Dir.y, (double)l.Length);
    }
    if (ok) {
        const int faces = (int)(int8)a->m_NumFaces;
        std::fprintf(h, " faces=%d", faces);
        for (int i = 0; i < faces && i < 3; i++) {
            char n[8]; std::snprintf(n, sizeof n, "N%d", i); Boot30V(h, n, a->m_FaceNormals[i]);
            std::snprintf(n, sizeof n, "F%d", i); Boot30F(h, n, a->m_FaceOffsets[i]);
        }
        g_occ57Ids.push_back(interior ? 10000 + idx : idx);
    }
    std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog57Rm(int o, int i, int distO, int distI) {
    if (!g_occ57On) return;
    FILE* h = Occ57File();
    const int idO = o < (int)g_occ57Ids.size() ? g_occ57Ids[o] : -1, idI = i < (int)g_occ57Ids.size() ? g_occ57Ids[i] : -1;
    std::fprintf(h, "D rec=%d fc=%u drop=%d(occ %d dist %d) behind=%d(occ %d dist %d)\n", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), o, idO, distO, i, idI, distI);
    if (o < (int)g_occ57Ids.size()) g_occ57Ids.erase(g_occ57Ids.begin() + o);
    std::fflush(h);
}
void BootLog57End(int numActive) {
    if (!g_occ57On) return;
    FILE* h = Occ57File();
    std::fprintf(h, "E rec=%d fc=%u active=%d ids=", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), numActive);
    for (size_t k = 0; k < g_occ57Ids.size(); k++) std::fprintf(h, k ? ",%d" : "%d", g_occ57Ids[k]);
    std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog57Ent(const CEntity* e, char stage, int result, int activeIdx, const CVector& center, const CVector* scr, float radius) {
    if (!g_occ57On || !e) return;
    const int model = (int)e->m_nModelIndex; bool want = false;
    for (const int m : Occ57Models()) want = want || m == model;
    if (!want) return;
    FILE* h = Occ57File();
    std::fprintf(h, "N rec=%d fc=%u model=%d sid=%08x stage=%c result=%d slot=%d occ=%d", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), model, (unsigned)StableId(e), stage, result, activeIdx,
        activeIdx >= 0 && activeIdx < (int)g_occ57Ids.size() ? g_occ57Ids[activeIdx] : -1);
    Boot30V(h, "center", center); if (scr) Boot30V(h, "scr", *scr); Boot30F(h, "radius", radius);
    std::fprintf(h, "\n"); std::fflush(h);
}
// BOOTLOG46 (log only, off by default). See statehash.h.
static FILE* Vis46File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_VIS46", f, init); }
static bool Vis46Frame() { static std::vector<std::pair<int, int>> ranges; static bool init = false; return g_recording && Vis46File() && Boot34In("NOTSA_BOOTLOG_VIS46_REC", "0-0", ranges, init); }
struct Vis46Cfg { std::vector<int> slots; std::vector<std::pair<float, float>> pts; };
static const Vis46Cfg& Vis46Config() {
    static const Vis46Cfg c = [] {
        Vis46Cfg x;
        const char* s = std::getenv("NOTSA_BOOTLOG_VIS46_SLOTS"); if (!s || !*s) s = "10";
        for (const char* p = s; *p;) { x.slots.push_back(std::atoi(p)); while (*p && *p != ',') p++; if (*p) p++; }
        if (const char* q = std::getenv("NOTSA_BOOTLOG_VIS46_PTS"); q && *q) for (const char* p = q; *p;) { float a = 0, b = 0; if (std::sscanf(p, "%f,%f", &a, &b) == 2) x.pts.emplace_back(a, b); while (*p && *p != ';') p++; if (*p) p++; }
        return x;
    }();
    return c;
}
static std::map<const void*, int> g_vis46Marks; // bit 1 = scanned, bit 2 = PreRender ran (this frame)
static bool Vis46Target(const CEntity* e) {
    if (!e || !e->GetIsTypePed()) return false;
    const auto& c = Vis46Config();
    const int slot = (int)GetPedPool()->GetIndex(static_cast<CPed*>(const_cast<CEntity*>(e)));
    if (std::find(c.slots.begin(), c.slots.end(), slot) != c.slots.end()) return true;
    const CVector& p = const_cast<CEntity*>(e)->GetPosition();
    for (const auto& [x, y] : c.pts) if ((p.x - x) * (p.x - x) + (p.y - y) * (p.y - y) < 1.5f * 1.5f) return true;
    return false;
}
static void Vis46Head(FILE* h, const char* kind, const CEntity* e) {
    auto* ee = const_cast<CEntity*>(e); const CVector& p = ee->GetPosition();
    std::fprintf(h, "%s rec=%d fc=%u ped=%d model=%d pos=%.9g,%.9g,%.9g", kind, LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (int)GetPedPool()->GetIndex(static_cast<CPed*>(ee)), (int)e->m_nModelIndex, (double)p.x, (double)p.y, (double)p.z);
}
void BootLog46Scan(const CEntity* e, int vis, int site, int sectorX, int sectorY) {
    if (!Vis46Frame() || !Vis46Target(e)) return;
    g_vis46Marks[e] |= 1;
    auto* ee = const_cast<CEntity*>(e);
    FILE* h = Vis46File();
    static const char* const vn[] = { "INVISIBLE", "VISIBLE", "CULLED", "STREAMME" }; // Renderer.h order
    Vis46Head(h, "V", e);
    std::fprintf(h, " sector=%d,%d vis=%d(%s) site=Renderer.cpp:%d rw=%d isVisible=%d", sectorX, sectorY, vis, vis >= 0 && vis < 4 ? vn[vis] : "?", site, ee->GetRwObject() ? 1 : 0, ee->GetIsVisible() ? 1 : 0);
    const CVector bc = ee->GetBoundCentre(); const float br = ee->GetBoundRadius();
    Boot30V(h, "boundCentre", bc); Boot30F(h, "boundRadius", br);
    CVector cp = bc; RwV3dTransformPoints(&cp, &cp, 1, (RwMatrix*)&TheCamera.m_mMatInverse);
    Boot30V(h, "camSpace", cp); Boot30F(h, "near", CDraw::ms_fNearClipZ); Boot30F(h, "far", CDraw::ms_fFarClipZ);
    const auto& n = TheCamera.m_avecFrustumNormals;
    for (int i = 0; i < 4; i++) { char b[8]; std::snprintf(b, sizeof b, "n%d", i); Boot30V(h, b, n[i]); }
    const double pl[4] = { (double)cp.x * n[0].x + (double)cp.y * n[0].y, (double)cp.x * n[1].x + (double)cp.y * n[1].y, (double)cp.z * n[2].z + (double)cp.y * n[2].y, (double)cp.z * n[3].z + (double)cp.y * n[3].y };
    std::fprintf(h, " plane=%.9g,%.9g,%.9g,%.9g", pl[0], pl[1], pl[2], pl[3]);
    std::fprintf(h, " sphereVisible=%d mirror=%d occluded=%d offscreen=%d\n", TheCamera.IsSphereVisible(bc, br) ? 1 : 0, TheCamera.m_bMirrorActive ? 1 : 0, ee->IsEntityOccluded() ? 1 : 0, (int)e->m_bOffscreen);
    std::fflush(h);
}
void BootLog46PreRender(const CEntity* e) {
    if (!Vis46Frame() || !Vis46Target(e)) return;
    g_vis46Marks[e] |= 2;
    FILE* h = Vis46File(); Vis46Head(h, "R", e); std::fprintf(h, " PreRender offscreen=%d\n", (int)e->m_bOffscreen); std::fflush(h);
}
void BootLog46Frame() {
    if (!Vis46Frame()) { g_vis46Marks.clear(); return; }
    FILE* h = Vis46File();
    for (auto& p : GetPedPool()->GetAllValid()) {
        if (!Vis46Target(&p)) continue;
        const int m = g_vis46Marks.count(&p) ? g_vis46Marks[&p] : 0;
        Vis46Head(h, "F", &p); std::fprintf(h, " frame_end scanned=%d prerender=%d offscreen=%d\n", m & 1, (m >> 1) & 1, (int)p.m_bOffscreen);
    }
    std::fflush(h); g_vis46Marks.clear();
}
// BOOTLOG45 (log only, off by default). See statehash.h.
static FILE* Ped45File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_PED45", f, init); }
static int Ped45Slot() { static const int s = [] { const char* e = std::getenv("NOTSA_BOOTLOG_PED45_SLOT"); return e && *e ? std::atoi(e) : -1; }(); return s; }
static bool Ped45Frame() { static std::vector<std::pair<int, int>> ranges; static bool init = false; return g_recording && Ped45File() && Ped45Slot() >= 0 && Boot34In("NOTSA_BOOTLOG_PED45_REC", "0-0", ranges, init); }
static CPed* Ped45Ped() { const int s = Ped45Slot(); return s >= 0 && s < (int)GetPedPool()->GetSize() ? GetPedPool()->GetAt(s) : nullptr; }
static int Ped45VehSlot() { static const int s = [] { const char* e = std::getenv("NOTSA_BOOTLOG_PED45_VEH"); return e && *e ? std::atoi(e) : -1; }(); return s; }
static CVehicle* Ped45Veh() { const int s = Ped45VehSlot(); return s >= 0 && s < (int)GetVehiclePool()->GetSize() ? GetVehiclePool()->GetAt(s) : nullptr; }
static unsigned g_p45Seq = 0; // order index of the BOOTLOG45 rows
static bool Ped45On(const CEntity* e) { return e && Ped45Frame() && (static_cast<const CEntity*>(Ped45Ped()) == e || (Ped45VehSlot() >= 0 && static_cast<const CEntity*>(Ped45Veh()) == e)); } // pointer test first: CPlaceable::SetHeading passes non-entities too
static const char* Ped45Who(const CEntity* e) { return static_cast<const CEntity*>(Ped45Ped()) == e ? "ped" : "veh"; }
static void Ped45Capture(const CEntity* e, float* st) { // 0-11 matrix r/f/u/p, 12-14 move, 15-17 turn, 18 pitch, 19 roll, 20 moveState, 21 swimMoveState (as float), 22 heading (ped fields 0 for a vehicle)
    auto* en = const_cast<CEntity*>(e);
    const CMatrix& m = en->GetMatrix();
    const CVector v[4]{ m.GetRight(), m.GetForward(), m.GetUp(), m.GetPosition() };
    for (int i = 0; i < 4; i++) { st[i * 3] = v[i].x; st[i * 3 + 1] = v[i].y; st[i * 3 + 2] = v[i].z; }
    auto* ph = static_cast<CPhysical*>(en);
    st[12] = ph->m_vecMoveSpeed.x; st[13] = ph->m_vecMoveSpeed.y; st[14] = ph->m_vecMoveSpeed.z;
    st[15] = ph->m_vecTurnSpeed.x; st[16] = ph->m_vecTurnSpeed.y; st[17] = ph->m_vecTurnSpeed.z;
    if (e->GetIsTypePed()) { auto* p = static_cast<CPed*>(en); st[18] = p->m_pedIK.m_fSlopePitch; st[19] = p->m_pedIK.m_fSlopeRoll; st[20] = (float)(int)p->m_nMoveState; st[21] = (float)(int)p->m_nSwimmingMoveState; st[22] = p->m_fCurrentRotation; }
    else { st[18] = st[19] = st[20] = st[21] = st[22] = 0.f; }
}
static void Ped45State(FILE* h, const char* pfx, const float* st) {
    static const char* const vn[4] = { "r", "f", "u", "p" };
    for (int i = 0; i < 4; i++) std::fprintf(h, " %s%s=%08x,%08x,%08x/%.9g,%.9g,%.9g", pfx, vn[i], std::bit_cast<uint32_t>(st[i * 3]), std::bit_cast<uint32_t>(st[i * 3 + 1]), std::bit_cast<uint32_t>(st[i * 3 + 2]), (double)st[i * 3], (double)st[i * 3 + 1], (double)st[i * 3 + 2]);
    std::fprintf(h, " %smv=%08x,%08x,%08x/%.9g,%.9g,%.9g", pfx, std::bit_cast<uint32_t>(st[12]), std::bit_cast<uint32_t>(st[13]), std::bit_cast<uint32_t>(st[14]), (double)st[12], (double)st[13], (double)st[14]);
    std::fprintf(h, " %stv=%08x,%08x,%08x", pfx, std::bit_cast<uint32_t>(st[15]), std::bit_cast<uint32_t>(st[16]), std::bit_cast<uint32_t>(st[17]));
    std::fprintf(h, " %spitch=%08x/%.9g %sroll=%08x %sms=%d %ssms=%d %srot=%08x/%.9g", pfx, std::bit_cast<uint32_t>(st[18]), (double)st[18], pfx, std::bit_cast<uint32_t>(st[19]), pfx, (int)st[20], pfx, (int)st[21], pfx, std::bit_cast<uint32_t>(st[22]), (double)st[22]);
}
Ped45Scope::Ped45Scope(const char* t, const CEntity* ent) { if (Ped45On(ent)) { tag = t; e = ent; Ped45Capture(ent, st); } }
Ped45Scope::~Ped45Scope() {
    if (!e) return;
    float now[26]{}; Ped45Capture(e, now);
    const bool chg = std::memcmp(now, st, 23 * sizeof(float)) != 0;
    FILE* h = Ped45File();
    std::fprintf(h, "S seq=%u rec=%d fc=%u %s %s=%d chg=%d", g_p45Seq++, LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), tag, Ped45Who(e), Ped45Who(e)[0] == 'p' ? Ped45Slot() : Ped45VehSlot(), chg ? 1 : 0);
    if (chg) { Ped45State(h, "pre.", st); Ped45State(h, "", now); }
    std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog45Anim(const CEntity* ped, float pitch, float speed, int mission) {
    if (!Ped45On(ped)) return;
    FILE* h = Ped45File();
    std::fprintf(h, "A seq=%u rec=%d fc=%u SetMoveAnimSpeed ped=%d mission=%d", g_p45Seq++, LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), Ped45Slot(), mission);
    Boot30F(h, "pitch", pitch); Boot30F(h, "speed", speed); std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog45Row(const char* kind) {
    if (!Ped45Frame()) return;
    FILE* h = Ped45File();
    for (const CEntity* e : { static_cast<const CEntity*>(Ped45Ped()), Ped45VehSlot() >= 0 ? static_cast<const CEntity*>(Ped45Veh()) : nullptr }) {
        if (!e) continue;
        float st[26]{}; Ped45Capture(e, st);
        std::fprintf(h, "%s seq=%u rec=%d fc=%u %s=%d", kind, g_p45Seq++, LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), Ped45Who(e), Ped45Who(e)[0] == 'p' ? Ped45Slot() : Ped45VehSlot()); Ped45State(h, "", st); std::fprintf(h, "\n");
    }
    std::fflush(h);
}
#ifdef _WIN32
__declspec(noinline)
#endif
void BootLog45Q(const char* tag, const CEntity* ped) {
    if (!ped || !Ped45Frame() || static_cast<const CEntity*>(Ped45Ped()) != ped) return;
    FILE* h = Ped45File();
    std::fprintf(h, "Q seq=%u rec=%d fc=%u %s ped=%d", g_p45Seq++, LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), tag, Ped45Slot());
    if (CVehicle* v = Ped45Veh()) { const CMatrix& m = v->GetMatrix(); std::fprintf(h, " veh=%d veh.r=%08x,%08x,%08x veh.f=%08x,%08x,%08x", Ped45VehSlot(), std::bit_cast<uint32_t>(m.GetRight().x), std::bit_cast<uint32_t>(m.GetRight().y), std::bit_cast<uint32_t>(m.GetRight().z), std::bit_cast<uint32_t>(m.GetForward().x), std::bit_cast<uint32_t>(m.GetForward().y), std::bit_cast<uint32_t>(m.GetForward().z)); }
    const CMatrix& pm = const_cast<CEntity*>(ped)->GetMatrix(); std::fprintf(h, " ped.r=%08x,%08x,%08x ped.f=%08x,%08x,%08x", std::bit_cast<uint32_t>(pm.GetRight().x), std::bit_cast<uint32_t>(pm.GetRight().y), std::bit_cast<uint32_t>(pm.GetRight().z), std::bit_cast<uint32_t>(pm.GetForward().x), std::bit_cast<uint32_t>(pm.GetForward().y), std::bit_cast<uint32_t>(pm.GetForward().z));
    std::fprintf(h, " callers=");
#ifdef _WIN32
    void* bt[6] = {}; const USHORT n = RtlCaptureStackBackTrace(1, 5, bt, nullptr); const uintptr_t base = (uintptr_t)&StableId;
    for (USHORT i = 0; i < n; i++) std::fprintf(h, i ? ",%llx" : "%llx", (unsigned long long)((uintptr_t)bt[i] - base));
#endif
    std::fprintf(h, "\n"); std::fflush(h);
}
// BOOTLOG44 (log only, off by default). See statehash.h.
static FILE* Gang44File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_GANG44", f, init); }
static bool Gang44Frame() { static std::vector<std::pair<int, int>> ranges; static bool init = false; return g_recording && Gang44File() && Boot34In("NOTSA_BOOTLOG_GANG44_REC", "0-0", ranges, init); }
static void Gang44Chain(const CPed* ped, char* out, size_t n) {
    out[0] = 0; size_t k = 0;
    auto* p = const_cast<CPed*>(ped);
    for (CTask* t = p->GetTaskManager().GetActiveTask(); t && k + 8 < n; t = t->GetSubTask()) k += (size_t)std::snprintf(out + k, n - k, k ? ">%d" : "%d", (int)t->GetTaskType());
    if (!k) std::snprintf(out, n, "-");
}
static int Gang44Slot(const CPed* ped) { return ped ? (int)GetPedPool()->GetIndex(const_cast<CPed*>(ped)) : -1; }
#ifdef _WIN32
__declspec(noinline)
#endif
Gang44Scope::Gang44Scope(const char* f, const CPed* p) {
    if (!p || !Gang44Frame() || std::this_thread::get_id() != ::notsa::msvc_crt::MainThreadId()) return;
    fn = f; ped = p; rc0 = RandCount();
    Gang44Chain(p, chain, sizeof chain);
#ifdef _WIN32
    void* bt[6] = {}; const USHORT n = RtlCaptureStackBackTrace(1, 4, bt, nullptr); // bt[0] = inside the function that declared the scope, then its callers
    const uintptr_t base = (uintptr_t)&StableId; size_t k = 0;
    for (USHORT i = 0; i < n && k + 20 < sizeof callers; i++) k += (size_t)std::snprintf(callers + k, sizeof callers - k, i ? ",%llx" : "%llx", (unsigned long long)((uintptr_t)bt[i] - base));
#endif
    { // entry state (pure reads)
        auto* q = const_cast<CPed*>(p);
        const CVector& pos = q->GetPosition();
        const bool rw = q->GetRwObject() != nullptr, vis = q->GetIsVisible(), on = q->GetIsOnScreen();
        CPedGroup* const g = CPedGroups::GetPedsGroup(q);
        std::snprintf(extra, sizeof extra, "model=%d pos=%08x,%08x,%08x/%.9g,%.9g,%.9g isVisible=%d rw=%d bIsVisible=%d onScreen=%d group=%d count=%d", (int)q->m_nModelIndex,
            std::bit_cast<uint32_t>(pos.x), std::bit_cast<uint32_t>(pos.y), std::bit_cast<uint32_t>(pos.z), (double)pos.x, (double)pos.y, (double)pos.z,
            (rw && vis && on) ? 1 : 0, rw ? 1 : 0, vis ? 1 : 0, on ? 1 : 0, g ? CPedGroups::GetGroupId(g) : -1, g ? (int)g->GetMembership().CountMembers() : -1);
    }
}
Gang44Scope::~Gang44Scope() {
    if (!fn) return;
    FILE* h = Gang44File();
    std::fprintf(h, "G rec=%d fc=%u %s ped=%d rc0=%llu rc1=%llu draws=%llu chain=%s callers=%s %s\n", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), fn, Gang44Slot(ped),
        (unsigned long long)rc0, (unsigned long long)RandCount(), (unsigned long long)(RandCount() - rc0), chain, callers[0] ? callers : "-", extra);
    std::fflush(h);
}
void BootLog44Frame() {
    if (!Gang44Frame()) return;
    static int lo = 13, hi = 16; static bool init = false;
    if (!init) { init = true; if (const char* e = std::getenv("NOTSA_BOOTLOG_GANG44_PEDS"); e && *e) { if (std::sscanf(e, "%d-%d", &lo, &hi) < 2) hi = lo; } }
    FILE* h = Gang44File();
    for (int s = lo; s <= hi; s++) {
        CPed* p = s >= 0 && s < (int)GetPedPool()->GetSize() ? GetPedPool()->GetAt(s) : nullptr;
        char c[160]; if (p) Gang44Chain(p, c, sizeof c); else std::snprintf(c, sizeof c, "none");
        std::fprintf(h, "T rec=%d fc=%u frame_end ped=%d model=%d chain=%s\n", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), s, p ? (int)p->m_nModelIndex : -1, c);
    }
    std::fflush(h);
}
// BOOTLOG43 (log only, off by default). See statehash.h.
static FILE* Obj43File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_OBJ43", f, init); }
static int Obj43Slot() { static const int s = [] { const char* e = std::getenv("NOTSA_BOOTLOG_OBJ43_SLOT"); return e && *e ? std::atoi(e) : -1; }(); return s; }
static bool Obj43Frame() { static std::vector<std::pair<int, int>> ranges; static bool init = false; return g_recording && Obj43File() && Boot34In("NOTSA_BOOTLOG_OBJ43_REC", "0-0", ranges, init); }
static bool Obj43On(const CEntity* e) {
    if (!e || !e->GetIsTypeObject() || !Obj43Frame()) return false;
    const int s = Obj43Slot();
    return s < 0 || (int)GetObjectPool()->GetIndex(static_cast<CObject*>(const_cast<CEntity*>(e))) == s;
}
static void Obj43Row(const char* tag, const CEntity* e) {
    FILE* h = Obj43File();
    auto* o = static_cast<const CObject*>(e);
    int nAssoc = -1;
    if (auto* oo = const_cast<CObject*>(o); oo->GetRwObject() && RwObjectGetType(oo->GetRwObject()) == rpCLUMP) nAssoc = (int)RpAnimBlendClumpGetNumAssociations(oo->GetRpClump());
    std::fprintf(h, "O rec=%d fc=%u %s slot=%d model=%d static=%d waitCol=%d moving=%d safe=%d nAssoc=%d dontApplySpeed=%d", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), tag,
        (int)GetObjectPool()->GetIndex(const_cast<CObject*>(o)), (int)o->m_nModelIndex, (int)o->m_bIsStatic, (int)o->m_bIsStaticWaitingForCollision, o->m_pMovingList ? 1 : 0, (int)o->m_bIsInSafePosition,
        nAssoc, (int)o->physicalFlags.bDontApplySpeed);
    Boot30V(h, "move", o->m_vecMoveSpeed); Boot30V(h, "turn", o->m_vecTurnSpeed);
    if (o->m_matrix) { Boot30F(h, "rz", o->m_matrix->GetRight().z); Boot30F(h, "fx", o->m_matrix->GetForward().x); Boot37M(h, "m", *o->m_matrix); }
    std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog43Obj(const char* tag, const CEntity* e) { if (Obj43On(e)) Obj43Row(tag, e); }
void BootLog43World() {
    if (!Obj43Frame()) return;
    const int s = Obj43Slot();
    if (s >= 0) { if (s < (int)GetObjectPool()->GetSize()) if (CObject* o = GetObjectPool()->GetAt(s)) Obj43Row("world", o); return; }
    for (auto& o : GetObjectPool()->GetAllValid()) Obj43Row("world", &o);
}
Obj43Scope::Obj43Scope(const char* t, const CEntity* ent) : tag(t), e(Obj43On(ent) ? ent : nullptr) { if (e) { char b[24]; std::snprintf(b, sizeof b, "%s.pre", tag); Obj43Row(b, e); } }
Obj43Scope::~Obj43Scope() { if (e) { char b[24]; std::snprintf(b, sizeof b, "%s.post", tag); Obj43Row(b, e); } }
// BOOTLOG42 (log only, off by default). See statehash.h.
static FILE* Fx42File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_FXCULL42", f, init); }
bool BootLog42On(const char* sysName) {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    static std::vector<std::string> names; static bool ninit = false;
    if (!g_recording || !Fx42File() || !Boot34In("NOTSA_BOOTLOG_FXCULL42_REC", "0-0", ranges, init)) return false;
    if (!ninit) {
        ninit = true;
        if (const char* s = std::getenv("NOTSA_BOOTLOG_FXCULL42_SYS"); s && *s) for (const char* p = s; *p;) { const char* q = p; while (*q && *q != ',') q++; names.emplace_back(p, q); p = *q ? q + 1 : q; }
    }
    if (names.empty()) return true;
    const std::string n = sysName ? sysName : "?";
    return std::find(names.begin(), names.end(), n) != names.end();
}
void BootLog42Row(const char* sysName, const void* sys, int playStatus, int killStatus, int playMode, float cullDist, float camDist, float prevCamDist, const float* camPos, const float* matPos,
                  const void* parent, const float* parentPos, const float* localPos, int vis, int culled, int prevCulled) {
    FILE* h = Fx42File(); if (!h) return;
    std::fprintf(h, "F rec=%d fc=%u %s sys=%p play=%d kill=%d mode=%d", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), sysName ? sysName : "?", sys, playStatus, killStatus, playMode);
    Boot30F(h, "cullDist", cullDist); Boot30F(h, "camDist", camDist); Boot30F(h, "prevCamDist", prevCamDist);
    Boot30F(h, "camX", camPos[0]); Boot30F(h, "camY", camPos[1]); Boot30F(h, "camZ", camPos[2]);
    Boot30F(h, "matX", matPos[0]); Boot30F(h, "matY", matPos[1]); Boot30F(h, "matZ", matPos[2]);
    std::fprintf(h, " parent=%p", parent);
    if (parent) { Boot30F(h, "parentX", parentPos[0]); Boot30F(h, "parentY", parentPos[1]); Boot30F(h, "parentZ", parentPos[2]); }
    Boot30F(h, "localX", localPos[0]); Boot30F(h, "localY", localPos[1]); Boot30F(h, "localZ", localPos[2]);
    std::fprintf(h, " vis=%d culled=%d prevCulled=%d\n", vis, culled, prevCulled); std::fflush(h);
}
void BootLog60Emit(const void* emitter, const void* system, uint32_t nameKey, int enabled, int stop, float curTime, float dt) {
    const auto it = FxNameMap().find(nameKey); const char* nm = it != FxNameMap().end() ? it->second.c_str() : "?";
    if (!BootLog42On(nm)) return;
    FILE* h = Fx42File(); if (!h) return;
    std::fprintf(h, "U rec=%d fc=%u %s emitter=%p system=%p enabled=%d stop=%d", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), nm, emitter, system, enabled, stop);
    Boot30F(h, "curTime", curTime); Boot30F(h, "dt", dt); std::fprintf(h, " rc=%llu\n", (unsigned long long)RandCount());
}
void BootLog60Proc(const char* sysName, const void* sys, int ran, int result, float t0, float t1, int useConst, int constTime, int timeMult, float timeDelta, int primMask, int numPrims, uint64_t rc0,
                   int stop0, int stop1, float length, float loopMin, float loopInterval, const int* primTypes) {
    if (FILE* h0 = Fx42File()) {
        std::fprintf(h0, "S rec=%d fc=%u %s sys=%p stop=%d->%d", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), sysName ? sysName : "?", sys, stop0, stop1);
        Boot30F(h0, "length", length); Boot30F(h0, "loopIntervalMin", loopMin); Boot30F(h0, "loopInterval", loopInterval);
        std::fprintf(h0, " primTypes="); for (int i = 0; i < numPrims && i < 8; i++) std::fprintf(h0, i ? ",%d" : "%d", primTypes[i]);
        std::fprintf(h0, "\n");
    }
    FILE* h = Fx42File(); if (!h) return;
    const uint64_t rc1 = RandCount();
    std::fprintf(h, "P rec=%d fc=%u %s sys=%p ran=%d result=%d", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), sysName ? sysName : "?", sys, ran, result);
    Boot30F(h, "curTime0", t0); Boot30F(h, "curTime1", t1);
    std::fprintf(h, " useConst=%d constTime=%d timeMult=%d", useConst, constTime, timeMult); Boot30F(h, "timeDelta", timeDelta);
    std::fprintf(h, " prims=%d enabled=", numPrims);
    for (int i = 0; i < numPrims; i++) std::fprintf(h, "%d", (primMask >> i) & 1);
    std::fprintf(h, " rc0=%llu rc1=%llu draws=%llu\n", (unsigned long long)rc0, (unsigned long long)rc1, (unsigned long long)(rc1 - rc0)); std::fflush(h);
}
static FILE* Wat30File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_WAT30", f, init); }
static void Wat30State(FILE* h) {
    Boot30F(h, "dist", TheCamera.m_fDistanceToWater); Boot30F(h, "hnw", TheCamera.m_fHeightOfNearestWater);
    Boot30F(h, "flowx", CWaterLevel::m_CurrentDesiredFlow.x); Boot30F(h, "flowy", CWaterLevel::m_CurrentDesiredFlow.y);
    Boot30V(h, "cam", TheCamera.GetPosition());
    std::fprintf(h, " area=%d canSeeOut=%d", (int)CGame::currArea, CGame::CanSeeOutSideFromCurrArea() ? 1 : 0);
}
void BootLog30Wat(const char* tag, float closestDist, const void* ra) {
    FILE* h = Wat30File(); if (!h || !g_recording) return;
    std::fprintf(h, "W rec=%d fc=%u rand=%llu %s", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), tag);
    Wat30State(h); Boot30F(h, "closest", closestDist);
    std::fprintf(h, " ra=%p self=%p\n", ra, (const void*)&BootLog26Ra); std::fflush(h);
}
void BootLog30Frame(const char* tag) {
    FILE* h = Wat30File(); if (!h || !g_recording) return;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_WAT30_REC", "60-70,570-580,1590-1605");
    const int r = LoadLogRecFrame(); if (!Boot30In(ranges, r)) return;
    std::fprintf(h, "F rec=%d fc=%u rand=%llu %s fc%%32=%u", r, (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), tag, (unsigned)CTimer::GetFrameCounter() % 32u);
    Wat30State(h); std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog30Bird(int numToCreate) {
    FILE* h = Wat30File(); if (!h || !g_recording) return;
    std::fprintf(h, "B rec=%d fc=%u rand=%llu birds n=%d region=%d", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), numToCreate, (int)CWeather::WeatherRegion);
    Wat30State(h); std::fprintf(h, "\n"); std::fflush(h);
}
static FILE* Phy31File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_PHY31", f, init); }
static int s_phy31Depth = 0;
static bool Phy31Match(const CEntity* e) {
    static std::vector<int> models; static bool init = false;
    if (!init) { init = true; const char* m = std::getenv("NOTSA_BOOTLOG_PHY31_MODEL"); if (!m || !*m) m = "441,435"; for (const char* p = m; *p;) { models.push_back(std::atoi(p)); while (*p && *p != ',') p++; if (*p) p++; } }
    if (!e || !e->GetIsTypeVehicle()) return false;
    for (int x : models) if (x == (int)e->GetModelIndex()) return true;
    return false;
}
static void Phy31Ent(FILE* h, const char* p, const CEntity* e) {
    if (!e) return;
    int id = -1;
    if (e->GetIsTypePed()) id = (int)GetPedPool()->GetIndex(static_cast<CPed*>(const_cast<CEntity*>(e)));
    else if (e->GetIsTypeVehicle()) id = (int)GetVehiclePool()->GetIndex(static_cast<CVehicle*>(const_cast<CEntity*>(e)));
    else if (e->GetIsTypeObject()) id = (int)GetObjectPool()->GetIndex(static_cast<CObject*>(const_cast<CEntity*>(e)));
    std::fprintf(h, " %s=t%d:id%d:m%d:st%d", p, (int)e->GetType(), id, (int)e->GetModelIndex(), e->m_bIsStatic ? 1 : 0);
    if (e->GetType() == ENTITY_TYPE_PED || e->GetType() == ENTITY_TYPE_VEHICLE || e->GetType() == ENTITY_TYPE_OBJECT) {
        const auto* ph = static_cast<const CPhysical*>(e);
        std::fprintf(h, ":fk%d", (int)ph->m_nFakePhysics);
        const std::string n = p;
        Boot30V(h, (n + ".ms").c_str(), ph->m_vecMoveSpeed); Boot30V(h, (n + ".ts").c_str(), ph->m_vecTurnSpeed);
        Boot30V(h, (n + ".pos").c_str(), e->GetPosition());
        if (e->m_matrix) { Boot30V(h, (n + ".fwd").c_str(), e->GetForward()); Boot30V(h, (n + ".up").c_str(), e->GetUp()); }
        Boot30V(h, (n + ".fms").c_str(), ph->m_vecFrictionMoveSpeed); Boot30V(h, (n + ".fts").c_str(), ph->m_vecFrictionTurnSpeed);
        Boot30V(h, (n + ".frc").c_str(), ph->m_vecForce); Boot30V(h, (n + ".trq").c_str(), ph->m_vecTorque);
        Boot30V(h, (n + ".com").c_str(), ph->m_vecCentreOfMass);
        Boot30F(h, (n + ".mass").c_str(), ph->m_fMass); Boot30F(h, (n + ".tmass").c_str(), ph->m_fTurnMass);
    }
}
static int Phy31Seq() { static unsigned lastFc = ~0u; static int seq = 0; const unsigned fc = (unsigned)CTimer::GetFrameCounter(); if (fc != lastFc) { lastFc = fc; seq = 0; } return seq++; }
// BOOTLOG166 PEDCOL (log only, pure reads): watched ped slot in a rec window
static FILE* Pc166File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_PEDCOL", f, init); }
static int Pc166Slot() { static const int s = [] { const char* e = std::getenv("NOTSA_BOOTLOG_PEDCOL_SLOT"); return e && *e ? std::atoi(e) : 19; }(); return s; }
static bool Pc166Win() {
    if (!g_recording || !Pc166File()) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_PEDCOL_REC", "8276-8277");
    return Boot30In(ranges, LoadLogRecFrame());
}
static bool Pc166Match(const CEntity* e) { return e && e->GetIsTypePed() && Ch69Slot(static_cast<const CPed*>(e)) == Pc166Slot(); }
static void Pc166Tail(FILE* h, const CEntity* e) { // ped state tail: standing flags, ground normal, damage fields (all reads)
    if (!Pc166Match(e)) return;
    const auto* p = static_cast<const CPed*>(e);
    std::fprintf(h, " WATCH{standing=%d wasStanding=%d", (int)p->bIsStanding, (int)p->bWasStanding);
    Boot30V(h, "right", p->GetRight()); Boot30V(h, "groundN(field_578)", p->field_578);
    std::fprintf(h, " dmgEnt=%s", Pcm74Ent(p->m_pDamageEntity)); Boot30F(h, "dmgInt", p->m_fDamageIntensity);
    Boot30V(h, "lastImpactVel", p->m_vecLastCollisionImpactVelocity); Boot30V(h, "lastColPosn", p->m_vecLastCollisionPosn);
    std::fprintf(h, " pieceType=%d ignoredEnt=%s", (int)p->m_nPieceType, Pcm74Ent(p->m_pEntityIgnoredCollision)); Boot30F(h, "movingSpeed", p->m_fMovingSpeed);
    std::fprintf(h, "}");
}
void BootLog171Pts(const CEntity* a, const CEntity* b, const CColPoint* cps, int n, const char* where);
void BootLog166Pts(const CEntity* a, const CEntity* b, const CColPoint* cps, int n, const char* where) {
    BootLog171Pts(a, b, cps, n, where); // BOOTLOG171 (log only)
    if (!Pc166Win() || !(Pc166Match(a) || Pc166Match(b))) return;
    FILE* h = Pc166File();
    std::fprintf(h, "P rec=%d fc=%u seq=%d rand=%llu where=%s n=%d", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), Phy31Seq(), (unsigned long long)RandCount(), where, n);
    Phy31Ent(h, "A", a); Phy31Ent(h, "B", b); std::fprintf(h, "\n");
    for (int i = 0; i < n; i++) {
        const CColPoint& c = cps[i];
        std::fprintf(h, "P   i=%d", i); Boot30V(h, "pt", c.m_vecPoint); Boot30V(h, "n", c.m_vecNormal); Boot30F(h, "depth", c.m_fDepth);
        std::fprintf(h, " pieceA=%d pieceB=%d surfA=%d surfB=%d\n", (int)c.m_nPieceTypeA, (int)c.m_nPieceTypeB, (int)c.m_nSurfaceTypeA, (int)c.m_nSurfaceTypeB);
    }
    std::fflush(h);
}
// BOOTLOG171 CARCOL (log only, pure reads): NOTSA_BOOTLOG_CARCOL=<file>, _SLOT (vehicle pool slot, default 11), _REC (default 8275-8275). Same Phy31 rows for every physical function whose this/partner is the car, plus pass name, matrix right and stage rows.
static FILE* Cc171File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_CARCOL", f, init); }
static int Cc171Slot() { static const int s = [] { const char* e = std::getenv("NOTSA_BOOTLOG_CARCOL_SLOT"); return e && *e ? std::atoi(e) : 11; }(); return s; }
static const char* s_cc171Pass = "-";
void BootLog171Pass(const char* name) { s_cc171Pass = name; }
static bool Cc171Win() {
    if (!g_recording || !Cc171File()) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_CARCOL_REC", "8275-8275");
    return Boot30In(ranges, LoadLogRecFrame());
}
static bool Cc171Match(const CEntity* e) { return e && e->GetIsTypeVehicle() && (int)GetVehiclePool()->GetIndex(static_cast<CVehicle*>(const_cast<CEntity*>(e))) == Cc171Slot(); }
static void Cc171Tail(FILE* h, const CEntity* e) { if (Cc171Match(e) && e->m_matrix) Boot30V(h, "WATCH.right", e->GetRight()); }
void BootLog171Pts(const CEntity* a, const CEntity* b, const CColPoint* cps, int n, const char* where) {
    if (!Cc171Win() || !(Cc171Match(a) || Cc171Match(b))) return;
    FILE* h = Cc171File();
    std::fprintf(h, "P rec=%d fc=%u seq=%d pass=%s rand=%llu where=%s n=%d", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), Phy31Seq(), s_cc171Pass, (unsigned long long)RandCount(), where, n);
    Phy31Ent(h, "A", a); Phy31Ent(h, "B", b); std::fprintf(h, "\n");
    for (int i = 0; i < n; i++) {
        const CColPoint& c = cps[i];
        std::fprintf(h, "P   i=%d", i); Boot30V(h, "pt", c.m_vecPoint); Boot30V(h, "n", c.m_vecNormal); Boot30F(h, "depth", c.m_fDepth);
        std::fprintf(h, " pieceA=%d pieceB=%d surfA=%d surfB=%d\n", (int)c.m_nPieceTypeA, (int)c.m_nPieceTypeB, (int)c.m_nSurfaceTypeA, (int)c.m_nSurfaceTypeB);
    }
    std::fflush(h);
}
void BootLog171Stage(const CEntity* e, const char* tag) { // stage row: car state after a World::Process stage
    if (!Cc171Win() || !Cc171Match(e)) return;
    FILE* h = Cc171File();
    std::fprintf(h, "S rec=%d fc=%u seq=%d pass=%s rand=%llu stage=%s", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), Phy31Seq(), s_cc171Pass, (unsigned long long)RandCount(), tag);
    Phy31Ent(h, "A", e); Cc171Tail(h, e);
    std::fprintf(h, " safe=%d stuck=%d\n", (int)static_cast<const CPhysical*>(e)->m_bIsInSafePosition, (int)static_cast<const CPhysical*>(e)->m_bIsStuck); std::fflush(h);
}
// BOOTLOG174 BULLETFORCE (log only, pure reads). See statehash.h.
static FILE* Bf174File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_BULLETFORCE", f, init); }
static int Bf174Slot() { static const int s = [] { const char* e = std::getenv("NOTSA_BOOTLOG_BULLETFORCE_SLOT"); return e && *e ? std::atoi(e) : 11; }(); return s; }
static bool Bf174Win() {
    if (!g_recording || !Bf174File()) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_BULLETFORCE_REC", "8276-8276");
    return Boot30In(ranges, LoadLogRecFrame());
}
static bool Bf174Match(const CEntity* e) { return e && e->GetIsTypeVehicle() && (int)GetVehiclePool()->GetIndex(static_cast<CVehicle*>(const_cast<CEntity*>(e))) == Bf174Slot(); }
static int s_bf174Seq = 0, s_bf174SeqFr = -1;
static FILE* Bf174Head(const char* tag) {
    FILE* h = Bf174File(); const int r = LoadLogRecFrame(); if (r != s_bf174SeqFr) { s_bf174SeqFr = r; s_bf174Seq = 0; }
    std::fprintf(h, "bf.%s rec=%d fc=%u seq=%d", tag, r, (unsigned)CTimer::GetFrameCounter(), s_bf174Seq++);
    return h;
}
bool BootLog174On(const CEntity* e) { return Bf174Win() && Bf174Match(e); }
void BootLog174Hit(const CEntity* veh, const CColPoint& cp, float mult, float mass, float massRecip, float mn, float k, const CVector& force, const CVector& rel) {
    if (!BootLog174On(veh)) return;
    FILE* h = Bf174Head("hit");
    Boot30V(h, "cp.pt", cp.m_vecPoint); Boot30V(h, "cp.n", cp.m_vecNormal); Boot30F(h, "cp.depth", cp.m_fDepth);
    Boot30V(h, "carPos", veh->GetPosition());
    if (veh->m_matrix) { Boot30V(h, "m.pos", veh->m_matrix->GetPosition()); }
    Boot30F(h, "mult", mult); Boot30F(h, "mass", mass); Boot30F(h, "massRecip1000", massRecip); Boot30F(h, "min1", mn); Boot30F(h, "k", k);
    Boot30V(h, "force", force); Boot30V(h, "rel", rel);
    std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog174In(const CPhysical& p, const CVector& force, const CVector& point, const CVector& ms, const CVector& ts, bool upd, bool isFriction) {
    FILE* h = Bf174Head("in");
    std::fprintf(h, " friction=%d upd=%d", (int)isFriction, (int)upd);
    Boot30V(h, "force", force); Boot30V(h, "point", point);
    if (p.m_matrix) { Boot30V(h, "right", p.m_matrix->GetRight()); Boot30V(h, "fwd", p.m_matrix->GetForward()); Boot30V(h, "up", p.m_matrix->GetUp()); Boot30V(h, "pos", p.m_matrix->GetPosition()); }
    Boot30V(h, "comLocal", p.m_vecCentreOfMass); Boot30F(h, "mass", p.m_fMass); Boot30F(h, "turnMass", p.m_fTurnMass);
    std::fprintf(h, " bInfiniteMass=%d bDisableMoveForce=%d bDisableTurnForce=%d bDisableZ=%d", (int)p.physicalFlags.bInfiniteMass, (int)p.physicalFlags.bDisableMoveForce, (int)p.physicalFlags.bDisableTurnForce, (int)p.physicalFlags.bDisableZ);
    Boot30V(h, "msBefore", ms); Boot30V(h, "tsBefore", ts);
    std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog174Calc(float turnMass, const CVector& com, const CVector& point, const CVector& turnForce, const CVector& diff, const CVector& cross, float inv) {
    FILE* h = Bf174Head("calc");
    Boot30F(h, "turnMassUsed", turnMass); Boot30V(h, "com", com); Boot30V(h, "pointUsed", point); Boot30V(h, "turnForce", turnForce);
    Boot30V(h, "diff", diff); Boot30V(h, "cross", cross); Boot30F(h, "inv1overTurnMass", inv);
    std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog174Out(const CVector& ms, const CVector& ts) {
    FILE* h = Bf174Head("out");
    Boot30V(h, "msAfter", ms); Boot30V(h, "tsAfter", ts);
    std::fprintf(h, "\n"); std::fflush(h);
}
static void Phy31RowTo(FILE* h, const Phy31Scope& s, const char* io, const char* names, std::initializer_list<float> v, int seq) {
    std::fprintf(h, "Y rec=%d fc=%u seq=%d d=%d rand=%llu pass=%s %s.%s", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), seq, s_phy31Depth, (unsigned long long)RandCount(), s_cc171Pass, s.tag, io);
    if (names) {
        std::fprintf(h, " args(%s)=", names);
        bool first = true;
        for (float f : v) { std::fprintf(h, "%s%08x/%.9g", first ? "" : ",", std::bit_cast<uint32_t>(f), (double)f); first = false; }
    }
    Phy31Ent(h, "A", s.e); Phy31Ent(h, "B", s.e2);
    if (s.pc) { Pc166Tail(h, s.e); Pc166Tail(h, s.e2); }
    if (s.cc) { Cc171Tail(h, s.e); Cc171Tail(h, s.e2); }
    if (!std::strcmp(io, "in")) { char st[200]; Sh12Stack(st, sizeof st, 2); std::fprintf(h, " callers=%s", st); } // BOOTLOG99: Phy31Row <- Phy31Scope ctor <- the hooked function
    std::fprintf(h, "\n"); std::fflush(h);
}
static void Phy31Row(const Phy31Scope& s, const char* io, const char* names, std::initializer_list<float> v) {
    const int seq = Phy31Seq();
    if (s.pc || s.cc) {
        if (s.pc) Phy31RowTo(Pc166File(), s, io, names, v, seq);
        if (s.cc) Phy31RowTo(Cc171File(), s, io, names, v, seq);
    } else Phy31RowTo(Phy31File(), s, io, names, v, seq);
}
Phy31Scope::Phy31Scope(const char* tag, const CEntity* e, const CEntity* e2, const char* names, std::initializer_list<float> v)
    : tag(tag), e(e), e2(e2), on(false) {
    { const bool p = Pc166Win() && (Pc166Match(e) || Pc166Match(e2)); const bool c = Cc171Win() && (Cc171Match(e) || Cc171Match(e2)); // BOOTLOG166 / BOOTLOG171
      if (p || c) { pc = p; cc = c; on = true; Phy31Row(*this, "in", names, v); s_phy31Depth++; return; } }
    if (!Phy31File() || !g_recording) return;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_PHY31_REC", "2673-2676,1036-1039");
    if (!Boot30In(ranges, LoadLogRecFrame()) || !(Phy31Match(e) || Phy31Match(e2))) return;
    on = true; Phy31Row(*this, "in", names, v); s_phy31Depth++;
}
Phy31Scope::~Phy31Scope() { if (on) { s_phy31Depth--; Phy31Row(*this, "out", nullptr, {}); } }

// BOOTLOG114 (log only, off by default, pure reads). See statehash.h.
uint64_t g_isoRand114 = 0;    // rand() calls inside the current / last outermost RandIsolate scope (reset when it starts)
uint64_t g_isoRandTot114 = 0; // the same, cumulative (never reset)
// BOOTLOG142 (log only): accessors for the isolated-rand counters / LCG (pure reads)
int      IsoDepthNow()   { return g_isoDepth; }
uint64_t IsoRandTotNow() { return g_isoRandTot114; }
uint32_t RngStateNow()   { return RngState(); }
static FILE* Ug114File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_USEGUN", f, init); }
static bool Ug114Win() {
    if (!Ug114File() || !g_recording) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_USEGUN_REC", "13630-13645");
    return Boot30In(ranges, LoadLogRecFrame());
}
static bool Ug114Slot(const CEntity* e) {
    if (!e || !e->GetIsTypePed()) return false;
    const int s = (int)GetPedPool()->GetIndex(static_cast<CPed*>(const_cast<CEntity*>(e)));
    return s == 32 || s == 33;
}
static void Ug114Ent(FILE* h, const char* n, const CEntity* e) {
    if (!e) { std::fprintf(h, " %s=null", n); return; }
    int slot = -1;
    if (e->GetIsTypePed()) slot = (int)GetPedPool()->GetIndex(static_cast<CPed*>(const_cast<CEntity*>(e)));
    else if (e->GetIsTypeVehicle()) slot = (int)GetVehiclePool()->GetIndex(static_cast<CVehicle*>(const_cast<CEntity*>(e)));
    else if (e->GetIsTypeObject()) slot = (int)GetObjectPool()->GetIndex(static_cast<CObject*>(const_cast<CEntity*>(e)));
    std::fprintf(h, " %s=t%d:slot%d:m%d", n, (int)e->GetType(), slot, (int)e->GetModelIndex());
    Boot30V(h, (std::string(n) + ".pos").c_str(), e->GetPosition());
}
static void Ug114Head(FILE* h, const char* kind, const char* tag, const CEntity* ped) {
    static unsigned lastFc = ~0u; static int seq = 0; const unsigned fc = (unsigned)CTimer::GetFrameCounter(); if (fc != lastFc) { lastFc = fc; seq = 0; }
    std::fprintf(h, "%s rec=%d fc=%u seq=%d rand=%llu isoRand=%llu isoTot=%llu lcg=%08x %s", kind, LoadLogRecFrame(), fc, seq++, (unsigned long long)RandCount(),
        (unsigned long long)g_isoRand114, (unsigned long long)g_isoRandTot114, (unsigned)RngState(), tag);
    Ug114Ent(h, "ped", ped);
}
void BootLog114Task(const char* tag, const CPed* ped) {
    if (!Ug114Win() || !Ug114Slot(ped)) return;
    FILE* h = Ug114File();
    Ug114Head(h, "T", tag, ped);
    const auto* t = const_cast<CPed*>(ped)->GetIntelligence()->GetTaskUseGun();
    if (!t) { std::fprintf(h, " task=none\n"); std::fflush(h); return; }
    const CEntity* te = t->m_TargetEntity;
    std::fprintf(h, " fin=%d inctl=%d mvctl=%d fired=%d los=%d fireR=%d fireL=%d skip=%d next=%d last=%d burst=%u shots=%u cd=%u armik=%d lookik=%d aimimm=%d anim=%d wi=%d",
        (int)t->m_IsFinished, (int)t->m_IsInControl, (int)t->m_HasMoveControl, (int)t->m_HasFiredGun, (int)t->m_IsLOSBlocked, (int)t->m_IsFiringGunRightHandThisFrame, (int)t->m_IsFiringGunLeftHandThisFrame,
        (int)t->m_SkipAim, (int)t->m_NextCmd, (int)t->m_LastCmd, (unsigned)t->m_BurstLength, (unsigned)t->m_BurstShots, (unsigned)t->m_CountDownFrames, (int)t->m_IsArmIKInUse, (int)t->m_IsLookIKInUse,
        (int)t->m_IsAimImmediate, t->m_Anim ? 1 : 0, t->m_WeaponInfo ? 1 : 0);
    std::fprintf(h, " mv=%.9g,%.9g", (double)t->m_MoveCmd.x, (double)t->m_MoveCmd.y);
    Ug114Ent(h, "tgt", te); Boot30V(h, "tpos", t->m_TargetPos);
    const auto& w = const_cast<CPed*>(ped)->GetActiveWeapon();
    std::fprintf(h, " wtype=%d wstate=%d wclip=%u wtot=%u wnext=%u now=%u\n", (int)w.m_Type, (int)w.m_State, (unsigned)w.m_AmmoInClip, (unsigned)w.m_TotalAmmo, (unsigned)w.m_TimeForNextShotMs, (unsigned)CTimer::GetTimeInMS());
    std::fflush(h);
}
void BootLog114Frame() {
    if (!Ug114Win()) return;
    FILE* h = Ug114File();
    Ug114Head(h, "F", "onframe", nullptr);
    std::fprintf(h, "\n"); std::fflush(h);
    if (auto* pool = GetPedPool()) for (int s : { 32, 33 }) { if (auto* p = pool->GetAt(s)) BootLog114Task("frame", p); }
}
void BootLog114Row(const char* tag, const CEntity* ped, const CEntity* other, const char* names, std::initializer_list<float> v, bool callers) {
    if (!Ug114Win() || !Ug114Slot(ped)) return;
    FILE* h = Ug114File();
    Ug114Head(h, "U", tag, ped);
    if (other) Ug114Ent(h, "other", other);
    if (names) {
        std::fprintf(h, " args(%s)=", names);
        bool first = true;
        for (float f : v) { std::fprintf(h, "%s%08x/%.9g", first ? "" : ",", std::bit_cast<uint32_t>(f), (double)f); first = false; }
    }
    if (callers) { char st[200]; Sh12Stack(st, sizeof st, 2); std::fprintf(h, " callers=%s", st); }
    std::fprintf(h, "\n"); std::fflush(h);
}

// BOOTLOG143 (log only, off by default, pure reads / counters). See statehash.h.
static FILE* Iso143File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_ISO", f, init); }
static bool Iso143Win() {
    static const bool any = std::getenv("NOTSA_BOOTLOG_ISO") != nullptr;
    if (!any || !Iso143File() || !g_recording) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_ISO_REC", "14711-14712");
    return Boot30In(ranges, LoadLogRecFrame());
}
bool BootLog143On() { return Iso143Win(); }
static void Iso143Desc(char* b, size_t n, const CEntity* e) {
    if (!e) { std::snprintf(b, n, "null"); return; }
    int slot = -1; const char* k = "ent";
    if (e->GetIsTypePed()) { k = "ped"; slot = (int)GetPedPool()->GetIndex(static_cast<CPed*>(const_cast<CEntity*>(e))); }
    else if (e->GetIsTypeVehicle()) { k = "veh"; slot = (int)GetVehiclePool()->GetIndex(static_cast<CVehicle*>(const_cast<CEntity*>(e))); }
    else if (e->GetIsTypeObject()) { k = "obj"; slot = (int)GetObjectPool()->GetIndex(static_cast<CObject*>(const_cast<CEntity*>(e))); }
    std::snprintf(b, n, "%s:%d:m%d", k, slot, (int)e->GetModelIndex());
}
struct Iso143Frame { const char* tag; const CEntity* e; int seq; };
static Iso143Frame s_iso143Stack[16]; static int s_iso143N = 0; static int s_iso143Seq = 0; static unsigned s_iso143Fc = ~0u;
static void Iso143Fc() { const unsigned fc = (unsigned)CTimer::GetFrameCounter(); if (fc != s_iso143Fc) { s_iso143Fc = fc; s_iso143Seq = 0; } }
static void Iso143Caller(FILE* h, int skip, int cnt) {
#ifdef _WIN32
    static const uintptr_t base = (uintptr_t)&StableId;
    void* bt[24] = {}; const USHORT c = RtlCaptureStackBackTrace((DWORD)skip, (DWORD)cnt, bt, nullptr);
    std::fprintf(h, " callers=");
    for (USHORT i = 0; i < c; i++) std::fprintf(h, "%s%llx", i ? "," : "", (unsigned long long)((uintptr_t)bt[i] - base));
#endif
}
void BootLog143Scope(bool begin) { // RandIsolate ctor / dtor (outermost and nested), called before g_isoDepth changes
    if (!Iso143Win()) return;
    FILE* h = Iso143File(); Iso143Fc();
    std::fprintf(h, "iso.%s rec=%d fc=%u depth=%d isoTot=%llu isoRand=%llu lcg=%08x", begin ? "begin" : "end", LoadLogRecFrame(), s_iso143Fc, g_isoDepth, (unsigned long long)g_isoRandTot114, (unsigned long long)g_isoRand114, (unsigned)RngState());
    Iso143Caller(h, 2, 3); std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog143List(const char* name, CEntity* const* p, size_t n) {
    if (!Iso143Win()) return;
    FILE* h = Iso143File(); Iso143Fc();
    std::fprintf(h, "pre.list rec=%d fc=%u list=%s n=%zu isoTot=%llu :", LoadLogRecFrame(), s_iso143Fc, name, n, (unsigned long long)g_isoRandTot114);
    char d[64];
    for (size_t i = 0; i < n; i++) { Iso143Desc(d, sizeof d, p[i]); std::fprintf(h, " %zu=%s@%llx", i, d, (unsigned long long)(uintptr_t)p[i]); }
    std::fprintf(h, "\n"); std::fflush(h);
}

// BOOTLOG163 ISORAND (log only, off by default, pure reads). NOTSA_BOOTLOG_ISORAND=<file>, NOTSA_BOOTLOG_ISORAND_FC=lo-hi[,..] (CTimer frame counter, default 16628-16629). See statehash.h.
static FILE* Ir163File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_ISORAND", f, init); }
static bool Ir163In(int widen) {
    static const bool any = std::getenv("NOTSA_BOOTLOG_ISORAND") != nullptr;
    if (!any || !g_recording || !Ir163File()) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_ISORAND_FC", "16628-16629");
    const int fc = (int)CTimer::GetFrameCounter();
    for (const auto& g : ranges) if (fc >= g.first - widen && fc <= g.second) return true;
    return false;
}
bool BootLog163Win() { return Ir163In(0); }
struct Ir163Blk { const char* id; bool logged; unsigned idx; };
static Ir163Blk s_ir163[16]; static int s_ir163N = 0;
struct Ir163Last { bool valid = false; unsigned long long idx = 0; unsigned val = 0, before = 0, fc = 0; unsigned short n = 0; uintptr_t ra[10] = {}; };
static Ir163Last s_ir163Last;
static void Ir163Caps(uintptr_t* ra, unsigned short& n, int skip, int cnt) {
#ifdef _WIN32
    static const uintptr_t base = (uintptr_t)&StableId;
    void* bt[16] = {}; n = RtlCaptureStackBackTrace((DWORD)skip, (DWORD)cnt, bt, nullptr);
    for (USHORT i = 0; i < n; i++) ra[i] = (uintptr_t)bt[i] - base;
#endif
}
static void Ir163Print(FILE* h, const uintptr_t* ra, unsigned short n) { std::fprintf(h, " callers="); for (unsigned short i = 0; i < n; i++) std::fprintf(h, "%s%llx", i ? "," : "", (unsigned long long)ra[i]); }
static void Ir163Ent(FILE* h, const CEntity* e) {
    if (!e) { std::fprintf(h, " ent=none"); return; }
    int hnd = -1;
    if (e->GetIsTypePed()) hnd = (int)CPools::GetPedRef(const_cast<CPed*>(static_cast<const CPed*>(e)));
    else if (e->GetIsTypeVehicle()) hnd = (int)CPools::GetVehicleRef(const_cast<CVehicle*>(static_cast<const CVehicle*>(e)));
    char d[64]; Iso143Desc(d, sizeof d, e);
    std::fprintf(h, " ent=%s:h%d", d, hnd);
}
#ifdef _MSC_VER
__declspec(noinline)
#endif
void BootLog163Last(unsigned long long idx, unsigned val, unsigned stateBefore) { // non-isolated draw; keeps the last one while the (widened) window is open
    if (!Ir163In(3)) return;
    auto& l = s_ir163Last; l.valid = true; l.idx = idx; l.val = val; l.before = stateBefore; l.fc = (unsigned)CTimer::GetFrameCounter(); Ir163Caps(l.ra, l.n, 2, 10);
}
void BootLog163Scope(bool begin, const char* id) { // RandIsolate ctor / dtor, called before g_isoDepth changes and before the state is restored
    if (begin) {
        if (s_ir163N >= 16) return;
        const bool on = Ir163In(0);
        s_ir163[s_ir163N++] = { id ? id : "unknown", on, 0 };
        if (!on) return;
        FILE* h = Ir163File();
        std::fprintf(h, "ir.begin rec=%d fc=%u block=%s depth=%d lcgEntry=%08x globalRandCount=%llu", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), s_ir163[s_ir163N - 1].id, s_ir163N, (unsigned)RngState(), (unsigned long long)RandCountNow());
        uintptr_t ra[10] = {}; unsigned short n = 0; Ir163Caps(ra, n, 2, 4); Ir163Print(h, ra, n); std::fprintf(h, "\n");
        const auto& l = s_ir163Last;
        if (l.valid) { std::fprintf(h, "ir.lastglobal block=%s fc=%u idx=%llu val=%u lcgBefore=%08x lcgAfter=%08x", s_ir163[s_ir163N - 1].id, l.fc, l.idx, l.val, l.before, (unsigned)(l.before * 214013u + 2531011u)); Ir163Print(h, l.ra, l.n); std::fprintf(h, "\n"); }
        else std::fprintf(h, "ir.lastglobal block=%s none\n", s_ir163[s_ir163N - 1].id);
        std::fflush(h);
    } else {
        if (s_ir163N <= 0) return;
        const Ir163Blk b = s_ir163[--s_ir163N];
        if (!b.logged) return;
        FILE* h = Ir163File(); if (!h) return;
        std::fprintf(h, "ir.end rec=%d fc=%u block=%s depth=%d draws=%u lcgAtEnd=%08x\n", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), b.id, s_ir163N + 1, b.idx, (unsigned)RngState()); std::fflush(h);
    }
}
#ifdef _MSC_VER
__declspec(noinline)
#endif
void BootLog163Draw(uint32_t stateBefore) { // draw inside a RandIsolate scope (called from RandHook, main thread only)
    if (s_ir163N <= 0 || !s_ir163[s_ir163N - 1].logged) return;
    auto& b = s_ir163[s_ir163N - 1];
    FILE* h = Ir163File(); if (!h) return;
    std::fprintf(h, "ir.draw rec=%d fc=%u block=%s depth=%d i=%u val=%u lcgBefore=%08x lcgAfter=%08x", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), b.id, s_ir163N, b.idx++, (unsigned)(((stateBefore * 214013u + 2531011u) >> 16) & 0x7FFF), (unsigned)stateBefore, (unsigned)(stateBefore * 214013u + 2531011u));
    const auto* top = s_iso143N > 0 ? &s_iso143Stack[s_iso143N - 1] : nullptr;
    Ir163Ent(h, top ? top->e : nullptr);
    if (top) std::fprintf(h, " scope=%s", top->tag);
    uintptr_t ra[10] = {}; unsigned short n = 0; Ir163Caps(ra, n, 2, 10); Ir163Print(h, ra, n); std::fprintf(h, "\n"); std::fflush(h);
}

// BOOTLOG165 FLEE (log only, off by default, pure reads). NOTSA_BOOTLOG_FLEE=<file>, NOTSA_BOOTLOG_FLEE_REC=lo-hi[,..] recorded frames (default 3529-3531), NOTSA_BOOTLOG_FLEE_SLOT=<ped pool slot> (default 9). See statehash.h.
static FILE* Fl165File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_FLEE", f, init); }
bool BootLog165On() {
    static const bool any = std::getenv("NOTSA_BOOTLOG_FLEE") != nullptr;
    if (!any || !g_recording || !Fl165File()) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_FLEE_REC", "3529-3531");
    return Boot30In(ranges, LoadLogRecFrame());
}
static int Fl165Slot() { static const int s = [] { const char* e = std::getenv("NOTSA_BOOTLOG_FLEE_SLOT"); return e && *e ? std::atoi(e) : 9; }(); return s; }
bool BootLog165Ped(const CPed* p) { return p && BootLog165On() && Ch69Slot(p) == Fl165Slot(); }
static void Fl165Callers(FILE* h, int skip, int cnt) {
    std::fprintf(h, " callers=");
#ifdef _WIN32
    static const uintptr_t base = (uintptr_t)&StableId;
    void* bt[16] = {}; const USHORT n = RtlCaptureStackBackTrace((DWORD)skip, (DWORD)cnt, bt, nullptr);
    for (USHORT i = 0; i < n; i++) std::fprintf(h, "%s%llx", i ? "," : "", (unsigned long long)((uintptr_t)bt[i] - base));
#endif
}
static void Fl165Head(FILE* h, const char* tag) {
    std::fprintf(h, "%s rec=%d fc=%u timeInMS=%u rc=%llu", tag, LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned)CTimer::GetTimeInMS(), (unsigned long long)RandCountNow());
}
static void Fl165Chain(char* out, size_t n, const CTask* t) {
    size_t k = 0; out[0] = 0;
    if (!t) { std::snprintf(out, n, "-"); return; }
    for (; t && k + 12 < n; t = t->GetSubTask()) k += (size_t)std::snprintf(out + k, n - k, k ? ">%d" : "%d", (int)t->GetTaskType());
}
static void Fl165TreeRow(FILE* h, const CPed* p) {
    auto& tm = const_cast<CPed*>(p)->GetTaskManager();
    char b[256];
    for (int i = 0; i < (int)TASK_PRIMARY_MAX; i++) { Fl165Chain(b, sizeof b, tm.GetTaskPrimary(i)); std::fprintf(h, " pri%d=%s", i, b); }
    Fl165Chain(b, sizeof b, tm.GetTemporaryEventResponseTask()); std::fprintf(h, " tempResp=%s", b);
    Fl165Chain(b, sizeof b, tm.GetPresistentEventResponseTask()); std::fprintf(h, " persResp=%s", b);
    const CTask* act = tm.GetActiveTask(); std::fprintf(h, " active=%d", act ? (int)act->GetTaskType() : -1);
}
static const CPed* Fl165Watched() {
    auto* pool = GetPedPool(); if (!pool) return nullptr;
    return pool->GetAt(Fl165Slot());
}
void BootLog165Tree(const char* tag) { // start / end of CWorld::Process
    if (!BootLog165On()) return;
    FILE* h = Fl165File(); const CPed* p = Fl165Watched();
    Fl165Head(h, "fl.tree"); std::fprintf(h, " when=%s", tag);
    if (!p) { std::fprintf(h, " slot=%d absent\n", Fl165Slot()); std::fflush(h); return; }
    std::fprintf(h, " slot=%d model=%d pos=%.3f,%.3f,%.3f", Fl165Slot(), (int)p->m_nModelIndex, p->GetPosition().x, p->GetPosition().y, p->GetPosition().z);
    Fl165TreeRow(h, p); std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog165Moving() { // the ProcessControl pass of CWorld::Process: the order of the moving list
    if (!BootLog165On()) return;
    FILE* h = Fl165File(); const CPed* player = FindPlayerPed(-1);
    const CVehicle* pcar = player ? player->m_pVehicle : nullptr;
    int n = 0; int posSlot = -1, posCar609 = -1, posPlayer = -1, posPCar = -1;
    for (auto* e : CWorld::ms_listMovingEntityPtrs) {
        const CEntity* en = e; if (!en) { n++; continue; }
        if (en->GetIsTypePed() && Ch69Slot(static_cast<const CPed*>(en)) == Fl165Slot()) posSlot = n;
        if (en->GetIsTypeVehicle() && en->m_nModelIndex == 609) posCar609 = n;
        if (en == player) posPlayer = n;
        if (en == pcar) posPCar = n;
        n++;
    }
    Fl165Head(h, "fl.mov"); std::fprintf(h, " n=%d slot%d@%d car609@%d player@%d playerCar@%d (player model=%d inVeh=%d pcarModel=%d)\n", n, Fl165Slot(), posSlot, posCar609, posPlayer, posPCar, player ? (int)player->m_nModelIndex : -1, player ? (int)player->bInVehicle : -1, pcar ? (int)pcar->m_nModelIndex : -1);
    int i = 0;
    for (auto* e : CWorld::ms_listMovingEntityPtrs) {
        const CEntity* en = e;
        std::fprintf(h, "fl.mov.e rec=%d idx=%d ent=%s", LoadLogRecFrame(), i, en ? Pcm74Ent(en) : "null");
        if (en) {
            if (en->GetIsTypePed() && Ch69Slot(static_cast<const CPed*>(en)) == Fl165Slot()) std::fprintf(h, " <<SLOT");
            if (en->GetIsTypeVehicle() && en->m_nModelIndex == 609) std::fprintf(h, " <<M609");
            if (en == player) std::fprintf(h, " <<PLAYER");
            if (en == pcar) std::fprintf(h, " <<PLAYERCAR");
            std::fprintf(h, " type=%d removeFromWorld=%d", (int)en->GetType(), (int)en->m_bRemoveFromWorld);
        }
        std::fprintf(h, "\n"); i++;
    }
    std::fflush(h);
}
static void Fl165Ev(FILE* h, int evType, int pri, const CEntity* src, int taskType) {
    std::fprintf(h, " ev=%d pri=%d src=%s scriptTask=%d", evType, pri, Pcm74Ent(src), taskType);
}
void BootLog165Add(const CPed* ped, int evType, int pri, const CEntity* src, int taskType, int cntBefore, int cntAfter, bool bValid) { // CEventGroup::Add return
    if (!BootLog165Ped(ped)) return;
    FILE* h = Fl165File();
    Fl165Head(h, "fl.add"); Fl165Ev(h, evType, pri, src, taskType);
    std::fprintf(h, " accepted=%d count=%d->%d bValid=%d", cntAfter > cntBefore ? 1 : 0, cntBefore, cntAfter, (int)bValid);
    Fl165Callers(h, 2, 6); std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog165Keep(const CPlayerPed* pl) { // CPlayerPed::KeepAreaAroundPlayerClear entry
    if (!BootLog165On()) return;
    FILE* h = Fl165File(); auto& sc = const_cast<CPlayerPed*>(pl)->GetIntelligence()->GetPedScanner();
    int cnt[2] = {}; std::memcpy(cnt, sc.GetTimer(), 8);
    Fl165Head(h, "fl.keep");
    std::fprintf(h, " player=%s timerCount=%d timerPeriod=%d inVeh=%d veh=%s", Pcm74Ent(pl), cnt[0], cnt[1], (int)pl->bInVehicle, Pcm74Ent(pl->m_pVehicle));
    Fl165Callers(h, 2, 6); std::fprintf(h, "\n");
    int i = 0;
    for (CEntity* e : sc.m_apEntities) {
        std::fprintf(h, "fl.keep.scan rec=%d i=%d ent=%s", LoadLogRecFrame(), i++, e ? Pcm74Ent(e) : "null");
        if (e && e->GetIsTypePed()) {
            const auto* p = static_cast<const CPed*>(e);
            std::fprintf(h, " createdByGame=%d inVeh=%d alive=%d onScreen=%d keepTasks=%d", (int)p->IsCreatedBy(PED_GAME), (int)p->bInVehicle, (int)p->IsAlive(), (int)const_cast<CPed*>(p)->GetIsOnScreen(), (int)p->bKeepTasksAfterCleanUp);
            char b[160]; Fl165Chain(b, sizeof b, const_cast<CPed*>(p)->GetTaskManager().GetActiveTask()); std::fprintf(h, " task=%s", b);
        }
        std::fprintf(h, "\n");
    }
    std::fflush(h);
}
void BootLog165KeepSend(const CPed* target, const char* what) { // KeepAreaAroundPlayerClear: a decision about a scanned ped
    if (!target || !BootLog165On()) return;
    FILE* h = Fl165File(); Fl165Head(h, "fl.keep.act"); std::fprintf(h, " ent=%s act=%s\n", Pcm74Ent(target), what); std::fflush(h);
}
void BootLog165HE(bool exit, const CPed* ped, int curEv, int queued) { // CEventHandler::HandleEvents entry / exit
    if (!BootLog165Ped(ped)) return;
    FILE* h = Fl165File(); Fl165Head(h, exit ? "fl.he.exit" : "fl.he.enter");
    std::fprintf(h, " queued=%d curEvent=%d", queued, curEv);
    Fl165TreeRow(h, ped);
    if (!exit) Fl165Callers(h, 2, 6);
    std::fprintf(h, "\n"); std::fflush(h);
}

// BOOTLOG144 (log only, off by default, pure reads). See statehash.h.
static FILE* Rw144File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_RWLIST", f, init); }
static bool Rw144Win() {
    static const bool any = std::getenv("NOTSA_BOOTLOG_RWLIST") != nullptr;
    if (!any || !Rw144File() || !g_recording) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_RWLIST_REC", "29440-29446");
    return Boot30In(ranges, LoadLogRecFrame());
}
bool BootLog144On() { return Rw144Win(); }
static void Rw144Desc(char* b, size_t n, const CEntity* e) { // kind:poolSlot:mMODEL
    if (!e) { std::snprintf(b, n, "null"); return; }
    int slot = -1; const char* k = "ent";
    switch (e->GetType()) {
    case ENTITY_TYPE_BUILDING: k = "bld"; slot = (int)GetBuildingPool()->GetIndex(static_cast<CBuilding*>(const_cast<CEntity*>(e))); break;
    case ENTITY_TYPE_DUMMY: k = "dum"; slot = (int)GetDummyPool()->GetIndex(static_cast<CDummy*>(const_cast<CEntity*>(e))); break;
    case ENTITY_TYPE_OBJECT: k = "obj"; slot = (int)GetObjectPool()->GetIndex(static_cast<CObject*>(const_cast<CEntity*>(e))); break;
    case ENTITY_TYPE_PED: k = "ped"; slot = (int)GetPedPool()->GetIndex(static_cast<CPed*>(const_cast<CEntity*>(e))); break;
    case ENTITY_TYPE_VEHICLE: k = "veh"; slot = (int)GetVehiclePool()->GetIndex(static_cast<CVehicle*>(const_cast<CEntity*>(e))); break;
    default: break;
    }
    std::snprintf(b, n, "%s:%d:m%d", k, slot, (int)e->GetModelIndex());
}
static int Rw144RefCnt(const CEntity* e) { const auto* mi = CModelInfo::GetModelInfo(e->GetModelIndex()); return mi ? (int)mi->m_nRefCount : -1; }
static unsigned s_rw144Fc = ~0u; static int s_rw144Seq = 0;
static void Rw144Head(FILE* h, const char* tag) {
    const unsigned fc = (unsigned)CTimer::GetFrameCounter(); if (fc != s_rw144Fc) { s_rw144Fc = fc; s_rw144Seq = 0; }
    std::fprintf(h, "%s rec=%d fc=%u seq=%d", tag, LoadLogRecFrame(), fc, s_rw144Seq++);
}
int BootLog144LinkIdx(const void* linkV) { // index of the link from the head of ms_rwObjectInstances (0 = first after the head), -1 = off / not found
    if (!Rw144Win() || !linkV) return -1;
    const auto& L = CStreaming::ms_rwObjectInstances; int i = 0;
    for (const auto* l = L.usedListHead.next; l != &L.usedListTail && i < 20000; l = l->next, i++) if (l == linkV) return i;
    return -1;
}
void BootLog144Move(const char* op, const void* linkV, int idxBefore, int flag) {
    if (!Rw144Win()) return;
    FILE* h = Rw144File();
    const auto* l = static_cast<const CLink<CEntity*>*>(linkV);
    Rw144Head(h, "rw.move");
    char d[64]; Rw144Desc(d, sizeof d, l ? l->data : nullptr);
    const bool relAtHead = CStreaming::ms_renderEntityLink == &CStreaming::ms_rwObjectInstances.usedListHead;
    std::fprintf(h, " op=%s ent=%s idxBefore=%d idxAfter=%d flag=%d rel=%d", op, d, idxBefore, BootLog144LinkIdx(linkV), flag, relAtHead ? -1 : BootLog144LinkIdx(CStreaming::ms_renderEntityLink));
    Iso143Caller(h, 1, 5); std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog144Del(const CEntity* e, int posFromTail, bool bNotOnScreen, int streamingFlags, const char* outcome, int onScr, int inArea, float dist, float drawR, float modelR, float farPlane, int inList, int flagsHit, int contact) {
    if (!Rw144Win()) return;
    FILE* h = Rw144File();
    Rw144Head(h, "rw.del");
    char d[64]; Rw144Desc(d, sizeof d, e);
    std::fprintf(h, " pos=%d ent=%s args(nos=%d,sf=%08x) ren=%d dd=%d rc=%d loading=%d onScr=%d inArea=%d dist=%.9g drawR=%.9g modelR=%.9g far=%.9g inList=%d flagsHit=%d contact=%d out=%s\n",
        posFromTail, d, (int)bNotOnScreen, (unsigned)streamingFlags, (int)e->m_bImBeingRendered, (int)e->m_bStreamingDontDelete, Rw144RefCnt(e), (int)CStreaming::ms_bLoadingScene, onScr, inArea,
        (double)dist, (double)drawR, (double)modelR, (double)farPlane, inList, flagsHit, contact, outcome);
    std::fflush(h);
}
void BootLog144DelPost(const CEntity* e, int posFromTail) {
    if (!Rw144Win()) return;
    FILE* h = Rw144File(); Rw144Head(h, "rw.del.post");
    char d[64]; Rw144Desc(d, sizeof d, e);
    std::fprintf(h, " pos=%d ent=%s rcAfter=%d rwObj=%d removeModel=%d\n", posFromTail, d, Rw144RefCnt(e), e->GetRwObject() ? 1 : 0, Rw144RefCnt(e) == 0 ? 1 : 0); std::fflush(h);
}
void BootLog144Frame() { // end of the frame (OnFrame): the whole ms_rwObjectInstances, head -> tail
    if (!Rw144Win()) return;
    FILE* h = Rw144File();
    const auto& L = CStreaming::ms_rwObjectInstances; int n = 0;
    for (const auto* l = L.usedListHead.next; l != &L.usedListTail && n < 20000; l = l->next) n++;
    Rw144Head(h, "rw.dump");
    std::fprintf(h, " n=%d renderLinkIdx=%d fmt=idx:kind:poolSlot:mMODEL:ren:dd:refcnt idx0=head(MRU) idx%d=tail :", n, BootLog144LinkIdx(CStreaming::ms_renderEntityLink), n - 1);
    char d[64]; int i = 0;
    for (const auto* l = L.usedListHead.next; l != &L.usedListTail && i < 20000; l = l->next, i++) {
        const CEntity* e = l->data; Rw144Desc(d, sizeof d, e);
        std::fprintf(h, " %d:%s:%d:%d:%d", i, d, (int)e->m_bImBeingRendered, (int)e->m_bStreamingDontDelete, Rw144RefCnt(e));
    }
    std::fprintf(h, "\n"); std::fflush(h);
}

// BOOTLOG149 (log only, off by default, pure reads). See statehash.h.
static FILE* Lod149File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_LOD149", f, init); }
static bool Lod149Win() {
    static const bool any = std::getenv("NOTSA_BOOTLOG_LOD149") != nullptr;
    if (!any || !Lod149File() || !g_recording) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_LOD149_REC", "2-2");
    return Boot30In(ranges, LoadLogRecFrame());
}
static bool Lod149Focus(const CEntity* e) {
    static const std::vector<int> models = [] {
        std::vector<int> v; const char* s = std::getenv("NOTSA_BOOTLOG_LOD149_MODEL"); if (!s || !*s) s = "714,710,620,673,17535";
        for (const char* p = s; *p;) { int m = 0; if (std::sscanf(p, "%d", &m) == 1) v.push_back(m); while (*p && *p != ',') p++; if (*p) p++; }
        return v; }();
    if (!e) return false;
    const int m = (int)e->GetModelIndex();
    for (int x : models) if (x == m) return true;
    return false;
}
static std::map<const CEntity*, unsigned> s_lod149Src; static bool s_lod149InProc = false; static int s_lod149Added = 0, s_lod149Seq = 0; static unsigned s_lod149Fc = ~0u;
bool BootLog149On() { return Lod149Win(); }
void BootLog149Begin() { s_lod149Src.clear(); s_lod149InProc = false; s_lod149Added = 0; }
void BootLog149Tag(const CEntity* e, unsigned bit) {
    if (!e || !Lod149Win()) return;
    if (s_lod149InProc && (bit & 7u)) { bit |= 32u; s_lod149Added++; }
    s_lod149Src[e] |= bit;
}
static void Lod149Row(FILE* h, const char* tag) {
    const unsigned fc = (unsigned)CTimer::GetFrameCounter(); if (fc != s_lod149Fc) { s_lod149Fc = fc; s_lod149Seq = 0; }
    std::fprintf(h, "%s rec=%d fc=%u seq=%d", tag, LoadLogRecFrame(), fc, s_lod149Seq++);
}
static void Lod149State(FILE* h, const CEntity* ce) {
    CEntity* e = const_cast<CEntity*>(ce);
    char d[64]; Rw144Desc(d, sizeof d, e);
    CEntity* lod = e->GetLod(); if (((uintptr_t)lod & 0xFFFFFFFFull) == 0xFFFFFFFFull || (uintptr_t)lod < 0x10000) lod = nullptr; // unresolved m_nLodIndex (-1) / null
    char ld[64]; Rw144Desc(ld, sizeof ld, lod);
    const auto* mi = CModelInfo::GetModelInfo(e->GetModelIndex());
    std::fprintf(h, " ent=%s vis=%d lod=%s lodNC=%d lodNCR=%d nc=%d ncr=%d big=%d fade=%d drawLast=%d uw=%d slow=%d miAlpha=%d rw=%d",
        d, (int)e->m_bIsVisible, ld, lod ? (int)lod->GetNumLodChildren() : -1, lod ? (int)lod->GetNumLodChildrenRendered() : -1,
        (int)e->GetNumLodChildren(), (int)e->GetNumLodChildrenRendered(), (int)e->m_bIsBIGBuilding, (int)e->m_bDistanceFade, (int)e->m_bDrawLast, (int)e->m_bUnderwater,
        (int)e->m_bDisplayedSuperLowLOD, mi ? (int)mi->m_nAlpha : -1, e->GetRwObject() ? 1 : 0);
}
void BootLog149ProcBegin(int n) {
    if (!Lod149Win()) return;
    FILE* h = Lod149File(); s_lod149InProc = true; s_lod149Added = 0;
    Lod149Row(h, "lod.proc.begin"); std::fprintf(h, " n=%d entries:", n);
    for (auto* it = CRenderer::GetLodRenderListBase(); it != CRenderer::ms_pLodRenderList; it++) { char d[64]; Rw144Desc(d, sizeof d, it->entity); std::fprintf(h, " %s", d); }
    std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog149ProcEnd(int nAfter) {
    if (!Lod149Win()) return;
    FILE* h = Lod149File(); Lod149Row(h, "lod.proc.end"); std::fprintf(h, " n=%d appended=%d\n", nAfter, s_lod149Added); std::fflush(h); s_lod149InProc = false;
}
void BootLog149ProcStep(const char* step, const CEntity* e) { // one row per decision for the focus models
    if (!Lod149Win() || !Lod149Focus(e)) return;
    FILE* h = Lod149File(); Lod149Row(h, "lod.proc"); std::fprintf(h, " step=%s", step); Lod149State(h, e); std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog149Render(const CEntity* e, bool hasLink) { // CEntity::Render (the render rows), after the RpClumpRender
    if (!Lod149Win() || !e) return;
    FILE* h = Lod149File(); Lod149Row(h, "lod.row");
    Lod149State(h, e);
    const auto it = s_lod149Src.find(e); const unsigned b = it == s_lod149Src.end() ? 0u : it->second;
    std::fprintf(h, " link=%d src=", hasLink ? 1 : 0);
    static const char* const names[] = { "visible", "vislod", "alpha", "invisible", "lodlist", "proc", "alpha750", "alpha1008", "fade", "uw" };
    bool any = false;
    for (int i = 0; i < 10; i++) if (b & (1u << i)) { std::fprintf(h, "%s%s", any ? "+" : "", names[i]); any = true; }
    if (!any) std::fprintf(h, "other");
    Iso143Caller(h, 1, 4);
    std::fprintf(h, "\n"); std::fflush(h);
}

// BOOTLOG145 (log only, off by default, pure reads). See statehash.h.
static FILE* Pre145File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_PRE145", f, init); }
static bool Pre145Win() {
    static const bool any = std::getenv("NOTSA_BOOTLOG_PRE145") != nullptr;
    if (!any || !Pre145File() || !g_recording) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_PRE145_REC", "15180-15188");
    return Boot30In(ranges, LoadLogRecFrame());
}
bool BootLog145On() { return Pre145Win(); }
static bool Pre145Any() { static const bool any = std::getenv("NOTSA_BOOTLOG_PRE145") != nullptr; return any && Pre145File(); }
static bool Pre145IsPlayer(const CEntity* e) {
    if (!e || !e->GetIsTypePed()) return false;
    return e == (const CEntity*)FindPlayerPed(0) || e->GetModelIndex() == 0;
}
static void Pre145Desc(char* b, size_t n, const CEntity* e) {
    if (!e) { std::snprintf(b, n, "null"); return; }
    int slot = -1; const char* k = "ent";
    switch (e->GetType()) {
    case ENTITY_TYPE_BUILDING: k = "bld"; slot = (int)GetBuildingPool()->GetIndex(static_cast<CBuilding*>(const_cast<CEntity*>(e))); break;
    case ENTITY_TYPE_DUMMY: k = "dum"; slot = (int)GetDummyPool()->GetIndex(static_cast<CDummy*>(const_cast<CEntity*>(e))); break;
    case ENTITY_TYPE_OBJECT: k = "obj"; slot = (int)GetObjectPool()->GetIndex(static_cast<CObject*>(const_cast<CEntity*>(e))); break;
    case ENTITY_TYPE_PED: k = "ped"; slot = (int)GetPedPool()->GetIndex(static_cast<CPed*>(const_cast<CEntity*>(e))); break;
    case ENTITY_TYPE_VEHICLE: k = "veh"; slot = (int)GetVehiclePool()->GetIndex(static_cast<CVehicle*>(const_cast<CEntity*>(e))); break;
    default: break;
    }
    std::snprintf(b, n, "%s:%d:m%d", k, slot, (int)e->GetModelIndex());
}
// The sub-tests of CEntity::HasPreRenderEffects (0x532B70), each evaluated separately (pure reads).
static void Pre145Tests(FILE* h, const CEntity* ce) {
    auto* e = const_cast<CEntity*>(ce);
    const int m = (int)e->GetModelIndex();
    auto* mi = CModelInfo::GetModelInfo(m);
    if (!mi) { std::fprintf(h, " mi=null"); return; }
    std::fprintf(h, " mi=%p miFlags12=%04x flags&7800=%04x n2dfx=%d sway=%d crane=%d", (void*)mi, (unsigned)mi->m_nFlags, (unsigned)(mi->m_nFlags & 0x7800), (int)mi->m_n2dfxCount, (int)mi->SwaysInWind(), (int)mi->IsCrane());
    struct { const char* n; int v; } sp[] = {
        {"COLLECTABLE1", (int)ModelIndices::MI_COLLECTABLE1.get()}, {"MONEY", (int)ModelIndices::MI_MONEY.get()}, {"CARMINE", (int)ModelIndices::MI_CARMINE.get()}, {"NAUTICALMINE", (int)ModelIndices::MI_NAUTICALMINE.get()},
        {"BRIEFCASE", (int)ModelIndices::MI_BRIEFCASE.get()}, {"BEACHBALL", (int)ModelIndices::MI_BEACHBALL.get()}, {"MAGNOCRANE_HOOK", (int)ModelIndices::MI_MAGNOCRANE_HOOK.get()}, {"WRECKING_BALL", (int)ModelIndices::MI_WRECKING_BALL.get()},
        {"CRANE_MAGNET", (int)ModelIndices::MI_CRANE_MAGNET.get()}, {"MINI_MAGNET", (int)ModelIndices::MI_MINI_MAGNET.get()}, {"CRANE_HARNESS", (int)ModelIndices::MI_CRANE_HARNESS.get()}, {"WINDSOCK", (int)ModelIndices::MI_WINDSOCK.get()},
        {"FLARE", (int)ModelIndices::MI_FLARE.get()}, {"SLIGHT1", (int)ModelIndices::MI_SINGLESTREETLIGHTS1.get()}, {"SLIGHT2", (int)ModelIndices::MI_SINGLESTREETLIGHTS2.get()}, {"SLIGHT3", (int)ModelIndices::MI_SINGLESTREETLIGHTS3.get()},
        {"DSLIGHT", (int)ModelIndices::MI_DOUBLESTREETLIGHTS.get()}, {"MISSILE", (int)MODEL_MISSILE}, {"GRENADE", (int)MODEL_GRENADE}, {"MOLOTOV", (int)MODEL_MOLOTOV}, };
    static bool dumped = false;
    if (!dumped) { dumped = true; std::fprintf(h, "\n pre145.modelindices:"); for (auto& s : sp) std::fprintf(h, " %s=%d", s.n, s.v); std::fprintf(h, "\n pre145.cont:"); }
    std::fprintf(h, " specialMatch=[");
    bool any = false; for (auto& s : sp) if (s.v == (m & 0xFFFF)) { std::fprintf(h, "%s%s", any ? "," : "", s.n); any = true; }
    std::fprintf(h, "] glass=%d pickupObj=%d trafficLight=%d", (int)CGlass::IsObjectGlass(e), (int)(e->GetIsTypeObject() && e->AsObject()->objectFlags.bIsPickup), (int)CTrafficLights::IsMITrafficLight(m));
    std::fprintf(h, " fx=[");
    for (int i = 0; i < (int)mi->m_n2dfxCount && i < 64; i++) std::fprintf(h, "%s%d", i ? "," : "", (int)mi->Get2dEffect(i)->m_Type);
    std::fprintf(h, "] hpre=%d", (int)e->HasPreRenderEffects());
}
static void Pre145Row(const char* tag, const char* where, const CEntity* e, int callerSkip) {
    FILE* h = Pre145File(); char d[64]; Pre145Desc(d, sizeof d, e);
    Iso143Fc();
    std::fprintf(h, "pre145.%s where=%s rec=%d fc=%u ent=%s@%llx type=%d model=%d player=%d flags=%08x hasPreRender=%d offscreen=%d", tag, where, LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), d, (unsigned long long)(uintptr_t)e, (int)e->GetType(), (int)e->GetModelIndex(), (int)(e == (const CEntity*)FindPlayerPed(0)), (unsigned)e->m_nFlags, (int)e->m_bHasPreRenderEffects, (int)e->m_bOffscreen);
    Pre145Tests(h, e);
    if (callerSkip >= 0) Iso143Caller(h, callerSkip, 8);
    std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog145Set(const char* site, const CEntity* e, int newV) { // before an assignment of m_bHasPreRenderEffects; newV -1 = HasPreRenderEffects() (pure)
    if (!Pre145Any() || !Pre145IsPlayer(e)) return;
    FILE* h = Pre145File();
    const int nv = newV < 0 ? (int)const_cast<CEntity*>(e)->HasPreRenderEffects() : newV;
    std::fprintf(h, "pre145.set site=%s old=%d new=%d\n", site, (int)e->m_bHasPreRenderEffects, nv);
    Pre145Row("setrow", site, e, 2);
}
void BootLog145Mark(const char* where, const CEntity* e) { // player flag state at a point (any frame)
    if (!Pre145Any() || !Pre145IsPlayer(e)) return;
    Pre145Row("mark", where, e, 2);
}
void BootLog145Invis(const CEntity* e) { // entity added to ms_aInVisibleEntityPtrs
    if (!Pre145Win()) return;
    Pre145Row("invis.add", "ConstructRenderList", e, -1);
}
void BootLog145Frame(CEntity* const* p, size_t n) { // CRenderer::PreRender entry: the player row + the invisible list composition
    if (!Pre145Win()) return;
    FILE* h = Pre145File(); Iso143Fc();
    if (auto* pl = FindPlayerPed(0)) Pre145Row("player", "PreRender", pl, -1);
    std::fprintf(h, "pre145.invlist rec=%d fc=%u n=%zu :", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), n);
    char d[64];
    for (size_t i = 0; i < n; i++) { Pre145Desc(d, sizeof d, p[i]); std::fprintf(h, " %zu=%s@%llx", i, d, (unsigned long long)(uintptr_t)p[i]); }
    std::fprintf(h, "\n"); std::fflush(h);
}

// BOOTLOG115 (log only, off by default, pure reads / counters). See statehash.h.
static FILE* Pre115File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_PRER", f, init); }
static bool Pre115Win() {
    static const bool any = std::getenv("NOTSA_BOOTLOG_PRER") != nullptr;
    if (!any || !Pre115File() || !g_recording) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_PRER_REC", "6778-6780");
    return Boot30In(ranges, LoadLogRecFrame());
}
static int s_pre115Depth = 0;
static void Pre115Head(FILE* h, const char* kind, const char* tag) {
    static unsigned lastFc = ~0u; static int seq = 0; const unsigned fc = (unsigned)CTimer::GetFrameCounter(); if (fc != lastFc) { lastFc = fc; seq = 0; }
    std::fprintf(h, "%s rec=%d fc=%u seq=%d d=%d isoRand=%llu isoTot=%llu lcg=%08x %s", kind, LoadLogRecFrame(), fc, seq++, s_pre115Depth, (unsigned long long)g_isoRand114, (unsigned long long)g_isoRandTot114, (unsigned)RngState(), tag);
}
#ifdef _WIN32
__declspec(noinline)
#else
__attribute__((noinline))
#endif
void BootLog115Draw(uint32_t stateBefore) { // called from RandHook for a draw inside a RandIsolate scope, before the counter is incremented
    if (Iso143Win()) {
        FILE* ih = Iso143File(); Iso143Fc();
        char d[64]; const auto* top = s_iso143N > 0 ? &s_iso143Stack[s_iso143N - 1] : nullptr;
        if (top) Iso143Desc(d, sizeof d, top->e);
        std::fprintf(ih, "iso.d rec=%d fc=%u ord=%llu frameIso=%llu val=%u lcgBefore=%08x depth=%d cur=%s", LoadLogRecFrame(), s_iso143Fc, (unsigned long long)g_isoRandTot114, (unsigned long long)g_isoRand114,
            (unsigned)(((stateBefore * 214013u + 2531011u) >> 16) & 0x7FFF), (unsigned)stateBefore, s_iso143N, top ? "" : "none");
        if (top) std::fprintf(ih, "%s/%s/seq%d", top->tag, d, top->seq);
        std::fprintf(ih, " stack=");
        for (int i = 0; i < s_iso143N; i++) { Iso143Desc(d, sizeof d, s_iso143Stack[i].e); std::fprintf(ih, "%s%s:%s", i ? ">" : "", s_iso143Stack[i].tag, d); }
        Iso143Caller(ih, 2, 14); std::fprintf(ih, "\n"); std::fflush(ih);
    }
    if (!Pre115Win()) return;
    FILE* h = Pre115File();
    Pre115Head(h, "D", "draw");
    std::fprintf(h, " val=%u", (unsigned)(((stateBefore * 214013u + 2531011u) >> 16) & 0x7FFF));
#ifdef _WIN32
    static const uintptr_t base = (uintptr_t)&StableId;
    void* bt[16] = {}; const USHORT c = RtlCaptureStackBackTrace(2, 12, bt, nullptr);
    std::fprintf(h, " callers=");
    for (USHORT i = 0; i < c; i++) std::fprintf(h, "%s%llx", i ? "," : "", (unsigned long long)((uintptr_t)bt[i] - base));
#endif
    std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog115Cond(const char* tag, const CEntity* e, const char* names, std::initializer_list<float> v) {
    if (!Pre115Win()) return;
    FILE* h = Pre115File();
    Pre115Head(h, "C", tag); Ug114Ent(h, "e", e);
    std::fprintf(h, " args(%s)=", names);
    bool first = true;
    for (float f : v) { std::fprintf(h, "%s%08x/%.9g", first ? "" : ",", std::bit_cast<uint32_t>(f), (double)f); first = false; }
    std::fprintf(h, "\n"); std::fflush(h);
}
Pre115Scope::Pre115Scope(const char* tag, const CEntity* e) : tag(tag), e(e), isoBefore(g_isoRand114), totBefore(g_isoRandTot114), lcgBefore(RngState()), on(Pre115Win()), iso(Iso143Win() || BootLog163Win()) {
    if (on) s_pre115Depth++;
    if (iso && s_iso143N < 16) { Iso143Fc(); s_iso143Stack[s_iso143N++] = { tag, e, s_iso143Seq++ }; } else iso = false;
}
Pre115Scope::~Pre115Scope() {
    if (iso) { // BOOTLOG143: pre.ent row at scope exit (nested scopes come out before their parent; seq = entry order within the frame)
        const Iso143Frame fr = s_iso143Stack[--s_iso143N];
        FILE* ih = Iso143File();
        if (ih) {
            char d[64]; Iso143Desc(d, sizeof d, e);
            std::fprintf(ih, "pre.ent rec=%d fc=%u seq=%d list=%s ent=%s@%llx depth=%d isoBefore=%llu isoAfter=%llu draws=%llu lcgBefore=%08x lcgAfter=%08x\n", LoadLogRecFrame(), s_iso143Fc, fr.seq, tag, d, (unsigned long long)(uintptr_t)e, s_iso143N,
                (unsigned long long)totBefore, (unsigned long long)g_isoRandTot114, (unsigned long long)(g_isoRandTot114 - totBefore), (unsigned)lcgBefore, (unsigned)RngState());
            std::fflush(ih);
        }
    }
    if (!on) return;
    s_pre115Depth--;
    FILE* h = Pre115File(); if (!h) return;
    Pre115Head(h, "R", tag); Ug114Ent(h, "e", e);
    std::fprintf(h, " isoBefore=%llu isoAfter=%llu draws=%llu lcgBefore=%08x", (unsigned long long)isoBefore, (unsigned long long)g_isoRand114, (unsigned long long)(g_isoRandTot114 - totBefore), (unsigned)lcgBefore);
    char st[200]; Sh12Stack(st, sizeof st, 1); std::fprintf(h, " callers=%s\n", st); std::fflush(h);
}

// BOOTLOG116 (log only, off by default, pure reads). See statehash.h.
static FILE* Fric116File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_FRIC", f, init); }
static bool Fric116Win() {
    static const bool any = std::getenv("NOTSA_BOOTLOG_FRIC") != nullptr;
    if (!any || !Fric116File() || !g_recording) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_FRIC_REC", "7310-7312");
    return Boot30In(ranges, LoadLogRecFrame());
}
static bool Fric116Ped(const CEntity* e) {
    if (!e || !e->GetIsTypePed()) return false;
    const int s = (int)GetPedPool()->GetIndex(static_cast<CPed*>(const_cast<CEntity*>(e)));
    return s == 13 || s == 14;
}
static void Fric116Ent(FILE* h, const char* n, const CEntity* e) {
    Ug114Ent(h, n, e);
    if (e && (e->GetIsTypePed() || e->GetIsTypeVehicle() || e->GetIsTypeObject())) {
        const auto* ph = static_cast<const CPhysical*>(e);
        Boot30F(h, (std::string(n) + ".mass").c_str(), ph->m_fMass); Boot30F(h, (std::string(n) + ".tmass").c_str(), ph->m_fTurnMass);
        std::fprintf(h, " %s.flags=nTurn%d,nColForce%d,static%d", n, (int)ph->physicalFlags.bDisableTurnForce, (int)ph->physicalFlags.bDisableCollisionForce, e->m_bIsStatic ? 1 : 0);
    }
}
void BootLog116Row(const char* tag, const CEntity* a, const CEntity* b, const char* names, std::initializer_list<float> v, bool callers) {
    if (!Fric116Win() || !(Fric116Ped(a) || Fric116Ped(b))) return;
    FILE* h = Fric116File();
    static unsigned lastFc = ~0u; static int seq = 0; const unsigned fc = (unsigned)CTimer::GetFrameCounter(); if (fc != lastFc) { lastFc = fc; seq = 0; }
    std::fprintf(h, "Z rec=%d fc=%u seq=%d ts=%.9g %s", LoadLogRecFrame(), fc, seq++, (double)CTimer::GetTimeStep(), tag);
    Fric116Ent(h, "this", a); Fric116Ent(h, "other", b);
    if (names) {
        std::fprintf(h, " args(%s)=", names);
        bool first = true;
        for (float f : v) { std::fprintf(h, "%s%08x/%.9g", first ? "" : ",", std::bit_cast<uint32_t>(f), (double)f); first = false; }
    }
    if (callers) { char st[300]; Sh12Stack(st, sizeof st, 2); std::fprintf(h, " callers=%s", st); }
    std::fprintf(h, "\n"); std::fflush(h);
}

// BOOTLOG117 / 118 (log only, off by default, pure reads). See statehash.h.
static FILE* Misc117File(const char* env, FILE*& f, bool& init) { return Boot8File(env, f, init); }
static bool Misc117Win(const char* env, const char* recEnv, const char* def, bool& anyInit, bool& any, std::vector<std::pair<int, int>>& ranges) {
    if (!anyInit) { anyInit = true; any = std::getenv(env) != nullptr; ranges = Boot30Ranges(recEnv, def); }
    return any && g_recording && Boot30In(ranges, LoadLogRecFrame());
}
static void Misc117Row(FILE* h, char kind, const char* tag, const char* names, std::initializer_list<float> v, bool callers) {
    static unsigned lastFc = ~0u; static int seq = 0; const unsigned fc = (unsigned)CTimer::GetFrameCounter(); if (fc != lastFc) { lastFc = fc; seq = 0; }
    std::fprintf(h, "%c rec=%d fc=%u seq=%d rand=%llu lcg=%08x %s", kind, LoadLogRecFrame(), fc, seq++, (unsigned long long)RandCount(), (unsigned)RngState(), tag);
    if (names) {
        std::fprintf(h, " args(%s)=", names);
        bool first = true;
        for (float f : v) { std::fprintf(h, "%s%08x/%.9g", first ? "" : ",", std::bit_cast<uint32_t>(f), (double)f); first = false; }
    }
    if (callers) { char st[300]; Sh12Stack(st, sizeof st, 2); std::fprintf(h, " callers=%s", st); }
    std::fprintf(h, "\n"); std::fflush(h);
}
bool BootLog117On() {
    static FILE* f = nullptr; static bool init = false; static bool ai = false, any = false; static std::vector<std::pair<int, int>> ranges;
    return Misc117File("NOTSA_BOOTLOG_PLANT", f, init) && Misc117Win("NOTSA_BOOTLOG_PLANT", "NOTSA_BOOTLOG_PLANT_REC", "14639-14641", ai, any, ranges);
}
void BootLog117Row(const char* tag, const char* names, std::initializer_list<float> v, bool callers) {
    if (!BootLog117On()) return;
    static FILE* f = nullptr; static bool init = false;
    Misc117Row(Misc117File("NOTSA_BOOTLOG_PLANT", f, init), 'Q', tag, names, v, callers);
}
bool BootLog118On() {
    static FILE* f = nullptr; static bool init = false; static bool ai = false, any = false; static std::vector<std::pair<int, int>> ranges;
    return Misc117File("NOTSA_BOOTLOG_STEER", f, init) && Misc117Win("NOTSA_BOOTLOG_STEER", "NOTSA_BOOTLOG_STEER_REC", "3872-3873", ai, any, ranges);
}
void BootLog118Row(const char* tag, const CEntity* veh, const char* names, std::initializer_list<float> v, bool callers) {
    if (!BootLog118On()) return;
    static FILE* f = nullptr; static bool init = false;
    FILE* h = Misc117File("NOTSA_BOOTLOG_STEER", f, init);
    char t[160]; int slot = -1, model = -1;
    if (veh && veh->GetIsTypeVehicle()) { slot = (int)GetVehiclePool()->GetIndex(static_cast<CVehicle*>(const_cast<CEntity*>(veh))); model = (int)veh->GetModelIndex(); }
    if (slot != 24) return; // vehicle pool slot 24 only
    std::snprintf(t, sizeof t, "%s veh=slot%d:m%d", tag, slot, model);
    Misc117Row(h, 'S', t, names, v, callers);
}

// BOOTLOG119 radio / BOOTLOG120 boat (log only, off by default, pure reads). See statehash.h.
static FILE* Radio119File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_RADIO", f, init); }
bool BootLog119On(bool always) {
    if (!Radio119File()) return false;
    if (always) return true;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_RADIO_REC", "7640-7660,10420-10440");
    return g_recording && Boot30In(ranges, LoadLogRecFrame());
}
void BootLog119Radio(const char* tag, bool always, const char* names, std::initializer_list<long long> v, bool callers) {
    if (!BootLog119On(always)) return;
    FILE* h = Radio119File();
    static unsigned lastFc = ~0u; static int seq = 0; const unsigned fc = (unsigned)CTimer::GetFrameCounter(); if (fc != lastFc) { lastFc = fc; seq = 0; }
    std::fprintf(h, "R%s rec=%d fc=%u seq=%d rand=%llu lcg=%08x %s", always ? "b" : "", g_recording ? LoadLogRecFrame() : -1, fc, seq++, (unsigned long long)RandCount(), (unsigned)RngState(), tag);
    const char* n = names;
    for (const long long x : v) {
        const char* e = n; while (*e && *e != ',') e++;
        std::fprintf(h, " %.*s=%lld", (int)(e - n), n, x);
        n = *e ? e + 1 : e;
    }
    if (callers) { char st[300]; Sh12Stack(st, sizeof st, 2); std::fprintf(h, " callers=%s", st); }
    std::fprintf(h, "\n"); std::fflush(h);
}
static FILE* Boat120File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_BOAT", f, init); }
void BootLog120Boat(const char* tag, const CEntity* veh, const char* names, std::initializer_list<float> v) {
    if (!Boat120File() || !g_recording) return;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_BOAT_REC", "13658-13660");
    if (!Boot30In(ranges, LoadLogRecFrame())) return;
    if (!veh || !veh->GetIsTypeVehicle()) return;
    const int slot = (int)GetVehiclePool()->GetIndex(static_cast<CVehicle*>(const_cast<CEntity*>(veh)));
    if (slot != 13) return;
    const auto* ph = static_cast<const CPhysical*>(veh);
    FILE* h = Boat120File();
    static unsigned lastFc = ~0u; static int seq = 0; const unsigned fc = (unsigned)CTimer::GetFrameCounter(); if (fc != lastFc) { lastFc = fc; seq = 0; }
    std::fprintf(h, "T rec=%d fc=%u seq=%d rand=%llu %s", LoadLogRecFrame(), fc, seq++, (unsigned long long)RandCount(), tag);
    const auto p3 = [&](const char* n, const CVector& c) { std::fprintf(h, " %s=%08x,%08x,%08x/%.9g,%.9g,%.9g", n, std::bit_cast<uint32_t>(c.x), std::bit_cast<uint32_t>(c.y), std::bit_cast<uint32_t>(c.z), (double)c.x, (double)c.y, (double)c.z); };
    p3("ts", ph->m_vecTurnSpeed); p3("mv", ph->m_vecMoveSpeed);
    if (names) {
        const char* n = names;
        for (const float f : v) {
            const char* e = n; while (*e && *e != ',') e++;
            std::fprintf(h, " %.*s=%08x/%.9g", (int)(e - n), n, std::bit_cast<uint32_t>(f), (double)f);
            n = *e ? e + 1 : e;
        }
    }
    std::fprintf(h, "\n"); std::fflush(h);
}

// BOOTLOG121 (log only, off by default, pure reads). See statehash.h.
static FILE* Bl121File(int which) {
    static FILE* f[13] = {}; static bool init[13] = {};
    static const char* const envs[13] = { "NOTSA_BOOTLOG_GUNCTL", "NOTSA_BOOTLOG_ATTR", "NOTSA_BOOTLOG_OBJ", "NOTSA_BOOTLOG_VDMG", "NOTSA_BOOTLOG_EXPCHK", "NOTSA_BOOTLOG_MEM", "NOTSA_BOOTLOG_GCCC", "NOTSA_BOOTLOG_IPL", "NOTSA_BOOTLOG_TRACE", "NOTSA_BOOTLOG_PHYS", "NOTSA_BOOTLOG_COLL", "NOTSA_BOOTLOG_LLIST", "NOTSA_BOOTLOG_SPH" };
    return Boot8File(envs[which], f[which], init[which]);
}
bool BootLog121On(int which, bool always) {
    if (!Bl121File(which)) return false;
    if (always) return true;
    static const char* const recs[13] = { "NOTSA_BOOTLOG_GUNCTL_REC", "NOTSA_BOOTLOG_ATTR_REC", "NOTSA_BOOTLOG_OBJ_REC", "NOTSA_BOOTLOG_VDMG_REC", "NOTSA_BOOTLOG_EXPCHK_REC", "NOTSA_BOOTLOG_MEM_REC", "NOTSA_BOOTLOG_GCCC_REC", "NOTSA_BOOTLOG_IPL_REC", "NOTSA_BOOTLOG_TRACE_REC", "NOTSA_BOOTLOG_PHYS_REC", "NOTSA_BOOTLOG_COLL_REC", "NOTSA_BOOTLOG_LLIST_REC", "NOTSA_BOOTLOG_SPH_REC" };
    static const char* const defs[13] = { "14630-14672", "1290-1301", "7440-7451", "8860-8862", "0-999999", "2160-2162", "11080-11082", "2160-2162", "6736-6736", "14585-14585", "14703-14712", "25697-25697", "6735-6736" };
    static std::vector<std::pair<int, int>> ranges[13]; static bool rinit[13] = {};
    if (!rinit[which]) { rinit[which] = true; ranges[which] = Boot30Ranges(recs[which], defs[which]); }
    return g_recording && Boot30In(ranges[which], LoadLogRecFrame());
}
bool BootLog121PedSlot(const CEntity* e, int slot) {
    return e && e->GetIsTypePed() && (int)GetPedPool()->GetIndex(static_cast<CPed*>(const_cast<CEntity*>(e))) == slot;
}
bool BootLog121ObjWant(const CEntity* e) {
    if (!e || e->m_nModelIndex != 717) return false;
    const auto& p = e->GetPosition();
    return std::fabs(p.x - 1500.289f) < 2.f && std::fabs(p.y + 1418.703f) < 2.f;
}
void BootLog121Chains(const CPed* ped, char* b, size_t n) {
    size_t o = 0; b[0] = 0; if (!ped) return;
    auto& tm = const_cast<CPed*>(ped)->GetIntelligence()->GetTaskManager();
    auto chain = [&](CTask* t) { for (int d = 0; t && d < 8 && o + 16 < n; t = t->GetSubTask(), d++) o += (size_t)std::snprintf(b + o, n - o, "%s%d", d ? ">" : "", (int)t->GetTaskType()); };
    for (int i = 0; i < TASK_PRIMARY_MAX; i++) if (tm.m_aPrimaryTasks[i] && o + 16 < n) { o += (size_t)std::snprintf(b + o, n - o, " p%d=", i); chain(tm.m_aPrimaryTasks[i]); }
    for (int i = 0; i < TASK_SECONDARY_MAX; i++) if (tm.m_aSecondaryTasks[i] && o + 16 < n) { o += (size_t)std::snprintf(b + o, n - o, " s%d=", i); chain(tm.m_aSecondaryTasks[i]); }
}
void BootLog121RwMat(const void* rwMatrix, char* b, size_t n) {
    if (!rwMatrix) { std::snprintf(b, n, "null"); return; }
    const auto* m = static_cast<const RwMatrix*>(rwMatrix);
    const auto f = [](float x) { return std::bit_cast<uint32_t>(x); };
    std::snprintf(b, n, "right=%08x,%08x,%08x up=%08x,%08x,%08x/%.9g,%.9g,%.9g at=%08x,%08x,%08x/%.9g,%.9g,%.9g pos=%08x,%08x,%08x flags=%x",
        f(m->right.x), f(m->right.y), f(m->right.z), f(m->up.x), f(m->up.y), f(m->up.z), (double)m->up.x, (double)m->up.y, (double)m->up.z,
        f(m->at.x), f(m->at.y), f(m->at.z), (double)m->at.x, (double)m->at.y, (double)m->at.z, f(m->pos.x), f(m->pos.y), f(m->pos.z), (unsigned)m->flags);
}
void BootLog121EntStr(const CEntity* e, const char* n, char* b, size_t sz) {
    if (!e) { std::snprintf(b, sz, "%s=null", n); return; }
    int slot = -1;
    if (e->GetIsTypePed()) slot = (int)GetPedPool()->GetIndex(static_cast<CPed*>(const_cast<CEntity*>(e)));
    else if (e->GetIsTypeVehicle()) slot = (int)GetVehiclePool()->GetIndex(static_cast<CVehicle*>(const_cast<CEntity*>(e)));
    else if (e->GetIsTypeObject()) slot = (int)GetObjectPool()->GetIndex(static_cast<CObject*>(const_cast<CEntity*>(e)));
    const auto f = [](float x) { return std::bit_cast<uint32_t>(x); };
    const auto& ps = e->GetPosition();
    std::snprintf(b, sz, "%s=t%d:slot%d:m%d %s.pos=%08x,%08x,%08x/%.9g,%.9g,%.9g", n, (int)e->GetType(), slot, (int)e->GetModelIndex(), n, f(ps.x), f(ps.y), f(ps.z), (double)ps.x, (double)ps.y, (double)ps.z);
}
static void Bl121Emit(int which, const char* tag, const CEntity* e, const char* names, const Bl121V* vb, const Bl121V* ve, bool always, bool callers, const char* extra);
void BootLog121Row(int which, const char* tag, const CEntity* e, const char* names, std::initializer_list<Bl121V> v, bool always, bool callers, const char* extra) {
    Bl121Emit(which, tag, e, names, v.begin(), v.end(), always, callers, extra);
}
void BootLog121RowV(int which, const char* tag, const char* names, const std::vector<Bl121V>& v, bool callers, const char* extra) {
    Bl121Emit(which, tag, nullptr, names, v.data(), v.data() + v.size(), false, callers, extra);
}
static void Bl121Emit(int which, const char* tag, const CEntity* e, const char* names, const Bl121V* vb, const Bl121V* ve, bool always, bool callers, const char* extra) {
    if (!BootLog121On(which, always)) return;
    FILE* h = Bl121File(which);
    static unsigned lastFc[13] = { ~0u, ~0u, ~0u, ~0u, ~0u, ~0u, ~0u, ~0u, ~0u, ~0u, ~0u, ~0u, ~0u }; static int seq[13] = {};
    const unsigned fc = (unsigned)CTimer::GetFrameCounter(); if (fc != lastFc[which]) { lastFc[which] = fc; seq[which] = 0; }
    std::fprintf(h, "K rec=%d fc=%u seq=%d rand=%llu lcg=%08x now=%u %s", g_recording ? LoadLogRecFrame() : -1, fc, seq[which]++, (unsigned long long)RandCount(), (unsigned)RngState(), (unsigned)CTimer::GetTimeInMS(), tag);
    if (e) Ug114Ent(h, "e", e);
    if (names) {
        const char* nm = names;
        for (const Bl121V* px = vb; px != ve; ++px) {
            const Bl121V& x = *px;
            const char* en = nm; while (*en && *en != ',') en++;
            if (x.isF) std::fprintf(h, " %.*s=%08x/%.9g", (int)(en - nm), nm, std::bit_cast<uint32_t>(x.f), (double)x.f);
            else       std::fprintf(h, " %.*s=%lld", (int)(en - nm), nm, x.i);
            nm = *en ? en + 1 : en;
        }
    }
    if (callers) { char st[300]; Sh12Stack(st, sizeof st, 1); std::fprintf(h, " callers=%s", st); }
    if (extra && extra[0]) std::fprintf(h, " %s", extra);
    std::fprintf(h, "\n"); std::fflush(h);
}
// SPH (BL121_SPH): skinned hit spheres of the peds of NOTSA_BOOTLOG_SPH_SLOTS (default 17,18,21)
bool BootLog121SphWant(const CEntity* e) {
    if (!e || !e->GetIsTypePed() || !BootLog121On(BL121_SPH)) return false;
    static const std::vector<int> slots = [] { std::vector<int> r; const char* v = std::getenv("NOTSA_BOOTLOG_SPH_SLOTS"); std::string s = v && *v ? v : "17,18,21"; size_t b = 0;
        while (b < s.size()) { size_t c = s.find(',', b); if (c == std::string::npos) c = s.size(); if (c > b) r.push_back(std::atoi(s.substr(b, c - b).c_str())); b = c + 1; } return r; }();
    const int slot = (int)GetPedPool()->GetIndex(static_cast<CPed*>(const_cast<CEntity*>(e)));
    for (const int x : slots) if (x == slot) return true;
    return false;
}
void BootLog121Sph(const CEntity* e, const void* colModelV) {
    if (!BootLog121SphWant(e) || !colModelV) return;
    auto* const ped = static_cast<CPed*>(const_cast<CEntity*>(e));
    const auto* cm = static_cast<const CColModel*>(colModelV);
    char eb[200]; BootLog121EntStr(e, "ped", eb, sizeof eb);
    if (cm->m_pColData) {
        for (int i = 0; i < (int)cm->m_pColData->m_nNumSpheres && i < CPedModelInfo::NUM_PED_COL_NODE_INFOS; i++) {
            const auto& s = cm->m_pColData->m_pSpheres[i]; const auto& ni = CPedModelInfo::m_pColNodeInfos[i];
            BootLog121Row(BL121_SPH, "sph.skin", e, "i,bone,lx,ly,lz,cx,cy,cz,r", { i, (int)ni.m_nBoneID, ni.m_vecCenter.x, ni.m_vecCenter.y, ni.m_vecCenter.z, s.m_vecCenter.x, s.m_vecCenter.y, s.m_vecCenter.z, s.m_fRadius });
        }
        const auto& bs = cm->m_boundSphere;
        BootLog121Row(BL121_SPH, "sph.bound", e, "cx,cy,cz,r", { bs.m_vecCenter.x, bs.m_vecCenter.y, bs.m_vecCenter.z, bs.m_fRadius });
    }
    if (auto* const clump = ped->GetRpClump()) {
        if (RwFrame* fr = RpClumpGetFrame(clump)) { char mb[400]; BootLog121RwMat(RwFrameGetMatrix(fr), mb, sizeof mb); BootLog121Row(BL121_SPH, "sph.clump", e, nullptr, {}, false, false, mb); }
        if (auto* h = GetAnimHierarchyFromSkinClump(clump)) {
            BootLog121Row(BL121_SPH, "sph.hier", e, "numNodes,flags", { (int)h->numNodes, (int)h->flags });
            const auto* ma = RpHAnimHierarchyGetMatrixArray(h);
            for (int i = 0; i < (int)h->numNodes; i++) {
                const auto& m = ma[i];
                BootLog121Row(BL121_SPH, "sph.bone", e, "i,nodeID,rx,ry,rz,ux,uy,uz,ax,ay,az,px,py,pz", { i, (int)RwCompatHAnimNodeInfo(h)[i].nodeID, m.right.x, m.right.y, m.right.z, m.up.x, m.up.y, m.up.z, m.at.x, m.at.y, m.at.z, m.pos.x, m.pos.y, m.pos.z });
            }
        }
    }
}// LLIST (BL121_LLIST): the CStreaming loaded list. Ids come from NOTSA_BOOTLOG_LLIST_IDS.
bool BootLog121LlId(int id) {
    static const std::vector<int> ids = [] { std::vector<int> r; const char* e = std::getenv("NOTSA_BOOTLOG_LLIST_IDS"); std::string s = e && *e ? e : "285,349,20042,25698,20541,100"; size_t b = 0;
        while (b < s.size()) { size_t c = s.find(',', b); if (c == std::string::npos) c = s.size(); if (c > b) r.push_back(std::atoi(s.substr(b, c - b).c_str())); b = c + 1; } return r; }();
    for (const int x : ids) if (x == id) return true;
    return false;
}
void BootLog121LlMove(const char* tag, const void* siV, int afterId) {
    const auto* si = static_cast<const ::CStreamingInfo*>(siV);
    if (!Bl121File(BL121_LLIST) || !si) return;
    const int id = (int)(si - ::CStreamingInfo::ms_pArrayBase);
    if (!BootLog121LlId(id)) return;
    BootLog121Row(BL121_LLIST, tag, nullptr, "id,after,flags,state,prev,next", { id, afterId, (int)si->m_Flags, (int)si->m_LoadState, (int)si->m_PrevIndex, (int)si->m_NextIndex }, true, true);
}
void BootLog121LlDel(const char* tag, int id, bool mission) {
    if (!Bl121File(BL121_LLIST) || !BootLog121LlId(id)) return;
    const auto& si = CStreaming::GetInfo(id);
    BootLog121Row(BL121_LLIST, tag, nullptr, "id,mission,flags,state,inList", { id, (int)mission, (int)si.m_Flags, (int)si.m_LoadState, (int)si.InList() }, true, true);
}
void BootLog121LlDump() {
    if (!BootLog121On(BL121_LLIST)) return;
    std::string s; char b[48]; int n = 0;
    for (auto* si = CStreaming::ms_pEndLoadedList->GetPrev(); si != CStreaming::ms_startLoadedList && n < 20000; si = si->GetPrev(), n++) {
        std::snprintf(b, sizeof b, "%d:%d,", (int)(si - ::CStreamingInfo::ms_pArrayBase), (int)si->GetFlags()); s += b;
    }
    BootLog121Row(BL121_LLIST, "ll.dump", nullptr, "n", { n }, false, false, s.c_str());
}// m30: the CRenderer::PreRender lists, per frame
static std::vector<const CEntity*> s_obj121Seen;
void BootLog121ObjList(const char* list, const CEntity* e) {
    if (!BootLog121On(BL121_OBJ) || !BootLog121ObjWant(e)) return;
    s_obj121Seen.push_back(e);
    BootLog121Row(BL121_OBJ, "pr.list", e, "rw,visible,offscreen,preRenderFx", { e->GetRwObject() ? 1 : 0, (int)e->m_bIsVisible, (int)e->m_bOffscreen, (int)e->m_bHasPreRenderEffects }, false, false, list);
}
// ATTR watcher: every frame inside the ATTR _REC window, every CPedAttractor of the pool whose (pointer, m_Entity) changed since the last frame (or is new): "at.watch".
// BootLog121AttrWatched = the address of an attractor's m_Entity (CEntity::ResolveReferences nulls it: row "at.resolved" with the callers).
static std::vector<std::pair<const CPedAttractor*, const CEntity*>> s_attr121Last;
bool BootLog121AttrWatched(const void* refAddr) {
    if (!BootLog121On(BL121_ATTR)) return false;
    auto* pool = GetPedAttractorPool(); if (!pool) return false;
    for (int i = 0; i < (int)pool->GetSize(); i++) { const CPedAttractor* a = pool->GetAt(i); if (a && (const void*)std::addressof(a->m_Entity) == refAddr) return true; }
    return false;
}
static void BootLog121AttrFrame() {
    if (!BootLog121On(BL121_ATTR)) { s_attr121Last.clear(); return; }
    auto* pool = GetPedAttractorPool(); if (!pool) return;
    std::vector<std::pair<const CPedAttractor*, const CEntity*>> now;
    for (int i = 0; i < (int)pool->GetSize(); i++) {
        const CPedAttractor* a = pool->GetAt(i); if (!a) continue;
        const CEntity* en = a->GetEntity(); now.emplace_back(a, en);
        const auto it = std::find_if(s_attr121Last.begin(), s_attr121Last.end(), [&](auto& p) { return p.first == a; });
        if (it == s_attr121Last.end() || it->second != en)
            BootLog121Row(BL121_ATTR, "at.watch", nullptr, "slot,attractor,type,fx,entity,oldEntity,isNew", { i, (const void*)a, (int)a->GetType(), (const void*)a->GetEffect(), (const void*)en, it == s_attr121Last.end() ? (const void*)nullptr : (const void*)it->second, it == s_attr121Last.end() ? 1 : 0 });
    }
    s_attr121Last = std::move(now);
}
void BootLog121Mem(const char* tag, int id, long long delta) {
    if (!BootLog121On(BL121_MEM)) return;
    const unsigned after = (unsigned)CStreaming::ms_memoryUsedBytes;
    char nm[96] = "-"; unsigned cd = 0; int st = -1;
    if (id >= 0) { Sh12Name(id, nm, sizeof nm); cd = (unsigned)CStreaming::GetInfo(id).GetCdSize(); st = (int)CStreaming::GetInfo(id).m_LoadState; }
    BootLog121Row(BL121_MEM, tag, nullptr, "id,delta,before,after,cdSectors,cdBytes,state", { id, (long long)delta, (unsigned)(after - (unsigned)delta), after, cd, cd * 2048u, st }, false, id >= 0, nm);
}
void BootLog121ObjFrameEnd() {
    BootLog121AttrFrame();
    if (!BootLog121On(BL121_OBJ)) { s_obj121Seen.clear(); return; }
    const auto scan = [](auto* pool, const char* kind) {
        if (!pool) return;
        for (int i = 0; i < pool->GetSize(); i++) {
            const CEntity* e = pool->GetAt(i);
            if (!e || !BootLog121ObjWant(e)) continue;
            const bool seen = std::find(s_obj121Seen.begin(), s_obj121Seen.end(), e) != s_obj121Seen.end();
            BootLog121Row(BL121_OBJ, "pr.end", e, "slot,seen,rw,visible,offscreen,preRenderFx", { i, seen ? 1 : 0, e->GetRwObject() ? 1 : 0, (int)e->m_bIsVisible, (int)e->m_bOffscreen, (int)e->m_bHasPreRenderEffects }, false, false, kind);
        }
    };
    scan(GetDummyPool(), "dummy"); scan(GetObjectPool(), "object");
    s_obj121Seen.clear();
}

// NOTSA_BOOT_SIDECAR=<file> (export only, pure reads): ONE line of key=value pairs written at cmd:rr_start BEFORE srand(seed). Integers are decimal, keys ending in .f are float bit patterns (hex).
// Boot audit (exe120u, m66 boot, rd41 deep stacks; the draws before rr_start = idx 0..count-1): the draws whose result is still alive at rr_start and which a TS boot with a different draw count cannot reproduce are
//   radio.*  (CAERadioTrackManager::Reset idx 66108 / 66830 = act / req; DoSettingsBeforeStartingAGame idx 67191 = menuStation), weather.* (CWeather::Update: 669 draws over the boot frames),
//   carctrl.madChase.f (CCarCtrl::Init idx 67192, TimeNextMadDriverChaseCreated), speech.nextPlay (CAEPedSpeechAudioEntity::StaticInitialise 720 draws + Reset 360: gGlobalSpeechContextNextPlayTime), and with NOTSA_BOOT_SIDECAR_SEEDS=1 seed.bld / seed.dummy (CEntity::m_nRandomSeed of every building / dummy object by pool slot: 56k draws of the IPL load; the tree wind
//   offset and other per-entity random state read it). Not exported: the boot population (cars / peds / objects of CPopulation, CCarCtrl, CPopCycle, CPlantMgr, CBirds: ~230k draws of the boot frames, whole entities),
//   CPostEffects noise raster / heat haze points (render only), CLoadingScreen splash choice (cosmetic), CCamera::Process shake draws (transient), the ped speech / radio sound draws of the boot frames.
void BootSidecar121(uint32_t seed) {
    const char* p = std::getenv("NOTSA_BOOT_SIDECAR");
    if (!p || !p[0]) return;
    FILE* h = std::fopen(p, "w");
    if (!h) return;
    const auto f = [&](const char* k, float v) { std::fprintf(h, " %s.f=%08x", k, std::bit_cast<uint32_t>(v)); };
    const auto i = [&](const char* k, long long v) { std::fprintf(h, " %s=%lld", k, v); };
    std::fprintf(h, "seed=%u", seed);
    i("lcg", (long long)RngState()); i("count", (long long)RandCount());
    i("fc", (long long)CTimer::GetFrameCounter()); i("ms", (long long)CTimer::GetTimeInMS());
    auto& rm = AERadioTrackManager;
    i("radio.act", (long long)rm.m_ActiveSettings.StationID); i("radio.req", (long long)rm.m_RequestedSettings.StationID); i("radio.mode", (long long)rm.m_nMode);
    i("radio.menuStation", (long long)FrontEndMenuManager.m_nRadioStation); i("radio.autoSelect", (long long)rm.m_bRadioAutoSelect);
    i("radio.savedSt", (long long)rm.m_nSavedRadioStationId); i("radio.savedMs", (long long)rm.m_nSavedTimeMs);
    i("weather.old", (long long)CWeather::OldWeatherType); i("weather.new", (long long)CWeather::NewWeatherType); i("weather.inList", (long long)CWeather::WeatherTypeInList);
    i("weather.forced", (long long)CWeather::ForcedWeatherType); i("weather.region", (long long)CWeather::WeatherRegion);
    f("weather.interp", CWeather::InterpolationValue); f("weather.wind", CWeather::Wind); f("weather.windClipped", CWeather::WindClipped);
    f("weather.windDirX", CWeather::WindDir.x); f("weather.windDirY", CWeather::WindDir.y); f("weather.windDirZ", CWeather::WindDir.z);
    f("weather.rain", CWeather::Rain); f("weather.cloud", CWeather::CloudCoverage); f("weather.foggy", CWeather::Foggyness); f("weather.foggySF", CWeather::Foggyness_SF);
    f("weather.extraSunny", CWeather::ExtraSunnyness); f("weather.wetRoads", CWeather::WetRoads); f("weather.sandstorm", CWeather::Sandstorm); f("weather.rainbow", CWeather::Rainbow);
    f("weather.sunGlare", CWeather::SunGlare); f("weather.heatHaze", CWeather::HeatHaze); f("weather.wavyness", CWeather::Wavyness); f("weather.underWaterness", CWeather::UnderWaterness);
    f("carctrl.madChase", CCarCtrl::TimeNextMadDriverChaseCreated);
    std::fprintf(h, " speech.nextPlay=");
    { bool first = true; for (const uint32 t : CAEPedSpeechAudioEntity::gGlobalSpeechContextNextPlayTime) { std::fprintf(h, "%s%u", first ? "" : ",", (unsigned)t); first = false; } }
    i("pool.peds", GetPedPool() ? GetPedPool()->GetNoOfUsedSpaces() : -1); i("pool.vehs", GetVehiclePool() ? GetVehiclePool()->GetNoOfUsedSpaces() : -1);
    i("pool.objs", GetObjectPool() ? GetObjectPool()->GetNoOfUsedSpaces() : -1); i("pool.dummies", GetDummyPool() ? GetDummyPool()->GetNoOfUsedSpaces() : -1); i("pool.blds", GetBuildingPool() ? GetBuildingPool()->GetNoOfUsedSpaces() : -1);
    if (const char* s = std::getenv("NOTSA_BOOT_SIDECAR_SEEDS"); s && *s == '1') {
        const auto seeds = [&](const char* k, auto* pool) {
            std::fprintf(h, " %s=", k);
            if (!pool) return;
            for (int n = 0; n < pool->GetSize(); n++) { const CEntity* e = pool->GetAt(n); std::fprintf(h, "%s%d", n ? "," : "", e ? (int)e->m_nRandomSeed : -1); }
        };
        seeds("seed.bld", GetBuildingPool()); seeds("seed.dummy", GetDummyPool());
    }
    std::fprintf(h, "\n"); std::fclose(h);
}

// BOOTLOG29 (log only, off by default). See statehash.h.
static FILE* Col29File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_COL29", f, init); }
static const CColPoint* s_col29LastCp = nullptr;
static bool Col29Window(int& r) {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    if (!init) {
        init = true; const char* e = std::getenv("NOTSA_BOOTLOG_COL29_REC"); if (!e || !*e) e = "5032-5033,5037-5038";
        for (const char* p = e; *p;) { int lo = 0, hi = 0; if (std::sscanf(p, "%d-%d", &lo, &hi) == 2) ranges.emplace_back(lo, hi); while (*p && *p != ',') p++; if (*p) p++; }
    }
    if (!Col29File() || !g_recording) return false;
    r = LoadLogRecFrame(); bool in = false; for (const auto& g : ranges) in = in || (r >= g.first && r <= g.second); return in;
}
// _MODEL=m[,m..] (optional): a vehicle of one of the models against any entity instead of ped x vehicle
static const std::vector<int>& Col29Models() {
    static const std::vector<int> models = [] { std::vector<int> v; const char* m = std::getenv("NOTSA_BOOTLOG_COL29_MODEL"); if (m) for (const char* p = m; *p;) { v.push_back(std::atoi(p)); while (*p && *p != ',') p++; if (*p) p++; } return v; }();
    return models;
}
static bool Col29Veh(const CEntity* e) { if (!e || !e->GetIsTypeVehicle()) return false; for (int x : Col29Models()) if (x == (int)e->GetModelIndex()) return true; return false; }
static bool Col29Kind(const CEntity* e) { return Col29Models().empty() ? e && (e->GetIsTypePed() || e->GetIsTypeVehicle()) : Col29Veh(e); }
static bool Col29Pair(const CEntity* a, const CEntity* b) {
    if (!Col29Models().empty()) return a && b && (Col29Veh(a) || Col29Veh(b));
    return a && b && ((a->GetIsTypePed() && b->GetIsTypeVehicle()) || (a->GetIsTypeVehicle() && b->GetIsTypePed()));
}
static void Col29F(FILE* h, const char* n, float f) { std::fprintf(h, " %s=%08x/%.9g", n, std::bit_cast<uint32_t>(f), (double)f); }
static void Col29V(FILE* h, const char* n, const CVector& v) { std::fprintf(h, " %s=%08x,%08x,%08x/%.9g,%.9g,%.9g", n, std::bit_cast<uint32_t>(v.x), std::bit_cast<uint32_t>(v.y), std::bit_cast<uint32_t>(v.z), (double)v.x, (double)v.y, (double)v.z); }
static void Col29Ent(FILE* h, const char* p, CEntity* e) {
    if (!e) { std::fprintf(h, " %s=none", p); return; }
    int id = -1;
    if (e->GetIsTypePed()) id = (int)GetPedPool()->GetIndex(static_cast<CPed*>(e));
    else if (e->GetIsTypeVehicle()) id = (int)GetVehiclePool()->GetIndex(static_cast<CVehicle*>(e));
    else if (e->GetIsTypeObject()) id = (int)GetObjectPool()->GetIndex(static_cast<CObject*>(e));
    std::fprintf(h, " %s=t%d:id%d:m%d:st%d", p, (int)e->GetType(), id, (int)e->GetModelIndex(), e->m_bIsStatic ? 1 : 0);
    if (e->GetType() == ENTITY_TYPE_PED || e->GetType() == ENTITY_TYPE_VEHICLE || e->GetType() == ENTITY_TYPE_OBJECT) {
        const auto* ph = static_cast<CPhysical*>(e);
        std::fprintf(h, ":fk%d:imm%d:dcf%d:inf%d", (int)ph->m_nFakePhysics, ph->IsImmovable() ? 1 : 0, ph->physicalFlags.bDisableCollisionForce ? 1 : 0, ph->physicalFlags.bInfiniteMass ? 1 : 0);
        std::string n = std::string(p);
        Col29V(h, (n + ".ms").c_str(), ph->m_vecMoveSpeed); Col29V(h, (n + ".ts").c_str(), ph->m_vecTurnSpeed);
        Col29F(h, (n + ".mass").c_str(), ph->m_fMass); Col29F(h, (n + ".tmass").c_str(), ph->m_fTurnMass);
        Col29V(h, (n + ".pos").c_str(), e->GetPosition());
    }
}
static void Col29Cp(FILE* h, const CColPoint* cp) {
    if (!cp) return;
    Col29V(h, "cp.pt", cp->m_vecPoint); Col29V(h, "cp.n", cp->m_vecNormal); Col29F(h, "cp.depth", cp->m_fDepth);
    std::fprintf(h, " cp.surf=%d/%d cp.piece=%d/%d", (int)cp->m_nSurfaceTypeA, (int)cp->m_nSurfaceTypeB, (int)cp->m_nPieceTypeA, (int)cp->m_nPieceTypeB);
}
static int Col29Seq() { static unsigned lastFc = ~0u; static int seq = 0; const unsigned fc = (unsigned)CTimer::GetFrameCounter(); if (fc != lastFc) { lastFc = fc; seq = 0; } return seq++; }
void BootLog29Pts(CEntity* a, CEntity* b, const CColPoint* cps, int n) {
    BootLog166Pts(a, b, cps, n, "csl"); // BOOTLOG166 (log only)
    int r = 0; if (!Col29Window(r) || !Col29Pair(a, b)) return;
    FILE* h = Col29File();
    std::fprintf(h, "P rec=%d fc=%u seq=%d rand=%llu n=%d", r, (unsigned)CTimer::GetFrameCounter(), Col29Seq(), (unsigned long long)RandCount(), n);
    Col29Ent(h, "A", a); Col29Ent(h, "B", b); std::fprintf(h, "\n");
    for (int i = 0; i < n; i++) { std::fprintf(h, "P   i=%d", i); Col29Cp(h, &cps[i]); std::fprintf(h, "\n"); }
    std::fflush(h);
}
static void Col29Row(const Col29Scope& s, const char* io) {
    int r = 0; Col29Window(r); FILE* h = Col29File();
    std::fprintf(h, "A rec=%d fc=%u seq=%d rand=%llu %s.%s", r, (unsigned)CTimer::GetFrameCounter(), Col29Seq(), (unsigned long long)RandCount(), s.tag, io);
    Col29Ent(h, "A", s.a); Col29Ent(h, "B", s.b); Col29Cp(h, s.cp);
    if (s.f1) Col29F(h, "f1", *s.f1);
    if (s.f2) Col29F(h, "f2", *s.f2);
    if (s.v1) Col29V(h, "v1", *s.v1);
    if (s.v2) Col29V(h, "v2", *s.v2);
    std::fprintf(h, "\n"); std::fflush(h);
}
Col29Scope::Col29Scope(const char* tag, CEntity* a, CEntity* b, const CColPoint* cp, const float* f1, const float* f2, const CVector* v1, const CVector* v2)
    : tag(tag), a(a), b(b), cp(cp), f1(f1), f2(f2), v1(v1), v2(v2), on(false) {
    int r = 0; if (!Col29Window(r)) return;
    on = b ? Col29Pair(a, b) : (Col29Kind(a) && cp && cp == s_col29LastCp);
    if (!on) return;
    if (b) s_col29LastCp = cp;
    Col29Row(*this, "in");
}
Col29Scope::~Col29Scope() { if (on) Col29Row(*this, "out"); }
void BootLog26Ra(const char* tag, const void* ra) {
    FILE* h = Cam26File(); int r = 0; if (!h || !g_recording || !Cam26In(r)) return;
    std::fprintf(h, "R rec=%d fc=%u rand=%llu %s ra=%p self=%p\n", r, (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), tag, ra, (const void*)&BootLog26Ra);
    std::fflush(h);
}
void BootLog26Cam(const char* tag, const char* names, std::initializer_list<float> v) {
    FILE* h = Cam26File(); if (!h || !g_recording) return;
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    if (!init) {
        init = true; const char* e = std::getenv("NOTSA_BOOTLOG_CAM26_REC"); if (!e || !*e) e = CamStrRecDefault(std::getenv("NOTSA_BOOTLOG_CAMSTR") ? "9499-9506" : "3224-3227,3357-3362");
        for (const char* p = e; *p;) { int lo = 0, hi = 0; if (std::sscanf(p, "%d-%d", &lo, &hi) == 2) ranges.emplace_back(lo, hi); while (*p && *p != ',') p++; if (*p) p++; }
    }
    const int r = LoadLogRecFrame(); bool in = false; for (const auto& g : ranges) in = in || (r >= g.first && r <= g.second); if (!in) return;
    static unsigned lastFc = ~0u; static int seq = 0; const unsigned fc = (unsigned)CTimer::GetFrameCounter(); if (fc != lastFc) { lastFc = fc; seq = 0; }
    std::fprintf(h, "C rec=%d fc=%u seq=%d rand=%llu %s", r, fc, seq++, (unsigned long long)RandCount(), tag);
    const char* n = names;
    for (const float f : v) {
        const char* e = n; while (*e && *e != ',') e++;
        std::fprintf(h, " %.*s=%08x/%.9g", (int)(e - n), n, std::bit_cast<uint32_t>(f), (double)f);
        n = *e ? e + 1 : e;
    }
    std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog21ScanEnd() {
    if (!g_b21scan) return; g_b21scan = false; FILE* h = B21File(); if (!h) return;
    int tx = 26, ty = 74; bool fromObj = false;
    if (const char* e = std::getenv("NOTSA_BOOTLOG_B21_SECTOR")) std::sscanf(e, "%d,%d", &tx, &ty);
    else if (CObject* o = O19Obj()) { const auto p = o->GetPosition(); tx = CWorld::GetSectorX(p.x); ty = CWorld::GetSectorY(p.y); fromObj = true; }
    int hit = 0, hitRep = 0; for (const auto& s : g_b21sec) { if (s.first == tx && s.second == ty) hit++; if (O19Rep(s.first) == O19Rep(tx) && O19Rep(s.second) == O19Rep(ty)) hitRep++; }
    int minx = 9999, maxx = -9999, miny = 9999, maxy = -9999; for (const auto& s : g_b21sec) { minx = std::min(minx, s.first); maxx = std::max(maxx, s.first); miny = std::min(miny, s.second); maxy = std::max(maxy, s.second); }
    std::fprintf(h, "V rec=%d fc=%u rand=%llu sectorsEntered=%d bbox=x%d..%d,y%d..%d targetSector=%d,%d (%s) targetScanned=%d sameRepeatSectorScanned=%d (repeat %d,%d) list:", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), (int)g_b21sec.size(),
        minx, maxx, miny, maxy, tx, ty, fromObj ? "object slot" : "env/default", hit, hitRep, O19Rep(tx), O19Rep(ty));
    for (const auto& s : g_b21sec) std::fprintf(h, " %d,%d", s.first, s.second);
    std::fprintf(h, "\n"); std::fflush(h);
}
// NOTSA_BOOTLOG_CUT18=<file> (boot frames NOTSA_BOOTLOG_CUT18_FC=lo-hi, default 365-480, before rr_start): Z rows = every CObject with a clump seen by CRenderer::ScanSectorList (these come from the repeat-sector object list):
//   pool slot, model, objType (4 = cutscene), position, area code, the visibility result with the Renderer.cpp line of the return that produced it, and the inputs of the RENDERER_STREAMME branch;
//   C / O rows = once per CRenderer::ScanWorld, every cutscene object (CCutsceneMgr::ms_pCutsceneObjects) with its sector and whether it is in a repeat sector's object list.
static FILE* C18File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_CUT18", f, init); }
static bool C18Win() {
    static unsigned lo = 365, hi = 480; static bool init = false;
    if (!init) { init = true; if (const char* e = std::getenv("NOTSA_BOOTLOG_CUT18_FC")) std::sscanf(e, "%u-%u", &lo, &hi); }
    if (!C18File() || g_recording) return false; const unsigned fc = CTimer::GetFrameCounter(); return fc >= lo && fc <= hi;
}
static int g_c18site = 0;
void BootLog18Site(int line) { g_c18site = line; }
int BootLog18SiteNow() { return g_c18site; }
static bool C18IsClumpObject(const CEntity* e) { return e->GetIsTypeObject() && e->GetRwObject() && RwObjectGetType(e->GetRwObject()) == rpCLUMP; }
int BootLog18ScanBegin(const void* entity, int, int) {
    g_o19hit = false;
    if (O19Win()) { const auto* e19 = static_cast<const CEntity*>(entity); if (e19->GetIsTypeObject() && static_cast<const CObject*>(e19) == O19Obj()) { g_o19hit = true; g_c18site = 0; return (int)CStreaming::GetInfo(e19->m_nModelIndex).m_LoadState; } } // BOOTLOG19
    if (!C18Win()) return -1;
    const auto* e = static_cast<const CEntity*>(entity); if (!C18IsClumpObject(e)) return -1;
    g_c18site = 0; return (int)CStreaming::GetInfo(e->m_nModelIndex).m_LoadState;
}
static const char* C18VisName(int v) { return v == 0 ? "INVISIBLE" : v == 1 ? "VISIBLE" : v == 2 ? "CULLED" : v == 3 ? "STREAMME" : "?"; }
void BootLog18ScanEnd(const void* entity, int before, int vis, bool bRequestModel, float fDistance) {
    if (before < 0) return;
    if (g_o19hit) { // BOOTLOG19 item 2: the object of NOTSA_BOOTLOG_OBJ19_SLOT in ScanSectorList
        g_o19hit = false;
        auto* e19 = const_cast<CEntity*>(static_cast<const CEntity*>(entity)); const auto p19 = e19->GetPosition(); FILE* h = O19File(); auto* mi = CModelInfo::GetModelInfo(e19->m_nModelIndex);
        const float dx = p19.x - CRenderer::ms_vecCameraPosition.x, dy = p19.y - CRenderer::ms_vecCameraPosition.y;
        G19Pre(h, "Z", "ScanSectorList:visibility");
        std::fprintf(h, "scanSector=%d,%d objectSector=%d,%d slot=%d model=%d vis=%s(%d) site=Renderer.cpp:%d addedToRenderList=%d modelState=%d->%d modelRw=%d entRw=%d isVisible=%d onScreen=%d dontStream=%d streamingDontDelete=%d isPickup=%d area=%d currArea=%d inCurrentArea=%d drawDist=%s dist2d=%s fDistance=%s bRequestModel=%d offscreen=%d\n",
            g_o19sx, g_o19sy, (int)CWorld::GetSectorX(p19.x), (int)CWorld::GetSectorY(p19.y), O19Slot(), (int)e19->m_nModelIndex, vis == 0 ? "INVISIBLE" : vis == 1 ? "VISIBLE" : vis == 2 ? "CULLED" : vis == 3 ? "STREAMME" : "?", vis, g_c18site, (int)(vis == 1), before, (int)CStreaming::GetInfo(e19->m_nModelIndex).m_LoadState,
            (int)(mi->GetRwObject() != nullptr), (int)(e19->GetRwObject() != nullptr), (int)e19->GetIsVisible(), (int)e19->GetIsOnScreen(), (int)e19->m_bDontStream, (int)e19->m_bStreamingDontDelete, (int)static_cast<const CObject*>(e19)->objectFlags.bIsPickup,
            (int)(uint8)e19->GetAreaCode(), (int)CGame::currArea, (int)e19->IsInCurrentArea(), BootLog13F(mi->m_fDrawDistance), BootLog13F(std::sqrt(dx * dx + dy * dy)), BootLog13F(fDistance), (int)bRequestModel, (int)e19->m_bOffscreen);
        std::fflush(h);
    }
    if (!C18Win()) return;
    auto* e = const_cast<CEntity*>(static_cast<const CEntity*>(entity)); auto* o = static_cast<CObject*>(e);
    const auto p = e->GetPosition(); auto* mi = CModelInfo::GetModelInfo(e->m_nModelIndex);
    char nm[96]; Sh12Name((int)e->m_nModelIndex, nm, sizeof nm);
    const float dx = p.x - CRenderer::ms_vecCameraPosition.x, dy = p.y - CRenderer::ms_vecCameraPosition.y;
    std::fprintf(C18File(), "Z fc=%u rand=%llu slot=%d model=%d %s objType=%d pos=%.9g,%.9g,%.9g area=%d currArea=%d inCurrentArea=%d vis=%s(%d) site=Renderer.cpp:%d modelState=%d->%d modelInfoType=%d modelRw=%d entRw=%d dontStream=%d streamingDontDelete=%d isVisible=%d onScreen=%d bIsStatic=%d drawDist=%.9g dist2d=%.9g | streamme-branch inputs: disableStreaming=%d inTheSky=%d bRequestModel=%d numModelsRequested=%d\n",
        (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), (int)GetObjectPool()->GetIndex(o), (int)e->m_nModelIndex, nm, (int)o->m_nObjectType, p.x, p.y, p.z, (int)(uint8)e->GetAreaCode(), (int)CGame::currArea, (int)e->IsInCurrentArea(), C18VisName(vis), vis, g_c18site,
        before, (int)CStreaming::GetInfo(e->m_nModelIndex).m_LoadState, (int)mi->GetModelType(), (int)(mi->GetRwObject() != nullptr), (int)(e->GetRwObject() != nullptr), (int)e->m_bDontStream, (int)e->m_bStreamingDontDelete, (int)e->GetIsVisible(), (int)e->GetIsOnScreen(), (int)e->m_bIsStatic,
        mi->m_fDrawDistance, std::sqrt(dx * dx + dy * dy), (int)CStreaming::ms_disableStreaming, (int)CRenderer::ms_bInTheSky, (int)bRequestModel, (int)CStreaming::ms_numModelsRequested);
    std::fflush(C18File());
}
void BootLog18CsFrame() {
    if (!C18Win()) return;
    FILE* h = C18File(); const int n = (int)CCutsceneMgr::ms_numCutsceneObjs;
    std::fprintf(h, "C fc=%u rand=%llu csRunning=%d csProcessing=%d numCutsceneObjs=%d currArea=%d\n", (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), (int)CCutsceneMgr::ms_running, (int)CCutsceneMgr::IsCutsceneProcessing(), n, (int)CGame::currArea);
    for (int i = 0; i < n && i < (int)CCutsceneMgr::ms_pCutsceneObjects.size(); i++) {
        auto* o = CCutsceneMgr::ms_pCutsceneObjects[i]; if (!o) continue;
        const auto p = o->GetPosition(); const int sx = (int)CWorld::GetSectorX(p.x), sy = (int)CWorld::GetSectorY(p.y);
        bool inList = false; int fx = -1, fy = -1;
        for (int y = 0; y < (int)MAX_REPEAT_SECTORS_Y && !inList; y++) for (int x = 0; x < (int)MAX_REPEAT_SECTORS_X && !inList; x++) { for (auto* q : CWorld::GetRepeatSector(x, y).Objects) { if (q == o) { inList = true; fx = x; fy = y; break; } } }
        char nm[96]; Sh12Name((int)o->m_nModelIndex, nm, sizeof nm);
        std::fprintf(h, "O fc=%u i=%d slot=%d model=%d %s pos=%.9g,%.9g,%.9g sector=%d,%d inRepeatObjectList=%d repeatXY=%d,%d area=%d clump=%d modelLoaded=%d dontStream=%d streamingDontDelete=%d isVisible=%d usesCollision=%d isStatic=%d\n", (unsigned)CTimer::GetFrameCounter(), i, (int)GetObjectPool()->GetIndex(o), (int)o->m_nModelIndex, nm, p.x, p.y, p.z, sx, sy, (int)inList, fx, fy,
            (int)(uint8)o->GetAreaCode(), (int)(o->GetRwObject() != nullptr), (int)CStreaming::GetInfo(o->m_nModelIndex).IsLoaded(), (int)o->m_bDontStream, (int)o->m_bStreamingDontDelete, (int)o->GetIsVisible(), (int)o->GetUsesCollision(), (int)o->m_bIsStatic);
    }
    std::fflush(h);
}
void BootLogRow(char kind) {
    static FILE* f = [] { const char* p = std::getenv("NOTSA_SH_BOOTLOG"); FILE* h = p && p[0] ? std::fopen(p, "w") : nullptr; if (h) { std::fprintf(h, "# kind(F frame end|S rr_start) fc x y z xbits ybits zbits ts tsbits ms msNonClipped randCount virtualMs | F rows start at the first OnFrame where `until:control` holds\n"); } return h; }();
    static bool s_latched = false;
    if (!f || g_recording) return;
    auto* ped = FindPlayerPed();
    if (!s_latched) {
        auto* pad = CPad::GetPad(0);
        s_latched = ped && pad && !FrontEndMenuManager.m_bMenuActive && !CCutsceneMgr::IsRunning() && !pad->bPlayerSafe && !pad->ArePlayerControlsDisabled() && !TheCamera.GetFading();
    }
    if (!s_latched && kind != 'S') return;
    const CVector p = ped ? ped->GetPosition() : CVector{};
    const float ts = CTimer::GetTimeStep();
    std::fprintf(f, "%c %u %.9g %.9g %.9g %08x %08x %08x %.9g %08x %u %u %llu %llu\n", kind, CTimer::GetFrameCounter(), p.x, p.y, p.z, std::bit_cast<uint32_t>(p.x), std::bit_cast<uint32_t>(p.y), std::bit_cast<uint32_t>(p.z),
        ts, std::bit_cast<uint32_t>(ts), CTimer::GetTimeInMS(), CTimer::GetTimeInMSNonClipped(), (unsigned long long)RandCount(), (unsigned long long)VirtualMs());
    std::fflush(f);
}

// ---- SH1 rand() call log (NOTSA_SH_RANDLOG=<file>; NOTSA_RR_RANDLOG is accepted as an alias): one row per rand() call, `callidx frame value caller`
//   callidx = cumulative call number since process start (0-based; same counter as `randCount` of the per-frame hash file), frame = recorded frame number (-1 before cmd:rr_start / after stop),
//   value = the value rand() returned (0..32767), caller = see below. All rand() calls of the game go through the `rand()` macro (GameRand.h / msvc_rand.h) and so through this hook.
namespace {
struct RandLog {
    FILE*          f = nullptr;
    std::thread::id main;
    RandLog() {
        const char* p = std::getenv("NOTSA_SH_RANDLOG");
        if (!p) { p = std::getenv("NOTSA_RR_RANDLOG"); }
        if (p) { f = std::fopen(p, "w"); }
#ifdef NOTSA_PORTABLE
        main = ::notsa::msvc_crt::MainThreadId();
#endif
    }
    ~RandLog() { if (f) { std::fclose(f); f = nullptr; } }
};
RandLog& RL() { static RandLog r; return r; }
inline uint32_t RandVal(uint32_t stateBefore) { return ((stateBefore * 214013u + 2531011u) >> 16) & 0x7FFF; }
} // namespace

#ifdef NOTSA_PORTABLE
// caller = up to 5 return addresses (frame-pointer chain) as offsets from `StableId` (stable across ASLR; resolve offline with nm / atos), hex, comma separated
#ifdef _WIN32
__declspec(noinline)
#else
__attribute__((noinline))
#endif
void RandHook(uint32_t stateBefore) {
    if (g_isoDepth > 0) { if (std::this_thread::get_id() == ::notsa::msvc_crt::MainThreadId()) { BootLog163Draw(stateBefore); BootLog115Draw(stateBefore); BootLogMovRand(0, RandVal(stateBefore), true); BootLogRrRand(0, RandVal(stateBefore), true); g_isoRand114++; g_isoRandTot114++; } return; } // BOOTLOG114: counter only; BOOTLOG115: log only
    auto& r = RL();
    if (std::this_thread::get_id() != ::notsa::msvc_crt::MainThreadId()) return; // worker threads have their own LCG state and are not part of the game stream
    const uint64_t idx = g_randCount.fetch_add(1, std::memory_order_relaxed);
    BootLog177Draw(idx, RandVal(stateBefore)); BootLogMovRand(idx, RandVal(stateBefore), false); BootLogRrRand(idx, RandVal(stateBefore), false); BootLog163Last(idx, RandVal(stateBefore), stateBefore); // BOOTLOG158 / BOOTLOG162 (log only)
    if (!r.f) return;
    static const uintptr_t base = (uintptr_t)&StableId;
    uintptr_t ra[5] = {};
#ifdef _WIN32 // SH2 PortableWin64: x64 unwind tables (RtlCaptureStackBackTrace), frame 0 = the caller of RandHook
    { void* bt[6] = {}; const USHORT n = RtlCaptureStackBackTrace(1, 5, bt, nullptr); for (USHORT i = 0; i < n && i < 5; i++) { ra[i] = (uintptr_t)bt[i] - base; } }
#else
    void**    fp    = (void**)__builtin_frame_address(0); // arm64 / x64 clang keep the frame-pointer chain: [fp] = caller's fp, [fp+1] = return address
    for (int i = 0; i < 5 && fp && ((uintptr_t)fp & 7) == 0; i++) { ra[i] = (uintptr_t)fp[1] - base; fp = (void**)fp[0]; }
#endif
#if defined(_WIN32) // SH10 NOTSA_SH10_RANDDEEP=<file> (+ NOTSA_SH10_RANDDEEP_FRAMES=lo-hi, default 3085-3086): 16-frame stacks of the rand draws of those frames (log only)
    {
        static FILE* df = nullptr; static int lo = 3085, hi = 3086; static bool init = false;
        if (!init) { init = true; if (const char* p = std::getenv("NOTSA_SH10_RANDDEEP")) { if (p[0]) df = std::fopen(p, "w"); } if (const char* e = std::getenv("NOTSA_SH10_RANDDEEP_FRAMES")) std::sscanf(e, "%d-%d", &lo, &hi); }
        const int fr = g_recording ? (int)g_frame : -1;
        if (df && fr >= lo && fr <= hi) {
            void* bt[20] = {}; const USHORT n = RtlCaptureStackBackTrace(1, 16, bt, nullptr);
            std::fprintf(df, "%llu %d %u %s", (unsigned long long)idx, fr, RandVal(stateBefore), Sh12Stage()); // SH12: stage tag column
            for (USHORT i = 0; i < n; i++) std::fprintf(df, "%c%llx", i ? ',' : ' ', (unsigned long long)((uintptr_t)bt[i] - base));
            std::fputc(10, df); std::fflush(df);
        }
    }
#endif
    std::fprintf(r.f, "%llu %d %u %llx,%llx,%llx,%llx,%llx\n", (unsigned long long)idx, g_recording ? (int)g_frame : -1, RandVal(stateBefore), (unsigned long long)ra[0], (unsigned long long)ra[1], (unsigned long long)ra[2], (unsigned long long)ra[3], (unsigned long long)ra[4]);
}
#else
// Win32 (single global LCG state, GameRand.h): caller = `file:line@rva[+wrap]`: source location of the `rand()` macro use, rva = return address of the hook (module-relative; the exe is linked /BASE:0x400000, resolve
// with tools/standalone/statehash/randlog_resolve.py + the linker .map), `+wrap` = module-relative return address of CGeneral::GetRandomNumber (the wrapper hides its caller, General.cpp), if the call came through it.
const void* g_wrapCaller = nullptr;
__declspec(noinline) void RandHookLoc(uint32_t stateBefore, const char* file, unsigned line) {
    if (g_isoDepth > 0) { g_isoRand114++; g_isoRandTot114++; return; } // BOOTLOG114: counter only
    auto& r = RL();
    const uint64_t idx = g_randCount.fetch_add(1, std::memory_order_relaxed);
    if (!r.f) return;
    static const uintptr_t modBase = (uintptr_t)GetModuleHandleW(nullptr);
    const char* slash = std::strrchr(file, '\\');
    const char* fn    = slash ? slash + 1 : file;
    const uintptr_t ra = (uintptr_t)_ReturnAddress() - modBase;
    if (!std::strcmp(fn, "General.cpp") && g_wrapCaller) { // came through CGeneral::GetRandomNumber: log the wrapper's caller too
        std::fprintf(r.f, "%llu %d %u %s:%u@%x+%x\n", (unsigned long long)idx, g_recording ? (int)g_frame : -1, RandVal(stateBefore), fn, line, (unsigned)ra, (unsigned)((uintptr_t)g_wrapCaller - modBase));
    } else {
        std::fprintf(r.f, "%llu %d %u %s:%u@%x\n", (unsigned long long)idx, g_recording ? (int)g_frame : -1, RandVal(stateBefore), fn, line, (unsigned)ra);
    }
}
void SetWrapCaller(const void* ra) { g_wrapCaller = ra; }
#endif

#if defined(_WIN32) && defined(NOTSA_PORTABLE)
// CR6: also the abort / terminate / purecall / invalid-parameter exceptions 0xE0AB0001-5 raised by standalone/Fixups.cpp (rc=3 aborts). P4C1: NOTSA_CRASHLOG=<file>: a vectored exception handler writing the exception code, the faulting address and an x64-unwound stack (RtlVirtualUnwind from the fault context) as offsets from `StableId` (resolve with the .map)
namespace {
LONG WINAPI CrashVeh(PEXCEPTION_POINTERS ep) {
    const DWORD code = ep->ExceptionRecord->ExceptionCode;
    if ((code < 0xE0AB0001u || code > 0xE0AB0005u) && code != EXCEPTION_ACCESS_VIOLATION && code != EXCEPTION_STACK_OVERFLOW && code != EXCEPTION_ILLEGAL_INSTRUCTION && code != EXCEPTION_INT_DIVIDE_BY_ZERO && code != EXCEPTION_ARRAY_BOUNDS_EXCEEDED && code != EXCEPTION_PRIV_INSTRUCTION) return EXCEPTION_CONTINUE_SEARCH;
    static volatile LONG once = 0;
    if (InterlockedExchange(&once, 1)) return EXCEPTION_CONTINUE_SEARCH;
    const char* path = std::getenv("NOTSA_CRASHLOG");
    FILE* f = path ? std::fopen(path, "w") : nullptr;
    if (!f) return EXCEPTION_CONTINUE_SEARCH;
    const uintptr_t base = (uintptr_t)&StableId;
    std::fprintf(f, "code=%08lx fault_ip=%llx", (unsigned long)code, (unsigned long long)((uintptr_t)ep->ExceptionRecord->ExceptionAddress - base));
    if (code == EXCEPTION_ACCESS_VIOLATION && ep->ExceptionRecord->NumberParameters >= 2) std::fprintf(f, " av_kind=%llu av_addr=%llx", (unsigned long long)ep->ExceptionRecord->ExceptionInformation[0], (unsigned long long)ep->ExceptionRecord->ExceptionInformation[1]);
    std::fprintf(f, "\nframes:");
    CONTEXT ctx = *ep->ContextRecord;
    for (int i = 0; i < 24 && ctx.Rip; i++) {
        std::fprintf(f, " %llx", (unsigned long long)(ctx.Rip - base));
        DWORD64 imageBase = 0;
        auto* rf = RtlLookupFunctionEntry(ctx.Rip, &imageBase, nullptr);
        if (rf) { PVOID hd = nullptr; DWORD64 ef = 0; RtlVirtualUnwind(UNW_FLAG_NHANDLER, imageBase, ctx.Rip, rf, &ctx, &hd, &ef, nullptr); }
        else { ctx.Rip = *(DWORD64*)ctx.Rsp; ctx.Rsp += 8; }
    }
    std::fprintf(f, "\n");
    std::fclose(f);
    return EXCEPTION_CONTINUE_SEARCH;
}
struct CrashVehInit { CrashVehInit() { if (std::getenv("NOTSA_CRASHLOG")) AddVectoredExceptionHandler(1, CrashVeh); } } g_crashVehInit;
} // namespace
#endif

// NOTSA_RR_GAMEPLAY_RAND=1: everything inside a RandIsolate scope (the render part of Idle, AudioEngine.Service) runs with the rand state saved on entry and restored on exit, and is not counted / logged
RandIsolate::RandIsolate(const char* id) { if (GpRand()) { BootLog143Scope(true); BootLog163Scope(true, id); m_on = true; m_saved = RngState(); if (g_isoDepth == 0) g_isoRand114 = 0; g_isoDepth++; } }
RandIsolate::~RandIsolate() { if (m_on) { BootLog143Scope(false); BootLog163Scope(false, nullptr); g_isoDepth--; RngSeed(m_saved); } }

void RngMark(const char* name) {
    static const bool on = Active() && std::getenv("NOTSA_RR_RNGMARKS");
    if (on && g_idleFrames <= 2) { NOTSA_LOG_INFO("rrm {} rng={:08x} idle={} gf={}", name, RngState(), g_idleFrames, CTimer::GetFrameCounter()); }
}

void Probe(const char* tag) {
    static const std::pair<uint32_t, uint32_t> rg = [] { unsigned a = 1, b = 0; if (const char* e = std::getenv("NOTSA_RR_PROBE")) { std::sscanf(e, "%u-%u", &a, &b); if (!b) b = a; } else { a = 1; b = 0; } return std::pair<uint32_t, uint32_t>{ a, b }; }();
    static const uint32_t slot = [] { const char* e = std::getenv("NOTSA_RR_PROBE_SLOT"); return e ? (uint32_t)std::strtoul(e, nullptr, 0) : 3u; }();
    if (g_idleFrames < rg.first || g_idleFrames > rg.second) return;
    auto* vp = GetVehiclePool();
    if (!vp) return;
    Acc all;
    for (size_t i = 0; i < (size_t)vp->GetSize(); i++) { if (auto* v = vp->GetAt(i)) { Sink s; s.U("slot", (uint32_t)i); VehicleFields(s, *v); all.Mix(s.acc); } }
    std::string l;
    if (auto* v = vp->GetAt(slot)) {
        char b[220];
        std::snprintf(b, sizeof b, " pos=%08x,%08x,%08x mv=%08x,%08x,%08x tv=%08x,%08x,%08x ft=%08x,%08x,%08x force=%08x,%08x,%08x tq=%08x,%08x,%08x dmg=%08x", std::bit_cast<uint32_t>(v->GetPosition().x), std::bit_cast<uint32_t>(v->GetPosition().y), std::bit_cast<uint32_t>(v->GetPosition().z),
            std::bit_cast<uint32_t>(v->m_vecMoveSpeed.x), std::bit_cast<uint32_t>(v->m_vecMoveSpeed.y), std::bit_cast<uint32_t>(v->m_vecMoveSpeed.z), std::bit_cast<uint32_t>(v->m_vecTurnSpeed.x), std::bit_cast<uint32_t>(v->m_vecTurnSpeed.y), std::bit_cast<uint32_t>(v->m_vecTurnSpeed.z),
            std::bit_cast<uint32_t>(v->m_vecFrictionTurnSpeed.x), std::bit_cast<uint32_t>(v->m_vecFrictionTurnSpeed.y), std::bit_cast<uint32_t>(v->m_vecFrictionTurnSpeed.z), std::bit_cast<uint32_t>(v->m_vecForce.x), std::bit_cast<uint32_t>(v->m_vecForce.y), std::bit_cast<uint32_t>(v->m_vecForce.z),
            std::bit_cast<uint32_t>(v->m_vecTorque.x), std::bit_cast<uint32_t>(v->m_vecTorque.y), std::bit_cast<uint32_t>(v->m_vecTorque.z), std::bit_cast<uint32_t>(v->m_fDamageIntensity));
        l = b;
        if (v->IsBike()) { std::snprintf(b, sizeof b, " avgn=%08x,%08x,%08x", std::bit_cast<uint32_t>(((CBike*)v)->m_vecAveGroundNormal.x), std::bit_cast<uint32_t>(((CBike*)v)->m_vecAveGroundNormal.y), std::bit_cast<uint32_t>(((CBike*)v)->m_vecAveGroundNormal.z)); l += b; }
    }
    NOTSA_LOG_INFO("rrp {} {} all={:016x}{}", g_idleFrames, tag, all.e, l);
}

namespace {
// RR: every RenderWare allocation (clump hierarchies, animation interpolators, keyframe buffers, ...) comes back zeroed. Without it a held prop (CJ_CIGGY) occasionally reads a NaN bone matrix
// (u6 in RR_PLAN section 9) and CPhysical::RemoveAndAdd then crashes on the NaN position: librw's HAnimHierarchy matrices / interpolator buffers are malloc'd and read before the first update.
void* RrRwMalloc(size_t sz, uint32_t) { return sz ? std::calloc(1, sz) : nullptr; }
void PinRwHeap() {
    static bool s_Done = false;
    if (s_Done || !rw::Engine::memfuncs.rwmalloc) return;
    s_Done = true;
    rw::Engine::memfuncs.rwmalloc = RrRwMalloc;
    NOTSA_LOG_INFO("rr: RenderWare allocations are zeroed from now on");
}
} // namespace

void PinHeap() { PinRwHeap(); }

void AdvanceClock() {
    if (!Active()) return;
    BootLog99Ld("F"); // BOOTLOG99: top of Idle
    PinRwHeap();
    { // the screen size is part of the simulation (CCamera::CalculateFrustumPlanes uses its aspect ratio -> which entities are visible -> CAutomobile::Render -> when a car may be removed): pin it on both sides.
      // NOTSA_RR_SCREEN=WxH (default 1280x720); the native window / the Wine desktop would otherwise decide (FLOOP3: 2560x1440 vs 1512x982 removed a car one frame apart).
        static const std::pair<int, int> scr = [] { int w = 1280, h = 720; if (const char* e = std::getenv("NOTSA_RR_SCREEN")) { std::sscanf(e, "%dx%d", &w, &h); } return std::pair<int, int>{ w, h }; }();
        if (!FrontEndMenuManager.m_bMenuActive && CTimer::GetFrameCounter() > 0) { // not in the menus: the front end hit-tests the pointer against the real size
            const int pw = (int)RsGlobal.maximumWidth, ph = (int)RsGlobal.maximumHeight; // BOOTLOG189 (log only)
            RsGlobal.maximumWidth  = scr.first;
            RsGlobal.maximumHeight = scr.second;
            if (pw != scr.first || ph != scr.second) BootLog189Write("AdvanceClock(NOTSA_RR_SCREEN) changed", scr.first, scr.second, 0.f);
        }
    }
    g_vns.fetch_add((uint64_t)Cfg().stepMs * 1'000'000ull, std::memory_order_relaxed);
#if defined(NOTSA_PORTABLE) && !defined(_WIN32)
    notsa::portable::dsal::RrPump(Cfg().stepMs); // the software DirectSound mixer: cursors / playing state advance with game time (the audio entities read them and draw random numbers on that basis)
#endif
}

// BOOTLOG93 (log only, off by default). See statehash.h.
static FILE* Nan93File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_NAN93", f, init); }
static unsigned Nan93Bits(const CPhysical* e) {
    auto bad = [](const CVector& v) { return !std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z); };
    auto* en = const_cast<CPhysical*>(e);
    const CMatrix& m = en->GetMatrix();
    return (bad(e->GetPosition()) ? 1u : 0u) | (bad(m.GetRight()) || bad(m.GetForward()) || bad(m.GetUp()) ? 2u : 0u) | (bad(e->m_vecMoveSpeed) ? 4u : 0u) | (bad(e->m_vecTurnSpeed) ? 8u : 0u);
}
static void Nan93Row(FILE* h, const char* kind, int slot, const CPhysical* e, unsigned was, unsigned now) {
    auto v3 = [h](const char* n, const CVector& v) { std::fprintf(h, " %s=%08x,%08x,%08x/%.9g,%.9g,%.9g", n, std::bit_cast<uint32_t>(v.x), std::bit_cast<uint32_t>(v.y), std::bit_cast<uint32_t>(v.z), (double)v.x, (double)v.y, (double)v.z); };
    auto* en = const_cast<CPhysical*>(e);
    const CMatrix& m = en->GetMatrix();
    std::fprintf(h, "N rec=%d fc=%u rc=%llu %s=%d model=%d bits=%x>%x", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), kind, slot, (int)e->m_nModelIndex, was, now);
    v3("pos", e->GetPosition()); v3("r", m.GetRight()); v3("f", m.GetForward()); v3("u", m.GetUp()); v3("mv", e->m_vecMoveSpeed); v3("tn", e->m_vecTurnSpeed);
    std::fputc('\n', h); std::fflush(h);
}
static void BootLog93Frame() {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    if (!g_recording || !Nan93File() || !Boot34In("NOTSA_BOOTLOG_NAN93_REC", "0-999999", ranges, init)) return;
    static std::map<const void*, unsigned> state; // entity -> last non-zero bits
    FILE* h = Nan93File();
    auto scan = [&](auto* pool, const char* kind) {
        for (int i = 0; i < (int)pool->GetSize(); i++) {
            const CPhysical* e = pool->GetAt(i);
            if (!e) continue;
            const unsigned now = Nan93Bits(e);
            const auto it = state.find(e);
            const unsigned was = it == state.end() ? 0u : it->second;
            if (now != was) { Nan93Row(h, kind, i, e, was, now); if (now) state[e] = now; else state.erase(e); }
        }
    };
    scan(GetPedPool(), "ped"); scan(GetVehiclePool(), "veh"); scan(GetObjectPool(), "obj");
}

// REFS (log only): NOTSA_BOOTLOG_REFS=<file>: one line "<rec> <used>" per recorded frame, used = 3000 - length of the CReferences free list; "# firstfail rec=.. type=.. model=.." once (see Entity.cpp RegisterReference)
static FILE* RefsFile() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_REFS", f, init); }
static void BootLogRefsFrame() {
    FILE* h = RefsFile(); if (!h || !g_recording) return;
    int n = 0; for (auto* r = CReferences::pEmptyList; r && n <= MAX_NUM_REFERENCES; r = r->m_pNext) n++;
    std::fprintf(h, "%d %d\n", LoadLogRecFrame(), MAX_NUM_REFERENCES - n); std::fflush(h);
}
// REFSITES2 (log only, BOOTLOG148): NOTSA_BOOTLOG_REFSITES2=<file> (+ NOTSA_BOOTLOG_REFSITES2_REC="lo-hi,lo-hi,..", default "500,3000,12000,35000"). CEntity::RegisterReference (Entity.cpp, #ifdef NOTSA_STATEHASH) calls BootLog148Take(node) when it takes a node: a SIDE table indexed by node slot (aRefs[i]) keeps 3 return addresses (bt[0] = inside the function that called RegisterReference, bt[1], bt[2] its callers), module-relative RVAs. Entries are overwritten on re-take; stale entries are never read (only live nodes are printed). In the requested frames: walk every entity's m_pReferences list in the ped/veh/obj/dummy/bldg pools and print rows "L1 <target type> ra=<rva>: n" and "L2 <type> ra=<rva>,<rva>: n" (rva = address - module base; resolve offline with the .map, preferred base 0x140000000). Pure reads; nothing here feeds the game.
static FILE* RefSites2File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_REFSITES2", f, init); }
namespace { struct Rs2Entry { uint32_t ra[3]; bool set; }; Rs2Entry g_rs2[MAX_NUM_REFERENCES + 8]; }
void BootLog148Take(const CReference* node) {
    if (!RefSites2File() || !node) return;
    const ptrdiff_t idx = node - &CReferences::aRefs[0];
    if (idx < 0 || idx >= MAX_NUM_REFERENCES) return;
    static const uintptr_t modBase = (uintptr_t)GetModuleHandleW(nullptr);
    void* bt[3] = {};
#ifdef _WIN32
    RtlCaptureStackBackTrace(2, 3, bt, nullptr); // skip 0 = inside this function, 1 = inside RegisterReference; bt[0] = inside the registering function
#endif
    Rs2Entry& e = g_rs2[idx]; e.set = true;
    for (int i = 0; i < 3; i++) e.ra[i] = bt[i] ? (uint32_t)((uintptr_t)bt[i] - modBase) : 0u;
}
// BOOTLOG150 OBJNEW (log only, off by default, pure reads). NOTSA_BOOTLOG_OBJNEW=<file>, NOTSA_BOOTLOG_OBJNEW_REC=lo-hi[,lo-hi..] recorded frames (default 2-6). See statehash.h.
static FILE* Objnew150File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_OBJNEW", f, init); }
static bool Objnew150Win() {
    static const bool any = std::getenv("NOTSA_BOOTLOG_OBJNEW") != nullptr;
    if (!any || !Objnew150File() || !g_recording) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_OBJNEW_REC", "2-6");
    return Boot30In(ranges, LoadLogRecFrame());
}
#ifdef _MSC_VER
__declspec(noinline)
#endif
void BootLog150Row(const char* tag, const CObject* o, int model) {
    if (!Objnew150Win()) return;
    FILE* h = Objnew150File();
    int slot = -1;
    if (o) { auto* pool = GetObjectPool(); if (pool && pool->IsPtrFromPool(const_cast<CObject*>(o))) slot = (int)pool->GetIndex(o); }
    std::fprintf(h, "objnew rec=%d fc=%u tag=%s slot=%d model=%d obj=%p callers=", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), tag, slot, model, (const void*)o);
#ifdef _WIN32
    static const uintptr_t modBase = (uintptr_t)GetModuleHandleW(nullptr);
    void* bt[12] = {}; const USHORT c = RtlCaptureStackBackTrace(1, 12, bt, nullptr); // skip 1 = inside the hooked function (ctor / Create / new); bt[0] = it, bt[1] = its caller ...
    for (USHORT i = 0; i < c; i++) std::fprintf(h, "%s%llx", i ? "," : "", (unsigned long long)((uintptr_t)bt[i] - modBase));
#endif
    std::fprintf(h, "\n"); std::fflush(h);
}
// BOOTLOG151 MODRW (log only, off by default, pure reads). NOTSA_BOOTLOG_MODRW=<file>, NOTSA_BOOTLOG_MODRW_MODELS=2946,2947, NOTSA_BOOTLOG_MODRW_REC=lo-hi[,..] (default 14000-16340). See statehash.h.
static FILE* Modrw151File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_MODRW", f, init); }
static const std::vector<int>& Modrw151Models() {
    static const std::vector<int> v = [] { std::vector<int> r; const char* e = std::getenv("NOTSA_BOOTLOG_MODRW_MODELS"); std::string s = e && *e ? e : "2946,2947"; size_t b = 0;
        while (b <= s.size()) { size_t c = s.find(',', b); if (c == std::string::npos) c = s.size(); if (c > b) r.push_back(std::atoi(s.substr(b, c - b).c_str())); b = c + 1; } return r; }();
    return v;
}
static bool Modrw151Win() {
    static const bool any = std::getenv("NOTSA_BOOTLOG_MODRW") != nullptr;
    if (!any || !g_recording || !Modrw151File()) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_MODRW_REC", "14000-16340");
    return Boot30In(ranges, LoadLogRecFrame());
}
#ifdef _MSC_VER
__declspec(noinline)
#endif
void BootLogModrw(const char* ev, const CEntity* e, int model, const void* mi) {
    if (!Modrw151Win()) return;
    const auto& wl = Modrw151Models();
    if (model < 0 && mi) { for (const int m : wl) if ((const void*)CModelInfo::GetModelInfo(m) == mi) { model = m; break; } }
    if (model < 0 && e) model = (int)e->m_nModelIndex;
    bool want = false; for (const int m : wl) if (m == model) { want = true; break; }
    if (!want) return;
    FILE* h = Modrw151File();
    const char* type = "-"; int slot = -1;
    if (e) {
        type = "other";
        const uintptr_t a = (uintptr_t)e;
        const auto tryPool = [&](auto* pool, const char* name) {
            if (!pool || slot >= 0) return;
            using T = std::remove_pointer_t<decltype(pool->GetAt(0))>;
            if (!pool->IsPtrFromPool((const T*)a)) return;
            type = name; slot = (int)pool->GetIndex((const T*)a);
        };
        tryPool(GetBuildingPool(), "bldg"); tryPool(GetDummyPool(), "dummy"); tryPool(GetObjectPool(), "obj"); tryPool(GetPedPool(), "ped"); tryPool(GetVehiclePool(), "veh");
    }
    const int ref = (int)(int16)CModelInfo::GetModelInfo(model)->m_nRefCount;
    std::fprintf(h, "modrw rec=%d fc=%u ev=%s model=%d ent=%p type=%s slot=%d", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), ev, model, (const void*)e, type, slot);
    if (e) { const auto& p = e->GetPosition(); std::fprintf(h, " pos=%.3f,%.3f,%.3f rw=%d", p.x, p.y, p.z, const_cast<CEntity*>(e)->GetRwObject() ? 1 : 0); }
    std::fprintf(h, " ref=%d callers=", ref);
#ifdef _WIN32
    static const uintptr_t modBase = (uintptr_t)GetModuleHandleW(nullptr);
    void* bt[10] = {}; const USHORT c = RtlCaptureStackBackTrace(1, 10, bt, nullptr); // bt[0] = inside the hooked function, bt[1] = its caller ...
    for (USHORT i = 0; i < c; i++) std::fprintf(h, "%s%llx", i ? "," : "", (unsigned long long)((uintptr_t)bt[i] - modBase));
#endif
    std::fprintf(h, "\n"); std::fflush(h);
}
// BOOTLOG160 STMEM (log only, off by default, pure reads). NOTSA_BOOTLOG_STMEM=<file>, NOTSA_BOOTLOG_STMEM_REC (default 17150-17180,17780-17820; full 17100-17830), NOTSA_BOOTLOG_STMEM_MODEL (default 16756). See statehash.h.
static FILE* Stm160File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_STMEM", f, init); }
static int Stm160Model() { static const int m = [] { const char* e = std::getenv("NOTSA_BOOTLOG_STMEM_MODEL"); return e && *e ? std::atoi(e) : 16756; }(); return m; }
static bool Stm160Win() {
    static const bool any = std::getenv("NOTSA_BOOTLOG_STMEM") != nullptr;
    if (!any || !g_recording || !Stm160File()) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_STMEM_REC", "17150-17180,17780-17820");
    return Boot30In(ranges, LoadLogRecFrame());
}
static void Stm160Callers(FILE* h) {
    std::fprintf(h, " callers=");
#ifdef _WIN32
    static const uintptr_t modBase = (uintptr_t)GetModuleHandleW(nullptr);
    void* bt[6] = {}; const USHORT c = RtlCaptureStackBackTrace(2, 5, bt, nullptr); // skip helper + BootLogStmem*: bt[0] = hooked CStreaming function, bt[1..4] = its 4 callers
    for (USHORT i = 0; i < c; i++) std::fprintf(h, "%s%llx", i ? "," : "", (unsigned long long)((uintptr_t)bt[i] - modBase));
#endif
}
static void Stm160Head(FILE* h, const char* kind, const char* ev, int id) {
    char nm[96] = "-"; if (id >= 0) Sh12Name(id, nm, sizeof nm);
    std::fprintf(h, "%s rec=%d fc=%u rc=%llu ev=%s id=%d name=%s mtype=%d", kind, LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), ev, id, nm, id >= 0 ? (int)::GetModelType(id) : -1);
}
static unsigned s_stm160Last = 0; static bool s_stm160LastInit = false;
static int s_stm160LastState = -99;
#ifdef _MSC_VER
__declspec(noinline)
#endif
void BootLogStmem(const char* site, int id, long long delta) {
    static const bool any = std::getenv("NOTSA_BOOTLOG_STMEM") != nullptr;
    if (!any) return;
    const unsigned after = (unsigned)CStreaming::ms_memoryUsedBytes;
    s_stm160Last = after; s_stm160LastInit = true;
    if (!Stm160Win() || delta == 0) return;
    FILE* h = Stm160File();
    Stm160Head(h, "stmem", site, id);
    std::fprintf(h, " delta=%+lld before=%u total=%u cdSectors=%u state=%d", delta, (unsigned)(after - (unsigned)delta), after, id >= 0 ? (unsigned)CStreaming::GetInfo(id).GetCdSize() : 0u, id >= 0 ? (int)CStreaming::GetInfo(id).m_LoadState : -1);
    Stm160Callers(h); std::fprintf(h, "\n"); std::fflush(h);
}
#ifdef _MSC_VER
__declspec(noinline)
#endif
void BootLogStmemModel(const char* ev, int id, int a, int b) {
    static const bool any = std::getenv("NOTSA_BOOTLOG_STMEM") != nullptr;
    if (!any || id != Stm160Model()) return;
    FILE* h = Stm160File(); if (!h) return;
    Stm160Head(h, "m16756", ev, id);
    const auto& si = CStreaming::GetInfo(id);
    std::fprintf(h, " a=%d b=%d state=%d sflags=0x%x cdSize=%u memUsed=%u reqs=%d", a, b, (int)si.m_LoadState, (unsigned)si.m_Flags, (unsigned)si.GetCdSize(), (unsigned)CStreaming::ms_memoryUsedBytes, (int)CStreaming::ms_numModelsRequested);
    s_stm160LastState = (int)si.m_LoadState;
    Stm160Callers(h); std::fprintf(h, "\n"); std::fflush(h);
}
// per-frame poll (Update begin / pre_purge): load-state transitions of the watched model between the explicit hooks, and stmem changes with no known writer
void BootLogStmemPoll(const char* tag) {
    static const bool any = std::getenv("NOTSA_BOOTLOG_STMEM") != nullptr;
    if (!any) return;
    const unsigned now = (unsigned)CStreaming::ms_memoryUsedBytes;
    if (s_stm160LastInit && now != s_stm160Last && Stm160Win()) {
        FILE* h = Stm160File(); Stm160Head(h, "stmem", "UNTRACKED", -1);
        std::fprintf(h, " delta=%+lld before=%u total=%u at=%s\n", (long long)(int)(now - s_stm160Last), s_stm160Last, now, tag); std::fflush(h);
    }
    s_stm160Last = now; s_stm160LastInit = true;
    const int m = Stm160Model(); if (m < 0 || m >= 25000) return;
    const int st = (int)CStreaming::GetInfo(m).m_LoadState;
    if (st != s_stm160LastState) {
        FILE* h = Stm160File(); if (!h) return;
        Stm160Head(h, "m16756", "STATE", m);
        std::fprintf(h, " at=%s old=%d new=%d sflags=0x%x memUsed=%u\n", tag, s_stm160LastState, st, (unsigned)CStreaming::GetInfo(m).m_Flags, now); std::fflush(h);
        s_stm160LastState = st;
    }
}
// RequestModelStream: log the channel's model list when it holds the watched model
void BootLogStmemChannel(int chIdx, const int* ids, int n, int sectors) {
    static const bool any = std::getenv("NOTSA_BOOTLOG_STMEM") != nullptr;
    if (!any) return;
    bool has = false; for (int i = 0; i < n; i++) if (ids[i] == Stm160Model()) has = true;
    if (!has) return;
    FILE* h = Stm160File(); if (!h) return;
    Stm160Head(h, "m16756", "chanRead", Stm160Model());
    std::fprintf(h, " ch=%d sectors=%d ids=", chIdx, sectors);
    for (int i = 0; i < n; i++) if (ids[i] >= 0) std::fprintf(h, "%s%d", i ? "," : "", ids[i]);
    std::fprintf(h, " memUsed=%u", (unsigned)CStreaming::ms_memoryUsedBytes);
    Stm160Callers(h); std::fprintf(h, "\n"); std::fflush(h);
}
static void BootLog150Frame() {
    if (!Objnew150Win()) return;
    auto* pool = GetObjectPool(); if (!pool) return;
    FILE* h = Objnew150File();
    static std::vector<const CObject*> prev; // pointer per slot at the previous frame end (null = free)
    const int n = (int)pool->GetSize(); if ((int)prev.size() < n) prev.resize(n, nullptr);
    for (int s = 0; s < n; s++) {
        const CObject* o = pool->GetAt(s);
        if (o && prev[s] != o) {
            const auto& p = o->GetPosition();
            std::fprintf(h, "objnew.new rec=%d fc=%u slot=%d model=%d objType=%d dummy=%d pos=%.3f,%.3f,%.3f usesCol=%d isStatic=%d\n", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), s, (int)o->m_nModelIndex, (int)o->m_nObjectType, o->m_pDummyObject ? 1 : 0, p.x, p.y, p.z, (int)o->m_bUsesCollision, (int)o->m_bIsStatic);
        }
        prev[s] = o;
    }
    std::fflush(h);
}
// BOOTLOG152 GRP (log only, off by default, pure reads). NOTSA_BOOTLOG_GRP=<file>, NOTSA_BOOTLOG_GRP_REC=lo-hi[,..] (default 0-10000000). See statehash.h.
static FILE* Grp152File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_GRP", f, init); }
static bool Grp152Win() {
    static const bool any = std::getenv("NOTSA_BOOTLOG_GRP") != nullptr;
    if (!any || !Grp152File()) return false;
    if (!g_recording) return true; // creation before the recorded frames: rec=-1
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_GRP_REC", "0-10000000");
    return Boot30In(ranges, LoadLogRecFrame());
}
#ifdef _MSC_VER
__declspec(noinline)
#endif
void BootLogGrpEv(const char* field, const void* obj, bool objIsIntel, int oldv, int newv) {
    if (!Grp152Win()) return;
    int g = -1;
    for (int i = 0; i < 8; i++) {
        const void* a = objIsIntel ? (const void*)&CPedGroups::ms_groups[i].GetIntelligence() : (const void*)&CPedGroups::ms_groups[i];
        if (a == obj) { g = i; break; }
    }
    FILE* h = Grp152File();
    std::fprintf(h, "grp.ev rec=%d fc=%u g=%d field=%s old=%d new=%d callers=", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), g, field, oldv, newv);
#ifdef _WIN32
    static const uintptr_t modBase = (uintptr_t)GetModuleHandleW(nullptr);
    void* bt[10] = {}; const USHORT c = RtlCaptureStackBackTrace(1, 10, bt, nullptr);
    for (USHORT i = 0; i < c; i++) std::fprintf(h, "%s%llx", i ? "," : "", (unsigned long long)((uintptr_t)bt[i] - modBase));
#endif
    std::fprintf(h, "\n"); std::fflush(h);
}
// BOOTLOG153 DM (log only, off by default, pure reads). NOTSA_BOOTLOG_DM=<file>, NOTSA_BOOTLOG_DM_REC=lo-hi[,..] (default 11190-11210). See statehash.h.
static FILE* Dm153File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_DM", f, init); }
static bool Dm153Win() {
    static const bool any = std::getenv("NOTSA_BOOTLOG_DM") != nullptr;
    if (!any || !g_recording || !Dm153File()) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_DM_REC", "11190-11210");
    return Boot30In(ranges, LoadLogRecFrame());
}
static void Dm153Callers(FILE* h) {
#ifdef _WIN32
    static const uintptr_t modBase = (uintptr_t)GetModuleHandleW(nullptr);
    void* bt[10] = {}; const USHORT c = RtlCaptureStackBackTrace(2, 10, bt, nullptr); // skip the log function and the hooked function: bt[0] = the hooked function's caller
    for (USHORT i = 0; i < c; i++) std::fprintf(h, "%s%llx", i ? "," : "", (unsigned long long)((uintptr_t)bt[i] - modBase));
#endif
}
static void Dm153Row(FILE* h, const CDecision& d) { // every choice: task,p0..p3,b0,b1
    for (int i = 0; i < CDecision::MAX_NUM_CHOICES; i++)
        std::fprintf(h, "%s%d,%d,%d,%d,%d,%d,%d", i ? ";" : "", (int)d.m_Tasks[i], (int)d.m_Probs[i][0], (int)d.m_Probs[i][1], (int)d.m_Probs[i][2], (int)d.m_Probs[i][3], (int)d.m_Bools[i][0], (int)d.m_Bools[i][1]);
}
#ifdef _MSC_VER
__declspec(noinline)
#endif
void BootLogDm(const char* kind, const CDecisionMaker* dm, int idx, int dmt, int eventType, int eventIdx, int src, bool inVeh, int avoid1, int avoid2, int avoid3, int seek, const CPed* ped, const CPedGroup* grp, int task, uint64_t randBefore) {
    if (!Dm153Win()) return;
    FILE* h = Dm153File();
    std::fprintf(h, "dm rec=%d fc=%u level=%s table=%s idx=%d ptr=%p dmt=%d evType=%d evIdx=%d srcType=%d inVeh=%d avoid=%d,%d,%d seek=%d", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), grp ? "group" : "ped", kind, idx, (const void*)dm, dmt, eventType, eventIdx, src, (int)inVeh, avoid1, avoid2, avoid3, seek);
    if (ped) { auto* intel = const_cast<CPed*>(ped)->GetIntelligence(); std::fprintf(h, " ped=%d model=%d pedDmt=%d pedDmtInGroup=%d", (int)CPools::GetPedRef(const_cast<CPed*>(ped)), (int)ped->m_nModelIndex, (int)intel->m_nDecisionMakerType, (int)intel->m_nDecisionMakerTypeInGroup); }
    if (grp) std::fprintf(h, " group=%d mission=%d", CPedGroups::GetGroupId(const_cast<CPedGroup*>(grp)), (int)grp->m_bIsMissionGroup);
    std::fprintf(h, " task=%d rand=%llu-%llu row=", task, (unsigned long long)randBefore, (unsigned long long)notsa::rr::RandCountNow());
    if (dm && eventIdx >= 0 && eventIdx < (int)dm->m_aDecisions.size()) Dm153Row(h, dm->m_aDecisions[eventIdx]); else std::fprintf(h, "-");
    std::fprintf(h, " callers=");
    Dm153Callers(h);
    std::fprintf(h, "\n"); std::fflush(h);
}
#ifdef _MSC_VER
__declspec(noinline)
#endif
void BootLogDmAddEvent(const void* intel, int outerType, int innerType, const CEntity* src, const char* why, bool accepted) {
    if (!Dm153Win()) return;
    FILE* h = Dm153File();
    int g = -1; for (int i = 0; i < 8; i++) if ((const void*)&CPedGroups::ms_groups[i].GetIntelligence() == intel) { g = i; break; }
    std::fprintf(h, "dm.addevent rec=%d fc=%u group=%d evType=%d innerEvType=%d accepted=%d why=%s", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), g, outerType, innerType, (int)accepted, why);
    if (src) { std::fprintf(h, " src=%s model=%d", src->GetIsTypePed() ? "ped" : "other", (int)src->m_nModelIndex); if (src->GetIsTypePed()) std::fprintf(h, " ped=%d", (int)CPools::GetPedRef(const_cast<CPed*>(static_cast<const CPed*>(src)))); } else std::fprintf(h, " src=none");
    std::fprintf(h, " callers=");
    Dm153Callers(h);
    std::fprintf(h, "\n"); std::fflush(h);
}
static void BootLog153Load() { // once, first recorded frame: the loaded rows of the default decision makers for event type 15 (via m_EventIndices) and raw index 15
    static bool done = false;
    if (done || !std::getenv("NOTSA_BOOTLOG_DM") || !g_recording || !Dm153File()) return;
    done = true;
    FILE* h = Dm153File();
    auto* t = CDecisionMakerTypes::GetInstance();
    struct E { const char* name; const CDecisionMaker* dm; };
    std::vector<E> list = { {"DefaultRandomPed", &t->m_DefaultRandomPedDecisionMaker}, {"DefaultMissionPed", &t->m_DefaultMissionPedDecisionMaker}, {"DefaultPlayerPed", &t->m_DefaultPlayerPedDecisionMaker}, {"DefaultRandomPedGroup", &t->m_DefaultRandomPedGroupDecisionMaker}, {"DefaultMissionPedGroup", &t->m_DefaultMissionPedGroupDecisionMaker} };
    static char names[20][24]; for (int i = 0; i < 20; i++) { std::snprintf(names[i], sizeof names[i], "DecisionMakers[%d]", i); list.push_back({names[i], &t->m_DecisionMakers[i]}); }
    const int evIdx = t->m_EventIndices[15];
    for (const auto& e : list) {
        std::fprintf(h, "dm.load rec=%d fc=%u table=%s ptr=%p evType15->evIdx=%d row=", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), e.name, (const void*)e.dm, evIdx);
        if (evIdx >= 0 && evIdx < (int)e.dm->m_aDecisions.size()) Dm153Row(h, e.dm->m_aDecisions[evIdx]); else std::fprintf(h, "-");
        std::fprintf(h, " rawIdx15row=");
        Dm153Row(h, e.dm->m_aDecisions[15]);
        std::fprintf(h, "\n");
    }
    std::fprintf(h, "dm.load.idx evIdx for evType 0..%d:", (int)t->m_EventIndices.size() - 1); for (int i = 0; i < (int)t->m_EventIndices.size(); i++) std::fprintf(h, " %d", t->m_EventIndices[i]); std::fprintf(h, "\n");
    std::fflush(h);
}
// BOOTLOG154 IGEQ (log only, off by default, pure reads). NOTSA_BOOTLOG_IGEQ=<file>, NOTSA_BOOTLOG_IGEQ_REC=lo-hi[,..] (default 9900-11202), NOTSA_BOOTLOG_IGEQ_SLOT=<ped pool slot> (default 15). See statehash.h.
static FILE* Igeq154File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_IGEQ", f, init); }
static bool Igeq154Win() {
    static const bool any = std::getenv("NOTSA_BOOTLOG_IGEQ") != nullptr;
    if (!any || !g_recording || !Igeq154File()) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_IGEQ_REC", "9900-11202");
    return Boot30In(ranges, LoadLogRecFrame());
}
static int Igeq154Slot() { static const int s = [] { const char* e = std::getenv("NOTSA_BOOTLOG_IGEQ_SLOT"); return e && *e ? std::atoi(e) : 15; }(); return s; }
// "label=<ptr> {pool state}" ; the pointer is dereferenced only when it is a LIVE ped pool slot (the pool flag is read first)
static void Igeq154Ped(FILE* h, const char* label, const void* p, const void* refHolder) {
    std::fprintf(h, " %s=%p", label, p);
    if (!p) return;
    auto* pool = GetPedPool();
    if (!pool || !pool->IsPtrFromPool((const CPed*)p)) { std::fprintf(h, "(notInPedPool)"); return; }
    const int idx = (int)pool->GetIndex((const CPed*)p);
    const unsigned flag = pool->DbgSlotByte((size_t)idx);
    if (pool->IsFreeSlotAtIndex((size_t)idx)) { std::fprintf(h, "(slot=%d FREE flag=0x%02x)", idx, flag); return; }
    auto* ped = const_cast<CPed*>((const CPed*)p);
    std::fprintf(h, "(slot=%d live flag=0x%02x ref=%d model=%d hp=%.3f alive=%d createdBy=%d g0member=%d", idx, flag, (idx << 8) | (int)(flag & 0x7f), (int)ped->m_nModelIndex, (double)ped->m_fHealth, (int)ped->IsAlive(), (int)ped->GetCreatedBy(), CPedGroups::ms_groups[0].GetMembership().GetMemberId(ped));
    if (refHolder) { bool reg = false; int n = 0; for (auto* r = ped->m_pReferences; r && n < 200; r = r->m_pNext, n++) if ((const void*)r->m_ppEntity == refHolder) { reg = true; break; } std::fprintf(h, " registeredRef=%d", (int)reg); }
    std::fprintf(h, ")");
}
#ifdef _MSC_VER
__declspec(noinline)
#endif
void BootLogIgeqAdd(const CPed* ped, const CPedGroup* grp, const CEvent* ev, const char* why, bool res, int slot, int extra) {
    if (!Igeq154Win()) return;
    FILE* h = Igeq154File();
    std::fprintf(h, "igeq.add rec=%d fc=%u now=%u result=%d why=%s qslot=%d extraTime=%d evType=%d group=%d", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned)CTimer::GetTimeInMS(), (int)res, why, slot, extra, ev ? (int)ev->GetEventType() : -1, grp ? CPedGroups::GetGroupId(grp) : -1);
    Igeq154Ped(h, "ped", ped, nullptr);
    Igeq154Ped(h, "evSrc", ev ? (const void*)ev->GetSourceEntity() : nullptr, nullptr);
    std::fprintf(h, " callers="); Dm153Callers(h); std::fprintf(h, "\n"); std::fflush(h);
}
#ifdef _MSC_VER
__declspec(noinline)
#endif
void BootLogIgeqProc(const CInformGroupEvent* e, const char* stage, int groupId, bool active) {
    if (!Igeq154Win()) return;
    const bool enter = std::strcmp(stage, "enter") == 0;
    if (enter && !((e->m_Ped || e->m_Event) && (!e->m_Ped || (uint32)e->m_Time < (uint32)CTimer::GetTimeInMS()))) return; // only entries that are handled / dropped now
    FILE* h = Igeq154File();
    std::fprintf(h, "igeq.proc rec=%d fc=%u now=%u stage=%s qslot=%d time=%d group=%d active=%d evType=%d", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned)CTimer::GetTimeInMS(), stage, (int)(e - CInformGroupEventQueue::ms_informGroupEvents.data()), (int)e->m_Time, groupId, (int)active, e->m_Event ? (int)e->m_Event->GetEventType() : -1);
    Igeq154Ped(h, "m_Ped", e->m_Ped, &e->m_Ped);
    Igeq154Ped(h, "evSrc", e->m_Event ? (const void*)e->m_Event->GetSourceEntity() : nullptr, nullptr);
    std::fprintf(h, " callers="); Dm153Callers(h); std::fprintf(h, "\n"); std::fflush(h);
}
#ifdef _MSC_VER
__declspec(noinline)
#endif
void BootLogIgeqPed(const char* tag, const CEntity* e) {
    if (!Igeq154Win() || !e) return;
    auto* pool = GetPedPool(); if (!pool || !pool->IsPtrFromPool((const CPed*)e)) return;
    const int idx = (int)pool->GetIndex((const CPed*)e); if (idx != Igeq154Slot()) return;
    FILE* h = Igeq154File();
    std::fprintf(h, "igeq.pedrm rec=%d fc=%u tag=%s slot=%d ptr=%p flagBefore=0x%02x model=%d callers=", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), tag, idx, (const void*)e, (unsigned)pool->DbgSlotByte((size_t)idx), (int)e->m_nModelIndex);
    Dm153Callers(h); std::fprintf(h, "\n"); std::fflush(h);
}
void BootLogIgeqAddEvent(const void* intel, int outerType, int innerType, const CEntity* src, const char* why, bool accepted) {
    if (!Igeq154Win()) return;
    FILE* h = Igeq154File();
    int g = -1; for (int i = 0; i < 8; i++) if ((const void*)&CPedGroups::ms_groups[i].GetIntelligence() == intel) { g = i; break; }
    std::fprintf(h, "igeq.addevent rec=%d fc=%u group=%d outer=%d inner=%d accepted=%d why=%s", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), g, outerType, innerType, (int)accepted, why);
    Igeq154Ped(h, "src", src, nullptr);
    std::fprintf(h, " callers="); Dm153Callers(h); std::fprintf(h, "\n"); std::fflush(h);
}
// BOOTLOG156 FALLANIM (log only, off by default, pure reads). NOTSA_BOOTLOG_FALLANIM=<file>, NOTSA_BOOTLOG_FALLANIM_REC=lo-hi[,..] (default 4100-4216), NOTSA_BOOTLOG_FALLANIM_ID (default 106). See statehash.h.
static FILE* Fa156File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_FALLANIM", f, init); }
static bool Fa156Win() {
    static const bool any = std::getenv("NOTSA_BOOTLOG_FALLANIM") != nullptr;
    if (!any || !g_recording || !Fa156File()) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_FALLANIM_REC", "4100-4216");
    return Boot30In(ranges, LoadLogRecFrame());
}
static int Fa156Id() { static const int s = [] { const char* e = std::getenv("NOTSA_BOOTLOG_FALLANIM_ID"); return e && *e ? std::atoi(e) : 106; }(); return s; }
// BOOTLOG161 PEDANIM: NOTSA_BOOTLOG_FALLANIM_PEDSLOT=<n> (ped pool slot; -1/unset = the player as in BOOTLOG156). With a slot every anim of that ped is logged (the _ID filter applies only if NOTSA_BOOTLOG_FALLANIM_ID is set).
static int Fa161Slot() { static const int s = [] { const char* e = std::getenv("NOTSA_BOOTLOG_FALLANIM_PEDSLOT"); return e && *e ? std::atoi(e) : -1; }(); return s; }
static bool Fa161IdSet() { static const bool s = [] { const char* e = std::getenv("NOTSA_BOOTLOG_FALLANIM_ID"); return e && *e; }(); return s; }
static CPed* Fa161Ped() { const int s = Fa161Slot(); return s >= 0 && s < (int)GetPedPool()->GetSize() ? GetPedPool()->GetAt(s) : nullptr; }
static RpClump* g_Fa161CreateClump = nullptr; // set while an association is being created for a clump (Start / SyncAnimation run before it is linked)
static bool Fa161Owns(const CAnimBlendAssociation* a) { // the association belongs to the watched ped's clump (linked, or being created for it)
    CPed* p = Fa161Ped(); if (!p || !a || !p->GetRpClump() || !RpAnimBlendClumpIsInitialized(p->GetRpClump())) return false;
    if (g_Fa161CreateClump == p->GetRpClump()) return true;
    for (auto* l = RpAnimBlendClumpGetData(p->GetRpClump())->m_AnimList.next; l; l = l->next) if (CAnimBlendAssociation::FromLink(l) == a) return true;
    return false;
}
static bool Fa161Match(const CAnimBlendAssociation* a, int animId) { return Fa161Owns(a) && (!Fa161IdSet() || animId == Fa156Id()); }
Fa161CreateScope::Fa161CreateScope(const RpClump* c) { prev = g_Fa161CreateClump; g_Fa161CreateClump = const_cast<RpClump*>(c); }
Fa161CreateScope::~Fa161CreateScope() { g_Fa161CreateClump = const_cast<RpClump*>(prev); }
static int Fa156Seq() { static int rec = -1, seq = 0; const int r = LoadLogRecFrame(); if (r != rec) { rec = r; seq = 0; } return seq++; }
static unsigned Fa156Bits(float v) { unsigned b; std::memcpy(&b, &v, 4); return b; }
static void Fa156F(FILE* h, const char* n, float v) { std::fprintf(h, " %s=%08x/%.9g", n, Fa156Bits(v), (double)v); }
static CAnimBlendAssociation* Fa156PlayerAssoc() {
    CPed* p = Fa161Slot() >= 0 ? Fa161Ped() : (CPed*)FindPlayerPed(); if (!p || !p->GetRpClump() || !RpAnimBlendClumpIsInitialized(p->GetRpClump())) return nullptr;
    return RpAnimBlendClumpGetAssociation(p->GetRpClump(), (uint32)Fa156Id());
}
static FILE* Fa156Head(const char* kind, const char* tag) {
    FILE* h = Fa156File();
    std::fprintf(h, "fa.%s rec=%d seq=%d fc=%u rc=%llu tag=%s", kind, LoadLogRecFrame(), Fa156Seq(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), tag);
    return h;
}
static void Fa156State(FILE* h, const CAnimBlendAssociation* a) {
    std::fprintf(h, " assoc=%p player=%d id=%d group=%d flags=%04x", (const void*)a, (int)(a == Fa156PlayerAssoc()), (int)a->m_AnimId, (int)a->m_AnimGroupId, (unsigned)a->m_Flags);
    Fa156F(h, "time", a->m_CurrentTime); Fa156F(h, "speed", a->m_Speed); Fa156F(h, "timeStep", a->m_TimeStep); Fa156F(h, "blend", a->m_BlendAmount); Fa156F(h, "delta", a->m_BlendDelta);
    std::fprintf(h, " total=%.9g playing=%d looped=%d", (double)(a->m_BlendHier ? a->m_BlendHier->m_fTotalTime : -1.f), (int)a->IsPlaying(), (int)a->IsLooped());
}
void BootLogFallChk(const char* tag) { // per-frame checkpoint of the player's anim: a row whenever the anim exists (or just vanished)
    if (!Fa156Win() || Fa161Slot() >= 0) return; // (with a ped slot the checkpoints are the full lists, see BootLogFallChkClump)
    static const void* prev = nullptr;
    const CAnimBlendAssociation* a = Fa156PlayerAssoc();
    if (!a && !prev) return;
    FILE* h = Fa156Head("chk", tag);
    if (a) Fa156State(h, a); else std::fprintf(h, " assoc=none(prev %p)", prev);
    std::fprintf(h, "\n"); std::fflush(h);
    prev = a;
}
static void Fa161Vec(FILE* h, const char* n, float x, float y, float z) { std::fprintf(h, " %s=%08x,%08x,%08x/%.9g,%.9g,%.9g", n, Fa156Bits(x), Fa156Bits(y), Fa156Bits(z), (double)x, (double)y, (double)z); }
static void Fa161List(const char* tag, CPed* p) { // the full association list of the watched ped + m_vecAnimMovingShiftLocal
    FILE* h = Fa156Head("list", tag);
    int n = 0; if (RpAnimBlendClumpIsInitialized(p->GetRpClump())) for (auto* l = RpAnimBlendClumpGetData(p->GetRpClump())->m_AnimList.next; l; l = l->next) n++;
    std::fprintf(h, " slot=%d model=%d n=%d", Fa161Slot(), (int)p->m_nModelIndex, n);
    Fa156F(h, "shiftLocalX", p->m_vecAnimMovingShiftLocal.x); Fa156F(h, "shiftLocalY", p->m_vecAnimMovingShiftLocal.y);
    std::fprintf(h, "\n");
    int i = 0;
    if (RpAnimBlendClumpIsInitialized(p->GetRpClump())) for (auto* l = RpAnimBlendClumpGetData(p->GetRpClump())->m_AnimList.next; l; l = l->next, i++) {
        const auto* a = CAnimBlendAssociation::FromLink(l);
        std::fprintf(h, "fa.assocrow rec=%d seq=%d fc=%u tag=%s idx=%d id=%d group=%d flags=%04x", LoadLogRecFrame(), Fa156Seq(), (unsigned)CTimer::GetFrameCounter(), tag, i, (int)a->m_AnimId, (int)a->m_AnimGroupId, (unsigned)a->m_Flags);
        Fa156F(h, "time", a->m_CurrentTime); Fa156F(h, "speed", a->m_Speed); Fa156F(h, "timeStep", a->m_TimeStep); Fa156F(h, "blend", a->m_BlendAmount); Fa156F(h, "delta", a->m_BlendDelta);
        std::fprintf(h, " total=%.9g playing=%d\n", (double)(a->m_BlendHier ? a->m_BlendHier->m_fTotalTime : -1.f), (int)a->IsPlaying());
    }
    std::fflush(h);
}
void BootLogFallChkClump(const char* tag, const RpClump* clump) {
    if (Fa161Slot() >= 0) { CPed* p = Fa161Ped(); if (p && clump && (const void*)p->GetRpClump() == (const void*)clump && Fa156Win()) Fa161List(tag, p); return; }
    const CPlayerPed* p = FindPlayerPed(); if (p && clump && (const void*)p->GetRpClump() == (const void*)clump) BootLogFallChk(tag);
}
static bool Fa161On(const CEntity* e) { return Fa161Slot() >= 0 && e && Fa161Ped() == (const CPed*)e && Fa156Win(); }
void BootLogFallMs(const char* tag, const CEntity* e, const void* before3, bool after) { // m_vecMoveSpeed of the watched ped around a CJVEL scope / at a mark (before3 = float[3] taken at the scope entry)
    if (!Fa161On(e)) return;
    const CPed* p = static_cast<const CPed*>(e);
    FILE* h = Fa156Head("ms", tag);
    std::fprintf(h, " phase=%s", before3 ? (after ? "out" : "in") : "mark");
    if (before3) { const float* b = (const float*)before3; Fa161Vec(h, "msBefore", b[0], b[1], b[2]); }
    Fa161Vec(h, "ms", p->m_vecMoveSpeed.x, p->m_vecMoveSpeed.y, p->m_vecMoveSpeed.z);
    Fa156F(h, "shiftLocalX", p->m_vecAnimMovingShiftLocal.x); Fa156F(h, "shiftLocalY", p->m_vecAnimMovingShiftLocal.y);
    std::fprintf(h, " callers="); Dm153Callers(h); std::fprintf(h, "\n"); std::fflush(h);
}
bool BootLogFallPedIs(const CEntity* e) { return Fa161On(e); }
void BootLogFallUpd(const CPed* p, float dx0, float dy0, float dx, float dy, const char* branch) { // CPed::UpdatePosition of the watched ped
    if (!Fa161On(p)) return;
    FILE* h = Fa156Head("upd", branch);
    Fa156F(h, "d0x", dx0); Fa156F(h, "d0y", dy0); Fa156F(h, "dx", dx); Fa156F(h, "dy", dy); Fa156F(h, "msX", p->m_vecMoveSpeed.x); Fa156F(h, "msY", p->m_vecMoveSpeed.y);
    Fa156F(h, "msAfterX(pred)", p->m_vecMoveSpeed.x + dx); Fa156F(h, "msAfterY(pred)", p->m_vecMoveSpeed.y + dy);
    std::fprintf(h, "\n"); std::fflush(h);
}
void BootLogFallGun(const char* tag, const CPed* ped, const void* animV, const void* wiV, std::initializer_list<std::pair<const char*, double>> fl) { // CTaskSimpleUseGun::ProcessAnim rows of the watched ped
    if (!Fa161On(ped)) return;
    const auto* anim = static_cast<const CAnimBlendAssociation*>(animV); const auto* wi = static_cast<const CWeaponInfo*>(wiV);
    FILE* h = Fa156Head("gun", tag);
    if (anim) std::fprintf(h, " anim=%p id=%d", (const void*)anim, (int)anim->m_AnimId);
    if (wi) {
        auto* mp = const_cast<CPed*>(ped);
        const auto wt = mp->GetActiveWeapon().GetType(); const auto sk = mp->GetWeaponSkill();
        std::fprintf(h, " wtype=0x%x pedSkill=%d wiSkillLevel=%d wiIndexUsed=%u wi=%p", (unsigned)wt, (int)sk, (int)wi->m_nSkillLevel.m_Value, (unsigned)CWeaponInfo::GetWeaponInfoIndex(wt, sk), (const void*)wi);
        Fa156F(h, "loopStart", wi->m_fAnimLoopStart); Fa156F(h, "loopEnd", wi->m_fAnimLoopEnd); Fa156F(h, "loopFire", wi->m_fAnimLoopFire);
        Fa156F(h, "loop2Start", wi->m_fAnimLoop2Start); Fa156F(h, "loop2End", wi->m_fAnimLoop2End); Fa156F(h, "loop2Fire", wi->m_fAnimLoop2Fire);
    }
    for (const auto& f : fl) {
        if ((double)(float)f.second == f.second) Fa156F(h, f.first, (float)f.second);
        else { unsigned long long b; std::memcpy(&b, &f.second, 8); std::fprintf(h, " %s=%016llx/%.17g", f.first, b, f.second); }
    }
    std::fprintf(h, " callers="); Dm153Callers(h); std::fprintf(h, "\n"); std::fflush(h);
}
#ifdef _MSC_VER
__declspec(noinline)
#endif
Fa156AssocScope::Fa156AssocScope(const char* t, const CAnimBlendAssociation* an, float a0) {
    if (!an || !Fa156Win()) return;
    if (Fa161Slot() >= 0) { if (!Fa161Match(an, (int)an->m_AnimId)) return; } else if ((int)an->m_AnimId != Fa156Id()) return;
    tag = t; a = an; arg = a0; tBefore = an->m_CurrentTime; spBefore = an->m_Speed; tsBefore = an->m_TimeStep; bdBefore = an->m_BlendDelta; baBefore = an->m_BlendAmount;
}
#ifdef _MSC_VER
__declspec(noinline)
#endif
Fa156AssocScope::~Fa156AssocScope() {
    if (!tag) return;
    FILE* h = Fa156Head("assoc", tag);
    Fa156F(h, "arg", arg); Fa156F(h, "timeBefore", tBefore); Fa156F(h, "speedBefore", spBefore); Fa156F(h, "timeStepBefore", tsBefore); Fa156F(h, "deltaBefore", bdBefore); Fa156F(h, "blendBefore", baBefore);
    Fa156State(h, a);
    std::fprintf(h, " callers="); Dm153Callers(h); std::fprintf(h, "\n"); std::fflush(h);
}
#ifdef _MSC_VER
__declspec(noinline)
#endif
void BootLogFallCreate(const char* tag, int group, int animId, float blendDelta, const CAnimBlendAssociation* res) {
    if (!Fa156Win()) return;
    if (Fa161Slot() >= 0) { if (!res || !Fa161Match(res, animId)) return; } else if (animId != Fa156Id()) return;
    FILE* h = Fa156Head("create", tag);
    std::fprintf(h, " group=%d animId=%d", group, animId); Fa156F(h, "blendDelta", blendDelta);
    if (res) Fa156State(h, res); else std::fprintf(h, " assoc=null");
    std::fprintf(h, " callers="); Dm153Callers(h); std::fprintf(h, "\n"); std::fflush(h);
}
#ifdef _MSC_VER
__declspec(noinline)
#endif
void BootLogFallTask(const char* tag, const CPed* ped, const char* branch, const void* taskAnim, std::initializer_list<std::pair<const char*, float>> fl) {
    if (!Fa156Win() || !ped) return;
    const CPed* p = Fa161Slot() >= 0 ? Fa161Ped() : (const CPed*)FindPlayerPed(); if ((const void*)p != (const void*)ped) return;
    FILE* h = Fa156Head("task", tag);
    std::fprintf(h, " branch=%s m_pAnim=%p knockedUp=%d knockedOffBike=%d standing=%d wasStanding=%d pedState=%d", branch ? branch : "-", taskAnim, (int)ped->bKnockedUpIntoAir, (int)ped->bKnockedOffBike, (int)ped->bIsStanding, (int)ped->bWasStanding, (int)ped->m_nPedState);
    for (const auto& f : fl) std::fprintf(h, " %s=%d", f.first, (int)f.second);
    if (const auto* a = Fa156PlayerAssoc()) Fa156State(h, a); else std::fprintf(h, " assoc=none");
    std::fprintf(h, " callers="); Dm153Callers(h); std::fprintf(h, "\n"); std::fflush(h);
}
// BOOTLOG157 SHOT (log only, off by default, pure reads). NOTSA_BOOTLOG_SHOT=<file>, NOTSA_BOOTLOG_SHOT_FC=lo-hi[,..] (default 12168-12171), NOTSA_BOOTLOG_SHOT_PEDS (default 1027,3843). See statehash.h.
const CEntity* g_Shot157Ent = nullptr;
static bool s_sh157Active = false; static const CEntity* s_sh157Shooter = nullptr; static const CEntity* s_sh157Target = nullptr;
static FILE* Sh157File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_SHOT", f, init); }
static bool Sh157Win() {
    static const bool any = std::getenv("NOTSA_BOOTLOG_SHOT") != nullptr;
    if (!any || !g_recording || !Sh157File()) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_SHOT_FC", "12158-12171");
    return Boot30In(ranges, (int)CTimer::GetFrameCounter());
}
bool BootLogShotOn() { return Sh157Win(); }
bool BootLogShotActive() { return s_sh157Active && Sh157Win(); }
static int Sh157Seq() { static unsigned fc = ~0u; static int seq = 0; const unsigned c = (unsigned)CTimer::GetFrameCounter(); if (c != fc) { fc = c; seq = 0; } return seq++; }
static unsigned Sh157Bits(float v) { unsigned b; std::memcpy(&b, &v, 4); return b; }
static void Sh157Callers(FILE* h) {
#ifdef _WIN32
    static const uintptr_t modBase = (uintptr_t)GetModuleHandleW(nullptr);
    void* bt[5] = {}; const USHORT c = RtlCaptureStackBackTrace(2, 5, bt, nullptr); // bt[0] = inside the function that called the log function, then its callers
    for (USHORT i = 0; i < c; i++) std::fprintf(h, "%s%llx", i ? "," : "", (unsigned long long)((uintptr_t)bt[i] - modBase));
#endif
}
static void Sh157Vals(FILE* h, const char* names, const Bl121V* v, size_t n) {
    std::string nm = names ? names : ""; size_t b = 0;
    for (size_t k = 0; k < n; k++) {
        size_t c = nm.find(',', b); if (c == std::string::npos) c = nm.size();
        const std::string one = b < nm.size() ? nm.substr(b, c - b) : std::string("v") + std::to_string(k);
        b = c + 1;
        if (v[k].isF) std::fprintf(h, " %s=%08x/%.9g", one.c_str(), Sh157Bits(v[k].f), (double)v[k].f);
        else std::fprintf(h, " %s=%lld", one.c_str(), v[k].i);
    }
}
static FILE* Sh157Head(const char* tag) {
    FILE* h = Sh157File();
    std::fprintf(h, "shot.%s rec=%d fc=%u seq=%d rand=%llu", tag, LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), Sh157Seq(), (unsigned long long)RandCountNow());
    return h;
}
#ifdef _MSC_VER
__declspec(noinline)
#endif
void BootLogShotRow(const char* tag, const char* names, std::initializer_list<Bl121V> v, bool callers, const char* extra) {
    if (!Sh157Win()) return;
    FILE* h = Sh157Head(tag);
    Sh157Vals(h, names, v.begin(), v.size());
    if (extra) std::fprintf(h, " %s", extra);
    if (callers) { std::fprintf(h, " callers="); Sh157Callers(h); }
    std::fprintf(h, "\n"); std::fflush(h);
}
static int Sh157Handle(const CEntity* e) {
    if (!e) return -1;
    if (e->GetIsTypePed()) return (int)CPools::GetPedRef(const_cast<CPed*>(static_cast<const CPed*>(e)));
    if (e->GetIsTypeVehicle()) return (int)CPools::GetVehicleRef(const_cast<CVehicle*>(static_cast<const CVehicle*>(e)));
    return -1;
}
static void Sh157F(FILE* h, const char* n, float v) { std::fprintf(h, " %s=%08x/%.9g", n, Sh157Bits(v), (double)v); }
static void Sh157V3(FILE* h, const char* n, const CVector& v) { char b[32]; std::snprintf(b, sizeof b, "%s.x", n); Sh157F(h, b, v.x); std::snprintf(b, sizeof b, "%s.y", n); Sh157F(h, b, v.y); std::snprintf(b, sizeof b, "%s.z", n); Sh157F(h, b, v.z); }
static void Sh157EntStr(FILE* h, const char* pre, const CEntity* e) {
    std::fprintf(h, " %s=%s", pre, e ? "" : "null");
    if (!e) return;
    std::fprintf(h, "type%d:h%d:m%d", (int)e->GetType(), Sh157Handle(e), (int)e->m_nModelIndex);
}
static void Sh157Mat(FILE* h, const char* n, const CMatrix& m) {
    char b[32];
    std::snprintf(b, sizeof b, "%s.r", n); Sh157V3(h, b, m.GetRight()); std::snprintf(b, sizeof b, "%s.f", n); Sh157V3(h, b, m.GetForward());
    std::snprintf(b, sizeof b, "%s.u", n); Sh157V3(h, b, m.GetUp()); std::snprintf(b, sizeof b, "%s.p", n); Sh157V3(h, b, m.GetPosition());
}
static void Sh157RwMat(FILE* h, const char* n, const RwMatrix* m) {
    if (!m) { std::fprintf(h, " %s=null", n); return; }
    char b[32];
    std::snprintf(b, sizeof b, "%s.r", n); Sh157V3(h, b, CVector{ m->right.x, m->right.y, m->right.z }); std::snprintf(b, sizeof b, "%s.u", n); Sh157V3(h, b, CVector{ m->up.x, m->up.y, m->up.z });
    std::snprintf(b, sizeof b, "%s.a", n); Sh157V3(h, b, CVector{ m->at.x, m->at.y, m->at.z }); std::snprintf(b, sizeof b, "%s.p", n); Sh157V3(h, b, CVector{ m->pos.x, m->pos.y, m->pos.z });
}
static const std::vector<int>& Sh157Peds() {
    static const std::vector<int> ids = [] { std::vector<int> r; const char* e = std::getenv("NOTSA_BOOTLOG_SHOT_PEDS"); std::string s = e && *e ? e : "1027,3843"; size_t b = 0;
        while (b < s.size()) { size_t c = s.find(',', b); if (c == std::string::npos) c = s.size(); if (c > b) r.push_back(std::atoi(s.substr(b, c - b).c_str())); b = c + 1; } return r; }();
    return ids;
}
bool BootLogShotWatch(const CEntity* e) {
    if (!e || !e->GetIsTypePed()) return false;
    if (e == s_sh157Target) return true;
    const int hd = Sh157Handle(e);
    for (const int x : Sh157Peds()) if (x == hd) return true;
    return false;
}
#ifdef _MSC_VER
__declspec(noinline)
#endif
void BootLogShotEnt(const char* tag, const CEntity* e) {
    if (!Sh157Win()) return;
    FILE* h = Sh157Head("ent"); std::fprintf(h, " tag=%s", tag);
    Sh157EntStr(h, "e", e);
    if (e) {
        std::fprintf(h, " ptr=%p", (const void*)e);
        Sh157V3(h, "pos", e->GetPosition()); Sh157F(h, "heading", e->GetHeading());
        if (e->m_matrix) Sh157Mat(h, "mat", const_cast<CEntity*>(e)->GetMatrix());
        if (e->GetIsTypePed()) {
            const auto* p = static_cast<const CPed*>(e);
            Sh157F(h, "curRot", p->m_fCurrentRotation); Sh157F(h, "aimRot", p->m_fAimingRotation);
            Sh157V3(h, "move", p->m_vecMoveSpeed);
            std::fprintf(h, " usesCol=%d alive=%d inVeh=%d testShotInVeh=%d attached=%d state=%d", (int)p->GetUsesCollision(), (int)p->IsAlive(), (int)p->bInVehicle, (int)p->bTestForShotInVehicle, (int)(p->m_pAttachedTo != nullptr), (int)p->m_nPedState);
        }
        Sh157F(h, "boundRadius", e->GetModelInfo() ? e->GetModelInfo()->GetColModel() ? e->GetModelInfo()->GetColModel()->GetBoundRadius() : -1.f : -1.f);
        if (const auto* mi = e->GetModelInfo(); mi && mi->GetColModel()) { // the static col model of the model info
            const auto* cm = mi->GetColModel();
            Sh157V3(h, "st.bs", cm->m_boundSphere.m_vecCenter); Sh157F(h, "st.bs.r", cm->m_boundSphere.m_fRadius); Sh157V3(h, "st.bmin", cm->m_boundBox.m_vecMin); Sh157V3(h, "st.bmax", cm->m_boundBox.m_vecMax);
        }
        if (e->GetIsTypePed()) if (auto* pmi = CModelInfo::GetModelInfo(e->m_nModelIndex)->AsPedModelInfoPtr(); pmi && pmi->m_pHitColModel) {
            const auto* cm = pmi->m_pHitColModel;
            std::fprintf(h, " hit.nsph=%d", cm->m_pColData ? (int)cm->m_pColData->m_nNumSpheres : -1);
            Sh157V3(h, "hit.bs", cm->m_boundSphere.m_vecCenter); Sh157F(h, "hit.bs.r", cm->m_boundSphere.m_fRadius); Sh157V3(h, "hit.bmin", cm->m_boundBox.m_vecMin); Sh157V3(h, "hit.bmax", cm->m_boundBox.m_vecMax);
        }
    }
    std::fprintf(h, "\n"); std::fflush(h);
}
void BootLogShotPedRef(const char* tag, int pedRef) {
    if (!Sh157Win()) return;
    BootLogShotEnt(tag, CPools::GetPed(pedRef));
}
#ifdef _MSC_VER
__declspec(noinline)
#endif
Shot157Scope::Shot157Scope(const CEntity* shooter, const CEntity* target, int weaponType) {
    if (!Sh157Win()) return;
    on = true; rc0 = (unsigned long long)RandCountNow(); s_sh157Active = true; s_sh157Shooter = shooter; s_sh157Target = target;
    FILE* h = Sh157Head("fih.scope.in"); Sh157EntStr(h, "shooter", shooter); Sh157EntStr(h, "target", target); std::fprintf(h, " weapon=%d callers=", weaponType); Sh157Callers(h); std::fprintf(h, "\n"); std::fflush(h);
}
#ifdef _MSC_VER
__declspec(noinline)
#endif
Shot157Scope::~Shot157Scope() {
    if (!on) return;
    const unsigned long long rc1 = (unsigned long long)RandCountNow();
    FILE* h = Sh157Head("fih.scope.out"); std::fprintf(h, " draws=%llu\n", rc1 - rc0); std::fflush(h);
    s_sh157Active = false; s_sh157Shooter = nullptr; s_sh157Target = nullptr; g_Shot157Ent = nullptr;
}
#ifdef _MSC_VER
__declspec(noinline)
#endif
void BootLogShotLosIn(const CEntity* ignoreEnt, const void* fromV, const void* toV, bool dead, bool bikers, bool tyres, float spreadRate) {
    if (!Sh157Win()) return;
    const auto& from = *static_cast<const CVector*>(fromV); const auto& to = *static_cast<const CVector*>(toV);
    FILE* h = Sh157Head("fih.los.in"); Sh157V3(h, "from", from); Sh157V3(h, "to", to); Sh157EntStr(h, "ignore", ignoreEnt);
    std::fprintf(h, " inclDead=%d inclBikers=%d inclTyres=%d", (int)dead, (int)bikers, (int)tyres); Sh157F(h, "spreadRate", spreadRate);
    std::fprintf(h, " callers="); Sh157Callers(h); std::fprintf(h, "\n"); std::fflush(h);
    for (const int x : Sh157Peds()) BootLogShotPedRef("los.in.watched", x);
    if (s_sh157Target && s_sh157Target->GetIsTypePed()) BootLogShotEnt("los.in.target", s_sh157Target);
}
void BootLogShotLosOut(bool ret, const CEntity* hit, const void* cpV) {
    if (!Sh157Win()) return;
    const auto& cp = *static_cast<const CColPoint*>(cpV);
    FILE* h = Sh157Head("fih.los.out"); std::fprintf(h, " ret=%d", (int)ret); Sh157EntStr(h, "hit", hit);
    Sh157V3(h, "cp.pos", cp.m_vecPoint); Sh157V3(h, "cp.nrm", cp.m_vecNormal);
    std::fprintf(h, " cp.pieceA=%d cp.pieceB=%d cp.surfA=%d cp.surfB=%d", (int)cp.m_nPieceTypeA, (int)cp.m_nPieceTypeB, (int)cp.m_nSurfaceTypeA, (int)cp.m_nSurfaceTypeB); Sh157F(h, "cp.depth", cp.m_fDepth);
    std::fprintf(h, "\n"); std::fflush(h);
}
void BootLogShotColModel(const CEntity* ped, const void* cmV) {
    if (!Sh157Win() || !BootLogShotWatch(ped) || !cmV) return;
    const auto* cm = static_cast<const CColModel*>(cmV);
    FILE* h = Sh157Head("col.model"); Sh157EntStr(h, "ped", ped); std::fprintf(h, " cm=%p nsph=%d", cmV, cm->m_pColData ? (int)cm->m_pColData->m_nNumSpheres : -1);
    Sh157V3(h, "bs", cm->m_boundSphere.m_vecCenter); Sh157F(h, "bs.r", cm->m_boundSphere.m_fRadius); Sh157V3(h, "bmin", cm->m_boundBox.m_vecMin); Sh157V3(h, "bmax", cm->m_boundBox.m_vecMax);
    std::fprintf(h, "\n"); std::fflush(h);
    if (cm->m_pColData)
        for (int i = 0; i < (int)cm->m_pColData->m_nNumSpheres; i++) {
            const auto& s = cm->m_pColData->m_pSpheres[i];
            FILE* g = Sh157Head("col.sphere"); std::fprintf(g, " i=%d", i); Sh157V3(g, "c", s.m_vecCenter); Sh157F(g, "r", s.m_fRadius);
            if (ped) { const auto& M = const_cast<CEntity*>(ped)->GetMatrix(); const CVector w{ s.m_vecCenter.x * M.GetRight().x + s.m_vecCenter.y * M.GetForward().x + s.m_vecCenter.z * M.GetUp().x + M.GetPosition().x, s.m_vecCenter.x * M.GetRight().y + s.m_vecCenter.y * M.GetForward().y + s.m_vecCenter.z * M.GetUp().y + M.GetPosition().y, s.m_vecCenter.x * M.GetRight().z + s.m_vecCenter.y * M.GetForward().z + s.m_vecCenter.z * M.GetUp().z + M.GetPosition().z }; Sh157V3(g, "world", w); }
            std::fprintf(g, " mat=%d piece=%d\n", (int)s.m_Surface.m_nMaterial, (int)s.m_Surface.m_nPiece); std::fflush(g);
        }
}
#ifdef _MSC_VER
__declspec(noinline)
#endif
void BootLogShotAnim(const char* tag, const void* clumpV, const void* cmV, const void* hierV, const void* wm1V) {
    if (!Sh157Win() || !clumpV) return;
    const CPed* ped = nullptr;
    if (auto* pool = GetPedPool()) for (int i = 0; i < (int)pool->GetSize(); i++) { const CPed* p = pool->GetAt(i); if (p && (const void*)p->GetRpClump() == clumpV) { ped = p; break; } }
    if (!ped || !BootLogShotWatch(ped)) return;
    auto* clump = static_cast<RpClump*>(const_cast<void*>(clumpV)); const auto* cm = static_cast<const CColModel*>(cmV); auto* hier = static_cast<RpHAnimHierarchy*>(const_cast<void*>(hierV));
    FILE* h = Sh157Head("anim.in"); std::fprintf(h, " tag=%s", tag); Sh157EntStr(h, "ped", ped); std::fprintf(h, " clump=%p hier=%p numNodes=%d", clumpV, hierV, hier ? (int)hier->numNodes : -1);
    Sh157RwMat(h, "clumpFrame", RpClumpGetFrame(clump) ? RwFrameGetMatrix(RpClumpGetFrame(clump)) : nullptr); Sh157RwMat(h, "workInv", static_cast<const RwMatrix*>(wm1V));
    std::fprintf(h, " callers="); Sh157Callers(h); std::fprintf(h, "\n"); std::fflush(h);
    if (!cm || !cm->m_pColData || !hier) return;
    const auto* ma = RpHAnimHierarchyGetMatrixArray(hier);
    for (int i = 0; i < (int)cm->m_pColData->m_nNumSpheres && i < CPedModelInfo::NUM_PED_COL_NODE_INFOS; i++) {
        const auto& ni = CPedModelInfo::m_pColNodeInfos[i]; const auto& s = cm->m_pColData->m_pSpheres[i];
        const int idx = RpHAnimIDGetIndex(hier, ni.m_nBoneID);
        FILE* g = Sh157Head("anim.sphere"); std::fprintf(g, " tag=%s i=%d bone=%d node=%d", tag, i, (int)ni.m_nBoneID, idx);
        Sh157V3(g, "local", ni.m_vecCenter); Sh157F(g, "nodeR", ni.m_fRadius);
        if (idx >= 0 && idx < (int)hier->numNodes) Sh157RwMat(g, "bone", &ma[idx]);
        Sh157V3(g, "result", s.m_vecCenter); Sh157F(g, "r", s.m_fRadius);
        if (ped->m_matrix) { const auto& M = const_cast<CPed*>(ped)->GetMatrix(); const CVector& c = s.m_vecCenter; Sh157V3(g, "world", CVector{ c.x * M.GetRight().x + c.y * M.GetForward().x + c.z * M.GetUp().x + M.GetPosition().x, c.x * M.GetRight().y + c.y * M.GetForward().y + c.z * M.GetUp().y + M.GetPosition().y, c.x * M.GetRight().z + c.y * M.GetForward().z + c.z * M.GetUp().z + M.GetPosition().z }); }
        std::fprintf(g, "\n"); std::fflush(g);
    }
    const int sidx = RpHAnimIDGetIndex(hier, (int)BONE_SPINE1);
    FILE* g = Sh157Head("anim.bound"); std::fprintf(g, " tag=%s spineNode=%d", tag, sidx); if (sidx >= 0 && sidx < (int)hier->numNodes) Sh157RwMat(g, "spine", &ma[sidx]);
    Sh157V3(g, "bs", cm->m_boundSphere.m_vecCenter); Sh157F(g, "bs.r", cm->m_boundSphere.m_fRadius); Sh157V3(g, "bmin", cm->m_boundBox.m_vecMin); Sh157V3(g, "bmax", cm->m_boundBox.m_vecMax); std::fprintf(g, "\n"); std::fflush(g);
}
void BootLogShotAssocList(const char* tag, const void* clumpV) { // every association of a watched ped (end of the anim update)
    if (!Sh157Win() || !clumpV) return;
    const CPed* ped = nullptr;
    if (auto* pool = GetPedPool()) for (int i = 0; i < (int)pool->GetSize(); i++) { const CPed* p = pool->GetAt(i); if (p && (const void*)p->GetRpClump() == clumpV) { ped = p; break; } }
    if (!ped || !BootLogShotWatch(ped)) return;
    auto* clump = static_cast<RpClump*>(const_cast<void*>(clumpV));
    if (!RpAnimBlendClumpIsInitialized(clump)) return;
    int n = 0;
    for (auto* a = RpAnimBlendClumpGetFirstAssociation(clump); a && n < 64; a = RpAnimBlendGetNextAssociation(a), n++) {
        FILE* h = Sh157Head("assoc.item"); std::fprintf(h, " tag=%s", tag); Sh157EntStr(h, "ped", ped); std::fprintf(h, " n=%d assoc=%p id=%d group=%d flags=%04x/%u", n, (const void*)a, (int)a->m_AnimId, (int)a->m_AnimGroupId, (unsigned)a->m_Flags, (unsigned)a->m_Flags);
        Sh157F(h, "time", a->m_CurrentTime); Sh157F(h, "blend", a->m_BlendAmount); Sh157F(h, "delta", a->m_BlendDelta); Sh157F(h, "speed", a->m_Speed); Sh157F(h, "timeStep", a->m_TimeStep);
        Sh157F(h, "total", a->m_BlendHier ? a->m_BlendHier->m_fTotalTime : -1.f); std::fprintf(h, "\n"); std::fflush(h);
    }
    FILE* h = Sh157Head("assoc.count"); std::fprintf(h, " tag=%s", tag); Sh157EntStr(h, "ped", ped); std::fprintf(h, " n=%d\n", n); std::fflush(h);
}
void BootLogShotLine(const void* wsV, const void* trV, const void* osV, int boxHit, int numSpheres, float maxTouch) {
    if (!Sh157Win() || !g_Shot157Ent) return;
    const auto& ws = *static_cast<const CColLine*>(wsV); const auto& os = *static_cast<const CColLine*>(osV); const auto& tr = *static_cast<const CMatrix*>(trV);
    FILE* h = Sh157Head("cl.line"); Sh157EntStr(h, "ped", g_Shot157Ent); Sh157V3(h, "ws.s", ws.m_vecStart); Sh157V3(h, "ws.e", ws.m_vecEnd); Sh157V3(h, "os.s", os.m_vecStart); Sh157V3(h, "os.e", os.m_vecEnd);
    Sh157Mat(h, "tr", tr); std::fprintf(h, " boxHit=%d nsph=%d", boxHit, numSpheres); Sh157F(h, "maxTouch", maxTouch); std::fprintf(h, "\n"); std::fflush(h);
}
void BootLogShotSphere(int i, const void* spV, float dBefore, float dAfter, bool ret, const void* osV, const void* cpV) {
    if (!Sh157Win() || !g_Shot157Ent) return;
    const auto& s = *static_cast<const CColSphere*>(spV); const auto& os = *static_cast<const CColLine*>(osV); const auto& cp = *static_cast<const CColPoint*>(cpV);
    // distance of the sphere centre from the ray (object space), double precision, read only
    const double sx = os.m_vecStart.x, sy = os.m_vecStart.y, sz = os.m_vecStart.z;
    const double dx = (double)os.m_vecEnd.x - sx, dy = (double)os.m_vecEnd.y - sy, dz = (double)os.m_vecEnd.z - sz;
    const double cx = (double)s.m_vecCenter.x - sx, cy = (double)s.m_vecCenter.y - sy, cz = (double)s.m_vecCenter.z - sz;
    const double len2 = dx * dx + dy * dy + dz * dz; double t = len2 > 0 ? (cx * dx + cy * dy + cz * dz) / len2 : 0.0;
    const double tc = t < 0 ? 0 : t > 1 ? 1 : t;
    const auto dist = [&](double tt) { const double ex = cx - tt * dx, ey = cy - tt * dy, ez = cz - tt * dz; return std::sqrt(ex * ex + ey * ey + ez * ez); };
    FILE* h = Sh157Head("cl.sphere"); Sh157EntStr(h, "ped", g_Shot157Ent); std::fprintf(h, " i=%d", i); Sh157V3(h, "c", s.m_vecCenter); Sh157F(h, "r", s.m_fRadius);
    std::fprintf(h, " lineDist=%.9g segDist=%.9g t=%.9g hitByDist=%d ret=%d hit=%d", dist(t), dist(tc), t, (int)(dist(t) <= (double)s.m_fRadius), (int)ret, (int)(dAfter < dBefore));
    Sh157F(h, "depthBefore", dBefore); Sh157F(h, "depthAfter", dAfter);
    if (dAfter < dBefore) { Sh157V3(h, "cp.os", cp.m_vecPoint); Sh157V3(h, "cp.nrm", cp.m_vecNormal); std::fprintf(h, " cp.pieceA=%d cp.pieceB=%d cp.surfA=%d cp.surfB=%d", (int)cp.m_nPieceTypeA, (int)cp.m_nPieceTypeB, (int)cp.m_nSurfaceTypeA, (int)cp.m_nSurfaceTypeB); Sh157F(h, "cp.depth", cp.m_fDepth); }
    std::fprintf(h, " mat=%d piece=%d\n", (int)s.m_Surface.m_nMaterial, (int)s.m_Surface.m_nPiece); std::fflush(h);
}
// BOOTLOG158 MOVLIST (log only, off by default, pure reads). NOTSA_BOOTLOG_MOVLIST=<file>, NOTSA_BOOTLOG_MOVLIST_REC=lo-hi[,..] (default 15655-15670), NOTSA_BOOTLOG_MOVLIST_VEH=<vehicle handle> (default 1030),
//   NOTSA_BOOTLOG_MOVLIST_HOT=lo-hi (default 15663-15664: partners / peds / explosions rows). See statehash.h.
static FILE* Mv158File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_MOVLIST", f, init); }
static bool Mv158Win() {
    static const bool any = std::getenv("NOTSA_BOOTLOG_MOVLIST") != nullptr;
    if (!any || !g_recording || !Mv158File()) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_MOVLIST_REC", "15655-15670");
    return Boot30In(ranges, LoadLogRecFrame());
}
bool BootLogMovHot() {
    if (!Mv158Win()) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_MOVLIST_HOT", "15662-15664");
    return Boot30In(ranges, LoadLogRecFrame());
}
static int Mv158Veh() { static const int v = [] { const char* e = std::getenv("NOTSA_BOOTLOG_MOVLIST_VEH"); return e && *e ? std::atoi(e) : 1030; }(); return v; }
static int Mv158Seq() { static int fr = -1; static int seq = 0; const int c = LoadLogRecFrame(); if (c != fr) { fr = c; seq = 0; } return seq++; }
static unsigned Mv158Bits(float v) { unsigned b; std::memcpy(&b, &v, 4); return b; }
static void Mv158F(FILE* h, const char* n, float v) { std::fprintf(h, " %s=%08x/%.9g", n, Mv158Bits(v), (double)v); }
static void Mv158V3(FILE* h, const char* n, const CVector& v) { char b[32]; std::snprintf(b, sizeof b, "%s.x", n); Mv158F(h, b, v.x); std::snprintf(b, sizeof b, "%s.y", n); Mv158F(h, b, v.y); std::snprintf(b, sizeof b, "%s.z", n); Mv158F(h, b, v.z); }
static void Mv158Callers(FILE* h, int skip = 2, int n = 5) {
#ifdef _WIN32
    static const uintptr_t modBase = (uintptr_t)GetModuleHandleW(nullptr);
    void* bt[8] = {}; const USHORT c = RtlCaptureStackBackTrace(skip, n, bt, nullptr);
    for (USHORT i = 0; i < c; i++) std::fprintf(h, "%s%llx", i ? "," : "", (unsigned long long)((uintptr_t)bt[i] - modBase));
#endif
}
static int Mv158Handle(const CEntity* e) {
    if (!e) return -1;
    if (e->GetIsTypePed()) return (int)CPools::GetPedRef(const_cast<CPed*>(static_cast<const CPed*>(e)));
    if (e->GetIsTypeVehicle()) return (int)CPools::GetVehicleRef(const_cast<CVehicle*>(static_cast<const CVehicle*>(e)));
    return -1;
}
static bool Mv158Is(const CEntity* e) { return e && e->GetIsTypeVehicle() && Mv158Handle(e) == Mv158Veh(); }
static void Mv158EntStr(FILE* h, const char* pre, const CEntity* e) {
    if (!e) { std::fprintf(h, " %s=null", pre); return; }
    std::fprintf(h, " %s=type%d:h%d:m%d", pre, (int)e->GetType(), Mv158Handle(e), (int)e->m_nModelIndex);
}
static FILE* Mv158Head(const char* tag) {
    FILE* h = Mv158File();
    std::fprintf(h, "mov.%s rec=%d fc=%u seq=%d rand=%llu", tag, LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), Mv158Seq(), (unsigned long long)RandCountNow());
    return h;
}
static void Mv158State(FILE* h, const CVehicle* v) {
    int idx = -1, n = 0;
    for (auto* e : CWorld::ms_listMovingEntityPtrs) { if (e == (const void*)v) idx = n; n++; }
    std::fprintf(h, " static=%d waitCol=%d stuck=%d status=%d inList=%d listIdx=%d listN=%d movLink=%p safe=%d postponed=%d removeFromWorld=%d usesCol=%d", (int)v->m_bIsStatic, (int)v->m_bIsStaticWaitingForCollision, (int)v->m_bIsStuck, (int)v->GetStatus(),
        (int)(idx >= 0), idx, n, (const void*)v->m_pMovingList, (int)v->m_bIsInSafePosition, (int)v->m_bWasPostponed, (int)v->m_bRemoveFromWorld, (int)v->GetUsesCollision());
    Mv158V3(h, "pos", v->GetPosition()); Mv158V3(h, "move", v->m_vecMoveSpeed); Mv158V3(h, "turn", v->m_vecTurnSpeed);
}
static CVehicle* Mv158Car() { return Mv158Win() ? CPools::GetVehicle(Mv158Veh()) : nullptr; }
//! state row of the watched car (null car when the handle is not in the pool)
#ifdef _MSC_VER
__declspec(noinline)
#endif
void BootLogMovSnap(const char* tag) {
    if (!Mv158Win()) return;
    const CVehicle* v = CPools::GetVehicle(Mv158Veh());
    FILE* h = Mv158Head("snap"); std::fprintf(h, " tag=%s", tag);
    if (!v) std::fprintf(h, " car=null\n"); else { Mv158EntStr(h, "car", v); Mv158State(h, v); std::fprintf(h, "\n"); }
    std::fflush(h);
}
#ifdef _MSC_VER
__declspec(noinline)
#endif
void BootLogMovRow(const char* tag, const CEntity* e, const char* names, std::initializer_list<Bl121V> v, bool callers) { // e = the subject (row only written when it is the watched car)
    if (!Mv158Win() || !Mv158Is(e)) return;
    FILE* h = Mv158Head(tag);
    std::string nm = names ? names : ""; size_t b = 0, k = 0;
    for (const auto& x : v) {
        size_t c = nm.find(',', b); if (c == std::string::npos) c = nm.size();
        const std::string one = b < nm.size() ? nm.substr(b, c - b) : std::string("v") + std::to_string(k);
        b = c + 1; k++;
        if (x.isF) std::fprintf(h, " %s=%08x/%.9g", one.c_str(), Mv158Bits(x.f), (double)x.f); else std::fprintf(h, " %s=%lld", one.c_str(), x.i);
    }
    Mv158State(h, static_cast<const CVehicle*>(e));
    if (callers) { std::fprintf(h, " callers="); Mv158Callers(h); }
    std::fprintf(h, "\n"); std::fflush(h);
}
#ifdef _MSC_VER
__declspec(noinline)
#endif
void BootLogMovStatic(const CEntity* e, bool oldV, bool newV) {
    if (!Mv158Win() || !Mv158Is(e)) return;
    FILE* h = Mv158Head("setstatic"); std::fprintf(h, " old=%d new=%d", (int)oldV, (int)newV);
    Mv158State(h, static_cast<const CVehicle*>(e)); std::fprintf(h, " callers="); Mv158Callers(h, 1, 5); std::fprintf(h, "\n"); std::fflush(h);
}
#ifdef _MSC_VER
__declspec(noinline)
#endif
void BootLogMovList(const char* tag, const CEntity* e, bool inBefore, bool inAfter) {
    if (!Mv158Win() || !Mv158Is(e)) return;
    FILE* h = Mv158Head(tag); std::fprintf(h, " inList(link)=%d->%d", (int)inBefore, (int)inAfter);
    Mv158State(h, static_cast<const CVehicle*>(e)); std::fprintf(h, " callers="); Mv158Callers(h, 1, 5); std::fprintf(h, "\n"); std::fflush(h);
}
//! partner entity (ApplyCollision / ProcessCollision ...) of the watched car, rows only on hot recs
#ifdef _MSC_VER
__declspec(noinline)
#endif
void BootLogMovPartner(const char* tag, const CEntity* self, const CEntity* other, const char* names, std::initializer_list<Bl121V> v) {
    if (!BootLogMovHot()) return;
    const bool sa = Mv158Is(self), sb = Mv158Is(other);
    if (!sa && !sb) return;
    FILE* h = Mv158Head(tag); Mv158EntStr(h, "self", self); Mv158EntStr(h, "other", other);
    std::string nm = names ? names : ""; size_t b = 0;
    for (const auto& x : v) {
        size_t c = nm.find(',', b); if (c == std::string::npos) c = nm.size();
        const std::string one = b < nm.size() ? nm.substr(b, c - b) : std::string("v");
        b = c + 1;
        if (x.isF) std::fprintf(h, " %s=%08x/%.9g", one.c_str(), Mv158Bits(x.f), (double)x.f); else std::fprintf(h, " %s=%lld", one.c_str(), x.i);
    }
    if (const CEntity* o = sa ? other : self; o && o->GetIsTypePed()) std::fprintf(h, " otherPedState=%d", (int)static_cast<const CPed*>(o)->m_nPedState);
    std::fprintf(h, " callers="); Mv158Callers(h); std::fprintf(h, "\n"); std::fflush(h);
}
//! peds within 10 m of the watched car, active explosions, on hot recs
#ifdef _MSC_VER
__declspec(noinline)
#endif
void BootLogMovNear(const char* tag) {
    if (!BootLogMovHot()) return;
    const CVehicle* v = CPools::GetVehicle(Mv158Veh());
    FILE* h = Mv158File();
    if (!v) { std::fprintf(h, "mov.near rec=%d tag=%s car=null\n", LoadLogRecFrame(), tag); return; }
    const CVector p = v->GetPosition();
    for (auto& ped : GetPedPool()->GetAllValid()) {
        const float d = (ped.GetPosition() - p).Magnitude();
        if (d > 10.f) continue;
        FILE* r = Mv158Head("near.ped"); std::fprintf(r, " tag=%s", tag); Mv158EntStr(r, "ped", &ped); Mv158F(r, "dist", d); Mv158V3(r, "pos", ped.GetPosition());
        std::fprintf(r, " pedState=%d inVeh=%d alive=%d", (int)ped.m_nPedState, (int)ped.bInVehicle, (int)ped.IsAlive());
        if (ped.GetIntelligence()) {
            if (const CTask* t = ped.GetTaskManager().GetActiveTask()) std::fprintf(r, " task=%d", (int)t->GetTaskType());
            if (const CTask* t = ped.GetTaskManager().GetSimplestActiveTask()) std::fprintf(r, " simple=%d", (int)t->GetTaskType());
        }
        std::fprintf(r, "\n");
    }
    for (size_t i = 0; i < CExplosion::aExplosions.size(); i++) {
        const auto& ex = CExplosion::aExplosions[i];
        if (!ex.m_nActiveCounter) continue;
        const float d = (ex.m_vecPosition - p).Magnitude();
        FILE* r = Mv158Head("near.explosion"); std::fprintf(r, " tag=%s idx=%d type=%d active=%d", tag, (int)i, (int)ex.m_nType, (int)ex.m_nActiveCounter); Mv158F(r, "dist", d); Mv158V3(r, "pos", ex.m_vecPosition); std::fprintf(r, "\n");
    }
    for (const CProjectile* pr : CProjectileInfo::ms_apProjectile) {
        if (!pr) continue;
        const float d = (pr->GetPosition() - p).Magnitude(); if (d > 15.f) continue;
        FILE* r = Mv158Head("near.projectile"); std::fprintf(r, " tag=%s", tag); Mv158EntStr(r, "proj", pr); Mv158F(r, "dist", d); Mv158V3(r, "pos", pr->GetPosition()); std::fprintf(r, "\n");
    }
    std::fflush(h);
}
//! every rand() draw of the window: position in the rec (isolated draws flagged, not counted), value, callers
void BootLogMovRand(unsigned long long idx, unsigned val, bool iso) {
    if (!Mv158Win()) return;
    static int fr = -1; static unsigned long long first = 0; static int isoN = 0;
    const int c = LoadLogRecFrame(); if (c != fr) { fr = c; first = idx; isoN = 0; }
    FILE* h = Mv158File();
    if (iso) { std::fprintf(h, "mov.rand rec=%d fc=%u iso=%d isoSeq=%d val=%u randCount=%llu callers=", c, (unsigned)CTimer::GetFrameCounter(), 1, isoN++, val, (unsigned long long)RandCountNow()); }
    else std::fprintf(h, "mov.rand rec=%d fc=%u iso=0 pos=%llu idx=%llu val=%u callers=", c, (unsigned)CTimer::GetFrameCounter(), idx - first, idx, val);
    Mv158Callers(h, 2, 6); std::fprintf(h, "\n"); std::fflush(h);
}
#ifdef _MSC_VER
__declspec(noinline)
#endif
Mov158Scope::Mov158Scope(const char* tag_, const CEntity* e) {
    if (!Mv158Win() || !Mv158Is(e)) return;
    on = true; tag = tag_; ent = e; rc0 = (unsigned long long)RandCountNow();
    FILE* h = Mv158Head("scope.in"); std::fprintf(h, " fn=%s", tag); Mv158State(h, static_cast<const CVehicle*>(e)); std::fprintf(h, " callers="); Mv158Callers(h); std::fprintf(h, "\n"); std::fflush(h);
}
#ifdef _MSC_VER
__declspec(noinline)
#endif
Mov158Scope::~Mov158Scope() {
    if (!on) return;
    FILE* h = Mv158Head("scope.out"); std::fprintf(h, " fn=%s randBefore=%llu randAfter=%llu draws=%llu", tag, rc0, (unsigned long long)RandCountNow(), (unsigned long long)RandCountNow() - rc0);
    Mv158State(h, static_cast<const CVehicle*>(ent)); std::fprintf(h, "\n"); std::fflush(h);
}
// BOOTLOG162 RNGROLE (log only, off by default, pure reads). NOTSA_BOOTLOG_RNGROLE=<file>, NOTSA_BOOTLOG_RNGROLE_REC=lo-hi[,..] (default 13536-13539). See statehash.h.
static FILE* Rr162File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_RNGROLE", f, init); }
bool BootLogRrWin() {
    static const bool any = std::getenv("NOTSA_BOOTLOG_RNGROLE") != nullptr;
    if (!any || !g_recording || !Rr162File()) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_RNGROLE_REC", "13536-13539");
    return Boot30In(ranges, LoadLogRecFrame());
}
static const CEntity* g_rr162Ent[16]; static int g_rr162Depth = 0; static const char* g_rr162Tag[16];
static int Rr162Seq() { static int fr = -1; static int seq = 0; const int c = LoadLogRecFrame(); if (c != fr) { fr = c; seq = 0; } return seq++; }
static void Rr162EntStr(FILE* h, const char* pre, const CEntity* e) {
    if (!e) { std::fprintf(h, " %s=none", pre); return; }
    std::fprintf(h, " %s=type%d:h%d:m%d", pre, (int)e->GetType(), Mv158Handle(e), (int)e->m_nModelIndex);
    if (e->GetIsTypePed()) std::fprintf(h, ":pedState%d", (int)static_cast<const CPed*>(e)->m_nPedState);
    if (e->GetIsTypeVehicle()) std::fprintf(h, ":status%d", (int)static_cast<const CVehicle*>(e)->GetStatus());
}
static FILE* Rr162Head(const char* tag) {
    FILE* h = Rr162File();
    std::fprintf(h, "rr.%s rec=%d fc=%u seq=%d rand=%llu", tag, LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), Rr162Seq(), (unsigned long long)RandCountNow());
    return h;
}
void BootLogRrRand(unsigned long long idx, unsigned val, bool iso) {
    if (!BootLogRrWin()) return;
    FILE* h = Rr162File();
    std::fprintf(h, "rr.rand rec=%d fc=%u iso=%d idx=%llu val=%u", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (int)iso, idx, val);
    const CEntity* e = g_rr162Depth > 0 ? g_rr162Ent[g_rr162Depth - 1] : nullptr;
    Rr162EntStr(h, "ent", e);
    if (g_rr162Depth > 0) std::fprintf(h, " scope=%s depth=%d", g_rr162Tag[g_rr162Depth - 1], g_rr162Depth);
    std::fprintf(h, " callers="); Mv158Callers(h, 2, 4); std::fprintf(h, "\n"); std::fflush(h);
}
#ifdef _MSC_VER
__declspec(noinline)
#endif
Rr162EntScope::Rr162EntScope(const char* tag, const CEntity* e) {
    if (!BootLogRrWin()) return;
    on = true; rc0 = (unsigned long long)RandCountNow();
    if (g_rr162Depth < 16) { g_rr162Ent[g_rr162Depth] = e; g_rr162Tag[g_rr162Depth] = tag; g_rr162Depth++; } else pushed = false;
    FILE* h = Rr162Head("ent.in"); std::fprintf(h, " scope=%s", tag); Rr162EntStr(h, "ent", e); std::fprintf(h, "\n"); std::fflush(h);
    ent = e; this->tag = tag;
}
#ifdef _MSC_VER
__declspec(noinline)
#endif
Rr162EntScope::~Rr162EntScope() {
    if (!on) return;
    if (pushed && g_rr162Depth > 0) g_rr162Depth--;
    FILE* h = Rr162Head("ent.out"); std::fprintf(h, " scope=%s draws=%llu", tag, (unsigned long long)RandCountNow() - rc0); Rr162EntStr(h, "ent", ent); std::fprintf(h, "\n"); std::fflush(h);
}
static void Rr162Timer(FILE* h, const char* n, const CTaskTimer& t) {
    std::fprintf(h, " %s.started=%d %s.stopped=%d %s.start=%u %s.interval=%d %s.now=%u", n, (int)t.m_bStarted, n, (int)t.m_bStopped, n, (unsigned)t.m_nStartTime, n, (int)t.m_nInterval, n, (unsigned)CTimer::GetTimeInMS());
}
void BootLogRrScan(const char* tag, const CPed* ped, const void* timerV, const CEntity* veh, const char* why, std::initializer_list<Bl121V> v) {
    if (!BootLogRrWin()) return;
    FILE* h = Rr162Head(tag); Rr162EntStr(h, "ped", ped); if (ped) Mv158V3(h, "pedPos", ped->GetPosition());
    if (timerV) Rr162Timer(h, "timer", *static_cast<const CTaskTimer*>(timerV));
    if (veh) { Rr162EntStr(h, "veh", veh); Mv158V3(h, "vehPos", veh->GetPosition()); }
    if (why) std::fprintf(h, " why=%s", why);
    static const char* const names[] = { "bClose", "sqMag", "dist", "los", "losDist", "hasJustLeftCar", "taskType", "closestNull" };
    size_t k = 0;
    for (const auto& x : v) { const char* n = k < 8 ? names[k] : "v"; k++; if (x.isF) std::fprintf(h, " %s=%08x/%.9g", n, Mv158Bits(x.f), (double)x.f); else std::fprintf(h, " %s=%lld", n, x.i); }
    std::fprintf(h, " callers="); Mv158Callers(h, 1, 4); std::fprintf(h, "\n"); std::fflush(h);
}
void BootLogRrSit(const char* tag, const CPed* ped, const void* taskV, const void* timerV, bool anim, int ret, unsigned long long draws) {
    if (!BootLogRrWin()) return;
    FILE* h = Rr162Head(tag); Rr162EntStr(h, "ped", ped);
    std::fprintf(h, " task=%p anim=%d", taskV, (int)anim);
    if (timerV) Rr162Timer(h, "sitTimer", *static_cast<const CTaskTimer*>(timerV));
    const CEntity* cur = g_rr162Depth > 0 ? g_rr162Ent[g_rr162Depth - 1] : nullptr; Rr162EntStr(h, "curEnt", cur);
    if (ret >= 0) std::fprintf(h, " ret=%d draws=%llu", ret, draws);
    std::fprintf(h, " callers="); Mv158Callers(h, 1, 4); std::fprintf(h, "\n"); std::fflush(h);
}
// BOOTLOG167 LOSGEOM (log only, off by default, pure reads). See statehash.h.
static FILE* Lg167File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_LOSGEOM", f, init); }
bool BootLog167On(const CPed* ped) {
    static const bool any = std::getenv("NOTSA_BOOTLOG_LOSGEOM") != nullptr;
    if (!any || !g_recording || !ped || !Lg167File()) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_LOSGEOM_REC", "13539-13539");
    if (!Boot30In(ranges, LoadLogRecFrame())) return false;
    static const int want = [] { const char* e = std::getenv("NOTSA_BOOTLOG_LOSGEOM_PED"); return e && *e ? std::atoi(e) : 7685; }();
    return Mv158Handle(ped) == want;
}
void BootLog167Row(const char* tag, const char* names, std::initializer_list<Bl121V> v) {
    static int fr = -1, seq = 0; const int r = LoadLogRecFrame(); if (r != fr) { fr = r; seq = 0; }
    FILE* h = Lg167File();
    std::fprintf(h, "lg.%s rec=%d fc=%u seq=%d rand=%llu", tag, r, (unsigned)CTimer::GetFrameCounter(), seq++, (unsigned long long)RandCountNow());
    std::string nm = names ? names : ""; size_t pos = 0, k = 0;
    for (const auto& x : v) {
        const size_t c = nm.find(',', pos); std::string one = nm.substr(pos, c == std::string::npos ? std::string::npos : c - pos); pos = c == std::string::npos ? nm.size() : c + 1;
        if (one.empty()) one = "v" + std::to_string(k); k++;
        if (x.isF) std::fprintf(h, " %s=%08x/%.9g", one.c_str(), Mv158Bits(x.f), (double)x.f); else std::fprintf(h, " %s=%lld", one.c_str(), x.i);
    }
    std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog167Ent(const CEntity& e) {
    FILE* h = Lg167File(); if (!h) return;
    BootLog167Row("ent", "handle,type,model,hasMatrix", { Mv158Handle(&e), (int)e.GetType(), (int)e.m_nModelIndex, (int)(e.m_matrix != nullptr) });
    auto* const cm = e.GetModelInfo()->GetColModel();
    BootLog167Row("bbox", "minx,miny,minz,maxx,maxy,maxz", { cm->m_boundBox.m_vecMin.x, cm->m_boundBox.m_vecMin.y, cm->m_boundBox.m_vecMin.z, cm->m_boundBox.m_vecMax.x, cm->m_boundBox.m_vecMax.y, cm->m_boundBox.m_vecMax.z });
    if (e.m_matrix) {
        const CMatrix& m = *e.m_matrix;
        BootLog167Row("mat", "rx,ry,rz,fx,fy,fz,ux,uy,uz,px,py,pz", { m.GetRight().x, m.GetRight().y, m.GetRight().z, m.GetForward().x, m.GetForward().y, m.GetForward().z, m.GetUp().x, m.GetUp().y, m.GetUp().z, m.GetPosition().x, m.GetPosition().y, m.GetPosition().z });
    }
}
// BOOTLOG168 VEHSTATE (log only, off by default, pure reads). See statehash.h.
static FILE* Vs168File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_VEHSTATE", f, init); }
static int Vs168Slot() { static const int s = [] { const char* e = std::getenv("NOTSA_BOOTLOG_VEHSTATE_SLOT"); return e && *e ? std::atoi(e) : 11; }(); return s; }
static bool Vs168Win() {
    static const bool any = std::getenv("NOTSA_BOOTLOG_VEHSTATE") != nullptr;
    if (!any || !g_recording || !Vs168File()) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_VEHSTATE_REC", "8100-8277");
    return Boot30In(ranges, LoadLogRecFrame());
}
static bool Vs168Is(const CEntity* e) { return e && e->GetIsTypeVehicle() && (int)GetVehiclePool()->GetIndex(static_cast<CVehicle*>(const_cast<CEntity*>(e))) == Vs168Slot(); }
static int s_vs168Calls = 0, s_vs168Skips = 0, s_vs168Seq = 0, s_vs168SeqFr = -1;
static void Vs168Head(FILE* h, const char* tag) {
    const int r = LoadLogRecFrame(); if (r != s_vs168SeqFr) { s_vs168SeqFr = r; s_vs168Seq = 0; }
    std::fprintf(h, "vs.%s rec=%d fc=%u seq=%d rand=%llu", tag, r, (unsigned)CTimer::GetFrameCounter(), s_vs168Seq++, (unsigned long long)RandCountNow());
}
static void Vs168State(FILE* h, const CVehicle* v) {
    const auto* p = static_cast<const CPhysical*>(v);
    std::fprintf(h, " model=%d status=%d static=%d waitCol=%d safe=%d stuck=%d postponed=%d fake=%d colProcessed=%d usesCol=%d", (int)v->m_nModelIndex, (int)v->GetStatus(), (int)v->m_bIsStatic, (int)v->m_bIsStaticWaitingForCollision,
        (int)v->m_bIsInSafePosition, (int)v->m_bIsStuck, (int)v->m_bWasPostponed, (int)p->m_nFakePhysics, (int)v->vehicleFlags.bVehicleColProcessed, (int)v->GetUsesCollision());
    Boot30V(h, "ms", p->m_vecMoveSpeed); Boot30V(h, "ts", p->m_vecTurnSpeed);
    if (v->m_matrix) { Boot30V(h, "right", v->GetRight()); Boot30V(h, "fwd", v->GetForward()); Boot30V(h, "up", v->GetUp()); }
    else std::fprintf(h, " matrix=null");
    Boot30V(h, "pos", v->GetPosition());
    Boot30V(h, "force", p->m_vecForce); Boot30V(h, "torque", p->m_vecTorque);
    Boot30V(h, "fms", p->m_vecFrictionMoveSpeed); Boot30V(h, "fts", p->m_vecFrictionTurnSpeed);
    if (v->IsAutomobile()) {
        const auto* a = static_cast<const CAutomobile*>(v);
        for (int i = 0; i < 4; i++) { char n[16]; std::snprintf(n, sizeof n, "susp%d", i); Boot30F(h, n, a->m_fWheelsSuspensionCompression[i]); }
        for (int i = 0; i < 4; i++) { char n[16]; std::snprintf(n, sizeof n, "suspPrev%d", i); Boot30F(h, n, a->m_fWheelsSuspensionCompressionPrev[i]); }
        std::fprintf(h, " wheelState=%d,%d,%d,%d contactWheels=%d driveOnGround=%d driveOnGroundLast=%d wheelColEnt=%d%d%d%d", (int)a->m_WheelStates[0], (int)a->m_WheelStates[1], (int)a->m_WheelStates[2], (int)a->m_WheelStates[3],
            (int)a->m_nNumContactWheels, (int)a->m_NumDriveWheelsOnGround, (int)a->m_NumDriveWheelsOnGroundLastFrame,
            a->m_apWheelCollisionEntity[0] ? 1 : 0, a->m_apWheelCollisionEntity[1] ? 1 : 0, a->m_apWheelCollisionEntity[2] ? 1 : 0, a->m_apWheelCollisionEntity[3] ? 1 : 0);
    }
}
Vs168Scope::Vs168Scope(const CEntity* e) : e(e) {
    if (!Vs168Win() || !Vs168Is(e)) return;
    on = true; s_vs168Calls++;
    FILE* h = Vs168File(); Vs168Head(h, "ctl.in"); Vs168State(h, static_cast<const CVehicle*>(e)); std::fprintf(h, "\n"); std::fflush(h);
}
Vs168Scope::~Vs168Scope() {
    if (!on) return;
    FILE* h = Vs168File(); Vs168Head(h, "ctl.out"); Vs168State(h, static_cast<const CVehicle*>(e)); std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog168Skip(const CEntity* e, const char* why) {
    if (!Vs168Win() || !Vs168Is(e)) return;
    s_vs168Skips++;
    FILE* h = Vs168File(); Vs168Head(h, "ctl.skip"); std::fprintf(h, " why=%s", why); Vs168State(h, static_cast<const CVehicle*>(e)); std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog168Frame() {
    static const bool any = std::getenv("NOTSA_BOOTLOG_VEHSTATE") != nullptr;
    if (!any || !g_recording || !Vs168File()) return;
    static const CVehicle* prev = nullptr; static int prevModel = -1;
    auto* pool = GetVehiclePool(); const CVehicle* v = pool ? pool->GetAt(Vs168Slot()) : nullptr;
    FILE* h = Vs168File();
    if (v && (v != prev || (int)v->m_nModelIndex != prevModel)) { // creation (outside the window too: one row)
        Vs168Head(h, "create"); Vs168State(h, v); std::fprintf(h, "\n"); std::fflush(h);
    }
    prev = v; prevModel = v ? (int)v->m_nModelIndex : -1;
    if (Vs168Win()) {
        Vs168Head(h, "frame");
        if (!v) std::fprintf(h, " car=null");
        else {
            std::fprintf(h, " ctlCalls=%d skipRows=%d", s_vs168Calls, s_vs168Skips);
            if (!s_vs168Calls) {
                int idx = -1, n = 0; for (auto* e : CWorld::ms_listMovingEntityPtrs) { if (e == (const void*)v) idx = n; n++; }
                std::fprintf(h, " notProcessed=%s inMovingList=%d", v->m_bIsStatic ? "static" : v->m_bIsStaticWaitingForCollision ? "waitCol" : idx < 0 ? "notInMovingList" : "other", (int)(idx >= 0));
            }
            Vs168State(h, v);
        }
        std::fprintf(h, "\n"); std::fflush(h);
    }
    s_vs168Calls = 0; s_vs168Skips = 0;
}
// BOOTLOG169 WANDERNODE (log only, off by default, pure reads). See statehash.h.
static FILE* Wn169File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_WANDERNODE", f, init); }
static const CPed* s_wn169Ped = nullptr;
static bool Wn169Win() {
    static const bool any = std::getenv("NOTSA_BOOTLOG_WANDERNODE") != nullptr;
    if (!any || !g_recording || !Wn169File()) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_WANDERNODE_REC", "13538-13539");
    return Boot30In(ranges, LoadLogRecFrame());
}
static bool Wn169Want(const CPed* p) { static const int want = [] { const char* e = std::getenv("NOTSA_BOOTLOG_WANDERNODE_PED"); return e && *e ? std::atoi(e) : 7685; }(); return p && Mv158Handle(p) == want; }
bool Wn169On() { return s_wn169Ped && Wn169Win(); }
static int s_wn169Seq = 0, s_wn169SeqFr = -1;
static FILE* Wn169Head(const char* tag) {
    FILE* h = Wn169File(); const int r = LoadLogRecFrame(); if (r != s_wn169SeqFr) { s_wn169SeqFr = r; s_wn169Seq = 0; }
    std::fprintf(h, "wn.%s rec=%d fc=%u seq=%d rand=%llu ped=h%d", tag, r, (unsigned)CTimer::GetFrameCounter(), s_wn169Seq++, (unsigned long long)RandCountNow(), s_wn169Ped ? Mv158Handle(s_wn169Ped) : -1);
    return h;
}
void BootLog169(const char* tag, const char* names, std::initializer_list<Bl121V> v) {
    if (!Wn169On()) return;
    FILE* h = Wn169Head(tag);
    std::string nm = names ? names : ""; size_t pos = 0, k = 0;
    for (const auto& x : v) {
        const size_t c = nm.find(',', pos); std::string one = nm.substr(pos, c == std::string::npos ? std::string::npos : c - pos); pos = c == std::string::npos ? nm.size() : c + 1;
        if (one.empty()) one = "v" + std::to_string(k); k++;
        if (x.isF) std::fprintf(h, " %s=%08x/%.9g", one.c_str(), Mv158Bits(x.f), (double)x.f); else std::fprintf(h, " %s=%lld", one.c_str(), x.i);
    }
    std::fprintf(h, "\n"); std::fflush(h);
}
static void Wn169Task(FILE* h, const void* task) {
    const auto* w = static_cast<const CTaskComplexWander*>(task);
    std::fprintf(h, " task=%p taskType=%d dir=%d last=%d:%d next=%d:%d newDir=%d newNodes=%d sensibly=%d allBlocked=%d moveState=%d lastUpdDirFrame=%u", task, (int)w->GetTaskType(), (int)w->m_nDir,
        (int)w->m_LastNode.m_wAreaId, (int)w->m_LastNode.m_wNodeId, (int)w->m_NextNode.m_wAreaId, (int)w->m_NextNode.m_wNodeId, (int)w->m_bNewDir, (int)w->m_bNewNodes, (int)w->m_bWanderSensibly, (int)w->m_bAllNodesBlocked, (int)w->m_nMoveState, (unsigned)w->m_nLastUpdateDirFrameCount);
    if (const auto* sub = w->GetSubTask()) std::fprintf(h, " sub=%p subType=%d", (const void*)sub, (int)sub->GetTaskType()); else std::fprintf(h, " sub=null");
}
Wn169Scope::Wn169Scope(const CPed* p, const char* t, const void* tk) : ped(p), tag(t), task(tk) {
    if (!Wn169Win() || !Wn169Want(p)) return;
    on = true; prev = s_wn169Ped; s_wn169Ped = p;
    char b[48]; std::snprintf(b, sizeof b, "%s.in", t); FILE* h = Wn169Head(b);
    Wn169Task(h, tk); Mv158V3(h, "pos", p->GetPosition()); std::fprintf(h, " seed=%d inVeh=%d pedState=%d callers=", (int)p->m_nRandomSeed, (int)p->bInVehicle, (int)p->m_nPedState); Mv158Callers(h, 1, 5); std::fprintf(h, "\n"); std::fflush(h);
}
Wn169Scope::~Wn169Scope() {
    if (!on) return;
    char b[48]; std::snprintf(b, sizeof b, "%s.out", tag); FILE* h = Wn169Head(b);
    Wn169Task(h, task); std::fprintf(h, "\n"); std::fflush(h);
    s_wn169Ped = prev;
}
CTask* Wn169Scope::Ret(CTask* t) {
    if (!on) return t;
    char b[48]; std::snprintf(b, sizeof b, "%s.ret", tag); FILE* h = Wn169Head(b);
    if (!t) std::fprintf(h, " ret=null"); else {
        std::fprintf(h, " ret=%p retType=%d", (void*)t, (int)t->GetTaskType());
        if (t->GetTaskType() == TASK_SIMPLE_GO_TO_POINT) {
            const auto* g = static_cast<const CTaskSimpleGoToPoint*>(t);
            const CVector pp = ped->GetPosition();
            Mv158V3(h, "target", g->m_vecTargetPoint); Mv158F(h, "radius", g->m_fRadius); Mv158V3(h, "pedPos", pp);
            const CVector d = g->m_vecTargetPoint - pp; Mv158F(h, "dist2D", std::sqrt(d.x * d.x + d.y * d.y)); Mv158F(h, "dist3D", d.Magnitude()); std::fprintf(h, " moveState=%d", (int)g->m_moveState);
        }
    }
    std::fprintf(h, "\n"); std::fflush(h);
    return t;
}
Wn169Fin::Wn169Fin(bool on, CNodeAddress* tgt, uint8* outDir, CNodeAddress* orig) : on(on), tgt(tgt), outDir(outDir), orig(orig), rand0(RandCountNow()) {}
Wn169Fin::~Wn169Fin() {
    if (!on) return;
    FILE* h = Wn169Head("fnw.out");
    std::fprintf(h, " target=%d:%d outDir=%d", (int)tgt->m_wAreaId, (int)tgt->m_wNodeId, outDir ? (int)*outDir : -1);
    if (orig) std::fprintf(h, " origin=%d:%d", (int)orig->m_wAreaId, (int)orig->m_wNodeId); else std::fprintf(h, " origin=null");
    std::fprintf(h, " rand0=%llu rand1=%llu draws=%llu seed=%d\n", rand0, (unsigned long long)RandCountNow(), (unsigned long long)RandCountNow() - rand0, s_wn169Ped ? (int)s_wn169Ped->m_nRandomSeed : 0); std::fflush(h);
}
// BOOTLOG170 PSCAN (log only, off by default, pure reads). See statehash.h.
static FILE* Ps170File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_PSCAN", f, init); }
static bool Ps170Any() { static const bool any = std::getenv("NOTSA_BOOTLOG_PSCAN") != nullptr; return any && g_recording && Ps170File(); }
static bool Ps170Win() {
    if (!Ps170Any()) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_PSCAN_REC", "0-3600");
    return Boot30In(ranges, LoadLogRecFrame());
}
static bool Ps170Player(const CPed* p) { return p && p == FindPlayerPed(-1); }
static int s_ps170Proc = 0, s_ps170Pc = 0, s_ps170Scan = 0, s_ps170Tick = 0, s_ps170Fire = 0, s_ps170Exp = -1, s_ps170LastFire = -1, s_ps170SeqFr = -1, s_ps170Seq = 0;
static const void* s_ps170Timer = nullptr; static bool s_ps170First = true;
static FILE* Ps170Head(const char* tag) {
    FILE* h = Ps170File(); const int r = LoadLogRecFrame(); if (r != s_ps170SeqFr) { s_ps170SeqFr = r; s_ps170Seq = 0; }
    std::fprintf(h, "ps.%s rec=%d fc=%u seq=%d rand=%llu", tag, r, (unsigned)CTimer::GetFrameCounter(), s_ps170Seq++, (unsigned long long)RandCountNow());
    return h;
}
static int Ps170Count(const void* t) { return ((const int32_t*)t)[0]; }
static int Ps170Period(const void* t) { return ((const int32_t*)t)[1]; }
Ps170Proc::Ps170Proc(const CPed* ped) { if (Ps170Any() && Ps170Player(ped)) { on = true; s_ps170Proc++; } }
Ps170Proc::~Ps170Proc() {}
void BootLog170Pc(const CPed* ped) { if (Ps170Any() && Ps170Player(ped)) s_ps170Pc++; }
Ps170Scan::Ps170Scan(const CPed* p, const void* t) : ped(p), timer(t) {
    if (!Ps170Any() || !Ps170Player(p)) return;
    on = true; s_ps170Scan++; c0 = Ps170Count(t);
    if (s_ps170First) {
        s_ps170First = false; FILE* h = Ps170Head("first"); std::fprintf(h, " scanner=%p countBefore=%d period=%d alive=%d callers=", t, c0, Ps170Period(t), (int)p->IsAlive()); Mv158Callers(h, 1, 5); std::fprintf(h, "\n"); std::fflush(h);
    }
    if (s_ps170Timer != t) {
        if (s_ps170Timer) { FILE* h = Ps170Head("new"); std::fprintf(h, " scannerOld=%p scannerNew=%p countBefore=%d\n", s_ps170Timer, t, c0); std::fflush(h); }
        s_ps170Timer = t; s_ps170Exp = -1;
    } else if (s_ps170Exp >= 0 && c0 != s_ps170Exp) {
        FILE* h = Ps170Head("reset"); std::fprintf(h, " where=atCall expected=%d got=%d (no code path sets Count: CTickCounter::SetCount has no callers; ctor zero-inits) callers=", s_ps170Exp, c0); Mv158Callers(h, 1, 6); std::fprintf(h, "\n"); std::fflush(h);
    }
}
Ps170Scan::~Ps170Scan() {
    if (!on) return;
    const int c1 = Ps170Count(timer); s_ps170Exp = c1;
    if (c1 == c0) return; // Tick() not reached (ped dead): Count unchanged
    s_ps170Tick++;
    if (c0 == 0) {
        s_ps170Fire++;
        if (Ps170Win()) {
            const int r = LoadLogRecFrame();
            FILE* h = Ps170Head("tick"); std::fprintf(h, " countAfter=%d period=%d dRec=%d rmod17=%d", c1, Ps170Period(timer), s_ps170LastFire < 0 ? -1 : r - s_ps170LastFire, r % 17); Mv158V3(h, "pos", ped->GetPosition()); std::fprintf(h, " inVeh=%d\n", (int)ped->bInVehicle); std::fflush(h);
        }
        s_ps170LastFire = LoadLogRecFrame();
    }
}
void BootLog170Frame() {
    if (!Ps170Any()) return;
    static CVector prevPos; static bool havePrev = false;
    const CPed* p = FindPlayerPed(-1);
    if (Ps170Win()) {
        const int proc = s_ps170Proc;
        const bool alive = p && p->IsAlive();
        const char* why = nullptr;
        if (!p) why = "noPlayer";
        else if (proc >= 2) why = "calledMoreThanOnce";
        else if (proc == 0) {
            int idx = -1, n = 0; for (auto* e : CWorld::ms_listMovingEntityPtrs) { if (e == (const void*)p) idx = n; n++; }
            if (s_ps170Pc == 0) why = idx < 0 ? "pcNotCalled:notInMovingList" : p->m_bIsStatic ? "pcNotCalled:static" : p->m_bIsStaticWaitingForCollision ? "pcNotCalled:waitCol" : CTimer::GetIsPaused() ? "pcNotCalled:paused" : CWorld::bProcessCutsceneOnly ? "pcNotCalled:cutsceneOnly" : "pcNotCalled:other";
            else why = p->bInVehicle ? "pcEarlyReturn:inVehicle" : p->m_bWasPostponed ? "pcEarlyReturn:postponed" : "pcEarlyReturn:other";
        } else if (s_ps170Tick == 0 && !alive) why = "processRanScannerSkipped:dead";
        if (why) {
            FILE* h = Ps170Head(proc >= 2 ? "double" : "miss");
            std::fprintf(h, " why=%s procCalls=%d pcCalls=%d scanCalls=%d tickCalls=%d fires=%d", why, proc, s_ps170Pc, s_ps170Scan, s_ps170Tick, s_ps170Fire);
            if (p) {
                std::fprintf(h, " inVeh=%d pedState=%d alive=%d hp=%g static=%d waitCol=%d postponed=%d usesCol=%d standing=%d cutsceneRun=%d cutsceneProc=%d cutsceneOnly=%d paused=%d skipProc=%d", (int)p->bInVehicle, (int)p->m_nPedState, (int)alive, (double)p->m_fHealth,
                    (int)p->m_bIsStatic, (int)p->m_bIsStaticWaitingForCollision, (int)p->m_bWasPostponed, (int)p->GetUsesCollision(), (int)p->bIsStanding, (int)CCutsceneMgr::IsRunning(), (int)CCutsceneMgr::IsCutsceneProcessing(), (int)CWorld::bProcessCutsceneOnly,
                    (int)CTimer::GetIsPaused(), (int)CTimer::bSkipProcessThisFrame);
                Mv158V3(h, "pos", p->GetPosition()); Mv158F(h, "timeStep", CTimer::GetTimeStep());
                if (p->bInVehicle && p->m_pVehicle) std::fprintf(h, " veh=h%d model=%d", Mv158Handle(p->m_pVehicle), (int)p->m_pVehicle->m_nModelIndex);
            }
            std::fprintf(h, "\n"); std::fflush(h);
        }
        if (p && havePrev) {
            const CVector d = p->GetPosition() - prevPos;
            if (d.Magnitude() > 20.f) { FILE* h = Ps170Head("tele"); Mv158V3(h, "from", prevPos); Mv158V3(h, "to", p->GetPosition()); std::fprintf(h, " procCalls=%d\n", proc); std::fflush(h); }
        }
    }
    if (p) { prevPos = p->GetPosition(); havePrev = true;
        if (const auto* tm = const_cast<CPed*>(p)->GetIntelligence()->GetPedScanner().GetTimer(); tm && s_ps170Timer == (const void*)tm && s_ps170Exp >= 0 && Ps170Count(tm) != s_ps170Exp && Ps170Win()) {
            FILE* h = Ps170Head("reset"); std::fprintf(h, " where=frameEnd expected=%d got=%d\n", s_ps170Exp, Ps170Count(tm)); std::fflush(h); s_ps170Exp = Ps170Count(tm);
        }
    }
    s_ps170Proc = 0; s_ps170Pc = 0; s_ps170Scan = 0; s_ps170Tick = 0;
}
// BOOTLOG155 CJVEL (log only, off by default, pure reads). NOTSA_BOOTLOG_CJVEL=<file>, NOTSA_BOOTLOG_CJVEL_REC=lo-hi[,..] (default 4216-4220). Player ped only (FindPlayerPed()). See statehash.h.
static FILE* Cj155File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_CJVEL", f, init); }
static bool Cj155Win() {
    static const bool any = std::getenv("NOTSA_BOOTLOG_CJVEL") != nullptr;
    if (!any || !g_recording || !Cj155File()) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_CJVEL_REC", "4216-4220");
    return Boot30In(ranges, LoadLogRecFrame());
}
static bool Cj155Is(const CEntity* e) { const CPlayerPed* p = FindPlayerPed(); return e && p && e == static_cast<const CEntity*>(p); }
static int Cj155Seq() { static int rec = -1, seq = 0; const int r = LoadLogRecFrame(); if (r != rec) { rec = r; seq = 0; } return seq++; }
static unsigned Cj155Bits(float v) { unsigned b; std::memcpy(&b, &v, 4); return b; }
static void Cj155F(FILE* h, const char* n, float v) { std::fprintf(h, " %s=%08x/%.9g", n, Cj155Bits(v), (double)v); }
static void Cj155V2(FILE* h, const char* n, float x, float y) { std::fprintf(h, " %s=%08x,%08x/%.9g,%.9g", n, Cj155Bits(x), Cj155Bits(y), (double)x, (double)y); }
static void Cj155V3(FILE* h, const char* n, float x, float y, float z) { std::fprintf(h, " %s=%08x,%08x,%08x/%.9g,%.9g,%.9g", n, Cj155Bits(x), Cj155Bits(y), Cj155Bits(z), (double)x, (double)y, (double)z); }
static FILE* Cj155Head(const char* kind, const char* tag) {
    FILE* h = Cj155File();
    std::fprintf(h, "cj.%s rec=%d seq=%d fc=%u tag=%s", kind, LoadLogRecFrame(), Cj155Seq(), (unsigned)CTimer::GetFrameCounter(), tag);
    return h;
}
static void Cj155Dots(const CPed* p, float& fwdDot, float& rightDot) {
    auto& m = const_cast<CPed*>(p)->GetMatrix();
    fwdDot   = p->field_578.z * m.GetForward().z + p->field_578.y * m.GetForward().y + p->field_578.x * m.GetForward().x;
    rightDot = p->field_578.z * m.GetRight().z   + p->field_578.y * m.GetRight().y   + p->field_578.x * m.GetRight().x;
}
static void Cj155Snap(FILE* h, const CPed* p) {
    auto* mp = const_cast<CPed*>(p);
    Cj155V3(h, "pos", p->GetPosition().x, p->GetPosition().y, p->GetPosition().z);
    Cj155V3(h, "ms", p->m_vecMoveSpeed.x, p->m_vecMoveSpeed.y, p->m_vecMoveSpeed.z);
    Cj155V3(h, "ts3", p->m_vecTurnSpeed.x, p->m_vecTurnSpeed.y, p->m_vecTurnSpeed.z);
    Cj155V2(h, "shiftLocal", p->m_vecAnimMovingShiftLocal.x, p->m_vecAnimMovingShiftLocal.y);
    Cj155V2(h, "shift", p->m_vecAnimMovingShift.x, p->m_vecAnimMovingShift.y);
    Cj155F(h, "curRot", p->m_fCurrentRotation); Cj155F(h, "aimRot", p->m_fAimingRotation); Cj155F(h, "moveAnim", p->m_fMoveAnim);
    Cj155F(h, "heading", mp->GetHeading());
    Cj155F(h, "timeStep", CTimer::GetTimeStep());
    if (p->m_matrix) {
        auto& m = mp->GetMatrix();
        Cj155V3(h, "right", m.GetRight().x, m.GetRight().y, m.GetRight().z);
        Cj155V3(h, "fwd", m.GetForward().x, m.GetForward().y, m.GetForward().z);
        Cj155V3(h, "up", m.GetUp().x, m.GetUp().y, m.GetUp().z);
        float fd, rd; Cj155Dots(p, fd, rd);
        Cj155V3(h, "n578", p->field_578.x, p->field_578.y, p->field_578.z);
        Cj155F(h, "fwdDot", fd); Cj155F(h, "rightDot", rd);
    } else std::fprintf(h, " nomatrix");
    std::fprintf(h, " standing=%d inAir=%d contactSurf=%d standingOn=%p", (int)p->bIsStanding, (int)p->bIsInTheAir, (int)p->m_nContactSurface, (const void*)p->m_standingOnEntity);
}
#ifdef _MSC_VER
__declspec(noinline)
#endif
Cjvel155Scope::Cjvel155Scope(const char* t, const CEntity* ent) {
    e = ent;
    if (Cj155Is(ent)) BootLogFallChk(t); // BOOTLOG156 checkpoint
    if (BootLogFallPedIs(ent)) { const auto* pp = static_cast<const CPed*>(ent); ms0[0] = pp->m_vecMoveSpeed.x; ms0[1] = pp->m_vecMoveSpeed.y; ms0[2] = pp->m_vecMoveSpeed.z; fa161 = true; fa161tag = t; BootLogFallMs(t, ent, ms0, false); } // BOOTLOG161 (log only)
    if (!Cj155Win() || !Cj155Is(ent)) return;
    tag = t;
    FILE* h = Cj155Head("in", t);
    Cj155Snap(h, static_cast<const CPed*>(ent));
    std::fprintf(h, " callers="); Dm153Callers(h); std::fprintf(h, "\n"); std::fflush(h);
}
#ifdef _MSC_VER
__declspec(noinline)
#endif
Cjvel155Scope::~Cjvel155Scope() {
    if (fa161) BootLogFallMs(fa161tag, e, ms0, true); // BOOTLOG161 (log only)
    if (Cj155Is(e)) BootLogFallChk("out"); // BOOTLOG156 checkpoint (e is only set when CJVEL is on; see Mark for the rest)
    if (!tag) return;
    const CPed* p = static_cast<const CPed*>(e);
    FILE* h = Cj155Head("out", tag);
    Cj155Snap(h, p);
    std::fprintf(h, "\n");
    if (std::strcmp(tag, "CPed::CalculateNewVelocity") == 0 && p->m_matrix) { // the TS trace tr133.txt layout (hex only)
        float fd, rd; Cj155Dots(p, fd, rd);
        auto& m = const_cast<CPed*>(p)->GetMatrix();
        std::fprintf(h, "%d CNV fwdDot %08x rightDot %08x local %08x,%08x ts %08x shift %08x,%08x fwd %08x,%08x right %08x,%08x cur %08x\n", LoadLogRecFrame(), Cj155Bits(fd), Cj155Bits(rd), Cj155Bits(p->m_vecAnimMovingShiftLocal.x), Cj155Bits(p->m_vecAnimMovingShiftLocal.y), Cj155Bits(CTimer::GetTimeStep()), Cj155Bits(p->m_vecAnimMovingShift.x), Cj155Bits(p->m_vecAnimMovingShift.y), Cj155Bits(m.GetForward().x), Cj155Bits(m.GetForward().y), Cj155Bits(m.GetRight().x), Cj155Bits(m.GetRight().y), Cj155Bits(p->m_fCurrentRotation));
    }
    std::fflush(h);
}
void BootLogCjvelUpd(const CPed* p, float dx0, float dy0, float dx, float dy, const char* branch) { // CPed::UpdatePosition, right before `m_vecMoveSpeed += d` (the exe row `UPD msBefore .. d .. shift ..`)
    BootLogFallUpd(p, dx0, dy0, dx, dy, branch); // BOOTLOG161 (log only)
    if (!Cj155Win() || !Cj155Is(p)) return;
    FILE* h = Cj155Head("upd", branch);
    Cj155V2(h, "d0", dx0, dy0); Cj155V2(h, "d", dx, dy); Cj155V2(h, "msBefore", p->m_vecMoveSpeed.x, p->m_vecMoveSpeed.y); Cj155V2(h, "shift", p->m_vecAnimMovingShift.x, p->m_vecAnimMovingShift.y);
    Cj155V2(h, "msAfter(pred)", p->m_vecMoveSpeed.x + dx, p->m_vecMoveSpeed.y + dy);
    std::fprintf(h, " standingOn=%p\n", (const void*)p->m_standingOnEntity);
    std::fprintf(h, "%d UPD msBefore %08x,%08x d %08x,%08x shift %08x,%08x\n", LoadLogRecFrame(), Cj155Bits(p->m_vecMoveSpeed.x), Cj155Bits(p->m_vecMoveSpeed.y), Cj155Bits(dx), Cj155Bits(dy), Cj155Bits(p->m_vecAnimMovingShift.x), Cj155Bits(p->m_vecAnimMovingShift.y));
    std::fflush(h);
}
bool BootLogCjvelAnimOn(const void* pedPosition) {
    if (!pedPosition || !Cj155Win()) return false;
    const CPlayerPed* p = FindPlayerPed();
    return p && pedPosition == (const void*)&p->m_vecAnimMovingShiftLocal;
}
void BootLogCjvelNamed(const char* tag, int a, std::initializer_list<std::pair<const char*, float>> fl) { // caller checked BootLogCjvelAnimOn
    if (!Cj155Win()) return;
    FILE* h = Cj155Head("anim", tag);
    std::fprintf(h, " i=%d", a);
    for (const auto& f : fl) Cj155F(h, f.first, f.second);
    std::fprintf(h, "\n"); std::fflush(h);
}
void BootLogCjvelMark(const char* tag, const CEntity* ent) { // a plain snapshot row
    if (Cj155Is(ent)) BootLogFallChk(tag); // BOOTLOG156 checkpoint
    BootLogFallMs(tag, ent, nullptr, false); // BOOTLOG161 (log only)
    if (!Cj155Win() || !Cj155Is(ent)) return;
    FILE* h = Cj155Head("mark", tag);
    Cj155Snap(h, static_cast<const CPed*>(ent));
    std::fprintf(h, "\n"); std::fflush(h);
}
static void BootLog154Frame() {
    BootLogCjvelMark("frame.OnFrame", FindPlayerPed());
    if (!Igeq154Win()) return;
    FILE* h = Igeq154File();
    struct Q { const void* ped; const void* ev; int time; };
    static Q prevQ[8]; static bool qInit = false;
    for (int i = 0; i < 8; i++) {
        const auto& e = CInformGroupEventQueue::ms_informGroupEvents[i];
        const Q q{ e.m_Ped, e.m_Event, (int)e.m_Time };
        if (!qInit || q.ped != prevQ[i].ped || q.ev != prevQ[i].ev || q.time != prevQ[i].time) {
            std::fprintf(h, "igeq.q rec=%d fc=%u now=%u qslot=%d time=%d evType=%d", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned)CTimer::GetTimeInMS(), i, q.time, e.m_Event ? (int)e.m_Event->GetEventType() : -1);
            Igeq154Ped(h, "m_Ped", e.m_Ped, &e.m_Ped);
            std::fprintf(h, "\n");
        }
        prevQ[i] = q;
    }
    qInit = true;
    auto* pool = GetPedPool(); const int s = Igeq154Slot();
    static unsigned prevFlag = 0xffff; static const void* prevAddr = nullptr; static int prevModel = -2;
    const unsigned flag = pool->DbgSlotByte((size_t)s); const bool free = pool->IsFreeSlotAtIndex((size_t)s);
    const CPed* live = free ? nullptr : pool->GetAt((size_t)s);
    const int model = live ? (int)live->m_nModelIndex : -1;
    const int rec = LoadLogRecFrame();
    if (flag != prevFlag || prevModel != model || (const void*)live != prevAddr || (rec >= 11200 && rec <= 11201)) {
        std::fprintf(h, "igeq.slot rec=%d fc=%u slot=%d addr=%p free=%d flag=0x%02x refIfLive=%d model=%d", rec, (unsigned)CTimer::GetFrameCounter(), s, (const void*)pool->DbgRawAt((size_t)s), (int)free, flag, (s << 8) | (int)(flag & 0x7f), model);
        if (live) std::fprintf(h, " g0member=%d", CPedGroups::ms_groups[0].GetMembership().GetMemberId(const_cast<CPed*>(live)));
        std::fprintf(h, "\n");
    }
    prevFlag = flag; prevModel = model; prevAddr = (const void*)live;
    std::fflush(h);
}
static void BootLog152Frame() {
    BootLog154Frame();
    BootLog153Load();
    if (!Grp152Win()) return;
    FILE* h = Grp152File();
    struct S { bool valid = false; int act = 0, mis = 0, dmt = 0, mem = 0, leader = 0, lmodel = 0; };
    static S prev[8];
    for (int g = 0; g < 8; g++) {
        auto& grp = CPedGroups::ms_groups[g];
        S s; s.valid = true;
        s.act = (int)CPedGroups::ms_activeGroups[g];
        s.mis = (int)grp.m_bIsMissionGroup;
        s.dmt = (int)grp.GetIntelligence().GetGroupDecisionMakerType();
        s.mem = 0; for (int i = 0; i < 8; i++) if (grp.GetMembership().GetMember(i)) s.mem++;
        CPed* const ld = grp.GetMembership().GetLeader();
        s.leader = ld ? (int)CPools::GetPedRef(ld) : -1;
        s.lmodel = ld ? (int)ld->m_nModelIndex : -1;
        const S& o = prev[g];
        if (!o.valid || o.act != s.act || o.mis != s.mis || o.dmt != s.dmt || o.mem != s.mem || o.leader != s.leader || o.lmodel != s.lmodel) {
            std::fprintf(h, "grp rec=%d fc=%u g=%d act=%d mission=%d dmt=%d members=%d(incl.leader) leader=%d lmodel=%d\n", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), g, s.act, s.mis, s.dmt, s.mem, s.leader, s.lmodel);
        }
        prev[g] = s;
    }
    std::fflush(h);
}
static void BootLogRefSites2Frame() {
    FILE* h = RefSites2File(); if (!h || !g_recording) return;
    static std::vector<std::pair<int, int>> ranges; static bool rinit = false;
    if (!rinit) { rinit = true; const char* p = std::getenv("NOTSA_BOOTLOG_REFSITES2_REC"); std::string s = (p && p[0]) ? p : "500,3000,12000,35000"; size_t i = 0; while (i < s.size()) { size_t j = s.find(',', i); if (j == std::string::npos) j = s.size(); if (j > i) { const std::string tok = s.substr(i, j - i); const size_t d = tok.find('-'); const int lo = std::atoi(tok.c_str()); const int hi = d == std::string::npos ? lo : std::atoi(tok.c_str() + d + 1); ranges.emplace_back(lo, hi); } i = j + 1; } }
    const int fr = LoadLogRecFrame(); bool want = false; for (auto& [lo, hi] : ranges) if (fr >= lo && fr <= hi) want = true;
    if (!want) return;
    static const uintptr_t modBase = (uintptr_t)GetModuleHandleW(nullptr);
    std::set<const CReference*> freeSet; { int n = 0; for (auto* r = CReferences::pEmptyList; r && n <= MAX_NUM_REFERENCES; r = r->m_pNext, n++) freeSet.insert(r); }
    int total = 0; for (int i = 0; i < MAX_NUM_REFERENCES; i++) if (!freeSet.count(&CReferences::aRefs[i])) total++;
    std::map<std::string, int> l1, l2; std::map<std::string, int> perType; int walked = 0, nosite = 0;
    const auto walk = [&](auto* pool, const char* type) {
        if (!pool) return;
        for (int s = 0; s < (int)pool->GetSize(); s++) {
            auto* e = pool->GetAt(s); if (!e) continue;
            int guard = 0;
            for (const CReference* r = e->m_pReferences; r && guard++ <= MAX_NUM_REFERENCES; r = r->m_pNext) {
                const ptrdiff_t idx = r - &CReferences::aRefs[0];
                if (idx < 0 || idx >= MAX_NUM_REFERENCES || freeSet.count(r)) continue;
                walked++; perType[type]++;
                char k1[96], k2[128];
                if (g_rs2[idx].set) {
                    std::snprintf(k1, sizeof k1, "%s ra=%x", type, (unsigned)g_rs2[idx].ra[0]);
                    std::snprintf(k2, sizeof k2, "%s ra=%x,%x", type, (unsigned)g_rs2[idx].ra[0], (unsigned)g_rs2[idx].ra[1]);
                } else { nosite++; std::snprintf(k1, sizeof k1, "%s ra=none", type); std::snprintf(k2, sizeof k2, "%s ra=none", type); }
                l1[k1]++; l2[k2]++;
            }
        }
    };
    walk(GetPedPool(), "ped"); walk(GetVehiclePool(), "veh"); walk(GetObjectPool(), "obj"); walk(GetDummyPool(), "dummy"); walk(GetBuildingPool(), "bldg");
    std::fprintf(h, "# rec=%d total_live=%d walked=%d nosite=%d unattributed=%d anchor_rva=%llx", fr, total, walked, nosite, total - walked, (unsigned long long)((uintptr_t)&BootLogRefSites2Frame - modBase));
    for (auto& [t, n] : perType) std::fprintf(h, " %s=%d", t.c_str(), n);
    std::fputc('\n', h);
    const auto dump = [&](const char* tag, std::map<std::string, int>& m) {
        std::vector<std::pair<std::string, int>> v(m.begin(), m.end());
        std::stable_sort(v.begin(), v.end(), [](auto& x, auto& y) { return x.second > y.second; });
        for (auto& [k, n] : v) std::fprintf(h, "%s %s: %d\n", tag, k.c_str(), n);
    };
    dump("L1", l1); dump("L2", l2);
    std::fflush(h);
}
// REFSITES (log only): NOTSA_BOOTLOG_REFSITES=<file> (+ NOTSA_BOOTLOG_REFSITES_REC="500,3000,12000,35000"): at the end of those recorded frames walk every LIVE CReferences node (not on the free list); owner = the pool (ped/veh/obj/dummy/bldg) slot containing the node's m_ppEntity field address (+offset, "(free)" if the slot is empty), else "other" (raw address); referenced type = pool classification of *m_ppEntity ("null" if null). Pure reads.
static FILE* RefSitesFile() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_REFSITES", f, init); }
static void BootLogRefSitesFrame() {
    FILE* h = RefSitesFile(); if (!h || !g_recording) return;
    static std::set<int> recs; static bool rinit = false;
    if (!rinit) { rinit = true; const char* p = std::getenv("NOTSA_BOOTLOG_REFSITES_REC"); std::string s = (p && p[0]) ? p : "500,3000,12000,35000"; size_t i = 0; while (i < s.size()) { size_t j = s.find(',', i); if (j == std::string::npos) j = s.size(); if (j > i) recs.insert(std::atoi(s.substr(i, j - i).c_str())); i = j + 1; } }
    const int fr = LoadLogRecFrame(); if (!recs.count(fr)) return;
    std::set<const CReference*> freeSet; { int n = 0; for (auto* r = CReferences::pEmptyList; r && n <= MAX_NUM_REFERENCES; r = r->m_pNext, n++) freeSet.insert(r); }
    struct Cls { const char* type = "other"; int slot = -1; uintptr_t off = 0; bool live = false; bool inPool = false; };
    const auto classify = [](uintptr_t a) {
        Cls c;
        const auto tryPool = [&](auto* pool, const char* name) {
            if (c.inPool || !pool) return;
            using T = std::remove_pointer_t<decltype(pool->GetAt(0))>;
            if (!pool->IsPtrFromPool((const T*)a)) return;
            const uintptr_t sz = pool->GetObjectSize();
            const int slot = (int)pool->GetIndex((const T*)a);
            uintptr_t base = 0;
            for (int j = 0; j < (int)pool->GetSize(); j++) if (auto* o = pool->GetAt(j)) { base = (uintptr_t)o - (uintptr_t)j * sz; break; }
            c.inPool = true; c.type = name; c.slot = slot; c.off = base ? a - (base + (uintptr_t)slot * sz) : 0;
            if (pool->GetAt(slot)) c.live = true;
        };
        tryPool(GetPedPool(), "ped"); tryPool(GetVehiclePool(), "veh"); tryPool(GetObjectPool(), "obj"); tryPool(GetDummyPool(), "dummy"); tryPool(GetBuildingPool(), "bldg");
        return c;
    };
    std::map<std::string, int> agg; std::map<uintptr_t, int> others; int total = 0;
    for (int i = 0; i < MAX_NUM_REFERENCES; i++) {
        const CReference* r = &CReferences::aRefs[i];
        if (freeSet.count(r)) continue;
        total++;
        const uintptr_t a = (uintptr_t)r->m_ppEntity;
        const Cls o = classify(a);
        const char* rt = "null";
        if (a) { const uintptr_t tgt = (uintptr_t)*r->m_ppEntity; if (tgt) { const Cls t = classify(tgt); rt = t.inPool ? (t.live ? t.type : "stale") : "nonpool"; } }
        char key[128];
        if (o.inPool) std::snprintf(key, sizeof key, "%s%s %x -> %s", o.type, o.live ? "" : "(free)", (unsigned)o.off, rt);
        else { std::snprintf(key, sizeof key, "other - -> %s", rt); others[a]++; }
        agg[key]++;
    }
    std::vector<std::pair<std::string, int>> v(agg.begin(), agg.end());
    std::stable_sort(v.begin(), v.end(), [](auto& x, auto& y) { return x.second > y.second; });
    std::fprintf(h, "# rec=%d total_live=%d anchor_fn=%p\n", fr, total, (const void*)&BootLogRefSitesFrame);
    for (auto& [k, n] : v) std::fprintf(h, "%s: %d\n", k.c_str(), n);
    std::map<uintptr_t, int> grp; for (auto& [a, n] : others) grp[a >> 8] += n;
    std::vector<std::pair<uintptr_t, int>> g(grp.begin(), grp.end());
    std::stable_sort(g.begin(), g.end(), [](auto& x, auto& y) { return x.second > y.second; });
    std::fprintf(h, "# other addresses grouped by 256B range (first 30 of %d):\n", (int)g.size());
    for (int i = 0; i < (int)g.size() && i < 30; i++) {
        std::fprintf(h, "other %p..+0xff n=%d:", (void*)(g[i].first << 8), g[i].second);
        int k = 0; for (auto& [a, n] : others) if ((a >> 8) == g[i].first && k++ < 6) std::fprintf(h, " %p", (void*)a);
        std::fputc('\n', h);
    }
    std::fflush(h);
}void BootLogRefsFail(const CEntity* e) {
    static bool done = false; FILE* h = RefsFile(); if (!h || done) return; done = true;
    std::fprintf(h, "# firstfail rec=%d fc=%u type=%d model=%d\n", g_recording ? LoadLogRecFrame() : -1, (unsigned)CTimer::GetFrameCounter(), e ? (int)e->GetType() : -1, e ? (int)e->m_nModelIndex : -1); std::fflush(h);
}void OnFrame() {
    BootLogRefsFrame(); // REFS
    BootLogRefSitesFrame(); // REFSITES
    BootLogRefSites2Frame(); // REFSITES2 (BOOTLOG148)
    BootLog150Frame(); // BOOTLOG150
    BootLog152Frame(); // BOOTLOG152
    BootLog168Frame(); // BOOTLOG168 (before the hash)
    BootLog170Frame(); // BOOTLOG170 (before the hash)
    BootLog114Frame(); // BOOTLOG114
    BootLog99Ld("H"); // BOOTLOG99: the frame hash is taken here
    BootLog93Frame(); // BOOTLOG93
    BootLog97Frame(); // BOOTLOG97
    BootLog71Frame(); // BOOTLOG71 T rows
    BootLog79Frame(); // BOOTLOG79 MS row
    BootLogRow('F'); // SH5 NOTSA_SH_BOOTLOG
    BootLogFrame(); // BOOTLOG camera row of the boot frames
    BootLogCam2(); // BOOTLOG2
    BootLogModFrame(); // BOOTLOG4
    BootLogSmokeFrame(); // BOOTLOG7
    BootLog8Frame(); // BOOTLOG8
    BootLog9Frame(); // BOOTLOG9
    BootLog11Frame("frame_end"); // BOOTLOG11
    BootLog44Frame(); // BOOTLOG44
    BootLog45Row("E"); // BOOTLOG45
    BootLog46Frame(); // BOOTLOG46
    BootLog47Arm(); // BOOTLOG47
    BootLog49Frame(); // BOOTLOG49
    BootLog50Arm(); // BOOTLOG50
    BootLog52Frame(); // BOOTLOG52
    BootLog61Frame(); // BOOTLOG61
    BootLog53Frame(); // BOOTLOG53
    BootLog16Snap("frame_end"); // BOOTLOG16
    BootLog13PickFrame(); // BOOTLOG13
    BootLog19Frame(); // BOOTLOG19
    BootLog144Frame(); // BOOTLOG144
    g_idleFrames++;
    static const uint32_t s_LogFrames = [] { const char* e = std::getenv("NOTSA_RR_LOG_FRAMES"); return e ? (uint32_t)std::strtoul(e, nullptr, 0) : 0u; }();
    if (g_idleFrames <= s_LogFrames) { // bisecting a pre-record divergence: one line per frame with the cheap global state words (compare two runs with diff)
        NOTSA_LOG_INFO("rrf {} gf={} tms={} rng={:08x} peds={} vehs={} objs={} stmem={} streq={}", g_idleFrames, CTimer::GetFrameCounter(), CTimer::GetTimeInMS(), RngState(),
            GetPedPool() ? GetPedPool()->GetNoOfUsedSpaces() : 0, GetVehiclePool() ? GetVehiclePool()->GetNoOfUsedSpaces() : 0, GetObjectPool() ? GetObjectPool()->GetNoOfUsedSpaces() : 0, CStreaming::ms_memoryUsedBytes, CStreaming::ms_numModelsRequested);
    }
    if (g_idleFrames <= s_LogFrames && std::getenv("NOTSA_RR_LOG_ENTS")) { // per-entity positions (bit patterns) in the same bisecting log
        std::string l = "rrfe " + std::to_string(g_idleFrames);
        char b[96];
        if (auto* vp = GetVehiclePool()) { for (size_t i = 0; i < (size_t)vp->GetSize(); i++) { if (auto* v = vp->GetAt(i)) { std::snprintf(b, sizeof b, " v%zu:%u,%08x,%08x,%08x,mv%08x,%08x,%08x,tv%08x,%08x,%08x,f%08x,%08x", i, (unsigned)v->m_nModelIndex, std::bit_cast<uint32_t>(v->GetPosition().x), std::bit_cast<uint32_t>(v->GetPosition().y), std::bit_cast<uint32_t>(v->GetPosition().z),
        std::bit_cast<uint32_t>(v->m_vecMoveSpeed.x), std::bit_cast<uint32_t>(v->m_vecMoveSpeed.y), std::bit_cast<uint32_t>(v->m_vecMoveSpeed.z), std::bit_cast<uint32_t>(v->m_vecTurnSpeed.x), std::bit_cast<uint32_t>(v->m_vecTurnSpeed.y), std::bit_cast<uint32_t>(v->m_vecTurnSpeed.z),
        std::bit_cast<uint32_t>(v->m_vecFrictionMoveSpeed.x), std::bit_cast<uint32_t>(v->m_vecFrictionMoveSpeed.y)); l += b; } } }
        if (auto* pp = GetPedPool()) { for (size_t i = 0; i < (size_t)pp->GetSize(); i++) { if (auto* v = pp->GetAt(i)) { std::snprintf(b, sizeof b, " p%zu:%u,%08x,%08x,%08x", i, (unsigned)v->m_nModelIndex, std::bit_cast<uint32_t>(v->GetPosition().x), std::bit_cast<uint32_t>(v->GetPosition().y), std::bit_cast<uint32_t>(v->GetPosition().z)); l += b; } } }
        NOTSA_LOG_INFO("{}", l);
    }
    if (const char* dv = std::getenv("NOTSA_RR_DUMP_VEH"); dv && g_idleFrames == (uint32_t)std::strtoul(dv, nullptr, 0)) { // raw bytes of every vehicle at that Idle frame (find uninitialised / racy members by diffing two runs)
        if (auto* vp = GetVehiclePool()) {
            for (size_t i = 0; i < (size_t)vp->GetSize(); i++) {
                if (auto* v = vp->GetAt(i)) {
                    const std::string path = std::string(std::getenv("NOTSA_RR_DUMP_DIR") ? std::getenv("NOTSA_RR_DUMP_DIR") : ".") + "/veh" + std::to_string(i) + "_m" + std::to_string(v->m_nModelIndex) + ".bin";
                    if (FILE* f = std::fopen(path.c_str(), "wb")) { std::fwrite(v, 1, v->IsBike() ? sizeof(CBike) : sizeof(CAutomobile), f); std::fclose(f); }
                }
            }
        }
    }
#if defined(NOTSA_PORTABLE) && !defined(_WIN32)
    if (Active() && (g_idleFrames == 100 || g_idleFrames == 200)) { // which threads exist (any thread that touches game state is a suspect for a nondeterminism)
        thread_act_array_t th; mach_msg_type_number_t n = 0;
        if (task_threads(mach_task_self(), &th, &n) == KERN_SUCCESS) {
            std::string l = "rr: threads=" + std::to_string(n) + " cpu%:";
            for (mach_msg_type_number_t i = 0; i < n; i++) { thread_basic_info_data_t bi; mach_msg_type_number_t c = THREAD_BASIC_INFO_COUNT; if (thread_info(th[i], THREAD_BASIC_INFO, (thread_info_t)&bi, &c) == KERN_SUCCESS) { l += " " + std::to_string(bi.cpu_usage / 10) + (bi.run_state == TH_STATE_RUNNING ? "r" : "s"); } }
            NOTSA_LOG_INFO("{}", l);
        }
    }
#endif
    if (Active() && g_idleFrames % 250 == 0) { NOTSA_LOG_INFO("rr: idle frame {} (virtual {} ms, game frame {}, recording {})", g_idleFrames, VirtualMs(), CTimer::GetFrameCounter(), g_recording); }
    if (g_recording && g_f) { // NOTSA_RR_LOG_PLAYER=A-B (recorded frames): the player's anim-driven movement state + every animation association, bit patterns (diff the Win32 and the native log)
        static const std::pair<uint32_t, uint32_t> pr = [] { unsigned a = 1, b = 0; if (const char* e = std::getenv("NOTSA_RR_LOG_PLAYER")) { std::sscanf(e, "%u-%u", &a, &b); if (!b) b = a; } else { a = 1; b = 0; } return std::pair<uint32_t, uint32_t>{ a, b }; }();
        if (g_frame >= pr.first && g_frame <= pr.second) {
            if (auto* pl = FindPlayerPed()) {
                auto B = [](float f) { return std::bit_cast<uint32_t>(f); };
                std::string l = std::format("rrpl {} shl={:08x},{:08x} sh={:08x},{:08x} mv={:08x},{:08x},{:08x} rot={:08x}", g_frame, B(pl->m_vecAnimMovingShiftLocal.x), B(pl->m_vecAnimMovingShiftLocal.y), B(pl->m_vecAnimMovingShift.x), B(pl->m_vecAnimMovingShift.y),
                    B(pl->m_vecMoveSpeed.x), B(pl->m_vecMoveSpeed.y), B(pl->m_vecMoveSpeed.z), B(pl->m_fCurrentRotation));
                if (pl->GetRpClump()) {
                    for (auto* a = RpAnimBlendClumpGetFirstAssociation(pl->GetRpClump()); a; a = RpAnimBlendGetNextAssociation(a)) {
                        l += std::format(" [id{} t={:08x} bl={:08x} bd={:08x} sp={:08x} ts={:08x} fl={:x}]", (int)a->m_AnimId, B(a->m_CurrentTime), B(a->m_BlendAmount), B(a->m_BlendDelta), B(a->m_Speed), B(a->m_TimeStep), (unsigned)a->m_Flags);
                    }
                }
                NOTSA_LOG_INFO("{}", l);
            }
        }
    }
    if (!g_recording || !g_f) return;
    Record();
    notsa::parity::OnFrameEnd(g_frame);
    g_frame++;
    if (Cfg().maxFrames && g_frame >= Cfg().maxFrames) {
        NOTSA_LOG_INFO("rr: {} frames recorded, stopping", g_frame);
        CloseTrace();
        if (Cfg().exitAtMax) { RsGlobal.quit = true; }
    }
}

bool Cmd(const char* name, const std::string& args) {
    if (!std::strcmp(name, "rr_start")) {
        StartRecording(args.empty() ? Cfg().seed : (uint32_t)std::strtoul(args.c_str(), nullptr, 0));
        return true;
    }
    if (!std::strcmp(name, "rr_stop")) {
        NOTSA_LOG_INFO("rr_stop: {} frames", g_frame);
        CloseTrace();
        return true;
    }
    if (!std::strcmp(name, "rr_offsets")) { // layout of the fields a raw byte diff of two runs points at
        NOTSA_LOG_INFO("rr_offsets: moveSpeed={:#x} turnSpeed={:#x} frictionMove={:#x} frictionTurn={:#x} force={:#x} torque={:#x} mass={:#x} damageIntensity={:#x} collidedCnt={:#x} CBike={:#x}",
            offsetof(CPhysical, m_vecMoveSpeed), offsetof(CPhysical, m_vecTurnSpeed), offsetof(CPhysical, m_vecFrictionMoveSpeed), offsetof(CPhysical, m_vecFrictionTurnSpeed), offsetof(CPhysical, m_vecForce), offsetof(CPhysical, m_vecTorque),
            offsetof(CPhysical, m_fMass), offsetof(CPhysical, m_fDamageIntensity), offsetof(CPhysical, m_nNumEntitiesCollided), sizeof(CBike));
        return true;
    }
    if (!std::strcmp(name, "rr_stat")) {
        NOTSA_LOG_INFO("rr_stat {}: idle={} vms={} gf={} tms={} rng={:08x} peds={} vehs={} objs={} bld={} stmem={}", args, g_idleFrames, VirtualMs(), CTimer::GetFrameCounter(), CTimer::GetTimeInMS(), RngState(),
            GetPedPool() ? GetPedPool()->GetNoOfUsedSpaces() : 0, GetVehiclePool() ? GetVehiclePool()->GetNoOfUsedSpaces() : 0, GetObjectPool() ? GetObjectPool()->GetNoOfUsedSpaces() : 0, GetBuildingPool() ? GetBuildingPool()->GetNoOfUsedSpaces() : 0, CStreaming::ms_memoryUsedBytes);
        return true;
    }
    return false;
}
// BOOTLOG99 (log only, off by default). See statehash.h.
static FILE* Ld99File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_LD99", f, init); }
static bool Ld99On() {
    static std::vector<std::pair<int, int>> ranges; static bool init = false;
    return g_recording && Ld99File() && Boot34In("NOTSA_BOOTLOG_LD99_REC", "0-0", ranges, init);
}
void BootLog99Ld(const char* tag) {
    if (!Ld99On()) return;
    FILE* f = Ld99File();
    std::fprintf(f, "S rec=%d fc=%u rc=%llu %s stmem=%u streq=%d", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount(), tag, (unsigned)CStreaming::ms_memoryUsedBytes,
        (int)CStreaming::ms_numModelsRequested);
    char st[200]; Sh12Stack(st, sizeof st, 2); std::fprintf(f, " callers=%s\n", st); std::fflush(f);
}
Ld99Scope::Ld99Scope(const char* fn) : m_fn(fn), m_on(Ld99On()) {
    if (!m_on) return;
    char tag[64]; std::snprintf(tag, sizeof tag, "%s.in", fn); BootLog99Ld(tag);
}
void BootLog99Pop(const char* tag, const void* entity) {
    static FILE* f = nullptr; static bool init = false; static std::vector<std::pair<int, int>> ranges; static bool rinit = false;
    if (!entity || !Boot8File("NOTSA_BOOTLOG_POP99", f, init) || !g_recording || !Boot34In("NOTSA_BOOTLOG_POP99_REC", "0-0", ranges, rinit)) return;
    const bool del = !std::strcmp(tag, "delete");
    const auto* e = static_cast<const CEntity*>(entity);
    if (!del && !e->GetIsTypePed()) return;
    const auto* p = static_cast<const CPed*>(entity);
    const CVector pos = e->GetPosition(); // non-virtual reads only: the delete row sees a destroyed object
    std::fprintf(f, "P rec=%d fc=%u rc=%llu %s slot=%d model=%d pos=%.3f,%.3f,%.3f pedType=%d createdBy=%d civ=%u gang=%u total=%u mission=%u pass=%u pedUsed=%d", LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(),
        (unsigned long long)RandCount(), tag, (int)GetPedPool()->GetIndex(const_cast<CPed*>(p)), (int)e->m_nModelIndex, pos.x, pos.y, pos.z, (int)p->m_nPedType, (int)p->GetCreatedBy(),
        (unsigned)CPopulation::ms_nTotalCivPeds, (unsigned)CPopulation::ms_nTotalGangPeds, (unsigned)CPopulation::ms_nTotalPeds, (unsigned)CPopulation::ms_nTotalMissionPeds, (unsigned)CPopulation::ms_nTotalCarPassengerPeds,
        (int)GetPedPool()->GetNoOfUsedSpaces());
    char st[200]; Sh12Stack(st, sizeof st, 1); std::fprintf(f, " callers=%s\n", st); std::fflush(f);
}
Ld99Scope::~Ld99Scope() {
    if (!m_on) return;
    char tag[64]; std::snprintf(tag, sizeof tag, "%s.out", m_fn); BootLog99Ld(tag);
}

// BOOTLOG146 (log only, off by default, pure reads). See statehash.h.
static FILE* Arc146File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_ARC146", f, init); }
static bool Arc146Win() {
    static const bool any = std::getenv("NOTSA_BOOTLOG_ARC146") != nullptr;
    if (!any || !Arc146File() || !g_recording) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_ARC146_REC", "11798-11802");
    return Boot30In(ranges, LoadLogRecFrame());
}
static bool Arc146Model(int m) {
    static std::vector<int> ids;
    static bool init = false;
    if (!init) {
        init = true; const char* e = std::getenv("NOTSA_BOOTLOG_ARC146_MODEL"); if (!e || !*e) e = "692";
        for (const char* p = e; *p;) { int v = 0; if (std::sscanf(p, "%d", &v) == 1) ids.push_back(v); while (*p && *p != ',') p++; if (*p) p++; }
    }
    for (int v : ids) if (v == m) return true;
    return false;
}
static int s_arc146Seq = 0; static bool s_arc146Active = false; static int s_arc146Mode = 0; // mode: 0 = no radius, 1 = radius
static float s_arc146P[8]; // posX posY minX minY maxX maxY radius (+pad)
static void Arc146Head(FILE* h, const char* tag) { std::fprintf(h, "arc146.%s seq=%d rec=%d fc=%u rand=%llu", tag, s_arc146Seq++, LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (unsigned long long)RandCount()); }
void BootLog146Cam(const char* where, float extra, int a, int b, int c, int d) {
    if (!Arc146Win()) return;
    FILE* h = Arc146File(); Arc146Head(h, "cam"); std::fprintf(h, " where=%s", where);
    Boot30V(h, "GetPosition", TheCamera.GetPosition()); Boot30V(h, "GameCamPos", TheCamera.m_vecGameCamPos);
    Boot30V(h, "camMatPos", TheCamera.m_mCameraMatrix.GetPosition());
    Boot30F(h, "lodMult", TheCamera.m_fLODDistMultiplier); Boot30F(h, "extra", extra);
    std::fprintf(h, " matrixPtr=%p mCameraMatrix=%p args=%d,%d,%d,%d\n", (const void*)TheCamera.m_matrix, (const void*)&TheCamera.m_mCameraMatrix, a, b, c, d); std::fflush(h);
}
void BootLog146AM(const CVector& point, int streamingFlags, float fRadius, int noCheckRadius, int inner, int outer, int psx, int psy, int sx0, int sy0, int sx1, int sy1, float minx, float miny, float maxx, float maxy) {
    s_arc146Active = false; if (!Arc146Win()) return;
    s_arc146Active = true;
    FILE* h = Arc146File(); Arc146Head(h, "am"); Boot30V(h, "point", point);
    std::fprintf(h, " flags=%d", streamingFlags); Boot30F(h, "radius", fRadius); Boot30F(h, "minx", minx); Boot30F(h, "miny", miny); Boot30F(h, "maxx", maxx); Boot30F(h, "maxy", maxy);
    std::fprintf(h, " noCheckRadius=%d innerSq=%d outerSq=%d pointSector=%d,%d sectors=x%d..%d,y%d..%d loadingScene=%d canSeeOutside=%d scanCode=%u", noCheckRadius, inner, outer, psx, psy, sx0, sx1, sy0, sy1, (int)CStreaming::ms_bLoadingScene, (int)CGame::CanSeeOutSideFromCurrArea(), (unsigned)CWorld::GetCurrentScanCode());
    Boot30F(h, "lodMult", TheCamera.m_fLODDistMultiplier); std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog146Sector(int sx, int sy, int distSq, int mode) { // mode 0 = out of range (skipped), 1 = inner (no per-entity check), 2 = outer (rect + dist checks)
    if (!s_arc146Active || !Arc146Win()) return;
    FILE* h = Arc146File(); Arc146Head(h, "sector"); std::fprintf(h, " cell=%d,%d distSq=%d mode=%s\n", sx, sy, distSq, mode == 0 ? "skip" : mode == 1 ? "inner" : "outer");
}
void BootLog146End() { s_arc146Active = false; }
void BootLog146Ent(const CEntity* e, int mode, float posX, float posY, float minX, float minY, float maxX, float maxY, float radius) {
    if (!s_arc146Active || !Arc146Win() || !Arc146Model((int)e->m_nModelIndex)) return;
    s_arc146Mode = mode;
    FILE* h = Arc146File(); Arc146Head(h, "ent");
    auto* mi = CModelInfo::GetModelInfo(e->m_nModelIndex); const CVector& p = e->GetPosition();
    std::fprintf(h, " model=%d type=%d ptr=%llx mode=%s", (int)e->m_nModelIndex, (int)e->GetType(), (unsigned long long)(uintptr_t)e, mode ? "radius" : "noRadius");
    Boot30V(h, "pos", p);
    std::fprintf(h, " scanCurrent=%d loaded=%d dontDelete=%d inArea=%d dontStream=%d visible=%d state=%d", (int)e->IsScanCodeCurrent(), (int)CStreaming::GetInfo(e->m_nModelIndex).IsLoaded(), (int)e->m_bStreamingDontDelete, (int)e->IsInCurrentArea(), (int)e->m_bDontStream, (int)e->m_bIsVisible, (int)CStreaming::GetInfo(e->m_nModelIndex).m_LoadState);
    if (mi) {
        Boot30F(h, "drawDist", mi->m_fDrawDistance);
        if (auto* ti = mi->GetTimeInfo()) std::fprintf(h, " timeOn=%d timeOff=%d", (int)ti->GetTimeOn(), (int)ti->GetTimeOff()); else std::fprintf(h, " noTimeInfo");
        if (mode) {
            const float ddr = TheCamera.m_fLODDistMultiplier * mi->m_fDrawDistance, ddSq = ddr * ddr, rSq = radius * radius, limSq = rSq < ddSq ? rSq : ddSq;
            const float dsq = (posY - p.y) * (posY - p.y) + (posX - p.x) * (posX - p.x);
            const bool inRect = p.x > minX && p.x < maxX && p.y > minY && p.y < maxY;
            Boot30F(h, "lodMult", TheCamera.m_fLODDistMultiplier); Boot30F(h, "drawR", ddr); Boot30F(h, "drawRSq", ddSq); Boot30F(h, "radiusSq", rSq); Boot30F(h, "limitSq", limSq); Boot30F(h, "distSq", dsq);
            Boot30F(h, "dist", std::sqrt(dsq)); Boot30F(h, "posX", posX); Boot30F(h, "posY", posY); Boot30F(h, "radius", radius);
            std::fprintf(h, " inRect=%d distOk=%d", (int)inRect, (int)(dsq < limSq));
        }
    }
    std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog146Rej(int r, const void* entity) { // called from BootLog10Rej: 0..7 reject reasons, 8 = requested
    if (!s_arc146Active || !Arc146Win()) return;
    const auto* e = static_cast<const CEntity*>(entity); if (!e || !Arc146Model((int)e->m_nModelIndex)) return;
    static const char* R[9] = { "scanCodeCurrent", "loaded", "dontDelete", "notInArea", "dontStreamOrInvisible", "time", "rect", "dist", "REQUESTED" };
    FILE* h = Arc146File(); Arc146Head(h, "decision"); std::fprintf(h, " model=%d ptr=%llx decision=%s\n", (int)e->m_nModelIndex, (unsigned long long)(uintptr_t)e, r >= 0 && r <= 8 ? R[r] : "?"); std::fflush(h);
}
// BOOTLOG172 GOTOSRC (log only, off by default, pure reads). NOTSA_BOOTLOG_GOTOSRC=<file>, _REC (default 13538-13539), _PED (ped handle, default 7685). See statehash.h.
static FILE* Gs172File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_GOTOSRC", f, init); }
static bool Gs172Win() {
    static const bool any = std::getenv("NOTSA_BOOTLOG_GOTOSRC") != nullptr;
    if (!any || !g_recording || !Gs172File()) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_GOTOSRC_REC", "13538-13539");
    return Boot30In(ranges, LoadLogRecFrame());
}
static int Gs172Want() { static const int w = [] { const char* e = std::getenv("NOTSA_BOOTLOG_GOTOSRC_PED"); return e && *e ? std::atoi(e) : 7685; }(); return w; }
static bool Gs172Is(const CPed* p) { return p && Mv158Handle(p) == Gs172Want(); }
static const CPed* s_gs172Cur = nullptr;
static int s_gs172Seq = 0, s_gs172SeqFr = -1;
static FILE* Gs172Head(const char* tag) {
    FILE* h = Gs172File(); const int r = LoadLogRecFrame(); if (r != s_gs172SeqFr) { s_gs172SeqFr = r; s_gs172Seq = 0; }
    std::fprintf(h, "gs.%s rec=%d fc=%u seq=%d rand=%llu", tag, r, (unsigned)CTimer::GetFrameCounter(), s_gs172Seq++, (unsigned long long)RandCountNow());
    return h;
}
Gs172Ctx::Gs172Ctx(const CPed* ped) { if (Gs172Win()) { on = true; prev = s_gs172Cur; s_gs172Cur = ped; } }
Gs172Ctx::~Gs172Ctx() { if (on) s_gs172Cur = prev; }
static void Gs172TaskLine(FILE* h, const char* when, const char* slot, int depth, const CTask* t) {
    std::fprintf(h, "gs.task rec=%d when=%s slot=%s depth=%d task=%p type=%d", LoadLogRecFrame(), when, slot, depth, (const void*)t, (int)t->GetTaskType());
    if (CTask::IsGoToTask(const_cast<CTask*>(t))) {
        const auto* g = static_cast<const CTaskSimpleGoTo*>(t);
        Mv158V3(h, "target", g->m_vecTargetPoint); Mv158F(h, "radius", g->m_fRadius); std::fprintf(h, " moveState=%d gotoFlags=%02x", (int)g->m_moveState, (unsigned)g->m_GoToFlags);
    } else if (t->GetTaskType() == TASK_COMPLEX_GO_TO_POINT_AND_STAND_STILL) {
        const auto* g = static_cast<const CTaskComplexGoToPointAndStandStill*>(t);
        Mv158V3(h, "target", g->m_vecTargetPoint); Mv158F(h, "radius", g->m_fRadius); std::fprintf(h, " moveState=%d", (int)g->m_moveState);
    }
    std::fprintf(h, "\n");
}
static void Gs172Chain(FILE* h, const char* when, const char* slot, const CTask* t) {
    int d = 0; for (; t && d < 12; t = t->GetSubTask(), d++) Gs172TaskLine(h, when, slot, d, t);
}
void BootLog172Tree(const char* tag, const CPed* ped) {
    if (!Gs172Win() || !Gs172Is(ped)) return;
    FILE* h = Gs172Head("tree"); auto& tm = const_cast<CPed*>(ped)->GetTaskManager();
    std::fprintf(h, " when=%s ped=%p", tag, (const void*)ped); Mv158V3(h, "pos", ped->GetPosition());
    const CTask* simplest = tm.GetSimplestActiveTask();
    std::fprintf(h, " inVeh=%d pedState=%d simplest=%p simplestType=%d\n", (int)ped->bInVehicle, (int)ped->m_nPedState, (const void*)simplest, simplest ? (int)simplest->GetTaskType() : -1);
    char b[16];
    for (int i = 0; i < (int)TASK_PRIMARY_MAX; i++) { std::snprintf(b, sizeof b, "P%d", i); if (tm.m_aPrimaryTasks[i]) Gs172Chain(h, tag, b, tm.m_aPrimaryTasks[i]); else std::fprintf(h, "gs.task rec=%d when=%s slot=%s empty\n", LoadLogRecFrame(), tag, b); }
    for (int i = 0; i < (int)TASK_SECONDARY_MAX; i++) { std::snprintf(b, sizeof b, "S%d", i); if (tm.m_aSecondaryTasks[i]) Gs172Chain(h, tag, b, tm.m_aSecondaryTasks[i]); else std::fprintf(h, "gs.task rec=%d when=%s slot=%s empty\n", LoadLogRecFrame(), tag, b); }
    std::fflush(h);
}
#ifdef _MSC_VER
__declspec(noinline)
#endif
void BootLog172Write(const char* what, const void* task, int type, const CVector* oldV, float oldR, const CVector& newV, float newR) {
    if (!Gs172Win()) return;
    if (s_gs172Cur && !Gs172Is(s_gs172Cur)) return; // a task built while another ped's intelligence runs
    FILE* h = Gs172Head("write");
    std::fprintf(h, " what=%s task=%p type=%d ctxPed=%d", what, task, type, s_gs172Cur ? Mv158Handle(s_gs172Cur) : -1);
    if (oldV) { Mv158V3(h, "old", *oldV); Mv158F(h, "oldR", oldR); } else std::fprintf(h, " old=n/a");
    Mv158V3(h, "new", newV); Mv158F(h, "newR", newR);
    if (s_gs172Cur) Mv158V3(h, "pedPos", s_gs172Cur->GetPosition());
    std::fprintf(h, " callers=");
#ifdef _WIN32
    static const uintptr_t base = (uintptr_t)&StableId;
    void* bt[8] = {}; const USHORT n = RtlCaptureStackBackTrace(1, 6, bt, nullptr); // [0] = the writing function (return address inside it), then 5 callers
    for (USHORT i = 0; i < n; i++) std::fprintf(h, "%s%llx", i ? "," : "", (unsigned long long)((uintptr_t)bt[i] - base));
#endif
    std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog172Scan(const char* tag, const CPed* ped, const CTask* task, const char* how, const CVector* target, const CVector* pedPos) {
    if (!Gs172Win() || !Gs172Is(ped)) return;
    FILE* h = Gs172Head("scan");
    std::fprintf(h, " at=%s ped=%p how=%s task=%p type=%d", tag, (const void*)ped, how, (const void*)task, task ? (int)task->GetTaskType() : -1);
    if (target) Mv158V3(h, "target", *target);
    if (pedPos) Mv158V3(h, "pedPos", *pedPos);
    if (target && pedPos) { const CVector d = *target - *pedPos; Mv158F(h, "dist3D", d.Magnitude()); }
    std::fprintf(h, "\n"); std::fflush(h);
    BootLog172Tree(tag, ped);
}
// BOOTLOG175 PEDEVENTS (log only, off by default, pure reads). NOTSA_BOOTLOG_PEDEVENTS=<file>, _REC (default 13538-13539), _PED (ped handle, default 7685). See statehash.h.
static FILE* Pe175File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_PEDEVENTS", f, init); }
bool BootLog175On(const CPed* p) {
    static const bool any = std::getenv("NOTSA_BOOTLOG_PEDEVENTS") != nullptr;
    if (!any || !p || !g_recording || !Pe175File()) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_PEDEVENTS_REC", "13538-13539");
    if (!Boot30In(ranges, LoadLogRecFrame())) return false;
    static const int want = [] { const char* e = std::getenv("NOTSA_BOOTLOG_PEDEVENTS_PED"); return e && *e ? std::atoi(e) : 7685; }();
    return Mv158Handle(p) == want;
}
static int s_pe175Seq = 0, s_pe175SeqFr = -1;
static FILE* Pe175Head(const char* tag) {
    FILE* h = Pe175File(); const int r = LoadLogRecFrame(); if (r != s_pe175SeqFr) { s_pe175SeqFr = r; s_pe175Seq = 0; }
    std::fprintf(h, "pe.%s rec=%d fc=%u seq=%d rand=%llu", tag, r, (unsigned)CTimer::GetFrameCounter(), s_pe175Seq++, (unsigned long long)RandCountNow());
    return h;
}
void BootLog175Row(const char* tag, const CPed* ped, const CEvent* ev, bool callers, const char* fmt, ...) {
    FILE* h = Pe175Head(tag);
    std::fprintf(h, " ped=%s", Pcm74Ent(ped));
    if (ev) std::fprintf(h, " ev=%d pri=%d src=%s", (int)ev->GetEventType(), (int)ev->GetEventPriority(), Pcm74Ent(ev->GetSourceEntity()));
    va_list ap; va_start(ap, fmt); std::vfprintf(h, fmt, ap); va_end(ap);
    if (callers) Fl165Callers(h, 2, 8);
    std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog175Queue(const char* tag, const CPed* ped, const CEvent* cur, const CEvent*) {
    FILE* h = Pe175Head(tag);
    auto& eg = const_cast<CPed*>(ped)->GetEventGroup();
    std::fprintf(h, " ped=%s queued=%d cur=%d curPri=%d curSrc=%s q=", Pcm74Ent(ped), (int)eg.GetNumEventsInQueue(), cur ? (int)cur->GetEventType() : -1, cur ? (int)cur->GetEventPriority() : -1, Pcm74Ent(cur ? cur->GetSourceEntity() : nullptr));
    int n = 0;
    for (auto* e : eg.GetEvents()) { if (e) std::fprintf(h, "%s%d:pri%d:valid%u:%s", n++ ? "," : "", (int)e->GetEventType(), (int)e->GetEventPriority(), (unsigned)e->m_bValid, Pcm74Ent(e->GetSourceEntity())); }
    if (!n) std::fprintf(h, "-");
    Fl165TreeRow(h, ped);
    std::fprintf(h, "\n"); std::fflush(h);
}// BOOTLOG176 STREMOVE (log only, off by default, pure reads). NOTSA_BOOTLOG_STREMOVE=<file>, _REC (default 16375-16375). See statehash.h.
static FILE* Sr176File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_STREMOVE", f, init); }
bool BootLog176On() {
    static const bool any = std::getenv("NOTSA_BOOTLOG_STREMOVE") != nullptr;
    if (!any || !g_recording || !Sr176File()) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_STREMOVE_REC", "16375-16375");
    return Boot30In(ranges, LoadLogRecFrame());
}
static int s_sr176Seq = 0, s_sr176SeqFr = -1;
static FILE* Sr176Head(const char* tag) {
    FILE* h = Sr176File(); const int r = LoadLogRecFrame(); if (r != s_sr176SeqFr) { s_sr176SeqFr = r; s_sr176Seq = 0; }
    std::fprintf(h, "sr.%s rec=%d fc=%u seq=%d rand=%llu mem=%u", tag, r, (unsigned)CTimer::GetFrameCounter(), s_sr176Seq++, (unsigned long long)RandCountNow(), (unsigned)CStreaming::ms_memoryUsedBytes);
    return h;
}
static const char* Sr176TypeName(int id) {
    if (id >= RESOURCE_ID_DFF && id < RESOURCE_ID_TXD) return "dff";
    if (id >= RESOURCE_ID_TXD && id < RESOURCE_ID_COL) return "txd";
    if (id >= RESOURCE_ID_COL && id < RESOURCE_ID_IPL) return "col";
    if (id >= RESOURCE_ID_IPL && id < RESOURCE_ID_DAT) return "ipl";
    if (id >= RESOURCE_ID_DAT && id < RESOURCE_ID_IFP) return "dat";
    if (id >= RESOURCE_ID_IFP && id < RESOURCE_ID_RRR) return "ifp";
    if (id >= RESOURCE_ID_RRR && id < RESOURCE_ID_SCM) return "rrr";
    if (id >= RESOURCE_ID_SCM && id < RESOURCE_ID_LOADED_LIST_START) return "scm";
    return "?";
}
static int Sr176Refs(int id) {
    if (id >= RESOURCE_ID_DFF && id < RESOURCE_ID_TXD) { auto* mi = CModelInfo::GetModelInfo(id); return mi ? (int)mi->m_nRefCount : -2; }
    if (id >= RESOURCE_ID_TXD && id < RESOURCE_ID_COL) return (int)CTxdStore::GetNumRefs(ModelIdToTXD(id));
    if (id >= RESOURCE_ID_IFP && id < RESOURCE_ID_RRR) return (int)CAnimManager::GetNumRefsToAnimBlock(ModelIdToIFP(id));
    return -1;
}
static void Sr176Victim(FILE* h, int id) {
    const auto& si = CStreaming::GetInfo(id);
    std::fprintf(h, " id=%d type=%s refs=%d state=%d flags=%02x cdSize=%d", id, Sr176TypeName(id), Sr176Refs(id), (int)si.m_LoadState, (unsigned)si.GetFlags(), (int)si.GetCdSize());
}
void BootLog176Row(const char* tag, int skip, const char* fmt, ...) {
    if (!BootLog176On()) return;
    FILE* h = Sr176Head(tag);
    va_list ap; va_start(ap, fmt); std::vfprintf(h, fmt, ap); va_end(ap);
    Fl165Callers(h, skip, 6);
    std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog176List() {
    if (!BootLog176On()) return;
    int n = 0; for (auto* si = CStreaming::ms_pEndLoadedList->GetPrev(); si != CStreaming::ms_startLoadedList && n < 100000; si = si->GetPrev()) n++;
    FILE* h = Sr176Head("list"); std::fprintf(h, " n=%d memAvail=%u\n", n, (unsigned)CStreaming::ms_memoryAvailable);
    int i = 0;
    for (auto* si = CStreaming::ms_pEndLoadedList->GetPrev(); si != CStreaming::ms_startLoadedList && i < 40; si = si->GetPrev(), i++) {
        const int id = (int)(si - ::CStreamingInfo::ms_pArrayBase);
        std::fprintf(h, "sr.list.e i=%d", i); Sr176Victim(h, id); std::fprintf(h, "\n");
    }
    std::fflush(h);
}
Sr176Scope::Sr176Scope(const char* t, long long a_, long long b_, int victim) : tag(t) {
    if (!BootLog176On()) return;
    on = true; mem0 = CStreaming::ms_memoryUsedBytes;
    FILE* h = Sr176Head(t); std::fprintf(h, " in a=%lld b=%lld", a_, b_);
    if (victim >= 0) Sr176Victim(h, victim);
    Fl165Callers(h, 3, 7); std::fprintf(h, "\n"); std::fflush(h);
}
Sr176Scope::~Sr176Scope() {
    if (!on) return;
    FILE* h = Sr176Head(tag); std::fprintf(h, " out memBefore=%u memAfter=%u delta=%lld\n", (unsigned)mem0, (unsigned)CStreaming::ms_memoryUsedBytes, (long long)CStreaming::ms_memoryUsedBytes - (long long)mem0); std::fflush(h);
}
// BOOTLOG186 STREAMOPS (log only, off by default, pure reads). NOTSA_BOOTLOG_STREAMOPS=<file>, _REC (default 29120-29130). See statehash.h.
static FILE* So186File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_STREAMOPS", f, init); }
bool BootLog186On() {
    static const bool any = std::getenv("NOTSA_BOOTLOG_STREAMOPS") != nullptr;
    if (!any || !g_recording || !So186File()) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_STREAMOPS_REC", "29120-29130");
    return Boot30In(ranges, LoadLogRecFrame());
}
static int s_so186Seq = 0, s_so186SeqFr = -1;
static FILE* So186Head(const char* tag) {
    FILE* h = So186File(); const int r = LoadLogRecFrame(); if (r != s_so186SeqFr) { s_so186SeqFr = r; s_so186Seq = 0; }
    std::fprintf(h, "so.%s rec=%d fc=%u seq=%d rand=%llu mem=%u", tag, r, (unsigned)CTimer::GetFrameCounter(), s_so186Seq++, (unsigned long long)RandCountNow(), (unsigned)CStreaming::ms_memoryUsedBytes);
    return h;
}
So186Scope::So186Scope(const char* t, int id_, int flags_) : tag(t), id(id_) {
    if (!BootLog186On()) return;
    on = true; mem0 = CStreaming::ms_memoryUsedBytes;
    const bool hasId = id_ >= 0 && id_ < RESOURCE_ID_LOADED_LIST_START;
    if (hasId) ls0 = (int)CStreaming::GetInfo(id_).m_LoadState;
    FILE* h = So186Head(t); std::fprintf(h, " in");
    if (hasId) Sr176Victim(h, id_); else std::fprintf(h, " id=%d", id_);
    std::fprintf(h, " reqflags=%02x numReq=%d", (unsigned)flags_, (int)CStreaming::ms_numModelsRequested);
    Fl165Callers(h, 3, 4); std::fprintf(h, "\n"); std::fflush(h);
}
So186Scope::~So186Scope() {
    if (!on) return;
    const bool hasId = id >= 0 && id < RESOURCE_ID_LOADED_LIST_START;
    FILE* h = So186Head(tag); std::fprintf(h, " out");
    if (hasId) std::fprintf(h, " id=%d loadState %d->%d flags=%02x", id, ls0, (int)CStreaming::GetInfo(id).m_LoadState, (unsigned)CStreaming::GetInfo(id).GetFlags());
    std::fprintf(h, " memBefore=%u memAfter=%u delta=%lld numReq=%d\n", (unsigned)mem0, (unsigned)CStreaming::ms_memoryUsedBytes, (long long)CStreaming::ms_memoryUsedBytes - (long long)mem0, (int)CStreaming::ms_numModelsRequested);
    std::fflush(h);
}
So186Frame::So186Frame() {}
So186Frame::~So186Frame() {
    if (!BootLog186On()) return;
    FILE* h = So186Head("frameEnd"); std::fprintf(h, " memUsed=%u numModelsRequested=%d\n", (unsigned)CStreaming::ms_memoryUsedBytes, (int)CStreaming::ms_numModelsRequested); std::fflush(h);
}
// BOOTLOG187 LOADTOUCH (log only, off by default, pure reads). NOTSA_BOOTLOG_LOADTOUCH=<file>, _FC (default 28134-28135,28461-28463; frame counter), _IDS (default 1220,1221,1230,1227,1522), _POSFC (default 28463-28464). See statehash.h.
static FILE* Lt187File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_LOADTOUCH", f, init); }
static bool Lt187Fc(unsigned fc) {
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_LOADTOUCH_FC", "28134-28135,28461-28463");
    return Boot30In(ranges, (int)fc);
}
static bool Lt187Id(int id) {
    static const std::vector<int> ids = [] { std::vector<int> v; const char* e = std::getenv("NOTSA_BOOTLOG_LOADTOUCH_IDS"); std::string s = e && *e ? e : "1220,1221,1230,1227,1522"; size_t p = 0; while (p < s.size()) { size_t q = s.find(',', p); if (q == std::string::npos) q = s.size(); v.push_back(std::atoi(s.substr(p, q - p).c_str())); p = q + 1; } return v; }();
    for (int v : ids) if (v == id) return true;
    return false;
}
static int Lt187Pos(int id) { // position in the loaded list counted from the removal end (0 = next to be removed), -1 = not in the list
    int i = 0;
    for (auto* si = CStreaming::ms_pEndLoadedList->GetPrev(); si != CStreaming::ms_startLoadedList && i < 100000; si = si->GetPrev(), i++)
        if ((int)(si - ::CStreamingInfo::ms_pArrayBase) == id) return i;
    return -1;
}
static struct { const CEntity* e = nullptr; int sx = 0, sy = 0; const char* list = ""; int idx = -1; } g_lt187;
void BootLog187Ctx(const void* e, int sx, int sy, const char* list, int idx) { g_lt187.e = static_cast<const CEntity*>(e); g_lt187.sx = sx; g_lt187.sy = sy; g_lt187.list = list ? list : ""; g_lt187.idx = idx; }
static bool Lt187On() { static const bool any = std::getenv("NOTSA_BOOTLOG_LOADTOUCH") != nullptr; return any && g_recording && Lt187File(); }
So187Scope::So187Scope(int id_, int flags_) : id(id_), flags(flags_) {
    if (!Lt187On() || id_ < 0 || id_ >= RESOURCE_ID_LOADED_LIST_START || !Lt187Id(id_) || !Lt187Fc((unsigned)CTimer::GetFrameCounter())) return;
    if (CStreaming::GetInfo(id_).m_LoadState != eStreamingLoadState::LOADSTATE_LOADED) return;
    on = true; pos0 = Lt187Pos(id_);
}
So187Scope::~So187Scope() {
    if (!on) return;
    FILE* h = Lt187File(); const int pos1 = Lt187Pos(id);
    std::fprintf(h, "lt.touch fc=%u rec=%d id=%d reqflags=%02x loadState=%d flags=%02x pos %d->%d %s", (unsigned)CTimer::GetFrameCounter(), LoadLogRecFrame(), id, (unsigned)flags, (int)CStreaming::GetInfo(id).m_LoadState, (unsigned)CStreaming::GetInfo(id).GetFlags(), pos0, pos1, pos0 == pos1 ? "NOT-MOVED" : "MOVED");
    if (const CEntity* e = g_lt187.e) {
        auto* bp = GetBuildingPool(); auto* dp = GetDummyPool(); auto* op = GetObjectPool();
        const int bs = bp->IsPtrFromPool(static_cast<const CBuilding*>(e)) ? (int)bp->GetIndex(static_cast<const CBuilding*>(e)) : -1;
        const int ds = dp->IsPtrFromPool(static_cast<const CDummy*>(e)) ? (int)dp->GetIndex(static_cast<const CDummy*>(e)) : -1;
        const int os = op->IsPtrFromPool(static_cast<const CObject*>(e)) ? (int)op->GetIndex(static_cast<const CObject*>(e)) : -1;
        std::fprintf(h, " ent: type=%d model=%d pool=%s slot=%d pos=(%.3f,%.3f,%.3f) sector=%d,%d list=%s idx=%d", (int)e->GetType(), (int)e->m_nModelIndex, bs >= 0 ? "building" : ds >= 0 ? "dummy" : os >= 0 ? "object" : "none", bs >= 0 ? bs : ds >= 0 ? ds : os, e->GetPosition().x, e->GetPosition().y, e->GetPosition().z, g_lt187.sx, g_lt187.sy, g_lt187.list, g_lt187.idx);
    } else std::fprintf(h, " ent: none");
    Fl165Callers(h, 3, 8); std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog187Pos() { // CStreaming::Update entry
    if (!Lt187On()) return;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_LOADTOUCH_POSFC", "28463-28464");
    const unsigned fc = (unsigned)CTimer::GetFrameCounter();
    if (!Boot30In(ranges, (int)fc)) return;
    static int lastFc = -1; if ((int)fc == lastFc) return; lastFc = (int)fc;
    FILE* h = Lt187File(); std::fprintf(h, "lt.pos fc=%u rec=%d", fc, LoadLogRecFrame());
    for (int id : { 1220, 1221, 1230, 1227, 1522 }) std::fprintf(h, " %d@%d(state=%d)", id, Lt187Pos(id), (int)CStreaming::GetInfo(id).m_LoadState);
    std::fprintf(h, "\n"); std::fflush(h);
}
// BOOTLOG177 ENEXSEED (log only, off by default, pure reads). NOTSA_BOOTLOG_ENEX=<file>, _REC (default 27300-27309). See statehash.h.
static FILE* Ex177File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_ENEX", f, init); }
bool BootLog177On() {
    static const bool any = std::getenv("NOTSA_BOOTLOG_ENEX") != nullptr;
    if (!any || !g_recording || !Ex177File()) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_ENEX_REC", "27300-27309");
    return Boot30In(ranges, LoadLogRecFrame());
}
static int s_ex177Seq = 0, s_ex177SeqFr = -1;
static std::vector<int> s_ex177Pending; static int s_ex177PendFr = -1;
static void Ex177FlushPending() { // model of the buildings created earlier in this window (the model index is set after operator new)
    if (s_ex177Pending.empty()) return;
    FILE* h = Ex177File(); auto* bp = GetBuildingPool();
    for (int s : s_ex177Pending) { const CBuilding* b = bp->GetAt(s); std::fprintf(h, "ex.bld.model rec=%d slot=%d model=%d\n", s_ex177PendFr, s, b ? (int)b->m_nModelIndex : -1); }
    s_ex177Pending.clear(); std::fflush(h);
}
static FILE* Ex177Head(const char* tag) {
    FILE* h = Ex177File(); const int r = LoadLogRecFrame(); if (r != s_ex177SeqFr) { Ex177FlushPending(); s_ex177SeqFr = r; s_ex177Seq = 0; }
    std::fprintf(h, "ex.%s rec=%d fc=%u seq=%d rand=%llu", tag, r, (unsigned)CTimer::GetFrameCounter(), s_ex177Seq++, (unsigned long long)RandCountNow());
    return h;
}
static bool s_ex177FirstPending = false; static unsigned s_ex177Seed = 0;
void BootLog177Enex(const CEntity* e, uint32_t seed, int days, int hours) {
    if (!BootLog177On()) return;
    auto* bp = GetBuildingPool(); auto* dp = GetDummyPool(); auto* op = GetObjectPool();
    const int bs = bp->IsPtrFromPool(static_cast<const CBuilding*>(e)) ? (int)bp->GetIndex(static_cast<const CBuilding*>(e)) : -1;
    const int ds = dp->IsPtrFromPool(static_cast<const CDummy*>(e)) ? (int)dp->GetIndex(static_cast<const CDummy*>(e)) : -1;
    const int os = op->IsPtrFromPool(static_cast<const CObject*>(e)) ? (int)op->GetIndex(static_cast<const CObject*>(e)) : -1;
    FILE* h = Ex177Head("srand");
    std::fprintf(h, " seed=%u ptrId=%u type=%d model=%d pool=%s slot=%d bldSlot=%d dummySlot=%d objSlot=%d days=%d hours=%d", (unsigned)seed, (unsigned)NOTSA_PTR_ID32(e), (int)e->GetType(), (int)e->m_nModelIndex, bs >= 0 ? "building" : ds >= 0 ? "dummy" : os >= 0 ? "object" : "none", bs >= 0 ? bs : ds >= 0 ? ds : os, bs, ds, os, days, hours);
    std::fprintf(h, "\n"); std::fflush(h);
    s_ex177FirstPending = true; s_ex177Seed = seed;
}
void BootLog177Draw(uint64_t idx, uint32_t val) { // first rand output after the timed-enex srand
    if (!s_ex177FirstPending) return;
    s_ex177FirstPending = false;
    if (!BootLog177On()) return;
    FILE* h = Ex177Head("first"); std::fprintf(h, " seed=%u idx=%llu value=%u\n", s_ex177Seed, (unsigned long long)idx, val); std::fflush(h);
}
void BootLog177Pools(const char* tag) { // once per rec: pool counts and first free slots
    if (!BootLog177On()) return;
    static int lastRec = -1; const int r = LoadLogRecFrame(); if (r == lastRec) return; lastRec = r;
    auto* bp = GetBuildingPool(); auto* dp = GetDummyPool();
    auto firstFree = [](auto* p) { for (int i = 0; i < (int)p->GetSize(); i++) if (p->IsFreeSlotAtIndex(i)) return i; return -1; };
    FILE* h = Ex177Head("pools");
    std::fprintf(h, " at=%s bldUsed=%d bldFirstFree=%d bldSize=%d dummyUsed=%d dummyFirstFree=%d dummySize=%d\n", tag, (int)bp->GetNoOfUsedSpaces(), firstFree(bp), (int)bp->GetSize(), (int)dp->GetNoOfUsedSpaces(), firstFree(dp), (int)dp->GetSize());
    std::fflush(h);
}
void BootLog177Bld(bool create, int slot, int model) {
    if (!BootLog177On()) return;
    FILE* h = Ex177Head(create ? "bld.create" : "bld.delete");
    std::fprintf(h, " slot=%d model=%d", slot, model);
    Fl165Callers(h, 2, 5);
    std::fprintf(h, "\n"); std::fflush(h);
    if (create) { s_ex177Pending.push_back(slot); s_ex177PendFr = LoadLogRecFrame(); }
}// BOOTLOG178 PLACEROAD (log only, off by default, pure reads). NOTSA_BOOTLOG_PLACEROAD=<file>, _REC (default 7765-7765), _MODEL (default 584). See statehash.h.
static FILE* Pr178File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_PLACEROAD", f, init); }
bool BootLog178On(const CEntity* veh) {
    static const bool any = std::getenv("NOTSA_BOOTLOG_PLACEROAD") != nullptr;
    if (!any || !veh || !g_recording || !Pr178File()) return false;
    static const int model = [] { const char* e = std::getenv("NOTSA_BOOTLOG_PLACEROAD_MODEL"); return e && *e ? std::atoi(e) : 584; }();
    if ((int)veh->m_nModelIndex != model) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_PLACEROAD_REC", "7765-7765");
    return Boot30In(ranges, LoadLogRecFrame());
}
static int s_pr178Seq = 0, s_pr178SeqFr = -1;
static FILE* Pr178Head(const char* tag, const CEntity* veh) {
    FILE* h = Pr178File(); const int r = LoadLogRecFrame(); if (r != s_pr178SeqFr) { s_pr178SeqFr = r; s_pr178Seq = 0; }
    std::fprintf(h, "pr.%s rec=%d fc=%u seq=%d rand=%llu veh=%s", tag, r, (unsigned)CTimer::GetFrameCounter(), s_pr178Seq++, (unsigned long long)RandCountNow(), Pcm74Ent(veh));
    return h;
}
void BootLog178Entry(const CEntity* veh, float fStartY, float fEndY, const CVector& pos, const CVector& fwd, const CVector& front, const CVector& rear) {
    if (!BootLog178On(veh)) return;
    FILE* h = Pr178Head("entry", veh);
    Boot30F(h, "fStartY", fStartY); Boot30F(h, "fEndY", fEndY); Boot30V(h, "pos", pos); Boot30V(h, "fwd", fwd); Boot30V(h, "frontCheck", front); Boot30V(h, "rearCheck", rear);
    if (veh->m_matrix) { Boot30V(h, "right", veh->m_matrix->GetRight()); Boot30V(h, "up", veh->m_matrix->GetUp()); }
    Fl165Callers(h, 2, 6); std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog178Pvl(const CEntity* veh, const char* tag, const CVector& org, float endZ, int ret, const CColPoint& cp, const CEntity* ent) {
    if (!BootLog178On(veh)) return;
    FILE* h = Pr178Head("probe", veh);
    std::fprintf(h, " which=%s", tag); Boot30V(h, "start", org); Boot30F(h, "endZ", endZ); std::fprintf(h, " found=%d", ret);
    if (ret) {
        Boot30F(h, "colZ", cp.m_vecPoint.z); Boot30V(h, "point", cp.m_vecPoint); Boot30V(h, "normal", cp.m_vecNormal);
        std::fprintf(h, " surfaceA=%d surfaceB=%d pieceA=%d pieceB=%d lightingB=0x%02x", (int)cp.m_nSurfaceTypeA, (int)cp.m_nSurfaceTypeB, (int)cp.m_nPieceTypeA, (int)cp.m_nPieceTypeB, (unsigned)*(const uint8*)&cp.m_nLightingB);
        if (ent) {
            auto* bp = GetBuildingPool(); auto* dp = GetDummyPool(); auto* op = GetObjectPool(); auto* vp = GetVehiclePool(); auto* pp = GetPedPool();
            const char* pool = "none"; int slot = -1;
            switch (ent->GetType()) {
            case ENTITY_TYPE_BUILDING: pool = "building"; slot = bp->IsPtrFromPool(static_cast<const CBuilding*>(ent)) ? (int)bp->GetIndex(static_cast<const CBuilding*>(ent)) : -1; break;
            case ENTITY_TYPE_DUMMY: pool = "dummy"; slot = dp->IsPtrFromPool(static_cast<const CDummy*>(ent)) ? (int)dp->GetIndex(static_cast<const CDummy*>(ent)) : -1; break;
            case ENTITY_TYPE_OBJECT: pool = "object"; slot = op->IsPtrFromPool(static_cast<const CObject*>(ent)) ? (int)op->GetIndex(static_cast<const CObject*>(ent)) : -1; break;
            case ENTITY_TYPE_VEHICLE: pool = "vehicle"; slot = (int)vp->GetIndex(static_cast<CVehicle*>(const_cast<CEntity*>(ent))); break;
            case ENTITY_TYPE_PED: pool = "ped"; slot = (int)pp->GetIndex(static_cast<CPed*>(const_cast<CEntity*>(ent))); break;
            default: break;
            }
            std::fprintf(h, " entType=%d entModel=%d entPool=%s entSlot=%d entPtrId=%08x entPos=", (int)ent->GetType(), (int)ent->m_nModelIndex, pool, slot, (unsigned)StableId(ent));
            const CVector ep = ent->GetPosition(); std::fprintf(h, "%.9g,%.9g,%.9g", (double)ep.x, (double)ep.y, (double)ep.z);
        }
    }
    std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog178Z(const CEntity* veh, const char* tag, float frontZ, float rearZ, float hFront, float hRear) {
    if (!BootLog178On(veh)) return;
    FILE* h = Pr178Head(tag, veh);
    Boot30F(h, "frontZ", frontZ); Boot30F(h, "rearZ", rearZ); Boot30F(h, "heightAboveRoad", hFront); Boot30F(h, "rearHeightAboveRoad", hRear);
    std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog178Exit(const CEntity* veh) {
    if (!BootLog178On(veh)) return;
    FILE* h = Pr178Head("exit", veh);
    if (veh->m_matrix) { Boot30V(h, "right", veh->m_matrix->GetRight()); Boot30V(h, "fwd", veh->m_matrix->GetForward()); Boot30V(h, "up", veh->m_matrix->GetUp()); Boot30V(h, "pos", veh->m_matrix->GetPosition()); }
    std::fprintf(h, "\n"); std::fflush(h);
}// BOOTLOG179 TRAILERPHYS (log only, off by default, pure reads). NOTSA_BOOTLOG_TRAILERPHYS=<file>, _REC (default 7764-7767), _TOWREC (default 7755-7767), _MODEL (default 584). See statehash.h.
static FILE* Tp179File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_TRAILERPHYS", f, init); }
static bool Tp179Gate(const CEntity* veh, const char* recEnv, const char* recDef) {
    static const bool any = std::getenv("NOTSA_BOOTLOG_TRAILERPHYS") != nullptr;
    if (!any || !veh || !g_recording || !Tp179File()) return false;
    static const int model = [] { const char* e = std::getenv("NOTSA_BOOTLOG_TRAILERPHYS_MODEL"); return e && *e ? std::atoi(e) : 584; }();
    if ((int)veh->m_nModelIndex != model) return false;
    static const auto ctl = Boot30Ranges("NOTSA_BOOTLOG_TRAILERPHYS_REC", "7764-7767");
    static const auto tow = Boot30Ranges("NOTSA_BOOTLOG_TRAILERPHYS_TOWREC", "7755-7767");
    return Boot30In(recEnv[0] == 'T' ? tow : ctl, LoadLogRecFrame());
}
bool BootLog179On(const CEntity* veh) { return Tp179Gate(veh, "REC", ""); }
static bool Tp179TowOn(const CEntity* veh) { return Tp179Gate(veh, "TOWREC", ""); }
static int s_tp179Seq = 0, s_tp179SeqFr = -1;
static FILE* Tp179Head(const char* tag, const CEntity* veh) {
    FILE* h = Tp179File(); const int r = LoadLogRecFrame(); if (r != s_tp179SeqFr) { s_tp179SeqFr = r; s_tp179Seq = 0; }
    std::fprintf(h, "tp.%s rec=%d fc=%u seq=%d rand=%llu veh=%s", tag, r, (unsigned)CTimer::GetFrameCounter(), s_tp179Seq++, (unsigned long long)RandCountNow(), Pcm74Ent(veh));
    return h;
}
static void Tp179State(FILE* h, const CEntity* e) {
    const auto* v = static_cast<const CAutomobile*>(e);
    std::fprintf(h, " status=%d towing=%s towed=%s fake=%d colProc=%d", (int)v->GetStatus(), Pcm74Ent(v->m_pTowingVehicle), Pcm74Ent(v->m_pVehicleBeingTowed), (int)v->m_nFakePhysics, (int)v->vehicleFlags.bVehicleColProcessed);
    std::fprintf(h, " isStatic=%d staticWaitCol=%d usesCol=%d colProcessedE=%d dMoveF=%d dTurnF=%d infMass=%d disZ=%d grav=%d dColF=%d collidable=%d dontApplySpd=%d",
        (int)v->m_bIsStatic, (int)v->m_bIsStaticWaitingForCollision, (int)v->m_bUsesCollision, (int)v->m_bCollisionProcessed, (int)v->physicalFlags.bDisableMoveForce, (int)v->physicalFlags.bDisableTurnForce,
        (int)v->physicalFlags.bInfiniteMass, (int)v->physicalFlags.bDisableZ, (int)v->physicalFlags.bApplyGravity, (int)v->physicalFlags.bDisableCollisionForce, (int)v->physicalFlags.bCollidable, (int)v->physicalFlags.bDontApplySpeed);
    for (int i = 0; i < 4; i++) { char n[8]; std::snprintf(n, sizeof n, "comp%d", i); Boot30F(h, n, v->m_fWheelsSuspensionCompression[i]); }
    for (int i = 0; i < 4; i++) { char n[8]; std::snprintf(n, sizeof n, "prev%d", i); Boot30F(h, n, v->m_fWheelsSuspensionCompressionPrev[i]); }
    Boot30V(h, "mv", v->m_vecMoveSpeed); Boot30V(h, "tv", v->m_vecTurnSpeed);
    if (v->m_matrix) { Boot30F(h, "posz", v->m_matrix->GetPosition().z); Boot30F(h, "fwdz", v->m_matrix->GetForward().z); Boot30V(h, "pos", v->m_matrix->GetPosition()); }
}
void BootLog179State(const CEntity* veh, const char* tag) {
    if (!BootLog179On(veh)) return;
    FILE* h = Tp179Head(tag, veh); Tp179State(h, veh); std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog179Branch(const CEntity* veh, const char* branch) {
    if (!BootLog179On(veh)) return;
    FILE* h = Tp179Head("branch", veh); std::fprintf(h, " branch=%s", branch); Tp179State(h, veh); std::fprintf(h, "\n"); std::fflush(h);
}
Tp179Scope::Tp179Scope(const char* t, const CEntity* v) : on(BootLog179On(v)), tag(t), e(v) { if (on) BootLog179State(v, t); }
Tp179Scope::~Tp179Scope() { if (on) { char b[48]; std::snprintf(b, sizeof b, "%s.end", tag); BootLog179State(e, b); } }
Tw179Scope::Tw179Scope(const char* t, const CEntity* v, const CEntity* other, int arg) : on(Tp179TowOn(v)), tag(t), e(v) {
    if (!on) return;
    st0 = (int)v->GetStatus();
    FILE* h = Tp179Head("tow.in", v); std::fprintf(h, " fn=%s tractor=%s arg=%d status=%d", t, Pcm74Ent(other), arg, st0);
    std::fprintf(h, " towing=%s towed=%s", Pcm74Ent(static_cast<const CAutomobile*>(v)->m_pTowingVehicle), Pcm74Ent(static_cast<const CAutomobile*>(v)->m_pVehicleBeingTowed));
    Fl165Callers(h, 2, 7); std::fprintf(h, "\n"); std::fflush(h);
}
bool Tw179Scope::Ret(bool r) {
    if (on) {
        FILE* h = Tp179Head("tow.out", e); std::fprintf(h, " fn=%s ret=%d statusBefore=%d statusAfter=%d", tag, (int)r, st0, (int)e->GetStatus());
        std::fprintf(h, " towing=%s towed=%s\n", Pcm74Ent(static_cast<const CAutomobile*>(e)->m_pTowingVehicle), Pcm74Ent(static_cast<const CAutomobile*>(e)->m_pVehicleBeingTowed)); std::fflush(h);
    }
    return r;
}
// BOOTLOG180 BULLETLOS (log only, off by default, pure reads). NOTSA_BOOTLOG_BULLETLOS=<file>, _REC (default 8276-8276), car slot = NOTSA_BOOTLOG_BULLETFORCE_SLOT (default 11). See statehash.h.
const CEntity* g_Bl180Ent = nullptr;
static FILE* Bl180File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_BULLETLOS", f, init); }
static bool Bl180Win() {
    if (!g_recording || !Bl180File()) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_BULLETLOS_REC", "8276-8276");
    return Boot30In(ranges, LoadLogRecFrame());
}
bool BootLog180Match(const CEntity* e) { return Bl180Win() && Bf174Match(e); }
static int s_bl180Seq = 0, s_bl180SeqFr = -1, s_bl180EntryFr = -1;
static FILE* Bl180Head(const char* tag) {
    FILE* h = Bl180File(); const int r = LoadLogRecFrame(); if (r != s_bl180SeqFr) { s_bl180SeqFr = r; s_bl180Seq = 0; }
    std::fprintf(h, "bl.%s rec=%d fc=%u seq=%d rand=%llu", tag, r, (unsigned)CTimer::GetFrameCounter(), s_bl180Seq++, (unsigned long long)RandCountNow());
    return h;
}
void BootLog180Entry(const CVector& s, const CVector& e, const CEntity* firedBy, const CEntity* victim) {
    if (!Bl180Win()) return;
    if (s_bl180EntryFr == LoadLogRecFrame()) return; // first DoBulletImpact of the rec only
    s_bl180EntryFr = LoadLogRecFrame();
    FILE* h = Bl180Head("entry"); Boot30V(h, "start", s); Boot30V(h, "end", e);
    std::fprintf(h, " firedBy=%s victim=%s", Pcm74Ent(firedBy), Pcm74Ent(victim)); Fl165Callers(h, 2, 6); std::fprintf(h, "\n"); std::fflush(h);
}
static void Bl180M(FILE* h, const char* n, const CMatrix& m) {
    char b[16]; std::snprintf(b, sizeof b, "%s.right", n); Boot30V(h, b, m.GetRight());
    std::snprintf(b, sizeof b, "%s.fwd", n); Boot30V(h, b, m.GetForward());
    std::snprintf(b, sizeof b, "%s.up", n); Boot30V(h, b, m.GetUp());
    std::snprintf(b, sizeof b, "%s.pos", n); Boot30V(h, b, m.GetPosition());
}
void BootLog180Line(const CColLine& ws, const CMatrix& transform, const CMatrix& inv, const CColLine& os, float maxTouch) {
    if (!g_Bl180Ent) return;
    FILE* h = Bl180Head("line"); std::fprintf(h, " veh=%s", Pcm74Ent(g_Bl180Ent)); Boot30V(h, "ws.s", ws.m_vecStart); Boot30V(h, "ws.e", ws.m_vecEnd);
    Bl180M(h, "T", transform); Bl180M(h, "inv", inv); Boot30V(h, "os.s", os.m_vecStart); Boot30V(h, "os.e", os.m_vecEnd); Boot30F(h, "maxTouch", maxTouch);
    std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog180Prim(const char* kind, int idx, float before, float after, const CColPoint& cpOS) {
    if (!g_Bl180Ent || std::bit_cast<uint32_t>(before) == std::bit_cast<uint32_t>(after)) return;
    FILE* h = Bl180Head("prim"); std::fprintf(h, " kind=%s idx=%d", kind, idx); Boot30F(h, "tBefore", before); Boot30F(h, "tAfter(runningMin)", after);
    Boot30V(h, "cpOS.pt", cpOS.m_vecPoint); Boot30V(h, "cpOS.n", cpOS.m_vecNormal);
    std::fprintf(h, " surfB=%d pieceB=%d\n", (int)cpOS.m_nSurfaceTypeB, (int)cpOS.m_nPieceTypeB); std::fflush(h);
}
void BootLog180Final(bool hit, float minT, float maxT, const CColPoint& cpOS, const CColPoint& cpWS) {
    if (!g_Bl180Ent) return;
    FILE* h = Bl180Head("final"); std::fprintf(h, " hit=%d", (int)hit); Boot30F(h, "localMinT", minT); Boot30F(h, "maxTouchIn", maxT);
    Boot30V(h, "cpOS.pt", cpOS.m_vecPoint); Boot30V(h, "cpWS.pt", cpWS.m_vecPoint); Boot30V(h, "cpOS.n", cpOS.m_vecNormal); Boot30V(h, "cpWS.n", cpWS.m_vecNormal);
    std::fprintf(h, "\n"); std::fflush(h);
}
// BOOTLOG181 ANIMREF (log only, off by default, pure reads). NOTSA_BOOTLOG_ANIMREF=<file>, _REC (default 0-16375), _BLOCK (default 81), _LISTREC (default 16375-16375), _DFF (default 1267). See statehash.h.
static FILE* Ar181File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_ANIMREF", f, init); }
static int Ar181Block() { static const int b = [] { const char* e = std::getenv("NOTSA_BOOTLOG_ANIMREF_BLOCK"); return e && *e ? std::atoi(e) : 81; }(); return b; }
static bool Ar181In(const char* env, const char* def) {
    if (!g_recording || !Ar181File()) return false;
    const auto ranges = Boot30Ranges(env, def);
    return Boot30In(ranges, LoadLogRecFrame());
}
static int s_ar181Seq = 0, s_ar181SeqFr = -1;
static FILE* Ar181Head(const char* tag) {
    FILE* h = Ar181File(); const int r = LoadLogRecFrame(); if (r != s_ar181SeqFr) { s_ar181SeqFr = r; s_ar181SeqFr = r; s_ar181Seq = 0; }
    std::fprintf(h, "ar.%s rec=%d fc=%u seq=%d rand=%llu", tag, r, (unsigned)CTimer::GetFrameCounter(), s_ar181Seq++, (unsigned long long)RandCountNow());
    return h;
}
void BootLog181Ref(const char* fn, int index, int before, int after) {
    if (index != Ar181Block() || !Ar181In("NOTSA_BOOTLOG_ANIMREF_REC", "0-16375")) return;
    FILE* h = Ar181Head("ref"); std::fprintf(h, " fn=%s block=%d refCnt=%d->%d", fn, index, before, after); Fl165Callers(h, 2, 5); std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog181List(const char* where) {
    if (!Ar181In("NOTSA_BOOTLOG_ANIMREF_LISTREC", "16375-16375")) return;
    static const int dff = [] { const char* e = std::getenv("NOTSA_BOOTLOG_ANIMREF_DFF"); return e && *e ? std::atoi(e) : 1267; }();
    const int ifp = RESOURCE_ID_IFP + Ar181Block();
    FILE* h = Ar181Head("list"); std::fprintf(h, " where=%s ifpId=%d dffId=%d blockRef=%d", where, ifp, dff, (int)CAnimManager::GetNumRefsToAnimBlock(Ar181Block()));
    int n = 0, posIfp = -1, posDff = -1;
    for (auto* si = CStreaming::ms_pEndLoadedList->GetPrev(); si && si != CStreaming::ms_startLoadedList && n < 100000; si = si->GetPrev(), n++) {
        const int id = (int)(si - ::CStreamingInfo::ms_pArrayBase);
        if (id == ifp) posIfp = n; else if (id == dff) posDff = n;
    }
    std::fprintf(h, " listLen=%d posIfpFromRemovalEnd=%d posDffFromRemovalEnd=%d\n", n, posIfp, posDff);
    for (int id : { ifp, dff }) {
        const auto& si = CStreaming::GetInfo(id);
        std::fprintf(h, "ar.item rec=%d id=%d type=%s refs=%d loadState=%d flags=%02x cdSize=%d prev=%d next=%d\n", LoadLogRecFrame(), id, Sr176TypeName(id), Sr176Refs(id), (int)si.m_LoadState, (unsigned)si.GetFlags(), (int)si.GetCdSize(), (int)si.m_PrevIndex, (int)si.m_NextIndex);
    }
    std::fflush(h);
}
// BOOTLOG182 IPLPOOL (log only, off by default, pure reads). NOTSA_BOOTLOG_IPLPOOL=<file>, _REC (default 0-27309), _IPLLO/_IPLHI (default 25255-25510 = streaming ids), _LOADEDREC (default 27300-27300). See statehash.h.
static FILE* Ip182File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_IPLPOOL", f, init); }
static bool Ip182Rec(const char* env, const char* def) {
    if (!g_recording || !Ip182File()) return false;
    const auto ranges = Boot30Ranges(env, def);
    return Boot30In(ranges, LoadLogRecFrame());
}
static void Ip182Range(int& lo, int& hi) {
    static const int l = [] { const char* e = std::getenv("NOTSA_BOOTLOG_IPLPOOL_IPLLO"); return e && *e ? std::atoi(e) : 25255; }();
    static const int u = [] { const char* e = std::getenv("NOTSA_BOOTLOG_IPLPOOL_IPLHI"); return e && *e ? std::atoi(e) : 25510; }();
    lo = l; hi = u;
}
static int s_ip182Seq = 0, s_ip182SeqFr = -1;
static FILE* Ip182Head(const char* tag) {
    FILE* h = Ip182File(); const int r = LoadLogRecFrame(); if (r != s_ip182SeqFr) { s_ip182SeqFr = r; s_ip182Seq = 0; }
    std::fprintf(h, "ip.%s rec=%d fc=%u seq=%d rand=%llu", tag, r, (unsigned)CTimer::GetFrameCounter(), s_ip182Seq++, (unsigned long long)RandCountNow());
    return h;
}
template<typename P> static void Ip182Pool(FILE* h, const char* n, P* p) {
    int first = -1; for (int i = 0; i < (int)p->GetSize(); i++) if (p->IsFreeSlotAtIndex(i)) { first = i; break; }
    // CPool layout: m_Storage, m_SlotState, m_Capacity (size_t), m_LastFreeSlot (int32) - the search start of FindFreeSlot (private member, read by offset)
    const int32_t last = *reinterpret_cast<const int32_t*>(reinterpret_cast<const char*>(p) + 2 * sizeof(void*) + sizeof(size_t));
    std::fprintf(h, " %sUsed=%d %sFirstFree=%d %sLastFreeSlot=%d", n, (int)p->GetNoOfUsedSpaces(), n, first, n, (int)last);
}
void BootLog182Ipl(const char* what, int slot) {
    const int id = RESOURCE_ID_IPL + slot; int lo, hi; Ip182Range(lo, hi);
    if (id < lo || id > hi || !Ip182Rec("NOTSA_BOOTLOG_IPLPOOL_REC", "0-27309")) return;
    FILE* h = Ip182Head("ipl"); std::fprintf(h, " op=%s id=%d slot=%d loaded=%d", what, id, slot, (int)(CIplStore::GetInSlot(slot) ? CIplStore::GetInSlot(slot)->loaded : -1));
    Ip182Pool(h, "bld", GetBuildingPool()); Ip182Pool(h, "dummy", GetDummyPool());
    std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog182Frame() {
    static int lastRec = -1; const int r = LoadLogRecFrame(); if (r == lastRec) return;
    if (!Ip182Rec("NOTSA_BOOTLOG_IPLPOOL_LOADEDREC", "27300-27300")) return;
    lastRec = r;
    int lo, hi; Ip182Range(lo, hi);
    FILE* h = Ip182Head("loaded"); std::fprintf(h, " ids=%d-%d flags=", lo, hi);
    for (int id = lo; id <= hi; id++) { auto* d = CIplStore::GetInSlot(id - RESOURCE_ID_IPL); std::fputc(d ? (d->loaded ? '1' : '0') : '-', h); }
    Ip182Pool(h, "bld", GetBuildingPool()); Ip182Pool(h, "dummy", GetDummyPool());
    std::fprintf(h, "\n"); std::fflush(h);
}
// BOOTLOG173 MOVLIST2 (log only, off by default, pure reads). See statehash.h.
static FILE* Ml173File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_MOVLIST2", f, init); }
static bool Ml173Win() {
    static const bool any = std::getenv("NOTSA_BOOTLOG_MOVLIST2") != nullptr;
    if (!any || !g_recording || !Ml173File()) return false;
    static const auto ranges = Boot30Ranges("NOTSA_BOOTLOG_MOVLIST2_REC", "2900-3530");
    return Boot30In(ranges, LoadLogRecFrame());
}
static bool Ml173Want(const CEntity* e) {
    if (!e) return false;
    if (e->GetIsTypePed()) { const auto* p = static_cast<const CPed*>(e); return p == FindPlayerPed(-1) || Ch69Slot(p) == 9; }
    if (e->GetIsTypeVehicle()) return e->m_nModelIndex == 609;
    return false;
}
static int s_ml173Seq = 0, s_ml173SeqFr = -1;
static FILE* Ml173Head(const char* tag) {
    FILE* h = Ml173File(); const int r = LoadLogRecFrame(); if (r != s_ml173SeqFr) { s_ml173SeqFr = r; s_ml173Seq = 0; }
    std::fprintf(h, "ml2.%s rec=%d fc=%u seq=%d", tag, r, (unsigned)CTimer::GetFrameCounter(), s_ml173Seq++);
    return h;
}
static void Ml173Idx(const CEntity* e, int& idx, int& n) { idx = -1; n = 0; for (auto* x : CWorld::ms_listMovingEntityPtrs) { if (x == (const void*)e) idx = n; n++; } }
static void Ml173Ent(FILE* h, const CEntity* e) {
    if (e->GetIsTypePed()) {
        const auto* p = static_cast<const CPed*>(e);
        std::fprintf(h, " ent=ped slot=%d model=%d handle=%d%s ptr=%p", Ch69Slot(p), (int)p->m_nModelIndex, Mv158Handle(p), p == FindPlayerPed(-1) ? " PLAYER" : "", (const void*)e);
    } else {
        const auto* v = static_cast<const CVehicle*>(e); auto* pool = GetVehiclePool();
        std::fprintf(h, " ent=veh slot=%d model=%d handle=%d ptr=%p", pool ? (int)pool->GetIndex(const_cast<CVehicle*>(v)) : -1, (int)e->m_nModelIndex, Mv158Handle(e), (const void*)e);
    }
}
Ml173Scope::Ml173Scope(const char* o, const CEntity* ent) : e(ent), op(o) {
    if (!Ml173Win() || !Ml173Want(ent)) return;
    on = true; Ml173Idx(ent, idx0, n0);
}
#ifdef _MSC_VER
__declspec(noinline)
#endif
Ml173Scope::~Ml173Scope() {
    if (!on) return;
    int idx1, n1; Ml173Idx(e, idx1, n1);
    FILE* h = Ml173Head("op"); std::fprintf(h, " op=%s", op); Ml173Ent(h, e);
    const auto* ph = e->GetIsTypePhysical() ? static_cast<const CPhysical*>(e) : nullptr;
    std::fprintf(h, " idxBefore=%d nBefore=%d idxAfter=%d nAfter=%d movLink=%p static=%d waitCol=%d callers=", idx0, n0, idx1, n1, ph ? (const void*)ph->m_pMovingList : nullptr, ph ? (int)ph->m_bIsStatic : -1, ph ? (int)ph->m_bIsStaticWaitingForCollision : -1);
#ifdef _WIN32
    static const uintptr_t base = (uintptr_t)&StableId;
    void* bt[8] = {}; const USHORT n = RtlCaptureStackBackTrace(1, 6, bt, nullptr); // [0] = the instrumented function's caller chain starts after this destructor frame
    for (USHORT i = 0; i < n; i++) std::fprintf(h, "%s%llx", i ? "," : "", (unsigned long long)((uintptr_t)bt[i] - base));
#endif
    std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog173Snap(const char* tag) {
    if (!Ml173Win()) return;
    const CPed* pl = FindPlayerPed(-1);
    int n = 0, iPl = -1, i9 = -1, i609 = -1, m9 = -1; int k = 0;
    for (auto* x : CWorld::ms_listMovingEntityPtrs) {
        const CEntity* e = x;
        if (e) {
            if (e == (const void*)pl) iPl = k;
            if (e->GetIsTypePed() && Ch69Slot(static_cast<const CPed*>(e)) == 9) { i9 = k; m9 = (int)e->m_nModelIndex; }
            if (e->GetIsTypeVehicle() && e->m_nModelIndex == 609 && i609 < 0) i609 = k;
        }
        k++;
    }
    n = k;
    FILE* h = Ml173Head("snap"); std::fprintf(h, " when=%s n=%d player@%d slot9@%d(model %d) car609@%d\n", tag, n, iPl, i9, m9, i609); std::fflush(h);
}
// BOOTLOG183 TRAILERFORCE (log only, off by default, pure reads). NOTSA_BOOTLOG_TRAILERFORCE=<file>, _REC (default 7765-7765), _MODEL (default 584). See statehash.h.
static FILE* Tf183File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_TRAILERFORCE", f, init); }
static const CEntity* s_tf183Veh = nullptr; static const char* s_tf183Tag = "-"; static int s_tf183Idx = -1;
static int s_tf183Seq = 0, s_tf183SeqFr = -1;
static bool Tf183Gate(const CEntity* veh) {
    static const bool any = std::getenv("NOTSA_BOOTLOG_TRAILERFORCE") != nullptr;
    if (!any || !veh || !g_recording || !Tf183File() || !veh->GetIsTypeVehicle()) return false;
    static const int model = [] { const char* e = std::getenv("NOTSA_BOOTLOG_TRAILERFORCE_MODEL"); return e && *e ? std::atoi(e) : 584; }();
    if ((int)veh->m_nModelIndex != model) return false;
    static const auto rec = Boot30Ranges("NOTSA_BOOTLOG_TRAILERFORCE_REC", "7765-7765");
    return Boot30In(rec, LoadLogRecFrame());
}
static FILE* Tf183Head(const char* kind, const char* tag, int idx) {
    FILE* h = Tf183File(); const int r = LoadLogRecFrame(); if (r != s_tf183SeqFr) { s_tf183SeqFr = r; s_tf183Seq = 0; }
    std::fprintf(h, "tf.%s rec=%d fc=%u seq=%d tag=%s idx=%d veh=%s", kind, r, (unsigned)CTimer::GetFrameCounter(), s_tf183Seq++, tag, idx, Pcm74Ent(s_tf183Veh));
    return h;
}
static void Tf183Mvtv(FILE* h, const char* pre, const CEntity* e) {
    const auto* p = static_cast<const CPhysical*>(e);
    char n[16]; std::snprintf(n, sizeof n, "%smv", pre); Boot30V(h, n, p->m_vecMoveSpeed);
    std::snprintf(n, sizeof n, "%stv", pre); Boot30V(h, n, p->m_vecTurnSpeed);
}
void BootLog183Entry(const CEntity* trailer) {
    if (s_tf183Veh != trailer) return;
    const auto* t = static_cast<const CTrailer*>(trailer);
    FILE* h = Tf183Head("entry", "trailer.ctl.entry", -1);
    for (size_t i = 0; i < t->m_supportRatios.size(); i++) { char n[16]; std::snprintf(n, sizeof n, "supRatio%d", (int)i); Boot30F(h, n, t->m_supportRatios[i]); }
    Boot30F(h, "towedRatio2", t->m_fTrailerTowedRatio2); Boot30F(h, "towedRatio", t->m_fTrailerTowedRatio);
    std::fprintf(h, " status=%d towing=%s", (int)t->GetStatus(), Pcm74Ent(t->m_pTowingVehicle));
    Tf183Mvtv(h, "", trailer); std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog183Mark(const CEntity* self, const char* tag, int idx) {
    if (!s_tf183Veh || s_tf183Veh != self) return;
    FILE* h = Tf183Head("mark", tag, idx);
    const auto* t = static_cast<const CAutomobile*>(self);
    for (int i = 0; i < 4; i++) { char n[8]; std::snprintf(n, sizeof n, "comp%d", i); Boot30F(h, n, t->m_fWheelsSuspensionCompression[i]); }
    Tf183Mvtv(h, "", self); std::fprintf(h, "\n"); std::fflush(h);
}
Tf183Scope::Tf183Scope(const char* t, const CEntity* e) : on(Tf183Gate(e)), prev(s_tf183Veh), tag(t) {
    if (!on) return;
    s_tf183Veh = e; FILE* h = Tf183Head("ctx.in", t, -1); Tf183Mvtv(h, "", e); std::fprintf(h, "\n"); std::fflush(h);
}
Tf183Scope::~Tf183Scope() {
    if (!on) return;
    FILE* h = Tf183Head("ctx.out", tag, -1); Tf183Mvtv(h, "", s_tf183Veh); std::fprintf(h, "\n"); std::fflush(h);
    s_tf183Veh = prev;
}
Tf183Call::Tf183Call(const CEntity* v, const char* t, int i) : on(s_tf183Veh && s_tf183Veh == v), tag(t), idx(i), e(v), prevTag(s_tf183Tag), prevIdx(s_tf183Idx) {
    if (!on) return;
    s_tf183Tag = t; s_tf183Idx = i;
    FILE* h = Tf183Head("call.in", t, i); Tf183Mvtv(h, "", v); std::fprintf(h, "\n"); std::fflush(h);
}
Tf183Call::~Tf183Call() {
    if (!on) return;
    FILE* h = Tf183Head("call.out", tag, idx); Tf183Mvtv(h, "", e); std::fprintf(h, "\n"); std::fflush(h);
    s_tf183Tag = prevTag; s_tf183Idx = prevIdx;
}
Tf183Op::Tf183Op(const CEntity* tg, const char* k, const CVector& force, const CVector* point) : on(s_tf183Veh != nullptr), target(tg), kind(k) {
    if (!on) return;
    f[0] = force.x; f[1] = force.y; f[2] = force.z;
    if (point) { p[0] = point->x; p[1] = point->y; p[2] = point->z; }
}
Tf183Op::~Tf183Op() {
    if (!on || !s_tf183Veh) return;
    FILE* h = Tf183Head("op", s_tf183Tag, s_tf183Idx);
    std::fprintf(h, " kind=%s target=%s", kind, Pcm74Ent(target));
    Boot30V(h, "force", CVector{ f[0], f[1], f[2] }); Boot30V(h, "point", CVector{ p[0], p[1], p[2] });
    Tf183Mvtv(h, "tgt.", target);
    if (target != s_tf183Veh) Tf183Mvtv(h, "trl.", s_tf183Veh);
    std::fprintf(h, "\n"); std::fflush(h);
}
// BOOTLOG184 GUNBONE (log only, off by default, pure reads). NOTSA_BOOTLOG_GUNBONE=<file>, _FC (default 9241; fc in [FC-3, FC]), _PED (default 291, ped pool slot). See statehash.h.
static FILE* Gb184File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_GUNBONE", f, init); }
bool BootLog184On(const CEntity* ped) {
    static const bool any = std::getenv("NOTSA_BOOTLOG_GUNBONE") != nullptr;
    if (!any || !ped || !g_recording || !Gb184File() || !ped->GetIsTypePed()) return false;
    static const int fc = [] { const char* e = std::getenv("NOTSA_BOOTLOG_GUNBONE_FC"); return e && *e ? std::atoi(e) : 9241; }();
    static const int slot = [] { const char* e = std::getenv("NOTSA_BOOTLOG_GUNBONE_PED"); return e && *e ? std::atoi(e) : 291; }();
    const int cur = (int)CTimer::GetFrameCounter();
    if (cur < fc - 3 || cur > fc) return false;
    return (int)ped->m_nModelIndex == slot; // "ped 291" in the TS notes is the model index (pool slot 6), see bl.entry firedBy=ped:6:291
}
static int s_gb184Seq = 0, s_gb184SeqFc = -1;
static FILE* Gb184Head(const char* tag, const CEntity* ped) {
    FILE* h = Gb184File(); const unsigned fc = (unsigned)CTimer::GetFrameCounter(); if ((int)fc != s_gb184SeqFc) { s_gb184SeqFc = (int)fc; s_gb184Seq = 0; }
    std::fprintf(h, "gb.%s rec=%d fc=%u seq=%d rand=%llu ped=%s", tag, LoadLogRecFrame(), fc, s_gb184Seq++, (unsigned long long)RandCountNow(), Pcm74Ent(ped));
    return h;
}
void BootLog184Anim(const CEntity* ped, const void* task, const char* tag) {
    if (!BootLog184On(ped)) return;
    auto* p = static_cast<CPed*>(const_cast<CEntity*>(ped)); const auto* t = static_cast<const CTaskSimpleUseGun*>(task);
    FILE* h = Gb184Head("anim", ped); std::fprintf(h, " where=%s taskAnim=%p", tag, (const void*)t->m_Anim);
    std::fprintf(h, " pedIK.yaw/pitch/roll/slopeP/slopeR:"); Boot30F(h, "yaw", p->m_pedIK.m_TorsoOrient.m_fYaw); Boot30F(h, "pitch", p->m_pedIK.m_TorsoOrient.m_fPitch); Boot30F(h, "roll", p->m_pedIK.m_fBodyRoll);
    std::fprintf(h, " ikFlags=%x gunReached=%d torso=%d useArm=%d everything=%d armIK=%d lookIK=%d cmd=%d last=%d\n", (unsigned)p->m_pedIK.m_nFlags, (int)p->m_pedIK.bGunReachedTarget, (int)p->m_pedIK.bTorsoUsed, (int)p->m_pedIK.bUseArm, (int)p->m_pedIK.bEverythingUsed, (int)t->m_IsArmIKInUse, (int)t->m_IsLookIKInUse, (int)t->m_NextCmd, (int)t->m_LastCmd);
    if (p->GetRwObject()) {
        int k = 0;
        for (auto* a = RpAnimBlendClumpGetFirstAssociation(p->GetRpClump()); a; a = RpAnimBlendGetNextAssociation(a), k++) {
            FILE* g = Gb184Head("anim.assoc", ped);
            std::fprintf(g, " where=%s k=%d assoc=%p isTaskAnim=%d id=%d flags=%x", tag, k, (const void*)a, (int)(a == t->m_Anim), (int)a->GetAnimId(), (unsigned)a->m_Flags);
            Boot30F(g, "blend", a->m_BlendAmount); Boot30F(g, "delta", a->m_BlendDelta); Boot30F(g, "time", a->m_CurrentTime); Boot30F(g, "speed", a->m_Speed); Boot30F(g, "timeStep", a->m_TimeStep);
            std::fprintf(g, "\n");
        }
    }
    std::fflush(h);
}
void BootLog184Fire(const CEntity* ped, const void* task, bool isLeftHand, const CVector& origin, const CVector& barrelPos, int facingL, int facingR, bool preRender) {
    if (!BootLog184On(ped)) return;
    const auto* p = static_cast<const CPed*>(ped);
    FILE* h = Gb184Head("firegun", ped);
    const int boneTag = isLeftHand ? (int)BONE_L_HAND : (int)BONE_R_HAND;
    int idx = -1; RwMatrix* m = nullptr;
    if (auto* hier = GetAnimHierarchyFromClump(p->GetRpClump())) { idx = (int)RpHAnimIDGetIndex(hier, boneTag); if (idx >= 0) m = &RpHAnimHierarchyGetMatrixArray(hier)[idx]; }
    std::fprintf(h, " left=%d preRender=%d boneTag=%d boneIdx=%d bCalledPreRender=%d", (int)isLeftHand, (int)preRender, boneTag, idx, (int)p->bCalledPreRender);
    if (m) { Boot30V(h, "b.right", CVector{ m->right.x, m->right.y, m->right.z }); Boot30V(h, "b.up", CVector{ m->up.x, m->up.y, m->up.z }); Boot30V(h, "b.at", CVector{ m->at.x, m->at.y, m->at.z }); Boot30V(h, "b.pos", CVector{ m->pos.x, m->pos.y, m->pos.z }); }
    Boot30V(h, "rayStart", origin); Boot30V(h, "barrel", barrelPos);
    if (p->m_matrix) { Boot30V(h, "ped.pos", p->m_matrix->GetPosition()); Boot30V(h, "ped.fwd", p->m_matrix->GetForward()); }
    std::fprintf(h, " facingL=%d facingR=%d\n", facingL, facingR);
    std::fflush(h);
    BootLog184Anim(ped, task, "firegun");
}
// BOOTLOG185 POPOPS (log only, off by default, pure reads). NOTSA_BOOTLOG_POPOPS=<file>, _REC (default 29120-29127). See statehash.h.
static FILE* Po185File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_POPOPS", f, init); }
static bool Po185On() {
    static const bool any = std::getenv("NOTSA_BOOTLOG_POPOPS") != nullptr;
    if (!any || !g_recording || !Po185File()) return false;
    static const auto rec = Boot30Ranges("NOTSA_BOOTLOG_POPOPS_REC", "29120-29127");
    return Boot30In(rec, LoadLogRecFrame());
}
static int s_po185Seq = 0, s_po185SeqFr = -1;
static std::vector<std::pair<char, const void*>> s_po185Pend;
static FILE* Po185Head(const char* tag) {
    FILE* h = Po185File(); const int r = LoadLogRecFrame(); if (r != s_po185SeqFr) { s_po185SeqFr = r; s_po185Seq = 0; }
    std::fprintf(h, "po.%s rec=%d fc=%u seq=%d rand=%llu", tag, r, (unsigned)CTimer::GetFrameCounter(), s_po185Seq++, (unsigned long long)RandCountNow());
    return h;
}
static int Po185Slot(char kind, const void* p) { return kind == 'P' ? (int)GetPedPool()->GetIndex(static_cast<CPed*>(const_cast<void*>(p))) : (int)GetVehiclePool()->GetIndex(static_cast<CVehicle*>(const_cast<void*>(p))); }
static void Po185Obj(FILE* h, char kind, const void* p) {
    const auto* e = static_cast<const CEntity*>(p);
    const CVector pos = e->GetPosition(); // non-virtual read, valid in a destroyed object
    int cb = -1; if (kind == 'P') cb = (int)static_cast<const CPed*>(p)->GetCreatedBy(); else cb = (int)static_cast<const CVehicle*>(p)->GetCreatedBy();
    std::fprintf(h, " model=%d createdBy=%d", (int)e->m_nModelIndex, cb); Boot30V(h, "pos", pos);
}
static void Po185Flush() {
    if (s_po185Pend.empty()) return;
    auto pend = std::move(s_po185Pend); s_po185Pend.clear();
    for (const auto& [k, p] : pend) {
        const int slot = Po185Slot(k, p);
        const bool live = k == 'P' ? !GetPedPool()->IsFreeSlotAtIndex(slot) : !GetVehiclePool()->IsFreeSlotAtIndex(slot);
        FILE* h = Po185Head("new.info"); std::fprintf(h, " kind=%c slot=%d live=%d", k, slot, (int)live);
        if (live) Po185Obj(h, k, p);
        std::fprintf(h, "\n"); std::fflush(h);
    }
}
void BootLog185New(char kind, const void* p) {
    if (!p || !Po185On()) return;
    Po185Flush();
    FILE* h = Po185Head("new"); std::fprintf(h, " kind=%c slot=%d", kind, Po185Slot(kind, p)); Fl165Callers(h, 2, 3); std::fprintf(h, "\n"); std::fflush(h);
    s_po185Pend.emplace_back(kind, p);
}
void BootLog185Del(char kind, const void* p) {
    if (!p || !Po185On()) return;
    Po185Flush();
    FILE* h = Po185Head("del"); std::fprintf(h, " kind=%c slot=%d", kind, Po185Slot(kind, p)); Po185Obj(h, kind, p); Fl165Callers(h, 2, 3); std::fprintf(h, "\n"); std::fflush(h);
}
static void Po185Frame1(const char* at) {
    if (!Po185On()) return;
    Po185Flush();
    auto firstFree = [](auto* pl) { for (int i = 0; i < (int)pl->GetSize(); i++) if (pl->IsFreeSlotAtIndex(i)) return i; return -1; };
    auto* pp = GetPedPool(); auto* vp = GetVehiclePool();
    FILE* h = Po185Head("frame"); std::fprintf(h, " at=%s pedUsed=%d pedFirstFree=%d pedSize=%d vehUsed=%d vehFirstFree=%d vehSize=%d\n", at, (int)pp->GetNoOfUsedSpaces(), firstFree(pp), (int)pp->GetSize(), (int)vp->GetNoOfUsedSpaces(), firstFree(vp), (int)vp->GetSize());
    std::fflush(h);
}
Po185Frame::Po185Frame() { Po185Frame1("entry"); }
Po185Frame::~Po185Frame() { Po185Frame1("exit"); }
// BOOTLOG188 FRAMELTM (log only, off by default, pure reads). NOTSA_BOOTLOG_FRAMELTM=<file>, _FC (default 8700-8730), _REC (default 0-110). See statehash.h.
static FILE* Fr188File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_FRAMELTM", f, init); }
static bool Fr188Win() {
    if (!g_recording || !Fr188File()) return false;
    static const auto fcR = Boot30Ranges("NOTSA_BOOTLOG_FRAMELTM_FC", "8700-8730");
    static const auto recR = Boot30Ranges("NOTSA_BOOTLOG_FRAMELTM_REC", "0-110");
    return Boot30In(fcR, (int)CTimer::GetFrameCounter()) || Boot30In(recR, LoadLogRecFrame());
}
static bool Fr188IsVeh(const void* p) { auto* pool = GetVehiclePool(); return p && pool && pool->IsPtrFromPool(reinterpret_cast<const CVehicle*>(p)); }
static const CAutomobile* Fr188Auto(const CVehicle* v) { return v && (v->m_nVehicleType == VEHICLE_TYPE_AUTOMOBILE || v->m_nVehicleType == VEHICLE_TYPE_TRAILER) ? static_cast<const CAutomobile*>(v) : nullptr; }
static RwFrame* Fr188ClumpFrame(const CVehicle* v) { return v && v->GetRwObject() ? RpClumpGetFrame(v->GetRpClump()) : nullptr; }
// owner vehicle of a frame (its hierarchy root is the vehicle's clump frame, or the frame is one of its car nodes); node: -2 clump root, -3 other frame of the clump, >= 0 car node index
static const CVehicle* Fr188Owner(const RwFrame* f, int* node) {
    auto* pool = GetVehiclePool(); if (!pool || !f) return nullptr;
    for (size_t i = 0, sz = (size_t)pool->GetSize(); i < sz; i++) {
        auto* v = pool->GetAt(i); if (!v) continue;
        RwFrame* cf = Fr188ClumpFrame(v); if (!cf) continue;
        if (const CAutomobile* a = Fr188Auto(v)) for (int n = 0; n < CAR_NUM_NODES; n++) if (a->m_aCarNodes[n] == f) { *node = n; return v; }
        if (cf == f) { *node = -2; return v; }
        if (f->root == cf) { *node = -3; return v; }
    }
    return nullptr;
}
static void Fr188Head(FILE* h, const char* tag) { std::fprintf(h, "%s fc=%u rec=%d", tag, (unsigned)CTimer::GetFrameCounter(), LoadLogRecFrame()); }
static void Fr188Fr(FILE* h, const char* n, const RwFrame* f) {
    if (!f) { std::fprintf(h, " %s=null", n); return; }
    char b[32];
    std::snprintf(b, sizeof b, "%s.mat", n); Boot30V(h, b, CVector(f->matrix.pos.x, f->matrix.pos.y, f->matrix.pos.z));
    std::snprintf(b, sizeof b, "%s.ltm", n); Boot30V(h, b, CVector(f->ltm.pos.x, f->ltm.pos.y, f->ltm.pos.z)); // cached LTM field, read directly (no sync)
    std::fprintf(h, " %s.flags=%02x %s.rootflags=%02x", n, (unsigned)f->object.privateFlags, n, f->root ? (unsigned)f->root->object.privateFlags : 0u);
}
static void Fr188Veh(FILE* h, const CVehicle* v) {
    std::fprintf(h, " veh=%d:%d ref=%d", (int)GetVehiclePool()->GetIndex(const_cast<CVehicle*>(v)), (int)v->m_nModelIndex, (int)GetVehiclePool()->GetRef(const_cast<CVehicle*>(v)));
    if (v->m_matrix) Boot30V(h, "entpos", v->m_matrix->GetPosition());
    Fr188Fr(h, "clump", Fr188ClumpFrame(v));
    if (const CAutomobile* a = Fr188Auto(v)) Fr188Fr(h, "miscA", a->m_aCarNodes[CAR_MISC_A]);
}
static const char* Fr188NodeName(int node, char* b, size_t n) { if (node == -2) return "clumpRoot"; if (node == -3) return "clumpOther"; if (node == (int)CAR_MISC_A) return "MISC_A"; std::snprintf(b, n, "node%d", node); return b; }
static struct Fr188PreT { bool on = false; const CVehicle* v = nullptr; int node = 0; uint8_t ff = 0, rf = 0; CVector ltm{}; } g_fr188Pre;
static void Fr188FrameHook(int kind, void* vf, int phase) {
    auto* f = static_cast<RwFrame*>(vf);
    if (phase == 0) {
        g_fr188Pre.on = false;
        if (!f || !Fr188Win()) return;
        int node = 0; const CVehicle* v = Fr188Owner(f, &node); if (!v) return;
        g_fr188Pre.on = true; g_fr188Pre.v = v; g_fr188Pre.node = node; g_fr188Pre.ff = f->object.privateFlags; g_fr188Pre.rf = f->root ? f->root->object.privateFlags : 0;
        g_fr188Pre.ltm = CVector(f->ltm.pos.x, f->ltm.pos.y, f->ltm.pos.z);
        return;
    }
    if (!g_fr188Pre.on) return;
    g_fr188Pre.on = false;
    const auto& p = g_fr188Pre; char nb[16];
    const bool miscA = p.node == (int)CAR_MISC_A;
    if (kind == 1) {
        const bool refreshed = (p.rf & rw::Frame::HIERARCHYSYNCLTM) != 0;
        if (!miscA && !refreshed) return;
        FILE* h = Fr188File(); Fr188Head(h, "fl.getltm"); std::fprintf(h, " node=%s refreshed=%d preFlags=%02x preRootFlags=%02x", Fr188NodeName(p.node, nb, sizeof nb), (int)refreshed, (unsigned)p.ff, (unsigned)p.rf);
        Boot30V(h, "ltmPre", p.ltm); Fr188Veh(h, p.v); Fl165Callers(h, 2, 8); std::fprintf(h, "\n"); std::fflush(h);
    } else {
        const bool root = p.node == -2;
        if (!miscA && !root && p.rf != 0) return;
        FILE* h = Fr188File(); Fr188Head(h, "fl.updobj"); std::fprintf(h, " node=%s preFlags=%02x preRootFlags=%02x", Fr188NodeName(p.node, nb, sizeof nb), (unsigned)p.ff, (unsigned)p.rf);
        Fr188Veh(h, p.v); Fl165Callers(h, 2, 8); std::fprintf(h, "\n"); std::fflush(h);
    }
}
static std::vector<const CVehicle*> g_fr188Sync;
static void Fr188SyncHook(int phase) {
    if (phase == 0) {
        g_fr188Sync.clear();
        if (!Fr188Win()) return;
        auto* pool = GetVehiclePool(); if (!pool) return;
        for (size_t i = 0, sz = (size_t)pool->GetSize(); i < sz; i++) {
            auto* v = pool->GetAt(i); if (!v) continue;
            RwFrame* cf = Fr188ClumpFrame(v); if (!cf || !(cf->object.privateFlags & rw::Frame::HIERARCHYSYNC)) continue;
            g_fr188Sync.push_back(v);
            FILE* h = Fr188File(); Fr188Head(h, "fl.sync.pre"); Fr188Veh(h, v); Fl165Callers(h, 2, 6); std::fprintf(h, "\n"); std::fflush(h);
        }
        return;
    }
    for (const CVehicle* v : g_fr188Sync) { FILE* h = Fr188File(); Fr188Head(h, "fl.sync.post"); Fr188Veh(h, v); std::fprintf(h, "\n"); std::fflush(h); }
    g_fr188Sync.clear();
}
static const bool s_fr188Install = [] { if (std::getenv("NOTSA_BOOTLOG_FRAMELTM")) { g_fl188FrameHook = &Fr188FrameHook; g_fl188SyncHook = &Fr188SyncHook; } return true; }();
Fr188TowScope::Fr188TowScope(const char* f, const CEntity* ent, const CEntity* attachTo, const CVector& o) : on(Fr188Win() && Fr188IsVeh(ent)), fn(f), e(ent), out(&o) {
    if (!on) return;
    FILE* h = Fr188File(); Fr188Head(h, "fl.tow.in"); std::fprintf(h, " fn=%s attachTo=%s", f, Pcm74Ent(attachTo)); Fr188Veh(h, static_cast<const CVehicle*>(ent)); Fl165Callers(h, 2, 8); std::fprintf(h, "\n"); std::fflush(h);
}
Fr188TowScope::~Fr188TowScope() {
    if (!on) return;
    FILE* h = Fr188File(); Fr188Head(h, "fl.tow.out"); std::fprintf(h, " fn=%s", fn); Boot30V(h, "result", *out); Fr188Veh(h, static_cast<const CVehicle*>(e)); std::fprintf(h, "\n"); std::fflush(h);
}
Fr188EntScope::Fr188EntScope(const char* t, const CEntity* ent) : on(Fr188Win() && Fr188IsVeh(ent)), tag(t), e(ent) {
    if (!on) return;
    FILE* h = Fr188File(); Fr188Head(h, "fl.ent"); std::fprintf(h, " ev=%s.enter", t); Fr188Veh(h, static_cast<const CVehicle*>(ent)); Fl165Callers(h, 2, 8); std::fprintf(h, "\n"); std::fflush(h);
}
Fr188EntScope::~Fr188EntScope() {
    if (!on) return;
    FILE* h = Fr188File(); Fr188Head(h, "fl.ent"); std::fprintf(h, " ev=%s.exit", tag); Fr188Veh(h, static_cast<const CVehicle*>(e)); std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog188Ev(const void* p, const char* tag, float a, float b, float c) {
    if (!Fr188Win() || !Fr188IsVeh(p)) return;
    FILE* h = Fr188File(); Fr188Head(h, "fl.ent"); std::fprintf(h, " ev=%s args=%08x,%08x,%08x/%.9g,%.9g,%.9g", tag, std::bit_cast<uint32_t>(a), std::bit_cast<uint32_t>(b), std::bit_cast<uint32_t>(c), (double)a, (double)b, (double)c);
    Fr188Veh(h, reinterpret_cast<const CVehicle*>(p)); Fl165Callers(h, 2, 8); std::fprintf(h, "\n"); std::fflush(h);
}
// BOOTLOG189 FRUSTUM (log only, off by default, pure reads): NOTSA_BOOTLOG_FRUSTUM=<file>, _REC (default 0-3,26290-26295). See statehash.h.
static FILE* Fq189File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_FRUSTUM", f, init); }
static bool Fq189Win() {
    if (!Fq189File()) return false;
    static const auto recR = Boot30Ranges("NOTSA_BOOTLOG_FRUSTUM_REC", "0-3,26290-26295");
    return g_recording && Boot30In(recR, LoadLogRecFrame());
}
static void Fq189Head(FILE* h, const char* tag) { std::fprintf(h, "%s fc=%u rec=%d", tag, (unsigned)CTimer::GetFrameCounter(), LoadLogRecFrame()); }
static void Fq189Env(FILE* h) {
    std::fprintf(h, " maxW=%d maxH=%d aspect=%08x/%.9g fov=%08x/%.9g wsFront=%d wsCam=%d", (int)RsGlobal.maximumWidth, (int)RsGlobal.maximumHeight, std::bit_cast<uint32_t>(CDraw::GetAspectRatio()), (double)CDraw::GetAspectRatio(),
        std::bit_cast<uint32_t>(CDraw::GetFOV()), (double)CDraw::GetFOV(), (int)FrontEndMenuManager.m_bWidescreenOn, (int)TheCamera.m_bWideScreenOn);
    if (RwCamera* rc = Scene.m_pRwCamera) {
        const float vx = rc->viewWindow.x, vy = rc->viewWindow.y;
        std::fprintf(h, " vw=%08x,%08x/%.9g,%.9g near=%08x/%.9g far=%08x/%.9g proj=%d", std::bit_cast<uint32_t>(vx), std::bit_cast<uint32_t>(vy), (double)vx, (double)vy,
            std::bit_cast<uint32_t>(rc->nearPlane), (double)rc->nearPlane, std::bit_cast<uint32_t>(rc->farPlane), (double)rc->farPlane, (int)rc->projection);
        std::fprintf(h, " fb=%dx%d zb=%dx%d", rc->frameBuffer ? (int)rc->frameBuffer->width : -1, rc->frameBuffer ? (int)rc->frameBuffer->height : -1, rc->zBuffer ? (int)rc->zBuffer->width : -1, rc->zBuffer ? (int)rc->zBuffer->height : -1);
    }
    int ww = -1, wh = -1; Notsa189WinSize(&ww, &wh);
    std::fprintf(h, " window=%dx%d", ww, wh);
}
void BootLog189Frustum(const void* camp, bool mirror) {
    if (!Fq189Win()) return;
    static unsigned lastFc[2] = { ~0u, ~0u }; static int lastRec[2] = { -9, -9 };
    const int m = mirror ? 1 : 0; const unsigned fc = CTimer::GetFrameCounter();
    if (lastFc[m] == fc && lastRec[m] == LoadLogRecFrame()) return; // first call per frame per camera
    lastFc[m] = fc; lastRec[m] = LoadLogRecFrame();
    const auto& c = *static_cast<const CCamera*>(camp);
    FILE* h = Fq189File(); Fq189Head(h, "fq.frustum"); std::fprintf(h, " cam=%p mirror=%d", camp, (int)mirror); Fq189Env(h);
    for (int i = 0; i < 4; i++) { char b[16]; std::snprintf(b, sizeof b, "n%d", i); Boot30V(h, b, c.m_avecFrustumNormals[i]); }
    const auto& n = c.m_avecFrustumNormals; // n0 = (c,-s,0), n2 = (0,-a*s,-a*c): aspect = n2.y/n0.y = -n2.z/n0.x
    const float effY = n[0].y != 0.f ? n[2].y / n[0].y : 0.f, effZ = n[0].x != 0.f ? -n[2].z / n[0].x : 0.f;
    std::fprintf(h, " effAspect.y=%08x/%.9g effAspect.z=%08x/%.9g", std::bit_cast<uint32_t>(effY), (double)effY, std::bit_cast<uint32_t>(effZ), (double)effZ);
    if (RwCamera* rc = Scene.m_pRwCamera) for (int i = 0; i < 6; i++) { const auto& p = rc->frustumPlanes[i].plane; std::fprintf(h, " rwpl%d=%08x,%08x,%08x,%08x/%.9g,%.9g,%.9g,%.9g", i, std::bit_cast<uint32_t>(p.normal.x), std::bit_cast<uint32_t>(p.normal.y), std::bit_cast<uint32_t>(p.normal.z), std::bit_cast<uint32_t>(p.distance), (double)p.normal.x, (double)p.normal.y, (double)p.normal.z, (double)p.distance); }
    std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog189Write(const char* what, int a, int b, float f) { // every write of RsGlobal.maximumWidth/Height (a,b) and CDraw::ms_fAspectRatio (f), from startup (no window); later AdvanceClock writes only when the value changes
    FILE* h = Fq189File(); if (!h) return;
    static int s_n = 0; if (s_n++ > 3000) return;
    Fq189Head(h, "fq.write"); std::fprintf(h, " what=%s a=%d b=%d f=%08x/%.9g", what, a, b, std::bit_cast<uint32_t>(f), (double)f); Fq189Env(h); Fl165Callers(h, 2, 3); std::fprintf(h, "\n"); std::fflush(h);
}
static void Fq189ViewWindow(const void* cam, float x, float y) {
    FILE* h = Fq189File(); if (!h) return;
    static int s_n = 0; if (s_n++ > 3000) return;
    Fq189Head(h, "fq.viewwindow"); std::fprintf(h, " rwcam=%p scene=%d set=%08x,%08x/%.9g,%.9g", cam, (int)(cam == (const void*)Scene.m_pRwCamera), std::bit_cast<uint32_t>(x), std::bit_cast<uint32_t>(y), (double)x, (double)y); Fq189Env(h); Fl165Callers(h, 2, 3); std::fprintf(h, "\n"); std::fflush(h);
}
static const bool s_fq189Install = [] { if (std::getenv("NOTSA_BOOTLOG_FRUSTUM")) { g_fq189VwHook = &Fq189ViewWindow; } return true; }();
// BOOTLOG190 ARMIK (log only, off by default, pure reads). NOTSA_BOOTLOG_ARMIK=<file>, _FC (default 9239-9242), _MODEL (default 291), _SLOT (pool slot, default 6, -1 any), _BN (fc of the 32-matrix dump, default 9241). See statehash.h.
static FILE* Ak190File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_ARMIK", f, init); }
static bool Ak190Gate(const CEntity* e) {
    if (!e || !g_recording || !Ak190File() || !e->GetIsTypePed()) return false;
    static const auto fcR = Boot30Ranges("NOTSA_BOOTLOG_ARMIK_FC", "9239-9242");
    static const int model = [] { const char* s = std::getenv("NOTSA_BOOTLOG_ARMIK_MODEL"); return s && *s ? std::atoi(s) : 291; }();
    static const int slot = [] { const char* s = std::getenv("NOTSA_BOOTLOG_ARMIK_SLOT"); return s && *s ? std::atoi(s) : 6; }();
    if (!Boot30In(fcR, (int)CTimer::GetFrameCounter())) return false;
    if ((int)e->m_nModelIndex != model) return false;
    return slot < 0 || Ch69Slot(static_cast<const CPed*>(e)) == slot;
}
bool BootLog190On(const CEntity* ped) { return Ak190Gate(ped); }
static const int s_ak190Nodes[7] = { BONE_PELVIS, BONE_SPINE, BONE_SPINE1, BONE_R_CLAVICLE, BONE_R_UPPER_ARM, BONE_R_FORE_ARM, BONE_R_HAND };
static const char* const s_ak190Names[7] = { "pelvis", "spine", "spine1", "rclav", "rupper", "rfore", "rhand" };
static uint32_t s_ak190LtmLh = 0; static bool s_ak190LtmValid = false;
static RpHAnimHierarchy* Ak190Hier(CPed* p) { return p->GetRpClump() ? GetAnimHierarchyFromClump(p->GetRpClump()) : nullptr; }
static uint32_t Ak190LocalHash(CPed* p) { // FNV-1a over q + t of every local keyframe: LTM is stale iff this differs from the hash it was built from
    auto* hier = Ak190Hier(p); if (!hier || !p->GetRwObject()) return 0;
    auto& bd = p->GetAnimBlendData(); const auto* fr = bd.GetFrames();
    const int n = std::min((int)hier->numNodes, (int)bd.m_NumFrameData);
    uint32_t hs = 2166136261u;
    for (int i = 0; i < n; i++) {
        if (!fr[i].KeyFrame) continue;
        const uint32_t* w = reinterpret_cast<const uint32_t*>(&fr[i].KeyFrame->q); // imag.x, y, z, pad?, real: hash the 4 quaternion floats by name below
        (void)w;
        const float v[7] = { fr[i].KeyFrame->q.imag.x, fr[i].KeyFrame->q.imag.y, fr[i].KeyFrame->q.imag.z, fr[i].KeyFrame->q.real, fr[i].KeyFrame->t.x, fr[i].KeyFrame->t.y, fr[i].KeyFrame->t.z };
        for (const float f : v) { const uint32_t u = std::bit_cast<uint32_t>(f); for (int b = 0; b < 4; b++) { hs ^= (u >> (8 * b)) & 0xFF; hs *= 16777619u; } }
    }
    return hs;
}
static int s_ak190Seq = 0, s_ak190SeqFc = -1;
static void Ak190Head(FILE* h, const char* what, const char* tag) {
    const int fc = (int)CTimer::GetFrameCounter(); if (fc != s_ak190SeqFc) { s_ak190SeqFc = fc; s_ak190Seq = 0; }
    std::fprintf(h, "%s %s fc=%d rec=%d seq=%d", what, tag, fc, LoadLogRecFrame(), s_ak190Seq++);
}
void BootLog190Row(const CEntity* e, const char* tag, const char* fmt, ...) {
    if (!Ak190Gate(e)) return;
    CPed* p = const_cast<CPed*>(static_cast<const CPed*>(e)); FILE* h = Ak190File();
    Ak190Head(h, "ak.row", tag);
    const uint32_t lh = Ak190LocalHash(p);
    std::fprintf(h, " ped=%d:%d bCalledPreRender=%d updMat=%d pos=%08x,%08x,%08x rot=%08x torso=%08x,%08x ikFlags=%x bodyRoll=%08x slope=%08x,%08x lh=%08x ltmLh=%08x stale=%d", Ch69Slot(p), (int)p->m_nModelIndex, (int)p->bCalledPreRender, (int)p->bUpdateMatricesRequired,
        std::bit_cast<uint32_t>(p->GetPosition().x), std::bit_cast<uint32_t>(p->GetPosition().y), std::bit_cast<uint32_t>(p->GetPosition().z), std::bit_cast<uint32_t>(p->m_fCurrentRotation),
        std::bit_cast<uint32_t>(p->m_pedIK.m_TorsoOrient.m_fYaw), std::bit_cast<uint32_t>(p->m_pedIK.m_TorsoOrient.m_fPitch), (unsigned)p->m_pedIK.m_nFlags, std::bit_cast<uint32_t>(p->m_pedIK.m_fBodyRoll), std::bit_cast<uint32_t>(p->m_pedIK.m_fSlopePitch), std::bit_cast<uint32_t>(p->m_pedIK.m_fSlopeRoll),
        lh, s_ak190LtmLh, (int)(!s_ak190LtmValid || lh != s_ak190LtmLh));
    if (auto* hier = Ak190Hier(p); hier && p->GetRwObject()) {
        auto& bd = p->GetAnimBlendData(); const auto* fr = bd.GetFrames();
        for (int k = 0; k < 7; k++) {
            const int idx = RpHAnimIDGetIndex(hier, s_ak190Nodes[k]);
            if (idx < 0 || idx >= (int)bd.m_NumFrameData || !fr[idx].KeyFrame) { std::fprintf(h, " L.%s=-", s_ak190Names[k]); continue; }
            const auto& kf = *fr[idx].KeyFrame;
            std::fprintf(h, " L.%s[%d]=%08x,%08x,%08x,%08x|%08x,%08x,%08x", s_ak190Names[k], idx, std::bit_cast<uint32_t>(kf.q.imag.x), std::bit_cast<uint32_t>(kf.q.imag.y), std::bit_cast<uint32_t>(kf.q.imag.z), std::bit_cast<uint32_t>(kf.q.real),
                std::bit_cast<uint32_t>(kf.t.x), std::bit_cast<uint32_t>(kf.t.y), std::bit_cast<uint32_t>(kf.t.z));
        }
    }
    if (fmt && *fmt) { std::fputc(' ', h); va_list ap; va_start(ap, fmt); std::vfprintf(h, fmt, ap); va_end(ap); }
    Fl165Callers(h, 2, 4); std::fputc('\n', h); std::fflush(h);
}
void BootLog190Ltm(const CEntity* e, const char* tag) {
    if (!Ak190Gate(e)) return;
    CPed* p = const_cast<CPed*>(static_cast<const CPed*>(e)); FILE* h = Ak190File(); auto* hier = Ak190Hier(p); if (!hier) return;
    const RwMatrix* arr = RpHAnimHierarchyGetMatrixArray(hier);
    for (int k = 0; k < 7; k++) {
        const int idx = RpHAnimIDGetIndex(hier, s_ak190Nodes[k]); if (idx < 0 || idx >= (int)hier->numNodes) continue;
        const RwMatrix& m = arr[idx];
        Ak190Head(h, "ak.ltm", tag);
        std::fprintf(h, " node=%s boneTag=%d idx=%d r=%08x,%08x,%08x u=%08x,%08x,%08x a=%08x,%08x,%08x p=%08x,%08x,%08x\n", s_ak190Names[k], s_ak190Nodes[k], idx,
            std::bit_cast<uint32_t>(m.right.x), std::bit_cast<uint32_t>(m.right.y), std::bit_cast<uint32_t>(m.right.z), std::bit_cast<uint32_t>(m.up.x), std::bit_cast<uint32_t>(m.up.y), std::bit_cast<uint32_t>(m.up.z),
            std::bit_cast<uint32_t>(m.at.x), std::bit_cast<uint32_t>(m.at.y), std::bit_cast<uint32_t>(m.at.z), std::bit_cast<uint32_t>(m.pos.x), std::bit_cast<uint32_t>(m.pos.y), std::bit_cast<uint32_t>(m.pos.z));
    }
    std::fflush(h);
}
void BootLog190Chains(const CEntity* e, const char* tag) {
    if (!Ak190Gate(e)) return;
    FILE* h = Ak190File(); char head[96]; const int fc = (int)CTimer::GetFrameCounter();
    std::snprintf(head, sizeof head, "%s fc=%d rec=%d", tag, fc, LoadLogRecFrame());
    std::string out; Ak190ChainsOfPed(static_cast<const CPed*>(e), head, out);
    if (out.empty()) { std::fprintf(h, "ak.ikc %s none (no active IK chain of this ped)\n", head); } else { std::fputs(out.c_str(), h); }
    std::fflush(h);
}
void BootLog190Built(const CEntity* e) {
    if (!Ak190Gate(e)) return;
    s_ak190LtmLh = Ak190LocalHash(const_cast<CPed*>(static_cast<const CPed*>(e))); s_ak190LtmValid = true;
}
void BootLog190Fire(const CEntity* e, const char* tag, bool full) {
    if (!Ak190Gate(e)) return;
    BootLog190Row(e, tag, "FireGun/Fire entry: LTM below = what the muzzle / ray start reads");
    BootLog190Ltm(e, tag); BootLog190Chains(e, tag);
    static const int bnFc = [] { const char* s = std::getenv("NOTSA_BOOTLOG_ARMIK_BN"); return s && *s ? std::atoi(s) : 9241; }();
    if (!full || (int)CTimer::GetFrameCounter() != bnFc) return;
    CPed* p = const_cast<CPed*>(static_cast<const CPed*>(e)); FILE* h = Ak190File(); auto* hier = Ak190Hier(p); if (!hier) return;
    const RwMatrix* arr = RpHAnimHierarchyGetMatrixArray(hier); const int n = (int)hier->numNodes;
    std::fprintf(h, "ak.bn.begin %s fc=%d rec=%d numNodes=%d ped=%d:%d (BN = r,u,p of RpHAnimHierarchyGetMatrixArray[i]; BT = node bone tag; BA = at)\n", tag, (int)CTimer::GetFrameCounter(), LoadLogRecFrame(), n, Ch69Slot(p), (int)p->m_nModelIndex);
    for (int i = 0; i < n; i++) {
        const RwMatrix& m = arr[i];
        std::fprintf(h, "BN %d r=%08x,%08x,%08x u=%08x,%08x,%08x p=%08x,%08x,%08x\n", i, std::bit_cast<uint32_t>(m.right.x), std::bit_cast<uint32_t>(m.right.y), std::bit_cast<uint32_t>(m.right.z),
            std::bit_cast<uint32_t>(m.up.x), std::bit_cast<uint32_t>(m.up.y), std::bit_cast<uint32_t>(m.up.z), std::bit_cast<uint32_t>(m.pos.x), std::bit_cast<uint32_t>(m.pos.y), std::bit_cast<uint32_t>(m.pos.z));
    }
    for (int i = 0; i < n; i++) std::fprintf(h, "BT %d tag=%d\n", i, (int)hier->nodeInfo[i].id);
    for (int i = 0; i < n; i++) { const RwMatrix& m = arr[i]; std::fprintf(h, "BA %d a=%08x,%08x,%08x\n", i, std::bit_cast<uint32_t>(m.at.x), std::bit_cast<uint32_t>(m.at.y), std::bit_cast<uint32_t>(m.at.z)); }
    std::fprintf(h, "ak.bn.end\n"); std::fflush(h);
}
static CPed* Ak190FindPed() {
    static const int slot = [] { const char* s = std::getenv("NOTSA_BOOTLOG_ARMIK_SLOT"); return s && *s ? std::atoi(s) : 6; }();
    auto* pool = GetPedPool(); if (!pool) return nullptr;
    if (slot >= 0) return slot < (int)pool->GetSize() ? pool->GetAt(slot) : nullptr;
    for (int i = 0; i < (int)pool->GetSize(); i++) if (CPed* p = pool->GetAt(i); p && Ak190Gate(p)) return p;
    return nullptr;
}
void BootLog190AnimEnd(const void* clump, bool onScreen) {
    if (!Ak190File() || !g_recording) return;
    CPed* p = Ak190FindPed(); if (!p || p->GetRpClump() != clump) return;
    BootLog190Row(p, "anim.end", "onScreen=%d (RpAnimBlendClumpUpdateAnimations: local keyframes after blending)", (int)onScreen);
}
void BootLog190Global(const char* tag) {
    if (!Ak190File() || !g_recording) return;
    if (CPed* p = Ak190FindPed()) BootLog190Row(p, tag, "");
}
Ak190Scope::Ak190Scope(const CEntity* ped, const char* name) : p(Ak190Gate(ped) ? ped : nullptr) {
    std::snprintf(tag, sizeof tag, "%s", name);
    if (p) { char b[64]; std::snprintf(b, sizeof b, "%s.in", tag); BootLog190Row(p, b, ""); }
}
Ak190Scope::~Ak190Scope() {
    if (p) { char b[64]; std::snprintf(b, sizeof b, "%s.out", tag); BootLog190Row(p, b, ""); }
}
// BOOTLOG192 TASKPOOL (log only, off by default, pure reads). NOTSA_BOOTLOG_TASKPOOL=<file>, _REC (default 10155-10159), _MODEL (default 291), _SLOT (ped pool slot, default 6, -1 any). See statehash.h.
static FILE* Tk192File() { static FILE* f = nullptr; static bool init = false; return Boot8File("NOTSA_BOOTLOG_TASKPOOL", f, init); }
static bool Tk192Win() {
    if (!g_recording || !Tk192File()) return false;
    static const auto recR = Boot30Ranges("NOTSA_BOOTLOG_TASKPOOL_REC", "10155-10159");
    return Boot30In(recR, LoadLogRecFrame());
}
static bool Tk192PedGate(const CPed* ped) {
    static const int model = [] { const char* s = std::getenv("NOTSA_BOOTLOG_TASKPOOL_MODEL"); return s && *s ? std::atoi(s) : 291; }();
    static const int slot = [] { const char* s = std::getenv("NOTSA_BOOTLOG_TASKPOOL_SLOT"); return s && *s ? std::atoi(s) : 6; }();
    if (!ped || (int)ped->m_nModelIndex != model) return false;
    return slot < 0 || Ch69Slot(ped) == slot;
}
static int s_tk192InAlloc = 0;
static std::vector<int> s_tk192Type; // last readable GetTaskType per pool slot (a freed task's vptr is the CTask base, so the type of a delete row comes from here)
static void Tk192Pure() { throw 192; }
static int Tk192TypeOf(CTask* t) { // -1 = not readable (null vptr: between operator new and the ctor; pure virtual: ctor/dtor of a derived class in progress)
    if (!t || !*reinterpret_cast<void* const*>(t)) return -1;
    const auto prev = _set_purecall_handler(&Tk192Pure);
    int r = -1;
    try { r = (int)t->GetTaskType(); } catch (int) { r = -1; }
    _set_purecall_handler(prev);
    return r;
}
static void Tk192Sweep(int skip) {
    auto pool = GetTaskPool(); const int n = (int)pool->GetSize();
    if ((int)s_tk192Type.size() != n) s_tk192Type.assign(n, -1);
    for (int i = 0; i < n; i++) {
        CTask* t = pool->GetAt(i);
        if (!t) { s_tk192Type[i] = -1; continue; }
        if (i == skip) continue;
        if (const int ty = Tk192TypeOf(t); ty >= 0) s_tk192Type[i] = ty;
    }
}
static void Tk192Head(FILE* h, const char* tag) { std::fprintf(h, "%s rec=%d fc=%u inAlloc=%d", tag, LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), s_tk192InAlloc); }
int BootLog192FF() { return (int)GetTaskPool()->DbgLastFree(); }
void BootLog192New(const void* task, size_t size, int ffBefore) {
    if (!task || !Tk192Win()) return;
    FILE* h = Tk192File(); const int idx = Tp97Slot(task);
    Tk192Sweep(idx); if (idx >= 0 && idx < (int)s_tk192Type.size()) s_tk192Type[idx] = -1;
    Tk192Head(h, "tp.new"); std::fprintf(h, " idx=%d ptr=%p size=%zu type=?(ctor not run) firstFree=%d->%d", idx, task, size, ffBefore, BootLog192FF()); Fl165Callers(h, 2, 8); std::fprintf(h, "\n"); std::fflush(h);
}
void BootLog192Del(const void* task) {
    if (!task || !Tk192Win()) return;
    FILE* h = Tk192File(); const int idx = Tp97Slot(task);
    Tk192Sweep(idx);
    const int ty = idx >= 0 && idx < (int)s_tk192Type.size() ? s_tk192Type[idx] : -1;
    const int ff = BootLog192FF();
    Tk192Head(h, "tp.del"); std::fprintf(h, " idx=%d ptr=%p type=%d firstFree=%d->%d", idx, task, ty, ff, idx >= 0 ? std::min(ff, idx) : ff); Fl165Callers(h, 2, 8); std::fprintf(h, "\n"); std::fflush(h);
    if (idx >= 0 && idx < (int)s_tk192Type.size()) s_tk192Type[idx] = -1;
}
static void Tk192Ptr(FILE* h, const char* nm, const CTask* t) {
    const int idx = Tp97Slot(t);
    const int alloc = idx >= 0 ? (GetTaskPool()->IsFreeSlotAtIndex(idx) ? 0 : 1) : -1;
    const int ty = alloc == 1 ? Tk192TypeOf(const_cast<CTask*>(t)) : -1;
    const int shadow = idx >= 0 && idx < (int)s_tk192Type.size() ? s_tk192Type[idx] : -1;
    std::fprintf(h, " %s=%p %s.idx=%d %s.alloc=%d %s.type=%d %s.lastSeenType=%d", nm, (const void*)t, nm, idx, nm, alloc, nm, ty, nm, shadow);
}
void BootLog192Mon(const CPed* ped, const void* self, int groupId, const void* groupMainV, const void* storedV, int storedId) {
    if (!Tk192Win() || !Tk192PedGate(ped)) return;
    const CTask* const groupMain = static_cast<const CTask*>(groupMainV); const CTask* const stored = static_cast<const CTask*>(storedV);
    FILE* h = Tk192File(); Tk192Sweep(-1);
    Tk192Head(h, "tp.mon"); std::fprintf(h, " ped=%d:%d self.idx=%d group=%d", Ch69Slot(ped), (int)ped->m_nModelIndex, Tp97Slot(self), groupId);
    Tk192Ptr(h, "groupMainTask", groupMain); Tk192Ptr(h, "m_MainTask", stored);
    const int gmType = groupMain ? (int)groupMain->GetTaskType() : -1;
    std::fprintf(h, " groupMainType=%d m_nMainTaskId=%d ptrDiffer=%d typeDiffer=%d compareDiffer=%d firstFree=%d\n", gmType, storedId, (int)(groupMain != stored), (int)(gmType != storedId), (int)(groupMain && (groupMain != stored || gmType != storedId)), BootLog192FF());
    std::fflush(h);
}
bool BootLog192Abort(const CPed* ped, const void* self, bool result) {
    if (Tk192Win() && Tk192PedGate(ped)) { FILE* h = Tk192File(); Tk192Head(h, "tp.mon.abort"); std::fprintf(h, " self.idx=%d m_pSubTask->MakeAbortable=%d firstFree=%d\n", Tp97Slot(self), (int)result, BootLog192FF()); std::fflush(h); }
    return result;
}
Tk192Scope::Tk192Scope(const char* what) : on(Tk192Win()) {
    if (!on) return;
    s_tk192InAlloc++; FILE* h = Tk192File(); Tk192Head(h, "tp.alloc.enter"); std::fprintf(h, " what=%s firstFree=%d\n", what, BootLog192FF()); std::fflush(h);
}
void Tk192Scope::Step(const char* what) {
    if (!on) return;
    FILE* h = Tk192File(); Tk192Head(h, "tp.alloc.step"); std::fprintf(h, " after=%s firstFree=%d\n", what, BootLog192FF()); std::fflush(h);
}
Tk192Scope::~Tk192Scope() {
    if (!on) return;
    FILE* h = Tk192File(); Tk192Head(h, "tp.alloc.end"); std::fprintf(h, " firstFree=%d\n", BootLog192FF()); std::fflush(h); s_tk192InAlloc--;
}
// BOOTLOG193 POOLDUMP (log only, off by default, pure reads). NOTSA_BOOTLOG_POOLDUMP=<file>, _REC (comma list / ranges, default "1000,2500,5000,7000,8000,9000,10155"). One line per listed rec, taken right before the first CTask new/delete of that rec.
void BootLog193Dump() {
    static FILE* f = nullptr; static bool init = false; FILE* h = Boot8File("NOTSA_BOOTLOG_POOLDUMP", f, init);
    if (!h || !g_recording) return;
    static const auto recR = [] { std::vector<std::pair<int, int>> r; const char* e = std::getenv("NOTSA_BOOTLOG_POOLDUMP_REC"); if (!e || !*e) e = "1000,2500,5000,7000,8000,9000,10155"; for (const char* q = e; *q;) { int lo = 0, hi = 0; const int k = std::sscanf(q, "%d-%d", &lo, &hi); if (k == 1) r.emplace_back(lo, lo); else if (k == 2) r.emplace_back(lo, hi); while (*q && *q != ',') q++; if (*q) q++; } return r; }(); // single recs and a-b ranges
    static int lastRec = -1;
    const int rec = LoadLogRecFrame();
    if (rec == lastRec || !Boot30In(recR, rec)) return;
    lastRec = rec;
    auto pool = GetTaskPool(); const int n = (int)pool->GetSize();
    std::string body; int live = 0;
    for (int i = 0; i < n; i++) {
        CTask* t = pool->GetAt(i);
        if (!t) continue;
        live++;
        char b[32]; std::snprintf(b, sizeof b, " %d:%d", i, Tk192TypeOf(t)); body += b;
    }
    std::fprintf(h, "POOLDUMP rec=%d ff=%d cur=%d live=%d%s\n", rec, (int)pool->DbgLastFree(), (int)pool->DbgLastFree(), live, body.c_str());
    std::fflush(h);
}
// BOOTLOG194 COPBIKE (log only, off by default, pure reads). NOTSA_BOOTLOG_COPBIKE=<file>, _REC (default 7368-7374): rows for MODEL_COPBIKE vehicles that have a driver, from CCarAI::UpdateCarAI and CBike/CAutomobile::ProcessAI.
bool BootLog194On(const CVehicle* v) {
    static FILE* f = nullptr; static bool init = false; FILE* h = Boot8File("NOTSA_BOOTLOG_COPBIKE", f, init);
    if (!h || !g_recording || !v || v->m_nModelIndex != MODEL_COPBIKE || !v->m_pDriver) return false;
    static const auto recR = [] { std::vector<std::pair<int, int>> r; const char* e = std::getenv("NOTSA_BOOTLOG_COPBIKE_REC"); if (!e || !*e) e = "7368-7374"; for (const char* q = e; *q;) { int lo = 0, hi = 0; const int k = std::sscanf(q, "%d-%d", &lo, &hi); if (k == 1) r.emplace_back(lo, lo); else if (k == 2) r.emplace_back(lo, hi); while (*q && *q != ',') q++; if (*q) q++; } return r; }();
    return Boot30In(recR, LoadLogRecFrame());
}
const char* BootLog194Fl(float x) {
    static char buf[8][40]; static int i = 0; char* b = buf[i++ & 7]; uint32_t u; std::memcpy(&u, &x, 4);
    std::snprintf(b, 40, "0x%08x(%.9g)", u, (double)x); return b;
}
void BootLog194Msg(const CVehicle* v, const char* fmt, ...) {
    if (!BootLog194On(v)) return;
    static FILE* f = nullptr; static bool init = false; FILE* h = Boot8File("NOTSA_BOOTLOG_COPBIKE", f, init);
    std::fprintf(h, "CB rec=%d fc=%u veh=%d drv=%d ", LoadLogRecFrame(), CTimer::GetFrameCounter(), (int)GetVehiclePool()->GetIndex(const_cast<CVehicle*>(v)), (int)GetPedPool()->GetIndex(v->m_pDriver));
    va_list ap; va_start(ap, fmt); std::vfprintf(h, fmt, ap); va_end(ap);
    std::fputc('\n', h); std::fflush(h);
}
void BootLog194Task(const CVehicle* v, const char* tag) {
    if (!BootLog194On(v)) return;
    CTask* prim = v->m_pDriver->GetTaskManager().GetTaskPrimary(TASK_PRIMARY_PRIMARY);
    std::string seq; bool enter = false, gang = false;
    if (prim && Tk192TypeOf(prim) == TASK_COMPLEX_SEQUENCE) {
        auto* s = static_cast<CTaskComplexSequence*>(prim);
        enter = s->Contains(TASK_COMPLEX_ENTER_CAR_AS_DRIVER); gang = s->Contains(TASK_SIMPLE_GANG_DRIVEBY);
        char b[48]; std::snprintf(b, sizeof b, " seqIdx=%d seqTasks=", (int)s->m_CurrTaskIdx); seq = b;
        for (auto* t : s->m_Tasks) { std::snprintf(b, sizeof b, "%d,", t ? Tk192TypeOf(t) : -1); seq += b; }
    }
    BootLog194Msg(v, "task %s prim=%d(%p) isSeq=%d ContainsEnterCarAsDriver=%d ContainsGangDriveBy=%d%s", tag, prim ? Tk192TypeOf(prim) : -1, (void*)prim, prim && Tk192TypeOf(prim) == TASK_COMPLEX_SEQUENCE, enter, gang, seq.c_str());
}
void BootLog194Entry(const CVehicle* v, const char* site) {
    if (!BootLog194On(v)) return;
    BootLog194Msg(v, "UpdateCarAI.entry site=%s model=%d status=%d mission=%d cruise=%d copsTimer=%d law=%d", site, (int)v->m_nModelIndex, (int)v->GetStatus(), (int)v->m_autoPilot.m_nCarMission, (int)v->m_autoPilot.m_nCruiseSpeed, (int)v->m_nCopsInCarTimer, (int)v->vehicleFlags.bIsLawEnforcer);
    BootLog194Task(v, "entry");
}
} // namespace notsa::rr
#endif // NOTSA_STATEHASH
