/*
    Plugin-SDK file
    Authors: GTA Community. See more here
    https://github.com/DK22Pac/plugin-sdk
    Do not delete this comment block. Respect others' work!
*/
#include "StdInc.h"

#include "TrafficLights.h"
#include "VehicleRecording.h"
#include "CarAI.h"
#include "CarCtrl.h"
#include "CullZones.h"
#include "TaskComplexCopInCar.h"
#include "TaskComplexDriveFireTruck.h"
#include "TaskComplexMedicTreatInjuredPed.h"
#include "TaskComplexKillPedFromBoat.h"
#include "TaskComplexLeaveCar.h"
#include "TaskSimpleCarDrive.h"
#include "TaskComplexEnterCarAsDriver.h"
#include "TaskSimpleGangDriveBy.h"
#include "TaskSimpleCarSetPedOut.h"
#include "Timer.h"
#include "portable/statehash.h"
#include "eWeaponType.h"

namespace {
//! The exe's "is the new target (coors) within `tol` of the autopilot's current destination" test (e.g. 0x41CFC3):
//! |coors.x - dest.x| <= tol && |coors.y - dest.y| <= tol, each as fcom + `test ah, 0x41` => NaN passes. Compares against
//! `m_vecDestinationCoors` (the port compared against the vehicle's position).
bool IsNearDestination(const CVector& coors, const CVector& dest, float tol) {
    return !(std::abs(coors.x - dest.x) > tol)
        && !(std::abs(coors.y - dest.y) > tol);
}
}

void CCarAI::InjectHooks() {
    RH_ScopedClass(CCarAI);
    RH_ScopedCategory("AI");

    RH_ScopedInstall(AddAmbulanceOccupants, 0x41C4A0);
    RH_ScopedInstall(AddFiretruckOccupants, 0x41C600);
    RH_ScopedInstall(AddPoliceCarOccupants, 0x41C070);
    RH_ScopedInstall(BackToCruisingIfNoWantedLevel, 0x41BFA0);
    RH_ScopedInstall(CarHasReasonToStop, 0x41C050);
    RH_ScopedInstall(EntitiesGoHeadOn, 0x41CD00);
    RH_ScopedInstall(FindPoliceBikeMissionForWantedLevel, 0x41CA40);
    RH_ScopedInstall(FindPoliceBoatMissionForWantedLevel, 0x41CA50);
    RH_ScopedInstall(FindPoliceCarMissionForWantedLevel, 0x41C9D0);
    RH_ScopedInstall(FindPoliceCarSpeedForWantedLevel, 0x41CAA0);
    RH_ScopedInstall(FindSwitchDistanceClose, 0x41BF50);
    RH_ScopedInstall(FindSwitchDistanceFar, 0x41BF70);
    RH_ScopedInstall(GetCarToGoToCoors, 0x41CE30);
    RH_ScopedInstall(GetCarToGoToCoorsAccurate, 0x41D0E0);
    RH_ScopedInstall(GetCarToGoToCoorsRacing, 0x41D210);
    RH_ScopedInstall(GetCarToGoToCoorsStraightLine, 0x41CFB0);
    RH_ScopedInstall(GetCarToParkAtCoors, 0x41D350);
    RH_ScopedInstall(MakeWayForCarWithSiren, 0x41D660);
    RH_ScopedInstall(MellowOutChaseSpeed, 0x41D3D0);
    RH_ScopedInstall(MellowOutChaseSpeedBoat, 0x41CB70);
    RH_ScopedInstall(TellCarToBlockOtherCar, 0x41C900);
    RH_ScopedInstall(TellCarToFollowOtherCar, 0x41C960);
    RH_ScopedInstall(TellCarToRamOtherCar, 0x41C8A0);
    RH_ScopedInstall(TellOccupantsToLeaveCar, 0x41C760);
    RH_ScopedInstall(UpdateCarAI, 0x41DA30);
}

// 0x41C4A0
void CCarAI::AddAmbulanceOccupants(CVehicle* vehicle) {
    const auto driver    = vehicle->SetUpDriver(PED_TYPE_NONE, false, false);
    const auto passenger = vehicle->SetupPassenger(1, PED_TYPE_NONE, false, false);

    const auto SetupPed = [vehicle](CPed* ped, CPed* partner, bool isDriver) {
        ped->GetTaskManager().SetTask(new CTaskSimpleCarDrive{ vehicle }, TASK_PRIMARY_DEFAULT);
        ped->GetTaskManager().SetTask(new CTaskComplexMedicTreatInjuredPed{ vehicle, partner, isDriver }, TASK_PRIMARY_PRIMARY);
    };
    SetupPed(driver, passenger, true);
    SetupPed(passenger, driver, false);
}

// 0x41C600
void CCarAI::AddFiretruckOccupants(CVehicle* vehicle) {
    const auto driver    = vehicle->SetUpDriver(PED_TYPE_NONE, false, false);
    const auto passenger = vehicle->SetupPassenger(0, PED_TYPE_NONE, false, false);

    const auto SetupPed  = [vehicle](CPed* ped, CPed* partner, bool isDriver) {
        ped->GetTaskManager().SetTask(new CTaskSimpleCarDrive{ vehicle }, TASK_PRIMARY_DEFAULT);
        ped->GetTaskManager().SetTask(new CTaskComplexDriveFireTruck{ vehicle, partner, isDriver }, TASK_PRIMARY_PRIMARY);
    };
    SetupPed(driver, passenger, true);
    SetupPed(passenger, driver, false);
}

// 0x41C070
void CCarAI::AddPoliceCarOccupants(CVehicle* vehicle, bool bAlwaysCreatePassenger) {
    if (vehicle->vehicleFlags.bOccupantsHaveBeenGenerated) {
        return;
    }
    vehicle->vehicleFlags.bOccupantsHaveBeenGenerated = true;

    switch (vehicle->GetModelIndex()) {
    case MODEL_ENFORCER:
    case MODEL_FBIRANCH: {
        vehicle->SetUpDriver(PED_TYPE_NONE, false, false);
        for (int32 i = 0; i < 3; i++) {
            vehicle->SetupPassenger(i, PED_TYPE_NONE, false, false);
        }
        break;
    }
    case MODEL_PREDATOR: {
        if (FindPlayerPed()->GetWantedLevel() > eWantedLevel::WANTED_LEVEL_1) {
            const auto drvr = vehicle->SetUpDriver(PED_TYPE_NONE, false, false);
            CTaskSimpleCarSetPedOut{ vehicle, TARGET_DOOR_DRIVER, true }.ProcessPed(drvr);
            drvr->AttachPedToEntity(vehicle, CVector(0.f, 3.f, 2.f), 0, TWO_PI, WEAPON_PISTOL); // 0x41C31F: offset (0, 3, 2)
            drvr->bStayInSamePlace = true;
            drvr->GetTaskManager().SetTask(
                new CTaskComplexKillPedFromBoat{ FindPlayerPed() },
                TASK_PRIMARY_PRIMARY
            );
        }
        vehicle->SetUpDriver(PED_TYPE_NONE, false, false);
        break;
    }
    case MODEL_RHINO:
    case MODEL_COPBIKE: {
        vehicle->SetUpDriver(PED_TYPE_NONE, false, false);
        break;
    }
    case MODEL_BARRACKS:
    case MODEL_COPCARLA:
    case MODEL_COPCARSF:
    case MODEL_COPCARVG:
    case MODEL_COPCARRU: {
        const auto drvr = vehicle->SetUpDriver(PED_TYPE_NONE, false, false);
        const auto plyrWantedLvl = FindPlayerPed()->GetWantedLevel();
        if (plyrWantedLvl > eWantedLevel::WANTED_LEVEL_1) {
            // The player's in some serious gourmet shit now... Let's give the cop a partner too!
            const auto psgr = vehicle->SetupPassenger(0, PED_TYPE_NONE, false, false);

            // Give one of them a weapon
            if (plyrWantedLvl > eWantedLevel::WANTED_LEVEL_2) {
                // 0x41C124: the exe compares GetRandomNumberInRange(0.f, 1.f) < 0.25f (strict), not RandomBool's `range(0, 100) <= 25`
                if (CGeneral::GetRandomNumberInRange(0.f, 1.f) < 0.25f) {
                    drvr->GiveDelayedWeapon(WEAPON_SHOTGUN, 1000);
                } else if (CGeneral::GetRandomNumberInRange(0.f, 1.f) < 0.25f) {
                    psgr->GiveDelayedWeapon(WEAPON_SHOTGUN, 1000);
                }
            }

            // Now set the tasks for them
            const auto SetupPed = [vehicle](CPed* ped, CPed* partner, bool isDriver) {
                ped->GetIntelligence()->ClearTasks(true, true);
                ped->GetTaskManager().SetTask(
                    new CTaskComplexCopInCar{ vehicle, partner, FindPlayerPed(), isDriver },
                    TASK_PRIMARY_PRIMARY,
                    true
                );
            };
            SetupPed(drvr, psgr, true);
            SetupPed(psgr, drvr, false);
        } else if (bAlwaysCreatePassenger || CGeneral::GetRandomNumberInRange(0, 100) < 50) { // 0x41C243: int range [0, 100) < 50
            vehicle->SetupPassenger(0, PED_TYPE_NONE, false, false);
        }
        break;
    }
    }
}

// 0x41BFA0
void CCarAI::BackToCruisingIfNoWantedLevel(CVehicle* vehicle) {
    if (!vehicle->vehicleFlags.bIsLawEnforcer) {
        return;
    }

    CWanted* wanted = FindPlayerWanted();
    if (wanted->GetWantedLevel() > eWantedLevel::WANTED_CLEAN && !wanted->PoliceBackOff() && !CCullZones::NoPolice()) {
        return;
    }

    CCarCtrl::JoinCarWithRoadSystem(vehicle);

    vehicle->m_autoPilot.m_nCarDrivingStyle = DRIVING_STYLE_STOP_FOR_CARS;
    vehicle->vehicleFlags.bSirenOrAlarm     = false; // 0x41C019: `and byte [veh+0x42D], 0x7F`
    vehicle->m_autoPilot.m_nCarMission = CCullZones::NoPolice()
        ? MISSION_NONE
        : MISSION_CRUISE;
}

// 0x41C050
void CCarAI::CarHasReasonToStop(CVehicle* vehicle) {
    vehicle->m_autoPilot.m_nTimeToStartMission = CTimer::m_snTimeInMilliseconds;
}

