#include "StdInc.h"

#include "Trailer.h"
#include "VehicleRecording.h"
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#define PHY31(tag) notsa::rr::Phy31Scope phy31Scope_{ tag, this } // BOOTLOG31 (log only)
#define PHY31A(tag, names, ...) notsa::rr::Phy31Scope phy31Scope_{ tag, this, nullptr, names, { __VA_ARGS__ } }
#define PHY31B(tag, other, names, ...) notsa::rr::Phy31Scope phy31Scope_{ tag, this, other, names, { __VA_ARGS__ } }
#else
#define PHY31(...)
#define PHY31A(...)
#define PHY31B(...)
#endif

// define?
constexpr float BAGGAGE_TRAILER_TOWED_RATIO = -1000.0f;

const float TRAILER_TOWED_MINRATIO = 0.9f; // 0x8D346C
const float TRAILER_SUPPORT_RETRACTION_RATE = 0.002f; // 0x871C14
const float TRAILER_SUPPORT_EXTENSION_RATE = 0.002f; // 0x871C18
const float TRAILER_SUPPORT_WAIT_EXTENSION_RATE = 0.0005f; // 0x871C1C

const float TRAILER_TOWBAR_OFFSET_Y = -0.05f; // 0x871C20

const float RELINK_TRAILER_DIFF_LIMIT_XY = 0.4f; // 0x8D3470
const float RELINK_TRAILER_DIFF_LIMIT_Z = 1.0f; // 0x8D3474

void CTrailer::InjectHooks() {
    RH_ScopedVirtualClass(CTrailer, 0x871c28, 71);
    RH_ScopedCategory("Vehicle");

    RH_ScopedInstall(Constructor, 0x6D03A0);
    RH_ScopedInstall(ScanForTowLink, 0x6CF030);

    RH_ScopedVMTInstall(SetupSuspensionLines, 0x6CF1A0);
    RH_ScopedVMTInstall(SetTowLink, 0x6CFDF0);
    RH_ScopedVMTInstall(ResetSuspension, 0x6CEE50);
    RH_ScopedVMTInstall(ProcessSuspension, 0x6CF6A0);
    RH_ScopedVMTInstall(ProcessEntityCollision, 0x6CFFD0);
    RH_ScopedVMTInstall(ProcessControl, 0x6CED20);
    RH_ScopedVMTInstall(ProcessAI, 0x6CF590);
    RH_ScopedVMTInstall(PreRender, 0x6CFAC0);
    RH_ScopedVMTInstall(GetTowHitchPos, 0x6CEEA0);
    RH_ScopedVMTInstall(GetTowBarPos, 0x6CFD60);
    RH_ScopedVMTInstall(BreakTowLink, 0x6CEFB0);
}

// 0x6D03A0
CTrailer::CTrailer(int32 modelIndex, eVehicleCreatedBy createdBy) : CAutomobile(modelIndex, createdBy, false) {
    m_nVehicleSubType = VEHICLE_TYPE_TRAILER;

    if (m_nModelIndex == MODEL_BAGBOXA || m_nModelIndex == MODEL_BAGBOXB) {
        m_fTrailerTowedRatio = BAGGAGE_TRAILER_TOWED_RATIO;
    }

    SetupSuspensionLines();
    SetStatus(eEntityStatus::STATUS_ABANDONED);
}

