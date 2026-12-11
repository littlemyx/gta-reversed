#include "StdInc.h"

#include "TaskSimplePlayerOnFoot.h"

#include "TaskSimpleUseGun.h"
#include "TaskSimpleThrowProjectile.h"

#include "TaskComplexJump.h"
#include "TaskComplexUseGoggles.h"
#include "TaskSimpleStealthKill.h"
#include "Ragdoll/IKChainManager.h"
#include "TaskSimpleHoldEntity.h"
#include "TaskSimpleFight.h"
#include "TaskSimpleDuck.h"
#include "WeaponInfo.h"
#include "GameLogic.h"

NOTSA_GLOBAL(gLastRandomNumberForIdleAnimationID, 0x8D2FEC, (int32), { -1 });
NOTSA_GLOBAL(gLastTouchTimeDelta, 0xC19664, (uint32), {});
NOTSA_GLOBAL(gDuckAnimBlendData, 0x8D2FF0, (float), { 4.0f }); // 4.0f
NOTSA_GLOBAL(gbUnknown_8D2FE8, 0x8D2FE8, (bool), { true });     // default value true; also always true

void CTaskSimplePlayerOnFoot::InjectHooks() {
    RH_ScopedVirtualClass(CTaskSimplePlayerOnFoot, 0x8708ec, 9);
    RH_ScopedCategory("Tasks/TaskTypes");

    RH_ScopedInstall(Constructor, 0x685750);
    RH_ScopedInstall(Destructor, 0x6857D0);

    RH_ScopedInstall(PlayerControlZeldaWeapon, 0x687C20);
    RH_ScopedInstall(PlayerControlDucked, 0x687F30);

    RH_ScopedInstall(ProcessPlayerWeapon, 0x6859A0);
    RH_ScopedInstall(PlayIdleAnimations, 0x6872C0);
    RH_ScopedInstall(PlayerControlFighter, 0x687530);
    RH_ScopedInstall(PlayerControlZelda, 0x6883D0);

    RH_ScopedVMTInstall(Clone, 0x68AFF0);
    RH_ScopedVMTInstall(GetTaskType, 0x6857C0);
    RH_ScopedVMTInstall(MakeAbortable, 0x6857E0);
    RH_ScopedVMTInstall(ProcessPed, 0x688810);
}

// 0x685750
CTaskSimplePlayerOnFoot::CTaskSimplePlayerOnFoot() : CTaskSimple() {
    m_PlayerIdlesAnimBlockId = CAnimManager::GetAnimationBlockIndex("playidles");
    dword_14 = 0;
    m_nTimer = 0;
    m_pLookingAtEntity = nullptr;
    m_nFrameCounter = CTimer::GetFrameCounter();
}

// 0x6857E0
bool CTaskSimplePlayerOnFoot::MakeAbortable(CPed* ped, eAbortPriority priority, const CEvent* event) {
    auto eventDamage = static_cast<const CEventDamage*>(event);
    bool abortable = false;
    if (priority == ABORT_PRIORITY_IMMEDIATE) {
        ped->GetPlayerData()->m_fMoveBlendRatio = 0.0f;
        CAnimManager::BlendAnimation(ped->GetRpClump(), ped->m_nAnimGroup, ANIM_ID_IDLE, 1000.0f);
        abortable = true;
    }
    else if (priority == ABORT_PRIORITY_URGENT) {
        if (!ped->GetTaskManager().GetTaskSecondary(TASK_SECONDARY_ATTACK)) {
            abortable = true;
        } else {
            if (event) {
                if (event->GetEventPriority() < 61)
                    return false;
                if (event->GetEventType() == EVENT_DAMAGE) {
                    auto secondary = ped->GetTaskManager().GetTaskSecondary(TASK_SECONDARY_ATTACK);
                    if (secondary->GetTaskType() == TASK_SIMPLE_THROW_PROJECTILE || eventDamage->m_bFallDown) {
                        ped->GetTaskManager().GetTaskSecondary(TASK_SECONDARY_ATTACK)->MakeAbortable(ped, ABORT_PRIORITY_URGENT, event);
                    }
                    abortable = true;
                }
            }
            if (!abortable) {
                if (!ped->GetTaskManager().GetTaskSecondary(TASK_SECONDARY_ATTACK)) {
                    abortable = true;
                } else {
                    abortable = ped->GetTaskManager().GetTaskSecondary(TASK_SECONDARY_ATTACK)->MakeAbortable(ped, ABORT_PRIORITY_URGENT, event);
                }
            }
        }
    }
    if (abortable) {
        if ((ped->m_pTargetedObject || (ped->GetPlayerData()->m_nPlayerFlags & 8) != 0 || TheCamera.Using1stPersonWeaponMode()) && event &&
            (event->GetEventType() == EVENT_DAMAGE || event->GetEventType() == EVENT_IN_WATER)) {
            if (event->GetEventType() != EVENT_DAMAGE || eventDamage->m_damageResponse.m_bHealthZero && eventDamage->m_bAddToEventGroup ||
                !ped->m_pAttachedTo && (eventDamage->m_bFallDown || eventDamage->m_weaponType > WEAPON_LAST_WEAPON && eventDamage->m_weaponType != WEAPON_UZI_DRIVEBY)) {
                TheCamera.ClearPlayerWeaponMode();
                CWeaponEffects::ClearCrossHair(ped->m_nPedType);
                CEntity::ClearReference(ped->m_pTargetedObject);
            }
        }
    }
    return abortable;
}

// 0x688810
bool CTaskSimplePlayerOnFoot::ProcessPed(CPed* ped) {
    auto player = static_cast<CPlayerPed*>(ped);

    if (player->GetPadFromPlayer()) {
        CPedIntelligence* intelligence = player->GetIntelligence();
        bool bPedMoving = player->m_nMoveState >= PEDMOVE_WALK;
        if (player->GetActiveWeapon().m_Type == WEAPON_CHAINSAW) {
            if (const auto fightingTask = intelligence->GetTaskFighting()) {
                if (fightingTask->m_nCurrentMove == FIGHT_ATTACK_FIGHTIDLE) {
                    bPedMoving = true;
                }
            }
        }
        player->SetMoveState(PEDMOVE_STILL);
        if (player->bIsDucking) {
            PlayerControlDucked(player);
        } else if (!intelligence->GetTaskFighting() || bPedMoving) {
            CTaskSimpleUseGun* simpleTaskUseGun = intelligence->GetTaskUseGun();
            if (simpleTaskUseGun && simpleTaskUseGun->m_WeaponInfo && !simpleTaskUseGun->m_WeaponInfo->flags.bAimWithArm) {
                PlayerControlZeldaWeapon(player);
            } else {
                PlayerControlZelda(player, false);
            }
        } else {
            PlayerControlFighter(player);
        }

        ProcessPlayerWeapon(player);
    }

    m_nFrameCounter = CTimer::GetFrameCounter();
    return false;
}

