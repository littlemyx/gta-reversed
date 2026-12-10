#include "StdInc.h"
#include "TaskSimpleGunControl.h"
#include "TaskSimpleUseGun.h"
#include "TaskSimpleDuck.h"
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#endif

void CTaskSimpleGunControl::InjectHooks() {
    RH_ScopedVirtualClass(CTaskSimpleGunControl, 0x86d76c, 9);
    RH_ScopedCategory("Tasks/TaskTypes");

    RH_ScopedInstall(Constructor, 0x61F3F0);

    RH_ScopedInstall(Destructor, 0x61F4D0);

    RH_ScopedVMTInstall(Clone, 0x622FB0);
    RH_ScopedVMTInstall(GetTaskType, 0x61F4C0);
    RH_ScopedVMTInstall(MakeAbortable, 0x61F530);
    RH_ScopedVMTInstall(ProcessPed, 0x625270);
}

// Not the actual ctor used originally
// because that took pointers instead for the CVector's, but that's stupid, because
// they just 0 inited it otherwise, thus we can just default init the args
// instead of passing nullptr, and it's going to be the same effect.
// so, tldr, instead of `nullptr` for the CVector&'s pass in `{}`
CTaskSimpleGunControl::CTaskSimpleGunControl(CEntity* targetEntity, CVector const& targetPos, CVector const& moveTarget, eGunCommand firingTask, int16 burstAmmoCnt, int32 leisureDurMs) :
    m_targetPos{targetPos},
    m_moveTarget{moveTarget},
    m_targetEntity{targetEntity},
    m_leisureDurMs{leisureDurMs},
    m_firingTask{firingTask},
    m_burstAmmoCnt{burstAmmoCnt},
    m_attackIntervalMult{1.f}
{
    CEntity::SafeRegisterRef(m_targetEntity);
#ifdef NOTSA_STATEHASH
    // BOOTLOG121 (log only, pure reads): every CTaskSimpleGunControl creation, no REC filter
    notsa::rr::BootLog121Row(notsa::rr::BL121_GUNCTL, "gc.new", m_targetEntity, "this,firingTask,burst,leisure,tx,ty,tz,mx,my,mz", { (const void*)this, (int)m_firingTask, (int)m_burstAmmoCnt, m_leisureDurMs,
        m_targetPos.x, m_targetPos.y, m_targetPos.z, m_moveTarget.x, m_moveTarget.y, m_moveTarget.z }, true, true);
#endif
}

CTaskSimpleGunControl::CTaskSimpleGunControl(const CTaskSimpleGunControl& o) :
    CTaskSimpleGunControl{o.m_targetEntity, o.m_targetPos, o.m_moveTarget, o.m_firingTask, o.m_burstAmmoCnt, o.m_leisureDurMs}
{
    m_aimImmidiately = o.m_aimImmidiately;
}

// 0x61F4D0
CTaskSimpleGunControl::~CTaskSimpleGunControl() {
    CEntity::SafeCleanUpRef(m_targetEntity);
}

// 0x61F530
bool CTaskSimpleGunControl::MakeAbortable(CPed* ped, eAbortPriority priority, CEvent const* event) {
    const auto urgent = priority == ABORT_PRIORITY_URGENT;

    if (urgent && event) {
        if (event->GetEventPriority() < 22) {
            return false;
        }

        switch (event->GetEventType()) {
        case EVENT_VEHICLE_COLLISION:
        case EVENT_PED_COLLISION_WITH_PED:
        case EVENT_PED_COLLISION_WITH_PLAYER:
        case EVENT_PLAYER_COLLISION_WITH_PED:
        case EVENT_OBJECT_COLLISION:
        case EVENT_BUILDING_COLLISION:
            return false;
        default:
            break;
        }
        
    }

    if (const auto useGun = ped->GetIntelligence()->GetTaskUseGun()) {
        useGun->m_CountDownFrames = urgent ? 2 : 10;
        useGun->m_HasFiredGun = false;
    }

    ForceStopDuckingMove(ped);

    return true;
}

