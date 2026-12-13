// RR-1 (.notes/RR_PLAN.md): deterministic record/replay state-hash harness. Everything here exists ONLY when NOTSA_STATEHASH is defined (cmake -DGTASA_STATEHASH=ON);
// without it the hook lines in the game sources are preprocessed away and no TU of this module is compiled, so the reference (Win32) build stays bit-identical.
//
// Environment (read once, at first use):
//   NOTSA_RR=1                 pin the run: virtual clock (CTimer & friends advance by a fixed step per Idle/FrontendIdle), synchronous CdStream reads, fixed RNG seed,
//                              the input injector's script clock = virtual clock (wait:N = N virtual ms = N/step frames)
//   NOTSA_RR_STEP_MS=20        virtual milliseconds per game frame (>= 14: Idle() spins until 14 ms of CTimer time have passed)
//   NOTSA_RR_SEED=12345        value of srand() at process start (GameInit / loading screen) and the default seed of `cmd:rr_start`
//   NOTSA_RR_TRACE=<file>      trace file, written from `cmd:rr_start[:SEED]` until `cmd:rr_stop` / NOTSA_RR_MAXFRAMES / exit
//   NOTSA_RR_MAXFRAMES=N       stop recording (and, with NOTSA_RR_EXIT=1, exit the game) after N recorded frames
//   NOTSA_RR_DETAIL=A-B        recorded frames A..B (inclusive) also get one `D` line per entity with every hashed field (bit patterns)
//   NOTSA_RR_TAG=<text>        free text stored in the trace header (build name)
//   SH1 (.notes/STATEHASH_SPEC.md): NOTSA_SH_FILE=<file> per-frame hash file; NOTSA_SH_DUMP=<f,f..> NOTSA_SH_DUMP_SUBSYS=<tm,..|all> NOTSA_SH_DUMP_FILE=<file> verbose dump; NOTSA_SH_RANDLOG=<file> rand() call log (all need NOTSA_RR_TRACE + cmd:rr_start for per-frame output)
// Injector commands (SDLWrapper.cpp InjRunCmd): cmd:rr_start[:SEED], cmd:rr_stop, cmd:rr_stat.
// Trace format: see RR_PLAN.md section 3 and tools/portable/rr_diff.py.
#pragma once
#ifdef NOTSA_STATEHASH
#include <initializer_list>
#include <cstdint>
#include <cstdio>
#include <string>

