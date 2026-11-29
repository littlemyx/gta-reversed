#pragma once

#include <concepts>

#include "TaskComplex.h"
#include "World.h"
#include "Ped.h"
#include "General.h"
#include "TaskTimer.h"
#include "eMoveState.h"
#include "extensions/utility.hpp"
#include "PedPlacement.h"
#include "TaskSimpleCarDriveTimed.h"
#include "TaskSimpleTired.h"
#include "TaskComplexFollowNodeRoute.h"
#include "TaskComplexGoToPointAndStandStill.h"
#include "TaskSimpleCarDrive.h"
#include "TaskComplexLeaveCar.h"
#include "TaskComplexSequence.h"
#include "TaskComplexTurnToFaceEntityOrCoord.h"
#include "TaskSimpleStandStill.h"
#include "TaskSimpleTired.h"
#include "PosCalculators/EntitySeekPosCalculator.h"
#include "PosCalculators/EntitySeekPosCalculatorStandard.h"
#include "PosCalculators/EntitySeekPosCalculatorXYOffset.h"
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#endif

template <std::derived_from<CEntitySeekPosCalculator> T_PosCalc = CEntitySeekPosCalculatorStandard>
class NOTSA_EXPORT_VTABLE CTaskComplexSeekEntity : public CTaskComplex {
    CEntity* m_entityToSeek{};
    int32 m_seekInterval{};
    int32 m_scanInterval{};
    float m_maxEntityDist2D{};
    float m_moveStateRadius{};
    float m_minEntityDist2D{};
    float m_followNodeThresholdHeightChange{};
    CTaskTimer m_scanTimer{};
    CTaskTimer m_seekTimer{};
    T_PosCalc m_entitySeekPosCalculator{};

    // Everything here mustn't be accesed without the proper `T_PosCalc` type!
    eMoveState m_moveState{ PEDMOVE_RUN };
    bool m_bPlayTiredAnim : 1{};
    bool m_bFaceEntityWhenDone : 1{};
    bool m_bAchievedSeekEntity : 1{}; /// True when the distance between the `GetSeekPos()` and the `ped` is less than `m_maxEntityDist2D`
    bool m_bTrackingEntity : 1{};
public:
    /*!
    * NOTE: Since this task is templated but uses the same task type for all templated tasks
    *       our template magic stuff in TaskManager might not work properly with it,
    *       because at runtime all templated tasks will have the same type.
    *       Accessing anything before `m_entitySeekPosCalculator` is fine either way
    *       but anything after it depends on the actual `T_PosCalc` used [which can't [easily] be figured out at runtime]
    */
    static constexpr auto Type = eTaskType::TASK_COMPLEX_SEEK_ENTITY;

    //! NOTSA: Only valid if the task really is a `CTaskComplexSeekEntity<T_PosCalc>` of this exact instantiation (see the note above)
    bool HasAchievedSeekEntity() const { return m_bAchievedSeekEntity; }

    static void InjectHooks() {
        RH_ScopedCategory("Tasks/TaskTypes/SeekEntity");
        if constexpr (std::is_same_v<T_PosCalc, CEntitySeekPosCalculatorXYOffset>) {
            RH_ScopedVirtualClass(CTaskComplexSeekEntity<CEntitySeekPosCalculatorXYOffset>, 0x86FBB4, 11);

            RH_ScopedInstall(Constructor, 0x661DC0);
            RH_ScopedNamedInstall(Destructor, "Destructor-NonVirtual", 0x661F30); // not "Destructor": RH_ScopedVMTDestructorInstall below registers that name (duplicate-name assert in HookCategory)
            RH_ScopedVMTDestructorInstall(0x661F10);

            RH_ScopedInstall(CreateSubTask, 0x665270); // was 0x496DC0, which is the RadiusAngleOffset GetSeekPos(out, ped)

            RH_ScopedVMTInstall(Clone, 0x664AF0);
            RH_ScopedVMTInstall(GetTaskType, 0x661EA0);
            RH_ScopedVMTInstall(MakeAbortable, 0x661EB0);
            RH_ScopedVMTInstall(CreateNextSubTask, 0x665080);
            RH_ScopedVMTInstall(CreateFirstSubTask, 0x665600);
            RH_ScopedVMTInstall(ControlSubTask, 0x665760);
        }
        // TODO: Add other specializations
    }

