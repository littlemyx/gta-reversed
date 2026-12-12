#include "StdInc.h"

#include "PedGroupIntelligence.h"
#include "Tasks/Allocators/PedGroup/PedGroupDefaultTaskAllocator.h"
#include "Tasks/Allocators/PedGroup/PedGroupDefaultTaskAllocators.h"
#include <reversiblebugfixes/Bugs.hpp>
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#endif

void CPedGroupIntelligence::InjectHooks() {
    RH_ScopedClass(CPedGroupIntelligence);
    RH_ScopedCategoryGlobal();

    RH_ScopedInstall(Constructor, 0x5F7250);

    RH_ScopedGlobalInstall(FlushTasks, 0x5F79C0);
    RH_ScopedOverloadedInstall(ReportFinishedTask, "Wrapper", 0x5F86F0, bool(CPedGroupIntelligence::*)(const CPed*, const CTask*));
    RH_ScopedOverloadedInstall(ReportFinishedTask, "Impl", 0x5F76C0, bool(CPedGroupIntelligence::*)(const CPed*, const CTask*, PedTaskPairs& taskPairs));
    RH_ScopedInstall(SetTask, 0x5F7540);
    RH_ScopedInstall(Flush, 0x5F7350);
    RH_ScopedOverloadedInstall(AddEvent, "", 0x5F7470, bool(CPedGroupIntelligence::*)(CEvent*));
    RH_ScopedInstall(SetDefaultTaskAllocatorType, 0x5FBB70);
    RH_ScopedInstall(SetDefaultTaskAllocator, 0x5FB280);
    RH_ScopedInstall(ComputeDefaultTasks, 0x5F88D0);
    RH_ScopedInstall(ComputeScriptCommandTasks, 0x5F7800);
    RH_ScopedInstall(ProcessIgnorePlayerGroup, 0x5F87A0);
    RH_ScopedInstall(ReportAllBarScriptTasksFinished, 0x5F8780);
    RH_ScopedInstall(GetTaskDefault, 0x5F86C0);
    RH_ScopedInstall(GetTaskScriptCommand, 0x5F8690);
    RH_ScopedInstall(GetTaskSecondarySlot, 0x5F8650);
    RH_ScopedInstall(GetTaskSecondary, 0x5F8620);
    RH_ScopedInstall(GetTaskMain, 0x5F85A0);
    RH_ScopedInstall(SetScriptCommandTask, 0x5F8560);
    RH_ScopedInstall(IsCurrentEventValid, 0x5F77A0);
    RH_ScopedInstall(IsGroupResponding, 0x5F7760);
    //RH_ScopedInstall(SetEventResponseTask, 0x5F8510); // Register allocation is weird, better not to hook it at all
    RH_ScopedInstall(SetEventResponseTaskAllocator, 0x5F7440);
    RH_ScopedInstall(SetPrimaryTaskAllocator, 0x5F7410);
    RH_ScopedInstall(SetGroupDecisionMakerType, 0x5F7340);
    RH_ScopedInstall(ComputeEventResponseTasks, 0x5FC440);
    RH_ScopedInstall(Process, 0x5FC4A0);
    RH_ScopedInstall(ReportAllTasksFinished, 0x5F7730);
}

// 0x5F7250
CPedGroupIntelligence::CPedGroupIntelligence(CPedGroup* owner) : // TODO: Use `CPedGroup&`
    m_pPedGroup{owner},
    m_DefaultTaskAllocator{&CPedGroupDefaultTaskAllocators::Get(ePedGroupDefaultTaskAllocatorType::STAND_STILL)}
{
    /* Everything else is initialized in the header */
}

// Seemingly always inlined as `Flush()`
CPedGroupIntelligence::~CPedGroupIntelligence() {
    Flush();
}

