/*
    Plugin-SDK file
    Authors: GTA Community. See more here
    https://github.com/DK22Pac/plugin-sdk
    Do not delete this comment block. Respect others' work!
*/
#include "StdInc.h"

#include "Renderer.h"

#include "Fx/FxFtol.h"
#include <numbers>
#include "Occlusion.h"
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#define BL18_RET(v) (notsa::rr::BootLog18Site(__LINE__), (v)) // BOOTLOG18: remembers the line of the return that produced the visibility result
#else
#define BL18_RET(v) (v)
#endif
#include "PostEffects.h"
#include "Shadows.h"
#include "portable/sh7log.h"
#include "CarFXRenderer.h"

#include "toolsmenu/UIRenderer.h"
NOTSA_GLOBAL(gnRendererModelRequestFlags, 0xB745C4, (uint32), {});
NOTSA_GLOBAL(gpOutEntitiesForGetObjectsInFrustum, 0xB76854, (CEntity**), {});

// The exe inlines the camera distance of the render list code as `fsub x3; fsqrt` over the three squares in a fixed order (NOT CVector::Magnitude, which sums x, y, z):
// z, y, x at 0x553C29 / 0x5545C0 / 0x554787 and z, x, y at 0x553BE8 (the underwater list). Every product / sum is rounded to a float at PC24.
static float ExeDistanceZYX(const CVector& a, const CVector& b) {
    const x87d dx = a.x - b.x;
    const x87d dy = a.y - b.y;
    const x87d dz = a.z - b.z;
    return (float)std::sqrt(dz * dz + dy * dy + dx * dx);
}
static float ExeDistanceZXY(const CVector& a, const CVector& b) {
    const x87d dx = a.x - b.x;
    const x87d dy = a.y - b.y;
    const x87d dz = a.z - b.z;
    return (float)std::sqrt(dz * dz + dx * dx + dy * dy);
}

void CRenderer::InjectHooks()
{
    RH_ScopedClass(CRenderer);
    RH_ScopedCategoryGlobal();

    RH_ScopedInstall(RenderFadingInEntities, 0x5531E0);
    RH_ScopedInstall(RenderFadingInUnderwaterEntities, 0x553220);
    RH_ScopedInstall(RenderOneRoad, 0x553230);
    RH_ScopedInstall(RenderOneNonRoad, 0x553260);
    RH_ScopedInstall(RemoveVehiclePedLights, 0x553390);
    RH_ScopedInstall(AddEntityToRenderList, 0x5534B0);
    RH_ScopedInstall(GetLodRenderListBase, 0x5536D0);
    RH_ScopedInstall(GetLodDontRenderListBase, 0x5536E0);
    RH_ScopedInstall(ResetLodRenderLists, 0x5536F0);
    RH_ScopedInstall(AddToLodRenderList, 0x553710);
    RH_ScopedInstall(AddToLodDontRenderList, 0x553740);
    RH_ScopedInstall(ProcessLodRenderLists, 0x553770);
    RH_ScopedInstall(PreRender, 0x553910);
    RH_ScopedInstall(RenderRoads, 0x553A10);
    RH_ScopedInstall(RenderEverythingBarRoads, 0x553AA0);
    RH_ScopedInstall(RenderFirstPersonVehicle, 0x553D00);
    RH_ScopedInstall(SetupLightingForEntity, 0x553E40);
    RH_ScopedInstall(SetupEntityVisibility, 0x554230);
    RH_ScopedInstall(SetupMapEntityVisibility, 0x553F60);
    RH_ScopedInstall(SetupBigBuildingVisibility, 0x554650);
    RH_ScopedInstall(SetupScanLists, 0x553540);
    RH_ScopedInstall(ScanSectorList_ListModels, 0x5535D0);
    RH_ScopedInstall(ScanSectorList_ListModelsVisible, 0x553650);
    RH_ScopedInstall(ScanSectorList, 0x554840);
    RH_ScopedInstall(ScanBigBuildingList, 0x554B10);
    RH_ScopedInstall(ShouldModelBeStreamed, 0x554EB0);
    RH_ScopedInstall(ScanPtrList_RequestModels<CPtrListSingleLink<CPhysical*>>, 0x555680);
    RH_ScopedInstall(ConstructRenderList, 0x5556E0);
    RH_ScopedInstall(ScanSectorList_RequestModels, 0x555900);
    RH_ScopedInstall(ScanWorld, 0x554FE0);
    RH_ScopedInstall(GetObjectsInFrustum, 0x554C60);
    RH_ScopedInstall(RequestObjectsInFrustum, 0x555960);
    RH_ScopedInstall(RequestObjectsInDirection, 0x555CB0);

    CWorldScan::InjectHooks();
}

void CWorldScan::InjectHooks() {
    RH_ScopedClass(CWorldScan);
    RH_ScopedCategoryGlobal();

    RH_ScopedInstall(ScanWorld, 0x72CAE0);
    RH_ScopedInstall(SetExtraRectangleToScan, 0x72D5E0);
}

// 0x72CAE0
// Scan-converts the convex hull of `points` and calls `scanFunction(x, y)` for every cell of every row.
// x87 notes: all float expressions are evaluated in extended precision (double here) and rounded on a float store.
// `_floor` (0x8219F0) / `_ceil` (0x823820) results go through `_ftol` (0x821B40).
void CWorldScan::ScanWorld(CVector2D* points, int32 pointsCount, tScanFunction scanFunction) {
    using notsa::detail::Ftol;
    const auto FloorI = [](double v) { return Ftol(X87R(std::floor(v))); };

    int32 n = pointsCount;

    // Remove duplicate points (in place)
    for (int32 i = 0; i < n - 1; i++) {
        for (int32 j = i + 1; j < n; j++) {
            if (points[i].x == points[j].x && points[i].y == points[j].y) {
                for (int32 k = j; k < n - 1; k++) {
                    points[k] = points[k + 1];
                }
                n--;
                j--;
            }
        }
    }

    // Find the point with the lowest Y
    int32 startIdx  = 0;
    float lowestY   = points[0].y;
    for (int32 k = 1; k < n; k++) {
        if (points[k].y < lowestY) {
            lowestY  = points[k].y;
            startIdx = k;
        }
    }

    // Gift wrapping
    uint8 visited[8]{};
    CVector2D hull[8];
    visited[startIdx] = 1;
    hull[0]           = points[startIdx];
    int32 hullCount   = 1;
    float hullAngle   = 0.f;
    int32 cur         = startIdx;

    // BUG: the original never initialises `best` before the loop, it holds the first 4 bytes of the `visited` array
    // (stack garbage in the sense of an index); it is only used if no candidate is found at all.
    uint32 bestWord{};
    std::memcpy(&bestWord, visited, sizeof(bestWord));
    int32 best = (int32)bestWord;

    while (true) {
        float bestAngle = 99999.9f; // 0x47C34FF3
        for (int32 i = 0; i < n; i++) {
            if (i == cur) {
                continue;
            }
            x87d angle = X87R(CGeneral::GetATanOfXYExt(points[i].x - points[cur].x, points[i].y - points[cur].y) - (double)hullAngle); // 0x53CC70 (unrounded ST0)
            if (angle < 0.0) { // 0x858B50 = 0.0f
                do {
                    angle += (x87d)(2.f * std::numbers::pi_v<float>); // 0x858CBC
                } while (angle < 0.0);
            }
            // NOTE: `>=` and not `!(<)`: the original skips this for NaN (FCOM sets C0 when unordered), `!(<)` would loop forever
            if (angle >= (double)(2.f * std::numbers::pi_v<float>)) {
                do {
                    angle -= (x87d)(2.f * std::numbers::pi_v<float>);
                } while (angle >= (double)(2.f * std::numbers::pi_v<float>));
            }
            if (angle < (double)bestAngle) {
                bestAngle = (float)angle;
                best      = i;
            }
        }
        if (visited[best]) {
            break;
        }
        hullAngle = (float)((x87d)bestAngle + (x87d)hullAngle);
        hull[hullCount++] = points[best];
        visited[best] = 1;
        cur = best;
    }

    if (hullCount < 3) {
        return;
    }

    // Y range of the hull
    float highestY = hull[0].y;
    lowestY        = hull[0].y;
    startIdx       = 0;
    for (int32 k = 1; k < hullCount; k++) {
        if (lowestY > hull[k].y) {
            lowestY  = hull[k].y;
            startIdx = k;
        } else if (hull[k].y > highestY) {
            highestY = hull[k].y;
        }
    }

    int32 y    = FloorI(lowestY);
    int32 yEnd = FloorI(highestY);

    int32 minX = 9999;
    int32 maxX = -9999;

    // Left edge (indices going down from the lowest point)
    int32 la, lb = startIdx;
    for (int32 cnt = 0;;) {
        cnt++;
        la = lb;
        lb--;
        if (lb < 0) {
            lb = hullCount - 1;
        }
        if ((double)minX > (double)hull[la].x) {
            minX = FloorI(hull[la].x);
        }
        const float nextY = (float)std::floor((x87d)hull[lb].y);
        if (!(FloorI(hull[la].y) == Ftol((double)nextY) && cnt < hullCount)) {
            break;
        }
    }

    // Right edge (indices going up from the lowest point)
    int32 ra, rb = startIdx;
    for (int32 cnt = 0;;) {
        cnt++;
        ra = rb;
        rb++;
        if (rb == hullCount) {
            rb = 0;
        }
        if ((double)maxX < (double)hull[ra].x) {
            maxX = FloorI(hull[ra].x);
        }
        const float nextY = (float)std::floor((x87d)hull[rb].y);
        if (!(FloorI(hull[ra].y) == Ftol((double)nextY) && cnt < hullCount)) {
            break;
        }
    }

    const auto Slope = [](const CVector2D& from, const CVector2D& to) {
        return (float)(((x87d)to.x - (x87d)from.x) / ((x87d)to.y - (x87d)from.y));
    };
    const auto StartX = [](const CVector2D& from, float slope) {
        return (float)((std::ceil((x87d)from.y) - (x87d)from.y) * (x87d)slope + (x87d)from.x);
    };

    float rs = Slope(hull[ra], hull[rb]);
    float rx = StartX(hull[ra], rs);
    float ls = Slope(hull[la], hull[lb]);
    float lx = StartX(hull[la], ls);

    if (y != yEnd) {
        if (ls < 0.f) {
            if (const auto v = FloorI((double)lx); minX > v) {
                minX = v;
            }
        }
        if (rs >= 0.f) {
            if (const auto v = FloorI((double)rx); maxX < v) {
                maxX = v;
            }
        }
    }

    while (y <= yEnd) {
        // BUG: `minX` doubles as the "last index" of the extra rectangle list below (original reuses the stack slot)
        int32 x = minX;
        if (!(minX > maxX)) {
            do {
                scanFunction(x, y);

                int32 count = ms_nExtraRectangleCount;
                if (count > 0) {
                    minX = count - 1;
                    int32 k = 0;
                    do {
                        if (x == ms_aExtraRectangleX[k] && y == ms_aExtraRectangleY[k]) {
                            if (k < minX) {
                                for (int32 m = k; m < minX; m++) {
                                    ms_aExtraRectangleY[m] = ms_aExtraRectangleY[m + 1];
                                }
                                for (int32 m = k; m < minX; m++) {
                                    ms_aExtraRectangleX[m] = ms_aExtraRectangleX[m + 1];
                                }
                            }
                            count = --ms_nExtraRectangleCount;
                            minX--;
                            k = 4; // BUG: after a removal the original continues with index 5, not `k`
                        }
                        k++;
                    } while (k < count);
                }
                x++;
            } while (x <= maxX);
        }

        rx = (float)((x87d)rs + (x87d)rx);
        y++;
        lx = (float)((x87d)ls + (x87d)lx);

        // Left edge
        if (y == FloorI(hull[lb].y)) {
            if (y != yEnd) {
                const x87d t = (ls < 0.f) ? (x87d)hull[lb].x : (x87d)lx - (x87d)ls;
                minX = FloorI(t);
                do {
                    la = lb;
                    lb--;
                    if (lb < 0) {
                        lb = hullCount - 1;
                    }
                    lx = hull[la].x;
                    if (const auto v = FloorI((double)lx); minX > v) {
                        minX = v;
                    }
                } while (y == FloorI(hull[lb].y));
                ls = Slope(hull[la], hull[lb]);
                lx = StartX(hull[la], ls);
                if (ls < 0.f) {
                    if (const auto v = FloorI((double)lx); minX > v) {
                        minX = v;
                    }
                }
            } else {
                if (!(ls < 0.f)) {
                    minX = FloorI((x87d)lx - (x87d)ls);
                } else {
                    do {
                        minX = FloorI(hull[lb].x);
                        lb--;
                        if (lb < 0) {
                            lb = hullCount - 1;
                        }
                    } while (minX > FloorI(hull[lb].x));
                }
            }
        } else {
            const x87d t = (ls < 0.f) ? (x87d)lx : (x87d)lx - (x87d)ls;
            minX = FloorI(t);
        }

        // Right edge
        if (y == FloorI(hull[rb].y)) {
            if (y != yEnd) {
                const x87d t = (rs >= 0.f) ? (x87d)hull[rb].x : (x87d)rx - (x87d)rs;
                maxX = FloorI(t);
                do {
                    ra = rb;
                    rb++;
                    if (rb == hullCount) {
                        rb = 0;
                    }
                    rx = hull[ra].x;
                    if (const auto v = FloorI((double)rx); maxX < v) {
                        maxX = v;
                    }
                } while (y == FloorI(hull[rb].y));
                rs = Slope(hull[ra], hull[rb]);
                rx = StartX(hull[ra], rs);
                if (rs >= 0.f) {
                    if (const auto v = FloorI((double)rx); maxX < v) {
                        maxX = v;
                    }
                }
            } else {
                if (!(rs >= 0.f)) {
                    maxX = FloorI((x87d)rx - (x87d)rs);
                } else {
                    do {
                        maxX = FloorI(hull[rb].x);
                        rb++;
                        if (rb == hullCount) {
                            rb = 0;
                        }
                    } while (maxX < FloorI(hull[rb].x));
                }
            }
        } else {
            const x87d t = (rs >= 0.f) ? (x87d)rx : (x87d)rx - (x87d)rs;
            maxX = FloorI(t);
        }
    }

    for (int32 k = 0; k < ms_nExtraRectangleCount; k++) {
        scanFunction(ms_aExtraRectangleX[k], ms_aExtraRectangleY[k]);
    }
    ms_nExtraRectangleCount = 0;
}

