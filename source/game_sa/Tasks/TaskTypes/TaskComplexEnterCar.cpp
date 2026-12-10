#include "StdInc.h"

#include <numbers>

#include "Ragdoll/IKChainManager.h"

#include "TaskSimpleBikeJacked.h"
#include "TaskComplexEnterCar.h"
#include "TaskSimpleDuck.h"
#include "TaskComplexCarSlowBeDraggedOutAndStandUp.h"
#include "TaskComplexGoToCarDoorAndStandStill.h"
#include "TaskSimpleCarSlowDragPedOut.h"
#include "TaskSimpleWaitUntilPedIsOutCar.h"
#include "TaskSimpleCarSetPedOut.h"
#include "TaskSimpleCarCloseDoorFromOutside.h"
#include "TaskSimpleCarGetIn.h"
#include "TaskSimpleCarShuffle.h"
#include "TaskSimpleCarWaitForDoorNotToBeInUse.h"
#include "TaskSimpleCarSetPedInAsPassenger.h"
#include "TaskSimpleCarSetPedInAsDriver.h"
#include "TaskSimpleCarCloseDoorFromInside.h"
#include "TaskComplexGoToCarDoorAndStandStill.h"
#include "TaskSimpleCarAlign.h"
#include "TaskSimpleCarOpenDoorFromOutside.h"
#include "TaskSimpleCarOpenLockedDoorFromOutside.h"
#include "TaskSimplePickUpBike.h"
#include "TaskSimpleCarDriveTimed.h"
#include "TaskComplexLeaveCar.h"
#include "TaskComplexLeaveCarAndDie.h"
#include "TaskComplexEnterBoatAsDriver.h"
#include "TaskComplexFallAndGetUp.h"
#include "TaskComplexFallAndGetUp.h"
#include "TaskSimpleLeaveGroup.h"
#include "TaskSimpleStandStill.h"

#include "EventCopCarBeingStolen.h"
#include "EventLeaderQuitEnteringCarAsDriver.h"
#include "EventLeaderExitedCarAsDriver.h"
#include "EventLeaderEnteredCarAsDriver.h"
namespace { NOTSA_GLOBAL_SYNTH(k_8D2ECC, 0x8D2ECC, (float), { std::bit_cast<float>(0xBE32B8C3u) }); } // -10 degrees
#line 39

void CTaskComplexEnterCar::InjectHooks() {
    RH_ScopedVirtualClass(CTaskComplexEnterCar, 0x86e6f0, 12);
    RH_ScopedCategory("Tasks/TaskTypes");

    RH_ScopedInstall(Constructor, 0x63A220);
    RH_ScopedInstall(Destructor, 0x63DFA0);
    
    RH_ScopedInstall(PreparePedForVehicleEnter, 0x63AC80);
    RH_ScopedInstall(PrepareVehicleForPedEnter, 0x63AC10);
    RH_ScopedInstall(CreateTaskUtilityLineUpPedWithCar, 0x63ACC0);
    RH_ScopedInstall(GetTargetPos, 0x63A300);
    RH_ScopedInstall(GetCameraAvoidVehicle, 0x63A690);
    RH_ScopedInstall(GetCameraStickModifier, 0x63A380);
    RH_ScopedInstall(SetVehicleFlags, 0x63AB90);
    RH_ScopedInstall(CreateSubTask, 0x63E040);

    RH_ScopedVMTInstall(MakeAbortable, 0x63A730);
    RH_ScopedVMTInstall(CreateNextSubTask, 0x63E990);
    RH_ScopedVMTInstall(CreateFirstSubTask, 0x643A60);
    RH_ScopedVMTInstall(ControlSubTask, 0x63A890);
    RH_ScopedVMTInstall(CreateNextSubTask_AfterSimpleCarAlign, 0x63F970);
}

// 0x63A220
CTaskComplexEnterCar::CTaskComplexEnterCar(CVehicle* targetVehicle, bool bAsDriver, bool bQuitAfterOpeningDoor, bool bQuitAfterDraggingPedOut, bool bCarryOnAfterFallingOff) :
    m_bAsDriver{ bAsDriver },
    m_bQuitAfterOpeningDoor{ bQuitAfterOpeningDoor },
    m_bQuitAfterDraggingPedOut{ bQuitAfterDraggingPedOut },
    m_bCarryOnAfterFallingOff{ bCarryOnAfterFallingOff },
    m_Car{ targetVehicle }
{
    CEntity::SafeRegisterRef(m_Car);
}

// 0x63DFA0
CTaskComplexEnterCar::~CTaskComplexEnterCar() {
    delete m_LineUpUtility;

    CEntity::SafeCleanUpRef(m_Car);
    if (m_Car) {
        m_Car->m_nNumGettingIn -= m_NumGettingInSet;
        m_Car->ClearGettingInFlags(m_DoorFlagsSet);
    }
}

// 0x63A730
bool CTaskComplexEnterCar::MakeAbortable(CPed* ped, eAbortPriority priority, const CEvent* event) {
    if (!m_Car) {
        return true;
    }
    if (priority == ABORT_PRIORITY_IMMEDIATE) {
        m_pSubTask->MakeAbortable(ped, priority, event);
        CTaskSimpleStandStill{ -1 }.ProcessPed(ped);
        if (m_TargetDoor != 0) { // TODO: Enum
            CTaskSimpleCarSetPedOut{ m_Car, (eTargetDoor)m_TargetDoor, false }.ProcessPed(ped);
            if (CCarEnterExit::CarHasDoorToClose(m_Car, (eDoors)m_TargetDoor)) {
                CTaskSimpleCarCloseDoorFromOutside{ m_Car, (uint32)m_TargetDoor, nullptr }.MakeAbortable(ped, priority, event);
            }
        }
        return true;
    }
    if (m_pSubTask->GetTaskType() == TASK_COMPLEX_GO_TO_CAR_DOOR_AND_STAND_STILL) {
        return m_pSubTask->MakeAbortable(ped, priority, event);
    }
    return false;
}