// 0x6859A0
void CTaskSimplePlayerOnFoot::ProcessPlayerWeapon(CPlayerPed* player) {
    CPlayerPedData* playerData = player->GetPlayerData();
    CPedIntelligence* intelligence = player->GetIntelligence();
    CTaskManager* taskManager = &player->GetTaskManager();
    CPad* pad = player->GetPadFromPlayer();

    eWeaponType weaponType = player->GetActiveWeapon().m_Type;
    eWeaponSkill weaponSkill = player->GetWeaponSkill();
    CWeaponInfo* weaponInfo = CWeaponInfo::GetWeaponInfo(weaponType, weaponSkill);

    if (playerData->m_bHaveTargetSelected && !player->m_pTargetedObject) {
        TheCamera.ClearPlayerWeaponMode();
        CWeaponEffects::ClearCrossHair(player->m_nPedType);
    }

    player->m_nWeaponAccuracy = weaponInfo->flags.bCanAim ? 95 : 100;

    if (pad->WeaponJustDown(player) && (player->m_pTargetedObject || CCamera::m_bUseMouse3rdPerson && player->m_p3rdPersonMouseTarget)) {
        player->PlayerHasJustAttackedSomeone();
    }

    if (player->m_pFire || !weaponInfo->flags.b1stPerson) {
        if (!pad->GetTarget() && weaponType == WEAPON_RLAUNCHER_HS) {
            playerData->m_nFireHSMissilePressedTime = 0;
            playerData->m_LastHSMissileTarget = nullptr;
        }
    } else {
        if (pad->GetEnterTargeting() || TheCamera.m_bJustJumpedOutOf1stPersonBecauseOfTarget || pad->GetTarget() && m_nFrameCounter < (CTimer::GetFrameCounter() - 1)) {
            auto weaponMode = eCamMode::MODE_NONE;
            switch (weaponType) {
            case WEAPON_RLAUNCHER: {
                weaponMode = MODE_ROCKETLAUNCHER;
                break;
            }
            case WEAPON_RLAUNCHER_HS: {
                playerData->m_nFireHSMissilePressedTime = CTimer::GetTimeInMS();
                playerData->m_LastHSMissileTarget = nullptr;
                weaponMode = MODE_ROCKETLAUNCHER_HS;
                break;
            }
            case WEAPON_SNIPERRIFLE: {
                weaponMode = MODE_SNIPER;
                break;
            }
            case WEAPON_CAMERA: {
                weaponMode = MODE_CAMERA;
                break;
            }
            default: {
                weaponMode = MODE_M16_1STPERSON;
                break;
            }
            }
            TheCamera.SetNewPlayerWeaponMode(weaponMode, 0, 0);
            player->SetPedState(PEDSTATE_SNIPER_MODE);
            return;
        }

        if (!TheCamera.Using1stPersonWeaponMode()) {
            weaponType = player->GetActiveWeapon().m_Type;
            if (weaponType == WEAPON_RLAUNCHER || weaponType == WEAPON_RLAUNCHER_HS || weaponType == WEAPON_SNIPERRIFLE || weaponType == WEAPON_CAMERA) {
                CTaskSimpleUseGun* simpleTaskUseGun = intelligence->GetTaskUseGun();
                if (simpleTaskUseGun) {
                    simpleTaskUseGun->PlayerPassiveControlGun();
                }
                player->GetPlayerData()->m_bHaveTargetSelected = 0;
                return;
            }
        }
    }

    bool handleFighting = false;
    CTaskSimpleUseGun* newSimpleUseGunTask = nullptr;
    if (weaponInfo->m_nWeaponFire == WEAPON_FIRE_MELEE) {
        int32 fightCommand = 0;
        bool executeMeleeAttack = false;
        if (!player->m_pTargetedObject && !pad->GetTarget() && !taskManager->GetTaskSecondary(TASK_SECONDARY_ATTACK)) {
            if (pad->MeleeAttackJustDown(false)) {
                fightCommand = 11;
            }

            CAnimBlendAssociation* animAssoc = RpAnimBlendClumpGetAssociation(player->GetRpClump(), ANIM_ID_KILL_PARTIAL);
            if (animAssoc) {
                animAssoc->m_BlendAmount = -2.0f;
            }

            if (fightCommand == 0) {
                handleFighting = true;
            } // fightCommand cannot be 19 here, so we don't need the code here.
            else if (fightCommand == 19) {
                // Just in case, if this executes somehow, then we probably need to add the code.
                // But It won't.
                assert(fightCommand != 19);
                // LAB_00685c62:
            } else {
                executeMeleeAttack = true;
            }
        } else {
            CPed* targetEntity = nullptr;
            if (!player->m_pTargetedObject) {
                if (CCamera::m_bUseMouse3rdPerson && player->m_p3rdPersonMouseTarget) {
                    targetEntity = player->m_p3rdPersonMouseTarget;
                }
            } else {
                if (player->m_pTargetedObject->GetIsTypePed()) {
                    targetEntity = reinterpret_cast<CPed*>(player->m_pTargetedObject);
                }
            }

            CAnimBlendAssociation* animAssociation = nullptr;
            AssocGroupId animGroupID = weaponInfo->m_eAnimGroup;
            if (targetEntity && pad->GetTarget() && playerData->m_fMoveBlendRatio < 1.9f && player->m_nMoveState != PEDMOVE_SPRINT &&
                !taskManager->GetTaskSecondary(TASK_SECONDARY_ATTACK) && animGroupID != ANIM_GROUP_DEFAULT && CAnimManager::GetAnimationBlock(animGroupID) &&
                CAnimManager::GetAnimationBlock(animGroupID)->IsLoaded && intelligence->TestForStealthKill(targetEntity, false)) {
                if (player->bIsDucking) {
                    CTaskSimpleDuck* duckTask = intelligence->GetTaskDuck(true);
                    if (duckTask && duckTask->IsTaskInUseByOtherTasks()) {
                        animAssociation = RpAnimBlendClumpGetFirstAssociation(player->GetRpClump());
                    } else {
                        animAssociation = CAnimManager::BlendAnimation(player->GetRpClump(), weaponInfo->m_eAnimGroup, ANIM_ID_KILL_PARTIAL, 8.0f);
                    }
                } else {
                    animAssociation = CAnimManager::BlendAnimation(player->GetRpClump(), weaponInfo->m_eAnimGroup, ANIM_ID_KILL_PARTIAL, 8.0f);
                }
            } else {
                animAssociation = RpAnimBlendClumpGetAssociation(player->GetRpClump(), ANIM_ID_KILL_PARTIAL);
                if (animAssociation) {
                    animAssociation->m_BlendAmount = -2.0f;
                }
            }

            bool bCheckButtonCircleStateOnly = false;
            if (player->m_pTargetedObject || pad->GetTarget()) {
                bCheckButtonCircleStateOnly = true;
            }
            uint8 meleeAttackJustDown = pad->MeleeAttackJustDown(bCheckButtonCircleStateOnly);
            if (meleeAttackJustDown && animAssociation && animAssociation->m_BlendAmount > 0.5f && targetEntity && intelligence->TestForStealthKill(targetEntity, true)) {
                auto* pTaskSimpleStealthKill = new CTaskSimpleStealthKill(true, targetEntity, weaponInfo->m_eAnimGroup);
                taskManager->SetTask(pTaskSimpleStealthKill, TASK_PRIMARY_PRIMARY, false);

                eWeaponType activeWeaponType = player->GetActiveWeapon().m_Type;
                CPedDamageResponseCalculator damageCalculator(player, 0.0f, activeWeaponType, PED_PIECE_TORSO, false);
                CEventDamage eventDamage(player, CTimer::GetTimeInMS(), activeWeaponType, PED_PIECE_TORSO, 0, false, targetEntity->bInVehicle);
                if (eventDamage.AffectsPed(targetEntity)) {
                    damageCalculator.ComputeDamageResponse(targetEntity, eventDamage.m_damageResponse, false);
                    targetEntity->GetEventGroup().Add(&eventDamage, false);
                    CCrime::ReportCrime(eCrimeType::CRIME_STAB_PED, targetEntity, player);
                    player->GetWeaponAE().AddAudioEvent(AE_WEAPON_STEALTH_KILL);
                }
                player->ClearWeaponTarget();
            } else {
                switch (meleeAttackJustDown) {
                case 1: {
                    fightCommand = 11;
                    break;
                }
                case 4: {
                    if (!CWeaponInfo::GetWeaponInfo(player->GetActiveWeapon().m_Type, eWeaponSkill::STD)->flags.bHeavy) {
                        fightCommand = 12;
                    } else {
                        fightCommand = 11;
                    }
                    break;
                }
                case 3: {
                    fightCommand = 2;
                    break;
                }
                default: {
                    if (pad->GetMeleeAttack(false) && player->GetActiveWeapon().m_Type == WEAPON_CHAINSAW && taskManager->GetTaskSecondary(TASK_SECONDARY_ATTACK)) {
                        fightCommand = 11;
                    } else {
                        handleFighting = true;
                    }
                }
                };
                if (!handleFighting)
                    executeMeleeAttack = true;
            }
        }

        if (executeMeleeAttack) {
            if (taskManager->GetTaskSecondary(TASK_SECONDARY_ATTACK)) {
                if (auto taskSimpleFight = intelligence->GetTaskFighting())
                    taskSimpleFight->ControlFight(player->m_pTargetedObject, fightCommand);
            } else {
                auto taskSimpleFight = new CTaskSimpleFight(player->m_pTargetedObject, fightCommand, 2000u);
                taskManager->SetTaskSecondary(taskSimpleFight, TASK_SECONDARY_ATTACK);
            }
        }
    } else {
        if (weaponInfo->m_nWeaponFire == WEAPON_FIRE_USE) {
            if (pad->WeaponJustDown(nullptr)) {
                uint8 activeWeaponSlot = player->m_nActiveWeaponSlot;
                weaponType = player->m_aWeapons[activeWeaponSlot].m_Type;
                CWeapon* playerWeapon = &player->m_aWeapons[activeWeaponSlot];
                if (weaponType == WEAPON_DETONATOR) {
                    playerWeapon->Fire(player, &player->GetPosition(), &player->GetPosition(), nullptr, nullptr, nullptr);
                } else if (weaponType > WEAPON_CAMERA && weaponType <= WEAPON_INFRARED && !taskManager->GetTaskPrimary(TASK_PRIMARY_PRIMARY)) {
                    auto* pCTaskComplexUseGoggles = new CTaskComplexUseGoggles();
                    taskManager->SetTask(pCTaskComplexUseGoggles, TASK_PRIMARY_PRIMARY, false);
                    player->GetPlayerData()->m_bDontAllowWeaponChange = true;
                }
            }
        } else {
            if (!pad->GetWeapon(player)) {
                if (intelligence->GetTaskThrow()) {
                    auto pTaskSimpleThrowProjectile = static_cast<CTaskSimpleThrowProjectile*>(taskManager->GetTaskSecondary(TASK_SECONDARY_ATTACK));
                    pTaskSimpleThrowProjectile->ControlThrow(true, nullptr, nullptr);
                }
            } else {
                uint32 nWeaponFire = weaponInfo->m_nWeaponFire;
                if (player->m_nMoveState != PEDMOVE_SPRINT && playerData->m_nChosenWeapon == player->m_nActiveWeaponSlot && (nWeaponFire - 1) < 4) {
                    switch (nWeaponFire) {
                    case WEAPON_FIRE_INSTANT_HIT:
                    case WEAPON_FIRE_AREA_EFFECT: {
                        CEntity* targetedObject = player->m_pTargetedObject;
                        const auto gunCmd = [&]() -> std::optional<eGunCommand> {
                            if (CTaskSimpleUseGun::RequirePistolWhip(player, targetedObject)) {
                                return eGunCommand::PISTOLWHIP;
                            }
                            if (player->GetActiveWeapon().m_State == 2) {
                                // exe 0x6862FE-0x686327: reloading (state 2) with no target button, no target and no free aim skips the whole case
                                if (!pad->GetTarget() && !targetedObject && !playerData->m_bFreeAiming) {
                                    return std::nullopt;
                                }
                                return eGunCommand::AIM;
                            }
                            return eGunCommand::FIRE;
                        }();
                        if (!gunCmd) {
                            break;
                        }
                        CTask* secondaryTask = taskManager->GetTaskSecondary(TASK_SECONDARY_ATTACK);
                        if (secondaryTask) {
                            if (secondaryTask->GetTaskType() == TASK_SIMPLE_USE_GUN) {
                                CTaskSimpleUseGun* taskUseGun = intelligence->GetTaskUseGun();
                                if (taskUseGun) {
                                    taskUseGun->ControlGun(player, targetedObject, *gunCmd);
                                }
                            } else {
                                secondaryTask->MakeAbortable(player);
                            }
                        } else {
                            auto* taskUseGun = new CTaskSimpleUseGun(targetedObject, CVector(0.0f, 0.0f, 0.f), *gunCmd, 1, false);
                            taskManager->SetTaskSecondary(taskUseGun, TASK_SECONDARY_ATTACK);
                            player->GetPlayerData()->m_fAttackButtonCounter = 0;
                        }
                        if (!pad->GetTarget()) {
                            if (player->GetActiveWeapon().m_Type == WEAPON_EXTINGUISHER) {
                                playerData->m_fLookPitch = -CWeapon::ms_fExtinguisherAimAngle;
                            } else {
                                playerData->m_fLookPitch = 0.0f;
                            }
                        }
                        break;
                    }
                    case WEAPON_FIRE_PROJECTILE: {
                        uint8 activeWeaponSlot = player->m_nActiveWeaponSlot;
                        CWeapon* activeWeapon = &player->m_aWeapons[activeWeaponSlot];
                        if (activeWeapon->m_Type == WEAPON_RLAUNCHER || activeWeapon->m_Type == WEAPON_RLAUNCHER_HS) {
                            const auto gunCmd = activeWeapon->m_State == WEAPONSTATE_RELOADING
                                ? eGunCommand::AIM
                                : eGunCommand::FIRE;
                            CTask* secondaryTask = taskManager->GetTaskSecondary(TASK_SECONDARY_ATTACK);
                            if (secondaryTask) {
                                if (secondaryTask->GetTaskType() == TASK_SIMPLE_USE_GUN) {
                                    if (intelligence->GetTaskUseGun()) {
                                        auto* taskUseGun = static_cast<CTaskSimpleUseGun*>(secondaryTask);
                                        taskUseGun->ControlGun(player, player->m_pTargetedObject, gunCmd);
                                    }
                                } else {
                                    taskManager->GetTaskSecondary(TASK_SECONDARY_ATTACK)->MakeAbortable(player);
                                }
                            } else {
                                auto* taskUseGun = new CTaskSimpleUseGun(player->m_pTargetedObject, CVector(0.0f, 0.0f, 0.0f), gunCmd, 1, false);
                                taskManager->SetTaskSecondary(taskUseGun, TASK_SECONDARY_ATTACK);
                            }
                        } else {
                            if (taskManager->GetTaskSecondary(TASK_SECONDARY_ATTACK) || !pad->WeaponJustDown(player)) {
                                CTask* secondaryTask = taskManager->GetTaskSecondary(TASK_SECONDARY_ATTACK);
                                if (secondaryTask && secondaryTask->GetTaskType() != TASK_SIMPLE_THROW_PROJECTILE) {
                                    secondaryTask->MakeAbortable(player);
                                } else if (intelligence->GetTaskThrow()) {
                                    auto pTaskSimpleThrowProjectile = static_cast<CTaskSimpleThrowProjectile*>(secondaryTask);
                                    pTaskSimpleThrowProjectile->ControlThrow(pad->WeaponJustDown(player), nullptr, nullptr);
                                }
                            } else {
                                auto* pTaskSimpleThrowProjectile = new CTaskSimpleThrowProjectile(nullptr, CVector(0.0f, 0.0f, 0.0f));
                                taskManager->SetTaskSecondary(pTaskSimpleThrowProjectile, TASK_SECONDARY_ATTACK);
                            }
                        }
                        break;
                    }
                    case WEAPON_FIRE_CAMERA: {
                        uint8 activeWeaponSlot = player->m_nActiveWeaponSlot;
                        CWeapon* activeWeapon = &player->m_aWeapons[activeWeaponSlot];
                        if (CCamera::GetActiveCamera().m_nMode == MODE_CAMERA && CTimer::GetTimeInMS() > activeWeapon->m_TimeForNextShotMs) {
                            CVector firingPoint(0.0f, 0.0f, 0.6f);
                            CVector outputFiringPoint = player->m_matrix->TransformPoint(firingPoint);
                            activeWeapon->Fire(player, &outputFiringPoint, nullptr, nullptr, nullptr, nullptr);
                        }
                        break;
                    }
                    };
                }
            }
        }
    }

    if (handleFighting) {
        if (intelligence->GetTaskFighting()) {
            auto taskSimpleFight = static_cast<CTaskSimpleFight*>(taskManager->GetTaskSecondary(TASK_SECONDARY_ATTACK));
            if (player->m_nMoveState == PEDMOVE_STILL && pad->GetSprint()) {
                taskSimpleFight->ControlFight(player->m_pTargetedObject, 15);
            } else {
                if (playerData->m_nChosenWeapon == player->m_nActiveWeaponSlot)
                    taskSimpleFight->ControlFight(player->m_pTargetedObject, 0);
                else
                    taskSimpleFight->ControlFight(player->m_pTargetedObject, 1);
            }
        }
    }
    CVector firingPoint(0.0f, 0.0f, 0.0f);
    CVector upVector(0.0f, 0.0f, 0.0f);

    if (player->GetActiveWeapon().m_State == WEAPONSTATE_RELOADING && weaponInfo->flags.bReload) {
        if (!intelligence->GetTaskUseGun()) {
            AssocGroupId animGroupId = weaponInfo->m_eAnimGroup;
            AnimationId crouchReloadAnimID = weaponInfo->flags.bReload ? ANIM_ID_RELOAD : ANIM_ID_WALK;
            if (!player->bIsDucking) {
                if (!RpAnimBlendClumpGetAssociation(player->GetRpClump(), crouchReloadAnimID)) {
                    CAnimManager::BlendAnimation(player->GetRpClump(), animGroupId, crouchReloadAnimID, 4.0f);
                }
            } else {
                auto duckTask = (CTaskSimpleDuck*)intelligence->GetTaskDuck(true);
                if (weaponInfo->GetCrouchReloadAnimationID() && gbUnknown_8D2FE8 && duckTask) {
                    if (!duckTask->IsTaskInUseByOtherTasks()) {
                        crouchReloadAnimID = weaponInfo->GetCrouchReloadAnimationID();
                        if (!RpAnimBlendClumpGetAssociation(player->GetRpClump(), crouchReloadAnimID)) {
                            crouchReloadAnimID = weaponInfo->GetCrouchReloadAnimationID();
                            CAnimManager::BlendAnimation(player->GetRpClump(), animGroupId, crouchReloadAnimID, 4.0f);
                        }
                    }
                }
            }
        } else {
            auto taskUseGun = (CTaskSimpleUseGun*)taskManager->GetTaskSecondary(TASK_SECONDARY_ATTACK);
            taskUseGun->ControlGun(player, player->m_pTargetedObject, eGunCommand::RELOAD);
        }
    }

    bool lookAtTarget = false;
    int32 fightCommand = 0;
    if (!pad->GetTarget() || player->GetPlayerData()->m_nChosenWeapon != player->m_nActiveWeaponSlot || player->m_nMoveState == PEDMOVE_SPRINT && weaponInfo->m_nWeaponFire ||
        TheCamera.Using1stPersonWeaponMode()) {
        if (!pad->GetTarget() && !player->m_pAttachedTo || player->GetPlayerData()->m_nChosenWeapon != player->m_nActiveWeaponSlot || player->m_nMoveState == PEDMOVE_SPRINT ||
            !TheCamera.Using1stPersonWeaponMode()) {
            if ((player->m_pTargetedObject || player->GetPlayerData()->m_bFreeAiming) && intelligence->GetTaskFighting()) {
                if (playerData->m_vecFightMovement.y >= -0.5) {
                    fightCommand = 15;
                } else {
                    fightCommand = 16;
                }
                CTaskSimpleFight* taskSimpleFight = intelligence->GetTaskFighting();
                taskSimpleFight->ControlFight(nullptr, fightCommand);
            }
            if (intelligence->GetTaskUseGun()) {
                if (pad->GetWeapon(nullptr) || (float)pad->GetPedWalkUpDown() <= 50.0f && (float)pad->GetPedWalkUpDown() >= -50.0f && (float)pad->GetPedWalkLeftRight() <= 50.0f &&
                                                   (float)pad->GetPedWalkLeftRight() >= -50.0f) {
                    CTaskSimpleUseGun* taskUseGun = intelligence->GetTaskUseGun();
                    taskUseGun->PlayerPassiveControlGun();
                } else {
                    CTaskSimpleUseGun* taskUseGun = intelligence->GetTaskUseGun();
                    taskUseGun->ControlGun(player, player->m_pTargetedObject, eGunCommand::END_NOW);
                }

                CCam* camera = &CCamera::GetActiveCamera();
                if (!weaponInfo->flags.bAimWithArm && camera->m_nMode == MODE_FOLLOWPED) {
                    player->m_fAimingRotation = x87::atan2(-camera->m_vecFront.x, camera->m_vecFront.y);
                }
                if (player->m_pTargetedObject || playerData->m_bFreeAiming) {
                    CTaskSimpleUseGun* taskUseGun = intelligence->GetTaskUseGun();
                    taskUseGun->AbortIK(player);
                }
            }
            if (player->m_pTargetedObject) {
                player->ClearWeaponTarget();
            }
            player->Clear3rdPersonMouseTarget();
            playerData->m_bFreeAiming = 0;
        } else if (!taskManager->GetTaskSecondary(TASK_SECONDARY_ATTACK)) {
            newSimpleUseGunTask = new CTaskSimpleUseGun(player->m_pTargetedObject);
            firingPoint.Set(0.0f, 0.0f, 0.0f);

            taskManager->SetTaskSecondary(newSimpleUseGunTask, TASK_SECONDARY_ATTACK);
        } else if (intelligence->GetTaskUseGun()) {
            auto taskUseGun = (CTaskSimpleUseGun*)taskManager->GetTaskSecondary(TASK_SECONDARY_ATTACK);
            taskUseGun->ControlGun(player, player->m_pTargetedObject, eGunCommand::AIM);
        }
        lookAtTarget = true;
    }
    if (!lookAtTarget) {
        if (!weaponInfo->flags.bCanAim || playerData->m_bFreeAiming) {
            if (playerData->m_bFreeAiming && weaponInfo->flags.bCanAim && (pad->ShiftTargetLeftJustDown() || pad->ShiftTargetRightJustDown()) && !CCamera::m_bUseMouse3rdPerson) {
                if (player->m_pTargetedObject) {
                    if (pad->ShiftTargetLeftJustDown()) {
                        player->FindNextWeaponLockOnTarget(player->m_pTargetedObject, true);
                    }
                    if (pad->ShiftTargetRightJustDown()) {
                        player->FindNextWeaponLockOnTarget(player->m_pTargetedObject, false);
                    }
                } else {
                    bool shiftTargetLeftJustDown = pad->ShiftTargetLeftJustDown();
                    player->FindNextWeaponLockOnTarget(nullptr, shiftTargetLeftJustDown);
                }
            } else if (!weaponInfo->flags.bOnlyFreeAim || player->m_pTargetedObject || playerData->m_bFreeAiming) {
                if (CCamera::m_bUseMouse3rdPerson && playerData->m_bFreeAiming) {
                    bool bWeaponIsNotMelee = true;
                    if (!weaponInfo->m_nWeaponFire) {
                        bWeaponIsNotMelee = false;
                    }
                    player->Compute3rdPersonMouseTarget(bWeaponIsNotMelee);
                }
            } else {
                playerData->m_bFreeAiming = 1;
            }
        } else {
            if (player->m_pTargetedObject) {
                CPed* targetedEntity = (CPed*)player->m_pTargetedObject;
                CWeapon* activeWeapon = &player->GetActiveWeapon();
                auto weaponSkill = eWeaponSkill::POOR;
                int32 pedState = 0;
                if ((fabs((float)pad->AimWeaponLeftRight(player)) > 100.0f || fabs((float)pad->AimWeaponUpDown(player)) > 100.0f) && !CGameLogic::IsCoopGameGoingOn() ||
                    targetedEntity == (CPed*)nullptr || CCamera::m_bUseMouse3rdPerson == true ||
                    targetedEntity && targetedEntity->GetIsTypePed() &&
                        (!CPlayerPed::PedCanBeTargettedVehicleWise(targetedEntity) ||
                         !CLocalisation::KickingWhenDown() && ((pedState = targetedEntity->m_nPedState, pedState == PEDSTATE_DIE) || pedState == PEDSTATE_DEAD)) ||
                    player->DoesTargetHaveToBeBroken(player->m_pTargetedObject, activeWeapon) ||
                    !player->bCanPointGunAtTarget &&
                        (activeWeapon->m_Type, weaponSkill = player->GetWeaponSkill(), !(CWeaponInfo::GetWeaponInfo(activeWeapon->m_Type, weaponSkill)->flags.bCanAim))) {
                    player->ClearWeaponTarget();
                    playerData->m_bFreeAiming = 1;
                }

                if (player->m_pTargetedObject) {
                    if (pad->ShiftTargetLeftJustDown()) {
                        player->FindNextWeaponLockOnTarget(player->m_pTargetedObject, true);
                    }
                    if (pad->ShiftTargetRightJustDown()) {
                        player->FindNextWeaponLockOnTarget(player->m_pTargetedObject, false);
                    }
                }

                if (CWeaponInfo::GetWeaponInfo(activeWeapon->m_Type, eWeaponSkill::STD)->m_nWeaponFire == WEAPON_FIRE_INSTANT_HIT) {
                    targetedEntity = (CPed*)player->m_pTargetedObject;
                    if (targetedEntity && targetedEntity->GetIsTypePed() && targetedEntity->GetIntelligence()->IsInSeeingRange(player->GetPosition())) { // exe 0x686AEB: the TARGET's intelligence
                        CTask* activePrimaryTask = targetedEntity->GetIntelligence()->GetActivePrimaryTask();
                        if (!activePrimaryTask || activePrimaryTask->GetTaskType() != TASK_COMPLEX_REACT_TO_GUN_AIMED_AT) {
                            if (activeWeapon->m_Type != WEAPON_PISTOL_SILENCED) {
                                player->Say(CTX_GLOBAL_PULL_GUN);
                            }
                            CPedGroup* pedGroup = CPedGroups::GetPedsGroup(targetedEntity);
                            if (pedGroup) {
                                if (!CPedGroups::AreInSameGroup(targetedEntity, player)) {
                                    auto* eventGunAimedAt = new CEventGunAimedAt(player);
                                    CEventGroupEvent eventGroupEvent(targetedEntity, eventGunAimedAt);
                                    pedGroup->m_groupIntelligence.AddEvent(&eventGroupEvent);
                                }
                            } else {
                                CEventGunAimedAt eventGunAimedAt(player);
                                targetedEntity->GetIntelligence()->m_eventGroup.Add(&eventGunAimedAt, false); // exe 0x686BEA: target's event group
                            }
                        }
                    }
                }
            } else if (CCamera::m_bUseMouse3rdPerson) {
                player->ClearWeaponTarget();
            } else if (pad->GetEnterTargeting() || TheCamera.m_bJustJumpedOutOf1stPersonBecauseOfTarget || m_nFrameCounter < (uint32)(CTimer::GetFrameCounter() - 1)) {
                player->FindWeaponLockOnTarget();
            }
            if (!player->m_pTargetedObject) {
                playerData->m_bFreeAiming = 1;
            }
        }
        if (player->m_pTargetedObject) {
            if (weaponInfo->m_nWeaponFire || player->bIsDucking) {
                playerData->m_bFreeAiming = 0;
            }
        } else {
            uint32 nWeaponFire = weaponInfo->m_nWeaponFire;
            if (!nWeaponFire || nWeaponFire == WEAPON_FIRE_PROJECTILE || nWeaponFire == WEAPON_FIRE_USE)
                lookAtTarget = true;
        }
        if (!lookAtTarget) {
            TheCamera.SetNewPlayerWeaponMode(MODE_AIMWEAPON, 0, 0);

            if (player->m_pTargetedObject) {
                TheCamera.UpdateAimingCoors(player->m_pTargetedObject->GetPosition());
            } else {
                CMatrix* playerMatrix = player->m_matrix;
                firingPoint = playerMatrix->GetForward();

                firingPoint.x = firingPoint.x * 5.0f;
                firingPoint.y = firingPoint.y * 5.0f;
                firingPoint.z = (X87R(x87::sin(player->GetPlayerData()->m_fLookPitch) + firingPoint.z)) * 5.0f;

                firingPoint += player->GetPosition();
                TheCamera.UpdateAimingCoors(firingPoint);
            }

            if (taskManager->GetTaskSecondary(TASK_SECONDARY_ATTACK)) {
                if (intelligence->GetTaskUseGun()) {
                    auto taskUseGun = (CTaskSimpleUseGun*)taskManager->GetTaskSecondary(TASK_SECONDARY_ATTACK);
                    taskUseGun->ControlGun(player, player->m_pTargetedObject, eGunCommand::AIM);
                }
            } else {
                newSimpleUseGunTask = new CTaskSimpleUseGun(player->m_pTargetedObject, CVector(0.0f, 0.0f, 0.0f), eGunCommand::AIM, 1, false);
                firingPoint.Set(0.0f, 0.0f, 0.0f);
                taskManager->SetTaskSecondary(newSimpleUseGunTask, TASK_SECONDARY_ATTACK);
            }
        }
    }
    playerData->m_bHaveTargetSelected = player->m_pTargetedObject ? true : false;
    CPed* targetedObject = player->m_pTargetedObject->AsPed();
    const auto AbortLookingIfPossible = [&]() {
        if (m_pLookingAtEntity && g_ikChainMan.IsLooking(player) && g_ikChainMan.GetLookAtEntity(player) == m_pLookingAtEntity) {
            g_ikChainMan.AbortLookAt(player, 250);
        }
        m_pLookingAtEntity = targetedObject;
    };

    if (!targetedObject)
        return AbortLookingIfPossible();

    bool bTargetedPedDead = false;
    if (targetedObject->GetIsTypePed() && (targetedObject->bFallenDown || targetedObject->m_nPedState == PEDSTATE_DEAD)) {
        bTargetedPedDead = true;
    }

    if ((weaponInfo->m_nWeaponFire || intelligence->GetTaskFighting() && !bTargetedPedDead) && (player->bIsDucking || !weaponInfo->flags.bAimWithArm)) {
        return AbortLookingIfPossible();
    }

    CVector distance = targetedObject->GetPosition() - player->GetPosition();
    if (DotProduct(distance, player->GetForwardVector()) <= 0.0f) {
        return AbortLookingIfPossible();
    } else if (!g_ikChainMan.IsLooking(player) || (g_ikChainMan.GetLookAtEntity(player) != targetedObject)) {
        auto pedBoneId = BONE_UNKNOWN;
        if (targetedObject->GetIsTypePed()) {
            pedBoneId = BONE_HEAD;
        }
        g_ikChainMan.LookAt("ProcPlyrWeapon", player, targetedObject, gDefaultTaskTime, pedBoneId, nullptr, false, 0.25f, 500, 3, false);
    }

    m_pLookingAtEntity = targetedObject;
}

