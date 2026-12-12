#include "StdInc.h"
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#endif

#include "TaskComplexGoToPointAndStandStill.h"

#include "TaskSimpleGoToPoint.h"
#include "TaskComplexLeaveCar.h"
#include "TaskSimplePause.h"
#include "TaskSimpleStandStill.h"

void CTaskComplexGoToPointAndStandStill::InjectHooks() {
    RH_ScopedVirtualClass(CTaskComplexGoToPointAndStandStill, 0x86fda8, 11);
    RH_ScopedCategory("Tasks/TaskTypes");

    RH_ScopedInstall(Constructor, 0x668120);

    RH_ScopedInstall(GoToPoint, 0x46FE60);
    RH_ScopedVMTInstall(Clone, 0x66CEA0);
    RH_ScopedVMTInstall(GetTaskType, 0x668230);
    RH_ScopedVMTInstall(CreateNextSubTask, 0x66DBA0);
    RH_ScopedVMTInstall(CreateFirstSubTask, 0x66DC40);
    RH_ScopedVMTInstall(ControlSubTask, 0x668570);
}

// 0x668120
CTaskComplexGoToPointAndStandStill::CTaskComplexGoToPointAndStandStill(
    eMoveState moveState,
    const CVector& targetPoint,
    float fRadius,
    float fMoveStateRadius,
    bool bMustOverShootTarget,
    bool bStopExactly,
    /* \/\/\/ NOTSA ARGS \/\/\/ */
    bool bTrackingEntity
) :
    m_moveState{ moveState },
    m_bMustOverShootTarget{ bMustOverShootTarget },
    m_bStopExactly{ bStopExactly },
    m_bTrackingEntity{bTrackingEntity}
{
    GoToPoint(targetPoint, fRadius, fMoveStateRadius);

    if (m_bStopExactly) {
        m_bMustOverShootTarget = false;
        m_fMoveStateRadius     = 0.0f;
        m_fRadius              = std::max(moveState <= PEDMOVE_WALK ? 0.5f : 1.f, m_fRadius);
    }
}

CTaskComplexGoToPointAndStandStill::~CTaskComplexGoToPointAndStandStill() {
    // NOP
}

// 0x66CEA0
CTask* CTaskComplexGoToPointAndStandStill::Clone() const {
    return new CTaskComplexGoToPointAndStandStill(m_moveState, m_vecTargetPoint, m_fRadius, m_fMoveStateRadius, m_bMustOverShootTarget, m_bStopExactly);
}

// 0x66DBA0
CTask* CTaskComplexGoToPointAndStandStill::CreateNextSubTask(CPed* ped) {
    switch (const auto subtt = m_pSubTask->GetTaskType()) {
    case TASK_SIMPLE_STAND_STILL:
        return CreateSubTask(TASK_FINISHED, ped);
    case TASK_COMPLEX_LEAVE_CAR: {
        return CreateSubTask(ped->bInVehicle ? TASK_FINISHED : TASK_SIMPLE_GO_TO_POINT, ped);
    }
    case TASK_SIMPLE_GO_TO_POINT: {
        m_bWasSuccessful = notsa::cast<CTaskSimpleGoToPoint>(m_pSubTask)->gotoPointFlags.m_b03;
        return CreateSubTask(TASK_SIMPLE_STAND_STILL, ped);
    }
    default:
        NOTSA_UNREACHABLE("Invalid Sub-Task Type ({})", subtt);
        return nullptr; // 0x66DC35: default => edi = 0
    }
}

// 0x66DC40
CTask* CTaskComplexGoToPointAndStandStill::CreateFirstSubTask(CPed* ped) {
    m_bNewTarget = false;
    return CreateSubTask(ped->bInVehicle ? TASK_COMPLEX_LEAVE_CAR : TASK_SIMPLE_GO_TO_POINT, ped);
}

// 0x668570
CTask* CTaskComplexGoToPointAndStandStill::ControlSubTask(CPed* ped) {
    if (m_bNewTarget) {
        if (m_pSubTask->MakeAbortable(ped))
            return CreateFirstSubTask(ped);

    } else if (m_pSubTask->GetTaskType() == TASK_SIMPLE_GO_TO_POINT) {
        auto gotoPointTask = static_cast<CTaskSimpleGoToPoint*>(m_pSubTask);
        if (m_moveState == PEDMOVE_RUN) {
            SelectMoveState(gotoPointTask, ped, m_fMoveStateRadius, 100'000'000.0f);
        } else if (m_moveState == PEDMOVE_SPRINT) {
            SelectMoveState(gotoPointTask, ped, m_fMoveStateRadius, 10.0f);
        }
        return m_pSubTask;
    }
    return m_pSubTask;
}