// 0x5F7350
// NOTE(Pirulax): For some reason this is called `~CPedGroupIntelligence` in *there*, but it's actually `Flush`!
void CPedGroupIntelligence::Flush() {
    rng::for_each(m_PedTaskPairs, &CPedTaskPair::Flush);
    rng::for_each(m_SecondaryPedTaskPairs, &CPedTaskPair::Flush);
    rng::for_each(m_ScriptCommandPedTaskPairs, &CPedTaskPair::Flush);
    rng::for_each(m_DefaultPedTaskPairs, &CPedTaskPair::Flush);

    if (m_HighestPriorityEvent != m_CurrentEvent) {
        delete std::exchange(m_HighestPriorityEvent, nullptr);
    }
    delete std::exchange(m_CurrentEvent, nullptr);

    // 0x5F73C5: the exe deletes both allocators unconditionally
    auto* const primary = std::exchange(m_PrimaryTaskAllocator, nullptr);
    delete primary;
    auto* const eventResponse = std::exchange(m_EventResponseTaskAllocator, nullptr);
    if (!notsa::IsFixBugs() || eventResponse != primary) { // BUG: `Process` (0x5FC7A7) makes the primary allocator alias the event-response one, so the exe frees it twice (harmless there: freed pool memory stays intact; with the port's poisoned pools it crashes in CPedGroups::RemoveGroup)
        delete eventResponse;
    }

#ifdef NOTSA_STATEHASH
    notsa::rr::BootLogGrpEv("dmt.flush", this, true, (int)m_DecisionMakerType, (int)eDecisionMakerType::UNKNOWN); // BOOTLOG152 (log only)
#endif
    m_DecisionMakerType = eDecisionMakerType::UNKNOWN;
    m_TaskSeqId         = TASK_INVALID;
}

void CPedGroupIntelligence::SetGroupDecisionMakerType(eDecisionMakerType t) {
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLogGrpEv("dmt", this, true, (int)m_DecisionMakerType, (int)t); // BOOTLOG152 (log only)
#endif
    m_DecisionMakerType = t;
}

// 0x5F7470
bool CPedGroupIntelligence::AddEvent(CEvent* event) {
    const auto fin153 = [&](const char* why, bool r) { // BOOTLOG153 (log only, pure reads)
#ifdef NOTSA_STATEHASH
        const auto g = notsa::dyn_cast<CEventGroupEvent>(event);
        notsa::rr::BootLogIgeqAddEvent(this, (int)event->GetEventType(), g ? (int)g->GetEvent().GetEventType() : -1, g ? g->GetEvent().GetSourceEntity() : nullptr, why, r);
        notsa::rr::BootLogDmAddEvent(this,(int)event->GetEventType(), g ? (int)g->GetEvent().GetEventType() : -1, g ? g->GetEvent().GetSourceEntity() : nullptr, why, r);
#endif
        return r;
    };
    const auto eGrpEvent = notsa::dyn_cast<CEventGroupEvent>(event);
    if (!eGrpEvent) {
        return fin153("notGroupEvent", false);
    }
    if (!eGrpEvent->AffectsPedGroup(m_pPedGroup) || !eGrpEvent->GetEvent().AffectsPedGroup(m_pPedGroup)) {
        return fin153("notAffected", false);
    }
    if (const auto src = eGrpEvent->GetEvent().GetSourceEntity()) {
        if (src->GetIsTypePed() && m_pPedGroup->GetMembership().IsMember(src->AsPed())) {
            return fin153("srcIsMember", false);
        }
    }
    if (eGrpEvent->GetEvent().HasEditableResponse()) {
        const auto eEditableResponse = notsa::cast<CEventEditableResponse>(&eGrpEvent->GetEvent());
        eEditableResponse->ComputeResponseTaskType(m_pPedGroup);
        if (!eEditableResponse->WillRespond()) {
            return fin153("noWillRespond", false);
        }
    }
    if (!m_HighestPriorityEvent) { // 0x5F74F2
        m_HighestPriorityEvent = notsa::cast<CEventGroupEvent>(eGrpEvent->Clone());
        return fin153("acceptedFirst", true);
    }
    if (!eGrpEvent->BaseEventTakesPriorityOverBaseEvent(*m_HighestPriorityEvent)) { // 0x5F750B: `test al,al; je 0x5F7534` => returns false (the port returned true)
        return fin153("lowerPriority", false);
    }
    delete std::exchange(m_HighestPriorityEvent, nullptr); // 0x5F751C: the old event is deleted BEFORE the clone is made
    m_HighestPriorityEvent = notsa::cast<CEventGroupEvent>(eGrpEvent->Clone());
    return fin153("acceptedReplace", true);
}

