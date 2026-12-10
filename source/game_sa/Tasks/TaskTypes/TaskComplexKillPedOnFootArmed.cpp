#include "StdInc.h"

#include "TaskComplexKillPedOnFootArmed.h"
#include "TaskSimpleGoToPoint.h"
#include "TaskSimpleDuck.h"
#include "TaskSimpleGunControl.h"
#include "TaskSimpleUseGun.h"
#include "TaskSimpleStandStill.h"
#include "TaskSimplePause.h"
#include "TaskSimpleThrowControl.h"
#include "TaskComplexGoToPointAndStandStill.h"
#include "SeekEntity/TaskComplexSeekEntityStandard.h"
#include "Cover.h"
#include "CoverPoint.h"
#include <extensions/utility.hpp>

void CTaskComplexKillPedOnFootArmed::InjectHooks() {
    RH_ScopedVirtualClass(CTaskComplexKillPedOnFootArmed, 0x86d918, 11);
    RH_ScopedCategory("Tasks/TaskTypes");

    RH_ScopedInstall(Constructor, 0x621190);
    RH_ScopedInstall(Destructor, 0x621250);

    RH_ScopedInstall(LineOfSightClearForAttack, 0x621500);
    RH_ScopedInstall(IsPedInLeaderFiringLine, 0x621300);
    RH_ScopedInstall(CreateSubTask, 0x626FC0);

    RH_ScopedVMTInstall(Clone, 0x6234C0);
    RH_ScopedVMTInstall(GetTaskType, 0x621240);
    RH_ScopedVMTInstall(MakeAbortable, 0x6212B0);
    RH_ScopedVMTInstall(CreateNextSubTask, 0x62C190);
    RH_ScopedVMTInstall(CreateFirstSubTask, 0x62BF00);
    RH_ScopedVMTInstall(ControlSubTask, 0x62CCE0);
}

// 0x621190
CTaskComplexKillPedOnFootArmed::CTaskComplexKillPedOnFootArmed(
    CPed*  target,
    uint32 duckingConditions,
    uint32 duckTime,
    uint32 duckChancePerc,
    int8   competence
) :
    m_target{ target },
    m_duckingConditions{ duckingConditions },
    m_lengthOfDuck{ duckTime },
    m_duckChancePerc{ duckChancePerc },
    m_competence{ competence }
{
    CEntity::SafeRegisterRef(m_target);
}

// notsa
CTaskComplexKillPedOnFootArmed::CTaskComplexKillPedOnFootArmed(const CTaskComplexKillPedOnFootArmed& o) :
    CTaskComplexKillPedOnFootArmed{
        o.m_target,
        o.m_duckingConditions,
        o.m_lengthOfDuck,
        o.m_duckChancePerc,
        o.m_competence
    }
{
    m_aimImmediate = o.m_aimImmediate;
}

// 0x621250
CTaskComplexKillPedOnFootArmed::~CTaskComplexKillPedOnFootArmed() {
    CEntity::SafeCleanUpRef(m_target);
}

// 0x621500
bool CTaskComplexKillPedOnFootArmed::LineOfSightClearForAttack(CPed* ped) { // ped is the task owner ped
    // ASM-S05d: exe 0x621500-0x62153F: the cache time / squared distance depend on the situation (the port always used the 5000 / 4.0 case)
    uint32 reqTimeDelta   = 10'000;
    float  reqDistDeltaSq = 9.f; // 0x41100000
    if (ped->GetAreaCode() != AREA_CODE_NORMAL_WORLD
        || (m_target && m_target->IsPlayer() && (CGame::currArea != 0 || ped->IsCreatedByMission()))
    ) {
        reqTimeDelta = 5000;
        if (g_LoadMonitor.GetProcLevel() < eProcessingLevel::HIGH) { // exe: signed `cmp [0xB7298C], 2; jge`
            reqDistDeltaSq = 4.f; // 0x40800000
        }
    }

    //> If the LOS was recently clear, let's consider it still is
    if (CTimer::GetTimeInMS() - m_losClearTime < reqTimeDelta) {
        return true;
    }

    //> Perhaps check if the entities are still kinda around the same position as the last time the LOS was blocked...
    // exe: `ja` => the blocked-time test is `<=`, and the squared distances are summed z,y,x in extended precision; NaN takes the "close enough" side
    if (CTimer::GetTimeInMS() - m_losBlockedTime <= reqTimeDelta) {
        const auto SqDist = [](const CVector& a, const CVector& b) -> x87d {
            const x87d dx = (x87d)a.x - (x87d)b.x;
            const x87d dy = (x87d)a.y - (x87d)b.y;
            const x87d dz = (x87d)a.z - (x87d)b.z;
            return (dz * dz + dy * dy) + dx * dx;
        };
        if (!m_target || !(SqDist(m_target->GetPosition(), m_losBlockedTargetPos) > reqDistDeltaSq)) {
            if (!(SqDist(ped->GetPosition(), m_losBlockedOurPos) > reqDistDeltaSq)) {
                return false;
            }
        }
    }

    //> 0x6216DD
    // Temporarily disable the target ped vehicle's collision (To ignore it)
    // Perhaps, `CWorld::pIgnoreEntity` could be used?
    const auto targetVeh = m_target->GetVehicleIfInOne();
    const notsa::ScopeGuard restore{[targetVeh, had = targetVeh && targetVeh->GetUsesCollision()] {
        if (targetVeh) {
            targetVeh->SetUsesCollision(had);
        }
    }};

    if (targetVeh) {
        targetVeh->SetUsesCollision(false);
    }

    const auto GetPedHeadPos = [](CPed* headOf) {
        CVector inout{ 0.1f, 0.f, 0.f };
        headOf->GetTransformedBonePosition(inout, BONE_HEAD);
        return inout;
    };

    if (CWorld::GetIsLineOfSightClear(
        // ASM-S05d: exe 0x62163A-0x6216AF: a DUCKING ped uses its position + 0.25 up, a standing one its head bone (the port had it inverted)
        ped->bIsDucking
            ? ped->GetPosition() + CVector{0.f, 0.f, 0.25f}
            : GetPedHeadPos(ped),
        GetPedHeadPos(m_target), // Always use head position
        true,
        true,
        false,
        true,
        false,
        true,
        false
    )) {
        m_losClearTime   = CTimer::GetTimeInMS();
        m_losBlockedTime = 0;
        return true;
    } else {
        m_losBlockedTime      = CTimer::GetTimeInMS();
        m_losClearTime        = 0;
        m_losBlockedOurPos    = ped->GetPosition();
        m_losBlockedTargetPos = m_target->GetPosition();
        return false;
    }
}

