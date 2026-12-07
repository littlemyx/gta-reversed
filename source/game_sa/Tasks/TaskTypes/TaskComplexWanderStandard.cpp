#include "StdInc.h"

#include "TaskComplexWanderStandard.h"

#include "EventChatPartner.h"
#include "EventSexyVehicle.h"
#include "EventAcquaintancePedDislike.h"
#include "PedGroups.h"
#include "SurfaceInfos_c.h"
#include "GameLogic.h"
#include "Streaming.h"
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#define CH69D(v) (unsigned long long)std::bit_cast<uint64_t>((double)(v)), (double)(v)
#endif

void CTaskComplexWanderStandard::InjectHooks() {
    RH_ScopedVirtualClass(CTaskComplexWanderStandard, 0x85A200, 15);
    RH_ScopedCategory("Tasks/TaskTypes");

    RH_ScopedInstall(WillChat, 0x66AED0);
    RH_ScopedInstall(SetNextMinScanTime, 0x66AF60);
    RH_ScopedInstall(LookForSexyCars, 0x66AFD0);
    RH_ScopedInstall(LookForChatPartners, 0x66FDA0);
    RH_ScopedInstall(LookForGangMembers, 0x670100);
}

// 0x48E4F0
CTaskComplexWanderStandard::CTaskComplexWanderStandard(eMoveState MoveState, uint8 Dir, bool bWanderSensibly) :
    CTaskComplexWander(MoveState, Dir, bWanderSensibly),
    m_nMinNextScanTime{ 0 }
{
}

// 0x672600
void CTaskComplexWanderStandard::ScanForStuff(CPed* ped) {
#ifdef NOTSA_STATEHASH
    const bool ch69 = notsa::rr::Ch69Want(ped);
    if (ch69) {
        notsa::rr::BootLog69(ped, "S", "minNext=%u started=%d stopped=%d tstart=%u interval=%u wanderType=%d moveState=%d", (unsigned)m_nMinNextScanTime, (int)m_TaskTimer.m_bStarted,
            (int)m_TaskTimer.m_bStopped, (unsigned)m_TaskTimer.m_nStartTime, (unsigned)m_TaskTimer.m_nInterval, (int)GetWanderType(), (int)m_nMoveState);
    }
#endif
    if (!m_TaskTimer.m_bStarted) {
        m_TaskTimer.m_nStartTime = CTimer::GetTimeInMS();
        m_TaskTimer.m_nInterval = 50;
        m_TaskTimer.m_bStarted = true;
    }

    if (CTimer::GetTimeInMS() < m_nMinNextScanTime)
        return;

    if (m_TaskTimer.m_bStarted) { // V547 Expression 'm_TaskTimer.m_bStarted' is always true.
        if (m_TaskTimer.m_bStopped) {
            m_TaskTimer.m_nStartTime = CTimer::GetTimeInMS();
            m_TaskTimer.m_bStopped = false;
        }

        if (CTimer::GetTimeInMS() >= m_TaskTimer.m_nStartTime + m_TaskTimer.m_nInterval) {
            m_TaskTimer.m_nInterval = 50;
            m_TaskTimer.m_nStartTime = CTimer::GetTimeInMS();
            m_TaskTimer.m_bStarted = true;
#ifdef NOTSA_STATEHASH
            if (ch69) {
                notsa::rr::BootLog69(ped, "F", "scanner=%d", (int)std::count_if(std::begin(ped->GetIntelligence()->m_pedScanner.m_apEntities), std::end(ped->GetIntelligence()->m_pedScanner.m_apEntities), [](auto* e) { return e != nullptr; }));
            }
#endif
            if (!LookForGangMembers(ped) && !LookForChatPartners(ped)) {
                CTaskComplexWanderStandard::LookForSexyCars(ped);
            }
        }
    }
}

// 0x66AED0
bool CTaskComplexWanderStandard::WillChat(const CPed& first, const CPed& second) {
    if (first.m_nPedType == PED_TYPE_CRIMINAL || second.m_nPedType == PED_TYPE_CRIMINAL) {
        return false;
    }
    if (first.m_nPedType == PED_TYPE_COP || second.m_nPedType == PED_TYPE_COP) {
        return false;
    }
    if (first.IsPlayer() || second.IsPlayer()) {
        return false;
    }
    if (IsPedTypeGang(first.m_nPedType) || IsPedTypeGang(second.m_nPedType)) { // 0x5FE9C0
        return false;
    }
    return CPedIntelligence::AreFriends(first, second);
}