// 0x63E990
CTask* CTaskComplexEnterCar::CreateNextSubTask(CPed* ped) {
    const auto C = [this, ped](eTaskType tt){ return CreateSubTask(tt, ped); };

    if (m_bAborting) { // 0x63E9BE - Inverted
        switch (const auto tt = m_pSubTask->GetTaskType()) {
        case TASK_SIMPLE_CAR_SET_PED_IN_AS_PASSENGER:
        case TASK_SIMPLE_CAR_SET_PED_IN_AS_DRIVER: 
            return C(TASK_SIMPLE_CAR_SET_PED_OUT);
        case TASK_SIMPLE_CAR_WAIT_FOR_DOOR_NOT_TO_BE_IN_USE:
        case TASK_COMPLEX_GO_TO_CAR_DOOR_AND_STAND_STILL:
        case TASK_SIMPLE_CAR_SLOW_DRAG_PED_OUT:
        case TASK_SIMPLE_CAR_QUICK_DRAG_PED_OUT: // exe 0x63F8F4 table: 0x331 => FINISHED
        case TASK_SIMPLE_CAR_CLOSE_DOOR_FROM_OUTSIDE:
        case TASK_SIMPLE_CAR_DRIVE_TIMED:
        case TASK_SIMPLE_STAND_STILL:
        case TASK_SIMPLE_CAR_SET_PED_OUT:
        case TASK_COMPLEX_ENTER_BOAT_AS_DRIVER:
        case TASK_SIMPLE_CAR_GET_IN:
        case TASK_SIMPLE_CAR_OPEN_DOOR_FROM_OUTSIDE:
        case TASK_SIMPLE_CAR_CLOSE_DOOR_FROM_INSIDE:
        case TASK_SIMPLE_WAIT_UNTIL_PED_OUT_CAR:
        case TASK_SIMPLE_CAR_ALIGN:
        case TASK_COMPLEX_LEAVE_CAR:
        case TASK_SIMPLE_CAR_OPEN_LOCKED_DOOR_FROM_OUTSIDE:
        case TASK_COMPLEX_FALL_AND_GET_UP:
        case TASK_SIMPLE_BIKE_PICK_UP:
        case TASK_SIMPLE_CAR_SHUFFLE:
        case TASK_NONE:
            return C(TASK_FINISHED);
        default:
            NOTSA_UNREACHABLE("SubTaskType = {}", tt);
        }
    }

    if (!m_Car || !CCarEnterExit::IsVehicleHealthy(m_Car)) { // 0x63F8D9
        return C(TASK_FINISHED);
    }

    // These are likely some functions inlined from `CCarEnterExit`
    const auto CanUseTargetDoor = [this]() {
        // actually U32 == Component
        return (m_Car->IsDoorReadyU32(m_TargetDoor) || m_Car->IsDoorFullyOpenU32(m_TargetDoor))
            || (!m_Car->IsDoorMissingU32(m_TargetDoor) && !m_Car->IsDoorFullyOpenU32(m_TargetDoor) && !m_Car->IsDoorClosedU32(m_TargetDoor));
    };
    const auto OpenCarDoor = [this]() {
        if (m_Car->IsAutomobile()) {
            m_Car->AsAutomobile()->GetDamageManager().SetDoorOpen_Component((tComponent)m_TargetDoor);
        };
    };

    switch (const auto tt = m_pSubTask->GetTaskType()) {
    case TASK_COMPLEX_GO_TO_CAR_DOOR_AND_STAND_STILL: {
        const auto tGoToDoor = static_cast<CTaskComplexGoToCarDoorAndStandStill*>(m_pSubTask);

        if (!tGoToDoor->HasAchievedDoor()) { // 0x63EBEA
            return C(TASK_FINISHED);
        }

        m_TargetDoor               = tGoToDoor->m_TargetDoor;
        m_TargetDoorPos            = tGoToDoor->GetTargetPt(); // exe 0x63EBFB-0x63EC10: the target point is copied, m_TargetSeat is NOT touched
        m_TargetDoorOppositeToFlag = ComputeTargetDoorOppositeToFlag();

        if (CCarEnterExit::IsCarDoorInUse(m_Car, m_TargetDoor, m_TargetDoorOppositeToFlag)) { // 0x63EC24
            ped->SetMoveState(PEDMOVE_STILL);
            if (ped->IsPlayer()) {
                ped->GetPlayerData()->m_fMoveBlendRatio = 0.f;
                ped->AsPlayer()->SetRealMoveAnim();
            } else {
                ped->SetMoveAnim();
            }
            return C(TASK_SIMPLE_CAR_WAIT_FOR_DOOR_NOT_TO_BE_IN_USE);
        }

        if (!CanUseTargetDoor()) { // 0x63ECBC
            return C(TASK_FINISHED);
        }

        SetVehicleFlags(ped);
        PrepareVehicleForPedEnter(ped);
        PreparePedForVehicleEnter(ped);
        CreateTaskUtilityLineUpPedWithCar(ped);

        return m_Car->IsBike() || m_Car->IsSubQuad() // For bikes/quads we don't have to align, and can immidiately continue, for everything else first align, then do the rest.
            ? CreateNextSubTask_AfterSimpleCarAlign(ped)
            : C(TASK_SIMPLE_CAR_ALIGN);
    }
    case TASK_COMPLEX_LEAVE_CAR: { // 0x63EB65: (missing in the port, which hit NOTSA_UNREACHABLE)
        if (ped->bInVehicle) {
            return C(TASK_FINISHED);
        }
        if (m_bAsDriver && m_Car->IsBoat()) {
            return C(TASK_COMPLEX_ENTER_BOAT_AS_DRIVER);
        }
        return C(TASK_COMPLEX_GO_TO_CAR_DOOR_AND_STAND_STILL);
    }
    case TASK_SIMPLE_CAR_ALIGN: // 0x63F2C1
        return CreateNextSubTask_AfterSimpleCarAlign(ped);
    case TASK_SIMPLE_CAR_OPEN_LOCKED_DOOR_FROM_OUTSIDE: { // 0x63ED58
        // This does not make sense, i have no idea why R* put it here
        if (m_Car && m_CruiseSpeed >= 0.f) {
            m_Car->m_autoPilot.m_nCruiseSpeed = NOTSA_FTOL(uint32, m_CruiseSpeed);
        }
        return C(TASK_SIMPLE_STAND_STILL);
    }
    case TASK_SIMPLE_CAR_OPEN_DOOR_FROM_OUTSIDE:
    case TASK_SIMPLE_BIKE_PICK_UP: { // 0x63EE0D
        if (m_Car->GetMoveSpeed().Magnitude2D() > (ped->IsPlayer() ? 0.2f : 0.1f)) { // 0x63EDAB (exe 0x63EDB7-0x63EE0D: sqrt(x2+y2) > limit)
            ped->SetUsesCollision(true);
            return C(ped->IsPlayer() ? TASK_FINISHED : TASK_COMPLEX_FALL_AND_GET_UP);
        }

        if (m_bQuitAfterOpeningDoor) { // 0x63EE4E
            m_bQuitAfterOpeningDoor = false;
            return C(TASK_FINISHED);
        }

        if (m_bQuitAfterDraggingPedOut || CCarEnterExit::IsCarSlowJackRequired(m_Car, m_TargetDoor)) { // 0x63EE5D
            m_DraggedPed = CCarEnterExit::ComputeSlowJackedPed(m_Car, m_TargetDoor); // 0x63EE97: no cleanup of the old reference in the exe
            CEntity::SafeRegisterRef(m_DraggedPed);

            if (m_bQuitAfterDraggingPedOut || m_DraggedPed && !CPedGroups::AreInSameGroup(m_DraggedPed, ped) && !m_DraggedPed->bDontDragMeOutCar) { // 0x63EEBE (exe pushes ped, then the dragged ped)
                if (m_DraggedPed && m_DraggedPed->IsPlayer() && CGameLogic::SkipState == SKIP_IN_PROGRESS) { // 0x63EF63
                    // exe 0x63EF88: the FINISHED subtask is created first, the group event comes after
                    const auto finished = C(TASK_FINISHED);
                    if (const auto draggedPedGrp = m_DraggedPed->GetGroup()) {
                        if (draggedPedGrp->GetMembership().IsLeader(m_DraggedPed)) {
                            draggedPedGrp->GetIntelligence().AddEvent(CEventGroupEvent{ m_DraggedPed, new CEventLeaderQuitEnteringCarAsDriver{} });
                        }
                    }
                    return finished;
                }

                if (m_DraggedPed) { // 0x63F034
                    return CreateDragPedOutSubTask(ped);
                }

                if (m_bQuitAfterDraggingPedOut) {
                    OpenCarDoor();
                    return C(TASK_FINISHED);
                }
            } else if (m_DraggedPed && (m_bAsDriver ? m_Car->IsDriver(m_DraggedPed) : m_DraggedPed == m_Car->GetPassengers()[CCarEnterExit::ComputePassengerIndexFromCarDoor(m_Car, m_TargetDoor)])) { // 0x63EECE - Check if it's necessary to drag the ped out (exe: only reached when a slow jack was computed above and the drag branch was not taken)
                if (CCarEnterExit::CarHasDoorToClose(m_Car, (eDoors)m_TargetDoor)) {
                    return C(TASK_SIMPLE_CAR_CLOSE_DOOR_FROM_OUTSIDE);
                }
                return C(TASK_FINISHED);
            }
        }
        return C(TASK_SIMPLE_CAR_GET_IN);
    }
    case TASK_SIMPLE_CAR_CLOSE_DOOR_FROM_INSIDE: { // 0x63F69A
        if (!m_Car || !CCarEnterExit::IsVehicleHealthy(m_Car) || !CCarEnterExit::IsPedHealthy(ped)) { // 0x63F69A
            return C(TASK_FINISHED);
        }
        if (!m_bAsDriver || m_TargetDoor != 8) {
            return C(m_bAsDriver ? TASK_SIMPLE_CAR_SET_PED_IN_AS_DRIVER : TASK_SIMPLE_CAR_SET_PED_IN_AS_PASSENGER);
        }
        if (const auto drvr = m_Car->m_pDriver) {
            drvr->GetIntelligence()->GetEventGroup().Add(CEventDraggedOutCar{ m_Car, ped, true }, true); // exe passes bValid = 1 (0x63F54C / 0x63F6FD)
            drvr->GetIntelligence()->AddTaskPrimaryMaybeInGroup(
                drvr->IsAlive() && drvr->m_fHealth > 0.f
                    ? new CTaskComplexLeaveCar{ m_Car, CCarEnterExit::ComputeTargetDoorToExit(m_Car, m_Car->m_pDriver), 0, false, true }
                    : new CTaskComplexLeaveCarAndDie{ m_Car, CCarEnterExit::ComputeTargetDoorToExit(m_Car, m_Car->m_pDriver), 0 }, // exe 0x63F7B8: ctor 0x62F1A0 = CTaskComplexLeaveCarAndDie
                true
            );
        }
        return C(m_Car->m_pHandlingData->m_bTandemSeats ? TASK_SIMPLE_CAR_SET_PED_IN_AS_DRIVER : TASK_SIMPLE_CAR_SHUFFLE);
    }
    case TASK_SIMPLE_CAR_GET_IN: { // 0x63F3AF
        CCarEnterExit::MakeUndraggedPassengerPedsLeaveCar(m_Car, m_DraggedPed, ped);
        bool bDontCloseDoors{};
        if (m_bAsDriver && ped->IsPlayer()) {
            if (m_Car->IsAutomobile()) {
                if (!m_Car->IsSubPlane() && !m_Car->IsSubHeli()) {
                    const auto pad = CPad::GetPad();
                    if (pad->GetAccelerate() >= 255.f || pad->GetBrake() >= 255.f) {
                        if (CCarEnterExit::CarHasDoorToClose(m_Car, m_TargetDoor)) {
                            OpenCarDoor();
                        }
                        bDontCloseDoors = true;
                    }
                }
            }
        }

        if (CCarEnterExit::CarHasDoorToClose(m_Car, m_TargetDoor) && !bDontCloseDoors) {
            return C(TASK_SIMPLE_CAR_CLOSE_DOOR_FROM_INSIDE);
        }

        if (!m_bAsDriver) {
            return C(TASK_SIMPLE_CAR_SET_PED_IN_AS_PASSENGER);
        }

        if (m_TargetDoor != 8 || !m_Car->IsAutomobile() || m_Car->m_pHandlingData->m_bTandemSeats) {
            return C(TASK_SIMPLE_CAR_SET_PED_IN_AS_DRIVER);
        }

        if (!m_Car->m_pDriver) {
            return C(TASK_SIMPLE_CAR_SHUFFLE);
        }

        if (const auto drvr = m_Car->m_pDriver) {
            drvr->GetIntelligence()->GetEventGroup().Add(CEventDraggedOutCar{ m_Car, ped, true }, true); // exe passes bValid = 1 (0x63F54C / 0x63F6FD)
            // Exe 0x63F56D-0x63F5F2: only IsAlive() is tested here (no health test) and the variants are the other way round than in CLOSE_DOOR_FROM_INSIDE:
            // alive => the AndDie ctor 0x62F1A0, not alive => the 5-arg ctor 0x63B8C0 (0, false, true)
            drvr->GetIntelligence()->AddTaskPrimaryMaybeInGroup(
                drvr->IsAlive()
                    ? new CTaskComplexLeaveCarAndDie{ m_Car, CCarEnterExit::ComputeTargetDoorToExit(m_Car, m_Car->m_pDriver), 0 } // ctor 0x62F1A0 = CTaskComplexLeaveCarAndDie (vtable 0x86DD00)
                    : new CTaskComplexLeaveCar{ m_Car, CCarEnterExit::ComputeTargetDoorToExit(m_Car, m_Car->m_pDriver), 0, false, true },
                true
            );
        }
        return C(TASK_SIMPLE_CAR_SHUFFLE);
    }
    case TASK_SIMPLE_CAR_SHUFFLE: // 0x63F880
        return C(TASK_SIMPLE_CAR_SET_PED_IN_AS_DRIVER);
    case TASK_SIMPLE_CAR_WAIT_FOR_DOOR_NOT_TO_BE_IN_USE: { // 0x63F23F
        if (!CanUseTargetDoor()) {
            return nullptr;
        }

        SetVehicleFlags(ped);
        PrepareVehicleForPedEnter(ped);
        PreparePedForVehicleEnter(ped);
        CreateTaskUtilityLineUpPedWithCar(ped);

        return m_Car->IsBike() || m_Car->IsSubQuad()
            ? CreateNextSubTask_AfterSimpleCarAlign(ped)
            : C(TASK_SIMPLE_CAR_ALIGN);
    }
    case TASK_SIMPLE_CAR_QUICK_DRAG_PED_OUT: { // 0x63F2ED
        CCarEnterExit::MakeUndraggedPassengerPedsLeaveCar(m_Car, m_DraggedPed, ped);
        return C(TASK_SIMPLE_CAR_SET_PED_IN_AS_DRIVER);
    }
    case TASK_SIMPLE_CAR_SLOW_DRAG_PED_OUT: {
        if (!m_bQuitAfterDraggingPedOut) {
            return C(TASK_SIMPLE_CAR_GET_IN);
        }
        m_bQuitAfterDraggingPedOut = false;
        return C(m_DraggedPed ? TASK_SIMPLE_WAIT_UNTIL_PED_OUT_CAR : TASK_FINISHED);
    }
    case TASK_COMPLEX_FALL_AND_GET_UP: {
        if (FindPlayerPed() == ped) {
            FindPlayerInfo().SetLastTargetVehicle(nullptr);
        }

        if (m_bCarryOnAfterFallingOff) {
            C(TASK_FINISHED); // exe 0x63EB21-0x63EB31: FINISHED (its side effects) runs first, then the first subtask is created
            return CreateFirstSubTask(ped);
        }
        return C(TASK_FINISHED);
    }
    case TASK_SIMPLE_CAR_CLOSE_DOOR_FROM_OUTSIDE:
    case TASK_SIMPLE_CAR_SET_PED_IN_AS_DRIVER:
    case TASK_SIMPLE_CAR_SET_PED_IN_AS_PASSENGER:
    case TASK_SIMPLE_CAR_DRIVE_TIMED:
    case TASK_SIMPLE_WAIT_UNTIL_PED_OUT_CAR:
    case TASK_COMPLEX_ENTER_BOAT_AS_DRIVER:
    case TASK_SIMPLE_STAND_STILL:
    case TASK_NONE:
        return C(TASK_FINISHED);

    case TASK_SIMPLE_UNINTERRUPTABLE:
    case TASK_SIMPLE_PAUSE:
        return nullptr;

    default:
        NOTSA_UNREACHABLE_RET(nullptr, "SubTaskType = {}", tt);
    }
}

