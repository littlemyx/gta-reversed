/*
    Plugin-SDK file
    Authors: GTA Community. See more here
    https://github.com/DK22Pac/plugin-sdk
    Do not delete this comment block. Respect others' work!
*/
#include "StdInc.h"
#include "PathFind.h"
#include "NodeRoute.h"
#include "Fx/FxFtol.h"
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#endif

#include <reversiblebugfixes/Bugs.hpp>
#include "game_sa/DetachedShared.h"
#line 13

// TODO: Move into the class itself
NOTSA_GLOBAL(s_pathsNeededPosn, 0x977B70, (CVector), {});
NOTSA_GLOBAL(s_bLoadPathsNeeded, 0x96F030, (bool), {});

// TODO: Remove this and use a stack array or smth..
NOTSA_GLOBAL(NumTempExternalNodes, 0x96F02C, (int32), {}); // unused by the game, but CPathFind::Init clears it
NOTSA_GLOBAL(ToBeStreamed, 0x96EFD0, (std::array<bool, NUM_PATH_MAP_AREAS>), {});

NOTSA_GLOBAL(XCoorGiven, 0x96EE80, (std::array<float, 64>), {});
NOTSA_GLOBAL(YCoorGiven, 0x96ED80, (std::array<float, 64>), {});
NOTSA_GLOBAL(ZCoorGiven, 0x96EC80, (std::array<float, 64>), {});
NOTSA_GLOBAL(ConnectsToGiven, 0x96EAC0, (std::array<std::array<int8, 6>, 64>), {}); // Stride is 6 in the original (0x450E90, 0x44DED0)
NOTSA_GLOBAL(DontWanderGiven, 0x96EC40, (std::array<bool, 64>), {}); // `bDontWander` of `AddNodeToNewInterior`

NOTSA_GLOBAL(aInteriorNodeLinkedToExterior, 0x96EA98, (std::array<int32, NUM_PATH_INTERIOR_AREAS>), {});
NOTSA_GLOBAL(aExteriorNodeLinkedTo, 0x977B7C, (std::array<CNodeAddress, NUM_PATH_INTERIOR_AREAS>), = MakeExeNodeAddressArray<NUM_PATH_INTERIOR_AREAS>()); static_assert(sizeof(aExteriorNodeLinkedTo) == 32); // ctor 0x84A080

NOTSA_GLOBAL(aNodesToBeCleared, 0x972CD0, (std::array<CNodeAddress, 5000>), = MakeExeNodeAddressArray<5000>()); static_assert(sizeof(aNodesToBeCleared) == 20000); // ctor 0x84A040

namespace {
// 0x59C910 - `CVector::Normalise` as the original evaluates it: the sum of squares and the reciprocal root stay in the FPU
// (extended precision), every component is stored as float. A length of 0 (or less) only writes `x = 1` (NaN takes the sqrt path).
void NormaliseExt(CVector& v) {
    const x87d sumSq = ((x87d)v.x * v.x + (x87d)v.y * v.y) + (x87d)v.z * v.z;
    if (sumSq <= 0.0) {
        v.x = 1.0f;
    } else {
        const x87d recip = (x87d)1.0 / std::sqrt(sumSq);
        v.x = (float)(v.x * recip);
        v.y = (float)(v.y * recip);
        v.z = (float)(v.z * recip);
    }
}

// 0x44E480 - `CVector2D::Normalise` as the original evaluates it: the sum of squares and the reciprocal root stay in the FPU (extended precision),
// the components are stored as float. A length of 0 (or less) only writes `x = 1` (NaN takes the sqrt path).
void Normalise2DExt(float& x, float& y) {
    const x87d sumSq = (x87d)x * x + (x87d)y * y;
    if (sumSq <= 0.0) {
        x = 1.0f;
    } else {
        const x87d recip = (x87d)1.0 / std::sqrt(sumSq);
        x = (float)(x * recip);
        y = (float)(y * recip);
    }
}
}; // namespace

void CPathFind::InjectHooks() {
    RH_ScopedClass(CPathFind);
    RH_ScopedCategoryGlobal();

    // Hooks commented out because most of the functions have no definitions
    // thus it's not possible to take their address
    // And I'm lazy to add stubs

    RH_ScopedInstall(AddNodeToNewInterior, 0x450E90);
    RH_ScopedInstall(FindNearestExteriorNodeToInteriorNode, 0x450F30);
    RH_ScopedInstall(ThisNodeHasToBeSwitchedOff, 0x44D3E0);
    RH_ScopedInstall(These2NodesAreAdjacent, 0x44D230);
    RH_ScopedInstall(FindRegionForCoors, 0x44D830);
    RH_ScopedInstall(FindYRegionForCoors, 0x44D8C0);
    RH_ScopedInstall(FindXRegionForCoors, 0x44D890);
    RH_ScopedInstall(AddInteriorLinkToExternalNode, 0x44DF30);
    RH_ScopedInstall(AddInteriorLink, 0x44DED0);
    RH_ScopedInstall(MarkRegionsForCoors, 0x44DB60);
    RH_ScopedOverloadedInstall(FindStartPointOfRegion, "", 0x44D930, void(CPathFind::*)(size_t, size_t, float&, float&));
    RH_ScopedInstall(FindYCoorsForRegion, 0x44D910);
    RH_ScopedInstall(FindXCoorsForRegion, 0x44D8F0);
    RH_ScopedInstall(IsAreaNodesAvailable, 0x420AA0);
    RH_ScopedInstall(HaveRequestedNodesBeenLoaded, 0x450DB0);
    RH_ScopedInstall(MakeRequestForNodesToBeLoaded, 0x450D70);
    RH_ScopedInstall(UpdateStreaming, 0x450A60);
    RH_ScopedInstall(TakeWidthIntoAccountForWandering, 0x4509A0);
    RH_ScopedInstall(Shutdown, 0x450950);
    RH_ScopedOverloadedInstall(FindNodeCoorsForScript, "TwoNodes", 0x450780, CVector(CPathFind::*)(CNodeAddress, CNodeAddress, float&, bool*));
    RH_ScopedOverloadedInstall(FindNodeCoorsForScript, "LinkedNode", 0x4505E0, CVector(CPathFind::*)(CNodeAddress, bool*));
    RH_ScopedInstall(IsWaterNodeNearby, 0x450DE0);
    RH_ScopedInstall(CountNeighboursToBeSwitchedOff, 0x4504F0);
    RH_ScopedInstall(FindNodeOrientationForCarPlacement, 0x450320);
    RH_ScopedInstall(GeneratePedCreationCoors_Interior, 0x44ECA0);
    RH_ScopedInstall(GeneratePedCreationCoors, 0x44E790);
    RH_ScopedInstall(FindNodePairClosestToCoors, 0x44FEE0);
    RH_ScopedInstall(FindNodeClosestToCoorsFavourDirection, 0x44FCE0);
    RH_ScopedInstall(FindNodeClosestToCoors, 0x44F460);
    RH_ScopedInstall(MarkRoadNodeAsDontWander, 0x450560);
    //RH_ScopedInstall(AddDynamicLinkBetween2Nodes, 0x4512D0);
    RH_ScopedOverloadedInstall(LoadPathFindData, "Area", 0x452F40, void(CPathFind::*)(int32));
    RH_ScopedOverloadedInstall(LoadPathFindData, "FromStream", 0x4529F0, void(CPathFind::*)(RwStream*, int32));
    RH_ScopedInstall(SwitchPedRoadsOffInArea, 0x452F00);
    RH_ScopedInstall(SwitchRoadsOffInArea, 0x452C80);
    RH_ScopedInstall(SwitchRoadsOffInAreaForOneRegion, 0x452820);
    RH_ScopedInstall(ComputeRoute, 0x452760);
    RH_ScopedInstall(CompleteNewInterior, 0x452270);
    RH_ScopedInstall(RemoveLinksToNewInteriorNode, 0x44DF60);
    RH_ScopedInstall(SwitchOffNodeAndNeighbours, 0x452160);
    RH_ScopedInstall(Find2NodesForCarCreation, 0x452090);
    RH_ScopedInstall(RemoveBadStartNode, 0x44E4F0);
    RH_ScopedInstall(RecordNodesClosestToCoors, 0x44FA30);
    //RH_ScopedInstall(TestCoorsCloseness, 0x452000);
    RH_ScopedInstall(FindNextNodeWandering, 0x451B70);
    RH_ScopedInstall(DoPathSearch, 0x4515D0);
    RH_ScopedInstall(FindParkingNodeInArea, 0x4513F0);
    RH_ScopedInstall(FindLinkBetweenNodes, 0x451350);
    RH_ScopedInstall(ReturnInteriorNodeIndex, 0x451300);
    RH_ScopedInstall(FindNthNodeClosestToCoors, 0x44F8C0);
    RH_ScopedInstall(FindNodeClosestInRegion, 0x44F2C0);
    RH_ScopedInstall(CalcDistToAnyConnectingLinks, 0x44F190);
    RH_ScopedInstall(CalcRoadDensity, 0x44EFC0);
    RH_ScopedInstall(FindPedCreationPosBetweenNodes, 0x44DA30);
    RH_ScopedInstall(TestForPedTrafficLight, 0x44D480);
    RH_ScopedInstall(UnMarkAllRoadNodesAsDontWander, 0x44D400);
    RH_ScopedInstall(TidyUpNodeSwitchesAfterMission, 0x44D3B0);
    RH_ScopedInstall(ThisNodeWillLeadIntoADeadEnd, 0x44D310);
    RH_ScopedInstall(AddNodeToList, 0x44D1E0);
    RH_ScopedInstall(RemoveNodeFromList, 0x44D1B0);
    RH_ScopedInstall(UnLoadPathFindData, 0x44D0F0);
    RH_ScopedInstall(Init, 0x44D080);
    RH_ScopedInstall(GetPathNode, 0x420AC0);
    RH_ScopedInstall(TestCrossesRoad, 0x44D790);
    RH_ScopedInstall(ReInit, 0x44E4E0);
    RH_ScopedInstall(RemoveInterior, 0x44E1A0);
    RH_ScopedInstall(AddDynamicLinkBetween2Nodes_For1Node, 0x44E000);
    RH_ScopedInstall(StartNewInterior, 0x44DE80);
    RH_ScopedInstall(LoadSceneForPathNodes, 0x44DE00);
    RH_ScopedInstall(AreNodesLoadedForArea, 0x44DD10);
    RH_ScopedInstall(ReleaseRequestedNodes, 0x44DD00);
    RH_ScopedInstall(SetPathsNeededAtPosition, 0x44DCD0);
    RH_ScopedInstall(SetLinksBridgeLights, 0x44D960);
    RH_ScopedInstall(Save, 0x5D34C0);
    RH_ScopedInstall(Load, 0x5D3500);
}

void CPathNode::InjectHooks() {
    RH_ScopedClass(CPathNode);
    RH_ScopedCategoryGlobal();
    RH_ScopedInstall(GetPosition, 0x420A10);
}

// 0x44D080
void CPathFind::Init() {
    ZoneScoped;

    NumTempExternalNodes              = 0; // 0x44D080 stores 0 into this exe global
    m_nNumNodeSwitches                = 0;
    m_loadAreaRequestPending = false;

    for (auto i = 0u; i < NUM_TOTAL_PATH_NODE_AREAS; ++i) {
        m_pPathNodes[i] = nullptr;
        m_pNaviNodes[i] = nullptr;
        m_pNodeLinks[i] = nullptr;
        m_pLinkLengths[i] = nullptr;
        m_pPathIntersections[i] = nullptr;
        m_pNaviLinks[i] = nullptr; // BUG: Out of array bounds write, same as in original code
        m_aTempNodes[i] = nullptr;    // BUG: Out of array bounds write, same as in original code
    }

    rng::fill(m_interiorIDs, (uint32)-1);
}

// 0x44E4E0
void CPathFind::ReInit() {
    m_nNumNodeSwitches       = 0;
    m_loadAreaRequestPending = false;
}

// 0x44DD00
void CPathFind::MakeRequestForNodesToBeLoaded(float minX, float maxX, float minY, float maxY) {
    m_loadAreaRequestPending = true;
    m_loadAreaRequestMinX = minX;
    m_loadAreaRequestMaxX = maxX;
    m_loadAreaRequestMinY = minY;
    m_loadAreaRequestMaxY = maxY;
    UpdateStreaming(true);
}

// 0x44DD10
bool CPathFind::AreNodesLoadedForArea(float minX, float maxX, float minY, float maxY) {
    return IterAreasTouchingRect({ minX, minY, maxX, maxY }, [this](auto areaId) -> bool { return IsAreaLoaded(areaId); });
}

// 0x450DB0
bool CPathFind::HaveRequestedNodesBeenLoaded() {
    return AreNodesLoadedForArea(
        m_loadAreaRequestMinX,
        m_loadAreaRequestMaxX,
        m_loadAreaRequestMinY,
        m_loadAreaRequestMaxY
    );
}

// 0x450950
void CPathFind::Shutdown() {
    for (auto x = 0u; x < NUM_PATH_MAP_AREA_X; ++x) {
        for (auto y = 0u; y < NUM_PATH_MAP_AREA_Y; ++y) {
            auto relativeId = x + y * NUM_PATH_MAP_AREA_X;
            if (m_pPathNodes[relativeId]) {
                CStreaming::RemoveModel(DATToModelId(relativeId));
            }
        }
    }
}

bool CPathFind::ThisNodeWillLeadIntoADeadEnd(CPathNode* startNode, CPathNode* endNode) {
    auto curr = startNode, prev = endNode;
    while (true) {
        CPathNode* next{}; // If node has no links (or neither links area is loaded) this will be nullptr
        for (auto& linked : GetNodeLinkedNodes(*curr)) {
            if (&linked == prev) { // Obviously don't count the previous node
                continue;
            }
            if (linked.m_nBehaviourType == 0u || linked.m_nBehaviourType > 10u) { // 0x44D371: 0 (not 4) or > 10
                // I'm unsure what's happening here
                // I think, since this function isn't recursive, they just
                // consider having 2 appropriate links as a non-deadend
                if (next) {
                    return false;
                }
                next = &linked;
            }
        }
        if (!next) { 
            return true;
        }
        prev = curr;
        curr = next;
    }
}

// 0x44D3B0
void CPathFind::TidyUpNodeSwitchesAfterMission() {
    m_nNumNodeSwitches = std::min(54u, m_nNumNodeSwitches); // todo: magic number
}

// 0x44D400
void CPathFind::UnMarkAllRoadNodesAsDontWander() {
    for (auto i = 0u; i < NUM_PATH_MAP_AREAS; ++i) {
        if (!m_pPathNodes[i])
            continue;

        for (auto nodeInd = 0u; nodeInd < m_anNumVehicleNodes[i]; ++nodeInd) {
            m_pPathNodes[i][nodeInd].m_bDontWander = false;
        }
    }
}

// 0x44DD00
void CPathFind::ReleaseRequestedNodes() {
    m_loadAreaRequestPending = false;
}

/*!
* @brief Find intersection info between 2 nodes
* @addr notsa 100% inlined
*/
auto CPathFind::FindIntersection(const CNodeAddress& startNodeAddress, const CNodeAddress& targetNodeAddress) -> CPathIntersectionInfo* {
    // Make sure both nodes areas are loaded
    if (!AreNodeAreasLoaded({ targetNodeAddress, startNodeAddress })) {
        return nullptr;
    }

    const auto& startNode = *GetPathNode(startNodeAddress);
    const auto& nodeLinks = m_pNodeLinks[startNodeAddress.m_wAreaId];
    for (auto i = 0u; i < startNode.m_nNumLinks; i++) {
        const auto linkedNodeIdx = startNode.m_wBaseLinkId + i;
        if (nodeLinks[linkedNodeIdx] == targetNodeAddress) {
            return &m_pPathIntersections[startNodeAddress.m_wAreaId][linkedNodeIdx];
        }
    }

    return nullptr;
}