// 0x72D5E0
void CWorldScan::SetExtraRectangleToScan(float minX, float maxX, float minY, float maxY) {
    using notsa::detail::Ftol;
    for (auto x = Ftol(std::floor((x87d)minX)); x < Ftol(std::ceil((x87d)maxX)); x++) {
        for (auto y = Ftol(std::floor((x87d)minY)); y < Ftol(std::ceil((x87d)maxY)); y++) {
            // BUG: no bounds check, the original arrays hold 4 entries (Y array is directly followed by the X array)
            // NOTE: The count is cached in a register in the original: when it's 4, `X[4]` aliases the count itself, but the count is
            // stored back as `cached + 1` (not re-read), so we must not re-read it either
            const int32 count = ms_nExtraRectangleCount;
            ms_aExtraRectangleY[count] = y;
            ms_aExtraRectangleX[count] = x;
            ms_nExtraRectangleCount    = count + 1;
        }
    }
}

void CRenderer::Init() {
    // empty
}

void CRenderer::Shutdown() {
    // empty
}

// 0x5531E0
void CRenderer::RenderFadingInEntities() {
    RwRenderStateSet(rwRENDERSTATEFOGENABLE,         RWRSTATE(TRUE));
    RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, RWRSTATE(TRUE));
    RwRenderStateSet(rwRENDERSTATECULLMODE,          RWRSTATE(rwCULLMODECULLBACK));
    DeActivateDirectional();
    SetAmbientColours();
    CVisibilityPlugins::RenderFadingEntities();
}

// 0x553220
void CRenderer::RenderFadingInUnderwaterEntities() {
    DeActivateDirectional();
    SetAmbientColours();
    CVisibilityPlugins::RenderFadingUnderwaterEntities();
}

// 0x553230
void CRenderer::RenderOneRoad(CEntity* entity) {
    if (CPostEffects::IsVisionFXActive()) {
        CPostEffects::FilterFX_StoreAndSetDayNightBalance();
        entity->Render();
        CPostEffects::FilterFX_RestoreDayNightBalance();
        return;
    }
    entity->Render();
}

// 0x553260
void CRenderer::RenderOneNonRoad(CEntity* entity) {
    if (entity->GetIsTypePed() && entity->AsPed()->m_nPedState == PEDSTATE_DRIVING)
        return;

    bool bSetupLighting = entity->SetupLighting();
    auto* vehicle = entity->AsVehicle();
    if (entity->GetIsTypeVehicle()) {
        CVisibilityPlugins::SetupVehicleVariables(entity->GetRpClump());
        CVisibilityPlugins::InitAlphaAtomicList();
        vehicle->RenderDriverAndPassengers();
        vehicle->SetupRender();
    } else if (!entity->GetIsBackfaceCulled()) {
        RwRenderStateSet(rwRENDERSTATECULLMODE, RWRSTATE(rwCULLMODECULLNONE));
    }

    if (CPostEffects::IsVisionFXActive()) {
        if (CPostEffects::m_bNightVision)
            CPostEffects::NightVisionSetLights();
        if (CPostEffects::m_bInfraredVision)
            CPostEffects::InfraredVisionSetLightsForDefaultObjects();
        CPostEffects::FilterFX_StoreAndSetDayNightBalance();
        entity->Render();
        CPostEffects::FilterFX_RestoreDayNightBalance();
    } else {
        entity->Render();
    }

    if (entity->GetIsTypeVehicle()) {
        vehicle->m_bImBeingRendered = true;
        CVisibilityPlugins::RenderAlphaAtomics();
        vehicle->m_bImBeingRendered = false;
        vehicle->ResetAfterRender();
        vehicle->RemoveLighting(bSetupLighting);
    } else {
        if (!entity->GetIsBackfaceCulled())
            RwRenderStateSet(rwRENDERSTATECULLMODE, RWRSTATE(rwCULLMODECULLBACK));
        entity->RemoveLighting(bSetupLighting);
    }
}

// 0x553390
void CRenderer::RemoveVehiclePedLights(CPhysical* entity) {
    if (!entity->physicalFlags.bRenderScorched)
        CPointLights::RemoveLightsAffectingObject();
}

#ifdef NOTSA_STATEHASH
#define NOTSA_LOD149(e, bit) notsa::rr::BootLog149Tag(e, bit) // BOOTLOG149 (log only, pure reads): source-list tags
#define NOTSA_LOD149_STEP(s, e) notsa::rr::BootLog149ProcStep(s, e)
#else
#define NOTSA_LOD149(e, bit) ((void)0)
#define NOTSA_LOD149_STEP(s, e) ((void)0)
#endif
// 0x05534B0
void CRenderer::AddEntityToRenderList(CEntity* entity, float fDistance)
{
    CBaseModelInfo* mi = entity->GetModelInfo();
    mi->SetHasBeenPreRendered(false);
    if (!entity->m_bDistanceFade) {
        if (entity->m_bDrawLast && CVisibilityPlugins::InsertEntityIntoSortedList(entity, fDistance)) {
            NOTSA_LOD149(entity, 4u); // BOOTLOG149 (log only)
            entity->m_bDistanceFade = false;
            return;
        }
    }
    else if (CVisibilityPlugins::InsertEntityIntoSortedList(entity, fDistance)) {
        NOTSA_LOD149(entity, 4u | 256u); // BOOTLOG149 (log only)
        return;
    }
    if (entity->GetNumLodChildren() && !entity->m_bUnderwater) {
        NOTSA_LOD149(entity, 2u); // BOOTLOG149 (log only)
        ms_aVisibleLodPtrs[ms_nNoOfVisibleLods] = entity;
        ms_nNoOfVisibleLods++;
        assert(ms_nNoOfVisibleLods <= MAX_VISIBLE_LOD_PTRS);
    }
    else {
        NOTSA_LOD149(entity, 1u); // BOOTLOG149 (log only)
        ms_aVisibleEntityPtrs[ms_nNoOfVisibleEntities] = entity;
        ms_nNoOfVisibleEntities++;
        assert(ms_nNoOfVisibleEntities <= MAX_VISIBLE_ENTITY_PTRS);
    }
}

