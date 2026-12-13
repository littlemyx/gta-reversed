#include "StdInc.h"

#include "TaskComplexBeInGroup.h"
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#define BG71(tag, ...) do { if (notsa::rr::Gf71Want(ped)) notsa::rr::BootLog71(ped, tag, __VA_ARGS__); } while (0) // BOOTLOG71 (log only)
#else
#define BG71(tag, ...) do {} while (0)
#endif

void CTaskComplexBeInGroup::InjectHooks() {
    RH_ScopedVirtualClass(CTaskComplexBeInGroup, 0x86E22C, 11);
    RH_ScopedCategory("Tasks/TaskTypes");

    RH_ScopedInstall(Constructor, 0x632E50);
    RH_ScopedInstall(Destructor, 0x632EA0);
    RH_ScopedInstall(MonitorMainGroupTask, 0x633010);
    RH_ScopedInstall(MonitorSecondaryGroupTask, 0x6330B0);
    RH_ScopedVMTInstall(Clone, 0x636BE0);
    RH_ScopedVMTInstall(GetTaskType, 0x632E90);
    RH_ScopedVMTInstall(MakeAbortable, 0x632EB0);
    RH_ScopedVMTInstall(CreateNextSubTask, 0x632F40);
    RH_ScopedVMTInstall(CreateFirstSubTask, 0x632FB0);
    RH_ScopedVMTInstall(ControlSubTask, 0x638AA0);
}

// 0x632E50
CTaskComplexBeInGroup::CTaskComplexBeInGroup(int32 groupId, bool isLeader) : CTaskComplex() {
    m_nGroupId           = groupId;
    m_Ped                = nullptr;
    m_MainTask           = nullptr;
    m_SecondaryTask      = nullptr;
    m_bIsLeader          = isLeader;
    m_nMainTaskId        = TASK_NONE;
    m_nSecondaryTaskSlot = -1;
}

// 0x633010
CTask* CTaskComplexBeInGroup::MonitorMainGroupTask(CPed* ped) {
#ifdef NOTSA_STATEHASH
    {
        const auto gm = CPedGroups::GetGroup(m_nGroupId).GetIntelligence().GetTaskMain(ped);
        BG71("M", "task=%p group=%d groupMain=%p groupMainType=%d stored=%p storedId=%d sub=%d", (const void*)this, (int)m_nGroupId, (const void*)gm, gm ? (int)gm->GetTaskType() : -1,
            (const void*)m_MainTask, (int)m_nMainTaskId, m_pSubTask ? (int)m_pSubTask->GetTaskType() : -1);
        if (notsa::rr::Tp97MonWant()) { // BOOTLOG97 (log only)
            const int gmType = gm ? (int)gm->GetTaskType() : -1;
            notsa::rr::BootLog97Mon(ped, this, (int)m_nGroupId, gm, gmType, m_MainTask, (int)m_nMainTaskId, gm ? ((gm != m_MainTask || gmType != (int)m_nMainTaskId) ? 1 : 0) : -1);
        }
        notsa::rr::BootLog192Mon(ped, this, (int)m_nGroupId, gm, m_MainTask, (int)m_nMainTaskId); // BOOTLOG192 (log only)
    }
#define MA192(p) notsa::rr::BootLog192Abort(p, this, m_pSubTask->MakeAbortable(p))
#else
#define MA192(p) m_pSubTask->MakeAbortable(p)
#endif
    if (const auto groupMainTask = CPedGroups::GetGroup(m_nGroupId).GetIntelligence().GetTaskMain(ped)) {
        if (groupMainTask != m_MainTask || groupMainTask->GetTaskType() != m_nMainTaskId) {
            if (MA192(ped)) {
                m_MainTask = groupMainTask;
                m_nMainTaskId = groupMainTask->GetTaskType();
                BG71("N", "task=%p clone of %p type=%d", (const void*)this, (const void*)groupMainTask, (int)m_nMainTaskId);
                return groupMainTask->Clone();
            }
        }
    } else if (MA192(ped)) {
        m_MainTask = nullptr;
        m_nMainTaskId = TASK_NONE;
        return nullptr;
    }
    return m_pSubTask;
}

