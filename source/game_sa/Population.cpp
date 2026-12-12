/*
    Plugin-SDK file
    Authors: GTA Community. See more here
    https://github.com/DK22Pac/plugin-sdk
    Do not delete this comment block. Respect others' work!
*/

#include "StdInc.h"
#include "portable/sh14log.h" // SH14 debug logs (NOTSA_STATEHASH only)
#include "portable/sh18log.h" // SH18 debug logs (NOTSA_STATEHASH only)
#include "portable/sh19log.h"
#include "portable/sh20log.h" // SH24 // SH19 debug logs (NOTSA_STATEHASH only)

#include <numbers>

#include "Population.h"
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#endif
#include "portable/sh13log.h" // SH13 debug logs (NOTSA_STATEHASH only)
#include "portable/statehash.h"
#include "portable/attrlog.h"
#include "CarCtrl.h"
#include "Glass.h"
#include <PedPlacement.h>
#include <Attractors/PedAttractorPedPlacer.h>

#include <TaskTypes/TaskComplexWanderCop.h>
#include <TaskTypes/TaskComplexWanderCriminal.h>
#include <TaskTypes/TaskComplexSunbathe.h>
#include <TaskTypes/TaskSimpleStandStill.h>
#include <TaskTypes/TaskComplexWander.h>
#include <TaskTypes/TaskComplexDie.h>
#include <TaskTypes/TaskComplexKillPedOnFoot.h>
#include <TaskTypes/TaskComplexBeInCouple.h>
#include <TaskTypes/TaskComplexFollowLeaderInFormation.h>
#include <TaskTypes/TaskSimpleHoldEntity.h>

#include <Events/EventSexyPed.h>
#include "Events/EventAcquaintancePedHate.h"

//! Define this to have extra NOTSA_LOG_DEBUG's of CPopulation
#define EXTRA_DEBUG_LOGS

#ifdef EXTRA_DEBUG_LOGS
#define POP_LOG_DEBUG NOTSA_LOG_DEBUG
#else
#define POP_LOG_DEBUG(...)
#endif

namespace AddToPopulationDetail {
CObject* CreateBeachToy(const CVector& pos, int32 toyType);
}

void CPopulation::InjectHooks() {
    RH_ScopedClass(CPopulation);
    RH_ScopedCategoryGlobal();

    RH_ScopedGlobalInstall(FindPedRaceFromName, 0x5B6D40);
    RH_ScopedGlobalInstall(AddToPopulationDetail::CreateBeachToy, 0x6EABA0);

    RH_ScopedGlobalInstall(LoadPedGroups, 0x5BCFE0);
    RH_ScopedGlobalInstall(LoadCarGroups, 0x5BD1A0);

    RH_ScopedGlobalInstall(DoesCarGroupHaveModelId, 0x406F50);
    RH_ScopedGlobalInstall(ManagePed, 0x611FC0);
    RH_ScopedGlobalInstall(FindNumberOfPedsWeCanPlaceOnBenches, 0x612240);
    RH_ScopedGlobalInstall(RemoveAllRandomPeds, 0x6122C0);
    RH_ScopedGlobalInstall(TestRoomForDummyObject, 0x612320);
    RH_ScopedGlobalInstall(TestSafeForRealObject, 0x6123A0);
    RH_ScopedGlobalInstall(AddPed, 0x612710);
    RH_ScopedGlobalInstall(AddDeadPedInFrontOfCar, 0x612CD0);
    RH_ScopedGlobalInstall(ChooseCivilianOccupation, 0x612F90);
    RH_ScopedGlobalInstall(ChooseCivilianCoupleOccupations, 0x613180);
    RH_ScopedGlobalInstall(ChooseCivilianOccupationForVehicle, 0x613260);
    RH_ScopedGlobalInstall(CreateWaitingCoppers, 0x6133F0);
    RH_ScopedGlobalInstall(AddPedInCar, 0x613A00);
    RH_ScopedGlobalInstall(PlaceMallPedsAsStationaryGroup, 0x613CD0);
    RH_ScopedGlobalInstall(PlaceCouple, 0x613D60);
    RH_ScopedGlobalInstall(AddPedAtAttractor, 0x614210);
    RH_ScopedGlobalInstall(FindDistanceToNearestPedOfType, 0x6143E0);
    RH_ScopedGlobalInstall(PickGangCar, 0x614490);
    RH_ScopedGlobalInstall(PickRiotRoadBlockCar, 0x6144B0);
    RH_ScopedGlobalInstall(ConvertToRealObject, 0x614580);
    RH_ScopedGlobalInstall(ConvertToDummyObject, 0x614670);
    RH_ScopedGlobalInstall(AddToPopulation, 0x614720);
    RH_ScopedGlobalInstall(GeneratePedsAtAttractors, 0x615970);
    RH_ScopedGlobalInstall(GeneratePedsAtStartOfGame, 0x615C90);
    RH_ScopedGlobalInstall(ManageObject, 0x615DC0);
    RH_ScopedGlobalInstall(ManageDummy, 0x616000);
    RH_ScopedGlobalInstall(ManageAllPopulation, 0x6160A0);
    RH_ScopedGlobalInstall(ManagePopulation, 0x616190);
    RH_ScopedGlobalInstall(RemovePedsIfThePoolGetsFull, 0x616300);
    RH_ScopedGlobalInstall(ConvertAllObjectsToDummyObjects, 0x616420);
    RH_ScopedGlobalInstall(FindPedMultiplierMotorway, 0x611B80);
    RH_ScopedGlobalInstall(FindCarMultiplierMotorway, 0x611B60);
    RH_ScopedGlobalInstall(IsCorrectTimeOfDayForEffect, 0x611B20);
    RH_ScopedGlobalInstall(RemoveSpecificDriverModelsForCar, 0x6119D0);
    RH_ScopedGlobalInstall(Initialise, 0x610E10);
    RH_ScopedGlobalInstall(Shutdown, 0x610EC0);
    RH_ScopedGlobalInstall(FindDummyDistForModel, 0x610ED0);
    RH_ScopedGlobalInstall(FindPedDensityMultiplierCullZone, 0x610F00);
    RH_ScopedGlobalInstall(RemovePed, 0x610F20);
    RH_ScopedGlobalInstall(ChoosePolicePedOccupation, 0x610F40);
    RH_ScopedGlobalInstall(ArePedStatsCompatible, 0x610F50);
    RH_ScopedGlobalInstall(PedMICanBeCreatedAtAttractor, 0x6110C0);
    RH_ScopedGlobalInstall(PedMICanBeCreatedAtThisAttractor, 0x6110E0);
    RH_ScopedGlobalInstall(PedMICanBeCreatedInInterior, 0x611450);
    RH_ScopedGlobalInstall(IsMale, 0x611470);
    RH_ScopedGlobalInstall(PopulateInterior, 0x616470);
    RH_ScopedGlobalInstall(IsFemale, 0x611490);
    RH_ScopedGlobalInstall(IsSkateable, 0x6114C0);
    RH_ScopedGlobalInstall(ChooseGangOccupation, 0x611550);
    RH_ScopedGlobalInstall(AddExistingPedInCar, 0x611560);
    RH_ScopedGlobalInstall(UpdatePedCount, 0x611570);
    RH_ScopedGlobalInstall(MoveCarsAndPedsOutOfAbandonedZones, 0x6116A0);
    RH_ScopedGlobalInstall(DealWithZoneChange, 0x6116B0);
    RH_ScopedGlobalInstall(PedCreationDistMultiplier, 0x6116C0);
    RH_ScopedGlobalInstall(CanSolicitPlayerOnFoot, 0x611780);
    RH_ScopedGlobalInstall(CanSolicitPlayerInCar, 0x611790);
    RH_ScopedGlobalInstall(CanJeerAtStripper, 0x6117B0);
    RH_ScopedGlobalInstall(PlaceGangMembers, 0x6117D0);
    RH_ScopedGlobalInstall(LoadSpecificDriverModelsForCar, 0x6117F0);
    RH_ScopedGlobalInstall(FindSpecificDriverModelForCar_ToUse, 0x611900);
    RH_ScopedGlobalInstall(IsSecurityGuard, 0x6114B0);
    RH_ScopedGlobalInstall(Update, 0x616650);

    RH_ScopedGlobalOverloadedInstall(IsSunbather, "ModelID", 0x611760, bool(*)(eModelID));
    //RH_ScopedGlobalOverloadedInstall(IsSunbather, "Ped", 0x611760, bool(*)(CPed*));
}

bool CanCameraSeeAPedHere(CVector pos) {
    // 0x612CFF..0x612D7B: sphere radius 2, `sqrt`-ed float distance compared with a strict `>`
    if (TheCamera.IsSphereVisible(pos, 2.f)) {
        const auto playerPos = FindPlayerPed()->GetPosition();
        const x87d dx = static_cast<x87d>(pos.x) - static_cast<x87d>(playerPos.x);
        const x87d dy = static_cast<x87d>(pos.y) - static_cast<x87d>(playerPos.y);
        const auto dist = static_cast<float>(std::sqrt(dx * dx + dy * dy));
        if (static_cast<x87d>(CPopulation::PedCreationDistMultiplier()) * (x87d)42.5 > static_cast<double>(dist)) {
            return true;
        }
    }
    return false;
}

// 0x5B6D40
ePedRace CPopulation::FindPedRaceFromName(const char* modelName) {
    for (size_t i{}; i < 2; i++) {
        switch (toupper(modelName[i])) {
        // NUL is not handled originally: the exe keeps looking at the second character
        case 'B': return RACE_BLACK;
        case 'H': return RACE_HISPANIC;
        case 'O':
        case 'I': return RACE_ORIENTAL;
        case 'W': return RACE_WHITE;
        }
    }
    return RACE_DEFAULT;
}

//! NOTSA - Unified function to read pedgrp.dat/cargrp.dat
void LoadGroup(const char* fileName, auto& outModelsInGroup, auto& outNumOfModelsPerGroup) {
    CFileMgr::ChangeDir("\\DATA\\");
    const auto file = CFileMgr::OpenFile(fileName, "r");
    CFileMgr::ChangeDir("\\");

    POP_LOG_DEBUG("Loading `{}`...", fileName);

    size_t currGrpIdx{}, lineno{1};
    for (;const auto l = CFileLoader::LoadLine(file); lineno++) { // Also replaces `,` with ` ` (space) (Important to know)
        uint16 npeds{};
        size_t nTokens{}; // 0x5BD0C0..0x5BD122: the original counts every token (resolved or not) towards the group capacity (`ebp`), and a line with tokens whose models all failed to resolve still starts a (zero-sized) group (`dl`)
        for (auto begin = l, end = l; *begin; begin = end) {
            begin = CFileLoader::FindFirstNonNullOrWS(begin);
            if (*begin == '#') {
                break;
            }
            end = CFileLoader::FindFirstNullOrWS(begin);
            if (begin == end) {
                break;
            }

#ifdef _DEBUG // See bottom of the outer loop for info
            if (currGrpIdx >= outModelsInGroup.size()) {
                POP_LOG_DEBUG("Data found past-the-end! This would crash the vanilla game! [Line: {}]", lineno);
                break;
            }
#endif

            // Originally this check was at the end of the loop
            // but we want to print a useful error message, so the
            // loop is let to do one more iteration before breaking
            // to see if there are any more models to be added
            if (nTokens >= outModelsInGroup[currGrpIdx].size()) {
                POP_LOG_DEBUG("There are models to be added to the group, but there's no memory! [Group ID: {}; Line: {}]", currGrpIdx, lineno);
                break;
            }
            
            nTokens++;
            char modelName[256]{};
            strncpy_s(modelName, begin, end - begin);
            if (int32 pedModelIdx{ MODEL_INVALID }; CModelInfo::GetModelInfo(modelName, &pedModelIdx)) {
                assert(pedModelIdx != MODEL_PLAYER);
                outModelsInGroup[currGrpIdx][npeds++] = pedModelIdx;
            } else {
                NOTSA_LOG_DEBUG("Model ({}) doesn't exist! [Group ID: {}; Line: {}]", modelName, currGrpIdx, lineno);
            }
        }
        
        if (nTokens == 0) {
            continue; // Blank line
        }

        //POP_LOG_DEBUG("Loaded ({}) models into the group ({})", outNumOfModelsPerGroup[currGrpIdx], currGrpIdx);

        // Only now set this
        outNumOfModelsPerGroup[currGrpIdx] = npeds;

        // Fill the rest (unused slots) with a value
        rng::fill(outModelsInGroup[currGrpIdx] | rng::views::drop(npeds), CPopulation::m_DefaultModelIDForUnusedSlot);
        assert(!notsa::contains(outModelsInGroup[currGrpIdx], 0));

        // Only increment this if it wasn't a blank line
        currGrpIdx++;
#ifndef _DEBUG // In debug mode we let the loop go to check for past-the-end data (and report it)
        if (currGrpIdx == outModelsInGroup.size()) {
            break; // No more data needed - This if kind of a bugfix too, as the original game would just keep going, and if there was anything after the last group it would just corrupt the memory :D
        }
#endif
    };

    if (currGrpIdx == outModelsInGroup.size()) {
        NOTSA_LOG_DEBUG("{} has been loaded successfully! [#Groups Loaded: {}]", fileName, currGrpIdx);
    } else {
        NOTSA_UNREACHABLE("Missing group data in {}! [#Groups Loaded: {}/{}]", fileName, currGrpIdx, outModelsInGroup.size());
    }

    CFileMgr::CloseFile(file);
}

// 0x5BCFE0
void CPopulation::LoadPedGroups() {
    LoadGroup("PEDGRP.DAT", m_PedGroups, m_nNumPedsInGroup);
}

// 0x5BD1A0
void CPopulation::LoadCarGroups() {
    LoadGroup("CARGRP.DAT", m_CarGroups, m_nNumCarsInGroup);
}

// 0x610E10
void CPopulation::Initialise() {
    SH13_POPSCOPE("CPopulation::Initialise");
    ms_nNumCivMale = 0;
    ms_nNumCivFemale = 0;
    ms_nNumCop = 0;
    ms_nNumEmergency = 0;
    rng::fill(ms_nNumGang, 0);
    ms_nTotalCarPassengerPeds = 0;
    ms_nTotalCivPeds = 0;
    ms_nTotalGangPeds = 0;
    ms_nTotalPeds = 0;
    ms_nTotalMissionPeds = 0;
    SH24_CD("Population::Initialise", (int)m_CountDownToPedsAtStart, 5);
    m_CountDownToPedsAtStart = 5;
    bZoneChangeHasHappened = 0;
    PedDensityMultiplier = 1.0f;
    m_AllRandomPedsThisType = -1;
    MaxNumberOfPedsInUse = 25;
    NumberOfPedsInUseInterior = 40;
    bInPoliceStation = 0;
    m_bDontCreateRandomGangMembers = 0;
    m_bOnlyCreateRandomGangMembers = 0;
    m_bDontCreateRandomCops = 0;
    m_bMoreCarsAndFewerPeds = 0;
    LoadPedGroups();
    LoadCarGroups();
}

// 0x610EC0
void CPopulation::Shutdown() {
    /* nop */
}

// 0x610ED0
float CPopulation::FindDummyDistForModel(eModelID modelIndex) {
    return (modelIndex == ModelIndices::MI_SAMSITE || modelIndex == ModelIndices::MI_SAMSITE2)
        ? 750.f
        : 80.f;
}

// 0x610F00
float CPopulation::FindPedDensityMultiplierCullZone() {
    return CCullZones::FewerPeds()
        ? 0.6f
        : 1.f;
}

// 0x610F20
void CPopulation::RemovePed(CPed* ped) {
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog64Tm(ped, "RemovePed"); // BOOTLOG64 (log only)
    notsa::rr::BootLogIgeqPed("RemovePed", ped); // BOOTLOG154 (log only)
#endif
    CWorld::Remove(ped);
    delete ped;
}

// 0x610F40
eModelID CPopulation::ChoosePolicePedOccupation() {
    SH14_CAR("ChoosePolicePedOccupation", "-");
    return (eModelID)COP_TYPE_CITYCOP; // See CCopPed::GetPedModelForCopType
}

// 0x610F50
bool CPopulation::ArePedStatsCompatible(ePedStats st1, ePedStats st2) {
    // 0x610F50: BOTH stats are checked against the "never paired" set (a stat of that set makes the answer false whichever argument it is) before the old guy/girl rule
    const auto IsNeverPaired = [](ePedStats stype) {
        switch (stype) {
        case ePedStats::PLAYER:
        case ePedStats::COP:
        case ePedStats::MEDIC:
        case ePedStats::FIREMAN:
        case ePedStats::GANG1:
        case ePedStats::GANG2:
        case ePedStats::GANG3:
        case ePedStats::GANG4:
        case ePedStats::GANG5:
        case ePedStats::GANG6:
        case ePedStats::GANG7:
        case ePedStats::TRAMP_MALE:
        case ePedStats::TRAMP_FEMALE:
        case ePedStats::TOURIST:
        case ePedStats::PROSTITUTE:
        case ePedStats::CRIMINAL:
        case ePedStats::BUSKER:
        case ePedStats::TAXIDRIVER:
        case ePedStats::PSYCHO:
        case ePedStats::STEWARD:
        case ePedStats::SPORTSFAN:
        case ePedStats::SHOPPER:
        case ePedStats::OLDSHOPPER:
        case ePedStats::BEACH_GUY:
        case ePedStats::BEACH_GIRL:
        case ePedStats::SKATER:
        case ePedStats::STD_MISSION:
        case ePedStats::COWARD:
            return true;
        }
        return false;
    };
    if (IsNeverPaired(st1) || IsNeverPaired(st2)) {
        return false;
    }
    const auto IsOldGuyOrGirl = [](ePedStats st) {
        switch (st) {
        case ePedStats::OLD_GUY:
        case ePedStats::OLD_GIRL:
            return true;
        }
        return false;
    };
    return !IsOldGuyOrGirl(st1) || IsOldGuyOrGirl(st2);
}

