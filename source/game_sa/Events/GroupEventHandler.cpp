#include "StdInc.h"

#include "GroupEventHandler.h"
#include "EventHandler.h"
#include "Ragdoll/IKChainManager.h"

#include "Tasks/TaskTypes/TaskComplexStareAtPed.h"
#include "Tasks/TaskTypes/TaskSimpleNone.h"
#include "Tasks/TaskTypes/TaskComplexLeaveAnyCar.h"
#include "Tasks/TaskTypes/TaskComplexGangJoinRespond.h"
#include "Tasks/TaskTypes/TaskSimpleGoToPoint.h"
#include "Tasks/TaskTypes/TaskComplexEnterCarAsPassenger.h"
#include "Tasks/TaskTypes/TaskComplexEnterCarAsPassengerWait.h"
#include "Tasks/TaskTypes/TaskComplexLeaveCar.h"
#include "Tasks/TaskTypes/TaskComplexLeaveCarAsPassengerWait.h"
#include "Tasks/TaskTypes/TaskComplexSmartFleeEntity.h"
#include "Tasks/TaskTypes/TaskSimpleWaitUntilLeaderAreaCodesMatch.h"
#include "Tasks/TaskTypes/SeekEntity/TaskComplexSeekEntity.h"
#include "Tasks/TaskTypes/SeekEntity/PosCalculators/EntitySeekPosCalculatorStandard.h"
#include "Tasks/TaskTypes/TaskGoToVehicleAndLean.h"
#include "Tasks/TaskTypes/TaskComplexKillPedOnFoot.h"
#include "Tasks/TaskTypes/TaskGangHassleVehicle.h"
#include "Tasks/TaskTypes/TaskGangHasslePed.h"
#include "Tasks/TaskTypes/TaskComplexSignalAtPed.h"
#include "Tasks/TaskTypes/TaskComplexPartnerGreet.h"
#include "Tasks/TaskTypes/TaskComplexPartnerDeal.h"

#include "Tasks/Allocators/TaskAllocator.h"
#include "Tasks/Allocators/TaskAllocatorPlayerCommandAttack.h"
#include "Tasks/Allocators/TaskAllocatorKillThreatsBasic.h"
#include "Tasks/Allocators/TaskAllocatorKillThreatsBasicRandomGroup.h"
#include "Tasks/Allocators/TaskAllocatorKillThreatsDriveby.h"

#include "Events/EventVehicleDamage.h"
#include "Events/EventGunShot.h"
#include "Events/EventSexyPed.h"
#include "Events/EventAcquaintancePed.h"
#include "Events/EventPlayerCommandToGroup.h"
#include "Events/EventPlayerCommandToGroupAttack.h"
#include "Events/EventPlayerCommandToGroupGather.h"
#include "Events/EventGunAimedAt.h"
#include "Events/EventDraggedOutCar.h"
#include "Events/EventDanger.h"
#include "Events/EventDamage.h"
#include "Events/EventLeanOnVehicle.h"
#include "Events/EventSeenCop.h"
#include "Events/EventNewGangMember.h"
#include "Events/EventLeaderEntryExit.h"
#include "Events/EventLeaderExitedCarAsDriver.h"
#include "Events/EventLeaderEnteredCarAsDriver.h"
#include "Tasks/TaskSequences.h"
#include "Tasks/TaskComplexUseSequence.h"
#include "Tasks/TaskComplexSequence.h"
#include "Tasks/TaskTypes/TaskSimpleCarDrive.h"
#include "Tasks/TaskTypes/TaskComplexLeaveAnyCar.h"
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#endif

void CGroupEventHandler::InjectHooks() {
    RH_ScopedClass(CGroupEventHandler);
    RH_ScopedCategory("Events");

    RH_ScopedInstall(IsKillTaskAppropriate, 0x5F7A60);
    RH_ScopedInstall(ComputeWalkAlongsideResponse, 0x5FA910);
    RH_ScopedInstall(ComputeStareResponse, 0x5F9BD0);
    RH_ScopedInstall(ComputeResponseVehicleDamage, 0x5FC070);
    RH_ScopedInstall(ComputeResponseShotFired, 0x5FBDF0);
    RH_ScopedInstall(ComputeResponseSexyPed, 0x5FB390);
    RH_ScopedInstall(ComputeResponseSeenCop, 0x5FBCB0);
    RH_ScopedInstall(ComputeResponsePlayerCommand, 0x5FB470);
    RH_ScopedInstall(ComputeResponsePedThreat, 0x5FBB90);
    RH_ScopedInstall(ComputeResponsePedFriend, 0x5FB2D0);
    RH_ScopedInstall(ComputeResponseNewGangMember, 0x5F9840);
    RH_ScopedInstall(ComputeResponseLeaderExitedCar, 0x5F90A0);
    RH_ScopedInstall(ComputeResponsLeaderQuitEnteringCar, 0x5F9530);
    RH_ScopedInstall(ComputeResponseLeaderEnteredCar, 0x5F8900);
    RH_ScopedInstall(ComputeResponseLeaderEnterExit, 0x5F9710);
    RH_ScopedInstall(ComputeResponseGunAimedAt, 0x5FBD10);
    RH_ScopedInstall(ComputeResponseGather, 0x5F99F0);
    RH_ScopedInstall(ComputeResponseDraggedOutCar, 0x5FBE70);
    RH_ScopedInstall(ComputeResponseDanger, 0x5FB540);
    RH_ScopedInstall(ComputeResponseDamage, 0x5FBF50);
    RH_ScopedInstall(ComputeMemberResponses, 0x5FAA50);
    RH_ScopedInstall(ComputeLeanOnVehicleResponse, 0x5F9B20);
    RH_ScopedInstall(ComputeKillThreatsBasicResponse, 0x5FB590);
    RH_ScopedInstall(ComputeKillPlayerBasicResponse, 0x5FB670);
    RH_ScopedInstall(ComputeHassleThreatResponse, 0x5F9D50);
    RH_ScopedInstall(ComputeHassleSexyPedResponse, 0x5FA020);
    RH_ScopedInstall(ComputeHandSignalResponse, 0x5FA820);
    RH_ScopedInstall(ComputeGreetResponse, 0x5FA550);
    RH_ScopedInstall(ComputeFleePedResponse, 0x5FA130);
    RH_ScopedInstall(ComputeEventResponseTasks, 0x5FC200);
    RH_ScopedInstall(ComputeDrivebyResponse, 0x5F7A00);
    RH_ScopedInstall(ComputeDoDealResponse, 0x5FA290);
}

