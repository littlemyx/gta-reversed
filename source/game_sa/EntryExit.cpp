#include "StdInc.h"

#include "EntryExit.h"
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#endif
#include "portable/sh14log.h" // SH14 debug logs (NOTSA_STATEHASH only)
#include "portable/sh20log.h" // SH24 debug logs (NOTSA_STATEHASH only)
#include "portable/sh18log.h" // SH18 debug logs (NOTSA_STATEHASH only)
#include "EntryExitManager.h"
#include "TaskComplexGotoDoorAndOpen.h"
#include "TaskSimpleUninterruptable.h"
#include "TaskComplexFollowLeaderInFormation.h"
#include "TaskComplexFacial.h"
#include "Garages.h"
#include "PlayerPed.h"
#include "Object.h"
#include "Interior/InteriorManager_c.h"
#include "Events/EventLeaderEntryExit.h"
#include "Hud.h"
#include "Rubbish.h"

void CEntryExit::InjectHooks() {
    RH_ScopedClass(CEntryExit);
    RH_ScopedCategoryGlobal();

    RH_ScopedInstall(GenerateAmbientPeds, 0x43E8B0);
    RH_ScopedInstall(GetEntryExitToDisplayNameOf, 0x43E650);
    RH_ScopedInstall(FindValidTeleportPoint, 0x43EAF0);
    RH_ScopedInstall(IsInArea, 0x43E460);
    RH_ScopedInstall(GetPositionRelativeToOutsideWorld, 0x43EA00, {.Locked = true});
    RH_ScopedInstall(TransitionStarted, 0x43FFD0);
    RH_ScopedInstall(TransitionFinished, 0x4404A0);
    RH_ScopedInstall(RequestObjectsInFrustum, 0x43E690);
    RH_ScopedInstall(RequestAmbientPeds, 0x43E6D0);
    RH_ScopedInstall(WarpGangWithPlayer, 0x43F1F0);
    RH_ScopedInstall(ProcessStealableObjects, 0x43E990);
}

// Code based on 0x43FA00
CEntryExit::CEntryExit(
    CVector center,
    CVector entranceRange,
    float entranceAngleDeg,
    CVector exit,
    float exitAngle,
    eAreaCodes area,
    CEntryExit::eFlags flags,
    int32 skyColor,
    int32 timeOn, int32 timeOff,
    int32 numberOfPeds,
    const char* name
) :
    m_nFlags{(uint16)flags}, // Set here, this way we can directly use the flag fields instead of using the enum
    m_recEntrance{
        center.x - entranceRange.x / 2.f,
        center.y - entranceRange.y / 2.f,
        center.x + entranceRange.x / 2.f,
        center.y + entranceRange.y / 2.f,
    },
    m_vecExitPos{ exit.x, exit.y, exit.z + 1.f }, // exe 0x43FB5A: only z is offset
    m_nArea{ area },
    m_nNumberOfPeds{ (uint8)numberOfPeds },
    m_fExitAngle{ exitAngle },
    m_nSkyColor{ (uint8)skyColor },
    m_fEntranceZ{ center.z + 1.f },
    m_fEntranceAngleRad{ DegreesToRadians(entranceAngleDeg) }
{
    // exe 0x43FA54-0x43FA8B: the burglary window first (0, 24), then the unknown-burglary coin flip (`rand() < 0x3FFF`, one rand call only when the flag is set) overrides with (0, 0)
    m_nTimeOn  = (uint8)timeOn;
    m_nTimeOff = (uint8)timeOff;
    if (bBurglaryAccess) {
        m_nTimeOn  = 0;
        m_nTimeOff = 24;
    }
    const auto shRc0 = SH14_LS_ON() ? SH_RC14() : 0ull; const bool shRolled = bUnknownBurglary;
#ifdef NOTSA_STATEHASH
    int shDraw = -1; // SH18: the draw value itself (CGeneral::DoCoinFlip == GetRandomNumber() >= RAND_MAX / 2)
    bool shFlip = true;
    if (bUnknownBurglary) { shDraw = CGeneral::GetRandomNumber(); shFlip = shDraw >= RAND_MAX / 2; }
    static int shOrd = 0;
    SH18_EE("E", "ord=%d name=%.8s center=%.9g,%.9g,%.9g exit=%.9g,%.9g,%.9g flags=%04x burglaryAccess=%d unknownBurglary=%d on=%d off=%d draw=%d flip=%d r0=%llu r1=%llu", shOrd++, name ? name : "-", (double)center.x, (double)center.y, (double)center.z, (double)exit.x, (double)exit.y, (double)exit.z, (unsigned)flags, (int)bBurglaryAccess, (int)bUnknownBurglary, (int)timeOn, (int)timeOff, shDraw, (int)shFlip, shRc0, SH18_RC());
#else
    const bool shFlip = bUnknownBurglary ? CGeneral::DoCoinFlip() : true;
#endif
    SH14_LS("X", "name=%.8s flags=%04x burglaryAccess=%d unknownBurglary=%d on=%d off=%d rolled=%d flip=%d r0=%llu r1=%llu", name ? name : "-", (unsigned)flags, (int)bBurglaryAccess, (int)bUnknownBurglary, (int)timeOn, (int)timeOff, (int)shRolled, (int)shFlip, shRc0, SH_RC14());
    if (bUnknownBurglary && !shFlip) {
        m_nTimeOn  = 0;
        m_nTimeOff = 0;
    }

    if (CEntryExitManager::ms_bBurglaryHousesEnabled || !bBurglaryAccess) {
        bEnableAccess = true;
    }

    if (name) {
        strncpy(m_szName, name, std::size(m_szName)); // exe 0x43FB8C: strncpy(…, 8), an 8 character name is not terminated (strcpy_s aborted on it)
    } else {
        m_szName[0] = 0;
    }
}