// 0x625270
bool CTaskSimpleGunControl::ProcessPed(CPed* ped) {
#ifdef NOTSA_STATEHASH
    // BOOTLOG121 (log only, pure reads): m11 ped slot 38, GunControl + UseGun child + weapon after every ProcessPed
    if (!notsa::rr::BootLog121PedSlot(ped, 38)) {
        return ProcessPedImpl(ped);
    }
    static std::vector<const void*> s_first121;
    if (std::find(s_first121.begin(), s_first121.end(), (const void*)this) == s_first121.end() && notsa::rr::BootLog121On(notsa::rr::BL121_GUNCTL, true)) {
        s_first121.push_back(this);
        char ch[600]; notsa::rr::BootLog121Chains(ped, ch, sizeof ch);
        notsa::rr::BootLog121Row(notsa::rr::BL121_GUNCTL, "gc.first", ped, "this,firingTask,burst,leisure,nextAtk,finished,tgt", { (const void*)this, (int)m_firingTask, (int)m_burstAmmoCnt, m_leisureDurMs, m_nextAtkTimeMs, m_isFinished ? 1 : 0, (const void*)m_targetEntity }, true, true, ch);
    }
    if (!notsa::rr::BootLog121On(notsa::rr::BL121_GUNCTL)) {
        return ProcessPedImpl(ped);
    }
    const int      leisure0 = m_leisureDurMs;
    const int      firing0  = (int)m_firingTask;
    const unsigned next0    = m_nextAtkTimeMs;
    const int      fin0     = m_isFinished ? 1 : 0;
    const int      burst0   = (int)m_burstAmmoCnt;
    const bool     ret      = ProcessPedImpl(ped);
    auto* const    ug       = ped->GetIntelligence()->GetTaskUseGun();
    const auto&    w        = ped->GetActiveWeapon();
    char ch[600]; notsa::rr::BootLog121Chains(ped, ch, sizeof ch);
    notsa::rr::BootLog121Row(notsa::rr::BL121_GUNCTL, "gc.proc", ped,
        "this,ret,leisureIn,leisure,firingIn,firing,burstIn,burst,nextAtkIn,nextAtk,finIn,fin,first,los,aimImm,tsMs,prevMs,ug,ugFin,ugHasFired,ugLast,ugNext,ugCountDown,ugBurstLen,ugBurstShots,ugInCtl,ugRHand,ugLHand,wType,wState,wClip,wTotal,wNextShot",
        { (const void*)this, ret ? 1 : 0, leisure0, m_leisureDurMs, firing0, (int)m_firingTask, burst0, (int)m_burstAmmoCnt, next0, m_nextAtkTimeMs, fin0, m_isFinished ? 1 : 0, m_isFirstTime ? 1 : 0, m_isLOSBlocked ? 1 : 0, m_aimImmidiately ? 1 : 0,
          (float)CTimer::GetTimeStepInMS(), (unsigned)CTimer::GetPreviousTimeInMS(),
          (const void*)ug, ug ? (int)ug->m_IsFinished : -1, ug ? (int)ug->m_HasFiredGun : -1, ug ? (int)ug->m_LastCmd : -1, ug ? (int)ug->m_NextCmd : -1, ug ? (int)ug->m_CountDownFrames : -1, ug ? (int)ug->m_BurstLength : -1, ug ? (int)ug->m_BurstShots : -1,
          ug ? (int)ug->m_IsInControl : -1, ug ? (int)ug->m_IsFiringGunRightHandThisFrame : -1, ug ? (int)ug->m_IsFiringGunLeftHandThisFrame : -1,
          (int)w.m_Type, (int)w.m_State, (unsigned)w.m_AmmoInClip, (unsigned)w.m_TotalAmmo, (unsigned)w.m_TimeForNextShotMs },
        false, false, ch);
    return ret;
}

