#include "StdInc.h"

#include "RpAnimBlend.h"
#include "portable/sh27log.h"
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#endif

static NOTSA_GLOBAL(ClumpOffset, 0xB5F878, (uint32), {});

CAnimBlendClumpData*& RpAnimBlendClumpGetData(RpClump* clump) {
    return *RWPLUGINOFFSET(CAnimBlendClumpData*, clump, ClumpOffset);
}

// 0x4D5F40
void* ClumpAnimConstruct(void* object, RwInt32 offsetInObject, RwInt32 sizeInObject) {
    UNUSED(sizeInObject);

    // 0x4D5F48: the exe clears the plugin slot at the offset RW passes in (not through the ClumpOffset global)
    *reinterpret_cast<CAnimBlendClumpData**>(static_cast<uint8*>(object) + offsetInObject) = nullptr;

    return object;
}

// 0x4D6110
void* ClumpAnimDestruct(void* object, RwInt32 offsetInObject, RwInt32 sizeInObject) {
    UNUSED(offsetInObject);
    UNUSED(sizeInObject);

    const auto clump = static_cast<RpClump*>(object);

    if (auto& bd = RpAnimBlendClumpGetData(clump)) {
        RpAnimBlendClumpRemoveAllAssociations(clump);
        delete std::exchange(bd, nullptr);
    }

    return object;
}

// 0x4D5F90
void* ClumpAnimCopy(void* dstObject, const void* srcObject, RwInt32 offsetInObject, RwInt32 sizeInObject) {
    UNUSED(dstObject);
    UNUSED(srcObject);
    UNUSED(offsetInObject);
    UNUSED(sizeInObject);

    return nullptr;
}

// 0x4D5FA0
void RtAnimBlendKeyFrameApply(void* voidMat, void* voidFrame) { // Semantically same as the original `RpHAnimBlendKeyFrameApply`
    const auto mat   = static_cast<RwMatrix*>(voidMat);
    const auto frame = static_cast<RpHAnimBlendInterpFrame*>(voidFrame);

    RtQuatUnitConvertToMatrix(&frame->q, mat);
    RwV3dAssign(RwMatrixGetPos(mat), &frame->t);
}

// 0x4D60C0
void RpAnimBlendKeyFrameInterpolate(void* voidOut, void* voidIn1, void* voidIn2, float time, void* customData) {
    UNUSED(voidIn1);
    UNUSED(voidIn2);
    UNUSED(time);
    UNUSED(customData);

    const auto out = static_cast<RpHAnimBlendInterpFrame*>(voidOut);
    *out = {};
}

// 0x4D6150
bool RpAnimBlendPluginAttach() {
    ClumpOffset = RpClumpRegisterPlugin(
        sizeof(CAnimBlendClumpData*),
        rwID_RPANIMBLENDPLUGIN,
        &ClumpAnimConstruct,
        &ClumpAnimDestruct,
        &ClumpAnimCopy
    );

    if (ClumpOffset == -1) {
        return false;
    }

    RtAnimInterpolatorInfo rtInfo{
        .typeID                  = rwID_RPANIMBLENDPLUGIN,

        .interpKeyFrameSize      = sizeof(RpHAnimBlendInterpFrame),
        .animKeyFrameSize        = sizeof(RpHAnimKeyFrame),

        .keyFrameApplyCB         = RtAnimBlendKeyFrameApply,
        .keyFrameBlendCB         = RpHAnimKeyFrameBlend,
        .keyFrameInterpolateCB   = RpAnimBlendKeyFrameInterpolate,
        .keyFrameAddCB           = RpHAnimKeyFrameAdd,
        .keyFrameMulRecipCB      = RpHAnimKeyFrameMulRecip,
        .keyFrameStreamReadCB    = RpHAnimKeyFrameStreamRead,
        .keyFrameStreamWriteCB   = RpHAnimKeyFrameStreamWrite,
        .keyFrameStreamGetSizeCB = RpHAnimKeyFrameStreamGetSize,

        .customDataSize          = 0
    };
    RtAnimRegisterInterpolationScheme(&rtInfo);

    return true;
}

// 0x4D5F50
void RpAnimBlendAllocateData(RpClump* clump) {
    RpAnimBlendClumpGetData(clump) = new CAnimBlendClumpData;
}

// 0x4D6510
void RpAnimBlendClumpInitSkinned(RpClump* clump) { // Can't hook, `clump` passed in eax
    const auto bd = RpAnimBlendClumpGetData(clump);

    constexpr size_t MAX_NUM_BONES = 64;

    const auto skinGeo  = RpAtomicGetGeometry(GetFirstAtomic(clump));
    const auto skin     = RpSkinGeometryGetSkin(skinGeo);
    const auto nBones   = RpSkinGetNumBones(skin);
    const auto rpHAHier = GetAnimHierarchyFromSkinClump(clump);

    bd->SetNumberOfBones(nBones);

    // Get bone positions
    CVector bonePositions[MAX_NUM_BONES];
    { // 0x735360 (SkinGetBonePositionsToTable)
        assert(MAX_NUM_BONES >= nBones);

        bonePositions[0] = CVector{0.f, 0.f, 0.f}; // root bone

        uint32  nodeStk[MAX_NUM_BONES]{};
        uint32* nodeStkPtr{nodeStk};
        uint32  currNodeIdx{};

        for (uint32 i = 1; i < nBones; i++) { // Intentionally starting at 1
            // Calculate inverse matrix of this bone
            RwMatrix invBoneMat;
            RwMatrixInvert(&invBoneMat, &RpSkinGetSkinToBoneMatrices(skin)[i]); // Originally they did a copy here, not sure why

            // Calculate position of this bone
            RwV3dTransformPoint(
                &bonePositions[i],
                RwMatrixGetPos(&invBoneMat),
                &RpSkinGetSkinToBoneMatrices(skin)[currNodeIdx]
            );

            // Handle node stack now
            const auto nodeFlags = RwCompatHAnimNodeInfo(rpHAHier)[i].flags;
            if (nodeFlags & rpHANIMPUSHPARENTMATRIX) {
                *++nodeStkPtr = currNodeIdx;
            }
            currNodeIdx = nodeFlags & rpHANIMPOPPARENTMATRIX
                ? *nodeStkPtr--
                : i;
        }
    }

    // Now, fill in the frame blend data from the positions we've just calculated
    for (size_t i = 0; i < nBones; i++) {
        const auto fd = &bd->m_FrameDatas[i]; // Frame blend data
            
        fd->KeyFrame = (RpHAnimBlendInterpFrame*)rtANIMGETINTERPFRAME(RwCompatHAnimInterpolator(rpHAHier), i);
        fd->BoneTag  = RwCompatHAnimNodeInfo(rpHAHier)[i].nodeID;
        fd->BonePos  = bonePositions[i];
    }

    // Initialize all frames now
    bd->ForAllFramesF([](AnimBlendFrameData* fd) { // 0x4D6500 (FrameInitCBskin)
        fd->Flags = 0;
    });
}

RwFrame* SetFrameDataFrameCB(RwFrame* f, void* data) {
    const auto fd = static_cast<AnimBlendFrameData**>(data);
    (*fd)->Frame = f;
    (*fd)++;
    RwFrameForAllChildren(f, SetFrameDataFrameCB, fd);
    return f;
}

// 0x
void RpAnimBlendClumpInitNonSkinned(RpClump* clump) {
    const auto bd = RpAnimBlendClumpGetData(clump);

    // Number of bones is the count number of child frames (excluding root)
    bd->SetNumberOfBones(RwFrameCount(RpClumpGetFrame(clump)) - 1); // They didn't use RwFrameCount, but I will

    // Assign frames to our frame data recursively
    auto fd = bd->m_FrameDatas;
    RwFrameForAllChildren(RpClumpGetFrame(clump), SetFrameDataFrameCB, &fd);
    
    // Initialize all frames now (Could've done this in the above step too, oh well)
    bd->ForAllFramesF([](AnimBlendFrameData* fd) { // 0x4D6640 (FrameInitCBnonskin)
        fd->Flags    = 0;
        fd->FramePos = *RwMatrixGetPos(RwFrameGetMatrix(fd->Frame));
        fd->BoneTag  = BONE_UNKNOWN;
    });
}

