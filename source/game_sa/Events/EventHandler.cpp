#include "StdInc.h"

#include "EventHandler.h"
#include "DetachedShared.h"
#if defined(RD_EVTPROBE) && defined(NOTSA_STANDALONE_RUN)
#include "standalone/Lockstep.h"
#endif
#include "InterestingEvents.h"
#include "Ragdoll/IKChainManager.h"
#include "PedStats.h"

#include "Tasks/TaskTypes/TaskComplexFacial.h"
#include "Tasks/TaskTypes/TaskComplexPolicePursuit.h"
#include "Tasks/TaskTypes/TaskSimpleUseGun.h"
#include "Tasks/TaskTypes/TaskSimpleStandStill.h"
#include "Tasks/TaskTypes/TaskSimpleOnEscalator.h"
#include "Tasks/TaskTypes/TaskComplexInAirAndLand.h"
#include "Tasks/TaskTypes/TaskComplexStuckInAir.h"
#include "Tasks/TaskTypes/TaskSimpleWaitUntilAreaCodesMatch.h"
#include "Tasks/TaskTypes/TaskComplexUseEffect.h"
#include "Tasks/TaskTypes/TaskComplexKillPedOnFoot.h"
#include "Tasks/TaskTypes/SeekEntity/TaskComplexSeekEntity.h"
#include "Tasks/TaskTypes/TaskComplexWalkRoundObject.h"
#include "Tasks/TaskTypes/TaskSimpleGoTo.h"
#include "Tasks/TaskTypes/TaskSimpleHitHead.h"
#include "Tasks/TaskTypes/TaskComplexEnterCarAsPassengerWait.h"
#include "Tasks/TaskTypes/TaskComplexWalkRoundBuildingAttempt.h"
#include "Tasks/TaskTypes/TaskComplexMoveBackAndJump.h"
#include "Tasks/TaskTypes/TaskComplexJump.h"
#include "Tasks/TaskTypes/TaskComplexGangFollower.h"
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#endif
#include "Tasks/TaskTypes/TaskSimpleClimb.h"
#include "Tasks/TaskTypes/TaskComplexLeaveCar.h"
#include "Tasks/TaskTypes/TaskComplexPartnerChat.h"
#include "Tasks/TaskTypes/TaskComplexPartnerDeal.h"
#include "Tasks/TaskTypes/TaskComplexPartnerGreet.h"
#include "Tasks/TaskTypes/TaskComplexCarDriveMission.h"
#include "Tasks/TaskTypes/TaskComplexSmartFleeEntity.h"
#include "Tasks/TaskTypes/TaskComplexInvestigateDeadPed.h"
#include "Tasks/TaskTypes/TaskSimpleDuck.h"
#include "Tasks/TaskTypes/TaskSimpleDead.h"
#include "Tasks/TaskTypes/TaskComplexGangJoinRespond.h"
#include "Tasks/TaskTypes/TaskComplexEnterCarAsDriver.h"
#include "Tasks/TaskTypes/TaskComplexEnterCarAsPassenger.h"
#include "Tasks/TaskTypes/TaskSimplePause.h"
#include "Tasks/TaskTypes/TaskSimpleAchieveHeading.h"
#include "Tasks/TaskTypes/TaskSimpleShakeFist.h"
#include "Tasks/TaskTypes/TaskComplexStealCar.h"
#include "Tasks/TaskTypes/TaskComplexDragPedFromCar.h"
#include "Tasks/TaskTypes/TaskComplexKillCriminal.h"
#include "Tasks/TaskTypes/TaskComplexDestroyCar.h"
#include "Tasks/TaskTypes/TaskComplexExtinguishFires.h"
#include "Tasks/TaskTypes/TaskComplexUseClosestFreeScriptedAttractor.h"
#include "Tasks/TaskTypes/TaskComplexUseClosestFreeScriptedAttractorRun.h"
#include "Tasks/TaskTypes/TaskComplexUseClosestFreeScriptedAttractorSprint.h"
#include "Tasks/TaskTypes/TaskSimpleCower.h"
#include "Tasks/TaskTypes/TaskSimpleHandsUp.h"
#include "Tasks/TaskTypes/TaskComplexReactToGunAimedAt.h"
#include "Tasks/TaskTypes/TaskComplexKillPedOnFootStealth.h"
#include "Tasks/TaskTypes/TaskComplexCarDriveMission.h"
#include "Tasks/TaskTypes/TaskComplexFleeEntity.h"
#include "Tasks/TaskTypes/TaskComplexFleeAnyMeans.h"
#include "Tasks/TaskTypes/TaskComplexDie.h"
#include "Tasks/TaskTypes/TaskSimpleStealthKill.h"
#include "Tasks/TaskTypes/TaskComplexFallToDeath.h"
#include "Tasks/TaskTypes/TaskSimpleFall.h"
#include "Tasks/TaskTypes/TaskSimpleGetUp.h"
#include "Tasks/TaskTypes/TaskSimpleGunControl.h"
#include "Tasks/TaskTypes/TaskSimpleChoking.h"
#include "Tasks/TaskTypes/TaskSimpleBeHit.h"
#include "Tasks/TaskTypes/TaskComplexFallAndGetUp.h"
#include "Tasks/TaskTypes/TaskComplexInWater.h"
#include "Tasks/TaskTypes/Interior/TaskInteriorUseInfo.h"
#include "Tasks/TaskTypes/TaskComplexDiveFromAttachedEntityAndGetUp.h"
#include "Tasks/TaskTypes/TaskComplexWalkRoundObject.h"
#include "Tasks/TaskTypes/TaskSimplePlayerOnFire.h"
#include "Tasks/TaskTypes/TaskComplexOnFire.h"
#include "Tasks/TaskTypes/TaskComplexPassObject.h"
#include "Tasks/TaskTypes/TaskComplexLeaveCarAndFlee.h"
#include "Tasks/TaskTypes/TaskComplexLeaveCarAndWander.h"
#include "Tasks/TaskTypes/TaskComplexProstituteSolicit.h"
#include "Tasks/TaskTypes/TaskComplexInvestigateDisturbance.h"
#include "Tasks/TaskTypes/TaskComplexSeekEntityAiming.h"
#include "Tasks/TaskTypes/TaskSimpleGangDriveBy.h"
#include "Tasks/TaskTypes/TaskComplexDriveWander.h"
#include "Tasks/TaskTypes/TaskComplexFollowLeaderInFormation.h"
#include "Tasks/TaskTypes/TaskComplexBeInGroup.h"
#include "Tasks/TaskTypes/TaskSimpleSay.h"
#include "Tasks/TaskTypes/TaskComplexHitResponse.h"
#include "Tasks/TaskTypes/TaskComplexAvoidOtherPedWhileWandering.h"
#include "Tasks/TaskTypes/TaskComplexPartnerShove.h"
#include "Tasks/TaskTypes/TaskComplexSmartFleePoint.h"
#include "Tasks/TaskTypes/TaskComplexFleePoint.h"
#include "Tasks/TaskTypes/TaskComplexWalkRoundFire.h"
#include "Tasks/TaskTypes/TaskComplexGetUpAndStandStill.h"
#include "Tasks/TaskTypes/TaskComplexWander.h"
#include "Tasks/TaskTypes/TaskGangHasslePed.h"
#include "Tasks/TaskTypes/TaskComplexSignalAtPed.h"
#include "Tasks/TaskTypes/TaskComplexArrestPed.h"
#include "Tasks/TaskTypes/TaskComplexHitPedWithCar.h"
#include "Tasks/TaskTypes/TaskComplexEvasiveStep.h"
#include "Tasks/TaskTypes/TaskComplexWalkRoundCar.h"
#include "Tasks/TaskTypes/TaskComplexRoadRage.h"
#include "Tasks/TaskTypes/TaskComplexLeaveAnyCar.h"
#include "Tasks/TaskTypes/TaskComplexScreamInCarThenLeave.h"

#include "Events/Event.h"
#include "Events/EventCarUpsideDown.h"
#include "Events/EventDamage.h"
#include "Events/EventAreaCodes.h"
#include "Events/EventAttractor.h"
#include "Events/EventBuildingCollision.h"
#include "Events/EventChatPartner.h"
#include "Events/EventCopCarBeingStolen.h"
#include "Events/EventCreatePartnerTask.h"
#include "Events/EventDanger.h"
#include "Events/EventDeadPed.h"
#include "Events/EventDeath.h"
#include "Events/EventDontJoinPlayerGroup.h"
#include "Events/EventDraggedOutCar.h"
#include "Events/EventFireNearby.h"
#include "Events/EventDamage.h"
#include "Events/EventGotKnockedOverByCar.h"
#include "Events/EventGunAimedAt.h"
#include "Events/EventHighAngerAtPlayer.h"
#include "Tasks/TaskTypes/TaskSimpleGoToPoint.h"
#include "Tasks/TaskTypes/TaskComplexFollowPointRoute.h"
#include "PedGeometryAnalyser.h"
#include "Events/EventPedCollisionWithPed.h"
#include "Events/EventPedCollisionWithPlayer.h"
#include "Events/EventLeaderExitedCarAsDriver.h"
#include "Events/EventInWater.h"
#include "Events/EventInteriorUseInfo.h"
#include "Events/EventLowAngerAtPlayer.h"
#include "Events/EventHealthLow.h"
#include "Events/EventPotentialWalkIntoObject.h"
#include "Events/EventObjectCollision.h"
#include "Events/EventPotentialWalkIntoFire.h"
#include "Events/EventOnFire.h"
#include "Events/EventPassObject.h"
#include "Events/EventAcquaintancePed.h"
#include "Events/EventSoundQuiet.h"
#include "Events/EventAcquaintancePedHateBadlyLit.h"
#include "Events/EventAcquaintancePedHate.h"
#include "Events/EventPedToChase.h"
#include "Events/EventPedToFlee.h"
#include "Events/EventPlayerCollisionWithPed.h"
#include "Events/EventPotentialWalkIntoPed.h"
#include "Events/EventHealthReallyLow.h"
#include "Events/EventRevived.h"
#include "Events/EventScriptCommand.h"
#include "Events/EventSeenCop.h"
#include "Events/EventSeenPanickedPed.h"
#include "Events/EventSexyPed.h"
#include "Events/EventSexyVehicle.h"
#include "Events/EventGunShot.h"
#include "Events/EventGunShotWhizzedBy.h"
#include "Events/EventSignalAtPed.h"
#include "Events/EventSpecial.h"
#include "Events/EventVehicleCollision.h"
#include "Events/EventVehicleDamage.h"
#include "Events/EventVehicleDied.h"
#include "Events/EventVehicleHitAndRun.h"
#include "Events/EventVehicleOnFire.h"
#include "Events/EventPotentialGetRunOver.h"
#include "Events/EventPotentialWalkIntoVehicle.h"
#include "Events/EventHitByWaterCannon.h"
#include "Events/EventPedEnteredMyVehicle.h"
#include "Events/EventVehicleToSteal.h"

constexpr auto fSafeDistance = 60.f;

