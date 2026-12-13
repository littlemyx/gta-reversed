#include "StdInc.h"

#include "IKChainManager.h"
#include "IKChain.h"
#include "BoneNodeManager.h"

#include "TaskSimpleIKManager.h"
#include "TaskSimpleIKLookAt.h"
#include "TaskSimpleIKPointArm.h"
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#endif

NOTSA_GLOBAL(g_ikChainMan, 0xC15448, (IKChainManager_c), {}); VALIDATE_SIZE(g_ikChainMan, 2840);

void IKChainManager_c::InjectHooks() {
    RH_ScopedClass(IKChainManager_c);
    RH_ScopedCategoryGlobal();

    RH_ScopedInstall(Init, 0x6180A0);
    RH_ScopedInstall(Exit, 0x6180D0);
    RH_ScopedInstall(Reset, 0x618140);
    RH_ScopedInstall(Update, 0x6186D0);
    RH_ScopedInstall(AddIKChain, 0x618750);
    RH_ScopedInstall(RemoveIKChain, 0x618170);
    RH_ScopedInstall(CanAccept, 0x618800);
    RH_ScopedInstall(IsLooking, 0x6181A0);
    RH_ScopedInstall(GetLookAtEntity, 0x6181D0);
    RH_ScopedInstall(GetLookAtOffset, 0x618210);
    RH_ScopedInstall(AbortLookAt, 0x618280);
    RH_ScopedInstall(CanAcceptLookAt, 0x6188B0);
    RH_ScopedInstall(LookAt, 0x618970);
    RH_ScopedInstall(IsArmPointing, 0x6182B0);
    RH_ScopedInstall(AbortPointArm, 0x6182F0);
    RH_ScopedInstall(IsFacingTarget, 0x618330);
    RH_ScopedInstall(PointArm, 0x618B60);
}

// 0x6180A0
bool IKChainManager_c::Init() {
    for (auto& chain : m_IKChains) {
        m_FreeList.AddItem(&chain);
    }
    return true;
}

// 0x6180D0
void IKChainManager_c::Exit() {
    rng::for_each(m_ActiveList, &IKChain_c::Exit);
    m_ActiveList.RemoveAll();
    m_FreeList.RemoveAll();
}

// 0x618140
void IKChainManager_c::Reset() {
    Exit();
    Init();
}

#ifdef NOTSA_STATEHASH
static void Ik78Frame(); // BOOTLOG78 (log only)
#endif

// 0x6186D0
void IKChainManager_c::Update(float deltaTime) {
#ifdef NOTSA_STATEHASH
    Ik78Frame(); // BOOTLOG78 (log only, pure reads)
    notsa::rr::BootLog190Global("ikman.update.in"); // BOOTLOG190 (log only)
    struct Ak190Out { ~Ak190Out() { notsa::rr::BootLog190Global("ikman.update.out"); } } ak190out;
#endif
    for (auto s = 0u; s < (uint32)eIKChainSlot::COUNT; s++) {
        CWorld::AdvanceCurrentScanCode();

        for (auto& chain : m_ActiveList) {
            if (chain.GetIKSlot() != (eIKChainSlot)s) {
                continue;
            }

            // Update RpHAnim of ped (if any) - TODO: Maybe move this code into `IKChain_c::Update` as well..
            if (const auto p = chain.GetParentPed()) {
#ifdef NOTSA_STATEHASH
                notsa::rr::BootLog190Row(p, "ikman.chain", "slot=%d scanCodeCurrent=%d -> UpdateRpHAnim %s", (int)s, (int)p->IsScanCodeCurrent(), p->IsScanCodeCurrent() ? "skipped" : "called"); // BOOTLOG190 (log only)
#endif
                if (!p->IsScanCodeCurrent()) {
                    p->UpdateRpHAnim();
                    p->SetCurrentScanCode();
                }
            }

            // Now update the IKChain itself
            chain.Update(deltaTime);
        }
    }
}

// 0x618750
IKChain_c* IKChainManager_c::AddIKChain(
    const char*  name,
    eIKChainSlot ikSlot,
    CPed*        ped,
    eBoneTag32   effectorBone,
    CVector      effectorOffset,
    eBoneTag32   pivotBone,
    CEntity*     entity,
    eBoneTag32   offsetBone,
    CVector      offset,
    float        speed,
    int32        priority
) {
    if (auto chain = m_FreeList.RemoveHead()) {
        if (chain->Init(name, ikSlot, ped, effectorBone, effectorOffset, pivotBone, entity, offsetBone, offset, speed, priority)) {
            m_ActiveList.AddItem(chain);
            return chain;
        }
        m_FreeList.AddItem(chain); // Failed, add back to free list
    }
#ifdef NOTSA_STATEHASH
    else if (notsa::rr::Ik78Want(ped)) {
        notsa::rr::BootLog78(ped, "F", "why=nofree ikSlot=%d", (int)ikSlot); // BOOTLOG78 (log only)
    }
#endif
    return nullptr; // No more free chains
}

