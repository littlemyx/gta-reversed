#include "StdInc.h"

#include <cfloat>

#include "PedGeometryAnalyser.h"
#include "InteriorManager_c.h"
#include "game_sa/DetachedShared.h"
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h" // BOOTLOG167
#endif
#line 7

//! Margin by which the bounding boxes are inflated by (0x8D22B0, 0.35f)
//! NOTE: `ComputeRouteRoundEntityBoundingBox` temporarily overrides this global
static NOTSA_GLOBAL_ALIAS(s_BoundingBoxMargin, 0x8D22B0, (float), notsa::shared::BoundingBoxMargin);

void CPedGeometryAnalyser::InjectHooks() {
    RH_ScopedClass(CPedGeometryAnalyser);
    RH_ScopedCategoryGlobal();

    RH_ScopedOverloadedInstall(CanPedJumpObstacle, "", 0x5F1B00, bool(*)(const CPed&,const CEntity&));
    RH_ScopedOverloadedInstall(CanPedJumpObstacle, "contacted", 0x5F32D0, bool(*)(const CPed&,const CEntity&,const CVector&,const CVector&));
    RH_ScopedInstall(CanPedTargetPed, 0x5F1C40);
    RH_ScopedInstall(CanPedTargetPoint, 0x5F1B70);
    RH_ScopedInstall(ComputeBuildingHitPoints, 0x5F1E30);
    RH_ScopedInstall(ComputeClearTarget, 0x5F5D80);
    RH_ScopedOverloadedInstall(ComputeClosestSurfacePoint, "ped", 0x5F3B70, bool (*)(const CPed& ped, CEntity& entity, CVector& point));
    RH_ScopedOverloadedInstall(ComputeClosestSurfacePoint, "posn", 0x5F36F0, bool(*)(const CVector&,CEntity&,CVector&));
    RH_ScopedOverloadedInstall(ComputeClosestSurfacePoint, "rect", 0x5F2C10, bool(*)(const CVector&,const CVector*,CVector&));
    RH_ScopedInstall(ComputeEntityBoundingBoxCentreUncached, 0x5F1600);
    RH_ScopedInstall(ComputeEntityBoundingBoxCentreUncachedAll, 0x5F3B40);
    RH_ScopedInstall(ComputeEntityBoundingBoxCorners, 0x5F3650);
    RH_ScopedInstall(ComputeEntityBoundingBoxCornersUncached, 0x5F1FA0);
    RH_ScopedInstall(ComputeEntityBoundingBoxPlanes, 0x5F3660);
    RH_ScopedInstall(ComputeEntityBoundingBoxPlanesUncached, 0x5F1670);
    RH_ScopedInstall(ComputeEntityBoundingBoxPlanesUncachedAll, 0x5F2B80);
    RH_ScopedInstall(ComputeEntityBoundingBoxSegmentPlanes, 0x5F36A0);
    RH_ScopedInstall(ComputeEntityBoundingBoxSegmentPlanesUncached, 0x5F1750);
    RH_ScopedInstall(ComputeEntityBoundingBoxSegmentPlanesUncachedAll, 0x5F2BC0);
    RH_ScopedInstall(ComputeEntityBoundingSphere, 0x5F3C20);
    RH_ScopedInstall(ComputeMoveDirToAvoidEntity, 0x5F3730);
    RH_ScopedInstall(ComputeEntityDirs, 0x5F1500);
    RH_ScopedOverloadedInstall(ComputeEntityHitSide, "1", 0x5F3BC0, int32 (*)(const CPed& ped, CEntity& entity));
    RH_ScopedOverloadedInstall(ComputeEntityHitSide, "2", 0x5F1450, int32 (*)(const CVector& point1, const CVector* point2, const float* x));
    RH_ScopedOverloadedInstall(ComputeEntityHitSide, "3", 0x5F3AC0, int32 (*)(const CVector& point, CEntity& entity));
    RH_ScopedOverloadedInstall(ComputePedHitSide, "physical", 0x5F3640, int32(*)(const CPed&,const CPhysical&));
    RH_ScopedOverloadedInstall(ComputePedHitSide, "posn", 0x5F1E70, int32(*)(const CPed&,const CVector&));
    RH_ScopedInstall(ComputePedShotSide, 0x5F13F0);
    RH_ScopedOverloadedInstall(ComputeRouteRoundEntityBoundingBox, "1", 0x5F6110, int32(*)(const CPed&,CEntity&,const CVector&,CPointRoute&,int32));
    RH_ScopedOverloadedInstall(ComputeRouteRoundEntityBoundingBox, "2", 0x5F3DD0, int32(*)(const CPed&,const CVector&,CEntity&,const CVector&,CPointRoute&,int32));
    RH_ScopedInstall(ComputeRouteRoundSphere, 0x5F1890);
    RH_ScopedOverloadedInstall(GetIsLineOfSightClear, "ped", 0x5F5A30, bool(*)(const CPed&,const CVector&,CEntity&,float&));
    RH_ScopedOverloadedInstall(GetIsLineOfSightClear, "v3d", 0x5F2F00, bool(*)(const CVector&,const CVector&,CEntity&));
    RH_ScopedInstall(GetNearestPed, 0x5F3590);
    RH_ScopedInstall(IsEntityBlockingTarget, 0x5F3970);
    RH_ScopedInstall(IsInAir, 0x5F1CB0);
    RH_ScopedInstall(IsWanderPathClear, 0x5F2F70);
    RH_ScopedInstall(LiesInsideBoundingBox, 0x5F3880);
}

// 0x5F1B00
bool CPedGeometryAnalyser::CanPedJumpObstacle(const CPed& ped, const CEntity& entity) {
    if (entity.m_bIsTempBuilding) {
        return false;
    }

    const auto& pedPos = ped.GetPosition();
    const CVector target = pedPos + ped.GetForward(); // NOTE: The original reads the forward vector straight from the matrix (would crash without one)
    return CWorld::GetIsLineOfSightClear(pedPos, target, true, false, false, true, false, false, false);
}

// 0x5F32D0
bool CPedGeometryAnalyser::CanPedJumpObstacle(const CPed& ped, const CEntity& entity, const CVector& contactNormal, const CVector& contactPos) {
    // NOTE: `contactPos` is not used by the original code

    CVector pos = ped.GetPosition();
    CVector dir = ped.GetForward(); // NOTE: Same as above, the original reads this straight from the matrix

    if (entity.m_bIsTempBuilding) {
        return false;
    }

    if (g_surfaceInfos.IsShallowWater(ped.m_nContactSurface)) {
        return true;
    }

    if (!(contactNormal.z > 0.17f)) { // 0x86C6AC; 0x5F334D: test ah,0x41 => also taken for a NaN
        if (!CPedGroups::IsInPlayersGroup(const_cast<CPed*>(&ped))) {
            pos.z -= 0.15f; // 0x858FCC
        }
    } else {
        if (contactNormal.z > 0.9f) { // 0x858C20
            return false;
        }

        // Raise the origin to the middle of the ped's first col sphere (adjusted by the slope)
        const auto& sphere = ped.GetColModel()->m_pColData->m_pSpheres[0];
        pos.z += sphere.m_vecCenter.z - sphere.m_fRadius * contactNormal.z;

        const auto horizontalLen = std::sqrt(contactNormal.y * contactNormal.y + contactNormal.x * contactNormal.x);
        if (!(contactNormal.z > 0.5f)) { // 0x858B8C; 0x5F33B3: also taken for a NaN
            dir += (dir * horizontalLen) * sphere.m_fRadius;
        } else {
            dir = CVector{ -contactNormal.x, -contactNormal.y, 0.f };
            dir *= 1.f / horizontalLen; // 0x411A30 - BUG: Division by zero is possible here (vertical surface)
            dir += (dir * horizontalLen) * sphere.m_fRadius;
            dir *= std::min(2.f / horizontalLen, 4.f); // 0x858CA0, 0x858B90
        }
    }

    const CVector target = pos + dir;
    if (!CWorld::GetIsLineOfSightClear(pos, target, true, false, false, true, false, false, false)) {
        return false;
    }

    // Check if there's a ground to land on
    const CVector probe = pos + dir * 3.f; // 0x858B3C
    bool          foundGround{};
    const auto    groundZ = CWorld::FindGroundZFor3DCoord(probe, &foundGround, nullptr);
    return foundGround && probe.z - groundZ < 3.f;
}

