/*
    Plugin-SDK file
    Authors: GTA Community. See more here
    https://github.com/DK22Pac/plugin-sdk
    Do not delete this comment block. Respect others' work!
*/
#include "StdInc.h"

#include "Physical.h"
#include "portable/statehash.h"
#include "portable/sh20log.h" // SH21 debug logs (NOTSA_STATEHASH only)
#ifdef NOTSA_STATEHASH
#define COL29(...) notsa::rr::Col29Scope col29Scope_{ __VA_ARGS__ } // BOOTLOG29 (log only)
#define COL29PTS(...) notsa::rr::BootLog29Pts(__VA_ARGS__)
#else
#define COL29(...)
#define COL29PTS(...)
#endif
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#define PHY31(tag) notsa::rr::Phy31Scope phy31Scope_{ tag, this } // BOOTLOG31 (log only)
#define PHY31A(tag, names, ...) notsa::rr::Phy31Scope phy31Scope_{ tag, this, nullptr, names, { __VA_ARGS__ } }
#define PHY31B(tag, other, names, ...) notsa::rr::Phy31Scope phy31Scope_{ tag, this, other, names, { __VA_ARGS__ } }
#else
#define PHY31(...)
#define PHY31A(...)
#define PHY31B(...)
#endif
#ifdef NOTSA_STATEHASH
#define FRC116(tag, a, b, names, ...) notsa::rr::BootLog116Row(tag, a, b, names, { __VA_ARGS__ }) // BOOTLOG116 (log only)
#define FRC116RET(tag, a, b, v) [&]{ const bool r116_ = (v); notsa::rr::BootLog116Row(tag, a, b, "ret", { r116_ ? 1.f : 0.f }); return r116_; }()
#else
#define FRC116(...)
#define FRC116RET(tag, a, b, v) (v)
#endif
#include "CarCtrl.h"
#include "Glass.h"
#include "TaskSimpleClimb.h"
#include "RealTimeShadowManager.h"
#include "PhysicalSectors.h"
// NOTSA: Defined in `CarCtrl.cpp`. Returns the (x87) unrounded result of `CCarCtrl::FindGhostRoadHeight` (0x422370)
double FindGhostRoadHeightOriginal(CVehicle* vehicle);

namespace {
// Replicates the operation order of `CMatrix::Multiply3x3` (0x59C790), the sum is kept in extended precision and rounded to float only once
CVector PhysicalTransformVectorOriginal(const CMatrix& m, const CVector& v) {
    const auto &r = m.GetRight(), &f = m.GetForward(), &u = m.GetUp();
    return CVector{
        (float)(((x87d)u.x * v.z + (x87d)f.x * v.y) + (x87d)r.x * v.x),
        (float)(((x87d)u.y * v.z + (x87d)r.y * v.x) + (x87d)f.y * v.y),
        (float)(((x87d)u.z * v.z + (x87d)r.z * v.x) + (x87d)f.z * v.y)
    };
}

// Replicates the m_fMovingSpeed tail of `CPhysical::ProcessCollision` (exe 0x54E610-0x54E641) and `ProcessShift` (0x54DDFE-0x54DE2D): new - old stays unrounded, summed x, y, z
float PhysicalMovedDistanceOriginal(const CVector& np, const CVector& op) {
    const x87d dx = (x87d)np.x - op.x, dy = (x87d)np.y - op.y, dz = (x87d)np.z - op.z;
    return (float)std::sqrt((dx * dx + dy * dy) + dz * dz);
}

// Replicates `CrossProduct` (0x59C730): the products are not rounded to float before the subtraction
CVector PhysicalCrossProductOriginal(const CVector& a, const CVector& b) {
    return CVector{
        (float)((x87d)b.z * a.y - (x87d)a.z * b.y),
        (float)((x87d)a.z * b.x - (x87d)b.z * a.x),
        (float)((x87d)a.x * b.y - (x87d)b.x * a.y)
    };
}

// `dst += v * r` as the exe does it (0x5429F0, 0x542A50, 0x542B50, 0x5430A0, 0x543100, 0x543220): r = 1.0 / divisor stays on the x87 stack (extended), the x product is
// added unrounded, the y and z products are spilled to float first
void PhysicalAddScaledByRecip(CVector& dst, const CVector& v, x87d r) {
    dst.x = (float)((x87d)v.x * r + dst.x);
    const float ty = (float)((x87d)v.y * r);
    const float tz = (float)((x87d)v.z * r);
    dst.y = ty + dst.y;
    dst.z = tz + dst.z;
}

// Shared body of CPhysical::ApplyForce (0x542B50) and ApplyFrictionForce (0x543220): `moveSpeed`/`turnSpeed` are the accumulators (move/turn speed or their friction variants)
void PhysicalApplyForceImpl(CPhysical& p, const CVector& force, CVector point, CVector& moveSpeed, CVector& turnSpeed, bool updateTurn) {
#ifdef NOTSA_STATEHASH
    const bool bf174 = notsa::rr::BootLog174On(&p); if (bf174) notsa::rr::BootLog174In(p, force, point, p.m_vecMoveSpeed, p.m_vecTurnSpeed, updateTurn, &moveSpeed != &p.m_vecMoveSpeed); // BOOTLOG174 (log only)
#endif
    CVector moveForce = force;
    CVector turnForce = force;
    if (p.physicalFlags.bDisableZ) {
        moveForce.z = 0.0f;
    }
    if (!p.physicalFlags.bInfiniteMass && !p.physicalFlags.bDisableMoveForce) {
        PhysicalAddScaledByRecip(moveSpeed, moveForce, (x87d)1.0 / (x87d)p.m_fMass);
    }
    if (!p.physicalFlags.bDisableTurnForce && updateTurn) {
        float   turnMass = p.m_fTurnMass;
        CVector com{};
        if (p.physicalFlags.bInfiniteMass) {
            turnMass = (float)((((x87d)p.m_vecCentreOfMass.z * p.m_fMass) * p.m_vecCentreOfMass.z) * 0.5f + turnMass);
        } else {
            com = PhysicalTransformVectorOriginal(p.GetMatrix(), p.m_vecCentreOfMass); // 0x59C790
        }
        if (p.physicalFlags.bDisableMoveForce) {
            point.z     = 0.0f;
            turnForce.z = 0.0f;
        }
        const CVector diff{ point.x - com.x, point.y - com.y, point.z - com.z };
        const auto    cross = PhysicalCrossProductOriginal(diff, turnForce); // 0x59C730
#ifdef NOTSA_STATEHASH
        if (bf174) notsa::rr::BootLog174Calc(turnMass, com, point, turnForce, diff, cross, (float)((x87d)1.0 / (x87d)turnMass)); // BOOTLOG174 (log only)
#endif
        PhysicalAddScaledByRecip(turnSpeed, cross, (x87d)1.0 / (x87d)turnMass);
    }
#ifdef NOTSA_STATEHASH
    if (bf174) notsa::rr::BootLog174Out(p.m_vecMoveSpeed, p.m_vecTurnSpeed); // BOOTLOG174 (log only)
#endif
}

// Sector index calculation as done by `Add`/`RemoveAndAdd` (`floor(v * 0.02f + 60.0f)`, constants at 0x858B38 and 0x858B34)
int32 PhysicalGetSectorIdx(float v) {
    return notsa::PhysicalSectorIdx(v);
}

// Original (0x4072A0) uses `& 0xF` (also for negative coordinates), while `CWorld::GetRepeatSector` uses `abs(c) % 16`, which differs for negative values
CRepeatSector& PhysicalGetRepeatSector(int32 x, int32 y) {
    return CWorld::ms_aRepeatSectors[y & 0xF][x & 0xF];
}

// Get the list of the repeat sector in which a physical of the given type is stored
CPtrListDoubleLink<CPhysical*>* PhysicalGetRepeatSectorList(CRepeatSector& rs, eEntityType type) {
    switch (type) {
    case ENTITY_TYPE_VEHICLE: return reinterpret_cast<CPtrListDoubleLink<CPhysical*>*>(&rs.Vehicles);
    case ENTITY_TYPE_PED:     return reinterpret_cast<CPtrListDoubleLink<CPhysical*>*>(&rs.Peds);
    case ENTITY_TYPE_OBJECT:  return reinterpret_cast<CPtrListDoubleLink<CPhysical*>*>(&rs.Objects);
    default:                  NOTSA_UNREACHABLE_RET(nullptr, "Invalid physical type {}", (int32)type); // NOTE: Original uses the list from the previous iteration (or uninitialized memory)
    }
}
} // namespace

void CPhysical::InjectHooks()
{
    RH_ScopedVirtualClass(CPhysical, 0x863BA0, 23);
    RH_ScopedCategory("Entity");

    RH_ScopedInstall(Constructor, 0x542260);
    RH_ScopedInstall(Destructor, 0x542450);

    RH_ScopedInstall(RemoveAndAdd, 0x542560);
    RH_ScopedInstall(ApplyTurnForce, 0x542A50);
    RH_ScopedInstall(ApplyForce, 0x542B50);
    RH_ScopedInstall(GetSpeed, 0x542CE0);
    RH_ScopedInstall(ApplyMoveSpeed, 0x542DD0);
    RH_ScopedInstall(ApplyTurnSpeed, 0x542E20);
    RH_ScopedOverloadedInstall(ApplyMoveForce, "vec", 0x5429F0, void(CPhysical::*)(CVector force));
    RH_ScopedInstall(SetDamagedPieceRecord, 0x5428C0);
    RH_ScopedInstall(RemoveFromMovingList, 0x542860);
    RH_ScopedInstall(AddToMovingList, 0x542800);
    RH_ScopedVMTInstall(Add, 0x544A30);
    RH_ScopedVMTInstall(Remove, 0x5424C0);
    RH_ScopedVMTInstall(GetBoundRect, 0x5449B0);
    RH_ScopedVMTInstall(ProcessControl, 0x5485E0);
    RH_ScopedVMTInstall(ProcessCollision, 0x54DFB0);
    RH_ScopedVMTInstall(ProcessShift, 0x54DB10);
    RH_ScopedVMTInstall(TestCollision, 0x54DEC0);
    RH_ScopedVMTInstall(ProcessEntityCollision, 0x546D00);
    RH_ScopedInstall(ApplyGravity, 0x542FE0);
    RH_ScopedInstall(ApplyFrictionMoveForce, 0x5430A0);
    RH_ScopedInstall(ApplyFrictionTurnForce, 0x543100);
    RH_ScopedInstall(ApplyFrictionForce, 0x543220);
    RH_ScopedInstall(SkipPhysics, 0x5433B0);
    RH_ScopedInstall(AddCollisionRecord, 0x543490);
    RH_ScopedInstall(GetHasCollidedWith, 0x543540);
    RH_ScopedInstall(GetHasCollidedWithAnyObject, 0x543580);
    RH_ScopedOverloadedInstall(ApplyCollision, "1", 0x5435C0, bool(CPhysical::*)(CEntity*, const CColPoint&, float&));
    RH_ScopedOverloadedInstall(ApplySoftCollision, "1", 0x543890, bool(CPhysical::*)(CEntity*, const CColPoint&, float&));
    RH_ScopedInstall(ApplySpringCollision, 0x543C90);
    RH_ScopedInstall(ApplySpringCollisionAlt, 0x543D60);
    RH_ScopedInstall(ApplySpringDampening, 0x543E90);
    RH_ScopedInstall(ApplySpringDampeningOld, 0x544100);
    RH_ScopedInstall(RemoveRefsToEntity, 0x544280);
    RH_ScopedInstall(DettachEntityFromEntity, 0x5442F0);
    RH_ScopedInstall(DettachAutoAttachedEntity, 0x5446A0);
    RH_ScopedInstall(GetLightingFromCol, 0x5447B0);
    RH_ScopedInstall(GetLightingTotal, 0x544850);
    RH_ScopedInstall(CanPhysicalBeDamaged, 0x5448B0);
    RH_ScopedInstall(ApplyAirResistance, 0x544C40);
    RH_ScopedInstall(ApplyCollisionAlt, 0x544D50);
    RH_ScopedOverloadedInstall(ApplyFriction, "self", 0x5454C0, bool(CPhysical::*)(float, CColPoint&));
    RH_ScopedOverloadedInstall(ApplyFriction, "other", 0x545980, bool(CPhysical::*)(CPhysical*, float, CColPoint&));
    RH_ScopedInstall(ProcessShiftSectorList, 0x546670);
    RH_ScopedInstall(ApplyScriptCollision, 0x546ED0);
    RH_ScopedInstall(ApplySpeed, 0x547B80);
    RH_ScopedInstall(UnsetIsInSafePosition, 0x548320);
    RH_ScopedOverloadedInstall(ApplyFriction, "void", 0x5483D0, void(CPhysical::*)());
    RH_ScopedOverloadedInstall(ApplyCollision, "2", 0x548680, bool(CPhysical::*)(CEntity*, CColPoint&, float&, float&));
    RH_ScopedOverloadedInstall(ApplySoftCollision, "2", 0x54A2C0, bool(CPhysical::*)(CPhysical*, CColPoint&, float&, float&));
    RH_ScopedInstall(ProcessCollisionSectorList, 0x54BA60);
    RH_ScopedInstall(ProcessCollisionSectorList_SimpleCar, 0x54CFF0);
    RH_ScopedOverloadedInstall(AttachEntityToEntity, "vec", 0x54D570, void(CPhysical::*)(CPhysical*, CVector, CVector));
    RH_ScopedOverloadedInstall(AttachEntityToEntity, "quat", 0x54D690, void(CPhysical::*)(CPhysical*, CVector*, CQuaternion*));
    RH_ScopedInstall(CheckCollision, 0x54D920);
    RH_ScopedInstall(CheckCollision_SimpleCar, 0x54DAB0);
    RH_ScopedInstall(PlacePhysicalRelativeToOtherPhysical, 0x546DB0);
    RH_ScopedInstall(PositionAttachedEntity, 0x546FF0);
}

// 0x542260
CPhysical::CPhysical() : CEntity()
{
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLogLs2('Y', -1, 0);
#endif
    m_pCollisionList.m_node = nullptr;

    CPlaceable::AllocateStaticMatrix();
    m_matrix->SetUnity();

    ResetMoveSpeed();
    ResetTurnSpeed();
    m_vecFrictionMoveSpeed.Set(0.0f, 0.0f, 0.0f);
    m_vecFrictionTurnSpeed.Set(0.0f, 0.0f, 0.0f);
    m_vecForce.Set(0.0f, 0.0f, 0.0f);
    m_vecTorque.Set(0.0f, 0.0f, 0.0f);

    m_fMass = 1.0f;
    m_fTurnMass = 1.0f;
    m_fVelocityFrequency = 1.0f;
    m_fAirResistance = 0.1f;
    m_pMovingList = nullptr;
    m_nFakePhysics = 0;
    m_nNumEntitiesCollided = 0;
    std::ranges::fill(m_apCollidedEntities, nullptr);

    m_nPieceType = 0;

    m_fDamageIntensity = 0.0f;
    m_pDamageEntity = nullptr;

    m_vecLastCollisionImpactVelocity.Set(0.0f, 0.0f, 0.0f);
    m_vecLastCollisionPosn.Set(0.0f, 0.0f, 0.0f);

    SetUsesCollision(true);

    m_vecCentreOfMass.Set(0.0f, 0.0f, 0.0f);

    m_fMovingSpeed = 0.0f;
    m_pAttachedTo = nullptr;
    m_pEntityIgnoredCollision = nullptr;

    m_qAttachedEntityRotation = CQuaternion(0.0f, 0.0f, 0.0f, 0.0f);

    m_fDynamicLighting = 0.0f;
    m_pShadowData = nullptr;
    field_38 = 100.0f;

    m_nPhysicalFlags = 0;
    physicalFlags.bApplyGravity = true;

    m_nContactSurface = SURFACE_DEFAULT; // NOTSA; If not initialize, it will go out of bounds in the SurfaceInfos_c
    m_fContactSurfaceBrightness = 1.0f;
}

// 0x542450
CPhysical::~CPhysical()
{
    if (m_pShadowData)
        g_realTimeShadowMan.ReturnRealTimeShadow(m_pShadowData);

    m_pCollisionList.Flush();
}

// 0x544A30
void CPhysical::Add()
{
    if (m_bIsBIGBuilding) {
        CEntity::Add();
        return;
    }

    const auto rect       = GetBoundRect();
    const auto minSectorX = PhysicalGetSectorIdx(rect.left);
    const auto minSectorY = PhysicalGetSectorIdx(rect.bottom);
    const auto maxSectorX = notsa::PhysicalLimitSectorSpan(minSectorX, PhysicalGetSectorIdx(rect.right));
    const auto maxSectorY = notsa::PhysicalLimitSectorSpan(minSectorY, PhysicalGetSectorIdx(rect.top));
    for (int32 sectorY = minSectorY; sectorY <= maxSectorY; ++sectorY) {
        for (int32 sectorX = minSectorX; sectorX <= maxSectorX; ++sectorX) {
            auto& rs   = PhysicalGetRepeatSector(sectorX, sectorY);
            auto* list = PhysicalGetRepeatSectorList(rs, GetType());

            const auto entryInfoNode = new CEntryInfoNode();
            entryInfoNode->m_doubleLink     = list->AddItem(this);
            entryInfoNode->m_doubleLinkList = list;
            entryInfoNode->m_repeatSector   = &rs;
            entryInfoNode->AddToList(m_pCollisionList.m_node);
            m_pCollisionList.m_node = entryInfoNode;
        }
    }
}

// 0x5424C0
void CPhysical::Remove()
{
    if (m_bIsBIGBuilding) {
        CEntity::Remove();
        return;
    }

    CEntryInfoNode* entryInfoNode = m_pCollisionList.m_node;
    while (entryInfoNode) {
        CEntryInfoNode* nextEntryInfoNode = entryInfoNode->m_next;
        entryInfoNode->m_doubleLinkList->DeleteNode(entryInfoNode->m_doubleLink);
        m_pCollisionList.DeleteNode(entryInfoNode);

        entryInfoNode = nextEntryInfoNode;
    }
}

// 0x5449B0
CRect CPhysical::GetBoundRect() const {
    CVector boundCentre = CEntity::GetBoundCentre();
    const float fRadius = CModelInfo::GetModelInfo(m_nModelIndex)->GetColModel()->GetBoundRadius();
    return CRect(
        boundCentre.x - fRadius, 
        boundCentre.y - fRadius, 
        boundCentre.x + fRadius, 
        boundCentre.y + fRadius
    );
}

// 0x5485E0
void CPhysical::ProcessControl()
{
#ifdef NOTSA_STATEHASH
    const notsa::rr::Ped45Scope ped45("CPhysical::ProcessControl", this); // BOOTLOG45 (log only)
    const notsa::rr::Cjvel155Scope cj155("CPhysical::ProcessControl", this); // BOOTLOG155 (log only)
    const notsa::rr::Mov158Scope mov158("CPhysical::ProcessControl", this); // BOOTLOG158 (log only)
#endif
    PHY31("p.ctl");
    if (!GetIsTypePed())
        physicalFlags.bSubmergedInWater = false;

    SetHasHitWall(false);
    SetWasPostponed(false);
    SetIsInSafePosition(false);
    SetHasContacted(false);

    if (GetStatus() != STATUS_SIMPLE)
    {
        physicalFlags.bDoorHitEndStop = false;
        physicalFlags.bOnSolidSurface = false;
        m_nNumEntitiesCollided = 0;
        m_nPieceType = 0;
        m_fDamageIntensity = 0.0f;
        CEntity::SafeCleanUpRef(m_pDamageEntity);
        m_pDamageEntity = nullptr;
#ifdef NOTSA_STATEHASH
        notsa::rr::BootLogCjvelMark("phys.before.ApplyFriction", this); // BOOTLOG155 (log only)
#endif
        ApplyFriction();
#ifdef NOTSA_STATEHASH
        notsa::rr::BootLogCjvelMark("phys.after.ApplyFriction", this); // BOOTLOG155 (log only)
#endif
        if (!m_pAttachedTo || physicalFlags.bInfiniteMass)
        {
            ApplyGravity();
#ifdef NOTSA_STATEHASH
            notsa::rr::BootLogCjvelMark("phys.after.ApplyGravity", this); // BOOTLOG155 (log only)
#endif
            ApplyAirResistance();
#ifdef NOTSA_STATEHASH
            notsa::rr::BootLogCjvelMark("phys.after.ApplyAirResistance", this); // BOOTLOG155 (log only)
#endif
        }
    }
}

// 0x54DFB0
void CPhysical::ProcessCollision() {
#ifdef NOTSA_STATEHASH
    const notsa::rr::Ped45Scope ped45("CPhysical::ProcessCollision", this); // BOOTLOG45 (log only)
    const notsa::rr::Cjvel155Scope cj155("CPhysical::ProcessCollision", this); // BOOTLOG155 (log only)
    const notsa::rr::Mov158Scope mov158("CPhysical::ProcessCollision", this); // BOOTLOG158 (log only)
#endif
    PHY31("p.col");
    ZoneScoped;
    SH21_SCOPE(this, "CPhysical::ProcessCollision");
#ifdef NOTSA_STATEHASH
    const notsa::rr::Obj43Scope obj43("pcol", this); // BOOTLOG43 (log only): pre row now, post row at every return
#endif

    auto* vehicle    = AsVehicle();
    auto* automobile = AsAutomobile();
    auto* bike       = AsBike();

    m_fMovingSpeed = 0.0f;
    physicalFlags.bProcessingShift = false;
    physicalFlags.bSkipLineCol = false;
    if (GetUsesCollision() && !physicalFlags.bDisableSimpleCollision) {
        if (GetStatus() == STATUS_SIMPLE) {
            if (CheckCollision_SimpleCar() && GetStatus() == STATUS_SIMPLE) {
                SetStatus(STATUS_PHYSICS);
                if (GetIsTypeVehicle())
                    CCarCtrl::SwitchVehicleToRealPhysics(vehicle);
            }
            SetIsStuck(false);
            SetIsInSafePosition(true);
            RemoveAndAdd();
            return;
        }

        // TODO:
        // Refactor this to be a lambda that takes in these variables as parameters,
        // this way we keep the array reference (so oob checks in debug still work and shit)
        if (GetStatus() == STATUS_GHOST) {
            CColPoint* wheelsColPoints = nullptr;
            float* pfWheelsSuspensionCompression = nullptr;
            CVector* wheelsCollisionPositions = nullptr;
            if (vehicle->m_nVehicleSubType) { // todo: m_nVehicleSubType
                bike->m_aGroundPhysicalPtrs[0] = nullptr; // todo: enum
                bike->m_aGroundPhysicalPtrs[1] = nullptr;
                bike->m_aGroundPhysicalPtrs[2] = nullptr;
                bike->m_aGroundPhysicalPtrs[3] = nullptr;
                wheelsColPoints = bike->m_aWheelColPoints.data();
                pfWheelsSuspensionCompression = bike->m_aWheelRatios.data();
                wheelsCollisionPositions = bike->m_aGroundOffsets.data();
            }
            else {
                automobile->m_apWheelCollisionEntity[0] = nullptr;
                automobile->m_apWheelCollisionEntity[1] = nullptr;
                automobile->m_apWheelCollisionEntity[2] = nullptr;
                automobile->m_apWheelCollisionEntity[3] = nullptr;

                // TODO: Use std::array<> for these local variables
                wheelsColPoints = automobile->m_wheelColPoint.data();
                pfWheelsSuspensionCompression = automobile->m_fWheelsSuspensionCompression.data();
                wheelsCollisionPositions = automobile->m_vWheelCollisionPos.data();
            }
            CCollisionData* colData = GetColModel()->m_pColData;
            int32 collisionIndex = 0;
            while (true) {
                int32 colLinesCount = (int8)colData->m_nNumLines; // exe 0x54E0E2: movsx ecx, byte [colData+6] (signed)
                if (colData->bUsesDisks)
                    colLinesCount = 0;
                if (collisionIndex >= colLinesCount) {
                    SetIsStuck(false);
                    SetIsInSafePosition(true);
                    m_vecMoveSpeed.z = 0.0f;
                    m_vecTurnSpeed.x = 0.0f;
                    m_vecTurnSpeed.y = 0.0f;
                    m_matrix->ForceUpVector(CVector(0.0f, 0.0f, 1.0f));
                    GetPosition().z = (float)(X87R(FindGhostRoadHeightOriginal(vehicle) + vehicle->GetHeightAboveRoad())); // 0x54E366 - x87: the road height is not rounded to float before the addition
                    ApplySpeed();
                    m_matrix->Reorthogonalise();
                    RemoveAndAdd();
                    vehicle->vehicleFlags.bVehicleColProcessed = true;
                    return;
                }

                CColPoint* wheelColPoint = &wheelsColPoints[collisionIndex];
                CColLine* colLine = &colData->m_pLines[collisionIndex];
                CVector vecColLinePosStart = m_matrix->TransformPoint(colLine->m_vecStart);
                CVector vecColLinePosEnd = m_matrix->TransformPoint(colLine->m_vecEnd);
                wheelColPoint->m_vecNormal = CVector(0.0f, 0.0f, 1.0f);
                wheelColPoint->m_nSurfaceTypeA = SURFACE_WHEELBASE;
                wheelColPoint->m_nSurfaceTypeB = SURFACE_TARMAC;
                wheelColPoint->m_fDepth = 0.0f;
                const double fGhostRoadHeightExt = FindGhostRoadHeightOriginal(vehicle); // 0x54E186
                const float fGhostRoadHeight = (float)fGhostRoadHeightExt;
                // x87: the 1st compare uses the unrounded value, the later ones the one stored as float.
                // exe 0x54E18F-0x54E19B: fcomp start.z / test ah,0x41 / jne -> the (road <= start.z) arm is taken for `<=` AND for NaN (C0/C3 set on unordered); only an ordered `>` falls into the compression 0 / point = start arm
                if (!(fGhostRoadHeightExt > vecColLinePosStart.z)) {
                    if (fGhostRoadHeight > vecColLinePosEnd.z) {
                        float fWheelSuspensionCompression = (vecColLinePosStart.z - fGhostRoadHeight) / (vecColLinePosStart.z - vecColLinePosEnd.z);
                        pfWheelsSuspensionCompression[collisionIndex] = fWheelSuspensionCompression;
                        wheelColPoint->m_vecPoint = (vecColLinePosEnd - vecColLinePosStart) * fWheelSuspensionCompression + vecColLinePosStart;
                    }
                    else {
                        pfWheelsSuspensionCompression[collisionIndex] = 1.0f;
                        wheelColPoint->m_vecPoint = vecColLinePosEnd;
                    }
                }
                else {
                    pfWheelsSuspensionCompression[collisionIndex] = 0.0f;
                    wheelColPoint->m_vecPoint = vecColLinePosStart;
                }
                wheelsCollisionPositions[collisionIndex] = wheelColPoint->m_vecPoint - GetPosition();
                collisionIndex++;
            }
        }
        CVector vecOldMoveSpeed = m_vecMoveSpeed;
        float fOldTimeStep = CTimer::GetTimeStep();
        float fOldElasticity = m_fElasticity;
        CMatrix oldEntityMatrix(*m_matrix);
        bool bProcessCollisionBeforeSettingTimeStep = false;
        bool bUnknown = false;
        uint8 collisionSteps = SpecialEntityCalcCollisionSteps(bProcessCollisionBeforeSettingTimeStep, bUnknown);
        float fStep = fOldTimeStep / collisionSteps;
        if (bProcessCollisionBeforeSettingTimeStep)
        {
            ApplySpeed();
            m_matrix->Reorthogonalise();
            physicalFlags.bProcessingShift = false;
            physicalFlags.bSkipLineCol = false;
            physicalFlags.bForceHitReturnFalse = true;
            bool bOldUsesCollision = GetUsesCollision();
            SetUsesCollision(false);
            if (!CheckCollision())
            {
                physicalFlags.bForceHitReturnFalse = false;
                SetUsesCollision(bOldUsesCollision);
                if (GetIsTypeVehicle())
                    vehicle->vehicleFlags.bVehicleColProcessed = true;
                SetIsStuck(false);
                SetIsInSafePosition(true);
                physicalFlags.bProcessCollisionEvenIfStationary = false;
                physicalFlags.bSkipLineCol = false;
                m_fElasticity = fOldElasticity;
                m_fMovingSpeed = PhysicalMovedDistanceOriginal(GetPosition(), oldEntityMatrix.GetPosition()); // exe 0x54E629 (shared tail)
                RemoveAndAdd();
                return;
            }
            SetUsesCollision(bOldUsesCollision);
            physicalFlags.bForceHitReturnFalse = false;
            *static_cast<CMatrix*>(m_matrix) = oldEntityMatrix;
            m_vecMoveSpeed = vecOldMoveSpeed;
            if (GetIsTypeVehicle() && vehicle->vehicleFlags.bIsLawEnforcer)
                m_fElasticity *= HIGHSPEED_ELASTICITY_MULT_COPCAR;
        }

        CPed* ped = this->AsPed();
        if (collisionSteps > 1u)
        {
            for (uint8 stepIndex = 1; stepIndex < collisionSteps; stepIndex++)
            {
                CTimer::UpdateTimeStep(stepIndex * fStep);
                ApplySpeed();
                bool bCheckCollision = CheckCollision();
                if (GetIsTypePed() && m_vecMoveSpeed.z == 0.0f && !ped->bWasStanding && ped->bIsStanding) {
                    oldEntityMatrix.GetPosition().z = GetPosition().z;
                }
                *static_cast<CMatrix*>(m_matrix) = oldEntityMatrix;
                CTimer::UpdateTimeStep(fOldTimeStep);
                if (bCheckCollision) {
                    m_fElasticity = fOldElasticity;
                    return;
                }
                if (GetIsTypeVehicle()) {
                    if (vehicle->m_nVehicleType) { // todo: m_nVehicleType
                        if (vehicle->IsBike()) {
                            bike->m_aWheelRatios[0] = 1.0f; // todo: enum
                            bike->m_aWheelRatios[1] = 1.0f;
                            bike->m_aWheelRatios[2] = 1.0f;
                            bike->m_aWheelRatios[3] = 1.0f;
                        }
                        else if (vehicle->IsTrailer()) {
                            automobile->m_fWheelsSuspensionCompression[0] = 1.0f;
                            automobile->m_fWheelsSuspensionCompression[1] = 1.0f;
                            automobile->m_fWheelsSuspensionCompression[2] = 1.0f;
                        }
                    }
                    else {
                        automobile->m_fWheelsSuspensionCompression[0] = 1.0f;
                        automobile->m_fWheelsSuspensionCompression[1] = 1.0f;
                        automobile->m_fWheelsSuspensionCompression[2] = 1.0f;
                        automobile->m_fWheelsSuspensionCompression[3] = 1.0f;
                    }
                }
            }
        }

        ApplySpeed();
        m_matrix->Reorthogonalise();
        physicalFlags.bProcessingShift = false;
        physicalFlags.bSkipLineCol = false;
        if (   m_vecMoveSpeed != 0.0f
            || m_vecTurnSpeed != 0.0f
            || physicalFlags.bProcessCollisionEvenIfStationary
            || GetStatus() == STATUS_PLAYER
            || GetIsTypeVehicle() && vehicle->vehicleFlags.bRestingOnPhysical // 0x54E760: test [vehicle+0x42C], 2 = bRestingOnPhysical (not bIsCarParkVehicle)
            || GetIsTypePed() && (ped->IsPlayer() || ped->bTestForBlockedPositions|| !ped->bIsStanding))
        {
            if (GetIsTypeVehicle())
                vehicle->vehicleFlags.bVehicleColProcessed = true;
            if (CheckCollision()) {
                *static_cast<CMatrix*>(m_matrix) = oldEntityMatrix;
                m_fElasticity = fOldElasticity;
                return;
            }
        }
        else if (GetIsTypePed()) {
            ped->bIsStanding = true;
        }
        SetIsStuck(false);
        SetIsInSafePosition(true);
        physicalFlags.bProcessCollisionEvenIfStationary = false;
        physicalFlags.bSkipLineCol = false;
        m_fElasticity = fOldElasticity;
        m_fMovingSpeed = PhysicalMovedDistanceOriginal(GetPosition(), oldEntityMatrix.GetPosition()); // exe 0x54E629 (shared tail)
        RemoveAndAdd();
        return;
    }
    SetIsStuck(false);
    SetIsInSafePosition(true);
    RemoveAndAdd();
}