// 0x44D790
bool CPathFind::TestCrossesRoad(CNodeAddress startNodeAddress, CNodeAddress targetNodeAddress) {
    const auto intersect = FindIntersection(startNodeAddress, targetNodeAddress);
    return intersect && intersect->m_bRoadCross;
}

// 0x44E790
bool CPathFind::GeneratePedCreationCoors(
    float x, float y,
    float minDist1, float maxDist1,
    float minDist2, float maxDist2,
    CVector* outCoords,
    CNodeAddress* outAddress1, CNodeAddress* outAddress2,
    float* outOrientation,
    bool bLowTraffic,
    CMatrix* transformMatrix
) {
    const auto minSpawnProb = NOTSA_FTOL(int32, (x87d)(rand() & 0xFFFF) * (x87d)0x1p-15 * (x87d)15.0f); // 0x858B14, 0x858B48
    const float maxRangeSq  = (float)(((x87d)maxDist1 + (x87d)30.0f) * ((x87d)maxDist1 + (x87d)30.0f)); // 0x858CA4

    const auto areaId = FindRegionForCoors({ x, y }); // 0x44D830

    for (auto attempt = 0; attempt < 300; attempt++) {
        auto* const nodes = m_pPathNodes[areaId];
        if (!nodes || !m_anNumPedNodes[areaId]) {
            continue;
        }
        const auto& node = nodes[(rand() >> 6) % (int32)m_anNumPedNodes[areaId] + (int32)m_anNumVehicleNodes[areaId]];

        const x87d nodeX = (x87d)static_cast<float>(node.m_vPos.x);
        const x87d nodeY = (x87d)static_cast<float>(node.m_vPos.y);
        const x87d distSqExt = (nodeY - (x87d)y) * (nodeY - (x87d)y) + (nodeX - (x87d)x) * (nodeX - (x87d)x);
        float        distSlot  = (float)distSqExt; // the exe keeps this in ONE stack slot [esp+0x20] (0x44E8AD), see `dist` below
        if (!(distSqExt < (double)maxRangeSq)) {
            continue;
        }
        if ((int32)node.m_nSpawnProbability <= minSpawnProb) {
            continue;
        }

        for (auto linkIdx = 0u; linkIdx < node.m_nNumLinks; linkIdx++) {
            if (m_pPathIntersections[areaId][node.m_wBaseLinkId + (int32)linkIdx].m_bRoadCross) {
                continue;
            }
            const auto linkedAddr = m_pNodeLinks[areaId][node.m_wBaseLinkId + (int32)linkIdx];
            if (linkedAddr.m_wAreaId >= 0x40 || !m_pPathNodes[linkedAddr.m_wAreaId]) {
                continue;
            }
            const auto& linked = m_pPathNodes[linkedAddr.m_wAreaId][linkedAddr.m_wNodeId];

            if ((node.m_isSwitchedOff || linked.m_isSwitchedOff) && !bLowTraffic) {
                continue;
            }
            if ((int32)linked.m_nSpawnProbability <= minSpawnProb) {
                continue;
            }

            // 0x44E97E: `fld [esp+0x20]; fsqrt; fstp [esp+0x24]` stores the root back into the SAME slot that held distSq, so every link after the first
            // that gets this far sees sqrt(previous dist) (e.g. 65 -> 8.06 -> 2.84) and passes the `dist < maxDist1` test (exe bug, kept).
            const float dist = (float)std::sqrt((x87d)distSlot);
            distSlot = dist;

            // x87: `(ly - y)` is kept in extended precision for one factor and rounded to float for the other
            const x87d lx = (x87d)static_cast<float>(linked.m_vPos.x);
            const x87d ly = (x87d)static_cast<float>(linked.m_vPos.y);
            const float  lyDiffF = (float)(ly - (x87d)y);
            const x87d sum     = (ly - (x87d)y) * (x87d)lyDiffF + (lx - (x87d)x) * (lx - (x87d)x);
            if (!(dist < maxDist1) && !(std::sqrt(sum) < (double)maxDist1)) {
                continue;
            }

            for (auto tries = 0; tries < 5; tries++) {
                const float t = (float)((x87d)(rand() & 0xFF) * (x87d)0.00390625f); // 0x859AA0
                *outOrientation = t;

                const CVector linkedPos = linked.GetPosition();
                const float   tx = (float)((x87d)t * linkedPos.x);
                const float   ty = (float)((x87d)t * linkedPos.y);
                const float   tz = (float)((x87d)t * linkedPos.z);
                const float   oneMinusT = 1.0f - t;

                const CVector nodePos = node.GetPosition();
                const x87d  nyExt = (x87d)oneMinusT * nodePos.y;
                const float   nzF   = (float)((x87d)oneMinusT * nodePos.z);

                const CVector pos{
                    (float)((x87d)oneMinusT * nodePos.x + (x87d)tx),
                    (float)(nyExt + (x87d)ty),
                    nzF + tz
                };

                const x87d dx = (x87d)pos.x - (x87d)x;
                const x87d dy = (x87d)pos.y - (x87d)y;
                const float  posDist = (float)std::sqrt(dy * dy + dx * dx);

                const bool visible = transformMatrix
                    ? TheCamera.IsSphereVisible(pos, 2.0f, reinterpret_cast<RwMatrix*>(transformMatrix)) // 0x420C40
                    : TheCamera.IsSphereVisible(pos, 2.0f); // 0x420D40

                if (visible
                    ? (posDist > minDist1 && posDist < maxDist1)
                    : (posDist > minDist2 && posDist < maxDist2 && (rand() & 1))
                ) {
                    *outAddress1 = node.GetAddress();
                    *outAddress2 = linked.GetAddress();
                    *outCoords   = pos;

                    bool foundGround{};
                    const auto groundZ = CWorld::FindGroundZFor3DCoord({ pos.x, pos.y, pos.z + 2.0f }, &foundGround, nullptr); // 0x5696C0
                    if (foundGround) {
                        if (std::abs((x87d)groundZ - (x87d)pos.z) > 3.0) { // NOTE: Gives up completely (it doesn't try again)
                            return false;
                        }
                        outCoords->z = groundZ;
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

// 0x44ECA0
bool CPathFind::GeneratePedCreationCoors_Interior(float x, float y, CVector* outCoords, CNodeAddress* unused1, CNodeAddress* unused2, float* outOrientation) {
    const auto areaId = FindRegionForCoors({ x, y }); // 0x44D830

    for (auto attempt = 0; attempt < 200; attempt++) {
        auto* const nodes = m_pPathNodes[areaId];
        if (!nodes || !m_anNumPedNodes[areaId]) {
            continue;
        }

        // Pick a random ped node (ped nodes come after the vehicle nodes)
        const auto& node = nodes[(rand() >> 6) % (int32)m_anNumPedNodes[areaId] + (int32)m_anNumVehicleNodes[areaId]]; // 0x821B1E

        // The original keeps these on the x87 stack (exact: int16 * 0.125)
        const x87d nodeX = (x87d)static_cast<float>(node.m_vPos.x);
        const x87d nodeY = (x87d)static_cast<float>(node.m_vPos.y);
        const x87d nodeZ = (x87d)static_cast<float>(node.m_vPos.z);

        if (!((nodeY - (x87d)y) * (nodeY - (x87d)y) + (nodeX - (x87d)x) * (nodeX - (x87d)x) < 2500.0)) {
            continue;
        }
        if (!(nodeZ > 900.0)) {
            continue;
        }

        for (auto linkIdx = 0u; linkIdx < node.m_nNumLinks; linkIdx++) {
            const auto linkedAddr = m_pNodeLinks[areaId][node.m_wBaseLinkId + (int32)linkIdx];
            if (linkedAddr.m_wAreaId >= 0x40 || !m_pPathNodes[linkedAddr.m_wAreaId]) {
                continue;
            }
            const auto& linked = m_pPathNodes[linkedAddr.m_wAreaId][linkedAddr.m_wNodeId];

            for (auto tries = 0; tries < 5; tries++) {
                const x87d t = (x87d)(rand() & 0xFF) * (x87d)0.00390625f; // 0x859AA0
                *outOrientation = (float)t;

                const x87d oneMinusT = (x87d)(1.0f - (float)t); // Spilled to a float temp
                const x87d ax = (x87d)static_cast<float>(linked.m_vPos.x);
                const x87d ay = (x87d)static_cast<float>(linked.m_vPos.y);
                const x87d az = (x87d)static_cast<float>(linked.m_vPos.z);

                // x and z go through float temporaries, y stays in extended precision
                outCoords->x = (float)(nodeX * oneMinusT) + (float)(ax * t);
                outCoords->y = (float)(ay * t + nodeY * oneMinusT);
                outCoords->z = (float)(nodeZ * oneMinusT) + (float)(az * t);

                bool foundGround{};
                const auto groundZ = CWorld::FindGroundZFor3DCoord({ outCoords->x, outCoords->y, outCoords->z + 2.0f }, &foundGround, nullptr); // 0x5696C0
                if (foundGround && std::abs((x87d)groundZ - (x87d)outCoords->z) < 3.0) {
                    outCoords->z = groundZ;
                    return true;
                }
            }
        }
    }
    return false;
}

// 0x44D480
bool CPathFind::TestForPedTrafficLight(CNodeAddress startNodeAddress, CNodeAddress targetNodeAddress) {
    const auto intersect = FindIntersection(startNodeAddress, targetNodeAddress);
    return intersect && intersect->m_bPedTrafficLight;
}

// 0x4509A0
CVector CPathFind::TakeWidthIntoAccountForWandering(CNodeAddress nodeAddress, int16 randomSeed) {
    // Invalid area, or area not loaded
#ifdef NOTSA_STATEHASH
    const bool wn = notsa::rr::Wn169On(); // BOOTLOG169 (log only)
#endif
    if (!nodeAddress.IsValid() || !IsAreaNodesAvailable(nodeAddress)) {
#ifdef NOTSA_STATEHASH
        if (wn) notsa::rr::BootLog169("twf.ret", "why,area,node,seed", { 1 /* invalidOrAreaNotAvailable */, (int)nodeAddress.m_wAreaId, (int)nodeAddress.m_wNodeId, (int)randomSeed });
#endif
        return {};
    }

    auto node         = GetPathNode(nodeAddress);
    auto basePosition = node->GetPosition();
    // NOTE: The original masks the (sign extended) seed, `%` / `/` would differ for negative seeds
    auto offsetX      = float(node->m_nPathWidth * ((randomSeed & 0xF) - 7)); // bottom 4 bits remapped to [-7 : +8]
    auto offsetY      = float(node->m_nPathWidth * (((randomSeed >> 4) & 0xF) - 7)); // next 4 bits remapped to [-7 : +8]
    auto offset       = CVector{ offsetX * 0.00775f, offsetY * 0.00775f, 0.f };
#ifdef NOTSA_STATEHASH
    if (wn) notsa::rr::BootLog169("twf", "area,node,seed,pathWidth,bx,by,bz,offX,offY,offsetX,offsetY,rx,ry,rz", { (int)nodeAddress.m_wAreaId, (int)nodeAddress.m_wNodeId, (int)randomSeed, (int)node->m_nPathWidth, basePosition.x, basePosition.y, basePosition.z,
        offsetX, offsetY, offset.x, offset.y, (basePosition + offset).x, (basePosition + offset).y, (basePosition + offset).z });
#endif
    return basePosition + offset;
}

// 0x44F8C0
CNodeAddress CPathFind::FindNthNodeClosestToCoors(CVector pos, uint8 nodeType, float maxDistance, bool bLowTraffic, bool bUnkn, int32 nthNode, bool bBoatsOnly,
                                                  bool bIgnoreInterior, CNodeAddress* outNode) {
    // Reset the "visited" flag (`unk1`) of all (vehicle/ped) nodes
    // BUG: For `nodeType` > 1 the range of the previous area (initially: `nthNode`, `nthNode`) is reused, which can write out of bounds. Same as the original.
    int32 rangeBegin = nthNode, rangeEnd = nthNode;
    for (auto areaId = 0u; areaId < NUM_TOTAL_PATH_NODE_AREAS; areaId++) {
        if (!m_pPathNodes[areaId]) {
            continue;
        }
        if (nodeType == 0) { // Vehicle nodes
            rangeBegin = 0;
            rangeEnd   = (int32)m_anNumVehicleNodes[areaId];
        } else if (nodeType == 1) { // Ped nodes
            rangeBegin = (int32)m_anNumVehicleNodes[areaId];
            rangeEnd   = (int32)m_anNumNodes[areaId];
        }
        for (auto i = rangeBegin; i < rangeEnd; i++) {
            m_pPathNodes[areaId][i].unk1 = false;
        }
    }

    for (; nthNode > 0; nthNode--) {
        const auto addr = FindNodeClosestToCoors(pos, (ePathType)nodeType, maxDistance, bLowTraffic, bUnkn, 1, bBoatsOnly, bIgnoreInterior);
        if (outNode) {
            *outNode = addr;
        }
        if (addr.m_wAreaId == (uint16)-1) {
            return addr;
        }
        GetPathNode(addr)->unk1 = true; // Mark as visited
    }
    return FindNodeClosestToCoors(pos, (ePathType)nodeType, maxDistance, bLowTraffic, bUnkn, 1, bBoatsOnly, 0);
}

// 0x451B70
void CPathFind::FindNextNodeWandering(uint8 nodeType, CVector vecPos, CNodeAddress* originAddress, CNodeAddress* targetAddress, uint8 dir, uint8* outDir) {
    // NOTE: The original keeps most of the below at extended precision (x87), hence the `double`s.
    CNodeAddress lastOrigin{}; // The node id is uninitialized in the original if `originAddress` is null, but it is only read if the area is valid
    CNodeAddress cur{};
#ifdef NOTSA_STATEHASH
    const bool wn = notsa::rr::Wn169On(); // BOOTLOG169 (log only)
    notsa::rr::Wn169Fin wnFin(wn, targetAddress, outDir, originAddress);
    if (wn) {
        notsa::rr::BootLog169("fnw.in", "nodeType,px,py,pz,origNull,origArea,origNode,tgtArea,tgtNode,dir", { (int)nodeType, vecPos.x, vecPos.y, vecPos.z, (int)(originAddress == nullptr),
            originAddress ? (int)originAddress->m_wAreaId : -2, originAddress ? (int)originAddress->m_wNodeId : -2, (int)targetAddress->m_wAreaId, (int)targetAddress->m_wNodeId, (int)dir });
    }
#define WN169(...) do { if (wn) notsa::rr::BootLog169(__VA_ARGS__); } while (0)
#else
#define WN169(...) do {} while (0)
#endif

    bool findClosest = true;
    if (originAddress) {
        lastOrigin = *originAddress;
        if (lastOrigin.m_wAreaId != (uint16)-1) {
            if (!m_pPathNodes[lastOrigin.m_wAreaId]) {
                WN169("fnw.ret", "why,area", { 1 /* originAreaNotLoaded */, (int)lastOrigin.m_wAreaId });
                targetAddress->m_wAreaId = (uint16)-1;
                *outDir = 0;
                return;
            }

            // Is the origin close enough?
            const auto& originNode = m_pPathNodes[lastOrigin.m_wAreaId][lastOrigin.m_wNodeId];
            const auto  originPos  = originNode.GetPosition();
            const x87d dx = (x87d)vecPos.x - (x87d)originPos.x;
            const x87d dy = (x87d)vecPos.y - (x87d)originPos.y;
            const x87d dz = (x87d)vecPos.z - (x87d)originPos.z;
            const float  distSq = (float)(dz * dz + dy * dy + dx * dx); // Stored as float in the original

            x87d radius = (x87d)originNode.m_nPathWidth * (x87d)0.125f;
            if (7.0 > radius) {
                radius = (x87d)7.0;
            }
            if (!(std::sqrt((x87d)distSq) > radius)) {
                cur         = lastOrigin;
                findClosest = false;
            }
            WN169("fnw.origin", "area,node,ox,oy,oz,distSq,dist,pathWidth,radius,closeEnough", { (int)lastOrigin.m_wAreaId, (int)lastOrigin.m_wNodeId, originPos.x, originPos.y, originPos.z, distSq, (float)std::sqrt((x87d)distSq), (int)originNode.m_nPathWidth, (float)radius, (int)!findClosest });
        } else {
            WN169("fnw.origin", "area,why", { (int)lastOrigin.m_wAreaId, 2 /* originAreaInvalid */ });
        }
    } else {
        WN169("fnw.origin", "why", { 3 /* originAddressNull */ });
    }
    if (findClosest) {
        cur = FindNodeClosestToCoors(vecPos, (ePathType)nodeType, 999999.875f /* 0x497423FE */, 0, 0, 0, 0, 0);
        WN169("fnw.closest", "nodeType,maxDist,unk2,unk3,unk4,boats,unk6,resArea,resNode", { (int)nodeType, 999999.875f, 0, 0, 0, 0, 0, (int)cur.m_wAreaId, (int)cur.m_wNodeId });
    }

    if (cur.m_wAreaId == (uint16)-1 || !m_pPathNodes[cur.m_wAreaId]) {
        WN169("fnw.nocur", "area,node,loaded", { (int)cur.m_wAreaId, (int)cur.m_wNodeId, (int)(cur.m_wAreaId != (uint16)-1 && m_pPathNodes[cur.m_wAreaId]) });
        targetAddress->m_wAreaId = (uint16)-1;
        cur.m_wAreaId            = (uint16)-1;
        *outDir                  = 0;
        *targetAddress           = cur;
    } else {
        const auto& node = m_pPathNodes[cur.m_wAreaId][cur.m_wNodeId];

        targetAddress->m_wAreaId = (uint16)-1;

        const x87d angle = (x87d)dir * (x87d)0.7853982f; // 0x859AB0 (pi / 4)
        const float  sinA  = (float)x87::sin(angle);
        const float  cosA  = (float)x87::cos(angle);
        WN169("fnw.node", "area,node,px,py,pz,numLinks,baseLink,switchedOff,dontWander,pathWidth,dir,sinA,cosA", { (int)cur.m_wAreaId, (int)cur.m_wNodeId, node.GetPosition().x, node.GetPosition().y, node.GetPosition().z, (int)node.m_nNumLinks,
            (int)node.m_wBaseLinkId, (int)node.m_isSwitchedOff, (int)node.m_bDontWander, (int)node.m_nPathWidth, (int)dir, sinA, cosA });

        float best = -999999.0f;
        for (int16 i = 0; i < (int32)node.m_nNumLinks; i++) {
            const auto cand = m_pNodeLinks[node.m_wAreaId][node.m_wBaseLinkId + i];
            if (!m_pPathNodes[cand.m_wAreaId]) {
                WN169("fnw.link", "i,area,node,loaded,skip", { (int)i, (int)cand.m_wAreaId, (int)cand.m_wNodeId, 0, 1 /* candAreaNotLoaded */ });
                continue;
            }
            const auto& candNode = m_pPathNodes[cand.m_wAreaId][cand.m_wNodeId];

            if (!node.m_isSwitchedOff && candNode.m_isSwitchedOff) {
                WN169("fnw.link", "i,area,node,loaded,nodeSwitchedOff,candSwitchedOff,nodeDontWander,candDontWander,skip", { (int)i, (int)cand.m_wAreaId, (int)cand.m_wNodeId, 1, (int)node.m_isSwitchedOff, (int)candNode.m_isSwitchedOff, (int)node.m_bDontWander, (int)candNode.m_bDontWander, 2 /* candSwitchedOff */ });
                continue;
            }
            if (!node.m_bDontWander && candNode.m_bDontWander) {
                WN169("fnw.link", "i,area,node,loaded,nodeSwitchedOff,candSwitchedOff,nodeDontWander,candDontWander,skip", { (int)i, (int)cand.m_wAreaId, (int)cand.m_wNodeId, 1, (int)node.m_isSwitchedOff, (int)candNode.m_isSwitchedOff, (int)node.m_bDontWander, (int)candNode.m_bDontWander, 3 /* candDontWander */ });
                continue;
            }

            const x87d dx  = (x87d)(float)candNode.m_vPos.x - (x87d)(float)node.m_vPos.x; // `int16 * 0.125f` is exact
            const x87d dy  = (x87d)(float)candNode.m_vPos.y - (x87d)(float)node.m_vPos.y;
            const x87d inv = (x87d)1.0 / std::sqrt(dy * dy + dx * dx);
            const float  nx  = (float)(inv * dx);
            const float  ny  = (float)(inv * dy);

            const x87d dot = (x87d)ny * (x87d)cosA + (x87d)nx * (x87d)sinA;
            WN169("fnw.link", "i,area,node,loaded,nodeSwitchedOff,candSwitchedOff,nodeDontWander,candDontWander,cx,cy,nx,ny,dotF,dotBits,bestBefore,accepted", { (int)i, (int)cand.m_wAreaId, (int)cand.m_wNodeId, 1, (int)node.m_isSwitchedOff, (int)candNode.m_isSwitchedOff, (int)node.m_bDontWander, (int)candNode.m_bDontWander,
                candNode.GetPosition().x, candNode.GetPosition().y, nx, ny, (float)dot, (unsigned long long)std::bit_cast<uint64_t>((double)dot), best, (int)(dot >= (double)best) });
            if (!(dot >= (double)best)) { // `FCOM` + `TEST AH, 1` + `JNZ`: Skips if less than, or unordered
                continue;
            }
            best           = (float)dot;
            *targetAddress = cand;

            // Direction of the chosen link (0..7)
            if (nx >= 0.0f) {
                if (2.f * std::abs(ny) < nx) {
                    *outDir = 2;
                } else if (2.f * nx < ny) {
                    *outDir = 0;
                } else if (nx * -2.f > ny) {
                    *outDir = 4;
                } else {
                    *outDir = ny > 0.f ? 1 : 3;
                }
            } else {
                if (2.f * std::abs(ny) < -nx) {
                    *outDir = 6;
                } else if (nx * -2.f < ny) {
                    *outDir = 0;
                } else if (2.f * nx > ny) {
                    *outDir = 4;
                } else {
                    *outDir = ny > 0.f ? 7 : 5;
                }
            }
            WN169("fnw.pick", "i,area,node,outDir,best", { (int)i, (int)cand.m_wAreaId, (int)cand.m_wNodeId, (int)*outDir, best });
        }
        WN169("fnw.afterLoop", "tgtArea,tgtNode,best", { (int)targetAddress->m_wAreaId, (int)targetAddress->m_wNodeId, best });

        // BUG: Crashes if `originAddress` is null (and a valid node was found)
        if (!notsa::IsFixBugs() || originAddress) {
            *originAddress = cur;
        }
        if (targetAddress->m_wAreaId == (uint16)-1) {
            WN169("fnw.nolink", "curArea,curNode", { (int)cur.m_wAreaId, (int)cur.m_wNodeId }); // no usable link: the node itself becomes the target
            *outDir        = 0;
            *targetAddress = cur;
        }
    }

    // If the chosen node is the one we came from, try to pick the first link of it with loaded nodes instead
    if (targetAddress->m_wAreaId == lastOrigin.m_wAreaId
        && targetAddress->m_wNodeId == lastOrigin.m_wNodeId
        && lastOrigin.m_wAreaId != (uint16)-1
        && m_pPathNodes[lastOrigin.m_wAreaId]
    ) {
        const auto& node = m_pPathNodes[lastOrigin.m_wAreaId][lastOrigin.m_wNodeId];
        for (int32 i = 0; i < (int32)node.m_nNumLinks; i++) {
            const auto linked = m_pNodeLinks[node.m_wAreaId][node.m_wBaseLinkId + i];
            if (m_pPathNodes[linked.m_wAreaId]) {
                WN169("fnw.sameAsOrigin", "i,area,node", { i, (int)linked.m_wAreaId, (int)linked.m_wNodeId }); // chosen == origin: first loaded link instead
                *targetAddress = linked;
                return;
            }
        }
        WN169("fnw.sameAsOrigin", "i", { -1 }); // chosen == origin and no link loaded: unchanged
    }
#undef WN169
}

// 0x4515D0
void CPathFind::DoPathSearch(
    ePathType pathType,
    CVector originPos,
    CNodeAddress originAddrAddrHint, // If invalid/area not loaded the closest node to `originPos` is used.
    CVector targetPos,
    CNodeAddress* outResultNodes,
    int16& outNodesCount,
    int32 maxNodesToFind,
    float* outDistance,
    float maxSearchDistance,
    CNodeAddress* targetNodeAddrHint, // If null/invalid/area not loaded the closest node to `targetPos` is used.
    float maxSearchDepth,
    bool sameLaneOnly,
    CNodeAddress forbiddenNodeAddr,
    bool bAllowWaterNodeTransitions,
    bool forBoats
) {
    // Moved this up here, as it's set in every return path
    outNodesCount = 0;
    m_totalNumNodesInPathFindHashTable = 0u; // Original resets this at the very start (not just before the search)

    const auto ResolveNode = [&, this](CVector nodePosn, CNodeAddress* addr) {
        if (addr && addr->IsValid()) {
            // In case area is not loaded we still fall-back to
            // finding the closest node, as that will yield the
            // node closest in a loaded area
            if (IsAreaNodesAvailable(*addr)) {
                return GetPathNode(*addr);
            }
        }
        const auto foundAddr = FindNodeClosestToCoors(
            nodePosn,
            pathType,
            maxSearchDistance,
            false,
            false,
            false,
            forBoats,
            false
        );
        return foundAddr.IsValid()
            ? GetPathNode(foundAddr)
            : nullptr;
    };

    // Resolve addresses to use. Dont use `originAddrAddr` or `targetNodeAddr` after this point
    CPathNode *origin, *target{};
    if (   !(origin = ResolveNode(originPos, &originAddrAddrHint))
        || !(target = ResolveNode(targetPos, targetNodeAddrHint))
    ) {
    fail:
        outNodesCount = 0;
        if (outDistance) {
            *outDistance = 100'000.f;
        }
        return;
    }

    // Check if the 2 nodes ended up being the same
    if (*origin == *target) {
        outNodesCount = 0;
        if (outDistance) {
            *outDistance = 0.f;
        }
        return;
    }

    // Check if flood fill values match, if not, fail
    if (origin->m_nFloodFill != target->m_nFloodFill) {
        goto fail;
    }

    rng::fill(m_pathFindHashTable, nullptr);

    AddNodeToList(target, 0);

    size_t numNodesToBeCleared{};
    const auto AddNodeToBeCleared = [&](const CPathNode& node) {
        if (numNodesToBeCleared < std::size(aNodesToBeCleared)) {
            aNodesToBeCleared[numNodesToBeCleared++] = node.GetAddress();
        }
    };
    AddNodeToBeCleared(*target);

    size_t iterDepth{};
    bool finished{};
    while (true) {
        // Dijkstra's algorithm (probably)

        // Find distances
        for (auto node = m_pathFindHashTable[iterDepth % std::size(m_pathFindHashTable)]; node; node = node->m_next) {
            if (*node == *origin) {
                finished = true;
            }

            for (auto linkNum = 0u; linkNum < node->m_nNumLinks; linkNum++) {
                const auto linkIdx    = node->m_wBaseLinkId + linkNum;
                const auto linkedAddr = m_pNodeLinks[node->m_wAreaId][linkIdx];

                if (!IsAreaNodesAvailable(linkedAddr)) {
                    continue;
                }

                auto& linked = *GetPathNode(linkedAddr);

                // Omitted the bool variable and instead used `continue`s

                if (sameLaneOnly) { // 0x451814
                    const auto& naviLinkAddr = m_pNaviLinks[node->m_wAreaId][linkIdx];
                    if (IsAreaLoaded(naviLinkAddr.m_wAreaId)) {
                        const auto& naviLink = GetCarPathLink(naviLinkAddr);
                        if (naviLink.m_attachedTo == linked.GetAddress()) {
                            if (!naviLink.m_numSameDirLanes) {
                                continue;
                            }
                        } else if (!naviLink.m_numOppositeDirLanes) {
                            continue;
                        }
                    }
                }

                if (forbiddenNodeAddr == linked.GetAddress()) {
                    continue;
                }

                // 0x451885
                if (node->m_bWaterNode != linked.m_bWaterNode && !bAllowWaterNodeTransitions) {
                    continue;
                }

                // 0x4518BD
                const auto distToOriginFromLinked = node->m_totalDistFromOrigin + m_pLinkLengths[node->m_wAreaId][linkIdx];

                // If this new route we found is better than the previous re-insert node into hashtable
                if (distToOriginFromLinked < linked.m_totalDistFromOrigin) {
                    if (linked.m_totalDistFromOrigin != SHRT_MAX - 1) { // Why the fuck they used this instead of `SHRT_MAX`?
                        RemoveNodeFromList(&linked);
                    } else {
                        AddNodeToBeCleared(linked);
                    }
                    AddNodeToList(&linked, distToOriginFromLinked);
                }
            }

            // We've visited this node, so remove it
            RemoveNodeFromList(node);
        }

        // No more nodes? Well, too sad.
        if (!m_totalNumNodesInPathFindHashTable) {
            break;
        }

        // Hit limit?
        if (++iterDepth > maxSearchDepth) {
            break;
        }

        if (numNodesToBeCleared >= std::size(aNodesToBeCleared) - 50) {
            break;
        }

        if (!finished) { // Inverted 0x4519C0 
            continue;
        }

        if (outDistance) {
            *outDistance = origin->m_totalDistFromOrigin;
        }
        if (outResultNodes) { // Weird check really, because below it isn't checked :D
            outResultNodes[outNodesCount++] = origin->GetAddress();
        }

        // Walk back from the origin to the target, following the links that decrease the distance
        // NOTE: Original would loop forever if no matching link is found, but that can't happen for a valid search
        for (auto node = origin; outNodesCount < maxNodesToFind && node != target;) {
            for (auto linkNum = 0u; linkNum < node->m_nNumLinks; linkNum++) {
                const auto linkIdx    = node->m_wBaseLinkId + linkNum;
                const auto linkedAddr = m_pNodeLinks[node->m_wAreaId][linkIdx];
                if (!IsAreaNodesAvailable(linkedAddr)) {
                    continue;
                }
                const auto linked = GetPathNode(linkedAddr);
                if (node->m_totalDistFromOrigin - m_pLinkLengths[node->m_wAreaId][linkIdx] == linked->m_totalDistFromOrigin) {
                    outResultNodes[outNodesCount++] = linkedAddr;
                    node = linked;
                    break;
                }
            }
        }
        break;
    }
    for (auto& addr : aNodesToBeCleared | rng::views::take(numNodesToBeCleared)) {
        GetPathNode(addr)->m_totalDistFromOrigin = SHRT_MAX - 1;
    }
}

// 0x452760
void CPathFind::ComputeRoute(uint8 nodeType, const CVector& vecStart, const CVector& vecEnd, const CNodeAddress& startAddress, CNodeRoute* route) {
    CNodeAddress nodes[8]{}; // Only the area IDs were initialized in the original (to `-1`)
    int16        numNodes{};

    // [0x8A5F44] - An (area = -1, node = 0) address, used as the "forbidden node" (effectively none)
    const auto forbiddenNode = NOTSA_GLOBAL_EXPR(0x8A5F44, (CNodeAddress), notsa::shared::NoNode);

    DoPathSearch(
        (ePathType)nodeType,
        vecStart,
        startAddress,
        vecEnd,
        nodes,
        numNodes,
        8,
        nullptr,
        999999.88f,
        nullptr,
        999999.88f,
        false,
        forbiddenNode,
        false,
        false
    );

    route->m_NumEntries = 0;
    for (auto i = 0; i < numNodes; i++) {
        if (route->m_NumEntries < 8) {
            route->m_Entries[route->m_NumEntries++] = nodes[i];
        }
    }
}

// 0x44D960
void CPathFind::SetLinksBridgeLights(float fXMin, float fXMax, float fYMin, float fYMax, bool value) {
    for (auto areaId = 0u; areaId < NUM_PATH_MAP_AREAS; areaId++) {
        if (!IsAreaLoaded(areaId)) {
            continue;
        }

        // 0x44D960: the links are walked directly (the number of car path links is not limited to the 10 bits of a CCarPathLinkAddress) and the bounds are STRICT (a NaN rejects)
        for (auto n = 0; n < (int32)m_anNumCarPathLinks[areaId]; n++) {
            auto& node = m_pNaviNodes[areaId][n];
            const auto pos = node.GetNodeCoors();
            if (fXMin < pos.x && pos.x < fXMax && fYMin < pos.y && pos.y < fYMax) {
                node.m_bridgeLights = value;
            }
        }
    }
}

// 0x4505E0
CVector CPathFind::FindNodeCoorsForScript(CNodeAddress address, bool* bFound) {
    if (address.m_wAreaId == (uint16)-1 || !m_pPathNodes[address.m_wAreaId]) {
        if (bFound) {
            *bFound = false;
        }
        return {};
    }
    if (bFound) {
        *bFound = true;
    }

    const auto& node    = m_pPathNodes[address.m_wAreaId][address.m_wNodeId];
    const auto  nodePos = node.GetPosition();

    // Without a width, or without links, this is just the node's position
    if (!node.m_nPathWidth || !node.m_nNumLinks) {
        return nodePos;
    }

    // The node's first link (NOTE: the area of the linked node can be invalid, the original doesn't check that)
    const auto link = m_pNodeLinks[address.m_wAreaId][node.m_wBaseLinkId];
    if (!m_pPathNodes[link.m_wAreaId]) {
        return nodePos;
    }
    const auto linkedPos = m_pPathNodes[link.m_wAreaId][link.m_wNodeId].GetPosition();

    // Direction to the linked node (stored as float)
    float dx = (float)((x87d)linkedPos.x - nodePos.x);
    float dy = (float)((x87d)linkedPos.y - nodePos.y);
    Normalise2DExt(dx, dy); // 0x44E480

    // The (left) perpendicular of the direction (that is flipped to point to +X, NaN counts as +X), at `width / 16 + 2.7` distance
    const auto perp   = dx < 0.0f ? CVector{ dy, -dx, 0.0f } : CVector{ -dy, dx, 0.0f };
    const auto offset = (float)((x87d)node.m_nPathWidth * 0.0625f + 2.7f); // 0x858620, 0x859AA8
    return nodePos + CVector{ perp.x * offset, perp.y * offset, perp.z * offset };
}

// 0x450780
CVector CPathFind::FindNodeCoorsForScript(CNodeAddress nodeAddrA, CNodeAddress nodeAddrB, float& outHeadingDeg, bool* outFound) {
    if (nodeAddrA.m_wAreaId == (uint16)-1 || nodeAddrB.m_wAreaId == (uint16)-1 || !m_pPathNodes[nodeAddrA.m_wAreaId] || !m_pPathNodes[nodeAddrB.m_wAreaId]) {
        if (outFound) {
            *outFound = false;
        }
        return {};
    }
    if (outFound) {
        *outFound = true;
    }

    const auto& nodeA = m_pPathNodes[nodeAddrA.m_wAreaId][nodeAddrA.m_wNodeId];
    const auto  posA  = nodeA.GetPosition();
    const auto  posB  = m_pPathNodes[nodeAddrB.m_wAreaId][nodeAddrB.m_wNodeId].GetPosition();

    // The heading: `atan2(-dx, dy) * (180 / PI)`, where `dx` is not rounded to float (x87), `dy` is
    const auto dy = (float)((x87d)posB.y - posA.y);
    const auto dx = (x87d)posB.x - posA.x;
    // Original (0x45083E-0x45084C): `fchs; fld dy; fpatan; fmul [0x859878]; fstp [outHeadingDeg]` - the inline x87 `fpatan`, NOT the libm atan2 (uncompiled)
    outHeadingDeg = (float)(X87R(x87::atan2((double)-dx, (double)dy) * (double)57.2957763671875f)); // 0x859878

    if (!nodeA.m_nPathWidth) {
        return posA;
    }

    // BUG: The original normalizes the 3D vector (dx, dy, posA.z) (the Z is left over from the position of A on the stack)
    CVector dir{ (float)dx, dy, posA.z };
    NormaliseExt(dir); // 0x59C910

    // The (right) perpendicular of the direction, at `width / 16 + 2.7` distance
    const auto offset = (float)((x87d)nodeA.m_nPathWidth * 0.0625f + 2.7f); // 0x858620, 0x859AA8
    return posA + CVector{ dir.y * offset, -dir.x * offset, 0.0f * offset };
}

// 0x450560
void CPathFind::MarkRoadNodeAsDontWander(float x, float y, float z) {
    CVector pos = {x, y, z};
    auto node = FindNodeClosestToCoors(pos, PATH_TYPE_VEH, 999999.88f, 0, 0, 0, 0, 0);
    if (node.IsValid()) {
        m_pPathNodes[node.m_wAreaId][node.m_wNodeId].m_bDontWander = true;
    }
}

// 0x452820
void CPathFind::SwitchRoadsOffInAreaForOneRegion(float xMin, float xMax, float yMin, float yMax, float zMin, float zMax, bool bSwitchOff, bool bCars, int areaId, bool bBackToOriginal) {
    assert(areaId >= 0 && areaId < NUM_PATH_MAP_AREAS);

    if (!IsAreaLoaded(areaId)) {
        return;
    }

    auto start = bCars ? 0 : m_anNumVehicleNodes[areaId];
    auto end   = bCars ? m_anNumVehicleNodes[areaId] : m_anNumNodes[areaId];

    for (auto nodeIdx = start; nodeIdx < end; ++nodeIdx) {
        CPathNode& node     = m_pPathNodes[areaId][nodeIdx];
        const auto position = node.GetPosition();

        if (!(position.x >= xMin && position.x <= xMax && position.y >= yMin && position.y <= yMax && position.z >= zMin && position.z <= zMax)) { // (0x4528A2: a NaN bound skips the node)
            continue;
        }
        if (!ThisNodeHasToBeSwitchedOff(&node) || node.m_isSwitchedOff == (bBackToOriginal ? node.m_isSwitchedOffOriginal : bSwitchOff)) {
            continue;
        }
        CPathNode* next1{};
        CPathNode* next2{};

        SwitchOffNodeAndNeighbours(&node, next1, &next2, bSwitchOff, bBackToOriginal);

        for (auto iter = next1; iter;) {
            SwitchOffNodeAndNeighbours(iter, iter, nullptr, bSwitchOff, bBackToOriginal);
        }
        for (auto iter = next2; iter;) {
            SwitchOffNodeAndNeighbours(iter, iter, nullptr, bSwitchOff, bBackToOriginal);
        }
    }
}

// NOTSA
CPathNode* CPathFind::GetPathNode(CNodeAddress address) {
    assert(address.IsValid());
    assert(IsAreaNodesAvailable(address));
    return &m_pPathNodes[address.m_wAreaId][address.m_wNodeId];
}

// notsa
CCarPathLinkAddress CPathFind::GetNaviLink(uint16 area, uint16 linkId) const {
    assert(area < NUM_PATH_MAP_AREAS);
    assert(linkId < m_anNumAddresses[area]);
    return m_pNaviLinks[area][linkId];
}

// NOTSA
bool CPathFind::FindNodeCoorsForScript(CVector& outPos, CNodeAddress addr) {
    bool valid{};
    outPos = FindNodeCoorsForScript(addr, &valid);
    return valid;
}

// 0x452F40
void CPathFind::LoadPathFindData(int32 areaId) {
    CTimer::Suspend();
    sprintf_s(gString, "data\\paths\\nodes%d.dat", areaId);
    auto* stream = RwStreamOpen(RwStreamType::rwSTREAMFILENAME, RwStreamAccessType::rwSTREAMREAD, gString);
    LoadPathFindData(stream, areaId);
    RwStreamClose(stream, nullptr); // 0x452F7A..0x452F7D: the exe closes the stream (the port leaked a file handle per area load)
    CTimer::Resume();
}

// 0x4529F0
void CPathFind::LoadPathFindData(RwStream* stream, int32 areaId) {
    RwStreamRead(stream, &m_anNumNodes[areaId],        sizeof(m_anNumNodes[areaId]));
    RwStreamRead(stream, &m_anNumVehicleNodes[areaId], sizeof(m_anNumVehicleNodes[areaId]));
    RwStreamRead(stream, &m_anNumPedNodes[areaId],     sizeof(m_anNumPedNodes[areaId]));
    RwStreamRead(stream, &m_anNumCarPathLinks[areaId], sizeof(m_anNumCarPathLinks[areaId]));
    RwStreamRead(stream, &m_anNumAddresses[areaId],    sizeof(m_anNumAddresses[areaId]));

    assert(m_anNumNodes[areaId] == m_anNumVehicleNodes[areaId] + m_anNumPedNodes[areaId]);

    auto numNodes = m_anNumNodes[areaId];
    if (numNodes) {
        m_pPathNodes[areaId] = new CPathNode[numNodes];
#ifdef NOTSA_PORTABLE
        // P-2h: the file stride is 0x1C (CPathNode_File); CPathNode is 40 B on LP64 (hash-chain pointers)
        notsa::LoadPathNodesFromFile(m_pPathNodes[areaId], numNodes, [stream](void* dst, size_t bytes) { RwStreamRead(stream, dst, (uint32)bytes); });
#else
        RwStreamRead(stream, m_pPathNodes[areaId], sizeof(CPathNode) * numNodes);
#endif
    } else {
        m_pPathNodes[areaId] = new CPathNode[1];
    }

    auto numCarPathLinks = m_anNumCarPathLinks[areaId];
    if (numCarPathLinks) {
        m_pNaviNodes[areaId] = new CCarPathLink[numCarPathLinks];
        RwStreamRead(stream, m_pNaviNodes[areaId], sizeof(CCarPathLink) * numCarPathLinks);
    } else {
        m_pNaviNodes[areaId] = nullptr;
    }

    auto numAddresses = m_anNumAddresses[areaId];
    if (numAddresses) {
        auto numToAdd = numAddresses + NUM_DYNAMIC_LINKS_PER_AREA * 12;
        m_pNodeLinks[areaId] = new CNodeAddress[numToAdd];
        m_pNaviLinks[areaId] = new CCarPathLinkAddress[numAddresses];
        m_pLinkLengths[areaId] = new uint8[numToAdd];
        m_pPathIntersections[areaId] = new CPathIntersectionInfo[numToAdd];
        RwStreamRead(stream, m_pNodeLinks[areaId], sizeof(CNodeAddress) * numToAdd);
        RwStreamRead(stream, m_pNaviLinks[areaId], sizeof(CCarPathLinkAddress) * numAddresses);
        RwStreamRead(stream, m_pLinkLengths[areaId], sizeof(uint8) * numToAdd);
        RwStreamRead(stream, m_pPathIntersections[areaId], sizeof(CPathIntersectionInfo) * numToAdd);
    } else {
        m_pNodeLinks[areaId] = nullptr;
        m_pNaviLinks[areaId] = nullptr;
        m_pLinkLengths[areaId] = nullptr;
        m_pPathIntersections[areaId] = nullptr;
    }

    for (auto i = 0u; i < numNodes; ++i) {
        auto& node = m_pPathNodes[areaId][i];
        node.m_isSwitchedOffOriginal = node.m_isSwitchedOff;
    }

    for (auto i = 0u; i < m_nNumNodeSwitches; ++i) {
        auto& area = m_aNodeSwitches[i];
        SwitchRoadsOffInAreaForOneRegion(area.xMin, area.xMax, area.yMin, area.yMax, area.zMin, area.zMax, area.isOff, area.isCars, areaId, false);
    }
    for (auto i = 0u; i < NUM_DYNAMIC_LINKS_PER_AREA; ++i) {
        rng::fill(m_aDynamicLinksBaseIds[i], -1);
        rng::fill(m_aDynamicLinksIds[i], -1);
    }
}

// 0x44D0F0
void CPathFind::UnLoadPathFindData(int32 index) {
    delete[] m_pPathNodes[index];
    delete[] m_pNaviNodes[index];
    delete[] m_pNodeLinks[index];
    delete[] m_pNaviLinks[index];
    delete[] m_pLinkLengths[index];
    delete[] m_pPathIntersections[index];

    m_pPathNodes[index] = nullptr;
    m_pNaviNodes[index] = nullptr;
    m_pNodeLinks[index] = nullptr;
    m_pNaviLinks[index] = nullptr;
    m_pLinkLengths[index] = nullptr;
    m_pPathIntersections[index] = nullptr;
}

// 0x44DE00
void CPathFind::LoadSceneForPathNodes(CVector point) {
    rng::fill(ToBeStreamed, false);
    MarkRegionsForCoors(point, 350.f);
    // 0x44DE39: ToBeStreamed is laid out [xRegion * 8 + yRegion] (see MarkRegionsForCoors), the area (= node file / model) number is yRegion * 8 + xRegion
    for (size_t x = 0; x < NUM_PATH_MAP_AREA_X; x++) {
        for (size_t y = 0; y < NUM_PATH_MAP_AREA_Y; y++) {
            if (ToBeStreamed[x * NUM_PATH_MAP_AREA_Y + y]) {
                CStreaming::RequestModel(DATToModelId((int32)GetAreaIdFromXY(x, y)), STREAMING_DEFAULT);
            }
        }
    }
}

// 0x450DE0
bool CPathFind::IsWaterNodeNearby(CVector position, float radius) {
    // NOTE: The Z coordinate is not used. x87: `dx` is stored as float, the rest stays at extended precision
    for (auto areaId = 0u; areaId < NUM_PATH_MAP_AREAS; areaId++) {
        auto* const nodes = m_pPathNodes[areaId];
        if (!nodes) {
            continue;
        }
        for (auto i = 0; i < (int32)m_anNumVehicleNodes[areaId]; i++) {
            const auto& node = nodes[i];
            if (!node.m_bWaterNode) {
                continue;
            }
            const auto   dx   = (float)((x87d)position.x - (float)node.m_vPos.x);
            const x87d dy   = (x87d)position.y - (float)node.m_vPos.y;
            const x87d dist = std::sqrt(dy * dy + (x87d)dx * dx);
            if (dist < radius) {
                return true;
            }
        }
    }
    return false;
}

// Body of 0x44F190. The original returns the `fsqrt` result unrounded in st0 and `FindNodeClosestInRegion` keeps using it
// in extended precision, hence the double result (the public function rounds to float).
static double CalcDistToAnyConnectingLinksUnrounded(const CPathFind& paths, const CPathNode* node, const CVector& pos) {
    float minDistSq = 999999.875f; // 0x497423FE

    const CVector nodePos = node->GetPosition();
    for (int32 i = 0; i < (int32)node->m_nNumLinks; i++) {
        const CNodeAddress link = paths.m_pNodeLinks[node->m_wAreaId][node->m_wBaseLinkId + i];
        if (!paths.m_pPathNodes[link.m_wAreaId]) { // Linked area is not loaded
            continue;
        }
        const CPathNode& linked = paths.m_pPathNodes[link.m_wAreaId][link.m_wNodeId];

        const float distSq = CCollision::DistToLineSqr(nodePos, linked.GetPosition(), pos); // 0x412850
        if (!(minDistSq < distSq)) { // `fcomp` + `jnp`: update unless minDistSq < distSq (also for NaN)
            minDistSq = distSq;
        }
    }
    return std::sqrt((x87d)minDistSq);
}

// 0x44F190
float CPathFind::CalcDistToAnyConnectingLinks(CPathNode* node, CVector pos) {
    return (float)CalcDistToAnyConnectingLinksUnrounded(*this, node, pos);
}

// 0x44F2C0
void CPathFind::FindNodeClosestInRegion(CNodeAddress* outAddress, uint16 areaId, CVector pos, uint8 nodeType, float* outDist, bool bLowTraffic, bool bUnkn, bool bBoats, bool bUnused) {
    if (!m_pPathNodes[areaId]) {
        return;
    }

    uint32 first, last;
    switch (nodeType) {
    case PATH_TYPE_VEH: // Vehicle nodes are at the start of the array
        first = 0;
        last  = m_anNumVehicleNodes[areaId];
        break;
    case PATH_TYPE_PED:     // Ped nodes follow the vehicle nodes
        first = m_anNumVehicleNodes[areaId];
        last  = m_anNumNodes[areaId];
        break;
    default:                // Nothing is searched (the original leaves `first == last == nodeType`)
        return;
    }

    for (uint32 i = first; (int32)i < (int32)last; i++) { // The original compares the indices as signed
        CPathNode* const node = &m_pPathNodes[areaId][i];

        if (bLowTraffic && node->m_isSwitchedOff) { // [node + 0x18] & 0x20
            continue;
        }
        if (bUnkn && node->unk1) { // [node + 0x19] & 2
            continue;
        }
        if ((bool)node->m_bWaterNode != bBoats) { // [node + 0x18] >> 7
            continue;
        }

        // x87: the X is stored as float, Y and Z are kept in extended precision (all are exactly representable in double)
        const float  nodeX = (float)node->m_vPos.x;
        const x87d nodeY = (x87d)(float)node->m_vPos.y;
        const x87d nodeZ = (x87d)(float)node->m_vPos.z;

        const x87d dz  = std::abs(nodeZ - (x87d)pos.z) * (x87d)3.f; // 0x858B3C
        const x87d dy  = std::abs(nodeY - (x87d)pos.y);
        const x87d dx  = std::abs((x87d)nodeX - (x87d)pos.x);
        const x87d d   = ((dy + dz) + dx) * (x87d)0.3f; // 0x858C24
        if (!(d < (double)*outDist)) { // NaN => skip
            continue;
        }
        const float dF = (float)d;

        // 0x44F190 (returns the unrounded `fsqrt` result in st0)
        const x87d total = X87R(CalcDistToAnyConnectingLinksUnrounded(*this, node, pos) * (double)0.2f) + (x87d)dF; // 0x858CC4
        if (total < (double)*outDist) {
            *outDist = (float)total;
            outAddress->m_wAreaId = areaId;
            outAddress->m_wNodeId = (uint16)i;
        }
    }
}

// 0x44F460
CNodeAddress CPathFind::FindNodeClosestToCoors(
    CVector pos,
    ePathType nodeType,
    float maxDistance,
    uint16 unk2,
    int32 unk3,
    uint16 unk4,
    uint16 bBoatsOnly,
    int32 unk6
) {
    float        dist = maxDistance; // Also used as the "best distance so far" by `FindNodeClosestInRegion`
    CNodeAddress closest{};          // NOTE: Only the area ID is initialized in the original (the node ID is garbage)

    // NOTE: `unk3` is never passed on.
    const auto SearchRegion = [&](size_t areaId, int32 lastArg) {
        FindNodeClosestInRegion(&closest, (uint16)areaId, pos, (uint8)nodeType, &dist, unk2, unk4, bBoatsOnly, lastArg);
    };

    // _ftol(), then clamped to [0, 7]
    const auto GridCoordOf = [](float p) {
        return std::clamp(notsa::detail::Ftol(((x87d)p - (x87d)-3000.f) * (x87d)0.0013333333f), 0, 7); // 0x859A90, 0x859A8C
    };
    const int32 xr = GridCoordOf(pos.x);
    const int32 yr = GridCoordOf(pos.y);

    // Distance to the nearest border of the grid cell (x87: borders are calculated in extended precision, `t` is stored as float)
    const auto Border = [](int32 cell) { return (x87d)cell * (x87d)750.0 - (x87d)3000.0; };
    float t;
    {
        const x87d a = (x87d)pos.x - Border(xr);
        const x87d b = Border(xr + 1) - (x87d)pos.x;
        t = (float)a;
        if (!((double)t < b)) {
            t = (float)b;
        }
        const x87d c = (x87d)pos.y - Border(yr);
        if (!((double)t < c)) {
            t = (float)c;
        }
        const x87d d = Border(yr + 1) - (x87d)pos.y;
        if (!((double)t < d)) {
            t = (float)d;
        }
    }

    SearchRegion(xr + yr * 8, unk6);

    // Search in rings around the origin cell, until the best distance is closer than the ring's distance
    if (t < dist) {
        for (int32 ring = 1; ring < 5; ring++) {
            const int32 xl = xr - ring, xh = xr + ring;
            const int32 yl = yr - ring, yh = yr + ring;

            if (xl >= 0 && xl < 8) { // Left column
                for (int32 y = yl; y <= yh; y++) {
                    if (y >= 0 && y < 8) {
                        SearchRegion(xl + y * 8, unk6);
                    }
                }
            }
            if (xh >= 0 && xh < 8) { // Right column
                for (int32 y = yl; y <= yh; y++) {
                    if (y >= 0 && y < 8) {
                        SearchRegion(xh + y * 8, unk6);
                    }
                }
            }
            if (yl >= 0 && yl < 8) { // Bottom row (without the corners)
                for (int32 x = xl + 1; x < xh; x++) {
                    if (x >= 0 && x < 8) {
                        SearchRegion(x + yl * 8, unk6);
                    }
                }
            }
            if (yh >= 0 && yh < 8) { // Top row (without the corners)
                for (int32 x = xl + 1; x < xh; x++) {
                    if (x >= 0 && x < 8) {
                        SearchRegion(x + yh * 8, unk6);
                    }
                }
            }

            t = (float)((x87d)t + (x87d)750.0); // 0x859A98
            if (dist < t) {
                break;
            }
        }
    }

    if ((uint8)unk6 == 0) { // Interiors
        for (auto areaId = NUM_PATH_MAP_AREAS; areaId < NUM_PATH_MAP_AREAS + NUM_PATH_INTERIOR_AREAS; areaId++) {
            SearchRegion(areaId, 0);
        }
    }
    return closest;
}

// 0x450A60
void CPathFind::UpdateStreaming(bool bForceStreaming) {
    ZoneScoped;

    // The time thingy I think is some kind of `% 512`, not sure yet, will have to figure it out.
    if (!s_bLoadPathsNeeded && !bForceStreaming && (CTimer::m_snTimeInMilliseconds ^ CTimer::m_snPreviousTimeInMilliseconds) < 512) {
        return;
    }

    rng::fill(ToBeStreamed, false);
    std::array<bool, NUM_PATH_MAP_AREAS> ToBeStreamedForScript{};

    // Mark areas around the player
    if (FindPlayerPed()) {
        MarkRegionsForCoors(FindPlayerCoors(), 350.f);
    }

    // Mark areas requested by `SetPathsNeededAtPosition`
    if (s_bLoadPathsNeeded) {
        MarkRegionsForCoors(s_pathsNeededPosn, 300.f);
        s_bLoadPathsNeeded = false;
    }

    // Mark paths around some specific mission vehicles
    for (const auto& veh : NOTSA_EXE_OR(GetVehiclePool()->GetAllValidReverse(), GetVehiclePool()->GetAllValid())) {
        if (!veh.IsMissionVehicle()) {
            continue;
        }

        switch (veh.m_nVehicleSubType) {
        case VEHICLE_TYPE_HELI:
        case VEHICLE_TYPE_PLANE:
        case VEHICLE_TYPE_BOAT:
        case VEHICLE_TYPE_TRAIN:
        case VEHICLE_TYPE_FPLANE:
            break;
        default:
            MarkRegionsForCoors(veh.GetPosition(), 300.f);
        }
    }

    // Mark areas inside load request rect
    if (m_loadAreaRequestPending) {
        IterAreasTouchingRect(
            { m_loadAreaRequestMinX, m_loadAreaRequestMinY, m_loadAreaRequestMaxX, m_loadAreaRequestMaxY },
            [&, this](auto areaId) {
                // 0x450C84: both flag arrays are laid out [xRegion * 8 + yRegion], the area number is yRegion * 8 + xRegion
                const auto flagId = (areaId % NUM_PATH_MAP_AREA_X) * NUM_PATH_MAP_AREA_Y + areaId / NUM_PATH_MAP_AREA_X;
                ToBeStreamed[flagId] = ToBeStreamedForScript[flagId] = true;
                return true;
            }
        );
    }

    // Load/unload areas as per `ToBeStreamed` (0x450CF0: x outer, y inner; flag [x * 8 + y], area / model yRegion * 8 + xRegion)
    for (size_t x = 0; x < NUM_PATH_MAP_AREA_X; x++) {
        for (size_t y = 0; y < NUM_PATH_MAP_AREA_Y; y++) {
            const auto areaId = GetAreaIdFromXY(x, y);
            const auto flagId = x * NUM_PATH_MAP_AREA_Y + y;
            if (ToBeStreamed[flagId]) {
                if (!IsAreaLoaded(areaId)) {
                    CStreaming::RequestModel(
                        DATToModelId((int32)areaId),
                        ToBeStreamedForScript[flagId]
                            ? STREAMING_MISSION_REQUIRED
                            : STREAMING_KEEP_IN_MEMORY
                    );
                    NOTSA_LOG_DEBUG("Requested area: {}", (int)areaId);
                }
            } else if (IsAreaLoaded(areaId)) {
                CStreaming::RemoveModel(DATToModelId((int32)areaId));
                NOTSA_LOG_DEBUG("Removed area: {}", (int)areaId);
            }
        }
    }
}

// 0x44DE80
void CPathFind::StartNewInterior(int32 interiorNum) {
    InteriorIDBeingBuilt = interiorNum;
    bInteriorBeingBuilt = true;
    NumNodesGiven = 0;
    NumLinksToExteriorNodes = 0;

    // BUG: Possible endless loop if 8 interiors are loaded i think
    NewInteriorSlot = 0;
    while (m_interiorIDs[NewInteriorSlot] != (uint32)-1) {
        NewInteriorSlot++;
        assert(NewInteriorSlot < 8);
    }
}

// 0x450E90
CNodeAddress CPathFind::AddNodeToNewInterior(
    float x,
    float y,
    float z,
    bool bDontWander,
    int8 con0,
    int8 con1,
    int8 con2,
    int8 con3,
    int8 con4,
    int8 con5
) {
    const auto idx = NumNodesGiven++;
    XCoorGiven[idx] = x;
    YCoorGiven[idx] = y;
    ZCoorGiven[idx] = z;
    DontWanderGiven[idx] = bDontWander;
    rng::copy(std::array{ con0, con1, con2, con3, con4, con5 }, ConnectsToGiven[idx].begin());
    return { (uint16)(NUM_PATH_MAP_AREAS + NewInteriorSlot), (uint16)idx };
}

// 0x44DF60 - Removes all the links of `nodeIdx` (and all links pointing to it) from the interior being built
void CPathFind::RemoveLinksToNewInteriorNode(int32 nodeIdx) {
    for (int32 i = 0; i < (int32)NumNodesGiven; i++) {
        for (int32 j = 0; j < 6; j++) {
            if (i == nodeIdx || (int32)ConnectsToGiven[i][j] == nodeIdx) {
                ConnectsToGiven[i][j] = -1;
            }
        }
    }
}

namespace {
//! 0x450FB0 - Appends a link from the node (`areaA`, `nodeA`) to (`areaB`, `nodeB`) to the interior slot `slot` (area `0x40 + slot`).
//! Not part of any class in the exe symbols (cdecl, implicitly uses `ThePaths`)
void AddNewInteriorNodeLink(int32 areaA, int32 nodeA, int32 areaB, int32 nodeB, int32 slot, int32& linkIdx) {
    auto& paths = ThePaths;

    paths.m_pNodeLinks[NUM_PATH_MAP_AREAS + slot][linkIdx] = CNodeAddress{ (uint16)areaB, (uint16)nodeB };

    auto* const src = &paths.m_pPathNodes[areaA][(int8)nodeA];
    auto* const tgt = &paths.m_pPathNodes[areaB][nodeB];

    // The original works with the compressed positions kept at extended precision (the compressed values are exact in float/double)
    const auto Dist3D = [](const CPathNode& a, const CPathNode& b) {
        const x87d dx = (x87d)(float)a.m_vPos.x - (x87d)(float)b.m_vPos.x;
        const x87d dy = (x87d)(float)a.m_vPos.y - (x87d)(float)b.m_vPos.y;
        const x87d dz = (x87d)(float)a.m_vPos.z - (x87d)(float)b.m_vPos.z;
        return std::sqrt(dz * dz + dy * dy + dx * dx);
    };

    // The original evaluates the distance several times (inlined `min(dist, 255)` / `max(1, ...)` idioms):
    // 1. `d` = distance using the compressed positions; if `d > 255` -> 255
    // 2. otherwise if `(uint8)ftol(d) < 1` (d < 1) -> 1
    // 3. otherwise the truncated distance using the uncompressed positions (0x420A10)
    const auto d = Dist3D(*src, *tgt);
    uint8 length;
    if (d > 255.0) {
        length = 255;
    } else if ((uint8)notsa::detail::Ftol(d) < 1) {
        length = 1;
    } else {
        const CVector srcPos = src->GetPosition(), tgtPos = tgt->GetPosition(); // 0x420A10
        const x87d  dx = (x87d)srcPos.x - (x87d)tgtPos.x;
        const x87d  dy = (x87d)srcPos.y - (x87d)tgtPos.y;
        const x87d  dz = (x87d)srcPos.z - (x87d)tgtPos.z;
        length = (uint8)notsa::detail::Ftol(std::sqrt(dz * dz + dy * dy + dx * dx));
    }
    paths.m_pLinkLengths[NUM_PATH_MAP_AREAS + slot][linkIdx]    = length;
    paths.m_pPathIntersections[NUM_PATH_MAP_AREAS + slot][linkIdx] = {};
    paths.m_pPathNodes[NUM_PATH_MAP_AREAS + slot][(int8)nodeA].m_nNumLinks++;
    linkIdx++;
}
}; // namespace

// 0x452270
void CPathFind::CompleteNewInterior(CNodeAddress* outAddress) {
    if (outAddress) {
        outAddress->m_wAreaId = (uint16)-1;
    }

    if (NumNodesGiven != 0) {
        const auto slot   = NewInteriorSlot;
        const auto areaId = NUM_PATH_MAP_AREAS + slot;

        // Flood fill id of the new nodes: Same as the exterior node the interior is linked to, or `slot + 100`
        auto floodFill = (uint8)(slot + 100);
        if (NumLinksToExteriorNodes > 0) {
            const auto ext = aExteriorNodeLinkedTo[0];
            floodFill      = m_pPathNodes[ext.m_wAreaId][ext.m_wNodeId].m_nFloodFill;
        }

        m_interiorIDs[slot] = InteriorIDBeingBuilt;

        m_pPathNodes[areaId] = (CPathNode*)CMemoryMgr::Malloc(NumNodesGiven * sizeof(CPathNode));
        for (int32 i = 0; i < (int32)NumNodesGiven; i++) {
            auto& node = m_pPathNodes[areaId][i];

            node.m_vPos.x = decltype(node.m_vPos.x){ (int16)notsa::detail::Ftol(XCoorGiven[i] * 8.0f) }; // `_ftol`, then the low 16 bits are stored
            node.m_vPos.y = decltype(node.m_vPos.y){ (int16)notsa::detail::Ftol(YCoorGiven[i] * 8.0f) };
            node.m_vPos.z = decltype(node.m_vPos.z){ (int16)notsa::detail::Ftol(ZCoorGiven[i] * 8.0f) };

            node.m_wNodeId                = (uint16)i;
            node.m_wAreaId                = (uint16)(slot + 0x40);
            node.m_nPathWidth             = 0;
            node.m_nFloodFill             = floodFill;
            node.m_onDeadEnd              = false;
            node.m_isSwitchedOff          = true;
            node.m_isSwitchedOffOriginal  = true;
            node.m_bRoadBlocks            = false;
            node.m_bWaterNode             = false;
            node.unk1                     = false;
            node.m_bDontWander            = DontWanderGiven[i];
            node.unk2                     = true;
            node.m_bNotHighway            = false;
            node.m_bHighway               = false;
            node.m_nSpawnProbability      = 0xF;
            node.m_nBehaviourType         = 0;
            node.m_totalDistFromOrigin    = 0x7FFE;
        }

        // Make all links bidirectional
        for (int32 i = 0; i < (int32)NumNodesGiven; i++) {
            for (int32 j = 0; j < 6; j++) {
                if (ConnectsToGiven[i][j] < 0) {
                    continue;
                }
                auto& other = ConnectsToGiven[ConnectsToGiven[i][j]];
                if (rng::any_of(other, [&](int8 c) { return c == (int8)i; })) { // Already linked back
                    continue;
                }
                for (auto& c : other) {
                    if (c < 0) {
                        c = (int8)i;
                        break;
                    }
                }
            }
        }

        // Count links
        int32 numLinks = 0;
        for (int32 i = 0; i < (int32)NumNodesGiven; i++) {
            for (int32 j = 0; j < 6; j++) {
                if (ConnectsToGiven[i][j] >= 0) {
                    numLinks++;
                }
            }
        }

        m_pNodeLinks[areaId]         = (CNodeAddress*)CMemoryMgr::Malloc((numLinks + 0xC0) * sizeof(CNodeAddress));
        m_pLinkLengths[areaId]       = (uint8*)CMemoryMgr::Malloc(numLinks + 0xC0);
        m_pPathIntersections[areaId] = (CPathIntersectionInfo*)CMemoryMgr::Malloc(numLinks + 0xC0);

        int32 linkIdx = 0;
        for (int32 i = 0; i < (int32)NumNodesGiven; i++) {
            auto& node = m_pPathNodes[areaId][i];
            node.m_wBaseLinkId = (int16)linkIdx;
            node.m_nNumLinks   = 0;
            for (int32 j = 0; j < 6; j++) {
                if (ConnectsToGiven[i][j] >= 0) {
                    AddNewInteriorNodeLink(areaId, i, areaId, ConnectsToGiven[i][j], slot, linkIdx); // 0x450FB0
                }
            }
        }

        // Padding for the dynamic links
        for (int32 i = numLinks; i < numLinks + 0xC0; i++) {
            m_pNodeLinks[areaId][i].m_wAreaId = (uint16)-1; // Written as 16 bits at offset 0, the node id is left uninitialized
        }

        m_anNumNodes[areaId]        = NumNodesGiven;
        m_anNumVehicleNodes[areaId] = 0;
        m_anNumPedNodes[areaId]     = NumNodesGiven;
        m_anNumCarPathLinks[areaId] = 0;
        m_anNumAddresses[areaId]    = numLinks;

        for (int32 i = 0; i < NumLinksToExteriorNodes; i++) {
            const CNodeAddress interior{ (uint16)areaId, (uint16)aInteriorNodeLinkedToExterior[i] };
            const auto         exterior = aExteriorNodeLinkedTo[i];
            AddDynamicLinkBetween2Nodes_For1Node(interior, exterior);
            AddDynamicLinkBetween2Nodes_For1Node(exterior, interior);
        }
    }
    bInteriorBeingBuilt = false;
}

// 0x451300 unused
CNodeAddress CPathFind::ReturnInteriorNodeIndex(uint32 intId, int16 nodeId) {
    // exe 0x451300 (ret 0xC = hidden return pointer + 2 args): the exe has NO third argument; the first arg is the interior id
    // compared against m_interiorIDs, the second arg's low word is the node id (the port took a leading unused `unkn`).
    for (auto i = 0; i < NUM_PATH_INTERIOR_AREAS; ++i) {
        if (m_interiorIDs[i] == intId) {
            return CNodeAddress(NUM_PATH_MAP_AREAS + i, nodeId);
        }
    }
    // 0x451321: only the low word of the temporary (0xFFFF) is written, the high word is the high word of the `intId` argument
    return CNodeAddress{ (uint16)0xFFFF, (uint16)(intId >> 16) };
}

// 0x451350
CCarPathLinkAddress CPathFind::FindLinkBetweenNodes(CNodeAddress nodeAddrA, CNodeAddress nodeAddrB) {
    if (AreNodeAreasLoaded({ nodeAddrA, nodeAddrB })) {
        const auto nodeA = GetPathNode(nodeAddrA);
        for (auto i = 0u; i < nodeA->m_nNumLinks; i++) {
            const auto linkIdx = nodeA->m_wBaseLinkId + i;
            if (m_pNodeLinks[nodeA->m_wAreaId][linkIdx] == nodeAddrB) {
                return m_pNaviLinks[nodeA->m_wAreaId][linkIdx];
            }
        }
    }
    return {};
}

// 0x44EFC0
float CPathFind::CalcRoadDensity(float x, float y) {
    // NOTE: The original keeps everything at extended precision (x87), hence the `double`s.
    x87d density = (x87d)0.0;
    for (auto areaId = 0u; areaId < NUM_PATH_MAP_AREAS; areaId++) {
        auto* const nodes = m_pPathNodes[areaId];
        if (!nodes) {
            continue;
        }
        for (auto i = 0u; i < m_anNumVehicleNodes[areaId]; i++) {
            const auto& node = nodes[i];

            const float nodeX = node.m_vPos.x;
            if (!(std::abs((x87d)nodeX - (x87d)x) < (double)80.f)) {
                continue;
            }
            const float nodeY = node.m_vPos.y;
            if (!(std::abs((x87d)nodeY - (x87d)y) < (double)80.f)) {
                continue;
            }

            for (auto l = 0u; l < node.m_nNumLinks; l++) {
                const auto linkIdx = node.m_wBaseLinkId + l;

                const auto linked = m_pNodeLinks[areaId][linkIdx];
                if (!m_pPathNodes[linked.m_wAreaId]) {
                    continue;
                }
                const auto& linkedNode = m_pPathNodes[linked.m_wAreaId][linked.m_wNodeId];

                const x87d dx  = (x87d)nodeX - (x87d)(float)linkedNode.m_vPos.x;
                const x87d dy  = (x87d)nodeY - (x87d)(float)linkedNode.m_vPos.y;
                const x87d len = std::sqrt(dy * dy + dx * dx);

                const auto navi = m_pNaviLinks[areaId][linkIdx];
                if (!m_pPathNodes[navi.m_wAreaId]) {
                    continue;
                }
                const auto& link = m_pNaviNodes[navi.m_wAreaId][navi.m_wCarPathLinkId];
                density += (x87d)link.m_numOppositeDirLanes * len;
                density += (x87d)link.m_numSameDirLanes * len;
            }
        }
    }
    return (float)(density * (x87d)0.0004f);
}

// 0x44DA30
void CPathFind::FindPedCreationPosBetweenNodes(CNodeAddress addr1, CNodeAddress addr2, int32 randomSeed, float* outX, float* outY) {
    if (addr1.m_wAreaId == (uint16)-1 || !m_pPathNodes[addr1.m_wAreaId]) {
        return;
    }
    if (addr2.m_wAreaId == (uint16)-1 || !m_pPathNodes[addr2.m_wAreaId]) {
        return;
    }
    const auto& node1 = m_pPathNodes[addr1.m_wAreaId][addr1.m_wNodeId];
    const auto& node2 = m_pPathNodes[addr2.m_wAreaId][addr2.m_wNodeId];

    const auto seed  = (int16)randomSeed;
    const auto width = (int32)std::min(node1.m_nPathWidth, node2.m_nPathWidth);

    *outX = (float)((x87d)(((seed & 0xF) - 7) * width) * (x87d)0.00775f + (x87d)*outX);
    *outY = (float)((x87d)((((int32)seed >> 4 & 0xF) - 7) * width) * (x87d)0.00775f + (x87d)*outY);
}

// 0x4513F0
CVector CPathFind::FindParkingNodeInArea(float minX, float maxX, float minY, float maxY, float minZ, float maxZ) {
    NOTSA_GLOBAL_LOCAL(s_ParkingNodeIdx, 0x977B9C, (int32), {}); // Round-robin index of the parking node to return

    int32   numFound = 0;
    bool    haveFirst{}, haveSelected{};
    CVector first{}, selected{}; // Both are uninitialized in the original, but only used if their respective flag is set

    for (auto areaId = 0u; areaId < NUM_PATH_MAP_AREAS; areaId++) {
        auto* const nodes = m_pPathNodes[areaId];
        if (!nodes) {
            continue;
        }
        for (auto i = 0u; i < m_anNumVehicleNodes[areaId]; i++) {
            auto& node = nodes[i];

            // x87: `int16 * 0.125f`, compared against the (float) bounds. Strict comparisons, NaN fails
            const x87d x = (x87d)(float)node.m_vPos.x;
            const x87d y = (x87d)(float)node.m_vPos.y;
            const x87d z = (x87d)(float)node.m_vPos.z;
            if (   !(minX < x && x < maxX)
                || !(minY < y && y < maxY)
                || !(minZ < z && z < maxZ)
                || node.m_nBehaviourType != 2 // Parking node
            ) {
                continue;
            }

            if (numFound == 0) {
                first     = node.GetPosition();
                haveFirst = true;
            }
            if (numFound == s_ParkingNodeIdx) {
                selected     = node.GetPosition();
                haveSelected = true;
            }
            numFound++;
        }
    }

    s_ParkingNodeIdx++;
    if (s_ParkingNodeIdx >= numFound) {
        s_ParkingNodeIdx = 0;
    }

    if (!haveFirst) {
        return CVector{ 0.f, 0.f, 0.f };
    }
    if (haveSelected) {
        return selected;
    }
    // When the round-robin index didn't match any node, the first one is returned (0x4515AF; the `pop edi` between the loads shifts the 3rd slot to `first.z`)
    return first;
}

// 0x450F30
CNodeAddress CPathFind::FindNearestExteriorNodeToInteriorNode(int32 interiorId) {
    return FindNodeClosestToCoors(
        { XCoorGiven[interiorId], YCoorGiven[interiorId], ZCoorGiven[interiorId] },
        ePathType::PATH_TYPE_PED,
        3.f,
        0,
        0,
        0,
        0,
        true
    );
}

// 0x44E000
void CPathFind::AddDynamicLinkBetween2Nodes_For1Node(CNodeAddress first, CNodeAddress second) {
    assert(IsAreaNodesAvailable(first));

    auto& firstPathInfo = m_pPathNodes[first.m_wAreaId][first.m_wNodeId];
    auto numAddresses = m_anNumAddresses[first.m_wAreaId];

    uint32 firstLinkId;
    if ((int32)(int16)firstPathInfo.m_wBaseLinkId >= (int32)numAddresses) // 0x44E02B: signed compare
        firstLinkId = firstPathInfo.m_wBaseLinkId;
    else {
        auto* nodeLink = &m_pNodeLinks[first.m_wAreaId][numAddresses];
        auto linkCounter = 0u;
        while (nodeLink->m_wAreaId != 0xFFFF) { // 0x44E043: the search STOPS at the first free block (area 0xFFFF), the port stopped at the first valid link
            nodeLink += 12; // No clue why we jump 12 objects each time (Search: MAGIC_NUM_12)
            ++linkCounter;
        }

        firstLinkId = numAddresses + 12 * linkCounter;
        for (auto i = 0u; i < firstPathInfo.m_nNumLinks; ++i) {
            m_pNodeLinks[first.m_wAreaId][firstLinkId + i] = m_pNodeLinks[first.m_wAreaId][firstPathInfo.m_wBaseLinkId + i];
            m_pLinkLengths[first.m_wAreaId][firstLinkId + i] = m_pLinkLengths[first.m_wAreaId][firstPathInfo.m_wBaseLinkId + i];
            m_pPathIntersections[first.m_wAreaId][firstLinkId + i] = m_pPathIntersections[first.m_wAreaId][firstPathInfo.m_wBaseLinkId + i];
        }

        if (first.m_wAreaId < NUM_PATH_MAP_AREAS) {
            auto& linkInfo = m_aDynamicLinksBaseIds[first.m_wAreaId];
            for (auto i = 0u; i < NUM_DYNAMIC_LINKS_PER_AREA; ++i) {
                if (linkInfo[i] < 0) { // 0x44E104: signed < 0
                    m_aDynamicLinksBaseIds[first.m_wAreaId][i] = firstPathInfo.m_wBaseLinkId;
                    m_aDynamicLinksIds[first.m_wAreaId][i] = firstLinkId;
                    break;
                }
            }
        }
    }

    m_pNodeLinks[first.m_wAreaId][firstLinkId + firstPathInfo.m_nNumLinks] = second;
    m_pLinkLengths[first.m_wAreaId][firstLinkId + firstPathInfo.m_nNumLinks] = 5;
    m_pPathIntersections[first.m_wAreaId][firstLinkId + firstPathInfo.m_nNumLinks].Clear();
    firstPathInfo.m_nNumLinks++;
    firstPathInfo.m_wBaseLinkId = firstLinkId;
}

// 0x44D230
bool CPathFind::These2NodesAreAdjacent(CNodeAddress nodeAddress1, CNodeAddress nodeAddress2) {
    const auto node1 = GetPathNode(nodeAddress1);
    for (auto i = 0u; i < node1->m_nNumLinks; i++) {
        if (m_pNodeLinks[node1->m_wAreaId][node1->m_wBaseLinkId + i] == nodeAddress2) {
            return true;
        }
    }
    return false;
}

// 0x44E4F0
// Removes the first node of the route if the position is already past it (that is, between the first 2 nodes)
void CPathFind::RemoveBadStartNode(CVector pos, CNodeAddress* address, int16* numPathFindNodes) {
    if (*numPathFindNodes < 2) {
        return;
    }
    if (!m_pPathNodes[address[0].m_wAreaId] || !m_pPathNodes[address[1].m_wAreaId]) {
        return;
    }
    const auto posA = m_pPathNodes[address[0].m_wAreaId][address[0].m_wNodeId].GetPosition();
    const auto posB = m_pPathNodes[address[1].m_wAreaId][address[1].m_wNodeId].GetPosition();

    // x87: The 1st factor is rounded to float, the rest is kept in extended precision
    const auto   tB  = (float)((x87d)posB.y - pos.y);
    const x87d dot = ((x87d)posA.y - pos.y) * tB + ((x87d)posB.x - pos.x) * ((x87d)posA.x - pos.x);
    if (dot < 0.0) { // (x87: NaN doesn't remove the node)
        (*numPathFindNodes)--;
        for (int16 i = 0; i < *numPathFindNodes; i++) {
            address[i] = address[i + 1];
        }
    }
}

// 0x44FA30
// Finds (up to) `count` nodes closest to `pos` (the closest first), they are marked while searching so that every node is only found once.
// `outAddresses` is left untouched from the first node that isn't found. The 4 bools are passed to `FindNodeClosestToCoors` (as `unk2`, `unk3`, `bBoatsOnly` and `unk6`)
void CPathFind::RecordNodesClosestToCoors(CVector pos, uint8 nodeType, int count, CNodeAddress* outAddresses, float maxDist, bool unk2, bool unk3, bool bBoatsOnly, bool unk6) {
    // Clear the marker of all nodes of the type. (The marker is `unk1`, bit 1 of the 2nd flags byte, it is not used by the path data files)
    for (auto area = 0u; area < NUM_TOTAL_PATH_NODE_AREAS; area++) {
        CPathNode* const nodes = m_pPathNodes[area];
        if (!nodes) {
            continue;
        }
        int32 first, last;
        switch (nodeType) {
        case PATH_TYPE_VEH:
            first = 0;
            last  = (int32)m_anNumVehicleNodes[area];
            break;
        case PATH_TYPE_PED:
            first = (int32)m_anNumVehicleNodes[area];
            last  = (int32)m_anNumNodes[area];
            break;
        default: // The original ends up with an empty range
            continue;
        }
        for (auto i = first; i < last; i++) {
            nodes[i].unk1 = false;
        }
    }

    for (; count > 0; count--) {
        const auto closest = FindNodeClosestToCoors(pos, (ePathType)nodeType, maxDist, unk2, unk3, 1, bBoatsOnly, unk6); // 0x44F460
        if (closest.m_wAreaId == 0xFFFF) {
            break;
        }
        m_pPathNodes[closest.m_wAreaId][closest.m_wNodeId].unk1 = true;
        *outAddresses++ = closest;
    }
}

// 0x452090
// Finds 2 nodes near `pos` that are not adjacent to each other (`outAddress2` is left untouched if there's no such node)
void CPathFind::Find2NodesForCarCreation(CVector pos, CNodeAddress* outAddress1, CNodeAddress* outAddress2, bool bLowTraffic) {
    constexpr auto MAX_DIST = std::bit_cast<float>(0x497423FEu); // ~999999.9

    CNodeAddress nodes[4]; // (the original only sets the area of these)
    RecordNodesClosestToCoors(pos, PATH_TYPE_VEH, 4, nodes, MAX_DIST, bLowTraffic, false, false, true); // 0x44FA30

    if (nodes[0].m_wAreaId == 0xFFFF) {
        outAddress1->m_wAreaId = 0xFFFF; // (the node isn't touched)
        outAddress2->m_wAreaId = 0xFFFF;
        return;
    }
    *outAddress1 = nodes[0];
    for (auto i = 1; i < 4; i++) {
        if (nodes[i].m_wAreaId == 0xFFFF) {
            continue;
        }
        if (!These2NodesAreAdjacent(nodes[0], nodes[i])) { // 0x44D230
            *outAddress2 = nodes[i];
            return;
        }
    }
}

// 0x44FCE0
CNodeAddress CPathFind::FindNodeClosestToCoorsFavourDirection(CVector pos, ePathType nodeType, CVector2D dir) {
    // NOTE: The original keeps the normalized X of `dir` and the unrounded `dy`, `dot` etc. at extended precision (x87), hence the `double`s.
    x87d dirX;
    {
        const x87d len = std::sqrt((x87d)dir.x * dir.x + (x87d)dir.y * dir.y);
        if (len == 0.0) { // (NaN is normalized, too)
            dirX = (x87d)1.0; // The Y is left as is
        } else {
            const auto recip = (float)((x87d)1.0 / len); // Stored as float
            dirX  = (x87d)recip * dir.x; // Not rounded
            dir.y = (float)((x87d)recip * dir.y);
        }
    }

    CNodeAddress closest{ 0xFFFF, 0 }; // NOTE: The node ID is uninitialized in the original if nothing was found
    float        scoreOfClosest{ 10000.f }; // 0x461C4000
    for (auto areaId{ 0u }; areaId < NUM_TOTAL_PATH_NODE_AREAS; areaId++) {
        const auto nodes = GetPathNodesInArea(areaId, nodeType); // NOTE: Function takes care of checking whenever the area is loaded
        for (const auto& node : nodes) {
            // Weighted manhattan distance, the sum is kept at extended precision
            const float  nodeX = node.m_vPos.x;
            const float  nodeY = node.m_vPos.y;
            const x87d nodeZ = (x87d)(float)node.m_vPos.z;
            const x87d dotScoreExt = (std::abs(nodeZ - pos.z) * (x87d)3.0 + std::abs((x87d)nodeY - pos.y)) + std::abs((x87d)nodeX - pos.x); // 0x858B3C
            const auto   dotScore    = (float)dotScoreExt; // Stored as float
            if (!(dotScoreExt < scoreOfClosest)) { // (`fcomp`, then `jp`: taken for greater, equal, unordered)
                continue;
            }

            // Direction to the node (X stored as float, Y is not rounded)
            const auto   dx = (float)((x87d)nodeX - pos.x);
            const x87d dy = (x87d)nodeY - pos.y;
            x87d       nx, ny;
            const x87d len = std::sqrt(dy * dy + (x87d)dx * dx);
            if (len == 0.0) { // (NaN is normalized, too)
                nx = (x87d)1.0;
                ny = dy;
            } else {
                const auto recip = (float)((x87d)1.0 / len); // Stored as float
                nx = (x87d)recip * dx;
                ny = dy * recip;
            }
            const x87d dot   = nx * dirX + ny * dir.y;
            const x87d score = (x87d)dotScore - (dot - (x87d)1.0) * (x87d)20.0; // 0x858BA4
            if (!(score < scoreOfClosest)) {
                continue;
            }

            scoreOfClosest = (float)score;
            closest        = CNodeAddress{ (uint16)areaId, (uint16)(&node - m_pPathNodes[areaId]) };
        }
    }
    return closest;
}

// 0x5D34C0
bool CPathFind::Save() {
    CGenericGameStorage::SaveDataToWorkBuffer(m_nNumNodeSwitches);
    for (auto& area : std::span{ m_aNodeSwitches, m_nNumNodeSwitches }) {
        CGenericGameStorage::SaveDataToWorkBuffer(area);
    }
    return true;
}

// 0x5D3500
bool CPathFind::Load() {
    CGenericGameStorage::LoadDataFromWorkBuffer(m_nNumNodeSwitches);
    for (auto& area : std::span{ m_aNodeSwitches, m_nNumNodeSwitches }) {
        CGenericGameStorage::LoadDataFromWorkBuffer(area);
    }
    return true;
}

bool CPathFind::AreNodeAreasLoaded(const std::initializer_list<CNodeAddress>& addrs) const {
    return rng::all_of(addrs, [this](auto&& addr) { return IsAreaNodesAvailable(addr); });
}

// 0x44DCD0
void CPathFind::SetPathsNeededAtPosition(const CVector& posn) {
    s_pathsNeededPosn = posn;
    s_bLoadPathsNeeded = true;
}

namespace detail {
//! 0x44D890 / 0x44D8C0 / 0x44D830 - x87: `(p - -3000) * 0.0013333333f` is not rounded to float before `_ftol` (a multiplication by the float reciprocal, not a division), then clamped to [0, 7] (signed)
inline size_t RegionValueOf(float p) {
    return (size_t)std::clamp(notsa::detail::Ftol(((x87d)p - (x87d)-3000.f) * (x87d)0.0013333333f), 0, 7); // 0x859A90, 0x859A8C
}
}; // namespace detail

// 0x44D890
size_t CPathFind::FindXRegionForCoors(float x) const {
    return detail::RegionValueOf(x);
}

// 0x44D8C0
size_t CPathFind::FindYRegionForCoors(float y) const {
    return detail::RegionValueOf(y);
}

// 0x44DB60
void CPathFind::MarkRegionsForCoors(CVector pos, float radius) {
    // 0x44DB60: x87 - `pos - radius` / `pos + radius` are not rounded to float (the CRect(centre, radius) the port used rounds them), and the flags are stored at [xRegion * 8 + yRegion]
    // (the same layout CPathFind::UpdateStreaming reads), not [yRegion * 8 + xRegion]
    const auto region = [](double v) { return (size_t)std::clamp(notsa::detail::Ftol((X87R(v - (double)-3000.f)) * (x87d)0.0013333333f), 0, 7); };
    const size_t minX = region((x87d)pos.x - radius), maxX = region((x87d)pos.x + radius);
    const size_t minY = region((x87d)pos.y - radius), maxY = region((x87d)pos.y + radius);
    for (size_t x = minX; x <= maxX; x++) {
        for (size_t y = minY; y <= maxY; y++) {
            ToBeStreamed[x * NUM_PATH_MAP_AREA_Y + y] = true;
        }
    }
}

// 0x44D3E0 - Moved to CPathNode
bool CPathFind::ThisNodeHasToBeSwitchedOff(CPathNode* node) {
    return node->HasToBeSwitchedOff();
}

// 0x4504F0
// This function is only called from `SwitchOffNodeAndNeighbours` but when unhooked
// it doesn't spoil `eax` which makes the former crash
// so hopefully the `__asm mov eax, this` fixes it
// If not just lock both :D
size_t CPathFind::CountNeighboursToBeSwitchedOff(const CPathNode& node) {
    const auto ret = (size_t)rng::count_if(GetNodeLinkedNodes(node), &CPathNode::HasToBeSwitchedOff);
#ifndef NOTSA_PORTABLE
    __asm mov eax, this // It has to be `this`
#endif
    return ret;
}

// 0x44FEE0
// Finds the node closest to `pos` (weighted manhattan distance, Z counts 3x, best < 10000 && < maxDist) that has a neighbour more than `minDist` away.
// `outDist` receives the heading (degrees) of the segment first -> second (NOT a distance, despite the old name); (0xFFFF, 0xFFFF, 0) if nothing is found.
// NOTE: the original keeps the running sums on the x87 stack => `double` intermediates, rounded to float only where it spills.
void CPathFind::FindNodePairClosestToCoors(CVector pos, uint8 nodeType, CNodeAddress* outFirst, CNodeAddress* outSecond, float* outDist, float minDist, float maxDist, bool bLowTraffic, bool bUnused, bool bBoats) {
    CNodeAddress bestFirst{ 0xFFFF, 0 };
    CNodeAddress bestSecond{ 0xFFFF, 0 };
    float        best = 10000.0f; // 0x859AA4

    for (uint32 area = 0; area < NUM_TOTAL_PATH_NODE_AREAS; area++) {
        CPathNode* const nodes = m_pPathNodes[area];
        if (!nodes) {
            continue;
        }

        uint32 first, end;
        switch (nodeType) {
        case 0:  first = 0;                        end = m_anNumVehicleNodes[area]; break;
        case 1:  first = m_anNumVehicleNodes[area]; end = m_anNumNodes[area];       break;
        default: continue; // NOTSA: the exe reuses uninitialised stack slots for the range here
        }

        for (uint32 i = first; i < end; i++) {
            const CPathNode& node = nodes[i];
            if (bLowTraffic && node.m_isSwitchedOff) {
                continue;
            }
            if ((bool)node.m_bWaterNode != bBoats) {
                continue;
            }

            const CVector np = node.GetPosition();
            const x87d total = (std::fabs((x87d)np.y - (x87d)pos.y) + (x87d)3.0 * std::fabs((x87d)np.z - (x87d)pos.z)) + std::fabs((x87d)np.x - (x87d)pos.x); // 0x858B3C = 3.0
            const float  totalF = (float)total; // spilled to [esp+0x30]
            if (!(total < (double)best)) {
                continue;
            }

            if (node.m_nNumLinks <= 0) {
                continue;
            }
            const CNodeAddress* const links = &m_pNodeLinks[area][node.m_wBaseLinkId];
            for (uint32 l = 0; l < node.m_nNumLinks; l++) {
                const CNodeAddress link = links[l];
                const CPathNode* const nodes2 = m_pPathNodes[link.m_wAreaId];
                if (!nodes2) {
                    continue;
                }
                const CPathNode& node2 = nodes2[link.m_wNodeId];
                if (bLowTraffic && node2.m_isSwitchedOff) {
                    continue;
                }
                if ((bool)node2.m_bWaterNode != bBoats) {
                    continue;
                }

                const CVector p2 = node2.GetPosition();
                const x87d dx = (x87d)(float)((x87d)np.x - (x87d)p2.x);
                const x87d dy = (x87d)np.y - (x87d)p2.y;
                const x87d dz = (x87d)np.z - (x87d)p2.z;
                const x87d dist = std::sqrt((dz * dz + dy * dy) + dx * dx);
                if (!(dist > (double)minDist)) { // JNE on C0|C3 => skip when <=, or unordered
                    continue;
                }

                bestFirst  = { (uint16)area, (uint16)i };
                bestSecond = link;
                best       = totalF;
            }
        }
    }

    if (!(best < maxDist)) { // JP after FCOMP: only `best < maxDist` counts as found
        outFirst->m_wAreaId  = 0xFFFF;
        outSecond->m_wAreaId = 0xFFFF;
        *outDist             = 0.0f;
        return;
    }

    // BUG: with maxDist > 10000 the exe goes on with an unset pair and reads `m_pPathNodes[0xFFFF]` (out of bounds => memory unsafe,
    // so this guard is NOT gated by FIX_BUGS: the exe's result there is garbage / a crash)
    if (bestFirst.m_wAreaId == 0xFFFF || bestSecond.m_wAreaId == 0xFFFF) {
        outFirst->m_wAreaId  = 0xFFFF;
        outSecond->m_wAreaId = 0xFFFF;
        *outDist             = 0.0f;
        return;
    }

    *outFirst  = bestFirst;
    *outSecond = bestSecond;

    const CVector p1 = m_pPathNodes[bestFirst.m_wAreaId][bestFirst.m_wNodeId].GetPosition();
    const CVector p2 = m_pPathNodes[bestSecond.m_wAreaId][bestSecond.m_wNodeId].GetPosition();
    CVector dir{ p1.x - p2.x, p1.y - p2.y, 0.0f };
    dir.Normalise(); // 0x59C910
    // exe: `fld x; fchs; fld y; fpatan; fmul 57.29578f (0x859878); fstp [outDist]` (the atan2 result stays unrounded on the x87 stack)
    {
        const float xv = dir.x, yv = dir.y;
        static const float radToDeg = 57.2957763671875f;
        float res;
#ifdef NOTSA_PORTABLE
#include "x87_lifted/PathFind_Heading.inc"
#else
        __asm {
            fld  xv
            fchs
            fld  yv
            fpatan
            fmul radToDeg
            fstp res
        }
#endif
        *outDist = res;
    }
}

// 0x450320
float CPathFind::FindNodeOrientationForCarPlacement(CNodeAddress nodeInfo) {
    const auto areaId = nodeInfo.m_wAreaId;
    if (!m_pPathNodes[areaId]) {
        return 0.0f; // 0x858B50
    }
    const auto& node = m_pPathNodes[areaId][nodeInfo.m_wNodeId];
    if (!node.m_nNumLinks) {
        return 0.0f;
    }

    // Find the first navi link (of the first `m_nNumLinks - 1` ones) that has any lanes in the direction of travel
    const auto numLinksToCheck = (int32)node.m_nNumLinks - 1;
    auto       linkIdx         = 0;
    for (; linkIdx < numLinksToCheck; linkIdx++) {
        const auto naviAddr = m_pNaviLinks[areaId][node.m_wBaseLinkId + linkIdx];
        if (!m_pPathNodes[naviAddr.m_wAreaId]) {
            continue;
        }
        const auto& navi = m_pNaviNodes[naviAddr.m_wAreaId][naviAddr.m_wCarPathLinkId];
        if (navi.m_attachedTo == nodeInfo ? navi.m_numSameDirLanes : navi.m_numOppositeDirLanes) {
            break;
        }
    }

    const auto nextAddr = m_pNodeLinks[areaId][node.m_wBaseLinkId + linkIdx];
    if (!m_pPathNodes[nextAddr.m_wAreaId]) {
        return 0.0f;
    }
    const auto& nextNode = m_pPathNodes[nextAddr.m_wAreaId][nextAddr.m_wNodeId];

    CVector dir{
        (float)((x87d)(float)nextNode.m_vPos.x - (x87d)(float)node.m_vPos.x),
        (float)((x87d)(float)nextNode.m_vPos.y - (x87d)(float)node.m_vPos.y),
        0.0f
    };
    NormaliseExt(dir); // 0x59C910

    return (float)(X87R(x87::atan2(-(double)dir.x, (double)dir.y) * (double)57.2957763671875f)); // 0x859878 - 180/pi
}

// 0x452160
void CPathFind::SwitchOffNodeAndNeighbours(CPathNode* node, CPathNode*& outNext1, CPathNode** outNext2, bool bWhatToSwitchTo, bool bBackToOriginal) {
    node->m_isSwitchedOff = bBackToOriginal ? node->m_isSwitchedOffOriginal : bWhatToSwitchTo;
   
    outNext1 = nullptr;
    if (outNext2) {
        *outNext2 = nullptr;
    }

    if (CountNeighboursToBeSwitchedOff(*node) > 2) {
        return;
    }

    for (auto& linked : GetNodeLinkedNodes(*node)) {
        if (!linked.HasToBeSwitchedOff()) {
            continue;
        }
        // 0x452216: with bBackToOriginal the linked node is compared against its ORIGINAL state; 0x452238: the neighbours of the LINKED node are counted
        if (bBackToOriginal ? (linked.m_isSwitchedOff == linked.m_isSwitchedOffOriginal) : (linked.m_isSwitchedOff == bWhatToSwitchTo)) {
            continue;
        }
        if (CountNeighboursToBeSwitchedOff(linked) > 2) {
            continue;
        }
        if (!outNext1) {
            outNext1 = &linked;
        }
#ifdef FIX_BUGS // Above it was checked whenever it's set so I assume this was a bug
        else if (outNext2) // Don't get confused, `outNext2` is a ptr to a ptr
#else
        else
#endif
        {
            *outNext2 = &linked;
        }
    }
}

// 0x44DF30
void CPathFind::AddInteriorLinkToExternalNode(int32 interiorNodeIdx, CNodeAddress externalNodeAddr) {
    const auto idx = NumLinksToExteriorNodes++;
    aInteriorNodeLinkedToExterior[idx] = interiorNodeIdx;
    aExteriorNodeLinkedTo[idx] = externalNodeAddr;
}

// 0x44E1A0
void CPathFind::RemoveInterior(uint32 intId) {
    for (auto intSlot = 0u; intSlot < NUM_PATH_INTERIOR_AREAS; intSlot++) {
        const auto intSlotAreaId = NUM_PATH_MAP_AREAS + intSlot;

        if (m_interiorIDs[intSlot] != intId) {
            continue;
        }
        m_interiorIDs[intSlot] = (uint32)-1; // 0x44E1D5 - the slot is free again (the port never released it)

        // The exe walks the 64 map areas only (0x44E3CD); the dynamic link tables are indexed by the AREA, not by the interior slot
        for (auto areaId = 0u; areaId < NUM_PATH_MAP_AREAS; areaId++) {
            auto* const nodes = m_pPathNodes[areaId];
            if (!nodes) {
                continue;
            }
            // Ped nodes only (they follow the vehicle nodes)
            for (auto nodeIdx = (int32)m_anNumVehicleNodes[areaId]; nodeIdx < (int32)m_anNumNodes[areaId]; nodeIdx++) {
                auto& node = nodes[nodeIdx];

                // Only nodes whose links live in the dynamic part of the link table (links added for interiors)
                if ((int32)node.m_wBaseLinkId < (int32)m_anNumAddresses[areaId]) {
                    continue;
                }

                // Drop the links that lead into this interior. The exe (0x44E25C-0x44E294) shifts the following links down, but indexes the CPathFind object
                // (`this + 0xA44 + 4 * (base + k)`) instead of `m_pNodeLinks[area]`: the link table is not compacted, only the count is decremented
                // (and the same index is examined again, so the node loses every link from the first interior link on). The stray writes into the object are not reproduced.
                const auto links = &m_pNodeLinks[areaId][node.m_wBaseLinkId];
                bool removedAny{}, foundOtherInterior{};
                for (int32 i = 0; i < (int32)node.m_nNumLinks; i++) {
                    const auto linkArea = links[i].m_wAreaId;
                    if (linkArea == intSlotAreaId) {
                        node.m_nNumLinks--;
                        removedAny = true;
                        i--;
                    } else if (linkArea >= NUM_PATH_MAP_AREAS) { // 0x44E2B0 - links into another interior
                        foundOtherInterior = true;
                    }
                }

                // 0x44E2CB: only when a link was removed and the node has no links into other interiors left (the port had this inverted)
                if (!removedAny || foundOtherInterior) {
                    continue;
                }

                // Reset the area id of all 12 links of this node (the node ids stay)
                for (auto k = 0u; k < 12; k++) {
                    links[k].m_wAreaId = (uint16)0xFFFF;
                }

                // Give the dynamic link block of this area back
                auto& dynLinks = m_aDynamicLinksIds[areaId];
                const auto dynLinkIt = rng::find(dynLinks, (int32)node.m_wBaseLinkId);
                if (dynLinkIt != rng::end(dynLinks)) {
                    const auto dynLinkIdx = rng::distance(rng::begin(dynLinks), dynLinkIt);
                    node.m_wBaseLinkId = (int16)m_aDynamicLinksBaseIds[areaId][dynLinkIdx];
                    m_aDynamicLinksBaseIds[areaId][dynLinkIdx] = -1;
                    m_aDynamicLinksIds[areaId][dynLinkIdx]     = -1;
                }
            }
        }

        // Finally, unload area and related data (0x44E3DC: nodes, links, link lengths, intersections - the port freed the link lengths twice and leaked the links)
        const auto FreeAndNull = [](auto& ptr) {
            CMemoryMgr::Free(ptr);
            ptr = nullptr;
        };
        FreeAndNull(m_pPathNodes[intSlotAreaId]);
        FreeAndNull(m_pNodeLinks[intSlotAreaId]);
        FreeAndNull(m_pLinkLengths[intSlotAreaId]);
        FreeAndNull(m_pPathIntersections[intSlotAreaId]);

        m_anNumAddresses[intSlotAreaId] = 0;
        m_anNumCarPathLinks[intSlotAreaId] = 0;
        m_anNumPedNodes[intSlotAreaId] = 0;
        m_anNumVehicleNodes[intSlotAreaId] = 0;
        m_anNumNodes[intSlotAreaId] = 0;
    }
}

// 0x44D930
void CPathFind::FindStartPointOfRegion(size_t x, size_t y, float& outX, float& outY) {
    const auto pos = FindStartPointOfRegion(x, y);
    outX = pos.x;
    outY = pos.y;
}

// notsa
CVector2D CPathFind::FindStartPointOfRegion(size_t x, size_t y) {
    return { FindXCoorsForRegion(x), FindYCoorsForRegion(y) };
}

namespace detail {
constexpr auto GetCoorsOfRegion(size_t p, size_t nareas) {
    return (6000.f / (float)nareas) * (float)p - 3000.f;
}
};

// 0x44D8F0
float CPathFind::FindXCoorsForRegion(size_t x) {
    return detail::GetCoorsOfRegion(x, NUM_PATH_MAP_AREA_X);
}

// 0x44D910
float CPathFind::FindYCoorsForRegion(size_t y) {
    return detail::GetCoorsOfRegion(y, NUM_PATH_MAP_AREA_Y);
}

// 0x44DED0
void CPathFind::AddInteriorLink(int32 intNodeA, int32 intNodeB) {
    const auto AddLink = [](int32 intIdx, int32 linkTo) {
        // The exe takes the first negative entry of the node's six, or - when all six are used - entry 6, which is the first entry of the NEXT node's row (no bounds check)
        auto* const row = reinterpret_cast<int8*>(ConnectsToGiven.data()) + (size_t)intIdx * 6;
        int32 i = 0;
        while (i < 6 && row[i] >= 0) {
            i++;
        }
        row[i] = (int8)linkTo;
    };
    AddLink(intNodeA, intNodeB);
    AddLink(intNodeB, intNodeA);
}

// notsa
std::span<CPathNode> CPathFind::GetPathNodesInArea(size_t areaId, ePathType ptype) const {
    if (const auto allNodes = m_pPathNodes[areaId]) {
        const auto numVehNodes = m_anNumVehicleNodes[areaId];
        switch (ptype) {
        case ePathType::PATH_TYPE_VEH: // Vehicles, boats, race tracks
            return std::span{ allNodes, m_anNumVehicleNodes[areaId] };
        case ePathType::PATH_TYPE_PED: // Peds only
            assert(m_anNumPedNodes[areaId] == m_anNumNodes[areaId] - numVehNodes); // Pirulax: I'm assuming this is true, so if this doesnt assert for a long time remove it
            return std::span{ allNodes + numVehNodes, m_anNumPedNodes[areaId] };
        case ePathType::PATH_TYPE_ALL: // All of the above
            return std::span{ allNodes, m_anNumNodes[areaId] };
        default:
            NOTSA_UNREACHABLE("Invalid pathType: {}", (int)ptype);
        }
    }
    return {}; // Area not loaded, return nothing.. Perhaps assert here instead?
}

// 0x44D1B0
void CPathFind::RemoveNodeFromList(CPathNode* node) {
    node->m_prev->m_next = node->m_next;
    if (node->m_next) {
        node->m_next->m_prev = node->m_prev;
    }

    m_totalNumNodesInPathFindHashTable--;
}

void CPathFind::AddNodeToList(CPathNode* node, int32 distFromOrigin) {
    // Insert the node as the head into it's bucket

    auto& head = m_pathFindHashTable[distFromOrigin % std::size(m_pathFindHashTable)];

    node->m_next = head;

    // Make this node's `next` point to the head in the hash table
    // I guess this works as long as you only access the `m_prev` variable
    // as that's at offset 0
    // This is a really bad hack to avoid having to do special handling
    // for the head in `RemoveNodeFromList`...
    node->m_prev = reinterpret_cast<CPathNode*>(&head);

    if (head) {
        head->m_prev = node;
    }

    head = node;

    assert(distFromOrigin <= std::numeric_limits<decltype(node->m_totalDistFromOrigin)>::max()); // Prevent bugs from overflow
    node->m_totalDistFromOrigin = (int16)distFromOrigin;

    m_totalNumNodesInPathFindHashTable++;
}

// 0x452C80
void CPathFind::SwitchRoadsOffInArea(float xMin, float xMax, float yMin, float yMax, float zMin, float zMax, bool bSwitchOff, bool bCars, bool bBackToOriginal) {
    for (auto areaId = 0u; areaId < NUM_PATH_MAP_AREAS; ++areaId) {
        SwitchRoadsOffInAreaForOneRegion(xMin, xMax, yMin, yMax, zMin, zMax, bSwitchOff, bCars, areaId, bBackToOriginal);
    }

    for (auto i = 0u; i < m_nNumNodeSwitches; ++i) {
        auto* pArea = &m_aNodeSwitches[i];

        if (notsa::bugfixes::CPathFind_SwitchRoadsOffInArea_StrayAreas) {
            // some missions create both types of switches at the same area, so we store them separately
            if (pArea->isCars != bCars) {
                continue;
            }

            // avoid creating stray areas, potentially leaving no space for important areas later in game
            // ideally, the script would use SWITCH_ROADS_BACK_TO_ORIGINAL or SWITCH_PED_ROADS_BACK_TO_ORIGINAL but that's not always the case
            // so we consider toggling the same area as "back to original"
            if (pArea->xMin == xMin && pArea->yMin == yMin && pArea->zMin == zMin && pArea->xMax == xMax && pArea->yMax == yMax && pArea->zMax == zMax && pArea->isOff != bSwitchOff) {
                bBackToOriginal = true;
            }
        }

        // If the existing area is completely inside the area we are switching off, remove it
        if (!(pArea->xMin >= xMin && pArea->yMin >= yMin && pArea->zMin >= zMin && pArea->xMax <= xMax && pArea->yMax <= yMax && pArea->zMax <= zMax)) { // (0x452D1A: any NaN compare keeps the existing area)
            continue;
        }

        for (auto j = i; j < m_nNumNodeSwitches - 1; ++j) {
            if (notsa::bugfixes::CPathFind_SwitchRoadsOffInArea_StrayAreas) {
                m_aNodeSwitches[j] = m_aNodeSwitches[j + 1];
            } else {
                // R* bug, they messed up with the index
                m_aNodeSwitches[i] = m_aNodeSwitches[i + 1];
            }
        }

        --m_nNumNodeSwitches;
        --i;
    }

    if (!bBackToOriginal && m_nNumNodeSwitches < NUM_PATH_MAP_AREAS) {
        auto& area  = m_aNodeSwitches[m_nNumNodeSwitches];
        area.xMin   = xMin;
        area.xMax   = xMax;
        area.yMin   = yMin;
        area.yMax   = yMax;
        area.zMin   = zMin;
        area.zMax   = zMax;
        area.isOff  = bSwitchOff;
        area.isCars = bCars;
        m_nNumNodeSwitches++;
    }
}

// 0x452F00
void CPathFind::SwitchPedRoadsOffInArea(float xMin, float xMax, float yMin, float yMax, float zMin, float zMax, bool bSwitchOff, bool bBackToOriginal) {
    SwitchRoadsOffInArea(xMin, xMax, yMin, yMax, zMin, zMax, bSwitchOff, false, bBackToOriginal);
}