// 0x43EA90
bool IsTeleportPointValid(const CVector& origin, const CVector& target) {
    return !CWorld::TestSphereAgainstWorld(target, 0.35f, nullptr, true, true, true, true, true, false)
        && CWorld::GetIsLineOfSightClear(origin, target, true, true, false, true, true, false, false);
}

// 0x43E8B0
void CEntryExit::GenerateAmbientPeds(const CVector& posn) {
    CPopulation::bInPoliceStation = false;
    if (CGame::currArea == eAreaCodes::AREA_CODE_NORMAL_WORLD) {
        CPopulation::NumberOfPedsInUseInterior = 0;
        float exitAngle = DegreesToRadians(ms_spawnPoint->m_fExitAngle);
        CPopulation::CreateWaitingCoppers(posn, exitAngle);
    } else {
        constexpr const char* PoliceStationEnExNames[]{ "POLICE1", "POLICE2", "POLICE3", "POLICE4" };
        CPopulation::bInPoliceStation = rng::any_of(PoliceStationEnExNames, [this](auto&& n) { return _stricmp(m_szName, n) == 0; });
        const int32 numPedsToSpawn = (int8)(m_pLink ? m_pLink->m_nNumberOfPeds : m_nNumberOfPeds); // exe movsx byte [+0x36]
        CPopulation::NumberOfPedsInUseInterior = numPedsToSpawn;
        CPopulation::PopulateInterior(numPedsToSpawn, posn);
    }
}

// 0x43E650
CEntryExit* CEntryExit::GetEntryExitToDisplayNameOf() {
    if (ms_spawnPoint->m_nArea == eAreaCodes::AREA_CODE_NORMAL_WORLD || !HasNameSet()) {
        return nullptr;
    }
    if (m_nArea == eAreaCodes::AREA_CODE_NORMAL_WORLD) {
        return this; // exe 0x43E664: area 0 skips the stack lookup and returns this (not nullptr)
    }
    // TODO: Probably inlined from `CEntryExitManager`
    // exe 0x43E671-0x43E67F: stack[posn - 1] == spawnPoint -> stack[posn - 2] (port returned stack[posn], one past the top / out of bounds)
    if (   CEntryExitManager::ms_entryExitStackPosn > 1
        && CEntryExitManager::ms_entryExitStack[CEntryExitManager::ms_entryExitStackPosn - 1] == ms_spawnPoint
    ) {
        return CEntryExitManager::ms_entryExitStack[CEntryExitManager::ms_entryExitStackPosn - 2];
    }
    return this;
}