// 0x41CD00
bool CCarAI::EntitiesGoHeadOn(CEntity* eA, CEntity* eB) {
    const auto d = (eA->GetPosition() - eB->GetPosition()).Normalized();

    // 0x41CD8C / 0x41CDF0: both dots are summed z, y, x ((z + y) + x), and the compares use the exe's NaN arms
    // (fcomp -0.8 + `test ah, 0x41; je` => NaN passes; fcomp 0.8 + `test ah, 5; jp` => NaN passes).
    const auto DotZYX = [&](const CVector& f) -> float {
        return (d.z * f.z + f.y * d.y) + f.x * d.x;
    };
    return !(DotZYX(eA->GetForwardVector()) > -0.8f)
        && !(DotZYX(eB->GetForwardVector()) < 0.8f);
}

// 0x41CA40
eCarMission CCarAI::FindPoliceBikeMissionForWantedLevel() {
    return MISSION_APPROACHPLAYER_FARAWAY;
}

// 0x41CA50
eCarMission CCarAI::FindPoliceBoatMissionForWantedLevel() {
    if (FindPlayerVehicle()) {
        const auto level = FindPlayerWanted()->GetWantedLevel();
        return eWantedLevel::WANTED_LEVEL_2 <= level && level <= eWantedLevel::WANTED_LEVEL_6
            ? MISSION_BOAT_ATTACKPLAYER
            : MISSION_BLOCKPLAYER_FARAWAY;
    }
    return MISSION_BOAT_CIRCLEPLAYER;
}

// 0x41C9D0
eCarMission CCarAI::FindPoliceCarMissionForWantedLevel() {
    // 0x41C9E9..0x41CA1C: (rand() & 3) < limit ? BLOCKPLAYER_FARAWAY (4) : RAMPLAYER_FARAWAY (2) [port: RandomBool(chance) ? 4 : BLOCKPLAYER_HANDBRAKESTOP (6)]
    int32 limit;
    switch (FindPlayerWanted()->GetWantedLevel()) {
    case eWantedLevel::WANTED_LEVEL_2: limit = 3; break;
    case eWantedLevel::WANTED_LEVEL_3: limit = 2; break;
    case eWantedLevel::WANTED_LEVEL_4:
    case eWantedLevel::WANTED_LEVEL_5:
    case eWantedLevel::WANTED_LEVEL_6: limit = 1; break;
    default:                           return MISSION_BLOCKPLAYER_FARAWAY; // 0x41CA1C: levels 0, 1 and out of range => mission 4 (no rand)
    }
    return (CGeneral::GetRandomNumber() & 3) < limit
        ? MISSION_BLOCKPLAYER_FARAWAY
        : MISSION_RAMPLAYER_FARAWAY;
}

// 0x41CAA0
int32 CCarAI::FindPoliceCarSpeedForWantedLevel(CVehicle* vehicle) {
    const auto& maxVelocity = vehicle->m_pHandlingData->m_transmissionData.m_MaxFlatVelocity;
    switch (FindPlayerWanted()->GetWantedLevel()) {
    // 0x41CABD: float range(12, 16) truncated (port: the int range [12, 16)); 0x41CAF0..0x41CB41: maxVelocity * the exe constants 54 / 72 / 75 / 78 (.rdata), not 60 * 0.9f etc.
    case eWantedLevel::WANTED_CLEAN:    return NOTSA_FTOL(int32, CGeneral::GetRandomNumberInRange(12.f, 16.f));
    case eWantedLevel::WANTED_LEVEL_1:  return 25;
    case eWantedLevel::WANTED_LEVEL_2:  return 34;
    case eWantedLevel::WANTED_LEVEL_3:  return NOTSA_FTOL(int32, maxVelocity * 54.f);
    case eWantedLevel::WANTED_LEVEL_4:  return NOTSA_FTOL(int32, maxVelocity * 72.f);
    case eWantedLevel::WANTED_LEVEL_5:  return NOTSA_FTOL(int32, maxVelocity * 75.f);
    case eWantedLevel::WANTED_LEVEL_6:  return NOTSA_FTOL(int32, maxVelocity * 78.f);
    default: return 0; // 0x41CB4C: out of range wanted level => 0
    }
}

// 0x41BF50
float CCarAI::FindSwitchDistanceClose(CVehicle* vehicle) {
    return (float)vehicle->m_autoPilot.m_nStraightLineDistance;
}

// 0x41BF70
float CCarAI::FindSwitchDistanceFar(CVehicle* vehicle) {
    return vehicle->vehicleFlags.bIsLawEnforcer
        ? 50.f
        : FindSwitchDistanceClose(vehicle) + 5.0f;
}

// 0x41CE30
float CCarAI::GetCarToGoToCoors(CVehicle* veh, const CVector& coors, eCarDrivingStyle drivingStyle, bool setCruiseSpeed) {
    const auto ap = &veh->m_autoPilot;
    switch (ap->m_nCarMission) {
    case MISSION_PARK_PERPENDICULAR:
    case MISSION_PARK_PARALLEL:
    case MISSION_PARK_PERPENDICULAR_2:
    case MISSION_PARK_PARALLEL_2:
        break;
    case MISSION_GOTOCOORDINATES:
    case MISSION_GOTOCOORDINATES_STRAIGHTLINE: {
        if (IsNearDestination(coors, ap->m_vecDestinationCoors, 5.f)) { // 0x41CEAD: vs the current destination, not the vehicle position
            break;
        }
        [[fallthrough]];
    }
    default: {
        ap->m_nCarDrivingStyle = drivingStyle;
        ap->ClearTempAct();
        if (setCruiseSpeed) {
            ap->SetCruiseSpeed(20);
        }
        if (veh->GetStatus() != STATUS_GHOST) {
            veh->SetStatus(STATUS_PHYSICS);
        }
        ap->SetCarMission(
            CCarCtrl::JoinCarWithRoadSystemGotoCoors(veh, coors, false, false)
                ? MISSION_GOTOCOORDINATES_STRAIGHTLINE
                : MISSION_GOTOCOORDINATES,
            0
        );
        break;
    }
    }
    return (veh->GetPosition2D() - coors).Magnitude();
}

// 0x41D0E0
float CCarAI::GetCarToGoToCoorsAccurate(CVehicle* veh, const CVector& coors, eCarDrivingStyle drivingStyle, bool setCruiseSpeed) {
    const auto ap = &veh->m_autoPilot;

    switch (ap->m_nCarMission) {
    case MISSION_GOTOCOORDINATES_ACCURATE:
    case MISSION_GOTOCOORDINATES_STRAIGHTLINE_ACCURATE: {
        if (!IsNearDestination(coors, ap->m_vecDestinationCoors, 2.f)) { // 0x41D156: vs the current destination (|d| <= 2, NaN passes), not the vehicle position
            ap->m_vecDestinationCoors = coors;
        }
        break;
    }
    default: { // Copy paste from `GetCarToGoToCoors`
        ap->m_nCarDrivingStyle = drivingStyle;
        ap->ClearTempAct();
        if (setCruiseSpeed) {
            ap->SetCruiseSpeed(20);
        }
        if (veh->GetStatus() != STATUS_GHOST) {
            veh->SetStatus(STATUS_PHYSICS);
        }
        ap->SetCarMission(
            CCarCtrl::JoinCarWithRoadSystemGotoCoors(veh, coors, false, false)
                ? MISSION_GOTOCOORDINATES_STRAIGHTLINE_ACCURATE
                : MISSION_GOTOCOORDINATES_ACCURATE,
            0
        );
        break;
    }
    }

    return (veh->GetPosition2D() - coors).Magnitude();
}

// 0x41D210
float CCarAI::GetCarToGoToCoorsRacing(CVehicle* veh, const CVector& coors, eCarDrivingStyle drivingStyle, bool setCruiseSpeed) {
    const auto ap = &veh->m_autoPilot;

    switch (ap->m_nCarMission) {
    case MISSION_GOTOCOORDINATES_RACING:
    case MISSION_GOTOCOORDINATES_STRAIGHTLINE: {
        if (!IsNearDestination(coors, ap->m_vecDestinationCoors, 2.f)) { // 0x41D298: vs the current destination (|d| <= 2, NaN passes), not the vehicle position
            ap->m_vecDestinationCoors = coors;
        }
        break;
    }
    default: {
        ap->m_nCarDrivingStyle = drivingStyle;
        ap->ClearTempAct();
        if (setCruiseSpeed) {
            ap->SetCruiseSpeed(20);
        }
        if (veh->GetStatus() != STATUS_GHOST) {
            veh->SetStatus(STATUS_PHYSICS);
        }
        ap->m_vecDestinationCoors = coors;
        ap->SetCarMission(MISSION_GOTOCOORDINATES_RACING, 0);
        CCarCtrl::JoinCarWithRoadSystemGotoCoors(veh, coors, false, false);
        break;
    }
    }

    return (veh->GetPosition2D() - coors).Magnitude();
}

// 0x41CFB0
float CCarAI::GetCarToGoToCoorsStraightLine(CVehicle* veh, const CVector& coors, eCarDrivingStyle drivingStyle, bool setCruiseSpeed) {
    const auto ap = &veh->m_autoPilot;

    switch (ap->m_nCarMission) {
    case MISSION_GOTOCOORDINATES_STRAIGHTLINE: {
        if (!IsNearDestination(coors, ap->m_vecDestinationCoors, 2.f)) { // 0x41CFC3: vs the current destination (|d| <= 2, NaN passes), not the vehicle position
            ap->m_vecDestinationCoors = coors;
        }
        break;
    }
    default: {
        ap->m_nCarDrivingStyle = drivingStyle;
        ap->ClearTempAct();
        if (setCruiseSpeed) {
            ap->SetCruiseSpeed(20);
        }
        if (veh->GetStatus() != STATUS_GHOST) {
            veh->SetStatus(STATUS_PHYSICS);
        }
        ap->m_vecDestinationCoors = coors;
        ap->SetCarMission(MISSION_GOTOCOORDINATES_STRAIGHTLINE, 0);
        // TODO/BUG: No `CCarCtrl::JoinCarWithRoadSystemGotoCoors` ?
        break;
    }
    }

    return (veh->GetPosition2D() - coors).Magnitude();
}

