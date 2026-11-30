/*
    Plugin-SDK file
    Authors: GTA Community. See more here
    https://github.com/DK22Pac/plugin-sdk
    Do not delete this comment block. Respect others' work!
*/
#include "StdInc.h"

#include "FxManager.h"
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#include "FxEmitterPrt.h"
#include "FxSystem.h"
#endif
#ifdef NOTSA_PORTABLE
#include "portable/path_resolve.h"
#include "portable/sh7log.h"
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#endif
#endif
#include "FxEmitterPrt.h"
#include "CustomBuildingDNPipeline.h"
#include "FxTools.h"
#include "FxSystem.h"
#include "FxSystemBP.h"
#include "FxPrimBP.h"
#include "Particle.h"

NOTSA_GLOBAL(g_fxMan, 0xA9AE80, (FxManager_c), {}); VALIDATE_SIZE(g_fxMan, 188);

void FxManager_c::InjectHooks() {
    RH_ScopedClass(FxManager_c);
    RH_ScopedCategory("Fx");

    RH_ScopedInstall(Constructor, 0x4A9470);
    RH_ScopedInstall(Destructor, 0x4A90A0);
    RH_ScopedInstall(Init, 0x4A98E0);
    RH_ScopedInstall(Exit, 0x4A9A10);
    RH_ScopedInstall(DestroyFxSystem, 0x4A9810);
    RH_ScopedInstall(DestroyAllFxSystems, 0x4A98B0);
    RH_ScopedInstall(Update, 0x4A9A80);
    RH_ScopedInstall(LoadFxProject, 0x5C2420);
    RH_ScopedInstall(UnloadFxProject, 0x4A9AE0);
    RH_ScopedInstall(LoadFxSystemBP, 0x5C1F50);
    RH_ScopedInstall(FindFxSystemBP, 0x4A9360);
    RH_ScopedInstall(GetFrustumInfo, 0x4A9130);
    RH_ScopedInstall(CalcFrustumInfo, 0x4A9140);
    RH_ScopedInstall(Render, 0x4A92A0);
    RH_ScopedInstall(ReturnParticle, 0x4A93B0);
    RH_ScopedInstall(GetParticle, 0x4A93C0);
    RH_ScopedInstall(FreeUpParticle, 0x4A9400);
    RH_ScopedInstall(SetWindData, 0x4A93E0);
    RH_ScopedInstall(FxRwMatrixCreate, 0x4A9440);
    RH_ScopedInstall(FxRwMatrixDestroy, 0x4A9460);
    RH_ScopedInstall(ShouldCreate, 0x4A9500);
    RH_ScopedOverloadedInstall(CreateFxSystem, "2", 0x4A9BB0, FxSystem_c* (FxManager_c::*)(const char*, const RwMatrix&, RwMatrix*, bool));
    RH_ScopedOverloadedInstall(CreateFxSystem, "1", 0x4A95C0, FxSystem_c* (FxManager_c::*)(FxSystemBP_c*, const RwMatrix&, RwMatrix*, bool));
    RH_ScopedOverloadedInstall(CreateFxSystem, "4", 0x4A9BE0, FxSystem_c* (FxManager_c::*)(const char*, const CVector&, RwMatrix*, bool));
    RH_ScopedOverloadedInstall(CreateFxSystem, "3", 0x4A96B0, FxSystem_c* (FxManager_c::*)(FxSystemBP_c*, const CVector&, RwMatrix*, bool));
}

// 0x4A9470
FxManager_c::FxManager_c() {
    m_FxEmitters = nullptr;
}

FxManager_c* FxManager_c::Constructor() {
    this->FxManager_c::FxManager_c();
    return this;
}

FxManager_c* FxManager_c::Destructor() {
    this->FxManager_c::~FxManager_c();
    return this;
}

// 0x4A98E0
bool FxManager_c::Init() {
    m_Pool.Init();

    m_nCurrentMatrix = 0;
    for (auto& matrix : m_apMatrices) {
        matrix = RwMatrixCreate();
    }

    m_FxEmitters = new FxEmitterPrt_c[FX_MANAGER_NUM_EMITTERS];
    for (auto i = 0; i < FX_MANAGER_NUM_EMITTERS; i++) {
        m_FxEmitterParticles.AddItem(&m_FxEmitters[i]);
    }

    return true;
}

