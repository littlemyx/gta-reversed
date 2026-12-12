/*
    Plugin-SDK file
    Authors: GTA Community. See more here
    https://github.com/DK22Pac/plugin-sdk
    Do not delete this comment block. Respect others' work!
*/
#include "StdInc.h"

#include "Object.h"
#include "Radar.h"
#include "BreakManager_c.h"
#include "Buoyancy.h"
#include "ObjectSaveStructure.h"
#include "Rope.h"
#include "Ropes.h"
#include "TheScripts.h"
#include "Shadows.h"
#include "Garages.h"
#include "CustomBuildingRenderer.h"
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#endif

void CObject::InjectHooks()
{
    RH_ScopedVirtualClass(CObject, 0x866F60, 23);
    RH_ScopedCategory("Entity/Object");

    RH_ScopedVMTInstall(SetIsStatic, 0x5A0760);
    RH_ScopedVMTInstall(CreateRwObject, 0x59F110);
    RH_ScopedVMTInstall(ProcessControl, 0x5A2130);
    RH_ScopedVMTInstall(Teleport, 0x5A17B0);
    RH_ScopedVMTInstall(PreRender, 0x59FD50);
    RH_ScopedVMTInstall(Render, 0x59F180);
    RH_ScopedVMTInstall(SetupLighting, 0x554FA0);
    RH_ScopedVMTInstall(RemoveLighting, 0x553E10);
    RH_ScopedVMTInstall(SpecialEntityPreCollisionStuff, 0x59FEE0);
    RH_ScopedVMTInstall(SpecialEntityCalcCollisionSteps, 0x5A02E0);
    RH_ScopedInstall(Init, 0x59F840);
    RH_ScopedInstall(ProcessGarageDoorBehaviour, 0x44A4D0);
    RH_ScopedInstall(CanBeDeleted, 0x59F120);
    RH_ScopedInstall(SetRelatedDummy, 0x59F160);
    RH_ScopedInstall(TryToExplode, 0x59F2D0);
    RH_ScopedInstall(SetObjectTargettable, 0x59F300);
    RH_ScopedInstall(CanBeTargetted, 0x59F320);
    RH_ScopedInstall(RefModelInfo, 0x59F330);
    RH_ScopedInstall(SetRemapTexture, 0x59F350);
    RH_ScopedInstall(GetRopeHeight, 0x59F380);
    RH_ScopedInstall(SetRopeHeight, 0x59F3A0);
    RH_ScopedInstall(GetObjectCarriedWithRope, 0x59F3C0);
    RH_ScopedInstall(ReleaseObjectCarriedWithRope, 0x59F3E0);
    RH_ScopedInstall(AddToControlCodeList, 0x59F400);
    RH_ScopedInstall(RemoveFromControlCodeList, 0x59F450);
    RH_ScopedInstall(ResetDoorAngle, 0x59F4B0);
    RH_ScopedInstall(LockDoor, 0x59F5C0);
    RH_ScopedInstall(DoBurnEffect, 0x59FB50);
    RH_ScopedInstall(GetLightingFromCollisionBelow, 0x59FD00);
    RH_ScopedInstall(ProcessSamSiteBehaviour, 0x5A07D0);
    RH_ScopedInstall(ProcessTrainCrossingBehaviour, 0x5A0B50);
    RH_ScopedInstall(ObjectDamage, 0x5A0D90);
    RH_ScopedInstall(Explode, 0x5A1340);
    RH_ScopedInstall(ObjectFireDamage, 0x5A1580);
    RH_ScopedInstall(GrabObjectToCarryWithRope, 0x5A1AB0);
    RH_ScopedInstall(CanBeUsedToTakeCoverBehind, 0x5A1B60);
    RH_ScopedInstall(ProcessControlLogic, 0x5A29A0);
    RH_ScopedOverloadedInstall(Create, "intbool", 0x5A1F60, CObject*(*)(int32, bool));
    RH_ScopedOverloadedInstall(Create, "dummy", 0x5A2070, CObject*(*)(CDummyObject*));
    RH_ScopedInstall(SetMatrixForTrainCrossing, 0x59F200);
    RH_ScopedInstall(TryToFreeUpTempObjects, 0x5A1840);
    RH_ScopedInstall(DeleteAllTempObjects, 0x5A18B0);
    RH_ScopedInstall(DeleteAllMissionObjects, 0x5A1910);
    RH_ScopedInstall(DeleteAllTempObjectsInArea, 0x5A1980);
    RH_ScopedGlobalInstall(IsObjectPointerValid_NotInWorld, 0x5A2B90);
    RH_ScopedGlobalInstall(IsObjectPointerValid, 0x5A2C20);

    RH_ScopedInstall(Save, 0x5D2830);
    RH_ScopedInstall(Load, 0x5D2870);
}

// 0x5A1D10
CObject::CObject() : CPhysical() {
    m_pDummyObject = nullptr;
    Init();
    m_nObjectType = eObjectType::OBJECT_UNKNOWN;
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog150Row("ctor.default", this, (int)m_nModelIndex); // BOOTLOG150
#endif
}

// 0x5A1D70
CObject::CObject(int32 modelId, bool bCreate) : CPhysical() {
    m_pDummyObject = nullptr;
    if (bCreate)
        CEntity::SetModelIndex(modelId);
    else
        CEntity::SetModelIndexNoCreate(modelId);

    Init();
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog150Row(bCreate ? "ctor.model.create" : "ctor.model.nocreate", this, (int)m_nModelIndex); // BOOTLOG150
#endif
}

// 0x5A1DF0
CObject::CObject(CDummyObject* dummyObj) : CPhysical() {
#ifdef NOTSA_STATEHASH
    const int dummyHadRw79 = dummyObj->GetRwObject() ? 1 : 0; // BOOTLOG79
    const float dummyHeading79 = dummyObj->GetHeading();       // BOOTLOG79
    // BOOTLOG121 (log only, pure reads): the m30 palm tree, which matrix is copied
    const bool want121 = notsa::rr::BootLog121ObjWant(dummyObj) && notsa::rr::BootLog121On(notsa::rr::BL121_OBJ);
    char dm121[500] = {}, df121[400] = {};
    const auto cm121 = [](const CMatrix* m, char* b, size_t n) {
        if (!m) { std::snprintf(b, n, "null"); return; }
        const auto f = [](float x) { return std::bit_cast<uint32_t>(x); };
        const auto& r = m->GetRight(); const auto& fw = m->GetForward(); const auto& u = m->GetUp(); const auto& p = m->GetPosition();
        std::snprintf(b, n, "right=%08x,%08x,%08x fwd/at=%08x,%08x,%08x/%.9g,%.9g,%.9g up=%08x,%08x,%08x/%.9g,%.9g,%.9g pos=%08x,%08x,%08x",
            f(r.x), f(r.y), f(r.z), f(fw.x), f(fw.y), f(fw.z), (double)fw.x, (double)fw.y, (double)fw.z, f(u.x), f(u.y), f(u.z), (double)u.x, (double)u.y, (double)u.z, f(p.x), f(p.y), f(p.z));
    };
    const int dummyHasMat121 = dummyObj->m_matrix ? 1 : 0;
    if (want121) { cm121(dummyObj->m_matrix, dm121, sizeof dm121); notsa::rr::BootLog121RwMat(dummyObj->GetModellingMatrix(), df121, sizeof df121); }
#endif
    CEntity::SetModelIndexNoCreate(dummyObj->m_nModelIndex);
    if (dummyObj->GetRwObject())
        CEntity::AttachToRwObject(dummyObj->GetRwObject(), true);
    else
        CPlaceable::SetMatrix(dummyObj->GetMatrix());

    dummyObj->DetachFromRwObject();
    Init();

    SetIplIndex(dummyObj->GetIplIndex());
    SetAreaCode(dummyObj->GetAreaCode());
    m_bRenderDamaged = dummyObj->m_bRenderDamaged;

    if (auto* const atomic = GetRpAtomicOrFirstAtomicOfClump()) {
        if (!CCustomBuildingRenderer::IsCBPCPipelineAttached(atomic)) {
            m_bLightObject = true;
        }
    }
#ifdef NOTSA_STATEHASH
    if (want121) { // BOOTLOG121: dummy m_matrix / dummy RwFrame (before the copy) and the matrix the object ended up with
        char om121[500]; cm121(m_matrix, om121, sizeof om121); char of121[400]; notsa::rr::BootLog121RwMat(GetModellingMatrix(), of121, sizeof of121);
        std::string ex121 = std::string("dummyMat{") + dm121 + "} dummyFrame{" + df121 + "} objMat{" + om121 + "} objFrame{" + of121 + "}";
        notsa::rr::BootLog121Row(notsa::rr::BL121_OBJ, "obj.ctor", this, "dummy,dummyHadRw,dummyHasMatrix,objHasMatrix,dummyRwObj", { (const void*)dummyObj, dummyHadRw79, dummyHasMat121, m_matrix ? 1 : 0, (const void*)GetRwObject() }, false, true, ex121.c_str());
    }
    if (notsa::rr::Mr79Want(m_nModelIndex) || notsa::rr::Mr79NAll()) { // BOOTLOG79 (log only, pure reads)
        const auto& p = GetPosition(); const float h = GetHeading(); uint32 hb, db; std::memcpy(&hb, &h, 4); std::memcpy(&db, &dummyHeading79, 4);
        notsa::rr::BootLog79(m_nModelIndex, "N", "obj=%p dummy=%p dummyHadRw=%d pos=%.3f,%.3f,%.3f dummyHeading=%.9g/%08x heading=%.9g/%08x", (const void*)this, (const void*)dummyObj, dummyHadRw79, p.x, p.y, p.z, dummyHeading79, db, h, hb);
    }
    notsa::rr::BootLog150Row("ctor.dummy", this, (int)m_nModelIndex); // BOOTLOG150
#endif
}

