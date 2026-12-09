#include "StdInc.h"

#include "RegisteredCorona.h"
#include "Fx/FxFtol.h"
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#define CR98_HEX(v) std::bit_cast<uint32_t>((float)(v))
#endif

void CRegisteredCorona::InjectHooks() {
    RH_ScopedClass(CRegisteredCorona);
    RH_ScopedCategoryGlobal();

    RH_ScopedInstall(Update, 0x6FABF0);
}

// 0x6FABF0
void CRegisteredCorona::Update() {
#ifdef NOTSA_STATEHASH
    const bool want98 = (m_bCheckObstacles || m_dwId <= 2) && notsa::rr::Cr98Want(); // BOOTLOG98 (log only)
    const uint32 id98 = m_dwId;
    if (want98) {
        const auto& cam98 = TheCamera.GetPosition();
        notsa::rr::BootLog98("U<", "id=%u pos=%08x,%08x,%08x/%.9g,%.9g,%.9g a=%u faded=%u reg=%d check=%d offscreen=%d onlyBelow=%d attached=%d justCreated=%d fadeSpeed=%08x sunBlocked=%d cam=%08x,%08x,%08x/%.9g,%.9g,%.9g",
            (unsigned)m_dwId, CR98_HEX(m_vPosn.x), CR98_HEX(m_vPosn.y), CR98_HEX(m_vPosn.z), (double)m_vPosn.x, (double)m_vPosn.y, (double)m_vPosn.z, (unsigned)m_Color.a, (unsigned)m_FadedIntensity,
            (int)m_bRegisteredThisFrame, (int)m_bCheckObstacles, (int)m_bOffScreen, (int)m_bOnlyFromBelow, (int)m_bAttached, (int)m_bJustCreated, CR98_HEX(m_fFadeSpeed), (int)CCoronas::SunBlockedByClouds,
            CR98_HEX(cam98.x), CR98_HEX(cam98.y), CR98_HEX(cam98.z), (double)cam98.x, (double)cam98.y, (double)cam98.z);
    }
    const notsa::rr::Cr98Scope cr98(want98);
#endif
    if (!m_bRegisteredThisFrame) {
        m_Color.a = 0;
    }

    if (m_bAttached && !m_pAttachedTo) {
        m_dwId = 0;
        --CCoronas::NumCoronas;
        return;
    }

    const auto fadeStep = CTimer::GetTimeStep() * m_fFadeSpeed;
    const auto& camPos = TheCamera.GetPosition();
    if (!m_bCheckObstacles || ((!CCoronas::SunBlockedByClouds || m_dwId != 2)
        && CWorld::GetIsLineOfSightClear(m_vPosn, camPos, true, false, false, false, false, false, false))) {
        if (m_bOffScreen || (m_bOnlyFromBelow && camPos.z > m_vPosn.z)) {
            m_FadedIntensity = NOTSA_FTOL(uint8, std::max(0.f, (float)(m_FadedIntensity)-fadeStep));
        } else {
            // 0x6FACC1: step towards the target intensity; NaN takes the stepped value (std::min / max would differ); equal values change nothing (not even the immediate update)
            const uint8 faded = m_FadedIntensity, target = m_Color.a;
            if (target > faded) {
                const float next = (float)((x87d)faded + (x87d)CTimer::GetTimeStep() * m_fFadeSpeed);
                m_FadedIntensity = (uint8)notsa::detail::Ftol((double)target < (double)next ? (double)target : (double)next);
                if (CCoronas::bChangeBrightnessImmediately) {
                    m_FadedIntensity = target;
                }
            } else if (target < faded) {
                const float next = (float)((x87d)faded - (x87d)CTimer::GetTimeStep() * m_fFadeSpeed);
                m_FadedIntensity = (uint8)notsa::detail::Ftol((double)target > (double)next ? (double)target : (double)next);
                if (CCoronas::bChangeBrightnessImmediately) {
                    m_FadedIntensity = target;
                }
            }

            if (m_dwId == 2) {
                const float v = (float)((x87d)CCoronas::LightsMult - (x87d)CTimer::GetTimeStep() * (x87d)std::bit_cast<float>(0x3D75C28Fu)); // 0x859934: 0.06
                CCoronas::LightsMult = (0.6f <= v || v != v) ? v : 0.6f;
            }
        }
    } else {
        m_FadedIntensity = NOTSA_FTOL(uint8, std::max(0.f, (float)(m_FadedIntensity)-fadeStep));
    }

    if (!m_FadedIntensity && !m_bJustCreated) {
        m_dwId = 0;
        --CCoronas::NumCoronas;
    }

#ifdef NOTSA_STATEHASH
    if (want98) notsa::rr::BootLog98("U>", "id=%u faded=%u a=%u idAfter=%u lightsMult=%08x", (unsigned)id98, (unsigned)m_FadedIntensity, (unsigned)m_Color.a, (unsigned)m_dwId, CR98_HEX(CCoronas::LightsMult)); // BOOTLOG98 (log only)
#endif
    m_bJustCreated = false;
    m_bRegisteredThisFrame = false;
}

//! Calculate the position to use for rendering
auto CRegisteredCorona::GetPosition() const -> CVector {
    if (!m_pAttachedTo) {
        return m_vPosn;
    }
    if (m_pAttachedTo->GetIsTypeVehicle() && m_pAttachedTo->AsVehicle()->IsSubBike()) {
        return m_pAttachedTo->AsBike()->m_mLeanMatrix.TransformPoint(m_vPosn);
    }
    return m_pAttachedTo->GetMatrix().TransformPoint(m_vPosn);
}

auto CRegisteredCorona::CalculateIntensity(float scrZ, float farClip) const -> float {
    // The exe's inlined fade (Coronas.cpp ExeCoronaFade; 0x6FB07x in CCoronas::Render): half = farClip * 0.5; z < half ? 1 : 1 - (z - half) / half.
    // Callers only get here with scrZ < farClip, so no clamp (the exe has none in Render); NOT invLerp(farClip, farClip / 2, z) (different rounding).
    const float half = farClip * 0.5f;
    return scrZ < half ? 1.0f : 1.0f - (scrZ - half) / half;
}
