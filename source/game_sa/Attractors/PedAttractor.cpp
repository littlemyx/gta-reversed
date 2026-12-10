#include "StdInc.h"

#include "PedAttractor.h"
#include "portable/sh13log.h" // SH13 debug logs (NOTSA_STATEHASH only)
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
// BOOTLOG121 (log only, pure reads): m126 ped pool slot 16 attractor rows
#define ATTR121_ON(ped) (notsa::rr::BootLog121PedSlot(ped, 16) && notsa::rr::BootLog121On(notsa::rr::BL121_ATTR))
#endif

#include "Tasks/TaskTypes/TaskComplexGoToAttractor.h"
#include "Tasks/TaskTypes/TaskComplexWaitAtAttractor.h"
#include "Tasks/TaskTypes/TaskComplexUseAttractor.h"
#include "Tasks/TaskTypes/TaskComplexUsePairedAttractor.h"
#include "Tasks/TaskTypes/TaskSimpleStandStill.h"

void CPedAttractor::InjectHooks() {
    RH_ScopedVirtualClass(CPedAttractor, 0x86C538, 6);
    RH_ScopedCategory("Attractors");

    RH_ScopedInstall(Constructor, 0x5EDFB0);
    RH_ScopedInstall(Destructor, 0x5EC410);

    RH_ScopedInstall(SetTaskForPed, 0x5EECA0);
    RH_ScopedInstall(RegisterPed, 0x5EEE30);
    RH_ScopedInstall(DeRegisterPed, 0x5EC5B0);
    RH_ScopedInstall(IsRegisteredWithPed, 0x5EB4C0);
    RH_ScopedInstall(IsAtHeadOfQueue, 0x5EB530);
    RH_ScopedInstall(GetTaskForPed, 0x5EC500);
    RH_ScopedInstall(GetQueueSlot, 0x5EB550);
    //RH_ScopedInstall(GetNoOfRegisteredPeds, 0xdeadbeef, { .Reversed = false }); // Address incorrect
    RH_ScopedInstall(GetHeadOfQueue, 0x5EB590);
    RH_ScopedInstall(GetTailOfQueue, 0x5EB5B0);
    RH_ScopedInstall(HasEmptySlot, 0x5EAF10);
    //RH_ScopedInstall(ComputeFreeSlot, 0x0, { .Reversed = false });
    RH_ScopedInstall(ComputeDeltaPos, 0x5E9600);
    RH_ScopedInstall(ComputeDeltaHeading, 0x5E9640);
    RH_ScopedInstall(ComputeAttractTime, 0x5E95E0);
    RH_ScopedOverloadedInstall(ComputeAttractPos, "v", 0x5EA110, void(CPedAttractor::*)(int32, CVector&));
    RH_ScopedOverloadedInstall(ComputeAttractHeading, "v", 0x5EA1C0, void(CPedAttractor::*)(int32, float&));
    RH_ScopedInstall(BroadcastDeparture, 0x5EF160);
    RH_ScopedInstall(BroadcastArrival, 0x5EEF80);
    RH_ScopedInstall(AbortPedTasks, 0x5EAF60);
}

// 0x5EAFD0
void* CPedAttractor::operator new(size_t size) {
    return GetPedAttractorPool()->New();
}

// 0x5EAFE0
void CPedAttractor::operator delete(void* object) {
    GetPedAttractorPool()->Delete(static_cast<CPedAttractor*>(object));
}

