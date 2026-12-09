#pragma once

#include "TaskComplexWanderCop.h"

class NOTSA_EXPORT_VTABLE CTaskComplexBeCop : public CTaskComplexWanderCop {
public:
    static void InjectHooks();
    static constexpr auto Type = TASK_COMPLEX_BE_COP;

    CTaskComplexBeCop(eMoveState moveState, uint8 dir, CTask* task) : CTaskComplexWanderCop(moveState, dir) { // 0x4993D0: `dir` is the node direction byte (0..7), it was truncated to a bool
        m_pGoToPointAndStandStillTask = static_cast<CTaskComplexGoToPointAndStandStill*>(task);
    };

    eTaskType GetTaskType() const override { return Type; }
    CTask* Clone() const override { // 0x499459-0x49946A: the go-to task is cloned (only when there is one) BEFORE the task itself is allocated (push 0x50 / CTaskPool::New), so the pool slots are taken in that order; `new T(args)` allocates first
        const auto goToClone = m_pGoToPointAndStandStillTask ? m_pGoToPointAndStandStillTask->Clone() : nullptr;
        return new CTaskComplexBeCop(m_nMoveState, m_nDir, goToClone);
    }
};
VALIDATE_SIZE(CTaskComplexBeCop, 0x50);