// notsa
CPedTaskPair* CPedGroupIntelligence::GetPedsTaskPair(CPed* ped, PedTaskPairs& taskPairs) const {
    for (auto& tp : taskPairs) {
        if (tp.Ped == ped) {
            return &tp;
        }
    }
    return nullptr;
}

// 0x5F85A0
CTask* CPedGroupIntelligence::GetTaskMain(CPed* ped) {
    CTask* t{};
    (t = GetTaskScriptCommand(ped)) || (t = GetTask(ped, m_PedTaskPairs)) || (t = GetTaskDefault(ped));
    return t;
}

// 0x5F7660
CTask* CPedGroupIntelligence::GetTask(CPed* ped, PedTaskPairs& taskPairs) const {
    if (const auto tp = GetPedsTaskPair(ped, taskPairs)) {
        return tp->Task;
    }
    return nullptr;
}

CTask* CPedGroupIntelligence::GetTaskDefault(CPed* ped) {
    return GetTask(ped, m_DefaultPedTaskPairs);
}

// 0x5F8690
CTask* CPedGroupIntelligence::GetTaskScriptCommand(CPed* ped) {
    return GetTask(ped, m_ScriptCommandPedTaskPairs);
}

// 0x5F8620
CTask* CPedGroupIntelligence::GetTaskSecondary(CPed* ped) {
    return GetTask(ped, m_SecondaryPedTaskPairs);
}

// 0x5F8650
eSecondaryTask CPedGroupIntelligence::GetTaskSecondarySlot(CPed* ped) {
    if (const auto tp = GetPedsTaskPair(ped, m_SecondaryPedTaskPairs)) {
        return tp->Slot;
    }
    // 0x5F8650: the exe returns -1 (`or eax, 0xFFFFFFFF`) when the ped has no pair. Must stay defined in the run build (NDEBUG makes NOTSA_UNREACHABLE UB)
    return TASK_SECONDARY_INVALID;
}

