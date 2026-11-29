#include "StdInc.h"

#include "AEAudioUtility.h"
#include "AEGlobalWeaponAudioEntity.h"
#include "AEAudioHardware.h"
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#endif

NOTSA_GLOBAL(pWaterfall, 0xB612F0, (CAESound*[3]), {});
NOTSA_GLOBAL(pFogHorn, 0xB612FC, (CAESound*), {});

// 0x5075B0
CAEGlobalWeaponAudioEntity::CAEGlobalWeaponAudioEntity() : CAEWeaponAudioEntity() {
    m_Physical = new CPhysical();
}

// 0x506C50
CAEGlobalWeaponAudioEntity::~CAEGlobalWeaponAudioEntity() {
    delete m_Physical;
}

// 0x4DEF90
void CAEGlobalWeaponAudioEntity::UpdateParameters(CAESound* sound, int16 curPlayPos) {
    if (curPlayPos != -1) {
        return;
    }

    if (sound == pFogHorn) {
        pFogHorn = nullptr;
    } else {
        for (auto& waterfall : pWaterfall) {
            if (sound == waterfall) {
                waterfall = nullptr;
            }
        }
    }

}

// 0x4DFAA0
void CAEGlobalWeaponAudioEntity::AddAudioEvent(eAudioEvents audioId, eWeaponType weaponType, CPhysical* entity) {
    if (!entity) {
        return;
    }

    switch (audioId) {
    case AE_WEAPON_FIRE:
    case AE_WEAPON_FIRE_PLANE: return WeaponFire(weaponType, entity, audioId);
    case AE_WEAPON_RELOAD_A:
    case AE_WEAPON_RELOAD_B:   return WeaponReload(weaponType, entity, audioId);
    case AE_PROJECTILE_FIRE:   return ProjectileFire(weaponType, entity, audioId);
    default:                   return;
    }
}

// 0x4DF060
void CAEGlobalWeaponAudioEntity::ProjectileFire(eWeaponType weaponType, CPhysical* physical, eAudioEvents event) {
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog20Pt("ProjectileFire:entry", __LINE__, physical, (int)weaponType, (int)event); // BOOTLOG20
#endif
    switch (weaponType) {
    case WEAPON_ROCKET:
    case WEAPON_ROCKET_HS:
        break;
    default:
        return;
    }

    constexpr float gfRocketFrequencyVariations[] = { 1.08f, 1.0f, 0.92f, 3.3f };// 0x8AE5AC
    m_FrequencyVariation = (m_FrequencyVariation + 1) % (std::size(gfRocketFrequencyVariations) - 1);

    const auto PlayRocketSound = [&](eSoundBankSlot bankSlotID, eSoundID soundID, float speedMult, float volumeOffsetdB) {
        AESoundManager.PlaySound({
            .BankSlotID         = bankSlotID,
            .SoundID            = soundID,
            .AudioEntity        = this,
            .Pos                = physical->GetPosition(),
            .Volume             = GetDefaultVolume(event) + volumeOffsetdB,
            .RollOffFactor      = 3.0f,
            .Speed              = gfRocketFrequencyVariations[m_FrequencyVariation] * speedMult,
            .Doppler            = 1.0f,
            .FrameDelay         = 0,
            .Flags              = SOUND_LIFESPAN_TIED_TO_PHYSICAL_ENTITY,
            .FrequencyVariance  = 0.02f,
            .PlayTime           = 0,
            .RegisterWithEntity = physical
        });
    };

#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog20Audio("ProjectileFire:ensure_weapon_gen", __LINE__, (int)weaponType, (int)SND_BANK_GENRL_WEAPONS, (int)SND_BANK_SLOT_WEAPON_GEN); // BOOTLOG20
#endif
    if (!AEAudioHardware.EnsureSoundBankIsLoaded(SND_BANK_GENRL_WEAPONS, SND_BANK_SLOT_WEAPON_GEN, true)) {
        return;
    }
    PlayRocketSound(SND_BANK_SLOT_WEAPON_GEN, SND_GENRL_WEAPONS_ROCKET_LAUNCH, 1.f, -8.f);

#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog20Audio("ProjectileFire:ensure_vehicle_gen", __LINE__, (int)weaponType, (int)SND_BANK_GENRL_VEHICLE_GEN, (int)SND_BANK_SLOT_VEHICLE_GEN); // BOOTLOG20
#endif
    if (!AEAudioHardware.EnsureSoundBankIsLoaded(SND_BANK_GENRL_VEHICLE_GEN, SND_BANK_SLOT_VEHICLE_GEN)) { // 0x4DF174: bank 0x8A / slot 0x13 (the sniper shot sound lives there), not the weapon bank
        return;
    }
    PlayRocketSound(SND_BANK_SLOT_VEHICLE_GEN, SND_GENRL_WEAPONS_SNIPER_SHOT_L, 1.25f, 0.f);
}

