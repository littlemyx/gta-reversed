#include "StdInc.h"

#include "PlantLocTri.h"
#include "PlantMgr.h"
#include "PlantSurfPropMgr.h"
#include "ProcObjectMan.h"
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#endif

// 0x5DC210
float GetPlantDensity(CPlantLocTri* plant) {
    // The magnitude of the cross product of 2 vectors give the area of a paralellogram they span.
    // 0x5DC210: |cross| is sqrt((z^2 + y^2) + x^2) (z,y,x order, Magnitude() sums x,y,z), times 0.5
    const CVector c = (plant->m_V2 - plant->m_V1).Cross(plant->m_V3 - plant->m_V1);
    const float   magnitude = std::sqrt((c.z * c.z + c.y * c.y) + c.x * c.x);
    return magnitude * 0.5f;
}

void CPlantLocTri::InjectHooks() {
    RH_ScopedClass(CPlantLocTri);
    RH_ScopedCategory("Plant");

    RH_ScopedInstall(Add, 0x5DC290);
    RH_ScopedInstall(Release, 0x5DB6D0);

    RH_ScopedGlobalInstall(GetPlantDensity, 0x5DC210);
}

// 0x5DC290
CPlantLocTri* CPlantLocTri::Add(const CVector& p1, const CVector& p2, const CVector& p3, uint8 surface, tColLighting lightning, bool createsPlants, bool createsObjects) {
#ifdef NOTSA_STATEHASH // BOOTLOG117 (log only)
    const auto rand0117 = (float)notsa::rr::RandCountNow();
    notsa::rr::BootLog117Row("lt.add.in", "p1x,p1y,p1z,p2x,p2y,p2z,p3x,p3y,p3z,surface,lighting,createsPlants,createsObjects", { p1.x, p1.y, p1.z, p2.x, p2.y, p2.z, p3.x, p3.y, p3.z, (float)surface, (float)*reinterpret_cast<const uint8*>(&lightning), createsPlants ? 1.f : 0.f, createsObjects ? 1.f : 0.f }, true);
    const auto Out117 = [&](int path, float d1, float d2, float d3, bool res) {
        notsa::rr::BootLog117Row("lt.add.out", "path,result,density1,density2,density3,seed0,seed1,seed2,rand0,createsPlantsNow", { (float)path, res ? 1.f : 0.f, d1, d2, d3, m_Seed[0], m_Seed[1], m_Seed[2], rand0117, m_createsPlants ? 1.f : 0.f });
    };
#else
    const auto Out117 = [&](int, float, float, float, bool) {};
#endif
    m_V1 = p1;
    m_V2 = p2;
    m_V3 = p3;

    m_nLighting = lightning;
    m_SurfaceId = surface;
    m_createsObjects = createsObjects;
    m_createsPlants = createsPlants;
    m_createdObjects = false;

    m_Center = (p1 + p2 + p3) * ExeRecip(3.0f);

    // 0x5DC38F-0x5DC3E6: sqrt((dz^2 + dy^2) + dx^2) of (center - V1) (DistanceBetweenPoints sums x,y,z)
    const float dx = m_Center.x - m_V1.x;
    const float dy = m_Center.y - m_V1.y;
    const float dz = m_Center.z - m_V1.z;
    m_SphereRadius = std::sqrt((dz * dz + dy * dy) + dx * dx) * 1.75f;
    if (m_createsObjects && !m_createsPlants) {
        CPlantMgr::MoveLocTriToList(CPlantMgr::m_UnusedLocTriListHead, CPlantMgr::m_CloseLocTriListHead[3], this);
        Out117(1, 0.f, 0.f, 0.f, true);
        return this;
    }

    auto properties = CPlantSurfPropMgr::GetSurfProperties(surface);
    auto densityMult = GetPlantDensity(this);
    auto density1 = NOTSA_FTOL(uint16, densityMult * properties->m_Plants[0].density);
    auto density2 = NOTSA_FTOL(uint16, densityMult * properties->m_Plants[1].density);
    auto density3 = NOTSA_FTOL(uint16, densityMult * properties->m_Plants[2].density);
    if (density1 + density2 + density3 > 0) {
        rng::generate(m_Seed, [] { return CGeneral::GetRandomNumberInRange(0.0f, 1.0f); });
        m_nMaxNumPlants[0] = density1;
        m_nMaxNumPlants[1] = density2;
        m_nMaxNumPlants[2] = density3;
        CPlantMgr::MoveLocTriToList(CPlantMgr::m_UnusedLocTriListHead, CPlantMgr::m_CloseLocTriListHead[properties->m_SlotId], this);
        Out117(2, (float)density1, (float)density2, (float)density3, true);
        return this;
    }

    if (m_createsObjects) {
        // m_nFlags = m_nFlags & 0xFE;
        m_createsPlants = false;

        CPlantMgr::MoveLocTriToList(CPlantMgr::m_UnusedLocTriListHead, CPlantMgr::m_CloseLocTriListHead[3], this);
        Out117(3, (float)density1, (float)density2, (float)density3, true);
        return this;
    }

    Out117(4, (float)density1, (float)density2, (float)density3, false);
    return nullptr;
}

// 0x5DB6D0
void CPlantLocTri::Release() {
    rng::fill(m_nMaxNumPlants, 0u);
    if (m_createdObjects)
        g_procObjMan.ProcessTriangleRemoved(this);

    if (!m_createsObjects || m_createsPlants) {
        auto head = &CPlantMgr::m_CloseLocTriListHead[CPlantSurfPropMgr::GetSurfProperties(m_SurfaceId)->m_SlotId];
        if (auto prev = m_PrevTri) {
            if (auto next = m_NextTri) {
                next->m_PrevTri = prev;
                prev->m_NextTri = next;
            } else {
                prev->m_NextTri = nullptr;
            }
        } else {
            auto next = m_NextTri;
            *head = next;
            if (next)
                next->m_PrevTri = nullptr;
        }
        m_NextTri = CPlantMgr::m_UnusedLocTriListHead;
        m_PrevTri = nullptr;
        CPlantMgr::m_UnusedLocTriListHead = this;
        if (m_NextTri) {
            m_NextTri->m_PrevTri = this;
        }

        m_SurfaceId = 0xFF;
    } else {
        if (auto prev = m_PrevTri) {
            if (auto next = m_NextTri) {
                next->m_PrevTri = prev;
                prev->m_NextTri = next;
            } else {
                prev->m_NextTri = nullptr;
            }
        } else {
            CPlantMgr::m_CloseLocTriListHead[3] = m_NextTri;
            if (CPlantMgr::m_CloseLocTriListHead[3])
                CPlantMgr::m_CloseLocTriListHead[3]->m_PrevTri = nullptr;
        }
        m_NextTri = CPlantMgr::m_UnusedLocTriListHead;
        m_PrevTri = nullptr;
        CPlantMgr::m_UnusedLocTriListHead = this;
        if (m_NextTri) {
            m_NextTri->m_PrevTri = this;
        }

        m_SurfaceId = 0xFE;
    }

    // m_nFlags = m_nFlags & 0xF8;
    m_createsPlants = false;
    m_createsObjects = false;
    m_createdObjects = false;
}
