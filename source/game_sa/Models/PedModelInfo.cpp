#include "StdInc.h"

#include "PedModelInfo.h"
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#endif

void CPedModelInfo::InjectHooks() {
    RH_ScopedVirtualClass(CPedModelInfo, 0x85BDC0, 17);
    RH_ScopedCategory("Models");

    RH_ScopedVMTInstall(GetModelType, 0x4C57C0);
    RH_ScopedVMTInstall(DeleteRwObject, 0x4C6C50);
    RH_ScopedVMTInstall(SetClump, 0x4C7340);
    RH_ScopedInstall(AddXtraAtomics, 0x4C6D40);
    RH_ScopedInstall(SetFaceTexture, 0x4C6D50);
    RH_ScopedInstall(CreateHitColModelSkinned, 0x4C6D90);
    RH_ScopedInstall(AnimatePedColModelSkinned, 0x4C6F70);
    RH_ScopedInstall(AnimatePedColModelSkinnedWorld, 0x4C7170);
    RH_ScopedInstall(IncrementVoice, 0x4C7300);
}

// 0x4C57C0
ModelInfoType CPedModelInfo::GetModelType() {
    return ModelInfoType::MODEL_INFO_PED;
}

// 0x4C6C50
void CPedModelInfo::DeleteRwObject() {
    CClumpModelInfo::DeleteRwObject();
    delete m_pHitColModel;
    m_pHitColModel = nullptr;
}

// 0x4C7340
void CPedModelInfo::SetClump(RpClump* clump) {
    CClumpModelInfo::SetClump(clump);
    CClumpModelInfo::SetFrameIds(CPedModelInfo::m_pPedIds);

    if (!m_pHitColModel)
        CPedModelInfo::CreateHitColModelSkinned(clump);

    RpClumpForAllAtomics(GetRpClump(), CClumpModelInfo::SetAtomicRendererCB, (void*)CVisibilityPlugins::RenderPedCB);
    GetAnimHierarchyFromClump(GetRpClump()); // Unused? Or indirectly passes through EAX somehow?
}

// 0x4C6D40
void CPedModelInfo::AddXtraAtomics(RpClump* clump) {
    // NOP
}

// 0x4C6D50
void CPedModelInfo::SetFaceTexture(RwTexture* texture) {
    // NOP
}

// 0x4C6D90
void CPedModelInfo::CreateHitColModelSkinned(RpClump* clump) {
    auto hierarchy = GetAnimHierarchyFromSkinClump(clump);
    auto cm = new CColModel();
    cm->AllocateData(NUM_PED_COL_NODE_INFOS, 0, 0, 0, 0, false);
    RwMatrixInvert(CGame::m_pWorkingMatrix1, RwFrameGetMatrix(RpClumpGetFrame(clump)));
    for (auto i = 0; i < NUM_PED_COL_NODE_INFOS; ++i) {
        auto& sphere = cm->m_pColData->m_pSpheres[i];
        auto& nodeInfo = m_pColNodeInfos[i];
        memcpy(CGame::m_pWorkingMatrix2, CGame::m_pWorkingMatrix1, sizeof(RwMatrix));

#ifdef NOTSA_PORTABLE
        // MAC-FPTRAP: the hierarchy's matrix array has not been animated yet when the clump is loaded (uninitialised heap memory: sNaN / inf bit patterns, FE_INVALID in
        // rwx::Transform under FP traps; reVC 97008905 has the same fix). AnimatePedColModelSkinned(World) recomputes every centre before the model is used, so start from the
        // bone-local centre instead of garbage.
        (void)hierarchy;
        sphere.m_vecCenter = nodeInfo.m_vecCenter;
#else
        CVector vecCenter = nodeInfo.m_vecCenter;
        auto animId = RpHAnimIDGetIndex(hierarchy, nodeInfo.m_nBoneID);
        auto pAnimMat = &RpHAnimHierarchyGetMatrixArray(hierarchy)[animId];
        RwMatrixTransform(CGame::m_pWorkingMatrix2, pAnimMat, RwOpCombineType::rwCOMBINEPRECONCAT);
        RwV3dTransformPoints(&vecCenter, &vecCenter, 1, CGame::m_pWorkingMatrix2);

        sphere.m_vecCenter = vecCenter;
#endif
        sphere.m_fRadius = nodeInfo.m_fRadius;
        sphere.m_Surface.m_nMaterial = eSurfaceType::SURFACE_PED;
        sphere.m_Surface.m_nPiece = nodeInfo.m_nFlags;
    }

    cm->m_boundSphere.Set(1.5F, CVector(0.0F, 0.0F, 0.0F));
    cm->m_boundBox.Set(CVector(-0.5F, -0.5F, -1.2F), CVector(0.5F, 0.5F, 1.2F));
    cm->m_nColSlot = 0;

    m_pHitColModel = cm;
}