// 0x6CF1A0
void CTrailer::SetupSuspensionLines() {
    if (m_fTrailerTowedRatio == BAGGAGE_TRAILER_TOWED_RATIO) {
        CAutomobile::SetupSuspensionLines();
        return;
    }

    auto* mi = CModelInfo::ms_modelInfoPtrs[m_nModelIndex]->AsVehicleModelInfoPtr();
    CColModel* cl = GetColModel();

    CCollisionData* colData = cl->m_pColData;

    if (!colData->m_pLines) {
        colData->m_nNumLines = NUM_TRAILER_SUSP_LINES;
        colData->m_pLines = (CColLine*)CMemoryMgr::Malloc(sizeof(CColLine) * NUM_TRAILER_SUSP_LINES);
    }

    for (int32 i = 0; i < NUM_TRAILER_WHEELS; ++i) {
        CVector wheelPos;
        mi->GetWheelPosn(i, wheelPos, false);
        m_wheelPosition[i] = wheelPos.z;

        CVector lineStart = wheelPos;
        lineStart.z += m_pHandlingData->m_fSuspensionUpperLimit;
        colData->m_pLines[i].m_vecStart = lineStart;

        CVector lineEnd = lineStart;
        // 0x6CF26C..0x6CF285: ((lower - upper) - wheelSize * 0.5) + start.z all in extended precision, rounded once when stored
        lineEnd.z = (float)(((x87d)m_pHandlingData->m_fSuspensionLowerLimit - m_pHandlingData->m_fSuspensionUpperLimit - (x87d)mi->m_fWheelSizeFront * 0.5f) + lineStart.z);
        colData->m_pLines[i].m_vecEnd = lineEnd;

        m_aSuspensionSpringLength[i] = m_pHandlingData->m_fSuspensionUpperLimit - m_pHandlingData->m_fSuspensionLowerLimit;
        m_aSuspensionLineLength[i] = colData->m_pLines[i].m_vecStart.z - colData->m_pLines[i].m_vecEnd.z;
    }

    cl->m_boundBox.m_vecMin.z = std::min(cl->m_boundBox.m_vecMin.z, colData->m_pLines[0].m_vecEnd.z);

    // 0x6CF313
    // 0x6CF33C: `fcompp; test ah,0x41; je` keeps the min magnitude only if strictly greater (NaN -> the max magnitude)
    const float magMin = cl->m_boundBox.m_vecMin.Magnitude(), magMax = cl->m_boundBox.m_vecMax.Magnitude();
    const float maxDistSq = magMin > magMax ? magMin : magMax;
    cl->m_boundSphere.m_fRadius = std::max(cl->m_boundSphere.m_fRadius, maxDistSq);

    if (m_aCarNodes[TRAILER_MISC_A]) {
        RwMatrix matrix;
        RwFrame* wheelFront = m_aCarNodes[TRAILER_MISC_A];
        matrix = *RwFrameGetMatrix(wheelFront);

        if (auto parent = RwFrameGetParent(wheelFront)) {
            do {
                RwMatrixTransform(&matrix, RwFrameGetMatrix(parent), rwCOMBINEPOSTCONCAT);
                parent = RwFrameGetParent(parent);
            } while (parent != wheelFront && parent);
        }
        m_fHeight = matrix.pos.z;
    }

    CColLine* supportLines = &colData->m_pLines[NUM_TRAILER_WHEELS];
    for (int32 i = 0; i < NUM_TRAILER_SUPPORTS; ++i) {
        CVector startPos;
        startPos.x = (i == 0) ? cl->m_boundBox.m_vecMin.x : -cl->m_boundBox.m_vecMin.x;
        startPos.y = cl->m_boundBox.m_vecMax.y;
        startPos.z = cl->m_boundBox.m_vecMax.z;
        supportLines[i].m_vecStart = startPos;

        CVector endPos = startPos;
        endPos.z = cl->m_boundBox.m_vecMin.z;
        supportLines[i].m_vecEnd = endPos;
    }

    // 0x6CF4BB..0x6CF547: x87, the ratio and every intermediate stay in extended precision (nothing is spilled until the stores)
    const x87d supportLegY = std::fabs((x87d)supportLines[0].m_vecStart.y);
    // BUG (as the exe): |y0 + y1| (fld l1.y; fadd l0.y; fabs), not |y0| + |y1|
    const x87d avgWheelY   = std::fabs((x87d)colData->m_pLines[1].m_vecStart.y + colData->m_pLines[0].m_vecStart.y) * (x87d)0.5f;
    const x87d weightRatio = supportLegY / (avgWheelY + supportLegY);

    const x87d suspensionForceFactor = (x87d)m_pHandlingData->m_fSuspensionForceLevel * (x87d)4.0f;
    // 0x6CF4F3..0x6CF505: spring0 * (1 - ratio / factor) + (wheelSize / 2 - line0.start.z), the parenthesis is summed first
    const float heightAboveRoad = (float)(((x87d)1.0f - weightRatio / suspensionForceFactor) * (x87d)m_aSuspensionSpringLength[0]
                                          + ((x87d)mi->m_fWheelSizeFront * (x87d)0.5f - (x87d)colData->m_pLines[0].m_vecStart.z));

    m_fFrontHeightAboveRoad = heightAboveRoad;
    m_fRearHeightAboveRoad  = heightAboveRoad;

    const x87d supportForce = (x87d)CTrailer::m_fTrailerSuspensionForce + (x87d)CTrailer::m_fTrailerSuspensionForce;
    const float newEndZ = (float)((x87d)supportLines[0].m_vecStart.z - ((x87d)supportLines[0].m_vecStart.z + (x87d)m_fFrontHeightAboveRoad)
                        / ((x87d)1.0f - ((x87d)1.0f - weightRatio) / supportForce));

    for (int i = 0; i < NUM_TRAILER_SUPPORTS; ++i) {
        supportLines[i].m_vecEnd.z = newEndZ;
    }
    // 0x6CF560..0x6CF57C: the exe loop runs 4 times (all four wheels), not once per support
    for (int i = 0; i < NUM_TRAILER_WHEELS; ++i) {
        m_wheelPosition[i] = (float)((x87d)mi->m_fWheelSizeFront * (x87d)0.5f - (x87d)m_fFrontHeightAboveRoad);
    }
}

