#include "StdInc.h"
#include "MBlur.h"
#include "portable/sh20log.h" // SH24
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#define WAT30(tag) notsa::rr::BootLog30Wat(tag, 0.f, nullptr) // BOOTLOG30 (log only)
#else
#define WAT30(...)
#endif
#include "EntryExitManager.h"
#include "Garages.h"
#include "PedClothesDesc.h"
#include "PostEffects.h"

void CGameLogic::InjectHooks() {
    RH_ScopedClass(CGameLogic);
    RH_ScopedCategoryGlobal();

    RH_ScopedInstall(CalcDistanceToForbiddenTrainCrossing, 0x4418E0);
    RH_ScopedInstall(ClearSkip, 0x441560);
    RH_ScopedInstall(DoWeaponStuffAtStartOf2PlayerGame, 0x4428B0);
    RH_ScopedInstall(FindCityClosestToPoint, 0x441B70);
    RH_ScopedInstall(ForceDeathRestart, 0x441240);
    RH_ScopedInstall(InitAtStartOfGame, 0x441210);
    RH_ScopedInstall(IsCoopGameGoingOn, 0x441390);
    RH_ScopedInstall(IsPlayerAllowedToGoInThisDirection, 0x441E10);
    RH_ScopedInstall(IsPlayerUse2PlayerControls, 0x442020);
    RH_ScopedInstall(IsPointWithinLineArea, 0x4416E0);
    RH_ScopedInstall(IsSkipWaitingForScriptToFadeIn, 0x4416C0);
    RH_ScopedInstall(LaRiotsActiveHere, 0x441C10);
    RH_ScopedInstall(Save, 0x5D33C0);
    RH_ScopedInstall(Load, 0x5D3440);
    RH_ScopedInstall(PassTime, 0x4414C0);
    RH_ScopedInstall(Remove2ndPlayerIfPresent, 0x4413C0);
    RH_ScopedInstall(ResetStuffUponResurrection, 0x442980);
    RH_ScopedInstall(StorePedsWeapons, 0x441D00);
    RH_ScopedInstall(RestorePedsWeapons, 0x441D30);
    RH_ScopedInstall(RestorePlayerStuffDuringResurrection, 0x442060);
    RH_ScopedInstall(SetPlayerWantedLevelForForbiddenTerritories, 0x441770);
    RH_ScopedInstall(SetUpSkip, 0x4423C0);
    RH_ScopedInstall(SkipCanBeActivated, 0x4415C0);
    RH_ScopedInstall(SortOutStreamingAndMemory, 0x441440);
    RH_ScopedInstall(StopPlayerMovingFromDirection, 0x441290);
    RH_ScopedInstall(Update, 0x442AD0);
    RH_ScopedInstall(UpdateSkip, 0x442480);
}

// 0x4418E0
float CGameLogic::CalcDistanceToForbiddenTrainCrossing(CVector point, CVector moveSpeed, bool ignoreMoveSpeed, CVector& outDistance) {
    auto closest         = 100'000.0f; // FLT_MAX

    const auto Calculate = [&closest, &point, &moveSpeed, &outDistance, ignoreMoveSpeed](CVector2D crossing) {
        const CVector2D dir2D  = crossing - CVector2D{ point };
        const auto      dist2D = dir2D.Magnitude();

        // In vanilla code both `crossing` and `moveSpeed` were 3D, with the crossing's position `z` being assigned `0` ...
        // But that affects the whole logic, because the dot product will more likely than not be negative (because of `dir` always having negative Z).
#ifdef FIX_BUGS
        // So, instead of doing a 3D dot-product with a `moveSpeed` that has a `z` component of `0`, we just do a 2D dot product.
        const auto dot = dir2D.Dot(CVector2D{ moveSpeed });
#else
        // exe 0x441913: dir.z = -point.z, dot = (ms.z * dir.z + ms.y * dir.y) + dir.x * ms.x
        const auto dot = (moveSpeed.z * -point.z + moveSpeed.y * dir2D.y) + dir2D.x * moveSpeed.x;
#endif
        if (dot > 0.0f || ignoreMoveSpeed) {
            if (dist2D < closest) {
#ifdef FIX_BUGS
                outDistance = CVector{ dir2D, 0.f }; // Original code here used `z = -point.z` but that doesn't make much sense, so we're just going to set it to 0
#else
                outDistance = CVector{ dir2D, -point.z };
#endif
                closest     = dist2D;
            }
        }
    };

    // exe 0x4418E0: three independent tests (not an else-if chain): the third one also runs when the stat is 0 or 1
    const auto cityUnlocked = CStats::GetStatValue(STAT_CITY_UNLOCKED);
    if (cityUnlocked == 0.0f) {
        Calculate({ 82.0f, -1021.0f }); // LS-SF; Flint Country
    }
    if (CStats::GetStatValue(STAT_CITY_UNLOCKED) == 1.0f) {
        Calculate({ -1568.0f, 537.0f }); // SF-LV; Downtown
    }
    if (CStats::GetStatValue(STAT_CITY_UNLOCKED) <= 1.0f) {
        Calculate({ 2770.0f, 277.0f }); // Not a train crossing; top left side of Palomino Creek, LS
    }

    return closest;
}

// 0x441560
void CGameLogic::ClearSkip(bool afterMission) {
    if (afterMission && SkipState == SKIP_AFTER_MISSION)
        return;

    if (SkipState == SKIP_IN_PROGRESS) {
        TheCamera.SetFadeColour(0, 0, 0);
        TheCamera.Fade(0.5f, eFadeFlag::FADE_OUT);
    }
    SkipState = SKIP_NONE;
    CPad::GetPad(PED_TYPE_PLAYER1)->bPlayerSkipsToDestination = false;
}

// 0x4428B0
void CGameLogic::DoWeaponStuffAtStartOf2PlayerGame(bool shareWeapons) {
    auto player1 = FindPlayerPed(PED_TYPE_PLAYER1);
    auto player2 = FindPlayerPed(PED_TYPE_PLAYER2);
    StorePedsWeapons(player1); // exe 0x4428B0: copies player 1's weapons into SavedWeapons (port called RestorePedsWeapons)

    if (shareWeapons) {
        for (auto& weapon : player1->m_aWeapons) {
            if (weapon.m_Type == WEAPON_UNARMED)
                continue;

            player2->GiveWeapon(weapon, true);
        }
        player1->PickWeaponAllowedFor2Player();
        player2->GetPlayerData()->m_nChosenWeapon = player1->GetPlayerData()->m_nChosenWeapon; // exe 0x442971 (port assigned player 1 to itself)
    }
}

