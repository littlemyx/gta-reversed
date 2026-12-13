/*
    Plugin-SDK file
    Authors: GTA Community. See more here
    https://github.com/DK22Pac/plugin-sdk
    Do not delete this comment block. Respect others' work!
*/
#include "StdInc.h"

#include "Weapon.h"

#include "Glass.h"
#include "WeaponInfo.h"
#include "CreepingFire.h"
#include "BulletInfo.h"
#include "InterestingEvents.h"
#include "Shadows.h"
#include "Birds.h"
#include "Automobile.h"
#include "DamageManager.h"
#include "SurfaceInfos_c.h"
#include "VehicleModelInfo.h"
#include "RwHelper.h"
#include "TaskSimpleUseGun.h"
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#include <intrin.h>
#endif

//float& PELLET_COL_SCALE_RATIO_MULT = *(float*)0x8D6128; // 1.3

void CWeapon::InjectHooks() {
    RH_ScopedClass(CWeapon);
    RH_ScopedCategoryGlobal();

    RH_ScopedInstall(Constructor, 0x73B430);

    RH_ScopedInstall(Shutdown, 0x73A380);
    RH_ScopedInstall(Reload, 0x73AEB0);
    RH_ScopedInstall(IsTypeMelee, 0x73B1C0);
    RH_ScopedInstall(IsType2Handed, 0x73B1E0);
    RH_ScopedInstall(IsTypeProjectile, 0x73B210);
    RH_ScopedInstall(HasWeaponAmmoToBeUsed, 0x73B2A0);
    RH_ScopedInstall(InitialiseWeapons, 0x73A300);
    RH_ScopedInstall(ShutdownWeapons, 0x73A330);
    RH_ScopedInstall(UpdateWeapons, 0x73A360);
    RH_ScopedInstall(AddGunshell, 0x73A3E0);
    RH_ScopedInstall(ProcessLineOfSight, 0x73B300);
    RH_ScopedInstall(StopWeaponEffect, 0x73B360);
    RH_ScopedInstall(TargetWeaponRangeMultiplier, 0x73B380);
    RH_ScopedInstall(Initialise, 0x73B4A0);
    RH_ScopedInstall(DoWeaponEffect, 0x73E690);
    RH_ScopedInstall(FireSniper, 0x73AAC0);
    RH_ScopedInstall(TakePhotograph, 0x73C1F0);
    RH_ScopedInstall(DoDoomAiming, 0x73CDC0);
    RH_ScopedInstall(GenerateDamageEvent, 0x73A530);
    RH_ScopedInstall(FireInstantHitFromCar2, 0x73CBA0);
    RH_ScopedInstall(Update, 0x73DB40);
    RH_ScopedInstall(SetUpPelletCol, 0x73C710);
    RH_ScopedInstall(FireAreaEffect, 0x73E800);
    RH_ScopedInstall(FireInstantHitFromCar, 0x73EC40);
    RH_ScopedInstall(FireFromCar, 0x73FA20);
    RH_ScopedInstall(FireInstantHit, 0x73FB10);
    RH_ScopedInstall(FireProjectile, 0x741360);
    RH_ScopedInstall(DoBulletImpact, 0x73B550);
    RH_ScopedInstall(LaserScopeDot, 0x73A8D0);
    RH_ScopedInstall(FireM16_1stPerson, 0x741C00);
    RH_ScopedInstall(Fire, 0x742300);
    RH_ScopedGlobalInstall(DoTankDoomAiming, 0x73D1E0);
    RH_ScopedGlobalInstall(DoDriveByAutoAiming, 0x73D720);
    RH_ScopedGlobalInstall(FindNearestTargetEntityWithScreenCoors, 0x73E240);
    RH_ScopedGlobalInstall(EvaluateTargetForHeatSeekingMissile, 0x73E560);
    RH_ScopedGlobalInstall(CheckForShootingVehicleOccupant, 0x73F480);
    RH_ScopedGlobalInstall(PickTargetForHeatSeekingMissile, 0x73F910);
    RH_ScopedOverloadedInstall(CanBeUsedFor2Player, "Static", 0x73B240, bool(*)(eWeaponType));
    RH_ScopedOverloadedInstall(CanBeUsedFor2Player, "Method", 0x73DEF0, bool(CWeapon::*)());
    RH_ScopedGlobalInstall(FireOneInstantHitRound, 0x73AF00);
}