// 0x63F970
CTask* CTaskComplexEnterCar::CreateNextSubTask_AfterSimpleCarAlign(CPed* ped) {
    const auto DoLookAtPassengers = [this, ped]() {
        if (!m_Car->vehicleFlags.bIsBus) { // 0x64013E
            const auto ProcessOneOccupant = [ped](CPed* occupant) {
                if (!occupant) {
                    return;
                }
                using namespace CGeneral;
                g_ikChainMan.LookAt(
                    "TaskEnterCar",
                    occupant,
                    ped,
                    ped->GetIntelligence()->IsFriendlyWith(*occupant) || CPedGroups::AreInSameGroup(ped, occupant)
                    ? GetRandomNumberInRange(2'000, 3'000)
                    : GetRandomNumberInRange(6'000, 8'000),
                    BONE_HEAD,
                    nullptr,
                    false,
                    0.5f,
                    350,
                    3,
                    false
                );
                };
            rng::for_each(m_Car->m_apPassengers, ProcessOneOccupant); // exe 0x640150: all 8 slots (0x464..0x484), not only m_nMaxPassengers
            ProcessOneOccupant(m_Car->m_pDriver);
        }
    };
    const auto C = [&, this](eTaskType tt, bool bDoLookAt = true){
        const auto subTask = CreateSubTask(tt, ped); // exe: stored in a local, the look-at block (0x64013B) runs after it
        if (bDoLookAt) {
            DoLookAtPassengers();
        }
        return subTask;
    };

    if (m_Car->GetMoveSpeed().Magnitude2D() > (ped->IsPlayer() ? 0.2f : 0.1f)) { // exe 0x63F9AB-0x63FA00: sqrt(x2+y2) > limit
        ped->SetUsesCollision(true);
        return C(ped->IsPlayer() ? TASK_FINISHED : TASK_COMPLEX_FALL_AND_GET_UP);
    }

    if (m_bQuitAfterOpeningDoor) { // 0x63FA2E
        if (CCarEnterExit::CarHasDoorToOpen(m_Car, m_TargetDoor)) {
            return C(CCarEnterExit::CarHasOpenableDoor(m_Car, m_TargetDoor, ped) ? TASK_SIMPLE_CAR_OPEN_DOOR_FROM_OUTSIDE : TASK_SIMPLE_CAR_OPEN_LOCKED_DOOR_FROM_OUTSIDE);
        }
        m_bQuitAfterOpeningDoor = false;
        return C(TASK_FINISHED);
    }

    if (!m_bQuitAfterDraggingPedOut && CCarEnterExit::IsCarQuickJackPossible(m_Car, m_TargetDoor, ped)) { // 0x63FA8D
        DoLookAtPassengers();
        return nullptr;
    }

    if (!m_Car->IsBike() && !m_Car->IsSubQuad()) { // 0x63FAA6
        if (CCarEnterExit::CarHasDoorToOpen(m_Car, m_TargetDoor)) {
            if (!CCarEnterExit::CarHasOpenableDoor(m_Car, m_TargetDoor, ped)) { // 0x63FADA
                return C(TASK_SIMPLE_CAR_OPEN_LOCKED_DOOR_FROM_OUTSIDE);
            }
            if (m_bQuitAfterDraggingPedOut || m_bQuitAfterOpeningDoor || m_Car->GetAnimGroupId() != ANIM_GROUP_CONVCARANIMS || m_TargetDoor != 10 || m_Car->m_pDriver) { // 0x63FAE6
                return C(TASK_SIMPLE_CAR_OPEN_DOOR_FROM_OUTSIDE);
            }
            return C(TASK_SIMPLE_CAR_GET_IN);
        }

        if (!CCarEnterExit::IsCarSlowJackRequired(m_Car, m_TargetDoor)) {
            return C(m_bQuitAfterDraggingPedOut ? TASK_FINISHED : TASK_SIMPLE_CAR_GET_IN);
        }

        m_DraggedPed = CCarEnterExit::ComputeSlowJackedPed(m_Car, m_TargetDoor); // 0x63FB5B..0x63FB63: stored even when null (the old value is not cleaned up), registered when set
        CEntity::SafeRegisterRef(m_DraggedPed);

        if (!m_DraggedPed || !m_DraggedPed->IsPlayer() || CGameLogic::SkipState != SKIP_IN_PROGRESS) { // 0x63FB68
            if (m_bQuitAfterDraggingPedOut) {
                if (!m_DraggedPed) {
                    return C(TASK_FINISHED);
                }
            } else { // 0x63FC2E
                if (!m_DraggedPed || CPedGroups::AreInSameGroup(m_DraggedPed, ped) || m_DraggedPed->bDontDragMeOutCar) { // 0x63FC41
                    if (!m_DraggedPed || !m_bAsDriver || !m_Car->IsDriver(m_DraggedPed)) { // 0x63FC63 - Inverted
                        if (!m_DraggedPed || m_bAsDriver || m_DraggedPed != m_Car->GetPassengers()[CCarEnterExit::ComputePassengerIndexFromCarDoor(m_Car, m_TargetDoor)]) {
                            return C(TASK_SIMPLE_CAR_GET_IN);
                        }
                    }
                    return C(CCarEnterExit::CarHasDoorToClose(m_Car, m_TargetDoor) ? TASK_SIMPLE_CAR_CLOSE_DOOR_FROM_OUTSIDE : TASK_FINISHED);
                }
            }
            const auto dragSubTask = CreateDragPedOutSubTask(ped);
            DoLookAtPassengers(); // exe: after the drag tasks/events (0x64013B)
            return dragSubTask;
        }

        const auto finishedSubTask = CreateSubTask(TASK_FINISHED, ped); // exe 0x63FB95: FINISHED is created before the group event
        if (const auto pedGrp = m_DraggedPed->GetGroup()) { // 0x63FB95
            if (pedGrp->GetMembership().IsLeader(m_DraggedPed)) {
                pedGrp->GetIntelligence().AddEvent(CEventGroupEvent{ m_DraggedPed, new CEventLeaderQuitEnteringCarAsDriver{} });
            }
        }
        DoLookAtPassengers();
        return finishedSubTask;
    }

    if (!CCarEnterExit::IsCarSlowJackRequired(m_Car, m_TargetDoor)) {
        if (m_bQuitAfterDraggingPedOut) { // 0x6400AE
            return C(TASK_FINISHED);
        }

        if (m_Car->GetStatus() == STATUS_ABANDONED && m_Car->IsBike()) { // 0x6400C8 - Inverted
            // 0x6400F3 - Check if the bike is on it's side. exe 0x6400D5-0x640103: right.z vs 0.5 `test ah,5 / jp` (acts on >= and NaN), right.z vs -0.5 and up.z vs 0 `test ah,0x41 / jne` (act on <= and NaN),
            // so a NaN component picks the bike up (x87 table: C0=C2=1 on unordered); the ordered `>=` / `<=` of the port skipped it
            if (const auto& r = m_Car->GetRight(); !(r.z < 0.5f) || !(r.z > -0.5f) || !(m_Car->GetUp().z > 0.f)) {
                return C(TASK_SIMPLE_BIKE_PICK_UP);
            }
            const auto getInSubTask = C(TASK_SIMPLE_CAR_GET_IN); // exe 0x64010D..0x640119: the flag is set after the subtask is created
            m_Car->AsBike()->bikeFlags.bGettingPickedUp = true;
            return getInSubTask;
        }

        return C(TASK_SIMPLE_CAR_GET_IN);
    }

    m_DraggedPed = CCarEnterExit::ComputeSlowJackedPed(m_Car, m_TargetDoor); // 0x63FE69: no cleanup of the old reference in the exe
    CEntity::SafeRegisterRef(m_DraggedPed);


    if (m_DraggedPed && m_DraggedPed->IsPlayer() && CGameLogic::SkipState == SKIP_IN_PROGRESS) { // 0x63FE9B - Inverted
        const auto finishedSubTask = CreateSubTask(TASK_FINISHED, ped); // exe 0x63FE9B: FINISHED is created first, no look-at on this path (jmp 0x6402D0)
        if (const auto draggedPedGrp = m_DraggedPed->GetGroup()) {
            if (draggedPedGrp->GetMembership().IsLeader(m_DraggedPed)) {
                draggedPedGrp->GetIntelligence().AddEvent(CEventGroupEvent{ m_DraggedPed, new CEventLeaderQuitEnteringCarAsDriver{} });
            }
        }
        return finishedSubTask;
    }

    assert(m_DraggedPed);

    const auto AddJackedTaskToPed = [this, ped](CPed* jacked, int32 door, int32 downTime, bool bFlag) {
        jacked->GetIntelligence()->AddTaskPrimaryMaybeInGroup(new CTaskSimpleBikeJacked{
            m_Car,
            (uint32)door,
            (uint32)downTime,
            ped,
            bFlag
        }, true);
    };

    // Exe 0x63FF3F-0x63FF4C: the SLOW_DRAG_PED_OUT / GET_IN subtask is created BEFORE the jacked tasks are handed out
    const auto subTask = CreateSubTask(m_bQuitAfterDraggingPedOut || m_TargetDoor != 18 ? TASK_SIMPLE_CAR_SLOW_DRAG_PED_OUT : TASK_SIMPLE_CAR_GET_IN, ped);

    AddJackedTaskToPed(m_DraggedPed, m_TargetDoor != 18 || m_Car->HasPassengerAtSeat(0) ? 10 : 11, m_DraggedPedDownTime, true); // 0x63FF50
    if (m_Car->IsDriver(m_DraggedPed) && m_Car->HasPassengerAtSeat(0)) {
        AddJackedTaskToPed(m_Car->GetPassengers()[0], 11, m_DraggedPedDownTime + 200, false); // exe 0x63FFF0: down time + 200 (0xC8), last arg 0

        if (const auto draggedPedGrp = m_DraggedPed->GetGroup()) {
            if (draggedPedGrp->GetMembership().IsLeader(m_DraggedPed)) {
                draggedPedGrp->GetIntelligence().AddEvent(CEventGroupEvent{ m_DraggedPed, new CEventLeaderExitedCarAsDriver{} });
            }
        }
    }

    DoLookAtPassengers();
    return subTask;
}

