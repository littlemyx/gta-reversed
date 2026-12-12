#include "StdInc.h"

#include "InterestingEvents.h"
#include "DbgDangling.h"

NOTSA_GLOBAL(g_InterestingEvents, 0xC0B058, (CInterestingEvents), {}); VALIDATE_SIZE(g_InterestingEvents, 344);

/*
 * Commented hooks aren't tested.
 * */
void CInterestingEvents::InjectHooks() {
    RH_ScopedClass(CInterestingEvents);
    RH_ScopedCategoryGlobal();

    RH_ScopedInstall(Constructor, 0x6023A0);
    // RH_ScopedInstall(Destructor, 0x856880, { .Reversed = false }); <-- original is an atexit-style cleanup of the global (takes no `this`), can't be hooked as a member
    RH_ScopedInstall(Add, 0x602590);
    RH_ScopedInstall(ScanForNearbyEntities, 0x605A30);
    RH_ScopedInstall(GetInterestingEvent, 0x6028A0);
    RH_ScopedInstall(InvalidateEvent, 0x602960);
    RH_ScopedInstall(InvalidateNonVisibleEvents, 0x6029C0);
}

// 0x6023A0
CInterestingEvents::CInterestingEvents()
{
    m_nFlags = 0;
    m_b2 = true;
    m_b4 = true;
    m_b8 = true;

    /* Everything missing from here is initialized in the header */

    const auto SetOptions = [=](auto index, auto priority, auto delay, uint32 end = 0) {
        m_nPriorities[index] = priority;
        m_nDelays[index]     = delay;
        m_nEndsOfTime[index] = end;
    };

    SetOptions(INTERESTING_EVENT_0,     5,  2000);
    SetOptions(PEDS_CHATTING,           1,  5000);
    SetOptions(INTERESTING_EVENT_2,     1,  5000);
    SetOptions(INTERESTING_EVENT_3,     1,  5000);
    SetOptions(INTERESTING_EVENT_4,     2,  3000);
    SetOptions(INTERESTING_EVENT_5,     2,  3000);
    SetOptions(INTERESTING_EVENT_6,     2,  3000);
    SetOptions(INTERESTING_EVENT_7,     2,  3000);
    SetOptions(INTERESTING_EVENT_8,     4,  3000);
    SetOptions(INTERESTING_EVENT_9,     4,  3000);
    SetOptions(INTERESTING_EVENT_10,    5,  6000);
    SetOptions(INTERESTING_EVENT_11,    6,  6000);
    SetOptions(INTERESTING_EVENT_12,    6,  8000);
    SetOptions(INTERESTING_EVENT_13,    6,  5000);
    SetOptions(INTERESTING_EVENT_14,    5,  6000);
    SetOptions(INTERESTING_EVENT_15,    9,  6000);
    SetOptions(INTERESTING_EVENT_16,    9,  6000);
    SetOptions(VEHICLE_DAMAGE,          8,  6000);
    SetOptions(INTERESTING_EVENT_18,    7,  6000);
    SetOptions(INTERESTING_EVENT_19,    6,  5000);
    SetOptions(INTERESTING_EVENT_20,    7,  6000);
    SetOptions(INTERESTING_EVENT_21,    8,  8000);
    SetOptions(INTERESTING_EVENT_22,    9,  5000);
    SetOptions(GANG_ATTACKING_PED,      9,  6000);
    SetOptions(GANG_FIGHT,              9,  6000);
    SetOptions(INTERESTING_EVENT_25,    9,  6000);
    SetOptions(ZELDICK_OCCUPATION,      9,  8000);
    SetOptions(EVENT_ATTRACTOR,         10, 4000);
    SetOptions(INTERESTING_EVENT_28,    10, 4000);
}

CInterestingEvents* CInterestingEvents::Constructor() {
    this->CInterestingEvents::CInterestingEvents();
    return this;
}

// 0x856880
CInterestingEvents::~CInterestingEvents() {
    for (auto& event : m_Events) {
        CEntity::ClearReference(event.entity);
    }
}

CInterestingEvents* CInterestingEvents::Destructor() {
    this->CInterestingEvents::~CInterestingEvents();
    return this;
}

// Common part of `Add` and `ScanForNearbyEntities`: Updates the (per-frame cached) scan area center
static void UpdateScanCenter(CInterestingEvents& ie, const CVector& camPos) {
    CPlayerPed* const player = FindPlayerPed();
    const CVector     playerPos = player->GetPosition();

    ie.vec148   = playerPos - camPos;
    ie.vec148.z = 0.f;
    if (ie.vec148.NormaliseAndMag() == 0.f) {
        ie.vec148 = player->GetMatrix().GetForward();
    }
    // 0x602679..0x6026D9 (and 0x605B3A..): x and y are fmul / fstp float / fadd / fstp; z (`fmul [edi+8]`) stays on the x87 stack through the `fadd [ebp+8]` before its fstp
    ie.m_vecCenter = CVector(
        ie.vec148.x * ie.m_fRadius + playerPos.x,
        ie.vec148.y * ie.m_fRadius + playerPos.y,
        (float)((x87d)ie.vec148.z * (x87d)ie.m_fRadius + (x87d)playerPos.z)
    );
}