// 0x54DB10
void CPhysical::ProcessShift() {
#ifdef NOTSA_STATEHASH
    const notsa::rr::Ped45Scope ped45("CPhysical::ProcessShift", this); // BOOTLOG45 (log only)
    const notsa::rr::Mov158Scope mov158("CPhysical::ProcessShift", this); // BOOTLOG158 (log only)
#endif
    PHY31("p.shift");
    ZoneScoped;

    CRect boundingBox = GetBoundRect();
    m_fMovingSpeed = 0.0f;

    bool bPhysicalFlagsSet = m_nPhysicalFlags & (PHYSICAL_DISABLE_MOVE_FORCE | PHYSICAL_INFINITE_MASS | PHYSICAL_DISABLE_Z);
    if (GetStatus() == STATUS_SIMPLE || bPhysicalFlagsSet)
    {
        if (bPhysicalFlagsSet)
        {
            ResetTurnSpeed();
        }
        SetIsStuck(false);
        SetIsInSafePosition(true);
        RemoveAndAdd();
    }
    else
    {
        if (GetHasHitWall())
        {
            // 0x54DB63..0x54DB92: for a ped the exe damps the speeds when it has no standing entity, or when the DWORD at +0x40 of the standing
            // entity (physicalFlags - NOT the CEntity flags at +0x1C; for a CBuilding this is the next pool slot's data) does not have bit 2 set or has
            // bit 3 set; otherwise (and for all non-peds) only CWorld::bSecondShift decides.
            bool bPedDamp = false;
            if (GetIsTypePed()) {
                const auto* standingOn = AsPed()->m_standingOnEntity;
                bPedDamp = !standingOn;
                if (standingOn) {
                    const auto standingFlags = *reinterpret_cast<const uint32*>(reinterpret_cast<const uint8*>(standingOn) + 0x40);
                    bPedDamp = !(standingFlags & 4) || (standingFlags & 8);
                }
            }
            if (bPedDamp || CWorld::bSecondShift)
            {
                float fMoveSpeedShift = (float)x87::pow(X87W((x87d)CPhysical::PHYSICAL_SHIFT_SPEED_DAMP), X87W((x87d)CTimer::GetTimeStep())); // exe 0x54DB9E: fstp dword (argument of CVector::operator*=)
                m_vecMoveSpeed *= fMoveSpeedShift;
                float fTurnSpeedShift = (float)x87::pow(X87W((x87d)CPhysical::PHYSICAL_SHIFT_SPEED_DAMP), X87W((x87d)CTimer::GetTimeStep())); // exe 0x54DBBB: fstp dword
                m_vecTurnSpeed *= fTurnSpeedShift;
            }
        }

        CMatrix oldEntityMatrix(*m_matrix);
        ApplySpeed();
        m_matrix->Reorthogonalise();
        CWorld::AdvanceCurrentScanCode();

        bool bShifted = false;
        if (GetIsTypeVehicle())
        {
            physicalFlags.bProcessingShift = true;
        }

        // todo: shadow var
        int32 startSectorX = CWorld::GetSectorX(boundingBox.left);
        int32 startSectorY = CWorld::GetSectorY(boundingBox.bottom);
        int32 endSectorX = CWorld::GetSectorX(boundingBox.right);
        int32 endSectorY = CWorld::GetSectorY(boundingBox.top);
        for (int32 sectorY = startSectorY; sectorY <= endSectorY; ++sectorY) {
            for (int32 sectorX = startSectorX; sectorX <= endSectorX; ++sectorX) {
                if (ProcessShiftSectorList(sectorX, sectorY))
                    bShifted = true;
            }
        }
        physicalFlags.bProcessingShift = false;

        if (bShifted || GetIsTypeVehicle()) {
            CWorld::AdvanceCurrentScanCode();
            bool bShifted2 = false;
            int32 startSectorX = CWorld::GetSectorX(boundingBox.left);
            int32 startSectorY = CWorld::GetSectorY(boundingBox.bottom);
            int32 endSectorX = CWorld::GetSectorX(boundingBox.right);
            int32 endSectorY = CWorld::GetSectorY(boundingBox.top);
            for (int32 sectorY = startSectorY; sectorY <= endSectorY; ++sectorY) {
                for (int32 sectorX = startSectorX; sectorX <= endSectorX; ++sectorX) {
                    if (ProcessCollisionSectorList(sectorX, sectorY)) {
                        if (!CWorld::bSecondShift) {
                            *(CMatrix*)m_matrix = oldEntityMatrix;
                            return;
                        }
                        bShifted2 = true;
                    }
                }
            }
            if (bShifted2)
            {
                *(CMatrix*)m_matrix = oldEntityMatrix;
                return;
            }
        }
        SetIsStuck(false);
        SetIsInSafePosition(true);
        { // exe 0x54E610-0x54E641: the new - old differences stay unrounded in x87 (not rounded to float), summed x, y, z
            const auto& np = GetPosition(); const auto& op = oldEntityMatrix.GetPosition();
            const x87d dx = (x87d)np.x - op.x, dy = (x87d)np.y - op.y, dz = (x87d)np.z - op.z;
            m_fMovingSpeed = (float)std::sqrt((dx * dx + dy * dy) + dz * dz);
        }
        RemoveAndAdd();
    }
}

// 0x54DEC0
bool CPhysical::TestCollision(bool bApplySpeed) {
    CMatrix entityMatrix(*m_matrix);
    physicalFlags.bForceHitReturnFalse = true;
    physicalFlags.bSkipLineCol = true;
    bool bOldUsesCollision = GetUsesCollision();
    SetUsesCollision(false);
    bool bTestForBlockedPositions = false;

    CPed* ped = AsPed();
    if (GetIsTypePed() && ped->bTestForBlockedPositions) {
        bTestForBlockedPositions = true;
        ped->bTestForBlockedPositions = false;
    }

    if (bApplySpeed)
        ApplySpeed();

    bool bCheckCollision = CheckCollision();
    SetUsesCollision(bOldUsesCollision);
    physicalFlags.bForceHitReturnFalse = false;
    physicalFlags.bSkipLineCol = false;
    *(CMatrix*)m_matrix = entityMatrix;
    if (bTestForBlockedPositions)
        ped->bTestForBlockedPositions = true;

    return bCheckCollision;
}

// 0x546D00
int32 CPhysical::ProcessEntityCollision(CEntity* entity, CColPoint* colPoint) {
    CColModel* colModel = CModelInfo::GetModelInfo(m_nModelIndex)->GetColModel();
    int32 totalColPointsToProcess = CCollision::ProcessColModels(*m_matrix, *colModel, entity->GetMatrix(), *entity->GetColModel(), *(std::array<CColPoint, 32>*)colPoint/*should be okay for now*/, nullptr, nullptr, false);
    if (totalColPointsToProcess > 0) {
        AddCollisionRecord(entity);
        if (!entity->GetIsTypeBuilding())
            entity->AsPhysical()->AddCollisionRecord(this);

        // 0x546D83..0x546D96: also set when the entity is waiting for collision (flag 0x40000)
        if (entity->GetIsTypeBuilding() || entity->GetIsStatic() || entity->m_bIsStaticWaitingForCollision)
            SetHasHitWall(true);
    }
    return totalColPointsToProcess;
}

// 0x542560
void CPhysical::RemoveAndAdd() {
    if (m_bIsBIGBuilding) {
        CEntity::Remove();
        CEntity::Add();
        return;
    }

    // Reuse the existing entry info nodes (and their double link nodes) where possible
    CEntryInfoNode* entryInfoNode = m_pCollisionList.m_node;

    const auto rect       = GetBoundRect();
    const auto minSectorX = PhysicalGetSectorIdx(rect.left);
    const auto minSectorY = PhysicalGetSectorIdx(rect.bottom);
    const auto maxSectorX = notsa::PhysicalLimitSectorSpan(minSectorX, PhysicalGetSectorIdx(rect.right));
    const auto maxSectorY = notsa::PhysicalLimitSectorSpan(minSectorY, PhysicalGetSectorIdx(rect.top));
    for (int32 sectorY = minSectorY; sectorY <= maxSectorY; ++sectorY) {
        for (int32 sectorX = minSectorX; sectorX <= maxSectorX; ++sectorX) {
            auto& rs   = PhysicalGetRepeatSector(sectorX, sectorY);
            auto* list = PhysicalGetRepeatSectorList(rs, GetType());

            if (entryInfoNode) {
                // Move the node from the old list to the new one
                const auto doubleLink = entryInfoNode->m_doubleLink;
                entryInfoNode->m_doubleLinkList->UnlinkNode(doubleLink);
                list->AddNode(doubleLink);

                entryInfoNode->m_repeatSector   = &rs;
                entryInfoNode->m_doubleLinkList = list;
                entryInfoNode                   = entryInfoNode->m_next;
            } else {
                const auto newEntryInfoNode = new CEntryInfoNode();
                newEntryInfoNode->m_doubleLink     = list->AddItem(this);
                newEntryInfoNode->m_doubleLinkList = list;
                newEntryInfoNode->m_repeatSector   = &rs;
                newEntryInfoNode->AddToList(m_pCollisionList.m_node);
                m_pCollisionList.m_node = newEntryInfoNode;
            }
        }
    }

    // Delete the entries which are no longer needed
    while (entryInfoNode) {
        const auto next = entryInfoNode->m_next;
        entryInfoNode->m_doubleLinkList->DeleteNode(entryInfoNode->m_doubleLink);
        m_pCollisionList.DeleteNode(entryInfoNode);
        entryInfoNode = next;
    }
}

// 0x542800
void CPhysical::AddToMovingList()
{
#ifdef NOTSA_STATEHASH
    const notsa::rr::Ml173Scope ml173("AddToMovingList", this); // BOOTLOG173 (log only)
    notsa::rr::BootLogMovList("mvadd", this, m_pMovingList != nullptr, m_pMovingList != nullptr || !m_bIsStaticWaitingForCollision); // BOOTLOG158 (log only)
#endif
    if (!m_pMovingList && !m_bIsStaticWaitingForCollision)
    {
        auto pLink = CWorld::ms_listMovingEntityPtrs.AddItem(this);
        m_pMovingList = pLink;
#ifdef NOTSA_STATEHASH
        notsa::rr::BootLog99Pop("mvadd", this); // BOOTLOG99 (log only, peds only)
#endif
    }
}

// 0x542860
void CPhysical::RemoveFromMovingList()
{
#ifdef NOTSA_STATEHASH
    const notsa::rr::Ml173Scope ml173("RemoveFromMovingList", this); // BOOTLOG173 (log only)
    notsa::rr::BootLogMovList("mvrem", this, m_pMovingList != nullptr, false); // BOOTLOG158 (log only)
#endif
    if (m_pMovingList) {
#ifdef NOTSA_STATEHASH
        notsa::rr::BootLog99Pop("mvrem", this); // BOOTLOG99 (log only, peds only)
#endif
        CWorld::ms_listMovingEntityPtrs.DeleteNode(m_pMovingList);
        m_pMovingList = nullptr;
    }
}

// 0x5428C0
void CPhysical::SetDamagedPieceRecord(float fDamageIntensity, CEntity* entity, const CColPoint& colPoint, float fDistanceMult)
{
    auto* object = AsObject();
    if (fDamageIntensity > m_fDamageIntensity) {
        m_fDamageIntensity = fDamageIntensity;
        m_nPieceType = colPoint.m_nPieceTypeA;

        // CEntity::ChangeEntityReference?
        if (m_pDamageEntity)
            m_pDamageEntity->CleanUpOldReference(&m_pDamageEntity);
        m_pDamageEntity = entity;
        entity->RegisterReference(&m_pDamageEntity);

        m_vecLastCollisionPosn = colPoint.m_vecPoint;
        m_vecLastCollisionImpactVelocity = fDistanceMult * colPoint.m_vecNormal;
        if (GetIsTypeObject() && colPoint.m_nSurfaceTypeB == SURFACE_CAR_MOVINGCOMPONENT)
            object->objectFlags.bDamaged = 1;
        else if (entity->GetIsTypeObject() && colPoint.m_nSurfaceTypeA == SURFACE_CAR_MOVINGCOMPONENT)
            entity->AsObject()->objectFlags.bDamaged = 1;
    }

    if (physicalFlags.bDisableZ) {
        if (entity->m_nModelIndex == ModelIndices::MI_POOL_CUE_BALL && GetIsTypeObject()) {
            object->m_nLastWeaponDamage = object->m_nLastWeaponDamage != 255 ? WEAPON_RUNOVERBYCAR : WEAPON_DROWNING;
        }
    }
}

// 0x4ABBA0
void CPhysical::ApplyMoveForce(float x, float y, float z)
{
    return ApplyMoveForce(CVector(x, y ,z));
}

// 0x5429F0
void CPhysical::ApplyMoveForce(CVector force)
{
#ifdef NOTSA_STATEHASH
    const notsa::rr::Tf183Op op183(this, "moveForce", force, nullptr); // BOOTLOG183 (log only)
#endif
    PHY31A("p.mf", "f", force.x, force.y, force.z);
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLogMovRow("applyMoveForce", this, "fx,fy,fz,mass,infMass,disMove", { force.x, force.y, force.z, m_fMass, (int)physicalFlags.bInfiniteMass, (int)physicalFlags.bDisableMoveForce }, true); // BOOTLOG158 (log only)
#endif
    if (!physicalFlags.bInfiniteMass && !physicalFlags.bDisableMoveForce) {
        if (physicalFlags.bDisableZ)
            force.z = 0.0f;
        PhysicalAddScaledByRecip(m_vecMoveSpeed, force, (x87d)1.0 / (x87d)m_fMass); // reciprocal multiply, not a division
    }
}

// 0x542A50
void CPhysical::ApplyTurnForce(CVector force, CVector point) {
#ifdef NOTSA_STATEHASH
    const notsa::rr::Tf183Op op183(this, "turnForce", force, &point); // BOOTLOG183 (log only)
#endif
    PHY31A("p.tf", "f,p", force.x, force.y, force.z, point.x, point.y, point.z);
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLogMovRow("applyTurnForce", this, "fx,fy,fz,px,py,pz,turnMass", { force.x, force.y, force.z, point.x, point.y, point.z, m_fTurnMass }, true); // BOOTLOG158 (log only)
#endif
    if (physicalFlags.bDisableTurnForce) {
        return;
    }

    CVector com{};
    if (!physicalFlags.bInfiniteMass) {
        com = PhysicalTransformVectorOriginal(GetMatrix(), m_vecCentreOfMass); // 0x59C790
    }

    if (physicalFlags.bDisableMoveForce) {
        point.z = 0.0f;
        force.z = 0.0f;
    }

    const CVector diff{ point.x - com.x, point.y - com.y, point.z - com.z };
    const auto    cross = PhysicalCrossProductOriginal(diff, force); // 0x59C730
    PhysicalAddScaledByRecip(m_vecTurnSpeed, cross, (x87d)1.0 / (x87d)m_fTurnMass);
}

// 0x542B50
void CPhysical::ApplyForce(CVector vecForce, CVector point, bool bUpdateTurnSpeed)
{
#ifdef NOTSA_STATEHASH
    const notsa::rr::Tf183Op op183(this, "force", vecForce, &point); // BOOTLOG183 (log only)
#endif
    PHY31A("p.force", "f,p,upd", vecForce.x, vecForce.y, vecForce.z, point.x, point.y, point.z, bUpdateTurnSpeed ? 1.f : 0.f);
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLogMovRow("applyForce", this, "fx,fy,fz,px,py,pz,upd", { vecForce.x, vecForce.y, vecForce.z, point.x, point.y, point.z, (int)bUpdateTurnSpeed }, true); // BOOTLOG158 (log only)
#endif
    PhysicalApplyForceImpl(*this, vecForce, point, m_vecMoveSpeed, m_vecTurnSpeed, bUpdateTurnSpeed);
}

// 0x542CE0
CVector CPhysical::GetSpeed(CVector point)
{
    CVector com{};
    if (!physicalFlags.bInfiniteMass)
        com = PhysicalTransformVectorOriginal(GetMatrix(), m_vecCentreOfMass); // 0x59C790

    const CVector diff{ point.x - com.x, point.y - com.y, point.z - com.z };
    const CVector turn{ m_vecTurnSpeed.x + m_vecFrictionTurnSpeed.x, m_vecTurnSpeed.y + m_vecFrictionTurnSpeed.y, m_vecTurnSpeed.z + m_vecFrictionTurnSpeed.z };
    const auto    cross = PhysicalCrossProductOriginal(turn, diff); // 0x59C730

    // (cross + moveSpeed) + frictionMoveSpeed; x and y are spilled after the first add, z stays on the x87 stack
    const float x1 = m_vecMoveSpeed.x + cross.x;
    const float y1 = cross.y + m_vecMoveSpeed.y;
    return {
        x1 + m_vecFrictionMoveSpeed.x,
        y1 + m_vecFrictionMoveSpeed.y,
        (float)(((x87d)cross.z + m_vecMoveSpeed.z) + m_vecFrictionMoveSpeed.z)
    };
}

void CPhysical::ApplyMoveSpeed()
{
#ifdef NOTSA_STATEHASH
    const notsa::rr::Ped45Scope ped45("CPhysical::ApplyMoveSpeed", this); // BOOTLOG45 (log only)
    const notsa::rr::Cjvel155Scope cj155("CPhysical::ApplyMoveSpeed", this); // BOOTLOG155 (log only)
#endif
    PHY31("p.ams");
    SH21_Z(this, "ApplyMoveSpeed", 0);
    if (physicalFlags.bDontApplySpeed || physicalFlags.bDisableMoveForce)
        ResetMoveSpeed();
    else {
        // `fld timeStep; fmul speed; fadd pos; fstp pos`: the product is not rounded to float before the add (0x542DE5)
        auto& pos = GetPosition();
        const x87d ts = CTimer::GetTimeStep();
        pos.x = (float)(ts * m_vecMoveSpeed.x + pos.x);
        pos.y = (float)(ts * m_vecMoveSpeed.y + pos.y);
        pos.z = (float)(ts * m_vecMoveSpeed.z + pos.z);
    }
}

// 0x542E20
void CPhysical::ApplyTurnSpeed()
{
#ifdef NOTSA_STATEHASH
    const notsa::rr::Ped45Scope ped45("CPhysical::ApplyTurnSpeed", this); // BOOTLOG45 (log only)
    const notsa::rr::Cjvel155Scope cj155("CPhysical::ApplyTurnSpeed", this); // BOOTLOG45 (log only)
#endif
    PHY31("p.ats");
    SH21_Z(this, "ApplyTurnSpeed", 0);
#ifdef NOTSA_STATEHASH
    const notsa::rr::Obj43Scope obj43("ats", this); // BOOTLOG43 (log only)
#endif
    if (physicalFlags.bDontApplySpeed) {
        ResetTurnSpeed();
    }
    else
    {
        // 0x542E44-0x542EBD: the cross products (0x59C730) keep their products unrounded before the subtraction
        const float ts = CTimer::GetTimeStep();
        const CVector vecTurnSpeedTimeStep{ ts * m_vecTurnSpeed.x, ts * m_vecTurnSpeed.y, ts * m_vecTurnSpeed.z };
        GetRight()   += PhysicalCrossProductOriginal(vecTurnSpeedTimeStep, GetRight());
        GetForward() += PhysicalCrossProductOriginal(vecTurnSpeedTimeStep, GetForward());
        GetUp()      += PhysicalCrossProductOriginal(vecTurnSpeedTimeStep, GetUp());
        if (!physicalFlags.bInfiniteMass && !physicalFlags.bDisableMoveForce) {
            const CVector vecNegativeCentreOfMass{ -m_vecCentreOfMass.x, -m_vecCentreOfMass.y, -m_vecCentreOfMass.z };
            const CVector vecCentreOfMassMultiplied = PhysicalTransformVectorOriginal(GetMatrix(), vecNegativeCentreOfMass); // 0x59C790
            GetPosition() += PhysicalCrossProductOriginal(vecTurnSpeedTimeStep, vecCentreOfMassMultiplied);
        }
    }
}

// 0x542FE0
void CPhysical::ApplyGravity()
{
    PHY31("p.grav");
    if (physicalFlags.bApplyGravity && !physicalFlags.bDisableMoveForce) {
        if (physicalFlags.bInfiniteMass) {
            // timeStep * mass * -0.008f stays on the x87 stack until the float store
            const x87d fMassTimeStep = (x87d)CTimer::GetTimeStep() * m_fMass;
            CVector point = PhysicalTransformVectorOriginal(GetMatrix(), m_vecCentreOfMass); // 0x59C790
            CVector force (0.0f, 0.0f, (float)(fMassTimeStep * -0.008f));
            ApplyForce(force, point, true);
        }
        else if (GetUsesCollision()) {
            m_vecMoveSpeed.z = (float)((x87d)m_vecMoveSpeed.z - (x87d)CTimer::GetTimeStep() * 0.008f); // `fmul 0.008f; fsubr speed.z` (0x54308D)
        }
    }
}

// 0x5430A0
void CPhysical::ApplyFrictionMoveForce(CVector moveForce)
{
    PHY31A("p.fmf", "f", moveForce.x, moveForce.y, moveForce.z);
    if (!physicalFlags.bInfiniteMass && !physicalFlags.bDisableMoveForce)
    {
        if (physicalFlags.bDisableZ)
        {
            moveForce.z = 0.0f;
        }
        PhysicalAddScaledByRecip(m_vecFrictionMoveSpeed, moveForce, (x87d)1.0 / (x87d)m_fMass);
    }
}

// Unused
// 0x543100
void CPhysical::ApplyFrictionTurnForce(CVector force, CVector point) { // NOTE: The header names these `posn, velocity`, but the original uses them as (force, point), see `ApplyFrictionForce`
    if (physicalFlags.bDisableTurnForce) {
        return;
    }

    float   turnMass = m_fTurnMass;
    CVector comTransformed{};
    if (physicalFlags.bInfiniteMass) {
        turnMass = (float)((((x87d)m_vecCentreOfMass.z * m_fMass) * m_vecCentreOfMass.z) * 0.5f + turnMass);
    } else {
        comTransformed = PhysicalTransformVectorOriginal(GetMatrix(), m_vecCentreOfMass); // 0x59C790
    }

    if (physicalFlags.bDisableMoveForce) {
        point.z = 0.0f; // NOTE: Original only zeroes the value on the x87 stack, the argument itself isn't modified
        force.z = 0.0f;
    }

    const CVector diff{
        point.x - comTransformed.x,
        point.y - comTransformed.y,
        point.z - comTransformed.z
    };
    const auto cross = PhysicalCrossProductOriginal(diff, force); // 0x59C730

    const x87d invTurnMass = (x87d)1.0 / (x87d)turnMass; // kept in extended precision for the x component
    m_vecFrictionTurnSpeed.x = (float)(invTurnMass * cross.x + m_vecFrictionTurnSpeed.x);
    const float ty           = (float)(invTurnMass * cross.y);
    const float tz           = (float)(invTurnMass * cross.z);
    m_vecFrictionTurnSpeed.y = ty + m_vecFrictionTurnSpeed.y;
    m_vecFrictionTurnSpeed.z = tz + m_vecFrictionTurnSpeed.z;
}

// 0x543220
void CPhysical::ApplyFrictionForce(CVector vecMoveForce, CVector point)
{
    PHY31A("p.ff", "f,p", vecMoveForce.x, vecMoveForce.y, vecMoveForce.z, point.x, point.y, point.z);
    PhysicalApplyForceImpl(*this, vecMoveForce, point, m_vecFrictionMoveSpeed, m_vecFrictionTurnSpeed, true);
}

// 0x5433B0
void CPhysical::SkipPhysics()
{
    PHY31("p.skip");
    if (!GetIsTypePed() && !GetIsTypeVehicle())
        physicalFlags.bSubmergedInWater = false;

    SetHasHitWall(false);
    SetWasPostponed(false);
    SetIsInSafePosition(false);
    SetHasContacted(false);

    if (GetStatus() != STATUS_SIMPLE)
    {
        physicalFlags.bOnSolidSurface = false;
        m_nNumEntitiesCollided = 0;
        m_nPieceType = 0;
        m_fDamageIntensity = 0.0f;
        CEntity::ClearReference(m_pDamageEntity);
        ResetFrictionTurnSpeed();
        ResetFrictionMoveSpeed();
    }
}

// 0x543490
void CPhysical::AddCollisionRecord(CEntity* collidedEntity)
{
    PHY31B("p.rec", collidedEntity, nullptr); // BOOTLOG99 (log only)
    physicalFlags.bOnSolidSurface = true;
    m_nLastCollisionTime = CTimer::GetTimeInMS();
    if (GetIsTypeVehicle())
    {
        auto* vehicle = AsVehicle();
        if (collidedEntity->GetIsTypeVehicle())
        {
            auto* collidedVehicle = collidedEntity->AsVehicle();
            if (vehicle->m_nAlarmState == 0xFFFF)
                vehicle->m_nAlarmState = 15000;
            if (collidedVehicle->m_nAlarmState == 0xFFFF)
                collidedVehicle->m_nAlarmState = 15000;
        }
    }

    if (physicalFlags.bCanBeCollidedWith)
    {
        for (uint32 i = 0; i < m_nNumEntitiesCollided; i++)
        {
            if (m_apCollidedEntities[i] == collidedEntity)
                return;
        }

        if (m_nNumEntitiesCollided < std::size(m_apCollidedEntities)) {
            m_apCollidedEntities[m_nNumEntitiesCollided] = collidedEntity;
            m_nNumEntitiesCollided++;
        }
    }
}

// 0x543540
bool CPhysical::GetHasCollidedWith(CEntity* entity)
{
    if (!physicalFlags.bCanBeCollidedWith || m_nNumEntitiesCollided <= 0)
        return false;

    for (uint32 i = 0; i < m_nNumEntitiesCollided; i++)
    {
        if (m_apCollidedEntities[i] == entity)
            return true;
    }
    return false;
}

// 0x543580
bool CPhysical::GetHasCollidedWithAnyObject()
{
    if (!physicalFlags.bCanBeCollidedWith || m_nNumEntitiesCollided <= 0)
        return false;

    for (uint32 i = 0; i < m_nNumEntitiesCollided; i++)
    {
        CEntity* pCollidedEntity = m_apCollidedEntities[i];
        if (pCollidedEntity && pCollidedEntity->GetIsTypeObject())
            return true;
    }
    return false;
}

// 0x5435C0
bool CPhysical::ApplyCollision(CEntity* entity, const CColPoint& colPoint, float& damageIntensity) {
    PHY31B("p.col1", entity, "pt,n,depth", colPoint.m_vecPoint.x, colPoint.m_vecPoint.y, colPoint.m_vecPoint.z, colPoint.m_vecNormal.x, colPoint.m_vecNormal.y, colPoint.m_vecNormal.z, colPoint.m_fDepth);
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLogMovPartner("applycol1", this, entity, "px,py,pz,nx,ny,nz,depth", { colPoint.m_vecPoint.x, colPoint.m_vecPoint.y, colPoint.m_vecPoint.z, colPoint.m_vecNormal.x, colPoint.m_vecNormal.y, colPoint.m_vecNormal.z, colPoint.m_fDepth }); // BOOTLOG158 (log only)
#endif
    COL29("col1", this, entity, &colPoint, &damageIntensity);
    if (physicalFlags.bDisableTurnForce) {
        float fSpeedDotProduct = m_vecMoveSpeed.Dot(colPoint.m_vecNormal);
        if (fSpeedDotProduct < 0.0f)
        {
            damageIntensity = -(fSpeedDotProduct * m_fMass);
            CVector vecMoveSpeed = damageIntensity * colPoint.m_vecNormal;
            ApplyMoveForce(vecMoveSpeed.x, vecMoveSpeed.y, vecMoveSpeed.z);

            float fCollisionImpact1 = damageIntensity / m_fMass;
            AudioEngine.ReportCollision(this, entity, colPoint.m_nSurfaceTypeA, colPoint.m_nSurfaceTypeB, colPoint.m_vecPoint, &colPoint.m_vecNormal, fCollisionImpact1, 1.0f, false, false);
            return true;
        }
    } else {
        CVector vecDistanceToPoint = colPoint.m_vecPoint - GetPosition();
        CVector vecSpeed = GetSpeed(vecDistanceToPoint);

        CVector vecMoveDirection = colPoint.m_vecNormal;
        // 0x5436EC..0x54370D: the exe inlines this dot product in the order (n.y*s.y + n.x*s.x) + s.z*n.z (not DotProduct's z, y, x)
        float fSpeedDotProduct = (vecMoveDirection.y * vecSpeed.y + vecMoveDirection.x * vecSpeed.x) + vecSpeed.z * vecMoveDirection.z;
        if (fSpeedDotProduct < 0.0f)
        {
            CVector vecCentreOfMassMultiplied = GetMatrix().TransformVector(m_vecCentreOfMass);
            CVector vecDifference = vecDistanceToPoint - vecCentreOfMassMultiplied;
            CVector vecSpeedCrossProduct = PhysicalCrossProductOriginal(vecDifference, vecMoveDirection); // 0x59C730
            // 0x543776..0x543793: the exe uses the squared magnitude of the CROSS product (r x n), not of the normal
            float fSquaredMagnitude = vecSpeedCrossProduct.SquaredMagnitude();
            float fCollisionMass = 1.0f / (fSquaredMagnitude / m_fTurnMass + 1.0f / m_fMass);

            damageIntensity = -((m_fElasticity + 1.0f) * fCollisionMass * fSpeedDotProduct);

            CVector vecMoveSpeed = vecMoveDirection * damageIntensity;
            if (GetIsTypeVehicle() && vecMoveDirection.z < 0.7f)
            {
                vecMoveSpeed.z *= 0.3f;
            }

            if (!physicalFlags.bDisableCollisionForce)
            {
                bool bUpdateTurnSpeed = !GetIsTypeVehicle() || !CWorld::bNoMoreCollisionTorque;
                ApplyForce(vecMoveSpeed, vecDistanceToPoint, bUpdateTurnSpeed);
            }

            float fCollisionImpact1 = damageIntensity / fCollisionMass;
            AudioEngine.ReportCollision(this, entity, colPoint.m_nSurfaceTypeA, colPoint.m_nSurfaceTypeB, colPoint.m_vecPoint, &colPoint.m_vecNormal, fCollisionImpact1, 1.0f, false, false);
            return true;
        }
    }
    return false;
}

// 0x543890
bool CPhysical::ApplySoftCollision(CEntity* entity, const CColPoint& colPoint, float& outDamageIntensity)
{
    PHY31B("p.soft1", entity, "pt,n,depth", colPoint.m_vecPoint.x, colPoint.m_vecPoint.y, colPoint.m_vecPoint.z, colPoint.m_vecNormal.x, colPoint.m_vecNormal.y, colPoint.m_vecNormal.z, colPoint.m_fDepth);
    COL29("soft1", this, entity, &colPoint, &outDamageIntensity);
    if (physicalFlags.bDisableTurnForce)
    {
        ApplyCollision(entity, colPoint, outDamageIntensity);
    }

    // NOTE: the exe keeps every intermediate on the x87 stack (extended precision) and rounds only where it stores to a float local / the output
    const CVector vecDistanceToPointFromThis = colPoint.m_vecPoint - GetPosition();
    const CVector vecSpeed = GetSpeed(vecDistanceToPointFromThis);

    CVector vecMoveDirection = colPoint.m_vecNormal;

    float fSoftColSpeedMult = SOFTCOL_SPEED_MULT;

    CVehicle* vehicle = this->AsVehicle();
    if (GetIsTypeVehicle() && vehicle->IsSubMonsterTruck())
    {
        // 0x543937..0x543957: (n.y*up.y + n.z*up.z) + n.x*up.x. `fcomp -0.9` sees the unrounded value (returns for ordered < -0.9 only, NaN goes on), the rest the float spill
        const auto& up = GetUp();
        const x87d fForwardsDotExt = ((x87d)vecMoveDirection.y * up.y + (x87d)vecMoveDirection.z * up.z) + (x87d)vecMoveDirection.x * up.x;
        if (fForwardsDotExt < (x87d)-0.9f)
        {
            return false;
        }

        const float fForwardsDotProduct = (float)fForwardsDotExt;
        if (fForwardsDotProduct < 0.0f) // 0x543972 `test ah,5 / jp`: acts only for ordered < 0
        {
            // 0x543980..0x5439B6: the x and y products stay unrounded, the z product is spilled to float
            const x87d fProdX = (x87d)fForwardsDotProduct * up.x;
            const x87d fProdY = (x87d)fForwardsDotProduct * up.y;
            const float fProdZ = (float)((x87d)fForwardsDotProduct * up.z);
            vecMoveDirection.x = (float)((x87d)vecMoveDirection.x - fProdX);
            vecMoveDirection.y = (float)((x87d)vecMoveDirection.y - fProdY);
            vecMoveDirection.z = vecMoveDirection.z - fProdZ;
            vecMoveDirection.Normalise();
        }
        else if (fForwardsDotProduct > 0.5f) // 0x5439C1 `test ah,0x41 / jne`: NaN and <= 0.5 keep the default
        {
            fSoftColSpeedMult = SOFTCOL_SPEED_MULT2;
        }
    }

    // 0x5439D8: (s.y*n.y + s.z*n.z) + s.x*n.x, spilled to float
    const float fSpeedDotProduct = (float)(((x87d)vecSpeed.y * vecMoveDirection.y + (x87d)vecSpeed.z * vecMoveDirection.z) + (x87d)vecSpeed.x * vecMoveDirection.x);
    CVector vecCentreOfMassMultiplied = PhysicalTransformVectorOriginal(GetMatrix(), m_vecCentreOfMass); // 0x59C790

    if (physicalFlags.bInfiniteMass)
    {
        vecCentreOfMassMultiplied = CVector(0.0f, 0.0f, 0.0f);
    }

    CVector vecDifference = vecDistanceToPointFromThis - vecCentreOfMassMultiplied;
    CVector vecSpeedCrossProduct = PhysicalCrossProductOriginal(vecDifference, vecMoveDirection); // 0x59C730
    // 0x543A85..0x543AA1: squared magnitude of the CROSS product (r x n), not of the normal: (x*x + y*y) + z*z, unrounded
    const x87d fSquaredMagnitude = ((x87d)vecSpeedCrossProduct.x * vecSpeedCrossProduct.x + (x87d)vecSpeedCrossProduct.y * vecSpeedCrossProduct.y) + (x87d)vecSpeedCrossProduct.z * vecSpeedCrossProduct.z;
    // 0x543AA1..0x543ABB: 1 / (sq / turnMass + 1 / mass) unrounded, spilled to float
    const float fCollisionMass = (float)((x87d)1.0 / (fSquaredMagnitude / (x87d)m_fTurnMass + (x87d)1.0 / (x87d)m_fMass));

    const float fDepthMin   = SOFTCOL_DEPTH_MIN;
    const float fDepthMult  = SOFTCOL_DEPTH_MULT;
    const float fCarlineMul = SOFTCOL_CARLINE_SPEED_MULT;
    const float fTimeStep   = CTimer::GetTimeStep();

    if (!GetIsTypeVehicle() || vehicle->m_nVehicleSubType // todo: m_nVehicleSubType
        || colPoint.m_nPieceTypeA < 13u || colPoint.m_nPieceTypeA > 16u)
    {
        // 0x543C18: `fld MIN / fcomp depth / test ah,5 / jp`: MIN is used only for MIN < depth (ordered), a NaN depth is used as is
        const float fDepth = fDepthMin < colPoint.m_fDepth ? fDepthMin : colPoint.m_fDepth;

        const x87d fDamageExt = ((((x87d)fDepth * fTimeStep) * fDepthMult) * fCollisionMass) * 0.008f;
        outDamageIntensity = (float)fDamageExt;
        if (!(fSpeedDotProduct < 0.0f)) // 0x543C4F `test ah,5 / jp`: >= 0 and NaN
        {
            outDamageIntensity = 0.0f;
            return false;
        }
        outDamageIntensity = (float)(fDamageExt - ((x87d)fCollisionMass * fSpeedDotProduct) * fSoftColSpeedMult);
    }
    else
    {
        const x87d fDamageExt = ((((x87d)colPoint.m_fDepth * fTimeStep) * fDepthMult) * fCollisionMass) * 0.008f;
        outDamageIntensity = (float)fDamageExt;
        if (fSpeedDotProduct < 0.0f)
        {
            outDamageIntensity = (float)(fDamageExt - ((x87d)fCarlineMul * fCollisionMass) * fSpeedDotProduct);
        }

        // 0x543B2F..0x543B83: (n.y*r.y + n.z*r.z) + n.x*r.x times 0.9 stays unrounded, the y and z products are spilled to float
        const auto& right = GetRight();
        const x87d fRightDotExt = (((x87d)vecMoveDirection.y * right.y + (x87d)vecMoveDirection.z * right.z) + (x87d)vecMoveDirection.x * right.x) * 0.9f;
        const x87d fRightProdX = fRightDotExt * right.x;
        const float fRightProdY = (float)(fRightDotExt * right.y);
        const float fRightProdZ = (float)(fRightDotExt * right.z);
        vecMoveDirection.x = (float)((x87d)vecMoveDirection.x - fRightProdX);
        vecMoveDirection.y = vecMoveDirection.y - fRightProdY;
        vecMoveDirection.z = vecMoveDirection.z - fRightProdZ;
    }

    if (outDamageIntensity == 0.0f) // 0x543B94 `test ah,0x44 / jnp`: only an ordered == 0 returns, NaN goes on
    {
        return false;
    }

    ApplyForce(vecMoveDirection * outDamageIntensity, vecDistanceToPointFromThis, true);
    if (outDamageIntensity < 0.0f)
    {
        outDamageIntensity *= -1.0f;
    }
    return true;
}

