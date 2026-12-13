/*
    Plugin-SDK file
    Authors: GTA Community. See more here
    https://github.com/DK22Pac/plugin-sdk
    Do not delete this comment block. Respect others' work!
*/
#include "StdInc.h"
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#include <intrin.h>
#endif

#include "World.h"
#include "Ragdoll/IKChainManager.h"
#include "FireManager.h"
#include "CarCtrl.h"
#include "TagManager.h"
#include "Glass.h"
#include "Shadows.h"
#include "CustomBuildingDNPipeline.h"
#include "VehicleRecording.h"
#include "Garages.h"

#include "Tasks/TaskTypes/TaskComplexDestroyCar.h"
#include "Tasks/TaskTypes/TaskSimpleStandStill.h"
#include "portable/sh7log.h"
#include "portable/sh12log.h"

// CWorld::SnookerTableMax = CVector{ 2495.8525f, -1671.41f, 12.9f };
// CWorld::SnookerTableMin = CVector{ 497.7925f, -1670.4f, 13.19f };

NOTSA_GLOBAL(FilledColPointIndex, 0xB7CD7C, (uint32), {});
NOTSA_GLOBAL(gaTempSphereColPoints, 0xB9B250, (std::array<CColPoint, 32>), {});

void CWorld::InjectHooks() {
    RH_ScopedClass(CWorld);
    RH_ScopedCategoryGlobal();

    RH_ScopedInstall(Initialise, 0x5631E0);
    RH_ScopedInstall(ShutDown, 0x564050);
    RH_ScopedInstall(Add, 0x563220);
    RH_ScopedInstall(Remove, 0x563280);
    RH_ScopedInstall(StopAllLawEnforcersInTheirTracks, 0x566C10);
    RH_ScopedInstall(CallOffChaseForArea, 0x566A60);
    RH_ScopedInstall(ExtinguishAllCarFiresInArea, 0x566950);
    RH_ScopedInstall(ClearPedsFromArea, 0x5667F0);
    RH_ScopedOverloadedInstall(TestForUnusedModels, "", 0x566510, void(*)());
    RH_ScopedOverloadedInstall(TestForBuildingsOnTopOfEachOther, "Void", 0x5664A0, void(*)());
    RH_ScopedInstall(PrintCarChanges, 0x566420);
    RH_ScopedInstall(TestSphereAgainstSectorList<CPtrListDoubleLink<CPhysical*>>, 0x566140);
    RH_ScopedInstall(UseDetonator, 0x5660B0);
    RH_ScopedInstall(RemoveFallenCars, 0x565E80);
    RH_ScopedInstall(RemoveFallenPeds, 0x565CB0);
    RH_ScopedInstall(ClearCarsFromArea, 0x566610);
    RH_ScopedInstall(TriggerExplosionSectorList<CPtrListDoubleLink<CPhysical*>>, 0x567750);
    RH_ScopedInstall(Process, 0x5684A0);
    RH_ScopedInstall(ProcessLineOfSight, 0x56BA00);
    RH_ScopedInstall(ProcessLineOfSightSector, 0x56B5E0);
    RH_ScopedInstall(ProcessLineOfSightSectorList<CPtrListDoubleLink<CPhysical*>>, 0x566EE0);
    RH_ScopedInstall(ProcessVerticalLine, 0x5674E0);
    RH_ScopedInstall(ProcessVerticalLine_FillGlobeColPoints, 0x567620);
    RH_ScopedInstall(ProcessVerticalLineSector, 0x564500);
    RH_ScopedInstall(ProcessVerticalLineSector_FillGlobeColPoints, 0x564420);
    RH_ScopedInstall(ProcessVerticalLineSectorList<CPtrListDoubleLink<CPhysical*>>, 0x5632B0);
    RH_ScopedInstall(ProcessVerticalLineSectorList_FillGlobeColPoints<CPtrListDoubleLink<CPhysical*>>, 0x5636A0);
    RH_ScopedInstall(ProcessForAnimViewer, 0x5633D0);
    RH_ScopedInstall(ProcessPedsAfterPreRender, 0x563430);
    RH_ScopedInstall(ProcessAttachedEntities, 0x5647F0);
    RH_ScopedInstall(TriggerExplosion, 0x56B790);
    RH_ScopedInstall(ClearExcitingStuffFromArea, 0x56A0D0);
    RH_ScopedInstall(TestSphereAgainstWorld, 0x569E20);
    RH_ScopedInstall(RepositionOneObject, 0x569850);
    RH_ScopedInstall(FindUnsuspectingTargetPed, 0x566DA0);
    RH_ScopedInstall(FindUnsuspectingTargetCar, 0x566C90);
    RH_ScopedInstall(FindLowestZForCoord, 0x5697F0);
    RH_ScopedInstall(FindRoofZFor3DCoord, 0x569750);
    RH_ScopedInstall(FindGroundZFor3DCoord, 0x5696C0);
    RH_ScopedInstall(FindGroundZForCoord, 0x569660);
    RH_ScopedInstall(FindNearestObjectOfType, 0x5693F0);
    RH_ScopedInstall(FindMissionEntitiesIntersectingCube, 0x569240);
    RH_ScopedInstall(FindObjectsIntersectingAngledCollisionBox, 0x568FF0);
    RH_ScopedInstall(FindObjectsIntersectingCube, 0x568DD0);
    RH_ScopedInstall(FindObjectsKindaColliding, 0x568B80);
    RH_ScopedInstall(FindObjectsOfTypeInRangeSectorList<CPtrListDoubleLink<CPhysical*>>, 0x5635C0);
    RH_ScopedInstall(FindObjectsInRangeSectorList<CPtrListDoubleLink<CPhysical*>>, 0x563500);
    RH_ScopedInstall(FindPlayerSlotWithRemoteVehiclePointer, 0x563FD0);
    RH_ScopedInstall(FindPlayerSlotWithVehiclePointer, 0x564000);
    RH_ScopedInstall(FindNearestObjectOfTypeSectorList<CPtrListDoubleLink<CPhysical*>>, 0x565450);
    RH_ScopedInstall(FindMissionEntitiesIntersectingCubeSectorList<CPtrListDoubleLink<CPhysical*>>, 0x565300);
    RH_ScopedInstall(FindObjectsIntersectingAngledCollisionBoxSectorList<CPtrListDoubleLink<CPhysical*>>, 0x565200);
    RH_ScopedInstall(FindObjectsIntersectingCubeSectorList<CPtrListDoubleLink<CPhysical*>>, 0x5650E0);
    RH_ScopedInstall(FindObjectsKindaCollidingSectorList<CPtrListDoubleLink<CPhysical*>>, 0x565000);
    RH_ScopedInstall(FindObjectsOfTypeInRange, 0x564C70);
    RH_ScopedInstall(FindObjectsInRange, 0x564A20);
    RH_ScopedInstall(FindPlayerSlotWithPedPointer, 0x563FA0);
    RH_ScopedInstall(FindLodOfTypeInRange, 0x564ED0);
    RH_ScopedInstall(SprayPaintWorld, 0x565B70);
    RH_ScopedInstall(GetIsLineOfSightClear, 0x56A490);
    RH_ScopedInstall(GetIsLineOfSightSectorClear, 0x568AD0);
    RH_ScopedInstall(GetIsLineOfSightSectorListClear<CPtrListDoubleLink<CPhysical*>>, 0x564970);
    RH_ScopedInstall(SetCarsOnFire, 0x5659F0);
    RH_ScopedInstall(SetPedsChoking, 0x565800);
    RH_ScopedInstall(SetPedsOnFire, 0x565610);
    RH_ScopedInstall(SetWorldOnFire, 0x56B910);
    RH_ScopedInstall(SetAllCarsCanBeDamaged, 0x5668F0);
    RH_ScopedInstall(CallOffChaseForAreaSectorListVehicles, 0x563A80);
    RH_ScopedInstall(CallOffChaseForAreaSectorListPeds, 0x563D00);
    RH_ScopedInstall(RemoveEntityInsteadOfProcessingIt, 0x563A10);
    RH_ScopedOverloadedInstall(TestForUnusedModels<CPtrListDoubleLink<CPhysical*>>, "InputArray", 0x5639D0, void(*)(CPtrListDoubleLink<CPhysical*>&, int32*));
    RH_ScopedOverloadedInstall(TestForBuildingsOnTopOfEachOther<CPtrListDoubleLink<CPhysical*>>, "", 0x563950, void(*)(CPtrListDoubleLink<CPhysical*>&));
    RH_ScopedInstall(RemoveStaticObjects, 0x563840);
    RH_ScopedInstall(ClearScanCodes, 0x563470);
    RH_ScopedInstall(CastShadowSectorList<CPtrListDoubleLink<CPhysical*>>, 0x563390);
    RH_ScopedInstall(ResetLineTestOptions, 0x5631C0);
    RH_ScopedInstall(RepositionCertainDynamicObjects, 0x56B9C0);
    RH_ScopedInstall(CameraToIgnoreThisObject, 0x563F40);
    RH_ScopedInstall(RemoveReferencesToDeletedObject, 0x565510);
    RH_ScopedInstall(ClearForRestart, 0x564360);

    RH_ScopedInstall(GetCurrentScanCode, 0x407250);
    RH_ScopedInstall(GetSector, 0x407260);
    RH_ScopedInstall(GetRepeatSector, 0x4072A0);
    RH_ScopedInstall(GetLodPtrList, 0x4072C0);

    RH_ScopedGlobalInstall(FindPlayerCoors, 0x56E010);
    RH_ScopedGlobalInstall(FindPlayerSpeed, 0x56E090);
    RH_ScopedGlobalInstall(FindPlayerEntity, 0x56E120);
    RH_ScopedGlobalInstall(FindPlayerTrain, 0x56E160);
    RH_ScopedGlobalInstall(FindPlayerCentreOfWorld, 0x56E250);
    RH_ScopedGlobalInstall(FindPlayerCentreOfWorld_NoSniperShift, 0x56E320);
    RH_ScopedGlobalInstall(FindPlayerCentreOfWorldForMap, 0x56E400);
    RH_ScopedGlobalInstall(FindPlayerHeading, 0x56E450);
    RH_ScopedGlobalInstall(FindPlayerPed, 0x56E210);
    RH_ScopedGlobalInstall(FindPlayerVehicle, 0x56E0D0);
    RH_ScopedGlobalInstall(FindPlayerWanted, 0x56E230);
}

// 0x5631C0
void CWorld::ResetLineTestOptions() {
    bIncludeDeadPeds  = false;
    bIncludeCarTyres  = false;
    bIncludeBikers    = false;
    pIgnoreEntity     = nullptr;
    fWeaponSpreadRate = 0.0f;
}

// 0x5631E0
void CWorld::Initialise() {
    ZoneScoped;

    bDoingCarCollisions    = false;
    bNoMoreCollisionTorque = false;
    bIncludeDeadPeds       = false;
    bIncludeCarTyres       = false;
    bIncludeBikers         = false;
    bForceProcessControl   = false;
    bProcessCutsceneOnly   = false;
    bSecondShift           = false;
    pIgnoreEntity          = nullptr;
    fWeaponSpreadRate      = 0.0f;

    CIplStore::Initialise();
}

// 0x563220
void CWorld::Add(CEntity* entity) {
#ifdef NOTSA_STATEHASH
    const notsa::rr::Ml173Scope ml173("CWorld::Add", entity); // BOOTLOG173 (log only)
    notsa::rr::BootLog99Pop("add", entity); // BOOTLOG99 (log only)
#endif
    entity->UpdateRwMatrix();
    entity->UpdateRwFrame();
    entity->Add();
    if (!entity->GetIsTypeBuilding() && !entity->GetIsTypeDummy()) {
        if (!entity->GetIsStatic()) {
            entity->AsPhysical()->AddToMovingList();
        }
    }
}

// Remove entity from the world
// 0x563280
void CWorld::Remove(CEntity* entity) {
#ifdef NOTSA_STATEHASH
    const notsa::rr::Ml173Scope ml173("CWorld::Remove", entity); // BOOTLOG173 (log only)
    notsa::rr::BootLog99Pop("remove", entity); // BOOTLOG99 (log only)
    notsa::rr::BootLogIgeqPed("CWorld::Remove", entity); // BOOTLOG154 (log only)
#endif
    entity->Remove();
    if (entity->GetIsTypePhysical()) {
        entity->AsPhysical()->RemoveFromMovingList();
    }
}

// 0x5632B0
template<typename PtrListType>
bool CWorld::ProcessVerticalLineSectorList(PtrListType& ptrList, const CColLine& colLine, CColPoint& colPoint, float& maxTouchDistance, CEntity*& outEntity, bool doSeeThroughCheck, CStoredCollPoly* collPoly) {
    auto maxTouchDistanceLocal{ maxTouchDistance };

    for (auto* const entity : ptrList) {
        if (entity->IsScanCodeCurrent() || !entity->GetUsesCollision() || entity == pIgnoreEntity) {
            continue;
        }

        entity->SetCurrentScanCode();

#ifdef NOTSA_STATEHASH
        notsa::rr::g_Cross36Ent = entity;
#endif
        if (CCollision::ProcessVerticalLine(
                colLine,
                entity->GetMatrix(),
                *entity->GetColModel(),
                colPoint,
                maxTouchDistanceLocal,
                doSeeThroughCheck,
                false,
                collPoly
            )) {
            outEntity = entity;
            ms_iProcessLineNumCrossings += CCollision::ms_iProcessLineNumCrossings;
        }
#ifdef NOTSA_STATEHASH
        notsa::rr::g_Cross36Ent = nullptr;
#endif
    }

    if (maxTouchDistanceLocal < maxTouchDistance) {
        maxTouchDistance = maxTouchDistanceLocal;
        return true;
    }

    return false;
}

// inline
// debug function
// 0x563390
template<typename PtrListType>
inline void CWorld::CastShadowSectorList(PtrListType& ptrList, float xmin, float ymin, float xmax, float ymax) {
    for (auto* const entity : ptrList) {
        if (entity->IsScanCodeCurrent() || !entity->GetUsesCollision()) {
            continue;
        }
        entity->SetCurrentScanCode();

        // NOP?
    }
}

// unused
// debug function
// 0x5633D0
void CWorld::ProcessForAnimViewer() {
    for (auto* const entity : ms_listMovingEntityPtrs) {
        if (!entity->m_bRemoveFromWorld) {
            entity->UpdateAnim();
            entity->UpdateRwMatrix();
            entity->UpdateRwFrame(); // exe 0x56341A
        }
    }
}

// 0x563430
void CWorld::ProcessPedsAfterPreRender() {
    ZoneScoped;

    if (CTimer::bSkipProcessThisFrame) {
        return;
    }

    // exe 0x563444..0x56345A: no m_bRemoveFromWorld test here (peds scheduled for removal still get ProcessAfterPreRender)
    for (auto* const entity : ms_listMovingEntityPtrs) {
        if (entity->GetIsTypePed()) {
#ifdef NOTSA_STATEHASH
            notsa::rr::BootLog99Pop("ppa", entity); // BOOTLOG99 (log only): ProcessPedsAfterPreRender visit order
            const notsa::rr::Pre115Scope pre115("P", entity); // BOOTLOG115 (log only)
#endif
            entity->AsPed()->GetIntelligence()->ProcessAfterPreRender();
        }
    }
}

// 0x563470
void CWorld::ClearScanCodes() {
    const auto ProcessList = []<typename PtrListType>(PtrListType& list) {
        for (auto* const entity : list) {
            entity->SetScanCode(0);
        }
    };

    for (auto y = 0; y < MAX_SECTORS_Y; y++) {
        for (auto x = 0; x < MAX_SECTORS_X; x++) {
            auto& sector = GetSector(x, y);
            ProcessList(sector.Buildings);
            ProcessList(sector.Dummies);
        }
    }

    for (int32 y = 0; y < (int32)(MAX_REPEAT_SECTORS_Y); y++) {
        for (int32 x = 0; x < (int32)(MAX_REPEAT_SECTORS_X); x++) {
            auto& rs = GetRepeatSector(x, y);
            ProcessList(rs.Vehicles);
            ProcessList(rs.Peds);
            ProcessList(rs.Objects);
        }
    }
}

// 0x563500
template<typename PtrListType>
void CWorld::FindObjectsInRangeSectorList(PtrListType& ptrList, const CVector& point, float radius, bool b2D, int16* outCount, int16 maxCount, CEntity** outEntities) {
    const auto radiusSq = radius * radius;
    for (auto* const entity : ptrList) {
        if (entity->IsScanCodeCurrent()) {
            continue;
        }

        entity->SetCurrentScanCode();

        // exe: `fcomp radiusSq` + `test ah, 5` / `jp`: only an ordered "less" counts, so a distance EQUAL to radius^2 or a NaN one is out
        // exe 0x56354C..0x563588: the squares are summed as (dx^2 + dz^2) + dy^2 (2D: dx^2 + dy^2), not x^2 + y^2 + z^2 (a different order is 1 ulp off) (uncompiled)
        {
            const CVector pos = entity->GetPosition();
            const float   dx = point.x - pos.x, dy = point.y - pos.y;
            const float   distSq = b2D ? dx * dx + dy * dy : (dx * dx + (point.z - pos.z) * (point.z - pos.z)) + dy * dy;
            if (!(distSq < radiusSq)) {
                continue;
            }
        }

        /* Don't stop if reached max count, because of entity scan code update */
        if (*outCount < maxCount) {
            if (outEntities) {
                outEntities[*outCount] = entity;
            }
            ++*outCount;
        }
    }
}

// 0x5635C0
template<typename PtrListType>
void CWorld::FindObjectsOfTypeInRangeSectorList(uint32 modelId, PtrListType& ptrList, const CVector& point, float radius, bool b2D, int16* outCount, int16 maxCount, CEntity** outEntities) {
    // exe 0x56365E: `fcomp radiusSq` + `test ah, 5` / `jp`: strictly less (equal or NaN is out)
    const auto IsInRange = [&, radiusSq = radius * radius](CEntity* entity) {
        if (b2D) {
            return DistanceBetweenPointsSquared2D(point, entity->GetPosition()) < radiusSq;
        }
        return DistanceBetweenPointsSquared(point, entity->GetPosition()) < radiusSq;
    };

    for (auto* const entity : ptrList) {
        if (entity->IsScanCodeCurrent()) {
            continue;
        }

        entity->SetCurrentScanCode();

        if (entity->m_nModelIndex != modelId) {
            continue;
        }

        if (!IsInRange(entity)) {
            continue;
        }

        /* Don't stop if reached max count, because of entity scan code update */
        if (*outCount < maxCount) {
            if (outEntities) {
                outEntities[*outCount] = entity;
            }
            ++*outCount;
        }
    }
}