// 0x618170
void IKChainManager_c::RemoveIKChain(IKChain_c* chain) {
    chain->Exit();
    m_ActiveList.RemoveItem(chain);
    m_FreeList.AddItem(chain);
}

// 0x618800
inline bool IKChainManager_c::CanAccept(CPed* ped, float range) const {
    NOTSA_GLOBAL_LOCAL(s_MaxRange, 0x866BEC, (float), { 999.0f }); // 999.0f

    if (!ped->GetRwObject() || !ped->GetRwMatrix()) { // 0x618808: the exe tests the clump pointer before touching its frame (the port dereferenced a null clump)
        return false;
    }

    if (!ped->IsAlive()) {
        return false;
    }

    if (!ped->GetIsOnScreen()) {
        return false;
    }

    if (TheCamera.m_PlayerWeaponMode.m_nMode == MODE_SNIPER) {
        return true;
    }

    // 0x618841 / 0x61888C: FCOMP + `test ah, 5; jp` leave the function with `true` unless range < 999 / range^2 < sqDist (a NaN range therefore accepts)
    if (!(range < s_MaxRange)) {
        return true;
    }

    if (!(sq(range) < (ped->GetPosition() - TheCamera.GetPosition()).SquaredMagnitude())) {
        return true;
    }

    return false;
}

// NOTSA
CTaskSimpleIKManager* GetPedIKManagerTask(CPed* ped, bool createIfNotExists = false) {
    if (const auto mgr = notsa::dyn_cast_if_present<CTaskSimpleIKManager>(ped->GetTaskManager().GetTaskSecondary(TASK_SECONDARY_IK))) {
        return mgr;
    }

    if (createIfNotExists) {
#ifdef NOTSA_STATEHASH
        notsa::rr::BootLog56Ik('M', ped, nullptr, "create", "", {}, 0.f); // BOOTLOG56 (log only)
#endif
        auto taskIKMgr = new CTaskSimpleIKManager{};
        ped->GetTaskManager().SetTaskSecondary(taskIKMgr, TASK_SECONDARY_IK);
        return taskIKMgr;
    }

    return nullptr;
}

// NOTSA
CTaskSimpleIKLookAt* GetPedIKLookAtTask(CPed* ped) {
    if (const auto mgr = GetPedIKManagerTask(ped)) {
        return notsa::cast_if_present<CTaskSimpleIKLookAt>(mgr->GetTaskAtSlot(eIKChainSlot::LOOK_AT));
    }
    return nullptr;
}

#ifdef NOTSA_STATEHASH
// BOOTLOG78 (log only, pure reads): one P row per wanted live ped at IKChainManager_c::Update entry
static void Ik78Frame() {
    auto* pool = GetPedPool();
    for (int i = 0; i < (int)pool->GetSize(); i++) {
        CPed* ped = pool->GetAt(i);
        if (!ped || !notsa::rr::Ik78Want(ped)) {
            continue;
        }
        const auto mgr = notsa::dyn_cast_if_present<CTaskSimpleIKManager>(ped->GetTaskManager().GetTaskSecondary(TASK_SECONDARY_IK));
        char tasks[256] = "-"; size_t o = 0;
        if (mgr) {
            for (int s = 0; s < (int)eIKChainSlot::COUNT; s++) {
                const auto t = mgr->GetTaskAtSlot((eIKChainSlot)s);
                o += (size_t)std::snprintf(tasks + o, sizeof(tasks) - o, "%s%d:%d:%p", s ? "," : "", s, t ? (int)t->GetTaskType() : -1, t ? (const void*)t->GetIKChain() : nullptr);
            }
        }
        notsa::rr::BootLog78(ped, "P", "isLooking=%d mgr=%d aborting=%d tasks=%s rendered=%d", GetPedIKLookAtTask(ped) ? 1 : 0, mgr ? 1 : 0, mgr && mgr->IsAborting() ? 1 : 0, tasks, (int)ped->bHasBeenRendered);
    }
}
#endif

// 0x6181A0
bool IKChainManager_c::IsLooking(CPed* ped) const {
    return !!GetPedIKLookAtTask(ped);
}