// 0x5FC4A0
void CPedGroupIntelligence::Process() {
    ProcessIgnorePlayerGroup();

#ifdef NOTSA_STATEHASH
    const bool grp75 = (m_CurrentEvent || m_HighestPriorityEvent) && notsa::rr::Grp75Want(); // BOOTLOG75 (log only)
    const int grp75Id = grp75 ? CPedGroups::GetGroupId(m_pPedGroup) : -1;
    if (grp75) {
        char mem[200]; int o = 0;
        for (int32 i = 0; i < 8; i++) {
            const CPed* const p = m_pPedGroup->GetMembership().GetMember(i);
            o += std::snprintf(mem + o, sizeof(mem) - o, "%s%d", i ? "," : "", p ? (int)GetPedPool()->GetIndex(const_cast<CPed*>(p)) : -1);
            if (p) o += std::snprintf(mem + o, sizeof(mem) - o, ":%d", (int)p->m_nModelIndex);
        }
        notsa::rr::BootLog75("I", "group=%d members=%s count=%d mission=%d cur=%d high=%d primaryAlloc=%d respAlloc=%d responding=%d curValid=%d", grp75Id, mem, (int)m_pPedGroup->GetMembership().CountMembers(),
            (int)m_pPedGroup->m_bIsMissionGroup, m_CurrentEvent ? (int)m_CurrentEvent->GetEvent().GetEventType() : -1, m_HighestPriorityEvent ? (int)m_HighestPriorityEvent->GetEvent().GetEventType() : -1,
            m_PrimaryTaskAllocator ? 1 : 0, m_EventResponseTaskAllocator ? 1 : 0, IsGroupResponding() ? 1 : 0, IsCurrentEventValid() ? 1 : 0);
    }
#endif
    if (m_CurrentEvent && !m_PrimaryTaskAllocator) {
        if (!IsGroupResponding() || !IsCurrentEventValid()) {
#ifdef NOTSA_STATEHASH
            if (grp75) notsa::rr::BootLog75("D", "group=%d current event %d dropped", grp75Id, (int)m_CurrentEvent->GetEvent().GetEventType());
#endif
            delete std::exchange(m_CurrentEvent, nullptr);
            delete std::exchange(m_EventResponseTaskAllocator, nullptr);
        }
    }

    bool hasMemberListChanged{};
    // exe 0x5FC4B1..0x5FC604: compares the 8 task-pair slots with the 8 member SLOTS (7 followers + the leader in slot 7), nulls included (a vacated slot is cleared).
    // `GetMembers()` skips null slots, so enumerating it numbered the present members 0,1,2.. and put the leader (slot 7) into follower slot 0 => the Random allocator gave every ped a follower task
    for (int32 i = 0; i < (int32)m_PedTaskPairs.size(); i++) {
        CPed* const mem = m_pPedGroup->GetMembership().GetMember(i);
        if (m_PedTaskPairs[i].Ped == mem) {
            continue;
        }
        m_PedTaskPairs[i].Ped          = mem;
        m_SecondaryPedTaskPairs[i].Ped = mem;
        m_DefaultPedTaskPairs[i].Ped   = mem;
        hasMemberListChanged             = true;
    }
#ifdef NOTSA_STATEHASH
    if (grp75 && hasMemberListChanged) {
        notsa::rr::BootLog75("M", "group=%d memberListChanged branch=%s", grp75Id, m_PrimaryTaskAllocator ? "primaryAlloc" : !m_CurrentEvent ? "noEvent" : m_EventResponseTaskAllocator ? "respAlloc" : "compute");
    }
#endif
    if (hasMemberListChanged) {
        if (m_PrimaryTaskAllocator) { // 0x5FC616
            m_PrimaryTaskAllocator->AllocateTasks(this);
        } else { // 0x5FC620
            ComputeDefaultTasks(nullptr);
            ComputeScriptCommandTasks();
            if (m_CurrentEvent) { // 0x5FC659
                if (m_EventResponseTaskAllocator) { // 0x5FC65E
                    FlushTasks(m_PedTaskPairs, nullptr);
                    m_EventResponseTaskAllocator->AllocateTasks(this);
                } else {
                    m_EventResponseTaskAllocator = ComputeEventResponseTasks();
                }
            }
        }
    }

    CEvent* eventToAdd{};
    if (m_HighestPriorityEvent) { // 0x5FC6A2
        if (ShouldSetHighestPriorityEventAsCurrent()) {
#ifdef NOTSA_STATEHASH
            if (grp75) notsa::rr::BootLog75("H", "group=%d highest event %d becomes current (was %d)", grp75Id, (int)m_HighestPriorityEvent->GetEvent().GetEventType(), m_CurrentEvent ? (int)m_CurrentEvent->GetEvent().GetEventType() : -1);
#endif
            delete std::exchange(m_CurrentEvent, std::exchange(m_HighestPriorityEvent, nullptr));
            if (notsa::bugfixes::GenericUB) {
                if (m_PrimaryTaskAllocator == m_EventResponseTaskAllocator) {
                    m_PrimaryTaskAllocator = nullptr;
                }
            }
            delete std::exchange(m_EventResponseTaskAllocator, nullptr); // 0x5FC74F: delete + null BEFORE ComputeEventResponseTasks
            m_EventResponseTaskAllocator = ComputeEventResponseTasks();
        } else if ( // 0x5FC6F6
               m_HighestPriorityEvent->GetEvent().GetEventType() == m_CurrentEvent->GetEvent().GetEventType()
            && m_HighestPriorityEvent->GetEvent().CanBeInterruptedBySameEvent()
        ) {
            eventToAdd = m_HighestPriorityEvent->Clone();
        }
    }

    if (m_PrimaryTaskAllocator && !m_PrimaryTaskAllocator->ProcessGroup(this)) { // 0x5FC770
        delete std::exchange(m_PrimaryTaskAllocator, nullptr);
    }

    if (m_HighestPriorityEvent && m_CurrentEvent != m_HighestPriorityEvent) { // 0x5FC792
        delete std::exchange(m_HighestPriorityEvent, nullptr);
    }

    if (!m_PrimaryTaskAllocator && m_CurrentEvent) { // 0x5FC7A7
        if (m_EventResponseTaskAllocator) {
            // 0x5FC7C1: the exe calls ProcessGroup (vtbl+8) and DISCARDS the result (no store to +0x290). Storing it here made the primary allocator
            // alias the event-response one, which the exe never does (-> double delete / dangling primary -> jump through a recycled object's vtable).
            (void)m_EventResponseTaskAllocator->ProcessGroup(this);
        }
    }

    if (eventToAdd) { // 0x5FC7C6
        AddEvent(eventToAdd);
    }
    delete eventToAdd;
}