bool CTaskSimpleGunControl::ProcessPedImpl(CPed* ped) {
#endif
    if (m_isFinished) {
        if (const auto useGun = ped->GetIntelligence()->GetTaskUseGun()) {
            useGun->m_CountDownFrames = std::min<uint8>(useGun->m_CountDownFrames, 4u);
            useGun->m_HasFiredGun = false;
        }
        ForceStopDuckingMove(ped);      
        return true;
    }

    ped->SetMoveState(PEDMOVE_STILL); // 0x6252BB

    switch (m_firingTask) {
    case eGunCommand::END_LEISURE:
    case eGunCommand::END_NOW:
        break;

    default: {
        if (const auto attackTask = ped->GetTaskManager().GetTaskSecondary(TASK_SECONDARY_ATTACK)) {
            if (const auto useGun = notsa::dyn_cast_if_present<CTaskSimpleUseGun>(attackTask)) { // Inverted
                if (m_isFirstTime) {
                    m_nextAtkTimeMs = 0;
                    m_isFirstTime = false;
                    useGun->Reset(ped, m_targetEntity, m_targetPos, eGunCommand::AIM, m_burstAmmoCnt);
                }
            } else {
                attackTask->MakeAbortable(ped);
                return false;
            }
        } else {
            const auto useGun = new CTaskSimpleUseGun{
                m_targetEntity,
                m_targetPos,
                eGunCommand::AIM,
                (uint16)m_burstAmmoCnt,
                m_aimImmidiately
            };
            ped->GetTaskManager().SetTaskSecondary(useGun, TASK_SECONDARY_ATTACK);
            m_aimImmidiately = false;
            m_nextAtkTimeMs = 0;
            m_isFirstTime = false;
        }
        break;
    }
    }

    const auto useGunTask = ped->GetIntelligence()->GetTaskUseGun();

    // 0x62542B: only gang types 7..15 (GANG10 is excluded in the exe), or a standing cop (move + swim move state STILL) whose gun aims with an arm
    if (const auto pt = ped->m_nPedType; (pt >= PED_TYPE_GANG1 && pt <= PED_TYPE_GANG9) || [&]{
        if (pt != PED_TYPE_COP || ped->m_nMoveState != PEDMOVE_STILL || ped->m_nSwimmingMoveState != PEDMOVE_STILL) {
            return false;
        }
        if (!useGunTask) { // 0x625450
            return false;
        }
        const auto wi = useGunTask->m_WeaponInfo;
        return wi && wi->flags.bAimWithArm;
    }()) {
        // 0x62546E
        const auto anim = RpAnimBlendClumpGetAssociation(ped->GetRpClump(), ANIM_ID_GANG_GUNSTAND);
        if (!anim || (anim->m_BlendAmount < 1.f && anim->m_BlendDelta <= 0.f)) {
            CAnimManager::BlendAnimation(ped->GetRpClump(), ANIM_GROUP_DEFAULT, ANIM_ID_GANG_GUNSTAND, 4.f); // 0x625495: blend 4.0
        }
    }

    // 0x6254B3
    if (useGunTask) {
        m_isLOSBlocked = useGunTask->m_IsLOSBlocked;
    }

    const auto& winfo = [&, this] {
        if (!useGunTask || !useGunTask->m_WeaponInfo) {
            return ped->GetActiveWeapon().GetWeaponInfo(ped);
        }
        return *useGunTask->m_WeaponInfo;
    }();

    // Calculate next gun command
    auto [nextGunCmd, dontCheckLeisureDur] = [&, this]() -> std::pair<eGunCommand, bool> {
        using enum eGunCommand;

        if (ped->GetActiveWeapon().m_State == WEAPONSTATE_RELOADING && winfo.flags.bReload) {
            return { RELOAD, false }; // 0x625517
        }

        switch (m_firingTask) {
        case NONE:
            return { AIM, false };
        case AIM: {
            if (!m_nextAtkTimeMs) {
                return { FIREBURST, false };
            }
            return { AIM, true };
        }
        case FIRE:
            return { m_nextAtkTimeMs ? AIM : FIREBURST, false }; // Inverted ternary

        case FIREBURST: {
            if (CTimer::GetTimeInMS() < m_nextAtkTimeMs) {
                if (m_nextAtkTimeMs == (uint32)-1) { // 0x625600
                    if (useGunTask && (eGunCommand)useGunTask->m_LastCmd != FIREBURST) {
                        m_nextAtkTimeMs = 0;
                    }
                }
                return { AIM, false };
            }


            m_nextAtkTimeMs = (uint32)-1;
            m_burstAmmoCnt = winfo.m_nAmmoClip;
            if (m_burstAmmoCnt > 1) {
                if (ped->m_nWeaponShootingRate < 100u) {
                    m_burstAmmoCnt = std::min((int16)(4 * ped->m_nWeaponShootingRate / 30), m_burstAmmoCnt);
                    // 0x6255A8: the exe's max() evaluates the random call twice when the first value is >= 1, and stores the second result
                    if (m_burstAmmoCnt - CGeneral::GetRandomNumberInRange(0, 2) < 1) {
                        m_burstAmmoCnt = 1;
                    } else {
                        m_burstAmmoCnt = (int16)(m_burstAmmoCnt - CGeneral::GetRandomNumberInRange(0, 2));
                    }
                }
            }

            if (useGunTask) {
                useGunTask->m_BurstLength = m_burstAmmoCnt;
            }

            return { FIREBURST, false };
        }
        case RELOAD: {
            if (!useGunTask || (eGunCommand)useGunTask->m_LastCmd != RELOAD) {
                return { FIREBURST, false };
            }
            m_firingTask = END_LEISURE;
            return { END_LEISURE, false };
        }
        case PISTOLWHIP:
            return { FIREBURST, false };
        case END_LEISURE:
            return { END_LEISURE, true };
        default: // UNKNOWN, END_NOW: the exe's jump table has no entry, the initial NONE is kept
            return { NONE, false };
        }
    }();

    if (m_leisureDurMs >= 0) {
        m_leisureDurMs = std::max(m_leisureDurMs - NOTSA_FTOL(int32, CTimer::GetTimeStepInMS()), 0);
    }

    if (dontCheckLeisureDur || !m_leisureDurMs) { // 0x625681
        using enum eGunCommand;

        // 0x62568E
        if (!useGunTask || (m_firingTask == END_LEISURE && useGunTask->m_IsFinished)) {
            m_isFinished = true;
        } else if (useGunTask->m_HasFiredGun) {
            switch ((eGunCommand)useGunTask->m_LastCmd) {
            case FIRE:
            case FIREBURST:
                break;
            default:
                useGunTask->m_CountDownFrames = 2;
                useGunTask->m_HasFiredGun     = false;
                m_isFinished                  = true;
                break;
            }
        }

        if (m_isFinished) {
            ForceStopDuckingMove(ped);
            return true;
        }

        if (!m_leisureDurMs && useGunTask) {
            m_firingTask = END_LEISURE;
            useGunTask->ControlGun(ped, m_targetEntity, END_LEISURE);
        }
    }

    // Calculate next attack time - 0x625719
    if (!m_nextAtkTimeMs) {
        float period = (float)(winfo.m_nWeaponFire == eWeaponFire::WEAPON_FIRE_PROJECTILE
            ? DEFAULT_GUN_ATTACK_PERIOD * 2
            : DEFAULT_GUN_ATTACK_PERIOD);

        period *= CGeneral::GetRandomNumberInRange(0.75f, 1.25f);
        period /= (float)ped->m_nWeaponShootingRate * m_attackIntervalMult * 0.04f;

        m_nextAtkTimeMs = CTimer::GetTimeInMS() + NOTSA_FTOL(uint32, period);
    }

    bool isRightArmBlockedForPistolWhip{};
    std::tie(nextGunCmd, isRightArmBlockedForPistolWhip) = [&, this]() -> std::tuple<eGunCommand, bool> {
        if (nextGunCmd == eGunCommand::FIREBURST && CTaskSimpleUseGun::RequirePistolWhip(ped, m_targetEntity)) { // 0x6257A1 
            return { eGunCommand::PISTOLWHIP, false };
        } else if (ped->IsRightArmBlockedNow()) { // 0x6257E2
            return { eGunCommand::AIM, true };
        }
        return { nextGunCmd, false };
    }();

    if (useGunTask) {
        useGunTask->ControlGun(ped, m_targetEntity, nextGunCmd);
    }

    CVector pedToTarget{};
    if (!GetPedToTarget(ped, pedToTarget)) {
        return false;
    }

    ped->m_fAimingRotation = pedToTarget.Heading();

    // 0x6258D2: the squared magnitude is summed z, x, y in the exe
    const auto distSq = sq(pedToTarget.z) + sq(pedToTarget.x) + sq(pedToTarget.y);

    // 0x6258FF: moves when the right arm is blocked, or when near and (not firing a burst or the weapon can move-fire); never while staying in place
    if (useGunTask
        && (isRightArmBlockedForPistolWhip || (distSq < 6.f && ((eGunCommand)useGunTask->m_LastCmd != eGunCommand::FIREBURST || winfo.flags.bMoveFire)))
        && !ped->bStayInSamePlace
    ) {
        useGunTask->ControlGunMove({ 0.f, 1.f });
    } else if (m_targetEntity) {
        if (!ped->bIgnoreWeaponRange) {
            if (distSq > sq(winfo.m_fWeaponRange)) {
                m_leisureDurMs = 0;
            }
        }
    }

    return false;
}

void CTaskSimpleGunControl::ForceStopDuckingMove(CPed* const ped) {
    if (ped->bIsDucking) {
        if (const auto duck = ped->GetIntelligence()->GetTaskDuck()) {
            duck->ForceStopMove();
        }
    }
}

bool CTaskSimpleGunControl::GetPedToTarget(const CPed* ped, CVector& out) {
    if (m_targetEntity) {
        out = m_targetEntity->GetPosition() - ped->GetPosition();
        return true;
    }

    if (!CVector2D{ m_targetPos }.IsZero()) {
        out = m_targetPos - ped->GetPosition();
        return true;
    }
     
    return false;
}