// 0x6CFDF0
bool CTrailer::SetTowLink(CVehicle* vehicle, bool setMyPosToTowBar) {
#ifdef NOTSA_STATEHASH
    notsa::rr::Tw179Scope tw179("CTrailer::SetTowLink", this, vehicle, (int)setMyPosToTowBar); // BOOTLOG179 (log only)
    return tw179.Ret([&]() -> bool {
#endif
    if (!vehicle) {
        return false;
    }

    const auto status = GetStatus();
    if (status != STATUS_PHYSICS && status != STATUS_IS_TOWED && status != STATUS_ABANDONED) {
        return false;
    }

    SetStatus(STATUS_IS_TOWED);

    m_pTowingVehicle = vehicle;
    m_pTowingVehicle->RegisterReference(m_pTowingVehicle);

    vehicle->m_pVehicleBeingTowed = this;
    vehicle->m_pVehicleBeingTowed->RegisterReference(vehicle->m_pVehicleBeingTowed);

    CPhysical::RemoveFromMovingList();
    vehicle->RemoveFromMovingList();

    AddToMovingList();
    vehicle->AddToMovingList();

    if (!setMyPosToTowBar) {
        vehicle->UpdateTractorLink(true, false); // NOTSA: asm sweep S19h (exe 0x6CFFA6-0x6CFFAC): `mov ecx, edi` - the TOWING vehicle pulls the trailer (the trailer has no vehicle being towed)
        vehicle->m_vehicleAudio.AddAudioEvent(AE_TRAILER_ATTACH, 0.0f);
        return true;
    }

    // 0x6CFE6F..0x6CFE82: `if (ratio > -1000.0f [0x859948]) ratio = 0` (the old `std::clamp(ratio, 0, -1000)` with lo > hi turned every normal ratio into -1000)
    if (m_fTrailerTowedRatio > BAGGAGE_TRAILER_TOWED_RATIO) {
        m_fTrailerTowedRatio = 0.0f;
    }

    SetHeading(vehicle->GetHeading()); // 0x6CFE8C..0x6CFEB6: the heading of the TOWING vehicle (edi = the parameter), not our own

    CVector towBarPos{}, towHitchPos{};
    if (!GetTowHitchPos(towHitchPos, true, this) || !vehicle->GetTowBarPos(towBarPos, true, this)) {
        return false;
    }

    towHitchPos -= GetPosition();

    SetPosn(towBarPos - towHitchPos);
    m_vecMoveSpeed = vehicle->m_vecMoveSpeed;
    PlaceOnRoadProperly();

    vehicle->m_vehicleAudio.AddAudioEvent(AE_TRAILER_ATTACH, 0.0f);
    return true;
#ifdef NOTSA_STATEHASH
    }()); // BOOTLOG179 (log only)
#endif
}

// 0x6CF030
void CTrailer::ScanForTowLink() {
    if (m_pTowingVehicle || CVehicleRecording::IsPlaybackGoingOnForCar(this) || m_nModelIndex == MODEL_FARMTR1) {
        return;
    }

    CVector towHitchPos;
    if (!GetTowHitchPos(towHitchPos, false, this)) {
        return;
    }

    int16 count = 0;
    std::array<CEntity*, 16> objects{};
    CWorld::FindObjectsInRange(towHitchPos, 10.0f, true, &count, int16(objects.size()), objects.data(), false, true, false, false, false);

    for (const auto& entity : std::span{ objects.data(), (size_t)count }) {
        if (auto* vehicle = entity->AsVehicle()) {
            if (vehicle == this) {
                continue;
            }

            CVector towBarPos;
            if (!vehicle->GetTowBarPos(towBarPos, false, this)) {
                continue;
            }

            if (DistanceBetweenPoints2D(towBarPos, towHitchPos) < RELINK_TRAILER_DIFF_LIMIT_XY && std::fabs(towHitchPos.z - towBarPos.z) < RELINK_TRAILER_DIFF_LIMIT_Z) {
                SetTowLink(vehicle, false);
                return;
            }
        }
    }
}

