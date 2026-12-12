#include "StdInc.h"
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
// BOOTLOG159 CAMSTR (log only, pure reads): rows go to the CT86 / CAMSTR file; every float as hex/%.9g
#define CSF(v) notsa::rr::BootLog13F(v)
#define CS3(v) CSF((v).x), CSF((v).y), CSF((v).z)
#define CSROW(tag, ...) do { if (notsa::rr::Ct86Want()) notsa::rr::BootLog86(tag, __VA_ARGS__); } while (0)
#else
#define CSROW(...) do {} while (0)
#define CSF(v) ""
#define CS3(v) "", "", ""
#endif

#include "IdleCam.h"
#include "InterestingEvents.h"
#include "HandShaker.h"
#include "Fx/FxFtol.h"

NOTSA_GLOBAL(gIdleCam, 0xB6FDA0, (CIdleCam), {}); VALIDATE_SIZE(gIdleCam, 156);
NOTSA_GLOBAL(gbCineyCamProcessedOnFrame, 0xB6EC40, (uint32), {});

void CIdleCam::InjectHooks() {
    RH_ScopedClass(CIdleCam);
    RH_ScopedCategoryGlobal();

    RH_ScopedInstall(GetLookAtPositionOnTarget, 0x50EAE0);
    RH_ScopedInstall(Init, 0x50E6D0);
    RH_ScopedInstall(Reset, 0x50A160);
    RH_ScopedInstall(ProcessIdleCamTicker, 0x50A200);
    RH_ScopedInstall(SetTarget, 0x50A280);
    RH_ScopedInstall(FinaliseIdleCamera, 0x50E760);
    RH_ScopedInstall(SetTargetPlayer, 0x50EB50);
    RH_ScopedInstall(IsTargetValid, 0x517770);
    RH_ScopedInstall(ProcessTargetSelection, 0x517870);
    RH_ScopedInstall(ProcessSlerp, 0x5179E0);
    RH_ScopedInstall(ProcessFOVZoom, 0x517BF0);
    RH_ScopedInstall(Run, 0x51D3E0);
    RH_ScopedInstall(Process, 0x522C80);
    RH_ScopedInstall(IdleCamGeneralProcess, 0x50E690);
}

// 0x517760
CIdleCam::CIdleCam() {
    Init();
}

// 0x50E6D0
void CIdleCam::Init() {
    m_DistStartFOVZoom                         = 15.0f;
    m_ZoomNearest                              = 15.0f;
    m_SlerpDuration                            = 2000.0f;
    m_TimeControlsIdleForIdleToKickIn          = 90000.0f;
    m_TimeToConsiderNonVisibleEntityAsOccluded = 3000.0f;
    m_DistTooClose                             = 4.0f;
    m_DistTooFar                               = 80.0f;
    m_DegreeShakeIdleCam                       = 1.0f;
    m_ShakeBuildUpTime                         = 3000.0f;
    m_ZoomFarthest                             = 70.0f;
    m_DurationFOVZoom                          = 1000.0f;
    m_TargetLOSFramestoReject                  = 14;
    m_TimeBeforeNewZoomIn                      = 12000.0f;
    m_TimeMinimumToLookAtSomething             = 5000.0f;
    m_IncreaseMinimumTimeFactorForZoomedIn     = 2.0f;
    m_LastTimePadTouched                       = 0;
    m_IdleTickerFrames                         = 0;
    Reset(false);
}

// 0x50A160
void CIdleCam::Reset(bool resetControls) {
    m_PositionToSlerpFrom.Reset();
    m_LastIdlePos.Reset();
    m_TimeSlerpStarted               = -1.0f;
    m_TimeIdleCamStarted             = -1.0f;
    m_TimeLastTargetSelected         = -1.0f;
    m_ZoomFrom                       = -1.0f;
    m_ZoomTo                         = -1.0f;
    m_TimeZoomStarted                = -1.0f;
    m_TimeTargetEntityWasLastVisible = -1.0f;
    m_TimeLastZoomIn                 = -1.0f;
    m_Target                         = 0;
    m_ZoomState                      = eIdleCamZoomState::ZOOMED_OUT;
    m_nForceAZoomOut                 = 0;
    m_CurFOV                         = 70.0f;
    m_TargetLOSCounter               = 0;
    m_bHasZoomedIn                   = 0;
    m_SlerpTime                      = 1.0f;

    if (resetControls) {
        CPad::GetPad()->LastTimeTouched = CTimer::GetTimeInMS();
    }
}

