#include "StdInc.h"
#include "TaskComplexUseAttractor.h"
#include "ScriptsForBrains.h"
#include "PedAttractor.h"
#include "TaskSimpleUseAtm.h"
#include "TaskComplexSitDownThenIdleThenStandUp.h"
#include "TaskComplexWaitForBus.h"
#include "TaskComplexWaitForDryWeather.h"
#include "TaskComplexUseScriptedBrain.h"
#include "TaskSimpleStandStill.h"
#include "TaskComplexUseScriptedAttractor.h"
#include "TaskComplexSunbathe.h"
#include "InterestingEvents.h"
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#endif

void CTaskComplexUseAttractor::InjectHooks() {
    RH_ScopedVirtualClass(CTaskComplexUseAttractor, 0x86e134, 11);
    RH_ScopedCategory("Tasks/TaskTypes");

    RH_ScopedInstall(Constructor, 0x6326F0);
    RH_ScopedInstall(Destructor, 0x632720);

    RH_ScopedVMTInstall(Clone, 0x6369B0);
    RH_ScopedVMTInstall(GetTaskType, 0x632710);
    RH_ScopedVMTInstall(CreateNextSubTask, 0x632730);
    RH_ScopedVMTInstall(CreateFirstSubTask, 0x6385D0);
    RH_ScopedVMTInstall(ControlSubTask, 0x6327C0);
}

// 0x6326F0
CTaskComplexUseAttractor::CTaskComplexUseAttractor(CPedAttractor* attractor) :
    m_attractor{attractor}
{
    assert(attractor);
}

CTaskComplexUseAttractor::CTaskComplexUseAttractor(const CTaskComplexUseAttractor& o) :
    CTaskComplexUseAttractor{ o.m_attractor }
{
}

// 0x632730
CTask* CTaskComplexUseAttractor::CreateNextSubTask(CPed* ped) {
    switch (m_attractor->GetType()) {
    case PED_ATTRACTOR_PIZZA: {
        ped->m_nMoneyCount = std::max(0, ped->m_nMoneyCount - 10);
        break;
    }
    case PED_ATTRACTOR_ATM: {
        // exe 0x63276E-0x63279E: r = (int)((rand() & 0xFFFF) * (1/32768) * -50.0) is in (-100, 0]; money += 20 - 20 * r (port: 20 + 20 * [0, 50))
        const x87d t = static_cast<x87d>(CGeneral::GetRandomNumber() & 0xFFFF) * static_cast<x87d>(1.f / 32768.f) * static_cast<x87d>(-50.f);
        ped->m_nMoneyCount += static_cast<decltype(ped->m_nMoneyCount)>(20 - 20 * static_cast<int32>(t));
        break;
    }
    }
    GetPedAttractorManager()->BroadcastDeparture(ped, m_attractor);
    return nullptr;
}