// 0x4D6720
void RpAnimBlendClumpInit(RpClump* clump) {
    RpAnimBlendAllocateData(clump); // Moved this common piece out of the 2 functions
    if (IsClumpSkinned(clump)) {
        RpAnimBlendClumpInitSkinned(clump);
    } else {
        RpAnimBlendClumpInitNonSkinned(clump);
    }
    RpAnimBlendClumpGetData(clump)->GetRootFrameData().HasVelocity = true;
}

// 0x4D6790
CAnimBlendAssociation* RpAnimBlendClumpAddAssociation(RpClump* clump, CAnimBlendAssociation* association, uint32 playFlags, float startTime, float blendAmount) {
    // exe 0x4D6790 implements it (no callers): prepend to the clump's list, start, OR the flags in, set the blend amount
    RpAnimBlendClumpGetData(clump)->m_AnimList.Prepend(&association->m_Link);
    association->Start(startTime);
    association->m_Flags |= (uint16)playFlags;
    association->m_BlendAmount = blendAmount;
    return association;
}

//! @notsa
CAnimBlendLink& RpAnimBlendClumpGetAssociations(RpClump* clump) {
    const auto bd = RpAnimBlendClumpGetData(clump);

    return bd->m_AnimList;
}

// 0x4D58A0
eBoneTag32 ConvertPedNode2BoneTag(ePedNode pedNode) {
    switch (pedNode) {
    case PED_NODE_UPPER_TORSO:     return BONE_SPINE1;
    case PED_NODE_HEAD:            return BONE_HEAD;
    case PED_NODE_LEFT_ARM:        return BONE_L_UPPER_ARM;
    case PED_NODE_RIGHT_ARM:       return BONE_R_UPPER_ARM;
    case PED_NODE_LEFT_HAND:       return BONE_L_HAND;
    case PED_NODE_RIGHT_HAND:      return BONE_R_HAND;
    case PED_NODE_LEFT_LEG:        return BONE_L_THIGH;
    case PED_NODE_RIGHT_LEG:       return BONE_R_THIGH;
    case PED_NODE_LEFT_FOOT:       return BONE_L_FOOT;
    case PED_NODE_RIGHT_FOOT:      return BONE_R_FOOT;
    case PED_NODE_RIGHT_LOWER_LEG: return BONE_R_CALF;
    case PED_NODE_LEFT_LOWER_LEG:  return BONE_L_CALF;
    case PED_NODE_LEFT_LOWER_ARM:  return BONE_L_FORE_ARM;
    case PED_NODE_RIGHT_LOWER_ARM: return BONE_R_FORE_ARM;
    case PED_NODE_LEFT_CLAVICLE:   return BONE_L_CLAVICLE;
    case PED_NODE_RIGHT_CLAVICLE:  return BONE_R_CLAVICLE;
    case PED_NODE_NECK:            return BONE_NECK;
    case PED_NODE_JAW:             return BONE_JAW;
    default:                       return BONE_UNKNOWN;
    }
}

// 0x4D56F0
const char* ConvertBoneTag2BoneName(eBoneTag32 boneTag) {
    switch (boneTag) {
    case BONE_R_BREAST:    return "R Breast";
    case BONE_L_BREAST:    return "L Breast";
    case BONE_BELLY:       return "Belly";
    case BONE_ROOT:        return "Root";
    case BONE_PELVIS:      return "Pelvis";
    case BONE_SPINE:       return "Spine";
    case BONE_SPINE1:      return "Spine1";
    case BONE_NECK:        return "Neck";
    case BONE_HEAD:        return "Head";
    case BONE_L_BROW:      return "L Brow";
    case BONE_R_BROW:      return "R Brow";
    case BONE_JAW:         return "Jaw";
    case BONE_R_CLAVICLE:  return "Bip01 R Clavicle";
    case BONE_R_UPPER_ARM: return "R UpperArm";
    case BONE_R_FORE_ARM:  return "R Forearm";
    case BONE_R_HAND:      return "R Hand";
    case BONE_R_FINGER:    return "R Fingers";
    case BONE_R_FINGER_01: return "R Finger01";
    case BONE_L_CLAVICLE:  return "Bip01 L Clavicle";
    case BONE_L_UPPER_ARM: return "L UpperArm";
    case BONE_L_FORE_ARM:  return "L Forearm";
    case BONE_L_HAND:      return "L Hand";
    case BONE_L_FINGER:    return "L Fingers";
    case BONE_L_FINGER_01: return "L Finger01";
    case BONE_L_THIGH:     return "L Thigh";
    case BONE_L_CALF:      return "L Calf";
    case BONE_L_FOOT:      return "L Foot";
    case BONE_L_TOE_0:     return "L Toe";
    case BONE_R_THIGH:     return "R Thigh";
    case BONE_R_CALF:      return "R Calf";
    case BONE_R_FOOT:      return "R Foot";
    case BONE_R_TOE_0:     return "R Toe";
    default:               return nullptr;
    }
}

// 0x4D6BE0
CAnimBlendAssociation* RpAnimBlendClumpExtractAssociations(RpClump* clump) {
    const auto bd = RpAnimBlendClumpGetData(clump);

    const auto head = std::exchange(bd->m_AnimList.next, nullptr);
    if (head) {
        head->prev = nullptr; // 0x4D6BF5: the extracted list no longer points back at the clump's list head
    }
    return CAnimBlendAssociation::FromLink(head);
}

// 0x4D6C30
void RpAnimBlendClumpGiveAssociations(RpClump* clump, CAnimBlendAssociation* associations) {
    const auto bd = RpAnimBlendClumpGetData(clump);

    // Delete all animations of this clump
    RpAnimBlendClumpRemoveAllAssociations(clump);
    
    // Use new list of associations
    bd->m_AnimList.next = &associations->GetLink();
    associations->GetLink().prev = &bd->m_AnimList;
}

// 0x4D64A0
void RpAnimBlendClumpFillFrameArray(RpClump* clump, AnimBlendFrameData** outFrameData) {
    const auto bd = RpAnimBlendClumpGetData(clump);

    if (IsClumpSkinned(clump)) { // 0x4D6450 (FillFrameArrayIndiciesSkinned)
        const auto ah = GetAnimHierarchyFromClump(clump);
        for (size_t i = PED_NODE_UPPER_TORSO; i < TOTAL_PED_NODES; i++) {
            outFrameData[i] = &bd->m_FrameDatas[RpHAnimIDGetIndex(ah, ConvertPedNode2BoneTag((ePedNode)i))];
        }
    } else {
        bd->ForAllFramesF([&](AnimBlendFrameData* fd) { // 0x4D6430 (FillFrameArrayIndiciesNonSkinned)
            outFrameData[CVisibilityPlugins::GetFrameHierarchyId(fd->Frame)] = fd;
        });
    }
}

// 0x4D6400
AnimBlendFrameData* RpAnimBlendClumpFindBone(RpClump* clump, eBoneTag32 boneTag) {
    const auto bd = RpAnimBlendClumpGetData(clump);

    AnimBlendFrameData* ret{};
    bd->ForAllFramesF([&](AnimBlendFrameData* f) {
        if (f->BoneTag == boneTag) {
            ret = f;
        }
    });
    return ret;
}

// 0x4D62A0
AnimBlendFrameData* RpAnimBlendClumpFindFrame(RpClump* clump, const char* needle) {
    const auto bd = RpAnimBlendClumpGetData(clump);

    const auto          needlesv = notsa::ci_string_view{ needle };
    AnimBlendFrameData* ret{};
    if (IsClumpSkinned(clump)) {
        bd->ForAllFramesF([&](AnimBlendFrameData* f) { // 0x4D6240
            const auto boneName = ConvertBoneTag2BoneName((eBoneTag)f->BoneTag);
            if (boneName && needlesv == boneName) {
                ret = f;
            }
        });
    } else {
        bd->ForAllFramesF([&](AnimBlendFrameData* f) { // 0x4D6240
            if (needlesv == GetFrameNodeName(f->Frame)) {
                ret = f;
            }
        });
    }
    return ret;
}