// PC_Scratch holds the tScanLists (5 list pointers) at +0 and the LOD render list right behind them. The exe has 4-byte pointers: tScanLists = 0x14 bytes, LOD list at +24.
// NOTSA: with 8-byte pointers tScanLists is 40 bytes, so a fixed +24 put the first LOD entries over scanLists->pedsList / dummiesList and ScanSectorList then walked a "list"
// that was a CBuilding (SIGBUS in CRenderer::ScanSectorList when a LOD parent with >1 children was added mid-scan, R9-1). max(24, sizeof) is 24 on the exe (sizeof == 20): code unchanged.
static constexpr size_t LOD_RENDER_LIST_OFFSET = sizeof(tScanLists) > 24 ? sizeof(tScanLists) : 24;
static_assert(LOD_RENDER_LIST_OFFSET >= sizeof(tScanLists), "the LOD render list must not overlap the scan lists");
static_assert(LOD_RENDER_LIST_OFFSET % alignof(tRenderListEntry) == 0, "the LOD render list must be aligned");
static_assert(LOD_RENDER_LIST_OFFSET < 0x2000, "the LOD render list must stay below the LOD don't-render list");

// 0x5536D0
tRenderListEntry* CRenderer::GetLodRenderListBase() {
    return reinterpret_cast<tRenderListEntry*>(&PC_Scratch[LOD_RENDER_LIST_OFFSET]);
}

// 0x5536E0
tRenderListEntry* CRenderer::GetLodDontRenderListBase() {
    return reinterpret_cast<tRenderListEntry*>(&PC_Scratch[0x2000]);
}

// 0x5536F0
void CRenderer::ResetLodRenderLists() {
    ms_pLodRenderList = GetLodRenderListBase();
    ms_pLodDontRenderList = GetLodDontRenderListBase();
}

// 0x553710
void CRenderer::AddToLodRenderList(CEntity* entity, float distance) {
    NOTSA_LOD149(entity, 16u); // BOOTLOG149 (log only)
    ms_pLodRenderList->entity = entity;
    ms_pLodRenderList->distance = distance;
    ++ms_pLodRenderList;
}

// unused
// 0x553740
void CRenderer::AddToLodDontRenderList(CEntity* entity, float distance) {
    ms_pLodDontRenderList->entity = entity;
    ms_pLodDontRenderList->distance = distance;
    ++ms_pLodDontRenderList;
}

// 0x553770
void CRenderer::ProcessLodRenderLists() {
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog149ProcBegin((int)(ms_pLodRenderList - GetLodRenderListBase())); // BOOTLOG149 (log only)
#endif
    for (auto renderListEntry = GetLodRenderListBase(); renderListEntry != ms_pLodRenderList; renderListEntry++) {
        CEntity* entity = renderListEntry->entity;
        if (entity && !entity->GetIsVisible()) {
            NOTSA_LOD149_STEP("clr.invisible", entity);
            entity->ResetLodChildrenRendered();
            renderListEntry->entity = nullptr;
        }
    }

    // exe 0x5537B0-0x553839: a do-while (the body runs at least once, the pass is repeated while an entry was cleared); the port's `while (false)` skipped the whole phase
    bool bAllLodsRendered;
    do {
        bAllLodsRendered = false;
        for (auto renderListEntry = GetLodRenderListBase(); renderListEntry != ms_pLodRenderList; renderListEntry++) {
            CEntity* entity = renderListEntry->entity;
            if (entity) {
                if (entity->HasLodChildrenRendered() && entity->GetNumLodChildrenRendered() == entity->GetNumLodChildren()) {
                    NOTSA_LOD149_STEP("clr.allRendered", entity);
                    entity->ResetLodChildrenRendered();
                    renderListEntry->entity = nullptr;
                    bAllLodsRendered = true;
                }
                else if (entity->GetLod()) {
                    auto modelInfo = CModelInfo::GetModelInfo(entity->m_nModelIndex);
                    if (modelInfo->m_nAlpha < 255u
                        && entity->GetLod()->CanLodChildrenRender()
                        && entity->GetLod()->m_bDisplayedSuperLowLOD
                    ) {
                        NOTSA_LOD149_STEP("lodAlphaReset", entity);
                        entity->GetLod()->ResetLodChildrenRendered();
                    }
                    if (!entity->GetRwObject()) {
                        NOTSA_LOD149_STEP("clr.noRwObject", entity);
                        if (entity->GetLod()->m_bDisplayedSuperLowLOD)
                            entity->GetLod()->SetCannotLodChildrenRender();
                        renderListEntry->entity = nullptr;
                        entity->ResetLodChildrenRendered();
                        CStreaming::RequestModel(entity->m_nModelIndex, 0);
                    }
                }
            }
        }
    } while (bAllLodsRendered);
    for (auto renderListEntry = GetLodRenderListBase(); renderListEntry != ms_pLodRenderList; renderListEntry++) {
        CEntity* entity = renderListEntry->entity;
        if (entity && entity->HasLodChildrenRendered()) {
            NOTSA_LOD149_STEP("clr.hasRendered", entity);
            entity->m_bDisplayedSuperLowLOD = false;
            entity->ResetLodChildrenRendered();
            renderListEntry->entity = nullptr;
        }
    }
    for (auto renderListEntry = GetLodRenderListBase(); renderListEntry != ms_pLodRenderList; renderListEntry++) {
        CEntity* entity = renderListEntry->entity;
        if (entity) {
            if (!entity->CanLodChildrenRender() || !entity->GetNumLodChildrenRendered())
            {
                entity->m_bDisplayedSuperLowLOD = true;
                auto modelInfo = CModelInfo::GetModelInfo(entity->m_nModelIndex);
                if (modelInfo->m_nAlpha != 255)
                    entity->m_bDistanceFade = true;
                NOTSA_LOD149_STEP("add", entity);
                AddEntityToRenderList(entity, renderListEntry->distance);
            } else {
                NOTSA_LOD149_STEP("skip", entity);
            }
            entity->ResetLodChildrenRendered();
        }
    }
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog149ProcEnd((int)(ms_pLodRenderList - GetLodRenderListBase())); // BOOTLOG149 (log only)
#endif
}

// 0x553910
#ifdef NOTSA_STATEHASH
#define NOTSA_PRE59(list, e) notsa::rr::BootLog59Pre(list, e) // BOOTLOG59 (log only, pure reads)
#else
#define NOTSA_PRE59(list, e) ((void)0)
#endif
#ifdef NOTSA_STATEHASH
#define NOTSA_PRE115(list, e) notsa::rr::BootLog121ObjList(list, e); const notsa::rr::Pre115Scope pre115Scope_{ list, e } // BOOTLOG115 (log only); BOOTLOG121: the m30 object rows
#else
#define NOTSA_PRE115(list, e) ((void)0)
#endif
void CRenderer::PreRender() {
    ZoneScoped;
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog145Frame(ms_aInVisibleEntityPtrs, (size_t)ms_nNoOfInVisibleEntities); // BOOTLOG145 (log only)
    if (notsa::rr::BootLog143On()) { // BOOTLOG143 (log only, pure reads): the render lists at entry
        notsa::rr::BootLog143List("lod", ms_aVisibleLodPtrs, (size_t)ms_nNoOfVisibleLods);
        notsa::rr::BootLog143List("vis", ms_aVisibleEntityPtrs, (size_t)ms_nNoOfVisibleEntities);
        notsa::rr::BootLog143List("superlod", ms_aVisibleSuperLodPtrs, (size_t)ms_nNoOfVisibleSuperLods);
        notsa::rr::BootLog143List("invis", ms_aInVisibleEntityPtrs, (size_t)ms_nNoOfInVisibleEntities);
        static CEntity* alphaBuf[4096];
        for (int w = 0; w < 2; w++) {
            auto& al = w ? CVisibilityPlugins::GetAlphaUnderwaterList() : CVisibilityPlugins::GetAlphaList();
            size_t n = 0;
            for (auto* link = al.usedListHead.next; link != &al.usedListTail && n < 4096; link = link->next)
                if (link->data.m_pCallback == CVisibilityPlugins::RenderEntity) alphaBuf[n++] = (CEntity*)link->data.m_pObj;
            notsa::rr::BootLog143List(w ? "alphaUW" : "alpha", alphaBuf, n);
        }
    }
#endif

    assert(ms_nNoOfVisibleLods <= MAX_VISIBLE_LOD_PTRS);
    std::ranges::for_each(GetVisibleLodPtrs(), [](auto& entity) { NOTSA_PRE59('l', entity); NOTSA_PRE115("l", entity); SH_VMX("pre_prerender", "post_prerender", entity); entity->PreRender(); });

    assert(ms_nNoOfVisibleEntities <= MAX_VISIBLE_ENTITY_PTRS);
    std::ranges::for_each(GetVisibleEntityPtrs(), [](auto& entity) { NOTSA_PRE59('v', entity); NOTSA_PRE115("v", entity); SH_VMX("pre_prerender", "post_prerender", entity); entity->PreRender(); });

    assert(ms_nNoOfVisibleSuperLods <= MAX_VISIBLE_SUPERLOD_PTRS);
    std::ranges::for_each(GetVisibleSuperLodPtrs(), [](auto& entity) { NOTSA_PRE59('s', entity); NOTSA_PRE115("s", entity); SH_VMX("pre_prerender", "post_prerender", entity); entity->PreRender(); });

    assert(ms_nNoOfInVisibleEntities <= MAX_INVISIBLE_ENTITY_PTRS);
    std::ranges::for_each(GetInVisibleEntityPtrs(), [](auto& entity) { NOTSA_PRE59('i', entity); NOTSA_PRE115("i", entity); SH_VMX("pre_prerender", "post_prerender", entity); entity->PreRender(); });

    for (auto* link = CVisibilityPlugins::GetAlphaList().usedListHead.next;
        link != &CVisibilityPlugins::GetAlphaList().usedListTail;
        link = link->next
    ) {
        if (link->data.m_pCallback == CVisibilityPlugins::RenderEntity) {
            auto* entity = (CEntity*)link->data.m_pObj;
            NOTSA_PRE59('a', entity); NOTSA_PRE115("a", entity); entity->m_bOffscreen = false;
            SH_VMX("pre_prerender", "post_prerender", entity);
            entity->PreRender();
        }
    }

    for (auto* link = CVisibilityPlugins::GetAlphaUnderwaterList().usedListHead.next;
        link != &CVisibilityPlugins::GetAlphaUnderwaterList().usedListTail;
        link = link->next
    ) {
        if (link->data.m_pCallback == CVisibilityPlugins::RenderEntity) {
            auto* entity = (CEntity*)link->data.m_pObj;
            NOTSA_PRE59('u', entity); NOTSA_PRE115("u", entity); entity->m_bOffscreen = false;
            SH_VMX("pre_prerender", "post_prerender", entity);
            entity->PreRender();
        }
    }
    CHeli::SpecialHeliPreRender();
    CShadows::RenderExtraPlayerShadows();
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog121ObjFrameEnd(); // BOOTLOG121 (log only, pure reads)
#endif
}