// 0x621300
bool CTaskComplexKillPedOnFootArmed::IsPedInLeaderFiringLine(CPed* ped) {
    const auto pedGrp = ped->GetGroup();
    if (!pedGrp) {
        return false;
    }

    const auto grpLeaderPlyr = pedGrp->GetMembership().GetLeader();
    if (!grpLeaderPlyr || !grpLeaderPlyr->IsPlayer()) {
        return false;
    }

    if (!grpLeaderPlyr->m_pTargetedObject || grpLeaderPlyr->GetActiveWeapon().IsTypeMelee()) {
        return false;
    }

    const auto &leaderPos2D      = grpLeaderPlyr->GetPosition2D();
    const auto &leaderPos        = grpLeaderPlyr->GetPosition();
    const auto leaderToPed       = ped->GetPosition() - leaderPos, // 0x6213BD
               leaderToTarget    = grpLeaderPlyr->m_pTargetedObject->GetPosition() - leaderPos; // 0x621394
    // ASM-P4R6d: exe 0x6213A1: `mov [esp+18h],0` before CVector::Normalise -> the direction used for the projection is the 2D-normalised vector (z = 0), the port normalised in 3D
    const auto leaderToTargetDir = [&] {
        CVector dir = leaderToTarget;
        dir.z = 0.f;
        dir.Normalise();
        return dir;
    }();

    /* clang-format off
     * --[projPointOnLeaderToTargetRay2D]-->[leaderPos]---[leaderToTargetDir]-->[Target]
     *                                          /
     *                                         /
     *                                        /
     *                                       /
     *                                 [leaderToPed]
     *                                     /
     *                                    /
     *                                  \|/
     *                                [Ped]
     * clang-format on */

    //> 0x6213AE
    const auto projPointOnLeaderToTargetRay2D = leaderPos + CVector2D{ leaderToPed }.ProjectOnToNormal(leaderToTargetDir);
    if ((projPointOnLeaderToTargetRay2D - ped->GetPosition2D()).SquaredMagnitude() >= sq(2.f)) {
        return false;
    }

    //> 0x0621482
    // exe 0x621482-0x6214AE: dot of the fresh un-normalised (target - leader) 3D vector with (ped - leader), summed z,y,x in extended precision
    if (!((x87d)leaderToPed.z * leaderToTarget.z + (x87d)leaderToPed.y * leaderToTarget.y + (x87d)leaderToPed.x * leaderToTarget.x > (x87d)0.f)) { // Ped is "behind" leader (Like on the ASCII art above)
        return false;
    }

    //> 0x6214CD
    if (leaderToPed.SquaredMagnitude() >= sq(10.f)) {
        return false;
    }

    return true;
}