bool IsPedInPlayersGroup(CPedGroup* pg, CPed* p) {
    const auto playerGrp = &FindPlayerPed(-1)->GetPlayerGroup();
    if (pg == playerGrp) {
        return true;
    }
    if (playerGrp->GetMembership().IsMember(p)) {
        return true;
    }
    return false;
}

void MaybeAdjustTaskOfGroupThreatEvent(const CEventEditableResponse& e, CPedGroup* pg, CPed* originator, CPed* srcPed) {
    // exe 0x5FBD3F..0x5FBD87 (GunAimedAt) / 0x5FBF80..0x5FBFCB (Damage): only for NON-mission groups, and the leader must not be friendly with the SOURCE ped
    if (!pg->m_bIsMissionGroup && srcPed->IsPlayer()) {
        if (const auto l = pg->GetMembership().GetLeader()) {
            if (!l->GetActiveWeapon().IsTypeMelee() && !l->GetIntelligence()->IsFriendlyWith(*srcPed)) {
                const_cast<CEventEditableResponse*>(&e)->m_TaskId = TASK_GROUP_KILL_THREATS_BASIC; // nice R*
            }
        }
    }
}

// 0x5F7A60
bool CGroupEventHandler::IsKillTaskAppropriate(CPedGroup* g, CPed* threat) {
    if (g->m_bIsMissionGroup || threat->GetActiveWeapon().IsTypeMelee()) {
        return true;
    }
    for (auto* const m : g->GetMembership().GetMembers()) {
        if (!m->GetActiveWeapon().IsTypeMelee()) {
            return true;
        }
    }
    return false;
}

// 0x5FA910
CTaskAllocator* CGroupEventHandler::ComputeWalkAlongsideResponse(CPedGroup* pg, CPed* ped1, CPed* ped2) {
    NOTSA_UNREACHABLE_RET(nullptr); // Unused
}

// 0x5F9BD0
CTaskAllocator* CGroupEventHandler::ComputeStareResponse(CPedGroup* pg, CPed* stareAt, CPed* originatorPed, int32 timeout, int32 timeoutBias) {
    if (!stareAt) {
        return nullptr;
    }
    if (!pg->GetMembership().GetLeader()) {
        return nullptr;
    }
    // exe 0x5F9C26..0x5F9C57: the full 3D squared distance, bail out when it is > 64.0 (0x859A44; was 2D and >=)
    if ((stareAt->GetPosition() - pg->GetMembership().GetLeader()->GetPosition()).SquaredMagnitude() > 64.f) {
        return nullptr;
    }
    for (auto* const m : pg->GetMembership().GetMembers()) {
        pg->GetIntelligence().SetEventResponseTask(
            m,
            CTaskComplexStareAtPed{
                pg,
                stareAt,
                timeout + CGeneral::GetRandomNumberInRange(-timeoutBias, timeoutBias)
            }
        );
    }
    return nullptr;
}

// 0x5FC070
CTaskAllocator* CGroupEventHandler::ComputeResponseVehicleDamage(const CEventVehicleDamage& e, CPedGroup* pg, CPed* originator) {
    if (!e.m_attacker || !e.m_attacker->GetIsTypePed()) {
        return nullptr;
    }
    const auto threat = e.m_attacker->AsPed();
    switch (e.m_TaskId) {
    case TASK_GROUP_KILL_THREATS_BASIC:  return ComputeKillThreatsBasicResponse(pg, threat, originator, true);
    case TASK_GROUP_KILL_PLAYER_BASIC:   return ComputeKillPlayerBasicResponse(pg, threat, originator, true); 
    case TASK_GROUP_FLEE_THREAT:         return ComputeFleePedResponse(pg, threat, originator, true);         
    case TASK_GROUP_USE_MEMBER_DECISION: return ComputeMemberResponses(e, pg, originator);                      
    case TASK_GROUP_DRIVEBY:             return ComputeDrivebyResponse(pg, threat, originator);
    }
    return nullptr;
}

// 0x5FBDF0
CTaskAllocator* CGroupEventHandler::ComputeResponseShotFired(const CEventGunShot& e, CPedGroup* pg, CPed* originator) {
    if (!e.m_firedBy || !e.m_firedBy->GetIsTypePed()) {
        return nullptr;
    }
    const auto threat = e.m_firedBy->AsPed();
    switch (e.m_TaskId) {
    case TASK_GROUP_KILL_THREATS_BASIC:  return ComputeKillThreatsBasicResponse(pg, threat, originator, false);
    case TASK_GROUP_FLEE_THREAT:         return ComputeFleePedResponse(pg, threat, originator, false);
    case TASK_GROUP_USE_MEMBER_DECISION: return ComputeMemberResponses(e, pg, originator);
    }
    return nullptr;
}

// 0x5FB390
CTaskAllocator* CGroupEventHandler::ComputeResponseSexyPed(const CEventSexyPed& e, CPedGroup* pg, CPed* originator) {
#ifdef NOTSA_STATEHASH
    if (notsa::rr::Grp75Want()) { // BOOTLOG75 (log only, pure reads)
        CPed* const sp = e.m_SexyPed;
        notsa::rr::BootLog75("S", "group=%d ComputeResponseSexyPed sexyPed=%d:%d originator=%d isMember=%d inPlayersGroup=%d taskId=%d", CPedGroups::GetGroupId(pg),
            sp ? (int)GetPedPool()->GetIndex(sp) : -1, sp ? (int)sp->m_nModelIndex : -1, originator ? (int)GetPedPool()->GetIndex(originator) : -1,
            sp ? (int)pg->GetMembership().IsMember(sp) : -1, sp ? (int)IsPedInPlayersGroup(pg, sp) : -1, (int)e.m_TaskId);
    }
#endif
    if (!e.m_SexyPed) {
        return nullptr;
    }
    if (pg->GetMembership().IsMember(e.m_SexyPed)) {
        return nullptr;
    }
    if (IsPedInPlayersGroup(pg, e.m_SexyPed)) {
        return nullptr;
    }
    switch (e.m_TaskId) {
    case TASK_GROUP_STARE_AT_PED:    return ComputeStareResponse(pg, e.m_SexyPed, originator, CGeneral::GetRandomNumberInRange(3000, 5000), 1000);
    case TASK_GROUP_HASSLE_SEXY_PED: return ComputeHassleSexyPedResponse(pg, e.m_SexyPed, originator);
    }
    return nullptr;
}