// 0x6110C0
bool CPopulation::PedMICanBeCreatedAtAttractor(eModelID modelIndex) {
    switch (CModelInfo::GetPedModelInfo(modelIndex)->GetPedType()) {
    case PED_TYPE_DEALER:
    case PED_TYPE_MEDIC:
    case PED_TYPE_FIREMAN:
    case PED_TYPE_CRIMINAL:
    case PED_TYPE_BUM:
    case PED_TYPE_PROSTITUTE:
        return false;
    }
    return true;
}

// 0x6110E0
bool CPopulation::PedMICanBeCreatedAtThisAttractor(eModelID modelId, const char* attrName) {
    if (!attrName) {
        return true;
    }

    const auto NameIsAnyOf = [&](auto... anyOfValues) {
        return (... || (_stricmp(attrName, anyOfValues) == 0));
    };

    const auto pedType = CModelInfo::GetPedModelInfo(modelId)->GetPedType();

    if (NameIsAnyOf("COPSIT", "COPLOOK", "BROWSE")) {
        return pedType == PED_TYPE_COP;
    }

    if (pedType == PED_TYPE_COP) {
        return false;
    }

    if (NameIsAnyOf("DANCER")) {
        switch (modelId) {
        case MODEL_BFYRI:
        case MODEL_BMYRI:
        case MODEL_BMYST:
        case MODEL_HFYRI:
        case MODEL_HMYRI:
        case MODEL_OFYST:
        case MODEL_OMOST:
        case MODEL_OMYRI:
        case MODEL_OMYST:
        case MODEL_WFYRI:
        case MODEL_WFYST:
        case MODEL_WMYRI:
        case MODEL_WMYST:
            return true;
        }
        return false;
    }

    if (NameIsAnyOf("BARGUY", "PEDROUL", "PEDCARD", "PEDSLOT")) {
        switch (modelId) {
        case MODEL_WMYCON:
        case MODEL_HMOGAR:
        case MODEL_WMYMECH:
        case MODEL_SBFYST:
        case MODEL_WMYSGRD:
        case MODEL_SWMYHP1:
        case MODEL_SWMYHP2:
        case MODEL_SWMOTR1:
        case MODEL_SBMOTR2SBMOTR2:
        case MODEL_SWMOTR2:
        case MODEL_SBMYTR3:
        case MODEL_SWMOTR3:
        case MODEL_SBMYST:
        case MODEL_WMYCONB:
        case MODEL_SOMYST:
        case MODEL_SBFOST:
        case MODEL_SOFOST:
        case MODEL_SOFYST:
        case MODEL_SOMOST:
        case MODEL_SWMOTR5:
        case MODEL_SWFOST:
        case MODEL_SWFYST:
        case MODEL_SWMOST:
        case MODEL_SWMOTR4:
            return false; // TODO/BUG: Is this correct? Shouldn't it return true?
        }
        return true;
    }

    if (NameIsAnyOf("STRIPW")) {
        switch (modelId) {
        case MODEL_VWFYST1:
        case MODEL_VBFYST2:
        case MODEL_VHFYST3:
        case MODEL_SBFYSTR:
        case MODEL_SWFYSTR:
            return true;
        }
        return false;
    }

    if (NameIsAnyOf("STRIPM")) {
        return pedType != PED_TYPE_CIVFEMALE; // 0x611213: `setne`
    }

    // 0x6111F0: every other script name (the `jne 0x611174` after the STRIPM compare) accepts the model
    return true;
}

// 0x611450
bool CPopulation::PedMICanBeCreatedInInterior(eModelID modelIndex) {
    switch (CModelInfo::GetPedModelInfo(modelIndex)->GetPedType()) {
    case PED_TYPE_COP:
    case PED_TYPE_GANG1:
    case PED_TYPE_GANG2:
    case PED_TYPE_GANG3:
    case PED_TYPE_GANG4:
    case PED_TYPE_GANG5:
    case PED_TYPE_GANG6:
    case PED_TYPE_GANG7:
    case PED_TYPE_GANG8:
    case PED_TYPE_GANG9:
    case PED_TYPE_GANG10:
    case PED_TYPE_DEALER:
    case PED_TYPE_MEDIC:
    case PED_TYPE_FIREMAN:
    case PED_TYPE_CRIMINAL:
    case PED_TYPE_BUM:
    case PED_TYPE_PROSTITUTE:
        return false;
    }
    return true;
}

// 0x611470
bool CPopulation::IsMale(eModelID modelIndex) {
    return CModelInfo::GetPedModelInfo(modelIndex)->GetPedType() == PED_TYPE_CIVMALE;
}

// 0x611490
bool CPopulation::IsFemale(eModelID modelIndex) {
    return CModelInfo::GetPedModelInfo(modelIndex)->GetPedType() == PED_TYPE_CIVFEMALE;
}

// 0x6114B0
bool CPopulation::IsSecurityGuard(ePedType pedType) {
    return false;
}

// 0x6114C0
bool CPopulation::IsSkateable(const CVector& point) {
    CColPoint cp{};
    CEntity* hitEntity{};
    CWorld::ProcessVerticalLine(point + CVector{ 0.f, 0.f, 2.f }, point.z - 2.f, cp, hitEntity, true);
    return hitEntity && g_surfaceInfos.IsSkateable(cp.m_nSurfaceTypeB);
}

// 0x611550
eModelID CPopulation::ChooseGangOccupation(eGangID gangId) {
    SH14_CAR("ChooseGangOccupation", "gang=%d", (int)gangId);
    const auto shG0 = SH19_RC();
    const auto shGm = CGangs::ChooseGangPedModel(gangId);
    SH19_ROW("G:ChooseGangOccupation", "gang=%d model=%d r0=%llu r1=%llu", (int)gangId, (int)shGm, shG0, SH19_RC());
    return shGm;
}

// 0x611560 (Unused)
CPed* CPopulation::AddExistingPedInCar(CPed* ped, CVehicle* vehicle) {
    return ped; // 0x611560: mov eax, [esp+4]; ret (does nothing, at least not what the name suggests; no caller in the game)
}

// 0x611570
void CPopulation::UpdatePedCount(CPed* ped, bool pedAddedOrRemoved) {
    SH13_POPSCOPE("CPopulation::UpdatePedCount");
    if (pedAddedOrRemoved != ped->bHasBeenAddedToPopulation) {
        return;
    }

    ped->bHasBeenAddedToPopulation = !pedAddedOrRemoved;

    const auto DoOp = [&](auto& value) {
        if (pedAddedOrRemoved) {
            value--;
        } else {
            value++;
        }
    };

    switch (ped->m_nPedType) {
    case PED_TYPE_CIVMALE:
    case PED_TYPE_CRIMINAL:
        DoOp(ms_nNumCivMale);
        break;
    case PED_TYPE_CIVFEMALE:
    case PED_TYPE_PROSTITUTE:
        DoOp(ms_nNumCivFemale);
        break;
    case PED_TYPE_COP:
        DoOp(ms_nNumCop);
        break;
    case PED_TYPE_GANG1:
    case PED_TYPE_GANG2:
    case PED_TYPE_GANG3:
    case PED_TYPE_GANG4:
    case PED_TYPE_GANG5:
    case PED_TYPE_GANG6:
    case PED_TYPE_GANG7:
    case PED_TYPE_GANG8:
    case PED_TYPE_GANG9:
    case PED_TYPE_GANG10:
        // 0x6115C8 / 0x611615: `inc/dec [type*4 + 0xC0EC20]` = ms_nNumGang (0xC0EC3C) indexed by (type - GANG1). The old port indexed the array by the raw ped type here
        // (a mis-read of the exe's biased base address): bucket 1 (Grove, type 8) was counted in bucket 8 and the types >= 10 ran off the array.
        DoOp(ms_nNumGang[ped->m_nPedType - PED_TYPE_GANG1]);
        break;
    case PED_TYPE_DEALER:
        DoOp(ms_nNumDealers);
        break;
    case PED_TYPE_MEDIC:
    case PED_TYPE_FIREMAN:
        DoOp(ms_nNumEmergency);
        break;
    }
}

// 0x6116A0
void CPopulation::MoveCarsAndPedsOutOfAbandonedZones() {
    /* nop */
}

// 0x6116B0
void CPopulation::DealWithZoneChange(eLevelName arg0, eLevelName arg1, bool arg2) {
    /* nop */
}

// 0x6116C0
float CPopulation::PedCreationDistMultiplier() {
    if (const auto veh = FindPlayerVehicle()) {
        return std::clamp(veh->m_vecMoveSpeed.Magnitude2D() - 0.1f + 1.f, 1.f, 1.5f);
    }
    return 1.f;
}

// 0x611760
bool CPopulation::IsSunbather(eModelID modelIndex) {
    switch (CModelInfo::GetPedModelInfo(modelIndex)->GetPedStatType()) {
    case ePedStats::BEACH_GUY:
    case ePedStats::BEACH_GIRL:
        return true;
    }
    return false;
}

bool CPopulation::IsSunbather(CPed* ped) {
    return IsSunbather(ped->GetModelId());
}

// 0x611780
bool CPopulation::CanSolicitPlayerOnFoot(eModelID modelIndex) {
    return false;
}

// 0x611790
bool CPopulation::CanSolicitPlayerInCar(eModelID modelIndex) {
    return CModelInfo::GetPedModelInfo(modelIndex)->GetPedType() == PED_TYPE_PROSTITUTE;
}

// 0x6117B0
bool CPopulation::CanJeerAtStripper(eModelID modelIndex) {
    return CModelInfo::GetPedModelInfo(modelIndex)->GetPedType() == PED_TYPE_CIVMALE;
}

// 0x6117D0
void CPopulation::PlaceGangMembers(ePedType pedType, uint32 numOfPeds, const CVector& posn) {
    CPedGroupPlacer{}.PlaceGroup(pedType, numOfPeds, posn, ePedGroupDefaultTaskAllocatorType::RANDOM);
}

//! NOTSA - Helper
void ProcessPossibleDriverModelsOfCar(eModelID carModelIndex, auto&& ProcessModel) {
    if (carModelIndex == MODEL_FREEWAY) {
        ProcessModel(MODEL_BIKERA);
        ProcessModel(MODEL_BIKERB);
    } else {
        const auto model = [&] {
            switch (carModelIndex) {
            case MODEL_STRETCH:     return MODEL_WMYCH;
            case MODEL_TAXI:
            case MODEL_CABBIE:      return (eModelID)(CStreaming::GetDefaultCabDriverModel());
            case MODEL_MRWHOOP:     return MODEL_WMOICE;
            case MODEL_SECURICA:    return MODEL_WMYSGRD;
            case MODEL_PIZZABOY:    return MODEL_WMYPIZZ;
            case MODEL_FREEWAY:     return MODEL_BIKERA;
            case MODEL_BMX:         return MODEL_WMYBMX;
            default:                return MODEL_INVALID;
        }}();
        if (model != MODEL_INVALID) {
            ProcessModel(model);
        }
    }
}

// 0x6117F0
void CPopulation::LoadSpecificDriverModelsForCar(eModelID carModelIndex) {
    ProcessPossibleDriverModelsOfCar(carModelIndex, [&](eModelID model) {
        CStreaming::RequestModel(model, STREAMING_KEEP_IN_MEMORY | STREAMING_GAME_REQUIRED);
    });
}

// 0x6119D0
void CPopulation::RemoveSpecificDriverModelsForCar(eModelID carModelIndex) {
    ProcessPossibleDriverModelsOfCar(carModelIndex, CStreaming::SetModelAndItsTxdDeletable);
}

// 0x611900
eModelID CPopulation::FindSpecificDriverModelForCar_ToUse(eModelID carModelIndex) {
    switch (carModelIndex) {
    case MODEL_STRETCH:  return MODEL_WMYCH;
    case MODEL_TAXI:
    case MODEL_CABBIE:   return (eModelID)(CStreaming::GetDefaultCabDriverModel());
    case MODEL_MRWHOOP:  return MODEL_WMOICE;
    case MODEL_SECURICA: return MODEL_WMYSGRD;
    case MODEL_PIZZABOY: return MODEL_WMYPIZZ;
    case MODEL_BMX:      return MODEL_WMYBMX;
    case MODEL_FREEWAY: {
        switch (CGeneral::GetRandomNumberInRange(0, 3)) {
        case 0:  return MODEL_BIKERA;
        case 1:  return MODEL_BIKERB;
        default: return MODEL_INVALID;
        }
    }
    }
    return MODEL_INVALID;
}

// 0x611B20
bool CPopulation::IsCorrectTimeOfDayForEffect(const C2dEffectPedAttractor& fx) {
    // Exe: only ATM(0), SEAT(1), STOP(2) and PARK(8) are daytime-only; every other value (incl. PIZZA..SCRIPTED, STEP and out-of-range bytes) is always fine
    switch ((uint8)fx.m_nAttractorType) {
    case PED_ATTRACTOR_ATM:
    case PED_ATTRACTOR_SEAT:
    case PED_ATTRACTOR_STOP:
    case PED_ATTRACTOR_PARK:
        return CClock::GetIsTimeInRange(9, 20); // 9 is correct, because the function uses `>=` not `>`
    }
    return true;
}

// 0x611B60
float CPopulation::FindCarMultiplierMotorway() {
    return m_bMoreCarsAndFewerPeds
        ? 1.7f
        : 1.f;
}

// 0x611B80
float CPopulation::FindPedMultiplierMotorway() {
    return 1.f;
}

// 0x611FC0
void CPopulation::ManagePed(CPed* ped, const CVector& playerPosn) {
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog66Mp(ped, "E", 0.0f); // BOOTLOG66 (log only, pure reads)
#endif
    if (ped->IsPlayer()) {
        return;
    }

    if (!ped->CanBeDeleted()) {
        return;
    }

    if (ped->bInVehicle) {
        return;
    }

    if (ped->m_pAttachedTo && ped->m_pAttachedTo->GetIsTypeVehicle()) {
        return;
    }

    // If pead is dead, possibly fade them out
    if (ped->IsStateDead()) {
        const auto delta = (int32)(CTimer::GetTimeInMS() - (uint32)ped->m_nDeathTimeMS); // 0x61201D: signed compare (`jg`)
        if (   delta > 30'000
            || CDarkel::FrenzyOnGoing() && delta > 15'000
            || CGangWars::GangWarFightingGoingOn() && delta > 8'000
        ) {
            ped->bFadeOut = true;
        }
    }

    // If we've faded the ped completely out, remove it
    if (ped->bFadeOut && CVisibilityPlugins::GetClumpAlpha(ped->GetRpClump()) == 0) {
        RemovePed(ped);
        return;
    }

    const auto pedsRemovalDist = [&] {
        const auto GetDist = [&] {
            return (ped->GetPosition() - playerPosn).Magnitude2D() * ped->m_fRemovalDistMultiplier;
        };
        if (IsPedTypeGang(ped->m_nPedType)) {
            return GetDist() - 30.f;
        } else if (ped->bDeadPedInFrontOfCar && ped->m_VehDeadInFrontOf) { // Never true, because `field_590` is always 0
            return 0.f;
        } else {
            return GetDist();
        }
    }(); // exe 0x6120F2-0x61214F: NOT divided; the thresholds are scaled by PedCreationDistMultiplier() instead
    const x87d creationMult = PedCreationDistMultiplier();
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog66Mp(ped, "D", pedsRemovalDist); // BOOTLOG66 (log only, pure reads)
#endif

    // exe compares `mult * camMult * 65` (always) and, when !bCullExtraFarAway, `mult * camMult * 54.5` against the distance with a STRICT `threshold < dist` (fcomp + `test ah,5 / jnp`)
    if ((creationMult * TheCamera.m_fGenerationDistMultiplier * 65.f < (x87d)pedsRemovalDist) || (!ped->bCullExtraFarAway && creationMult * TheCamera.m_fGenerationDistMultiplier * 54.5f < (x87d)pedsRemovalDist)) {
        if (ped->GetIsOnScreen()) {
            ped->bFadeOut = true;
        } else {
            RemovePed(ped);
        }
    } else if (!(creationMult * 25.f < (x87d)pedsRemovalDist) || ped->GetIsOnScreen()) { // 0x61213B: `jp` taken for threshold >= dist or NaN. From here on I did some truth table magic, and was able to remove some of the redudant code (So some of the code is missing)
        ped->m_nTimeTillWeNeedThisPed = CTimer::GetTimeInMS() + (ped->m_nPedType == PED_TYPE_COP ? 10'000 : 4'000);
    } else if (CTimer::GetTimeInMS() > ped->m_nTimeTillWeNeedThisPed) { // Ped not needed anymore
        const auto& activeCam = TheCamera.GetActiveCamera();
        switch (activeCam.m_nMode) {
        case MODE_SNIPER:
        case MODE_SNIPER_RUNABOUT:
        case MODE_CAMERA:
            return;
        }
        if (activeCam.m_bLookingLeft || activeCam.m_bLookingRight || activeCam.m_bLookingBehind) {
            return;
        }
        RemovePed(ped);
    }
}