// 0x553A10
void CRenderer::RenderRoads() {
    assert(ms_nNoOfVisibleEntities <= MAX_VISIBLE_ENTITY_PTRS);

    RwRenderStateSet(rwRENDERSTATEFOGENABLE,         RWRSTATE(TRUE));
    RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, RWRSTATE(TRUE));
    RwRenderStateSet(rwRENDERSTATECULLMODE,          RWRSTATE(rwCULLMODECULLBACK));

    DeActivateDirectional();
    SetAmbientColours();

    for (auto& entity : GetVisibleEntityPtrs()) {
        if (entity->GetIsTypeBuilding() && CModelInfo::GetModelInfo(entity->m_nModelIndex)->IsRoad()) {
            if (CPostEffects::IsVisionFXActive()) {
                CPostEffects::FilterFX_StoreAndSetDayNightBalance();
                entity->Render();
                CPostEffects::FilterFX_RestoreDayNightBalance();
            }
            else {
                entity->Render();
            }
        }
    }
}

// 0x553AA0
void CRenderer::RenderEverythingBarRoads() {
    RwRenderStateSet(rwRENDERSTATEFOGENABLE,         RWRSTATE(TRUE));
    RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, RWRSTATE(TRUE));
    RwRenderStateSet(rwRENDERSTATECULLMODE,          RWRSTATE(rwCULLMODECULLBACK));
    if (!CGame::currArea)
        RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, RWRSTATE(140u));

    assert(ms_nNoOfVisibleEntities <= MAX_VISIBLE_ENTITY_PTRS);
    for (auto& entity : GetVisibleEntityPtrs()) {
        auto* vehicle = entity->AsVehicle();
        if (entity->GetIsTypeBuilding() && CModelInfo::GetModelInfo(entity->m_nModelIndex)->IsRoad())
            continue;

        bool bInserted = false;
        if (entity->GetIsTypeVehicle() || (entity->GetIsTypePed() && CVisibilityPlugins::GetClumpAlpha(entity->GetRpClump()) != 255)) {
            // exe 0x553B47: a ped (type 3, clump alpha != 255) falls through to 0x553BA9 = the sorted-list insertion; only vehicles choose between the sorted and the underwater list
            bool bInsertIntoSortedList = true;
            if (entity->GetIsTypeVehicle()) {
                bInsertIntoSortedList = false;
                if (vehicle->IsBoat()) {
                    const auto& camMode = CCamera::GetActiveCamera().m_nMode;
                    const auto& lookDirection = TheCamera.GetLookDirection();
                    if (camMode == MODE_WHEELCAM || camMode == MODE_1STPERSON &&
                        lookDirection != LOOKING_DIRECTION_FORWARD && lookDirection != LOOKING_DIRECTION_UNKNOWN_1 ||
                        CVisibilityPlugins::GetClumpAlpha(entity->GetRpClump()) != 255
                    )
                    {
                        bInsertIntoSortedList = true;
                    }
                }
                else if (!vehicle->physicalFlags.bTouchingWater) {
                    bInsertIntoSortedList = true;
                }
            }
            // 0x553BE8 (underwater list: z, x, y) / 0x553C29 (sorted list: z, y, x)
            const float fMagnitude = bInsertIntoSortedList
                ? ExeDistanceZYX(ms_vecCameraPosition, entity->GetPosition())
                : ExeDistanceZXY(ms_vecCameraPosition, entity->GetPosition());
            if (bInsertIntoSortedList)
                { bInserted = CVisibilityPlugins::InsertEntityIntoSortedList(entity, fMagnitude); if (bInserted) NOTSA_LOD149(entity, 64u); } // BOOTLOG149 (log only)
            else
                { bInserted = CVisibilityPlugins::InsertEntityIntoUnderwaterList(entity, fMagnitude); if (bInserted) NOTSA_LOD149(entity, 512u); } // BOOTLOG149 (log only)
        }
        if (!bInserted)
            RenderOneNonRoad(entity);
    }
    float oldzShift = Scene.m_pRwCamera->zShift;
    RwCameraEndUpdate(Scene.m_pRwCamera);

    Scene.m_pRwCamera->zShift -= 100.0f;
    RwCameraBeginUpdate(Scene.m_pRwCamera);
    for (auto& entity : GetVisibleLodPtrs()) {
        RenderOneNonRoad(entity);
    }
    RwCameraEndUpdate(Scene.m_pRwCamera);

    Scene.m_pRwCamera->zShift = oldzShift;
    RwCameraBeginUpdate(Scene.m_pRwCamera);
}

// 0x553D00
void CRenderer::RenderFirstPersonVehicle() {
    ZoneScoped;

    if (m_pFirstPersonVehicle) {
        bool bRestoreAlphaTest = false;
        if (FindPlayerPed(0)->GetActiveWeapon().m_Type == WEAPON_MICRO_UZI) {
            bRestoreAlphaTest = true;
            RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, RWRSTATE(80u));
        }
        RwRenderStateSet(rwRENDERSTATEFOGENABLE,         RWRSTATE(TRUE));
        RwRenderStateSet(rwRENDERSTATEZWRITEENABLE,      RWRSTATE(TRUE));
        RwRenderStateSet(rwRENDERSTATEZTESTENABLE,       RWRSTATE(TRUE));
        RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, RWRSTATE(TRUE));
        RwRenderStateSet(rwRENDERSTATESRCBLEND,          RWRSTATE(rwBLENDSRCALPHA));
        RwRenderStateSet(rwRENDERSTATEDESTBLEND,         RWRSTATE(rwBLENDINVSRCALPHA));
        RenderOneNonRoad(m_pFirstPersonVehicle);
        RwRenderStateSet(rwRENDERSTATEFOGENABLE,         RWRSTATE(FALSE));
        if (bRestoreAlphaTest)
            RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, RWRSTATE(NULL));
    }
}

// 0x553E40
bool CRenderer::SetupLightingForEntity(CPhysical* entity) {
    CCarFXRenderer::SetFxEnvMapLightMult(1.0f);
    if (entity->physicalFlags.bRenderScorched) {
        WorldReplaceNormalLightsWithScorched(Scene.m_pRpWorld, 0.18f);
        return false;
    }
    entity->m_fDynamicLighting = 0.0f;
    const CVector& point = entity->GetPosition();
    float generatedLightings = CPointLights::GenerateLightsAffectingObject(&point, &entity->m_fDynamicLighting, entity);
    float lightingMultiplier = (entity->GetLightingFromCol(true) * (1.0f - 0.05f) + 0.05f) * generatedLightings;
    CCarFXRenderer::SetFxEnvMapLightMult(lightingMultiplier);
    SetLightColoursForPedsCarsAndObjects(lightingMultiplier);
    return true;
}

// 0x553F60
int32 CRenderer::SetupMapEntityVisibility(CEntity* entity, CBaseModelInfo* baseModelInfo, float fDistance, bool bIsTimeInRange) {
    if (!entity->m_bTunnelTransition) {
        if (!ms_bRenderTunnels && entity->m_bTunnel || (!ms_bRenderOutsideTunnels && !entity->m_bTunnel)) {
            return BL18_RET(RENDERER_INVISIBLE);
        }
    }

    const float fFarClipRadius = baseModelInfo->GetColModel()->GetBoundRadius() + ms_fFarClipPlane;
    // 0x553F92: `fcomp; test ah,5; jp` takes the far clip radius for prod >= radius AND for NaN (std::min keeps the product then)
    float fDrawDistanceRadius = TheCamera.m_fLODDistMultiplier * baseModelInfo->m_fDrawDistance;
    if (!(fDrawDistanceRadius < fFarClipRadius)) {
        fDrawDistanceRadius = fFarClipRadius;
    }
    float fFadingDistance = MAX_FADING_DISTANCE;
    if (!entity->GetLod()) {
        // 0x553FE3: `fcom; test ah,5; jnp` keeps the draw distance only for draw < radius (NaN takes the radius)
        const float fDrawDistance = baseModelInfo->m_fDrawDistance < fDrawDistanceRadius ? baseModelInfo->m_fDrawDistance : fDrawDistanceRadius;
        if (fDrawDistance > MAX_LOWLOD_DISTANCE)
            fFadingDistance = fDrawDistance * ExeRecip(15.0f) + 10.0f;
        if (entity->m_bIsBIGBuilding)
            fDrawDistanceRadius *= ms_lowLodDistScale;
    }

    if (!baseModelInfo->GetRwObject()) {
        if (entity->GetLod() && entity->GetLod()->GetNumLodChildren() > 1u &&
            fFadingDistance + fDistance - MAX_FADING_DISTANCE < fDrawDistanceRadius)
        {
            AddToLodRenderList(entity, fDistance);
            return BL18_RET(RENDERER_STREAMME);
        }
    }

    if (!baseModelInfo->GetRwObject() || !(fFadingDistance + fDistance - MAX_FADING_DISTANCE < fDrawDistanceRadius)) { // 0x554080: `jp` also for NaN
        if (entity->m_bDontStream)
            return BL18_RET(RENDERER_INVISIBLE);
        if (baseModelInfo->GetRwObject() && fDistance - MAX_FADING_DISTANCE < fDrawDistanceRadius) {
            if (!entity->GetRwObject()) {
                entity->CreateRwObject();
                if (!entity->GetRwObject())
                    return BL18_RET(RENDERER_INVISIBLE);
            }
            if (!entity->GetIsVisible())
                return BL18_RET(RENDERER_INVISIBLE);
            if (!entity->GetIsOnScreen() || entity->IsEntityOccluded()) {
                if (!baseModelInfo->HasBeenPreRendered()) {
                    baseModelInfo->m_nAlpha = 255;
                }
                baseModelInfo->SetHasBeenPreRendered(false);
                return BL18_RET(RENDERER_INVISIBLE);
            }
            entity->m_bDistanceFade = true;
            if (entity->GetLod() && entity->GetLod()->GetNumLodChildren() > 1u)
                AddToLodRenderList(entity, fDistance);
            else
                AddEntityToRenderList(entity, fDistance);
            return BL18_RET(RENDERER_INVISIBLE);
        }
        if (!(fDistance - MAX_STREAMING_DISTANCE < fDrawDistanceRadius) || !bIsTimeInRange || !entity->GetIsVisible()) // 0x5541F9: `jp` also for NaN
            return BL18_RET(RENDERER_INVISIBLE);
        if (!entity->GetRwObject())
            entity->CreateRwObject();
        return BL18_RET(RENDERER_STREAMME);
    }

    if (!entity->GetRwObject()) {
        entity->CreateRwObject();
        if (!entity->GetRwObject())
            return BL18_RET(RENDERER_INVISIBLE);
    }

    if (!entity->GetIsVisible())
        return BL18_RET(RENDERER_INVISIBLE);

    if (entity->GetIsOnScreen() && !entity->IsEntityOccluded()) {
        if (baseModelInfo->m_nAlpha == 255)
            entity->m_bDistanceFade = false;
        else
            entity->m_bDistanceFade = true;
        if (!entity->GetLod())
            return BL18_RET(RENDERER_VISIBLE);
        if (baseModelInfo->m_nAlpha == 255)
            entity->GetLod()->AddLodChildrenRendered();
        if (entity->GetLod()->GetNumLodChildren() <= 1u)
            return BL18_RET(RENDERER_VISIBLE);
        AddToLodRenderList(entity, fDistance);
        return BL18_RET(RENDERER_INVISIBLE);
    }
    if (!baseModelInfo->HasBeenPreRendered())
        baseModelInfo->m_nAlpha = 255;
    baseModelInfo->SetHasBeenPreRendered(false);
    return BL18_RET(RENDERER_CULLED);
}

