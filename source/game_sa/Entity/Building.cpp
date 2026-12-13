#include "StdInc.h"

#include "Building.h"
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#endif

void CBuilding::InjectHooks()
{
    RH_ScopedVirtualClass(CBuilding, 0x8585C8, 22);
    RH_ScopedCategory("Entity");

    RH_ScopedInstall(ReplaceWithNewModel, 0x403EC0);
    RH_ScopedGlobalInstall(IsBuildingPointerValid, 0x4040E0);
}

CBuilding::CBuilding() : CEntity()
{
    SetTypeBuilding();
    SetUsesCollision(true);
}

void* CBuilding::operator new(size_t size)
{
#ifdef NOTSA_STATEHASH
    auto* const p177 = GetBuildingPool()->New();
    notsa::rr::BootLog177Bld(true, p177 ? (int)GetBuildingPool()->GetIndex(p177) : -1, -1); // BOOTLOG177 (log only)
    return p177;
#else
    return GetBuildingPool()->New();
#endif
}

void CBuilding::operator delete(void* data)
{
#ifdef NOTSA_STATEHASH
    if (data) notsa::rr::BootLog177Bld(false, (int)GetBuildingPool()->GetIndex(static_cast<CBuilding*>(data)), (int)static_cast<CBuilding*>(data)->m_nModelIndex); // BOOTLOG177 (log only)
#endif
    GetBuildingPool()->Delete(static_cast<CBuilding*>(data));
}

void CBuilding::ReplaceWithNewModel(int32 newModelIndex)
{
    DeleteRwObject();
    if (!CModelInfo::GetModelInfo(GetModelIndex())->m_nRefCount)
        CStreaming::RemoveModel(GetModelIndex());

    m_nModelIndex = newModelIndex;
}

bool IsBuildingPointerValid(CBuilding* building)
{
    if (!building)
        return false;

    return GetBuildingPool()->IsObjectValid(building);
}