// 0x6181D0
CEntity* IKChainManager_c::GetLookAtEntity(CPed* ped) {
    if (const auto task = GetPedIKLookAtTask(ped)) {
        return task->GetLookAtEntity();
    }
    return nullptr;
}

// 0x618210
void IKChainManager_c::GetLookAtOffset(CPed* ped, CVector& offset) {
    if (const auto task = GetPedIKLookAtTask(ped)) {
        offset = task->GetLookAtOffset();
    } else {
        offset = CVector{};
    }
}

// 0x618280
void IKChainManager_c::AbortLookAt(CPed* ped, uint32 blendOutTime) {
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog56Ik('A', ped, nullptr, "", "blendOut,hasTask", {(int)blendOutTime, GetPedIKLookAtTask(ped) ? 1 : 0}, 0.f); // BOOTLOG56 (log only, pure reads)
#endif
    if (const auto task = GetPedIKLookAtTask(ped)) {
        task->BlendOut(blendOutTime);
    }
}

// NOTSA
void IKChainManager_c::AbortLookAtIfLooking(CPed* ped, uint32 blendOutTime) {
    if (IsLooking(ped)) {
        AbortLookAt(ped, blendOutTime);
    }
}

// 0x6188B0
bool IKChainManager_c::CanAcceptLookAt(CPed* ped) {
    if (!CanAccept(ped, 20.f)) {
        return false;
    }

    if (ped->bDontAcceptIKLookAts) {
        if (IsLooking(ped)) {
            AbortLookAt(ped);
        }
        return false;
    }

    if (ped->m_pedIK.bEverythingUsed) {
        return false;
    }

    return !RpAnimBlendClumpGetAssociation(ped->GetRpClump(), {
        ANIM_ID_DRNKBR_PRTL,
        ANIM_ID_SMKCIG_PRTL,
        ANIM_ID_DRNKBR_PRTL_F,
        ANIM_ID_SMKCIG_PRTL_F
    });
}

// 0x618970
void IKChainManager_c::LookAt(
    const char* purpose,
    CPed*       ped,
    CEntity*    lookAtEntity,
    int32       time,
    eBoneTag32  offsetBone,
    CVector*    offset,
    bool        useTorso,
    float       fSpeed,
    int32       blendTime,
    int32       priority,
    bool        bForceLooking
) {
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog56Ik('L', ped, lookAtEntity, purpose, "time,bone,useTorso,blendTime,priority,force,isLooking,hasMgr", // BOOTLOG56 (log only, pure reads)
        {time, (int)offsetBone, useTorso ? 1 : 0, blendTime, priority, bForceLooking ? 1 : 0, GetPedIKLookAtTask(ped) ? 1 : 0, GetPedIKManagerTask(ped) ? 1 : 0}, fSpeed);
#endif
    if (!bForceLooking && !CanAcceptLookAt(ped)) { // byte_C1542C
#ifdef NOTSA_STATEHASH
        notsa::rr::BootLog56Ik('R', ped, lookAtEntity, "canaccept=0", "", {}, 0.f); // BOOTLOG56
#endif
        return;
    }

    auto& taskIKMgr = *GetPedIKManagerTask(ped, true);

    const CVector lookAtOffset = offset
        ? *offset
        : CVector{};

    // Now, either update existing task or createIfNotExists one
    if (const auto tLookAt = notsa::dyn_cast_if_present<CTaskSimpleIKLookAt>(taskIKMgr.GetTaskAtSlot(eIKChainSlot::LOOK_AT))) {
        if (priority < tLookAt->m_nPriority) {
#ifdef NOTSA_STATEHASH
            notsa::rr::BootLog56Ik('R', ped, lookAtEntity, "lowprio", "oldPriority", {(int)tLookAt->m_nPriority}, 0.f); // BOOTLOG56
#endif
            return;
        }
        if (useTorso || !tLookAt->m_bUseTorso) {
#ifdef NOTSA_STATEHASH
            notsa::rr::BootLog56Ik('R', ped, lookAtEntity, "update", "oldPriority", {(int)tLookAt->m_nPriority}, 0.f); // BOOTLOG56
#endif
            tLookAt->UpdateLookAtInfo(
                purpose,
                ped,
                lookAtEntity,
                time,
                offsetBone,
                lookAtOffset,
                useTorso && tLookAt->m_bUseTorso,
                fSpeed,
                blendTime,
                priority
            );
        } else {
#ifdef NOTSA_STATEHASH
            notsa::rr::BootLog56Ik('R', ped, lookAtEntity, "aborttorso", "", {}, 0.f); // BOOTLOG56
#endif
            AbortLookAt(ped);
        }
    } else { // Doesn't have task yet, createIfNotExists it
#ifdef NOTSA_STATEHASH
        notsa::rr::BootLog56Ik('R', ped, lookAtEntity, "new", "", {}, 0.f); // BOOTLOG56
#endif
        taskIKMgr.AddIKChainTask(
            new CTaskSimpleIKLookAt{purpose, lookAtEntity, time, offsetBone, lookAtOffset, useTorso, fSpeed, blendTime, (int8)priority},
            eIKChainSlot::LOOK_AT
        );
    }
}

