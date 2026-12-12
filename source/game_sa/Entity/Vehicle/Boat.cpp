#include "StdInc.h"
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#define BUOY28(tag, names, ...) notsa::rr::BootLog28Buoy(tag, names, { __VA_ARGS__ }) // BOOTLOG28 (log only)
#else
#define BUOY28(...)
#endif
#ifdef NOTSA_STATEHASH
#define BOAT120(tag, names, ...) notsa::rr::BootLog120Boat(tag, this, names, { __VA_ARGS__ }) // BOOTLOG120 (log only)
#else
#define BOAT120(...)
#endif

#include "Boat.h"
#include "CarCtrl.h"
#include "ControllerConfigManager.h"

const float SECOND_LOD_DISTANCE = 150.0f; // 0x872188
const float BOAT_HEADING_NOT_LOCKED = -9999.99f; // 0xC61C3FF6 (not -10000): "no anchor heading yet" / "FlyingControl: use the pad value"

static const constexpr auto uiNumIndices{ 6u };
NOTSA_GLOBAL(KeepWaterOutIndices, 0xC27988, (RwImVertexIndex[uiNumIndices]), {});
static const constexpr auto uiNumVertices{ 4u };
NOTSA_GLOBAL(KeepWaterOutVertices, 0xC278F8, (RwIm3DVertex[uiNumVertices]), {});

const float BOAT_STEER_SMOOTH_RATE = 0.2f; // 0x87218C

const float BOAT_MOUSE_STEER_SCALE = -0.0035f; // 0x872190
const float BOAT_STEER_DAMP_THRESHOLD = 0.5f; // 0x872194
const float BOAT_STEER_DAMP_BASE = 0.985f; // 0x872198

const float fShapeLength = 0.4f; // 0x8D3944
const float fShapeTime = 0.05f; // 0x8D3948

NOTSA_GLOBAL(fRangeMult, 0x8D394C, (float), { 0.6f }); // 0.6f
NOTSA_GLOBAL(fTimeMult, 0xC279CC, (float), { std::bit_cast<float>(0x3C03126Fu) }); // 1.2f / CBoat::WAKE_LIFETIME = 0.008f (the exe's CRT static initializer at 0x8540B0)

NOTSA_GLOBAL(nWakeSkipCounters, 0xC279A4, (int16[4]), {});
NOTSA_GLOBAL(nWakeSkipCounterVertex, 0xC279AC, (int16[4]), {});

void CBoat::InjectHooks() {
    RH_ScopedVirtualClass(CBoat, 0x8721a0, 66);
    RH_ScopedCategory("Vehicle");

    RH_ScopedInstall(Constructor, 0x6F2940);
    RH_ScopedNamedInstall(Destructor, "DestructorBody", 0x6F00F0);

    RH_ScopedVMTInstall(SetModelIndex, 0x6F1140);
    RH_ScopedVMTInstall(ProcessControl, 0x6F1770);
    RH_ScopedVMTInstall(Teleport, 0x6F20E0);
    RH_ScopedVMTInstall(PreRender, 0x6F1180);
    RH_ScopedVMTInstall(IsComponentPresent, 0x6F0200);
    RH_ScopedVMTInstall(Render, 0x6F0210);
    RH_ScopedVMTInstall(ProcessControlInputs, 0x6F0A10);
    RH_ScopedVMTInstall(GetComponentWorldPosition, 0x6F01D0);
    RH_ScopedVMTInstall(ProcessOpenDoor, 0x6F0190);
    RH_ScopedVMTInstall(BlowUpCar, 0x6F21B0);

    RH_ScopedInstall(PruneWakeTrail, 0x6F0E20);
    RH_ScopedInstall(AddWakePoint, 0x6F2550);
    RH_ScopedInstall(SetupModelNodes, 0x6F01A0);
    RH_ScopedInstall(DebugCode, 0x6F0D00);
    RH_ScopedInstall(ModifyHandlingValue, 0x6F0DE0);
    RH_ScopedInstall(DisplayHandlingData, 0x6F0D90);
    RH_ScopedInstall(FillBoatList, 0x6F2710);
    RH_ScopedInstall(IsSectorAffectedByWake, 0x6F0E80);
    RH_ScopedInstall(IsVertexAffectedByWake, 0x6F0F50);
    RH_ScopedInstall(CheckForSkippingCalculations, 0x6F10C0);
    RH_ScopedGlobalInstall(GetBoatAtomicObjectCB, 0x6F00D0);

    RH_ScopedVMTDestructorInstall(0x6F1120);
}

// 0x6F2940
CBoat::CBoat(int32 modelIndex, eVehicleCreatedBy createdBy) : CVehicle(createdBy) {
    CVehicleModelInfo* mi = CModelInfo::GetModelInfo(modelIndex)->AsVehicleModelInfoPtr();

    m_BoatDoor = {};

    m_nVehicleType = VEHICLE_TYPE_BOAT;
    m_nVehicleSubType = VEHICLE_TYPE_BOAT;

    m_PadNum = 0;
    m_Scan = 0.0f;

    m_PropellerAngle = 0.0f;

    m_OldMoveSpeed.Reset();
    m_OldTurnSpeed.Reset();

    m_NextTalkTimer = CTimer::GetTimeInMS();

    m_EngineSpeed   = 0.0f;
    CVehicle::SetModelIndex(modelIndex);
    SetupModelNodes();

    m_pHandlingData = gHandlingDataMgr.GetVehiclePointer(mi->m_nHandlingId);
    m_nHandlingFlagsIntValue = m_pHandlingData->m_nHandlingFlags;
    m_pFlyingHandlingData = gHandlingDataMgr.GetFlyingPointer(static_cast<uint8>(mi->m_nHandlingId));
    m_BoatHandling = gHandlingDataMgr.GetBoatPointer(static_cast<uint8>(mi->m_nHandlingId));

    mi->ChooseVehicleColour(m_nPrimaryColor, m_nSecondaryColor, m_nTertiaryColor, m_nQuaternaryColor, 1);

    m_fMass = m_pHandlingData->m_fMass;
    m_fTurnMass = m_pHandlingData->m_fTurnMass * 0.5F;
    m_vecCentreOfMass = m_pHandlingData->m_vecCentreOfMass;
    m_fElasticity = 0.1F;
    m_fBuoyancyConstant = m_pHandlingData->m_fBuoyancyConstant;

    m_fAirResistance = GetDefaultAirResistance();

    physicalFlags.bTouchingWater = true;
    physicalFlags.bSubmergedInWater = true;
    m_nBoatFlags.bLockedToXY = true;
    m_nBoatFlags.bBoatEngineInWater = true;
    m_nBoatFlags.bBoatInWater = true;

    m_fSteerAngle = 0.0f;
    m_GasPedal = 0.0f;
    m_BrakePedal = 0.0f;
    m_fRawSteerAngle = 0.0f;
    m_CurrentField = 0;
    m_PrevVolume = 7.0F;
    m_TimeOfLastParticle = 0;

    m_LockedHeading = BOAT_HEADING_NOT_LOCKED;
    m_BlowUpTimer = 0.0f;
    m_EntityThatSetUsOnFire = nullptr;
    m_NumWakeCoords = 0;
    rng::fill(m_WakePtCounters, 0.0f);

    m_nAmmoInClip = 20;
    if (m_nModelIndex == MODEL_MARQUIS) {
        m_BoatDoor.Init(PI / 10.0F, -PI / 10.0F, DOOR_AXIS_NEG_Y, DOOR_AXIS_Z, DOOR_EXTRA_NONE); // 0x6F2B8B: axis byte (+0x5EA) = 2 (Z) for both branches
    } else {
        m_BoatDoor.Init(TWO_PI / 10.0F, -TWO_PI / 10.0F, DOOR_AXIS_NEG_X, DOOR_AXIS_Z, DOOR_EXTRA_NONE);
    }

    m_vehicleAudio.Initialise(this);
    rng::fill(m_fxSysProp, nullptr);
}