// 0x612240
int32 CPopulation::FindNumberOfPedsWeCanPlaceOnBenches() {
    // 0x612247: `(Max < NumOther) ? Max : NumOther` is TRUNCATED (_ftol, not floor: differs for negative values), then * PedDensityMultiplier * cull zone multiplier, truncated again
    const float maxPeds = (float)(int32)MaxNumberOfPedsInUse;
    const float lim     = (maxPeds < CPopCycle::m_NumOther_Peds) ? maxPeds : CPopCycle::m_NumOther_Peds;
    const int32 base = CGame::CanSeeOutSideFromCurrArea()
        ? NOTSA_FTOL(int32, (x87d)NOTSA_FTOL(int32, lim) * PedDensityMultiplier * FindPedDensityMultiplierCullZone())
        : (int32)(NumberOfPedsInUseInterior);
    return base - (int32)(ms_nNumCivMale) - (int32)(ms_nNumCivFemale) + 2;
}

// 0x6122C0
void CPopulation::RemoveAllRandomPeds() {
    for (auto& ped : NOTSA_EXE_OR(GetPedPool()->GetAllValidReverse(), GetPedPool()->GetAllValid())) {
        if (ped.CanBeDeleted()) {
            RemovePed(&ped);
        }
    }
}

// 0x612320
bool CPopulation::TestRoomForDummyObject(CObject* object) {
    int16 ncolliding{};
    CWorld::FindObjectsKindaColliding(
        object->GetBoundCentre(),
        object->GetModelInfo()->GetColModel()->GetBoundRadius(),
        false,
        &ncolliding,
        2,              // TODO: Why 2?
        nullptr,
        false,
        true,
        true,
        false,
        false
    );
    return ncolliding == 0;
}

// 0x6123A0
bool CPopulation::TestSafeForRealObject(CDummyObject* obj) {
    const auto objCM     = obj->GetColModel();
    const auto objRadius = objCM->GetBoundRadius();
    const auto& objPos   = obj->GetPosition(); // The sector range is built around the object's POSITION (0x6123C4..0x612590), not its bound centre
    const auto objCentre = obj->GetBoundCentre();

    // Sector index = floor((pos -+ radius) * 0.02 + 60) clamped to [0, 120] (0x858B38 / 0x858B34)
    const auto ToSector = [](float v) { return (int32)std::floor((double)(v * 0.02f + 60.f)); };
    const auto minX = std::max(ToSector(objPos.x - objRadius), 0);
    const auto minY = std::max(ToSector(objPos.y - objRadius), 0);
    const auto maxX = std::min(ToSector(objPos.x + objRadius), 120);
    const auto maxY = std::min(ToSector(objPos.y + objRadius), 120);

    for (auto y = minY; y <= maxY; ++y) {
        for (auto x = minX; x <= maxX; ++x) {
            for (auto* const entity : CWorld::GetRepeatSector(x, y).Vehicles) {
                // NOTE: The original neither increments the scan code here, nor does it skip this for entities it has seen
                if (entity->GetScanCode() == CWorld::ms_nCurrentScanCode) { // 0x612623
                    continue;
                }
                if (!entity->GetIsTouching(objCentre, objRadius)) { // 0x612643
                    continue;
                }
                entity->SetScanCode(CWorld::ms_nCurrentScanCode);
                auto& entityMat = entity->GetMatrix(); // 0x61264C: allocated on demand, the entity's first, then the object's
                auto& objMat    = obj->GetMatrix();
                if (CCollision::ProcessColModels(
                    objMat, *objCM,
                    entityMat, *entity->GetColModel(),
                    CWorld::m_aTempColPts,
                    nullptr,
                    nullptr,
                    false
                ) > 0) {
                    return false;
                }
            }
        }
    }
    return true;
}

// 0x612710
CPed* CPopulation::AddPed(ePedType pedType, eModelID modelIndex, const CVector& createAtPos, bool makeWander) {
    const auto GiveAndSetPedWeapon = [](CPed* ped, eWeaponType wtype, uint32 ammo = 25001) { // 0x612970
        ped->GiveDelayedWeapon(wtype, ammo);
        ped->SetCurrentWeapon(wtype);
    };

    // Create the ped
    const auto ped = [&]() -> CPed* {
        switch (pedType) {
        case PED_TYPE_CIVMALE:
        case PED_TYPE_CIVFEMALE: { // 0x61274E
            const auto ped = new CCivilianPed(pedType, modelIndex);

            if (CCheat::IsAnyActive({ CHEAT_EVERYONE_ARMED, CHEAT_PEDS_ATTACK_OTHER_WITH_GOLFCLUB })) {
                constexpr eWeaponType CHEAT_WEAPONS[]{ WEAPON_PISTOL, WEAPON_BASEBALLBAT, WEAPON_SHOTGUN, WEAPON_M4, WEAPON_RLAUNCHER };
                GiveAndSetPedWeapon(ped, CHEAT_WEAPONS[rand() % 5]); // 0x612797: `rand() % 5` (idiv), not the 0..1 scaled GetRandomNumberInRange
            }

            return ped;
        }
        case PED_TYPE_GANG1:
        case PED_TYPE_GANG2:
        case PED_TYPE_GANG3:
        case PED_TYPE_GANG4:
        case PED_TYPE_GANG5:
        case PED_TYPE_GANG6:
        case PED_TYPE_GANG7:
        case PED_TYPE_GANG8:
        case PED_TYPE_GANG9:
        case PED_TYPE_GANG10: { // 0x6128C4
            const auto ped = new CCivilianPed(pedType, modelIndex);

            if (CCheat::IsActive(CHEAT_NINJA_THEME) && pedType == PED_TYPE_GANG7) {
                GiveAndSetPedWeapon(ped, WEAPON_KATANA);
            } else if (CGeneral::GetRandomNumberInRange(0, 100) < 33) { // 0x61290C: int version, `>= 33` skips
                // 0x612921: second int roll, thresholds 33 / 66 (3 weapons) or 50 (2 weapons)
                const auto& weapons = CGangs::Gang[GetGangOfPedType(pedType)].m_nGangWeapons;
                const auto  roll    = CGeneral::GetRandomNumberInRange(0, 100);
                eWeaponType wtype;
                if (weapons[2] != WEAPON_UNARMED) {
                    wtype = roll < 33 ? weapons[0] : roll < 66 ? weapons[1] : weapons[2];
                } else {
                    wtype = (weapons[1] != WEAPON_UNARMED && roll >= 50) ? weapons[1] : weapons[0];
                }
                if (wtype != WEAPON_UNARMED) {
                    GiveAndSetPedWeapon(ped, wtype);
                }
            }

            return ped;
        }
        case PED_TYPE_DEALER:
        case PED_TYPE_CRIMINAL:
        case PED_TYPE_PROSTITUTE:
        case PED_TYPE_SPECIAL:
        case PED_TYPE_MISSION1:
        case PED_TYPE_MISSION2:
        case PED_TYPE_MISSION3:
        case PED_TYPE_MISSION4:
        case PED_TYPE_MISSION5:
        case PED_TYPE_MISSION6:
        case PED_TYPE_MISSION7:
        case PED_TYPE_MISSION8: // 0x612992
            return new CCivilianPed(pedType, modelIndex);
        case PED_TYPE_MEDIC: // 0x612848
        case PED_TYPE_FIREMAN: // 0x612886
            return new CEmergencyPed(pedType, modelIndex);
        case PED_TYPE_COP: // 0x61280C
            return new CCopPed(modelIndex);
        default:
            NOTSA_UNREACHABLE_RET(nullptr);
        }
    }();

    // 0x6129D9

    ped->SetPosn(createAtPos);
    ped->SetOrientation(0.f, 0.f, 0.f);

    CWorld::Add(ped);

    if (!makeWander) {
        return ped;
    }

    auto& tmgr = ped->GetTaskManager();

    // Set it's default tasks
    if (pedType == PED_TYPE_COP) {
        tmgr.SetTask(
            CTaskComplexWander::GetWanderTaskByPedType(ped),
            TASK_PRIMARY_PRIMARY
        );
        tmgr.SetTask(
            new CTaskSimpleStandStill{ 0, true },
            TASK_PRIMARY_DEFAULT
        );
    } else {
        tmgr.SetTask(
            CTaskComplexWander::GetWanderTaskByPedType(ped),
            TASK_PRIMARY_DEFAULT
        );
    }

    if (CCheat::IsActive(CHEAT_SLUT_MAGNET) && pedType == PED_TYPE_PROSTITUTE) {
        ped->GetEventGroup().Add(CEventSexyPed{ FindPlayerPed(), TASK_COMPLEX_GANG_HASSLE_PED });
        GiveAndSetPedWeapon(ped, CGeneral::RandomChoiceFromList({ WEAPON_DILDO1, WEAPON_DILDO2, WEAPON_VIBE1, WEAPON_VIBE2 }), 0); // 0x612B3F: ammo 0
    }

    if (CCheat::IsActive(CHEAT_PEDS_ATTACK_OTHER_WITH_GOLFCLUB)) {
        // 0x612B5E: the closest other ped of the whole pool (any distance), pool walked in reverse, strict `<`
        CPed* closest{};
        float closestDistSq{};
        for (auto& other : GetPedPool()->GetAllValidReverse()) {
            if (&other == ped) {
                continue;
            }
            const auto d = other.GetPosition() - ped->GetPosition();
            const auto distSq = d.x * d.x + d.y * d.y + d.z * d.z;
            if (!closest || distSq < closestDistSq) {
                closest       = &other;
                closestDistSq = distSq;
            }
        }
        if (closest) {
            ped->GetEventGroup().Add(CEventAcquaintancePedHate{ closest, TASK_COMPLEX_KILL_PED_ON_FOOT });
        }
    }

    return ped;
}

// 0x612CD0 - Unused
CPed* CPopulation::AddDeadPedInFrontOfCar(const CVector& createPedAt, CVehicle* vehicle) {
    if (CanCameraSeeAPedHere(createPedAt)) {
        return nullptr;
    }

    bool bGroundHit{};
    const auto groundZ = std::max(CWorld::FindGroundZFor3DCoord(CVector{ createPedAt, createPedAt.z + 1.f }, &bGroundHit, nullptr) + 1.f, createPedAt.z);
    if (!bGroundHit) {
        return nullptr;
    }

    if (!CModelInfo::GetModelInfo(MODEL_MALE01)->GetRwObject()) {
        NOTSA_LOG_DEBUG("Didn't create ped, because `MODEL_MALE01` has no RW object!");
        return nullptr;
    }

    const auto ped = AddPed(PED_TYPE_CIVMALE, MODEL_MALE01, CVector{ createPedAt, groundZ }, false);

    ped->GetEventGroup().Add(
        CEventScriptCommand{
            TASK_PRIMARY_DEFAULT,
            new CTaskComplexDie{ WEAPON_UNARMED, ANIM_GROUP_DEFAULT, ANIM_ID_KO_SHOT_FRONT_0}
        }
    );

    ped->m_nMoneyCount = 0;
    ped->bDeadPedInFrontOfCar = true;
    CEntity::ChangeEntityReference(ped->m_VehDeadInFrontOf, vehicle);

    // Check if it's colliding with anything...
    if (   !CPedPlacement::IsPositionClearForPed(createPedAt, 2.f, {vehicle, ped})
        || CCollision::ProcessColModels(ped->GetMatrix(), *ped->GetColModel(), vehicle->GetMatrix(), *vehicle->GetColModel(), CWorld::m_aTempColPts, nullptr, nullptr, false) > 0
    ) {
        RemovePed(ped);
        return nullptr;
    }

    CVisibilityPlugins::SetClumpAlpha(ped->GetRpClump(), 0);

    return ped;
}

// 0x612F90
eModelID CPopulation::ChooseCivilianOccupation(
    bool         mustBeMale,
    bool         mustBeFemale,
    AssocGroupId mustUseThisAnimGroup,
    eModelID     mustNotBeThisModel,
    ePedStats    mustBeCompatibleWithThisPedStat,
    bool         bOnlyOnFoots,
    bool         doTestForUsedOccupations,
    bool         isAtAttractor,
    const char*  attractorScriptName
) {
    SH14_CAR("ChooseCivilianOccupation", "male=%d female=%d animGroup=%d notModel=%d stat=%d onFoot=%d testUsed=%d atAttractor=%d", (int)mustBeMale, (int)mustBeFemale, (int)mustUseThisAnimGroup, (int)mustNotBeThisModel, (int)mustBeCompatibleWithThisPedStat, (int)bOnlyOnFoots, (int)doTestForUsedOccupations, (int)isAtAttractor);
    SH19_ROW("C:enter", "male=%d female=%d animGroup=%d notModel=%d stat=%d onFoot=%d testUsed=%d atAttractor=%d script=%s canSeeOutside=%d interiorPeds=%u rain=%.9g numPedsLoaded=%d", (int)mustBeMale, (int)mustBeFemale, (int)mustUseThisAnimGroup, (int)mustNotBeThisModel, (int)mustBeCompatibleWithThisPedStat, (int)bOnlyOnFoots, (int)doTestForUsedOccupations, (int)isAtAttractor, attractorScriptName ? attractorScriptName : "-", (int)CGame::CanSeeOutSideFromCurrArea(), (unsigned)NumberOfPedsInUseInterior, (double)CWeather::Rain, (int)CStreaming::ms_numPedsLoaded);
    // 0x612F90: number of passes. Pass `p` only accepts models with exactly `p` references, i.e. the least used loaded ped models come first
    // (3 passes (5 inside with many peds) when testing for used occupations, 7 otherwise)
    size_t numPasses = 3;
    if (!CGame::CanSeeOutSideFromCurrArea() && NumberOfPedsInUseInterior > 20) {
        numPasses = 5;
    }
    if (!doTestForUsedOccupations) {
        numPasses = 7;
    }

    SH19_ROW("C:passes", "numPasses=%d", (int)numPasses);
    for (size_t pass{}; pass < numPasses; pass++) {
        for (const auto modelId : CStreaming::ms_pedsLoaded) {
            if (modelId < 0) { // 0x612FF4: signed test
                SH19_ROW("C:cand", "pass=%d model=%d REJECT=%s", (int)pass, (int)modelId, "slot_empty");
                continue;
            }
            if (!CStreaming::IsModelLoaded(modelId)) { // So why the fuck is it in the `ms_pedsLoaded` array if it's not loaded?
                SH19_ROW("C:cand", "pass=%d model=%d REJECT=%s", (int)pass, (int)modelId, "not_loaded");
                continue;
            }
            const auto mi = CModelInfo::GetPedModelInfo(modelId);
            if ((int16)mi->m_nRefCount != (int32)pass) { // 0x613012: signed word compare against the pass counter
                SH19_ROW("C:cand", "pass=%d model=%d ref=%d pedType=%d animType=%d stat=%d carsMask=0x%x REJECT=%s", (int)pass, (int)modelId, (int)(int16)mi->m_nRefCount, (int)mi->GetPedType(), (int)mi->m_nAnimType, (int)mi->GetPedStatType(), (unsigned)mi->m_nCarsCanDriveMask, "refcount");
                continue;
            }
            if (mustNotBeThisModel == modelId) {
                SH19_ROW("C:cand", "pass=%d model=%d ref=%d pedType=%d animType=%d stat=%d carsMask=0x%x REJECT=%s", (int)pass, (int)modelId, (int)(int16)mi->m_nRefCount, (int)mi->GetPedType(), (int)mi->m_nAnimType, (int)mi->GetPedStatType(), (unsigned)mi->m_nCarsCanDriveMask, "mustNotBeThisModel");
                continue;
            }
            if (!CPopCycle::PedIsAcceptableInCurrentZone(modelId) && CGame::CanSeeOutSideFromCurrArea()) {
                SH19_ROW("C:cand", "pass=%d model=%d ref=%d pedType=%d animType=%d stat=%d carsMask=0x%x REJECT=%s", (int)pass, (int)modelId, (int)(int16)mi->m_nRefCount, (int)mi->GetPedType(), (int)mi->m_nAnimType, (int)mi->GetPedStatType(), (unsigned)mi->m_nCarsCanDriveMask, "not_in_zone");
                continue;
            }
            if (bOnlyOnFoots && (mi->m_nCarsCanDriveMask & 0x1000) == 0) {
                SH19_ROW("C:cand", "pass=%d model=%d ref=%d pedType=%d animType=%d stat=%d carsMask=0x%x REJECT=%s", (int)pass, (int)modelId, (int)(int16)mi->m_nRefCount, (int)mi->GetPedType(), (int)mi->m_nAnimType, (int)mi->GetPedStatType(), (unsigned)mi->m_nCarsCanDriveMask, "onFoot_mask");
                continue;
            }
            if (mustBeMale && mi->GetPedType() != PED_TYPE_CIVMALE) {
                SH19_ROW("C:cand", "pass=%d model=%d ref=%d pedType=%d animType=%d stat=%d carsMask=0x%x REJECT=%s", (int)pass, (int)modelId, (int)(int16)mi->m_nRefCount, (int)mi->GetPedType(), (int)mi->m_nAnimType, (int)mi->GetPedStatType(), (unsigned)mi->m_nCarsCanDriveMask, "not_male");
                continue;
            }
            if (mustBeFemale && mi->GetPedType() != PED_TYPE_CIVFEMALE) {
                SH19_ROW("C:cand", "pass=%d model=%d ref=%d pedType=%d animType=%d stat=%d carsMask=0x%x REJECT=%s", (int)pass, (int)modelId, (int)(int16)mi->m_nRefCount, (int)mi->GetPedType(), (int)mi->m_nAnimType, (int)mi->GetPedStatType(), (unsigned)mi->m_nCarsCanDriveMask, "not_female");
                continue;
            }
            if (mustUseThisAnimGroup >= 0 && mi->m_nAnimType != mustUseThisAnimGroup) {
                SH19_ROW("C:cand", "pass=%d model=%d ref=%d pedType=%d animType=%d stat=%d carsMask=0x%x REJECT=%s", (int)pass, (int)modelId, (int)(int16)mi->m_nRefCount, (int)mi->GetPedType(), (int)mi->m_nAnimType, (int)mi->GetPedStatType(), (unsigned)mi->m_nCarsCanDriveMask, "animGroup");
                continue;
            }
            if (isAtAttractor) {
                // 0x6130AB: the type check of `PedMICanBeCreatedAtAttractor` (0x6110C0, DEALER..PROSTITUTE) is inlined, then the attractor script name decides
                switch (mi->GetPedType()) {
                case PED_TYPE_DEALER:
                case PED_TYPE_MEDIC:
                case PED_TYPE_FIREMAN:
                case PED_TYPE_CRIMINAL:
                case PED_TYPE_BUM:
                case PED_TYPE_PROSTITUTE:
                    continue;
                }
                if (!PedMICanBeCreatedAtThisAttractor(modelId, attractorScriptName)) { // 0x6130C5
                    SH19_ROW("C:cand", "pass=%d model=%d ref=%d pedType=%d animType=%d stat=%d carsMask=0x%x REJECT=%s", (int)pass, (int)modelId, (int)(int16)mi->m_nRefCount, (int)mi->GetPedType(), (int)mi->m_nAnimType, (int)mi->GetPedStatType(), (unsigned)mi->m_nCarsCanDriveMask, "attractor_script");
                    continue;
                }
            }
            if (!CGame::CanSeeOutSideFromCurrArea() && !PedMICanBeCreatedInInterior(modelId)) {
                SH19_ROW("C:cand", "pass=%d model=%d ref=%d pedType=%d animType=%d stat=%d carsMask=0x%x REJECT=%s", (int)pass, (int)modelId, (int)(int16)mi->m_nRefCount, (int)mi->GetPedType(), (int)mi->m_nAnimType, (int)mi->GetPedStatType(), (unsigned)mi->m_nCarsCanDriveMask, "interior_not_allowed");
                continue;
            }
            if (mustBeCompatibleWithThisPedStat != ePedStats::NONE && !ArePedStatsCompatible(mi->GetPedStatType(), mustBeCompatibleWithThisPedStat)) {
                SH19_ROW("C:cand", "pass=%d model=%d ref=%d pedType=%d animType=%d stat=%d carsMask=0x%x REJECT=%s", (int)pass, (int)modelId, (int)(int16)mi->m_nRefCount, (int)mi->GetPedType(), (int)mi->m_nAnimType, (int)mi->GetPedStatType(), (unsigned)mi->m_nCarsCanDriveMask, "pedstat");
                continue;
            }
            if (CWeather::Rain >= 0.1f && IsSunbather(modelId)) {
                SH19_ROW("C:cand", "pass=%d model=%d ref=%d pedType=%d animType=%d stat=%d carsMask=0x%x REJECT=%s", (int)pass, (int)modelId, (int)(int16)mi->m_nRefCount, (int)mi->GetPedType(), (int)mi->m_nAnimType, (int)mi->GetPedStatType(), (unsigned)mi->m_nCarsCanDriveMask, "rain_sunbather");
                continue;
            }
            SH19_ROW("C:cand", "pass=%d model=%d ref=%d pedType=%d ACCEPT", (int)pass, (int)modelId, (int)(int16)mi->m_nRefCount, (int)mi->GetPedType());
            SH19_ROW("C:exit", "result=%d", (int)modelId);
            return modelId;
        }
    }
    SH19_ROW("C:exit", "result=%d (no candidate; testUsed=%d)", doTestForUsedOccupations ? -1 : (int)MODEL_MALE01, (int)doTestForUsedOccupations);
    return doTestForUsedOccupations
        ? MODEL_INVALID
        : MODEL_MALE01;
}