// 0x5EDFB0
CPedAttractor::CPedAttractor(
    C2dEffectPedAttractor* fx,
    CEntity*               entity,
    eMoveState             moveState,
    size_t                 maxNoOfPeds,
    float                  spacing,
    float                  achieveQueueTime,
    float                  achieveQueueShuffleTime,
    float                  arriveRange,
    float                  headingRange,
    float                  deltaPos,
    float                  deltaHeading
) :
    m_Fx{fx},
    m_Entity{entity},
    m_MoveState{moveState},
    m_MaxNumPeds{maxNoOfPeds},
    m_Spacing{spacing},
    m_AchieveQueueTime{achieveQueueTime},
    m_AchieveQueueShuffleTime{achieveQueueShuffleTime},
    m_ArriveRange{arriveRange},
    m_HeadingRange{headingRange},
    m_DeltaPos{deltaPos},
    m_DeltaHeading{deltaHeading}
{
    const CMatrix mat = entity
        ? entity->GetMatrix()
        : CMatrix::Unity();
    m_Pos      = CPedAttractorManager::ComputeEffectPos(fx, mat);
    m_QueueDir = CPedAttractorManager::ComputeEffectQueueDir(fx, mat);
    m_UseDir   = CPedAttractorManager::ComputeEffectUseDir(fx, mat);

    // exe 0x5EE15A calls 0x821BB5 = sprintf(dst, fx->m_szScriptName) (the name as format, i.e. an unbounded copy for names without %); the script name may fill all 8 bytes of C2dEffectPedAttractor::m_szScriptName (FileLoader's strcpy
    // of the IDE/IPL word spills its NUL into the next byte), where strcpy_s rejects it. Copy the 8 bytes like the exe does (no NUL past the buffer).
    strncpy(m_ScriptName, fx->m_szScriptName, sizeof(m_ScriptName));
}

void CPedAttractor::Shutdown() {
    ms_tasks.clear();
}

// 0x5EECA0
void CPedAttractor::SetTaskForPed(CPed* ped, CTask* task) {
#ifdef NOTSA_STATEHASH
    if (ATTR121_ON(ped)) {
        const auto it = rng::find(m_PedTaskPairs, ped, &CPedTaskPair::Ped);
        notsa::rr::BootLog121Row(notsa::rr::BL121_ATTR, "at.settask", ped, "attractor,type,task,taskType,hadPair,oldTask,oldUsed,tasks", { (const void*)this, (int)GetType(), (const void*)task, task ? (int)task->GetTaskType() : -1,
            it != m_PedTaskPairs.end() ? 1 : 0, (const void*)(it != m_PedTaskPairs.end() ? it->Task : nullptr), it != m_PedTaskPairs.end() ? (int)it->UsedTask : -1, (int)ms_tasks.size() }, false, true);
    }
#endif
    if (const auto pair = rng::find(m_PedTaskPairs, ped, &CPedTaskPair::Ped); pair != m_PedTaskPairs.end()) {
        if (!pair->UsedTask && pair->Task) { // 0x5EED79
            // 0x5EED8D: the old, never used task is dropped from `ms_tasks` (only if it is there) and deleted
            if (const auto it = rng::find(ms_tasks, pair->Task); it != ms_tasks.end()) {
                ms_tasks.erase(it);
            }
            delete pair->Task; // 0x5EEDD9
        }
        pair->Task     = task;
        pair->UsedTask = false;
    } else {
        m_PedTaskPairs.emplace_back(CPedTaskPair{ .Ped = ped, .Task = task }); // 0x5EED19
    }
    ms_tasks.emplace_back(task); // 0x5EEDF2 / 0x5EED5E: both paths register the new task as "not taken yet" (GetTaskForPed removes it again)
}

// 0x5EEE30
bool CPedAttractor::RegisterPed(CPed* ped) {
#ifdef NOTSA_STATEHASH
    if (ATTR121_ON(ped)) {
        notsa::rr::BootLog121Row(notsa::rr::BL121_ATTR, "at.reg", ped, "attractor,type,fx,attract,arrived,max,inAttract", { (const void*)this, (int)GetType(), (const void*)m_Fx, (int)m_AttractPeds.size(), (int)m_ArrivedPeds.size(), (int)m_MaxNumPeds,
            rng::contains(m_AttractPeds, ped) ? 1 : 0 }, false, true);
    }
#endif
    if (const auto it = rng::find(m_AttractPeds, ped); it != m_AttractPeds.end()) {
        m_AttractPeds.erase(it);
        return false;
    }
    if (m_AttractPeds.size() + m_ArrivedPeds.size() >= m_MaxNumPeds) {
        return false;
    }
    m_AttractPeds.emplace_back(ped); // 0x5EEED1 (ecx = the +0xC array, i.e. `m_AttractPeds`): the ped is on its way, not in the queue yet
    const auto idx = (int32)(m_ArrivedPeds.size()); // 0x5EEED6: the next free queue slot
    SetTaskForPed(ped, new CTaskComplexGoToAttractor{
        this,
        ComputeAttractPos(idx),
        ComputeAttractHeading(idx),
        m_AchieveQueueTime,
        idx,
        m_MoveState
    });
    return true;
}