// 0x6CEE50
void CTrailer::ResetSuspension() {
    CAutomobile::ResetSuspension();
    rng::fill(m_supportRatios, 1.f);
    if (m_pTowingVehicle && m_fTrailerTowedRatio > BAGGAGE_TRAILER_TOWED_RATIO) {
        m_fTrailerTowedRatio = 0.0f;
    } else {
        m_fTrailerTowedRatio = 1.0f;
    }
}

// 0x6CF6A0
void CTrailer::ProcessSuspension() {
    PHY31("t.susp");
#ifdef NOTSA_STATEHASH
    const notsa::rr::Tf183Scope tf183("trailer.susp", this); // BOOTLOG183 (log only)
    notsa::rr::BootLog183Mark(this, "trailer.susp.entry", -1);
#endif
    CAutomobile::ProcessSuspension();
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog183Mark(this, "trailer.susp.afterAutoSusp", -1);
#endif
    if (m_fTrailerTowedRatio == BAGGAGE_TRAILER_TOWED_RATIO) {
        return;
    }

    CVector contactPoints[NUM_TRAILER_SUPPORTS]{};
    CVector contactSpeeds[NUM_TRAILER_SUPPORTS]{};
    float impulseMagnitudes[NUM_TRAILER_SUPPORTS]{};

    // ASM-S19g 0x6CF750..0x6CF990: three separate passes (springs for both supports, THEN the contact speeds of both,
    // THEN the dampening of both); the port did spring/speed/dampening per support, so support 0 saw its speed before
    // support 1's spring impulse was applied
    const auto IsSupportActive = [&](int32 i) {
        return m_supportRatios[i] < m_fTrailerTowedRatio2 && m_fTrailerTowedRatio2 > 0.1f;
    };

    for (int32 i = 0; i < NUM_TRAILER_SUPPORTS; ++i) {
        if (IsSupportActive(i)) {
            CVector forceDir = m_matrix->GetDown();

            contactPoints[i] = m_supportCPs[i].m_vecPoint - GetPosition();

            const float compression = m_supportRatios[i] / m_fTrailerTowedRatio2;
#ifdef NOTSA_STATEHASH
            const notsa::rr::Tf183Call c183(this, "support.spring", i); // BOOTLOG183 (log only)
#endif
            CPhysical::ApplySpringCollisionAlt(m_fTrailerSuspensionForce, forceDir, contactPoints[i], compression, 1.0f, m_supportCPs[i].m_vecNormal, impulseMagnitudes[i]);
        }
    }

    for (int32 i = 0; i < NUM_TRAILER_SUPPORTS; ++i) {
        if (IsSupportActive(i)) {
            contactSpeeds[i] = GetSpeed(contactPoints[i]);
        }
    }

#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog183Mark(this, "trailer.beforeDamp", -1); // BOOTLOG183 (log only)
#endif
    for (int32 i = 0; i < NUM_TRAILER_SUPPORTS; ++i) {
        if (IsSupportActive(i)) {
#ifdef NOTSA_STATEHASH
            const notsa::rr::Tf183Call c183(this, "support.damp", i); // BOOTLOG183 (log only)
#endif
            CVector dampeningDir = m_supportCPs[i].m_vecNormal.z > 0.35f
                ? -m_supportCPs[i].m_vecNormal
                : m_matrix->GetDown();

            CPhysical::ApplySpringDampening(m_fTrailerDampingForce, impulseMagnitudes[i], dampeningDir, contactPoints[i], contactSpeeds[i]);
        }
    }

#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog183Mark(this, "trailer.afterDamp", -1); // BOOTLOG183 (log only)
#endif
    const auto status = GetStatus();
    if (status != STATUS_IS_TOWED && status != STATUS_IS_SIMPLE_TOWED) {
        eCarWheelStatus originalWheelStatus[NUM_TRAILER_SUPPORTS];
        for (int32 i = 0; i < NUM_TRAILER_SUPPORTS; ++i) {
            originalWheelStatus[i] = m_damageManager.GetWheelStatus((eCarWheel)i);

            if (m_supportRatios[i] >= m_fTrailerTowedRatio2 || m_fTrailerTowedRatio2 <= 0.1f) {
                m_damageManager.SetWheelStatus((eCarWheel)i, eCarWheelStatus::WHEEL_STATUS_BURST);
            } else {
                contactSpeeds[i] = GetSpeed(contactPoints[i]);
                m_damageManager.SetWheelStatus((eCarWheel)i, eCarWheelStatus::WHEEL_STATUS_OK);
            }
        }

        // 0x6CFA51: K (0xC1CB28, static init 0x853C20) = (1/(50*50))*10 = 0x3B83126E, not 0.004f (0x3B83126F); (K * mult) * 0.25
        constexpr float TRACTION_K = (1.0f / (50.0f * 50.0f)) * 10.0f;
        const float traction = (TRACTION_K * m_pHandlingData->m_fTractionMultiplier) * 0.25f;
        CAutomobile::ProcessCarWheelPair(CAR_WHEEL_FRONT_LEFT, CAR_WHEEL_REAR_LEFT, 0.0f, contactSpeeds, contactPoints, traction, 0.0f, 1000.0f, true);

        m_damageManager.SetWheelStatus(CAR_WHEEL_FRONT_LEFT, originalWheelStatus[0]);
        m_damageManager.SetWheelStatus(CAR_WHEEL_REAR_LEFT, originalWheelStatus[1]);
    }
}