// 0x5FBCB0
CTaskAllocator* CGroupEventHandler::ComputeResponseSeenCop(const CEventSeenCop& e, CPedGroup* pg, CPed* originator) {
    switch (e.m_TaskId) {
    case TASK_GROUP_KILL_THREATS_BASIC: return ComputeKillThreatsBasicResponse(pg, e.m_AcquaintancePed, originator, false);
    case TASK_GROUP_FLEE_THREAT:        return ComputeFleePedResponse(pg, e.m_AcquaintancePed, originator, false);
    case TASK_GROUP_HAND_SIGNAL:        return ComputeHandSignalResponse(pg, e.m_AcquaintancePed, originator);
    }
    return nullptr;
}

// 0x5FB470
CTaskAllocator* CGroupEventHandler::ComputeResponsePlayerCommand(const CEventPlayerCommandToGroup& e, CPedGroup* pg, CPed* originator) {
    switch (e.m_command) {
    case ePlayerGroupCommand::PLAYER_GROUP_COMMAND_GATHER:
        return ComputeResponseGather(static_cast<const CEventPlayerCommandToGroupGather&>(e), pg, originator);
    case ePlayerGroupCommand::PLAYER_GROUP_COMMAND_ATTACK:
        if (e.m_target) {
            return new CTaskAllocatorPlayerCommandAttack{
                e.m_target,
                e.m_target->GetGroupId(),
                e.m_target->m_nPedType
            };
        }
        break;
    }
    return nullptr;
}

// 0x5FBB90
CTaskAllocator* CGroupEventHandler::ComputeResponsePedThreat(const CEventAcquaintancePed& e, CPedGroup* pg, CPed* originator) {
    if (!e.m_AcquaintancePed) {
        return nullptr;
    }
    if (pg->GetMembership().IsMember(e.m_AcquaintancePed)) {
        return nullptr;
    }
    switch (e.m_TaskId) {
    case TASK_GROUP_KILL_THREATS_BASIC:    return ComputeKillThreatsBasicResponse(pg, e.m_AcquaintancePed, originator, false);
    case TASK_GROUP_STARE_AT_PED:          return ComputeStareResponse(pg, e.m_AcquaintancePed, originator, 99'999'999, false); // 1.15740739583 days
    case TASK_GROUP_FLEE_THREAT:           return ComputeFleePedResponse(pg, e.m_AcquaintancePed, originator, false);
    case TASK_GROUP_HASSLE_THREAT:         return ComputeHassleThreatResponse(pg, e.m_AcquaintancePed, originator, true);
    case TASK_GROUP_USE_MEMBER_DECISION:   return ComputeMemberResponses(e, pg, originator);
    case TASK_GROUP_DRIVEBY:               return ComputeDrivebyResponse(pg, e.m_AcquaintancePed, originator);
    case TASK_GROUP_HASSLE_THREAT_PASSIVE: return ComputeHassleThreatResponse(pg, e.m_AcquaintancePed, originator, false);
    }
    return nullptr;
}

// 0x5FB2D0
CTaskAllocator* CGroupEventHandler::ComputeResponsePedFriend(const CEventAcquaintancePed& e, CPedGroup* pg, CPed* originator) {
    if (!e.m_AcquaintancePed) {
        return nullptr;
    }
    if (IsPedInPlayersGroup(pg, e.m_AcquaintancePed)) {
        return nullptr;
    }
    // exe 0x5FB339..0x5FB346: also bails out for the group's own ped and for any member of THIS group
    if (e.m_AcquaintancePed == pg->m_pPed || pg->GetMembership().IsMember(e.m_AcquaintancePed)) {
        return nullptr;
    }
    switch (e.m_TaskId) {
    case TASK_GROUP_PARTNER_DEAL:  return ComputeDoDealResponse(pg, e.m_AcquaintancePed, originator);
    case TASK_GROUP_PARTNER_GREET: return ComputeGreetResponse(pg, e.m_AcquaintancePed, originator);
    }
    return nullptr;
}

// 0x5F9840
CTaskAllocator* CGroupEventHandler::ComputeResponseNewGangMember(const CEventNewGangMember& e, CPedGroup* pg, CPed* originator) {
    // exe 0x5F9873 / 0x5F9890: returns for no ped and for a ped that is NOT a member (7 slots + leader); a member (the recruit just added) answers (port: the test was inverted)
    if (!e.m_member || !pg->GetMembership().IsMember(e.m_member)) {
        return nullptr;
    }
    CTaskComplexSequence tseq{
        new CTaskComplexLeaveAnyCar{0, false, true},
        new CTaskComplexGangJoinRespond{true}
    };
    if (pg->GetMembership().GetLeader() == FindPlayerPed(0)) {
        tseq.AddTask(new CTaskSimpleGoToPoint{
            eMoveState::PEDMOVE_RUN,
            FindPlayerPed(0)->GetPosition(),
            3.f,
            true
        });
    }
    pg->GetIntelligence().SetEventResponseTask(e.m_member, tseq);
    return nullptr;
}

