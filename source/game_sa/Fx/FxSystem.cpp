#include "StdInc.h"

#include "FxSystem.h"
#include "portable/sh7log.h"
#include "portable/statehash.h"
#include "FxPrim.h"
#include "FxEmitter.h"
#include "FxEmitterBP.h"
#include "FxEmitterPrt.h"
#include "FxBox.h"
#include "Particle.h"

void FxSystem_c::InjectHooks() {
    RH_ScopedClass(FxSystem_c);
    RH_ScopedCategory("Fx");

    RH_ScopedInstall(Constructor, 0x4AAF00);
    RH_ScopedInstall(Destructor, 0x4AA260);
    RH_ScopedInstall(Init, 0x4AA750);
    RH_ScopedInstall(Exit, 0x4AA840);
    RH_ScopedInstall(Play, 0x4AA2F0);
    RH_ScopedInstall(Pause, 0x4AA370);
    RH_ScopedInstall(Stop, 0x4AA390);
    RH_ScopedInstall(PlayAndKill, 0x4AA3D0);
    RH_ScopedInstall(Kill, 0x4AA3F0);
    RH_ScopedInstall(AttachToBone, 0x4AA400);
    RH_ScopedOverloadedInstall(AddParticle, "v3d", 0x4AA440, void(FxSystem_c::*)(const CVector&,const CVector&,float,const FxPrtMult_c&,float,float,float,bool));
    RH_ScopedOverloadedInstall(AddParticle, "mat", 0x4AA540, void(FxSystem_c::*)(const RwMatrix&,const CVector&,float,const FxPrtMult_c&,float,float,float,bool));
    RH_ScopedInstall(EnablePrim, 0x4AA610);
    RH_ScopedInstall(SetMatrix, 0x4AA630);
    RH_ScopedInstall(SetOffsetPos, 0x4AA660);
    RH_ScopedInstall(AddOffsetPos, 0x4AA690);
    RH_ScopedInstall(CopyParentMatrix, 0x4AA890);
    RH_ScopedInstall(GetCompositeMatrix, 0x4AA8C0);
    RH_ScopedInstall(GetPlayStatus, 0x4AA900);
    RH_ScopedInstall(ForAllParticles, 0x4AA930);
    RH_ScopedInstall(UpdateBoundingBoxCB, 0x4AA9A0);
    RH_ScopedInstall(GetBoundingSphereWld, 0x4AAAD0);
    RH_ScopedInstall(GetBoundingSphereLcl, 0x4AAB50);
    RH_ScopedInstall(SetBoundingSphere, 0x4AAB80);
    RH_ScopedInstall(ResetBoundingSphere, 0x4AABF0);
    RH_ScopedInstall(SetConstTime, 0x4AA6C0);
    RH_ScopedInstall(SetRateMult, 0x4AA6F0);
    RH_ScopedInstall(SetTimeMult, 0x4AA710);
    RH_ScopedInstall(SetVelAdd, 0x4AA730);
    RH_ScopedInstall(SetLocalParticles, 0x4AA910);
    RH_ScopedInstall(SetZTestEnable, 0x4AAC50);
    RH_ScopedInstall(SetMustCreatePrts, 0x4AAC70);
    RH_ScopedInstall(DoFxAudio, 0x4AAC90);
    RH_ScopedInstall(IsVisible, 0x4AAF30);
    RH_ScopedInstall(Update, 0x4AAF70);
}
FxSystem_c* FxSystem_c::Constructor() { this->FxSystem_c::FxSystem_c(); return this; }
FxSystem_c* FxSystem_c::Destructor() { this->FxSystem_c::~FxSystem_c(); return this; }

// 0x4AAF00
FxSystem_c::FxSystem_c() : ListItem_c() {
    m_SystemBP        = nullptr;
    m_BoundingSphere  = nullptr;
    m_MustCreateParticles = false;
    m_FireAE.m_FxSystem = nullptr; // exe 0x4AAF00 clears [+0x100] (the inlined CAEFireAudioEntity constructor)
}