// 0x626FC0
CTask* CTaskComplexKillPedOnFootArmed::CreateSubTask(eTaskType taskType, CPed* ped) {
    const auto& ourWep = ped->GetActiveWeapon().GetWeaponInfo(ped);

    switch (taskType) {
    case TASK_SIMPLE_DUCK:
        return new CTaskSimpleDuck{ DUCK_STANDALONE, (uint16)m_lengthOfDuck, -1 };
    case TASK_SIMPLE_STAND_STILL:
        return new CTaskSimpleStandStill{ 20000, false, false, 8.f }; // 0x86DB24 = 20000
    case TASK_SIMPLE_PAUSE: {
        CTaskSimpleStandStill{ 0, false, false, 8.f }.ProcessPed(ped); // Makes the ped stand still
        return new CTaskSimplePause{ 100 };
    }
    case TASK_COMPLEX_SEEK_ENTITY: {
        CTask* task{};
        const auto SeekTarget = [&](float maxEntityDist2D) {
            return new CTaskComplexSeekEntityStandard{ m_target, 50000, 1000, maxEntityDist2D, 2.f, 2.f, true, true }; // 0x859E30, 0x859E34 = 2.f
        };

        if (m_needToMoveInCloserTime == 0) {
            task = SeekTarget(6.f);
        } else {
            const float timeSince = (float)(uint32)(CTimer::GetTimeInMS() - m_needToMoveInCloserTime);
            if (timeSince < 3000.f) {
                task = SeekTarget(6.f);
            } else if (timeSince > 8000.f) {
                // Try going to the side of the target
                const auto& pedPos    = ped->GetPosition();
                const auto& targetPos = m_target->GetPosition();

                CVector dir{ targetPos.x - pedPos.x, targetPos.y - pedPos.y, 0.f };
                dir.Normalise();

                const float  sideX = -dir.y * 1.5f;                 // Stored as a float
                const x87d sideY = (x87d)dir.x * (x87d)1.5f; // x87: Kept in extended precision
                const CVector pos1{ sideX + targetPos.x, (float)(sideY + (x87d)targetPos.y), targetPos.z };
                const CVector pos2{ targetPos.x - sideX, (float)((x87d)targetPos.y - sideY), targetPos.z };

                if (CWorld::GetIsLineOfSightClear(targetPos, pos1, true, true, false, false, true, false, false)) {
                    task = new CTaskComplexGoToPointAndStandStill{ PEDMOVE_RUN, pos1, 0.5f, 2.f, false, false }; // 0x86FC84, 0x86FC88
                } else if (CWorld::GetIsLineOfSightClear(targetPos, pos2, true, true, false, false, true, false, false)) {
                    task = new CTaskComplexGoToPointAndStandStill{ PEDMOVE_RUN, pos2, 0.5f, 2.f, false, false };
                } else {
                    task = SeekTarget(1.f);
                }
            } else {
                task = SeekTarget((float)((x87d)6.0 - ((x87d)timeSince - (x87d)3000.0) * (x87d)0.001f));
            }
        }

        //> 0x6273DB - Make some noise
        if (m_target && m_target->IsPlayer()) {
            if (ped->m_nPedType == PED_TYPE_COP) {
                if (FindPlayerWanted(-1)->m_NumCopsInPursuit <= 1) {
                    if (ped->Say(CTX_GLOBAL_SOLO) >= 0) {
                        m_target->Say(CTX_GLOBAL_CHASED, 3500);
                    }
                } else {
                    if (ped->Say(CTX_GLOBAL_CHASE_FOOT) >= 0) {
                        m_target->Say(CTX_GLOBAL_CHASED, 3500);
                    }
                }
            } else if (ped->GetGroup()) {
                ped->Say(CTX_GLOBAL_CHASE_FOOT);
            }
        }
        return task;
    }
    case TASK_SIMPLE_GUN_CTRL: {
        CTask* task{};
        if (ourWep.flags.bThrow) {
            task = new CTaskSimpleThrowControl{ m_target, nullptr };
        } else {
            const auto cmd = LineOfSightClearForAttack(ped) ? eGunCommand::FIREBURST : eGunCommand::NONE;
            const auto gunCtrl = new CTaskSimpleGunControl{ m_target, CVector{}, CVector{}, cmd, 5, -1 };
            gunCtrl->m_aimImmidiately = m_aimImmediate;
            m_aimImmediate = false;
            m_shootTimer = CTimer::GetTimeInMS() + (uint32)CGeneral::GetRandomNumberInRange(4000, 8000);
            if (ped->GetGroup()) {
                ped->Say(CTX_GLOBAL_SURROUNDED);
            }
            task = gunCtrl;
        }
        m_lastAttackTime = CTimer::GetTimeInMS();
        m_losBlockedTime = 0;
        return task;
    }
    default:
        return nullptr;
    }
}

// 0x6212B0
bool CTaskComplexKillPedOnFootArmed::MakeAbortable(CPed* ped, eAbortPriority priority, CEvent const* event) {
    switch (priority) {
    case ABORT_PRIORITY_URGENT: {
        if (const auto aimedAtEvent = notsa::dyn_cast_if_present<const CEventGunAimedAt>(event)) {
            if (aimedAtEvent->m_AimedBy == m_target) {
                return false;
            }
        }
        break;
    }
    case ABORT_PRIORITY_IMMEDIATE:
        break;
    case ABORT_PRIORITY_LEISURE:
    default:
        return false;
    }
    return m_pSubTask->MakeAbortable(ped, priority, event);
}

