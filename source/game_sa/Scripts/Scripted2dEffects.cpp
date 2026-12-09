#include "StdInc.h"

#include "Scripted2dEffects.h"

void CScripted2dEffects::InjectHooks() {
    RH_ScopedClass(CScripted2dEffects);
    RH_ScopedCategory("Scripts");

    RH_ScopedInstall(Init, 0x6FA6F0);
    RH_ScopedInstall(GetEffectPairs, 0x6FA840);
    RH_ScopedInstall(GetIndex, 0x6F9F60);
    RH_ScopedInstall(AddScripted2DEffect, 0x6FA7C0);
    RH_ScopedInstall(ReturnScripted2DEffect, 0x6F9E80);

    {
        RH_ScopedNamedClass(tUserList, "tUserList");
        RH_ScopedCategory("Scripts");

        RH_ScopedInstall(IsPedTypeInList, 0x5FE960);
    }
}

// 0x5FE960
bool tUserList::IsPedTypeInList(int32 pedType) const {
    if (!m_bUseList) {
        return true;
    }
    for (auto i = 0; i < 4; i++) {
        if (m_UserTypes[i] == -2 && m_UserTypesByPedType[i] == pedType) {
            return true;
        }
    }
    return false;
}

// 0x6F9EB0 - Resets the effect pairs (`CScriptedEffectPairs::Clear`)
static void ClearEffectPairs(CScriptedEffectPairs& pairs) {
    for (auto& pair : pairs.Pairs) {
        for (auto& effect : pair.Effects) {
            effect.Effect         = -1;
            effect.WaitingTask    = -1;
            effect.PartnerUseMode = CScriptedEffectPair::eMode::NONE;
        }
        pair.Effects[0].PartnerTask = -1;
        // BUG: The original forgets to reset `PartnerTask` of the second effect
        if (notsa::IsFixBugs()) {
            pair.Effects[1].PartnerTask = -1;
        }
        pair.UsePartnerImmediately = false;
    }
    pairs.NumPairs = 0;
}

// 0x6FA6F0
void CScripted2dEffects::Init() {
    for (auto i = 0u; i < NUM_SCRIPTED_2D_EFFECTS; i++) {
        ms_activated[i]             = false;
        ScriptReferenceIndex[i]     = 1;
        ms_effectSequenceTaskIDs[i] = -1;
        rng::fill(ms_userLists[i].m_UserTypes, -1);
        rng::fill(ms_userLists[i].m_UserTypesByPedType, -1);
        ms_userLists[i].m_bUseList  = false;
        ClearEffectPairs(ms_effectPairs[i]);
        ms_useAgainFlags[i]         = false;
        ms_radii[i]                 = -1.0f;
    }
}

// 0x6FA840
CScriptedEffectPairs* CScripted2dEffects::GetEffectPairs(const C2dEffectPedAttractor* effect) {
    return &ms_effectPairs[GetIndex(effect)];
}

// 0x6F9F60
int32 CScripted2dEffects::GetIndex(const C2dEffectPedAttractor* effect) {
    if (const auto idx = IndexOfEffect(effect)) {
        return (int32)*idx;
    }
    return -1;
}

// 0x6FA7C0
int32 CScripted2dEffects::AddScripted2DEffect(float radius) {
    const auto slot = FindFreeSlot();
    if (slot == -1) {
        return -1; // 0x6FA7C0-0x6FA7E1: no free slot => eax = -1 (or edx, 0xFFFFFFFF; mov eax, edx), not 0x40
    }

    ms_activated[slot]             = true;
    ms_effectSequenceTaskIDs[slot] = -1;
    ms_userLists[slot].m_bUseList  = false;
    ms_useAgainFlags[slot]         = false;
    ms_radii[slot]                 = radius;
    rng::fill(ms_userLists[slot].m_UserTypes, -1);
    rng::fill(ms_userLists[slot].m_UserTypesByPedType, -1);
    // 0x6FA813-0x6FA81F: calls CScriptedEffectPairs::Clear (0x6F9EB0), which leaves Effects[1].PartnerTask untouched (stale value kept); a fresh struct would reset it to -1
    ClearEffectPairs(ms_effectPairs[slot]);
    return slot;
}

// 0x6F9E80
void CScripted2dEffects::ReturnScripted2DEffect(int32 index) {
    ms_activated[index] = false;
    GetPedAttractorManager()->RemoveEffect(notsa::cast<C2dEffectPedAttractor>(&ms_effects[index]));
}

// notsa
auto CScripted2dEffects::IndexOfEffect(const C2dEffectPedAttractor* effect) -> std::optional<size_t> {
    const auto fx = reinterpret_cast<const C2dEffect*>(effect);
    // 0x6F9F60 / 0x6FA840 compare against each element's address: a pointer into the middle of an element is no effect (no -1 -> index conversion by truncation)
    if (ms_effects.data() <= fx && fx < ms_effects.data() + ms_effects.size() && (reinterpret_cast<uintptr_t>(fx) - reinterpret_cast<uintptr_t>(ms_effects.data())) % sizeof(C2dEffect) == 0) {
        return (size_t)(fx - ms_effects.data());
    }
    return std::nullopt;
}

// notsa
auto CScripted2dEffects::GetEffect(int32 index) -> C2dEffectPedAttractor* {
    return notsa::cast<C2dEffectPedAttractor>(&ms_effects[index]);
}

// notsa
int32 CScripted2dEffects::FindFreeSlot()  {
    for (auto&& [i, activated] : rngv::enumerate(ms_activated)) {
        if (!activated) {
            return (int32)(i);
        }
    }
    return -1;
}
