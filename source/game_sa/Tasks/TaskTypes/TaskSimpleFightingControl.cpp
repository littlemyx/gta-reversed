#include "StdInc.h"

#include "TaskSimpleFightingControl.h"
#include "PedStats.h"
#include "TaskSimpleFight.h"

#include "EventObjectCollision.h"
#include "EventBuildingCollision.h"

constexpr auto FIGHT_CTRL_MAX_ATTACK_ANGLE_RAD = DegreesToRadians(15);
constexpr auto FIGHT_CTRL_FIGHT_IDLE_TIME = 60000.f;

void CTaskSimpleFightingControl::InjectHooks() {
    RH_ScopedVirtualClass(CTaskSimpleFightingControl, 0x86d700, 9);
    RH_ScopedCategory("Tasks/TaskTypes");

    RH_ScopedInstall(Constructor, 0x61DC10);
    RH_ScopedInstall(Destructor, 0x61DCA0);

    RH_ScopedInstall(CalcMoveCommand, 0x624B50);

    RH_ScopedVMTInstall(Clone, 0x622EB0);
    RH_ScopedVMTInstall(GetTaskType, 0x61DC90);
    RH_ScopedVMTInstall(MakeAbortable, 0x61DD00);
    RH_ScopedVMTInstall(ProcessPed, 0x62A0A0);
}

// 0x61DC10
CTaskSimpleFightingControl::CTaskSimpleFightingControl(CEntity* entityToFight, float angleRad, float attackRange) :
    m_target{entityToFight},
    m_angleRad{angleRad},
    m_maxAttackRange{ attackRange }
{
    CEntity::SafeRegisterRef(m_target);
}

// NOTSA
CTaskSimpleFightingControl::CTaskSimpleFightingControl(const CTaskSimpleFightingControl& o) :
    CTaskSimpleFightingControl{o.m_target, o.m_angleRad, o.m_maxAttackRange }
{
}

// 0x61DCA0
CTaskSimpleFightingControl::~CTaskSimpleFightingControl() {
    CEntity::SafeCleanUpRef(m_target);
}

// 0x624B50
int16 CTaskSimpleFightingControl::CalcMoveCommand(CPed* ped) {
    if (!m_target) {
        return -1;
    }

    const auto& targetPos = m_target->GetPosition();
    const auto& pedPos    = ped->GetPosition();

    const auto segmentPedToTarget = targetPos - pedPos;

    // Check if target is outside of the attacking angle
    // 0x624BB5..0x624BF2: the DIFFERENCE heading - m_fCurrentRotation is wrapped once into [-PI, PI] (x87, unrounded heading), not the heading alone;
    // |diff| > max attacks, equal / NaN continue
    x87d diffAngle = X87R(x87::atan2(-(double)segmentPedToTarget.x, (double)segmentPedToTarget.y) - (double)ped->m_fCurrentRotation);
    if (diffAngle > (double)PI) {
        diffAngle -= (x87d)TWO_PI;
    } else if (diffAngle < (double)-PI) {
        diffAngle += (x87d)TWO_PI;
    }
    if (std::abs(diffAngle) > (double)FIGHT_CTRL_MAX_ATTACK_ANGLE_RAD) {
        m_nextAttackTime += NOTSA_FTOL(uint32, CTimer::GetTimeStepInMS());
        return 0;
    }

    switch (m_target->GetType()) {
    case ENTITY_TYPE_PED: {
        const auto dist = segmentPedToTarget.Magnitude();
        const auto rnd  = rand(); // 0x624C2B: drawn unconditionally, before the range checks (also when the result is 3)
        const auto range = dist - m_maxAttackRange;
        if (range > 0.1f) {
            return 3;
        }

        if (range > -0.1f) { // Inverted
            return (rnd % 16 == 0) ? 7 : -1;
        }

        if (dist >= 0.8f) { // 0x624C7E..0x624C8D: the plain distance (the stored magnitude) is compared with 0.8, NOT the range
            if (rand() % 64 == 0) {
                return 8;
            }
            if (rand() % 64 == 0) {
                return 10;
            }
        } else if (rnd % 16 == 0) {
            return 9;
        }
     
        break;
    }
    case ENTITY_TYPE_VEHICLE: {
        CVector planes[4]{};
        float planesDot[4]{};
        CPedGeometryAnalyser::ComputeEntityBoundingBoxPlanesUncachedAll(targetPos.z, *m_target, &planes, planesDot);

        const auto hitSide = CPedGeometryAnalyser::ComputeEntityHitSide(pedPos, *m_target);
        if ((DotProduct(planes[hitSide], pedPos) + planesDot[hitSide]) > 0.7f) { // 0x624D60: fcomp + (C0|C3) => equal is not enough
            return 3;
        }

        break;
    }
    default: {
        if (segmentPedToTarget.Magnitude() - m_maxAttackRange > 0.3f) {
            return 3;
        }
        break;
    }
    }

    return -1;
}