// 0x4AA260
FxSystem_c::~FxSystem_c() {
    m_SystemBP = nullptr;

    if (m_BoundingSphere) // looks pointless
        CMemoryMgr::Free(m_BoundingSphere);

    if (m_allocatedParentMat)
        RwMatrixDestroy(m_ParentMatrix);
}

// 0x4AA750
bool FxSystem_c::Init(FxSystemBP_c* systemBP, const RwMatrix& local, RwMatrix* parent) {
    m_SystemBP     = systemBP;
    m_LocalMatrix  = local;
    m_ParentMatrix = parent;
    m_fCurrentTime = 0;
    m_nPlayStatus  = eFxSystemPlayStatus::FX_STOPPED;
    m_nKillStatus  = eFxSystemKillStatus::FX_NOT_KILLED;
    m_UseConstTime = false;
    m_nConstTime   = 0;
    m_nRateMult    = 1000;
    m_nTimeMult    = 1000;
    m_VelAdd       = CVector();
    m_allocatedParentMat = false; // exe 0x4AA77F: flags byte [+0x62] = (b & 0xFC) | 4
    m_createLocal        = false;
    m_useZTest     = true;

    m_BoundingSphere = nullptr;
    if (m_SystemBP->m_BoundingSphere) {
        m_BoundingSphere = new (true) FxSphere_c(*systemBP->m_BoundingSphere);
    }

    m_Prims = new FxPrim_c * [m_SystemBP->m_nNumPrims];
    for (auto i = 0; i < m_SystemBP->m_nNumPrims; i++) {
        m_Prims[i] = m_SystemBP->m_Prims[i]->CreateInstance();
        m_Prims[i]->Init(m_SystemBP->m_Prims[i], this);
    }

    m_FireAE.Initialise(this);
    return true;
}

// 0x4AA840
void FxSystem_c::Exit() {
    for (auto& prim : GetPrims()) {
        delete prim;
    }
    delete[] m_Prims;
    m_FireAE.Terminate();
}

// 0x4AA2F0
void FxSystem_c::Play() {
    if (m_nPlayStatus != eFxSystemPlayStatus::T2) {
        m_fCurrentTime = 0;
        for (auto& prim : GetPrims()) {
            prim->Reset();
        }
    }

    m_nKillStatus = eFxSystemKillStatus::FX_NOT_KILLED;
    m_nPlayStatus = eFxSystemPlayStatus::FX_PLAYING;

    m_stopParticleCreation = false;
    m_prevCulled = false;

    // 0x4AA2F0: the exe multiplies the (rand() % 10000) by the float constant 1e-4f (0x858FC4 = 0x38D1B717, `fild; fmul`), it does NOT divide by 10000
    const auto rnd = CGeneral::GetRandomNumber() % 10'000;
    m_LoopInterval = (float)((x87d)rnd * (x87d)0.0001f * ((x87d)m_SystemBP->m_fLoopLength - (x87d)m_SystemBP->m_fLoopIntervalMin) + (x87d)m_SystemBP->m_fLoopIntervalMin);
}

// 0x4AA370
void FxSystem_c::Pause() {
    if (m_nPlayStatus == eFxSystemPlayStatus::FX_STOPPED)
        return;

    if (m_nPlayStatus == eFxSystemPlayStatus::T2) {
        m_nPlayStatus = eFxSystemPlayStatus::FX_PLAYING;
    } else {
        m_nPlayStatus = eFxSystemPlayStatus::T2;
    }
}

// 0x4AA390
void FxSystem_c::Stop() {
    m_nPlayStatus = eFxSystemPlayStatus::FX_STOPPED;
    m_fCurrentTime = 0;

    for (auto& prim : GetPrims()) {
        prim->Reset();
    }
}

// 0x4AA3D0
void FxSystem_c::PlayAndKill() {
    Play();

    if (m_SystemBP->m_nPlayMode != 0)
        return;

    m_nKillStatus = FX_PLAY_AND_KILL;
}

// 0x4AA3F0
void FxSystem_c::Kill() {
    Stop();
    m_nKillStatus = FX_KILLED;
}