// 0x4A9A10
void FxManager_c::Exit() {
    DestroyAllFxSystems();
    m_FxSystemBPs.RemoveAll();
    m_FxEmitters = nullptr;
    m_FxEmitterParticles.RemoveAll();
    CTxdStore::RemoveTxdSlot(m_nFxTxdIndex);
    std::ranges::for_each(m_apMatrices, RwMatrixDestroy);
    m_Pool.Exit();
}

// 0x4A9810
void FxManager_c::DestroyFxSystem(FxSystem_c* system) {
    assert(system);
    assert(system->m_SystemBP);

    for (auto i = 0; i < system->m_SystemBP->m_nNumPrims; i++) {
        auto& prim      = system->m_SystemBP->m_Prims[i];
        auto& particles = prim->m_Particles;
        for (Particle_c* it = particles.GetHead(); it;) {
            auto* const prt = it;
            it = particles.GetNext(it); // Iterator will be invalidated, so get next here immediately

            if (prt->m_System == system) {
#ifdef NOTSA_STATEHASH
                notsa::rr::BootLog32Prt("rm.destroy", prt, system, system->m_SystemBP->GetNameKey(), "cur,total", { prt->AsFxEmitterPrt()->m_fCurrentLife, prt->AsFxEmitterPrt()->m_fTotalLife }); // BOOTLOG32 (log only)
#endif
                prim->m_Particles.RemoveItem(prt);
                m_FxEmitterParticles.AddItem(prt);
            }
        }
    }

    m_FxSystems.RemoveItem(system);
    system->Exit();
    delete system;
}

// 0x4A98B0
void FxManager_c::DestroyAllFxSystems() {
    // The next system has to be fetched *before* destroying the current one, as that removes it from the list
    for (FxSystem_c* it = m_FxSystems.GetHead(), *next; it; it = next) {
        next = m_FxSystems.GetNext(it);
        DestroyFxSystem(it);
    }
}