// 0x5F7410
void CPedGroupIntelligence::SetPrimaryTaskAllocator(CTaskAllocator* ta) {
    if (notsa::bugfixes::GenericUB) {
        if (m_EventResponseTaskAllocator == m_PrimaryTaskAllocator) {
            m_EventResponseTaskAllocator = nullptr;
        }
    }
    delete std::exchange(m_PrimaryTaskAllocator, ta);
}

// 0x5F8510
void CPedGroupIntelligence::SetEventResponseTask(CPed* ped, bool hasMainTask, const CTask& mainTask, bool hasSecondaryTask, const CTask& secondaryTask, eSecondaryTask slot) {
    if (hasMainTask) {
        SetTask(ped, mainTask, m_PedTaskPairs);
    }
    if (hasSecondaryTask) {
        SetTask(ped, secondaryTask, m_SecondaryPedTaskPairs, slot, false);
    }
}

// 0x5F76C0
bool CPedGroupIntelligence::ReportFinishedTask(const CPed* ped, const CTask* task, PedTaskPairs& taskPairs) {
    for (auto& tp : taskPairs) {
        if (tp.Ped != ped) {
            continue;
        }
        // 0x5F76DA..0x5F76F1: the exe asks for the types only for a pair of this ped that holds a task (the stored task first); the port read `task`'s type on entry (null task => fault)
        if (!tp.Task || tp.Task->GetTaskType() != task->GetTaskType()) {
            continue;
        }
        delete std::exchange(tp.Task, nullptr);
        return true;
    }
    return false;
}

// 0x5F86F0
bool CPedGroupIntelligence::ReportFinishedTask(const CPed* ped, const CTask* task) {
    if (ReportFinishedTask(ped, task, m_ScriptCommandPedTaskPairs)) {
        return true;
    }
    if (ReportFinishedTask(ped, task, m_PedTaskPairs)) {
        return true;
    }
    ReportFinishedTask(ped, task, m_SecondaryPedTaskPairs);
    ReportFinishedTask(ped, task, m_DefaultPedTaskPairs);
    return false; // Yes, it's `false` - Intended or not, no clue, but the return value of this function isn't used in any of the xrefs.
}

// 0x5F7540
void CPedGroupIntelligence::SetTask(CPed* ped, const CTask& task, PedTaskPairs& taskPairs, eSecondaryTask slot, bool force) const {
    // Commented out as script tasks are `new`'d, and deleted after this finishes.
    //assert(!GetTaskPool()->IsObjectValid(&task)); // Shouldn't be `new`'d [Keep in mind that there might be false positives]

    const auto tp = GetPedsTaskPair(ped, taskPairs);
    if (!tp) {
        return;
    }
    if (tp->Task && (force || tp->Task->GetTaskType() != task.GetTaskType())) {
        delete std::exchange(tp->Task, task.Clone());
        tp->Slot = slot;
    } else if (!tp->Task) {
        tp->Task = task.Clone();
        tp->Slot = slot;
    }
}

// 0x5F8560
void CPedGroupIntelligence::SetScriptCommandTask(CPed* ped, const CTask& task) {
    SetTask(ped, task, m_ScriptCommandPedTaskPairs, TASK_SECONDARY_INVALID, true); // 0x5F8560: `push 1` (force) - the script command replaces the stored task even if it is of the same type
}