// 0x4D6370
AnimBlendFrameData* RpAnimBlendClumpFindFrameFromHashKey(RpClump* clump, uint32 boneNameKey) {
    const auto bd = RpAnimBlendClumpGetData(clump);

    AnimBlendFrameData* ret{};
    if (IsClumpSkinned(clump)) {
        bd->ForAllFramesF([&](AnimBlendFrameData* f) { // 0x4D6310
            const auto boneName = ConvertBoneTag2BoneName((eBoneTag)f->BoneTag);
            if (boneName && boneNameKey == CKeyGen::GetUppercaseKey(boneName)) {
                ret = f;
            }
        });
    } else {
        bd->ForAllFramesF([&](AnimBlendFrameData* f) { // 0x4D6340
            if (boneNameKey == CKeyGen::GetUppercaseKey(GetFrameNodeName(f->Frame))) {
                ret = f;
            }
        });
    }
    return ret;
}

// notsa
template<typename Fn>
CAnimBlendAssociation* RpAnimBlendClumpFindAssociationIf_N(RpClump* clump, Fn&& Pred, size_t n) {
    const auto bd = RpAnimBlendClumpGetData(clump);

    for (auto l = bd->m_AnimList.next; l;) {
        const auto a = CAnimBlendAssociation::FromLink(l);
        if (Pred(*a)) {
            if (n-- == 0) {
                return a;
            }
        }
        l = a->GetLink().next;
    }
    return nullptr;   
}

// 0x4D68E0
CAnimBlendAssociation* RpAnimBlendClumpGetAssociation(RpClump* clump, bool, CAnimBlendHierarchy* h) {
    return RpAnimBlendClumpFindAssociationIf_N(clump, [h](const CAnimBlendAssociation& a) {
        return a.GetHier() == h;
    }, 0);
}

// 0x4D6870
CAnimBlendAssociation* RpAnimBlendClumpGetAssociation(RpClump* clump, const char* name) {
    return RpAnimBlendClumpFindAssociationIf_N(clump, [nameKey = CKeyGen::GetUppercaseKey(name)](const CAnimBlendAssociation& a){
        return a.GetHashKey() == nameKey;
    }, 0);
}

// AnimationId animId
// 0x4D68B0
CAnimBlendAssociation* RpAnimBlendClumpGetAssociation(RpClump* clump, uint32 animId) {
    return RpAnimBlendClumpFindAssociationIf_N(clump, [animId](const CAnimBlendAssociation& a){
        return a.GetAnimId() == animId;
    }, 0);
}

// 0x4D15E0
CAnimBlendAssociation* RpAnimBlendClumpGetFirstAssociation(RpClump* clump) {
    const auto bd = RpAnimBlendClumpGetData(clump);

    return RpAnimBlendClumpIsInitialized(clump) && bd->m_AnimList.next
        ? CAnimBlendAssociation::FromLink(bd->m_AnimList.next)
        : nullptr;
}

// 0x4D6A70
CAnimBlendAssociation* RpAnimBlendClumpGetFirstAssociation(RpClump* clump, uint32 flags) {
    return RpAnimBlendClumpFindAssociationIf_N(clump, [flags](const CAnimBlendAssociation& a) {
        return a.m_Flags & flags;
    }, 0);
}

// 0x4D6910
CAnimBlendAssociation* RpAnimBlendClumpGetMainAssociation(RpClump* clump, CAnimBlendAssociation** pp2ndAnim, float* pBlendVal2nd) {
    const auto bd = RpAnimBlendClumpGetData(clump);

    CAnimBlendAssociation *aA{}, *aB{};
    float                  bA{}, bB{};
    RpAnimBlendClumpForEachAssociation(clump, [&](CAnimBlendAssociation* a) {
        if (a->IsPartial()) {
            return;
        }
        const auto blend = a->GetBlendAmount();
        if (blend > bA) { // Found a new main?
            aB = std::exchange(aA, a);
            bB = std::exchange(bA, blend);
        } else if (blend > bB) { // Found a new secondary?
            aB = a;
            bB = blend;
        }
    });

    if (pp2ndAnim) {
        *pp2ndAnim = aB;
    }
    if (pBlendVal2nd) {
        *pBlendVal2nd = bB;
    }

    return aA;

    /*
    * Code works, but i think it I overcomplicated it....
    // Array sorted descending by blend amount
    struct {
        CAnimBlendAssociation* anim{};
        float                  blendAmnt{};
    } sorted[2];

    // Fill array
    for (auto l = bd->m_AnimList.next; l;) {
        const auto a = CAnimBlendAssociation::FromLink(l);
        if (!a->IsPartial()) {
            const auto it = rng::upper_bound(
                sorted,
                a->GetBlendAmount(),
                [](float l, float r) { return l > r; }, // Descending
                [](auto& v) { return v.blendAmnt; }     // By blend amount
            );
            if (it != std::end(sorted)) {
                std::shift_right(it, std::end(sorted), 1); // Make space for insert
                *it = { a, a->GetBlendAmount() };
            }
        }
        l = a->GetLink().next;
    }

    if (pp2ndAnim) {
        *pp2ndAnim = sorted[1].anim;
    }
    if (pBlendVal2nd) {
        *pBlendVal2nd = sorted[1].blendAmnt;
    }

    return sorted[0].anim;
    */
}

// 0x4D6A30
CAnimBlendAssociation* RpAnimBlendClumpGetMainAssociation_N(RpClump* clump, uint32 n) {
    // NOTE: the exe's 0x4D6A30 selects the n-th association WITH the partial flag (0x4D6A50 `shr dl,4 / test dl,1 / je next`), despite the plugin-sdk name; no exe code calls it
    return RpAnimBlendClumpFindAssociationIf_N(clump, [](const CAnimBlendAssociation& a){
        return a.IsPartial();
    }, n);
}

// 0x4D69A0
CAnimBlendAssociation* RpAnimBlendClumpGetMainPartialAssociation(RpClump* clump) {
    const auto bd = RpAnimBlendClumpGetData(clump);

    CAnimBlendAssociation *mA{};
    float                  mB{};
    RpAnimBlendClumpForEachAssociation(clump, [&](CAnimBlendAssociation* a) {
        if (!a->IsPartial()) {
            return;
        }
        if (a->GetBlendAmount() > mB) {
            mA = a;
            mB = a->GetBlendAmount();
        }
    });
    return mA;
}

// 0x4D69F0
CAnimBlendAssociation* RpAnimBlendClumpGetMainPartialAssociation_N(RpClump* clump, int32 n) {
    // NOTE: the exe's 0x4D69F0 selects the n-th association WITHOUT the partial flag (0x4D6A10 `shr dl,4 / test dl,1 / jne next`), despite the plugin-sdk name; no exe code calls it
    return RpAnimBlendClumpFindAssociationIf_N(clump, [](const CAnimBlendAssociation& a){
        return !a.IsPartial();
    }, n);
}

// notsa
template<typename Fn>
uint32 RpAnimBlendClumpCountAssociationsIf(RpClump* clump, Fn&& Pred) {
    return rng::count_if(RpAnimBlendClumpGetAssociations(clump), Pred);
}

// 0x4D6B60
uint32 RpAnimBlendClumpGetNumAssociations(RpClump* clump) {
    return RpAnimBlendClumpCountAssociationsIf(clump, [](const CAnimBlendAssociation& a){
        return true; // Count all
    });
}

// 0x4D6BB0
uint32 RpAnimBlendClumpGetNumNonPartialAssociations(RpClump* clump) {
    return RpAnimBlendClumpCountAssociationsIf(clump, [](const CAnimBlendAssociation& a){
        return !a.IsPartial();
    });
}

// 0x4D6B80
uint32 RpAnimBlendClumpGetNumPartialAssociations(RpClump* clump) {
    return RpAnimBlendClumpCountAssociationsIf(clump, [](const CAnimBlendAssociation& a){
        return a.IsPartial();
    });
}

// 0x4D6760
bool RpAnimBlendClumpIsInitialized(RpClump* clump) {
    const auto bd = RpAnimBlendClumpGetData(clump);

    return bd && bd->m_NumFrameData;
}