// 0x6CFFD0
int32 CTrailer::ProcessEntityCollision(CEntity* entity, CColPoint* outColPoints) {
    PHY31B("t.pec", entity, nullptr);
    if (m_fTrailerTowedRatio == BAGGAGE_TRAILER_TOWED_RATIO) {
        return CAutomobile::ProcessEntityCollision(entity, outColPoints);
    }

    if (GetStatus() != STATUS_SIMPLE) {
        vehicleFlags.bVehicleColProcessed = true;
    }

    const auto tcd = GetColData(),
               ocd = entity->GetColData();

#ifdef FIX_BUGS // Text search for `FIX_BUGS@CAutomobile::ProcessEntityCollision:1`
    if (!tcd || !ocd) {
        return 0;
    }
#endif

    if (physicalFlags.bSkipLineCol || physicalFlags.bProcessingShift || entity->GetIsTypePed() || entity->GetIsTypeVehicle()) {
        tcd->m_nNumLines = 0; // Later reset back to original value
    }

    // Hide triangles in some cases (0x6D008B..0x6D00CE: the other entity's col data is touched ONLY in this branch;
    // reading it unconditionally dereferenced a null `ocd` for a building whose COL has no data - playtest-2 AV at 09:46)
    const auto shouldHideTriangles = m_pTowingVehicle == entity || m_pVehicleBeingTowed == entity;
    uint16 originalTNumTri{}, originalONumTri{};
    if (shouldHideTriangles) {
        originalTNumTri = tcd->m_nNumTriangles;
        originalONumTri = entity->GetColData()->m_nNumTriangles;
        tcd->m_nNumTriangles = 0;
        entity->GetColData()->m_nNumTriangles = 0;
    }

    std::array<CColPoint, NUM_TRAILER_SUSP_LINES> suspLineCPs{};
    std::array<float, NUM_TRAILER_SUSP_LINES> suspLineTouchDists{};

    rng::copy(m_fWheelsSuspensionCompression, suspLineTouchDists.begin());
    rng::copy(m_supportRatios, suspLineTouchDists.begin() + m_fWheelsSuspensionCompression.size());

    const auto numColPts = CCollision::ProcessColModels(
        GetMatrix(), *GetColModel(),
        entity->GetMatrix(), *entity->GetColModel(),
        *(std::array<CColPoint, 32>*)(outColPoints),
        suspLineCPs.data(),
        suspLineTouchDists.data(),
        false
    );

    // Restore hidden triangles
    if (shouldHideTriangles) {
        tcd->m_nNumTriangles = originalTNumTri;
        entity->GetColData()->m_nNumTriangles = originalONumTri;
    }

    size_t numProcessedLines{};
    if (tcd->m_nNumLines) {
        // Process the real wheel's susp lines (0x6D0190)
        for (auto i = 0; i < NUM_TRAILER_WHEELS; i++) {
            // 0x6AD0D4
            const auto& cp = suspLineCPs[i];
            const auto touchDist = suspLineTouchDists[i];
            if (touchDist < BILLS_EXTENSION_LIMIT && touchDist < m_fWheelsSuspensionCompression[i]) {
                numProcessedLines++;
                m_fWheelsSuspensionCompression[i] = touchDist;
                m_wheelColPoint[i].AssignLikeExe(cp); // 0x6D01D7: CALLS the exe CColPoint::operator= 0x40FC80 (partial copy)
                m_anCollisionLighting[i] = cp.m_nLightingB;

                switch (entity->GetType()) {
                case ENTITY_TYPE_VEHICLE:
                case ENTITY_TYPE_OBJECT: {
                    // 0x6D01F7: the exe stores the pointer and registers the reference; it does NOT clean up the old one
                    CEntity::SetEntityReference(m_apWheelCollisionEntity[i], entity->AsPhysical());

                    m_vWheelCollisionPos[i] = cp.m_vecPoint - entity->GetPosition();
                    break;
                }
                }

                m_nContactSurface = cp.m_nSurfaceTypeB; // 0x6D0248, for every entity type

                if (entity->GetIsTypeBuilding()) {
                    m_pEntityWeAreOn = entity;
                    m_bTunnel = entity->m_bTunnel;
                    m_bTunnelTransition = entity->m_bTunnelTransition;
                }
            }
        }

        // Process trailer support lines (0x6D02BF), a separate loop AFTER the wheels
        for (auto i = 0; i < NUM_TRAILER_SUPPORTS; i++) {
            const auto suspLineIdx = NUM_TRAILER_WHEELS + i;

            const auto touchDist = suspLineTouchDists[suspLineIdx];
            if (touchDist >= BILLS_EXTENSION_LIMIT || touchDist >= m_supportRatios[i]) {
                continue;
            }

            numProcessedLines++;
            m_supportRatios[i] = touchDist;
            m_supportCPs[i].AssignLikeExe(suspLineCPs[suspLineIdx]); // 0x6D0312: CALLS 0x40FC80 (partial copy)
        }
    } else {
        tcd->m_nNumLines = NUM_TRAILER_SUSP_LINES;
    }

    if (numColPts > 0 || numProcessedLines > 0) {
        AddCollisionRecord(entity);
        if (!entity->GetIsTypeBuilding()) {
            entity->AsPhysical()->AddCollisionRecord(this);
        }
        // 0x6D035F: both terms are gated by numColPts > 0
        if (numColPts > 0 && (entity->GetIsTypeBuilding()
            || (entity->GetIsTypeObject() && entity->AsPhysical()->physicalFlags.bDisableCollisionForce))) {
            SetHasHitWall(true);
        }
    }

    return numColPts;
}