// 0x5F90A0
CTaskAllocator* CGroupEventHandler::ComputeResponseLeaderExitedCar(const CEventEditableResponse&, CPedGroup* pg, CPed* originator) {
    const auto leader = pg->GetMembership().GetLeader();
    // exe 0x5F90D8..0x5F9506: loops over the 7 follower SLOTS (null slots skipped, but `i` is the slot: the leave delay is slot * 500)
    for (int32 i = 0; i < TOTAL_PED_GROUP_FOLLOWERS; i++) {
        CPed* const m = pg->GetMembership().GetMember(i);
        if (!m) {
            continue;
        }
        CVehicle* mveh{};
        if (m->m_pVehicle && m->bInVehicle && m->m_pVehicle == leader->m_pVehicle) { // exe 0x5F90EE..0x5F9106 -> 0x5F9144: in the leader's vehicle => THAT vehicle is the one to leave (the port skipped these members)
            mveh = m->m_pVehicle;
        } else if (const auto t = m->GetTaskManager().Find<CTaskComplexEnterCarAsPassengerWait>(false); !t || !(mveh = t->GetCar())) {
            if (const auto t = m->GetTaskManager().Find<CTaskComplexEnterCarAsPassenger>(false); !t || !(mveh = t->GetTargetCar())) {
                continue;
            }
        }
        const auto SetResponseTask = [&](const auto& task) {
            pg->GetIntelligence().SetEventResponseTask(m, task);
        };
        const auto isVehOnFire = mveh->m_pFireParticle && mveh->m_pFireParticle->GetPlayStatus() == eFxSystemPlayStatus::FX_PLAYING;
        if (notsa::contains<int>({ 15, 16 }, mveh->m_pHandlingData->m_nAnimGroup)) { // TODO: Enums
            if (isVehOnFire) { // INVERTED - 0x5F9483 
                SetResponseTask(CTaskComplexSequence{
                    new CTaskComplexLeaveCarAsPassengerWait{mveh},
                    new CTaskComplexSmartFleeEntity{
                        mveh,
                        false,
                        15.f,
                        1'000'000,
                        1000,
                        fEntityPosChangeThreshold
                    }
                });
            } else { // 0x5F937C
                SetResponseTask(CTaskComplexLeaveCarAsPassengerWait{
                    mveh
                });
            }
        } else {
            // NOTSA/NOTE:
            // To make this behave the same as the OG code we'd have to either:
            // - Use `pg->GetMembership() * 500`
            // - Use an `for i` loop [to iterate the array]
            // But I'm way too fancy to do that, so...
            if (isVehOnFire) { // INVERTED
                SetResponseTask(CTaskComplexSequence{ // 0x5F9193
                    new CTaskComplexLeaveCar{
                        mveh,
                        eTargetDoor::TARGET_DOOR_FRONT_LEFT,
                        CGeneral::GetRandomNumberInRange(-250, 250) + (i + 1) * 500, // SEE NOTE
                        false,
                        false
                    },
                    new CTaskComplexSmartFleeEntity{
                        mveh,
                        false,
                        15.f,
                        1'000'000,
                        1'000,
                        fEntityPosChangeThreshold
                    }
                });
            } else { // 0x5F92AA..0x5F92E7
                // exe: delay = slot * 500 - (int)(rand() * (1/32768) * -500.0) + 250, i.e. slot * 500 + [250, 749] (NOT rand(-250, 250) as in the burning case)
                const auto rnd = -(int32)((float)(CGeneral::GetRandomNumber() & 0xFFFF) * (1.f / 32768.f) * 500.f);
                SetResponseTask(CTaskComplexLeaveCar{
                    mveh,
                    eTargetDoor::TARGET_DOOR_FRONT_LEFT,
                    (i * 500 - rnd) + 250,
                    false,
                    false
                });
            }
        }
    }
    return nullptr;
}

// 0x5F8900
CTaskAllocator* CGroupEventHandler::ComputeResponseLeaderEnteredCar(const CEvent& e, CPedGroup* pg, CPed* originator) {
    const auto& event  = static_cast<const CEventLeaderEnteredCarAsDriver&>(e);
    const auto  taskId = event.m_TaskId;
    const auto  seqId  = pg->GetIntelligence().GetTaskSeqId();
    const auto  leader = pg->GetMembership().GetLeader();
    const auto  veh    = event.m_vehicle;
    if (!leader || !veh) {
        return nullptr;
    }

    auto& intel = pg->GetIntelligence();

    // Followers sorted so that mission peds come first
    std::array<CPed*, TOTAL_PED_GROUP_FOLLOWERS> sortedFollowers{};
    {
        size_t n = 0;
        for (auto i = 0; i < TOTAL_PED_GROUP_FOLLOWERS; i++) {
            if (const auto m = pg->GetMembership().GetMember(i); m && m->IsCreatedBy(PED_MISSION)) {
                sortedFollowers[n++] = m;
            }
        }
        for (auto i = 0; i < TOTAL_PED_GROUP_FOLLOWERS; i++) {
            if (const auto m = pg->GetMembership().GetMember(i); m && !m->IsCreatedBy(PED_MISSION)) {
                sortedFollowers[n++] = m;
            }
        }
    }

    const auto GetNumFollowers = [&] {
        auto n = 0;
        for (auto i = 0; i < TOTAL_PED_GROUP_FOLLOWERS; i++) {
            if (pg->GetMembership().GetMember(i)) {
                n++;
            }
        }
        return n;
    };

    // Inlined: Whenever the ped should be forced to sit in the front seat
    const auto ShouldForceFrontSeat = [&](CPed* ped) {
        if (GetNumFollowers() != 1 || veh->m_nVehicleType == VEHICLE_TYPE_BIKE || veh->m_nVehicleSubType == VEHICLE_TYPE_QUAD) {
            return false;
        }
        const auto front = veh->m_apPassengers[0];
        if (!front || front == ped) {
            return true;
        }
        for (auto i = 0; i < TOTAL_PED_GROUP_FOLLOWERS; i++) { // Already a follower?
            if (pg->GetMembership().GetMember(i) == front) {
                return false;
            }
        }
        if (pg->GetMembership().GetLeader() == front) {
            return false;
        }
        return !front->bDontDragMeOutCar;
    };

    CPed* prevPed      = leader;
    int32 numAssigned  = 0;
    for (CPed* const ped : sortedFollowers) {
        if (!ped) {
            continue;
        }

        if (numAssigned >= (int32)veh->m_nMaxPassengers) { // Vehicle full => Make them leave any vehicle they're in
            intel.SetTask(ped, CTaskComplexLeaveAnyCar{ 0, true, false }, intel.GetPedTaskPairs());
            continue;
        }

        if (taskId == TASK_GROUP_ENTER_CAR_AND_PERFORM_SEQUENCE && seqId >= 0 && seqId < CTaskSequences::NUM_SEQUENCES && CTaskSequences::ms_taskSequence[seqId].IsActive()) {
            // Enter the car, and then perform the sequence
            const auto forceFrontSeat = ShouldForceFrontSeat(ped);
            CTaskComplexSequence seq{};
            seq.AddTask(new CTaskComplexEnterCarAsPassengerWait{ veh, prevPed, forceFrontSeat, PEDMOVE_RUN });
            seq.AddTask(new CTaskComplexUseSequence{ seqId });
            intel.SetTask(ped, seq, intel.GetPedTaskPairs());
        } else {
            // Just enter the car
            const auto forceFrontSeat = ShouldForceFrontSeat(ped);
            // exe 0x5F8C4C..0x5F8E6A: the stack task lives until after the drive-sequence block (its destructor 0x63B3C0 at 0x5F8E6A, after the sequence's 0x6389F0),
            // not just for the SetTask call: the order of the CReference frees/allocs of its veh / prevPed refs against the sequence's tasks
            const CTaskComplexEnterCarAsPassengerWait enterTask{ veh, prevPed, forceFrontSeat, PEDMOVE_RUN };
            intel.SetTask(ped, enterTask, intel.GetPedTaskPairs());

            // Make the ped drive (Once they're in the car)
            if (!ped->bHasGroupDriveTask) {
                ped->bHasGroupDriveTask = true;

                CTaskComplexSequence seq{};
                seq.AddTask(new CTaskSimpleCarDrive{ veh, nullptr, true });
                if (const auto defTask = intel.GetTaskDefault(ped)) {
                    seq.AddTask(defTask->Clone());
                }
                intel.SetDefaultTask(ped, seq);
            }
        }

        numAssigned++;
        prevPed = ped;
    }

    // Make the leader drive (If they're not a player)
    if (!leader->IsPlayer() && !leader->bHasGroupDriveTask) {
        leader->bHasGroupDriveTask = true;

        CTaskComplexSequence seq{};
        seq.AddTask(new CTaskSimpleCarDrive{ veh, nullptr, true });
        if (const auto defTask = intel.GetTaskDefault(leader)) {
            seq.AddTask(defTask->Clone());
        }
        intel.SetDefaultTask(leader, seq);
    }

    return nullptr;
}