// 0x6F00F0
CBoat::~CBoat() {
    FxSystem_c::SafeKillAndClear(m_pFireParticle);
    for (auto& fx : m_fxSysProp) {
        FxSystem_c::SafeKillAndClear(fx);
    }
    m_vehicleAudio.Terminate();
}

// 0x6F01A0
void CBoat::SetupModelNodes() {
    rng::fill(m_BoatNodes, nullptr);
    CClumpModelInfo::FillFrameArray(GetRpClump(), m_BoatNodes.data());
}

// debug function
// unused
// 0x6F0D00
void CBoat::DebugCode() {
    if (FindPlayerVehicle() != this) {
        return;
    }

    if (CPad::GetPad(m_PadNum)->NewState.Start) {
        return;
    }

    if (CPad::GetPad()->IsDPadLeftPressed()) {
        return;
    }

    auto uiHandlingId = CModelInfo::GetModelInfo(m_nModelIndex)->AsVehicleModelInfoPtr()->m_nHandlingId;
    m_pHandlingData = &gHandlingDataMgr.m_aVehicleHandling[uiHandlingId];
    SetupModelNodes();
}

// debug function
// unused
// 0x6F0D90
void CBoat::DisplayHandlingData() {
    char cBuffer[64]{};
    // int32 y, x = 1; // unused

    std::format_to(cBuffer, "Thrust {:3.2f}", m_pHandlingData->m_transmissionData.m_EngineAcceleration * m_pHandlingData->m_fMass);

    std::format_to(cBuffer, "Rudder Angle  {:3.2f}", m_pHandlingData->m_fSteeringLock);
}

// debug function
// unused
// 0x6F0DE0
void CBoat::ModifyHandlingValue(const bool& plus) {
    float fSign;
    int32 nSign = 1;

    fSign = plus ? float(nSign) : float(-nSign);

    switch (m_CurrentField) {
    case 4: {
        m_pHandlingData->m_fSteeringLock += fSign;
        break;
    }
    }
}

// 0x6F0E20
void CBoat::PruneWakeTrail() {
    // 0x6F0E20 (oracle-proven): the tests are `!(lifetime > 0)` / `!(lifetime > step)` (NaN stops / zeroes), and the count is only stored when the scan stops early (all 32 alive: untouched)
    for (uint16 i = 0; i < (uint16)std::size(m_WakePtCounters); i++) {
        float& lifetime = m_WakePtCounters[i];
        if (!(lifetime > 0.0F)) {
            m_NumWakeCoords = i;
            return;
        }
        if (!(lifetime > CTimer::GetTimeStep())) {
            lifetime        = 0.0F;
            m_NumWakeCoords = i;
            return;
        }
        lifetime -= CTimer::GetTimeStep();
    }
}

// 0x6F2550
void CBoat::AddWakePoint(CVector pos) {
    const auto ucIntensity = NOTSA_FTOL(uint8, m_vecMoveSpeed.Magnitude() * 100.0F);

    // No wake points existing, early out
    if (m_WakePtCounters[0] <= 0.0F) {
        m_WakeCoords[0].Set(pos.x, pos.y);
        m_WakeBoatSpeed[0] = ucIntensity;
        m_WakePtCounters[0] = WAKE_LIFETIME;
        m_NumWakeCoords = 1;
        return;
    }

    // Too close to last wake point
    if (!(sq(MIN_WAKE_INTERVAL) < DistanceBetweenPointsSquared2D(m_WakeCoords[0], GetPosition()))) { // 0x6F260F: `4 < dist` (a NaN distance returns)
        return;
    }

    // Determine max wake points based on entity status
    uint16 uiMaxWakePoints = 31;
    if (GetStatus() != STATUS_PLAYER) {
        if (GetCreatedBy() == eVehicleCreatedBy::MISSION_VEHICLE) {
            uiMaxWakePoints = 20;
        } else {
            uiMaxWakePoints = 15;
        }
    }

    // Get current water points count
    const uint16 uiCurWaterPoints = std::min(m_NumWakeCoords, uiMaxWakePoints);

    // Shift wake points if buffer has data
    if (uiCurWaterPoints > 0) {
        for (auto i = uiCurWaterPoints; i > 0; --i) {
            m_WakeCoords[i] = m_WakeCoords[i - 1];
            m_WakeBoatSpeed[i] = m_WakeBoatSpeed[i - 1];
            m_WakePtCounters[i] = m_WakePtCounters[i - 1];
        }
    }

    // Add new wake point
    m_WakeCoords[0].Set(pos.x, pos.y);
    m_WakePtCounters[0] = WAKE_LIFETIME;
    m_WakeBoatSpeed[0] = ucIntensity;

    // Increment counter if not at absolute max capacity
    if (m_NumWakeCoords < 32) { // todo: magic number
        ++m_NumWakeCoords;
    }
}

// NOTSA: Code from `CWaterLevel::RenderBoatWakes`, but makes more sense here...
void CBoat::RenderWakePoints() {
    if (m_NumWakeCoords <= 1) { // From 0x6EDAF7
        return;
    }

    // 0x6EDA1B
    const auto GetWidth = [
        &,
        maxWidth = [&] {
            const auto maxWidth = GetColModel()->GetBoundingBox().m_vecMax.x * 0.65f;
            return m_nModelIndex == MODEL_SKIMMER
                ? maxWidth * 0.4f
                : maxWidth;
        }()
    ](auto ptIdx) {
        // exe 0x6EDB9A: speed * 0.04f (0x858CEC), not speed / 25
        const auto t = (CBoat::WAKE_LIFETIME - m_WakePtCounters[ptIdx]) * (((float)m_WakeBoatSpeed[ptIdx] * 0.04f + 0.5f) / CBoat::WAKE_LIFETIME);
        return maxWidth + maxWidth * t;
    };

    // 0x6EDC6B
    const auto GetAlpha = [
        &,
        boatToCamDist2D = (TheCamera.GetPosition() - GetPosition()).Magnitude2D()
    ](auto ptIdx) {
        auto alpha = (1.f - (float)ptIdx / (float)m_NumWakeCoords) * 160.f;
        if (ptIdx < 3) {
            // Pirulax: Not really noticeable, but I think this is how it was supposed to be.
            //          otherwise they wouldn't be calculating it for the 0th point... (would just use 0 instead)
            // exe 0x6EDC71: (alpha * idx) * 0.33333334f (0x859040), not alpha * (idx / 3)
#ifdef FIX_BUGS
            alpha = alpha * (float)(ptIdx + 1) * 0.33333334f;
#else
            alpha = alpha * (float)ptIdx * 0.33333334f;
#endif
        }
        alpha *= (float)m_WakeBoatSpeed[ptIdx] * 0.01f + 0.15f; // exe 0x6EDC7D: * 0.01f, not / 100
        if (boatToCamDist2D > 50.f) { // MAX_WAKE_LENGTH ?
            alpha *= (80.f - boatToCamDist2D) * 0.033333335f; // exe 0x6EDCA6: * 0x858F10 (float 1/30), not / 30
        }
        return alpha;
    };

    auto prevWidth = GetWidth(0);
    auto prevAlpha = GetAlpha(0); // It actually comes out to be 0 for the 0th point... bug?
    auto prevDirToPrev = CVector2D{ GetForward() }; // Direction from the point before the previous to it
    for (auto wakePtIdx = 1; wakePtIdx < m_NumWakeCoords; wakePtIdx++) {
        const auto& currPos = m_WakeCoords[wakePtIdx];
        const auto& prevPos = m_WakeCoords[wakePtIdx - 1];

        auto currToPrevDir = prevPos - currPos;
        const auto distToPrevSq = currToPrevDir.SquaredMagnitude();
        // exe 0x6EDB46-0x6EDB84: only for distSq > 9 (strict, NaN skips): 1 / len, then both components multiplied by it
        // (not divided by len), and the segment is dropped when len > 13 (tested on the sqrt, not on distSq <= 169; NaN still draws)
        bool drawSegment = true;
        if (distToPrevSq > sq(3.f)) {
            const auto len    = std::sqrt(distToPrevSq);
            const auto invLen = 1.0f / len;
            currToPrevDir.x *= invLen;
            currToPrevDir.y *= invLen;
            drawSegment = !(len > 13.f);
        }

        const auto currAlpha = GetAlpha(wakePtIdx);
        const auto currWidth = GetWidth(wakePtIdx);

        if (drawSegment) {
            const auto GetCorners = [](auto& posOnDir, auto& dirToLieOn, float width) {
                const auto offset = dirToLieOn.GetPerpRight() * width;
                return std::make_pair(posOnDir - offset, posOnDir + offset);
            };

            const auto [prevA, prevB] = GetCorners(prevPos, prevDirToPrev, prevWidth);
            const auto [currB, currA] = GetCorners(currPos, currToPrevDir, currWidth); // yes, order is BA

            CWaterLevel::RenderWakeSegment(
                prevA, prevB, currA, currB, -0.03f, currWidth, prevAlpha, currAlpha, -0.03f
            );
        }

        prevWidth = currWidth;
        prevAlpha = currAlpha;
        prevDirToPrev = currToPrevDir;
    }
}