// 0x554230
int32 CRenderer::SetupEntityVisibility(CEntity* entity, float& outDistance) {
    const int32& modelId = entity->m_nModelIndex;
    CBaseModelInfo* baseModelInfo = CModelInfo::GetModelInfo(modelId);
    CBaseModelInfo* baseAtomicModelInfo = baseModelInfo->AsAtomicModelInfoPtr();
    if (entity->GetIsTypeVehicle() && !entity->m_bTunnelTransition) {
        if (!ms_bRenderTunnels && entity->m_bTunnel || !ms_bRenderOutsideTunnels && !entity->m_bTunnel)
            return BL18_RET(RENDERER_INVISIBLE);
    }

    bool bIsTimeInRange = true;
    if (!baseAtomicModelInfo)
    {
        if (baseModelInfo->GetModelType() != MODEL_INFO_CLUMP && baseModelInfo->GetModelType() != MODEL_INFO_WEAPON)
        {
            if (FindPlayerVehicle() == entity && gbFirstPersonRunThisFrame && CReplay::Mode != MODE_PLAYBACK) {
                uint32 dwDirectionWasLooking = CCamera::GetActiveCamera().m_nDirectionWasLooking;
                CVehicle* vehicle = FindPlayerVehicle();
                if (!vehicle->IsBike() || !(vehicle->AsBike()->bikeFlags.bWheelieForCamera))
                {
                    if (dwDirectionWasLooking == 3)
                        return BL18_RET(RENDERER_CULLED);

                    if (modelId == MODEL_RHINO || modelId == MODEL_COACH || TheCamera.m_bInATunnelAndABigVehicle)
                        return BL18_RET(RENDERER_CULLED);

                    if (dwDirectionWasLooking) {
                        m_pFirstPersonVehicle = entity->AsVehicle();
                        return BL18_RET(RENDERER_CULLED);
                    }

                    if (vehicle->m_pHandlingData->m_bNo1fpsLookBehind)
                        return BL18_RET(RENDERER_CULLED);

                    if (!vehicle->IsBoat()
                        || modelId == MODEL_REEFER || modelId == MODEL_TROPIC || modelId == MODEL_PREDATOR
                        || modelId == MODEL_SKIMMER
                    ) {
                        m_pFirstPersonVehicle = entity->AsVehicle();
                        return BL18_RET(RENDERER_CULLED);
                    }
                }
            }

            if (!entity->GetRwObject()
                || !entity->GetIsVisible() && (!CMirrors::TypeOfMirror || entity->m_nModelIndex)
                || !entity->IsInCurrentArea() && entity->GetIsTypeVehicle()
            ) {
                return BL18_RET(RENDERER_INVISIBLE);
            }

            if (!entity->GetIsOnScreen() || entity->IsEntityOccluded()) {
                return BL18_RET(RENDERER_CULLED);
            }

            if (entity->m_bDrawLast) { // exe 0x5543D6: `test ah, 0x40` on the flags dword = bit 14 = m_bDrawLast (not m_bWasPostponed, bit 6)
                entity->m_bDistanceFade = false;
                AddEntityToRenderList(entity, DistanceBetweenPoints(ms_vecCameraPosition, entity->GetPosition()));
                return BL18_RET(RENDERER_INVISIBLE);
            }
            return BL18_RET(RENDERER_VISIBLE);
        }
    }
    else
    {
        if (baseModelInfo->GetModelType() == MODEL_INFO_TIME)
        {
            CTimeInfo* modelTimeInfo = baseModelInfo->GetTimeInfo();
            int32 otherTimeModel = modelTimeInfo->GetOtherTimeModel();
            if (CClock::GetIsTimeInRange(modelTimeInfo->GetTimeOn(), modelTimeInfo->GetTimeOff()))
            {
                if (otherTimeModel != -1 && CModelInfo::GetModelInfo(otherTimeModel)->GetRwObject()) {
                    baseModelInfo->m_nAlpha = 255;
                }
            }
            else
            {
                if (otherTimeModel == -1 || CModelInfo::GetModelInfo(otherTimeModel)->GetRwObject())
                {
                    entity->DeleteRwObject();
                    return BL18_RET(RENDERER_INVISIBLE);
                }
                bIsTimeInRange = false;
            }
        }
        else
        {
            if (entity->m_bDontStream)
            {
                if (!entity->GetRwObject() || !entity->GetIsVisible() && (!CMirrors::TypeOfMirror || entity->m_nModelIndex))
                {
                    return BL18_RET(RENDERER_INVISIBLE);
                }

                if (!entity->GetIsOnScreen() || entity->IsEntityOccluded())
                {
                    return BL18_RET(RENDERER_CULLED);
                }

                if (!entity->m_bDrawLast) // exe 0x554523: `test ah, 0x40` = bit 14 = m_bDrawLast
                {
                    return BL18_RET(RENDERER_VISIBLE);
                }

                if (CVisibilityPlugins::InsertEntityIntoSortedList(entity, (entity->GetPosition() - ms_vecCameraPosition).Magnitude())) NOTSA_LOD149(entity, 128u); // BOOTLOG149 (log only)
                entity->m_bDistanceFade = false;
                return BL18_RET(RENDERER_INVISIBLE);
            }
        }
    }

    if (entity->IsInCurrentArea()) {
        CVector position = entity->GetPosition();
        if (entity->GetLod()) {
            position = entity->GetLod()->GetPosition();
        }

        outDistance = ExeDistanceZYX(position, ms_vecCameraPosition); // 0x5545C0-0x5545D2: inline z, y, x sum of squares
        if (outDistance > MAX_LOD_DISTANCE) {
            const float fDrawDistanceRadius = TheCamera.m_fLODDistMultiplier * baseModelInfo->m_fDrawDistance;
            if (fDrawDistanceRadius > MAX_LOD_DISTANCE &&
                fDrawDistanceRadius + MAX_FADING_DISTANCE > outDistance
            ) {
                outDistance += fDrawDistanceRadius - MAX_LOD_DISTANCE;
            }
        }
        return SetupMapEntityVisibility(entity, baseModelInfo, outDistance, bIsTimeInRange);
    }

    return BL18_RET(RENDERER_INVISIBLE);
}

// 0x554650
int32 CRenderer::SetupBigBuildingVisibility(CEntity* entity, float& outDistance) {
    CBaseModelInfo* baseModelInfo = CModelInfo::GetModelInfo(entity->m_nModelIndex);
    bool bIsTimeInRange = true;
    if (!entity->IsInCurrentArea())
        return RENDERER_INVISIBLE;

    if (baseModelInfo->GetModelType() == MODEL_INFO_TIME)
    {
        CTimeInfo* timeInfo = baseModelInfo->GetTimeInfo();
        int32 otherTimeModel = timeInfo->GetOtherTimeModel();
        if (CClock::GetIsTimeInRange(timeInfo->GetTimeOn(), timeInfo->GetTimeOff()))
        {
            if (otherTimeModel != -1 && CModelInfo::GetModelInfo(otherTimeModel)->GetRwObject())
                baseModelInfo->m_nAlpha = 255;
        }
        else
        {
            if (otherTimeModel == -1 || CModelInfo::GetModelInfo(otherTimeModel)->GetRwObject()) {
                entity->DeleteRwObject();
                return RENDERER_INVISIBLE;
            }
            bIsTimeInRange = false;
        }
    }
    else if (baseModelInfo->GetModelType() == MODEL_INFO_VEHICLE) {
        return entity->IsVisible() && !entity->IsEntityOccluded() ? RENDERER_VISIBLE : RENDERER_INVISIBLE;
    }

    CVector entityPos = entity->GetPosition();
    if (entity->GetLod()) {
        entityPos = entity->GetLod()->GetPosition();
    }

    outDistance = ExeDistanceZYX(entityPos, ms_vecCameraPosition); // 0x554787-0x554799: inline z, y, x sum of squares
    if (!entity->HasLodChildrenRendered()) {
        int32 visibility = SetupMapEntityVisibility(entity, baseModelInfo, outDistance, bIsTimeInRange);
        if (visibility != RENDERER_VISIBLE || entity->GetNumLodChildren() <= 1u) {
            return visibility;
        }
        if (entity->GetLod() && baseModelInfo->m_nAlpha == 255) {
            entity->GetLod()->AddLodChildrenRendered();
        }
        AddToLodRenderList(entity, outDistance);
        return RENDERER_INVISIBLE;
    }

    if (entity->GetLod())
        entity->GetLod()->AddLodChildrenRendered();

    if (entity->GetNumLodChildren() <= 1u) {
        entity->ResetLodChildrenRendered();
    } else {
        NOTSA_LOD149(entity, 16u); // BOOTLOG149 (log only)
        ms_pLodRenderList->entity = entity;
        ms_pLodRenderList->distance = outDistance;
        ms_pLodRenderList++;
    }

    if (!entity->GetRwObject())
        entity->CreateRwObject();

    return RENDERER_STREAMME;
}