// 0x5636A0
template<typename PtrListType>
bool CWorld::ProcessVerticalLineSectorList_FillGlobeColPoints(PtrListType& ptrList, const CColLine& colLine, CEntity*& outEntity, bool doSeeThroughCheck, CStoredCollPoly* outCollPoly) {
    const auto originalLineGoingUpwards = (colLine.m_vecEnd.z - colLine.m_vecStart.z) >= 0.0f;

    auto localColLine = colLine;

    // exe 0x5636F1..0x563827: `next` is the node after the current one; after a stored hit the SAME entity is tested again (its scan code was
    // set back by one) with the line start moved just behind the hit, until it yields no further hit. Only then the next node is fetched
    // and the line is reset to the original one.
    typename PtrListType::NodeType* next = ptrList.GetNode();
    CEntity* entity{};
    bool retestEntity{};
    while (next || retestEntity) {
        if (!retestEntity) {
            entity = static_cast<CEntity*>(next->Item);
            next = next->Next;
            localColLine = colLine;
        }
        retestEntity = false;

        if (entity->IsScanCodeCurrent() || !entity->GetUsesCollision()) {
            continue;
        }

        entity->SetCurrentScanCode();

        float touchDist{ 1.f };
        CColPoint cp{};
        if (!CCollision::ProcessVerticalLine(localColLine, entity->GetMatrix(), *entity->GetColModel(), cp, touchDist, doSeeThroughCheck, false, nullptr)) {
            continue;
        }

        if (FilledColPointIndex < std::size(gaTempSphereColPoints)) {
            const float distToEnd = localColLine.m_vecEnd.z - cp.m_vecPoint.z;

            if (originalLineGoingUpwards) {
                if (distToEnd > 0.0f) {
                    entity->SetScanCode(ms_nCurrentScanCode - 1);
                    retestEntity = true;
                    gaTempSphereColPoints[FilledColPointIndex++].AssignLikeExe(cp);
                }
            } else {
                if (distToEnd < 0.0f) {
                    entity->SetScanCode(ms_nCurrentScanCode - 1);
                    retestEntity = true;
                    gaTempSphereColPoints[FilledColPointIndex++].AssignLikeExe(cp);
                }
            }

            // In any case, we shift the starting point
            if (retestEntity) {
                localColLine.m_vecStart = cp.m_vecPoint;
                localColLine.m_vecStart.z += originalLineGoingUpwards ? 0.1f : -0.1f;
            }
        }
    }

    return FilledColPointIndex > 0;
}

// 0x563840
void CWorld::RemoveStaticObjects() {
    const auto ProcessList = []<typename PtrListType>(PtrListType& list) {
        for (auto* const entity : list) {
            Remove(entity);
            delete entity;
        }
    };

    for (auto y = 0; y < MAX_SECTORS_Y; y++) {
        for (auto x = 0; x < MAX_SECTORS_X; x++) {
            auto& sector = GetSector(x, y);
            ProcessList(sector.Buildings);
            ProcessList(sector.Dummies);
            sector.Buildings.Flush();
            sector.Dummies.Flush();
        }
    }

    for (auto y = 0; y < (int32)(MAX_REPEAT_SECTORS_Y); y++) {
        for (auto x = 0; x < (int32)(MAX_REPEAT_SECTORS_X); x++) {
            ProcessList(GetRepeatSector(x, y).Objects);
        }
    }
}

// debug function
// 0x563950
template<typename PtrListType>
void CWorld::TestForBuildingsOnTopOfEachOther(PtrListType& ptrList) {
    for (typename PtrListType::NodeType *node1 = ptrList.GetNode(); node1; node1 = node1->Next) {
        // In III Mobile

        CEntity* entity1 = (CEntity*)node1->Item;
        const CVector& pos1 = entity1->GetPosition();
        int16 modelIndex1 = entity1->GetModelIndex();
        
        for (typename PtrListType::NodeType *node2 = node1->Next; node2; node2 = node2->Next) {
            CEntity* entity2 = (CEntity*)node2->Item;
            int16 modelIndex2 = entity2->GetModelIndex();
            
            if (modelIndex1 == modelIndex2) {
                const CVector& pos2 = entity2->GetPosition();
                if (fabsf(pos1.x - pos2.x) < 0.01f
                    && fabsf(pos1.y - pos2.y) < 0.01f
                    && fabsf(pos1.z - pos2.z) < 0.01f) {
                    NOTSA_LOG_WARN("Two {} at position {:4f},{:4f},{:4f}", CModelInfo::GetModelInfo(modelIndex1)->GetModelNameAsString(), pos1.x, pos1.y, pos1.z); // R* log
                }
            }
        }
    }
}

// inline
// debug function
// 0x5639D0
template<typename PtrListType>
inline void CWorld::TestForUnusedModels(PtrListType& ptrList, int32* models) {
    for (auto* const entity : ptrList) {
        if (entity->IsScanCodeCurrent()) {
            continue;
        }

        entity->SetCurrentScanCode();

        models[entity->m_nModelIndex]++;
    }
}

// 0x563A10
void CWorld::RemoveEntityInsteadOfProcessingIt(CEntity* entity) {
    if (entity->GetIsTypePed()) {
        if (FindPlayerPed() == entity) {
            Remove(entity);
        } else {
            CPopulation::RemovePed(entity->AsPed());
        }
    } else {
        Remove(entity);
        delete entity;
    }
}