// 0x43EA00
// TODO: `_asm` shouldn't be removed, because the caller `EntryExitManager::GetPositionRelativeToOutsideWorld`
// uses it as well (and without reserving `edx` it is going to crash)
void CEntryExit::GetPositionRelativeToOutsideWorld(CVector& outPos) {
#ifndef NOTSA_PORTABLE
    _asm { push edx };
#endif

    const auto enex = GetLinkedOrThis(); // this = GetLinkedOrThis();
    if (enex->m_nArea != eAreaCodes::AREA_CODE_NORMAL_WORLD) {
        // exe 0x43EA00-0x43EA84: (centre + outPos) - exit, NOT outPos + (centre - exit). The centre X and the sums X / Y stay unrounded on the x87 stack
        // (only the final difference is stored); the centre Y / Z and the Z sum are float temporaries.
        const auto& r   = m_recEntrance;
        const x87d  cx  = ((x87d)r.right + (x87d)r.left) * (x87d)0.5f;
        const float cy  = (float)(((x87d)r.bottom + (x87d)r.top) * (x87d)0.5f);
        const x87d  sx  = cx + (x87d)outPos.x;
        const x87d  sy  = (x87d)cy + (x87d)outPos.y;
        const float sz  = (float)((x87d)m_fEntranceZ + (x87d)outPos.z);
        outPos.x = (float)(sx - (x87d)enex->m_vecExitPos.x);
        outPos.y = (float)(sy - (x87d)enex->m_vecExitPos.y);
        outPos.z = (float)((x87d)sz - (x87d)enex->m_vecExitPos.z);
    }

#ifndef NOTSA_PORTABLE
    _asm { pop edx };
#endif
}

// Return center of entrance rect
CVector CEntryExit::GetPosition() const {
    return CVector{ m_recEntrance.GetCenter(), m_fEntranceZ };
}

CVector2D CEntryExit::GetPosition2D() const {
    return CVector2D{ m_recEntrance.GetCenter() };
}

// Returns the matrix with which `rectEntrance`'s points were calculated.
CMatrix CEntryExit::GetRectEntranceMatrix() const {
    CMatrix mat;
    mat.SetRotateZ(m_fEntranceAngleRad);
    mat.GetPosition() = GetPosition();
    return mat;
}

bool CEntryExit::IsVisibleByTime() const {
    return CClock::GetIsTimeInRange(m_nTimeOn, m_nTimeOff);
}

// Transforms a point into the entrance rect
CVector CEntryExit::TransformEntrancePoint(const CVector& point) const {
    return GetRectEntranceMatrix().TransformPoint(point - GetPosition());
}

// 0x43EAF0
void CEntryExit::FindValidTeleportPoint(CVector& outTeleportPoint) {
    outTeleportPoint = ms_spawnPoint->m_vecExitPos;

    if (!CWorld::TestSphereAgainstWorld(outTeleportPoint, 0.35f, nullptr, true, true, true, true, true, false)) {
        return;
    }
    
    // Test 2 * 8 spheres around the spawn point, and return whichever
    // doesn't collide with the world and the line of sight between it and `outPoint` is clear
    for (auto r : { 1.25f, 2.f }) { // Test with 2 ranges
        constexpr auto NumTestPoints{ 8 };
        for (auto i = 0; i < NumTestPoints; i++) {
            // exe 0x43EB60-0x43EBB6: i * 2pi * 0.125 stays unrounded; cos * r + base is ONE float rounding (port rounded cos*r first)
            const x87d rot = (x87d)i * (x87d)TWO_PI * (x87d)0.125f;
            const CVector point{
                (float)(X87R(x87::cos(rot) * (x87d)r) + (x87d)outTeleportPoint.x),
                (float)(X87R(x87::sin(rot) * (x87d)r) + (x87d)outTeleportPoint.y),
                outTeleportPoint.z
            };
            if (IsTeleportPointValid(outTeleportPoint, point)) {
                outTeleportPoint = point;
                return;
            }
        }
    }
}

bool CEntryExit::HasNameSet() const {
    return m_szName[0] != 0;
}

const CRect& CEntryExit::GetEntranceRect() const {
    return m_recEntrance;
}

uint8 CEntryExit::GetMyOrLinkedArea() const {
    return m_pLink ? m_pLink->m_nArea : m_nArea;
}