// 0x6330B0
void CTaskComplexBeInGroup::MonitorSecondaryGroupTask(CPed* ped) {
    // Check if ped has finished the group task (if any)
    auto& groupIntel = CPedGroups::GetGroup(m_nGroupId).GetIntelligence();
    const auto grpSecTask = groupIntel.GetTaskSecondary(ped);
    const auto pedGrpSecTaskSlot = groupIntel.GetTaskSecondarySlot(ped);
#ifdef FIX_BUGS
    const auto pedGrpSecTask = pedGrpSecTaskSlot != -1 ? ped->GetTaskManager().GetTaskSecondary(pedGrpSecTaskSlot) : nullptr;
#else
    const auto pedGrpSecTask = ped->GetTaskManager().GetTaskSecondary(pedGrpSecTaskSlot);
#endif // FIX_BUGS
    if (m_SecondaryTask == grpSecTask) {
        if (m_SecondaryTask) { // Check if theres any task at all (Not both nullptr)
            // Check if ped has finished the task
            if (!pedGrpSecTask) {
                groupIntel.ReportFinishedTask(ped, m_SecondaryTask);
                m_SecondaryTask = nullptr;
                m_nSecondaryTaskSlot = -1;
            }
        }
    } else { // Group has a new task, apply it to the ped

        // Abort peds task in the previous stored slot
        if (const auto task = ped->GetTaskManager().GetTaskSecondary((eSecondaryTask)m_nSecondaryTaskSlot)) {
            task->MakeAbortable(ped, ABORT_PRIORITY_LEISURE, nullptr);
        }

        // Make sure ped has the task the new task (and abort current)
        if (!pedGrpSecTask || pedGrpSecTask->MakeAbortable(ped)) {
            m_SecondaryTask = grpSecTask;
            m_nSecondaryTaskSlot = pedGrpSecTaskSlot;
            if (grpSecTask) { 
                ped->GetTaskManager().SetTaskSecondary(grpSecTask->Clone(), pedGrpSecTaskSlot);
            }
        }
    }
}

// 0x632EB0
bool CTaskComplexBeInGroup::MakeAbortable(CPed* ped, eAbortPriority priority, const CEvent* event)
{ 
    if (priority == ABORT_PRIORITY_IMMEDIATE) {
        auto& groupIntel = GetGroup().GetIntelligence();
        for (auto task : { &m_MainTask, &m_SecondaryTask }) {
            if (*task && CTask::IsTaskPtr(*task)) {
                groupIntel.ReportFinishedTask(ped, *task);
                *task = nullptr;
            }
        }
    }

    return m_pSubTask->MakeAbortable(ped, priority, event);
}

// 0x632F40
CTask* CTaskComplexBeInGroup::CreateNextSubTask(CPed* ped) {
    BG71("B", "CreateNextSubTask task=%p sub=%d", (const void*)this, m_pSubTask ? (int)m_pSubTask->GetTaskType() : -1);
    auto& intel = GetGroup().GetIntelligence();
    intel.ReportFinishedTask(ped, m_pSubTask);      // Report this task as finished, and proceed
    if (const auto main = intel.GetTaskMain(ped)) { // Return group's main task (if any)
        m_MainTask = main;
        m_nMainTaskId = main->GetTaskType();
        return main->Clone();
    } else {
        m_MainTask = nullptr;
        m_nMainTaskId = TASK_NONE;
        return nullptr;
    }
}

// 0x632FB0
CTask* CTaskComplexBeInGroup::CreateFirstSubTask(CPed* ped) {
    BG71("B", "CreateFirstSubTask task=%p", (const void*)this);
    m_Ped = ped;
    m_Ped->RegisterReference(reinterpret_cast<CEntity**>(&m_Ped));

    // Below code basically the same as `CreateNextSubTask`
    // TODO: Maybe move this into a separate function? (To reduce copy paste)
    auto& intel = GetGroup().GetIntelligence();
    if (const auto main = intel.GetTaskMain(ped)) { // Return group's main task (if any)
        m_MainTask = main;
        m_nMainTaskId = main->GetTaskType();
        return main->Clone();
    } else {
        m_MainTask = nullptr;
        m_nMainTaskId = TASK_NONE;
        return nullptr;
    }
}

// 0x638AA0
CTask* CTaskComplexBeInGroup::ControlSubTask(CPed* ped) {
    BG71("B", "ControlSubTask task=%p sub=%d", (const void*)this, m_pSubTask ? (int)m_pSubTask->GetTaskType() : -1);
    MonitorSecondaryGroupTask(ped);
    return MonitorMainGroupTask(ped);
}