// 0x563A80
void CWorld::CallOffChaseForAreaSectorListVehicles(CPtrListDoubleLink<CVehicle*>& ptrList, float x1, float y1, float x2, float y2, float minX, float minY, float maxX, float maxY) {
    for (auto* const veh : ptrList) {
        if (veh->IsScanCodeCurrent()) {
            continue;
        }

        veh->SetCurrentScanCode();
        
        if (veh == FindPlayerVehicle()) {
            continue;
        }

        const auto& pos = veh->GetPosition();

        // exe 0x563AD1..0x563B3E: strictly inside the grown area (args 6..9)
        if (!(pos.x > minX && pos.x < maxX && pos.y > minY && pos.y < maxY)) {
            continue;
        }

        if (!veh->vehicleFlags.bIsLawEnforcer) {
            continue;
        }

        // Checking the mission type
        switch (veh->m_autoPilot.m_nCarMission) {
        case eCarMission::MISSION_RAMPLAYER_FARAWAY:
        case eCarMission::MISSION_RAMPLAYER_CLOSE:
        case eCarMission::MISSION_BLOCKPLAYER_FARAWAY:
        case eCarMission::MISSION_BLOCKPLAYER_CLOSE:
        case eCarMission::MISSION_DO_DRIVEBY_FARAWAY:
        case eCarMission::MISSION_DO_DRIVEBY_CLOSE:
            break;
        default:
            continue;
        }

        veh->m_autoPilot.SetTempAction(TEMPACT_WAIT, 2'000);
        
        const auto colData = veh->GetColModel()->m_pColData;
        if (!colData || !colData->m_nNumSpheres) {
            continue;
        }

        // Checking the intersection of spheres with the region
        const auto& mat = veh->GetMatrix();
        const auto spheresIntersect = std::ranges::any_of(
            std::span(colData->m_pSpheres, colData->m_nNumSpheres),
            [&](const CColSphere& sphere) {
                const auto spherePos = mat.TransformVector(sphere.m_vecCenter);
                const auto radius = sphere.m_fRadius;
                
                return (spherePos.x + radius > x1 && spherePos.x - radius < x2) &&
                       (spherePos.y + radius > y1 && spherePos.y - radius < y2);
            }
        );

        if (!spheresIntersect) {
            continue;
        }

        // R* used a bool variable and then, after the loop they did this
        // and didn't break after the sphere has been found.

        auto& speed = veh->m_vecMoveSpeed;

        // Reset the X-component of velocity
        if (pos.x <= (x1 + x2) / 2.f) {
            speed.x = std::min(speed.x, 0.0f);
        } else {
            speed.x = std::max(speed.x, 0.0f);
        }

        // Reset the Y-component of velocity
        if (pos.y <= (y1 + y2) / 2.f) {
            speed.y = std::min(speed.y, 0.0f);
        } else {
            speed.y = std::max(speed.y, 0.0f);
        }
    }
}

// 0x563D00
void CWorld::CallOffChaseForAreaSectorListPeds(CPtrListDoubleLink<CPed*>& list, float minX, float minY, float maxX, float maxY, float /*biggerMinX*/, float /*biggerMinY*/, float /*biggerMaxX*/, float /*biggerMaxY*/) {
    for (auto* const ped : list) {
        if (ped->IsScanCodeCurrent()) {
            continue;
        }

        ped->SetCurrentScanCode();
        CPedGroup* pedGroup = CPedGroups::GetPedsGroup(ped);

        CPed* leader = pedGroup ? pedGroup->GetMembership().GetLeader() : nullptr;

        if (ped == FindPlayerPed() || leader == FindPlayerPed()) {
            continue;
        }

        auto& pos = ped->GetPosition();
        // exe 0x563D8C..0x563DF7: the area test uses the 2nd..5th arguments (the un-grown area), the last four are not read
        if (pos.x <= minX || pos.x >= maxX) {
            continue;
        }
        if (pos.y <= minY || pos.y >= maxY) {
            continue;
        }

        CTaskComplexKillPedOnFoot* taskKill = ped->GetTaskManager().Find<CTaskComplexKillPedOnFoot>(true);
        CPed* objectivePed = taskKill ? taskKill->m_target : nullptr;

        CTaskComplexDestroyCar* taskDestroy =ped->GetTaskManager().Find<CTaskComplexDestroyCar>(true);
        CVehicle* objectiveVehicle = taskDestroy ? taskDestroy->m_VehicleToDestroy : nullptr;

        // exe 0x563E43..0x563E5D: only peds that are after the player (kill-ped target is the player) or after the player's vehicle (destroy-car target
        // is the player's vehicle) are called off; everybody else is left alone
        if (objectivePed != FindPlayerPed()) {
            if (!objectiveVehicle || objectiveVehicle != FindPlayerVehicle()) {
                continue;
            }
        }

        if (!ped->IsAlive()) {
            continue;
        }

        if (ped->m_nPedType == PED_TYPE_COP) {
            FindPlayerWanted()->RemovePursuitCop(ped->AsCop());
        }

        ped->GetEventGroup().Add(CEventScriptCommand(3, new CTaskSimpleStandStill(0, true, false, 8.0f))); // exe 0x563EA7: looped
    }
}

// unused
// 0x563F20
void CWorld::HandleCollisionZoneChange(eLevelName oldZone, eLevelName newZone) {
    // NOP
}

// unused
// debug function
// 0x563F30
void CWorld::DoZoneTestForChaser(CPhysical* physical) {
    // NOP
}

// 0x563F40
bool CWorld::CameraToIgnoreThisObject(CEntity* entity) {
    if (CGarages::IsModelIndexADoor(entity->m_nModelIndex)) {
        return false;
    }

    switch (entity->AsObject()->m_pObjectInfo->m_nCameraAvoidObject) {
    case 1:
        return gCurCamColVars >= 10u;
    case 2:
        return false;
    case 3:
        return gCurCamColVars < 10u;
    default:
        return true;
    }
}

// Returns p ID (0 or 1), -1 - not found
// 0x563FA0
int32 CWorld::FindPlayerSlotWithPedPointer(void* ped) {
    for (int32 i = 0; i < MAX_PLAYERS; i++) {
        if (Players[i].m_pPed == ped) {
            return i;
        }
    }
    return -1;
}

// Returns p ID (0 or 1), -1 - not found
// 0x563FD0
int32 CWorld::FindPlayerSlotWithRemoteVehiclePointer(void* vehicle) {
    for (int32 i = 0; i < MAX_PLAYERS; i++) {
        if (Players[i].m_pRemoteVehicle == vehicle) {
            return i;
        }
    }
    return -1;
}

// Returns p ID (0 or 1); note: unlike the other `FindPlayerSlotWith*` functions the original returns 0 (NOT -1) if not found
// 0x564000
int32 CWorld::FindPlayerSlotWithVehiclePointer(CEntity* vehiclePtr) {
    for (int32 i = 0; i < MAX_PLAYERS; i++) {
        const auto* const ped = Players[i].m_pPed;
        if (ped && ped->m_pVehicle == vehiclePtr) {
            return i;
        }
    }
    return 0; // BUG?: Not -1
}

// 0x564050
// This code is mostly similar to the original
void CWorld::ShutDown() {
    CIplStore::Shutdown(); // 0x564055 (the port skipped it)

    const auto IterateLodLists = [](auto&& fn) {
        for (auto y = 0; y < MAX_LOD_PTR_LISTS_Y; y++) {
            for (auto x = 0; x < MAX_LOD_PTR_LISTS_X; x++) {
                fn(ms_aLodPtrLists[y][x], x, y, "Lod");
            }
        }
    };

    const auto IterateSectorsLists = [](auto&& fn) {
        for (auto y = 0; y < MAX_SECTORS_Y; y++) {
            for (auto x = 0; x < MAX_SECTORS_X; x++) {
                auto& sector = GetSector(x, y);
                fn(sector.Buildings, x, y, "Buildings");
                fn(sector.Dummies, x, y, "Dummies");
            }
        }
    };

    const auto IterateRepeatSectorsLists = [](auto&& fn) {
        for (auto y = 0; y < (int32)(MAX_REPEAT_SECTORS_Y); y++) {
            for (auto x = 0; x < (int32)(MAX_REPEAT_SECTORS_X); x++) {
                auto& sector = GetRepeatSector(x, y);
                fn(sector.Vehicles, x, y, "Vehicles");
                fn(sector.Peds, x, y, "Peds");
                fn(sector.Objects, x, y, "Objects");
            }
        }
    };

    // Delete entities
    {
        const auto DeleteEntitiesInList = []<typename PtrListType>(PtrListType& list, int32 x, int32 y, const char* listName) {
            for (auto* const entity : list) {
                Remove(entity);
                delete entity;
            }
        };
        IterateLodLists(DeleteEntitiesInList);
        IterateRepeatSectorsLists(DeleteEntitiesInList);
        IterateSectorsLists(DeleteEntitiesInList);
    }

    // Ensure sectors are empty
    {
        const auto MakeSureListIsEmpty = []<typename PtrListType>(PtrListType& list, int32 x, int32 y, const char* listName) {
            if (!list.IsEmpty()) {
                sprintf_s(gString, "%s overlap list %d,%d not empty\n", listName, x, y);
                list.Flush();
#ifdef _DEBUG
                NOTSA_LOG_DEBUG(gString); // Lets also print this string
#endif
            }
        };
        IterateRepeatSectorsLists(MakeSureListIsEmpty);
        IterateSectorsLists(MakeSureListIsEmpty);
    }

    ms_listMovingEntityPtrs.Flush();
    ms_listObjectsWithControlCode.Flush();

    for (auto& player : Players) {
        player.m_PlayerData.DeAllocateData();
    }
}

// 0x564360
void CWorld::ClearForRestart() {
    if (CCutsceneMgr::HasLoaded()) {
        CCutsceneMgr::DeleteCutsceneData();
    }

    CProjectileInfo::RemoveAllProjectiles();
    CObject::DeleteAllTempObjects();
    CObject::DeleteAllMissionObjects();
    CPopulation::ConvertAllObjectsToDummyObjects();

    const auto DeleteEntitiesInList = []<typename PtrListType>(PtrListType& list) {
        for (auto* const entity : list) {
            Remove(entity);
            delete entity;
        }
    };

    for (auto y = 0; y < MAX_SECTORS_Y; y++) {
        for (auto x = 0; x < MAX_SECTORS_X; x++) {
            auto& sector = GetRepeatSector(x, y);
            DeleteEntitiesInList(sector.Peds);
            DeleteEntitiesInList(sector.Vehicles);
        }
    }

    CPickups::ReInit();
    CPools::CheckPoolsEmpty();
}

// 0x564420
bool CWorld::ProcessVerticalLineSector_FillGlobeColPoints(CSector& sector, CRepeatSector& repeatSector, const CColLine& colLine, CEntity*& outEntity, bool buildings, bool vehicles, bool peds, bool objects, bool dummies, bool doSeeThroughCheck, CStoredCollPoly* outCollPoly) {
    bool bSuccess{};

    bSuccess |= buildings && ProcessVerticalLineSectorList_FillGlobeColPoints(sector.Buildings, colLine, outEntity, doSeeThroughCheck, outCollPoly);
    bSuccess |= vehicles && ProcessVerticalLineSectorList_FillGlobeColPoints(repeatSector.Vehicles, colLine, outEntity, doSeeThroughCheck, outCollPoly);
    bSuccess |= peds && ProcessVerticalLineSectorList_FillGlobeColPoints(repeatSector.Peds, colLine, outEntity, doSeeThroughCheck, outCollPoly);
    bSuccess |= objects && ProcessVerticalLineSectorList_FillGlobeColPoints(repeatSector.Objects, colLine, outEntity, doSeeThroughCheck, outCollPoly);
    bSuccess |= dummies && ProcessVerticalLineSectorList_FillGlobeColPoints(sector.Dummies, colLine, outEntity, doSeeThroughCheck, outCollPoly);

    return bSuccess;
}

// 0x564500
bool CWorld::ProcessVerticalLineSector(CSector& sector, CRepeatSector& repeatSector, const CColLine& colLine, CColPoint& outColPoint, CEntity*& outEntity, bool buildings, bool vehicles, bool peds, bool objects, bool dummies, bool doSeeThroughCheck, CStoredCollPoly* outCollPoly) {
    float max{ 1.f };

    const auto ProcessSector = [&](auto&& list) { // Wrapper to make code more readable
        ProcessVerticalLineSectorList(list, colLine, outColPoint, max, outEntity, doSeeThroughCheck, outCollPoly);
    };

    if (buildings) {
        ProcessSector(sector.Buildings);
    }
    if (vehicles) {
        ProcessSector(repeatSector.Vehicles);
    }
    if (peds) {
        ProcessSector(repeatSector.Peds);
    }
    if (objects) {
        ProcessSector(repeatSector.Objects);
    }
    if (dummies) {
        ProcessSector(sector.Dummies);
    }

    return max < 1.f;
}

// unused
// debug function
// 0x564600
void CWorld::CastShadow(float xmin, float ymin, float xmax, float ymax) {
    const int32 left   = std::max(GetSectorX(xmin), 0);
    const int32 top    = std::max(GetSectorY(ymin), 0);
    const int32 right  = std::min(GetSectorX(xmax), MAX_SECTORS_X - 1);
    const int32 bottom = std::min(GetSectorY(ymax), MAX_SECTORS_Y - 1);

    AdvanceCurrentScanCode();

    for (int32 y = top; y <= bottom; y++) {
        for (int32 x = left; x <= right; x++) {
            CastShadowSectorList(GetSector(x, y).Buildings, 0.0f, 0.0f, 0.0f, 0.0f); // 4 useless floats
        }
    }
}

// 0x5647F0
void CWorld::ProcessAttachedEntities() {
    for (int32 i = GetVehiclePool()->GetSize(); i; i--) {
        if (CVehicle* veh = GetVehiclePool()->GetAt(i - 1)) {
            if (const auto attachedTo = veh->m_pAttachedTo) {
                veh->m_pEntityIgnoredCollision = attachedTo;
                veh->PositionAttachedEntity();
                veh->UpdateRwMatrix();
                veh->UpdateRwFrame();
            }
        }
    }

    for (int32 i = GetObjectPool()->GetSize(); i; i--) {
        if (CObject* obj = GetObjectPool()->GetAt(i - 1)) {
            if (const auto attachedTo = obj->m_pAttachedTo) {
                Remove(obj);

                obj->PositionAttachedEntity();
                obj->UpdateRwMatrix();
                obj->UpdateRwFrame();
                Add(obj);
            }
        }
    }
}

// 0x564970
template<typename PtrListType>
bool CWorld::GetIsLineOfSightSectorListClear(PtrListType& ptrList, const CColLine& colLine, bool doSeeThroughCheck, bool doCameraIgnoreCheck) {
    for (auto* const entity : ptrList) {
        if (entity->IsScanCodeCurrent() || !entity->GetUsesCollision()) {
#ifdef NOTSA_STATEHASH
            notsa::rr::BootLog70Ent(entity, entity->IsScanCodeCurrent() ? "scan" : "nocol"); // BOOTLOG70 (log only)
#endif
            continue;
        }

        entity->SetCurrentScanCode();

        if (entity == pIgnoreEntity) {
#ifdef NOTSA_STATEHASH
            notsa::rr::BootLog70Ent(entity, "ignore");
#endif
            continue;
        }

        if (doCameraIgnoreCheck && CameraToIgnoreThisObject(entity)) {
#ifdef NOTSA_STATEHASH
            notsa::rr::BootLog70Ent(entity, "cam");
#endif
            continue;
        }

        if (CCollision::TestLineOfSight(colLine, entity->GetMatrix(), *entity->GetColModel(), doSeeThroughCheck, false)) {
#ifdef NOTSA_STATEHASH
            notsa::rr::BootLog70Ent(entity, "hit");
#endif
            return false;
        }
#ifdef NOTSA_STATEHASH
        notsa::rr::BootLog70Ent(entity, "miss");
#endif
    }
    return true;
}

// 0x564A20
void CWorld::FindObjectsInRange(const CVector& point, float radius, bool b2D, int16* outCount, int16 maxCount, CEntity** outEntities, bool buildings, bool vehicles, bool peds, bool objects, bool dummies) {
    AdvanceCurrentScanCode();
    *outCount = 0;
    IterateSectorsOverlappedByRect(
        { point, radius },
        [&](int32 x, int32 y) {
            const auto ProcessSector = [&]<typename PtrListType>(PtrListType& list) {
                FindObjectsInRangeSectorList(list, point, radius, b2D, outCount, maxCount, outEntities);
            };

            auto& sector = GetSector(x, y);
            auto& repeatSector = GetRepeatSector(x, y);

            if (buildings) {
                ProcessSector(sector.Buildings);
            }
            if (vehicles) {
                ProcessSector(repeatSector.Vehicles);
            }
            if (peds) {
                ProcessSector(repeatSector.Peds);
            }
            if (objects) {
                ProcessSector(repeatSector.Objects);
            }
            if (dummies) {
                ProcessSector(sector.Dummies);
            }

            return true;
        }
    );
}

// 0x564C70
void CWorld::FindObjectsOfTypeInRange(uint32 modelId, const CVector& point, float radius, bool b2D, int16* outCount, int16 maxCount, CEntity** outEntities, bool buildings, bool vehicles, bool peds, bool objects, bool dummies) {
    const int32 startSectorX = GetSectorX(point.x - radius);
    const int32 startSectorY = GetSectorY(point.y - radius);
    const int32 endSectorX = GetSectorX(point.x + radius);
    const int32 endSectorY = GetSectorY(point.y + radius);

    AdvanceCurrentScanCode();

    *outCount = 0;
    for (int32 sectorY = startSectorY; sectorY <= endSectorY; ++sectorY) {
        for (int32 sectorX = startSectorX; sectorX <= endSectorX; ++sectorX) {
            const auto ProcessSector = [&]<typename PtrListType>(PtrListType& list) {
                FindObjectsOfTypeInRangeSectorList(modelId, list, point, radius, b2D, outCount, maxCount, outEntities);
            };

            auto& sector = GetSector(sectorX, sectorY);
            auto& repeatSector = GetRepeatSector(sectorX, sectorY);

            if (buildings) {
                ProcessSector(sector.Buildings);
            }
            if (vehicles) {
                ProcessSector(repeatSector.Vehicles);
            }
            if (peds) {
                ProcessSector(repeatSector.Peds);
            }
            if (objects) {
                ProcessSector(repeatSector.Objects);
            }
            if (dummies) {
                ProcessSector(sector.Dummies);
            }
        }
    }
}

// 0x564ED0
void CWorld::FindLodOfTypeInRange(uint32 modelId, const CVector& point, float radius, bool b2D, int16* outCount, int16 maxCount, CEntity** outEntities) {
    // exe 0x564EDD..0x564F40: plain _ftol (truncation) of the float sector coordinate, no floor() (differs for coordinates below the world's west/south edge)
    const int32 startSectorX = static_cast<int32>(GetLodSectorfX(point.x - radius));
    const int32 startSectorY = static_cast<int32>(GetLodSectorfY(point.y - radius));
    const int32 endSectorX = static_cast<int32>(GetLodSectorfX(point.x + radius));
    const int32 endSectorY = static_cast<int32>(GetLodSectorfY(point.y + radius));

    AdvanceCurrentScanCode();

    *outCount = 0;
    for (int32 sectorY = startSectorY; sectorY <= endSectorY; ++sectorY) {
        for (int32 sectorX = startSectorX; sectorX <= endSectorX; ++sectorX) {
            FindObjectsOfTypeInRangeSectorList(modelId, GetLodPtrList(sectorX, sectorY), point, radius, b2D, outCount, maxCount, outEntities);
        }
    }
}

// 0x565000
template<typename PtrListType>
void CWorld::FindObjectsKindaCollidingSectorList(PtrListType& ptrList, const CVector& point, float radius, bool b2D, int16* outCount, int16 maxCount, CEntity** outEntities) {
    for (auto* const entity : ptrList) {
        if (entity->IsScanCodeCurrent()) {
            continue;
        }

        entity->SetCurrentScanCode();

        const float fRadiusToCheck = CModelInfo::GetModelInfo(entity->m_nModelIndex)->GetColModel()->GetBoundRadius() + radius;
#ifdef NOTSA_STATEHASH
        notsa::rr::BootLog9KcEnt(entity, point.x, point.y, point.z, radius, fRadiusToCheck, b2D, (int)*outCount, (int)maxCount); // BOOTLOG9 (log only)
#endif
        if (b2D) {
            if (!(DistanceBetweenPoints2D(entity->GetBoundCentre(), point) < fRadiusToCheck)) { // exe: fcompp + `test ah, 5` -> only dist < radius stores; a NaN skips
                continue;
            }
        } else {
            if (!(DistanceBetweenPoints(entity->GetBoundCentre(), point) < fRadiusToCheck)) {
                continue;
            }
        }

        // 0x5650A8: the exe stamps the scan code of every listed entity and checks the room (`*outCount < maxCount`) only here, then goes on with the next entity
        if (*outCount >= maxCount) {
            continue;
        }
        if (outEntities) {
            outEntities[*outCount] = entity;
        }
        ++*outCount;
    }
}

// 0x5650E0
template<typename PtrListType>
void CWorld::FindObjectsIntersectingCubeSectorList(PtrListType& ptrList, const CVector& min, const CVector& max, int16* outCount, int16 maxCount, CEntity** outEntities) {
    for (auto* const entity : ptrList) {
        if (entity->IsScanCodeCurrent()) {
            continue;
        }

        entity->SetCurrentScanCode();

        // 0x565126-0x565133: the exe reads the radius from the model info's col model directly (never CEntity::GetColModel's special vehicle col model); uncompiled
        const float fBoundRadius = CModelInfo::GetModelInfo(entity->m_nModelIndex)->GetColModel()->GetBoundRadius();
        const CVector pos = entity->GetPosition();

        // TODO:
        // The check below can be done using a bounding box.
        // const CVector vecOfRadius{fBoundRadius, fBoundRadius, fBoundRadius};
        // CBoundingBox bb{min - vecOfRadius, max + vecOfRadius};
        // bb.IsPointWithin(pos);

        if (pos.x + fBoundRadius >= min.x && pos.x - fBoundRadius <= max.x
            && pos.y + fBoundRadius >= min.y && pos.y - fBoundRadius <= max.y
            && pos.z + fBoundRadius >= min.z && pos.z - fBoundRadius <= max.z) {
            if (*outCount < maxCount) {
                if (outEntities) {
                    outEntities[*outCount] = entity;
                }
                ++*outCount;
            }
        }
    }
}

// 0x565200
template<typename PtrListType>
void CWorld::FindObjectsIntersectingAngledCollisionBoxSectorList(PtrListType& ptrList, const CBox& box, const CMatrix& transform, const CVector& point, int16* outCount, int16 maxCount, CEntity** outEntities) {
    for (auto* const entity : ptrList) {
        if (entity->IsScanCodeCurrent()) {
            continue;
        }

        entity->SetCurrentScanCode();

        CColSphere sphere{
            transform.InverseTransformVector(entity->GetPosition() - point),
            CModelInfo::GetModelInfo(entity->m_nModelIndex)->GetColModel()->GetBoundRadius() // 0x565262-0x565270: model info col model, not CEntity::GetColModel (special vehicle col model); uncompiled
        };
        if (CCollision::TestSphereBox(sphere, box)) {
            if (*outCount < maxCount) {
                if (outEntities) {
                    outEntities[*outCount] = entity;
                }
                ++*outCount;
            }
        }
    }
}

// 0x565300
// Man, sometimes I wonder whoever wrote this code was just drunk
// Also, seems like namespaces weren't a thing in C++03.. Well, at least to R*.
template<typename PtrListType>
void CWorld::FindMissionEntitiesIntersectingCubeSectorList(PtrListType& ptrList, const CVector& cornerA, const CVector& cornerB, int16* outCount, int16 maxCount, CEntity** outEntities, bool vehiclesList, bool pedsList, bool objectsList) {
    for (auto* const entity : ptrList) {
        if (entity->IsScanCodeCurrent()) {
            continue;
        }

        entity->SetCurrentScanCode();

        if (vehiclesList) {
            if (entity->AsVehicle()->GetCreatedBy() != eVehicleCreatedBy::MISSION_VEHICLE) {
                continue;
            }
        } else if (pedsList) {
            if (!entity->AsPed()->IsCreatedByMission()) {
                continue;
            }
        } else { // They didn't even bother to use `else if (objectsList)` here xD
            switch (entity->AsObject()->m_nObjectType) {
            case eObjectType::OBJECT_MISSION:
            case eObjectType::OBJECT_MISSION2:
                break;
            default:
                continue;
            }
        }

        // The entity's bounding sphere (centre = position, radius of the col model) has to overlap the box, tested per axis:
        // `min <= pos + r` and `pos - r <= max`. NaNs fail (`fcomp` + `test ah, 1/0x41` + `jne/jp`).
        const auto& pos = entity->GetPosition();
        // 0x56536D-0x565388: the exe reads the radius from the model info's col model directly (CModelInfo[modelIndex]->colModel), never via CEntity::GetColModel (special vehicle col model); uncompiled
        const float r   = CModelInfo::GetModelInfo(entity->m_nModelIndex)->GetColModel()->GetBoundRadius();
        if (!(r + pos.x >= cornerA.x) || !(pos.x - r <= cornerB.x)
            || !(r + pos.y >= cornerA.y) || !(pos.y - r <= cornerB.y)
            || !(r + pos.z >= cornerA.z) || !(pos.z - r <= cornerB.z)) {
            continue;
        }

        if (*outCount < maxCount) { // (there is no early exit when the buffer is full)
            if (outEntities) {
                outEntities[*outCount] = entity;
            }
            ++*outCount;
        }
    }
}

// 0x565450
template<typename PtrListType>
void CWorld::FindNearestObjectOfTypeSectorList(int32 modelId, PtrListType& ptrList, const CVector& point, float radius, bool b2D, CEntity*& outNearestEntity, float& outNearestDist) {
    for (auto* const entity : ptrList) {
        if (entity->IsScanCodeCurrent()) {
            continue;
        }

        entity->SetCurrentScanCode();

        if (entity->GetModelIndex() != modelId && modelId >= 0) {
            continue;
        }

        // exe 0x5654A2..0x5654E6: the squares are summed as (dx^2 + dz^2) + dy^2 (2D: dx^2 + dy^2), then fsqrt (a different order is 1 ulp off)
        const auto GetDistance = [&] {
            const CVector pos = entity->GetPosition();
            const float   dx = point.x - pos.x, dy = point.y - pos.y;
            if (b2D) {
                return std::sqrt(dx * dx + dy * dy);
            }
            const float dz = point.z - pos.z;
            return std::sqrt((dx * dx + dz * dz) + dy * dy);
        };

        // exe 0x5654E6: `fcom [outNearestDist]` + `test ah, 5` / `jp`: an entity replaces the current one only when STRICTLY nearer than the best distance so far
        // (the `radius` argument is not read at all: the callers pass the same variable as `outNearestDist`, which starts at the radius)
        if (const float dist = GetDistance(); dist < outNearestDist) {
            outNearestDist = dist;
            outNearestEntity = entity;
        }
    }
}

// 0x565510
void CWorld::RemoveReferencesToDeletedObject(CEntity* entity) {
    for (int32 i = GetPedPool()->GetSize(); i; i--) {
        if (CPed* ped = GetPedPool()->GetAt(i - 1)) {
            if (ped != entity) {
                ped->RemoveRefsToEntity(entity);
                if (ped->m_standingOnEntity == entity) {
                    ped->m_standingOnEntity = nullptr;
                }
            }
        }
    }

    for (int32 i = GetVehiclePool()->GetSize(); i; i--) {
        if (CVehicle* veh = GetVehiclePool()->GetAt(i - 1)) {
            if (veh != entity) {
                veh->RemoveRefsToEntity(entity);
                veh->RemoveRefsToVehicle(entity);
            }
        }
    }

    for (int32 i = GetObjectPool()->GetSize(); i; i--) {
        if (CObject* obj = GetObjectPool()->GetAt(i - 1)) {
            if (obj != entity) {
                obj->RemoveRefsToEntity(entity);
            }
        }
    }
}

// 0x565610 / 0x565800 / 0x5659F0 (and TriggerExplosion): the exe tests |pos.z - cz| < 5, |pos.x - cx| < radius, |pos.y - cy| < radius with STRICT
// comparisons on the float differences (NaN fails). The CBoundingBox min/max form is inclusive and rounds the bounds instead of the differences.
static bool IsWithinAbsBox(const CVector& pos, float cx, float cy, float cz, float radius) {
    return std::abs(pos.z - cz) < 5.f && std::abs(pos.x - cx) < radius && std::abs(pos.y - cy) < radius;
}

// 0x565610
// NOTE: Radius is treated as a cuboid with the height of 10, width and length of 2 * radius
//       Radius for `fireCreator` ped is halved
void CWorld::SetPedsOnFire(float x, float y, float z, float radius, CEntity* fireCreator) {
    for (int32 i = GetPedPool()->GetSize(); i; i--) {
        if (CPed* ped = GetPedPool()->GetAt(i - 1)) {
            float radiusForThisPed = ped == fireCreator ? radius / 2.f : radius;

            if (ped->m_nPedState != PEDSTATE_DEAD
                && !ped->bInVehicle
                && !ped->physicalFlags.bFireProof
                && !ped->m_pFire
                && IsWithinAbsBox(ped->GetPosition(), x, y, z, radiusForThisPed)) {
                // 0x5657A7: `test flags, 0x400000; je start` - a ped that is NOT invulnerable is set on fire (the port had the test inverted)
                if (!ped->physicalFlags.bInvulnerable
                    || !fireCreator
                    || fireCreator->GetIsTypePed() && fireCreator->AsPed()->IsPlayer()) {
                    gFireManager.StartFire(ped, fireCreator, 0.8f, 1, 7'000, 2);
                }
            }
        }
    }
}

// 0x565800
// NOTE: Radius is treated as a cuboid with the height of 10, width and length of 2 * radius
void CWorld::SetPedsChoking(float x, float y, float z, float radius, CEntity* gasCreator) {
    const CVector point{ x, y, z };

    for (int32 i = GetPedPool()->GetSize(); i; i--) {
        if (CPed* ped = GetPedPool()->GetAt(i - 1)) {
            if (ped->m_nPedState != PEDSTATE_DEAD
                && !ped->bInVehicle
                && !ped->physicalFlags.bFireProof
                && !ped->m_pFire
                && !ped->IsCreatedByMission()
                && IsWithinAbsBox(ped->GetPosition(), x, y, z, radius)) {
                CWeapon::GenerateDamageEvent(
                    ped,
                    gasCreator,
                    eWeaponType::WEAPON_TEARGAS,
                    1,
                    PED_PIECE_TORSO,
                    ped->GetLocalDirection(ped->GetPosition2D() - CVector2D{ x, y })
                );
            }
        }
    }
}

// 0x5659F0
// NOTE: Radius is treated as a cuboid with the height of 10, width and length of 2 * radius
void CWorld::SetCarsOnFire(CVector pos, float radius, CEntity* fireCreator) {
    for (int32 i = GetVehiclePool()->GetSize(); i; i--) {
        if (CVehicle* vehicle = GetVehiclePool()->GetAt(i - 1)) {
            if (vehicle->GetStatus() == STATUS_WRECKED) {
                continue;
            }

            if (vehicle->m_pFire) {
                continue; // Already on fire
            }

            if (vehicle->physicalFlags.bFireProof) {
                continue;
            }

            if (IsWithinAbsBox(vehicle->GetPosition(), pos.x, pos.y, pos.z, radius)) {
                gFireManager.StartFire(vehicle, fireCreator, 0.8f, 1, 7'000, 100);
            }
        }
    }
}

// 0x565B70
eSprayPaintState CWorld::SprayPaintWorld(CVector& posn, CVector& outDir, float radius, bool processTagAlphaState) {
    constexpr static int16 SPRAY_ALPHA_CHANGE = 8; // 0x8CDEF0

    CEntity* objects[15]{};
    int16 count{};
    FindObjectsInRange(posn, radius, false, &count, (uint16)std::size(objects), objects, true, false, false, false, false);
    if (count <= 0) {
        return eSprayPaintState::NOT_FOUND;
    }

    bool hasChangedAlphaTo255{}, hasFoundTag{};
    for (auto i = 0; i < count; i++) {
        auto entity = objects[i];
        if (!CTagManager::IsTag(*entity)) {
            continue;
        }

        hasFoundTag = true;

        outDir = entity->GetMatrix().GetForward(); // Must use GetMatrix to make sure the matrix is allocated

        // Note: Original code has U.B. if `processTagAlphaState` is false, because `newAlpha` isn't assigned a meaningful value
        // But the only place this function is called has set `processTagAlphaState` to true, so..
        uint8 newAlpha{ 0 };
        uint8 currAlpha = CTagManager::GetAlpha(*entity);
        if (processTagAlphaState) {
            newAlpha = (uint8)std::min<size_t>((size_t)(currAlpha + SPRAY_ALPHA_CHANGE), 255u);
        }

        if (currAlpha != 255 && newAlpha == 255) {
            hasChangedAlphaTo255 = true;
        }

        CTagManager::SetAlpha(*entity, newAlpha);
    }

    if (hasChangedAlphaTo255) {
        return eSprayPaintState::PAINTED;
    }

    return hasFoundTag ? eSprayPaintState::DISCOVERED : eSprayPaintState::NOT_FOUND;
}

// 0x565CB0
void CWorld::RemoveFallenPeds() {
    for (int32 i = GetPedPool()->GetSize(); i; i--) {
        CPed* ped = GetPedPool()->GetAt(i - 1);
        if (!ped) {
            continue;
        }

        const CVector& vecPedPos = ped->GetPosition();
        if (!(vecPedPos.z < MAP_Z_LOW_LIMIT)) { // 0x565D02: only strictly below the limit
            continue;
        }
        NOTSA_LOG_WARN("&&&&&&Another ped has fallen through the map&&&&&&&&&& {:4f} {:4f} {:4f}", vecPedPos.x, vecPedPos.y, vecPedPos.z); // R* log
        if (!ped->IsCreatedBy(ePedCreatedBy::PED_GAME) || ped->IsPlayer()) {
            CNodeAddress pathNodeAddress = ThePaths.FindNodeClosestToCoors(vecPedPos, PATH_TYPE_PED, 1000000.0f, 0, 0, 0, 0, 0);
            if (pathNodeAddress.IsValid()) {
                CVector pathNodePos = ThePaths.GetPathNode(pathNodeAddress)->GetPosition();
                pathNodePos.z += 2.0f;
                ped->Teleport(pathNodePos, false);
            } else {
                ped->SetPosn(vecPedPos.x, vecPedPos.y, -95);
            }
            ped->ResetMoveSpeed();
        } else {
            CPopulation::RemovePed(ped);
        }
    }
}

// 0x565E80
void CWorld::RemoveFallenCars() {
    for (int32 i = GetVehiclePool()->GetSize(); i; i--) {
        CVehicle* vehicle = GetVehiclePool()->GetAt(i - 1);
        if (!vehicle) {
            continue;
        }

        const CVector& vecPos = vehicle->GetPosition();
        if (!(vecPos.z < MAP_Z_LOW_LIMIT)) { // 0x565ED2: only strictly below the limit
            continue;
        }

        NOTSA_LOG_WARN("&&&&&&Another vehicle has fallen through the map&&&&&&&&&& {:4f} {:4f} {:4f}", vecPos.x, vecPos.y, vecPos.z); // R* log

        const auto ShouldWeKeepIt = [vehicle]() {
            if (vehicle->IsCreatedBy(eVehicleCreatedBy::MISSION_VEHICLE) && !vehicle->physicalFlags.bRenderScorched) {
                return true;
            }

            if (vehicle == FindPlayerVehicle()) {
                return true;
            }

            return vehicle->m_pDriver && vehicle->m_pDriver->IsPlayer();
        };

        if (ShouldWeKeepIt()) {
            CNodeAddress pathNodeAddress = ThePaths.FindNodeClosestToCoors(vecPos, PATH_TYPE_VEH, /*0x565F72: vehicle nodes, the port searched ped nodes*/ 1000000.0f, 0, 0, 0, 0, 0);
            if (pathNodeAddress.IsValid()) {
                const auto pathNodePos = ThePaths.GetPathNode(pathNodeAddress)->GetPosition();
                vehicle->Teleport(pathNodePos + CVector(0, 0, 3), true);
            } else {
                vehicle->Teleport(CVector(vecPos.x, vecPos.y, 0), true);
            }
            vehicle->ResetMoveSpeed();
        } else {
            if (!vehicle->IsCreatedBy(eVehicleCreatedBy::RANDOM_VEHICLE)) {
                if (!vehicle->IsCreatedBy(eVehicleCreatedBy::PARKED_VEHICLE)) {
                    continue;
                }
            }

            vehicle->Remove();
            if (vehicle->GetIsTypePhysical()) {
                vehicle->RemoveFromMovingList();
            }

            delete vehicle;
        }
    }
}

// 0x5660B0
void CWorld::UseDetonator(CPed* creator) {
    for (auto& veh : NOTSA_EXE_OR(GetVehiclePool()->GetAllValidReverse(), GetVehiclePool()->GetAllValid())) {
        if (veh.m_nBombOnBoard != 3) {
            continue;
        }

        if (veh.m_pWhoInstalledBombOnMe != creator) {
            continue;
        }

        veh.m_nBombOnBoard = 0;
        veh.m_wBombTimer = 500;
        veh.m_pWhoDetonatedMe = creator;
        creator->RegisterReference(reinterpret_cast<CEntity**>(&veh.m_pWhoDetonatedMe));
    }
    CProjectileInfo::RemoveDetonatorProjectiles();
}

// 0x566140
// Find first entity colliding with the sphere
template<typename PtrListType>
CEntity* CWorld::TestSphereAgainstSectorList(PtrListType& ptrList, CVector sphereCenter, float sphereRadius, CEntity* ignoreEntity, bool doCameraIgnoreCheck) {
    if (ptrList.IsEmpty()) {
        return nullptr;
    }

    CColModel      sphereColModel{};
    CCollisionData sphereColData{};

    sphereColModel.m_pColData = &sphereColData;
    sphereColModel.m_boundBox = { {-sphereRadius, -sphereRadius, -sphereRadius}, {sphereRadius, sphereRadius, sphereRadius} };
    sphereColModel.m_boundSphere = { {}, sphereRadius };

    CColSphere csphere{ {}, sphereRadius };
    sphereColData.m_nNumSpheres = 1;
    sphereColData.m_pSpheres = &csphere;

    CMatrix sphereMatrix{};
    sphereMatrix.SetTranslate(sphereCenter);

    for (auto* const entity : ptrList) {
        if (entity->IsScanCodeCurrent()) {
            continue;
        }

        entity->SetCurrentScanCode(); // exe 0x56622B: marked before the ignore / usesCollision / camera checks

        if (ignoreEntity == entity || !entity->GetUsesCollision()) {
            continue;
        }

        if (doCameraIgnoreCheck && CameraToIgnoreThisObject(entity)) {
            continue;
        }

        // exe 0x5662B5..: bound radius comes from the model info's colmodel, not from a vehicle's special colmodel
        if ((entity->GetBoundCentre() - sphereCenter).Magnitude() >= sphereRadius + entity->GetModelInfo()->GetColModel()->m_boundSphere.m_fRadius) {
            continue; // Bound spheres not colliding
        }

        CColModel& entityColModel = *entity->GetColModel();

        if (CCollision::ProcessColModels(sphereMatrix, sphereColModel, entity->GetMatrix(), entityColModel, gaTempSphereColPoints, nullptr, nullptr, false)) {
            sphereColModel.m_pColData = nullptr; // Make sure CColModel destructor doesn't try to delete our local variable
            return entity;
        }
    }

    sphereColModel.m_pColData = nullptr; // Make sure CColModel destructor doesn't try to delete our local variable
    return nullptr;
}

// unused
// debug function
// 0x566420
void CWorld::PrintCarChanges() {
    static uint32 s_aModelIndexes[110]; // 0xB7CBA8, aka MIs
    CVehiclePool* vehiclePool = GetVehiclePool();
    int32 count = vehiclePool->GetSize();

    if (count != 0) {
        for (int32 i = count - 1; i >= 0; i--) {
            CVehicle* veh = vehiclePool->GetAt(i);

            // exe 0x566450..0x566467: an empty slot or a non-automobile counts as model index 0 (it is NOT skipped)
            const uint32 MINow = (veh && veh->IsAutomobile()) ? (uint32)veh->GetModelIndex() : 0u;

            if (s_aModelIndexes[i] == MINow) {
                continue;
            }

            NOTSA_LOG_DEBUG("Car ModelIndex (slot: {}) has changed from {} into {}", i, s_aModelIndexes[i], MINow); // Delete in Mobile, R* log
            s_aModelIndexes[i] = MINow;
        }
    }
}

// unused
// debug function
// In III Mobile
void CWorld::CheckBuildingOrientations() {
    const auto ProcessList = []<typename PtrListType>(PtrListType& list) {
        for (typename PtrListType::NodeType* node = list.GetNode(); node; node = node->Next) {
            // NOP
        }
    };

    for (auto y = 0; y < MAX_SECTORS_Y; y++) {
        for (auto x = 0; x < MAX_SECTORS_X; x++) {
            auto& sector = GetSector(x, y);
            ProcessList(sector.Buildings);
        }
    }
}

// unused
// debug function
// In mobile NOP
// 0x5664A0
void CWorld::TestForBuildingsOnTopOfEachOther() {
    for (auto y = 0; y < MAX_SECTORS_Y; y++) {
        for (auto x = 0; x < MAX_SECTORS_X; x++) {
            auto& sector = GetSector(x, y);
            TestForBuildingsOnTopOfEachOther(sector.Buildings);
            TestForBuildingsOnTopOfEachOther(sector.Dummies);
        }
    }
}

// unused
// debug function
// 0x566510
void CWorld::TestForUnusedModels() {
    static int32 usageModelCounts[TOTAL_DFF_MODEL_IDS]{}; // SA uses a stack-allocated variable, but 80 kB on the stack isn't nice, so we are going to do it this way
    std::ranges::fill(usageModelCounts, 0);

    AdvanceCurrentScanCode();

    for (auto y = 0; y < MAX_SECTORS_Y; y++) {
        for (auto x = 0; x < MAX_SECTORS_X; x++) {
            auto& sector = GetSector(x, y);
            TestForUnusedModels(sector.Buildings, usageModelCounts);
            TestForUnusedModels(sector.Dummies, usageModelCounts);
        }
    }

    // In III Mobile

    // Report unused models
    for (int32 i = MODEL_VEHICLE_END; i < TOTAL_DFF_MODEL_IDS; i++) {
        if (usageModelCounts[i] == 0) {
            CBaseModelInfo* mi = CModelInfo::GetModelInfo(i);
            if (mi) {
                NOTSA_LOG_WARN("{} is not used", mi->GetModelNameAsString()); // R* log
            }
        }
    }
}

// 0x566610
void CWorld::ClearCarsFromArea(float minX, float minY, float minZ, float maxX, float maxY, float maxZ) {
    CBoundingBox box{ { minX, minY, minZ }, { maxX, maxY, maxZ } }; // NOTSA, but makes code cleaner
    for (auto& veh : GetVehiclePool()->GetAllValid()) {
        if (veh.IsBoat() && FindPlayerPed()->m_pContactEntity == &veh) {
            continue;
        }

        if (!box.IsPointWithin(veh.GetPosition())) {
            continue;
        }

        if (veh.vehicleFlags.bIsLocked || !veh.CanBeDeleted()) {
            continue;
        }

        RemoveVehicleAndItsOccupants(&veh);
    }
}

// 0x5667F0
void CWorld::ClearPedsFromArea(float minX, float minY, float minZ, float maxX, float maxY, float maxZ) {
    CBoundingBox box{ {minX, minY, minZ}, {maxX, maxY, maxZ} }; // NOTSA, but makes code cleaner
    for (auto& ped : GetPedPool()->GetAllValid()) {
        if (!ped.IsPlayer() && ped.CanBeDeleted()) {
            if (box.IsPointWithin(ped.GetPosition())) {
                CPopulation::RemovePed(&ped);
            }
        }
    }
}

// 0x5668F0
void CWorld::SetAllCarsCanBeDamaged(bool enable) {
    for (auto& veh : GetVehiclePool()->GetAllValid()) {
        veh.vehicleFlags.bCanBeDamaged = enable;
    }
}

// 0x566950
void CWorld::ExtinguishAllCarFiresInArea(CVector point, float radius) {
    for (auto& veh : GetVehiclePool()->GetAllValid()) {
        if (DistanceBetweenPointsSquared(point, veh.GetPosition()) < sq(radius)) { // exe 0x566A0A..0x566A11: strictly less (fcompp, test ah,0x41)
            veh.ExtinguishCarFire();
        }
    }
}

// 0x566A60
void CWorld::CallOffChaseForArea(float minX, float minY, float maxX, float maxY) {
    AdvanceCurrentScanCode();

    IterateSectorsOverlappedByRect(
        { minX - 10.f, minY - 10.f, maxX + 10.f, maxY + 10.f },
        [&](int32 x, int32 y) {
            auto& sector = GetRepeatSector(x, y);
            // exe 0x566B96..0x566BDB: the area and the area grown by 10 on every side (the same 4 grown values the sector range was made of)
            CallOffChaseForAreaSectorListVehicles(sector.Vehicles, minX, minY, maxX, maxY, minX - 10.f, minY - 10.f, maxX + 10.f, maxY + 10.f);
            CallOffChaseForAreaSectorListPeds(sector.Peds, minX, minY, maxX, maxY, minX - 10.f, minY - 10.f, maxX + 10.f, maxY + 10.f);
            return true;
        }
    );
}

// 0x566C10
void CWorld::StopAllLawEnforcersInTheirTracks() {
    for (auto& veh : NOTSA_EXE_OR(GetVehiclePool()->GetAllValidReverse(), GetVehiclePool()->GetAllValid())) {
        if (veh.vehicleFlags.bIsLawEnforcer) {
            veh.m_vecMoveSpeed = CVector{};
        }
    }
}

// 0x566C90
CVehicle* CWorld::FindUnsuspectingTargetCar(CVector point, CVector playerPosn) {
    float nearestDist2D = std::bit_cast<float>(0x461C3F9Au); // exe 0x566C93 (9999.9f), not FLT_MAX
    CVehicle* nearestVeh{};
    for (auto& veh : NOTSA_EXE_OR(GetVehiclePool()->GetAllValidReverse(), GetVehiclePool()->GetAllValid())) {
        if (!veh.IsCreatedBy(eVehicleCreatedBy::RANDOM_VEHICLE) || !veh.IsSubAutomobile()) {
            continue;
        }

        switch (veh.GetStatus()) {
        case eEntityStatus::STATUS_PHYSICS:
        case eEntityStatus::STATUS_SIMPLE:
            break;
        default:
            continue;
        }

        const float dist2D = DistanceBetweenPoints2D(veh.GetPosition(), point);
        if (dist2D >= nearestDist2D) {
            continue;
        }

        if (DotProduct(playerPosn - veh.GetPosition(), veh.GetForward()) <= 0.0f) {
            continue; // `point` is behind the ped
        }

        nearestVeh = &veh;
        nearestDist2D = dist2D;
    }
    return nearestVeh;
}

// 0x566DA0
CPed* CWorld::FindUnsuspectingTargetPed(CVector point, CVector playerPosn) {
    float nearestDist2D = std::bit_cast<float>(0x461C3F9Au); // exe 0x566DB6 (9999.9f), not FLT_MAX
    CPed* nearestPed{};
    for (auto& ped : NOTSA_EXE_OR(GetPedPool()->GetAllValidReverse(), GetPedPool()->GetAllValid())) {
        if (!ped.IsCreatedBy(ePedCreatedBy::PED_GAME) || !ped.IsAlive()) {
            continue;
        }

        // exe 0x566E0D..0x566E20: GANG1..GANG10 inclusive, or CIVMALE
        if (ped.m_nPedType < PED_TYPE_GANG1 || ped.m_nPedType > PED_TYPE_GANG10) {
            if (ped.m_nPedType != PED_TYPE_CIVMALE) {
                continue;
            }
        }

        // exe 0x566E26..0x566E44: a ped whose active task IS the wander task is skipped
        if (CTask* pActive = ped.GetTaskManager().GetActiveTask()) {
            if (pActive->GetTaskType() == TASK_COMPLEX_WANDER) {
                continue;
            }
        }

        const CVector pedPos = ped.GetPosition();
        const float dist2D = DistanceBetweenPoints2D(pedPos, point);
        if (dist2D >= nearestDist2D) {
            continue;
        }

        if (DotProduct(playerPosn - pedPos, ped.GetForward()) <= 0.0f) {
            continue; // `point` is behind the ped
        }

        nearestPed = &ped;
        nearestDist2D = dist2D;
    }
    return nearestPed;
}

// 0x566EE0
template<typename PtrListType>
bool CWorld::ProcessLineOfSightSectorList(PtrListType& ptrList, const CColLine& colLine, CColPoint& outColPoint, float& minTouchDistance, CEntity*& outEntity, bool doSeeThroughCheck, bool doIgnoreCameraCheck, bool doShootThroughCheck) {
    if (!ptrList.m_Head) {
        return false;
    }

    float localMinTouchDist = minTouchDistance;

    for (auto* const entity : ptrList) {
        if (entity->IsScanCodeCurrent() || entity == pIgnoreEntity) {
            continue;
        }
        // Scan code incremented at the bottom

        if (doIgnoreCameraCheck && CameraToIgnoreThisObject(entity)) {
            continue;
        }

        if (!entity->GetUsesCollision()) {
            if (!entity->GetIsTypePed()) {
                continue;
            }
            if (const auto ped = entity->AsPed(); !bIncludeBikers && !bIncludeDeadPeds) {
                continue;
            }
        }

        const auto ProcessColModel = [&](CColModel* colModel) {
            if (!colModel || !colModel->m_pColData) {
                return;
            }

            const auto colData = colModel->m_pColData;

            float makeBiggerBy{};

            if (fWeaponSpreadRate > 0.0f) {
                makeBiggerBy = (entity->GetPosition() - colLine.m_vecStart).Magnitude() * fWeaponSpreadRate;

                // Make bounding box bigger
                {
                    const CVector offsetVec{ makeBiggerBy, makeBiggerBy, makeBiggerBy };
                    colModel->m_boundBox.m_vecMin -= offsetVec;
                    colModel->m_boundBox.m_vecMax += offsetVec;
                }

                // Make spheres bigger
                colModel->m_boundSphere.m_fRadius += makeBiggerBy;

                if (colData->m_nNumSpheres) {
                    for (auto i = 0; i < colData->m_nNumSpheres; i++) {
                        colData->m_pSpheres[i].m_fRadius += makeBiggerBy;
                    }
                }
            }

#ifdef NOTSA_STATEHASH
            notsa::rr::g_Cross36Ent = entity;
#endif
#ifdef NOTSA_STATEHASH // BOOTLOG157 (log only, pure reads)
            if (notsa::rr::g_Shot157Ent) {
                notsa::rr::BootLogShotRow("los.enlarge", "makeBiggerBy,weaponSpreadRate,distToStart,minTouchIn", { makeBiggerBy, fWeaponSpreadRate, (entity->GetPosition() - colLine.m_vecStart).Magnitude(), localMinTouchDist });
            }
            const float touch157 = localMinTouchDist;
#endif
            if (CCollision::ProcessLineOfSight(
                    colLine,
                    entity->GetMatrix(),
                    *colModel,
                    outColPoint,
                    localMinTouchDist,
                    doSeeThroughCheck,
                    doShootThroughCheck
                )) {
                outEntity = entity;
                ms_iProcessLineNumCrossings += CCollision::ms_iProcessLineNumCrossings;
            }
#ifdef NOTSA_STATEHASH
            notsa::rr::g_Cross36Ent = nullptr;
            if (notsa::rr::g_Shot157Ent) { // BOOTLOG157
                notsa::rr::BootLogShotRow("los.ped.result", "touchIn,touchOut,isOutEntity", { touch157, localMinTouchDist, (int)(outEntity == entity) });
            }
#endif

            if (makeBiggerBy > 0.0f) {
                // Undo changes made to the col. model previously

                // Bounding box
                {
                    const CVector offsetVec{ makeBiggerBy, makeBiggerBy, makeBiggerBy };
                    colModel->m_boundBox.m_vecMin += offsetVec;
                    colModel->m_boundBox.m_vecMax -= offsetVec;
                }

                // Spheres
                colModel->m_boundSphere.m_fRadius -= makeBiggerBy;

                if (colData->m_nNumSpheres) {
                    for (auto i = 0; i < colData->m_nNumSpheres; i++) {
                        colData->m_pSpheres[i].m_fRadius -= makeBiggerBy;
                    }
                }
            }
        };

        switch (entity->GetType()) {
        case ENTITY_TYPE_PED: {
            const auto ped = entity->AsPed();
#ifdef NOTSA_STATEHASH
            // BOOTLOG121 NOTSA_BOOTLOG_TRACE (log only, pure reads): every ped a line-of-sight test considers
            notsa::rr::BootLog121Row(notsa::rr::BL121_TRACE, "tr.los.ped", ped, "usesCol,attached,alive,inVeh,testShotInVeh,inclBikers,inclDead", { ped->GetUsesCollision() ? 1 : 0, ped->m_pAttachedTo ? 1 : 0, ped->IsAlive() ? 1 : 0,
                ped->bInVehicle ? 1 : 0, ped->bTestForShotInVehicle ? 1 : 0, bIncludeBikers ? 1 : 0, bIncludeDeadPeds ? 1 : 0 });
#endif
#ifdef NOTSA_STATEHASH // BOOTLOG157 (log only, pure reads): every ped a line test considers, with the gate flags
            if (notsa::rr::BootLogShotActive()) notsa::rr::BootLogShotRow("los.ped", "usesCol,attached,alive,inclDead,inclBikers,testShotInVeh,gate", { (int)ped->GetUsesCollision(), (int)(ped->m_pAttachedTo != nullptr), (int)ped->IsAlive(), (int)bIncludeDeadPeds, (int)bIncludeBikers, (int)ped->bTestForShotInVehicle,
                (int)(ped->GetUsesCollision() || ped->m_pAttachedTo || (bIncludeDeadPeds && !ped->IsAlive()) || (bIncludeBikers && ped->bTestForShotInVehicle)) }, false, notsa::rr::BootLogShotWatch(ped) ? "watched" : nullptr);
#endif
            if (ped->GetUsesCollision()
                || ped->m_pAttachedTo
                || (bIncludeDeadPeds && !ped->IsAlive())
                || (bIncludeBikers && ped->bTestForShotInVehicle)) {
                const auto pedColModel = CModelInfo::GetModelInfo(entity->m_nModelIndex)->AsPedModelInfoPtr()->AnimatePedColModelSkinned(entity->GetRpClump());
#ifdef NOTSA_STATEHASH
                notsa::rr::BootLog121Sph(ped, pedColModel); // BOOTLOG121 SPH (log only)
                if (notsa::rr::BootLogShotActive() && notsa::rr::BootLogShotWatch(ped)) { // BOOTLOG157 (log only)
                    notsa::rr::BootLogShotColModel(ped, pedColModel);
                    notsa::rr::g_Shot157Ent = ped;
                }
#endif
                ProcessColModel(pedColModel);
#ifdef NOTSA_STATEHASH
                notsa::rr::g_Shot157Ent = nullptr; // BOOTLOG157
#endif
            }
            break;
        }
        case ENTITY_TYPE_VEHICLE: {
            const auto veh = entity->AsVehicle();

            // Processing the main col model
            if (veh->GetUsesCollision()) {
#ifdef NOTSA_STATEHASH
                if (notsa::rr::BootLog180Match(veh)) notsa::rr::g_Bl180Ent = veh; // BOOTLOG180 (log only)
#endif
                ProcessColModel(veh->GetColModel());
#ifdef NOTSA_STATEHASH
                notsa::rr::g_Bl180Ent = nullptr; // BOOTLOG180
#endif
            }

            // Wheel processing
            if (bIncludeCarTyres) {
                CCollisionData colData{};
                CColSphere colSpheres[6];
        
                colData.m_nNumSpheres = 6;
                colData.m_nNumBoxes = 0;
                colData.m_nNumTriangles = 0;
                colData.m_nNumLines = 0;
                colData.m_pSpheres = colSpheres;
        
                CColModel wheelCol{};
                wheelCol.m_pColData = &colData;

                if (veh->SetUpWheelColModel(&wheelCol)) {
                    CColPoint wheelCP{};
                    float wheelTouchDist = localMinTouchDist;
                    const auto& mat = veh->GetMatrix();

#ifdef NOTSA_STATEHASH
                    notsa::rr::g_Cross36Ent = entity;
                    const bool wheelHit36 = CCollision::ProcessLineOfSight(colLine, mat, wheelCol, wheelCP, wheelTouchDist, false, doShootThroughCheck);
                    notsa::rr::g_Cross36Ent = nullptr;
                    if (wheelHit36) {
#else
                    if (CCollision::ProcessLineOfSight(colLine, mat, wheelCol, wheelCP, wheelTouchDist, false, doShootThroughCheck)) {
#endif
                        ms_iProcessLineNumCrossings += CCollision::ms_iProcessLineNumCrossings;
    
                        if (wheelTouchDist < localMinTouchDist) {
                            localMinTouchDist = wheelTouchDist;
                            outColPoint.AssignLikeExe(wheelCP);
                            outEntity = entity;
                        } else {
                            // Since this col check consists only of checking the wheels
                            // if `colLine.start` is at the opposite side to the col point
                            // will mean that the `line` went thru the vehicle body
                            // which means there must be a direct hit somewhere with the vehicle's body

                            const auto lineDir = colLine.m_vecEnd - colLine.m_vecStart;
                            const auto wheelToVehCenter = wheelCP.m_vecPoint - mat.GetPosition();

                            // exe 0x567351-0x5673CC: the dot products sum (y + z) + x, not the usual z + y + x order of DotProduct
                            const auto DotRightExe = [&](const CVector& v) {
                                const auto& right = mat.GetRight();
                                return (v.y * right.y + v.z * right.z) + v.x * right.x;
                            };
                            const auto lineDirDotRight = DotRightExe(lineDir);
                            const auto wheelDotRight = DotRightExe(wheelToVehCenter);

                            bool crossesVehicleBody = false;
                            // Line begins at the left, col point is on the right or the other way around
                            if (lineDirDotRight < 0.0f && wheelDotRight > 0.0f) {
                                crossesVehicleBody = true;
                            } else if (lineDirDotRight > 0.0f && wheelDotRight < 0.0f) {
                                crossesVehicleBody = true;
                            }

                            if (crossesVehicleBody) {
                                // And the absolute angle between the `line` and the `right` direction vector is less than 45 deg.
                                // Here they're betting on the fact that the wheel is not too far away from the body itself. (which is true in case of all vanilla models)
                                // If it is, and the vehicle is small in height this might be incorrect (because the line might go over the body itself, and just hit the wheel)
                                if (std::abs(lineDirDotRight) / lineDir.Magnitude() > 0.5f) {
                                    localMinTouchDist = wheelTouchDist;
                                    outColPoint.AssignLikeExe(wheelCP);
                                    outEntity = entity;
                                }
                            }
                        }
                    }
                }
        
                wheelCol.m_pColData = nullptr; // Otherwise destructor would try to free it
            }
            break;
        }
        default: {
            if (entity->GetUsesCollision()) {
                ProcessColModel(entity->GetColModel());
            }
            break;
        }
        }

        entity->SetCurrentScanCode(); // Placed here, because the above switch has some type dependent conditions

        if (localMinTouchDist < minTouchDistance) {
            assert(outEntity); // If there was a collision there must be an entity as well!
        }
    }

    if (localMinTouchDist < minTouchDistance) {
        // assert(outNearestEntity); // If there was a collision there must be an entity as well! - Checked in the above loop already.
        minTouchDistance = localMinTouchDist;
        return true;
    }
    return false;
}

// 0x5674E0
// ProcessVerticalLine => ProcessVerticalLineSector => ProcessVerticalLineSectorList => CCollision::ProcessVerticalLine
bool CWorld::ProcessVerticalLine(const CVector& origin, float distance, CColPoint& outColPoint, CEntity*& outEntity, bool buildings, bool vehicles, bool peds, bool objects, bool dummies, bool doSeeThroughCheck, CStoredCollPoly* outCollPoly) {
    AdvanceCurrentScanCode();
    ms_iProcessLineNumCrossings = 0;
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog36Begin("vert", _ReturnAddress());
#endif

    const int32 secX = GetSectorX(origin.x), secY = GetSectorY(origin.y);
    return ProcessVerticalLineSector(
        GetSector(secX, secY),
        GetRepeatSector(secX, secY),
        CColLine{ origin, CVector{origin.x, origin.y, distance} },
        outColPoint, outEntity, buildings, vehicles, peds, objects, dummies, doSeeThroughCheck, outCollPoly
    );
}

// 0x567620
bool CWorld::ProcessVerticalLine_FillGlobeColPoints(const CVector& origin, float distance, CEntity*& outEntity, bool buildings, bool vehicles, bool peds, bool objects, bool dummies, bool doSeeThroughCheck, CStoredCollPoly* outCollPoly) {
    AdvanceCurrentScanCode();
    FilledColPointIndex = 0;

    const int32 secX = GetSectorX(origin.x), secY = GetSectorY(origin.y);
    return ProcessVerticalLineSector_FillGlobeColPoints(
        GetSector(secX, secY),
        GetRepeatSector(secX, secY),
        CColLine{ origin, CVector{origin.x, origin.y, distance} },
        outEntity, buildings, vehicles, peds, objects, dummies, doSeeThroughCheck, outCollPoly
    );
}

// 0x567750
template<typename PtrListType>
void CWorld::TriggerExplosionSectorList(PtrListType& ptrList, const CVector& point, float radius, float visibleDistance, CEntity* victim, CEntity* creator, bool processVehicleBombTimer, float damage) {
    constexpr float VEHICLE_EXPLOSION_THIS_EXPLODING_MULT = 0.2f; // 0x8CDF10
    constexpr float VEHICLE_EXPLOSION_STD_MASS = 3000.0f; // 0x8CDF0C

    for (auto* const entity : ptrList) {
        const auto entityToPointDir = (entity->GetPosition() - point);
        const auto entityToPointDist = entityToPointDir.Magnitude();

        if (entityToPointDist >= radius) {
            continue;
        }

        if (entity->GetIsTypeObject()) {
            entity->AsObject()->TryToExplode();
        }

        if (entity->physicalFlags.bExplosionProof) {
            continue;
        }

        if (entity->GetIsTypePed() && entity->AsPed()->bInVehicle) {
            continue;
        }

        if (entity->GetIsStatic()) {
            if (!entity->GetIsTypeObject()) {
                // exe 0x5679B4: a static non-object only gets woken up (no ATM / ObjectDamage part)
                if (entity->GetUsesCollision()) {
                    entity->SetIsStatic(false);
                    entity->AddToMovingList();
                }
            } else {
                const auto object = entity->AsObject();

                // exe 0x567841: `test al, dl` with al = 4 => physical flags bit 2 (bDisableCollisionForce), not bDisableTurnForce
                if (!object->physicalFlags.bDisableCollisionForce) {
                    if (visibleDistance > object->m_pObjectInfo->m_fUprootLimit || ModelIndices::IsFence1Or2(object->m_nModelIndex)) {
                        if (CGlass::IsObjectGlass(object)) {
                            CGlass::WindowRespondsToExplosion(object, point);
                        } else {
                            object->SetIsStatic(false);
                            object->AddToMovingList();

                            if (object->m_nModelIndex != ModelIndices::MI_FIRE_HYDRANT
                                || object->objectFlags.bIsExploded) {
                                if (object->GetIsTypeObject() && !object->m_pObjectInfo->m_bCausesExplosion) {
                                    object->objectFlags.bIsExploded = true;
                                }
                            } else {
                                g_fx.TriggerWaterHydrant(object->GetPosition());
                                object->objectFlags.bIsExploded = true;
                            }
                        }
                    }
                }

                // exe 0x567928: `if (model == MI_ATM && creator == FindPlayerPed()) {}` has an empty body in the exe (the ATM health hit is NOT in the exe)

                if (object->GetIsStatic()) { // exe 0x567957: static objects that were not woken up take damage
                    // exe 0x567965..0x5679AD: min(1, 2 * ((radius - dist) / radius)) * 300
                    object->ObjectDamage(std::min(1.0f, ((radius - entityToPointDist) / radius) * 2.f) * 300.f, nullptr, nullptr, creator, WEAPON_EXPLOSION);
                }
            }
        }

        if (entity->GetIsStatic() || !entity->GetUsesCollision()) {
            continue;
        }

        // exe 0x5679E8: (radius - dist) * (1 / radius) * 2, the reciprocal is a float temp (not a division)
        const float recipRadius = 1.0f / radius;
        const auto entityRelDistToRadiusEnd_Doubled = std::min(1.f, ((radius - entityToPointDist) * recipRadius) * 2.f);

        // exe 0x567A42: 1 / max(0.01, dist) and a multiplication per component (not a per-component division)
        auto impactVelocity = ExeDivide(entityToPointDir, std::max(0.01f, entityToPointDist));
        impactVelocity.z = std::max(impactVelocity.z, 0.f);

        float impactVelocityFactor = entity->m_fMass * ExeRecip(1400.f) * entityRelDistToRadiusEnd_Doubled * visibleDistance;

        switch (entity->GetType()) {
        case ENTITY_TYPE_VEHICLE: {
            const auto veh = entity->AsVehicle();

            if (auto driver = veh->m_pDriver; veh->IsSubBMX() && driver) {
                CEventKnockOffBike event{ veh, veh->m_vecMoveSpeed, impactVelocity, 0.f, 0.f, KNOCK_OFF_TYPE_EXPLOSION, 0, 0, nullptr, true, false };
                driver->GetIntelligence()->m_eventGroup.Add(&event, false);

                CWeapon::GenerateDamageEvent(
                    driver,
                    veh,
                    WEAPON_EXPLOSION,
                    NOTSA_FTOL(uint32, damage * entityRelDistToRadiusEnd_Doubled * 1100.f),
                    PED_PIECE_TORSO,
                    driver->GetLocalDirection(impactVelocity)
                );
            }

            if (entity->GetStatus() == STATUS_SIMPLE) {
                CCarCtrl::SwitchVehicleToRealPhysics(veh);
            }

            veh->InflictDamage(creator, WEAPON_EXPLOSION, entityRelDistToRadiusEnd_Doubled * damage * 1100.f, {});

            if (processVehicleBombTimer) {
                if (veh->m_wBombTimer) {
                    veh->m_wBombTimer = veh->m_wBombTimer / 10 + 1;
                }
            }

            CVector colPointPos{};
            CColPoint cp{};
            float maxTouchDist{ 100'000.f };
            if (CCollision::ProcessSphereBox(
                    CColSphere{ veh->GetMatrix().InverseTransformVector(-entityToPointDir), entityToPointDist }, // exe 0x567C56: 0x59C810 (inverse / transposed rotation), not 0x59C790
                    veh->GetColModel()->m_boundBox,
                    cp,
                    maxTouchDist
                )) {
                auto colNormal = veh->GetMatrix().TransformVector(-cp.m_vecNormal);
                // exe 0x567D71: z < -0.2 => -0.2; 0 < z < 0.2 => z + 0.2 (the port had -0.0 as the lower threshold)
                if (auto& z = colNormal.z; z >= -0.2f) {
                    if (z < 0.2f && z > 0.f) {
                        z += 0.2f;
                    }
                } else {
                    z = -0.2f;
                }

                colPointPos = veh->GetMatrix().TransformVector(cp.m_vecPoint);
                // exe 0x567DCE..0x567E22: the length is summed z, y, x (CVector::Magnitude is x, y, z)
                const auto colPointToExploPointDist = [&] {
                    const CVector d = (colPointPos + veh->GetPosition()) - point;
                    return (float)std::sqrt(((x87d)d.z * d.z + (x87d)d.y * d.y) + (x87d)d.x * d.x);
                }();

                // TODO: Document this a little better pls

                auto forceFactor = std::min(1.f, ((radius - colPointToExploPointDist) * recipRadius) * 2.f); // exe 0x567E28: * (1 / radius)
                if (entity == victim) {
                    forceFactor *= VEHICLE_EXPLOSION_THIS_EXPLODING_MULT;
                }

                forceFactor *= std::min(1.f, veh->m_fMass / VEHICLE_EXPLOSION_STD_MASS);
                forceFactor *= visibleDistance;
                // exe 0x567EB3: (n.y * s.y + n.z * s.z) + n.x * s.x, times the vehicle's mass
                const CVector colSpeed = veh->GetSpeed(colPointPos);
                if (float dot = (float)(((x87d)colNormal.y * colSpeed.y + (x87d)colNormal.z * colSpeed.z) + (x87d)colNormal.x * colSpeed.x) * veh->m_fMass; dot > forceFactor * 3.f) {
                    forceFactor = std::max(0.f, forceFactor - dot);
                }

                // exe 0x567F0B/0x567F68: `test byte [esi+0x40], 4` = bDisableCollisionForce, and CPhysical::ApplyForce(force, point, true)
                if (!veh->physicalFlags.bDisableCollisionForce) {
                    veh->ApplyForce(colNormal * forceFactor, colPointPos, true);
                }
            }

            if (veh->IsSubPlane()) {
                auto normalBackwards = -cp.m_vecNormal; // exe 0x567FC4: fchs of the colpoint normal
                auto colPos = colPointPos + veh->GetPosition();
                veh->VehicleDamage(1000.f, eVehicleCollisionComponent::DEFAULT, creator, &colPos, &normalBackwards, WEAPON_EXPLOSION);
            }

            break;
        }
        case ENTITY_TYPE_PED: {
            const auto ped = entity->AsPed();

            const auto pedLocalDir = ped->GetLocalDirection(CVector2D{ -impactVelocity.x, -impactVelocity.y }); // exe 0x568010: the direction is negated
            if (const auto attachedTo = ped->m_pAttachedTo; attachedTo && attachedTo->GetIsTypeVehicle() && attachedTo->GetStatus() == STATUS_WRECKED) {
                CPedDamageResponseCalculator pedDamageResponseCalculator{ creator, 1000.f, WEAPON_EXPLOSION, PED_PIECE_TORSO, false };

                CEventDamage eventDamage{ creator, CTimer::GetTimeInMS(), WEAPON_EXPLOSION, PED_PIECE_TORSO, static_cast<uint8>(pedLocalDir), false, !!ped->bInVehicle }; // exe 0x568079: (flags >> 8) & 1 = bInVehicle
                if (eventDamage.AffectsPed(ped)) {
                    pedDamageResponseCalculator.ComputeDamageResponse(ped, eventDamage.m_damageResponse, true);
                } else {
                    eventDamage.m_damageResponse.m_bDamageCalculated = true;
                }

                ped->GetIntelligence()->m_eventGroup.Add(&eventDamage, false);
            } else {
                if (!attachedTo) {
                    impactVelocityFactor = std::min(impactVelocityFactor, ped->m_fMass / 4.f);
                    // exe 0x568147: (iy * vy + iz * vz) + ix * vx, times the mass
                    if (const float dot = (float)(((x87d)impactVelocity.y * ped->m_vecMoveSpeed.y + (x87d)impactVelocity.z * ped->m_vecMoveSpeed.z) + (x87d)impactVelocity.x * ped->m_vecMoveSpeed.x) * ped->m_fMass; dot > 2.f * impactVelocityFactor) {
                        impactVelocityFactor = std::max(0.f, impactVelocityFactor - dot);
                    }

                    impactVelocity *= impactVelocityFactor;

                    if (ped->bIsStanding && ped->GetUsesCollision()) {
                        ped->bIsStanding = false;
                        impactVelocity.z += 4.f;
                    } else {
                        impactVelocity.z += CTimer::GetTimeStep() * ped->m_fMass * ExeRecip(125.f); // exe 0x5681D0: the raw ms_fTimeStep (0xB7CB5C), not GetTimeStepInMS
                    }

                    ped->ApplyMoveForce(impactVelocity);
                }

                CPedDamageResponseCalculator pedDamageResponseCalculator{ creator, entityRelDistToRadiusEnd_Doubled * 250.f, WEAPON_EXPLOSION, PED_PIECE_TORSO, false };

                CEventDamage eventDamage{ creator, CTimer::GetTimeInMS(), WEAPON_EXPLOSION, PED_PIECE_TORSO, (uint8)pedLocalDir, false, !!ped->bInVehicle }; // exe 0x568237: (flags >> 8) & 1 = bInVehicle
                if (eventDamage.AffectsPed(ped)) {
                    pedDamageResponseCalculator.ComputeDamageResponse(ped, eventDamage.m_damageResponse, true);
                } else {
                    eventDamage.m_damageResponse.m_bDamageCalculated = true;
                }

                ped->GetIntelligence()->m_eventGroup.Add(&eventDamage, false);

                if (creator && creator->GetIsTypePed()) {
                    CCrime::ReportCrime(ped->m_nPedType == PED_TYPE_COP ? CRIME_DAMAGE_COP_CAR : CRIME_DAMAGE_CAR, ped, creator->AsPed()); // exe 0x5682F5: the VICTIM's ped type
                }
            }
            break;
        }
        case ENTITY_TYPE_OBJECT: {
            if (!entity->physicalFlags.bDisableZ && !entity->physicalFlags.bDisableCollisionForce) {
                if (impactVelocity.z < 0.1f) {
                    impactVelocity.z = 0.2f;
                }

                if (const auto dot = DotProduct(entity->m_vecMoveSpeed, impactVelocity) * entity->m_fMass; dot > 4.f * impactVelocityFactor) {
                    impactVelocityFactor = std::max(0.f, impactVelocityFactor - dot);
                }
                impactVelocity *= impactVelocityFactor;
                entity->ApplyMoveForce(impactVelocity);

                impactVelocity *= std::min(1.f, entity->m_fTurnMass / entity->m_fMass);
                entity->ApplyTurnForce(impactVelocity, { 0.f, 0.f, entity->GetColModel()->m_boundSphere.m_fRadius / 2.f });
            }

            entity->AsObject()->ObjectDamage(entityRelDistToRadiusEnd_Doubled * 300.f, nullptr, nullptr, creator, WEAPON_EXPLOSION);
            break;
        }
        }
    }
}

// 0x5684A0
void CWorld::Process() {
    ZoneScoped;
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLogMain("WorldProcessEntry");
    notsa::rr::BootLog43World(); // BOOTLOG43 (log only)
    notsa::rr::BootLog45Row("W"); // BOOTLOG45 (log only)
    struct P45End { ~P45End() { notsa::rr::BootLog45Row("X"); } } p45end; // BOOTLOG45: X rows at every return of CWorld::Process (log only)
    notsa::rr::BootLogMovSnap("W:entry"); notsa::rr::BootLogMovNear("W:entry"); // BOOTLOG158 (log only)
    notsa::rr::BootLog173Snap("W:entry"); struct Ml173End { ~Ml173End() { notsa::rr::BootLog173Snap("W:exit"); } } ml173end; // BOOTLOG173 (log only)
    const notsa::rr::Mov158SnapEnd mov158end{ "W:exit" };
    notsa::rr::BootLog165Tree("W:entry"); const notsa::rr::Fl165TreeEnd fl165end; // BOOTLOG165 (log only)
    notsa::rr::BootLog177Pools("W:entry"); // BOOTLOG177 (log only)
    notsa::rr::BootLog182Frame(); // BOOTLOG182 (log only)
    const notsa::rr::Po185Frame po185; // BOOTLOG185 (log only): pool counts at entry and exit
#endif

    constexpr float WORLD_PLAYER_SHIFT_DAMPING = 0.707f; // 0x8CDEEC (the float 0.707, not sqrt(2) / 2)

    const auto IterateMovingList = [&](auto&& fn) {
        for (auto* const entity : ms_listMovingEntityPtrs) {
            fn(entity);
        }
    };

    IterateMovingList([&](CPhysical* entity) {
        if (entity->GetIsTypePed()) {
            GetEventGlobalGroup()->AddEventsToPed(entity->AsPed());
        }
    });

    for (auto&& [i, group] : rngv::enumerate(CPedGroups::ms_groups)) {
        if (CPedGroups::ms_activeGroups[i]) { // exe 0x5684E0: `cmp byte [0xC098E0 + i], 0`
            GetEventGlobalGroup()->AddEventsToGroup(&group);
        }
    }

    CInformFriendsEventQueue::Process();
    CInformGroupEventQueue::Process();

    GetEventGlobalGroup()->Flush(false);

    if ((CTimer::m_FrameCounter % 64) == 0) {
        CReferences::PruneAllReferencesInWorld();
    }

#ifdef NOTSA_STATEHASH
    notsa::rr::BootLogWorld();
    notsa::rr::BootLog15ObjAll("W");
#endif
    if (bProcessCutsceneOnly && CCutsceneMgr::ms_running) {
        for (auto* obj : CCutsceneMgr::ms_pCutsceneObjects) {
            if (obj && !obj->m_pCollisionList.IsEmpty()) {
                obj->UpdateAnim();
                obj->ProcessControl();
                obj->ProcessCollision();
                obj->UpdateRwMatrix();
                obj->UpdateRwFrame();
            }
        }
        return;
    }

    IterateMovingList([&](CEntity* entity) {
        if (!entity->m_bRemoveFromWorld) {
            entity->UpdateAnim();
        }
    });

    // Process moving entities (And possibly remove them from the world)
    {
        ZoneScopedN("Process moving entities");

        const auto DoProcessMovingEntity = [&](CEntity* entity) {
            if (entity->m_bRemoveFromWorld) {
#ifdef NOTSA_STATEHASH
                notsa::rr::BootLogMovRow("proc.removeFromWorld", entity, "", {}); // BOOTLOG158 (log only)
#endif
                if (entity->GetIsTypePed()) {
                    if (FindPlayerPed() == entity) {
                        Remove(entity);
                    } else {
                        CPopulation::RemovePed(entity->AsPed());
                    }
                } else {
                    Remove(entity);
                    delete entity;
                }
            } else {
                {
#ifdef NOTSA_STATEHASH
                    notsa::rr::BootLogProc(entity);
                    notsa::rr::BootLogStaticPC(entity);
#endif
                    SH_VMX("pre_processcontrol", "post_processcontrol", entity);
#ifdef NOTSA_STATEHASH
                    notsa::rr::BootLog15Obj(entity, "B");
                    notsa::rr::BootLog18Ent(entity, "ProcessControl before");
                    notsa::rr::BootLogMovRow("proc.before", entity, "forceCtl,isStaticGet", { (int)bForceProcessControl, (int)entity->GetIsStatic() }); // BOOTLOG158 (log only)
#endif
#ifdef NOTSA_STATEHASH
                    { const notsa::rr::Rr162EntScope rr162{ bForceProcessControl ? "W:ProcessControl.postponed" : "W:ProcessControl", entity }; // BOOTLOG162 (log only)
#endif
                    entity->ProcessControl();
#ifdef NOTSA_STATEHASH
                    }
                    notsa::rr::BootLog15Obj(entity, "A");
                    notsa::rr::BootLog171Stage(entity, "ctl.after"); // BOOTLOG171 (log only)
                    notsa::rr::BootLog18Ent(entity, "ProcessControl after");
                    notsa::rr::BootLogMovRow("proc.after", entity, "forceCtl,isStaticGet", { (int)bForceProcessControl, (int)entity->GetIsStatic() }); // BOOTLOG158 (log only)
#endif
                }
                if (entity->GetIsStatic()) {
                    entity->AsPhysical()->RemoveFromMovingList();
                }
            }
        };

#ifdef NOTSA_STATEHASH
        notsa::rr::Probe("pre_control");
        notsa::rr::BootLog18Poll("W:pre_control"); notsa::rr::BootLogMovSnap("W:pre_control");
        notsa::rr::BootLog165Moving(); // BOOTLOG165 (log only)
#endif
#ifdef NOTSA_STATEHASH
        notsa::rr::BootLog171Pass("ctl"); // BOOTLOG171 (log only)
#endif
        IterateMovingList(DoProcessMovingEntity);
#ifdef NOTSA_STATEHASH
        notsa::rr::BootLog171Pass("ctl.postponed"); // BOOTLOG171 (log only)
        notsa::rr::Probe("post_control1");
        notsa::rr::BootLog18Poll("W:post_control1"); notsa::rr::BootLogMovSnap("W:post_control1");
#endif
        bForceProcessControl = true;
        IterateMovingList([&](CEntity* entity) {
            if (entity->GetWasPostponed()) {
                DoProcessMovingEntity(entity);
            }
        });
        bForceProcessControl = false;
    }
#ifdef NOTSA_STATEHASH
    notsa::rr::Probe("post_control2");
    notsa::rr::BootLog18Poll("W:post_control2"); notsa::rr::BootLogMovSnap("W:post_control2");
#endif

    for (auto* const obj : ms_listObjectsWithControlCode) {
#ifdef NOTSA_STATEHASH
        notsa::rr::BootLog15Obj(obj, "P");
#endif
#ifdef NOTSA_STATEHASH
        { const notsa::rr::Rr162EntScope rr162{ "W:ProcessControlLogic", obj }; // BOOTLOG162 (log only)
#endif
        obj->ProcessControlLogic();
#ifdef NOTSA_STATEHASH
        }
#endif
#ifdef NOTSA_STATEHASH
        notsa::rr::BootLog15Obj(obj, "Q");
#endif
    }

    g_LoadMonitor.StartTimer(eLoadType::COLLISION);
    if (CReplay::Mode == MODE_PLAYBACK) {
        ZoneScopedN("Update entity RW");

        IterateMovingList([&](CEntity* entity) {
            entity->SetIsInSafePosition(true);
            entity->UpdateRwMatrix();
            entity->UpdateRwFrame();
        });
    } else {
        // Process collision
        {
            ZoneScopedN("Process collision");

            const auto ProcessMovingEntityCollision = [](CEntity* entity) {
                SH12_SAFE("ent_check", entity);
#ifdef NOTSA_STATEHASH
                notsa::rr::BootLog15Obj(entity, entity->GetIsInSafePosition() ? "K_safe" : "K");
#endif
#ifdef NOTSA_STATEHASH
                notsa::rr::BootLogMovRow("coll.pass", entity, "safe,bNoMoreCollisionTorque", { (int)entity->GetIsInSafePosition(), (int)bNoMoreCollisionTorque }); // BOOTLOG158 (log only)
#endif
                if (!entity->GetIsInSafePosition()) {
#ifdef NOTSA_STATEHASH
                    notsa::rr::BootLog18Ent(entity, "ProcessCollision before");
#endif
                    entity->ProcessCollision();
                    entity->UpdateRwMatrix();
                    entity->UpdateRwFrame();
#ifdef NOTSA_STATEHASH
                    notsa::rr::BootLog18Ent(entity, "ProcessCollision after");
                    notsa::rr::BootLog171Stage(entity, "coll.after"); // BOOTLOG171 (log only)
#endif
                    SH12_SAFE("ent_after_processcollision", entity);
#ifdef NOTSA_STATEHASH
                    notsa::rr::BootLog15Obj(entity, "k");
#endif
                }
            };

            const auto ProcessMovingEntityCollisions = [&] {
                IterateMovingList(ProcessMovingEntityCollision);
            };

            SH12_PASS("pre_collision"); SH12_SAFEALL("before_collision_passes");
            bNoMoreCollisionTorque = false;
            SH12_PASS("coll0");
#ifdef NOTSA_STATEHASH
            notsa::rr::BootLog171Pass("coll0"); // BOOTLOG171 (log only)
#endif
            ProcessMovingEntityCollisions();
            SH12_SAFEALL("after_coll0");
#ifdef NOTSA_STATEHASH
            notsa::rr::Probe("coll0");
            notsa::rr::BootLog18Poll("W:coll0"); notsa::rr::BootLogMovSnap("W:coll0");
#endif
            bNoMoreCollisionTorque = true;

            // Process entities a few more times..
            for (auto i = 0; i < 4; i++) {
                SH12_PASS(i == 0 ? "coll1" : i == 1 ? "coll2" : i == 2 ? "coll3" : "coll4");
#ifdef NOTSA_STATEHASH
                notsa::rr::BootLog171Pass(i == 0 ? "coll1" : i == 1 ? "coll2" : i == 2 ? "coll3" : "coll4"); // BOOTLOG171 (log only)
#endif
                ProcessMovingEntityCollisions();
                SH12_SAFEALL(i == 0 ? "after_coll1" : i == 1 ? "after_coll2" : i == 2 ? "after_coll3" : "after_coll4");
#ifdef NOTSA_STATEHASH
                notsa::rr::Probe(i == 0 ? "coll1" : i == 1 ? "coll2" : i == 2 ? "coll3" : "coll4");
                notsa::rr::BootLog18Poll(i == 0 ? "W:coll1" : i == 1 ? "W:coll2" : i == 2 ? "W:coll3" : "W:coll4"); notsa::rr::BootLogMovSnap(i == 0 ? "W:coll1" : i == 1 ? "W:coll2" : i == 2 ? "W:coll3" : "W:coll4");
#endif
            }

            // Mark entities as `stuck` if they're still in unsafe positions
            SH12_PASS("stuck");
#ifdef NOTSA_STATEHASH
            notsa::rr::BootLog171Pass("stuck"); // BOOTLOG171 (log only)
#endif
            IterateMovingList([&](CEntity* entity) {
                SH12_SAFE("stuck_check", entity);
                if (!entity->GetIsInSafePosition()) {
                    entity->SetIsStuck(true);

                    entity->ProcessCollision();
                    entity->UpdateRwMatrix();
                    entity->UpdateRwFrame();
#ifdef NOTSA_STATEHASH
                    notsa::rr::BootLog171Stage(entity, "stuck.after"); // BOOTLOG171 (log only)
#endif
                    SH12_SAFE("stuck_after_processcollision", entity);

                    if (!entity->GetIsInSafePosition()) {
                        entity->SetIsStuck(true);
                    }
                }
            });
        }

        // Process "Shift" (Not sure what that is)
        {
            ZoneScopedN("Process shift");

            bSecondShift = false;
#ifdef NOTSA_STATEHASH
            notsa::rr::BootLog171Pass("shift1"); // BOOTLOG171 (log only)
#endif

            IterateMovingList([&](CEntity* entity) {
                if (!entity->GetIsInSafePosition()) {
                    entity->ProcessShift();
                    entity->UpdateRwMatrix();
                    entity->UpdateRwFrame();
#ifdef NOTSA_STATEHASH
                    notsa::rr::BootLog171Stage(entity, "shift1.after"); // BOOTLOG171 (log only)
#endif

                    if (!entity->GetIsInSafePosition()) {
                        entity->SetIsStuck(true);
                    }
                }
            });

            bSecondShift = true;
#ifdef NOTSA_STATEHASH
            notsa::rr::BootLog171Pass("shift2"); // BOOTLOG171 (log only)
#endif

            IterateMovingList([&](CEntity* entity) {
                if (!entity->GetIsInSafePosition()) {
                    entity->ProcessShift();
                    entity->UpdateRwMatrix();
                    entity->UpdateRwFrame();
#ifdef NOTSA_STATEHASH
                    notsa::rr::BootLog171Stage(entity, "shift2.after"); // BOOTLOG171 (log only)
#endif

                    if (!entity->GetIsInSafePosition()) {
                        entity->SetIsStuck(true);

                        if (entity->TreatAsPlayerForCollisions()) {
                            NOTSA_LOG_DEBUG("STUCK: Final Step: Player Entity {} Is Stuck", entity->GetModelIndex()); // R* log
                            const auto physical = entity->AsPhysical();
                            // exe 0x568952: pow(0.707f, ms_fTimeStep) (the raw time step, NOT GetTimeStepInMS), the pow result stays unrounded for the three multiplies
                            const auto damping = x87::pow(X87W((x87d)WORLD_PLAYER_SHIFT_DAMPING), X87W((x87d)CTimer::GetTimeStep())); // 53-bit CRT pow result, kept unrounded
                            physical->m_vecMoveSpeed.x = (float)(X87R(damping * physical->m_vecMoveSpeed.x));
                            physical->m_vecMoveSpeed.y = (float)(X87R(damping * physical->m_vecMoveSpeed.y));
                            physical->m_vecMoveSpeed.z = (float)(X87R(damping * physical->m_vecMoveSpeed.z));
                            physical->ApplyMoveSpeed();
                            physical->ApplyTurnSpeed();
                        }
                    }
                }
            });
        }
    }
    g_LoadMonitor.EndTimer(eLoadType::COLLISION);
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog171Pass("after"); // BOOTLOG171 (log only)
#endif

    CVehicleRecording::SaveOrRetrieveDataForThisFrame();
    g_ikChainMan.Update(CTimer::GetTimeStepInSeconds());
    ProcessAttachedEntities();

    IterateMovingList([&](CEntity* entity) {
        if (entity->GetIsTypePed()) {
            const auto ped = entity->AsPed();
            ped->GetIntelligence()->ProcessAfterProcCol();
            if (const auto attachedTo = ped->m_pAttachedTo) {
                ped->m_pEntityIgnoredCollision = attachedTo;
                ped->PositionAttachedPed();
                ped->UpdateRwMatrix();
                ped->UpdateRwFrame();
            }
        }
    });

    CMessages::Process();

    for (auto&& [i, p] : rngv::enumerate(Players)) {
        if (p.m_pPed) {
            p.Process((uint32)i);
        }
    }

    CPedScriptedTaskRecord::Process();
    CPedGroups::Process();

    switch (CTimer::GetFrameCounter() % 8) {
    case 1: RemoveFallenPeds(); break;
    case 5: RemoveFallenCars(); break;
    }
}

// 0x568AD0
bool CWorld::GetIsLineOfSightSectorClear(CSector& sector, CRepeatSector& repeatSector, const CColLine& colLine, bool buildings, bool vehicles, bool peds, bool objects, bool dummies, bool doSeeThroughCheck, bool doIgnoreCameraCheck) {
    const auto ProcessSectorList = [&]<typename PtrListType>(PtrListType& list, bool doIgnoreCamCheckForThisSector) {
        return GetIsLineOfSightSectorListClear(list, colLine, doSeeThroughCheck, doIgnoreCamCheckForThisSector);
    };
    return (!buildings || ProcessSectorList(sector.Buildings, false))
        && (!vehicles  || ProcessSectorList(repeatSector.Vehicles, false))
        && (!peds      || ProcessSectorList(repeatSector.Peds, false))
        && (!objects   || ProcessSectorList(repeatSector.Objects, doIgnoreCameraCheck))
        && (!dummies   || ProcessSectorList(sector.Dummies, false));
}

// 0x568B80
void CWorld::FindObjectsKindaColliding(const CVector& point, float radius, bool b2D, int16* outCount, int16 maxCount, CEntity** outEntities, bool buildings, bool vehicles, bool peds, bool objects, bool dummies) {
    AdvanceCurrentScanCode();
    *outCount = 0;
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog9KcBegin(point.x, point.y, point.z, radius, b2D, (int)maxCount, (int)ms_nCurrentScanCode, GetSectorX(point.x - radius), GetSectorY(point.y - radius), GetSectorX(point.x + radius), GetSectorY(point.y + radius), buildings, vehicles, peds, objects, dummies); // BOOTLOG9 (log only)
#endif
    IterateSectorsOverlappedByRect(
        { point, radius },
        [&](int32 x, int32 y) {
#ifdef NOTSA_STATEHASH
            notsa::rr::BootLog9KcSector(x, y);
#endif
            const auto ProcessSector = [&]<typename PtrListType>(PtrListType& list) {
                FindObjectsKindaCollidingSectorList(list, point, radius, b2D, outCount, maxCount, outEntities);
            };

            auto& sector = GetSector(x, y);
            auto& repeatSector = GetRepeatSector(x, y);

            if (buildings) {
                ProcessSector(sector.Buildings);
            }
            if (vehicles) {
                ProcessSector(repeatSector.Vehicles);
            }
            if (peds) {
                ProcessSector(repeatSector.Peds);
            }
            if (objects) {
                ProcessSector(repeatSector.Objects);
            }
            if (dummies) {
                ProcessSector(sector.Dummies);
            }

            return true;
        }
    );
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog9KcEnd((int)*outCount);
#endif
}

// 0x568DD0
void CWorld::FindObjectsIntersectingCube(const CVector& cornerA, const CVector& cornerB, int16* outCount, int16 maxCount, CEntity** outEntities, bool buildings, bool vehicles, bool peds, bool objects, bool dummies) {
    const int32 startSectorX = GetSectorX(cornerA.x);
    const int32 startSectorY = GetSectorY(cornerA.y);
    const int32 endSectorX = GetSectorX(cornerB.x);
    const int32 endSectorY = GetSectorY(cornerB.y);

    AdvanceCurrentScanCode();

    *outCount = 0;
    for (int32 sectorY = startSectorY; sectorY <= endSectorY; ++sectorY) {
        for (int32 sectorX = startSectorX; sectorX <= endSectorX; ++sectorX) {
            const auto ProcessSector = [&]<typename PtrListType>(PtrListType& list) {
                FindObjectsIntersectingCubeSectorList(list, cornerA, cornerB, outCount, maxCount, outEntities);
            };

            auto& sector = GetSector(sectorX, sectorY);
            auto& repeatSector = GetRepeatSector(sectorX, sectorY);

            // TODO: Could add `&& maxCount >= *outCount` to all but the first `if`
            //       Reason being that once `outEntities` is filled up there's no
            //       no need to keep scanning for entities.
            if (buildings) {
                ProcessSector(sector.Buildings);
            }
            if (vehicles) {
                ProcessSector(repeatSector.Vehicles);
            }
            if (peds) {
                ProcessSector(repeatSector.Peds);
            }
            if (objects) {
                ProcessSector(repeatSector.Objects);
            }
            if (dummies) {
                ProcessSector(sector.Dummies);
            }
        }
    }
}

// 0x568FF0
void CWorld::FindObjectsIntersectingAngledCollisionBox(const CBox& box, const CMatrix& transform, const CVector& point, float x1, float y1, float x2, float y2, int16* outCount, int16 maxCount, CEntity** outEntities, bool buildings, bool vehicles, bool peds, bool objects, bool dummies) {
    const int32 startSectorX = GetSectorX(x1);
    const int32 startSectorY = GetSectorY(y1);
    const int32 endSectorX = GetSectorX(x2);
    const int32 endSectorY = GetSectorY(y2);

    AdvanceCurrentScanCode();

    *outCount = 0;
    for (int32 sectorY = startSectorY; sectorY <= endSectorY; ++sectorY) {
        for (int32 sectorX = startSectorX; sectorX <= endSectorX; ++sectorX) {
            const auto ProcessSector = [&]<typename PtrListType>(PtrListType& list) {
                FindObjectsIntersectingAngledCollisionBoxSectorList(list, box, transform, point, outCount, maxCount, outEntities);
            };

            auto& sector = GetSector(sectorX, sectorY);
            auto& repeatSector = GetRepeatSector(sectorX, sectorY);

            if (buildings) {
                ProcessSector(sector.Buildings);
            }
            if (vehicles) {
                ProcessSector(repeatSector.Vehicles);
            }
            if (peds) {
                ProcessSector(repeatSector.Peds);
            }
            if (objects) {
                ProcessSector(repeatSector.Objects);
            }
            if (dummies) {
                ProcessSector(sector.Dummies);
            }
        }
    }
}

// 0x569240
void CWorld::FindMissionEntitiesIntersectingCube(const CVector& cornerA, const CVector& cornerB, int16* outCount, int16 maxCount, CEntity** outEntities, bool vehicles, bool peds, bool objects) {
    const int32 startSectorX = GetSectorX(cornerA.x);
    const int32 startSectorY = GetSectorY(cornerA.y);
    const int32 endSectorX = GetSectorX(cornerB.x);
    const int32 endSectorY = GetSectorY(cornerB.y);

    AdvanceCurrentScanCode();

    *outCount = 0;
    for (int32 sectorY = startSectorY; sectorY <= endSectorY; ++sectorY) {
        for (int32 sectorX = startSectorX; sectorX <= endSectorX; ++sectorX) {
            const auto ProcessSector = [&]<typename PtrListType>(PtrListType& list, bool isVehicleList, bool isPedList, bool isObjList) {
                FindMissionEntitiesIntersectingCubeSectorList(list, cornerA, cornerB, outCount, maxCount, outEntities, isVehicleList, isPedList, isObjList);
            };

            auto& repeatSector = GetRepeatSector(sectorX, sectorY);
            if (vehicles) {
                ProcessSector(repeatSector.Vehicles, true, false, false);
            }
            if (peds) {
                ProcessSector(repeatSector.Peds, false, true, false);
            }
            if (objects) {
                ProcessSector(repeatSector.Objects, false, false, true);
            }
        }
    }
}

// 0x5693F0
CEntity* CWorld::FindNearestObjectOfType(int32 modelId, const CVector& point, float radius, bool b2D, bool buildings, bool vehicles, bool peds, bool objects, bool dummies) {
    const int32 startSectorX = GetSectorX(point.x - radius);
    const int32 startSectorY = GetSectorY(point.y - radius);
    const int32 endSectorX = GetSectorX(point.x + radius);
    const int32 endSectorY = GetSectorY(point.y + radius);

    AdvanceCurrentScanCode();

    CEntity* hitEntity{};
    for (int32 sectorY = startSectorY; sectorY <= endSectorY; ++sectorY) {
        for (int32 sectorX = startSectorX; sectorX <= endSectorX; ++sectorX) {
            const auto ProcessSector = [&]<typename PtrListType>(PtrListType& list) {
                // Clever trick: re-use `radius` as `outDistance`, so if an entity is hit `radius` is automatically decreased
                FindNearestObjectOfTypeSectorList(modelId, list, point, radius, b2D, hitEntity, radius);
            };

            auto& sector = GetSector(sectorX, sectorY);
            auto& repeatSector = GetRepeatSector(sectorX, sectorY);

            if (buildings) {
                ProcessSector(sector.Buildings);
            }
            if (vehicles) {
                ProcessSector(repeatSector.Vehicles);
            }
            if (peds) {
                ProcessSector(repeatSector.Peds);
            }
            if (objects) {
                ProcessSector(repeatSector.Objects);
            }
            if (dummies) {
                ProcessSector(sector.Dummies);
            }
        }
    }
    return hitEntity;
}

// 0x569660
float CWorld::FindGroundZForCoord(float x, float y) {
    CEntity* hitEntity{};
    CColPoint cp{};
    return ProcessVerticalLine({ x, y, 1000.f }, -1000.f, cp, hitEntity, true, false, false, false, true, false, nullptr)
        ? cp.m_vecPoint.z
        : 20.f;
}

// 0x5696C0
float CWorld::FindGroundZFor3DCoord(CVector coord, bool* outResult, CEntity** outEntity) {
    CEntity*  localOutEntity{};
    CColPoint colPoint{};
    if (ProcessVerticalLine(coord, -1000.0f, colPoint, localOutEntity, true, false, false, false, false, false, nullptr)) { // 0x5696DB: buildings only, no dummies
        if (outResult) {
            *outResult = true;
        }
        if (outEntity) {
            *outEntity = localOutEntity;
        }
        return colPoint.m_vecPoint.z;
    } else {
        if (outResult) {
            *outResult = false;
        }
        if (outEntity) {
            *outEntity = nullptr;
        }
        return 0.0f;
    }
}

// 0x569750
float CWorld::FindRoofZFor3DCoord(float x, float y, float z, bool* outResult) {
    CEntity* outEntity{};
    CColPoint colPoint{};
    if (ProcessVerticalLine({ x, y, z }, 1000.0f, colPoint, outEntity, true, false, false, false, true, false, nullptr)) {
        if (outResult) {
            *outResult = true;
        }
        return colPoint.m_vecPoint.z;
    } else {
        if (outResult) {
            *outResult = false;
        } else {
            NOTSA_LOG_DEBUG("THERE IS NO MAP BELOW THE FOLLOWING COORS:{} {} {}. (FindGroundZFor3DCoord)", x, y, z); // R* triggered
        }
        return 20.0f;
    }
}

// 0x5697F0
float CWorld::FindLowestZForCoord(float x, float y) {
    CEntity* outEntity{};
    CColPoint colPoint{};
    if (ProcessVerticalLine({ x, y, -1000.0f }, 1000.0f, colPoint, outEntity, true, false, false, false, true, false, nullptr)) {
        return colPoint.m_vecPoint.z;
    }

    return 20.0f;
}

// 0x563690
void CWorld::CheckBlockListIntegrity() {
    // NOP
}

// 0x569850
void CWorld::RepositionOneObject(CEntity* object) {
    using namespace ModelIndices;

    // I mean, you can imagine this isn't original code, but we want to make it look readable :)
    // I mean, they probably used a macro or something... so, who knows :D
    // Maybe.. maybe they were time travellers and used c++20 ranges, and had a good compiler to mask it away
    // you never know..

    const auto IsObjectModelAnyOf = [object](std::initializer_list<ModelIndex> models) {
        return std::ranges::find(models, object->m_nModelIndex) != models.end();
    };

    const auto modelInfo = CModelInfo::GetModelInfo(object->m_nModelIndex);
    const auto colModel = modelInfo->GetColModel();

    // Recalculate position to be on ground level where is `point`
    const auto RecalcZPosAtPoint = [&](const CVector2D& point) {
        auto& pos = object->GetMatrix().GetPosition();
        pos.z = FindGroundZFor3DCoord({ point.x, point.y, pos.z + std::max(2.f, colModel->m_boundBox.GetHeight()) }, nullptr, nullptr) - colModel->m_boundBox.m_vecMin.z;
        object->UpdateRwMatrix();
        object->UpdateRwFrame();
    };

    if (modelInfo->SwaysInWind() || IsObjectModelAnyOf({
        MI_PARKINGMETER,
        MI_PHONEBOOTH1,
        MI_WASTEBIN,
        MI_BIN,
        MI_POSTBOX1,
        MI_NEWSSTAND,
        MI_TRAFFICCONE,
        MI_DUMP1,
        MI_ROADWORKBARRIER1,
        MI_ROADBLOCKFUCKEDCAR1,
        MI_ROADBLOCKFUCKEDCAR2,
        MI_BUSSIGN1,
        MI_NOPARKINGSIGN1,
        MI_PHONESIGN,
        MI_FIRE_HYDRANT,
        MI_BOLLARDLIGHT,
        MI_PARKTABLE,
        MI_PARKINGMETER2,
        MI_TELPOLE02,
        MI_PARKBENCH,
        MI_BARRIER1
    })) {
        RecalcZPosAtPoint(object->GetPosition());
    } else if (IsObjectModelAnyOf({
        MI_SINGLESTREETLIGHTS1,
        MI_SINGLESTREETLIGHTS2,
        MI_SINGLESTREETLIGHTS3,
        MI_TRAFFICLIGHTS_MIAMI,
        MI_TRAFFICLIGHTS_VEGAS,
        MI_TRAFFICLIGHTS_TWOVERTICAL,
        MI_TRAFFICLIGHTS_3,
        MI_TRAFFICLIGHTS_4,
        MI_TRAFFICLIGHTS_5,
        MI_MLAMPPOST,
        MI_STREETLAMP1,
        MI_STREETLAMP2
    })) {
        // 0x569A80..0x569B53: no col data => the exe leaves the object where it is
        if (const auto CD = colModel->m_pColData) {
            if (CD->m_nNumBoxes == 1) {
                // 0x569A95: x/y = centre of the box, z = the box's MIN z (not the centre z)
                const auto& box = CD->m_pBoxes[0];
                const CVector point{
                    (box.m_vecMax.x + box.m_vecMin.x) * 0.5f,
                    (box.m_vecMax.y + box.m_vecMin.y) * 0.5f,
                    box.m_vecMin.z
                };
                RecalcZPosAtPoint(object->GetMatrix().TransformVector(point));
            } else {
                // 0x569AC6: no spheres => reposition at the object's own position (0x569B53)
                auto point{ object->GetPosition() };
                point.z = 1000.f;

                for (auto i = 0; i < CD->m_nNumSpheres; i++) {
                    const auto& sphere = CD->m_pSpheres[i];
                    if (sphere.m_vecCenter.z < point.z) {
                        point = sphere.m_vecCenter;
                    }
                }

                if (point.z >= 1000.f) {
                    RecalcZPosAtPoint(object->GetPosition());
                } else {
                    RecalcZPosAtPoint(object->GetMatrix().TransformVector(point));
                }
            }
        }
    }

    // This code piece seems quite incomplete, they might've just left it in accidentally?
    if (object->m_nModelIndex == MI_BUOY) {
        // Orginally `ProcessVerticalLine` is called, but the result is unused.

        auto& pos = object->GetPosition();
        auto height = colModel->GetBoundingBox().GetHeight();
        pos.z = 6.f - height / 2.f + height * ExeRecip(5.f);
    }
}

// 0x569E20
CEntity* CWorld::TestSphereAgainstWorld(CVector sphereCenter, float sphereRadius, CEntity* ignoreEntity, bool buildings, bool vehicles, bool peds, bool objects, bool dummies, bool doCameraIgnoreCheck) {
    // 0x569E24..0x569EBA: `center -/+ radius` is NOT rounded to float: fld center / fsub radius / fmul 0.02 / fadd 60 stay on the x87 stack up to the floor + ftol
    const auto SectorIdx = [](x87d v) {
        const auto idx = NOTSA_FTOL(int32, std::floor(v * (x87d)0.02f + (x87d)60.0f));
#ifdef NOTSA_PORTABLE
        return std::clamp(idx, -1, (int32)MAX_SECTORS_X); // MAC-FTOL1 (see GetSectorX)
#else
        return idx;
#endif
    };
    const int32 startSectorX = SectorIdx((x87d)sphereCenter.x - sphereRadius);
    const int32 startSectorY = SectorIdx((x87d)sphereCenter.y - sphereRadius);
    const int32 endSectorX = SectorIdx((x87d)sphereCenter.x + sphereRadius);
    const int32 endSectorY = SectorIdx((x87d)sphereCenter.y + sphereRadius);

    AdvanceCurrentScanCode();

    for (int32 sectorY = startSectorY; sectorY <= endSectorY; ++sectorY) {
        for (int32 sectorX = startSectorX; sectorX <= endSectorX; ++sectorX) {
            const auto ProcessSector = [&]<typename PtrListType>(PtrListType& list, bool doIgnoreCameraCheckForThisSector) {
                return TestSphereAgainstSectorList(list, sphereCenter, sphereRadius, ignoreEntity, doIgnoreCameraCheckForThisSector);
            };

            auto& sector = GetSector(sectorX, sectorY);
            auto& repeatSector = GetRepeatSector(sectorX, sectorY);

            CEntity* hitEntity{};

            if (buildings && (hitEntity = ProcessSector(sector.Buildings, false))) {
                return hitEntity;
            }

            if (vehicles && (hitEntity = ProcessSector(repeatSector.Vehicles, false))) {
                return hitEntity;
            }

            if (peds && (hitEntity = ProcessSector(repeatSector.Peds, false))) {
                return hitEntity;
            }

            if (objects && (hitEntity = ProcessSector(repeatSector.Objects, doCameraIgnoreCheck))) {
                return hitEntity;
            }

            if (dummies && (hitEntity = ProcessSector(sector.Dummies, false))) {
                return hitEntity;
            }
        }
    }
    return nullptr;
}

// 0x56A0D0
// Remove all peds/vehicles not related to the p's group in the area + projectiles, explosions, pickups, etc..
void CWorld::ClearExcitingStuffFromArea(const CVector& point, float radius, uint8 bRemoveProjectilesAndShadows) {
    const auto playerPed = FindPlayerPed();
    const auto playerGroup = CPedGroups::GetPedsGroup(playerPed);

    // Remove all peds in radius who aren't followers of the p's group
    for (auto& ped : GetPedPool()->GetAllValid()) {
        if (!ped.IsPlayer() && ped.CanBeDeleted()) {
            if (DistanceBetweenPointsSquared2D(point, ped.GetPosition()) < radius * radius) {
                if (!playerGroup || !ped.IsFollowerOfGroup(*playerGroup)) {
                    CPopulation::RemovePed(&ped);
                }
            }
        }
    }

    // Remove all vehicles in radius in which there are no peds who're follower's of the p's group
    for (auto& veh : GetVehiclePool()->GetAllValid()) {
        if (playerGroup && veh.AreAnyOfPassengersFollowerOfGroup(*playerGroup)) {
            continue;
        }

        if (playerPed->m_pContactEntity == &veh && veh.IsBoat()) {
            continue;
        }

        // 0x56A2B9-0x56A2CC: `fcompp / test ah,0x41 / jne` skips for radius^2 <= dist^2 AND for NaN (only an ordered dist^2 < radius^2 continues)
        if (!(DistanceBetweenPointsSquared2D(point, veh.GetPosition()) < radius * radius)) {
            continue;
        }

        if (veh.vehicleFlags.bIsLocked || !veh.CanBeDeleted()) {
            continue;
        }

        if (CGarages::IsPointWithinHideOutGarage(veh.GetPosition())) {
            continue;
        }

        RemoveVehicleAndItsOccupants(&veh);
    }

    CObject::DeleteAllTempObjectsInArea(point, radius);
    gFireManager.ExtinguishPoint(point, radius);
    ExtinguishAllCarFiresInArea(point, radius);
    CExplosion::RemoveAllExplosionsInArea(point, radius);
    if (bRemoveProjectilesAndShadows) {
        CProjectileInfo::RemoveAllProjectiles();
        CShadows::TidyUpShadows();
    }
    CPickups::RemoveUnnecessaryPickups(point, radius);
}

// 0x56A490
// exe 0x56C023/0x56C218/0x56C714/0x56C924 (ProcessLineOfSight), same code in GetIsLineOfSightClear: the sector boundary used by the line walk is (sector - 60) * 50 (fild; fmul 50.0),
// NOT GetSectorPosX (the sector centre, + 25)
static float LineWalkSectorEdge(int32 sector) { return static_cast<float>((sector - MAX_SECTORS_X / 2) * 50); }

bool CWorld::GetIsLineOfSightClear(const CVector& origin, const CVector& target, bool buildings, bool vehicles, bool peds, bool objects, bool dummies, bool doSeeThroughCheck, bool doCameraIgnoreCheck) {
#ifdef NOTSA_STATEHASH
    { // BOOTLOG92 (log only): the same call once more, nesting blocked, then the row
        const float o92[3]{ origin.x, origin.y, origin.z }, t92[3]{ target.x, target.y, target.z };
        const bool cr98 = notsa::rr::Cr98LosWant(); // BOOTLOG98 (log only): a corona LOS, same mechanism
        const bool los92 = notsa::rr::Los92Want(o92, t92);
        if (los92 || cr98) {
            bool r92;
            {
                const notsa::rr::Los92Busy busy92;
                r92 = GetIsLineOfSightClear(origin, target, buildings, vehicles, peds, objects, dummies, doSeeThroughCheck, doCameraIgnoreCheck);
            }
            if (los92) {
                const char fl92[8]{ buildings ? 'b' : '-', vehicles ? 'v' : '-', peds ? 'p' : '-', objects ? 'o' : '-', dummies ? 'd' : '-', doSeeThroughCheck ? 's' : '-', doCameraIgnoreCheck ? 'c' : '-', 0 };
                notsa::rr::BootLog92(o92, t92, fl92, GetSectorX(origin.x), GetSectorY(origin.y), GetSectorX(target.x), GetSectorY(target.y), r92);
            }
            if (cr98) {
                notsa::rr::BootLog98Los(o92, t92, GetSectorX(origin.x), GetSectorY(origin.y), GetSectorX(target.x), GetSectorY(target.y), r92);
            }
            return r92;
        }
    }
#endif
    const int32 originSectorX = GetSectorX(origin.x);
    const int32 originSectorY = GetSectorY(origin.y);
    const int32 targetSectorX = GetSectorX(target.x);
    const int32 targetSectorY = GetSectorY(target.y);

    AdvanceCurrentScanCode();

    const auto ProcessSector = [&](int32 x, int32 y) {
        return GetIsLineOfSightSectorClear(
            GetSector(x, y),
            GetRepeatSector(x, y),
            { origin, target },
            buildings,
            vehicles,
            peds,
            objects,
            dummies,
            doSeeThroughCheck,
            doCameraIgnoreCheck
        );
    };

    if (originSectorX == targetSectorX && originSectorY == targetSectorY) { // Both in the same sector
        return ProcessSector(originSectorX, originSectorY);
    } else if (originSectorX == targetSectorX) { // Same X for both, iterate on Y
        if (originSectorY >= targetSectorY) { // origin => target on Y axis
            for (auto y = originSectorY; y >= targetSectorY; y--) {
                if (!ProcessSector(originSectorX, y)) {
                    return false;
                }
            }
        } else { // origin => target on Y axis, ascending (exe 0x56A5F0-0x56A6AC)
            for (auto y = originSectorY; y <= targetSectorY; y++) {
                if (!ProcessSector(originSectorX, y)) {
                    return false;
                }
            }
        }
    } else if (originSectorY == targetSectorY) { // Same Y for both, iterate on X
        if (originSectorX >= targetSectorX) { // origin => target on X axis
            for (auto x = originSectorX; x >= targetSectorX; x--) {
                if (!ProcessSector(x, originSectorY)) {
                    return false;
                }
            }
        } else { // origin => target on X axis, ascending (exe 0x56A7CC-0x56A886)
            for (auto x = originSectorX; x <= targetSectorX; x++) {
                if (!ProcessSector(x, originSectorY)) {
                    return false;
                }
            }
        }
    } else { // Different x and y sectors
        float displacement = (target.y - origin.y) / (target.x - origin.x);

        // TODO: Make this more readable

        int32 startY, endY, x, y;
        if (origin.x < target.x) { // Step from left to right
            startY = originSectorY;
            endY = GetSectorY((LineWalkSectorEdge(originSectorX + 1) - origin.x) * displacement + origin.y);

            if (originSectorY < endY) {
                for (y = originSectorY; y <= endY; y++) {
                    if (!ProcessSector(originSectorX, y)) {
                        return false;
                    }
                }
            } else {
                for (y = originSectorY; y >= endY; y--) {
                    if (!ProcessSector(originSectorX, y)) {
                        return false;
                    }
                }
            }

            for (x = originSectorX + 1; x < targetSectorX; x++) {
                startY = endY;
                endY = GetSectorY((LineWalkSectorEdge(x + 1) - origin.x) * displacement + origin.y);
                if (startY < endY) {
                    for (y = startY; y <= endY; y++) {
                        if (!ProcessSector(x, y)) {
                            return false;
                        }
                    }
                } else {
                    for (y = startY; y >= endY; y--) {
                        if (!ProcessSector(x, y)) {
                            return false;
                        }
                    }
                }
            }

            startY = endY;
            endY = targetSectorY;

            if (startY < endY) {
                for (y = startY; y <= endY; y++) {
                    if (!ProcessSector(targetSectorX, y)) {
                        return false;
                    }
                }
            } else {
                for (y = startY; y >= endY; y--) {
                    if (!ProcessSector(targetSectorX, y)) {
                        return false;
                    }
                }
            }
        } else { // Step from right to left
            startY = originSectorY;
            endY = GetSectorY((LineWalkSectorEdge(originSectorX) - origin.x) * displacement + origin.y);
            if (startY < endY) {
                for (y = startY; y <= endY; y++) {
                    if (!ProcessSector(originSectorX, y)) {
                        return false;
                    }
                }
            } else {
                for (y = startY; y >= endY; y--) { // TODO: Decrements below 0!!
                    if (!ProcessSector(originSectorX, y)) {
                        return false;
                    }
                }
            }

            for (x = originSectorX - 1; x > targetSectorX; x--) {
                startY = endY;
                endY = GetSectorY((LineWalkSectorEdge(x) - origin.x) * displacement + origin.y);
                if (startY < endY) {
                    for (y = startY; y <= endY; y++) {
                        if (!ProcessSector(x, y)) {
                            return false;
                        }
                    }
                } else {
                    for (y = startY; y >= endY; y--) {
                        if (!ProcessSector(x, y)) {
                            return false;
                        }
                    }
                }
            }

            startY = endY;
            endY = targetSectorY;
            if (startY < endY) {
                for (y = startY; y <= endY; y++) {
                    if (!ProcessSector(targetSectorX, y)) {
                        return false;
                    }
                }
            } else {
                for (y = startY; y >= endY; y--) {
                    if (!ProcessSector(targetSectorX, y)) {
                        return false;
                    }
                }
            }
        }
    }
    return true;
}

// 0x56B5E0
bool CWorld::ProcessLineOfSightSector(CSector& sector, CRepeatSector& repeatSector, const CColLine& colLine, CColPoint& outColPoint, float& maxTouchDistance, CEntity*& outEntity, bool buildings, bool vehicles, bool peds, bool objects, bool dummies, bool doSeeThroughCheck, bool doCameraIgnoreCheck, bool doShootThroughCheck) {
    float localMaxTouchDist = maxTouchDistance;

    const auto bIncludeDeadPeds_Original = bIncludeDeadPeds;
    const auto bIncludeBikers_Original = bIncludeBikers;
    const auto fWeaponSpreadRate_Original = fWeaponSpreadRate;

    bIncludeDeadPeds = false;
    bIncludeBikers = false;
    fWeaponSpreadRate = 0.f;

    const auto ProcessSector = [&]<typename PtrListType>(PtrListType& list, bool doIgnoreCameraCheckForThisSector = false) {
        ProcessLineOfSightSectorList(list, colLine, outColPoint, localMaxTouchDist, outEntity, doSeeThroughCheck, doIgnoreCameraCheckForThisSector, doShootThroughCheck);
    };

    if (buildings) {
        ProcessSector(sector.Buildings);
    }

    if (fWeaponSpreadRate_Original > 0.f) {
        fWeaponSpreadRate = fWeaponSpreadRate_Original;
    }

    if (vehicles) {
        ProcessSector(repeatSector.Vehicles);
    }

    if (peds) {
        if (bIncludeDeadPeds_Original) {
            bIncludeDeadPeds = bIncludeDeadPeds_Original;
        }

        if (bIncludeBikers_Original) {
            bIncludeBikers = bIncludeBikers_Original;
        }

        ProcessSector(repeatSector.Peds);

        bIncludeDeadPeds = false;
        bIncludeBikers = false;
    }

    if (objects) {
        ProcessSector(repeatSector.Objects, doCameraIgnoreCheck); // exe 0x56B6FD: only the objects list gets doCameraIgnoreCheck
    }

    if (dummies) {
        ProcessSector(sector.Dummies);
    }

    bIncludeDeadPeds = bIncludeDeadPeds_Original;
    bIncludeBikers = bIncludeBikers_Original;

    if (localMaxTouchDist < maxTouchDistance) {
        assert(outEntity); // If there was a collision there must be an entity as well!
        maxTouchDistance = localMaxTouchDist;
        return true;
    }
    return false;
}

// 0x56B790
void CWorld::TriggerExplosion(const CVector& point, float radius, float visibleDistance, CEntity* victim, CEntity* creator, bool processVehicleBombTimer, float damage) {
    const int32 startSectorX = GetSectorX(point.x - radius);
    const int32 startSectorY = GetSectorY(point.y - radius);
    const int32 endSectorX = GetSectorX(point.x + radius);
    const int32 endSectorY = GetSectorY(point.y + radius);

    // 0x56B790: the exe does NOT advance the scan code here (TriggerExplosionSectorList 0x567750 does not use scan codes)

    for (int32 sectorY = startSectorY; sectorY <= endSectorY; ++sectorY) {
        for (int32 sectorX = startSectorX; sectorX <= endSectorX; ++sectorX) {
            const auto ProcessSector = [&](auto& sector) {
                TriggerExplosionSectorList(sector, point, radius, visibleDistance, victim, creator, processVehicleBombTimer, damage);
            };

            auto& sector = GetRepeatSector(sectorX, sectorY);
            ProcessSector(sector.Vehicles);
            ProcessSector(sector.Peds);
            ProcessSector(sector.Objects);
        }
    }
}

// 0x56B910
void CWorld::SetWorldOnFire(CVector pos, float radius, CEntity* fireCreator) {
    if (TestSphereAgainstWorld(pos, radius, nullptr, true, false, false, true, false, false)) {
        if (!gFireManager.GetNumFiresInRange(pos, 2.f)) {
            gFireManager.StartFire(pos, 0.8f, 1u, nullptr, 7'000u, 100u, 1u);
        }
    }
}

// 0x56B9C0
void CWorld::RepositionCertainDynamicObjects() {
    for (int32 i = GetDummyPool()->GetSize(); i; i--) {
        if (CDummy* dummy = GetDummyPool()->GetAt(i - 1)) {
            RepositionOneObject(dummy);
        }
    }
}

// 0x56BA00
bool CWorld::ProcessLineOfSight(const CVector& origin, const CVector& target, CColPoint& outColPoint, CEntity*& outEntity, bool buildings, bool vehicles, bool peds, bool objects, bool dummies, bool doSeeThroughCheck, bool doCameraIgnoreCheck, bool doShootThroughCheck) {
    assert(!origin.HasNanOrInf() && !target.HasNanOrInf()); // We're getting random nan/inf's from somewhere, so let's try to root cause it...

    ms_iProcessLineNumCrossings = 0; // 0x56BA30 (after the scan code advance; nothing in between reads it)
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog36Begin("los", _ReturnAddress());
#endif
    outEntity = nullptr;

    const int32 originSectorX = GetSectorX(origin.x);
    const int32 originSectorY = GetSectorY(origin.y);
    const int32 targetSectorX = GetSectorX(target.x);
    const int32 targetSectorY = GetSectorY(target.y);

    AdvanceCurrentScanCode();

    float touchDist{ 1.f };
    const auto ProcessSector = [&, line = CColLine{ origin, target }](int32 x, int32 y) {
        return ProcessLineOfSightSector(
            GetSector(x, y),
            GetRepeatSector(x, y),
            line,
            outColPoint,
            touchDist,
            outEntity,
            buildings,
            vehicles,
            peds,
            objects,
            dummies,
            doSeeThroughCheck,
            doCameraIgnoreCheck,
            doShootThroughCheck
        );
    };

    if (originSectorX == targetSectorX && originSectorY == targetSectorY) { // Both in the same sector
        ProcessSector(originSectorX, originSectorY);
    } else if (originSectorX == targetSectorX) { // Same X for both, iterate on Y
        if (originSectorY >= targetSectorY) { // origin => target on Y axis
            for (auto y = originSectorY; y >= targetSectorY; y--) {
                ProcessSector(originSectorX, y);
            }
        } else { // origin => target on Y axis, ascending (exe 0x56BB8D: y from the origin sector up to the target sector)
            for (auto y = originSectorY; y <= targetSectorY; y++) {
                ProcessSector(originSectorX, y);
            }
        }
    } else if (originSectorY == targetSectorY) { // Same Y for both, iterate on X
        if (originSectorX >= targetSectorX) { // origin => target on X axis
            for (auto x = originSectorX; x >= targetSectorX; x--) {
                ProcessSector(x, originSectorY);
            }
        } else { // origin => target on X axis, ascending (exe 0x56BD8B: x from the origin sector up to the target sector)
            for (auto x = originSectorX; x <= targetSectorX; x++) {
                ProcessSector(x, originSectorY);
            }
        }
    } else { // Different x and y sectors
        float displacement = (target.y - origin.y) / (target.x - origin.x);

        // TODO: Make this more readable
        //       Maybe adding some debug module for this might be useful?
        //       To like draw the sectors iterated or something (Would give us a better understanding of how it works)

        int32 startY, endY, x, y;
        if (origin.x < target.x) { // Step from left to right
            startY = originSectorY;
            endY = GetSectorY((LineWalkSectorEdge(originSectorX + 1) - origin.x) * displacement + origin.y);

            if (originSectorY < endY) {
                for (y = originSectorY; y <= endY; y++) {
                    ProcessSector(originSectorX, y);
                }
            } else {
                for (y = originSectorY; y >= endY; y--) {
                    ProcessSector(originSectorX, y);
                }
            }

            for (x = originSectorX + 1; x < targetSectorX; x++) {
                startY = endY;
                endY = GetSectorY((LineWalkSectorEdge(x + 1) - origin.x) * displacement + origin.y);
                if (startY < endY) {
                    for (y = startY; y <= endY; y++) {
                        ProcessSector(x, y);
                    }
                } else {
                    for (y = startY; y >= endY; y--) {
                        ProcessSector(x, y);
                    }
                }
            }

            startY = endY;
            endY = targetSectorY;

            if (startY < endY) {
                for (y = startY; y <= endY; y++) {
                    ProcessSector(targetSectorX, y);
                }
            } else {
                for (y = startY; y >= endY; y--) {
                    ProcessSector(targetSectorX, y);
                }
            }
        } else { // Step from right to left
            startY = originSectorY;
            endY = GetSectorY((LineWalkSectorEdge(originSectorX) - origin.x) * displacement + origin.y);
            if (startY < endY) {
                for (y = startY; y <= endY; y++) {
                    ProcessSector(originSectorX, y);
                }
            } else {
                for (y = startY; y >= endY; y--) {
                    ProcessSector(originSectorX, y);
                }
            }

            for (x = originSectorX - 1; x > targetSectorX; x--) {
                startY = endY;
                endY = GetSectorY((LineWalkSectorEdge(x) - origin.x) * displacement + origin.y);
                if (startY < endY) {
                    for (y = startY; y <= endY; y++) {
                        ProcessSector(x, y);
                    }
                } else {
                    for (y = startY; y >= endY; y--) {
                        ProcessSector(x, y);
                    }
                }
            }

            startY = endY;
            endY = targetSectorY;
            if (startY < endY) {
                for (y = startY; y <= endY; y++) {
                    ProcessSector(targetSectorX, y);
                }
            } else {
                for (y = startY; y >= endY; y--) {
                    ProcessSector(targetSectorX, y);
                }
            }
        }
    }
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog34Los(origin, target, touchDist < 1.f, outColPoint, outEntity, touchDist,
        (int)buildings | (int)vehicles << 1 | (int)peds << 2 | (int)objects << 3 | (int)dummies << 4 | (int)doSeeThroughCheck << 5 | (int)doCameraIgnoreCheck << 6 | (int)doShootThroughCheck << 7, _ReturnAddress());
#endif
    if (touchDist < 1.f) {
        assert(outEntity); // If there was a collision there must be an entity as well!
        return true;
    }
    return false;
    //return touchDist < 1.f;
}

// NOTSA
// Remove a vehicle from the world, along with all of it's occupants.
void CWorld::RemoveVehicleAndItsOccupants(CVehicle* veh) {
    if (const auto driver = veh->m_pDriver) {
        CPopulation::RemovePed(driver);
        // 0x56A31E-0x56A333: the exe cleans up the old reference and nulls m_pDriver, so ~CVehicle doesn't flag the (already deleted) ped
        veh->m_pDriver = nullptr;
    }

    for (const auto passenger : veh->GetPassengers()) {
        if (passenger) {
            veh->RemovePassenger(passenger);
            CPopulation::RemovePed(passenger);
        }
    }

    if (CCarCtrl::IsThisVehicleInteresting(veh)) {
        CGarages::StoreCarInNearestImpoundingGarage(veh);
    }

    CCarCtrl::RemoveFromInterestingVehicleList(veh);

    Remove(veh);
    delete veh;
}