template<bool CheckIsVisible>
void I_ScanSectorList_ListModels(int32 sectorX, int32 sectorY) {
    CRenderer::SetupScanLists(sectorX, sectorY);
    reinterpret_cast<tScanLists*>(&PC_Scratch)->VisitLists([&]<typename PtrListType>(PtrListType& list) {
        for (auto* const entity : list) {
            if (entity->IsScanCodeCurrent()) {
                continue;
            }
            entity->SetCurrentScanCode();
            if (!entity->IsInCurrentArea()) {
                continue;
            }
            if constexpr (CheckIsVisible) {
                if (!entity->IsVisible()) {
                    continue;
                }
            }
            *gpOutEntitiesForGetObjectsInFrustum = entity;
            gpOutEntitiesForGetObjectsInFrustum++;
        }
    });
}

// 0x5535D0
void CRenderer::ScanSectorList_ListModels(int32 sectorX, int32 sectorY) {
    I_ScanSectorList_ListModels<false>(sectorX, sectorY);
}

// 0x553650
void CRenderer::ScanSectorList_ListModelsVisible(int32 sectorX, int32 sectorY) {
    I_ScanSectorList_ListModels<true>(sectorX, sectorY);
}

// 0x554840
void CRenderer::ScanSectorList(int32 sectorX, int32 sectorY) {
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog10Sector(sectorX, sectorY);
    notsa::rr::BootLog19Sector(sectorX, sectorY); // BOOTLOG19: only the real ScanSectorList entry
    notsa::rr::BootLog21Sector(sectorX, sectorY);
#endif
    bool bRequestModel = false;
    float fDistanceX = CWorld::GetSectorPosX(sectorX) - ms_vecCameraPosition.x;
    float fDistanceY = CWorld::GetSectorPosY(sectorY) - ms_vecCameraPosition.y;
    float fAngleInRadians = X87R(x87::atan2(-fDistanceX, fDistanceY) - ms_fCameraHeading);
    if (CVector2D(fDistanceX, fDistanceY).SquaredMagnitude() < MAX_STREAMING_RADIUS_SQUARED ||
        X87R(std::fabs(CGeneral::LimitRadianAngleExt(fAngleInRadians))) < (double)STREAMING_ANGLE_THRESHOLD_RAD // x87: 0x53CB50 leaves the result unrounded in ST0
    ) {
        bRequestModel = true;
    }

    CRenderer::SetupScanLists(sectorX, sectorY);
    // exe [esp+0x18]: one stack slot for the whole call. SetupEntityVisibility does not write it on every path that returns RENDERER_VISIBLE (vehicles, peds, clumps, don't-stream
    // objects), AddEntityToRenderList then uses the distance of the previous entity (0x5549CD)
    float fDistance = 0.0f;
    reinterpret_cast<tScanLists*>(&PC_Scratch)->VisitLists([&]<typename PtrListType>(PtrListType& list) {
#ifdef NOTSA_STATEHASH
        int lt187Idx = 0; // BOOTLOG187 (log only)
        const char* const lt187Kind = std::is_same_v<PtrListType, CPtrListSingleLink<CBuilding*>> ? "buildings" : std::is_same_v<PtrListType, CPtrListDoubleLink<CObject*>> ? "objects(overlap)" : std::is_same_v<PtrListType, CPtrListDoubleLink<CVehicle*>> ? "vehicles" : std::is_same_v<PtrListType, CPtrListDoubleLink<CPed*>> ? "peds" : "dummies";
#endif
        for (auto* const entity : list) {
#ifdef NOTSA_STATEHASH
            notsa::rr::BootLog187Ctx(entity, sectorX, sectorY, lt187Kind, lt187Idx++);
#endif
            if (entity->IsScanCodeCurrent())
                continue;

            entity->SetCurrentScanCode() ;
            entity->m_bOffscreen = false;
            bool bInvisibleEntity = false;
#ifdef NOTSA_STATEHASH
            const int bl18Before = notsa::rr::BootLog18ScanBegin(entity, sectorX, sectorY);
            const bool want79 = notsa::rr::Mr79Want(entity->m_nModelIndex); // BOOTLOG79 E row (log only)
            const int st79 = want79 ? (int)CStreaming::GetInfo(entity->m_nModelIndex).m_LoadState : -1;
#endif
            const auto visResult = SetupEntityVisibility(entity, fDistance);
            switch (visResult) {
            case RENDERER_INVISIBLE: {
                if (entity->GetIsTypeObject()) {
                    auto* atomicModelInfo = CModelInfo::GetModelInfo(entity->m_nModelIndex)->AsAtomicModelInfoPtr();
                    if (atomicModelInfo && atomicModelInfo->IsGlass()) {
                        bInvisibleEntity = true;
                    }
                }
                break;
            }
            case RENDERER_VISIBLE: {
                AddEntityToRenderList(entity, fDistance);
                break;
            }
            case RENDERER_CULLED: {
                bInvisibleEntity = true;
                break;
            }
            case RENDERER_STREAMME: {
                if (CStreaming::ms_disableStreaming || !entity->GetIsOnScreen() || ms_bInTheSky)
                    break;

                if (bRequestModel) {
                    if (CStreaming::GetInfo(entity->m_nModelIndex).IsLoaded()) {
                        CStreaming::RequestModel(entity->m_nModelIndex, 0);
                        break;
                    } else if (!entity->IsEntityOccluded()) {
#ifdef NOTSA_STATEHASH
                        notsa::rr::BootLog10Ctx(entity, "ScanSectorList(STREAMME,priority)"); // BOOTLOG13: the Ctx first, so that the P row names the entity
                        notsa::rr::BootLog11Prio("ScanSectorList:STREAMME SetLoadingPriority(1)", (int)m_loadingPriority, 1);
#endif
                        SetLoadingPriority(1);
                        CStreaming::RequestModel(entity->m_nModelIndex, 0);
#ifdef NOTSA_STATEHASH
                        notsa::rr::BootLog10Ctx(nullptr, nullptr);
#endif
                        break;
                    }
                }

                if (!m_loadingPriority || CStreaming::ms_numModelsRequested < 1) {
#ifdef NOTSA_STATEHASH
                    notsa::rr::BootLog10Ctx(entity, "ScanSectorList(STREAMME)");
#endif
                    CStreaming::RequestModel(entity->m_nModelIndex, 0);
#ifdef NOTSA_STATEHASH
                    notsa::rr::BootLog10Ctx(nullptr, nullptr);
#endif
                }

                break;
            }
            default:
                break;
            }
#ifdef NOTSA_STATEHASH
            notsa::rr::BootLog18ScanEnd(entity, bl18Before, (int)visResult, bRequestModel, fDistance);
            notsa::rr::BootLog46Scan(entity, (int)visResult, notsa::rr::BootLog18SiteNow(), sectorX, sectorY); // BOOTLOG46 (log only)
            if (want79) notsa::rr::BootLog79Vis(entity, "sector", sectorX, sectorY, (int)visResult, fDistance, bRequestModel, st79); // BOOTLOG79 E row (log only)
#endif

            if (!bInvisibleEntity)
                continue;

            entity->m_bOffscreen = true;
            if (entity->m_bHasPreRenderEffects) {
                float fDrawDistance = MAX_INVISIBLE_ENTITY_DISTANCE;
                CVector2D distance = ms_vecCameraPosition - entity->GetPosition();
                if (entity->GetIsTypeVehicle()) {
                    if (entity->AsVehicle()->vehicleFlags.bAlwaysSkidMarks) {
                        fDrawDistance = MAX_INVISIBLE_VEHICLE_DISTANCE;
                    }
                }
                if (distance.x > -fDrawDistance && distance.x < fDrawDistance &&
                    distance.y > -fDrawDistance && distance.y < fDrawDistance
                ) {
                    if (ms_nNoOfInVisibleEntities < MAX_INVISIBLE_ENTITY_PTRS - 1) {
#ifdef NOTSA_STATEHASH
                        notsa::rr::BootLog145Invis(entity); // BOOTLOG145 (log only)
#endif
                        NOTSA_LOD149(entity, 8u); // BOOTLOG149 (log only)
                        ms_aInVisibleEntityPtrs[ms_nNoOfInVisibleEntities] = entity;
                        ms_nNoOfInVisibleEntities++;
                    }
                }
            }
        }
    });
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog187Ctx(nullptr, 0, 0, nullptr, -1); // BOOTLOG187 (log only)
#endif
}