// 0x59F660
CObject::~CObject() {
    if (objectFlags.b0x100000_0x200000) {
        const auto iIndex = SCMToModelId(CTheScripts::ScriptsForBrains.m_aScriptForBrains[m_nStreamedScriptBrainToLoad].m_StreamedScriptIndex);
        CStreaming::SetMissionDoesntRequireModel(iIndex);
        objectFlags.b0x100000_0x200000 = 0;
        CTheScripts::RemoveFromWaitingForScriptBrainArray(this, m_nStreamedScriptBrainToLoad);
        m_nStreamedScriptBrainToLoad = -1;
    }

    if (objectFlags.bHasNoModel) {
        auto* const colModel = CModelInfo::GetModelInfo((m_nModelIndex))->GetColModel();
        CColStore::RemoveRef(colModel->m_nColSlot);
    }

    CRadar::ClearBlipForEntity(eBlipType::BLIP_OBJECT, GetObjectPool()->GetRef(this));

    if (m_nRefModelIndex != -1)
        CModelInfo::GetModelInfo(m_nRefModelIndex)->RemoveRef();

    if (m_wRemapTxd != -1)
        CTxdStore::RemoveRef(m_wRemapTxd);

    if (IsTemporary() && nNoTempObjects)
        --nNoTempObjects;

    RemoveFromControlCodeList();
    if (m_nModelIndex == ModelIndices::MI_TRAINCROSSING1) {
        const auto& p = m_pDummyObject->GetPosition();
        ThePaths.SetLinksBridgeLights(p.x - 12.0F, p.x + 12.0F, p.y - 12.0F, p.y + 12.0F, false);
    }

    if (m_pFire)
        m_pFire->Extinguish();
}

// 0x5A1EE0
void* CObject::operator new(size_t size) {
    auto* const p150 = GetObjectPool()->New();
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog150Row("new", (const CObject*)p150, -1); // BOOTLOG150
#endif
    return p150;
}

// 0x5A1EF0
void* CObject::operator new(size_t size, int32 poolRef) {
    auto* const p150 = GetObjectPool()->NewAt(poolRef);
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog150Row("newAt", (const CObject*)p150, -1); // BOOTLOG150
#endif
    return p150;
}

// 0x5A1F20
void CObject::operator delete(void* obj) {
    GetObjectPool()->Delete(static_cast<CObject*>(obj));
}

// NOTSA
void CObject::operator delete(void* obj, int32 poolRef) {
    GetObjectPool()->Delete(static_cast<CObject*>(obj));
}

// 0x5A0760
void CObject::SetIsStatic(bool isStatic) {
    CEntity::SetIsStatic(isStatic);
    physicalFlags.bDoorHitEndStop = false;
    if (!isStatic && (physicalFlags.bDisableMoveForce && m_fDoorStartAngle < -1000.0F)) {
        m_fDoorStartAngle = GetHeading();
    }
}

// 0x59F110
void CObject::CreateRwObject() {
    CEntity::CreateRwObject();
}

// 0x5A2130
void CObject::ProcessControl() {
    auto* mi = GetModelInfo();
    auto bIsAnimated = false;
    if (mi->GetRwModelType() == rpCLUMP && mi->bHasAnimBlend && GetRwObject())
        bIsAnimated = true;

    if (m_fDamageIntensity > 0.0F
        && objectFlags.bDamaged
        && !m_pAttachedTo
        && !IsCraneMovingPart()
        && !physicalFlags.bInfiniteMass
        && !physicalFlags.bDisableMoveForce
        && m_pDamageEntity
    ) {
        // exe 0x5A21C9..0x5A21ED: a dumper always carries, a forklift only with its forks raised (m_wMiscComponentAngle != 0)
        const auto bCanCarryItems = m_pDamageEntity->m_nModelIndex == MODEL_DUMPER
            || (m_pDamageEntity->m_nModelIndex == MODEL_FORKLIFT && m_pDamageEntity->AsAutomobile()->m_wMiscComponentAngle);
        if (bCanCarryItems && !CRopes::IsCarriedByRope(this))
        {
            if (m_nColDamageEffect != COL_DAMAGE_EFFECT_NONE && m_fDamageIntensity > 5.0F)
                ObjectDamage(m_fDamageIntensity, &m_vecLastCollisionPosn, &m_vecLastCollisionImpactVelocity, m_pDamageEntity, eWeaponType::WEAPON_RAMMEDBYCAR);

            if (m_vecLastCollisionImpactVelocity.z > 0.3F)
            {
                m_nFakePhysics = 0;
                const auto vecColDir = GetPosition() - m_pDamageEntity->GetPosition();
                const auto vecEntSpeed = m_pDamageEntity->AsPhysical()->GetSpeed(vecColDir);
                auto vecSpeedDiff = vecEntSpeed - m_vecMoveSpeed;
                if (vecSpeedDiff.SquaredMagnitude() < 0.0001F && m_vecTurnSpeed.SquaredMagnitude() < 0.0001F)
                {
                    CPhysical::AttachEntityToEntity(m_pDamageEntity->AsPhysical(), nullptr, nullptr);
                    m_fElasticity = 0.2F;
                }
            }
        }
    }

    objectFlags.bDamaged = false;
    if (!GetIsStuck() && !GetIsStatic()) {
        if (!physicalFlags.bDisableZ && !physicalFlags.bInfiniteMass && !physicalFlags.bDisableMoveForce) {
            m_vecForce += m_vecMoveSpeed;
            m_vecForce /= 2.0F;
            m_vecTorque += m_vecTurnSpeed;
            m_vecTorque /= 2.0F;

            const auto fTimeStep = CTimer::GetTimeStep() * 0.003F;
            if (sq(fTimeStep) <= m_vecForce.SquaredMagnitude() || sq(fTimeStep) <= m_vecTorque.SquaredMagnitude()) {
                m_nFakePhysics = 0;
            } else {
                m_nFakePhysics++;
                if (m_nFakePhysics > 10 && !physicalFlags.bAttachedToEntity) {
                    m_nFakePhysics = 10;
                    if (!bIsAnimated) {
                        SetIsStatic(true);
                    }
                    ResetMoveSpeed();
                    ResetTurnSpeed();
                    ResetFrictionMoveSpeed();
                    ResetFrictionTurnSpeed();
                    return;
                }
            }
        }
    }

    if (!GetIsStatic())
        CPhysical::ProcessControl();

    if (bIsAnimated)
        SetIsStatic(false);

    CVector vecBuoyancyTurnPoint, vecBuoyancyForce;
    if (mod_Buoyancy.ProcessBuoyancy(this, m_fBuoyancyConstant, &vecBuoyancyTurnPoint, &vecBuoyancyForce))
    {
        physicalFlags.bTouchingWater = true;
        physicalFlags.bSubmergedInWater = true;
        SetIsStatic(false);

        CPhysical::ApplyMoveForce(vecBuoyancyForce);
        CPhysical::ApplyTurnForce(vecBuoyancyForce, vecBuoyancyTurnPoint);
        const auto fTimeStep = x87::pow(X87W((x87d)0.97F), X87W((x87d)CTimer::GetTimeStep())); // exe 0x5A25A0 (base = qword 0x866FD0 = 0.97f widened): kept unrounded, each multiply rounds
        m_vecMoveSpeed.x = (float)(X87R(fTimeStep * (x87d)m_vecMoveSpeed.x));
        m_vecMoveSpeed.y = (float)(X87R(fTimeStep * (x87d)m_vecMoveSpeed.y));
        m_vecMoveSpeed.z = (float)(X87R(fTimeStep * (x87d)m_vecMoveSpeed.z));
        m_vecTurnSpeed.x = (float)(X87R(fTimeStep * (x87d)m_vecTurnSpeed.x));
        m_vecTurnSpeed.y = (float)(X87R(fTimeStep * (x87d)m_vecTurnSpeed.y));
        m_vecTurnSpeed.z = (float)(X87R(fTimeStep * (x87d)m_vecTurnSpeed.z));
    }
    else if (m_nModelIndex != ModelIndices::MI_BUOY) {
        physicalFlags.bTouchingWater = false; // Not clearing bSubmergedInWater, BUG?
    }

    if (m_pObjectInfo->m_bCausesExplosion
        && objectFlags.bIsExploded
        && GetIsVisible()
        && (CGeneral::GetRandomNumber() % 32) == 10)
    {
        SetUsesCollision(false);
        SetIsVisible(false);
        physicalFlags.bExplosionProof = true;
        physicalFlags.bApplyGravity = false;
        ResetMoveSpeed();
        DeleteRwObject();
    }

    if (m_nModelIndex == ModelIndices::MI_RCBOMB) {
        // exe 0x5A2685: the force is (-0.05 * turn mass) * move speed; 0x5A2707..0x5A2719: pow(1 - |v|^2 * 0.2, timestep)
        CPhysical::ApplyTurnForce(m_vecMoveSpeed * (-0.05F * m_fTurnMass), -GetForward());
        const auto damp = x87::pow(X87W((x87d)(1.0F - m_vecMoveSpeed.SquaredMagnitude() * 0.2F)), X87W((x87d)CTimer::GetTimeStep())); // exe 0x5A2719: kept unrounded, each multiply rounds
        m_vecMoveSpeed.x = (float)(X87R(damp * (x87d)m_vecMoveSpeed.x));
        m_vecMoveSpeed.y = (float)(X87R(damp * (x87d)m_vecMoveSpeed.y));
        m_vecMoveSpeed.z = (float)(X87R(damp * (x87d)m_vecMoveSpeed.z));
    }

    if (m_bIsBIGBuilding)
        SetIsInSafePosition(true);

    if (physicalFlags.bDisableMoveForce && m_fDoorStartAngle > -1000.0F) {
        auto fHeading = GetHeading();
        if (m_fDoorStartAngle + PI < fHeading)
            fHeading -= TWO_PI;
        else if (m_fDoorStartAngle - PI > fHeading)
            fHeading += TWO_PI;

        auto fDiff = m_fDoorStartAngle - fHeading;
        if (std::fabs(fDiff) > PI / 6.0F)
            objectFlags.bIsDoorOpen = true;

        static float fMaxDoorDiff = 0.3F;
        static float fDoorCutoffSpeed = 0.02F;
        static float fDoorSpeedMult = 0.002F;
        fDiff = std::clamp(fDiff, -fMaxDoorDiff, fMaxDoorDiff);
        if (fDiff > 0.0F && m_vecTurnSpeed.z < +fDoorCutoffSpeed ||
            fDiff < 0.0F && m_vecTurnSpeed.z > -fDoorCutoffSpeed
        ) {
            m_vecTurnSpeed.z += CTimer::GetTimeStep() * fDoorSpeedMult * fDiff;
        }

        if (fDiff != 0.0F && objectFlags.bIsDoorMoving) {
            AudioEngine.ReportDoorMovement(this);
        }

        if (!GetIsStuck() // exe 0x5A289D: stuck, static or waiting-for-collision skip it (no bIsBIGBuilding test)
            && !GetIsStatic()
            && std::fabs(fDiff) < 0.01F
            && (objectFlags.bIsDoorMoving || std::fabs(m_vecTurnSpeed.z) < 0.01F)
        ) {
            SetIsStatic(true);
            ResetMoveSpeed();
            ResetTurnSpeed();
            ResetFrictionMoveSpeed();
            ResetFrictionTurnSpeed();

            if (objectFlags.bIsDoorMoving && objectFlags.bIsDoorOpen)
                LockDoor();
        }
    }
}