// 0x6872C0
void CTaskSimplePlayerOnFoot::PlayIdleAnimations(CPlayerPed* player) {
    if (CGameLogic::IsCoopGameGoingOn()) {
        return;
    }

    CPad* pad = player->GetPadFromPlayer();
    AssocGroupId animGroupID = ANIM_GROUP_DEFAULT;
    if (TheCamera.m_bWideScreenOn || player->bIsDucking || player->bUsingMobilePhone || player->GetIntelligence()->GetTaskHold(false) || pad->DisablePlayerControls ||
        player->m_nMoveState > PEDMOVE_STILL ||
        (animGroupID = player->m_nAnimGroup, animGroupID != ANIM_GROUP_PLAYER) && animGroupID != ANIM_GROUP_FAT && animGroupID != ANIM_GROUP_MUSCULAR // todo: bad
    ) {
        pad->SetTouched();
    }

    CAnimBlock* playerIdlesAnimBlock = &CAnimManager::GetAnimBlocks()[m_PlayerIdlesAnimBlockId];
    uint32 touchTimeDelta = pad->GetTouchedTimeDelta();
    if (touchTimeDelta <= 10000) {
        if (playerIdlesAnimBlock->IsLoaded) {
            CStreaming::SetModelIsDeletable(IFPToModelId(m_PlayerIdlesAnimBlockId));
            CAnimBlendAssociation* animAssoc = nullptr;
            for (animAssoc = RpAnimBlendClumpGetFirstAssociation(player->GetRpClump()); animAssoc; animAssoc = RpAnimBlendGetNextAssociation(animAssoc)) {
                if (animAssoc->m_Flags & ANIMATION_200) {
                    animAssoc->m_BlendDelta = -8.0f;
                }
            }
        }
        gLastTouchTimeDelta = 0;
        return;
    }

    // Make sure block is loaded
    CStreaming::RequestModel(IFPToModelId(m_PlayerIdlesAnimBlockId), STREAMING_GAME_REQUIRED);
    if (!playerIdlesAnimBlock->IsLoaded) {
        return;
    }

    // exe 0x687497 `test byte [ped+0x46c], 0xc` (either look flag blocks) and 0x6874A5 signed `jle` on the delta
    if (!(player->bIsLooking || player->bIsRestoringLook) && (int32)(touchTimeDelta - gLastTouchTimeDelta) > 20000) {
        // Check if the player already has any anims from the idle anim block playing already
        bool anyIdleAnims = false;
        RpAnimBlendClumpForEachAssociation(player->GetRpClump(), [&](CAnimBlendAssociation* a) {
            if (CAnimManager::IsAnimInBlock(a->GetHier(), playerIdlesAnimBlock)) {
                anyIdleAnims = true;
                return false;
            }
            return true;
        });

        // If not, play one
        if (!anyIdleAnims) {
            int32 randomNumber = 0;
            do {
                randomNumber = CGeneral::GetRandomNumberInRange(0, 4);
            } while (gLastRandomNumberForIdleAnimationID == randomNumber);

            static constexpr struct {
                AnimationId animId;
                AssocGroupId assoc;
            } animations[] = {
                {ANIM_ID_STRETCH, ANIM_GROUP_PLAYIDLES},
                {ANIM_ID_TIME, ANIM_GROUP_PLAYIDLES},
                {ANIM_ID_SHLDR, ANIM_GROUP_PLAYIDLES},
                {ANIM_ID_STRLEG, ANIM_GROUP_PLAYIDLES},
            };
            auto animation = animations[randomNumber];
            CAnimBlendAssociation* animNewAssoc = CAnimManager::BlendAnimation(player->GetRpClump(), animation.assoc, animation.animId, 8.0f);
            animNewAssoc->m_Flags |= ANIMATION_200;
            gLastTouchTimeDelta = touchTimeDelta;
            gLastRandomNumberForIdleAnimationID = randomNumber;
            if (CStats::GetStatValue(STAT_MANAGEMENT_ISSUES_MISSION_ACCOMPLISHED) != 0.0f && CTimer::GetTimeInMS() > 1200000) {
                player->Say(CTX_GLOBAL_SINGING, 0, 0.2f, 0, 0, 0);
            }
        }
    }
}