class CBike; class CObject; // BOOTLOG13
class CColLine; class CMatrix; class CReference; class CEntity; class CColPoint; class CVector; class CPed; class CPedGroup; class CDecisionMaker; class CEvent; class CInformGroupEvent;
class CWanted; // BOOTLOG95
namespace notsa::rr {
//! NOTSA_RR=1 (virtual clock, sync streaming, fixed seed)
bool Active();
//! seed from NOTSA_RR_SEED (default 12345)
uint32_t Seed();
//! virtual clock in ns (Active() only)
uint64_t VirtualNs();
//! virtual clock in ms since process start (the injector's script clock)
uint64_t VirtualMs();
//! advance the virtual clock by one frame; called at the top of Idle() and FrontendIdle()
void AdvanceClock();
//! called once per game frame at the end of the simulation part of Idle() (after CGame::Process and AudioEngine.Service)
void OnFrame();
//! injector commands; true when `name` was one of ours
bool Cmd(const char* name, const std::string& args);
//! RenderWare allocations (rwMalloc) return zeroed memory from now on; call right after the RW engine was initialised (GameInit)
void PinHeap();
//! NOTSA_RR_NOAUDIO=1 (with NOTSA_RR=1): Idle() does not call AudioEngine.Service()
bool NoAudio();
bool AudioStubs();
//! true while a trace is being recorded
bool Recording();
//! RR-3 diagnostics: logs `rrm <name> rng=<state> idle=<n>` when NOTSA_RR_RNGMARKS=1 (bisecting where the RNG state of two builds first differs)
void RngMark(const char* name);
//! debug probe (NOTSA_RR_PROBE=A-B in Idle frames): logs a hash of all vehicles + the state of vehicle slot NOTSA_RR_PROBE_SLOT at a named point inside the frame (bisecting where two runs diverge)
void Probe(const char* tag);
//! (declared in msvc_rand.h) logs a draw of the game thread's rand() when NOTSA_RR_RANDLOG is set
void RandHook(uint32_t stateBefore);
//! (Win32 single-state build, declared in GameRand.h) same, with the source location of the rand() macro use
void RandHookLoc(uint32_t stateBefore, const char* file, unsigned line);
//! CGeneral::GetRandomNumber records its own return address here (the wrapper hides its caller); read by RandHookLoc
void SetWrapCaller(const void* ra);
//! (declared in Base.h for NOTSA_PTR_ID32) stable replacement of an object address: pool tag + slot index for pool objects, else the offset from this module's code
uint32_t StableId(const void* p);
//! SH5 NOTSA_SH_AUDIOLOG scope (RAII, see statehash.cpp): one row per audio event / sound request of the recorded frames NOTSA_SH_AUDIOLOG_FRAMES; no-op when the env var is unset or not recording
struct AudioLogScope {
    AudioLogScope(char kind, int event, const void* audioEntity, int bank = -1, int sound = -1, float x = 0.f);
    ~AudioLogScope();
    AudioLogScope(const AudioLogScope&) = delete;
    bool m_on = false; char m_kind = 0; int m_event = 0, m_bank = 0, m_sound = 0, m_seq = 0, m_depth = 0; const void* m_ae = nullptr; float m_x = 0.f; uint64_t m_rc0 = 0; uint64_t m_ra[4] = {};
};
//! SH4 NOTSA_SH_VEHLOG PossiblyRemoveVehicle rows (STATEHASH only; no behaviour change)
bool VehLogWants(const void* veh);
void VehLogPrv(const void* veh, const std::string& kv);
//! SH5 NOTSA_SH_WALKLOG=<file> (+ NOTSA_SH_WALKLOG_FRAMES, default 54): the FILE* when recording one of the frames, else null (CCarCtrl::GenerateCarCreationCoors2 rows)
std::FILE* WalkLogFile();
//! SH5 NOTSA_SH_BOOTLOG row ('F' per frame / 'S' at rr_start)
void BootLogRow(char kind);
//! BOOTLOG NOTSA_BOOTLOG_CAM: camera row of one boot frame (before rr_start)
void BootLogFrame();
//! BOOTLOG2 (NOTSA_BOOTLOG_CUT / NOTSA_BOOTLOG_CAM2): log only
void BootLogWorld();
void BootLogProc(const void* entity);
//! BOOTLOG15 (NOTSA_BOOTLOG_OBJ15): live row of an object of interest (model 1385 / 3053, object slot 112) at a CWorld::Process stage
void BootLog15Obj(const void* entity, const char* tag);
void BootLog15ObjAll(const char* tag); //!< the same for every object of the object pool
//! BOOTLOG18 (log only, off by default). NOTSA_BOOTLOG_PLAYER18=<file> (+ NOTSA_BOOTLOG_PLAYER18_REC=lo-hi, default 1494-1497): the player ped position / heading is sampled at every poll point; a row is written when it changed since the previous sample
void BootLog18Poll(const char* tag);
void BootLog18Ent(const void* entity, const char* what); //!< poll with the entity (kind, pool slot, model) in the tag
void BootLog18CmdBegin(const void* script, unsigned op);
void BootLog18CmdEnd();
void BootLog18SetPosn(const void* placeable, float x, float y, float z); //!< CPlaceable::SetPosn on the player ped: row with the caller chain
//! BOOTLOG18 NOTSA_BOOTLOG_CUT18=<file> (+ NOTSA_BOOTLOG_CUT18_FC=lo-hi boot frames, default 365-480): CRenderer::ScanSectorList rows for CObjects that have a clump, and one row per cutscene object per CRenderer::ScanWorld
void BootLog18Site(int line);
int BootLog18SiteNow(); //!< BOOTLOG46: the line BootLog18Site last stored
int BootLog18ScanBegin(const void* entity, int sectorX, int sectorY); //!< -1 = not logged, else the load state of the model before the visibility test
void BootLog18ScanEnd(const void* entity, int before, int vis, bool bRequestModel, float fDistance = 0.f);
void BootLog18CsFrame();
//! BOOTLOG19 (log only, off by default, pure queries). NOTSA_BOOTLOG_GANG19=<file> (+ _REC=lo-hi default 860-908: m_Offset writes of the gang follower task of ped pool slot NOTSA_BOOTLOG_GANG19_SLOT (default 21) and the seek subtask decisions;
//! _TREE=lo-hi default 893-908: the task tree of that ped at every frame end). NOTSA_BOOTLOG_OBJ19=<file> (+ _SLOT default 102, _REC default 908-911): object of that pool slot: frame-end row (sector, repeat-sector lists, pickup slot) and its ScanSectorList result.
void BootLog19Off(const void* task, const void* ped, const char* tag, float ox, float oy, float oz, float distSq); //!< a CTaskComplexGangFollower m_Offset write point (old value passed in)
void BootLog19Seek(const char* tag, const void* ped, const void* task, const void* subTask, const void* entity, int seekInterval, int scanInterval, float maxD, float radius, float minD, float hDelta, int moveState, int flags, int scanOut, int seekOut);
void BootLog19SeekPos(const void* ped, const void* task, float x, float y, float z); //!< CTaskComplexSeekEntity::GetSeekPos result
void BootLog19SeekSub(const void* ped, const void* task, int type); //!< CTaskComplexSeekEntity::CreateSubTask(type)
void BootLog19Sector(int sx, int sy); //!< CRenderer::ScanSectorList entry
void BootLog19Frame();
//! BOOTLOG21 (log only, off by default, pure reads in every argument). NOTSA_BOOTLOG_B21=<file> (+ _REC=lo-hi of recorded frames, default 1034-1038; _SECTOR=x,y overrides the target sector):
//! S / P rows = CRenderer::ScanWorld camera + the 5 frustum points (world and sector units), V row = the sectors ScanSectorList is entered for (visit order) and whether the target sector (default: sector of object pool slot NOTSA_BOOTLOG_OBJ19_SLOT) is among them.
void BootLog21Scan(const void* points2d, const void* frustumPoints);
void BootLog21Sector(int sx, int sy);
void BootLog21ScanEnd();
//! BOOTLOG21 also (same file / window): L row before ScanWorld(ScanBigBuildingList) = ms_fFarClipPlane, camera farPlane, CTimeCycle::GetFarClip, ms_lowLodDistScale, frustum[0..4] world,
//! the 5 lod-sector points; W row = the lod sectors ScanBigBuildingList is called with (raw, before its range check, visit order); C row = every RwCameraSetFarClipPlane
//! (scene camera or not, value, timecycle far clip, callers).
void BootLog21Lod(const void* points2d, const void* frustumPoints);
void BootLog21LodSector(int sx, int sy);
void BootLog21LodEnd();
//! BOOTLOG22 (log only, off by default, pure reads in every argument). NOTSA_BOOTLOG_FX22=<file> (+ _REC=lo-hi, default 2-27; _NAME=<fx system name>, default cigarette_smoke):
//! one F row per FxEmitter_c::CreateParticles call of that system, after the emission intensity update (count, visibility, rateMult, intensity, wind / rain gates, particles the loop creates).
void BootLog22Fx(const void* emitter, const void* system, uint32_t nameKey, float curTime, float dt, float count, double visibility, double rateMult, float intensity, float camDist, float minWind, float maxWind, float minRain, float maxRain);
//! BOOTLOG22: _NAME=* logs every system. C rows (whole run, rec=-1 before rr_start) = FxManager_c::CreateFxSystem(bp, transform, ..) successes of the matching systems:
//! system ptr, name, position, objectMatrix ptr and the caller chain (return addresses as offsets from StableId, hex; resolve with the .map).
void BootLog22Create(const void* system, uint32_t nameKey, const void* objectMatrix, float x, float y, float z);
//! BOOTLOG32 (log only, off by default, pure reads in every argument). NOTSA_BOOTLOG_PRT32=<file> (+ _REC=lo-hi, default 9600-9650; _NAME=<fx system name>
//! or *, default cigarette_smoke): one Q row per particle event of that system inside the recorded-frame window, each with the particle pointer:
//! new (FxEmitter_c::CreateParticle right after the life draw), upd / upd.pre (FxEmitterBP_c::UpdateParticle; .pre = the timeSince pre-ageing call
//! inside CreateParticle, whose result the exe ignores), rm.dead / rm.freeup / rm.destroy (the particle leaves its prim: died in Update, FreePrtFromPrim, DestroyFxSystem).
void BootLog32Prt(const char* tag, const void* prt, const void* system, uint32_t nameKey, const char* names, std::initializer_list<float> v);
void BootLog32Pre(bool on);
// BOOTLOG33 (log only, off by default): NOTSA_BOOTLOG_HUD33=<file> (+_REC=lo-hi[,lo-hi..], default 4185-4210,4415-4426) = H rows of the HUD help message state and the
// first brief message slot: CHud::DrawHelpText / CMessages::Process entry+exit (Hud33Scope) and the IS_MESSAGE_BEING_DISPLAYED / IS_HELP_MESSAGE_BEING_DISPLAYED
// results with the calling script name. seq orders the rows inside a frame (script vs render)
void BootLog33Hud(const char* tag, int v, const char* script);
// BOOTLOG34 (log only, off by default): NOTSA_BOOTLOG_LOS34=<file> (+_REC=lo-hi[,..] default 4425-4428; _FROM=x,y,z|* default 645.98,-603.78,14.92; _NEAR=d default 2)
// L rows = CWorld::ProcessLineOfSight result for lines starting within _NEAR of _FROM (from, to, flags, hit, fraction, dist, col point, entity, ra);
// I rows = CWeapon::DoBulletImpact entry (firedBy, victim, start, end, hit col point, incrementalHit) in the window
void BootLog34Los(const CVector& from, const CVector& to, bool hit, const CColPoint& cp, const CEntity* e, float fraction, int flags, const void* ra);
void BootLog34Impact(const CEntity* firedBy, const CEntity* victim, const CVector& from, const CVector& to, const CColPoint& cp, int incremental, const void* ra);
// BOOTLOG35 (log only, off by default): NOTSA_BOOTLOG_CAU35=<file> (+_REC=lo-hi[,..] default 7015-7018) = C rows through CAudioEngine::ReportCollision ->
// CAECollisionAudioEntity::ReportCollision -> PlayOneShotCollisionSound / looping branches: tag, entities A/B, surfaces A/B, named values, rand (RandCount)
void BootLog35Cau(const char* tag, const CEntity* a, const CEntity* b, int sA, int sB, const char* names, std::initializer_list<float> v, const void* ra = nullptr);
// BOOTLOG36 (log only, off by default): NOTSA_BOOTLOG_CROSS36=<file> (+_REC=lo-hi[,..] default 0-15728) = X rows for every +1 of CCollision::ms_iProcessLineNumCrossings
// (ProcessLineBox start inside / end inside, ProcessLineOfSight triangle hit): site, CCollision total after, CWorld total, the entity being tested (g_Cross36Ent, set by the
// CWorld sector loops), the CWorld::ProcessLineOfSight / ProcessVerticalLine caller ra and the per-frame number of that CWorld call; S row at the first logged frame with both totals
extern const CEntity* g_Cross36Ent;
void BootLog36Begin(const char* fn, const void* ra);
void BootLog36Cross(const char* site, uint32_t ccTotal, int32_t cwTotal);
// BOOTLOG37 (log only, off by default): NOTSA_BOOTLOG_FLY37=<file> (+_REC default 4581-4582, _MODEL default 475) = CAutomobile::SpawnFlyingComponent rows: node, collision type,
// the car's m_matrix, RwFrameGetMatrix + RwFrameGetLTM of the clump frame and of the component frame (tag pre), the new object's matrix before CWorld::Add (tag obj)
void BootLog37Fly(const char* tag, const CEntity* car, int node, int colType, void* compFrame, const CEntity* obj);
// BOOTLOG38 (log only, off by default): NOTSA_BOOTLOG_HAND38=<file> (+_REC default 4939, _PED pool index default 47, _BONES default 24,34) = per frame update of those bones
// (FrameUpdateCallBackT): N rows per node (anim, blend, theta, invSin, t, kf indexes, q after Slerp*blend, nextQ after the add), Q rows nextQ before / after the normalise,
// M rows = the bone's RpHAnim matrix after RpHAnimHierarchyUpdateMatrices (CEntity::UpdateRpHAnim)
extern const void* g_Hand38Clump;
bool BootLog38On(uint32_t boneTag);
void BootLog38Node(uint32_t boneTag, int i, int animId, float blend, float theta, float invSin, float t, int kfCurr, int kfPrev, const float* q, const float* nextQ);
void BootLog38Q(uint32_t boneTag, const char* tag, const float* q);
void BootLog38Mat(const CEntity* ped, const void* hierarchy);
// BOOTLOG39 (log only, off by default): NOTSA_BOOTLOG_ANIM39=<file> (+_REC default 4931-4940, _PED default 47, _BONES default 24,34, -1 = all) = animation timing of that ped:
// A rows per association in RpAnimBlendClumpUpdateAnimations (tag step = after the timesteps are set, tag time = after UpdateTime): anim, flags, playing, blend, blendDelta,
// speed, timeStep (assoc m_TimeStep), currentTime, clump timeStep, totalTime, totalBlend; K rows per node of the bones in FrameUpdateCallBackT: kfRemainingTime and kf index
// before I_Update, after it kfRemainingTime, kf curr / prev, the current keyframe's DeltaTime (raw int16 too if compressed) and the interpolation t (as the game spills it)
bool BootLog39ClumpOn(const void* clump);
void BootLog39Assoc(const char* tag, int i, int animId, int flags, int playing, float blend, float blendDelta, float speed, float assocStep, float curTime, float timeStep, float totalTime, float totalBlend);
bool BootLog39On(uint32_t boneTag);
void BootLog39Node(uint32_t boneTag, int i, int animId, int compressed, float remPre, int kfPre, float remPost, int kfCurr, int kfPrev, float kfDt, int kfDtRaw, float t);
// BOOTLOG40 (log only, off by default): NOTSA_BOOTLOG_CACHE40=<file> (+_REC default 0-4939; boot, before the recording starts, is always logged) = CAnimManager::UncompressAnimation
// cache rows: U = a new uncompress (ms_AnimCache.Insert), E = an eviction (the cache tail's RemoveUncompressedData): hierarchy index, anim block, hash, running counts, caller
void BootLog40Cache(const char* tag, int hierIdx, int block, uint32_t hash, const void* ra);
// BOOTLOG41 (log only, off by default): NOTSA_BOOTLOG_DRAG41=<file> (+_FC=lo-hi boot frame counter, default 0-0 = off; _SLOT=vehicle pool index, default -1 = all) = rail / simple car dragging:
// C row = CCarCtrl::UpdateCarOnRails' CalcCurvePoint (start, end, startDir, endDir, time, traversalTimeInMS, result pos and speed),
// D row = CCarCtrl::DragCarToPoint: pos argument, len, front x/y, ProcessLineSphere hit (+ colPoint, depth), rear x/y, center x/y/z, new pos
void BootLog41Curve(const CEntity* veh, const CVector& start, const CVector& end, const CVector& startDir, const CVector& endDir, float time, int traversalMs, const CVector& pos, const CVector& speed);
void BootLog41Drag(const CEntity* veh, const CVector& target, float len, float frontX, float frontY, int hit, const CVector& colPt, float depth, float rearX, float rearY, float centerX, float centerY, float centerZ);
// BOOTLOG42 (log only, off by default): NOTSA_BOOTLOG_FXCULL42=<file> (+_REC=lo-hi[,lo-hi] recorded frames, default 0-0; _SYS=name[,name] fx system names, default all) =
// one F row per FxSystem_c::Update cull test: name, play / kill status, playMode, cullDist, camera distance (new and previous), camera frame pos, system pos (parent * local),
// parent pointer + pos, local pos, IsVisible result (-1 = not evaluated: playMode 0 or out of cullDist), culled, prevCulled (before the update)
// BOOTLOG43 (log only, off by default): NOTSA_BOOTLOG_OBJ43=<file> (+_REC=lo-hi[,..] recorded frames, default 0-0; _SLOT=object pool index, default -1 = all objects) = O rows:
// tag (create = after the script's CREATE_OBJECT, world = CWorld::Process entry, pcol.pre/.post = CPhysical::ProcessCollision, ats.pre/.post = CPhysical::ApplyTurnSpeed),
// static / waiting-for-collision / in moving list / safe position flags, anim association count, move / turn speed, the matrix (rz = right.z, fx = forward.x)
// BOOTLOG44 (log only, off by default): NOTSA_BOOTLOG_GANG44=<file> (+_REC=lo-hi[,..] recorded frames, default 0-0; _PEDS=lo-hi ped pool slots for the frame-end chains, default 13-16) =
// G row per call of the scoped function (written at exit): fn, ped slot, randCount at entry / exit, the ped's primary task chain (type ids, root > leaf) at entry,
// callers = 4 return addresses (offsets from StableId, hex; the first is inside the function), then (at entry) model, pos (hex/decimal), IsVisible, rwObject, m_bIsVisible,
// GetIsOnScreen, the ped's group id (-1 none) and its CountMembers; T row per ped of _PEDS at OnFrame (end of the frame): its primary task chain
// BOOTLOG45 (log only, off by default): NOTSA_BOOTLOG_PED45=<file> (+_REC=lo-hi[,..] recorded frames, default 0-0; _SLOT=ped pool index, required) = ped matrix / speed / slope rows:
// S row per scoped call (at exit): tag, chg=0 or chg=1 + the state before and after (matrix right/fwd/up/pos, move / turn speed, slope pitch / roll, move state, swim move state; floats hex/decimal),
// A row = CPed::SetMoveAnimSpeed (pitch, the speed it set, created-by-mission), W row = CWorld::Process entry state, E row = OnFrame (frame end) state
// BOOTLOG46 (log only, off by default): NOTSA_BOOTLOG_VIS46=<file> (+_REC=lo-hi[,..] recorded frames, default 0-0; _SLOTS=a,b ped pool slots, default 10; _PTS=x,y;x,y peds within 1.5 m of
// these points too) = V row per CRenderer::ScanSectorList visit of a target ped (vis result, the Renderer.cpp line of the return, rw object, GetIsVisible, IsSphereVisible inputs / plane values / result,
// IsEntityOccluded, sector), R row = CPed::PreRender ran, F row at OnFrame per target ped (scanned / prerendered since the previous F row, m_bOffscreen)
// BOOTLOG47 (log only, off by default, Windows): NOTSA_BOOTLOG_VISW47=<file> (+_SLOT=ped pool slot, default 10; _UNTIL=last recorded frame, default 2891) = a hardware write watchpoint
// (Dr0, 1 byte) on the first CEntity flag byte of that ped pool slot, armed at the first OnFrame with a player ped: W row per write that changes m_bIsVisible (bit 7):
// rec, fc, old -> new, the byte, the slot's ref / model, rip + 3 callers (offsets from StableId); a count of the other writes to that byte
void BootLog47Arm();
// BOOTLOG48 (log only, off by default): NOTSA_BOOTLOG_SAY48=<file> (+_REC=lo-hi[,..] recorded frames, default 0-0) = CAEPedSpeechAudioEntity::I_AddSayEvent rows:
// E = entry (gCtx, ped pool index of the speech entity's ped, posEntity kind / slot, rand count, 6 callers), D = the 40 / 60 m DistSqr test (camera and posEntity position, hex, distSqr, rejected)
// BOOTLOG49 (log only, off by default): NOTSA_BOOTLOG_CGEN49=<file> (+_REC=lo-hi[,..] recorded frames, default 0-0) = at OnFrame (frame end) one C row per used
// CTheCarGenerators::CarGeneratorArray entry: index, model, colours, pos (raw int16 / 8), angle, flags, alarm / door chance, min / max delay, next gen time, vehicle handle,
// generate count, ipl id; plus an H row with NumOfCarGenerators and CTimer ms
void BootLog49Frame();
// BOOTLOG50 (log only, off by default, Windows): NOTSA_BOOTLOG_FOVW50=<file> (+_REC=lo-hi recorded frames, default 0-0; _CAM=Cams index, default 0) = a hardware write watchpoint
// (Dr1, 4 bytes) on TheCamera.Cams[_CAM].m_fFOV, armed at the OnFrame before lo, disarmed at the OnFrame of hi: F row per write (rec, fc, old -> new hex/decimal, rip + 4 callers as offsets from StableId)
void BootLog50Arm();
// BOOTLOG51 (log only, off by default): NOTSA_BOOTLOG_RACE51=<file> (+_REC=lo-hi[,..] recorded frames, default 0-0; _SLOT=vehicle pool index, default -1 = all) =
// CCarCtrl::SteerAICarWithPhysicsFollowPath_Racing rows: B = one DealWithBend_Racing call of the bend loop (i, result, curSpeed, orientation / speed limit before and after),
// S = after speedDiff (curSpeed and its move speed / forward inputs, outSpeedLimit, bendLink, traffic limit, speed factor, cruise, targetSpeed as the x87 double and as float, speedDiff)
// BOOTLOG52 (log only, off by default): NOTSA_BOOTLOG_FOG52=<file> (+_REC=lo-hi[,..] recorded frames, default 0-0) = at OnFrame an F row on the first frame and on every frame where
// CTimeCycle::m_FogReduction, CCullZones::CurrentFlags_Player / _Camera, m_CurrentColours.m_fFarClip or CCutsceneMgr::ms_running changed (player / game camera position when a flag word changed)
void BootLog52Frame();
// BOOTLOG53 (log only, off by default): NOTSA_BOOTLOG_TCYC53=<file> (+_REC=lo-hi[,..] recorded frames for the frame rows, default 0-0) = X row per CTimeCycle::StartExtraColour /
// StopExtraColour call over the whole run (colour, noExtraColorInterior, 5 callers as offsets from StableId), C row at OnFrame of the window when m_bExtraColourOn / m_ExtraColour /
// m_ExtraColourInter changed (and on its first frame), Z rows once at the first window frame: m_NumBoxes and each box with FarClip != 0 (min, max, farClip, lodMult, extra colour, strength, falloff)
// BOOTLOG55 (log only, off by default): NOTSA_BOOTLOG_FAR55=<file> (+_REC=lo-hi[,..] recorded frames, default 0-0) = CTimeCycle::CalcColoursForPoint far clip terms: I row at entry
// of each call (call index, point, hours, sample indices, timeT, old / new weather, interpolation, camera height factor, fog reduction, weather / far box pointers and T, underwaterness,
// tunnelness, extra colour state), S row per stage with m_fFarClip after it (interp, fog, weatherBox, farBoxA, farBoxB, extra, underwater, tunnel, altitude)
void BootLog55In(const float* v, int n, int currSample, int nextSample, int oldWeather, int newWeather, int fog, const void* weatherBox, const void* farBoxA, const void* farBoxB, int extraOn);
void BootLog55Stage(const char* stage, float farClip);
void BootLog53Extra(int start, int color, int noInterior);
void BootLog53Frame();
// BOOTLOG54 (log only, off by default): NOTSA_BOOTLOG_WAVE54=<file> (+_REC=lo-hi[,..] recorded frames, default 0-0) = rows for the CWaterLevel::GetWaterLevel calls made from
// cBuoyancy::FindWaterLevelNorm: L = x, y, z, level before waves, small / big waves, final level, result; A = AddWaveToResult (fracX, fracY, triangle, h0, h1, h2); every L row also has
// CWaterLevel::m_nWaterTimeOffset, CTimer ms and CWeather::Wavyness bits
struct Wave54Scope { bool prev; Wave54Scope(); ~Wave54Scope(); };
bool BootLog54On();
void BootLog54Level(float x, float y, float z, float base, float smallWaves, float bigWaves, float level, int ret);
void BootLog54Wave(float fracX, float fracY, int upper, float h0, float h1, float h2);
bool BootLog51On(const CEntity* veh);
void BootLog51Bend(const CEntity* veh, int i, int ret, float curSpeed, float orientPre, float limitPre, float orient, float limit);
void BootLog51Main(const CEntity* veh, float curSpeed, const CVector& mv, const CVector& fwd, float outSpeedLimit, int bendLink, float trafficLimit, float speedFactor, int cruise, double targetSpeed, float speedDiff);
void BootLog48Say(char stage, const CEntity* posEntity, const CEntity* speaker, int gCtx, int pedless, int rejected);
// BOOTLOG56 (log only, off by default): NOTSA_BOOTLOG_IK56=<file> (+_REC=lo-hi[,..] recorded frames, default 0-0) = IKChainManager_c rows: L = LookAt entry (ped slot / model, purpose, target,
// time, bone, useTorso, blendTime, priority, force, speed, IsLooking before), R = LookAt outcome (canaccept=0 / lowprio / update / aborttorso / new), A = AbortLookAt (blendOut, hasTask),
// M = the IK manager task is created (GetPedIKManagerTask(ped, true)); every row has 6 callers (offsets from StableId)
void BootLog56Ik(char stage, const CEntity* ped, const CEntity* target, const char* text, const char* names, std::initializer_list<int> v, float speed);
// BOOTLOG57 (log only, off by default): NOTSA_BOOTLOG_OCC57=<file> (+_REC=lo-hi[,..] recorded frames, default 0-0; _MODELS=a,b,.. default 7422,7505,7917) = COcclusion::ProcessBeforeRendering:
// C = camera at entry (m_mViewMatrix right / forward / up / pos, GetPosition, CDraw::ms_fFOV, SCREEN_WIDTH / HEIGHT), O = per ProcessOneOccluder (occluder index, interior, result, int16 DistToCam,
// CenterOnScreen, min / max x / y, LinesUsed + each line Origin / Dir / Length, NumFaces + normals / offsets), D = the removal pass drops active index o (occluder id) hidden behind i,
// E = final active list; plus N rows per CEntity::IsEntityOccluded of the listed models (stage, result, active index / occluder id that hit, centre and its screen position, radius)
// BOOTLOG58 (log only, off by default): NOTSA_BOOTLOG_EXH58=<file> (+_REC=lo-hi[,..] recorded frames, default 0-0) = X row per CVehicle::AddExhaustParticles call in the window: vehicle pool slot / model,
// m_bOffscreen, distSqr to the camera (hex), fc, rand count at entry / exit and draws, the exit stage (O offscreen, D distance / frame parity, Z no exhaust dummy, G gas rand <= 2.5, P particles added),
// rev = the reversing branch (static randomFactor) was taken, 4 callers; I row (whole run, any frame) when the static randomFactor is initialised (its one rand draw)
struct Exh58Scope { const CEntity* v = nullptr; char stage = 'P'; int rev = 0; int offscreen = 0; float dist = 0.f; uint64_t rc0 = 0; Exh58Scope(const CEntity* veh, int offscreen); ~Exh58Scope(); };
void BootLog58Init(const CEntity* veh);
// BOOTLOG61 (log only, off by default): NOTSA_BOOTLOG_FXENT61=<file> = whole run: X row per script CreateFxSystemOnEntity (name, entity kind / slot / model / sid, had an RwObject before,
// CPlaceable position and matrix-allocated flag, the modelling RwMatrix pointer and its pos, all hex); E rows at every OnFrame of _REC (default 0-0) with the same entity's positions (last X entity)
void BootLog61Fx(const char* name, const CEntity* e, int hadRw, const void* mat, const CVector& matPos);
void BootLog61Frame();
// BOOTLOG62 (log only, off by default): NOTSA_BOOTLOG_PVL62=<file> (+_REC=lo-hi[,..], default 0-0; _MODEL=vehicle model, default 406) = L row per CWorld::ProcessVerticalLine of
// CAutomobile::PlaceOnRoadProperly (frontUp / frontDown / rearUp / rearDown): vehicle, origin, end z, result, hit point, normal, lighting B byte, surface B, hit entity (all floats hex)
// BOOTLOG69 (log only, off by default): NOTSA_BOOTLOG_CHAT69=<file> (+_REC=lo-hi[,..], default 0-0; _SLOT=ped pool index, default -1 = every ped) = rows of
// CTaskComplexWanderStandard::ScanForStuff (S entry: min next scan time vs timeInMS, scan timer; F when the timer fires) and LookForChatPartners (L entry: ped surface, move state,
// player vehicle speed, very busy, LA riots, scanner candidate count, exit stage; C per non-null scanner candidate: slot, surface, active task, partner chat / couple tasks,
// chat events, WillChat, distSq, both dot products, the stage the checks stop at (toLos = only the LOS test is left); E = the chat events are added, so the LOS was clear).
// Each row: tag rec fc timeInMS rc slot model, then the fields. Ch69Want gates by ped; Ch69Slot gives a ped pool index.
// BOOTLOG75 (log only, off by default): NOTSA_BOOTLOG_GRP75=<file> (+_REC=lo-hi[,..], default 0-0) = ped group intelligence rows of every group with a current or highest priority event:
// I = CPedGroupIntelligence::Process entry (group id, the 8 member slots as slot:model, current / highest event types, primary / event response allocator set, IsGroupResponding,
// IsCurrentEventValid), D = the current event was dropped by the first block, M = the member list changed (and which branch runs), H = the highest priority event became current,
// R = CPedGroupIntelligence::ComputeEventResponseTasks (event type, member count, allocator returned); X = CPedGroups::Process removes an empty group.
bool Grp75Want();
void BootLog75(const char* tag, const char* fmt, ...);
// BOOTLOG74 (log only, off by default): NOTSA_BOOTLOG_PCM74=<file> (+_REC=lo-hi[,..], default 0-0; _A / _B = vehicle pool indices, default 27 / 3, -1 = any) =
// CPhysical::ProcessCollisionSectorList of vehicle A: S row per call (sector, bound centre / radius), E row per entity of the visited lists (skip stage usesCol / self / scan / notTouching, or check);
// while vehicle A meets vehicle B (either way round): P rows of CAutomobile::ProcessEntityCollision (status, col data, counts, result) and C rows of CCollision::ProcessColModels
// (entry: both col models' counts / bound sphere / box; the stage it returns 0 at; the sphere / box / tri counts that touched; the returned point count)
bool Pcm74Self(const CEntity* self);
bool Pcm74Pair(const CEntity* a, const CEntity* b);
bool Pcm74On();
struct Pcm74Scope { bool prev; explicit Pcm74Scope(bool on); ~Pcm74Scope(); };
void BootLog74(const char* tag, const char* fmt, ...);
const char* Pcm74Ent(const CEntity* e); // "kind:slot:model" (static buffer, one use per call)
// BOOTLOG73 (log only, off by default): NOTSA_BOOTLOG_FXF73=<file> (+_REC=lo-hi[,..], default 0-0; _NAME=fx system name, default cigarette_smoke, * = any) = F row per
// FxSystem_c::IsVisible with a bounding sphere: system, world sphere centre / radius, planes passed before / after, FxFrustumInfo sphere, the 4 planes (normal, d), the sphere test and each
// plane's distance (the IsCollision x87 order, double) and test (1 = dist > radius rejects) in the IsCollision visiting order, final result; floats as hex/decimal.
// Fxf73File returns the file when this row is wanted.
FILE* Fxf73File(const char* name);
// BOOTLOG71 (log only, off by default): NOTSA_BOOTLOG_GF71=<file> (+_REC=lo-hi[,..], default 0-0; _SLOT=ped pool index, default 6, -1 = every ped) = rows of
// CTaskComplexGangFollower::ControlSubTask (G entry: sub task type, leader; V before the IsVisible test: rwObject, m_bIsVisible, GetIsOnScreen, g_ikChainMan.IsLooking) and
// CTaskComplexBeInGroup (B ControlSubTask / CreateFirstSubTask / CreateNextSubTask entry with the sub task; M MonitorMainGroupTask entry: the group main task, stored main task / id;
// N when it clones a new main task). Each row: tag rec fc timeInMS rc slot model, then the fields.
// Also: T row per wanted ped at the start of every OnFrame (primary task chain outer>inner with the CTaskSimpleStandStill timer in [], secondary slot:type, move state),
// S< / S> CTaskSimpleStandStill::ProcessPed entry / return (m_nTime, timer start / interval / started / stopped / elapsed, looped, idle stance), N CTaskComplexGangFollower::
// CreateNextSubTask entry (sub task, leader slot / move state, m_AnotherStaticCounter, m_bSignalAtLeader, m_bUseSeekEntity). T rows also carry group=id:Lleader:followers.
// CTaskComplexGangLeader::ScanForStuff of a wanted leader: L entry (scan timer), R the roll (or skip=timer) and the ped scanner count, C per scanned ped in the 1% recruit loop
// (slot, model, createdBy, pedType, inVeh, group, the branch that skips it or pass:add / pass:hasGroup / pass:full), A = recruited (timer restarted). _SLOT takes a comma list.
bool Gf71Want(const CPed* ped);
void BootLog71(const CPed* ped, const char* tag, const char* fmt, ...);
// BOOTLOG77 (log only, off by default): NOTSA_BOOTLOG_IK77=<file> (+_REC=lo-hi[,..], default 0-0; _SLOT=ped pool index, default 9, -1 = every ped) = rows of IKChain_c::Update /
// MoveBonesToTarget of that ped's chains (U entry: ikSlot, blend, speed, effector / offset / pivot data and the pivot matrix; O the target offset in world space; per bone S skipped with
// the reason or Q: dot, angle, axis, orientation before RtQuatRotate / after it / after Limit, world matrix after CalcWldMat; per bone K around BlendKeyframe: keyframe quat before,
// orientation, keyframe quat after). Floats as hex bits. Each row: tag rec fc timeInMS rc slot model, then the fields.
bool Ik77Want(const CPed* ped);
void BootLog77(const CPed* ped, const char* tag, const char* fmt, ...);
// BOOTLOG78 (log only, off by default): NOTSA_BOOTLOG_IKT78=<file> (+_REC=lo-hi[,..], default 0-0; _SLOTS=lo-hi ped pool indices, default 14-22) = IK task life cycle of those peds:
// P per frame per live ped at IKChainManager_c::Update entry (isLooking, IK manager task, its aborting flag, the task / chain of every IK slot); A CTaskSimpleIKManager::MakeAbortable
// (priority, event type, result); B manager ProcessPed returning true because it is aborting; X CTaskSimpleIKChain::ProcessPed returning true (why=tgtgone / create / expired, task type,
// slot); D ~CTaskSimpleIKChain (task type, chain); F failed IKChain_c::Init (needsKf, isUpdating, rendered, zeroT) or AddIKChain without a free chain. Event rows end with callers
// (offsets from StableId). Ik78Ped is the ped of the IK manager call in progress (for rows that do not know it).
// BOOTLOG79 (log only, off by default): NOTSA_BOOTLOG_MR79=<file> (+_REC=lo-hi[,..], default 0-0; _MODELS=a,b,.. default 865,866; _RLU=lo-hi[,..] recorded frames of the
// RemoveLeastUsedModel rows, default 0-0) = rows of those models: R CBaseModelInfo::AddRef / RemoveRef (op, m_nRefCount after), Q RequestModel (flags), V ConvertBufferToObject,
// X RemoveModel (load state before), O a proc object created (ProcSurfaceInfo_c::AddObject: entity, pos, bld/obj) and K one removed (ProcessTriangleRemoved / Exit); and in the _RLU
// frames one L row per CStreaming::RemoveLeastUsedModel call: the flags argument, then every visited loaded-list element from the end (id:streaming flags:type:refs) up to the one removed.
// Rows: tag rec fc timeInMS rc model, the fields, callers (offsets from StableId; not on L rows).
bool Mr79Want(int modelId);
bool Mr79Any(); // inside the _REC frames (any model)
bool Mr79NAll(); // _NALL=1: the N rows (CObject(CDummyObject*)) for every model inside the _REC frames
// BOOTLOG79 matrix rows: MA CPlaceable::AllocateMatrix / AllocateStaticMatrix of a wanted model (placement heading), MR RemoveMatrix of a wanted model (forward, heading
// before / after, evicted or not), MV every matrix-pool eviction inside the _REC frames (evicted owner and the allocating entity: pointer, type, model, link index).
// M2 AllocateStaticMatrix of an entity that already has a matrix (moved to list 2), M1 FreeStaticMatrix (moved to list 1). MA / MR / MV / M1 / M2 end with free / list1 / list2
// counts at the row (MA, M1, M2 after the move, MR before the link goes to the free list, MV before the eviction). _MXALL=1: MA / MR / M1 / M2 rows of every placeable
// (model=-1 type=-1 = TheCamera) and one MS row (free / list1 / list2) at the start of every _REC frame. _BOOT=1: all BOOTLOG79 rows also before the recording / replay
// starts (loading; rec=-1), on top of the _REC frames.
bool Mr79MxAll();
void BootLog79Frame();
int Mr79IdOf(const void* modelInfo); // the wanted model id of this CBaseModelInfo, else -1
void BootLog79(int modelId, const char* tag, const char* fmt, ...);
bool Mr79Rlu();
// BOOTLOG79 _WORLD=1: W row per building / dummy / object of a wanted model at the start of each _REC frame (pool slot, position, IPL slot:name:loaded:requested:interior,
// area, in current area, visible, big building, dontStream, rw object, scan code current, lod model, lod children, load state).
// BOOTLOG79 _VISWATCH=1: Y row whenever m_bIsVisible of a building / dummy / object of a wanted model changes between frames (first sighting too, boot frames included);
// Z row from SET_VISIBILITY_OF_CLOSEST_OBJECT_OF_TYPE (867) for a wanted model: visible before > after, the command arguments, callers. Z rows ignore _REC.
void BootLog79VisSet(CEntity* entity, const char* site, int before, const char* fmt, ...);
// BOOTLOG79 _LINKS=1: K row per matrix link of gMatrixList list1 / list2 in list order at the start of each _REC frame (owner, type, model, position hex/dec, IPL, sector,
// static, big building, rw object, lod model).
// BOOTLOG79 also: E row per CRenderer::ScanSectorList (site=sector) / ScanBigBuildingList (site=big) visit of an entity of a wanted model, after the switch on the visibility
// result: sector, entity, vis (0 invisible 1 visible 2 culled 3 streamme), distance, bRequestModel, load state before / after, GetIsVisible, GetIsOnScreen, IsEntityOccluded,
// rw object, lod (model, num lod children, children rendered), own num lod children, model info draw distance, TheCamera.m_fLODDistMultiplier, model info alpha (callers).
void BootLog79Vis(CEntity* entity, const char* site, int sectorX, int sectorY, int vis, float distance, bool requestModel, int stateBefore);
// BOOTLOG79 also: C CEntity::CreateRwObject (after the instance exists), D DeleteRwObject (entry), N end of CObject(CDummyObject*) (dummy had an RwObject, dummy / object heading).
// BOOTLOG81 (log only, off by default): NOTSA_BOOTLOG_EV81=<file> (+_REC=lo-hi[,..], default 0-0; _SLOTS=lo-hi ped pool slots, default all) = ped event rows:
// A CEventGroup::Add (event type, priority, source entity, response task type / will respond for editable events, why: added / noaffect / noadd / full),
// H CEventHandler::HandleEvents entry when the queue or the current event is not empty (queue type:priority:valid, highest, current event), P the TakesPriorityOverCurrentEvent
// result, S the same-event bail-out, U the not-abortable bail-out, T CEventHandler::SetEventResponseTask (event, source, response / physical / attack / say / partial anim task types).
// Rows: tag rec fc timeInMS rc slot model pos, the fields, callers on A / T rows.
// BOOTLOG82 (log only, off by default): NOTSA_BOOTLOG_TM82=<file> (+_REC=lo-hi[,..], default 0-0) = one T row per CTimer::Update: raw render-time delta, paused, ms_fTimeScale at entry
// and exit, fTimeDelta after the scale, divider, frameDelta (the UpdateVariables quotient), step / non-clipped step / old step, the clocks, callers. Rows: tag rec fc rc, fields.
bool Tm82Want();
void BootLog82(const char* fmt, ...);
// BOOTLOG86 (log only, off by default): NOTSA_BOOTLOG_CT86=<file> (+_REC=lo-hi[,..], default 0-0) = camera transition rows: S = end of CCamera::StartTransition,
// I = after the transition interpolation (source before the transition LOS test), L = after that LOS test, E = end of CCamera::Process. Each row: clock, transition
// start / duration / just-started / state, fraction to stop moving, starting source, source speed at start, source when interpolating, active cam mode, source and
// source / target speed over one frame (hex/decimal), plus the row's own fields. Rows: tag rec fc rc, fields, callers.
// X rows (transition branch of CCamera::Process): XT = elapsed, t, targetT, target duration, the four fractions, target when interpolating, starting target, target
// speed at start, the active cam's m_vecTargetCoorsForFudgeInter; XT2 = the interpolated target; XS0 = catch-up source before KeepAwayFromTarget; XF0 = source, target,
// front before the first Normalise (catch-up: f and up too); XF1 = front after it; XU = front and up after SetupFrontAndUp. branch=move / catch.
bool Ct86Want();
void BootLog86(const char* tag, const char* fmt, ...);
bool Ev81Want(const CPed* ped);
void BootLog81(const CPed* ped, const char* tag, const char* fmt, ...);
bool Ik78Want(const CPed* ped);
void BootLog78(const CPed* ped, const char* tag, const char* fmt, ...); // event row (callers appended); "P" rows get no callers
struct Ik78Scope { const CPed* prev; explicit Ik78Scope(const CPed* p); ~Ik78Scope(); };
const CPed* Ik78Ped();
// BOOTLOG92 (log only, off by default): NOTSA_BOOTLOG_LOS92=<file> (+_REC=lo-hi[,..], default 0-0; _SLOTS=lo[-hi] ped pool slots, default 27) = one L row per
// CWorld::GetIsLineOfSightClear made while CPed::ProcessControl / CPedIntelligence::Process of a ped in _SLOTS runs, or with a NaN coordinate (any ped, ped=-1 outside a
// ped scope): ped slot, origin / target (hex/decimal), their sectors, the flags (buildings vehicles peds objects dummies seeThrough cameraIgnore), the result, callers.
// The logged call re-enters GetIsLineOfSightClear once with the same arguments (Los92Busy blocks the nesting); the result is the inner call's.
struct Los92Scope { const CPed* prev; explicit Los92Scope(const CPed* p); ~Los92Scope(); };
bool Los92Want(const float* origin, const float* target);
struct Los92Busy { Los92Busy(); ~Los92Busy(); };
void BootLog92(const float* origin, const float* target, const char* flags, int sox, int soy, int stx, int sty, bool result);
// BOOTLOG93 (log only, off by default): NOTSA_BOOTLOG_NAN93=<file> (+_REC=lo-hi[,..], default 0-999999) = at the start of every OnFrame, an N row for each ped / vehicle /
// object whose non-finite bits changed (1 pos, 2 matrix, 4 move speed, 8 turn speed): kind=slot, model, bits old>new, pos, right / fwd / up, move, turn (hex/decimal).
// BOOTLOG95 (log only, off by default): NOTSA_BOOTLOG_WNT95=<file> (+_REC=lo-hi[,..], default 0-0) = per CWanted::Update a W row: entered (1 = the 1000 ms decay
// branch ran; 0 = the row is taken at the top of Update and the branch is skipped), m_LastTimeWantedDecreased / wanted level / chaos before>after, CWeather::WeatherRegion,
// countryside, CGame::CanSeeOutSideFromCurrArea / currArea, the player vehicle (model, law / heli / plane), noDecay, the player coords (FindPlayerCoors, hex/decimal)
// and presence = the WorkOutPolicePresence(coords, 18) count recomputed by the log (also when noDecay skips the game's call); then a P row per ped of type COP or
// within 25 m (pool slot, model, pedType, alive, distance hex/decimal, counted) and a V row per vehicle that is a law enforcer / POLMAV or within 25 m (slot, model,
// bIsLawEnforcer, status, isPlayerVehicle, distance, counted). Distance as the exe: sqrt((dz^2 + dy^2) + dx^2) in x87 double.
// BOOTLOG96 (log only, off by default): NOTSA_BOOTLOG_IK96=<file> (+_REC=lo-hi[,..], default 0-0; _SLOTS=lo[-hi] ped pool slots, default all) = torso IK rows of those peds.
// Every row: tag, rec, fc, ped slot / model, m_bOffscreen, bUpdateMatricesRequired, m_TorsoOrient yaw / pitch, CPedIK flags (1 gunReached 2 torsoUsed 4 useArm 8 slopePitch
// 10 everything), the keyframe quaternions (x,y,z,w hex) of spine1 (PED_NODE_UPPER_TORSO) / neck / head, then the tag's fields. Tags: G< / G> CPedIK::PointGunInDirection
// (zAngle distance flag normalize; G= limbResult canReach headAngle before the torso rotation), R< / R> RotateTorso (bone node, yaw / pitch, changeRoll), A< / A>
// RotateTorsoForArm (direction), B< / B> CEntity::UpdateAnim's RpAnimBlendClumpUpdateAnimations (step, onScreen), U after CEntity::UpdateRpHAnim's
// RpHAnimHierarchyUpdateMatrices (head bone matrix at), S< / S> CPedIK::PitchForSlope (slope pitch / roll, body roll, limit mult, isDying / bFallenDown, BONE_SPINE quat;
// S> is taken before bSlopePitch is cleared). '<' rows of G / R / A and the U rows get callers.
bool Ik96Want(const CPed* ped);
void BootLog96(const CPed* ped, const char* tag, const char* fmt, ...);
struct Ik96Scope { const CPed* p; const char* tag; Ik96Scope(const CPed* ped, const char* t) : p(Ik96Want(ped) ? ped : nullptr), tag(t) {} ~Ik96Scope() { if (p) BootLog96(p, tag, ""); } Ik96Scope(const Ik96Scope&) = delete; Ik96Scope& operator=(const Ik96Scope&) = delete; };
// BOOTLOG97 (log only, off by default): NOTSA_BOOTLOG_TP97=<file> = CTask pool rows.
//  n / d rows: one per CTask::operator new / operator delete: "n rec fc slot size" / "d rec fc slot" (rec=-1 before the recording / replay starts) of the recorded frames
//    in _REC=lo-hi[,..] (default 0-0); _BOOT=1 also logs the frames before the recording / replay starts. In _CALLERS=lo-hi[,..] (default none) the rows get callers
//    (for d the first caller is the scalar deleting destructor of the concrete task class; the type is not readable in operator delete).
//  s rows: at the start of OnFrame of the recorded frames in _SNAP=lo-hi[,..] (default none): "s rec fc slot type" per allocated pool slot.
//  T rows: per CTaskComplexBeInGroup::MonitorMainGroupTask in _MON=lo-hi[,..] (default none), before the compare: ped slot, the BeInGroup task slot, group id, groupMain
//    slot / type, m_MainTask slot / allocated / the type of the task now in that slot, m_nMainTaskId, differ (groupMain != m_MainTask || type != m_nMainTaskId; -1 = no groupMain).
void BootLog97New(const void* task, size_t size);
void BootLog97Del(const void* task);
bool Tp97MonWant();
void BootLog97Mon(const CPed* ped, const void* self, int groupId, const void* groupMain, int groupMainType, const void* stored, int storedId, int differ);
// BOOTLOG98 (log only, off by default): NOTSA_BOOTLOG_CR98=<file> (+_REC=lo-hi[,..], default 0-0) = corona rows.
//  U< / U> per CRegisteredCorona::Update of a corona with m_bCheckObstacles or id <= 2 (sun glow 1 / sun flare 2): id, position, m_Color.a / m_FadedIntensity
//    before (U<: a is the value before the !m_bRegisteredThisFrame reset), registered, checkObstacles, offScreen, onlyFromBelow, attached, justCreated, fadeSpeed,
//    CCoronas::SunBlockedByClouds, the camera position; U> faded / a / id after, LightsMult. Between them an L row per CWorld::GetIsLineOfSightClear made by that Update
//    (from / to hex, their sectors, result; the call re-enters GetIsLineOfSightClear once with the same arguments, the result is the inner call's, as BOOTLOG92).
//  D rows per CCoronas::DoSunAndMoon: canSeeOut=0 (returns), else vecToSun, far clip, camera, the corona position and which of the RegisterCorona 1 / 2 run.
bool Cr98Want();
struct Cr98Scope { bool prev; explicit Cr98Scope(bool on); ~Cr98Scope(); };
bool Cr98LosWant();
void BootLog98(const char* tag, const char* fmt, ...);
void BootLog98Los(const float* origin, const float* target, int sox, int soy, int stx, int sty, bool result);
bool Wnt95Want();
void BootLog95(const CWanted* w, int entered, int countryside, int noDecay, int chaosBefore, unsigned lastBefore, int wantedBefore);
// BOOTLOG70 (log only, off by default): NOTSA_BOOTLOG_LOS70=<file> (+_REC=lo-hi[,..], default 0-0; _A / _B = ped pool indices, default 15 / 9, -1 = any) = for the
// CWorld::GetIsLineOfSightClear of LookForChatPartners between ped A and candidate B: H row (origin, target), one row per entity of the visited sector lists (skip reason scan / nocol / ignore / cam,
// or the CCollision::TestLineOfSight result hit / miss with type, pool slot, model, pos, right / fwd / up, usesCollision, col model sphere / box / tri counts and bbox) and, for a hit, an X row with
// the col element that hit (S sphere / B box / T triangle, its index, surface, the line in object space)
struct Los70Scope { bool prev; Los70Scope(const CPed* a, const CPed* b, const CVector& origin, const CVector& target); ~Los70Scope(); };
bool Los70On();
void BootLog70Ent(const CEntity* e, const char* res);
void BootLog70Elem(char kind, int i, int surface, const CVector& s, const CVector& e);
bool Ch69Want(const CPed* ped);
int Ch69Slot(const CPed* ped);
void BootLog69(const CPed* ped, const char* tag, const char* fmt, ...);
// BOOTLOG68 (log only, off by default): NOTSA_BOOTLOG_NC68=<file> (+_REC=lo-hi[,..], default 0-0) = S row per RwCameraSetNearClipPlane on Scene.m_pRwCamera (value, active cam mode,
// m_bUseNearClipScript / m_fNearClipScript, callers) and F row after CCamera::Process copies the RW near / far plane into CDraw (final ms_fNearClipZ / ms_fFarClipZ, mode, script flags).
// The RW hook pointer is installed by the first F call.
void BootLog68Final();
// BOOTLOG67 (log only, off by default): NOTSA_BOOTLOG_SV67=<file> (+_REC=lo-hi[,..], default 0-0; _SLOT=ped pool index, default 8) = V row per CCamera::IsSphereVisible(origin, r, matrix)
// reached from CEntity::GetIsOnScreen of that ped: which matrix (inv / mirror), transformed pos, r, CDraw near / far clip z, the 4 frustum normals, the 6 rejection tests
// (1 = that test rejects, in the function's order: near, far, n0, n1, n2, n3), callers
struct Sv67Scope { const CEntity* prev; explicit Sv67Scope(const CEntity* e); ~Sv67Scope(); };
bool Sv67Want();
void BootLog67Sv(const char* which, const CVector& pos, float r, float nearZ, float farZ, const CVector* normals, const int* tests);
// BOOTLOG66 (log only, off by default): NOTSA_BOOTLOG_MP66=<file> (+_REC=lo-hi[,..], default 0-0; _SLOT=ped pool index, default 8) = CPopulation::ManagePed rows of that ped:
// E row at entry (timeInMS, model, player / inVehicle / attached / fadeOut / pedState), D row once pedsRemovalDist is known: dist, onScreen, bound centre / radius, m_nTimeTillWeNeedThisPed,
// creation / camera generation multipliers, bCullExtraFarAway, TheCamera.m_mMatInverse (the first 16 dwords, hex)
void BootLog66Mp(const CPed* ped, const char* tag, float dist);
// BOOTLOG65 (log only, off by default): NOTSA_BOOTLOG_SL65=<file> (+_REC=lo-hi[,..], default 0-0) = L row per CTheScripts::ProcessAllSearchLights Transform (bulb, then housing) of every active
// search light: index, entity, m_Target, bulb position before the transform, tgtBulbDir, rotX (double + float bits), rotZ, forward / up right after SetRotateX, final right / forward / up / pos
void BootLog65Sl(int idx, const char* which, const CEntity* e, const CVector& target, const CVector& bulbPos, const CVector& dir, double rotX, float rotZ, const CVector& fwdRotX, const CVector& upRotX);
// BOOTLOG64 (log only, off by default): NOTSA_BOOTLOG_TM64=<file> (+_REC=lo-hi[,..], default 0-0; _SLOT=ped pool index, default 20) = T row per task manager event of that ped:
// ev (Flush / FlushImm / ClearEvResp / Change:pN|sN / MT:delNonSimple / MT:finished / PC< / PC> = CPed::ProcessControl entry / exit / RemovePed / ~CPed), model, move state, pos,
// every primary (pN=type>type..) and secondary (sN=..) task chain at that moment (Change / MT rows: before the change), 6 callers (offsets from StableId)
void BootLog64Tm(const CPed* ped, const char* ev);
struct Tm64Scope { const CPed* p; explicit Tm64Scope(const CPed* ped) : p(ped) { BootLog64Tm(p, "PC<"); } ~Tm64Scope() { BootLog64Tm(p, "PC>"); } };
// BOOTLOG63 (log only, off by default): NOTSA_BOOTLOG_PEDCOL63=<file> (+_REC=lo-hi[,..], default 0-0; _MODEL=ped model, default 108) = C row per CPedModelInfo::AnimatePedColModelSkinned
// (non-create path) of the ped that owns the clump: callers, usesCollision, attachedTo, ped / clump frame position, bone id 3 hierarchy matrix (world) position, the 12 sphere centres
// (ped space) and radii. Arguments: RpClump*, CColModel*, RpHAnimHierarchy* (void* to keep RW out of this header).
void BootLog63PedCol(const void* clump, const void* colModel, const void* hierarchy);
void BootLog62Pvl(const CEntity* veh, const char* tag, const CVector& origin, float endZ, int ret, const CVector& hit, const CVector& normal, int lighting, int surface, const CEntity* ent);
// BOOTLOG61 R rows: CEntity::CreateRwObject (C, after the instance exists) / DeleteRwObject (D, entry) of the last X entity, any frame, with 6 callers (offsets from StableId)
void BootLog61Rw(char kind, const CEntity* e);
// BOOTLOG59 (log only, off by default): NOTSA_BOOTLOG_PRE59=<file> (+_REC=lo-hi[,..] recorded frames, default 0-0) = V row per vehicle that CRenderer::PreRender calls PreRender on
// (list: l lods, v visible, s superlods, i invisible, a alpha, u alpha underwater; order index, vehicle slot / model, ptr id, pos hex, m_bOffscreen before), H row per CAutomobile::DoHeliDustEffect
// (vehicle, distSqr hex, rotor speed, subtype, exit stage: D dist >= 50 m, R rotor < 0.1125, T not heli / plane, Z too high, F fx create failed, C created, U updated; rand count entry / exit, 4 callers)
void BootLog59Pre(char list, const CEntity* e);
struct Heli59Scope { const CEntity* v = nullptr; char stage = 'U'; float dist = 0.f; uint64_t rc0 = 0; Heli59Scope(const CEntity* veh); ~Heli59Scope(); };
void BootLog57Begin();
void BootLog57Occ(int interior, int idx, int ok, const void* active);
void BootLog57Rm(int o, int i, int distO, int distI);
void BootLog57End(int numActive);
void BootLog57Ent(const CEntity* e, char stage, int result, int activeIdx, const CVector& center, const CVector* scr, float radius);
void BootLog46Scan(const CEntity* e, int vis, int site, int sectorX, int sectorY);
void BootLog46PreRender(const CEntity* e);
void BootLog46Frame();
struct Ped45Scope { const char* tag = nullptr; const CEntity* e = nullptr; float st[26]{}; Ped45Scope(const char* t, const CEntity* ent); ~Ped45Scope(); };
void BootLog45Anim(const CEntity* ped, float pitch, float speed, int mission);
void BootLog45Row(const char* kind);
// BOOTLOG45 vehicle target (+_VEH=vehicle pool slot): the generic scopes (CPhysical / CPlaceable / CBike / CBmx ProcessControl) log that vehicle too (who=veh), every row has seq = order index,
// W / E / X rows list both; Q row = entry of CPed::SetPedPositionInCar / CTaskSimpleCarDrive::SetPedPosition for the ped: the vehicle's and the ped's right / forward bits + 5 callers (offsets from StableId)
void BootLog45Q(const char* tag, const CEntity* ped);
struct Gang44Scope { const char* fn = nullptr; const CPed* ped = nullptr; uint64_t rc0 = 0; char chain[160]{}; char callers[96]{}; char extra[256]{}; Gang44Scope(const char* f, const CPed* p); ~Gang44Scope(); };
void BootLog44Frame();
void BootLog43Obj(const char* tag, const CEntity* e);
void BootLog43World();
struct Obj43Scope { const char* tag; const CEntity* e; Obj43Scope(const char* t, const CEntity* ent); ~Obj43Scope(); };
bool BootLog42On(const char* sysName);
// BOOTLOG60 (same file / windows / _SYS filter as BOOTLOG42): P row after the cull / Process decision of FxSystem_c::Update: ran = Process() was called, result, m_fCurrentTime before / after,
// m_UseConstTime, m_nConstTime, m_nTimeMult, timeDelta, the m_bEnabled flag of every prim (bit i = prim i), rand count before / after (draws inside Process: particle creation)
uint64_t RandCountNow();
//! log only: >0 inside a RandIsolate scope (draws there are NOT in RandCountNow / the rand journal; they advance only isoTot), cumulative isolated draws, the current LCG state
int      IsoDepthNow();
uint64_t IsoRandTotNow();
uint32_t RngStateNow();
// BOOTLOG60 U row (same file / windows; system name looked up from the emitter's own m_System): FxEmitter_c::Update entry: emitter, its m_System, m_bEnabled, m_System->m_stopParticleCreation
void BootLog60Emit(const void* emitter, const void* system, uint32_t nameKey, int enabled, int stop, float curTime, float dt);
// (+ m_stopParticleCreation before / after, the blueprint's m_fLength / m_fLoopIntervalMin, m_LoopInterval, each prim's FxPrimBP_c::m_Type)
void BootLog60Proc(const char* sysName, const void* sys, int ran, int result, float t0, float t1, int useConst, int constTime, int timeMult, float timeDelta, int primMask, int numPrims, uint64_t rc0,
                   int stop0, int stop1, float length, float loopMin, float loopInterval, const int* primTypes);
void BootLog42Row(const char* sysName, const void* sys, int playStatus, int killStatus, int playMode, float cullDist, float camDist, float prevCamDist, const float* camPos, const float* matPos,
                  const void* parent, const float* parentPos, const float* localPos, int vis, int culled, int prevCulled);
struct Hud33Scope { const char* tag; explicit Hud33Scope(const char* t); ~Hud33Scope(); };
//! BOOTLOG23 (log only, off by default, pure reads in every argument). NOTSA_BOOTLOG_IFP23=<file> (+ _IDS=lo-hi, default 25575-25754 = all IFP ids; _REC=hi, default 2):
//! rows for the WHOLE run (boot included, rec=-1 before rr_start) until recorded frame hi: Q = CStreaming::RequestModel, X = RemoveModel (any state), C = ConvertBufferToObject (state before),
//! A = anim block ref add/remove, B = anim block register / ANP23 load (block index -> id), all with the caller chain (offsets from StableId); S = snapshot of every id in range that is not
//! NOT_LOADED (state, flags, block name, IsLoaded, RefCnt) at the first CStreaming::Update of boot and of every recorded frame 0..hi.
void BootLog23Block(const char* what, int idx, const char* name);
//! BOOTLOG24 (log only, off by default, pure reads in every argument). NOTSA_BOOTLOG_SND24=<file> (+ _REC=lo-hi, default 2340-2349; _LIST=a,b,.. recorded frames with a full slot list, default 0,2348):
//! N = once per recorded frame (CStreaming::Update entry; CAESoundManager::Service never runs under the NoAudio pin): in-use / physically playing count of the 300 virtual sound slots
//! (rec 0, every frame of the window, and every frame whose count changed), L = one row per in-use slot on the _LIST frames
//! (index, bank slot, sound id, event, physical, audio entity class + owner entity), R = CAESoundManager::RequestNewSound (bank, sound, event, granted slot or -1 = table full, in-use count, caller chain).
void BootLog24Snap(const void* sounds, int n);
void BootLog24Req(const void* sound, int slot, const void* sounds, int n);
//! BOOTLOG25 (log only, off by default, pure reads in every argument). NOTSA_BOOTLOG_OCCL=<file> (+ _REC=lo-hi, default 3140-3180):
//! W = one row per COcclusion::ProcessBeforeRendering call for the WHOLE run (boot included, rec=-1 before rr_start) until recorded frame hi:
//! call number, outside/interior, far-away walk index at entry and exit (ListWalkThroughFA), steps walked, moves far->near / near->far, NumActiveOccluders before / after the removal pass;
//! P = for every call in the window: list heads, the far-away walk (id, f = stays far, m = moved to nearby), the nearby walk (id, n = stays, x = moved to far, +p = ProcessOneOccluder passed),
//! interior passes (i), NumActiveOccluders before / after the removal pass, camera position.
void BootLog25Begin(bool outside, int walk, int prevWalk, int farList, int nearList);
//! BOOTLOG26 (log only, off by default, pure reads in every argument). NOTSA_BOOTLOG_CAM26=<file> (+ _REC=lo-hi[,lo-hi..], default 3224-3227,3357-3362):
//! C rows inside the recorded-frame windows: tag + named float values (hex bits / decimal) at the steps of CCam::Process_FollowCar_SA (car.*),
//! CCam::Process_FollowPed_SA (ped.*) and CCamera::CameraColDetAndReact (col.*); seq = row number within the game frame.
void BootLog26Cam(const char* tag, const char* names, std::initializer_list<float> v);
//! BOOTLOG27 (log only): same file / windows as BootLog26Cam; R row = tag + return address ra and the address of this function (self),
//! so RVA(ra) = ra - self + RVA(notsa::rr::BootLog26Ra) from the exe map.
void BootLog26Ra(const char* tag, const void* ra);
//! BOOTLOG28 (log only, off by default, pure reads in every argument). NOTSA_BOOTLOG_BUOY28=<file> (+ _REC=lo-hi[,lo-hi..], default 4880-4887):
//! B rows inside the recorded-frame windows: tag + named float values (hex bits / decimal) at the steps of cBuoyancy::ProcessBuoyancyBoat (bb.*),
//! CVehicle::ProcessBoatControl (bc.*) and CBoat::ProcessControl (bt.*); seq = row number within the game frame.
void BootLog28Buoy(const char* tag, const char* names, std::initializer_list<float> v);
//! BOOTLOG29 (log only, off by default, pure reads). NOTSA_BOOTLOG_COL29=<file> (+ _REC=lo-hi[,lo-hi..], default 5032-5033,5037-5038):
//! ped x vehicle collision steps inside the recorded-frame windows. P rows = the col points ProcessEntityCollision returned in
//! CPhysical::ProcessCollisionSectorList; A rows = entry (.in) / exit (.out) of CPhysical::ApplyCollision / ApplySoftCollision (1- and 2-sided),
//! ApplyCollisionAlt, ApplyFriction (2-sided; the 1-sided one only for the col point logged last): both entities (type, pool index, model,
//! moveSpeed, turnSpeed, mass, turnMass, static, fakePhysics, flags), the col point and the damage intensities / friction / Alt out speeds.
//! _MODEL=m[,m..] (optional) = a vehicle of one of the models against any entity (and the 1-sided rows of that vehicle) instead of ped x vehicle.
void BootLog29Pts(CEntity* a, CEntity* b, const CColPoint* cps, int n);
//! BOOTLOG30 (log only, off by default, pure reads). NOTSA_BOOTLOG_WAT30=<file> (+ _REC=lo-hi[,lo-hi..], default 60-70,570-580,1590-1605):
//! W rows = every write of TheCamera.m_fDistanceToWater over the whole recording (CWaterLevel::FindNearestWaterAndItsFlow exits, the
//! CGameLogic restart override) with the caller's return address; B rows = the CBirds::Update biome read (whole recording);
//! F rows = the value every frame of the windows, before CWaterLevel::PreRenderWater.
void BootLog30Wat(const char* tag, float closestDist, const void* ra);
void BootLog30Frame(const char* tag);
void BootLog30Bird(int numToCreate);
//! BOOTLOG31 (log only, off by default, pure reads). NOTSA_BOOTLOG_PHY31=<file> (+ _REC=lo-hi[,lo-hi..], default 2673-2676,1036-1039;
//! _MODEL=m[,m..], default 441,435): entry (.in, with the arguments) / exit (.out) of the CPhysical / CAutomobile / CTrailer / CVehicle::ProcessWheel
//! physics steps of a vehicle of one of the models (as `this` or as the other entity) inside the recorded-frame windows, with
//! moveSpeed / turnSpeed / position / forward / up / friction speeds / force / torque / centre of mass / mass / turnMass of the entity.
//! The .in rows end with the caller chain (callers=, offsets for rd44b). p.rec = CPhysical::AddCollisionRecord (B = the collided entity). e.rwm = the end of
//! CEntity::UpdateRwMatrix: args rwpos = the RwFrame (modelling) matrix position just written, A.pos = the CMatrix position. a.swing / a.swingend = CAutomobile::
//! ProcessSwingingDoor entry / return (node, door, m_angle, m_prevAngle, m_angVel, state); a.open = CAutomobile::OpenDoor (B = the ped; ratio, angle before);
//! a.prerender = CAutomobile::PreRender (callers = which render list).
struct Phy31Scope {
    const char* tag; const CEntity* e; const CEntity* e2; bool on; bool cc = false; bool pc = false; // pc = BOOTLOG166 PEDCOL mode (rows go to the NOTSA_BOOTLOG_PEDCOL file)
    Phy31Scope(const char* tag, const CEntity* e, const CEntity* e2 = nullptr, const char* names = nullptr, std::initializer_list<float> v = {});
    ~Phy31Scope();
};
//! BOOTLOG166 PEDCOL (log only, off by default, pure reads): NOTSA_BOOTLOG_PEDCOL=<file>, NOTSA_BOOTLOG_PEDCOL_SLOT (ped pool slot, default 19), NOTSA_BOOTLOG_PEDCOL_REC (recorded frames, default 8276-8277).
//! Reuses the Phy31Scope hooks (rows `Y ... p.<fn>.in/out`, args, partners A/B with ms/ts/pos/fwd/up, callers on `in`) for every physical function whose this/partner is the slot ped; ped state tail (standing, ground normal, damage fields) on every row;
//! `P` rows = the colpoints of every ProcessEntityCollision of the slot ped (sector list / shift sector list).
void BootLog166Pts(const CEntity* a, const CEntity* b, const CColPoint* cps, int n, const char* where);
//! BOOTLOG171 CARCOL (log only, off by default, pure reads): NOTSA_BOOTLOG_CARCOL=<file>, _SLOT (vehicle pool slot, default 11), _REC (default 8275-8275). Same Y/P rows as PEDCOL for the car (plus pass=<CWorld::Process pass>, WATCH.right), S rows = car state after a World::Process stage.
void BootLog171Pass(const char* name);
void BootLog171Stage(const CEntity* e, const char* tag);
//! BOOTLOG178 PLACEROAD (log only, off by default, pure reads): NOTSA_BOOTLOG_PLACEROAD=<file>, _REC (default 7765-7765), _MODEL (default 584). pr.entry / pr.probe (each ProcessVerticalLine) / pr.zProbes / pr.zOffset / pr.exit rows of CAutomobile::PlaceOnRoadProperly.
bool BootLog178On(const CEntity* veh);
void BootLog178Entry(const CEntity* veh, float fStartY, float fEndY, const CVector& pos, const CVector& fwd, const CVector& front, const CVector& rear);
void BootLog178Pvl(const CEntity* veh, const char* tag, const CVector& org, float endZ, int ret, const CColPoint& cp, const CEntity* ent);
void BootLog178Z(const CEntity* veh, const char* tag, float frontZ, float rearZ, float hFront, float hRear);
void BootLog178Exit(const CEntity* veh);
//! BOOTLOG179 TRAILERPHYS (log only, off by default, pure reads): NOTSA_BOOTLOG_TRAILERPHYS=<file>, _REC (default 7764-7767), _TOWREC (default 7755-7767), _MODEL (default 584). tp.<tag> state rows (Tp179Scope entry/end), tp.branch rows (ProcessControl branch), tp.tow.in / tp.tow.out rows of SetTowLink / BreakTowLink.
bool BootLog179On(const CEntity* veh);
void BootLog179State(const CEntity* veh, const char* tag);
void BootLog179Branch(const CEntity* veh, const char* branch);
struct Tp179Scope { bool on = false; const char* tag = nullptr; const CEntity* e = nullptr; Tp179Scope(const char* tag, const CEntity* e); ~Tp179Scope(); };
struct Tw179Scope { bool on = false; const char* tag = nullptr; const CEntity* e = nullptr; int st0 = 0; Tw179Scope(const char* tag, const CEntity* e, const CEntity* other, int arg); bool Ret(bool r); };
//! BOOTLOG180 BULLETLOS (log only, off by default, pure reads): NOTSA_BOOTLOG_BULLETLOS=<file>, _REC (default 8276-8276), car slot = NOTSA_BOOTLOG_BULLETFORCE_SLOT. bl.entry (first DoBulletImpact of the rec), bl.line / bl.prim / bl.final (CCollision::ProcessLineOfSight on the slot car's main col model).
extern const CEntity* g_Bl180Ent; //!< the watched car whose main col model CWorld is line-testing right now (null otherwise)
bool BootLog180Match(const CEntity* e);
void BootLog180Entry(const CVector& s, const CVector& e, const CEntity* firedBy, const CEntity* victim);
void BootLog180Line(const CColLine& ws, const CMatrix& transform, const CMatrix& inv, const CColLine& os, float maxTouch);
void BootLog180Prim(const char* kind, int idx, float before, float after, const CColPoint& cpOS);
void BootLog180Final(bool hit, float minT, float maxT, const CColPoint& cpOS, const CColPoint& cpWS);
//! BOOTLOG181 ANIMREF (log only, off by default, pure reads): NOTSA_BOOTLOG_ANIMREF=<file>, _REC (default 0-16375), _BLOCK (default 81), _LISTREC (default 16375-16375), _DFF (default 1267). ar.ref = every refcount write of the block (callers), ar.list / ar.item = loaded-list positions (from the removal end), loadState, flags, refs of the block's ifp and the dff.
void BootLog181Ref(const char* fn, int index, int before, int after);
void BootLog181List(const char* where);
//! BOOTLOG182 IPLPOOL (log only, off by default, pure reads): NOTSA_BOOTLOG_IPLPOOL=<file>, _REC (default 0-27309), _IPLLO/_IPLHI (default 25255-25510 streaming ids), _LOADEDREC (default 27300-27300). ip.ipl = after each CIplStore::LoadIpl / RemoveIpl in the id range (building + dummy pool used, first free slot, m_LastFreeSlot); ip.loaded = loaded flag of every IplDef in the range, once in the _LOADEDREC rec.
void BootLog182Ipl(const char* what, int slot);
void BootLog182Frame();
//! BOOTLOG183 TRAILERFORCE (log only, off by default, pure reads): NOTSA_BOOTLOG_TRAILERFORCE=<file>, _REC (default 7765-7765), _MODEL (default 584). tf.ctx.in/out = CTrailer::ProcessControl scope, tf.entry = supportRatios / towed ratios, tf.mark = trailer mv/tv at a named point, tf.op = every CPhysical::ApplyForce / ApplyMoveForce / ApplyTurnForce while the trailer's scope is open (target, force, point, current tag/idx, mv/tv of target and of the trailer after the call), tf.call.in/out = RAII named call (wheel spring i, support spring i, damping, link calls).
void BootLog183Entry(const CEntity* trailer);
void BootLog183Mark(const CEntity* self, const char* tag, int idx);
struct Tf183Scope { bool on = false; const CEntity* prev = nullptr; const char* tag = nullptr; Tf183Scope(const char* tag, const CEntity* e); ~Tf183Scope(); };
struct Tf183Call { bool on = false; const char* tag = nullptr; int idx = 0; const CEntity* e = nullptr; const char* prevTag = nullptr; int prevIdx = 0; Tf183Call(const CEntity* e, const char* tag, int idx); ~Tf183Call(); };
struct Tf183Op { bool on = false; const CEntity* target = nullptr; const char* kind = nullptr; float f[3] = {}, p[3] = {}; Tf183Op(const CEntity* target, const char* kind, const CVector& force, const CVector* point); ~Tf183Op(); };
//! BOOTLOG184 GUNBONE (log only, off by default, pure reads): NOTSA_BOOTLOG_GUNBONE=<file>, _FC (default 9241; rows for fc in [FC-3, FC]), _PED (default 291, ped pool slot). gb.firegun = CTaskSimpleUseGun::FireGun entry (bone index, RwMatrix of the hand bone, computed ray start origin + barrel pos, IK pitch/yaw/flags, task state), gb.anim = every animation association of the ped with blend amount / time / anim id.
bool BootLog184On(const CEntity* ped);
void BootLog184Anim(const CEntity* ped, const void* task, const char* tag);
void BootLog184Fire(const CEntity* ped, const void* task, bool isLeftHand, const CVector& origin, const CVector& barrelPos, int facingL, int facingR, bool preRender);
//! BOOTLOG185 POPOPS (log only, off by default, pure reads): NOTSA_BOOTLOG_POPOPS=<file>, _REC (default 29120-29127). po.frame = ped / vehicle pool used count + first free slot at CWorld::Process entry (at=entry) and exit (at=exit); po.new = CPed / CVehicle operator new (slot, 3 callers); po.new.info = model / createdBy / pos of that object at the next event; po.del = operator delete (slot, model, createdBy, pos, 3 callers). kind P = ped, V = vehicle.
void BootLog185New(char kind, const void* p);
void BootLog185Del(char kind, const void* p);
struct Po185Frame { Po185Frame(); ~Po185Frame(); };
//! BOOTLOG177 ENEXSEED (log only, off by default, pure reads): NOTSA_BOOTLOG_ENEX=<file>, _REC (default 27300-27309). ex.srand = timed-enex srand in CEntity::CreateEffects (seed, entity pool + slot, model, days/hours), ex.first = first rand output after it, ex.pools = building / dummy pool counts + first free slot once per rec, ex.bld.create / ex.bld.delete = CBuilding operator new / delete (slot, model, callers), ex.bld.model = model of a created slot.
bool BootLog177On();
void BootLog177Enex(const CEntity* e, uint32_t seed, int days, int hours);
void BootLog177Draw(uint64_t idx, uint32_t val);
void BootLog177Pools(const char* tag);
void BootLog177Bld(bool create, int slot, int model);
//! BOOTLOG176 STREMOVE (log only, off by default, pure reads): NOTSA_BOOTLOG_STREMOVE=<file>, _REC (default 16375-16375). sr.list = first 40 entries of the loaded list from the removal end (at CStreaming::Update entry), sr.<fn> in/out = RemoveLeastUsedModel / MakeSpaceFor / RemoveModel (victim id, type, refs, state, flags) / RemoveAllUnusedModels / RemoveUnusedModelsInLoadedList / DeleteLeastUsedEntityRwObject / RemoveLoadedVehicle / RemoveLoadedZoneModel with mem before/after and callers, sr.anim.* = CAnimManager RemoveAnimBlock / RemoveAnimBlockRef / RemoveAnimBlockRefWithoutDelete / RemoveLastAnimFile.
bool BootLog176On();
void BootLog176Row(const char* tag, int skip, const char* fmt, ...);
void BootLog176List();
struct Sr176Scope { const char* tag; bool on = false; unsigned mem0 = 0; Sr176Scope(const char* tag, long long a, long long b, int victim = -1); ~Sr176Scope(); };
//! BOOTLOG186 STREAMOPS (log only, off by default, pure reads): NOTSA_BOOTLOG_STREAMOPS=<file>, _REC (default 29120-29130). so.<fn> in/out = RequestModel / RemoveModel / ConvertBufferToObject / FinishLoadingLargeFile / MakeSpaceFor (id, flags, load state before/after, mem before/after, 4 callers), so.frameEnd = ms_memoryUsedBytes + ms_numModelsRequested at the end of CStreaming::Update.
bool BootLog186On();
struct So186Scope { const char* tag; int id; bool on = false; unsigned mem0 = 0; int ls0 = 0; So186Scope(const char* tag, int id, int flags); ~So186Scope(); };
struct So186Frame { So186Frame(); ~So186Frame(); };
//! BOOTLOG187 LOADTOUCH (log only, off by default, pure reads): NOTSA_BOOTLOG_LOADTOUCH=<file>, _FC (28134-28135,28461-28463), _IDS (1220,1221,1230,1227,1522), _POSFC (28463-28464). lt.touch = RequestModel of a loaded model with those ids (loaded-list position before/after, entity, sector/list/index, 8 callers), lt.pos = positions at CStreaming::Update entry.
struct So187Scope { int id; int flags; bool on = false; int pos0 = -1; So187Scope(int id, int flags); ~So187Scope(); };
void BootLog187Ctx(const void* entity, int sectorX, int sectorY, const char* list, int idx);
void BootLog187Pos();
//! BOOTLOG188 FRAMELTM (log only, off by default, pure reads): NOTSA_BOOTLOG_FRAMELTM=<file>, _FC (default 8700-8730), _REC (default 0-110); a row is written when the fc OR the rec is in a range. fl.tow.in/out = tow-point getters (CAutomobile/CTrailer GetTowBarPos/GetTowHitchPos) with the vehicle's frame state, fl.getltm = RwFrameGetLTM of a vehicle's CAR_MISC_A frame or one that refreshed the hierarchy LTM, fl.updobj = RwFrameUpdateObjects on a vehicle frame, fl.sync.* = camera BeginUpdate dirty-frame sync (vehicles with a dirty hierarchy), fl.ent = UpdateRwMatrix / UpdateRwFrame / SetPosn / SetOrientation / SetHeading / script opcode on a vehicle.
struct Fr188TowScope { bool on = false; const char* fn = nullptr; const CEntity* e = nullptr; const CVector* out = nullptr; Fr188TowScope(const char* fn, const CEntity* e, const CEntity* attachTo, const CVector& out); ~Fr188TowScope(); };
struct Fr188EntScope { bool on = false; const char* tag = nullptr; const CEntity* e = nullptr; Fr188EntScope(const char* tag, const CEntity* e); ~Fr188EntScope(); };
void BootLog188Ev(const void* placeableOrEntity, const char* tag, float a, float b, float c); //!< a vehicle event row (no-op unless the pointer is in the vehicle pool and the window is on)
//! BOOTLOG189 FRUSTUM (log only, off by default, pure reads): NOTSA_BOOTLOG_FRUSTUM=<file>, _REC (default 0-3,26290-26295). fq.frustum = first CCamera::CalculateFrustumPlanes per frame (RsGlobal size, CDraw aspect/FOV, RW camera view window/near/far/frame buffer, window size, widescreen flags, the 4 normals + effective aspect + RW frustum planes), fq.write = every write of RsGlobal.maximumWidth/Height / CDraw::ms_fAspectRatio from startup (3 callers), fq.viewwindow = every RwCameraSetViewWindow.
void BootLog189Frustum(const void* camera, bool mirror);
void BootLog189Write(const char* what, int a, int b, float f);
//! BOOTLOG190 ARMIK (log only, off by default, pure reads): NOTSA_BOOTLOG_ARMIK=<file>, _FC (default 9239-9242), _MODEL (ped model, default 291), _SLOT (ped pool slot, default 6, -1 = any), _BN (fc of the 32-matrix dump, default 9241).
//! ak.row = one row per IK / anim / pre-render step of that ped (local keyframe quaternion + translation of pelvis, spine, spine1, right clavicle / upper arm / forearm / hand, torso IK state, hash of ALL local keyframes vs the hash the LTM was built from = stale flag, callers last),
//! ak.ltm = LTM (RpHAnim matrix array) of the same 7 nodes, ak.ikc / ak.ikc.link = IKChain state of the ped's active chains, BN / BT / BA = all hierarchy matrices at FireGun entry.
bool BootLog190On(const CEntity* ped);
void BootLog190Row(const CEntity* ped, const char* tag, const char* fmt, ...);
void BootLog190Ltm(const CEntity* ped, const char* tag);
void BootLog190Chains(const CEntity* ped, const char* tag);
void BootLog190Fire(const CEntity* ped, const char* tag, bool full);
void BootLog190Built(const CEntity* ped); //!< after RpHAnimHierarchyUpdateMatrices: records the local-keyframe hash the LTM was built from
void BootLog190AnimEnd(const void* clump, bool onScreen);
void BootLog190Global(const char* tag);
struct Ak190Scope { const CEntity* p; char tag[40]; Ak190Scope(const CEntity* ped, const char* name); ~Ak190Scope(); Ak190Scope(const Ak190Scope&) = delete; Ak190Scope& operator=(const Ak190Scope&) = delete; };
//! BOOTLOG192 TASKPOOL (log only, off by default, pure reads): NOTSA_BOOTLOG_TASKPOOL=<file>, _REC (default 10155-10159), _MODEL (default 291), _SLOT (default 6, -1 any).
//! tp.new / tp.del = every CTask pool alloc / free in the window (idx, type, firstFree before->after, callers), tp.mon = CTaskComplexBeInGroup::MonitorMainGroupTask pointer identity of the group main task vs m_MainTask, tp.mon.abort = m_pSubTask->MakeAbortable result, tp.alloc.* = CTaskAllocatorKillThreatsBasic::AllocateTasks steps.
int  BootLog192FF();
//! BOOTLOG193 POOLDUMP: NOTSA_BOOTLOG_POOLDUMP=<file>, _REC=<list/ranges>; one POOLDUMP line per listed rec before the first CTask new/delete.
void BootLog193Dump();
//! BOOTLOG194 COPBIKE: NOTSA_BOOTLOG_COPBIKE=<file>, _REC (default 7368-7374); rows only for MODEL_COPBIKE vehicles with a driver.
bool BootLog194On(const CVehicle* v);
const char* BootLog194Fl(float x);
void BootLog194Msg(const CVehicle* v, const char* fmt, ...);
void BootLog194Task(const CVehicle* v, const char* tag);
void BootLog194Entry(const CVehicle* v, const char* site);
void BootLog192New(const void* task, size_t size, int ffBefore);
void BootLog192Del(const void* task);
void BootLog192Mon(const CPed* ped, const void* self, int groupId, const void* groupMain, const void* stored, int storedId); //!< groupMain / stored are CTask*
bool BootLog192Abort(const CPed* ped, const void* self, bool result);
struct Tk192Scope { bool on; Tk192Scope(const char* what); void Step(const char* what); ~Tk192Scope(); Tk192Scope(const Tk192Scope&) = delete; Tk192Scope& operator=(const Tk192Scope&) = delete; };
//! BOOTLOG175 PEDEVENTS (log only, off by default, pure reads): NOTSA_BOOTLOG_PEDEVENTS=<file>, _REC (default 13538-13539), _PED (ped handle, default 7685). pe.add / pe.remove / pe.removeInvalid / pe.flush = CEventGroup ops on the ped, pe.he.enter / he.exit = HandleEvents queue + tree, pe.he.winner / he.computed = chosen event and ComputeEventResponseTask result, pe.setResponse = SetEventResponseTask.
bool BootLog175On(const CPed* p);
void BootLog175Row(const char* tag, const CPed* ped, const CEvent* ev, bool callers, const char* fmt, ...);
void BootLog175Queue(const char* tag, const CPed* ped, const CEvent* cur, const CEvent* unused);
//! BOOTLOG174 BULLETFORCE (log only, off by default, pure reads): NOTSA_BOOTLOG_BULLETFORCE=<file>, _SLOT (vehicle pool slot, default 11), _REC (default 8276-8276). bf.hit = DoBulletImpact vehicle branch (colpoint, car pos, force build, ApplyForce point), bf.in / bf.calc / bf.out = CPhysical::ApplyForce impl on the slot car (matrix, com, mass, flags, diff, cross, ms/ts before/after).
bool BootLog174On(const CEntity* e);
void BootLog174Hit(const CEntity* veh, const CColPoint& cp, float mult, float mass, float massRecip, float mn, float k, const CVector& force, const CVector& rel);
void BootLog174In(const CPhysical& p, const CVector& force, const CVector& point, const CVector& ms, const CVector& ts, bool upd, bool isFriction);
void BootLog174Calc(float turnMass, const CVector& com, const CVector& point, const CVector& turnForce, const CVector& diff, const CVector& cross, float inv);
void BootLog174Out(const CVector& ms, const CVector& ts);
struct Col29Scope {
    const char* tag; CEntity* a; CEntity* b; const CColPoint* cp; const float* f1; const float* f2; const CVector* v1; const CVector* v2; bool on;
    Col29Scope(const char* tag, CEntity* a, CEntity* b, const CColPoint* cp, const float* f1 = nullptr, const float* f2 = nullptr, const CVector* v1 = nullptr, const CVector* v2 = nullptr);
    ~Col29Scope();
};
void BootLog25Ev(char kind, int id);
void BootLog25Mid(int walk, int numActive);
void BootLog25End(int numActive);
//! BOOTLOG20 (log only, off by default, pure reads in every argument). NOTSA_BOOTLOG_AUD20=<file> (+ _REC=lo-hi, default 966-970): B/E rows = scope around CProjectileInfo::AddProjectile and CWeapon::FireProjectile (entry / exit with rand counts),
//! P rows = branch points (tag + source line), A rows = audio state at CAEGlobalWeaponAudioEntity::ProjectileFire (bank loader state for the bank / slot about to be ensured).
struct BootLog20Scope {
    BootLog20Scope(const char* tag, const void* entity, int type);
    ~BootLog20Scope();
    BootLog20Scope(const BootLog20Scope&) = delete;
    bool m_on = false; const char* m_tag = ""; uint64_t m_rc0 = 0;
};
void BootLog20Pt(const char* tag, int line, const void* entity, int a = 0, int b = 0);
void BootLog20Audio(const char* tag, int line, int weaponType, int bank, int slot);
//! BOOTLOG20 NOTSA_BOOTLOG_AUD20_LOAD=<file> (all frames, boot included): CAEMP3BankLoader request rows, kind Q = request queued (AddRequest), D = request completed (bank / sound now in the slot); with the caller chain
void BootLog20Load(char kind, int bank, int slot, int sound);
void BootLogStream(int modelId, int flags);
//! BOOTLOG3 (NOTSA_BOOTLOG_LS2): kind Y = CPhysical ctor, Q = RequestModel, V = ConvertBufferToObject
void BootLogLs2(char kind, int id, int flags);
//! BOOTLOG4 (NOTSA_BOOTLOG_MOD)
void BootLogMod(char kind, int id, int flags);
void BootLogLsPool(const char* tag);
void BootLogEnex(const void* entity, uint32_t seed);
void BootLogModFrame();
void BootLogMain(const char* tag);
void BootLogTimer();
//! BOOTLOG6: PickRandomCar window (file or null), loaded-car-group change row (kind A add, R remove, K clear, C reclassify)
FILE* BootLogPick();
void BootLogCarGroup(char kind, const void* group, int model);
//! BOOTLOG7 (NOTSA_BOOTLOG_SMOKE=<file>, boot fc 700-720): CTaskSimpleCarDrive::ProcessPed row (smoke-anim roll or why not), per-frame pool counts, ped/vehicle pool removals, car-drive task aborts. Log only.
struct SmokeScope {
    SmokeScope(const void* ped, const void* task); ~SmokeScope(); SmokeScope(const SmokeScope&) = delete;
    void Block(const void* held, int heldModel, bool looking, bool smokeModel); //!< reached the smoke block: the values its condition reads
    bool m_on = false, m_block = false; const void* m_ped; const void* m_task; uint64_t m_rc0 = 0; const void* m_held = nullptr; int m_heldModel = -1; bool m_looking = false, m_smoke = false;
};
void BootLogSmokeFrame();
//! BOOTLOG8 (NOTSA_BOOTLOG_BMX / NOTSA_BOOTLOG_STATIC): BMX rows, static-waiting-for-collision rows. Log only.
void BootLog8Frame();
void BootLogStaticLeave(const void* entity);
void BootLogStaticPC(const void* entity);
//! BOOTLOG9 (NOTSA_BOOTLOG_F177=<file>, rows only in recorded frames NOTSA_BOOTLOG_F177_FRAMES=lo-hi, default 176-177): GenerateOneRandomCar / ChooseModel / FindObjectsKindaColliding rows, pool and streaming listings. Log only.
bool BootLog9On();
void BootLog9Printf(const char* fmt, ...);
void BootLog9Frame();
void BootLog9KcBegin(float x, float y, float z, float radius, bool b2D, int maxCount, int scanCode, int sx0, int sy0, int sx1, int sy1, bool bld, bool veh, bool ped, bool obj, bool dum);
void BootLog9KcSector(int x, int y);
void BootLog9KcEnt(const void* entity, float px, float py, float pz, float radius, float thr, bool b2D, int count, int maxCount);
void BootLog9KcEnd(int count);
//! BOOTLOG10 (NOTSA_BOOTLOG_LS10=<file>): CStreaming::LoadScene entry / exit, phases, sector-list scan counters, RequestModel rows, watched ids. Log only.
void BootLog10LoadScene(bool entry, float x, float y, float z);
void BootLog10Phase(const char* name);
void BootLog10Sector(int x, int y);
void BootLog10List(int kind); //!< 0 buildings, 1 objects, 2 dummies
void BootLog10AM(float px, float py, float radius, float minx, float miny, float maxx, float maxy, int inner, int outer, int psx, int psy, int sx0, int sy0, int sx1, int sy1, bool begin);
void BootLog10Rej(int reason, const void* entity); //!< 0..7 reject reason of ProcessEntitiesInSectorList, 8 = requested
void BootLog10Ctx(const void* entity, const char* site);
void BootLog10Big(const void* entity, float px, float py, float pz, float farClip, bool result, bool end);
void BootLog10Req(int modelId, int flags);
//! BOOTLOG11 (NOTSA_BOOTLOG_SQ11=<file>, boot fc 1066-1112): streaming request queue, IsVeryBusy inputs, m_loadingPriority writes, RequestModel / RemoveModel rows with caller chains and the running script command. Log only.
void BootLog11Cmd(const void* script, unsigned op, bool begin);
void BootLog11Site(const char* site);
void BootLog11Frame(const char* where);
void BootLog11Prio(const char* site, int oldv, int newv);
void BootLog11Busy(bool result);
void BootLog11Req(int modelId, int flags);
void BootLog11Remove(int modelId);
void BootLog11Conv(int modelId, const char* via); //!< BOOTLOG13: a model converted (CStreaming::ConvertBufferToObject)
//! BOOTLOG16 (NOTSA_BOOTLOG_VEH16=<file>, window NOTSA_BOOTLOG_VEH16_REC=lo-hi default 832-838 of recorded frames: G = snapshot of the loaded-car groups + vehicle model load states, K/A/R/C = group changes with chain, P = PickRandomCar entry with chain;
//! NOTSA_BOOTLOG_WATCH16=<model id>: Q/C/X rows of that model at any time). Log only.
void BootLog16Snap(const char* tag);
void BootLog16Pick(const void* group, bool notTooMany, bool onlyNormal);
void BootLog16Del(int modelId, bool mission); //!< CStreaming::SetModelIsDeletable of a vehicle model (D row, any time)
//! BOOTLOG13 (NOTSA_BOOTLOG_BIKE13=<file>: vehicle pool slot 15, rec frames 363-366; NOTSA_BOOTLOG_PICK13=<file>: pickup slot 133, rec frames 0-2). Log only.
bool BootLog13BikeOn(const void* bike);
const char* BootLog13F(float v); //!< "%08x/%.9g" in a ring of static buffers (at most 32 live per printf)
void BootLog13Bike(const void* bike, const char* point, const char* fmt, ...);
void BootLog13BikeState(const CBike* bike, const char* point);
struct BootLog13BikeScope { const CBike* m_b; explicit BootLog13BikeScope(const CBike* b) : m_b(b) { BootLog13BikeState(m_b, "entry"); } ~BootLog13BikeScope() { BootLog13BikeState(m_b, "exit"); } BootLog13BikeScope(const BootLog13BikeScope&) = delete; BootLog13BikeScope& operator=(const BootLog13BikeScope&) = delete; };
void BootLog13Pick(const CObject* obj, const char* point, const char* extra);
//! BOOTLOG14 item 5 (NOTSA_BOOTLOG_CRIME14=<file>, rec frames 1840-1870): crime report rows (K = CCrime::ReportCrime, R / I = CWanted::RegisterCrime[_Immediately], N = CWanted::ReportCrimeNow). Log only.
int BootLog14Begin(char kind, int type, const void* victim, const void* by, float x, float y, float z, unsigned id, int flag, const void* wanted);
void BootLog14End(int seq, char kind);
struct BootLog14Scope { int m_seq; char m_k; BootLog14Scope(char k, int type, const void* victim, const void* by, float x, float y, float z, unsigned id, int flag, const void* wanted) : m_seq(BootLog14Begin(k, type, victim, by, x, y, z, id, flag, wanted)), m_k(k) {} ~BootLog14Scope() { BootLog14End(m_seq, m_k); } BootLog14Scope(const BootLog14Scope&) = delete; BootLog14Scope& operator=(const BootLog14Scope&) = delete; };
void BootLog13PickFrame();
//! BOOTLOG12 (NOTSA_BOOTLOG_ANIM12=<file>, s1 frames 103-106): anim block refcount changes and the CPlayerPed::ProcessAnimGroups melee block. Log only.
void BootLog12Anim(const char* what, int idx, int before, int after);
void BootLog12Melee(const char* point, unsigned ref, unsigned refExtra, int weaponType, int baseCombo, int fightStyle, int inVehicle, int relW, int relS);
//! BOOTLOG7 (NOTSA_BOOTLOG_BUSY=<file>, boot fc 290-800): one row per CStreaming::Update that reaches the vehicle/ped streaming gate. Log only.
void BootBusyCounter(int framesBefore, int loadedCars, int desiredCars, bool haveZone); //!< StreamVehiclesAndPeds: the 350-frame counter before this frame's decrement / fire
void BootBusyFire350();
void BootBusyOneNewCar(); //!< every StreamOneNewCar entry (with this frame's caller chain)
void BootBusyRow(bool disabled, bool cutscene, bool seeOutside, bool replayPlayback, float camAboveGround, bool veryBusy, int loadPrio, int numReq, bool alwaysRan, bool vpRan);
void BootLogPoolDel(char kind, const void* entity); //!< P = ped, V = vehicle (operator delete), called before the pool slot is freed
void BootLogDriveTask(char kind, const void* task, const void* ped, int priority); //!< A = MakeAbortable, X = destructor
//! RAII scope for NOTSA_RR_GAMEPLAY_RAND=1 (.notes/STATEHASH_SPEC.md sections 6, 8): rand state restored at scope exit, calls inside are not counted / logged
struct RandIsolate { RandIsolate(const char* id = nullptr); ~RandIsolate(); RandIsolate(const RandIsolate&) = delete; bool m_on = false; uint32_t m_saved = 0; };
//! BOOTLOG99 streaming loads (log only, off by default, pure reads). NOTSA_BOOTLOG_LD99=<file> (+ _REC=lo-hi[,lo-hi..] default 0-0): S rows `<fn>.in` / `<fn>.out` around
//! CStreaming::LoadAllRequestedModels (tag (prio) for bOnlyPriorityRequests) / LoadRequestedModels / LoadScene / LoadSceneCollision / FlushChannels / Update (stmem, streq, the caller chain);
//! H row where the frame hash is taken (rr::OnFrame, the end of the simulation part of Idle); F row at the top of Idle (AdvanceClock).
void BootLog99Ld(const char* tag);
//! BOOTLOG99 peds (log only, off by default, pure reads). NOTSA_BOOTLOG_POP99=<file> (+ _REC=lo-hi[,lo-hi..] default 0-0): P rows for every ped through CWorld::Add (add),
//! CWorld::Remove (remove) and CPed::operator delete (delete, the object is already destroyed: slot / model / pos are raw reads): slot, model, pos, ped type, created by,
//! civilian / cop / gang counts of CPopulation, ped pool used, callers.
void BootLog99Pop(const char* tag, const void* entity);
//! BOOTLOG114 pedestrian use-gun / fire rows (log only, off by default, pure reads). NOTSA_BOOTLOG_USEGUN=<file> (+ _REC=lo-hi[,lo-hi..] recorded frames, default 13630-13645).
//! Peds of pool slot 32 and 33 only. F row = once per frame at rr::OnFrame (rand count, iso rand counters, LCG state); T rows = the CTaskSimpleUseGun state (target entity type / model /
//! slot / pos, m_TargetPos, every flag / counter, the active weapon state) at OnFrame ("frame") and inside CTaskSimpleUseGun::FireGun ("firegun.in"); U rows = CTaskSimpleUseGun::FireGun / CWeapon::Fire /
//! CWeapon::FireInstantHit entry ("fire.in" / "fih.in" / "firegun.*") and "fih.spread" = FireInstantHit_ApplyRandomSpread (start, end before, end after, spread, the 3 rand draws; callers = caller chain).
//! isoRand = rand() calls inside the last outermost RandIsolate scope (reset when it starts; NOTSA_RR_GAMEPLAY_RAND=1; counter only, not counted in `rand=`), isoTot = cumulative; lcg = RngState().
//! BOOTLOG115 PreRender rows (log only, off by default, pure reads). NOTSA_BOOTLOG_PRER=<file> (+ _REC=lo-hi[,lo-hi..] recorded frames, default 6778-6780): every rand() draw inside a RandIsolate scope
//! (the render part of Idle) is a D row (isoRand before the draw, the value, callers= 12 frames for rd44b); R rows = Pre115Scope exit (tag: l/v/s/i/a/u = the CRenderer::PreRender list of the entity,
//! A = CPed::PreRenderAfterTest, P = CPedIntelligence::ProcessAfterPreRender): entity type / slot / model / pos, isoBefore / isoAfter, draws, d = nesting depth, callers; C rows = the values that gate
//! the draws of CPed::PreRenderAfterTest (see Ped.cpp). Each row also has fc, rec, isoTot, lcg.
struct Pre115Scope {
    const char* tag; const CEntity* e; uint64_t isoBefore; uint64_t totBefore; uint32_t lcgBefore; bool on; bool iso;
    Pre115Scope(const char* tag, const CEntity* e);
    ~Pre115Scope();
    Pre115Scope(const Pre115Scope&) = delete;
};
void BootLog115Cond(const char* tag, const CEntity* e, const char* names, std::initializer_list<float> v);
//! BOOTLOG143 isolated-rand attribution (log only, off by default, pure reads). NOTSA_BOOTLOG_ISO=<file> (+ _REC=lo-hi[,lo-hi..] recorded frames, default 14711-14712), needs NOTSA_RR_GAMEPLAY_RAND=1. Rows:
//!   iso.d = every rand() draw inside a RandIsolate scope: ord = cumulative isolated-draw ordinal (isoTot before the draw), frameIso = draws in the outermost scope so far, val = the value, lcgBefore, cur = innermost
//!   Pre115Scope (list/ent/seq; none outside), stack = all open Pre115Scopes (list:kind:slot:mMODEL; kind ped/veh/obj/ent), callers = 14 return addresses (offsets from StableId, resolve with the .map);
//!   pre.ent = one per Pre115Scope exit (CRenderer::PreRender entity, list l/v/s/i/a/u, and CPed::PreRenderAfterTest 'A' / CPedIntelligence::ProcessAfterPreRender 'P' scopes nested inside): seq = entry order in the frame,
//!   ent = kind:slot:mMODEL@ptr, isoBefore / isoAfter = ord counters, draws, depth = nesting (rows of nested scopes come out before their parent);
//!   pre.list = the CRenderer lists at the entry of CRenderer::PreRender (lod = ms_aVisibleLodPtrs, vis = ms_aVisibleEntityPtrs, superlod, invis = ms_aInVisibleEntityPtrs, alpha / alphaUW = the RenderEntity entries of the alpha lists), `idx=kind:slot:mMODEL@ptr`;
//!   iso.begin / iso.end = RandIsolate scope entry / exit (depth before the change, isoTot, lcg, 3 callers).
bool BootLog143On();
void BootLog143Scope(bool begin);
//! BOOTLOG163 ISORAND (log only, off by default, pure reads): NOTSA_BOOTLOG_ISORAND=<file>, NOTSA_BOOTLOG_ISORAND_FC (CTimer frame counter, default 16628-16629). ir.begin / ir.lastglobal / ir.draw / ir.end per RandIsolate block with every isolated draw (index, value, lcg, entity, 10 callers).
bool BootLog163Win();
void BootLog163Scope(bool begin, const char* id);
void BootLog163Draw(uint32_t stateBefore);
void BootLog163Last(unsigned long long idx, unsigned val, unsigned stateBefore);
//! BOOTLOG165 FLEE (log only, off by default, pure reads): NOTSA_BOOTLOG_FLEE=<file>, NOTSA_BOOTLOG_FLEE_REC (recorded frames, default 3529-3531), NOTSA_BOOTLOG_FLEE_SLOT (ped pool slot, default 9). fl.mov / fl.mov.e = moving list order at the ProcessControl pass; fl.add = CEventGroup::Add into the slot ped; fl.keep* = CPlayerPed::KeepAreaAroundPlayerClear; fl.he.* = CEventHandler::HandleEvents; fl.tree = task tree at CWorld::Process entry / exit.
bool BootLog165On();
bool BootLog165Ped(const CPed* p);
void BootLog165Tree(const char* tag);
void BootLog165Moving();
void BootLog165Add(const CPed* ped, int evType, int pri, const CEntity* src, int taskType, int cntBefore, int cntAfter, bool bValid);
void BootLog165Keep(const CPlayerPed* pl);
void BootLog165KeepSend(const CPed* target, const char* what);
void BootLog165HE(bool exit, const CPed* ped, int curEv, int queued);
struct Fl165TreeEnd { ~Fl165TreeEnd() { BootLog165Tree("W:exit"); } };
void BootLog143List(const char* name, CEntity* const* p, size_t n);
//! BOOTLOG144 CStreaming::ms_rwObjectInstances list order (log only, off by default, pure reads). NOTSA_BOOTLOG_RWLIST=<file>, NOTSA_BOOTLOG_RWLIST_REC=lo-hi[,lo-hi..] recorded frames (default 29440-29446). Rows (all: rec= fc= seq=):
//!   rw.dump = once per OnFrame (end of frame): n = list length, renderLinkIdx = index of ms_renderEntityLink (-1 = head), then every link head -> tail as `idx:kind:poolSlot:mMODEL:ren:dd:refcnt`
//!   (idx 0 = right after the head, i.e. the most recently inserted / rendered; the tail is idx n-1 and is where DeleteLeastUsedEntityRwObject starts; kind bld/dum/obj; ren = m_bImBeingRendered, dd = m_bStreamingDontDelete, refcnt = model info m_nRefCount);
//!   rw.del = per entity examined in CStreaming::DeleteLeastUsedEntityRwObject (pos = distance from the tail, 0 = tail; args nos = bNotOnScreen, sf = streamingFlags; onScr = pEntityLastLod->GetIsOnScreen() (-1 = not evaluated: short-circuited),
//!   inArea, dist/drawR/modelR/far = the distance terms, inList/flagsHit/contact = the streaming-info and player-contact terms (-1 = not reached), out = skip:rendered/dontdelete | skip:cond-false | skip:not-inlist-or-flags | skip:player-contact | DELETE);
//!   rw.del.post = after e->DeleteRwObject() of a DELETE: model refcount after, rwObj != 0, removeModel = refcount 0 (RemoveModel + return true follows);
//!   rw.move = op add (CStreaming::AddEntity, flag 1 = needed the full-list retry) / render (CStreaming::RenderEntity, flag 1 = the link was actually moved) / rem (CStreaming::RemoveEntity), ent, idxBefore -> idxAfter of the link, rel = index of ms_renderEntityLink after, callers = 5 return addresses (StableId offsets, the first may be the hook itself).
bool BootLog144On();
int BootLog144LinkIdx(const void* link);
void BootLog144Move(const char* op, const void* link, int idxBefore, int flag);
void BootLog144Del(const CEntity* e, int posFromTail, bool bNotOnScreen, int streamingFlags, const char* outcome, int onScr, int inArea, float dist, float drawR, float modelR, float farPlane, int inList, int flagsHit, int contact);
void BootLog144DelPost(const CEntity* e, int posFromTail);
void BootLog144Frame();
//! BOOTLOG149 render rows with LOD / source list (log only, off by default, pure reads). NOTSA_BOOTLOG_LOD149=<file>, NOTSA_BOOTLOG_LOD149_REC=lo-hi[,..] recorded frames (default 2-2), NOTSA_BOOTLOG_LOD149_MODEL=m1,m2.. focus models (default 714,710,620,673,17535). Rows (rec= fc= seq=):
//!   lod.row = every CEntity::Render of an entity with an RwObject, in render order (seq): ent=kind:poolSlot:mMODEL, vis, lod = m_pLod desc (null if none), lodNC / lodNCR = the LOD's m_NumLodChildren / m_NumLodChildrenRendered,
//!   nc / ncr = own counters, big = m_bIsBIGBuilding, fade = m_bDistanceFade, drawLast, uw, slow = m_bDisplayedSuperLowLOD, miAlpha = model info m_nAlpha, link = m_pStreamingLink != 0 (rw.move render rows exist only for link=1),
//!   src = + joined tags set this frame in ConstructRenderList: visible (ms_aVisibleEntityPtrs), vislod (ms_aVisibleLodPtrs), alpha (InsertEntityIntoSortedList in AddEntityToRenderList), invisible (ms_aInVisibleEntityPtrs),
//!   lodlist (ms_pLodRenderList), proc (added by ProcessLodRenderLists), alpha750 / alpha1008 (other sorted-list inserts), fade, uw; "other" = no tag; callers = 4 return addresses;
//!   lod.proc.begin / lod.proc.end = ProcessLodRenderLists entry (n = ms_pLodRenderList entries, all listed) / exit (appended = AddEntityToRenderList calls from it);
//!   lod.proc = per decision step (clr.invisible, clr.allRendered, clr.noRwObject, lodAlphaReset, clr.hasRendered, add, skip) for the focus models only, with the entity state at that moment.
bool BootLog149On();
void BootLog149Begin();
void BootLog149Tag(const CEntity* e, unsigned bit);
void BootLog149ProcBegin(int n);
void BootLog149ProcEnd(int nAfter);
void BootLog149ProcStep(const char* step, const CEntity* e);
void BootLog149Render(const CEntity* e, bool hasLink);
//! BOOTLOG145 m_bHasPreRenderEffects of the player ped (log only, off by default, pure reads). NOTSA_BOOTLOG_PRE145=<file>, NOTSA_BOOTLOG_PRE145_REC=lo-hi[,..] recorded frames (default 15180-15188). Rows:
//!   pre145.set = before every assignment of m_bHasPreRenderEffects on a PLAYER ped (any frame; site=, old=, new=) followed by a pre145.setrow (flags dword, every sub-test of HasPreRenderEffects 0x532B70, callers);
//!   pre145.mark = flag state at CreateEffects entry / exit for the player; pre145.player = the player at CRenderer::PreRender entry; pre145.invis.add = each entity ConstructRenderList adds to ms_aInVisibleEntityPtrs (window frames);
//!   pre145.invlist = ms_aInVisibleEntityPtrs composition (kind:slot:mMODEL@ptr) at PreRender entry (window frames).
bool BootLog145On();
void BootLog145Set(const char* site, const CEntity* e, int newV);
void BootLog145Mark(const char* where, const CEntity* e);
void BootLog145Invis(const CEntity* e);
void BootLog145Frame(CEntity* const* p, size_t n);
//! BOOTLOG117 plant rows (log only, off by default, pure reads). NOTSA_BOOTLOG_PLANT=<file> (+ _REC=lo-hi[,..], default 14639-14641): Q rows (each with the gameplay rand count `rand=` and lcg): CPlantMgr::Update
//! in / out ("pm.upd.in" / "pm.upd.out": nUpdateEntCache, nLocTriSkipCounter, scan code, camera, list lengths), CPlantLocTri::Add ("lt.add.in" / "lt.add.out": p1 p2 p3, surface, createsPlants / Objects,
//! densities, the seed draws, rand before / after, result), ProcObjectMan_c::ProcessTriangleAdded ("po.pta.in" / "po.info" per surface info (count added, rand before / after) / "po.pta.out"). callers= on the in rows.
//! BOOTLOG118 steering rows (log only, off by default). NOTSA_BOOTLOG_STEER=<file> (+ _REC, default 3872-3873): S rows of vehicle pool slot 24 (filtered in CarCtrl.cpp) in
//! CCarCtrl::SteerAICarWithPhysicsFollowPath and FindAngleToWeaveThroughTraffic, every float in hex / decimal.
//! BOOTLOG119 radio rows (log only, off by default). NOTSA_BOOTLOG_RADIO=<file> (+ _REC, default 7640-7660,10420-10440): R rows at every CAERadioTrackManager call with the manager fields
//! (active / requested station, mode, init, autoselect, saved station / time) and the station-choice draws; Rb rows (always, no REC filter, from boot) = InitialiseRadioStationID / Reset / init choices.
//! BOOTLOG120 boat rows: NOTSA_BOOTLOG_BOAT=<file> (+ _REC, default 13658-13660): T rows of vehicle pool slot 13 with turn / move speed in hex after each step of CVehicle::ProcessBoatControl.
bool BootLog119On(bool always);
void BootLog119Radio(const char* tag, bool always, const char* names, std::initializer_list<long long> v, bool callers = false);
void BootLog120Boat(const char* tag, const CEntity* veh, const char* names = nullptr, std::initializer_list<float> v = {});
bool BootLog117On();
void BootLog117Row(const char* tag, const char* names, std::initializer_list<float> v, bool callers = false);
bool BootLog118On();
void BootLog118Row(const char* tag, const CEntity* veh, const char* names, std::initializer_list<float> v, bool callers = false);
//! BOOTLOG116 friction rows (log only, off by default, pure reads). NOTSA_BOOTLOG_FRIC=<file> (+ _REC=lo-hi[,lo-hi..] recorded frames, default 7310-7312): Z rows for CPhysical::ApplyFriction(CPhysical*, float,
//! CColPoint&) 0x545980 ("f2.in" / "f2.cmp" / "f2.ret") and ApplyFriction(float, CColPoint&) 0x5454C0 ("f1.in" / "f1.cmp" / "f1.ret") of which either entity is a ped of pool slot 13 or 14, plus the friction
//! speed save / reset / restore of CPhysical::ProcessCollisionSectorList ("sv.this" / "rs.this" / "sv.ent" / "rs.ent"). this / other: type, slot, model, pos, mass, turn mass, flags. cmp rows = every intermediate
//! float before the `thisMag > fSpeed` compare (branch = 1..4 of the exe's four code paths) and the compare result; ret rows = the return value; in rows = friction, col point, flags, callers.
void BootLog116Row(const char* tag, const CEntity* a, const CEntity* b, const char* names = nullptr, std::initializer_list<float> v = {}, bool callers = false);
void BootLog114Frame();
void BootLog114Task(const char* tag, const CPed* ped);
void BootLog114Row(const char* tag, const CEntity* ped, const CEntity* other = nullptr, const char* names = nullptr, std::initializer_list<float> v = {}, bool callers = false);
//! BOOTLOG121 (log only, off by default, pure reads). One row layout for three files, `K rec fc seq rand lcg now tag [ent] names=hex/dec.. [callers=..] [extra]`; rec = recorded frame (-1 = boot), fc = frame
//! counter, rand = gameplay rand count, lcg = RngState(), now = CTimer ms, ent = type / pool slot / model / pos. Ints print as %lld, floats as bits/%.9g. callers = Sh12Stack (offsets for rd44b.py).
//!   NOTSA_BOOTLOG_GUNCTL=<file> (+ _REC, default 14630-14672): m11 ped slot 38 gun control. "gc.new" (CTaskSimpleGunControl ctor, EVERY ped, no REC filter, callers), "gc.first" (first ProcessPed of a task of slot 38,
//!   no REC filter, ped task chains), "gc.proc" (after every CTaskSimpleGunControl::ProcessPed: GunControl fields before / after, the ret value, the CTaskSimpleUseGun child, the weapon, task chains),
//!   "wp.upd" (every CWeapon::Update of the ped: state / clip / total / nextShot before and after, chg = something changed).
//!   NOTSA_BOOTLOG_ATTR=<file> (+ _REC, default 1290-1301): m126 ped slot 16 attractors. "mgr.bcast" (CPedAttractorManager::BroadcastArrival entry: attractor ptr / type / effect, the ped's registration in each
//!   manager array, membership of the attractor in its array) and "mgr.bcast.ret"; "at.bcast" / "at.bcast.ret" (CPedAttractor::BroadcastArrival = also the CPedTriggerScriptAttractor one: queue / arrived /
//!   attract counts, head of queue, the branch + task type that SetTaskForPed gets); "at.reg" / "at.dereg" / "at.settask" (+ ret); "mgr.reg" / "mgr.dereg" / "mgr.rmfx"; all with callers.
//!   NOTSA_BOOTLOG_OBJ=<file> (+ _REC, default 7440-7451): m30 palm tree (model 717, within 2 m of 1500.289,-1418.703): "pr.list" (the CRenderer::PreRender list l/v/s/i/a/u the entity is in), "pr.end" (once per frame: every
//!   dummy and object of that model and whether a pr.list row was seen), "mw.in" / "mw.out" (every CEntity::ModifyMatrixForTreeInWind with the matrix of the RwFrame before / after in hex, and the early-exit branch),
//!   "rw.create" / "rw.delete" (CEntity::CreateRwObject / DeleteRwObject with callers), "obj.ctor" (CObject(CDummyObject*): the dummy's m_matrix, its RwFrame matrix, the matrix copied into the object, hex).
//!   NOTSA_BOOT_SIDECAR=<file>: ONE line `key=value ...` written at cmd:rr_start before srand(seed) (nothing without the env). Keys: lcg (RngState before srand), count (gameplay rand count so far), radio.act / radio.req
//!   (CAERadioTrackManager active / requested StationID), radio.mode, radio.menuStation (FrontEndMenuManager.m_nRadioStation), radio.autoSelect, radio.savedSt, radio.savedMs, plus the keys of the boot audit (see statehash.cpp
//!   BootSidecar121). Export only, nothing is pinned.
struct Bl121V {
    long long i{}; float f{}; bool isF{};
    Bl121V(int v) : i(v) {}
    Bl121V(unsigned v) : i(v) {}
    Bl121V(long long v) : i(v) {}
    Bl121V(unsigned long long v) : i((long long)v) {}
    Bl121V(float v) : f(v), isF(true) {}
    Bl121V(const void* p) : i((long long)(intptr_t)p) {}
};
//!   NOTSA_BOOTLOG_VDMG=<file> (+ _REC, default 8860-8862): m121 taxi (vehicle pool slot 10, model 420) CAutomobile::VehicleDamage: "vd.in" (arguments, health, m_fDamageIntensity, m_pDamageEntity type / slot / model,
//!   last impact velocity, forward . impact velocity, mass), "vd.mid" (after the damage-entity adjustment: calcDmgIntensity, minDmgIntensity, collForceMult; for a ped damager also ped.bIsStanding, anim moving shift y,
//!   impactDir, ped mass), "vd.out" (health before / after = health loss). Pair it with NOTSA_BOOTLOG_COL29 (_MODEL=420, same _REC): ApplyCollision / ApplyCollisionAlt rows with speeds, masses, intensities.
//!   NOTSA_BOOTLOG_EXPCHK=<file> (no REC filter, rec -1 = boot): "ex.nonveh" = CExplosion::AddExplosion's car / quick car branch reached with a victim that is NOT a vehicle (the engine dummy lookup reads vehicle model info
//!   of a ped / object model): explosion type, victim type / slot / model, the model info type, has RwObject, callers. Run it over all refs; an empty file = never happens.
//!   NOTSA_BOOTLOG_COLL=<file> (+ _REC, default 14703-14712): CAECollisionAudioEntity: "ca.rep" (ReportCollision entry: e = entityA, other entity type/slot/model, surfaces, impulse, offset/progress args), "ca.one" (PlayOneShotCollisionSound entry + exit:
//!   history[surfaceB] before / after), "ca.choose" (ChooseCollisionSoundID: surface, history before / after, every retry iteration's rand + result as a field of the row).
//!   NOTSA_BOOTLOG_LLIST=<file> (+ _REC, default 25697-25697; _IDS = comma list, default 285,349,20042,25698,20541,100): "ll.dump" once per Update inside _REC (extra = the loaded list from the tail towards the head as id:flags,),
//!   "ll.add" / "ll.rm" (CStreamingInfo::AddToList / RemoveFromList of an _IDS model, any time, callers), "ll.del" (CStreaming::SetModelIsDeletable / SetMissionDoesntRequireModel of an _IDS model, any time, callers).
//!   NOTSA_BOOTLOG_SPH=<file> (+ _REC, default 6735-6736; _SLOTS = ped pool slots, default 17,18,21): "sph.skin" (LOS test ped case after AnimatePedColModelSkinned: 12 sphere centres + radii, hex),
//!   "sph.bone" (world matrices of the ped's RpHAnimHierarchy bones, hex), "sph.ik" (ped's IK PointGunInDirection state per frame).
enum { BL121_GUNCTL = 0, BL121_ATTR = 1, BL121_OBJ = 2, BL121_VDMG = 3, BL121_EXPCHK = 4, BL121_MEM = 5, BL121_GCCC = 6, BL121_IPL = 7, BL121_TRACE = 8, BL121_PHYS = 9, BL121_COLL = 10, BL121_LLIST = 11, BL121_SPH = 12 };
//!   NOTSA_BOOTLOG_TRACE=<file> (+ _REC, default 6736-6736): "tr.add" = CBulletTraces::AddTrace (muzzle, hit, lenOrig, lenNew, remaining, the 1st rand(2,5), whether the 2nd was drawn, the radius, callers; e = shooter),
//!   "tr.impact" = CWeapon::DoBulletImpact (e = victim, shooter type/model, start / end / hit point, victim bTestForShotInVehicle), "tr.los.ped" = every ped a line-of-sight test considers (usesCollision, attached, alive,
//!   bInVehicle, bTestForShotInVehicle, bIncludeBikers, bIncludeDeadPeds), "tr.pc" = CPed::ProcessControl entry (the ped order of the frame).
//!   NOTSA_BOOTLOG_PHYS=<file> (+ _REC, default 14585-14585): CPhysical::ApplyCollisionAlt bDisableTurnForce branch: "alt.dtf" per call (e = this, other type / model, col point, normal, depth, moveSpeed before, dot, mass;
//!   seq = call index in the frame), "alt.force" after ApplyMoveForce (force = damageIntensity, moveSpeed after). The camera rows for m28 are "ped.spd" / "ped.vec" in NOTSA_BOOTLOG_CAM26.
//!   NOTSA_BOOTLOG_IPL=<file> (+ _REC, default 2160-2162): CIplStore::LoadIpls, stream IPL slot 77 (id 25332): "ipl.in" (point, avoidVeh flag, ms_disableStreaming, currArea, gbIplsNeededAtPosn + point, the slot's bbox
//!   (left,bottom,right,top), loaded / loadRequested / ignoreWhenDeleted / disableDynamicStreaming / isInterior, point-in-bbox at margin -140 / -160 / -190 / 0, streaming load state), "ipl.req1" / "ipl.req2" = after SetIplsRequired
//!   (point / needed point), "ipl.mce" = each CTheScripts::MissionCleanUp entity (type, handle, entity found, ped state / vehicle status, pos, area code, skip reason or processed, its pos in the bbox at -160,
//!   loadRequested after), "ipl.dec" = the final decision of the slot loop (request / clear / remove / none).
void BootLog121RowV(int which, const char* tag, const char* names, const std::vector<Bl121V>& v, bool callers = false, const char* extra = nullptr);
//!   NOTSA_BOOTLOG_GCCC=<file> (+ _REC, default 11080-11082): CCarCtrl::GenerateCarCreationCoors2. "gccc.in" = every call's inputs (posn, radius, arg3 = dir.y, arg4, arg5, arg6, arg7, arg12, arg13); "gccc.cand" = every candidate that reached the
//!   dead-end / direction tests (node addresses, node positions, origin, fraction, m_onDeadEnd of both, ThisNodeWillLeadIntoADeadEnd, arg12, deadEndLeadReject, ox/oy, dot (float + exact double bits), dot > arg4, arg3, radius, arg4,
//!   arg5, wrongSideReject); "gccc.out" = return value, hops, reason (ok / dead_end_lead / wrong_side / dist_230 / dead_end / 30_nodes ...). Every float as hex bits / %.9g. Needs no other env.
bool BootLog121On(int which, bool always = false);
void BootLog121Row(int which, const char* tag, const CEntity* e, const char* names, std::initializer_list<Bl121V> v, bool always = false, bool callers = false, const char* extra = nullptr);
bool BootLog121PedSlot(const CEntity* e, int slot);
void BootLog121LlMove(const char* tag, const void* streamingInfo, int afterId); //!< LLIST: CStreamingInfo::AddToList / RemoveFromList of a watched id
void BootLog121LlDel(const char* tag, int id, bool mission); //!< LLIST: SetModelIsDeletable / SetMissionDoesntRequireModel of a watched id
void BootLog121LlDump(); //!< LLIST: once per CStreaming::Update inside _REC
void BootLogRefsFail(const CEntity* e); //!< NOTSA_BOOTLOG_REFS=<file>: one "# firstfail" line when RegisterReference finds the free list empty (per-frame "<rec> <used>" lines come from OnFrame)
void BootLog148Take(const CReference* node); //!< NOTSA_BOOTLOG_REFSITES2=<file>: RegisterReference took this CReferences node; side table of the registering call-site return addresses (log only)
//! BOOTLOG150 OBJNEW (log only, off by default, pure reads): NOTSA_BOOTLOG_OBJNEW=<file>, NOTSA_BOOTLOG_OBJNEW_REC=lo-hi[,..] (default 2-6). Row from every CObject ctor / CObject::Create / operator new: `objnew rec= fc= tag= slot= model= obj= callers=<12 RVAs rel. to the exe module base>` (callers[0] = the hooked function). At frame end `objnew.new` rows for every object pool slot that appeared since the previous frame end.
void BootLog150Row(const char* tag, const CObject* o, int model);
//! BOOTLOG151 MODRW (log only, off by default, pure reads): NOTSA_BOOTLOG_MODRW=<file>, NOTSA_BOOTLOG_MODRW_MODELS=2946,2947, NOTSA_BOOTLOG_MODRW_REC=lo-hi[,..] (default 14000-16340). Row `modrw rec= fc= ev= model= ent= type= slot= pos= rw= ref= callers=<RVAs>` for CreateRwObject / DeleteRwObject / AttachToRwObject / DetachFromRwObject / CBaseModelInfo AddRef + RemoveRef / SetModelIndexNoCreate / ~CEntity / CStreaming::RemoveModel of a listed model; ref = model refcount at the time of the call (after the event for Rw/AddRef/RemoveRef rows). e may be null (model info / streaming rows: pass model or mi).
void BootLogModrw(const char* ev, const CEntity* e, int model, const void* mi = nullptr);
//! BOOTLOG160 STMEM (log only, off by default, pure reads): NOTSA_BOOTLOG_STMEM=<file>, NOTSA_BOOTLOG_STMEM_REC (default 17150-17180,17780-17820), NOTSA_BOOTLOG_STMEM_MODEL (default 16756). Rows: stmem (every change of ms_memoryUsedBytes in the rec window) and m16756 (whole-run life of the watched model).
void BootLogStmem(const char* site, int id, long long delta);
void BootLogStmemModel(const char* ev, int id, int a, int b);
void BootLogStmemPoll(const char* tag);
void BootLogStmemChannel(int chIdx, const int* ids, int n, int sectors);
//! BOOTLOG152 GRP (log only, off by default, pure reads): NOTSA_BOOTLOG_GRP=<file>, NOTSA_BOOTLOG_GRP_REC=lo-hi[,..]. Per frame `grp rec= fc= g= act= mission= dmt= members= leader= lmodel=` for each CPedGroups::ms_groups[0..7] when a field changed; `grp.ev rec= fc= g= field= old= new= callers=` at each write site of m_bIsMissionGroup (obj = CPedGroup*) / m_DecisionMakerType (obj = CPedGroupIntelligence*, objIsIntel).
void BootLogGrpEv(const char* field, const void* obj, bool objIsIntel, int oldv, int newv);
//! BOOTLOG153 DM (log only, off by default, pure reads): NOTSA_BOOTLOG_DM=<file>, NOTSA_BOOTLOG_DM_REC=lo-hi[,..] (default 11190-11210). `dm` rows for every CDecisionMakerTypes::MakeDecision (ped / group) with the table used, its row for the event, the choice and the rand() count before-after; `dm.addevent` rows for CPedGroupIntelligence::AddEvent; `dm.load` rows once with the loaded default decision makers' rows.
void BootLogDm(const char* kind, const CDecisionMaker* dm, int idx, int dmt, int eventType, int eventIdx, int src, bool inVeh, int avoid1, int avoid2, int avoid3, int seek, const CPed* ped, const CPedGroup* grp, int task, uint64_t randBefore);
//! BOOTLOG154 IGEQ (log only, off by default, pure reads): NOTSA_BOOTLOG_IGEQ=<file>, NOTSA_BOOTLOG_IGEQ_REC=lo-hi[,..] (default 9900-11202), NOTSA_BOOTLOG_IGEQ_SLOT (default 15). `igeq.add` (CInformGroupEventQueue::Add), `igeq.proc` (CInformGroupEvent::Process handled / dropped entries), `igeq.q` (queue slot changes per frame), `igeq.slot` (ped pool slot flag / model per change), `igeq.pedrm` (~CPed / RemovePed / CWorld::Remove of that slot). Pointers are dereferenced only for live pool slots.
void BootLogIgeqAdd(const CPed* ped, const CPedGroup* grp, const CEvent* ev, const char* why, bool res, int slot, int extra);
void BootLogIgeqProc(const CInformGroupEvent* e, const char* stage, int groupId, bool active);
void BootLogIgeqPed(const char* tag, const CEntity* e);
void BootLogIgeqAddEvent(const void* intel, int outerType, int innerType, const CEntity* src, const char* why, bool accepted); //!< CPedGroupIntelligence::AddEvent: source entity checked against the ped pool flag first
//! BOOTLOG155 CJVEL (log only, off by default, pure reads): NOTSA_BOOTLOG_CJVEL=<file>, NOTSA_BOOTLOG_CJVEL_REC=lo-hi[,..] (default 4216-4220), player ped (FindPlayerPed()) only. `cj.in` / `cj.out` rows = full state (pos, move / turn speed, anim shift (local + world), rotations, heading, matrix, ground normal field_578 + dots) on entry to / exit from the scoped functions, `cj.upd` = CPed::UpdatePosition's wanted change d, `cj.anim` = RpAnimBlend velocity-extraction steps (per node: anim id, blend, time, root translation), `cj.mark` = plain snapshot; every row has a per-frame sequence number. Rows that start with the record number (`4219 CNV ...`, `4219 UPD ...`) follow the TS trace layout tr133.txt (hex only).
struct Cjvel155Scope { const char* tag = nullptr; const CEntity* e = nullptr; bool fa161 = false; const char* fa161tag = nullptr; float ms0[3] = {}; Cjvel155Scope(const char* t, const CEntity* ent); ~Cjvel155Scope(); };
void BootLogCjvelUpd(const CPed* p, float dx0, float dy0, float dx, float dy, const char* branch);
bool BootLogCjvelAnimOn(const void* pedPosition); //!< window on and `pedPosition` is the player ped's m_vecAnimMovingShiftLocal
void BootLogCjvelNamed(const char* tag, int a, std::initializer_list<std::pair<const char*, float>> fl);
void BootLogCjvelMark(const char* tag, const CEntity* ent);
//! BOOTLOG156 FALLANIM (log only, off by default, pure reads): NOTSA_BOOTLOG_FALLANIM=<file>, NOTSA_BOOTLOG_FALLANIM_REC=lo-hi[,..] (default 4100-4216), NOTSA_BOOTLOG_FALLANIM_ID (default 106). `fa.chk` = state of the player's anim at checkpoints (anim update begin/end, CJVEL scopes / marks), `fa.assoc` = Start / SetCurrentTime / SyncAnimation / SetBlend of an anim with that id (args, time / speed before + after, callers), `fa.create` = CAnimManager creation paths, `fa.task` = CTaskSimpleFall ProcessPed / StartAnim / ProcessFall / MakeAbortable (branch taken, ped flags, task timers).
struct Fa156AssocScope { const char* tag = nullptr; const CAnimBlendAssociation* a = nullptr; float arg = 0, tBefore = 0, spBefore = 0, tsBefore = 0, bdBefore = 0, baBefore = 0; Fa156AssocScope(const char* t, const CAnimBlendAssociation* an, float a0); ~Fa156AssocScope(); };
//! BOOTLOG161 PEDANIM (log only): NOTSA_BOOTLOG_FALLANIM_PEDSLOT=<ped pool slot> makes the BOOTLOG156 rows follow that ped (all its anims; `fa.list`/`fa.assocrow` = full association list at anim-update begin/end, `fa.ms` = m_vecMoveSpeed around the CJVEL scopes, `fa.upd` = UpdatePosition, `fa.gun` = CTaskSimpleUseGun::ProcessAnim).
struct Fa161CreateScope { const RpClump* prev = nullptr; explicit Fa161CreateScope(const RpClump* c); ~Fa161CreateScope(); };
void BootLogFallMs(const char* tag, const CEntity* e, const void* before3, bool after);
bool BootLogFallPedIs(const CEntity* e);
void BootLogFallUpd(const CPed* p, float dx0, float dy0, float dx, float dy, const char* branch);
void BootLogFallGun(const char* tag, const CPed* ped, const void* anim, const void* wi, std::initializer_list<std::pair<const char*, double>> fl);
void BootLogFallChk(const char* tag);
void BootLogFallChkClump(const char* tag, const RpClump* clump);
void BootLogFallCreate(const char* tag, int group, int animId, float blendDelta, const CAnimBlendAssociation* res);
void BootLogFallTask(const char* tag, const CPed* ped, const char* branch, const void* taskAnim, std::initializer_list<std::pair<const char*, float>> fl);
//! BOOTLOG157 SHOT (log only, off by default, pure reads): NOTSA_BOOTLOG_SHOT=<file>, NOTSA_BOOTLOG_SHOT_FC=lo-hi[,..] (CTimer frame counter, default 12158-12171), NOTSA_BOOTLOG_SHOT_PEDS=<ped handles to watch, default 1027,3843>.
//!   Rows `shot.<tag> rec fc seq rand=<RandCount> name=hex/dec ... callers=..`: fih.* = CWeapon::FireInstantHit (entry, branch, aim / spread / rand draws, LOS in / out), ent = entity state (pos / heading / matrix / col bounds),
//!   los.ped = every ped a line-of-sight test considers, anim.* = CPedModelInfo::AnimatePedColModelSkinned(World) of a watched ped (clump matrix, bone matrices, node centres, resulting sphere centres), col.* = the col model
//!   the ped LOS test uses, cl.* = CCollision::ProcessLineOfSight on a watched ped (line in world / object space, per sphere: centre, radius, distance from the ray, result).
extern const CEntity* g_Shot157Ent; //!< the watched ped whose col model CWorld is line-testing right now (null otherwise)
bool BootLogShotOn();
bool BootLogShotActive(); //!< inside a CWeapon::FireInstantHit of the window
bool BootLogShotWatch(const CEntity* e);
void BootLogShotRow(const char* tag, const char* names, std::initializer_list<Bl121V> v, bool callers = false, const char* extra = nullptr);
void BootLogShotEnt(const char* tag, const CEntity* e);
void BootLogShotPedRef(const char* tag, int pedRef);
struct Shot157Scope { bool on = false; unsigned long long rc0 = 0; Shot157Scope(const CEntity* shooter, const CEntity* target, int weaponType); ~Shot157Scope(); };
void BootLogShotLosIn(const CEntity* ignoreEnt, const void* from, const void* to, bool dead, bool bikers, bool tyres, float spreadRate);
void BootLogShotLosOut(bool ret, const CEntity* hit, const void* colPoint);
void BootLogShotColModel(const CEntity* ped, const void* colModel);
void BootLogShotAnim(const char* tag, const void* clump, const void* colModel, const void* hierarchy, const void* workMat1);
void BootLogShotAssocList(const char* tag, const void* clump);
void BootLogShotLine(const void* lineWS, const void* transform, const void* lineOS, int boxHit, int numSpheres, float maxTouchDist);
void BootLogShotSphere(int i, const void* sphere, float depthBefore, float depthAfter, bool ret, const void* lineOS, const void* colPoint);
//! BOOTLOG162 RNGROLE (log only, off by default, pure reads): NOTSA_BOOTLOG_RNGROLE=<file>, _REC (default 13536-13539). rr.rand = every draw with the current-entity scope, rr.ent.in/out = CWorld::Process ProcessControl scopes with draw counts, rr.scan* = ScanForVehiclePotentialCollisionEvents, rr.sit* = CTaskSimpleSitIdle::ProcessPed.
bool BootLogRrWin();
void BootLogRrRand(unsigned long long idx, unsigned val, bool iso);
void BootLogRrScan(const char* tag, const CPed* ped, const void* timer, const CEntity* veh, const char* why, std::initializer_list<Bl121V> v);
void BootLogRrSit(const char* tag, const CPed* ped, const void* task, const void* timer, bool anim, int ret, unsigned long long draws);
//! BOOTLOG167 LOSGEOM (log only, off by default, pure reads): NOTSA_BOOTLOG_LOSGEOM=<file>, _REC (default 13539), _PED (ped handle, default 7685). Rows `lg.<tag> rec fc seq rand ...` for every
//!   CPedGeometryAnalyser::GetIsLineOfSightClear(ped, target, entity, dist) call of that ped in that rec: start/end, sphere + IntersectRay, entity bbox + matrix, corners, planes, per-plane dots / classes, margin, return point.
bool BootLog167On(const CPed* ped);
void BootLog167Row(const char* tag, const char* names, std::initializer_list<Bl121V> v);
void BootLog167Ent(const CEntity& e);
//! BOOTLOG168 VEHSTATE (log only, off by default, pure reads): NOTSA_BOOTLOG_VEHSTATE=<file>, _SLOT (vehicle pool slot, default 11), _REC (default 8100-8277). Rows `vs.<tag> rec fc seq rand ...` of that slot: ctl.in / ctl.out around CAutomobile::ProcessControl, ctl.skip (skipPhysics branch), frame = once per frame before the hash, create = first frame the slot is occupied.
struct Vs168Scope { bool on = false; const CEntity* e = nullptr; explicit Vs168Scope(const CEntity* e); ~Vs168Scope(); };
void BootLog168Skip(const CEntity* e, const char* why);
void BootLog168Frame();
//! BOOTLOG169 WANDERNODE (log only, off by default, pure reads): NOTSA_BOOTLOG_WANDERNODE=<file>, _REC (default 13538-13539), _PED (ped handle, default 7685). Rows `wn.<tag> rec fc seq rand ped ...` of that ped: CTaskComplexWander entry points (Wn169Scope in/out/ret), CPathFind::FindNextNodeWandering (fnw.*), TakeWidthIntoAccountForWandering (twf).
bool Wn169On();
void BootLog169(const char* tag, const char* names, std::initializer_list<Bl121V> v);
struct Wn169Scope { bool on = false; const CPed* prev = nullptr; const CPed* ped = nullptr; const char* tag = nullptr; const void* task = nullptr; Wn169Scope(const CPed* ped, const char* tag, const void* task); ~Wn169Scope(); CTask* Ret(CTask* t); };
struct Wn169Fin { bool on; CNodeAddress* tgt; uint8* outDir; CNodeAddress* orig; unsigned long long rand0; Wn169Fin(bool on, CNodeAddress* tgt, uint8* outDir, CNodeAddress* orig); ~Wn169Fin(); };
//! BOOTLOG170 PSCAN (log only, off by default, pure reads): NOTSA_BOOTLOG_PSCAN=<file>, _REC (default 0-3600). Player ped scanner: ps.tick (Tick() returned true, Count after), ps.first, ps.new / ps.reset (scanner address or Count changed outside Tick), ps.miss / ps.double (frames where the player's CPedIntelligence::Process ran 0 / 2+ times, with the state that explains it).
struct Ps170Proc { bool on = false; explicit Ps170Proc(const CPed* ped); ~Ps170Proc(); };
struct Ps170Scan { bool on = false; const CPed* ped = nullptr; const void* timer = nullptr; int c0 = 0; Ps170Scan(const CPed* ped, const void* timer); ~Ps170Scan(); };
void BootLog170Pc(const CPed* ped);
void BootLog170Frame();
//! BOOTLOG172 GOTOSRC (log only, off by default, pure reads): NOTSA_BOOTLOG_GOTOSRC=<file>, _REC (default 13538-13539), _PED (ped handle, default 7685). gs.tree = task tree (primary 0-4 / secondary 0-5, nested sub-tasks, go-to targets) at CPedIntelligence::Process in/out and ManageTasks in/out; gs.write = every go-to target write (ctor / UpdatePoint / SetTargetPt / SetTargetPos / GoToPoint) with callers; gs.scan = the go-to task read by ScanForVehiclePotentialCollisionEvents.
struct Gs172Ctx { const CPed* prev = nullptr; bool on = false; explicit Gs172Ctx(const CPed* ped); ~Gs172Ctx(); };
void BootLog172Tree(const char* tag, const CPed* ped);
void BootLog172Write(const char* what, const void* task, int type, const CVector* oldV, float oldR, const CVector& newV, float newR);
void BootLog172Scan(const char* tag, const CPed* ped, const CTask* task, const char* how, const CVector* target, const CVector* pedPos);
//! BOOTLOG173 MOVLIST2 (log only, off by default, pure reads): NOTSA_BOOTLOG_MOVLIST2=<file>, _REC (default 2900-3530). Rows ml2.* about the player ped, ped pool slot 9 and any model-609 car: AddToMovingList / RemoveFromMovingList / CWorld::Add / CWorld::Remove (op, entity, list size and the entity's index after, callers); ml2.snap = per-frame positions.
struct Ml173Scope { const CEntity* e = nullptr; const char* op = nullptr; bool on = false; int idx0 = -1, n0 = 0; Ml173Scope(const char* op, const CEntity* e); ~Ml173Scope(); };
void BootLog173Snap(const char* tag);
struct Rr162EntScope { bool on = false, pushed = true; const char* tag = nullptr; const CEntity* ent = nullptr; unsigned long long rc0 = 0; Rr162EntScope(const char* tag, const CEntity* e); ~Rr162EntScope(); };
//! BOOTLOG158 MOVLIST (log only, off by default, pure reads): NOTSA_BOOTLOG_MOVLIST=<file>, _REC (default 15655-15670), _VEH (vehicle handle, default 1030), _HOT (default 15663-15664). Rows `mov.<tag> rec fc seq rand=<RandCount> ...` about the watched vehicle only:
//!   snap = state at checkpoints of CWorld::Process (static / waitCol / stuck / status / in moving list / flags / pos / speeds), setstatic / mvadd / mvrem = transitions with callers, ctl.* / buoy / scope.* = CAutomobile::ProcessControl branches and ProcessBuoyancy (with RandCount),
//!   col.* / shift = ProcessCollision / ProcessShift / ApplyCollision partners (hot recs), near.ped / near.explosion (hot recs), rand = every rand() draw of the window with its position in the rec and callers.
bool BootLogMovHot();
void BootLogMovSnap(const char* tag);
void BootLogMovRow(const char* tag, const CEntity* e, const char* names, std::initializer_list<Bl121V> v, bool callers = false);
void BootLogMovStatic(const CEntity* e, bool oldV, bool newV);
void BootLogMovList(const char* tag, const CEntity* e, bool inBefore, bool inAfter);
void BootLogMovPartner(const char* tag, const CEntity* self, const CEntity* other, const char* names, std::initializer_list<Bl121V> v);
void BootLogMovNear(const char* tag);
void BootLogMovRand(unsigned long long idx, unsigned val, bool iso);
struct Mov158Scope { bool on = false; const char* tag = nullptr; const CEntity* ent = nullptr; unsigned long long rc0 = 0; Mov158Scope(const char* tag, const CEntity* e); ~Mov158Scope(); };
struct Mov158SnapEnd { const char* tag; ~Mov158SnapEnd() { BootLogMovSnap(tag); BootLogMovNear(tag); } };void BootLogDmAddEvent(const void* intel, int outerType, int innerType, const CEntity* src, const char* why, bool accepted);
bool BootLog121SphWant(const CEntity* e); //!< SPH: window on + ped slot watched
void BootLog121Sph(const CEntity* ped, const void* colModel); //!< SPH: sph.skin / sph.bound / sph.clump / sph.hier / sph.bone rows (call right after AnimatePedColModelSkinned)
void BootLog121EntStr(const CEntity* e, const char* name, char* buf, size_t sz); //!< "name=tTYPE:slotN:mMODEL name.pos=hex/dec" (for the extra arg of a row)
//! ATTR watcher (NOTSA_BOOTLOG_ATTR window): "at.watch" once per frame per CPedAttractor whose m_Entity changed (or is new); "at.resolved" when CEntity::ResolveReferences nulls an attractor's m_Entity (entity model / type, callers)
bool BootLog121AttrWatched(const void* refAddr);
//! NOTSA_BOOTLOG_MEM=<file> (+ _REC, default 2160-2162): every change of CStreaming::ms_memoryUsedBytes, called right AFTER the change. Row "mem" tag=conv (ConvertBufferToObject +cd*2048) / large
//! (FinishLoadingLargeFile +) / remove (RemoveModel -): id, kind (Sh12Name: dff / txd / col / ifp ...), delta (signed bytes), before, after, cdSize (sectors), cdSize*2048, load state, callers.
//! tag=frame = one row at the start of every CStreaming::Update (id -1, delta 0, before = after = ms_memoryUsedBytes).
void BootLog121Mem(const char* tag, int id, long long delta);
bool BootLog121ObjWant(const CEntity* e);
//! the ped's task trees ("p[i]=type>type.. s[i]=..") into buf
void BootLog121Chains(const CPed* ped, char* buf, size_t n);
//! the 3 x 3 floats + pos of an RwMatrix (hex), into buf
void BootLog121RwMat(const void* rwMatrix, char* buf, size_t n);
void BootLog121ObjList(const char* list, const CEntity* e);
void BootLog121ObjFrameEnd();
void BootSidecar121(uint32_t seed);
//! BOOTLOG146 CStreaming::AddModelsToRequestList camera source + per-sector / per-entity scan (log only, off by default, pure reads). NOTSA_BOOTLOG_ARC146=<file>, _REC=lo-hi[,..] (default 11798-11802), _MODEL=id,.. (default 692).
//!   arc146.cam = TheCamera.GetPosition() / m_vecGameCamPos / m_mCameraMatrix pos (hex+%.9g) at a named point (CStreaming::Update, CCamera::Process entry/exit); arc146.am = AddModelsToRequestList inputs; arc146.sector = cell scanned (skip/inner/outer);
//!   arc146.ent = entity of a watched model with every test input; arc146.decision = reject reason or REQUESTED.
void BootLog146Cam(const char* where, float extra, int a, int b, int c, int d);
void BootLog146AM(const CVector& point, int streamingFlags, float fRadius, int noCheckRadius, int inner, int outer, int psx, int psy, int sx0, int sy0, int sx1, int sy1, float minx, float miny, float maxx, float maxy);
void BootLog146Sector(int sx, int sy, int distSq, int mode);
void BootLog146End();
void BootLog146Ent(const CEntity* e, int mode, float posX, float posY, float minX, float minY, float maxX, float maxY, float radius);
void BootLog146Rej(int r, const void* entity);struct Ld99Scope {
    explicit Ld99Scope(const char* fn);
    ~Ld99Scope();
    Ld99Scope(const Ld99Scope&) = delete;
    const char* m_fn; bool m_on;
};
} // namespace notsa::rr
#endif