// 0x43E460
bool CEntryExit::IsInArea(const CVector& position) {
    // exe 0x43E48A: unrotated iff the angle compares equal to 0 (NaN takes the rotated path)
    CVector2D point{ position };
    if (m_fEntranceAngleRad != 0.f) {
        // exe 0x43E4FC-0x43E5A8: centre = (r - l) * 0.5 + l / (top - bottom) * 0.5 + bottom (NOT (r + l) * 0.5), the Z of the vector is NOT offset,
        // the rotated vector is rounded to float and the centre added afterwards (second rounding)
        const auto& r = m_recEntrance;
        const auto  cx = (float)(((x87d)r.right - (x87d)r.left) * (x87d)0.5f + (x87d)r.left);
        const auto  cy = (float)(((x87d)r.top - (x87d)r.bottom) * (x87d)0.5f + (x87d)r.bottom);
        CMatrix mat;
        mat.SetRotateZ(m_fEntranceAngleRad); // position (0, 0, 0)
        const auto rot = mat.TransformPoint({ position.x - cx, position.y - cy, position.z });
        point = { rot.x + cx, rot.y + cy };
    }
    // the Z test is always on the ORIGINAL position.z (exe 0x43E5E4: fld [edi+8])
    return m_recEntrance.IsPointInside(point) && std::abs(position.z - m_fEntranceZ) < 1.0f;
}

// 0x43FFD0
bool CEntryExit::TransitionStarted(CPed* ped) {
    if (   !bEnableAccess
        || CEntryExitManager::ms_exitEnterState != 0
        || !IsVisibleByTime()
    ) {
        return false;
    }

    // If ped in vehicle check if enex accepts it
    if (ped->bInVehicle) {
        if (ped->m_pVehicle->m_pHandlingData->m_bIsBig) { // Move before the IsAuto or Bike check
            return false; // No big vehicles allowed :(
        }

        switch (ped->m_pVehicle->m_nVehicleType) {
        case eVehicleType::VEHICLE_TYPE_AUTOMOBILE: {
            if (!bCarsAndAircraft) {
                return false;
            }
            break;
        }
        case eVehicleType::VEHICLE_TYPE_BIKE: {
            if (!bBikesAndMotorcycles) {
                return false;
            }
            break;
        }
        default: // Nothing else is disallowed - TODO: Uncomment this, I want my Rhino in CJ's house
            return false;
        }
    } else if (bDisableExit) {
        return false;
    }

    if (m_pLink) {
        ms_spawnPoint = m_pLink;
        m_pLink->m_pLink = this;
    } else {
        ms_spawnPoint = this;
    }

    const auto spawnPointExitToUs{ ms_spawnPoint->m_vecExitPos - GetPosition() };

    if (!ped->AsPlayer()->CanPlayerStartMission()) {
        return false;
    }

    bEnteredWithoutExit = true;
    ms_pDoor            = nullptr;

    ped->bCanExitCar    = false;

    const auto AddPedScriptCommand = [ped](auto* task) {
        ped->GetEventGroup().Add(CEventScriptCommand{
            TASK_PRIMARY_PRIMARY,
            task,
            false
        });
    };

    if (bUnknownPairing || bFoodDateFlag || ped->bInVehicle) {
        if (spawnPointExitToUs.Magnitude() > 10.f) { // exe 0x4403E5: Magnitude (sqrt) compare, not squared
            ms_bWarping = true;
        }
    } else {
        ms_bWarping = spawnPointExitToUs.Magnitude() > 10.f; // exe 0x44014A: Magnitude (sqrt) compare, not squared

        const auto spawnPointExitToUsDir = Normalized(spawnPointExitToUs);

        const auto SetupFixedCamera = [this](CVector lookAtDir) {
            // 0x44031A
            auto fixedModePos = GetPosition() - lookAtDir * 3.f;
            fixedModePos.z += 1.f;
            TheCamera.SetCamPositionForFixedMode(fixedModePos, {});
            TheCamera.TakeControlNoEntity(GetPosition() + lookAtDir, eSwitchType::JUMPCUT, 1);
        };


        { const auto sh24p = GetPosition(); const auto sh24c = ped->GetPosition(); SH24_DROW("X enex pos=%.9g,%.9g,%.9g bits=%08x,%08x,%08x spawnPointExitToUs=%.9g,%.9g,%.9g bits=%08x,%08x,%08x dir=%.9g,%.9g,%.9g warping=%d ped=%.9g,%.9g,%.9g", (double)sh24p.x, (double)sh24p.y, (double)sh24p.z, notsa::rr::Sh7Bits(sh24p.x), notsa::rr::Sh7Bits(sh24p.y), notsa::rr::Sh7Bits(sh24p.z), (double)spawnPointExitToUs.x, (double)spawnPointExitToUs.y, (double)spawnPointExitToUs.z, notsa::rr::Sh7Bits(spawnPointExitToUs.x), notsa::rr::Sh7Bits(spawnPointExitToUs.y), notsa::rr::Sh7Bits(spawnPointExitToUs.z), (double)spawnPointExitToUsDir.x, (double)spawnPointExitToUsDir.y, (double)spawnPointExitToUsDir.z, (int)ms_bWarping, (double)sh24c.x, (double)sh24c.y, (double)sh24c.z); }
        if (const auto door = CEntryExitManager::FindNearestDoor(*this, 10.f)) {
            // 0x4401AB

            AddPedScriptCommand(new CTaskComplexGotoDoorAndOpen(door));
            ms_pDoor = door;

            SetupFixedCamera(Normalized(CVector{ CVector2D{door->GetPosition()} - GetPosition2D(), 0.f }));
        } else {
            // 0x440246
            if (ms_bWarping) {
                bUnknownPairing = true;
                return true;
            }
            AddPedScriptCommand(new CTaskComplexGotoDoorAndOpen(GetPosition(), GetPosition() + spawnPointExitToUsDir * 4.f));
            // exe 0x4402F9 falls through into the fixed camera code of the door branch (0x440309): same camera takeover, looking along the (3D) exit direction
            SetupFixedCamera(spawnPointExitToUsDir);
        }
    }

    CPad::GetPad()->bPlayerOnInteriorTransition = true;
    if (!ped->bInVehicle) {
        AddPedScriptCommand(new CTaskSimpleUninterruptable);
    }

    return true;
}