// 0x687530
void CTaskSimplePlayerOnFoot::PlayerControlFighter(CPlayerPed* player) {
    const auto fight = player->GetIntelligence()->GetTaskFighting();
    if (!fight) {
        return;
    }

    const bool isArmed = CWeaponInfo::GetWeaponInfo(player->GetActiveWeapon().m_Type, eWeaponSkill::STD)->m_nWeaponFire != WEAPON_FIRE_MELEE;

    CPad* const pad = player->GetPadFromPlayer();
    const float walkLeftRight = (float)pad->GetPedWalkLeftRight();
    const float walkUpDown    = (float)pad->GetPedWalkUpDown();
    float       x             = walkLeftRight * 0.0078125f; // 1/128
    float       y             = walkUpDown * 0.0078125f;
    const float step          = CTimer::GetTimeStep() * 0.07f;

    const auto IsTargeting = [&] {
        return player->m_pTargetedObject || (CCamera::m_bUseMouse3rdPerson && pad->GetTarget());
    };

    float len{}; // Magnitude of the input (as float)

    if (CGameLogic::IsPlayerUse2PlayerControls(player)) {
        len = std::sqrt(x * x + y * y);
        if (len > 0.f) {
            const auto angle = CGeneral::LimitRadianAngle(CGeneral::GetRadianAngleBetweenPoints(0.f, 0.f, -x, y) - TheCamera.m_fOrientation);
            const float negSin = (float)-x87::sin((double)angle); // Stored as float in the original
            const float cos    = (float)x87::cos((double)angle);
            if (CGameLogic::IsPlayerAllowedToGoInThisDirection(player, CVector{ negSin, cos, 0.f }, 0.f)) {
                const auto& mat = player->GetMatrix();
                const auto& r   = mat.GetRight();
                const auto& f   = mat.GetForward();
                // x87: Products and sums stay in extended precision until the final store
                x = (float)(((x87d)cos * r.y + (x87d)negSin * r.x + (x87d)r.z * (x87d)0.0) * (x87d)len);
                y = (float)(-(((x87d)cos * f.y + (x87d)negSin * f.x + (x87d)f.z * (x87d)0.0) * (x87d)len));
            } else {
                x = 0.f;
                y = 0.f;
            }
        }
    } else if (IsTargeting()) {
        len = std::sqrt(x * x + y * y);
        if (len > 0.f) {
            if (len > 1.f) {
                len = 1.f;
            }
            const auto angle  = CGeneral::LimitRadianAngle(CGeneral::GetRadianAngleBetweenPoints(0.f, 0.f, -x, y) - TheCamera.m_fOrientation);
            const double negSin = -x87::sin((double)angle);
            const double cos    = x87::cos((double)angle);
            const auto& mat = player->GetMatrix();
            const auto& r   = mat.GetRight();
            const auto& f   = mat.GetForward();
            x = (float)((X87R(cos * r.y) + X87R(negSin * r.x) + (x87d)r.z * (x87d)0.0) * (x87d)len);
            y = (float)(-((X87R(cos * f.y) + X87R(negSin * f.x) + (x87d)f.z * (x87d)0.0) * (x87d)len));
        }
    }

    // Moves `current` towards `target` by at most `step`
    const auto MoveTowards = [step](float& current, float target) {
        const float diff = target - current;
        // exe 0x6879E2-0x6879EB / 0x687A2C-0x687A35: fabs(diff) / fcomp step / test ah,0x41 / jne assign -> assigns `target` unless ordered |diff| > step (NaN assigns) (uncompiled)
        if (!(std::abs(diff) > step)) {
            current = target;
        } else if (diff <= 0.f) {
            current = current - step;
        } else {
            current = step + current;
        }
    };

    const auto playerData = player->GetPlayerData();
    const auto lastCmd    = fight->m_nLastCommand;

    if (IsTargeting()) {
        MoveTowards(playerData->m_vecFightMovement.y, y);
        MoveTowards(playerData->m_vecFightMovement.x, x);

        bool doSprintCmds;
        if (player->m_pTargetedObject) {
            const auto& pedPos    = player->GetPosition();
            const auto& targetPos = player->m_pTargetedObject->GetPosition();
            // x87: extended precision
            const x87d dx = (x87d)targetPos.x - (x87d)pedPos.x;
            const x87d dy = (x87d)targetPos.y - (x87d)pedPos.y;
            const x87d dz = (x87d)targetPos.z - (x87d)pedPos.z;
            if (dz * dz + dy * dy + dx * dx > 16.0 && lastCmd < 11) {
                doSprintCmds = true;
            } else {
                doSprintCmds = pad->GetSprint() || isArmed;
            }
        } else {
            doSprintCmds = pad->GetSprint() || isArmed;
        }

        if (doSprintCmds) {
            if (pad->GetSprint()) {
                fight->ControlFight(nullptr, 0x11);
            } else if (!(y < -0.5f)) { // exe 0x687B07-0x687B16: fcomp -0.5 / test ah,5 / jp -> 0xF; 0x10 only for ordered y < -0.5 (NaN -> 0xF) (uncompiled)
                fight->ControlFight(nullptr, 0xF);
            } else {
                fight->ControlFight(nullptr, 0x10);
            }
            return;
        }
        // Fall through to the movement commands below
    } else {
        // 0x687821
        const float angle = CGeneral::GetRadianAngleBetweenPoints(0.f, 0.f, -walkLeftRight, walkUpDown);
        len               = std::sqrt(x * x + y * y);

        bool doMove = true;
        if (len > 1.f) {
            len = 1.f;
        } else if (len == 0.f) {
            playerData->m_vecFightMovement.x = 0.f;
            playerData->m_vecFightMovement.y = 0.f;
            doMove = false;
        }
        if (doMove && y <= 0.f) {
            const float diff   = -len - playerData->m_vecFightMovement.y;
            float       newVal = -len;
            if (std::abs(diff) > step) {
                newVal = diff <= 0.f ? playerData->m_vecFightMovement.y - step : step + playerData->m_vecFightMovement.y;
            }
            playerData->m_vecFightMovement.y = newVal;
            playerData->m_vecFightMovement.x = 0.f;
            player->m_fAimingRotation        = CGeneral::LimitRadianAngle(angle - TheCamera.m_fOrientation);
        }

        if (!player->m_pTargetedObject && y <= 0.f && lastCmd < 11) {
            m_nTimer += NOTSA_FTOL(int32, (x87d)CTimer::GetTimeStep() * (x87d)0.02f * (x87d)1000.0);
        } else {
            m_nTimer = 0;
        }

        // exe 0x687935-0x687944: fcomp 0 / test ah,0x41 / je 0x687967 -> enters the timer test for y <= 0 or NaN (uncompiled)
        if (!pad->GetSprint() && !pad->GetDuck() && !isArmed && !(y > 0.f)) {
            if ((float)(uint32)m_nTimer < 2000.f) {
                goto MovementCommands;
            }
        }

        (void)pad->GetSprint(); // Result unused in the original
        const int32 cmd = len > 0.5f ? 0x10 : 0xF;
        if (pad->DuckJustDown() && CTaskSimpleDuck::CanPedDuck(player)) {
            player->GetIntelligence()->SetTaskDuckSecondary(0);
            fight->ControlFight(nullptr, 0x12);
            return;
        }
        fight->ControlFight(nullptr, (uint8)cmd);
        return;
    }

MovementCommands:
    const auto fm = playerData->m_vecFightMovement;
    if (std::abs(fm.y) > 0.f && std::abs(fm.x) < std::abs(fm.y)) {
        fight->ControlFight(nullptr, fm.y >= 0.f ? 5 : 3);
        return;
    }
    if (std::abs(fm.x) > 0.f) {
        fight->ControlFight(nullptr, fm.x > 0.f ? 6 : 4);
    }
}

