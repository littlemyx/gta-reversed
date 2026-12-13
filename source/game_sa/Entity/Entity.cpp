/*
    Plugin-SDK file
    Authors: GTA Community. See more here
    https://github.com/DK22Pac/plugin-sdk
    Do not delete this comment block. Respect others' work!
*/
#include "StdInc.h"
#include "portable/statehash.h"

#include "Entity.h"
#include "DbgDangling.h"

#include "PointLights.h"
#include "Escalators.h"
#include "CustomBuildingDNPipeline.h"
#include "ActiveOccluder.h"
#include "Occlusion.h"
#include "MotionBlurStreaks.h"
#include "TagManager.h"
#include "WindModifiers.h"
#include "EntryExitManager.h"
#include "TrafficLights.h"
#include "Glass.h"
#include "TheScripts.h"
#include "Shadows.h"
#include "CustomBuildingRenderer.h"

// Sector indices of CEntity::Add(CRect) 0x5347D0 / CEntity::Remove 0x534AE0, as the exe computes them (CWorld::GetSectorX / GetLodSectorX round the product and the sum to float):
// - sectors: 0x534C79.. `fmul [0x858B38] (0.02f); fadd [0x858B34] (60.0f); fstp qword; call 0x8219F0 (floor); call 0x821B40 (_ftol)`: the sum stays unrounded until the double store
// - lod sectors: 0x534B8D.. `fmul [0x858B4C] (0.005f); fadd [0x858B48] (15.0f); call 0x821B40 (_ftol)`: unrounded sum and TRUNCATION (no floor: a value in (-1, 0) gives 0)
static int32 EntitySectorIdx(float v) {
    const x87d t = (x87d)v * (x87d)0.02f + (x87d)60.0f;
#ifdef NOTSA_PORTABLE
    return std::clamp(NOTSA_FTOL(int32, std::floor(t)), -1, (int32)MAX_SECTORS_X);
#else
    return NOTSA_FTOL(int32, std::floor(t));
#endif
}
static int32 EntityLodSectorIdx(float v) {
    const x87d t = (x87d)v * (x87d)0.005f + (x87d)15.0f;
#ifdef NOTSA_PORTABLE
    return std::clamp(NOTSA_FTOL(int32, t), -1, (int32)MAX_LOD_PTR_LISTS_X);
#else
    return NOTSA_FTOL(int32, t);
#endif
}
void CEntity::InjectHooks() {
    RH_ScopedVirtualClass(CEntity, 0x863928, 22);
    RH_ScopedCategory("Entity");

    RH_ScopedInstall(Constructor, 0x532A90);
    RH_ScopedInstall(Destructor, 0x535E90);

    //RH_ScopedOverloadedInstall(Add, "void", 0x533020, void(CEntity::*)());
    RH_ScopedVMTOverloadedInstall(Add, "rect", 0x5347D0, void(CEntity::*)(const CRect&));
    RH_ScopedVMTInstall(Remove, 0x534AE0);
    RH_ScopedVMTInstall(SetIsStatic, 0x403E20);
    RH_ScopedVMTInstall(SetModelIndex, 0x532AE0);
    RH_ScopedVMTInstall(SetModelIndexNoCreate, 0x533700);
    RH_ScopedVMTInstall(CreateRwObject, 0x533D30);
    RH_ScopedVMTInstall(DeleteRwObject, 0x534030);
    RH_ScopedVMTInstall(GetBoundRect, 0x534120);
    RH_ScopedVMTInstall(ProcessControl, 0x403E40);
    RH_ScopedVMTInstall(ProcessCollision, 0x403E50);
    RH_ScopedVMTInstall(ProcessShift, 0x403E60);
    RH_ScopedVMTInstall(TestCollision, 0x403E70);
    RH_ScopedVMTInstall(Teleport, 0x403E80);
    RH_ScopedVMTInstall(SpecialEntityPreCollisionStuff, 0x403E90);
    RH_ScopedVMTInstall(SpecialEntityCalcCollisionSteps, 0x403EA0);
    RH_ScopedVMTInstall(PreRender, 0x535FA0);
    RH_ScopedVMTInstall(Render, 0x534310);
    RH_ScopedVMTInstall(SetupLighting, 0x553DC0);
    RH_ScopedVMTInstall(RemoveLighting, 0x553370);
    RH_ScopedVMTInstall(FlagToDestroyWhenNextProcessed, 0x403EB0);
    RH_ScopedInstall(UpdateRwFrame, 0x532B00);
    RH_ScopedInstall(UpdateRpHAnim, 0x532B20);
    RH_ScopedInstall(HasPreRenderEffects, 0x532B70);
    RH_ScopedInstall(DoesNotCollideWithFlyers, 0x532D40);
    RH_ScopedInstall(BuildWindSockMatrix, 0x532DB0);
    RH_ScopedInstall(LivesInThisNonOverlapSector, 0x533050);
    RH_ScopedInstall(SetupBigBuilding, 0x533150);
    RH_ScopedInstall(ModifyMatrixForCrane, 0x533170);
    RH_ScopedInstall(PreRenderForGlassWindow, 0x533240);
    RH_ScopedInstall(SetRwObjectAlpha, 0x5332C0);
    RH_ScopedInstall(FindTriggerPointCoors, 0x533380);
    RH_ScopedInstall(GetRandom2dEffect, 0x533410);
    RH_ScopedOverloadedInstall(TransformFromObjectSpace, "ref", 0x5334F0, CVector(CEntity::*)(const CVector&) const);
    RH_ScopedOverloadedInstall(TransformFromObjectSpace, "ptr", 0x533560, CVector*(CEntity::*)(CVector&, const CVector&) const);
    RH_ScopedInstall(CreateEffects, 0x533790);
    RH_ScopedInstall(DestroyEffects, 0x533BF0);
    RH_ScopedInstall(AttachToRwObject, 0x533ED0);
    RH_ScopedInstall(DetachFromRwObject, 0x533FB0);
    RH_ScopedOverloadedInstall(GetBoundCentre, "vec", 0x534250, CVector(CEntity::*)() const);
    RH_ScopedOverloadedInstall(GetBoundCentre, "ref", 0x534290, void(CEntity::*)(CVector&) const);
    RH_ScopedInstall(RenderEffects, 0x5342B0);
    RH_ScopedOverloadedInstall(GetIsTouching, "ent", 0x5343F0, bool(CEntity::*)(CEntity*) const);
    RH_ScopedOverloadedInstall(GetIsTouching, "vec", 0x5344B0, bool(CEntity::*)(const CVector&, float) const);
    RH_ScopedInstall(GetIsOnScreen, 0x534540);
    RH_ScopedInstall(GetIsBoundingBoxOnScreen, 0x5345D0);
    RH_ScopedInstall(ModifyMatrixForTreeInWind, 0x534E90);
    RH_ScopedInstall(ModifyMatrixForBannerInWind, 0x535040);
    RH_ScopedInstall(GetColModel, 0x535300);
    RH_ScopedInstall(CalculateBBProjection, 0x535340);
    RH_ScopedInstall(UpdateAnim, 0x535F00);
    RH_ScopedInstall(IsVisible, 0x536BC0);
    RH_ScopedInstall(GetDistanceFromCentreOfMassToBaseOfModel, 0x536BE0);
    RH_ScopedOverloadedInstall(CleanUpOldReference, "", 0x571A00, void(CEntity::*)(CEntity**));
    RH_ScopedInstall(ResolveReferences, 0x571A40);
    RH_ScopedInstall(PruneReferences, 0x571A90);
    RH_ScopedOverloadedInstall(RegisterReference, "", 0x571B70, void(CEntity::*)(CEntity**));
    RH_ScopedInstall(ProcessLightsForEntity, 0x6FC7A0);
    RH_ScopedInstall(RemoveEscalatorsForEntity, 0x717900);
    RH_ScopedInstall(IsEntityOccluded, 0x71FAE0);
    RH_ScopedInstall(GetModellingMatrix, 0x46A2D0);
    RH_ScopedInstall(UpdateRwMatrix, 0x446F90);

    RH_ScopedInstall(GetIsTypePhysical, 0x4DA030);
    RH_ScopedInstall(GetIsStatic, 0x4633E0);
    RH_ScopedInstall(TreatAsPlayerForCollisions, 0x541F70);

    RH_ScopedGlobalInstall(SetAtomicAlpha, 0x533290);
    RH_ScopedGlobalInstall(SetCompAlphaCB, 0x533280);
    RH_ScopedGlobalInstall(MaterialUpdateUVAnimCB, 0x532D70);
    RH_ScopedGlobalInstall(IsEntityPointerValid, 0x533310);
}

// Initializes a new CEntity instance with default values
// 0x532A90
CEntity::CEntity() : CPlaceable() {
    SetStatus(STATUS_ABANDONED);
    SetType(ENTITY_TYPE_NOTHING);

    m_nFlags = 0;
    SetIsVisible(true);
    SetIsBackfaceCulled(true);

    SetScanCode(0);
    SetAreaCode(AREA_CODE_NORMAL_WORLD);
    m_nModelIndex = MODEL_INVALID;
    m_pRwObject = nullptr;
    SetIplIndex(0);
    m_nRandomSeed = CGeneral::GetRandomNumber();
    m_pReferences = nullptr;
    m_pStreamingLink = nullptr;
    m_NumLodChildren = 0;
    ResetLodChildrenRendered();
    SetLod(nullptr);
}

// Destructor for CEntity, handling cleanup of LOD children,
// RenderWare objects, and resolving any references to this entity
// 0x535E90
CEntity::~CEntity() {
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLogModrw("Dtor", this, (int)m_nModelIndex); // BOOTLOG151 (log only, pure reads)
#endif
    if (GetLod()) {
        GetLod()->RemoveLodChildren();
    }

    CEntity::DeleteRwObject();
    CEntity::ResolveReferences();
}

// Adds the entity to the world sectors based on its current bounding rectangle
// 0x533020
void CEntity::Add() {
    Add(GetBoundRect());
}

// Adds the entity to the appropriate world sectors based on a given rectangle
// The entity is added to LOD sectors if it's a big building, otherwise to regular sectors
// 0x5347D0
void CEntity::Add(const CRect& rect) {
    CRect usedRect = rect;
    if (usedRect.left < -3000.0F) {
        usedRect.left = -3000.0F;
    }
    if (usedRect.right >= 3000.0F) {
        usedRect.right = 2999.0F;
    }
    if (usedRect.bottom < -3000.0F) {
        usedRect.bottom = -3000.0F;
    }
    if (usedRect.top > 3000.0F) { // exe 0x534851: `test ah, 0x41` = strictly greater (left/right/bottom use < / >= / <)
        usedRect.top = 2999.0F;
    }

    if (m_bIsBIGBuilding) {
        CWorld::IterateSectors(EntityLodSectorIdx(usedRect.left), EntityLodSectorIdx(usedRect.bottom), EntityLodSectorIdx(usedRect.right), EntityLodSectorIdx(usedRect.top), [&](int32 x, int32 y) {
            auto& pLodListEntry = CWorld::GetLodPtrList(x, y);
            pLodListEntry.AddItem(this);
            return true;
        });
    } else {
        CWorld::IterateSectors(EntitySectorIdx(usedRect.left), EntitySectorIdx(usedRect.bottom), EntitySectorIdx(usedRect.right), EntitySectorIdx(usedRect.top), [&](int32 x, int32 y) {
            auto& s = CWorld::GetSector(x, y);
            auto& rs = CWorld::GetRepeatSector(x, y);
            const auto  ProcessAddItem = [this]<typename PtrListType>(PtrListType& list) {
                list.AddItem(static_cast<typename PtrListType::ItemType>(this)); // TODO: notsa::cast
            };
            switch (GetType()) {
            case ENTITY_TYPE_DUMMY:    ProcessAddItem(s.Dummies); break;
            case ENTITY_TYPE_VEHICLE:  ProcessAddItem(rs.Vehicles); break;
            case ENTITY_TYPE_PED:      ProcessAddItem(rs.Peds); break;
            case ENTITY_TYPE_OBJECT:   ProcessAddItem(rs.Objects); break;
            case ENTITY_TYPE_BUILDING: ProcessAddItem(s.Buildings); break;
            }
            return true;
        });
    }
}

// Removes the entity from the world sectors it occupies
// 0x534AE0
void CEntity::Remove() {
    auto usedRect = GetBoundRect();
    if (usedRect.left < -3000.0F) {
        usedRect.left = -3000.0F;
    }
    if (usedRect.right >= 3000.0F) {
        usedRect.right = 2999.0F;
    }
    if (usedRect.bottom < -3000.0F) {
        usedRect.bottom = -3000.0F;
    }
    if (usedRect.top > 3000.0F) { // exe 0x534B74: `test ah, 0x41` = strictly greater
        usedRect.top = 2999.0F;
    }

    if (m_bIsBIGBuilding) {
        CWorld::IterateSectors(EntityLodSectorIdx(usedRect.left), EntityLodSectorIdx(usedRect.bottom), EntityLodSectorIdx(usedRect.right), EntityLodSectorIdx(usedRect.top), [&](int32 x, int32 y) {
            auto& list = CWorld::GetLodPtrList(x, y);
            list.DeleteItem(this);
            return true;
        });
    } else {
        CWorld::IterateSectors(EntitySectorIdx(usedRect.left), EntitySectorIdx(usedRect.bottom), EntitySectorIdx(usedRect.right), EntitySectorIdx(usedRect.top), [&](int32 x, int32 y) {
            auto& s = CWorld::GetSector(x, y);
            auto& rs = CWorld::GetRepeatSector(x, y);
            const auto  ProcessDeleteItem = [this]<typename PtrListType>(PtrListType& list) {
                list.DeleteItem(static_cast<typename PtrListType::ItemType>(this)); // TODO: notsa::cast
            };
            switch (GetType()) {
            case ENTITY_TYPE_DUMMY:    ProcessDeleteItem(s.Dummies); break;
            case ENTITY_TYPE_VEHICLE:  ProcessDeleteItem(rs.Vehicles); break;
            case ENTITY_TYPE_PED:      ProcessDeleteItem(rs.Peds); break;
            case ENTITY_TYPE_OBJECT:   ProcessDeleteItem(rs.Objects); break;
            case ENTITY_TYPE_BUILDING: ProcessDeleteItem(s.Buildings); break;
            }
            return true;
        });
    }
}

// Sets the entity's model by index and then creates its RenderWare object
// 0x532AE0
void CEntity::SetModelIndex(uint32 index) {
    SetModelIndexNoCreate(index);
    CreateRwObject();
}

// Sets the entity's model by index without creating its RenderWare object
// Also updates entity flags based on the new model's properties
// 0x533700
void CEntity::SetModelIndexNoCreate(uint32 index) {
    auto mi = CModelInfo::GetModelInfo(index);
    m_nModelIndex = index;

#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog145Set("SetModelIndexNoCreate", this, -1); // BOOTLOG145 (log only)
    notsa::rr::BootLogModrw("SetModel", this, (int)index); // BOOTLOG151 (log only, pure reads)
#endif
    m_bHasPreRenderEffects = HasPreRenderEffects();

    if (mi->GetIsDrawLast()) {
        m_bDrawLast = true;
    }

    if (!mi->IsBackfaceCulled()) {
        SetIsBackfaceCulled(false);
    }

    auto ami = mi->AsAtomicModelInfoPtr();
    if (ami && !ami->bTagDisabled && ami->IsTagModel()) {
        CTagManager::AddTag(*this);
    }
}