// 0x66AF60
void CTaskComplexWanderStandard::SetNextMinScanTime(CPed* ped) {
    auto& taskMgr = ped->GetIntelligence()->GetTaskManager();

    const auto active = taskMgr.GetActiveTask();
    if (!active) {
        return;
    }
    if (active->GetTaskType() != GetTaskType()) {
        return;
    }
    if (static_cast<CTaskComplexWander*>(active)->GetWanderType() != GetWanderType()) {
        return;
    }

    static_cast<CTaskComplexWanderStandard*>(taskMgr.GetActiveTask())->m_nMinNextScanTime = CTimer::GetTimeInMS() + 100'000;
}

// 0x66AFD0
bool CTaskComplexWanderStandard::LookForSexyCars(CPed* ped) {
    const auto& pedPos = ped->GetPosition();

    for (auto* const entity : ped->GetIntelligence()->m_vehicleScanner.m_apEntities) {
        auto* const veh = static_cast<CVehicle*>(entity);
        if (!veh || veh == ped->m_pVehicle) {
            continue;
        }
        if (veh->m_pHandlingData->m_nMonetaryValue <= 40'000u) {
            continue;
        }
        if (!(veh->m_fHealth > 500.0f)) { // 0x858B58
            continue;
        }

        // Original keeps these on the x87 stack (extended precision)
        const auto&  vehPos = veh->GetPosition();
        const x87d dx     = (x87d)vehPos.x - (x87d)pedPos.x;
        const x87d dy     = (x87d)vehPos.y - (x87d)pedPos.y;
        const x87d dz     = (x87d)vehPos.z - (x87d)pedPos.z;

        constexpr float RANGE = 5.0f; // 0x86FCD8
        if (!((dz * dz + dy * dy) + dx * dx < (x87d)RANGE * (x87d)RANGE)) {
            continue;
        }
        const auto& pedFwd = ped->GetForward(); // NOTE: the original reads the matrix only here
        if (!((dz * pedFwd.z + dy * pedFwd.y) + dx * pedFwd.x > 0.0)) { // 0x858B50
            continue;
        }
        if (!CWorld::GetIsLineOfSightClear(pedPos, vehPos, true, false, false, true, false, false, false)) {
            continue;
        }

        CEventSexyVehicle event{veh};
        ped->GetIntelligence()->m_eventGroup.Add(&event, false);
        SetNextMinScanTime(ped);
        return true;
    }
    return false;
}