// 0x5EC5B0
bool CPedAttractor::DeRegisterPed(CPed* ped) {
#ifdef NOTSA_STATEHASH
    if (ATTR121_ON(ped)) {
        notsa::rr::BootLog121Row(notsa::rr::BL121_ATTR, "at.dereg", ped, "attractor,type,fx,attract,arrived,max,inAttract,inArrived", { (const void*)this, (int)GetType(), (const void*)m_Fx, (int)m_AttractPeds.size(), (int)m_ArrivedPeds.size(), (int)m_MaxNumPeds,
            rng::contains(m_AttractPeds, ped) ? 1 : 0, rng::contains(m_ArrivedPeds, ped) ? 1 : 0 }, false, true);
    }
#endif
    // 0x5EC5C3: the pair is erased only if it exists
    if (const auto pair = rng::find(m_PedTaskPairs, ped, &CPedTaskPair::Ped); pair != m_PedTaskPairs.end()) {
        m_PedTaskPairs.erase(&*pair);
    }
    // 0x5EC610: a ped that is still on its way (+0x10 = m_AttractPeds) is just dropped from that list, an arrived one goes through BroadcastDeparture (vtable +0x14)
    if (const auto it = rng::find(m_AttractPeds, ped); it != m_AttractPeds.end()) {
        m_AttractPeds.erase(it);
        return true;
    }
    return BroadcastDeparture(ped);
}

// 0x5EB4C0
bool CPedAttractor::IsRegisteredWithPed(const CPed* ped) const {
    return rng::contains(m_AttractPeds, ped)
        || rng::contains(m_ArrivedPeds, ped);
}

// 0x5EB530
bool CPedAttractor::IsAtHeadOfQueue(CPed* ped) {
    // 0x5EB530: compares the first slot of the vector without looking at the size (an emptied queue still holds the ped that left last in slot 0)
    return *m_ArrivedPeds.begin() == ped;
}

// 0x5EC500
CTask* CPedAttractor::GetTaskForPed(CPed* ped) {
    const auto it = rng::find(m_PedTaskPairs, ped, &CPedTaskPair::Ped);
    if (it == m_PedTaskPairs.end()) {
        return nullptr;
    }
    if (!it->UsedTask) {
        // 0x5EC561-0x5EC592: when the task is not in ms_tasks the exe just marks the pair as used (no erase)
        if (const auto tit = rng::find(ms_tasks, it->Task); tit != ms_tasks.end()) {
            ms_tasks.erase(tit);
        }
    }
    it->UsedTask = true;
    return it->Task;
}

// 0x5EB550
int32 CPedAttractor::GetQueueSlot(const CPed* ped) {
    // 0x5EB550: -1 when the ped is not in the queue
    const auto it = rng::find(m_ArrivedPeds, ped);
    return it == m_ArrivedPeds.end() ? -1 : (int32)rng::distance(m_ArrivedPeds.begin(), it);
}

// 0x5EB590
CPed* CPedAttractor::GetHeadOfQueue() const {
    return m_ArrivedPeds.empty()
        ? nullptr
        : m_ArrivedPeds.front();
}

// 0x5EB5B0
CPed* CPedAttractor::GetTailOfQueue() const {
    return m_ArrivedPeds.empty()
        ? nullptr
        : m_ArrivedPeds.back();
}