// 0x62C190
CTask* CTaskComplexKillPedOnFootArmed::CreateNextSubTask(CPed* ped) {
    if (!m_target) {
        return nullptr;
    }

    const bool  notMelee = !ped->GetActiveWeapon().IsTypeMelee();
    const auto& ourWep   = ped->GetActiveWeapon().GetWeaponInfo(ped);
    const float range    = ourWep.m_fTargetRange;

    const auto& ourPos    = ped->GetPosition();
    const auto& targetPos = m_target->GetPosition();

    // x87: Sum of squares & sqrt is in extended precision, final result is a float
    const float dist = [&] {
        const x87d dx = (x87d)targetPos.x - (x87d)ourPos.x;
        const x87d dy = (x87d)targetPos.y - (x87d)ourPos.y;
        const x87d dz = (x87d)targetPos.z - (x87d)ourPos.z;
        return (float)std::sqrt(dx * dx + dy * dy + dz * dz);
    }();

    const auto SeekTarget = [&](float maxEntityDist2D) -> CTask* {
        return new CTaskComplexSeekEntityStandard{ m_target, 50000, 1000, maxEntityDist2D, 2.f, 2.f, true, true };
    };

    CTask* task{};

    // Main task selection (Based on the current sub-task's type)
    switch (m_pSubTask->GetTaskType()) {
    case TASK_SIMPLE_DUCK: {
        const auto newTask = CreateSubTask(LineOfSightClearForAttack(ped) ? TASK_SIMPLE_GUN_CTRL : TASK_SIMPLE_PAUSE, ped);
        ped->bIsDucking = false;
        m_needToMoveInCloserTime = 0;
        return newTask;
    }
    case TASK_SIMPLE_PAUSE:
    case TASK_SIMPLE_STAND_STILL: {
        if (ped->bStayInSamePlace || ped->bKindaStayInSamePlace) {
            const auto diff = targetPos - ourPos;
            // x87: kept in extended precision
            const x87d diffSq   = (x87d)diff.x * (x87d)diff.x + (x87d)diff.y * (x87d)diff.y + (x87d)diff.z * (x87d)diff.z;
            const auto   newTask  = CreateSubTask(
                (!((x87d)range * (x87d)range > diffSq) || !LineOfSightClearForAttack(ped)) ? TASK_SIMPLE_PAUSE : TASK_SIMPLE_GUN_CTRL,
                ped
            );
            m_needToMoveInCloserTime = 0;
            return newTask;
        }
        ped->Say(CTX_GLOBAL_MOVE_IN);
        const auto newTask = CreateSubTask(TASK_COMPLEX_SEEK_ENTITY, ped);
        if (!m_needToMoveInCloserTime) {
            m_needToMoveInCloserTime = CTimer::GetTimeInMS();
        }
        return newTask;
    }
    case TASK_SIMPLE_GO_TO_POINT: {
        const auto newTask = CreateSubTask(LineOfSightClearForAttack(ped) ? TASK_SIMPLE_GUN_CTRL : TASK_SIMPLE_PAUSE, ped);
        m_needToMoveInCloserTime = 0;
        return newTask;
    }
    case TASK_COMPLEX_GO_TO_POINT_AND_STAND_STILL:
    case TASK_COMPLEX_SEEK_ENTITY: {
        if (LineOfSightClearForAttack(ped)) {
            const auto newTask = CreateSubTask(TASK_SIMPLE_GUN_CTRL, ped);
            m_needToMoveInCloserTime = 0;
            return newTask;
        }
        const auto newTask = CreateSubTask(TASK_SIMPLE_PAUSE, ped);
        if (!m_needToMoveInCloserTime) {
            m_needToMoveInCloserTime = CTimer::GetTimeInMS();
        }
        return newTask;
    }
    case TASK_FINISHED: {
        m_needToMoveInCloserTime = 0;
        return nullptr;
    }
    case TASK_COMPLEX_GO_TO_POINT_SHOOTING:
    case TASK_SIMPLE_GUN_CTRL:
    case TASK_SIMPLE_THROW_CTRL:
        break; // Handled below
    default: {
        m_needToMoveInCloserTime = 0;
        return nullptr;
    }
    }

    //> 0x62C411 - Shooting related tasks
    // Note: The labels below mirror the original's control flow (hence the `goto`s)
    if (ped->bStayInSamePlace) {
        goto PauseStep;
    }

    if (dist < 3.f) {
        task = CreateSubTask(TASK_SIMPLE_GUN_CTRL, ped);
        goto AfterTask;
    }

    {
        // x87: kept in extended precision
        x87d maxDist = (x87d)range * (x87d)0.8f;
        if (!(maxDist < 23.0)) { // exe: `jnp` keeps the scaled range only when it is strictly below 23 (NaN => 23)
            maxDist = (x87d)23.0;
        }

        if ((double)dist > maxDist) {
            if (ped->bKindaStayInSamePlace) {
                goto PauseStep;
            }
            x87d v = (x87d)range * (x87d)0.6f;
            task = SeekTarget(v < 20.0 ? (float)v : 20.f); // NaN => 20 as well
            goto AfterTask;
        }
    }

    if (m_pSubTask->GetTaskType() == TASK_SIMPLE_GUN_CTRL
        && notsa::cast<CTaskSimpleGunControl>(m_pSubTask)->m_isLOSBlocked
        && !ped->bStayInSamePlace && !ped->bKindaStayInSamePlace
    ) {
        ped->Say(CTX_GLOBAL_MOVE_IN);
        task = SeekTarget(2.f);
        if (task) {
            goto CoverRand;
        }
        goto PostCover;
    }

    //> 0x62C5F8 - Try using the cover point we have
    if (notMelee && ped->m_pCoverPoint
        && CCover::DoesCoverPointStillProvideCover(ped->m_pCoverPoint, targetPos)
    ) {
        CVector coverPos;
        if (CCover::FindCoordinatesCoverPoint(*ped->m_pCoverPoint, ped, targetPos, coverPos)) {
            const CVector2D pedToCover{ ourPos.x - coverPos.x, ourPos.y - coverPos.y };
            // x87: sqrt is kept in extended precision
            if (std::sqrt((x87d)pedToCover.y * (x87d)pedToCover.y + (x87d)pedToCover.x * (x87d)pedToCover.x) < (double)0.75f) {
                if (ped->m_pCoverPoint->GetUsage() == CCoverPoint::eUsage::LOWCOVER) {
                    if (dist < 12.f
                        && !ped->bNotAllowedToDuck
                        && (rand() & 3) == 0
                        && !ped->GetTaskManager().GetTaskSecondary(TASK_SECONDARY_DUCK)
                    ) {
                        ped->Say(CTX_GLOBAL_DUCK);
                        task = new CTaskSimpleDuck{ DUCK_STANDALONE, 2500, -1 };
                        goto AfterCoverTask;
                    }
                } else {
                    if ((rand() & 1) == 0 && !ourWep.flags.bThrow) {
                        const auto gunCtrl = new CTaskSimpleGunControl{ m_target, CVector{}, CVector{}, eGunCommand::FIREBURST, 5, -1 };
                        gunCtrl->m_aimImmidiately = m_aimImmediate;
                        m_aimImmediate            = false;
                        m_shootTimer              = CTimer::GetTimeInMS() + 5000;
                        task                      = gunCtrl;
                        m_lastAttackTime          = CTimer::GetTimeInMS();
                        m_lastStrafeTime          = CTimer::GetTimeInMS() + 2500;
                        m_strafeDir               = eStrafeDir::RIGHT;
                        m_bStrafeBack             = true;
                        if (ped->m_pCoverPoint->GetUsage() == CCoverPoint::eUsage::WALLTOLEFT) {
                            m_strafeDir = eStrafeDir::LEFT;
                        }
                        ped->GetIntelligence()->ClearTaskDuckSecondary();
                        goto AfterCoverTask;
                    }
                }
            }
            ped->ReleaseCoverPoint();
            goto PostCover;
        }
    }
    goto PostCover;

AfterCoverTask:
    if (task) {
        goto CoverRand;
    }
    ped->ReleaseCoverPoint();

PostCover:
    //> 0x62C849 - Try finding a (new) cover point
    if (m_competence > 0 && dist > 6.f && notMelee && (rand() & 1)) {
        ped->ReleaseCoverPoint();
        ped->m_pCoverPoint = CCover::FindAndReserveCoverPoint(ped, targetPos, m_competence == 2);
        if (ped->m_pCoverPoint) {
            CVector coverPos;
            CCover::FindCoordinatesCoverPoint(*ped->m_pCoverPoint, ped, targetPos, coverPos);
            coverPos.z += 1.f;

            const CVector2D coverToTarget{ coverPos.x - targetPos.x, coverPos.y - targetPos.y };
            // x87: sqrt is kept in extended precision
            if (std::sqrt((x87d)coverToTarget.x * (x87d)coverToTarget.x + (x87d)coverToTarget.y * (x87d)coverToTarget.y) < (x87d)range * (x87d)0.75f) {
                if (CWorld::GetIsLineOfSightClear(coverPos, ourPos, true, true, false, false, false, false, false)) {
                    if (ped->GetGroup()) {
                        ped->Say(CTX_GLOBAL_COVER_ME);
                    }
                    ped->GetIntelligence()->SetTaskDuckSecondary(6000);
                    task = new CTaskSimpleGoToPoint{ PEDMOVE_RUN, coverPos, 0.5f, true, false };
                    if (task) {
                        goto CoverRand;
                    }
                    goto AfterPostCover;
                }
            }
            ped->ReleaseCoverPoint();
        }
    }

AfterPostCover:
    //> 0x62C9E5
    if (dist > 10.f) {
        switch (rand() & 3) {
        case 0: {
            if (!ped->bKindaStayInSamePlace) {
                ped->Say(CTX_GLOBAL_MOVE_IN);
                task = SeekTarget(dist - 4.f);
            }
            break;
        }
        case 1: {
            if (!ped->bKindaStayInSamePlace) {
                m_strafeDir      = eStrafeDir::FORWARD;
                m_lastStrafeTime = CTimer::GetTimeInMS() + 2000;
                m_bStrafeBack    = false;
            }
            break;
        }
        }
    }

    if (dist > 5.f && (rand() & 3) == 0) {
        m_strafeDir = eStrafeDir::LEFT;
        if (rand() & 1) {
            m_strafeDir = eStrafeDir::RIGHT;
        }

        const CVector pos       = ourPos;
        const CVector sideOffs  = ped->GetMatrix().GetRight() * 2.5f;
        if (m_strafeDir == eStrafeDir::RIGHT) {
            const CVector end = pos + sideOffs;
            if (!CWorld::GetIsLineOfSightClear(pos, end, true, true, false, true, false, false, false)) {
                m_strafeDir = eStrafeDir::LEFT;
            }
        } else {
            const CVector end = pos - sideOffs;
            if (!CWorld::GetIsLineOfSightClear(pos, end, true, true, false, true, false, false, false)) {
                m_strafeDir = eStrafeDir::RIGHT;
            }
        }
        m_lastStrafeTime = CTimer::GetTimeInMS() + 2000;
        m_bStrafeBack    = false;
    }

    if (task) {
        goto CoverRand;
    }

    if (LineOfSightClearForAttack(ped)) {
        task = CreateSubTask(TASK_SIMPLE_GUN_CTRL, ped);
        goto AfterTask;
    }
    if ((rand() & 3) == 0) {
        m_strafeDir      = (rand() < 0x3FFF) ? eStrafeDir::RIGHT : eStrafeDir::LEFT;
        m_lastStrafeTime = CTimer::GetTimeInMS() + 2000;
        m_bStrafeBack    = false;
    }
    goto PauseStep;

AfterTask:
    if (task) {
        goto CoverRand;
    }

PauseStep:
    task             = CreateSubTask(TASK_SIMPLE_PAUSE, ped);
    m_lastAttackTime = CTimer::GetTimeInMS();

CoverRand:
    //> 0x62CC6C - Maybe duck
    if ((rand() & 1)
        && m_competence > 0
        && !ped->bNotAllowedToDuck
        && (!ped->m_pCoverPoint || (ped->m_pCoverPoint->GetUsage() != CCoverPoint::eUsage::WALLTOLEFT && ped->m_pCoverPoint->GetUsage() != CCoverPoint::eUsage::WALLTORIGHT))
    ) {
        ped->GetIntelligence()->SetTaskDuckSecondary(6000);
    }
    m_needToMoveInCloserTime = 0;
    return task;
}

