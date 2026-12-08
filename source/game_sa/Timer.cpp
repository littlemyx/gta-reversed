/*
    Plugin-SDK file
    Authors: GTA Community. See more here
    https://github.com/DK22Pac/plugin-sdk
    Do not delete this comment block. Respect others' work!
*/
#include "StdInc.h"

#include "oswrapper.h"
#include "portable/statehash.h"
#include "platform.h"
#ifdef NOTSA_STANDALONE_RUN
#include "standalone/Lockstep.h"
#endif


void CTimer::InjectHooks()
{
    RH_ScopedClass(CTimer);
    RH_ScopedCategoryGlobal();

    RH_ScopedInstall(Initialise, 0x5617E0);
    RH_ScopedInstall(Shutdown, 0x5618C0);
    RH_ScopedInstall(Suspend, 0x5619D0);
    RH_ScopedInstall(Resume, 0x561A00);
    RH_ScopedInstall(Stop, 0x561AA0);
    RH_ScopedInstall(StartUserPause, 0x561AF0);
    RH_ScopedInstall(EndUserPause, 0x561B00);
    RH_ScopedInstall(GetCyclesPerMillisecond, 0x561A40);
    RH_ScopedInstall(GetCyclesPerFrame, 0x561A50);
    RH_ScopedInstall(GetCurrentTimeInCycles, 0x561A80);
    RH_ScopedInstall(GetIsSlowMotionActive, 0x561AD0);
    RH_ScopedInstall(UpdateVariables, 0x5618D0);
    RH_ScopedInstall(Update, 0x561B10);

    RH_ScopedGlobalInstall(GetMillisecondTime, 0x5617C0);
}

// 64-bit RsTimer wrapper
// 0x5617C0
uint64 GetMillisecondTime() {
    return RsTimer(); // 0x619410 (the original zero-extends the result: XOR EDX, EDX)
}

// 0x5617E0
void CTimer::Initialise()
{
    m_UserPause = false;
    m_CodePause = false;
    bSlowMotionActive = false;
    bSkipProcessThisFrame = false;

    m_snTimeInMilliseconds = 0;
    m_snTimeInMillisecondsPauseMode = 1;
    m_snTimeInMillisecondsNonClipped = 1;
    m_snPreviousTimeInMilliseconds = 0;
    m_snPPreviousTimeInMilliseconds = 0;
    m_snPPPreviousTimeInMilliseconds = 0;
    m_snPPPPreviousTimeInMilliseconds = 0;
    m_snPreviousTimeInMillisecondsNonClipped = 0;

    m_snRenderTimerPauseCount = 0;

    m_FrameCounter = 0;
    m_sbEnableTimeDebug = false;
    game_FPS = 0.0f;

    ms_fTimeScale = 1.0f;
    ms_fSlowMotionScale = -1.0f; // unused
    ms_fTimeStep = 1.0f;
    ms_fOldTimeStep = 1.0f;

    TimerFunction_t timerFunc;
    auto frequency = GetOSWPerformanceFrequency();
    if (frequency) {
        timerFunc = GetOSWPerformanceTime;
        m_snTimerDivider = (uint32)(frequency / 1000);
    } else {
        timerFunc = GetMillisecondTime;
        m_snTimerDivider = 1;
    }
#ifdef NOTSA_STANDALONE_RUN
    if (notsa::lockstep::PinTimer()) { timerFunc = notsa::lockstep::TimerFn; } // REPLAY-DIFF pin bit 2
#endif
    ms_fnTimerFunction = timerFunc;
#ifdef NOTSA_STANDALONE_RUN
    notsa::lockstep::FrameRead();
#endif
    m_snRenderStartTime = timerFunc();
}

// 0x5618C0
void CTimer::Shutdown() {
    m_sbEnableTimeDebug = false;
}

// 0x5619D0
void CTimer::Suspend()
{
    if (m_sbEnableTimeDebug)
    {
        if (++m_snRenderTimerPauseCount <= 1)
            m_snRenderPauseTime = ms_fnTimerFunction();
    }
}

// 0x561A00
void CTimer::Resume()
{
    if (m_sbEnableTimeDebug)
    {
        if (!--m_snRenderTimerPauseCount) {
            m_snRenderStartTime = ms_fnTimerFunction() - m_snRenderPauseTime + m_snRenderStartTime;
        }
    }
}