// 0x602590
void CInterestingEvents::Add(CInterestingEvents::EType type, CEntity* entity) {
    if (!m_b1 || !entity) {
        return;
    }

    // NOTE: Original code made a copy of the camera position
    const CVector camPos = CCamera::GetActiveCamera().m_vecSource;

    if (m_CurrentFrameCounter != CTimer::GetFrameCounter()) {
        m_CurrentFrameCounter = CTimer::GetFrameCounter();
        UpdateScanCenter(*this, camPos);
    }

    // Is the entity inside of the scan area? (2D)
    const CVector entityPos = entity->GetPosition();
    {
        // 0x6026DC..0x60271B: r*r, dx, dy and dy*dy + dx*dx are all kept on the x87 stack; fcomp st(3) / test ah,0x41 / je returns only for an ordered sum > r*r
        const x87d dx = (x87d)m_vecCenter.x - (x87d)entityPos.x;
        const x87d dy = (x87d)m_vecCenter.y - (x87d)entityPos.y;
        if (dy * dy + dx * dx > (x87d)m_fRadius * (x87d)m_fRadius) {
            return;
        }
    }

    // Is the entity in front of the camera?
    if (m_b2) {
        // 0x60272A..0x602785: both dot products and their sum stay on the x87 stack (fchs of the camera one, fadd st(1)); test ah,5 / jnp returns for an ordered sum < 0
        const x87d entityDot = ((x87d)vec148.z * (x87d)entityPos.z + (x87d)vec148.y * (x87d)entityPos.y) + (x87d)vec148.x * (x87d)entityPos.x;
        const x87d camDot    = ((x87d)camPos.y * (x87d)vec148.y + (x87d)camPos.z * (x87d)vec148.z) + (x87d)camPos.x * (x87d)vec148.x;
        if (entityDot + -camDot < (x87d)0.0) {
            return;
        }
    }

    if (!CWorld::GetIsLineOfSightClear(camPos, entityPos, true, false, false, false, false, true, false)) {
        return;
    }

    const auto now          = CTimer::GetTimeInMS();
    const auto newPriority  = m_nPriorities[type];
    const bool endTimeOver  = now > m_nEndsOfTime[type];
    for (int32 i = 0; i < MAX_INTERESTING_EVENTS; i++) {
        auto& event = m_Events[i];

        if (!event.entity) {
            event.type = 0;
        } else if (event.type != 0) { // NOTE: Events of type 0 can always be replaced
            const bool isExpired = now > (uint32)m_nDelays[event.type] + event.time;
            if (newPriority < m_nPriorities[event.type] && !isExpired) {
                continue;
            }
            if (!endTimeOver || m_nInterestingEvent == i) {
                continue;
            }
        }

        CEntity::SafeCleanUpRef(event.entity);
        event.type   = type;
        event.entity = entity;
        event.time   = now;
        entity->RegisterReference(&event.entity);
#ifdef NOTSA_INPUT_INJECT
        dbg3::g_evShadow[i] = { entity, type, (int)entity->GetType(), (int)entity->m_nModelIndex, CTimer::GetFrameCounter(), now };
        { bool found = false; for (auto* r = entity->m_pReferences; r; r = r->m_pNext) { found |= r->m_ppEntity == &event.entity; } if (!found) { NOTSA_LOG_ERR("DBG3 interesting event ref NOT registered (pool exhausted?) entity={} etype={} model={} free={}", (void*)entity, (int)entity->GetType(), (int)entity->m_nModelIndex, CReferences::ListSize(CReferences::pEmptyList)); } }
#endif

        m_nEndsOfTime[type] = m_b8
            ? now + (m_nDelays[type] >> 1)
            : now;
        return;
    }
}