// 0x5A17B0
void CObject::Teleport(CVector destination, bool resetRotation) {
    CWorld::Remove(this);
    SetPosn(destination);
    CEntity::UpdateRwMatrix();
    CEntity::UpdateRwFrame();
    CWorld::Add(this);
}

// 0x59FEE0
void CObject::SpecialEntityPreCollisionStuff(CPhysical* colPhysical, bool bIgnoreStuckCheck, bool& bCollisionDisabled, bool& bCollidedEntityCollisionIgnored, bool& bCollidedEntityUnableToMove, bool& bThisOrCollidedEntityStuck) {
    if (m_pEntityIgnoredCollision == colPhysical || colPhysical->m_pEntityIgnoredCollision == this) {
        bCollidedEntityCollisionIgnored = true;
        return;
    }

    if (m_pAttachedTo == colPhysical)
        bCollisionDisabled = true;
    else if (colPhysical->m_pAttachedTo == this || m_pAttachedTo && m_pAttachedTo == colPhysical->m_pAttachedTo)
        bCollisionDisabled = true;
    else if (physicalFlags.bDisableZ && !physicalFlags.bApplyGravity && !colPhysical->physicalFlags.bDisableZ)
        bCollisionDisabled = true;
    else
    {
        if (!physicalFlags.bDisableZ) {
            const bool bLampPostIgnore = objectFlags.bIsLampPost && (GetUp().z < 0.66F || GetIsStuck())
                && (colPhysical->GetIsTypeVehicle() || colPhysical->GetIsTypePed());
            if (physicalFlags.bDisableMoveForce || physicalFlags.bInfiniteMass)
            {
                if (bIgnoreStuckCheck || GetIsStuck())
                    bCollisionDisabled = true;
                else if (!colPhysical->GetIsStuck()) { /* Do nothing pretty much, and skip further calc */ }
                else if (!colPhysical->GetHasHitWall())
                    bThisOrCollidedEntityStuck = true;
                else
                    bCollidedEntityUnableToMove = true;
            }
            else if (bLampPostIgnore)
            {
                // exe 0x59FFDD..0x5A0002: a ped returns right here (jne 0x5A02C1), a vehicle is stored as the ignored entity; any other type
                // (and a lamp post that is neither fallen nor stuck) continues with the general code below (0x5A0007)
                bCollidedEntityCollisionIgnored = true;
                if (colPhysical->GetIsTypePed())
                    return;

                m_pEntityIgnoredCollision = colPhysical;
            }
            else if ( colPhysical->GetIsTypeVehicle())
            {
                if (IsModelTempCollision())
                    bCollisionDisabled = true;
                else if (IsTemporary() || IsExploded() || !CEntity::GetIsStatic())
                {
                    if (colPhysical->AsVehicle()->IsConstructionVehicle())
                    {
                        if (GetIsStuck() || colPhysical->GetIsStuck())
                            bThisOrCollidedEntityStuck = true;
                    }
                    else if (!CanBeSmashed() && [&] { // exe 0x5A008A..0x5A00C3: only objects whose bounding box max is below 1.0 on every axis go on
                        const auto& bbMax = CEntity::GetColModel()->GetBoundingBox().m_vecMax;
                        return bbMax.x < 1.0F && bbMax.y < 1.0F && bbMax.z < 1.0F;
                    }())
                    {
                        auto tempMat = CMatrix();
                        auto* cm = CEntity::GetColModel();
                        auto vecSize = cm->GetBoundingBox().GetSize();
                        auto vecTransformed = m_matrix->TransformPoint(vecSize);

                        auto& vecCollidedPos = colPhysical->GetPosition();
                        if (vecTransformed.z < vecCollidedPos.z)
                        {
                            bCollidedEntityCollisionIgnored = true;
                            m_pEntityIgnoredCollision = colPhysical;
                        }
                        else
                        {
                            Invert(colPhysical->GetMatrix(), tempMat);
                            if ((tempMat.TransformPoint(vecTransformed)).z < 0.0F)
                            {
                                bCollidedEntityCollisionIgnored = true;
                                m_pEntityIgnoredCollision = colPhysical;
                            }
                        }
                    }
                }
            }
            else if (m_nModelIndex == MODEL_GRENADE
                && colPhysical->GetIsTypePed()
                && m_matrix->GetPosition().z < colPhysical->m_matrix->GetPosition().z)
            {
                bCollisionDisabled = true; // exe 0x5A01B1..0x5A01CF (jnp 0x5A0292)
            }
            else
            {
                if (colPhysical->GetIsTypeObject() && colPhysical->AsObject()->m_pObjectInfo->m_fUprootLimit > 0.0F && !colPhysical->m_pAttachedTo)
                {
                    if ((!colPhysical->physicalFlags.bDisableCollisionForce || colPhysical->physicalFlags.bCollidable)
                        && colPhysical->m_fMass * 10.0F > m_fMass)
                    {
                        bCollidedEntityUnableToMove = true;
                    }
                }
            }
        }
        else
        {
            if (bIgnoreStuckCheck)
                bCollisionDisabled = true;
            else if (GetIsStuck() || colPhysical->GetIsStuck())
                bThisOrCollidedEntityStuck = true;
        }
    }

    if (!bCollidedEntityCollisionIgnored && (bIgnoreStuckCheck || GetIsStuck()))
        bThisOrCollidedEntityStuck = true;

}