// 0x5C2420
bool FxManager_c::LoadFxProject(const char* path) {
    char txdPath[256]; // to be set to "models\\effectsPC.txd"
    strcpy(txdPath, path);
    strcpy(&txdPath[strlen(path) - strlen(".fxp")], "PC.txd");

    // NOTSA: sanity check
#ifdef NOTSA_PORTABLE
    if (!notsa::portable::ExistsResolved(txdPath)) { // W-7
#else
    if (!fs::exists(txdPath)) {
#endif
        NOTSA_LOG_ERR("Fx TXD file '{}' doesn't exists. Game will crash after trying to render a fx!", txdPath);
    }

    m_nFxTxdIndex = CTxdStore::AddTxdSlot("fx");
    CTxdStore::LoadTxd(m_nFxTxdIndex, txdPath);
    CTxdStore::AddRef(m_nFxTxdIndex);
    CTxdStore::PushCurrentTxd();
    CTxdStore::SetCurrentTxd(m_nFxTxdIndex);

    auto* file = CFileMgr::OpenFile(path, "r");
    if (!file)
        return false;

    char line[256], buffer[128];

    ReadField<void>(file, "FX_PROJECT_DATA:"); // NOTSA

    while (true) {
        ReadField<void>(file);
        ReadLine(file, line, sizeof(line));
        RET_IGNORED(sscanf(line, "%s", buffer));
        if (strncmp(buffer, "FX_SYSTEM_DATA:", 16u))
            break;

        LoadFxSystemBP(path, file);
    }

    CFileMgr::CloseFile(file);
    CTxdStore::PopCurrentTxd();
    GetMemPool().Optimise();
    return true;
}

// 0x4A9AE0
void FxManager_c::UnloadFxProject() {
    // ((void(__thiscall*)(FxManager_c*))0x4A9AE0)(this);

    DestroyAllFxSystems();
    m_FxSystemBPs.RemoveAll();
    GetMemPool().Reset();
    m_FxEmitterParticles.RemoveAll();

    m_FxEmitters = new FxEmitterPrt_c[FX_MANAGER_NUM_EMITTERS];
    for (auto i = 0; i < FX_MANAGER_NUM_EMITTERS; i++) {
        m_FxEmitterParticles.AddItem(&m_FxEmitters[i]);
    }
}

// 0x5C1F50
void FxManager_c::LoadFxSystemBP(Const char* filename, FILESTREAM file) {
    // return ((FxSystemBP_c * (__thiscall*)(FxManager_c*, char*, FILESTREAM))0x5C1F50)(this, filename, file);

    int32 version;
    char line[256];
    ReadLine(file, line, sizeof(line));
    (void)sscanf(line, "%d", &version);

    auto system = new FxSystemBP_c();
    system->Load(filename, file, version);
    m_FxSystemBPs.AddItem(system);
}

// 0x4A9360
FxSystemBP_c* FxManager_c::FindFxSystemBP(const char* name) {
    // return ((FxSystemBP_c * (__thiscall*)(FxManager_c*, const char*))0x4A9360)(this, name);

    const auto key = CKeyGen::GetUppercaseKey(name);
    for (FxSystemBP_c* it = m_FxSystemBPs.GetHead(); it; it = m_FxSystemBPs.GetNext(it)) {
        if (it->m_nNameKey == key) {
            return it;
        }
    }

    NOTSA_LOG_ERR("Couldn't find Fx system bp '{}'", name);
    return nullptr;
}

// 0x4A9140
void FxManager_c::CalcFrustumInfo(RwCamera* camera) {
    const auto* matrix     = RwFrameGetMatrix(RwCameraGetFrame(camera));
    const auto* viewWindow = RwCameraGetViewWindow(camera);
    const auto farClip     = RwCameraGetFarClipPlane(camera);

    // 0x4A9140. The game runs the x87 at PC=24 (D3D), so every add / mul / div / sqrt of the exe rounds to float: plain float arithmetic below. Only FPATAN and FSIN
    // (not affected by the precision control) stay unrounded: the sine feeds the division / the product as an extended value (the `fst dword [esp+0x18]` after the
    // second FSIN stores a copy, the register is used unrounded); the angle is stored as a float. The exe has its OWN rad->deg (0x85A998) and deg->rad (0x85A7BC) factors.
    constexpr float kRadToDeg = std::bit_cast<float>(0x42652EEDu); // 0x85A998
    constexpr float kDegToRad = std::bit_cast<float>(0x3C8EFA2Eu); // 0x85A7BC
    const float dist    = std::sqrt(viewWindow->x * viewWindow->x + viewWindow->y * viewWindow->y);
    const float angle   = (float)(X87R(x87::atan2((double)dist, 1.0) * (double)kRadToDeg));
    const float radius0 = std::sqrt(dist * dist + 1.0f) * farClip;
    const double sinB   = x87::sin((double)((180.0f - (angle + angle)) * kDegToRad));
    const float  q      = (float)(X87R((double)radius0 / sinB));
    const double sinA   = x87::sin((double)(angle * kDegToRad));
    const float  radius = (float)(X87R((double)q * sinA));
    const float  atX = matrix->at.x * radius, atY = matrix->at.y * radius, atZ = matrix->at.z * radius;

    // the exe writes the centre and the radius only: m_Sphere.m_nNumPlanesPassed (+0x10) keeps its value
    m_Frustum.m_Sphere.m_vecCenter = CVector{ matrix->pos.x + atX, matrix->pos.y + atY, matrix->pos.z + atZ };
    m_Frustum.m_Sphere.m_fRadius   = radius;

    m_Frustum.m_Planes[0] = camera->frustumPlanes[2].plane;
    m_Frustum.m_Planes[1] = camera->frustumPlanes[3].plane;
    m_Frustum.m_Planes[2] = camera->frustumPlanes[4].plane;
    m_Frustum.m_Planes[3] = camera->frustumPlanes[5].plane;
#ifdef NOTSA_STATEHASH
    // SH7 NOTSA_SH_FRUSTLOG G row (log only)
    if (FILE* lf = notsa::rr::FrustLog()) {
        std::fprintf(lf, "%d %llu G cam=%p view=%.9g,%.9g near=%.9g far=%.9g proj=%d aspect=%.9g sphere=%.9g,%.9g,%.9g,%.9g fr=", notsa::rr::LoadLogRecFrame(), (unsigned long long)notsa::rr::RandCountNow(), (void*)camera,
            (double)viewWindow->x, (double)viewWindow->y, (double)camera->nearPlane, (double)camera->farPlane, (int)camera->projection, (double)CDraw::GetAspectRatio(),
            (double)m_Frustum.m_Sphere.m_vecCenter.x, (double)m_Frustum.m_Sphere.m_vecCenter.y, (double)m_Frustum.m_Sphere.m_vecCenter.z, (double)m_Frustum.m_Sphere.m_fRadius);
        for (int i = 0; i < 4; i++) { const auto& p = m_Frustum.m_Planes[i]; std::fprintf(lf, "%s%.9g/%08x,%.9g/%08x,%.9g/%08x,%.9g/%08x", i ? ";" : "", SH7F(p.normal.x), SH7F(p.normal.y), SH7F(p.normal.z), SH7F(p.distance)); }
        std::fprintf(lf, " cam6=");
        for (int i = 0; i < 6; i++) { const auto& p = camera->frustumPlanes[i].plane; std::fprintf(lf, "%s%.9g,%.9g,%.9g,%.9g", i ? ";" : "", (double)p.normal.x, (double)p.normal.y, (double)p.normal.z, (double)p.distance); }
        if (RwFrame* cf = RwCameraGetFrame(camera)) { // camera frame LTM (read directly, no sync)
            const RwMatrix& m = cf->ltm;
            std::fprintf(lf, " camframe=right:%.9g,%.9g,%.9g up:%.9g,%.9g,%.9g at:%.9g,%.9g,%.9g pos:%.9g,%.9g,%.9g", (double)m.right.x, (double)m.right.y, (double)m.right.z, (double)m.up.x, (double)m.up.y, (double)m.up.z, (double)m.at.x, (double)m.at.y, (double)m.at.z, (double)m.pos.x, (double)m.pos.y, (double)m.pos.z);
        }
        std::fprintf(lf, "\n"); std::fflush(lf);
    }
#endif
}

// 0x4A9A80
void FxManager_c::Update(RwCamera* camera, float timeDelta) {
    // ((void(__thiscall*)(FxManager_c*, RwCamera*, float))0x4A9A80)(this, camera, timeDelta);

    assert(camera);
    CalcFrustumInfo(camera);

    for (FxSystemBP_c* it = m_FxSystemBPs.GetHead(); it; it = m_FxSystemBPs.GetNext(it)) {
        it->Update(timeDelta);
    }

    for (FxSystem_c *it = m_FxSystems.GetHead(), *next{}; it; it = next) {
        next = m_FxSystems.GetNext(it); // the exe reads the next link before the node can be destroyed (0x4A9ABB)
        if (it->Update(camera, timeDelta)) {
            DestroyFxSystem(it);
        }
    }
}

// 0x4A92A0
void FxManager_c::Render(RwCamera* camera, bool bHeatHaze) {
    // ((void(__thiscall*)(FxManager_c*, RwCamera*, uint8))0x4A92A0)(this, camera, bHeatHaze);

    auto balance = 1.0f - CCustomBuildingDNPipeline::m_fDNBalanceParam;
    m_bHeatHazeEnabled = false;
    RwRenderStateSet(rwRENDERSTATEZTESTENABLE,          RWRSTATE(TRUE));
    RwRenderStateSet(rwRENDERSTATEZWRITEENABLE,         RWRSTATE(FALSE));
    RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, RWRSTATE(0));
    for (FxSystemBP_c* it = m_FxSystemBPs.GetHead(); it; it = m_FxSystemBPs.GetNext(it)) {
        it->Render(camera, balance * 0.6f + 0.4f, bHeatHaze);
    }
    RwRenderStateSet(rwRENDERSTATEZWRITEENABLE,         RWRSTATE(TRUE));
    RwRenderStateSet(rwRENDERSTATEZTESTENABLE,          RWRSTATE(TRUE));
}