// 0x4AA400
void FxSystem_c::AttachToBone(CEntity* entity, eBoneTag boneId) {
    VERIFY(m_ParentMatrix = entity->GetBoneMatrix(boneId));
}

auto CanAddParticle() {
    // NOTSA: original rolled `(int32)(rand * 100)` and compared with 50 / 25 (`< 50` => skip), inlined in both AddParticle overloads
    const auto roll = NOTSA_FTOL(int32, (float)(CGeneral::GetRandomNumber() & 0xFFFF) * (1.0f / 32768.0f) * 100.0f);
    if (g_fx.GetFxQuality() == FX_QUALITY_LOW && roll < 50) {
        return false;
    }
    if (g_fx.GetFxQuality() == FX_QUALITY_MEDIUM && roll < 25) {
        return false;
    }
    return true;
}

// 0x4AA440
void FxSystem_c::AddParticle(const CVector& pos, const CVector& vel, float timeSince, const FxPrtMult_c& fxMults, float rotZ, float lightMult, float lightMultLimit, bool createLocal) {
    if (CanAddParticle()) {
        const auto brightness = lightMult < lightMultLimit ? 1.0f - lightMultLimit + lightMult : 1.0f;
        for (auto& prim : GetPrims()) {
            if (prim->m_bEnabled) {
                prim->AddParticle(pos, vel, timeSince, fxMults, rotZ, brightness, createLocal);
            }
        }
    }
}

// unused
// 0x4AA540
void FxSystem_c::AddParticle(const RwMatrix& mat, const CVector& vel, float timeSince, const FxPrtMult_c& fxMults, float rotZ, float lightMult, float lightMultLimit, bool createLocal) {
    if (CanAddParticle()) {
        const auto brightness = lightMult < lightMultLimit ? 1.0f - lightMultLimit + lightMult : 1.0f;
        for (auto& prim : GetPrims()) {
            prim->AddParticle(mat, vel, timeSince, fxMults, rotZ, brightness, createLocal);
        }
    }
}

// 0x4AA610
void FxSystem_c::EnablePrim(int32 primIndex, bool enable) {
    m_Prims[primIndex]->Enable(enable);
}

// 0x4AA630
void FxSystem_c::SetMatrix(RwMatrix* matrix) {
    if (m_allocatedParentMat)
        *m_ParentMatrix = *matrix;
    else
        m_ParentMatrix = matrix;
}

// 0x4AA660
void FxSystem_c::SetOffsetPos(const CVector& pos) {
    m_LocalMatrix.pos = *(RwV3d*)&pos;
    RwMatrixUpdate(&m_LocalMatrix);
}

// 0x4AA690
void FxSystem_c::AddOffsetPos(const CVector& pos) {
    RwV3dAdd(&m_LocalMatrix.pos, &m_LocalMatrix.pos, &pos);
    RwMatrixUpdate(&m_LocalMatrix);
}

// 0x4AA6C0
void FxSystem_c::SetConstTime(bool on, float time) {
    m_UseConstTime = on;
    m_nConstTime   = NOTSA_FTOL(uint16, time * 256.0f);
}

// 0x4AA6F0
void FxSystem_c::SetRateMult(float mult) {
    m_nRateMult = NOTSA_FTOL(uint16, mult * 1000.0f);
}

// 0x4AA710
void FxSystem_c::SetTimeMult(float mult) {
    m_nTimeMult = NOTSA_FTOL(uint16, mult * 1000.0f);
}

// 0x4AA730
void FxSystem_c::SetVelAdd(const CVector& velocity) {
    m_VelAdd = velocity;
}

// 0x4AA910
void FxSystem_c::SetLocalParticles(bool enable) {
    m_createLocal = enable;
}

// 0x4AAC50
void FxSystem_c::SetZTestEnable(bool enable) {
    m_useZTest = enable;
}

// 0x4AAC70
void FxSystem_c::SetMustCreatePrts(bool enable) {
    m_MustCreateParticles = enable;
}

// 0x4AA890
void FxSystem_c::CopyParentMatrix() {
    RwMatrix* old = m_ParentMatrix;
    RwMatrix* allocated = RwMatrixCreate();
    m_ParentMatrix = allocated;
    *allocated = *old;
    m_allocatedParentMat = true;
}