// 0x4404A0
bool CEntryExit::TransitionFinished(CPed* ped) {
    const CVector spawnPos = ms_spawnPoint->m_vecExitPos;

    if (const auto entity = ped->GetEntityThatThisPedIsHolding()) {
        entity->SetAreaCode(ms_spawnPoint->m_nArea);
    }

    // Sends `CEventLeaderEntryExit` to the group of the ped (if it has one)
    const auto SendLeaderEntryExitEventToGroup = [ped]() -> bool {
        const auto group = CPedGroups::GetPedsGroup(ped);
        if (!group) {
            return false;
        }
        CEventGroupEvent groupEvent{ ped, new CEventLeaderEntryExit(ped) };
        group->GetIntelligence().AddEvent(&groupEvent);
        return true;
    };

    // Displays the name of the interior (if it has one)
    const auto DisplayEnExName = [this] {
        if (const auto enex = GetEntryExitToDisplayNameOf()) {
            CHud::SetZoneName(TheText.Get(enex->m_szName), true);
        }
    };

    if (!bUnknownPairing && !bFoodDateFlag && !ped->bInVehicle) { // 0x440503
        CColStore::AddCollisionNeededAtPosn(spawnPos);
        CIplStore::AddIplsNeededAtPosn(spawnPos);

        if (ms_bWarping) {
#ifdef NOTSA_STATEHASH
            notsa::rr::BootLog11Prio("EntryExit:m_loadingPriority=false", (int)CRenderer::m_loadingPriority, 0);
#endif
            CRenderer::m_loadingPriority = false;
            CStreaming::AddModelsToRequestList(spawnPos, STREAMING_LOADING_SCENE);
            ms_spawnPoint->RequestObjectsInFrustum();
            ThePaths.SetPathsNeededAtPosition(spawnPos);
        }

        switch (CEntryExitManager::ms_exitEnterState) {
        case EXIT_ENTER_STATE_0: { // 0x4405E8
            CEntryExitManager::SetAreaCodeForVisibleObjects();
            CEntryExitManager::ms_exitEnterState = EXIT_ENTER_STATE_1;
            CGame::currArea                      = ms_spawnPoint->m_nArea;

            SendLeaderEntryExitEventToGroup();
            return false;
        }
        case EXIT_ENTER_STATE_1: { // 0x44059B
            const auto primaryTask = ped->GetTaskManager().GetTaskPrimary(TASK_PRIMARY_PRIMARY);
            if (!primaryTask || primaryTask->GetTaskType() != TASK_COMPLEX_GOTO_DOOR_AND_OPEN) {
                TheCamera.SetFadeColour(0, 0, 0);
                TheCamera.Fade(1.f, eFadeFlag::FADE_IN);
                CEntryExitManager::ms_exitEnterState = EXIT_ENTER_STATE_2;
            }
            DisplayEnExName();
            return false;
        }
        case EXIT_ENTER_STATE_2: { // 0x44057A
            if (TheCamera.GetFading()) {
                return false;
            }
            CEntryExitManager::ms_exitEnterState = EXIT_ENTER_STATE_3;
            break;
        }
        default:
            break;
        }
    } else { // 0x440678
        switch (CEntryExitManager::ms_exitEnterState) {
        case EXIT_ENTER_STATE_0: { // 0x440AB3
            TheCamera.SetFadeColour(0, 0, 0);
            TheCamera.Fade(0.5f, eFadeFlag::FADE_IN);
            CEntryExitManager::ms_exitEnterState = EXIT_ENTER_STATE_2;

            SendLeaderEntryExitEventToGroup();
            DisplayEnExName();
            return false;
        }
        case EXIT_ENTER_STATE_2: { // 0x440A92
            if (!TheCamera.GetFading()) {
                CEntryExitManager::ms_exitEnterState = EXIT_ENTER_STATE_3;
            }
            return false;
        }
        default: { // 0x44068F
            CGame::currArea                         = ms_spawnPoint->m_nArea;
            CEntryExitManager::ms_numVisibleEntities = 0;
            break;
        }
        }
    }

    // 0x4406AD - Here the state is 3 (or something unknown)
    ped->SetAreaCode((eAreaCodes)CGame::currArea);
    if (ped->m_pVehicle && ped->bInVehicle) {
        ped->m_pVehicle->SetAreaCode((eAreaCodes)CGame::currArea);
    }
    ped->m_pEnex = CGame::currArea != AREA_CODE_NORMAL_WORLD ? this : nullptr;

    CEntryExitManager::AddEntryExitToStack(this);

    ped->bCanExitCar                                 = true;
    CPad::GetPad(0)->bPlayerOnInteriorTransition = false;

    CClothes::RebuildPlayerIfNeeded(ped->AsPlayer());

    if (bFoodDateFlag) {
        ms_spawnPoint->bEnteredWithoutExit = false;
        return true;
    }

    TheCamera.SetPosn(spawnPos);
    TheCamera.RestoreWithJumpCut();

    CAudioZones::Update(true, spawnPos);

    CWaterLevel::FindNearestWaterAndItsFlow();
    CGarages::CloseHideOutGaragesBeforeSave();
    CEntryExitManager::ResetAreaCodeForVisibleObjects();
    g_interiorMan.SetEntryExitPtr(this);
    CPopulation::RemoveAllRandomPeds();
    RequestAmbientPeds();
    CStreaming::LoadAllRequestedModels(false);
    CTimer::Suspend();

    if (CGame::currArea == AREA_CODE_NORMAL_WORLD) {
        RwCameraSetFarClipPlane(TheCamera.m_pRwCamera, CTimeCycle::FindFarClipForCoors(spawnPos)); // 0xB6F97C
    }

    ms_spawnPoint->RequestObjectsInFrustum();
    CStreaming::LoadScene(spawnPos);
    CStreaming::LoadAllRequestedModels(false);
    GenerateAmbientPeds(spawnPos);

    if (g_interiorMan.Update()) {
        CStreaming::SetLoadVehiclesInLoadScene(false);
        CStreaming::LoadScene(spawnPos);
        CStreaming::SetLoadVehiclesInLoadScene(true);
    }

    CTimer::Resume();

    CStreaming::ClearFlagForAll(STREAMING_LOADING_SCENE);

    if (ms_spawnPoint->m_nSkyColor) {
        CTimeCycle::StartExtraColour(ms_spawnPoint->m_nSkyColor - 1, false);
    } else {
        CTimeCycle::StopExtraColour(false);
    }

    CRubbish::SetVisibility(ms_spawnPoint->bUnknownInterior);

    const auto exitAngleRad = DegreesToRadians(ms_spawnPoint->m_fExitAngle);
    if (ped->bInVehicle) {
        auto* const veh = ped->m_pVehicle;

        // Move the vehicle to the spawn point
        const auto heightAboveRoad = veh->GetHeightAboveRoad();
        veh->Teleport(CVector{ spawnPos.x, spawnPos.y, (float)(((x87d)spawnPos.z - (x87d)1.0f) + (x87d)heightAboveRoad) }, false); // exe 0x4408E0-0x4408F7: z - 1 not rounded before the add
        veh->SetHeading(exitAngleRad);
    } else {
        // Move the ped to a valid position near the spawn point
        CVector teleportPos = spawnPos;
        ms_spawnPoint->FindValidTeleportPoint(teleportPos);
        ped->Teleport(teleportPos, false);

        ped->m_fCurrentRotation = exitAngleRad;
        ped->m_fAimingRotation  = exitAngleRad;
        ped->SetHeading(exitAngleRad);
    }

    TheCamera.Fade(1.f, eFadeFlag::FADE_OUT);

    CTheScripts::ClearSpaceForMissionEntity(ped->GetPosition(), ped);

    if (ms_spawnPoint->bUsedRewardEntrance) {
        CShopping::RemoveLoadedShop();
    } else if (ms_spawnPoint->bRewardInterior) {
        CShopping::LoadShop(m_szName);
        if (m_pLink) {
            bUsedRewardEntrance = true;
        }
    }

    CPopulation::ManageAllPopulation();
    CTheScripts::Process();

    if (ms_spawnPoint->bAcceptNpcGroup) {
        WarpGangWithPlayer(ped->AsPlayer());
    }

    ProcessStealableObjects(ped);

    ms_spawnPoint->bEnteredWithoutExit = false;
    if (ms_spawnPoint->bDeleteEnex) {
        CEntryExitManager::DeleteOne(CEntryExitManager::GetPool()->GetIndex(ms_spawnPoint));
    }

    ped->GetTaskManager().GetTaskSecondaryFacial()->StopAll();

    CGame::TidyUpMemory(true, true);

    return true;
}