// 0x613180
void CPopulation::ChooseCivilianCoupleOccupations(eModelID& husbandOccupation, eModelID& wifeyOccupation) {
    wifeyOccupation = husbandOccupation = MODEL_INVALID;
    
    const auto [husbandMustBeMale, wifeMustBeFemale] = []() -> std::pair<bool, bool> {
        if (CWeather::WeatherRegion != WEATHER_REGION_SF || (rand() & 16) == 0) {
            return { true, false };
        } else if (rand() & 32) {
            return { true, true };
        } else {
            return { false, false };
        }
    }();

    // 0x6131C7: both calls ask for `doTestForUsedOccupations` (the least used models only); the wife must differ from the husband and be compatible with his ped stats.
    // (The parameters are (mustBeMale, mustBeFemale): the husband gets {husbandMustBeMale, wifeMustBeFemale}, the wife the swapped pair)
    if ((husbandOccupation = ChooseCivilianOccupation(husbandMustBeMale, wifeMustBeFemale, ANIM_GROUP_NONE, MODEL_INVALID, ePedStats::NONE, false, true, false, nullptr)) != MODEL_INVALID) {
        const auto husbandStat = CModelInfo::GetPedModelInfo(husbandOccupation)->GetPedStatType();
        if ((wifeyOccupation = ChooseCivilianOccupation(wifeMustBeFemale, husbandMustBeMale, ANIM_GROUP_NONE, husbandOccupation, husbandStat, false, true, false, nullptr)) != MODEL_INVALID) {
            const auto IsSkater = [](eModelID model) {
                return CModelInfo::GetPedModelInfo(model)->GetPedStatType() == ePedStats::SKATER;
            };
            if (IsSkater(husbandOccupation) == IsSkater(wifeyOccupation)) { // Either they are both skaters, or they both aren't
                return; // All good
            }
        }
    }

    // Fail
    wifeyOccupation = husbandOccupation = MODEL_INVALID;
}

// 0x613260
eModelID CPopulation::ChooseCivilianOccupationForVehicle(bool mustBeMale, CVehicle* vehicle) {
    SH14_CAR("ChooseCivilianOccupationForVehicle", "mustBeMale=%d veh=%d", (int)mustBeMale, vehicle ? (int)vehicle->m_nModelIndex : -1);
    const auto vehClass = (eVehicleClass)(int8)vehicle->GetVehicleModelInfo()->m_nVehicleClass;
    // 0x61335D: only the driver and the first 3 passenger seats are looked at (not all 8)
    const auto IsPedOfModelInside = [&](eModelID model) {
        const auto Is = [&](const CPed* ped) { return ped && ped->m_nModelIndex == model; };
        return Is(vehicle->m_pDriver) || Is(vehicle->m_apPassengers[0]) || Is(vehicle->m_apPassengers[1]) || Is(vehicle->m_apPassengers[2]);
    };
    for (size_t i{}; i < 2; i++) { // In 0th iteration we check if the model is inside the vehicle already, in the second we dont
        for (size_t k{}; k <= 4; k++) { // 0x6133BB: `jle` => 5 rounds, the last one (k == 4) takes any ref count
            for (auto pedModelId : CStreaming::ms_pedsLoaded) {
                if (pedModelId < 0) { // 0x613295: signed test
                    continue;
                }
                if (!CStreaming::IsModelLoaded(pedModelId)) {
                    continue;
                }
                const auto mi = CModelInfo::GetPedModelInfo(pedModelId);
                if (k != 4 && (int16)mi->m_nRefCount != (int32)k) {
                    continue;
                }
                if (!CCheat::IsAnyActive({
                    CHEAT_ELVIS_IS_EVERYWHERE,
                    CHEAT_PEDS_ATTACK_YOU_WITH_ROCKETS,
                    CHEAT_BEACH_PARTY,
                    CHEAT_GANGMEMBERS_EVERYWHERE,
                    CHEAT_NINJA_THEME,
                    CHEAT_SLUT_MAGNET,
                    CHEAT_FUNHOUSE_THEME,
                    CHEAT_COUNTRY_TRAFFIC,
                })) {
                    if (!CPopCycle::PedIsAcceptableInCurrentZone(pedModelId)) {
                        continue;
                    }
                    if (!mi->CanPedDriveVehicleClass(vehClass)) {
                        continue;
                    }
                }
                if (mustBeMale && mi->GetPedType() != PED_TYPE_CIVMALE) { // 0x61333F (the parameter was ignored before)
                    continue;
                }
                if (i != 0 || !IsPedOfModelInside(pedModelId)) {
                    return pedModelId;
                }
            }
        }
    }
    return MODEL_MALE01;
}

// 0x6133F0
void CPopulation::CreateWaitingCoppers(CVector createAt, float createaWithHeading) {
    constexpr uint32 NUM_COPS_FOR_WANTED_LEVEL[7]{ 0, 1, 2, 4, 5, 6, 7 };
    constexpr uint32 NUM_CARS_FOR_WANTED_LEVEL[7]{ 0, 0, 0, 1, 1, 2, 2 };

    const auto plyrWantedLvl = FindPlayerWanted()->GetWantedLevel();
    assert(plyrWantedLvl <= eWantedLevel::WANTED_LEVEL_6);
    
    createAt.z += 1.f;

    // Create cop cars
    auto numOfCars = NUM_CARS_FOR_WANTED_LEVEL[+plyrWantedLvl];
    const auto copCarModel = numOfCars ? CStreaming::GetDefaultCopCarModel() : MODEL_INVALID; // 0x613499
    if (numOfCars && copCarModel > MODEL_INVALID) { // 0x6134A7: `jle` - no cop car model => no cars at all
        CNodeAddress createPosNodes[3]{};
        createPosNodes[0] = ThePaths.FindNthNodeClosestToCoors(
            createAt,
            0,
            30.f,
            false,
            false,
            3,
            false,
            true,
            &createPosNodes[1]
        );

        for (const auto nodeAddr : createPosNodes) {
            if (!nodeAddr.IsValid()) {
                continue;
            }

            const auto veh = new CAutomobile{ copCarModel, RANDOM_VEHICLE, true };

            // Set vehicle's position to the node's 
            veh->SetPosn(ThePaths.GetPathNode(nodeAddr)->GetPosition());
            veh->SetStatus(STATUS_ABANDONED);

            // Adjust vehicle to be pointing at the creation coords
            auto& vehMat = veh->GetMatrix();
            const auto createPosToVehDir2D = (CVector2D{createAt} - veh->GetPosition2D()).Normalized();
            vehMat.GetForward() = CVector{ createPosToVehDir2D };
            vehMat.GetRight() = CVector{ createPosToVehDir2D.GetPerpLeft() };

            veh->PlaceOnRoadProperly();
            veh->SetIsStatic(false);

            // Now, update the RW matrix too
            if (veh->GetRwObject()) {
                vehMat.UpdateRwMatrix(RwFrameGetMatrix(RpClumpGetFrame(veh->GetRpClump())));
            }

            CCarCtrl::JoinCarWithRoadSystem(veh);
            if (veh->UsesSiren() && (rand() & 1)) { // 0x61369D
                veh->vehicleFlags.bSirenOrAlarm = true;
            }
            CWorld::Add(veh);

            if (!--numOfCars) {
                break;
            }
        }
    }

    // Create cop peds
    if (auto numOfCopPeds = NUM_COPS_FOR_WANTED_LEVEL[+plyrWantedLvl]) {
        for (int32 i{}; i < 20; i++) { // int32 angleOffset = 0; angleOffset > -20; angleOffset--
            const auto dist      = CGeneral::GetRandomNumberInRange(8.f, 10.f); // 0x6136E0: the distance is rolled BEFORE the heading
            const auto heading   = CGeneral::GetRandomNumberInRange(0.f, (float)(i) * 0.4f) - (float)(i) * 0.2f + createaWithHeading;
            auto       copPedPos = CVector{ CVector2D{createAt} + CVector2D{(float)x87::sin(heading), (float)x87::cos(heading)} * dist, createAt.z };

            if (!CWorld::GetIsLineOfSightClear(createAt, copPedPos, true, true, false, true)) {
                continue;
            }

            int16 numColliding{};
            CEntity* entitiesInRange[1];
            CWorld::FindObjectsInRange(copPedPos, 1.f, true, &numColliding, (int16)std::size(entitiesInRange), entitiesInRange, false, true, true, false, false);
            if (numColliding) {
                continue;
            }

            bool bGroundHit{};
            copPedPos.z = CWorld::FindGroundZFor3DCoord(copPedPos, &bGroundHit, nullptr) + 1.f; // 0x6137F7
            if (!bGroundHit) {
                continue;
            }

            const auto ped = new CCopPed{ 0 };

            ped->SetPosn(copPedPos);
            auto toCreateAt = createAt - copPedPos;
            toCreateAt.Normalise(); // 0x6138A3: 3D normalise first
            ped->m_fAimingRotation = ped->m_fCurrentRotation = CVector2D{ toCreateAt }.Heading();
            ped->SetHeading(ped->m_fCurrentRotation);

            CWorld::Add(ped);

            if (plyrWantedLvl > eWantedLevel::WANTED_LEVEL_1) {
                ped->GiveWeapon(WEAPON_PISTOL, 30000, true);
                ped->SetCurrentWeapon(WEAPON_PISTOL);
            }

            ped->GetEventGroup().Add(
                CEventScriptCommand{
                    TASK_PRIMARY_PRIMARY,
                    new CTaskComplexKillPedOnFoot{FindPlayerPed(), -1, 0, 0, 0, 2, true, true}
                }
            );
            ped->GetIntelligence()->Process();

            if (!--numOfCopPeds) {
                break;
            }
        }
    }
}

// 0x613A00
CPed* CPopulation::AddPedInCar(
    CVehicle* veh,
    bool      addAsDriver,
    int32     carRating,
    int32     seatNumber,
    bool      mustBeMale,
    bool      isCriminal
) {
    // Pick a ped type and model to use (0x613A43..0x613B76). NOTE: Some cases pass a literal ped type (and, for cops, the COP TYPE as the "model") to `AddPed`
    const auto [pedType, pedModel] = [&]() -> std::pair<ePedType, eModelID> {
        const auto PedTypeOfModel = [](eModelID model) {
            return CModelInfo::GetPedModelInfo(model)->GetPedType();
        };

        if (addAsDriver) {
            const auto driverModel = FindSpecificDriverModelForCar_ToUse(veh->GetModelId());
            if (driverModel != MODEL_INVALID && CStreaming::IsModelLoaded(driverModel)) {
                return { PedTypeOfModel(driverModel), driverModel };
            }
        }

        // 0x613B4D: a negative model => MODEL_MALE01 (the ped type stays as set by the case)
        const auto FixIfInvalid = [&](ePedType pedType, eModelID model, bool checkRWObj = false) -> std::pair<ePedType, eModelID> {
            if (model < 0) {
                model = MODEL_MALE01;
            }
            if (checkRWObj && !CModelInfo::GetPedModelInfo(model)->GetRwObject()) { // 0x613B5A
                return { PedTypeOfModel(MODEL_MALE01), MODEL_MALE01 };
            }
            return { pedType, model };
        };

        const auto CopCase = [](eCopType ctype) -> std::pair<ePedType, eModelID> {
            return { PED_TYPE_COP, (eModelID)ctype }; // 0x613A8A..0x613AC8: `AddPed(PED_TYPE_COP, copType, ...)`
        };

        switch (veh->GetModelId()) {
        case MODEL_FIRETRUK:
            return FixIfInvalid(PED_TYPE_FIREMAN, CStreaming::GetDefaultFiremanModel());
        case MODEL_AMBULAN:
            return FixIfInvalid(PED_TYPE_MEDIC, CStreaming::GetDefaultMedicModel());
        case MODEL_ENFORCER:
            return CopCase(COP_TYPE_SWAT1);
        case MODEL_PREDATOR:
        case MODEL_POLMAV:
        case MODEL_COPCARLA:
        case MODEL_COPCARSF:
        case MODEL_COPCARVG:
        case MODEL_COPCARRU:
            return CopCase(COP_TYPE_CITYCOP);
        case MODEL_RHINO:
        case MODEL_BARRACKS:
            return CopCase(COP_TYPE_ARMY);
        case MODEL_FBIRANCH:
            return CopCase(COP_TYPE_FBI);
        case MODEL_COPBIKE:
            return CopCase(COP_TYPE_LAPDM1);
        case MODEL_STREAKC: {
            auto model = ChooseCivilianOccupation();
            if (model == MODEL_INVALID) { // 0x613B04
                model = MODEL_MALE01;
            }
            return { PedTypeOfModel(model), model };
        }
        default: {
            if (carRating >= 14 && carRating <= 23) { // 0x613B11
                return FixIfInvalid((ePedType)(carRating - 7), CGangs::ChooseGangPedModel(GetGangOfPedType((ePedType)(carRating - 7))), true);
            }
            auto model = ChooseCivilianOccupationForVehicle(mustBeMale, veh);
            if (model < 0) { // 0x613B3C
                model = MODEL_MALE01;
            }
            return FixIfInvalid(PedTypeOfModel(model), model, true);
        }
        }
    }();

    const auto ped = AddPed(
        pedType,
        pedModel,
        veh->GetPosition(),
        false
    );

    CCarEnterExit::SetPedInCarDirect(
        ped,
        veh,
        seatNumber >= 0 ? CCarEnterExit::ComputeTargetDoorToEnterAsPassenger(veh, seatNumber) : 0,
        addAsDriver
    );

    if (isCriminal) {
        UpdatePedCount(ped, true); // 0x613BB7: removed from the counters of the old ped type first (arg true = "removed")...
        ped->m_nPedType = PED_TYPE_CRIMINAL;
        UpdatePedCount(ped, false); // ...and added back as a criminal
    }

    return ped;
}

// 0x613CD0
void CPopulation::PlaceMallPedsAsStationaryGroup(const CVector& posn) {
    if (CGame::currArea == eAreaCodes::AREA_CODE_4) {
        // Sequenced explicitly: the original picks the occupation (0x613CF2) BEFORE it rolls the group size (0x613D10)
        const auto pedType = CModelInfo::GetPedModelInfo(ChooseCivilianOccupation())->GetPedType();
        const auto numPeds = CGeneral::GetRandomNumberInRange(1, 5);
        CPedGroupPlacer{}.PlaceGroup(pedType, numPeds, posn, ePedGroupDefaultTaskAllocatorType::STAND_STILL);
    }        
}