// @unk
void CPedGroupIntelligence::SetDefaultTask(CPed* ped, const CTask& task) {
    SetTask(ped, task, m_DefaultPedTaskPairs);
}

// separated this out for readability @ 0x5FC6A2
bool CPedGroupIntelligence::ShouldSetHighestPriorityEventAsCurrent() {
    assert(m_HighestPriorityEvent);

    // No current event?
    if (!m_CurrentEvent) {
        return true;
    }

    // Same type, but the new event can't interrupt the same event?
    if (m_HighestPriorityEvent->GetEvent().GetEventType() == m_CurrentEvent->GetEvent().GetEventType()) {
        if (!m_HighestPriorityEvent->GetEvent().CanBeInterruptedBySameEvent()) { // 0x5FC6D9: vtbl+0x3c is called on the HIGHEST priority event (port asked the current one)
            return false;
        }
    }

    // Event with higher priority takes precedence
    return m_HighestPriorityEvent->BaseEventTakesPriorityOverBaseEvent(*m_CurrentEvent);
}

// 0x5F79C0
void CPedGroupIntelligence::FlushTasks(PedTaskPairs& taskPairs, CPed* ped) {
    for (auto& tp : taskPairs) {
        if (ped && tp.Ped != ped) {
            continue;
        }
        delete std::exchange(tp.Task, nullptr);
    }
}

// 0x5FB280
void CPedGroupIntelligence::SetDefaultTaskAllocator(const CPedGroupDefaultTaskAllocator& ta) {
    m_DefaultTaskAllocator = &ta;
    for (auto& tp : m_DefaultPedTaskPairs) {
        delete std::exchange(tp.Task, nullptr);
    }
    m_DefaultTaskAllocator->AllocateDefaultTasks(m_pPedGroup, nullptr);
}

// 0x5FBB70
void CPedGroupIntelligence::SetDefaultTaskAllocatorType(ePedGroupDefaultTaskAllocatorType taType) {
    SetDefaultTaskAllocator(CPedGroupDefaultTaskAllocators::Get(taType));
}

// 0x5F88D0
void CPedGroupIntelligence::ComputeDefaultTasks(CPed* ped) {
    FlushTasks(m_DefaultPedTaskPairs, ped);
    m_DefaultTaskAllocator->AllocateDefaultTasks(m_pPedGroup, ped);
}

// 0x5F87A0
void CPedGroupIntelligence::ProcessIgnorePlayerGroup() {
    if (!FindPlayerWanted()->m_bEverybodyBackOff) {
        return;
    }
    if (m_CurrentEvent) {
        switch (m_CurrentEvent->GetEvent().GetEventType()) {
        case EVENT_LEADER_ENTRY_EXIT:
        case EVENT_LEADER_ENTERED_CAR_AS_DRIVER:
            return;
        }
    }
    if (FindPlayerPed() != m_pPedGroup->GetMembership().GetLeader()) {
        if (!m_CurrentEvent) {
            return;
        }
        const auto src = m_CurrentEvent->GetEvent().GetSourceEntity();
        if (!src || !src->GetIsTypePed()) {
            return;
        }
        const auto grp = src->AsPed()->GetGroup();
        if (!grp || grp->GetMembership().GetLeader() != FindPlayerPed()) {
            return;
        }
    }
    delete std::exchange(m_CurrentEvent, nullptr);
    delete std::exchange(m_EventResponseTaskAllocator, nullptr);
    FlushTasks(m_PedTaskPairs, nullptr);
    FlushTasks(m_SecondaryPedTaskPairs, nullptr);
}

// 0x5F8780
void CPedGroupIntelligence::ReportAllBarScriptTasksFinished() {
    ReportAllTasksFinished(m_PedTaskPairs);
    ReportAllTasksFinished(m_SecondaryPedTaskPairs);
}

// 0x5F7730
void CPedGroupIntelligence::ReportAllTasksFinished(PedTaskPairs& taskPairs) {
    for (auto& tp : taskPairs) {
        delete tp.Task;
        tp.Task = nullptr;
    }
}