// 0x441B70
// 1 - Los Santos, 2 - San Fierro, 3 - Las Venturas
eLevelName CGameLogic::FindCityClosestToPoint(CVector2D point) {
    // exe 0x441B70: checked in the order LS, LV, SF (strict <, LS is the start value even when its distance is NaN)
    constexpr struct {
        eLevelName level;
        CVector2D coords;
    } CITIES[] = {
        {LEVEL_NAME_LOS_SANTOS,   { 1670.0f, -1137.0f}},
        {LEVEL_NAME_LAS_VENTURAS, { 2161.0f,  2140.0f}},
        {LEVEL_NAME_SAN_FIERRO,   {-1810.0f,   884.0f}},
    };

    std::pair<float, eLevelName> closest{DistanceBetweenPoints2D(CITIES[0].coords, point), CITIES[0].level};
    for (const auto& city : std::span{CITIES}.subspan(1)) {
        if (const auto d = DistanceBetweenPoints2D(city.coords, point); d < closest.first) {
            closest = {d, city.level};
        }
    }

    return closest.second;
}

// 0x441240
void CGameLogic::ForceDeathRestart() {
    CWorld::Players[CWorld::PlayerInFocus].m_nPlayerState = PLAYERSTATE_HAS_DIED;
    GameState = GAMELOGIC_STATE_WASTED;
    TimeOfLastEvent = CTimer::GetTimeInMS() - 3001;
    TheCamera.SetFadeColour(0, 0, 0);
    TheCamera.Fade(4.0f, eFadeFlag::FADE_IN);
}

// 0x441210
void CGameLogic::InitAtStartOfGame() {
    ZoneScoped;

    ActivePlayers            = true;
    SkipState                = SKIP_NONE;
    NumAfterDeathStartPoints = 0;
    GameState                = GAMELOGIC_STATE_PLAYING;
    TimeOfLastEvent          = 0;
    nPrintFocusHelpTimer     = 0;
    nPrintFocusHelpCounter   = 0;
    bScriptCoopGameGoingOn   = false;
}

// 2 players are playing
// 0x441390
bool CGameLogic::IsCoopGameGoingOn() {
    return FindPlayerPed(PED_TYPE_PLAYER1) && FindPlayerPed(PED_TYPE_PLAYER2);
}

// 0x441E10
bool CGameLogic::IsPlayerAllowedToGoInThisDirection(CPed* ped, CVector moveDirection, float distanceLimit) {
    const auto player1 = FindPlayerPed(PED_TYPE_PLAYER1);
    const auto player2 = FindPlayerPed(PED_TYPE_PLAYER2);

    if (!player1 || !player2 || !bLimitPlayerDistance)
        return true;

    if (IsAPlayerInFocusOn2PlayerGame()) {
        if (ped == GetFocusedPlayerPed()) {
            return true;
        }

        CVector headPos{0.0f, 0.0f, 0.2f};
        ped->GetTransformedBonePosition(headPos, BONE_HEAD, false);

        if (!ped->GetIsOnScreen()) {
            return false;
        }

        if (!CWorld::GetIsLineOfSightClear(*TheCamera.GetGameCamPosition(), headPos, true, false, false, false, false, true, false)) {
            return false;
        }
    }

    if (DistanceBetweenPoints2D(player1->GetPosition(), player2->GetPosition()) < MaxPlayerDistance + distanceLimit) {
        return true;
    }

    // exe 0x441FAD: dot = (dir.z * md.z + dir.y * md.y) + dir.x * md.x; player 1 may move only towards player 2 (dot < 0), player 2 only away (dot > 0)
    const auto dir     = player1->GetPosition() - player2->GetPosition();
    const auto dirDist = (dir.z * moveDirection.z + dir.y * moveDirection.y) + dir.x * moveDirection.x;
    if (ped == player1) {
        return dirDist < 0.0f;
    }
    return dirDist > 0.0f;
}

// 0x442020
bool CGameLogic::IsPlayerUse2PlayerControls(CPed* ped) {
    if (!IsCoopGameGoingOn())
        return false;

    // exe 0x442032: nobody in focus (== 2) -> true, otherwise `ped != Players[focus].m_pPed` (port tested PLAYER2 and skipped the compare for it)
    if (n2PlayerPedInFocus == eFocusedPlayer::NONE)
        return true;

    return ped != CWorld::Players[(int32)n2PlayerPedInFocus].m_pPed;
}

// 0x4416E0
bool CGameLogic::IsPointWithinLineArea(const CVector* points, uint32 numPoints, float x, float y) {
    // The exe counts the edges hit by the +X ray and answers with the PARITY of the count (even-odd rule); the port used to answer "any edge hit"
    // (0x4416E0: `inc [count]` per hit, `and eax, 1` at the end), which flagged points OUTSIDE the polygon whose ray crossed it twice as inside
    // (=> a spurious wanted level 4 from SetPlayerWantedLevelForForbiddenTerritories).
    int32 hits = 0;
    for (auto&& [i, point] : rngv::enumerate(std::span{points, numPoints})) {
        const auto nextPoint = (i != numPoints - 1) ? points[i + 1] : points[0];
        if (CCollision::Test2DLineAgainst2DLine(x, y, 1'000'000.0f, 0.0f, point.x, point.y, nextPoint.x - point.x, nextPoint.y - point.y))
            hits++;
    }

    return (hits & 1) != 0;
}

// 0x4416C0
bool CGameLogic::IsSkipWaitingForScriptToFadeIn() {
    if (CGameLogic::SkipState != SKIP_WAITING_SCRIPT) {
        return false;
    }
    CGameLogic::SkipState = SKIP_NONE;
    return true;
}