// 0x613D60
void CPopulation::PlaceCouple(ePedType husbandPedType, eModelID husbandModelId, ePedType wifeyPedType, eModelID wifeyModelId, CVector placeAt) {
    if (CGameLogic::LaRiotsActiveHere()) {
        return;
    }

    if (husbandPedType != PED_TYPE_CIVMALE || wifeyPedType != PED_TYPE_CIVFEMALE) {
        return;
    }

    // NOTE: Not `CanCameraSeeAPedHere`, as the original uses a different radius (1.5), `>` instead of `>=` and a `sqrt`-ed distance
    if (TheCamera.IsSphereVisible(placeAt, 1.5f)) {
        const auto playerPos = FindPlayerPed(-1)->GetPosition();
        const x87d dx = static_cast<x87d>(placeAt.x) - static_cast<x87d>(playerPos.x);
        const x87d dy = static_cast<x87d>(placeAt.y) - static_cast<x87d>(playerPos.y);
        const auto   dist = static_cast<float>(std::sqrt(dx * dx + dy * dy));
        if (static_cast<x87d>(PedCreationDistMultiplier()) * (x87d)42.5 > static_cast<double>(dist)) {
            return;
        }
    }

    if (!CPedPlacement::IsPositionClearForPed(placeAt, CModelInfo::GetPedModelInfo(husbandModelId)->GetColModel()->GetBoundRadius())) {
        return;
    }

    const auto GetSetGroundZ = [](CVector& posn) {
        bool bGroundHit{};
        posn.z = std::max(CWorld::FindGroundZFor3DCoord({ posn.x, posn.y, posn.z + 1.f }, &bGroundHit, nullptr) + 1.f, posn.z);
        return bGroundHit;
    };

    if (!GetSetGroundZ(placeAt)) {
        return;
    }

    const auto CreatePed = [&](ePedType ptype, eModelID model) -> CPed* {
        if (!CModelInfo::GetPedModelInfo(model)->GetRwObject()) {
            return nullptr;
        }
        return AddPed(ptype, model, placeAt, true);
    };

    const auto husb = CreatePed(PED_TYPE_CIVMALE, husbandModelId);
    if (!husb) {
        return;
    }
    CVisibilityPlugins::SetClumpAlpha(husb->GetRpClump(), 0);

    const auto wifey = CreatePed(PED_TYPE_CIVFEMALE, wifeyModelId);
    if (!wifey) {
        return; // No need to delete `husband`, as he's been added to the world already (and he'll get deleted eventually)
    }

    // If they both walk slow (or there's no real difference in their walk speed) => We're done
    const auto husbWalkSpeed = husb->GetWalkAnimSpeed(), wifeyWalkSpeed = wifey->GetWalkAnimSpeed();
    if (husbWalkSpeed < 0.75f || wifeyWalkSpeed < 0.75f || std::abs(husbWalkSpeed - wifeyWalkSpeed) > 0.45f) {
        return;
    }

    // 0x614028
    const auto wifeyIsLeader = wifeyWalkSpeed > husbWalkSpeed; // Whoever is faster is the leader (if equal => the husband)
    // exe 0x613FA0-0x614099: the task pool order differs per branch. `fcomp wife, husb / test ah,0x41 / jne 0x614028`:
    //  - wife strictly faster (fall-through 0x613FA6): task #1 (partner=wife, leader=0) is allocated + set on the HUSBAND (0x613FD0), then task #2 (partner=husband, leader=1) on the WIFE
    //  - otherwise (0x614028): task #1 (partner=husband, leader=0) on the WIFE (0x614067), then task #2 (partner=wife, leader=1) on the HUSBAND (0x6140AE)
    // The port always did wife first, so in the first case the pool slots / SetTask order were swapped.
    if (wifeyIsLeader) {
        husb->GetTaskManager().SetTask(new CTaskComplexBeInCouple{ wifey, !wifeyIsLeader }, TASK_PRIMARY_PRIMARY);
        wifey->GetTaskManager().SetTask(new CTaskComplexBeInCouple{ husb, wifeyIsLeader }, TASK_PRIMARY_PRIMARY);
    } else {
        wifey->GetTaskManager().SetTask(new CTaskComplexBeInCouple{ husb, wifeyIsLeader }, TASK_PRIMARY_PRIMARY);
        husb->GetTaskManager().SetTask(new CTaskComplexBeInCouple{ wifey, !wifeyIsLeader }, TASK_PRIMARY_PRIMARY);
    }

    // Move the WIFE next to the husband
    bool bGroundHit{};
    const auto wifeyNewPos = husb->GetPosition() + CVector{ CTaskComplexFollowLeaderInFormation::ms_offsets.Offsets[4] };
    const auto wifeyNewZ = std::max(CWorld::FindGroundZFor3DCoord({ wifeyNewPos.x, wifeyNewPos.y, wifeyNewPos.z + 1.f }, &bGroundHit, nullptr) + 1.f, wifeyNewPos.z);
    if (!bGroundHit) {
        RemovePed(husb);
        RemovePed(wifey);
        return;
    }
    wifey->SetPosn(wifeyNewPos.x, wifeyNewPos.y, wifeyNewZ);

    // NOTSA: The original doesn't use the return value, but checks the entities it has found; `wifeyNewPos.z` is NOT the adjusted one
    CEntity* hitEntities[3]{};
    CPedPlacement::IsPositionClearForPed(wifeyNewPos, CModelInfo::GetPedModelInfo(wifeyModelId)->GetColModel()->GetBoundRadius(), 3, hitEntities, true, true, true);
    for (const auto* const hit : hitEntities) {
        if (hit && hit != husb && hit != wifey) { // Blocked by something
            RemovePed(husb);
            RemovePed(wifey);
            return;
        }
    }
    CVisibilityPlugins::SetClumpAlpha(wifey->GetRpClump(), 0); // All good
}

// 0x614210
bool CPopulation::AddPedAtAttractor(eModelID modelIndex, C2dEffectPedAttractor* attractor, CVector posn, CEntity* entity, int32 decisionMakerType) {
    // 0x614250..0x6142B1: the exe inlines its own scan here - the minimum over ALL pooled peds of the squared XY distance (z ignored, no sqrt) to `posn`,
    // refused when it is <= 0.1225 (= 0.35 m squared, float @ 0x86D26C). (The port used the 3D distance of FindDistanceToNearestPed <= 0.015, so a second
    // ped could be put on the very spot of the first one: LSPD-POP, one attractor was filled with 12 peds instead of one.)
    float minDistSq = FLT_MAX; // 0x863A3C
    for (CPed& ped : GetPedPool()->GetAllValid()) {
        const auto& pp = ped.GetPosition();
        const float dx = posn.x - pp.x, dy = posn.y - pp.y;
        minDistSq = std::min(minDistSq, dx * dx + dy * dy);
    }
    if (minDistSq <= std::bit_cast<float>(0x3DFAE147u)) { // 0x6142A6: float at 0x86D26C, one ulp below 0.1225f
        return false;
    }

    if (!GetPedAttractorManager()->HasQueueTailArrivedAtSlot(attractor, entity)) {
        return false;
    }

    const auto ped = AddPed(CModelInfo::GetPedModelInfo(modelIndex)->GetPedType(), modelIndex, posn, false);
    if (!ped) {
        return false;
    }
    
    ped->SetCharCreatedBy(PED_GAME);
    ped->GetIntelligence()->SetPedDecisionMakerType(decisionMakerType == -1 ? 2 : decisionMakerType);
    ped->GetTaskManager().SetTask(CTaskComplexWander::GetWanderTaskByPedType(ped), TASK_PRIMARY_DEFAULT);

    CPedAttractorPedPlacer::PlacePedAtEffect(*attractor, entity, ped, 0.02f);
    ped->bUseAttractorInstantly = true;

    // exe 0x614368-0x614396: the event gets the `entity` ARGUMENT (the attractor's owner) and its task id is set to 0xE9 = TASK_COMPLEX_USE_EFFECT (port: the new ped / USE_ATTRACTOR)
    ped->GetEventGroup().Add(CEventAttractor{ attractor, entity, true, TASK_COMPLEX_USE_EFFECT });

    ped->GetIntelligence()->ProcessEventHandler();
    ped->GetIntelligence()->Process();

    return true;
}

// 0x6143E0
// NOTSA: Added option to use `ePedType::NONE` as valid value to ignore the ped type (this way you can get the distance of the nearest ped of any type)
float CPopulation::FindDistanceToNearestPedOfType(ePedType pedType, CVector posn) {
    // exe 0x6143E0: per ped the 3D distance (extended: (dz*dz + dy*dy) + dx*dx, sqrt) is compared (`<`, strict) with the best so far,
    // and the best is kept as a float (`fst dword ptr [esp+10]`); the start value is the distance 10'000'000.
    float closest3D = 10'000'000.f;
    for (CPed& ped : NOTSA_EXE_OR(GetPedPool()->GetAllValidReverse(), GetPedPool()->GetAllValid())) {
        if (pedType != PED_TYPE_NONE /*notsa*/ && ped.m_nPedType != pedType) {
            continue;
        }
        const auto& pp = ped.GetPosition();
        const x87d  dx = (x87d)posn.x - (x87d)pp.x, dy = (x87d)posn.y - (x87d)pp.y, dz = (x87d)posn.z - (x87d)pp.z;
        const x87d  dist = std::sqrt((dz * dz + dy * dy) + dx * dx);
        if (dist < (x87d)closest3D) {
            closest3D = (float)dist;
        }
    }
    return closest3D;

    /* Which is more readable? Really trying to love `ranges`, but man... (Above is also twice as fast :D, because the transform isn't invoked every time)
    * 
    auto peds = GetPedPool()->GetAllValid()
        | rng::views::filter([&](CPed& ped) { return ped.m_nPedType == pedType; })
        | rng::views::transform([&](CPed& ped) { return (ped.GetPosition() - pos).SquaredMagnitude(); });
    return rng::empty(peds)
        ? 10'000'000.f
        : std::sqrt(rng::min(peds));

    *
    ** there's also the 3rd option: **
    * 
    return std::sqrt(notsa::min_default(
          GetPedPool()->GetAllValid()
        | rng::views::filter([&](CPed& ped) { return ped.m_nPedType == pedType; })
        | rng::views::transform([&](CPed& ped) { return (ped.GetPosition() - pos).SquaredMagnitude(); }),
        sq(10'000'000.f)
    ));
    */
}

float CPopulation::FindDistanceToNearestPed(CVector pos) {
    return FindDistanceToNearestPedOfType(PED_TYPE_NONE, pos);
}

// 0x614490
eModelID CPopulation::PickGangCar(eGangID forGang) {
    SH14_CAR("PickGangCar", "gang=%d", (int)forGang);
    return (eModelID)m_LoadedGangCars[(size_t)(forGang)].PickRandomCar(false, false);
}

// 0x6144B0
eModelID CPopulation::PickRiotRoadBlockCar() {
    // First try gang cars: start at a random gang and walk all of them (wrapping around)
    const auto baseIdx = CGeneral::GetRandomNumberInRange<size_t>(0u, (size_t)TOTAL_GANGS);
    for (size_t i{}; i < TOTAL_GANGS; i++) {
        const auto model = PickGangCar((eGangID)((baseIdx + i) % TOTAL_GANGS)); // 0x6144E0: idiv by 10
        if (model != MODEL_INVALID) {
            return model;
        }
    }

    // Try appropriate/inappropriate cars (from the first slot up; BIG, MOPED and MOTORBIKE are skipped)
    // BUG: after the last member the exe goes on to the unused slots (-1) and reads `ms_modelInfoPtrs[-1]`; we stop at the last member instead
    for (auto grp : { &m_AppropriateLoadedCars, &m_InAppropriateLoadedCars }) {
        for (const auto model : grp->GetAllModels()) {
            switch (CModelInfo::GetVehicleModelInfo(model)->m_nVehicleClass) {
            case VEHICLE_CLASS_BIG:
            case VEHICLE_CLASS_MOPED:
            case VEHICLE_CLASS_MOTORBIKE:
                continue;
            }
            return (eModelID)model;
        }
    }

    // Nothing suits
    return CStreaming::GetDefaultCopCarModel();
}

// 0x614580
void CPopulation::ConvertToRealObject(CDummyObject* dummyObject) {
    if (!CPopulation::TestSafeForRealObject(dummyObject)) {
        return;
    }

    auto* obj = dummyObject->CreateObject();
    if (!obj) {
        return;
    }

    CWorld::Remove(dummyObject);
    dummyObject->SetIsVisible(false);
    dummyObject->ResolveReferences();

    obj->SetRelatedDummy(dummyObject);
    CWorld::Add(obj);

    if (!CGlass::IsObjectGlass(obj) || obj->GetModelInfo()->IsGlassType2()) {
        if (obj->m_nModelIndex == ModelIndices::MI_BUOY || obj->physicalFlags.bAttachedToEntity) {
            obj->SetIsStatic(false);
            obj->m_vecMoveSpeed.Set(0.0F, 0.0F, -0.001F);
            obj->physicalFlags.bTouchingWater = true;
            obj->AddToMovingList();
        }
    } else {
        obj->SetIsVisible(false);
    }
}

// 0x614670
void CPopulation::ConvertToDummyObject(CObject* object) {
    auto* dummy = object->m_pDummyObject;
    if (dummy) {
        if (!CPopulation::TestRoomForDummyObject(object)) {
            return;
        }
        dummy->SetIsVisible(true);
        dummy->UpdateFromObject(object);
    }

    if (object->GetIsTypeObject()) {
        auto* mi = object->GetModelInfo()->AsAtomicModelInfoPtr();
        if (mi && mi->IsGlassType1()) {
            if (dummy) {
                dummy->SetIsVisible(false);
            } else {
                assert(false && "FIX_BUGS: dummy == nullptr");
            }
        }
    }

    CWorld::Remove(object);
    delete object;

    if (dummy) {
        CWorld::Add(dummy);
    }
}