// 0x4C6F70
CColModel* CPedModelInfo::AnimatePedColModelSkinned(RpClump* clump) {
    if (!m_pHitColModel) {
        CreateHitColModelSkinned(clump);
        return m_pHitColModel;
    }

    auto hierarchy = GetAnimHierarchyFromSkinClump(clump);
    RwMatrixInvert(CGame::m_pWorkingMatrix1, RwFrameGetMatrix(RpClumpGetFrame(clump)));
    for (int32 i = 0; i < NUM_PED_COL_NODE_INFOS; ++i) {
        auto& sphere = m_pHitColModel->m_pColData->m_pSpheres[i];
        auto& nodeInfo = m_pColNodeInfos[i];
        memcpy(CGame::m_pWorkingMatrix2, CGame::m_pWorkingMatrix1, sizeof(RwMatrix));

        CVector vecCenter = nodeInfo.m_vecCenter;
        auto animId = RpHAnimIDGetIndex(hierarchy, nodeInfo.m_nBoneID);
        auto pAnimMat = &RpHAnimHierarchyGetMatrixArray(hierarchy)[animId];
        RwMatrixTransform(CGame::m_pWorkingMatrix2, pAnimMat, RwOpCombineType::rwCOMBINEPRECONCAT);
        RwV3dTransformPoints(&vecCenter, &vecCenter, 1, CGame::m_pWorkingMatrix2);

        sphere.m_vecCenter = vecCenter;
    }

    memcpy(CGame::m_pWorkingMatrix2, CGame::m_pWorkingMatrix1, sizeof(RwMatrix));
    auto animId = RpHAnimIDGetIndex(hierarchy, eBoneTag::BONE_SPINE1);
    auto pAnimMat = &RpHAnimHierarchyGetMatrixArray(hierarchy)[animId];
    RwMatrixTransform(CGame::m_pWorkingMatrix2, pAnimMat, RwOpCombineType::rwCOMBINEPRECONCAT);
    auto vecSpine = CVector(0.0F, 0.0F, 0.0F);
    RwV3dTransformPoints(&vecSpine, &vecSpine, 1, CGame::m_pWorkingMatrix2);
    m_pHitColModel->m_boundSphere.Set(1.5F, vecSpine);
    m_pHitColModel->m_boundBox.Set(
        { vecSpine.x - 1.2F, vecSpine.y - 1.2F, vecSpine.z - 1.2F },
        { vecSpine.x + 1.2F, vecSpine.y + 1.2F, vecSpine.z + 1.2F }
    );
#ifdef NOTSA_STATEHASH // BOOTLOG63 (log only, pure reads)
    notsa::rr::BootLog63PedCol(clump, m_pHitColModel, hierarchy);
#endif
#ifdef NOTSA_STATEHASH // BOOTLOG157 (log only, pure reads)
    notsa::rr::BootLogShotAnim("animate", clump, m_pHitColModel, hierarchy, CGame::m_pWorkingMatrix1);
#endif

    return m_pHitColModel;
}