// 0x561AA0
void CTimer::Stop()
{
    m_snPPPPreviousTimeInMilliseconds = m_snTimeInMilliseconds;
    m_snPPPreviousTimeInMilliseconds = m_snTimeInMilliseconds;
    m_snPPreviousTimeInMilliseconds = m_snTimeInMilliseconds;
    m_snPreviousTimeInMilliseconds = m_snTimeInMilliseconds;
    m_sbEnableTimeDebug = false;
    m_snPreviousTimeInMillisecondsNonClipped = m_snTimeInMillisecondsNonClipped;
}

// 0x561AF0
void CTimer::StartUserPause()
{
    m_UserPause = true;
}

// 0x561B00
void CTimer::EndUserPause()
{
    m_UserPause = false;
}

// 0x561A40
uint32 CTimer::GetCyclesPerMillisecond()
{
    return m_snTimerDivider;
}

// cycles per ms * 20
// 0x561A50
uint32 CTimer::GetCyclesPerFrame()
{
    return NOTSA_FTOL(uint32, (float)m_snTimerDivider * 20.0f);
}

// 0x561A80
uint32 CTimer::GetCurrentTimeInCycles()
{
    // TODO: Make it use 64-bit timestamps.
    return (uint32)(GetOSWPerformanceTime() - m_snRenderStartTime);
}

// 0x561AD0
bool CTimer::GetIsSlowMotionActive()
{
    return ms_fTimeScale < 1.0f;
}

// 0x5618D0
void CTimer::UpdateVariables(float timeElapsed)
{
    /* Izzotop: from IDA directly to here (tested)
    float step = timeStep / float(m_snTimerDivider);
    m_snTimeInMillisecondsNonClipped += (uint32)(step);
    ms_fTimeStepNonClipped = step * 0.05f; // step / 20.0f;

    if (step > 300.f) {
        step = 300.f;
    }
    m_snTimeInMilliseconds += (uint32)(step);

    if (ms_fTimeStepNonClipped < 0.01f &&
        !GetIsPaused() &&
        !CSpecialFX::bSnapShotActive
    ) {
        ms_fTimeStepNonClipped = 0.01f;
    }

    ms_fOldTimeStep = ms_fTimeStep;

    if (ms_fTimeStepNonClipped > 3.0f) {
        ms_fTimeStep = 3.0f;
    } else if (ms_fTimeStepNonClipped > 0.00001f) {
        ms_fTimeStep = ms_fTimeStepNonClipped;
    } else {
        ms_fTimeStep = 0.00001f;
    }
    */

    // 0x5618D0, the exe's x87 form: frameDelta stays on the stack (extended); the non-clipped clock is `_ftol(clock + frameDelta)` (NOT clock + (uint32)frameDelta),
    // the step is `frameDelta * 0.05f` (not `/ 20`), the clipped clock adds `min_unsigned((uint32)_ftol(frameDelta), 300)`
    // uint32 -> x87: `fild` (signed) and, for values >= 2^31, `fadd 2^32` (rounded to the current precision control, which is what the exe does at PC=24)
    const auto u32ToX87 = [](uint32 v) { x87d d = (x87d)(int32)v; if ((int32)v < 0) d += 4294967296.0f; return d; };
    const x87d frameDelta = X87R((x87d)timeElapsed / u32ToX87(m_snTimerDivider));
    m_snTimeInMillisecondsNonClipped = (uint32)NOTSA_FTOL(int32, X87R(u32ToX87(m_snTimeInMillisecondsNonClipped) + frameDelta));
    ms_fTimeStepNonClipped = (float)(frameDelta * 0.05f);

    const uint32 clipped = (uint32)NOTSA_FTOL(int32, frameDelta);
    m_snTimeInMilliseconds += clipped > 300u ? 300u : clipped;

    if (ms_fTimeStepNonClipped < 0.01f && !m_UserPause && !m_CodePause && !CSpecialFX::bSnapShotActive) {
        // Make it be something at least, to avoid division by 0
        ms_fTimeStepNonClipped = 0.01f;
    }

    ms_fOldTimeStep = ms_fTimeStep;
    // `step < 3 ? step : 3` (NaN -> 3), then `step > 1e-5 ? step : 1e-5`
    const float step = ms_fTimeStepNonClipped < 3.0f ? ms_fTimeStepNonClipped : 3.0f;
    SetTimeStep(step > 0.00001f ? step : 0.00001f);
}