// 0x643A60
CTask* CTaskComplexEnterCar::CreateFirstSubTask(CPed* ped) {
    const auto C = [this, ped](eTaskType tt){ return CreateSubTask(tt, ped); };

    m_EnterCarStartTime = CTimer::GetTimeInMS();

    if (   !m_Car || m_Car->m_pFire
        || !CCarEnterExit::IsVehicleHealthy(m_Car) || !CCarEnterExit::IsPedHealthy(ped)
        || !m_bAsDriver && !m_Car->m_nMaxPassengers                                         // Wants to enter as passenger, but there are no passenger seats
        || m_Car->IsTrain() && m_Car->AsTrain()->trainFlags.bNotOnARailRoad
    ) {
        return C(TASK_FINISHED);
    }

    if (m_bAsDriver && !m_bQuitAfterDraggingPedOut && !m_bQuitAfterOpeningDoor) {
        if (const auto pedGrp = ped->GetGroup()) {
            if (pedGrp->GetMembership().IsLeader(ped)) { // 0x643B15
                pedGrp->GetIntelligence().AddEvent(CEventGroupEvent{ ped, new CEventLeaderEnteredCarAsDriver{ m_Car } });
            }
        }
    }

    if (ped->bInVehicle) {
        return C(ped->m_pVehicle == m_Car
            ? TASK_SIMPLE_CAR_DRIVE_TIMED
            : TASK_COMPLEX_LEAVE_CAR
        );
    }

    if (m_Car->IsBoat()) {
        return C(TASK_COMPLEX_ENTER_BOAT_AS_DRIVER);
    }

    if (const auto tGoToCarDoor = static_cast<CTaskComplexGoToCarDoorAndStandStill*>(C(TASK_COMPLEX_GO_TO_CAR_DOOR_AND_STAND_STILL))) {
        if (ped->physicalFlags.bSubmergedInWater && !ped->bIsStanding) {
            if (notsa::contains({ MODEL_SKIMMER, MODEL_VORTEX, MODEL_SEASPAR, MODEL_LEVIATHN }, m_Car->GetModelId())) {
                if (CCarEnterExit::GetNearestCarDoor(ped, m_Car, m_TargetDoorPos, m_TargetDoor)) {
                    tGoToCarDoor->SetTargetPt(m_TargetDoorPos);
                    tGoToCarDoor->SetTargetDoor(m_TargetDoor);
                    tGoToCarDoor->SetTryingToEnterInWater(true);
                }
            }
        }
        return tGoToCarDoor;
    }

    return nullptr;
}