    CTaskComplexSeekEntity(
        CEntity*  entity,
        int32     seekInterval,
        int32     scanInterval,
        float     maxEntityDist2D,
        float     moveStateRadius,
        float     followNodeThresholdHeightChange,
        bool      bPlayTiredAnim,
        bool      bFaceEntityWhenDone,
        T_PosCalc seekPosCalculator = {} // NOTSA
    ) :
        m_entityToSeek{ entity },
        m_seekInterval{ seekInterval },
        m_scanInterval{ scanInterval },
        m_maxEntityDist2D{ maxEntityDist2D },
        m_moveStateRadius{ moveStateRadius },
        m_followNodeThresholdHeightChange{ followNodeThresholdHeightChange },
        m_bPlayTiredAnim{ bPlayTiredAnim },
        m_bFaceEntityWhenDone{ bFaceEntityWhenDone },
        m_entitySeekPosCalculator{ seekPosCalculator }
    {
        CEntity::SafeRegisterRef(m_entityToSeek);
    }

    CTaskComplexSeekEntity(const CTaskComplexSeekEntity& o) :
        m_entityToSeek{ o.m_entityToSeek },
        m_seekInterval{ o.m_seekInterval },
        m_scanInterval{ o.m_scanInterval },
        m_maxEntityDist2D{ o.m_maxEntityDist2D },
        m_moveStateRadius{ o.m_moveStateRadius },
        m_followNodeThresholdHeightChange{ o.m_followNodeThresholdHeightChange },
        m_bPlayTiredAnim{ o.m_bPlayTiredAnim },
        m_bFaceEntityWhenDone{ true },

        m_entitySeekPosCalculator{ o.m_entitySeekPosCalculator },
        m_moveState{ o.m_moveState },
        m_bTrackingEntity{ o.m_bTrackingEntity },
        m_minEntityDist2D{ o.m_minEntityDist2D }
    {
        CEntity::SafeRegisterRef(m_entityToSeek);
    }

    ~CTaskComplexSeekEntity() override {
        CEntity::SafeCleanUpRef(m_entityToSeek);
    }

    CTask* CreateSubTask(eTaskType type, CPed* ped) {
#ifdef NOTSA_STATEHASH
        notsa::rr::BootLog19SeekSub(ped, this, (int)type);
#endif
        switch (type) {
        case TASK_FINISHED:
            return nullptr;
        case TASK_COMPLEX_TURN_TO_FACE_ENTITY:
            return new CTaskComplexTurnToFaceEntityOrCoord{ m_entityToSeek };
        case TASK_COMPLEX_FOLLOW_NODE_ROUTE:
            return new CTaskComplexFollowNodeRoute{
                m_moveState,
                GetSeekPos(ped),
                m_maxEntityDist2D,
                m_moveStateRadius,
                m_followNodeThresholdHeightChange,
                false,
                -1,
                true
            };
        case TASK_COMPLEX_GO_TO_POINT_AND_STAND_STILL:
            return new CTaskComplexGoToPointAndStandStill{
                m_moveState,
                GetSeekPos(ped),
                m_maxEntityDist2D,
                m_moveStateRadius,
                false,
                false,
                m_bTrackingEntity
            };
        case TASK_SIMPLE_CAR_DRIVE_TIMED:
            return new CTaskSimpleCarDriveTimed{ ped->m_pVehicle, 2000 };
        case TASK_COMPLEX_LEAVE_CAR:
            return new CTaskComplexLeaveCar{ ped->m_pVehicle, TARGET_DOOR_FRONT_LEFT, 0, true, false };
        case TASK_COMPLEX_SEQUENCE: {
            const auto seq = new CTaskComplexSequence{};
            if (m_bFaceEntityWhenDone) {
                seq->AddTask(new CTaskComplexTurnToFaceEntityOrCoord{ m_entityToSeek });
            }
            seq->AddTask(new CTaskSimpleStandStill{ 100 });
            return seq;
        }
        case TASK_SIMPLE_STAND_STILL:
            return new CTaskSimpleStandStill{ 2000 };
        case TASK_SIMPLE_TIRED:
            return new CTaskSimpleTired{ 1000u };
        default:
            NOTSA_UNREACHABLE();
            return nullptr; // 0x46F551 (Standard): default => edi = 0
        }
    }