// NOTSA: Moved from 0x6ED9A0, because it just *makes sense*
void CBoat::RenderAllWakePointBoats() {
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER, RWRSTATE(CWaterLevel::waterwakeRaster)); // exe 0x6ED9A9: the raster global (0xC228B8) itself, not texWaterwake->raster

    FillBoatList();

    for (const auto boat : apFrameWakeGeneratingBoats) {
        if (!boat) {
            break;
        }
        boat->RenderWakePoints();
    }

    RenderBuffer::RenderStuffInBuffer();
}

// 0x6F0E80
bool CBoat::IsSectorAffectedByWake(CVector2D centreCoords, float semiSize, CBoat** ppBoats) {
    if (!apFrameWakeGeneratingBoats[0]) {
        return false;
    }

    // 0x6F0E80 (oracle-proven): a NULL boat ends the scan (it is not skipped), the distance tests are `|d| < dist` (NaN fails), `ppBoats` is filled at 0, 1, 1, ...
    bool bWakeFound = false;
    for (auto* boat : apFrameWakeGeneratingBoats) {
        if (!boat) {
            break;
        }

        for (int32 iTrail = 0; iTrail < (int32)boat->m_NumWakeCoords; ++iTrail) {
            auto fDist = (WAKE_LIFETIME - boat->m_WakePtCounters[iTrail]) * fShapeTime + static_cast<float>(iTrail) * fShapeLength + semiSize;
            if (!(std::fabs(boat->m_WakeCoords[iTrail].x - centreCoords.x) < fDist) || !(std::fabs(boat->m_WakeCoords[iTrail].y - centreCoords.y) < fDist)) {
                continue;
            }

            ppBoats[bWakeFound] = boat;
            bWakeFound = true;
            break;
        }
    }

    return bWakeFound;
}

// 0x6F0F50
float CBoat::IsVertexAffectedByWake(CVector coords, CBoat* boat, int16 wakeQuadrant, bool forceCheck) {
    if (forceCheck) {
        nWakeSkipCounters[wakeQuadrant] = 0;
        nWakeSkipCounterVertex[wakeQuadrant] = 8;
    } else if (nWakeSkipCounters[wakeQuadrant] > 0) {
        return 0.0F;
    }

    if (!boat->m_NumWakeCoords) {
        return 0.0F;
    }

    // 0x6F0F50 (oracle-proven): the squared radius is a plain product (not powf), everything stays on the x87 stack (=> `double`: a huge coordinate squares past FLT_MAX),
    // the contribution is clamped with a compare-and-select (NaN passes)
    for (uint16 iTrail = 0; iTrail < boat->m_NumWakeCoords; ++iTrail) {
        const x87d fWakeRadius = ((x87d)WAKE_LIFETIME - (x87d)boat->m_WakePtCounters[iTrail]) * (x87d)fShapeTime + (x87d)iTrail * (x87d)fShapeLength;
        const x87d fWakeDistSquared = fWakeRadius * fWakeRadius;
        const x87d fDX = (x87d)boat->m_WakeCoords[iTrail].x - (x87d)coords.x, fDY = (x87d)boat->m_WakeCoords[iTrail].y - (x87d)coords.y;
        const x87d fTrailDistSquared = fDY * fDY + fDX * fDX;
        if (fTrailDistSquared < fWakeDistSquared) {
            nWakeSkipCounterVertex[wakeQuadrant] = 0;
            x87d fContrib = std::sqrt(fTrailDistSquared / fWakeDistSquared) * (x87d)fRangeMult + ((x87d)WAKE_LIFETIME - (x87d)boat->m_WakePtCounters[iTrail]) * (x87d)fTimeMult;
            if (1.0 < fContrib) {
                fContrib = (x87d)1.0;
            }
            return (float)((x87d)1.0 - fContrib);
        }

        const x87d fDistDiff = fTrailDistSquared - fWakeDistSquared;
        if (fDistDiff > 20.0) {
            if (nWakeSkipCounterVertex[wakeQuadrant] > 3) {
                nWakeSkipCounterVertex[wakeQuadrant] = 3;
            }
        } else if (fDistDiff > 10.0) {
            if (nWakeSkipCounterVertex[wakeQuadrant] > 2) {
                nWakeSkipCounterVertex[wakeQuadrant] = 2;
            }
        }
    }

    return 0.0F;
}

// 0x6F10C0
void CBoat::CheckForSkippingCalculations() {
    // 0x6F10C0 (oracle-proven): vertex counter outside (0, 8): the skip counter counts down; inside: skip = max(vertex counter, skip - 1)
    for (size_t ind = 0; ind < 4; ++ind) {
        const int16 vtx  = nWakeSkipCounterVertex[ind];
        const int16 skip = nWakeSkipCounters[ind];
        if (vtx <= 0 || vtx >= 8) {
            if (skip > 0) {
                nWakeSkipCounters[ind] = skip - 1;
            }
        } else {
            nWakeSkipCounters[ind] = std::max<int16>(vtx, (int16)(skip - 1));
        }
        nWakeSkipCounterVertex[ind] = 8;
    }
}

// 0x6F2710
void CBoat::FillBoatList() {
    apFrameWakeGeneratingBoats.fill(nullptr);

    const auto& vecCamPos = TheCamera.GetPosition();
    // 0x6F2736: only the XY of the camera forward is normalised (len = sqrt(x*x + y*y), skipped if len <= 0); z does not take part
    CVector2D vecCamDir = TheCamera.m_mCameraMatrix.GetForward();
    {
        const auto fLen = std::sqrt(vecCamDir.x * vecCamDir.x + vecCamDir.y * vecCamDir.y);
        if (fLen > 0.0F) {
            const auto fInv = 1.0F / fLen;
            vecCamDir.x *= fInv;
            vecCamDir.y *= fInv;
        }
    }

    auto iCurBoat = 0u;
    for (auto& vehicle : NOTSA_EXE_OR(GetVehiclePool()->GetAllValidReverse(), GetVehiclePool()->GetAllValid())) {
        if (!vehicle.IsBoat()) {
            continue;
        }

        auto boat = vehicle.AsBoat();
        if (!boat->m_NumWakeCoords) {
            continue;
        }

        const auto& vecBoatPos = boat->GetPosition();
        CVector2D vecBoatCamOffset = vecBoatPos - vecCamPos;
        const auto fCamDot = vecBoatCamOffset.y * vecCamDir.y + vecBoatCamOffset.x * vecCamDir.x; // 0x6F2817: y term first

        if (fCamDot > 100.0F || fCamDot < -15.0F) {
            continue;
        }

        // 0x6F2850: squared distance compared against 6400.0f (not sqrt'ed)
        const auto fDistFromCam = vecBoatCamOffset.y * vecBoatCamOffset.y + vecBoatCamOffset.x * vecBoatCamOffset.x;
        if (fDistFromCam > 6400.0F) {
            continue;
        }

        // Early out, the list isn't full yet
        if (iCurBoat < std::size(apFrameWakeGeneratingBoats)) {
            apFrameWakeGeneratingBoats[iCurBoat] = boat;
            ++iCurBoat;
            continue;
        }

        // Insert the new boat into list, based on dist from camera
        auto iNewInd = -1;
        auto fMinDist = 999999.875F; // 0x6F2892: 0x497423fe; squared distances (0x6F28CE)
        for (int32 iCheckedInd = 0; iCheckedInd < NUM_WAKE_GEN_BOATS; ++iCheckedInd) {
            auto checkedBoat = apFrameWakeGeneratingBoats[iCheckedInd];
            const auto& vecCheckedPos = checkedBoat->GetPosition();
            const auto fCheckedDY = vecCheckedPos.y - vecCamPos.y;
            const auto fCheckedDX = vecCheckedPos.x - vecCamPos.x;
            const auto fCheckedDistFromCam = fCheckedDY * fCheckedDY + fCheckedDX * fCheckedDX;
            if (fCheckedDistFromCam < fMinDist) {
                fMinDist = fCheckedDistFromCam;
                iNewInd = iCheckedInd;
            }
        }

        if (iNewInd != -1 && (fDistFromCam < fMinDist || boat->GetStatus() == STATUS_PLAYER)) {
            apFrameWakeGeneratingBoats[iNewInd] = boat;
        }
    }
}