// 0x5A02E0
uint8 CObject::SpecialEntityCalcCollisionSteps(bool& bProcessCollisionBeforeSettingTimeStep, bool& unk2) {
    if (physicalFlags.bDisableZ || m_pObjectInfo->m_nSpecialColResponseCase == COL_SPECIAL_RESPONSE_GRENADE) {
        auto* cm = GetModelInfo()->GetColModel();
        const auto fMove = m_vecMoveSpeed.SquaredMagnitude() * CTimer::GetTimeStep() * CTimer::GetTimeStep();
        if (fMove >= sq(cm->GetBoundRadius()))
            return static_cast<uint8>(std::ceil(std::sqrt(fMove) / cm->GetBoundRadius()));

        return 1;
    }

    if (!physicalFlags.bDisableMoveForce) {
        if (physicalFlags.bInfiniteMass) {
            auto cm = CEntity::GetColModel();
            auto vecMin = GetMatrix().TransformVector(cm->GetBoundingBox().m_vecMin);
            auto vecSpeed = CPhysical::GetSpeed(vecMin);
            const auto fMove = vecSpeed.SquaredMagnitude() * CTimer::GetTimeStep() * CTimer::GetTimeStep();
            if (fMove >= 0.0225F) // std::pow(0.15F, 2.0F)
                return static_cast<uint8>(std::ceil(std::sqrt(fMove) * 6.6666665F));

            return 1;
        }

        if (IsTemporary() && !objectFlags.bIsLiftable)
            return 1;

        if (m_pObjectInfo->m_nSpecialColResponseCase == COL_SPECIAL_RESPONSE_LAMPOST) {
            auto* cm = GetModelInfo()->GetColModel();

            auto vecMin = CVector(0.0F, 0.0F, cm->GetBoundingBox().m_vecMin.z);
            vecMin = GetMatrix().TransformVector(vecMin);
            vecMin = CPhysical::GetSpeed(vecMin);

            auto vecMax = CVector(0.0F, 0.0F, cm->GetBoundingBox().m_vecMax.z);
            vecMax = GetMatrix().TransformVector(vecMax);
            vecMax = CPhysical::GetSpeed(vecMax);

            auto& vecUsed = vecMin.SquaredMagnitude() >= vecMax.SquaredMagnitude() ? vecMin : vecMax;
            const auto fMove = vecUsed.SquaredMagnitude() * CTimer::GetTimeStep() * CTimer::GetTimeStep();
            if (fMove >= 0.09F)
                return static_cast<uint8>(std::ceil(std::sqrt(fMove) * 3.3333333F));

            return 1;
        }

        if (objectFlags.bIsLiftable || m_pObjectInfo->m_nSpecialColResponseCase == COL_SPECIAL_RESPONSE_SMALLBOX ||
            m_pObjectInfo->m_nSpecialColResponseCase == COL_SPECIAL_RESPONSE_FENCEPART) {
            auto* cm = GetModelInfo()->GetColModel();
            const auto vecSize = cm->GetBoundingBox().GetSize();
            const auto fEdge = std::min({ vecSize.x, vecSize.y, vecSize.z }) * 0.5F; // the exe takes the smallest extent (0x5A0646-0x5A0695), not the largest
            const auto fMove = m_vecMoveSpeed.SquaredMagnitude() * CTimer::GetTimeStep() * CTimer::GetTimeStep();
            if (fMove >= sq(fEdge)) {
                return static_cast<uint8>(std::ceil(std::sqrt(fMove) / fEdge));
            }
            return 1;
        }

        const auto fMove = m_vecMoveSpeed.SquaredMagnitude() * CTimer::GetTimeStep() * CTimer::GetTimeStep();
        if (fMove >= 0.09F)
            return static_cast<uint8>(std::ceil(std::sqrt(fMove) * 3.3333333F));

        return 1;
    }

    auto& box = GetModelInfo()->GetColModel()->GetBoundingBox();
    const auto fLongest = std::max({ box.m_vecMax.x, box.m_vecMax.y, -box.m_vecMin.x, -box.m_vecMin.y });
    const auto fMove = std::fabs(fLongest * m_vecTurnSpeed.z);
    if (fMove > 0.1F)
        return static_cast<uint8>(std::ceil(fMove * 10.0F));

    return 1;
}

// 0x59FD50
void CObject::PreRender() {
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog13Pick(this, "PreRender:entry", nullptr);
#endif
    if (objectFlags.bAffectedByColBrightness)
        GetLightingFromCollisionBelow();

    if (m_nBurnTime > CTimer::GetTimeInMS())
        DoBurnEffect();

    if (!m_pAttachedTo)
        m_fContactSurfaceBrightness = m_nColLighting.GetCurrentLighting();

    if (GetRwObject() && RwObjectGetType(GetRwObject()) == rpCLUMP && objectFlags.bFadingIn)
    {
        auto iAlpha = CVisibilityPlugins::GetClumpAlpha(GetRpClump()) - 16;
        iAlpha = std::max(0, iAlpha);
        CVisibilityPlugins::SetClumpAlpha(GetRpClump(), iAlpha);
    }

    CEntity::PreRender();

    if (m_fScale != 1.0F || objectFlags.bIsScaled)
    {
        auto vecScale = CVector(m_fScale, m_fScale, m_fScale);
        CEntity::UpdateRwMatrix();
        RwMatrixScale(CEntity::GetModellingMatrix(), &vecScale, RwOpCombineType::rwCOMBINEPRECONCAT);
        CEntity::UpdateRwFrame();
        objectFlags.bIsScaled = true;
        if (objectFlags.bIsScaled)
            objectFlags.bIsScaled = false; //BUG? It's unsetting the flag straight after setting it
    }

    if (GetRwObject() && RwObjectGetType(GetRwObject()) == rpCLUMP)
        CEntity::UpdateRpHAnim();
}

// 0x59F180
void CObject::Render() {
    if (objectFlags.bDoNotRender)
        return;

    const auto iRefModel = m_nRefModelIndex;
    if (iRefModel != -1 && IsTemporary() && objectFlags.bChangesVehColor) {
        auto* vehModelInfo = CModelInfo::GetModelInfo(iRefModel)->AsVehicleModelInfoPtr();
        CVehicleModelInfo::ms_pRemapTexture = m_pRemapTexture;
        vehModelInfo->SetVehicleColour(m_nCarColor[0], m_nCarColor[1], m_nCarColor[2], m_nCarColor[3]);
    }

    CEntity::Render();
}

// 0x554FA0
bool CObject::SetupLighting() {
    if (physicalFlags.bRenderScorched) {
        WorldReplaceNormalLightsWithScorched(Scene.m_pRpWorld, 0.18F);
        return true;
    }

    if (m_bLightObject) {
        ActivateDirectional();
        return CRenderer::SetupLightingForEntity(this);
    }

    return false;
}

// 0x553E10
void CObject::RemoveLighting(bool bRemove) {
    if (!bRemove)
        return;

    if (!physicalFlags.bRenderScorched)
        CPointLights::RemoveLightsAffectingObject();

    SetAmbientColours();
    DeActivateDirectional();
}

// 0x5D2870 - Deserializes object from save storage buffer
bool CObject::Load() {
    auto size = CGenericGameStorage::LoadDataFromWorkBuffer<uint32>();
    auto data = CGenericGameStorage::LoadDataFromWorkBuffer<CObjectSaveStructure>();
    assert(size == sizeof(data)); // Check structure size.
    data.Extract(this);
    return true;
}

// 0x5D2830 - Serializes object to save storage buffer
bool CObject::Save() {
    CObjectSaveStructure data;
    data.Construct(this);
    CGenericGameStorage::SaveDataToWorkBuffer<uint32>(sizeof(CObjectSaveStructure));
    CGenericGameStorage::SaveDataToWorkBuffer(data);
    return true;
}

// 0x44A4D0
void CObject::ProcessGarageDoorBehaviour() {
    if (m_nGarageDoorGarageIndex < 0)
        m_nGarageDoorGarageIndex = static_cast<int8>(CGarages::FindGarageForObject(this));

    if (m_nGarageDoorGarageIndex < 0)
        return;

    const auto& vecDummyPos = m_pDummyObject->GetPosition();
    auto* mi = GetModelInfo();
    const auto fHeight = mi->GetColModel()->GetBoundingBox().GetHeight() - 0.1f;
    const auto& garage = CGarages::GetGarage(m_nGarageDoorGarageIndex);
    if (garage.m_bDoorOpensUp) {
        m_matrix->GetPosition().z = vecDummyPos.z + fHeight * garage.m_fDoorPosition * 0.48F;
        float fDoorPos = garage.m_fDoorPosition;
        if (garage.m_bDoorGoesIn)
            fDoorPos = -fDoorPos;

        CGarage::BuildRotatedDoorMatrix(this, fDoorPos);
    } else {
        if (garage.m_nType == eGarageType::HANGAR_AT400)
            m_matrix->GetPosition().z = vecDummyPos.z - fHeight * garage.m_fDoorPosition;
        else if (garage.m_nType == eGarageType::HANGAR_ABANDONED_AIRPORT)
            m_matrix->GetPosition().x = vecDummyPos.x - garage.m_fDoorPosition * m_matrix->GetRight().x * 14.0F;
        else
            m_matrix->GetPosition().z = vecDummyPos.z + fHeight * garage.m_fDoorPosition * 0.90909088F; // exe 0x44A5E0: multiplies by the float constant 0x3F68BA2E at 0x8599A0 (not a division by 1.1F)
    }

    SetUsesCollision(garage.m_bDoorClosed);
    CEntity::UpdateRwMatrix();
    CEntity::UpdateRwFrame();
}