// 0x605A30
void CInterestingEvents::ScanForNearbyEntities() {
    ZoneScoped;

    if (!m_b1) {
        return;
    }

    if (CTimer::GetTimeInMS() - m_nLastScanTimeUpdate < 500u) {
        return;
    }
    m_nLastScanTimeUpdate = CTimer::GetTimeInMS();

    CPlayerPed* const player = FindPlayerPed();
    if (m_CurrentFrameCounter != CTimer::GetFrameCounter()) {
        m_CurrentFrameCounter = CTimer::GetFrameCounter();
        UpdateScanCenter(*this, CCamera::GetActiveCamera().m_vecSource);
    }

    // NOTE: Not using `CWorld::GetSectorX/Y` here, as the original code clamps the values to the area
    const auto GetSector = [](float coord) {
        return NOTSA_FTOL(int32, std::floor(coord * 0.02f + 60.0f));
    };
    const int32 startSectorX = std::max(GetSector(m_vecCenter.x - m_fRadius), 0);
    const int32 startSectorY = std::max(GetSector(m_vecCenter.y - m_fRadius), 0);
    const int32 endSectorX   = std::min(GetSector(m_fRadius + m_vecCenter.x), 119);
    const int32 endSectorY   = std::min(GetSector(m_fRadius + m_vecCenter.y), 119);

    CWorld::AdvanceCurrentScanCode();
    player->SetCurrentScanCode();

    for (int32 sectorY = startSectorY; sectorY <= endSectorY; ++sectorY) {
        for (int32 sectorX = startSectorX; sectorX <= endSectorX; ++sectorX) {
            auto& rs = CWorld::GetRepeatSector(sectorX, sectorY);

            for (CPed* const ped : rs.Peds) {
                if (ped->IsScanCodeCurrent()) {
                    continue;
                }
                ped->SetCurrentScanCode();

                if (ped->m_nPedState == PEDSTATE_DEAD) {
                    continue;
                }

                CEntity* const entity = ped->bInVehicle && ped->m_pVehicle
                    ? (CEntity*)ped->m_pVehicle
                    : ped;

                switch (ped->m_nPedType) {
                case PED_TYPE_COP:       Add(INTERESTING_EVENT_5, entity); break;
                case PED_TYPE_CRIMINAL:  Add(INTERESTING_EVENT_6, entity); break;
                case PED_TYPE_PROSTITUTE:Add(INTERESTING_EVENT_4, entity); break;
                default:
                    if (IsPedTypeGang(ped->m_nPedType)) {
                        Add(INTERESTING_EVENT_7, entity);
                    }
                    break;
                }
            }

            for (CVehicle* const vehicle : rs.Vehicles) {
                if (vehicle->IsScanCodeCurrent()) {
                    continue;
                }
                vehicle->SetCurrentScanCode();

                if (vehicle->physicalFlags.bRenderScorched) {
                    continue;
                }
                if (!vehicle->m_pDriver) {
                    continue;
                }

                const auto style = vehicle->m_autoPilot.m_nCarDrivingStyle;
                if (style == DRIVING_STYLE_STOP_FOR_CARS || style == DRIVING_STYLE_DRIVINGMODE_AVOIDCARS_STOPFORPEDS_OBEYLIGHTS) {
                    continue;
                }

                Add(INTERESTING_EVENT_14, vehicle);
            }
        }
    }
}

// 0x6028A0
TInterestingEvent* CInterestingEvents::GetInterestingEvent() {
    const auto now = CTimer::GetTimeInMS();

    // Is the current event still valid?
    if (m_b4 && m_nInterestingEvent != -1) {
        auto* const cur = &m_Events[m_nInterestingEvent];
        if (cur->entity && now < (uint32)m_nDelays[cur->type] + cur->time) {
            return cur;
        }
    }

    // Find a new one
    int32 bestPriority = 0;
    int32 best         = -1;
    for (int32 i = 0; i < MAX_INTERESTING_EVENTS; i++) {
        const auto& event = m_Events[i];
        if (!event.entity) {
            continue;
        }
        if (now >= (uint32)m_nDelays[event.type] + event.time) { // Expired
            continue;
        }
        if ((int32)m_nPriorities[event.type] > bestPriority || (rand() & 0xFFFF) < 0x80) {
            bestPriority = m_nPriorities[event.type];
            best         = i;
        }
    }
    m_nInterestingEvent = (int8)best;

    return best == -1 ? nullptr : &m_Events[best];
}

// 0x602960
void CInterestingEvents::InvalidateEvent(const TInterestingEvent* event) {
    for (auto index = 0; index < MAX_INTERESTING_EVENTS; index++) {
        TInterestingEvent* tevent = &m_Events[index];
        if (tevent != event)
            continue;

        tevent->time = 0;
        CEntity::ClearReference(tevent->entity);
        if (m_nInterestingEvent == index) {
            m_nInterestingEvent = -1;
        }
    }
}

// 0x6029C0
void CInterestingEvents::InvalidateNonVisibleEvents() {
    const auto& camPos = CCamera::GetActiveCamera().m_vecSource;
    for (auto i = 0; i < MAX_INTERESTING_EVENTS; i++) {
        TInterestingEvent& event = m_Events[i];
        if (!event.entity)
            continue;

        CVector pos = event.entity->GetPosition();
        if (CWorld::GetIsLineOfSightClear(camPos, pos, true, false, false, false, false, true, false))
            continue;

        event.time = 0;
#ifdef NOTSA_INPUT_INJECT
        if (std::getenv("DBG3_OLD_INVALIDATE")) { CEntity::SafeCleanUpRef(event.entity); } else // before/after switch for the repro runs
#endif
        CEntity::ClearReference(event.entity); // 0x602A28: CleanUpOldReference + `event.entity = nullptr` (a bare SafeCleanUpRef left the pointer dangling once the entity died)
        if (m_nInterestingEvent == i) {
            m_nInterestingEvent = -1;
        }
    }
}