// 0x6F1140
void CBoat::SetModelIndex(uint32 index) {
    CVehicle::SetModelIndex(index);
    rng::fill(m_BoatNodes, nullptr);
    CClumpModelInfo::FillFrameArray(GetRpClump(), m_BoatNodes.data());
}

// 0x6F1770
void CBoat::ProcessControl() {
    BUOY28("bt.in", "model,posx,posy,posz,mvx,mvy,mvz,tsx,tsy,tsz,touchW,submerged,inWater,engInWater,lockedXY,buoyConst", (float)m_nModelIndex, GetPosition().x, GetPosition().y, GetPosition().z, m_vecMoveSpeed.x, m_vecMoveSpeed.y, m_vecMoveSpeed.z, m_vecTurnSpeed.x, m_vecTurnSpeed.y, m_vecTurnSpeed.z, physicalFlags.bTouchingWater ? 1.f : 0.f, physicalFlags.bSubmergedInWater ? 1.f : 0.f, m_nBoatFlags.bBoatInWater ? 1.f : 0.f, m_nBoatFlags.bBoatEngineInWater ? 1.f : 0.f, m_nBoatFlags.bLockedToXY ? 1.f : 0.f, m_fBuoyancyConstant);
    m_vehicleAudio.Service();
    PruneWakeTrail();
    CVehicle::ProcessDelayedExplosion();

    // 0x6F17A4: the exe multiplies by the folded constants 0.0064f (0x871248) and 8e-6f (0x871244), no division / double multiply
    auto fMassCheck = m_fMass * 0.0064F;
    if (physicalFlags.bRenderScorched && fMassCheck < m_fBuoyancyConstant) {
        m_fBuoyancyConstant -= m_fMass * 8.0e-6F;
    }

    auto wanted = FindPlayerWanted();
    if (wanted->GetWantedLevel() > eWantedLevel::WANTED_CLEAN && m_nModelIndex == MODEL_PREDATOR) {
        auto vehicle = FindPlayerVehicle();
        if (vehicle && vehicle->GetVehicleAppearance() == eVehicleAppearance::VEHICLE_APPEARANCE_BOAT) {
            auto iCarMission = m_autoPilot.m_nCarMission;
            if (iCarMission == eCarMission::MISSION_BOAT_ATTACKPLAYER
                || (iCarMission >= eCarMission::MISSION_RAMPLAYER_FARAWAY
                    && iCarMission <= eCarMission::MISSION_BLOCKPLAYER_CLOSE)) {
                if (CTimer::GetTimeInMS() > m_NextTalkTimer) {
                    m_NextTalkTimer = CGeneral::GetRandomNumber() % 4'096 + CTimer::GetTimeInMS() + 4'500;
                }
            }
        }
    }

    CVehicle::UpdateClumpAlpha();
    CVehicle::ProcessCarAlarm();

    switch (GetStatus()) {
    case eEntityStatus::STATUS_PLAYER:
        m_nBoatFlags.bLockedToXY = false;
        m_LockedHeading = BOAT_HEADING_NOT_LOCKED;
        if (m_pDriver) {
            ProcessControlInputs(m_pDriver->m_nPedType);
        }

        if (m_nModelIndex == MODEL_PREDATOR) {
            CVehicle::DoFixedMachineGuns();
        }

        CVehicle::DoDriveByShootings();
        break;
    case eEntityStatus::STATUS_SIMPLE:
        m_nBoatFlags.bLockedToXY = false;
        m_LockedHeading = BOAT_HEADING_NOT_LOCKED;
        CCarAI::UpdateCarAI(this);
        CPhysical::ProcessControl();
        physicalFlags.bSubmergedInWater = true;
        m_nBoatFlags.bBoatInWater = true;
        m_nBoatFlags.bBoatEngineInWater = true;
        return;
    case eEntityStatus::STATUS_PHYSICS:
        m_nBoatFlags.bLockedToXY = false;
        m_LockedHeading = BOAT_HEADING_NOT_LOCKED;
        CCarAI::UpdateCarAI(this);
        CCarCtrl::SteerAICarWithPhysics(this);
        break;
    case eEntityStatus::STATUS_ABANDONED:
    case eEntityStatus::STATUS_WRECKED:
        vehicleFlags.bIsHandbrakeOn = false; //?
        physicalFlags.bSubmergedInWater = true;
        m_nBoatFlags.bBoatInWater = true;
        m_nBoatFlags.bBoatEngineInWater = true;

        m_fSteerAngle = 0.0F;
        m_BrakePedal = 0.5F;
        m_GasPedal = 0.0F;

        auto fDist = (GetPosition() - FindPlayerCentreOfWorld_NoSniperShift(0)).Magnitude();
        if (fDist > SECOND_LOD_DISTANCE) {
            ResetMoveSpeed();
            ResetTurnSpeed();
            return;
        }
        break;
    }

    if (GetStatus() == STATUS_PLAYER || GetStatus() == STATUS_REMOTE_CONTROLLED || GetStatus() == STATUS_PHYSICS) {
        auto fSTDPropSpeed = 0.0F;
        auto fROCPropSpeed = CPlane::PLANE_ROC_PROP_SPEED;
        if (m_nModelIndex == MODEL_SKIMMER) {
            fSTDPropSpeed = CPlane::PLANE_STD_PROP_SPEED;
        } else if (m_GasPedal != 0.0F) {
            fROCPropSpeed *= 5.0F;
        }

        if (m_GasPedal == 0.0F) {
            m_EngineSpeed += (fSTDPropSpeed - m_EngineSpeed) * CTimer::GetTimeStep() * fROCPropSpeed;
        } else if (m_GasPedal < 0.0F) {
            fSTDPropSpeed = (CPlane::PLANE_STD_PROP_SPEED - 0.05F) * m_GasPedal + CPlane::PLANE_STD_PROP_SPEED;
            m_EngineSpeed += (fSTDPropSpeed - m_EngineSpeed) * CTimer::GetTimeStep() * fROCPropSpeed;
        } else {
            fSTDPropSpeed = (CPlane::PLANE_MAX_PROP_SPEED - CPlane::PLANE_STD_PROP_SPEED) * m_GasPedal + CPlane::PLANE_STD_PROP_SPEED;
            m_EngineSpeed += (fSTDPropSpeed - m_EngineSpeed) * CTimer::GetTimeStep() * fROCPropSpeed;
        }
    } else if (m_EngineSpeed > 0.0F) {
        m_EngineSpeed *= 0.95F;
    }

    auto fDamagePower = m_fDamageIntensity * m_pHandlingData->m_fCollisionDamageMultiplier;
    if (fDamagePower > 25.0F && GetStatus() != STATUS_WRECKED && m_fHealth >= 250.0F) {
        auto fSavedHealth = m_fHealth;
        if (GetStatus() == STATUS_PLAYER && CStats::GetPercentageProgress() >= 100.0F) {
            fDamagePower *= 0.5F;
        }

        auto fGivenDamage = fDamagePower;
        if (this == FindPlayerVehicle()->AsBoat()) {
            fGivenDamage -= 25.0F;
            fGivenDamage *= vehicleFlags.bTakeLessDamage ? ExeRecip(6.0f) : 0.5f; // 0x6F1BDB: *0x85F0A0 (1/6f), not a division
        } else {
            if (fGivenDamage > 60.0F && m_pDriver) {
                m_pDriver->Say(CTX_GLOBAL_CRASH_GENERIC);
            }

            fGivenDamage -= 25.0F;
            fGivenDamage *= vehicleFlags.bTakeLessDamage ? ExeRecip(12.0f) : 0.25f; // 0x6F1C26: *0x85F0FC (1/12f), not a division
        }

        m_fHealth -= fGivenDamage;
        if (m_fHealth <= 0.0F && fSavedHealth > 0.0F) {
            m_fHealth = 1.0F;
            m_EntityThatSetUsOnFire = m_pDamageEntity;
        }
    }

    if (m_fHealth > 460.0F || GetStatus() == STATUS_WRECKED) {
        m_BlowUpTimer = 0.0F;
        FxSystem_c::SafeKillAndClear(m_pFireParticle);
    } else {
        auto vecDist = GetPosition() - TheCamera.GetPosition();
        if (std::fabs(vecDist.x) < 200.0F && fabs(vecDist.y) < 200.0F) {
            CVector vecFirePos(-1.5F, -0.5F, 1.2F);
            if (m_nModelIndex == MODEL_SPEEDER) {
                vecFirePos.Set(0.4F, -2.4F, 0.8F);
            } else if (m_nModelIndex == MODEL_REEFER) {
                vecFirePos.Set(2.0F, -1.0F, 0.5F);
            }
            vecFirePos.z += 1.0F; // 0x6F1DF4: the exe raises the fire by 1.0 after picking the per-model offset

            if (m_fHealth < 250.0F) {
                auto modellingMat = GetModellingMatrix();
                if (!m_pFireParticle && modellingMat) {
                    m_pFireParticle = g_fxMan.CreateFxSystem("fire_car", vecFirePos, modellingMat, false);
                    if (m_pFireParticle) {
                        m_pFireParticle->Play();
                        CEventVehicleOnFire vehOnFireEvent(this);
                        GetEventGlobalGroup()->Add(&vehOnFireEvent, false);
                    }
                }

                m_BlowUpTimer += std::floor(CTimer::GetTimeStepInMS()); // 0x6F1E88: ftol(ts * 0.02f * 1000.f) added as an integer
                if (m_BlowUpTimer > 5000.0F) {
                    BlowUpCar(m_EntityThatSetUsOnFire, false);
                }
            }
        }
    }

    auto bPostCollision = m_fDamageIntensity > 0.0F && m_vecLastCollisionImpactVelocity.z > 0.1F;
    const auto bHitWall = GetHasHitWall(); // 0x6F1EF9: read BEFORE CPhysical::ProcessControl (which rewrites the flag)
    BUOY28("bt.pre", "mvx,mvy,mvz,tsx,tsy,tsz,hitWall,postCol", m_vecMoveSpeed.x, m_vecMoveSpeed.y, m_vecMoveSpeed.z, m_vecTurnSpeed.x, m_vecTurnSpeed.y, m_vecTurnSpeed.z, bHitWall ? 1.f : 0.f, bPostCollision ? 1.f : 0.f);
    BOAT120("CBoat::ProcessControl.beforeCPhysical", "gas,steer,status,hitWall,postCol,dmgIntensity", m_GasPedal, m_fSteerAngle, (float)GetStatus(), bHitWall ? 1.f : 0.f, bPostCollision ? 1.f : 0.f, m_fDamageIntensity);
    CPhysical::ProcessControl();
    BOAT120("CBoat::ProcessControl.afterCPhysical", "");
    ProcessBoatControl(m_BoatHandling, &m_PrevVolume, bHitWall, bPostCollision);
    BOAT120("CBoat::ProcessControl.afterProcessBoatControl", "");
    BUOY28("bt.post", "posx,posy,posz,mvx,mvy,mvz,tsx,tsy,tsz,inWater,submerged", GetPosition().x, GetPosition().y, GetPosition().z, m_vecMoveSpeed.x, m_vecMoveSpeed.y, m_vecMoveSpeed.z, m_vecTurnSpeed.x, m_vecTurnSpeed.y, m_vecTurnSpeed.z, m_nBoatFlags.bBoatInWater ? 1.f : 0.f, physicalFlags.bSubmergedInWater ? 1.f : 0.f);

    if (m_nModelIndex == MODEL_SKIMMER) { // 0x6F1F5B: the cheat test is only reached for non-skimmers
        // 0x6F1F8F: the speed test compares against the DOUBLE 0.05 (0x859068)
        if (m_EngineSpeed > CPlane::PLANE_MIN_PROP_SPEED || (x87d)m_vecMoveSpeed.SquaredMagnitude() > (x87d)0.05) {
            FlyingControl(FLIGHT_MODEL_PLANE, BOAT_HEADING_NOT_LOCKED, BOAT_HEADING_NOT_LOCKED, BOAT_HEADING_NOT_LOCKED, BOAT_HEADING_NOT_LOCKED);
        }
    } else if (CCheat::IsActive(CHEAT_BOATS_FLY)) {
        FlyingControl(FLIGHT_MODEL_BOAT, BOAT_HEADING_NOT_LOCKED, BOAT_HEADING_NOT_LOCKED, BOAT_HEADING_NOT_LOCKED, BOAT_HEADING_NOT_LOCKED);
    }

    if (m_nBoatFlags.bLockedToXY) {
        m_vecMoveSpeed.x = 0.0F;
        m_vecMoveSpeed.y = 0.0F;

        auto bNoAnchorAngle = m_LockedHeading == BOAT_HEADING_NOT_LOCKED;
        if (bNoAnchorAngle) {
            m_LockedHeading = GetHeading();
        } else {
            CVector vecPos = GetMatrix().GetPosition();
            GetMatrix().RotateZ(m_LockedHeading - GetHeading());
            GetMatrix().SetTranslateOnly(vecPos);
        }
    }
}