// 0x4DF210
void CAEGlobalWeaponAudioEntity::ServiceAmbientGunFire() {
    constexpr CVector s_FogHornPositions[]{
        {-2683.f, 1445.f, 37.f}, // 0x4DF271
        {-2683.f, 1804.f, 69.f}, // 0x4DF29F
    };
    constexpr int32 FOGHORN_FADE_OUT_DELAY = 5000;
    constexpr int32 FOGHORN_STOP_DELAY     = 5000; // time to live

    constexpr CVector s_WaterfallPositions[]{
        {2075.3f, 1925.9f, 13.0f}, // 0x4DF2C9
        {2085.8f, 1905.5f, 11.3f}, // 0x4DF2FD
        {2091.5f, 1888.9f, 11.1f}, // 0x4DF31D
    };

    enum eState : int32 {
        INITIAL,
        GUNSHOTS,
        FOGHORN_0,
        STATE_3,
        FOGHORN_1,
        WATERFALL_LV, // Only in LV
    };
    NOTSA_GLOBAL_LOCAL(s_State, 0xB61324, (eState), {});

    NOTSA_GLOBAL_LOCAL(s_GunShots, 0xB61318, (int32), {});
    NOTSA_GLOBAL_LOCAL(s_WeaponType, 0xB6131C, (eWeaponType), {});
    NOTSA_GLOBAL_LOCAL(s_Delay, 0xB61320, (uint32), {});
    NOTSA_SCOPED_GLOBAL(s_LastTime, 0xB61364, 0xB61368, 0x1, (uint32), CTimer::GetTimeInMS());

    switch (s_State) {
    case eState::INITIAL: {
        switch (CWeather::WeatherRegion) {
        case eWeatherRegion::WEATHER_REGION_LA: { // 0x4DF35A
            if (CTimer::GetFrameCounter() % 1024) { // TODO: Maybe use a timer or something?
                return;
            }

            const auto a = CGeneral::GetRandomNumberInRange(0.f, TWO_PI);
            const auto r = CGeneral::GetRandomNumberInRange(40.f, 80.f);
            CVector pos = TheCamera.GetPosition() + CVector{ (float)(X87R(x87::cos(a) * r)), (float)(X87R(x87::sin(a) * r)), 0.f };
            pos.z = pos.z < 20.f ? pos.z : 20.f; // 0x404330 min(a, b) is `a < b ? a : b` (NaN => 20)
            m_Physical->SetPosn(pos);

            PickAmbientGunFire(s_GunShots, s_WeaponType, s_Delay);

            s_State = eState::GUNSHOTS;

            break;
        }
        case WEATHER_REGION_LV: { // 0x4DF580
            if (!AEAudioHardware.IsSoundBankLoaded(SND_BANK_GENRL_COLLISIONS, SND_BANK_SLOT_COLLISIONS)) {
                return;
            }
            if (!rng::all_of(pWaterfall, notsa::IsNull{})) {
                return;
            }
            if (!(CVector::DistSqr(TheCamera.GetPosition(), s_WaterfallPositions[1]) < sq(100.f))) { // 0x4DF5A9: `fcomp; test ah,5; jp` => continue only if strictly less (NaN returns)
                return;
            }
            const auto PlayWaterfallSound = [&](int32 i, float speed) {
                pWaterfall[i] = AESoundManager.PlaySound({
                    .BankSlotID    = SND_BANK_SLOT_COLLISIONS,
                    .SoundID       = 3,
                    .AudioEntity   = this,
                    .Pos           = s_WaterfallPositions[i],
                    .Volume        = -3.f,
                    .RollOffFactor = 2.5f,
                    .Speed         = speed,
                    .Flags         = SOUND_REQUEST_UPDATES
                });
            };
            constexpr auto SPEED_BASE = 1.f;
            constexpr auto SPEED_VAR  = 0.01f;
            PlayWaterfallSound(0, SPEED_BASE);
            PlayWaterfallSound(1, SPEED_BASE + SPEED_VAR);
            PlayWaterfallSound(2, SPEED_BASE - SPEED_VAR);

            s_State = eState::WATERFALL_LV;

            break;
        }
        case eWeatherRegion::WEATHER_REGION_DESERT: { // exe: `cmp ax, 4; je <return>`
            break;
        }
        default: { // 0x4DF490
            if (!(CWeather::Foggyness_SF >= 0.5f)) { // `fcomp; test ah,1; jne` (NaN returns)
                return;
            }
            if (CTimer::GetFrameCounter() % 1024) { // TODO: Maybe use a timer or something?
                return;
            }
            if (!(CVector::DistSqr(TheCamera.GetPosition(), s_FogHornPositions[0]) < sq(2000.f))) { // 0x4DF4B4: strict, the exe constant is 4000000.0
                return;
            }
            if (!AEAudioHardware.IsSoundBankLoaded(SND_BANK_GENRL_FRONTEND_GAME, SND_BANK_SLOT_FRONTEND_GAME)) { // 0x4DF4D2 (the same odd bank check as in STATE_3)
                return;
            }
            if (pFogHorn) {
                return;
            }

            pFogHorn = AESoundManager.PlaySound({
                .BankSlotID    = SND_BANK_SLOT_HORN_AND_SIREN,
                .SoundID       = 13,
                .AudioEntity   = this,
                .Pos           = s_FogHornPositions[0],
                .Volume        = 12.f, // 0x8AE5E8
                .RollOffFactor = 60.f,
                .Flags         = SOUND_REQUEST_UPDATES
            });

            s_State = eState::FOGHORN_0;
            s_LastTime = CTimer::GetTimeInMS();

            break;
        }
        }
        break;
    }
    case eState::GUNSHOTS: { // 0x4DF769
        if (s_LastTime + s_Delay > CTimer::GetTimeInMS()) { // 0x4DF76D: `ja` (strict)
            return;
        }

        // 0x4DF7D2..0x4DF7F9: |player - source| > 24 (or NaN) => the shot is fired; closer than that (or equal) the state resets
        const auto dist = (FindPlayerCoors() - m_Physical->GetPosition()).Magnitude();
        if (!(dist <= 24.f)) {
            m_Physical->SetType(ENTITY_TYPE_NOTINPOOLS);
            AudioEngine.ReportWeaponEvent(AE_WEAPON_FIRE, s_WeaponType, m_Physical);

            if (--s_GunShots) { // 0x4DF862
                assert(s_WeaponType == WEAPON_PISTOL || s_WeaponType == WEAPON_AK47); // See `PickAmbientGunFire`
                s_Delay = s_WeaponType == WEAPON_PISTOL
                    ? CAEAudioUtility::GetRandomNumberInRange(500, 1200)
                    : CAEAudioUtility::GetRandomNumberInRange(90, 450);
            } else if (CGeneral::GetRandomNumberInRange(0, 100) >= 40) { // 0x4DF82B: int rand 0..99 (0x407180), >= 40 => back to INITIAL
                s_State = eState::INITIAL;
            } else { // 0x4DF849
                PickAmbientGunFire(s_GunShots, s_WeaponType, s_Delay);
            }
        } else {
            s_State = eState::INITIAL;
        }
        s_LastTime = CTimer::GetTimeInMS();

        break;
    }
    case eState::FOGHORN_0:   // 0x4DF8A4
    case eState::FOGHORN_1: { // 0x4DF98A
        if (CTimer::GetTimeInMS() > s_LastTime + FOGHORN_STOP_DELAY) {
            if (pFogHorn) {
                pFogHorn->StopSound();
            }
            s_State = s_State == eState::FOGHORN_0
                ? eState::STATE_3   // FOGHORN_0 -> S3
                : eState::INITIAL;  // FOGHORN_1 -> INITIAL
        } else if (CTimer::GetTimeInMS() > s_LastTime + FOGHORN_FADE_OUT_DELAY) { // BUG: Since `FOGHORN_TTL` and `FOGHORN_FADE_OUT_DELAY` are both 5000 the `if` here will never be true.
            if (pFogHorn) {
                pFogHorn->m_Volume -= 3.3f;
            }
        }
        break;
    }
    case eState::STATE_3: { // 0x4DF8D1
        if (CTimer::GetTimeInMS() <= s_LastTime + 6500) { // 0x4DF8CF: `jbe` => the second horn starts 6.5 s after the first one started
            return;
        }
        if (!AEAudioHardware.IsSoundBankLoaded(SND_BANK_GENRL_FRONTEND_GAME, SND_BANK_SLOT_FRONTEND_GAME)) { // NB (Bug?): Why check this sound bank, when it's not even used below?
            return;
        }
        if (!pFogHorn) {
            pFogHorn = AESoundManager.PlaySound({
                .BankSlotID      = SND_BANK_SLOT_HORN_AND_SIREN,
                .SoundID       = 13,
                .AudioEntity   = this,
                .Pos           = s_FogHornPositions[1],
                .Volume        = 12.f, // 0x8AE5E8
                .RollOffFactor = 60.f,
                .Speed         = 1.2f,
                .Flags         = SOUND_REQUEST_UPDATES
            });

            s_State    = eState::FOGHORN_1;
            s_LastTime = CTimer::GetTimeInMS();
        }
        break;
    }
    case eState::WATERFALL_LV: { // 0x4DF9D8
        if (CWeather::WeatherRegion != eWeatherRegion::WEATHER_REGION_LV || CVector::DistSqr(TheCamera.GetPosition(), s_WaterfallPositions[1]) > sq(100.f)) {
            for (auto* s : pWaterfall) {
                if (s) {
                    s->StopSound(); // 0x4DFA3A: the pointer is not cleared here, `UpdateParameters` does it when the sound is gone
                }
            }
            s_State = eState::INITIAL;
        }
        break;
    }
    default:
        NOTSA_UNREACHABLE();
    }
}

