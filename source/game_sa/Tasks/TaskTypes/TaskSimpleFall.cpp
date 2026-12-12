#include "StdInc.h"

#include "TaskSimpleFall.h"
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
namespace {
// BOOTLOG156 (log only): task state rows on entry / exit of a CTaskSimpleFall function; `branch` is set by the code at the leaf taken
struct Fa156Task {
    const char* tag; CTaskSimpleFall* t; CPed* ped; const char* branch = "none";
    void Row(const char* suffix) const {
        char b[96]; std::snprintf(b, sizeof(b), "%s.%s", tag, suffix);
        notsa::rr::BootLogFallTask(b, ped, branch, t->m_pAnim, { {"animId", (float)t->m_nAnimId}, {"animGroup", (float)t->m_nAnimGroup}, {"curDownTime", (float)t->m_nCurrentDownTime}, {"totalDownTime", (float)t->m_nTotalDownTime}, {"isFinished", t->m_bIsFinished ? 1.f : 0.f} });
    }
    Fa156Task(const char* tg, CTaskSimpleFall* tk, CPed* p) : tag(tg), t(tk), ped(p) { Row("in"); }
    ~Fa156Task() { Row("out"); }
};
}
#define FA156(tag) Fa156Task fa156{ tag, this, ped }
#define FA156_BRANCH(s) (fa156.branch = (s))
#else
#define FA156(tag)
#define FA156_BRANCH(s)
#endif

void CTaskSimpleFall::InjectHooks()
{
    RH_ScopedVirtualClass(CTaskSimpleFall, 0x870430, 9);
    RH_ScopedCategory("Tasks/TaskTypes");
    RH_ScopedInstall(Constructor, 0x6782C0);
    RH_ScopedInstall(StartAnim, 0x67CA40);
    RH_ScopedInstall(ProcessFall, 0x6784C0);
    RH_ScopedInstall(FinishFallAnimCB, 0x6786B0);
    RH_ScopedVMTInstall(ProcessPed, 0x67FAF0);
    RH_ScopedVMTInstall(MakeAbortable, 0x678370);
}

CTaskSimpleFall* CTaskSimpleFall::Constructor(AnimationId nAnimId, AssocGroupId nAnimGroup, int32 nDownTime)
{
    this->CTaskSimpleFall::CTaskSimpleFall(nAnimId, nAnimGroup, nDownTime);
    return this;
}

// 0x6782C0
CTaskSimpleFall::CTaskSimpleFall(AnimationId nAnimId, AssocGroupId nAnimGroup, int32 nDownTime)
{
    m_nAnimId = nAnimId;
    m_nAnimGroup = nAnimGroup;
    m_nTotalDownTime = nDownTime;
    m_nCurrentDownTime = nDownTime;

    m_bIsFinished = false;
    m_pAnim = nullptr;
}

// 0x678310
CTaskSimpleFall::~CTaskSimpleFall()
{
    if (m_pAnim)
        m_pAnim->SetFinishCallback(CDefaultAnimCallback::DefaultAnimCB, nullptr);
}

// 0x67FAF0
bool CTaskSimpleFall::ProcessPed(CPed* ped)
{
    FA156("CTaskSimpleFall::ProcessPed");
    ped->m_pedIK.bSlopePitch = true;
    ped->bFallenDown = true;

    if (m_bIsFinished && (ped->bIsStanding || ped->bIsDrowning))
    {
        FA156_BRANCH("finished+standing: count down");
        auto nTimeStep = NOTSA_FTOL(uint32, CTimer::GetTimeStepInMS());
        if (m_nCurrentDownTime <= nTimeStep)
        {
            m_nCurrentDownTime = 0;
            return true;
        }

        m_nCurrentDownTime -= nTimeStep;

        if (m_nCurrentDownTime > m_nMaxPlayerDownTime
            && ped->IsPlayer()
            && !ped->bIsBeingArrested
            && ped->m_nPedState != PEDSTATE_ARRESTED
            && ped->AsPlayer()->GetPadFromPlayer()
            && !ped->AsPlayer()->GetPadFromPlayer()->DisablePlayerControls
            )
        {
            m_nCurrentDownTime = m_nMaxPlayerDownTime - nTimeStep;
            return false;
        }
    }
    else
    {
        FA156_BRANCH("StartAnim?+ProcessFall");
        if (!m_pAnim && !m_bIsFinished)
            StartAnim(ped);

        ProcessFall(ped);
    }

    return false;
}