// 0x66FDA0
bool CTaskComplexWanderStandard::LookForChatPartners(CPed* ped) {
#ifdef NOTSA_STATEHASH
    // Log only: the exit stage below repeats the checks of this function with pure reads (IsVeryBusy is inlined to keep its own logs out)
    const bool ch69 = notsa::rr::Ch69Want(ped);
    if (ch69) {
        const auto* const pp = CWorld::Players[CWorld::PlayerInFocus].m_pPed;
        const auto* const pv = pp->m_pVehicle;
        const bool inVeh = pp->bInVehicle && pv;
        x87d sp2 = 0;
        if (inVeh) { const auto& ms = pv->m_vecMoveSpeed; sp2 = ((x87d)ms.x * ms.x + (x87d)ms.y * ms.y) + (x87d)ms.z * ms.z; }
        const bool pav = g_surfaceInfos.IsPavement(ped->m_nContactSurface);
        const bool busy = CRenderer::m_loadingPriority || CStreaming::ms_numModelsRequested > 5;
        const bool riots = CGameLogic::LaRiotsActiveHere();
        const char* const st = !pav ? "surface" : (int)m_nMoveState > PEDMOVE_WALK ? "moveState" : inVeh && sp2 > std::bit_cast<float>(0x3D23D70Bu) ? "playerVeh" : busy ? "veryBusy" : riots ? "laRiots" : "scan";
        int n = 0;
        for (auto* const e : ped->GetIntelligence()->m_pedScanner.m_apEntities) { n += e != nullptr; }
        notsa::rr::BootLog69(ped, "L", "surface=%d pav=%d moveState=%d playerInVeh=%d speed2=%016llx/%.17g busy=%d riots=%d cands=%d minNext=%u stage=%s", (int)ped->m_nContactSurface, (int)pav,
            (int)m_nMoveState, (int)inVeh, CH69D(sp2), (int)busy, (int)riots, n, (unsigned)m_nMinNextScanTime, st);
    }
    int ch69Idx = -1;
#endif
    if (!g_surfaceInfos.IsPavement(ped->m_nContactSurface)) {
        return false;
    }
    if ((int32)m_nMoveState > PEDMOVE_WALK) {
        return false;
    }
    {
        const auto* const playerPed = CWorld::Players[CWorld::PlayerInFocus].m_pPed;
        const auto* const playerVeh = playerPed->m_pVehicle;
        if (playerPed->bInVehicle && playerVeh) {
            const auto& ms = playerVeh->m_vecMoveSpeed;
            // x87: (x^2 + y^2) + z^2 in extended precision; fails only if strictly greater
            const x87d speed2 = ((x87d)ms.x * ms.x + (x87d)ms.y * ms.y) + (x87d)ms.z * ms.z;
            if (speed2 > std::bit_cast<float>(0x3D23D70Bu)) { // 0x66FE2B: float at 0x863244, one ulp above 0.04f
                return false;
            }
        }
    }
    if (CStreaming::IsVeryBusy()) {
        return false;
    }
    if (CGameLogic::LaRiotsActiveHere()) {
        return false;
    }

    const auto& pedPos = ped->GetPosition();
    for (auto* const partner : ped->GetIntelligence()->m_pedScanner.m_apEntities) {
        auto* const other = static_cast<CPed*>(partner);
#ifdef NOTSA_STATEHASH
        ++ch69Idx;
#endif
        if (!other) {
            continue;
        }
#ifdef NOTSA_STATEHASH
        if (ch69) {
            auto* const pi = ped->GetIntelligence(); auto* const oi = other->GetIntelligence();
            const bool pav = g_surfaceInfos.IsPavement(other->m_nContactSurface);
            const auto act = oi->GetTaskManager().GetActiveTask();
            const int actType = act ? (int)act->GetTaskType() : -1;
            const bool chP = pi->FindTaskByType(TASK_COMPLEX_PARTNER_CHAT) != nullptr, chO = oi->FindTaskByType(TASK_COMPLEX_PARTNER_CHAT) != nullptr;
            const bool evP = pi->m_eventGroup.GetEventOfType(EVENT_CHAT_PARTNER) != nullptr, evO = oi->m_eventGroup.GetEventOfType(EVENT_CHAT_PARTNER) != nullptr;
            const bool cpP = pi->FindTaskByType(TASK_COMPLEX_BE_IN_COUPLE) != nullptr, cpO = oi->FindTaskByType(TASK_COMPLEX_BE_IN_COUPLE) != nullptr;
            const bool will = WillChat(*ped, *other);
            const bool friends = CPedIntelligence::AreFriends(*ped, *other);
            const CVector d = other->GetPosition() - ped->GetPosition();
            const x87d dsq = ((x87d)d.x * d.x + (x87d)d.y * d.y) + (x87d)d.z * d.z;
            const auto& pf = ped->GetForward(); const auto& of = other->GetForward();
            const x87d dotP = (x87d)d.y * pf.y + (x87d)d.z * pf.z + (x87d)d.x * pf.x;
            const x87d dotO = (x87d)d.y * of.y + (x87d)d.z * of.z + (x87d)d.x * of.x;
            const char* const st = !pav ? "surface" : !act ? "noActive" : actType != (int)GetTaskType() ? "taskType" : chP || chO ? "chatTask" : evP || evO ? "chatEvent" : cpP || cpO ? "couple"
                : !will ? "willChat" : !(dsq < (x87d)10.0f * (x87d)10.0f) ? "dist" : !(dotP > 0.0) ? "dotPed" : !(dotO < 0.0) ? "dotOther" : "toLos";
            notsa::rr::BootLog69(ped, "C", "i=%d other=%d omodel=%d osurface=%d opav=%d otask=%d mytask=%d chatTask=%d,%d chatEv=%d,%d couple=%d,%d willChat=%d friends=%d ptype=%d,%d "
                "distSq=%016llx/%.17g dotPed=%016llx/%.17g dotOther=%016llx/%.17g stage=%s", ch69Idx, notsa::rr::Ch69Slot(other), (int)other->m_nModelIndex, (int)other->m_nContactSurface, (int)pav,
                actType, (int)GetTaskType(), (int)chP, (int)chO, (int)evP, (int)evO, (int)cpP, (int)cpO, (int)will, (int)friends, (int)ped->m_nPedType, (int)other->m_nPedType,
                CH69D(dsq), CH69D(dotP), CH69D(dotO), st);
        }
#endif
        if (!g_surfaceInfos.IsPavement(other->m_nContactSurface)) {
            continue;
        }
        const auto otherActive = other->GetIntelligence()->GetTaskManager().GetActiveTask();
        if (!otherActive) {
            continue;
        }
        if (otherActive->GetTaskType() != GetTaskType()) {
            continue;
        }
        if (ped->GetIntelligence()->FindTaskByType(TASK_COMPLEX_PARTNER_CHAT)
            || other->GetIntelligence()->FindTaskByType(TASK_COMPLEX_PARTNER_CHAT)) {
            continue;
        }
        if (ped->GetIntelligence()->m_eventGroup.GetEventOfType(EVENT_CHAT_PARTNER)
            || other->GetIntelligence()->m_eventGroup.GetEventOfType(EVENT_CHAT_PARTNER)) {
            continue;
        }
        if (ped->GetIntelligence()->FindTaskByType(TASK_COMPLEX_BE_IN_COUPLE)
            || other->GetIntelligence()->FindTaskByType(TASK_COMPLEX_BE_IN_COUPLE)) {
            continue;
        }
        if (!WillChat(*ped, *other)) {
            continue;
        }

        const auto& otherPos = other->GetPosition();
        const CVector diff   = otherPos - pedPos; // 0x40FE00
        // 0x406DA0 (extended precision: (x^2 + y^2) + z^2)
        const x87d distSq = ((x87d)diff.x * diff.x + (x87d)diff.y * diff.y) + (x87d)diff.z * diff.z;
        constexpr float RANGE = 10.0f; // 0x86FCD4
        if (!(distSq < (x87d)RANGE * (x87d)RANGE)) {
            continue;
        }

        // Ped must be facing the partner, and the partner must be facing the ped
        const auto& pedFwd   = ped->GetForward();
        const auto& otherFwd = other->GetForward();
        if (!((x87d)diff.y * pedFwd.y + (x87d)diff.z * pedFwd.z + (x87d)diff.x * pedFwd.x > 0.0)) { // 0x858B50
            continue;
        }
        if (!((x87d)diff.y * otherFwd.y + (x87d)diff.z * otherFwd.z + (x87d)diff.x * otherFwd.x < 0.0)) {
            continue;
        }
#ifdef NOTSA_STATEHASH
        const notsa::rr::Los70Scope los70(ped, other, pedPos, otherPos); // BOOTLOG70 (log only): rows of the LOS test below
#endif
        if (!CWorld::GetIsLineOfSightClear(pedPos, otherPos, true, false, false, true, false, false, false)) {
            continue;
        }

#ifdef NOTSA_STATEHASH
        if (ch69) {
            notsa::rr::BootLog69(ped, "E", "i=%d other=%d los=1 chat events added", ch69Idx, notsa::rr::Ch69Slot(other));
        }
#endif
        CEventChatPartner evForPed{true, other};
        ped->GetIntelligence()->m_eventGroup.Add(&evForPed, false);
        CEventChatPartner evForOther{false, ped};
        other->GetIntelligence()->m_eventGroup.Add(&evForOther, false);
        SetNextMinScanTime(ped);
        SetNextMinScanTime(other);
        return true;
    }
    return false;
}

