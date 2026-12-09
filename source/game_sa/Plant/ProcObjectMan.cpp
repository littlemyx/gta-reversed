#include "StdInc.h"

#include "ProcObjectMan.h"
#include "PlantLocTri.h"
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#endif

using EntityItem_c = void*;

void ProcObjectMan_c::InjectHooks() {
    RH_ScopedClass(ProcObjectMan_c);
    RH_ScopedCategory("Plant");

    RH_ScopedInstall(Init, 0x5A3EA0);
    RH_ScopedInstall(Update, 0x5A3110);
    RH_ScopedInstall(Exit, 0x5A3EE0);
    RH_ScopedInstall(LoadDataFile, 0x5A3140);
    RH_ScopedInstall(GetEntityFromPool, 0x5A3120);
    RH_ScopedInstall(ReturnEntityToPool, 0x5A3130);
    RH_ScopedInstall(ProcessTriangleAdded, 0x5A3F20);
    RH_ScopedInstall(ProcessTriangleRemoved, 0x5A3F70);
}

// 0x5A3EA0
void ProcObjectMan_c::Init() {
    for (auto& obj : m_Objects) {
        m_ObjectsList.AddItem(&obj);
    }
    m_numProcSurfaceInfos = 0;
    LoadDataFile();
    m_numAllocatedMatrices = 0;
}

// 0x5A3110
void ProcObjectMan_c::Update() {
    ZoneScoped;

    // NOP
}

// 0x5A3EE0
void ProcObjectMan_c::Exit() {
    for (auto& info : std::span{ m_ProcObjSurfaceInfos, (size_t)m_numProcSurfaceInfos}) {
        info.Exit();
    }
    m_ObjectsList.RemoveAll();
}

// 0x5A3140
void ProcObjectMan_c::LoadDataFile() {
    auto file = CFileMgr::OpenFile("data\\procobj.dat", "r");
    assert(file);

    for (auto line = CFileLoader::LoadLine(file); line; line = CFileLoader::LoadLine(file)) {
        if (line[0] == '\0' || line[0] == '#')
            continue;

        char surfaceType[64]{};
        char objectName[64]{};
        float spacing;
        float minDist;
        int32 minRot, maxRot;
        float minScale, maxScale;
        float minScaleZ, maxScaleZ;
        float zOffsetMin, zOffsetMax;
        int32 align;
        int32 useGrid;

        VERIFY(sscanf_s(
            line, "%s %s %f %f %d %d %f %f %f %f %f %f %d %d",
            SCANF_S_STR(surfaceType),
            SCANF_S_STR(objectName),
            &spacing,
            &minDist,
            &minRot, &maxRot,
            &minScale, &maxScale,
            &minScaleZ, &maxScaleZ,
            &zOffsetMin, &zOffsetMax,
            &align, &useGrid
        ) == 14);
        m_ProcObjSurfaceInfos[m_numProcSurfaceInfos].Init(
            surfaceType,
            objectName,
            spacing,
            minDist,
            minRot, maxRot,
            minScale, maxScale,
            minScaleZ, maxScaleZ,
            zOffsetMin, zOffsetMax,
            align, useGrid
        );
        m_numProcSurfaceInfos++;
    }
    CFileMgr::CloseFile(file);
}

// 0x5A3120
ProcObjectListItem* ProcObjectMan_c::GetEntityFromPool() {
    return m_ObjectsList.RemoveHead();
}

// 0x5A3130
void ProcObjectMan_c::ReturnEntityToPool(ProcObjectListItem* item) {
    m_ObjectsList.AddItem(item);
}

// 0x5A3F20
int32 ProcObjectMan_c::ProcessTriangleAdded(CPlantLocTri* plant) {
#ifdef NOTSA_STATEHASH // BOOTLOG117 (log only)
    notsa::rr::BootLog117Row("po.pta.in", "surface,createsPlants,createsObjects,createdObjects,numSurfaceInfos,v1x,v1y,v1z", { (float)plant->m_SurfaceId, plant->m_createsPlants ? 1.f : 0.f, plant->m_createsObjects ? 1.f : 0.f, plant->m_createdObjects ? 1.f : 0.f, (float)m_numProcSurfaceInfos, plant->m_V1.x, plant->m_V1.y, plant->m_V1.z }, true);
    int infoIdx117 = -1;
#endif
    auto count = 0;
    for (auto& info : std::span{ m_ProcObjSurfaceInfos, (size_t)m_numProcSurfaceInfos}) {
#ifdef NOTSA_STATEHASH
        infoIdx117++;
#endif
        if (info.m_SurfaceId == plant->m_SurfaceId) {
#ifdef NOTSA_STATEHASH
            const auto r0 = (float)notsa::rr::RandCountNow();
            const auto added = info.AddObjects(plant);
            notsa::rr::BootLog117Row("po.info", "infoIdx,surface,added,rand0", { (float)infoIdx117, (float)info.m_SurfaceId, (float)added, r0 });
            count += added;
#else
            count += info.AddObjects(plant);
#endif
        }
    }
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog117Row("po.pta.out", "count", { (float)count });
#endif
    return count;
}

// 0x5A3F70
void ProcObjectMan_c::ProcessTriangleRemoved(CPlantLocTri* triangle) {
    if (m_numProcSurfaceInfos <= 0)
        return;

    for (auto& info : std::span{m_ProcObjSurfaceInfos, (size_t)m_numProcSurfaceInfos}) {
        if (info.m_SurfaceId != triangle->m_SurfaceId)
            continue;

        auto* head = info.m_Objects.GetHead();
        while (head) {
            // The list is edited inside this loop, we need to keep reference to next object before we do any procesing
            auto*  next = info.m_Objects.GetNext(head);

            auto& obj = *(ProcObjectListItem*)head;
            if (obj.m_LocTri == triangle) {
                if (obj.m_Obj->GetIsTypeObject()) {
                    CObject::nNoTempObjects--;
                }

#ifdef NOTSA_STATEHASH
                if (notsa::rr::Mr79Want(obj.m_Obj->m_nModelIndex)) { // BOOTLOG79 (log only, pure reads)
                    const auto& p = obj.m_Obj->GetPosition();
                    notsa::rr::BootLog79(obj.m_Obj->m_nModelIndex, "K", "via=triRemoved ent=%p pos=%.3f,%.3f,%.3f rw=%d", (const void*)obj.m_Obj, p.x, p.y, p.z, obj.m_Obj->GetRwObject() ? 1 : 0);
                }
#endif
                info.m_Objects.RemoveItem(&obj);
                g_procObjMan.m_ObjectsList.AddItem(&obj);
                obj.m_Obj->DeleteRwObject();
                CWorld::Remove(obj.m_Obj);

                delete obj.m_Obj;
                obj.m_Obj = nullptr;

                if (obj.m_bAllocatedMatrix) {
                    m_numAllocatedMatrices--;
                    obj.m_bAllocatedMatrix = false;
                }
            }
            head = next;
        }
    }
}