    // NOTSA: Used by `CEventHandler::ComputePedCollisionWith{Ped,Player}Response` (0x4BC470)
    // Only touches members located before `m_entitySeekPosCalculator`, so it is safe to call with any `T_PosCalc`
    void SetMaxEntityDist2D(float dist) {
        if (m_maxEntityDist2D != dist) {
            m_maxEntityDist2D = dist;
            m_scanTimer.Start(0);
        }
    }

    CTask* Clone() const override {
        return new CTaskComplexSeekEntity{ *this };
    }

    eTaskType GetTaskType() const override {
        return eTaskType::TASK_COMPLEX_SEEK_ENTITY;
    }

    bool MakeAbortable(CPed* ped, eAbortPriority priority = ABORT_PRIORITY_URGENT, const CEvent* event = nullptr) override {
        if (priority == ABORT_PRIORITY_LEISURE) {
            m_seekInterval = -1; // exe 0x46ACF9 (Standard) / 0x493819 (RadiusAngleOffset) / 0x661EB9 (XYOffset): `[this+0x10] = -1` is m_seekInterval, not m_scanInterval
            m_seekTimer.SetAsOutOfTime();
        }

        if (m_pSubTask->MakeAbortable(ped, priority, event)) {
            m_scanTimer.StartUnguarded(0); // exe 0x46AD2A: start = now, interval = 0 (not -1), started
            return true;
        }

        return false;
    }

    CTask* CreateNextSubTask(CPed* ped) override {
#ifdef NOTSA_STATEHASH
        notsa::rr::BootLog19Seek("Seek:CreateNextSubTask", ped, this, m_pSubTask, m_entityToSeek, m_seekInterval, m_scanInterval, m_maxEntityDist2D, m_moveStateRadius, m_minEntityDist2D, m_followNodeThresholdHeightChange, (int)m_moveState,
            (int)m_bPlayTiredAnim | ((int)m_bFaceEntityWhenDone << 1) | ((int)m_bAchievedSeekEntity << 2) | ((int)m_bTrackingEntity << 3), (int)CTaskTimer(m_scanTimer).IsOutOfTime() /* on a copy: IsOutOfTime restarts a stopped timer */, (int)m_seekTimer.IsOutOfTime());
#endif
        if (!m_entityToSeek) { // exe 0x46F011 (Standard): no entity => `CreateSubTask(TASK_FINISHED)` before the sub-task type is even read
            return CreateSubTask(TASK_FINISHED, ped);
        }
        switch (m_pSubTask->GetTaskType()) {
        case TASK_COMPLEX_SEQUENCE:
        case TASK_COMPLEX_TURN_TO_FACE_ENTITY:
            return CreateSubTask(TASK_FINISHED, ped);
        case TASK_COMPLEX_FOLLOW_NODE_ROUTE:
        case TASK_COMPLEX_GO_TO_POINT_AND_STAND_STILL: {
            if (const auto dist2DSq = (ped->GetPosition() - GetSeekPos(ped)).SquaredMagnitude2D(); dist2DSq > sq(m_maxEntityDist2D)) {
                return CreateSubTaskWhenPedIsTooFarFromEntity(ped, dist2DSq);
            }
            m_bAchievedSeekEntity = true;
            return CreateSubTask(m_bFaceEntityWhenDone ? TASK_COMPLEX_TURN_TO_FACE_ENTITY : TASK_FINISHED, ped); // Ternary inverted
        }
        case TASK_SIMPLE_CAR_DRIVE_TIMED:
            return CreateFirstSubTask(ped);
        case TASK_COMPLEX_LEAVE_CAR:
            return CreateSubTask(ped->bInVehicle ? TASK_FINISHED : TASK_SIMPLE_CAR_DRIVE_TIMED, ped);
        case TASK_SIMPLE_STAND_STILL: // exe 0x46F085: only keeps standing while the ped is attached to something (boat), else a new first sub-task
            return ped->m_pAttachedTo ? CreateSubTask(TASK_SIMPLE_STAND_STILL, ped) : CreateFirstSubTask(ped);
        case TASK_SIMPLE_TIRED: {
            CTaskSimpleStandStill task{ -1 };
            task.ProcessPed(ped);
            return CreateSubTask(TASK_FINISHED, ped);
        }
        default:
            NOTSA_UNREACHABLE();
            return nullptr; // 0x46F1C6 (Standard): default => edi = 0
        }
    }