// 0x678370
bool CTaskSimpleFall::MakeAbortable(CPed* ped, eAbortPriority priority, const CEvent* event)
{
    FA156("CTaskSimpleFall::MakeAbortable");
    auto pFallAnim = RpAnimBlendClumpGetAssociation(ped->GetRpClump(), ANIM_ID_FALL_FRONT);
    if (!pFallAnim)
        pFallAnim = RpAnimBlendClumpGetAssociation(ped->GetRpClump(), ANIM_ID_FALL_BACK);

    if (priority == ABORT_PRIORITY_IMMEDIATE)
    {
        auto pThisAnim = RpAnimBlendClumpGetAssociation(ped->GetRpClump(), m_nAnimId);

        if (pThisAnim)
            pThisAnim->m_BlendDelta = -1000.0F;

        if (pFallAnim)
            pFallAnim->m_BlendDelta = -1000.0F;

        m_bIsFinished = true;
        m_nCurrentDownTime = 0;
        return true;
    }

    if (priority == ABORT_PRIORITY_URGENT)
    {
        if (event)
        {
            auto eventType = event->GetEventType();
            if (eventType == EVENT_DAMAGE && ped->m_fHealth < 1.0F
                || eventType == EVENT_IN_WATER
                || event->GetEventPriority() == 71
                || eventType == EVENT_STUCK_IN_AIR
                )
            {
                float fBlendDelta = -2.0F;
                if (eventType == EVENT_IN_WATER || eventType == EVENT_STUCK_IN_AIR)
                    fBlendDelta = -8.0F;

                if (pFallAnim)
                    pFallAnim->m_BlendDelta = fBlendDelta;

                if (m_pAnim)
                {
                    m_pAnim->m_BlendDelta = fBlendDelta;
                    m_pAnim->SetFinishCallback(CDefaultAnimCallback::DefaultAnimCB, nullptr);
                }

                m_pAnim = nullptr;
                m_bIsFinished = true;
                m_nCurrentDownTime = 0;

                return true;
            }
        }
    }

    return false;
}

// 0x67CA40
bool CTaskSimpleFall::StartAnim(CPed* ped)
{
    FA156("CTaskSimpleFall::StartAnim");
    if (ped->m_pAttachedTo)
        return false;

    if (m_nAnimId == ANIM_ID_NO_ANIMATION_SET)
    {
        m_pAnim = RpAnimBlendClumpGetAssociation(ped->GetRpClump(), ANIM_ID_BIKE_FALL_OFF);
        if (!m_pAnim)
            m_pAnim = RpAnimBlendClumpGetAssociation(ped->GetRpClump(), ANIM_ID_BIKE_FALLR);

        if (m_pAnim)
            m_pAnim->SetFinishCallback(CTaskSimpleFall::FinishFallAnimCB, this);
    }
    else
    {
        m_pAnim = RpAnimBlendClumpGetAssociation(ped->GetRpClump(), m_nAnimId);
        if (m_pAnim)
        {
            FA156_BRANCH("StartAnim: anim exists -> Start(0)+SetBlend(0,8)");
            m_pAnim->Start(0.0F);
            m_pAnim->SetBlend(0.0F, 8.0F);
            m_pAnim->m_Flags |= ANIMATION_IS_BLEND_AUTO_REMOVE;
            m_pAnim->m_Flags &= ~ANIMATION_IS_FINISH_AUTO_REMOVE;
            m_pAnim->SetFinishCallback(CTaskSimpleFall::FinishFallAnimCB, this);
        }
        else
        {
            FA156_BRANCH("StartAnim: no anim -> BlendAnimation(group,id,8)");
            m_pAnim = CAnimManager::BlendAnimation(ped->GetRpClump(), m_nAnimGroup, m_nAnimId, 8.0F);
            m_pAnim->m_Flags |= ANIMATION_IS_BLEND_AUTO_REMOVE;
            m_pAnim->m_Flags &= ~ANIMATION_IS_FINISH_AUTO_REMOVE;
            m_pAnim->SetFinishCallback(CTaskSimpleFall::FinishFallAnimCB, this);
            if (m_nAnimId == ANIM_ID_BIKE_FALLR)
                m_pAnim->SetCurrentTime(0.4F);
        }
    }

    return true;
}