// 0x73B430
CWeapon::CWeapon(eWeaponType weaponType, uint32 ammo) :
    m_Type{ weaponType },
    m_TotalAmmo{ std::min<uint32>(ammo, 99'999) }
{
    Reload();
}

// 0x73B4A0
void CWeapon::Initialise(eWeaponType weaponType, int32 ammo, CPed* owner) {
    m_Type = weaponType;
    m_State = eWeaponState::WEAPONSTATE_READY;
    m_AmmoInClip = 0;
    m_TotalAmmo = std::min(ammo, 99999);

    Reload(owner);

    m_TimeForNextShotMs = 0;

    for (const auto m : CWeaponInfo::GetWeaponInfo(m_Type)->GetModels()) {
        if (m != MODEL_INVALID) {
            CModelInfo::GetModelInfo(m)->AddRef();
        }
    }

    m_FxSystem = nullptr;
    m_DontPlaceInHand = false;
}

// 0x73A300
void CWeapon::InitialiseWeapons() {
    CWeaponInfo::Initialise();
    CShotInfo::Initialise();
    CExplosion::Initialise();
    CProjectileInfo::Initialise();
    CBulletInfo::Initialise();

    bPhotographHasBeenTaken = false;
    ms_bTakePhoto = false;
}

// 0x73A330
void CWeapon::ShutdownWeapons() {
    CWeaponInfo::Shutdown();
    CShotInfo::Shutdown();
    CExplosion::Shutdown();
    CProjectileInfo::Shutdown();
    CBulletInfo::Shutdown();

    ms_PelletTestCol.RemoveCollisionVolumes();
}

// 0x73A380
void CWeapon::Shutdown() {
    for (const auto m : CWeaponInfo::GetWeaponInfo(m_Type)->GetModels()) {
        if (m != MODEL_INVALID) {
            CModelInfo::GetModelInfo(m)->RemoveRef();
        }
    }

    m_Type            = eWeaponType::WEAPON_UNARMED;
    m_State           = eWeaponState::WEAPONSTATE_READY;
    m_TotalAmmo       = 0;
    m_AmmoInClip      = 0;
    m_TimeForNextShotMs = 0;
}

// 0x73A3E0
void CWeapon::AddGunshell(CEntity* creator, CVector& position, const CVector2D& direction, float size) {
    if (!creator || !creator->GetIsOnScreen()) {
        return;
    }

    // originally squared; 0x73A41D..0x73A44A: (dz * dz + dx * dx) + dy * dy
    {
        const auto d = TheCamera.GetPosition() - creator->GetPosition();
        const float sqDist = (d.z * d.z + d.x * d.x) + d.y * d.y;
        if (sqDist > sq(10.0f)) {
            return;
        }
    }

    // Add gunshell fx particle
    FxPrtMult_c fxprt(0.5f, 0.5f, 0.5f, 1.0f, size, 1.0f, 1.0f);
    switch (m_Type) {
    case eWeaponType::WEAPON_SPAS12_SHOTGUN:
    case eWeaponType::WEAPON_SHOTGUN:
        fxprt.SetColor(0.6f, 0.1f, 0.1f);
    }
    // 0x73A460..0x73A49B: z = ((rand() / 32768) * 0.06f * 20.0f) + 0.39999998f (the exe constant 0x862D50), then ANOTHER rand through GetRandomNumberInRange(-20, 20) whose result is discarded
    const float zVel = (float)X87R(X87R(X87R((x87d)rand() * (x87d)RAND_MAX_FLOAT_RECIPROCAL * 0.06f) * 20.0f) + std::bit_cast<float>(0x3ECCCCCCu));
    (void)CGeneral::GetRandomNumberInRange(-20, 20);
    g_fx.m_GunShell->AddParticle(position, { direction.x, direction.y, zVel }, 0.0f, fxprt);
}

// 0x73A530
bool CWeapon::GenerateDamageEvent(CPed* victim, CEntity* creator, eWeaponType weaponType, int32 damageFactor, ePedPieceTypes pedPiece, uint8 direction) {
    CPedDamageResponseCalculator pedDmgRespCalc{
        creator,
        (float)damageFactor,
        weaponType,
        pedPiece,
        false
    };

    CEventDamage eventDmg{
        creator,
        CTimer::GetTimeInMS(),
        weaponType,
        pedPiece,
        direction,
        false,
        victim->bInVehicle
    };

    if (   victim->m_fHealth <= 0.f
        && CLocalisation::Blood()
        && CLocalisation::KickingWhenDown()
        && [&] { const auto t = victim->GetTaskManager().GetSimplestActiveTask(); return t && t->GetTaskType() == TASK_SIMPLE_DEAD; }() // 0x73A5F0: the exe checks for a task
    ) {
        const auto floorHitAnim = CAnimManager::BlendAnimation(
            victim->GetRpClump(),
            ANIM_GROUP_DEFAULT,
            RpAnimBlendClumpGetFirstAssociation(victim->GetRpClump(), ANIMATION_IS_FRONT)
                ? ANIM_ID_FLOOR_HIT_F
                : ANIM_ID_FLOOR_HIT
        );
        if (floorHitAnim) {
            floorHitAnim->SetFlag(ANIMATION_IS_FINISH_AUTO_REMOVE, false);
            floorHitAnim->Start();
        }
        return true;
    }

    if (!victim->IsAlive()) {
        return true;
    }

    if (!eventDmg.AffectsPed(victim)) { // 0x73A687
        return false;
    }

    if (creator == FindPlayerPed()) {
        CCrime::ReportCrime(CRIME_DAMAGED_PED, victim, static_cast<CPed*>(creator));
    }

    pedDmgRespCalc.ComputeDamageResponse(
        victim,
        eventDmg.m_damageResponse,
        true
    );

    bool ret = true;
    if (!victim->bInVehicle && (
           (!notsa::IsFixBugs() || CWeaponInfo::TypeIsWeapon(weaponType)) && CWeaponInfo::GetWeaponInfo(weaponType)->m_nWeaponFire == eWeaponFire::WEAPON_FIRE_MELEE
        || weaponType == WEAPON_FALL && creator && creator->GetIsTypeObject()
    )) { // 0x73A6F1
        eventDmg.ComputeAnim(victim, true);
        switch (eventDmg.m_nAnimID) {
        case ANIM_ID_SHOT_PARTIAL:
        case ANIM_ID_SHOT_LEFTP:
        case ANIM_ID_SHOT_PARTIAL_B:
        case ANIM_ID_SHOT_RIGHTP: { //> 0x73A769 - Inverted
            auto anim = RpAnimBlendClumpGetAssociation(victim->GetRpClump(), eventDmg.m_nAnimID);
            if (!anim) {
                anim = CAnimManager::AddAnimation(
                    victim->GetRpClump(),
                    (AssocGroupId)eventDmg.m_nAnimGroup,
                    (AnimationId)eventDmg.m_nAnimID
                );
            }
            anim->m_BlendAmount = 0.f;
            anim->m_BlendDelta = eventDmg.m_fAnimBlend;
            anim->m_Speed = eventDmg.m_fAnimSpeed;
            anim->SetCurrentTime(0.f); // 0x73A7A4: NOT Start() (the playing flag is not touched)
            eventDmg.m_bAnimAdded = true; // 0x73A7A9
            break;
        }
        case ANIM_ID_NO_ANIMATION_SET:
            break;
        case ANIM_ID_DOOR_LHINGE_O:
            ret = false;
            break;
        default: { //< 0x73A7B5
            const auto a = CAnimManager::BlendAnimation(
                victim->GetRpClump(),
                (AssocGroupId)eventDmg.m_nAnimGroup,
                (AnimationId)eventDmg.m_nAnimID,
                eventDmg.m_fAnimBlend
            );
            a->m_Speed = eventDmg.m_fAnimSpeed;
            eventDmg.m_bAnimAdded = true; // 0x73A7E2 (the exe does not touch the anim's playing flag here)
            break;
        }
        }
    }

    // 0x73A828
    eventDmg.m_bStealthMode =
           creator
        && creator->GetIsTypePed()
        && [&] { // 0x73A804: active task of the creator (may be null) is a stealth kill, or silenced pistol
            const auto t = creator->AsPed()->GetTaskManager().GetActiveTask();
            return (t && t->GetTaskType() == TASK_SIMPLE_STEALTH_KILL) || weaponType == WEAPON_PISTOL_SILENCED;
        }();

    if (!victim->bInVehicle || !(victim->m_fHealth > 0.f) || !victim->GetTaskManager().GetActiveTask() || victim->GetTaskManager().GetActiveTask()->GetTaskType() != TASK_SIMPLE_GANG_DRIVEBY) {
        victim->GetEventGroup().Add(eventDmg);
    }

    return ret;

}

// 0x73A8D0
bool CWeapon::LaserScopeDot(CVector* outCoord, float* outSize) {
    /* UNUSED */
    NOTSA_UNREACHABLE_RET(false);
}

// 0x73AAC0
bool CWeapon::FireSniper(CPed* shooter, CEntity* victim, CVector* target) {
    const CCam& activeCam = CCamera::GetActiveCamera();

    if (FindPlayerPed() == shooter) {
        switch (activeCam.m_nMode) {
        case MODE_M16_1STPERSON:
        case MODE_SNIPER:
        case MODE_CAMERA:
        case MODE_ROCKETLAUNCHER:
        case MODE_ROCKETLAUNCHER_HS:
        case MODE_M16_1STPERSON_RUNABOUT:
        case MODE_SNIPER_RUNABOUT:
        case MODE_ROCKETLAUNCHER_RUNABOUT:
        case MODE_ROCKETLAUNCHER_RUNABOUT_HS:
            break;
        default:
            return false;
        }
    }

    // todo: make sense of literals.
    float vecFrontZ_Y = (activeCam.m_vecFront.z * 0.145f - activeCam.m_vecFront.y * 0.98940003f) + activeCam.m_vecFront.x * 0.f; // 0x73AB5C: the x term (* 0.0) is added too (NaN for a NaN / inf front)

    if (vecFrontZ_Y > 0.99699998f)
        CCoronas::MoonSize = (CCoronas::MoonSize + 1) % 8;

    // 0x73ABE1: only a COPY (front * 16) is handed to AddBullet, the local direction stays normalised and is used for the gun shot events (* 40, not * 16 * 40)
    CVector dir = activeCam.m_vecFront;
    dir.Normalise();
    const CVector velocity = dir * 16.0f;

    CBulletInfo::AddBullet(shooter, m_Type, activeCam.m_vecSource, velocity);

    // recoil effect for players
    if (shooter->IsPlayer()) {
        CVector creatorPos = FindPlayerPed()->GetPosition(); // 0x73AC66..0x73ACAD: the player PED position (FindPlayerPed(-1)), not the vehicle one
        CPad* creatorPad = CPad::GetPad(shooter->m_nPedType);

        creatorPad->StartShake_Distance(240, 128, creatorPos);
        CamShakeNoPos(&TheCamera, 0.2f);
    }

    if (shooter->GetIsTypePed()) {
        CCrime::ReportCrime(CRIME_FIRE_WEAPON, shooter, shooter);
    } else if (shooter->GetIsTypeVehicle() && shooter->m_roadRageWith) {
        CCrime::ReportCrime(CRIME_FIRE_WEAPON, shooter, shooter->m_roadRageWith);
    }

    CVector targetPoint = dir * 40.0f + activeCam.m_vecSource;
    bool hasNoSound = m_Type == eWeaponType::WEAPON_PISTOL_SILENCED || m_Type == eWeaponType::WEAPON_TEARGAS;
    CEventGroup* eventGroup = GetEventGlobalGroup();

    CEventGunShot gs(shooter, activeCam.m_vecSource, targetPoint, hasNoSound);
    eventGroup->Add(static_cast<CEvent*>(&gs), false);

    dir.Normalise(); // 0x73AD9C: normalised a second time
    targetPoint = dir * 40.0f + activeCam.m_vecSource;
    CEventGunShotWhizzedBy gsw(shooter, activeCam.m_vecSource, targetPoint, hasNoSound);
    eventGroup->Add(static_cast<CEvent*>(&gsw), false);

    g_InterestingEvents.Add(CInterestingEvents::EType::INTERESTING_EVENT_22, shooter);

    return true;
}

// 0x73AEB0
void CWeapon::Reload(CPed* owner) {
    if (!m_TotalAmmo) {
        return;
    }

    // 0x73B430 / 0x73B4A0: the exe loads the clip size with `movsx` (sign-extended 16 bit) and compares it unsigned
    const uint32 ammo = (uint32)(int32)(int16)GetWeaponInfo(owner).m_nAmmoClip;
    m_AmmoInClip = std::min(ammo, m_TotalAmmo);
}

// 0x73B1C0
bool CWeapon::IsTypeMelee() {
    return GetWeaponInfo().m_nWeaponFire == eWeaponFire::WEAPON_FIRE_MELEE;
}

// 0x73B1E0
bool CWeapon::IsType2Handed() {
    switch (m_Type) {
    case eWeaponType::WEAPON_M4:
    case eWeaponType::WEAPON_AK47:
    case eWeaponType::WEAPON_SPAS12_SHOTGUN:
    case eWeaponType::WEAPON_SHOTGUN:
    case eWeaponType::WEAPON_SNIPERRIFLE:
    case eWeaponType::WEAPON_FLAMETHROWER:
    case eWeaponType::WEAPON_COUNTRYRIFLE:
        return true;
    }
    return false;
}

// 0x73B210
bool CWeapon::IsTypeProjectile() {
    switch (m_Type) {
    case eWeaponType::WEAPON_GRENADE:
    case eWeaponType::WEAPON_REMOTE_SATCHEL_CHARGE:
    case eWeaponType::WEAPON_TEARGAS:
    case eWeaponType::WEAPON_MOLOTOV:
    case eWeaponType::WEAPON_FREEFALL_BOMB:
        return true;
    }
    return false;
}

// 0x73B240
bool CWeapon::CanBeUsedFor2Player(eWeaponType weaponType) {
    switch (weaponType) {
    case eWeaponType::WEAPON_CHAINSAW:
    case eWeaponType::WEAPON_SNIPERRIFLE:
    case eWeaponType::WEAPON_RLAUNCHER:
    case eWeaponType::WEAPON_PARACHUTE:
        return false;
    }
    return true;
}

// 0x73B2A0
bool CWeapon::HasWeaponAmmoToBeUsed() {
    switch (m_Type) {
    case eWeaponType::WEAPON_UNARMED:
    case eWeaponType::WEAPON_BRASSKNUCKLE:
    case eWeaponType::WEAPON_GOLFCLUB:
    case eWeaponType::WEAPON_NIGHTSTICK:
    case eWeaponType::WEAPON_KNIFE:
    case eWeaponType::WEAPON_BASEBALLBAT:
    case eWeaponType::WEAPON_KATANA:
    case eWeaponType::WEAPON_CHAINSAW:
    case eWeaponType::WEAPON_DILDO1:
    case eWeaponType::WEAPON_DILDO2:
    case eWeaponType::WEAPON_VIBE1:
    case eWeaponType::WEAPON_VIBE2:
    case eWeaponType::WEAPON_FLOWERS:
    case eWeaponType::WEAPON_PARACHUTE:
        return true;
    }
    return m_TotalAmmo != 0;
}

// 0x73B300
bool CWeapon::ProcessLineOfSight(const CVector& startPoint, const CVector& endPoint, CColPoint& outColPoint, CEntity*& outEntity, eWeaponType weaponType, CEntity* arg5,
                                 bool buildings, bool vehicles, bool peds, bool objects, bool dummies, bool arg11, bool doIgnoreCameraCheck) {
    CBirds::HandleGunShot(&startPoint, &endPoint);
    CShadows::GunShotSetsOilOnFire(startPoint, endPoint);
    return CWorld::ProcessLineOfSight(startPoint, endPoint, outColPoint, outEntity, buildings, vehicles, peds, objects, dummies, false, doIgnoreCameraCheck, true);
}

// 0x73B360
void CWeapon::StopWeaponEffect() {
    if (m_FxSystem && m_Type != WEAPON_MOLOTOV) {
        m_FxSystem->Kill();
        m_FxSystem = nullptr;
    }
}

// 0x73B380
float CWeapon::TargetWeaponRangeMultiplier(CEntity* target, CEntity* weaponOwner) {
    if (!target || !weaponOwner) {
        return 1.0f;
    }

    switch (target->GetType()) {
    case ENTITY_TYPE_VEHICLE: {
        if (!target->AsVehicle()->IsBike()) {
            return 3.0f;
        }
        break;
    }
    case ENTITY_TYPE_PED: {
        CPed* pedVictim = target->AsPed();

        if (pedVictim->m_pVehicle && !pedVictim->m_pVehicle->IsBike()) {
            return 3.0f;
        }

        if (CEntity* attachedTo = pedVictim->m_pAttachedTo) {
            if (attachedTo->GetIsTypeVehicle() && !attachedTo->AsVehicle()->IsBike()) {
                return 3.0f;
            }
        }

        break;
    }
    }

    if (!weaponOwner->GetIsTypePed() || !weaponOwner->AsPed()->IsPlayer()) {
        return 1.0f;
    }

    switch (CCamera::GetActiveCamera().m_nMode) {
    case MODE_TWOPLAYER_IN_CAR_AND_SHOOTING:
        return 2.0f;
    case MODE_HELICANNON_1STPERSON:
        return 3.0f;
    }

    return 1.0f;
}

// 0x73B550
void CWeapon::DoBulletImpact(CEntity* firedBy, CEntity* victim, const CVector& startPoint, const CVector& endPoint, const CColPoint& hitCP, int32 incrementalHit) {
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog180Entry(startPoint, endPoint, firedBy, victim); // BOOTLOG180 (log only)
    notsa::rr::BootLog34Impact(firedBy, victim, startPoint, endPoint, hitCP, incrementalHit, _ReturnAddress());
    // BOOTLOG121 NOTSA_BOOTLOG_TRACE (log only, pure reads): the hit (victim entity = e)
    notsa::rr::BootLog121Row(notsa::rr::BL121_TRACE, "tr.impact", victim, "firedByType,firedByModel,sx,sy,sz,ex,ey,ez,hitx,hity,hitz,incr,victimTestShotInVeh", { firedBy ? (int)firedBy->GetType() : -1, firedBy ? (int)firedBy->m_nModelIndex : -1,
        startPoint.x, startPoint.y, startPoint.z, endPoint.x, endPoint.y, endPoint.z, hitCP.m_vecPoint.x, hitCP.m_vecPoint.y, hitCP.m_vecPoint.z, (int)incrementalHit, victim && victim->GetIsTypePed() ? (victim->AsPed()->bTestForShotInVehicle ? 1 : 0) : -1 });
    notsa::rr::BootLogMovRow("bullet.impact", victim, "weapon,incr,firedByType,firedByHandle,firedByModel,sx,sy,sz,ex,ey,ez,hx,hy,hz,nx,ny,nz,pieceB,surfB,procLevel", { (int)GetType(), (int)incrementalHit, firedBy ? (int)firedBy->GetType() : -1, firedBy && firedBy->GetIsTypePed() ? (int)CPools::GetPedRef(firedBy->AsPed()) : -1, firedBy ? (int)firedBy->m_nModelIndex : -1,
        startPoint.x, startPoint.y, startPoint.z, endPoint.x, endPoint.y, endPoint.z, hitCP.m_vecPoint.x, hitCP.m_vecPoint.y, hitCP.m_vecPoint.z, hitCP.m_vecNormal.x, hitCP.m_vecNormal.y, hitCP.m_vecNormal.z, (int)hitCP.m_nPieceTypeB, (int)hitCP.m_nSurfaceTypeB, (int)g_LoadMonitor.GetProcLevel() }, true); // BOOTLOG158 (log only)
#endif
    const auto firedByPed = firedBy && firedBy->GetIsTypePed() // exe 0x73B586: firedBy may be null here
        ? firedBy->AsPed()
        : nullptr;
    const auto firedByPlayer = firedByPed && firedByPed->IsPlayer()
        ? firedByPed->AsPlayer()
        : nullptr;

    const auto wi = &GetWeaponInfo(firedByPed);

    if (firedByPed && firedByPed->IsPlayer()) {
        CCrime::ReportCrime(CRIME_FIRE_WEAPON, victim, firedByPed);
    }

    if (victim) { // Inverted
        CBulletTraces::AddTrace( // 0x73B60C
            incrementalHit
                ? startPoint + (hitCP.m_vecPoint - startPoint) * 0.4f
                : startPoint,
            hitCP.m_vecPoint,
            GetType(),
            firedBy
        );

        const auto DoBulletHitFx = [&] {
            if (incrementalHit <= 0) {
                const auto angle = (endPoint - startPoint).Normalized().Dot(hitCP.m_vecNormal);
                if (angle < 0.f) { // Normal is opposite to that of the bullet's direction
                    AudioEngine.ReportBulletHit(
                        victim,
                        hitCP.m_nSurfaceTypeB,
                        hitCP.m_vecPoint,
                        RadiansToDegrees(x87::asin(-angle))
                    );
                }
            }
        };

#ifdef FIX_BUGS
        if (firedByPlayer && (firedByPlayer != victim || firedBy->GetStatus() == STATUS_PLAYER)) { // 0x73B6D0
#else
        if (firedByPlayer && firedByPlayer != victim || firedBy->GetStatus() == STATUS_PLAYER) { // 0x73B6D0
#endif
            if (notsa::contains({ ENTITY_TYPE_PED, ENTITY_TYPE_VEHICLE, ENTITY_TYPE_OBJECT }, victim->GetType())) {
                if (CStats::GetStatValue(STAT_BULLETS_FIRED) >= CStats::GetStatValue(STAT_BULLETS_THAT_HIT)) {
                    CStats::IncrementStat(STAT_BULLETS_THAT_HIT);
                }
            }
            if (firedByPed && CWeaponInfo::TypeHasSkillStats(GetType())) { // 0x73B738 (0x73B740: the exe skips the block unless the shooter is a ped, and reads +0x71C of any ped)
                // Redundant `if` check here was removed
                if ([&]{
                    const auto victimEntity = notsa::coalesce(firedByPed->m_pTargetedObject, victim);

                    // NOTE: The code is written upside down to make the controlflow easier

                    if (victimEntity->GetIsTypePed() && CPedGroups::AreInSameGroup(victimEntity->AsPed(), firedByPed)) {
                        return false;
                    }

                    switch (victimEntity->GetType()) {
                    case eEntityType::ENTITY_TYPE_PED: {
                        const auto victimPed = victimEntity->AsPed();
                        return !CPedGroups::AreInSameGroup(victimPed, firedByPed) && victimPed->m_fHealth > 0.f;
                    }
                    case eEntityType::ENTITY_TYPE_VEHICLE: {
                        const auto victimVeh = victimEntity->AsVehicle();
                        if (notsa::contains(eCarPiece_WheelPieces, (eCarPiece)hitCP.m_nPieceTypeB)) {
                            if (!victimVeh->BurstTyre(hitCP.m_nPieceTypeB, true)) {
                                return false;
                            }
                        }
                        if (victimVeh->physicalFlags.bBulletProof || !victimVeh->vehicleFlags.bCanBeDamaged) {
                            return false;
                        }
                        if (victimVeh->m_fHealth <= 0.f || victimVeh->GetStatus() == STATUS_WRECKED) {
                            return false;
                        }
                        return true;
                    }
                    case eEntityType::ENTITY_TYPE_OBJECT: {
                        const auto victimObj = victimEntity->AsObject();
                        return victimObj->m_fHealth > 0.f && victimObj->m_nColDamageEffect && victimObj->m_pObjectInfo->m_fColDamageMultiplier >= 0.5f;
                    }
                    }
                    return false;
                }()) {
                    CStats::UpdateStatsWhenWeaponHit(GetType());
                }
                
            }
        }

        if (!victim->GetIsTypePed()) { // 0x73B85B
            CGlass::WasGlassHitByBullet(victim, hitCP.m_vecPoint);

            const auto DoBulletImpactFx = [&] {
                if (TheCamera.IsSphereVisible(hitCP.m_vecPoint, 1.f)) {
                    g_fx.AddBulletImpact(
                        hitCP.m_vecPoint,
                        hitCP.m_vecNormal,
                        hitCP.m_nSurfaceTypeB,
                        incrementalHit ? 2 : 8,
                        hitCP.m_nLightingB.GetCurrentLighting() // exe 0x73BB7B/0x73BF0D/0x73C028 read the B lighting (+0x25), the port read A
                    );
                }
            };

            switch (victim->GetType()) {
            case eEntityType::ENTITY_TYPE_BUILDING: { // 0x73C014
                DoBulletImpactFx();
                if (firedByPlayer) {
                    firedByPlayer->GetPlayerData()->m_nModelIndexOfLastBuildingShot = victim->m_nModelIndex;
                }
                break;
            }
            case eEntityType::ENTITY_TYPE_VEHICLE: { // 0x73BD2A
                const auto victimVeh = victim->AsVehicle();
                if (!notsa::contains(eCarPiece_WheelPieces, (eCarPiece)hitCP.m_nPieceTypeB)) {
                    victimVeh->InflictDamage(
                        firedBy,
                        GetType(),
                        (float)(firedByPlayer && TheCamera.GetActiveCam().m_nMode == MODE_TWOPLAYER_IN_CAR_AND_SHOOTING ? 2 * wi->m_nDamage : wi->m_nDamage),
                        hitCP.m_vecPoint
                    );
                    DoBulletImpactFx();
                    if (g_LoadMonitor.GetProcLevel() != eProcessingLevel::HIGH) { // 0x73BF6C - NOTE/TODO: Useless, remove
                        const auto wepForceMult = [this]{
                            switch (GetType()) {
                            case WEAPON_DESERT_EAGLE:
                            case WEAPON_MINIGUN:
                                return -20.f;
                            case WEAPON_SHOTGUN:
                            case WEAPON_SPAS12_SHOTGUN:
                                return -4.0f;
                            default:
                                return -10.f;
                            }
                        }();
#ifdef NOTSA_STATEHASH
                        { const float k158 = wepForceMult * std::min(1.f, victimVeh->m_fMass * ExeRecip(1000.f)); const CVector rel158 = hitCP.m_vecPoint - victimVeh->GetPosition();
                          notsa::rr::BootLogMovRow("bullet.vehForce", victimVeh, "mult,mass,k,fx,fy,fz,px,py,pz", { wepForceMult, victimVeh->m_fMass, k158, hitCP.m_vecNormal.x * k158, hitCP.m_vecNormal.y * k158, hitCP.m_vecNormal.z * k158, rel158.x, rel158.y, rel158.z }, true); } // BOOTLOG158 (log only)
#endif
#ifdef NOTSA_STATEHASH
                        { const float mr174 = victimVeh->m_fMass * ExeRecip(1000.f), mn174 = std::min(1.f, mr174), k174 = wepForceMult * mn174; const CVector f174 = hitCP.m_vecNormal * k174, rel174 = hitCP.m_vecPoint - victimVeh->GetPosition();
                          notsa::rr::BootLog174Hit(victimVeh, hitCP, wepForceMult, victimVeh->m_fMass, mr174, mn174, k174, f174, rel174); } // BOOTLOG174 (log only)
#endif
                        victimVeh->ApplyForce(
                            hitCP.m_vecNormal * (wepForceMult * std::min(1.f, victimVeh->m_fMass * ExeRecip(1000.f))),
                            hitCP.m_vecPoint - victimVeh->GetPosition(),
                            true
                        );
                    }
                } else { // 0x73BD3F
                    victimVeh->BurstTyre(hitCP.m_nPieceTypeB, true);
                    g_fx.AddTyreBurst(hitCP.m_vecPoint, hitCP.m_vecNormal);
                    if (firedByPed) { // Add event to occupants
                        const auto AddEventVehicleDamageWeapon = [&](CPed* ped) {
                            if (ped) {
                                ped->GetEventGroup().Add(CEventVehicleDamageWeapon{
                                    victimVeh,
                                    firedBy,
                                    GetType()
                                });
                            }
                        };
                        AddEventVehicleDamageWeapon(victimVeh->m_pDriver);
                        rng::for_each(victimVeh->GetPassengers(), AddEventVehicleDamageWeapon);
                    }
                }
                break;
            }
            case eEntityType::ENTITY_TYPE_OBJECT: { // 0x73BB4F
                const auto victimObj = victim->AsObject();
                const auto oinfo     = victimObj->m_pObjectInfo;

                DoBulletImpactFx();
                if (victimObj->m_nColDamageEffect < 200) {
                    if (!victimObj->physicalFlags.bDisableCollisionForce && oinfo->m_fColDamageMultiplier < 99.9f) {
                        if (victimObj->GetIsStatic() && oinfo->m_fUprootLimit <= 0.f) {
                            victimObj->SetIsStatic(false);
                            victimObj->AddToMovingList();
                        }
                        if (!victimObj->GetIsStatic()) { // 0x73BC6B - Move the object a little
                            float force = -2.f;
                            if (victimObj->physicalFlags.bDisableZ || victimObj->physicalFlags.bDisableMoveForce) {
                                force *= 0.1f;
                            }
                            if (incrementalHit) {
                                force *= 0.2f;
                            }
                            victimObj->ApplyForce(
                                hitCP.m_vecNormal * force,
                                hitCP.m_vecPoint - victimObj->GetPosition(),
                                true
                            );
                        }
                    }
                    victimObj->ObjectDamage(50.f, &hitCP.m_vecPoint, &hitCP.m_vecNormal, firedBy, GetType()); // 0x73BD0C: every ColDamageEffect < 200 path ends here (the port skipped it)
                } else { // 0x73BB94
                    victimObj->ObjectDamage(
                        [&]{
                            switch (oinfo->m_nGunBreakMode) {
                            case 1:  return 151.f;
                            case 2:  return 151.f * oinfo->m_fSmashMultiplier;
                            default: return 50.f;
                            }
                        }(),
                        &hitCP.m_vecPoint,
                        &hitCP.m_vecNormal,
                        firedBy,
                        GetType()
                    );
                }

                break;
            }
            }
            DoBulletHitFx();
        } else if (victim != firedBy) {
            const auto victimPed = victim->AsPed();
            if (   !firedByPed
                || firedByPed->m_nPedType != victimPed->m_nPedType
                || notsa::contains({ PED_TYPE_CIVMALE, PED_TYPE_CIVFEMALE }, victimPed->m_nPedType)
                || firedByPlayer
            ) {
                const auto bAddBloodFx = [&]{
                    if (incrementalHit > 0) { // 0x73B8B8 (the exe's blood flag is preset to 1 here: incremental hits still add blood)
                        return true;
                    }
                    DoBulletHitFx();
                    return GenerateDamageEvent(
                        victimPed,
                        firedBy,
                        GetType(),
                        [&] {
                            if (firedByPlayer
                                && (victim->GetPosition() - startPoint).Magnitude() < 1.f // 0x73B9F8: Magnitude() < 1.0, not squared <= 1
                                && !victimPed->bNoCriticalHits
                                && !notsa::contains({ WEAPON_SHOTGUN, WEAPON_SPAS12_SHOTGUN }, GetType())
                            ) {
                                return 150;
                            }
                            return incrementalHit < 0
                                ? -(incrementalHit * (int32)wi->m_nDamage)
                                : (int32)wi->m_nDamage;
                        }(),
                        (ePedPieceTypes)hitCP.m_nPieceTypeB,
                        victimPed->GetLocalDirection(startPoint - victimPed->GetPosition2D())
                    );
                }();
                if (firedByPlayer) { // 0x73BA79
                    CCrime::ReportCrime(CRIME_DAMAGE_CAR, victim, firedByPed);
                }
                if (CLocalisation::Blood() && bAddBloodFx) { // 0x73BA81
                    g_fx.AddBlood(
                        hitCP.m_vecPoint,
                        hitCP.m_vecNormal,
                        hitCP.m_nPieceTypeB == ePedPieceTypes::PED_PIECE_HEAD
                                ? victimPed->m_fHealth < 0.f ? 32 : 16 // 0x73BABA: 32 only when health < 0
                                : incrementalHit ? 4 : 8,
                        victimPed->m_fContactSurfaceBrightness
                    );
                }
            }
        } else {
            return; // 0x73B8A1: victim == shooter jumps straight to the epilogue (no pad shake)
        }
    } else {
        CBulletTraces::AddTrace(startPoint, endPoint, GetType(), firedBy);
    }

    // 0x73C11B [Moved down here]
    if (firedByPed && firedByPed->IsPlayer()) { // 0x73C14B
        firedByPed->AsPlayer()->GetPadFromPlayer()->StartShake_Distance(
            240,
            128,
            FindPlayerPed()->GetPosition()
        );
    }
}

// 0x73C1F0
bool CWeapon::TakePhotograph(CEntity* owner, const CVector* point) {
    UNUSED(owner);

    if (point) {
        if (const auto fx = g_fxMan.CreateFxSystem("camflash", *point, nullptr, false)) {
            fx->PlayAndKill();
        }
    }

    if (CCamera::GetActiveCamera().m_nMode != MODE_CAMERA) {
        return false;
    }

    CPickups::PictureTaken();
    bPhotographHasBeenTaken = true;
    ms_bTakePhoto = true;
    CStats::IncrementStat(STAT_PHOTOGRAPHS_TAKEN, 1.0f);

    // NOTSA - Optimization
    const auto& camMat = TheCamera.GetMatrix();
    const auto& camPos = camMat.GetPosition();

#ifdef NOTSA_STANDALONE_RUN
    // NOTSA-AUDIT (0x73C2B5 / 0x73C521): the exe skips a ped / object when `!(sqrt((z*z + y*y) + x*x) < 125)` (fsqrt + fcomp + `jp`), not on the squared distance. Despite the name this is TRUE when
    // the position is OUT of range (upstream's object loop below used it inverted: objects were only photographed when farther than 125 m).
    const auto IsPosInRange = [&](const CVector& worldPos) {
        // 0x73C2C4: the differences (fsub of a float memory operand), the squares and the root all stay in extended precision
        const x87d dx = (x87d)worldPos.x - camPos.x, dy = (x87d)worldPos.y - camPos.y, dz = (x87d)worldPos.z - camPos.z;
        return !(x87::sqrt((dz * dz + dy * dy) + dx * dx) < (x87d)125.0f);
    };
#else
#line 779
    const auto IsPosInRange = [&](const CVector& worldPos) {
        return (camPos - worldPos).SquaredMagnitude() >= sq(125.f); // NOTSA: Using squared mag.
    };
#endif
#line 782

    // Check is in position in camera's frame
    const auto IsPosInCamFrame = [](const CVector& worldPos) {
        CVector pedHeadPos_Screen;
        if (float _w, _h; !CSprite::CalcScreenCoors(worldPos, &pedHeadPos_Screen, &_w, &_h, false, true)) {
            return false;
        }

        // TODO/BUG: Possibly buggy on bigger screens, because the border becomes too big (because of the relative multiplier) maybe?
#ifdef NOTSA_STANDALONE_RUN
        // 0x73C335: fild(width/height) * 0.1f / 0.9f in extended precision; the test is "0.1 * w < x && x < 0.9 * w" (and the same for y), so NaN is rejected
        const x87d w = RsGlobal.maximumWidth, h = RsGlobal.maximumHeight;
        if (!((w * (x87d)0.1f < pedHeadPos_Screen.x) && (pedHeadPos_Screen.x < w * (x87d)0.9f) && (h * (x87d)0.1f < pedHeadPos_Screen.y) && (pedHeadPos_Screen.y < h * (x87d)0.9f))) {
            return false;
        }
#else
        if (   (SCREEN_WIDTH * 0.1f >= pedHeadPos_Screen.x || pedHeadPos_Screen.x >= SCREEN_WIDTH * 0.9f)
            || (SCREEN_HEIGHT * 0.1f >= pedHeadPos_Screen.y || pedHeadPos_Screen.y >= SCREEN_HEIGHT * 0.9f)
        ) {
            return false;
        }
#endif

        return true;
    };

#ifdef NOTSA_STANDALONE_RUN
    // 0x73C642 / 0x73C45A: the ray starts 2 m along TheCamera.m_mCameraMatrix's forward vector (exe 0xB6F9AC; NOT the placeable matrix) from the placeable matrix position
    VALIDATE_OFFSET(CCamera, m_mCameraMatrix, 0x974);
    const auto CheckIsLOSBlocked = [&, camFwd = TheCamera.m_mCameraMatrix.GetForward()](const CVector& target, CEntity* ignore) {
#else
    const auto CheckIsLOSBlocked = [&, camFwd = camMat.GetForward()](const CVector& target, CEntity* ignore) {
#endif
        CColPoint _cp; // Unused
        CEntity* hitEntity{};
        if (!CWorld::ProcessLineOfSight(
            camPos + camFwd * 2.f,
            target,
            _cp,
            hitEntity,
            true,
            true,
            true,
            true,
            true,
            true,
            false,
            false
        ) || hitEntity == ignore) { // TODO: Here we could set CWorld::pIgnoreEntity to `&ped`, instead of this check.
            return false;
        }
        return true;
    };

    for (auto& ped : GetPedPool()->GetAllValid()) {
        if (IsPosInRange(ped.GetPosition())) {
            continue;
        }

        const auto pedHeadPos = ped.GetBonePosition(BONE_HEAD);

        if (!IsPosInCamFrame(pedHeadPos)) {
            continue;
        }

        if (!CheckIsLOSBlocked(
            pedHeadPos + Normalized(camPos - pedHeadPos) * 1.5f, // Point from ped's head towards camera
            &ped
        )) {
            ped.bHasBeenPhotographed = true;
        }
    }

    for (auto& obj : GetObjectPool()->GetAllValid()) {
        const auto& objPos = obj.GetPosition();

#ifdef NOTSA_STANDALONE_RUN
        if (IsPosInRange(objPos) || !IsPosInCamFrame(objPos)) { // NOTSA-AUDIT: the exe skips OUT-of-range objects, like the peds
#else
#line 844
        if (!IsPosInRange(objPos) || !IsPosInCamFrame(objPos)) {
#endif
#line 845
            continue;
        }

        if (!CheckIsLOSBlocked(objPos, &obj)) {
            obj.objectFlags.bIsPhotographed = true;
        }
    }

    return true;
}

// 0x73C710
void CWeapon::SetUpPelletCol(int32 numPellets, CEntity* owner, CEntity* victim, CVector& point, CColPoint& colPoint, CMatrix& outMat) {
    constexpr int32 MAX_NUM_PELLETS = 15;

    assert(numPellets <= MAX_NUM_PELLETS);

    auto* const cm = &ms_PelletTestCol;
    if (!cm->GetData()) {
        cm->AllocateData(0, 0, MAX_NUM_PELLETS, 0, 0, false);
        cm->GetBoundingSphere().Set(1.f, {0.f, 0.f, 0.f});
        cm->m_nColSlot = 0;
    }
    auto* const cd = ms_PelletTestCol.GetData();

    // 0x73C7BB: the length is a plain sqrt of the (not yet normalised) direction, the direction is normalised later (only if the victim isn't a building)
    auto hitDir = (colPoint.m_vecPoint - point);
    const float hitDist = (float)std::sqrt(((x87d)hitDir.y * hitDir.y + (x87d)hitDir.x * hitDir.x) + (x87d)hitDir.z * hitDir.z);
    const float depth   = hitDist * CWorld::fWeaponSpreadRate * 1.3f;

    //> 0x73C806 - Create pellet lines
    cd->m_nNumLines = (uint8)numPellets;
    const auto lines = cd->GetLines();
    lines[0].Set(
        { 0.f, -depth, 0.f },
        { 0.f,  depth, 0.f }
    );
    for (int32 i = 1; i < numPellets; i++) {
        const auto angle  = CGeneral::GetRandomNumberInRange(-PI, PI);
        const auto spread = CGeneral::GetRandomNumberInRange(depth * 0.2f, depth); // 0x73C8A9: rand * (depth - depth * 0.2) + depth * 0.2

        const float oX = X87R(x87::cos(angle) * spread);
        const float oZ = X87R(x87::sin(angle) * spread);

        lines[i].Set(
            { oX, -depth * 2.f, oZ },
            { oX,  depth * 2.f, oZ }
        );
    }

    //> 0x73C923 -  Calculate bounding volumes
    cm->GetBoundingBox().Set(
        { -depth, -depth * 2.f, -depth },
        {  depth,  depth * 2.f,  depth }
    );
    cm->GetBoundingSphere().Set(
        depth * 2.5f,
        {0.f, 0.f, 0.f}
    );

    // 0x73CAC1..: right = normalise(a x b), forward = fwd, up = right x forward
    const auto SetMatrixRotation = [&](const CVector& fwd, CVector right) {
        right.Normalise();
        outMat.GetForward() = fwd;
        outMat.GetRight()   = right;
        outMat.GetUp()      = CrossProduct(right, fwd);
    };

    const auto isBuilding = victim->GetIsTypeBuilding();
    if (isBuilding) { // 0x73C98E
        const auto& n = colPoint.m_vecNormal;
        // The exe tests |normal.x| (not z) against 0.9: tmp = (1, 0, 0) if it is smaller, else (0, 1, 0); right = normal x tmp
        const CVector tmp = std::abs(n.x) < 0.9f
            ? CVector{ 1.f, 0.f, 0.f }
            : CVector{ 0.f, 1.f, 0.f };
        SetMatrixRotation(-n, CrossProduct(n, tmp));
    } else {
        hitDir.Normalise(); // 0x73CA19
        if (!(std::abs(hitDir.z) > 0.9f)) { // 0x73CA4C (jne on C0|C3: <= 0.9 or NaN)
            SetMatrixRotation(hitDir, CrossProduct(hitDir, { 0.f, 0.f, 1.f })); // right = hitDir x tmp
        } else if (!owner->GetIsTypePed()) { // 0x73CA59
            SetMatrixRotation(hitDir, CrossProduct(hitDir, { 1.f, 0.f, 0.f }));
        } else { // 0x73CA5B
            SetMatrixRotation(hitDir, CrossProduct(owner->GetForward(), hitDir)); // right = ownerFwd x hitDir
        }
    }

    // 0x73CAFF
    outMat.GetPosition() = colPoint.m_vecPoint;

    // 0x73CB28
    if (!isBuilding) {
        const auto& n   = colPoint.m_vecNormal;
        const auto& fwd = outMat.GetForward();
        const float dot = (float)(((x87d)n.z * fwd.z + (x87d)n.y * fwd.y) + (x87d)n.x * fwd.x); // z, y, x
        auto&       pos = outMat.GetPosition();
        const float nd  = -depth;
        pos.x = (float)(((x87d)nd * fwd.x) * dot + pos.x);
        pos.y = (float)((float)((x87d)nd * fwd.y) * dot + pos.y);
        pos.z = (float)((float)((float)((x87d)nd * fwd.z) * dot) + pos.z);
    }
}

// 0x73CBA0
void CWeapon::FireInstantHitFromCar2(CVector startPoint, CVector endPoint, CVehicle* vehicle, CEntity* owner) {
    CCrime::ReportCrime(CRIME_FIRE_WEAPON, FindPlayerPed(), FindPlayerPed());

    GetEventGlobalGroup()->Add(CEventGunShot{
        notsa::coalesce<CEntity*>(owner, vehicle),
        startPoint,
        endPoint,
        notsa::contains({WEAPON_PISTOL_SILENCED, WEAPON_TEARGAS}, GetType())
    });
    g_InterestingEvents.Add(CInterestingEvents::EType::INTERESTING_EVENT_22, owner);

    CPointLights::AddLight(PLTYPE_POINTLIGHT, startPoint, {}, 3.0f, 0.25f, 0.22f, 0.0f, 0, false, nullptr);
    CWorld::bIncludeBikers = true;
    CWorld::pIgnoreEntity = vehicle;
    CBirds::HandleGunShot(&startPoint, &endPoint);
    CShadows::GunShotSetsOilOnFire(startPoint, endPoint);

    CEntity* victim{};
    CColPoint cpImpact{};
    CWorld::ProcessLineOfSight(startPoint, endPoint, cpImpact, victim, true, true, true, true, true, false, false, true);
    CWorld::ResetLineTestOptions();
    DoBulletImpact(owner, victim, startPoint, endPoint, cpImpact, 0);
}

// 0x73CDC0
void CWeapon::DoDoomAiming(CEntity* owner, CVector* start, CVector* end) {
    int16 inRangeCount{};
    std::array<CEntity*, 16> objInRange{};
    // The exe sums the squares z, y, x, and asks for at most 15 entities (not 16)
    const auto rangeZYX = [](x87d x, x87d y, x87d z) { return (float)std::sqrt((z * z + y * y) + x * x); };
    CWorld::FindObjectsInRange(*start, rangeZYX((x87d)end->x - start->x, (x87d)end->y - start->y, (x87d)end->z - start->z), true, &inRangeCount, 15, objInRange.data(), false, true, true, false, false);

    CEntity* closestEntity{};
    float    closestDist{ 10'000 };
    for (auto entity : std::span{ objInRange.begin(), (size_t)inRangeCount }) {
        if (entity == owner || !owner->AsPed()->CanSeeEntity(entity, PI / 8.f)) { // Only entities the shooter can see are candidates (exe: je on a false result); todo: add check owner->GetIsTypePed() NOTSA
            continue;
        }

        switch (entity->GetStatus()) {
        case STATUS_TRAIN_MOVING:
        case STATUS_TRAIN_NOT_MOVING:
        case STATUS_WRECKED:
            continue;
        }

        const auto dir = entity->GetPosition() - owner->GetPosition();
        if (const auto dist2D = dir.Magnitude2D(); std::abs(dir.z) * 1.5f < dist2D) {
            const auto dist3D = (float)std::sqrt((x87d)dir.z * dir.z + (x87d)dist2D * dist2D); // exe: sqrt(dz^2 + dist2D^2), not hypot
            if (dist3D < closestDist) {
                closestEntity = entity;
                closestDist = dist3D;
            }
        }
    }

    if (closestDist < 9000.f) {
        // assert(closestEntity); // We should have one, because by default `closestDist` is FLT_MAX (originally 10 000)

        {
            CEntity*  _hitEntity{}; // Unused
            CColPoint _cp;          // Unused
            if (CWorld::ProcessLineOfSight(*start, closestEntity->GetPosition(), _cp, _hitEntity, true, false, false, false, false, false, false, true)) {
                return;
            }
        }

        float targetZ = closestEntity->GetPosition().z + 0.3f;
        if (closestEntity->GetIsTypePed() && closestEntity->AsPed()->bIsDucking) {
            targetZ -= 0.8f; // Effectively only -0.5 relative to the original Z
        }
        const auto t = (*start - *end).Magnitude2D() / (*start - closestEntity->GetPosition()).Magnitude2D();
        end->z = start->z + (targetZ - start->z) * t; // Re-ordered a little
    }
}

// 0x73D1E0
void CWeapon::DoTankDoomAiming(CEntity* vehicle, CEntity* owner, CVector* startPoint, CVector* endPoint) {
    const CVector dir  = *endPoint - *startPoint;
    const CVector start2D{ startPoint->x, startPoint->y, 0.f };
    const CVector end2D{ endPoint->x, endPoint->y, 0.f };

    // The exe sums the squares z, y, x (CVector::Magnitude sums x, y, z)
    const auto dirLen = (float)std::sqrt(((x87d)dir.z * dir.z + (x87d)dir.y * dir.y) + (x87d)dir.x * dir.x);

    int16                    numInRange{};
    std::array<CEntity*, 16> inRange{};
    CWorld::FindObjectsInRange(*startPoint, dirLen, true, &numInRange, 15, inRange.data(), false, true, false, false, false);

    float       closestDist = 10'000.f;
    int16       closestIdx{};
    const float slope = (endPoint->z - startPoint->z) / dirLen;
    for (int16 i = 0; i < numInRange; i++) {
        const auto entity = inRange[i];
        if (vehicle == entity || owner == entity) {
            continue;
        }
        if (entity->GetStatus() == STATUS_TRAIN_MOVING || entity->GetStatus() == STATUS_TRAIN_NOT_MOVING) {
            continue;
        }
        // NOTSA: Original checks bit 29 of `CPhysical::m_nPhysicalFlags` (`bRenderScorched`)
        if (entity->GetIsTypeVehicle() && entity->AsPhysical()->physicalFlags.bRenderScorched) {
            continue;
        }

        const auto vehPos    = vehicle->GetPosition();
        const auto entPos    = entity->GetPosition();
        const auto dist2D    = std::sqrt((vehPos.x - entPos.x) * (vehPos.x - entPos.x) + (vehPos.y - entPos.y) * (vehPos.y - entPos.y));
        const auto heightEst = dist2D * slope;
        const auto zDiff     = vehPos.z - (heightEst + entPos.z);
        const auto absZDiff  = zDiff >= 0.f ? zDiff : -zDiff;
        if (!(absZDiff * 3.f < dist2D)) {
            continue;
        }

        const CVector entPos2D{ entPos.x, entPos.y, 0.f };
        const auto    boundRadius = CModelInfo::GetModelInfo(entity->m_nModelIndex)->GetColModel()->GetBoundRadius();
        if (CCollision::DistToLine(start2D, end2D, entPos2D) < boundRadius * 3.f) {
            const auto dist3D = std::sqrt(dist2D * dist2D + absZDiff * absZDiff);
            if (dist3D < closestDist) {
                closestIdx  = i;
                closestDist = dist3D;
            }
        }
    }

    if (numInRange > 0 && closestDist < 9000.f) {
        const auto target = inRange[closestIdx]->GetPosition();
        const auto dirLen2D = std::sqrt((endPoint->y - startPoint->y) * (endPoint->y - startPoint->y) + (endPoint->x - startPoint->x) * (endPoint->x - startPoint->x));
        const auto tgtLen2D = std::sqrt((target.x - startPoint->x) * (target.x - startPoint->x) + (target.y - startPoint->y) * (target.y - startPoint->y));
        endPoint->z = (dirLen2D / tgtLen2D) * ((target.z + 0.3f) - startPoint->z) + startPoint->z;
    }
}

// 0x73D720
void CWeapon::DoDriveByAutoAiming(CEntity* owner, CVehicle* vehicle, CVector* startPoint, CVector* endPoint, bool canAimVehicles) {
    if (!owner) {
        return;
    }

    // The exe sums the squares z, y, x (CVector::Magnitude sums x, y, z)
    const auto LengthZYX = [](x87d x, x87d y, x87d z) { return (float)std::sqrt((z * z + y * y) + x * x); };
    const auto DistZYX   = [&](const CVector& a, const CVector& b) {
        return LengthZYX((x87d)a.x - b.x, (x87d)a.y - b.y, (x87d)a.z - b.z);
    };

    const auto radius = DistZYX(*endPoint, *startPoint);

    int16                    numPeds{}, numVehicles{};
    std::array<CEntity*, 32> inRange{};
    CWorld::FindObjectsInRange(*startPoint, radius, true, &numPeds, 16, inRange.data(), false, false, true, false, false);
    if (canAimVehicles) {
        CWorld::FindObjectsInRange(*startPoint, radius, true, &numVehicles, 16, inRange.data() + numPeds, false, true, false, false, false);
    }
    const auto numInRange = (int16)(numPeds + numVehicles);

    float closestScore = 10'000.f;
    int16 closestIdx{};
    for (int16 i = 0; i < numInRange; i++) {
        const auto entity = inRange[i];
        if (entity == owner) {
            continue;
        }
        if (entity->GetIsTypePed()) {
            const auto ped = entity->AsPed();
            if (ped->m_nPedState == PEDSTATE_DIE || ped->m_nPedState == PEDSTATE_DEAD || ped->m_pAttachedTo == vehicle) {
                continue;
            }
        }

        const auto entPos = entity->GetPosition();
        float      score  = CCollision::DistToLine(*startPoint, *endPoint, entPos);
        if (vehicle->m_nVehicleSubType == VEHICLE_TYPE_PLANE || vehicle->m_nVehicleSubType == VEHICLE_TYPE_HELI) {
            const auto distToVeh = DistZYX(entPos, vehicle->GetPosition());
            score /= (distToVeh < 5.f ? 5.f : distToVeh);
        } else {
            score += DistZYX(entPos, owner->GetPosition()) * 0.15f;
        }

        const auto dir = *endPoint - *startPoint;
        if ((dir.z * (entPos.z - startPoint->z) + dir.y * (entPos.y - startPoint->y)) + dir.x * (entPos.x - startPoint->x) > 0.f) { // NOTE: Sum order as in the original
            if (score < closestScore) {
                closestScore = score;
                closestIdx   = i;
            }
        }
    }

    const auto autoAimAngle = vehicle->GetPlaneGunsAutoAimAngle();
    const auto maxScore     = autoAimAngle > 0.5f
        ? x87::tan(autoAimAngle * 0.017453292f)
        : 2.5f;
    if (closestScore < maxScore) {
        const auto target = inRange[closestIdx]->GetPosition();
        const auto scale  = DistZYX(*startPoint, *endPoint) / DistZYX(*startPoint, target);
        *endPoint = (target - *startPoint) * scale + *startPoint;
    }
}

// 0x73DB40
void CWeapon::Update(CPed* owner) {
#ifdef NOTSA_STATEHASH
    // BOOTLOG121 (log only, pure reads): m11 ped slot 38, every Update with the weapon fields before / after
    struct Wp121 {
        CWeapon* w; CPed* o; int state; unsigned clip, total, next; bool on;
        ~Wp121() {
            if (!on) return;
            const int st = (int)w->m_State; const unsigned c = (unsigned)w->m_AmmoInClip, t = (unsigned)w->m_TotalAmmo, n = (unsigned)w->m_TimeForNextShotMs;
            notsa::rr::BootLog121Row(notsa::rr::BL121_GUNCTL, "wp.upd", o, "type,stateIn,state,clipIn,clip,totalIn,total,nextIn,next,chg,prevMs",
                { (int)w->m_Type, state, st, clip, c, total, t, next, n, (state != st || clip != c || total != t || next != n) ? 1 : 0, (unsigned)CTimer::GetPreviousTimeInMS() });
        }
    } wp121{ this, owner, (int)m_State, (unsigned)m_AmmoInClip, (unsigned)m_TotalAmmo, (unsigned)m_TimeForNextShotMs,
        notsa::rr::BootLog121PedSlot(owner, 38) && notsa::rr::BootLog121On(notsa::rr::BL121_GUNCTL) };
#endif
    const auto wi = &GetWeaponInfo(owner);
    const auto ao = &wi->GetAimingOffset();

    const auto ProcessReloadAudioIf = [&](auto Pred) {
        const auto ProcessOne = [&](uint32 delay, eAudioEvents ae) {
            if (Pred(delay, ae)) {
                owner->GetWeaponAE().AddAudioEvent(ae);
            }
        };
        ProcessOne(owner->bIsDucking ? ao->CrouchRLoadA : ao->RLoadA, AE_WEAPON_RELOAD_A);
        ProcessOne(owner->bIsDucking ? ao->CrouchRLoadB : ao->RLoadB, AE_WEAPON_RELOAD_B);
    };

    switch (m_State) {
    case WEAPONSTATE_FIRING: {
        if (owner && notsa::contains({ WEAPON_SPAS12_SHOTGUN, WEAPON_SHOTGUN }, m_Type)) { // 0x73DBA5    
            ProcessReloadAudioIf([&](uint32 rload, eAudioEvents ae) {
                if (!rload) {
                    return false;
                }
                const auto nextShotEnd = m_TimeForNextShotMs + rload;
                return CTimer::GetPreviousTimeInMS() < nextShotEnd && CTimer::GetTimeInMS() >= nextShotEnd;
            });
        }
        if (CTimer::GetTimeInMS() > m_TimeForNextShotMs) {
            m_State = wi->m_nWeaponFire == eWeaponFire::WEAPON_FIRE_MELEE || m_TotalAmmo != 0
                ? eWeaponState::WEAPONSTATE_READY
                : eWeaponState::WEAPONSTATE_OUT_OF_AMMO;
        }
        break;
    }
    case WEAPONSTATE_RELOADING: {
        if (owner && m_Type < WEAPON_LAST_WEAPON) {
            const auto DoPlayAnimlessReloadAudio = [&] {
                ProcessReloadAudioIf([
                    &,
                    shootDelta = m_TimeForNextShotMs - wi->GetWeaponReloadTime()
                ](uint32 rload, eAudioEvents ae) {
                    if (!rload) { // 0x73DE2C / 0x73DE6F: `test ax, ax / jbe skip` (the animation path 0x73DD0F has no such check)
                        return false;
                    }
                    const auto audioTimeMs = rload + shootDelta;
                    return CTimer::GetPreviousTimeInMS() < audioTimeMs && CTimer::GetTimeInMS() >= audioTimeMs;
                });
            };
            if (wi->flags.bReload && (!owner->IsPlayer() || !FindPlayerInfo().m_bFastReload)) { // 0x73DCCE
                auto animRLoad = RpAnimBlendClumpGetAssociation(
                    owner->GetRpClump(),
                    ANIM_ID_RELOAD //(wi->m_Flags & 0x1000) != 0 ? ANIM_ID_RELOAD : ANIM_ID_WALK // Always going to be `ANIM_ID_RELOAD`
                );
                if (!animRLoad) {
                    animRLoad = RpAnimBlendClumpGetAssociation(owner->GetRpClump(), wi->GetCrouchReloadAnimationID());
                }
                if (animRLoad) { // 0x73DD30
                    ProcessReloadAudioIf([&](uint32 rloadMs, eAudioEvents ae) {
                        // 0x73DD25-0x73DD4F: `fild` * 0.001f and `cur - step` stay in extended precision (x87), nothing is rounded to float before the compares
                        const x87d rloadS = (x87d)rloadMs * (x87d)ExeRecip(1000.f);
                        return rloadS <= (x87d)animRLoad->m_CurrentTime && (x87d)animRLoad->m_CurrentTime - (x87d)animRLoad->m_TimeStep < rloadS;
                    });
                    if (CTimer::GetTimeInMS() > m_TimeForNextShotMs) {
                        if ((x87d)animRLoad->m_CurrentTime / (x87d)animRLoad->m_BlendHier->m_fTotalTime < (x87d)0.9f) { // 0x73DDCB: `fdivr` result is compared unrounded
                            m_TimeForNextShotMs = CTimer::GetTimeInMS();
                        }
                    }
                } else if (owner->GetIntelligence()->GetTaskUseGun()) { // 0x73DDF9
                    if (CTimer::GetTimeInMS() > m_TimeForNextShotMs) {
                        m_TimeForNextShotMs = CTimer::GetTimeInMS();
                    }
                } else { // 0x73DE16
                    DoPlayAnimlessReloadAudio();
                }
            } else {
                DoPlayAnimlessReloadAudio();
            }
        }
        //> 0x73DEA4
        if (CTimer::GetTimeInMS() > m_TimeForNextShotMs) {
            Reload(owner);
            m_State = WEAPONSTATE_READY;
        }
        StopWeaponEffect();
        break;
    }
    case WEAPONSTATE_MELEE_MADECONTACT: {
        m_State = WEAPONSTATE_READY;
        StopWeaponEffect();
        break;
    }
    default: {
        StopWeaponEffect();
        break;
    }
    }
}

// 0x73A360
void CWeapon::UpdateWeapons() {
    ZoneScoped;

    CShotInfo::Update();
    CExplosion::Update();
    CProjectileInfo::Update();
    CBulletInfo::Update();
}

// 0x73DEF0
bool CWeapon::CanBeUsedFor2Player() {
    return CanBeUsedFor2Player(m_Type);
}

// 0x73E240
CEntity* CWeapon::FindNearestTargetEntityWithScreenCoors(float screenX, float screenY, float range, CVector point, float* outScrX, float* outScrY) {
    float closestScrDist = SCREEN_WIDTH * ExeRecip(15.f); // 0x863E0C
    screenX              = (screenX + 1.f) * SCREEN_WIDTH * 0.5f;
    screenY              = (screenY + 1.f) * SCREEN_HEIGHT * 0.5f;

    CEntity* closest{};
    const auto ProcessEntity = [&](CEntity* e) {
        const auto epos = e->GetPosition();

        CVector scrPos{};
        CVector scrSz{};
        if (!CSprite::CalcScreenCoors(epos, &scrPos, &scrSz.x, &scrSz.y, true, true)) {
            return;
        }
        // x87 (0x73E330-0x73E3AD): the differences and sums are kept in extended precision, summed (y, x) / (z, y, x); only the stored closest distance is a float
        const x87d dx = (x87d)scrPos.x - screenX;
        const x87d dy = (x87d)scrPos.y - screenY;
        const x87d scrDist = std::sqrt(dy * dy + dx * dx);
        if (!(scrDist < closestScrDist)) {
            return;
        }
        const x87d ex = (x87d)epos.x - point.x;
        const x87d ey = (x87d)epos.y - point.y;
        const x87d ez = (x87d)epos.z - point.z;
        if (!((ez * ez + ey * ey) + ex * ex < (x87d)range * range)) {
            return;
        }
        closestScrDist = (float)scrDist;
        closest        = e;

        // BUG: Original only checks `outScrX` for null, but writes both
        if (outScrX && (outScrY || !notsa::IsFixBugs())) {
            *outScrX = scrPos.x / (SCREEN_WIDTH * 0.5f) - 1.f;
            *outScrY = scrPos.y / (SCREEN_HEIGHT * 0.5f) - 1.f;
        }
    };

    // NOTSA: Original iterates the pools from the last slot to the first (matters on ties)
    const auto pedPool = GetPedPool();
    for (auto i = (int32)pedPool->GetSize(); i-- > 0;) {
        const auto ped = pedPool->GetAt(i);
        if (!ped) {
            continue;
        }
        if (ped->IsStateDead() || ped->bInVehicle) {
            continue;
        }
        if (!CDarkel::ThisPedShouldBeKilledForFrenzy(*ped)) {
            continue;
        }
        ProcessEntity(ped);
    }

    const auto vehPool = GetVehiclePool();
    for (auto i = (int32)vehPool->GetSize(); i-- > 0;) {
        const auto veh = vehPool->GetAt(i);
        if (!veh) {
            continue;
        }
        if (veh == FindPlayerVehicle()) {
            continue;
        }
        if (!CDarkel::ThisVehicleShouldBeKilledForFrenzy(*veh)) {
            continue;
        }
        ProcessEntity(veh);
    }

    return closest;
}

// notsa
auto CWeapon::GetProjectileType() {
    switch (GetType()) {
    case eWeaponType::WEAPON_RLAUNCHER:
        return eWeaponType::WEAPON_ROCKET;
    case eWeaponType::WEAPON_RLAUNCHER_HS:
        return eWeaponType::WEAPON_ROCKET_HS;
    case WEAPON_GRENADE:
    case WEAPON_TEARGAS:
    case WEAPON_MOLOTOV:
    case WEAPON_REMOTE_SATCHEL_CHARGE:
        return GetType();
    default:
        NOTSA_UNREACHABLE_RET(eWeaponType::WEAPON_ROCKET);
    }
}

// 0x73E560
float CWeapon::EvaluateTargetForHeatSeekingMissile(CEntity* potentialTarget, const CVector& origin, const CVector& aimingDir, float tolerance, bool arePlanesPriority, CEntity* preferredExistingTarget) {
    // 0x73E560: the distance is summed z, y, x in extended precision and spilled to a float; the result is returned unrounded
    const auto targetPos = potentialTarget->GetPosition();
    const x87d dx = (x87d)targetPos.x - origin.x, dy = (x87d)targetPos.y - origin.y, dz = (x87d)targetPos.z - origin.z;
    const float  potentialTargetDist = (float)std::sqrt((dz * dz + dy * dy) + dx * dx);

    const auto potentialTargetDistToLine = CCollision::DistToLine(origin, origin + aimingDir * 250.f, targetPos);
    auto ret = std::sqrt((x87d)potentialTargetDist) * ExeRecip(10.f) + (x87d)potentialTargetDistToLine / potentialTargetDist;

    if (!((x87d)potentialTargetDistToLine * tolerance < potentialTargetDist)) { // FCOMP + JP: also taken for a NaN
        return -1.f;
    }

    if (arePlanesPriority) {
        if (potentialTarget->GetIsTypeVehicle() && notsa::contains({ VEHICLE_TYPE_PLANE, VEHICLE_TYPE_HELI }, potentialTarget->AsVehicle()->m_nVehicleSubType)) {
            ret *= 0.25f;
        }
    }

    if (preferredExistingTarget && preferredExistingTarget == potentialTarget) {
        ret *= 0.25f;
    }

    return (float)ret;
}

// 0x73E690
void CWeapon::DoWeaponEffect(CVector origin, CVector dir) {
    const char* fxName{};
    switch (m_Type) {
    case eWeaponType::WEAPON_FLAMETHROWER: fxName = "flamethrower"; break;
    case eWeaponType::WEAPON_EXTINGUISHER: fxName = "extinguisher"; break;
    case eWeaponType::WEAPON_SPRAYCAN:     fxName = "spraycan";     break;
    default:                               StopWeaponEffect();      return;
    }

    const auto mat = RwMatrixCreate();
    g_fx.CreateMatFromVec(mat, &origin, &dir);

    if (m_FxSystem) {
        m_FxSystem->SetMatrix(mat);
    } else {
        m_FxSystem = g_fxMan.CreateFxSystem(fxName, CVector{}, mat, false);

        if (!m_FxSystem) {
            RwMatrixDestroy(mat);
            return;
        }

        m_FxSystem->CopyParentMatrix();
        m_FxSystem->Play();
        m_FxSystem->SetMustCreatePrts(true);
    }
    m_FxSystem->SetConstTime(1, 1.0f);

    RwMatrixDestroy(mat);
}

// 0x73E800
bool CWeapon::FireAreaEffect(CEntity* firingEntity, const CVector& origin, CEntity* targetEntity, CVector* target) {
    const auto wi = &GetWeaponInfo(); // TODO/NOTE: Why not `GetWeaponInfo(firingEntity)`?
    const auto [shotDir, shotPt] = [&]() -> std::pair<CVector, CVector> {
        if (!targetEntity && !target) {
            if (firingEntity == FindPlayerPed() && TheCamera.m_aCams[0].Using3rdPersonMouseCam()) {
                CVector camPos, camTargetPos;
                TheCamera.Find3rdPersonCamTargetVector(wi->m_fWeaponRange, origin, camPos, camTargetPos);
                return {
                    ExeDivide(camTargetPos - camPos, wi->m_fWeaponRange), // Scale to a unit vector; 0x73E921: call 0x4119D0
                    camTargetPos
                }; 
            } else {
                // NOTE: Moved here from `0x73E83F` (the entity / point arms of the original heading calculation are dead: we are in the `!targetEntity && !target` case)
                // NOTE: The original goes through DEGREES: the heading is stored as a float in degrees (x 57.2957763671875), and converted back with the
                //       float constant 0x872C60 (0.017453216, NOT pi / 180)
                const auto headingDeg = (float)((x87d)firingEntity->GetHeadingExt() * 57.2957763671875f);
                const auto heading    = (x87d)headingDeg * 0.017453216f;
                CVector dir{
                    (float)(-x87::sin(heading)),
                    (float)(x87::cos(heading)),
                    0.f
                };
                if (firingEntity->GetIsTypePed()) {
                    if (const auto pd = firingEntity->AsPed()->GetPlayerData()) {
                        dir.z = -x87::tan(pd->m_fLookPitch);
                        dir.Normalise(); // 0x73E9D8
                    }
                }
                return { dir, origin + dir };
            }
        } else {
            const auto ptTarget = target
                ? *target
                : targetEntity->GetIsTypePed()
                    ? targetEntity->AsPed()->GetBonePosition(BONE_SPINE1)
                    : targetEntity->GetPosition();
            return { (ptTarget - origin).Normalized(), ptTarget };
        }
    }();
    CShotInfo::AddShot(firingEntity, m_Type, origin, shotPt);
    DoWeaponEffect(origin, shotDir);
    if (m_Type == WEAPON_FLAMETHROWER && (rand() & 3) == 2) { // 0x73EB5C: CRT rand() & 3 == 2 (1 in 4, not RandomBool(33%))
        // One scalar random for all 3 components (0x73EB6B: rand() * (1 / 32767) * 2.5 + 3.5), not a random vector
        const auto fireDist = (float)((x87d)rand() * (x87d)RAND_MAX_FLOAT_RECIPROCAL * 2.5f + 3.5f);
        if (CCreepingFire::TryToStartFireAtCoors(
            shotDir * fireDist + origin + CVector{0.f, 0.f, 0.5f},
            0,
            true,
            false,
            2.3f)
        ) {
            CStats::IncrementStat(STAT_FIRES_STARTED);
        }
    }
    CCrime::ReportCrime(CRIME_FIRE_WEAPON, nullptr, firingEntity->AsPed());
    return true;
}

// 0x73EC40
bool CWeapon::FireInstantHitFromCar(CVehicle* vehicle, bool leftSide, bool rightSide) {
    const auto wi = CWeaponInfo::GetWeaponInfo(m_Type, eWeaponSkill::STD);
    const auto mi = CModelInfo::GetModelInfo(vehicle->m_nModelIndex)->AsVehicleModelInfoPtr();
    const auto driver = vehicle->m_pDriver;

    // BUG: Original doesn't check if there's a driver (except for bikes)
    const auto TransformByDriverHand = [&](CVector& pos) {
        const auto hier = GetAnimHierarchyFromSkinClump(driver->GetRpClump());
        const auto idx  = RpHAnimIDGetIndex(hier, driver->m_apBones[PED_NODE_RIGHT_HAND]->BoneTag);
        RwV3dTransformPoints(&pos, &pos, 1, &RpHAnimHierarchyGetMatrixArray(hier)[idx]);
    };
    const auto ComputeEndFromStart = [&](const CVector& start) -> CVector {
        const auto  range = wi->m_fWeaponRange;
        const auto& mat   = vehicle->GetMatrix();
        if (leftSide) {
            const auto& right = mat.GetRight();
            return { start.x - range * right.x, start.y - range * right.y, start.z - range * right.z };
        }
        const auto& dir = rightSide ? mat.GetRight() : mat.GetForward();
        return { range * dir.x + start.x, range * dir.y + start.y, range * dir.z + start.z };
    };

    CVector start{}, end{};
    if (vehicle->m_nVehicleType != VEHICLE_TYPE_BIKE) {
        if (rightSide) {
            start.x = wi->m_vecFireOffset.x * 1.8f;
            start.y = wi->m_vecFireOffset.y * 1.8f;
            start.z = wi->m_vecFireOffset.z * 1.8f - 0.1f;
        } else {
            start = wi->m_vecFireOffset;
        }
        TransformByDriverHand(start);
        start += CTimer::ms_fTimeStep * vehicle->m_vecMoveSpeed;
        end = ComputeEndFromStart(start);
    } else if (driver) {
        start = wi->m_vecFireOffset;
        TransformByDriverHand(start);
        start += CTimer::ms_fTimeStep * vehicle->m_vecMoveSpeed;
        end = ComputeEndFromStart(start);
    } else {
        // Driver-less bike
        const auto& mat  = vehicle->GetMatrix();
        const auto& seat = mi->GetFrontSeatPosn();
        CVector     localStart{}, localEnd{};
        if (leftSide) {
            const auto r  = rand();
            const auto cm = vehicle->GetColModel();
            localStart = CVector{
                -cm->GetBoundingBox().m_vecMax.x - 0.25f,
                (seat.y - 0.05f) + (float)(r & 0xFF) * 0.001f,
                seat.z + 0.63f
            };
            localEnd = CVector{ -wi->m_fWeaponRange, seat.y, seat.z + 0.6f };
        } else if (rightSide) {
            const auto r  = rand();
            const auto cm = vehicle->GetColModel();
            localStart = CVector{
                cm->GetBoundingBox().m_vecMax.x + 0.25f,
                (seat.y - 0.18f) + (float)(r & 0xFF) * 0.001f,
                seat.z + 0.52f
            };
            localEnd = CVector{ wi->m_fWeaponRange, seat.y, seat.z + 0.5f };
        } else {
            const auto cm = vehicle->GetColModel();
            const auto r  = rand();
            localStart = CVector{
                (float)(r & 0xFF) * 0.001f - 0.4f,
                (cm->GetBoundingBox().m_vecMax.y + seat.y) + 0.2f,
                seat.z + 0.55f
            };
            localEnd = CVector{ 0.f, wi->m_fWeaponRange, seat.z + 0.5f };
        }
        start = mat.TransformPoint(localStart);
        start += CTimer::ms_fTimeStep * vehicle->m_vecMoveSpeed;
        end   = mat.TransformPoint(localEnd);
    }

    // Add some inaccuracy
    const auto r1 = rand();
    const auto r2 = rand();
    const auto noiseX = (float)(r2 & 0xFF) * 0.01f - 1.28f;
    const auto noiseY = (float)(r1 & 0xFF) * 0.01f - 1.28f;
    const auto r3 = rand();
    end.x += noiseX;
    end.y += noiseY;
    end.z += (float)(r3 & 0xFF) * 0.01f - 1.28f;

    DoDriveByAutoAiming(FindPlayerPed(), vehicle, &start, &end, false);
    FireInstantHitFromCar2(start, end, vehicle, vehicle->m_pDriver);
    return true;
}

// 0x73F480
bool CWeapon::CheckForShootingVehicleOccupant(CEntity** pCarEntity, CColPoint* colPoint, eWeaponType weaponType, const CVector& origin, const CVector& target) {
    const auto veh = (*pCarEntity)->AsVehicle();
    if (!veh->GetIsTypeVehicle()) {
        return false; // NOTSA: Original returns garbage here
    }

    // 0x73F4C3 / 0x73F8E9: both copies CALL CColPoint::operator= 0x40FC80 (partial: field_C / field_1C / the 2 bytes at 0x26 are neither saved nor restored)
    CColPoint savedColPoint{};
    savedColPoint.AssignLikeExe(*colPoint);
    float     depth       = 1.f;
    bool      hitOccupant = false;
    CColLine  line{ origin, target };

    // Test if line goes through the occupants' heads
    const auto CheckOccupant = [&](CPed* ped) {
        if (!ped || !ped->bCanBeShotInVehicle) {
            return;
        }
        CVector headPos{};
        const auto hier = GetAnimHierarchyFromSkinClump(ped->GetRpClump());
        const auto idx  = RpHAnimIDGetIndex(hier, ped->m_apBones[PED_NODE_HEAD]->BoneTag);
        RwV3dTransformPoints(&headPos, &headPos, 1, &RpHAnimHierarchyGetMatrixArray(hier)[idx]);
        headPos.z += 0.1f;

        CColSphere sphere{};
        sphere.Set(0.2f, headPos, SURFACE_DEFAULT, 9, tColLighting{ 0xFF });
        if (CCollision::ProcessLineSphere(line, sphere, *colPoint, depth)) {
            *pCarEntity = ped;
            hitOccupant = true;
        }
    };
    CheckOccupant(veh->m_pDriver);
    for (const auto passenger : veh->m_apPassengers) {
        CheckOccupant(passenger);
    }

    // Test if the shot went through the windscreen (shot from the front, of an automobile)
    if (veh->m_nVehicleType == VEHICLE_TYPE_AUTOMOBILE) {
        const auto& mat = veh->GetMatrix();
        const auto  dir = target - origin;
        const auto& fwd = mat.GetForward();
        if (dir.x * fwd.x + (dir.y * fwd.y + dir.z * fwd.z) < 0.f) { // NOTE: Sum order as in the original
            const auto& up = mat.GetUp();
            if (dir.x * up.x + (dir.y * up.y + dir.z * up.z) <= 0.f || veh->vehicleFlags.bIsBig) {
                const auto cm = veh->GetColModel();
                const auto cd = cm->m_pColData;
                if (cd && cd->m_nNumTriangles > 0) { // NOTSA: Original doesn't check `cd` for null
                    const CMatrix invMat = Invert(mat);
                    line.m_vecStart = invMat.TransformPoint(line.m_vecStart);
                    line.m_vecEnd   = invMat.TransformPoint(line.m_vecEnd);
                    CCollision::CalculateTrianglePlanes(cm);
                    for (int16 i = 0; i < (int16)cd->m_nNumTriangles; i++) {
                        const auto& tri = cd->m_pTriangles[i];
                        if (!g_surfaceInfos.IsGlass(tri.GetSurfaceType())) {
                            continue;
                        }
                        if (!CCollision::TestLineTriangle(line, cd->m_pVertices, tri, cd->m_pTrianglePlanes[i])) {
                            continue;
                        }
                        const auto automobile = veh->AsAutomobile();
                        auto&      dmgMgr     = automobile->m_damageManager;
                        if (dmgMgr.ProgressPanelDamage(WINDSCREEN_PANEL)) {
                            if (dmgMgr.GetPanelStatus(WINDSCREEN_PANEL) == DAMSTATE_DAMAGED) {
                                dmgMgr.ProgressPanelDamage(WINDSCREEN_PANEL);
                            }
                            automobile->SetPanelDamage(WINDSCREEN_PANEL, true);
                        }
                        break;
                    }
                }
            }
        }
    }

    if (!hitOccupant) {
        *pCarEntity = veh;
        colPoint->AssignLikeExe(savedColPoint);
    }
    return hitOccupant; // NOTSA: Original returns garbage
}

// 0x73F910
CEntity* CWeapon::PickTargetForHeatSeekingMissile(CVector origin, CVector direction, float distanceMultiplier, CEntity* ignoreEntity, bool arePlanesPriority, CEntity* preferredExistingTarget) {
    float minRating  = std::bit_cast<float>(0x47C34FF3u); // exe 0x73F910 ([esp+8] = 99999.9f), not FLT_MAX
    CEntity* minRated{};
    const auto point = origin + direction * 5.f;
    for (auto& veh : NOTSA_EXE_OR(GetVehiclePool()->GetAllValidReverse(), GetVehiclePool()->GetAllValid())) {
        if (&veh == ignoreEntity) {
            continue;
        }
        if (!veh.vehicleFlags.bVehicleCanBeTargettedByHS) {
            continue;
        }
        if (veh.m_fHealth <= 0.f) {
            continue;
        }
        const auto rating = EvaluateTargetForHeatSeekingMissile(&veh, point, direction, distanceMultiplier, arePlanesPriority, preferredExistingTarget);
        if (rating >= 0.f && rating < minRating) { // exe 0x73F9D3: strict less (a tie keeps the first / later-in-pool-order-visited one)
            minRating = rating;
            minRated  = &veh;
        }
    }
    return minRated;
}

// 0x73FA20
bool CWeapon::FireFromCar(CVehicle* vehicle, bool leftSide, bool rightSide) {
    if ((m_State != WEAPONSTATE_READY && m_State != WEAPONSTATE_FIRING) || // exe: FIRING may shoot again
         m_AmmoInClip <= 0) {
        return false;
    }
    if (!CWeapon::FireInstantHitFromCar(vehicle, leftSide, rightSide)) {
        return notsa::IsFixBugs() ? false : true;
    }
    if (const auto d = vehicle->m_pDriver) {
        d->GetWeaponAE().AddAudioEvent(AE_WEAPON_FIRE);
    }
    if (!CCheat::IsActive(CHEAT_INFINITE_AMMO)) {
        if (m_AmmoInClip) { // NOTE: I'm pretty sure this is redundant
            m_AmmoInClip--;
        }
        if (  m_TotalAmmo < 25'000 && m_TotalAmmo > 0
            && (vehicle->GetStatus() != STATUS_PLAYER || CStats::GetPercentageProgress() < 100.f)
        ) {
            m_TotalAmmo--;
        }
    }
    m_State = WEAPONSTATE_FIRING;
    if (m_AmmoInClip) {
        m_TimeForNextShotMs = CTimer::GetTimeInMS() + 1000; // NOTE: Shoot delay can be adjusted here
    } else if (m_TotalAmmo) {
        m_State = WEAPONSTATE_RELOADING;
        m_TimeForNextShotMs = CTimer::GetTimeInMS() + GetWeaponInfo().GetWeaponReloadTime();
    }
    return true;
}

//! NOTSA: Original used the CRT `rand()` scaled by `1 / 32767` (0x858C7C), the intermediate results stay in an x87 register
static double FireInstantHit_Rand01() {
    return (x87d)rand() * (x87d)RAND_MAX_FLOAT_RECIPROCAL;
}

//! NOTSA: `CGeneral::GetRandomNumberInRange<float>` (0x41BD90), but without the assertion
static float FireInstantHit_RandomInRange(float lo, float hi) {
#ifdef NOTSA_STATEHASH // BOOTLOG157 (log only): the same single draw, split so the raw value / ordinal can be read
    const auto o157 = notsa::rr::RandCountNow();
    const int  raw157 = rand();
    const float res157 = (float)((x87d)lo + X87R(((x87d)hi - (x87d)lo) * ((x87d)raw157 * (x87d)RAND_MAX_FLOAT_RECIPROCAL)));
    notsa::rr::BootLogShotRow("fih.randRange", "ord,raw,lo,hi,res", { (unsigned long long)o157, raw157, lo, hi, res157 });
    return res157;
#else
    return (float)((x87d)lo + X87R(((x87d)hi - (x87d)lo) * FireInstantHit_Rand01()));
#endif
}

/*!
* @brief Randomly offsets the point of impact (Used for non-player shooters, and for vehicles)
* @note The order of the `rand()` calls is: Z, Y, X
*/
#ifdef NOTSA_STATEHASH
static CVector s_fih114Start{}; static const CEntity* s_fih114Ent = nullptr; // BOOTLOG114 (log only): the shot being resolved
#endif
static void FireInstantHit_ApplyRandomSpread(CVector& pt, float spread) {
#ifdef NOTSA_STATEHASH
    const CVector ptBefore114 = pt;
#endif
#ifdef NOTSA_STATEHASH
    // BOOTLOG142 (log only): the same three draws in the same order, split so the raw values / ordinals can be read
    const auto o142z = notsa::rr::RandCountNow(); const auto i142z = notsa::rr::IsoRandTotNow(); const auto l142z = notsa::rr::RngStateNow();
    const int  raw142z = rand();
    const auto o142y = notsa::rr::RandCountNow(); const auto i142y = notsa::rr::IsoRandTotNow(); const auto l142y = notsa::rr::RngStateNow();
    const int  raw142y = rand();
    const auto o142x = notsa::rr::RandCountNow(); const auto i142x = notsa::rr::IsoRandTotNow(); const auto l142x = notsa::rr::RngStateNow();
    const int  raw142x = rand();
    const auto rz = (float)((x87d)raw142z * (x87d)RAND_MAX_FLOAT_RECIPROCAL);
    const auto ry = (float)((x87d)raw142y * (x87d)RAND_MAX_FLOAT_RECIPROCAL);
    const auto rx = (x87d)raw142x * (x87d)RAND_MAX_FLOAT_RECIPROCAL;
#else
    const auto rz = (float)FireInstantHit_Rand01();
    const auto ry = (float)FireInstantHit_Rand01();
    const auto rx = FireInstantHit_Rand01();
#endif

    const auto offsX = (X87R(rx * 0.4f) - 0.2f) * spread;
    const auto offsY = ((x87d)ry * 0.4f - 0.2f) * spread;
    const auto offsZ = (float)(((x87d)rz * 0.2f - 0.1f) * spread);

    pt.x = (float)(offsX + pt.x);
    pt.y = (float)(pt.y + offsY);
    pt.z = offsZ + pt.z;
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLogShotRow("fih.spread", "ordZ,ordY,ordX,rawZ,rawY,rawX,rz,ry,rx,spread,bx,by,bz,ax,ay,az", { (unsigned long long)o142z, (unsigned long long)o142y, (unsigned long long)o142x, raw142z, raw142y, raw142x, rz, ry, (float)rx, spread, ptBefore114.x, ptBefore114.y, ptBefore114.z, pt.x, pt.y, pt.z });
    notsa::rr::BootLog114Row("fih.spread", s_fih114Ent, nullptr, "start,endBefore,endAfter,spread,rz,ry,rx",
        { s_fih114Start.x, s_fih114Start.y, s_fih114Start.z, ptBefore114.x, ptBefore114.y, ptBefore114.z, pt.x, pt.y, pt.z, spread, rz, ry, (float)rx }, true);
    // BOOTLOG142 (NOTSA_BOOTLOG_TRACE rows): ordinal = RandCountNow() before the draw (not advanced when isoDepth>0: the draw is in a RandIsolate scope and only isoTot counts it)
    notsa::rr::BootLog121Row(notsa::rr::BL121_TRACE, "shot.spread", s_fih114Ent, "isoDepth,ordZ,ordY,ordX,isoTotZ,isoTotY,isoTotX,lcgZ,lcgY,lcgX,rawZ,rawY,rawX,ptBx,ptBy,ptBz,spread,ptAx,ptAy,ptAz",
        { notsa::rr::IsoDepthNow(), o142z, o142y, o142x, i142z, i142y, i142x, (unsigned)l142z, (unsigned)l142y, (unsigned)l142x, raw142z, raw142y, raw142x,
          ptBefore114.x, ptBefore114.y, ptBefore114.z, spread, pt.x, pt.y, pt.z }, false, true);
#endif
}

/*!
* @brief Makes the point of impact wobble in a circle (that is on the plane of `sinDir` and `cosDir`) depending on the time (Used for players)
*/
static void FireInstantHit_ApplyAimSway(CVector& pt, const CVector& sinDir, const CVector& cosDir, float spread) {
    constexpr auto SWAY_ROT_RATE = 0.0062831854f; // 0x8D6118 (2 * PI / 1000)

    const auto angle = (x87d)CTimer::GetTimeInMS() * (x87d)SWAY_ROT_RATE;

    // Part 1
    const auto sinZ = (x87d)sinDir.z * spread; // Not rounded to float
    const auto sinY = (float)((x87d)sinDir.y * spread);
    const auto sinX = (float)((x87d)sinDir.x * spread);
    const auto s    = (float)x87::sin(angle);
    pt.x = (float)((x87d)sinX * s + pt.x);
    pt.y = (float)(pt.y + (x87d)sinY * s);
    const auto z = sinZ * s + pt.z; // Not rounded to float

    // Part 2
    const auto cosZ = (x87d)cosDir.z * spread; // Not rounded to float
    const auto cosY = (float)((x87d)cosDir.y * spread);
    const auto cosX = (float)((x87d)cosDir.x * spread);
    const auto c    = (float)x87::cos(angle);
    pt.x = (float)((x87d)cosX * c + pt.x);
    pt.y = (float)(pt.y + (x87d)cosY * c);
    pt.z = (float)(cosZ * c + z);
}

//! @brief `start + dir * range`, with the same rounding as the original
static CVector FireInstantHit_PointAlongDir(const CVector& start, const CVector& dir, double range) {
    const auto offsY = (float)(X87R((double)dir.y * range));
    const auto offsZ = (float)(X87R((double)dir.z * range));
#ifdef NOTSA_STATEHASH
    const CVector res142{ (float)(start.x + X87R((double)dir.x * range)), offsY + start.y, start.z + offsZ };
    notsa::rr::BootLog121Row(notsa::rr::BL121_TRACE, "shot.along", nullptr, "startx,starty,startz,dirx,diry,dirz,rangeF,rangeBits,resx,resy,resz",
        { start.x, start.y, start.z, dir.x, dir.y, dir.z, (float)range, (long long)std::bit_cast<uint64_t>(range), res142.x, res142.y, res142.z }, false, false);
    return res142;
#else
    return {
        (float)(start.x + X87R((double)dir.x * range)),
        offsY + start.y,
        start.z + offsZ
    };
#endif
}

// 0x73FB10
bool CWeapon::FireInstantHit(CEntity* firingEntity, CVector* origin, CVector* muzzlePosn, CEntity* targetEntity, CVector* target, CVector* originForDriveBy, bool arg6, bool muzzle) {
    constexpr auto PLAYER_AIM_SCALE      = 0.75f;           // 0x8D6110
    constexpr auto PLAYER_AIM_SCALE_DIST = 5.00f;           // 0x8D6114
    constexpr auto SHOTGUN_SPREAD_RATE   = 0.05f;           // 0x8D611C
    constexpr auto SHOTGUN_NUM_PELLETS   = 15;              // 0x8D6120
    constexpr auto SPAS_NUM_PELLETS      = 8;               // 0x8D6124 (NOTE: The value in the exe is 8, not 4)
    constexpr auto MIN_AIM_DIR_MAG       = 0.01f;           // 0x858C58

    assert(firingEntity);
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog190Fire(firingEntity, "weapon.fireinstanthit.in", false); // BOOTLOG190 (log only)
#endif

    const auto ped = firingEntity->GetIsTypePed()
        ? firingEntity->AsPed()
        : nullptr;
    const auto wi = CWeaponInfo::GetWeaponInfo(m_Type, ped ? ped->GetWeaponSkill(m_Type) : eWeaponSkill::STD);

    CVector   muzzlePos = *muzzlePosn;
    CVector   start     = *origin;
    CVector   endPt{};                       // Where the shot ends (In some cases this is a direction for a while)
    CVector   dir{};                         // Direction of the shot - BUG: Left uninitialized in the original, but used by the muzzle flash code (if `muzzle` is set)
    CVector   camSource{};                   // Start of the line of sight test when the player is aiming
    CEntity*  hitEntity = nullptr;
    CColPoint colPoint{};
    float     spread    = 0.f;               // Accuracy modifier

    if (originForDriveBy) {
        start = *originForDriveBy;
    }
#ifdef NOTSA_STATEHASH
    s_fih114Start = start; s_fih114Ent = firingEntity; // BOOTLOG114 (log only)
    notsa::rr::BootLog114Row("fih.in", firingEntity, targetEntity, "origin,muzzle,target,hasTarget,type",
        { origin->x, origin->y, origin->z, muzzlePosn->x, muzzlePosn->y, muzzlePosn->z, target ? target->x : 0.f, target ? target->y : 0.f, target ? target->z : 0.f, target ? 1.f : 0.f, (float)m_Type }, true);
    // BOOTLOG157 SHOT (log only, pure reads)
    const notsa::rr::Shot157Scope sh157(firingEntity, targetEntity, (int)m_Type);
    notsa::rr::BootLogShotRow("fih.in", "weapon,state,ammoClip,ammoTotal,arg6,muzzleFlag,hasTarget,hasDriveBy,ox,oy,oz,mx,my,mz,tx,ty,tz,startx,starty,startz", { (int)m_Type, (int)m_State, (int)m_AmmoInClip, (int)m_TotalAmmo, (int)arg6, (int)muzzle, (int)(target != nullptr), (int)(originForDriveBy != nullptr),
        origin->x, origin->y, origin->z, muzzlePosn->x, muzzlePosn->y, muzzlePosn->z, target ? target->x : 0.f, target ? target->y : 0.f, target ? target->z : 0.f, start.x, start.y, start.z }, true);
    notsa::rr::BootLogShotEnt("shooter", firingEntity);
    notsa::rr::BootLogShotEnt("targetEntity", targetEntity);
#endif

    CTaskSimpleUseGun* taskUseGun{};
    if (ped) {
        spread = (float)(((x87d)100.0 - (x87d)ped->m_nWeaponAccuracy) / (x87d)wi->m_fAccuracy);
        if (ped->GetPlayerData() && ped->bIsDucking) {
            spread *= 0.5f;
        }
        taskUseGun = ped->GetIntelligence()->GetTaskUseGun();
    }

    if (notsa::contains({ WEAPON_SHOTGUN, WEAPON_SAWNOFF_SHOTGUN, WEAPON_SPAS12_SHOTGUN }, m_Type)) {
        spread = 0.f;
        CWorld::fWeaponSpreadRate = SHOTGUN_SPREAD_RATE / wi->m_fAccuracy;
    }
#ifdef NOTSA_STATEHASH // BOOTLOG157 (log only, pure reads)
    notsa::rr::BootLogShotRow("fih.params", "range,wiAccuracy,pedWeaponAccuracy,spread,gunReachedTarget,doomAim,hasPlayerData,ducking,skipAim,isPlayer,inVehicle,attachedTo,spreadRate,rangeMul", { wi->m_fWeaponRange, wi->m_fAccuracy, ped ? (int)ped->m_nWeaponAccuracy : -1, spread,
        ped ? (int)ped->m_pedIK.bGunReachedTarget : -1, ped ? (int)ped->bDoomAim : -1, (int)(ped && ped->GetPlayerData()), ped ? (int)ped->bIsDucking : -1, (int)(taskUseGun && taskUseGun->m_SkipAim), ped ? (int)ped->IsPlayer() : -1,
        ped ? (int)ped->bInVehicle : -1, ped ? (int)(ped->m_pAttachedTo != nullptr) : -1, CWorld::fWeaponSpreadRate, targetEntity ? TargetWeaponRangeMultiplier(targetEntity, ped) : -1.f });
#endif

    // Does the hit test (used by every case below)
    const auto DoLineOfSight = [&](const CVector& from) {
        CBirds::HandleGunShot(&from, &endPt);
        CShadows::GunShotSetsOilOnFire(from, endPt);
#ifdef NOTSA_STATEHASH // BOOTLOG157 (log only, pure reads; the return value is only read here)
        notsa::rr::BootLogShotLosIn(CWorld::pIgnoreEntity, &from, &endPt, CWorld::bIncludeDeadPeds, CWorld::bIncludeBikers, CWorld::bIncludeCarTyres, CWorld::fWeaponSpreadRate);
        const bool los157 = CWorld::ProcessLineOfSight(from, endPt, colPoint, hitEntity, true, true, true, true, true, false, false, true);
        notsa::rr::BootLogShotLosOut(los157, hitEntity, &colPoint);
#else
        CWorld::ProcessLineOfSight(from, endPt, colPoint, hitEntity, true, true, true, true, true, false, false, true);
#endif
    };

    // 0x7407C1 - Default aiming (Direction of the shooter, with some inaccuracy)
    const auto DoDefaultAiming = [&] {
        if (firingEntity->GetIsTypeVehicle()) {
            const auto veh = firingEntity->AsVehicle();

            spread = 0.6f;
            endPt  = firingEntity->GetMatrix().GetForward();
            dir    = endPt;

            const auto status = veh->GetStatus();
            if (status == STATUS_PLAYER || status == STATUS_REMOTE_CONTROLLED) {
                endPt = FireInstantHit_PointAlongDir(start, endPt, wi->m_fWeaponRange);

                DoDriveByAutoAiming(
                    status == STATUS_REMOTE_CONTROLLED
                        ? FindPlayerPed(-1)
                        : veh->m_pDriver,
                    veh,
                    &start,
                    &endPt,
                    notsa::contains({ VEHICLE_TYPE_PLANE, VEHICLE_TYPE_HELI }, veh->m_nVehicleSubType) // Offset 0x594, not 0x590
                );

                endPt = CVector{
                    endPt.x - start.x,
                    endPt.y - start.y,
                    endPt.z - start.z
                };
                endPt.Normalise();

                spread = notsa::contains({ MODEL_SEASPAR, MODEL_SPARROW, MODEL_RCTIGER }, (eModelID)veh->m_nModelIndex)
                    ? 0.1f
                    : 0.3f;
            }

            FireInstantHit_ApplyRandomSpread(endPt, spread);
            endPt.Normalise();
            CWorld::pIgnoreEntity = firingEntity;
            endPt = FireInstantHit_PointAlongDir(start, endPt, wi->m_fWeaponRange);

            // NOTE: `CWorld::bIncludeBikers` isn't set here
        } else {
            const auto  range = wi->m_fWeaponRange;
            const auto& fwd   = firingEntity->GetMatrix().GetForward();

            const auto offsX = range * fwd.x;
            const auto offsY = range * fwd.y;
            endPt.x = offsX + muzzlePos.x;
            endPt.y = muzzlePos.y + offsY;
            endPt.z = (float)((x87d)range * fwd.z + muzzlePos.z);
            dir     = firingEntity->GetMatrix().GetForward();

            if (ped) {
                if (ped->bDoomAim && (!ped->IsPlayer() || !wi->flags.bCanAim)) {
                    DoDoomAiming(firingEntity, &start, &endPt);
                }
            }

            if (ped && ped->bInVehicle && ped->m_pVehicle) {
                CWorld::pIgnoreEntity = ped->m_pVehicle;
            } else if (ped && ped->m_pAttachedTo && ped->m_pAttachedTo->GetIsTypeVehicle()) {
                CWorld::pIgnoreEntity = ped->m_pAttachedTo;
            } else {
                CWorld::pIgnoreEntity = firingEntity;
            }
            CWorld::bIncludeBikers = true;
        }
        DoLineOfSight(start);
    };

#ifdef NOTSA_STATEHASH // BOOTLOG157
    notsa::rr::BootLogShotRow("fih.branch", "skipAim,hasPed,hasTargetEnt,hasTarget", { (int)(taskUseGun && taskUseGun->m_SkipAim), (int)(ped != nullptr), (int)(targetEntity != nullptr), (int)(target != nullptr) }, false,
        (taskUseGun && taskUseGun->m_SkipAim) ? "branch=skipAim" : !ped ? "branch=noPed->default" : (!targetEntity && !target) ? "branch=playerNoTarget" : "branch=aiTarget");
#endif
    if (taskUseGun && taskUseGun->m_SkipAim) { // 0x73FC94 (NOTE: Offset 0xE of the task)
        // Shoot straight ahead from the hand of the ped
        endPt = CVector{ wi->m_fWeaponRange, 0.f, 0.f };

        const auto hier = GetAnimHierarchyFromSkinClump(ped->GetRpClump());
        const auto idx  = RpHAnimIDGetIndex(hier, ped->m_apBones[PED_NODE_RIGHT_HAND]->BoneTag);
        RwV3dTransformPoints(&endPt, &endPt, 1, &RpHAnimHierarchyGetMatrixArray(hier)[idx]);

        dir = CVector{
            endPt.x - start.x,
            endPt.y - start.y,
            endPt.z - start.z
        };
        dir.Normalise();

        if (ped->bInVehicle && ped->m_pVehicle) {
            CWorld::pIgnoreEntity = ped->m_pVehicle;
        } else if (ped->m_pAttachedTo && ped->m_pAttachedTo->GetIsTypeVehicle()) {
            CWorld::pIgnoreEntity = ped->m_pAttachedTo;
        }
        CWorld::bIncludeBikers = true;

        DoLineOfSight(start);
    } else if (!ped) {
        DoDefaultAiming();
    } else if (!targetEntity && !target) { // 0x74034A - Player shooting (without a target)
        const auto camMode = TheCamera.GetActiveCam().m_nMode;
        if (!ped->IsPlayer() || !notsa::contains({ MODE_AIMWEAPON, MODE_AIMWEAPON_FROMCAR, MODE_AIMWEAPON_ATTACHED, MODE_TWOPLAYER_IN_CAR_AND_SHOOTING }, camMode)) {
            DoDefaultAiming();
        } else { // 0x740389
            TheCamera.Find3rdPersonCamTargetVector(wi->m_fWeaponRange * 3.0f, start, camSource, endPt);

            dir = CVector{
                endPt.x - start.x,
                endPt.y - start.y,
                endPt.z - start.z
            };
            dir.Normalise();

            const auto playerData = ped->GetPlayerData();
            if (spread != 0.f) {
                const auto ratio = ((x87d)PLAYER_AIM_SCALE_DIST / wi->m_fWeaponRange) * (x87d)3.0;
                const auto scale = (x87d)1.0 < ratio
                    ? (x87d)1.0
                    : ratio;
                spread = (float)(scale * spread * playerData->m_fAttackButtonCounter * PLAYER_AIM_SCALE);

                const auto& cam = TheCamera.m_aCams[0]; // NOTE: Not the active cam
                CVector     sinDir, cosDir;
                if (notsa::contains({ MODE_AIMWEAPON, MODE_AIMWEAPON_FROMCAR, MODE_TWOPLAYER_IN_CAR_AND_SHOOTING }, cam.m_nMode)) {
                    if (cam.m_nMode == MODE_TWOPLAYER_IN_CAR_AND_SHOOTING) {
                        CVector unused{};
                        TheCamera.m_aCams[0].Get_TwoPlayer_AimVector(unused); // Result is unused
                    }
                    cosDir = cam.m_vecUp;
                    sinDir = CrossProduct(cam.m_vecFront, cosDir);
                    sinDir.Normalise();
                } else {
                    // BUG: Original uses the point where the camera is looking at, not a direction (relative to the shooter)
                    sinDir = CrossProduct(endPt, CVector{ 0.f, 0.f, 1.f });
                    sinDir.Normalise();
                    cosDir = CrossProduct(sinDir, endPt);
                    cosDir.Normalise();
                }
                FireInstantHit_ApplyAimSway(endPt, sinDir, cosDir, spread);

                playerData->m_fAttackButtonCounter = (float)((x87d)(int16)wi->m_nDamage * 0.04f + playerData->m_fAttackButtonCounter);
            }

            if (ped->bInVehicle && ped->m_pVehicle && !ped->m_pVehicle->vehicleFlags.bVehicleCanBeTargetted) {
                CWorld::pIgnoreEntity = ped->m_pVehicle;
            } else if (ped->m_pAttachedTo && ped->m_pAttachedTo->GetIsTypeVehicle() && !ped->m_pAttachedTo->AsVehicle()->vehicleFlags.bVehicleCanBeTargetted) {
                CWorld::pIgnoreEntity = ped->m_pAttachedTo;
            } else {
                CWorld::pIgnoreEntity = firingEntity;
            }
            CWorld::bIncludeDeadPeds = true;
            CWorld::bIncludeCarTyres = true;
            CWorld::bIncludeBikers   = true;

            DoLineOfSight(camSource);

            if (hitEntity) {
                // Check if the hit entity is in range of the weapon
                const auto dx = (x87d)colPoint.m_vecPoint.x - camSource.x;
                const auto dy = (x87d)colPoint.m_vecPoint.y - camSource.y;
                const auto dist2D = (float)std::sqrt(dx * dx + dy * dy);
                if ((x87d)TargetWeaponRangeMultiplier(hitEntity, ped) * wi->m_fWeaponRange < dist2D) {
                    hitEntity = nullptr;
                } else {
                    CheckForShootingVehicleOccupant(&hitEntity, &colPoint, m_Type, camSource, endPt);
                }
            }
        }
    } else { // 0x73FDF2 - AI shooting at a target
#ifdef NOTSA_STATEHASH // BOOTLOG157
        notsa::rr::BootLogShotRow("fih.ai.gate", "gunReachedTarget,arg6,pass", { (int)ped->m_pedIK.bGunReachedTarget, (int)arg6, (int)(ped->m_pedIK.bGunReachedTarget || arg6) });
#endif
        if (ped->m_pedIK.bGunReachedTarget || arg6) { // Otherwise there's no line of sight test, and `hitEntity` stays null
            //> 0x73FE0A - Find the point to shoot at
            if (!target) {
                if (targetEntity->GetIsTypePed()) {
                    if (const auto playerData = ped->GetPlayerData()) {
                        endPt = playerData->m_vecTargetBoneOffset;
                        targetEntity->AsPed()->GetTransformedBonePosition(endPt, (eBoneTag)playerData->m_nTargetBone, false);
                    } else {
                        targetEntity->AsPed()->GetBonePosition(&endPt, BONE_SPINE1, false);
                    }
                } else {
                    endPt = targetEntity->GetPosition();
                }
            } else {
                endPt = *target;
            }
#ifdef NOTSA_STATEHASH // BOOTLOG157
            notsa::rr::BootLogShotRow("fih.ai.targetpt", "fromTargetPtr,targetIsPed,hasPlayerData,x,y,z,startx,starty,startz", { (int)(target != nullptr), (int)(targetEntity && targetEntity->GetIsTypePed()), (int)(ped->GetPlayerData() != nullptr), endPt.x, endPt.y, endPt.z, start.x, start.y, start.z });
#endif

            //> 0x73FE81 - Direction to the point (Note: The X and Z components are not rounded to float before being used)
            {
                const auto dx = (x87d)endPt.x - start.x;
                const auto dy = endPt.y - start.y;
                const auto dz = (x87d)endPt.z - start.z;
                auto       mag = std::sqrt(dx * dx + (x87d)dy * dy + dz * dz);
                if (mag < MIN_AIM_DIR_MAG) {
                    mag = MIN_AIM_DIR_MAG;
                }
                const auto invMag = (x87d)1.0 / mag;
                endPt.x = (float)(invMag * dx);
                endPt.y = (float)(invMag * dy);
                endPt.z = (float)(invMag * dz);
                dir     = endPt;
#ifdef NOTSA_STATEHASH // BOOTLOG157
                notsa::rr::BootLogShotRow("fih.ai.dir", "dx,dy,dz,mag,invMag,dirx,diry,dirz", { (float)dx, (float)dy, (float)dz, (float)mag, (float)invMag, endPt.x, endPt.y, endPt.z });
#endif
            }

            // 0x73FF11 - Shoot as far as the weapon can
            endPt = FireInstantHit_PointAlongDir(
                start,
                endPt,
                (x87d)TargetWeaponRangeMultiplier(targetEntity, ped) * wi->m_fWeaponRange
            );

#ifdef NOTSA_STATEHASH // BOOTLOG157
            notsa::rr::BootLogShotRow("fih.ai.afterRange", "endx,endy,endz,spread,rangeMul,range", { endPt.x, endPt.y, endPt.z, spread, TargetWeaponRangeMultiplier(targetEntity, ped), wi->m_fWeaponRange });
#endif
            const auto playerData = ped->GetPlayerData();
            if (!playerData || spread == 0.f) { // 0x7401DA
                if (spread > 0.f) {
                    if (targetEntity && targetEntity->GetIsTypePed() && targetEntity->AsPed()->IsPlayer()) {
                        // Be less accurate if the target is moving
                        const auto speed = targetEntity->AsPhysical()->m_vecMoveSpeed.Magnitude();
                        const auto m     = speed > 0.33f
                            ? 0.33f
                            : speed;
                        spread = (float)(((x87d)m * 0.90909094f + 0.8f) * spread); // 0x872C70, 0x858C98
                    }
                    FireInstantHit_ApplyRandomSpread(endPt, spread);
                }
            } else { // 0x73FF6B
                const auto ratio = (x87d)PLAYER_AIM_SCALE_DIST / wi->m_fWeaponRange;
                const auto scale = (x87d)1.0 < ratio
                    ? (x87d)1.0
                    : ratio;
                const auto scaledSpread = scale * spread * playerData->m_fAttackButtonCounter * PLAYER_AIM_SCALE;
                spread = (float)scaledSpread;

                const auto halfSpread = scaledSpread * (x87d)0.5;
                const auto minSpread  = 0.2f < halfSpread  // 0x858CC4
                    ? 0.2f
                    : (float)halfSpread;
                spread = FireInstantHit_RandomInRange(minSpread, spread);

                const auto& cam = TheCamera.m_aCams[0]; // NOTE: Not the active cam
                CVector     sinDir, cosDir;
                if (notsa::contains({ MODE_AIMWEAPON, MODE_AIMWEAPON_FROMCAR }, cam.m_nMode)) {
                    cosDir = cam.m_vecUp;
                    sinDir = CrossProduct(cam.m_vecFront, cosDir);
                    sinDir.Normalise();
                } else {
                    // BUG: Original uses the point we're shooting at, not a direction (relative to the shooter)
                    sinDir = CrossProduct(endPt, CVector{ 0.f, 0.f, 1.f });
                    sinDir.Normalise();
                    cosDir = CrossProduct(sinDir, endPt);
                    cosDir.Normalise();
                }
                FireInstantHit_ApplyAimSway(endPt, sinDir, cosDir, spread);

                playerData->m_fAttackButtonCounter = (float)((x87d)(int16)wi->m_nDamage * 0.04f + playerData->m_fAttackButtonCounter);
            }

            //> 0x7402EE
            if (ped->bInVehicle && ped->m_pVehicle && !ped->m_pVehicle->vehicleFlags.bVehicleCanBeTargetted) {
                CWorld::pIgnoreEntity = ped->m_pVehicle;
            } else if (ped->m_pAttachedTo && ped->m_pAttachedTo->GetIsTypeVehicle() && !ped->m_pAttachedTo->AsVehicle()->vehicleFlags.bVehicleCanBeTargetted) {
                CWorld::pIgnoreEntity = ped->m_pAttachedTo;
            }
            if (ped->IsPlayer()) {
                CWorld::bIncludeDeadPeds = true;
            }
            CWorld::bIncludeBikers = true;
#ifdef NOTSA_STATEHASH // BOOTLOG157
            notsa::rr::BootLogShotRow("fih.ai.final", "startx,starty,startz,endx,endy,endz,spread", { start.x, start.y, start.z, endPt.x, endPt.y, endPt.z, spread });
#endif

            DoLineOfSight(start);
        }
    }

    //> 0x740B71 - Notify everyone about the shot
    CEventGunShot gunShotEvent{
        firingEntity,
        start,
        endPt,
        notsa::contains({ WEAPON_PISTOL_SILENCED, WEAPON_TEARGAS }, m_Type)
    };
    GetEventGlobalGroup()->Add(static_cast<CEvent*>(&gunShotEvent), false);

    CEventGunShotWhizzedBy gunShotWhizzedByEvent{
        firingEntity,
        start,
        endPt,
        m_Type == WEAPON_PISTOL_SILENCED
    };
    GetEventGlobalGroup()->Add(static_cast<CEvent*>(&gunShotWhizzedByEvent), false);

    g_InterestingEvents.Add(CInterestingEvents::EType::INTERESTING_EVENT_22, firingEntity);

    // NOTE: Original calls `ped->IsPlayer()` here and discards the result
    start = *origin;

    //> 0x740C66 - Muzzle flash
    if (muzzle) {
        float lightOffset{}, shellSize{};
        bool  doEffects = true;
        switch (m_Type) {
        case WEAPON_PISTOL:
        case WEAPON_PISTOL_SILENCED:
        case WEAPON_DESERT_EAGLE:
        case WEAPON_SNIPERRIFLE:
            lightOffset = 0.2f;
            shellSize   = 0.25f;
            break;
        case WEAPON_SHOTGUN:
        case WEAPON_SAWNOFF_SHOTGUN:
        case WEAPON_SPAS12_SHOTGUN:
            lightOffset = 0.3f;
            shellSize   = 0.45f;
            break;
        case WEAPON_MICRO_UZI:
        case WEAPON_MP5:
        case WEAPON_TEC9:
            lightOffset = 0.2f;
            shellSize   = 0.3f;
            break;
        case WEAPON_AK47:
        case WEAPON_M4:
        case WEAPON_MINIGUN: { // 0x740C8C
            // Weapons that fire too fast only get the effects every second shot
            NOTSA_GLOBAL_LOCAL(s_RapidFireCounter, 0xC8A80C, (uint8), {});
            const auto   animLoopLen        = NOTSA_FTOL(int32, ((x87d)wi->m_fAnimLoopEnd - wi->m_fAnimLoopStart) * (x87d)900.0);
            if (animLoopLen < 50) {
                s_RapidFireCounter++;
                if (s_RapidFireCounter & 1) {
                    doEffects = false;
                    break;
                }
            }
            lightOffset = 0.65f;
            shellSize   = 0.25f;
            break;
        }
        default:
            doEffects = false;
            break;
        }

        if (doEffects) { // 0x740CFC
            CPointLights::AddLight(PLTYPE_POINTLIGHT, muzzlePos, {}, 3.0f, 0.25f, 0.22f, 0.0f, 0, false, nullptr);

            g_fx.TriggerGunshot(
                firingEntity,
                muzzlePos,
                dir,
                !(ped && ped->m_pGunflashObject)
            );

            CVector shellPos{
                (float)((x87d)muzzlePos.x - (x87d)dir.x * lightOffset),
                (float)((x87d)muzzlePos.y - (x87d)dir.y * lightOffset),
                (float)((x87d)muzzlePos.z - (x87d)dir.z * lightOffset)
            };
            const auto& right = firingEntity->GetMatrix().GetRight();
            AddGunshell(firingEntity, shellPos, CVector2D{ right.x, right.y }, shellSize);
        }
    }

    //> 0x740E3A - Water splash
    {
        bool testWater = false;
        if (targetEntity) {
            testWater = notsa::contains({ ENTITY_TYPE_VEHICLE, ENTITY_TYPE_PED, ENTITY_TYPE_OBJECT }, targetEntity->GetType())
                && targetEntity->AsPhysical()->physicalFlags.bSubmergedInWater;
        } else if (endPt.z < start.z) {
            testWater = (ped && ped->IsPlayer())
                || notsa::contains({ STATUS_PLAYER, STATUS_REMOTE_CONTROLLED }, firingEntity->GetStatus());
        }
        if (testWater) { // 0x740EA3
            CVector waterHitPos{};
            const auto TestWater = [&](CVector to) { // 0x6E61B0
                return CWaterLevel::TestLineAgainstWater(start, to, &waterHitPos);
            };
            if (TestWater(hitEntity ? colPoint.m_vecPoint : endPt)) { // 0x740F42
                g_fx.TriggerBulletSplash(waterHitPos);
                AudioEngine.ReportBulletHit(nullptr, SURFACE_WATER_SHALLOW, waterHitPos, 0.f);
            }
        }
    }

    //> 0x740F6A - Do the actual bullet impact(s)
    int32 numIterations = 0;
    if (!(CWorld::fWeaponSpreadRate > 0.f) // NaN also takes the single-impact path (exe: C0|C3 test)
        || !hitEntity
        || (hitEntity->GetIsTypeVehicle() && colPoint.m_nPieceTypeB > 12 && colPoint.m_nPieceTypeB < 17) // Wheels
    ) {
        DoBulletImpact(firingEntity, hitEntity, muzzlePos, endPt, colPoint, 0);
    } else { // Shotgun-like weapon
        do {
            numIterations++;

            const auto numPellets = m_Type == WEAPON_SPAS12_SHOTGUN
                ? SPAS_NUM_PELLETS
                : SHOTGUN_NUM_PELLETS;

            CMatrix pelletMat{};
            SetUpPelletCol(numPellets, firingEntity, hitEntity, start, colPoint, pelletMat);

            std::array<float, SHOTGUN_NUM_PELLETS> pelletTouchDist; // 1.0 = No hit
            pelletTouchDist.fill(1.f);

            const auto cm = hitEntity->GetIsTypePed()
                ? CModelInfo::GetModelInfo(hitEntity->m_nModelIndex)->AsPedModelInfoPtr()->AnimatePedColModelSkinned(hitEntity->GetRpClump())
                : hitEntity->GetColModel();
            CCollision::ProcessColModels(
                pelletMat,
                ms_PelletTestCol,
                hitEntity->GetMatrix(),
                *cm,
                CWorld::m_aTempColPts,
                CWorld::m_aTempColPts.data(),
                pelletTouchDist.data(),
                false
            );

            int32 numHits = 0, lastHit = 0;
            for (int32 i = 0; i < numPellets; i++) {
                if (pelletTouchDist[i] < 1.f) {
                    numHits++;
                    lastHit = i;
                }
            }

            for (int32 i = 0; i < numPellets; i++) {
                if (pelletTouchDist[i] < 1.f) {
                    // NOTE: The 2nd point passed in the original is actually the colpoint itself (its first member is the position)
                    DoBulletImpact(
                        firingEntity,
                        hitEntity,
                        muzzlePos,
                        CWorld::m_aTempColPts[i].m_vecPoint,
                        CWorld::m_aTempColPts[i],
                        i == lastHit ? -numHits : 1
                    );
                }
            }

            if (hitEntity->GetIsTypePed() || hitEntity->GetIsTypeVehicle()) {
                if ((pelletTouchDist[0] != 1.f && (x87d)numHits / numPellets >= 0.5) || numIterations >= 2) {
                    hitEntity = nullptr;
                } else {
                    // The pellets that missed may continue through the entity
                    CWorld::pIgnoreEntity = hitEntity;
                    start                 = colPoint.m_vecPoint;
                    hitEntity             = nullptr;
                    DoLineOfSight(start);
                }
            } else {
                DoBulletImpact(firingEntity, hitEntity, muzzlePos, endPt, colPoint, 0);
                hitEntity = nullptr;
            }
        } while (hitEntity);
    }

    CWorld::ResetLineTestOptions();

    return true;
}

// 0x741360
bool CWeapon::FireProjectile(CEntity* firedBy, const CVector& origin, CEntity* targetEntity, const CVector* targetPos, float force) {
    assert(firedBy);
#ifdef NOTSA_STATEHASH
    const notsa::rr::BootLog20Scope bl20("FireProjectile", firedBy, (int)GetType()); // BOOTLOG20
#endif

    const auto firedByPed = firedBy && firedBy->GetIsTypePed() // exe 0x73B586: firedBy may be null here
        ? firedBy->AsPed()
        : nullptr;
    auto projOrigin     = origin;
    auto losCheckTarget = origin;
    auto losCheckOrigin = origin;
    auto projType = GetProjectileType();
    if (notsa::contains({ WEAPON_RLAUNCHER, WEAPON_RLAUNCHER_HS }, GetType())) {
        if (firedByPed && firedByPed->IsPlayer()) {
            switch (TheCamera.GetActiveCam().m_nMode) {
            case MODE_M16_1STPERSON:
            case MODE_SNIPER:
            case MODE_ROCKETLAUNCHER:
            case MODE_ROCKETLAUNCHER_HS:
            case MODE_M16_1STPERSON_RUNABOUT:
            case MODE_SNIPER_RUNABOUT:
            case MODE_ROCKETLAUNCHER_RUNABOUT:
            case MODE_ROCKETLAUNCHER_RUNABOUT_HS:
                break;
            default:
                return false;
            }
            projOrigin = origin + TheCamera.GetActiveCam().m_vecFront;
        } else {
            projOrigin = origin + firedBy->GetForward();
        }
        losCheckTarget = projOrigin; // 0x7418C1: the exe line of sight END is the (moved) origin copy, the START is the unmoved origin
        if (firedByPed) {
            if (firedByPed->IsPlayer()) { // 0x7416DC
                CEntity* hsMissleTarget{};
                if (GetType() == WEAPON_RLAUNCHER_HS && CWeaponEffects::IsLockedOn(WEAPONEFFECTS_LOCK_ON)) {
                    const auto pd = firedByPed->GetPlayerData();
                    if (pd->m_nFireHSMissilePressedTime) {
                        hsMissleTarget = PickTargetForHeatSeekingMissile(
                            firedBy->GetPosition(),
                            firedBy->GetForward(),
                            1.2f,
                            firedBy,
                            false,
                            pd->m_LastHSMissileTarget
                        );
                        // 0x741771..0x7417BB: the heat seeking target is only kept when it is non-null, equals the last one AND the button was held > 1500 ms; otherwise a plain rocket without target
                        if (hsMissleTarget && hsMissleTarget == pd->m_LastHSMissileTarget && CTimer::GetTimeInMS() - pd->m_nFireHSMissilePressedTime > 1500) { // 0x74178B
                            const auto ch = &gCrossHair[0];
                            // 0x741793..0x7417AB: the exe stores only r, g, b (0xC8A84C..E); the alpha byte (0xC8A84F) is left as it was
                            ch->m_color.r               = 255;
                            ch->m_color.g               = 0;
                            ch->m_color.b               = 0;
                            ch->m_fRotation             = 1.f;
                            ch->m_nTimeWhenToDeactivate = 0;
                        } else {
                            hsMissleTarget = nullptr;
                        }
                    }
                }
                if (hsMissleTarget) { // 0x7417BB
                    targetEntity = hsMissleTarget;
                } else {
                    targetEntity = nullptr;
                    projType     = WEAPON_ROCKET;
                }
            } else { // 0x7418A3
                if (targetEntity || targetPos) {
                    CWorld::pIgnoreEntity = firedBy;
                    // 0x7418A3..0x74190E: direction AND both ends are based on the UNMOVED origin (the exe copies it to [esp+0x14] before the forward vector is added)
                    const auto losClear = CWorld::GetIsLineOfSightClear(
                        origin,
                        origin + ((targetEntity ? targetEntity->GetPosition() : *targetPos) - origin).Normalized() * 8.f,
                        true,
                        false,
                        false,
                        false
                    );
                    CWorld::pIgnoreEntity = nullptr;
                    if (!losClear) {
                        return false;
                    }
                }
            }
        }
    } else { // 0x74139B
        const auto& fwd = firedBy->GetForward();
        // 0x7413C9..0x7413F2: (dy * fy + dz * fz) + dx * fx, stored as a float
        const auto dotFwd = [&](const CVector& d) -> float {
            const float yz = d.y * fwd.y + d.z * fwd.z;
            return yz + d.x * fwd.x;
        };
        if (const auto t = dotFwd(origin - firedBy->GetPosition()); t < 0.3f) { // 0x7413FC
            projOrigin += (0.3f - t) * firedBy->GetForward();
        }
        losCheckTarget = projOrigin;
        if (projOrigin.z - firedBy->GetPosition().z > 0.f) {
            losCheckTarget += firedBy->GetForward() * 0.6f;
        }
        { // 0x7415A2: s = (dz * fz + dy * fy) + dx * fx, origin - s * forward per component
            const auto s = dotFwd(projOrigin - firedBy->GetPosition());
            losCheckOrigin = projOrigin - CVector{ s * fwd.x, s * fwd.y, s * fwd.z };
        }
    }

    // 0x7418F5
    CWorld::pIgnoreEntity = firedBy;
    if (CWorld::GetIsLineOfSightClear(
        losCheckOrigin,
        losCheckTarget,
        true,
        true,
        false,
        true
    )) {
#ifdef NOTSA_STATEHASH
        notsa::rr::BootLog20Pt("FireProjectile:los_clear", __LINE__, firedBy, (int)projType, (int)(targetEntity != nullptr) + 2 * (int)(targetPos != nullptr)); // BOOTLOG20
#endif
        if (projType == WEAPON_ROCKET && (targetEntity || targetPos)) { // 0x741A1B: the old port required BOTH
            const auto projTargetPos = targetEntity
                ? targetEntity->GetPosition()
                : *targetPos;
            const auto projDir = (projTargetPos - losCheckOrigin).Normalized();
            CProjectileInfo::AddProjectile( // 0x741AF9
                firedBy,
                WEAPON_ROCKET,
                projOrigin,
                force,
                &projDir,
                targetEntity
            );
        } else {
            CProjectileInfo::AddProjectile(
                firedBy,
                projType,
                projOrigin,
                force,
                nullptr,
                targetEntity
            );
        }

    } else if (notsa::contains({ WEAPON_GRENADE, WEAPON_REMOTE_SATCHEL_CHARGE }, GetType()) && firedBy->GetIsTypePed()) { // 0x74193B
#ifdef NOTSA_STATEHASH
        notsa::rr::BootLog20Pt("FireProjectile:los_blocked_throwable", __LINE__, firedBy, (int)projType); // BOOTLOG20
#endif
        const auto thorwableProjOrigin = firedBy->GetPosition() - firedBy->GetForward() - CVector{0.f, 0.f, 0.4f};
        if (!CWorld::TestSphereAgainstWorld(thorwableProjOrigin, 0.3f, nullptr, false, false, true, false, false, false)) { // 0x7419CE: jne -> RemoveNotAdd, the projectile is added only when the sphere is free
            CProjectileInfo::AddProjectile(
                firedBy,
                projType,
                thorwableProjOrigin,
                0.f, // the exe pushes eax == 0 for the force and the direction (0x7419D6)
                nullptr,
                targetEntity
            );
        } else {
            CProjectileInfo::RemoveNotAdd(firedBy, projType, projOrigin);
        }
    } else {
#ifdef NOTSA_STATEHASH
        notsa::rr::BootLog20Pt("FireProjectile:los_blocked_RemoveNotAdd", __LINE__, firedBy, (int)projType); // BOOTLOG20
#endif
        CProjectileInfo::RemoveNotAdd(firedBy, projType, projOrigin);
    }
    CWorld::pIgnoreEntity = nullptr;

    if (firedByPed) { // 0x741A74
        CCrime::ReportCrime(CRIME_EXPLOSION, firedByPed, firedByPed);
        g_InterestingEvents.Add(CInterestingEvents::INTERESTING_EVENT_22, firedBy);
    } else if (firedBy->GetIsTypeVehicle()) { // 0x741B10
        if (const auto drvr = firedBy->AsVehicle()->m_pDriver) {
            CCrime::ReportCrime(CRIME_FIRE_WEAPON, firedBy, drvr);
            g_InterestingEvents.Add(CInterestingEvents::INTERESTING_EVENT_22, drvr);
        }
    }

    GetEventGlobalGroup()->Add(
        CEventGunShot{
            firedBy,
            projOrigin,
            targetEntity
                ? targetEntity->GetPosition()
                : targetPos
                    ? *targetPos
                    : projOrigin,
            notsa::contains({WEAPON_PISTOL_SILENCED, WEAPON_TEARGAS}, GetType())
        }
    );

    return true;
}

// 0x741C00
bool CWeapon::FireM16_1stPerson(CPed* owner) {
    const auto cam = &TheCamera.GetActiveCam();

    switch (cam->m_nMode) {
    case MODE_M16_1STPERSON:
    case MODE_SNIPER:
    case MODE_CAMERA:
    case MODE_ROCKETLAUNCHER:
    case MODE_ROCKETLAUNCHER_HS:
    case MODE_M16_1STPERSON_RUNABOUT:
    case MODE_SNIPER_RUNABOUT:
    case MODE_ROCKETLAUNCHER_RUNABOUT:
    case MODE_ROCKETLAUNCHER_RUNABOUT_HS:
    case MODE_HELICANNON_1STPERSON:
        break;
    default:
        return false;
    }

    const auto wi = &GetWeaponInfo(); // NOTE: Why not `GetWeaponInfo(owner)`

    CWorld::bIncludeDeadPeds = true;
    CWorld::bIncludeCarTyres = true;
    CWorld::bIncludeBikers   = true;

    const auto camOriginPos = cam->m_vecSource;
    // 0x741C9D-0x741D37: the target is origin + front * 3 * WEAPON RANGE (the port used front * 3 only; a 3 m line of sight).
    // x87: X and Y keep the unrounded 3 * front, Z is rounded to float after the * 3 (spilled to [esp+0x40]), the product with the range is added to the origin
    const x87d range = wi->m_fWeaponRange;
    const auto offX  = (float)((x87d)cam->m_vecFront.x * 3.0f * range);
    const auto offY  = (x87d)cam->m_vecFront.y * 3.0f * range;
    const auto offZ  = (float)((x87d)(float)((x87d)cam->m_vecFront.z * 3.0f) * range);
    const CVector camTargetPos{ camOriginPos.x + offX, (float)((x87d)camOriginPos.y + offY), camOriginPos.z + offZ };

    CBirds::HandleGunShot(&camOriginPos, &camTargetPos);
    CShadows::GunShotSetsOilOnFire(camOriginPos, camTargetPos);

    CColPoint shotCP;
    CEntity*  shotHitEntity;
    if (CWorld::ProcessLineOfSight(camOriginPos, camTargetPos, shotCP, shotHitEntity, true, true, true, true, true, false, false, true)) {
        CheckForShootingVehicleOccupant(&shotHitEntity, &shotCP, m_Type, camOriginPos, camTargetPos);
    }

    CWorld::bIncludeDeadPeds = false;
    CWorld::bIncludeCarTyres = false;
    CWorld::bIncludeBikers   = false;
    CWorld::pIgnoreEntity    = nullptr;

    //> 0x741DC4 - Check if hit entity is within range
    if (shotHitEntity) {
        // 0x741DC6: the 2D DISTANCE (sqrt, spilled to float) is compared with `rangeMultiplier * range`; a hit beyond the weapon range is dropped
        // (the old port compared the squared distance with `>=` and dropped hits WITHIN the range)
        const x87d dx   = (x87d)camOriginPos.x - shotCP.m_vecPoint.x;
        const x87d dy   = (x87d)camOriginPos.y - shotCP.m_vecPoint.y;
        const float  dist = (float)std::sqrt(dy * dy + dx * dx);
        if ((x87d)TargetWeaponRangeMultiplier(shotHitEntity, owner) * wi->m_fWeaponRange < (double)dist) {
            shotHitEntity = nullptr;
        }
    }

    DoBulletImpact(owner, shotHitEntity, camOriginPos, camTargetPos, shotCP, false);

    //> 0x741E48 - Visual/physical feedback for the player(s)
    if (owner->IsPlayer()) {
        auto intensity = [&]{
            switch (m_Type) {
            case WEAPON_AK47:
                return 0.00015f;
            case WEAPON_M4:
                return 0.0003f;
            default:
                return 0.0002f;
            }
        }();
        if (FindPlayerPed()->bIsDucking || FindPlayerPed()->m_pAttachedTo) {
            intensity *= 0.3f;
        }

        // Move the camera around a little (0x741EA9): `fild((rand() & 0x7F) - 0x40) * intensity + angle`, the product is not rounded to float
        cam->m_fHorizontalAngle = (float)((x87d)((int32)(CGeneral::GetRandomNumber() & 0x7F) - 0x40) * intensity + cam->m_fHorizontalAngle);
        cam->m_fVerticalAngle   = (float)((x87d)((int32)(CGeneral::GetRandomNumber() & 0x7F) - 0x40) * intensity + cam->m_fVerticalAngle);

        // Do pad shaking (0x741F05..0x741F99): everything in extended precision, `_ftol` at each int conversion
        const int32  loopFrames = NOTSA_FTOL(int32, ((x87d)wi->m_fAnimLoopEnd - (x87d)wi->m_fAnimLoopStart) * 900.0f);
        const x87d x          = X87R(((x87d)20.0 - (x87d)loopFrames) * 0.0125); // 0x872C88 (double 0.0125, not `/ 80.f`)
        const x87d t          = (0.0 > x) ? (x87d)0.0 : ((1.0 < x) ? (x87d)1.0 : x); // NaN passes through
        const uint8  shakeFreq  = (uint8)NOTSA_FTOL(int32, t * (x87d)80.0 + (x87d)130.0); // 130 + 80t, low byte of the _ftol result
        CPad::GetPad(owner->GetPadNumber())->StartShake(
            (int16)NOTSA_FTOL(int32, (x87d)CTimer::GetTimeStep() * 20000.0f / (x87d)(int32)shakeFreq), // fidiv
            shakeFreq,
            0
        );
    }

    return true;
}

// 0x742300
bool CWeapon::Fire(CEntity* firedBy, CVector* startPosn, CVector* barrelPosn, CEntity* targetEnt, CVector* targetPosn, CVector* altPosn) {
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog190Fire(firedBy, "weapon.fire.in", false); // BOOTLOG190 (log only)
    notsa::rr::BootLog114Row("fire.in", firedBy, targetEnt, "start,barrel,target,hasStart,hasBarrel,hasTarget,type,state,clip",
        { startPosn ? startPosn->x : 0.f, startPosn ? startPosn->y : 0.f, startPosn ? startPosn->z : 0.f, barrelPosn ? barrelPosn->x : 0.f, barrelPosn ? barrelPosn->y : 0.f, barrelPosn ? barrelPosn->z : 0.f,
          targetPosn ? targetPosn->x : 0.f, targetPosn ? targetPosn->y : 0.f, targetPosn ? targetPosn->z : 0.f, startPosn ? 1.f : 0.f, barrelPosn ? 1.f : 0.f, targetPosn ? 1.f : 0.f, (float)m_Type, (float)m_State, (float)m_AmmoInClip }, true);
#endif
    const auto firedByPed = firedBy && firedBy->GetIsTypePed()
        ? firedBy->AsPed()
        : nullptr;
    const auto wi = &GetWeaponInfo(firedByPed);

    // 0x742300..0x7423CD: with no start position the exe keeps TWO vectors: the local point (0, 0, 0.6) stays the shot origin (ebx = [esp+0x18]) and only the transformed copy
    // ([esp+0x24]) becomes the start position (the old port transformed the one `point` that was also the shot origin)
    CVector point{ 0.f, 0.f, 0.6f };
    CVector worldPoint;

    CVector* shotOrigin = barrelPosn;
    if (!startPosn) {
        worldPoint = firedBy->GetMatrix().TransformPoint(point);
        startPosn  = &worldPoint;
        shotOrigin = &point;
    }
    const auto fxPos = startPosn;

    if (m_IsFirstPersonWeaponModeSelected) {
        const auto r = 0.15f;

        // 0x7423D4..0x7423F0: the FPATAN heading is unrounded and is multiplied by 57.2957763671875f and 0.017453216f (both branches, also the placement heading)
        const x87d h = X87R(X87R(firedBy->GetHeadingExt() * 57.2957763671875f) * 0.017453216f);
        fxPos->x -= X87R(x87::sin(h) * r);
        fxPos->y += X87R(x87::cos(h) * r);
    }

    switch (m_State) {
    case WEAPONSTATE_READY:
    case WEAPONSTATE_FIRING:
        break;
    default:
        return false;
    }

    if (!m_AmmoInClip) {
        if (!m_TotalAmmo) {
            return false;
        }
        m_AmmoInClip = std::min<uint32>(m_TotalAmmo, GetWeaponInfo(eWeaponSkill::STD).m_nAmmoClip); // 0x742437: GetWeaponInfo(type, STD), not the skill's info
    }

    const auto [hasFired, delayNextShot] = [&]() -> std::pair<bool, bool> {
        switch (m_Type) {
        case WEAPON_GRENADE:
        case WEAPON_TEARGAS:
        case WEAPON_MOLOTOV:
        case WEAPON_REMOTE_SATCHEL_CHARGE: { // 0x74268B
            if (targetPosn) {
                return {
                    FireProjectile( // 0x742705
                        firedBy,
                        *shotOrigin,
                        targetEnt,
                        targetPosn,
                        std::clamp(((firedBy->GetPosition() - *targetPosn).Magnitude() - 10.f) * ExeRecip(10.f), 0.2f, 1.f)
                    ),
                    true
                };
            } else if (firedBy == FindPlayerPed()) { // 0x74271F
                return {
                    FireProjectile(
                        firedBy,
                        *shotOrigin,
                        targetEnt,
                        nullptr,
                        firedBy->AsPed()->GetPlayerData()->m_fAttackButtonCounter * 0.0375f
                    ),
                    true
                };
            }
            return {
                FireProjectile( // 0x74274E
                    firedBy,
                    *shotOrigin,
                    targetEnt,
                    nullptr,
                    0.3f
                ),
                true
            };
        }
        case WEAPON_PISTOL:
        case WEAPON_PISTOL_SILENCED:
        case WEAPON_DESERT_EAGLE:
        case WEAPON_MICRO_UZI:
        case WEAPON_MP5:
        case WEAPON_AK47:
        case WEAPON_M4:
        case WEAPON_TEC9:
        case WEAPON_COUNTRYRIFLE:
        case WEAPON_MINIGUN: { // 0x7424FE
            if (   firedByPed
                && firedByPed->m_nPedType == PED_TYPE_PLAYER1
                && notsa::contains({ MODE_M16_1STPERSON, MODE_HELICANNON_1STPERSON }, (eCamMode)TheCamera.m_PlayerWeaponMode.m_nMode)
            ) {
                return { FireM16_1stPerson(firedByPed), true };
            }
            const auto fired = FireInstantHit(firedBy, startPosn, shotOrigin, targetEnt, targetPosn, altPosn, false, true);
            if (firedByPed) { // 0x74255B
                if (!firedByPed->bInVehicle) {
                    return { fired, false };
                }
                if (const auto t = firedByPed->GetTaskManager().GetActiveTask()) { // 0x742572..0x742599: delay is cleared for the gang drive-by task (the old port had it inverted)
                    return { fired, t->GetTaskType() != TASK_SIMPLE_GANG_DRIVEBY };
                }
            }
            return { fired, true };
        }
        case WEAPON_SHOTGUN:
        case WEAPON_SAWNOFF_SHOTGUN:
        case WEAPON_SPAS12_SHOTGUN:
            return {
                FireInstantHit( // 0x742495
                    firedBy,
                    startPosn,
                    shotOrigin,
                    targetEnt,
                    targetPosn,
                    altPosn,
                    false,
                    true
                ),
                true
            };
        case WEAPON_SNIPERRIFLE: { // 0x7424AC
            if (firedByPed && firedByPed->m_nPedType == PED_TYPE_PLAYER1 && TheCamera.m_PlayerWeaponMode.m_nMode == MODE_SNIPER) {
                return {
                    FireSniper(firedByPed, targetEnt, targetPosn),
                    true
                }; 
            }
            return {
                FireInstantHit(
                    firedBy,
                    startPosn,
                    shotOrigin,
                    targetEnt,
                    targetPosn,
                    nullptr,
                    false,
                    true
                ),
                true
            };
        }
        case WEAPON_RLAUNCHER:
        case WEAPON_RLAUNCHER_HS: { // 0x7425B3
            if (firedByPed) { // 0x7425AC..0x74264A: the target entity wins over the target position; a ped closer than (or at) 8 units refuses to fire unless it is a player
                if (const auto* const tp = targetEnt ? &targetEnt->GetPosition() : targetPosn) {
                    const auto dist = (*tp - firedBy->GetPosition()).Magnitude();
                    if (!(dist > 8.f) && !firedByPed->IsPlayer()) {
                        return { false, true };
                    }
                }
            }
            return {
                FireProjectile(
                    firedBy,
                    *shotOrigin,
                    targetEnt,
                    targetPosn
                ),
                true
            };
        }
        case WEAPON_FLAMETHROWER:
        case WEAPON_SPRAYCAN:
        case WEAPON_EXTINGUISHER:
            return {
                FireAreaEffect(
                    firedBy,
                    *shotOrigin,
                    targetEnt,
                    targetPosn
                ),
                false // 0x74276F: mov byte ptr [esp+0x13], 0
            };
        case WEAPON_DETONATOR: {
            assert(firedByPed);
            CWorld::UseDetonator(firedByPed);
            m_AmmoInClip = m_TotalAmmo  = 1;
            return { true, true };
        }
        case WEAPON_CAMERA:
            return {
                TakePhotograph(firedBy, shotOrigin),
                true
            };
        default:
            NOTSA_UNREACHABLE_RET({});
        }
    }();

    // 0x74279A
    if (hasFired) {
        // 0x7427B3
        const bool isPlayerFiring = firedByPed && m_Type != WEAPON_CAMERA && firedByPed->IsPlayer();
        if (firedByPed) {
            if (m_Type != WEAPON_CAMERA) {
                firedByPed->bFiringWeapon = true;
            }
            firedByPed->GetWeaponAE().AddAudioEvent(AE_WEAPON_FIRE);
            if (isPlayerFiring && targetEnt && targetEnt->GetIsTypePed() && m_Type != WEAPON_PISTOL_SILENCED) {
                firedByPed->Say(CTX_GLOBAL_SHOOT, 200); // 0x74280E
            }
        }

        // 0x74282C
        if (m_Type == WEAPON_REMOTE_SATCHEL_CHARGE) {
            firedByPed->GiveWeapon(WEAPON_DETONATOR, true, true);
            if (firedByPed->GetWeapon(WEAPON_REMOTE_SATCHEL_CHARGE).m_TotalAmmo <= 1) {
                firedByPed->GetWeapon(WEAPON_DETONATOR).m_State = eWeaponState::WEAPONSTATE_READY;
                firedByPed->SetCurrentWeapon(WEAPON_DETONATOR);
            }
        }

        //> 0x74286D - Increase stats
        if (isPlayerFiring) {
            switch (m_Type)
            {
            case WEAPON_GRENADE:
            case WEAPON_MOLOTOV:
            case WEAPON_ROCKET:
            case WEAPON_RLAUNCHER:
            case WEAPON_RLAUNCHER_HS:
            case WEAPON_REMOTE_SATCHEL_CHARGE:
            case WEAPON_DETONATOR:
                CStats::IncrementStat(STAT_KGS_OF_EXPLOSIVES_USED);
                break;
            case WEAPON_PISTOL:
            case WEAPON_PISTOL_SILENCED:
            case WEAPON_DESERT_EAGLE:
            case WEAPON_SHOTGUN:
            case WEAPON_SAWNOFF_SHOTGUN:
            case WEAPON_SPAS12_SHOTGUN:
            case WEAPON_MICRO_UZI:
            case WEAPON_MP5:
            case WEAPON_AK47:
            case WEAPON_M4:
            case WEAPON_TEC9:
            case WEAPON_COUNTRYRIFLE:
            case WEAPON_SNIPERRIFLE:
            case WEAPON_MINIGUN:
                CStats::IncrementStat(STAT_BULLETS_FIRED);
                break;
            default:
                break;
            }
        }

        // 0x7428A6
        if (!CCheat::IsActive(CHEAT_INFINITE_AMMO)) {
            if (m_AmmoInClip) {
                m_AmmoInClip--;
            }
            if (m_TotalAmmo > 0) {
                if (isPlayerFiring
                        ? m_Type == WEAPON_DETONATOR || CStats::GetPercentageProgress() < 100.f
                        : m_TotalAmmo < 25'000
                ) {
                    m_TotalAmmo--;    
                }
            }
        }

        m_State = WEAPONSTATE_FIRING;

        if (!m_AmmoInClip) { // 0x7428FB
            if (m_TotalAmmo) {
                m_State = WEAPONSTATE_RELOADING;
                m_TimeForNextShotMs = s_DebugSettings.NoShotDelay
                    ? 0
                    : firedBy == FindPlayerPed() && FindPlayerInfo().m_bFastReload
                        ? wi->GetWeaponReloadTime() / 4
                        : wi->GetWeaponReloadTime();
                m_TimeForNextShotMs += CTimer::GetTimeInMS();
            } else if (TheCamera.GetActiveCam().m_nMode == MODE_CAMERA) {
                CPad::GetPad()->Clear(false, true);
            }
            return true;
        }

        m_TimeForNextShotMs = s_DebugSettings.NoShotDelay
            ? 0
            : delayNextShot
                ? m_Type == WEAPON_CAMERA
                    ? 1100
                    : NOTSA_FTOL(uint32, (wi->m_fAnimLoopEnd - wi->m_fAnimLoopStart) * 900.f)
                : 0;
        m_TimeForNextShotMs += CTimer::GetTimeInMS();
    }
    // 0x7429F2
    if (m_Type == WEAPON_UNARMED || m_Type == WEAPON_BASEBALLBAT) {
        return true;
    }
    return hasFired;
}

CWeaponInfo& CWeapon::GetWeaponInfo(CPed* owner) const {
    return GetWeaponInfo(owner ? owner->GetWeaponSkill(GetType()) : eWeaponSkill::STD);
}

CWeaponInfo& CWeapon::GetWeaponInfo(eWeaponSkill skill) const {
    return *CWeaponInfo::GetWeaponInfo(GetType(), skill);
}

// 0x73AF00
void FireOneInstantHitRound(const CVector& startPoint, const CVector& endPoint, int32 intensity) {
    CPointLights::AddLight(
        PLTYPE_POINTLIGHT,
        startPoint,
        CVector{0.f, 0.f, 0.f},
        3.f,
        0.25f,
        0.22f,
        0.0f
    );

    CColPoint hitCP;
    CEntity* hitEntity;
    CWorld::ProcessLineOfSight(
        startPoint,
        endPoint,
        hitCP,
        hitEntity,
        true,
        true,
        true,
        true,
        true,
        true,
        false,
        false
    );

    CBulletTraces::AddTrace(
        startPoint,
        hitEntity ? hitCP.m_vecPoint : endPoint,
        0.02f,
        750,
        150
    );

    if (hitEntity) {
        switch (hitEntity->GetType()) {
        case ENTITY_TYPE_PED: {
            const auto hitPed = hitEntity->AsPed();

            if (!notsa::contains({ PEDSTATE_DIE, PEDSTATE_DEAD }, hitPed->GetPedState())) {
                const auto pedHitDir = hitPed->GetLocalDirection(startPoint - hitPed->GetPosition2D());
                const auto assoc = CAnimManager::AddAnimation(
                    hitPed->GetRpClump(),
                    ANIM_GROUP_DEFAULT,
                    std::to_array({ANIM_ID_SHOT_PARTIAL, ANIM_ID_SHOT_LEFTP, ANIM_ID_SHOT_PARTIAL_B, ANIM_ID_SHOT_RIGHTP})[pedHitDir]
                );
                assoc->m_BlendAmount = 0.f; // 0x73B042: mov [eax+0x18], 0 / mov [eax+0x1c], 8.0f
                assoc->m_BlendDelta  = 8.f;
                CWeapon::GenerateDamageEvent(
                    hitPed,
                    nullptr,
                    WEAPON_UZI_DRIVEBY,
                    intensity,
                    (ePedPieceTypes)hitCP.m_nPieceTypeB,
                    pedHitDir
                );
            }
            break;
        }
        case ENTITY_TYPE_VEHICLE: {
            const auto hitVeh = hitEntity->AsVehicle();

            hitVeh->InflictDamage(
                nullptr,
                WEAPON_MICRO_UZI,
                (float)intensity,
                CVector{0.f, 0.f, 0.f}
            );
            break;
        }
        }

        const auto dir = (endPoint - startPoint).Normalized();
        const float angleOfIncidenceCos = (dir.z * hitCP.m_vecNormal.z + dir.y * hitCP.m_vecNormal.y) + dir.x * hitCP.m_vecNormal.x; // 0x73B0CC: (z, y, x) sum order
        if (angleOfIncidenceCos < 0.f) {
            AudioEngine.ReportBulletHit(
                hitEntity,
                hitCP.m_nSurfaceTypeB,
                hitCP.m_vecPoint,
                (float)(x87::asin(-angleOfIncidenceCos) * 57.2957763671875f) // 0x73B0F0: multiplied by the float constant 0x859878 (not 180 / PI); really should've used `acos + PI / 2` here to make this cleaner
            );
        }
    } else { // no hit entity
        float waterZ;
        if (CWaterLevel::GetWaterLevel(endPoint.x, endPoint.y, endPoint.z + 10.f, waterZ, true, nullptr)) {
            AudioEngine.ReportBulletHit(
                nullptr,
                SURFACE_WATER_SHALLOW,
                {endPoint.x, endPoint.y, waterZ},
                0.f
            );
        }
    }
}

float CWeapon::GetWeaponRange(CPed* owner, CEntity* target) const noexcept {
    const auto r = GetWeaponInfo(owner).m_fTargetRange;
    if (target) {
        return r * TargetWeaponRangeMultiplier(target, owner);
    }
    return r;
}