// 0x687C20
void CTaskSimplePlayerOnFoot::PlayerControlZeldaWeapon(CPlayerPed* player) {
    CTaskSimpleUseGun* taskUseGun = player->GetIntelligence()->GetTaskUseGun();
    if (!taskUseGun)
        return;

    if (player->m_pAttachedTo != nullptr)
        return;

    CVector2D moveSpeed(0.0f, 0.0f);
    CPad* pad = player->GetPadFromPlayer();
    float pedWalkUpDown = moveSpeed.y;
    float pedWalkLeftRight = moveSpeed.x;
    if (!taskUseGun->m_WeaponInfo->flags.b1stPerson || CGameLogic::IsPlayerUse2PlayerControls(player)) {
        pedWalkUpDown = pad->GetPedWalkUpDown();
        pedWalkLeftRight = pad->GetPedWalkLeftRight();
    } else if (TheCamera.Using1stPersonWeaponMode()) {
        pedWalkUpDown = pad->GetPedWalkUpDown(player);
        pedWalkLeftRight = pad->GetPedWalkLeftRight(player);
    }

    moveSpeed.x = pedWalkLeftRight / 128.0f;
    moveSpeed.y = pedWalkUpDown / 128.0f;

    if (CGameLogic::IsPlayerUse2PlayerControls(player)) {
        // 0x687D1C..0x687D3F: x^2 + y^2 and the fsqrt stay on the x87 stack; fst stores the float, fcomp 0 / test ah,0x41 / jne tests the unrounded value (> 0, NaN skips)
        const x87d moveBlendRatioExt = std::sqrt((x87d)moveSpeed.x * (x87d)moveSpeed.x + (x87d)moveSpeed.y * (x87d)moveSpeed.y);
        float moveBlendRatio = (float)moveBlendRatioExt;
        CEntity* targetedObject = player->m_pTargetedObject;

        if (moveBlendRatioExt > 0.0) {
            // 0x687D58 / 0x687D5D: the angle comes back unrounded in st0, minus the camera orientation, one fstp float (0x687D63)
            const float radianAngle = (float)(CGeneral::GetRadianAngleBetweenPointsExt(0.0f, 0.0f, -moveSpeed.x, moveSpeed.y) - (x87d)TheCamera.m_fOrientation);
            // 0x687D6C..0x687D99: LimitRadianAngle leaves its result unrounded in st0; fsin / fcos take it from the FPU, only the results (and 0x687E24 the aiming rotation) are stored as floats
            const double limitedRadianAngleExt = CGeneral::LimitRadianAngleExt(radianAngle);
            const float limitedRadianAngle = (float)limitedRadianAngleExt;
            const float negativeSinRadian = (float)-x87::sin(limitedRadianAngleExt);
            const float cosRadian = (float)x87::cos(limitedRadianAngleExt);
            if (targetedObject) {
                if (!CGameLogic::IsPlayerAllowedToGoInThisDirection(player, {negativeSinRadian, cosRadian, 0.0f}, 0.0f)) {
                    moveBlendRatio = 0.0f;
                }
                CMatrixLink* pedMatrix = player->m_matrix;
                // 0x687DD9..0x687E18: the dot products and the multiplication by the ratio stay on the x87 stack, one fstp (the y one after fchs)
                moveSpeed.x = (float)(((x87d)cosRadian * (x87d)pedMatrix->GetRight().y + (x87d)negativeSinRadian * (x87d)pedMatrix->GetRight().x + (x87d)pedMatrix->GetRight().z * (x87d)0.0f) * (x87d)moveBlendRatio);
                moveSpeed.y = (float)-(((x87d)cosRadian * (x87d)pedMatrix->GetForward().y + (x87d)negativeSinRadian * (x87d)pedMatrix->GetForward().x + (x87d)pedMatrix->GetForward().z * (x87d)0.0f) * (x87d)moveBlendRatio);
            } else {
                player->m_fAimingRotation = limitedRadianAngle;
                float moveSpeedY = 0.0f;
                if (CGameLogic::IsPlayerAllowedToGoInThisDirection(player, {negativeSinRadian, cosRadian, 0.0f}, 0.0f)) {
                    moveSpeedY = moveBlendRatio;
                }
                moveSpeed.x = 0.0f;
                moveSpeed.y = -moveSpeedY;
            }
        }

        if (targetedObject) {
            // 0x687E99..0x687EAB: fld/fsub of the two positions, fchs, fpatan - the differences are never stored to floats
            const auto& tgtPos = targetedObject->GetPosition();
            const auto& plrPos = player->GetPosition();
            player->m_fAimingRotation = (float)x87::atan2((double)-((x87d)tgtPos.x - (x87d)plrPos.x), (double)((x87d)tgtPos.y - (x87d)plrPos.y));
        }
    }

    // 0x687EB1..0x687EE6: fsqrt, fcom 1.0 (test ah,0x41 / jne skips <= 1 and NaN), fdivr 1.0 and both fmul stay in extended precision, x and y are stored after their multiplication
    const x87d moveBlendRatio = std::sqrt((x87d)moveSpeed.x * (x87d)moveSpeed.x + (x87d)moveSpeed.y * (x87d)moveSpeed.y);
    if (moveBlendRatio > 1.0) {
        const x87d moveSpeedMultiplier = (x87d)1.0 / moveBlendRatio;
        moveSpeed.x = (float)((x87d)moveSpeed.x * moveSpeedMultiplier);
        moveSpeed.y = (float)(moveSpeedMultiplier * (x87d)moveSpeed.y);
    }

    taskUseGun->ControlGunMove(moveSpeed);
    if (pad->DuckJustDown()) {
        if (CTaskSimpleDuck::CanPedDuck(player)) {
            player->GetIntelligence()->SetTaskDuckSecondary(0);
        }
    }
}