// 0x62BF00
CTask* CTaskComplexKillPedOnFootArmed::CreateFirstSubTask(CPed* ped) {
    m_newTarget = false; // ASM-S05d: exe 0x62BF22 (first instruction)

    if (!m_target) {
        return nullptr;
    }

    const auto &ourPos    = ped->GetPosition(),
               &targetPos = m_target->GetPosition();

    // ASM-S05d: exe 0x62BF78-0x62BFB5: (dx^2 + dy^2) + dz^2 in extended precision; the squared magnitude is stored as a float, the distance is sqrt of the extended sum, stored as a float
    const x87d  sumExt                = [&] {
        const x87d dx = (x87d)targetPos.x - (x87d)ourPos.x;
        const x87d dy = (x87d)targetPos.y - (x87d)ourPos.y;
        const x87d dz = (x87d)targetPos.z - (x87d)ourPos.z;
        return (dx * dx + dy * dy) + dz * dz;
    }();
    const float targetToOurPedDistSq = (float)sumExt;
    const float targetToOurPedDist   = (float)std::sqrt(sumExt);

    if (   !ped->bStayInSamePlace
        && CGeneral::RandomBit() // ASM-S05d: exe 0x62BFD7: `call rand; test al, 1` (the port used RandomBool(50))
        && m_competence > 0
        && (targetToOurPedDist > 30.f || targetToOurPedDist > 6.f && !m_target->GetActiveWeapon().IsTypeMelee()) // ASM-S05d: exe compares the distance (strictly), not the squared one
    ) {
        ped->ReleaseCoverPoint();
        if (ped->m_pCoverPoint = CCover::FindAndReserveCoverPoint(ped, targetPos, false)) {
            CVector coverPos{};
            // ASM-S05d: the exe always calls this (0x62C06A) and ignores the result; the port only called it under FIX_BUGS
            const bool coordsFound = CCover::FindCoordinatesCoverPoint(*ped->m_pCoverPoint, ped, targetPos, coverPos);
            if (!notsa::IsFixBugs() || coordsFound) {
                coverPos.z += 1.f; // ASM-S05d: exe 0x62C06F-0x62C081 (missing in the port)
                if (CWorld::GetIsLineOfSightClear(coverPos, ourPos, true, true, false, false, false, false, false)) {
                    ped->GetIntelligence()->SetTaskDuckSecondary(6000);
                    if (const auto task = new CTaskSimpleGoToPoint{
                        PEDMOVE_RUN,
                        coverPos,
                        0.5f,
                        true
                    }) { // I can't believe my eyes.... error handling?
                        return task;
                    }
                } else {
                    ped->ReleaseCoverPoint();
                }
            } else {
                NOTSA_LOG_WARN("Can't find cover point's coordinates!"); // Originally the game has left `coverPos` uninitialized in this case
            }
        }
    }

    return CreateSubTask([&, this] {
        const auto& ourActiveWep = ped->GetActiveWeapon().GetWeaponInfo(ped);

        // ASM-P4R18e: exe 0x62C104-0x62C12A: the threshold is range^2 * 0.25 (constant 0x858C84; i.e. (range/2)^2, the port used (range/4)^2), range^2 unrounded in extended precision
        const x87d rangeSq = (x87d)ourActiveWep.m_fTargetRange * (x87d)ourActiveWep.m_fTargetRange * (x87d)0.25f;
        if (!((x87d)targetToOurPedDistSq > rangeSq) && LineOfSightClearForAttack(ped)) { // exe: `fcompp; je` => NaN counts as in range
            return TASK_SIMPLE_GUN_CTRL;
        }

        if (!ped->bStayInSamePlace && !ped->bKindaStayInSamePlace) {
            return TASK_COMPLEX_SEEK_ENTITY;
        }

        if (LineOfSightClearForAttack(ped) || ourActiveWep.flags.bThrow) {
            return TASK_SIMPLE_PAUSE;
        }

        return TASK_SIMPLE_GUN_CTRL;
    }(), ped);
}