// 0x554B10
void CRenderer::ScanBigBuildingList(int32 sectorX, int32 sectorY) {
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog21LodSector(sectorX, sectorY); // BOOTLOG21 W row (log only)
#endif
    if (sectorX < 0 || sectorY < 0 || sectorX >= MAX_LOD_PTR_LISTS_X || sectorY >= MAX_LOD_PTR_LISTS_Y)
        return;

#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog10Sector(sectorX, sectorY); // lod sector coordinates
#endif
    bool bRequestModel = false;
    float fDistanceX = CWorld::GetLodSectorPosX(sectorX) - ms_vecCameraPosition.x;
    float fDistanceY = CWorld::GetLodSectorPosY(sectorY) - ms_vecCameraPosition.y;
    float fAngleInRadians = X87R(x87::atan2(-fDistanceX, fDistanceY) - ms_fCameraHeading);
    if (CVector2D(fDistanceX, fDistanceY).SquaredMagnitude() < MAX_BIGBUILDING_STREAMING_RADIUS_SQUARED ||
        X87R(std::fabs(CGeneral::LimitRadianAngleExt(fAngleInRadians))) <= (double)BIGBUILDING_STREAMING_ANGLE_THRESHOLD_RAD // x87: 0x53CB50 leaves the result unrounded in ST0
    ) {
        bRequestModel = true;
    }

    float fDistance = 0.0f; // exe [esp+0x10]: one stack slot for the whole call (SetupBigBuildingVisibility returns RENDERER_VISIBLE for vehicles without writing it)
    for (auto* const entity : CWorld::GetLodPtrList(sectorX, sectorY)) {
        if (entity->IsScanCodeCurrent())
            continue;

        entity->SetCurrentScanCode();

#ifdef NOTSA_STATEHASH
        const bool want79 = notsa::rr::Mr79Want(entity->m_nModelIndex); // BOOTLOG79 E row (log only)
        const int st79 = want79 ? (int)CStreaming::GetInfo(entity->m_nModelIndex).m_LoadState : -1;
        const auto vis79 = SetupBigBuildingVisibility(entity, fDistance);
        struct Vis79Row { // the row after the switch (every case breaks to its end)
            bool on; CEntity* e; int sx, sy, vis, st; const float& d; bool req;
            ~Vis79Row() { if (on) notsa::rr::BootLog79Vis(e, "big", sx, sy, vis, d, req, st); }
        } vis79row{ want79, entity, sectorX, sectorY, (int)vis79, st79, fDistance, bRequestModel };
        switch (vis79) {
#else
        switch (SetupBigBuildingVisibility(entity, fDistance)) {
#endif
        case RENDERER_CULLED:
        case RENDERER_INVISIBLE:
            break;
        case RENDERER_STREAMME:
            if (!CStreaming::ms_disableStreaming && bRequestModel) {
#ifdef NOTSA_STATEHASH
                notsa::rr::BootLog10Ctx(entity, "ScanBigBuildingList");
#endif
                CStreaming::RequestModel(entity->m_nModelIndex, 0);
#ifdef NOTSA_STATEHASH
                notsa::rr::BootLog10Ctx(nullptr, nullptr);
#endif
            }
            break;
        case RENDERER_VISIBLE:
            AddEntityToRenderList(entity, fDistance + 0.01f);
            entity->m_bOffscreen = false;
            break;
        default:
            assert(false);
            break;
        }
    }
}

// 0x554EB0
bool CRenderer::ShouldModelBeStreamed(CEntity* entity, const CVector& point, float farClip) {
    if (!entity->IsInCurrentArea())
        return false;

    CBaseModelInfo* modelInfo = CModelInfo::GetModelInfo(entity->m_nModelIndex);
    CTimeInfo* timeInfo = modelInfo->GetTimeInfo();
    if (timeInfo && !CClock::GetIsTimeInRange(timeInfo->GetTimeOn(), timeInfo->GetTimeOff()))
        return false;

    // exe 0x554F10-0x554F5C: dist = sqrt((dz*dz + dy*dy) + dx*dx) at 24-bit precision (the sum order matters for the last bit)
    const CVector delta = entity->GetPosition() - point;
    const float fMagnitude = std::sqrt((delta.z * delta.z + delta.y * delta.y) + delta.x * delta.x);
    const float fDrawDistanceRadius = TheCamera.m_fLODDistMultiplier * modelInfo->m_fDrawDistance;
    if (!(fMagnitude > modelInfo->GetColModel()->GetBoundRadius() + farClip) && fDrawDistanceRadius > fMagnitude) // exe 0x554F6B: fcompp + `test ah, 0x41; jne` passes on <, == AND unordered (NaN), i.e. !(a > b)
        return true;

    return false;
}

// 0x555680
template<typename PtrListType>
void CRenderer::ScanPtrList_RequestModels(PtrListType& list) {
    for (auto* const entity : list) {
        if (!entity->IsScanCodeCurrent()) {
            entity->SetCurrentScanCode() ;
            if (ShouldModelBeStreamed(entity, ms_vecCameraPosition, ms_fFarClipPlane)) {
#ifdef NOTSA_STATEHASH
                notsa::rr::BootLog10Ctx(entity, "ScanPtrList_RequestModels");
#endif
                CStreaming::RequestModel(entity->m_nModelIndex, gnRendererModelRequestFlags);
#ifdef NOTSA_STATEHASH
                notsa::rr::BootLog10Ctx(nullptr, nullptr);
#endif
            }
        }
    }
}

// 0x5556E0
void CRenderer::ConstructRenderList() {
    ZoneScoped;

    const auto& camPos = TheCamera.GetPosition();

    eZoneAttributes zoneAttributes = CCullZones::FindTunnelAttributesForCoors(camPos);
    ms_bRenderTunnels = (zoneAttributes & (eZoneAttributes::TUNNEL | eZoneAttributes::TUNNEL_TRANSITION)) != 0;
    if ((zoneAttributes & eZoneAttributes::TUNNEL_TRANSITION) || !(zoneAttributes & eZoneAttributes::TUNNEL))
        ms_bRenderOutsideTunnels = true;
    else
        ms_bRenderOutsideTunnels = false;

    ms_lowLodDistScale = 1.0f;
    ms_bInTheSky = false;

    CPlayerPed* player = FindPlayerPed();
    if (player && player->GetAreaCode() == AREA_CODE_NORMAL_WORLD) {
        float fGroundHeightZ = TheCamera.CalculateGroundHeight(eGroundHeightType::ENTITY_BB_BOTTOM);
        float fPlayerHeightZ = player->GetPosition().z;

        if (fPlayerHeightZ - fGroundHeightZ > 50.0f) {
            fGroundHeightZ = TheCamera.CalculateGroundHeight(eGroundHeightType::ENTITY_BB_TOP);
            if (fPlayerHeightZ - fGroundHeightZ > 10.0f && FindPlayerVehicle()) {
                ms_bInTheSky = true;
            }
        }

        if (camPos.z > LOWLOD_CAMERA_HEIGHT_THRESHOLD) {
            float fScale = (camPos.z - LOWLOD_CAMERA_HEIGHT_THRESHOLD) / (250.0f - LOWLOD_CAMERA_HEIGHT_THRESHOLD);
            if (fScale > 1.0f) { // 0x555811: `fcom 1.0; test ah,0x41; jne` keeps the ratio for <= 1 and NaN (std::min(1, NaN) gave 1)
                fScale = 1.0f;
            }
            ms_lowLodDistScale = fScale * (2.2f - 1.0f) + 1.0f;
        }
    }

    ms_lowLodDistScale *= CTimeCycle::m_CurrentColours.m_fLodDistMult;
    CMirrors::BeforeConstructRenderList();
    COcclusion::ProcessBeforeRendering();
    ms_nNoOfVisibleEntities = 0;
    ms_nNoOfVisibleLods = 0;
    ms_nNoOfInVisibleEntities = 0;
    ms_vecCameraPosition = camPos;
    ms_fCameraHeading = TheCamera.GetHeading();
    ms_fFarClipPlane = TheCamera.m_pRwCamera->farPlane;
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog149Begin(); // BOOTLOG149 (log only)
#endif
    ResetLodRenderLists();
    ScanWorld();
    ProcessLodRenderLists();
    CStreaming::StartRenderEntities();
}

// 0x555900
void CRenderer::ScanSectorList_RequestModels(int32 sectorX, int32 sectorY) {
    if (sectorX >= 0 && sectorY >= 0 && sectorX < MAX_SECTORS_X && sectorY < MAX_SECTORS_Y) {
        auto& sector = CWorld::GetSector(sectorX, sectorY);
#ifdef NOTSA_STATEHASH
        notsa::rr::BootLog10Sector(sectorX, sectorY);
#endif
        ScanPtrList_RequestModels(sector.Buildings);
        ScanPtrList_RequestModels(sector.Dummies);
        ScanPtrList_RequestModels(CWorld::GetRepeatSector(sectorX, sectorY).Objects);
    }
}

// 0x554FE0
void CRenderer::ScanWorld() {
    const float& farPlane = TheCamera.m_pRwCamera->farPlane;
    const float& width  = TheCamera.m_pRwCamera->viewWindow.x;
    const float& height = TheCamera.m_pRwCamera->viewWindow.y;

    CVector frustumPoints[13]{};
    frustumPoints[0] = CVector(0.0f, 0.0f, 0.0f);

    frustumPoints[1].x = frustumPoints[4].x = -(farPlane * width);
    frustumPoints[1].y = frustumPoints[2].y = farPlane * height;

    frustumPoints[2].x = frustumPoints[3].x = farPlane * width;

    frustumPoints[3].y = frustumPoints[4].y = -(farPlane * height);

    frustumPoints[1].z = frustumPoints[2].z = frustumPoints[3].z = frustumPoints[4].z = farPlane;

    // Clear the rest of the array
    for (auto i = 5u; i < std::size(frustumPoints); i++) {
        frustumPoints[i] = CVector(0.0f, 0.0f, 0.0f);
    }

    m_pFirstPersonVehicle = nullptr;
    CVisibilityPlugins::InitAlphaEntityList();

    CWorld::AdvanceCurrentScanCode();
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog18CsFrame();
#endif

    NOTSA_GLOBAL_LOCAL(lastCameraPosition, 0xB76888, (CVector), {});
    NOTSA_GLOBAL_LOCAL(lastCameraForward, 0xB7687C, (CVector), {});

    // 0x5550E0-0x555159: unused flag (0xB745C8): |delta|^2 (z, x, y) < 16 and dot(forward, last forward) (z, x, y) > 0.98
    const CVector& camPos = TheCamera.GetPosition();
    const x87d dX = camPos.x - lastCameraPosition.x;
    const x87d dY = camPos.y - lastCameraPosition.y;
    const x87d dZ = camPos.z - lastCameraPosition.z;
    const CVector& camForward = TheCamera.m_mCameraMatrix.GetForward();
    static bool bUnusedBool = false;
    if (!(dZ * dZ + dX * dX + dY * dY < (x87d)16.0f) || !(camForward.z * lastCameraForward.z + camForward.x * lastCameraForward.x + camForward.y * lastCameraForward.y > 0.98f))
        bUnusedBool = false;
    else
        bUnusedBool = true;

    lastCameraPosition = TheCamera.GetPosition();
    lastCameraForward = TheCamera.m_mCameraMatrix.GetForward();
    // 0x5551D1-0x555431: p * 300 is rounded to a float, then multiplied by the float 1 / farPlane (fld1; fdiv; fmul) = ExeDivide; the near copies (7, 8, 11, 12) are x, y * 0.2f (0x858CC4), not / 5
    frustumPoints[5] = ExeDivide(frustumPoints[1] * MAX_LOD_DISTANCE, farPlane);
    frustumPoints[7].x = frustumPoints[5].x * 0.2f;
    frustumPoints[7].y = frustumPoints[5].y * 0.2f;
    frustumPoints[7].z = frustumPoints[5].z;

    frustumPoints[6] = ExeDivide(frustumPoints[2] * MAX_LOD_DISTANCE, farPlane);
    frustumPoints[8].x = frustumPoints[6].x * 0.2f;
    frustumPoints[8].y = frustumPoints[6].y * 0.2f;
    frustumPoints[8].z = frustumPoints[6].z;

    frustumPoints[9] = ExeDivide(frustumPoints[3] * MAX_LOD_DISTANCE, farPlane);
    frustumPoints[11].x = frustumPoints[9].x * 0.2f;
    frustumPoints[11].y = frustumPoints[9].y * 0.2f;
    frustumPoints[11].z = frustumPoints[9].z;

    frustumPoints[10] = ExeDivide(frustumPoints[4] * MAX_LOD_DISTANCE, farPlane);
    frustumPoints[12].x = frustumPoints[10].x * 0.2f;
    frustumPoints[12].y = frustumPoints[10].y * 0.2f;
    frustumPoints[12].z = frustumPoints[10].z;
    RwV3dTransformPoints(frustumPoints, frustumPoints, 13, TheCamera.GetRwMatrix());
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog11Prio("ScanWorld:m_loadingPriority=0", (int)m_loadingPriority, 0);
#endif
    m_loadingPriority = 0;

    CVector2D points[5] = {
        { CWorld::GetSectorfX(frustumPoints[0].x),  CWorld::GetSectorfY(frustumPoints[0].y)  },
        { CWorld::GetSectorfX(frustumPoints[5].x),  CWorld::GetSectorfY(frustumPoints[5].y)  },
        { CWorld::GetSectorfX(frustumPoints[6].x),  CWorld::GetSectorfY(frustumPoints[6].y)  },
        { CWorld::GetSectorfX(frustumPoints[9].x),  CWorld::GetSectorfY(frustumPoints[9].y)  },
        { CWorld::GetSectorfX(frustumPoints[10].x), CWorld::GetSectorfY(frustumPoints[10].y) },
    };
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog21Scan(points, frustumPoints);
#endif
    CWorldScan::ScanWorld(points, (int)std::size(points), ScanSectorList);
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog21ScanEnd();
#endif

    points[0].x = CWorld::GetLodSectorfX(frustumPoints[0].x);
    points[0].y = CWorld::GetLodSectorfY(frustumPoints[0].y);

    points[1].x = CWorld::GetLodSectorfX(frustumPoints[1].x);
    points[1].y = CWorld::GetLodSectorfY(frustumPoints[1].y);

    points[2].x = CWorld::GetLodSectorfX(frustumPoints[2].x);
    points[2].y = CWorld::GetLodSectorfY(frustumPoints[2].y);

    points[3].x = CWorld::GetLodSectorfX(frustumPoints[3].x);
    points[3].y = CWorld::GetLodSectorfY(frustumPoints[3].y);

    points[4].x = CWorld::GetLodSectorfX(frustumPoints[4].x);
    points[4].y = CWorld::GetLodSectorfY(frustumPoints[4].y );

#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog21Lod(points, frustumPoints); // BOOTLOG21 (log only, pure reads)
#endif
    CWorldScan::ScanWorld(points, (int)std::size(points), ScanBigBuildingList);
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog21LodEnd();
#endif
}

// returns objects count
// 0x554C60
int32 CRenderer::GetObjectsInFrustum(CEntity** outEntities, float farPlane, RwMatrix* transformMatrix)
{
    CVector frustumPoints[13]{};
    const float& width = TheCamera.m_pRwCamera->viewWindow.x;
    const float& height = TheCamera.m_pRwCamera->viewWindow.y;
    frustumPoints[0] = CVector(0.0f, 0.0f, 0.0f);
    frustumPoints[1].x = frustumPoints[4].x = -(farPlane * width);
    frustumPoints[1].y = frustumPoints[2].y = farPlane * height;
    frustumPoints[2].x = frustumPoints[3].x = farPlane * width;
    frustumPoints[3].y = frustumPoints[4].y = -(farPlane * height);
    frustumPoints[1].z = frustumPoints[2].z = frustumPoints[3].z = frustumPoints[4].z = farPlane;
    for (auto i = 5u; i < std::size(frustumPoints); i++) {
        frustumPoints[i] = CVector(0.0f, 0.0f, 0.0f);
    }

    CWorld::AdvanceCurrentScanCode();

    RwMatrix* theTransformMatrix = transformMatrix;
    if (!theTransformMatrix)
        theTransformMatrix = TheCamera.GetRwMatrix();
    ms_vecCameraPosition = TheCamera.GetPosition();
    ms_fFarClipPlane = MAX_LOD_DISTANCE;
    if (theTransformMatrix->at.z > 0.0f) {
        frustumPoints[1] = frustumPoints[4];
        frustumPoints[2] = frustumPoints[3];
    }
    RwV3dTransformPoints(frustumPoints, frustumPoints, 13, theTransformMatrix);
    gpOutEntitiesForGetObjectsInFrustum = outEntities;
    CVector2D points[3];
    for (auto i = 0u; i < std::size(points); i++) {
        points[i].x = CWorld::GetSectorfX(frustumPoints[i].x);
        points[i].y = CWorld::GetSectorfY(frustumPoints[i].y);
    }
    if (transformMatrix)
        CWorldScan::ScanWorld(points, (int)std::size(points), ScanSectorList_ListModels);
    else
        CWorldScan::ScanWorld(points, (int)std::size(points), ScanSectorList_ListModelsVisible);
    return gpOutEntitiesForGetObjectsInFrustum - outEntities;
}

// 0x555960
void CRenderer::RequestObjectsInFrustum(RwMatrix* transformMatrix, int32 modelRequestFlags) {
    const float& farPlane = TheCamera.m_pRwCamera->farPlane;
    const float& width  = TheCamera.m_pRwCamera->viewWindow.x;
    const float& height = TheCamera.m_pRwCamera->viewWindow.y;

    CVector frustumPoints[13]{};
    frustumPoints[0] = CVector(0.0f, 0.0f, 0.0f);
    frustumPoints[1].x = frustumPoints[4].x = -(farPlane * width);
    frustumPoints[1].y = frustumPoints[2].y = farPlane * height;
    frustumPoints[2].x = frustumPoints[3].x = farPlane * width;
    frustumPoints[3].y = frustumPoints[4].y = -(farPlane * height);
    frustumPoints[1].z = frustumPoints[2].z = frustumPoints[3].z = frustumPoints[4].z = farPlane;
    for (auto i = 5u; i < std::size(frustumPoints); i++) {
        frustumPoints[i] = CVector(0.0f, 0.0f, 0.0f);
    }

    CWorld::AdvanceCurrentScanCode();

    if (!transformMatrix) {
        transformMatrix = TheCamera.GetRwMatrix();
    }
    ms_vecCameraPosition = transformMatrix->pos;
    ms_fFarClipPlane = MAX_LOD_DISTANCE;
    gnRendererModelRequestFlags = modelRequestFlags;
    // 0x555A7B: `fcomp 0.0; test ah,0x41; jp` takes the "at.z > 0" arm for NaN too; the points are (p * 300) * float(1 / farPlane) (ExeDivide), not a division
    if (!(transformMatrix->at.z <= 0.0f)) {
        frustumPoints[5] = ExeDivide(frustumPoints[4] * MAX_LOD_DISTANCE, farPlane);
        frustumPoints[6] = ExeDivide(frustumPoints[3] * MAX_LOD_DISTANCE, farPlane);
    }
    else {
        frustumPoints[5] = ExeDivide(frustumPoints[1] * MAX_LOD_DISTANCE, farPlane);
        frustumPoints[6] = ExeDivide(frustumPoints[2] * MAX_LOD_DISTANCE, farPlane);
    }
    RwV3dTransformPoints(frustumPoints, frustumPoints, (int)std::size(frustumPoints), transformMatrix);
    CVector2D points[3] = {
        { CWorld::GetSectorfX(frustumPoints[0].x), CWorld::GetSectorfY(frustumPoints[0].y) },
        { CWorld::GetSectorfX(frustumPoints[5].x), CWorld::GetSectorfY(frustumPoints[5].y) },
        { CWorld::GetSectorfX(frustumPoints[6].x), CWorld::GetSectorfY(frustumPoints[6].y) },
    };
    CWorldScan::ScanWorld(points, std::size(points), ScanSectorList_RequestModels);
}

// modelRequestFlags is always set to `STREAMING_LOADING_SCENE` when this function is called
// 0x555CB0
void CRenderer::RequestObjectsInDirection(const CVector& posn, float angle, int32 modelRequestFlags)
{
    RwMatrix matrix {
        .right = { 1.0f, 0.0f, 0.0f },
        .flags = rwMATRIXINTERNALIDENTITY | rwMATRIXTYPEORTHONORMAL,
        .up =    { 0.0f, 1.0f, 0.0f },
        .at =    { 0.0f, 0.0f, 1.0f },
        .pos =   { 0.0f, 0.0f, 0.0f },
    };
    RwV3d axis = { 1.0f, 0.0f, 0.0f };
    RwMatrixRotate(&matrix, &axis, 90.0f, rwCOMBINEREPLACE);
    angle = RadiansToDegrees(angle) + 180.0f; // exe: angle * 57.2957763671875 (0x859878) + 180.0
    axis = { 0.0f, 0.0f, 1.0f };
    RwMatrixRotate(&matrix, &axis, angle, rwCOMBINEPOSTCONCAT);
    RwMatrixTranslate(&matrix, &posn, rwCOMBINEPOSTCONCAT);
    RequestObjectsInFrustum(&matrix, modelRequestFlags);
}

// 0x553540
void CRenderer::SetupScanLists(int32 sectorX, int32 sectorY) {
    auto& repeatSector = CWorld::GetRepeatSector(sectorX, sectorY);
    auto* scanLists    = reinterpret_cast<tScanLists*>(&PC_Scratch);
    if (sectorX >= 0 && sectorY >= 0 && sectorX < MAX_SECTORS_X && sectorY < MAX_SECTORS_Y) {
        auto& sector             = CWorld::GetSector(sectorX, sectorY);
        scanLists->buildingsList = &sector.Buildings;
        scanLists->objectsList   = &repeatSector.Objects;
        scanLists->vehiclesList  = &repeatSector.Vehicles;
        scanLists->pedsList      = &repeatSector.Peds;
        scanLists->dummiesList   = &sector.Dummies;
    } else {
        // sector x and y are out of bounds
        scanLists->buildingsList = nullptr;
        scanLists->objectsList   = &repeatSector.Objects;
        scanLists->vehiclesList  = &repeatSector.Vehicles;
        scanLists->pedsList      = &repeatSector.Peds;
        scanLists->dummiesList   = nullptr;
    }
}