//! Every exe site builds the flee-any-means task as ctor(src, true, [0xC18CEC] = 60, [0x86F674], [0x86F684], [0x86F688], [0x86F68C], [0x86F678], [0xC18CF0]);
//! the last one is the global pos-change tolerance (the ctor default 1.0 only matches while no script changes it).
static CTaskComplexFleeAnyMeans* MakeFleeAnyMeansTask(CEntity* src) {
    return new CTaskComplexFleeAnyMeans{src, true, fSafeDistance, 1'000'000, 4'000, 4'000, 20.f, 1'000, NOTSA_GLOBAL_EXPR(0xC18CF0, (float), notsa::shared::EntityPosChangeThreshold)};
}

/*****
 * Refactor idea:
 * `Compute*` functions could just return:
 * `Response::Event ComputeBuildingCollisionResponse();`
 * So `SetEventResponseTask` and `ComputeEventResponseTask` could completely be replaced
 * And we could remove the ugly lambda wrapping from all the `Compute*` functions.
 *****
namespace Response {
enum class ResponseType {
    PHYSICAL,
    EVENT,
    SECONDARY_AIM,
    SECONDARY_SAY,
    SECONDARY_PARTIAL_ANIM,
};
template<ResponseType RespType>
struct Base {
    static inline constexpr auto Type = RespType;

    CTask* task;
};
struct Physical : Base<ResponseType::PHYSICAL> {};
struct Primary: Base<ResponseType::EVENT>{};
struct SecondaryAim: Base<ResponseType::SECONDARY_AIM>{};
struct SecondarySay : Base<ResponseType::SECONDARY_SAY>{};
struct SecondaryPartialAnim : Base<ResponseType::SECONDARY_PARTIAL_ANIM>{};

template<typename... Ts>
void ProcessEventResponse( // TODO: Make this a method
    CTask*& physical,
    CTask*& event,
    CTask*& secondaryAim,
    CTask*& secondarySay,
    CTask*& secondaryPartialAnim,
    std::tuple<Ts...> responses
) {
    std::apply([]<typename T>(T r){
        using enum ResponseType;
        switch (T::Type) {
        case PHYSICAL:               physical = r;             break;
        case EVENT:                  event = r;                break;
        case SECONDARY_AIM:          secondaryAim = r;         break;
        case SECONDARY_SAY:          secondarySay = r;         break;
        case SECONDARY_PARTIAL_ANIM: secondaryPartialAnim = r; break;
        default:                     NOTSA_UNREACHABLE();
        }
    }, responses);
}

template<typename T>
void Process( // TODO: Make this a method
    CTask*& physical,
    CTask*& event,
    CTask*& secondaryAim,
    CTask*& secondarySay,
    CTask*& secondaryPartialAnim,
    T       response
) {
    return Process(
        physical
        event
        secondaryAim
        secondarySay
        secondaryPartialAnim
        std::make_tuple(response)
    );
}
};*/

void CEventHandler::InjectHooks() {
    RH_ScopedClass(CEventHandler);
    RH_ScopedCategory("Events");

    RH_ScopedInstall(Constructor, 0x4C3E80);
    RH_ScopedInstall(Destructor, 0x4C3EC0);

    RH_ScopedInstall(Flush, 0x4C3790);
    RH_ScopedInstall(FlushImmediately, 0x4C3820);
    RH_ScopedInstall(GetCurrentEventType, 0x4B8CC0);
    RH_ScopedInstall(HandleEvents, 0x4C3F10);
    RH_ScopedInstall(IsKillTaskAppropriate, 0x4BC3E0);
    RH_ScopedInstall(IsTemporaryEvent, 0x4BC370);
    // RH_ScopedInstall(RecordActiveEvent, 0x0, { .Reversed = false });
    // RH_ScopedInstall(RecordPassiveEvent, 0x0, { .Reversed = false });
    RH_ScopedInstall(RegisterKill, 0x4B9340);
    RH_ScopedInstall(SetEventResponseTask, 0x4BC600);
    RH_ScopedInstall(ComputeAreaCodesResponse, 0x4BBF50);
    RH_ScopedInstall(ComputeAttractorResponse, 0x4B9BE0);
    // RH_ScopedInstall(ComputeBuildingCollisionPassiveResponse, 0x0, { .Reversed = false });
    RH_ScopedInstall(ComputeBuildingCollisionResponse, 0x4BF2B0);
    RH_ScopedInstall(ComputeCarUpsideDownResponse, 0x4BBC30);
    RH_ScopedInstall(ComputeChatPartnerResponse, 0x4B98E0);
    RH_ScopedInstall(ComputeCopCarBeingStolenResponse, 0x4BB740);
    RH_ScopedInstall(ComputeCreatePartnerTaskResponse, 0x4BB130);
    RH_ScopedInstall(ComputeDamageResponse, 0x4C0170);
    RH_ScopedInstall(ComputeDangerResponse, 0x4BC230);
    RH_ScopedInstall(ComputeDeadPedResponse, 0x4B9470);
    RH_ScopedInstall(ComputeDeathResponse, 0x4B9400);
    RH_ScopedInstall(ComputeDontJoinGroupResponse, 0x4BC1D0);
    RH_ScopedInstall(ComputeDraggedOutCarResponse, 0x4BCC30);
    RH_ScopedInstall(ComputeFireNearbyResponse, 0x4BBFB0);
    RH_ScopedInstall(ComputeGotKnockedOverByCarResponse, 0x4C3430);
    RH_ScopedInstall(ComputeGunAimedAtResponse, 0x4C2840);
    RH_ScopedInstall(ComputeHighAngerAtPlayerResponse, 0x4BAC10);
    RH_ScopedInstall(ComputeInWaterResponse, 0x4BAF80);
    RH_ScopedInstall(ComputeInteriorUseInfoResponse, 0x4BAFE0);
    RH_ScopedInstall(ComputeKnockOffBikeResponse, 0x4B9FF0);
    RH_ScopedInstall(ComputeLowAngerAtPlayerResponse, 0x4BAAD0);
    RH_ScopedInstall(ComputeLowHealthResponse, 0x4BA990);
    RH_ScopedInstall(ComputeObjectCollisionPassiveResponse, 0x4BBB90);
    RH_ScopedInstall(ComputeObjectCollisionResponse, 0x4B92B0);
    RH_ScopedInstall(ComputeOnEscalatorResponse, 0x4BC150);
    RH_ScopedInstall(ComputeOnFireResponse, 0x4BAD50);
    RH_ScopedInstall(ComputePassObjectResponse, 0x4BB0C0);
    RH_ScopedInstall(ComputePedCollisionWithPedResponse, 0x4BDB80);
    RH_ScopedInstall(ComputePedCollisionWithPlayerResponse, 0x4BE7D0);
    RH_ScopedInstall(ComputePedEnteredVehicleResponse, 0x4C1590);
    RH_ScopedInstall(ComputePedFriendResponse, 0x4B9DD0);
    RH_ScopedInstall(ComputePedSoundQuietResponse, 0x4B9D40);
    RH_ScopedInstall(ComputePedThreatBadlyLitResponse, 0x4B9C90);
    RH_ScopedInstall(ComputePedThreatResponse, 0x4C19A0);
    RH_ScopedInstall(ComputePedToChaseResponse, 0x4C1910);
    RH_ScopedInstall(ComputePedToFleeResponse, 0x4B9B50);
    RH_ScopedInstall(ComputePersonalityResponseToDamage, 0x4BF9B0);
    RH_ScopedInstall(ComputePlayerCollisionWithPedResponse, 0x4B8CE0);
    RH_ScopedInstall(ComputePlayerWantedLevelResponse, 0x4BB280);
    RH_ScopedInstall(ComputePotentialPedCollideResponse, 0x4C2610);
    RH_ScopedInstall(ComputePotentialWalkIntoFireResponse, 0x4BBCD0);
    RH_ScopedInstall(ComputeReallyLowHealthResponse, 0x4BAA30);
    RH_ScopedInstall(ComputeReviveResponse, 0x4B97B0);
    RH_ScopedInstall(ComputeScriptCommandResponse, 0x4BA7C0);
    RH_ScopedInstall(ComputeSeenCopResponse, 0x4BC050);
    RH_ScopedInstall(ComputeSeenPanickedPedResponse, 0x4C35F0);
    RH_ScopedInstall(ComputeSexyPedResponse, 0x4B99F0);
    RH_ScopedInstall(ComputeSexyVehicleResponse, 0x4B9AA0);
    RH_ScopedInstall(ComputeShotFiredResponse, 0x4BC710);
    RH_ScopedInstall(ComputeShotFiredWhizzedByResponse, 0x4BBE30);
    RH_ScopedInstall(ComputeSignalAtPedResponse, 0x4BB050);
    RH_ScopedInstall(ComputeSpecialResponse, 0x4BB800);
    RH_ScopedInstall(ComputeVehicleCollisionResponse, 0x4BD6A0);
    RH_ScopedInstall(ComputeVehicleDamageResponse, 0x4C2FC0);
    RH_ScopedInstall(ComputeVehicleDiedResponse, 0x4BA8B0);
    // RH_ScopedInstall(ComputeVehicleHitAndRunResponse, 0x0, { .Reversed = false });
    RH_ScopedInstall(ComputeVehicleOnFireResponse, 0x4BB2E0);
    RH_ScopedInstall(ComputeVehiclePotentialCollisionResponse, 0x4C0BD0);
    RH_ScopedInstall(ComputeVehiclePotentialPassiveCollisionResponse, 0x4B96D0);
    RH_ScopedInstall(ComputeVehicleToStealResponse, 0x4B9F80);
    RH_ScopedInstall(ComputeWaterCannonResponse, 0x4BAE30);

    RH_ScopedOverloadedInstall(ComputeEventResponseTask, "0", 0x4C3870, void (CEventHandler::*)(CEvent*, CTask*));
    RH_ScopedOverloadedInstall(ComputeEventResponseTask, "Ped", 0x4C4220, CTask*(*)(const CPed&, const CEvent&));
}

// 0x4C3E80
CEventHandler::CEventHandler(CPed* ped) :
    m_Ped{ped}
{
}

// 0x4C3F10
void CEventHandler::HandleEvents() {
#if defined(RD_EVTPROBE) && defined(NOTSA_STANDALONE_RUN) // RD-AB-12: counterpart of the RD_BPEVT probe in tools/standalone/replay_diff/rd_orig.c (BP at 0x4C3F10); inert without the define
    {
        auto& eg = m_Ped->GetEventGroup();
        const auto tp = [](CEvent* e) { return e ? (int)e->GetEventType() : -1; };
        auto* const hv = reinterpret_cast<CEvent**>(&m_History); // {aborted, nontemp, temp, stored}
        if (eg.GetNumEventsInQueue() || hv[1] || hv[2] || hv[3]) {
            char b[900]; int n = 0;
            n += snprintf(b + n, sizeof(b) - n, "E %d hist=%d,%d,%d n=%u ev=", GetPedPool()->GetIndex(m_Ped), tp(hv[1]), tp(hv[2]), tp(hv[3]), (unsigned)eg.GetNumEventsInQueue());
            for (auto* e : eg.GetEvents()) { if (e) n += snprintf(b + n, sizeof(b) - n, "%d:%d:%u:%d,", (int)e->GetEventType(), (int)e->GetEventPriority(), (unsigned)e->m_bValid, (int)e->m_nTimeActive); else n += snprintf(b + n, sizeof(b) - n, "0,"); }
            n += snprintf(b + n, sizeof(b) - n, " pri=");
            for (auto pi = 0; pi < 5; pi++) { auto* t = m_Ped->GetIntelligence()->m_TaskMgr.m_aPrimaryTasks[pi]; n += snprintf(b + n, sizeof(b) - n, "%s%d", pi ? "," : "", t ? (int)t->GetTaskType() : -1); }
            notsa::lockstep::Note(b);
        }
    }
#endif
#ifdef NOTSA_STATEHASH
    const bool ev81 = notsa::rr::Ev81Want(m_Ped); // BOOTLOG81 (log only, pure reads)
    struct Fl165He { // BOOTLOG165 (log only, pure reads): enter / exit rows for the watched ped
        CEventHandler* h;
        void Row(bool exit) const { const CEvent* cur = h->m_History.GetCurrentEvent(); notsa::rr::BootLog165HE(exit, h->m_Ped, cur ? (int)cur->GetEventType() : -1, (int)h->m_Ped->GetEventGroup().GetNumEventsInQueue()); }
        Fl165He(CEventHandler* hh) : h(hh) { Row(false); }
        ~Fl165He() { Row(true); }
    } fl165he{ this };
    struct Pe175He { CEventHandler* h; Pe175He(CEventHandler* hh) : h(hh) { if (notsa::rr::BootLog175On(h->m_Ped)) notsa::rr::BootLog175Queue("he.enter", h->m_Ped, h->m_History.GetCurrentEvent(), nullptr); } ~Pe175He() { if (notsa::rr::BootLog175On(h->m_Ped)) notsa::rr::BootLog175Queue("he.exit", h->m_Ped, h->m_History.GetCurrentEvent(), nullptr); } } pe175he{ this }; // BOOTLOG175 (log only)
    if (ev81) {
        auto& eg = m_Ped->GetEventGroup();
        const CEvent* cur = m_History.GetCurrentEvent();
        if (eg.GetNumEventsInQueue() || cur) {
            char q[600]; int n = 0; q[0] = 0;
            for (auto* e : eg.GetEvents()) { if (e && n < (int)sizeof(q) - 40) n += snprintf(q + n, sizeof(q) - n, "%s%d:%d:%u:%s", n ? "," : "", (int)e->GetEventType(), (int)e->GetEventPriority(), (unsigned)e->m_bValid, notsa::rr::Pcm74Ent(e->GetSourceEntity())); }
            // (no GetHighestPriorityEvent here: it calls AffectsPed; the P row prints the one the function picks)
            notsa::rr::BootLog81(m_Ped, "H", "n=%u q=%s cur=%d curSrc=%s", (unsigned)eg.GetNumEventsInQueue(), n ? q : "-", cur ? (int)cur->GetEventType() : -1, notsa::rr::Pcm74Ent(cur ? cur->GetSourceEntity() : nullptr));
        }
    }
#endif
    m_History.TickStoredEvent(m_Ped);

    const auto lastAbortedTask  = m_History.GetAbortedTask();

    const auto pedTM                   = &m_Ped->GetTaskManager();
    const auto primaryTask             = m_Ped->GetIntelligence()->GetActivePrimaryTask();
    const auto tempEventRespTask       = pedTM->GetTemporaryEventResponseTask();
    const auto presistentEventRespTask = pedTM->GetPresistentEventResponseTask();

    const auto pedEG                     = &m_Ped->GetEventGroup();
    const auto pedEGHighestPriorityEvent = pedEG->GetHighestPriorityEvent();

    pedEG->TickEvents();

    if (lastAbortedTask) { // 0x4C3F98: the exe skips this when there is no aborted task (port tested the opposite)
        m_History.RecordAbortedTask(primaryTask && lastAbortedTask == primaryTask ? primaryTask : nullptr);
    }

    if (!tempEventRespTask) {
        if (!presistentEventRespTask) {
            m_History.RecordAbortedTask(nullptr);
        }
        m_History.ClearTempEvent();
    }

    if (!presistentEventRespTask) {
        m_History.ClearNonTempEvent();
    }

    // 0x4C3F86: the exe keeps the event picked BEFORE TickEvents (edi) for the whole function
    if (const auto priorityEvent = pedEGHighestPriorityEvent) {
        if (priorityEvent->GetEventType() == EVENT_DAMAGE) { // 0x4C4004
            m_Ped->SetIsStatic(false);
        }

        // 0x4C4015: only when the current event cannot be interrupted by the same event (vfunc 0x3c)
        if (const auto currEvent = m_History.GetCurrentEvent(); currEvent && !currEvent->CanBeInterruptedBySameEvent()) {
            if (currEvent->GetEventType() == pedEGHighestPriorityEvent->GetEventType()) {
#ifdef NOTSA_STATEHASH
                if (ev81) notsa::rr::BootLog81(m_Ped, "S", "ev=%d src=%s", (int)priorityEvent->GetEventType(), notsa::rr::Pcm74Ent(priorityEvent->GetSourceEntity())); // BOOTLOG81
#endif
                pedEG->Remove(pedEGHighestPriorityEvent);
                pedEG->RemoveInvalidEvents(false);
                pedEG->Reorganise();
                if (!primaryTask) {
                    m_History.RecordAbortedTask(nullptr);
                    m_History.ClearAllEvents();
                }
                return;
            }
        }

        const bool takesPriority81 = m_History.TakesPriorityOverCurrentEvent(*priorityEvent); // 0x4C40DE (same single call; named for BOOTLOG81)
#ifdef NOTSA_STATEHASH
        if (notsa::rr::BootLog175On(m_Ped)) { const auto* cur175 = m_History.GetCurrentEvent(); notsa::rr::BootLog175Row("he.winner", m_Ped, priorityEvent, false, " takesPriority=%d cur=%d curPri=%d curSrc=%s hasCur=%d", takesPriority81 ? 1 : 0, cur175 ? (int)cur175->GetEventType() : -1, cur175 ? (int)cur175->GetEventPriority() : -1, notsa::rr::Pcm74Ent(cur175 ? cur175->GetSourceEntity() : nullptr), cur175 ? 1 : 0); } // BOOTLOG175 (log only)
#endif
#ifdef NOTSA_STATEHASH
        if (ev81) notsa::rr::BootLog81(m_Ped, "P", "ev=%d pri=%d src=%s takesPriority=%d", (int)priorityEvent->GetEventType(), (int)priorityEvent->GetEventPriority(), notsa::rr::Pcm74Ent(priorityEvent->GetSourceEntity()), takesPriority81 ? 1 : 0); // BOOTLOG81
#endif
        if (takesPriority81) { // 0x4C40DE
            const auto activeTask = pedTM->GetActiveTask();

            const auto hasStoppedTimers = [&]{
                if (!activeTask || activeTask->MakeAbortable(m_Ped, ABORT_PRIORITY_URGENT, priorityEvent)) {
                    pedTM->StopTimers(priorityEvent);
                    return true;
                }
                return false;
            }();

            if (primaryTask) {
                if (!hasStoppedTimers) { // 0x4C41A9
#ifdef NOTSA_STATEHASH
                    if (ev81) notsa::rr::BootLog81(m_Ped, "U", "ev=%d activeTask=%d primary=%d", (int)priorityEvent->GetEventType(), activeTask ? (int)activeTask->GetTaskType() : -1, (int)primaryTask->GetTaskType()); // BOOTLOG81
#endif
                    priorityEvent->UnTick();
                    activeTask->MakeAbortable(m_Ped, ABORT_PRIORITY_LEISURE, priorityEvent);
                    m_History.RecordAbortedTask(primaryTask); // 0x4C41FD: [esp+0x14] = the active primary task (port stored the leaf active task)
                    pedEG->RemoveInvalidEvents(false);
                    pedEG->Reorganise();
                    return;
                }
                m_History.RecordAbortedTask(nullptr);
            } else if (lastAbortedTask) { // 0x4C4176
                m_History.RecordAbortedTask(nullptr);
            } else if (!hasStoppedTimers) {
#ifdef NOTSA_STATEHASH
                if (ev81) notsa::rr::BootLog81(m_Ped, "U", "ev=%d activeTask=%d primary=-1", (int)priorityEvent->GetEventType(), activeTask ? (int)activeTask->GetTaskType() : -1); // BOOTLOG81
#endif
                priorityEvent->UnTick();
                pedEG->RemoveInvalidEvents(false);
                pedEG->Reorganise();
                return;
            }

            ComputeEventResponseTask(priorityEvent, lastAbortedTask);
#ifdef NOTSA_STATEHASH
            if (notsa::rr::BootLog175On(m_Ped)) { const auto tt175 = [](const CTask* t) { return t ? (int)t->GetTaskType() : -1; }; notsa::rr::BootLog175Row("he.computed", m_Ped, priorityEvent, false, " resp=%d phys=%d attack=%d say=%d partial=%d temp=%d", tt175(m_EventResponseTask), tt175(m_PhysicalResponseTask), tt175(m_AttackTask), tt175(m_SayTask), tt175(m_PartialAnimTask), IsTemporaryEvent(*priorityEvent) ? 1 : 0); } // BOOTLOG175 (log only)
#endif
            if (m_EventResponseTask) {
                m_History.RecordCurrentEvent(m_Ped, *priorityEvent);
            }
            SetEventResponseTask(*priorityEvent);
            pedEG->Remove(priorityEvent);
        }

        pedEG->RemoveInvalidEvents(false);
        pedEG->Reorganise();
    } else if (!primaryTask) {
        m_History.RecordAbortedTask(nullptr);
        m_History.ClearAllEvents();
    }
}

void CEventHandler::RecordActiveEvent(const CEvent& event) {
    assert(false);
}

void CEventHandler::RecordPassiveEvent(const CEvent& event) {
    assert(false);
}

// 0x4B9340
void CEventHandler::RegisterKill(const CPed* ped, const CEntity* inflictedBy, eWeaponType weaponUsed, bool wasHeadShot) {
    if (!ped) {
        return;
    }
    if (inflictedBy && inflictedBy->GetIsTypePed() && inflictedBy->AsPed()->IsPlayer() && inflictedBy != ped) {
        const auto pi = &FindPlayerInfo();
        pi->m_nHavocCaused += 10;
        pi->m_fCurrentChaseValue += 5.f;
        CDarkel::RegisterKillByPlayer(*ped, weaponUsed, wasHeadShot, inflictedBy->AsPed()->m_nPedType);
        CPedGroups::RegisterKillByPlayer();
    } else if (inflictedBy && inflictedBy->GetIsTypeVehicle() && inflictedBy == FindPlayerVehicle()) {
        CStats::IncrementStat(STAT_PEOPLE_YOUVE_WASTED);
    } else {
        CDarkel::RegisterKillNotByPlayer(ped);
    }
}

// 0x4BC600
void CEventHandler::SetEventResponseTask(const CEvent& event) {
#ifdef NOTSA_STATEHASH
    if (notsa::rr::Ev81Want(m_Ped)) { // BOOTLOG81 (log only, pure reads)
        const auto tt = [](const CTask* t) { return t ? (int)t->GetTaskType() : -1; };
        notsa::rr::BootLog81(m_Ped, "T", "ev=%d src=%s temp=%d resp=%d phys=%d attack=%d say=%d partial=%d", (int)event.GetEventType(), notsa::rr::Pcm74Ent(event.GetSourceEntity()), IsTemporaryEvent(event) ? 1 : 0,
                             tt(m_EventResponseTask), tt(m_PhysicalResponseTask), tt(m_AttackTask), tt(m_SayTask), tt(m_PartialAnimTask));
    }
#endif
#ifdef NOTSA_STATEHASH
    if (notsa::rr::BootLog175On(m_Ped)) { const auto tt175 = [](const CTask* t) { return t ? (int)t->GetTaskType() : -1; }; notsa::rr::BootLog175Row("setResponse", m_Ped, &event, true, " resp=%d phys=%d attack=%d say=%d partial=%d temp=%d slot=%s", tt175(m_EventResponseTask), tt175(m_PhysicalResponseTask), tt175(m_AttackTask), tt175(m_SayTask), tt175(m_PartialAnimTask), IsTemporaryEvent(event) ? 1 : 0, m_EventResponseTask ? (IsTemporaryEvent(event) ? "P1-temp" : "P2-nontemp") : "-"); } // BOOTLOG175 (log only)
#endif
    const auto i  = m_Ped->GetIntelligence();
    const auto tm = &i->GetTaskManager();

    if (m_PhysicalResponseTask) {
        i->AddTaskPhysResponse(m_PhysicalResponseTask, true);
    }

    if (m_EventResponseTask) {
        if (IsTemporaryEvent(event)) {
            i->AddTaskEventResponseTemp(m_EventResponseTask, false);
        } else {
            i->AddTaskEventResponseTemp(nullptr, 0);
            i->AddTaskEventResponseNonTemp(m_EventResponseTask, false);
        }
    }

    if (m_AttackTask) {
        if (const auto tAttack = tm->GetTaskSecondary(TASK_SECONDARY_ATTACK)) {
            tAttack->MakeAbortable(m_Ped);
        }
        tm->SetTaskSecondary(m_AttackTask, TASK_SECONDARY_ATTACK);
    }

    if (m_SayTask) {
        tm->SetTaskSecondary(m_SayTask, TASK_SECONDARY_SAY);
    }

    if (m_PartialAnimTask) {
        tm->SetTaskSecondary(m_PartialAnimTask, TASK_SECONDARY_PARTIAL_ANIM);
    }

    if (event.HasEditableResponse()) {
        const auto eResponse = &static_cast<const CEventEditableResponse&>(event);
        if (const auto tfacial = tm->GetTaskSecondaryFacial()) {
            if (eResponse->GetFacialExpressionType() != eFacialExpression::NONE) {
                tfacial->SetRequest(eResponse->GetFacialExpressionType(), 10'000, eFacialExpression::NONE, 0); // exe 0x4BC6F1 passes durationB = 0
            }
        }
    }
}

// @addr unk
// NOTE/BUG: Weird, no `delete`s?
void CEventHandler::ResetResponse() {
    m_PhysicalResponseTask = nullptr;
    m_EventResponseTask    = nullptr;
    m_AttackTask           = nullptr;
    m_SayTask              = nullptr;
    m_PartialAnimTask      = nullptr;
}

// 0x4C3790
void CEventHandler::Flush() {
    delete m_PhysicalResponseTask;
    m_PhysicalResponseTask = nullptr;

    delete m_EventResponseTask;
    m_EventResponseTask = nullptr;

    delete m_AttackTask;
    m_AttackTask = nullptr;

    delete m_SayTask;
    m_SayTask = nullptr;

    delete m_PartialAnimTask;
    m_PartialAnimTask = nullptr;

    m_History.Flush();
}

// 0x4C3820
void CEventHandler::FlushImmediately() {
    m_History.Flush();
}

// 0x4B8CC0
eEventType CEventHandler::GetCurrentEventType() const {
    if (const auto e = m_History.GetCurrentEvent()) {
        return e->GetEventType();
    }
    return EVENT_NONE;
}

// 0x4BC370
bool CEventHandler::IsTemporaryEvent(const CEvent& event) {
    auto eventType = event.GetEventType();
    switch (eventType) {
    case EVENT_VEHICLE_COLLISION:
    case EVENT_PED_COLLISION_WITH_PED:
    case EVENT_PED_COLLISION_WITH_PLAYER:
    case EVENT_PLAYER_COLLISION_WITH_PED:
    case EVENT_OBJECT_COLLISION:
    case EVENT_BUILDING_COLLISION:
    case EVENT_IN_AIR:
    case EVENT_POTENTIAL_WALK_INTO_VEHICLE:
    case EVENT_POTENTIAL_WALK_INTO_BUILDING:
    case EVENT_POTENTIAL_WALK_INTO_OBJECT:
    case EVENT_POTENTIAL_WALK_INTO_PED:
    case EVENT_POTENTIAL_WALK_INTO_FIRE:
    case EVENT_AREA_CODES:
    case EVENT_STUCK_IN_AIR:
    case EVENT_POTENTIAL_GET_RUN_OVER:
    case EVENT_ON_ESCALATOR:
    case EVENT_FIRE_NEARBY:
        return true;
    default:
        return false;
    }
}

// 0x4BC3E0
bool CEventHandler::IsKillTaskAppropriate(CPed* ped1, CPed* ped2, const CEvent& event) {
    if (ped1->IsCreatedByMission()) {
        return true;
    }
    if (!ped1->GetActiveWeapon().IsTypeMelee() || ped2->GetActiveWeapon().IsTypeMelee()) {
        return true;
    }
    return false;
}

// 0x4BBF50
void CEventHandler::ComputeAreaCodesResponse(CEventAreaCodes* e, CTask* tactive, CTask* tsimplest) {
    if (!e->m_ped) {
        return;
    }
    m_EventResponseTask = new CTaskSimpleWaitUntilAreaCodesMatch{e->m_ped};
}

// 0x4B9BE0
void CEventHandler::ComputeAttractorResponse(CEventAttractor* e, CTask* tactive, CTask* tsimplest) {
    if (e->GetEventType() == EVENT_ATTRACTOR && !e->m_entity) {
        return;
    }
    if (e->m_TaskId == TASK_NONE) {
        m_EventResponseTask = nullptr;
    } else if (e->m_TaskId == TASK_COMPLEX_USE_EFFECT) {
        if (GetPedAttractorManager()->HasEmptySlot(e->m_2dEffect, e->m_entity)) { // inverted
            m_EventResponseTask = new CTaskComplexUseEffect{e->m_2dEffect, e->m_entity};
        }
    }
}

// 0x0
// EVENT_POTENTIAL_WALK_INTO_BUILDING
// ANDROID IDB 0x3025F8 (1.0)
void CEventHandler::ComputeBuildingCollisionPassiveResponse(CEvent* e, CTask* tactive, CTask* tsimplest) {
    // NOP
}

// 0x4BF2B0
void CEventHandler::ComputeBuildingCollisionResponse(CEventBuildingCollision* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = [&]() -> CTask* {
        if (!tactive || !e->m_building || e->m_moveState == PEDMOVE_STILL) {
            return nullptr;
        }

        const auto tm = &m_Ped->GetTaskManager();

        const auto tKillPedOnFoot    = tm->Find<CTaskComplexKillPedOnFoot>(false);
        const auto tSeekEntity       = tm->Find<CTaskComplexSeekEntity<>>(false); // Hackery, because we don't know what `T_PosCalc` actually is...
        const auto tEnterCarPsgrWait = tm->Find<CTaskComplexEnterCarAsPassengerWait>(false);
        const auto tGoToPoint        = CTask::IsGoToTask(tsimplest)
            ? static_cast<CTaskSimpleGoTo*>(tsimplest)
            : nullptr;

        const auto isHeadOnCollision = e->IsHeadOnCollision(m_Ped) ;

        if (e->CanTreatBuildingAsObject(e->m_building)) { // 0x4BF36E
            if (tGoToPoint) {
                return new CTaskComplexWalkRoundObject{
                    e->m_moveState,
                    tGoToPoint->m_vecTargetPoint,
                    e->m_building
                };
            }
            return nullptr;
        }

        // 0x4BF3C3: the exe draws this coin flip ((rand(0, 0x400) & 0xF) == 0xF) right here, once, before anything else is tested
        const bool randHit = (CGeneral::GetRandomNumberInRange(0, 0x400) & 0xF) == 0xF;

        if (m_Ped->bIsStanding && e->m_impactNormal.z > 0.707f) { // 0x4BF3FE: exe constant 0.707 (0x86C8F4), not cos 45
            return nullptr;
        }

        if (!tGoToPoint && (!tKillPedOnFoot || !tKillPedOnFoot->m_target)) { // 0x4BF41E
            // 0x4BF423: only ever a head hit, otherwise no response (the port went on to the walk-round code below)
            if (isHeadOnCollision && !CPedGeometryAnalyser::CanPedJumpObstacle(*m_Ped, *e->m_building, e->m_impactNormal, e->m_impactPos) && e->m_moveState > eMoveState::PEDMOVE_WALK) {
                return new CTaskSimpleHitHead{};
            }
            return nullptr;
        }

        if (isHeadOnCollision) { // 0x4BF4D1
            if (!tSeekEntity && !tKillPedOnFoot && !tEnterCarPsgrWait && !randHit) {
                return new CTaskComplexWalkRoundBuildingAttempt{
                    (eMoveState)e->m_moveState,
                    tGoToPoint->m_vecTargetPoint,
                    e->m_impactPos,
                    e->m_impactNormal,
                    isHeadOnCollision
                };
            }

            if (CPedGeometryAnalyser::CanPedJumpObstacle(*m_Ped, *e->m_building, e->m_impactNormal, e->m_impactPos)) { // 0x4BF540
                if (e->m_moveState > eMoveState::PEDMOVE_WALK) {
                    return new CTaskComplexMoveBackAndJump{};
                }
                return new CTaskComplexJump{};
            }

            if (tKillPedOnFoot) { // 0x4BF5C2
                if (!tKillPedOnFoot->m_target) {
                    return nullptr;
                }
                if (CPedGeometryAnalyser::CanPedTargetPed(*m_Ped, *tKillPedOnFoot->m_target, true)) {
                    return nullptr;
                }
                return new CTaskComplexWalkRoundBuildingAttempt{
                    (eMoveState)e->m_moveState,
                    tKillPedOnFoot->m_target,
                    {},
                    e->m_impactPos,
                    e->m_impactNormal,
                    isHeadOnCollision
                };
            }

            CEntity* targetEntity{};
            if (tSeekEntity) { // 0x4BF660
                targetEntity = tSeekEntity->GetEntityToSeek();
            } else if (!tEnterCarPsgrWait) { // 0x4BF664
                return new CTaskComplexWalkRoundBuildingAttempt{
                    (eMoveState)e->m_moveState,
                    tGoToPoint->m_vecTargetPoint, // For this code path to be reachable the code at 0x4BF47F can't be reachable, thus we use `tGoToPoint->m_vecTargetPoint`
                    e->m_impactPos,
                    e->m_impactNormal,
                    isHeadOnCollision
                };
            } else if (const auto car = tEnterCarPsgrWait->GetCar()) {
                targetEntity = car->m_pDriver;
            } else {
                return nullptr;
            }

            if (!targetEntity) { // 0x4BF6A6
                return nullptr;
            }

            if (CTaskComplexGangFollower::ms_bUseClimbing) { // 0x4BF6B3
                if (CPedGroups::IsInPlayersGroup(m_Ped)) {
                    CVector      climbPos;
                    float        climbGrabHeading;
                    eSurfaceType climbSurfaceType;
                    if (const auto entityToClimb = CTaskSimpleClimb::TestForClimb(m_Ped, climbPos, climbGrabHeading, climbSurfaceType, true)) {
                        return new CTaskSimpleClimb{
                            entityToClimb,
                            climbPos,
                            climbGrabHeading,
                            climbSurfaceType,
                            climbPos.z - m_Ped->GetPosition().z < CTaskSimpleClimb::ms_fMinForStretchGrab ? CLIMB_PULLUP : CLIMB_GRAB,
                            true
                        };
                    }
                }
            }

            if (targetEntity->GetIsTypePed()) {
                if (!g_ikChainMan.IsLooking(m_Ped)) { // 0x4BF77F
                    g_ikChainMan.LookAt(
                        "CompBldgCollResp",
                        m_Ped,
                        targetEntity,
                        3'000,
                        BONE_HEAD,
                        nullptr,
                        true,
                        0.25f,
                        500,
                        3,
                        false
                    );
                }
                /* nop GetTaskSecondary */
            }

            return new CTaskComplexWalkRoundBuildingAttempt{ // 0x4BF814
                (eMoveState)e->m_moveState,
                targetEntity,
                {},
                e->m_impactPos,
                e->m_impactNormal,
                isHeadOnCollision
            };
        } else {
            const auto DoWalkAroundBuldingTask = [&](CEntity* aroundEntity) {
                if (aroundEntity) {
                    return new CTaskComplexWalkRoundBuildingAttempt{
                        (eMoveState)e->m_moveState,
                        aroundEntity,
                        {},
                        e->m_impactPos,
                        e->m_impactNormal,
                        false
                    }; 
                }
                return new CTaskComplexWalkRoundBuildingAttempt{
                    (eMoveState)e->m_moveState,
                    tGoToPoint->m_vecTargetPoint, // For this code path to be reachable the code at 0x4BF47F can't be reachable, thus we use `tGoToPoint->m_vecTargetPoint`
                    e->m_impactPos,
                    e->m_impactNormal,
                    false
                };
            };
            if (tKillPedOnFoot) { // 0x004BF825
                return DoWalkAroundBuldingTask(tKillPedOnFoot->m_target);
            } else if (tSeekEntity) { // 0x4BF8C3
                return DoWalkAroundBuldingTask(tSeekEntity->GetEntityToSeek());
            }
            return DoWalkAroundBuldingTask(nullptr); // 0x4BF963: neither task: walk round towards the go-to point
        }
    }();
}

// 0x4BBC30
void CEventHandler::ComputeCarUpsideDownResponse(CEventCarUpsideDown* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = [&]() -> CTask* {
        if (!m_Ped->IsInVehicle() || m_Ped->m_pVehicle != e->m_vehicle) {
            return nullptr;
        }
        return new CTaskComplexLeaveCar{
            e->m_vehicle,
            0,
            CGeneral::GetRandomNumberInRange(100, 400),
            true,
            false
        };
    }();
}

// 0x4B98E0
void CEventHandler::ComputeChatPartnerResponse(CEventChatPartner* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = [&]() -> CTask* {
        if (!e->m_partner || m_Ped->GetTaskManager().Has<CTaskComplexPartnerChat>(false)) {
            return nullptr;
        }
        (void)CGeneral::GetRandomNumberInRange(3, 7); // exe 0x4B9934..0x4B993D: GetRandomNumberInRange(3, 7) whose result is discarded (never reaches the task ctor) but the draw advances the RNG
        return new CTaskComplexPartnerChat{
            "EventChatPartnerResponse",
            e->m_partner,
            e->m_leadSpeaker,
            0.5f,
            4,
            true,
            false,
            {}
        };
    }();
}

// 0x4BB740
void CEventHandler::ComputeCopCarBeingStolenResponse(CEventCopCarBeingStolen* e, CTask* tactive, CTask* tsimplest) {
    if (!e->m_hijacker || !e->m_vehicle || m_Ped->GetVehicleIfInOne() != e->m_vehicle) {
        return; // 0x4BB7DE: the response task is not touched
    }
    m_EventResponseTask = new CTaskComplexLeaveCar{ e->m_vehicle, 0, 0, true, false };
    if (e->m_hijacker->IsPlayer()) {
        // 0x4BB7C5: the wanted level of the HIJACKER's own player data (the port used FindPlayerWanted(), the wanted level of the player in focus)
        e->m_hijacker->GetPlayerWanted()->SetWantedLevelNoDrop(eWantedLevel::WANTED_LEVEL_1);
    }
}

// 0x4BB130
void CEventHandler::ComputeCreatePartnerTaskResponse(CEventCreatePartnerTask* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = [&]() -> CTask* {
        if (!e->m_partner) {
            return nullptr;
        }
        switch (e->m_partnerType) {
        case 0:
            return new CTaskComplexPartnerDeal{
                "CompPartnerTaskResp",
                e->m_partner,
                e->m_isLeadSpeaker,
                e->m_meetDist,
                {}
            };
        case 1:
        case 2:
        case 3:
        case 4:
        case 5:
        case 6: 
            return new CTaskComplexPartnerGreet{
                "CompPartnerTaskResp",
                e->m_partner,
                e->m_isLeadSpeaker,
                e->m_meetDist,
                e->m_partnerType - 1,
                {}
            };
        default:
            return nullptr;
        }
    }();
}

// 0x4C0170
void CEventHandler::ComputeDamageResponse(CEventDamage* e, CTask* tactive, CTask* tsimplest, CTask* abortedTaskEventResponse) {
    UNUSED(abortedTaskEventResponse);

    if (!m_Ped->IsAlive()) { // 0x4C018D: a dead / dying ped gets no response at all
        return;
    }

    m_EventResponseTask = [&]() -> CTask* {
        // `rawSource`: the `!m_bAddToEventGroup` copy of this code (0x4C01BA-0x4C0256) reads the field m_pSourceEntity (ebx = [e+0x14], 0x4C0236);
        // only the copy at 0x4C062D-0x4C06D2 calls the virtual GetSourceEntity (0x4C069D / 0x4C06A1: a vehicle source gives its driver)
        const auto DoComputeDamageAndResponseForPersonality = [&](bool rawSource = false) {
            const auto ce = m_History.GetCurrentEvent();
            if (!ce || ce->GetEventType() != EVENT_DAMAGE || !e->IsSameEventForAI(static_cast<CEventDamage&>(*ce))) {
                if (!m_Ped->GetTaskManager().Has<TASK_COMPLEX_REACT_TO_ATTACK>() && !m_Ped->IsPlayer()) {
                    if (const auto esrc = rawSource ? e->m_pSourceEntity : e->GetSourceEntity()) {
                        if (esrc->GetIsTypePed()) {
                            ComputePersonalityResponseToDamage(e, esrc->AsPed());
                        }
                    }
                }
            }
            return m_EventResponseTask;
        };

        if (!e->m_bAddToEventGroup) {
            // NOTE: this copy really reads `e->m_pSourceEntity` (0x4C01A6 / 0x4C0236), it is not a mistake: it ignores the driver of a vehicle source
            return DoComputeDamageAndResponseForPersonality(true);
        }

        e->ProcessDamage(m_Ped);

        switch (e->m_weaponType) {
        case WEAPON_RAMMEDBYCAR:
        case WEAPON_RUNOVERBYCAR:
            g_InterestingEvents.Add(CInterestingEvents::INTERESTING_EVENT_15, m_Ped);
        }

        if (const auto v = m_Ped->GetVehicleIfInOne()) {
            if (v->IsBike() || v->IsSubQuad()) {
                if (!e->m_bFallDown && !e->HasKilledPed()) {
                    // 0x4C0236: jumps straight to the personality call (no FindActiveTask / IsPlayer gates), only a non-null ped source is required
                    if (e->m_pSourceEntity && e->m_pSourceEntity->GetIsTypePed()) {
                        ComputePersonalityResponseToDamage(e, e->m_pSourceEntity->AsPed());
                    }
                } else {
                    ComputeKnockOffBikeResponse(e, tactive, tsimplest); // 0x4C02DE
                }
                return m_EventResponseTask;
            }
        }

        if (e->HasKilledPed() || m_Ped->m_fHealth < 1.f || (m_Ped->bInVehicle && e->m_bFallDown)) { // 0x4C0315
            if (const auto v = m_Ped->GetVehicleIfInOne()) {
                if (v->IsBike() || v->IsSubQuad()) { // 0x4C07E5
                    ComputeKnockOffBikeResponse(e, tactive, tsimplest);
                    return m_EventResponseTask;
                }
            }

            // TODO(Pirulax):
            // Eventually remove these lambdas.
            // I'm pretty sure this code can be linearized, but first I want to make sure it actually works :D
            const auto DoDie = [&](bool bFallingToDeath = false, eDirection fallToDeathDir = eDirection::FORWARD, bool bFallToDeathOverRailing = false) { // 0x4C0AA2
                const auto isBeingKilledByStealth = tactive && tactive->GetTaskType() == TASK_SIMPLE_STEALTH_KILL && !static_cast<CTaskSimpleStealthKill*>(tactive)->m_bKeepTargetAlive;

                // 0x4C0ACA: the exe allocates and builds the die task BEFORE the interesting event / physical response release / RegisterKill
                const auto tDie = new CTaskComplexDie{
                    e->m_weaponType,
                    e->m_nAnimGroup,
                    e->m_nAnimID,
                    e->m_fAnimBlend,
                    e->m_fAnimSpeed,
                    isBeingKilledByStealth,
                    bFallingToDeath,
                    fallToDeathDir,
                    bFallToDeathOverRailing
                };

                g_InterestingEvents.Add(CInterestingEvents::INTERESTING_EVENT_28, m_Ped);
                if (const auto tPhyResp = m_Ped->GetTaskManager().GetTaskPrimary(TASK_PRIMARY_PHYSICAL_RESPONSE)) {
                    if (tPhyResp->GetTaskType() != TASK_SIMPLE_CHOKING || !notsa::contains({ WEAPON_SPRAYCAN, WEAPON_EXTINGUISHER, WEAPON_TEARGAS }, e->m_weaponType)) {
                        m_Ped->GetIntelligence()->AddTaskPhysResponse(nullptr); // NB: This might delete `tactive` or `tsimplest`!
                    }
                }

                if (e->m_pSourceEntity) {
                    RegisterKill(m_Ped, e->m_pSourceEntity, e->m_weaponType, e->WasHeadShot());
                }

                return tDie;
            };

            const auto DoDieMaybeFall = [&]{ // 0x4C0A1C
                if (notsa::contains({ ANIM_ID_NO_ANIMATION_SET, ANIM_ID_DOOR_LHINGE_O }, e->m_nAnimID)) {
                    e->ComputeDeathAnim(m_Ped, false);
                }
                if (!m_Ped->IsPlayer() && e->m_pSourceEntity) {
                    if (notsa::contains({
                        WEAPON_PISTOL,
                        WEAPON_PISTOL_SILENCED,
                        WEAPON_DESERT_EAGLE,
                        WEAPON_SHOTGUN,
                        WEAPON_SAWNOFF_SHOTGUN,
                        WEAPON_SPAS12_SHOTGUN,
                        WEAPON_MICRO_UZI,
                        WEAPON_MP5,
                        WEAPON_AK47,
                        WEAPON_M4,
                        WEAPON_TEC9,
                        WEAPON_COUNTRYRIFLE,
                        WEAPON_MINIGUN
                    }, e->m_weaponType)) {
                        // 0x4C0A77: the source is the player OR a mission ped
                        if (e->m_pSourceEntity->GetIsTypePed() && (e->m_pSourceEntity->AsPed()->IsPlayer() || e->m_pSourceEntity->AsPed()->IsCreatedByMission())) {
                            int32 fallToDeathDir{};          // exe locals start at 0 (0x4C0268)
                            bool  bFallToDeathOverRailing{};
                            bool  bFallToDeath = CTaskComplexFallToDeath::CalcFall(m_Ped, fallToDeathDir, bFallToDeathOverRailing);
                            return DoDie(bFallToDeath, (eDirection)(fallToDeathDir), bFallToDeathOverRailing);
                        }
                    }
                }
                return DoDie();
            };

            if (!notsa::contains({ ANIM_ID_NO_ANIMATION_SET, ANIM_ID_DOOR_LHINGE_O }, e->m_nAnimID)) {
                return DoDie();
            }

            if (!tsimplest) {
                return DoDieMaybeFall();
            }

            switch (tsimplest->GetTaskType()) {
            case TASK_SIMPLE_FALL: {
                if (const auto dr = &e->m_damageResponse; e->m_weaponType == WEAPON_FALL && dr->m_fDamageHealth + dr->m_fDamageArmor > 20.f) { // 0x4C083E - Add blood (strict: fcomp + test ah,0x41)
                    for (auto i = 10; i-- > 0;) {
                        // 0x4C0889 / 0x4C08B6: only x then y draw a random number (CVector::Random would draw a third one for z)
                        CVector pos = m_Ped->GetPosition();
                        pos.x += CGeneral::GetRandomNumberInRange(-0.5f, 0.5f);
                        pos.y += CGeneral::GetRandomNumberInRange(-0.5f, 0.5f);
                        g_fx.AddBlood(
                            pos,
                            {0.f, 0.f, 2.f},
                            10,
                            m_Ped->m_fContactSurfaceBrightness
                        );
                    }
                }
                const auto tfall = notsa::cast<CTaskSimpleFall>(tsimplest);
                if (const auto a = tfall->m_pAnim) { // 0x4C08ED
                    if (a->m_BlendAmount > 0.5f && a->m_BlendDelta >= 0.f && a->m_CurrentTime < a->m_BlendHier->m_fTotalTime) { // 0x4C0908: test ah,1 / jne skips delta < 0 AND NaN, so this is an ordered >=
                        e->m_nAnimGroup = a->m_AnimGroupId;
                        e->m_nAnimID    = a->m_AnimId;
                        e->m_fAnimBlend = 4.f;
                        e->m_fAnimSpeed = 1.f;
                        return DoDieMaybeFall();
                    }
                }
                if (!tfall->m_bIsFinished) {
                    return DoDieMaybeFall();
                }
                e->m_fAnimBlend = 4.f;
                e->m_fAnimSpeed = 1.f;
                e->m_nAnimGroup = ANIM_GROUP_DEFAULT;
                // 0x4C094E / 0x4C097B: no front association -> FLOOR_HIT (the port used to `break` out of the switch into the non-kill code)
                e->m_nAnimID = RpAnimBlendClumpGetFirstAssociation(m_Ped->GetRpClump(), ANIMATION_IS_FRONT)
                    ? ANIM_ID_FLOOR_HIT_F
                    : ANIM_ID_FLOOR_HIT;
                return DoDieMaybeFall();
            }
            case TASK_SIMPLE_GET_UP: { // 0x4C0987
                const auto tgup = notsa::cast<CTaskSimpleGetUp>(tsimplest);
                // 0x4C09AD: progress < 0.5 (fcomp + jp: NaN takes the other arm)
                if (!tgup->m_Anim || !(tgup->m_Anim->GetTimeProgress() < 0.5f)) {
                    if (tgup->m_bHasPedGotUp) {
                        return DoDieMaybeFall();
                    }
                    e->m_nAnimID = RpAnimBlendClumpGetFirstAssociation(m_Ped->GetRpClump(), ANIMATION_IS_FRONT)
                        ? ANIM_ID_FLOOR_HIT_F
                        : ANIM_ID_FLOOR_HIT;
                } else { // 0x4C09BC: no m_bHasPedGotUp test here
                    e->m_nAnimID = tgup->m_Anim->m_AnimId == ANIM_ID_GETUP_FRONT
                        ? ANIM_ID_FLOOR_HIT_F
                        : ANIM_ID_FLOOR_HIT;
                }
                e->m_nAnimGroup = ANIM_GROUP_DEFAULT;
                e->m_fAnimBlend = 4.f;
                e->m_fAnimSpeed = 1.f;
                return DoDieMaybeFall();
            }
            default:
                return DoDieMaybeFall();
            }
        }

        if (!e->m_pSourceEntity) {
            return nullptr;
        }

        if (CWeaponInfo::TypeIsWeapon(e->m_weaponType)) {
            if (m_Ped->bInVehicle) { // 0x4C0332
                return DoComputeDamageAndResponseForPersonality();
            }

            const auto eventSrcPed = e->m_pSourceEntity->GetIsTypePed()
                ? e->m_pSourceEntity->AsPed()
                : nullptr;

            if (eventSrcPed) { // 0x4C0338
                if (const auto killerStealthTask = eventSrcPed->GetTaskManager().GetActiveTaskAs<CTaskSimpleStealthKill>()) {
                    m_PhysicalResponseTask = new CTaskSimpleStealthKill{false, eventSrcPed, killerStealthTask->m_animGrpId};
                    m_Ped->SetPedState(PEDSTATE_DIE_BY_STEALTH);
                    return nullptr;
                }
            }

            if (e->m_nAnimID == ANIM_ID_NO_ANIMATION_SET) {
                e->ComputeAnim(m_Ped, false);
            }

            // Do choking if it applies to this weapon type
            if (notsa::contains({ WEAPON_SPRAYCAN, WEAPON_EXTINGUISHER, WEAPON_TEARGAS }, e->m_weaponType)) { // 0x4C03F8 - TODO: `WeaponIsChocking`
                if (!notsa::IsFixBugs() || eventSrcPed) { // Original code just crashed at this point
                    const auto t = eventSrcPed->GetIntelligence()->GetTaskUseGun();
                    if (!t || t->GetLastGunCommand() != eGunCommand::PISTOLWHIP) {
                        const auto bIsTearGas = e->m_weaponType == WEAPON_TEARGAS;
                        if (const auto t = notsa::dyn_cast_if_present<CTaskSimpleChoking>(m_Ped->GetTaskManager().GetTaskPrimary(TASK_PRIMARY_PHYSICAL_RESPONSE))) {
                            t->UpdateChoke(m_Ped, eventSrcPed, bIsTearGas);
                        } else {
                            m_PhysicalResponseTask = new CTaskSimpleChoking{eventSrcPed, bIsTearGas};
                        }
                        return DoComputeDamageAndResponseForPersonality();
                    }
                }
            }

            // Otherwise
            if (e->m_bFallDown) { // 0x4C042B: test [e+0x25], 2
                m_PhysicalResponseTask = new CTaskComplexFallAndGetUp{ // 0x4C047E
                    e->GetAnimId(),
                    e->GetAnimGroup(),
                    NOTSA_FTOL(int32, 1000.f / ((float)m_Ped->m_nWeaponShootingRate * ExeRecip(40.f)))
                };
            } else if (!notsa::contains({ ANIM_ID_NO_ANIMATION_SET, ANIM_ID_DOOR_LHINGE_O }, e->m_nAnimID)) { // 0x4C0488: cmp id, 0xBF / 0xC0 -> skip (no response task)
                // (The port used to fold the 0xBF/0xC0 sentinels into the CTaskComplexFallAndGetUp branch above: a CEventDamage whose
                //  MakeAbortable failed carries DOOR_LHINGE_O (EventDamage.cpp) and got a fall task with anim 0xC0 in the default group,
                //  i.e. a slot past the end of the group = garbage hierarchy => AV in CAnimBlendNode::SetupKeyFrameCompressed.)
                if (CAnimManager::GetAnimAssociation(e->m_nAnimGroup, e->m_nAnimID)->m_Flags & ANIMATION_DONT_ADD_TO_PARTIAL_BLEND) { // 0x4C04B7
                    if (!e->GetAnimAdded()) { // 0x4C04C4
                        CAnimBlendAssociation* a;
                        if (!notsa::contains({ANIM_ID_SHOT_PARTIAL, ANIM_ID_SHOT_LEFTP, ANIM_ID_SHOT_PARTIAL_B, ANIM_ID_SHOT_RIGHTP}, e->m_nAnimID)) { // 0x4C04CD: 0x1C..0x1F
                            a = CAnimManager::BlendAnimation(m_Ped->GetRpClump(), e->m_nAnimGroup, e->m_nAnimID, e->m_fAnimBlend); // 0x4C053A
                            a->SetSpeed(e->m_fAnimSpeed);
                        } else {
                            a = RpAnimBlendClumpGetAssociation(m_Ped->GetRpClump(), e->GetAnimId()); // 0x4C04DE
                            if (!a) {
                                a = CAnimManager::AddAnimation(m_Ped->GetRpClump(), e->GetAnimGroup(), e->GetAnimId()); // 0x4C04F8
                            }
                            a->SetBlend(0.f, e->m_fAnimBlend); // 0x4C0500: [a+0x18] = 0, [a+0x1C] = blend
                            a->SetSpeed(e->m_fAnimSpeed);
                        }
                        a->SetCurrentTime(0.f);
                        e->m_bAnimAdded = true; // 0x4C0551 / 0x4C051C: or [e+0x25], 4
                    }
                } else { // 0x4C0593 
                    const auto tBeHit = new CTaskSimpleBeHit{
                        eventSrcPed,
                        e->m_pedPieceType,
                        e->m_ucDirection,
                        NOTSA_FTOL(int32, e->GetDamageResponse().GetTotalDamage())
                    };
                    m_PhysicalResponseTask = tBeHit;

                    tBeHit->m_nAnimId    = e->GetAnimId();
                    tBeHit->m_nAnimGroup = e->GetAnimGroup();
                    tBeHit->m_bAnimAdded = e->GetAnimAdded();
                }
            }

            return DoComputeDamageAndResponseForPersonality();
        }

        if (!m_Ped->bInVehicle) { // 0x4C06D9
            if (!notsa::contains({ ANIM_ID_NO_ANIMATION_SET, ANIM_ID_DOOR_LHINGE_O }, e->m_nAnimID)) {
                if (notsa::contains({ WEAPON_RAMMEDBYCAR, WEAPON_RUNOVERBYCAR, WEAPON_FALL }, e->m_weaponType)) {
                    m_PhysicalResponseTask = new CTaskComplexFallAndGetUp{ // 0x4C0748
                        e->GetAnimId(),
                        e->GetAnimGroup(),
                        m_Ped->GetPlayerData() ? 500 : 1000 // 0x4C0727: reads [ped+0x480] (m_pPlayerData) directly
                    };
                    const auto knockedOverByVeh = e->m_pSourceEntity->GetIsTypeVehicle()
                        ? e->m_pSourceEntity->AsVehicle()
                        : e->m_pSourceEntity->GetIsTypePed()
                            ? e->m_pSourceEntity->AsPed()->GetVehicleIfInOne()
                            : nullptr;
                    if (knockedOverByVeh) {
                        m_Ped->GetEventGroup().Add(CEventGotKnockedOverByCar{knockedOverByVeh});
                    }
                }
            }
        }

        return nullptr;
    }();
}

// 0x4BC230
void CEventHandler::ComputeDangerResponse(CEventDanger* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = [&]() -> CTask* {
        if (!e->m_dangerFrom) {
            return nullptr;
        }
        switch (e->m_TaskId) {
        case TASK_COMPLEX_CAR_DRIVE_MISSION_FLEE_SCENE: {
            if (m_Ped->bInVehicle) {
                if (!m_Ped->m_pVehicle->IsDriver(m_Ped)) {
                    return nullptr;
                }
                return new CTaskComplexCarDriveMissionFleeScene{m_Ped->m_pVehicle};
            }
            [[fallthrough]];
        }
        case TASK_COMPLEX_SMART_FLEE_ENTITY: {
            return new CTaskComplexSmartFleeEntity{ e->m_dangerFrom, true, 100'000.f, 1'000'000, 1'000, NOTSA_GLOBAL_EXPR(0xC18CF0, (float), notsa::shared::EntityPosChangeThreshold) };
        }
        }
        return nullptr;
    }();
}

// 0x4B9470
void CEventHandler::ComputeDeadPedResponse(CEventDeadPed* e, CTask* tactive, CTask* tsimplest) {
    // Every `return m_EventResponseTask` is an exit of the exe that does not write the field (jumps to the epilogue 0x4B96AF)
    m_EventResponseTask = [&]() -> CTask* {
        if (!e->GetDeadPed()) {
            return m_EventResponseTask; // 0x4B9493
        }
        if (m_Ped->IsPlayer()) {
            // 0x4B94E4 fcomp / test ah,5 / jp: continues only when the distance is strictly below 0.75^2 (a NaN distance leaves, `>=` would let it through)
            if (!((m_Ped->GetPosition() - e->GetDeadPed()->GetPosition()).SquaredMagnitude2D() < 0.5625001192092896f)) { // 0x85B9F4 is the float just above 0.5625 (not sq(0.75f)): the exe also leaves when the distance^2 is exactly 0.5625
                return m_EventResponseTask;
            }
            if (m_Ped->GetIntelligence()->GetTaskFighting()) {
                return m_EventResponseTask;
            }
            if (g_ikChainMan.IsLooking(m_Ped)) {
                return m_EventResponseTask;
            }
            const auto c = &TheCamera.GetActiveCam();
            switch (c->m_nMode) {
            case MODE_SNIPER:
            case MODE_CAMERA:
            case MODE_ROCKETLAUNCHER:
            case MODE_ROCKETLAUNCHER_HS:
            case MODE_M16_1STPERSON:
            case MODE_1STPERSON:
            case MODE_HELICANNON_1STPERSON:
                return m_EventResponseTask;
            }
            if (c->GetWeaponFirstPersonOn()) {
                return m_EventResponseTask;
            }
            g_ikChainMan.LookAt(
                "CompDeadPedResp",
                m_Ped,
                e->GetDeadPed(),
                500,
                BONE_HEAD,
                nullptr,
                true,
                0.25f,
                500,
                3,
                false
            );
            return m_EventResponseTask; // 0x4B95B3: the exe returns right after LookAt, without touching the response task
        }
        switch (e->m_TaskId) {
        case TASK_COMPLEX_SMART_FLEE_ENTITY:
            return new CTaskComplexSmartFleeEntity{ e->GetDeadPed(), true, fSafeDistance, 1'000'000, 1'000, NOTSA_GLOBAL_EXPR(0xC18CF0, (float), notsa::shared::EntityPosChangeThreshold) }; // 0x4B96A3: [0xC18CEC] (60.0f), not 100000
        case TASK_COMPLEX_INVESTIGATE_DEAD_PED:
            return new CTaskComplexInvestigateDeadPed{e->GetDeadPed()};
        case TASK_SIMPLE_DUCK_FOREVER:
            return new CTaskSimpleDuck{ DUCK_STANDALONE, 57599u, -1 };
        case TASK_NONE: // 0xC8, 0x4B9622: the only case that stores nullptr
            return nullptr;
        default:
            return m_EventResponseTask; // 0x4B95E9 / 0x4B9666
        }
    }();
}

// 0x4B9400
void CEventHandler::ComputeDeathResponse(CEventDeath* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = new CTaskSimpleDead{e->GetDeathTime(), e->HasDrowned()};
}

// 0x4BC1D0
void CEventHandler::ComputeDontJoinGroupResponse(CEventDontJoinPlayerGroup* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = new CTaskComplexGangJoinRespond{false};
}

// 0x4BCC30
void CEventHandler::ComputeDraggedOutCarResponse(CEventDraggedOutCar* e, CTask* tactive, CTask* tsimplest) {
    // Pirulax: You gotta love when 500+ sloc is compressed to 100 :D
    m_EventResponseTask = [&]() -> CTask* {
        if (m_Ped->IsPlayer() || !e->m_Vehicle) {
            return nullptr;
        }

        if (e->m_Vehicle->GetAnimGroupId() == ANIM_GROUP_COACHCARANIMS) { // 0x4BCC7E
            return new CTaskComplexSmartFleeEntity{ e->m_CarJacker, false, fSafeDistance, 1'000'000, 1'000, NOTSA_GLOBAL_EXPR(0xC18CF0, (float), notsa::shared::EntityPosChangeThreshold) };
        }

        // 0x4BCCF2..0x4BCD49: the leave-car task is allocated BEFORE any response task (task pool slot order), the final sequence wrapping is at 0x4BD636
        const auto leaveCarTask = e->m_Vehicle->IsDriver(m_Ped) || e->m_Vehicle->m_apPassengers[0] == m_Ped
            ? new CTaskComplexLeaveCar{ e->m_Vehicle, 0, 0, false, true }
            : nullptr;

        const auto CreateFinalSeq = [&](CTask* response) -> CTask* {
            if (!leaveCarTask) { // 0x4BD636
                return response; // `response` might be null, that's fine
            }
            // 0x4BD63C..0x4BD686: always wrapped in a sequence (AddTask(nullptr) is a no-op slot), even without a response
            const auto seq = new CTaskComplexSequence{};
            seq->AddTask(leaveCarTask);
            if (response) {
                seq->AddTask(response);
            }
            return seq;
        };

        const auto CreateStealCarBackSeq = [&](bool dragOutPedIfPassenger, bool killJacker) {
            const auto s = new CTaskComplexSequence{};

            // Make important life decisions
            if (CGeneral::RandomLowBits1024AtMost512()) { // 0x4BCDB9: `(rand() & 0x3FF) > 0x200` takes the heading + fist branch
                s->AddTask(new CTaskSimplePause{CGeneral::GetRandomNumberInRange(500, 1'500)});
            } else {
                s->AddTasks(
                    new CTaskSimpleAchieveHeading{m_Ped, e->m_CarJacker},
                    new CTaskSimpleShakeFist{}
                );
            }

            // Maybe kill the fucker
            if (killJacker) {
                s->AddTask(new CTaskComplexKillPedOnFoot{e->m_CarJacker});
            }

            // Talk a little
            m_Ped->Say(CTX_GLOBAL_JACKED_ON_STREET);

            // Try stealing the car back
            if (e->m_IsDriverSeat) {
                s->AddTask(new CTaskComplexStealCar{e->m_Vehicle});
            } else {
                if (dragOutPedIfPassenger) { // TODO/BUG: I really wonder if this is just a bug [that is, that they didn't include this in both [0x4BCF68 and 0x4BD3FA] places]
                    s->AddTask(new CTaskComplexDragPedFromCar{e->m_CarJacker});
                } 
                s->AddTask(new CTaskComplexEnterCarAsPassenger{e->m_Vehicle});
            }

            return CreateFinalSeq(s);
        };
        switch (e->m_TaskId) {
        case TASK_NONE: // 0x4BCD68
            return CreateFinalSeq(nullptr); // Nothing to do
        case TASK_COMPLEX_ENTER_CAR_AS_PASSENGER: { // 0x4BCFB2 (700; the port tested TASK_SIMPLE_HIT_HEAD = 500)
            if (e->m_IsDriverSeat) {
                return CreateFinalSeq(new CTaskComplexEnterCarAsDriver{ e->m_Vehicle });
            }
            return CreateFinalSeq(new CTaskComplexEnterCarAsPassenger{ e->m_Vehicle });
        }
        case TASK_COMPLEX_STEAL_CAR: { // 0x4BCD83 (702; the port tested TASK_COMPLEX_EVASIVE_STEP = 502): no kill task, a passenger drags the jacker out first
            return CreateStealCarBackSeq(true, false);
        }
        case TASK_COMPLEX_SMART_FLEE_ENTITY: { // 0x4BD04A (911): the flee task is the response; no jacker -> steal the car back only when nobody sits in the driver seat
            if (e->m_CarJacker) {
                return CreateFinalSeq(new CTaskComplexSmartFleeEntity{ e->m_CarJacker, false, fSafeDistance, 1'000'000, 1'000, NOTSA_GLOBAL_EXPR(0xC18CF0, (float), notsa::shared::EntityPosChangeThreshold) });
            }
            if (!e->m_Vehicle->m_pDriver) {
                return CreateFinalSeq(new CTaskComplexStealCar{ e->m_Vehicle });
            }
            return CreateFinalSeq(nullptr);
        }
        case TASK_COMPLEX_KILL_CRIMINAL: { // 0x4BD111
            if (!e->m_CarJacker || e->m_CarJacker->IsPlayer()) {
                return CreateFinalSeq(nullptr);
            }
            return CreateFinalSeq(new CTaskComplexKillCriminal{e->m_CarJacker});
        }
        case TASK_COMPLEX_DESTROY_CAR: { // 0x4BD173
            return CreateFinalSeq(new CTaskComplexDestroyCar{e->m_Vehicle});
        }
        case TASK_COMPLEX_KILL_PED_ON_FOOT: { // 0x4BD1B4
            if (!e->m_CarJacker) { // 0x4BD1B2 -> 0x4BD44D: sequence [heading+fist | pause], no kill task, no Say, then steal back (drag-out of a null jacker for a passenger)
                const auto s = new CTaskComplexSequence{};
                if (CGeneral::RandomLowBits1024AtMost512()) { // 0x4BD482: pause branch
                    s->AddTask(new CTaskSimplePause{CGeneral::GetRandomNumberInRange(500, 1'500)});
                } else {
                    assert(false); // 0x4BD497..0x4BD4B3: the exe reads the null jacker's matrix here (address 0x14), i.e. crashes
                }
                if (e->m_IsDriverSeat) {
                    s->AddTask(new CTaskComplexStealCar{e->m_Vehicle});
                } else {
                    s->AddTask(new CTaskComplexDragPedFromCar{nullptr}); // 0x4BD5CB
                    s->AddTask(new CTaskComplexEnterCarAsPassenger{e->m_Vehicle});
                }
                return CreateFinalSeq(s);
            }
            if (IsKillTaskAppropriate(m_Ped, e->m_CarJacker, *e)) { // 0x4BD230: heading/pause, KillPedOnFoot, Say, then steal back (no drag-out)
                return CreateStealCarBackSeq(false, true);
            }
            return CreateFinalSeq(new CTaskComplexSmartFleeEntity{ e->m_CarJacker, false, fSafeDistance, 1'000'000, 1'000, NOTSA_GLOBAL_EXPR(0xC18CF0, (float), notsa::shared::EntityPosChangeThreshold) }); // 0x4BD1D1
        }
        default: // 0x4BD636: unknown ids keep a null response; the leave-car task still applies
            return CreateFinalSeq(nullptr);
        }
    }();
}

// 0x4BBFB0
void CEventHandler::ComputeFireNearbyResponse(CEventFireNearby* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = [&]() -> CTask* {
        switch (e->m_TaskId) {
        case TASK_COMPLEX_EXTINGUISH_FIRES:
            return new CTaskComplexExtinguishFires{};
        }
        return nullptr;
    }();
}

// 0x4C3430
void CEventHandler::ComputeGotKnockedOverByCarResponse(CEventGotKnockedOverByCar* e, CTask* tactive, CTask* tsimplest) {
    if (!e->m_vehicle) {
        return;
    }
    CPed* const drvr = e->m_vehicle->m_pDriver;
    switch (e->m_TaskId) {
    case TASK_NONE: // 0x4C3430: id 200 stores a null response
        m_EventResponseTask = nullptr;
        break;
    case TASK_COMPLEX_SMART_FLEE_ENTITY: // 0x4C347B: flee from the driver, from the vehicle itself when it has none (0x4C34D6)
        m_EventResponseTask = new CTaskComplexSmartFleeEntity{ drvr ? static_cast<CEntity*>(drvr) : static_cast<CEntity*>(e->m_vehicle), false, fSafeDistance, 1'000'000, 1'000, NOTSA_GLOBAL_EXPR(0xC18CF0, (float), notsa::shared::EntityPosChangeThreshold) };
        break;
    case TASK_COMPLEX_KILL_PED_ON_FOOT: // 0x4C346E
        if (!drvr) { // 0x4C34FB
            break;
        }
        m_EventResponseTask = IsKillTaskAppropriate(m_Ped, drvr, *e)
            ? static_cast<CTask*>(new CTaskComplexKillPedOnFoot{ drvr })
            : static_cast<CTask*>(new CTaskComplexSmartFleeEntity{ drvr, false, fSafeDistance, 1'000'000, 1'000, NOTSA_GLOBAL_EXPR(0xC18CF0, (float), notsa::shared::EntityPosChangeThreshold) });
        break;
    case TASK_COMPLEX_KILL_CRIMINAL: // 0x4C3595: nothing for a missing or player driver (0x4C3599 IsPlayer)
        if (!drvr || drvr->IsPlayer()) {
            m_EventResponseTask = nullptr;
            break;
        }
        m_EventResponseTask = new CTaskComplexKillCriminal{ drvr };
        break;
    default:
        break; // the response task is left untouched
    }
}

// 0x4C2840
void CEventHandler::ComputeGunAimedAtResponse(CEventGunAimedAt* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = [&]() -> CTask* {
        if (m_Ped->IsPlayer()) {
            return nullptr;
        }

        // 0x4C2872: only the active task is looked at (tsimplest never is), and only when it is not null
        if (tactive) {
            switch (tactive->GetTaskType()) {
            case TASK_COMPLEX_FLEE_ENTITY:  // 0x38D, 0x4C28FF -> 0x4C2E09
            case TASK_COMPLEX_FLEE_POINT:   // 0x38C
                return new CTaskComplexFleeEntity{e->m_AimedBy, false};
            case TASK_COMPLEX_SMART_FLEE_POINT:  // 0x38E
            case TASK_COMPLEX_SMART_FLEE_ENTITY: // 0x38F, 0x4C28B6 -> 0x4C28F5
                return new CTaskComplexSmartFleeEntity{ e->m_AimedBy, false, fSafeDistance, 1'000'000, 1'000, NOTSA_GLOBAL_EXPR(0xC18CF0, (float), notsa::shared::EntityPosChangeThreshold) };
            default:
                break;
            }
        }

        if (m_Ped->IsCreatedBy(PED_GAME) && !m_Ped->bInVehicle && !m_Ped->GetActiveWeapon().IsTypeMelee()) {
            if (e->m_AimedBy && e->m_AimedBy->IsPlayer() && !m_Ped->GetIntelligence()->IsFriendlyWith(*e->m_AimedBy)) {
                e->m_TaskId = TASK_COMPLEX_KILL_PED_ON_FOOT; // 0x4C296F
            }
        }

        switch (e->m_TaskId) {
        case TASK_COMPLEX_USE_CLOSEST_FREE_SCRIPTED_ATTRACTOR: // 0x4C2A7A
            return new CTaskComplexUseClosestFreeScriptedAttractor{};
        case TASK_COMPLEX_USE_CLOSEST_FREE_SCRIPTED_ATTRACTOR_RUN:
            return new CTaskComplexUseClosestFreeScriptedAttractorRun{};
        case TASK_COMPLEX_USE_CLOSEST_FREE_SCRIPTED_ATTRACTOR_SPRINT:
            return new CTaskComplexUseClosestFreeScriptedAttractorSprint{};
        case TASK_SIMPLE_COWER:
            return new CTaskSimpleCower{};
        case TASK_SIMPLE_HANDS_UP:
            return new CTaskSimpleHandsUp{5'000};
        case TASK_SIMPLE_DUCK: {
            if (m_Ped->GetIntelligence()->GetTaskDuck()) {
                return m_EventResponseTask; // 0x4C2A1F: jumps to the epilogue, the response is left untouched (the port handed out the live duck task)
            }
            return new CTaskSimpleDuck{DUCK_STANDALONE, 5'000};
        }
        case TASK_NONE: // 0x4C29A8
            return nullptr;
        case TASK_SIMPLE_DUCK_FOREVER:
            return new CTaskSimpleDuck{DUCK_STANDALONE, 0x967Fu}; // are they trying to tell us something? "Fu" :D
        case TASK_COMPLEX_REACT_TO_GUN_AIMED_AT: // 0x4C2B2C
            return new CTaskComplexReactToGunAimedAt{e->m_AimedBy}; 
        case TASK_COMPLEX_KILL_PED_ON_FOOT_STEALTH: // 0x4C2E30
            return new CTaskComplexKillPedOnFootStealth{e->m_AimedBy};
        case TASK_COMPLEX_KILL_CRIMINAL: { // 0x4C2D7C
            if (e->m_AimedBy->IsPlayer()) {
                return nullptr; // 0x4C29A8: explicit store of nullptr
            }
            if (IsKillTaskAppropriate(m_Ped, e->m_AimedBy, *e)) {
                return new CTaskComplexKillCriminal{e->m_AimedBy}; // 0x4C2DC0 (second argument 0)
            }
            return new CTaskComplexFleeEntity{e->m_AimedBy, false}; // 0x4C2DCA..0x4C2E09
        }
        case TASK_COMPLEX_KILL_PED_ON_FOOT: { // 0x4C2E3D
            if (IsKillTaskAppropriate(m_Ped, e->m_AimedBy, *e)) {
                return new CTaskComplexKillPedOnFoot{e->m_AimedBy};
            }
            return new CTaskComplexFleeEntity{e->m_AimedBy, false};
        }
        case TASK_COMPLEX_FLEE_ANY_MEANS: // 0x4C2B36
            return MakeFleeAnyMeansTask(e->m_AimedBy);
        case TASK_COMPLEX_CAR_DRIVE_MISSION_FLEE_SCENE: {// 0x4C2BF
            if (const auto v = m_Ped->m_pVehicle) {
                if (v->IsDriver(m_Ped)) {
                    return new CTaskComplexCarDriveMissionFleeScene{v}; // 0x4C2C39
                }
            }
            if (!m_Ped->bWantedByPolice || !e->m_AimedBy->IsCop()) {
                return new CTaskComplexSmartFleeEntity{ e->m_AimedBy, false, fSafeDistance, 1'000'000, 1'000, NOTSA_GLOBAL_EXPR(0xC18CF0, (float), notsa::shared::EntityPosChangeThreshold) }; // 0x4C2CB8 / 0x4C2B94 (0x40 bytes): SmartFleeEntity, not FleeEntity
            }
            return MakeFleeAnyMeansTask(e->m_AimedBy);
        }
        case TASK_COMPLEX_FLEE_ENTITY: // 0x4C2BEE
            return new CTaskComplexFleeEntity{e->m_AimedBy, false};
        case TASK_COMPLEX_SMART_FLEE_ENTITY: { // 0x4C2B5C
            if (!m_Ped->bWantedByPolice || !e->m_AimedBy->IsCop()) {
                return new CTaskComplexSmartFleeEntity{ e->m_AimedBy, false, fSafeDistance, 1'000'000, 1'000, NOTSA_GLOBAL_EXPR(0xC18CF0, (float), notsa::shared::EntityPosChangeThreshold) }; // 0x4C2CB8 / 0x4C2B94 (0x40 bytes): SmartFleeEntity, not FleeEntity
            }
            return MakeFleeAnyMeansTask(e->m_AimedBy);
        }
        }
        NOTSA_UNREACHABLE();
        return m_EventResponseTask; // 0x4C2E97: default leaves the response task untouched
    }();
}

// 0x4BAC10
void CEventHandler::ComputeHighAngerAtPlayerResponse(CEventHighAngerAtPlayer* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = [&]() -> CTask* {
        switch (e->m_TaskId) {
        case TASK_COMPLEX_KILL_PED_ON_FOOT:
            return new CTaskComplexKillPedOnFoot{FindPlayerPed()};
        case TASK_COMPLEX_SMART_FLEE_ENTITY:
            return new CTaskComplexSmartFleeEntity{ FindPlayerPed(), false, 60.f, 1'000'000, 1'000, NOTSA_GLOBAL_EXPR(0xC18CF0, (float), notsa::shared::EntityPosChangeThreshold) };
        case TASK_NONE:
            return nullptr;
        case TASK_SIMPLE_DUCK_FOREVER:
            return new CTaskSimpleDuck{DUCK_STANDALONE, 0xE0FFu, -1};
        default:
            NOTSA_UNREACHABLE();
            return m_EventResponseTask; // 0x4BABF0: default leaves the response task untouched
        }
    }();
}

// 0x4BAF80
void CEventHandler::ComputeInWaterResponse(CEventInWater* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = new CTaskComplexInWater{};
}

// 0x4BAFE0
void CEventHandler::ComputeInteriorUseInfoResponse(CEventInteriorUseInfo* e, CTaskInteriorUseInfo* tUseInfo, CTask* tsimplest) {
    // 0x4BAFE0: a NEW task built from the event's fields; the active task argument is never read (the port cloned it, a null dereference when the active task is not an interior use-info task)
    m_EventResponseTask = new CTaskInteriorUseInfo{ e->m_InteriorInfo, e->m_Interior, (int32)e->m_ActionAnimTime, (bool)e->m_nLoopAction };
}

// 0x4B9FF0
void CEventHandler::ComputeKnockOffBikeResponse(CEvent* e, CTask* tactive, CTask* tsimplest) {
    // Handles: `EVENT_KNOCK_OFF_BIKE`, `EVENT_DAMAGE`, `EVENT_VEHICLE_DIED` and `EVENT_VEHICLE_ON_FIRE`
    CEventKnockOffBike  knockOffEvent{};
    CEventKnockOffBike* ko{}; // The event to use for the response

    // Direction in which the ped is thrown (based on the knock off direction)
    const auto GetKnockOffImpactDir = [this](uint8 dir) -> CVector {
        const auto& mat = m_Ped->GetMatrix();
        switch (dir) {
        case 0:  return mat.GetForward() * -1.f;
        case 1:  return mat.GetRight();
        case 2:  return mat.GetForward();
        default: return mat.GetRight() * -1.f;
        }
    };

    switch (e->GetEventType()) {
    case EVENT_KNOCK_OFF_BIKE: {
        const auto koEvent = static_cast<CEventKnockOffBike*>(e);

        CEventDamage damageEvent{ koEvent->m_vehicle, CTimer::m_snTimeInMilliseconds, WEAPON_FALL, PED_PIECE_TORSO, 2, true, false };
        if (damageEvent.AffectsPed(m_Ped)) {
            CPedDamageResponseCalculator calculator{ koEvent->m_vehicle, koEvent->field_28, WEAPON_FALL, PED_PIECE_TORSO, true };
            calculator.ComputeDamageResponse(m_Ped, damageEvent.m_damageResponse, true);
        }

        ko = koEvent;
        break;
    }
    case EVENT_DAMAGE: {
        const auto dmgEvent = static_cast<CEventDamage*>(e);
        const auto veh      = m_Ped->m_pVehicle; // NOTE: Not checking whether the ped is in a vehicle

        const auto moveSpeed = CVector{ veh->m_vecMoveSpeed.x * 0.75f, veh->m_vecMoveSpeed.y * 0.75f, veh->m_vecMoveSpeed.z * 0.75f };
        const auto impactDir = GetKnockOffImpactDir(dmgEvent->m_ucDirection);

        knockOffEvent = CEventKnockOffBike{
            veh,
            moveSpeed,
            impactDir,
            50.f,
            0.f,
            (uint8)dmgEvent->m_weaponType,
            dmgEvent->m_ucDirection,
            0,
            nullptr,
            false,
            false
        };
        ko = &knockOffEvent;
        break;
    }
    case EVENT_VEHICLE_DIED:
    case EVENT_VEHICLE_ON_FIRE: {
        const auto veh = m_Ped->m_pVehicle;

        const auto moveSpeed = CVector{ veh->m_vecMoveSpeed.x * 0.75f, veh->m_vecMoveSpeed.y * 0.75f, veh->m_vecMoveSpeed.z * 0.75f };

        // `rand() & 0xFFFF` * (1/32768) * 4 => [0, 4)
        const auto dir = (uint8)NOTSA_FTOL(int32, (float)(CGeneral::GetRandomNumber() & 0xFFFF) * (1.f / 32768.f) * 4.f);
        const auto impactDir = GetKnockOffImpactDir(dir);

        knockOffEvent = CEventKnockOffBike{
            veh,
            moveSpeed,
            impactDir,
            50.f,
            0.f,
            (uint8)KNOCK_OFF_TYPE_EXPLOSION,
            dir,
            0,
            nullptr,
            false,
            false
        };
        ko = &knockOffEvent;
        break;
    }
    default:
        // BUG: Original code would crash here (null pointer deref)
        NOTSA_UNREACHABLE();
    }

    CVehicle* const veh  = ko->m_vehicle;
    const auto      time = ko->m_time;

    if (!veh) {
        return;
    }

    // Ped has to be an occupant of the vehicle
    if (   veh->m_pDriver != m_Ped
        && veh->m_apPassengers[0] != m_Ped
        && veh->m_apPassengers[1] != m_Ped
        && veh->m_apPassengers[2] != m_Ped
    ) {
        return;
    }

    g_InterestingEvents.Add(CInterestingEvents::INTERESTING_EVENT_16, m_Ped);

    if (!ko->SetPedSafePosition(m_Ped)) {
        if (m_Ped->bInVehicle) {
            m_Ped->m_bUsesCollision = false;
        }
        return;
    }

    ko->SetPedOutCar(m_Ped);
    const auto anim = (AnimationId)ko->CalcForcesAndAnims(m_Ped);

    // Reset the bike's "on side stand" flag
    const auto ResetBikeFlag = [&] {
        if (veh->m_nVehicleType == VEHICLE_TYPE_BIKE) {
            veh->AsBike()->bikeFlags.bOnSideStand = false;
        }
    };

    // Add `CEventDraggedOutCar` to the ped's event group (if there's a ped that knocked the ped off)
    // Returns whether the event was added, in this case we're done
    const auto AddDraggedOutEvent = [&]() -> bool {
        if (!ko->m_ped) {
            return false;
        }

        CEventDraggedOutCar draggedOutEvent{ veh, ko->m_ped, (bool)ko->m_isVictimDriver };
        m_Ped->GetEventGroup().Add(&draggedOutEvent, true);
        if (veh->m_nVehicleType == VEHICLE_TYPE_BIKE) {
            veh->AsBike()->bikeFlags.bOnSideStand = true;
        }
        return true;
    };

    if (ko->m_knockOffType == KNOCK_OFF_TYPE_FALL) {
        m_Ped->bIsStanding = false;
        m_Ped->bWasStanding = false;
        m_Ped->bIsInTheAir = true;
        m_Ped->physicalFlags.bSubmergedInWater = true;
        m_Ped->physicalFlags.bTouchingWater = true;

        if (!(m_Ped->m_fHealth > 0.f)) { // 0x4BA419..0x4BA424: fcomp 0 / test ah,0x41 / jne -> Die arm, taken for health <= 0 AND NaN; InAirAndLand only for ordered > 0
            m_EventResponseTask = new CTaskComplexDie{ (eWeaponType)(int8)ko->m_knockOffType, ANIM_GROUP_DEFAULT, anim, 4.f };
        } else {
            m_EventResponseTask = new CTaskComplexInAirAndLand{ false, false };
        }

        if (AddDraggedOutEvent()) {
            return;
        }
        ResetBikeFlag();
        return;
    }

    if (!(m_Ped->m_fHealth <= 0.f)) { // 0x4BA4C0..0x4BA4C5: fcomp 0 / test ah,0x41 / jp -> alive arm for ordered > 0 AND NaN (C0 and C3 both set); the dead arm only for ordered <= 0
        if (ko->m_knockOffType != KNOCK_OFF_TYPE_NONE) {
            m_EventResponseTask = new CTaskComplexFallAndGetUp{ anim, ANIM_GROUP_DEFAULT, (int32)time };

            if (const auto group = CPedGroups::GetPedsGroup(m_Ped)) {
                auto& membership = group->GetMembership();
                if (!membership.IsLeader(m_Ped) && !ko->m_isVictimDriver) {
                    if (const auto leader = membership.GetLeader()) {
                        if (leader->bInVehicle && !leader->GetEventGroup().GetEventOfType(EVENT_KNOCK_OFF_BIKE)) {
                            const auto seq = new CTaskComplexSequence{};
                            seq->AddTask(m_EventResponseTask);
                            seq->AddTask(new CTaskComplexEnterCarAsPassenger{ veh, 0, true });
                            m_EventResponseTask = seq;
                        }
                    }
                } else if (membership.IsLeader(m_Ped)) {
                    CEventGroupEvent groupEvent{ m_Ped, new CEventLeaderExitedCarAsDriver{} };
                    group->GetIntelligence().AddEvent(&groupEvent);
                }
            }

            m_Ped->bIsStanding = false;
        }

        if (AddDraggedOutEvent()) {
            return;
        }
        ResetBikeFlag();
        return;
    }

    // Ped is dead
    auto deathAnim = anim;
    if (deathAnim == ANIM_ID_NO_ANIMATION_SET) {
        switch (ko->m_knockOffDirection) {
        case 0:  deathAnim = ANIM_ID_BIKE_FALLR; break;
        case 1:
        case 2:  deathAnim = ANIM_ID_KO_SPIN_R;  break;
        case 3:  deathAnim = ANIM_ID_KO_SPIN_L;  break;
        }
    }
    m_EventResponseTask = new CTaskComplexDie{ (eWeaponType)(int8)ko->m_knockOffType, ANIM_GROUP_DEFAULT, deathAnim, 4.f };
    m_Ped->bIsStanding = false;
    ResetBikeFlag();
}

// 0x4BAAD0
void CEventHandler::ComputeLowAngerAtPlayerResponse(CEventLowAngerAtPlayer* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = [&]() -> CTask* { // Same code as `ComputeHighAngerAtPlayerResponse`
        switch (e->m_TaskId) {
        case TASK_COMPLEX_KILL_PED_ON_FOOT:
            return new CTaskComplexKillPedOnFoot{FindPlayerPed()};
        case TASK_COMPLEX_SMART_FLEE_ENTITY:
            return new CTaskComplexSmartFleeEntity{ FindPlayerPed(), false, 60.f, 1'000'000, 1'000, NOTSA_GLOBAL_EXPR(0xC18CF0, (float), notsa::shared::EntityPosChangeThreshold) };
        case TASK_NONE:
            return nullptr;
        case TASK_SIMPLE_DUCK_FOREVER:
            return new CTaskSimpleDuck{DUCK_STANDALONE, 0xE0FFu, -1};
        default:
            NOTSA_UNREACHABLE();
            return m_EventResponseTask; // 0x4BABF0: default leaves the response task untouched
        }
    }();
}

// 0x4BA990
void CEventHandler::ComputeLowHealthResponse(CEventHealthLow* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = [&]() -> CTask* {
        switch (e->m_TaskId) {
        case TASK_COMPLEX_DIVE_FROM_ATTACHED_ENTITY_AND_GET_UP:
            return new CTaskComplexDiveFromAttachedEntityAndGetUp{};
        case TASK_NONE:
            return nullptr;
        default:
            NOTSA_UNREACHABLE();
            return m_EventResponseTask; // 0x4BAA14: default leaves the response task untouched
        }
    }();
}

// 0x4BBB90
void CEventHandler::ComputeObjectCollisionPassiveResponse(CEventPotentialWalkIntoObject* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = [&]() -> CTask* {
        if (!e->m_object || m_Ped->bInVehicle || e->m_moveState == PEDMOVE_STILL) {
            return nullptr;
        }
        if (!tsimplest || !CTask::IsGoToTask(tsimplest)) {
            return nullptr;
        }
        const auto tGoTo = static_cast<CTaskSimpleGoTo*>(tsimplest);
        return new CTaskComplexWalkRoundObject{
            e->m_moveState,
            tGoTo->m_vecTargetPoint,
            e->m_object
        };
    }();
}

// 0x4B92B0
void CEventHandler::ComputeObjectCollisionResponse(CEventObjectCollision* e, CTask* tactive, CTask* tsimplest) {
    // NOTE: unlike `ComputeObjectCollisionPassiveResponse` (0x4BBB90) this version does NOT test `m_Ped->bInVehicle` (the port copied the passive one), and
    // the response task is only stored on success (nothing is written otherwise). 0x4B92F7 also calls 0x4ACE80(e, ped) and discards the (side-effect free) result.
    if (!tsimplest || !CTask::IsGoToTask(tsimplest)) {
        return;
    }
    if (e->m_moveState == PEDMOVE_STILL || !e->m_object) {
        return;
    }
    m_EventResponseTask = new CTaskComplexWalkRoundObject{
        e->m_moveState,
        static_cast<CTaskSimpleGoTo*>(tsimplest)->m_vecTargetPoint,
        e->m_object
    };
}

// 0x4BC150
void CEventHandler::ComputeOnEscalatorResponse(CEvent* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = new CTaskSimpleOnEscalator{}; // BUG-FIX: original (0x4BC150) allocates 0x20 bytes with vtable 0x85B8DC (CTaskSimpleOnEscalator), not a plain CTaskSimpleStandStill
}

// 0x4BAD50
void CEventHandler::ComputeOnFireResponse(CEventOnFire* e, CTask* tactive, CTask* tsimplest) {
    if (m_Ped->IsPlayer()) {
        if (!m_Ped->GetTaskManager().GetTaskSecondary(TASK_SECONDARY_PARTIAL_ANIM)) {
            m_PartialAnimTask = new CTaskSimplePlayerOnFire{};
        }
    } else {
        m_EventResponseTask = new CTaskComplexOnFire{};
    }
}

// 0x4BB0C0
void CEventHandler::ComputePassObjectResponse(CEventPassObject* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = new CTaskComplexPassObject{e->m_giver, e->m_dontPassObject};
}

// 0x4BDB80
void CEventHandler::ComputePedCollisionWithPedResponse(CEvent* e, CTask* tactive, CTask* tsimplest) {
    // Also used for `EVENT_PED_COLLISION_WITH_PLAYER`
    const auto ev     = static_cast<CEventPedCollisionWithPed*>(e);
    CPed* const victim = ev->m_victim;
    if (!victim) {
        return;
    }
    CPed* const ped = m_Ped;

    // NOTE: The original code called `GetSimplestActiveTask` here, but discarded the result

    // d = victim - ped
    const CVector d = victim->GetPosition() - ped->GetPosition();
    const auto&   pedMat = ped->GetMatrix();
    const auto&   vicMat = victim->GetMatrix();

    // NOTE: Order of the operations matters (x87 code)
    const float dotPed = (d.z * pedMat.GetForward().z + d.y * pedMat.GetForward().y) + d.x * pedMat.GetForward().x;
    const float dotVic = (d.z * vicMat.GetForward().z + d.y * vicMat.GetForward().y) + d.x * vicMat.GetForward().x;

    const bool victimIsBehindPed = !(dotPed >= 0.f); // Victim is behind the ped (0x4BDC14: `test ah,1` => NaN also counts as behind)
    const bool pedIsInFrontOfVic = dotVic <= 0.f; // Ped is in front of the victim

    const int32 pedMove = (int32)ev->GetMoveState();
    const int32 vicMove = (int32)ev->GetVictimMoveState();

    CTask* response = nullptr;

    const auto LookAtVictim = [&] {
        g_ikChainMan.LookAt("CompPedCollPedResp", ped, victim, 2000, BONE_HEAD, nullptr, true, 0.25f, 500, 3, false);
    };
    const auto SetSayTask = [&] {
        m_SayTask = new CTaskSimpleSay{ CTX_GLOBAL_BUMP, -1 };
    };
    const auto IsMoveStateRunOrSprint = [](int32 ms) { return ms == PEDMOVE_RUN || ms == PEDMOVE_SPRINT; };
    // Walk around the victim, if `tsimplest` is a goto task
    const auto ComputeRouteResponse = [&](CTask* goTo) -> CTask* {
        CPointRoute route{};
        route.Clear();
        CPedGeometryAnalyser::ComputeRouteRoundEntityBoundingBox(*ped, *victim, static_cast<CTaskSimpleGoTo*>(goTo)->GetTargetPt(), route, 0);
        return new CTaskComplexFollowPointRoute{ PEDMOVE_WALK, route, CTaskComplexFollowPointRoute::Mode::ONE_WAY, 0.5f, 5.0f, false, true, true };
    };
    // Should the ped fall (if not just be hit)
    const auto ShouldFall = [&] {
        // 0x4BE365 / 0x4BE5A5: `fcomp; test ah,0x41; jne` => a NaN weakness counts as "not above"
        const float pedWeak = ped->m_pStats->m_fDefendWeakness;
        const float vicWeak = victim->m_pStats->m_fDefendWeakness;
        if (!(pedWeak > 1.5f)) {
            return false;
        }
        if (!(vicWeak > 1.5f)) {
            return true;
        }
        return pedWeak > vicWeak;
    };
    const auto HitSide = [&] {
        return CPedGeometryAnalyser::ComputeEntityHitSide(*victim, *ped);
    };

    const auto Finish = [&] {
        m_EventResponseTask = response;
        if (response && victim->IsPlayer()) {
            ped->GetIntelligence()->IncrementAngerAtPlayer(1);
        }
    };

    // Common code at 0x4BE4B7
    const auto HandleGeneric = [&] {
        if ((vicMove == PEDMOVE_STILL || vicMove == PEDMOVE_NONE)
            && (pedMove == PEDMOVE_WALK || pedMove == PEDMOVE_RUN || pedMove == PEDMOVE_SPRINT)
            && pedIsInFrontOfVic
        ) {
            SetSayTask();
            LookAtVictim();
            if (pedMove != PEDMOVE_WALK) {
                response = new CTaskComplexHitResponse{ (eDirection)HitSide() };
            }
        }
    };

    const auto pedGroup = CPedGroups::GetPedsGroup(ped);
    if (pedGroup) {
        CPed* const pedLeader = pedGroup->GetMembership().GetLeader();

        const auto vicGroup  = CPedGroups::GetPedsGroup(victim);
        CPed* const vicLeader = vicGroup ? vicGroup->GetMembership().GetLeader() : nullptr;

        bool inSameGroup = false;
        if (pedGroup == vicGroup) {
            inSameGroup = true;
            if (victim == pedLeader) {
                victim->bPushOtherPeds = true;
            }
            if (ped == pedLeader) {
                ped->bPushOtherPeds = true;
            }
        }

        if (victim->IsPlayer()) {
            SetSayTask();
            Finish();
            return;
        }

        const auto EvasiveStep = [&] {
            CVector dir{ ped->GetMatrix().GetForward().x, -ped->GetMatrix().GetForward().y, 0.f };
            dir.Normalise();
            response = new CTaskComplexEvasiveStep{ victim, dir };
        };

        if (!vicGroup) {
            if (pedMove != PEDMOVE_STILL && vicMove != PEDMOVE_STILL) {
                Finish();
                return;
            }
            EvasiveStep();
            Finish();
            return;
        }

        if (pedMove != PEDMOVE_STILL && vicMove != PEDMOVE_STILL) {
            Finish();
            return;
        }

        if (!inSameGroup) {
            if (CGeneral::GetRandomNumberInRange(0.f, 1.f) < 0.25f) {
                const auto r = CGeneral::GetRandomNumberInRange(0.f, 1.f);
                if (r < 0.33f) {
                    LookAtVictim();
                } else if (r < 0.66f) {
                    SetSayTask();
                }
            }
        } else if (victim != vicLeader) {
            if (!pedLeader || pedLeader->GetIntelligence()->GetMoveStateFromGoToTask() != PEDMOVE_STILL) {
                Finish();
                return;
            }
        }

        const auto tGangFollower = (CTaskComplexGangFollower*)ped->GetIntelligence()->FindTaskByType(TASK_COMPLEX_GANG_FOLLOWER);
        const auto tAvoid        = ped->GetTaskManager().FindActiveTaskByType(TASK_COMPLEX_AVOID_OTHER_PED_WHILE_WANDERING);
        const auto tGoToPoint    = (CTaskSimpleGoToPoint*)ped->GetIntelligence()->FindTaskByType(TASK_SIMPLE_GO_TO_POINT);
        const auto tSeek         = ped->GetIntelligence()->FindTaskByType(TASK_COMPLEX_SEEK_ENTITY);

        if (inSameGroup && tGangFollower) {
            if (tGangFollower->m_Leader && tSeek && (tAvoid || tGoToPoint)) {
                CVector diff = ped->GetPosition() - tGangFollower->m_Leader->GetPosition();
                diff.z       = 0.f;
                const float dist = diff.Magnitude();

                if (tAvoid) {
                    static_cast<CTaskComplexAvoidOtherPedWhileWandering*>(tAvoid)->SetWantsToQuit();
                }
                if (tGoToPoint) {
                    tGoToPoint->SetTargetPtRadius(dist + 0.1f);
                }

                // 0x4BC470 (Hackery, because we don't know what `T_PosCalc` actually is, but the used members are located before it)
                static_cast<CTaskComplexSeekEntity<>*>(tSeek)->SetMaxEntityDist2D(dist + 0.1f);

                if (dist < 8.f) {
#ifdef NOTSA_STATEHASH
                    const CVector bl19Old2016 = tGangFollower->m_Offset;
#endif
                    tGangFollower->m_Offset = diff;
#ifdef NOTSA_STATEHASH
                    notsa::rr::BootLog19Off(tGangFollower, ped, "EventHandler:2016(PedCollisionResponse)", bl19Old2016.x, bl19Old2016.y, bl19Old2016.z, dist);
#endif
                }
            }
            Finish(); // Either way we're done
            return;
        }

        EvasiveStep();
        Finish();
        return;
    }

    // Ped is not in a group
    if (pedMove == PEDMOVE_WALK) {
        if (vicMove == PEDMOVE_STILL || vicMove == PEDMOVE_NONE) {
            if (victimIsBehindPed) {
                LookAtVictim();
                SetSayTask();
            } else {
                if (tsimplest && CTask::IsGoToTask(tsimplest)) {
                    response = ComputeRouteResponse(tsimplest);
                }
                SetSayTask();
            }
        } else if (vicMove == PEDMOVE_WALK) {
            if (!victimIsBehindPed) {
                // NOTE: No null check for `tsimplest` here (original behaviour)
                if (CTask::IsGoToTask(tsimplest)) {
                    response = ComputeRouteResponse(tsimplest);
                }
                LookAtVictim();
                SetSayTask();
            } else if (pedIsInFrontOfVic) {
                LookAtVictim();
                SetSayTask();
            }
        } else {
            HandleGeneric();
        }
    } else if (IsMoveStateRunOrSprint(pedMove) && IsMoveStateRunOrSprint(vicMove)) {
        if (victimIsBehindPed) {
            if (pedIsInFrontOfVic) {
                SetSayTask();
                LookAtVictim();
            }
        } else if (pedIsInFrontOfVic) {
            if (ShouldFall()) {
                response = new CTaskComplexFallAndGetUp{ HitSide(), 0 };
            } else {
                SetSayTask();
                LookAtVictim();
                response = new CTaskComplexHitResponse{ (eDirection)HitSide() };
            }
        } else {
            SetSayTask();
            LookAtVictim();
        }
    } else if ((pedMove == PEDMOVE_STILL || pedMove == PEDMOVE_NONE)
        && (vicMove == PEDMOVE_WALK || IsMoveStateRunOrSprint(vicMove))
        && pedIsInFrontOfVic
    ) {
        if (IsMoveStateRunOrSprint(vicMove) && ShouldFall()) {
            response = new CTaskComplexFallAndGetUp{ HitSide(), 0 };
        } else {
            SetSayTask();
            LookAtVictim();
            if (vicMove != PEDMOVE_WALK) {
                response = new CTaskComplexHitResponse{ (eDirection)HitSide() };
            }
        }
    } else {
        HandleGeneric();
    }

    Finish();
}

// 0x4BE7D0
void CEventHandler::ComputePedCollisionWithPlayerResponse(CEvent* e, CTask* tactive, CTask* tsimplest) {
    // NOTE: The control flow of the original is a mess, so this is written using `goto`s to stay faithful.
    const auto ev      = static_cast<CEventPedCollisionWithPed*>(e);
    CPed* const victim = ev->m_victim;
    if (!victim) {
        return;
    }
    CPed* const ped = m_Ped;

    // d = victim - ped
    const CVector d      = victim->GetPosition() - ped->GetPosition();
    const auto&   pedMat = ped->GetMatrix();
    const auto&   vicMat = victim->GetMatrix();

    // NOTE: Order of the operations matters (x87 code)
    const float dotPed = (d.z * pedMat.GetForward().z + d.y * pedMat.GetForward().y) + d.x * pedMat.GetForward().x;
    const float dotVic = (d.z * vicMat.GetForward().z + d.y * vicMat.GetForward().y) + d.x * vicMat.GetForward().x;

    const bool victimIsInFrontOfPed = dotPed >= 0.f; // 0x4BE851: `test ah,1` => NaN is not in front
    const bool pedIsInFrontOfVic    = dotVic <= 0.f;

    const int32 pedMove       = (int32)ev->GetMoveState();
    const bool  victimMoving  = victim->m_nMoveState == PEDMOVE_WALK || victim->m_nMoveState == PEDMOVE_RUN || victim->m_nMoveState == PEDMOVE_SPRINT;
    const bool  pedMoveIsMoving = pedMove == PEDMOVE_WALK || pedMove == PEDMOVE_RUN || pedMove == PEDMOVE_SPRINT;

    bool    isBeInGroup = false; // Original: `bVar7`
    bool    isBigGroup  = false; // Original: `bVar6`
    CTask*  response    = nullptr;

    CTask* const tGangFollower = ped->GetIntelligence()->FindTaskByType(TASK_COMPLEX_GANG_FOLLOWER);
    CTask* const tAvoid        = ped->GetTaskManager().FindActiveTaskByType(TASK_COMPLEX_AVOID_OTHER_PED_WHILE_WANDERING);
    const auto   tGoToPoint    = (CTaskSimpleGoToPoint*)ped->GetIntelligence()->FindTaskByType(TASK_SIMPLE_GO_TO_POINT);
    CTask* const tSeek         = ped->GetIntelligence()->FindTaskByType(TASK_COMPLEX_SEEK_ENTITY);

    if (const auto tBeInGroup = static_cast<CTaskComplexBeInGroup*>(ped->GetIntelligence()->FindTaskByType(TASK_COMPLEX_BE_IN_GROUP));
        tBeInGroup && tBeInGroup->GetGroupID() == 0
    ) {
        isBeInGroup = true;
        if (CPedGroups::ms_groups[0].GetMembership().CountMembers() < 3) {
            return;
        }
        isBigGroup = true;
    }

    ped->Say(CTX_GLOBAL_BUMP, 0, 1.0f, false, false, false);

    const auto LookAtVictim = [&] {
        g_ikChainMan.LookAt("CompPedCollPlayerResp", ped, victim, 2000, BONE_HEAD, nullptr, true, 0.25f, 500, 3, false);
    };
    const auto SetSayTask = [&] {
        m_SayTask = new CTaskSimpleSay{ CTX_GLOBAL_BUMP, -1 };
    };
    const auto ComputeRouteResponse = [&](CTask* goTo) {
        CPointRoute route{};
        route.Clear();
        CPedGeometryAnalyser::ComputeRouteRoundEntityBoundingBox(*ped, *victim, static_cast<CTaskSimpleGoTo*>(goTo)->GetTargetPt(), route, 0);
        return new CTaskComplexFollowPointRoute{ PEDMOVE_WALK, route, CTaskComplexFollowPointRoute::Mode::ONE_WAY, 0.5f, 5.0f, false, true, true };
    };
    // Perpendicular to the victim's forward direction: (-fy, fx, 0) (0x4BEB6B / 0x4BEDEA / 0x4BEED7 / 0x4BF24B: fld fx, fld fy, fchs, fstp x, fstp y).
    // The port used (fx, -fy) which is the ped-vs-ped step (that one is built from the PED's forward).
    const auto ComputeEvasiveStep = [&]() -> CTask* {
        CVector dir{ -victim->GetMatrix().GetForward().y, victim->GetMatrix().GetForward().x, 0.f };
        dir.Normalise();
        return new CTaskComplexEvasiveStep{ victim, dir };
    };
    // Gang follower related processing. Returns whether the processing was done.
    const auto ProcessGangFollower = [&] {
        CVector diff = ped->GetPosition() - static_cast<CTaskComplexGangFollower*>(tGangFollower)->m_Leader->GetPosition();
        diff.z       = 0.f;
        const float dist = diff.Magnitude();

        if (tAvoid) {
            static_cast<CTaskComplexAvoidOtherPedWhileWandering*>(tAvoid)->SetWantsToQuit();
        } else if (tGoToPoint) {
            tGoToPoint->SetTargetPtRadius(dist + 0.1f);
        }

        // 0x4BC470 (Hackery, because we don't know what `T_PosCalc` actually is, but the used members are located before it)
        static_cast<CTaskComplexSeekEntity<>*>(tSeek)->SetMaxEntityDist2D(dist + 0.1f);

        if (dist < 8.f) {
#ifdef NOTSA_STATEHASH
            const CVector bl19Old2175 = static_cast<CTaskComplexGangFollower*>(tGangFollower)->m_Offset;
#endif
            static_cast<CTaskComplexGangFollower*>(tGangFollower)->m_Offset = diff;
#ifdef NOTSA_STATEHASH
            notsa::rr::BootLog19Off(tGangFollower, ped, "EventHandler:2175(ProcessGangFollower)", bl19Old2175.x, bl19Old2175.y, bl19Old2175.z, dist);
#endif
        }
    };

    if (tactive && tactive->GetTaskType() == TASK_COMPLEX_FOLLOW_LEADER_IN_FORMATION) {
        if (victim->IsPlayer()) {
            SetSayTask();
        } else if (const auto vicActive = victim->GetTaskManager().GetActiveTask();
            vicActive && vicActive->GetTaskType() == TASK_COMPLEX_FOLLOW_LEADER_IN_FORMATION
        ) {
            if (CGeneral::GetRandomNumberInRange(0.f, 1.f) < 0.25f) {
                const float r = CGeneral::GetRandomNumberInRange(0.f, 1.f);
                if (r < 0.33f) {
                    LookAtVictim();
                } else if ((double)r < 0.66) { // NOTE: Compared with a double here
                    SetSayTask();
                }
            }
        }

        if (pedIsInFrontOfVic && victim == static_cast<CTaskComplexFollowLeaderInFormation*>(tactive)->GetLeader()) {
            goto L_4BF12E;
        }
        goto L_4BF122;
    }

    if (pedIsInFrontOfVic) {
        if (!victimIsInFrontOfPed) {
            goto L_SayLookEvasive;
        }
    } else if (!victimIsInFrontOfPed) {
        goto L_4BF122;
    }

    if (!pedMoveIsMoving) {
        goto L_SayLookEvasive;
    }

    // 0x4BEBAA / 0x4BEF2E
    if (tGangFollower) {
        if (tSeek && (tAvoid || tGoToPoint)) {
            if (isBeInGroup) {
                if (!victimMoving) {
                    ProcessGangFollower();
                    goto L_SayLook;
                }
                // fall through to 0x4BEC97
            }
        }
        // 0x4BEC97 / 0x4BF01B
        if (isBeInGroup && !victimMoving) {
            goto L_SayLook;
        }
    }
    // 0x4BECAB / 0x4BF02F
    if (tsimplest && CTask::IsGoToTask(tsimplest)) {
        response    = ComputeRouteResponse(tsimplest);
        isBigGroup = false;
    }
    goto L_SayLook;

L_SayLook:
    SetSayTask();
    LookAtVictim();
    goto L_4BF122;

L_SayLookEvasive:
    SetSayTask();
    LookAtVictim();
    if (isBigGroup) {
        goto L_4BF12E;
    }
    response = ComputeEvasiveStep();
    m_EventResponseTask = response;
    return;

L_4BF122:
    if (!isBigGroup) {
        m_EventResponseTask = response;
        return;
    }

L_4BF12E:
    if (tGangFollower) {
        if (tSeek && (tAvoid || tGoToPoint)) {
            if (!isBeInGroup) {
                goto L_4BF244;
            }
            if (!victimMoving) {
                ProcessGangFollower();
                m_EventResponseTask = response;
                return;
            }
        }
        if (isBeInGroup && !victimMoving) {
            m_EventResponseTask = response;
            return;
        }
    }

L_4BF244:
    response            = ComputeEvasiveStep();
    m_EventResponseTask = response;
}

// 0x4C1590
void CEventHandler::ComputePedEnteredVehicleResponse(CEventPedEnteredMyVehicle* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = [&]() -> CTask* {
        if (!e->m_Vehicle || !e->m_PedThatEntered || !m_Ped->bInVehicle) {
            return m_EventResponseTask; // 0x4C15B8/0x4C15C8/0x4C15DA: the response is left untouched
        }
        /* m_ped->m_pVehicle->IsDriver(m_ped) */
        if (e->m_Vehicle->m_pHandlingData->GetAnimGroupId() == ANIM_GROUP_COACHCARANIMS) {
            return new CTaskComplexSmartFleeEntity{ e->m_PedThatEntered, false, fSafeDistance, 1'000'000, 1'000, NOTSA_GLOBAL_EXPR(0xC18CF0, (float), notsa::shared::EntityPosChangeThreshold) };
        }
        g_InterestingEvents.Add(CInterestingEvents::INTERESTING_EVENT_20, e->m_Vehicle);
        const auto leaveTime = CGeneral::GetRandomNumberInRange(300, 600); // 0x4C166D: drawn once before the switch, whatever the task id is
        const auto LeaveCarAndFlee = [&]{
            return new CTaskComplexLeaveCarAndFlee{
                e->m_Vehicle,
                e->m_Vehicle->GetPosition(),
                e->m_TargetDoor,
                leaveTime
            };
        };
        switch (e->m_TaskId) {
        case TASK_COMPLEX_KILL_CRIMINAL: { // 0x4C17ED
            if (e->m_PedThatEntered->IsPlayer()) {
                return nullptr;
            }
            return new CTaskComplexKillCriminal{ e->m_PedThatEntered };
        }
        case TASK_COMPLEX_DESTROY_CAR: // 0x4C1849
            return new CTaskComplexDestroyCar{ e->m_Vehicle };
        case TASK_COMPLEX_KILL_PED_ON_FOOT: { // 0x4C186A
            if (!IsKillTaskAppropriate(m_Ped, e->m_PedThatEntered, *e)) {
                return LeaveCarAndFlee();
            }
            return new CTaskComplexKillPedOnFoot{ e->m_PedThatEntered };
        }
        case TASK_COMPLEX_SCREAM_IN_CAR_THEN_LEAVE: { // 0x4C1759
            if (e->m_PedThatEntered->IsPlayer() && CTheScripts::IsPlayerOnAMission()) {
                return LeaveCarAndFlee();
            }
            return new CTaskComplexScreamInCarThenLeave{ e->m_Vehicle, e->m_TargetDoor };
        }
        case TASK_COMPLEX_LEAVE_CAR: // 0x4C16CE
            return new CTaskComplexLeaveCar{ e->m_Vehicle, (int32)e->m_TargetDoor, leaveTime, false, true };
        case TASK_COMPLEX_LEAVE_CAR_AND_FLEE: // 0x4C18C9
            return LeaveCarAndFlee();
        case TASK_COMPLEX_LEAVE_CAR_AND_WANDER: // 0x4C1744
            return new CTaskComplexLeaveCarAndWander{ e->m_Vehicle, e->m_TargetDoor, leaveTime, false };
        case TASK_NONE: // 0x4C16F1
            return nullptr;
        default:
            return m_EventResponseTask; // 0x4C18F1: default leaves the response task untouched
        }
    }();
}

// 0x4B9DD0
void CEventHandler::ComputePedFriendResponse(CEventAcquaintancePed* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = [&]() -> CTask* {
        switch (e->m_TaskId) {
        case TASK_COMPLEX_USE_CLOSEST_FREE_SCRIPTED_ATTRACTOR:
            return new CTaskComplexUseClosestFreeScriptedAttractor{};
        case TASK_COMPLEX_USE_CLOSEST_FREE_SCRIPTED_ATTRACTOR_RUN:
            return new CTaskComplexUseClosestFreeScriptedAttractorRun{};
        case TASK_COMPLEX_USE_CLOSEST_FREE_SCRIPTED_ATTRACTOR_SPRINT:
            return new CTaskComplexUseClosestFreeScriptedAttractorSprint{};
        case TASK_COMPLEX_PROSTITUTE_SOLICIT: {
            if (m_Ped->GetTaskManager().Find<CTaskComplexProstituteSolicit>(false)) {
                return nullptr;
            }
            if (m_Ped->bInVehicle) {
                return nullptr;
            }
            return new CTaskComplexProstituteSolicit{e->m_AcquaintancePed};
        }
        case TASK_NONE:
            return nullptr;
        default:
            NOTSA_UNREACHABLE();
            return m_EventResponseTask; // 0x4B9F6D: default leaves the response task untouched
        }
    }();
}

// 0x4B9D40
void CEventHandler::ComputePedSoundQuietResponse(CEventSoundQuiet* e, CTask* tactive, CTask* tsimplest) {
    if (!e->GetSourceEntity()) { // 0x4B9D68: `je 0x4B9DB5` - no source entity leaves the response task untouched (port wrote nullptr)
        return;
    }
    switch (e->m_TaskId) {
    case TASK_NONE:
        m_EventResponseTask = nullptr;
        break;
    case TASK_COMPLEX_INVESTIGATE_DISTURBANCE:
        m_EventResponseTask = new CTaskComplexInvestigateDisturbance{e->m_position, e->GetSourceEntity()};
        break;
    default: // 0x4B9D7D: `jne 0x4B9DB5` - any other task id leaves the response task untouched
        break;
    }
}

// 0x4B9C90
void CEventHandler::ComputePedThreatBadlyLitResponse(CEventAcquaintancePedHateBadlyLit* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = [&]() -> CTask* {
        if (!e->m_AcquaintancePed) {
            return nullptr;
        }
        switch (e->m_TaskId) {
        case TASK_NONE:
            return nullptr;
        case TASK_COMPLEX_INVESTIGATE_DISTURBANCE:
            return new CTaskComplexInvestigateDisturbance{e->m_point, e->m_AcquaintancePed};
        default:
            NOTSA_UNREACHABLE();
            return m_EventResponseTask; // 0x4B9D24: default leaves the response task untouched
        }
    }();
}

// 0x4C19A0
void CEventHandler::ComputePedThreatResponse(CEventAcquaintancePedHate* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = [&]() -> CTask* {
        if (!e->m_AcquaintancePed) {
            return nullptr;
        }
        switch (e->m_TaskId) {
        case TASK_COMPLEX_SEEK_ENTITY_AIMING: // 0x4C215A
            return new CTaskComplexSeekEntityAiming{e->m_AcquaintancePed, 10.f, 5.f};
        case TASK_SMART_FLEE_ENTITY_WALKING: { // 0x4C22D0: the exe stores the task and then writes moveState = 4 (WALK) into it
            const auto task = new CTaskComplexSmartFleeEntity{ e->m_AcquaintancePed, false, 60.f, 1'000'000, 1'000, NOTSA_GLOBAL_EXPR(0xC18CF0, (float), notsa::shared::EntityPosChangeThreshold) };
            task->m_moveState = PEDMOVE_WALK;
            return task;
        }
        case TASK_COMPLEX_KILL_PED_ON_FOOT_TIMED: // 0x4C1E7A [yeah, this is from down below]
        case TASK_COMPLEX_KILL_PED_ON_FOOT: { // 0x4C1D71
            if (IsKillTaskAppropriate(m_Ped, e->m_AcquaintancePed, *e)) {
                return new CTaskComplexKillPedOnFoot{
                    e->m_AcquaintancePed,
                    e->m_TaskId == TASK_COMPLEX_KILL_PED_ON_FOOT ? -1 : 10'000
                };
            }
            if (m_Ped->bWantedByPolice && e->m_AcquaintancePed->IsCop()) {
                return MakeFleeAnyMeansTask(e->m_AcquaintancePed);
            }
            if (!m_Ped->IsInVehicle() || !m_Ped->m_pVehicle->IsDriver(m_Ped)) {
                return new CTaskComplexSmartFleeEntity{ e->m_AcquaintancePed, false, 60.f, 1'000'000, 1'000, NOTSA_GLOBAL_EXPR(0xC18CF0, (float), notsa::shared::EntityPosChangeThreshold) };
            }
            return new CTaskComplexCarDriveMissionFleeScene{m_Ped->m_pVehicle};
        }
        case TASK_SIMPLE_GUN_CTRL: // 0x4C2123
            return new CTaskSimpleGunControl{ 
                e->m_AcquaintancePed,
                {},
                {},
                eGunCommand::NONE,
                1,
                10'000
            };
        case TASK_SIMPLE_GANG_DRIVEBY: {
            // exe 0x4C2164-0x4C21A5: in a vehicle, vehicle != null, the ped is NOT the driver (cmp ped,[veh+0x460]; je null: the PASSENGER shoots), and an active TASK_SIMPLE_CAR_DRIVE (0x2C5) (port: the driver test was inverted and it searched TASK_COMPLEX_CAR_DRIVE)
            if (!m_Ped->IsInVehicle() || !m_Ped->m_pVehicle || m_Ped->m_pVehicle->IsDriver(m_Ped) || !m_Ped->GetTaskManager().FindActiveTaskByType(TASK_SIMPLE_CAR_DRIVE)) {
                return nullptr;
            }
            const auto pedActiveWI = &m_Ped->GetActiveWeapon().GetWeaponInfo(m_Ped);
            if (pedActiveWI->GetFireType() != WEAPON_FIRE_INSTANT_HIT) {
                return nullptr;
            }
            const auto maxFireRange = std::max(pedActiveWI->m_fTargetRange, m_Ped->GetIntelligence()->GetPedFOVRange() + 5.f);
            if ((e->m_AcquaintancePed->GetPosition() - m_Ped->GetPosition()).Magnitude() >= maxFireRange) { // 0x4C225B: CVector::Magnitude vs the range, not the squared compare // out of shooting range
                return nullptr;
            }
            return new CTaskSimpleGangDriveBy{ // 0x4C229B
                e->m_AcquaintancePed,
                nullptr,
                maxFireRange,
                90,
                eDrivebyStyle::AI_ALL_DIRN,
                false
            };
        }
        case TASK_COMPLEX_KILL_PED_ON_FOOT_STEALTH: // 0x4C22C6
          return new CTaskComplexKillPedOnFootStealth{e->m_AcquaintancePed};
        case TASK_COMPLEX_KILL_PED_ON_FOOT_STAND_STILL: { // 0x4C1F5B: like KINDA_STAND_STILL below but sets bStayInSamePlace (bit 21); the port had no case for it
            if (IsKillTaskAppropriate(m_Ped, e->m_AcquaintancePed, *e)) {
                m_Ped->bStayInSamePlace = true;
                return new CTaskComplexKillPedOnFoot{e->m_AcquaintancePed};
            }
            if (m_Ped->bWantedByPolice && e->m_AcquaintancePed->IsCop()) {
                return MakeFleeAnyMeansTask(e->m_AcquaintancePed);
            }
            return new CTaskComplexSmartFleeEntity{ e->m_AcquaintancePed, false, 60.f, 1'000'000, 1'000, NOTSA_GLOBAL_EXPR(0xC18CF0, (float), notsa::shared::EntityPosChangeThreshold) };
        }
        case TASK_COMPLEX_KILL_PED_ON_FOOT_KINDA_STAND_STILL: {
            if (IsKillTaskAppropriate(m_Ped, e->m_AcquaintancePed, *e)) {
                m_Ped->bKindaStayInSamePlace = true;
                return new CTaskComplexKillPedOnFoot{e->m_AcquaintancePed};
            }
            if (m_Ped->bWantedByPolice && e->m_AcquaintancePed->IsCop()) {
                return MakeFleeAnyMeansTask(e->m_AcquaintancePed);
            }
            return new CTaskComplexSmartFleeEntity{ e->m_AcquaintancePed, false, 60.f, 1'000'000, 1'000, NOTSA_GLOBAL_EXPR(0xC18CF0, (float), notsa::shared::EntityPosChangeThreshold) }; // 0x4C20F0
        }
        case TASK_COMPLEX_KILL_PED_AND_REENTER_CAR: // 0x4C1D64
            if (m_Ped->m_pVehicle) {
                return new CTaskComplexSequence{
                    new CTaskComplexKillPedOnFoot{e->m_AcquaintancePed},
                    new CTaskComplexCarDriveWander{m_Ped->m_pVehicle}
                };
            }
            return new CTaskComplexKillPedOnFoot{e->m_AcquaintancePed};
        case TASK_COMPLEX_KILL_CRIMINAL: { // 0x4C1D64
            if (e->m_AcquaintancePed->IsPlayer()) {
                return nullptr;
            }
            return new CTaskComplexKillCriminal{e->m_AcquaintancePed, true};
        }
        case TASK_COMPLEX_FLEE_ANY_MEANS: // 0x4C19D3
            return MakeFleeAnyMeansTask(e->m_AcquaintancePed);
        case TASK_COMPLEX_SEQUENCE: {
            const auto seqIdx = m_Ped->GetIntelligence()->m_NextEventResponseSequence;
            if (seqIdx < 0) {
                return nullptr;
            }
            const auto seq = &CTaskSequences::ms_taskSequence[seqIdx];
            if (!seq->m_Tasks[0]) {
                return nullptr;
            }
            return new CTaskComplexUseSequence{seqIdx};
        }
        case TASK_COMPLEX_USE_CLOSEST_FREE_SCRIPTED_ATTRACTOR:
            return new CTaskComplexUseClosestFreeScriptedAttractor{};
        case TASK_COMPLEX_USE_CLOSEST_FREE_SCRIPTED_ATTRACTOR_RUN:
            return new CTaskComplexUseClosestFreeScriptedAttractorRun{};
        case TASK_COMPLEX_USE_CLOSEST_FREE_SCRIPTED_ATTRACTOR_SPRINT:
            return new CTaskComplexUseClosestFreeScriptedAttractorSprint{};
        case TASK_SIMPLE_COWER:
            return new CTaskSimpleCower{};
        case TASK_SIMPLE_HANDS_UP: // 0x4C1B39
            return new CTaskSimpleHandsUp{5'000};
        case TASK_COMPLEX_FLEE_ENTITY: // 0x4C1CEA: a plain CTaskComplexFleeEntity (ctor defaults), no wanted/cop test (the port built a smart flee task)
            return new CTaskComplexFleeEntity{ e->m_AcquaintancePed, false };
        case TASK_COMPLEX_SMART_FLEE_ENTITY: { // 0x4C1C4B
            if (m_Ped->bWantedByPolice && e->m_AcquaintancePed->IsCop()) { // 0x4C1C4B..0x4C1C78: wanted + cop => the flee-any-means task (jmp 0x4C206A); the port had the two arms swapped
                return MakeFleeAnyMeansTask(e->m_AcquaintancePed);
            }
            const auto task = new CTaskComplexSmartFleeEntity{ e->m_AcquaintancePed, false, fSafeDistance, 1'000'000, 1'000, NOTSA_GLOBAL_EXPR(0xC18CF0, (float), notsa::shared::EntityPosChangeThreshold) }; // 0x4C1C97
            if (e->GetEventType() == EVENT_ACQUAINTANCE_PED_DISLIKE) { // 0x4C1CCF: the event's type == 37 => walk (task+0x30 = 4), else the ctor default
                task->m_moveState = PEDMOVE_WALK;
            }
            return task;
        }
        case TASK_SIMPLE_DUCK_FOREVER: // 0x4C1B5E
            return new CTaskSimpleDuck{DUCK_STANDALONE, 0x967Fu};
        case TASK_SIMPLE_DUCK: { // 0x4C1BA1
            if (m_Ped->GetIntelligence()->GetTaskDuck()) {
                return m_EventResponseTask; // 0x4C1BA8: jumps to the epilogue, the response is left untouched (the port handed out the live duck task)
            }
            return new CTaskSimpleDuck{DUCK_STANDALONE, 5'000};
        }
        case TASK_COMPLEX_LEAVE_CAR: // 0x4C1BE0: only when the ped has a vehicle and bInVehicle is set, else the response is left untouched
            if (!m_Ped->IsInVehicle()) {
                return m_EventResponseTask;
            }
            return new CTaskComplexLeaveCar{m_Ped->m_pVehicle, 0, 0, false, 1};
        case TASK_NONE:
            return nullptr;
        default:
            NOTSA_UNREACHABLE();
            return m_EventResponseTask; // 0x4C241D: default leaves the response task untouched
        }
    }();
}

// 0x4C1910
void CEventHandler::ComputePedToChaseResponse(CEventPedToChase* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = [&]() -> CTask* {
        if (!e->m_ped) {
            return nullptr;
        }
        return new CTaskComplexSeekEntity<>{
            e->m_ped,
            30'000,
            1'000,
            1.f,
            2.f,
            2.f,
            true,
            true
        };
    }();
}

// 0x4B9B50
void CEventHandler::ComputePedToFleeResponse(CEventPedToFlee* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = [&]() -> CTask* {
        if (!e->m_ped) {
            return nullptr;
        }
        m_Ped->Say(CTX_GLOBAL_CRIMINAL_PLEAD);
        return new CTaskComplexSmartFleeEntity{ e->m_ped, true, 100.f, -1, 1'000, NOTSA_GLOBAL_EXPR(0xC18CF0, (float), notsa::shared::EntityPosChangeThreshold) };
    }();
}

// 0x4BF9B0
void CEventHandler::ComputePersonalityResponseToDamage(CEventDamage* e, CPed* src) {
    // 0x4BFEBC: FLEE_ANY_MEANS / FLEE_ENTITY / SMART_FLEE_ENTITY store the task and THEN say "run from fight" (even if the allocation failed)
    bool bSayRunFromFight{};
    const auto MakeFleeAnyMeans = [&] { // 0x4BFC92 etc: ctor(src, true, [0xC18CEC] = 60, [0x86F674], [0x86F684], [0x86F688], [0x86F68C], [0x86F678], [0xC18CF0])
        return MakeFleeAnyMeansTask(src);
    };
    const auto MakeSmartFlee = [&] { // 0x4BFCF0 etc: ctor(src, false, [0xC18CEC] = 60, [0x86F674], [0x86F678], [0xC18CF0])
        return new CTaskComplexSmartFleeEntity{ src, false, 60.f, 1'000'000, 1'000, NOTSA_GLOBAL_EXPR(0xC18CF0, (float), notsa::shared::EntityPosChangeThreshold) };
    };
    m_EventResponseTask = [&]() -> CTask* {
        switch (e->m_TaskId) {
        case TASK_COMPLEX_KILL_PED_ON_FOOT_STEALTH: // 0x4BFFAB
            return new CTaskComplexKillPedOnFootStealth{src};
        case TASK_COMPLEX_KILL_CRIMINAL: { // 0x4BFF11
            if (src->IsPlayer()) {
                return nullptr;
            }
            if (IsKillTaskAppropriate(m_Ped, src, *e)) {
                return new CTaskComplexKillCriminal{src, false};
            }
            return MakeSmartFlee();
        }
        case TASK_COMPLEX_KILL_PED_ON_FOOT: { // 0x4BFFDA
            // I've copy pasted this piece of code at least 3 times now
            if (IsKillTaskAppropriate(m_Ped, src, *e)) {
                return new CTaskComplexKillPedOnFoot{src};
            }
            if (m_Ped->bWantedByPolice && src->IsCop()) {
                return MakeFleeAnyMeans();
            }
            if (!m_Ped->IsInVehicle() || !m_Ped->m_pVehicle->IsDriver(m_Ped)) {
                return MakeSmartFlee();
            }
            return new CTaskComplexCarDriveMissionFleeScene{m_Ped->m_pVehicle};
        }
        case TASK_COMPLEX_FLEE_ANY_MEANS: // 0x4BFE5F
            bSayRunFromFight = true;
            return MakeFleeAnyMeans();
        case TASK_COMPLEX_SMART_FLEE_ENTITY: { // 0x4BFC58
            bSayRunFromFight = true;
            if (m_Ped->bWantedByPolice && src->IsCop()) {
                return MakeFleeAnyMeans();
            }
            return MakeSmartFlee();
        }
        case TASK_COMPLEX_FLEE_ENTITY: { // 0x4BFD1B: NO IsCop test here, and the non-wanted arm is a plain CTaskComplexFleeEntity
            bSayRunFromFight = true;
            if (m_Ped->bWantedByPolice) {
                return MakeFleeAnyMeans();
            }
            // ctor(src, false, [0xC18CE4], [0x86F660], [0x86F664], [0x86F668] = 1.0f): the defaults
            return new CTaskComplexFleeEntity{src, false};
        }
        case TASK_COMPLEX_CAR_DRIVE_MISSION_KILL_PED: { // 0x4BFDD7
            if (m_Ped->IsInVehicle()) {
                return new CTaskComplexCarDriveMissionKillPed{m_Ped->m_pVehicle, src};
            }
            return new CTaskComplexKillPedOnFoot{src};
        }
        case TASK_COMPLEX_CAR_DRIVE_MISSION_FLEE_SCENE: { // 0x4BFB79: raw [ped+0x58C] (no bInVehicle test), then the KILL_PED_ON_FOOT flee tail
            if (m_Ped->m_pVehicle && m_Ped->m_pVehicle->IsDriver(m_Ped)) {
                return new CTaskComplexCarDriveMissionFleeScene{m_Ped->m_pVehicle};
            }
            if (m_Ped->bWantedByPolice && src->IsCop()) {
                return MakeFleeAnyMeans();
            }
            return MakeSmartFlee();
        }
        case TASK_COMPLEX_DIVE_FROM_ATTACHED_ENTITY_AND_GET_UP: // 0x4BFAC0
            return new CTaskComplexDiveFromAttachedEntityAndGetUp{};
        case TASK_SIMPLE_DUCK_FOREVER: // 0x4BFAEC
            return new CTaskSimpleDuck{DUCK_STANDALONE, 0xE0FF};
        case TASK_SIMPLE_DUCK: { // 0x4BFB1F
            if (m_Ped->GetIntelligence()->GetTaskDuck()) {
                return m_EventResponseTask; // 0x4BFB30: jumps to the epilogue, the response is left untouched (the port used to hand out the live duck task)
            }
            return new CTaskSimpleDuck{DUCK_STANDALONE, CGeneral::GetRandomNumberInRange<uint16>(2'000, 5'000)};
        }
        case TASK_COMPLEX_USE_CLOSEST_FREE_SCRIPTED_ATTRACTOR:
            return new CTaskComplexUseClosestFreeScriptedAttractor{};
        case TASK_COMPLEX_USE_CLOSEST_FREE_SCRIPTED_ATTRACTOR_RUN:
            return new CTaskComplexUseClosestFreeScriptedAttractorRun{};
        case TASK_COMPLEX_USE_CLOSEST_FREE_SCRIPTED_ATTRACTOR_SPRINT:
            return new CTaskComplexUseClosestFreeScriptedAttractorSprint{};
        case TASK_SIMPLE_BE_DAMAGED: // 0x4BFA10
        case TASK_NONE:
            return nullptr;
        default:
            return m_EventResponseTask; // 0x4C0100: unknown ids leave the response task untouched
        }
    }();
    if (bSayRunFromFight) {
        m_Ped->Say(CTX_GLOBAL_RUN_FROM_FIGHT); // 0x4BFEDB: Say(0xB2)
    }
}

// 0x4B8CE0
void CEventHandler::ComputePlayerCollisionWithPedResponse(CEventPlayerCollisionWithPed* e, CTask* tactive, CTask* tsimplest) {
    std::tie(m_EventResponseTask, m_SayTask) = [&]() -> std::pair<CTask*, CTask*> {
        const auto plyr = m_Ped->AsPlayer();
        if (!e->m_victim) {
            return {nullptr, nullptr};
        }

        if (e->m_victim->GetTaskManager().GetActiveTaskAs<CTaskComplexFollowLeaderInFormation>()) { // 0x4B8DAE - Moved here to be able to early out
            return {nullptr, new CTaskSimpleSay{CTX_GLOBAL_BUMP}};
        }

        const auto victimToPlayer = (e->m_victim->GetPosition() - plyr->GetPosition());
        // exe 0x4B8D2C: dot products are summed z, y, x; "in front" is !(dot < 0), "behind victim" is dot <= 0 (differs from signbit at +-0)
        const auto DotZYX = [&](const CVector& d) {
            return (victimToPlayer.z * d.z + victimToPlayer.y * d.y) + victimToPlayer.x * d.x;
        };
        const auto isCollisionInFrontOfPlayer = DotZYX(plyr->GetForward()) >= 0.0f;
        const auto isCollisionBehindVictim    = DotZYX(e->m_victim->GetForward()) <= 0.0f;

        // The exe always makes the player look at the victim (never the other way round)
        const auto DoLookAt = [&](int32 time) {
            g_ikChainMan.LookAt(
                "CompPlayerCollPedResp",
                plyr,
                e->m_victim,
                time,
                BONE_HEAD,
                nullptr,
                true,
                0.25f,
                500,
                3,
                false
            );
        };

        if (e->m_movestate == PEDMOVE_WALK) { // 0x4B8DF1
            if (e->m_victimMoveState == PEDMOVE_WALK) { // Both peds were walking (0x4B8DFF)
                if (isCollisionInFrontOfPlayer) { // 0x4B8E05: look + say, no annoy
                    DoLookAt(2000);
                    return {nullptr, new CTaskSimpleSay{CTX_GLOBAL_BUMP}};
                }
                if (isCollisionBehindVictim) { // 0x4B8E59: look + say + annoy
                    DoLookAt(2000);
                    plyr->AnnoyPlayerPed(false);
                    return {nullptr, new CTaskSimpleSay{CTX_GLOBAL_BUMP}};
                }
            }
            // 0x4B8FCD: ms is WALK, so the (ms == SPRINT) test there never passes
        } else if (!notsa::contains({PEDMOVE_RUN, PEDMOVE_SPRINT}, e->GetMoveState()) || !notsa::contains({PEDMOVE_WALK, PEDMOVE_RUN, PEDMOVE_SPRINT}, e->GetVictimMoveState())) { // 0x4B8EDC
            if (notsa::contains({PEDMOVE_NONE, PEDMOVE_STILL}, e->GetMoveState()) && notsa::contains({PEDMOVE_WALK, PEDMOVE_RUN, PEDMOVE_SPRINT}, e->GetVictimMoveState()) && isCollisionBehindVictim) { // 0x4B8EFE: ms is NONE or STILL
                const auto hitSide = CPedGeometryAnalyser::ComputePedHitSide(*e->m_victim, *plyr);
                CTask* const response = e->m_victimMoveState != PEDMOVE_WALK
                    ? new CTaskComplexHitResponse{(eDirection)hitSide}
                    : nullptr;
                const auto say = new CTaskSimpleSay{CTX_GLOBAL_BUMP};
                DoLookAt(2'000);
                plyr->AnnoyPlayerPed(false); // 0x4B8FBA falls through to 0x4B9282
                return {response, say};
            } else if (notsa::contains({PEDMOVE_RUN, PEDMOVE_SPRINT}, e->GetMoveState())) { // 0x4B8FBF
                if (notsa::contains({PEDMOVE_NONE, PEDMOVE_STILL}, e->GetVictimMoveState()) && isCollisionInFrontOfPlayer && e->GetMoveState() == PEDMOVE_SPRINT) { // 0x4B8FCD
                    DoLookAt(1'000); // exe: 0x3E8
                    return {nullptr, new CTaskSimpleSay{CTX_GLOBAL_BUMP}};
                }
            }
        } else if (!isCollisionInFrontOfPlayer) { // 0x4B921D
            if (isCollisionBehindVictim) {
                const auto say = new CTaskSimpleSay{CTX_GLOBAL_BUMP};
                DoLookAt(2'000);
                plyr->AnnoyPlayerPed(false);
                return {nullptr, say};
            }
        } else if (!isCollisionBehindVictim) { // 0x4B91BA: look + say, no annoy
            const auto say = new CTaskSimpleSay{CTX_GLOBAL_BUMP};
            DoLookAt(2'000);
            return {nullptr, say};
        } else { // 0x4B9065: in front of the player and behind the victim
            const auto plyrWeak = plyr->m_pStats->m_fDefendWeakness;
            const auto victWeak = e->m_victim->m_pStats->m_fDefendWeakness;
            // 0x4B9073..0x4B90A4: FallAndGetUp iff victim is not walking and plyr > 1.5 and (victim <= 1.5 or plyr > victim)
            if (e->m_victimMoveState != PEDMOVE_WALK && plyrWeak > 1.5f && (victWeak <= 1.5f || plyrWeak > victWeak)) {
                const auto plyrHitSide = CPedGeometryAnalyser::ComputePedHitSide(*e->m_victim, *plyr);
                plyr->AnnoyPlayerPed(false);
                return {new CTaskComplexFallAndGetUp{plyrHitSide, false}, nullptr};
            }
            // 0x4B90A6
            const auto say = new CTaskSimpleSay{CTX_GLOBAL_BUMP};
            DoLookAt(2'000);
            CTask* response = nullptr;
            if (e->m_movestate == PEDMOVE_SPRINT) { // 0x4B9167
                response = new CTaskComplexHitResponse{(eDirection)CPedGeometryAnalyser::ComputePedHitSide(*e->m_victim, *plyr)};
            }
            plyr->AnnoyPlayerPed(false);
            return {response, say};
        }
        return {nullptr, nullptr};
    }();
}

// 0x4BB280
void CEventHandler::ComputePlayerWantedLevelResponse(CEvent* e, CTask* tactive, CTask* tsimplest) {
    // 0x4BB2A0: the exe does create the task (new CTaskComplexPolicePursuit) and stores it as the response, no event type check
    m_EventResponseTask = new CTaskComplexPolicePursuit{};
}

// 0x4C2610
void CEventHandler::ComputePotentialPedCollideResponse(CEventPotentialWalkIntoPed* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = [&]() -> CTask* {
        if (!e->m_ped) {
            return nullptr;
        }
        const auto moveState = tsimplest && CTask::IsGoToTask(tsimplest)
            ? e->m_moveState
            : PEDMOVE_WALK;
        switch (e->m_TaskId) {
        case TASK_NONE: // 0x4C281B
            return nullptr;
        case TASK_COMPLEX_AVOID_OTHER_PED_WHILE_WANDERING: { // 0x4C2707
            const auto tGangFollower = m_Ped->GetTaskManager().Find<CTaskComplexGangFollower>();
            const auto wanderingMoveState = [&]{
                if (moveState <= PEDMOVE_WALK) {
                    return moveState;
                }
                if (!tGangFollower || !tGangFollower->m_Leader) {
                    return moveState;
                }
                const auto gangLeader = tGangFollower->m_Leader;
                const auto leaderMoveState = gangLeader->IsPlayer()
                    ? gangLeader->m_nMoveState
                    : gangLeader->GetIntelligence()->GetMoveStateFromGoToTask();
                if (leaderMoveState >= PEDMOVE_RUN) {
                    return moveState;
                }
                const auto tSeekEntity = m_Ped->GetTaskManager().Find<CTaskComplexSeekEntity<>>();
                if (!tSeekEntity) {
                    return moveState;
                }
                const auto pedToLeaderDistSq = (gangLeader->GetPosition() - m_Ped->GetPosition()).SquaredMagnitude();
#ifdef FIX_BUGS // Can't do substraction and shit with squared values, it won't work too well
                if (std::sqrt(pedToLeaderDistSq) - tSeekEntity->GetMoveStateRadius() < tSeekEntity->GetMoveStateRadius()) {
#else
                if (pedToLeaderDistSq - sq(tSeekEntity->GetMoveStateRadius()) < sq(tSeekEntity->GetMoveStateRadius())) {
#endif
                    return PEDMOVE_WALK;
                }
                return moveState;
            }();
            return new CTaskComplexAvoidOtherPedWhileWandering{e->m_ped, e->m_targetPoint, wanderingMoveState, tGangFollower != nullptr};
        }
        case TASK_COMPLEX_PARTNER_SHOVE:
            return new CTaskComplexPartnerShove{
                "CompPotPedCollResp",
                e->m_ped,
                true,
                0.5f,
                1,
                {}
            };
        default:
            NOTSA_UNREACHABLE();
            return m_EventResponseTask; // 0x4C281E: default leaves the response task untouched
        }
    }();  
}

// 0x4BBCD0
void CEventHandler::ComputePotentialWalkIntoFireResponse(CEventPotentialWalkIntoFire* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = [&]() -> CTask* {
        if (!tsimplest || !CTask::IsGoToTask(tsimplest)) {
            return nullptr;
        }
        switch (e->m_TaskId) {
        case TASK_COMPLEX_SMART_FLEE_POINT:
            return new CTaskComplexSmartFleePoint{e->m_firePos, false, 60.f, 1'000'000};
        case TASK_COMPLEX_WALK_ROUND_FIRE:
            return new CTaskComplexWalkRoundFire{
                e->m_moveState,
                e->m_firePos,
                e->m_radius,
                static_cast<CTaskSimpleGoTo*>(tsimplest)->m_vecTargetPoint
            };
        case TASK_COMPLEX_FLEE_POINT:
            return new CTaskComplexFleePoint{e->m_firePos, false, 60.f, 1'000'000};
        case TASK_NONE:
            return nullptr;
        default:
            NOTSA_UNREACHABLE();
            return m_EventResponseTask; // 0x4BBE0E: default leaves the response task untouched
        }
    }();
}

// 0x4BAA30
void CEventHandler::ComputeReallyLowHealthResponse(CEventHealthReallyLow* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = [&]() -> CTask* {
        switch (e->m_TaskId) {
        case TASK_COMPLEX_DIVE_FROM_ATTACHED_ENTITY_AND_GET_UP:
            return new CTaskComplexDiveFromAttachedEntityAndGetUp{0};
        case TASK_NONE:
            return nullptr;
        default:
            NOTSA_UNREACHABLE();
            return m_EventResponseTask; // 0x4BAAB4: default leaves the response task untouched
        }
    }();    
}

// 0x4B97B0
void CEventHandler::ComputeReviveResponse(CEventRevived* e, CTask* tactive, CTask* tsimplest) {
    std::tie(m_EventResponseTask, m_SayTask) = [&]() -> std::pair<CTask*, CTask*> {
        m_Ped->m_fHealth                = 100.f;
        m_Ped->SetUsesCollision(true);
        m_Ped->bKnockedUpIntoAir        = false;
        m_Ped->bKnockedOffBike          = false;
        m_Ped->bKilledByStealth         = false;
        m_Ped->physicalFlags.bRenderScorched = false;

        m_Ped->SetPedState(PEDSTATE_IDLE);
        m_Ped->RestartNonPartialAnims();

        // 0x4B981A..0x4B988F: both response tasks are allocated BEFORE the default wander task
        const auto getUp = new CTaskComplexGetUpAndStandStill{};
        const auto say   = new CTaskSimpleSay{CTX_GLOBAL_SAVED};

        const auto tm = &m_Ped->GetTaskManager();
        if (!tm->GetTaskPrimary(TASK_PRIMARY_DEFAULT) && !tm->GetTaskPrimary(TASK_PRIMARY_PRIMARY)) {
            tm->SetTask(
                CTaskComplexWander::GetWanderTaskByPedType(m_Ped),
                TASK_PRIMARY_DEFAULT // 0x4B98B6: push 4 = DEFAULT (the port stored it in PRIMARY)
            );
        }

        return { getUp, say };
    }();
}

// 0x4BA7C0
void CEventHandler::ComputeScriptCommandResponse(CEventScriptCommand* e, CTask* tactive, CTask* tsimplest) {
    const auto tm = &m_Ped->GetTaskManager();
    const auto taskIdx = e->m_primaryTaskIndex == TASK_PRIMARY_PRIMARY
        ? TASK_PRIMARY_PRIMARY
        : TASK_PRIMARY_DEFAULT;
    const auto t = tm->GetTaskPrimary(taskIdx);
    if (t && !t->MakeAbortable(m_Ped, ABORT_PRIORITY_URGENT, e)) {
        t->MakeAbortable(m_Ped, ABORT_PRIORITY_LEISURE, e);
        const auto ce = static_cast<CEventScriptCommand*>(m_Ped->GetEventGroup().Add(e));
        if (const auto tr = CPedScriptedTaskRecord::GetRecordAssociatedWithEvent(e)) {
            tr->AssociateWithEvent(ce);
        }
    } else {
        const auto ct = e->CloneScriptTask();
        tm->ClearTaskEventResponse();
        tm->SetTask(ct, taskIdx, true);
        if (const auto tr = CPedScriptedTaskRecord::GetRecordAssociatedWithEvent(e)) {
            tr->AssociateWithTask(ct);
        }
    }
}

// 0x4BC050
void CEventHandler::ComputeSeenCopResponse(CEventSeenCop* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = [&]() -> CTask* {
        if (!e->m_AcquaintancePed) {
            return nullptr;
        }
        switch (e->m_TaskId) {
        case TASK_FINISHED:
            return nullptr;
        case TASK_COMPLEX_SMART_FLEE_ENTITY:
            return new CTaskComplexSmartFleeEntity{ e->m_AcquaintancePed, false, 60.f, 1'000'000, 1'000, NOTSA_GLOBAL_EXPR(0xC18CF0, (float), notsa::shared::EntityPosChangeThreshold) };
        case TASK_COMPLEX_KILL_PED_ON_FOOT:
            return new CTaskComplexKillPedOnFoot{ e->m_AcquaintancePed };
        default:
            NOTSA_UNREACHABLE();
            return m_EventResponseTask; // 0x4BC13C: default leaves the response task untouched
        }
    }();
}

// 0x4C35F0
void CEventHandler::ComputeSeenPanickedPedResponse(CEventSeenPanickedPed* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = [&]() -> CTask* {
        const auto thisEventSrc = e->GetSourceEntity();
        if (!thisEventSrc) {
            return nullptr;
        }
        // 0x4C3618: the history is the one of the *source* ped (e->m_ped, via its intelligence), not of this handler
        const auto currEvnt = e->m_ped->GetEventHandlerHistory().GetCurrentEvent();
        if (!currEvnt) {
            return nullptr;
        }
        const auto currEvntSrc = currEvnt->GetSourceEntity();
        if (!currEvntSrc) {
            return nullptr;
        }
        switch (e->m_TaskId) {
        case TASK_SIMPLE_DUCK_FOREVER:
            return new CTaskSimpleDuck{ DUCK_STANDALONE, 57599u, -1 };
        case TASK_COMPLEX_FLEE_ENTITY:
            return new CTaskComplexFleeEntity{ currEvntSrc, true, 45.f };
        case TASK_COMPLEX_SMART_FLEE_ENTITY:
            return new CTaskComplexSmartFleeEntity{ currEvntSrc, true /* 0x4C36A5 scream */, 45.f, 1'000'000, 1'000, NOTSA_GLOBAL_EXPR(0xC18CF0, (float), notsa::shared::EntityPosChangeThreshold) };
        default:
            NOTSA_UNREACHABLE();
            return m_EventResponseTask; // 0x4C3722: default leaves the response task untouched
        }
    }();
}

// 0x4B99F0
void CEventHandler::ComputeSexyPedResponse(CEventSexyPed* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = [&]() -> CTask* {
        if (!e->m_SexyPed) {
            return nullptr;
        }
        switch (e->m_TaskId) {
        case TASK_NONE:
            return nullptr;
        case TASK_COMPLEX_GANG_HASSLE_PED:
            return new CTaskGangHasslePed{ e->m_SexyPed, 0, 10'000, 30'000 };
        default:
            NOTSA_UNREACHABLE();
            return m_EventResponseTask; // 0x4B9A89: default leaves the response task untouched
        }
    }();
}

// 0x4B9AA0
void CEventHandler::ComputeSexyVehicleResponse(CEventSexyVehicle* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = [&]() -> CTask* {
        if (!e->m_vehicle) {
            return nullptr;
        }
        g_InterestingEvents.Add(CInterestingEvents::EType::INTERESTING_EVENT_8, e->m_vehicle);
        g_ikChainMan.LookAt("CompSexyVhclResp", m_Ped, e->m_vehicle, 5000, BONE_UNKNOWN, nullptr, true, 0.25f, 500, 3, false);
        return new CTaskSimpleStandStill(5000, false, false, 8.0f);
    }();
}

// 0x4BC710
void CEventHandler::ComputeShotFiredResponse(CEventGunShot* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = [&]() -> CTask* {
        if (!e->m_firedBy) {
            return nullptr;
        }
        const auto firedByPed = e->m_firedBy->GetIsTypePed()
            ? e->m_firedBy->AsPed()
            : nullptr;
        switch (e->m_TaskId) {
        case TASK_COMPLEX_TURN_TO_FACE_ENTITY: // 0x4BCAE4
            return new CTaskComplexTurnToFaceEntityOrCoord{e->m_firedBy, 0.5f};
        case TASK_COMPLEX_KILL_PED_ON_FOOT: { // 0x4BC8F6
            if (!firedByPed || firedByPed->m_nPedType == m_Ped->m_nPedType) {
                return nullptr;
            }
            if (IsKillTaskAppropriate(m_Ped, firedByPed, *e)) {
                return new CTaskComplexKillPedOnFoot{firedByPed}; // 0x4BC950
            }
            if (m_Ped->IsInVehicle()) {
                if (m_Ped->m_pVehicle->IsDriver(m_Ped)) {
                    return new CTaskComplexCarDriveMissionFleeScene{ m_Ped->m_pVehicle }; // 0x4BC997
                }
                if (m_Ped->m_pVehicle->m_pDriver) {
                    return nullptr; // 0x4BC9CC
                }
            }
            return new CTaskComplexSmartFleeEntity{ e->m_firedBy, false, 60.f, 1'000'000, 1'000, NOTSA_GLOBAL_EXPR(0xC18CF0, (float), notsa::shared::EntityPosChangeThreshold) };
        }
        case TASK_COMPLEX_KILL_PED_ON_FOOT_STEALTH: // 0x4BCB16
            return new CTaskComplexKillPedOnFootStealth{ firedByPed };
        case TASK_COMPLEX_KILL_CRIMINAL: { // 0x4BCA16
            if (!firedByPed || firedByPed->m_nPedType == m_Ped->m_nPedType || firedByPed->IsPlayer()) {
                return nullptr;
            }
            if (IsKillTaskAppropriate(m_Ped, firedByPed, *e)) { // 0x4BCA51 - Inverted
                return new CTaskComplexKillCriminal{ firedByPed, false }; // 0x4BCA7F
            }
            const auto task = new CTaskComplexSmartFleeEntity{ e->m_firedBy, false, 60.f, 1'000'000, 1'000, NOTSA_GLOBAL_EXPR(0xC18CF0, (float), notsa::shared::EntityPosChangeThreshold) };
            task->m_moveState = PEDMOVE_WALK; // 0x4BCACB: the exe writes moveState = 4 (WALK) into the new task
            return task;
        }
        case TASK_COMPLEX_SMART_FLEE_ENTITY: // 0x4BC8CE
            return new CTaskComplexSmartFleeEntity{ e->m_firedBy, true, 60.f, 1'000'000, 1'000, NOTSA_GLOBAL_EXPR(0xC18CF0, (float), notsa::shared::EntityPosChangeThreshold) };
        case TASK_COMPLEX_CAR_DRIVE_MISSION_FLEE_SCENE: { // 0x4BC7EB
            const auto v = m_Ped->m_pVehicle;
            if (v && v->IsDriver(m_Ped)) {
                return new CTaskComplexCarDriveMissionFleeScene{ v }; // 0x4BC835
            }
            return new CTaskComplexSmartFleeEntity{ v, false, 60.f, 1'000'000, 1'000, NOTSA_GLOBAL_EXPR(0xC18CF0, (float), notsa::shared::EntityPosChangeThreshold) }; // 0x4BC885
        }
        case TASK_SIMPLE_DUCK_FOREVER:
            return new CTaskSimpleDuck{ DUCK_STANDALONE, 0x967Fu, -1 };
        case TASK_NONE:
            return nullptr;
        case TASK_SIMPLE_DUCK: {
            if (m_Ped->GetIntelligence()->GetTaskDuck(true)) { // 0x4BC785: already ducking => the response is left untouched; otherwise a 3000 ms duck (the port had the two arms swapped)
                return m_EventResponseTask;
            }
            return new CTaskSimpleDuck{ DUCK_STANDALONE, 3000, -1 };
        }
        default:
            NOTSA_UNREACHABLE();
            return m_EventResponseTask; // 0x4BCB3D: default leaves the response task untouched
        }
    }();
}

// 0x4BBE30
void CEventHandler::ComputeShotFiredWhizzedByResponse(CEventGunShotWhizzedBy* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = [&]() -> CTask* {
        const auto esrc = e->GetSourceEntity();
        if (!esrc) {
            return m_EventResponseTask; // 0x4BBE5B: je 0x4BBE94, the response task is left untouched
        }
        switch (e->m_TaskId) {
        case TASK_NONE:
            return nullptr; // 0x4BBE91
        case TASK_SIMPLE_DUCK_WHILE_SHOTS_WHIZZING: { // 0x4BBE68
            // 0x4BBE6A: a duck task only counts when its shot-whizzing counter is >= 0, otherwise the next source / a new duck is tried
            const auto TryRestartDuck = [this](CTaskSimpleDuck* tDuck) {
                if (tDuck && tDuck->m_ShotWhizzingCounter >= 0) {
                    tDuck->RestartTask(m_Ped);
                    return true;
                }
                return false;
            };

            if (TryRestartDuck(notsa::dyn_cast_if_present<CTaskSimpleDuck>(tsimplest))) {
                return nullptr;
            }

            if (TryRestartDuck(m_Ped->GetIntelligence()->GetTaskDuck())) {
                return nullptr;
            }

            return new CTaskSimpleDuck{ DUCK_STANDALONE_WEAPON_CROUCH, CGeneral::GetRandomNumberInRange<uint16>(3'000, 5'000), 1'000 };
        }
        default:
            return m_EventResponseTask; // 0x4BBE94: any other task id leaves the response task untouched
        }
    }();
}

// 0x4BB050
void CEventHandler::ComputeSignalAtPedResponse(CEventSignalAtPed* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = [&]() -> CTask* {
        return new CTaskComplexSignalAtPed{ e->m_SignalAt, e->m_InitialPause, e->m_bPlayAnimAtEnd };
    }();
}

// 0x4BB800
void CEventHandler::ComputeSpecialResponse(CEventSpecial* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = [&]() -> CTask* {
        switch (e->m_TaskId) {
        case TASK_COMPLEX_KILL_PED_ON_FOOT:
            return new CTaskComplexKillPedOnFoot{ FindPlayerPed() }; // 0x4BBB0F
        case TASK_COMPLEX_SMART_FLEE_ENTITY:
            return new CTaskComplexSmartFleeEntity{ FindPlayerPed(), false, 60.f, 1'000'000, 1'000, NOTSA_GLOBAL_EXPR(0xC18CF0, (float), notsa::shared::EntityPosChangeThreshold) }; // 0x4BBA54
        case TASK_COMPLEX_SMART_FLEE_POINT:
            return new CTaskComplexSmartFleePoint{ FindPlayerPed()->GetPosition(), false, 1000.f, 100'000 }; // 0x4BBAA6
        case TASK_COMPLEX_CAR_DRIVE_MISSION_FLEE_SCENE:
            return new CTaskComplexCarDriveMissionFleeScene{nullptr}; // 0x4BBAD2 - Makes no sense
        case TASK_COMPLEX_ARREST_PED:
            return new CTaskComplexArrestPed{ FindPlayerPed() }; // 0x4BBB65
        case TASK_COMPLEX_USE_CLOSEST_FREE_SCRIPTED_ATTRACTOR:
            return new CTaskComplexUseClosestFreeScriptedAttractor{};
        case TASK_COMPLEX_USE_CLOSEST_FREE_SCRIPTED_ATTRACTOR_RUN:
            return new CTaskComplexUseClosestFreeScriptedAttractorRun{};
        case TASK_COMPLEX_USE_CLOSEST_FREE_SCRIPTED_ATTRACTOR_SPRINT:
            return new CTaskComplexUseClosestFreeScriptedAttractorSprint{};
        case TASK_COMPLEX_LEAVE_CAR_AND_WANDER: {
            if (const auto v = m_Ped->m_pVehicle) {
                return new CTaskComplexLeaveCarAndWander{ v }; // 0x4BB9D7
            }
            return nullptr;
        }
        case TASK_COMPLEX_LEAVE_CAR: {
            if (const auto v = m_Ped->m_pVehicle) {
                return new CTaskComplexLeaveCar{ v, TARGET_DOOR_FRONT_LEFT, 0, true, false }; // 0x4BB98E
            }
            return nullptr;
        }
        case TASK_COMPLEX_LEAVE_CAR_AND_FLEE: {
            if (const auto v = m_Ped->m_pVehicle) {
                return new CTaskComplexLeaveCarAndFlee{ v, FindPlayerPed()->GetPosition(), TARGET_DOOR_FRONT_LEFT, 0, false }; // 0x4BB98E
            }
            return nullptr;
        }
        case TASK_NONE:                      // 0x4BB83F (id 0xC8) -> 0x4BBB22: `[this+0x24] = 0`, return
        case TASK_COMPLEX_KILL_CRIMINAL:     // 0x4BBB1D (id 0x451) -> 0x4BBB22: same
            return nullptr;
        default:
            NOTSA_UNREACHABLE();
            return m_EventResponseTask; // 0x4BBB71: default leaves the response task untouched
        }
    }();
}

// 0x4BD6A0
void CEventHandler::ComputeVehicleCollisionResponse(CEventVehicleCollision* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = [&]() -> CTask* {
        if (!e->m_vehicle) {
            return m_EventResponseTask; // 0x4BD6C6: left untouched
        }

        m_Ped->bPushedAlongByCar = false;

        if (e->m_evadeType == VEHICLE_EVADE_BY_HITSIDE) {
            return new CTaskComplexEvasiveStep{e->m_vehicle, CTaskComplexHitPedWithCar::ComputeEvasiveStepMoveDir(m_Ped, e->m_vehicle)}; // 0x4BD74A
        }

        const auto IncrementAngerIfPlayerIsDriver = [&]() {
            if (const auto d = e->m_vehicle->m_pDriver) {
                if (d->IsPlayer()) {
                    d->GetIntelligence()->IncrementAngerAtPlayer(2);
                }
            }
        };

        // 0x4BD6E0..0x4BD711: the speed is (float)sqrt(x*x + y*y + z*z) summed in extended precision, and the tests are strict `> 0.05` / `> 0.001`
        const auto& vehMoveSpeed = e->m_vehicle->GetMoveSpeed();
        const float eVehSpeed    = (float)std::sqrt((x87d)vehMoveSpeed.x * vehMoveSpeed.x + (x87d)vehMoveSpeed.y * vehMoveSpeed.y + (x87d)vehMoveSpeed.z * vehMoveSpeed.z);
        if (eVehSpeed > 0.05f) { // 0x4BD754 (the port compared the squared speed against 0.25)
            if (m_Ped->m_pEntityIgnoredCollision != e->m_vehicle) { // Moved up here from 0x4BD861
                m_Ped->bPushedAlongByCar = true;
            }
            float eDmgIntensity = e->m_fDamageIntensity;
            if (m_Ped->IsPlayer()) {
                if (m_Ped->bIsStanding) {
                    const auto fwdImpactDot = (m_Ped->GetForward() * m_Ped->m_vecAnimMovingShiftLocal.y).Dot(e->m_impactNormal);
                    if (fwdImpactDot < 0.f) { // Impact is opposite to our forwards vector
                        eDmgIntensity = std::max(0.f, fwdImpactDot * m_Ped->m_fMass + eDmgIntensity); // 0x4BD7B4
                    }
                }
                eDmgIntensity = std::min(20.f, eDmgIntensity);
            }
            IncrementAngerIfPlayerIsDriver();
            return new CTaskComplexHitPedWithCar{ e->m_vehicle, eDmgIntensity };
        }

        if ((!m_Ped->IsPlayer() || m_Ped->GetTaskManager().GetTaskPrimary(TASK_PRIMARY_PRIMARY)) && tsimplest && CTask::IsGoToTask(tsimplest)) {
            if (e->m_vehicle == m_Ped->m_standingOnEntity) {
                // 0x4BD8D2..0x4BD925: |m_fCurrentRotation - m_fAimingRotation| < 0.01 (the port subtracted the rotation from itself); otherwise nothing at all (no walk-round)
                if (std::abs(m_Ped->m_fCurrentRotation - m_Ped->m_fAimingRotation) < 0.01f && CPedGeometryAnalyser::CanPedJumpObstacle(*m_Ped, *e->m_vehicle)) {
                    return new CTaskComplexJump{}; // 0x4BD925
                }
                return m_EventResponseTask;
            }
            if (e->m_moveState == PEDMOVE_STILL) { // 0x4BD93A
                return m_EventResponseTask;
            }
            return new CTaskComplexWalkRoundCar{ // 0x4BD997
                m_Ped->GetGroup()
                    ? PEDMOVE_RUN
                    : (eMoveState)e->m_moveState,
                static_cast<CTaskSimpleGoTo*>(tsimplest)->m_vecTargetPoint,
                e->m_vehicle,
                m_Ped->GetIntelligence()->IsPedGoingForCarDoor(),
                e->m_DirectionToWalkRoundCar
            };   
        }

        if (m_Ped->IsPlayer() && !m_Ped->bIsInTheAir) { // 0x4BD9A3   
            if (m_Ped->GetPlayerData()->m_fMoveBlendRatio != 0.f || !e->m_vehicle->m_pDriver) { // 0x4BDAD2
                g_ikChainMan.LookAt(
                    "CompVehicleCollResp",
                    m_Ped,
                    e->m_vehicle,
                    800,
                    BONE_UNKNOWN,
                    nullptr,
                    true,
                    0.25f,
                    500,
                    3,
                    false
                );
                return m_EventResponseTask;
            }
            m_Ped->AsPlayer()->AnnoyPlayerPed(false);
            g_ikChainMan.LookAt(
                "CompVehicleCollResp",
                m_Ped,
                e->m_vehicle,
                1300,
                BONE_UNKNOWN,
                nullptr,
                true,
                0.25f,
                500,
                3,
                false
            );
            // 0x4BDA1E..0x4BDAA1: unarmed, or a weapon in slot 2 / 4 / 1; the fist task goes into the partial-anim slot (+0x30), not the event response
            const auto wt   = m_Ped->GetActiveWeapon().GetType();
            const auto slot = wt != WEAPON_UNARMED ? m_Ped->GetWeaponSlot(wt) : -1;
            if (wt == WEAPON_UNARMED || slot == 2 || slot == 4 || slot == 1) {
                m_PartialAnimTask = new CTaskSimpleShakeFist{};
            }
        } else {
            if (eVehSpeed > 0.001f) {
                IncrementAngerIfPlayerIsDriver();
                return new CTaskComplexHitPedWithCar{ e->m_vehicle, e->m_fDamageIntensity };
            }
        }
        return m_EventResponseTask;
    }();
}

// 0x4C2FC0
void CEventHandler::ComputeVehicleDamageResponse(CEventVehicleDamage* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = [&]() -> CTask* {
        if (!m_Ped->m_pVehicle || m_Ped->m_pVehicle != e->m_vehicle) {
            return nullptr;
        }
        switch (e->m_TaskId) {
        case TASK_COMPLEX_KILL_PED_ON_FOOT: { // 0x4C31C5
            if (!e->m_attacker) { 
                return nullptr;
            }
            switch (e->m_attacker->GetType()) {
            case ENTITY_TYPE_PED: {
                if (IsKillTaskAppropriate(m_Ped, e->m_attacker->AsPed(), *e)) {
                    return new CTaskComplexKillPedOnFoot{ e->m_attacker->AsPed() }; // 0x4C33DA
                }
                if (!notsa::IsFixBugs() || m_Ped->m_pVehicle) { // Not a bug per-se, as it's harmless, but we can save an `new` call
                    if (m_Ped->m_pVehicle && m_Ped->m_pVehicle->IsDriver(m_Ped)) {
                        return new CTaskComplexCarDriveMissionFleeScene{ m_Ped->m_pVehicle }; // 0x4C332B
                    } else {
                        return new CTaskComplexSmartFleeEntity{ m_Ped->m_pVehicle, false, 60.f, 1'000'000, 1'000, NOTSA_GLOBAL_EXPR(0xC18CF0, (float), notsa::shared::EntityPosChangeThreshold) }; // 0x4C33A6
                    }
                }
                return nullptr;
            }
            case ENTITY_TYPE_VEHICLE:
                return new CTaskComplexKillPedOnFoot{ e->m_attacker->AsVehicle()->m_pDriver }; // `driver == null` is not UB
            }
            return nullptr;
        }
        case TASK_COMPLEX_ROAD_RAGE: { // 0x4C31CE
            if (!e->m_attacker) { 
                return nullptr;
            }
            switch (e->m_attacker->GetType()) {
            case ENTITY_TYPE_PED:
                return new CTaskComplexRoadRage{ e->m_attacker->AsPed() };
            case ENTITY_TYPE_VEHICLE:
                return new CTaskComplexRoadRage{ e->m_attacker->AsVehicle()->m_pDriver }; // `driver == null` is not UB
            }
            return nullptr;
        }
        case TASK_COMPLEX_KILL_CRIMINAL: { // 0x4C31E8
            if (!e->m_attacker) { 
                return nullptr;
            }
            switch (e->m_attacker->GetType()) {
            case ENTITY_TYPE_PED: {
                if (!e->m_attacker->AsPed()->IsPlayer()) {
                    return new CTaskComplexKillCriminal{ e->m_attacker->AsPed() };
                }
                return nullptr;
            }
            case ENTITY_TYPE_VEHICLE: {
                const auto attacker = e->m_attacker->AsVehicle();
                if (!attacker->m_pDriver || !attacker->m_pDriver->IsPlayer()) {
                    return new CTaskComplexKillCriminal{ attacker->m_pDriver };
                }
                return nullptr;
            }
            }
            return nullptr;
        }
        case TASK_COMPLEX_CAR_DRIVE_MISSION_KILL_PED: { // 0x4C3111
            if (!e->m_attacker) { 
                return nullptr;
            }
            switch (e->m_attacker->GetType()) {
            case ENTITY_TYPE_PED:
            case ENTITY_TYPE_VEHICLE: {
                if (   e->GetSourceEntity() == FindPlayerPed() // Interesting...
                    && CTheScripts::IsPlayerOnAMission()
                    && m_Ped->IsCreatedBy(PED_GAME)
                    && e->m_weaponType == WEAPON_RAMMEDBYCAR
                ) { 
                    return new CTaskComplexCarDriveMissionFleeScene{ m_Ped->m_pVehicle }; // 0x4C3171
                }
                return new CTaskComplexCarDriveMissionKillPed{ m_Ped->m_pVehicle, e->m_attacker }; // 0x4C31B6
            }
            }
            return nullptr;
        }
        case TASK_COMPLEX_LEAVE_CAR_AND_FLEE: // 0x4C3022
            return new CTaskComplexLeaveCarAndFlee{ m_Ped->m_pVehicle, m_Ped->m_pVehicle->GetPosition() }; // 0x4C3092: the flee point is the VEHICLE position (port used the ped position)
        case TASK_COMPLEX_CAR_DRIVE_MISSION_FLEE_SCENE: { // 0x4C3027
            if (!m_Ped->m_pVehicle->IsDriver(m_Ped)) {
                return new CTaskComplexSmartFleeEntity{ m_Ped->m_pVehicle, false, 60.f, 1'000'000, 1'000, NOTSA_GLOBAL_EXPR(0xC18CF0, (float), notsa::shared::EntityPosChangeThreshold) }; // 0x4C302E
            }
            return new CTaskComplexCarDriveMissionFleeScene{ m_Ped->m_pVehicle }; 
        }
        case TASK_COMPLEX_SEQUENCE: {
            const auto nextSeqIdx = m_Ped->GetIntelligence()->m_NextEventResponseSequence;
            if (nextSeqIdx >= 0 && CTaskSequences::Get(nextSeqIdx)->IsActive()) {
                return new CTaskComplexUseSequence{ nextSeqIdx }; // 0x4C3105
            }
            return nullptr;
        }
        }
        return nullptr;
    }();
}

// 0x4BA8B0
void CEventHandler::ComputeVehicleDiedResponse(CEventVehicleDied* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = [&]() -> CTask* {
        if (!e->m_vehicle) {
            return m_EventResponseTask; // 0x4BA8D1: je 0x4BA976, the response task is left untouched
        }
        m_Ped->physicalFlags.bRenderScorched = true;
        m_Ped->m_fHealth = 0.f;
        if (m_Ped->IsInVehicle() && (m_Ped->m_pVehicle->IsBike() || m_Ped->m_pVehicle->IsSubQuad())) {
            ComputeKnockOffBikeResponse(e, tactive, tsimplest);
            return m_EventResponseTask;
        }
        return new CTaskComplexDie{ WEAPON_EXPLOSION, ANIM_GROUP_DEFAULT, ANIM_ID_KO_SHOT_FRONT_0 };
    }();
}

// 0x?
void CEventHandler::ComputeVehicleHitAndRunResponse(CEventVehicleHitAndRun* e, CTask* tactive, CTask* tsimplest) {
    NOTSA_UNREACHABLE();
}

// 0x4BB2E0
void CEventHandler::ComputeVehicleOnFireResponse(CEventVehicleOnFire* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = [&]() -> CTask* {
        if (!e->m_vehicle) {
            return m_EventResponseTask; // 0x4BB306: je 0x4BB63E, the response task is left untouched
        }
        if ((e->m_vehicle->GetStatus() == STATUS_WRECKED || e->m_vehicle->m_fHealth <= 0.f) && m_Ped->IsInVehicle(e->m_vehicle)) { // 0x4BB336: the ped must be in THE burning vehicle
            if ((m_Ped->m_pVehicle->IsBike() || m_Ped->m_pVehicle->IsSubQuad())) {
                ComputeKnockOffBikeResponse(e, tactive, tsimplest);
                return m_EventResponseTask;
            }
            return new CTaskComplexDie{ WEAPON_UNARMED, ANIM_GROUP_DEFAULT, ANIM_ID_KO_SHOT_FRONT_0 }; // 0x4BB397: ctor(0, 0, 0xF, 4.0, 0, ...): the weapon type is 0 (UNARMED), not EXPLOSION
        }
        switch (e->m_TaskId) {
        case TASK_COMPLEX_LEAVE_CAR: {
            return new CTaskComplexLeaveAnyCar{ 0, 0, true }; // 0x4BB3E1: push 1 (forceGetOut)
        case TASK_COMPLEX_LEAVE_CAR_AND_FLEE:
            return new CTaskComplexSequence{
                new CTaskComplexLeaveAnyCar{ 0, 0, true }, // 0x4BB43D
                new CTaskComplexSmartFleeEntity{ e->m_vehicle, false, 15.f, 1'000'000, 1'000, NOTSA_GLOBAL_EXPR(0xC18CF0, (float), notsa::shared::EntityPosChangeThreshold) } // 0x4BB48B
            };
        case TASK_COMPLEX_LEAVE_CAR_AND_WANDER:
            return new CTaskComplexSequence{ // Why use a sequence here?
                new CTaskComplexLeaveAnyCar{ 0, 0, true } // 0x4BB506: push 1 (forceGetOut)
            };
        case TASK_COMPLEX_CAR_DRIVE_MISSION_FLEE_SCENE: {
            if (m_Ped->m_pVehicle && m_Ped->m_pVehicle->IsDriver(m_Ped)) {
                return new CTaskComplexCarDriveMissionFleeScene{ m_Ped->m_pVehicle };
            }
            return new CTaskComplexSmartFleeEntity{ m_Ped->m_pVehicle, false, 60.f, 1'000'000, 1'000, NOTSA_GLOBAL_EXPR(0xC18CF0, (float), notsa::shared::EntityPosChangeThreshold) };
        }
        case TASK_COMPLEX_FLEE_ENTITY:
            return new CTaskComplexFleeEntity{ e->m_vehicle, false, 15.f };
        case TASK_COMPLEX_SMART_FLEE_ENTITY:
            return new CTaskComplexSmartFleeEntity{ e->m_vehicle, false, 15.f, 1'000'000, 1'000, NOTSA_GLOBAL_EXPR(0xC18CF0, (float), notsa::shared::EntityPosChangeThreshold) }; // 0x4BB558: edi = the event vehicle
        default:
            return m_EventResponseTask; // 0x4BB63E: any other task id leaves the response task untouched (not an unreachable)
        }
        }
    }();
}

// 0x4C0BD0
void CEventHandler::ComputeVehiclePotentialCollisionResponse(CEventPotentialGetRunOver* e, CTask* tactive, CTask* tsimplest) {
    std::tie(m_EventResponseTask, m_PartialAnimTask) = [&]() -> std::pair<CTask*, CTask*> {
        if (!e->m_Vehicle || m_Ped->bInVehicle) {
            return {};
        }
        const CVector pedPos{m_Ped->GetPosition()};

        // The exe's inlined `LimitRadianAngle(GetRadianAngleBetweenPoints(veh.x, veh.y, ped.x, ped.y))` (4 sites: 0x4C1029, 0x4C111D, 0x4C13A5, 0x4C14A1), NOT CVector::Heading
        const auto HeadingToVehicle = [&] {
            return CGeneral::LimitRadianAngle(CGeneral::GetRadianAngleBetweenPoints(e->m_Vehicle->GetPosition2D(), m_Ped->GetPosition2D()));
        };

        CVector vehBB[4];
        CPedGeometryAnalyser::ComputeEntityBoundingBoxCorners(pedPos.z, *e->m_Vehicle, vehBB);

        CVector vehBBPlanes[4];
        float vehBBPlanesDot[4];
        CPedGeometryAnalyser::ComputeEntityBoundingBoxPlanesUncachedAll(pedPos.z, *e->m_Vehicle, &vehBBPlanes, vehBBPlanesDot);

        CVector dirToAvoidVehicle;
        CPedGeometryAnalyser::ComputeMoveDirToAvoidEntity(*m_Ped, *e->m_Vehicle, dirToAvoidVehicle);

        // 0x4C0DA2 - 0x4C0E1D
        const auto vehFwdSpeedSq       = e->m_Vehicle->GetMoveSpeed().Dot(e->m_Vehicle->GetForward());
        const auto vehFwdSpeedPerSec = vehFwdSpeedSq * CTimer::GetTimestepPerSecond();
        const auto vehBBCenter  = vehFwdSpeedSq > 0.f
            ? (vehBB[3] + vehBB[0]) / 2.f   // Front side
            : (vehBB[2] + vehBB[1]) / 2.f;  // Back side
        const auto pedToVehBBCenter         = pedPos - vehBBCenter;
        const auto pedToVehBBCenterFwdDot   = pedToVehBBCenter.Dot(e->m_Vehicle->GetForward());
        const auto pedToVehBBCenterRightDot = pedToVehBBCenter.Dot(e->m_Vehicle->GetRight());

        if (m_Ped->IsPlayer()) {
            const auto plyrPed = m_Ped->AsPlayer();
            if (   std::abs(pedToVehBBCenterFwdDot) < 3.f
                && std::abs(pedToVehBBCenterFwdDot) > std::abs(vehFwdSpeedPerSec)
                && plyrPed->GetPlayerData()->m_fMoveBlendRatio < 1.f
                && !g_ikChainMan.IsLooking(plyrPed) // 0x4C0E84: `call IsLooking; test al,al; jne exit` (the port had this inverted)
            ) { // 0x4C0E91
                plyrPed->AnnoyPlayerPed(false);
                g_ikChainMan.LookAt(
                    "CompVhclPotCollResp",
                    plyrPed,
                    e->m_Vehicle,
                    1500,
                    BONE_UNKNOWN,
                    nullptr,
                    true,
                    0.25f,
                    500,
                    3,
                    false
                );
                switch (plyrPed->GetActiveWeapon().GetType()) {
                case WEAPON_UNARMED:
                case WEAPON_BASEBALLBAT:
                case WEAPON_PISTOL:
                case WEAPON_PISTOL_SILENCED:
                case WEAPON_MICRO_UZI:
                    return { nullptr, new CTaskSimpleShakeFist{} }; // 0x4C0F14
                }
                return {};
            };
        } else if (std::abs(pedToVehBBCenterFwdDot) < std::abs(2.f * vehFwdSpeedPerSec)) { // 0x4C0F43: strict (`fcomp; test ah,5; jp` = not-less goes to the horn arm)
            // 0x4C0F59: the random number is drawn BEFORE the "too slow" test (a slow vehicle still consumes one rand)
            const auto rndChance = CGeneral::GetRandomNumberInRange(0.f, 1.f);
            if (!(std::abs(vehFwdSpeedSq) > 0.05f)) { // 0x4C1070: `fcomp; jne` also exits on NaN
                return {}; // Too slow
            }
            const auto [chanceToEvadeBack, chanceForHornNeeded, chanceToEvadeFront, minPedDistToBBCenterX] = [&]() -> std::array<float, 4> {
                if (!(std::abs(vehFwdSpeedSq) > 0.3f)) { // 0x4C0F6A: `fcom; jne` => NaN takes the slow set
                    return {0.02f, 0.05f, 0.1f, 0.7f};
                }
                return {0.05f, 0.1f, 0.2f, 0.175f};
            }();
            const auto vehBBMaxX = e->m_Vehicle->GetColModel()->GetBoundingBox().m_vecMax.x;
            // 0x4C0C58: `bl` = ((veh - ped) . PED forward) > 0, i.e. the vehicle is in front of the ped (edx = [ped+0x14], the PED's matrix; the port used the vehicle's forward)
            if ((e->m_Vehicle->GetPosition() - pedPos).Dot(m_Ped->GetForward()) > 0.f) {
                if (vehBBMaxX - minPedDistToBBCenterX < std::abs(pedToVehBBCenterRightDot)) { // 
                    if (rndChance >= chanceToEvadeFront * 0.5f) { // Inverted
                        return { new CTaskComplexEvasiveStep{ e->m_Vehicle, dirToAvoidVehicle }, nullptr };
                    } else { // 0x4C0FD2
                        m_Ped->m_fAimingRotation = HeadingToVehicle(); // 0x4C1029
                        return { new CTaskSimpleShakeFist{}, nullptr };
                    }
                } else if (rndChance < chanceToEvadeFront) { // 0x4C10DD
                    const auto pedHeading = HeadingToVehicle(); // 0x4C111D
                    m_Ped->m_fCurrentRotation = pedHeading;
                    m_Ped->m_fAimingRotation  = pedHeading;
                    m_Ped->SetHeading(pedHeading);

                    return { new CTaskSimpleHandsUp{ 3000 }, nullptr }; // 0x4C117B
                }
            } else {
                if (rndChance > chanceForHornNeeded && !e->m_Vehicle->m_HornCounter) {
                    return {};
                }
                if (rndChance > chanceToEvadeBack) {
                    return { new CTaskComplexEvasiveStep{ e->m_Vehicle, dirToAvoidVehicle }, nullptr }; // 0x4C121E
                }
            }
            return { new CTaskComplexEvasiveDiveAndGetUp{ e->m_Vehicle, 0, dirToAvoidVehicle, true }, nullptr }; // 0x4C11BA
        } else if (e->m_Vehicle->GetStatus() == STATUS_PLAYER && m_Ped->IsCreatedBy(PED_GAME)) {
            const auto currPedEvent = m_Ped->GetIntelligence()->GetEventHandler().GetHistory().GetCurrentEvent();
            if (e->m_Vehicle->m_HornCounter && (!currPedEvent || currPedEvent->GetEventType() != EVENT_POTENTIAL_GET_RUN_OVER)) { // 0x4C12A0
                const auto rndNum = CGeneral::GetRandomNumberInRange(0, 1000);
                if (rndNum < 25 && !m_Ped->IsCop()) { // 0x4C12C0
                    return { new CTaskComplexFleeEntity{ e->m_Vehicle, false, 60.f, CGeneral::GetRandomNumberInRange(750, 1250)}, nullptr };
                } else if (rndNum < 400) {
                    if (rndNum < 100) { // 0x4C1335
                        return { // Linus Torvalds would nuke this code with 6 levels of indentation xD
                            new CTaskComplexSequence{
                                new CTaskSimpleAchieveHeading{ HeadingToVehicle() }, // 0x4C13A5
                                new CTaskSimpleShakeFist{}
                            },
                            nullptr
                        };
                    } else {
                        // 0x4C145C-0x4C152D: the exe computes the heading and allocates the AchieveHeading task (rnd < 200) BEFORE the LookAt call
                        // (LookAt allocates from the task pool, so the order is visible); the port called LookAt first (uncompiled)
                        CTask* const achieveHeading = rndNum < 200
                            ? new CTaskSimpleAchieveHeading{ HeadingToVehicle() } // 0x4C14A1
                            : nullptr;
                        g_ikChainMan.LookAt(
                            "CompVehiclePotCollResp", // 0x85BA9C
                            m_Ped,
                            e->m_Vehicle,
                            1300,
                            BONE_UNKNOWN,
                            nullptr,
                            true,
                            0.25f,
                            500,
                            3,
                            false
                        );
                        return { achieveHeading, nullptr };
                    }
                }
            }
        }
        return {};
    }();
}

// 0x4B96D0
void CEventHandler::ComputeVehiclePotentialPassiveCollisionResponse(CEventPotentialWalkIntoVehicle* e, CTask* tactive, CTask* tsimplest) {
    // 0x4B96EF..0x4B972C: every early exit leaves m_EventResponseTask untouched; the ped must NOT be in a vehicle (test ch,1 / jne 0x4B978D),
    // tsimplest is null-checked before IsGoToTask, and the skipped move state is the EVENT's (e->m_moveState == PEDMOVE_STILL, cmp esi,1), not the go-to task's
    if (!e->m_vehicle || m_Ped->bInVehicle || !tsimplest || !CTask::IsGoToTask(tsimplest) || e->m_moveState == PEDMOVE_STILL) {
        return;
    }
    const auto tGoTo = static_cast<CTaskSimpleGoTo*>(tsimplest);
    m_EventResponseTask = new CTaskComplexWalkRoundCar{
        m_Ped->GetGroup()
        ? PEDMOVE_SPRINT /* 0x4B9742: mov esi, 6 */
        : (eMoveState)e->m_moveState,
        tGoTo->m_vecTargetPoint,
        e->m_vehicle,
        m_Ped->GetIntelligence()->IsPedGoingForCarDoor(),
    };
}

// 0x4B9F80
void CEventHandler::ComputeVehicleToStealResponse(CEventVehicleToSteal* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = [&]() -> CTask* {
        if (m_Ped->bInVehicle || !e->m_vehicle) {
            return nullptr;
        }
        return new CTaskComplexStealCar{ e->m_vehicle };
    }();
}

// 0x4BAE30
void CEventHandler::ComputeWaterCannonResponse(CEventHitByWaterCannon* e, CTask* tactive, CTask* tsimplest) {
    m_EventResponseTask = [&]() -> CTask* {
        m_Ped->Say(CTX_GLOBAL_PAIN_HIGH);
        m_Ped->ApplyMoveForce({ 0.f, 0.f, CTimer::GetTimeStep() * 2.f });
        m_Ped->SetMoveSpeedXY((CVector2D{e->m_moveSpeed} * 0.6f + CVector2D{m_Ped->GetMoveSpeed()}) / 2.f);
        if (const auto speed = m_Ped->GetMoveSpeed().Magnitude2D(); speed >= 0.2f) {
            m_Ped->SetMoveSpeedXY(0.2f / speed * CVector2D{m_Ped->GetMoveSpeed()});
        }
        return new CTaskComplexFallAndGetUp{ CPedGeometryAnalyser::ComputePedHitSide(*m_Ped, e->m_moveSpeed), 0 };
    }();
}

// 0x4C3870
void CEventHandler::ComputeEventResponseTask(CEvent* e, CTask* pAbortedTaskEventResponse) {
    m_PhysicalResponseTask = nullptr;
    m_EventResponseTask    = nullptr;
    m_AttackTask           = nullptr;
    m_SayTask              = nullptr;
    m_PartialAnimTask      = nullptr;

    const auto tactive = m_Ped->GetTaskManager().GetActiveTask();
    const auto tsimplest = tactive
        ? m_Ped->GetTaskManager().GetSimplestActiveTask()
        : nullptr;
    
    //NOTSA_LOG_DEBUG("event: {} tactive: {} tsimplest: {}", (int32)event->GetEventType(), (int32)tactive->GetTaskType(), (int32)tsimplest->GetTaskType()); // NOTSA

    switch (e->GetEventType()) {
    case EVENT_VEHICLE_COLLISION:
        ComputeVehicleCollisionResponse(static_cast<CEventVehicleCollision*>(e), tactive, tsimplest);
        break;
    case EVENT_PED_COLLISION_WITH_PED:
        ComputePedCollisionWithPedResponse(e, tactive, tsimplest);
        break;
    case EVENT_PED_COLLISION_WITH_PLAYER:
        ComputePedCollisionWithPlayerResponse(e, tactive, tsimplest);
        break;
    case EVENT_PLAYER_COLLISION_WITH_PED:
        ComputePlayerCollisionWithPedResponse(static_cast<CEventPlayerCollisionWithPed*>(e), tactive, tsimplest);
        break;
    case EVENT_OBJECT_COLLISION:
        ComputeObjectCollisionResponse(static_cast<CEventObjectCollision*>(e), tactive, tsimplest);
        break;
    case EVENT_BUILDING_COLLISION:
        ComputeBuildingCollisionResponse(static_cast<CEventBuildingCollision*>(e), tactive, tsimplest);
        break;
    case EVENT_DRAGGED_OUT_CAR:
        ComputeDraggedOutCarResponse(static_cast<CEventDraggedOutCar*>(e), tactive, tsimplest);
        break;
    case EVENT_KNOCK_OFF_BIKE:
        ComputeKnockOffBikeResponse(e, tactive, tsimplest);
        break;
    case EVENT_DAMAGE:
        ComputeDamageResponse(static_cast<CEventDamage*>(e), tactive, tsimplest, pAbortedTaskEventResponse);
        break;
    case EVENT_DEATH:
        ComputeDeathResponse(static_cast<CEventDeath*>(e), tactive, tsimplest);
        break;
    case EVENT_DEAD_PED:
        ComputeDeadPedResponse(static_cast<CEventDeadPed*>(e), tactive, tsimplest);
        break;
    case EVENT_POTENTIAL_GET_RUN_OVER:
        ComputeVehiclePotentialCollisionResponse(static_cast<CEventPotentialGetRunOver*>(e), tactive, tsimplest);
        break;
    case EVENT_POTENTIAL_WALK_INTO_PED:
        ComputePotentialPedCollideResponse(static_cast<CEventPotentialWalkIntoPed*>(e), tactive, tsimplest);
        break;
    case EVENT_SHOT_FIRED:
        ComputeShotFiredResponse(static_cast<CEventGunShot*>(e), tactive, tsimplest);
        break;
    case EVENT_COP_CAR_BEING_STOLEN:
        ComputeCopCarBeingStolenResponse(static_cast<CEventCopCarBeingStolen*>(e), tactive, tsimplest);
        break;
    case EVENT_PED_ENTERED_MY_VEHICLE:
        ComputePedEnteredVehicleResponse(static_cast<CEventPedEnteredMyVehicle*>(e), tactive, tsimplest);
        break;
    case EVENT_REVIVE:
        ComputeReviveResponse(static_cast<CEventRevived*>(e), tactive, tsimplest);
        break;
    case EVENT_CHAT_PARTNER:
        ComputeChatPartnerResponse(static_cast<CEventChatPartner*>(e), tactive, tsimplest);
        break;
    case EVENT_SEXY_PED:
        ComputeSexyPedResponse(static_cast<CEventSexyPed*>(e), tactive, tsimplest);
        break;
    case EVENT_SEXY_VEHICLE:
        ComputeSexyVehicleResponse(static_cast<CEventSexyVehicle*>(e), tactive, tsimplest);
        break;
    case EVENT_PED_TO_CHASE:
        ComputePedToChaseResponse(static_cast<CEventPedToChase*>(e), tactive, tsimplest);
        break;
    case EVENT_PED_TO_FLEE:
        ComputePedToFleeResponse(static_cast<CEventPedToFlee*>(e), tactive, tsimplest);
        break;
    case EVENT_ATTRACTOR:
    case EVENT_SCRIPTED_ATTRACTOR:
        ComputeAttractorResponse(static_cast<CEventAttractor*>(e), tactive, tsimplest);
        break;
    case EVENT_VEHICLE_TO_STEAL:
        ComputeVehicleToStealResponse(static_cast<CEventVehicleToSteal*>(e), tactive, tsimplest);
        break;
    case EVENT_GUN_AIMED_AT:
        ComputeGunAimedAtResponse(static_cast<CEventGunAimedAt*>(e), tactive, tsimplest);
        break;
    case EVENT_SCRIPT_COMMAND:
        ComputeScriptCommandResponse(static_cast<CEventScriptCommand*>(e), tactive, tsimplest);
        break;
    case EVENT_IN_AIR:
        if (!m_Ped->bIsStanding) {
            m_EventResponseTask = new CTaskComplexInAirAndLand(false, false);
        }
        break;
    case EVENT_VEHICLE_DIED:
        ComputeVehicleDiedResponse(static_cast<CEventVehicleDied*>(e), tactive, tsimplest);
        break;
    case EVENT_ACQUAINTANCE_PED_HATE:
    case EVENT_ACQUAINTANCE_PED_DISLIKE:
        ComputePedThreatResponse(static_cast<CEventAcquaintancePedHate*>(e), tactive, tsimplest);
        break;
    case EVENT_ACQUAINTANCE_PED_LIKE:
    case EVENT_ACQUAINTANCE_PED_RESPECT:
        ComputePedFriendResponse(static_cast<CEventAcquaintancePed*>(e), tactive, tsimplest);
        break;
    case EVENT_VEHICLE_DAMAGE_WEAPON:
    case EVENT_VEHICLE_DAMAGE_COLLISION:
        ComputeVehicleDamageResponse(static_cast<CEventVehicleDamage*>(e), tactive, tsimplest);
        break;
    case EVENT_SPECIAL:
        ComputeSpecialResponse(static_cast<CEventSpecial*>(e), tactive, tsimplest);
        break;
    case EVENT_GOT_KNOCKED_OVER_BY_CAR:
        ComputeGotKnockedOverByCarResponse(static_cast<CEventGotKnockedOverByCar*>(e), tactive, tsimplest);
        break;
    case EVENT_POTENTIAL_WALK_INTO_OBJECT:
        ComputeObjectCollisionPassiveResponse(static_cast<CEventPotentialWalkIntoObject*>(e), tactive, tsimplest);
        break;
    case EVENT_CAR_UPSIDE_DOWN:
        ComputeCarUpsideDownResponse(static_cast<CEventCarUpsideDown*>(e), tactive, tsimplest);
        break;
    case EVENT_POTENTIAL_WALK_INTO_FIRE:
        ComputePotentialWalkIntoFireResponse(static_cast<CEventPotentialWalkIntoFire*>(e), tactive, tsimplest);
        break;
    case EVENT_SHOT_FIRED_WHIZZED_BY:
        ComputeShotFiredWhizzedByResponse(static_cast<CEventGunShotWhizzedBy*>(e), tactive, tsimplest);
        break;
    case EVENT_LOW_ANGER_AT_PLAYER:
        ComputeLowAngerAtPlayerResponse(static_cast<CEventLowAngerAtPlayer*>(e), tactive, tsimplest);
        break;
    case EVENT_HIGH_ANGER_AT_PLAYER:
        ComputeHighAngerAtPlayerResponse(static_cast<CEventHighAngerAtPlayer*>(e), tactive, tsimplest);
        break;
    case EVENT_HEALTH_REALLY_LOW:
        ComputeReallyLowHealthResponse(static_cast<CEventHealthReallyLow*>(e), tactive, tsimplest);
        break;
    case EVENT_HEALTH_LOW:
        ComputeLowHealthResponse(static_cast<CEventHealthLow*>(e), tactive, tsimplest);
        break;
    case EVENT_POTENTIAL_WALK_INTO_VEHICLE:
        ComputeVehiclePotentialPassiveCollisionResponse(static_cast<CEventPotentialWalkIntoVehicle*>(e), tactive, tsimplest);
        break;
    case EVENT_ON_FIRE:
        ComputeOnFireResponse(static_cast<CEventOnFire*>(e), tactive, tsimplest);
        break;
    case EVENT_FIRE_NEARBY:
        ComputeFireNearbyResponse(static_cast<CEventFireNearby*>(e), tactive, tsimplest);
        break;
    case EVENT_SOUND_QUIET:
        ComputePedSoundQuietResponse(static_cast<CEventSoundQuiet*>(e), tactive, tsimplest);
        break;
    case EVENT_ACQUAINTANCE_PED_HATE_BADLY_LIT:
        ComputePedThreatBadlyLitResponse(static_cast<CEventAcquaintancePedHateBadlyLit*>(e), tactive, tsimplest);
        break;
    case EVENT_WATER_CANNON:
        ComputeWaterCannonResponse(static_cast<CEventHitByWaterCannon*>(e), tactive, tsimplest);
        break;
    case EVENT_SEEN_PANICKED_PED:
        ComputeSeenPanickedPedResponse(static_cast<CEventSeenPanickedPed*>(e), tactive, tsimplest);
        break;
    case EVENT_IN_WATER:
        ComputeInWaterResponse(static_cast<CEventInWater*>(e), tactive, tsimplest);
        break;
    case EVENT_AREA_CODES:
        ComputeAreaCodesResponse(static_cast<CEventAreaCodes*>(e), tactive, tsimplest);
        break;
    case EVENT_PLAYER_WANTED_LEVEL:
        ComputePlayerWantedLevelResponse(e, tactive, tsimplest);
        break;
    case EVENT_CREATE_PARTNER_TASK:
        ComputeCreatePartnerTaskResponse(static_cast<CEventCreatePartnerTask*>(e), tactive, tsimplest);
        break;
    case EVENT_SEEN_COP:
        ComputeSeenCopResponse(static_cast<CEventSeenCop*>(e), tactive, tsimplest);
        break;
    case EVENT_ON_ESCALATOR:
        ComputeOnEscalatorResponse(e, tactive, tsimplest);
        break;
    case EVENT_DANGER:
        ComputeDangerResponse(static_cast<CEventDanger*>(e), tactive, tsimplest);
        break;
    case EVENT_VEHICLE_ON_FIRE:
        ComputeVehicleOnFireResponse(static_cast<CEventVehicleOnFire*>(e), tactive, tsimplest);
        break;
    case EVENT_INTERIOR_USE_INFO:
        ComputeInteriorUseInfoResponse(static_cast<CEventInteriorUseInfo*>(e), notsa::dyn_cast_if_present<CTaskInteriorUseInfo>(tactive), tsimplest);
        break;
    case EVENT_SIGNAL_AT_PED:
        ComputeSignalAtPedResponse(static_cast<CEventSignalAtPed*>(e), tactive, tsimplest);
        break;
    case EVENT_PASS_OBJECT:
        ComputePassObjectResponse(static_cast<CEventPassObject*>(e), tactive, tsimplest);
        break;
    case EVENT_STUCK_IN_AIR:
        m_EventResponseTask = new CTaskComplexStuckInAir();
        break;
    case EVENT_DONT_JOIN_GROUP:
        ComputeDontJoinGroupResponse(static_cast<CEventDontJoinPlayerGroup*>(e), tactive, tsimplest);
        break;
    default:
        return;
    }
}

// 0x4C4220
CTask* CEventHandler::ComputeEventResponseTask(const CPed& ped, const CEvent& e) {
    CTask* task = nullptr;

    CEventHandler eh{const_cast<CPed*>(&ped)};
    eh.ComputeEventResponseTask(const_cast<CEvent*>(&e), nullptr);
    if (eh.m_EventResponseTask) {
        task = eh.m_EventResponseTask;
        eh.m_EventResponseTask = nullptr;
    }
    eh.Flush();
    return task;
}