    CTask* CreateFirstSubTask(CPed* ped) override {
#ifdef NOTSA_STATEHASH
        notsa::rr::BootLog19Seek("Seek:CreateFirstSubTask", ped, this, m_pSubTask, m_entityToSeek, m_seekInterval, m_scanInterval, m_maxEntityDist2D, m_moveStateRadius, m_minEntityDist2D, m_followNodeThresholdHeightChange, (int)m_moveState,
            (int)m_bPlayTiredAnim | ((int)m_bFaceEntityWhenDone << 1) | ((int)m_bAchievedSeekEntity << 2) | ((int)m_bTrackingEntity << 3), (int)CTaskTimer(m_scanTimer).IsOutOfTime() /* on a copy: IsOutOfTime restarts a stopped timer */, (int)m_seekTimer.IsOutOfTime());
#endif
        m_scanTimer.StartUnguarded(m_scanInterval); // exe 0x46F6A6: no `>= 0` test
        if (m_seekInterval != -1) { // exe 0x46F6BC: `cmp eax, -1`, not `>= 0`
            m_seekTimer.StartUnguarded(m_seekInterval);
        }

        if (!m_entityToSeek) {
            return CreateSubTask(TASK_SIMPLE_TIRED, ped);
        }

        if (ped->IsInVehicle()) {
            return CreateSubTask(TASK_COMPLEX_LEAVE_CAR, ped);
        }
 
        if (const auto dist2DSq = (ped->GetPosition2D() - GetSeekPos2D(ped)).SquaredMagnitude(); !(dist2DSq < sq(m_maxEntityDist2D))) { // exe 0x46F767: arrived only when strictly closer (equal => too far)
            return CreateSubTaskWhenPedIsTooFarFromEntity(ped, dist2DSq);
        }

        m_bAchievedSeekEntity = true;
        ped->SetMoveState(PEDMOVE_STILL);
        return CreateSubTask(TASK_COMPLEX_SEQUENCE, ped);
    }