// 0x441C10
bool CGameLogic::LaRiotsActiveHere() {
    const auto coors = FindPlayerCoors();

    if (coors.z > 950.0f) {
        return false;
    }

    if (CCheat::IsActive(CHEAT_RIOT_MODE)) {
        return true;
    }

    if (!gbLARiots) {
        return false;
    }

    const CRect rects[]{
        {1620.0f, -2178.0f, 2824.0f, -1067.0f},
        {157.0f, -1950.0f, 1630.0f, -1192.0f},
    };
    // 0x441C70-0x441CE0: both rectangles use STRICT comparisons (min < p < max); CRect::IsPointInside is inclusive
    return rng::any_of(rects, [&](const CRect& rect) {
        return coors.x > rect.left && coors.x < rect.right && coors.y > rect.bottom && coors.y < rect.top;
    });
}

// 0x5D33C0
void CGameLogic::Save() {
    CGenericGameStorage::SaveDataToWorkBuffer(CGameLogic::NumAfterDeathStartPoints);
    CGenericGameStorage::SaveDataToWorkBuffer(CGameLogic::bPenaltyForDeathApplies);
    CGenericGameStorage::SaveDataToWorkBuffer(CGameLogic::bPenaltyForArrestApplies);
    CGenericGameStorage::SaveDataToWorkBuffer(static_cast<uint8>(CGameLogic::GameState));
    CGenericGameStorage::SaveDataToWorkBuffer(CGameLogic::TimeOfLastEvent);

    for (int32 i = 0; i < NumAfterDeathStartPoints; i++) {
        CGenericGameStorage::SaveDataToWorkBuffer(CGameLogic::AfterDeathStartPoints[i]);
        CGenericGameStorage::SaveDataToWorkBuffer(CGameLogic::AfterDeathStartPointOrientations[i]);
    }
}

// 0x5D3440
void CGameLogic::Load() {
    CGenericGameStorage::LoadDataFromWorkBuffer(CGameLogic::NumAfterDeathStartPoints);
    CGenericGameStorage::LoadDataFromWorkBuffer(CGameLogic::bPenaltyForDeathApplies);
    CGenericGameStorage::LoadDataFromWorkBuffer(CGameLogic::bPenaltyForArrestApplies);
    CGameLogic::GameState = static_cast<eGameLogicState>(CGenericGameStorage::LoadDataFromWorkBuffer<uint8>());
    CGenericGameStorage::LoadDataFromWorkBuffer(CGameLogic::TimeOfLastEvent);
    for (int32 i = 0; i < NumAfterDeathStartPoints; ++i) {
        CGenericGameStorage::LoadDataFromWorkBuffer(CGameLogic::AfterDeathStartPoints[i]);
        CGenericGameStorage::LoadDataFromWorkBuffer(CGameLogic::AfterDeathStartPointOrientations[i]);
    }
}

// 0x4414C0
void CGameLogic::PassTime(uint32 minutes) {
    uint32 weekDay = CClock::GetGameWeekDay(); // exe keeps all of these in 32-bit registers
    uint32 hours = CClock::GetGameClockHours();
    auto mins = minutes + CClock::GetGameClockMinutes();

    if (mins >= 60) {
        hours += mins / 60;
        mins %= 60;
    }

    if (hours >= 24) {
        auto days = hours / 24;
        hours %= 24;

        // exe 0x4414C0: one day at a time (the weekday wraps 7 -> 1 after every day, the stat gets 1.0 per day)
        for (auto d = days; d != 0; d--) {
            weekDay++;
            if (weekDay > 7) {
                weekDay = 1;
            }
            CStats::IncrementStat(STAT_DAYS_PASSED_IN_GAME, 1.0f);
        }
    }

    CClock::SetGameClock(hours, mins, weekDay);
    CPickups::PassTime(minutes * 1000);
}

// 0x4413C0
void CGameLogic::Remove2ndPlayerIfPresent() {
    if (auto ped = FindPlayerPed(PED_TYPE_PLAYER2)) {
        CWorld::Remove(ped);
        delete ped;
        CWorld::Players[PED_TYPE_PLAYER2].m_pPed = nullptr;

        auto player1 = FindPlayerPed(PED_TYPE_PLAYER1);
        CClothes::RebuildPlayer(player1, false);
        player1->CantBeKnockedOffBike = false;
    }
    n2PlayerPedInFocus = eFocusedPlayer::NONE;
}

// 0x442980
void CGameLogic::ResetStuffUponResurrection() {
    auto& player = CWorld::Players[CWorld::PlayerInFocus];
    auto playerPed = player.m_pPed;

    CMessages::ClearMessages(false);
    CCarCtrl::ClearInterestingVehicleList();
    CWorld::ClearExcitingStuffFromArea(player.GetPos(), 4000.0f, true);
    PassTime(12 * 60);
    RestorePlayerStuffDuringResurrection(playerPed, playerPed->GetPosition(), playerPed->m_fCurrentRotation * RadiansToDegrees(1.0f));
    SortOutStreamingAndMemory(playerPed->GetPosition(), playerPed->GetHeading());
    TheCamera.m_fCamShakeForce = 0.0f;
    TheCamera.SetMotionBlur(0, 0, 0, 0, eMotionBlurType::NONE);
    CPad::GetPad(PED_TYPE_PLAYER1)->StopShaking(0);
    CReferences::RemoveReferencesToPlayer();
    CCarCtrl::CountDownToCarsAtStart = 10;
    SH24_CD("GameLogic::ResetStuffUponResurrection", (int)CPopulation::m_CountDownToPedsAtStart, 10);
    CPopulation::m_CountDownToPedsAtStart = 10;
    CPad::GetPad(CWorld::PlayerInFocus)->DisablePlayerControls = 0;

    playerPed->ClearWeapons();
    GameState = GAMELOGIC_STATE_PLAYING;
    TimeOfLastEvent = 0;
}

// used in CGameLogic::DoWeaponStuffAtStartOf2PlayerGame
// 0x441D00
void CGameLogic::StorePedsWeapons(CPed* ped) {
    rng::copy(ped->m_aWeapons, SavedWeapons.begin());
}