// 0x5F77A0
bool CPedGroupIntelligence::IsCurrentEventValid() {
    if (m_CurrentEvent) {
        const auto event = &m_CurrentEvent->GetEvent();
        if (event->GetEventType() == EVENT_PLAYER_COMMAND_TO_GROUP) {
            if (const auto src = event->GetSourceEntity()) {
                if (src->GetIsTypePed()) {
                    if (m_pPedGroup->GetMembership().IsMember(src->AsPed())) {
                        return false;
                    }
                }
            }
        }
    }
    return true;
}

// 0x5F7760
bool CPedGroupIntelligence::IsGroupResponding() {
    const auto CheckTaskPairs = [](PedTaskPairs& tps) {
        for (auto& tp : tps) {
            if (tp.Ped && tp.Task) {
                return true;
            }
        }
        return false;
    };
    return CheckTaskPairs(m_PedTaskPairs)
        || CheckTaskPairs(m_SecondaryPedTaskPairs);
}

// 0x5F7440
void CPedGroupIntelligence::SetEventResponseTaskAllocator(CTaskAllocator* ta) {
    delete std::exchange(m_EventResponseTaskAllocator, ta);
}

// 0x5FC440
CTaskAllocator* CPedGroupIntelligence::ComputeEventResponseTasks() {
    FlushTasks(m_PedTaskPairs, nullptr);
    FlushTasks(m_SecondaryPedTaskPairs, nullptr);
#ifdef NOTSA_STATEHASH
    if (notsa::rr::Grp75Want()) { // BOOTLOG75 (log only)
        const int id = CPedGroups::GetGroupId(m_pPedGroup);
        notsa::rr::BootLog75("R", "group=%d ComputeEventResponseTasks event=%d count=%d leader=%d", id, (int)m_CurrentEvent->GetEvent().GetEventType(), (int)m_pPedGroup->GetMembership().CountMembers(),
            m_pPedGroup->GetMembership().GetLeader() ? 1 : 0);
        CTaskAllocator* const ta = CGroupEventHandler::ComputeEventResponseTasks(*m_CurrentEvent, m_pPedGroup);
        notsa::rr::BootLog75("R", "group=%d ComputeEventResponseTasks done alloc=%d", id, ta ? 1 : 0);
        return ta;
    }
#endif
    return CGroupEventHandler::ComputeEventResponseTasks(*m_CurrentEvent, m_pPedGroup);
}

// 0x5F7800
void CPedGroupIntelligence::ComputeScriptCommandTasks() {
    // The new (ped, task) for each member slot
    struct PedTask { CPed* Ped{}; CTask* Task{}; };
    std::array<PedTask, TOTAL_PED_GROUP_MEMBERS> updated{};

    // Follow the members of the group: If a slot's ped changed, take over the task of the ped from wherever it was before (or none)
    for (auto&& [i, tp] : rngv::enumerate(m_ScriptCommandPedTaskPairs)) {
        auto* const member = m_pPedGroup->GetMembership().GetMember((int32)i);
        updated[i].Ped  = tp.Ped;
        updated[i].Task = tp.Task;
        if (member != tp.Ped) {
            updated[i].Ped = member;
            CTask* task{};
            for (auto& other : m_ScriptCommandPedTaskPairs) {
                if (other.Ped == member) {
                    task = other.Task;
                    break;
                }
            }
            updated[i].Task = task;
        }
    }

    // Delete tasks that didn't end up in the new list
    for (auto& tp : m_ScriptCommandPedTaskPairs) {
        if (!tp.Task) {
            continue;
        }
        const auto it = rng::find(updated, tp.Ped, &PedTask::Ped);
        if (it != updated.end() && it->Task) {
            continue;
        }
        delete tp.Task; // 0x5F78E5 - Virtual destructor
        tp.Ped  = nullptr;
        tp.Task = nullptr;
    }

    for (auto&& [i, tp] : rngv::enumerate(m_ScriptCommandPedTaskPairs)) {
        tp.Ped  = updated[i].Ped;
        tp.Task = updated[i].Task;
    }
}