// 0x43E6D0
void CEntryExit::RequestAmbientPeds() {
    // exe 0x43E6D8-0x43E6DD: test currArea; jne -> stream ambient peds; area == 0 (outside) -> tail-jmp RemoveDodgyPedsFromRandomSlots
    if (CGame::CanSeeOutSideFromCurrArea()) {
        CStreaming::RemoveDodgyPedsFromRandomSlots();
        return;
    }

    constexpr struct { const char* name; int32 models[TOTAL_LOADED_PEDS]; } mapping[]{
        { 
            "bar1", 
            {MODEL_BFYRI, MODEL_OFYST, MODEL_WFYST, MODEL_WMYST, MODEL_BMYRI, MODEL_BMYST, MODEL_OMOST, MODEL_OMYST} 
        },
        { 
            "strip2", 
            {MODEL_SBFYSTR, MODEL_SWFYSTR, MODEL_INVALID, MODEL_INVALID, MODEL_INVALID, MODEL_INVALID, MODEL_INVALID, MODEL_INVALID} 
        },
        { 
            "LAstrip", 
            {MODEL_VWFYST1, MODEL_VBFYST2, MODEL_VHFYST3, MODEL_INVALID, MODEL_INVALID, MODEL_INVALID, MODEL_INVALID, MODEL_INVALID} 
        },
        { 
            "MAFCAS", 
            {MODEL_BFORI, MODEL_HFYRI, MODEL_OMYRI, MODEL_WMYRI, MODEL_OFYST, MODEL_VHMYELV, MODEL_WMOST, MODEL_BMORI} 
        },
        { 
            "TRICAS", 
            {MODEL_BFYRI, MODEL_BMYRI, MODEL_HFORI, MODEL_HMORI, MODEL_WMORI, MODEL_WFYRI, MODEL_OMOST, MODEL_VBMYELV} 
        },
    };

    for (auto&& [name, models] : mapping) {
        // exe 0x43E6E8-0x43E89C: five independent _stricmp == 0 tests, every match streams (port streamed the first NON-matching entry and returned)
        if (_stricmp(name, m_szName) == 0) {
            CStreaming::StreamPedsIntoRandomSlots(models);
        }
    }
}
// 0x43E690
void CEntryExit::RequestObjectsInFrustum() const {
    CRenderer::RequestObjectsInDirection(ms_spawnPoint->m_vecExitPos, m_fExitAngle, STREAMING_LOADING_SCENE); // exe 0x43E6A4: push 0x20 (port passed 0)
}