// 0x5F9710
CTaskAllocator* CGroupEventHandler::ComputeResponseLeaderEnterExit(const CEventLeaderEntryExit& e, CPedGroup* pg, CPed* originator) {
    const auto pgms   = &pg->GetMembership();
    const auto leader = pgms->GetLeader();
    if (!leader) {
        return nullptr;
    }
    for (auto* const m : pgms->GetFollowers()) {
        if (m->bInVehicle) {
            continue;
        }
        CTaskSimpleWaitUntilLeaderAreaCodesMatch task{leader};
        if (task.ProcessPed(m)) {
            m->SetUsesCollision(true);
        } else {
            pg->GetIntelligence().SetEventResponseTask(m, task);
        }
    }
    return nullptr;
}

// 0x5FBD10
CTaskAllocator* CGroupEventHandler::ComputeResponseGunAimedAt(const CEventGunAimedAt& e, CPedGroup* pg, CPed* originator) {
    const auto src = e.GetSourceEntity();
    if (!src || !src->GetIsTypePed()) {
        return nullptr;
    }
    const auto srcPed = src->AsPed();
    MaybeAdjustTaskOfGroupThreatEvent(e, pg, originator, srcPed);
    switch (e.m_TaskId) {
    case TASK_GROUP_KILL_THREATS_BASIC:  return ComputeKillThreatsBasicResponse(pg, srcPed, originator, false);
    case TASK_GROUP_FLEE_THREAT:         return ComputeFleePedResponse(pg, srcPed, originator, false);
    case TASK_GROUP_USE_MEMBER_DECISION: return ComputeMemberResponses(e, pg, originator);
    }
    return nullptr;
}

// 0x5F99F0
CTaskAllocator* CGroupEventHandler::ComputeResponseGather(const CEventPlayerCommandToGroupGather& e, CPedGroup* pg, CPed* originator) {
    for (auto* const m : pg->GetMembership().GetFollowers()) {
        pg->GetIntelligence().SetEventResponseTask(
            m,
            CTaskComplexSeekEntity<CEntitySeekPosCalculatorStandard>{
                originator,
                50'000,
                1'000,
                7.5f,
                2.f,
                2.f,
                true,
                true,
                CEntitySeekPosCalculatorStandard{}
            }
        );
    }
    return nullptr;
}

// 0x5FBE70
CTaskAllocator* CGroupEventHandler::ComputeResponseDraggedOutCar(const CEventDraggedOutCar& e, CPedGroup* pg, CPed* originator) {
    if (!e.m_CarJacker) {
        return nullptr;
    }
    assert(e.m_CarJacker->GetIsTypePed()); // Original code just `returns nullptr` in this case, but but since `m_CarJacker` is typed as `CPed*` it *should* be at least a `CPed*`
    switch (e.m_TaskId) {
    case TASK_GROUP_KILL_THREATS_BASIC:
        return e.m_CarJacker->IsPlayer() && originator && originator->GetIntelligence()->Respects(e.m_CarJacker) && !pg->m_bIsMissionGroup
            ? ComputeFleePedResponse(pg, e.m_CarJacker, originator, false)
            : ComputeKillThreatsBasicResponse(pg, e.m_CarJacker, originator, false);
    case TASK_GROUP_FLEE_THREAT:         return ComputeFleePedResponse(pg, e.m_CarJacker, originator, false);
    case TASK_GROUP_USE_MEMBER_DECISION: return ComputeMemberResponses(e, pg, originator);
    case TASK_GROUP_EXIT_CAR:            return ComputeResponseLeaderExitedCar(static_cast<const CEventEditableResponse&>(e), pg, originator);
    }
    return nullptr;
}

// 0x5FB540
CTaskAllocator* CGroupEventHandler::ComputeResponseDanger(const CEventDanger& e, CPedGroup* pg, CPed* originator) {
    const auto esrc = e.GetSourceEntity();
    if (!esrc || !esrc->GetIsTypePed()) {
        return nullptr;
    }
    switch (e.m_TaskId) {
    case TASK_GROUP_FLEE_THREAT: return ComputeFleePedResponse(pg, esrc->AsPed(), originator, false);
    }
    return nullptr;
}