void CAEGlobalWeaponAudioEntity::PickAmbientGunFire(int32& gunShots, eWeaponType& weaponType, uint32& delay) {
    const auto b = CAEAudioUtility::GetRandomNumberInRange(0, 1) != 0; // exe 0x4DEFE0: CAEAudioUtility::GetRandomNumberInRange(0, 1) (1 = pistol), i.e. rand() >= 16384
    gunShots     = b ? CAEAudioUtility::GetRandomNumberInRange(2, 4)       : CAEAudioUtility::GetRandomNumberInRange(4, 14);
    weaponType   = b ? WEAPON_PISTOL                                               : WEAPON_AK47;
    delay        = b ? CAEAudioUtility::GetRandomNumberInRange(500, 1'200) : CAEAudioUtility::GetRandomNumberInRange(90, 350);
    
}

void CAEGlobalWeaponAudioEntity::InjectHooks() {
    RH_ScopedVirtualClass(CAEGlobalWeaponAudioEntity, 0x862E5C, 1);
    RH_ScopedCategory("Audio/Entities");

    RH_ScopedInstall(Constructor, 0x5075B0);
    RH_ScopedInstall(Destructor, 0x506C50);
    RH_ScopedInstall(UpdateParameters, 0x4DEF90);
    RH_ScopedInstall(AddAudioEvent, 0x4DFAA0);
    RH_ScopedInstall(ProjectileFire, 0x4DF060);
    RH_ScopedInstall(ServiceAmbientGunFire, 0x4DF210);
}

CAEGlobalWeaponAudioEntity* CAEGlobalWeaponAudioEntity::Constructor() {
    this->CAEGlobalWeaponAudioEntity::CAEGlobalWeaponAudioEntity();
    return this;
}
CAEGlobalWeaponAudioEntity* CAEGlobalWeaponAudioEntity::Destructor() { this->CAEGlobalWeaponAudioEntity::~CAEGlobalWeaponAudioEntity(); return this; }