// 0x4AA8C0
void FxSystem_c::GetCompositeMatrix(RwMatrix* out) const {
    if (m_ParentMatrix)
        RwMatrixMultiply(out, &m_LocalMatrix, m_ParentMatrix);
    else
        *out = m_LocalMatrix;
}

// 0x4AA900
eFxSystemPlayStatus FxSystem_c::GetPlayStatus() const {
    return m_nPlayStatus;
}

// 0x4AA930
uint32 FxSystem_c::ForAllParticles(void(*callback)(Particle_c*, int32, FxBox_c**), FxBox_c* data) {
    auto count = 0;

    for (auto& prim : m_SystemBP->GetPrims()) {
        for (auto* particle = prim->m_Particles.GetHead(); particle; particle = prim->m_Particles.GetNext(particle)) {
            if (!prim->m_Type && this == particle->m_System) { // 0x4AA95A: `test al, al; jne skip` on the prim type (0 = emitter)
                callback(particle, 0, &data);
                count++;
            }
        }
    }

    return count;
}

// 0x4AA9A0
void FxSystem_c::UpdateBoundingBoxCB(Particle_c* particle, int32 a2, FxBox_c** data) {
    if (a2 != 0) {
        return;
    }
    FxBox_c& box = **data;
    const CVector& pos = particle->m_Pos;
    if (pos.x < box.minX) {
        box.minX = pos.x;
    }
    if (box.maxX < pos.x) {
        box.maxX = pos.x;
    }
    if (pos.y < box.minY) {
        box.minY = pos.y;
    }
    if (box.maxY < pos.y) {
        box.maxY = pos.y;
    }
    if (pos.z < box.minZ) {
        box.minZ = pos.z;
    }
    if (box.maxZ < pos.z) {
        box.maxZ = pos.z;
    }
}

// 0x4AAA40
void FxSystem_c::GetBoundingBox(FxBox_c* out) {
    out->Reset();

    if (ForAllParticles(UpdateBoundingBoxCB, out) != 0) {
        return;
    }

    auto mat = g_fxMan.FxRwMatrixCreate();
    if (m_ParentMatrix) {
        RwMatrixMultiply(mat, &m_LocalMatrix, m_ParentMatrix);
    } else {
        *mat = m_LocalMatrix;
    }

    out->minX = out->maxX = mat->pos.x;
    out->minY = out->maxY = mat->pos.y;
    out->minZ = out->maxZ = mat->pos.z;
    g_fxMan.FxRwMatrixDestroy(mat);
}

// 0x4AAAD0
bool FxSystem_c::GetBoundingSphereWld(FxSphere_c* out) const {
    if (!m_BoundingSphere)
        return false;

    auto mat = g_fxMan.FxRwMatrixCreate();
    GetCompositeMatrix(mat);

    RwV3dTransformPoints(reinterpret_cast<RwV3d*>(out), reinterpret_cast<const RwV3d*>(m_BoundingSphere), 1, mat);
    out->m_fRadius = m_BoundingSphere->m_fRadius;
    g_fxMan.FxRwMatrixDestroy(mat);
    return true;
}

// 0x4AAB50
bool FxSystem_c::GetBoundingSphereLcl(FxSphere_c* out) const {
    if (!m_BoundingSphere)
        return false;

    *out = *m_BoundingSphere;
    return true;
}

// 0x4AAB80
void FxSystem_c::SetBoundingSphere(FxSphere_c* sphere) {
    if (sphere) {
        // 0x4AAB8C: the exe copies the 0x14 bytes of `*sphere` into the own sphere (allocating it first when missing); it never stores the pointer
        if (!m_BoundingSphere) {
            m_BoundingSphere = new (true) FxSphere_c();
        }
        *m_BoundingSphere = *sphere;
    } else if (m_BoundingSphere) {
        CMemoryMgr::Free(m_BoundingSphere);
        m_BoundingSphere = nullptr;
    }
}