// 0x59F120
bool CObject::CanBeDeleted() const {
    switch (m_nObjectType) {
    case eObjectType::OBJECT_MISSION:
    case eObjectType::OBJECT_TYPE_CUTSCENE:
    case eObjectType::OBJECT_TYPE_DECORATION:
    case eObjectType::OBJECT_MISSION2:
        return false;

    default:
        return true;
    }
}

// 0x59F160
void CObject::SetRelatedDummy(CDummyObject* relatedDummy) {
    assert(relatedDummy);
    m_pDummyObject = relatedDummy;
    m_pDummyObject->RegisterReference(reinterpret_cast<CEntity**>(&m_pDummyObject));
}

// 0x59F2D0
bool CObject::TryToExplode() {
    if (!m_pObjectInfo->m_bCausesExplosion)
        return false;

    if (objectFlags.bIsExploded)
        return false;

    objectFlags.bIsExploded = true;
    Explode();
    return true;
}

// 0x59F300
void CObject::SetObjectTargettable(bool targetable) {
    objectFlags.bIsTargetable = targetable;
}

// 0x59F320
bool CObject::CanBeTargetted() const {
    return objectFlags.bIsTargetable;
}

// 0x59F330
void CObject::RefModelInfo(int32 modelIndex) {
    m_nRefModelIndex = modelIndex;
    CModelInfo::GetModelInfo(modelIndex)->AddRef();
}

// 0x59F350
void CObject::SetRemapTexture(RwTexture* remapTexture, int16 txdIndex) {
    m_pRemapTexture = remapTexture;
    m_wRemapTxd = txdIndex;
    if (txdIndex != -1)
        CTxdStore::AddRef(txdIndex);
}

// 0x59F380
float CObject::GetRopeHeight() {
    const auto ropeIndex = CRopes::FindRope(NOTSA_PTR_ID32(this));
    return CRopes::GetRope(ropeIndex).m_fSegmentLength;
}

// 0x59F3A0
void CObject::SetRopeHeight(float height) {
    const auto ropeIndex = CRopes::FindRope(NOTSA_PTR_ID32(this));
    CRopes::GetRope(ropeIndex).m_fSegmentLength = height;
}

// 0x59F3C0
CEntity* CObject::GetObjectCarriedWithRope() {
    const auto ropeIndex = CRopes::FindRope(NOTSA_PTR_ID32(this));
    return CRopes::GetRope(ropeIndex).m_pAttachedEntity;
}

// 0x59F3E0
void CObject::ReleaseObjectCarriedWithRope() {
    const auto ropeIndex = CRopes::FindRope(NOTSA_PTR_ID32(this));
    CRopes::GetRope(ropeIndex).ReleasePickedUpObject();
}

// 0x59F400
void CObject::AddToControlCodeList() {
   m_pControlCodeList = CWorld::ms_listObjectsWithControlCode.AddItem(this);
}

// 0x59F450
void CObject::RemoveFromControlCodeList() {
    if (!m_pControlCodeList)
        return;

    CWorld::ms_listObjectsWithControlCode.DeleteNode(m_pControlCodeList);
    m_pControlCodeList = nullptr;
}

// 0x59F4B0
void CObject::ResetDoorAngle() {
    if (!physicalFlags.bDisableMoveForce || m_fDoorStartAngle <= -1000.0F)
        return;

    CPlaceable::SetHeading(m_fDoorStartAngle);
    SetIsStatic(true);
    ResetMoveSpeed();
    ResetTurnSpeed();
    ResetFrictionMoveSpeed();
    ResetFrictionTurnSpeed();
    CEntity::UpdateRwMatrix();
    CEntity::UpdateRwFrame();
}

// 0x59F5C0
void CObject::LockDoor() {
    objectFlags.bIsDoorOpen = false;
    physicalFlags.bCollidable = true;
    physicalFlags.bDisableCollisionForce = true;
    ResetDoorAngle();
}

// 0x59F840
void CObject::Init() {
    SetTypeObject();
    m_pObjectInfo = &CObjectData::GetDefault();
    m_nColDamageEffect = COL_DAMAGE_EFFECT_NONE;
    m_nSpecialColResponseCase = COL_SPECIAL_RESPONSE_NONE;
    m_nObjectType = eObjectType::OBJECT_GAME;
    SetIsStatic(true);

    m_nObjectFlags &= 0xFC000000 | 0x40000;
    objectFlags.bCanBeAttachedToMagnet = true; // exe 0x59F882..0x59F887: `and 0xFC040000; or 0x40000`
    if (m_nModelIndex == 0xFFFF) {
        objectFlags.bHasNoModel = false;
    } else {
        CObjectData::SetObjectData(m_nModelIndex, *this);
        auto* mi = GetModelInfo();
        if (mi->GetColModel()->m_bHasCollisionVolumes) {
            CColStore::AddRef(mi->GetColModel()->m_nColSlot);
            objectFlags.bHasNoModel = true;
        }

        // exe 0x59F8DC: the sway centre-of-mass test is NOT inside the has-collision-volumes branch (the `je` of that branch lands on it)
        auto* ami = mi->AsAtomicModelInfoPtr();
        if (ami && ami->SwaysInWind() && !physicalFlags.bDisableCollisionForce) {
            auto& bbox = mi->GetColModel()->GetBoundingBox();
            m_vecCentreOfMass.z = bbox.m_vecMin.z + bbox.GetHeight() * 0.2F;
        }
    }

    if (physicalFlags.bDisableMoveForce) {
        if (auto* cd = CEntity::GetColModel()->m_pColData) {
            cd->m_nNumSpheres = 0;
        }
    }

    m_fHealth = 1000.0F;
    m_fDoorStartAngle = -1001.0F;
    m_nRemovalTime = 0;
    m_nBonusValue = 0;
    m_wCostValue = 0;
    std::ranges::fill(m_nCarColor, 0);

    m_nRefModelIndex = -1;
    m_nGarageDoorGarageIndex = -1;
    m_nLastWeaponDamage = -1;
    m_pFire = nullptr;

    if (m_nModelIndex == ModelIndices::MI_BUOY)
        physicalFlags.bTouchingWater = true;

    auto mi = GetModelInfo();
    if (m_nModelIndex != 0xFFFF && mi->GetModelType() == ModelInfoType::MODEL_INFO_WEAPON)
        m_bLightObject = true;

    if (m_nModelIndex == ModelIndices::MI_MLAMPPOST
        || m_nModelIndex == ModelIndices::MI_TRAFFICLIGHTS_MIAMI
        || m_nModelIndex == ModelIndices::MI_TRAFFICLIGHTS_VEGAS
        || m_nModelIndex == ModelIndices::MI_TRAFFICLIGHTS_TWOVERTICAL
        || m_nModelIndex == ModelIndices::MI_SINGLESTREETLIGHTS1
        || m_nModelIndex == ModelIndices::MI_SINGLESTREETLIGHTS2
        || m_nModelIndex == ModelIndices::MI_SINGLESTREETLIGHTS3
        || m_nModelIndex == ModelIndices::MI_DOUBLESTREETLIGHTS
        || m_nModelIndex != 0xFFFF && mi->AsAtomicModelInfoPtr() && mi->SwaysInWind()
    ) {
        objectFlags.bIsLampPost = true;
    } else {
        objectFlags.bIsLampPost = false;
    }

    objectFlags.bIsTargetable = false;
    physicalFlags.bAttachedToEntity = false;

    SetAreaCode(AREA_CODE_13);
    m_wRemapTxd = -1;
    m_pRemapTexture = nullptr;
    m_pControlCodeList = nullptr;

    if (m_nModelIndex == ModelIndices::MI_SAMSITE
        || m_nModelIndex == ModelIndices::MI_SAMSITE2
        || m_nModelIndex == ModelIndices::MI_TRAINCROSSING
        || m_nModelIndex == ModelIndices::MI_TRAINCROSSING1
        || m_nModelIndex == ModelIndices::MI_MAGNOCRANE
        || m_nModelIndex == ModelIndices::MI_CRANETROLLEY
        || m_nModelIndex == ModelIndices::MI_QUARRYCRANE_ARM
        || CGarages::IsModelIndexADoor(static_cast<int16>(m_nModelIndex))
    ) {
        AddToControlCodeList();
    }

    m_nBurnTime = 0;
    m_fScale = 1.0F;

    m_nColLighting.day = 0x8;
    m_nColLighting.night = 0x4;
    m_nStreamedScriptBrainToLoad = -1;
}

