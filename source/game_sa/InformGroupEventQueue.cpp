#include "StdInc.h"

#include "InformGroupEventQueue.h"
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#endif

void CInformGroupEventQueue::InjectHooks() {
    RH_ScopedClass(CInformGroupEventQueue);
    RH_ScopedCategoryGlobal();

    RH_ScopedInstall(Init, 0x4B2AD0);
    RH_ScopedInstall(Add, 0x4B7CD0);
    RH_ScopedInstall(Flush, 0x4AC410);
    RH_ScopedInstall(Process, 0x4B2AE0);
}

// 0x4B2AD0
void CInformGroupEventQueue::Init() {
    CInformGroupEventQueue::Flush();
}

// 0x4B7CD0
bool CInformGroupEventQueue::Add(CPed* ped, CPedGroup* pedGroup, CEventEditableResponse* event) {
    CInformGroupEvent* freeField{};
    const auto fin154 = [&](const char* why, bool r, int extra) { // BOOTLOG154 (log only, pure reads)
#ifdef NOTSA_STATEHASH
        notsa::rr::BootLogIgeqAdd(ped, pedGroup, event, why, r, freeField ? (int)(freeField - ms_informGroupEvents.data()) : -1, extra);
#endif
        return r;
    };
    for (auto& e : ms_informGroupEvents) {
        if (e.m_Ped == ped) {
            if (event->GetEventType() == e.m_Event->GetEventType()) {
                return fin154("alreadyAdded", false, 0);
            }
        } else if (!freeField && !e.m_Event) {
            freeField = &e;
        }
    }

    if (!freeField) {
        return fin154("queueFull", false, 0);
    }

    const auto extraTime = [ped, pedGroup, event] {
        if (const auto et = event->GetEventType(); et != EVENT_ACQUAINTANCE_PED_HATE && et != EVENT_ACQUAINTANCE_PED_DISLIKE) {
            return 0;
        }

        event->ComputeResponseTaskType(pedGroup);
        if (FindPlayerPed()->GetPlayerGroup().GetMembership().IsMember(ped) ||
            ped->IsCreatedByMission() || !static_cast<CEventAcquaintancePed*>(event)->m_AcquaintancePed->bInVehicle ||
            event->m_TaskId == TASK_NONE) {
            return 0;
        }

        return 5'000;
    }();

    freeField->m_Ped      = ped;
    CEntity::SafeRegisterRef(freeField->m_Ped);
    freeField->m_PedGroup = pedGroup;
    freeField->m_Event    = event;
    freeField->m_Time     = CTimer::GetTimeInMS() + extraTime;
    return fin154("added", true, extraTime);
}

// 0x4AC410
void CInformGroupEventQueue::Flush() {
    for (auto& e : ms_informGroupEvents) {
        CEntity::SafeCleanUpRef(e.m_Ped);
        e.m_Ped = nullptr;
        delete std::exchange(e.m_Event, nullptr);
        e.m_Time = -1;
    }
}

// 0x4B2AE0
void CInformGroupEventQueue::Process() {
    rng::for_each(ms_informGroupEvents, &CInformGroupEvent::Process);
}