// Creates the RenderWare object (RpAtomic or RpClump) for the entity
// This function handles model instantiation, streaming, and effect creation
// 0x533D30
void CEntity::CreateRwObject() {
    if (!GetIsVisible()) {
        return;
    }

    auto* mi = GetModelInfo();

    // Create instance based on damage state
    if (m_bRenderDamaged) {
        CDamageAtomicModelInfo::ms_bCreateDamagedVersion = true;
        m_pRwObject = mi->CreateInstance();
        CDamageAtomicModelInfo::ms_bCreateDamagedVersion = false;
    } else {
        m_pRwObject = mi->CreateInstance();
    }

    if (!GetRwObject()) {
        return;
    }
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog61Rw('C', this); // BOOTLOG61 (log only, pure reads)
    if (notsa::rr::BootLog121ObjWant(this)) { // BOOTLOG121 (log only, pure reads): the m30 palm tree, the frame matrix right after the instance was created
        char mb[400]; notsa::rr::BootLog121RwMat(GetModellingMatrix(), mb, sizeof mb);
        notsa::rr::BootLog121Row(notsa::rr::BL121_OBJ, "rw.create", this, "rwobj,hasMatrix", { (const void*)m_pRwObject, m_matrix ? 1 : 0 }, false, true, mb);
    }
    if (notsa::rr::Mr79Want(m_nModelIndex)) { // BOOTLOG79 (log only, pure reads)
        const auto& p = GetPosition(); const float h = GetHeading(); uint32 hb; std::memcpy(&hb, &h, 4);
        notsa::rr::BootLog79(m_nModelIndex, "C", "ent=%p type=%d pos=%.3f,%.3f,%.3f heading=%.9g/%08x", (const void*)this, (int)GetType(), p.x, p.y, p.z, h, hb);
    }
#endif

    // Update building counter and RenderWare state
    if (GetIsTypeBuilding()) {
        gBuildings++;
    }
    UpdateRwMatrix();

    // Handle different RenderWare object types
    switch (RwObjectGetType(GetRwObject())) {
    case rpATOMIC:
        if (CTagManager::IsTag(*this)) {
            CTagManager::ResetAlpha(*this);
        }
        CCustomBuildingDNPipeline::PreRenderUpdate(GetRpAtomic(), true);
        break;
    case rpCLUMP:
        if (mi->bIsRoad) {
            // Add to moving list for road objects
            if (GetIsTypeObject()) {
                auto* obj = AsObject();
                if (!obj->m_pMovingList) {
                    obj->AddToMovingList();
                }
                obj->SetIsStatic(false);
            } else {
                CWorld::ms_listMovingEntityPtrs.AddItem(AsPhysical());
            }

            // Synchronize LOD animation timing
            if (GetLod() && GetLod()->GetRwObject() && RwObjectGetType(GetLod()->GetRwObject()) == rpCLUMP) {
                if (auto* pLodAssoc = RpAnimBlendClumpGetFirstAssociation(GetLod()->GetRpClump())) {
                    if (auto* pAssoc = RpAnimBlendClumpGetFirstAssociation(GetRpClump())) {
                        pAssoc->SetCurrentTime(pLodAssoc->m_CurrentTime);
                    }
                }
            }
        }
        break;
    }

    // Finalize object setup
    mi->AddRef();
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLogModrw("CreateRw", this, (int)m_nModelIndex); // BOOTLOG151 (log only, pure reads)
#endif
    m_pStreamingLink = CStreaming::AddEntity(this);
    CreateEffects();

    // Determine lighting requirement
    auto* usedAtomic = RwObjectGetType(GetRwObject()) == rpATOMIC ? GetRpAtomic() : GetFirstAtomic(GetRpClump());

    if (!CCustomBuildingRenderer::IsCBPCPipelineAttached(usedAtomic)) {
        m_bLightObject = true;
    }
}

// Destroys the entity's RenderWare object, removing it from the world
// It also cleans up streaming links, model references, and associated effects
// 0x534030
void CEntity::DeleteRwObject() {
    if (!GetRwObject()) {
        return;
    }
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog61Rw('D', this); // BOOTLOG61 (log only, pure reads)
    if (notsa::rr::BootLog121ObjWant(this)) { // BOOTLOG121 (log only, pure reads): the m30 palm tree
        char mb[400]; notsa::rr::BootLog121RwMat(GetModellingMatrix(), mb, sizeof mb);
        notsa::rr::BootLog121Row(notsa::rr::BL121_OBJ, "rw.delete", this, "rwobj,hasMatrix", { (const void*)m_pRwObject, m_matrix ? 1 : 0 }, false, true, mb);
    }
    if (notsa::rr::Mr79Want(m_nModelIndex)) { // BOOTLOG79 (log only, pure reads)
        const auto& p = GetPosition(); const float h = GetHeading(); uint32 hb; std::memcpy(&hb, &h, 4);
        notsa::rr::BootLog79(m_nModelIndex, "D", "ent=%p type=%d pos=%.3f,%.3f,%.3f heading=%.9g/%08x", (const void*)this, (int)GetType(), p.x, p.y, p.z, h, hb);
    }
#endif

    // Not in the exe (MAC-STAB4, latent use-after-free that the exe has too): the 2dfx particle systems of this entity use the modelling matrix of its RwFrame
    // as parent matrix. DestroyEffects (below, after the frame is freed) only Kills them; a killed system lives on for a couple of FxManager updates and
    // CAEFireAudioEntity::UpdateParameters still reads its composite matrix = the freed frame. Give those systems their own snapshot of the matrix first
    // (same pattern as the CopyParentMatrix callers in Weapon / Ped / Fx.cpp). Only changes what the dying system reads (freed heap -> the real matrix).
    // NOTSA (exe 0x534030 has no such step: frame / clump destroy, RemoveRef, RemoveEntity, DestroyEffects only; the parent pointer set at 0x4A9BE0 dangles there too,
    // harmlessly with RW's freelist, as freed heap with librw). Same latent use-after-free: the script CREATE_FX_SYSTEM_ON_OBJECT / _ON_CHAR / _ON_CAR systems use the same modelling matrix as parent
    // matrix and live on while the entity's RwObject is deleted and recreated (LOAD_SCENE: CStreaming::DeleteAllRwObjects + InstanceLoadedModels, m77 rec 9033:
    // the smoke flare then read freed heap, a different position in every run). The exe's RW freelist leaves the freed frame's matrix in place until the block is
    // reused, so the snapshot of the current matrix is what it reads in the normal case.
    if (RwMatrix* const modelling = GetModellingMatrix()) {
        for (FxSystem_c* it = g_fxMan.m_FxSystems.GetHead(); it; it = g_fxMan.m_FxSystems.GetNext(it)) {
            if (it->m_ParentMatrix == modelling && !it->m_allocatedParentMat) {
                it->CopyParentMatrix();
            }
        }
    }
    if (GetModelInfo()->m_n2dfxCount) {
        for (auto* it = g_fx.m_FxEntities.GetHead(); it; it = g_fx.m_FxEntities.GetNext(it)) {
            if (it->m_Entity == this && it->m_System && it->m_System->m_ParentMatrix && !it->m_System->m_allocatedParentMat) {
                it->m_System->CopyParentMatrix();
            }
        }
    }

    switch (RwObjectGetType(GetRwObject())) {
    case rpATOMIC:
        if (auto* frame = RpAtomicGetFrame(GetRpAtomic())) {
            RpAtomicDestroy(GetRpAtomic());
            RwFrameDestroy(frame);
        }
        break;
    case rpCLUMP:
#ifdef SA_SKINNED_PEDS
        if (IsClumpSkinned(GetRpClump())) {
            RpClumpForAllAtomics(GetRpClump(), AtomicRemoveAnimFromSkinCB, nullptr);
        }
#endif
        RpClumpDestroy(GetRpClump());
        break;
    }

    m_pRwObject = nullptr;
    auto* mi = GetModelInfo();
    mi->RemoveRef();
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLogModrw("DeleteRw", this, (int)m_nModelIndex); // BOOTLOG151 (log only, pure reads)
#endif
    CStreaming::RemoveEntity(std::exchange(m_pStreamingLink, nullptr));

    if (GetIsTypeBuilding()) {
        gBuildings--;
    }

    if (mi->GetModelType() == MODEL_INFO_CLUMP && mi->IsRoad() && !GetIsTypeObject()) {
        CWorld::ms_listMovingEntityPtrs.DeleteItem(AsPhysical());
    }

    CEntity::DestroyEffects();
    CEntity::RemoveEscalatorsForEntity();
}

// Calculates the 2D bounding rectangle of the entity in world space
// by transforming the corners of its collision model's bounding box
// 0x534120
CRect CEntity::GetBoundRect() const {
    auto* colModel = GetModelInfo()->GetColModel();
    auto [boundBoxMin, boundBoxMax] = std::pair{ colModel->GetBoundingBox().m_vecMin, colModel->GetBoundingBox().m_vecMax };

    CRect rect;
    CVector result;

    // Processing the first two corners
    TransformFromObjectSpace(result, boundBoxMin);
    rect.StretchToPoint(result.x, result.y);

    TransformFromObjectSpace(result, boundBoxMax);
    rect.StretchToPoint(result.x, result.y);

    // Exchange of X coordinates and processing of remaining angles
    std::ranges::swap(boundBoxMin.x, boundBoxMax.x);

    TransformFromObjectSpace(result, boundBoxMin);
    rect.StretchToPoint(result.x, result.y);

    TransformFromObjectSpace(result, boundBoxMax);
    rect.StretchToPoint(result.x, result.y);

    return rect;
}