// 0x561B10
void CTimer::Update() {
    ZoneScoped;

    if (!ms_fnTimerFunction)
        return;

    m_sbEnableTimeDebug = true;
    game_FPS = float(1000.0f / float(m_snTimeInMillisecondsNonClipped - m_snPreviousTimeInMillisecondsNonClipped));

    // Update history
    m_snPPPPreviousTimeInMilliseconds = m_snPPPreviousTimeInMilliseconds;
    m_snPPPreviousTimeInMilliseconds = m_snPPreviousTimeInMilliseconds;
    m_snPPreviousTimeInMilliseconds = m_snPreviousTimeInMilliseconds;
    m_snPreviousTimeInMilliseconds = m_snTimeInMilliseconds;

    m_snPreviousTimeInMillisecondsNonClipped = m_snTimeInMillisecondsNonClipped;

#ifdef NOTSA_STANDALONE_RUN
    notsa::lockstep::Tick(); // REPLAY-DIFF: one trace line per frame, at the same point as the original's timer-function call
#endif
    const uint64 nRenderTimeBefore = m_snRenderStartTime;
    m_snRenderStartTime = ms_fnTimerFunction();
    auto fTimeDelta = float(m_snRenderStartTime - nRenderTimeBefore);
#ifdef NOTSA_STATEHASH
    const float scale82 = ms_fTimeScale; const bool paused82 = GetIsPaused(); const float raw82 = fTimeDelta; // BOOTLOG82
#endif
    if (!GetIsPaused())
        fTimeDelta *= ms_fTimeScale;
#ifdef NOTSA_STATEHASH
    const float delta82 = fTimeDelta; // BOOTLOG82
#endif

    // exe 0x561BF6-0x561C3A: `_ftol(pauseMode + delta / divider)` - the sum is rounded to 24 bits (PC24) and truncated as a whole (NOT pauseMode += (uint32)(delta / divider))
    {
        const auto u32ToX87 = [](uint32 v) { x87d d = (x87d)(int32)v; if ((int32)v < 0) d += 4294967296.0f; return d; };
        m_snTimeInMillisecondsPauseMode = (uint32)NOTSA_FTOL(int32, X87R(u32ToX87(m_snTimeInMillisecondsPauseMode) + X87R((x87d)fTimeDelta / u32ToX87(m_snTimerDivider))));
    }
    if (GetIsPaused())
        fTimeDelta = 0.0f;

    UpdateVariables(fTimeDelta);
    m_FrameCounter++;
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLogTimer();
    if (notsa::rr::Tm82Want()) { // BOOTLOG82 (log only, pure reads)
        const auto u32ToX87 = [](uint32 v) { x87d d = (x87d)(int32)v; if ((int32)v < 0) d += 4294967296.0f; return d; };
        const float frameDelta82 = (float)X87R((x87d)fTimeDelta / u32ToX87(m_snTimerDivider)); // same quotient as UpdateVariables (after the pause zeroing)
        notsa::rr::BootLog82("raw=%llu rawF=%s paused=%d scaleIn=%s scaleOut=%s fTimeDelta=%s divider=%u frameDelta=%s step=%s stepNC=%s oldStep=%s ms=%u msnc=%u",
            (unsigned long long)(m_snRenderStartTime - nRenderTimeBefore), notsa::rr::BootLog13F(raw82), (int)paused82, notsa::rr::BootLog13F(scale82), notsa::rr::BootLog13F(ms_fTimeScale),
            notsa::rr::BootLog13F(delta82), (unsigned)m_snTimerDivider, notsa::rr::BootLog13F(frameDelta82), notsa::rr::BootLog13F(ms_fTimeStep), notsa::rr::BootLog13F(ms_fTimeStepNonClipped),
            notsa::rr::BootLog13F(ms_fOldTimeStep), (unsigned)m_snTimeInMilliseconds, (unsigned)m_snTimeInMillisecondsNonClipped);
    }
#endif
}