// 0x50A200
void CIdleCam::ProcessIdleCamTicker() {
    if (m_LastTimePadTouched == CPad::GetPad(0)->LastTimeTouched) {
        m_IdleTickerFrames += notsa::detail::Ftol(CTimer::ms_fTimeStep * 0.02f * 1000.0f); // 0x858B38, 0x858C4C (NOT `ts * 20`)
    } else {
        m_LastTimePadTouched = CPad::GetPad(0)->LastTimeTouched;
        m_IdleTickerFrames   = 0;
    }
}

// inlined
bool CIdleCam::IsItTimeForIdleCam() {
    // Always false in Android
    return static_cast<float>(m_IdleTickerFrames) > m_TimeControlsIdleForIdleToKickIn;
}

// wrong name?
// 0x50E690
void CIdleCam::IdleCamGeneralProcess() {
    if (!IsItTimeForIdleCam()) {
        g_InterestingEvents.m_b1 = false;
    }

    if (TheCamera.GetActiveCam().m_nMode != MODE_FOLLOWPED) {
        g_InterestingEvents.m_b1    = false;
        gIdleCam.m_IdleTickerFrames = 0;
    }
}

// 0x50EAE0
void CIdleCam::GetLookAtPositionOnTarget(const CEntity* target, CVector& outPos) {
    outPos = target->GetPosition();
    if (target->GetIsTypePed()) {
        switch (target->AsPed()->m_nPedType) {
        case PED_TYPE_CIVFEMALE:
        case PED_TYPE_PROSTITUTE:
            outPos.z += 0.1f;
            break;
        default:
            outPos.z += 0.5f;
            break;
        }
    }
}