int32 CPedAttractor::ComputeFreeSlot() {
    assert(0);
    return 0;
}

// 0x5E9600
float CPedAttractor::ComputeDeltaPos() const {
    SH13_ATTR("D CPedAttractor::ComputeDeltaPos", "");
    return CGeneral::GetRandomNumberInRange(-m_DeltaPos, m_DeltaPos);
}

// 0x5E9640
float CPedAttractor::ComputeDeltaHeading() const {
    SH13_ATTR("D CPedAttractor::ComputeDeltaHeading", "");
    return CGeneral::GetRandomNumberInRange(-m_DeltaHeading, m_DeltaHeading);
}

// inlined
// 0x5E95E0
void CPedAttractor::ComputeAttractTime(int32 unused, bool time1_or_time2, float& outTime) const {
    if (time1_or_time2)
        outTime = m_AchieveQueueShuffleTime;
    else
        outTime = m_AchieveQueueTime;
}

// 0x5EA110
void CPedAttractor::ComputeAttractPos(int32 pedId, CVector& outPos) {
    if (m_Fx) {
        // 0x5EA121: `(n * dir.c) * spacing` per component (not `(spacing * n) * dir.c`)
        const auto n = (float)pedId;
        outPos.x = m_Pos.x - (n * m_QueueDir.x) * m_Spacing;
        outPos.y = m_Pos.y - (n * m_QueueDir.y) * m_Spacing;
        outPos.z = m_Pos.z - (n * m_QueueDir.z) * m_Spacing;

        if (pedId) {
            outPos.x += ComputeDeltaPos();
            outPos.y += ComputeDeltaPos();
        }
    }
}

// bQueue - bad name?
// 0x5EA1C0
void CPedAttractor::ComputeAttractHeading(int32 bQueue, float& heading) {
    if (m_Fx) {
        // 0x5EA1D5: picks the queue (+0x68) or the use (+0x74) direction, `m_UseDir` itself is NOT overwritten
        const CVector& dir = bQueue ? m_QueueDir : m_UseDir;
        heading = CGeneral::GetRadianAngleBetweenPoints(dir.x, dir.y, 0.0f, 0.0f);
        if (bQueue)
            heading += CPedAttractor::ComputeDeltaHeading();
    }
}

// 0x5EF160
bool CPedAttractor::BroadcastDeparture(CPed* ped) {
    // The queue is the second list (+0x20, `m_ArrivedPeds`): everyone behind the leaving ped shuffles forward by one slot
    const auto it = rng::find(m_ArrivedPeds, ped);
    if (it == m_ArrivedPeds.end()) {
        return false;
    }
    const auto idx = (int32)rng::distance(m_ArrivedPeds.begin(), it);
    const auto numArrived = (int32)m_ArrivedPeds.size();
    for (auto i = idx + 1; i < numArrived; ++i) { // 0x5EF1C6
        const auto slot = i - 1;
        CPed* const queuedPed = m_ArrivedPeds[i];
        const CVector pos     = ComputeAttractPos(slot); // 0x5EF1F5 (vtable +0xC)
        const float   heading = ComputeAttractHeading(slot); // 0x5EF203 (vtable +0x10)
        SetTaskForPed(queuedPed, new CTaskComplexSequence{
            new CTaskSimpleStandStill{ 2000 * i },
            new CTaskComplexGoToAttractor{ this, pos, heading, m_AchieveQueueShuffleTime, slot, PEDMOVE_WALK },
        });
    }
    if (const auto pair = rng::find(m_PedTaskPairs, ped, &CPedTaskPair::Ped); pair != m_PedTaskPairs.end()) { // 0x5EF2F8
        m_PedTaskPairs.erase(&*pair);
    }
    m_ArrivedPeds.erase(m_ArrivedPeds.begin() + idx); // 0x5EF32A
    for (auto* const attractedPed : m_AttractPeds) { // 0x5EF371
        const auto n = (int32)(m_ArrivedPeds.size());
        const CVector pos     = ComputeAttractPos(n);
        const float   heading = ComputeAttractHeading(n);
        SetTaskForPed(attractedPed, new CTaskComplexGoToAttractor{ this, pos, heading, m_AchieveQueueTime, n, PEDMOVE_WALK });
    }
    return true;
}