// Performs pre-rendering tasks for the entity, such as processing lights,
// updating model animations, and applying special effects like wind on trees or pickup effects
// 0x535FA0
void CEntity::PreRender() {
    const auto mi = GetModelInfo();
    const auto ami = mi->AsAtomicModelInfoPtr();

    if (mi->m_n2dfxCount) {
        ProcessLightsForEntity();
    }

    if (!mi->HasBeenPreRendered()) {
        mi->SetHasBeenPreRendered(true);

        if (ami && ami->GetRpAtomic()) {
            if (RpMatFXAtomicQueryEffects(ami->GetRpAtomic()) && RpAtomicGetGeometry(ami->GetRpAtomic())) {
                RpGeometryForAllMaterials(RpAtomicGetGeometry(ami->GetRpAtomic()), MaterialUpdateUVAnimCB, nullptr);
            }
        }

        mi->IncreaseAlpha();

        // PC Only
        if (ami) {
            CCustomBuildingDNPipeline::PreRenderUpdate(ami->GetRpAtomic(), false);
        } else if (mi->GetModelType() == MODEL_INFO_CLUMP) {
            CCustomBuildingDNPipeline::PreRenderUpdate(static_cast<CClumpModelInfo*>(mi)->GetRpClump(), false);
        }
        // PC Only
    }

    if (!m_bHasPreRenderEffects) {
        return;
    }

    if (ami && ami->SwaysInWind() && (!GetIsTypeObject() || !AsObject()->objectFlags.bIsExploded)) {
        const auto fDist = DistanceBetweenPoints2D(GetPosition(), TheCamera.GetPosition());
        // 0x536128-0x53613F: fsqrt; fld [0x8D0A20]; fcomp st(1); test ah,5; jnp keep. The stored minimum is kept only for an ORDERED `stored < dist`;
        // equal, greater and unordered (NaN in either) all store the new dist. std::min(stored, dist) kept the stored value for a NaN dist.
        if (!(CObject::fDistToNearestTree < fDist)) {
            CObject::fDistToNearestTree = fDist;
        }
        ModifyMatrixForTreeInWind();
    }

    if (GetIsTypeBuilding()) {
        if (ami && ami->IsCrane()) {
            ModifyMatrixForCrane();
        }
        return;
    }

    if (!GetIsTypeObject() && !GetIsTypeDummy()) {
        return;
    }

    if (GetIsTypeObject()) {
        const auto obj = AsObject();
        const auto modelIndex = GetModelIndex();
        
        if (modelIndex == ModelIndices::MI_COLLECTABLE1) {
            CPickups::DoCollectableEffects(this);
            UpdateRwMatrix();
            UpdateRwFrame();
        } else if (modelIndex == ModelIndices::MI_MONEY) {
            CPickups::DoMoneyEffects(this);
            UpdateRwMatrix();
            UpdateRwFrame();
        } else if (modelIndex == ModelIndices::MI_CARMINE
                   || modelIndex == ModelIndices::MI_NAUTICALMINE
                   || modelIndex == ModelIndices::MI_BRIEFCASE) {
            if (obj->objectFlags.bIsPickup) {
                CPickups::DoMineEffects(this);
                UpdateRwMatrix();
                UpdateRwFrame();
            }
        } else if (modelIndex == MODEL_MISSILE) {
            if (CReplay::Mode != MODE_PLAYBACK) {
                const auto& vecPos = GetPosition();
                const auto fRand = static_cast<float>(CGeneral::GetRandomNumber() % 16) / 16.0F;
                
                CShadows::StoreShadowToBeRendered(
                    eShadowTextureType::SHADOW_TEX_PED, gpShadowExplosionTex, vecPos,
                    8.0F, 0.0F, 0.0F, -8.0F, 255,
                    NOTSA_FTOL(uint8, fRand * 200.0F),
                    NOTSA_FTOL(uint8, fRand * 160.0F),
                    NOTSA_FTOL(uint8, fRand * 120.0F),
                    20.0F, false, 1.0F, nullptr, false
                );

                CPointLights::AddLight(
                    ePointLightType::PLTYPE_POINTLIGHT, vecPos, CVector(0.0F, 0.0F, 0.0F),
                    8.0F, fRand, fRand * 0.8F, fRand * 0.6F,
                    RwFogType::rwFOGTYPENAFOGTYPE, true, nullptr
                );

                CCoronas::RegisterCorona(
                    NOTSA_PTR_ID32(this), nullptr,
                    NOTSA_FTOL(uint8, fRand * 255.0F),
                    NOTSA_FTOL(uint8, fRand * 220.0F),
                    NOTSA_FTOL(uint8, fRand * 190.0F), 255, vecPos,
                    fRand * 6.0F, 300.0F, gpCoronaTexture[CORONATYPE_SHINYSTAR],
                    eCoronaFlareType::FLARETYPE_NONE, eCoronaReflType::CORREFL_SIMPLE,
                    eCoronaLOSCheck::LOSCHECK_OFF, eCoronaTrail::TRAIL_OFF,
                    0.0F, false, 1.5F, 0, 15.0F, false, false
                );
            }
        } else if (modelIndex == ModelIndices::MI_FLARE) {
            const auto& vecPos = GetPosition();
            const auto fRand = std::max(static_cast<float>(CGeneral::GetRandomNumber() % 16) / 16.0F, 0.5F);
            
            CShadows::StoreShadowToBeRendered(
                eShadowTextureType::SHADOW_TEX_PED, gpShadowExplosionTex, vecPos,
                8.0F, 0.0F, 0.0F, -8.0F, 255,
                NOTSA_FTOL(uint8, fRand * 200.0F),
                NOTSA_FTOL(uint8, fRand * 200.0F),
                NOTSA_FTOL(uint8, fRand * 200.0F),
                20.0F, false, 1.0F, nullptr, false
            );

            CPointLights::AddLight(
                ePointLightType::PLTYPE_POINTLIGHT, vecPos, CVector(0.0F, 0.0F, 0.0F),
                32.0F, fRand, fRand, fRand,
                RwFogType::rwFOGTYPENAFOGTYPE, true, nullptr
            );

            CCoronas::RegisterCorona(
                NOTSA_PTR_ID32(this), nullptr,
                NOTSA_FTOL(uint8, fRand * 255.0F),
                NOTSA_FTOL(uint8, fRand * 255.0F),
                NOTSA_FTOL(uint8, fRand * 255.0F), 255, vecPos,
                fRand * 6.0F, 300.0F, gpCoronaTexture[CORONATYPE_SHINYSTAR],
                eCoronaFlareType::FLARETYPE_NONE, eCoronaReflType::CORREFL_SIMPLE,
                eCoronaLOSCheck::LOSCHECK_OFF, eCoronaTrail::TRAIL_OFF,
                0.0F, false, 1.5F, 0, 15.0F, false, false
            );
        } else if (CGlass::IsObjectGlass(this)) {
            PreRenderForGlassWindow();
        } else if (obj->objectFlags.bIsPickup) {
            CPickups::DoPickUpEffects(this);
#ifdef NOTSA_STATEHASH
            notsa::rr::BootLog13Pick(obj, "PreRender:afterDoPickUpEffects", nullptr);
#endif
            UpdateRwMatrix();
            UpdateRwFrame();
#ifdef NOTSA_STATEHASH
            notsa::rr::BootLog13Pick(obj, "PreRender:afterUpdateRwMatrix", nullptr);
#endif
        } else if (modelIndex == MODEL_GRENADE) {
            const auto& vecPos = GetPosition();
            const auto vecScaledCam = TheCamera.m_mCameraMatrix.GetRight() * 0.07F;
            const auto vecStreakStart = vecPos - vecScaledCam;
            const auto vecStreakEnd = vecPos + vecScaledCam;
            
            if (CVector2D(obj->m_vecMoveSpeed).Magnitude() > 0.03F) {
                CMotionBlurStreaks::RegisterStreak(
                    NOTSA_PTR_ID32(this), 100, 100, 100, 255, 
                    vecStreakStart, vecStreakEnd
                );
            }
        } else if (modelIndex == MODEL_MOLOTOV) {
            const auto& vecPos = GetPosition();
            const auto vecScaledCam = TheCamera.m_mCameraMatrix.GetRight() * 0.07F;
            const auto vecStreakStart = vecPos - vecScaledCam;
            const auto vecStreakEnd = vecPos + vecScaledCam;
            
            if (CVector2D(obj->m_vecMoveSpeed).Magnitude() > 0.03F) {
                float fWaterLevel;
                if (!CWaterLevel::GetWaterLevelNoWaves(vecPos, &fWaterLevel, nullptr, nullptr) || 
                    !(vecPos.z <= fWaterLevel)) { // exe 0x536737: `fcomp; test ah, 0x41; jnp skip` - a NaN z registers the streak
                    CMotionBlurStreaks::RegisterStreak(
                        NOTSA_PTR_ID32(this), 255, 160, 100, 255, 
                        vecStreakStart, vecStreakEnd
                    );
                }
            }
        } else if (modelIndex == ModelIndices::MI_BEACHBALL) {
            if (DistanceBetweenPoints(GetPosition(), TheCamera.GetPosition()) < 50.0F) {
                const auto ucShadowStrength = static_cast<uint8>(CTimeCycle::m_CurrentColours.m_nShadowStrength);
                CShadows::StoreShadowToBeRendered( // exe 0x5367F9-0x536849: the intensity is the full int16 (`push eax`), only red / green / blue are the low byte
                    eShadowType::SHADOW_DEFAULT, gpShadowPedTex, GetPosition(),
                    0.4F, 0.0F, 0.0F, -0.4F,
                    CTimeCycle::m_CurrentColours.m_nShadowStrength, ucShadowStrength, ucShadowStrength, ucShadowStrength,
                    20.0F, false, 1.0F, nullptr, false
                );
            }
        } else if (modelIndex == ModelIndices::MI_MAGNOCRANE_HOOK
                   || modelIndex == ModelIndices::MI_WRECKING_BALL
                   || modelIndex == ModelIndices::MI_CRANE_MAGNET
                   || modelIndex == ModelIndices::MI_MINI_MAGNET
                   || modelIndex == ModelIndices::MI_CRANE_HARNESS) {
            if (DistanceBetweenPoints(GetPosition(), TheCamera.GetPosition()) < 110.0F) { // exe 0x5368DF: 110.0 (flt_858BA8)
                CShadows::StoreShadowToBeRendered(
                    eShadowType::SHADOW_DEFAULT, gpShadowPedTex, GetPosition(),
                    2.0F, 0.0F, 0.0F, -2.0F, 128, 128, 128, 128,
                    50.0F, false, 1.0F, nullptr, false
                );
            }
        } else if (modelIndex == ModelIndices::MI_WINDSOCK) {
            BuildWindSockMatrix();
        }
    }

    const auto modelIndex = GetModelIndex();
    constexpr auto storeShadowForPole = [](auto* entity, float x, float y, float z) {
        CShadows::StoreShadowForPole(entity, x, y, z, 16.0F, 0.4F, 0);
    };

    if (modelIndex == ModelIndices::MI_TRAFFICLIGHTS) {
        CTrafficLights::DisplayActualLight(this);
        storeShadowForPole(this, 2.957F, 0.147F, 0.0F);
    } else if (modelIndex == ModelIndices::MI_TRAFFICLIGHTS_VERTICAL) {
        CTrafficLights::DisplayActualLight(this);
    } else if (modelIndex == ModelIndices::MI_TRAFFICLIGHTS_MIAMI) {
        CTrafficLights::DisplayActualLight(this);
        storeShadowForPole(this, 4.81F, 0.0F, 0.0F);
    } else if (modelIndex == ModelIndices::MI_TRAFFICLIGHTS_TWOVERTICAL) {
        CTrafficLights::DisplayActualLight(this);
        storeShadowForPole(this, 7.503F, 0.0F, 0.0F);
    } else if (modelIndex == ModelIndices::MI_TRAFFICLIGHTS_3 || 
               modelIndex == ModelIndices::MI_TRAFFICLIGHTS_4 || 
               modelIndex == ModelIndices::MI_TRAFFICLIGHTS_5 || 
               modelIndex == ModelIndices::MI_TRAFFICLIGHTS_GAY) {
        CTrafficLights::DisplayActualLight(this);
    } else if (modelIndex == ModelIndices::MI_SINGLESTREETLIGHTS1) {
        storeShadowForPole(this, 0.744F, 0.0F, 0.0F);
    } else if (modelIndex == ModelIndices::MI_SINGLESTREETLIGHTS2) {
        storeShadowForPole(this, 0.043F, 0.0F, 0.0F);
    } else if (modelIndex == ModelIndices::MI_SINGLESTREETLIGHTS3) {
        storeShadowForPole(this, 1.143F, 0.145F, 0.0F);
    } else if (modelIndex == ModelIndices::MI_DOUBLESTREETLIGHTS) {
        storeShadowForPole(this, 0.0F, -0.048F, 0.0F);
    } else if (modelIndex == ModelIndices::MI_TRAFFICLIGHTS_VEGAS) {
        CTrafficLights::DisplayActualLight(this);
        storeShadowForPole(this, 7.5F, 0.2F, 0.0F);
    }
}

// Renders the entity's RenderWare object if it exists and is visible
// 0x534310
void CEntity::Render() {
    if (!GetRwObject()) {
        return;
    }

    if (RwObjectGetType(GetRwObject()) == rpATOMIC && CTagManager::IsTag(*this)) {
        CTagManager::RenderTagForPC(*GetRpAtomic());
        return;
    }

    const bool isJellyfish = GetModelIndex() == ModelIndices::MI_JELLYFISH || GetModelIndex() == ModelIndices::MI_JELLYFISH01;

    uint32 savedAlphaRef;
    if (isJellyfish) {
        RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, RWRSTATE(&savedAlphaRef));
        RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, RWRSTATE(0u));
    }

    m_bImBeingRendered = true;

    if (RwObjectGetType(GetRwObject()) == rpATOMIC) {
        RpAtomicRender(GetRpAtomic());
    } else {
        RpClumpRender(GetRpClump());
    }

    CStreaming::RenderEntity(m_pStreamingLink);
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog149Render(this, m_pStreamingLink != nullptr); // BOOTLOG149 (log only)
#endif
    RenderEffects();

    m_bImBeingRendered = false;

    if (isJellyfish) {
        RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, RWRSTATE(savedAlphaRef));
    }
}

// Sets up lighting for the entity by activating directional lights
// and calculating the contribution from nearby point lights
// in Renderer.cpp
// 0x553DC0
bool CEntity::SetupLighting() {
    if (!m_bLightObject) {
        return false;
    }

    ActivateDirectional();
    const auto fLight = CPointLights::GenerateLightsAffectingObject(&GetPosition(), nullptr, this) * 0.5F;
    SetLightColoursForPedsCarsAndObjects(fLight);

    return true;
}

// Resets the entity's lighting to the default ambient and directional colors
// in Renderer.cpp
// 0x553370
void CEntity::RemoveLighting(bool reset) {
    if (reset) {
        SetAmbientColours();
        DeActivateDirectional();
        CPointLights::RemoveLightsAffectingObject();
    }
}

// Updates the matrices of the RenderWare object's frame hierarchy
// 0x532B00
void CEntity::UpdateRwFrame() {
#ifdef NOTSA_STATEHASH
    const notsa::rr::Fr188EntScope fr188("CEntity::UpdateRwFrame", this); // BOOTLOG188 (log only)
#endif
    if (GetRwObject()) {
        RwFrameUpdateObjects(static_cast<RwFrame*>(rwObjectGetParent(GetRwObject())));
    }
}

// Updates the bone matrices for a skinned (animated) clump
// 0x532B20
void CEntity::UpdateRpHAnim() {
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog190Row(this, "updrphanim.in", "dontUpdateHierarchy=%d (ltm rebuilt from the local keyframes: lh is the hash of ALL locals now)", (int)m_bDontUpdateHierarchy); // BOOTLOG190 (log only)
#endif
    if (const auto atomic = GetFirstAtomic(GetRpClump())) {
        if (RpSkinGeometryGetSkin(RpAtomicGetGeometry(atomic)) && !m_bDontUpdateHierarchy) {
#if defined(NOTSA_STATEHASH) && defined(NOTSA_PORTABLE) && !defined(_WIN32) // RR-3: F6 diagnostics (clang builtins), portable only (not PortableWin64: SH2)
            if (std::getenv("NOTSA_RR_HOLDLOG") && GetIsTypePed() && GetPedPool()->GetIndex(AsPed()) == 11) { // RR diagnostics for the held-prop bone matrix (RR_PLAN section 9.5)
                static int s_N = 0;
                if (s_N++ < 40) { NOTSA_LOG_INFO("rru frame={} ped=11 caller={:x} firstAssoc={} dontUpdate={}", CTimer::GetFrameCounter(), (unsigned long long)((uintptr_t)__builtin_return_address(0) - (uintptr_t)(void*)&notsa::rr::StableId), (void*)RpAnimBlendClumpGetFirstAssociation(GetRpClump()) != nullptr, (int)m_bDontUpdateHierarchy); }
            }
#endif
#if defined(NOTSA_STATEHASH) && defined(NOTSA_PORTABLE) && !defined(_WIN32) // RR-3: F6 diagnostics (clang builtins), portable only (not PortableWin64: SH2)
            if (std::getenv("NOTSA_RR_HOLDLOG") && GetIsTypePed() && GetPedPool()->GetIndex(AsPed()) == 11) {
                static int s_M = 0;
                auto* h = GetAnimHierarchyFromSkinClump(GetRpClump());
                const float* m = h ? (const float*)RpHAnimHierarchyGetMatrixArray(h) : nullptr;
                if (s_M++ < 6 && h) { NOTSA_LOG_INFO("rru2 frame={} flags={:x} nodes={} anim={} curTime={} m_before={:08x},{:08x},{:08x}", CTimer::GetFrameCounter(), (unsigned)h->flags, (int)h->numNodes, (void*)h->interpolator, h->interpolator ? h->interpolator->currentTime : -1.f, m ? std::bit_cast<uint32_t>(m[0]) : 0u, m ? std::bit_cast<uint32_t>(m[12]) : 0u, m ? std::bit_cast<uint32_t>(m[13]) : 0u); }
            }
#endif
            RpHAnimHierarchyUpdateMatrices(GetAnimHierarchyFromSkinClump(GetRpClump()));
#ifdef NOTSA_STATEHASH
            notsa::rr::BootLog38Mat(this, GetAnimHierarchyFromSkinClump(GetRpClump())); // BOOTLOG38 (log only)
            notsa::rr::BootLog190Built(this); // BOOTLOG190 (log only): LTM now built from the current locals
            notsa::rr::BootLog190Ltm(this, "updrphanim.out");
            if (GetIsTypePed() && notsa::rr::Ik96Want(AsPed())) { // BOOTLOG96 (log only)
                const RwMatrix& h96 = RpHAnimHierarchyGetMatrixArray(GetAnimHierarchyFromSkinClump(GetRpClump()))[PED_NODE_HEAD];
                notsa::rr::BootLog96(AsPed(), "U", "headAt=%08x,%08x,%08x", std::bit_cast<uint32_t>(h96.at.x), std::bit_cast<uint32_t>(h96.at.y), std::bit_cast<uint32_t>(h96.at.z));
            }
#endif
#if defined(NOTSA_STATEHASH) && defined(NOTSA_PORTABLE) && !defined(_WIN32) // RR-3: F6 diagnostics (clang builtins), portable only (not PortableWin64: SH2)
            if (std::getenv("NOTSA_RR_HOLDLOG") && GetIsTypePed() && GetPedPool()->GetIndex(AsPed()) == 11) {
                static int s_A = 0;
                auto* h = GetAnimHierarchyFromSkinClump(GetRpClump());
                const float* m = h ? (const float*)RpHAnimHierarchyGetMatrixArray(h) : nullptr;
                if (s_A++ < 6 && h) { NOTSA_LOG_INFO("rru3 frame={} m_after={:08x},{:08x},{:08x}", CTimer::GetFrameCounter(), m ? std::bit_cast<uint32_t>(m[0]) : 0u, m ? std::bit_cast<uint32_t>(m[12]) : 0u, m ? std::bit_cast<uint32_t>(m[13]) : 0u); }
            }
#endif
        }
    }
}