// 0x6CED20
void CTrailer::ProcessControl() {
#ifdef NOTSA_STATEHASH
    const notsa::rr::Tp179Scope tp179("trailer.ctl", this); // BOOTLOG179 (log only): entry + end rows
    const notsa::rr::Tf183Scope tf183("trailer.ctl", this); // BOOTLOG183 (log only): force/mv/tv rows for this trailer
    notsa::rr::BootLog183Entry(this); // BOOTLOG183 (log only)
#endif
    PHY31("t.ctl");
    CAutomobile::ProcessControl();
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog179State(this, "trailer.afterAuto"); // BOOTLOG179 (log only)
#endif
    if ((m_nFlags & 0x40) == 0 && m_fTrailerTowedRatio != BAGGAGE_TRAILER_TOWED_RATIO) {
        const float timeStep = CTimer::GetTimeStep();
        float& currentExtension = m_fTrailerTowedRatio;

        if (m_pTowingVehicle && currentExtension > 0.0f) {
            // up
            currentExtension = std::max(currentExtension - timeStep * TRAILER_SUPPORT_RETRACTION_RATE, 0.0f);
        } else if (!m_pTowingVehicle && currentExtension < 1.0f) {
            // down
            const float growthRate = (currentExtension <= 0.1f)
                ? timeStep * TRAILER_SUPPORT_WAIT_EXTENSION_RATE
                : timeStep * TRAILER_SUPPORT_EXTENSION_RATE;
            currentExtension = std::min(currentExtension + growthRate, 1.0f);
            m_nFakePhysics = 0;
        }

        const auto status = GetStatus();
        if ((status == STATUS_IS_TOWED || status == STATUS_IS_SIMPLE_TOWED) && TRAILER_TOWED_MINRATIO > currentExtension) {
            m_fTrailerTowedRatio2 = TRAILER_TOWED_MINRATIO;
        } else {
            m_fTrailerTowedRatio2 = currentExtension;
        }

        rng::fill(m_supportRatios, m_fTrailerTowedRatio2);
    }
}