// 0x517BF0
void CIdleCam::ProcessFOVZoom(float time) {
    const auto curTimeMs = static_cast<float>(CTimer::GetTimeInMS());

    float zoomNearest  = m_ZoomNearest;
    bool  shouldZoomIn = false;
    if (m_Target) {
        CVector lookAtPos;
        GetLookAtPositionOnTarget(m_Target, lookAtPos);

        // exe: x87, term order z, y, x
        const x87d dx   = (x87d)m_Cam->m_vecSource.x - (x87d)lookAtPos.x;
        const x87d dy   = (x87d)m_Cam->m_vecSource.y - (x87d)lookAtPos.y;
        const x87d dz   = (x87d)m_Cam->m_vecSource.z - (x87d)lookAtPos.z;
        const x87d dist = std::sqrt(dz * dz + dy * dy + dx * dx);

        if (m_Target->GetType() == ENTITY_TYPE_PED) {
            const auto pedType = m_Target->AsPed()->m_nPedType;
            if (pedType == PED_TYPE_PROSTITUTE || pedType == PED_TYPE_CIVFEMALE) {
                shouldZoomIn = true;
                zoomNearest *= 0.5f;
                if (dist < 8.0) {
                    m_nForceAZoomOut = true;
                }
            }
        }
        if (dist > (double)m_DistStartFOVZoom) {
            shouldZoomIn = true;
        }
    }

    if (time >= 1.0f) {
        const auto prevState = m_ZoomState;

        bool  applyZoomTo = false;
        bool  keepStart   = false; // Don't touch `m_TimeZoomStarted` and `m_ZoomFrom`
        float newZoomTo{};

        if (shouldZoomIn) {
            if (m_TimeBeforeNewZoomIn < curTimeMs - m_TimeLastZoomIn) {
                bool isLOSClear = true;
                if (m_Target) {
                    const auto oldIgnore  = CWorld::pIgnoreEntity;
                    CWorld::pIgnoreEntity = m_Target;

                    CVector lookAtPos;
                    GetLookAtPositionOnTarget(m_Target, lookAtPos);
                    isLOSClear = CWorld::GetIsLineOfSightClear(m_Cam->m_vecSource, lookAtPos, true, false, false, true, false, false, true);

                    CWorld::pIgnoreEntity = oldIgnore;
                }

                if (m_TargetLOSCounter > 10 && m_ZoomState == eIdleCamZoomState::ZOOMED_IN) {
                    m_ZoomState = eIdleCamZoomState::ZOOMING_OUT;
                }

                if (m_ZoomState == eIdleCamZoomState::ZOOMED_OUT && !m_bHasZoomedIn && isLOSClear) {
                    m_ZoomState = eIdleCamZoomState::ZOOMING_IN;
                    newZoomTo   = zoomNearest;
                    applyZoomTo = true;
                    keepStart   = prevState == eIdleCamZoomState::ZOOMING_IN;
                }
            }
        } else if (prevState == eIdleCamZoomState::ZOOMED_IN) {
            newZoomTo   = m_ZoomFarthest;
            m_ZoomState = eIdleCamZoomState::ZOOMING_OUT;
            applyZoomTo = true;
        }

        if (applyZoomTo) {
            m_ZoomTo = newZoomTo;
            if (!keepStart) {
                m_TimeZoomStarted = curTimeMs;
                m_ZoomFrom        = m_CurFOV;
            }
        }
    }

    if (m_ZoomState == eIdleCamZoomState::ZOOMED_IN) {
        m_TimeLastZoomIn = curTimeMs;
    }

    if (m_nForceAZoomOut && m_ZoomState == eIdleCamZoomState::ZOOMED_IN) {
        m_ZoomFrom        = m_CurFOV;
        m_TimeZoomStarted = curTimeMs;
        m_ZoomState       = eIdleCamZoomState::ZOOMING_OUT;
        m_ZoomTo          = m_ZoomFarthest;
    }
    m_nForceAZoomOut = false;

    // Interpolates the FOV between `m_ZoomFrom` and `m_ZoomTo`
    const auto InterpolateFOV = [&] {
        const float t = (270.0f - ((curTimeMs - m_TimeZoomStarted) / m_DurationFOVZoom) * 180.0f) * 0.017453292f;
        m_CurFOV = (float)((x87d)(m_ZoomTo - m_ZoomFrom) * ((X87R(x87::sin((double)t) + 1.0)) * (x87d)0.5) + (x87d)m_ZoomFrom); // fsin result stays unrounded on the x87 stack
    };

    switch (m_ZoomState) {
    case eIdleCamZoomState::ZOOMING_IN:
        if (!(std::fabs(m_CurFOV - zoomNearest) < 1.0f)) { // 0x517E06: `fcomp; jp` interpolates on the unordered arm too
            InterpolateFOV();
        } else {
            m_ZoomState      = eIdleCamZoomState::ZOOMED_IN;
            m_bHasZoomedIn   = true;
            m_CurFOV         = zoomNearest;
        }
        break;
    case eIdleCamZoomState::ZOOMING_OUT:
        if (!(std::fabs(m_CurFOV - m_ZoomFarthest) < 1.0f)) {
            InterpolateFOV();
        } else {
            m_ZoomState = eIdleCamZoomState::ZOOMED_OUT;
            m_CurFOV    = m_ZoomFarthest;
        }
        break;
    case eIdleCamZoomState::ZOOMED_IN:
        m_CurFOV = zoomNearest;
        break;
    case eIdleCamZoomState::ZOOMED_OUT:
        m_CurFOV = m_ZoomFarthest;
        break;
    default:
        break;
    }

    m_Cam->m_fFOV = m_CurFOV;
}