// 0x41D350
float CCarAI::GetCarToParkAtCoors(CVehicle* veh, const CVector& coors) {
    // 0x41D35B: the exe first calls GetCarToGoToCoors(veh, coors, DRIVING_STYLE_STOP_FOR_CARS, true) (result dropped); 0x41D368: it sets
    // byte 0x42C bit 2 (bParking), not bCanPark (bit 3)
    GetCarToGoToCoors(veh, coors, DRIVING_STYLE_STOP_FOR_CARS, true);
    veh->vehicleFlags.bParking = true;
    veh->m_autoPilot.SetCruiseSpeed(10);
    return (veh->GetPosition2D() - coors).Magnitude();
}

// 0x41D660
void CCarAI::MakeWayForCarWithSiren(CVehicle* carWithSiren) {
    // 0x41D668..0x41D6B8: the siren car's 2D speed; the exe returns when it is < 0.1 (the port had no such early out) and builds the
    // direction as speed * (1 / |speed|)
    const auto& sirenMS      = carWithSiren->GetMoveSpeed();
    const auto  sirenSpeed2D = (float)std::sqrt((x87d)sirenMS.y * sirenMS.y + (x87d)sirenMS.x * sirenMS.x);
    if (sirenSpeed2D < 0.1f) { // NaN does not return
        return;
    }
    const float     sirenRecip = 1.f / sirenSpeed2D;
    const CVector2D sirenDir{ sirenMS.x * sirenRecip, sirenMS.y * sirenRecip };

    for (auto& v : NOTSA_EXE_OR(GetVehiclePool()->GetAllValidReverse(), GetVehiclePool()->GetAllValid())) {
        if (!v.IsAutomobile() && !v.IsBike()) {
            continue;
        }
        if (!notsa::contains({ STATUS_SIMPLE, STATUS_PHYSICS }, v.GetStatus())) {
            continue;
        }
        if (!v.IsCreatedBy(RANDOM_VEHICLE)) {
            continue;
        }
        if (v.vehicleFlags.bIsLawEnforcer) {
            continue;
        }
        if (v.m_pDriver && !v.m_pDriver->IsCreatedBy(PED_GAME)) {
            continue;
        }
        if (carWithSiren == &v) { // Thank god they remembered to check this!
            continue;
        }
        if (v.vehicleFlags.bIsFireTruckOnDuty || v.vehicleFlags.bIsAmbulanceOnDuty) {
            continue;
        }
        if (v.vehicleFlags.bMadDriver) {
            continue;
        }
        if (v.GetVehicleModelInfo()->m_nVehicleClass == VEHICLE_CLASS_BIG) {
            continue;
        }
        if (!(std::abs(carWithSiren->GetPosition().z - v.GetPosition().z) < 5.f)) { // 0x41D7F1: NaN skips. TODO: Really should use a boundingbox height here instead....
            continue;
        }
        const CVector d      = v.GetPosition() - carWithSiren->GetPosition(); // (dx, dy) = [esp+0x10], [esp+0x14]
        const auto    distToCarWithSiren = d.Magnitude2D();
        if (!(sirenSpeed2D * 45.f + 40.f > distToCarWithSiren)) { // 0x41D860: skip on <= / NaN
            continue;
        }
        if (!(v.GetMoveSpeed().Magnitude2D() > 0.05f)) { // 0x41D885: the exe compares the 2D speed (port: its square), skip on <= / NaN
            continue;
        }
        const auto vehAP = &v.m_autoPilot;
        // 0x41D896: (dy * dirY + dx * dirX) / dist (port: dir . (d / dist))
        const float dirDot = (d.y * sirenDir.y + d.x * sirenDir.x) / distToCarWithSiren;
        if (!(dirDot > 0.8f)) { // 0x41D8B7 (<= or NaN): 0x41D9D5
            if (d.x * v.GetMoveSpeed().x + d.y * v.GetMoveSpeed().y < 0.f) { // Going in different directions?
                if (!notsa::contains({ TEMPACT_WAIT, TEMPACT_BRAKE }, vehAP->m_nTempAction)) {
                    vehAP->SetTempAction(TEMPACT_WAIT, 2'000);
                }
            }
        } else { // 0x41D8BD
            const float goingSameDirDot = sirenDir.y * v.GetForward().y + sirenDir.x * v.GetForward().x;
            if (goingSameDirDot > 0.7f || goingSameDirDot < -0.9f) { // 0x41D8DE
                if (!notsa::contains({ TEMPACT_SWIRVELEFT_STOP, TEMPACT_SWIRVERIGHT_STOP }, vehAP->m_nTempAction)) {
                    // 0x41D950: the side comes from the CROSS product dx * dirY - dy * dirX (> 0 => 0x14, left); the port used a dot product
                    const float cross = d.x * sirenDir.y - d.y * sirenDir.x;
                    eAutoPilotTempAction a = cross > 0.f
                        ? TEMPACT_SWIRVELEFT_STOP
                        : TEMPACT_SWIRVERIGHT_STOP;
                    if (goingSameDirDot < 0.f) {
                        a = a == TEMPACT_SWIRVELEFT_STOP
                            ? TEMPACT_SWIRVERIGHT_STOP
                            : TEMPACT_SWIRVELEFT_STOP;
                    }
                    if (a == TEMPACT_SWIRVERIGHT_STOP) {
                        a = TEMPACT_WAIT;
                    }
                    vehAP->SetTempAction(a, 2'500);
                }
                if (v.GetStatus() != STATUS_GHOST) {
                    v.SetStatus(STATUS_PHYSICS);
                }
            } else if (d.x * v.GetMoveSpeed().x + d.y * v.GetMoveSpeed().y < 0.f) { // 0x41D8FF
                // 0x41D910: the already-waiting test is {WAIT (1), BRAKE (0x18)}; the port tested the two swirve actions
                if (!notsa::contains({ TEMPACT_WAIT, TEMPACT_BRAKE }, vehAP->m_nTempAction)) {
                    vehAP->SetTempAction(TEMPACT_WAIT, 4'000);
                }
            }
        }
    }
}

// 0x41D3D0
void CCarAI::MellowOutChaseSpeed(CVehicle* vehicle) {
    const auto isPlayerInVeh = !!FindPlayerVehicle();
    // 0x41D40C..0x41D42C / 0x41D5FD..0x41D620: the exe sums the squares z, y, x ((z^2 + y^2) + x^2), not x, y, z
    const auto plyrToVehDist3D = [&] {
        const CVector d = vehicle->GetPosition() - FindPlayerCoors();
        return (float)std::sqrt(((x87d)d.z * d.z + (x87d)d.y * d.y) + (x87d)d.x * d.x);
    }();
    const auto desiredSpeed    = [&]() -> uint32 {
        switch (FindPlayerWanted()->GetWantedLevel()) {
        case eWantedLevel::WANTED_LEVEL_1: { // 0x41D438
            if (isPlayerInVeh) {
                if (plyrToVehDist3D < 10.0f) {
                    return 15;
                } else if (plyrToVehDist3D < 20.0f) {
                    return 22;
                }
            } else {
                if (plyrToVehDist3D < 20.0f) {
                    return 5;
                } else if (plyrToVehDist3D < 40.0f) {
                    return 13;
                }
            }
            return 25;
        }
        case eWantedLevel::WANTED_LEVEL_2: {
            if (isPlayerInVeh) {
                if (plyrToVehDist3D < 10.0f) {
                    return 27;
                } else if (plyrToVehDist3D < 20.0f) {
                    return 30;
                }
            } else {
                if (plyrToVehDist3D < 20.0f) {
                    return 5;
                } else if (plyrToVehDist3D < 40.0f) {
                    return 18;
                }
            }
            return 34;
        }
        }
        return (uint32)vehicle->m_autoPilot.m_nCruiseSpeed;
    }();
    vehicle->m_autoPilot.SetCruiseSpeed(
        // 0x41D5D7 / 0x41D628: |moveSpeed| < 0.07 (the exe takes the sqrt) and dist < 30 (strict)
        !isPlayerInVeh && desiredSpeed >= 10 && plyrToVehDist3D < 30.f && FindPlayerPed()->m_vecMoveSpeed.Magnitude() < 0.07f
            ? 10            // Clamp to 10
            : desiredSpeed
    );
}

// 0x41CB70
void CCarAI::MellowOutChaseSpeedBoat(CVehicle* vehicle) {
    assert(vehicle->IsBoat());
    vehicle->m_autoPilot.m_nCruiseSpeed = [&]() -> int32 {
        switch (FindPlayerWanted()->GetWantedLevel()) {
        case eWantedLevel::WANTED_CLEAN:    return 8;
        case eWantedLevel::WANTED_LEVEL_1:  return 10;
        case eWantedLevel::WANTED_LEVEL_2:  return 15;
        case eWantedLevel::WANTED_LEVEL_3:  return 20;
        case eWantedLevel::WANTED_LEVEL_4:  return 25;
        case eWantedLevel::WANTED_LEVEL_5:  return 30;
        case eWantedLevel::WANTED_LEVEL_6:  return 40;
        default: return vehicle->m_autoPilot.m_nCruiseSpeed; // 0x41CBDC: out of range wanted level => nothing is stored
        }
    }();
}

// unused
// 0x41C900
void CCarAI::TellCarToBlockOtherCar(CVehicle* vehicle1, CVehicle* vehicle2) {
    vehicle1->m_autoPilot.m_TargetEntity = vehicle2;
    CEntity::SafeRegisterRef(vehicle1->m_autoPilot.m_TargetEntity);
    CCarCtrl::JoinCarWithRoadSystem(vehicle1);
    vehicle1->m_autoPilot.m_nCarMission  = MISSION_BLOCKCAR_FARAWAY;
    vehicle1->vehicleFlags.bEngineOn     = vehicle1->vehicleFlags.bEngineBroken == 0;
    vehicle1->m_autoPilot.m_nCruiseSpeed = std::max(vehicle1->m_autoPilot.m_nCruiseSpeed, (uint8)6);
}

// 0x41C960
void CCarAI::TellCarToFollowOtherCar(CVehicle* follower, CVehicle* toFollow, float radius) {
    follower->m_autoPilot.m_TargetEntity = toFollow;
    CEntity::SafeRegisterRef(follower->m_autoPilot.m_TargetEntity);

    CCarCtrl::JoinCarWithRoadSystem(follower);

    follower->m_autoPilot.m_nCarMission     = MISSION_FOLLOWCAR_FARAWAY;
    follower->vehicleFlags.bEngineOn        = follower->vehicleFlags.bEngineBroken == 0;
    follower->m_autoPilot.m_nCruiseSpeed    = std::max(follower->m_autoPilot.m_nCruiseSpeed, (uint8)6);
    follower->m_autoPilot.m_ucCarFollowDist = NOTSA_FTOL(uint8, radius);
}

// unused
// 0x41C8A0
void CCarAI::TellCarToRamOtherCar(CVehicle* vehicle1, CVehicle* vehicle2) {
    vehicle1->m_autoPilot.m_TargetEntity = vehicle2;
    CEntity::SafeRegisterRef(vehicle1->m_autoPilot.m_TargetEntity);
    CCarCtrl::JoinCarWithRoadSystem(vehicle1);
    vehicle1->m_autoPilot.m_nCarMission  = MISSION_RAMCAR_FARAWAY;
    vehicle1->vehicleFlags.bEngineOn     = vehicle1->vehicleFlags.bEngineBroken == 0;
    vehicle1->m_autoPilot.m_nCruiseSpeed = std::max(vehicle1->m_autoPilot.m_nCruiseSpeed, (uint8)6);
}

// 0x41C760
void CCarAI::TellOccupantsToLeaveCar(CVehicle* vehicle) {
    // @return true if a new leave-car task was given
    auto TellToLeaveCar = [vehicle](CPed* ped) {
        if (!ped) {
            return false;
        }

        CTaskComplexCopInCar* task = ped->GetTaskManager().Find<CTaskComplexCopInCar>(false);
        if (task) {
            task->m_flag0x2 = true;
            return false;
        }
        ped->GetTaskManager().SetTask(new CTaskComplexLeaveCar{ vehicle, TARGET_DOOR_FRONT_LEFT, 0, true, false }, TASK_PRIMARY_PRIMARY, false);
        return true;
    };

    TellToLeaveCar(vehicle->m_pDriver);

    // 0x41C7F2: the exe walks the first m_nNumPassengers slots (not m_nMaxPassengers), and for a passenger that gets a new
    // leave-car task it calls rand() once after SetTask and drops the result (0x41C874). The driver path has no such call.
    for (const auto passenger : vehicle->m_apPassengers | rngv::take(vehicle->m_nNumPassengers)) {
        if (TellToLeaveCar(passenger)) {
            (void)CGeneral::GetRandomNumber();
        }
    }
}

// 0x41DA30
void CCarAI::UpdateCarAI(CVehicle* veh) {
    const auto ap = &veh->m_autoPilot;
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog194Entry(veh, "entry"); // BOOTLOG194 (log only)
    notsa::rr::BootLog194Msg(veh, "UpdateCarAI.rec recId=%d useCarAI=%d subHeli=%d", (int)ap->m_vehicleRecordingId, ap->m_vehicleRecordingId >= 0 ? (int)CVehicleRecording::bUseCarAI[ap->m_vehicleRecordingId] : -1, (int)veh->IsSubHeli());
#endif

    if (ap->m_vehicleRecordingId >= 0 && (!CVehicleRecording::bUseCarAI[ap->m_vehicleRecordingId] || veh->IsSubHeli())) {
        return;
    }

    if (ap->m_nCarMission == MISSION_PLANE_ATTACK_PLAYER_POLICE) { // 0x41DAA0
        const auto wntd = FindPlayerWanted();
        if (wntd->GetWantedLevel() < eWantedLevel::WANTED_LEVEL_3 || !FindPlayerVehicle()) {
            ap->m_vecDestinationCoors = CVector{-6'000.f, 10'000.f, 500.f}; // 0x41DAB6: 0x461C4000 = +10000 (port had -10000)
            ap->SetCarMission(MISSION_PLANE_FLYTOCOORS); // 0x41DAE5: mov [veh + 0x3BA], 0x16
        }
    }

    if (veh->vehicleFlags.bIsLawEnforcer) { // 0x41DAF8
        switch (ap->m_nCarMission) {
        case MISSION_BLOCKPLAYER_FARAWAY:
        case MISSION_RAMPLAYER_FARAWAY:
        case MISSION_BLOCKPLAYER_CLOSE:
        case MISSION_RAMPLAYER_CLOSE:
        case MISSION_APPROACHPLAYER_FARAWAY:
        case MISSION_APPROACHPLAYER_CLOSE:
        case MISSION_KILLPED_FARAWAY:
        case MISSION_KILLPED_CLOSE:
            ap->SetCruiseSpeed(FindPoliceCarSpeedForWantedLevel(veh));
        }
    }

    const auto& vehPos    = veh->GetPosition();
    const auto  plyrVeh   = FindPlayerVehicle();
    const auto  plyr      = FindPlayerPed();
    const auto  plyrCoors = FindPlayerCoors();

#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog194Msg(veh, "UpdateCarAI.statusSwitch status=%d mission=%d law=%d plyrVeh=%p plyrCoors=%s,%s,%s vehPos=%s,%s,%s", (int)veh->GetStatus(), (int)ap->m_nCarMission, (int)veh->vehicleFlags.bIsLawEnforcer, (void*)plyrVeh, notsa::rr::BootLog194Fl(plyrCoors.x), notsa::rr::BootLog194Fl(plyrCoors.y), notsa::rr::BootLog194Fl(plyrCoors.z), notsa::rr::BootLog194Fl(vehPos.x), notsa::rr::BootLog194Fl(vehPos.y), notsa::rr::BootLog194Fl(vehPos.z)); // BOOTLOG194 (log only)
#endif
    switch (veh->GetStatus()) {
    case STATUS_SIMPLE:
    case STATUS_PHYSICS:
    case STATUS_GHOST: {
        switch (ap->m_nCarMission) {
        case MISSION_RAMPLAYER_FARAWAY: // 0x41DB72 - If close enough switch to `MISSION_RAMPLAYER_CLOSE`
        case MISSION_BLOCKPLAYER_FARAWAY: { // 0x41DF54 (was missing in the port: fell into `default`); same code with 5 / BLOCKPLAYER_CLOSE
            // The exe compares the sqrt'd 2D distance (player *coors*, i.e. the player vehicle if any) against the float switch distance
            const auto dist = (plyrCoors - vehPos).Magnitude2D();
            if (   dist < FindSwitchDistanceClose(veh)
                || EntitiesGoHeadOn(FindPlayerEntity(-1), veh) && dist < 40.f // exe passes FindPlayerEntity (vehicle if driving), not the ped
            ) {
                ap->SetCarMission(ap->m_nCarMission == MISSION_RAMPLAYER_FARAWAY ? MISSION_RAMPLAYER_CLOSE : MISSION_BLOCKPLAYER_CLOSE);
                if (veh->UsesSiren()) {
                    veh->vehicleFlags.bSirenOrAlarm = true;
                }
            }
            BackToCruisingIfNoWantedLevel(veh);
            break;
        }
        case MISSION_RAMPLAYER_CLOSE: // 0x41DC92
        case MISSION_BLOCKPLAYER_CLOSE: // 0x41E07D (This and `MISSION_RAMPLAYER_CLOSE` have very similar code, so i combined them. (The code below is based on it [0x41DC92])
        {
            const auto dist = (plyrCoors - vehPos).Magnitude2D();
            const auto isRam = ap->m_nCarMission == MISSION_RAMPLAYER_CLOSE;
            const auto maxSpeed = isRam ? 0.05f : 0.04f; // 0x858C28 / 0x858CEC

            if (FindSwitchDistanceFar(veh) < dist) { // 0x41DD4F | 0x41E13A
                if (!CCarCtrl::JoinCarWithRoadSystemGotoCoors(veh, FindPlayerCoors(), true, false)) {
                    ap->m_nCarMission               = isRam ? MISSION_RAMPLAYER_FARAWAY : MISSION_BLOCKPLAYER_FARAWAY; // exe: 2 / 4 (port: always 2)
                    veh->m_HornCounter             = 0;
                    veh->vehicleFlags.bSirenOrAlarm = false;
                }
            } else {
                if (isRam) { // 0x41DDA2
                    if (plyrVeh && veh->GetHasCollidedWith(plyrVeh)) {
                        if (!notsa::contains({ TEMPACT_TURNLEFT, TEMPACT_TURNRIGHT }, ap->m_nTempAction)) {
                            ap->SetTempAction(
                                TEMPACT_REVERSE,
                                plyrVeh->GetMoveSpeed().Magnitude() < maxSpeed
                                    ? 800
                                    : 50
                            );
                        }
                    }
                }

                if (plyrVeh && plyrVeh->GetMoveSpeed().Magnitude() < maxSpeed) { // 0x41DE22 | 0x41E18D: the sum is converted as a whole (exe: ftol(ts * 16.666666 + timer))
                    veh->m_nCopsInCarTimer = NOTSA_FTOL(int16, CTimer::GetTimeStep() * (1000.f / 60.f) + (float)veh->m_nCopsInCarTimer);
                } else {
                    veh->m_nCopsInCarTimer = 0;
                }

                if (   !plyrVeh // 0x41DE95 | 0x41E1F0
                    || plyrVeh->IsUpsideDown()
                    || plyrVeh->GetMoveSpeed().Magnitude() < maxSpeed && veh->m_nCopsInCarTimer > 2500
                ) {
                    if (!veh->vehicleFlags.bIsLawEnforcer) { // 0x41DED4 | 0x41E23F
                        break; // 0x41FADB: non law enforcers skip the Mellow/BackToCruising tail
                    }
                    if ((veh->GetModelId() != MODEL_RHINO || veh->m_nRandomSeed > 10'000) && dist < 10.f) { // 0x41DEE1 | 0x41E254
                        TellOccupantsToLeaveCar(veh);
                        ap->SetCruiseSpeed(0);
                        ap->SetCarMission(MISSION_NONE);
                        if (plyr->GetWantedLevel() <= eWantedLevel::WANTED_LEVEL_1) {
                            veh->vehicleFlags.bSirenOrAlarm = false;
                        }
                    }
                }
            }

            if (veh->vehicleFlags.bIsLawEnforcer) { // 0x41DF33 | 0x41E29E: reached from every path (the port only ran it after the far branch)
                MellowOutChaseSpeed(veh);
                BackToCruisingIfNoWantedLevel(veh);
            }

            break;
        }
        case MISSION_GOTOCOORDINATES: { // 0x41E2BF - If close enough switch to `MISSION_GOTOCOORDS_STRAIGHT`
            if ((veh->GetPosition() - ap->m_vecDestinationCoors).Magnitude2D() < FindSwitchDistanceClose(veh)) { // exe: sqrt'd, strict
                ap->SetCarMission(MISSION_GOTOCOORDINATES_STRAIGHTLINE);
            }
            break;
        }
        case MISSION_GOTOCOORDINATES_STRAIGHTLINE: { // 0x41E3B1
            const auto distToDest = (veh->GetPosition() - ap->m_vecDestinationCoors).Magnitude2D(); // exe: sqrt'd compares (0x41E3F4)

            if (distToDest < 3.f) {
                ap->ClearTempAct();
                ap->ClearCarMission();
            }
            else if (distToDest > (float)ap->m_nStraightLineDistance + 5.f && CTimer::GetFrameCounter() % 8 == 0) { // exe: fxch + fcompp, strict
                ap->ClearTempAct();
                ap->SetCarMission(
                    CCarCtrl::JoinCarWithRoadSystemGotoCoors(veh, ap->m_vecDestinationCoors, true, false)
                    ? MISSION_GOTOCOORDINATES_STRAIGHTLINE
                    : MISSION_GOTOCOORDINATES
                );
            }

            break;
        }
        case MISSION_EMERGENCYVEHICLE_STOP:
        case MISSION_PROTECTION_REAR:
        case MISSION_PROTECTION_FRONT:
            break;
        case MISSION_GOTOCOORDINATES_ACCURATE: { // 0x41E338 (Pretty much copy paste `MISSION_GOTOCOORDINATES`)
            if ((veh->GetPosition() - ap->m_vecDestinationCoors).Magnitude2D() < FindSwitchDistanceClose(veh)) { // exe: sqrt'd, strict
                ap->SetCarMission(MISSION_GOTOCOORDINATES_STRAIGHTLINE_ACCURATE);
            }
            break;
        }
        case MISSION_GOTOCOORDINATES_STRAIGHTLINE_ACCURATE: { // 0x41E473 (Pretty much copy paste `MISSION_GOTOCOORDINATES_STRAIGHTLINE`)
            const auto distToDest2D = (veh->GetPosition() - ap->m_vecDestinationCoors).Magnitude2D();

            if (distToDest2D < 1.f) { // Inverted
                ap->ClearTempAct();
                ap->ClearCarMission();
                if (veh->vehicleFlags.bParking) {
                    TellOccupantsToLeaveCar(veh);
                    veh->vehicleFlags.bParking = false;
                }
            }
            else if (distToDest2D > (float)ap->m_nStraightLineDistance + 5.f && CTimer::GetFrameCounter() % 8 == 0) {
                ap->ClearTempAct();
                ap->SetCarMission(
                    CCarCtrl::JoinCarWithRoadSystemGotoCoors(veh, ap->m_vecDestinationCoors, true, false)
                    ? MISSION_GOTOCOORDINATES_STRAIGHTLINE_ACCURATE
                    : MISSION_GOTOCOORDINATES_ACCURATE
                );
            }

            break;
        }
        case MISSION_RAMCAR_FARAWAY: { // 0x41E568 (Pretty much copy-paste `MISSION_GOTOCOORDINATES_STRAIGHTLINE`)
            if (!ap->m_TargetEntity) { // Entity was destroyed
                ap->ClearCarMission();
                break;
            }

            if ((veh->GetPosition() - ap->m_TargetEntity->GetPosition()).Magnitude2D() < FindSwitchDistanceClose(veh)) {
                ap->SetCarMission(MISSION_RAMCAR_CLOSE);
            }

            break;
        }
        case MISSION_RAMCAR_CLOSE: { // 0x41E642
            if (!ap->m_TargetEntity) {
                ap->SetCarMission(MISSION_CRUISE); // Weird, above it was `NONE`
                break;
            }

            if (ap->m_TargetEntity == FindPlayerVehicle(-1, false)) { // 0x41E666 (missing in the port)
                BackToCruisingIfNoWantedLevel(veh);
            }

            if (FindSwitchDistanceFar(veh) < (veh->GetPosition() - ap->m_TargetEntity->GetPosition()).Magnitude2D()) { // Inverted
                ap->SetCarMission(MISSION_RAMCAR_FARAWAY);
                CCarCtrl::JoinCarWithRoadSystem(veh);
            }
            else {
                if (veh->GetHasCollidedWith(ap->m_TargetEntity) && veh->GetMoveSpeed().Magnitude() < 0.04f) {
                    ap->SetTempAction(TEMPACT_REVERSE, 800);
                }
            }

            break;
        }
        case MISSION_BLOCKCAR_FARAWAY: { // 0x41E79D
            if (!ap->m_TargetEntity) {
                ap->ClearCarMission();
                break;
            }

            if ((veh->GetPosition() - ap->m_TargetEntity->GetPosition()).Magnitude2D() < FindSwitchDistanceClose(veh)) {
                ap->SetCarMission(MISSION_BLOCKCAR_CLOSE);
                if (veh->UsesSiren()) {
                    veh->vehicleFlags.bSirenOrAlarm = true;
                }
            }

            break;
        }
        case MISSION_BLOCKCAR_CLOSE: { // 0x41E88D
            if (!ap->m_TargetEntity) {
                ap->ClearCarMission();
                break;
            }

            if (FindSwitchDistanceFar(veh) < (veh->GetPosition() - ap->m_TargetEntity->GetPosition()).Magnitude2D()) { // 0x41E944: Far (port: Close, non-strict)
                ap->SetCarMission(MISSION_BLOCKCAR_FARAWAY); // 0x41E965: mov [veh + 0x3BA], 0x11 (missing in the port)
                veh->vehicleFlags.bSirenOrAlarm = false;
                veh->m_HornCounter              = 0;
                CCarCtrl::JoinCarWithRoadSystem(veh);
            }

            break;
        }
        case MISSION_BOAT_ATTACKPLAYER: { // 0x41EE05
            if (!veh->vehicleFlags.bIsLawEnforcer) {
                break;
            }
            if (!plyrVeh) {
                ap->SetCarMission(MISSION_BOAT_CIRCLEPLAYER);
            }
            MellowOutChaseSpeedBoat(veh);
            BackToCruisingIfNoWantedLevel(veh);
            break;
        }

        case MISSION_SLOWLY_DRIVE_TOWARDS_PLAYER_1: { // 0x41EB46
            if ((veh->GetPosition() - ap->m_vecDestinationCoors).Magnitude2D() < 1.5f) {
                ap->SetCarMission(MISSION_SLOWLY_DRIVE_TOWARDS_PLAYER_2);
            }
            BackToCruisingIfNoWantedLevel(veh); // 0x41EBA2: unconditional (missing in the port)
            break;
        }
        case MISSION_SLOWLY_DRIVE_TOWARDS_PLAYER_2: { // 0x41EBB9
            const auto vehToPlayerDist2D = (FindPlayerCoors() - veh->GetPosition()).Magnitude2D();
            const auto leave = [&] { // 0x41EC86 / 0x41ED01
                TellOccupantsToLeaveCar(veh);
                ap->SetCruiseSpeed(0);
                ap->SetCarMission(MISSION_STOP_FOREVER);
            };
            if (vehToPlayerDist2D < 13.f) { // 0x41EC78: runs, then falls into the next test (so `leave` can run twice, as in the exe)
                leave();
            }
            if (vehToPlayerDist2D > 70.f || FindPlayerWanted()->m_bEverybodyBackOff) { // 0x41ECA0 / 0x41ECB4
                leave();
                break;
            }
            if (!veh->vehicleFlags.bIsLawEnforcer) { // 0x41ECBF
                break;
            }
            if (FindPlayerPed()->GetWantedLevel() == eWantedLevel::WANTED_CLEAN || FindPlayerWanted()->PoliceBackOff() || CCullZones::NoPolice()) { // 0x41ECD8..0x41ECF3
                leave();
            }
            break;
        }
        case MISSION_BLOCKPLAYER_FORWARDANDBACK: { // 0x41ED1C
            // 0x41ED1C..0x41EDEE: d = player - vehicle (2D, floats); len = sqrt(dy*dy + dx*dx) clamped up to 0.001 (a NaN len passes);
            // inv = 1/len (float); mission 5 if there is no player vehicle or inv*dy*ps.y + inv*dx*ps.x > 0.05 (strict).
            // The port normalised (vehicle - player) as a 3D vector (wrong sign, z in the length, no guard).
            const float fbDx  = plyrCoors.x - vehPos.x;
            const float fbDy  = plyrCoors.y - vehPos.y;
            const x87d  fbLen = std::sqrt((x87d)fbDy * fbDy + (x87d)fbDx * fbDx);
            const float fbLenClamped = (float)((x87d)0.001f > fbLen ? (x87d)0.001f : fbLen);
            const float fbInv = (float)((x87d)1.0 / fbLenClamped);
            const auto& fbPlyrSpeed = FindPlayerSpeed();
            if (!plyrVeh || (((x87d)fbInv * fbDy) * fbPlyrSpeed.y + ((x87d)fbInv * fbDx) * fbPlyrSpeed.x) > (x87d)0.05f) {
                ap->SetCarMission(MISSION_BLOCKPLAYER_CLOSE);
            }
            BackToCruisingIfNoWantedLevel(veh);
            break;
        }
        case MISSION_ESCORT_LEFT:
        case MISSION_ESCORT_RIGHT:
        case MISSION_ESCORT_REAR:
        case MISSION_ESCORT_FRONT: { // 0x41F771
            if (ap->m_nStraightLineDistance >= 240) {
                break;
            }

            if (FindSwitchDistanceFar(veh) < (veh->GetPosition() - FindPlayerCoors()).Magnitude2D()) {
                if (!CCarCtrl::JoinCarWithRoadSystemGotoCoors(veh, FindPlayerCoors())) {
                    ap->m_nCarMission = [&]{
                        switch (ap->m_nCarMission) {
                        case MISSION_ESCORT_LEFT:  return MISSION_ESCORT_LEFT_FARAWAY;
                        case MISSION_ESCORT_RIGHT: return MISSION_ESCORT_RIGHT_FARAWAY;
                        case MISSION_ESCORT_REAR:  return MISSION_ESCORT_REAR_FARAWAY;
                        case MISSION_ESCORT_FRONT: return MISSION_ESCORT_FRONT_FARAWAY;
                        default:                   NOTSA_UNREACHABLE_RET(MISSION_ESCORT_LEFT_FARAWAY);
                        }
                    }();
                }
            }

            break;
        }
        case MISSION_APPROACHPLAYER_FARAWAY: { // 0x41F033
#ifdef NOTSA_STATEHASH
            notsa::rr::BootLog194Msg(veh, "branch APPROACHPLAYER_FARAWAY d=%s close=%s", notsa::rr::BootLog194Fl((FindPlayerCoors() - veh->GetPosition()).Magnitude2D()), notsa::rr::BootLog194Fl(FindSwitchDistanceClose(veh))); // BOOTLOG194 (log only)
#endif
            if ((FindPlayerCoors() - veh->GetPosition()).Magnitude2D() < FindSwitchDistanceClose(veh)) {
                ap->SetCarMission(MISSION_APPROACHPLAYER_CLOSE);
                if (veh->UsesSiren()) {
                    veh->vehicleFlags.bSirenOrAlarm = true;
                }
            }
            CCarAI::BackToCruisingIfNoWantedLevel(veh);
            break;
        }
        case MISSION_APPROACHPLAYER_CLOSE: { // 0x41F12D
            const auto vehToPlyrDist2D = (FindPlayerCoors() - veh->GetPosition()).Magnitude2D();
#ifdef NOTSA_STATEHASH
            notsa::rr::BootLog194Msg(veh, "branch APPROACHPLAYER_CLOSE d=%s d_dec=%.9g far=%s near=%d plyrVeh=%p plyrVehSpd=%s upsideDown=%d timerBefore=%d timeStepMS=%u thr=%d law=%d dLt10=%d", notsa::rr::BootLog194Fl(vehToPlyrDist2D), (double)vehToPlyrDist2D, notsa::rr::BootLog194Fl(FindSwitchDistanceFar(veh)), (int)!(FindSwitchDistanceFar(veh) < vehToPlyrDist2D), (void*)plyrVeh, plyrVeh ? notsa::rr::BootLog194Fl(plyrVeh->GetMoveSpeed().Magnitude()) : "-", plyrVeh ? (int)plyrVeh->IsUpsideDown() : -1, (int)veh->m_nCopsInCarTimer, (unsigned)NOTSA_FTOL(uint32, CTimer::GetTimeStepInMS()), veh->GetModelId() == MODEL_COPBIKE ? 2500 : 20000, (int)veh->vehicleFlags.bIsLawEnforcer, (int)(vehToPlyrDist2D < 10.f)); // BOOTLOG194 (log only)
            notsa::rr::BootLog194Task(veh, "close.pre");
#endif

            if (!(FindSwitchDistanceFar(veh) < vehToPlyrDist2D)) { // 0x41F1EF: jp => near branch (also for NaN)
                if (plyrVeh && plyrVeh->GetMoveSpeed().Magnitude() < 0.05f) {
                    veh->m_nCopsInCarTimer += NOTSA_FTOL(uint32, CTimer::GetTimeStepInMS());
                } else {
                    veh->m_nCopsInCarTimer = 0;
                }

                if ((!plyrVeh || plyrVeh->IsUpsideDown() || veh->m_nCopsInCarTimer > (veh->GetModelId() == MODEL_COPBIKE ? 2500 : 20'000)) && veh->vehicleFlags.bIsLawEnforcer && vehToPlyrDist2D < 10.f) { // 0x41F2EB: timer > thr, dist < 10 (both strict)
#ifdef NOTSA_STATEHASH
                    notsa::rr::BootLog194Msg(veh, "close.taken LEAVE (timerAfter=%d)", (int)veh->m_nCopsInCarTimer); // BOOTLOG194 (log only)
#endif
                    TellOccupantsToLeaveCar(veh);
                    ap->ClearCarMission();
                    ap->SetCruiseSpeed(0);
                    if (FindPlayerWanted()->GetWantedLevel() <= eWantedLevel::WANTED_LEVEL_1) {
                        veh->vehicleFlags.bSirenOrAlarm = false;
                    }
                } else if (veh->GetModelId() == MODEL_COPBIKE && veh->m_pDriver) {
                    const auto tUseSeq = notsa::dyn_cast_if_present<CTaskComplexSequence>(veh->m_pDriver->GetTaskManager().GetTaskPrimary(TASK_PRIMARY_PRIMARY));
#ifdef NOTSA_STATEHASH
                    notsa::rr::BootLog194Msg(veh, "close.taken COPBIKE-SEQ-BRANCH (timerAfter=%d) tUseSeq=%p willCreate=%d", (int)veh->m_nCopsInCarTimer, (void*)tUseSeq, (int)(!tUseSeq || (!tUseSeq->Contains(TASK_COMPLEX_ENTER_CAR_AS_DRIVER)) && !tUseSeq->Contains(TASK_SIMPLE_GANG_DRIVEBY))); // BOOTLOG194 (log only)
#endif
                    if (!tUseSeq || (!tUseSeq->Contains(TASK_COMPLEX_ENTER_CAR_AS_DRIVER)) && !tUseSeq->Contains(TASK_SIMPLE_GANG_DRIVEBY)) { 
                        veh->m_pDriver->GetEventGroup().Add(
                            CEventScriptCommand{
                                TASK_PRIMARY_PRIMARY,
                                new CTaskComplexSequence{
                                    new CTaskComplexEnterCarAsDriver{veh},
                                    new CTaskSimpleGangDriveBy{FindPlayerPed(), nullptr, 50.f, 50, eDrivebyStyle::AI_ALL_DIRN, false}
                                }
                            }
                        );
                        veh->m_pDriver->SetCurrentWeapon(WEAPON_PISTOL_SILENCED);
                    }
                }
            } else if (!CCarCtrl::JoinCarWithRoadSystemGotoCoors(veh, FindPlayerCoors())) {
#ifdef NOTSA_STATEHASH
                notsa::rr::BootLog194Msg(veh, "close.taken FAR->FARAWAY"); // BOOTLOG194 (log only)
#endif
                veh->vehicleFlags.bSirenOrAlarm = false;
                veh->m_HornCounter              = 0;
                ap->SetCarMission(MISSION_APPROACHPLAYER_FARAWAY);
            }
#ifdef NOTSA_STATEHASH
            notsa::rr::BootLog194Msg(veh, "close.end timer=%d mission=%d", (int)veh->m_nCopsInCarTimer, (int)ap->m_nCarMission); // BOOTLOG194 (log only)
            notsa::rr::BootLog194Task(veh, "close.post");
#endif

            if (veh->vehicleFlags.bIsLawEnforcer) {
                MellowOutChaseSpeed(veh);
            }
            BackToCruisingIfNoWantedLevel(veh);
            break;
        }
        case MISSION_FOLLOWCAR_FARAWAY: { // 0x41E989
            if (!ap->m_TargetEntity) {
                ap->ClearCarMission();
                break;
            }

            if ((veh->GetPosition() - ap->m_TargetEntity->GetPosition()).Magnitude2D() < FindSwitchDistanceClose(veh)) {
                ap->SetCarMission(MISSION_FOLLOWCAR_CLOSE);
            }

            break;
        }
        case MISSION_FOLLOWCAR_CLOSE: { // 0x41EA63
            if (!ap->m_TargetEntity) {
                ap->ClearCarMission();
                break;
            }

            if (FindSwitchDistanceFar(veh) < (veh->GetPosition() - ap->m_TargetEntity->GetPosition()).Magnitude2D()) {
                ap->SetCarMission(MISSION_FOLLOWCAR_FARAWAY);
                CCarCtrl::JoinCarWithRoadSystem(veh);
            }

            break;
        }
        case MISSION_KILLPED_FARAWAY: { // 0x41EE76
            if (!ap->m_TargetEntity) {
                ap->ClearCarMission();
                break;
            }

            if ((veh->GetPosition() - ap->m_TargetEntity->GetPosition()).Magnitude2D() < FindSwitchDistanceClose(veh)) { // 0x41EF1B..0x41EF3E: Close, strict (port: Far)
                ap->SetCarMission(MISSION_KILLPED_CLOSE);
            }

            break;
        }
        case MISSION_KILLPED_CLOSE: { // 0x41EF50
            if (!ap->m_TargetEntity) {
                ap->ClearCarMission();
                break;
            }

            if (FindSwitchDistanceFar(veh) < (veh->GetPosition() - ap->m_TargetEntity->GetPosition()).Magnitude2D()) {
                ap->SetCarMission(MISSION_KILLPED_FARAWAY);
                CCarCtrl::JoinCarWithRoadSystem(veh);
            }

            break;
        }
        case MISSION_DO_DRIVEBY_CLOSE: { // 0x41F5B1
            if (!ap->m_TargetEntity) {
                ap->ClearCarMission();
                break;
            }

            if (FindSwitchDistanceFar(veh) < (veh->GetPosition() - ap->m_TargetEntity->GetPosition()).Magnitude2D()) {
                ap->SetCarMission(MISSION_DO_DRIVEBY_FARAWAY);
                CCarCtrl::JoinCarWithRoadSystem(veh);
            }

            break;
        }
        case MISSION_DO_DRIVEBY_FARAWAY: { // 0x41F4D7
            if (!ap->m_TargetEntity) {
                ap->ClearCarMission();
                break;
            }

            if ((veh->GetPosition() - ap->m_TargetEntity->GetPosition()).Magnitude2D() < FindSwitchDistanceClose(veh)) {
                ap->SetCarMission(MISSION_DO_DRIVEBY_CLOSE);
            }

            break;
        }
        case MISSION_BOAT_CIRCLEPLAYER: { // 0x41EE3D
            if (veh->vehicleFlags.bIsLawEnforcer) {
                if (plyrVeh) {
                    ap->SetCarMission(MISSION_BOAT_ATTACKPLAYER);
                }
                ap->SetCruiseSpeed(10);
                BackToCruisingIfNoWantedLevel(veh);
            }
            break;
        }
        case MISSION_ESCORT_LEFT_FARAWAY:
        case MISSION_ESCORT_RIGHT_FARAWAY:
        case MISSION_ESCORT_REAR_FARAWAY:
        case MISSION_ESCORT_FRONT_FARAWAY: {
            if ((veh->GetPosition() - FindPlayerCoors()).Magnitude2D() < FindSwitchDistanceClose(veh)) {
                ap->m_nCarMission = [&]{
                    switch (ap->m_nCarMission) {
                    case MISSION_ESCORT_LEFT_FARAWAY:  return MISSION_ESCORT_LEFT;
                    case MISSION_ESCORT_RIGHT_FARAWAY: return MISSION_ESCORT_RIGHT;
                    case MISSION_ESCORT_REAR_FARAWAY:  return MISSION_ESCORT_REAR;
                    case MISSION_ESCORT_FRONT_FARAWAY: return MISSION_ESCORT_FRONT;
                    default:                           NOTSA_UNREACHABLE_RET(MISSION_ESCORT_LEFT);
                    }
                }();
            }
            break;
        }
        default: {
#ifdef NOTSA_STATEHASH
            notsa::rr::BootLog194Msg(veh, "branch DEFAULT mission=%d law=%d wanted=%d noPolice=%d", (int)ap->m_nCarMission, (int)veh->vehicleFlags.bIsLawEnforcer, (int)FindPlayerWanted()->GetWantedLevel(), (int)CCullZones::NoPolice()); // BOOTLOG194 (log only)
#endif
            if (!veh->vehicleFlags.bIsLawEnforcer) {
                break;
            }

            if (FindPlayerWanted()->GetWantedLevel() <= eWantedLevel::WANTED_CLEAN || CCullZones::NoPolice()) {
                break;
            }

            if (std::abs(plyrCoors.x - vehPos.x) >= 10.f || std::abs(plyrCoors.y - vehPos.y) >= 10.f) { // 0x41F9B4
                ap->SetCruiseSpeed(FindPoliceCarSpeedForWantedLevel(veh));

                if (veh->GetStatus() != STATUS_GHOST) {
                    veh->SetStatus(STATUS_PHYSICS);
                }

                switch (veh->GetVehicleAppearance()) {
                case VEHICLE_APPEARANCE_BOAT: ap->SetCarMission(FindPoliceBoatMissionForWantedLevel()); break;
                case VEHICLE_APPEARANCE_BIKE: ap->SetCarMission(FindPoliceBikeMissionForWantedLevel()); break;
                default:                      ap->SetCarMission(FindPoliceCarMissionForWantedLevel());  break;
                }

                ap->ClearTempAct();
                ap->m_nCarDrivingStyle = DRIVING_STYLE_AVOID_CARS;
            } else if (ap->m_nCarMission == MISSION_CRUISE) { // 0x41F9CE
                if (veh->GetStatus() != STATUS_GHOST) {
                    veh->SetStatus(STATUS_PHYSICS);
                }

                TellOccupantsToLeaveCar(veh);

                ap->SetCruiseSpeed(0);
                ap->ClearCarMission();
                if (FindPlayerWanted()->GetWantedLevel() <= eWantedLevel::WANTED_LEVEL_1) {
                    veh->vehicleFlags.bSirenOrAlarm = false;
                }
            }

            break;
        }
        }
        break;
    }
    case STATUS_ABANDONED:
    case STATUS_WRECKED: {
        ap->SetCruiseSpeed(0);
        ap->SetCarMission(MISSION_NONE);
        break;
    }
    }

#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog194Msg(veh, "afterSwitch mission=%d status=%d", (int)ap->m_nCarMission, (int)veh->GetStatus()); // BOOTLOG194 (log only)
#endif
    // 0x41E2A5 [It's actually here, not inside the switch]
    if (veh->vehicleFlags.bIsLawEnforcer) {
        if (FindPlayerWanted()->GetWantedLevel() >= eWantedLevel::WANTED_LEVEL_1) {
            if (CCullZones::PoliceAbandonCars()) { // 0x41FABB (port: CamCloseInForPlayer)
                TellOccupantsToLeaveCar(veh);
                ap->SetCarMission(MISSION_NONE);
                ap->SetCruiseSpeed(0);
            }
        }
    }

    const auto vehMvSpeed2DSq = veh->GetMoveSpeed().SquaredMagnitude2D();

    if (vehMvSpeed2DSq > 0.00250000018f) { // 0x41FAFD: fcomp + jne => strict; exe float 0.0025 (0x858CD8)
        ap->m_nTimeSwitchedToRealPhysics = CTimer::GetTimeInMS();
        ap->m_nTimeToStartMission        = CTimer::GetTimeInMS();
    }

    if (ap->m_nTempAction == TEMPACT_NONE) { // 0x41FB1B
        // exe 0x41FB29-0x41FB96: jumps OVER the reverse-out-of-a-jam logic (je 0x41FD36) when cruiseSpeed == 0 or the mission is one of these; the port entered it for exactly those (negated)
        if (!(ap->m_nCruiseSpeed == 0 || notsa::contains({
                MISSION_NONE,
                MISSION_STOP_FOREVER,
                MISSION_BLOCKPLAYER_HANDBRAKESTOP,
                MISSION_PROTECTION_REAR,
                MISSION_PROTECTION_FRONT,
                MISSION_ESCORT_LEFT,
                MISSION_ESCORT_RIGHT,
                MISSION_ESCORT_REAR,
                MISSION_ESCORT_FRONT,
                MISSION_FOLLOWCAR_CLOSE,
            }, ap->m_nCarMission))
        ) {
            if (CTimer::GetTimeInMS() - veh->m_nLastCollisionTime > 500) { // 0x41FBA8
                ap->m_nTimeToStartMission = CTimer::GetTimeInMS();
            }

            if (vehMvSpeed2DSq < 0.000144000005f) { // 0x41FBB6: strict, exe float (0x858CD4)
                const auto updateInterval = notsa::contains({ DRIVING_STYLE_STOP_FOR_CARS, DRIVING_STYLE_STOP_FOR_CARS_IGNORE_LIGHTS }, ap->m_nCarDrivingStyle)
                    ? 500 * ((veh->m_nRandomSeed & 0xF) + 40) // 0x41FBDF: (seed & 15 + 0x28) * 500 (port: 500 * (seed % 16) + 40)
                    : 1000;
                if ((int32)(CTimer::GetTimeInMS() - ap->m_nTimeToStartMission) > updateInterval) { // jle: signed
                    ap->m_ucTempActionMode = CTimer::GetTimeInMS() >= ap->m_LastUpdateTimeMs + 10'000 // 0x41FC02
                        ? 0
                        : (ap->m_ucTempActionMode + 1) % 4;

                    ap->m_LastUpdateTimeMs = CTimer::GetTimeInMS();

                    if (ap->m_nCarMission != MISSION_CRUISE || veh->IsCreatedBy(MISSION_VEHICLE) || (veh->vehicleFlags.bUsedForReplay)) { // 0x41FC4E
                        switch (ap->m_ucTempActionMode) {
                        case 0:  ap->SetTempAction(TEMPACT_REVERSE, 1'500);       break;
                        case 1:  ap->SetTempAction(TEMPACT_REVERSE, 4'000);       break;
                        case 2:  ap->SetTempAction(TEMPACT_REVERSE_LEFT, 2'500);  break;
                        case 3:  ap->SetTempAction(TEMPACT_REVERSE_RIGHT, 2'500); break;
                        default: NOTSA_UNREACHABLE();
                        }
                    } else {
                        ap->SetTempAction(TEMPACT_REVERSE, 700); // 0x41FC57: 0x2BC
                    }

                    ap->m_nTimeToStartMission = CTimer::GetTimeInMS();

                    if (veh->IsCreatedBy(RANDOM_VEHICLE)) { // 0x41FCF2
                        switch (ap->m_nCarDrivingStyle) {
                        case DRIVING_STYLE_STOP_FOR_CARS:
                        case DRIVING_STYLE_SLOW_DOWN_FOR_CARS:
                        case DRIVING_STYLE_STOP_FOR_CARS_IGNORE_LIGHTS:
                        case DRIVING_STYLE_STOP_FOR_CARS_IGNORE_LIGHTS|DRIVING_STYLE_AVOID_CARS:
                            veh->m_autoPilot.m_nCarDrivingStyle = DRIVING_STYLE_AVOID_CARS;
                            break;
                        }
                    }

                    if (veh->GetStatus() == STATUS_SIMPLE) { // 0x41FD18
                        veh->SetStatus(STATUS_PHYSICS);
                    }

                    veh->PlayCarHorn();
                }
            }
        }
    }

    if (veh->m_nRandomSeed % 8 == 0) { // 0x41FD3C
        if (   CTimer::GetTimeInMS() - ap->m_nTimeSwitchedToRealPhysics > 30'000
            && CTimer::GetPreviousTimeInMS() - ap->m_nTimeSwitchedToRealPhysics <= 30'000 // 0x41FD5A: ja skips
            && ap->m_nCarMission == MISSION_CRUISE
            && !CTrafficLights::ShouldCarStopForBridge(veh)
            ) {
            CCarCtrl::SwitchVehicleToRealPhysics(veh);
            ap->m_nCarDrivingStyle = DRIVING_STYLE_AVOID_CARS;
            ap->SetTempAction(TEMPACT_REVERSE, 400);
        }
    }

    if (veh->vehicleFlags.bIsLawEnforcer) { // 0x41FDA1
        if (notsa::contains({ MISSION_RAMPLAYER_FARAWAY, MISSION_RAMPLAYER_CLOSE }, ap->m_nCarMission)) {
            if (plyrVeh) {
                if (plyrVeh->GetVehicleAppearance() == VEHICLE_APPEARANCE_BIKE) {
                    ap->SetCarMission(MISSION_BLOCKPLAYER_FARAWAY);
                }
            }
        }
    }

    if (veh->GetUp().z < -0.7f) { // 0x41FDF3: strict
        ap->SetTempAction(TEMPACT_WAIT, 1'000); // 0x41FDFA: mov [veh + 0x3BB], 1 (port: REVERSE)
    }

    if (   notsa::contains({ TEMPACT_NONE, TEMPACT_BOOST_USE_STEERING_ANGLE }, ap->m_nTempAction)
        && notsa::contains(
            {
                MISSION_RAMPLAYER_FARAWAY,
                MISSION_RAMPLAYER_CLOSE,
                MISSION_BLOCKPLAYER_FARAWAY,
                MISSION_BLOCKPLAYER_CLOSE,
                MISSION_APPROACHPLAYER_FARAWAY,
                MISSION_APPROACHPLAYER_CLOSE
            },
            ap->m_nCarMission
          )
        && plyrVeh
    ) { // 0x41FE1B
        // 0x41FE5A..0x41FEA9: both forward vectors are normalised as 3D vectors with z = 0 (CVector::Normalise, 0x59C910; not CVector2D::Normalise)
        const auto normFwd2D = [](const CVector& fwd) {
            CVector v{ fwd.x, fwd.y, 0.f };
            v.Normalise();
            return v;
        };
        const auto  plyrVehFwdDir   = normFwd2D(plyrVeh->GetForwardVector());
        const auto  thisVehFwdDir   = normFwd2D(veh->GetForwardVector());
        const auto& plyrVelocity3D  = FindPlayerSpeed();
        const auto  plyrSpeed3D     = plyrVelocity3D.Magnitude();      // 0x41FEBA (the exe compares the lengths, not the squared lengths)
        const auto  vehSpeed3D      = veh->GetMoveSpeed().Magnitude(); // 0x41FEC8
        const auto  vehToPlyrDir3D  = plyrCoors - vehPos;              // 0x420020 (a = player, b = vehicle)

        // 0x4200A9: (this fwd . player fwd) evaluated y, x, z on the x87 stack (z is 0 after the normalisation above)
        const x87d vehiclesFwdDot = ((x87d)thisVehFwdDir.y * plyrVehFwdDir.y + (x87d)thisVehFwdDir.x * plyrVehFwdDir.x) + (x87d)thisVehFwdDir.z * plyrVehFwdDir.z;

        // 0x41FED1: the vehicle must be strictly slower than the player (`jp` skips on >=, equal and NaN); 0x41FEF8: player speed strictly > 0.1
        if (vehSpeed3D < plyrSpeed3D && plyrSpeed3D > 0.1f) {
            // 0x41FF1C..0x41FF38: the RAW (not normalised) forward vectors y, x: player.y * veh.y + veh.x * player.x, strictly > 0
            const auto& plyrFwdRaw = plyrVeh->GetForwardVector();
            const auto& thisFwdRaw = veh->GetForwardVector();
            if (((x87d)plyrFwdRaw.y * thisFwdRaw.y + (x87d)thisFwdRaw.x * plyrFwdRaw.x) > (x87d)0.0f) { // Same direction
                // 0x41FF57..0x41FFEC: v = vehicle - player (floats), D = v.y * ps.y + ps.x * v.x; the player is heading towards the vehicle
                // within 60 degrees: |ps2D| * |v2D| * 0.5 < D (the port tested `|ps| * 0.5 < |player - veh|`, which is unrelated)
                const float vx = vehPos.x - plyrCoors.x;
                const float vy = vehPos.y - plyrCoors.y;
                const x87d  dirDot  = (x87d)vy * plyrVelocity3D.y + (x87d)plyrVelocity3D.x * vx;
                const x87d  psMag2D = std::sqrt((x87d)plyrVelocity3D.y * plyrVelocity3D.y + (x87d)plyrVelocity3D.x * plyrVelocity3D.x);
                const x87d  vMag2D  = std::sqrt((x87d)vy * vy + (x87d)vx * vx);
                if ((psMag2D * vMag2D) * (x87d)0.5f < dirDot) {
                    const auto vehToPlyrDist3D = vehToPlyrDir3D.Magnitude();
                    if (vehToPlyrDist3D > 12.f) { // 0x42002A: strict, sqrt'd (port: squared >=)
                        ap->SetTempAction(TEMPACT_WAIT, 250);
                    }

                    // Calculate steer angle to hit the player
                    // 0x420087: dist < 20 strict; 0x4200B9: dot > 0.8; 0x4200DB: player speed > 0.6; 0x420108: vehicle speed < player speed - 0.2
                    // (the last one is missing in the port)
                    if (   vehToPlyrDist3D < 20.f
                        && vehiclesFwdDot > (x87d)0.8f
                        && plyrSpeed3D > 0.6f
                        && (x87d)plyrSpeed3D - (x87d)0.2f > (x87d)vehSpeed3D
                    ) {
                        ap->SetTempAction(TEMPACT_BOOST_USE_STEERING_ANGLE, 250);

                        // 0x42019F: the 1st atan is spilled to a float, the 2nd (0x4201B3) stays unrounded on the x87 stack for the `fsubr`;
                        // the inlined `LimitRadianAngle` (0x4201BF..0x420213: `< -pi` loop first, then `> pi`) keeps extended precision until the store
                        const auto toPlyrPos = plyrCoors + plyrVelocity3D * 120.f - veh->GetPosition();
                        const auto angleToPlyr = CGeneral::GetATanOfXY(toPlyrPos.x, toPlyrPos.y);
                        x87d     steerDiff   = X87R((double)angleToPlyr - CGeneral::GetATanOfXYExt(veh->GetForward().x, veh->GetForward().y)); // (the raw matrix forward, [matrix + 0x10 / 0x14], not the normalised copy)
                        constexpr auto pi = std::numbers::pi_v<float>; // 0x858CB8 / 0x858CC0
                        while (steerDiff < -pi) {
                            steerDiff += 2.0f * pi; // 0x858CBC
                        }
                        while (steerDiff > pi) {
                            steerDiff -= 2.0f * pi;
                        }
                        const auto targetSteerAngle = (float)steerDiff;
                        const auto maxSteerAngle = CCarCtrl::FindMaxSteerAngle(veh);
                        veh->m_fSteerAngle = std::clamp(targetSteerAngle, -maxSteerAngle, maxSteerAngle); // 0x42025C
                    }

                }
            }
        }

        // 0x420262: dot < -0.8; 0x42029B: player speed > 0.3; 0x4202E6: dist < 45; 0x420344: vehicle speed > 0.5 (all strict, sqrt'd; port: squared compares, >=/<=)
        if (   vehiclesFwdDot < (x87d)-0.8f
            && plyrSpeed3D > 0.3f
            && vehToPlyrDir3D.Magnitude() < 45.f
        ) {
            const auto rdot = vehToPlyrDir3D.Dot(veh->GetRightVector());
            if (veh->GetMoveSpeed().Magnitude() > 0.5f) {
                ap->SetTempAction(
                    std::abs(rdot) < 15.f
                        ? rdot >= 0.f
                            ? TEMPACT_HANDBRAKETURNRIGHT
                            : TEMPACT_HANDBRAKETURNLEFT
                        : ap->m_nTempAction, // No change
                    2'000
                );
            }
        }
    }

    //> 0x4203C1
    if (veh->vehicleFlags.bSirenOrAlarm && ((uint8)veh->m_nRandomSeed ^ (uint8)rand()) == 0xAD) {
        veh->m_HornCounter = 45;
    }

    //> 0x4203F0 - Handle speed mult change based on time
    ap->m_SpeedMult = [&]{
        const auto targetSpeedMult = ap->m_nCarMission == MISSION_CRUISE
            ? CCarCtrl::FindSpeedMultiplierWithSpeedFromNodes(ap->field_41)
            : 1.f;
        const auto delta = std::abs(ap->m_SpeedMult - targetSpeedMult);
        const auto step  = CTimer::GetTimeStep() * 0.01f;
        if (delta < step) {
            return targetSpeedMult; // 0x420414: jnp => the x87 stack still holds the target, which is stored (port: kept the old value)
        }
        return targetSpeedMult >= ap->m_SpeedMult
            ? ap->m_SpeedMult + step
            : ap->m_SpeedMult - step;
    }();

    //> 0x420445 - Handle player changing water/land vehicles while being chased
    if (veh->vehicleFlags.bIsLawEnforcer && FindPlayerWanted()->GetWantedLevel() > eWantedLevel::WANTED_CLEAN) {
        if (plyrVeh) {
            switch (plyrVeh->GetVehicleAppearance()) {
            case VEHICLE_APPEARANCE_AUTOMOBILE:
            case VEHICLE_APPEARANCE_BIKE: {
                if (veh->GetVehicleAppearance() == VEHICLE_APPEARANCE_BOAT) {
                    ap->SetTempAction(TEMPACT_WAIT, 1'000);
                }
                break;
            }
            case VEHICLE_APPEARANCE_BOAT: {
                switch (veh->GetVehicleAppearance()) {
                case VEHICLE_APPEARANCE_AUTOMOBILE:
                case VEHICLE_APPEARANCE_BIKE:
                    ap->SetTempAction(TEMPACT_WAIT, 1'000);
                }
                break;
            }
            }
        } else {
            if (plyr->GetIntelligence()->GetTaskSwim()) { // Inverted!
                switch (veh->GetVehicleAppearance()) {
                case VEHICLE_APPEARANCE_AUTOMOBILE:
                case VEHICLE_APPEARANCE_BIKE:
                    ap->SetTempAction(TEMPACT_WAIT, 1'000);
                }
            } else {
                if (veh->GetVehicleAppearance() == VEHICLE_APPEARANCE_BOAT) {
                    ap->SetTempAction(TEMPACT_WAIT, 1'000);
                }
            }
        }
    }

    //> 0x420559 - 0x42064E - Adjust cruise speed in some cases
    if (CTimer::GetFrameCounter() % 16 == 14 && veh->vehicleFlags.bIsLawEnforcer) {
        if (notsa::contains({ STATUS_SIMPLE, STATUS_PHYSICS }, veh->GetStatus()) && ap->m_nCarMission == MISSION_CRUISE && veh->IsSubAutomobile()) {
            if (CPopCycle::m_bCurrentZoneIsGangArea) {
                // 0x4205A0..0x42065A: count the gang/dealer peds closer than 10 (sqrt'd 3D distance, strictly <; NaN is not counted),
                // then cruise speed = max(10 - count, 1), stored once at the end
                int32 nNearGangPeds = 0;
                for (auto& p : NOTSA_EXE_OR(GetPedPool()->GetAllValidReverse(), GetPedPool()->GetAllValid())) {
                    if (!IsPedTypeGang(p.m_nPedType) && p.m_nPedType != PED_TYPE_DEALER) {
                        continue;
                    }
                    if ((veh->GetPosition() - p.GetPosition()).Magnitude() < 10.f) {
                        nNearGangPeds++;
                    }
                }
                ap->SetCruiseSpeed(std::max(10 - nNearGangPeds, 1));
            }
        }
    }
}
