#include "StdInc.h"
#include "PedScanner.h"
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#endif

// 0x5FFEF0
void CPedScanner::ScanForPedsInRange(const CPed& ped) {
#ifdef NOTSA_STATEHASH
    const notsa::rr::Ps170Scan ps170(&ped, &m_timer); // BOOTLOG170 (log only)
#endif
    if (ped.IsAlive())
        CEntityScanner::ScanForEntitiesInRange(REPEATSECTOR_PEDS, ped);
}

// 0x5FFF20
CPed* CPedScanner::GetClosestPedInRange() const {
    return static_cast<CPed*>(m_pClosestEntityInRange);
}