// 0x61DD00
bool CTaskSimpleFightingControl::MakeAbortable(CPed* ped, eAbortPriority priority, CEvent const* event) {
    switch (priority) {
    case ABORT_PRIORITY_LEISURE:
        return false;
    case ABORT_PRIORITY_IMMEDIATE:
        return true;
    case ABORT_PRIORITY_URGENT: {
        if (event) {
            if (event->GetEventPriority() < 22) {
                return false;
            }

            switch (event->GetEventType()) {
            case EVENT_PED_COLLISION_WITH_PED:
            case EVENT_PED_COLLISION_WITH_PLAYER:
            case EVENT_PLAYER_COLLISION_WITH_PED: {
                return false;
            }
            case EVENT_VEHICLE_COLLISION:
            case EVENT_OBJECT_COLLISION:
            case EVENT_BUILDING_COLLISION: {
                if (!m_target) {
                    return true;
                }

                // This is not how they did it, but I'd like to avoid using blackmagic.
                // Once we reverse all stuff related to these events we should make a common base class
                // like `CEventEntityCollision` or something similar.
                const auto impactNormal = [event] {
                    switch (event->GetEventType()) {
                    case EVENT_VEHICLE_COLLISION:
                        return static_cast<const CEventVehicleCollision*>(event)->m_impactNormal;
                    case EVENT_OBJECT_COLLISION:
                        return static_cast<const CEventObjectCollision*>(event)->m_impactNormal;
                    case EVENT_BUILDING_COLLISION:
                        return static_cast<const CEventBuildingCollision*>(event)->m_impactNormal;
                    default:
                        NOTSA_UNREACHABLE_RET(CVector{});
                    }
                }();

                // Check if vector are opposing each other with 45deg tolerance
                // 0x61DDE2: dot is summed y, z, x on the x87 stack; the threshold is the float 0.707104981 (0x863C1C), not sqrt(2)/2
                const CVector dir = Normalized(m_target->GetPosition() - ped->GetPosition());
                const x87d dot = (x87d)dir.y * impactNormal.y + (x87d)dir.z * impactNormal.z + (x87d)dir.x * impactNormal.x;
                if (-dot < (x87d)0.707104981f) {
                    return false; // They aren't
                }
            }
            }
        }

        if (ped->GetIntelligence()->GetTaskFighting()) {
            return ped->GetTaskManager().GetTaskSecondary(TASK_SECONDARY_ATTACK)->MakeAbortable(ped, priority, event);
        }

        return true;
    }
    default:
        NOTSA_UNREACHABLE(); // 0x61DE16: default => skips the event checks, runs the tail of URGENT/IMMEDIATE
        if (ped->GetIntelligence()->GetTaskFighting()) {
            return ped->GetTaskManager().GetTaskSecondary(TASK_SECONDARY_ATTACK)->MakeAbortable(ped, priority, event);
        }
        return true;
    }
}