// 0x4AABF0
void FxSystem_c::ResetBoundingSphere() {
    if (m_SystemBP->m_BoundingSphere) {
        if (!m_BoundingSphere) {
            m_BoundingSphere = new (true) FxSphere_c();
        }
        *m_BoundingSphere = *m_SystemBP->m_BoundingSphere; // 0x4AAC1E: 5 dwords copied, the pointer is not replaced
    } else if (m_BoundingSphere) {
        CMemoryMgr::Free(m_BoundingSphere);
        m_BoundingSphere = nullptr;
    }
}

// 0x4AAC90
void FxSystem_c::DoFxAudio(CVector pos) {
    constexpr struct { const char* hash; eAudioEvents event; } mapping[] = {
        { "fire",           AE_FIRE               },
        { "fire_med",       AE_FIRE_MEDIUM        },
        { "fire_large",     AE_FIRE_LARGE         },
        { "fire_car",       AE_FIRE_CAR           },
        { "fire_bike",      AE_FIRE_BIKE          },
        { "Flame",          AE_FIRE_FLAME         },
        { "molotov_flame",  AE_FIRE_MOLOTOV_FLAME },
        { "water_hydrant",  AE_FIRE_HYDRANT       },
        { "water_fountain", AE_FIRE_HYDRANT       },
        { "water_fnt_tme",  AE_FIRE_HYDRANT       },
        { "smoke_flare",    AE_SMOKE_FLARE        },
        { "teargas",        AE_TEARGAS            },
        { "heli_dust",      AE_HELI_DUST          },
    };
    for (auto& [hash, event] : mapping) {
        if (m_SystemBP->GetNameKey() == CKeyGen::GetUppercaseKey(hash)) {
            m_FireAE.AddAudioEvent(event, pos);
        }
    }
}