// 0x5F1C40
bool CPedGeometryAnalyser::CanPedTargetPed(CPed& ped, CPed& targetPed, bool checkDirection) {
    // 0x5F1C56: z + 0.75 [0x858F34], and when ducking minus 1.0 [0x858624] - rounded in two steps (not z - 0.25)
    CVector point = targetPed.GetPosition();
    point.z += 0.75f;
    if (targetPed.GetTaskManager().GetTaskSecondary(TASK_SECONDARY_DUCK)) {
        point.z -= 1.f;
    }
    return CanPedTargetPoint(ped, point, checkDirection);
}

// 0x5F1B70
bool CPedGeometryAnalyser::CanPedTargetPoint(const CPed& ped, const CVector& point, bool checkDirection) {
    const auto& pedPos = ped.GetPosition();
    const CVector delta = point - pedPos;

    if (checkDirection) {
        const auto& fwd = ped.GetForward();
        if (delta.z * fwd.z + delta.y * fwd.y + delta.x * fwd.x < 0.f) {
            return false;
        }
    }

    if (delta.z * delta.z + delta.x * delta.x + delta.y * delta.y > 40.f * 40.f) { // 0x86C69C; 0x5F1BCE: the exe sums z*z, x*x, then y*y
        return false;
    }

    const CVector origin = { pedPos.x, pedPos.y, pedPos.z + 0.75f }; // 0x858F34
    return CWorld::GetIsLineOfSightClear(origin, point, true, false, false, true, false, true, false);
}

// 0x5F1E30
// unused
int32 CPedGeometryAnalyser::ComputeBuildingHitPoints(const CVector& a1, const CVector& a2) {
    CEntity *outEntity;
    CColPoint v4;

    CWorld::ProcessLineOfSight(a1, a2, v4, outEntity, true, false, false, false, true, false, false, false);
    return CWorld::ms_iProcessLineNumCrossings;
}

// 0x5F5D80
void CPedGeometryAnalyser::ComputeClearTarget(const CPed& ped, const CVector& target, CVector& outTarget) {
    outTarget = target;

    const auto& pedPos = ped.GetPosition();
    auto* const intel  = ped.GetIntelligence();

    // Push the target out of the entities (in front of the ped) that would block the line of sight
    float distToEdge{};
    const auto PushTargetOutOf = [&](CEntity* entity) {
        if (!entity) {
            return;
        }
        // 0x5F5DEA..0x5F5E23: the squared distance is summed z, y, x (not x, y, z) and the test is `jne` after `fcompp` (skips on sum >= 25 AND on NaN)
        // x87: the differences are not rounded to float (fsub results stay in the FPU)
        const auto& ep = entity->GetPosition();
        const x87d dx = (x87d)ep.x - outTarget.x, dy = (x87d)ep.y - outTarget.y, dz = (x87d)ep.z - outTarget.z;
        if (!((dz * dz + dy * dy) + dx * dx < (x87d)5.f * 5.f)) { // 0x86C6A4
            return;
        }
        if (!LiesInsideBoundingBox(ped, outTarget, *entity)) {
            return;
        }
        if (GetIsLineOfSightClear(ped, outTarget, *entity, distToEdge)) {
            return;
        }
        CVector dir = outTarget - pedPos;
        dir.Normalise();
        // exe 0x5F5E3A-0x5F5E9C: (margin + distToEdge) stays unrounded; x: (dir.x * k) is subtracted unrounded, y / z: the product is stored as float first
        const x87d k = (x87d)s_BoundingBoxMargin + distToEdge;
        const float py = (float)((x87d)dir.y * k);
        const float pz = (float)((x87d)dir.z * k);
        outTarget.x = (float)((x87d)outTarget.x - (x87d)dir.x * k);
        outTarget.y = outTarget.y - py;
        outTarget.z = outTarget.z - pz;
    };
    for (auto* const entity : intel->m_vehicleScanner.m_apEntities) {
        PushTargetOutOf(entity);
    }
    for (auto* const entity : intel->m_pedScanner.m_apEntities) {
        PushTargetOutOf(entity);
    }

    // Move the target towards the ped until it's not inside of a building (by crossing a wall)
    CVector step = pedPos - outTarget;
    step.Normalise();
    step *= s_BoundingBoxMargin;

    const auto maxIterations = NOTSA_FTOL(int32, 5.f / s_BoundingBoxMargin) + 1;
    for (auto i = 0; i < maxIterations;) {
        i++;

        // x87: the differences are not rounded to float
        const x87d tx = (x87d)pedPos.x - outTarget.x, ty = (x87d)pedPos.y - outTarget.y, tz = (x87d)pedPos.z - outTarget.z;
        // 0x5F604F..0x5F6072: sum z, y, x; breaks on sum >= 25 and on NaN (`jne` after fcompp)
        if (!((tz * tz + ty * ty) + tx * tx < (x87d)5.f * 5.f)) {
            break;
        }
        if (!((step.z * tz + step.y * ty) + step.x * tx >= 0.0)) { // 0x5F608E: `fcomp 0; test ah,1; jne` => breaks when dot < 0 or NaN (the dot is summed z, y, x)
            break;
        }

        CColPoint colPoint;
        CEntity*  hitEntity{};
        CWorld::ProcessLineOfSight(pedPos, outTarget, colPoint, hitEntity, true, false, false, false, true, false, false, false);
        if (CWorld::ms_iProcessLineNumCrossings % 2 != 1) { // Is the target inside of a building?
            break;
        }
        outTarget += step;
    }
}

// 0x5F3B70
bool CPedGeometryAnalyser::ComputeClosestSurfacePoint(const CPed& ped, CEntity& entity, CVector& point) {
    CVector corners[4];
    const auto& posn = ped.GetPosition();
    ComputeEntityBoundingBoxCornersUncached(posn.z, entity, corners);
    return ComputeClosestSurfacePoint(posn, corners, point);
}

// 0x5F36F0
bool CPedGeometryAnalyser::ComputeClosestSurfacePoint(const CVector& posn, CEntity& entity, CVector& point) {
    CVector corners[4];
    ComputeEntityBoundingBoxCornersUncached(posn.z, entity, corners);
    return ComputeClosestSurfacePoint(posn, corners, point);
}

// 0x5F2C10
bool CPedGeometryAnalyser::ComputeClosestSurfacePoint(const CVector& posn, const CVector* corners, CVector& point) {
    bool  found{};
    float closestDistSq = FLT_MAX;

    // Closest point on each of the edges
    for (auto i = 0u; i < 4; i++) {
        const auto& a = corners[i % 4];
        const auto& b = corners[(i + 1) % 4];

        const float edgeX = b.x - a.x;
        const float edgeY = b.y - a.y;
        const float edgeZ = b.z - a.z;
        const float len   = (float)std::sqrt((x87d)edgeZ * edgeZ + (x87d)edgeY * edgeY + (x87d)edgeX * edgeX); // 0x5F2C6A: the exe sums z, y, x on the x87 stack (no float overflow of the squares); the sqrt is stored as a float
        const float inv   = 1.f / len;

        // The direction is rounded to float first, then dotted with (posn - a) in z, y, x order
        const float dirX = edgeX * inv;
        const float dirY = edgeY * inv;
        const float dirZ = edgeZ * inv;
        const float t    = (posn.z - a.z) * dirZ + (posn.y - a.y) * dirY + (posn.x - a.x) * dirX; // Distance along the edge
        if (t >= 0.f && t <= len) {
            const CVector p = {
                dirX * t + a.x,
                dirY * t + a.y,
                dirZ * t + a.z,
            };
            const float dx = posn.x - p.x;
            const float dy = posn.y - p.y;
            const float dz = posn.z - p.z;
            const x87d distSq = (x87d)dz * dz + (x87d)dy * dy + (x87d)dx * dx; // compared unrounded, the stored closest is the float copy (0x5F2D6E / 0x5F2D87)
            if (distSq < closestDistSq) {
                point         = p;
                found         = true;
                closestDistSq = (float)distSq;
            }
        }
    }

    // If no edge was closer, try the corners
    if (!found) {
        for (auto i = 0u; i < 4; i++) {
            const auto& c = corners[i];
            const float dx = c.x - posn.x, dy = c.y - posn.y, dz = c.z - posn.z;
            const x87d distSq = (x87d)dz * dz + (x87d)dy * dy + (x87d)dx * dx; // 0x5F2DC0: z, y, x order, unrounded compare
            if (distSq < closestDistSq) {
                point         = c;
                found         = true;
                closestDistSq = (float)distSq;
            }
        }
    }

    return found;
}

