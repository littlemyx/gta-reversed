#include "StdInc.h"

#include "PedGroups.h"
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#endif

void CPedGroups::InjectHooks() {
    RH_ScopedClass(CPedGroups);
    RH_ScopedCategoryGlobal();

    RH_ScopedInstall(Process, 0x5FC800);
    RH_ScopedInstall(RemoveGroup, 0x5FB870);
    RH_ScopedInstall(RemoveAllFollowersFromGroup, 0x5FB8A0);
    RH_ScopedInstall(Init, 0x5FB8C0);
    RH_ScopedInstall(CleanUpForShutDown, 0x5FB930);
    RH_ScopedInstall(AddGroup, 0x5FB800);
    RH_ScopedInstall(IsGroupLeader, 0x5F7E40);
    RH_ScopedInstall(GetPedsGroup, 0x5F7E80);
    RH_ScopedInstall(GetGroupId, 0x5F7EE0);
    RH_ScopedInstall(IsInPlayersGroup, 0x5F7F10);
    RH_ScopedInstall(AreInSameGroup, 0x5F7F40);
}

#ifdef ANDROID
void CPedGroups::Save() {
    
}

void CPedGroups::Load() {
    
}
#endif

// return the index of the added group , return -1 if failed.
// 0x5FB800
int32 CPedGroups::AddGroup() {
    for (auto i = 0; i < (int32)ms_groups.size(); i++) {
        if (ms_activeGroups[i]) {
            continue;
        }
        ms_activeGroups[i] = true;
        auto& group = ms_groups[i];
        for (int32 j = 0; j < TOTAL_PED_GROUP_MEMBERS; j++) {
            if (group.GetMembership().GetMember(j)) {
                group.GetMembership().RemoveMember(j); // 0x5F80D0
            }
        }
        group.GetIntelligence().Flush(); // 0x5F7350
#ifdef NOTSA_STATEHASH
        notsa::rr::BootLogGrpEv("mission.add", &group, false, (int)group.m_bIsMissionGroup, 0); // BOOTLOG152 (log only)
#endif
        group.m_bIsMissionGroup = false;
        return i;
    }
    return -1;
}

// 0x5FB870
void CPedGroups::RemoveGroup(int32 groupId) {
    auto* const group = &GetGroup(groupId);
    if (!std::exchange(ms_activeGroups[groupId], false)) {
        return;
    }
    group->Flush();
}

// 0x5FB8A0
void CPedGroups::RemoveAllFollowersFromGroup(int32 groupId) {
    if (ms_activeGroups[groupId]) {
        GetGroup(groupId).RemoveAllFollowers();
    }
}

// 0x5FB8C0
void CPedGroups::Init() {
    for (auto i = 0u; i < ms_groups.size(); i++) {
        if (ms_activeGroups[i]) {
            ms_activeGroups[i] = false;
            auto& group = ms_groups[i];
            for (int32 j = 0; j < TOTAL_PED_GROUP_MEMBERS; j++) {
                if (group.GetMembership().GetMember(j)) {
                    group.GetMembership().RemoveMember(j); // 0x5F80D0
                }
            }
            group.GetIntelligence().Flush(); // 0x5F7350
#ifdef NOTSA_STATEHASH
            notsa::rr::BootLogGrpEv("mission.init", &group, false, (int)group.m_bIsMissionGroup, 0); // BOOTLOG152 (log only)
#endif
            group.m_bIsMissionGroup = false;
        }
        ScriptReferenceIndex[i] = 1;
    }
}

// 0x5F7E30
void CPedGroups::RegisterKillByPlayer() {
    if (ms_bIsPlayerOnAMission)
        ms_iNoOfPlayerKills++;
}

// 0x5FB930
void CPedGroups::CleanUpForShutDown() {
    for (auto& group : ms_groups) {
        for (int32 j = 0; j < TOTAL_PED_GROUP_MEMBERS; j++) {
            if (group.GetMembership().GetMember(j)) {
                group.GetMembership().RemoveMember(j); // 0x5F80D0
            }
        }
        group.GetIntelligence().Flush(); // 0x5F7350
#ifdef NOTSA_STATEHASH
        notsa::rr::BootLogGrpEv("mission.shutdown", &group, false, (int)group.m_bIsMissionGroup, 0); // BOOTLOG152 (log only)
#endif
        group.m_bIsMissionGroup = false;
    }
}

