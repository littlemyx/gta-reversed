#include "StdInc.h"
#include "TaskComplexSignalAtPed.h"
#include "Ragdoll/IKChainManager.h"
#include "TaskComplexGangLeader.h"
#include "TaskComplexTurnToFaceEntityOrCoord.h"
#include "TaskSimpleStandStill.h"
#include "TaskSimpleDoHandSignal.h"
#include "TaskSimpleRunAnim.h"
#include "General.h"
#include "portable/statehash.h"

void CTaskComplexSignalAtPed::InjectHooks() {
    RH_ScopedVirtualClass(CTaskComplexSignalAtPed, 0x86fa8c, 11);
    RH_ScopedCategory("Tasks/TaskTypes");

    RH_ScopedInstall(Constructor, 0x660A30);
    RH_ScopedInstall(Destructor, 0x660AB0);

    RH_ScopedVMTInstall(Clone, 0x662140);
    RH_ScopedVMTInstall(GetTaskType, 0x660AA0);
    RH_ScopedVMTInstall(CreateNextSubTask, 0x660B30);
    RH_ScopedVMTInstall(CreateFirstSubTask, 0x660CC0);
    RH_ScopedVMTInstall(ControlSubTask, 0x660D80);
}

// 0x660A30
CTaskComplexSignalAtPed::CTaskComplexSignalAtPed(CPed* pedToSignalAt, int32 unused1, bool playAnimAtEnd) :
    m_pedToSignalAt{pedToSignalAt},
    m_playAnimAtEnd{playAnimAtEnd}
{
    CEntity::SafeRegisterRef(m_pedToSignalAt);
}

CTaskComplexSignalAtPed::CTaskComplexSignalAtPed(const CTaskComplexSignalAtPed& o) :
    CTaskComplexSignalAtPed{o.m_pedToSignalAt, o.m_initialPause, o.m_playAnimAtEnd}
{
}

// 0x660AB0
CTaskComplexSignalAtPed::~CTaskComplexSignalAtPed() {
    if (m_areAnimsReferenced) { // 0x660AB0: give the "gangs" anim block reference back first
        CAnimManager::RemoveAnimBlockRef(CAnimManager::GetAnimationBlockIndex("gangs"));
        m_areAnimsReferenced = false;
    }
    CEntity::SafeCleanUpRef(m_pedToSignalAt);
}

// 0x660B30
CTask* CTaskComplexSignalAtPed::CreateNextSubTask(CPed* ped) {
#ifdef NOTSA_STATEHASH
    const notsa::rr::Gang44Scope gang44("SignalAtPed::CreateNextSubTask", ped); // BOOTLOG44 (log only)
#endif
    switch (m_pSubTask->GetTaskType()) {
    case TASK_COMPLEX_TURN_TO_FACE_ENTITY: {
        auto pauseMs = m_initialPause;
        if (pauseMs == -1) { // `rand() & 0xFFFF` * 2^-15 * 2000 [truncated]
            pauseMs = NOTSA_FTOL(int32, (x87d)(CGeneral::GetRandomNumber() & 0xFFFF) * (x87d)3.0517578125e-05 * (x87d)2000.0);
        }
        return new CTaskSimpleStandStill{pauseMs, false, false, 8.f};
    }
    case TASK_SIMPLE_STAND_STILL:
        return new CTaskSimpleDoHandSignal{};
    case TASK_SIMPLE_DO_HAND_SIGNAL:
        if (m_areAnimsReferenced && m_playAnimAtEnd) {
            // `rand() & 0xFFFF` * 2^-15 * 8 [truncated] => [0, 7]
            const auto idx = NOTSA_FTOL(int32, (x87d)(CGeneral::GetRandomNumber() & 0xFFFF) * (x87d)3.0517578125e-05 * (x87d)8.0);
            return new CTaskSimpleRunAnim{ANIM_GROUP_GANGS, (AnimationId)(ANIM_ID_PRTIAL_GNGTLKA + idx), 4.f, false};
        }
        return nullptr;
    default:
        return nullptr;
    }
}

// 0x660CC0
CTask* CTaskComplexSignalAtPed::CreateFirstSubTask(CPed* ped) {
#ifdef NOTSA_STATEHASH
    const notsa::rr::Gang44Scope gang44("SignalAtPed::CreateFirstSubTask", ped); // BOOTLOG44 (log only)
#endif
    if (!m_pedToSignalAt || !CTaskComplexGangLeader::ShouldLoadGangAnims()) {
        return nullptr;
    }
    ped->StopPlayingHandSignal();
    g_ikChainMan.LookAt(
        "TaskSignalAtPed",
        ped,
        m_pedToSignalAt,
        5000,
        BONE_HEAD,
        nullptr,
        true,
        0.15f,
        500,
        3,
        false
    );
    return new CTaskComplexTurnToFaceEntityOrCoord{m_pedToSignalAt, 0.5f, 0.2f};
}

// 0x660D80
CTask* CTaskComplexSignalAtPed::ControlSubTask(CPed* ped) {
    // Make sure anmims are loaded (if they can/need to be)
    if (!m_areAnimsReferenced) {
        if (CTaskComplexGangLeader::ShouldLoadGangAnims()) {
            const auto blk = CAnimManager::GetAnimationBlockIndex("gangs");
            if (CAnimManager::GetAnimBlocks()[blk].IsLoaded) {
                CAnimManager::AddAnimBlockRef(blk);
                m_areAnimsReferenced = true;
            } else {
                CStreaming::RequestModel(IFPToModelId(blk), STREAMING_KEEP_IN_MEMORY);
            }
        }
    } else if (!CTaskComplexGangLeader::ShouldLoadGangAnims()) {
        CAnimManager::RemoveAnimBlockRef(CAnimManager::GetAnimationBlockIndex("gangs"));
        m_areAnimsReferenced = false;
    }

    // Face the ped we're signaling at
    if (m_pedToSignalAt) {
        const auto& targetPos = m_pedToSignalAt->GetPosition();
        const auto& pedPos    = ped->GetPosition();
        ped->m_fAimingRotation = CGeneral::LimitRadianAngle(
            CGeneral::GetRadianAngleBetweenPoints(targetPos.x - pedPos.x, targetPos.y - pedPos.y, 0.f, 0.f)
        );
    }

    return m_pSubTask;
}