// 0x5EEF80
bool CPedAttractor::BroadcastArrival(CPed* ped) {
#ifdef NOTSA_STATEHASH
    const bool log121 = ATTR121_ON(ped);
    int br121 = 0; // 1 = WaitAtAttractor, 2 = UsePairedAttractor, 3 = UseAttractor
    if (log121) {
        notsa::rr::BootLog121Row(notsa::rr::BL121_ATTR, "at.bcast", ped, "attractor,type,fx,entity,attract,arrived,max,alreadyArrived,inAttract,head,headIsPed,pairs", { (const void*)this, (int)GetType(), (const void*)m_Fx, (const void*)GetEntity(),(int)m_AttractPeds.size(),
            (int)m_ArrivedPeds.size(), (int)m_MaxNumPeds, rng::contains(m_ArrivedPeds, ped) ? 1 : 0, rng::contains(m_AttractPeds, ped) ? 1 : 0, (const void*)GetHeadOfQueue(), GetHeadOfQueue() == ped ? 1 : 0, (int)m_PedTaskPairs.size() }, false, true);
    }
#endif
    if (!rng::contains(m_ArrivedPeds, ped)) {
        m_ArrivedPeds.emplace_back(ped); // 0x5EEFCB
        if (const auto it = rng::find(m_AttractPeds, ped); it != m_AttractPeds.end()) { // 0x5EEFD0 (guarded)
            m_AttractPeds.erase(it); // 0x5EF002
        }
        for (auto* const attractedPed : m_AttractPeds) { // 0x5EF098
            const auto idx = (int32)(m_ArrivedPeds.size());
            SetTaskForPed(attractedPed, new CTaskComplexGoToAttractor{ // 0x5EF090
                this,
                ComputeAttractPos(idx),
                ComputeAttractHeading(idx),
                m_AchieveQueueTime,
                idx,
                PEDMOVE_WALK // 0x5EF06E: literal 4, not m_MoveState
            });
        }
    }

    if (!IsAtHeadOfQueue(ped)) { // 0x5EF129
#ifdef NOTSA_STATEHASH
        br121 = 1;
#endif
        SetTaskForPed(ped, new CTaskComplexWaitAtAttractor{ this, GetQueueSlot(ped) });
    } else if (GetType() == PED_ATTRACTOR_SCRIPTED) { // 0x5EF0D6 - inverted (!)
#ifdef NOTSA_STATEHASH
        br121 = 2;
#endif
        SetTaskForPed(ped, new CTaskComplexUsePairedAttractor{ this });
    } else { // 0x5EF0FA
#ifdef NOTSA_STATEHASH
        br121 = 3;
#endif
        SetTaskForPed(ped, new CTaskComplexUseAttractor{ this });
    }
#ifdef NOTSA_STATEHASH
    if (log121) {
        notsa::rr::BootLog121Row(notsa::rr::BL121_ATTR, "at.bcast.ret", ped, "attractor,branch,attract,arrived,head,headIsPed,pairs", { (const void*)this, br121, (int)m_AttractPeds.size(), (int)m_ArrivedPeds.size(), (const void*)GetHeadOfQueue(),
            GetHeadOfQueue() == ped ? 1 : 0, (int)m_PedTaskPairs.size() }, false, false);
    }
#endif

    return true;
}

// 0x5EAF60
void CPedAttractor::AbortPedTasks() {
    for (auto& p : m_PedTaskPairs) {
        p.Ped = nullptr;
        delete std::exchange(p.Task, nullptr);
        p.Slot = TASK_SECONDARY_INVALID;
    }
    // TODO/NOTE: Why not clear the array?
}