// 0x517770
bool CIdleCam::IsTargetValid(CEntity* target) {
    if (!target) {
        return false;
    }

    if (target == FindPlayerPed()) {
        return true;
    }
    CVector lookAtPos{};
    GetLookAtPositionOnTarget(target, lookAtPos);

    // exe: x87, term order z, y, x
    const x87d dx   = (x87d)m_Cam->m_vecSource.x - (x87d)lookAtPos.x;
    const x87d dy   = (x87d)m_Cam->m_vecSource.y - (x87d)lookAtPos.y;
    const x87d dz   = (x87d)m_Cam->m_vecSource.z - (x87d)lookAtPos.z;
    const x87d dist = std::sqrt(dz * dz + dy * dy + dx * dx);
    if (dist < (double)m_DistTooClose || dist > (double)m_DistTooFar) {
        return false;
    }

    if (!(m_SlerpTime >= 1.0f)) { // 0x517804: `fcomp 1.0; test ah,1; jne` - taken for < and for NaN
        return true;
    }

    const auto oldIgnore  = CWorld::pIgnoreEntity;
    CWorld::pIgnoreEntity = target;
    notsa::ScopeGuard _([&]{ CWorld::pIgnoreEntity = oldIgnore; });

    if (CWorld::GetIsLineOfSightClear(
        m_Cam->m_vecSource,
        lookAtPos,
        true,
        false,
        false,
        true,
        false,
        false,
        true
    )) {
        return true;
    }

    return m_TargetLOSCounter++ <= m_TargetLOSFramestoReject; // exe: `jg` => false only if the old counter was > frames
}

// 0x50A280
void CIdleCam::SetTarget(CEntity* target) {
    const auto time = static_cast<float>(CTimer::GetTimeInMS());
    if (m_Target) {
        m_PositionToSlerpFrom = m_LastIdlePos;
    } else {
        m_PositionToSlerpFrom = m_Cam->m_vecSource + m_Cam->m_vecFront;
    }

    CEntity::ChangeEntityReference(m_Target, target);

    m_TimeSlerpStarted       = time;
    m_TimeLastTargetSelected = time;
    m_TargetLOSCounter       = 0;
    m_bHasZoomedIn           = false;
}

// 0x50EB50
void CIdleCam::SetTargetPlayer() {
    SetTarget(FindPlayerPed());
    m_nForceAZoomOut = true;
}

// 0x517870
void CIdleCam::ProcessTargetSelection() {
    auto timeDelta = static_cast<float>(CTimer::GetTimeInMS()) - m_TimeLastTargetSelected;
    if (m_ZoomState != eIdleCamZoomState::ZOOMED_OUT && m_TargetLOSCounter <= 0) {
        timeDelta /= m_IncreaseMinimumTimeFactorForZoomedIn;
    }

    if (timeDelta > m_TimeMinimumToLookAtSomething) {
        g_InterestingEvents.InvalidateNonVisibleEvents();
        auto* event = g_InterestingEvents.GetInterestingEvent();

        if (event) {
            auto* eventEntity = event->entity;
            if (m_Target != eventEntity) {
                if (IsTargetValid(eventEntity)) {
                    if (m_ZoomState == eIdleCamZoomState::ZOOMED_OUT) {
                        SetTarget(eventEntity);
                    } else {
                        m_nForceAZoomOut = true;
                    }
                }
            } else if (!IsTargetValid(eventEntity)) {
                g_InterestingEvents.InvalidateEvent(event);
            }
        } else if (!m_Target || !IsTargetValid(m_Target) && m_Target != FindPlayerPed()) {
            if (m_ZoomState == eIdleCamZoomState::ZOOMED_OUT) {
                SetTargetPlayer();
            } else {
                m_nForceAZoomOut = true;
            }
        }
    }

    if (!m_Target) {
        // The exe stores the player into `m_Target` directly (no reference registration) BEFORE calling `SetTarget`,
        // so `SetTarget` takes its "has a target" branch (slerps from `m_LastIdlePos`) and cleans up a reference that was never registered.
        m_Target         = FindPlayerPed();
        m_nForceAZoomOut = true;
        SetTarget(FindPlayerPed());
        m_nForceAZoomOut = true;
    }

    if (!IsTargetValid(m_Target) && timeDelta > m_TimeMinimumToLookAtSomething) {
        m_nForceAZoomOut = true;
        if (m_ZoomState == eIdleCamZoomState::ZOOMED_OUT || m_TargetLOSCounter > 0) {
            SetTargetPlayer();
        }
    }

    if (m_TargetLOSCounter > m_TargetLOSFramestoReject) {
        SetTargetPlayer();
    }
}