// 0x43F1F0
void CEntryExit::WarpGangWithPlayer(CPlayerPed* player) {
    auto& grp = player->GetPlayerGroup();
    
    if (!grp.IsActive()) {
        return;
    }

    auto& ms = grp.GetMembership();

    if (!ms.IsLeader(player)) {
        return;
    }

    const auto& plyrPos = player->GetPosition();
    const auto& offsets = CTaskComplexFollowLeaderInFormation::ms_offsets.Offsets;

    size_t offsetIdx = 0;
    for (auto* const mem : ms.GetMembers()) {
        if (mem == player) {
            continue;
        }
        if (offsetIdx >= offsets.size()) { // exe 0x43F25E: no offsets left -> skip the member
            continue;
        }
        const auto& memPos = mem->GetPosition();

        // exe 0x43F267-0x43F3B6: the candidate is PLAYER pos + the formation offset (port: the member's own pos + offset),
        // at most 3 attempts per member (each consumes an offset); when an attempt fails and no offset is left, or the third
        // attempt fails, the whole function returns
        CVector memTeleportTo;
        const auto TryOffset = [&](bool third) {
            const auto& o = offsets[offsetIdx++];
            memTeleportTo = CVector{ o.x + plyrPos.x, o.y + plyrPos.y, third ? plyrPos.z + 0.f : plyrPos.z };
            return IsTeleportPointValid(plyrPos, memTeleportTo);
        };
        if (!TryOffset(false)) {
            if (offsetIdx >= offsets.size()) {
                return;
            }
            if (!TryOffset(false)) {
                if (offsetIdx >= offsets.size()) {
                    return;
                }
                if (!TryOffset(true)) {
                    return;
                }
            }
        }

        // Member heading: exe normalises (plyr - mem) in 2D and uses GetRadianAngleBetweenPoints(v, 0) + LimitRadianAngle
        CVector toPlayer{ plyrPos.x - memPos.x, plyrPos.y - memPos.y, 0.f };
        toPlayer.Normalise();
        const auto memHeading = CGeneral::LimitRadianAngle(CGeneral::GetRadianAngleBetweenPoints(toPlayer.x, toPlayer.y, 0.f, 0.f));

        // Teleport them
        mem->Teleport(memTeleportTo, false);
        mem->GetIntelligence()->FlushImmediately(false);

        // Make the member be heading towards the player
        mem->m_fCurrentRotation = mem->m_fAimingRotation = memHeading;
        mem->SetHeading(memHeading);
        mem->SetAreaCode(player->GetAreaCode());
        mem->m_pEnex = player->m_pEnex;
    }
}

// 0x43E990
void CEntryExit::ProcessStealableObjects(CPed* ped) {
    const auto helde = ped->GetEntityThatThisPedIsHolding();
    if (!helde) {
        return;
    }

    if (!helde->GetIsTypeObject()) {
        return; 
    }

    if (!helde->AsObject()->objectFlags.bIsLiftable) {
        return;
    }

    const auto heldobj = helde->AsObject();
    switch (heldobj->m_nObjectType) {
    case OBJECT_MISSION:
    case OBJECT_MISSION2:
        break;
    default: {
        if (ms_spawnPoint->GetArea() != AREA_CODE_NORMAL_WORLD) {
            if (g_interiorMan.FindStealableObjectId(heldobj) != -1) {
                g_interiorMan.SetStealableObjectStolen(heldobj, false);
            }
        } else {
            g_interiorMan.SetStealableObjectStolen(heldobj, true);
        }
        break;
    }
    }
    heldobj->SetAreaCode(ms_spawnPoint->GetArea());
}

// Initial values of the globals declared with NOTSA_GLOBAL_DECL in EntryExit.h (detached mode; ignored in address mode)
NOTSA_GLOBAL_DEF(CEntryExit, ms_spawnPoint, 0x96A7C0, (CEntryExit*), {});