// 0x6784C0
void CTaskSimpleFall::ProcessFall(CPed* ped)
{
    FA156("CTaskSimpleFall::ProcessFall");
    if (ped->IsPlayer()
        && (ped->bKnockedUpIntoAir || ped->bKnockedOffBike)
        && !ped->bIsStanding
        )
    {
        CAnimBlendAssociation* anim;
        auto pFirstAnim = RpAnimBlendClumpGetFirstAssociation(ped->GetRpClump(), ANIMATION_IS_PARTIAL);

        if (pFirstAnim && (pFirstAnim->m_AnimId == ANIM_ID_FALL_BACK || pFirstAnim->m_AnimId == ANIM_ID_FALL_FRONT))
            anim = pFirstAnim;
        else
            anim = RpAnimBlendClumpGetAssociation(ped->GetRpClump(), ANIM_ID_FALL_BACK);

        if (!anim)
            anim = RpAnimBlendClumpGetAssociation(ped->GetRpClump(), ANIM_ID_FALL_FRONT);

        if (anim)
        {
            if (anim->m_BlendAmount > 0.3F
                && anim->m_BlendDelta >= 0.0F
                && anim->m_CurrentTime > 0.667F
                && anim->m_CurrentTime - anim->m_TimeStep <= 0.667F
                )
            {
                FA156_BRANCH("A: player knocked up, not standing, fall anim crossed 0.667 -> anim->Start(0)");
                anim->Start(0.0F);
            }
            else {
                FA156_BRANCH("A: player knocked up, not standing, fall anim found, no restart");
            }
        }
        else
        {
            FA156_BRANCH("A: player knocked up, not standing, no FALL_BACK/FRONT anim");
            if (pFirstAnim && pFirstAnim->m_CurrentTime > pFirstAnim->m_BlendHier->m_fTotalTime * 0.8F)
                CAnimManager::BlendAnimation(ped->GetRpClump(), ANIM_GROUP_DEFAULT, pFirstAnim->m_Flags & ANIMATION_IS_FRONT ? ANIM_ID_FALL_FRONT : ANIM_ID_FALL_BACK, 8.0F);
        }
    }
    else if ((ped->bKnockedUpIntoAir || ped->bKnockedOffBike)
        && ped->bIsStanding
        && !ped->bWasStanding)
    {
        auto anim = RpAnimBlendClumpGetAssociation(ped->GetRpClump(), ANIM_ID_FALL_BACK);
        if (!anim)
            anim = RpAnimBlendClumpGetAssociation(ped->GetRpClump(), ANIM_ID_FALL_FRONT);

        if (anim)
        {
            FA156_BRANCH("B: knocked up, landed (standing, !wasStanding), anim found -> bKnockedUpIntoAir=0, m_Speed=3.0");
#ifdef NOTSA_STATEHASH
            {
                const notsa::rr::Fa156AssocScope fa156s("CTaskSimpleFall::ProcessFall m_Speed=3.0", anim, 3.0F); // BOOTLOG156 (log only): the row is written after the store below (scope ends at the closing brace)
                ped->bKnockedUpIntoAir = false;
                anim->m_Speed = 3.0F;
            }
#else
            ped->bKnockedUpIntoAir = false;
            anim->m_Speed = 3.0F;
#endif
        }
        else
        {
            FA156_BRANCH("B: knocked up, landed, no FALL_BACK/FRONT anim");
            auto firstAnim = RpAnimBlendClumpGetFirstAssociation(ped->GetRpClump(), ANIMATION_IS_PARTIAL);
            if (firstAnim && !(firstAnim->m_Flags & ANIMATION_IS_PLAYING))
                ped->bKnockedUpIntoAir = false;
        }
    }
}

// 0x6786B0
void CTaskSimpleFall::FinishFallAnimCB(CAnimBlendAssociation* anim, void* data)
{
    CTaskSimpleFall* task = reinterpret_cast<CTaskSimpleFall*>(data);
    task->m_pAnim = nullptr;
    task->m_bIsFinished = true;
}