// 0x543C90
bool CPhysical::ApplySpringCollision(float fSuspensionForceLevel, CVector& direction, CVector& collisionPoint, float fSpringLength, float fSuspensionBias, float& fSpringForceDampingLimit) {
    PHY31A("p.spr", "lvl,dir,pt,len,bias,lim", fSuspensionForceLevel, direction.x, direction.y, direction.z, collisionPoint.x, collisionPoint.y, collisionPoint.z, fSpringLength, fSuspensionBias, fSpringForceDampingLimit);
    const x87d fSpringStress = (x87d)1.0 - (x87d)fSpringLength; // x87 stack, unrounded
    if (fSpringStress <= 0.0)
        return true;

    // `ts < 3 ? ts : 3` (NaN -> 3)
    const float fTimeStep = CTimer::GetTimeStep() < 3.0f ? CTimer::GetTimeStep() : 3.0f;

    // ((((stress * mass) * level) * 0.016f) * timeStep) * bias; the float store is a copy, the force uses the unrounded value
    const x87d limit = ((((fSpringStress * m_fMass) * fSuspensionForceLevel) * 0.016f) * fTimeStep) * fSuspensionBias;
    fSpringForceDampingLimit = (float)limit;
    const x87d neg = -limit;
    ApplyForce(CVector{ (float)(neg * direction.x), (float)(neg * direction.y), (float)(neg * direction.z) }, collisionPoint, true);
    return true;
}

// 0x543D60
bool CPhysical::ApplySpringCollisionAlt(float fSuspensionForceLevel, CVector& direction, CVector& collisionPoint, float fSpringLength, float fSuspensionBias, CVector& normal, float& fSpringForceDampingLimit) {
    PHY31A("p.spralt", "lvl,dir,pt,len,bias,n,lim", fSuspensionForceLevel, direction.x, direction.y, direction.z, collisionPoint.x, collisionPoint.y, collisionPoint.z, fSpringLength, fSuspensionBias, normal.x, normal.y, normal.z, fSpringForceDampingLimit);
    const x87d fSpringStress = (x87d)1.0 - (x87d)fSpringLength;
    if (fSpringStress <= 0.0)
        return true;

    // dot product accumulates (y + z) + x in extended precision
    if (((x87d)direction.y * normal.y + (x87d)direction.z * normal.z) + (x87d)direction.x * normal.x > 0.0)
        normal *= -1.0f;

    const float fTimeStep = CTimer::GetTimeStep() < 3.0f ? CTimer::GetTimeStep() : 3.0f;

    // stress * (timeStep * mass) * level * bias * 0.016f, then `* 0.75f` from the unrounded value
    x87d limit = ((fSpringStress * ((x87d)fTimeStep * m_fMass)) * fSuspensionForceLevel * fSuspensionBias) * 0.016f;
    if (physicalFlags.bMakeMassTwiceAsBig)
        limit *= 0.75f;
    fSpringForceDampingLimit = (float)limit;

    const float l = fSpringForceDampingLimit; // reloaded from memory
    ApplyForce(CVector{ (float)((x87d)l * normal.x), (float)((x87d)l * normal.y), (float)((x87d)l * normal.z) }, collisionPoint, true);
    return true;
}

// 0x543E90
bool CPhysical::ApplySpringDampening(float fDampingForce, float fSpringForceDampingLimit, CVector& direction, CVector& collisionPoint, CVector& collisionPos) {
    PHY31A("p.damp", "damp,lim,dir,pt,pos", fDampingForce, fSpringForceDampingLimit, direction.x, direction.y, direction.z, collisionPoint.x, collisionPoint.y, collisionPoint.z, collisionPos.x, collisionPos.y, collisionPos.z);
    // dot products accumulate (y + z) + x in extended precision, then are spilled to float
    const float fCollisionPosDotProduct = (float)(((x87d)collisionPos.y * direction.y + (x87d)collisionPos.z * direction.z) + (x87d)direction.x * collisionPos.x);
    const CVector vecCollisionPointSpeed = GetSpeed(collisionPoint);
    const float fCollisionPointSpeedDotProduct = (float)(((x87d)vecCollisionPointSpeed.y * direction.y + (x87d)vecCollisionPointSpeed.z * direction.z) + (x87d)direction.x * vecCollisionPointSpeed.x);

    // `ts < 3 ? ts : 3` (NaN -> 3)
    const float fTimeStep = CTimer::GetTimeStep() < 3.0f ? CTimer::GetTimeStep() : 3.0f;

    x87d fDampingForceTimeStep = (x87d)fTimeStep * fDampingForce;
    if (physicalFlags.bMakeMassTwiceAsBig)
        fDampingForceTimeStep += fDampingForceTimeStep;

    // clamp to +-DAMPING_LIMIT_IN_FRAME (0x8CD7A0 = 0.25f), NaN passes through
    if (fDampingForceTimeStep > (double)DAMPING_LIMIT_IN_FRAME)
        fDampingForceTimeStep = DAMPING_LIMIT_IN_FRAME;
    else if (fDampingForceTimeStep < -(double)DAMPING_LIMIT_IN_FRAME)
        fDampingForceTimeStep = -DAMPING_LIMIT_IN_FRAME;

    const x87d dampingSpeedExt = -(fDampingForceTimeStep * fCollisionPosDotProduct);
    float fDampingSpeed = (float)dampingSpeedExt; // [0x40]; the sign test uses the unrounded value, the sum the spilled one
    if (dampingSpeedExt > 0.0 && (x87d)fDampingSpeed + fCollisionPointSpeedDotProduct > 0.0) {
        fDampingSpeed = (fCollisionPointSpeedDotProduct < 0.0f) ? -fCollisionPointSpeedDotProduct : 0.0f;
    }
    else if (fDampingSpeed < 0.0f && (x87d)fDampingSpeed + fCollisionPointSpeedDotProduct < 0.0) {
        fDampingSpeed = (fCollisionPointSpeedDotProduct > 0.0f) ? -fCollisionPointSpeedDotProduct : 0.0f;
    }

    const CVector center   = PhysicalTransformVectorOriginal(GetMatrix(), m_vecCentreOfMass); // 0x59C790
    const CVector distance = { collisionPoint.x - center.x, collisionPoint.y - center.y, collisionPoint.z - center.z };
    const auto    cross    = PhysicalCrossProductOriginal(distance, direction); // 0x59C730
    // inlined GetMass(distance, direction): 1 / (|cross|^2 / turnMass + 1 / mass), unrounded
    const x87d  sqMag    = ((x87d)cross.x * cross.x + (x87d)cross.y * cross.y) + (x87d)cross.z * cross.z;
    const x87d  massAt   = (x87d)1.0 / (sqMag / (x87d)m_fTurnMass + (x87d)1.0 / (x87d)m_fMass);
    x87d fSpringForceDamping = massAt * fDampingSpeed;

    const float limit = (float)((x87d)fabsf(fSpringForceDampingLimit) * DAMPING_LIMIT_OF_SPRING_FORCE); // spilled
    if (fSpringForceDamping > limit)
        fSpringForceDamping = limit;
    ApplyForce(CVector{ (float)(fSpringForceDamping * direction.x), (float)(fSpringForceDamping * direction.y), (float)(fSpringForceDamping * direction.z) }, collisionPoint, true);
    return true;
}

// Unused
bool CPhysical::ApplySpringDampeningOld(float dampingForce, float arg1 /*unused*/, CVector& direction, CVector& collisionPoint, CVector& collisionPos) {
    PHY31A("p.dampold", "damp,arg1,dir,pt,pos", dampingForce, arg1, direction.x, direction.y, direction.z, collisionPoint.x, collisionPoint.y, collisionPoint.z, collisionPos.x, collisionPos.y, collisionPos.z);
    // Spilled to a float in the original
    const float collisionPosDotDir = (float)(((x87d)collisionPos.y * direction.y + (x87d)collisionPos.z * direction.z) + (x87d)direction.x * collisionPos.x);

    const auto speed = GetSpeed(collisionPoint); // 0x542CE0
    const x87d speedDotDir = ((x87d)speed.y * direction.y + (x87d)speed.z * direction.z) + (x87d)speed.x * direction.x;
    const float  speedDotDirF = (float)speedDotDir; // Spilled to a float, but the unrounded value is used right below
    const x87d avgDot = (speedDotDir + collisionPosDotDir) * 0.5f;

    const float timeStep = CTimer::ms_fTimeStep < 3.0f ? CTimer::ms_fTimeStep : 3.0f;

    x87d force = avgDot * ((x87d)timeStep * m_fMass) * dampingForce * -0.53f; // -0.53f: 0x863C04
    if (physicalFlags.bMakeMassTwiceAsBig) {
        force += force;
    }

    // Limit
    x87d limit = (x87d)m_fTurnMass / ((((collisionPoint.x * (x87d)collisionPoint.x + (x87d)collisionPoint.y * collisionPoint.y) + (x87d)collisionPoint.z * collisionPoint.z) + 1.0f) * m_fMass * (x87d)2.0);
    if (limit > 1.0) {
        limit = (x87d)1.0;
    }

    x87d ratio = force / ((x87d)speedDotDirF * m_fMass);
    if (ratio < 0.0) {
        ratio = -ratio;
    }
    if (ratio > limit) { // Skipped on NaN (FCOM + `test ah, 0x41; jnz`)
        force = force * (limit / ratio);
    }

    ApplyForce(
        CVector{
            (float)(force * direction.x),
            (float)(force * direction.y),
            (float)(force * direction.z)
        },
        collisionPoint,
        true
    );
    return true;
}

// 0x544280
void CPhysical::RemoveRefsToEntity(CEntity* entity)
{
    // 0x544280: the exe walks from slot 0 with a 16-bit index (`cmp si, ax` / `movsx eax, dx`), the count byte is re-read every step; a hit shifts the tail down and re-tests the same slot
    int16 collidedEntityIndex = 0;
    while (collidedEntityIndex < static_cast<int>(m_nNumEntitiesCollided)) {
        if (m_apCollidedEntities[collidedEntityIndex] == entity) {
            for (int16 i = collidedEntityIndex; i < static_cast<int>(m_nNumEntitiesCollided) - 1; ++i) {
                m_apCollidedEntities[i] = m_apCollidedEntities[i + 1];
            }
            m_nNumEntitiesCollided--;
        }
        else {
            collidedEntityIndex++;
        }
    }
}

// 0x5442F0
void CPhysical::DettachEntityFromEntity(float x, float y, float z, bool bApplyTurnForce)
{
    CMatrix vecDetachOffsetMatrix{};
    if (GetIsTypeVehicle() && m_pAttachedTo && m_pAttachedTo->GetIsTypeVehicle()) {
        CColModel* colModel = CEntity::GetColModel();
        CCollisionData* colData = colModel->m_pColData;
        if (colData) {
            uint8 nNumLines = colData->m_nNumLines;
            colData->m_nNumLines = 0;
            CColModel* attachedToColModel = m_pAttachedTo->GetColModel();
            CMatrix& attachedToMatrix = m_pAttachedTo->GetMatrix();
            if (CCollision::ProcessColModels(*m_matrix, *colModel, attachedToMatrix, *attachedToColModel, CWorld::m_aTempColPts, nullptr, nullptr, false))
                m_pEntityIgnoredCollision = m_pAttachedTo;
            else if (m_pEntityIgnoredCollision == m_pAttachedTo)
                m_pEntityIgnoredCollision = nullptr;
            colData->m_nNumLines = nNumLines;
        }
        else if (m_pEntityIgnoredCollision == m_pAttachedTo) {
            m_pEntityIgnoredCollision = nullptr;
        }
    }
    else {
        m_pEntityIgnoredCollision = m_pAttachedTo;
    }

    vecDetachOffsetMatrix.ResetOrientation();
    vecDetachOffsetMatrix.RotateZ(y);
    vecDetachOffsetMatrix.RotateX(x);

    // 0x544423: the exe copies the attached-to matrix and multiplies it BY the detach offset (attached *= offset), not the other way round
    CMatrix vecAttachedMatrix = m_pAttachedTo->GetMatrix();
    vecAttachedMatrix *= vecDetachOffsetMatrix;
    CVector vecForce = vecAttachedMatrix.GetForward() * z;
    CWorld::Remove(this);
    SetIsStatic(false);
    physicalFlags.bAttachedToEntity = false;
    CWorld::Add(this);
    if (physicalFlags.bDisableCollisionForce) {
        CObjectData* pThisObjectInfo = AsObject()->m_pObjectInfo;
        if (!GetIsTypeObject() || pThisObjectInfo->m_fMass >= 99998.0f)
        {
            physicalFlags.bCollidable = true;
            ResetTurnSpeed();
            ResetMoveSpeed();
            bApplyTurnForce = false;
        }
        else
        {
            physicalFlags.bDisableCollisionForce = false;
            m_fMass = pThisObjectInfo->m_fMass;
            m_fTurnMass = pThisObjectInfo->m_fTurnMass;
        }
    }

    if (!physicalFlags.bDisableCollisionForce) {
        if (m_pAttachedTo->GetIsTypePhysical()) {
            m_vecMoveSpeed = m_pAttachedTo->m_vecMoveSpeed;
            m_vecMoveSpeed += vecForce;
        }
    }

    if (bApplyTurnForce)
        ApplyTurnForce(vecForce, vecForce * 0.5f);

    m_pAttachedTo = nullptr;
    m_qAttachedEntityRotation = CQuaternion(0.0f, 0.0f, 0.0f, 0.0f);
    m_vecAttachOffset = CVector(0.0f, 0.0f, 0.0f);
}

// 0x5446A0
void CPhysical::DettachAutoAttachedEntity()
{
    SetIsStatic(false);
    physicalFlags.bAttachedToEntity = false;
    m_nFakePhysics = 0;
    if (!physicalFlags.bDisableCollisionForce) {
        if (m_pAttachedTo->GetIsTypeVehicle()) {
            m_vecMoveSpeed = m_pAttachedTo->m_vecMoveSpeed;
            m_vecTurnSpeed = m_pAttachedTo->m_vecTurnSpeed;
        }
    }
    else
    {
        physicalFlags.bCollidable = true;
        ResetTurnSpeed();
        ResetMoveSpeed();
    }
    m_vecAttachOffset = CVector(0.0f, 0.0f, 0.0f);
    m_pEntityIgnoredCollision = nullptr;
    m_pAttachedTo = nullptr;
    m_qAttachedEntityRotation = CQuaternion(0.0f, 0.0f, 0.0f, 0.0f);
    if (GetIsTypeObject()) {
        m_fElasticity = AsObject()->m_pObjectInfo->m_fElasticity;
    }
}

// 0x5447B0
float CPhysical::GetLightingFromCol(bool bInteriorLighting)
{
    float fAmbientRedBlue = CTimeCycle::GetAmbientRed_BeforeBrightness() + CTimeCycle::GetAmbientBlue_BeforeBrightness();
    float fLighting = (CTimeCycle::GetAmbientGreen_BeforeBrightness() + fAmbientRedBlue) * std::bit_cast<float>(0x3EAAAA9Fu) /* 0x863C10: the exe's 1/3 here is 0.333333f rounded to 0x3EAAAA9F */ + m_fContactSurfaceBrightness;
    if (!bInteriorLighting) {
        // 0x5447EE..0x54483A: lighting * ((RGB1 / 765 * frac) + (1 - frac)) + (RGB2 / 765 * frac): the second term is ADDED to the product (the port multiplied by the sum of both)
        const float scale1 = (CTimeCycle::SumOfCurrentRGB1() * ExeRecip(765.0f) * TEST_ADD_AMBIENT_LIGHT_FRAC) + (1.0f - TEST_ADD_AMBIENT_LIGHT_FRAC);
        fLighting = fLighting * scale1 + CTimeCycle::SumOfCurrentRGB2() * ExeRecip(765.0f) * TEST_ADD_AMBIENT_LIGHT_FRAC;
    }
    return fLighting;
}

// 0x544850
float CPhysical::GetLightingTotal()
{
    bool bInteriorLighting = false;
    if (GetAreaCode())
        bInteriorLighting = true;

    if (GetIsTypePed()) {
        CPed* ped = AsPed();
        if (ped->GetPlayerData() && (CGame::currArea || ped->GetPlayerData()->m_bForceInteriorLighting))
            bInteriorLighting = true;
    }
    return GetLightingFromCol(bInteriorLighting) + m_fDynamicLighting;
}

// 0x5448B0
bool CPhysical::CanPhysicalBeDamaged(eWeaponType weapon, bool* bDamagedDueToFireOrExplosionOrBullet)
{
    if (bDamagedDueToFireOrExplosionOrBullet)
        *bDamagedDueToFireOrExplosionOrBullet = false;

    switch (weapon)
    {
    case WEAPON_UNARMED:
    case WEAPON_BRASSKNUCKLE:
    case WEAPON_GOLFCLUB:
    case WEAPON_NIGHTSTICK:
    case WEAPON_KNIFE:
    case WEAPON_BASEBALLBAT:
    case WEAPON_SHOVEL:
    case WEAPON_POOL_CUE:
    case WEAPON_KATANA:
    case WEAPON_CHAINSAW:
    case WEAPON_DILDO1:
    case WEAPON_DILDO2:
    case WEAPON_VIBE1:
    case WEAPON_VIBE2:
    case WEAPON_FLOWERS:
    case WEAPON_CANE:
        if (!physicalFlags.bMeleeProof)
            return true;
        return false;
    case WEAPON_GRENADE:
    case WEAPON_ROCKET:
    case WEAPON_ROCKET_HS:
    case WEAPON_FREEFALL_BOMB:
    case WEAPON_RLAUNCHER:
    case WEAPON_RLAUNCHER_HS:
    case WEAPON_REMOTE_SATCHEL_CHARGE:
    case WEAPON_DETONATOR:
    case WEAPON_ARMOUR | WEAPON_NIGHTSTICK:
        if (!physicalFlags.bExplosionProof)
            break;
        return false;
    case WEAPON_TEARGAS:
    case WEAPON_SPRAYCAN:
    case WEAPON_EXTINGUISHER:
    case WEAPON_CAMERA:
    case WEAPON_NIGHTVISION:
    case WEAPON_INFRARED:
    case WEAPON_PARACHUTE:
    case WEAPON_LAST_WEAPON:
    case WEAPON_ARMOUR:
    case WEAPON_ARMOUR | WEAPON_BASEBALLBAT:
        return true;
    case WEAPON_MOLOTOV: // 0x544913: explosion proof OR fire proof
        if (!physicalFlags.bExplosionProof && !physicalFlags.bFireProof)
            break;
        return false;
    case WEAPON_PISTOL:
    case WEAPON_PISTOL_SILENCED:
    case WEAPON_DESERT_EAGLE:
    case WEAPON_SHOTGUN:
    case WEAPON_SAWNOFF_SHOTGUN:
    case WEAPON_SPAS12_SHOTGUN:
    case WEAPON_MICRO_UZI:
    case WEAPON_MP5:
    case WEAPON_AK47:
    case WEAPON_M4:
    case WEAPON_TEC9:
    case WEAPON_COUNTRYRIFLE:
    case WEAPON_SNIPERRIFLE:
    case WEAPON_MINIGUN:
    case WEAPON_ARMOUR | WEAPON_KNIFE:
        if (physicalFlags.bBulletProof)
            return false;
        break;
    case WEAPON_FLAMETHROWER:
        if (!physicalFlags.bFireProof)
            return true;
        return false;
    case WEAPON_ARMOUR | WEAPON_BRASSKNUCKLE:
    case WEAPON_ARMOUR | WEAPON_GOLFCLUB:
    case WEAPON_ARMOUR | WEAPON_SHOVEL:
        if (physicalFlags.bCollisionProof)
            return false;
        return true;
    default: // the exe's jump table (0x544954) sends every weapon above 0x36 (unsigned compare) to `return true` without touching the flag
        return true;
    }

    if (!bDamagedDueToFireOrExplosionOrBullet)
        return true;
    *bDamagedDueToFireOrExplosionOrBullet = true;
    return true;
}

// 0x544C40
void CPhysical::ApplyAirResistance()
{
    PHY31("p.air");
    // `!(airResistance > 0.1f)` (fcomp / `jne`: NaN goes to the speed-dependent branch)
    if (!(m_fAirResistance > 0.1f) || GetIsTypeVehicle())
    {
        // |moveSpeed| in extended precision ((x*x + y*y) + z*z), spilled after `* airResistance`
        float fSpeedMagnitude = (float)(std::sqrt(((x87d)m_vecMoveSpeed.x * m_vecMoveSpeed.x + (x87d)m_vecMoveSpeed.y * m_vecMoveSpeed.y) + (x87d)m_vecMoveSpeed.z * m_vecMoveSpeed.z) * m_fAirResistance);
        if (CCullZones::DoExtraAirResistanceForPlayer())
        {
            if (GetIsTypeVehicle())
            {
                CVehicle* vehicle = this->AsVehicle();
                if (vehicle->m_nVehicleSubType == VEHICLE_TYPE_AUTOMOBILE || vehicle->IsSubBike()) // 0x544CE1: exe tests the SUB type (+0x594) == 0 or 9; IsAutomobile() tests +0x590, which is also 0 for monster trucks / quads
                    fSpeedMagnitude = CVehicle::m_fAirResistanceMult * fSpeedMagnitude;
            }
        }

        // pow() (the exe's _CIpow, 0x822130) returns its result on the x87 stack: each component is rounded once
        const x87d p = x87::pow((x87d)1.0 - (x87d)fSpeedMagnitude, (double)CTimer::GetTimeStep());
        m_vecMoveSpeed.x = (float)(m_vecMoveSpeed.x * p);
        m_vecMoveSpeed.y = (float)(m_vecMoveSpeed.y * p);
        m_vecMoveSpeed.z = (float)(m_vecMoveSpeed.z * p);
        m_vecTurnSpeed *= 0.99f;
    }
    else
    {
        const double p = x87::pow((double)m_fAirResistance, (double)CTimer::GetTimeStep());
        m_vecMoveSpeed.x = (float)(X87R(m_vecMoveSpeed.x * p));
        m_vecMoveSpeed.y = (float)(X87R(m_vecMoveSpeed.y * p));
        m_vecMoveSpeed.z = (float)(X87R(m_vecMoveSpeed.z * p));
        m_vecTurnSpeed.x = (float)(X87R(m_vecTurnSpeed.x * p));
        m_vecTurnSpeed.y = (float)(X87R(m_vecTurnSpeed.y * p));
        m_vecTurnSpeed.z = (float)(X87R(m_vecTurnSpeed.z * p));
    }
}

// 0x544D50
bool CPhysical::ApplyCollisionAlt(CPhysical* entity, CColPoint& colPoint, float& damageIntensity, CVector& outVecMoveSpeed, CVector& outVecTurnSpeed)
{
    PHY31B("p.alt", entity, "pt,n,depth", colPoint.m_vecPoint.x, colPoint.m_vecPoint.y, colPoint.m_vecPoint.z, colPoint.m_vecNormal.x, colPoint.m_vecNormal.y, colPoint.m_vecNormal.z, colPoint.m_fDepth);
    COL29("alt", this, entity, &colPoint, &damageIntensity, nullptr, &outVecMoveSpeed, &outVecTurnSpeed);
    if (m_pAttachedTo)
    {
        if (m_pAttachedTo->GetIsTypePhysical()
            && !m_pAttachedTo->GetIsTypePed())
        {
            float fDamageIntensity = 0.0f;
            m_pAttachedTo->ApplySoftCollision(entity, colPoint, fDamageIntensity);
        }
    }

    if (physicalFlags.bDisableTurnForce)
    {
        float fSpeedDotProduct = DotProduct(&m_vecMoveSpeed, &colPoint.m_vecNormal);
#ifdef NOTSA_STATEHASH
        // BOOTLOG121 NOTSA_BOOTLOG_PHYS (log only, pure reads): ApplyCollisionAlt bDisableTurnForce branch, per call (seq = call index in the frame)
        notsa::rr::BootLog121Row(notsa::rr::BL121_PHYS, "alt.dtf", this, "otherType,otherModel,ptx,pty,ptz,nx,ny,nz,depth,mvx,mvy,mvz,dot,mass", { entity ? (int)entity->GetType() : -1, entity ? (int)entity->m_nModelIndex : -1,
            colPoint.m_vecPoint.x, colPoint.m_vecPoint.y, colPoint.m_vecPoint.z, colPoint.m_vecNormal.x, colPoint.m_vecNormal.y, colPoint.m_vecNormal.z, colPoint.m_fDepth, m_vecMoveSpeed.x, m_vecMoveSpeed.y, m_vecMoveSpeed.z, fSpeedDotProduct, m_fMass });
#endif
        if (fSpeedDotProduct < 0.0f)
        {
            damageIntensity = -(fSpeedDotProduct * m_fMass);
            ApplyMoveForce(colPoint.m_vecNormal * damageIntensity);
#ifdef NOTSA_STATEHASH
            notsa::rr::BootLog121Row(notsa::rr::BL121_PHYS, "alt.force", this, "force,mvx,mvy,mvz", { damageIntensity, m_vecMoveSpeed.x, m_vecMoveSpeed.y, m_vecMoveSpeed.z });
#endif

            float fCollisionImpact1 = damageIntensity / m_fMass;
            AudioEngine.ReportCollision(
                this,
                entity,
                colPoint.m_nSurfaceTypeA,
                colPoint.m_nSurfaceTypeB,
                colPoint.m_vecPoint,
                &colPoint.m_vecNormal,
                fCollisionImpact1,
                1.0f,
                false,
                false
            );
            return true;
        }
        return false;
    }

    auto* vehicle = AsVehicle();
    CVector vecDistanceToPointFromThis = colPoint.m_vecPoint - GetPosition();
    CVector vecSpeed = GetSpeed(vecDistanceToPointFromThis);

    if (physicalFlags.bAddMovingCollisionSpeed && GetIsTypeVehicle() && colPoint.m_nSurfaceTypeA == SURFACE_CAR_MOVINGCOMPONENT)
        vecSpeed += vehicle->AddMovingCollisionSpeed(vecDistanceToPointFromThis);

    CVector vecMoveDirection = colPoint.m_vecNormal;
    // 0x544EF9..0x544F2A: (n.x*s.x + n.z*s.z) + n.y*s.y (the 1st block above, 0x544DA5, is z,y,x = DotProduct)
    float fSpeedDotProduct = (float)(((x87d)vecMoveDirection.x * vecSpeed.x + (x87d)vecMoveDirection.z * vecSpeed.z) + (x87d)vecMoveDirection.y * vecSpeed.y);
    // 0x544F2A..0x544F39: fcomp 0 / test ah,5 / jp -> return false: the collision goes on only for an ordered dot < 0 (a NaN dot leaves, `>= 0` let it through)
    if (!(fSpeedDotProduct < 0.0f))
    {
        return false;
    }

    CVector vecCentreOfMassMultiplied = GetMatrix().TransformVector(m_vecCentreOfMass);
    if (physicalFlags.bInfiniteMass)
    {
        vecCentreOfMassMultiplied = CVector(0.0f, 0.0f, 0.0f);
    }

    CVector vecDifference = vecDistanceToPointFromThis - vecCentreOfMassMultiplied;
    CVector vecCrossProduct = CrossProduct(vecDifference, vecMoveDirection);
    float fSquaredMagnitude = vecCrossProduct.SquaredMagnitude();
    float fCollisionMass = 1.0f / (fSquaredMagnitude / m_fTurnMass + 1.0f / m_fMass);

    uint16 entityAltCol = ALT_ENITY_COL_DEFAULT;
    float fMoveSpeedLimit = CTimer::GetTimeStep() * 0.008f;
    if (GetIsTypeObject())
    {
        entityAltCol = ALT_ENITY_COL_OBJECT;
        fMoveSpeedLimit *= 1.3f;
    }
    else
    {
        if (GetIsTypeVehicle() && !physicalFlags.bSubmergedInWater) {
            float fMoveSpeedLimitMultiplier = 0.0f;
            if (!vehicle->IsBike() || (GetStatus() != STATUS_ABANDONED) && GetStatus() != STATUS_WRECKED)
            {
                if (vehicle->IsBoat())
                {
                    fMoveSpeedLimitMultiplier = 1.5f;
                    entityAltCol = ALT_ENITY_COL_BOAT;
                }
                else
                {
                    if (GetUp().z < -0.3f)
                    {
                        fMoveSpeedLimitMultiplier = 1.4f;
                        entityAltCol = ALT_ENITY_COL_VEHICLE;
                    }
                }
            }
            else
            {
                fMoveSpeedLimitMultiplier = 1.7f;
                entityAltCol = ALT_ENITY_COL_BIKE_WRECKED;
            }
            fMoveSpeedLimit *= fMoveSpeedLimitMultiplier;
        }
    }

    // todo: switch case should be used
    // 0x5450A1
    float fCollisionImpact2 = 1.0f;
    bool bUseElasticity = false;
    if (entityAltCol == ALT_ENITY_COL_OBJECT)
    {
        if (!GetHasContacted()
            && fabs(m_vecMoveSpeed.x) < fMoveSpeedLimit
            && fabs(m_vecMoveSpeed.y) < fMoveSpeedLimit
            && fMoveSpeedLimit + fMoveSpeedLimit > fabs(m_vecMoveSpeed.z))
        {
            fCollisionImpact2 = 0.0f;
            damageIntensity = -0.98f * fCollisionMass * fSpeedDotProduct;
        }
        bUseElasticity = true;
    }
    else
    {
        if (entityAltCol != ALT_ENITY_COL_BIKE_WRECKED)
        {
            if (entityAltCol == ALT_ENITY_COL_VEHICLE)
            {
                if (fabs(m_vecMoveSpeed.x) < fMoveSpeedLimit
                    && fabs(m_vecMoveSpeed.y) < fMoveSpeedLimit
                    && fMoveSpeedLimit + fMoveSpeedLimit > fabs(m_vecMoveSpeed.z))
                {
                    fCollisionImpact2 = 0.0f;
                    damageIntensity = -0.95f * fCollisionMass * fSpeedDotProduct;
                }
                else
                {
                    bUseElasticity = true;
                }
            }
            else if (entityAltCol == ALT_ENITY_COL_BOAT
                && fabs(m_vecMoveSpeed.x) < fMoveSpeedLimit
                && fabs(m_vecMoveSpeed.y) < fMoveSpeedLimit
                && fMoveSpeedLimit + fMoveSpeedLimit > fabs(m_vecMoveSpeed.z))
            {
                fCollisionImpact2 = 0.0f;
                damageIntensity = -0.95f * fCollisionMass * fSpeedDotProduct;
            }
            else
            {
                bUseElasticity = true;
            }
        }
        else
        {
            // 0x54515D..0x54519E: the resting arm needs ordered |x| < L (test ah,5 / jp), |y| < L (jp) and 2L > |z| (fcompp / test ah,0x41 / jne), anything else (NaN too) takes the elasticity arm
            if (!(fabs(m_vecMoveSpeed.x) < fMoveSpeedLimit)
                || !(fabs(m_vecMoveSpeed.y) < fMoveSpeedLimit)
                || !(fMoveSpeedLimit + fMoveSpeedLimit > fabs(m_vecMoveSpeed.z)))
            {
                bUseElasticity = true;
            }
            else
            {
                fCollisionImpact2 = 0.0f;
                damageIntensity = -0.95f * fCollisionMass * fSpeedDotProduct;
            }
        }
    }

    if (bUseElasticity)
    {
        float fElasticity = m_fElasticity + m_fElasticity;
        if (!GetIsTypeVehicle() || !vehicle->IsBoat()
            || colPoint.m_nSurfaceTypeB != SURFACE_WOOD_SOLID && !(vecMoveDirection.z < 0.5f)) // 0x54513B..0x54514A: fcomp 0.5 / test ah,5 / jp -> plain elasticity for normal.z >= 0.5 or NaN; the doubling needs an ordered < 0.5
        {
            fElasticity = m_fElasticity;
        }

        damageIntensity = -((fElasticity + 1.0f) * fCollisionMass * fSpeedDotProduct);
    }

    CVector vecMoveSpeed = vecMoveDirection * damageIntensity;

    if (physicalFlags.bDisableZ || physicalFlags.bInfiniteMass || physicalFlags.bDisableMoveForce)
    {
        ApplyForce(vecMoveSpeed, vecDistanceToPointFromThis, true);
    }
    else
    {
        CVector vecSpeed = vecMoveSpeed * (1.0f / m_fMass);                                                   // todo: shadow var; 0x4119D0: operator/ multiplies by the reciprocal
        if (GetIsTypeVehicle())
        {
            // 0x54531F..0x54532F: SquaredMagnitude() vs 0.1 is fcomp / test ah,0x41 / je skip: the 'not > 0.1' arm (<= or NaN) is the one that checks building / bDisableCollisionForce
            if (!GetHasHitWall() || !(m_vecMoveSpeed.SquaredMagnitude() > 0.1f)
                && (entity->GetIsTypeBuilding() || entity->physicalFlags.bDisableCollisionForce))
            {
                outVecMoveSpeed += vecSpeed * 1.2f;
            }
            else
            {
                outVecMoveSpeed += vecSpeed;
            }

            vecMoveSpeed *= 0.8f;
        }
        else
        {
            outVecMoveSpeed += vecSpeed;
        }

        vecCentreOfMassMultiplied = GetMatrix().TransformVector(m_vecCentreOfMass);
        float fTurnMass = m_fTurnMass;
        CVector vecDifference = vecDistanceToPointFromThis - vecCentreOfMassMultiplied; // todo: shadow var
        CVector vecCrossProduct = CrossProduct(vecDifference, vecMoveSpeed);            // todo: shadow var
        outVecTurnSpeed += vecCrossProduct * (1.0f / fTurnMass); // 0x4119D0
    }

    float fCollisionImpact1 = damageIntensity / fCollisionMass;
    AudioEngine.ReportCollision(
        this,
        entity,
        colPoint.m_nSurfaceTypeA,
        colPoint.m_nSurfaceTypeB,
        colPoint.m_vecPoint,
        &colPoint.m_vecNormal,
        fCollisionImpact1,
        fCollisionImpact2,
        false,
        false
    );
    return true;
}