// 0x687F30
void CTaskSimplePlayerOnFoot::PlayerControlDucked(CPlayerPed* player) {
    auto* duckTask = static_cast<CTaskSimpleDuck*>(player->GetTaskManager().GetTaskSecondary(TASK_SECONDARY_DUCK));
    if (!duckTask)
        return;

    if (duckTask->m_bIsFinished || duckTask->m_bIsAborting)
        return;

    CPad* pad = player->GetPadFromPlayer();

    CVector2D moveSpeed;
    moveSpeed.x = pad->GetPedWalkLeftRight() / 128.0f;
    moveSpeed.y = pad->GetPedWalkUpDown() / 128.0f;

    float pedMoveBlendRatio = sqrt(moveSpeed.x * moveSpeed.x + moveSpeed.y * moveSpeed.y);
    if (player->m_pAttachedTo) {
        pedMoveBlendRatio = 0.0f;
    } else if (pedMoveBlendRatio > 1.0f) {
        pedMoveBlendRatio = 1.0f;
    }

    if (pad->DuckJustDown() || pad->GetSprint() || pad->JumpJustDown() || pad->ExitVehicleJustDown() || !CTaskSimpleDuck::CanPedDuck(player)) {
        player->GetIntelligence()->ClearTaskDuckSecondary();
        auto useGunTask = player->GetIntelligence()->GetTaskUseGun();
        if (!useGunTask || useGunTask->m_WeaponInfo->flags.bAimWithArm) {
            auto pedMoveState = PEDMOVE_NONE;
            if (pad->GetSprint()) {
                if (pedMoveBlendRatio <= 0.5f) {
                    return;
                }
                auto pNewAnimation = CAnimManager::BlendAnimation(player->GetRpClump(), player->m_nAnimGroup, ANIM_ID_RUN, gDuckAnimBlendData);
                pNewAnimation->m_Flags |= ANIMATION_IS_PLAYING;
                player->GetPlayerData()->m_fMoveBlendRatio = 1.5f;
                pedMoveState = PEDMOVE_RUN;
            } else {
                if (pedMoveBlendRatio <= 0.5f) {
                    return;
                }
                auto pNewAnimation = CAnimManager::BlendAnimation(player->GetRpClump(), player->m_nAnimGroup, ANIM_ID_WALK, gDuckAnimBlendData);
                pNewAnimation->m_Flags |= ANIMATION_IS_PLAYING;
                player->GetPlayerData()->m_fMoveBlendRatio = 1.5f;
                pedMoveState = PEDMOVE_WALK;
            }
            player->m_nMoveState = pedMoveState;
            player->m_nSwimmingMoveState = pedMoveState;
        } else if (pedMoveBlendRatio > 0.5f) {
            auto pNewAnimation = CAnimManager::BlendAnimation(player->GetRpClump(), ANIM_GROUP_DEFAULT, ANIM_ID_GUNMOVE_FWD, gDuckAnimBlendData);
            pNewAnimation->m_Flags |= ANIMATION_IS_PLAYING;
            player->GetPlayerData()->m_fMoveBlendRatio = 1.0f;
            moveSpeed.x = 1.0f;
            moveSpeed.y = 0.0f;
            CTaskSimpleUseGun* pTaskSimpleUseGun = player->GetIntelligence()->GetTaskUseGun();
            pTaskSimpleUseGun->ControlGunMove(moveSpeed);
        }
    } else if (!pad->GetTarget() || player->GetActiveWeapon().IsTypeMelee()) {
        if (pedMoveBlendRatio > 0.0f) {
            float radianAngle = CGeneral::GetRadianAngleBetweenPoints(0.0f, 0.0f, -moveSpeed.x, moveSpeed.y) - TheCamera.m_fOrientation;
            float limitedRadianAngle = CGeneral::LimitRadianAngle(radianAngle);
            player->m_fAimingRotation = limitedRadianAngle;
            // exe 0x688212..0x68823A: direction = (-sin a, cos a, 0)
            if (!CGameLogic::IsPlayerAllowedToGoInThisDirection(player, {(float)(-x87::sin(limitedRadianAngle)), (float)x87::cos(limitedRadianAngle), 0.0f}, 0.0f)) {
                pedMoveBlendRatio = 0.0f;
            }
        }
        moveSpeed.y = -pedMoveBlendRatio;

        player->GetPlayerData()->m_fMoveBlendRatio = pedMoveBlendRatio;
        moveSpeed.x = 0.0f;
        duckTask->ControlDuckMove({ 0.0f, moveSpeed.y });
    } else {
        if (CGameLogic::IsPlayerUse2PlayerControls(player)) {
            float radianAngle = CGeneral::GetRadianAngleBetweenPoints(0.0f, 0.0f, -moveSpeed.x, moveSpeed.y) - TheCamera.m_fOrientation;
            float limitedRadianAngle = CGeneral::LimitRadianAngle(radianAngle);
            // exe 0x6880B8..0x6880EC: direction = (-sin a, cos a, 0)
            CVector moveDirection((float)(-x87::sin(limitedRadianAngle)), (float)x87::cos(limitedRadianAngle), 0.0f);
            if (!CGameLogic::IsPlayerAllowedToGoInThisDirection(player, moveDirection, 0.0f)) {
                pedMoveBlendRatio = 0.0f;
            }
            CMatrix* matrix = player->m_matrix;
            CEntity* targetedObject = player->m_pTargetedObject;
            moveSpeed.x = (moveDirection.y * matrix->GetRight().y + moveDirection.x * matrix->GetRight().x + matrix->GetRight().z * 0.0f) * pedMoveBlendRatio;
            moveSpeed.y = -((moveDirection.y * matrix->GetForward().y + matrix->GetForward().z * 0.0f + moveDirection.x * matrix->GetForward().x) * pedMoveBlendRatio);
            if (targetedObject) {
                CVector distance = targetedObject->GetPosition() - player->GetPosition();
                player->m_fAimingRotation = x87::atan2(-distance.x, distance.y);
            } else {
                player->m_fAimingRotation = limitedRadianAngle;
            }
        }
        duckTask->ControlDuckMove(moveSpeed);
        player->GetPlayerData()->m_fMoveBlendRatio = 0.0f;
    }
}