// 0x5F7E40
bool CPedGroups::IsGroupLeader(CPed* ped) {
    for (auto i = 0u; i < ms_groups.size(); i++) {
        if (ms_activeGroups[i] && ped && ms_groups[i].GetMembership().GetLeader() == ped) {
            return true;
        }
    }
    return false;
}

// 0x5F7E80
CPedGroup* CPedGroups::GetPedsGroup(const CPed* ped) {
    for (auto i = 0u; i < ms_groups.size(); i++) {
        if (ms_activeGroups[i] && ped && ms_groups[i].GetMembership().IsMember(ped)) {
            return &ms_groups[i];
        }
    }
    return nullptr;
}

// 0x5F7EE0
int32 CPedGroups::GetGroupId(const CPedGroup* pedGroup) {
    for (auto i = 0; i < (int32)ms_groups.size(); i++) {
        if (&ms_groups[i] == pedGroup) {
            return i;
        }
    }
    return -1;
}

// 0x5FC800
void CPedGroups::Process() {
    for (auto&& [i, g] : GetActiveGroupsWithIDs()) {
        g.Process();
        if (!g.GetMembership().CountMembers()) {
#ifdef NOTSA_STATEHASH
            if (notsa::rr::Grp75Want()) { // BOOTLOG75 (log only)
                auto& gi = g.GetIntelligence();
                notsa::rr::BootLog75("X", "group=%d RemoveGroup (no members) cur=%d high=%d", (int)i, gi.GetCurrentEvent() ? (int)gi.GetCurrentEvent()->GetEvent().GetEventType() : -1,
                    gi.GetHighestPriorityEvent() ? (int)gi.GetHighestPriorityEvent()->GetEvent().GetEventType() : -1);
            }
#endif
            RemoveGroup(i);
        }
    }

    const auto SetGroupsDecisionMakerType = [](eDecisionMakerType dm) {
        for (auto&& [_, g] : GetActiveGroupsWithIDs()) {
            if (g.m_bIsMissionGroup) { // 0x5FC8F0 (and 7 more): mission groups keep their decision maker
                continue;
            }
            g.GetIntelligence().SetGroupDecisionMakerType(dm);
        }
    };
    if (CTheScripts::IsPlayerOnAMission() && !ms_bIsPlayerOnAMission) { // 0x5FC897 - Player started a mission
        ms_iNoOfPlayerKills = 0;
        SetGroupsDecisionMakerType(eDecisionMakerType::GROUP_RANDOM_PASSIVE);
    } else if (!CTheScripts::IsPlayerOnAMission() && ms_bIsPlayerOnAMission) { // 0x5FC8B2 - Player ended a mission (inverted)
        ms_iNoOfPlayerKills = 0; // 0x5FC8B2
        SetGroupsDecisionMakerType(eDecisionMakerType::UNKNOWN);
    } else if (CTheScripts::IsPlayerOnAMission() && CPedGroups::ms_iNoOfPlayerKills == 8) { // 0x5FC8BF (inverted)
        SetGroupsDecisionMakerType(eDecisionMakerType::UNKNOWN);
    } else if (CTheScripts::IsPlayerOnAMission()) {
        SetGroupsDecisionMakerType(eDecisionMakerType::GROUP_RANDOM_PASSIVE);
    }

    // 0x5FC98D: the exe stores the NEW flag and tests the NEW value (the port tested the old one, so the kill counter was not reset when a mission ended)
    ms_bIsPlayerOnAMission = CTheScripts::IsPlayerOnAMission();
    if (!ms_bIsPlayerOnAMission) {
        ms_iNoOfPlayerKills = 0;
    }
}

// 0x5F7F10
bool CPedGroups::IsInPlayersGroup(CPed* ped) {
    if (ped->GetPlayerData()) {
        return false;
    }
    return ms_groups[0].GetMembership().IsMember(ped); // Not conditional on ms_activeGroups[0]
}

CPedGroup& CPedGroups::GetGroup(int32 groupId) {
    assert(ms_activeGroups[groupId]);
    return ms_groups[groupId];
}

// 0x5F7F40
bool CPedGroups::AreInSameGroup(const CPed* ped1, const CPed* ped2) {
    if (!ped1 || !ped2) {
        return false;
    }
    for (auto i = 0u; i < ms_groups.size(); i++) {
        if (!ms_activeGroups[i]) {
            continue;
        }
        auto& membership = ms_groups[i].GetMembership();
        if (membership.IsMember(ped1) && membership.IsMember(ped2)) { // 0x5F6A10
            return true;
        }
    }
    return false;
}