// 0x5454C0
static float ExeMagnitude3(float a, float b, float c); // defined below

bool CPhysical::ApplyFriction(float fFriction, CColPoint& colPoint)
{
    FRC116("f1.in", this, nullptr, "fr,ptx,pty,ptz,nx,ny,nz,depth,surfA,surfB,pieceA,pieceB", fFriction, colPoint.m_vecPoint.x, colPoint.m_vecPoint.y, colPoint.m_vecPoint.z, colPoint.m_vecNormal.x, colPoint.m_vecNormal.y, colPoint.m_vecNormal.z, colPoint.m_fDepth, (float)colPoint.m_nSurfaceTypeA, (float)colPoint.m_nSurfaceTypeB, (float)colPoint.m_nPieceTypeA, (float)colPoint.m_nPieceTypeB); // BOOTLOG116 (log only)
    PHY31A("p.fric1", "fr,pt,n,depth", fFriction, colPoint.m_vecPoint.x, colPoint.m_vecPoint.y, colPoint.m_vecPoint.z, colPoint.m_vecNormal.x, colPoint.m_vecNormal.y, colPoint.m_vecNormal.z, colPoint.m_fDepth);
    COL29("fric1", this, nullptr, &colPoint, &fFriction);
    if (physicalFlags.bDisableCollisionForce)
    {
        return FRC116RET("f1.ret", this, nullptr, false);
    }

    if (physicalFlags.bDisableTurnForce)
    {
        // 0x5454DC..0x54555D: dot = (z + y) + x terms, magnitude = sqrt((z*z + y*y) + x*x), direction = difference * (1 / magnitude)
        float fMoveSpeedDotProduct = (float)(((x87d)m_vecMoveSpeed.z * colPoint.m_vecNormal.z + (x87d)m_vecMoveSpeed.y * colPoint.m_vecNormal.y) + (x87d)m_vecMoveSpeed.x * colPoint.m_vecNormal.x);
        CVector vecSpeedDifference = m_vecMoveSpeed - (fMoveSpeedDotProduct * colPoint.m_vecNormal);
        float fMoveSpeedMagnitude = ExeMagnitude3(vecSpeedDifference.z, vecSpeedDifference.y, vecSpeedDifference.x);
        if (fMoveSpeedMagnitude > 0.0f)
        {
            CVector vecMoveDirection = vecSpeedDifference * (1.0f / fMoveSpeedMagnitude);

            float fSpeed = -fMoveSpeedMagnitude;
            float fForce = -(CTimer::GetTimeStep() / m_fMass * fFriction);
            FRC116("f1.cmp", this, nullptr, "br,mag,dot,fSpeed,fForce,fric,mass,dirx,diry,dirz,taken", 1.f, fMoveSpeedMagnitude, fMoveSpeedDotProduct, fSpeed, fForce, fFriction, m_fMass, vecMoveDirection.x, vecMoveDirection.y, vecMoveDirection.z, (fSpeed < fForce) ? 1.f : 0.f); // BOOTLOG116 (log only)
            if (fSpeed < fForce)
            {
                fSpeed = fForce;
            }

            m_vecFrictionMoveSpeed.x += vecMoveDirection.x * fSpeed;
            m_vecFrictionMoveSpeed.y += vecMoveDirection.y * fSpeed;
            return FRC116RET("f1.ret", this, nullptr, true);
        }
        return FRC116RET("f1.ret", this, nullptr, false);
    }

    CVector vecDistanceToPointFromThis = colPoint.m_vecPoint - GetPosition();
    CVector vecSpeed = GetSpeed(vecDistanceToPointFromThis);

    // 0x54560C..0x545699: dot = (y + z) + x terms, magnitude = sqrt((z*z + y*y) + x*x), direction = difference * (1 / magnitude)
    float fMoveSpeedDotProduct = (float)(((x87d)vecSpeed.y * colPoint.m_vecNormal.y + (x87d)vecSpeed.z * colPoint.m_vecNormal.z) + (x87d)vecSpeed.x * colPoint.m_vecNormal.x);
    CVector vecSpeedDifference = vecSpeed - (fMoveSpeedDotProduct * colPoint.m_vecNormal);

    float fMoveSpeedMagnitude = ExeMagnitude3(vecSpeedDifference.z, vecSpeedDifference.y, vecSpeedDifference.x);
    if (!(fMoveSpeedMagnitude > 0.0f)) // 0x545534: fcomp 0 / test ah,0x41 / jne -> return false: <=0 AND NaN leave
    {
        return FRC116RET("f1.ret", this, nullptr, false);
    }

    CVector vecMoveDirection = vecSpeedDifference * (1.0f / fMoveSpeedMagnitude);

    CVector vecCentreOfMassMultiplied = GetMatrix().TransformVector(m_vecCentreOfMass);
    CVector vecDifference = vecDistanceToPointFromThis - vecCentreOfMassMultiplied;
    CVector vecSpeedCrossProduct = CrossProduct(vecDifference, vecMoveDirection);
    float squaredMagnitude = vecSpeedCrossProduct.SquaredMagnitude();
    float fCollisionMass = -(1.0f / (squaredMagnitude / m_fTurnMass + 1.0f / m_fMass) * fMoveSpeedMagnitude);
    float fNegativeFriction = -fFriction;
    FRC116("f1.cmp", this, nullptr, "br,mag,dot,collMass,negFric,sqmag,mass,tmass,fric,dirx,diry,dirz,taken", 2.f, fMoveSpeedMagnitude, fMoveSpeedDotProduct, fCollisionMass, fNegativeFriction, squaredMagnitude, m_fMass, m_fTurnMass, fFriction, vecMoveDirection.x, vecMoveDirection.y, vecMoveDirection.z, (fCollisionMass < fNegativeFriction) ? 1.f : 0.f); // BOOTLOG116 (log only)
    if (fCollisionMass < fNegativeFriction)
    {
        fCollisionMass = fNegativeFriction;
    }

    ApplyFrictionForce(vecMoveDirection * fCollisionMass, vecDistanceToPointFromThis);

    auto* vehicle = AsVehicle();
    if (fMoveSpeedMagnitude > 0.1f
        && g_surfaceInfos.GetFrictionEffect(colPoint.m_nSurfaceTypeB)
        && (g_surfaceInfos.GetFrictionEffect(colPoint.m_nSurfaceTypeA) == FRICTION_EFFECT_SPARKS || GetIsTypeVehicle())
        && (!GetIsTypeVehicle() || !vehicle->IsSubBMX() || !vehicle->m_pDriver
            || fabs(DotProduct(&colPoint.m_vecNormal, &GetRight())) >= 0.86669999f))
    {

        CVector across = vecMoveDirection * (fMoveSpeedMagnitude * 0.25f);
        CVector direction = vecMoveDirection + (colPoint.m_vecNormal * 0.1f);
        CVector vecSpeedCrossProduct = CrossProduct(colPoint.m_vecNormal, m_vecMoveSpeed); // todo: shadow var
        vecSpeedCrossProduct.Normalise();

        for (int32 i = 0; i < 8; i++)
        {
            float fRandom = CGeneral::GetRandomNumberInRange(-0.2f, 0.2f);
            CVector origin = colPoint.m_vecPoint + (vecSpeedCrossProduct * fRandom);
            float force = fMoveSpeedMagnitude * 12.5f;
            g_fx.AddSparks(origin, direction, force, 1, across, SPARK_PARTICLE_SPARK2, 0.1f, 1.0f);
        }
    }
    return FRC116RET("f1.ret", this, nullptr, true);
}

// 0x545980
// 0x545980 helpers: the exe's x87 runs at 24-bit precision control with the extended exponent range: every product / sum is rounded to a float MANTISSA, but squares of tiny speeds do not underflow
// and squares of huge ones do not overflow like a float would. R24 rounds a double to 24 mantissa bits (exponent untouched), ExeMagnitude3 is sqrt((a*a + b*b) + c*c) with every step rounded so.
static double ExeRound24(double v) {
    if (v == 0.0 || !std::isfinite(v)) {
        return v;
    }
    int e;
    const double m = std::frexp(v, &e);
    return std::ldexp(std::nearbyint(std::ldexp(m, 24)), e - 24);
}
static float ExeMagnitude3(float a, float b, float c) {
    const x87d s1 = ExeRound24(X87R(ExeRound24((x87d)a * a) + ExeRound24((x87d)b * b)));
    return (float)ExeRound24(X87R(std::sqrt(ExeRound24(X87R(s1 + ExeRound24((x87d)c * c))))));
}
// 0x545980: the exe inlines the speed magnitudes as sqrt((a + b) + c) in float, with a per-branch term order (x,z,y in the first, third and fourth branch; z,y,x in the second), and multiplies by a reciprocal in every branch
bool CPhysical::ApplyFriction(CPhysical* entity, float fFriction, CColPoint& colPoint)
{
    FRC116("f2.in", this, entity, "fr,ptx,pty,ptz,nx,ny,nz,depth,surfA,surfB,pieceA,pieceB", fFriction, colPoint.m_vecPoint.x, colPoint.m_vecPoint.y, colPoint.m_vecPoint.z, colPoint.m_vecNormal.x, colPoint.m_vecNormal.y, colPoint.m_vecNormal.z, colPoint.m_fDepth, (float)colPoint.m_nSurfaceTypeA, (float)colPoint.m_nSurfaceTypeB, (float)colPoint.m_nPieceTypeA, (float)colPoint.m_nPieceTypeB); // BOOTLOG116 (log only)
    PHY31B("p.fric2", entity, "fr,pt,n,depth", fFriction, colPoint.m_vecPoint.x, colPoint.m_vecPoint.y, colPoint.m_vecPoint.z, colPoint.m_vecNormal.x, colPoint.m_vecNormal.y, colPoint.m_vecNormal.z, colPoint.m_fDepth);
    COL29("fric2", this, entity, &colPoint, &fFriction);
    if (physicalFlags.bDisableTurnForce && entity->physicalFlags.bDisableTurnForce)
    {
        float fThisSpeedDotProduct = DotProduct(&m_vecMoveSpeed, &colPoint.m_vecNormal);
        float fEntitySpeedDotProduct = DotProduct(&entity->m_vecMoveSpeed, &colPoint.m_vecNormal);

        CVector vecThisSpeedDifference = m_vecMoveSpeed - (fThisSpeedDotProduct * colPoint.m_vecNormal);
        CVector vecEntitySpeedDifference = entity->m_vecMoveSpeed - (fEntitySpeedDotProduct * colPoint.m_vecNormal);

        float fThisSpeedMagnitude = ExeMagnitude3(vecThisSpeedDifference.x, vecThisSpeedDifference.z, vecThisSpeedDifference.y);
        float fEntitySpeedMagnitude = ExeMagnitude3(vecEntitySpeedDifference.x, vecEntitySpeedDifference.z, vecEntitySpeedDifference.y);

        float fEntityMass = entity->m_fMass;
        float fThisMass = m_fMass;

        CVector vecMoveDirection = vecThisSpeedDifference * (1.0f / fThisSpeedMagnitude);
        float fSpeed = (fEntityMass * fEntitySpeedMagnitude + fThisMass * fThisSpeedMagnitude) / (fEntityMass + fThisMass);
    FRC116("f2.cmp", this, entity, "br,thisMag,entMag,fSpeed,thisMass,entMass,fric,dotT,dotE,tdx,tdy,tdz,edx,edy,edz,dirx,diry,dirz,e1,taken", 1.f, fThisSpeedMagnitude, fEntitySpeedMagnitude, fSpeed, fThisMass, fEntityMass, fFriction, fThisSpeedDotProduct, fEntitySpeedDotProduct, vecThisSpeedDifference.x, vecThisSpeedDifference.y, vecThisSpeedDifference.z, vecEntitySpeedDifference.x, vecEntitySpeedDifference.y, vecEntitySpeedDifference.z, vecMoveDirection.x, vecMoveDirection.y, vecMoveDirection.z, 0.f, (fThisSpeedMagnitude > fSpeed) ? 1.f : 0.f); // BOOTLOG116 (log only)
        if (fThisSpeedMagnitude > fSpeed) {
            float fThisSpeed = fThisMass * (fSpeed - fThisSpeedMagnitude);
            float fEntitySpeed = fEntityMass * (fSpeed - fEntitySpeedMagnitude);
            float fFrictionTimeStep = -(CTimer::GetTimeStep() * fFriction);
            if (fThisSpeed < fFrictionTimeStep)
            {
                fThisSpeed = fFrictionTimeStep;
            }

            // BUG: Both if conditions are the same.
            if (fThisSpeed < fFrictionTimeStep)
            {
                fThisSpeed = fFrictionTimeStep;
            }

            ApplyFrictionMoveForce(vecMoveDirection * fThisSpeed);
            entity->ApplyFrictionMoveForce(vecMoveDirection * fEntitySpeed);
            return FRC116RET("f2.ret", this, entity, true);
        }
        return FRC116RET("f2.ret", this, entity, false);
    }

    if (physicalFlags.bDisableTurnForce)
    {
        if (entity->GetIsTypeVehicle())
        {
            return FRC116RET("f2.ret", this, entity, false);
        }

        CVector vecDistanceToPoint = colPoint.m_vecPoint - entity->GetPosition();
        CVector vecEntitySpeed = entity->GetSpeed(vecDistanceToPoint);

        float fThisSpeedDotProduct = DotProduct(&m_vecMoveSpeed, &colPoint.m_vecNormal);
        float fEntitySpeedDotProduct = DotProduct(&vecEntitySpeed, &colPoint.m_vecNormal);

        CVector vecThisSpeedDifference = m_vecMoveSpeed - (fThisSpeedDotProduct * colPoint.m_vecNormal);
        CVector vecEntitySpeedDifference = vecEntitySpeed - (fEntitySpeedDotProduct * colPoint.m_vecNormal);

        float fThisSpeedMagnitude = ExeMagnitude3(vecThisSpeedDifference.z, vecThisSpeedDifference.y, vecThisSpeedDifference.x);
        float fEntitySpeedMagnitude = ExeMagnitude3(vecEntitySpeedDifference.z, vecEntitySpeedDifference.y, vecEntitySpeedDifference.x);

        CVector vecMoveDirection = vecThisSpeedDifference * (1.0f / fThisSpeedMagnitude);
        CVector vecEntityCentreOfMassMultiplied = entity->GetMatrix().TransformVector(entity->m_vecCentreOfMass);
        CVector vecEntityDifference = vecDistanceToPoint - vecEntityCentreOfMassMultiplied;
        CVector vecEntitySpeedCrossProduct = CrossProduct(vecEntityDifference, vecMoveDirection);
        float squaredMagnitude = vecEntitySpeedCrossProduct.SquaredMagnitude();
        float fEntityCollisionMass = 1.0f / ((squaredMagnitude) / entity->m_fTurnMass + 1.0f / entity->m_fMass);
        float fThisMass = m_fMass;
        float fSpeed = (fEntitySpeedMagnitude * fEntityCollisionMass + fThisMass * fThisSpeedMagnitude) / (fEntityCollisionMass + fThisMass);
    FRC116("f2.cmp", this, entity, "br,thisMag,entMag,fSpeed,thisMass,entMass,fric,dotT,dotE,tdx,tdy,tdz,edx,edy,edz,dirx,diry,dirz,e1,taken", 2.f, fThisSpeedMagnitude, fEntitySpeedMagnitude, fSpeed, fThisMass, fEntityCollisionMass, fFriction, fThisSpeedDotProduct, fEntitySpeedDotProduct, vecThisSpeedDifference.x, vecThisSpeedDifference.y, vecThisSpeedDifference.z, vecEntitySpeedDifference.x, vecEntitySpeedDifference.y, vecEntitySpeedDifference.z, vecMoveDirection.x, vecMoveDirection.y, vecMoveDirection.z, squaredMagnitude, (fThisSpeedMagnitude > fSpeed) ? 1.f : 0.f); // BOOTLOG116 (log only)
        if (fThisSpeedMagnitude > fSpeed) {
            float fThisSpeed = fThisMass * (fSpeed - fThisSpeedMagnitude);
            float fEntitySpeed = fEntityCollisionMass * (fSpeed - fEntitySpeedMagnitude);
            float fFrictionTimeStep = CTimer::GetTimeStep() * fFriction;
            float fFrictionTimeStepNegative = -fFrictionTimeStep;
            if (fThisSpeed < fFrictionTimeStepNegative)
            {
                fThisSpeed = fFrictionTimeStepNegative;
            }

            if (fEntitySpeed > fFrictionTimeStep)
            {
                fEntitySpeed = fFrictionTimeStep;
            }

            ApplyFrictionMoveForce(vecMoveDirection * fThisSpeed);
            if (!entity->physicalFlags.bDisableCollisionForce)
            {
                entity->ApplyFrictionForce(vecMoveDirection * fEntitySpeed, vecDistanceToPoint);
                return FRC116RET("f2.ret", this, entity, true);
            }
            return FRC116RET("f2.ret", this, entity, true);
        }
        return FRC116RET("f2.ret", this, entity, false);
    }

    if (!entity->physicalFlags.bDisableTurnForce)
    {
        CVector vecDistanceToPointFromThis = colPoint.m_vecPoint - GetPosition();
        CVector vecThisSpeed = GetSpeed(vecDistanceToPointFromThis);

        CVector vecDistanceToPoint = colPoint.m_vecPoint - entity->GetPosition();
        CVector vecEntitySpeed = entity->GetSpeed(vecDistanceToPoint);

        float fThisSpeedDotProduct = DotProduct(&vecThisSpeed, &colPoint.m_vecNormal);
        float fEntitySpeedDotProduct = DotProduct(&vecEntitySpeed, &colPoint.m_vecNormal);
        if (0.2f * 0.707f > fabs(fThisSpeedDotProduct))
        {
            fFriction = 0.05f * fFriction;
        }

        CVector vecThisSpeedDifference = vecThisSpeed - (fThisSpeedDotProduct * colPoint.m_vecNormal);
        CVector vecEntitySpeedDifference = vecEntitySpeed - (fEntitySpeedDotProduct * colPoint.m_vecNormal);

        float fThisSpeedMagnitude = ExeMagnitude3(vecThisSpeedDifference.x, vecThisSpeedDifference.z, vecThisSpeedDifference.y);
        float fEntitySpeedMagnitude = ExeMagnitude3(vecEntitySpeedDifference.x, vecEntitySpeedDifference.z, vecEntitySpeedDifference.y);

        CVector vecMoveDirection = vecThisSpeedDifference * (1.0f / fThisSpeedMagnitude);

        CVector vecThisCentreOfMassMultiplied = GetMatrix().TransformVector(m_vecCentreOfMass);

        CVector vecThisDifference = vecDistanceToPointFromThis - vecThisCentreOfMassMultiplied;
        CVector vecThisSpeedCrossProduct = CrossProduct(vecThisDifference, vecMoveDirection);
        float squaredMagnitude = vecThisSpeedCrossProduct.SquaredMagnitude();
        float fThisCollisionMass = 1.0f / (squaredMagnitude / m_fTurnMass + 1.0f / m_fMass);

        CVector vecEntityCentreOfMassMultiplied = entity->GetMatrix().TransformVector(entity->m_vecCentreOfMass);

        CVector vecEntityDifference = vecDistanceToPoint - vecEntityCentreOfMassMultiplied;
        CVector vecEntitySpeedCrossProduct = CrossProduct(vecEntityDifference, vecMoveDirection);
        squaredMagnitude = vecEntitySpeedCrossProduct.SquaredMagnitude();
        float fEntityCollisionMass = 1.0f / (squaredMagnitude / entity->m_fTurnMass + 1.0f / entity->m_fMass);
        float fSpeed = (fEntitySpeedMagnitude * fEntityCollisionMass + fThisCollisionMass * fThisSpeedMagnitude) / (fEntityCollisionMass + fThisCollisionMass);
    FRC116("f2.cmp", this, entity, "br,thisMag,entMag,fSpeed,thisMass,entMass,fric,dotT,dotE,tdx,tdy,tdz,edx,edy,edz,dirx,diry,dirz,e1,taken", 3.f, fThisSpeedMagnitude, fEntitySpeedMagnitude, fSpeed, fThisCollisionMass, fEntityCollisionMass, fFriction, fThisSpeedDotProduct, fEntitySpeedDotProduct, vecThisSpeedDifference.x, vecThisSpeedDifference.y, vecThisSpeedDifference.z, vecEntitySpeedDifference.x, vecEntitySpeedDifference.y, vecEntitySpeedDifference.z, vecMoveDirection.x, vecMoveDirection.y, vecMoveDirection.z, squaredMagnitude, (fThisSpeedMagnitude > fSpeed) ? 1.f : 0.f); // BOOTLOG116 (log only)
        if (fThisSpeedMagnitude > fSpeed) {
            float fThisSpeed = fThisCollisionMass * (fSpeed - fThisSpeedMagnitude);
            float fEntitySpeed = fEntityCollisionMass * (fSpeed - fEntitySpeedMagnitude);
            float fNegativeFriction = -fFriction;
            if (fThisSpeed < fNegativeFriction) {
                fThisSpeed = fNegativeFriction;
            }

            if (fEntitySpeed > fFriction) {
                fEntitySpeed = fFriction;
            }

            if (!physicalFlags.bDisableCollisionForce) {
                ApplyFrictionForce(vecMoveDirection * fThisSpeed, vecDistanceToPointFromThis);
            }

            if (!entity->physicalFlags.bDisableCollisionForce) {
                entity->ApplyFrictionForce(vecMoveDirection * fEntitySpeed, vecDistanceToPoint);
            }
            return FRC116RET("f2.ret", this, entity, true);
        }
        return FRC116RET("f2.ret", this, entity, false);
    }

    if (GetIsTypeVehicle())
    {
        return FRC116RET("f2.ret", this, entity, false);
    }

    CVector vecDistanceToPointFromThis = colPoint.m_vecPoint - GetPosition();
    CVector vecThisSpeed = GetSpeed(vecDistanceToPointFromThis);

    float fThisSpeedDotProduct = DotProduct(&vecThisSpeed, &colPoint.m_vecNormal);
    float fEntitySpeedDotProduct = DotProduct(&entity->m_vecMoveSpeed, &colPoint.m_vecNormal);

    CVector vecThisSpeedDifference = vecThisSpeed - (fThisSpeedDotProduct * colPoint.m_vecNormal);
    CVector vecEntitySpeedDifference = entity->m_vecMoveSpeed - (fEntitySpeedDotProduct * colPoint.m_vecNormal);

    float fThisSpeedMagnitude = ExeMagnitude3(vecThisSpeedDifference.x, vecThisSpeedDifference.z, vecThisSpeedDifference.y);
    float fEntitySpeedMagnitude = ExeMagnitude3(vecEntitySpeedDifference.x, vecEntitySpeedDifference.z, vecEntitySpeedDifference.y);

    CVector vecMoveDirection = vecThisSpeedDifference * (1.0f / fThisSpeedMagnitude);

    CVector vecThisCentreOfMassMultiplied = GetMatrix().TransformVector(m_vecCentreOfMass);

    CVector vecThisDifference = vecDistanceToPointFromThis - vecThisCentreOfMassMultiplied;
    CVector vecThisSpeedCrossProduct = CrossProduct(vecThisDifference, vecMoveDirection);
    float squaredMagnitude = vecThisSpeedCrossProduct.SquaredMagnitude();
    float fEntityMass = entity->m_fMass;
    float fThisCollisionMass = 1.0f / (squaredMagnitude / m_fTurnMass + 1.0f / m_fMass);
    float fSpeed = (fEntityMass * fEntitySpeedMagnitude + fThisCollisionMass * fThisSpeedMagnitude) / (fEntityMass + fThisCollisionMass);
    FRC116("f2.cmp", this, entity, "br,thisMag,entMag,fSpeed,thisMass,entMass,fric,dotT,dotE,tdx,tdy,tdz,edx,edy,edz,dirx,diry,dirz,e1,taken", 4.f, fThisSpeedMagnitude, fEntitySpeedMagnitude, fSpeed, fThisCollisionMass, fEntityMass, fFriction, fThisSpeedDotProduct, fEntitySpeedDotProduct, vecThisSpeedDifference.x, vecThisSpeedDifference.y, vecThisSpeedDifference.z, vecEntitySpeedDifference.x, vecEntitySpeedDifference.y, vecEntitySpeedDifference.z, vecMoveDirection.x, vecMoveDirection.y, vecMoveDirection.z, squaredMagnitude, (fThisSpeedMagnitude > fSpeed) ? 1.f : 0.f); // BOOTLOG116 (log only)
    if (fThisSpeedMagnitude > fSpeed) {
        float fThisSpeed = (fSpeed - fThisSpeedMagnitude) * fThisCollisionMass;
        float fEntitySpeed = (fSpeed - fEntitySpeedMagnitude) * fEntityMass;
        float fFrictionTimeStep = CTimer::GetTimeStep() * fFriction;
        float fNegativeFrictionTimeStep = -fFrictionTimeStep;
        if (fThisSpeed < fNegativeFrictionTimeStep) {
            fThisSpeed = fNegativeFrictionTimeStep;
        }

        if (fEntitySpeed > fFrictionTimeStep) {
            fEntitySpeed = fFrictionTimeStep;
        }

        if (!physicalFlags.bDisableCollisionForce) {
            ApplyFrictionForce(vecMoveDirection * fThisSpeed, vecDistanceToPointFromThis);
        }

        entity->ApplyFrictionMoveForce(vecMoveDirection * fEntitySpeed);
        return FRC116RET("f2.ret", this, entity, true);
    }
    return FRC116RET("f2.ret", this, entity, false);
}