// inlined into CPedGeometryAnalyser::ComputeEntityBoundingSphere
void CPedGeometryAnalyser::ComputeEntityBoundingBoxCentre(float zPos, CEntity& entity, CVector& center) {
    ComputeEntityBoundingBoxCentreUncachedAll(zPos, entity, center);
}

// 0x5F1600
void CPedGeometryAnalyser::ComputeEntityBoundingBoxCentreUncached(float zPos, const CVector* corners, CVector& center) {
    center.Set(0.0f, 0.0f, zPos);

    center.x = corners[0].x;
    center.y = corners[0].y;

    center.x += corners[1].x;
    center.y += corners[1].y;

    center.x += corners[2].x;
    center.y += corners[2].y;

    center.x += corners[3].x;
    center.y += corners[3].y;

    center.x *= 0.25f;
    center.y *= 0.25f;
}

// 0x5F3B40
void CPedGeometryAnalyser::ComputeEntityBoundingBoxCentreUncachedAll(float zPos, CEntity& entity, CVector& center) {
    CVector corners[4];
    ComputeEntityBoundingBoxCornersUncached(zPos, entity, corners);
    ComputeEntityBoundingBoxCentreUncached(zPos, corners, center);
}

// 0x5F3650
void CPedGeometryAnalyser::ComputeEntityBoundingBoxCorners(float zPos, CEntity& entity, CVector* corners) {
    ComputeEntityBoundingBoxCornersUncached(zPos, entity, corners);
}

// 0x5F1FA0
void CPedGeometryAnalyser::ComputeEntityBoundingBoxCornersUncached(float zPos, CEntity& entity, CVector* corners) {
    // Interior furniture
    if (entity.GetIsTypeBuilding() && entity.m_bIsTempBuilding) {
        if (g_interiorMan.GetBoundingBox(&entity, corners)) {
            for (auto i = 0u; i < 4; i++) {
                corners[i].z = zPos;
            }
            return;
        }
    }

    auto&       mat      = entity.GetMatrix();
    auto* const colModel = entity.GetModelInfo()->GetColModel(); // NOTE: Not `entity.GetColModel()`, as the original doesn't handle the special vehicle col models
    auto* const colData  = colModel->m_pColData;

    // Local space bounding box (min/max)
    CVector bbMin, bbMax;
    if (entity.GetIsTypeObject()
        && colData
        && colModel->m_boundBox.m_vecMax.z - colModel->m_boundBox.m_vecMin.z > 6.f // 0x86C6A8
        && (colData->m_nNumBoxes || colData->m_nNumSpheres)
    ) {
        // Tall object: only take the collision volumes that are around the `zPos` into account
        bbMin = CVector{ FLT_MAX };
        bbMax = CVector{ -FLT_MAX };

        const float zLow  = zPos - 1.f;
        const float zHigh = zPos + 1.f;
        const auto IsInZRange = [&](const CVector& localMin, const CVector& localMax) {
            const float z1 = mat.TransformPoint(localMin).z;
            const float z2 = mat.TransformPoint(localMax).z;
            return (zLow <= z1 || zLow <= z2) && (z1 <= zHigh || z2 <= zHigh);
        };
        const auto StretchBB = [&](const CVector& localMin, const CVector& localMax) {
            bbMin.x = std::min(bbMin.x, localMin.x);
            bbMin.y = std::min(bbMin.y, localMin.y);
            bbMin.z = std::min(bbMin.z, localMin.z);
            bbMax.x = std::max(bbMax.x, localMax.x);
            bbMax.y = std::max(bbMax.y, localMax.y);
            bbMax.z = std::max(bbMax.z, localMax.z);
        };

        for (const auto& box : std::span{ colData->m_pBoxes, colData->m_nNumBoxes }) {
            if (IsInZRange(box.m_vecMin, box.m_vecMax)) {
                StretchBB(box.m_vecMin, box.m_vecMax);
            }
        }
        for (const auto& sphere : std::span{ colData->m_pSpheres, colData->m_nNumSpheres }) {
            const auto& c = sphere.m_vecCenter;
            const auto  r = sphere.m_fRadius;
            const CVector localMin{ c.x - r, c.y - r, c.z - r };
            const CVector localMax{ c.x + r, c.y + r, c.z + r };
            if (IsInZRange(localMin, localMax)) {
                StretchBB(localMin, localMax);
            }
        }
    } else {
        bbMin = colModel->m_boundBox.m_vecMin;
        bbMax = colModel->m_boundBox.m_vecMax;
    }

    // Calculate the extents of the (margin-inflated) box, and its center
    const float margin = s_BoundingBoxMargin;
    const auto& right  = mat.GetRight();
    const auto& fwd    = mat.GetForward();
    const auto& up     = mat.GetUp();

    const float rightLen2D = right.y * right.y + right.x * right.x;
    const float fwdLen2D   = fwd.y * fwd.y + fwd.x * fwd.x;
    const float upLen2D    = up.y * up.y + up.x * up.x;

    const float halfX = ((margin + bbMax.x) - (bbMin.x - margin)) * 0.5f;
    const float halfY = ((margin + bbMax.y) - (bbMin.y - margin)) * 0.5f;
    const float halfZ = ((margin + bbMax.z) - (bbMin.z - margin)) * 0.5f;

    const CVector localCenter{
        (margin + bbMax.x + (bbMin.x - margin)) * 0.5f,
        (margin + bbMax.y + (bbMin.y - margin)) * 0.5f,
        (margin + bbMax.z + (bbMin.z - margin)) * 0.5f
    };
    const CVector center = mat.TransformPoint(localCenter);

    // Find the axis of the entity (right, forward or up) that is the longest when projected onto the XY plane
    const x87d projX = (x87d)halfX * rightLen2D * (x87d)2.0; // 0x5F24E1: stays on the x87 stack (unrounded exponent) while projY / projZ are stored as floats (0x5F24F1 / 0x5F24FF)
    const float projY = halfY * fwdLen2D * 2.f;
    const float projZ = halfZ * upLen2D * 2.f;

    enum class eAxis { RIGHT, FORWARD, UP } axis;
    if (projX <= projY || projX <= projZ) {
        axis = projY <= projZ ? eAxis::UP : eAxis::FORWARD;
    } else {
        axis = eAxis::RIGHT;
    }

    // Axis (not normalized!) that the box is oriented along, and the half length along it
    CVector axisDir;
    float   axisHalfLen{};
    switch (axis) {
    case eAxis::RIGHT:   axisDir = right; axisHalfLen = halfX; break;
    case eAxis::FORWARD: axisDir = fwd;   axisHalfLen = halfY; break;
    case eAxis::UP:      axisDir = up;    axisHalfLen = halfZ; break;
    }
    axisDir.z = 0.f;

    // Both ends of the box (along its main axis)
    const float endPlusX  = axisDir.x * axisHalfLen + center.x;
    const float endPlusY  = axisDir.y * axisHalfLen + center.y;
    const float endMinusX = center.x - axisDir.x * axisHalfLen;
    const float endMinusY = center.y - axisDir.y * axisHalfLen;

    CVector dir = axisDir;
    dir.Normalise();

    // Project the other two axes onto the main axis (`along`) and its perpendicular (`across`)
    const auto Dot2D   = [&](const CVector& v) { return dir.x * v.x + dir.y * v.y; };
    const auto Cross2D = [&](const CVector& v) { return dir.x * v.y - dir.y * v.x; };

    float along1{}, across1{}, along2{}, across2{};
    switch (axis) {
    case eAxis::RIGHT:
        along1 = Dot2D(fwd) * halfY; across1 = Cross2D(fwd) * halfY;
        along2 = Dot2D(up)  * halfZ; across2 = Cross2D(up)  * halfZ;
        break;
    case eAxis::FORWARD:
        along1 = Dot2D(right) * halfX; across1 = Cross2D(right) * halfX;
        along2 = Dot2D(up)    * halfZ; across2 = Cross2D(up)    * halfZ;
        break;
    case eAxis::UP:
        along1 = Dot2D(right) * halfX; across1 = Cross2D(right) * halfX;
        along2 = Dot2D(fwd)   * halfY; across2 = Cross2D(fwd)   * halfY;
        break;
    }

    const float extraLen   = std::abs(along2) + std::abs(along1);
    const float extraWidth = std::abs(across2) + std::abs(across1);

    const float alongX = extraLen * dir.x;
    const float alongY = extraLen * dir.y;
    const float sideX  = extraWidth * dir.y;
    const float sideY  = -dir.x * extraWidth;

    corners[0] = CVector{ (alongX + endPlusX) - sideX,   (endPlusY + alongY) - sideY,   zPos };
    corners[1] = CVector{ (endMinusX - alongX) - sideX,  (endMinusY - alongY) - sideY,  zPos };
    corners[2] = CVector{ (endMinusX - alongX) + sideX,  (endMinusY - alongY) + sideY,  zPos };
    corners[3] = CVector{ alongX + endPlusX + sideX,     alongY + endPlusY + sideY,     zPos };
}