// 0x670100
bool CTaskComplexWanderStandard::LookForGangMembers(CPed* ped) {
    if (CPedGroups::GetPedsGroup(ped)) {
        return false;
    }

    CVector targetPos;
    ComputeTargetPos(ped, targetPos, m_NextNode); // 0x669F60

    const auto& pedPos = ped->GetPosition();
    for (auto* const entity : ped->GetIntelligence()->m_pedScanner.m_apEntities) {
        auto* const other = static_cast<CPed*>(entity);
        if (!other) {
            continue;
        }

        // Original: the ped's delta stays in extended precision, the other ped's delta is stored to floats,
        // except for z which is used unrounded in the dot product, but rounded in the length
        const x87d sx = (x87d)pedPos.x - (x87d)targetPos.x;
        const x87d sy = (x87d)pedPos.y - (x87d)targetPos.y;
        const x87d sz = (x87d)pedPos.z - (x87d)targetPos.z;

        const auto&  otherPos = other->GetPosition();
        const float  ox       = (float)((x87d)otherPos.x - (x87d)targetPos.x);
        const float  oy       = (float)((x87d)otherPos.y - (x87d)targetPos.y);
        const x87d ozExt    = (x87d)otherPos.z - (x87d)targetPos.z;
        const float  oz       = (float)ozExt;

        if (!(ozExt * sz + (x87d)oy * sy + (x87d)ox * sx > 0.0)) { // 0x858B50
            continue;
        }
        if (!(((x87d)oz * oz + (x87d)oy * oy) + (x87d)ox * ox < (double)25.0f)) { // 0x858FE8
            continue;
        }

        auto* const otherGrp = CPedGroups::GetPedsGroup(other);
        if (!otherGrp || otherGrp->GetMembership().CountMembersExcludingLeader() <= 0) {
            continue;
        }

        CEventAcquaintancePedDislike event{other, (eTaskType)940}; // vtable 0x86CAC8
        ped->GetIntelligence()->m_eventGroup.Add(&event, false);
        SetNextMinScanTime(ped);
        return true;
    }
    return false;
}