// Checks if the entity model has effects that need to be processed
// during the pre-render stage, such as wind effects, glass, or pickups
// 0x532B70
bool CEntity::HasPreRenderEffects() {
    const auto modelIndex = GetModelIndex();
    auto mi = CModelInfo::GetModelInfo(modelIndex);

    if (mi->SwaysInWind() || mi->IsCrane()) {
        return true;
    }

    // Check for special models
    if (notsa::contains<eModelID>(
            { // dynamic.ide
              ModelIndices::MI_COLLECTABLE1,
              ModelIndices::MI_MONEY,
              ModelIndices::MI_CARMINE,
              ModelIndices::MI_NAUTICALMINE,
              ModelIndices::MI_BRIEFCASE,

              // multiobj.ide
              ModelIndices::MI_BEACHBALL,

              ModelIndices::MI_MAGNOCRANE_HOOK,

              // levelxre.ide
              ModelIndices::MI_WRECKING_BALL,
              ModelIndices::MI_CRANE_MAGNET,
              ModelIndices::MI_MINI_MAGNET,

              ModelIndices::MI_CRANE_HARNESS,

              // countn2.ide
              ModelIndices::MI_WINDSOCK,

              // defauld.ide
              ModelIndices::MI_FLARE },
            GetModelId()
        )) {
        return true;
    }

    // fixed model IDs, in defauld.ide
    if (notsa::contains({MODEL_MISSILE, MODEL_GRENADE, MODEL_MOLOTOV }, GetModelId())) {
        return true;
    }

    if (CGlass::IsObjectGlass(this)) {
        return true;
    }

    // Checking for a pickup object
    if (GetIsTypeObject() && AsObject()->objectFlags.bIsPickup) {
        return true;
    }

    // Checking traffic lights
    if (CTrafficLights::IsMITrafficLight(modelIndex)) {
        return true;
    }

    // Checking street lights
    if (notsa::contains<eModelID>(
            { ModelIndices::MI_SINGLESTREETLIGHTS1,
              ModelIndices::MI_SINGLESTREETLIGHTS2,
              ModelIndices::MI_SINGLESTREETLIGHTS3,
              ModelIndices::MI_DOUBLESTREETLIGHTS },
            GetModelId()
        )) {
        return true;
    }

    // Checking for 2D light effects
    const int32 numEffects = mi->m_n2dfxCount;
    if (!numEffects) {
        return false;
    }

    for (int32 i = 0; i < numEffects; ++i) {
        if (mi->Get2dEffect(i)->m_Type == e2dEffectType::EFFECT_LIGHT) {
            return true;
        }
    }

    return false;
}

// Determines if the entity should be ignored by flying vehicles during collision checks
// 0x532D40
bool CEntity::DoesNotCollideWithFlyers() {
    auto mi = GetModelInfo();
    return mi->SwaysInWind() || mi->bDontCollideWithFlyer;
}

// RenderWare callback to update UV animations for a material
// 0x532D70
RpMaterial* MaterialUpdateUVAnimCB(RpMaterial* material, void* data) {
    if (!RpMaterialUVAnimExists(material)) {
        return material;
    }

    auto fTimeStep = CTimer::GetTimeStepInSeconds();
    RpMaterialUVAnimAddAnimTime(material, fTimeStep);
    RpMaterialUVAnimApplyUpdate(material);
    return material;
}

// Calculates and applies a rotation matrix to a windsock entity
// to make it point in the direction of the current wind
// 0x532DB0
void CEntity::BuildWindSockMatrix() {
    // 0x532DC6..0x532E09: the exe negates x and y (`fchs` before storing the direction)
    auto vecWindDir = CVector(-(CWeather::WindDir.x + 0.01F), -(CWeather::WindDir.y + 0.01F), 0.1F);

    auto forward = vecWindDir;
    forward.Normalise();

    constexpr CVector side{ 0.0F, 0.0F, 1.0F };
    auto right = side.Cross(forward);
    right.Normalise();

    const auto up = forward.Cross(right);
    auto& matrix = GetMatrix();
    matrix.GetRight() = right;
    matrix.GetForward() = forward;
    matrix.GetUp() = up;

    UpdateRwMatrix();
    UpdateRwFrame();
}

// Determines if the entity's center point is located within the given world sector
// 0x533050
bool CEntity::LivesInThisNonOverlapSector(int32 x, int32 y) {
    const auto rect = GetBoundRect();

    float centerX, centerY;
    rect.GetCenter(&centerX, &centerY);

    const auto middleX = CWorld::GetSectorX(centerX);
    const auto middleY = CWorld::GetSectorY(centerY);

    return x == middleX && y == middleY;
}

// Configures the entity as a "big building" for LOD streaming purposes,
// disabling its collision and making it persistent
// 0x533150
void CEntity::SetupBigBuilding() {
    SetUsesCollision(false);
    m_bIsBIGBuilding = true;
    m_bDontCastShadowsOn = true; // 0x533156: `or eax, 0x10100` = bits 8 (m_bIsBIGBuilding) and 16 (m_bDontCastShadowsOn); not m_bStreamingDontDelete (bit 10)
    GetModelInfo()->SetOwnsColModel(true);
}

// Rotates the entity's matrix around the Z-axis over time
// This is used for the spinning part of a crane
// 0x533170
void CEntity::ModifyMatrixForCrane() {
    if (!CTimer::GetIsPaused()) {
        if (GetRwObject()) {
            auto parentMatrix = GetModellingMatrix();
            if (!parentMatrix) {
                return;
            }

            auto tempMat = CMatrix(parentMatrix, false);
            auto fRot = (CTimer::GetTimeInMS() & 0x3FF) * (3.14F / 512.0F); // 0x533170: *0x863980 = 3.14f/512 (0.0061328127f), not PI/512.26
            tempMat.SetRotateZOnly(fRot);
            tempMat.UpdateRW();
            UpdateRwFrame();
        }
    }
}

// Handles pre-rendering logic for glass objects by registering
// them with the glass manager and temporarily hiding them
// 0x533240
void CEntity::PreRenderForGlassWindow() {
    if (!GetModelInfo()->IsGlassType2()) {
        CGlass::AskForObjectToBeRenderedInGlass(this);
        SetIsVisible(false);
    }
}

// Sets the alpha transparency for all materials of the entity's RenderWare object
// 0x5332C0
void CEntity::SetRwObjectAlpha(int32 alpha) {
    auto* const object = GetRwObject();
    if (!object) {
        return;
    }
    switch (const auto type = RwObjectGetType(object)) {
    case rpATOMIC: SetAtomicAlpha(GetRpAtomic(), (void*)(uintptr_t)(alpha)); break;
    case rpCLUMP:  RpClumpForAllAtomics(GetRpClump(), SetAtomicAlpha, (void*)(uintptr_t)alpha); break;
    default:       NOTSA_UNREACHABLE_CASE(type);
    }
}

// Checks if an entity pointer is valid by verifying it's within the
// memory pool for its respective type (e.g., building, ped, vehicle)
// 0x533310
bool IsEntityPointerValid(CEntity* entity) {
    if (!entity) {
        return false;
    }

    switch (entity->GetType()) {
    case ENTITY_TYPE_BUILDING:
        return IsBuildingPointerValid(entity->AsBuilding());
    case ENTITY_TYPE_VEHICLE:
        return IsVehiclePointerValid(entity->AsVehicle());
    case ENTITY_TYPE_PED:
        return IsPedPointerValid(entity->AsPed());
    case ENTITY_TYPE_OBJECT:
        return IsObjectPointerValid(entity->AsObject());
    case ENTITY_TYPE_DUMMY:
        return IsDummyPointerValid(entity->AsDummy());
    case ENTITY_TYPE_NOTINPOOLS:
        return true;
    }

    return false;
}

// Finds the world coordinates of a 2dEffect trigger point on the entity's model by its index
// 0x533380
CVector* CEntity::FindTriggerPointCoors(CVector* outVec, int32 index) {
    auto mi = GetModelInfo();
    const int32 numEffects = mi->m_n2dfxCount;
    if (numEffects) {
        for (int32 iFxInd = 0; iFxInd < numEffects; ++iFxInd) {
            auto effect = mi->Get2dEffect(iFxInd);
            if (effect->m_Type == e2dEffectType::EFFECT_TRIGGER_POINT && effect->slotMachineIndex.m_nId == index) {
                *outVec = GetMatrix().TransformPoint(effect->m_Pos);
                return outVec;
            }
        }
    }

    outVec->Reset();
    return outVec;
}

// Finds a random 2dEffect of a specific type attached to the entity's model,
// optionally only considering effects with free slots (for ped attractors)
// 0x533410
C2dEffect* CEntity::GetRandom2dEffect(int32 effectType, bool mustBeFree) {
    auto mi = GetModelInfo();

    std::array<C2dEffect*, 32> candidates{};
    size_t numCandidates = 0;

    const int32 numEffects = mi->m_n2dfxCount;
    if (numEffects) {
        for (int32 iFxInd = 0; iFxInd < numEffects; ++iFxInd) {
            auto effect = mi->Get2dEffect(iFxInd);

            if (effect->m_Type != effectType) {
                continue;
            }

            if (mustBeFree && !GetPedAttractorManager()->HasEmptySlot(notsa::cast<C2dEffectPedAttractor>(effect), this)) {
                continue;
            }

            if (numCandidates < candidates.size()) {
                candidates[numCandidates++] = effect;
            }
        }
    }

    return numCandidates ? candidates[CGeneral::GetRandomNumberInRange<size_t>(0u, numCandidates)] : nullptr;
}

// Transforms a point from the entity's local (object) space to world space
// PC Only
// 0x5334F0
CVector CEntity::TransformFromObjectSpace(const CVector& offset) const {
    if (m_matrix) {
        return m_matrix->TransformPoint(offset);
    }
    CVector result;
    TransformPoint(result, m_placement, offset);
    return result;
}

// Transforms a point from the entity's local (object) space to world space,
// storing the result in an output parameter
// PC Only
// 0x533560
CVector* CEntity::TransformFromObjectSpace(CVector& outPos, const CVector& offset) const {
    outPos = TransformFromObjectSpace(offset);
    return &outPos;
}

// Creates all 2dEffects (e.g., lights, particles, entry/exits)
// associated with the entity's model when the entity is created
// 0x533790
void CEntity::CreateEffects() {
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog145Mark("CreateEffects.enter", this); // BOOTLOG145 (log only)
    struct Bl145Exit { CEntity* e; ~Bl145Exit() { notsa::rr::BootLog145Mark("CreateEffects.exit", e); } } bl145Exit{this};
#endif
    m_bHasRoadsignText = false;
    const auto* const mi = GetModelInfo();

    const int32 numEffects = mi->m_n2dfxCount;
    if (!numEffects) {
        return;
    }

    for (int32 iFxInd = 0; iFxInd < numEffects; ++iFxInd) {
        auto* effect = mi->Get2dEffect(iFxInd);

        switch (effect->m_Type) {
        case e2dEffectType::EFFECT_LIGHT: {
#ifdef NOTSA_STATEHASH
            notsa::rr::BootLog145Set("CreateEffects.light", this, 1); // BOOTLOG145 (log only)
#endif
            m_bHasPreRenderEffects = true;
            break;
        }
        case e2dEffectType::EFFECT_PARTICLE: {
            g_fx.CreateEntityFx(this, effect->particle.m_szName, effect->m_Pos, GetModellingMatrix());
            break;
        }
        case e2dEffectType::EFFECT_ATTRACTOR: {
            if (effect->pedAttractor.m_nAttractorType == ePedAttractorType::PED_ATTRACTOR_TRIGGER_SCRIPT) {
                CTheScripts::ScriptsForBrains.RequestAttractorScriptBrainWithThisName(effect->pedAttractor.m_szScriptName);
            }
            break;
        }
        case e2dEffectType::EFFECT_ENEX: {
            const auto vecExit = effect->m_Pos + effect->enEx.m_vecExitPosn;
            const auto vecWorldEffect = TransformFromObjectSpace(effect->m_Pos);
            const auto vecWorldExit = TransformFromObjectSpace(vecExit);

            if (effect->enEx.bTimedEffect) {
                uint32 ucDays = CClock::GetGameClockDays(); // exe 0x5339D5: movzx into a 32-bit register, so `dec` of day 0 gives 0xFFFFFFFF (a uint8 wrapped to 255)
                if (effect->enEx.m_nTimeOn > effect->enEx.m_nTimeOff && CClock::ms_nGameClockHours < effect->enEx.m_nTimeOff) {
                    ucDays--;
                }
#ifdef NOTSA_STATEHASH
                notsa::rr::BootLogEnex(this, NOTSA_PTR_ID32(this) + ucDays);
                notsa::rr::BootLog177Enex(this, NOTSA_PTR_ID32(this) + ucDays, (int)CClock::GetGameClockDays(), (int)CClock::ms_nGameClockHours); // BOOTLOG177 (log only)
#endif
                srand(NOTSA_PTR_ID32(this) + ucDays);
            }

            // exe 0x533A0B-0x533A84: FPATAN heading stays unrounded in ST0, `* 57.2957763671875` (0x859878), `+ angle` and only then stored as float
            const x87d fHeading   = GetHeadingExt();
            const auto fExitRot   = (float)(fHeading * (x87d)RAD_TO_DEG + (x87d)effect->enEx.m_fExitAngle);
            const auto fEnterRot  = (float)(fHeading * (x87d)RAD_TO_DEG + (x87d)effect->enEx.m_fEnterAngle);
            const auto iEnExId = CEntryExitManager::AddOne(
                vecWorldEffect.x, vecWorldEffect.y, vecWorldEffect.z,
                fEnterRot,
                effect->enEx.m_vecRadius.x, effect->enEx.m_vecRadius.y,
                0,
                vecWorldExit.x, vecWorldExit.y, vecWorldExit.z,
                fExitRot,
                effect->enEx.m_nInteriorId,
                static_cast<CEntryExit::eFlags>(effect->enEx.m_nFlags1 + (effect->enEx.m_nFlags2 << 8)),
                effect->enEx.m_nSkyColor, effect->enEx.m_nTimeOn, effect->enEx.m_nTimeOff, 0,
                effect->enEx.m_szInteriorName
            );

#ifdef NOTSA_INPUT_INJECT
            NOTSA_LOG_ERR("DBG3 enex CreateEffects entity={} model={} fx#{} -> enex {} at ({:.1f},{:.1f},{:.1f})", (void*)this, (int)m_nModelIndex, iFxInd, iEnExId, vecWorldEffect.x, vecWorldEffect.y, vecWorldEffect.z);
#endif
            if (iEnExId != -1) {
                if (auto* const enex = CEntryExitManager::GetInSlot(iEnExId)) {
                    if (enex->m_pLink && !enex->m_pLink->bEnableAccess) {
                        enex->bEnableAccess = false;
                    }
                }
            }
            break;
        }
        case e2dEffectType::EFFECT_ROADSIGN: {
            m_bHasRoadsignText = true;
            const auto uiPalleteId = C2dEffect::Roadsign_GetPaletteIDFromFlags(effect->roadsign.m_nFlags);
            const auto uiLettersPerLine = C2dEffect::Roadsign_GetNumLettersFromFlags(effect->roadsign.m_nFlags);
            const auto uiNumLines = C2dEffect::Roadsign_GetNumLinesFromFlags(effect->roadsign.m_nFlags);

            const auto signAtomic = CCustomRoadsignMgr::CreateRoadsignAtomic(
                effect->roadsign.m_vecSize.x, effect->roadsign.m_vecSize.y, uiNumLines,
                &effect->roadsign.m_pText[0],
                &effect->roadsign.m_pText[16],
                &effect->roadsign.m_pText[32],
                &effect->roadsign.m_pText[48],
                uiLettersPerLine, uiPalleteId
            );

            const auto frame = RpAtomicGetFrame(signAtomic);
            RwFrameSetIdentity(frame);

            static const RwV3d axisX{ 1.0F, 0.0F, 0.0F };
            static const RwV3d axisY{ 0.0F, 1.0F, 0.0F };
            static const RwV3d axisZ{ 0.0F, 0.0F, 1.0F };

            RwFrameRotate(frame, &axisZ, effect->roadsign.m_vecRotation.z, RwOpCombineType::rwCOMBINEREPLACE);
            RwFrameRotate(frame, &axisX, effect->roadsign.m_vecRotation.x, RwOpCombineType::rwCOMBINEPOSTCONCAT);
            RwFrameRotate(frame, &axisY, effect->roadsign.m_vecRotation.y, RwOpCombineType::rwCOMBINEPOSTCONCAT);
            RwFrameTranslate(frame, &effect->m_Pos, RwOpCombineType::rwCOMBINEPOSTCONCAT);
            RwFrameUpdateObjects(frame);

            effect->roadsign.m_pAtomic = signAtomic;
            break;
        }
        case e2dEffectType::EFFECT_ESCALATOR: {
            const auto vecStart = TransformFromObjectSpace(effect->m_Pos);
            const auto vecBottom = TransformFromObjectSpace(effect->escalator.m_vecBottom);
            const auto vecTop = TransformFromObjectSpace(effect->escalator.m_vecTop);
            const auto vecEnd = TransformFromObjectSpace(effect->escalator.m_vecEnd);
            const auto bMovingDown = effect->escalator.m_nDirection == 0;

            CEscalators::AddOne(vecStart, vecBottom, vecTop, vecEnd, bMovingDown, this);
            break;
        }
        }
    }
}