// 0x5F3660
void CPedGeometryAnalyser::ComputeEntityBoundingBoxPlanes(float zPos, CEntity& entity, CVector(*outPlanes)[4], float* outPlanesDot) {
    CVector corners[4];
    ComputeEntityBoundingBoxCornersUncached(zPos, entity, corners);
    ComputeEntityBoundingBoxPlanesUncached(zPos, corners, outPlanes, outPlanesDot);
}

// 0x5F1670
void CPedGeometryAnalyser::ComputeEntityBoundingBoxPlanesUncached(float zPos, const CVector* corners, CVector(*outPlanes)[4], float* outPlanesDot) {
    const CVector* corner2 = &corners[3];
    for (auto i = 0; i < 4; i++) {
        const CVector& corner = corners[i];
        CVector& plane = (*outPlanes)[i];
        CVector direction = corner - *corner2;
        direction.Normalise();
        plane.x = direction.y;
        plane.y = -direction.x;
        plane.z = 0.0f;
        // point-normal plane equation:
        // ax + by + cz + d = 0
        // d = - n . P
        outPlanesDot[i] = -DotProduct(plane, *corner2);

        corner2 = &corner;
    }
}

// 0x5F2B80
void CPedGeometryAnalyser::ComputeEntityBoundingBoxPlanesUncachedAll(float zPos, CEntity& entity, CVector (*outPlanes)[4], float* outPlanesDot) {
    CVector corners[4];
    CPedGeometryAnalyser::ComputeEntityBoundingBoxCornersUncached(zPos, entity, corners);
    CPedGeometryAnalyser::ComputeEntityBoundingBoxPlanesUncached(zPos, corners, outPlanes, outPlanesDot);
}

// 0x5F36A0
void CPedGeometryAnalyser::ComputeEntityBoundingBoxSegmentPlanes(float zPos, CEntity& entity, CVector* normals, float* dots) {
    ComputeEntityBoundingBoxSegmentPlanesUncachedAll(zPos, entity, normals, dots);
}

// 0x5F1750
CVector* CPedGeometryAnalyser::ComputeEntityBoundingBoxSegmentPlanesUncached(const CVector* corners, CVector& center, CVector* normals, float* dots) {
    // Planes going through the center of the box and each of the corners
    for (auto i = 0; i < 4; i++) {
        const auto& corner = corners[i];
        auto&       normal = normals[i];

        normal.x = -(corner.y - center.y);
        normal.y = corner.x - center.x;
        normal.z = 0.f;

        dots[i] = -(corner.z * normal.z + normal.y * corner.y + corner.x * normal.x);
    }

    // NOTE: The original function returns (by accident) the `corners` pointer
    return const_cast<CVector*>(corners);
}

// 0x5F2BC0
CVector* CPedGeometryAnalyser::ComputeEntityBoundingBoxSegmentPlanesUncachedAll(float zPos, CEntity& entity, CVector* a3, float* a4) {
    CVector corners[4];
    CVector center;

    ComputeEntityBoundingBoxCornersUncached(zPos, entity, corners);
    ComputeEntityBoundingBoxCentreUncached(zPos, corners, center);
    return ComputeEntityBoundingBoxSegmentPlanesUncached(corners, center, a3, a4);
}

// 0x5F3C20
void CPedGeometryAnalyser::ComputeEntityBoundingSphere(const CPed& ped, CEntity& entity, CColSphere& sphere) {
    const auto zPos = ped.GetPosition().z;

    CVector corners[4];
    ComputeEntityBoundingBoxCornersUncached(zPos, entity, corners);

    CVector center;
    ComputeEntityBoundingBoxCentre(zPos, entity, center); // Inlined in the original (recomputes the corners)

    // Find the corner furthest away from the center
    float maxDistSq = 0.f;
    for (const auto& corner : corners) {
        // exe 0x5F3CAB-0x5F3CB9: (z^2 + y^2) + x^2 (the port summed x, y, z)
        const float distSq = (corner.z - center.z) * (corner.z - center.z)
                           + (corner.y - center.y) * (corner.y - center.y)
                           + (corner.x - center.x) * (corner.x - center.x);
        if (maxDistSq < distSq) {
            maxDistSq = distSq;
        }
    }

    sphere.Set(std::sqrt(maxDistSq) * 1.1f, center, SURFACE_DEFAULT); // 0x858F14
}

// 0x5F3730
void CPedGeometryAnalyser::ComputeMoveDirToAvoidEntity(const CPed& ped, CEntity& entity, CVector& outDirToAvoidEntity) {
    const auto& pedPos = ped.GetPosition();

    CVector corners[4];
    ComputeEntityBoundingBoxCornersUncached(pedPos.z, entity, corners);

    CVector planes[4];
    float   dots[4];
    ComputeEntityBoundingBoxPlanesUncached(pedPos.z, corners, &planes, dots);

    // Distance to the planes on the sides of the box
    const float dist1 = planes[1].y * pedPos.y + planes[1].z * pedPos.z + planes[1].x * pedPos.x + dots[1];
    // exe 0x5F37B2: `fld [esp+0x40]` runs BEFORE `pop esi` (0x5F37B6), so it is S+0x3c = planes[3].y; the 2nd product (after the pop) is planes[3].z
    const float dist3 = planes[3].y * pedPos.y + planes[3].z * pedPos.z + planes[3].x * pedPos.x + dots[3];

    if (dist1 > 0.f) {
        outDirToAvoidEntity = planes[1];
    } else if (dist3 > 0.f) {
        outDirToAvoidEntity = planes[3];
    } else if (dist3 < dist1) { // Behind both: pick the closer one
        outDirToAvoidEntity = planes[1];
    } else {
        outDirToAvoidEntity = planes[3];
    }
}

//! @notsa
CVector CPedGeometryAnalyser::ComputeEntityDir(const CEntity& entity, eDirection dir) {
    switch (dir) {
    case eDirection::FORWARD:  return entity.GetForward();
    case eDirection::LEFT:     return -entity.GetRight();
    case eDirection::BACKWARD: return -entity.GetForward();
    case eDirection::RIGHT:    return entity.GetRight();
    default:                   NOTSA_UNREACHABLE_RET(CVector{});
    }
}

// 0x5F1500
CVector* CPedGeometryAnalyser::ComputeEntityDirs(const CEntity& entity, CVector* outDirs) {
    CVector fwd, right;
    if (const auto* const mat = entity.m_matrix) {
        fwd   = mat->GetForward();
        right = mat->GetRight();
    } else {
        const auto heading = entity.m_placement.m_fHeading;
        fwd   = CVector{ (float)(-x87::sin(heading)), (float)(x87::cos(heading)), 0.f };
        right = CVector{ (float)(x87::cos(heading)), (float)(x87::sin(heading)), 0.f };
    }

    outDirs[0] = fwd;                    // eDirection::FORWARD
    outDirs[1] = right * -1.f;           // eDirection::LEFT
    outDirs[2] = fwd * -1.f;             // eDirection::BACKWARD
    outDirs[3] = right;                  // eDirection::RIGHT

    return &outDirs[3]; // NOTE: Original returns this by accident (it's the last written vector)
}

// 0x5F3BC0
int32 CPedGeometryAnalyser::ComputeEntityHitSide(const CPed& ped, CEntity& entity) {
    return ComputeEntityHitSide(ped.GetPosition(), entity);
}

// 0x5F1450
int32 CPedGeometryAnalyser::ComputeEntityHitSide(const CVector& point, const CVector* planes, const float* dots) {
    const auto DistToPlane = [&](uint32 i) {
        return point.y * planes[i].y + planes[i].z * point.z + point.x * planes[i].x + dots[i];
    };

    // Find the plane that the point is in front of (the previous plane being behind it)
    for (auto i = 0u; i < 4; i++) {
        const auto prev = (i + 3) % 4;
        if (DistToPlane(prev) >= 0.f && DistToPlane(i) < 0.f) {
            return (int32)i;
        }
    }
    return 0;
}