    CTask* ControlSubTask(CPed* ped) override {
#ifdef NOTSA_STATEHASH
        notsa::rr::BootLog19Seek("Seek:ControlSubTask", ped, this, m_pSubTask, m_entityToSeek, m_seekInterval, m_scanInterval, m_maxEntityDist2D, m_moveStateRadius, m_minEntityDist2D, m_followNodeThresholdHeightChange, (int)m_moveState,
            (int)m_bPlayTiredAnim | ((int)m_bFaceEntityWhenDone << 1) | ((int)m_bAchievedSeekEntity << 2) | ((int)m_bTrackingEntity << 3), (int)CTaskTimer(m_scanTimer).IsOutOfTime() /* on a copy: IsOutOfTime restarts a stopped timer */, (int)m_seekTimer.IsOutOfTime());
#endif
        // Boat in contact with both peds (that is, in case m_entityToSeek is a ped)
        const auto commonBoat = [this, ped]() -> CBoat* {
            if (!m_entityToSeek || !m_entityToSeek->GetIsTypePed()) {
                return nullptr;
            }

            const auto toSeekPed = m_entityToSeek->AsPed();

            if (!CPedGroups::AreInSameGroup(toSeekPed, ped)) {
                return nullptr;
            }

            if (toSeekPed->physicalFlags.bSubmergedInWater) {
                return nullptr;
            }

            // exe 0x46F861..0x46F8BF: the second entity is only looked at when the first one is not a vehicle shared with `ped` (a shared non-boat vehicle ends the search)
            for (const auto entity : { toSeekPed->m_standingOnEntity, toSeekPed->m_pContactEntity }) {
                if (entity && entity->GetIsTypeVehicle()) {
                    if (ped->m_standingOnEntity == entity || ped->m_pContactEntity == entity) {
                        return entity->AsVehicle()->IsBoat() ? entity->AsBoat() : nullptr;
                    }
                }
            }

            return nullptr;
        }();

        if (ped->m_pAttachedTo && !commonBoat) {
            ped->DettachPedFromEntity();
        }

        const auto subTaskType = m_pSubTask->GetTaskType();

        if (
               ped->m_pAttachedTo // From 0x496821
            || !commonBoat
            || subTaskType == TASK_SIMPLE_STAND_STILL
            || !m_pSubTask->MakeAbortable(ped) // exe 0x665899 (XYOffset) / 0x49689C (RadiusAngleOffset): `test al, al; je <normal path>` - the boat attachment only runs when the abort SUCCEEDED
        ) {
            bool skipTalk = false; // exe 0x46FCD7 / 0x46FD8C: the two `CreateSubTask(<other move task>)` returns leave through 0x46FE41, past the Say code at 0x46FDB2
            notsa::ScopeGuard makePedTalkOnReturn{ [this, ped, &skipTalk] {
                if (skipTalk) {
                    return;
                }
                if (m_entityToSeek && m_entityToSeek->GetIsTypePed()) {
                    if (m_entityToSeek->AsPed()->IsPlayer()) { // Entity to seek is a player
                        if (FindPlayerPed()->GetPlayerGroup().GetMembership().IsMember(ped)) { // And ped is part of the player's group (exe 0x5F6A10 IsMember, not IsFollower)
                            if (ped->IsJoggingOrFaster()) {
                                if (((uint16)CTimer::GetFrameCounter() + ped->m_nRandomSeed) % 16384 == 0) {
                                    ped->Say(CTX_GLOBAL_FOLLOW_CONSTANT);
                                }
                            }
                        }
                    }
                }
            }};


            switch (subTaskType) {
            case TASK_COMPLEX_FOLLOW_NODE_ROUTE:
            case TASK_COMPLEX_GO_TO_POINT_AND_STAND_STILL:
                break;
            default: // exe 0x665836..0x665D12: any other sub-task type (the arrived-sequence, turn, tired, stand still ..) keeps running - the result stays the initial `m_pSubTask` (eax = [esi+8], spilled to [esp+0x10] at 0x665790). `nullptr` made CTaskManager::ParentsControlChildren drop the sub-task every frame
                return m_pSubTask;
            }

            if (!m_entityToSeek) {
                return m_pSubTask->MakeAbortable(ped) ? nullptr : m_pSubTask;
            }

            if (m_seekTimer.IsOutOfTime()) {
                if (!m_pSubTask->MakeAbortable(ped)) {
                    return m_pSubTask;
                }

                if (!m_bPlayTiredAnim) {
                    return nullptr;
                }

                return new CTaskSimpleTired{ 1000u };
            }

            if (!m_scanTimer.IsOutOfTime()) {
                return m_pSubTask;
            }

            m_scanTimer.StartUnguarded(m_scanInterval); // exe 0x46FC25: no `>= 0` test

            const auto seekPos = GetSeekPos(ped);
            const auto pedToSeekPosDist2dSq = (ped->GetPosition() - seekPos).SquaredMagnitude2D();

            if (subTaskType == TASK_COMPLEX_FOLLOW_NODE_ROUTE) {
                if (m_minEntityDist2D == 0.f || !(pedToSeekPosDist2dSq < sq(m_minEntityDist2D - 1.f))) { // exe 0x665C11: `test ah, 5; jp` => SetTarget also for NaN
                    static_cast<CTaskComplexFollowNodeRoute*>(m_pSubTask)->SetTarget(ped, seekPos, m_maxEntityDist2D, m_moveStateRadius, m_followNodeThresholdHeightChange, false);
                } else if (m_pSubTask->MakeAbortable(ped)) {
                    skipTalk = true;
                    return CreateSubTask(TASK_COMPLEX_GO_TO_POINT_AND_STAND_STILL, ped);
                }
            } else {
                const auto subTaskStandStill = notsa::cast<CTaskComplexGoToPointAndStandStill>(m_pSubTask);
                if (subTaskStandStill->m_bWasSuccessful) {
                    return m_pSubTask;      
                } else if (m_minEntityDist2D == 0.f || !(pedToSeekPosDist2dSq > sq(m_minEntityDist2D + 1.f))) { // exe 0x665C90: `test ah, 0x41; jne` => GoToPoint also for NaN
                    subTaskStandStill->GoToPoint(seekPos, m_maxEntityDist2D, m_moveStateRadius, false);
                } else if (m_pSubTask->MakeAbortable(ped)) {
                    skipTalk = true;
                    return CreateSubTask(TASK_COMPLEX_FOLLOW_NODE_ROUTE, ped);
                }
            }
            return m_pSubTask;
        }

        // Process ped to boat attachment

        // exe 0x46F94A..0x46FB17: the direction is boat - ped (the port had it the other way round); the new position lies 0.25 from the ped towards the boat
        const auto& boatPos      = commonBoat->GetPosition();
        const auto  pedToBoat    = boatPos - ped->GetPosition();
        const auto  pedToBoatDir = Normalized(pedToBoat);

        CVector newPedPos = boatPos - (pedToBoat - pedToBoatDir * 0.25f);
        if (const auto [groundPos, found] = CPedPlacement::FindZCoorForPed(newPedPos); found) { // exe 0x46FA35: the result is taken only when a ground was found
            newPedPos = groundPos;
        }

        ped->AttachPedToEntity(
            commonBoat,
            Invert(commonBoat->GetMatrix()).TransformVector(newPedPos - boatPos),
            NOTSA_FTOL(int16, CGeneral::LimitRadianAngle(CGeneral::GetRadianAngleBetweenPoints(pedToBoatDir, {}))),
            0.2f,
            ped->GetActiveWeapon().m_Type
        );

        return new CTaskSimpleStandStill{ 2000 };
    }