// 0x6F20E0
void CBoat::Teleport(CVector newCoors, bool clearOrientation) {
    CWorld::Remove(this);
    SetPosn(newCoors);
    if (clearOrientation) {
        SetOrientation(CVector{ 0.0f });
    }

    ResetMoveSpeed();
    ResetTurnSpeed();
    CWorld::Add(this);
}

// 0x6F1180
void CBoat::PreRender() {
    CVehicle::PreRender();

    m_fContactSurfaceBrightness = 0.5F;
    auto fUsedAngle = -m_fSteerAngle;
    SetComponentRotation(m_BoatNodes[BOAT_RUDDER],         AXIS_Z, fUsedAngle, true);
    SetComponentRotation(m_BoatNodes[BOAT_REARFLAP_LEFT],  AXIS_Z, fUsedAngle, true);
    SetComponentRotation(m_BoatNodes[BOAT_REARFLAP_RIGHT], AXIS_Z, fUsedAngle, true);

    auto fPropSpeed = std::min(1.0F, m_EngineSpeed * (32.0F / TWO_PI));
    auto ucTransparency = NOTSA_FTOL(RwUInt8, (1.0F - fPropSpeed) * 255.0F);

    m_PropellerAngle += m_EngineSpeed * CTimer::GetTimeStep();
    while (m_PropellerAngle > TWO_PI) {
        m_PropellerAngle -= TWO_PI;
    }

    ProcessBoatNodeRendering(BOAT_STATIC_PROP,   m_PropellerAngle * +2, ucTransparency);
    ProcessBoatNodeRendering(BOAT_STATIC_PROP_2, m_PropellerAngle * -2, ucTransparency);

    ucTransparency = (ucTransparency >= 150 ? 0 : 150 - ucTransparency);
    ProcessBoatNodeRendering(BOAT_MOVING_PROP,   -m_PropellerAngle, ucTransparency);
    ProcessBoatNodeRendering(BOAT_MOVING_PROP_2, +m_PropellerAngle, ucTransparency);

    if (m_nModelIndex == MODEL_MARQUIS) {
        auto pFlap = m_BoatNodes[BOAT_FLAP_LEFT];
        if (pFlap) {
            auto tempMat = CMatrix();
            tempMat.Attach(RwFrameGetMatrix(pFlap), false);
            // 0x6F13CC-0x6F13E8: a COPY of the flap position (stack [esp+0x2c..0x34]); `SetRotate` (0x59B120) zeroes tempMat's position, the port aliased it (so `+= posCopy` added 0)
            const CVector posCopy = tempMat.GetPosition();
            auto vecTransformed = GetMatrix().TransformVector(posCopy);

            m_BoatDoor.Process(this, m_OldMoveSpeed, m_OldTurnSpeed, vecTransformed);
            CVector vecAxis{}; // 0x6F13F2-0x6F1402: the exe zeroes all 3 components, only the door's axis is overwritten (CVector has no default initialiser)
            vecAxis[m_BoatDoor.GetAxes()] = m_BoatDoor.m_angle;

            tempMat.SetRotate(vecAxis.x, vecAxis.y, vecAxis.z);
            tempMat.GetPosition() += posCopy;
            tempMat.UpdateRW();
        }
    }

    if (m_nModelIndex == MODEL_PREDATOR
        || m_nModelIndex == MODEL_REEFER
        || m_nModelIndex == MODEL_TROPIC) {
        auto moving = m_BoatNodes[BOAT_MOVING];
        if (moving) {
            SetComponentRotation(moving, AXIS_Z, m_Scan, true);
            if (CCheat::IsActive(CHEAT_INVISIBLE_CAR)) {
                auto firstObj = reinterpret_cast<RpAtomic*>(GetFirstObject(moving));
                RpAtomicRenderMacro(firstObj);
            }
        }
        m_Scan += CTimer::GetTimeStepInSeconds();
    }

    m_OldMoveSpeed = m_vecMoveSpeed + m_vecFrictionMoveSpeed;
    m_OldTurnSpeed = m_vecTurnSpeed + m_vecFrictionTurnSpeed;
    auto fSpeed = m_vecMoveSpeed.Magnitude();

    int32 iCounter = 0;
    for (const auto node : { BOAT_STATIC_PROP, BOAT_STATIC_PROP_2 }) {
        auto prop = m_BoatNodes[node];
        RwMatrix* splashMat = CEntity::GetModellingMatrix();

        auto splashFx = m_fxSysProp[iCounter];
        if (!splashFx && splashMat && prop) {
            RwV3dAssign(RwMatrixGetPos(splashMat), RwMatrixGetPos(RwFrameGetLTM(prop)));
            RwMatrixUpdate(splashMat);
            auto vecPoint = CVector(0.0F, 0.0F, 0.0F);
            splashFx = g_fxMan.CreateFxSystem("boat_prop", vecPoint, splashMat, false);
            if (splashFx) {
                m_fxSysProp[iCounter] = splashFx;
                splashFx->Play();
                splashFx->SetLocalParticles(true);
                splashFx->CopyParentMatrix();
            }
        }

        if (splashFx && splashMat) {
            if (physicalFlags.bSubmergedInWater) {
                if (splashFx->GetPlayStatus() == eFxSystemPlayStatus::FX_STOPPED) {
                    splashFx->Play();
                }

                RwV3dAssign(RwMatrixGetPos(splashMat), RwMatrixGetPos(RwFrameGetLTM(prop)));
                RwMatrixUpdate(splashMat);
                splashFx->SetMatrix(splashMat);
                // 0x6F16C2-0x6F16E7: `fld 1.0 / fcomp 2*speed / test ah,5 / jp` takes 1.0 only for an ordered 1.0 < 2*speed, NaN stays NaN (std::min(1.0f, NaN) yields 1.0)
                const float fSpeed2 = fSpeed * 2.0F;
                const float fTime   = (1.0F < fSpeed2) ? 1.0F : fSpeed2;
                splashFx->SetConstTime(true, fTime);
            } else if (splashFx->GetPlayStatus() == eFxSystemPlayStatus::FX_PLAYING) {
                splashFx->Stop();
            }
        }

        ++iCounter;
    }

    auto fWaterDamping = m_fxBuoyancyForce.Magnitude();
    CVehicle::DoBoatSplashes(fWaterDamping);
}