// 0x5F3AC0
int32 CPedGeometryAnalyser::ComputeEntityHitSide(const CVector& point, CEntity& entity) {
    const auto zPos = point.z;

    CVector corners[4];
    ComputeEntityBoundingBoxCornersUncached(zPos, entity, corners);

    CVector center;
    ComputeEntityBoundingBoxCentreUncached(zPos, corners, center);

    CVector planes[4];
    float   dots[4];
    ComputeEntityBoundingBoxSegmentPlanesUncached(corners, center, planes, dots);

    return ComputeEntityHitSide(point, planes, dots);
}

// 0x5F3640
int32 CPedGeometryAnalyser::ComputePedHitSide(const CPed& ped, const CPhysical& physical) {
    return ComputePedHitSide(ped, physical.m_vecMoveSpeed);
}

// 0x5F1E70
int32 CPedGeometryAnalyser::ComputePedHitSide(const CPed& ped, const CVector& velocity) {
    CVector toSource = velocity * -1.f;
    toSource.Normalise();

    CVector dirs[4];
    ComputeEntityDirs(ped, dirs);

    // Find the direction that is the closest to `toSource` (if there's a tie, the last one wins)
    int32 side{};
    float closest = -1.f;
    for (auto i = 0; i < 4; i++) {
        const float dot = dirs[i].z * toSource.z + dirs[i].y * toSource.y + dirs[i].x * toSource.x;
        if (dot >= closest) {
            side    = i;
            closest = dot;
        }
    }
    return side;
}

// 0x5F13F0
int32 CPedGeometryAnalyser::ComputePedShotSide(const CPed& ped, const CVector& posn) {
    constexpr x87d QUARTER_PI  = (x87d)0.78539818525314331; // 0x859AB0 (float)
    constexpr x87d TWO_PI_F    = (x87d)6.2831854820251465;  // 0x858CBC (float)
    constexpr x87d TWO_OVER_PI = (x87d)0.63661974668502808; // 0x858FB8 (float)

    const auto& pedPos = ped.GetPosition();

    double angle = x87::atan2(-((x87d)posn.x - (x87d)pedPos.x), (x87d)posn.y - (x87d)pedPos.y); // Heading from the ped to `posn`
    angle = X87R(angle - (double)ped.m_fCurrentRotation) + QUARTER_PI;
    if (angle < 0.0) {
        angle += TWO_PI_F;
    }
    return NOTSA_FTOL(int32, X87R(angle * TWO_OVER_PI)); // Quadrant => `eDirection`
}

// 0x5F6110
int32 CPedGeometryAnalyser::ComputeRouteRoundEntityBoundingBox(const CPed& ped, CEntity& entity, const CVector& posn, CPointRoute& pointRoute, int32 a5) {
    return ComputeRouteRoundEntityBoundingBox(ped, ped.GetPosition(), entity, posn, pointRoute, a5);
}