//! Helpers of `CPopulation::AddToPopulation` (most of them are inlined in the original)
namespace AddToPopulationDetail {
//! 0x8A5B20 (named by hand) - Scale of the "car density" of the player's zone used when deciding if the player should be given more cops (always 1.0)
static NOTSA_GLOBAL_ALIAS(s_CopsNeededCarDensityScale, 0x8A5B20, (float), CCarCtrl::CarDensityMultiplier);

//! 0x8A5B24 (named by hand) - If the total number of cars is at least this (12), the player is given more cops
static NOTSA_GLOBAL_ALIAS(s_CopsNeededTotalCarsThreshold, 0x8A5B24, (int32), reinterpret_cast<int32&>(CCarCtrl::MaxNumberOfCarsInUse));

//! 0x610DB0 (not hooked, it's inlined here) - How many members a gang group has
int32 GetNumGangMembersToPlace() {
    constexpr int32 MIN = 1, MAX = 5; // 0x86C6C4, 0x86C6C8 (in `.rdata`)
    return MIN + NOTSA_FTOL(int32, static_cast<x87d>(rand() & 0xFFFF) * (x87d)0x1p-15 * (MAX - MIN));
}

//! 0x6EABA0 - `CWaterLevel::CreateBeachToy` (not declared in `WaterLevel.h`). `toyType`: 1 = ball, 2-4 = loungers, 5 = random lounger, 6 = lotion, 7-10 = towels, 11 = random towel
CObject* CreateBeachToy(const CVector& pos, int32 toyType) {
    using namespace ModelIndices;
    VALIDATE_OFFSET(CObject, m_nObjectType, 0x13C); VALIDATE_OFFSET(CObject, m_nRemovalTime, 0x150);

    if (CObject::nNoTempObjects >= 0x96) {
        return nullptr;
    }

    if (toyType == 5) {
        switch (rand() & 7) {
        case 1: case 7: toyType = 2; break;
        case 3: case 5: toyType = 4; break;
        default:        toyType = 3; break;
        }
    } else if (toyType == 11) {
        switch (rand() & 7) {
        case 1: case 7: toyType = 8;  break;
        case 2: case 6: toyType = 9;  break;
        case 3: case 5: toyType = 10; break;
        default:        toyType = 7;  break;
        }
        if (CObject::nNoTempObjects >= 0x91) {
            return nullptr;
        }
    }

    ModelIndex model    = MI_BEACHBALL;
    bool       isStatic = false;
    switch (toyType) {
    case 1:  model = MI_BEACHBALL;       break;
    case 2:  model = MI_LOUNGE_WOOD_UP;  break;
    case 3:  model = MI_LOUNGE_TOWEL_UP; break;
    case 4:  model = MI_LOUNGE_WOOD_DN;  break;
    case 6:  model = MI_LOTION;          isStatic = true; break;
    case 7:  model = MI_BEACHTOWEL01;    isStatic = true; break;
    case 8:  model = MI_BEACHTOWEL02;    isStatic = true; break;
    case 9:  model = MI_BEACHTOWEL03;    isStatic = true; break;
    case 10: model = MI_BEACHTOWEL04;    isStatic = true; break;
    default: break; // The ball is used for unknown types
    }

    auto* const obj = new CObject((uint16)model, true); // 0x5A1EE0, 0x5A1D70
    if (!obj) {
        return nullptr;
    }
    obj->SetPosn(pos);
    if (obj->GetRwObject()) {
        obj->UpdateRwMatrix();
    }
    obj->m_vecMoveSpeed  = CVector{};
    obj->m_vecTurnSpeed  = CVector{};
    obj->m_nObjectType   = OBJECT_TEMPORARY;
    obj->SetIsStatic(isStatic);
    CObject::nNoTempObjects++;
    obj->m_nRemovalTime = CTimer::m_snTimeInMilliseconds + 43'200'000;
    CWorld::Add(obj);
    return obj;
}

//! Distance (as a float, like the original stored it) between `a` and `b` in 2D (calculated using extended precision)
float Distance2D(const CVector& a, const CVector& b) {
    const x87d dy = static_cast<x87d>(a.y) - static_cast<x87d>(b.y);
    const x87d dx = static_cast<x87d>(a.x) - static_cast<x87d>(b.x);
    return static_cast<float>(std::sqrt(dx * dx + dy * dy));
}

//! The original does `max(z, groundZ + offset)` this way (the sum isn't rounded to a float before the comparison)
float MaxZ(float z, float groundZ, float offset) {
    const x87d minZ = static_cast<x87d>(groundZ) + static_cast<x87d>(offset);
    return static_cast<double>(z) > minZ ? z : static_cast<float>(minZ);
}

//! Original code of `CPopulation::PlaceCouple` inlined into `AddToPopulation` (0x614BDC...0x61504E)
void AddCoupleToPopulation(eModelID husbandModel, eModelID wifeModel, const CVector& pos) {
    if (CGameLogic::LaRiotsActiveHere()) {
        return;
    }

    // Don't create them right in front of the player
    if (TheCamera.IsSphereVisible(pos, 1.5f)) {
        const auto dist = Distance2D(pos, FindPlayerPed(-1)->GetPosition());
        if (static_cast<x87d>(CPopulation::PedCreationDistMultiplier()) * (x87d)42.5 > static_cast<double>(dist)) {
            return;
        }
    }

    if (!CPedPlacement::IsPositionClearForPed(pos, CModelInfo::GetModelInfo(husbandModel)->GetColModel()->GetBoundRadius(), -1, nullptr, true, true, true)) {
        return;
    }

    bool groundFound{};
    const auto groundZ = CWorld::FindGroundZFor3DCoord(CVector{ pos.x, pos.y, pos.z + 1.f }, &groundFound, nullptr);
    if (!groundFound) {
        return;
    }
    const CVector spawnPos{ pos.x, pos.y, MaxZ(pos.z, groundZ, 1.f) };

    if (!CModelInfo::GetModelInfo(husbandModel)->GetRwObject()) {
        return;
    }
    CPed* const husband = CPopulation::AddPed(PED_TYPE_CIVMALE, husbandModel, spawnPos, true);
    if (!husband) {
        return;
    }
    CVisibilityPlugins::SetClumpAlpha(husband->GetRpClump(), 0);

    // BUG: `husband` is leaked here (though he's in the world already, so he'll get removed eventually)
    if (!CModelInfo::GetModelInfo(wifeModel)->GetRwObject()) {
        return;
    }
    CPed* const wife = CPopulation::AddPed(PED_TYPE_CIVFEMALE, wifeModel, spawnPos, true);
    if (!wife) {
        return;
    }

    // If either of them walks slowly (or their walk speed differs too much) => We're done
    const auto wifeWalkSpeed = wife->GetWalkAnimSpeed();
    const auto husbandWalkSpeed = husband->GetWalkAnimSpeed();
    if (wifeWalkSpeed < 0.75f || husbandWalkSpeed < 0.75f) {
        return;
    }
    if (std::abs(static_cast<x87d>(wifeWalkSpeed) - static_cast<x87d>(husbandWalkSpeed)) > static_cast<double>(0.45f)) {
        return;
    }

    const auto SetCoupleTask = [](CPed* ped, CPed* partner, bool isLeader) {
        ped->GetTaskManager().SetTask(new CTaskComplexBeInCouple{ partner, isLeader, true, true, 10.f }, TASK_PRIMARY_PRIMARY);
    };
    if (wifeWalkSpeed > husbandWalkSpeed) {
        SetCoupleTask(husband, wife, false);
        SetCoupleTask(wife, husband, true);
    } else {
        SetCoupleTask(wife, husband, false);
        SetCoupleTask(husband, wife, true);
    }

    // Move the wife next to the husband
    const auto wifeNewPos = husband->GetPosition() + CVector{ CTaskComplexFollowLeaderInFormation::ms_offsets.Offsets[4] };
    groundFound = false;
    const auto wifeGroundZ = CWorld::FindGroundZFor3DCoord(CVector{ wifeNewPos.x, wifeNewPos.y, wifeNewPos.z + 1.f }, &groundFound, nullptr);
    if (!groundFound) {
        CPopulation::RemovePed(husband);
        CPopulation::RemovePed(wife);
        return;
    }
    wife->SetPosn(wifeNewPos.x, wifeNewPos.y, MaxZ(wifeNewPos.z, wifeGroundZ, 1.f));

    // NOTE: The return value isn't checked, and `wifeNewPos.z` isn't the adjusted one
    CEntity* hitEntities[3]{};
    CPedPlacement::IsPositionClearForPed(wifeNewPos, CModelInfo::GetModelInfo(wifeModel)->GetColModel()->GetBoundRadius(), 3, hitEntities, true, true, true);
    for (const auto* const hit : hitEntities) {
        if (hit && hit != husband && hit != wife) { // Blocked by something
            CPopulation::RemovePed(husband);
            CPopulation::RemovePed(wife);
            return;
        }
    }
    CVisibilityPlugins::SetClumpAlpha(wife->GetRpClump(), 0);
}

//! Are all the models (and the weapons' models) needed by the cop loaded?
bool AreCopResourcesLoaded(eCopType copType) {
    const auto IsWeaponModelLoaded = [](eWeaponType weaponType) {
        return CStreaming::IsModelLoaded(CWeaponInfo::GetWeaponInfo(weaponType, eWeaponSkill::STD)->m_nModelId1);
    };
    switch (copType) {
    case COP_TYPE_FBI:
        return CStreaming::IsModelLoaded(MODEL_FBI)
            && IsWeaponModelLoaded(WEAPON_MP5);
    case COP_TYPE_SWAT1:
        return CStreaming::IsModelLoaded(MODEL_SWAT)
            && IsWeaponModelLoaded(WEAPON_MICRO_UZI);
    case COP_TYPE_ARMY:
        return CStreaming::IsModelLoaded(MODEL_ARMY)
            && IsWeaponModelLoaded(WEAPON_MP5)
            && IsWeaponModelLoaded(WEAPON_GRENADE);
    default:
        return true;
    }
}

//! Tries to make `ped` sunbathe (and creates a towel for them, if needed). Returns true if the ped doesn't need its default tasks.
bool TryMakePedSunbathe(CPed* ped, const CVector& pos) {
    // Find the ground below the ped
    CColPoint groundCP;
    CEntity*  groundEntity{};
    CWorld::ProcessVerticalLine(CVector{ pos.x, pos.y, pos.z + 2.f }, pos.z - 2.f, groundCP, groundEntity, true, false, false, false, false, false, nullptr); // NOTE: Return value isn't used
    if (!groundEntity) {
        return false;
    }

    // Is it a beach (or grass, or are we in beach party mode)?
    const auto surface = groundCP.m_nSurfaceTypeB;
    if (   !g_surfaceInfos.IsBeach(surface)
        && surface != SURFACE_CONCRETE_BEACH
        && surface != SURFACE_PARKGRASS
        && !CCheat::IsActive(CHEAT_BEACH_PARTY)
    ) {
        return false;
    }
    if (!CanSunbathe() && !CCheat::IsActive(CHEAT_BEACH_PARTY)) {
        return false;
    }

    // Is there enough room?
    bool       isClear = true;
    CEntity*   hitEntities[2]{};
    if (CPedPlacement::IsPositionClearForPed(pos, 3.f, 2, hitEntities, true, true, true)) {
        for (const auto* const hit : hitEntities) {
            if (hit && hit != ped) {
                isClear = false;
            }
        }
    }
    const bool createTowel = surface != SURFACE_PARKGRASS;
    if (!isClear) {
        return false;
    }

    // From here on the ped is a sunbather, no matter what
    const CVector pedPos = ped->GetPosition();
    CColPoint     towelCP;
    CEntity*      towelEntity{};
    if (!CWorld::ProcessVerticalLine(CVector{ pedPos.x, pedPos.y, pedPos.z + 10.f }, -10.f, towelCP, towelEntity, true, false, false, false, true, false, nullptr)) {
        return true;
    }

    // BUG: (nx + ny) * 0.0f + nz is just `nz`, probably they meant something else (maybe `normal.Magnitude2D() * 0.f`)
    const auto& normal = towelCP.m_vecNormal;
    if (!((static_cast<x87d>(normal.x) + static_cast<x87d>(normal.y)) * (x87d)0.0 + static_cast<x87d>(normal.z) > static_cast<double>(0.95f))) {
        return true;
    }

    const float heading = CGeneral::GetRandomNumberInRange(0.f, 1.f) * (std::numbers::pi_v<float> * 2.f);
    ped->m_fAimingRotation = heading;
    ped->m_fCurrentRotation = heading;
    ped->SetHeading(heading);

    CObject* towel = nullptr;
    if (createTowel) {
        const CVector towelPos{ pedPos.x, pedPos.y, towelCP.m_vecPoint.z + 0.04f };
        towel = CreateBeachToy(towelPos, 0xB);
        if (towel) {
            towel->SetHeading(heading);

            // Orient the towel to the ground
            auto& towelMat = towel->GetMatrix();
            towelMat.GetUp() = normal;
            towelMat.GetRight() = CrossProduct(towelMat.GetUp(), towelMat.GetForward());
            towelMat.GetForward() = CrossProduct(towelMat.GetUp(), towelMat.GetRight());
            towel->UpdateRwMatrix();
            towel->UpdateRwFrame();

            // Sometimes also put a beach toy next to the towel
            if ((rand() & 3) == 0) {
                CVector toyPos = towelPos;
                toyPos += towelMat.GetRight() * CGeneral::GetRandomNumberInRange(-0.5f, 0.5f);
                toyPos += towelMat.GetForward() * CGeneral::GetRandomNumberInRange(-1.f, 1.f);
                CreateBeachToy(toyPos, 6);
            }
        }
    }

    // NOTE: `towel` can be null here
    ped->GetTaskManager().SetTask(new CTaskComplexSunbathe{ towel, (rand() & 3) == 0 }, TASK_PRIMARY_PRIMARY);

    return true;
}

//! Gives the ped its default tasks (if it isn't a sunbather)
void SetupDefaultPedTasks(CPed* ped, ePedType pedType) {
    if (!CGameLogic::LaRiotsActiveHere()) {
        CTheScripts::ScriptsForBrains.CheckIfNewEntityNeedsScript(ped, 0, nullptr);
        return;
    }

    auto& tmgr = ped->GetTaskManager();
    if ((rand() & 3) == 0) {
        if (pedType == PED_TYPE_COP) {
            return;
        }

        // Looting
        const auto tv = new CObject(ModelIndices::MI_TELLY, true);
        CWorld::Add(tv);
        tmgr.SetTask(CTaskComplexWander::GetWanderTaskByPedType(ped), TASK_PRIMARY_DEFAULT);

        const CVector tvOffset{ 0.f, 0.45f, 0.35f };
        tmgr.SetTaskSecondary(
            new CTaskSimpleHoldEntity{ tv, &tvOffset, 1, 1, ANIM_ID_CRRY_PRTIAL, ANIM_GROUP_CARRY, false },
            TASK_SECONDARY_PARTIAL_ANIM
        );
    } else {
        tmgr.SetTask(
            new CTaskComplexWanderCriminal{ PEDMOVE_RUN, static_cast<uint8>(CGeneral::GetRandomNumberInRange(0, 8)), true },
            TASK_PRIMARY_DEFAULT
        );
    }
}

//! Creates `numPeds` peds of type `pedType` and model `pedModel` (or a cop type, if `pedType` is a cop) around `pos`
void AddPedsToPopulation(ePedType pedType, eModelID pedModel, int32 numPeds, CVector pos, const CVector& playerCentre) {
    CPed* firstPed = nullptr;
    for (int32 i = 0; i < numPeds; i++) {
        // Make sure everything's loaded
        if (pedType == PED_TYPE_COP) {
            if (!AreCopResourcesLoaded(static_cast<eCopType>(pedModel))) {
                return;
            }
        } else if (!CModelInfo::GetModelInfo(pedModel)->GetRwObject()) {
            return;
        }

        pos.z += 0.7f;

        // Place all peds, but the first around the first one
        (void)rand(); // NOTE: Result is unused (`i < numPeds` always holds here)
        if (firstPed) {
            const float maxOffset = (1.f + static_cast<float>(i)) * 0.75f;
            const float minOffset = static_cast<float>(i) * 0.75f;

            float dx = CGeneral::GetRandomNumberInRange(minOffset, maxOffset);
            float dy = CGeneral::GetRandomNumberInRange(minOffset, maxOffset);
            if (rand() & 1) {
                dx = -dx;
            }
            if (rand() & 1) {
                dy = -dy;
            }
            const auto& firstPedPos = firstPed->GetPosition();
            pos.x = dx + firstPedPos.x;
            pos.y = dy + firstPedPos.y;
        }

        if (!CPedPlacement::IsPositionClearForPed(pos, -1.f, -1, nullptr, true, true, true)) {
            return;
        }

        if (i + 1 < numPeds) { // Not the last one => Need to adjust the Z
            bool groundFound{};
            const auto groundZ = CWorld::FindGroundZFor3DCoord(CVector{ pos.x, pos.y, pos.z + 2.f }, &groundFound, nullptr);
            if (!groundFound) {
                return;
            }
            pos.z = MaxZ(pos.z, groundZ, 0.7f);
        }

        // Is it OK to create the ped here?
        bool canCreate = true;
        if (TheCamera.IsSphereVisible(pos, 2.f)) {
            const auto dist = Distance2D(pos, playerCentre);
            if (static_cast<x87d>(CPopulation::PedCreationDistMultiplier()) * (x87d)42.5 > static_cast<double>(dist)) { // Too close, and visible
                canCreate = false;
            }
        }
        if (canCreate) { // NOTE: The original code does the skater check only if the above wasn't true
            if (CModelInfo::GetPedModelInfo(pedModel)->GetPedStatType() == ePedStats::SKATER) {
                canCreate = CPopulation::IsSkateable(pos);
            }
        }

        // Sunbathers only at day time
        if (CPopulation::IsSunbather(pedModel) && (CClock::ms_nGameClockHours < 8 || CClock::ms_nGameClockHours > 19)) {
            canCreate = false;
        }

        if (pedType == PED_TYPE_DEALER) {
            if (!canCreate) {
                return;
            }
            if (CPopulation::FindDistanceToNearestPedOfType(pedType, pos) < 20.f) {
                return;
            }
        }
        if (!canCreate) {
            return;
        }

        // NOTE: This is dead code, as gangs are placed elsewhere (see `AddToPopulation`)
        if (   pedType >= PED_TYPE_GANG1 && pedType <= PED_TYPE_GANG10
            && pedType != PED_TYPE_GANG2 // Grove Street
            && pos.x > 2400.f && pos.x < 2540.f
            && pos.y > -1730.f && pos.y < -1625.f
        ) {
            return;
        }

        CPed* const ped = CPopulation::AddPed(pedType, pedModel, pos, true);

        if (!(CPopulation::IsSunbather(pedModel) && (rand() & 3) != 0 && TryMakePedSunbathe(ped, pos))) {
            SetupDefaultPedTasks(ped, pedType);
        }

        if (i == 0) {
            firstPed = ped;
        }
        CVisibilityPlugins::SetClumpAlpha(ped->GetRpClump(), 0);
    }
}
} // namespace AddToPopulationDetail