// 0x4D6B00
void RpAnimBlendClumpPauseAllAnimations(RpClump* clump) {
    for (auto& a : RpAnimBlendClumpGetAssociations(clump)) {
        a.SetFlag(ANIMATION_IS_PLAYING, false);
    }
}

// 0x4D6B30
void RpAnimBlendClumpUnPauseAllAnimations(RpClump* clump) {
    for (auto& a : RpAnimBlendClumpGetAssociations(clump)) {
        a.SetFlag(ANIMATION_IS_PLAYING, true);
    }
}


// 0x4D6C00
void RpAnimBlendClumpRemoveAllAssociations(RpClump* clump) {
    RpAnimBlendClumpForEachAssociation(clump, [](CAnimBlendAssociation* a) { // Musn't use a for loop here, because it doesn't pre-cache `next`
        delete a;
    });
}

// 0x4D6820
void RpAnimBlendClumpRemoveAssociations(RpClump* clump, uint32 flags) {
    RpAnimBlendClumpForEachAssociation(clump, [=](CAnimBlendAssociation* a) { // Musn't use a for loop here, because it doesn't pre-cache `next`
        if (!flags || (a->m_Flags & flags)) {
            delete a;
        }
    });
}

// 0x4D67E0
void RpAnimBlendClumpSetBlendDeltas(RpClump* clump, uint32 flags, float delta) {
    RpAnimBlendClumpForEachAssociation(clump, [=](CAnimBlendAssociation* a) {
        if (!flags || (a->m_Flags & flags)) {
            a->SetBlendDelta(delta);
        }
    });
}

struct AnimBlendUpdateData { // OG name
    bool32          IncludePartial{};      //!< Has non-moving anim (Eg.: Anim with MOVEMENT flag NOT set)
    CAnimBlendNode* BlendNodeArrays[12]{}; //!< Null terminated array of arrays.
                                           //!< Each entry is incremented on each call of the appropriate `FrameUpdateCallBack`
                                           //!< So that on every call they point to the blend node of the given frame
                                           //!< (This works because the sequences are sorted the same way as the frames apprear in the clump)
};

static NOTSA_GLOBAL(gpAnimBlendClump, 0xB4EA0C, (CAnimBlendClumpData*), {});

float CalculateTotalBlendOfPartial(AnimBlendUpdateData* c, AnimBlendFrameData* fd, bool checkDontAddToBlend) {
    float sum{};
    if (c->IncludePartial) {
        for (auto it = c->BlendNodeArrays; *it; it++) {
            const auto node = *it;
            if (!node->IsValid()) {
                continue;
            }

            const auto assoc = node->GetAnimAssoc();
            if (assoc->HasFlag(ANIMATION_IS_PARTIAL) && (!checkDontAddToBlend || !assoc->HasFlag(ANIMATION_DONT_ADD_TO_PARTIAL_BLEND))) {
                sum += assoc->GetBlendAmount();
            }
        }
    }
    return sum;
}

// The exe has 10 near-identical (copy-pasted) per-frame update callbacks, here they are one template, `FrameUpdateCallBackT`:
//
// | Address  | Original name                                             | Compressed | Skinned | Velocity | 3D velocity | Calling convention                    |
// |----------|-----------------------------------------------------------|------------|---------|----------|-------------|---------------------------------------|
// | 0x4D1680 | FrameUpdateCallBackSkinnedWithVelocityExtraction          | no         | yes     | yes      | no          | usercall: EAX = c, stack = fd (cdecl) |
// | 0x4D1A50 | FrameUpdateCallBackSkinnedWith3dVelocityExtraction        | no         | yes     | yes      | yes         | usercall: EAX = c, stack = fd (cdecl) |
// | 0x4D1DB0 | FrameUpdateCallBackWithVelocityExtractionCompressedSkinned| yes        | yes     | yes      | yes         | usercall: EAX = c, stack = fd (cdecl) |
// | 0x4D2100 | FrameUpdateCallBackNonSkinnedWithVelocityExtraction       | no         | no      | yes      | no          | usercall: EAX = c, stack = fd (cdecl) |
// | 0x4D2450 | FrameUpdateCallBackNonSkinnedWith3dVelocityExtraction     | no         | no      | yes      | yes         | usercall: EAX = c, stack = fd (cdecl) |
// | 0x4D27F0 | FrameUpdateCallBackWithVelocityExtractionCompressedNonSkinned | yes    | no      | yes      | yes         | usercall: EAX = c, stack = fd (cdecl) |
// | 0x4D2B90 | FrameUpdateCallBackSkinned                                | no         | yes     | no       | no          | cdecl (fd, c)                         |
// | 0x4D2E40 | FrameUpdateCallBackCompressedSkinned                      | yes        | yes     | no       | no          | cdecl (fd, c)                         |
// | 0x4D30A0 | FrameUpdateCallBackNonSkinned                             | no         | no      | no       | no          | cdecl (fd, c)                         |
// | 0x4D32D0 | FrameUpdateCallBackCompressedNonSkinned                   | yes        | no      | no       | no          | cdecl (fd, c)                         |
// | 0x4D2E10 | FrameUpdateCallBackOffscreen                              | (calls 0x4D1680 if the frame has velocity)   |                                       |
//
// The 6 velocity extraction functions (0x4D1680..0x4D27F0) are usercall (`c` in EAX), so they can't be hooked.
// Nothing outside of `RpAnimBlendClumpUpdateAnimations` (0x4D34F0, hooked) ever calls any of them, and it passes OUR functions
// (`FrameUpdateCallBackW<>`/`FrameUpdateCallBackOffscreen`) to `ForAllFrames`, so none of the exe code is run anymore.
// (The 4 cdecl ones (0x4D2B90 etc) are not hooked either: they'd never be called)

/*!
 * @brief x87 `CQuaternion::Normalise` (0x4D1610, ecx = this): The squared length is accumulated in extended precision (x, y, z, w order)
 *        and so is the reciprocal, only the products are rounded to float.
 */
static void NormaliseQuatX87(CQuaternion& q) {
    const x87d sqMag = (((x87d)q.x * q.x + (x87d)q.y * q.y) + (x87d)q.z * q.z) + (x87d)q.w * q.w;
    if (sqMag == 0.0) { // `fcom` + `test ah, 0x44` + `jp`: only taken if unordered => NaN is normalised (like everything else non-zero)
        q.w = 1.f;
    } else {
        const x87d invLen = (x87d)1.0 / std::sqrt(sqMag);
        q.x = (float)(q.x * invLen);
        q.y = (float)(q.y * invLen);
        q.z = (float)(q.z * invLen);
        q.w = (float)(q.w * invLen);
    }
}

/*!
 * @brief Dot product of 2 quaternions, in the order the exe does it (w, z, y, x), without rounding the intermediates to float.
 */
static double DotQuatX87(const CQuaternion& a, const CQuaternion& b) {
    return (((x87d)a.w * b.w + (x87d)a.z * b.z) + (x87d)a.y * b.y) + (x87d)a.x * b.x;
}

template<bool IsCompressed, bool IsSkinned, bool ExtractVelocity, bool Extract3DVelocity>
struct NeedsRemoveQuatFlips : std::false_type {};
template<>
struct NeedsRemoveQuatFlips<true, true, false, false> : std::true_type {}; // 0x4D2E40 FrameUpdateCallBackCompressedSkinned
template<>
struct NeedsRemoveQuatFlips<false, true, false, false> : std::true_type {}; // 0x4D2B90 FrameUpdateCallBackSkinned
template<>
struct NeedsRemoveQuatFlips<false, true, true, false> : std::true_type {}; // 0x4D1680 FrameUpdateCallBackSkinnedWithVelocityExtraction
// NOTE: The non-skinned ones (even 0x4D2100) and the 3D ones just add the quaternions