// 0x59FB50
void CObject::DoBurnEffect() const {
    const auto& box = GetModelInfo()->GetColModel()->GetBoundingBox();
    const auto& vecSize = box.GetSize();
    const auto nUsedSize = NOTSA_FTOL_SC(int32, vecSize.x * vecSize.y * vecSize.z * m_fBurnDamage * 0.05F); // exe 0x59FBC3: multiplies by the float 0.05f (0x858C28), no division by 20
    if (nUsedSize <= 0)
        return;

    for (auto i = 0; i < nUsedSize; ++i) {
        const auto fRandX = CGeneral::GetRandomNumberInRange(box.m_vecMin.x, box.m_vecMax.x);
        const auto fRandY = CGeneral::GetRandomNumberInRange(box.m_vecMin.y, box.m_vecMax.y);
        const auto fRandZ = CGeneral::GetRandomNumberInRange(box.m_vecMin.z, box.m_vecMax.z);
        auto vecParticlePos = m_matrix->TransformPoint(CVector(fRandX, fRandY, fRandZ));

        g_fx.m_SmokeII3expand->AddParticle(vecParticlePos, { 0.0F, 0.0F, 0.02F }, 0.0F, FxPrtMult_c(0.0F, 0.0F, 0.0F, 1.0F, 1.0F, 1.0F, 0.4F));
    }
}

// 0x59FD00
void CObject::GetLightingFromCollisionBelow() {
    CColPoint colPoint{};
    CEntity* entity;
    if (CWorld::ProcessVerticalLine(GetPosition(), -1000.0F, colPoint, entity, true, false, false, false, true)) {
        m_nColLighting = colPoint.m_nLightingB;
    }
}

// 0x5A07D0
void CObject::ProcessSamSiteBehaviour() {
    if (objectFlags.bIsBroken)
        return;

    const auto& vecPos = GetPosition();
    bool bDisabled = bAircraftCarrierSamSiteDisabled;
    if (vecPos.x >= -1000) {
        bDisabled = bArea51SamSiteDisabled;
    }
    if (bDisabled) {
        return;
    }

    CEntity* targetEntity = nullptr;
    auto fHeading = CGeneral::GetATanOfXY(m_matrix->GetForward().x, m_matrix->GetForward().y); // 0x5A081F (stored as float)
    auto* playerVeh = FindPlayerVehicle();
    if (!playerVeh
        || playerVeh->GetVehicleAppearance() == eVehicleAppearance::VEHICLE_APPEARANCE_BIKE
        || playerVeh->GetVehicleAppearance() == eVehicleAppearance::VEHICLE_APPEARANCE_AUTOMOBILE
    ) {
        auto* player = FindPlayerPed();
        if (player->GetIntelligence()->GetTaskJetPack()) {
            targetEntity = player;
        }
    } else {
        targetEntity = playerVeh;
    }

    if (targetEntity) {
        auto& vecTargetPos = targetEntity->GetPosition();
        if (vecPos.z - 2.0F <= vecTargetPos.z // 0x5A08C1: `fld this.z; fsub 2.0; fcomp target.z` (the port added 2 to the target instead)
            && vecTargetPos.y <= 2100.0F
        ) {
            const auto vecDir = vecTargetPos - vecPos;
            // 0x5A093C: `fst` spills a float copy of the atan result (`fAngle`), the unrounded value itself stays on the x87 stack for the `fsub`
            const auto fAngleExt = CGeneral::GetATanOfXYExt(vecDir.x, vecDir.y);
            const auto fAngle    = (float)fAngleExt;

            // `fAngle - fHeading`, then the inlined `LimitRadianAngle` loops (0x5A094C..0x5A09A3); NaN skips both loops
            x87d fAngleDiffExt = X87R(fAngleExt - (double)fHeading);
            while (fAngleDiffExt > PI) {
                fAngleDiffExt -= 2.0f * PI; // 0x858CBC
            }
            while (fAngleDiffExt < -PI) {
                fAngleDiffExt += 2.0f * PI;
            }
            const auto fAngleDiff = (float)fAngleDiffExt;

            float fNewAngle;
            const auto fTimeStep = CTimer::GetTimeStep() * 0.05f; // 0x858C28 (`fmul`, not a division by 20)
            if (!(std::fabs(fAngleDiff) > fTimeStep)) // 0x5A09C8: FCOMP + `test ah, 0x41` + `jne` (taken for <=, and for NaN)
                fNewAngle = fAngle;
            else if (fAngleDiff < 0.0F)
                fNewAngle = fHeading - fTimeStep;
            else
                fNewAngle = fHeading + fTimeStep;

            CPlaceable::SetHeading(fNewAngle - HALF_PI);
            CEntity::UpdateRwMatrix();
            CEntity::UpdateRwFrame();

            auto vecShootDir = vecPos - vecTargetPos;
            if (!(vecShootDir.Magnitude2D() < 120.0F)) // 0x5A0A83: FCOMP + `test ah, 5` + `jp` (NaN returns)
                return;

            if (!(std::fabs(fAngleDiff) < 0.1F) || CTimer::GetTimeInMS() / 4000 == CTimer::GetPreviousTimeInMS() / 4000) // 0x5A0AAB (NaN returns)
                return;

            auto vecRocketDir = m_matrix->GetForward() + m_matrix->GetUp();
            const auto vecSrcPos = m_matrix->TransformPoint(CVector(0.0F, 2.0F, 4.0F));
            CProjectileInfo::AddProjectile(this, eWeaponType::WEAPON_ROCKET_HS, vecSrcPos, 0.0F, &vecRocketDir, targetEntity);
            return;
        }
    }

    fHeading += CTimer::GetTimeStep() * 0.005F; // 0x5A0A00: `fmul [0x858B4C]` (not a division by 200)
    CPlaceable::SetHeading(fHeading - HALF_PI);
    CEntity::UpdateRwMatrix();
    CEntity::UpdateRwFrame();
}

// 0x5A0B50
void CObject::ProcessTrainCrossingBehaviour() {
    if (!(static_cast<uint8>(CTimer::GetFrameCounter() + m_nRandomSeedUpperByte) & 0x10)) {
        const auto& vecPos = GetPosition();
        const auto bWasEnabled = objectFlags.bTrainCrossEnabled;
        objectFlags.bTrainCrossEnabled = false;
        auto* train = CTrain::FindNearestTrain(vecPos, true);
        if (train) {
            auto vecDist = train->GetPosition() - vecPos;
            if (vecDist.Magnitude2D() < 120.0F)
                objectFlags.bTrainCrossEnabled = true;
        }

        if (m_nModelIndex == ModelIndices::MI_TRAINCROSSING1 && objectFlags.bTrainCrossEnabled != bWasEnabled) {
            const auto& dummyPos = m_pDummyObject->GetPosition();
            ThePaths.SetLinksBridgeLights(dummyPos.x - 12.0F, dummyPos.x + 12.0F, dummyPos.y - 12.0F, dummyPos.y + 12.0F, !bWasEnabled);
        }
    }

    if (m_nModelIndex == ModelIndices::MI_TRAINCROSSING1)
        return;

    const float fAngle = x87::acos(m_matrix->GetUp().z);
    const auto fTimeStep = CTimer::GetTimeStep() * 0.005F; // exe 0x5A0CE7: multiplies by the float 0.005f (0x858B4C), no division by 200
    if (objectFlags.bTrainCrossEnabled)
        SetMatrixForTrainCrossing(m_matrix, std::max(0.0F, fAngle - fTimeStep));
    else
        SetMatrixForTrainCrossing(m_matrix, std::min(PI * 0.43F, fAngle + fTimeStep));

    CEntity::UpdateRwMatrix();
    CEntity::UpdateRwFrame();
}