// 0x6CF590
bool CTrailer::ProcessAI(uint32& extraHandlingFlags) {
    PHY31("t.ai");
    const auto returnValue = CAutomobile::ProcessAI(extraHandlingFlags);

    if (GetStatus() == STATUS_ABANDONED && (m_fTrailerTowedRatio > 0.5f || m_fTrailerTowedRatio == BAGGAGE_TRAILER_TOWED_RATIO)) {
        ScanForTowLink();
        return returnValue;
    }

    // ASM-S19g 0x6CF5D9: the exe tests status 0xA (STATUS_IS_TOWED), not 8 (REMOTE_CONTROLLED): a hitched trailer copies the brake / wheel steer
    if (GetStatus() != STATUS_IS_TOWED || !m_pTowingVehicle) {
        return returnValue;
    }

    if (m_fTrailerTowedRatio != BAGGAGE_TRAILER_TOWED_RATIO) {
        m_BrakePedal = m_pTowingVehicle->m_BrakePedal;
        return returnValue;
    }

    // Wheel turning for luggage trailers
    // 0x6CF5FC..0x6CF67B: both headings stay in the FPU (unrounded); the wrap is decided by `tow > PI + self` / `tow < self - PI` and applied to `tow` BEFORE the subtraction
    const x87d headingTow  = m_pTowingVehicle->GetHeadingExt();
    const x87d headingSelf = GetHeadingExt();

    // Calculation of the shortest angle difference
    x87d angleDiff;
    if (headingTow > X87R((x87d)PI + headingSelf)) {
        angleDiff = X87R((X87R(headingTow - (x87d)TWO_PI)) - headingSelf);
    } else if (headingTow < X87R(headingSelf - (x87d)PI)) {
        angleDiff = X87R((X87R(headingTow + (x87d)TWO_PI)) - headingSelf);
    } else {
        angleDiff = X87R(headingTow - headingSelf);
    }
    m_fSteerAngle = (float)angleDiff;

    return returnValue;
}

// 0x6CFAC0
void CTrailer::PreRender() {
    CAutomobile::PreRender();

    // Support animation
    if (m_aCarNodes[TRAILER_MISC_A]) {
        auto* colData = CModelInfo::GetModelInfo(m_nModelIndex)->m_pColModel->m_pColData;
        if (colData->m_nNumLines > NUM_TRAILER_WHEELS && (!m_vecMoveSpeed.IsZero() || !m_vecTurnSpeed.IsZero() || !m_nFakePhysics)) {
            CMatrix mat;
            mat.Attach(RwFrameGetMatrix(m_aCarNodes[TRAILER_MISC_A]), false);

            // 0x6CFB9F..0x6CFC0B: nothing is stored to a float until the end (fadd / fmul / fcom [0x9EC] / fdiv / fsubp stay on the x87 stack), only 0x6CFC0B fst dword rounds the result
            const x87d avgSupportRatio = ((x87d)m_supportRatios[1] + m_supportRatios[0]) * (x87d)0.5; // 0x6CFB9F fld [0x9E4] / fadd [0x9E0]
            // 0x6CFBC1 fcom [0x9EC] / test ah,0x41 / jne: replaced by the towed ratio only for ordered avg > towed (NaN keeps avg)
            const x87d supportExtensionRatio = (avgSupportRatio > (x87d)m_fTrailerTowedRatio) ? (x87d)m_fTrailerTowedRatio : avgSupportRatio;

            const auto& supportLegLine = colData->m_pLines[NUM_TRAILER_WHEELS];

            const x87d supportTravel = supportExtensionRatio * ((x87d)supportLegLine.m_vecEnd.z - supportLegLine.m_vecStart.z);
            const x87d verticalPosRatio = (x87d)mat.GetPosition().y / supportLegLine.m_vecStart.y;

            CVector newPos = mat.GetPosition();
            const x87d targetZ = (supportTravel + supportLegLine.m_vecStart.z) * verticalPosRatio
                - ((x87d)1.0 - verticalPosRatio) * m_fFrontHeightAboveRoad;
            // 0x6CFC11 fcomp [0x9E8] / test ah,0x41 / jne: height is used only for ordered target > height (NaN keeps the rounded target)
            newPos.z = (targetZ > (x87d)m_fHeight) ? m_fHeight : (float)targetZ;

            mat.SetTranslate(newPos);
            mat.UpdateRW();
        }
    }

    // Animation for FARMTR1
    if (m_nModelIndex == MODEL_FARMTR1) {
        // ASM-S19g 0x6CFC4D: `if (rot > 2*PI) rot -= 2*PI` once (the rotation only ever decreases below that); not an fmod
        if (m_fPropRotate > TWO_PI) {
            m_fPropRotate -= TWO_PI;
        }
        // 0x6CFC72..0x6CFD06: the dot product is summed z, y, x on the x87 stack (not rounded), clamped (NaN passes through) and
        // 0x6CFD08 fmul timestep / 0x6CFD16 fsubr rot are still extended; only 0x6CFD1C fst dword rounds
        const auto& fwd = m_matrix->GetForward();
        const x87d forwardSpeed = ((x87d)m_vecMoveSpeed.z * fwd.z + (x87d)m_vecMoveSpeed.y * fwd.y) + (x87d)m_vecMoveSpeed.x * fwd.x;
        const x87d rotationSpeedFactor = forwardSpeed < 0.0 ? (x87d)0.0f : (forwardSpeed > (x87d)0.1f ? (x87d)0.1f : forwardSpeed);
        m_fPropRotate = (float)((x87d)m_fPropRotate - rotationSpeedFactor * CTimer::GetTimeStep());
        CVehicle::SetComponentRotation(m_aCarNodes[TRAILER_MISC_B], AXIS_X, m_fPropRotate, true);
    }
}