// 0x614720
bool CPopulation::AddToPopulation(float minRadius, float maxRadius, float minRadiusClose, float maxRadiusClose) {
    SH14_CAR("AddToPopulation", "r=%.9g,%.9g,%.9g,%.9g", (double)minRadius, (double)maxRadius, (double)minRadiusClose, (double)maxRadiusClose);
    ZoneScoped;

    using namespace AddToPopulationDetail;

    if (CGangWars::DontCreateCivilians() || CCheat::IsActive(CHEAT_REDUCED_TRAFFIC)) { // Ghost town cheat
        SH18_ROW("A:ret", "reason=gangwar_or_ghosttown gangWarState=%d reducedTraffic=%d ret=0", (int)CGangWars::State, (int)CCheat::IsActive(CHEAT_REDUCED_TRAFFIC));
        return false;
    }

    auto& playerInfo = CWorld::Players[CWorld::PlayerInFocus];
    const CVector playerCentre = FindPlayerCentreOfWorld(CWorld::PlayerInFocus);

    // Should we create a cop? (Because the player's wanted, and there are not enough cops around)
    bool createCop = false;
    {
        const auto* const playerPed = playerInfo.m_pPed;
        const auto* const wanted    = playerPed->GetPlayerWanted();
        if (   wanted->m_WantedLevel > eWantedLevel::WANTED_LEVEL_2
            && ms_nNumCop < wanted->m_MaxCopsInPursuit
            && !CGangWars::GangWarFightingGoingOn()
            && !playerPed->bInVehicle
        ) {
            const auto numCars = static_cast<int32>(
                  CCarCtrl::NumAmbulancesOnDuty
                + CCarCtrl::NumFireTrucksOnDuty
                + CCarCtrl::NumParkedCars
                + CCarCtrl::NumMissionCars
                + CCarCtrl::NumRandomCars
                + CCarCtrl::NumLawEnforcerCars
            );
            if (   CCarCtrl::NumLawEnforcerCars >= wanted->m_MaxCopCarsInPursuit
                || static_cast<x87d>(playerInfo.m_nCarDensityForCurrentZone) * static_cast<x87d>(s_CopsNeededCarDensityScale) <= static_cast<double>(CCarCtrl::NumRandomCars)
                || numCars >= s_CopsNeededTotalCarsThreshold
            ) {
                createCop = true;
                minRadius = PedCreationDistMultiplier() * 42.5f;
                maxRadius = PedCreationDistMultiplier() * 50.5f;
            }
        }
    }
    if (CGameLogic::LaRiotsActiveHere() && PedDensityMultiplier > 0.1f && ms_nNumCop < 1u) {
        createCop = true;
    }

    // Maximum number of peds
    auto maxPeds = static_cast<float>(static_cast<int32>(MaxNumberOfPedsInUse));
    (void)CDarkel::FrenzyOnGoing(); // NOTSA: Result isn't used by the original
    const auto pedsAllowedByPopCycle = static_cast<x87d>(CPopCycle::m_NumOther_Peds) + CPopCycle::m_NumCops_Peds + CPopCycle::m_NumGangs_Peds + CPopCycle::m_NumDealers_Peds;
    if (!(static_cast<double>(maxPeds) < pedsAllowedByPopCycle)) {
        maxPeds = static_cast<float>(pedsAllowedByPopCycle);
    }
    if (CGame::currArea != AREA_CODE_NORMAL_WORLD) {
        maxPeds = static_cast<float>(static_cast<int32>(NumberOfPedsInUseInterior));
    }
    const auto fewerPedsScale = CCullZones::FewerPeds() ? 0.6f : 1.f;
    const auto targetNumPeds  = static_cast<x87d>(fewerPedsScale) * PedDensityMultiplier * maxPeds;

    // NOTE: Returns true if there are less peds than there should be - even if we've failed to create one
    const bool result = static_cast<double>(static_cast<int32>(ms_nTotalPeds)) < targetNumPeds;
    SH18_ROW("A:gate", "createCop=%d wantedLevel=%d numCop=%u maxCopsInPursuit=%d totalPeds=%u maxNumberOfPedsInUse=%u maxPeds=%.9g popCycle(other=%.9g cops=%.9g gangs=%.9g dealers=%.9g) pedsAllowedByPopCycle=%.9g currAreaNormal=%d interiorPeds=%u fewerPedsScale=%.9g pedDensity=%.9g targetNumPeds=%.9g result=%d",
        (int)createCop, (int)playerInfo.m_pPed->GetPlayerWanted()->m_WantedLevel, (unsigned)ms_nNumCop, (int)playerInfo.m_pPed->GetPlayerWanted()->m_MaxCopsInPursuit, (unsigned)ms_nTotalPeds, (unsigned)MaxNumberOfPedsInUse, (double)maxPeds,
        (double)CPopCycle::m_NumOther_Peds, (double)CPopCycle::m_NumCops_Peds, (double)CPopCycle::m_NumGangs_Peds, (double)CPopCycle::m_NumDealers_Peds, (double)pedsAllowedByPopCycle, (int)(CGame::currArea == AREA_CODE_NORMAL_WORLD), (unsigned)NumberOfPedsInUseInterior, (double)fewerPedsScale, (double)PedDensityMultiplier, (double)targetNumPeds, (int)result);
    if (!result && !createCop) {
        SH18_ROW("A:ret", "reason=totalPeds>=target ret=0");
        return false;
    }

    ePedType pedType{};
    eModelID pedModel{}; // NOTE: For cops this is the `eCopType`
    int32    numPeds{};
    eModelID husbandModel = MODEL_INVALID;
    eModelID wifeModel    = MODEL_INVALID;
    if (createCop) {
        pedType  = PED_TYPE_COP;
        pedModel = static_cast<eModelID>(COP_TYPE_CITYCOP);
        numPeds  = 1;
    } else {
        // No gangs and cops up high (above 950)
        const bool noGangsAndCops = playerCentre.z > 950.f;
        [[maybe_unused]] const auto shR0 = SH18_RC();
        const bool shFnp = CPopCycle::FindNewPedType(pedType, pedModel, noGangsAndCops, noGangsAndCops);
        SH18_ROW("A:fnpt", "ok=%d pedType=%d model=%d r0=%llu r1=%llu", (int)shFnp, (int)pedType, (int)pedModel, shR0, SH18_RC());
        if (!shFnp) {
            SH18_ROW("A:ret", "reason=FindNewPedType_failed ret=%d", (int)result);
            return result;
        }

        // Sometimes create a couple
        if ((pedType == PED_TYPE_CIVMALE || pedType == PED_TYPE_CIVFEMALE) && CGeneral::GetRandomNumberInRange(0.f, 1.f) > 0.9f) {
            ChooseCivilianCoupleOccupations(husbandModel, wifeModel);
            if (husbandModel == MODEL_INVALID || wifeModel == MODEL_INVALID) {
                SH18_ROW("A:ret", "reason=couple_invalid ret=%d", (int)result);
                return result;
            }
            pedType = CModelInfo::GetPedModelInfo(husbandModel)->GetPedType();
        }

        if (m_AllRandomPedsThisType > 0) { // Cheat
            pedType = static_cast<ePedType>(m_AllRandomPedsThisType);
        }

        numPeds = pedType >= PED_TYPE_GANG1 && pedType <= PED_TYPE_GANG10
            ? GetNumGangMembersToPlace()
            : 1;
    }

    // Gangs are created further away
    const bool isGang = pedType >= PED_TYPE_GANG1 && pedType <= PED_TYPE_GANG10;
    float minDist1 = minRadius;
    float maxDist1 = maxRadius;
    if (isGang) {
        minDist1 += 30.f;
        maxDist1 += 30.f;
    }

    // Find a place for them
    CVector      pos{};
    CNodeAddress addr1{}, addr2{};
    float        orientation{};
    const auto shRc0 = SH13_RC();
    const bool shLow = pedType == PED_TYPE_COP && FindPlayerWanted(-1)->m_WantedLevel > eWantedLevel::WANTED_CLEAN;
    const bool shPccOk = ThePaths.GeneratePedCreationCoors(
        playerCentre.x, playerCentre.y,
        minDist1, maxDist1,
        minRadiusClose, maxRadiusClose,
        &pos,
        &addr1, &addr2,
        &orientation,
        shLow,
        nullptr
    );
    SH13_PCC(shRc0, shPccOk, playerCentre.x, playerCentre.y, minDist1, maxDist1, minRadiusClose, maxRadiusClose, pos, addr1, addr2, orientation, shLow);
    if (!shPccOk) {
        SH18_ROW("A:ret", "reason=GeneratePedCreationCoors_failed ret=%d", (int)result);
        return result;
    }

    // Peds are created less often at nodes with a lower spawn probability
    const uint32 spawnProb1 = ThePaths.GetPathNode(addr1)->m_nSpawnProbability;
    const uint32 spawnProb2 = ThePaths.GetPathNode(addr2)->m_nSpawnProbability;
    if (static_cast<uint32>(rand() & 0xF) > std::min(spawnProb1, spawnProb2)) {
        SH18_ROW("A:ret", "reason=spawnProb spawnProb1=%u spawnProb2=%u ret=%d", (unsigned)spawnProb1, (unsigned)spawnProb2, (int)result);
        return result;
    }
    ThePaths.FindPedCreationPosBetweenNodes(addr1, addr2, rand(), &pos.x, &pos.y); // 0x44DA30

    if (isGang) {
        PlaceGangMembers(pedType, static_cast<uint32>(numPeds), pos);
    } else if (husbandModel == MODEL_INVALID || wifeModel == MODEL_INVALID) {
        AddPedsToPopulation(pedType, pedModel, numPeds, pos, playerCentre);
    } else {
        AddCoupleToPopulation(husbandModel, wifeModel, pos);
    }

    SH18_ROW("A:ret", "reason=placed isGang=%d numPeds=%d pedType=%d ret=%d totalPedsAfterPlace=%u", (int)isGang, (int)numPeds, (int)pedType, (int)result, (unsigned)ms_nTotalPeds);
    return result;
}

// 0x615970
int32 CPopulation::GeneratePedsAtAttractors(
    CVector pos,
    float   minRadius,
    float   maxRadius,
    float   minRadiusClose,
    float   maxRadiusClose,
    int32   decisionMaker,
    int32   numPedsToCreate
) {
    ZoneScoped;
#ifdef NOTSA_STATEHASH
    char shArgs_[160]; if (notsa::rr::Sh13PopLog()) { std::snprintf(shArgs_, sizeof shArgs_, "pos=%.9g,%.9g,%.9g r=%.9g,%.9g,%.9g,%.9g dm=%d want=%d", pos.x, pos.y, pos.z, minRadius, maxRadius, minRadiusClose, maxRadiusClose, (int)decisionMaker, (int)numPedsToCreate); } else { shArgs_[0] = 0; }
#endif
    SH13_ATTR("G GeneratePedsAtAttractors", shArgs_);

    if (!numPedsToCreate) {
        return 0;
    }

    CEntity* entitiesInRng[512];
    int16    numEntitiesInRng{};
    CWorld::FindObjectsInRange(pos, maxRadius, false, &numEntitiesInRng, (int16)std::size(entitiesInRng), entitiesInRng, true, false, false, true, false);
#ifdef NOTSA_STATEHASH
    // SH6 NOTSA_SH_ATTRLOG (portable/attrlog.h): every call during a wanted recorded frame logs the entities in range (E rows)
    static int s_attrCalls = 0;
    FILE* const attrLog = notsa::rr::AttrLog();
    const int   attrCall = attrLog ? s_attrCalls++ : -1;
    if (attrLog) {
        const int  rf = notsa::rr::LoadLogRecFrame();
        const auto rc = (unsigned long long)notsa::rr::RandCountNow();
        std::fprintf(attrLog, "%d %llu C %d pos=%.3f,%.3f,%.3f n=%d minR=%.3f maxR=%.3f minRc=%.3f maxRc=%.3f dm=%d want=%d\n", rf, rc, attrCall, pos.x, pos.y, pos.z, numEntitiesInRng, minRadius, maxRadius, minRadiusClose, maxRadiusClose, decisionMaker, numPedsToCreate);
        for (int16 k{}; k < numEntitiesInRng; k++) {
            const auto e  = entitiesInRng[k];
            const auto mi = e->GetModelInfo();
            int nAttr = 0;
            for (int32 x = 0; x < mi->m_n2dfxCount; x++) {
                nAttr += mi->Get2dEffect(x)->m_Type == EFFECT_ATTRACTOR;
            }
            std::fprintf(attrLog, "%d %llu E %d %d %s %d %d %d\n", rf, rc, (int)k, e->GetModelIndex(), mi->GetModelNameAsString().c_str(), (int)mi->m_n2dfxCount, nAttr, (int)(e->GetRwObject() != nullptr));
        }
        std::fflush(attrLog);
    }
#endif
    if (!numEntitiesInRng) {
        return 0;
    }

    // 0x615AC3..0x615B8B: the exe compares the real distance (float, sqrt of z^2 + y^2 + x^2) with the radii: min < dist < max (both strict)
    const auto IsEffectInRadius = [&](CVector effectPos) {
        const CVector d    = pos - effectPos;
        const float   dist = std::sqrt(d.z * d.z + d.y * d.y + d.x * d.x);
        const bool    vis  = TheCamera.IsSphereVisible(effectPos, 2.f);
        const float   min  = vis ? minRadius : minRadiusClose;
        const float   max  = vis ? maxRadius : maxRadiusClose;
        return dist > min && dist < max;
    };

    // Exe loop shape (0x6159E0..0x615C57): the pass counter `i` (limit 12) is reset to 0 by every created ped, so 12 consecutive passes without a new ped end
    // the search; every entity iteration first re-checks the remaining count (0x615A00 `test esi, esi; je end`); decisionMaker == -1 returns right after the first
    // ped (0x615C1E `cmp ebx, -1; je 0x615C57`). (The port counted 12 passes in total and only left the inner loop.)
    int32 numPedsCreated{};
    for (size_t i{}; i < 12; i++) {
        for (int16 o{}; o < numEntitiesInRng; o++) {
            if (!numPedsToCreate) {
                return numPedsCreated;
            }
            const auto ent = entitiesInRng[o];
            assert(ent);
#ifdef NOTSA_STATEHASH
            const auto shVisit = [&](const char* result, int drawn = -1, unsigned long long r0 = 0, unsigned long long r1 = 0) {
                if (attrLog) {
                    const auto mi = ent->GetModelInfo();
                    int nAttr = 0;
                    for (int32 x = 0; x < mi->m_n2dfxCount; x++) {
                        nAttr += mi->Get2dEffect(x)->m_Type == EFFECT_ATTRACTOR;
                    }
                    std::fprintf(attrLog, "%d %llu V %d %d %d %d %s rw=%d n2dfx=%d nattr=%d drawn=%d r0=%llu r1=%llu %s\n", notsa::rr::LoadLogRecFrame(), (unsigned long long)notsa::rr::RandCountNow(), attrCall, (int)i, (int)o, ent->GetModelIndex(), mi->GetModelNameAsString().c_str(), (int)(ent->GetRwObject() != nullptr), (int)mi->m_n2dfxCount, nAttr, drawn, r0, r1, result);
                    std::fflush(attrLog);
                }
            };
#endif
            if (!ent->GetRwObject()) {
#ifdef NOTSA_STATEHASH
                shVisit("skip:norw");
#endif
                continue;
            }
            if (static_cast<int32>(CGame::currArea) != static_cast<int32>(static_cast<uint8>(ent->GetAreaCode()))) { // 0x615A17: exact match only (IsInCurrentArea also lets area 13 through)
#ifdef NOTSA_STATEHASH
                shVisit("skip:area");
#endif
                continue;
            }
#ifdef NOTSA_STATEHASH
            const unsigned long long shR0 = (unsigned long long)notsa::rr::RandCountNow();
#endif
            auto* const attractor = notsa::cast_if_present<C2dEffectPedAttractor>(ent->GetRandom2dEffect(EFFECT_ATTRACTOR, true));
#ifdef NOTSA_STATEHASH
            const unsigned long long shR1 = (unsigned long long)notsa::rr::RandCountNow();
            int shDrawn = -1;
            if (attrLog && attractor) {
                const auto mi = ent->GetModelInfo();
                for (int32 x = 0; x < mi->m_n2dfxCount; x++) {
                    if (static_cast<const void*>(mi->Get2dEffect(x)) == static_cast<const void*>(attractor)) { shDrawn = x; }
                }
                std::fprintf(attrLog, "%d %llu D %d %d %d %d %d %llu %llu\n", notsa::rr::LoadLogRecFrame(), shR1, attrCall, (int)i, (int)o, ent->GetModelIndex(), shDrawn, shR0, shR1);
                std::fflush(attrLog);
            }
#endif
            if (!attractor) {
#ifdef NOTSA_STATEHASH
                shVisit("skip:noattractor", shDrawn, shR0, shR1);
#endif
                continue;
            }
            if (!IsCorrectTimeOfDayForEffect(*attractor)) {
#ifdef NOTSA_STATEHASH
                shVisit("skip:timeofday", shDrawn, shR0, shR1);
#endif
                continue;
            }
            if (attractor->m_nFlags & 1) {
                if (!ent->GetIsTypeObject()) {
#ifdef NOTSA_STATEHASH
                    shVisit("skip:disabled_notobject", shDrawn, shR0, shR1);
#endif
                    continue;
                }
                if (!ent->AsObject()->objectFlags.bEnableDisabledAttractors) {
#ifdef NOTSA_STATEHASH
                    shVisit("skip:disabled_noenable", shDrawn, shR0, shR1);
#endif
                    continue;
                }
            }

            const auto effectPosWS = ent->GetMatrix().TransformPoint(attractor->m_Pos); // ws = world space
            if (!IsEffectInRadius(effectPosWS)) {
#ifdef NOTSA_STATEHASH
                shVisit("skip:radius", shDrawn, shR0, shR1);
#endif
                continue;
            }

            const auto usePoliceModel = bInPoliceStation
                && CGeneral::GetRandomNumberInRange(0, 100) <= 70 // 0x615B94: the int version of the roll (RandomBool uses the float one)
                && PedMICanBeCreatedAtThisAttractor(CStreaming::GetDefaultCopModel(), attractor->m_szScriptName);

            const auto model = usePoliceModel
                ? CStreaming::GetDefaultCopModel()
                : ChooseCivilianOccupation(
                    false,
                    false,
                    ANIM_GROUP_NONE,
                    MODEL_INVALID,
                    ePedStats::NONE,
                    true,
                    true,
                    true,
                    attractor->m_szScriptName
                );

            if (usePoliceModel) {
                decisionMaker = 1; // TODO: Shouldn't this be local to this iteration instead? Right now this will presist into all futher iterations...
            }

            if (model <= 0 || model == MODEL_MALE01) { // 0x615BE3 `test eax, eax; jle` / 0x615BE7 `cmp eax, 7`
#ifdef NOTSA_STATEHASH
                shVisit("skip:badmodel", shDrawn, shR0, shR1);
#endif
                continue;
            }

            if (!AddPedAtAttractor(model, attractor, effectPosWS, ent, decisionMaker)) {
#ifdef NOTSA_STATEHASH
                shVisit("skip:addped_failed", shDrawn, shR0, shR1);
#endif
                continue;
            }
#ifdef NOTSA_STATEHASH
            shVisit("created", shDrawn, shR0, shR1);
#endif

            numPedsCreated++;

            if (decisionMaker == -1) {
                return numPedsCreated;
            }

            numPedsToCreate--;
            i = (size_t)-1; // 0x615C2E: `mov [esp+0x2c], 0` - the pass counter restarts (the `i++` of the for turns this into 0 for the next pass)
        }
    }

    return numPedsCreated;
}