// Destroys all 2dEffects associated with the entity,
// cleaning up particles, entry/exits, and other special effects
// 0x533BF0
void CEntity::DestroyEffects() {
    auto mi = GetModelInfo();
    const int32 numEffects = mi->m_n2dfxCount;
    if (!numEffects) {
        return;
    }

    for (int32 iFxInd = 0; iFxInd < numEffects; ++iFxInd) {
        auto effect = mi->Get2dEffect(iFxInd);

        switch (effect->m_Type) {
        case e2dEffectType::EFFECT_ATTRACTOR: {
            if (effect->pedAttractor.m_nAttractorType == ePedAttractorType::PED_ATTRACTOR_TRIGGER_SCRIPT) {
                CTheScripts::ScriptsForBrains.MarkAttractorScriptBrainWithThisNameAsNoLongerNeeded(effect->pedAttractor.m_szScriptName);
            }
            break;
        }
        case e2dEffectType::EFFECT_PARTICLE: {
            g_fx.DestroyEntityFx(this);
            break;
        }
        case e2dEffectType::EFFECT_ROADSIGN: {
            C2dEffect::DestroyAtomic(std::exchange(effect->roadsign.m_pAtomic, nullptr));
            break;
        }
        case e2dEffectType::EFFECT_ENEX: {
            const auto vecWorld = TransformFromObjectSpace(effect->m_Pos);
            const auto iNearestEnex = CEntryExitManager::FindNearestEntryExit(vecWorld, 1.5F, -1);
#ifdef NOTSA_INPUT_INJECT
            NOTSA_LOG_ERR("DBG3 enex DestroyEffects entity={} model={} fx#{} at ({:.1f},{:.1f},{:.1f}) -> nearest {}", (void*)this, (int)m_nModelIndex, iFxInd, vecWorld.x, vecWorld.y, vecWorld.z, iNearestEnex);
#endif

            if (iNearestEnex != -1) {
                auto enex = CEntryExitManager::GetInSlot(iNearestEnex);
                if (enex->bEnteredWithoutExit) {
                    enex->bDeleteEnex = true;
                } else {
                    CEntryExitManager::DeleteOne(iNearestEnex);
                }
            }
            break;
        }
        }
    }
}

// Attaches an existing RenderWare object to this entity
// This is used for objects that share a single RwObject, like LODs
// 0x533ED0
void CEntity::AttachToRwObject(RwObject* object, bool updateMatrix) {
    if (!GetIsVisible()) {
        return;
    }

    m_pRwObject = object;
    if (!GetRwObject()) {
        return;
    }

    if (updateMatrix) {
        GetMatrix().UpdateMatrix(GetModellingMatrix());
    }

    auto* mi = GetModelInfo();

    if (RwObjectGetType(GetRwObject()) == rpCLUMP && mi->IsRoad()) {
        if (GetIsTypeObject()) {
            AsObject()->AddToMovingList();
            SetIsStatic(false);
        } else {
            CWorld::ms_listMovingEntityPtrs.AddItem(AsPhysical());
        }
    }

    mi->AddRef();
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLogModrw("AttachRw", this, (int)m_nModelIndex); // BOOTLOG151 (log only, pure reads)
#endif
    m_pStreamingLink = CStreaming::AddEntity(this);
    CreateEffects();
}

// Detaches the RenderWare object from the entity, cleaning up references
// and effects without destroying the RwObject itself
// 0x533FB0
void CEntity::DetachFromRwObject() {
    if (!GetRwObject()) {
        return;
    }

    auto* mi = GetModelInfo();
    mi->RemoveRef();
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLogModrw("DetachRw", this, (int)m_nModelIndex); // BOOTLOG151 (log only, pure reads)
#endif

    CStreaming::RemoveEntity(m_pStreamingLink);
    m_pStreamingLink = nullptr;

    if (mi->GetModelType() == MODEL_INFO_CLUMP && mi->IsRoad() && !GetIsTypeObject()) {
        CWorld::ms_listMovingEntityPtrs.DeleteItem(AsPhysical());
    }

    DestroyEffects();
    m_pRwObject = nullptr;
}

// Gets the center of the entity's collision bounding sphere in world coordinates
// 0x534290
void CEntity::GetBoundCentre(CVector& centre) const {
    TransformFromObjectSpace(centre, GetModelInfo()->GetColModel()->GetBoundCenter());
}

// Gets the center of the entity's collision bounding sphere in world coordinates
// 0x534250
CVector CEntity::GetBoundCentre() const {
    CVector result;
    TransformFromObjectSpace(result, GetModelInfo()->GetColModel()->GetBoundCenter());
    return result;
}

// Renders special 2dEffects associated with the entity, such as roadsign text
// 0x5342B0
void CEntity::RenderEffects() {
    if (!m_bHasRoadsignText) {
        return;
    }

    auto* mi = GetModelInfo();
    const int32 numEffects = mi->m_n2dfxCount;
    if (!numEffects) {
        return;
    }

    for (int32 iFxInd = 0; iFxInd < numEffects; ++iFxInd) {
        auto effect = mi->Get2dEffect(iFxInd);
        if (effect->m_Type != e2dEffectType::EFFECT_ROADSIGN) {
            continue;
        }

        CCustomRoadsignMgr::RenderRoadsignAtomic(effect->roadsign.m_pAtomic, TheCamera.GetPosition());
    }
}

// Checks if the bounding sphere of this entity intersects with another entity's bounding sphere
// 0x5343F0
bool CEntity::GetIsTouching(CEntity* entity) const {
    CVector centreA;
    CVector centreB;

    GetBoundCentre(centreA);
    entity->GetBoundCentre(centreB);

    const auto radius = GetBoundRadius() + entity->GetBoundRadius();

    // exe 0x5343F0..0x534494: squared distance summed (dz^2 + dy^2) + dx^2 (the port summed x,y,z), then R^2 > sum
    const CVector d = centreA - centreB;
    return (d.z * d.z + d.y * d.y) + d.x * d.x < sq(radius);
}

// Checks if the bounding sphere of this entity intersects with a given sphere
// 0x5344B0
bool CEntity::GetIsTouching(const CVector& centre, float radius) const {
    CVector centreB;

    GetBoundCentre(centreB);
    const float boundRadius = GetBoundRadius();

    // 0x5344B0..0x534523: the x87 sequence VERBATIM - the squared distance is summed (dz^2 + dx^2) + dy^2 with every intermediate in extended range (no float overflow
    // for huge coordinates), then `fcompp R^2, sum` + `test ah, 0x41`: the answer is true only for an ordered "sum < R^2"
    const float cbx = centreB.x, cby = centreB.y, cbz = centreB.z;
    const CVector* const c = &centre;
    uint16 status;
#ifdef NOTSA_PORTABLE
#include "x87_lifted/Entity_GetIsTouching.inc"
#else
    __asm {
        mov  eax, c
        fld  dword ptr [boundRadius]
        fadd dword ptr [radius]
        fld  dword ptr [cbx]
        fsub dword ptr [eax]
        fld  dword ptr [cby]
        fsub dword ptr [eax + 4]
        fld  dword ptr [cbz]
        fsub dword ptr [eax + 8]
        fld  st(0)
        fmul st(0), st(1)
        fld  st(3)
        fmul st(0), st(4)
        faddp st(1), st(0)
        fld  st(2)
        fmul st(0), st(3)
        faddp st(1), st(0)
        fld  st(4)
        fmul st(0), st(5)
        fcompp
        fstp st(0)
        fstp st(0)
        fnstsw word ptr [status]
        fstp st(0)
        fstp st(0)
    }
#endif
    return (status & 0x4100) == 0;
}

// Checks if the entity's bounding sphere is visible within the camera's view frustum
// 0x534540
bool CEntity::GetIsOnScreen() {
#ifdef NOTSA_STATEHASH
    const notsa::rr::Sv67Scope sv67(this); // BOOTLOG67 (log only): IsSphereVisible logs for this entity
#endif
    return TheCamera.IsSphereVisible(GetBoundCentre(), GetBoundRadius());
}

// Performs a more accurate check to see if the entity's oriented bounding box is on screen
// 0x5345D0
bool CEntity::GetIsBoundingBoxOnScreen() {
    auto cm = GetModelInfo()->GetColModel();

    std::array<RwV3d, 2> vecNormals;

    if (m_matrix) {
        auto tempMat = CMatrix();
        Invert(*m_matrix, tempMat);
        TransformVectors(vecNormals.data(), 2, tempMat, &TheCamera.m_avecFrustumWorldNormals[0]);
    } else {
        auto tempTrans = CSimpleTransform();
        tempTrans.Invert(m_placement);
        TransformVectors(vecNormals.data(), 2, tempTrans, &TheCamera.m_avecFrustumWorldNormals[0]);
    }

    for (int32 i = 0; i < 2; ++i) {
        auto chooseComponent = [&](auto member_ptr) {
            return std::signbit(std::invoke(member_ptr, vecNormals[i])) // 0x5346E0: the exe tests the sign bit (shr 0x1f), so -0.0f picks max too
                ? std::invoke(member_ptr, cm->m_boundBox.m_vecMax)
                : std::invoke(member_ptr, cm->m_boundBox.m_vecMin);
        };

        CVector worldBBPoint = TransformFromObjectSpace(CVector{
            chooseComponent(&CVector::x),
            chooseComponent(&CVector::y),
            chooseComponent(&CVector::z)
        });

        // Check whether the point is outside the main frustum
        if (worldBBPoint.Dot(TheCamera.m_avecFrustumWorldNormals[i]) > TheCamera.m_fFrustumPlaneOffsets[i]) {
            // If the mirror is active and the point is inside the mirror frustum, skip
            if (TheCamera.m_bMirrorActive) {
                if (worldBBPoint.Dot(TheCamera.m_avecFrustumWorldNormals_Mirror[i]) <= TheCamera.m_fFrustumPlaneOffsets_Mirror[i]) {
                    continue;
                }
            }
            // Point outside the screen
            ++numBBFailed;
            return false;
        }
    }
    return true;
}