// 0x5F3DD0
int32 CPedGeometryAnalyser::ComputeRouteRoundEntityBoundingBox(const CPed& ped, const CVector& from, CEntity& entity, const CVector& to, CPointRoute& route, int32 mode) {
    route.Clear();

    const float pedZ = ped.GetPosition().z;

    CVector corners[4];
    CVector planes[4];
    float   planesDots[4];

    // Check if the whole line is in front of (outside) of one of the planes of the (smaller) bounding box
    {
        const auto oldMargin = std::exchange(s_BoundingBoxMargin, 0.175f);
        ComputeEntityBoundingBoxCornersUncached(pedZ, entity, corners);
        ComputeEntityBoundingBoxPlanesUncached(pedZ, corners, &planes, planesDots);
        s_BoundingBoxMargin = oldMargin;
    }

    const auto DistToPlane = [&](uint32 i, const CVector& p) {
        return planes[i].z * p.z + planes[i].y * p.y + p.x * planes[i].x + planesDots[i];
    };
    for (auto i = 0u; i < 4; i++) {
        if (DistToPlane(i, from) > 0.f && DistToPlane(i, to) > 0.f) {
            return 0;
        }
    }

    // Check if the line goes through the box (the points are on a different side of it)
    ComputeEntityBoundingBoxCornersUncached(pedZ, entity, corners);
    {
        CVector center;
        ComputeEntityBoundingBoxCentreUncached(pedZ, corners, center);

        CVector segPlanes[4];
        float   segDots[4];
        ComputeEntityBoundingBoxSegmentPlanesUncached(corners, center, segPlanes, segDots);

        const auto fromSide = ComputeEntityHitSide(from, segPlanes, segDots);
        const auto toSide   = ComputeEntityHitSide(to, segPlanes, segDots);
        if (fromSide == toSide) {
            return 0;
        }
    }

    ComputeEntityBoundingBoxPlanesUncached(pedZ, corners, &planes, planesDots);

    // Clip the line to the (normal margin) box
    CVector p = from, q = to;
    CVector dir = q - p;
    dir.Normalise();
    const CVector pOrig = p;

    const auto ClipToPlane = [&](uint32 i) { // Returns the point where the line (starting at `pOrig`) crosses the plane
        // 0x5F4255 / 0x5F42FE: the numerator sums y, x, z (NOT the z, y, x order of the first loop's DistToPlane)
        const float t = -((pOrig.y * planes[i].y + pOrig.x * planes[i].x + pOrig.z * planes[i].z + planesDots[i]) / (dir.y * planes[i].y + dir.x * planes[i].x + dir.z * planes[i].z));
        return CVector{ dir.x * t + pOrig.x, dir.y * t + pOrig.y, dir.z * t + pOrig.z };
    };
    const auto Classify = [](float dist) { // 1 = in front of the plane (outside), 0 = near the plane, -1 = behind it (inside)
        if (dist > 0.2f) { // 0x858CC4
            return 1;
        }
        return dist < -0.2f /* 0x858FDC; a NaN is class 0 (fcomp + test ah,5 + jp) */ ? -1 : 0;
    };

    bool isOutsideOnSomePlane{};
    for (auto i = 0u; i < 4; i++) {
        const auto& n = planes[i];

        const float distP = p.y * n.y + p.x * n.x + p.z * n.z + planesDots[i];
        const float distQ = q.y * n.y + q.x * n.x + q.z * n.z + planesDots[i];

        const auto classP = Classify(distP);
        const auto classQ = Classify(distQ);

        if (classP == -1) {
            if (classQ == 1) {
                q = ClipToPlane(i);
            }
        } else if (classQ == -1) {
            if (classP == 1) {
                p = ClipToPlane(i);
            }
        } else {
            isOutsideOnSomePlane = true;
            if (classP == 0) {
                p += n * (0.2f - distP);
            }
            if (classQ == 0) {
                q += n * (0.2f - distQ);
            }
        }
    }

    if (!isOutsideOnSomePlane) {
        // Use the bounding sphere to clip the line
        CColSphere sphere;
        ComputeEntityBoundingSphere(ped, entity, sphere);

        CVector dir2D{ to.x - from.x, to.y - from.y, 0.f };
        if (std::sqrt(dir2D.y * dir2D.y + dir2D.x * dir2D.x) == 0.f) {
            return 0;
        }
        dir2D.Normalise();

        if (!sphere.IntersectRay(from, dir2D, p, q)) {
            return 0;
        }
    }

    // Find the planes where the line enters and leaves the box
    dir = q - p;
    const CVector pSnapshot = p;
    dir.Normalise();

    int32 entryIdx = -1, exitIdx = -1;
    for (auto i = 0u; i < 4; i++) {
        const auto& n = planes[i];

        // The exe unrolls this loop and the 4 copies sum in different orders: plane 0 y, z, x (0x5F44D0) - planes 1..3 x, y, z (0x5F4701, 0x5F4938, 0x5F4B6F)
        const float distP = i == 0 ? p.y * n.y + p.z * n.z + p.x * n.x + planesDots[i] : p.x * n.x + p.y * n.y + p.z * n.z + planesDots[i];
        const float distQ = i == 0 ? q.y * n.y + q.z * n.z + q.x * n.x + planesDots[i] : q.x * n.x + q.y * n.y + q.z * n.z + planesDots[i];

        if (distP == 0.f && distQ == 0.f) {
            continue;
        }

        const auto CrossingPoint = [&] {
            // plane 0 sums z, y, x (0x5F4578 / 0x5F4652), planes 1..3 x, z, y (0x5F47AC, 0x5F49E3, 0x5F4C1A)
            const float t = i == 0
                ? -((pSnapshot.z * n.z + pSnapshot.y * n.y + pSnapshot.x * n.x + planesDots[i]) / (dir.z * n.z + dir.y * n.y + dir.x * n.x))
                : -((pSnapshot.x * n.x + pSnapshot.z * n.z + pSnapshot.y * n.y + planesDots[i]) / (dir.x * n.x + dir.z * n.z + dir.y * n.y));
            return CVector{ dir.x * t + pSnapshot.x, dir.y * t + pSnapshot.y, dir.z * t + pSnapshot.z };
        };
        // 0x5F4545-0x5F462C (plane 0; the same shape at 0x5F4779, 0x5F49B0, 0x5F4BE7): enters iff distP >= 0 && distQ <= 0, else leaves iff distP <= 0 && distQ >= 0;
        // a NaN fails every one of these tests (fcom + test ah,1 / ah,0x41 + jp), so it does neither
        if (distP >= 0.f && distQ <= 0.f) { // Enters the box
            entryIdx = i;
            p        = CrossingPoint();
        } else if (distP <= 0.f && distQ >= 0.f) { // Leaves the box
            exitIdx = i;
            q       = CrossingPoint();
        }
    }
    if (exitIdx < 0 || entryIdx < 0) {
        return 0;
    }

    // Build the 2 possible paths around the box (one in each direction)
    std::array<CVector, 6> pathA, pathB;
    uint32                 numA{}, numB{};

    pathA[numA++] = from;
    {
        auto cur = (uint32)(entryIdx + 3) % 4;
        pathA[numA++] = corners[cur];
        if (cur != (uint32)exitIdx) {
            do {
                cur = (cur + 3) % 4;
                pathA[numA++] = corners[cur];
            } while (cur != (uint32)exitIdx);
        }
        pathA[numA++] = to;
    }

    pathB[numB++] = from;
    {
        auto       cur    = (uint32)entryIdx;
        const auto endIdx = (uint32)(exitIdx + 3) % 4;
        pathB[numB++] = corners[cur];
        if (cur != endIdx) {
            do {
                cur = (cur + 1) % 4;
                pathB[numB++] = corners[cur];
            } while (cur != endIdx);
        }
        pathB[numB++] = to;
    }

    // Choose which path to use
    int32 chosenPath; // 1 = A, 2 = B
    if (mode == 0) {
        // Center of the box
        const CVector boxCenter = {
            (corners[0].x + corners[1].x + corners[2].x + corners[3].x) * 0.25f,
            (corners[0].y + corners[1].y + corners[2].y + corners[3].y) * 0.25f,
            (corners[0].z + corners[1].z + corners[2].z + corners[3].z) * 0.25f,
        };

        // Check if the path is blocked
        struct PathInfo {
            bool     isClear{ true };
            uint32   blockedAt{}; // Index of the point the path was blocked on the way to
            CEntity* blockedBy{}; // NOTE: Also set to a non-null value if the path is clear (if it hits something that is ignored)
            float    length{};
        };
        const auto CheckPath = [&](const std::array<CVector, 6>& path, uint32 numPoints) {
            PathInfo info{ .blockedAt = numPoints };

            CVector cur = path[0];
            for (auto k = 1u; k < numPoints; k++) {
                const CVector next = path[k];

                // Offset the line to the outside of the box (to check for something blocking it with a width)
                CVector d{ next.x - cur.x, next.y - cur.y, 0.f };
                d.Normalise();

                CVector offset{ d.y * 0.5f, -(d.x * 0.5f), 0.f };
                if ((next.z - boxCenter.z) * 0.f + (next.y - boxCenter.y) * offset.y + (next.x - boxCenter.x) * offset.x < 0.f) {
                    offset = offset * -1.f;
                }

                CColPoint colPoint;
                const auto IsBlocked = [&](const CVector& a, const CVector& b) {
                    return CWorld::ProcessLineOfSight(a, b, colPoint, info.blockedBy, true, true, true, true, false, false, false, false);
                };
                if (IsBlocked(cur, next) || IsBlocked(cur + offset, next + offset)) {
                    const auto hit = info.blockedBy;
                    if (hit != &entity && hit != &ped) {
                        // Ignore peds that are moving in the direction of the path
                        bool ignore{};
                        if (hit->GetIsTypePed() && hit->AsPed()->m_nMoveState != PEDMOVE_STILL) {
                            if (!hit->m_matrix) { // 0x5F527B-0x5F5298: a ped without a matrix gets one built from its placement
                                hit->AllocateMatrix();
                                hit->m_placement.UpdateMatrix(hit->m_matrix);
                            }
                            const auto& hitFwd = hit->GetMatrix().GetForward();
                            ignore = !((next.z - cur.z) * hitFwd.z + (next.y - cur.y) * hitFwd.y + (next.x - cur.x) * hitFwd.x < 0.f); // 0x5F5581-0x5F55B0: sums z, y, x; a NaN falls through to "ignore"
                        }
                        if (!ignore) {
                            info.isClear   = false;
                            info.blockedAt = k;
                            break;
                        }
                    } else {
                        info.blockedBy = nullptr;
                    }
                }
                cur = next;
            }

            for (auto k = 0u; k + 1 < numPoints; k++) { // 0x5F5634 / 0x5F5680: sqrt((dz*dz + dy*dy) + dx*dx), PC24 float per operation
                const float dx = path[k + 1].x - path[k].x, dy = path[k + 1].y - path[k].y, dz = path[k + 1].z - path[k].z;
                info.length += std::sqrt(dz * dz + dy * dy + dx * dx);
            }
            return info;
        };
        const auto infoA = CheckPath(pathA, numA);
        const auto infoB = CheckPath(pathB, numB);

        // If both are blocked by the same thing (or can't be decided otherwise), choose the shorter path
        const auto ChooseByBlockerOrLength = [&] {
            if (infoA.blockedBy == infoB.blockedBy) {
                return infoA.length < infoB.length ? 1 : 2;
            }
            const auto GetRadius = [](CEntity* e) { return e->GetModelInfo()->GetColModel()->GetBoundRadius(); };
            return GetRadius(infoA.blockedBy) < GetRadius(infoB.blockedBy) ? 1 : 2; // Go around the smaller blocker
        };

        if (!infoA.isClear) {
            if (infoB.isClear) {
                chosenPath = 2;
            } else if (infoA.blockedAt == 1) {
                chosenPath = infoB.blockedAt < 2 ? ChooseByBlockerOrLength() : 2;
            } else if (infoA.blockedAt > 1 && infoB.blockedAt == 1) {
                chosenPath = 1;
            } else {
                chosenPath = ChooseByBlockerOrLength();
            }
        } else if (!infoB.isClear) {
            chosenPath = 1;
        } else {
            chosenPath = infoA.length < infoB.length ? 1 : 2;
        }
    } else {
        chosenPath = mode != 1 ? 2 : 1;
    }

    // Add the points of the chosen path (without the first and last one) to the route
    {
        const auto& path      = chosenPath == 1 ? pathA : pathB;
        const auto  numPoints = chosenPath == 1 ? numA : numB;
        for (auto k = 1u; k + 1 < numPoints; k++) {
            route.AddUnlessFull(path[k]);
        }
    }
    route.AddUnlessFull(to);

    // Remove the first point if it's on the same side of the box as the start
    if (route.GetSize() > 1) {
        const auto GetSide = [&](const CVector& point) {
            CVector sideCorners[4];
            ComputeEntityBoundingBoxCornersUncached(point.z, entity, sideCorners);

            CVector center;
            ComputeEntityBoundingBoxCentreUncached(point.z, sideCorners, center);

            CVector sidePlanes[4];
            float   sideDots[4];
            ComputeEntityBoundingBoxSegmentPlanesUncached(sideCorners, center, sidePlanes, sideDots);

            return ComputeEntityHitSide(point, sidePlanes, sideDots);
        };
        const auto startSide = GetSide(from);
        const auto firstSide = GetSide(route.m_Entries[1]);
        if (startSide == firstSide) {
            for (auto i = 0u; i < route.GetSize() - 1; i++) {
                route.m_Entries[i] = route.m_Entries[i + 1];
            }
            route.m_NumEntries--;
        }
    }
    route.m_NumEntries--; // The last point (target) isn't part of the route

    return chosenPath;
}