// 0x4C7170
CColModel* CPedModelInfo::AnimatePedColModelSkinnedWorld(RpClump* clump) {
    if (!m_pHitColModel)
        CreateHitColModelSkinned(clump);

    auto hierarchy = GetAnimHierarchyFromSkinClump(clump);
    for (int32 i = 0; i < NUM_PED_COL_NODE_INFOS; ++i) {
        auto& sphere = m_pHitColModel->m_pColData->m_pSpheres[i];
        auto& nodeInfo = m_pColNodeInfos[i];

        CVector vecCenter = nodeInfo.m_vecCenter;
        auto animId = RpHAnimIDGetIndex(hierarchy, nodeInfo.m_nBoneID);
        auto pAnimMat = &RpHAnimHierarchyGetMatrixArray(hierarchy)[animId];
        RwV3dTransformPoints(&vecCenter, &vecCenter, 1, pAnimMat);

        sphere.m_vecCenter = vecCenter;
    }

    auto animId = RpHAnimIDGetIndex(hierarchy, eBoneTag::BONE_SPINE1);
    auto pAnimMat = &RpHAnimHierarchyGetMatrixArray(hierarchy)[animId];
    auto vecSpine = CVector(0.0F, 0.0F, 0.0F);
    RwV3dTransformPoints(&vecSpine, &vecSpine, 1, pAnimMat);
    m_pHitColModel->m_boundSphere.Set(1.5F, vecSpine);
    m_pHitColModel->m_boundBox.Set(
        { vecSpine.x - 1.2F, vecSpine.y - 1.2F, vecSpine.z - 1.2F },
        { vecSpine.x + 1.2F, vecSpine.y + 1.2F, vecSpine.z + 1.2F }
    );
#ifdef NOTSA_STATEHASH // BOOTLOG157 (log only, pure reads)
    notsa::rr::BootLogShotAnim("animateWorld", clump, m_pHitColModel, hierarchy, nullptr);
#endif

    return m_pHitColModel;
}

// 0x4C7300
void CPedModelInfo::IncrementVoice() {
    if (m_nVoiceMin < 0 || m_nVoiceMax < 0) {
        m_nVoiceId = -1;
    } else {
        ++m_nVoiceId;
        if (m_nVoiceId > m_nVoiceMax || m_nVoiceId < m_nVoiceMin) {
            m_nVoiceId = m_nVoiceMin;
        }
    }
}

// NOTSA_VERIFY_GLOBALS (detached build): m_pPedIds is a table of literals now - compare names, hierarchy ids and flags with the data image (slice D2)
#include <standalone/GlobalsVerifyTables.h>
#ifdef NOTSA_TABLE_CHECKS
static const ::notsa::globals::TableCheck s_PedIdsCheck{ "CPedModelInfo::m_pPedIds", __FILE__, __LINE__, +[](char* why, size_t n) -> bool {
    for (uint32 i = 0; i < CPedModelInfo::NUM_PED_NAME_ID_ASSOC; i++) {
        const auto& ours = CPedModelInfo::m_pPedIds[i];
        const auto& img  = ::notsa::globals::Image<RwObjectNameIdAssocation>(0x8A6268 + 12 * i);
        if (!::notsa::globals::SameCStr(ours.m_pName, img.m_pName) || ours.m_dwHierarchyId != img.m_dwHierarchyId || ours.m_dwFlags != img.m_dwFlags) {
            snprintf(why, n, "row %u: ours {%s, %u, 0x%X} image {%s, %u, 0x%X}", i, ours.m_pName ? ours.m_pName : "(null)", ours.m_dwHierarchyId, ours.m_dwFlags,
                     ::notsa::globals::ImageStr(img.m_pName), img.m_dwHierarchyId, img.m_dwFlags);
            return false;
        }
    }
    return true;
} };
#endif