// 0x5FBF50
CTaskAllocator* CGroupEventHandler::ComputeResponseDamage(const CEventDamage& e, CPedGroup* pg, CPed* originator) {
    const auto src = e.m_pSourceEntity; // exe 0x5FBF5B: the raw field [e+0x14], NOT the virtual GetSourceEntity (which maps a vehicle to its driver)
    if (!src || !src->GetIsTypePed()) {
        return nullptr;
    }
    const auto srcPed = src->AsPed();
    MaybeAdjustTaskOfGroupThreatEvent(e, pg, originator, srcPed);
    switch (e.m_TaskId) {
    case TASK_GROUP_KILL_THREATS_BASIC:  return ComputeKillThreatsBasicResponse(pg, srcPed, originator,  true);
    case TASK_GROUP_KILL_PLAYER_BASIC:   return ComputeKillPlayerBasicResponse(pg, srcPed, originator, true);
    case TASK_GROUP_FLEE_THREAT:         return ComputeFleePedResponse(pg, srcPed, originator, true);
    case TASK_GROUP_USE_MEMBER_DECISION: return ComputeMemberResponses(e, pg, originator);
    }
    return nullptr;
}

// 0x5F9530
CTaskAllocator* CGroupEventHandler::ComputeResponsLeaderQuitEnteringCar(const CEvent& e, CPedGroup* pg, CPed* originator) {
    // NOTE: The original code iterates over the raw member slots (some of which might be null),
    // and the delay is calculated using the slot index, so we have to do the same.
    for (int32 i = 0; i < TOTAL_PED_GROUP_FOLLOWERS; i++) {
        CPed* const m = pg->GetMembership().GetMember(i);
        if (!m) {
            continue;
        }

        if (m->bInVehicle && m->m_pVehicle) { // Member is in a vehicle => Make them leave it
            pg->GetIntelligence().SetEventResponseTask(m, CTaskComplexLeaveCar{
                m->m_pVehicle,
                TARGET_DOOR_FRONT_LEFT,
                i * 500,
                true,
                false
            });
            continue;
        }

        // Otherwise check if they're trying to enter a vehicle => Make them leave it
        CVehicle* veh{};
        if (const auto t = m->GetTaskManager().Find<CTaskComplexEnterCarAsPassengerWait>(false); !t || !(veh = t->GetCar())) {
            if (const auto t = m->GetTaskManager().Find<CTaskComplexEnterCarAsPassenger>(false); !t || !(veh = t->GetTargetCar())) {
                continue;
            }
        }

        // This is an inlined `rand() * -500.f` => The result is a number in range [0, 499]
        const auto rnd = -(int32)((float)(CGeneral::GetRandomNumber() & 0xFFFF) * (1.f / 32768.f) * 500.f);
        pg->GetIntelligence().SetEventResponseTask(m, CTaskComplexLeaveCar{
            veh,
            TARGET_DOOR_FRONT_LEFT,
            (i * 500 - rnd) + 250,
            false,
            false
        });
    }
    return nullptr;
}

// 0x5FAA50
CTaskAllocator* CGroupEventHandler::ComputeMemberResponses(const CEventEditableResponse& e, CPedGroup* pg, CPed* originator) {
    const std::unique_ptr<CEventEditableResponse> clone{ static_cast<CEventEditableResponse*>(const_cast<CEventEditableResponse&>(e).Clone()) };
    // exe 0x5FAA84..0x5FAB2F: all 8 slots (the LEADER too), and ComputeEventResponseTask runs after ComputeResponseTaskType (no `else`)
    for (auto* const m : pg->GetMembership().GetMembers()) {
        if (!m->IsAlive()) {
            continue;
        }
        if (clone->HasEditableResponse()) {
            clone->m_TaskId = TASK_NONE;
            clone->ComputeResponseTaskType(m, true);
        }
        if (const auto rt = std::unique_ptr<CTask>(CEventHandler::ComputeEventResponseTask(*m, *clone))) {
            pg->GetIntelligence().SetEventResponseTask(m, *rt);
        }
    }
    return nullptr;
}

// 0x5F9B20
CTaskAllocator* CGroupEventHandler::ComputeLeanOnVehicleResponse(const CEventLeanOnVehicle& e, CPedGroup* pg, CPed* originator) {
    const auto leader = pg->GetMembership().GetLeader();
    if (!leader) {
        return nullptr;
    }
    pg->GetIntelligence().SetEventResponseTask(
        leader,
        CTaskGoToVehicleAndLean{e.m_vehicle, e.m_leanAnimDurationInMs}
    );
    return nullptr;
}

// 0x5FB590
CTaskAllocator* CGroupEventHandler::ComputeKillThreatsBasicResponse(CPedGroup* pg, CPed* threat, CPed* originator, bool bDamageOriginator) {
    if (!IsKillTaskAppropriate(pg, threat)) {
        return ComputeFleePedResponse(pg, threat, originator, false);
    }
    if (pg->m_bIsMissionGroup) {
        return new CTaskAllocatorKillThreatsBasic{threat};
    }
    return new CTaskAllocatorKillThreatsBasicRandomGroup{threat};
}

// 0x5FB670
CTaskAllocator* CGroupEventHandler::ComputeKillPlayerBasicResponse(CPedGroup* pg, CPed* threat, CPed* originator, bool bDamageOriginator) {
    if (!threat) {
        return nullptr;
    }
    if (!IsKillTaskAppropriate(pg, threat)) {
        return ComputeFleePedResponse(pg, threat, originator, false);
    }
    for (auto* const m : pg->GetMembership().GetMembers()) {
        pg->GetIntelligence().SetEventResponseTask(
            m,
            CTaskComplexKillPedOnFoot{ threat }
        );
    }
    return nullptr;
}