// 0x62A0A0
bool CTaskSimpleFightingControl::ProcessPed(CPed* ped) {
    if (!m_target || m_bool) {
        return true;
    }

    // The ped's "shooting rate" (the original misuses the stats' flags field if the ped's rate is the default 40)
    float shootingRate = (float)ped->m_nWeaponShootingRate;
    if (!ped->IsCreatedByMission() && ped->m_nPedType != PED_TYPE_COP && ped->m_nWeaponShootingRate == 40) {
        shootingRate = (float)ped->m_pStats->m_flags;
    }

    ped->GiveWeaponAtStartOfFight();

    int32 moveCmd = 0;
    auto& taskMgr = ped->GetTaskManager();
    if (!taskMgr.GetTaskSecondary(TASK_SECONDARY_ATTACK)) {
        // 0x8D2E50 = 60000.f (Idle period)
        taskMgr.SetTaskSecondary(new CTaskSimpleFight{ m_target, 0, NOTSA_FTOL(uint32, FIGHT_CTRL_FIGHT_IDLE_TIME) }, TASK_SECONDARY_ATTACK);
        m_nextAttackTime = 0;
    } else {
        if (taskMgr.GetTaskSecondary(TASK_SECONDARY_ATTACK)->GetTaskType() != TASK_SIMPLE_FIGHT) {
            taskMgr.GetTaskSecondary(TASK_SECONDARY_ATTACK)->MakeAbortable(ped, ABORT_PRIORITY_URGENT, nullptr);
            return false;
        }
        if (m_nextAttackTime <= CTimer::GetTimeInMS()) {
            m_nextAttackTime = 0;
            moveCmd          = 0xB;
            if (ped->m_nAllowedAttackMoves != 4 && ped->GetActiveWeapon().m_Type == WEAPON_UNARMED) {
                moveCmd = 0xC;
            }
        } else {
            // x87: `2.0 * rate * 0.025` is kept in extended precision for the comparison
            if (   m_target->GetType() == ENTITY_TYPE_PED
                && m_someTime == 0
                && CGeneral::GetRandomNumberInRange<x87d>(0.0, 100.0) < (x87d)2.0 * (x87d)shootingRate * (x87d)0.025f // 0x62A234: 0x41BD90 returns its x87 result in st0 unrounded (no fstp), compared as is
            ) {
                m_someTime = (uint32)CGeneral::GetRandomNumberInRange(500, 2000); // 0x8D2E58, 0x8D2E5C
                moveCmd    = 2;
            } else if (m_someTime != 0) {
                const auto decr = NOTSA_FTOL(uint32, (x87d)CTimer::GetTimeStep() * (x87d)0.02f * (x87d)1000.0);
                m_someTime      = m_someTime > decr ? m_someTime - decr : 0;
                moveCmd         = 2;
            }
        }
    }

    const auto fightTask = static_cast<CTaskSimpleFight*>(taskMgr.GetTaskSecondary(TASK_SECONDARY_ATTACK));
    m_maxAttackRange = CTaskSimpleFight::m_aComboData[std::max<int32>((int32)fightTask->m_nComboSet - 4, 0)].m_fRanges;

    if (m_nextAttackTime == 0) {
        // x87: the whole chain is kept in extended precision until the final truncation
        const x87d r    = (x87d)rand() * (x87d)RAND_MAX_FLOAT_RECIPROCAL + (x87d)0.25f;
        const x87d div  = (x87d)shootingRate * (x87d)m_unk3 * (x87d)0.025f * (x87d)0.7f + (x87d)0.3f;
        const auto   wait = NOTSA_FTOL(int32, r / div * (x87d)2000.0); // 0x8D2E4C = 2000
        m_nextAttackTime = (uint32)wait + CTimer::GetTimeInMS();
    }

    int32 cmd = moveCmd;
    if ((int32)fightTask->m_nComboSet <= 1) {
        const auto calcCmd = CalcMoveCommand(ped);
        if (calcCmd > -1) {
            cmd = calcCmd;
        }
    }
    fightTask->ControlFight(m_target, (uint8)cmd);
    return false;
}