// 0x63A890
CTask* CTaskComplexEnterCar::ControlSubTask(CPed* ped) {
    const auto CheckForPlayerQuit = [&, this](bool bCheckSubTask) {
        if (!ped->IsPlayer()) {
            return false;
        }
        if (!CCarEnterExit::IsPlayerToQuitCarEnter(ped, m_Car, m_EnterCarStartTime, m_pSubTask)) {
            return false;
        }
        if (m_bAsDriver && !m_bQuitAfterOpeningDoor && !m_bQuitAfterDraggingPedOut) {
            if (!bCheckSubTask || m_pSubTask->GetTaskType() != TASK_SIMPLE_CAR_GET_IN) {
                if (CPedGroups::IsGroupLeader(ped)) { // Redundant?
                    if (const auto plyrGrp = ped->GetGroup()) {
                        if (plyrGrp->GetMembership().IsLeader(ped)) {
                            plyrGrp->GetIntelligence().AddEvent(CEventGroupEvent{ ped, new CEventLeaderQuitEnteringCarAsDriver{} });
                        }
                    }
                }
            }
        }
        return true;
    };

    if (ped->IsPlayer() && !m_bQuitAfterDraggingPedOut && m_Car) { // 0x63A8BA
        if (CheckForPlayerQuit(true)) {
            if (CPed* jacked; m_TargetDoor > 0 && (jacked = CCarEnterExit::ComputeSlowJackedPed(m_Car, m_TargetDoor)) && jacked->bDontDragMeOutCar) {
                m_bQuitAfterOpeningDoor = true;
            } else {
                m_bQuitAfterDraggingPedOut = true;
            }
        }
    }

    if (const auto tGoToCarDoor = notsa::dyn_cast_if_present<CTaskComplexGoToCarDoorAndStandStill>(m_pSubTask)) { // 0x63AB28 - Moved up here to simplify the code
        if (tGoToCarDoor->GetTargetDoor() != 0) {
            m_TargetDoorPos = tGoToCarDoor->GetTargetPt();
        }
    }

    if (!m_Car || !CCarEnterExit::IsVehicleHealthy(m_Car) || !CCarEnterExit::IsPedHealthy(ped)) { // 0x63A9E2
        m_bAborting = true;
        m_pSubTask->MakeAbortable(ped, ABORT_PRIORITY_LEISURE);
        return m_pSubTask;
    }

    switch (m_pSubTask->GetTaskType()) { // 0x63AA03 - `if (m_bAsDriver || ped->IsPlayer())` is useless here as `CheckForPlayerQuit` checks for it too
    case TASK_SIMPLE_CAR_WAIT_FOR_DOOR_NOT_TO_BE_IN_USE:
    case TASK_COMPLEX_GO_TO_CAR_DOOR_AND_STAND_STILL:
    case TASK_NONE:
    case TASK_COMPLEX_ENTER_BOAT_AS_DRIVER:
        if (CheckForPlayerQuit(false)) {
            return nullptr;
        }
    }

    return m_pSubTask;
}