// NOTSA: optimization
inline void CBoat::ProcessBoatNodeRendering(eBoatNodes eNode, float fRotation, RwUInt8 ucAlpha) {
    auto frame = m_BoatNodes[eNode];
    if (!frame) {
        return;
    }

    SetComponentRotation(frame, AXIS_Y, fRotation, true);
    RpAtomic* atomic;
    RwFrameForAllObjects(frame, GetCurrentAtomicObjectCB, &atomic);
    if (atomic) {
        CVehicle::SetComponentAtomicAlpha(atomic, ucAlpha);
    }
}

// 0x6F0210
void CBoat::Render() {
    m_nTimeTillWeNeedThisCar = CTimer::GetTimeInMS() + 3'000;
    // The exe only skips CVehicle::Render and the two Im3D draws below for the invisible cheat; the vertex set-up and render states still run (0x6F0210-0x6F022D, 0x6F07A0, 0x6F07F5)
    const bool invisible = CCheat::IsActive(CHEAT_INVISIBLE_CAR);
    if (!invisible) {
        CVehicle::Render();
    }

    if (m_nModelIndex == MODEL_SKIMMER) {
        return;
    }

    // Code below is used to draw the "no water" zones, so the inside of the boat that is underwater surface, doesn't have water visible in it

    RwRGBA rwColor = CRGBA(255, 255, 255, 255).ToRwRGBA();
    // set color for all vertices
    for (auto& v : KeepWaterOutVertices) {
        RxObjSpace3DVertexSetPreLitColor(&v, &rwColor);
    }

    KeepWaterOutIndices[0] = 0;
    KeepWaterOutIndices[1] = 2;
    KeepWaterOutIndices[2] = 1;
    KeepWaterOutIndices[3] = 1;
    KeepWaterOutIndices[4] = 2;
    KeepWaterOutIndices[5] = 3;

    // u/v
    RxObjSpace3DVertexSetU(&KeepWaterOutVertices[0], 0.0F);
    RxObjSpace3DVertexSetV(&KeepWaterOutVertices[0], 0.0F);
    RxObjSpace3DVertexSetU(&KeepWaterOutVertices[1], 1.0F);
    RxObjSpace3DVertexSetV(&KeepWaterOutVertices[1], 0.0F);
    RxObjSpace3DVertexSetU(&KeepWaterOutVertices[2], 0.0F);
    RxObjSpace3DVertexSetV(&KeepWaterOutVertices[2], 1.0F);
    RxObjSpace3DVertexSetU(&KeepWaterOutVertices[3], 1.0F);
    RxObjSpace3DVertexSetV(&KeepWaterOutVertices[3], 1.0F);

    switch (m_nModelIndex) {
    case MODEL_PREDATOR:
        RwIm3DVertexSetPos(&KeepWaterOutVertices[0], -1.45F,  1.90F, 0.96F);
        RwIm3DVertexSetPos(&KeepWaterOutVertices[1], +1.45F,  1.90F, 0.96F);
        RwIm3DVertexSetPos(&KeepWaterOutVertices[2], -1.45F, -3.75F, 0.96F);
        RwIm3DVertexSetPos(&KeepWaterOutVertices[3], +1.45F, -3.75F, 0.96F);
        break;
    case MODEL_SQUALO:
        RwIm3DVertexSetPos(&KeepWaterOutVertices[0], -1.222F,  2.004F, 1.409F);
        RwIm3DVertexSetPos(&KeepWaterOutVertices[1], +1.222F,  2.004F, 1.409F);
        RwIm3DVertexSetPos(&KeepWaterOutVertices[2], -1.240F, -1.367F, 0.846F);
        RwIm3DVertexSetPos(&KeepWaterOutVertices[3], +1.240F, -1.367F, 0.846F);
        break;
    case MODEL_SPEEDER:
        RwIm3DVertexSetPos(&KeepWaterOutVertices[0], -1.15F,  3.61F, 1.03F);
        RwIm3DVertexSetPos(&KeepWaterOutVertices[1], +1.15F,  3.61F, 1.03F);
        RwIm3DVertexSetPos(&KeepWaterOutVertices[2], -1.15F, +0.06F, 1.03F); // 0x6F02EB: +0.06 (0x3D75C28F)
        RwIm3DVertexSetPos(&KeepWaterOutVertices[3], +1.15F, +0.06F, 1.03F);
        break;
    case MODEL_REEFER:
        // 0x6F032C: the exe puts the rear pair in vertices 0/1 and the front pair in 2/3 (unlike the other boats)
        RwIm3DVertexSetPos(&KeepWaterOutVertices[0], -1.66F, -4.48F, 0.83F);
        RwIm3DVertexSetPos(&KeepWaterOutVertices[1], +1.66F, -4.48F, 0.83F);
        RwIm3DVertexSetPos(&KeepWaterOutVertices[2], -1.90F,  2.83F, 1.00F);
        RwIm3DVertexSetPos(&KeepWaterOutVertices[3], +1.90F,  2.83F, 1.00F);
        break;
    case MODEL_TROPIC:
        RwIm3DVertexSetPos(&KeepWaterOutVertices[0], -1.886F, -2.347F, 0.787F);
        RwIm3DVertexSetPos(&KeepWaterOutVertices[1], +1.886F, -2.347F, 0.787F);
        RwIm3DVertexSetPos(&KeepWaterOutVertices[2], -1.886F, -4.670F, 0.842F);
        RwIm3DVertexSetPos(&KeepWaterOutVertices[3], +1.886F, -4.670F, 0.842F);
        break;
    case MODEL_COASTG:
        RwIm3DVertexSetPos(&KeepWaterOutVertices[0], -0.663F, 3.565F, 0.382F);
        RwIm3DVertexSetPos(&KeepWaterOutVertices[1], +0.663F, 3.565F, 0.382F);
        RwIm3DVertexSetPos(&KeepWaterOutVertices[2], -1.087F, 0.831F, 0.381F);
        RwIm3DVertexSetPos(&KeepWaterOutVertices[3], +1.087F, 0.831F, 0.381F);
        break;
    case MODEL_DINGHY:
        RwIm3DVertexSetPos(&KeepWaterOutVertices[0], -0.797F,  1.641F, 0.573F);
        RwIm3DVertexSetPos(&KeepWaterOutVertices[1], +0.797F,  1.641F, 0.573F);
        RwIm3DVertexSetPos(&KeepWaterOutVertices[2], -0.865F, -1.444F, 0.509F);
        RwIm3DVertexSetPos(&KeepWaterOutVertices[3], +0.865F, -1.444F, 0.509F);
        break;
    case MODEL_MARQUIS:
        RwIm3DVertexSetPos(&KeepWaterOutVertices[0], -1.246F, -1.373F, 0.787F);
        RwIm3DVertexSetPos(&KeepWaterOutVertices[1], +1.246F, -1.373F, 0.787F);
        RwIm3DVertexSetPos(&KeepWaterOutVertices[2], -1.023F, -5.322F, 0.787F);
        RwIm3DVertexSetPos(&KeepWaterOutVertices[3], +1.023F, -5.322F, 0.787F);
        break;
    case MODEL_LAUNCH:
        RwIm3DVertexSetPos(&KeepWaterOutVertices[0], -1.0F,  2.5F, 0.3F);
        RwIm3DVertexSetPos(&KeepWaterOutVertices[1], +1.0F,  2.5F, 0.3F);
        RwIm3DVertexSetPos(&KeepWaterOutVertices[2], -1.0F, -5.4F, 0.3F);
        RwIm3DVertexSetPos(&KeepWaterOutVertices[3], +1.0F, -5.4F, 0.3F);
        break;
    default:
        return;
    }

    RwRenderStateSet(rwRENDERSTATETEXTURERASTER,     RWRSTATE(CWaterLevel::waterclear256Raster));
    RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, RWRSTATE(TRUE));
    RwRenderStateSet(rwRENDERSTATEFOGENABLE,         RWRSTATE(FALSE));
    RwRenderStateSet(rwRENDERSTATESRCBLEND,          RWRSTATE(rwBLENDZERO));
    RwRenderStateSet(rwRENDERSTATEDESTBLEND,         RWRSTATE(rwBLENDONE));

    RwMatrix tempMat;
    if (!invisible) {
        GetMatrix().UpdateRwMatrix(&tempMat);
    }
    if (!invisible && RwIm3DTransform(KeepWaterOutVertices, uiNumVertices, &tempMat, rwMATRIXTYPENORMAL)) {
        RwIm3DRenderIndexedPrimitive(RwPrimitiveType::rwPRIMTYPETRILIST, KeepWaterOutIndices, uiNumIndices);
        RwIm3DEnd();
    }

    // Second tri list for Coastguard
    if (m_nModelIndex == MODEL_COASTG) {
        RwIm3DVertexSetPos(&KeepWaterOutVertices[0], -1.087F,  0.831F, 0.381F);
        RwIm3DVertexSetPos(&KeepWaterOutVertices[1], +1.087F,  0.831F, 0.381F);
        RwIm3DVertexSetPos(&KeepWaterOutVertices[2], -1.097F, -2.977F, 0.381F);
        RwIm3DVertexSetPos(&KeepWaterOutVertices[3], +1.097F, -2.977F, 0.381F);

        if (!invisible) {
            GetMatrix().UpdateRwMatrix(&tempMat);
            if (RwIm3DTransform(KeepWaterOutVertices, uiNumVertices, &tempMat, rwMATRIXTYPENORMAL)) {
                RwIm3DRenderIndexedPrimitive(RwPrimitiveType::rwPRIMTYPETRILIST, KeepWaterOutIndices, uiNumIndices);
                RwIm3DEnd();
            }
        }
    }

    RwRenderStateSet(rwRENDERSTATEFOGENABLE, RWRSTATE(TRUE));
    RwRenderStateSet(rwRENDERSTATESRCBLEND,  RWRSTATE(rwBLENDSRCALPHA));
    RwRenderStateSet(rwRENDERSTATEDESTBLEND, RWRSTATE(rwBLENDINVSRCALPHA));
}