// 0x5F9D50
CTaskAllocator* CGroupEventHandler::ComputeHassleThreatResponse(CPedGroup* pg, CPed* threat, CPed* originator, bool bBeAggressive) {
    if (!threat) {
        return nullptr;
    }
    const auto leader = pg->GetMembership().GetLeader();
    if (!leader) {
        return nullptr;
    }
    if ((leader->GetPosition() - threat->GetPosition()).SquaredMagnitude() > 144.f) { // exe 0x5F9DCF..0x5F9DE0: fcomp [0x86C824] (144.0), bails out only when STRICTLY greater
        return nullptr;
    }
    for (auto* const m : pg->GetMembership().GetMembers()) {
        const auto SetTask = [&](const auto& t) {
            pg->GetIntelligence().SetEventResponseTask(m, t);
        };
        if (threat->IsInVehicle() && threat->m_pVehicle->IsSubAutomobile()) {
            if (!bBeAggressive) {
                if (threat->m_pVehicle->GetSpareHasslePosId() != -1) {
                    SetTask(CTaskGangHassleVehicle{
                        threat->m_pVehicle,
                        -1,
                        0,
                        0.25f,
                        0.65f
                    });
                }
            }
        } else {
            SetTask(CTaskGangHasslePed{
                threat,
                bBeAggressive ? 2 : 1, // TODO: Enum
                12'000,
                20'000
            });
        }
    }
    return nullptr;
}

// 0x5FA020
CTaskAllocator* CGroupEventHandler::ComputeHassleSexyPedResponse(CPedGroup* pg, CPed* sexyPed, CPed* originator) {
    if (!sexyPed) {
        return nullptr;
    }
    // exe 0x5FA065..0x5FA110: over the 7 follower SLOTS; the roll `(int)(rand() * (100 / 32768)) > 75` is made for EVERY slot (null ones too, before the null check)
    for (int32 i = 0; i < TOTAL_PED_GROUP_FOLLOWERS; i++) {
        if (CGeneral::GetRandomNumberInRange(0, 100) <= 75) {
            continue;
        }
        CPed* const m = pg->GetMembership().GetMember(i);
        if (!m) {
            continue;
        }
        pg->GetIntelligence().SetEventResponseTask(
            m,
            CTaskGangHasslePed{sexyPed, 0, 8'000, 12'000}
        );
    }
    return nullptr;
}

// 0x5FA820
CTaskAllocator* CGroupEventHandler::ComputeHandSignalResponse(CPedGroup* pg, CPed* signalAt, CPed* originator) {
    if (!signalAt) {
        return nullptr;
    }
    for (auto* const m : pg->GetMembership().GetMembers()) {
        if (m->IsPlayer()) {
            continue;
        }
        pg->GetIntelligence().SetEventResponseTask(
            m,
            CTaskComplexSignalAtPed{signalAt}
        );
    }
    return nullptr;
}

// Greet/DoDeal inline (exe 0x5FA5E5..0x5FA666 / 0x5FA314..0x5FA3A5): the follower slots only (the leader is NOT a candidate, `ped` itself is not skipped),
// strictly closer than 999999.0 (0x497423F0) wins
static std::pair<CPed*, float> FindClosestFollowerTo(CPedGroup* pg, CPed* ped) {
    CPed* closest{};
    float closestDistSq = 999999.f;
    for (int32 i = 0; i < TOTAL_PED_GROUP_FOLLOWERS; i++) {
        CPed* const m = pg->GetMembership().GetMember(i);
        if (!m) {
            continue;
        }
        if (const auto distSq = (ped->GetPosition() - m->GetPosition()).SquaredMagnitude(); distSq < closestDistSq) {
            closestDistSq = distSq;
            closest       = m;
        }
    }
    return { closest, closestDistSq };
}

// 0x5FA550
CTaskAllocator* CGroupEventHandler::ComputeGreetResponse(CPedGroup* pg, CPed* toGreet, CPed* originator) {
    if (!toGreet) {
        return nullptr;
    }
    if (!toGreet->GetTaskManager().Has<TASK_COMPLEX_WANDER>()) {
        return nullptr;
    }
    const auto leader = pg->GetMembership().GetLeader();
    if (!leader) {
        return nullptr;
    }
    if (leader->m_nMoveState != PEDMOVE_STILL) { // exe 0x5FA5AB..0x5FA5B4: [leader+0x534] != 1
        return nullptr;
    }
    if (toGreet->m_nPedType == PED_TYPE_PLAYER1 || toGreet->m_nPedType == PED_TYPE_PLAYER2) { // exe 0x5FA5BA..0x5FA5CB: [toGreet+0x598] is 0 or 1
        return nullptr;
    }
    const auto [closestToGreeter, closestToGreeterDistSq] = FindClosestFollowerTo(pg, toGreet);
    if (!closestToGreeter || closestToGreeterDistSq < sq(4.f) || closestToGreeterDistSq > sq(10.f)) { // exe 0x5FA670..0x5FA694: 16.0 (0x8599D0) <= d^2 <= 100.0
        return nullptr;
    }
    const auto partnerType = CGeneral::GetRandomNumberInRange(0, 6);
    pg->GetIntelligence().SetEventResponseTask(
        closestToGreeter,
        CTaskComplexPartnerGreet{
            "CompGreetResp",
            toGreet,
            true,
            0.f,
            partnerType,
            {}
        }
    );
    toGreet->GetEventGroup().Add(CEventCreatePartnerTask{
        partnerType + 1,
        closestToGreeter,
        false,
        0.f // Seems odd
    });
    for (auto* const m : pg->GetMembership().GetMembers()) {
        if (m == closestToGreeter) {
            continue;
        }
        g_ikChainMan.LookAt(
            "CompGreetResp",
            m,
            closestToGreeter,
            CGeneral::GetRandomNumberInRange(3000, 6000),
            BONE_HEAD,
            nullptr,
            true,
            0.25f,
            500,
            3,
            0
        );
    }
    return nullptr;
}

