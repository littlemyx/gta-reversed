#include "StdInc.h"
#include "EventBuildingCollision.h"


void CEventBuildingCollision::InjectHooks()
{
    RH_ScopedVirtualClass(CEventBuildingCollision, 0x85ACE8, 16);
    RH_ScopedCategory("Events");

    RH_ScopedInstall(Constructor, 0x4ACF00);
    RH_ScopedVMTInstall(AffectsPed, 0x4AD070);
    RH_ScopedInstall(IsHeadOnCollision, 0x4AD1E0);
    RH_ScopedInstall(CanTreatBuildingAsObject, 0x4B3120);

    RH_ScopedVMTDestructorInstall(0x4B5A20);
    RH_ScopedVMTInstall(GetEventType, 0x4ACFB0);
    RH_ScopedVMTInstall(GetEventPriority, 0x4ACFE0);
    RH_ScopedVMTInstall(GetLifeTime, 0x4ACFC0);
    RH_ScopedVMTInstall(Clone, 0x4B6D40);
    RH_ScopedVMTInstall(TakesPriorityOver, 0x4AD050);
    RH_ScopedVMTInstall(CanBeInterruptedBySameEvent, 0x4ACFD0);
}

// 0x4ACF00
CEventBuildingCollision::CEventBuildingCollision(int16 pieceType, float damageIntensity, CBuilding* building, const CVector& collisionImpactVelocity, const CVector& collisionPos, int16 moveState)
{
    m_pieceType = pieceType;
    m_moveState = moveState;
    m_damageIntensity = damageIntensity;
    m_building = building;
    m_impactNormal = collisionImpactVelocity;
    m_impactPos = collisionPos;
    CEntity::SafeRegisterRef(m_building);
}

CEventBuildingCollision::~CEventBuildingCollision()
{
    CEntity::SafeCleanUpRef(m_building);
}

// 0x4ACF00
CEventBuildingCollision* CEventBuildingCollision::Constructor(int16 pieceType, float damageIntensity, CBuilding* building, const CVector& collisionImpactVelocity, const CVector& collisionPos, int16 moveState)
{
    this->CEventBuildingCollision::CEventBuildingCollision(pieceType, damageIntensity, building, collisionImpactVelocity, collisionPos, moveState);
    return this;
}

// 0x4AD070
bool CEventBuildingCollision::AffectsPed(CPed* ped)
{
    if (!ped->IsPlayer()
        && ped->IsAlive()
        && m_moveState != PEDMOVE_STILL
        && (m_impactNormal.z <= 0.707f || m_building->m_bIsTempBuilding)
        && !ped->m_pAttachedTo)
    {
        CVector direction(m_impactNormal.x, m_impactNormal.y, 0.0f);
        direction.Normalise();
        // 0x4AD0F0..0x4AD10E: forward.y * dir.y + forward.z * 0 + forward.x * dir.x, kept in extended precision; the first compare
        // (0x4AD112) uses the register, the later ones the float copy stored at [esp+0x18]
        const auto& fwd = ped->GetForward();
        const x87d  dotExt = (x87d)fwd.y * direction.y + (x87d)fwd.z * direction.z + (x87d)fwd.x * direction.x;
        const float dotProduct = (float)dotExt;
        if (!(dotExt > (x87d)-0.422f)) { // 0x4AD11A: test ah,0x41 / je => false only when greater (NaN passes)
            // 0x4AD12C / 0x4AD161: both the building collision (6) and the potential-walk-into-building (0x3C) event of the same building suppress a mild hit (> -0.5)
            for (const auto type : { EVENT_BUILDING_COLLISION, EVENT_POTENTIAL_WALK_INTO_BUILDING }) {
                if (ped->GetEventHandler().GetCurrentEventType() == type) {
                    auto buildingColEvent = static_cast<CEventBuildingCollision*>(ped->GetEventHandlerHistory().GetCurrentEvent());
                    if (buildingColEvent->m_building == m_building && dotProduct > -0.5f)
                        return false;
                }
            }
            // 0x4AD19F: the exe has no `dot <= -0.5` test here (the port had one, so a hit with -0.5 < dot <= -0.422 never counted)
            if (!ped->GetTaskManager().Find<TASK_COMPLEX_CLIMB>())
                return ped->GetEventHandler().GetCurrentEventType() != EVENT_GUN_AIMED_AT;
        }
    }
    return false;
}

// 0x4AD1E0
bool CEventBuildingCollision::IsHeadOnCollision(CPed* ped)
{
    CVector velocity = m_impactNormal;
    velocity.z = 0.0f;
    velocity.Normalise();
    return -DotProduct(velocity, ped->GetForward()) > 0.866f;
}

// 0x4B3120
bool CEventBuildingCollision::CanTreatBuildingAsObject(CBuilding* building)
{
    if (building->m_bIsTempBuilding)
        return true;

    CColModel* colModel = CModelInfo::GetModelInfo(building->m_nModelIndex)->GetColModel();
    CVector& boundMax = colModel->m_boundBox.m_vecMax;
    CVector& boundMin = colModel->m_boundBox.m_vecMin;
    float absoluteLengthX = fabs(boundMax.x - boundMin.x);
    float absoluteLengthY = fabs(boundMax.y - boundMin.y);
    float lengthZ = boundMax.z - boundMin.z;
    if (lengthZ < 2.0f && (absoluteLengthX < 6.0f || absoluteLengthY < 6.0f)
        || absoluteLengthX < 6.0f && absoluteLengthY < 6.0f)
    {
        return true;
    }
    return false;
}