    // NOTSA Helpers
    CVector GetSeekPos(CPed* ped) {
        CVector seekPos{};
        m_entitySeekPosCalculator.ComputeEntitySeekPos(*ped, *m_entityToSeek, seekPos);
#ifdef NOTSA_STATEHASH
        notsa::rr::BootLog19SeekPos(ped, this, seekPos.x, seekPos.y, seekPos.z);
#endif
        return seekPos;
    }

    CVector2D GetSeekPos2D(CPed* ped) {
        return CVector2D{GetSeekPos(ped)};
    }

    void SetMoveState(eMoveState ms) {
        m_moveState = ms;
    }

    void SetIsTrackingEntity(bool v) {
        m_bTrackingEntity = v;
    }

    auto& GetSeekPosCalculator() {
        return m_entitySeekPosCalculator;
    }

    void SetEntityMinDist2D(float v) {
        m_minEntityDist2D = v;
    }

    auto GetEntityToSeek() const {
        return m_entityToSeek;
    }

    auto GetMoveStateRadius() const {
        return m_moveStateRadius;
    }

private:
    CTask* CreateSubTaskWhenPedIsTooFarFromEntity(CPed* ped, float pedToSeekPosDist2DSq) {
        return CreateSubTask(
            m_minEntityDist2D == 0.f || pedToSeekPosDist2DSq > sq(m_minEntityDist2D) ? TASK_COMPLEX_FOLLOW_NODE_ROUTE : TASK_COMPLEX_GO_TO_POINT_AND_STAND_STILL,
            ped
        );
    }

protected: // Wrappers for hooks
    // 0x493730
    CTaskComplexSeekEntity* Constructor(
        CEntity* entity,
        int32    seekInterval,  // Stored at +0x10 (`m_seekInterval`) by the original
        int32    scanInterval,  // Stored at +0x14 (`m_scanInterval`)
        float    maxEntityDist2D,
        float    unk1,
        float    unk2,
        bool     flag0,
        bool     flag1
    ) {
        std::construct_at(this, entity, seekInterval, scanInterval, maxEntityDist2D, unk1, unk2, flag0, flag1); // NOTSA: clang rejects the qualified constructor call `this->T::T(...)` inside a class template
        return this;
    }

    // 0x493890
    CTaskComplexSeekEntity* Destructor() {
        this->CTaskComplexSeekEntity::~CTaskComplexSeekEntity();
        return this;
    }
};