// 0x6F0A10
void CBoat::ProcessControlInputs(uint8 padNum) {
    m_PadNum = std::min<uint8>(padNum, 3);
    CPad* pad = CPad::GetPad(padNum);

    // 0x6F0A38..0x6F0AE7: brake * (1/255), the lerp towards it and the clamp stay on the x87 stack (only `fst [+0x4A0]` rounds, the stored value is
    // the clamped one); the clamp is `x > 0 ? (x >= 1 ? 1 : x) : 0` (0x6F0A66 test ah,0x41 / jne, 0x6F0A73 test ah,5 / jp: a NaN gives 0), and the gas pedal
    // = unrounded clamped brake * -0.3 (0x6F0AE1 fmul [0x858EE4])
    const x87d newBrake = ((x87d)pad->GetBrake() * (x87d)ExeRecip(255.0f) - (x87d)m_BrakePedal) * (x87d)0.1f + (x87d)m_BrakePedal;
    const x87d brake = newBrake > (x87d)0.0f ? (newBrake >= (x87d)1.0f ? (x87d)1.0f : newBrake) : (x87d)0.0f;
    m_BrakePedal = (float)brake;

    if (!(brake < (x87d)0.05f)) {
        m_GasPedal = (float)(brake * (x87d)-0.3f);
    } else {
        m_BrakePedal = 0.0f;
        m_GasPedal = pad->GetAccelerate() * ExeRecip(255.0f);
    }

    const auto steerInput = pad->GetSteeringLeftRight();

    // 0x6F0AED..0x6F0C7A
    const auto lastIsMouse = CVehicle::m_nLastControlInput == eControllerType::MOUSE;
    enum class SteerMode { KEYBOARD, MOUSE, KEEP } mode = SteerMode::KEYBOARD;
    if (CCamera::m_bUseMouse3rdPerson && CVehicle::m_bEnableMouseSteering) {
        // Mouse moved => mouse branch (even if the last input was not the mouse); otherwise the mouse branch is only kept while the
        // wheel is still turned, the last input was the mouse and the pad is idle; an idle pad after the mouse leaves the angle untouched.
        if (CPad::NewMouseControllerState.m_AmountMoved.x != 0.0f) {
            mode = SteerMode::MOUSE;
        } else if (std::fabs(m_fRawSteerAngle) > 0.0f && lastIsMouse && steerInput == 0) { // 0x6F0B27 fabs / fcomp 0 / test ah,0x41 / jne: NaN does not count as nonzero
            mode = SteerMode::MOUSE;
        } else if (steerInput == 0 && lastIsMouse) {
            mode = SteerMode::KEEP;
        }
    }

    if (mode == SteerMode::KEYBOARD) {
        m_fRawSteerAngle = (float)((((x87d)(-steerInput) * (x87d)0.0078125f - (x87d)m_fRawSteerAngle) * (x87d)BOAT_STEER_SMOOTH_RATE) * (x87d)CTimer::GetTimeStep() + (x87d)m_fRawSteerAngle); // 0x6F0C4A..0x6F0C6A: one fstp
        CVehicle::m_nLastControlInput = eControllerType::KEYBOARD;
    } else if (mode == SteerMode::MOUSE) {
        if (!pad->NewState.m_bVehicleMouseLook) {
            m_fRawSteerAngle = (float)((x87d)CPad::NewMouseControllerState.m_AmountMoved.x * (x87d)BOAT_MOUSE_STEER_SCALE + (x87d)m_fRawSteerAngle); // 0x6F0BBE..0x6F0BD3: one fstp
        }
        CVehicle::m_nLastControlInput = eControllerType::MOUSE;

        // if the angle is small or "mouse look" mode is enabled, apply damping
        if (std::fabs(m_fRawSteerAngle) < BOAT_STEER_DAMP_THRESHOLD || pad->NewState.m_bVehicleMouseLook) {
            m_fRawSteerAngle = (float)(X87R(x87::pow(X87W((x87d)BOAT_STEER_DAMP_BASE), X87W((x87d)CTimer::GetTimeStep())) * (x87d)m_fRawSteerAngle)); // exe 0x6F0C14: pow kept unrounded, the multiply rounds
        }
    }

    // limitation and final conversion to the steering angle
    m_fRawSteerAngle = std::clamp(m_fRawSteerAngle, -1.0f, 1.0f);
    // 0x6F0CBB..0x6F0CEC: the square is negated when `fcom 0; test ah,1; jne` (value < 0 or NaN), stays unrounded and is multiplied last: (lock * rad) * signedSquare, one fstp
    const x87d square = (x87d)m_fRawSteerAngle * (x87d)m_fRawSteerAngle;
    const x87d signedSquare = !(m_fRawSteerAngle >= 0.0f) ? -square : square;
    m_fSteerAngle = (float)((x87d)m_pHandlingData->m_fSteeringLock * (x87d)DEG_TO_RAD * signedSquare);
}