// 0x63E040
CTask* CTaskComplexEnterCar::CreateSubTask(eTaskType taskType, CPed* ped) {
    switch (taskType) {
    case TASK_SIMPLE_CAR_SLOW_DRAG_PED_OUT: { // 0x63E8CD
        if (ped && ped->IsPlayer() && !ped->AsPlayer()->bHasDisplayedPlayerQuitEnterCarHelpText) {
            ped->AsPlayer()->bHasDisplayedPlayerQuitEnterCarHelpText = true;

            // To stop Carl from entering a car once he has opened the door or dragged out a
            // driver or passenger, use the movement controls or press ~k~~PED_FIREWEAPON~.
            CHud::SetHelpMessage(TheText.Get("JCK_HLP"));
        }
        return new CTaskSimpleCarSlowDragPedOut{ m_Car, (eTargetDoor)m_TargetDoor, m_LineUpUtility, m_bQuitAfterDraggingPedOut };
    }
    case TASK_SIMPLE_WAIT_UNTIL_PED_OUT_CAR: // 0x63E846
        return new CTaskSimpleWaitUntilPedIsOutCar{ m_DraggedPed, IsTargetDoorOnTheLeft() ? -m_Car->GetRight() : m_Car->GetRight() };
    case TASK_FINISHED: { // 0x63E674
        if (!ped) {
            return nullptr;
        }

        if (!ped->bInVehicle && !ped->GetUsesCollision()) { // 0x63E67A
            ped->SetUsesCollision(true);
            if (m_Car && m_TargetDoor != 0) { // TODO: Enum
                CTaskSimpleCarSetPedOut::PositionPedOutOfCollision(ped, m_Car, m_TargetDoor);
            }
        }

        if (m_bAsDriver && !m_bQuitAfterOpeningDoor && !m_bQuitAfterDraggingPedOut) { // Moved this common piece out here
            if (ped->IsPlayer()) { // 0x63E6AA
                if (m_Car && m_Car->IsLawEnforcementVehicle()) {
                    if (m_DoorFlagsSet) {
                        GetEventGlobalGroup()->Add(CEventCopCarBeingStolen{ ped, m_Car });
                    }
                }
            }

            if (!ped->bInVehicle) { // 0x63E717
                if (const auto pedGrp = ped->GetGroup()) {
                    if (pedGrp->GetMembership().IsLeader(ped)) {
                        pedGrp->GetIntelligence().AddEvent(CEventGroupEvent{ ped, new CEventLeaderQuitEnteringCarAsDriver{} });
                    }
                }
            }
        }

        if (m_Car && m_CruiseSpeed >= 0.f) {
            if (ped->IsPlayer() ? !ped->bInVehicle && m_Car->m_pDriver && !m_bQuitAfterOpeningDoor : ped->bInVehicle) {  // 0x63E7A4 (exe 0x63E7C9: `test [this+0x10], 2; jne` => the player case needs the flag CLEAR) - NOTE/BUG: Why is it checking `!bInVehicle` for the player? Typo?
                m_Car->m_autoPilot.SetCruiseSpeed(NOTSA_FTOL(uint32, m_CruiseSpeed));
            }
        }

        return nullptr;
    }
    case TASK_SIMPLE_CAR_SET_PED_OUT: // 0x63E619
        return new CTaskSimpleCarSetPedOut{ m_Car, (eTargetDoor)m_TargetDoor, true };
    case TASK_SIMPLE_CAR_CLOSE_DOOR_FROM_OUTSIDE: // 0x63E60D
        return new CTaskSimpleCarCloseDoorFromOutside{ m_Car, (uint32)m_TargetDoor, m_LineUpUtility };
    case TASK_SIMPLE_CAR_GET_IN: // 0x63E50F
        return new CTaskSimpleCarGetIn{ m_Car, (uint32)m_TargetDoor, m_LineUpUtility };
    case TASK_SIMPLE_CAR_SHUFFLE: // 0x63E56F
        return new CTaskSimpleCarShuffle{ m_Car, m_TargetDoor, m_LineUpUtility };
    case TASK_SIMPLE_CAR_WAIT_FOR_DOOR_NOT_TO_BE_IN_USE: // 0x63E503
        return new CTaskSimpleCarWaitForDoorNotToBeInUse{m_Car, (uint32)m_TargetDoor, (uint32)m_TargetDoorOppositeToFlag };
    case TASK_SIMPLE_CAR_SET_PED_IN_AS_PASSENGER: // 0x63E5D7
        return new CTaskSimpleCarSetPedInAsPassenger{ m_Car, (eTargetDoor)m_TargetDoor, false, m_LineUpUtility };
    case TASK_SIMPLE_CAR_SET_PED_IN_AS_DRIVER: // 0x63E5A1
        return new CTaskSimpleCarSetPedInAsDriver{ m_Car, m_LineUpUtility };
    case TASK_SIMPLE_CAR_CLOSE_DOOR_FROM_INSIDE: // 0x0063E387
        return new CTaskSimpleCarCloseDoorFromInside{ m_Car, (uint32)m_TargetDoor, m_LineUpUtility };
    case TASK_COMPLEX_GO_TO_CAR_DOOR_AND_STAND_STILL: // 0x63E387
        return new CTaskComplexGoToCarDoorAndStandStill{ m_Car, m_MoveState, m_bAsDriver, m_TargetSeat, 0.5f, 4.f, 50.f, 30'000 };
    case TASK_SIMPLE_CAR_ALIGN: // 0x63E3C1
        return new CTaskSimpleCarAlign{ m_Car, m_TargetDoorPos, (uint32)m_TargetDoor, m_LineUpUtility };
    case TASK_SIMPLE_CAR_OPEN_DOOR_FROM_OUTSIDE: // 0x63E405
        return new CTaskSimpleCarOpenDoorFromOutside{ m_Car, m_TargetDoor, m_LineUpUtility, m_bQuitAfterOpeningDoor };
    case TASK_SIMPLE_CAR_OPEN_LOCKED_DOOR_FROM_OUTSIDE: // 0x63E43B
        return new CTaskSimpleCarOpenLockedDoorFromOutside{ m_Car, m_TargetDoor, m_LineUpUtility };
    case TASK_SIMPLE_BIKE_PICK_UP: // 0x63E471
        return new CTaskSimplePickUpBike{ m_Car, m_TargetDoor, m_LineUpUtility };
    case TASK_SIMPLE_CAR_DRIVE_TIMED: // 0x63E314
        return new CTaskSimpleCarDriveTimed{ m_Car };
    case TASK_COMPLEX_LEAVE_CAR:
        return new CTaskComplexLeaveCar{ ped->m_pVehicle, 0, 0, true, false }; // 0x63E2B8..0x63E2E8: leaves the vehicle the PED is in (ped+0x58C), not the target car
    case TASK_COMPLEX_ENTER_BOAT_AS_DRIVER: // 0x63E2AE
        return new CTaskComplexEnterBoatAsDriver{ m_Car };
    case TASK_COMPLEX_FALL_AND_GET_UP: { // 0x63E15E
        if (FindPlayerPed() == ped) {
            FindPlayerInfo().SetLastTargetVehicle(m_Car);
        }
        if (ped && !ped->bInVehicle) {
            ped->SetUsesCollision(true);
        }
        if (m_Car) {
            CTaskSimpleCarSetPedOut::PositionPedOutOfCollision(ped, m_Car, m_TargetDoor);

            assert(m_Car->m_nNumGettingIn >= m_NumGettingInSet);
            m_Car->m_nNumGettingIn -= m_NumGettingInSet;
            m_NumGettingInSet       = 0;

            m_Car->ClearGettingInFlags(m_DoorFlagsSet);
            m_DoorFlagsSet = 0;

            if (m_Car->IsAutomobile()) {
                if (!m_Car->IsDoorMissingU32(m_TargetDoor)) {
                    m_Car->AsAutomobile()->m_damageManager.SetDoorOpen_Component((tComponent)m_TargetDoor); // 0x63E221..0x63E270 (CreateSubTask): *_Component accessors, m_TargetDoor is a TARGET_DOOR 8..11 (SetDoorOpen(eDoors) ignored it)
                }
            }
        }
        return new CTaskComplexFallAndGetUp{ IsTargetDoorOnTheLeft() ? ANIM_ID_KO_SPIN_L : ANIM_ID_KO_SPIN_R, ANIM_GROUP_DEFAULT, 2000 };
    }
    case TASK_NONE:
        return new CTaskSimpleLeaveGroup{}; // 0x63E0D8..0x63E0F8: the exe constructs a CTaskSimpleLeaveGroup (0x463540) here - NOTE/TODO: Weird
    case TASK_SIMPLE_STAND_STILL:
        return new CTaskSimpleStandStill{}; // 0x63E0CE
    default:
        NOTSA_UNREACHABLE_RET(nullptr, "taskType = {}", taskType);
    }
}

// 0x63AB90
void CTaskComplexEnterCar::SetVehicleFlags(CPed* ped) {
    m_DoorFlagsSet = CCarEnterExit::ComputeDoorFlag(m_Car, m_TargetDoor, true);
    m_Car->SetGettingInFlags(m_DoorFlagsSet);

    m_NumGettingInSet = true;
    m_Car->m_nNumGettingIn++;

    if (m_TargetDoorOppositeToFlag) {
        const auto oppositeDoorFlag = CCarEnterExit::ComputeDoorFlag(m_Car, m_TargetDoorOppositeToFlag, true);
        if (oppositeDoorFlag != m_DoorFlagsSet) {
            m_Car->SetGettingInFlags(oppositeDoorFlag);
            m_DoorFlagsSet |= oppositeDoorFlag;
        }
    }
}

// 0x63AB70
int32 CTaskComplexEnterCar::ComputeTargetDoorOppositeToFlag() const {
    return m_bAsDriver && m_TargetDoor == 8 ? 10 : 0; // I guess `8` is the driver side door?
}

// 0x63AC80
void CTaskComplexEnterCar::PreparePedForVehicleEnter(CPed* ped) {
    ped->SetUsesCollision(false);
    if (const auto tDuck = ped->GetIntelligence()->GetTaskDuck()) {
        tDuck->MakeAbortable(ped);
    }
}

// 0x63AC10
void CTaskComplexEnterCar::PrepareVehicleForPedEnter(CPed* ped) {
    if (const auto carCruiseSpeed = m_Car->m_autoPilot.m_nCruiseSpeed) {
        m_CruiseSpeed = (float)carCruiseSpeed;
    }
    if (!ped->IsPlayer() || !CCarEnterExit::CarHasDoorToOpen(m_Car, (eDoors)m_TargetDoor) || CCarEnterExit::CarHasOpenableDoor(m_Car, m_TargetDoor, ped)) {
        m_Car->m_autoPilot.SetCruiseSpeed(0);
    }
}

// 0x63ACC0
void CTaskComplexEnterCar::CreateTaskUtilityLineUpPedWithCar(CPed* ped) {
    if (m_LineUpUtility && notsa::IsFixBugs()) {
        m_LineUpUtility = new (m_LineUpUtility) CTaskUtilityLineUpPedWithCar{
            CCarEnterExit::GetPositionToOpenCarDoor(m_Car, m_TargetDoor) - ped->GetPosition(),
            600,
            0,
            m_TargetDoor
        };
        return;
    } else {
        assert(!m_LineUpUtility);
    }
    m_LineUpUtility = new CTaskUtilityLineUpPedWithCar{
        CCarEnterExit::GetPositionToOpenCarDoor(m_Car, m_TargetDoor) - ped->GetPosition(),
        600,
        0,
        m_TargetDoor
    };
}

// NOTSA - Copy paste code elimination
CTask* CTaskComplexEnterCar::CreateDragPedOutSubTask(CPed* ped) {
    const auto dragSubTask = CreateSubTask(TASK_SIMPLE_CAR_SLOW_DRAG_PED_OUT, ped); // exe 0x63F046: created BEFORE the dragged ped gets its tasks / events
    m_DraggedPed->GetIntelligence()->AddTaskPrimaryMaybeInGroup(new CTaskComplexCarSlowBeDraggedOutAndStandUp{ m_Car, m_TargetDoor }, true);
    m_DraggedPed->GetIntelligence()->GetEventGroup().Add(CEventDraggedOutCar{ m_Car, ped, m_Car->IsDriver(m_DraggedPed) }, true); // exe 0x63F0B9: bValid = 1
    if (m_Car->IsDriver(m_DraggedPed)) {
        if (const auto draggedPedGrp = m_DraggedPed->GetGroup()) {
            if (draggedPedGrp->GetMembership().IsLeader(m_DraggedPed)) {
                draggedPedGrp->GetIntelligence().AddEvent(CEventGroupEvent{ m_DraggedPed, new CEventLeaderExitedCarAsDriver{} });
            }
        }
    }
    return dragSubTask;
}

// 0x63A300
CVector CTaskComplexEnterCar::GetTargetPos() const {
    if (m_TargetDoor != 0) { // TODO: Enum
        return m_TargetDoorPos;
    }
    if (const auto tGoTo = notsa::dyn_cast_if_present<CTaskComplexGoToCarDoorAndStandStill>(m_pSubTask)) {
        return tGoTo->GetTargetPt();
    }
    return {};
}

// 0x63A380
void CTaskComplexEnterCar::GetCameraStickModifier(CPed* ped, float zoomDist, float& vertAngle, float& horzAngle, float& stickUD, float& stickLR) {
    if (!m_Car || m_Car->m_nVehicleSubType == VEHICLE_TYPE_HELI) {
        return;
    }

    const auto* pad = CPad::GetPad(0);
    if (ped->m_nPedType == PED_TYPE_PLAYER2) {
        pad = CPad::GetPad(1);
    }

    // NOTE: The original checks for `TASK_SIMPLE_CAR_OPEN_DOOR_FROM_OUTSIDE` twice
    if (!GetSubTask()) {
        return;
    }
    switch (GetSubTask()->GetTaskType()) {
    case TASK_SIMPLE_CAR_OPEN_DOOR_FROM_OUTSIDE:
    case TASK_SIMPLE_BIKE_PICK_UP:
    case TASK_SIMPLE_CAR_SLOW_DRAG_PED_OUT:
    case TASK_SIMPLE_CAR_GET_IN:
    case TASK_SIMPLE_CAR_SHUFFLE:
        break;
    default:
        return;
    }

    // Where does the player push the right stick/accelerates/brakes
    constexpr float STICK_THRESHOLD = 20.f; // 0x858BA4
    if (std::abs((float)pad->AimWeaponLeftRight(ped)) > STICK_THRESHOLD || std::abs((float)pad->AimWeaponUpDown(ped)) > STICK_THRESHOLD) {
        m_CamMovementChoice = 3;
    } else if (pad->GetAccelerate()) {
        m_CamMovementChoice = 2;
    } else if (pad->GetBrake()) {
        m_CamMovementChoice = 1;
    }
    if (m_CamMovementChoice == 3) {
        return;
    }

    // NOTE: x87 extended precision is kept by the original, unless specified otherwise
    constexpr x87d PI      = (x87d)std::numbers::pi_v<float>;     // 0x858CB8
    constexpr x87d TWO_PI  = (x87d)(2.f * std::numbers::pi_v<float>); // 0x858CBC
    constexpr x87d HALF_PI = (x87d)(std::numbers::pi_v<float> / 2.f); // 0x858FE4

    const auto& carMat = *m_Car->m_matrix; // BUG: Used w/o checking for null (below it is checked, though)
    const auto  carHeading = m_Car->m_matrix
        ? x87::atan2((double)-carMat.GetForward().x, (double)carMat.GetForward().y)
        : (double)m_Car->m_placement.m_fHeading;
    const float heading = (float)(X87R(carHeading - HALF_PI)); // Rounded to float

    const auto& carPos = m_Car->GetPosition();
    const auto& pedPos = ped->GetPosition();
    const auto& right  = carMat.GetRight();
    const x87d sideDist = (((x87d)pedPos.z - carPos.z) * right.z + ((x87d)pedPos.y - carPos.y) * right.y) + ((x87d)pedPos.x - carPos.x) * right.x;
    const float  sideDistF = (float)sideDist;

    float angle = (float)(X87R(x87::atan2(sideDist, (double)zoomDist) * (double)0.7f)); // 0x86E690 - Rounded to float
    if (-m_Car->GetColModel()->m_boundBox.m_vecMin.y > zoomDist) {
        angle = angle > 0.f ? -0.13962634f : 0.13962634f; // 0x86E694
    }

    x87d target = m_CamMovementChoice == 1
        ? (x87d)angle + ((x87d)heading + PI)
        : (x87d)heading - angle;
    if (target > (x87d)horzAngle + PI) {
        target -= TWO_PI;
    } else if (target < (x87d)horzAngle - PI) {
        target += TWO_PI;
    }
    x87d delta = target - horzAngle;

    // Choose in which direction to go
    const bool flip = (sideDistF > 0.f) == (m_CamMovementChoice == 1)
        ? delta <= -HALF_PI /* 0x859998 */
        : delta >= HALF_PI;
    if (flip) {
        delta *= -(x87d)1.0; // 0x858C1C
    }

    const NOTSA_GLOBAL_LOCAL_NS(s_Limits, 0x86E684, (std::array<float, 3>), { 0.1f, 0.2f, 0.2f });
    const NOTSA_GLOBAL_LOCAL_NS(s_Factors, 0x86E678, (std::array<float, 3>), { 0.1f, 0.2f, 0.2f });
    const float limit     = s_Limits[m_CamMovementChoice];
    if (delta > limit) {
        delta = limit;
    } else if (delta < -limit) {
        delta = -limit;
    }
    stickLR = (float)(delta * s_Factors[m_CamMovementChoice] + stickLR);

    if (vertAngle > NOTSA_GLOBAL_EXPR(0x8D2ECC, (float), k_8D2ECC)) { // .data global in the original (-10 degrees, ~-0.17453294)
        stickUD = (float)((x87d)stickUD - (x87d)s_Factors[m_CamMovementChoice] * s_Limits[m_CamMovementChoice]);
    }
}

// 0x63A690
CVehicle* CTaskComplexEnterCar::GetCameraAvoidVehicle() {
    if (m_Car && m_pSubTask) {
        switch (m_pSubTask->GetTaskType()) {
        case TASK_COMPLEX_LEAVE_CAR:
        case TASK_SIMPLE_CAR_OPEN_DOOR_FROM_OUTSIDE:
        case TASK_SIMPLE_CAR_OPEN_LOCKED_DOOR_FROM_OUTSIDE:
        case TASK_SIMPLE_BIKE_PICK_UP:
        case TASK_SIMPLE_STAND_STILL:
        case TASK_SIMPLE_CAR_QUICK_DRAG_PED_OUT:
        case TASK_SIMPLE_CAR_SLOW_DRAG_PED_OUT:
        case TASK_SIMPLE_CAR_SET_PED_OUT:
        case TASK_COMPLEX_ENTER_BOAT_AS_DRIVER:
        case TASK_SIMPLE_CAR_DRIVE_TIMED:
        case TASK_SIMPLE_CAR_GET_IN:
        case TASK_SIMPLE_CAR_CLOSE_DOOR_FROM_INSIDE:
        case TASK_SIMPLE_CAR_SHUFFLE:
        case TASK_SIMPLE_CAR_ALIGN:
        case TASK_SIMPLE_CAR_SET_PED_IN_AS_DRIVER:
        case TASK_SIMPLE_CAR_SET_PED_IN_AS_PASSENGER:
            return m_Car;
        }
    }
    return nullptr;
}