// 0x6883D0
int32 CTaskSimplePlayerOnFoot::PlayerControlZelda(CPlayerPed* player, bool bAvoidJumpingAndDucking) {
    CPlayerPedData* playerData = player->GetPlayerData();
    playerData->m_vecFightMovement = CVector2D();

    CPad* pad = player->GetPadFromPlayer();
    float pedWalkLeftRight = pad->GetPedWalkLeftRight();
    float pedWalkUpDown = pad->GetPedWalkUpDown();
    float pedMoveBlendRatio = sqrt(pedWalkUpDown * pedWalkUpDown + pedWalkLeftRight * pedWalkLeftRight) * ExeRecip(60.0f);
    if (player->m_pAttachedTo) 
        pedMoveBlendRatio = 0.0f;

    const float radianAngle = CGeneral::GetRadianAngleBetweenPoints(0.0f, 0.0f, -pedWalkLeftRight, pedWalkUpDown) - TheCamera.m_fOrientation;
    const float limitedRadianAngle = CGeneral::LimitRadianAngle(radianAngle);

    bool updateMoveBlendRatio = true;
    if (pad->NewState.m_bPedWalk && pedMoveBlendRatio > 1.0f) {
        pedMoveBlendRatio = 1.0f;
    } else if (pedMoveBlendRatio <= 0.0f) {
        player->GetPlayerData()->m_fMoveBlendRatio = 0.0f;
        updateMoveBlendRatio = false;
    }
    if (updateMoveBlendRatio) {
        player->m_fAimingRotation = limitedRadianAngle;
        if (CGameLogic::IsPlayerAllowedToGoInThisDirection(player, {(float)(-x87::sin(limitedRadianAngle)), (float)(x87::cos(limitedRadianAngle)), 0.0f}, 0.0f)) {
            float fMaximumMoveBlendRatio = CTimer::GetTimeStep() * 0.07f;
            if (pedMoveBlendRatio - playerData->m_fMoveBlendRatio <= fMaximumMoveBlendRatio) {
                if (-fMaximumMoveBlendRatio <= pedMoveBlendRatio - playerData->m_fMoveBlendRatio)
                    playerData->m_fMoveBlendRatio = pedMoveBlendRatio;
                else
                    playerData->m_fMoveBlendRatio -= fMaximumMoveBlendRatio;
            } else {
                playerData->m_fMoveBlendRatio = fMaximumMoveBlendRatio + playerData->m_fMoveBlendRatio;
            }
        } else {
            player->GetPlayerData()->m_fMoveBlendRatio = 0.0f;
        }
    }
    if (!(CWeaponInfo::GetWeaponInfo(player->GetActiveWeapon().m_Type, eWeaponSkill::STD)->flags.bHeavy)) {
        // 0x68859D-0x6885B0: the exe tests CPhysical::physicalFlags (+0x40) bits 2 and 3, not the CEntity flags (+0x1C)
        // skip when (flags & 4) && !(flags & 8)
        const auto* const standingOn = player->m_standingOnEntity ? player->m_standingOnEntity->AsPhysical() : nullptr;
        if (!standingOn || !standingOn->physicalFlags.bDisableCollisionForce || standingOn->physicalFlags.bCollidable) {
            if (!player->GetIntelligence()->GetTaskHold(false) || !((CTaskSimpleHoldEntity*)player->GetIntelligence()->GetTaskHold(false))->m_pAnimBlendAssociation) {
                CAnimBlendHierarchy* animHierarchy = nullptr;
                CAnimBlendAssocGroup* animGroup = &CAnimManager::GetAssocGroups()[player->m_nAnimGroup];

                if (player->GetPlayerData()->m_bPlayerSprintDisabled || g_surfaceInfos.CantSprintOn(player->m_nContactSurface) ||
                    (animHierarchy = animGroup->GetAnimation(ANIM_ID_RUN)->m_BlendHier, animHierarchy == animGroup->GetAnimation(ANIM_ID_SPRINT)->m_BlendHier)) {
                    if (pad->GetSprint()) {
                        player->m_nMoveState = PEDMOVE_RUN;
                    }
                } else if (player->ControlButtonSprint(SPRINT_GROUND) >= 1.0f) {
                    player->m_nMoveState = PEDMOVE_SPRINT;
                }
            }
        }
    }

    player->SetRealMoveAnim();
    // What is the point of calling RpAnimBlendClumpGetAssociation here?
    // Nvm, let's keep it.
    RpAnimBlendClumpGetAssociation(player->GetRpClump(), ANIM_ID_IDLE_ARMED);
    RpAnimBlendClumpGetAssociation(player->GetRpClump(), ANIM_ID_IDLE_CHAT);

    if (bAvoidJumpingAndDucking) {
        PlayIdleAnimations(player);
        player->m_pedIK.bSlopePitch = true;
        return player->m_pedIK.m_nFlags;
    }

    if (pad->DuckJustDown() && CTaskSimpleDuck::CanPedDuck(player)) {
        player->GetIntelligence()->SetTaskDuckSecondary(0);
    }

    if (!player->bIsInTheAir && !(CWeaponInfo::GetWeaponInfo(player->GetActiveWeapon().m_Type, eWeaponSkill::STD)->flags.bHeavy) && pad->JumpJustDown() && !pad->GetTarget() &&
        !player->m_pAttachedTo) {
        // Possibly inlined code? Like CCamera::IsInSniperMode()
        switch (CCamera::GetActiveCamera().m_nMode) {
        case MODE_SNIPER:
        case MODE_ROCKETLAUNCHER:
        case MODE_ROCKETLAUNCHER_HS:
        case MODE_M16_1STPERSON:
        case MODE_HELICANNON_1STPERSON:
        case MODE_CAMERA:
            break;
        default: {
            player->ClearWeaponTarget();
            if (const auto task = player->GetTaskManager().GetActiveTask()) {
                if (!notsa::isa<CTaskComplexJump>(task)) {
                    player->GetTaskManager().SetTask(new CTaskComplexJump{}, TASK_PRIMARY_PRIMARY, false);
                }
            }
        }
        }
    }

    PlayIdleAnimations(player);
    player->m_pedIK.bSlopePitch = true;
    return player->m_pedIK.m_nFlags;
}