// 0x6385D0
CTask* CTaskComplexUseAttractor::CreateFirstSubTask(CPed* ped) {
    g_InterestingEvents.Add(CInterestingEvents::INTERESTING_EVENT_3, ped); // 0x6385ED..0x6385F7 (missing in the port)

    const auto task = [&, this]() -> CTask* {
        const auto type = m_attractor->GetType();
        switch (type) {
        case PED_ATTRACTOR_ATM:
            return new CTaskSimpleUseAtm{};
        case PED_ATTRACTOR_SEAT:
        case PED_ATTRACTOR_STEP:
            return new CTaskComplexSitDownThenIdleThenStandUp{
                CGeneral::GetRandomNumberInRange(0, 100) <= 40 ? CGeneral::GetRandomNumberInRange(15'000, 60'000) : gDefaultTaskTime, // 0x63863F..0x638669: int rand(0,100) `<= 40` (jle), not the float RandomBool
                type == PED_ATTRACTOR_STEP,
                !!ped->bUseAttractorInstantly // 0x63868B..0x638699: `(flags[0x474] >> 21) & 1` is bUseAttractorInstantly (the port passed bStayInSamePlace, a different bit)
            };
        case PED_ATTRACTOR_STOP:
            return new CTaskComplexWaitForBus{};
        case PED_ATTRACTOR_PIZZA:
            return new CTaskSimpleStandStill{ CGeneral::GetRandomNumberInRange(6000, 12'000) };
        case PED_ATTRACTOR_SHELTER:
            return new CTaskComplexWaitForDryWeather{};
        case PED_ATTRACTOR_TRIGGER_SCRIPT: {
            if (ped->bHasAScriptBrain) {
                return nullptr;
            }

            if (!CTheScripts::ScriptsForBrains.HasAttractorScriptBrainWithThisNameLoaded(m_attractor->m_ScriptName)) {
                return nullptr;
            }

            if (CEntity* const entity = m_attractor->m_Entity) {
                if (!entity->GetIsTypeObject() || entity->AsObject()->objectFlags.bEnableDisabledAttractors) {
                    CTheScripts::ScriptsForBrains.StartAttractorScriptBrainWithThisName(m_attractor->m_ScriptName, ped, ped->bUseAttractorInstantly);
                }
                // 0x6387BE: the Clear + new task run even when the brain was not started (object without bEnableDisabledAttractors); the port returned nullptr there
                CScriptedBrainTaskStore::Clear(ped);
                return new CTaskComplexUseScriptedBrain{ m_attractor->m_ScriptName };
            }

            return nullptr;
        }
        case PED_ATTRACTOR_LOOK_AT:
            return new CTaskSimpleStandStill{ CGeneral::GetRandomNumberInRange(3000, 6000) };
        case PED_ATTRACTOR_SCRIPTED:
            return new CTaskComplexUseScriptedAttractor{ *m_attractor };
        case PED_ATTRACTOR_PARK:
            return new CTaskComplexSunbathe{ nullptr, true };
        default:
            NOTSA_UNREACHABLE();
            return nullptr; // 0x638894: default => esi = 0, then the common tail (same as a null task)
        }
    }();

#ifdef NOTSA_STATEHASH
    if (notsa::rr::BootLog121PedSlot(ped, 16)) { // BOOTLOG121 NOTSA_BOOTLOG_ATTR2 (log only, pure reads; the branch code mirrors the PED_ATTRACTOR_TRIGGER_SCRIPT case above)
        CEntity* const en = m_attractor->m_Entity;
        const bool trig = m_attractor->GetType() == PED_ATTRACTOR_TRIGGER_SCRIPT;
        const bool loaded = trig && CTheScripts::ScriptsForBrains.HasAttractorScriptBrainWithThisNameLoaded(m_attractor->m_ScriptName);
        int br = 0; // 0 not a trigger-script attractor, 1 ped has a brain (null), 2 brain not loaded (null), 3 attractor entity null (null), 4 entity not object -> brain started + task, 5 object with bEnableDisabledAttractors -> brain started + task, 6 object without it -> Clear + task only
        if (trig) {
            br = ped->bHasAScriptBrain ? 1 : !loaded ? 2 : !en ? 3 : !en->GetIsTypeObject() ? 4 : en->AsObject()->objectFlags.bEnableDisabledAttractors ? 5 : 6;
        }
        notsa::rr::BootLog121Row(notsa::rr::BL121_ATTR, "ua.first", ped, "task,attractor,type,hasBrain,loaded,entity,entType,entModel,fx,branch,retNull,taskType", { (const void*)this, (const void*)m_attractor, (int)m_attractor->GetType(), ped->bHasAScriptBrain ? 1 : 0,
            loaded ? 1 : 0, (const void*)en, en ? (int)en->GetType() : -1, en ? (int)en->m_nModelIndex : -1, (const void*)m_attractor->GetEffect(), br, task ? 0 : 1, task ? (int)task->GetTaskType() : -1 }, false, true);
    }
#endif
    if (!task) {
        GetPedAttractorManager()->BroadcastDeparture(ped, m_attractor);
    }
    ped->bUseAttractorInstantly = false; // 0x6388A5..0x6388B4: `flags[0x474] &= ~0x200000` on every path (missing in the port)
    return task;
}

// 0x6327C0
CTask* CTaskComplexUseAttractor::ControlSubTask(CPed* ped) {
    // 0x6327C7..0x6327F5: the sub task is asked (LEISURE) to stop only when the attractor's entity is a BROKEN OBJECT; the port used `||` (every non-object entity and every object aborted it) and dereferenced a null attractor
    if (m_attractor && m_attractor->m_Entity) {
        CEntity* const entity = m_attractor->m_Entity;
        if (entity->GetIsTypeObject() && entity->AsObject()->objectFlags.bIsBroken) {
            m_pSubTask->MakeAbortable(ped, ABORT_PRIORITY_LEISURE, nullptr);
        }
    }
    return m_pSubTask;
}