#if defined(_MSC_VER) && !defined(__clang__) && defined(_M_IX86)
// (fsin(x) + 1) * 0.5 on the x87 stack: the extended-precision sine must not be rounded to double before the `+ 1` (the sine is within 1e-15 of -1 here)
static double X87SinP1Half(double x) {
    const float one = 1.0f, half = 0.5f; // 0x858624, 0x858B8C
    __asm {
        fld qword ptr [x]
        fsin
        fadd dword ptr [one]
        fmul dword ptr [half]
        fstp qword ptr [x]
    }
    return x;
}
#elif defined(NOTSA_PORTABLE)
static double X87SinP1Half(double x) { return notsa::fp::sites::SinP1Half(x); }
#else
static double X87SinP1Half(double x) { return (x87::sin(x) + 1.0) * 0.5; }
#endif

// 0x5179E0
float CIdleCam::ProcessSlerp(float& outX, float& outZ) {
    const auto beginTime = CTimer::GetTimeInMS();

    CVector lookAtPos{};
    if (m_TargetLOSCounter >= m_TargetLOSFramestoReject) {
        lookAtPos = m_LastIdlePos;
    } else {
        GetLookAtPositionOnTarget(m_Target, lookAtPos);
    }

    // exe: `GetATanOfXY` leaves its result unrounded on the x87 stack; only the first atan of each vector (+ pi) and the 2nd atan of the
    // slerp-from vector are spilled to float, the 2nd atan of the look-at vector stays in extended precision until the final store
    CSROW("cs.idle.slerp0", "lookAt=%s,%s,%s losCounter=%d losReject=%d slerpFrom=%s,%s,%s lastIdlePos=%s,%s,%s camSrc=%s,%s,%s target=%p beginTime=%u timeLastTargetSelected=%s slerpDuration=%s", CS3(lookAtPos), (int)m_TargetLOSCounter, (int)m_TargetLOSFramestoReject, CS3(m_PositionToSlerpFrom), CS3(m_LastIdlePos), CS3(m_Cam->m_vecSource), (const void*)m_Target, (unsigned)beginTime, CSF(m_TimeLastTargetSelected), CSF(m_SlerpDuration)); // BOOTLOG159 (log only, pure reads)
    const CVector fromVec = m_PositionToSlerpFrom - m_Cam->m_vecSource;
    // exe: x*x + y*y stays on the x87 stack (extended exponent range, no float overflow) and only the sqrt is spilled to float
    const auto Mag2D = [](const CVector& v) { return (float)std::sqrt((x87d)v.x * (x87d)v.x + (x87d)v.y * (x87d)v.y); };
    const CVector toVec   = lookAtPos - m_Cam->m_vecSource;
    float  slerpAtan      = (float)(X87R(CGeneral::GetATanOfXYExt(fromVec.x, fromVec.y) + 3.1415927f));
    float  slerpDistAtan  = (float)CGeneral::GetATanOfXYExt(Mag2D(fromVec), fromVec.z);
    float  lookAtAtan     = (float)(X87R(CGeneral::GetATanOfXYExt(toVec.x, toVec.y) + 3.1415927f));
    double lookAtDistAtan = CGeneral::GetATanOfXYExt(Mag2D(toVec), toVec.z);

    constexpr float PI_F     = 3.1415927f; // 0x858CB8
    constexpr float TWO_PI_F = 6.2831855f; // 0x858CBC
    const auto ClampAngle = [&](auto& angle, auto diff) {
        if (diff > PI_F) {
            angle -= TWO_PI_F;
        } else if (diff < -PI_F) { // 0x858CC0
            angle += TWO_PI_F;
        }
    };

    ClampAngle(lookAtDistAtan, X87R(lookAtDistAtan - (double)slerpDistAtan));
    ClampAngle(lookAtAtan, lookAtAtan - slerpAtan);

    float slerpT = ((float)beginTime - m_TimeLastTargetSelected) / m_SlerpDuration;
    if (slerpT > 1.0f) { // `fcomp 1.0; jne` => NaN stays NaN
        slerpT = 1.0f;
    }
    // exe: (sin((270 - slerpT * 180) * 0.017453292) + 1) * 0.5  (0x859070, 0x85A994, 0x8595EC)
    // `fsin` is used directly: for |x| >= 2^63 it sets C2 and leaves the operand unchanged (the exe does not reduce), unlike the CRT's sin
    const double lerpT = X87SinP1Half((double)((270.0f - slerpT * 180.0f) * 0.017453292f)); // stays unrounded on the x87 stack

    // NOTE: NOT the common.h `lerp` (that one is `to * t + from * (1 - t)`); the exe computes `(to - from) * t + from`
    outX = (float)(X87R((X87R(lookAtDistAtan - (double)slerpDistAtan)) * lerpT) + (x87d)slerpDistAtan);
    outZ = (float)(X87R(((x87d)lookAtAtan - (x87d)slerpAtan) * lerpT) + (x87d)slerpAtan);
    CSROW("cs.idle.slerp1", "slerpAtan=%s slerpDistAtan=%s lookAtAtan=%s lookAtDistAtan=%s/%.17g slerpT=%s lerpT=%s/%.17g outX=%s outZ=%s", CSF(slerpAtan), CSF(slerpDistAtan), CSF(lookAtAtan), CSF((float)lookAtDistAtan), (double)lookAtDistAtan, CSF(slerpT), CSF((float)lerpT), (double)lerpT, CSF(outX), CSF(outZ)); // BOOTLOG159 (log only, pure reads)
    return slerpT;
}