// 0x441D30
void CGameLogic::RestorePedsWeapons(CPed* ped) {
    ped->ClearWeapons();
    for (auto& weapon : SavedWeapons) {
        const auto IsModelLoaded = [](int id) { return id == MODEL_INVALID || CStreaming::GetInfo(id).IsLoaded(); };

#ifdef FIX_BUGS // They checked modelId1 twice
        const bool allLoaded = rng::all_of(weapon.GetWeaponInfo().GetModels(), IsModelLoaded);
#else
        // 0x441D67-0x441D87 (exe): `(m1 != -1 && !loaded(m1)) || (m2 != -1 && !loaded(m1))` - the second test reads modelId1's state again (modelId1 == -1 reads before the info array: treated as loaded)
        const auto& wi = weapon.GetWeaponInfo();
        const bool allLoaded = IsModelLoaded(wi.m_nModelId1) && (wi.m_nModelId2 == MODEL_INVALID || wi.m_nModelId1 == MODEL_INVALID || IsModelLoaded(wi.m_nModelId1));
#endif
        if (allLoaded) {
            ped->GiveWeapon(weapon.m_Type, weapon.m_TotalAmmo, true);
        }
    }
}

// 0x442060
void CGameLogic::RestorePlayerStuffDuringResurrection(CPlayerPed* player, CVector posn, float playerStartHeading) {
    ClearSkip(false);

    if (player->m_fHealth <= 0.0f) {
        CStats::UpdateStatsOnRespawn();
    }
    auto playerData = player->GetPlayerData();
    auto playerInfo = player->GetPlayerInfoForThisPlayerPed();

    player->physicalFlags.bRenderScorched = false;
    player->m_fArmour = 0.0f;
    player->m_fHealth = static_cast<float>(playerInfo->m_nMaxHealth);
    player->SetIsVisible(true);
    player->m_nDeathTimeMS = 0;
    player->bDoBloodyFootprints = false;
    playerData->m_nDrunkenness = 0;
    playerData->m_nFadeDrunkenness = 0;
    CMBlur::ClearDrunkBlur();
    playerData->m_nDrugLevel = 0;
    player->ClearAdrenaline();
    player->ResetSprintEnergy();
    if (auto* const fire = player->m_pFire) {
        fire->SetIsScript(false);
        fire->Extinguish();
        player->m_pFire = nullptr; // exe 0x442151: cleared after Extinguish
    }
    player->GetAE().TurnOffJetPack();
    player->bInVehicle = false;
    // exe 0x442185: the reference of &m_pVehicle is cleaned up (the port passed the address of a local copy, leaving the vehicle's reference list entry behind)
    CEntity::ClearReference(player->m_pVehicle);
    player->GetWanted()->Reset();
    player->RestartNonPartialAnims();
    playerInfo->MakePlayerSafe(false, 10'000.0f);
    player->m_bRemoveFromWorld = false;
    player->ClearWeaponTarget();
    player->SetInitialState(false);
    player->GetAcquaintance() = CPedType::GetPedTypeAcquaintances(player->m_nPedType);
    CCarCtrl::ClearInterestingVehicleList();

    player->Teleport(posn + CVector{0.0f, 0.0f, 1.0f}, false);
    player->m_fCurrentRotation = player->m_fAimingRotation = DegreesToRadians(playerStartHeading);
    player->SetHeading(player->m_fCurrentRotation);

    CTheScripts::ClearSpaceForMissionEntity(posn, player);
    CWorld::ClearExcitingStuffFromArea(posn, 4000.0, 1);
    player->RestoreHeadingRate();
    player->SetAreaCode(AREA_CODE_NORMAL_WORLD);
    player->m_pEnex = 0;
    CEntryExitManager::ms_entryExitStackPosn = 0;
    CGame::currArea = AREA_CODE_NORMAL_WORLD;
    CPopulation::bInPoliceStation = 0;
    CStreaming::RemoveBuildingsNotInArea(AREA_CODE_NORMAL_WORLD);
    TheCamera.SetCameraDirectlyBehindForFollowPed_CamOnAString();
    TheCamera.RestoreWithJumpCut();
    CReferences::RemoveReferencesToPlayer();
    CGarages::PlayerArrestedOrDied();
    CStats::SetStatValue(STAT_KILLS_SINCE_LAST_CHECKPOINT, 0.0);
    CShopping::RemoveLoadedShop();
    CWorld::Remove(player);
    CWorld::Add(player);
    CHud::ResetWastedText();
    CStreaming::StreamZoneModels(posn);
    CPostEffects::m_waterEnable = false;
    CTimeCycle::StopExtraColour(0);
    CPostEffects::ScriptResetForEffects();

    if (auto clothesDesc = playerData->m_pPedClothesDesc; clothesDesc->m_anModelKeys[9]) {
        clothesDesc->SetTextureAndModel(nullptr, nullptr, CLOTHES_TEXTURE_SPECIAL);
        CClothes::RebuildPlayer(player, false);
    } else {
        CClothes::RebuildPlayerIfNeeded(player);
    }
    CAudioZones::Update(true, posn);
    AudioEngine.StopPoliceScanner(true);
    CWaterLevel::FindNearestWaterAndItsFlow();
    TheCamera.m_fDistanceToWater = 99999.9f; // exe 0x4423AA: 0x47C34FF3
    WAT30("gl.restart");
}

// @brief Set wanted level to 4 if player is in a forbidden territory.
// @param immediately   Do position check without waiting for the frame counter.
// @addr 0x441770
void CGameLogic::SetPlayerWantedLevelForForbiddenTerritories(bool immediately) {
    const auto ped = FindPlayerPed();

    if ((!immediately && (CTimer::GetFrameCounter() % 32) != 18) || FindPlayerCoors().z > 950.0f) // NOTE: FindPlayerCoors (the vehicle's position when driving), not the ped's
        return;

    if (ped->GetIntelligence()->GetTaskSwim() || ped->GetWantedLevel() >= eWantedLevel::WANTED_LEVEL_4)
        return;

    const auto SetWantedIfInArea = [&](auto* vertices, size_t size) {
        const auto coords = FindPlayerCoors(); // fetched again for every area, as in the exe
        if (IsPointWithinLineArea(vertices, size, coords.x, coords.y)) {
            ped->SetWantedLevel(eWantedLevel::WANTED_LEVEL_4);
            if (immediately) {
                FindPlayerWanted()->m_LastTimeWantedLevelChanged = 0;
            }
        }
    };

    // 0x8A5EC8; Las Venturas
    constexpr CVector town1ShapeVertices[] = {
        {3000.0f, 535.0f, 0.0f},
        {1759.0f, 576.0f, 0.0f},
        {989.0f, 693.0f, 0.0f},
        {-128.0f, 490.0f, 0.0f},
        {-845.0f, 707.0f, 0.0f},
        {-1477.0f, 1677.0f, 0.0f},
        {-2154.0f, 2497.0f, 0.0f},
        {-2971.0f, 2180.0f, 0.0f},
        {-3000.0f, 3000.0f, 0.0f},
        {3000.0f, 3000.0f, 0.0f}
    };

    // 0x8A5E58; San Fierro
    constexpr CVector town2ShapeVertices[] = {
        {28.0f, -3000.0f, 0.0f},
        {-30.0f, -1280.0f, 0.0f},
        {-148.0f, -911.0f, 0.0f},
        {-487.0f, -372.0f, 0.0f},
        {-1028.0f, -424.0f, 0.0f},
        {-1145.0f, 479.0f, 0.0f},
        {-1461.0f, 1488.0f, 0.0f},
        {-3000.0f, 1668.0f, 0.0f},
        {-3000.0f, -3000.0f, 0.0f}
    };

    // LV
    if (CStats::GetStatValue(STAT_CITY_UNLOCKED) <= 1.0f) {
        SetWantedIfInArea(town1ShapeVertices, std::size(town1ShapeVertices));
    }

    // SF
    if (CStats::GetStatValue(STAT_CITY_UNLOCKED) <= 0.0f) {
        SetWantedIfInArea(town2ShapeVertices, std::size(town2ShapeVertices));
    }
}

// 0x4423C0
void CGameLogic::SetUpSkip(CVector coors, float angle, bool afterMission, CEntity* vehicle, bool finishedByScript) {
    if (SkipState == SKIP_IN_PROGRESS) {
        TheCamera.SetFadeColour(0, 0, 0);
        TheCamera.Fade(0.5f, eFadeFlag::FADE_OUT);
    }
    SkipState = SKIP_NONE;
    CPad::GetPad(PED_TYPE_PLAYER1)->bPlayerSkipsToDestination = false;
    SkipPosition = coors;
    SkipHeading = angle; // exe 0x44241D: the heading was never stored by the port
    SkipState = afterMission ? SKIP_AFTER_MISSION : SKIP_AVAILABLE;
    SkipTimer = CTimer::GetTimeInMS();
    SkipVehicle = static_cast<CVehicle*>(vehicle); // exe 0x44244F: always assigned (also null); the port registered the reference of the OLD (stale / null) SkipVehicle
    if (vehicle) {
        CEntity::RegisterReference(SkipVehicle);
    }
    SkipToBeFinishedByScript = finishedByScript;
}

// 0x4415C0
bool CGameLogic::SkipCanBeActivated() {
    if (!CGame::CanSeeOutSideFromCurrArea() || TheCamera.m_bFading || (SkipState != SKIP_AVAILABLE && SkipState != SKIP_AFTER_MISSION))
        return false;

    if (auto vehicle = FindPlayerVehicle()) {
        switch (vehicle->m_nVehicleSubType) {
        case VEHICLE_TYPE_BIKE:
        case VEHICLE_TYPE_AUTOMOBILE:
        case VEHICLE_TYPE_MTRUCK:
        case VEHICLE_TYPE_QUAD:
        case VEHICLE_TYPE_BMX:
            if (!SkipVehicle || SkipVehicle == vehicle) {
                return true;
            }
            break;
        }
    }

    return SkipState == SKIP_AFTER_MISSION && FindPlayerPed()->GetIntelligence()->GetTaskSwim();
}

// 0x441440
void CGameLogic::SortOutStreamingAndMemory(const CVector& translation, float angle) {
    CTimer::Stop();
    RwCameraSetFarClipPlane(TheCamera.m_pRwCamera, CTimeCycle::FindFarClipForCoors(translation));
    CStreaming::FlushRequestList();
    CStreaming::DeleteRwObjectsAfterDeath(translation);
    CStreaming::RemoveUnusedModelsInLoadedList();
    CGame::DrasticTidyUpMemory(true);
    CStreaming::LoadSceneCollision(translation);
    CRenderer::RequestObjectsInDirection(translation, angle, STREAMING_LOADING_SCENE);
    CStreaming::LoadScene(translation);
    CTimer::Update();
}

// 0x441290
void CGameLogic::StopPlayerMovingFromDirection(int32 playerId, CVector direction) {
    if (auto obj = [ped = FindPlayerPed(playerId)]() -> CPhysical* {
        if (ped->IsInVehicle()) {
            return ped->GetVehicleIfInOne();
        } else if (ped->bIsStanding || ped->GetIntelligence()->GetTaskJetPack()) {
            return ped;
        }

        return nullptr;
    }()) {
        if (direction.z < 0.0f) { // exe 0x4412D7: fcomp + jp, a NaN z stays NaN (std::max gave 0)
            direction.z = 0.0f;
        }

        if (const auto compSum = (direction * obj->m_vecMoveSpeed).ComponentwiseSum(); compSum < 0.0f) {
            obj->m_vecMoveSpeed -= direction * compSum;
        }
    }
}

// 0x442AD0
void CGameLogic::Update() {
    ZoneScoped;

    CStats::UpdateRespectStat(0);
    CStats::UpdateSexAppealStat();
    SetPlayerWantedLevelForForbiddenTerritories(false);

    if (CCutsceneMgr::ms_cutsceneProcessing)
        return;

    auto& player1 = FindPlayerInfo(PED_TYPE_PLAYER1);
    auto player1Ped = player1.m_pPed;

    const auto Process = [&] {
        const auto PunishPlayer = [&player1, player1Ped](int32 fee) {
            // 0x442E31 (wasted) / 0x4431EA (busted): `cmp [money], 0 ; jle skip` - zero or negative money is left untouched, only positive money is reduced (clamped at 0)
            if (player1.m_nMoney > 0) {
                player1.m_nMoney = std::max(player1.m_nMoney - fee, 0);
            }
            player1Ped->ClearWeapons();
        };

        // The exe has three inlined copies of this sequence (wasted 0x442E59, busted 0x44316B, mission passed/failed 0x4434AA) that differ in three places:
        //  * `fadeInAfterNext`: wasted/busted test CRestart::bFadeInAfterNextDeath (0xA4325D) / bFadeInAfterNextArrest (0xA4325C): set => fade out now, else the GLOBAL is set (0x4430B7 / 0x44344E) and no fade; the mission copy always fades (nullptr)
        //  * `clearHelp`: the mission copy does not call CHud::SetHelpMessage(nullptr, ...)   (0x443534 -> 0x443542)
        //  * `passTime`: wasted: PassTime(12 * 60) + m_nNumHoursDidntEat = 0 (0x442FCA-0x442FED); busted: PassTime only (0x443375); mission: neither (0x44361B -> 0x443624)
        const auto ResetForResurrectionAndFadeOut = [&player1, &player1Ped](CVector& restartPoint, float restartAngle, bool* fadeInAfterNext, bool clearHelp, bool passTime, bool resetHoursDidntEat) {
            player1.m_nPlayerState = PLAYERSTATE_PLAYING;
            GameState = GAMELOGIC_STATE_PLAYING;

            if (auto vehicle = player1Ped->GetVehicleIfInOne()) {
                if (auto& driver = vehicle->m_pDriver; player1Ped == driver) {
                    CEntity::CleanUpOldReference(driver);
                    driver = nullptr;

                    if (vehicle->GetStatus() != STATUS_WRECKED) {
                        vehicle->SetStatus(STATUS_ABANDONED);
                    }
                } else {
                    vehicle->RemovePassenger(player1Ped);
                }
            }

            CMessages::ClearMessages(false);
            if (clearHelp) {
                CHud::SetHelpMessage(nullptr, true, false, false);
            }
            CCarCtrl::ClearInterestingVehicleList();
            CGarages::CloseHideOutGaragesBeforeSave();
            CWorld::ClearExcitingStuffFromArea(player1.GetPos(), 4000.0f, true);

            if (IsCoopGameGoingOn()) {
                restartPoint = vec2PlayerStartLocation;
                restartAngle = RadiansToDegrees(f2PlayerStartHeading); // BUG (in this port): was DegreesToRadians; f2PlayerStartHeading is stored in radians (Pickup.cpp), the exe does `* 57.29578` (0x859878) as for player 1 above
                RestorePedsWeapons(player1Ped);
            }
            Remove2ndPlayerIfPresent();
            if (passTime) {
                PassTime(12 * 60);
            }
            if (resetHoursDidntEat) {
                FindPlayerInfo().m_nNumHoursDidntEat = 0;
            }
            RestorePlayerStuffDuringResurrection(player1Ped, restartPoint, restartAngle);
            SortOutStreamingAndMemory(player1Ped->GetPosition(), player1Ped->GetHeading());

            TheCamera.m_fCamShakeForce = 0.0f;
            TheCamera.SetMotionBlur(0, 0, 0, 0, eMotionBlurType::NONE);
            CPad::GetPad(PED_TYPE_PLAYER1)->StopShaking(0);
            CReferences::RemoveReferencesToPlayer();
            CCarCtrl::CountDownToCarsAtStart = 10;
            SH24_CD("GameLogic::Update restart", (int)CPopulation::m_CountDownToPedsAtStart, 10);
            CPopulation::m_CountDownToPedsAtStart = 10;
            CPad::GetPad(CWorld::PlayerInFocus)->DisablePlayerControls = false;

            if (!fadeInAfterNext || *fadeInAfterNext) {
                TheCamera.SetFadeColour(0, 0, 0);
                TheCamera.Fade(3.0f, eFadeFlag::FADE_OUT);
            } else {
                *fadeInAfterNext = true;
            }
        };

        const auto FadeInIfNewEvent = [&] {
            if (CTimer::GetPreviousTimeInMS() - TimeOfLastEvent <= 3000) {
                TheCamera.SetFadeColour(0, 0, 0);
                TheCamera.Fade(2.0f, eFadeFlag::FADE_IN);
            }
        };

        for (auto& player : CWorld::Players) {
            auto ped = player.m_pPed;
            if (!ped || player.m_nPlayerState != PLAYERSTATE_PLAYING)
                continue;

            ped->GetTaskManager().GetSimplestActiveTask();
            if (ped->m_nPedState == PEDSTATE_DEAD || ped->m_nPedState == PEDSTATE_DIE && ped->bIsDyingStuck) {
                ped->ClearAdrenaline();
                player.KillPlayer();
                GameState = GAMELOGIC_STATE_WASTED;
                TimeOfLastEvent = CTimer::GetTimeInMS();
            } else if (ped->m_nPedState == PEDSTATE_ARRESTED) {
                ped->ClearAdrenaline();
                player.ArrestPlayer();
                ped->Say(CTX_GLOBAL_ARRESTED, 2300, 1.0f, 1u, 1u, 1u); // 0x442D34: 6 pushed arguments, isFrontEnd = 1
                GameState = GAMELOGIC_STATE_BUSTED;
                TimeOfLastEvent = CTimer::GetTimeInMS();

                if (ped == FindPlayerPed(PED_TYPE_PLAYER2) && CHud::m_BigMessage[2][0] == '\0') {
                    CMessages::AddBigMessage(TheText.Get("BUSTED"), 5000, STYLE_WHITE_MIDDLE);
                }
            }
        }

        switch (GameState) {
        case GAMELOGIC_STATE_WASTED: {
            CWeaponEffects::ClearCrossHairs();
            if (CTimer::GetTimeInMS() - TimeOfLastEvent <= 3000)
                break;

            FadeInIfNewEvent();

            if (TheCamera.m_bFading)
                break;

            if (!IsCoopGameGoingOn() && bPenaltyForDeathApplies) {
                if (!player1.m_bFreeHealthCare) {
                    PunishPlayer(100);
                } else {
                    player1.m_bFreeHealthCare = false;
                }
            }

            auto posn = player1Ped->GetPosition(); // the ped's own position (0x442F0D: matrix ? matrix pos : placement pos), NOT CPlayerInfo::GetPos (the vehicle's when driving)
            if (auto enEx = player1Ped->m_pEnex) {
                enEx->GetPositionRelativeToOutsideWorld(posn);
            }

            CVector restartPoint;
            float restartAngle;
            CRestart::FindClosestHospitalRestartPoint(posn, restartPoint, restartAngle);

            ResetForResurrectionAndFadeOut(restartPoint, restartAngle, &CRestart::bFadeInAfterNextDeath, true, true, true);
            break;
        }
        case GAMELOGIC_STATE_BUSTED: {
            CWeaponEffects::ClearCrossHairs();
            auto delta = CTimer::GetTimeInMS() - TimeOfLastEvent;
            if (delta > 3000) {
                FadeInIfNewEvent();
            }

            if (!CTheScripts::IsPlayerOnAMission() && !CWorld::Players[0].m_nBustedAudioStatus) {
                if (CGeneral::GetRandomNumberInRange(0, 4)) {
                    player1.m_nBustedAudioStatus = 2;
                } else {
                    player1.m_nBustedAudioStatus = 1;
                    player1.m_nLastBustMessageNumber = player1.m_nLastBustMessageNumber % 28 + 1;
                }
            }

            if (delta < 4000 || TheCamera.m_bFading)
                break;

            if (!IsCoopGameGoingOn() && bPenaltyForArrestApplies) {
                if (!player1.m_bGetOutOfJailFree) {
                    const auto fee = [&] {
                        switch (player1Ped->GetWantedLevel()) {
                        case eWantedLevel::WANTED_LEVEL_1: return 100;
                        case eWantedLevel::WANTED_LEVEL_2: return 200;
                        case eWantedLevel::WANTED_LEVEL_3: return 400;
                        case eWantedLevel::WANTED_LEVEL_4: return 600;
                        case eWantedLevel::WANTED_LEVEL_5: return 900;
                        case eWantedLevel::WANTED_LEVEL_6: return 1500;
                        default:                           return 100; // 0x4431CA `mov ecx, 100`: jump table 0x4438D4 covers levels 2..6 only (`add eax, -2 ; cmp eax, 4 ; ja`), so 0 (arrested without stars) and 1 land here
                        }
                    }();
                    PunishPlayer(fee);
                } else {
                    player1.m_bGetOutOfJailFree = false;
                }
            }

            auto posn = player1Ped->GetPosition(); // the ped's own position (0x442F0D: matrix ? matrix pos : placement pos), NOT CPlayerInfo::GetPos (the vehicle's when driving)
            if (auto enEx = player1Ped->m_pEnex) {
                enEx->GetPositionRelativeToOutsideWorld(posn);
            }

            CVector restartPoint;
            float restartAngle;
            CRestart::FindClosestPoliceRestartPoint(posn, restartPoint, restartAngle);
            ResetForResurrectionAndFadeOut(restartPoint, restartAngle, &CRestart::bFadeInAfterNextArrest, true, true, false);
            break;
        }
        case GAMELOGIC_STATE_MISSION_FAILED: // really have no idea
        case GAMELOGIC_STATE_MISSION_PASSED: {
            if (CTimer::GetTimeInMS() - TimeOfLastEvent <= 3000)
                break;

            FadeInIfNewEvent();

            if (TheCamera.m_bFading)
                break;

            auto posn = player1Ped->GetPosition(); // the ped's own position (0x442F0D: matrix ? matrix pos : placement pos), NOT CPlayerInfo::GetPos (the vehicle's when driving)
            if (auto enEx = player1Ped->m_pEnex) {
                enEx->GetPositionRelativeToOutsideWorld(posn);
            }

            CVector restartPoint;
            float restartAngle;
            CRestart::FindClosestPoliceRestartPoint(posn, restartPoint, restartAngle);
            ResetForResurrectionAndFadeOut(restartPoint, restartAngle, nullptr, false, false, false);
            break;
        }
        }

        if (bLimitPlayerDistance && IsCoopGameGoingOn()) {
            // 0x4437B6-0x4437E9: the exe takes p1 - p2 per axis, squares it (y term first) and sums unrounded on the x87 stack, then fsqrt;
            // only afterwards the (float) vector p2 - p1 is built for the direction. The port measured the rounded float vector.
            const CVector p1    = FindPlayerPed(PED_TYPE_PLAYER1)->GetPosition();
            const CVector p2    = FindPlayerPed(PED_TYPE_PLAYER2)->GetPosition();
            const x87d    limDy = (x87d)p1.y - (x87d)p2.y;
            const x87d    limDx = (x87d)p1.x - (x87d)p2.x;
            if (const CVector diff = p2 - p1; x87::sqrt(limDy * limDy + limDx * limDx) > MaxPlayerDistance) {
                StopPlayerMovingFromDirection(PED_TYPE_PLAYER1,  diff.Normalized());
                StopPlayerMovingFromDirection(PED_TYPE_PLAYER2, -diff.Normalized());
            }
        }
    };

    if (!IsCoopGameGoingOn()) {
        UpdateSkip();
        Process();
    } else {
        NOTSA_GLOBAL_LOCAL(lastPlayerDistance, 0x96AB24, (float), {});
        const auto dist = DistanceBetweenPoints2D(FindPlayerPed(PED_TYPE_PLAYER1)->GetPosition(), FindPlayerPed(PED_TYPE_PLAYER2)->GetPosition()); // the peds' own positions (0x442B18), not FindPlayerCoors (the vehicle's when driving)

        const auto UpdateTimerAndLastDistance = [&dist] {
            if (IsAPlayerInFocusOn2PlayerGame() && nPrintFocusHelpTimer != 0) {
                nPrintFocusHelpTimer = CTimer::GetTimeInMS() + 30'000;
            }

            lastPlayerDistance = dist;
        };

        if (dist > 100.0f) {
            if (GameState != GAMELOGIC_STATE_MISSION_FAILED) {
                SetMissionFailed();
            }
        } else if (dist > 85.0f && lastPlayerDistance <= 85.0f) {
            CHud::SetHelpMessage(TheText.Get("WRN_2P"), false, false, false); // any further and 2P game will end.
        } else if (dist > MaxPlayerDistance && nPrintFocusHelpCounter < 5) {
            // 0x442BEA: the timer and the counter are updated only when the message is actually shown (now > timer); WRN1_2P re-arms the timer by 15 s, WRN2_2P by 60 s
            const auto now = CTimer::GetTimeInMS();
            if (lastPlayerDistance <= MaxPlayerDistance) {
                if (now > (uint32)nPrintFocusHelpTimer) {
                    CHud::SetHelpMessage(TheText.Get("WRN1_2P"), false, false, false); // distance limit reached
                    nPrintFocusHelpTimer = (int32)(now + 15'000);
                    nPrintFocusHelpCounter++;
                }
            } else if (now > (uint32)nPrintFocusHelpTimer) {
                CHud::SetHelpMessage(TheText.Get("WRN2_2P"), false, false, false); // press SELECT to toggle focus to individual player
                nPrintFocusHelpTimer = (int32)(now + 60'000);
                nPrintFocusHelpCounter++;
            }
        }

        UpdateTimerAndLastDistance();
        Process();
    }
}

// 0x442480
void CGameLogic::UpdateSkip() {
    if (SkipState == SKIP_AVAILABLE && DistanceBetweenPoints2D(FindPlayerCoors(), SkipPosition) < 25.0f ||
        CanPlayerTripSkip() && CTimer::GetTimeInMS() > SkipTimer + 35'000) {
        SkipState = SKIP_NONE;
        return;
    }

    auto player = FindPlayerPed();
    switch (SkipState) {
    case SKIP_AVAILABLE:
    case SKIP_AFTER_MISSION:
        if (!SkipCanBeActivated() || player->GetTaskManager().FindActiveTaskByType(TASK_COMPLEX_LEAVE_CAR)) {
            return;
        }

        // TRIP SKIP
        if (auto pad = CPad::GetPad(PED_TYPE_PLAYER1); pad->IsDPadRightPressed()) {
            SkipState = SKIP_IN_PROGRESS;
            pad->bPlayerSkipsToDestination = true;

            TheCamera.SetFadeColour(0, 0, 0);
            TheCamera.Fade(2.5f, eFadeFlag::FADE_IN);
            SkipTimer = CTimer::m_snTimeInMilliseconds + 3000;
            CMessages::AddBigMessage(TheText.Get("SKIP"), 4500, STYLE_BOTTOM_RIGHT);
        }
        break;

    case SKIP_IN_PROGRESS: {
        if (CTimer::GetTimeInMS() <= SkipTimer) // exe 0x4425CB: cmp + jbe (port: <, ran one tick early)
            return;

        CTimer::Suspend();
        CStreaming::LoadSceneCollision(SkipPosition);
        CStreaming::LoadScene(SkipPosition);
        auto playerDistToSkipPos = DistanceBetweenPoints2D(FindPlayerCoors(), SkipPosition);

        if (auto vehicle = FindPlayerVehicle()) {
            CTheScripts::ClearSpaceForMissionEntity(SkipPosition, vehicle);

            vehicle->Teleport(SkipPosition, false);
            vehicle->SetHeading(DegreesToRadians(SkipHeading));

            if (vehicle->IsBike()) {
                vehicle->AsBike()->PlaceOnRoadProperly();
            } else if (vehicle->IsAutomobile()) {
                vehicle->AsAutomobile()->PlaceOnRoadProperly();
            }

            vehicle->m_vecMoveSpeed = vehicle->GetMatrix().GetForward() * ExeRecip(2.5f); // 0x442705: push 0x3ECCCCCD (0.4f) -> operator*(vec, float), not a division. Make the vehicle appear as it's driving to the point.
            CCamera::GetActiveCamera().m_fHorizontalAngle = (float)X87R(vehicle->GetHeadingExt() - (double)FRAC_PI_2); // 0x442741: GetHeading's FPATAN result is unrounded in ST0, `fsub [0x858FE4]` + fstp round once
        } else {
            CTheScripts::ClearSpaceForMissionEntity(SkipPosition, player);
            player->Teleport(SkipPosition, false);
            player->GetPosition().z = CWorld::FindGroundZForCoord(SkipPosition.x, SkipPosition.y) + 1.0f;
        }
        SkipTimer = CTimer::GetTimeInMS() + 1500;
        CHud::SetMessage(nullptr);
        CTimer::Resume();
        PassTime(NOTSA_FTOL(uint32, playerDistToSkipPos * ExeRecip(20.0f) + 23.0f));

        if (SkipToBeFinishedByScript) {
            SkipState = SKIP_WAITING_SCRIPT;
            CPad::GetPad(PED_TYPE_PLAYER1)->bPlayerSkipsToDestination = false;
        } else {
            TheCamera.SetFadeColour(0, 0, 0);
            TheCamera.Fade(1.5f, eFadeFlag::FADE_OUT);
            SkipState = SKIP_FADING_OUT;
        }
        break;
    }
    case SKIP_FADING_OUT:
        if (CTimer::GetTimeInMS() > SkipTimer) {
            SkipState = SKIP_NONE;
            CPad::GetPad(PED_TYPE_PLAYER1)->bPlayerSkipsToDestination = false;
        }
        break;

    case SKIP_WAITING_SCRIPT:
    default:
        return;
    }
}

// notsa
bool CGameLogic::IsAPlayerInFocusOn2PlayerGame() {
    return n2PlayerPedInFocus == eFocusedPlayer::PLAYER1 || n2PlayerPedInFocus == eFocusedPlayer::PLAYER2;
}

// notsa
CPlayerPed* CGameLogic::GetFocusedPlayerPed() {
    if (!IsAPlayerInFocusOn2PlayerGame()) {
        return nullptr;
    } else {
        return FindPlayerPed((int32)n2PlayerPedInFocus);
    }
}

// notsa
bool CGameLogic::CanPlayerTripSkip() {
    return SkipState == SKIP_AVAILABLE || SkipState == SKIP_AFTER_MISSION;
}

// notsa
void CGameLogic::SetMissionFailed(){
    GameState = GAMELOGIC_STATE_MISSION_FAILED;
    TimeOfLastEvent = CTimer::GetTimeInMS();
}