// Modifies the entity's matrix to simulate swaying in the wind,
// typically used for trees and other vegetation
// 0x534E90
void CEntity::ModifyMatrixForTreeInWind() {
#ifdef NOTSA_STATEHASH
    const bool want121 = notsa::rr::BootLog121ObjWant(this) && notsa::rr::BootLog121On(notsa::rr::BL121_OBJ); // BOOTLOG121 (log only, pure reads)
    int branch121 = 0; // 1 paused, 2 no matrix, 3 wind >= 0.5 (table), 4 sine * 0.008, 5 sine * 0.005
    float off121 = 0.f, preX121 = 0.f, preY121 = 0.f;
    char in121[400] = {};
    if (want121) { notsa::rr::BootLog121RwMat(GetModellingMatrix(), in121, sizeof in121); }
    const auto row121 = [&](const char* tag) {
        if (!want121) return;
        char mb[400]; notsa::rr::BootLog121RwMat(GetModellingMatrix(), mb, sizeof mb);
        notsa::rr::BootLog121Row(notsa::rr::BL121_OBJ, tag, this, "branch,paused,wind,windDirX,windDirY,seed,tms,off,atXbefMod,atYbefMod,sway2,tree", { branch121, CTimer::GetIsPaused() ? 1 : 0, (float)CWeather::Wind, (float)CWeather::WindDir.x, (float)CWeather::WindDir.y, (int)m_nRandomSeed, (unsigned)CTimer::GetTimeInMS(), off121, preX121, preY121, GetModelInfo()->IsSwayInWind2() ? 1 : 0, 1 }, false, tag[3] == 'i', mb);
    };
    struct Out121 { decltype(row121)& r; int& b; ~Out121() { r("mw.out"); } } out121{ row121, branch121 };
    if (want121) { row121("mw.in"); }
#endif
    if (CTimer::GetIsPaused()) {
#ifdef NOTSA_STATEHASH
        branch121 = 1;
#endif
        return;
    }

    auto parentMatrix = GetModellingMatrix();
    if (!parentMatrix) {
#ifdef NOTSA_STATEHASH
        branch121 = 2;
#endif
        return;
    }

    auto at = RwMatrixGetAt(parentMatrix);

    float fWindOffset;
    if (!(CWeather::Wind < 0.5F)) { // exe 0x534EDE: `jp` is taken for >= 0.5 and for NaN
#ifdef NOTSA_STATEHASH
        branch121 = 3;
#endif
        auto uiOffset1 = (((m_nRandomSeed + CTimer::GetTimeInMS() * 8) & 0xFFFF) / 4'096) % 16;
        auto uiOffset2 = (uiOffset1 + 1) % 16;
        auto fContrib = static_cast<float>(((m_nRandomSeed + CTimer::GetTimeInMS() * 8) % 4'096)) / 4096.0F;

        // exe 0x534F86-0x534FA7: ((1 - c) * T[o1] + c * T[o2]) + 1, then * Wind * 0.015 (the port added 1 + c * T[o2] to the first term)
        fWindOffset = (1.0F - fContrib) * CWeather::saTreeWindOffsets[uiOffset1];
        fWindOffset += fContrib * CWeather::saTreeWindOffsets[uiOffset2];
        fWindOffset += 1.0F;
        fWindOffset *= CWeather::Wind;
        fWindOffset *= 0.015F;

    } else {
        auto uiTimeOffset = (NOTSA_PTR_ID32(this) + CTimer::GetTimeInMS()) & 0xFFF;

        constexpr float scalingFactor = 6.28f / 4096.f;
        // exe 0x534EE8-0x534F43: Wind >= 0.2 (or NaN) multiplies the sine by the constant 0.008f (0x863984), once - not 0.005f and then 1.6f
        if (!(CWeather::Wind < 0.2F)) {
#ifdef NOTSA_STATEHASH
            branch121 = 4;
#endif
            fWindOffset = X87R(x87::sin(uiTimeOffset * scalingFactor) * 0.008F);
        } else {
#ifdef NOTSA_STATEHASH
            branch121 = 5;
#endif
            fWindOffset = X87R(x87::sin(uiTimeOffset * scalingFactor) * 0.005F);
        }
    }
#ifdef NOTSA_STATEHASH
    off121 = fWindOffset;
#endif

    at->x = fWindOffset;
    if (GetModelInfo()->IsSwayInWind2()) {
        at->x += CWeather::Wind * 0.03F;
    }

    at->y = at->x;
    at->x *= CWeather::WindDir.x;
    at->y *= CWeather::WindDir.y;
#ifdef NOTSA_STATEHASH
    preX121 = at->x; preY121 = at->y;
#endif

    CWindModifiers::FindWindModifier(GetPosition(), &at->x, &at->y);
    UpdateRwFrame();
}

// Modifies the entity's matrix to simulate a banner flapping in the wind
// This function is unused in the final game
// unused
// 0x535040
void CEntity::ModifyMatrixForBannerInWind() {
    if (CTimer::GetIsPaused()) {
        return;
    }

    auto vecPos = CVector2D(GetPosition());
    auto uiOffset = static_cast<uint16>(16 * (CTimer::GetTimeInMS() + (NOTSA_FTOL(uint16, vecPos.x + vecPos.y) * 64)));

    float wind;
    if (CWeather::Wind < 0.1f) {
        wind = 0.2f;
    } else if (CWeather::Wind < 0.8f) {
        wind = 0.43f;
    } else {
        wind = 0.66f;
    }

    auto   fContrib = static_cast<float>(uiOffset & 0x7FF) / 2048.0F;
    uint32 uiIndex = uiOffset / 2'048;
    auto   fWindOffset = (1.0F - fContrib) * CWeather::saBannerWindOffsets[uiIndex];
    fWindOffset += fContrib * CWeather::saBannerWindOffsets[(uiIndex + 1) & 0x1F];
    fWindOffset *= wind; // 0x535107: the exe scales by the selected constant (0.2 / 0.43 / 0.66), not by CWeather::Wind itself

    auto fZPos = sqrt(1.0F - fWindOffset * fWindOffset); // 0x535113: fld / fmul self / fsubr 1.0 / fsqrt

    CMatrix& matrix = GetMatrix();
    auto vecCross = matrix.GetForward().Cross(matrix.GetUp());
    vecCross.z = 0.0F;
    vecCross.Normalise();

    auto vecWind = CVector(vecCross * fWindOffset, fZPos);
    auto vecCross2 = matrix.GetForward().Cross(vecWind);

    matrix.GetRight() = vecCross2;
    matrix.GetUp() = vecWind;

    UpdateRwMatrix();
    UpdateRwFrame();
}

// Gets the RenderWare matrix associated with the entity's RwObject frame
// 0x46A2D0
RwMatrix* CEntity::GetModellingMatrix() {
    if (!GetRwObject()) {
        return nullptr;
    }

    return GetRwMatrix();
}

// Gets the collision model for the entity
// For vehicles, this can return a special collision model if one is active
// 0x535300
CColModel* CEntity::GetColModel() const {
    if (GetIsTypeVehicle()) {
        const auto veh = AsVehicle();
        if (veh->m_vehicleSpecialColIndex > -1) {
            return &CVehicle::m_aSpecialColModel[veh->m_vehicleSpecialColIndex];
        }
    }

    return GetModelInfo()->GetColModel();
}

// Calculates the four corner points of the 2D projection of the entity's
// oriented bounding box onto the XY plane
// https://gamedev.stackexchange.com/a/35948
// https://gamedev.stackexchange.com/questions/153326/how-to-rotate-directional-billboard-particle-sprites-toward-the-direction-the-pa/153814#153814
// 0x535340
void CEntity::CalculateBBProjection(CVector* point1, CVector* point2, CVector* point3, CVector* point4) {
    CMatrix& matrix = GetMatrix();

    // Extract local axes from the matrix
    const auto& [right, forward, up] = std::make_tuple(
        matrix.GetRight(),
        matrix.GetForward(),
        matrix.GetUp()
    );

    // Calculate the lengths of the projections of the object's local axes. This allows for scaling to be taken into account,
    // since when scaling is present, the lengths of the right, forward, and up vectors will differ from 1
    const auto [lengthProjX, lengthProjY, lengthProjZ] = std::make_tuple(
        std::sqrt(right.y * right.y + right.x * right.x),     // 0x535340: XY-only lengths (the z component is not part of the projection)
        std::sqrt(forward.y * forward.y + forward.x * forward.x),
        std::sqrt(up.y * up.y + up.x * up.x)
    );

    // Get bounding box
    const auto cm = GetModelInfo()->GetColModel();
    const auto [sizeBBX, sizeBBY, sizeBBZ] = std::make_tuple(
        std::max(-cm->m_boundBox.m_vecMin.x, cm->m_boundBox.m_vecMax.x),
        std::max(-cm->m_boundBox.m_vecMin.y, cm->m_boundBox.m_vecMax.y),
        std::max(-cm->m_boundBox.m_vecMin.z, cm->m_boundBox.m_vecMax.z)
    );

    // Calculate sizes
    const auto [totalSizeX, totalSizeY, totalSizeZ] = std::make_tuple(
        sizeBBX * lengthProjX * 2.0F,
        sizeBBY * lengthProjY * 2.0F,
        sizeBBZ * lengthProjZ * 2.0F
    );

    const auto& pos = GetPosition();

    float offsetLength1, offsetWidth1, offsetLength;
    float offsetLength2, offsetWidth2, offsetWidth;
    CVector main;
    CVector higherPoint, lowerPoint;

    // Determine dominant axis and compute direction vectors
    if (totalSizeX > totalSizeY && totalSizeX > totalSizeZ) {
        main = CVector(right.x, right.y, 0.0F);
        higherPoint = pos + main * sizeBBX;
        lowerPoint = pos - main * sizeBBX;

        main.Normalise();
        offsetLength1 = (main.x * forward.x + main.y * forward.y) * sizeBBY;
        offsetWidth1  = (main.x * forward.y - main.y * forward.x) * sizeBBY;
        offsetLength2 = (main.x * up.x      + main.y * up.y)      * sizeBBZ;
        offsetWidth2  = (main.x * up.y      - main.y * up.x)      * sizeBBZ;
    } else if (totalSizeY > totalSizeZ) {
        main = CVector(forward.x, forward.y, 0.0F);
        higherPoint = pos + main * sizeBBY;
        lowerPoint = pos - main * sizeBBY;

        main.Normalise();
        offsetLength1 = (main.x * right.x + main.y * right.y) * sizeBBX;
        offsetWidth1  = (main.x * right.y - main.y * right.x) * sizeBBX;
        offsetLength2 = (main.x * up.x    + main.y * up.y)    * sizeBBZ;
        offsetWidth2  = (main.x * up.y    - main.y * up.x)    * sizeBBZ;
    } else {
        main = CVector(up.x, up.y, 0.0F);
        higherPoint = pos + main * sizeBBZ;
        lowerPoint = pos - main * sizeBBZ;

        main.Normalise();
        offsetLength1 = (main.x * right.x   + main.y * right.y)   * sizeBBX;
        offsetWidth1  = (main.x * right.y   - main.y * right.x)   * sizeBBX;
        offsetLength2 = (main.x * forward.x + main.y * forward.y) * sizeBBY;
        offsetWidth2  = (main.x * forward.y - main.y * forward.x) * sizeBBY;
    }

    // Compute absolute values and sums
    const auto exeAbs = [](float v) { return v < 0.0F ? -v : v; }; // the exe's `if (v < 0) v = -v`: -0 and NaN keep their sign bit
    offsetLength = exeAbs(offsetLength1) + exeAbs(offsetLength2);
    offsetWidth  = exeAbs(offsetWidth2)  + exeAbs(offsetWidth1);

    // Helper lambda for corner calculation
    const auto calcCorner = [&](const CVector& base, float sign1, float sign2) -> CVector {
        return {
            base.x + sign1 * (main.x * offsetLength) + sign2 * (main.y * offsetWidth),
            base.y + sign1 * (main.y * offsetLength) + sign2 * (-main.x * offsetWidth),
            pos.z
        };
    };

    *point1 = calcCorner(higherPoint, 1.0F, -1.0F);
    *point2 = calcCorner(higherPoint, 1.0F, 1.0F);
    *point3 = calcCorner(lowerPoint, -1.0F, 1.0F);
    *point4 = calcCorner(lowerPoint, -1.0F, -1.0F);
}

// Updates the animations for the entity's RenderWare clump, if it has any
// Animations are only updated if the entity is on screen
// 0x535F00
void CEntity::UpdateAnim() {
    m_bDontUpdateHierarchy = false;
    if (!GetRwObject() || RwObjectGetType(GetRwObject()) != rpCLUMP) {
        return;
    }

    if (!RpAnimBlendClumpGetFirstAssociation(GetRpClump())) {
        return;
    }

    bool  bOnScreen;
    float fStep;
    if (GetIsTypeObject() && AsObject()->m_nObjectType == eObjectType::OBJECT_TYPE_CUTSCENE) {
        bOnScreen = true;
        fStep = CTimer::GetTimeStepNonClippedInSeconds();
    } else {
        if (!m_bOffscreen) {
            m_bOffscreen = !GetIsOnScreen();
        }

        bOnScreen = !m_bOffscreen;
        fStep = CTimer::GetTimeStepInSeconds();
    }

#ifdef NOTSA_STATEHASH
    const CPed* ped96 = GetIsTypePed() ? AsPed() : nullptr; // BOOTLOG96 (log only)
    const bool want96 = notsa::rr::Ik96Want(ped96);
    if (want96) notsa::rr::BootLog96(ped96, "B<", "step=%08x onScreen=%d", std::bit_cast<uint32_t>(fStep), (int)bOnScreen);
#endif
    RpAnimBlendClumpUpdateAnimations(GetRpClump(), fStep, bOnScreen);
#ifdef NOTSA_STATEHASH
    if (want96) notsa::rr::BootLog96(ped96, "B>", "");
#endif
}

// Checks if the entity is currently visible on screen
// 0x536BC0
bool CEntity::IsVisible() {
    if (!GetRwObject() || !GetIsVisible()) {
        return false;
    }

    return GetIsOnScreen();
}

// Calculates the distance from the collision model's center of mass
// to the base (lowest Z point) of the model
// 0x536BE0
float CEntity::GetDistanceFromCentreOfMassToBaseOfModel() const {
    float lowestZ;

    CColModel& colMod = *GetColModel();
    lowestZ = colMod.m_boundBox.m_vecMin.z;
    return -lowestZ;
}

// Removes a specific reference to this entity from its list of references
// Used when an entity that was pointing to this one is now pointing elsewhere or is being destroyed
// in references.cpp
// 0x571A00
void CEntity::CleanUpOldReference(CEntity** entity) {
    auto lastnextp = &m_pReferences;
    for (auto ref = m_pReferences; ref; ref = ref->m_pNext) {
        if (ref->m_ppEntity == entity) {
            *lastnextp = ref->m_pNext;
            ref->m_pNext = CReferences::pEmptyList;
            CReferences::pEmptyList = ref;
            ref->m_ppEntity = nullptr;
            break;
        }
        lastnextp = &ref->m_pNext;
    }
}

// Notifies all entities that reference this one that it's being destroyed
// It iterates through its list of references and sets their pointers to null
// in references.cpp
// 0x571A40
void CEntity::ResolveReferences() {
#ifdef NOTSA_INPUT_INJECT
    dbg3::NoteResolved(this);
#endif
    for (auto ref = m_pReferences; ref; ref = ref->m_pNext) {
        if (*ref->m_ppEntity == this) { // 0x571A53: no null check of ppEntity in the exe either (a node on an entity's list always holds a pointer)
#ifdef NOTSA_STATEHASH
            if (notsa::rr::BootLog121AttrWatched(ref->m_ppEntity)) { // BOOTLOG121 NOTSA_BOOTLOG_ATTR (log only, pure reads)
                notsa::rr::BootLog121Row(notsa::rr::BL121_ATTR, "at.resolved", this, "refAddr", { (const void*)ref->m_ppEntity }, false, true);
            }
#endif
            *ref->m_ppEntity = nullptr;
        }
    }

    if (m_pReferences) {
        auto head = m_pReferences;

        auto tail = head;
        while (tail->m_pNext) {
            tail = tail->m_pNext;
        }

        for (auto ref = head; ref; ref = ref->m_pNext) {
            ref->m_ppEntity = nullptr;
        }

        tail->m_pNext = CReferences::pEmptyList;
        CReferences::pEmptyList = head;

        m_pReferences = nullptr;
    }
}

// Cleans up the entity's reference list by removing any references
// from other entities that no longer point to this one
// in references.cpp
// 0x571A90
void CEntity::PruneReferences() {
    if (!m_pReferences) {
        return;
    }

    auto refs = m_pReferences;
    auto ppPrev = &m_pReferences;

    while (refs) {
        if (*refs->m_ppEntity == this) {
            ppPrev = &refs->m_pNext;
            refs = refs->m_pNext;
        } else {
            auto refTemp = refs->m_pNext;
            *ppPrev = refs->m_pNext;
            refs->m_pNext = CReferences::pEmptyList;
            CReferences::pEmptyList = refs;
            refs->m_ppEntity = nullptr;
            refs = refTemp;
        }
    }
}

// Registers a new reference to this entity
// The `entity` parameter is a pointer to a CEntity pointer that now points to `this`
// in references.cpp
// 0x571B70
void CEntity::RegisterReference(CEntity** entity) {
    if (GetIsTypeBuilding() && !m_bIsTempBuilding && !m_bIsProcObject && !GetIplIndex()) {
        return;
    }

    for (auto refs = m_pReferences; refs; refs = refs->m_pNext) {
        if (refs->m_ppEntity == entity) {
            return;
        }
    }

    if (!CReferences::pEmptyList) {
        // 0x571BC0..0x571C90: the exe walks each pool from its LAST slot down to the first (peds, then vehicles, then objects) and stops at the first entity whose pruning freed a node
        const auto PruneUntilFree = [](auto* pool) {
            for (auto i = (int32)pool->GetSize(); i-- > 0;) {
                if (auto* const e = pool->GetAt(i)) {
                    e->PruneReferences();
                    if (CReferences::pEmptyList) {
                        return;
                    }
                }
            }
        };
        PruneUntilFree(GetPedPool());
        if (!CReferences::pEmptyList) {
            PruneUntilFree(GetVehiclePool());
        }
        if (!CReferences::pEmptyList) {
            PruneUntilFree(GetObjectPool());
        }
    }

#ifdef NOTSA_STATEHASH
    if (!CReferences::pEmptyList) { notsa::rr::BootLogRefsFail(this); } // REFS (log only)
#endif
#ifdef NOTSA_INPUT_INJECT // Wine run diagnostics: the exe silently drops the registration when all 3000 refs are live (-> dangling pointers later)
    if (!CReferences::pEmptyList) {
        static int s_Reports = 0;
        if (s_Reports++ < 3) {
            uint32 peds = 0, vehs = 0, objs = 0;
            for (auto& e : GetPedPool()->GetAllValid())     { peds += CReferences::ListSize(e.m_pReferences); }
            for (auto& e : GetVehiclePool()->GetAllValid()) { vehs += CReferences::ListSize(e.m_pReferences); }
            for (auto& e : GetObjectPool()->GetAllValid())  { objs += CReferences::ListSize(e.m_pReferences); }
            NOTSA_LOG_ERR("RegisterReference: out of CReferences (3000) registering {} (type={}, model={}, refs on it={}) from pointer {}; refs held by peds={} vehicles={} objects={}, rest elsewhere={}",
                (void*)this, (int)GetType(), (int)m_nModelIndex, CReferences::ListSize(m_pReferences), (void*)entity, peds, vehs, objs, 3000 - (int)(peds + vehs + objs));
        }
    }
#endif
    if (CReferences::pEmptyList) {
        auto pEmptyRef = CReferences::pEmptyList;
        CReferences::pEmptyList = pEmptyRef->m_pNext;
        pEmptyRef->m_pNext = m_pReferences;
        m_pReferences = pEmptyRef;
        pEmptyRef->m_ppEntity = entity;
#ifdef NOTSA_STATEHASH
        notsa::rr::BootLog148Take(pEmptyRef); // REFSITES2 (log only)
#endif
    }
}

// Processes all light-type 2dEffects for this entity
// This creates coronas, point lights, and shadows based on the effect's properties
// in Coronas.cpp
// 0x6FC7A0
void CEntity::ProcessLightsForEntity() {
    constexpr static const uint16 randomSeedRandomiser[8] = { 0, 27'034, 43'861, 52'326, 64'495, 38'437, 21'930, 39'117 }; // 0x8D5028
    constexpr static const float FADE_RATE = 0.00090009003f; // 0x872538 (bits 0x3A6BF405 = 1/1111, not 0.0009f = 0x3A6BF404)

    const auto dayNightBalance = GetDayNightBalance();
    if (m_bRenderDamaged || !GetIsVisible()) {
        return;
    }

    if (GetIsTypeVehicle()) {
        if (AsVehicle()->physicalFlags.bRenderScorched) {
            return;
        }
    } else if (m_matrix && m_matrix->GetUp().z < 0.96f) {
        return;
    }

    CBaseModelInfo* mi = GetModelInfo();
    const int32 numEffects = mi->m_n2dfxCount;
    if (!numEffects) {
        return;
    }

    for (int32 C = 0; C < numEffects; ++C) {
        const auto* effect = mi->Get2dEffect(C);
        float TimeFade = 1.0f;
        const auto randomSeed = m_nRandomSeed ^ randomSeedRandomiser[C % 8];

        if (effect->m_Type == e2dEffectType::EFFECT_SUN_GLARE && CWeather::SunGlare >= 0.0f) {
            auto effectPos = TransformFromObjectSpace(effect->m_Pos);
            auto direction = effectPos - GetPosition();
            direction.Normalise();

            const auto cameraPos = TheCamera.GetPosition();
            auto cameraDir = cameraPos - effectPos;
            // 0x6FC8E0..0x6FC91B: the length is sqrt((y*y + z*z) + x*x) (CVector::Magnitude adds x*x + y*y first)
            const float cameraDist = (float)std::sqrt(((x87d)cameraDir.y * cameraDir.y + (x87d)cameraDir.z * cameraDir.z) + (x87d)cameraDir.x * cameraDir.x);
            const auto scale = 2.0f / cameraDist;
            auto scaledCameraDir = cameraDir * scale;

            direction += scaledCameraDir;
            direction.Normalise();

            const auto dotProduct = -direction.Dot(CTimeCycle::m_VectorToSun[CTimeCycle::m_CurrentStoredValue]);
            if (dotProduct > 0.0f) {
                const auto glare = std::sqrt(dotProduct) * CWeather::SunGlare;
                const auto radius = std::sqrt(cameraDist) * CWeather::SunGlare * 0.5f;
                effectPos += scaledCameraDir;

                CCoronas::RegisterCorona(
                    NOTSA_PTR_ID32(this) + C + 0x21, // 0x6FC9E8: lea edx, [edi + ebp + 0x21] (this + C + 33, not the random seed)
                    nullptr,
                    NOTSA_FTOL(uint8, (CTimeCycle::m_CurrentColours.m_nSunCoreRed + 510) * glare * ExeRecip(3.0f)),
                    NOTSA_FTOL(uint8, (CTimeCycle::m_CurrentColours.m_nSunCoreGreen + 510) * glare * ExeRecip(3.0f)),
                    NOTSA_FTOL(uint8, (CTimeCycle::m_CurrentColours.m_nSunCoreBlue + 510) * glare * ExeRecip(3.0f)),
                    255,
                    effectPos,
                    radius,
                    120.0f,
                    gpCoronaTexture[CORONATYPE_SHINYSTAR],
                    eCoronaFlareType::FLARETYPE_NONE,
                    eCoronaReflType::CORREFL_NONE,
                    eCoronaLOSCheck::LOSCHECK_OFF,
                    eCoronaTrail::TRAIL_OFF,
                    0.0f,
                    false,
                    1.5f,
                    0,
                    15.0f,
                    false,
                    false
                );
            }
            continue;
        }

        if (effect->m_Type != e2dEffectType::EFFECT_LIGHT) {
            continue;
        }

        auto effectPos = TransformFromObjectSpace(effect->m_Pos);
        bool ApplyLight = false;
        bool ApplyOffVersion = false;
        bool ApplyOnVersion = false;
        bool UpdateCoors = false;
        float LightFade = 1.0f;

        if (effect->light.m_bAtDay && effect->light.m_bAtNight) {
            ApplyOffVersion = true;
        } else if (effect->light.m_bAtDay && dayNightBalance < 1.0f) {
            ApplyOffVersion = true;
            LightFade = 1.0f - dayNightBalance;
        } else if (effect->light.m_bAtNight && dayNightBalance > 0.0f) {
            ApplyOffVersion = true;
            LightFade = dayNightBalance;
        }

        const auto& entityPos = GetPosition();
        const auto flashType = effect->light.m_nCoronaFlashType;

        if (flashType == e2dCoronaFlashType::FLASH_RANDOM_WHEN_WET && CWeather::WetRoads > 0.5f || ApplyOffVersion) {
            switch (flashType) {
            case e2dCoronaFlashType::FLASH_DEFAULT:
                ApplyLight = true;
                break;
            case e2dCoronaFlashType::FLASH_RANDOM:
            case e2dCoronaFlashType::FLASH_RANDOM_WHEN_WET:
                if ((CTimer::GetTimeInMS() ^ randomSeed) & 0x60) {
                    ApplyLight = true;
                } else {
                    ApplyOnVersion = true;
                }
                if ((randomSeed ^ (CTimer::GetTimeInMS() / 2'048)) & 0x3) { // 0x6FCBD2: shr ecx, 0xB
                    ApplyLight = true;
                }
                break;
            case e2dCoronaFlashType::FLASH_ANIM_SPEED_4X:
                if (((CTimer::GetTimeInMS() + C * 128) & 0x200) == 0) {
                    UpdateCoors = true;
                } else {
                    ApplyLight = true;
                }
                break;
            case e2dCoronaFlashType::FLASH_ANIM_SPEED_2X:
                if (((CTimer::GetTimeInMS() + C * 256) & 0x400) == 0) {
                    UpdateCoors = true;
                } else {
                    ApplyLight = true;
                }
                break;
            case e2dCoronaFlashType::FLASH_ANIM_SPEED_1X:
                if (((CTimer::GetTimeInMS() + C * 512) & 0x800) == 0) {
                    UpdateCoors = true;
                } else {
                    ApplyLight = true;
                }
                break;
            case e2dCoronaFlashType::FLASH_UNKN:
                if (static_cast<uint8>(randomSeed) > 0x10) {
                    ApplyLight = true;
                    break;
                }
                if ((CTimer::GetTimeInMS() ^ (randomSeed * 8)) & 0x60) {
                    ApplyLight = true;
                } else {
                    ApplyOnVersion = true;
                }
                if ((randomSeed ^ (CTimer::GetTimeInMS() / 2'048)) & 0x3) { // 0x6FCBD2: shr ecx, 0xB
                    ApplyLight = true;
                }
                break;
            case e2dCoronaFlashType::FLASH_TRAINCROSSING:
                if (GetIsTypeObject() && AsObject()->objectFlags.bTrainCrossEnabled) {
                    if (CTimer::GetTimeInMS() & 0x400) {
                        ApplyLight = true;
                    }
                    if (C & 1) {
                        ApplyLight = !ApplyLight;
                    }
                }
                if (C >= 4) {
                    ApplyLight = false;
                }
                break;
            case e2dCoronaFlashType::FLASH_UNUSED:
                if (CBridge::ShouldLightsBeFlashing() && (CTimer::GetTimeInMS() & 0x1FF) < 0x3C) {
                    ApplyLight = true;
                }
                break;
            case e2dCoronaFlashType::FLASH_ONLY_RAIN:
                if (CWeather::Rain > 0.0001f) {
                    TimeFade = CWeather::Rain;
                    ApplyLight = true;
                }
                break;
            case e2dCoronaFlashType::FLASH_5ON_5OFF:
            case e2dCoronaFlashType::FLASH_6ON_4OFF:
            case e2dCoronaFlashType::FLASH_4ON_6OFF: {
                ApplyLight = true;
                // 0x6FCCB8..0x6FCD46: all signed; the x/y terms are added to the integer in the x87 (fiadd) BEFORE the truncation, mode = (rem * 9) / 10000 (magic multiply)
                int32 offset = (int32)(CTimer::GetTimeInMS() + 3'333u * (uint32)(flashType - 11));
                offset = NOTSA_FTOL(int32, entityPos.x * 20.0f + (x87d)offset);
                offset = NOTSA_FTOL(int32, entityPos.y * 10.0f + (x87d)offset);

                const int32 rem  = offset % 10'000;
                const int32 mode = (rem * 9) / 10'000;
                const float fade = (float)(rem - 1'111 * mode) * FADE_RATE;

                switch ((uint32)mode) { // 0x6FCD4A: cmp edx, 3 / ja (unsigned)
                case 0:  TimeFade = fade; break;
                case 1:
                case 2:  TimeFade = 1.0f; break;
                case 3:  TimeFade = 1.0f - fade; break;
                default: ApplyLight = false; break;
                }
                break;
            }
            default:
                break;
            }
        }

        // CORONAS
        bool skipCoronaChecks = false;
        if (CGameLogic::LaRiotsActiveHere()) {
            bool lightsOn = ApplyLight;
            lightsOn = lightsOn && !GetIsTypeVehicle();
            lightsOn = lightsOn && ((randomSeed & 3) == 0 || (randomSeed & 3) == 1 && ((CTimer::GetTimeInMS() ^ (randomSeed * 8)) & 0x60));

            if (lightsOn) {
                ApplyLight = false;
                ApplyOnVersion = true;
                skipCoronaChecks = true;

                CCoronas::RegisterCorona(
                    NOTSA_PTR_ID32(this) + C,
                    nullptr,
                    0,
                    0,
                    0,
                    255,
                    effectPos,
                    effect->light.m_fCoronaSize,
                    effect->light.m_fCoronaFarClip,
                    effect->light.m_pCoronaTex,
                    static_cast<eCoronaFlareType>(effect->light.m_nCoronaFlareType),
                    static_cast<eCoronaReflType>(effect->light.m_bCoronaEnableReflection),
                    static_cast<eCoronaLOSCheck>(effect->light.m_bCheckObstacles),
                    eCoronaTrail::TRAIL_OFF,
                    0.0f,
                    effect->light.m_bOnlyLongDistance,
                    1.5f,
                    0,
                    15.0f,
                    false,
                    false
                );
            }
        }

        if (!skipCoronaChecks && ApplyLight) {
            bool canCreateLight = true;
            if (effect->light.m_bCheckDirection) {
                const auto& camPos = TheCamera.GetPosition();
                CVector lightOffset{
                    static_cast<float>(effect->light.offsetX),
                    static_cast<float>(effect->light.offsetY),
                    static_cast<float>(effect->light.offsetZ)
                };
                const auto lightPos = GetMatrix().TransformVector(lightOffset);
                const auto dot = lightPos.Dot(camPos - effectPos);
                canCreateLight = !(dot < 0.0f); // 0x6FCE4D: fcomp / test ah, 5 / jp - a NaN dot counts as visible
            }

            if (canCreateLight) {
                skipCoronaChecks = true;
                auto brightness = TimeFade;
                if (effect->light.m_bBlinking1) {
                    brightness = (1.0f - (CGeneral::GetRandomNumber() % 32) * 0.012f) * TimeFade;
                }
                if (effect->light.m_bBlinking2 && (CTimer::GetFrameCounter() + randomSeed) & 3) {
                    brightness = 0.0f;
                }
                if (effect->light.m_bBlinking3 && (CTimer::GetFrameCounter() + randomSeed) & 0x3F) {
                    if (((CTimer::GetFrameCounter() + randomSeed) & 0x3F) == 1) {
                        brightness *= 0.5f;
                    } else {
                        brightness = 0.0f;
                    }
                }

                auto sizeMult = 1.0f;
                if (GetModelIndex() == MODEL_RCBARON) {
                    brightness *= 1.9f;
                    sizeMult = 2.0f;
                }

                TimeFade = CTimeCycle::m_CurrentColours.m_fSpriteBrightness * brightness * ExeRecip(10.0f);
                const auto coronaSize = effect->light.m_fCoronaSize * sizeMult;

                CCoronas::RegisterCorona(
                    NOTSA_PTR_ID32(this) + C,
                    nullptr,
                    NOTSA_FTOL(uint8, static_cast<float>(effect->light.m_color.red) * TimeFade),
                    NOTSA_FTOL(uint8, static_cast<float>(effect->light.m_color.green) * TimeFade),
                    NOTSA_FTOL(uint8, static_cast<float>(effect->light.m_color.blue) * TimeFade),
                    NOTSA_FTOL(uint8, LightFade * 255.0f),
                    effectPos,
                    coronaSize,
                    effect->light.m_fCoronaFarClip,
                    effect->light.m_pCoronaTex,
                    static_cast<eCoronaFlareType>(effect->light.m_nCoronaFlareType),
                    static_cast<eCoronaReflType>(effect->light.m_bCoronaEnableReflection),
                    static_cast<eCoronaLOSCheck>(effect->light.m_bCheckObstacles),
                    eCoronaTrail::TRAIL_OFF,
                    0.0f,
                    effect->light.m_bOnlyLongDistance,
                    0.8f,
                    0,
                    15.0f,
                    effect->light.m_bOnlyFromBelow,
                    effect->light.m_bUpdateHeightAboveGround
                );
            } else {
                ApplyLight = false;
                UpdateCoors = true;
            }
        }

        if (!skipCoronaChecks && ApplyOnVersion) {
            skipCoronaChecks = true;
            CCoronas::RegisterCorona(
                NOTSA_PTR_ID32(this) + C,
                nullptr,
                0,
                0,
                0,
                255,
                effectPos,
                effect->light.m_fCoronaSize,
                effect->light.m_fCoronaFarClip,
                effect->light.m_pCoronaTex,
                static_cast<eCoronaFlareType>(effect->light.m_nCoronaFlareType),
                static_cast<eCoronaReflType>(effect->light.m_bCoronaEnableReflection),
                static_cast<eCoronaLOSCheck>(effect->light.m_bCheckObstacles),
                eCoronaTrail::TRAIL_OFF,
                0.0f,
                effect->light.m_bOnlyLongDistance,
                1.5f,
                0,
                15.0f,
                false,
                false
            );
        }

        if (!skipCoronaChecks && UpdateCoors) {
            CCoronas::UpdateCoronaCoors(
                NOTSA_PTR_ID32(this) + C,
                effectPos,
                effect->light.m_fCoronaFarClip,
                0.0f
            );
        }

        // POINT LIGHTS
        bool skipLights = false;
        if (effect->light.m_fPointlightRange != 0.0f && ApplyLight) {
            const auto& color = effect->light.m_color;
            if (color.red || color.green || color.blue) {
                const float colorMult = LightFade * TimeFade / 256.0f;
                skipLights = true;
                CPointLights::AddLight(
                    ePointLightType::PLTYPE_POINTLIGHT,
                    effectPos,
                    CVector{},
                    effect->light.m_fPointlightRange,
                    static_cast<float>(color.red) * colorMult,
                    static_cast<float>(color.green) * colorMult,
                    static_cast<float>(color.blue) * colorMult,
                    effect->light.m_nFogType,
                    true,
                    nullptr
                );
            } else {
                CPointLights::AddLight(
                    ePointLightType::PLTYPE_ANTILIGHT,
                    effectPos,
                    CVector{},
                    effect->light.m_fPointlightRange,
                    0.0f,
                    0.0f,
                    0.0f,
                    RwFogType::rwFOGTYPENAFOGTYPE,
                    true,
                    nullptr
                );
            }
        }

        if (!skipLights) {
            const auto& color = effect->light.m_color;
            if (effect->light.m_nFogType & RwFogType::rwFOGTYPEEXPONENTIAL) {
                CPointLights::AddLight(
                    ePointLightType::PLTYPE_ONLYFOGEFFECT_ALWAYS,
                    effectPos,
                    CVector{},
                    0.0f,
                    color.red / 256.0f,
                    color.green / 256.0f,
                    color.blue / 256.0f,
                    RwFogType::rwFOGTYPEEXPONENTIAL,
                    true,
                    nullptr
                );
            } else if (effect->light.m_nFogType & RwFogType::rwFOGTYPELINEAR && ApplyLight && effect->light.m_fPointlightRange == 0.0f) {
                CPointLights::AddLight(
                    ePointLightType::PLTYPE_ONLYFOGEFFECT,
                    effectPos,
                    CVector{},
                    0.0f,
                    color.red / 256.0f,
                    color.green / 256.0f,
                    color.blue / 256.0f,
                    RwFogType::rwFOGTYPELINEAR,
                    true,
                    nullptr
                );
            }
        }

        // PC Only?
        // SHADOWS
        if (effect->light.m_fShadowSize != 0.0f) {
            float shadowZ = 15.0f;
            if (effect->light.m_nShadowZDistance) {
                shadowZ = static_cast<float>(static_cast<uint8>(effect->light.m_nShadowZDistance)); // 0x6FD372: movzx
            }

            if (ApplyLight) {
                auto color = effect->light.m_color;
                // 0x6FD3B4..0x6FD3FC: ((channel * multiplier) * TimeFade) * (1/256), left to right
                const float shadowMult = static_cast<float>(effect->light.m_nShadowColorMultiplier);
                color.red = NOTSA_FTOL(uint8, static_cast<float>(color.red) * shadowMult * TimeFade * 0.00390625f);
                color.green = NOTSA_FTOL(uint8, static_cast<float>(color.green) * shadowMult * TimeFade * 0.00390625f);
                color.blue = NOTSA_FTOL(uint8, static_cast<float>(color.blue) * shadowMult * TimeFade * 0.00390625f);

                CShadows::StoreStaticShadow(
                    NOTSA_PTR_ID32(this) + C,
                    eShadowType::SHADOW_ADDITIVE,
                    effect->light.m_pShadowTex,
                    effectPos,
                    effect->light.m_fShadowSize,
                    0.0f,
                    0.0f,
                    -effect->light.m_fShadowSize,
                    128,
                    color.red,
                    color.green,
                    color.blue,
                    shadowZ,
                    1.0f,
                    40.0f,
                    false,
                    0.0f
                );
            } else if (ApplyOnVersion) {
                CShadows::StoreStaticShadow(
                    NOTSA_PTR_ID32(this) + C,
                    eShadowType::SHADOW_ADDITIVE,
                    effect->light.m_pShadowTex,
                    effectPos,
                    effect->light.m_fShadowSize,
                    0.0f,
                    0.0f,
                    -effect->light.m_fShadowSize,
                    0,
                    0,
                    0,
                    0,
                    shadowZ,
                    1.0f,
                    40.0f,
                    false,
                    0.0f
                );
            }
        }
    }
}

// Finds and removes any escalator data associated with this entity
// in fluff.cpp
// 0x717900
void CEntity::RemoveEscalatorsForEntity() {
    // 0x717910..0x717933: the exe walks all 32 escalators and switches off every one that uses this entity (no early return after the first)
    for (auto& escalator : CEscalators::GetAllExists()) {
        if (escalator.GetEntity() == this) {
            escalator.Remove();
        }
    }
}

// Checks if the entity is occluded by any active occluders in the world
// It tests various points on the entity's bounding box against the occluders
// in occlusion.cpp
// 0x71FAE0
bool CEntity::IsEntityOccluded() {
    // 0x71FAE0: the bound centre is computed before the occluder count is looked at
    const CVector center = GetBoundCentre();

    if (COcclusion::GetActiveOccluders().empty()) {
#ifdef NOTSA_STATEHASH
        notsa::rr::BootLog57Ent(this, '0', 0, -1, center, nullptr, 0.f); // BOOTLOG57 (log only)
#endif
        return false;
    }

    CVector centerScrPos;
    float   scaleX, scaleY;
    if (!CalcScreenCoors(center, centerScrPos, scaleX, scaleY)) {
#ifdef NOTSA_STATEHASH
        notsa::rr::BootLog57Ent(this, 'S', 0, -1, center, nullptr, 0.f); // BOOTLOG57 (log only)
#endif
        return false;
    }

    const auto* mi = GetModelInfo();
    const auto& bb = mi->GetColModel()->GetBoundingBox();

    const auto longEdge = scaleX > scaleY ? scaleX : scaleY; // 0x71FB27: fcomp + `test ah, 0x41`
    const auto boundingRadius = mi->GetColModel()->GetBoundRadius();
    const auto occlusionRadius = boundingRadius * longEdge * 0.9f;

    const CVector min = bb.m_vecMin,
                  max = bb.m_vecMax;

#ifdef NOTSA_STATEHASH
    int occ57Idx = -1; // BOOTLOG57
#endif
    for (const auto& o : COcclusion::GetActiveOccluders()) {
#ifdef NOTSA_STATEHASH
        occ57Idx++; // BOOTLOG57
#endif
        // 0x71FB96: the distance is a signed 16-bit value there (movsx), compared as `dist < z - radius` (NaN skips the occluder)
        if (!((float)(int16)o.m_DistToCam < centerScrPos.z - boundingRadius)) {
            continue;
        }

        // Checking the center with the occlusion radius
        if (o.IsPointWithinOcclusionArea(centerScrPos, occlusionRadius)) {
            if (o.IsPointBehindOccluder(center, boundingRadius)) {
#ifdef NOTSA_STATEHASH
                notsa::rr::BootLog57Ent(this, 'C', 1, occ57Idx, center, &centerScrPos, boundingRadius); // BOOTLOG57 (log only)
#endif
                return true;
            }
        }

        // Checking the center without radius
        if (!o.IsPointWithinOcclusionArea(centerScrPos)) {
            continue;
        }

        // The exe transforms the corner points one after the other through the entity's matrix (GetMatrix: a placement-only entity gets a matrix allocated, even after
        // an earlier point failed) and only tests them while no point failed yet
        const auto OccludedPt = [&](const CVector& objPt, bool alreadyFailed) -> bool {
            const auto ws = GetMatrix().TransformPoint(objPt);
            if (alreadyFailed) {
                return false;
            }
            CVector scr;
            return CalcScreenCoors(ws, scr) && o.IsPointWithinOcclusionArea(scr) && o.IsPointBehindOccluder(ws);
        };

        bool failed = !OccludedPt(min, false);                                    // Point 1: min
        failed = failed || !OccludedPt(max, failed);                              // Point 2: max
        failed = failed || !OccludedPt({ min.x, max.y, max.z }, failed);          // Point 3
        if (failed) {
            (void)OccludedPt({ max.x, min.y, min.z }, true);                      // Point 4 is still transformed (matrix allocation)
            continue;
        }
        if (!OccludedPt({ max.x, min.y, min.z }, false)) {
            continue;
        }

        // Checking bounding box dimensions (0x71FEE4: `fcomp` + `test ah, 0x41`: NaN counts as small)
        const auto width = max.x - min.x;
        const auto length = max.y - min.y;
        const auto height = max.z - min.z;
        if ((!(width > 60.0f) && !(length > 60.0f)) || !(height > 30.0f)) {
#ifdef NOTSA_STATEHASH
            notsa::rr::BootLog57Ent(this, 'B', 1, occ57Idx, center, &centerScrPos, boundingRadius); // BOOTLOG57 (log only)
#endif
            return true;
        }

        // Check the last 2 points (only for large objects)
        failed = !OccludedPt({ min.x, min.y, max.z }, false);                     // Point 5
        if (!OccludedPt({ max.x, min.y, max.z }, failed)) {                       // Point 6
            continue;
        }
#ifdef NOTSA_STATEHASH
        notsa::rr::BootLog57Ent(this, 'L', 1, occ57Idx, center, &centerScrPos, boundingRadius); // BOOTLOG57 (log only)
#endif
        return true;
    }
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog57Ent(this, 'N', 0, -1, center, &centerScrPos, boundingRadius); // BOOTLOG57 (log only)
#endif
    return false;
}

// in header
inline float CEntity::GetBoundRadius() const {
    return GetModelInfo()->GetColModel()->GetBoundingSphere().m_fRadius;
}

// Updates the entity's RenderWare matrix from its CPlaceable transform data
// This synchronizes the game's coordinate system with RenderWare's
// 0x446F90
void CEntity::UpdateRwMatrix() {
#ifdef NOTSA_STATEHASH
    const notsa::rr::Fr188EntScope fr188("CEntity::UpdateRwMatrix", this); // BOOTLOG188 (log only)
#endif
    if (!GetRwObject()) {
        return;
    }

    auto parentMatrix = GetModellingMatrix();
    if (m_matrix) {
        m_matrix->UpdateRwMatrix(parentMatrix);
    } else {
        m_placement.UpdateRwMatrix(parentMatrix);
    }
#ifdef NOTSA_STATEHASH
    if (parentMatrix) { const RwV3d& rp = *RwMatrixGetPos(parentMatrix); notsa::rr::Phy31Scope phy31Rwm{ "e.rwm", this, nullptr, "rwpos", { rp.x, rp.y, rp.z } }; } // BOOTLOG31 (log only, pure reads): the RwFrame matrix just written
#endif
}

// notsa
RwMatrix* CEntity::GetBoneMatrix(RwUInt32 nodeID) const {
    if (const auto h = GetAnimHierarchyFromClump(GetRpClump())) {
        return RpHAnimHierarchyGetNodeMatrix(h, nodeID);
    }
    return nullptr;
}

// notsa
RpAtomic* CEntity::GetRpAtomicOrFirstAtomicOfClump() const noexcept {
    const auto obj = GetRwObject();
    if (!obj) {
        return nullptr;
    }
    switch (const auto type = RwObjectGetType(obj)) {
    case rpATOMIC: return GetRpAtomic();                /* If we're an atomic, use that */
    case rpCLUMP:  return GetFirstAtomic(GetRpClump()); /* Otherwise use the first atomic of the clump */
    default:       NOTSA_UNREACHABLE_RET(nullptr, "Unreachable switch case with value: {}", type);        /* Invalid type */
    }
}

// Traverses the LOD chain to find the last (lowest-detail) LOD entity
// If the entity has no LOD, it returns itself
// NOTSA
CEntity* CEntity::FindLastLOD() noexcept {
    CEntity* it = this;
    for (; it->m_pLod; it = it->m_pLod);
    return it;
}

// A helper to get the CBaseModelInfo pointer for the entity's model index
// NOTSA
CBaseModelInfo* CEntity::GetModelInfo() const {
    return CModelInfo::GetModelInfo(GetModelIndex());
}

// Updates the entity's scan code to the current frame's code
// This is used to prevent processing the same entity multiple times in one frame
// Returns true if the entity's scan code was updated
// NOTSA
bool CEntity::ProcessScan() {
    if (IsScanCodeCurrent()) {
        return false;
    }
    SetCurrentScanCode();
    return true;
}

// A RenderWare callback to set the alpha on all materials of an atomic
// 0x533290
RpAtomic* SetAtomicAlpha(RpAtomic* atomic, void* data) {
    auto geometry = RpAtomicGetGeometry(atomic);
    RpGeometrySetFlags(geometry, RpGeometryGetFlags(geometry) | rpGEOMETRYMODULATEMATERIALCOLOR);
    RpGeometryForAllMaterials(geometry, SetCompAlphaCB, data);
    return atomic;
}

// A RenderWare callback to set the alpha component of a single material's color
// 0x533280
RpMaterial* SetCompAlphaCB(RpMaterial* material, void* data) {
    RpMaterialGetColor(material)->alpha = (RwUInt8)(uintptr)data;
    return material;
}

// Checks if the entity's scan code matches the current global scan code,
// indicating if it has already been processed in the current frame
// NOTSA
bool CEntity::IsScanCodeCurrent() const {
    return GetScanCode() == CWorld::GetCurrentScanCode();
}

// Sets the entity's scan code to the current global scan code
// NOTSA
void CEntity::SetCurrentScanCode() {
    SetScanCode(CWorld::GetCurrentScanCode());
}