// 0x546670
bool CPhysical::ProcessShiftSectorList(int32 sectorX, int32 sectorY)
{
    PHY31A("p.ssl", "sx,sy", (float)sectorX, (float)sectorY);
    CBaseModelInfo* mi = CModelInfo::GetModelInfo(m_nModelIndex);
    float fBoundingSphereRadius = mi->GetColModel()->GetBoundRadius();
    float fMaxColPointDepth = 0.0f;
    CVector vecShift{};
    CColPoint colPoints[32];
    CVector vecBoundCentre = GetBoundCentre();

    int32 totalAcceptableColPoints = 0;
    const auto ProcessSectorList = [&]<typename PtrListType>(PtrListType& list) {
        for (CEntity* const entity : list) {
            // 0x5467A2..0x5467E0: recomputed for EVERY entity (the port kept the value across the list);
            // true for buildings, objects with bDisableCollisionForce, and (for a ped) a static (GetIsStatic = bIsStatic or 0x40000) object that is not exploded (objectFlags bit 0x40)
            bool bProcessEntityCollision = false;
            if (entity->GetIsTypeBuilding() || (entity->GetIsTypeObject() && entity->AsPhysical()->physicalFlags.bDisableCollisionForce)) {
                bProcessEntityCollision = true;
            } else if (GetIsTypePed() && entity->GetIsTypeObject() && entity->GetIsStatic()
                       && !entity->AsObject()->objectFlags.bIsExploded) {
                bProcessEntityCollision = true;
            }
            if (entity != this
                && !entity->IsScanCodeCurrent()
                && entity->GetUsesCollision() && (!GetHasHitWall() || bProcessEntityCollision))
            {
                if (entity->GetIsTouching(vecBoundCentre, fBoundingSphereRadius))
                {
                    bool bCollisionDisabled = false;
                    bool bCollidedEntityCollisionIgnored = false;
                    bool bCollidedEntityUnableToMove = false;
                    bool bThisOrCollidedEntityStuck = false;
                    if (entity->GetIsTypeBuilding())
                    {
                        // 0x54683E..0x5468F6: IsSubTrain is read from THIS (edi+0x594), not from the building; m_pAttachedTo is not an exclusive branch:
                        // when it does not disable the collision the m_pEntityIgnoredCollision / bDisableZ / flyers checks still run
                        if (physicalFlags.bDisableCollisionForce
                            && (!GetIsTypeVehicle() || AsVehicle()->IsSubTrain()))
                        {
                            bCollisionDisabled = true;
                        }
                        else
                        {
                            if (m_pAttachedTo && m_pAttachedTo->GetIsTypePhysical() && m_pAttachedTo->physicalFlags.bDisableCollisionForce)
                            {
                                bCollisionDisabled = true;
                            }
                            else if (m_pEntityIgnoredCollision == entity)
                            {
                                bCollisionDisabled = true;
                            }

                            else if (!physicalFlags.bDisableZ || physicalFlags.bApplyGravity)
                            {
                                if (physicalFlags.bDontCollideWithFlyers
                                    && GetStatus() // todo:  == STATUS_PLAYER_PLAYBACK_FROM_BUFFER
                                    && GetStatus() != STATUS_REMOTE_CONTROLLED
                                    && entity->DoesNotCollideWithFlyers()
                                    ) {
                                    bCollisionDisabled = true;
                                }
                            }
                            else
                            {
                                bCollisionDisabled = true;
                            }
                        }
                    }
                    else
                    {
                        SpecialEntityPreCollisionStuff(
                            entity->AsPhysical(),
                            true,
                            bCollisionDisabled,
                            bCollidedEntityCollisionIgnored,
                            bCollidedEntityUnableToMove,
                            bThisOrCollidedEntityStuck
                        );
                    }

                    if (GetIsTypePed())
                    {
                        physicalFlags.bSkipLineCol = true;
                    }

                    if (bCollidedEntityCollisionIgnored || bCollisionDisabled)
                        continue;

                    entity->SetCurrentScanCode();
                    int32 totalColPointsToProcess = ProcessEntityCollision(entity, colPoints);
#ifdef NOTSA_STATEHASH
                    notsa::rr::BootLog166Pts(this, entity, colPoints, totalColPointsToProcess > 0 ? totalColPointsToProcess : 0, "ssl"); // BOOTLOG166 (log only)
#endif
                    if (totalColPointsToProcess <= 0)
                        continue;

                    for (int32 colpointIndex = 0; colpointIndex < totalColPointsToProcess; colpointIndex++) {
                        CColPoint* colPoint = &colPoints[colpointIndex];
                        if (colPoint->m_fDepth > 0.0f) {
                            uint8 pieceTypeB = colPoint->m_nPieceTypeB;
                            if (pieceTypeB < 13 || pieceTypeB > 16) {
                                totalAcceptableColPoints++;
                                if (GetIsTypeVehicle() && entity->GetIsTypePed() && colPoint->m_vecNormal.z < 0.0f) {
                                    vecShift.x += colPoint->m_vecNormal.x;
                                    vecShift.y += colPoint->m_vecNormal.y;
                                    vecShift.z += colPoint->m_vecNormal.z * 0.0f;
                                    fMaxColPointDepth = std::max(fMaxColPointDepth, colPoint->m_fDepth);
                                } else {
                                    if (!GetIsTypePed() || !entity->GetIsTypeObject() || !entity->AsPhysical()->physicalFlags.bDisableMoveForce ||
                                        !(fabs(colPoint->m_vecNormal.z) > 0.1f)) { // 0x5469CD-0x5469DC: fabs / fcomp 0.1 / test ah,0x41 / je skip: skips on ordered > only, NaN adds the normal
                                        vecShift += colPoint->m_vecNormal;
                                        fMaxColPointDepth = std::max(fMaxColPointDepth, colPoint->m_fDepth);
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    };

    auto& s = CWorld::GetSector(sectorX, sectorY);
    auto& rs = CWorld::GetRepeatSector(sectorX, sectorY);
    // 0x54674E..0x546A50: the exe walks the lists from the last to the first: objects, peds, vehicles, buildings (jump table 0x546CF0)
    ProcessSectorList(rs.Objects);
    ProcessSectorList(rs.Peds);
    ProcessSectorList(rs.Vehicles);
    ProcessSectorList(s.Buildings);

    if (totalAcceptableColPoints == 0) {
        return false;
    }

    const float shiftMagnitude = (float)std::sqrt(((x87d)vecShift.x * vecShift.x + (x87d)vecShift.z * vecShift.z) + (x87d)vecShift.y * vecShift.y); // 0x546A62: (x*x + z*z) + y*y
    if (shiftMagnitude > 1.0f) { // normalize the shift boi
        float shiftMultiplier = 1.0f / shiftMagnitude;
        vecShift *= shiftMultiplier;
    }

    CVector& vecEntityPosition = GetPosition();
    if (!(vecShift.z < -0.5f)) { // 0x546AA3-0x546AB0: fcomp -0.5 / test ah,5 / jp -> the >= branch (>= or NaN), the 0.75 branch only on ordered <
        if (!GetIsTypePed()) {
            vecEntityPosition += vecShift * fMaxColPointDepth * 1.5f;
        } else {
            // 0x546B0D..0x546BC2: the shift of a ped is the (unit-ish) direction scaled by clamp(1.5 * depth, 0.005, 0.3)
            // (0x858B4C = 0.005, 0x858C24 = 0.3, 0x8CD7D4 = 1.5); the port used to add the unclamped 1.5 * depth shift on top of a depth * 0.3/0.005 one
            const float fDepthMultiplied = 1.5f * fMaxColPointDepth;
            const float fShiftScale = fDepthMultiplied < 0.005f ? 0.005f : (fDepthMultiplied > 0.3f ? 0.3f : fDepthMultiplied);
            vecEntityPosition += vecShift * fShiftScale;
        }
    } else {
        vecEntityPosition += vecShift * fMaxColPointDepth * 0.75f;
    }

    if (!GetIsTypeVehicle() || 1.5f <= 0.0f) { // R* nice check
        return true;
    }

    if (vecShift.z < 0.0f) {
        vecShift.z = 0.0f;
    }

    m_vecMoveSpeed += vecShift * 0.008f * CTimer::GetTimeStep();
    return true;
}

// Used in driving school mission
// 0x546DB0
void CPhysical::PlacePhysicalRelativeToOtherPhysical(CPhysical* relativeToPhysical, CPhysical* physicalToPlace, CVector offset)
{
    CVector vecRelativePosition = relativeToPhysical->m_matrix->TransformPoint(offset);
    vecRelativePosition += (CTimer::GetTimeStep() * 0.9f) * relativeToPhysical->m_vecMoveSpeed;
    CWorld::Remove(physicalToPlace);
    *(CMatrix*)physicalToPlace->m_matrix = *relativeToPhysical->m_matrix;
    physicalToPlace->GetPosition() = vecRelativePosition;
    physicalToPlace->m_vecMoveSpeed = relativeToPhysical->m_vecMoveSpeed;
    physicalToPlace->UpdateRwMatrix();
    physicalToPlace->UpdateRwFrame();
    CWorld::Add(physicalToPlace);
}

// Unused
// 0x546ED0
float CPhysical::ApplyScriptCollision(CVector dir, float elasticity, float friction, CVector* point) {
    const auto savedElasticity = m_fElasticity;
    float      damage          = 0.0f;

    CColPoint colPoint;
    // NOTSA: The original only initialises `m_vecPoint` and `m_vecNormal`, the rest is uninitialised stack garbage.
    // BUG: The callees do read the rest: `m_nSurfaceTypeA/B` (AudioEngine.ReportCollision, g_surfaceInfos.GetFrictionEffect,
    // SURFACE_CAR_MOVINGCOMPONENT checks) so the original's sound/spark effects depend on garbage. This can't be reproduced
    // (non-deterministic), so everything else is zeroed (= SURFACE_DEFAULT) unconditionally (no `IsFixBugs` gate possible).
    std::memset(&colPoint, 0, sizeof(colPoint));
    colPoint.m_vecNormal = dir;

    if (point) {
        colPoint.m_vecPoint = *point;
    } else {
        const auto  pos    = GetPosition();
        const float radius = GetColModel()->GetBoundRadius(); // 0x535300
        colPoint.m_vecPoint.x = (float)((x87d)pos.x - (x87d)dir.x * radius); // The product isn't rounded to float (x87 stack)...
        colPoint.m_vecPoint.y = pos.y - (float)((x87d)dir.y * radius);         // ...but the other two are spilled to float
        colPoint.m_vecPoint.z = pos.z - (float)((x87d)dir.z * radius);
    }

    m_fElasticity = elasticity;
    if (ApplyCollision(this, colPoint, damage) && friction > 0.0f) { // 0x5435C0
        ApplyFriction(friction, colPoint); // 0x5454C0
    }
    m_fElasticity = savedElasticity;

    return damage;
}

// 0x546FF0
void CPhysical::PositionAttachedEntity()
{
    if (!m_pAttachedTo)
        return;

    auto* attachedToVehicle = m_pAttachedTo->AsVehicle();
    auto* attachedToAuto = m_pAttachedTo->AsAutomobile();
    auto* attachedToBike = m_pAttachedTo->AsBike();

    CMatrix attachedEntityMatrix;
    CMatrix attachedEntityRotationMatrix;
    CMatrix attachedToEntityMatrix (m_pAttachedTo->GetMatrix());
    if (m_pAttachedTo->GetIsTypeVehicle() && attachedToVehicle->IsBike()) {
        attachedToBike->CalculateLeanMatrix();
        attachedToEntityMatrix = attachedToBike->m_mLeanMatrix;
    }
    else {
        if (GetIsTypeObject() && m_pAttachedTo->m_nModelIndex == MODEL_FORKLIFT) {
            RwFrame* carPart = attachedToAuto->m_aCarNodes[CAR_MISC_A];
            if (carPart)
                attachedToEntityMatrix.UpdateMatrix(RwFrameGetLTM(carPart));
        }
    }

    if (m_qAttachedEntityRotation.imag != 0.0f) {
        RwMatrix rotationMatrix;
        RtQuatConvertToMatrix((RtQuat*)&m_qAttachedEntityRotation, &rotationMatrix);
        attachedEntityMatrix.UpdateMatrix(&rotationMatrix);
        attachedEntityMatrix = attachedToEntityMatrix * attachedEntityMatrix;
        CVector vecTranslation = attachedToEntityMatrix.TransformPoint(m_vecAttachOffset);
        attachedEntityMatrix.SetTranslateOnly(vecTranslation);
    }
    else {
        if (physicalFlags.bInfiniteMass) {
            attachedEntityMatrix = *m_matrix;
        }
        else {
            attachedEntityRotationMatrix.ResetOrientation();
            attachedEntityRotationMatrix.Rotate(m_vecAttachedEntityRotation);
            attachedEntityMatrix = attachedToEntityMatrix;
            attachedEntityMatrix *= attachedEntityRotationMatrix;
        }
        attachedEntityMatrix.GetPosition() = attachedToEntityMatrix.TransformPoint(m_vecAttachOffset);
    }
    SetMatrix(attachedEntityMatrix);

    if (GetIsTypeObject()) {
        if (GetIsStatic())
            SetIsStatic(false);
        physicalFlags.bAttachedToEntity = true;
        m_nFakePhysics = 0;
    }

    bool bUpdateSpeed = false;
    if (!m_pAttachedTo->GetIsTypeVehicle() || !this->GetIsTypeObject() && !this->GetIsTypeVehicle()) {
        if (m_nModelIndex == MODEL_SATCHEL && m_pAttachedTo->GetIsTypeObject() && !m_pAttachedTo->GetUsesCollision()) {
            DettachAutoAttachedEntity();
            SetUsesCollision(true);
            return;
        }
        bUpdateSpeed = true;
    }

    bool bDettachEntity = false;
    if (!bUpdateSpeed)
    {
        if (m_pAttachedTo->m_nModelIndex == MODEL_DUMPER) {
            int16 wMiscComponentAngle = attachedToAuto->m_wMiscComponentAngle;
            if (wMiscComponentAngle && wMiscComponentAngle != attachedToAuto->m_wMiscComponentAnglePrev) {
                bDettachEntity = true;
            }
            else if (m_fDamageIntensity > 0.0f) {
                if (m_pDamageEntity) {
                    if (m_pDamageEntity->GetIsTypeBuilding())
                        bDettachEntity = true;
                }
            }
        }
        else {
            if (m_pAttachedTo->m_nModelIndex != MODEL_FORKLIFT) {
                if (GetIsTypeVehicle()) {
                    CMatrix attachedToEntityMatrix = m_pAttachedTo->GetMatrix();
                    if (fabs(attachedToEntityMatrix.GetRight().z) > 0.707f || fabs(attachedToEntityMatrix.GetForward().z) > 0.707f) { // 0.707 == sin(DegreesToRadians(45))
                        DettachEntityFromEntity(0.0f, 0.0f, 1.0f, false);
                        return;
                    }
                }
                bUpdateSpeed = true;
            }
            else if (!attachedToAuto->m_wMiscComponentAngle && attachedToAuto->m_wMiscComponentAnglePrev
                || m_fDamageIntensity > 0.1f * m_fMass && m_pDamageEntity && m_pDamageEntity->GetIsTypeBuilding()) {
                bDettachEntity = true;
            }
        }
        if (!bUpdateSpeed && !bDettachEntity) {
            float fDamagedIntensity = m_pAttachedTo->m_fDamageIntensity;
            CMatrix* matrix = m_pAttachedTo->m_matrix;
            // Exe 0x547537-0x5475E0: every compare is `fcomp / test ah,0x41 (or 5) / jcc` and the detach arm is the ORDERED one, so a NaN operand
            // keeps the attachment. The previous `<=`/`>=` forms (true/false for NaN the other way round) detached on NaN (uncompiled)
            const bool bDetachUp  = fDamagedIntensity > 0.0f && m_pAttachedTo->GetUp().z < 0.1f;      // 0x54753D-0x54755B
            const bool bDetachFwd = fDamagedIntensity > 1.0f && m_pAttachedTo->GetForward().z > 0.87f; // 0x547561-0x547585
            if (!bDetachUp && !bDetachFwd) {
                float fDotProduct = DotProduct(&m_pAttachedTo->m_vecLastCollisionImpactVelocity, &matrix->GetUp());
                // 0x547587-0x5475E0: detach only if damage > 500 && dot < 0.7 && 0.09 > |moveSpeed|^2, all ordered
                if (!(fDamagedIntensity > 500.0f) || !(fDotProduct < 0.7f) || !(0.3f * 0.3f > m_pAttachedTo->m_vecMoveSpeed.SquaredMagnitude())) {
                    bUpdateSpeed = true;
                }
            }
        }
    }

    if (!bUpdateSpeed) {
        auto* attachedTo = m_pAttachedTo;
        DettachAutoAttachedEntity();
        if (!physicalFlags.bDisableCollisionForce) {
            float randomNumber = CGeneral::GetRandomNumberInRange(-1.0f, 1.0f);
            CMatrix& attachedToEntityMatrix = attachedTo->GetMatrix(); // todo: shadow var
            CVector randomRight = attachedToEntityMatrix.GetRight() * randomNumber;
            CVector randomForward = attachedToEntityMatrix.GetForward() * randomNumber;
            // 0x547677: the 1st force uses mass * 0.01f (0x858C58); 0x5476E1: the 2nd one up * (mass * 0.02f) (0x858B38), the scalar is computed first
            CVector force = (randomRight + randomForward) * (m_fMass * ExeRecip(100.0f));
            ApplyMoveForce(force);
            if (attachedToAuto->m_wMiscComponentAngle > attachedToAuto->m_wMiscComponentAnglePrev)
                ApplyMoveForce(attachedTo->GetMatrix().GetUp() * (m_fMass * ExeRecip(50.0f)));
        }
        return;
    }

    if (physicalFlags.bInfiniteMass) {
        CVector vecMoveSpeed = GetPosition() - m_vecAttachedEntityRotation;
        float fSquaredMagnitude = vecMoveSpeed.SquaredMagnitude();
        m_vecAttachedEntityRotation = GetPosition();
        if (fSquaredMagnitude > 4.0f)
            vecMoveSpeed *= 2.0f / sqrt(fSquaredMagnitude);

        // 0x5477F4-0x54780F: `fcomp 1.0 / test ah,0x41 / jne` keeps 1.0 only for an ordered 1.0 > timeStep (a NaN step is used as is) (uncompiled)
        const float fTimeStep = 1.0f > CTimer::GetTimeStep() ? 1.0f : CTimer::GetTimeStep();

        vecMoveSpeed *= 1.0f / fTimeStep;
        CVector vecMoveSpeedDifference = vecMoveSpeed - m_vecMoveSpeed;
        m_vecMoveSpeed = vecMoveSpeed;
        CVector vecForce = vecMoveSpeedDifference * m_fMass * -1.0f;
        CVector vecCenterOfMassMultiplied = GetMatrix().TransformVector(m_vecCentreOfMass);
        ApplyForce(vecForce, vecCenterOfMassMultiplied, true);
        if (m_pAttachedTo->GetIsTypeVehicle() || m_pAttachedTo->GetIsTypeObject()) {
            if (m_pAttachedTo->GetUsesCollision() && !m_pAttachedTo->physicalFlags.bDisableCollisionForce) {
                CVector vecDistance = (vecCenterOfMassMultiplied + GetPosition()) - m_pAttachedTo->GetPosition();
                m_pAttachedTo->ApplyForce(vecForce * -1.0f, vecDistance, true);
            }
            float fRotationInRadians = (float)(X87R(m_pAttachedTo->GetHeadingExt() - GetHeadingExt())); // 0x5479D9..0x547A09: FPATAN results stay unrounded, the subtraction rounds
            if (fRotationInRadians > PI)
                fRotationInRadians -= PI * 2;
            else if (fRotationInRadians < -PI)
                fRotationInRadians += PI * 2;
            fRotationInRadians = std::clamp(fRotationInRadians, -0.5f, 0.5f);
            m_vecTurnSpeed.z += fRotationInRadians * ExeRecip(100'000.0f) * m_fMass; // 0x547A67: fmul 1e-5f (0x8CD7DC), the port divided by 100000
        }
    }
    else {
        if (m_pAttachedTo->GetIsTypeVehicle() || m_pAttachedTo->GetIsTypeObject()) {
            m_vecMoveSpeed = m_pAttachedTo->GetSpeed(GetPosition() - m_pAttachedTo->GetPosition());
            m_vecTurnSpeed = m_pAttachedTo->m_vecTurnSpeed;
        }
    }
}

// 0x547B80
void CPhysical::ApplySpeed()
{
    PHY31("p.speed");
    auto* object = AsObject();
    float fOldTimeStep = CTimer::GetTimeStep();
    if (physicalFlags.bDisableZ) {
        if (physicalFlags.bApplyGravity) {
            if (fOldTimeStep * m_vecMoveSpeed.z + GetPosition().z < CWorld::SnookerTableMin.z) {
                GetPosition().z = CWorld::SnookerTableMin.z;
                ResetMoveSpeed();
                ResetTurnSpeed();
            }
            ApplyMoveSpeed();
            ApplyTurnSpeed();
            CTimer::UpdateTimeStep(fOldTimeStep);
            return;
        }

        float fTimeStepX = 1000.0f;
        float fTimeStepY = 1000.0f;
        float fNewPositionX = fOldTimeStep * m_vecMoveSpeed.x + GetPosition().x;
        // 0x547BB1..0x547C94: the max arm needs an ORDERED newPos > Max (`fcom / test ah,0x41 / jne`) and an ordered speed > 0 (`fcomp 0 / test ah,0x41 / jne`),
        // the min arm an ordered newPos < Min (`fcomp / test ah,5 / jp`) and an ordered speed < 0; any NaN falls through to "nothing" (the old `<=` / `>=` form took the arm for NaN)
        if (fNewPositionX > CWorld::SnookerTableMax.x && m_vecMoveSpeed.x > 0.0f) {
            fTimeStepX = (CWorld::SnookerTableMax.x - GetPosition().x) / m_vecMoveSpeed.x;
        } else if (fNewPositionX < CWorld::SnookerTableMin.x && m_vecMoveSpeed.x < 0.0f) {
            fTimeStepX = (CWorld::SnookerTableMin.x - GetPosition().x) / m_vecMoveSpeed.x;
        }

        float fNewPositionY = CTimer::GetTimeStep() * m_vecMoveSpeed.y + GetPosition().y;
        // 0x547CA4..0x547CF4: same ordered tests as the X axis
        if (fNewPositionY > CWorld::SnookerTableMax.y && m_vecMoveSpeed.y > 0.0f) {
            fTimeStepY = (CWorld::SnookerTableMax.y - GetPosition().y) / m_vecMoveSpeed.y;
        } else if (fNewPositionY < CWorld::SnookerTableMin.y && m_vecMoveSpeed.y < 0.0f) {
            fTimeStepY = (CWorld::SnookerTableMin.y - GetPosition().y) / m_vecMoveSpeed.y;
        }

        bool bTableWidthIsLessThanHeight = true;
        if (CWorld::SnookerTableMax.x - CWorld::SnookerTableMin.x < CWorld::SnookerTableMax.y - CWorld::SnookerTableMin.y)
            bTableWidthIsLessThanHeight = false;
        bool bApplyFriction = false;
        float fNormalX = 0.0f;
        float fNormalY = 0.0f;
        float fAbsoluteMoveSpeed = 0.0f;
        float fNewTimeStep = 0.0f;
        if (fTimeStepX < fTimeStepY && fTimeStepX < 1000.0f) {
            fNormalX = -1.0f;
            fAbsoluteMoveSpeed = fabs(m_vecMoveSpeed.x);
            if (!(m_vecMoveSpeed.x > 0.0f)) // 0x547D72..0x547D7D: fcomp 0 / test ah,0x41 / je skip: <= 0 OR NaN flips the normal
                fNormalX = 1.0f;
            CTimer::UpdateTimeStep(fTimeStepX);
            ApplyMoveSpeed();
            ApplyTurnSpeed();
            float fTableY = (CWorld::SnookerTableMin.y + CWorld::SnookerTableMax.y) * 0.5f;
            // 0x547DA0..0x547E0B: "pocket" (the else arm) iff an ORDERED Max.y-0.06 < y, or 0.06+Min.y > y, or (!bTable.. && tableY-0.06 < y < tableY+0.06); a NaN y bounces
            if (!(CWorld::SnookerTableMax.y - 0.06f < GetPosition().y
                  || 0.06f + CWorld::SnookerTableMin.y > GetPosition().y
                  || (!bTableWidthIsLessThanHeight && fTableY - 0.06f < GetPosition().y && GetPosition().y < fTableY + 0.06f))) {
                m_vecMoveSpeed.x = m_vecMoveSpeed.x * -1.0f;
                fNewTimeStep = fOldTimeStep - fTimeStepX;
            }
            else
            {
                physicalFlags.bApplyGravity = true;
                float fTimeStepMoveSpeedX = fOldTimeStep * m_vecMoveSpeed.x;
                if (!(fTimeStepMoveSpeedX > 0.03f)) { // 0x547E1D..0x547E28: fcom 0.03 / test ah,0x41 / jne -> the `<=` arm also for NaN
                    if (fTimeStepMoveSpeedX < -0.03f)
                        m_vecMoveSpeed.x = -(0.03f / fOldTimeStep);
                    fNewTimeStep = fOldTimeStep - fTimeStepX;
                }
                else {
                    m_vecMoveSpeed.x = 0.03f / fOldTimeStep;
                    fNewTimeStep = fOldTimeStep - fTimeStepX;
                }
            }
            bApplyFriction = true;
        }
        if (!bApplyFriction && fTimeStepY < 1000.0f) {
            fNormalY = -1.0f;
            fAbsoluteMoveSpeed = fabs(m_vecMoveSpeed.y);
            if (!(m_vecMoveSpeed.y > 0.0f)) // 0x547EB6..0x547EC1: fcomp 0 / test ah,0x41 / je skip: <= 0 OR NaN flips the normal
                fNormalY = 1.0f;
            CTimer::UpdateTimeStep(fTimeStepY);
            ApplyMoveSpeed();
            ApplyTurnSpeed();
            float fTableX = (CWorld::SnookerTableMin.x + CWorld::SnookerTableMax.x) * 0.5f;
            if (CWorld::SnookerTableMax.x - 0.06f < GetPosition().x
                || CWorld::SnookerTableMin.x + 0.06f > GetPosition().x
                || bTableWidthIsLessThanHeight &&  fTableX - 0.06f < GetPosition().x && GetPosition().x < fTableX + 0.06f) {
                physicalFlags.bApplyGravity = true;
                float fTimeStepMoveSpeedY = fOldTimeStep * m_vecMoveSpeed.y;
                if (!(fTimeStepMoveSpeedY > 0.03f)) { // 0x547F64..0x547F6F: fcom 0.03 / test ah,0x41 / jne -> the `<=` arm also for NaN
                    if (fTimeStepMoveSpeedY < -0.03f) {
                        m_vecMoveSpeed.y = -(0.03f / fOldTimeStep);
                    }
                }
                else
                {
                    m_vecMoveSpeed.y = 0.03f / fOldTimeStep;
                }
            }
            else {
                m_vecMoveSpeed.y = m_vecMoveSpeed.y * -1.0f;
            }
            fNewTimeStep = fOldTimeStep - fTimeStepY;
            bApplyFriction = true;
        }

        if (bApplyFriction) {
            CTimer::UpdateTimeStep(fNewTimeStep);
            if (fAbsoluteMoveSpeed > 0.0f) {
                float fRadius = CModelInfo::GetModelInfo(m_nModelIndex)->GetColModel()->GetBoundRadius();
                CVector thePosition = CVector(fNormalX * fRadius, fNormalY * fRadius, 0.0f);
                CColPoint colPoint{};
                colPoint.m_vecPoint = GetPosition() - thePosition;
                colPoint.m_vecNormal = CVector(fNormalX, fNormalY, 0.0f);
                ApplyFriction(10.0f * fAbsoluteMoveSpeed, colPoint);
                if (GetIsTypeObject())
                {
                    AudioEngine.ReportMissionAudioEvent(AE_SCRIPT_POOL_HIT_CUSHION, object);
                    object->m_nLastWeaponDamage = 4 * (object->m_nLastWeaponDamage == 0xFF) + WEAPON_RUNOVERBYCAR;
                }
            }
        }
        ApplyMoveSpeed();
        ApplyTurnSpeed();
        CTimer::UpdateTimeStep(fOldTimeStep);
        return;
    }

    if (!physicalFlags.bDisableMoveForce || !GetIsTypeObject() || !(object->m_fDoorStartAngle > -1000.0f)) { // 0x5480EF..0x548100: fcomp -1000 / test ah,0x41 / jne -> plain apply for <= -1000 AND NaN
        ApplyMoveSpeed();
        ApplyTurnSpeed();
        CTimer::UpdateTimeStep(fOldTimeStep);
        return;
    }

    float fDoorStartAngle = object->m_fDoorStartAngle;
    float fHeading = GetHeading();
    // 0x54812A..0x54816A: `fcomp heading / test ah,5 / jp` skips the subtraction for >= AND NaN, `test ah,0x41 / jne` skips the addition for <= AND NaN
    if (fDoorStartAngle + PI < fHeading) {
        fHeading -= PI * 2;
    } else if (fDoorStartAngle - PI > fHeading) {
        fHeading += PI * 2;
    }

    // The exe reads the 108 degree limit from a .data float (0x8CD7E8 = 0x3FF1463B), which is NOT bit-identical to DegreesToRadians(108.0f) (0x3FF14639)
    NOTSA_GLOBAL_LOCAL(DOOR_MAX_OPEN_ANGLE, 0x8CD7E8, (float), { 1.8849558f });
    float fNewTimeStep = -1000.0f;
    float fTheDoorAngle  = DOOR_MAX_OPEN_ANGLE + fDoorStartAngle;
    float fHeadingTimeStep = CTimer::GetTimeStep() * m_vecTurnSpeed.z + fHeading;
    // 0x548179..0x5481F2: the positive arm needs ordered tz > 0 (`fcomp 0 / test ah,0x41 / jne`) and ordered heading' > door+max (`fcomp / test ah,0x41 / jne`);
    // otherwise the negative arm needs ordered tz < 0 and heading' < door-max (`test ah,5 / jp` twice); a NaN in any of them leaves newTimeStep = -1000
    if (m_vecTurnSpeed.z > 0.0f && fHeadingTimeStep > DOOR_MAX_OPEN_ANGLE + fDoorStartAngle) {
        fNewTimeStep = (fTheDoorAngle - fHeading) / m_vecTurnSpeed.z;
    } else if (m_vecTurnSpeed.z < 0.0f) {
        const float fTheDoorAngleMin = fDoorStartAngle - DOOR_MAX_OPEN_ANGLE;
        if (fHeadingTimeStep < fTheDoorAngleMin)
            fNewTimeStep = (fTheDoorAngleMin - fHeading) / m_vecTurnSpeed.z;
    }
    if (-CTimer::GetTimeStep() <= fNewTimeStep) {
        CTimer::UpdateTimeStep(fNewTimeStep);
        ApplyTurnSpeed();
        m_vecTurnSpeed.z = -0.2f * m_vecTurnSpeed.z;
        CTimer::UpdateTimeStep(fOldTimeStep - fNewTimeStep);
        physicalFlags.bDoorHitEndStop = true;
    }
    ApplyMoveSpeed();
    ApplyTurnSpeed();
    CTimer::UpdateTimeStep(fOldTimeStep);
    if (object->objectFlags.bIsDoorMoving) {
        // 0x54826E..0x5482B5: CPlaceable::GetHeading (0x441DB0) returns the FPATAN result UNROUNDED in ST0; the wrap tests / adds round once (fadd / fsub at PC=24) and the final `fsub door`
        // rounds once more, the port rounded the heading to float first. `test ah,5 / jp` skips the +2PI for >= AND NaN, `test ah,0x41 / jne` skips the -2PI for <= AND NaN
        const double headingExt = GetHeadingExt();
        double       newHeadingExt = headingExt;
        if (X87R(headingExt + (double)PI) < (double)fDoorStartAngle) {
            newHeadingExt = X87R(headingExt + (double)(PI * 2));
        } else if (X87R(headingExt - (double)PI) > (double)fDoorStartAngle) {
            newHeadingExt = X87R(headingExt - (double)(PI * 2));
        }

        fHeading -= fDoorStartAngle;
        float fNewHeading = (float)X87R(newHeadingExt - (double)fDoorStartAngle);
        if (fabs(fHeading) < 0.001f)
            fHeading = 0.0f;
        if (fabs(fNewHeading) < 0.001f)
            fNewHeading = 0.0f;
        if (fHeading * fNewHeading < 0.0f)
            m_vecTurnSpeed.z = 0.0f;
    }
}

// 0x548320
void CPhysical::UnsetIsInSafePosition()
{
    m_vecMoveSpeed *= -1.0f;
    m_vecTurnSpeed *= -1.0f;
    ApplySpeed();
    m_vecMoveSpeed *= -1.0f;
    m_vecTurnSpeed *= -1.0f;
    SetIsInSafePosition(false);
}

// 0x5483D0
void CPhysical::ApplyFriction()
{
#ifdef NOTSA_STATEHASH
    const notsa::rr::Ped45Scope ped45("CPhysical::ApplyFriction", this); // BOOTLOG45 (log only)
#endif
    PHY31("p.fric0");
    if (physicalFlags.bDisableZ)
    {
        const CVector& vecPosition = GetPosition();
        float fSphereRadius = CModelInfo::GetModelInfo(m_nModelIndex)->GetColModel()->GetBoundRadius();
        CColPoint colPoint;
        colPoint.m_vecPoint.x = vecPosition.x - (0.0f * fSphereRadius);
        colPoint.m_vecPoint.y = vecPosition.y - (0.0f * fSphereRadius);
        colPoint.m_vecPoint.z = vecPosition.z - fSphereRadius;
        colPoint.m_vecNormal = CVector (0.0f, 0.0f, 1.0f);

        ApplyFriction(CTimer::GetTimeStep() * 0.001f, colPoint);
        m_vecTurnSpeed.z = (float)(X87R(x87::pow(X87W((x87d)0.98f), X87W((x87d)CTimer::GetTimeStep())) * (x87d)m_vecTurnSpeed.z)); // exe 0x5484A3: pow kept unrounded, the multiply rounds
    }

    m_vecMoveSpeed += m_vecFrictionMoveSpeed;
    m_vecTurnSpeed += m_vecFrictionTurnSpeed;
    ResetFrictionMoveSpeed();
    ResetFrictionTurnSpeed();

    auto* vehicle = AsVehicle();
    if (GetIsTypeVehicle() && vehicle->IsBike()
        && !physicalFlags.bCarriedByRope && GetStatus() == STATUS_ABANDONED
        && fabs(GetUp().z) < 0.707f
        && 0.05f * 0.05f > m_vecMoveSpeed.SquaredMagnitude() && 0.01f * 0.01f > m_vecTurnSpeed.SquaredMagnitude())
    {
        m_vecMoveSpeed *= (float)x87::pow(X87W((x87d)0.5f), X87W((x87d)CTimer::GetTimeStep())); // exe 0x5485BC: fstp dword (argument of CVector::operator*=)
    }
}

// 0x548680
bool CPhysical::ApplyCollision(CEntity* theEntity, CColPoint& colPoint, float& thisDamageIntensity, float& entityDamageIntensity)
{
    PHY31B("p.col2", theEntity, "pt,n,depth", colPoint.m_vecPoint.x, colPoint.m_vecPoint.y, colPoint.m_vecPoint.z, colPoint.m_vecNormal.x, colPoint.m_vecNormal.y, colPoint.m_vecNormal.z, colPoint.m_fDepth);
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLogMovPartner("applycol2", this, theEntity, "px,py,pz,nx,ny,nz,depth", { colPoint.m_vecPoint.x, colPoint.m_vecPoint.y, colPoint.m_vecPoint.z, colPoint.m_vecNormal.x, colPoint.m_vecNormal.y, colPoint.m_vecNormal.z, colPoint.m_fDepth }); // BOOTLOG158 (log only)
#endif
    COL29("col2", this, theEntity, &colPoint, &thisDamageIntensity, &entityDamageIntensity);
    auto* entity = theEntity->AsPhysical();
    auto* entityObject = entity->AsObject();
    auto* entityVehicle = entity->AsVehicle();

    auto* thisObject = AsObject();
    auto* thisPed = AsPed();
    auto* thisVehicle = AsVehicle();

    bool bThisPedIsStandingOnEntity = false;
    bool bEntityPedIsStandingOnThis = false;
    bool bEntityCollisionForceDisabled = false;

    float fThisMassFactor = 0.0f;
    float fEntityMassFactor = 1.0f;

    if (!entity->physicalFlags.bDisableTurnForce || physicalFlags.bDisableMoveForce)
    {
        fThisMassFactor = 2.0f;
        if (!physicalFlags.bMakeMassTwiceAsBig)
        {
            fThisMassFactor = 1.0f;
        }
    }
    else
    {
        fThisMassFactor = 10.0f;
        if (entity->GetIsTypePed() && entity->AsPed()->m_standingOnEntity == this)
        {
            bEntityPedIsStandingOnThis = true;
        }
    }

    if (physicalFlags.bDisableTurnForce)
    {
        if (GetIsTypePed() && thisPed->IsPlayer()
            && entity->GetIsTypeVehicle()
            && (entity->GetStatus() == STATUS_ABANDONED || entity->GetStatus() == STATUS_WRECKED || GetIsStuck()))
        {
            float fTheEntityMass = entity->m_fMass - 2000.0f;
            if (fTheEntityMass < 0.0f)
            {
                fTheEntityMass = 0.0f;
            }
            fEntityMassFactor = 1.0f / (fTheEntityMass * ExeRecip(5000.0f) + 1.0f);
        }
        else if (!entity->physicalFlags.bDisableMoveForce)
        {
            fEntityMassFactor = 10.0f;
        }
        if (GetIsTypePed() && thisPed->m_standingOnEntity == entity)
        {
            bThisPedIsStandingOnEntity = true;
            fEntityMassFactor = 10.0f;
        }
    }
    else if (GetIsTypeVehicle() && thisVehicle->m_pVehicleBeingTowed)
    {
        fEntityMassFactor = (thisVehicle->m_pVehicleBeingTowed->m_fMass + m_fMass) / m_fMass;
    }
    else
    {
        fEntityMassFactor = 2.0f;
        if (!entity->physicalFlags.bMakeMassTwiceAsBig)
        {
            fEntityMassFactor = 1.0f;
        }
    }

    if (entity->physicalFlags.bDisableCollisionForce && !entity->physicalFlags.bCollidable
        || entity->m_pAttachedTo && !entity->physicalFlags.bInfiniteMass)
    {
        bEntityCollisionForceDisabled = true;
        bThisPedIsStandingOnEntity = false;
    }

    CVector vecThisCentreOfMassMultiplied = GetMatrix().TransformVector(m_vecCentreOfMass);
    CVector vecEntityCentreOfMassMultiplied = entity->GetMatrix().TransformVector(entity->m_vecCentreOfMass);

    if (physicalFlags.bInfiniteMass)
    {
        vecThisCentreOfMassMultiplied = CVector(0.0f, 0.0f, 0.0f);
    }

    if (entity->physicalFlags.bInfiniteMass)
    {
        vecEntityCentreOfMassMultiplied = CVector(0.0f, 0.0f, 0.0f);
    }

    if (GetIsTypeVehicle() && entity->GetIsTypeObject()
        && entityObject->objectFlags.bIsLampPost
        || entity->GetIsTypeVehicle() && GetIsTypeObject() &&
        thisObject->objectFlags.bIsLampPost)
    {
        colPoint.m_vecNormal.z = 0.0f;
    }

    if (entity->GetIsStatic() && !bEntityCollisionForceDisabled)
    {
        if (physicalFlags.bDisableTurnForce)
        {
            float fThisSpeedDotProduct = DotProduct(m_vecMoveSpeed, colPoint.m_vecNormal);
            if (fThisSpeedDotProduct < 0.0f)
            {
                if (!entity->GetIsTypeObject())
                {
                    if (entity->physicalFlags.bDisableCollisionForce)
                    {
                        return ApplyCollision(entity, colPoint, thisDamageIntensity);
                    }

                    entity->SetIsStatic(false);
                }
                else
                {
                    thisDamageIntensity = -(fThisSpeedDotProduct * m_fMass);
                    entityDamageIntensity = thisDamageIntensity;

                    if (entity->physicalFlags.bDisableCollisionForce)
                    {
                        return ApplyCollision(entity, colPoint, thisDamageIntensity);
                    }

                    CObjectData* entityObjectInfo = entityObject->m_pObjectInfo;
                    if (entityObjectInfo->m_fUprootLimit >= 9999.0f || thisDamageIntensity <= entityObjectInfo->m_fUprootLimit)
                    {
                        return ApplyCollision(entity, colPoint, thisDamageIntensity);
                    }

                    if (CGlass::IsObjectGlass(entity))
                    {
                        CGlass::WindowRespondsToCollision(entity, thisDamageIntensity, m_vecMoveSpeed, colPoint.m_vecPoint, false);
                    }
                    else
                    {
                        if (!entity->physicalFlags.bDisableCollisionForce)
                        {
                            entity->SetIsStatic(false);
                            CWorld::Players[CWorld::PlayerInFocus].m_nHavocCaused += 2;
                            CStats::IncrementStat(STAT_COST_OF_PROPERTY_DAMAGED, static_cast<float>(CGeneral::GetRandomNumberInRange(30, 60)));
                        }
                    }
                }
            }
        }
        else
        {
            CVector vecDistanceToPointFromThis = colPoint.m_vecPoint - GetPosition();
            CVector vecThisSpeed = GetSpeed(vecDistanceToPointFromThis);

            if (physicalFlags.bAddMovingCollisionSpeed && GetIsTypeVehicle() && colPoint.m_nSurfaceTypeA == SURFACE_CAR_MOVINGCOMPONENT)
                vecThisSpeed += thisVehicle->AddMovingCollisionSpeed(vecDistanceToPointFromThis);

            float fThisSpeedDotProduct = DotProduct(vecThisSpeed, colPoint.m_vecNormal);
            if (fThisSpeedDotProduct < 0.0f)
            {
                if (!entity->GetIsTypeObject())
                {
                    if (entity->physicalFlags.bDisableCollisionForce)
                    {
                        return ApplyCollision(entity, colPoint, thisDamageIntensity);
                    }

                    entity->SetIsStatic(false);
                    CWorld::Players[CWorld::PlayerInFocus].m_nHavocCaused += 2;
                    CStats::IncrementStat(STAT_COST_OF_PROPERTY_DAMAGED, static_cast<float>(CGeneral::GetRandomNumberInRange(30, 60)));
                }
                else
                {
                    CVector vecThisDifference = (vecDistanceToPointFromThis - vecThisCentreOfMassMultiplied);
                    CVector vecThisCrossProduct = CrossProduct(vecThisDifference, colPoint.m_vecNormal);
                    float squaredMagnitude = vecThisCrossProduct.SquaredMagnitude();
                    float fThisCollisionMass = 1.0f / (squaredMagnitude / m_fTurnMass + 1.0f / m_fMass);
                    if (!GetHasHitWall())
                    {
                        thisDamageIntensity = -((m_fElasticity + 1.0f) * fThisCollisionMass * fThisSpeedDotProduct);
                    }
                    else
                    {
                        thisDamageIntensity = fThisCollisionMass * fThisSpeedDotProduct * -1.0f;
                    }

                    entityDamageIntensity = thisDamageIntensity;

                    CObjectData* entityObjectInfo = entityObject->m_pObjectInfo;

                    float fObjectDamageMultiplier = 1.0f;
                    if (GetIsTypeVehicle() && thisVehicle->IsSubBike())
                    {
                        fObjectDamageMultiplier = 3.0f;
                    }

                    if (entityObject->m_nColDamageEffect)
                    {
                        float fObjectDamage = fObjectDamageMultiplier * thisDamageIntensity;
                        if (fObjectDamage > 20.0f)
                        {
                            entityObject->ObjectDamage(fObjectDamage, &colPoint.m_vecPoint, &colPoint.m_vecNormal, this, WEAPON_UNIDENTIFIED);
                            if (!entity->GetUsesCollision())
                            {
                                if (!physicalFlags.bDisableCollisionForce)
                                {
                                    float fColDamageMultiplier = entityObjectInfo->m_fColDamageMultiplier;
                                    float fCollisionDamage = fColDamageMultiplier + fColDamageMultiplier;
                                    CVector vecMoveForce = ExeDivide(colPoint.m_vecNormal * thisDamageIntensity, fCollisionDamage); // 0x548E07: call 0x4119D0
                                    ApplyForce(vecMoveForce, vecDistanceToPointFromThis, true);
                                }

                                float fDamageIntensityMultiplier = entityObjectInfo->m_fColDamageMultiplier / fThisCollisionMass;
                                float fCollisionImpact1 = fDamageIntensityMultiplier * thisDamageIntensity + fDamageIntensityMultiplier * thisDamageIntensity;

                                AudioEngine.ReportCollision(
                                    this,
                                    entity,
                                    colPoint.m_nSurfaceTypeA,
                                    colPoint.m_nSurfaceTypeB,
                                    colPoint.m_vecPoint,
                                    &colPoint.m_vecNormal,
                                    fCollisionImpact1,
                                    1.0f,
                                    false,
                                    false
                                );
                                return false;
                            }
                        }
                    }
                    if (entity->physicalFlags.bDisableCollisionForce || entityObjectInfo->m_fUprootLimit >= 9999.0f
                        || thisDamageIntensity <= entityObjectInfo->m_fUprootLimit && (!GetIsStuck() || !GetHasHitWall()))
                    {
                        if (CGlass::IsObjectGlass(entity))
                        {
                            CGlass::WindowRespondsToSoftCollision(entityObject, thisDamageIntensity);
                        }
                        return ApplyCollision(entity, colPoint, thisDamageIntensity);
                    }

                    if (CGlass::IsObjectGlass(entity))
                    {
                        CGlass::WindowRespondsToCollision(entity, thisDamageIntensity, m_vecMoveSpeed, colPoint.m_vecPoint, false);
                    }
                    else
                    {
                        entity->SetIsStatic(false);
                    }

                    int32 entityModelIndex = entity->m_nModelIndex;
                    if (entityModelIndex != ModelIndices::MI_FIRE_HYDRANT || entityObject->objectFlags.bIsExploded)
                    {
                        if (entityModelIndex != ModelIndices::MI_PARKINGMETER && entityModelIndex != ModelIndices::MI_PARKINGMETER2 || entityObject->objectFlags.bIsExploded) {
                            if (!entity->GetIsTypeObject() || entityObjectInfo->m_bCausesExplosion) {
                                // nothing
                            } else {
                                entityObject->objectFlags.bIsExploded = true;
                            }
                        } else {
                            CPickups::CreateSomeMoney(entity->GetPosition(), CGeneral::GetRandomNumber() % 100);
                            entityObject->objectFlags.bIsExploded = true;
                        }
                    }
                    else
                    {
                        g_fx.TriggerWaterHydrant(entity->GetPosition());
                        entityObject->objectFlags.bIsExploded = true;
                    }

                    if (!physicalFlags.bDisableCollisionForce && entityObjectInfo->m_fUprootLimit > 200.0f)
                    {
                        CVector vecMoveForce = (colPoint.m_vecNormal * 0.2f) * thisDamageIntensity;
                        ApplyForce(vecMoveForce, vecDistanceToPointFromThis, true);
                    }
                }
            }
        }

        if (entity->GetIsStatic())
        {
            return false;
        }
        if (!entity->physicalFlags.bDisableCollisionForce)
        {
            entity->AddToMovingList();
        }
    }

    if (physicalFlags.bDisableTurnForce)
    {
        if (entity->physicalFlags.bDisableTurnForce)
        {
            bool bApplyEntityCollisionForce = true;
            float fThisMass = m_fMass;
            float fEntityMass = entity->m_fMass;
            float fThisSpeedDotProduct = DotProduct(m_vecMoveSpeed, colPoint.m_vecNormal);
            float fEntitySpeedDotProduct = DotProduct(entity->m_vecMoveSpeed, colPoint.m_vecNormal);
            float fMoveSpeed = 0.0f;
            if (physicalFlags.bDisableCollisionForce || physicalFlags.bDontApplySpeed)
            {
                fMoveSpeed = fThisSpeedDotProduct;
            }
            else
            {
                if (entity->physicalFlags.bDisableCollisionForce || entity->physicalFlags.bDontApplySpeed)
                {
                    fMoveSpeed = fEntitySpeedDotProduct;
                    bApplyEntityCollisionForce = false;
                }
                else
                {
                    if (!thisPed->bPushOtherPeds)
                    {
                        if (fEntitySpeedDotProduct >= 0.0f) {
                            fMoveSpeed = 0.0f;
                        } else {
                            fMoveSpeed = fEntitySpeedDotProduct;
                        }

                        bApplyEntityCollisionForce = false;
                    } else {
                        fMoveSpeed = (fThisMass * fThisSpeedDotProduct * 4.0f + fEntityMass * fEntitySpeedDotProduct) / (fThisMass * 4.0f + fEntityMass);
                    }
                }
            }

            float fThisMoveSpeedDifference = fThisSpeedDotProduct - fMoveSpeed;
            if (fThisMoveSpeedDifference >= 0.0f) {
                return false;
            }

            float fThisMoveSpeedElasticity = 0.0f;
            float fTheElasticity = (entity->m_fElasticity + m_fElasticity) * 0.5f;
            if (GetHasHitWall()) {
                fThisMoveSpeedElasticity = fMoveSpeed;
            } else {
                fThisMoveSpeedElasticity = fMoveSpeed - fTheElasticity * fThisMoveSpeedDifference;
            }

            thisDamageIntensity = (fThisMoveSpeedElasticity - fThisSpeedDotProduct) * fThisMass;

            CVector vecThisMoveForce = colPoint.m_vecNormal * thisDamageIntensity;
            if (!physicalFlags.bDisableCollisionForce && !physicalFlags.bDontApplySpeed)
            {
                ApplyMoveForce(vecThisMoveForce);

                float fCollisionImpact1 = thisDamageIntensity / fThisMass;
                AudioEngine.ReportCollision(this, entity, colPoint.m_nSurfaceTypeA, colPoint.m_nSurfaceTypeB, colPoint.m_vecPoint, &colPoint.m_vecNormal, fCollisionImpact1, 1.0f, false, false);
            }

            if (bApplyEntityCollisionForce)
            {
                float fEntityMoveSpeedElasticity = 0.0f;
                if (entity->GetHasHitWall()) {
                    fEntityMoveSpeedElasticity = fMoveSpeed;
                } else {
                    fEntityMoveSpeedElasticity = fMoveSpeed - (fEntitySpeedDotProduct - fMoveSpeed) * fTheElasticity;
                }

                entityDamageIntensity = -((fEntityMoveSpeedElasticity - fEntitySpeedDotProduct) * fEntityMass);


                CVector vecEntityMoveForce = colPoint.m_vecNormal * entityDamageIntensity * -1.0f;
                if (!entity->physicalFlags.bDisableCollisionForce && !entity->physicalFlags.bDontApplySpeed)
                {
                    if (entity->GetIsInSafePosition())
                    {
                        entity->UnsetIsInSafePosition();
                    }

                    entity->ApplyMoveForce(vecEntityMoveForce);

                    float fCollisionImpact1 = entityDamageIntensity / fEntityMass;
                    AudioEngine.ReportCollision(
                        entity,
                        this,
                        colPoint.m_nSurfaceTypeB,
                        colPoint.m_nSurfaceTypeA,
                        colPoint.m_vecPoint,
                        &colPoint.m_vecNormal,
                        fCollisionImpact1,
                        1.0f,
                        false,
                        false
                    );
                }
            }
            return true;
        }
    }

    if (physicalFlags.bDisableTurnForce)
    {
        CVector vecDistanceToPoint = colPoint.m_vecPoint - entity->GetPosition();
        CVector vecEntitySpeed = entity->GetSpeed(vecDistanceToPoint);

        if (!entity->physicalFlags.bAddMovingCollisionSpeed || !entity->GetIsTypeVehicle() || colPoint.m_nSurfaceTypeB != SURFACE_CAR_MOVINGCOMPONENT) { // 0x54934F: the type test is on the entity ([esi+0x36])
            // nothing
        } else {
            vecEntitySpeed += entityVehicle->AddMovingCollisionSpeed(vecDistanceToPoint);
        }

        float fThisSpeedDotProduct = DotProduct(m_vecMoveSpeed, colPoint.m_vecNormal);
        float fEntitySpeedDotProduct = DotProduct(vecEntitySpeed, colPoint.m_vecNormal);

        float fThisMass = fThisMassFactor * m_fMass;

        CVector vecEntityDifference = (vecDistanceToPoint - vecEntityCentreOfMassMultiplied);
        CVector vecEntityCrossProduct = CrossProduct(vecEntityDifference, colPoint.m_vecNormal);
        float squaredMagnitude = vecEntityCrossProduct.SquaredMagnitude();
        float fEntityCollisionMass = 0.0f;
        if (entity->physicalFlags.bDisableMoveForce) {
            fEntityCollisionMass = squaredMagnitude / (fEntityMassFactor * entity->m_fTurnMass);
        } else {
            fEntityCollisionMass = squaredMagnitude / (fEntityMassFactor * entity->m_fTurnMass) + 1.0f / (fEntityMassFactor * entity->m_fMass);
        }

        fEntityCollisionMass = 1.0f / fEntityCollisionMass;

        float fMoveSpeed = 0.0f;
        if (bEntityCollisionForceDisabled) {
            fMoveSpeed = fEntitySpeedDotProduct;
        } else {
            fMoveSpeed = (fEntityCollisionMass * fEntitySpeedDotProduct + fThisMass * fThisSpeedDotProduct) / (fEntityCollisionMass + fThisMass);
        }

        float fThisMoveSpeedDifference = fThisSpeedDotProduct - fMoveSpeed;
        if (fThisMoveSpeedDifference < 0.0f)
        {
            float fThisMoveSpeedElasticity = 0.0f;
            float fEntityMoveSpeedElasticity = 0.0f;

            float fTheElasticity = (entity->m_fElasticity + m_fElasticity) * 0.5f;
            if (GetHasHitWall()) {
                fThisMoveSpeedElasticity = fMoveSpeed;
            } else {
                fThisMoveSpeedElasticity = fMoveSpeed - fTheElasticity * fThisMoveSpeedDifference;
            }

            if (entity->GetHasHitWall()) {
                fEntityMoveSpeedElasticity = fMoveSpeed;
            } else {
                fEntityMoveSpeedElasticity = fMoveSpeed - (fEntitySpeedDotProduct - fMoveSpeed) * fTheElasticity;
            }

            thisDamageIntensity = (fThisMoveSpeedElasticity - fThisSpeedDotProduct) * fThisMass;
            entityDamageIntensity = -((fEntityMoveSpeedElasticity - fEntitySpeedDotProduct) * fEntityCollisionMass);

            CVector vecThisMoveForce = (thisDamageIntensity / fThisMassFactor) * colPoint.m_vecNormal;
            CVector vecEntityMoveForce = (colPoint.m_vecNormal * (entityDamageIntensity / fEntityMassFactor) * -1.0f);

            if (!physicalFlags.bDisableCollisionForce)
            {
                if (vecThisMoveForce.z < 0.0f)
                {
                    vecThisMoveForce.z = 0.0f;
                }
                if (bThisPedIsStandingOnEntity)
                {
                    vecThisMoveForce.x += vecThisMoveForce.x;
                    vecThisMoveForce.y += vecThisMoveForce.y;
                }

                ApplyMoveForce(vecThisMoveForce);
            }
            if (!entity->physicalFlags.bDisableCollisionForce && !bThisPedIsStandingOnEntity)
            {
                if (entity->GetIsInSafePosition())
                {
                    entity->UnsetIsInSafePosition();
                }
                entity->ApplyForce(vecEntityMoveForce, vecDistanceToPoint, true);
            }

            float fCollisionImpact1 = thisDamageIntensity / fThisMass;
            AudioEngine.ReportCollision(this, entity, colPoint.m_nSurfaceTypeA, colPoint.m_nSurfaceTypeB, colPoint.m_vecPoint, &colPoint.m_vecNormal, fCollisionImpact1, 1.0f, false, false);

            fCollisionImpact1 = entityDamageIntensity / fEntityCollisionMass;
            AudioEngine.ReportCollision(entity, this, colPoint.m_nSurfaceTypeB, colPoint.m_nSurfaceTypeA, colPoint.m_vecPoint, &colPoint.m_vecNormal, fCollisionImpact1, 1.0f, false, false);
            return true;
        }
        return false;
    }

    if (entity->physicalFlags.bDisableTurnForce)
    {
        CVector vecDistanceToPointFromThis = colPoint.m_vecPoint - GetPosition();
        CVector vecThisSpeed = GetSpeed(vecDistanceToPointFromThis);

        if (physicalFlags.bAddMovingCollisionSpeed && GetIsTypeVehicle() && colPoint.m_nSurfaceTypeA == SURFACE_CAR_MOVINGCOMPONENT) // 0x549751: tests the flag set (the port negated it)
            vecThisSpeed += thisVehicle->AddMovingCollisionSpeed(vecDistanceToPointFromThis);

        float fThisSpeedDotProduct = DotProduct(vecThisSpeed, colPoint.m_vecNormal);
        float fEntitySpeedDotProduct = DotProduct(entity->m_vecMoveSpeed, colPoint.m_vecNormal);

        CVector vecThisDifference = (vecDistanceToPointFromThis - vecThisCentreOfMassMultiplied);
        CVector vecThisCrossProduct = CrossProduct(vecThisDifference, colPoint.m_vecNormal);
        float squaredMagnitude = vecThisCrossProduct.SquaredMagnitude();
        float fThisCollisionMass = 0.0f;
        if (physicalFlags.bDisableMoveForce)
        {
            fThisCollisionMass = squaredMagnitude / (fThisMassFactor * m_fTurnMass);
        }
        else
        {
            fThisCollisionMass = squaredMagnitude / (fThisMassFactor * m_fTurnMass) + 1.0f / (fThisMassFactor * m_fMass);
        }

        fThisCollisionMass = 1.0f / fThisCollisionMass;

        float fEntityMass = fEntityMassFactor * entity->m_fMass;
        float fMoveSpeed = (fEntityMass * fEntitySpeedDotProduct + fThisCollisionMass * fThisSpeedDotProduct) / (fEntityMass + fThisCollisionMass);
        float fThisMoveSpeedDifference = fThisSpeedDotProduct - fMoveSpeed;
        if (fThisMoveSpeedDifference >= 0.0f)
        {
            return false;
        }

        float fThisMoveSpeedElasticity = 0.0f;
        float fEntityMoveSpeedElasticity = 0.0f;

        float fTheElasticity = (entity->m_fElasticity + m_fElasticity) * 0.5f;
        if (GetHasHitWall())
        {
            fThisMoveSpeedElasticity = fMoveSpeed;
        }
        else
        {
            fThisMoveSpeedElasticity = fMoveSpeed - fTheElasticity * fThisMoveSpeedDifference;
        }

        if (entity->GetHasHitWall())
        {
            fEntityMoveSpeedElasticity = fMoveSpeed;
        }
        else
        {
            fEntityMoveSpeedElasticity = fMoveSpeed - (fEntitySpeedDotProduct - fMoveSpeed) * fTheElasticity;
        }

        thisDamageIntensity = (fThisMoveSpeedElasticity - fThisSpeedDotProduct) * fThisCollisionMass;
        entityDamageIntensity = -((fEntityMoveSpeedElasticity - fEntitySpeedDotProduct) * fEntityMass);

        CVector vecThisMoveForce = colPoint.m_vecNormal * (thisDamageIntensity / fThisMassFactor);
        CVector vecEntityMoveForce = colPoint.m_vecNormal * (entityDamageIntensity / fEntityMassFactor) * -1.0f;

        if (!physicalFlags.bDisableCollisionForce && !bEntityPedIsStandingOnThis)
        {
            if (vecThisMoveForce.z < 0.0f)
            {
                vecThisMoveForce.z = 0.0f;
            }
            ApplyForce(vecThisMoveForce, vecDistanceToPointFromThis, true);
        }

        if (!entity->physicalFlags.bDisableCollisionForce)
        {
            if (vecEntityMoveForce.z < 0.0f)
            {
                vecEntityMoveForce.z = 0.0f;
                if (fabs(fThisSpeedDotProduct) < 0.01) // 0x549A48: fcomp qword 0.01 (8-byte constant, not 0.01f)
                {
                    vecEntityMoveForce.x *= 0.5f;
                    vecEntityMoveForce.y *= 0.5f;
                    vecEntityMoveForce.z  = 0.0f;
                }
            }
            if (bEntityPedIsStandingOnThis)
            {
                vecEntityMoveForce.x += vecEntityMoveForce.x;
                vecEntityMoveForce.y += vecEntityMoveForce.y;
            }
            if (entity->GetIsInSafePosition())
            {
                entity->UnsetIsInSafePosition();
            }

            entity->ApplyMoveForce(vecEntityMoveForce);
        }

        float fCollisionImpact1 = thisDamageIntensity / fThisCollisionMass;
        AudioEngine.ReportCollision(this, entity, colPoint.m_nSurfaceTypeA, colPoint.m_nSurfaceTypeB, colPoint.m_vecPoint, &colPoint.m_vecNormal, fCollisionImpact1, 1.0f, false, false);

        fCollisionImpact1 = entityDamageIntensity / fEntityMass;
        AudioEngine.ReportCollision(entity, this, colPoint.m_nSurfaceTypeB, colPoint.m_nSurfaceTypeA, colPoint.m_vecPoint, &colPoint.m_vecNormal, fCollisionImpact1, 1.0f, false, false);
    }
    else
    {
        CVector vecDistanceToPointFromThis = colPoint.m_vecPoint - GetPosition();
        CVector vecThisSpeed = GetSpeed(vecDistanceToPointFromThis);

        if (physicalFlags.bAddMovingCollisionSpeed && GetIsTypeVehicle() && colPoint.m_nSurfaceTypeA == SURFACE_CAR_MOVINGCOMPONENT)
            vecThisSpeed += thisVehicle->AddMovingCollisionSpeed(vecDistanceToPointFromThis);

        CVector vecDistanceToPoint = colPoint.m_vecPoint - entity->GetPosition();
        CVector vecEntitySpeed = entity->GetSpeed(vecDistanceToPoint);

        if (entity->physicalFlags.bAddMovingCollisionSpeed && entity->GetIsTypeVehicle() && colPoint.m_nSurfaceTypeB == SURFACE_CAR_MOVINGCOMPONENT)
            vecEntitySpeed += entityVehicle->AddMovingCollisionSpeed(vecDistanceToPoint);

        float fThisSpeedDotProduct = DotProduct(vecThisSpeed, colPoint.m_vecNormal);
        float fEntitySpeedDotProduct = DotProduct(vecEntitySpeed, colPoint.m_vecNormal);

        CVector vecThisDifference = (vecDistanceToPointFromThis - vecThisCentreOfMassMultiplied);
        CVector vecThisCrossProduct = CrossProduct(vecThisDifference, colPoint.m_vecNormal);
        float squaredMagnitude = vecThisCrossProduct.SquaredMagnitude();

        float fThisCollisionMass = 0.0f;
        if (physicalFlags.bDisableMoveForce)
        {
            fThisCollisionMass = squaredMagnitude / (fThisMassFactor * m_fTurnMass);
        }
        else
        {
            fThisCollisionMass = squaredMagnitude / (fThisMassFactor * m_fTurnMass) + 1.0f / (fThisMassFactor * m_fMass);
        }

        fThisCollisionMass = 1.0f / fThisCollisionMass;

        CVector vecEntityDifference = (vecDistanceToPoint - vecEntityCentreOfMassMultiplied);
        CVector vecEntityCrossProduct = CrossProduct(vecEntityDifference, colPoint.m_vecNormal);
        squaredMagnitude = vecEntityCrossProduct.SquaredMagnitude();

        float fEntityCollisionMass = 0.0f;
        if (entity->physicalFlags.bDisableMoveForce)
        {
            fEntityCollisionMass = squaredMagnitude / (fEntityMassFactor * entity->m_fTurnMass);
        }
        else
        {
            fEntityCollisionMass = squaredMagnitude / (fEntityMassFactor * entity->m_fTurnMass) + 1.0f / (fEntityMassFactor * entity->m_fMass);
        }

        fEntityCollisionMass = 1.0f / fEntityCollisionMass;

        float fMoveSpeed = (fEntityCollisionMass * fEntitySpeedDotProduct + fThisCollisionMass * fThisSpeedDotProduct) / (fEntityCollisionMass + fThisCollisionMass);
        float fThisMoveSpeedDifference = fThisSpeedDotProduct - fMoveSpeed;
        if (fThisMoveSpeedDifference >= 0.0f)
        {
            return false;
        }

        float fThisMoveSpeedElasticity = 0.0f;
        float fEntityMoveSpeedElasticity = 0.0f;
        float fTheElasticity = (entity->m_fElasticity + m_fElasticity) * 0.5f;
        if (GetHasHitWall())
        {
            fThisMoveSpeedElasticity = fMoveSpeed;
        }
        else
        {
            fThisMoveSpeedElasticity = fMoveSpeed - fTheElasticity * fThisMoveSpeedDifference;
        }

        if (entity->GetHasHitWall())
        {
            fEntityMoveSpeedElasticity = fMoveSpeed;
        }
        else
        {
            fEntityMoveSpeedElasticity = fMoveSpeed - (fEntitySpeedDotProduct - fMoveSpeed) * fTheElasticity;
        }

        thisDamageIntensity = (fThisMoveSpeedElasticity - fThisSpeedDotProduct) * fThisCollisionMass;
        entityDamageIntensity = -((fEntityMoveSpeedElasticity - fEntitySpeedDotProduct) * fEntityCollisionMass);

        CVector vecThisMoveForce = colPoint.m_vecNormal * (thisDamageIntensity / fThisMassFactor);
        CVector vecEntityMoveForce = colPoint.m_vecNormal * (entityDamageIntensity / fEntityMassFactor) * -1.0f;

        if (GetIsTypeVehicle() && !GetHasHitWall() && !physicalFlags.bDisableCollisionForce)
        {
            if (colPoint.m_vecNormal.z < 0.7f)
            {
                vecThisMoveForce.z *= 0.3f;
            }

            if (!GetStatus())
            {
                vecDistanceToPointFromThis *= 0.8f;
            }

            if (CWorld::bNoMoreCollisionTorque)
            {
                CVector vecFrictionForce = vecThisMoveForce * -0.3f;
                ApplyFrictionForce(vecFrictionForce, vecDistanceToPointFromThis);
            }
        }

        if (entity->GetIsTypeVehicle() && !entity->GetHasHitWall() && !entity->physicalFlags.bDisableCollisionForce)
        {
            if ((colPoint.m_vecNormal.z * -1.0f) < 0.7f)
            {
                vecEntityMoveForce.z *= 0.3f;
            }

            if (!entity->GetStatus())
            {
                vecDistanceToPoint *= 0.8f;
            }

            if (CWorld::bNoMoreCollisionTorque)
            {
                CVector vecFrictionForce = vecEntityMoveForce * -0.3f;
                entity->ApplyFrictionForce(vecFrictionForce, vecDistanceToPoint);
            }
        }

        if (CCheat::IsActive(CHEAT_CARS_FLOAT_AWAY_WHEN_HIT))
        {
            if (FindPlayerVehicle() == thisVehicle
                && entity->GetIsTypeVehicle() && entityVehicle->GetCreatedBy() != MISSION_VEHICLE)
            {
                entity->physicalFlags.bApplyGravity = false;
            }
            if (FindPlayerVehicle() == entityVehicle
                && GetIsTypeVehicle()
                && thisVehicle->GetCreatedBy() != MISSION_VEHICLE)
            {
                physicalFlags.bApplyGravity = false;
            }
        }

        if (!physicalFlags.bDisableCollisionForce)
        {
            ApplyForce(vecThisMoveForce, vecDistanceToPointFromThis, true);
        }

        if (!entity->physicalFlags.bDisableCollisionForce)
        {
            if (entity->GetIsInSafePosition())
            {
                entity->UnsetIsInSafePosition();
            }
            entity->ApplyForce(vecEntityMoveForce, vecDistanceToPoint, true);
        }

        float fCollisionImpact1 = thisDamageIntensity / fThisCollisionMass;
        AudioEngine.ReportCollision(this, entity, colPoint.m_nSurfaceTypeA, colPoint.m_nSurfaceTypeB, colPoint.m_vecPoint, &colPoint.m_vecNormal, fCollisionImpact1, 1.0f, false, false);

        fCollisionImpact1 = entityDamageIntensity / fEntityCollisionMass;
        AudioEngine.ReportCollision(entity, this, colPoint.m_nSurfaceTypeB, colPoint.m_nSurfaceTypeA, colPoint.m_vecPoint, &colPoint.m_vecNormal, fCollisionImpact1, 1.0f, false, false);
    }
    return true;
}

// 0x54A2C0
bool CPhysical::ApplySoftCollision(CPhysical* physical, CColPoint& colPoint, float& thisDamageIntensity, float& entityDamageIntensity)
{
    PHY31B("p.soft2", physical, "pt,n,depth", colPoint.m_vecPoint.x, colPoint.m_vecPoint.y, colPoint.m_vecPoint.z, colPoint.m_vecNormal.x, colPoint.m_vecNormal.y, colPoint.m_vecNormal.z, colPoint.m_fDepth);
    COL29("soft2", this, physical, &colPoint, &thisDamageIntensity, &entityDamageIntensity);
    auto* entityObject = physical->AsObject();
    auto* entityPed = physical->AsPed();
    auto* entityVehicle = physical->AsVehicle();

    auto* thisObject = AsObject();
    auto* thisPed = AsPed();
    auto* thisVehicle = AsVehicle();

    bool bEntityPedIsStandingOnThis = false;
    bool bThisPedIsStandingOnEntity = false;
    bool bEntityCollisionForceDisabled = false;

    float fThisMassFactor = 0.0f;
    float fEntityMassFactor = 0.0f;
    if (!physical->physicalFlags.bDisableTurnForce || physicalFlags.bDisableMoveForce || physicalFlags.bInfiniteMass)
    {
        fThisMassFactor = 2.0f;
        if (!physicalFlags.bMakeMassTwiceAsBig)
        {
            fThisMassFactor = 1.0f;
        }
    }
    else
    {
        fThisMassFactor = 10.0f;
        if (entityPed->m_standingOnEntity == this) // BUG: Game should be checking if entity is ped or not.
        {
            bEntityPedIsStandingOnThis = true;
        }
    }
    if (!physicalFlags.bDisableTurnForce || physical->physicalFlags.bDisableMoveForce || physical->physicalFlags.bInfiniteMass)
    {
        fEntityMassFactor = 2.0f;
        if (!physical->physicalFlags.bMakeMassTwiceAsBig)
        {
            fEntityMassFactor = 1.0f;
        }
    }
    else
    {
        if (GetIsTypePed() && thisPed->IsPlayer()
            && physical->GetIsTypeVehicle()
            && (physical->GetStatus() == STATUS_ABANDONED || physical->GetStatus() == STATUS_WRECKED || GetIsStuck()))
        {
            float fTheEntityMass = physical->m_fMass - 2000.0f;
            if (fTheEntityMass < 0.0f)
            {
                fTheEntityMass = 0.0f;
            }
            fEntityMassFactor = 1.0f / (fTheEntityMass * 0.0002f + 1.0f);
        }
        else
        {
            fEntityMassFactor = 10.0f;
        }
        if (GetIsTypePed() && thisPed->m_standingOnEntity == physical)
        {
            bThisPedIsStandingOnEntity = true;
        }
    }

    if (physical->physicalFlags.bDisableCollisionForce && !physical->physicalFlags.bCollidable)
    {
        bEntityCollisionForceDisabled = true;
        bThisPedIsStandingOnEntity = false;
    }

    CVector vecThisCentreOfMassMultiplied = GetMatrix().TransformVector(m_vecCentreOfMass);
    CVector vecEntityCentreOfMassMultiplied = physical->GetMatrix().TransformVector(physical->m_vecCentreOfMass);

    if (physicalFlags.bInfiniteMass)
    {
        vecThisCentreOfMassMultiplied = CVector(0.0f, 0.0f, 0.0f);
    }
    if (physical->physicalFlags.bInfiniteMass)
    {
        vecEntityCentreOfMassMultiplied = CVector(0.0f, 0.0f, 0.0f);
    }

    bool bApplyCollisionWithElasticity = false;
    if (!physical->GetIsStatic() || bEntityCollisionForceDisabled)
    {
        bApplyCollisionWithElasticity = true;
    }
    else
    {
        if (physicalFlags.bDisableTurnForce)
        {
            return ApplySoftCollision(physical, colPoint, thisDamageIntensity);
        }
    }

    CVector vecDistanceToPointFromThis = colPoint.m_vecPoint - GetPosition();
    CVector vecThisSpeed = GetSpeed(vecDistanceToPointFromThis);

    float fThisSpeedDotProduct = DotProduct(vecThisSpeed, colPoint.m_vecNormal);
    if (!bApplyCollisionWithElasticity && fThisSpeedDotProduct < 0.0f)
    {
        if (!physical->GetIsTypeObject())
        {
            if (!physical->physicalFlags.bDisableCollisionForce)
            {
                physical->SetIsStatic(false);
                CWorld::Players[CWorld::PlayerInFocus].m_nHavocCaused += 2;
                CStats::IncrementStat(STAT_COST_OF_PROPERTY_DAMAGED, static_cast<float>(CGeneral::GetRandomNumberInRange(30, 60)));
            }
        }
        else
        {
            CVector vecThisDifference = (vecDistanceToPointFromThis - vecThisCentreOfMassMultiplied);
            CVector vecThisCrossProduct = CrossProduct(vecThisDifference, colPoint.m_vecNormal);
            float squaredMagnitude = vecThisCrossProduct.SquaredMagnitude();

            float fThisCollisionMass = 1.0f / (squaredMagnitude / m_fTurnMass + 1.0f / m_fMass);
            if (!GetHasHitWall())
            {
                thisDamageIntensity = -((m_fElasticity + 1.0f) * fThisCollisionMass * fThisSpeedDotProduct);
            }
            else
            {
                thisDamageIntensity = fThisCollisionMass * fThisSpeedDotProduct * -1.0f;
            }

            entityDamageIntensity = thisDamageIntensity;

            if (entityObject->m_nColDamageEffect != COL_DAMAGE_EFFECT_NONE && thisDamageIntensity > 20.0f)
            {
                entityObject->ObjectDamage(thisDamageIntensity, &colPoint.m_vecPoint, &colPoint.m_vecNormal, this, WEAPON_UNIDENTIFIED);
                if (!physical->GetUsesCollision())
                {
                    if (!physicalFlags.bDisableCollisionForce)
                    {
                        CVector vecMoveSpeed = (colPoint.m_vecNormal * 0.2f) * thisDamageIntensity;
                        ApplyForce(vecMoveSpeed, vecDistanceToPointFromThis, true);
                    }

                    float fCollisionImpact1 = thisDamageIntensity / fThisCollisionMass * 0.2f;
                    AudioEngine.ReportCollision(this, physical, colPoint.m_nSurfaceTypeA, colPoint.m_nSurfaceTypeB, colPoint.m_vecPoint, &colPoint.m_vecNormal, fCollisionImpact1, 1.0f, false, false);
                    return false;
                }
            }

            float fObjectUprootLimit = entityObject->m_pObjectInfo->m_fUprootLimit;
            if ((thisDamageIntensity > fObjectUprootLimit || GetIsStuck()) && !physical->physicalFlags.bDisableCollisionForce)
            {
                if (CGlass::IsObjectGlass(physical))
                {
                    CGlass::WindowRespondsToCollision(physical, thisDamageIntensity, m_vecMoveSpeed, colPoint.m_vecPoint, false);
                }
                else if (!physical->physicalFlags.bDisableCollisionForce)
                {
                    physical->SetIsStatic(false);
                }

                int32 entityModelIndex = physical->m_nModelIndex;
                if (entityModelIndex != MODEL_FIRE_HYDRANT || entityObject->objectFlags.bIsExploded)
                {
                    if (entityModelIndex != ModelIndices::MI_PARKINGMETER && entityModelIndex != ModelIndices::MI_PARKINGMETER2 || entityObject->objectFlags.bIsExploded)
                    {
                        CBaseModelInfo* pBaseModelInfo = CModelInfo::GetModelInfo(entityModelIndex);
                        if (!physical->GetIsTypeObject() || pBaseModelInfo->AsAtomicModelInfoPtr())
                        {
                            // nothing
                        }
                        else
                        {
                            entityObject->objectFlags.bIsExploded = true;
                        }
                    }
                    else
                    {
                        CPickups::CreateSomeMoney(physical->GetPosition(), CGeneral::GetRandomNumber() % 100);
                        entityObject->objectFlags.bIsExploded = true;
                    }
                }
                else
                {
                    g_fx.TriggerWaterHydrant(physical->GetPosition());
                    entityObject->objectFlags.bIsExploded = true;
                }

                if (physical->GetIsStatic())
                {
                    return false;
                }

                if (!physical->physicalFlags.bDisableCollisionForce)
                {
                    physical->AddToMovingList();
                }

                bApplyCollisionWithElasticity = true;
            }
            else
            {
                if (CGlass::IsObjectGlass(physical))
                {
                    CGlass::WindowRespondsToSoftCollision(entityObject, thisDamageIntensity);
                }

                CVector vecThisMoveForce = colPoint.m_vecNormal * thisDamageIntensity;
                if (GetIsTypeVehicle() && colPoint.m_vecNormal.z < 0.7f)
                {
                    vecThisMoveForce.z *= 0.3f;
                }

                if (!physicalFlags.bDisableCollisionForce)
                {
                    bool bUpdateTorque = !GetIsTypeVehicle() || !CWorld::bNoMoreCollisionTorque;
                    ApplyForce(vecThisMoveForce, vecDistanceToPointFromThis, bUpdateTorque);
                }

                float fCollisionImpact1 = thisDamageIntensity / fThisCollisionMass;
                AudioEngine.ReportCollision(this, physical, colPoint.m_nSurfaceTypeA, colPoint.m_nSurfaceTypeB, colPoint.m_vecPoint, &colPoint.m_vecNormal, fCollisionImpact1, 1.0f, false, false);
                return true; // 0x54AAA8: the soft-collision branch returns 1
            }
        }
    }

    // 0x54A86C: every other path out of the static-entity block ends here: a still-static entity returns false (the port returned true),
    // an entity made non-static by the non-object branch is added to the moving list and gets the elastic collision below (the port skipped it)
    if (!bApplyCollisionWithElasticity)
    {
        if (physical->GetIsStatic())
        {
            return false;
        }
        if (!physical->physicalFlags.bDisableCollisionForce)
        {
            physical->AddToMovingList();
        }
        bApplyCollisionWithElasticity = true;
    }

    if (bApplyCollisionWithElasticity)
    {
        if (physicalFlags.bDisableTurnForce && physical->physicalFlags.bDisableTurnForce)
        {
            float fThisSpeedDotProduct = DotProduct(m_vecMoveSpeed, colPoint.m_vecNormal);
            float fEntitySpeedDotProduct = DotProduct(physical->m_vecMoveSpeed, colPoint.m_vecNormal);

            float fMoveSpeed = fEntitySpeedDotProduct;
            float fThisMass = m_fMass;
            float fEntityMass = physical->m_fMass;
            bool bPedFollowPath = false;
            if (thisPed->m_nPedState == PEDSTATE_FOLLOW_PATH)
            {
                bPedFollowPath = true;
                fMoveSpeed = (fEntityMass * fEntitySpeedDotProduct + (fThisMass * fThisSpeedDotProduct + fThisMass * fThisSpeedDotProduct)) // 0x54A901..0x54A924: a + 2b (b doubled by fadd st0,st0)
                    / (fThisMass + fThisMass + fEntityMass);
            }
            else if (fEntitySpeedDotProduct >= 0.0f)
            {
                fMoveSpeed = 0.0f;
            }

            float fThisMoveSpeedDifference = fThisSpeedDotProduct - fMoveSpeed;
            if (fThisMoveSpeedDifference >= 0.0f)
            {
                return false;
            }

            float fThisMoveSpeedElasticity = 0.0f;
            float fTheElasticity = (physical->m_fElasticity + m_fElasticity) * 0.5f;
            if (GetHasHitWall())
            {
                fThisMoveSpeedElasticity = fMoveSpeed;
            }
            else
            {
                fThisMoveSpeedElasticity = fMoveSpeed - fThisMoveSpeedDifference * fTheElasticity;
            }

            thisDamageIntensity = (fThisMoveSpeedElasticity - fThisSpeedDotProduct) * fThisMass;
            CVector vecThisMoveForce = colPoint.m_vecNormal * thisDamageIntensity;

            if (!physicalFlags.bDisableCollisionForce)
            {
                ApplyMoveForce(vecThisMoveForce);
            }

            float fCollisionImpact1 = thisDamageIntensity / fThisMass;
            AudioEngine.ReportCollision(this, physical, colPoint.m_nSurfaceTypeA, colPoint.m_nSurfaceTypeB, colPoint.m_vecPoint, &colPoint.m_vecNormal, fCollisionImpact1, 1.0f, false, false);
            if (bPedFollowPath)
            {
                float fEntityMoveSpeedDifference = fEntitySpeedDotProduct - fMoveSpeed;
                if (fEntityMoveSpeedDifference < 0.0f)
                {
                    float fEntityMoveSpeedElasticity = 0.0f;
                    if (physical->GetHasHitWall())
                    {
                        fEntityMoveSpeedElasticity = fMoveSpeed;
                    }
                    else
                    {
                        fEntityMoveSpeedElasticity = fMoveSpeed - fEntityMoveSpeedDifference * fTheElasticity;
                    }

                    entityDamageIntensity = -((fEntityMoveSpeedElasticity - fEntitySpeedDotProduct) * fEntityMass);
                    CVector vecEntityMoveForce = colPoint.m_vecNormal * entityDamageIntensity * -1.0f;
                    if (!physical->physicalFlags.bDisableCollisionForce)
                    {
                        physical->ApplyMoveForce(vecEntityMoveForce);
                    }

                    float fCollisionImpact1 = entityDamageIntensity / fEntityMass;
                    AudioEngine.ReportCollision(physical, this, colPoint.m_nSurfaceTypeB, colPoint.m_nSurfaceTypeA, colPoint.m_vecPoint, &colPoint.m_vecNormal, fCollisionImpact1, 1.0f, false, false);
                }
            }
            return true;
        }

        if (physicalFlags.bDisableTurnForce)
        {
            CVector vecDistanceToPoint = colPoint.m_vecPoint - physical->GetPosition();
            CVector vecEntitySpeed = physical->GetSpeed(vecDistanceToPoint);

            if (!physical->physicalFlags.bAddMovingCollisionSpeed || !physical->GetIsTypeVehicle()
                || colPoint.m_nSurfaceTypeB != SURFACE_CAR_MOVINGCOMPONENT)
            {
                // nothing
            }
            else
            {
                vecEntitySpeed += entityVehicle->AddMovingCollisionSpeed(vecDistanceToPoint);
            }

            float fThisMass = fThisMassFactor * m_fMass;


            float fThisSpeedDotProduct = DotProduct(m_vecMoveSpeed, colPoint.m_vecNormal);
            float fEntitySpeedDotProduct = DotProduct(vecEntitySpeed, colPoint.m_vecNormal);

            CVector vecEntityDifference = (vecDistanceToPoint - vecEntityCentreOfMassMultiplied);
            CVector vecEntityCrossProduct = CrossProduct(vecEntityDifference, colPoint.m_vecNormal);
            float squaredMagnitude = vecEntityCrossProduct.SquaredMagnitude();

            float fMoveSpeed = 0.0f;
            float fEntityCollisionMass = 1.0f / (squaredMagnitude / (fEntityMassFactor * physical->m_fTurnMass) + 1.0f / (fEntityMassFactor * physical->m_fMass));
            if (bEntityCollisionForceDisabled)
            {
                fMoveSpeed = fEntitySpeedDotProduct;
            }
            else
            {
                fMoveSpeed = (fEntityCollisionMass * fEntitySpeedDotProduct + fThisMass * fThisSpeedDotProduct) / (fEntityCollisionMass + fThisMass);
            }

            float fThisMoveSpeedDifference = fThisSpeedDotProduct - fMoveSpeed;
            if (fThisMoveSpeedDifference < 0.0f)
            {
                float fThisMoveSpeedElasticity = 0.0f;
                float fEntityMoveSpeedElasticity = 0.0f;
                float fTheElasticity = (physical->m_fElasticity + m_fElasticity) * 0.5f;
                if (GetHasHitWall())
                {
                    fThisMoveSpeedElasticity = fMoveSpeed;
                }
                else
                {
                    fThisMoveSpeedElasticity = fMoveSpeed - fThisMoveSpeedDifference * fTheElasticity;
                }

                if (physical->GetHasHitWall())
                {
                    fEntityMoveSpeedElasticity = fMoveSpeed;
                }
                else
                {
                    fEntityMoveSpeedElasticity = fMoveSpeed - (fEntitySpeedDotProduct - fMoveSpeed) * fTheElasticity;
                }

                thisDamageIntensity = (fThisMoveSpeedElasticity - fThisSpeedDotProduct) * fThisMass;
                entityDamageIntensity = -((fEntityMoveSpeedElasticity - fEntitySpeedDotProduct) * fEntityCollisionMass);

                CVector vecThisMoveForce = colPoint.m_vecNormal * (thisDamageIntensity / fThisMassFactor);
                CVector vecEntityMoveForce = (colPoint.m_vecNormal * (entityDamageIntensity / fEntityMassFactor) * -1.0f);

                if (!physicalFlags.bDisableCollisionForce)
                {
                    if (vecThisMoveForce.z < 0.0f)
                    {
                        vecThisMoveForce.z = 0.0f;
                    }

                    if (bThisPedIsStandingOnEntity)
                    {
                        vecThisMoveForce.x = vecThisMoveForce.x + vecThisMoveForce.x;
                        vecThisMoveForce.y = vecThisMoveForce.y + vecThisMoveForce.y;
                    }

                    ApplyMoveForce(vecThisMoveForce);
                }

                if (physical->physicalFlags.bDisableCollisionForce || bThisPedIsStandingOnEntity)
                {
                    // nothing
                }
                else
                {
                    physical->ApplyForce(vecEntityMoveForce, vecDistanceToPoint, true);
                }
                float fCollisionImpact1 = thisDamageIntensity / fThisMass;
                AudioEngine.ReportCollision(this, physical, colPoint.m_nSurfaceTypeA, colPoint.m_nSurfaceTypeB, colPoint.m_vecPoint, &colPoint.m_vecNormal, fCollisionImpact1, 1.0f, false, false);

                fCollisionImpact1 = entityDamageIntensity / fEntityCollisionMass;
                AudioEngine.ReportCollision(physical, this, colPoint.m_nSurfaceTypeB, colPoint.m_nSurfaceTypeA, colPoint.m_vecPoint, &colPoint.m_vecNormal, fCollisionImpact1, 1.0f, false, false);
                return true;
            }
        }
        else
        {
            if (physical->physicalFlags.bDisableTurnForce)
            {
                CVector vecDistanceToPointFromThis = colPoint.m_vecPoint - GetPosition();
                CVector vecThisSpeed = GetSpeed(vecDistanceToPointFromThis);

                if (physicalFlags.bAddMovingCollisionSpeed && GetIsTypeVehicle() && colPoint.m_nSurfaceTypeA == SURFACE_CAR_MOVINGCOMPONENT)
                    vecThisSpeed += thisVehicle->AddMovingCollisionSpeed(vecDistanceToPointFromThis);

                float fThisSpeedDotProduct = DotProduct(vecThisSpeed, colPoint.m_vecNormal);
                float fEntitySpeedDotProduct = DotProduct(physical->m_vecMoveSpeed, colPoint.m_vecNormal);

                CVector vecThisDifference = (vecDistanceToPointFromThis - vecThisCentreOfMassMultiplied);
                CVector vecThisCrossProduct = CrossProduct(vecThisDifference, colPoint.m_vecNormal);
                float squaredMagnitude = vecThisCrossProduct.SquaredMagnitude();
                float fThisCollisionMass = 1.0f / (squaredMagnitude / (fThisMassFactor * m_fTurnMass) + 1.0f / (fThisMassFactor * m_fMass));

                float fEntityMass = fEntityMassFactor * physical->m_fMass;
                float fMoveSpeed = (fEntityMass * fEntitySpeedDotProduct + fThisCollisionMass * fThisSpeedDotProduct) / (fEntityMass + fThisCollisionMass);
                float fThisMoveSpeedDifference = fThisSpeedDotProduct - fMoveSpeed;
                if (fThisMoveSpeedDifference < 0.0f)
                {
                    float fThisMoveSpeedElasticity = 0.0f;
                    float fEntityMoveSpeedElasticity = 0.0f;

                    float fTheElasticity = (physical->m_fElasticity + m_fElasticity) * 0.5f;
                    if (GetHasHitWall())
                    {
                        fThisMoveSpeedElasticity = fMoveSpeed;
                    }
                    else
                    {
                        fThisMoveSpeedElasticity = fMoveSpeed - fThisMoveSpeedDifference * fTheElasticity;
                    }
                    if (physical->GetHasHitWall())
                    {
                        fEntityMoveSpeedElasticity = fMoveSpeed;
                    }
                    else
                    {
                        fEntityMoveSpeedElasticity = fMoveSpeed - (fEntitySpeedDotProduct - fMoveSpeed) * fTheElasticity;
                    }

                    thisDamageIntensity = (fThisMoveSpeedElasticity - fThisSpeedDotProduct) * fThisCollisionMass;
                    entityDamageIntensity = -((fEntityMoveSpeedElasticity - fEntitySpeedDotProduct) * fEntityMass);

                    CVector vecThisMoveForce = colPoint.m_vecNormal * (thisDamageIntensity / fThisMassFactor);
                    CVector vecEntityMoveForce = colPoint.m_vecNormal * (entityDamageIntensity / fEntityMassFactor) * -1.0f;
                    if (!physicalFlags.bDisableCollisionForce && !bEntityPedIsStandingOnThis)
                    {
                        if (vecThisMoveForce.z < 0.0f)
                        {
                            vecThisMoveForce.z = 0.0f;
                        }
                        ApplyForce(vecThisMoveForce, vecDistanceToPointFromThis, true);
                    }

                    if (!physical->physicalFlags.bDisableCollisionForce)
                    {
                        if (vecEntityMoveForce.z < 0.0f)
                        {
                            vecEntityMoveForce.z = 0.0f;
                            if (fabs(fThisSpeedDotProduct) < 0.01) // 0x54B30E: fcomp qword 0.01 (8-byte constant, not 0.01f)
                            {
                                vecEntityMoveForce.z = 0.0f;
                                vecEntityMoveForce.x = vecEntityMoveForce.x * 0.5f;
                                vecEntityMoveForce.y = vecEntityMoveForce.y * 0.5f;
                            }
                        }
                        if (bEntityPedIsStandingOnThis)
                        {
                            vecEntityMoveForce.x = vecEntityMoveForce.x + vecEntityMoveForce.x;
                            vecEntityMoveForce.y = vecEntityMoveForce.y + vecEntityMoveForce.y;
                        }

                        physical->ApplyMoveForce(vecEntityMoveForce);
                    }

                    float fCollisionImpact1 = thisDamageIntensity / fThisCollisionMass;
                    AudioEngine.ReportCollision(this, physical, colPoint.m_nSurfaceTypeA, colPoint.m_nSurfaceTypeB, colPoint.m_vecPoint, &colPoint.m_vecNormal, fCollisionImpact1, 1.0f, false, false);

                    fCollisionImpact1 = entityDamageIntensity / fEntityMass;
                    AudioEngine.ReportCollision(physical, this, colPoint.m_nSurfaceTypeB, colPoint.m_nSurfaceTypeA, colPoint.m_vecPoint, &colPoint.m_vecNormal, fCollisionImpact1, 1.0f, false, false);
                    return true;
                }
            }
            else
            {
                CVector vecDistanceToPointFromThis = colPoint.m_vecPoint - GetPosition();
                CVector vecThisSpeed = GetSpeed(vecDistanceToPointFromThis);

                if (physicalFlags.bAddMovingCollisionSpeed && GetIsTypeVehicle() && colPoint.m_nSurfaceTypeA == SURFACE_CAR_MOVINGCOMPONENT)
                    vecThisSpeed += thisVehicle->AddMovingCollisionSpeed(vecDistanceToPointFromThis);

                CVector vecDistanceToPoint = colPoint.m_vecPoint - physical->GetPosition();
                CVector vecEntitySpeed = physical->GetSpeed(vecDistanceToPoint);

                if (physical->physicalFlags.bAddMovingCollisionSpeed && physical->GetIsTypeVehicle() && colPoint.m_nSurfaceTypeB == SURFACE_CAR_MOVINGCOMPONENT)
                    vecEntitySpeed += entityVehicle->AddMovingCollisionSpeed(vecDistanceToPoint);

                float fThisSpeedDotProduct = DotProduct(vecThisSpeed, colPoint.m_vecNormal);
                float fEntitySpeedDotProduct = DotProduct(vecEntitySpeed, colPoint.m_vecNormal);

                CVector vecThisDifference = (vecDistanceToPointFromThis - vecThisCentreOfMassMultiplied);
                CVector vecThisCrossProduct = CrossProduct(vecThisDifference, colPoint.m_vecNormal);
                float squaredMagnitude = vecThisCrossProduct.SquaredMagnitude();
                float fThisCollisionMass = 1.0f / (squaredMagnitude / (fThisMassFactor * m_fTurnMass) + 1.0f / (fThisMassFactor * m_fMass));

                CVector vecEntityDifference = (vecDistanceToPoint - vecEntityCentreOfMassMultiplied);
                CVector vecEntityCrossProduct = CrossProduct(vecEntityDifference, colPoint.m_vecNormal);
                squaredMagnitude = vecEntityCrossProduct.SquaredMagnitude();
                float fEntityCollisionMass = 1.0f / (squaredMagnitude / (fEntityMassFactor * physical->m_fTurnMass) + 1.0f / (fEntityMassFactor * physical->m_fMass));

                float fMoveSpeed = (fEntityCollisionMass * fEntitySpeedDotProduct + fThisCollisionMass * fThisSpeedDotProduct) / (fEntityCollisionMass + fThisCollisionMass);
                float fThisMoveSpeedDifference = fThisSpeedDotProduct - fMoveSpeed;
                if (fThisMoveSpeedDifference < 0.0f)
                {
                    float fThisMoveSpeedElasticity = 0.0f;
                    float fEntityMoveSpeedElasticity = 0.0f;

                    float fTheElasticity = (physical->m_fElasticity + m_fElasticity) * 0.5f;
                    if (GetHasHitWall())
                    {
                        fThisMoveSpeedElasticity = fMoveSpeed;
                    }
                    else
                    {
                        fThisMoveSpeedElasticity = fMoveSpeed - fThisMoveSpeedDifference * fTheElasticity;
                    }
                    if (physical->GetHasHitWall())
                    {
                        fEntityMoveSpeedElasticity = fMoveSpeed;
                    }
                    else
                    {
                        fEntityMoveSpeedElasticity = fMoveSpeed - (fEntitySpeedDotProduct - fMoveSpeed) * fTheElasticity;
                    }

                    thisDamageIntensity = (fThisMoveSpeedElasticity - fThisSpeedDotProduct) * fThisCollisionMass;
                    entityDamageIntensity = -((fEntityMoveSpeedElasticity - fEntitySpeedDotProduct) * fEntityCollisionMass);

                    CVector vecThisMoveForce = colPoint.m_vecNormal * (thisDamageIntensity / fThisMassFactor);
                    CVector vecEntityMoveForce = colPoint.m_vecNormal * (entityDamageIntensity / fEntityMassFactor) * -1.0f;

                    if (GetIsTypeVehicle() && !GetHasHitWall())
                    {
                        if (colPoint.m_vecNormal.z < 0.7f)
                        {
                            vecThisMoveForce.z *= 0.3f;
                        }

                        if (!GetStatus())
                        {
                            vecDistanceToPointFromThis *= 0.8f;
                        }

                        if (CWorld::bNoMoreCollisionTorque)
                        {
                            CVector vecFrictionForce = vecThisMoveForce * -0.3f;
                            ApplyFrictionForce(vecFrictionForce, vecDistanceToPointFromThis);
                        }
                    }

                    if (physical->GetIsTypeVehicle() && !physical->GetHasHitWall())
                    {
                        if ((colPoint.m_vecNormal.z * -1.0f) < 0.7f)
                        {
                            vecEntityMoveForce.z *= 0.3f;
                        }

                        if (!physical->GetStatus())
                        {
                            vecDistanceToPoint *= 0.8f;

                        }
                        if (CWorld::bNoMoreCollisionTorque)
                        {
                            CVector vecFrictionForce = vecEntityMoveForce * -0.3f;
                            physical->ApplyFrictionForce(vecFrictionForce, vecDistanceToPoint);
                        }
                    }
                    if (!physicalFlags.bDisableCollisionForce)
                    {
                        ApplyForce(vecThisMoveForce, vecDistanceToPointFromThis, true);
                    }

                    if (physical->physicalFlags.bDisableCollisionForce)
                    {
                        // nothing
                    }
                    else
                    {
                        if (physical->GetIsInSafePosition())
                        {
                            physical->m_vecMoveSpeed *= -1.0f;
                            physical->m_vecTurnSpeed *= -1.0f;
                            physical->ApplySpeed();

                            physical->m_vecMoveSpeed *= -1.0f;
                            physical->m_vecTurnSpeed *= -1.0f;
                            physical->SetIsInSafePosition(false);
                        }

                        physical->ApplyForce(vecEntityMoveForce, vecDistanceToPoint, true);
                    }

                    float fCollisionImpact1 = thisDamageIntensity / fThisCollisionMass;
                    AudioEngine.ReportCollision(this, physical, colPoint.m_nSurfaceTypeA, colPoint.m_nSurfaceTypeB, colPoint.m_vecPoint, &colPoint.m_vecNormal, fCollisionImpact1, 1.0f, false, false);

                    fCollisionImpact1 = entityDamageIntensity / fEntityCollisionMass;
                    AudioEngine.ReportCollision(physical, this, colPoint.m_nSurfaceTypeB, colPoint.m_nSurfaceTypeA, colPoint.m_vecPoint, &colPoint.m_vecNormal, fCollisionImpact1, 1.0f, false, false);
                    return true;
                }
            }
        }
        return false;
    }
    return true;
}

// 0x54BA60
bool CPhysical::ProcessCollisionSectorList(int32 sectorX, int32 sectorY)
{
    PHY31A("p.csl", "sx,sy", (float)sectorX, (float)sectorY);
    static NOTSA_GLOBAL_ALIAS(colPoints, 0xB73710, (std::array<CColPoint, 32>), CPhysical::s_SectorListColPoints);

    bool bResult = false;

    bool bCollisionDisabled = false;
    bool bCollidedEntityCollisionIgnored = false;
    bool bCollidedEntityUnableToMove = false;
    bool bThisOrCollidedEntityStuck = false;

    float fThisDamageIntensity = -1.0f;
    float fEntityDamageIntensity = -1.0f;
    float fThisMaxDamageIntensity = 0.0f;
    float fEntityMaxDamageIntensity = 0.0f;

    CBaseModelInfo* mi = CModelInfo::GetModelInfo(m_nModelIndex);
    float fBoundingSphereRadius = mi->GetColModel()->GetBoundRadius();

    CVector vecBoundCentre = GetBoundCentre();
#ifdef NOTSA_STATEHASH
    const bool pcm74 = notsa::rr::Pcm74Self(this); // BOOTLOG74 (log only)
    if (pcm74) {
        notsa::rr::BootLog74("S", "self=%s sx=%d sy=%d centre=%08x,%08x,%08x/%.9g,%.9g,%.9g radius=%08x/%.9g usesCol=%d status=%d", notsa::rr::Pcm74Ent(this), sectorX, sectorY,
            std::bit_cast<uint32_t>(vecBoundCentre.x), std::bit_cast<uint32_t>(vecBoundCentre.y), std::bit_cast<uint32_t>(vecBoundCentre.z), (double)vecBoundCentre.x, (double)vecBoundCentre.y, (double)vecBoundCentre.z,
            std::bit_cast<uint32_t>(fBoundingSphereRadius), (double)fBoundingSphereRadius, GetUsesCollision() ? 1 : 0, (int)GetStatus());
    }
#endif

    const auto ProcessSectorList = [&]<typename PtrListType>(PtrListType& list) {
        auto* const thisObject = AsObject();
        auto* const thisPed = AsPed();
        auto* const thisVehicle = AsVehicle();
        for (auto* const entity : list) {
            auto* const physicalEntity = entity->AsPhysical();
            auto* const entityObject = entity->AsObject();
            auto* const entityPed = entity->AsPed();
            auto* const entityVehicle = entity->AsVehicle();
#ifdef NOTSA_STATEHASH
            if (pcm74) {
                const char* const st74 = !entity->m_bUsesCollision ? "usesCol" : physicalEntity == this ? "self" : entity->IsScanCodeCurrent() ? "scan"
                    : !entity->GetIsTouching(vecBoundCentre, fBoundingSphereRadius) ? "notTouching" : "check";
                notsa::rr::BootLog74("E", "self=%s ent=%s stage=%s", notsa::rr::Pcm74Ent(this), notsa::rr::Pcm74Ent(entity), st74);
            }
            const notsa::rr::Pcm74Scope pcm74s(notsa::rr::Pcm74Pair(this, entity)); // P / C rows of this pair's ProcessEntityCollision
#endif

            if (!entity->m_bUsesCollision || physicalEntity == this || entity->IsScanCodeCurrent()) {
                continue;
            }

            if (!entity->GetIsTouching(vecBoundCentre, fBoundingSphereRadius)) {
                if (m_pEntityIgnoredCollision == entity && static_cast<CEntity*>(m_pAttachedTo) != entity) {
                    m_pEntityIgnoredCollision = nullptr;
                }

                if (entity->GetIsTypePhysical() && physicalEntity->m_pEntityIgnoredCollision == this &&
                    physicalEntity->m_pAttachedTo != this) {
                    physicalEntity->m_pEntityIgnoredCollision = nullptr;
                }
                continue;
            }

            bCollisionDisabled = false;
            bCollidedEntityCollisionIgnored = false;
            bCollidedEntityUnableToMove = false;
            bThisOrCollidedEntityStuck = false;

            physicalFlags.bSkipLineCol = false;

            if (entity->GetIsTypeBuilding()) {
                bCollidedEntityCollisionIgnored = false;
                if (physicalFlags.bInfiniteMass && GetIsStuck()) {
                    bThisOrCollidedEntityStuck = true;
                }

                if (physicalFlags.bDisableCollisionForce && (!GetIsTypeVehicle() || thisVehicle->IsSubTrain())) {
                    bCollisionDisabled = true;
                } else {
                    if (m_pAttachedTo && m_pAttachedTo->GetIsTypePhysical() &&
                        m_pAttachedTo->physicalFlags.bDisableCollisionForce) {
                        bCollisionDisabled = true;
                    } else if (m_pEntityIgnoredCollision == entity) {
                        bCollisionDisabled = true;
                    } else if (!physicalFlags.bDisableZ || physicalFlags.bApplyGravity) {
                        if (physicalFlags.bDontCollideWithFlyers) {
                            if (GetStatus()) {
                                if (GetStatus() != STATUS_REMOTE_CONTROLLED && entity->DoesNotCollideWithFlyers()) {
                                    bCollisionDisabled = true;
                                }
                            }
                        }
                    } else {
                        bCollisionDisabled = true;
                    }
                }
            } else {
                SpecialEntityPreCollisionStuff(
                    entity->AsPhysical(),
                    false,
                    bCollisionDisabled,
                    bCollidedEntityCollisionIgnored,
                    bCollidedEntityUnableToMove,
                    bThisOrCollidedEntityStuck
                );
            }

            if (!GetUsesCollision() || bCollidedEntityCollisionIgnored || bCollisionDisabled) {
                entity->SetCurrentScanCode() ;
                if (!bCollisionDisabled) // if collision is enabled then
                {
                    int32 totalColPointsToProcess = ProcessEntityCollision(physicalEntity, &colPoints[0]);
                    COL29PTS(this, physicalEntity, &colPoints[0], totalColPointsToProcess);
                    if (physicalFlags.bForceHitReturnFalse && !bCollidedEntityCollisionIgnored && totalColPointsToProcess > 0) {
                        return true;
                    }
                    if (!totalColPointsToProcess && m_pEntityIgnoredCollision == entity && this == FindPlayerPed()) {
                        m_pEntityIgnoredCollision = nullptr;
                    }
                }
                continue;
            }

            if (entity->GetIsTypeBuilding() || physicalEntity->physicalFlags.bCollidable || bCollidedEntityUnableToMove) {
                entity->SetCurrentScanCode() ;

                int32 totalAcceptableColPoints = 0;
                float fThisMaxDamageIntensity = 0.0f;
                CVector vecMoveSpeed = CVector(0.0f, 0.0f, 0.0f);
                CVector vecTurnSpeed = CVector(0.0f, 0.0f, 0.0f);

                int32 totalColPointsToProcess = ProcessEntityCollision(physicalEntity, &colPoints[0]);
                COL29PTS(this, physicalEntity, &colPoints[0], totalColPointsToProcess);
                if (totalColPointsToProcess > 0) {
                    if (GetHasContacted()) {
                        if (totalColPointsToProcess > 0) {
                            for (int32 colPointIndex = 0; colPointIndex < totalColPointsToProcess; colPointIndex++) {
                                CColPoint* colPoint = &colPoints[colPointIndex];
                                if (bThisOrCollidedEntityStuck || (colPoint->m_nPieceTypeA >= 13 && colPoint->m_nPieceTypeA <= 16)) {
                                    ApplySoftCollision(entity, *colPoint, fThisDamageIntensity);
                                } else if (ApplyCollisionAlt(physicalEntity, *colPoint, fThisDamageIntensity, vecMoveSpeed, vecTurnSpeed)) {
                                    ++totalAcceptableColPoints;
                                    if (fThisDamageIntensity > fThisMaxDamageIntensity) {
                                        fThisMaxDamageIntensity = fThisDamageIntensity;
                                    }

                                    if (GetIsTypeVehicle()) {
                                        if (!thisVehicle->IsBoat() || colPoint->m_nSurfaceTypeB != SURFACE_WOOD_SOLID) {
                                            SetDamagedPieceRecord(fThisDamageIntensity, physicalEntity, *colPoint, 1.0f);
                                        }
                                    } else {
                                        SetDamagedPieceRecord(fThisDamageIntensity, physicalEntity, *colPoint, 1.0f);
                                    }
                                }
                            }
                        }
                    } else {
                        for (int32 colPointIndex = 0; colPointIndex < totalColPointsToProcess; colPointIndex++) {
                            CColPoint* colPoint = &colPoints[colPointIndex];
                            if (bThisOrCollidedEntityStuck || (colPoint->m_nPieceTypeA >= 13 && colPoint->m_nPieceTypeA <= 16)) {
                                if (ApplySoftCollision(entity, *colPoint, fThisDamageIntensity) &&
                                    (colPoint->m_nSurfaceTypeA != SURFACE_WHEELBASE || colPoint->m_nSurfaceTypeB != SURFACE_WHEELBASE)) {
                                    float fSurfaceFriction = g_surfaceInfos.GetAdhesiveLimit(colPoint);
                                    if (ApplyFriction(fSurfaceFriction, *colPoint)) {
                                        SetHasContacted(true);
                                    }
                                    continue;
                                }
                            } else if (ApplyCollisionAlt(physicalEntity, *colPoint, fThisDamageIntensity, vecMoveSpeed, vecTurnSpeed)) {
                                ++totalAcceptableColPoints;
                                if (fThisDamageIntensity > fThisMaxDamageIntensity) {
                                    fThisMaxDamageIntensity = fThisDamageIntensity;
                                }

                                float fSurfaceFriction = g_surfaceInfos.GetAdhesiveLimit(colPoint);
                                float fFriction = fSurfaceFriction / totalColPointsToProcess;
                                if (!GetIsTypeVehicle()) {
                                    fFriction *= 150.0f * fThisDamageIntensity;
                                    SetDamagedPieceRecord(fThisDamageIntensity, entity, *colPoint, 1.0f);
                                    if (ApplyFriction(fFriction, *colPoint)) {
                                        SetHasContacted(true);
                                    }
                                    continue;
                                }
                                if (!thisVehicle->IsBoat() || colPoint->m_nSurfaceTypeB != SURFACE_WOOD_SOLID) {
                                    SetDamagedPieceRecord(fThisDamageIntensity, entity, *colPoint, 1.0f);
                                } else {
                                    fFriction = 0.0f;
                                }

                                if (m_nModelIndex == MODEL_RCBANDIT) {
                                    fFriction *= 0.2f;
                                } else {
                                    if (thisVehicle->IsBoat()) {
                                        if (colPoint->m_vecNormal.z > 0.6f) {
                                            if (g_surfaceInfos.GetAdhesionGroup(colPoint->m_nSurfaceTypeB) == ADHESION_GROUP_LOOSE ||
                                                g_surfaceInfos.GetAdhesionGroup(colPoint->m_nSurfaceTypeB) == ADHESION_GROUP_SAND) {
                                                fFriction *= 3.0f;
                                            }
                                        } else {
                                            fFriction = 0.0f;
                                        }
                                    } else if (!thisVehicle->IsTrain()) { // 0x54CB5B: a boat ends here (-> 0x54CC5D), the train / wrecked / abandoned block (0x54CBB2) is for non-boats only
                                        if (GetStatus() == STATUS_WRECKED) {
                                            fFriction *= 3.0f;
                                        } else {
                                            if (GetUp().z > 0.3f && m_vecMoveSpeed.SquaredMagnitude() < 0.02f && m_vecTurnSpeed.SquaredMagnitude() < 0.01f) {
                                                fFriction = 0.0f;
                                            } else {
                                                if (GetStatus() != STATUS_ABANDONED && DotProduct(&colPoint->m_vecNormal, &GetUp()) >= 0.707f) {
                                                } else {
                                                    fFriction = 150.0f / m_fMass * fFriction * fThisDamageIntensity;
                                                }
                                            }
                                        }
                                    }
                                }

                                if (GetIsTypeVehicle() && thisVehicle->IsSubTrain()) {
                                    fFriction = fFriction + fFriction;
                                }
                                if (ApplyFriction(fFriction, *colPoint)) {
                                    SetHasContacted(true);
                                }
                            }
                        }
                    }
                }

                if (totalAcceptableColPoints) {
                    float fSpeedFactor = 1.0f / totalAcceptableColPoints;
                    m_vecMoveSpeed += vecMoveSpeed * fSpeedFactor;
                    m_vecTurnSpeed += vecTurnSpeed * fSpeedFactor;
                    if (!CWorld::bNoMoreCollisionTorque) {
                        if (TreatAsPlayerForCollisions() && GetIsTypeVehicle()) {
                            float fThisMoveSpeedX = m_vecMoveSpeed.x;
                            if (m_vecMoveSpeed.x < 0.0f) {
                                fThisMoveSpeedX = -fThisMoveSpeedX;
                            }

                            if (fThisMoveSpeedX > 0.2f) {
                                float fThisMoveSpeedY = m_vecMoveSpeed.y;
                                if (m_vecMoveSpeed.y < 0.0f) {
                                    fThisMoveSpeedY = -fThisMoveSpeedY;
                                }
                                if (fThisMoveSpeedY > 0.2f) {
                                    if (!physicalFlags.bSubmergedInWater) {
                                        m_vecFrictionMoveSpeed.x -= vecMoveSpeed.x * 0.3f / (float)totalColPointsToProcess;
                                        m_vecFrictionMoveSpeed.y -= vecMoveSpeed.y * 0.3f / (float)totalColPointsToProcess;
                                        m_vecFrictionTurnSpeed += ExeDivide(vecTurnSpeed * -0.3f, (float)totalColPointsToProcess); // 0x54CE95: call 0x4119D0
                                    }
                                }
                            }
                        }
                    }

                    if (entity->GetIsTypeObject() && entityObject->m_nColDamageEffect && fThisMaxDamageIntensity > 20.0f) {
                        entityObject->ObjectDamage(fThisMaxDamageIntensity, &colPoints[0].m_vecPoint, &CPhysical::fxDirection, this, WEAPON_UNIDENTIFIED);
                    }
                    if (!CWorld::bSecondShift) {
                        return true;
                    }

                    bResult = true;
                }
            } else {
                entity->SetCurrentScanCode() ;

                int32 totalAcceptableColPoints = 0;
                int32 totalColPointsToProcess = ProcessEntityCollision(physicalEntity, &colPoints[0]);
                COL29PTS(this, physicalEntity, &colPoints[0], totalColPointsToProcess);
                if (totalColPointsToProcess <= 0)
                    continue;

                fThisMaxDamageIntensity = 0.0f;
                fEntityMaxDamageIntensity = 0.0f;
                if (GetHasContacted() && entity->GetHasContacted()) {
                    if (totalColPointsToProcess > 0) {
                        for (int32 colPointIndex4 = 0; colPointIndex4 < totalColPointsToProcess; colPointIndex4++) {
                            CColPoint* colPoint2 = &colPoints[colPointIndex4];
                            if (bThisOrCollidedEntityStuck || (colPoint2->m_nPieceTypeA >= 13 && colPoint2->m_nPieceTypeA <= 16) ||
                                (colPoint2->m_nPieceTypeB >= 13 && colPoint2->m_nPieceTypeB <= 16)) {
                                ++totalAcceptableColPoints;
                                ApplySoftCollision(physicalEntity, *colPoint2, fThisDamageIntensity, fEntityDamageIntensity);
                                if (colPoint2->m_nPieceTypeB >= 13 && colPoint2->m_nPieceTypeB <= 16) { // 0x54BE21: same B-piece record as in the other soft branches
                                    physicalEntity->SetDamagedPieceRecord(fEntityDamageIntensity, this, *colPoint2, -1.0f);
                                }
                            } else {
                                if (ApplyCollision(entity, *colPoint2, fThisDamageIntensity, fEntityDamageIntensity)) {
                                    if (fThisDamageIntensity > fThisMaxDamageIntensity) {
                                        fThisMaxDamageIntensity = fThisDamageIntensity;
                                    }
                                    if (fEntityDamageIntensity > fEntityMaxDamageIntensity) {
                                        fEntityMaxDamageIntensity = fEntityDamageIntensity;
                                    }

                                    SetDamagedPieceRecord(fThisDamageIntensity, physicalEntity, *colPoint2, 1.0f);
                                    physicalEntity->SetDamagedPieceRecord(fEntityDamageIntensity, this, *colPoint2, -1.0f);
                                }
                            }
                        }
                    }
                } else if (GetHasContacted()) {
                    SetHasContacted(false);
                    CVector vecThisFrictionMoveSpeed = m_vecFrictionMoveSpeed;
                    CVector vecThisFrictionTurnSpeed = m_vecFrictionTurnSpeed;
                    FRC116("sv.this", this, entity, "fms,fts,nCol", vecThisFrictionMoveSpeed.x, vecThisFrictionMoveSpeed.y, vecThisFrictionMoveSpeed.z, vecThisFrictionTurnSpeed.x, vecThisFrictionTurnSpeed.y, vecThisFrictionTurnSpeed.z, (float)totalColPointsToProcess); // BOOTLOG116 (log only): saved before the reset
                    ResetFrictionMoveSpeed();
                    ResetFrictionTurnSpeed();
                    if (totalColPointsToProcess > 0) {
                        for (int32 colPointIndex1 = 0; colPointIndex1 < totalColPointsToProcess; colPointIndex1++) {
                            CColPoint* colPoint1 = &colPoints[colPointIndex1];
                            if (bThisOrCollidedEntityStuck || (colPoint1->m_nPieceTypeA >= 13 && colPoint1->m_nPieceTypeA <= 16) ||
                                (colPoint1->m_nPieceTypeB >= 13 && colPoint1->m_nPieceTypeB <= 16)) {
                                ++totalAcceptableColPoints;
                                ApplySoftCollision(physicalEntity, *colPoint1, fThisDamageIntensity, fEntityDamageIntensity);
                                if (colPoint1->m_nPieceTypeB >= 13 && colPoint1->m_nPieceTypeB <= 16) {
                                    physicalEntity->SetDamagedPieceRecord(fEntityDamageIntensity, this, *colPoint1, -1.0f);
                                }
                            } else if (ApplyCollision(physicalEntity, *colPoint1, fThisDamageIntensity, fEntityDamageIntensity)) {
                                if (fThisDamageIntensity > fThisMaxDamageIntensity) {
                                    fThisMaxDamageIntensity = fThisDamageIntensity;
                                }
                                if (fEntityDamageIntensity > fEntityMaxDamageIntensity) {
                                    fEntityMaxDamageIntensity = fEntityDamageIntensity;
                                }

                                SetDamagedPieceRecord(fThisDamageIntensity, physicalEntity, *colPoint1, 1.0f);
                                physicalEntity->SetDamagedPieceRecord(fEntityDamageIntensity, this, *colPoint1, -1.0f);

                                float fSurfaceFriction1 = g_surfaceInfos.GetAdhesiveLimit(colPoint1);
                                float fFriction3 = fSurfaceFriction1 / totalColPointsToProcess;
                                if (GetIsTypeVehicle() && entity->GetIsTypeVehicle() &&
                                    (m_vecMoveSpeed.SquaredMagnitude() > 0.02f || m_vecTurnSpeed.SquaredMagnitude() > 0.01f)) {
                                    fFriction3 *= 1.0f * fThisDamageIntensity;
                                }

                                if (entity->GetIsStatic()) {
                                    if (ApplyFriction(fFriction3, *colPoint1)) {
                                        SetHasContacted(true);
                                    }
                                } else if (ApplyFriction(physicalEntity, fFriction3, *colPoint1)) {
                                    SetHasContacted(true);
                                    entity->SetHasContacted(true);
                                }
                            }
                        }
                    }

                    FRC116("rs.this", this, entity, "restored,curFms,curFts,saved.fms,saved.fts", GetHasContacted() ? 0.f : 1.f, m_vecFrictionMoveSpeed.x, m_vecFrictionMoveSpeed.y, m_vecFrictionMoveSpeed.z, m_vecFrictionTurnSpeed.x, m_vecFrictionTurnSpeed.y, m_vecFrictionTurnSpeed.z, vecThisFrictionMoveSpeed.x, vecThisFrictionMoveSpeed.y, vecThisFrictionMoveSpeed.z, vecThisFrictionTurnSpeed.x, vecThisFrictionTurnSpeed.y, vecThisFrictionTurnSpeed.z); // BOOTLOG116 (log only): before the restore test
                    if (!GetHasContacted()) {
                        SetHasContacted(true);
                        m_vecFrictionMoveSpeed = vecThisFrictionMoveSpeed;
                        m_vecFrictionTurnSpeed = vecThisFrictionTurnSpeed;
                    }
                } else {
                    if (entity->GetHasContacted()) {
                        entity->SetHasContacted(false);
                        CVector vecEntityMoveSpeed = physicalEntity->m_vecFrictionMoveSpeed;
                        CVector vecEntityFrictionTurnSpeed = physicalEntity->m_vecFrictionTurnSpeed;
                        FRC116("sv.ent", this, entity, "fms,fts,nCol", vecEntityMoveSpeed.x, vecEntityMoveSpeed.y, vecEntityMoveSpeed.z, vecEntityFrictionTurnSpeed.x, vecEntityFrictionTurnSpeed.y, vecEntityFrictionTurnSpeed.z, (float)totalColPointsToProcess); // BOOTLOG116 (log only): saved before the reset
                        physicalEntity->ResetFrictionMoveSpeed();
                        physicalEntity->ResetFrictionTurnSpeed();

                        if (totalColPointsToProcess > 0) {
                            for (int32 colPointIndex3 = 0; colPointIndex3 < totalColPointsToProcess; colPointIndex3++) {
                                CColPoint* colPoint4 = &colPoints[colPointIndex3];
                                if (bThisOrCollidedEntityStuck || (colPoint4->m_nPieceTypeA >= 13 && colPoint4->m_nPieceTypeA <= 16) ||
                                    (colPoint4->m_nPieceTypeB >= 13 && colPoint4->m_nPieceTypeB <= 16)) {
                                    ++totalAcceptableColPoints;
                                    ApplySoftCollision(physicalEntity, *colPoint4, fThisDamageIntensity, fEntityDamageIntensity);
                                    if (colPoint4->m_nPieceTypeB >= 13 && colPoint4->m_nPieceTypeB <= 16) {
                                        physicalEntity->SetDamagedPieceRecord(fEntityDamageIntensity, this, *colPoint4, -1.0f);
                                    }
                                } else if (ApplyCollision(physicalEntity, *colPoint4, fThisDamageIntensity, fEntityDamageIntensity)) {
                                    if (fThisDamageIntensity > fThisMaxDamageIntensity) {
                                        fThisMaxDamageIntensity = fThisDamageIntensity;
                                    }

                                    if (fEntityDamageIntensity > fEntityMaxDamageIntensity) {
                                        fEntityMaxDamageIntensity = fEntityDamageIntensity;
                                    }

                                    SetDamagedPieceRecord(fThisDamageIntensity, physicalEntity, *colPoint4, 1.0f);
                                    physicalEntity->SetDamagedPieceRecord(fEntityDamageIntensity, this, *colPoint4, -1.0f);

                                    float fSurfaceFriction1 = g_surfaceInfos.GetAdhesiveLimit(colPoint4);

                                    float fFriction2 = fSurfaceFriction1 / totalColPointsToProcess;
                                    if (GetIsTypeVehicle() && entity->GetIsTypeVehicle() &&
                                        (m_vecMoveSpeed.SquaredMagnitude() > 0.02f || m_vecTurnSpeed.SquaredMagnitude() > 0.01f)) {
                                        fFriction2 *= 1.0f * fThisDamageIntensity;
                                    }

                                    if (entity->GetIsStatic()) {
                                        if (ApplyFriction(fFriction2, *colPoint4)) {
                                            SetHasContacted(true);
                                        }
                                    } else if (ApplyFriction(physicalEntity, fFriction2, *colPoint4)) {
                                        SetHasContacted(true);
                                        entity->SetHasContacted(true);
                                    }
                                }
                            }
                        }

                        FRC116("rs.ent", this, entity, "restored,curFms,curFts,saved.fms,saved.fts", entity->GetHasContacted() ? 0.f : 1.f, physicalEntity->m_vecFrictionMoveSpeed.x, physicalEntity->m_vecFrictionMoveSpeed.y, physicalEntity->m_vecFrictionMoveSpeed.z, physicalEntity->m_vecFrictionTurnSpeed.x, physicalEntity->m_vecFrictionTurnSpeed.y, physicalEntity->m_vecFrictionTurnSpeed.z, vecEntityMoveSpeed.x, vecEntityMoveSpeed.y, vecEntityMoveSpeed.z, vecEntityFrictionTurnSpeed.x, vecEntityFrictionTurnSpeed.y, vecEntityFrictionTurnSpeed.z); // BOOTLOG116 (log only): before the restore test
                        if (!entity->GetHasContacted()) {
                            entity->SetHasContacted(true);
                            physicalEntity->m_vecFrictionMoveSpeed = vecEntityMoveSpeed;
                            physicalEntity->m_vecFrictionTurnSpeed = vecEntityFrictionTurnSpeed;
                        }
                    } else if (totalColPointsToProcess > 0) {
                        for (int32 colPointIndex2 = 0; colPointIndex2 < totalColPointsToProcess; colPointIndex2++) {
                            CColPoint* colPoint3 = &colPoints[colPointIndex2];
                            if (bThisOrCollidedEntityStuck || (colPoint3->m_nPieceTypeA >= 13 && colPoint3->m_nPieceTypeA <= 16)
                                // || (colPoint3->m_nPieceTypeA >= 13 && colPoint3->m_nPieceTypeA <= 16) // BUG: I think it should be m_nPieceTypeB
                            ) {
                                ++totalAcceptableColPoints;
                                ApplySoftCollision(physicalEntity, *colPoint3, fThisDamageIntensity, fEntityDamageIntensity);
                                if (colPoint3->m_nPieceTypeB >= 13 && colPoint3->m_nPieceTypeB <= 16) {
                                    physicalEntity->SetDamagedPieceRecord(fEntityDamageIntensity, this, *colPoint3, -1.0f);
                                }
                            } else if (ApplyCollision(physicalEntity, *colPoint3, fThisDamageIntensity, fEntityDamageIntensity)) {
                                if (fThisDamageIntensity > fThisMaxDamageIntensity) {
                                    fThisMaxDamageIntensity = fThisDamageIntensity;
                                }

                                if (fEntityDamageIntensity > fEntityMaxDamageIntensity) {
                                    fEntityMaxDamageIntensity = fEntityDamageIntensity;
                                }

                                SetDamagedPieceRecord(fThisDamageIntensity, physicalEntity, *colPoint3, 1.0f);
                                physicalEntity->SetDamagedPieceRecord(fEntityDamageIntensity, this, *colPoint3, -1.0f);

                                float fSurfaceFirction2 = g_surfaceInfos.GetAdhesiveLimit(colPoint3);
                                float fFriction1 = fSurfaceFirction2 / totalColPointsToProcess;
                                if (GetIsTypeVehicle() && entity->GetIsTypeVehicle() &&
                                    (m_vecMoveSpeed.SquaredMagnitude() > 0.02f || m_vecTurnSpeed.SquaredMagnitude() > 0.01f)) {
                                    fFriction1 *= 1.0f * fThisDamageIntensity;
                                }

                                if (entity->GetIsStatic()) {
                                    if (ApplyFriction(fFriction1, *colPoint3)) {
                                        SetHasContacted(true);
                                    }
                                } else if (ApplyFriction(physicalEntity, fFriction1, *colPoint3)) {
                                    SetHasContacted(true);
                                    entity->SetHasContacted(true);
                                }
                            }
                        }
                    }
                }

                if (entity->GetIsTypePed() && GetIsTypeVehicle()) {
                    float fThisMoveSpeedDot = m_vecMoveSpeed.SquaredMagnitude();
                    if (!entityPed->IsPlayer() || entity->m_bIsStuck && m_vecMoveSpeed.SquaredMagnitude() > std::bit_cast<float>(0x3B23D70Bu)) { // 0x54C5B5: float at 0x858CD8, one ulp above 0.0025f
                        entityPed->KillPedWithCar(AsVehicle(), fEntityMaxDamageIntensity, false);
                    }
                } else if (GetIsTypePed() && entity->GetIsTypeVehicle() && entityVehicle->IsSubTrain() &&
                            (DotProduct(&entityVehicle->m_vecMoveSpeed, &m_vecLastCollisionImpactVelocity) > 0.2f ||
                            thisPed->bFallenDown && entityVehicle->m_vecMoveSpeed.SquaredMagnitude() > 0.0005f)) {
                    float fDamageIntensity = fThisMaxDamageIntensity + fThisMaxDamageIntensity;
                    thisPed->KillPedWithCar(entityVehicle, fDamageIntensity, false);
                } else if (entity->GetIsTypeObject() && GetIsTypeVehicle() && entity->m_bUsesCollision) {
                    if (entityObject->m_nColDamageEffect && fEntityMaxDamageIntensity > 20.0f) {
                        entityObject->ObjectDamage(fEntityMaxDamageIntensity, &colPoints[0].m_vecPoint, &CPhysical::fxDirection, this, WEAPON_RUNOVERBYCAR);
                    } else {
                        if (entityObject->m_nColDamageEffect >= COL_DAMAGE_EFFECT_SMASH_COMPLETELY) {
                            CBaseModelInfo* pEntityModelInfo = CModelInfo::GetModelInfo(entity->m_nModelIndex);
                            CColModel* colModel = pEntityModelInfo->GetColModel();
                            CVector boundBoxPos = entity->GetMatrix().TransformPoint(colModel->m_boundBox.GetSize());

                            bool bObjectDamage = false;
                            if (GetPosition().z > boundBoxPos.z) {
                                bObjectDamage = true;
                            } else {
                                CMatrix invertedMatrix;
                                invertedMatrix = Invert(*m_matrix, invertedMatrix);
                                if ((invertedMatrix.TransformPoint(boundBoxPos)).z < 0.0f)
                                    bObjectDamage = true;
                            }
                            if (bObjectDamage)
                                entityObject->ObjectDamage(50.0f, &colPoints[0].m_vecPoint, &CPhysical::fxDirection, this, WEAPON_RUNOVERBYCAR);
                        }
                    }
                } else if (GetIsTypeObject() && entity->GetIsTypeVehicle() && GetUsesCollision()) {
                    if (thisObject->m_nColDamageEffect && fEntityMaxDamageIntensity > 20.0f) {
                        thisObject->ObjectDamage(fEntityMaxDamageIntensity, &colPoints[0].m_vecPoint, &CPhysical::fxDirection, entity, WEAPON_RUNOVERBYCAR);
                    } else {
                        // BUG: entity is a vehicle here, but we are treating it as an object?
                        if (entityObject->m_nColDamageEffect >= COL_DAMAGE_EFFECT_SMASH_COMPLETELY) {

                            CColModel* colModel = mi->GetColModel();
                            CVector boundBoxPos = (*m_matrix).TransformPoint(colModel->m_boundBox.GetSize());

                            bool bObjectDamage = false;
                            if (boundBoxPos.z < entity->GetPosition().z) {
                                bObjectDamage = true;
                            } else {
                                CMatrix invertedMatrix;
                                invertedMatrix = Invert(entity->GetMatrix(), invertedMatrix);
                                if ((invertedMatrix.TransformPoint(boundBoxPos)).z < 0.0f)
                                    bObjectDamage = true;
                            }

                            if (bObjectDamage)
                                thisObject->ObjectDamage(50.0f, &colPoints[0].m_vecPoint, &CPhysical::fxDirection, entity, WEAPON_RUNOVERBYCAR);
                        }
                    }
                }

                if (entity->GetStatus() == STATUS_SIMPLE) {
                    entity->SetStatus(STATUS_PHYSICS);
                    if (entity->GetIsTypeVehicle()) {
                        CCarCtrl::SwitchVehicleToRealPhysics(entityVehicle);
                    }
                }
                if (CWorld::bSecondShift) {
                    bResult = true;
                } else if (totalColPointsToProcess > totalAcceptableColPoints) {
                    return true;
                }
            }
        }
        return false;
    };
    auto& s = CWorld::GetSector(sectorX, sectorY);
    auto& rs = CWorld::GetRepeatSector(sectorX, sectorY);
    // 0x54BB50..0x54BB83 (jump table 0x54CFE0): buildings, vehicles, OBJECTS, then peds
    if (   ProcessSectorList(s.Buildings)
        || ProcessSectorList(rs.Vehicles)
        || ProcessSectorList(rs.Objects)
        || ProcessSectorList(rs.Peds)
    ) {
        return true;
    }
    return bResult;
}

// 0x54CFF0
bool CPhysical::ProcessCollisionSectorList_SimpleCar(CRepeatSector* repeatSector)
{
    NOTSA_GLOBAL_LOCAL(colPoints, 0xB73C98, (std::array<CColPoint, 32>), {});
    float fThisDamageIntensity = -1.0f;
    float fEntityDamageIntensity = -1.0f;

    if (!GetUsesCollision())
    {
        return false;
    }

    CVector vecBoundingCentre = GetBoundCentre();

    float fBoundingRadius = CModelInfo::GetModelInfo(m_nModelIndex)->GetColModel()->GetBoundRadius();

    int32 totalColPointsToProcess = 0;
    const auto ProcessSectorList = [&]<typename PtrListType>(PtrListType& list) -> CPhysical* {
        for (auto* const entity : list) {
            bool isLampTouchingGround = false;
            if (entity->GetIsTypeObject()) {
                auto* const obj = entity->AsObject();
                if (obj->objectFlags.bIsLampPost) {
                    // ASM76: exe 0x54D0A0-0x54D0BA: a lamp post without a matrix gets one allocated and built from its
                    // placement (AllocateMatrix 0x54F560 + CSimpleTransform::UpdateMatrix 0x54F1B0) before the up.z read;
                    // IsFallenLampPost() dereferenced the null m_matrix. 0x54D0C0 `fcomp 0.66 / test ah,5 / jp`: ordered <.
                    if (!obj->m_matrix) {
                        obj->AllocateMatrix();
                        obj->m_placement.UpdateMatrix(obj->m_matrix);
                    }
                    isLampTouchingGround = obj->m_matrix->GetUp().z < 0.66F;
                }
            }

            if (entity != this
                && !isLampTouchingGround
                && !entity->IsScanCodeCurrent())
            {
                if (entity->m_bUsesCollision && entity->GetIsTouching(vecBoundingCentre, fBoundingRadius)) {
                    entity->SetCurrentScanCode() ;
                    totalColPointsToProcess = ProcessEntityCollision(entity, &colPoints[0]);
                    if (totalColPointsToProcess > 0) {
                        return entity;
                    }
                }
            }
        }
        return nullptr;
    };

    // Find entity we're colliding with
    CPhysical* entity;
    // 0x54D050..0x54D12B: the exe scans the objects list first (repeatSector + 8), then the vehicles list (repeatSector + 0)
    if (!(entity = ProcessSectorList(repeatSector->Objects))) {
        if (!(entity = ProcessSectorList(repeatSector->Vehicles))) {
            return false;
        }
    }

    assert(entity);
    if (GetHasContacted() && entity->GetHasContacted())
    {
        if (totalColPointsToProcess > 0)
        {
            for( int32 colPointIndex = 0; colPointIndex < totalColPointsToProcess; colPointIndex++)
            {
                CColPoint* colPoint = &colPoints[colPointIndex];
                if (ApplyCollision(entity, *colPoint, fThisDamageIntensity, fEntityDamageIntensity))
                {
                    SetDamagedPieceRecord(fThisDamageIntensity, entity, *colPoint, 1.0f);
                    entity->SetDamagedPieceRecord(fEntityDamageIntensity, this, *colPoint, -1.0f);
                }
            }
        }
    }
    else if (GetHasContacted())
    {
        CVector vecOldFrictionMoveSpeed = m_vecFrictionMoveSpeed;
        CVector vecOldFrictionTurnSpeed = m_vecFrictionTurnSpeed;
        ResetFrictionTurnSpeed();
        ResetFrictionMoveSpeed();
        SetHasContacted(false);

        if (totalColPointsToProcess > 0)
        {
            for (int32 colPointIndex = 0; colPointIndex < totalColPointsToProcess; colPointIndex++)
            {
                CColPoint* colPoint = &colPoints[colPointIndex];
                if (ApplyCollision(entity, *colPoint, fThisDamageIntensity, fEntityDamageIntensity))
                {
                    SetDamagedPieceRecord(fThisDamageIntensity, entity, *colPoint, 1.0f);
                    entity->SetDamagedPieceRecord(fEntityDamageIntensity, this, *colPoint, -1.0f);
                    float fSurfaceFriction = g_surfaceInfos.GetAdhesiveLimit(colPoint);
                    float fFriction = fSurfaceFriction / totalColPointsToProcess;
                    if (ApplyFriction(entity, fFriction, *colPoint))
                    {
                        SetHasContacted(true);
                        entity->SetHasContacted(true);
                    }
                }
            }
        }

        if (!GetHasContacted())
        {
            m_vecFrictionMoveSpeed = vecOldFrictionMoveSpeed;
            m_vecFrictionTurnSpeed = vecOldFrictionTurnSpeed;
            SetHasContacted(true);
        }
    }
    else
    {
        if (entity->GetHasContacted())
        {
            assert(entity);
            CVector vecOldFrictionMoveSpeed = entity->m_vecFrictionMoveSpeed;
            CVector vecOldFrictionTurnSpeed = entity->m_vecFrictionTurnSpeed;
            entity->ResetFrictionTurnSpeed();
            entity->ResetFrictionMoveSpeed();
            entity->SetHasContacted(false);

            if (totalColPointsToProcess > 0)
            {
                for (int32 colPointIndex = 0; colPointIndex < totalColPointsToProcess; colPointIndex++)
                {
                    CColPoint* colPoint = &colPoints[colPointIndex];
                    if (ApplyCollision(entity, *colPoint, fThisDamageIntensity, fEntityDamageIntensity))
                    {
                        SetDamagedPieceRecord(fThisDamageIntensity, entity, *colPoint, 1.0f);
                        entity->SetDamagedPieceRecord(fEntityDamageIntensity, this, *colPoint, -1.0f);
                        float fSurfaceFriction = g_surfaceInfos.GetAdhesiveLimit(colPoint);
                        float fFriction = fSurfaceFriction / totalColPointsToProcess;
                        if (ApplyFriction(entity, fFriction, *colPoint))
                        {
                            SetHasContacted(true);
                            entity->SetHasContacted(true);
                        }
                    }
                }
            }
            if (!entity->GetHasContacted())
            {
                entity->m_vecFrictionMoveSpeed = vecOldFrictionMoveSpeed;
                entity->m_vecFrictionTurnSpeed = vecOldFrictionTurnSpeed;
                entity->SetHasContacted(true);
            }
        }
        else if (totalColPointsToProcess > 0)
        {
            for (int32 colPointIndex = 0; colPointIndex < totalColPointsToProcess; colPointIndex++)
            {
                CColPoint* colPoint = &colPoints[colPointIndex];
                if (ApplyCollision(entity, *colPoint, fThisDamageIntensity, fEntityDamageIntensity))
                {
                    SetDamagedPieceRecord(fThisDamageIntensity, entity, *colPoint, 1.0f);
                    entity->SetDamagedPieceRecord(fEntityDamageIntensity, this, *colPoint, -1.0f);
                    float fSurfaceFriction = g_surfaceInfos.GetAdhesiveLimit(colPoint);
                    float fFriction = fSurfaceFriction / totalColPointsToProcess;
                    if (ApplyFriction(entity, fFriction, *colPoint))
                    {
                        SetHasContacted(true);
                        entity->SetHasContacted(true);
                    }
                }
            }
        }
    }

    if (entity->GetStatus() == STATUS_SIMPLE)
    {
        entity->SetStatus(STATUS_PHYSICS);
        if (entity->GetIsTypeVehicle())
        {
            CCarCtrl::SwitchVehicleToRealPhysics(entity->AsVehicle());
        }
    }
    return true;
}

// 0x54D570
void CPhysical::AttachEntityToEntity(CPhysical* entityAttachTo, CVector vecAttachOffset, CVector vecAttachRotation)
{
    if (!entityAttachTo)
        return;

    m_pAttachedTo = entityAttachTo;
    assert(m_pAttachedTo);
    m_pAttachedTo->RegisterReference(reinterpret_cast<CEntity**>(&m_pAttachedTo));
    m_vecAttachOffset = vecAttachOffset;
    if (physicalFlags.bInfiniteMass)
        m_vecAttachedEntityRotation = GetPosition();
    else
        m_vecAttachedEntityRotation = vecAttachRotation;
    m_qAttachedEntityRotation = CQuaternion(0.0f, 0.0f, 0.0f, 0.0f);
    m_pEntityIgnoredCollision = m_pAttachedTo; // 0x54D601 `mov edx,[edi]` reads +0xFC AFTER the store at 0x54D58E: the NEW target (the port stored the old one); uncompiled
    if (physicalFlags.bDisableCollisionForce) {
        physicalFlags.bCollidable = false;
        PositionAttachedEntity();
    }
    else {
        if (m_pAttachedTo->GetIsTypePhysical()
            && m_pAttachedTo->physicalFlags.bDisableCollisionForce
            && GetIsTypeObject() && !physicalFlags.bInfiniteMass)
        {
            physicalFlags.bDisableCollisionForce = true;
            m_fMass = 99999.9f;
            m_fTurnMass = 99999.9f;
        }
        PositionAttachedEntity();
    }
}

// 0x54D690
void CPhysical::AttachEntityToEntity(CPhysical* entityAttachTo, CVector* vecAttachOffset, CQuaternion* attachRotation)
{
    if (!entityAttachTo)
        return;

    m_pAttachedTo = entityAttachTo;
    assert(m_pAttachedTo);
    m_pAttachedTo->RegisterReference(reinterpret_cast<CEntity**>(&m_pAttachedTo));
    if (!m_pAttachedTo->m_matrix) { // 0x54D6D6-0x54D6E9: the target without a matrix gets one built from its placement
        m_pAttachedTo->AllocateMatrix();
        m_pAttachedTo->m_placement.UpdateMatrix(m_pAttachedTo->m_matrix);
    }
    CMatrix entityAttachedtoMatrix(m_pAttachedTo->GetMatrix());
    auto* attachedToAutoMobile = m_pAttachedTo->AsAutomobile();
    if (GetIsTypeObject() && m_pAttachedTo->m_nModelIndex == MODEL_FORKLIFT)
    {
        if (RwFrame* carMiscAFrame = attachedToAutoMobile->m_aCarNodes[CAR_MISC_A])
            entityAttachedtoMatrix.UpdateMatrix(RwFrameGetLTM(carMiscAFrame));
    }

    if (vecAttachOffset) {
        m_vecAttachOffset = *vecAttachOffset;
    }
    else {
        // 0x54D764..0x54D7CC: dx/dy/dz are never stored (fsub results stay on the x87 stack), every component is stored as a float (fstp dword)
        const auto& pos  = GetPosition();
        const auto& mpos = entityAttachedtoMatrix.GetPosition();
        const x87d  dx   = (x87d)pos.x - mpos.x;
        const x87d  dy   = (x87d)pos.y - mpos.y;
        const x87d  dz   = (x87d)pos.z - mpos.z;
        const auto& right   = entityAttachedtoMatrix.GetRight();
        const auto& forward = entityAttachedtoMatrix.GetForward();
        const auto& up      = entityAttachedtoMatrix.GetUp();
        // x: (right.y*dy + right.z*dz) + right.x*dx (0x54D778..0x54D78E); y and z: (a.x*dx + a.y*dy) + a.z*dz (0x54D794..0x54D7C6)
        m_vecAttachOffset.x = (float)((right.y * dy + right.z * dz) + right.x * dx);
        m_vecAttachOffset.y = (float)((forward.x * dx + forward.y * dy) + forward.z * dz);
        m_vecAttachOffset.z = (float)((up.x * dx + up.y * dy) + up.z * dz);
    }

    if (attachRotation) {
        m_qAttachedEntityRotation = *attachRotation;
    }
    else {
        CMatrix entityAttachedToMatrixInverted;
        Invert(entityAttachedtoMatrix, entityAttachedToMatrixInverted);
        entityAttachedToMatrixInverted *= *m_matrix;
        RwMatrixTag rwMatrix{};
        entityAttachedToMatrixInverted.CopyToRwMatrix(&rwMatrix);
        RtQuatConvertFromMatrix((RtQuat*)&m_qAttachedEntityRotation, &rwMatrix);
    }

    if (physicalFlags.bDisableCollisionForce) {
        physicalFlags.bCollidable = false;
    }
    else {
        if (m_pAttachedTo->GetIsTypePhysical()
            && m_pAttachedTo->physicalFlags.bDisableCollisionForce
            && GetIsTypeObject() && !physicalFlags.bInfiniteMass)
        {
            physicalFlags.bDisableCollisionForce = true;
            m_fMass = 99999.9f;
            m_fTurnMass = 99999.9f;
        }
    }

    if (physicalFlags.bInfiniteMass)
        m_vecAttachedEntityRotation = GetPosition();

    m_pEntityIgnoredCollision = m_pAttachedTo; // 0x54D8DE-0x54D8E1: the exe reads +0xFC AFTER overwriting it, so this is the NEW target (the port stored the old one)
    PositionAttachedEntity();
}

// 0x54D920
bool CPhysical::CheckCollision()
{
    PHY31("p.chk");
    SetCollisionProcessed(false);
    if (GetIsTypePed())
    {
        CPed* ped = AsPed();
        if (!m_pAttachedTo && !physicalFlags.bForceHitReturnFalse && !physicalFlags.bProcessingShift && !physicalFlags.bSkipLineCol) {
            ped->m_standingOnEntity = nullptr;
            if (ped->bIsStanding) {
                ped->bIsStanding = false;
                ped->bWasStanding = true;
            }
        }

        if (ped->IsPlayer()) {
            CTaskSimpleClimb* taskClimb = ped->GetIntelligence()->GetTaskClimb();
            if (taskClimb) {
                switch (taskClimb->GetHeightForPos()) {
                case CLIMB_GRAB:
                case CLIMB_PULLUP:
                case CLIMB_STANDUP:
                case CLIMB_VAULT: physicalFlags.bSkipLineCol = true; break;
                }
            }
        }
    }

    CWorld::AdvanceCurrentScanCode();

    CRect boundRect = GetBoundRect();
    int32 startSectorX = CWorld::GetSectorX(boundRect.left);
    int32 startSectorY = CWorld::GetSectorY(boundRect.bottom);
    int32 endSectorX = CWorld::GetSectorX(boundRect.right);
    int32 endSectorY = CWorld::GetSectorY(boundRect.top);
    for (int32 sectorY = startSectorY; sectorY <= endSectorY; ++sectorY) {
        for (int32 sectorX = startSectorX; sectorX <= endSectorX; ++sectorX) {
            if (ProcessCollisionSectorList(sectorX, sectorY))
                return true;
        }
    }
    return false;
}

// 0x54DAB0
bool CPhysical::CheckCollision_SimpleCar()
{
    SetCollisionProcessed(false);
    CWorld::AdvanceCurrentScanCode();
    CEntryInfoNode* entryInfoNode = m_pCollisionList.m_node;
    if (!entryInfoNode)
        return false;

    while (!ProcessCollisionSectorList_SimpleCar(entryInfoNode->m_repeatSector))
    {
        entryInfoNode = entryInfoNode->m_next;
        if (!entryInfoNode)
            return false;
    }
    return true;
}
