/*
    Plugin-SDK file
    Authors: GTA Community. See more here
    https://github.com/DK22Pac/plugin-sdk
    Do not delete this comment block. Respect others' work!
*/
#include "StdInc.h"

#include "Task.h"
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#endif

// 0x61A660 (body; scalar deleting dtor is the virtual slot 0)
// The exe's destructors store the vftable (`mov [ecx], 0x86D48C`), so a stale pointer to a deleted task dispatches to the CTask base virtuals.
// MSVC /O2 elides the dead vptr store in an inline `= default` dtor, so this one must stay out of line.
CTask::~CTask() { }

// 0x61A5A0
void* CTask::operator new(size_t size) {
#ifdef NOTSA_PORTABLE
    GetTaskPool()->NotsaCheckAllocSize(size, "task");
#endif
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog193Dump(); // BOOTLOG193 (log only)
    const int ff192 = notsa::rr::BootLog192FF(); // BOOTLOG192 (log only)
    void* const task97 = GetTaskPool()->New();
    notsa::rr::BootLog97New(task97, size); // BOOTLOG97 (log only)
    notsa::rr::BootLog192New(task97, size, ff192); // BOOTLOG192 (log only)
    return task97;
#else
    return GetTaskPool()->New();
#endif
}

// 0x61A5B0
void CTask::operator delete(void* object) {
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog193Dump(); // BOOTLOG193 (log only)
    notsa::rr::BootLog97Del(object); // BOOTLOG97 (log only)
    notsa::rr::BootLog192Del(object); // BOOTLOG192 (log only)
#endif
    GetTaskPool()->Delete(static_cast<CTask*>(object));
}

// 0x421180
void CTask::StopTimer(const CEvent* event) {
    // NOP
}

// 0x61A360
bool CTask::IsGoToTask(CTask* task) {
    switch (task->GetTaskType()) {
    case TASK_SIMPLE_GO_TO_POINT:
    case TASK_SIMPLE_GO_TO_POINT_FINE:
        return true;
    default:
        return false;
    }
}

// 0x61A4B0
bool CTask::IsTaskPtr(CTask* task) {
    // 0x61A4B0-0x61A4F3: the exe walks the used slots and compares the pointer for EQUALITY (a pointer into the middle of a slot is not a task pointer;
    // Pool::IsObjectValid maps it to the slot it lies in)
    auto* const pool = GetTaskPool();
    if (!task) {
        return false;
    }
    for (int32 i = (int32)pool->GetSize() - 1; i >= 0; i--) {
        if (pool->GetAt(i) == task) {
            return true;
        }
    }
    return false;
}

void CTask::InjectHooks() {
    RH_ScopedCategory("Tasks");
    RH_ScopedVirtualClass(CTask, 0x86D48C, 6);

    RH_ScopedInstall(IsTaskPtr, 0x61A4B0);
    RH_ScopedInstall(operator new, 0x61A5A0);
    RH_ScopedInstall(operator delete, 0x61A5B0);
    RH_ScopedVMTInstall(StopTimer, 0x421180);
}