// 0x6CEEA0
bool CTrailer::GetTowHitchPos(CVector& outPos, bool bCheckModelInfo, CVehicle* vehicle) {
#ifdef NOTSA_STATEHASH
    const notsa::rr::Fr188TowScope fr188("CTrailer::GetTowHitchPos", this, vehicle, outPos); // BOOTLOG188 (log only)
#endif
    auto mi = GetVehicleModelInfo();
    outPos = mi->GetModelDummyPosition(DUMMY_TRAILER_ATTACH);

    if (vehicle && vehicle->m_nModelIndex == MODEL_TOWTRUCK) {
        return false;
    }

    if (outPos.IsZero()) {
        if (!bCheckModelInfo) {
            return false;
        }
        outPos.x = 0.0f;
        outPos.y = mi->GetColModel()->GetBoundingBox().m_vecMax.y + 1.0f;
        outPos.z = 0.5f - m_fFrontHeightAboveRoad;
        outPos = m_matrix->TransformPoint(outPos);
        return true;
    }
    outPos = m_matrix->TransformPoint(outPos);
    return true;
}

// 0x6CFD60
bool CTrailer::GetTowBarPos(CVector& outPos, bool bCheckModelInfo, CVehicle* vehicle) {
#ifdef NOTSA_STATEHASH
    const notsa::rr::Fr188TowScope fr188("CTrailer::GetTowBarPos", this, vehicle, outPos); // BOOTLOG188 (log only)
#endif
    if (!bCheckModelInfo) {
        if (m_nModelIndex != MODEL_BAGBOXA && m_nModelIndex != MODEL_BAGBOXB) {
            return false;
        }
    }

    auto mi = GetVehicleModelInfo();
    outPos.x = 0.0f;
    outPos.y = mi->GetColModel()->GetBoundingBox().m_vecMin.y - TRAILER_TOWBAR_OFFSET_Y;
    outPos.z = 0.5f - m_fFrontHeightAboveRoad;
    outPos = m_matrix->TransformPoint(outPos);
    return true;
}

// 0x6CEFB0
bool CTrailer::BreakTowLink() {
#ifdef NOTSA_STATEHASH
    notsa::rr::Tw179Scope tw179("CTrailer::BreakTowLink", this, nullptr, 0); // BOOTLOG179 (log only)
    return tw179.Ret([&]() -> bool {
#endif
    if (m_pTowingVehicle) {
        m_pTowingVehicle->m_vehicleAudio.AddAudioEvent(AE_TRAILER_DETACH, 0.0f);
    }

    if (m_pTowingVehicle) {
        CEntity::ClearReference(m_pTowingVehicle->m_pVehicleBeingTowed);
        CEntity::ClearReference(m_pTowingVehicle);
    }

    const auto status = GetStatus();
    if (status != STATUS_IS_TOWED && status != STATUS_IS_SIMPLE_TOWED) {
        return false;
    }

    SetStatus(STATUS_ABANDONED);
    return true;
#ifdef NOTSA_STATEHASH
    }()); // BOOTLOG179 (log only)
#endif
}