// 0x4A93B0
void FxManager_c::ReturnParticle(FxEmitterPrt_c* emitter) {
    m_FxEmitterParticles.AddItem(emitter);
}

// 0x4A93C0 -- has no xref with primType != 0.
Particle_c* FxManager_c::GetParticle(int8 primType) {
    assert(!primType);

    return !primType ? m_FxEmitterParticles.RemoveHead() : nullptr;
}

// 0x4A9400
void FxManager_c::FreeUpParticle() {
    // ((void(__thiscall*)(FxManager_c*))0x4A9400)(this);

    FxSystem_c* system;
    do {
        do {
            auto numItems = m_FxSystems.GetNumItems();
            system = m_FxSystems.GetItemOffset(true, CGeneral::GetRandomNumber() % numItems);
        } while (system->m_MustCreateParticles);
    } while (!system->m_SystemBP->FreePrtFromSystem(system));
}

// 0x4A93E0
void FxManager_c::SetWindData(CVector* dir, float* speed) {
    m_pWindDir    = dir;
    m_pfWindSpeed = speed;
}

// 0x4A9440
RwMatrix* FxManager_c::FxRwMatrixCreate() {
    return m_apMatrices[m_nCurrentMatrix++];
}

// 0x4A9460
void FxManager_c::FxRwMatrixDestroy(RwMatrix* matrix) {
    m_nCurrentMatrix--;
}