// 0x50E760
void CIdleCam::FinaliseIdleCamera(float curAngleX, float curAngleY, float shakeDegree) {
    // NOTE: the original declaration here was `auto &vecFwd = ..., vecUp = ...;` => `vecUp` was a COPY
    auto& vecFwd = m_Cam->m_vecFront;
    auto& vecUp  = m_Cam->m_vecUp;
    CSROW("cs.idle.fin0", "curAngleX=%s curAngleY=%s shakeDegree=%s degreeShake=%s frontIn=%s,%s,%s upIn=%s,%s,%s src=%s,%s,%s", CSF(curAngleX), CSF(curAngleY), CSF(shakeDegree), CSF(m_DegreeShakeIdleCam), CS3(vecFwd), CS3(vecUp), CS3(m_Cam->m_vecSource)); // BOOTLOG159 (log only, pure reads)

    // x87: the products stay unrounded until the float store
    vecFwd = CVector{
        (float)-(X87R(x87::cos((double)curAngleY) * x87::cos((double)curAngleX))),
        (float)-(X87R(x87::sin((double)curAngleY) * x87::cos((double)curAngleX))),
        (float)x87::sin((double)curAngleX)
    };
    CSROW("cs.idle.fin1", "frontSinCos=%s,%s,%s", CS3(vecFwd)); // BOOTLOG159 (log only, pure reads)
    vecFwd.Normalise();
    m_LastIdlePos = vecFwd + m_Cam->m_vecSource;
    CSROW("cs.idle.fin2", "frontNorm=%s,%s,%s lastIdlePos=%s,%s,%s", CS3(vecFwd), CS3(m_LastIdlePos)); // BOOTLOG159 (log only, pure reads)

    auto& hs = gHandShaker[0];
    hs.Process(shakeDegree * m_DegreeShakeIdleCam); // exe: `shake * m_DegreeShakeIdleCam`
    const float angle = (hs.m_ang.z * m_DegreeShakeIdleCam) * shakeDegree;
    CSROW("cs.idle.fin3", "hsAng=%s,%s,%s angle=%s resultMat.right=%s,%s,%s resultMat.fwd=%s,%s,%s resultMat.up=%s,%s,%s", CS3(hs.m_ang), CSF(angle), CS3(hs.m_resultMat.GetRight()), CS3(hs.m_resultMat.GetForward()), CS3(hs.m_resultMat.GetUp())); // BOOTLOG159 (log only, pure reads)
    vecFwd = hs.m_resultMat.InverseTransformVector(vecFwd); // 0x59C810 `Multiply3x3(out, v, m)` (NOT TransformPoint)
    CSROW("cs.idle.fin4", "frontShaken=%s,%s,%s", CS3(vecFwd)); // BOOTLOG159 (log only, pure reads)

    vecUp.Set((float)x87::sin((double)angle), 0.0f, (float)x87::cos((double)angle));

    // The exe orthonormalises the 3 times: (a) with the shaken up vector, (b) after resetting `up` to (0, 0, 1)
    const auto Orthonormalise = [&] {
        auto rightDir = CrossProduct(vecFwd, vecUp);
        rightDir.Normalise();
        vecUp = CrossProduct(rightDir, vecFwd);
    };
    const auto FixDegenerateFront = [&] {
        if (vecFwd.x == 0.0f && vecFwd.y == 0.0f) {
            vecFwd.x = vecFwd.y = 0.0001f; // 0x38D1B717
        }
    };

    Orthonormalise();
    FixDegenerateFront();
    Orthonormalise();

    CSROW("cs.idle.fin5", "afterOrtho2 front=%s,%s,%s up=%s,%s,%s", CS3(vecFwd), CS3(vecUp)); // BOOTLOG159 (log only, pure reads)
    vecUp.Set(0.0f, 0.0f, 1.0f);
    vecFwd.Normalise();
    CSROW("cs.idle.fin6", "frontNormAgain=%s,%s,%s", CS3(vecFwd)); // BOOTLOG159 (log only, pure reads)
    FixDegenerateFront();
    Orthonormalise();
    CSROW("cs.idle.fin7", "final front=%s,%s,%s up=%s,%s,%s", CS3(vecFwd), CS3(vecUp)); // BOOTLOG159 (log only, pure reads)
    // (no `GetVectorsReadyForRW` here: the exe doesn't call it)
}