// 0x6F01D0
void CBoat::GetComponentWorldPosition(int32 componentId, CVector& posn) {
    posn = RwFrameGetLTM(m_BoatNodes[componentId])->pos;
}

// 0x6F0200
bool CBoat::IsComponentPresent(int32 component) const {
    return true;
} 

// 0x6F21B0
void CBoat::BlowUpCar(CEntity* culprit, bool inACutscene) {
    if (!vehicleFlags.bCanBeDamaged) {
        return;
    }

    physicalFlags.bRenderScorched = true;
    SetStatus(STATUS_WRECKED);
    CVisibilityPlugins::SetClumpForAllAtomicsFlag(GetRpClump(), eAtomicComponentFlag::ATOMIC_PIPE_NO_EXTRA_PASSES_LOD);
    m_vecMoveSpeed.z += 0.13F;
    m_fHealth = 0.0F;
    m_wBombTimer = 0;

    const auto& vecPos = GetPosition();
    TheCamera.CamShake(0.4F, vecPos);
    CVehicle::KillPedsInVehicle();
    m_nOverrideLights = eVehicleOverrideLightsState::NO_CAR_LIGHT_OVERRIDE;
    vehicleFlags.bEngineOn = false;
    vehicleFlags.bLightsOn = false;
    CVehicle::ChangeLawEnforcerState(false);
    CExplosion::AddExplosion(this, culprit, eExplosionType::EXPLOSION_BOAT, vecPos, 0, 1, -1.0F, inACutscene);
    CDarkel::RegisterCarBlownUpByPlayer(*this, 0);

    auto movingComponent = m_BoatNodes[BOAT_MOVING];
    if (!movingComponent) {
        return;
    }

    RpAtomic* movingCompAtomic = nullptr; // 0x6F22E5: the exe clears it before the callback walk
    RwFrameForAllObjects(movingComponent, GetBoatAtomicObjectCB, &movingCompAtomic);
    if (!movingCompAtomic) {
        return;
    }

    auto obj = new CObject();
    obj->SetModelIndexNoCreate(MODEL_TEMPCOL_WHEEL1);
    obj->RefModelInfo(m_nModelIndex);

    auto movingCompMatrix = RwFrameGetLTM(movingComponent);
    auto newRwFrame = RwFrameCreate();
    auto movingCompAtomicClone = RpAtomicClone(movingCompAtomic);
    memcpy(RwFrameGetMatrix(newRwFrame), movingCompMatrix, sizeof(RwMatrix));
    RpAtomicSetFrame(movingCompAtomicClone, newRwFrame);
    CVisibilityPlugins::SetAtomicRenderCallback(movingCompAtomicClone, nullptr);
    obj->AttachToRwObject((RwObject*)movingCompAtomicClone, true);

    ++CObject::nNoTempObjects;
    obj->m_bDontStream = true;
    obj->m_fMass = 10.0F;
    obj->m_fTurnMass = 25.0F;
    obj->m_fAirResistance = 0.99F;
    obj->m_fElasticity = 0.1F;
    obj->m_fBuoyancyConstant = std::bit_cast<float>(0x3DDA740Fu); // 0x6F23D9 (8/75 would be 0x3DDA740E)
    obj->m_nObjectType = eObjectType::OBJECT_TEMPORARY;
    obj->SetIsStatic(false);
    obj->objectFlags.bIsPickup = false;
    obj->m_nRemovalTime = CTimer::GetTimeInMS() + 20'000;

    obj->m_vecMoveSpeed = m_vecMoveSpeed;
    if (GetUp().z <= 0.0F) {
        obj->m_vecMoveSpeed.z = 0.0F;
    } else {
        obj->m_vecMoveSpeed.z = 0.3F;
    }

    obj->m_vecTurnSpeed.Set(0.5F, m_vecTurnSpeed.y * 2.0F, m_vecTurnSpeed.z * 2.0F);

    auto vecOffset = obj->GetPosition() - vecPos;
    vecOffset.Normalise();
    if (GetUp().z > 0.0F) {
        vecOffset += GetUp();
    }

    auto vecObjPos = obj->GetPosition() + vecOffset;
    obj->SetPosn(vecObjPos);

    CWorld::Add(obj);
    RwFrameForAllObjects(movingComponent, GetBoatAtomicObjectCB, &movingCompAtomic);
    if (movingCompAtomic) {
        RpAtomicSetFlags(movingCompAtomic, 0x0);
    }
}

// 0x6F00D0
RwObject* GetBoatAtomicObjectCB(RwObject* object, void* data) {
    if (RpAtomicGetFlags(object) & rpATOMICRENDER) {
        *static_cast<RpAtomic**>(data) = reinterpret_cast<RpAtomic*>(object);
    }

    return object;
}

// Initial values of the globals declared with NOTSA_GLOBAL_DECL in Boat.h (detached mode; ignored in address mode)
NOTSA_GLOBAL_DEF(CBoat, apFrameWakeGeneratingBoats, 0xC27994, (std::array<CBoat*, CBoat::NUM_WAKE_GEN_BOATS>), {});