// 0x62CCE0
CTask* CTaskComplexKillPedOnFootArmed::ControlSubTask(CPed* ped) {
    if (m_newTarget) {
        return CreateFirstSubTask(ped);
    }

    if (!m_target || m_target->m_fHealth <= 0.f) {
        return nullptr;
    }
    const auto ogSubTask = m_pSubTask;

    const auto &ourPos    = ped->GetPosition(),
               &targetPos = m_target->GetPosition();

    // ASM-S05e: exe 0x62CD9F (squared) / 0x62CEB3 (distance): (dx^2 + dy^2) + dz^2 in extended precision, the distance is sqrt of that sum stored as a float
    const x87d sumExt = [&] {
        const x87d dx = (x87d)targetPos.x - (x87d)ourPos.x;
        const x87d dy = (x87d)targetPos.y - (x87d)ourPos.y;
        const x87d dz = (x87d)targetPos.z - (x87d)ourPos.z;
        return (dx * dx + dy * dy) + dz * dz;
    }();
    const float targetToOurPedDistSq = (float)sumExt;
    const float targetToOurPedDist   = (float)std::sqrt(sumExt);

    //> 0x62CD55
    if (   (m_duckingConditions & 4) == 0
        || CTimer::GetTimeInMS() <= m_lastDuckTime + m_lengthOfDuck + 2000
        || ped->bIsDucking
    ) {
        if (   m_duckingConditions & 1
            && m_bShotFiredByPlayer
            && (uint32)CGeneral::GetRandomNumberInRange(0, 100) < m_duckChancePerc // ASM-S05e: exe 0x62CDFF: int rand in [0,100) < chance (unsigned), not the float RandomBool
        ) {
            if (const auto quack = ped->GetIntelligence()->GetTaskDuck()) {
                quack->SetDuckTimer((uint16)m_lengthOfDuck);
            } else {
                ped->GetIntelligence()->SetTaskDuckSecondary((uint16)m_lengthOfDuck);
#ifdef FIX_BUGS
                m_lastDuckTime = CTimer::GetTimeInMS(); // Not actually sure if this is necessary tbh
#endif
            }
        }
    } else {
        // ASM76: exe 0x62CDB3-0x62CDC4: `fcomp 400 / test ah,5 / jp 0x62CDE5` skips the rand() call entirely unless the
        // squared distance is an ordered < 400 (C0 only => PF clear; NaN => C0|C2 => PF set => skip), so the rand is consumed
        // only inside the range check. The port rolled the dice first, consuming a rand() when the target was >= 20 away.
        if (targetToOurPedDistSq < sq(20.f)) {
            if ((uint32)CGeneral::GetRandomNumberInRange(0, 100) < m_duckChancePerc) { // exe 0x62CDC0
                ped->GetIntelligence()->SetTaskDuckSecondary((uint16)m_lengthOfDuck);
            }
        }
        m_lastDuckTime = CTimer::GetTimeInMS();
    }

    //> 0x62CE56
    const auto quack = ped->GetIntelligence()->GetTaskDuck();
    if (quack) {
        quack->m_bIsInControl = true;
    }

    //> 0x62CE6E
    if (m_pSubTask != ogSubTask) { // ?????
        return ogSubTask;
    }

    const auto& ourwi = ped->GetActiveWeapon().GetWeaponInfo(ped);
    switch (m_pSubTask->GetTaskType()) { //> 0x62CE7E
    case TASK_COMPLEX_SEEK_ENTITY: {
        if ([&, this]{
            if (IsPedInLeaderFiringLine(ped)) {
                return true;
            }
            if (m_target->physicalFlags.bSubmergedInWater && LineOfSightClearForAttack(ped)) {
                return true;
            }
            if (ped->bStayInSamePlace) {
                return LineOfSightClearForAttack(ped);
            } else if (ourwi.m_fTargetRange / 2.f > targetToOurPedDist) { // ASM-S05e: exe 0x62D17A `fcompp; jne` => strictly, on the distance
                if (m_target->GetMoveSpeed().Dot(ped->GetForward()) < 0.f || CTimer::GetTimeInMS() - m_lastAttackTime > 2000) { // exe 0x62D1AF: `ja`, strictly greater
                    return LineOfSightClearForAttack(ped);
                }
            }
            return false;
        }()) {
            return CreateSubTask(TASK_SIMPLE_GUN_CTRL, ped);
        } else {
            if (ped->GetGroup()) {
                ped->Say(CTX_GLOBAL_COVER_ME);
            }
        }
        break;
    }
    case TASK_SIMPLE_GUN_CTRL: { //> 0x62CE87
        // ASM-S05e: exe 0x62CEC2-0x62CF30: distances (not squared) compared strictly, `now > m_lastAttackTime + 2500` (0x9C4), `now > m_shootTimer`
        if (   targetToOurPedDist > ourwi.m_fTargetRange
            || ourwi.m_fTargetRange / 2.f < targetToOurPedDist && !ped->bStayInSamePlace && CTimer::GetTimeInMS() > m_lastAttackTime + 2500
            || targetToOurPedDist > 4.f && !ped->bStayInSamePlace && CTimer::GetTimeInMS() > m_shootTimer
            || !LineOfSightClearForAttack(ped)
        ) {
            const auto gctrl = notsa::cast<CTaskSimpleGunControl>(m_pSubTask);
            if (gctrl->m_firingTask != eGunCommand::END_LEISURE) {
                gctrl->m_nextAtkTimeMs = 0;
                gctrl->m_firingTask    = eGunCommand::END_LEISURE;
            }
        }

        const auto ugun = ped->GetIntelligence()->GetTaskUseGun();
        if (!ugun) {
            break;
        }

        if (ped->GetGroup()) {
            ped->Say(CTX_GLOBAL_SURROUNDED);
        }

        //> 0x62CF88
        const auto actionDir = [&, this]() -> CVector2D {
            if (m_target->physicalFlags.bSubmergedInWater) {
                return { 0.f, 0.f };
            }
            if (CTimer::GetTimeInMS() >= m_lastStrafeTime || ped->bStayInSamePlace) { // ASM-S05e: exe 0x62CFB5 `jae` / 0x62CFBA `test flag; jne`: stay flag SET goes to the strafe-flip branch (was inverted)
                if (targetToOurPedDist < 4.f && !ped->bStayInSamePlace) { // ASM-S05e: exe 0x62D00F-0x62D026: strictly less, flag clear (was <= with flag set)
                    return { 0.f, 1.f }; // Forwards
                }
                if (m_bStrafeBack) {
                    m_bStrafeBack    = false;
                    m_lastStrafeTime = CTimer::GetTimeInMS() + 2500;
                    m_strafeDir      = [&, this] { // Strafe back to where we came from the last time
                        switch (m_strafeDir)
                        {
                        case eStrafeDir::LEFT:    return eStrafeDir::RIGHT;
                        case eStrafeDir::RIGHT:   return eStrafeDir::LEFT;
                        case eStrafeDir::FORWARD: return eStrafeDir::BACK;
                        case eStrafeDir::BACK:    return eStrafeDir::FORWARD;
                        default:                  NOTSA_UNREACHABLE(); return m_strafeDir; // 0x62D048: ja => m_strafeDir unchanged
                        }
                    }();
                }
                return { 0.f, 0.f };
            } else {
                switch (m_strafeDir)
                {
                case eStrafeDir::LEFT:    return { -1.f,  0.f };
                case eStrafeDir::RIGHT:   return {  1.f,  0.f };
                case eStrafeDir::FORWARD: return {  0.f, -1.f };
                case eStrafeDir::BACK:    return {  0.f,  1.f };
                default:                  NOTSA_UNREACHABLE(); return { 0.f, 0.f }; // 0x62CFC9: ja => actionDir stays {0,0}
                }
            }
        }();

        //> 0x62D080
        if (quack) {
            quack->ControlDuckMove([&, this] {
                if (notsa::contains(std::to_array({ eStrafeDir::LEFT, eStrafeDir::RIGHT }), m_strafeDir)) {
                    if (m_lastRollTime + 3000 >= CTimer::GetTimeInMS()) {
                        return CVector2D{ 0.f, 0.f };
                    } else {
                        m_lastRollTime = CTimer::GetTimeInMS();
                    }
                }
                return actionDir;
            }());
        } else {
            ugun->ControlGunMove(actionDir);
        }

        break;
    }
    }

    return m_pSubTask;
}