// 0x5A0D90
void CObject::ObjectDamage(float damage, const CVector* fxOrigin, const CVector* fxDirection, CEntity* damager, eWeaponType weaponType) {
    if (!GetUsesCollision())
        return;

    if (weaponType == eWeaponType::WEAPON_UNIDENTIFIED && damager && damager->GetIsTypeVehicle())
        weaponType = eWeaponType::WEAPON_RUNOVERBYCAR;

    if (!CPhysical::CanPhysicalBeDamaged(weaponType, nullptr))
        return;

    m_fHealth -= damage * m_pObjectInfo->m_fColDamageMultiplier;
    m_fHealth = std::max(0.0F, m_fHealth);

    if (!m_nColDamageEffect || physicalFlags.bInvulnerable && damager != FindPlayerPed() && damager != FindPlayerVehicle())
        return;

    // Big Smoke crack palace wall break checks
    if (m_nModelIndex == ModelIndices::MI_IMY_SHASH_WALL) {
        if (!damager)
            return;

        if (damager->GetIsTypePed()) {
            auto* ped = damager->AsPed();
            if (!ped->bInVehicle || !ped->m_pVehicle || ped->m_pVehicle->m_nModelIndex != MODEL_SWATVAN)
                return;
        } else if (damager->GetIsTypeVehicle()) {
            if (damager->m_nModelIndex != MODEL_SWATVAN)
                return;
        } else
            return;
    }

    if (damager && damager->m_nModelIndex == MODEL_FORKLIFT)
        return;

    m_nLastWeaponDamage = weaponType;
    bool bWasDestroyed = false;

    if (damage * m_pObjectInfo->m_fColDamageMultiplier > 150.0F || m_fHealth == 0.0F) {
        switch (m_nColDamageEffect) {
        case COL_DAMAGE_EFFECT_CHANGE_MODEL:
            if (!m_bRenderDamaged) {
                bWasDestroyed = true;
                DeleteRwObject();
            }
            m_bRenderDamaged = true;
            break;

        case COL_DAMAGE_EFFECT_SMASH_COMPLETELY:
            SetUsesCollision(false);
            SetIsVisible(false);
            if (!CEntity::GetIsStatic())
                CPhysical::RemoveFromMovingList();

            CEntity::SetIsStatic(true); // exe: `or [this+0x1C], 4`, not the virtual CObject::SetIsStatic (it also clears bDoorHitEndStop)
            physicalFlags.bExplosionProof = true;
            ResetMoveSpeed();
            ResetTurnSpeed();
            DeleteRwObject();
            bWasDestroyed = true;
            break;

        case COL_DAMAGE_EFFECT_CHANGE_THEN_SMASH:
            if (m_bRenderDamaged) {
                SetUsesCollision(false);
                SetIsVisible(false);
                if (!CEntity::GetIsStatic()) {
                    CPhysical::RemoveFromMovingList();
                }

                CEntity::SetIsStatic(true); // exe: `or [this+0x1C], 4`, not the virtual CObject::SetIsStatic (it also clears bDoorHitEndStop)
                physicalFlags.bExplosionProof = true;
                ResetMoveSpeed();
                ResetTurnSpeed();
                DeleteRwObject();
                bWasDestroyed = true;
            } else {
                DeleteRwObject();
                m_bRenderDamaged = true;
            }
            break;

        case COL_DAMAGE_EFFECT_BREAKABLE:
        case COL_DAMAGE_EFFECT_BREAKABLE_REMOVED: {
            const auto bJustFaces = damage * m_pObjectInfo->m_fColDamageMultiplier > m_pObjectInfo->m_fSmashMultiplier * 150.0F;
            g_breakMan.Add(this, &m_pObjectInfo->m_vecBreakVelocity, m_pObjectInfo->m_fBreakVelocityRand, bJustFaces);

            SetUsesCollision(false);
            SetIsVisible(false);
            if (!CEntity::GetIsStatic())
                CPhysical::RemoveFromMovingList();

            CEntity::SetIsStatic(true); // exe: `or [this+0x1C], 4`, not the virtual CObject::SetIsStatic (it also clears bDoorHitEndStop)
            physicalFlags.bExplosionProof = true;
            ResetMoveSpeed();
            ResetTurnSpeed();
            objectFlags.bIsBroken = true;
            DeleteRwObject();
            bWasDestroyed = true;
            break;
        }
        }

        if (!GetUsesCollision() && !GetIsVisible()) {
            m_fHealth = 0.0F;
        }
    }

    bool bExploded = false;
    if (bWasDestroyed) {
        if (TryToExplode()) {
            bExploded = true;
        }
        AudioEngine.ReportObjectDestruction(this); // todo: Add check ``if bExploded``?
    }

    // Particle creation
    if (bWasDestroyed && bExploded)
        return;

    switch (m_pObjectInfo->m_nFxType) {
    case eObjectFxType::NO_FX:
        return;
    case eObjectFxType::PLAY_ON_HIT_DESTROYED:
        break;
    case eObjectFxType::PLAY_ON_DESTROYED:
        if (bWasDestroyed) {
            break;
        }
        return;
    case eObjectFxType::PLAY_ON_HIT:
        if (!bWasDestroyed && damage > 30.0f) { // 0x5A10FF: a destroyed object only plays types 2 and 3
            break;
        }
        return;
    default:
        return;
    }

    if (m_pObjectInfo->m_vFxOffset.x < -500.0F) {
        if (!fxOrigin)
            return;

        RwMatrix particleMat;
        g_fx.CreateMatFromVec(&particleMat, fxOrigin, fxDirection);
        auto* fxSystem = g_fxMan.CreateFxSystem(m_pObjectInfo->m_pFxSystemBP, particleMat, nullptr, false);
        if (fxSystem)
            fxSystem->PlayAndKill();

        return;
    }

    auto vecPoint = m_matrix->TransformPoint(m_pObjectInfo->m_vFxOffset);
    vecPoint += GetPosition();
    auto* fxSystem = g_fxMan.CreateFxSystem(m_pObjectInfo->m_pFxSystemBP, vecPoint, nullptr, false);
    if (fxSystem)
        fxSystem->PlayAndKill();
}