// 0x5F1890
bool CPedGeometryAnalyser::ComputeRouteRoundSphere(const CPed& ped, const CColSphere& sphereIn, const CVector& a3, const CVector& a4, CVector& a5, CVector& a6) {
    CColSphere sphere = sphereIn; // The `CColSphere` functions aren't const, so work on a copy

    const auto& pedPos = ped.GetPosition();

    a5 = a4;
    if (sphere.IntersectPoint(a4)) {
        CVector dir = a4 - a3;
        dir.Normalise();

        CVector p1, p2;
        if (sphere.IntersectRay(pedPos, dir, p1, p2)) {
            a5 = p2;
        }
    }

    CVector dir = a5 - pedPos;
    dir.Normalise();

    CVector p1, p2;
    if (!sphere.IntersectRay(a5, dir, p1, p2)) {
        a6 = a5;
        return false;
    }

    // Is `a5` closer to the ped than the first intersection point? (0x5F198D: x87 stack values, summed in z, y, x order; only p1.z - ped.z is spilled to a float)
    const x87d d5x = (x87d)a5.x - pedPos.x, d5y = (x87d)a5.y - pedPos.y, d5z = (x87d)a5.z - pedPos.z;
    const x87d e1x = (x87d)p1.x - pedPos.x, e1y = (x87d)p1.y - pedPos.y;
    const float  e1z = (float)((x87d)p1.z - pedPos.z);
    const x87d distA5Sq = d5z * d5z + d5y * d5y + d5x * d5x;
    const x87d distP1Sq = (x87d)e1z * e1z + e1y * e1y + e1x * e1x;
    if (distA5Sq < distP1Sq) {
        a6 = a5;
        return false;
    }

    if (sphere.IntersectRay(pedPos, dir, p1, p2)) {
        // Find the point on the ray that is the closest to the center of the sphere (0x5F1A29: the dot product is summed in z, y, x order and stays on the x87 stack)
        const x87d t = ((x87d)sphere.m_vecCenter.z - pedPos.z) * dir.z + ((x87d)sphere.m_vecCenter.y - pedPos.y) * dir.y + ((x87d)sphere.m_vecCenter.x - pedPos.x) * dir.x;
        const CVector closestOnRay = {
            (float)(dir.x * t + pedPos.x),
            (float)(dir.y * t + pedPos.y),
            (float)(dir.z * t + pedPos.z),
        };

        // Then offset it to the surface of the sphere
        CVector fromCenter = closestOnRay - sphere.m_vecCenter;
        fromCenter.Normalise();
        a6 = fromCenter * sphere.m_fRadius + sphere.m_vecCenter;
    }
    return true;
}

// 0x5F5A30
bool CPedGeometryAnalyser::GetIsLineOfSightClear(const CPed& ped, const CVector& target, CEntity& entity, float& outDist) {
    CVector start = ped.GetPosition();
    CVector end   = target;
#ifdef NOTSA_STATEHASH // BOOTLOG167 (log only, pure reads)
    const bool lg = notsa::rr::BootLog167On(&ped);
    if (lg) {
        notsa::rr::BootLog167Row("in", "startx,starty,startz,endx,endy,endz,margin", { start.x, start.y, start.z, end.x, end.y, end.z, (float)s_BoundingBoxMargin });
        notsa::rr::BootLog167Ent(entity);
    }
#endif

    CColSphere sphere;
    ComputeEntityBoundingSphere(ped, entity, sphere);

    CVector dir = end - start;
    dir.NormaliseAndMag();

    CVector hit1, hit2;
    const bool sphereHit = sphere.IntersectRay(start, dir, hit1, hit2);
#ifdef NOTSA_STATEHASH
    if (lg) {
        notsa::rr::BootLog167Row("sphere", "cx,cy,cz,r,dirx,diry,dirz,hit", { sphere.m_vecCenter.x, sphere.m_vecCenter.y, sphere.m_vecCenter.z, sphere.m_fRadius, dir.x, dir.y, dir.z, (int)sphereHit });
        notsa::rr::BootLog167Row("hits", "h1x,h1y,h1z,h2x,h2y,h2z", { hit1.x, hit1.y, hit1.z, hit2.x, hit2.y, hit2.z });
    }
#endif
    if (!sphereHit) {
#ifdef NOTSA_STATEHASH
        if (lg) notsa::rr::BootLog167Row("ret", "ret,why,dist", { 1, 0, outDist }); // why 0 = sphere miss
#endif
        return true;
    }

    const float zPos = ped.GetPosition().z;

    CVector corners[4];
    ComputeEntityBoundingBoxCornersUncached(zPos, entity, corners);

    CVector planes[4];
    float   planesDots[4];
    ComputeEntityBoundingBoxPlanesUncached(zPos, corners, &planes, planesDots);
#ifdef NOTSA_STATEHASH
    if (lg) {
        for (int k = 0; k < 4; k++) {
            notsa::rr::BootLog167Row("corner", "i,x,y,z", { k, corners[k].x, corners[k].y, corners[k].z });
            notsa::rr::BootLog167Row("plane", "i,nx,ny,nz,d", { k, planes[k].x, planes[k].y, planes[k].z, planesDots[k] });
        }
    }
#endif

    outDist = 0.f;

    const float margin = s_BoundingBoxMargin;

    // Clip the line with the planes
    for (auto i = 0; i < 4; i++) {
        const auto& n = planes[i];

        const float distStart = start.x * n.x + start.y * n.y + start.z * n.z + planesDots[i];
        const float distEnd   = end.x * n.x + end.y * n.y + end.z * n.z + planesDots[i];

        const auto Classify = [margin](float dist) { // 1 = in front of the plane, -1 = behind it, 0 = near
            if (dist > margin) {
                return 1;
            }
            return dist < -margin ? -1 : 0;
        };
        const auto classStart = Classify(distStart);
        const auto classEnd   = Classify(distEnd);

        const float dirDotN = dir.x * n.x + dir.y * n.y + dir.z * n.z;
#ifdef NOTSA_STATEHASH
        if (lg) notsa::rr::BootLog167Row("pl", "i,distStart,distEnd,classStart,classEnd,dirDotN,margin,sx,sy,sz,ex,ey,ez", { i, distStart, distEnd, classStart, classEnd, dirDotN, margin, start.x, start.y, start.z, end.x, end.y, end.z });
#endif

        bool clipEnd = false;
        if (classStart < 0) {
            clipEnd = true;
        } else {
            if (classEnd >= 0) {
#ifdef NOTSA_STATEHASH
                if (lg) notsa::rr::BootLog167Row("ret", "ret,why,plane,dist", { 1, 1, i, outDist }); // why 1 = both ends outside / near plane `plane`
#endif
                return true; // Both points are outside (or near) of the plane
            }
            if (classStart >= 1) { // Start is outside
                if (dirDotN > 0.001f) { // 0x858CDC
                    const float t = (-1.f / dirDotN) * distStart;
                    start = CVector{ dir.x * t + start.x, dir.y * t + start.y, start.z + dir.z * t };
                }
            } else {
                clipEnd = true;
            }
        }
        if (clipEnd && classEnd > 0) { // End is outside
            if (dirDotN > 0.001f) {
                const float t = (-1.f / dirDotN) * distStart;
                end = CVector{ dir.x * t + start.x, dir.y * t + start.y, dir.z * t + start.z };
            }
        }
    }

    // 0x5F5D1D..0x5F5D4B: sqrt(dz*dz + dy*dy + dx*dx) rounded to float (CVector::Magnitude would sum x, y, z)
    const CVector diff = end - start;
    outDist = std::sqrt(diff.z * diff.z + diff.y * diff.y + diff.x * diff.x);
#ifdef NOTSA_STATEHASH
    if (lg) notsa::rr::BootLog167Row("ret", "ret,why,plane,dist,sx,sy,sz,ex,ey,ez", { 0, 2, -1, outDist, start.x, start.y, start.z, end.x, end.y, end.z }); // why 2 = fallthrough (blocked)
#endif
    return false;
}

// 0x5F2F00
bool CPedGeometryAnalyser::GetIsLineOfSightClear(const CVector& start, const CVector& end, CEntity& entity) {
    const CColLine line{ start, end };
    auto* const    colModel = entity.GetModelInfo()->GetColModel();
    return !CCollision::TestLineOfSight(line, entity.GetMatrix(), *colModel, false, false);
}