// 0x4AAF30
bool FxSystem_c::IsVisible() const {
    FxSphere_c sphere;
    if (GetBoundingSphereWld(&sphere)) {
        FxFrustumInfo_c* info = g_fxMan.GetFrustumInfo();
#ifdef NOTSA_STATEHASH
        const int fxf73Before = (int)sphere.m_nNumPlanesPassed;
        const bool visLog = info->IsCollision(sphere);
        { // BOOTLOG73 (log only): the IsCollision inputs and every test, hex
            const uint32_t key = m_SystemBP ? m_SystemBP->GetNameKey() : 0u;
            const auto it = notsa::rr::FxNameMap().find(key);
            if (FILE* h = notsa::rr::Fxf73File(it != notsa::rr::FxNameMap().end() ? it->second.c_str() : nullptr)) {
                const auto F = [h](const char* n, float v) { std::fprintf(h, " %s=%08x/%.9g", n, std::bit_cast<uint32_t>(v), (double)v); };
                const auto D = [h](const char* n, double v) { std::fprintf(h, " %s=%016llx/%.17g", n, (unsigned long long)std::bit_cast<uint64_t>(v), v); };
                const auto V = [h](const char* n, const CVector& v) { std::fprintf(h, " %s=%08x,%08x,%08x/%.9g,%.9g,%.9g", n, std::bit_cast<uint32_t>(v.x), std::bit_cast<uint32_t>(v.y), std::bit_cast<uint32_t>(v.z), (double)v.x, (double)v.y, (double)v.z); };
                std::fprintf(h, "F rec=%d fc=%u sys=%p key=%08x", notsa::rr::LoadLogRecFrame(), (unsigned)CTimer::GetFrameCounter(), (const void*)this, key);
                V("centre", sphere.m_vecCenter); F("radius", sphere.m_fRadius);
                std::fprintf(h, " passedBefore=%d passedAfter=%d", fxf73Before, (int)sphere.m_nNumPlanesPassed);
                const auto& fs = info->m_Sphere;
                V("frustCentre", fs.m_vecCenter); F("frustRadius", fs.m_fRadius);
                for (int i = 0; i < 4; i++) {
                    char n[8]; std::snprintf(n, sizeof n, "n%d", i); V(n, *(const CVector*)&info->m_Planes[i].normal); std::snprintf(n, sizeof n, "d%d", i); F(n, info->m_Planes[i].distance);
                }
                const x87d dx = (x87d)sphere.m_vecCenter.x - (x87d)fs.m_vecCenter.x, dy = (x87d)sphere.m_vecCenter.y - (x87d)fs.m_vecCenter.y, dz = (x87d)sphere.m_vecCenter.z - (x87d)fs.m_vecCenter.z;
                const x87d r = (x87d)fs.m_fRadius + (x87d)sphere.m_fRadius;
                const bool sphOk = r * r > dz * dz + dy * dy + dx * dx;
                std::fprintf(h, " sphereTest=%d", sphOk ? 1 : 0); D("rr", (double)(r * r)); D("dd", (double)(dz * dz + dy * dy + dx * dx));
                if (sphOk) {
                    auto idx = (uint32)fxf73Before;
                    for (int i = 0; i < 4; i++, idx++) {
                        const auto& p = info->m_Planes[idx & 3];
                        const x87d dist = (x87d)p.normal.y * (x87d)sphere.m_vecCenter.y + (x87d)p.normal.x * (x87d)sphere.m_vecCenter.x + (x87d)p.normal.z * (x87d)sphere.m_vecCenter.z - (x87d)p.distance;
                        const bool rej = dist > (double)sphere.m_fRadius;
                        char n[12]; std::snprintf(n, sizeof n, "dist%u", idx & 3); D(n, (double)dist);
                        std::fprintf(h, " rej%u=%d", idx & 3, rej ? 1 : 0);
                        if (rej) break;
                    }
                }
                std::fprintf(h, " result=%d\n", visLog ? 1 : 0); std::fflush(h);
            }
        }
        if (FILE* lf = notsa::rr::FrustLog()) { // SH7 NOTSA_SH_FRUSTLOG I row (log only)
            const uint32_t key = m_SystemBP ? m_SystemBP->GetNameKey() : 0u;
            const auto it = notsa::rr::FxNameMap().find(key);
            std::fprintf(lf, "%d %llu I %s key=%08x sys=%p sphere=%.9g,%.9g,%.9g,%.9g result=%d ", notsa::rr::LoadLogRecFrame(), (unsigned long long)notsa::rr::RandCountNow(), it != notsa::rr::FxNameMap().end() ? it->second.c_str() : "?", key, (const void*)this,
                (double)sphere.m_vecCenter.x, (double)sphere.m_vecCenter.y, (double)sphere.m_vecCenter.z, (double)sphere.m_fRadius, (int)visLog);
            const auto& fs = info->m_Sphere;
            const double dx = (double)sphere.m_vecCenter.x - fs.m_vecCenter.x, dy = (double)sphere.m_vecCenter.y - fs.m_vecCenter.y, dz = (double)sphere.m_vecCenter.z - fs.m_vecCenter.z, rr = (double)fs.m_fRadius + sphere.m_fRadius;
            double pd[4]; for (int i = 0; i < 4; i++) { const auto& p = info->m_Planes[i]; pd[i] = (double)p.normal.y * sphere.m_vecCenter.y + (double)p.normal.x * sphere.m_vecCenter.x + (double)p.normal.z * sphere.m_vecCenter.z - (double)p.distance; }
            char why[8] = "N"; if (!(rr * rr > dz * dz + dy * dy + dx * dx)) { std::strcpy(why, "S"); } else if (!visLog) { std::snprintf(why, sizeof(why), "P%d", (int)sphere.m_nNumPlanesPassed); }
            std::fprintf(lf, "reason=%s frustSphere=%.9g,%.9g,%.9g,%.9g planedist=%.9g,%.9g,%.9g,%.9g planesPassed=%d\n", why, (double)fs.m_vecCenter.x, (double)fs.m_vecCenter.y, (double)fs.m_vecCenter.z, (double)fs.m_fRadius, pd[0], pd[1], pd[2], pd[3], (int)sphere.m_nNumPlanesPassed);
            std::fflush(lf);
        }
        if (!visLog)
            return false;
#else
        if (!info->IsCollision(sphere))
            return false;
#endif
    }
#ifdef NOTSA_STATEHASH
    else if (FILE* lf = notsa::rr::FrustLog()) { // SH7: no bounding sphere => always visible
        const uint32_t key = m_SystemBP ? m_SystemBP->GetNameKey() : 0u;
        const auto it = notsa::rr::FxNameMap().find(key);
        std::fprintf(lf, "%d %llu I %s key=%08x sys=%p nosphere result=1 reason=X\n", notsa::rr::LoadLogRecFrame(), (unsigned long long)notsa::rr::RandCountNow(), it != notsa::rr::FxNameMap().end() ? it->second.c_str() : "?", key, (const void*)this);
        std::fflush(lf);
    }
#endif
    return true;
}