// 0x6182B0
bool __stdcall IKChainManager_c::IsArmPointing(eIKArm arm, CPed* ped) {
    const auto mgr = GetPedIKManagerTask(ped);
    return mgr && mgr->GetTaskAtSlot(IKArmToIKSlot(arm));
}

// 0x6182F0
void __stdcall IKChainManager_c::AbortPointArm(eIKArm arm, CPed* ped, int32 blendOutTime) {
    const auto mgr = GetPedIKManagerTask(ped);
    if (const auto lookAt = notsa::dyn_cast_if_present<CTaskSimpleIKChain>(mgr->GetTaskAtSlot(IKArmToIKSlot(arm)))) {
        lookAt->BlendOut(blendOutTime);
    }
}

// NOTSA
void IKChainManager_c::AbortPointArmIfPointing(eIKArm arm, CPed* ped, int32 blendOutTime) {
    if (IsArmPointing(arm, ped)) {
        AbortPointArm(arm, ped, blendOutTime);
    }
}

// 0x618330
bool IKChainManager_c::IsFacingTarget(CPed* ped, eIKChainSlot slot) const {
    if (const auto mgr = GetPedIKManagerTask(ped)) {
        if (const auto task = mgr->GetTaskAtSlot(slot)) {
            return task->GetIKChain()->IsFacingTarget();
        }
    }
    return false;
}

// 0x618B60
void IKChainManager_c::PointArm(const char* purpose, eIKArm pedArmId, CPed* ped, CEntity* lookAtEntity, eBoneTag32 offsetBoneTag, CVector* offset, float speed, int32 blendTime, float cullDist) const {
    if (!CanAccept(ped, cullDist)) {
#ifdef NOTSA_STATEHASH
        notsa::rr::BootLog190Row(ped, "pointarm.rejected", "arm=%d", (int)pedArmId); // BOOTLOG190 (log only)
#endif
        return;
    }

    const auto offsetPos = offset ? *offset : CVector{};
    const auto tIKMgr = GetPedIKManagerTask(ped, true);

    // Now, either createIfNotExists or update existing
    if (const auto pointArm = notsa::dyn_cast_if_present<CTaskSimpleIKPointArm>(tIKMgr->GetTaskAtSlot(IKArmToIKSlot(pedArmId)))) {
#ifdef NOTSA_STATEHASH
        notsa::rr::BootLog190Row(ped, "pointarm.update", "arm=%d offBone=%d offset=%08x,%08x,%08x speed=%08x blendTime=%d ent=%s", (int)pedArmId, (int)offsetBoneTag.get_underlying(), std::bit_cast<uint32_t>(offsetPos.x), std::bit_cast<uint32_t>(offsetPos.y), std::bit_cast<uint32_t>(offsetPos.z), std::bit_cast<uint32_t>(speed), (int)blendTime, notsa::rr::Pcm74Ent(lookAtEntity)); // BOOTLOG190 (log only)
#endif
        pointArm->UpdatePointArmInfo(purpose, lookAtEntity, offsetBoneTag, offsetPos, speed, blendTime);
    } else { // Create task
#ifdef NOTSA_STATEHASH
        notsa::rr::BootLog190Row(ped, "pointarm.create", "arm=%d offBone=%d offset=%08x,%08x,%08x speed=%08x blendTime=%d ent=%s", (int)pedArmId, (int)offsetBoneTag.get_underlying(), std::bit_cast<uint32_t>(offsetPos.x), std::bit_cast<uint32_t>(offsetPos.y), std::bit_cast<uint32_t>(offsetPos.z), std::bit_cast<uint32_t>(speed), (int)blendTime, notsa::rr::Pcm74Ent(lookAtEntity)); // BOOTLOG190 (log only)
#endif
        tIKMgr->AddIKChainTask(new CTaskSimpleIKPointArm{purpose, pedArmId, lookAtEntity, offsetBoneTag, offsetPos, speed, blendTime}, IKArmToIKSlot(pedArmId));
    }
}