// 0x5F3590
CPed* CPedGeometryAnalyser::GetNearestPed(const CVector& point) {
    CPed* nearest{};
    float closestDistSq = FLT_MAX;
    for (auto i = GetPedPool()->GetSize(); i --> 0;) { // Original iterates backwards
        auto* const ped = GetPedPool()->GetAt(i);
        if (!ped) {
            continue;
        }
        const auto& pedPos = ped->GetPosition();
        const float distSq = (point.z - pedPos.z) * (point.z - pedPos.z) // 0x5F35F6..0x5F3604: z*z + x*x + y*y
                           + (point.x - pedPos.x) * (point.x - pedPos.x)
                           + (point.y - pedPos.y) * (point.y - pedPos.y);
        if (distSq < closestDistSq) {
            closestDistSq = distSq;
            nearest       = ped;
        }
    }
    return nearest;
}

// 0x5F3970
bool CPedGeometryAnalyser::IsEntityBlockingTarget(CEntity* entity, const CVector& point, float distance) {
    const auto& entityPos = entity->GetPosition();

    const float dx = entityPos.x - point.x;
    const float dy = entityPos.y - point.y;
    if (std::abs(entityPos.z - point.z) > 3.f) { // 0x858B3C
        return false;
    }

    const float radius = entity->GetModelInfo()->GetColModel()->GetBoundRadius();
    // BUG: Compares a squared value to a non-squared one
    if (distance * distance + radius * radius < std::sqrt(dy * dy + dx * dx)) {
        return false;
    }

    const float margin = distance * 0.5f; // 0x858B8C

    CVector corners[4];
    ComputeEntityBoundingBoxCornersUncached(entityPos.z, *entity, corners);

    CVector planes[4];
    float   planesDots[4];
    ComputeEntityBoundingBoxPlanesUncached(entityPos.z, corners, &planes, planesDots);

    // Is the point inside the (inflated) box?
    for (auto i = 0; i < 4; i++) {
        const float dist = planes[i].x * point.x + planes[i].z * point.z + point.y * planes[i].y + planesDots[i] + margin;
        if (dist > 0.f) {
            return false;
        }
    }
    return true;
}

// 0x5F1CB0
bool CPedGeometryAnalyser::IsInAir(const CPed& ped) {
    if (ped.bInVehicle) {
        return false;
    }

    auto& taskMgr = ped.GetTaskManager();
    if (taskMgr.GetActiveTask()) {
        auto* const intel = ped.GetIntelligence();
        if (intel->GetTaskSwim()
            || intel->GetTaskJetPack()
            || taskMgr.GetSimplestActiveTask()->GetTaskType() == TASK_SIMPLE_CLIMB
        ) {
            return false;
        }
    }

    bool isJumping{};
    if (const auto activeTask = taskMgr.GetActiveTask()) {
        isJumping = activeTask->GetTaskType() == TASK_COMPLEX_JUMP;
    }

    const CVector pos = ped.GetPosition();

    // Is there something below the ped?
    CColPoint colPoint;
    CEntity*  hitEntity{};
    bool      isOnGround = CWorld::ProcessVerticalLine(pos, pos.z - 1.5f, colPoint, hitEntity, true, true, false, true, false, false, nullptr); // 0x86C6A0
    if (!isOnGround && !isJumping) {
        isOnGround = CWorld::TestSphereAgainstWorld({ pos.x, pos.y, pos.z - 1.f }, 0.15f, const_cast<CPed*>(&ped), true, false, false, false, false, false) != nullptr;
    }
    return !isOnGround;
}

// 0x5F2F70
CPedGeometryAnalyser::WanderPathClearness CPedGeometryAnalyser::IsWanderPathClear(const CVector& from, const CVector& to, float maxHeightChange, int32 maxSamples) {
    if (std::abs(from.z - to.z) > maxHeightChange) {
        return WanderPathClearness::BLOCKED_HEIGHT;
    }

    // Check for buildings on the way (using the lowest Z coord)
    const float minZ = from.z < to.z ? from.z : to.z;
    if (!CWorld::GetIsLineOfSightClear({ from.x, from.y, minZ }, { to.x, to.y, minZ }, true, false, false, false, false, false, false)) {
        return WanderPathClearness::BLOCKED_LOS;
    }

    CVector dir = to - from;
    // 0x5F3045..0x5F307A: the exe sums z*z + y*y + x*x (CVector::Magnitude sums x, y, z), rounded to float by fsqrt
    const float dirLen     = std::sqrt(dir.z * dir.z + dir.y * dir.y + dir.x * dir.x);
    const auto  numSamples = std::min(NOTSA_FTOL(int32, std::floor(dirLen)), maxSamples);
    if (numSamples == 0) {
        return WanderPathClearness::CLEAR;
    }
    dir.Normalise();

    // Check for water
    for (auto i = 1; i < numSamples; i++) {
        const CVector p = from + dir * (float)i;

        float waterZ;
        if (CWaterLevel::GetWaterLevel(p.x, p.y, p.z, waterZ, 0, nullptr)) {
            // If there's no ground above the water, then it's a water
            const float maxZ = !(from.z > to.z) ? to.z : from.z; // 0x5F3140: test ah,0x41 / jne => to.z also for a NaN

            CColPoint colPoint;
            CEntity*  hitEntity{};
            if (!CWorld::ProcessVerticalLine({ p.x, p.y, waterZ }, maxZ, colPoint, hitEntity, true, false, false, false, false)) {
                return WanderPathClearness::BLOCKED_WATER;
            }
        }
    }

    // Check for sudden drops
    CColPoint colPoint;
    CEntity*  hitEntity{};
    if (!CWorld::ProcessVerticalLine(from, from.z - 5.f, colPoint, hitEntity, true, false, false, false, false, false, nullptr)) { // 0x858C80
        return WanderPathClearness::BLOCKED_SHARP_DROP;
    }

    float prevZ = colPoint.m_vecPoint.z + 0.5f;
    for (auto i = 1; i < numSamples; i++) {
        const CVector p = { dir.x * (float)i + from.x, dir.y * (float)i + from.y, prevZ };
        if (!CWorld::ProcessVerticalLine(p, prevZ - 2.f, colPoint, hitEntity, true, false, false, false, false, false, nullptr)) { // 0x858CA0
            return WanderPathClearness::BLOCKED_SHARP_DROP;
        }
        if (std::abs(colPoint.m_vecPoint.z - prevZ) > 1.f) { // 0x858624
            return WanderPathClearness::BLOCKED_SHARP_DROP;
        }
        prevZ = colPoint.m_vecPoint.z + 0.5f;
    }

    return WanderPathClearness::CLEAR;
}

// 0x5F3880
bool CPedGeometryAnalyser::LiesInsideBoundingBox(const CPed& ped, const CVector& posn, CEntity& entity) {
    const auto& entityPos = entity.GetPosition();

    // Quick check using the bounding sphere
    const float radius = entity.GetModelInfo()->GetColModel()->GetBoundRadius();
    // exe 0x5F38BC-0x5F38E2: the sum is (dz^2 + dy^2) + dx^2 (z, y, x order); `fcompp / test ah,0x41 / jne` leaves for r^2 <= distSq or NaN
    const float dx = posn.x - entityPos.x;
    const float dy = posn.y - entityPos.y;
    const float dz = posn.z - entityPos.z;
    const float distSq = (dz * dz + dy * dy) + dx * dx;
    if (!(radius * radius > distSq)) {
        return false;
    }

    const float zPos = ped.GetPosition().z;

    CVector corners[4];
    ComputeEntityBoundingBoxCornersUncached(zPos, entity, corners);

    CVector planes[4];
    float   planesDots[4];
    ComputeEntityBoundingBoxPlanesUncached(zPos, corners, &planes, planesDots);

    // BUG(?): Returns true if the point is behind ANY plane (not all of them)
    for (auto i = 0; i < 4; i++) {
        const float dist = planes[i].x * posn.x + planes[i].z * posn.z + posn.y * planes[i].y + planesDots[i];
        if (dist < 0.f) {
            return true;
        }
    }
    return false;
}

// 0x41B7C0
void* CPointRoute::operator new(size_t size) {
    return GetPointRoutePool()->New();
}

// 0x41B7D0
void CPointRoute::operator delete(void* ptr, size_t sz) {
    if (!ptr) { // NOTSA: `delete nullptr` must be a no-op. MSVC calls a class operator delete even for null when the destructor is trivial, the exe's call sites test for null first (e.g. 0x64A5BE in ~CTaskComplexGoToCarDoorAndStandStill) while the pool's Delete(0) would flip a wild slot
        return;
    }
    GetPointRoutePool()->Delete(reinterpret_cast<CPointRoute*>(ptr));
}