// 0x4A9BB0
FxSystem_c* FxManager_c::CreateFxSystem(const char* name, const RwMatrix& transform, RwMatrix* objectMatrix, bool ignoreBoundingChecks) {
    FxSystemBP_c* systemBP = FindFxSystemBP(name);
    assert(systemBP);
    return CreateFxSystem(systemBP, transform, objectMatrix, ignoreBoundingChecks);
}

// 0x4A9BE0
FxSystem_c* FxManager_c::CreateFxSystem(Const char* name, const CVector& point, RwMatrix* objectMatrix, bool ignoreBoundingChecks) {
    FxSystemBP_c* systemBP = FindFxSystemBP(name);
    assert(systemBP);
    return CreateFxSystem(systemBP, point, objectMatrix, ignoreBoundingChecks);
}

// 0x4A96B0
FxSystem_c* FxManager_c::CreateFxSystem(FxSystemBP_c* systemBP, const CVector& point, RwMatrix* objectMatrix, bool ignoreBoundingChecks) {
    if (systemBP) {
        auto* pointMatrix = FxRwMatrixCreate();
        RwMatrixSetIdentity(pointMatrix);
        RwV3dAssign(RwMatrixGetPos(pointMatrix), &point);
        RwMatrixUpdate(pointMatrix);

        FxSystem_c* system = CreateFxSystem(systemBP, *pointMatrix, objectMatrix, ignoreBoundingChecks);

        FxRwMatrixDestroy(pointMatrix);
        return system;
    }
    return nullptr;
}

// 0x4A9500
bool FxManager_c::ShouldCreate(FxSystemBP_c* system, const RwMatrix& transform, RwMatrix* objectMatrix, bool ignoreBoundingChecks) {
    if (ignoreBoundingChecks)
        return true;

    if (!system->m_BoundingSphere)
        return true;

    auto* curr = FxRwMatrixCreate();
    if (objectMatrix)
        RwMatrixMultiply(curr, &transform, objectMatrix);
    else
        *curr = transform;

    FxSphere_c pointsOut;
    RwV3dTransformPoints(&pointsOut.m_vecCenter, reinterpret_cast<const RwV3d*>(system->m_BoundingSphere), 1, curr);
    pointsOut.m_fRadius = system->m_BoundingSphere->m_fRadius;
    FxRwMatrixDestroy(curr);
    return GetFrustumInfo()->IsCollision(pointsOut) != 0;
}

// 0x4A95C0
FxSystem_c* FxManager_c::CreateFxSystem(FxSystemBP_c* systemBP, const RwMatrix& transform, RwMatrix* objectMatrix, bool ignoreBoundingChecks) {
    if (systemBP && ShouldCreate(systemBP, transform, objectMatrix, ignoreBoundingChecks)) {
        auto* fx = new FxSystem_c();
        fx->Init(systemBP, transform, objectMatrix);
        m_FxSystems.AddItem(fx);
#ifdef NOTSA_STATEHASH
        notsa::rr::BootLog22Create(fx, systemBP->GetNameKey(), objectMatrix, transform.pos.x, transform.pos.y, transform.pos.z);
#endif

        const auto quality = g_fx.GetFxQuality();
        switch (quality) {
        case FX_QUALITY_LOW:
            fx->SetRateMult(0.5f);
            break;
        case FX_QUALITY_MEDIUM:
            fx->SetRateMult(0.75f);
            break;
        case FX_QUALITY_HIGH:
        case FX_QUALITY_VERY_HIGH:
            fx->SetRateMult(1.0f);
            break;
        };

        return fx;
    }
    return nullptr;
}