// 0x5A1340
void CObject::Explode() {
    CVector vecPos = GetPosition();
    vecPos.z += 0.5F;
    auto* player = FindPlayerPed();
    CExplosion::AddExplosion(this, player, eExplosionType::EXPLOSION_OBJECT, vecPos, 100, true, -1.0F, false);
    if (m_nColDamageEffect == COL_DAMAGE_EFFECT_BREAKABLE || m_nColDamageEffect == COL_DAMAGE_EFFECT_BREAKABLE_REMOVED) {
        vecPos.z -= 1.0F;
        auto vecDir = CVector(0.0F, 0.0F, 1.0F);
        ObjectDamage(10'000.0F, &vecPos, &vecDir, this, eWeaponType::WEAPON_EXPLOSION);
    } else if (!physicalFlags.bDisableCollisionForce) {
        // exe 0x5A13E9..0x5A1431: x and y get `(float)((rand() & 0xFF) - 128) * 0.0002f` (const 0x85A7D0), not a float-range random
        m_vecMoveSpeed.z += 0.5F;
        m_vecMoveSpeed.x += static_cast<float>(static_cast<int32>(CGeneral::GetRandomNumber() & 0xFF) - 0x80) * 0.0002F;
        m_vecMoveSpeed.y += static_cast<float>(static_cast<int32>(CGeneral::GetRandomNumber() & 0xFF) - 0x80) * 0.0002F;

        if (GetIsStatic()) {
            SetIsStatic(false);
            CPhysical::AddToMovingList();
        }
    }

    if (m_pObjectInfo->m_nFxType == eObjectFxType::PLAY_ON_DESTROYED) {
        auto vecPoint = m_matrix->TransformPoint(m_pObjectInfo->m_vFxOffset);
        vecPoint += GetPosition();
        auto* fxSystem = g_fxMan.CreateFxSystem(m_pObjectInfo->m_pFxSystemBP, vecPoint, nullptr, false);
        if (fxSystem)
            fxSystem->PlayAndKill();
    }
}

// 0x5A1580
void CObject::ObjectFireDamage(float damage, CEntity* damager) {
    if (m_nModelIndex != ModelIndices::MI_GRASSPLANT && m_nModelIndex != ModelIndices::MI_GRASSHOUSE)
        return;

    m_fHealth -= damage;
    m_fHealth = std::max(0.0F, m_fHealth);

    if (!m_nColDamageEffect || physicalFlags.bInvulnerable && damager != FindPlayerPed() && damager != FindPlayerVehicle())
        return;

    if (m_nModelIndex == ModelIndices::MI_GRASSPLANT)
    {
        m_fBurnDamage = 1.0F - m_fHealth * 0.0005F; // exe 0x5A1620: multiplies by the float constant 0.0005f (0x859978), no division by 2000
        m_nBurnTime = CTimer::GetTimeInMS() + 3000;
    }

    if (m_fHealth != 0.0F)
        return;

    m_nBurnTime = 0;

    if (m_nColDamageEffect == COL_DAMAGE_EFFECT_BREAKABLE
     || m_nColDamageEffect == COL_DAMAGE_EFFECT_BREAKABLE_REMOVED
    ) {
        if (!objectFlags.bIsBroken)
            AudioEngine.ReportObjectDestruction(this);

        g_breakMan.Add(this, &m_pObjectInfo->m_vecBreakVelocity, m_pObjectInfo->m_fBreakVelocityRand, true);

        SetUsesCollision(false);
        SetIsVisible(false);
        if (!CEntity::GetIsStatic())
            CPhysical::RemoveFromMovingList();

        CEntity::SetIsStatic(true); // exe 0x5A16F0: `or [this+0x1C], 4` - not the virtual CObject::SetIsStatic, which would also clear physicalFlags.bDoorHitEndStop
        physicalFlags.bExplosionProof = true;
        ResetMoveSpeed();
        ResetTurnSpeed();
        objectFlags.bIsBroken = true;
        DeleteRwObject();
    } else if (m_nColDamageEffect == COL_DAMAGE_EFFECT_CHANGE_MODEL && !m_bRenderDamaged) {
        m_bRenderDamaged = true;
        DeleteRwObject();
        CShadows::AddPermanentShadow(eShadowType::SHADOW_DEFAULT, gpShadowHeliTex, &GetPosition(), 3.0F, 0.0F, 0.0F, -3.0F, 200, 0, 0, 0, 10.0F, 30'000, 1.0F);
    }
}

// 0x5A1840
void CObject::TryToFreeUpTempObjects(int32 numObjects) {
    if (numObjects <= 0)
        return;

    for (auto& obj : NOTSA_EXE_OR(GetObjectPool()->GetAllValidReverse(), GetObjectPool()->GetAllValid())) {
        if (numObjects <= 0) // exe 0x5A1868: the loop stops as soon as the requested number has been freed
            break;
        if (obj.IsTemporary() && !obj.IsVisible()) {
            CWorld::Remove(&obj);
            delete &obj;
            --numObjects;
        }
    }
}

// 0x5A18B0
void CObject::DeleteAllTempObjects() {
    for (auto& obj : GetObjectPool()->GetAllValid()) {
        if (obj.IsTemporary()) {
            CWorld::Remove(&obj);
            delete &obj;
        }
    }
}

// 0x5A1910
void CObject::DeleteAllMissionObjects() {
    for (auto& obj : GetObjectPool()->GetAllValid())  {
        if (obj.IsMissionObject()) {
            CWorld::Remove(&obj);
            delete &obj;
        }
    }
}

// 0x5A1980
void CObject::DeleteAllTempObjectsInArea(CVector point, float radius) {
    for (auto& obj : GetObjectPool()->GetAllValid()) {
        if (!obj.IsTemporary())
            continue;

        if (DistanceBetweenPointsSquared(obj.GetPosition(), point) < sq(radius)) {
            CWorld::Remove(&obj);
            delete &obj;
        }
    }
}

bool CObject::IsCraneMovingPart() const {
    return notsa::contains<eModelID>({
        ModelIndices::MI_CRANE_MAGNET,
        ModelIndices::MI_CRANE_HARNESS,
        ModelIndices::MI_MINI_MAGNET,
        ModelIndices::MI_WRECKING_BALL,
    }, GetModelId());
}

// 0x5A1AB0
void CObject::GrabObjectToCarryWithRope(CPhysical* attachTo) {
    // 0x5A1AB0: the grabbed entity goes into the rope's `m_pRopeAttachObject` slot (+0x318, reference registered there) and it is the rope's HOOK object (`m_pAttachedEntity`, +0x314)
    // that is moved to the top of the grabbed entity (its matrix applied to (0, 0, pickup height)) and loses its collision
    const auto iRopeInd = CRopes::FindRope(NOTSA_PTR_ID32(this));
    auto& rope = CRopes::GetRope(iRopeInd);
    rope.ReleasePickedUpObject();
    rope.m_pRopeAttachObject = attachTo;
    attachTo->RegisterReference(&rope.m_pRopeAttachObject);

    auto vecRopePoint = CVector();
    vecRopePoint.z = CRopes::FindPickupHeight(attachTo);
    vecRopePoint = attachTo->m_matrix->TransformPoint(vecRopePoint);

    rope.m_pAttachedEntity->SetPosn(vecRopePoint);
    rope.m_pAttachedEntity->SetUsesCollision(false);
}

// 0x5A1B60
bool CObject::CanBeUsedToTakeCoverBehind() {
    if (m_nObjectType == eObjectType::OBJECT_MISSION)
        return false;

    if (m_nModelIndex == ModelIndices::MI_FIRE_HYDRANT)
        return true;

    auto* mi = GetModelInfo();
    if (mi->AsAtomicModelInfoPtr() && mi->AsAtomicModelInfoPtr()->IsBreakableStatuePart())
        return false;

    const auto fHeight = mi->GetColModel()->GetBoundingBox().GetHeight();
    if (fHeight <= 0.75F || fHeight >= 1.25F || GetUp().z <= 0.9F)
        return false;

    return true;
}

// 0x5A1F60
CObject* CObject::Create(int32 modelIndex, bool bUnused) {
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog150Row("Create.model", nullptr, modelIndex); // BOOTLOG150
#endif
    GetObjectPool()->SetDealWithNoMemory(true);
    auto* obj = new CObject(modelIndex, false); //BUG? most likely the unused parameter was supposed to be passed to the constructor
    GetObjectPool()->SetDealWithNoMemory(false);

    if (obj)
        return obj;

    TryToFreeUpTempObjects(5);
    g_waterCreatureMan.TryToFreeUpWaterCreatures(5);

    return new CObject(modelIndex, false);
}

// 0x5A2070
CObject* CObject::Create(CDummyObject* dummyObject) {
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog150Row("Create.dummy", nullptr, dummyObject ? (int)dummyObject->m_nModelIndex : -1); // BOOTLOG150
#endif
    GetObjectPool()->SetDealWithNoMemory(true);
    auto* obj = new CObject(dummyObject);
    GetObjectPool()->SetDealWithNoMemory(false);

    if (obj)
        return obj;

    TryToFreeUpTempObjects(5);
    g_waterCreatureMan.TryToFreeUpWaterCreatures(5);

    return new CObject(dummyObject);
}

// 0x59F200
void CObject::SetMatrixForTrainCrossing(CMatrix* matrix, float fAngle) {
    auto vecForward = CrossProduct(CVector(0.0F, 0.0F, 1.0F), matrix->GetRight());
    // 0x59F200: fcos stays in the register (extended), so the products are formed with the UNROUNDED cosine; x and y get `+ 0.0f * sin` added (0 * sin(fsin) stored as float),
    // z gets the sine rounded to float (it is stored / reloaded) added
    const double fCos = x87::cos(fAngle);
    const double fSin = x87::sin(fAngle);
    const float  zeroSin = (float)(X87R(0.0f * fSin));
    const float  sinF    = (float)fSin;
    vecForward.x = (float)((x87d)zeroSin + (double)(float)(X87R((double)vecForward.x * fCos)));
    vecForward.y = (float)((x87d)zeroSin + (double)(float)(X87R((double)vecForward.y * fCos)));
    vecForward.z = (float)((x87d)sinF + (double)(float)(X87R(fCos * (double)vecForward.z)));

    matrix->GetUp() = CrossProduct(matrix->GetRight(), vecForward);
    matrix->GetForward() = vecForward;
}

// 0x5A29A0
void CObject::ProcessControlLogic() {
    if (m_nModelIndex == ModelIndices::MI_SAMSITE || m_nModelIndex == ModelIndices::MI_SAMSITE2)
        ProcessSamSiteBehaviour();

    if (m_nModelIndex == ModelIndices::MI_TRAINCROSSING || m_nModelIndex == ModelIndices::MI_TRAINCROSSING1)
        ProcessTrainCrossingBehaviour();

    if (m_nModelIndex == ModelIndices::MI_MAGNOCRANE
        || m_nModelIndex == ModelIndices::MI_CRANETROLLEY
        || m_nModelIndex == ModelIndices::MI_QUARRYCRANE_ARM
    ) {
        const auto iRopeInd = CRopes::FindRope(NOTSA_PTR_ID32(this));
        uint8 nSegments = 0;
        auto fRopeLengthChange = 0.0F;
        if (iRopeInd >= 0) {
            auto& rope = CRopes::GetRope(iRopeInd);
            nSegments = static_cast<uint8>(rope.m_fSegmentLength * 32.0F);
            fRopeLengthChange = rope.m_fMass * rope.m_fSegmentLength - static_cast<float>(nSegments) * rope.m_fTotalLength;
        }

        if (m_nModelIndex == ModelIndices::MI_MAGNOCRANE) {
            auto vecRopePoint = m_matrix->TransformPoint(CVector(0.0F, 36.64F, -1.69F));
            vecRopePoint.z += fRopeLengthChange;
            CRopes::RegisterRope(NOTSA_PTR_ID32(this), static_cast<uint32>(eRopeType::CRANE_MAGNO), vecRopePoint, false, nSegments, 1u, this, 20'000u);
        } else if (m_nModelIndex == ModelIndices::MI_CRANETROLLEY) {
            const auto nRopeType = static_cast<const uint32>(GetPosition().x >= 0 ? eRopeType::CRANE_TROLLEY : eRopeType::WRECKING_BALL);
            auto vecRopePoint = m_matrix->TransformPoint(CVector(0.0F, 0.0F, 0.0F));
            vecRopePoint.z += fRopeLengthChange;
            CRopes::RegisterRope(NOTSA_PTR_ID32(this), nRopeType, vecRopePoint, false, nSegments, 1u, this, 20'000u);
        } else {
            auto vecRopePoint = m_matrix->TransformPoint(CVector(0.0F, 0.0F, 59.0F));
            vecRopePoint.z += fRopeLengthChange;
            CRopes::RegisterRope(NOTSA_PTR_ID32(this), static_cast<uint32>(eRopeType::QUARRY_CRANE_ARM), vecRopePoint, false, nSegments, 1u, this, 20'000u);
        }
    }

    if (CGarages::IsModelIndexADoor(m_nModelIndex))
        ProcessGarageDoorBehaviour();
}

// 0x5A2B90
bool IsObjectPointerValid_NotInWorld(CObject* object) {
    return GetObjectPool()->IsObjectValid(object);
}

// 0x5A2C20
bool IsObjectPointerValid(CObject* object) {
    if (!GetObjectPool()->IsObjectValid(object))
        return false;

    if (object->m_bIsBIGBuilding)
        return true;

    return !object->m_pCollisionList.IsEmpty();
}