// 0x51D3E0
void CIdleCam::Run() {
    const auto beginTime = CTimer::GetTimeInMS();
    ProcessTargetSelection();
    CSROW("cs.idle.run", "target=%p zoomState=%d curFOV=%s timeIdleStarted=%s timeLastTargetSelected=%s slerpDuration=%s shakeBuildUp=%s", (const void*)m_Target, (int)m_ZoomState, CSF(m_CurFOV), CSF(m_TimeIdleCamStarted), CSF(m_TimeLastTargetSelected), CSF(m_SlerpDuration), CSF(m_ShakeBuildUpTime)); // BOOTLOG159 (log only, pure reads)

    float angleX{}, angleZ{};
    m_SlerpTime = ProcessSlerp(angleX, angleZ);
    ProcessFOVZoom(m_SlerpTime);

    const auto delta = beginTime - m_TimeIdleCamStarted;
    FinaliseIdleCamera(angleX, angleZ, delta < m_ShakeBuildUpTime ? delta / m_ShakeBuildUpTime : 1.f);
}

// 0x522C80
bool CIdleCam::Process() {
    ProcessIdleCamTicker();
    if (!IsItTimeForIdleCam()) {
        CSROW("cs.idle.no", "idle cam not kicked in: tickerFrames=%d kickIn=%s", (int)m_IdleTickerFrames, CSF(m_TimeControlsIdleForIdleToKickIn)); // BOOTLOG159 (log only, pure reads)
        return false;
    }

    m_Cam = &TheCamera.GetActiveCam();
    if (m_LastFrameProcessed < CTimer::GetFrameCounter() - 1) {
        g_InterestingEvents.m_b1 = true;
        Reset(false);
        m_TimeIdleCamStarted = static_cast<float>(CTimer::GetTimeInMS());
        SetTarget(FindPlayerPed());
        m_nForceAZoomOut = true;
    }
    m_LastFrameProcessed = CTimer::GetFrameCounter();
    CSROW("cs.idle.proc", "idleCam ran: tickerFrames=%d kickIn=%s fc=%u", (int)m_IdleTickerFrames, CSF(m_TimeControlsIdleForIdleToKickIn), (unsigned)m_LastFrameProcessed); // BOOTLOG159 (log only, pure reads)
    Run();
    gbCineyCamProcessedOnFrame = m_LastFrameProcessed;
    return true;
}
