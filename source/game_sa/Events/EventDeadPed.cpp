#include "StdInc.h"

#include "EventDeadPed.h"

#include "Ragdoll/IKChainManager.h"

void CEventDeadPed::InjectHooks() {
    RH_ScopedVirtualClass(CEventDeadPed, 0x85AE00, 17);
    RH_ScopedCategory("Events");

    RH_ScopedVMTDestructorInstall(0x4B5E00);
    RH_ScopedVMTInstall(GetEventType, 0x4ADF20);
    RH_ScopedVMTInstall(GetEventPriority, 0x4ADF60);
    RH_ScopedVMTInstall(GetLifeTime, 0x4ADF30);
    RH_ScopedVMTInstall(AffectsPed, 0x4B4830);
    RH_ScopedVMTInstall(GetSourceEntity, 0x4ADF40);
    RH_ScopedVMTInstall(GetLocalSoundLevel, 0x4ADF50);
    RH_ScopedVMTInstall(CloneEditable, 0x4B6E70);
}

// 0x4ADEA0
CEventDeadPed::CEventDeadPed(CPed* ped, bool bUnknown, uint32 deathTimeInMs) : CEventEditableResponse() {
    m_ped = ped;
    field_18 = bUnknown;
    m_deathTimeInMs = deathTimeInMs;
    CEntity::SafeRegisterRef(m_ped);
}

// 0x4ADF70
CEventDeadPed::~CEventDeadPed() {
    CEntity::SafeCleanUpRef(m_ped);
}

// 0x4B4830
bool CEventDeadPed::AffectsPed(CPed* ped) {
    if (!m_ped || ped == m_ped || !ped->IsAlive())
        return false;

    if (g_ikChainMan.IsLooking(ped) && g_ikChainMan.GetLookAtEntity(ped) == m_ped)
        return false;

    if (m_ped->physicalFlags.bSubmergedInWater)
        return false;

    // exe 0x4B488E..0x4B4939: the deltas stay unrounded on the x87 stack; the squared length is summed (dz^2 + dy^2) + dx^2 and stored as a float (0x4B48D3)
    const auto& a = m_ped->GetPosition();
    const auto& b = ped->GetPosition();
    const x87d  dx = (x87d)a.x - (x87d)b.x, dy = (x87d)a.y - (x87d)b.y, dz = (x87d)a.z - (x87d)b.z;
    const float sqDist = (float)((dz * dz + dy * dy) + dx * dx);
    if (m_ped->bKilledByStealth) { // test [m_ped+0x474], 0x100 (0x4B48BD): ONLY a set flag runs the facing / 8 m checks; a clear flag jumps to the 20 m test (0x4B4915)
        const auto& fwd = ped->GetForward();
        const x87d  dot = (dy * fwd.y + dz * fwd.z) + dx * fwd.x; // 0x4B48D9..0x4B48E8: z first, then y added, then x
        if (dot < 0.0) { // 0x4B48EA: `fcomp 0; test ah,5; jnp` leaves for dot < 0 only (NaN continues)
            return false;
        }
        if (sqDist > sq(8.0f)) { // 0x4B4903: `fld 8; fmul 8; fcomp d^2; test ah,5; jp` continues for 64 > d^2, 64 == d^2 (C3 only: ah&5 == 0, PF=1) and NaN; leaves only for 64 < d^2
            return false;
        }
    }
    return sq(20.0f) > sqDist; // 0x4B491B: `fcomp; test ah,0x41; jne` => false for <=, equal, NaN
}

// 0x4B6E70
CEventEditableResponse* CEventDeadPed::CloneEditable() const noexcept {
    return new CEventDeadPed(m_ped, field_18, m_deathTimeInMs);

}