/*!
 * @brief Copy-paste eliminated per-tick frame update
 * @tparam IsCompressed If the anim data is compressed
 * @tparam IsSkinned If the frame is skinned or not
 * @tparam ExtractVelocity Whenever to use the translation to update the ped's position
 * @tparam Extract3DVelocity Whenever to use Z translation too for updating the ped's position
 * @param fd Frame Data
 * @param c Context
 *
 * Every deviation between the original variants is reproduced (see the table above), the gaps in the original are marked with `BUG:`
*/
template<bool IsCompressed, bool IsSkinned, bool ExtractVelocity, bool Extract3DVelocity>
void FrameUpdateCallBackT(AnimBlendFrameData* fd, AnimBlendUpdateData* c) {
    static_assert(ExtractVelocity || !Extract3DVelocity);
    static_assert(!(IsCompressed && ExtractVelocity && !Extract3DVelocity)); // The exe has no 2D compressed velocity variants (They are always 3D)

    // Only the (non compressed) skinned velocity variants (0x4D1680, 0x4D1A50) skip `ANIMATION_DONT_ADD_TO_PARTIAL_BLEND` anims
    constexpr bool CheckDontAddToPartial = IsSkinned && !IsCompressed && ExtractVelocity;

    // Only the 2D velocity variants (0x4D1680, 0x4D2100) check `ANIMATION_IGNORE_ROOT_TRANSLATION` and `ANIMATION_CAN_EXTRACT_X_VELOCITY`
    // BUG: The 3D variants ignore both of the flags (Fixed under `IsFixBugs`)
    const bool CheckIgnoreRootTranslation = ExtractVelocity && (!Extract3DVelocity || notsa::IsFixBugs());
    const bool CheckExtractXVelocity      = ExtractVelocity && (!Extract3DVelocity || notsa::IsFixBugs());

    const float partialScale = 1.f - CalculateTotalBlendOfPartial(c, fd, CheckDontAddToPartial);
#ifdef NOTSA_STATEHASH
    const bool cj155 = ExtractVelocity && notsa::rr::BootLogCjvelAnimOn(gpAnimBlendClump->m_PedPosition); // BOOTLOG155 (log only): the player ped's root frame
    if (cj155) notsa::rr::BootLogCjvelNamed("root.begin", (int)fd->BoneTag, { {"partialScale", partialScale}, {"skinned", IsSkinned ? 1.f : 0.f}, {"compressed", IsCompressed ? 1.f : 0.f}, {"is3D", Extract3DVelocity ? 1.f : 0.f} });
#endif

    const auto GetVelocityFromTranslation = [&](CAnimBlendNode* node, const CVector& t) {
        return CVector{
            !CheckExtractXVelocity || node->GetAnimAssoc()->HasFlag(ANIMATION_CAN_EXTRACT_X_VELOCITY)
                ? t.x
                : 0.f,
            t.y,
            Extract3DVelocity
                ? t.z
                : 0.f
        };
    };

    // (if `ExtractVelocity`): Extract current velocity
    CVector currV{}; // Current velocity (before update), Z only used if `Extract3DVelocity`
    if constexpr (ExtractVelocity) {
        for (auto it = c->BlendNodeArrays; *it; it++) {
            const auto node = *it;

            if (!node->IsValid() || !node->GetRootKF()->HasTranslation()) {
                continue;
            }

            const auto assoc = node->GetAnimAssoc();
            if (CheckIgnoreRootTranslation && assoc->HasFlag(ANIMATION_IGNORE_ROOT_TRANSLATION)) {
                continue;
            }
            if (!assoc->HasFlag(ANIMATION_CAN_EXTRACT_VELOCITY)) {
                continue;
            }

            CVector t;
            node->I_GetCurrentTranslation<IsCompressed>(t, partialScale); // 0x4CFC50 / 0x4CFE60
            currV += GetVelocityFromTranslation(node, t);
#ifdef NOTSA_STATEHASH
            if (cj155) notsa::rr::BootLogCjvelNamed("root.curr", (int)assoc->m_AnimId, { {"blend", assoc->m_BlendAmount}, {"time", assoc->m_CurrentTime}, {"tx", t.x}, {"ty", t.y}, {"tz", t.z}, {"currVx", currV.x}, {"currVy", currV.y} });
#endif
        }
    }

    CQuaternion nextQ{}; // Rotation after update
    CVector     nextT{}; // Translation after update

    // if `ExtractVelocity`:
    CVector nextV{}, loopedNextV{}; // Velocity after update, Z only used if `Extract3DVelocity`
    bool    hasLoopedVelocity{};
    // else:
    float   nextBlendT{}; // Key-frame blend

#ifdef NOTSA_STATEHASH
    const bool log38 = IsSkinned && notsa::rr::BootLog38On(fd->BoneTag); // BOOTLOG38 (log only)
    const bool log39 = notsa::rr::BootLog39On(fd->BoneTag); // BOOTLOG39 (log only)
    int i38 = 0;
#endif
    for (auto it = c->BlendNodeArrays; *it; ++*it, it++) { // NOTE: Increments NodeArray pointer too!
        const auto node = *it;

        if (!node->IsValid()) {
            continue;
        }

        const auto assoc = node->GetAnimAssoc();

        CVector t;
        CQuaternion q;
#ifdef NOTSA_STATEHASH
        const float rem39 = node->m_KFRemainingTime; // BOOTLOG39 (log only): before I_Update
        const int   kf39  = node->m_KFCurr;
#endif
        const auto looped = node->I_Update<IsCompressed>(t, q, partialScale); // 0x4D06C0 / 0x4D08D0

        if constexpr (NeedsRemoveQuatFlips<IsCompressed, IsSkinned, ExtractVelocity, Extract3DVelocity>{}) {
            // `jp` after `fcomp`: taken if `dot >= 0 || isnan(dot)`
            nextQ = nextQ + (!(DotQuatX87(q, nextQ) < 0.0) ? q : -q);
        } else {
            nextQ = nextQ + q;
        }
#ifdef NOTSA_STATEHASH
        if (log38) {
            const float blend38 = (float)AnimBlendNodeX87::BlendAmountExt(assoc, partialScale);
            const float t38     = blend38 > 0.0f ? (float)node->GetTimeRemainingProgress<IsCompressed>() : 0.0f;
            notsa::rr::BootLog38Node(fd->BoneTag, i38, (int)assoc->m_AnimId, blend38, node->m_Theta, node->m_InvSinTheta, t38, node->m_KFCurr, node->m_KFPrev, &q.x, &nextQ.x);
        }
        if (log39 && node->m_KFCurr >= 0) {
            const auto kf39p = node->GetSeq()->GetKeyFrame<IsCompressed>(node->m_KFCurr);
            float dt39; int dtRaw39 = 0;
            if constexpr (IsCompressed) { dtRaw39 = AnimBlendNodeX87::CompressedDeltaTimeRaw(kf39p); dt39 = (float)AnimBlendNodeX87::CompressedDeltaTime(kf39p); }
            else { dt39 = kf39p->DeltaTime; }
            const float t39 = (float)node->GetTimeRemainingProgress<IsCompressed>(); // as I_Update spills it
            notsa::rr::BootLog39Node(fd->BoneTag, i38, (int)assoc->m_AnimId, IsCompressed ? 1 : 0, rem39, kf39, node->m_KFRemainingTime, node->m_KFCurr, node->m_KFPrev, dt39, dtRaw39, t39);
        }
        i38++;
#endif

#ifdef NOTSA_STATEHASH
        if (cj155) notsa::rr::BootLogCjvelNamed("root.node", (int)assoc->m_AnimId, { {"blend", assoc->m_BlendAmount}, {"blendExt", (float)AnimBlendNodeX87::BlendAmountExt(assoc, partialScale)}, {"time", assoc->m_CurrentTime}, {"timeStep", assoc->m_TimeStep}, {"flags", (float)assoc->m_Flags}, {"looped", looped ? 1.f : 0.f}, {"hasTrans", node->GetRootKF()->HasTranslation() ? 1.f : 0.f}, {"tx", t.x}, {"ty", t.y}, {"tz", t.z}, {"kfRemain", node->m_KFRemainingTime}, {"kfCurr", (float)node->m_KFCurr} });
        if constexpr (!IsCompressed) {
            if (cj155 && node->m_KFCurr >= 0 && node->m_KFPrev >= 0) { // the two key frames the root translation was interpolated from
                const auto kfA155 = node->GetSeq()->GetKeyFrame<false>(node->m_KFCurr), kfB155 = node->GetSeq()->GetKeyFrame<false>(node->m_KFPrev);
                notsa::rr::BootLogCjvelNamed("root.kf", (int)assoc->m_AnimId, { {"kfCurr", (float)node->m_KFCurr}, {"kfPrev", (float)node->m_KFPrev}, {"progress", (float)node->GetTimeRemainingProgress<false>()}, {"dtCurr", kfA155->DeltaTime}, {"currTx", kfA155->Trans.x}, {"currTy", kfA155->Trans.y}, {"currTz", kfA155->Trans.z}, {"prevTx", kfB155->Trans.x}, {"prevTy", kfB155->Trans.y}, {"prevTz", kfB155->Trans.z}, {"hasTrans", node->GetSeq()->m_bHasTranslation ? 1.f : 0.f} });
            }
        }
#endif
        if (!node->GetRootKF()->HasTranslation()) {
            continue;
        }

        if (CheckIgnoreRootTranslation && assoc->HasFlag(ANIMATION_IGNORE_ROOT_TRANSLATION)) {
            continue;
        }

        nextT += t;
        if constexpr (!ExtractVelocity) {
            nextBlendT += assoc->GetBlendAmount();
        } else {
            if (!assoc->HasFlag(ANIMATION_CAN_EXTRACT_VELOCITY)) {
                continue;
            }

            // NOTE: Uses the translation returned by `Update`, not `GetCurrentTranslation`
            nextV += GetVelocityFromTranslation(node, t);

            hasLoopedVelocity |= looped;
            if (looped) {
                CVector eT;
                node->I_GetEndTranslation<IsCompressed>(eT, partialScale); // 0x4CFD90 / 0x4D0000
                loopedNextV += GetVelocityFromTranslation(node, eT);
            }
        }
    }

    const auto fmat = IsSkinned
        ? nullptr
        : RwFrameGetMatrix(fd->Frame);

    if (!fd->KeyFramesIgnoreNodeOrientation) {
        if constexpr (IsSkinned) {
#ifdef NOTSA_STATEHASH
            if (log38) notsa::rr::BootLog38Q(fd->BoneTag, "pre", &nextQ.x);
#endif
            NormaliseQuatX87(nextQ);
            fd->KeyFrame->q = nextQ;
#ifdef NOTSA_STATEHASH
            if (log38) notsa::rr::BootLog38Q(fd->BoneTag, "post", &fd->KeyFrame->q.imag.x); // RtQuat: imag x, y, z then real
#endif
        } else {
            RwMatrixSetIdentity(fmat);
            NormaliseQuatX87(nextQ);
            nextQ.Get(fmat); // 0x59C080 - Set delta rotation as the rotation of the frame
        }
    }

    if (!fd->KeyFramesIgnoreNodeTranslation) {
        RwV3d* const t = IsSkinned
            ? &fd->KeyFrame->t
            : RwMatrixGetPos(fmat);

        const CVector nodePos = IsSkinned
            ? fd->BonePos
            : fd->FramePos;

        if constexpr (ExtractVelocity) {
            // Apply velocity
            const auto wsPos = gpAnimBlendClump->m_PedPosition;

            wsPos->x = nextV.x - currV.x;
            wsPos->y = nextV.y - currV.y;
            if constexpr (Extract3DVelocity) {
                wsPos->z = nextV.z - currV.z;
            }

            if (hasLoopedVelocity) {
                wsPos->x += loopedNextV.x;
                wsPos->y += loopedNextV.y;
                if constexpr (Extract3DVelocity) {
                    wsPos->z += loopedNextV.z;
                }
            }
#ifdef NOTSA_STATEHASH
            if (cj155) notsa::rr::BootLogCjvelNamed("root.wsPos", (int)hasLoopedVelocity, { {"nextVx", nextV.x}, {"nextVy", nextV.y}, {"currVx", currV.x}, {"currVy", currV.y}, {"loopVx", loopedNextV.x}, {"loopVy", loopedNextV.y}, {"nextTx", nextT.x}, {"nextTy", nextT.y}, {"nextTz", nextT.z}, {"wsX", wsPos->x}, {"wsY", wsPos->y} });
#endif

            // Apply translation (without the velocity)
            t->x = nextT.x - nextV.x;
            t->y = nextT.y - nextV.y;
            if constexpr (Extract3DVelocity) {
                t->z = nextT.z - nextV.z;

                t->x += nodePos.x;
                t->y += nodePos.y;
                t->z += nodePos.z;
            } else {
                t->z = nextT.z;

                if constexpr (IsSkinned) { // 0x4D1680 - The only one that adds the bone's position in 2D
                    t->x += nodePos.x;
                    t->y += nodePos.y;

                    // `!(z < c)` = `jnp`/`jp` after `fcomp` (taken on NaN too)
                    const float z = t->z;
                    if (!(z < -0.8f)) {
                        // Everything is kept on the x87 stack => no float rounding until the store
                        const x87d add = !(z < -0.4f)
                            ? (x87d)nodePos.z
                            : ((x87d)z * 2.5f + 2.f) * nodePos.z;
                        t->z = (float)(add + z);
                    }
                }
                // Non-skinned in 2D (0x4D2100) leaves the frame position as is (No `FramePos`!)
            }
        } else {
            // 0x4D2B90 / 0x4D2E40: nextT * blend + (1 - blend) * pos
            // 0x4D30A0 / 0x4D32D0: nextT + (1 - blend) * pos
            if constexpr (IsSkinned) {
                t->x = nextT.x * nextBlendT;
                t->y = nextT.y * nextBlendT;
                t->z = nextT.z * nextBlendT;
            } else {
                t->x = nextT.x;
                t->y = nextT.y;
                t->z = nextT.z;
            }
            const x87d invBlend = (x87d)1.0 - nextBlendT; // Not rounded to float
            t->x = (float)(invBlend * nodePos.x + t->x);
            t->y = (float)(invBlend * nodePos.y + t->y);
            t->z = (float)(invBlend * nodePos.z + t->z);
        }
    }

    if constexpr (!IsSkinned) {
        RwMatrixUpdate(fmat); // 0x7F18A0
    }
}