// 0x615C90
void CPopulation::GeneratePedsAtStartOfGame() {
    ZoneScoped;

    const auto minRadius = 10.f, maxRadius = 50.5f * PedCreationDistMultiplier();
    
    for (int32 i = 100; i --> 0;) { // "down to" operator in use
        UpdatePedCounts();
        ms_nTotalPeds -= ms_nTotalCarPassengerPeds; // NOTE/TODO: I wonder why this part isnt in `UpdatePedCounts()`

        AddToPopulation(minRadius, maxRadius, minRadius, maxRadius);
    }

    GeneratePedsAtAttractors(FindPlayerCentreOfWorld(), minRadius, maxRadius, minRadius, maxRadius, -1, 1);
}

// 0x615DC0
void CPopulation::ManageObject(CObject* object, const CVector& posn) {
    if (!object->CanBeDeleted()) {
        return;
    }

    // Distance (summation order as in the original)
    const auto DistTo = [&](const CVector& from) {
        const auto d = from - posn;
        return std::sqrt(d.z * d.z + d.y * d.y + d.x * d.x);
    };

    const auto RemoveObject = [&] {
        CWorld::Remove(object);
        delete object;
    };

    const float dist = DistTo(object->GetPosition());

    // Non-temporary objects: Convert to dummy objects if they're far enough
    if (object->m_nObjectType != OBJECT_TEMPORARY) {
        const float distToDummy = object->m_pDummyObject
            ? DistTo(object->m_pDummyObject->GetPosition())
            : 100000.f;

        const float maxDist = (object->m_nModelIndex == ModelIndices::MI_SAMSITE || object->m_nModelIndex == ModelIndices::MI_SAMSITE2)
            ? 750.f
            : 80.f;
        // exe 0x615FC6-0x615FE3: `fcomp; test ah,0x41; jne` returns for <= AND for NaN; `fcomp; test ah,5; jp` converts only for an ordered `FindDummyDist < distToDummy`
        if (!(dist > maxDist)) {
            return;
        }
        if (!(FindDummyDistForModel((eModelID)object->m_nModelIndex) < distToDummy)) {
            return;
        }
        ConvertToDummyObject(object);
        return;
    }

    // Temporary objects (e.g. debris)
    const auto Mi = [](ModelIndex mi) { return (uint16)(eModelID)mi; };
    const uint16 modelId = object->m_nModelIndex;
    if (   modelId == Mi(ModelIndices::MI_ROADWORKBARRIER1)
        || modelId == Mi(ModelIndices::MI_ROADBLOCKFUCKEDCAR1)
        || modelId == Mi(ModelIndices::MI_ROADBLOCKFUCKEDCAR2)
        || modelId == Mi(ModelIndices::MI_BEACHBALL)
    ) {
        if (dist > 120.f) {
            RemoveObject();
        }
        return;
    }

    if (modelId >= Mi(ModelIndices::MI_BEACHTOWEL01) && modelId <= Mi(ModelIndices::MI_BEACHTOWEL04)) {
        // exe 0x615E74-0x615E99: `fcom; test ah,0x41; je` removes only for an ordered dist > 64.5 (NaN does not); `fcomp; test ah,0x41; jne` returns for dist <= 35 and for NaN
        if (!(dist > 64.5f)) {
            if (!(dist > 35.f)) {
                return;
            }
            if (object->GetIsOnScreen()) {
                return;
            }
        }
        RemoveObject();
        return;
    }

    if (   dist > 54.5f
        || (dist > 25.f && !object->GetIsOnScreen())
        || CTimer::GetTimeInMS() > object->m_nRemovalTime
    ) {
        RemoveObject();
        return;
    }

    const auto rwObject = object->GetRwObject();
    if (!rwObject || rwObject->type != rpCLUMP) {
        return;
    }
    if (!object->objectFlags.bFadingIn) { // 0x400000
        return;
    }
    if (CVisibilityPlugins::GetClumpAlpha(reinterpret_cast<RpClump*>(rwObject)) == 0 || !object->IsVisible()) {
        RemoveObject();
    }
}

// 0x616000
void CPopulation::ManageDummy(CDummy* dummy, const CVector& posn) {
    if (!dummy->IsInCurrentArea() || !dummy->GetIsVisible()) {
        return;
    }
    // 0x616000: the exe compares the real distance (sqrt, summed z^2 + y^2 + x^2 at 24 bit precision) with the limit, not the squared ones
    const CVector d = dummy->GetPosition() - posn;
    const float dist = std::sqrt(d.z * d.z + d.y * d.y + d.x * d.x);
    if (!(dist < FindDummyDistForModel(dummy->GetModelId()))) {
        return;
    }
    ConvertToRealObject(static_cast<CDummyObject*>(dummy));
}

// 0x6160A0
void CPopulation::ManageAllPopulation() {
    const auto objPlyrIsHolding = [] {
        const auto holdEntityTask = notsa::dyn_cast_if_present<CTaskSimpleHoldEntity>(FindPlayerPed()->GetIntelligence()->GetTaskHold(false));
        return holdEntityTask
            ? holdEntityTask->GetHeldEntity()
            : nullptr;
    }();

    const auto& center = FindPlayerCentreOfWorld();

    for (auto& obj : NOTSA_EXE_OR(GetObjectPool()->GetAllValidReverse(), GetObjectPool()->GetAllValid())) {
        if (&obj != objPlyrIsHolding) {
            ManageObject(&obj, center);
        }
    }

    // exe 0x616146-0x61617D: the dummy pool is walked from the last slot down, like the object pool above
    for (auto& dummy : NOTSA_EXE_OR(GetDummyPool()->GetAllValidReverse(), GetDummyPool()->GetAllValid())) {
        ManageDummy(&dummy, center);
    }
}

// 0x616190
void CPopulation::ManagePopulation() {
    ZoneScoped;
    constexpr auto framePopulation = 32;
    const auto& centre = FindPlayerCentreOfWorld();
    const uint32 batch = CTimer::m_FrameCounter % framePopulation;
    
    {
        ZoneScopedN("Manage Objects");
        auto* pool = GetObjectPool();
        const auto poolSize = pool->GetSize();
        const auto startIdx = (poolSize * batch) / framePopulation;
        const auto endIdx   = (poolSize * (batch + 1)) / framePopulation;
        for (auto i = startIdx; i < endIdx; ++i) {
            if (auto* obj = pool->GetAt(i)) {
                ManageObject(obj, centre);
            }
        }
    }
    
    {
        ZoneScopedN("Manage Dummies");
        auto* pool = GetDummyPool();
        const auto poolSize = pool->GetSize();
        const auto startIdx = (poolSize * batch) / framePopulation;
        const auto endIdx   = (poolSize * (batch + 1)) / framePopulation;
        for (auto i = startIdx; i < endIdx; ++i) {
            if (auto* dummy = pool->GetAt(i)) {
                ManageDummy(dummy, centre);
            }
        }
    }
    
    {
        ZoneScopedN("Manage Peds");
        auto* pool = GetPedPool();
        for (auto& ped : NOTSA_EXE_OR(GetPedPool()->GetAllValidReverse(), GetPedPool()->GetAllValid())) {
            ManagePed(&ped, centre);
        }
    }
}

// 0x616300
void CPopulation::RemovePedsIfThePoolGetsFull() {
    ZoneScoped;

    if (CTimer::GetFrameCounter() % 8 != 5) {
        return;
    }
    if (GetPedPool()->GetNoOfFreeSpaces() >= 8) {
        return;
    }
    // 0x616300: The closest ped (to the camera) that `CanBeDeleted` (so never the player, group members, ...), iterating from the last slot, strict `<`, starting at 1e7.
    // The distance is a real distance (sqrt) stored as a float; the sum is (z^2 + x^2) + y^2 (FPU precision control = 24 bit => x87d is float)
    const CVector campos = TheCamera.GetPosition();
    CPed*         closest = nullptr;
    float         closestDist = 10'000'000.f;
    for (auto& ped : NOTSA_EXE_OR(GetPedPool()->GetAllValidReverse(), GetPedPool()->GetAllValid())) {
        if (!ped.CanBeDeleted()) {
            continue;
        }
        const CVector d = campos - ped.GetPosition();
        const float   dist = std::sqrt(d.z * d.z + d.x * d.x + d.y * d.y);
        if (dist < closestDist) {
            closestDist = dist;
            closest     = &ped;
        }
    }
    if (closest) {
        RemovePed(closest);
    }
}

// 0x616420
void CPopulation::ConvertAllObjectsToDummyObjects() {
    for (auto& obj : NOTSA_EXE_OR(GetObjectPool()->GetAllValidReverse(), GetObjectPool()->GetAllValid())) {
        if (obj.m_nObjectType != OBJECT_GAME) {
            continue;
        }
        ConvertToDummyObject(&obj);
    }
}

// 0x616470
void CPopulation::PopulateInterior(int32 numPedsToCreate, CVector pos) {
    if (pos.z < 900.f) {
        return; // Not in interior
    }

    RemoveAllRandomPeds();
    CColStore::LoadCollision(pos, true);
    CStreaming::LoadAllRequestedModels(false);

    if (!numPedsToCreate) {
        return;
    }

    numPedsToCreate -= GeneratePedsAtAttractors(pos, 0.f, 150.f, 0.f, 150.f, 7, numPedsToCreate * 19 / 20); // 19 / 20 = 0.95
    
    for (size_t i{}; numPedsToCreate && i < 25; i++) {
        float   orientation{};
        CVector nodePos{};
        if (!ThePaths.GeneratePedCreationCoors_Interior(pos.x, pos.y, &nodePos, nullptr, nullptr, &orientation)) {
            continue;
        }

        ePedType ptype{};
        eModelID pmodel{};
        if (!CPopCycle::FindNewPedType(ptype, pmodel, true, true)) {
            continue;
        }

        // 0x616579: the ped is placed at the generated interior node (z + 0.9), not at the player's position
        nodePos.z += 0.9f;

        const auto ped = AddPed(ptype, pmodel, nodePos, true);

        numPedsToCreate--;

        ped->GetIntelligence()->SetPedDecisionMakerType(7);

        if (ped->m_nAnimGroup == CAnimManager::GetAnimationGroupIdByName("jogger")) { // TODO: Move `GetAnimationGroupId` out the loop?
            ped->m_nAnimGroup = CAnimManager::GetAnimationGroupIdByName("man");
        }
    }
}

// 0x616650
void CPopulation::Update(bool generatePeds) {
    ZoneScoped;

    CurrentWorldZone = []() -> uint32 {
        switch (CWeather::WeatherRegion) {
        case WEATHER_REGION_DEFAULT:
        case WEATHER_REGION_LA:
        case WEATHER_REGION_DESERT:
            return 0;
        case WEATHER_REGION_SF:
            return 1;
        case WEATHER_REGION_LV:
            return 2;
        default:
            NOTSA_UNREACHABLE();
            return CurrentWorldZone; // 0x616686: regions above 4 leave the value untouched
        }
    }();

    SH18_ROW("U:start", "generatePeds=%d replayMode=%d countDownAtStart=%d cutsceneProcessing=%d totalPeds=%u civM=%u civF=%u cop=%u emerg=%u totalCarPass=%u dontCreateRandomGang=%d onlyRandomGang=%d dontCreateRandomCops=%d moreCarsFewerPeds=%d pedDensity=%.9g pedDist=%.9g gdm=%.9g",
        (int)generatePeds, (int)CReplay::Mode, (int)m_CountDownToPedsAtStart, (int)CCutsceneMgr::IsCutsceneProcessing(), (unsigned)ms_nTotalPeds, (unsigned)ms_nNumCivMale, (unsigned)ms_nNumCivFemale, (unsigned)ms_nNumCop, (unsigned)ms_nNumEmergency, (unsigned)ms_nTotalCarPassengerPeds,
        (int)m_bDontCreateRandomGangMembers, (int)m_bOnlyCreateRandomGangMembers, (int)m_bDontCreateRandomCops, (int)m_bMoreCarsAndFewerPeds, (double)PedDensityMultiplier, (double)PedCreationDistMultiplier(), (double)TheCamera.m_fGenerationDistMultiplier);
    if (CReplay::Mode == MODE_PLAYBACK) {
        SH18_ROW("U:gate", "exit=replay");
        return;
    }

    {
        SH18_SCOPE(shS, "ManagePopulation", "-");
        ManagePopulation();
    }
    {
        SH18_SCOPE(shS, "RemovePedsIfThePoolGetsFull", "-");
        RemovePedsIfThePoolGetsFull();
    }

    if (m_CountDownToPedsAtStart) {
        SH24_CD("Population::Update --", (int)m_CountDownToPedsAtStart, (int)m_CountDownToPedsAtStart - 1);
        if (--m_CountDownToPedsAtStart == 0) {
            SH24_CD("GeneratePedsAtStartOfGame call", 0, 0);
            SH18_SCOPE(shS, "GeneratePedsAtStartOfGame", "-");
            GeneratePedsAtStartOfGame();
        }
        SH18_ROW("U:gate", "exit=countDownAtStart now=%d", (int)m_CountDownToPedsAtStart);
        return;
    }

    {
        SH18_SCOPE(shS, "UpdatePedCounts", "-");
        UpdatePedCounts();
    }

    SH18_ROW("U:gate", "cutsceneProcessing=%d generatePeds=%d totalPeds=%u (exit before AddToPopulation if cutscene || !generatePeds)", (int)CCutsceneMgr::IsCutsceneProcessing(), (int)generatePeds, (unsigned)ms_nTotalPeds);
    if (CCutsceneMgr::IsCutsceneProcessing() || !generatePeds) {
        return;
    }

    const auto pcdm = PedCreationDistMultiplier();
    const auto gdm  = TheCamera.m_fGenerationDistMultiplier;
    const float dists[]{
        pcdm * gdm * 42.5f,
        pcdm * gdm * 50.5f,
        pcdm * 25.f - 10.f,
        pcdm * 25.f
    };

    bool shAdd;
    {
        SH18_SCOPE(shS, "AddToPopulation", "r=%.9g,%.9g,%.9g,%.9g", (double)dists[0], (double)dists[1], (double)dists[2], (double)dists[3]);
        shAdd = AddToPopulation(dists[0], dists[1], dists[2], dists[3]);
        SH18_RET(shS, shAdd);
    }
    SH18_ROW("U:gate", "GeneratePedsAtAttractors called iff AddToPopulation()==true: addToPop=%d totalPeds=%u", (int)shAdd, (unsigned)ms_nTotalPeds);
    if (shAdd) {
        SH18_SCOPE(shS, "GeneratePedsAtAttractors", "canSeeOutside=%d totalPeds=%u", (int)CGame::CanSeeOutSideFromCurrArea(), (unsigned)ms_nTotalPeds);
        [[maybe_unused]] const auto shN = GeneratePedsAtAttractors(
            FindPlayerCentreOfWorld(),
            dists[0], dists[1],
            dists[2], dists[3],
            CGame::CanSeeOutSideFromCurrArea() ? -1 : 7,
            true
        );
        SH18_RET(shS, shN);
        SH18_ROW("U:gen", "created=%d totalPedsAfter=%u", (int)shN, (unsigned)ms_nTotalPeds);
    }
}

bool CPopulation::DoesCarGroupHaveModelId(int32 carGroupId, int32 modelId) {
    return notsa::contains(GetModelsInCarGroup(carGroupId), modelId);
}

// NOTSA
uint32 CPopulation::CalculateTotalNumGangPeds() {
    return notsa::accumulate(ms_nNumGang, 0u);
}

// NOTSA - Moved here for reuseability
void CPopulation::UpdatePedCounts() {
    ZoneScoped;
    SH13_POPSCOPE("CPopulation::UpdatePedCounts");

    ms_nTotalGangPeds = CalculateTotalNumGangPeds();
    ms_nTotalCivPeds = ms_nNumCivMale + ms_nNumCivFemale;
    ms_nTotalPeds = ms_nTotalCivPeds + ms_nTotalGangPeds + ms_nNumCop + ms_nNumEmergency;
}

// Initial values of the globals declared with NOTSA_GLOBAL_DECL in Population.h (detached mode; ignored in address mode)
namespace {
constexpr tPedGroupTranslationData PGT(int32 a, int32 b, int32 c) {
    return { { static_cast<ePopcyclePedGroup>(a), static_cast<ePopcyclePedGroup>(b), static_cast<ePopcyclePedGroup>(c) } };
}
}
NOTSA_GLOBAL_DEF(CPopulation, m_TranslationArray, 0x8D2540, (tPedGroupTranslationData[POPCYCLE_TOTAL_GROUPS]), {
    PGT(0, 1, 2), PGT(3, 4, 5),
    PGT(6, 7, 8), PGT(9, 9, 9),
    PGT(10, 10, 10), PGT(11, 12, 13),
    PGT(14, 15, 16), PGT(17, 18, 19),
    PGT(20, 21, 22), PGT(23, 24, 25),
    PGT(26, 27, 28), PGT(29, 29, 29),
    PGT(30, 31, 32), PGT(33, 34, 35),
    PGT(36, 37, 38), PGT(39, 39, 39),
    PGT(40, 40, 40), PGT(41, 41, 41),
    PGT(42, 42, 42), PGT(43, 43, 43),
    PGT(44, 44, 44), PGT(45, 45, 45),
    PGT(46, 46, 46), PGT(47, 47, 47),
    PGT(48, 48, 48), PGT(49, 49, 49),
    PGT(50, 50, 50), PGT(51, 51, 51),
    PGT(52, 52, 52), PGT(53, 53, 53),
    PGT(54, 54, 54), PGT(55, 55, 55),
    PGT(56, 56, 56)
});