// 0x5FA290
CTaskAllocator* CGroupEventHandler::ComputeDoDealResponse(CPedGroup* pg, CPed* dealWith, CPed* originator) { // Pretty much copy-paste of `ComputeGreetResponse`
    if (!dealWith) {
        return nullptr;
    }
    if (!dealWith->GetTaskManager().Has<TASK_COMPLEX_WANDER>()) {
        return nullptr;
    }
    const auto leader = pg->GetMembership().GetLeader();
    if (!leader) {
        return nullptr;
    }
    if (leader->m_nMoveState != PEDMOVE_STILL) { // exe 0x5FA2EB..0x5FA2F4: [leader+0x534] != 1
        return nullptr;
    }
    if (dealWith->m_nPedType == PED_TYPE_PLAYER1 || dealWith->m_nPedType == PED_TYPE_PLAYER2) { // exe 0x5FA2FA..0x5FA30B
        return nullptr;
    }
    const auto [closestToGreeter, closestToGreeterDistSq] = FindClosestFollowerTo(pg, dealWith);
    if (!closestToGreeter || closestToGreeterDistSq < sq(4.f) || closestToGreeterDistSq > sq(10.f)) { // exe 0x5FA3AF..0x5FA3D3: 16 <= d^2 <= 100
        return nullptr;
    }
    // exe: NO rand() here (the port copied Greet's partnerType roll) and the event type is the constant 0 (0x5FA478 push 0)
    pg->GetIntelligence().SetEventResponseTask(
        closestToGreeter,
        CTaskComplexPartnerDeal{
            "CompDoDealResp",
            dealWith,
            true,
            0.f,
            {}
        }
    );
    dealWith->GetEventGroup().Add(CEventCreatePartnerTask{
        0,
        closestToGreeter,
        false,
        0.f
    });
    for (auto* const m : pg->GetMembership().GetMembers()) {
        if (m == closestToGreeter) {
            continue;
        }
        g_ikChainMan.LookAt(
            "CompDoDealResp", // exe 0x5FA4E6: 0x86C828
            m,
            closestToGreeter,
            CGeneral::GetRandomNumberInRange(3000, 6000),
            BONE_HEAD,
            nullptr,
            true,
            0.25f,
            500,
            3,
            0
        );
    }
    return nullptr;
}

// 0x5FA130
CTaskAllocator* CGroupEventHandler::ComputeFleePedResponse(CPedGroup* pg, CPed* threat, CPed* originator, bool bDamageOriginator) {
    if (!threat) {
        return nullptr;
    }
    const auto leader = pg->GetMembership().GetLeader();
    if (!leader) {
        return nullptr;
    }

    // exe 0x5FA18B..0x5FA1BC: the SQUARED 3D distance is compared with 64.0 (0x859A44), i.e. 8 units, not 64
    if ((threat->GetPosition() - leader->GetPosition()).SquaredMagnitude() > 64.f) {
        return nullptr;
    }
    for (auto* const m : pg->GetMembership().GetMembers()) {
        CGeneral::GetRandomNumber(); // exe 0x5FA1E0: rand() per member, result discarded
        pg->GetIntelligence().SetEventResponseTask(
            m,
            CTaskComplexSmartFleeEntity{
                threat,
                false,
                60.f,
                10'000,
                1'000,
                fEntityPosChangeThreshold
            }
        );
    }
    return nullptr;
}

// 0x5F7A00
CTaskAllocator* CGroupEventHandler::ComputeDrivebyResponse(CPedGroup* pg, CPed* threat, CPed* originator) {
    return new CTaskAllocatorKillThreatsDriveby{threat};
}

// 0x5FC200
CTaskAllocator* CGroupEventHandler::ComputeEventResponseTasks(const CEventGroupEvent& ge, CPedGroup* g) {
    const auto& p = ge.m_ped;
    const auto& e = ge.m_event;
    switch (e->GetEventType()) {
    case EVENT_DRAGGED_OUT_CAR:
        return ComputeResponseDraggedOutCar(static_cast<const CEventDraggedOutCar&>(*e), g, p);
    case EVENT_DAMAGE:
        return ComputeResponseDamage(static_cast<const CEventDamage&>(*e), g, p);
    case EVENT_SHOT_FIRED:
        return ComputeResponseShotFired(static_cast<const CEventGunShot&>(*e), g, p);
    case EVENT_SEXY_PED:
        return ComputeResponseSexyPed(static_cast<const CEventSexyPed&>(*e), g, p);
    case EVENT_GUN_AIMED_AT:
        return ComputeResponseGunAimedAt(static_cast<const CEventGunAimedAt&>(*e), g, p);
    case EVENT_ACQUAINTANCE_PED_HATE:
    case EVENT_ACQUAINTANCE_PED_DISLIKE:
        return ComputeResponsePedThreat(static_cast<const CEventAcquaintancePed&>(*e), g, p);
    case EVENT_ACQUAINTANCE_PED_LIKE:
    case EVENT_ACQUAINTANCE_PED_RESPECT:
        return ComputeResponsePedFriend(static_cast<const CEventAcquaintancePed&>(*e), g, p);
    case EVENT_VEHICLE_DAMAGE_WEAPON:
    case EVENT_VEHICLE_DAMAGE_COLLISION:
        return ComputeResponseVehicleDamage(static_cast<const CEventVehicleDamage&>(*e), g, p);
    case EVENT_LEADER_ENTERED_CAR_AS_DRIVER:
        return ComputeResponseLeaderEnteredCar(*e, g, p);
    case EVENT_LEADER_EXITED_CAR_AS_DRIVER:
        return ComputeResponseLeaderExitedCar(static_cast<const CEventLeaderExitedCarAsDriver&>(*e), g, p);
    case EVENT_LEADER_QUIT_ENTERING_CAR_AS_DRIVER:
        return ComputeResponsLeaderQuitEnteringCar(*e, g, p);
    case EVENT_PLAYER_COMMAND_TO_GROUP:
    case EVENT_PLAYER_COMMAND_TO_GROUP_GATHER:
        return ComputeResponsePlayerCommand(static_cast<const CEventPlayerCommandToGroup&>(*e), g, p);
    case EVENT_SEEN_COP:
        return ComputeResponseSeenCop(static_cast<const CEventSeenCop&>(*e), g, p);
    case EVENT_DANGER:
        return ComputeResponseDanger(static_cast<const CEventDanger&>(*e), g, p);
    case EVENT_LEADER_ENTRY_EXIT:
        return ComputeResponseLeaderEnterExit(static_cast<const CEventLeaderEntryExit&>(*e), g, p);
    case EVENT_NEW_GANG_MEMBER:
        return ComputeResponseNewGangMember(static_cast<const CEventNewGangMember&>(*e), g, p);
    case EVENT_LEAN_ON_VEHICLE:
        return ComputeLeanOnVehicleResponse(static_cast<const CEventLeanOnVehicle&>(*e), g, p);
    default:
        return nullptr;
    }
}