/*!
 * @brief Per-tick frame update wrapper (= 0x4D2B90, 0x4D2E40, 0x4D30A0 and 0x4D32D0)
 * @tparam IsCompressed If the anim data is compressed
 * @tparam IsSkinned If the frame is skinned or not
 * @param fd Frame Data
 * @param c Context (Real type: `AnimBlendUpdateData*`)
*/
template<bool IsCompressed, bool IsSkinned>
void FrameUpdateCallBackW(AnimBlendFrameData* fd, void* data) {
    const auto c = static_cast<AnimBlendUpdateData*>(data);

    if (fd->HasVelocity && gpAnimBlendClump->m_PedPosition) {
        if constexpr (IsCompressed) { // Compressed anims always use the 3D variant (0x4D1DB0 / 0x4D27F0)
            FrameUpdateCallBackT<true, IsSkinned, true, true>(fd, c);
        } else if (fd->HasZVelocity) { // 0x4D1A50 / 0x4D2450
            FrameUpdateCallBackT<false, IsSkinned, true, true>(fd, c);
        } else { // 0x4D1680 / 0x4D2100
            FrameUpdateCallBackT<false, IsSkinned, true, false>(fd, c);
        }
    } else {
        FrameUpdateCallBackT<IsCompressed, IsSkinned, false, false>(fd, c);
    }
}

// 0x4D2E10
void FrameUpdateCallBackOffscreen(AnimBlendFrameData* fd, void* data) {
    const auto c = static_cast<AnimBlendUpdateData*>(data);

    if (fd->HasVelocity && gpAnimBlendClump->m_PedPosition) {
        FrameUpdateCallBackT<false, true, true, false>(fd, c); // 0x4D1680
    }
}