// 0x46FE60
void CTaskComplexGoToPointAndStandStill::GoToPoint(const CVector& targetPoint, float fRadius, float fMoveStateRadius, bool bUpdateTargetEvenIfItsTheSame) {
    if (bUpdateTargetEvenIfItsTheSame || m_vecTargetPoint != targetPoint || m_fMoveStateRadius != fMoveStateRadius) {
#ifdef NOTSA_STATEHASH
        notsa::rr::BootLog172Write("GoToPoint(complex)", this, (int)GetTaskType(), &m_vecTargetPoint, m_fRadius, targetPoint, fRadius); // BOOTLOG172 (log only)
#endif
        m_vecTargetPoint = targetPoint;
        m_fRadius = fRadius;
        m_fMoveStateRadius = fMoveStateRadius;
        m_bNewTarget = true;
    }
}

// 0x668250
void CTaskComplexGoToPointAndStandStill::SelectMoveState(CTaskSimpleGoToPoint* gotoPointTask, CPed* ped, float fMoveStateRadius, float fRunOrSprintRadius) {
    const float dist2DSq = DistanceBetweenPointsSquared2D(gotoPointTask->m_vecTargetPoint, ped->GetPosition());
    gotoPointTask->m_moveState = dist2DSq >= sq(fMoveStateRadius)
        ? dist2DSq >= sq(fRunOrSprintRadius) ? PEDMOVE_SPRINT : PEDMOVE_RUN
        : PEDMOVE_WALK;
}

// 0x6682D0
CTask* CTaskComplexGoToPointAndStandStill::CreateSubTask(eTaskType taskType, CPed* ped) {
    switch (taskType) {
    case TASK_FINISHED:
        return nullptr;
    case TASK_SIMPLE_GO_TO_POINT: {
        const auto tGoToPoint = new CTaskSimpleGoToPoint(m_moveState, m_vecTargetPoint, m_fRadius, false, m_bMustOverShootTarget);

        if (m_bTrackingEntity)
            tGoToPoint->gotoPointFlags.m_b05 = true;

        if (m_moveState == PEDMOVE_RUN)
            SelectMoveState(tGoToPoint, ped, m_fMoveStateRadius, 100'000'000.0f);

        else if (m_moveState == PEDMOVE_SPRINT)
            SelectMoveState(tGoToPoint, ped, m_fMoveStateRadius, 10.0f);

        return tGoToPoint;
    }
    case TASK_COMPLEX_LEAVE_CAR:
        return new CTaskComplexLeaveCar(ped->m_pVehicle, 0, 0, true, false);
    case TASK_SIMPLE_PAUSE:
        return new CTaskSimplePause(1);
    case TASK_SIMPLE_STAND_STILL: {
        if (m_bStopExactly && m_pSubTask && m_pSubTask->GetTaskType() == TASK_SIMPLE_GO_TO_POINT) {
            CVector vecDistance = m_vecTargetPoint - ped->GetPosition();
            float   fDotProduct = DotProduct(&vecDistance, &ped->GetForward());
            float   fBlendDelta = 8.0f;
            // 0x66836F..0x6683CD: `y < 0.01` (ordered) => 8.0; NaN takes the computing side (test ah,5 / jp). The chain 50 / ((dot / (y * 0.5) - 1) * timestep)
            // stays unrounded on the x87 stack: fst stores the float, but the `> 16.0` test (fcomp, test ah,0x41 / jne) uses the unrounded st0 (NaN keeps it)
            if (!(ped->m_vecAnimMovingShiftLocal.y < 0.01f)) {
                if (!(fDotProduct > 0.01f)) { // test ah,0x41 / jne: dot <= 0.01 or NaN => 16.0
                    fBlendDelta = 16.0f;
                } else {
                    const x87d blendExt = (x87d)50.0f / ((((x87d)fDotProduct / ((x87d)ped->m_vecAnimMovingShiftLocal.y * (x87d)0.5f)) - (x87d)1.0f) * (x87d)CTimer::GetTimeStep());
                    fBlendDelta = blendExt > (x87d)16.0f ? 16.0f : (float)blendExt;
                }
            }
            return new CTaskSimpleStandStill(2000, false, true, fBlendDelta);
        }
        return new CTaskSimpleStandStill(1, false, false, 8.0f);
    }
    default:
        NOTSA_UNREACHABLE("Invalid TaskType ({})", taskType);
        return nullptr; // 0x6684C6: default => xor edx,edx
    }
}