// 0x4AAF70
bool FxSystem_c::Update(RwCamera* camera, float timeDelta) {
    if (m_nKillStatus == FX_3) {
        return true;
    }
    if (m_nKillStatus == FX_KILLED) {
        m_nKillStatus = FX_3;
        return false;
    }

    RwMatrix* mat = g_fxMan.FxRwMatrixCreate();
    if (m_ParentMatrix) {
        RwMatrixMultiply(mat, &m_LocalMatrix, m_ParentMatrix);
    } else {
        *mat = m_LocalMatrix;
    }

    const float prevCamDist = m_fCameraDistance;
    const RwV3d& camPos     = RwFrameGetMatrix(RwCameraGetFrame(camera))->pos;
    const RwV3d matPos = mat->pos; // the exe keeps reading `mat` after releasing it to its freelist (still valid there); a copy is equivalent
    g_fxMan.FxRwMatrixDestroy(mat);

    const RwV3d delta = {
        camPos.x - matPos.x,
        camPos.y - matPos.y,
        camPos.z - matPos.z,
    };
    m_fCameraDistance = RwV3dLength(&delta);

    const float cullDist = (float)m_SystemBP->m_nCullDist * (1.0f / 256.0f);
    bool        culled   = false;

    const auto Process = [&]() -> bool { // Returns true if particle prims have been updated
        if (m_nPlayStatus != eFxSystemPlayStatus::FX_PLAYING) {
            return false;
        }

        float dt = (float)m_nTimeMult * 0.001f * timeDelta;
        m_fCurrentTime = m_UseConstTime
            ? (float)m_nConstTime * (1.0f / 256.0f)
            : dt + m_fCurrentTime;

        const auto playMode = m_SystemBP->m_nPlayMode;
        if (playMode == 2 && m_SystemBP->m_fLoopIntervalMin > 0.0f) {
            if (m_fCurrentTime > m_SystemBP->m_fLength) {
                m_stopParticleCreation = true;
            }
            const float limit = m_SystemBP->m_fLength + m_LoopInterval;
            if (limit < m_fCurrentTime) {
                m_fCurrentTime -= limit;
                const auto rnd = CGeneral::GetRandomNumber() % 10'000;
                m_stopParticleCreation = false;
                m_LoopInterval = (float)rnd * 0.0001f * (m_SystemBP->m_fLoopLength - m_SystemBP->m_fLoopIntervalMin) + m_SystemBP->m_fLoopIntervalMin;
            }
        } else if (m_fCurrentTime > m_SystemBP->m_fLength) {
            switch (playMode) {
            case 0:
                Stop();
                if (m_nKillStatus == FX_PLAY_AND_KILL) {
                    m_nKillStatus = FX_KILLED;
                }
                break;
            case 1:
                m_fCurrentTime = m_SystemBP->m_fLength;
                break;
            case 2:
                m_fCurrentTime -= m_SystemBP->m_fLength;
                break;
            case 3:
                Stop();
                break;
            }
        }

        if (m_prevCulled) {
            dt += 0.25f;
        }

        for (auto i = 0; i < (int8)m_SystemBP->m_nNumPrims; i++) {
            m_Prims[i]->Update(m_fCurrentTime, dt);
        }
        return true;
    };

#ifdef NOTSA_STATEHASH
    const char* name42 = nullptr; { const auto it = notsa::rr::FxNameMap().find(m_SystemBP->GetNameKey()); name42 = it != notsa::rr::FxNameMap().end() ? it->second.c_str() : "?"; }
    const bool on42 = notsa::rr::BootLog42On(name42);
    const int prevCulled42 = m_prevCulled ? 1 : 0;
    int vis42 = -1; // BOOTLOG42: the same short circuit as the exe's test; vis42 only records the IsVisible result when it is evaluated
    const bool cull42 = m_SystemBP->m_nPlayMode != 0 && !(m_fCameraDistance < cullDist && (vis42 = IsVisible() ? 1 : 0) != 0);
    if (on42) {
        const float cp42[3]{ camPos.x, camPos.y, camPos.z }, mp42[3]{ matPos.x, matPos.y, matPos.z }, lp42[3]{ m_LocalMatrix.pos.x, m_LocalMatrix.pos.y, m_LocalMatrix.pos.z };
        const float pp42[3]{ m_ParentMatrix ? m_ParentMatrix->pos.x : 0.f, m_ParentMatrix ? m_ParentMatrix->pos.y : 0.f, m_ParentMatrix ? m_ParentMatrix->pos.z : 0.f };
        notsa::rr::BootLog42Row(name42, this, (int)m_nPlayStatus, (int)m_nKillStatus, (int)m_SystemBP->m_nPlayMode, cullDist, m_fCameraDistance, prevCamDist, cp42, mp42, m_ParentMatrix, pp42, lp42, vis42, cull42 ? 1 : 0, prevCulled42);
    }
    // BOOTLOG60 (log only, pure reads): the P row after the cull / Process decision
    const auto Log60 = [&](int ran, int res, float t0, uint64_t rc0, int stop0) {
        if (!on42) return;
        int mask = 0, types[8]{}; const int np = (int8)m_SystemBP->m_nNumPrims;
        for (int i = 0; i < np && i < 31; i++) if (m_Prims[i] && m_Prims[i]->m_bEnabled) mask |= 1 << i;
        for (int i = 0; i < np && i < 8; i++) types[i] = m_Prims[i] && m_Prims[i]->m_PrimBP ? (int)m_Prims[i]->m_PrimBP->m_Type : -1;
        notsa::rr::BootLog60Proc(name42, this, ran, res, t0, m_fCurrentTime, m_UseConstTime ? 1 : 0, (int)m_nConstTime, (int)m_nTimeMult, timeDelta, mask, np, rc0,
                                 stop0, m_stopParticleCreation ? 1 : 0, m_SystemBP->m_fLength, m_SystemBP->m_fLoopIntervalMin, m_LoopInterval, types);
    };
    const auto Process60 = [&]() -> bool { const float t0 = m_fCurrentTime; const int s0 = m_stopParticleCreation ? 1 : 0; const uint64_t rc0 = notsa::rr::RandCountNow(); const bool r = Process(); Log60(1, r ? 1 : 0, t0, rc0, s0); return r; };
    if (cull42) {
        Log60(0, 0, m_fCurrentTime, notsa::rr::RandCountNow(), m_stopParticleCreation ? 1 : 0);
#else
    if (m_SystemBP->m_nPlayMode != 0 && !(m_fCameraDistance < cullDist && IsVisible())) {
#endif
        culled = true;
#ifdef NOTSA_STATEHASH
    } else if (Process60()) {
#else
    } else if (Process()) {
#endif
        m_prevCulled = false;
        if (m_nPlayStatus == eFxSystemPlayStatus::FX_PLAYING) {
            DoFxAudio(CVector{matPos});
        }
        return false;
    }

    if (m_nPlayStatus == eFxSystemPlayStatus::FX_STOPPED
        && m_fCameraDistance < cullDist
        && cullDist <= prevCamDist
        && m_SystemBP->m_nPlayMode == 3
    ) {
        Play();
    }
    m_prevCulled = culled;
    if (m_nPlayStatus == eFxSystemPlayStatus::FX_PLAYING) {
        DoFxAudio(CVector{matPos});
    }
    return false;
}

// NOTSA
std::span<FxPrim_c*> FxSystem_c::GetPrims() {
    return std::span{ m_Prims, m_SystemBP->m_nNumPrims };
}