// 0x4D1570
void RpAnimBlendNodeUpdateKeyFrames(AnimBlendUpdateData* c, AnimBlendFrameData* frames, uint32 nFrames) {
    for (auto it = c->BlendNodeArrays; *it; it++) {
        const auto nodeArray = *it; // #nodes == nFrames

        const auto assoc = nodeArray[0].GetAnimAssoc();
        for (size_t frameN = 0; frameN < nFrames; frameN++) {
            const auto fd = &frames[frameN];

            if (fd->HasVelocity && gpAnimBlendClump->m_PedPosition) {
                continue;
            }

            const auto node = &nodeArray[frameN];
            if (!node->IsValid()) {
                continue;
            }

            node->FindKeyFrame(assoc->GetCurrentTime());
        }
    }
}

// 0x4D34F0
void RpAnimBlendClumpUpdateAnimations(RpClump* clump, float timeStep, bool isOnScreen) {
    SH27_UPD(clump, timeStep, isOnScreen);
#ifdef NOTSA_STATEHASH
    notsa::rr::g_Hand38Clump = clump; // BOOTLOG38 (log only): the clump whose frames FrameUpdateCallBackT updates
    const bool log39 = notsa::rr::BootLog39ClumpOn(clump); // BOOTLOG39 (log only)
#endif
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLogFallChkClump("upd.begin", clump); // BOOTLOG156 (log only)
#endif
    const auto bd = RpAnimBlendClumpGetData(clump);

    gpAnimBlendClump = bd; // NOTE: Set even if the clump has no animations (as the original code does)

    if (bd->m_AnimList.IsEmpty()) {
        return;
    }

    AnimBlendUpdateData ctx{};
    size_t             nodesCnt{};

    float totalTime{}, totalBlendAmnt{};
#ifdef NOTSA_STATEHASH
    const bool cj155 = notsa::rr::BootLogCjvelAnimOn(bd->m_PedPosition); // BOOTLOG155 (log only): the player ped's clump
    if (cj155) {
        notsa::rr::BootLogCjvelNamed("upd.begin", 0, { {"step", timeStep}, {"onScreen", isOnScreen ? 1.f : 0.f}, {"shiftLocalX", bd->m_PedPosition->x}, {"shiftLocalY", bd->m_PedPosition->y} });
        int i155 = 0;
        RpAnimBlendClumpForEachAssociation(clump, [&](CAnimBlendAssociation* a) {
            notsa::rr::BootLogCjvelNamed("upd.assoc.pre", (int)a->m_AnimId, { {"idx", (float)i155++}, {"flags", (float)a->m_Flags}, {"playing", a->IsPlaying() ? 1.f : 0.f}, {"blend", a->m_BlendAmount}, {"blendDelta", a->m_BlendDelta}, {"speed", a->m_Speed}, {"timeStep", a->m_TimeStep}, {"time", a->m_CurrentTime} });
        });
    }
#endif

    // 0x4D351F
    RpAnimBlendClumpForEachAssociation(clump, [&](CAnimBlendAssociation* a) {
        if (!a->UpdateBlend(timeStep)) {
            return;
        }
        const auto ah = a->GetHier();
        if (!ah->m_pSequences) { // exe 0x4D3548 tests the pointer (hierarchy +4), not the sequence count
            return;
        }
        CAnimManager::UncompressAnimation(a->GetHier());
        if (nodesCnt + 1 <= std::size(ctx.BlendNodeArrays) - 1) { // - 1 for null terminator
            ctx.BlendNodeArrays[nodesCnt++] = a->GetNodesPtr();
        }
        if (a->IsSyncronised()) {
            totalTime      += ah->GetTotalTime() / a->GetSpeed() * a->GetBlendAmount();
            totalBlendAmnt += a->GetBlendAmount();
        } else {
            ctx.IncludePartial = true;        
        }
    });
    ctx.BlendNodeArrays[nodesCnt] = nullptr; // Null terminator

    // 0x4D35A2 - Update animation's timesteps
    // NOTE: This is `CAnimBlendAssociation::UpdateTimeStep` inlined (with a slightly different order of float operations)
    RpAnimBlendClumpForEachAssociation(clump, [&](CAnimBlendAssociation* a) {
        if (!a->IsPlaying()) {
            return;
        }
        float step;
        if (!a->IsSyncronised()) {
            step = a->GetSpeed();
        } else if (totalTime == 0.f) {
            step = a->GetHier()->GetTotalTime();
        } else {
            step = (a->GetHier()->GetTotalTime() / totalTime) * totalBlendAmnt;
        }
        a->m_TimeStep = step * timeStep;
    });
#ifdef NOTSA_STATEHASH
    if (log39) { // BOOTLOG39 (log only)
        int i39 = 0;
        RpAnimBlendClumpForEachAssociation(clump, [&](CAnimBlendAssociation* a) {
            notsa::rr::BootLog39Assoc("step", i39++, (int)a->m_AnimId, (int)a->m_Flags, a->IsPlaying() ? 1 : 0, a->m_BlendAmount, a->m_BlendDelta, a->m_Speed, a->m_TimeStep, a->m_CurrentTime, timeStep, totalTime, totalBlendAmnt);
        });
    }
#endif

#ifdef NOTSA_STATEHASH
    if (cj155) { // BOOTLOG155 (log only)
        int i155 = 0;
        RpAnimBlendClumpForEachAssociation(clump, [&](CAnimBlendAssociation* a) {
            notsa::rr::BootLogCjvelNamed("upd.assoc.step", (int)a->m_AnimId, { {"idx", (float)i155++}, {"flags", (float)a->m_Flags}, {"playing", a->IsPlaying() ? 1.f : 0.f}, {"blend", a->m_BlendAmount}, {"blendDelta", a->m_BlendDelta}, {"speed", a->m_Speed}, {"timeStep", a->m_TimeStep}, {"time", a->m_CurrentTime}, {"totalTime", totalTime}, {"totalBlend", totalBlendAmnt} });
        });
    }
#endif
    // Multiplier for `UpdateTime` below (Unused in the function, but kept for reference)
    const auto animTimeMult = totalTime == 0.f
        ? 1.f
        : totalBlendAmnt / totalTime;

    // 0x4D360E - Update all animations's frames
    const auto rootFD = &bd->GetRootFrameData();
    rootFD->IsUpdatingFrame = true;

    if (rootFD->IsCompressed) {
        bd->ForAllFrames(
            IsClumpSkinned(clump)
                ? &FrameUpdateCallBackW<true, true>   // FrameUpdateCallBackCompressedSkinned
                : &FrameUpdateCallBackW<true, false>, // FrameUpdateCallBackCompressedNonSkinned
            &ctx
        );
    } else if (isOnScreen) {
        if (rootFD->NeedsKeyFrameUpdate) {
            RpAnimBlendNodeUpdateKeyFrames(&ctx, bd->m_FrameDatas, bd->m_NumFrameData);
        }

        bd->ForAllFrames(
            IsClumpSkinned(clump)
                ? FrameUpdateCallBackW<false, true>   // FrameUpdateCallBackSkinned
                : FrameUpdateCallBackW<false, false>, // FrameUpdateCallBackNonSkinned
            &ctx
        );

        rootFD->NeedsKeyFrameUpdate = false;
    } else {
        bd->ForAllFrames(FrameUpdateCallBackOffscreen, &ctx);
        rootFD->NeedsKeyFrameUpdate = true;
    }

    // 0x4D3715 - Update all animation's times
    RpAnimBlendClumpForEachAssociation(clump, [&](CAnimBlendAssociation* a) {
        a->UpdateTime(timeStep, animTimeMult);
    });
#ifdef NOTSA_STATEHASH
    if (log39) { // BOOTLOG39 (log only)
        int i39 = 0;
        RpAnimBlendClumpForEachAssociation(clump, [&](CAnimBlendAssociation* a) {
            notsa::rr::BootLog39Assoc("time", i39++, (int)a->m_AnimId, (int)a->m_Flags, a->IsPlaying() ? 1 : 0, a->m_BlendAmount, a->m_BlendDelta, a->m_Speed, a->m_TimeStep, a->m_CurrentTime, timeStep, totalTime, totalBlendAmnt);
        });
    }
#endif
    
#ifdef NOTSA_STATEHASH
    if (cj155) { // BOOTLOG155 (log only)
        int i155 = 0;
        RpAnimBlendClumpForEachAssociation(clump, [&](CAnimBlendAssociation* a) {
            notsa::rr::BootLogCjvelNamed("upd.assoc.post", (int)a->m_AnimId, { {"idx", (float)i155++}, {"flags", (float)a->m_Flags}, {"playing", a->IsPlaying() ? 1.f : 0.f}, {"blend", a->m_BlendAmount}, {"time", a->m_CurrentTime}, {"timeStep", a->m_TimeStep} });
        });
        notsa::rr::BootLogCjvelNamed("upd.end", 0, { {"shiftLocalX", bd->m_PedPosition->x}, {"shiftLocalY", bd->m_PedPosition->y} });
    }
#endif
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLogFallChkClump("upd.end", clump); // BOOTLOG156 (log only)
    notsa::rr::BootLogShotAssocList("upd.end", clump); // BOOTLOG157 (log only)
#endif
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog190AnimEnd(clump, isOnScreen); // BOOTLOG190 (log only): local keyframes after anim blending, before any IK of this frame
#endif
    // 0x4D3764
    RwFrameUpdateObjects(RpClumpGetFrame(clump));
}

// 0x4D60E0
RtAnimAnimation* RpAnimBlendCreateAnimationForHierarchy(RpHAnimHierarchy* hierarchy) {
    if (!hierarchy) {
        return nullptr;
    }
    const auto rtA = RtAnimAnimationCreate(
        rwID_RPANIMBLENDPLUGIN,
        0,
        0,
        0.f
    );
    if (rtA) {
        rtA->numFrames = 2 * hierarchy->numNodes;
    }
    return rtA;
}

// 0x4D5EF0
const char* RpAnimBlendFrameGetName(RwFrame* frame) {
    return GetFrameNodeName(frame);
}

// 0x4D5F00
void RpAnimBlendFrameSetName(RwFrame* frame, const char* name) {
    SetFrameNodeName(frame, name);
}

// 0x4D6AB0
CAnimBlendAssociation* RpAnimBlendGetNextAssociation(CAnimBlendAssociation* association) {
    const auto next = association->GetLink().next;
    return next
        ? CAnimBlendAssociation::FromLink(next)
        : nullptr;
}

// 0x4D6AD0
CAnimBlendAssociation* RpAnimBlendGetNextAssociation(CAnimBlendAssociation* association, uint32 flags) {
    assert(flags);
    
    for (auto l = association->GetLink().next; l;) {
        const auto a = CAnimBlendAssociation::FromLink(l);
        l            = a->GetLink().next;
        if (a->m_Flags & flags) {
            return a;
        }
    }
    return nullptr;
}

void RpAnimBlendPlugin::InjectHooks() {
    RH_ScopedNamespaceName("RpAnimBlend");
    RH_ScopedCategory("Plugins");

    RH_ScopedGlobalInstall(RpAnimBlendPluginAttach, 0x4D6150);
    RH_ScopedGlobalInstall(RpAnimBlendClumpInit, 0x4D6720);
    RH_ScopedGlobalInstall(ClumpAnimConstruct, 0x4D5F40);
    RH_ScopedGlobalInstall(ClumpAnimDestruct, 0x4D6110);
    RH_ScopedGlobalInstall(ClumpAnimCopy, 0x4D5F90);
    RH_ScopedGlobalInstall(RpAnimBlendAllocateData, 0x4D5F50);
    RH_ScopedGlobalInstall(RtAnimBlendKeyFrameApply, 0x4D5FA0);
    RH_ScopedGlobalInstall(RpAnimBlendKeyFrameInterpolate, 0x4D60C0);
    RH_ScopedGlobalInstall(RpAnimBlendClumpAddAssociation, 0x4D6790);
    RH_ScopedGlobalInstall(RpAnimBlendClumpExtractAssociations, 0x4D6BE0);
    RH_ScopedGlobalInstall(RpAnimBlendClumpGiveAssociations, 0x4D6C30);
    RH_ScopedGlobalInstall(RpAnimBlendClumpFillFrameArray, 0x4D64A0);
    RH_ScopedGlobalInstall(RpAnimBlendClumpFindBone, 0x4D6400);
    RH_ScopedGlobalInstall(RpAnimBlendClumpFindFrame, 0x4D62A0);
    RH_ScopedGlobalInstall(RpAnimBlendClumpFindFrameFromHashKey, 0x4D6370);
    RH_ScopedGlobalOverloadedInstall(RpAnimBlendClumpGetAssociation, "Hier", 0x4D68E0, CAnimBlendAssociation*(*)(RpClump*, bool, CAnimBlendHierarchy*));
    RH_ScopedGlobalOverloadedInstall(RpAnimBlendClumpGetAssociation, "AnimName", 0x4D6870, CAnimBlendAssociation*(*)(RpClump*, const char*));
    RH_ScopedGlobalOverloadedInstall(RpAnimBlendClumpGetAssociation, "AnimId", 0x4D68B0, CAnimBlendAssociation*(*)(RpClump*, uint32));
    RH_ScopedGlobalOverloadedInstall(RpAnimBlendClumpGetFirstAssociation, "", 0x4D15E0, CAnimBlendAssociation*(*)(RpClump*));
    RH_ScopedGlobalOverloadedInstall(RpAnimBlendClumpGetFirstAssociation, "Flags", 0x4D6A70, CAnimBlendAssociation*(*)(RpClump*, uint32));
    RH_ScopedGlobalInstall(RpAnimBlendClumpGetMainAssociation, 0x4D6910);
    RH_ScopedGlobalInstall(RpAnimBlendClumpGetMainAssociation_N, 0x4D6A30);
    RH_ScopedGlobalInstall(RpAnimBlendClumpGetMainPartialAssociation, 0x4D69A0);
    RH_ScopedGlobalInstall(RpAnimBlendClumpGetMainPartialAssociation_N, 0x4D69F0);
    RH_ScopedGlobalInstall(RpAnimBlendClumpGetNumAssociations, 0x4D6B60);
    RH_ScopedGlobalInstall(RpAnimBlendClumpGetNumNonPartialAssociations, 0x4D6BB0);
    RH_ScopedGlobalInstall(RpAnimBlendClumpGetNumPartialAssociations, 0x4D6B80);
    RH_ScopedGlobalInstall(RpAnimBlendClumpIsInitialized, 0x4D6760);
    RH_ScopedGlobalInstall(RpAnimBlendClumpPauseAllAnimations, 0x4D6B00);
    RH_ScopedGlobalInstall(RpAnimBlendClumpUnPauseAllAnimations, 0x4D6B30);
    RH_ScopedGlobalInstall(RpAnimBlendClumpRemoveAllAssociations, 0x4D6C00);
    RH_ScopedGlobalInstall(RpAnimBlendClumpRemoveAssociations, 0x4D6820);
    RH_ScopedGlobalInstall(RpAnimBlendClumpSetBlendDeltas, 0x4D67E0);
    RH_ScopedGlobalInstall(RpAnimBlendCreateAnimationForHierarchy, 0x4D60E0);
    RH_ScopedGlobalInstall(RpAnimBlendFrameGetName, 0x4D5EF0);
    RH_ScopedGlobalInstall(RpAnimBlendFrameSetName, 0x4D5F00);
    RH_ScopedGlobalOverloadedInstall(RpAnimBlendGetNextAssociation, "Any", 0x4D6AB0, CAnimBlendAssociation * (*)(CAnimBlendAssociation * association));
    RH_ScopedGlobalOverloadedInstall(RpAnimBlendGetNextAssociation, "Flags", 0x4D6AD0, CAnimBlendAssociation * (*)(CAnimBlendAssociation * association, uint32 flags));

    RH_ScopedGlobalInstall(RpAnimBlendClumpUpdateAnimations, 0x4D34F0);
    // usercall: EAX = AnimBlendUpdateData*, can't hook: 0x4D1680, 0x4D1A50, 0x4D1DB0, 0x4D2100, 0x4D2450, 0x4D27F0 (see `FrameUpdateCallBackT`)
    // (0x4D2B90, 0x4D2E40, 0x4D30A0, 0x4D32D0 and 0x4D2E10 are only reachable through them / `RpAnimBlendClumpUpdateAnimations`, so they aren't hooked either)
}
