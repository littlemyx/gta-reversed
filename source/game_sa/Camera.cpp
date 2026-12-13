#include "StdInc.h"

#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#define CAM26(tag, names, ...) notsa::rr::BootLog26Cam(tag, names, { __VA_ARGS__ }) // BOOTLOG26 (log only)
#ifdef _MSC_VER
#include <intrin.h>
#define CAM26RA(tag) notsa::rr::BootLog26Ra(tag, _ReturnAddress()) // BOOTLOG27 (log only)
#else
#define CAM26RA(tag) notsa::rr::BootLog26Ra(tag, __builtin_return_address(0))
#endif
#else
#define CAM26(...)
#define CAM26RA(...)
#endif
#include "Camera.h"
#include "portable/sh7log.h"

#include "TaskSimpleGangDriveBy.h"
#include "TaskSimpleHoldEntity.h"
#include "TaskSimpleDuck.h"
#include "Hud.h"
#include "HandShaker.h"
#include "FileLoader.h"
#include "MBlur.h"
#include "Garages.h"
#include "PostEffects.h"
#include "TaskSimpleSwim.h"
#include "TaskSimpleArrestPed.h"

#include <numbers>
#include "game_sa/DetachedShared.h"
#ifdef NOTSA_STATEHASH
// BOOTLOG86 (log only, pure reads): camera transition state; `extra` is the row's own fields
static void Ct86Row(const CCamera& c, const char* tag, const char* extra) {
    if (!notsa::rr::Ct86Want()) return;
    const auto F = &notsa::rr::BootLog13F;
    const auto& cam = c.m_aCams[c.m_nActiveCam];
    notsa::rr::BootLog86(tag,
        "timeInMS=%u tStart=%u dur=%u just=%d state=%d frac=%s startSrc=%s,%s,%s srcSpeedStart=%s,%s,%s srcWhen=%s,%s,%s cam=%d mode=%d "
        "camSrc=%s,%s,%s camSrcSpeed=%s,%s,%s camTgtSpeed=%s,%s,%s %s",
        (unsigned)CTimer::GetTimeInMS(), (unsigned)c.m_nTimeTransitionStart, (unsigned)c.m_nTransitionDuration, (int)c.m_bTransitionJUSTStarted, (int)c.m_bTransitionState,
        F(c.m_fFractionInterToStopMoving),
        F(c.m_vecStartingSourceForInterPol.x), F(c.m_vecStartingSourceForInterPol.y), F(c.m_vecStartingSourceForInterPol.z),
        F(c.m_vecSourceSpeedAtStartInter.x), F(c.m_vecSourceSpeedAtStartInter.y), F(c.m_vecSourceSpeedAtStartInter.z),
        F(c.m_vecSourceWhenInterPol.x), F(c.m_vecSourceWhenInterPol.y), F(c.m_vecSourceWhenInterPol.z),
        (int)c.m_nActiveCam, (int)cam.m_nMode,
        F(cam.m_vecSource.x), F(cam.m_vecSource.y), F(cam.m_vecSource.z),
        F(cam.m_vecSourceSpeedOverOneFrame.x), F(cam.m_vecSourceSpeedOverOneFrame.y), F(cam.m_vecSourceSpeedOverOneFrame.z),
        F(cam.m_vecTargetSpeedOverOneFrame.x), F(cam.m_vecTargetSpeedOverOneFrame.y), F(cam.m_vecTargetSpeedOverOneFrame.z),
        extra);
}
static const char* Ct86Vec(char (&buf)[160], const char* name, const CVector& v) {
    std::snprintf(buf, sizeof buf, "%s=%s,%s,%s", name, notsa::rr::BootLog13F(v.x), notsa::rr::BootLog13F(v.y), notsa::rr::BootLog13F(v.z));
    return buf;
}
// BOOTLOG86 X rows (log only, pure reads): CCamera::Process transition-branch steps; up to four named vectors appended to the Ct86Row fields
static void Ct86X(const CCamera& c, const char* tag, std::initializer_list<std::pair<const char*, CVector>> vs, const char* pre = "") {
    if (!notsa::rr::Ct86Want()) return;
    char b[900]; size_t o = (size_t)std::snprintf(b, sizeof b, "%s", pre);
    for (const auto& [n, v] : vs) { char t[160]; Ct86Vec(t, n, v); o += (size_t)std::snprintf(b + o, o < sizeof b ? sizeof b - o : 0, "%s%s", o ? " " : "", t); if (o >= sizeof b) break; }
    Ct86Row(c, tag, b);
}
#endif
#line 18

// The exe loads the ms timer with `fild dword` (SIGNED) and adds 2^32 when it is negative (the add rounds to the current precision, PC24 in game mode), then keeps the value unrounded on the FPU
// stack for the following fst / fadd / fcom (CCamera::VectorMoveLinear, LerpFOV, AddShakeSimple, ProcessVector*Linear, ProcessFOVLerp: 0x50D160 ...).
static double ExeTimeMS() {
    const auto ms = static_cast<int32>(CTimer::GetTimeInMS());
    x87d t = static_cast<x87d>(ms);
    if (ms < 0) {
        t += (x87d)4294967296.0;
    }
    return t;
}

NOTSA_GLOBAL(TheCamera, 0xB6F028, (CCamera), {}); VALIDATE_SIZE(TheCamera, 3448);
NOTSA_GLOBAL(gbModelViewer, 0xBA6728, (bool), {});
NOTSA_GLOBAL(gbCineyCamMessageDisplayed, 0x8CC381, (int8), { 2 }); // 2
NOTSA_GLOBAL(gCameraDirection, 0x8CC384, (int32), { 3 });         // 3
NOTSA_GLOBAL(gCameraMode, 0x8CC388, (eCamMode), { static_cast<eCamMode>(0xFFFF) }); // -1 (the exe accesses 4 bytes, 0xFFFFFFFF; the repo's eCamMode is 16 bit)
NOTSA_GLOBAL(gLastTime2PlayerCameraWasOK, 0xB6EC24, (uint32), {});    // 0
NOTSA_GLOBAL(gLastTime2PlayerCameraCollided, 0xB6EC28, (uint32), {}); // 0
NOTSA_GLOBAL(gPlayerPedVisible, 0x8CC380, (bool), { true }); // true
NOTSA_GLOBAL(gCurCamColVars, 0x8CCB80, (uint8), { 5 });
NOTSA_GLOBAL_ALIAS(gCurDistForCam, 0x8CCB84, (float), notsa::shared::CurDistForCam);
NOTSA_GLOBAL(gpCamColVars, 0xB6FE88, (float*), { &gCamColVars[5][0] }); // row 5 = the initial gCurCamColVars (exe image: 0x8CC958 = 0x8CC8E0 + 5 * 24)
// 0x509AE0 - defined (and hooked) in Cam.cpp
void WellBufferMe(float target, float& valueToChange, float& speedSoFar, float topSpeed, float speedStep, bool isAnAngle);
static NOTSA_GLOBAL_ALIAS(gCamColLastRadius, 0xB6EC6C, (float), notsa::shared::CamColLastRadius);
NOTSA_GLOBAL(gCamColVars, 0x8CC8E0, (float[28][6]), {
    { 1.0f, 3.0f, 0.1f, 0.75f, 0.04f, 0.2f }, { 0.65f, 3.0f, 0.1f, 0.3f, 0.05f, 0.2f }, { 0.65f, 3.0f, 0.1f, 0.3f, 0.05f,
    0.2f }, { 0.65f, 3.0f, 0.1f, 0.3f, 0.05f, 0.2f }, { 0.65f, 3.0f, 0.1f, 0.5f, 0.05f, 0.2f }, { 0.65f, 3.0f, 0.1f, 0.3f,
    0.05f, 0.2f }, { 0.65f, 3.0f, 0.05f, 0.3f, 0.05f, 0.2f }, { 0.65f, 3.0f, 0.1f, 0.5f, 0.05f, 0.2f }, { 0.65f, 3.0f,
    0.1f, 0.3f, 0.05f, 0.2f }, { 0.65f, 3.0f, 0.05f, 0.3f, 0.05f, 0.2f }, { 0.65f, 0.65f, 0.1f, 0.1f, 0.05f, 0.1f },
    { 0.65f, 0.65f, 0.1f, 0.1f, 0.05f, 0.1f }, { 0.65f, 0.65f, 0.1f, 0.1f, 0.05f, 0.1f }, { 0.65f, 0.65f, 0.07f, 0.3f,
    0.05f, 0.1f }, { 0.65f, 0.65f, 0.05f, 0.3f, 0.05f, 0.1f }, { 0.65f, 0.65f, 0.02f, 0.3f, 0.05f, 0.1f }, { 0.65f, 3.0f,
    0.1f, 0.1f, 0.05f, 0.1f }, { 0.65f, 3.0f, 0.1f, 0.1f, 0.05f, 0.1f }, { 0.65f, 3.0f, 0.1f, 0.1f, 0.05f, 0.1f },
    { 0.65f, 3.0f, 0.1f, 0.1f, 0.05f, 0.1f }, { 0.65f, 3.0f, 0.1f, 0.1f, 0.05f, 0.1f }, { 0.65f, 3.0f, 0.1f, 0.1f, 0.05f,
    0.1f }, { 0.65f, 0.25f, 0.1f, 0.1f, 0.05f, 0.1f }, { 0.65f, 0.65f, 0.1f, 0.1f, 0.05f, 0.1f }, { 0.65f, 0.65f, 0.1f,
    0.1f, 0.05f, 0.1f }, { 0.65f, 0.65f, 0.1f, 0.1f, 0.05f, 0.1f }, { 0.65f, 0.65f, 0.1f, 0.1f, 0.05f, 0.1f }, { 0.65f,
    0.65f, 0.1f, 0.1f, 0.05f, 0.1f }
});
#line 34
// Set if the cam mode was changed by the player (read at the end of CamControl, set by the cinematic cams (`ProcessObbeCinemaCamera*`) and someone else)
static NOTSA_GLOBAL(gCamModeChangedByPlayer, 0xB6EC34, (bool), {}); // NOTSA name
static NOTSA_GLOBAL(gNearClipPedDistDivisor, 0xB6EC68, (float), {}); // NOTSA name: unidentified global
static NOTSA_GLOBAL(gNearClipPedScale, 0x8CCC84, (float), { 0.25f });       // NOTSA name: unidentified global, 0.25

// Process: NOTSA names, unidentified globals
static NOTSA_GLOBAL(gDrunkCamAngle, 0xB6EC30, (float), {}); // Drunk camera wobble phase in degrees (+5 each frame while drunk)
static NOTSA_GLOBAL(gbFirstPersonUpsideDownBlur, 0xB70142, (bool), {});  // Set while the blur for the 1st person cam in an (almost) upside down vehicle is active
static NOTSA_GLOBAL(gbCamUnkB70143, 0xB70143, (bool), {});  // Only ever cleared (in `Process`)

// CopyCameraMatrixToRWCam: previous RW frame vectors (+ MSVC static-init guard bits at 0xB6FFC0)
static NOTSA_GLOBAL(gPrevRwCamRight, 0xB6FF90, (CVector), {});
static NOTSA_GLOBAL(gPrevRwCamUp, 0xB6FF9C, (CVector), {});
static NOTSA_GLOBAL(gPrevRwCamAt, 0xB6FFA8, (CVector), {});
static NOTSA_GLOBAL(gPrevRwCamPos, 0xB6FFB4, (CVector), {});
static NOTSA_GLOBAL(gPrevRwCamInitMask, 0xB6FFC0, (uint32), {});

// CameraColDetAndReact: NOTSA names
static NOTSA_GLOBAL(gCamColLowestSphereZ, 0xB700EC, (float), {});
static NOTSA_GLOBAL(gCamColLastModelIdx, 0xB700F0, (int32), {});
static NOTSA_GLOBAL(gCamColLastSource, 0xB700DC, (CVector), {});
static NOTSA_GLOBAL(gCamColLastSourceInit, 0xB700E8, (uint32), {}); // MSVC static-init guard of `gCamColLastSource`

CCam& CCamera::GetActiveCamera() {
    return TheCamera.m_aCams[TheCamera.m_nActiveCam];
}

void CCamera::InjectHooks() {
    RH_ScopedVirtualClass(CCamera, 0x8630E8, 1);
    RH_ScopedCategoryGlobal();

    RH_ScopedInstall(GetArrPosForVehicleType, 0x50AF00);
    RH_ScopedInstall(GetPositionAlongSpline, 0x50AF80);
    RH_ScopedInstall(GetRoughDistanceToGround, 0x516B00);
    RH_ScopedInstall(InitialiseCameraForDebugMode, 0x50AF90);
    RH_ScopedInstall(ProcessObbeCinemaCameraPed, 0x50B880);
    RH_ScopedInstall(ProcessWideScreenOn, 0x50B890);
    RH_ScopedInstall(RenderMotionBlur, 0x50B8F0);
    RH_ScopedInstall(SetCameraDirectlyBehindForFollowPed_CamOnAString, 0x50BD40);
    RH_ScopedInstall(SetCameraDirectlyInFrontForFollowPed_CamOnAString, 0x50BD70);
    RH_ScopedInstall(SetCamPositionForFixedMode, 0x50BEC0);
    RH_ScopedInstall(SetFadeColour, 0x50BF00);
    RH_ScopedInstall(SetMotionBlur, 0x50BF40);
    RH_ScopedInstall(SetMotionBlurAlpha, 0x50BF80);
    RH_ScopedInstall(SetNearClipScript, 0x50BF90);
    RH_ScopedInstall(SetNewPlayerWeaponMode, 0x50BFB0);
    RH_ScopedInstall(SetRwCamera, 0x50C100);
    RH_ScopedInstall(SetWideScreenOn, 0x50C140);
    RH_ScopedInstall(SetWideScreenOff, 0x50C150);
    RH_ScopedInstall(StartCooperativeCamMode, 0x50C260);
    RH_ScopedInstall(StopCooperativeCamMode, 0x50C270);
    RH_ScopedInstall(AllowShootingWith2PlayersInCar, 0x50C280);
    RH_ScopedInstall(StoreValuesDuringInterPol, 0x50C290);
    RH_ScopedInstall(ProcessScriptedCommands, 0x516AE0);
    RH_ScopedInstall(FinishCutscene, 0x514950);
    RH_ScopedInstall(LerpFOV, 0x50D280);
    RH_ScopedInstall(UpdateAimingCoors, 0x50CB10);
    RH_ScopedInstall(SetColVarsAimWeapon, 0x50CBF0);
    RH_ScopedInstall(ClearPlayerWeaponMode, 0x50AB10);
    RH_ScopedInstall(DontProcessObbeCinemaCamera, 0x50AB40);
    RH_ScopedInstall(Enable1rstPersonCamCntrlsScript, 0x50AC00);
    RH_ScopedInstall(FindCamFOV, 0x50AD20);
    RH_ScopedInstall(GetFading, 0x50ADE0);
    RH_ScopedInstall(GetFadingDirection, 0x50ADF0);
    RH_ScopedInstall(Get_Just_Switched_Status, 0x50AE10);
    RH_ScopedInstall(GetGameCamPosition, 0x50AE50);

    RH_ScopedInstall(Constructor, 0x51A450);
    RH_ScopedInstall(InitCameraVehicleTweaks, 0x50A3B0);
    RH_ScopedInstall(ApplyVehicleCameraTweaks, 0x50A480);
    RH_ScopedInstall(CamShake, 0x50A9F0);
    RH_ScopedInstall(GetScreenRect, 0x50AB50);
    RH_ScopedInstall(Enable1rstPersonWeaponsCamera, 0x50AC10);
    RH_ScopedInstall(Fade, 0x50AC20);
    RH_ScopedInstall(Find3rdPersonQuickAimPitch, 0x50AD40);
    RH_ScopedInstall(GetCutSceneFinishTime, 0x50AD90);
    RH_ScopedInstall(GetScreenFadeStatus, 0x50AE20);
    RH_ScopedInstall(GetLookingLRBFirstPerson, 0x50AE60);
    RH_ScopedInstall(GetLookDirection, 0x50AE90);
    RH_ScopedInstall(GetLookingForwardFirstPerson, 0x50AED0);
    RH_ScopedInstall(CopyCameraMatrixToRWCam, 0x50AFA0);
    RH_ScopedInstall(CalculateMirroredMatrix, 0x50B380);
    RH_ScopedInstall(DealWithMirrorBeforeConstructRenderList, 0x50B510);
    RH_ScopedInstall(ProcessFade, 0x50B5D0);
    RH_ScopedInstall(ProcessMusicFade, 0x50B6D0);
    RH_ScopedInstall(Restore, 0x50B930);
    RH_ScopedInstall(RestoreWithJumpCut, 0x50BAB0);
    RH_ScopedInstall(SetCamCutSceneOffSet, 0x50BD20);
    RH_ScopedInstall(SetCameraDirectlyBehindForFollowPed_ForAPed_CamOnAString, 0x50BDA0);
    RH_ScopedInstall(SetCameraDirectlyInFrontForFollowPed_ForAPed_CamOnAString, 0x50BE30);
    RH_ScopedInstall(Using1stPersonWeaponMode, 0x50BFF0);
    RH_ScopedInstall(SetParametersForScriptInterpolation, 0x50C030);
    RH_ScopedInstall(SetPercentAlongCutScene, 0x50C070);
    RH_ScopedInstall(SetZoomValueFollowPedScript, 0x50C160);
    RH_ScopedInstall(SetZoomValueCamStringScript, 0x50C1B0);
    RH_ScopedInstall(UpdateTargetEntity, 0x50C360);
    RH_ScopedInstall(TakeControl, 0x50C7C0);
    RH_ScopedInstall(TakeControlNoEntity, 0x50C8B0);
    RH_ScopedInstall(TakeControlAttachToEntity, 0x50C910);
    RH_ScopedInstall(TakeControlWithSpline, 0x50CAE0);
    RH_ScopedInstall(SetCamCollisionVarDataSet, 0x50CB60);
    RH_ScopedInstall(SetNearClipBasedOnPedCollision, 0x50CB90);
    RH_ScopedInstall(SetColVarsPed, 0x50CC50);
    RH_ScopedInstall(SetColVarsVehicle, 0x50CCA0);
    RH_ScopedInstall(StartTransitionWhenNotFinishedInter, 0x515BC0);
    RH_ScopedInstall(StartTransition, 0x515200);
    RH_ScopedInstall(UpdateSoundDistances, 0x515BD0);
    RH_ScopedOverloadedInstall(ProcessShake, "0", 0x51A6F0, void(CCamera::*)());
    RH_ScopedInstall(ProcessObbeCinemaCameraCar, 0x5267C0);
    RH_ScopedInstall(ProcessObbeCinemaCameraTrain, 0x526950);
    RH_ScopedInstall(ProcessObbeCinemaCameraHeli, 0x526AE0);
    RH_ScopedInstall(ProcessObbeCinemaCameraPlane, 0x526C80);
    RH_ScopedInstall(ProcessObbeCinemaCameraBoat, 0x526E20);
    RH_ScopedInstall(CameraGenericModeSpecialCases, 0x50CD30);
    RH_ScopedInstall(CameraPedModeSpecialCases, 0x50CD80);
    RH_ScopedInstall(CameraPedAimModeSpecialCases, 0x50CDA0);
    RH_ScopedInstall(CameraVehicleModeSpecialCases, 0x50CDE0);
    RH_ScopedInstall(IsExtraEntityToIgnore, 0x50CE80);
    RH_ScopedInstall(ConsiderPedAsDucking, 0x50CEB0);
    RH_ScopedInstall(ResetDuckingSystem, 0x50CEF0);
    RH_ScopedInstall(HandleCameraMotionForDucking, 0x50CFA0);
    RH_ScopedInstall(HandleCameraMotionForDuckingDuringAim, 0x50D090);
    RH_ScopedInstall(VectorMoveLinear, 0x50D160);
    RH_ScopedInstall(VectorTrackLinear, 0x50D1D0);
    RH_ScopedInstall(AddShakeSimple, 0x50D240);
    RH_ScopedInstall(InitialiseScriptableComponents, 0x50D2D0);
    RH_ScopedInstall(DrawBordersForWideScreen, 0x514860);
    RH_ScopedInstall(Find3rdPersonCamTargetVector, 0x514970);
    RH_ScopedInstall(CalculateGroundHeight, 0x514B80);
    RH_ScopedInstall(CalculateFrustumPlanes, 0x514D60);
    RH_ScopedInstall(CalculateDerivedValues, 0x5150E0);
    RH_ScopedInstall(ImproveNearClip, 0x516B20);
    RH_ScopedInstall(SetCameraUpForMirror, 0x51A560);
    RH_ScopedInstall(RestoreCameraAfterMirror, 0x51A5A0);
    RH_ScopedInstall(ConeCastCollisionResolve, 0x51A5D0);
    RH_ScopedInstall(TryToStartNewCamMode, 0x51E560);
    RH_ScopedInstall(CameraColDetAndReact, 0x520190);
    RH_ScopedInstall(CamControl, 0x527FA0);
    RH_ScopedInstall(Process, 0x52B730);
    RH_ScopedInstall(DeleteCutSceneCamDataMemory, 0x5B24A0);
    RH_ScopedInstall(LoadPathSplines, 0x5B24D0);
    RH_ScopedInstall(Init, 0x5BC520);

    RH_ScopedOverloadedInstall(ProcessVectorTrackLinear, "0", 0x50D350, void(CCamera::*)(float));
    RH_ScopedOverloadedInstall(ProcessVectorTrackLinear, "1", 0x516440, void(CCamera::*)());
    RH_ScopedOverloadedInstall(ProcessVectorMoveLinear, "0", 0x50D430, void(CCamera::*)(float));
    RH_ScopedOverloadedInstall(ProcessVectorMoveLinear, "1", 0x5164A0, void(CCamera::*)());
    RH_ScopedOverloadedInstall(ProcessFOVLerp, "0", 0x50D510, void(CCamera::*)(float));
    RH_ScopedOverloadedInstall(ProcessFOVLerp, "1", 0x516500, void(CCamera::*)());
    RH_ScopedInstall(ProcessJiggle, 0x516560);
    RH_ScopedInstall(IsItTimeForNewCamera, 0x51D770);
    RH_ScopedOverloadedInstall(IsSphereVisible, "3", 0x420C40, bool(CCamera::*)(const CVector&, float, RwMatrix*));

    RH_ScopedGlobalInstall(CamShakeNoPos, 0x50A970);
}

CCamera* CCamera::Constructor() { this->CCamera::CCamera(); return this; }

// 0x51A450
CCamera::CCamera() : CPlaceable() {
    m_nShakeType = 1;
    m_bMusicFadedOut = false;
    m_matrix = reinterpret_cast<CMatrixLink*>(&m_mCameraMatrix);
    m_fDuckCamMotionFactor = 0.0f;
    m_fDuckAimCamMotionFactor = 0.0f;

    InitialiseScriptableComponents();
}

// 0x50A870
CCamera::~CCamera() {
    m_matrix = nullptr;
}

// 0x5BC520
// Written store-for-store from the exe: one `rep stosd` over the whole object behind the CPlaceable base (0x18..0xD78), then the stores/calls in the exe's order
// (the many `= 0` stores after the memset are redundant on their own, but they come AFTER the CCam::Init calls and so also reset what those wrote).
void CCamera::Init() {
    VALIDATE_SIZE(CPlaceable, 0x18); VALIDATE_SIZE(CCamera, 0xD78); VALIDATE_SIZE(CCam, 0x238);
    std::memset(reinterpret_cast<std::byte*>(this) + sizeof(CPlaceable), 0, sizeof(CCamera) - sizeof(CPlaceable)); // 0x5BC535: ecx = 0x358 dwords from this+0x18
    m_pRwCamera = nullptr;
    InitialiseScriptableComponents(); // 0x5BC544 (the exe passes &TheCamera in ecx)
    m_bPlayerWasOnBike = false;
    m_b1rstPersonRunCloseToAWall = false;
    m_fPositionAlongSpline = 0.0f;
    m_bCameraJustRestored = false;

    for (auto& camera : m_aCams) { // 0x5BC55E / 0x5BC569 / 0x5BC574
        camera.Init();
    }

    {
        auto& cam0 = m_aCams[0];
        auto& cam1 = m_aCams[1];
        cam0.m_nMode = MODE_FOLLOWPED;
        cam1.m_nMode = MODE_FOLLOWPED;
        cam0.m_fTargetCloseInDist = 2.0837801f - 1.85f; // x87: fld [0x86A46C] ; fsub [0x86A468]
        m_bEnable1rstPersonCamCntrlsScript = false;
        m_bAllow1rstPersonWeaponsCamera = false;
        m_bCooperativeCamMode = false;
        m_bAllowShootingWith2PlayersInCar = true;
        m_bVehicleSuspenHigh = false;
        cam0.m_fMinRealGroundDist = 1.85f;
        cam0.m_fTargetZoomGroundOne = -0.55f;
        cam0.m_fTargetZoomGroundTwo = 1.5f;
        cam0.m_fTargetZoomGroundThree = 3.6f;
        cam0.m_fTargetZoomOneZExtra = 0.06f;
        cam0.m_fTargetZoomTwoZExtra = -0.1f;
        cam0.m_fTargetZoomTwoInteriorZExtra = 0.0f;
        cam0.m_fTargetZoomThreeZExtra = -0.07f;
        cam0.m_fTargetZoomZCloseIn = 0.90040702f;
        m_bMoveCamToAvoidGeom = false;
    }

    ClearPlayerWeaponMode(); // 0x5BC60A

    {
        auto& cam0 = m_aCams[0];
        auto& cam1 = m_aCams[1];
        auto& cam2 = m_aCams[2];
        m_bInATunnelAndABigVehicle = false;
        cam0.m_pCamTargetEntity = nullptr;
        cam1.m_pCamTargetEntity = nullptr;
        cam2.m_pCamTargetEntity = nullptr;
        cam0.m_fCamBufferedHeight = 0.0f;
        cam0.m_fCamBufferedHeightSpeed = 0.0f;
        cam1.m_fCamBufferedHeight = 0.0f;
        cam1.m_fCamBufferedHeightSpeed = 0.0f;
        cam0.m_bCamLookingAtVector = false;
        cam1.m_bCamLookingAtVector = false;
        cam2.m_bCamLookingAtVector = false;
        cam0.m_fPlayerVelocity = 0.0f;
        cam1.m_fPlayerVelocity = 0.0f;
        cam2.m_fPlayerVelocity = 0.0f;
    }

    m_bHeadBob = false;
    m_fFractionInterToStopMoving = 0.25f;
    m_fFractionInterToStopCatchUp = 0.75f;
    m_fGaitSwayBuffer = 0.85f;
    m_bScriptParametersSetForInterp = false;
    m_nCamShakeStart = 0;
    m_fCamShakeForce = 0.0f;
    m_nModeObbeCamIsInForCar = 30;
    m_bIgnoreFadingStuffForMusic = false;
    m_bWaitForInterpolToFinish = false;
    m_pToGarageWeAreIn = nullptr;
    m_pToGarageWeAreInForHackAvoidFirstPerson = nullptr;
    m_bPlayerIsInGarage = false;
    m_bJustCameOutOfGarage = false;
    m_fNearClipScript = 0.9f;
    m_bUseNearClipScript = false;
    m_bDoingSpecialInterp = false;
    m_bAboveGroundTrainNodesLoaded = false;
    m_bBelowGroundTrainNodesLoaded = false;
    m_nModeForTwoPlayersSeparateCars = MODE_TWOPLAYER_SEPARATE_CARS;
    m_nModeForTwoPlayersSameCarShootingAllowed = MODE_TWOPLAYER_IN_CAR_AND_SHOOTING;
    m_nModeForTwoPlayersSameCarShootingNotAllowed = MODE_BEHINDCAR;
    m_nModeForTwoPlayersNotBothInCar = MODE_TWOPLAYER;
    m_bWideScreenOn = false;
    m_fFOV_Wide_Screen = 0.0f;
    m_bRestoreByJumpCut = false;
    m_nCarZoom = 2;
    m_nPedZoom = 2;
    m_fCarZoomSmoothed = 0.0f;
    m_fCarZoomTotal = 0.0f;
    m_fCarZoomBase = 0.0f;
    m_fPedZoomSmoothed = 0.0f;
    m_fPedZoomTotal = 0.0f;
    m_fPedZoomBase = 0.0f;

    // exe: FindPlayerVehicle(-1, false); if null -> Players[PlayerInFocus].m_pPed, else FindPlayerVehicle(-1, false) again (not FindPlayerEntity: no IsInVehicle test)
    m_pTargetEntity = nullptr;
    if (!FindPlayerVehicle(-1, false)) {
        m_pTargetEntity = CWorld::Players[CWorld::PlayerInFocus].m_pPed;
    } else {
        m_pTargetEntity = FindPlayerVehicle(-1, false);
    }
    CEntity::SafeRegisterRef(m_pTargetEntity); // 0x5BC75B: if (m_pTargetEntity) RegisterReference(&m_pTargetEntity)

    m_bInitialNodeFound = false;
    m_fScreenReductionPercentage = 0.0f;
    m_fScreenReductionSpeed = 0.0f;
    m_bWideScreenOn = false;
    m_bWantsToSwitchWidescreenOff = false;
    m_bWorldViewerBeingUsed = false;
    m_fPlayerExhaustion = 1.0f;
    m_fPedOrientForBehindOrInFront = 0.0f;

    if (!FrontEndMenuManager.m_bStartGameLoading) { // 0x5BC78E: cmp [0xBA67A5], 0
        m_bFading = false;
        CDraw::FadeValue = 0;
        m_fFadeAlpha = 0.0f;
        m_bMusicFading = false;
        m_fTimeToFadeMusic = 0.0f;
        m_fEffectsFaderScalingFactor = 0.0f;
        m_fMouseAccelVertical = notsa::IsFixBugs() ? m_fMouseAccelHorzntl * 0.6f : 0.0015f; // exe: 0x3AC49BA6
    }
    if (FrontEndMenuManager.m_bStartGameLoading) { // 0x5BC7BE: cmp [0xBA67A5], 1
        m_fTimeToFadeMusic = 0.0f;
    }

    m_bStartingSpline = false;
    m_nTypeOfSwitch = eSwitchType::INTERPOLATION;
    m_bUseScriptZoomValuePed = false;
    m_bUseScriptZoomValueCar = false;
    m_fPedZoomValueScript = 0.0f;
    m_fCarZoomValueScript = 0.0f;
    m_bUseSpecialFovTrain = false;
    m_fFovForTrain = 70.0f;
    m_nModeToGoTo = MODE_FOLLOWPED;
    m_bJust_Switched = false;
    m_bUseTransitionBeta = false;
    m_mCameraMatrix.SetScale(1.0f); // 0x5BC811
    m_bTargetJustBeenOnTrain = false;
    m_bInitialNoNodeStaticsSet = false;
    m_nLongestTimeInMill = 5000;
    m_nTimeLastChange = 0;
    m_bIdleOn = false;
    m_nTimeWeLeftIdle_StillNoInput = 0;
    m_nTimeWeEnteredIdle = 0;
    m_fLODDistMultiplier = 1.0f;
    m_bCamDirectlyBehind = false;
    m_bCamDirectlyInFront = false;
    m_nMotionBlur = 0;
    m_bGarageFixedCamPositionSet = false;
    SetMotionBlur(255, 255, 255, 0, eMotionBlurType::NONE); // 0x5BC857
    m_bCullZoneChecksOn = false;
    m_bFailedCullZoneTestPreviously = false;
    m_nCheckCullZoneThisNumFrames = 6;
    m_nZoneCullFrameNumWereAt = 0;
    m_fCameraAverageSpeed = 0.0f;
    m_fCameraSpeedSoFar = 0.0f;
    m_vecPreviousCameraPosition = CVector{ 0.0f, 0.0f, 0.0f };
    m_nWorkOutSpeedThisNumFrames = 4;
    m_nNumFramesSoFar = 0;
    m_bJustInitialized = true;
    m_bTransitionState = false;
    m_nTimeTransitionStart = 0;
    m_bLookingAtPlayer = true;
    m_bLookingAtVector = false;
    m_f3rdPersonCHairMultX = 0.53f;
    m_f3rdPersonCHairMultY = 0.4f;
    m_fAvoidTheGeometryProbsTimer = 0.0f;
    m_nAvoidTheGeometryProbsDirn = 0;
    gPlayerPedVisible = 1;
    m_bResetOldMatrix = true;
}

// 0x50A3B0
void CCamera::InitCameraVehicleTweaks() {
    m_fCurrentTweakDistance   = 1.0f;
    m_fCurrentTweakAltitude   = 1.0f;
    m_fCurrentTweakAngle      = 0.0f;
    m_nCurrentTweakModelIndex = -1;

    if (!m_bCameraVehicleTweaksInitialized) {
        for (auto& camTweak : m_aCamTweak) {
            camTweak.ModelID = -1;
            camTweak.Dist   = 1.0f;
            camTweak.Alt   = 1.0f;
            camTweak.Angle      = 0.0f;
        }

        m_aCamTweak[0].ModelID = MODEL_RCGOBLIN;
        m_aCamTweak[0].Dist = 1.0f;
        m_aCamTweak[0].Alt = 1.0f;
        m_aCamTweak[0].Angle    = 0.178997f; // todo: magic number

        m_bCameraVehicleTweaksInitialized = true;
    }
}

// 0x50D2D0
void CCamera::InitialiseScriptableComponents() {
    m_fTrackLinearStartTime    = -1.0f;
    m_fTrackLinearEndTime      = -1.0f;
    m_fStartShakeTime          = -1.0f;
    m_fEndShakeTime            = -1.0f;
    m_fEndZoomTime             = -1.0f;
    m_fStartZoomTime           = -1.0f;
    m_fZoomInFactor            = +0.0f;
    m_fZoomOutFactor           = +0.0f;
    m_bTrackLinearWithEase     = true;
    m_nZoomMode                = 1;
    m_bMoveLinearWithEase      = true;
    m_fMoveLinearStartTime     = -1.0f;
    m_fMoveLinearEndTime       = -1.0f;
    m_bBlockZoom               = false;
    m_bCameraPersistPosition   = false;
    m_bCameraPersistTrack      = false;
    m_bVecTrackLinearProcessed = false;
    m_bVecMoveLinearProcessed  = false;
    m_bFOVLerpProcessed        = false;
}

// 0x50AF90 - the exe's body is a single `ret` (the debug camera is compiled out of the final game)
void CCamera::InitialiseCameraForDebugMode() {
}

// 0x50A480
void CCamera::ApplyVehicleCameraTweaks(CVehicle* vehicle) {
    if (vehicle->GetModelIndex() == m_nCurrentTweakModelIndex) {
        return;
    }

    InitCameraVehicleTweaks();
    for (auto& camTweak : m_aCamTweak) {
        if (camTweak.ModelID >= 0 && camTweak.ModelID == vehicle->GetModelIndex()) {
            m_nCurrentTweakModelIndex = camTweak.ModelID; // 0x50A4CA
            m_fCurrentTweakDistance = camTweak.Dist;
            m_fCurrentTweakAltitude = camTweak.Alt;
            m_fCurrentTweakAngle    = camTweak.Angle;
            return;
        }
    }
}

// 0x50A9F0
void CCamera::CamShake(float strength, CVector from) {
    // The exe (inlined CVector::Magnitude) keeps everything in extended precision: z is spilled to a float, x/y/the 2D length are not, and the length is
    // sqrt(z^2 + (sqrt(x^2 + y^2))^2). The clamped distance is then multiplied by the DOUBLE 0.01 (0x85A308) and subtracted from the double 1.0 (0x85A310)
    const auto& src  = GetActiveCamera().m_vecSource;
    const x87d dx  = (x87d)src.x - (x87d)from.x, dy = (x87d)src.y - (x87d)from.y;
    const float  dz  = (float)((x87d)src.z - (x87d)from.z);
    const x87d m2d = std::sqrt(dx * dx + dy * dy);
    const x87d dist = std::clamp(std::sqrt((x87d)dz * dz + m2d * m2d), (x87d)0.0, (x87d)100.0);

    float percentShakeForce = (float)((x87d)1.0 - X87R(dist * 0.01));
    float shakeForce = (m_fCamShakeForce - float(CTimer::GetTimeInMS() - m_nCamShakeStart) * ExeRecip(1000.f)) * percentShakeForce;

    float toShakeForce = percentShakeForce * strength * 0.35f;
    if (toShakeForce > std::clamp(shakeForce, 0.0f, 2.0f)) {
        m_fCamShakeForce = toShakeForce;
        m_nCamShakeStart = CTimer::GetTimeInMS();
    }
}

// 0x50A970
void CamShakeNoPos(CCamera* camera, float strength) {
    float oldShake = camera->m_fCamShakeForce - float(CTimer::GetTimeInMS() - camera->m_nCamShakeStart) * ExeRecip(1000.f);

    if (strength > std::clamp(oldShake, 0.0f, 2.0f)) {
        camera->m_fCamShakeForce = strength;
        camera->m_nCamShakeStart = CTimer::GetTimeInMS();
    }
}

// 0x50AB10
void CCamera::ClearPlayerWeaponMode() {
    m_PlayerWeaponMode.m_nMode = 0;
    m_PlayerWeaponMode.m_nMaxZoom = 1;
    m_PlayerWeaponMode.m_nMinZoom = -1;
    m_PlayerWeaponMode.m_fDuration = 0.0f;
}

// 0x50AB40
void CCamera::DontProcessObbeCinemaCamera() {
    bDidWeProcessAnyCinemaCam = false;
}

// 0x50AC00
void CCamera::Enable1rstPersonCamCntrlsScript() {
    m_bEnable1rstPersonCamCntrlsScript = true;
}

// 0x50AC10
void CCamera::Enable1rstPersonWeaponsCamera() {
    m_bAllow1rstPersonWeaponsCamera = true;
}

// 0x50AC20
void CCamera::Fade(float duration, eFadeFlag direction) {
    m_fFadeDuration = duration;
    m_bFading = true;
    m_nFadeInOutFlag = direction;
    m_nFadeStartTime = CTimer::GetTimeInMS();

    if (m_bIgnoreFadingStuffForMusic && direction != eFadeFlag::FADE_OUT) {
        return;
    }
    m_bMusicFading           = true;
    m_nMusicFadingDirection  = direction;

    m_fTimeToFadeMusic       = std::min(std::max(duration * 0.3f, 0.3f), duration); //Can't use std::clamp there, duration can be bigger or smaller than 0.3f
    m_nFadeTimeStartedMusic  = CTimer::GetTimeInMS();
    m_fTimeToWaitToFadeMusic = direction == eFadeFlag::FADE_IN
        ? duration - m_fTimeToFadeMusic
        : 0.f;
    if (direction == eFadeFlag::FADE_IN) {
        m_fTimeToFadeMusic = std::max(m_fTimeToFadeMusic - 0.1f, 0.f);
    }
}

// 0x50AD20
float CCamera::FindCamFOV() const {
    return m_aCams[m_nActiveCam].m_fFOV;
}

/*!
* @addr 0x50AD40
* @return Rotation in radians at which the gun should point at, relative to the camera's vertical angle
*/
float CCamera::Find3rdPersonQuickAimPitch() const {
    const auto& cam = m_aCams[m_nActiveCam];

    // https://mathworld.wolfram.com/images/eps-svg/SOHCAHTOA_500.svg
    // 0x50AD40: everything stays on the x87 stack; the exe multiplies by the reciprocal of the aspect ratio (fld1; fdiv; fmulp) instead of dividing
    const x87d adjacent = ((x87d)0.5f - (x87d)m_f3rdPersonCHairMultY) * (x87d)2.0;
    const x87d opposite = X87R((double)x87::tan(DegreesToRadians(cam.m_fFOV * 0.5f)) * adjacent);
    const x87d relAngle = X87R((double)cam.m_fVerticalAngle + (double)x87::atan(opposite * ((x87d)1.0 / (x87d)CDraw::ms_fAspectRatio)));
    return (float)-relAngle; // Flip it
}

// 0x50AD90
uint32 CCamera::GetCutSceneFinishTime() {
    auto& cam = m_aCams[m_nActiveCam];
    if (cam.m_nMode == eCamMode::MODE_FLYBY) {
        return cam.m_nFinishTime;
    }

    auto& other = m_aCams[(m_nActiveCam + 1) % 2]; // NOTE: Not an assignment (the port used to copy the whole CCam over the active one)
    if (other.m_nMode == eCamMode::MODE_FLYBY) {
        return other.m_nFinishTime;
    }

    return 0;
}

// 0x50ADE0
bool CCamera::GetFading() const {
    return m_bFading;
}

// TODO: eFadingDirection
// 0x50ADF0
int32 CCamera::GetFadingDirection() const {
    if (m_bFading)
        return m_nFadeInOutFlag == eFadeFlag::FADE_OUT;
    else
        return 2;
}

// 0x50AE10
bool CCamera::Get_Just_Switched_Status() const {
    return m_bJust_Switched;
}

// 0x50AE20
eNameState CCamera::GetScreenFadeStatus() const {
    if (m_fFadeAlpha == 0.0f) {
        return NAME_DONT_SHOW;
    }
    if (m_fFadeAlpha == 255.0f) {
        return NAME_FADE_IN;
    }

    return NAME_SHOW;
}

// 0x50AE50
CVector* CCamera::GetGameCamPosition() {
    return &m_vecGameCamPos;
}

// 0x50AE60
bool CCamera::GetLookingLRBFirstPerson() const {
    return m_aCams[m_nActiveCam].m_nMode == eCamMode::MODE_1STPERSON
        && m_aCams[m_nActiveCam].m_nDirectionWasLooking != LOOKING_DIRECTION_FORWARD;
}

// 0x50AED0
bool CCamera::GetLookingForwardFirstPerson() const {
    return m_aCams[m_nActiveCam].m_nMode == eCamMode::MODE_1STPERSON
        && m_aCams[m_nActiveCam].m_nDirectionWasLooking == LOOKING_DIRECTION_FORWARD;
}

// 0x50AE90
int32 CCamera::GetLookDirection() const {
    const auto& cam = m_aCams[m_nActiveCam];
    if (cam.m_nMode != eCamMode::MODE_CAM_ON_A_STRING &&
        cam.m_nMode != eCamMode::MODE_1STPERSON &&
        cam.m_nMode != eCamMode::MODE_BEHINDBOAT &&
        cam.m_nMode != eCamMode::MODE_FOLLOWPED ||
        (cam.m_nDirectionWasLooking == LOOKING_DIRECTION_FORWARD)
    ) {
        return LOOKING_DIRECTION_FORWARD;
    }

    return cam.m_nDirectionWasLooking; // todo: unsigned/signed
}

// 0x50AF00
bool CCamera::GetArrPosForVehicleType(eVehicleType type, int32& arrPos) {
    switch (type) {
    case VEHICLE_TYPE_MTRUCK:
        arrPos = 0;
        return true;
    case VEHICLE_TYPE_QUAD:
        arrPos = 1;
        return true;
    case VEHICLE_TYPE_HELI:
        arrPos = 2;
        return true;
    case VEHICLE_TYPE_PLANE:
        arrPos = 4;
        return true;
    case VEHICLE_TYPE_BOAT:
        arrPos = 3;
        return true;
    default:
        return false;
    }
}

// 0x50AF80
float CCamera::GetPositionAlongSpline() const {
#ifdef NOTSA_STATEHASH
    notsa::rr::FlyByNote("Q", (double)m_fPositionAlongSpline, (int)m_bCutsceneFinished, (unsigned)CTimer::m_snTimeInMilliseconds); // SH7B log only
#endif
    return m_fPositionAlongSpline;
}

// 0x516B00
float CCamera::GetRoughDistanceToGround() {
    return m_aCams[m_nActiveCam].m_vecSource.z - CalculateGroundHeight(eGroundHeightType::ENTITY_BB_BOTTOM);
}

// 0x50AFA0
void CCamera::CopyCameraMatrixToRWCam(bool bUpdateMatrix) {
    auto* const frame = RwCameraGetFrame(m_pRwCamera);
    auto* const rwMat = RwFrameGetMatrix(frame);

    // NOTE: the argument is actually "skip syncing the old matrix with the RW one"
    if (!bUpdateMatrix) {
        m_mCameraMatrixOld.UpdateMatrix(rwMat);
    }

    rwMat->pos   = m_mCameraMatrix.GetPosition();
    rwMat->at    = m_mCameraMatrix.GetForward(); // NOTE: RW's `at` is the game's `forward`..
    rwMat->up    = m_mCameraMatrix.GetUp();      // ..and RW's `up` is the game's `up`
    rwMat->right = m_mCameraMatrix.GetRight();

    // Jitter suppression: if the new vector is almost the same as the previous one - keep the previous one
    // MSVC static-init guards of the 4 `prev` vectors
    const auto InitPrev = [](uint32 bit, CVector& prev) {
        if (!(gPrevRwCamInitMask & bit)) {
            gPrevRwCamInitMask |= bit;
            prev = CVector{ -99999.f, -99999.f, -99999.f };
        }
    };
    InitPrev(1, gPrevRwCamPos);
    InitPrev(2, gPrevRwCamAt);
    InitPrev(4, gPrevRwCamUp);
    InitPrev(8, gPrevRwCamRight);

    constexpr float EPS = 0.00001f;
    const auto Snap = [](RwV3d& cur, const CVector& prev) {
        const float dx = prev.x - cur.x;
        const float dy = prev.y - cur.y;
        const float dz = prev.z - cur.z;
        if ((dz * dz + dy * dy) + dx * dx < EPS * EPS) { // NOTE: addition order as in the original
            cur = prev;
        }
    };
    Snap(rwMat->pos, gPrevRwCamPos);
    Snap(rwMat->at, gPrevRwCamAt);
    Snap(rwMat->up, gPrevRwCamUp);
    Snap(rwMat->right, gPrevRwCamRight);

    gPrevRwCamPos   = rwMat->pos;
    gPrevRwCamAt    = rwMat->at;
    gPrevRwCamUp    = rwMat->up;
    gPrevRwCamRight = rwMat->right;

    RwMatrixUpdate(rwMat);
    RwFrameUpdateObjects(frame);
    RwFrameOrthoNormalize(frame);

    if (m_bResetOldMatrix && !bUpdateMatrix) {
        m_mCameraMatrixOld.UpdateMatrix(rwMat);
        m_bResetOldMatrix = false;
    }
}

// 0x50B380
void CCamera::CalculateMirroredMatrix(CVector posn, float mirrorV, CMatrix *camMatrix, CMatrix* mirrorMatrix) {
    mirrorMatrix->GetPosition() = camMatrix->GetPosition() - posn * 2 * (DotProduct(posn, camMatrix->GetPosition()) - mirrorV);

    const CVector fwd = camMatrix->GetForward() - posn * 2 * DotProduct(posn, camMatrix->GetForward());
    mirrorMatrix->GetForward() = fwd;

    const CVector up = camMatrix->GetUp() - posn * 2 * DotProduct(posn, camMatrix->GetUp());
    mirrorMatrix->GetUp() = up;

    mirrorMatrix->GetRight() = CVector{
        up.y * fwd.z - up.z * fwd.y,
        up.z * fwd.x - up.x * fwd.z,
        up.x * fwd.y - up.y * fwd.x
    };
}

// 0x50B510
void CCamera::DealWithMirrorBeforeConstructRenderList(bool bActiveMirror, CVector mirrorNormal, float mirrorV, CMatrix* matMirror) {
    m_bMirrorActive = bActiveMirror;

    if (!bActiveMirror)
        return;

    if (matMirror)
        m_mMatMirror = *matMirror;
    else
        CalculateMirroredMatrix(mirrorNormal, mirrorV, &m_mCameraMatrix, &m_mMatMirror);

    m_mMatMirrorInverse = Invert(m_mMatMirror);
}

/// III/VC leftover
// 0x50B8F0
void CCamera::RenderMotionBlur() const {
    ZoneScoped;

    if (m_nBlurType != eMotionBlurType::NONE) {
        // CMBlur::MotionBlurRender(); // todo: Add CMBlur::MotionBlurRender is NOP, 0x71D700
    }
}

// 0x50B930
void CCamera::Restore() {
    m_bLookingAtPlayer = true;
    m_bLookingAtVector = false;
    m_nTypeOfSwitch = eSwitchType::INTERPOLATION;
    m_bUseNearClipScript = false;
    m_nModeObbeCamIsInForCar = 30;
    m_fPositionAlongSpline = 0.0f;
    m_bStartingSpline = false;
    m_bScriptParametersSetForInterp = false;
    m_nWhoIsInControlOfTheCamera = 0;

    CVehicle* vehicle = FindPlayerVehicle();
    CPlayerPed* player = FindPlayerPed();

    if (vehicle) {
        m_nModeToGoTo = MODE_CAM_ON_A_STRING;
        CEntity::SafeCleanUpRef(m_pTargetEntity);
        m_pTargetEntity = vehicle;
    } else {
        m_nModeToGoTo = MODE_FOLLOWPED;
        CEntity::SafeCleanUpRef(m_pTargetEntity);
        m_pTargetEntity = player;
    }
    CEntity::SafeRegisterRef(m_pTargetEntity);

    switch (player->m_nPedState) {
    case PEDSTATE_ENTER_CAR:
    case PEDSTATE_CARJACK:
    case PEDSTATE_OPEN_DOOR:
        m_nModeToGoTo = MODE_CAM_ON_A_STRING;
        break;
    }

    if (player->m_nPedState == PEDSTATE_EXIT_CAR) {
        m_nModeToGoTo = MODE_FOLLOWPED;

        CEntity::SafeCleanUpRef(m_pTargetEntity);
        m_pTargetEntity = player;
        CEntity::SafeRegisterRef(m_pTargetEntity);
    }

    CEntity::ClearReference(m_pAttachedEntity);

    m_bEnable1rstPersonCamCntrlsScript = false;
    m_bAllow1rstPersonWeaponsCamera = false;
    m_bUseScriptZoomValuePed = false;
    m_bUseScriptZoomValueCar = false;
    m_fAvoidTheGeometryProbsTimer = 0.0f;
    m_bStartInterScript = true;
    m_bCameraJustRestored = true;
}

// 0x50BAB0
void CCamera::RestoreWithJumpCut() {
    m_bRestoreByJumpCut = true;
    m_bLookingAtPlayer = true;
    m_bLookingAtVector = false;
    m_nTypeOfSwitch = eSwitchType::JUMPCUT;
    m_nWhoIsInControlOfTheCamera = 0;
    m_fPositionAlongSpline = 0.0f;
    m_bStartingSpline = false;
    m_bUseNearClipScript = false;
    m_nModeObbeCamIsInForCar = 30;
    m_bScriptParametersSetForInterp = false;
    // 0x50BAED / 0x50BAF0 / 0x50BAF3: the exe also sets these three (the port left them untouched)
    m_bCameraJustRestored = true;
    m_bEnable1rstPersonCamCntrlsScript = false;
    m_bAllow1rstPersonWeaponsCamera = false;

    CVehicle* vehicle = FindPlayerVehicle();
    CPlayerPed* player = FindPlayerPed();

    if (vehicle) {
        m_nModeToGoTo = MODE_CAM_ON_A_STRING;
        CEntity::SafeCleanUpRef(m_pTargetEntity);
        m_pTargetEntity = vehicle;
    } else {
        m_nModeToGoTo = MODE_FOLLOWPED;
        CEntity::SafeCleanUpRef(m_pTargetEntity);
        m_pTargetEntity = player;
    }
    CEntity::SafeRegisterRef(m_pTargetEntity);

    switch (player->m_nPedState) {
    case PEDSTATE_ENTER_CAR:
    case PEDSTATE_CARJACK:
    case PEDSTATE_OPEN_DOOR:
        m_nModeToGoTo = MODE_CAM_ON_A_STRING;
        break;
    }

    if (player->m_nPedState == PEDSTATE_EXIT_CAR) {
        m_nModeToGoTo = MODE_FOLLOWPED;

        CEntity::SafeCleanUpRef(m_pTargetEntity);
        m_pTargetEntity = player;
        CEntity::SafeRegisterRef(m_pTargetEntity);
    }

    if (!m_bCooperativeCamMode) {
        m_bUseScriptZoomValuePed = false;
        m_bUseScriptZoomValueCar = false;
        return;
    }

    CPlayerPed* player0 = FindPlayerPed(0);
    CPlayerPed* player1 = FindPlayerPed(1);

    if (!player0) {
        m_bUseScriptZoomValuePed = false;
        m_bUseScriptZoomValueCar = false;
        return;
    }

    if (!player1) {
        m_bUseScriptZoomValuePed = false;
        m_bUseScriptZoomValueCar = false;
        return;
    }

    CEntity::SafeCleanUpRef(m_pTargetEntity);

    if (!player0->IsInVehicle() || !player1->IsInVehicle()) {
        m_nModeToGoTo = m_nModeForTwoPlayersNotBothInCar;
        m_pTargetEntity = player0;
        CEntity::SafeRegisterRef(m_pTargetEntity);

        m_bUseScriptZoomValuePed = false;
        m_bUseScriptZoomValueCar = false;
        return;
    }

    if (player0->m_pVehicle == player1->m_pVehicle) {
        if (m_bAllowShootingWith2PlayersInCar) {
            m_nModeToGoTo = m_nModeForTwoPlayersSameCarShootingAllowed;
        } else {
            m_nModeToGoTo = m_nModeForTwoPlayersSameCarShootingNotAllowed;
        }
    } else {
        m_nModeToGoTo = m_nModeForTwoPlayersSeparateCars;
    }

    m_pTargetEntity = player0->m_pVehicle;
    CEntity::SafeRegisterRef(m_pTargetEntity);

    m_bUseScriptZoomValuePed = false;
    m_bUseScriptZoomValueCar = false;
}

// 0x50BD20
void CCamera::SetCamCutSceneOffSet(const CVector& offset) {
    m_vecCutSceneOffset = offset;
}

// 0x50BD40
void CCamera::SetCameraDirectlyBehindForFollowPed_CamOnAString() {
    m_bCamDirectlyBehind = true;
    CPed* player = FindPlayerPed();
    if (player) {
        m_fPedOrientForBehindOrInFront = CGeneral::GetATanOfXY(player->GetForward().x, player->GetForward().y);
    }
}

// 0x50BD70
void CCamera::SetCameraDirectlyInFrontForFollowPed_CamOnAString() {
    m_bCamDirectlyInFront = true;
    CPed* player = FindPlayerPed();
    if (player != nullptr) {
        m_fPedOrientForBehindOrInFront = CGeneral::GetATanOfXY(player->GetForward().x, player->GetForward().y);
    }
}

// unused
// 0x50BDA0
void CCamera::SetCameraDirectlyBehindForFollowPed_ForAPed_CamOnAString(CPed* targetPed) {
    if (!targetPed) {
        return;
    }

    m_bCamDirectlyBehind = true;
    m_bLookingAtPlayer = false;

    TheCamera.m_pTargetEntity = targetPed;
    CEntity::ChangeEntityReference(GetActiveCamera().m_pCamTargetEntity, targetPed);
    // 0x50BE0B..0x50BE1B: `GetATanOfXY(forward.x, forward.y)` like the "in front" variant; the port used GetHeading (atan2(-x, y)), a quarter turn off
    m_fPedOrientForBehindOrInFront = CGeneral::GetATanOfXY(targetPed->GetForward().x, targetPed->GetForward().y);
}

// 0x50BE30
void CCamera::SetCameraDirectlyInFrontForFollowPed_ForAPed_CamOnAString(CPed* targetPed) {
    if (!targetPed) {
        return;
    }

    m_bLookingAtPlayer = false;
    m_pTargetEntity = targetPed;

    CCam& camera = GetActiveCamera();
    CEntity::SafeCleanUpRef(camera.m_pCamTargetEntity);

    camera.m_pCamTargetEntity = targetPed;
    camera.m_pCamTargetEntity->RegisterReference(camera.m_pCamTargetEntity);

    m_bCamDirectlyInFront = true;
    m_fPedOrientForBehindOrInFront = CGeneral::GetATanOfXY(targetPed->GetForward().x, targetPed->GetForward().y);
}

// 0x50BEC0
void CCamera::SetCamPositionForFixedMode(const CVector& fixedModeSource, const CVector& fixedModeUpOffset) {
    m_vecFixedModeSource = fixedModeSource;
    m_vecFixedModeUpOffSet = fixedModeUpOffset;
    m_bGarageFixedCamPositionSet = false;
    CAM26RA("setfix.ra"); CAM26("setfix", "srcx,srcy,srcz,upx,upy,upz", fixedModeSource.x, fixedModeSource.y, fixedModeSource.z, fixedModeUpOffset.x, fixedModeUpOffset.y, fixedModeUpOffset.z);
}

// 0x50BF00
void CCamera::SetFadeColour(uint8 red, uint8 green, uint8 blue) {
    m_bFadeTargetIsSplashScreen = false;
    if (red == 2 && green == 2 && blue == 2) {
        m_bFadeTargetIsSplashScreen = true;
    }

    CDraw::FadeRed   = red;
    CDraw::FadeGreen = green;
    CDraw::FadeBlue  = blue;
}

// 0x50BF40
void CCamera::SetMotionBlur(uint8 red, uint8 green, uint8 blue, int32 value, eMotionBlurType blurType) {
    m_nBlurRed    = red;
    m_nBlurGreen  = green;
    m_nBlurBlue   = blue;
    m_nBlurType   = blurType;
    m_nMotionBlur = value;
}

// 0x50BF80
void CCamera::SetMotionBlurAlpha(int32 alpha) {
    m_nMotionBlurAddAlpha = alpha;
}

// 0x50BF90
void CCamera::SetNearClipScript(float nearClip) {
    m_fNearClipScript = nearClip;
    m_bUseNearClipScript = true;
}

// 0x50BFB0
void CCamera::SetNewPlayerWeaponMode(eCamMode mode, int16 minZoom, int16 maxZoom) {
    m_PlayerWeaponMode.m_nMode     = mode;
    m_PlayerWeaponMode.m_nMinZoom  = minZoom;
    m_PlayerWeaponMode.m_nMaxZoom  = maxZoom;
    m_PlayerWeaponMode.m_fDuration = 0.0f;
}

// 0x50BFF0
bool CCamera::Using1stPersonWeaponMode() const {
    switch (m_PlayerWeaponMode.m_nMode) {
    case MODE_SNIPER:
    case MODE_M16_1STPERSON:
    case MODE_ROCKETLAUNCHER:
    case MODE_ROCKETLAUNCHER_HS:
    case MODE_HELICANNON_1STPERSON:
    case MODE_CAMERA:
    case MODE_AIMWEAPON_ATTACHED:
        return true;
    default:
        return false;
    }
}

// 0x50C030
void CCamera::SetParametersForScriptInterpolation(float interpolationToStopMoving, float interpolationToCatchUp, uint32 timeForInterpolation) {
    m_nScriptTimeForInterpolation = timeForInterpolation;
    m_bScriptParametersSetForInterp = true;
    m_fScriptPercentageInterToStopMoving = interpolationToStopMoving * ExeRecip(100.0f);
    m_fScriptPercentageInterToCatchUp = interpolationToCatchUp * ExeRecip(100.0f);
}

// 0x50C070
void CCamera::SetPercentAlongCutScene(float percent) {
    // 0x50C0A8: `percent * 0.01f` first (0x858C58), then the finish time as an unsigned int converted via fild + 2^32 fixup
    const auto SetTime = [percent](CCam& cam) {
        x87d finishTime = (x87d)(int32)cam.m_nFinishTime; // fild: exact, signed
        if ((int32)cam.m_nFinishTime < 0) {
            finishTime += (x87d)4294967296.0; // 0x858C54 (rounded by the x87 add)
        }
        cam.m_fTimeElapsedFloat = (float)((x87d)percent * (x87d)std::bit_cast<float>(0x3C23D70Au) * finishTime);
    };
    auto& cam = m_aCams[m_nActiveCam];
    if (cam.m_nMode == eCamMode::MODE_FLYBY) {
        SetTime(cam);
        return;
    }

    auto& other = m_aCams[(m_nActiveCam + 1) % 2]; // NOTE: Not an assignment (the port used to copy the whole CCam over the active one)
    if (other.m_nMode == eCamMode::MODE_FLYBY) {
        SetTime(other);
    }
}

// 0x50C100
void CCamera::SetRwCamera(RwCamera* camera) {
    m_pRwCamera = camera;
    m_mViewMatrix.Attach(&camera->viewMatrix, false);
}

// 0x50C140
void CCamera::SetWideScreenOn() {
    m_bWideScreenOn = true;
    m_bWantsToSwitchWidescreenOff = false;
}

// 0x50C150
void CCamera::SetWideScreenOff() {
    m_bWantsToSwitchWidescreenOff = m_bWideScreenOn;
}

// 0x50C160
void CCamera::SetZoomValueFollowPedScript(int16 zoomMode) {
    switch (zoomMode) {
    case 0:
        m_fPedZoomValueScript = 0.25f;
        break;
    case 1:
        m_fPedZoomValueScript = 1.50f;
        break;
    case 2:
        m_fPedZoomValueScript = 2.90f;
        break;
    default:
        break; // exe 0x50C160: any other value only sets the flag, the zoom value stays (the port used to store 0.25)
    }
    m_bUseScriptZoomValuePed = true;
}

// zoomMode : 0- ZOOM_ONE , 1- ZOOM_TWO , 2- ZOOM_THREE
// 0x50C1B0
void CCamera::SetZoomValueCamStringScript(int16 zoomMode) {
    auto entity = m_aCams[0].m_pCamTargetEntity;

    // 0x50C1BA: the exe tests the entity TYPE (`[entity + 0x36] & 7 == ENTITY_TYPE_VEHICLE`); the port tested the status (STATUS_SIMPLE)
    if (entity->GetIsTypeVehicle()) {
        // 0x50C1D9: `arrPos` starts as 0 and the result of GetArrPosForVehicleType is ignored (the port VERIFYed it)
        int32 arrPos = 0;
        GetArrPosForVehicleType(static_cast<eVehicleType>(entity->AsVehicle()->GetVehicleAppearance()), arrPos);
        switch (zoomMode) {
        case 0: m_fCarZoomValueScript = std::array{ -1.0f, -0.2f, -3.20f, 0.05f, -2.41f }[arrPos]; break; // 0x8CC3E0
        case 1: m_fCarZoomValueScript = std::array{ +1.0f, +1.4f, +0.65f, 1.90f, +6.49f }[arrPos]; break; // 0x8CC3F4
        case 2: m_fCarZoomValueScript = std::array{ +6.0f, +6.0f, +15.9f, 15.9f, +15.0f }[arrPos]; break; // 0x8CC408
        default: break; // 0x50C248: any other value only sets the flag, the zoom value stays
        }
        m_bUseScriptZoomValueCar = true;
    } else {
        SetZoomValueFollowPedScript(zoomMode);
    }
}

// 0x50C260
void CCamera::StartCooperativeCamMode() {
    m_bCooperativeCamMode = true;
    CGameLogic::n2PlayerPedInFocus = eFocusedPlayer::NONE;
}

// 0x50C270
void CCamera::StopCooperativeCamMode() {
    m_bCooperativeCamMode = false;
    CGameLogic::n2PlayerPedInFocus = eFocusedPlayer::NONE;
}

// 0x50C280
void CCamera::AllowShootingWith2PlayersInCar(bool bAllow) {
    m_bAllowShootingWith2PlayersInCar = bAllow;
}

// 0x50C290
void CCamera::StoreValuesDuringInterPol(CVector* sourceDuringInter, CVector* targetDuringInter, CVector* upDuringInter, float* FOVDuringInter) {
    m_vecSourceDuringInter = *sourceDuringInter;
    m_vecTargetDuringInter = *targetDuringInter;
    m_vecUpDuringInter     = *upDuringInter;
    m_fFOVDuringInter      = *FOVDuringInter;

    auto dist = *sourceDuringInter - m_vecTargetDuringInter;
    m_fBetaDuringInterPol = CGeneral::GetATanOfXY(dist.x, dist.y);

    float distOnGround = dist.Magnitude2D();
    m_fAlphaDuringInterPol = CGeneral::GetATanOfXY(distOnGround, dist.z);
}

// 0x50C360
void CCamera::UpdateTargetEntity() {
    m_bPlayerWasOnBike = m_pTargetEntity && m_pTargetEntity->GetIsTypeVehicle() && m_pTargetEntity->AsVehicle()->m_vecMoveSpeed.SquaredMagnitude() > 0.3f;

    const auto player = FindPlayerPed();
    assert(player);

    // 0x50C372 (bl): false unless the camera is controlled by 2 (exe sets it to true only inside that branch)
    auto something{ false };
    if (m_nWhoIsInControlOfTheCamera == 2) {
        something = true;
        switch (m_nModeObbeCamIsInForCar) {
        case 8:
        case 7: {
            if (player->m_nPedState != PEDSTATE_ARRESTED) {
                something = false;
            }

            if (!FindPlayerVehicle()) {
                CEntity::ChangeEntityReference(m_pTargetEntity, player);
            }

            break;
        }
        }
    }

    if (!m_bLookingAtPlayer && !something || m_bTransitionState) {
        if (m_pTargetEntity) {
            if (!m_bTargetJustBeenOnTrain) {
                return;
            }
        }
        
    }

    bool playerDoingSomethingWhileDriveBy{};
    if ([&, this]() { // Check is player doing drive-by
        if (!FindPlayerVehicle()) {
            return true;
        }

        if (!CGameLogic::IsCoopGameGoingOn()) {
            if (player->GetTaskManager().GetSimplestActiveTaskAs<CTaskSimpleGangDriveBy>()) {
                return true;
            }
        }

        return false;
    }()) {
        CEntity::ChangeEntityReference(m_pTargetEntity, player);

        playerDoingSomethingWhileDriveBy = [this, player] {
            switch (player->m_nPedState) {
            case PEDSTATE_ENTER_CAR:
            case PEDSTATE_CARJACK:
            case PEDSTATE_OPEN_DOOR:
                return true;
            }
            return false;
        }();

        if (!playerDoingSomethingWhileDriveBy) {
            auto& cam = GetActiveCam();
            if (cam.m_pCamTargetEntity != m_pTargetEntity) {
                CEntity::ChangeEntityReference(cam.m_pCamTargetEntity, m_pTargetEntity);
            }
        }
    } else {
        CEntity::ChangeEntityReference(m_pTargetEntity, FindPlayerVehicle());
    }

    const auto canEnterCar = player && player->m_pVehicle && player->m_pVehicle->CanPedOpenLocks(player); // Inverted this variable

    if (canEnterCar && player->m_nPedState == PEDSTATE_ENTER_CAR && !playerDoingSomethingWhileDriveBy) {
        if (m_nCarZoom) {
            // 0x50C612: the exe stores player->m_pVehicle itself (FindPlayerEntity would return the ped while bInVehicle is not yet set)
            CEntity::ChangeEntityReference(m_pTargetEntity, player->m_pVehicle);
        }
    }

    if (canEnterCar) {
        switch (player->m_nPedState) {
        case PEDSTATE_CARJACK:
        case PEDSTATE_OPEN_DOOR: {
            if (!playerDoingSomethingWhileDriveBy) {
                if (m_nCarZoom) {
                    CEntity::ChangeEntityReference(m_pTargetEntity, player->m_pVehicle); // 0x50C618
                }
            }

            if (!player->m_pVehicle) { // 0x50C6B5-0x50C6ED: raw m_pVehicle test (+0x58C)
                CEntity::ChangeEntityReference(m_pTargetEntity, player);
            }
        }
        }
    }

    switch (player->m_nPedState) {
    case PEDSTATE_EXIT_CAR:
    case PEDSTATE_DRAGGED_FROM_CAR:
        CEntity::ChangeEntityReference(m_pTargetEntity, player);
    }

    if (m_pTargetEntity->GetIsTypeVehicle()) {
        if (m_nCarZoom == 0) {
            if (player->m_nPedState == PEDSTATE_ARRESTED) {
                CEntity::ChangeEntityReference(m_pTargetEntity, player);
            }
        }
    }
}

// 0x50C7C0
void CCamera::TakeControl(CEntity* target, eCamMode modeToGoTo, eSwitchType switchType, int32 whoIsInControlOfTheCamera) {
    CAM26RA("take.ra"); CAM26("take", "mode,switch,who,curWho,entModel", (float)modeToGoTo, (float)switchType, (float)whoIsInControlOfTheCamera, (float)m_nWhoIsInControlOfTheCamera, (float)(target ? target->m_nModelIndex : -1));
    if (!m_bCinemaCamera) {
        if (whoIsInControlOfTheCamera == 2 && m_nWhoIsInControlOfTheCamera == 1) {
            return;
        }
    }
    m_nWhoIsInControlOfTheCamera = whoIsInControlOfTheCamera;

    const auto [newGoToMode, newTargetEntity] = [&, this]() -> std::tuple<eCamMode, CEntity*>{
        if (target) {
            return {
                [&, this] {
                    if (modeToGoTo == MODE_NONE) {
                        // 0x50C840: the exe tests the type of the camera's CURRENT target (`[this + 0x958]`), not of `target` (a null current target faults in the exe too)
                        switch (m_pTargetEntity->GetType()) {
                        case ENTITY_TYPE_PED:
                            return MODE_FOLLOWPED;
                        case ENTITY_TYPE_VEHICLE:
                            return MODE_CAM_ON_A_STRING;
                        }
                    }
                    return modeToGoTo;
                }(),
                target
            };
        }

        return { modeToGoTo, FindPlayerEntity() };
    }();

    CEntity::ChangeEntityReference(m_pTargetEntity, newTargetEntity);
    m_nModeToGoTo = newGoToMode;

    m_nTypeOfSwitch    = switchType;
    m_bLookingAtPlayer = m_bLookingAtVector = false;
    m_bStartInterScript = true;
}

// 0x50C8B0
void CCamera::TakeControlNoEntity(const CVector& fixedModeVector, eSwitchType switchType, int32 whoIsInControlOfTheCamera) {
    CAM26RA("takeNE.ra"); CAM26("takeNE", "vx,vy,vz,switch,who,curWho", fixedModeVector.x, fixedModeVector.y, fixedModeVector.z, (float)switchType, (float)whoIsInControlOfTheCamera, (float)m_nWhoIsInControlOfTheCamera);
    if (whoIsInControlOfTheCamera == 2 && m_nWhoIsInControlOfTheCamera == 1)
        return;

    m_nWhoIsInControlOfTheCamera = whoIsInControlOfTheCamera;
    m_bLookingAtVector           = true;
    m_nModeToGoTo                = MODE_FIXED;
    m_bLookingAtPlayer           = false;
    m_vecFixedModeVector         = fixedModeVector;
    m_nTypeOfSwitch              = switchType;
    m_bStartInterScript          = true;
}

// 0x50C910
void CCamera::TakeControlAttachToEntity(CEntity* target, CEntity* attached, CVector* attachedCamOffset, CVector* attachedCamLookAt, float tilt, eSwitchType switchType, int32 whoIsInControlOfTheCamera) {
    if (whoIsInControlOfTheCamera == 2 && m_nWhoIsInControlOfTheCamera == 1) {
        return;
    }
    m_nWhoIsInControlOfTheCamera = whoIsInControlOfTheCamera;

    if (!attached) {
        if (FindPlayerVehicle(-1, false)) {
            attached = FindPlayerVehicle(-1, false);
        } else {
            attached = CWorld::Players[CWorld::PlayerInFocus].m_pPed; // NOTE: not `FindPlayerPed`
        }
    }

    if (target) {
        CEntity::ChangeEntityReference(m_pTargetEntity, target);
        m_bLookingAtVector = false;
    } else {
        m_bLookingAtVector = true;
        // 0x509760 - "are the vectors different" (unordered counts as different)
        const bool differ = attachedCamLookAt->x != attachedCamOffset->x
                         || attachedCamLookAt->y != attachedCamOffset->y
                         || attachedCamLookAt->z != attachedCamOffset->z;
        m_vecAttachedCamLookAt = differ ? *attachedCamLookAt : CVector{ 0.f, 0.f, 0.f };
    }

    if (attachedCamOffset->x == 0.f && attachedCamOffset->y == 0.f && attachedCamOffset->z == 0.f) {
        m_vecAttachedCamOffset = CVector{ 0.f, 0.f, 2.f };
    } else {
        m_vecAttachedCamOffset = *attachedCamOffset;
    }

    m_fAttachedCamAngle = tilt;
    CEntity::ChangeEntityReference(m_pAttachedEntity, attached); // NOTE: the original crashes if `attached` is null here
    m_nModeToGoTo       = MODE_ATTACHCAM;
    m_nTypeOfSwitch     = switchType;
    m_bLookingAtPlayer  = false;
    m_bStartInterScript = true;
    // NOTSA: the original calls `FindPlayerPed(-1)` here and discards the result
}

// 0x50CAE0
void CCamera::TakeControlWithSpline(eSwitchType switchType) {
    m_bLookingAtPlayer = false;
    m_bLookingAtVector = false;
    m_bCutsceneFinished = false;
    m_nModeToGoTo = MODE_FLYBY;
    m_nTypeOfSwitch = switchType;
    m_bStartInterScript = true;
}

// 0x50CB10
void CCamera::UpdateAimingCoors(const CVector& aimingTargetCoors) {
    m_vecAimingTargetCoors = aimingTargetCoors;
}

// 0x515BD0
void CCamera::UpdateSoundDistances() {
    const auto mode = GetActiveCam().m_nMode;
    bool isFirstPersonLikeMode = false;
    switch (mode) {
    case MODE_1STPERSON:
    case MODE_SNIPER:
    case MODE_SNIPER_RUNABOUT:
    case MODE_ROCKETLAUNCHER_RUNABOUT:
    case MODE_ROCKETLAUNCHER_RUNABOUT_HS:
    case MODE_M16_1STPERSON_RUNABOUT:
    case MODE_FIGHT_CAM_RUNABOUT:
    case MODE_1STPERSON_RUNABOUT:
    case MODE_HELICANNON_1STPERSON:
    case MODE_CAMERA:
    case MODE_M16_1STPERSON:
    case MODE_ROCKETLAUNCHER:
    case MODE_ROCKETLAUNCHER_HS:
        isFirstPersonLikeMode = true;
    }

    // The point is `scale` times the camera's forward vector away from the camera (sic)
    const float scale = isFirstPersonLikeMode && m_pTargetEntity->GetIsTypePed()
        ? 0.5f  // 0x858B8C
        : 5.0f; // 0x858C80
    const auto& fwd = m_mCameraMatrix.GetForward();
    const auto  pos = GetPosition();
    const float fz  = (float)((x87d)fwd.z * scale);
    const CVector point{
        (float)((x87d)fwd.x * scale + pos.x),
        (float)((x87d)fwd.y * scale + pos.y),
        (float)((x87d)fz + pos.z)
    };

    const auto idx = (uint16)(CTimer::m_FrameCounter % 12);
    if (idx == 0) {
        m_fSoundDistUpAsReadOld = m_fSoundDistUpAsRead;

        CColPoint colPoint;
        CEntity*  hitEntity;
        if (CWorld::ProcessVerticalLine(point, (float)((x87d)point.z + (x87d)20.0), colPoint, hitEntity, true, false, false, false, true, false, nullptr)) {
            m_fSoundDistUpAsRead = colPoint.m_vecPoint.z - point.z;
        } else {
            m_fSoundDistUpAsRead = 20.f; // 0x858BA4
        }
    }

    const x87d f = (x87d)(int16)(idx + 1) * (x87d)0.16666667f; // 0x85F0A0 (1/6)
    m_fSoundDistUp = (float)(((x87d)1.0 - f) * m_fSoundDistUpAsReadOld + f * m_fSoundDistUpAsRead);
}

// unused
// 0x50CB90
void CCamera::SetNearClipBasedOnPedCollision(float arg2) {
    const float v0 = gpCamColVars[4];
    float nearClip = (0.3f - v0) * ((std::sqrt(arg2) / gNearClipPedDistDivisor) * gNearClipPedScale) + v0; // NOTE: operation order as in the original
    if (nearClip < v0) {
        nearClip = v0;
    }
    RwCameraSetNearClipPlane(Scene.m_pRwCamera, nearClip);
}

// TODO: eAimingType
// 0x50CBF0
void CCamera::SetColVarsAimWeapon(int32 aimingType) {
    switch (aimingType) {
    case 0:
        CCamera::SetCamCollisionVarDataSet(0);
        break;
    case 1:
        CCamera::SetCamCollisionVarDataSet(1);
        break;
    case 2:
        CCamera::SetCamCollisionVarDataSet(2);
        break;
    case 3:
        CCamera::SetCamCollisionVarDataSet(3);
        break;
    default:
        return;
    }
}

// 0x50CC50
void CCamera::SetColVarsPed(ePedType pedType, int32 nCamPedZoom) {
    const int32 camColVars = [=] {
        switch (pedType) {
        case PED_TYPE_PLAYER1:
            return nCamPedZoom + 3;
        case PED_TYPE_PLAYER2:
            return nCamPedZoom + 6;
        default:
            return -1; // exe 0x50CC50: any other ped type returns without touching the collision set (the port used to switch to set 0)
        }
    }();
    if (camColVars < 0) {
        return;
    }

    if (camColVars != gCurCamColVars) {
        gCurCamColVars = camColVars;
        gCurDistForCam = 1.0f;
        gpCamColVars = gCamColVars[camColVars];
    }
}

// 0x50CD30
void CCamera::CameraGenericModeSpecialCases(CPed* targetPed) {
    m_nExtraEntitiesCount = 0;

    if (!targetPed) {
        return;
    }

    auto* taskHold = static_cast<CTaskSimpleHoldEntity*>(targetPed->GetIntelligence()->GetTaskHold(false));
    if (!taskHold || !taskHold->m_pEntityToHold) {
        return;
    }

    m_pExtraEntity[m_nExtraEntitiesCount++] = taskHold->m_pEntityToHold; // exe 0x50CD56: the held entity (`[taskHold + 8]`), not the ped
}

// 0x50CD80
void CCamera::CameraPedModeSpecialCases() {
    CCollision::bCamCollideWithVehicles = true;
    CCollision::bCamCollideWithObjects  = true;
    CCollision::bCamCollideWithPeds     = true;
}

// 0x50CDA0
void CCamera::CameraPedAimModeSpecialCases(CPed* ped) {
    CameraPedModeSpecialCases();

    if (ped->IsInVehicle()) {
        m_pExtraEntity[m_nExtraEntitiesCount++] = ped->m_pVehicle;
    }
}

// 0x50CDE0
void CCamera::CameraVehicleModeSpecialCases(CVehicle* vehicle) {
    // exe 0x50CDE0: squared speed ((x*x + y*y) + z*z, x87) against 0.2f squared (global 0x8CCC88); unordered / equal counts as slow; slow sets 0.010000001f (0x3C23D70B), the port stored 0.1f
    const CVector& spd = vehicle->m_vecMoveSpeed;
    const float speedSq = spd.x * spd.x + spd.y * spd.y + spd.z * spd.z;
    const auto slow = !(speedSq > 0.2f * 0.2f);
    CCollision::relVelCamCollisionVehiclesSqr = slow ? 0.010000001f : 1.0f;
    CCollision::bCamCollideWithVehicles = true;
    CCollision::bCamCollideWithPeds     = slow;
    CCollision::bCamCollideWithObjects  = slow;

    if (vehicle->m_pVehicleBeingTowed) {
        m_pExtraEntity[m_nExtraEntitiesCount++] = vehicle->m_pVehicleBeingTowed;
    }
}

// 0x50CE80
bool CCamera::IsExtraEntityToIgnore(CEntity* entity) {
    for (int32 i = 0; i < m_nExtraEntitiesCount; i++) { // exe 0x50CE80 scans the first `count` slots only (the port searched the whole array)
        if (m_pExtraEntity[i] == entity) {
            return true;
        }
    }
    return false;
}

// 0x420C40
bool CCamera::IsSphereVisible(const CVector& origin, float radius, RwMatrix* transformMatrix) {
    // NOTE: x87 extended precision in the original, intermediates are `double` here. All the early-outs
    //       are written so that NaN doesn't reject (`!(a > b)` in the original's FCOMP + test flags terms)
    CVector pos = origin;
    RwV3dTransformPoints(&pos, &pos, 1, transformMatrix);

    const x87d r = radius;
#ifdef NOTSA_STATEHASH // BOOTLOG67 (log only, pure reads: the same 6 tests as below)
    if (notsa::rr::Sv67Want()) {
        const auto& n67 = m_avecFrustumNormals;
        const int t67[6] = {
            (x87d)pos.y + r < (double)CDraw::ms_fNearClipZ, (x87d)pos.y - r > (double)CDraw::ms_fFarClipZ,
            (x87d)pos.x * n67[0].x + (x87d)pos.y * n67[0].y > r, (x87d)pos.x * n67[1].x + (x87d)pos.y * n67[1].y > r,
            (x87d)pos.z * n67[2].z + (x87d)pos.y * n67[2].y > r, (x87d)pos.z * n67[3].z + (x87d)pos.y * n67[3].y > r,
        };
        notsa::rr::BootLog67Sv(transformMatrix == (RwMatrix*)&m_mMatInverse ? "inv" : "other", pos, radius, CDraw::ms_fNearClipZ, CDraw::ms_fFarClipZ, n67.data(), t67);
    }
#endif
    if ((x87d)pos.y + r < (double)CDraw::ms_fNearClipZ) {
        return false;
    }
    if ((x87d)pos.y - r > (double)CDraw::ms_fFarClipZ) {
        return false;
    }
    const auto& n = m_avecFrustumNormals;
    if ((x87d)pos.x * n[0].x + (x87d)pos.y * n[0].y > r) {
        return false;
    }
    if ((x87d)pos.x * n[1].x + (x87d)pos.y * n[1].y > r) {
        return false;
    }
    if ((x87d)pos.z * n[2].z + (x87d)pos.y * n[2].y > r) {
        return false;
    }
    if ((x87d)pos.z * n[3].z + (x87d)pos.y * n[3].y > r) {
        return false;
    }
    return true;
}

// 0x420D40 - NOTE: Function has no hook
bool CCamera::IsSphereVisible(const CVector& origin, float radius) {
    return IsSphereVisible(origin, radius, (RwMatrix*)&m_mMatInverse)
        || (m_bMirrorActive && IsSphereVisible(origin, radius, (RwMatrix*)&m_mMatMirrorInverse));
}

// 0x50CEB0
bool CCamera::ConsiderPedAsDucking(CPed* ped) {
    auto task = ped->GetIntelligence()->GetTaskDuck(true);
    return task && ped->bIsDucking && !task->m_bIsAborting;
}

// 0x50CEF0
void CCamera::ResetDuckingSystem(CPed* ped) {
    m_fDuckCamMotionFactor    = 0.0f;
    m_fDuckAimCamMotionFactor = 0.0f;
    if (!ped)
        return;

    auto* task = ped->GetIntelligence()->GetTaskDuck(true);
    if (!task)
        return;

    if (!ped->bIsDucking || task->m_bIsAborting)
        return;

    float factor;
    if (ped->m_vecMoveSpeed.SquaredMagnitude() <= std::bit_cast<float>(0x358637BEu)) // 0x50CF56: float at 0x8630EC, one ulp above 0.000001f. NOTE: the exe compares the SQUARED length (no sqrt), as HandleCameraMotionForDucking does (exe 0x50CF56)
        factor = 0.3f - 1.0f;
    else
        factor = 0.3f - 0.5f;

    m_fDuckCamMotionFactor    = factor;
    m_fDuckAimCamMotionFactor = -0.35f;
}

// arg5 always used as false
// 0x50CFA0
void CCamera::HandleCameraMotionForDucking(CPed* ped, CVector* source, CVector* targPosn, bool arg5) {
    float target = 0.0f;
    if (const auto* const task = ped->GetIntelligence()->GetTaskDuck(true); task && ped->bIsDucking && !task->m_bIsAborting) {
        target = ped->m_vecMoveSpeed.SquaredMagnitude() <= std::bit_cast<float>(0x358637BEu) // 0x50CFFA: float at 0x8630EC, one ulp above 0.000001f
            ? 0.3f - 1.0f
            : 0.3f - 0.5f;
    }
    if (!arg5) {
        m_fDuckCamMotionFactor += CTimer::GetTimeStep() * 0.1f * (target - m_fDuckCamMotionFactor);
    }
    if (source) {
        source->z += m_fDuckCamMotionFactor;
    }
    if (targPosn) {
        targPosn->z += m_fDuckCamMotionFactor;
    }
}

// arg5 always used as false
// 0x50D090
void CCamera::HandleCameraMotionForDuckingDuringAim(CPed* ped, CVector* source, CVector* targPosn, bool arg5) {
    float target = 0.0f;
    if (const auto* const task = ped->GetIntelligence()->GetTaskDuck(true); task && ped->bIsDucking && !task->m_bIsAborting) {
        target = -0.35f;
    }
    if (!arg5) {
        m_fDuckAimCamMotionFactor += CTimer::GetTimeStep() * 0.13f * (target - m_fDuckAimCamMotionFactor);
    }
    if (source) {
        source->z += m_fDuckAimCamMotionFactor;
    }
    if (targPosn) {
        targPosn->z += m_fDuckAimCamMotionFactor;
    }
}

// 0x50D160
void CCamera::VectorMoveLinear(CVector* to, CVector* from, float duration, bool bMoveLinearWithEase) {
    // NOTE: the original reads the ms timer as signed int and corrects negative values by 2^32
    const double now = ExeTimeMS(); // exe 0x50D160: fild kept unrounded on the FPU stack: start = (float)now, end = (float)(now + duration) (one rounding)
    m_fMoveLinearStartTime = static_cast<float>(now);
    m_fMoveLinearEndTime   = static_cast<float>(X87R(now + duration));
    m_vecMoveLinearPosnStart = *from;
    m_vecMoveLinearPosnEnd   = *to;
    m_bMoveLinearWithEase    = bMoveLinearWithEase;
}

// 0x50D1D0
void CCamera::VectorTrackLinear(CVector* to, CVector* from, float duration, bool bEase) {
    const double now = ExeTimeMS(); // exe 0x50D1D0, same as VectorMoveLinear
    m_fTrackLinearStartTime = static_cast<float>(now);
    m_fTrackLinearEndTime   = static_cast<float>(X87R(now + duration));
    m_vecTrackLinearStartPoint = *from;
    m_vecTrackLinearEndPoint   = *to;
    m_bTrackLinearWithEase  = bEase;
}

// 0x516400
void CCamera::AddShake(float duration, float a2, float a3, float a4, float a5) {
    return AddShakeSimple(duration, 1, 1.0f);
}

// 0x50D240
void CCamera::AddShakeSimple(float durationMs, int32 type, float intensity) {
    m_fShakeIntensity = intensity;
    m_nShakeType = type;
    const double now = ExeTimeMS(); // exe 0x50D240: end = (float)(now + duration), one rounding
    m_fStartShakeTime = static_cast<float>(now);
    m_fEndShakeTime = static_cast<float>(X87R(now + durationMs));
}

// 0x50D280
void CCamera::LerpFOV(float zoomInFactor, float zoomOutFactor, float timeLimit, bool bEase) {
    const double now = ExeTimeMS(); // exe 0x50D280: one rounding for the end time (see VectorMoveLinear)
    m_fStartZoomTime = static_cast<float>(now);
    m_fEndZoomTime = static_cast<float>(X87R(now + timeLimit));

    m_nZoomMode = bEase; // TODO: Rename
    m_fZoomInFactor = zoomInFactor;
    m_fZoomOutFactor = zoomOutFactor;
}

// 0x50B5D0
void CCamera::ProcessFade() {
    ZoneScoped;

    if (!m_bFading) {
        return;
    }

    float fadeAlpha = 0.0f;

    if (m_nFadeInOutFlag == eFadeFlag::FADE_OUT) {
        m_fFadeDuration == 0.0f
            ? (m_fFadeAlpha = 0.0f) // exe 0x50B5D0: duration 0 SETS the alpha (0 / 255), the port added 0 / 255 to it (a zero-length fade-out never ended)
            : (m_fFadeAlpha -= CTimer::GetTimeStepInSeconds() / m_fFadeDuration * 255.0f);

        if (m_fFadeAlpha > 0.0f) {
            CDraw::FadeValue = NOTSA_FTOL(uint8, m_fFadeAlpha);
            return;
        }

        m_bFading = false;
    } else {
        if (m_nFadeInOutFlag != eFadeFlag::FADE_IN) { // 0x50B640: `cmp ax, 0; jne 0x50B6B8` - a flag that is neither FADE_OUT (1) nor FADE_IN (0) (script-supplied) only refreshes FadeValue; the port faded in
            CDraw::FadeValue = NOTSA_FTOL(uint8, m_fFadeAlpha);
            return;
        }

        if (m_fFadeAlpha >= 255.0f) {
            m_bFading = false;
        }

        fadeAlpha = 255.0f;

        m_fFadeDuration == 0.0f
            ? (m_fFadeAlpha = 255.0f)
            : (m_fFadeAlpha += CTimer::GetTimeStepInSeconds() / m_fFadeDuration * 255.0f);

        if (m_fFadeAlpha < 255.0f) {
            CDraw::FadeValue = NOTSA_FTOL(uint8, m_fFadeAlpha);
            return;
        }
    }

    m_fFadeAlpha = fadeAlpha;
    CDraw::FadeValue = NOTSA_FTOL(uint8, m_fFadeAlpha);
}

// 0x50B6D0
void CCamera::ProcessMusicFade() {
    if (!m_bMusicFading)
        return;

    // 0x50B6E6: `fcomp 0; test ah, 0x41; jne` => the fade runs for `wait <= 0` and for an unordered (NaN) wait
    if (!(m_fTimeToWaitToFadeMusic > 0.0f)) {
        if (m_nMusicFadingDirection == eFadeFlag::FADE_OUT) {
            // 0x50B724: the factor goes up; `time to fade > 0` is `jp` (greater / unordered) in the exe
            if (!(m_fTimeToFadeMusic <= 0.0f)) {
                m_fEffectsFaderScalingFactor = CTimer::GetTimeStepInSeconds() / m_fTimeToFadeMusic + m_fEffectsFaderScalingFactor;
            } else {
                m_fEffectsFaderScalingFactor = 1.0f;
            }
            if (m_fEffectsFaderScalingFactor >= 1.0f) {
                m_bMusicFadedOut = false;
                m_bMusicFading = false;
                m_fEffectsFaderScalingFactor = 1.0f;
            }
        } else if (m_nFadeInOutFlag == eFadeFlag::FADE_IN) {
            // 0x50B781: BUG (original): the other direction is chosen by `m_nFadeInOutFlag` (this+0xC30, the screen fade), not by m_nMusicFadingDirection
            if (m_fEffectsFaderScalingFactor <= 0.0f) {
                m_bMusicFadedOut = true;
                m_bMusicFading = false;
                m_fEffectsFaderScalingFactor = 0.0f;
            }
            if (!(m_fTimeToFadeMusic <= 0.0f)) {
                m_fEffectsFaderScalingFactor = m_fEffectsFaderScalingFactor - CTimer::GetTimeStepInSeconds() / m_fTimeToFadeMusic;
            } else {
                m_fEffectsFaderScalingFactor = 0.0f;
            }
            if (m_fEffectsFaderScalingFactor <= 0.0f) {
                m_fEffectsFaderScalingFactor = 0.0f;
            }
        }
    } else {
        m_fTimeToWaitToFadeMusic = m_fTimeToWaitToFadeMusic - CTimer::GetTimeStepInSeconds();
    }

    if (!AudioEngine.IsLoadingTuneActive()) {
        AudioEngine.SetMusicFaderScalingFactor(m_fEffectsFaderScalingFactor);
        AudioEngine.SetEffectsFaderScalingFactor(m_fEffectsFaderScalingFactor);
    }
}

// unused, empty
// 0x50B880
void CCamera::ProcessObbeCinemaCameraPed() {
    // NOP
}

namespace {
bool IsActiveCamUnderWater(); // defined further down (0x50B830)

// Cinematic cam sequences (`ProcessObbeCinemaCamera*`): NOTSA names, unidentified globals
// The direction in which the sequences are stepped (1 or -1)
NOTSA_GLOBAL(gCineyCamDirection, 0x8CC471, (int8), { 1 });
// Car
NOTSA_GLOBAL(gCineyCamCarIdx, 0x8CCEEC, (int32), { -1 });
NOTSA_GLOBAL(gCineyCamCarTable, 0x8CC828, (int32[12]), { 20, 22, 7, 3, 22, 1, 21, 8, 2, 22, 5, 6 }); // last one is the fallback
NOTSA_GLOBAL(gCineyCamCarTime, 0xB70120, (uint32), {});
// Train
NOTSA_GLOBAL(gCineyCamTrainIdx, 0x8CCEF0, (int32), { -1 });
NOTSA_GLOBAL(gCineyCamTrainTable, 0x8CC858, (int32[7]), { 20, 22, 2, 21, 3 });
NOTSA_GLOBAL(gCineyCamTrainTime, 0xB70124, (uint32), {});
// Heli
NOTSA_GLOBAL(gCineyCamHeliIdx, 0x8CCEF4, (int32), { 14 });
NOTSA_GLOBAL(gCineyCamHeliTable, 0x8CC874, (int32[8]), { 26, 27, 23, 20, 22, 28, 23 });
NOTSA_GLOBAL(gCineyCamHeliTime, 0xB70128, (uint32), {});
// Plane
NOTSA_GLOBAL(gCineyCamPlaneIdx, 0x8CCEF8, (int32), { -1 });
NOTSA_GLOBAL(gCineyCamPlaneTable, 0x8CC894, (int32[7]), { 26, 27, 20, 22, 28, 23 });
NOTSA_GLOBAL(gCineyCamPlaneTime, 0xB7012C, (uint32), {});
// Boat
NOTSA_GLOBAL(gCineyCamBoatIdx, 0x8CCEFC, (int32), { 14 });
NOTSA_GLOBAL(gCineyCamBoatTable, 0x8CC8B0, (int32[4]), { 20, 3, 18 });
NOTSA_GLOBAL(gCineyCamBoatTime, 0xB70130, (uint32), {});

// Shown the first time a cinematic cam is started
void ShowCineyCamHelpMessage(const CCamera& cam) {
    if (gbCineyCamMessageDisplayed > 0 && !cam.m_bCinemaCamera) {
        gbCineyCamMessageDisplayed--;
        CHud::SetHelpMessage(TheText.Get("CINCAM"), true, false, false);
    }
}

// Steps `seqIdx` (wrapping around at `count`) and tries to start the cam from the table at that index
bool StepCineyCamSeq(CCamera& cam, int32& seqIdx, const int32* table, int32 count) {
    seqIdx = (gCineyCamDirection + seqIdx) % count;
    if (seqIdx < 0) {
        seqIdx = count - 1;
    } else if (seqIdx > count - 1) {
        seqIdx = 0;
    }
    return cam.TryToStartNewCamMode(table[seqIdx]);
}

// Looks for a cam of the sequence that can be started (at most `count` + 1 tries).
// Returns false if there's none (or only the one after `count` tries, which the original treats the same way)
bool StartNextCineyCam(CCamera& cam, int32& seqIdx, const int32* table, int32 count) {
    int32 numTries = 0;
    if (StepCineyCamSeq(cam, seqIdx, table, count)) {
        return true;
    }
    for (;;) {
        if (numTries > count) {
            return false;
        }
        numTries++;
        if (StepCineyCamSeq(cam, seqIdx, table, count)) {
            return numTries < count;
        }
    }
}
}

// 0x51D770
bool CCamera::IsItTimeForNewCamera(int32 camSequence, int32 startTime) {
    // NOTSA names, unidentified globals
    NOTSA_GLOBAL_LOCAL(s_MaxTimeSinceStartAbs, 0x8CCDF8, (float), { 20000.0f }); // 20000.0 - Above this (ms) the cam is always changed
    NOTSA_GLOBAL_LOCAL(s_MaxTimeSinceStart, 0x8CCDF0, (float), { 15000.0f }); // 15000.0 - Above this (ms) most of the cams are changed
    NOTSA_GLOBAL_LOCAL(s_bStickWasCentered, 0x8CCDF4, (bool), { true });  // Initially true, the right stick has to be centered to change the cam by it again

    // NOTE: x87 extended precision in the original: the intermediates are `double`, the vectors are floats
    const auto MagExt = [](const CVector& v) { // 0x4082C0 - `CVector::Magnitude`
        return std::sqrt(((x87d)v.x * v.x + (x87d)v.y * v.y) + (x87d)v.z * v.z);
    };

    if (camSequence < 0) {
        return true;
    }

    // Time since the start of the cam. NOTE: `FILD` is signed, thus the correction (2^32 from 0x858C54) for times above 2^31
    const uint32 now = CTimer::GetTimeInMS();
    x87d       sinceStartExt = (x87d)(int32)now;
    if ((int32)now < 0) {
        sinceStartExt += 4294967296.0f;
    }
    sinceStartExt -= (x87d)startTime;
    if (sinceStartExt > (double)s_MaxTimeSinceStartAbs) { // the compare is done before the value is rounded to float
        return true;
    }
    const float sinceStart = (float)sinceStartExt;

    // Right stick -> change the cam
    const float stickX = (float)CPad::GetPad(0)->NewState.RightStickX; // 0x53FB70
    if (std::fabs(stickX) <= 32.0f) { // 0x85950C
        s_bStickWasCentered = true;
    } else if (std::fabs(stickX) > 96.0f && s_bStickWasCentered) { // 0x863218
        gCineyCamDirection = 1;
        if (stickX <= 0.0f) {
            gCineyCamDirection = -1;
        }
        s_bStickWasCentered = false;
        return true;
    }

    if (camSequence > 29) {
        return false;
    }

    // Is the player in a boat (and the cam's target isn't a Skimmer)?
    const auto IsPlayerInBoatNotSkimmer = [&] { // NOTE: `FindPlayerVehicle` is called twice in the original (no side effects)
        const auto* const veh = FindPlayerVehicle(-1, false);
        return veh && veh->m_nVehicleType == VEHICLE_TYPE_BOAT && m_pTargetEntity->m_nModelIndex != MODEL_SKIMMER;
    };
    // Is there a clear line from the player to the camera? (Buildings only)
    const auto IsPlayerVisibleFromCam = [&] {
        return CWorld::GetIsLineOfSightClear(FindPlayerCoors(-1), m_vecFixedModeSource, true, false, false, false, false, false, false);
    };
    // Is there a clear line from the cam's target to the active cam's position? (Buildings only)
    const auto IsTargetVisibleFromActiveCam = [&] {
        return CWorld::GetIsLineOfSightClear(m_pTargetEntity->GetPosition(), GetActiveCam().m_vecSource, true, false, false, false, false, false, false);
    };
    // Player's position relative to the cam (as the original does it, the vector's `z` is zeroed for the 2D checks)
    const auto PlayerOffsetFromCam = [&](bool zeroZ) {
        CVector offset = FindPlayerCoors(-1) - m_vecFixedModeSource;
        if (zeroZ) {
            offset.z = 0.0f;
        }
        return offset;
    };
    // Dot product with the player's speed, the term order of the original (the `z` is multiplied by 0.0 and its order varies)
    const auto SpeedDotZFirst = [](const CVector& offset) { // (y * sy + sz * 0) + x * sx
        const auto& speed = FindPlayerSpeed(-1);
        return ((x87d)offset.y * speed.y + (x87d)speed.z * 0.0f) + (x87d)offset.x * speed.x;
    };
    const auto SpeedDotZLast = [](const CVector& offset) { // (y * sy + x * sx) + sz * 0
        const auto& speed = FindPlayerSpeed(-1);
        return ((x87d)offset.y * speed.y + (x87d)offset.x * speed.x) + (x87d)speed.z * 0.0f;
    };
    const auto SetNearClipAndReturnFalse = [] { // 0x7EE1D0 - `RwCameraSetNearClipPlane`
        RwCameraSetNearClipPlane(Scene.m_pRwCamera, 0.15f);
        return false;
    };
    auto& activeCam = GetActiveCam();

    switch (camSequence) {
    case 0: {
        if (const auto* const veh = FindPlayerVehicle(-1, false)) {
            if (IsPlayerInBoatNotSkimmer()) {
                return true;
            }
            if (veh->m_nModelIndex == MODEL_RHINO) {
                return true;
            }
            if (!IsTargetVisibleFromActiveCam()) {
                return true;
            }
        }
        if (now > (uint32)startTime + 5000u) {
            return true;
        }
        return SetNearClipAndReturnFalse();
    }
    case 1: {
        if (sinceStart > s_MaxTimeSinceStart) {
            return true;
        }
        if (IsPlayerInBoatNotSkimmer()) {
            return true;
        }
        if (!IsPlayerVisibleFromCam()) {
            return true;
        }
        const auto offset = PlayerOffsetFromCam(true);
        if (MagExt(offset) > 40.0f && SpeedDotZFirst(offset) > 0.0) { // 0x858A10
            return true;
        }
        return MagExt(offset) < 4.5f; // 0x863214
    }
    case 2: {
        if (sinceStart > s_MaxTimeSinceStart) {
            return true;
        }
        if (IsPlayerInBoatNotSkimmer()) {
            return true;
        }
        if (!IsPlayerVisibleFromCam()) {
            return true;
        }
        const auto offset = PlayerOffsetFromCam(true);
        if (MagExt(offset) < 2.0f) { // 0x858CA0
            x87d nearClip = MagExt(offset) * 0.5f;
            if (nearClip < (double)0.05f) { // 0x858C28
                nearClip = 0.05f;
            }
            m_fNearClipScript     = (float)nearClip;
            m_bUseNearClipScript = true;
        }
        if (MagExt(offset) > 29.0f && SpeedDotZFirst(offset) > 0.0) { // 0x863210
            return true;
        }
        if (MagExt(offset) < 2.0f) {
            return true;
        }
        return SetNearClipAndReturnFalse();
    }
    case 3: {
        if (sinceStart > s_MaxTimeSinceStart) {
            return true;
        }
        if (!IsPlayerVisibleFromCam()) {
            return true;
        }
        const auto offset = PlayerOffsetFromCam(true);
        if (MagExt(offset) > 48.0f && SpeedDotZLast(offset) > 0.0) { // 0x862D38
            return true;
        }
        return SetNearClipAndReturnFalse();
    }
    case 4:
    case 6:
        return now > (uint32)startTime + 3000u;
    case 5: {
        if (sinceStart > s_MaxTimeSinceStart) {
            return true;
        }
        if (IsPlayerInBoatNotSkimmer()) {
            return true;
        }
        if (!IsPlayerVisibleFromCam()) {
            return true;
        }
        const auto offset = PlayerOffsetFromCam(true);
        if (!(MagExt(offset) > 38.0f)) { // 0x86320C
            return false;
        }
        return SpeedDotZFirst(offset) > 0.0;
    }
    case 7: {
        if (now > (uint32)startTime + 2000u) {
            auto* const veh = FindPlayerVehicle(-1, false);
            // BUG: The original doesn't check for the player not being in a vehicle (calls `GetIsOnScreen` on null)
            if (notsa::IsFixBugs() && !veh) {
                return true;
            }
            if (!veh->GetIsOnScreen()) { // 0x534540
                return true;
            }
        }
        return false;
    }
    case 8: {
        if (sinceStart > s_MaxTimeSinceStart) {
            return true;
        }
        if (IsPlayerInBoatNotSkimmer()) {
            return true;
        }
        if (!IsTargetVisibleFromActiveCam()) {
            return true;
        }
        if (now > (uint32)startTime + 1000u) {
            return true;
        }
        m_fNearClipScript     = 0.6f; // 0x3F19999A
        m_bUseNearClipScript = true;
        return false;
    }
    case 15: {
        if (sinceStart > s_MaxTimeSinceStart) {
            return true;
        }
        if (!FindPlayerVehicle(-1, false)) {
            return false;
        }
        if (!IsPlayerVisibleFromCam()) {
            return true;
        }
        const auto offset = PlayerOffsetFromCam(true);
        if (MagExt(offset) > 44.0f && SpeedDotZLast(offset) > 0.0) { // 0x858FF8
            return true;
        }
        return MagExt(offset) < 3.0f; // 0x858B3C
    }
    case 16: {
        if (sinceStart > s_MaxTimeSinceStart) {
            return true;
        }
        if (!FindPlayerVehicle(-1, false)) {
            return false;
        }
        if (!IsPlayerVisibleFromCam()) {
            return true;
        }
        const auto offset = PlayerOffsetFromCam(true);
        if (MagExt(offset) > 50.0f) { // 0x858B40
            return true;
        }
        return MagExt(offset) < 3.0f;
    }
    case 17: {
        if (sinceStart > s_MaxTimeSinceStart) {
            return true;
        }
        if (!FindPlayerVehicle(-1, false)) {
            return false;
        }
        if (!IsPlayerVisibleFromCam()) {
            return true;
        }
        const auto offset = PlayerOffsetFromCam(true);
        if (MagExt(offset) > 50.0f && SpeedDotZLast(offset) > 0.0) {
            return true;
        }
        return MagExt(offset) < 2.0f;
    }
    case 18: {
        if (sinceStart > s_MaxTimeSinceStart) {
            return true;
        }
        if (!IsPlayerVisibleFromCam()) {
            return true;
        }
        const auto offset = PlayerOffsetFromCam(false); // NOTE: `z` is kept
        if (MagExt(offset) > 57.0f) { // 0x863208
            return true;
        }
        return MagExt(offset) < 1.0f; // 0x858624
    }
    case 19: {
        if (sinceStart > s_MaxTimeSinceStart) {
            return true;
        }
        if (!IsPlayerVisibleFromCam()) {
            return true;
        }
        const auto offset = PlayerOffsetFromCam(true);
        if (MagExt(offset) > 36.0f) { // 0x863204
            return true;
        }
        return MagExt(offset) < 2.0f;
    }
    case 20: return !activeCam.Process_DW_HeliChaseCam(true);    // 0x51A740
    case 21: return !activeCam.Process_DW_CamManCam(true);       // 0x51B120
    case 22: return !activeCam.Process_DW_BirdyCam(true);        // 0x51B850
    case 23: return !activeCam.Process_DW_PlaneSpotterCam(true); // 0x51C250
    case 24:
    case 25:
        TheCamera.m_bUseNearClipScript = false; // 0xB6F059
        return true;
    case 26: return !activeCam.Process_DW_PlaneCam1(true);       // 0x51C760
    case 27: return !activeCam.Process_DW_PlaneCam2(true);       // 0x51CC30
    case 28: return !activeCam.Process_DW_PlaneCam3(true);       // 0x51D100
    case 29:
        return now > (uint32)startTime + 5000u;
    default: // 9 - 14
        return false;
    }
}

// 0x526C80
void CCamera::ProcessObbeCinemaCameraPlane() {
    if (!bDidWeProcessAnyCinemaCam) {
        gCineyCamPlaneIdx       = -1;
        gCamModeChangedByPlayer = true;
        ShowCineyCamHelpMessage(*this);
    }

    if (bDidWeProcessAnyCinemaCam
        && !IsActiveCamUnderWater()
        && !IsItTimeForNewCamera(gCineyCamPlaneTable[gCineyCamPlaneIdx], (int32)gCineyCamPlaneTime)
    ) {
        m_nModeObbeCamIsInForCar  = gCineyCamPlaneIdx;
        bDidWeProcessAnyCinemaCam = true;
        return;
    }

    if (StartNextCineyCam(*this, gCineyCamPlaneIdx, gCineyCamPlaneTable, 6)) {
        gCineyCamPlaneTime = CTimer::GetTimeInMS();
    } else {
        gCineyCamPlaneIdx = 6;
        if (GetActiveCam().m_nMode != MODE_CAM_ON_A_STRING) {
            TryToStartNewCamMode(MODE_PED_DEAD_BABY);
            gCineyCamPlaneTime = CTimer::GetTimeInMS();
        }
    }
    m_nModeObbeCamIsInForCar  = gCineyCamPlaneIdx;
    bDidWeProcessAnyCinemaCam = true;
}

// 0x526950
void CCamera::ProcessObbeCinemaCameraTrain() {
    if (!bDidWeProcessAnyCinemaCam) {
        gCineyCamTrainIdx = -1;
        ShowCineyCamHelpMessage(*this);
        gCamModeChangedByPlayer = true;
    }

    if (bDidWeProcessAnyCinemaCam && !IsItTimeForNewCamera(gCineyCamTrainTable[gCineyCamTrainIdx], (int32)gCineyCamTrainTime)) {
        m_nModeObbeCamIsInForCar  = gCineyCamTrainIdx;
        bDidWeProcessAnyCinemaCam = true;
        return;
    }

    const bool found = StartNextCineyCam(*this, gCineyCamTrainIdx, gCineyCamTrainTable, 6);
    gCineyCamTrainTime = CTimer::GetTimeInMS();
    if (!found) {
        gCineyCamTrainIdx = 6;
        TryToStartNewCamMode(gCineyCamTrainTable[6]);
    }
    m_nModeObbeCamIsInForCar  = gCineyCamTrainIdx;
    bDidWeProcessAnyCinemaCam = true;
}

// 0x50B890
void CCamera::ProcessWideScreenOn() {
    if (m_bWantsToSwitchWidescreenOff) {
        m_bWantsToSwitchWidescreenOff = false;
        m_bWideScreenOn = false;
        m_fWideScreenReductionAmount = 0.0f;
        m_fScreenReductionPercentage = 0.0f;
        m_fFOV_Wide_Screen = 0.0f;
    } else {
        m_fWideScreenReductionAmount = 1.0f;
        m_fScreenReductionPercentage = 30.0f;
        m_fFOV_Wide_Screen = m_aCams[m_nActiveCam].m_fFOV * 0.3f;
    }
}

// 0x516440
void CCamera::ProcessVectorTrackLinear() {
    const double now = ExeTimeMS(); // exe 0x516440: `now` unrounded (fild)
    if (now <= m_fTrackLinearEndTime) {
        ProcessVectorTrackLinear(static_cast<float>((X87R(now - m_fTrackLinearStartTime)) / (static_cast<x87d>(m_fTrackLinearEndTime) - m_fTrackLinearStartTime)));
    } else if (m_bCameraPersistTrack) {
        m_bVecTrackLinearProcessed = true;
    }
}

// 0x50D350
void CCamera::ProcessVectorTrackLinear(float ratio) {
    m_bVecTrackLinearProcessed = true;
    const CVector& a = m_vecTrackLinearStartPoint;
    const CVector& b = m_vecTrackLinearEndPoint;
    const float t = m_bTrackLinearWithEase
        ? (X87R(x87::sin((270.0f - ratio * 180.0f) * 0.017453292f) + 1.0f)) * 0.5f
        : ratio;
    m_vecTrackLinear.x = (b.x - a.x) * t + a.x;
    m_vecTrackLinear.y = (b.y - a.y) * t + a.y;
    m_vecTrackLinear.z = (b.z - a.z) * t + a.z;
}

// 0x526E20
void CCamera::ProcessObbeCinemaCameraBoat() {
    if (!bDidWeProcessAnyCinemaCam) {
        gCineyCamBoatIdx = -1;
        ShowCineyCamHelpMessage(*this);
        gCamModeChangedByPlayer = true;
    }

    if (bDidWeProcessAnyCinemaCam && !IsItTimeForNewCamera(gCineyCamBoatTable[gCineyCamBoatIdx], (int32)gCineyCamBoatTime)) {
        m_nModeObbeCamIsInForCar  = gCineyCamBoatIdx;
        bDidWeProcessAnyCinemaCam = true;
        return;
    }

    if (StartNextCineyCam(*this, gCineyCamBoatIdx, gCineyCamBoatTable, 3)) {
        gCineyCamBoatTime = CTimer::GetTimeInMS();
    } else {
        gCineyCamBoatIdx = 3;
        if (GetActiveCam().m_nMode != MODE_CAM_ON_A_STRING) {
            TryToStartNewCamMode(MODE_PED_DEAD_BABY);
            gCineyCamBoatTime = CTimer::GetTimeInMS();
        }
    }
    m_nModeObbeCamIsInForCar  = gCineyCamBoatIdx;
    bDidWeProcessAnyCinemaCam = true;
}

// 0x5267C0
void CCamera::ProcessObbeCinemaCameraCar() {
    if (!bDidWeProcessAnyCinemaCam) {
        gCineyCamCarIdx = -1;
        ShowCineyCamHelpMessage(*this);
        gCamModeChangedByPlayer = true;
    }

    if (bDidWeProcessAnyCinemaCam && !IsItTimeForNewCamera(gCineyCamCarTable[gCineyCamCarIdx], (int32)gCineyCamCarTime)) {
        m_nModeObbeCamIsInForCar  = gCineyCamCarIdx;
        bDidWeProcessAnyCinemaCam = true;
        return;
    }

    const bool found = StartNextCineyCam(*this, gCineyCamCarIdx, gCineyCamCarTable, 11);
    gCineyCamCarTime = CTimer::GetTimeInMS();
    if (!found) {
        gCineyCamCarIdx = 11;
        TryToStartNewCamMode(gCineyCamCarTable[11]);
    }
    m_nModeObbeCamIsInForCar  = gCineyCamCarIdx;
    bDidWeProcessAnyCinemaCam = true;
}

// 0x526AE0
void CCamera::ProcessObbeCinemaCameraHeli() {
    if (!bDidWeProcessAnyCinemaCam) {
        gCineyCamHeliIdx = -1;
        ShowCineyCamHelpMessage(*this);
        gCamModeChangedByPlayer = true;
    }

    if (bDidWeProcessAnyCinemaCam
        && !IsActiveCamUnderWater()
        && !IsItTimeForNewCamera(gCineyCamHeliTable[gCineyCamHeliIdx], (int32)gCineyCamHeliTime)
    ) {
        m_nModeObbeCamIsInForCar  = gCineyCamHeliIdx;
        bDidWeProcessAnyCinemaCam = true;
        return;
    }

    if (StartNextCineyCam(*this, gCineyCamHeliIdx, gCineyCamHeliTable, 7)) {
        gCineyCamHeliTime = CTimer::GetTimeInMS();
    } else {
        gCineyCamHeliIdx = 7;
        if (GetActiveCam().m_nMode != MODE_CAM_ON_A_STRING) {
            TryToStartNewCamMode(MODE_PED_DEAD_BABY);
            gCineyCamHeliTime = CTimer::GetTimeInMS();
        }
    }
    m_nModeObbeCamIsInForCar  = gCineyCamHeliIdx;
    bDidWeProcessAnyCinemaCam = true;
}

// 0x50D430
void CCamera::ProcessVectorMoveLinear(float ratio) {
    m_bVecMoveLinearProcessed = true;
    const CVector& a = m_vecMoveLinearPosnStart;
    const CVector& b = m_vecMoveLinearPosnEnd;
    const float t = m_bMoveLinearWithEase
        ? (X87R(x87::sin((270.0f - ratio * 180.0f) * 0.017453292f) + 1.0f)) * 0.5f
        : ratio;
    m_vecMoveLinear.x = (b.x - a.x) * t + a.x;
    m_vecMoveLinear.y = (b.y - a.y) * t + a.y;
    m_vecMoveLinear.z = (b.z - a.z) * t + a.z;
}

// 0x516500
void CCamera::ProcessFOVLerp() {
    if (const auto now = ExeTimeMS(); now <= m_fEndZoomTime) { /* Check if still processing */ // exe 0x516500: `now` stays unrounded (fild), ratio = (now - start) / (end - start) rounded once
        ProcessFOVLerp(static_cast<float>((X87R(now - m_fStartZoomTime)) / (static_cast<x87d>(m_fEndZoomTime) - m_fStartZoomTime)));
    } else if (m_bBlockZoom) { /* Finished */
        m_bFOVLerpProcessed = true;
    }
}

// 0x50D510
void CCamera::ProcessFOVLerp(float ratio) {
    m_bFOVLerpProcessed = true;
    if (m_nZoomMode) {
        m_fFOVNew = (m_fZoomOutFactor - m_fZoomInFactor) * (X87R(x87::sin((270.0f - ratio * 180.0f) * 0.017453292f) + 1.0f)) * 0.5f + m_fZoomInFactor;
    } else {
        m_fFOVNew = (m_fZoomOutFactor - m_fZoomInFactor) * ratio + m_fZoomInFactor;
    }
}

// 0x5164A0
void CCamera::ProcessVectorMoveLinear() {
    const double now = ExeTimeMS(); // exe 0x5164A0: `now` unrounded (fild)
    if (now <= m_fMoveLinearEndTime) {
        ProcessVectorMoveLinear(static_cast<float>((X87R(now - m_fMoveLinearStartTime)) / (static_cast<x87d>(m_fMoveLinearEndTime) - m_fMoveLinearStartTime)));
    } else if (m_bCameraPersistPosition) {
        m_bVecMoveLinearProcessed = true;
    }
}

// unused
// 0x51A6F0
void CCamera::ProcessShake() {
    const x87d timeNow = (x87d)CTimer::GetTimeInMS();
    if (timeNow <= m_fEndShakeTime) {
        ProcessJiggle((float)((timeNow - m_fStartShakeTime) / ((x87d)m_fEndShakeTime - m_fStartShakeTime)));
    }
}

namespace {
// The helpers below are what the original's `CVector` / `CMatrix` functions do (extended precision with a fixed term order;
// the shared ones round to float / add in another order).

// 0x59C910 - `CVector::Normalise`. A length of 0 (or less) only writes `x = 1` (NaN takes the sqrt path)
void NormaliseExt(CVector& v) {
    const x87d sumSq = ((x87d)v.x * v.x + (x87d)v.y * v.y) + (x87d)v.z * v.z;
    if (sumSq <= 0.0) {
        v.x = 1.0f;
    } else {
        const x87d recip = (x87d)1.0 / std::sqrt(sumSq);
        v.x = (float)(v.x * recip);
        v.y = (float)(v.y * recip);
        v.z = (float)(v.z * recip);
    }
}

// 0x59C730 - `CrossProduct`
CVector CrossProductExt(const CVector& a, const CVector& b) {
    return CVector{
        (float)((x87d)b.z * a.y - (x87d)a.z * b.y),
        (float)((x87d)b.x * a.z - (x87d)a.x * b.z),
        (float)((x87d)b.y * a.x - (x87d)a.y * b.x)
    };
}

// 0x59C810 - `Multiply3x3(out, v, m)`: `v` transformed by the transposed rotation of `m`
CVector Multiply3x3VMExt(const CVector& v, const CMatrix& m) {
    const auto &r = m.GetRight(), &f = m.GetForward(), &u = m.GetUp();
    return CVector{
        (float)(((x87d)r.y * v.y + (x87d)r.z * v.z) + (x87d)v.x * r.x),
        (float)(((x87d)f.y * v.y + (x87d)f.x * v.x) + (x87d)f.z * v.z),
        (float)(((x87d)u.y * v.y + (x87d)u.x * v.x) + (x87d)u.z * v.z)
    };
}
} // namespace

// The first param (shake intensity) is not used, the original reads `m_fShakeIntensity`
// 0x516560
void CCamera::ProcessJiggle(float) {
    auto& cam = GetActiveCam();

    // 0x516586 - Sets up the hand shakers (1 - 5) the first time it's called. NOTE: The original is not using `CHandShaker::SetDefaults` for this
    NOTSA_GLOBAL_LOCAL(s_HandShakersInitialised, 0xB70048, (bool), {});
    if (!s_HandShakersInitialised) {
        const auto Init = [](size_t idx, CVector lim, CVector motion, CVector slow, int32 twitchFreq, float twitchVel) {
            auto& hs = gHandShaker[idx];
            hs.m_lim              = lim;
            hs.m_motion           = motion;
            hs.m_slow             = slow;
            hs.m_scaleReactionMin = 0.3f;
            hs.m_scaleReactionMax = 1.0f;
            hs.m_twitchFreq       = twitchFreq;
            hs.m_twitchVel        = twitchVel;
        };
        const CVector motion{ 0.0002f, 0.0002f, 0.0001f };
        const CVector slow{ 1.3f, 1.3f, 1.4f };
        Init(1, { 0.02f, 0.02f, 0.01f }, motion, slow, 15, 0.001f);
        Init(2, { 0.02f, 0.02f, 0.04f }, motion, slow, 20, 0.001f);
        Init(3, { 0.02f, 0.02f, 0.01f }, motion, slow, 10, 0.0005f);
        Init(4, { 0.02f, 0.02f, 0.01f }, motion, slow, 20, 0.002f);
        Init(5, { 0.02f, 0.02f, 0.01f }, motion, slow, 2, 0.003f);
        s_HandShakersInitialised = true;
    }

    auto& hs = gHandShaker[m_nShakeType];
    hs.Process(m_fShakeIntensity);
    const float angle = hs.m_ang.z * m_fShakeIntensity;

    cam.m_vecFront = Multiply3x3VMExt(cam.m_vecFront, hs.m_resultMat); // 0x59C810
    NormaliseExt(cam.m_vecFront);

    cam.m_vecUp = CVector{ (float)x87::sin((double)angle), 0.0f, (float)x87::cos((double)angle) };

    auto side = CrossProductExt(cam.m_vecFront, cam.m_vecUp);
    NormaliseExt(side);
    cam.m_vecUp = CrossProductExt(side, cam.m_vecFront);

    if (cam.m_vecFront.x == 0.0f && cam.m_vecFront.y == 0.0f) {
        cam.m_vecFront.x = 0.0001f; // 0x38D1B717
        cam.m_vecFront.y = 0.0001f;
    }

    side = CrossProductExt(cam.m_vecFront, cam.m_vecUp);
    NormaliseExt(side);
    cam.m_vecUp = CrossProductExt(side, cam.m_vecFront);
}

// inlined - 0x52B845
// 0x516AE0
void CCamera::ProcessScriptedCommands() {
    ProcessVectorMoveLinear();
    ProcessVectorTrackLinear();
    ProcessFOVLerp();
}

// 0x52B730
void CCamera::Process() {
    ZoneScoped;
#ifdef NOTSA_STATEHASH
    struct Ct86End { const CCamera* c; ~Ct86End() { char b86[160]; Ct86Row(*c, "E", Ct86Vec(b86, "matPos", c->GetPosition()));
        { char fm[40]; std::snprintf(fm, sizeof fm, "fov=%s", notsa::rr::BootLog13F(CDraw::ms_fFOV)); // BOOTLOG159 (log only, pure reads): the matrix the hash reads
          Ct86X(*c, "EM", { { "right", c->m_mCameraMatrix.GetRight() }, { "front", c->m_mCameraMatrix.GetForward() }, { "up", c->m_mCameraMatrix.GetUp() }, { "gameCamPos", c->m_vecGameCamPos } }, fm); } } } ct86End{ this }; // BOOTLOG86 (log only, pure reads)
    notsa::rr::BootLog146Cam("CCamera::Process.entry", 0.f, 0, 0, 0, 0);
    struct Arc146End { ~Arc146End() { notsa::rr::BootLog146Cam("CCamera::Process.exit", 0.f, 0, 0, 0, 0); } } arc146End; // BOOTLOG146 (log only, pure reads)
#endif

    constexpr float PI     = std::numbers::pi_v<float>; // 0x858CB8
    constexpr float TWO_PI = 2.f * PI;                  // 0x858CBC

    // 0.5 - cos(x * pi) * 0.5 - NOTE: x87 extended precision is kept by the original, so callers decide when to round to float
    const auto EaseInOut = [](double x) { return (x87d)0.5 - X87R(x87::cos(X87R(x * (double)PI)) * 0.5); };

    // Keeps the camera at least 1.3 units (2D) away from the target (pushes it out along the same direction)
    const auto KeepAwayFromTarget = [](CVector& pos, const CVector& target) {
        constexpr float MIN_DIST = 1.3f; // 0x8CCF20
        const float dx = pos.x - target.x;
        const float dy = pos.y - target.y;
        if (std::sqrt((x87d)dy * dy + (x87d)dx * dx) < MIN_DIST) {
            const double angle = CGeneral::GetATanOfXYExt(dx, dy); // 0x52BDD6 / 0x52C125: `fld st(0); fcos ... fsin` consume the unrounded atan result on the x87 stack
            pos.x = (float)(X87R(x87::cos(angle) * MIN_DIST) + target.x);
            pos.y = (float)(X87R(x87::sin(angle) * MIN_DIST) + target.y);
        }
    };

    // Camera's heading, 0 if looking straight up/down
    const auto GetFrontHeading = [this]() -> float {
        const auto& front = GetActiveCam().m_vecFront;
        if (front.x == 0.f && front.y == 0.f) {
            return 0.f;
        }
        return CGeneral::GetATanOfXY(front.x, front.y);
    };

    ResetMadeInvisibleObjects();

    bool  bFollowingVehicle = false; // (Not looking forward, and the target is a vehicle)
    float fov               = 0.f;
    m_bJust_Switched        = false;

    m_vecRealPreviousCameraPosition = GetPosition();

    if (m_bLookingAtPlayer || m_bTargetJustBeenOnTrain || m_nWhoIsInControlOfTheCamera == 2) {
        UpdateTargetEntity();
    }

    if (!m_pTargetEntity) {
        m_pTargetEntity = FindPlayerPed(-1);
        m_pTargetEntity->RegisterReference(&m_pTargetEntity);
    }
    for (const auto camIdx : { (int32)m_nActiveCam, (m_nActiveCam + 1) % 2 }) {
        auto& camTarget = m_aCams[camIdx].m_pCamTargetEntity;
        if (!camTarget) {
            camTarget = m_pTargetEntity;
            camTarget->RegisterReference(&camTarget);
        }
    }

    CamControl();
    ProcessScriptedCommands(); // 0x52B845 - inlined

    if (m_bFading) {
        ProcessFade();
    }
    if (m_bMusicFading) {
        ProcessMusicFade();
    }
    if (m_bWideScreenOn) {
        ProcessWideScreenOn();
    }

    RwCameraSetNearClipPlane(Scene.m_pRwCamera, 0.3f);

    const float headingBefore = GetFrontHeading();
    GetActiveCam().Process();
    const float headingAfter = GetFrontHeading();
#ifdef NOTSA_STATEHASH
    if (notsa::rr::Ct86Want()) { // BOOTLOG159 CA (log only, pure reads): the active cam right after CCam::Process
        const auto& ac = GetActiveCam(); char pre[160]; std::snprintf(pre, sizeof pre, "mode=%d fov=%s headingBefore=%s headingAfter=%s bTransState=%d bMoveCamToAvoidGeom=%d lookingAtPlayer=%d", (int)ac.m_nMode, notsa::rr::BootLog13F(ac.m_fFOV), notsa::rr::BootLog13F(headingBefore), notsa::rr::BootLog13F(headingAfter), (int)m_bTransitionState, (int)m_bMoveCamToAvoidGeom, (int)m_bLookingAtPlayer);
        Ct86X(*this, "CA", { { "camSrc", ac.m_vecSource }, { "camFront", ac.m_vecFront }, { "camUp", ac.m_vecUp }, { "camFudge", ac.m_vecTargetCoorsForFudgeInter } }, pre);
    }
#endif

    if (m_bTransitionState && CTimer::GetTimeInMS() > m_nTimeTransitionStart + m_nTransitionDuration) {
        m_bTransitionState         = false;
        m_bDoingSpecialInterp      = false;
        m_bWaitForInterpolToFinish = false;
    }

    if (m_bUseNearClipScript) {
        RwCameraSetNearClipPlane(Scene.m_pRwCamera, m_fNearClipScript);
    }

    { // Did the camera heading change by a lot?
        x87d headingDiff = (x87d)headingAfter - (x87d)headingBefore;
        while (headingDiff >= PI) {
            headingDiff -= TWO_PI;
        }
        while (headingDiff < -PI) {
            headingDiff += TWO_PI;
        }
        if (std::abs(headingDiff) > 0.3f) {
            m_bJust_Switched = true;
        }
    }

    if (GetActiveCam().m_nDirectionWasLooking != LOOKING_DIRECTION_FORWARD && m_pTargetEntity->GetIsTypeVehicle()) {
        bFollowingVehicle = true;
    }

    const x87d timeNow = (x87d)CTimer::GetTimeInMS();
    if (timeNow <= m_fEndShakeTime) {
        ProcessJiggle((float)((timeNow - m_fStartShakeTime) / ((x87d)m_fEndShakeTime - m_fStartShakeTime)));
    }

    // NOTSA: Zero-initialised, the original leaves them uninitialised if the transition progress is NaN or > 1
    CVector source{}, target{}, front{}, up{};

#ifdef NOTSA_STATEHASH
    if (notsa::rr::Ct86Want()) { char pre[200]; std::snprintf(pre, sizeof pre, "bTransState=%d bFollowingVehicle=%d branchPlain=%d clearGeomVec=%s,%s,%s", (int)m_bTransitionState, (int)bFollowingVehicle, (int)(!m_bTransitionState || bFollowingVehicle), notsa::rr::BootLog13F(m_vecClearGeometryVec.x), notsa::rr::BootLog13F(m_vecClearGeometryVec.y), notsa::rr::BootLog13F(m_vecClearGeometryVec.z)); Ct86Row(*this, "XB", pre); } // BOOTLOG159 (log only, pure reads)
#endif
    if (!m_bTransitionState || bFollowingVehicle) {
        auto& cam = GetActiveCam();

        source = cam.m_vecSource;
        up     = cam.m_vecUp;
        if (m_bMoveCamToAvoidGeom) {
            source += m_vecClearGeometryVec;

            front = cam.m_vecTargetCoorsForFudgeInter - source;
            front.Normalise();

            CVector right = CrossProduct(front, up);
            right.Normalise();

            up = CrossProduct(right, front);
            up.Normalise();
        } else {
            front = cam.m_vecFront;
        }

        gbCamUnkB70143 = false;
        fov            = cam.m_fFOV;
    } else {
        // Interpolating between the previous and the current camera
        uint32 elapsed = CTimer::GetTimeInMS() - m_nTimeTransitionStart;
        if (!(elapsed < m_nTransitionDuration)) {
            elapsed = m_nTransitionDuration;
        }

        float t = (float)((x87d)elapsed / (x87d)m_nTransitionDuration); // Progress of the source/up/fov interpolation

        // Progress of the target interpolation
        x87d targetT = (x87d)elapsed / (x87d)m_nTransitionDurationTargetCoors;
        if (targetT < 0.0) {
            targetT = (x87d)0.0;
        } else if (targetT > 1.0) {
            targetT = (x87d)1.0;
        }

#ifdef NOTSA_STATEHASH
        if (notsa::rr::Ct86Want()) { char pre[300]; std::snprintf(pre, sizeof pre, "elapsed=%u dur=%u t=%s targetT=%s fracMov=%s fracCatch=%s mode=%d", (unsigned)elapsed, (unsigned)m_nTransitionDuration, notsa::rr::BootLog13F(t), notsa::rr::BootLog13F((float)targetT), notsa::rr::BootLog13F(m_fFractionInterToStopMoving), notsa::rr::BootLog13F(m_fFractionInterToStopCatchUp), (int)GetActiveCam().m_nMode); // BOOTLOG159 (log only, pure reads)
            Ct86X(*this, "XTR", { { "startSrc", m_vecStartingSourceForInterPol }, { "srcSpeedStart", m_vecSourceSpeedAtStartInter }, { "startUp", m_vecStartingUpForInterPol }, { "upSpeedStart", m_vecUpSpeedAtStartInter } }, pre); }
#endif
        // Target
        if (targetT <= m_fFractionInterToStopMovingTarget) { // Moving with the starting speed
            const x87d x = m_fFractionInterToStopMovingTarget != 0.f
                ? ((x87d)m_fFractionInterToStopMovingTarget - targetT) / m_fFractionInterToStopMovingTarget
                : (x87d)0.0;
            const x87d f = EaseInOut(x);

            const float y = (float)(X87R(f * m_vecTargetSpeedAtStartInter.y));
            const float z = (float)(X87R(f * m_vecTargetSpeedAtStartInter.z));
            m_vecTargetWhenInterPol.x = (float)(X87R(f * m_vecTargetSpeedAtStartInter.x) + m_vecStartingTargetForInterPol.x);
            m_vecTargetWhenInterPol.y = (float)((x87d)y + m_vecStartingTargetForInterPol.y);
            m_vecTargetWhenInterPol.z = (float)((x87d)z + m_vecStartingTargetForInterPol.z);
            target = m_vecTargetWhenInterPol;
        } else if (targetT > m_fFractionInterToStopMovingTarget) { // Catching up with the actual target
            const x87d x = m_fFractionInterToStopCatchUpTarget != 0.f
                ? (targetT - m_fFractionInterToStopMovingTarget) / m_fFractionInterToStopCatchUpTarget
                : (x87d)1.0;
            const float f = (float)EaseInOut(x);

            if (m_fFractionInterToStopMovingTarget == 0.f) {
                m_vecTargetWhenInterPol = m_vecStartingTargetForInterPol;
            }

            const auto& camTarget = GetActiveCam().m_vecTargetCoorsForFudgeInter;
            const x87d dx = (x87d)camTarget.x - m_vecTargetWhenInterPol.x;
            const x87d dy = (x87d)camTarget.y - m_vecTargetWhenInterPol.y;
            const float  dz = camTarget.z - m_vecTargetWhenInterPol.z;

            const float tx = (float)(dx * f);
            target.x = (float)((x87d)tx + m_vecTargetWhenInterPol.x);
            target.y = (float)(dy * f + m_vecTargetWhenInterPol.y);
            target.z = (float)((x87d)dz * f + m_vecTargetWhenInterPol.z);
        }
#ifdef NOTSA_STATEHASH
        if (notsa::rr::Ct86Want()) { // BOOTLOG86 XT (log only, pure reads): the target interpolation
            const auto F = &notsa::rr::BootLog13F;
            char pre[400]; std::snprintf(pre, sizeof pre, "elapsed=%u t=%s targetT=%s/%.17g durTgt=%u fracMovTgt=%s fracCatchTgt=%s fracMov=%s fracCatch=%s", (unsigned)elapsed, F(t), F((float)targetT), (double)targetT,
                (unsigned)m_nTransitionDurationTargetCoors, F(m_fFractionInterToStopMovingTarget), F(m_fFractionInterToStopCatchUpTarget), F(m_fFractionInterToStopMoving), F(m_fFractionInterToStopCatchUp));
            Ct86X(*this, "XT", { { "tgtWhen", m_vecTargetWhenInterPol }, { "startTgt", m_vecStartingTargetForInterPol }, { "tgtSpeedStart", m_vecTargetSpeedAtStartInter }, { "camFudge", GetActiveCam().m_vecTargetCoorsForFudgeInter } }, pre);
            Ct86X(*this, "XT2", { { "target", target } });
        }
#endif

        // Source, up, fov
        const auto SetupFrontAndUp = [&](bool bNormaliseUp) {
            if (bNormaliseUp) {
                up.Normalise();
            }
            const auto mode = GetActiveCam().m_nMode;
            if (mode == MODE_TOPDOWN || mode == MODE_TOP_DOWN_PED) {
                front.Normalise();
                up = CrossProduct(front, CVector{ -1.f, 0.f, 0.f });
            } else {
                front.Normalise();
                up.Normalise();
                CVector right = CrossProduct(front, up);
                right.Normalise();
                up = CrossProduct(right, front);
            }
            up.Normalise();
        };

        if (t <= m_fFractionInterToStopMoving) { // Moving with the starting speed
            const x87d x = m_fFractionInterToStopMoving != 0.f
                ? ((x87d)m_fFractionInterToStopMoving - t) / m_fFractionInterToStopMoving
                : (x87d)0.0;
            const x87d f = EaseInOut(x);
            t = (float)f;
#ifdef NOTSA_STATEHASH
            if (notsa::rr::Ct86Want()) { char pre[200]; std::snprintf(pre, sizeof pre, "branch=move x=%s/%.17g f=%.17g tF=%s", notsa::rr::BootLog13F((float)x), (double)x, (double)f, notsa::rr::BootLog13F(t)); Ct86Row(*this, "XB2", pre); } // BOOTLOG159 (log only, pure reads)
#endif

            // Source
            {
                const float z = (float)((x87d)t * m_vecSourceSpeedAtStartInter.z);
                m_vecSourceWhenInterPol.x = (float)(X87R(f * m_vecSourceSpeedAtStartInter.x) + m_vecStartingSourceForInterPol.x);
                m_vecSourceWhenInterPol.y = (float)((x87d)t * m_vecSourceSpeedAtStartInter.y + m_vecStartingSourceForInterPol.y);
                m_vecSourceWhenInterPol.z = (float)((x87d)z + m_vecStartingSourceForInterPol.z);
            }
            if (m_bLookingAtPlayer) {
                KeepAwayFromTarget(m_vecSourceWhenInterPol, target);
            }

            // Up
            {
                const float z = (float)((x87d)t * m_vecUpSpeedAtStartInter.z);
                m_vecUpWhenInterPol.x = (float)((x87d)t * m_vecUpSpeedAtStartInter.x + m_vecStartingUpForInterPol.x);
                m_vecUpWhenInterPol.y = (float)((x87d)t * m_vecUpSpeedAtStartInter.y + m_vecStartingUpForInterPol.y);
                m_vecUpWhenInterPol.z = (float)((x87d)z + m_vecStartingUpForInterPol.z);
            }

            // FOV
            m_fFOVWhenInterPol = (float)((x87d)t * m_fFOVSpeedAtStartInter + m_fStartingFOVForInterPol);

            source = m_vecSourceWhenInterPol;
            front  = target - source;
            StoreValuesDuringInterPol(&source, &m_vecTargetWhenInterPol, &m_vecUpWhenInterPol, &m_fFOVWhenInterPol);
#ifdef NOTSA_STATEHASH
            Ct86X(*this, "XSD", { { "srcDuringInter", m_vecSourceDuringInter }, { "tgtDuringInter", m_vecTargetDuringInter }, { "upDuringInter", m_vecUpDuringInter }, { "srcWhenInterPol", m_vecSourceWhenInterPol } }, "branch=move"); // BOOTLOG159 (log only, pure reads)
#endif
#ifdef NOTSA_STATEHASH
            Ct86X(*this, "XF0", { { "src", source }, { "target", target }, { "front", front } }, "branch=move"); // BOOTLOG86 (log only, pure reads)
#endif
            front.Normalise();
#ifdef NOTSA_STATEHASH
            Ct86X(*this, "XF1", { { "front", front } }, "branch=move"); // BOOTLOG86 (log only, pure reads)
#endif

            up = m_bLookingAtPlayer ? CVector{ 0.f, 0.f, 1.f } : m_vecUpWhenInterPol;

            SetupFrontAndUp(true);
#ifdef NOTSA_STATEHASH
            Ct86X(*this, "XU", { { "front", front }, { "up", up } }, "branch=move"); // BOOTLOG86 (log only, pure reads)
#endif

            fov = m_fFOVWhenInterPol;
        } else if (t <= 1.f) { // Catching up with the actual camera
            const x87d x = m_fFractionInterToStopCatchUp != 0.f
                ? ((x87d)t - m_fFractionInterToStopMoving) / m_fFractionInterToStopCatchUp
                : (x87d)1.0;
            const float f = (float)EaseInOut(x);
#ifdef NOTSA_STATEHASH
            if (notsa::rr::Ct86Want()) { char pre[240]; std::snprintf(pre, sizeof pre, "branch=catch t=%s x=%s/%.17g ease=%s fracMov=%s fracCatch=%s", notsa::rr::BootLog13F(t), notsa::rr::BootLog13F((float)x), (double)x, notsa::rr::BootLog13F(f), notsa::rr::BootLog13F(m_fFractionInterToStopMoving), notsa::rr::BootLog13F(m_fFractionInterToStopCatchUp)); // BOOTLOG159 (log only, pure reads)
                const auto& cm = GetActiveCam();
                Ct86X(*this, "XB2", { { "srcWhenInterPol", m_vecSourceWhenInterPol }, { "camSrc", cm.m_vecSource }, { "upWhenInterPol", m_vecUpWhenInterPol }, { "camUp", cm.m_vecUp } }, pre); }
#endif

            const auto& cam = GetActiveCam();

            source = m_vecSourceWhenInterPol + (cam.m_vecSource - m_vecSourceWhenInterPol) * f;
#ifdef NOTSA_STATEHASH
            Ct86X(*this, "XS0", { { "srcPreKeepAway", source } }, "branch=catch"); // BOOTLOG86 (log only, pure reads)
#endif
            if (m_bLookingAtPlayer) {
                KeepAwayFromTarget(source, target);
            }

            fov = (float)(((x87d)cam.m_fFOV - m_fFOVWhenInterPol) * f + m_fFOVWhenInterPol);

            up    = m_vecUpWhenInterPol + (cam.m_vecUp - m_vecUpWhenInterPol) * f;
            front = target - source;
            StoreValuesDuringInterPol(&source, &target, &up, &fov);
#ifdef NOTSA_STATEHASH
            Ct86X(*this, "XSD", { { "srcDuringInter", m_vecSourceDuringInter }, { "tgtDuringInter", m_vecTargetDuringInter }, { "upDuringInter", m_vecUpDuringInter }, { "srcWhenInterPol", m_vecSourceWhenInterPol } }, "branch=catch"); // BOOTLOG159 (log only, pure reads)
#endif
#ifdef NOTSA_STATEHASH
            if (notsa::rr::Ct86Want()) { char pre[64]; std::snprintf(pre, sizeof pre, "branch=catch f=%s", notsa::rr::BootLog13F(f)); // BOOTLOG86 (log only, pure reads)
                Ct86X(*this, "XF0", { { "src", source }, { "target", target }, { "front", front }, { "up", up } }, pre); }
#endif
            front.Normalise();
#ifdef NOTSA_STATEHASH
            Ct86X(*this, "XF1", { { "front", front } }, "branch=catch"); // BOOTLOG86 (log only, pure reads)
#endif

            if (m_bLookingAtPlayer) {
                up = CVector{ 0.f, 0.f, 1.f };
            }

            SetupFrontAndUp(false);
#ifdef NOTSA_STATEHASH
            Ct86X(*this, "XU", { { "front", front }, { "up", up } }, "branch=catch"); // BOOTLOG86 (log only, pure reads)
#endif

            fov = m_fFOVWhenInterPol;
        }

        // Keep track of the speed
        const CVector diff  = source - target;
        const float   alpha = CGeneral::GetATanOfXY((float)std::sqrt((x87d)diff.y * diff.y + (x87d)diff.x * diff.x), diff.z);
        const float   beta  = CGeneral::GetATanOfXY(diff.x, diff.y);
        GetActiveCam().KeepTrackOfTheSpeed(source, target, up, alpha, beta, fov);
    }

#ifdef NOTSA_STATEHASH
    { char b86[160]; Ct86Row(*this, "I", Ct86Vec(b86, "src", source)); } // BOOTLOG86 (log only, pure reads)
#endif
    // Don't let the camera go through the walls when transitioning
    if (m_bTransitionState && !m_bLookingAtVector && m_bLookingAtPlayer && !CCullZones::CamStairsForPlayer() && !m_bPlayerIsInGarage) {
        CColPoint colPoint;
        CEntity*  hitEntity = nullptr;
        if (CWorld::ProcessLineOfSight(m_pTargetEntity->GetPosition(), source, colPoint, hitEntity, true, false, false, true, false, true, true, false)) {
            source = colPoint.m_vecPoint;
            RwCameraSetNearClipPlane(Scene.m_pRwCamera, 0.05f);
        }
    }
#ifdef NOTSA_STATEHASH
    { char b86[160]; Ct86Row(*this, "L", Ct86Vec(b86, "src", source)); } // BOOTLOG86 (log only, pure reads)
#endif

    // Drunk camera
    if (CMBlur::Drunkness > 0.f) {
        const x87d angle = (x87d)gDrunkCamAngle * (x87d)0.017453292f; // 0x8595EC
        const double cosA  = x87::cos(angle);
        const double sinA  = x87::sin(angle);
        const float  cosF  = (float)cosA;
        const float  sinF  = (float)sinA;

        const x87d sourceMult = (x87d)CMBlur::Drunkness * (x87d)-0.02f; // 0x85904C
        source.x = (float)(X87R(cosA * sourceMult) + source.x);
        source.z = (float)(X87R(sinA * sourceMult) + source.z);

        up.Normalise();
        const x87d upMult = (x87d)CMBlur::Drunkness * (x87d)0.05f; // 0x858C28
        up.x = (float)((x87d)cosF * upMult + up.x);
        up.y = (float)((x87d)sinF * upMult + up.y);
        up.Normalise();

        front.Normalise();
        const x87d frontMult = (x87d)CMBlur::Drunkness * (x87d)-0.1f; // 0x858EF4
        front.x = (float)((x87d)cosF * frontMult + front.x);
        front.y = (float)((x87d)sinF * frontMult + front.y);
        front.Normalise();

        CVector right = CrossProduct(front, up);
        right.Normalise();
        up = CrossProduct(right, front);
        up.Normalise();

        gDrunkCamAngle += 5.f; // 0x858C80
    }

    // Update the camera matrix
    m_mCameraMatrix.GetRight()    = CrossProduct(up, front);
    m_mCameraMatrix.GetForward()  = front;
    m_mCameraMatrix.GetUp()       = up;
    m_mCameraMatrix.GetPosition() = source;

    // Camera shake
    {
        const uint32 sinceShakeStart = CTimer::GetTimeInMS() - m_nCamShakeStart;
        float shake = (float)((x87d)m_fCamShakeForce - (x87d)sinceShakeStart * (x87d)0.00028f); // 0x863280
        if (shake < 2.f) {
            if (!(shake > 0.f)) {
                shake = 0.f;
            }
        } else {
            shake = 2.f;
        }

        const uint32 rnd = CGeneral::GetRandomNumber() & 0xFFFF;
        const x87d mult = (x87d)shake * (x87d)0.1f; // 0x858B1C
        auto& camPos = m_mCameraMatrix.GetPosition();
        camPos.x = (float)((x87d)(int32)((rnd & 0xF) - 7) * mult + camPos.x);
        camPos.y = (float)((x87d)(int32)(((rnd >> 4) & 0xF) - 7) * mult + camPos.y);
        camPos.z = (float)((x87d)(int32)(((rnd >> 8) & 0xF) - 7) * mult + camPos.z);

        if (mult > 0.0 && m_nBlurType != eMotionBlurType::SNIPER) {
            const int32 alpha = 25 - NOTSA_FTOL(int32, (x87d)shake * -(x87d)255.0); // 0x86327C
            m_nMotionBlurAddAlpha = static_cast<uint32>(std::min(alpha, 150));
        }
    }

    // Blur when looking from the first person while the player's vehicle is (close to) upside down
    if (GetActiveCam().m_nMode == MODE_1STPERSON
        && FindPlayerVehicle(-1, false)
        && FindPlayerVehicle(-1, false)->GetUp().z < 0.2f // 0x858CC4
    ) {
        m_nBlurRed   = 255;
        m_nBlurGreen = 255;
        m_nBlurBlue  = 255;
        m_nBlurType  = eMotionBlurType::SNIPER;
        m_nMotionBlur = 240;
        gbFirstPersonUpsideDownBlur = true;
    } else if (gbFirstPersonUpsideDownBlur) {
        gbFirstPersonUpsideDownBlur = false;
    }

    CDraw::SetFOV(fov);
    CalculateDerivedValues(false, true);
    CopyCameraMatrixToRWCam(false);
    m_vecGameCamPos = m_mCameraMatrix.GetPosition();
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog146Cam("CCamera::Process.gameCamPosWritten", 0.f, 0, 0, 0, 0);
#endif
    UpdateSoundDistances();

    if (CCutsceneMgr::ms_running && !CCutsceneMgr::ms_useLodMultiplier) {
        m_fLODDistMultiplier = 1.f;
    } else {
        m_fLODDistMultiplier = 70.f / CDraw::ms_fFOV; // 0x858CE0
    }
    m_fGenerationDistMultiplier = m_fLODDistMultiplier;
    m_fLODDistMultiplier        = CRenderer::ms_lodDistScale * m_fLODDistMultiplier;

    RwCameraSetFarClipPlane(Scene.m_pRwCamera, (float)((x87d)NOTSA_FTOL(int32, (x87d)Scene.m_pRwCamera->farPlane * (x87d)100.0) * (x87d)0.01f));
    CDraw::ms_fNearClipZ = m_pRwCamera->nearPlane;
    CDraw::ms_fFarClipZ  = m_pRwCamera->farPlane;
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog68Final(); // BOOTLOG68 (log only, pure reads)
#endif

    // Camera's average speed
    if (m_bJustInitialized || m_bJust_Switched) {
        m_vecPreviousCameraPosition = m_mCameraMatrix.GetPosition();
        m_bJustInitialized          = false;
    }
    {
        const auto& camPos = m_mCameraMatrix.GetPosition();
        const x87d dx    = (x87d)camPos.x - m_vecPreviousCameraPosition.x;
        const x87d dy    = (x87d)camPos.y - m_vecPreviousCameraPosition.y;
        const x87d dz    = (x87d)camPos.z - m_vecPreviousCameraPosition.z;

        m_nNumFramesSoFar++;
        const x87d speedSoFar = std::sqrt(dz * dz + dy * dy + dx * dx) + m_fCameraSpeedSoFar;
        m_fCameraSpeedSoFar     = (float)speedSoFar;
        if (m_nNumFramesSoFar == m_nWorkOutSpeedThisNumFrames) {
            m_fCameraSpeedSoFar  = 0.f;
            m_nNumFramesSoFar    = 0;
            m_fCameraAverageSpeed = (float)(speedSoFar / (x87d)(int32)m_nWorkOutSpeedThisNumFrames);
        }
    }

    const float newOrientation = m_fOrientation + PI;
    m_vecPreviousCameraPosition = m_mCameraMatrix.GetPosition();

    {
        auto& cam = GetActiveCam();
        if (cam.m_nDirectionWasLooking != LOOKING_DIRECTION_FORWARD && cam.m_nMode != MODE_TOP_DOWN_PED) {
            cam.m_vecSource = cam.m_vecSourceBeforeLookBehind;
            m_fOrientation  = newOrientation;
        }
    }

    if (m_bTransitionState) {
        auto& activeCam = GetActiveCam();
        auto& otherCam  = m_aCams[(m_nActiveCam + 1) % 2];
        if (otherCam.m_pCamTargetEntity
            && m_pTargetEntity
            && m_pTargetEntity->GetIsTypePed()
            && !otherCam.m_pCamTargetEntity->GetIsTypeVehicle()
            && activeCam.m_nMode != MODE_TOP_DOWN_PED
            && otherCam.m_nDirectionWasLooking != LOOKING_DIRECTION_FORWARD
        ) {
            // BUG: Copies the `m_nActiveCam % 2`-th camera's (= the active one's, or the 1st if it's the debug cam) value into the *other* camera,
            //      most likely `otherCam.m_vecSourceBeforeLookBehind` was intended
            otherCam.m_vecSource = m_aCams[m_nActiveCam % 2].m_vecSourceBeforeLookBehind;
            m_fOrientation       = newOrientation;
        }
    }

    m_bCameraJustRestored = false;
    m_bMoveCamToAvoidGeom = false;

    // Underwater-ness: sample the water level slightly in front of the camera
    CVector samplePos;
    {
        // Direction the camera is facing (2D)
        double dirX;
        float  dirY, dirZ;
        if (m_matrix) {
            const auto& fwd = m_matrix->GetForward();
            dirX = fwd.x;
            dirY = fwd.y;
            dirZ = fwd.z;
        } else {
            dirX = -x87::sin((double)m_placement.m_fHeading);
            dirY = (float)x87::cos((double)m_placement.m_fHeading);
            dirZ = 0.f;
        }

        constexpr float SAMPLE_DIST = 0.4f; // 0x858EE8
        const auto&     pos         = GetPosition();
        const float     zMult       = (float)((x87d)dirZ * SAMPLE_DIST);
        samplePos.x = (float)(X87R(dirX * SAMPLE_DIST) + pos.x);
        samplePos.y = (float)((x87d)dirY * SAMPLE_DIST + pos.y);
        samplePos.z = (float)((x87d)zMult + pos.z);
    }

    float waterLevel;
    if (!CWaterLevel::GetWaterLevel(samplePos.x, samplePos.y, samplePos.z, waterLevel, true, nullptr)
        || (x87d)samplePos.z - 0.6f > waterLevel // 0x858CC8 - NOTE: compared in x87 extended precision
    ) {
        CWeather::UnderWaterness = 0.f;
        return;
    }

    const float depth = waterLevel - samplePos.z;
    CWeather::WaterDepth = depth < 0.f ? 0.f : depth;

    if ((x87d)samplePos.z + 0.6f < waterLevel) {
        CWeather::UnderWaterness = 1.f;
    } else {
        CWeather::UnderWaterness = (float)((x87d)1.0 - ((x87d)samplePos.z - ((x87d)waterLevel - 0.6f)) * (x87d)0.8333333f); // 0x863278
    }
}

// 0x514860
void CCamera::DrawBordersForWideScreen() {
    CRect rect;
    GetScreenRect(&rect);
    if (m_nBlurType == eMotionBlurType::NONE || m_nBlurType == eMotionBlurType::LIGHT_SCENE) {
        m_nMotionBlurAddAlpha = 80;
    }
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER, RWRSTATE(NULL));
    // NOTE: CRect(left, bottom, right, top) stores (left, top, right, bottom) in memory. The exe's raw stores (exe 0x514860) are (-5, -5, W+5, rect.top) and
    //       (-5, rect.bottom, W+5, H+5) in memory order, so the literals are written {p0, p3, p2, p1} (SYSTEMIC_TODO "CRect literals")
    CSprite2d::DrawRect({ -5.f, rect.top,    SCREEN_WIDTH + 5.f, -5.f                }, { 0, 0, 0, 255 });
    CSprite2d::DrawRect({ -5.f, SCREEN_HEIGHT + 5.f, SCREEN_WIDTH + 5.f, rect.bottom }, { 0, 0, 0, 255 });
}

// 0x4748A0
bool CCamera::VectorMoveRunning() const {
    return CTimer::m_snTimeInMilliseconds <= m_fMoveLinearEndTime;
}

// 0x474891
bool CCamera::VectorTrackRunning() const {
    return CTimer::m_snTimeInMilliseconds <= m_fTrackLinearEndTime;
}

// 0x514950
void CCamera::FinishCutscene() {
#ifdef NOTSA_STATEHASH
    notsa::rr::FlyByNote("F", (double)m_fPositionAlongSpline, (int)m_bCutsceneFinished, (unsigned)CTimer::m_snTimeInMilliseconds); // SH7B log only
#endif
    SetPercentAlongCutScene(100.0f);
    m_fPositionAlongSpline = 1.0f;
    m_bCutsceneFinished = true;
}

// 0x514970
void CCamera::Find3rdPersonCamTargetVector(float range, CVector gunMuzzle, CVector& outSource, CVector& outTarget) {
    // 0x514970: the evaluation order of the original (x87): tan of half the FOV stays on the stack; the horizontal factor is spilled to a float; the vertical one multiplies
    // by the RECIPROCAL of the aspect ratio first; `outTarget` doubles as the direction until the end
    auto& cam = m_aCams[m_nActiveCam];
    const double tanHalfFOV = (double)x87::tan(DegreesToRadians(cam.m_fFOV * 0.5f));
    const float  horizontal = (float)(X87R((((x87d)m_f3rdPersonCHairMultX - (x87d)0.5f) * (x87d)2.0) * tanHalfFOV));
    const x87d vertical   = X87R((((x87d)0.5f - (x87d)m_f3rdPersonCHairMultY) * (x87d)2.0) * ((x87d)1.0 / (x87d)CDraw::ms_fAspectRatio) * tanHalfFOV);

    outSource = cam.m_vecSource;
    outTarget = cam.m_vecFront;

    if (cam.m_nMode == eCamMode::MODE_TWOPLAYER_IN_CAR_AND_SHOOTING) {
        cam.Get_TwoPlayer_AimVector(outTarget);
    } else {
        CVector& dir = outTarget;
        // dir += up * vertical (the z product is stored as a float before the addition)
        const float vz = (float)(vertical * (x87d)cam.m_vecUp.z);
        dir.x = (float)(vertical * (x87d)cam.m_vecUp.x + (x87d)dir.x);
        dir.y = (float)(vertical * (x87d)cam.m_vecUp.y + (x87d)dir.y);
        dir.z = vz + dir.z;

        // dir += right * horizontal
        const CVector right = CrossProduct(cam.m_vecFront, cam.m_vecUp);
        const float   hz    = horizontal * right.z;
        dir.x = horizontal * right.x + dir.x;
        dir.y = horizontal * right.y + dir.y;
        dir.z = hz + dir.z;

        dir.Normalise();
    }

    // Project the gun muzzle onto the aim line through the camera source: dot summed x, z, y
    const x87d dx  = (x87d)gunMuzzle.x - (x87d)outSource.x;
    const x87d dy  = (x87d)gunMuzzle.y - (x87d)outSource.y;
    const x87d dz  = (x87d)gunMuzzle.z - (x87d)outSource.z;
    const x87d dot = (dx * (x87d)outTarget.x + dz * (x87d)outTarget.z) + dy * (x87d)outTarget.y;
    const float  py  = (float)(dot * (x87d)outTarget.y);
    const float  pz  = (float)(dot * (x87d)outTarget.z);
    outSource.x = (float)(dot * (x87d)outTarget.x + (x87d)outSource.x);
    outSource.y = py + outSource.y;
    outSource.z = pz + outSource.z;

    // target = source + dir * range (the y / z products are stored as floats)
    const float ty = (float)((x87d)range * (x87d)outTarget.y);
    const float tz = (float)((x87d)range * (x87d)outTarget.z);
    const x87d tx = (x87d)range * (x87d)outTarget.x;
    outTarget.x = (float)((x87d)outSource.x + tx);
    outTarget.y = outSource.y + ty;
    outTarget.z = outSource.z + tz;
}

// 0x514B80
float CCamera::CalculateGroundHeight(eGroundHeightType type) {
    NOTSA_GLOBAL_LOCAL(lastCalcCamPos, 0xB70034, (CVector), {});
    NOTSA_GLOBAL_LOCAL(exactGroundHeight, 0xB70030, (float), {});
    NOTSA_GLOBAL_LOCAL(bbTopZ, 0xB7002C, (float), {});
    NOTSA_GLOBAL_LOCAL(bbBottomZ, 0xB70028, (float), {});

    const auto& camPos = GetPosition();

    // Possibly update the positions (If the camera has moved enough)
    const auto CheckDelta = [](float d) { return std::abs(d) > 20.f; };
    if (CheckDelta(lastCalcCamPos.x - camPos.x) || CheckDelta(lastCalcCamPos.y - camPos.y) || CheckDelta(lastCalcCamPos.z - camPos.z)) { // Check if there's enough of a delta
        CColPoint cp;
        CEntity* hitEntity;
        if (CWorld::ProcessVerticalLine({ camPos.x, camPos.y, 1000.f }, -1000.f, cp, hitEntity, true, false, false, false, true)) {
            const auto& hitEntPos = hitEntity->GetPosition();
            const auto& hitBB = hitEntity->GetColModel()->GetBoundingBox();

            exactGroundHeight = cp.m_vecPoint.z;

            bbTopZ = hitEntPos.z + hitBB.m_vecMax.z;

            const auto bbsz = hitBB.GetSize();
            // 0x514CC5-0x514CF1: `if (bottom < 0) bottom = 0` (a NaN stays NaN, unlike std::max)
            bbBottomZ = (bbsz.x > 120.f || bbsz.y > 120.f)
                ? exactGroundHeight
                : hitEntPos.z + hitBB.m_vecMin.z;
            if (bbBottomZ < 0.f) {
                bbBottomZ = 0.f;
            }
        }
        lastCalcCamPos = camPos;
    }

    switch (type) {
    case eGroundHeightType::ENTITY_BB_TOP:       return bbTopZ;
    case eGroundHeightType::EXACT_GROUND_HEIGHT: return exactGroundHeight;
    case eGroundHeightType::ENTITY_BB_BOTTOM:    return bbBottomZ;
    default:                                     NOTSA_UNREACHABLE(); return bbBottomZ; // 0x514D4A: every other type falls to the last load
    }
}

// 0x514D60
void CCamera::CalculateFrustumPlanes(bool bForMirror) {
    const float halfFov = CDraw::GetFOV() * 0.008726389f; // degrees to radians, halved
    const float c = x87::cos(halfFov);
    const float s = x87::sin(halfFov);

    m_avecFrustumNormals[0] = CVector{ c, -s, 0.f };
    m_avecFrustumNormals[1] = CVector{ -c, -s, 0.f };

    const float aspect = (float)RsGlobal.maximumHeight / (float)RsGlobal.maximumWidth;
    const float ac = aspect * c;
    const float as = aspect * s;
    m_avecFrustumNormals[2] = CVector{ 0.f, -as, -ac };
    m_avecFrustumNormals[3] = CVector{ 0.f, -as, ac };

    const auto Dot = [](const CVector& n, const CVector& p) { // NOTE: order of additions matters for float results
        return (n.y * p.y + n.z * p.z) + n.x * p.x;
    };

    if (!bForMirror) {
        TransformVectors(m_avecFrustumWorldNormals.data(), 4, m_mCameraMatrix, m_avecFrustumNormals.data());
        for (auto i = 0; i < 4; i++) {
            m_fFrustumPlaneOffsets[i] = Dot(m_avecFrustumWorldNormals[i], GetPosition());
        }
    } else {
        TransformVectors(m_avecFrustumWorldNormals_Mirror.data(), 4, m_mCameraMatrix, m_avecFrustumNormals.data());
        for (auto i = 0; i < 4; i++) {
            m_fFrustumPlaneOffsets_Mirror[i] = Dot(m_avecFrustumWorldNormals_Mirror[i], GetPosition());
        }
    }
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog189Frustum(this, bForMirror); // BOOTLOG189 (log only)
#endif
}

// 0x5150E0
void CCamera::CalculateDerivedValues(bool bForMirror, bool bOriented) {
    m_mMatInverse = Invert(m_mCameraMatrix);
    CalculateFrustumPlanes(bForMirror);

    auto& fwd = m_mCameraMatrix.GetForward();
    if (fwd.x == 0.f && fwd.y == 0.f) {
        fwd.x = 0.0001f;
    } else if (bOriented) {
        m_fOrientation = x87::atan2(fwd.x, fwd.y);
    }

    m_fCamFrontXNorm = fwd.x;
    m_fCamFrontYNorm = fwd.y;
    const float len = std::sqrt(fwd.x * fwd.x + fwd.y * fwd.y);
    if (len == 0.f) {
        m_fCamFrontXNorm = 1.f;
    } else {
        const float inv = 1.f / len;
        m_fCamFrontXNorm = inv * fwd.x;
        m_fCamFrontYNorm = inv * fwd.y;
    }
}

// 0x516B20
void CCamera::ImproveNearClip(CVehicle* vehicle, CPed* ped, CVector* source, CVector* targPosn) {
    const auto& cam = GetActiveCam();

    // NOTE: The original keeps the differences in x87 extended precision (no rounding to float), the sum is accumulated in `z, y, x` order
    const auto DistToTarget = [&] {
        const x87d dx = (x87d)source->x - targPosn->x;
        const x87d dy = (x87d)source->y - targPosn->y;
        const x87d dz = (x87d)source->z - targPosn->z;
        return std::sqrt(dz * dz + dy * dy + dx * dx);
    };

    // Far away from the target => push the near clip out (scaled by the current collision distance)
    if (DistToTarget() > 10.0) {
        const float nearClip = 1.f * gCurDistForCam;
        if (Scene.m_pRwCamera->nearPlane < nearClip) {
            RwCameraSetNearClipPlane(Scene.m_pRwCamera, nearClip);
        }
    }

    if (!vehicle) {
        if (ped) {
            if (!ped->bIsStanding) {
                const bool bUsingParachute = ped->GetIntelligence()->GetUsingParachute();
                if (const auto* const swim = ped->GetIntelligence()->GetTaskSwim()) {
                    const bool bUnderwaterSprinting = swim->m_nSwimState == SWIM_UNDERWATER_SPRINTING;

                    float waterLevel = 0.f;
                    const bool bHasWater = CWaterLevel::GetWaterLevel(source->x, source->y, source->z, waterLevel, false, nullptr);
                    if (bHasWater && std::abs((x87d)waterLevel - source->z) < (double)0.3f) { // On the water surface
                        RwCameraSetNearClipPlane(Scene.m_pRwCamera, 0.1f);
                    } else if (bUnderwaterSprinting && m_nPedZoom == 1) {
                        RwCameraSetNearClipPlane(Scene.m_pRwCamera, 0.1f);
                    }
                } else if (bUsingParachute || ped->GetIntelligence()->GetTaskJetPack()) {
                    if (GetRoughDistanceToGround() > 10.f) {
                        // 0x404330 `min(a, b)` is `a < b ? a : b` (returns b when a is NaN, unlike std::min)
                        const float a = (*source - *targPosn).Magnitude() * 0.3f;
                        const float b = 2.f * gCurDistForCam;
                        const float nearClip = a < b ? a : b;
                        if (nearClip > Scene.m_pRwCamera->nearPlane) {
                            RwCameraSetNearClipPlane(Scene.m_pRwCamera, nearClip);
                        }
                    }
                }
            } else {
                // Standing ped => near clip based on the closest hit-col sphere along the camera's front vector
                const float maxDist = (float)(X87R(x87::sin(((x87d)90.0 - (x87d)cam.m_fFOV * (x87d)0.5) * (x87d)0.017453292f) * (double)gCamColLastRadius));

                auto* const pedMI = CModelInfo::GetPedModelInfo(ped->m_nModelIndex);
                pedMI->AnimatePedColModelSkinnedWorld(ped->GetRpClump());
                const auto* const spheres = pedMI->m_pHitColModel->GetData()->m_pSpheres;

                const auto& front = cam.m_vecFront;
                const auto& camPos = cam.m_vecSource;

                // NOTE: x87 extended precision is kept along the chain in the original, only the final value is stored as float
                const float camPosAlongFront = (float)((x87d)front.z * camPos.z + (x87d)front.y * camPos.y + (x87d)camPos.x * front.x);

                float minDist = 999999.f; // 0x497423F0
                for (int32 i = 0; i < CPedModelInfo::NUM_PED_COL_NODE_INFOS; i++) {
                    const auto& sphere = spheres[i];
                    const auto& c      = sphere.m_vecCenter;
                    x87d dist = ((x87d)c.x * front.x + (x87d)c.z * front.z + (x87d)c.y * front.y) - camPosAlongFront - sphere.m_fRadius;
                    if (sphere.m_Surface.m_nPiece == PED_PIECE_HEAD) {
                        dist -= (x87d)1.0 * sphere.m_fRadius; // 0x8CCCD8
                    }
                    if (dist < minDist) {
                        minDist = (float)dist;
                    }
                }

                if (minDist > maxDist) {
                    minDist = maxDist;
                } else if (minDist < 0.02f) {
                    minDist = 0.02f;
                }
                if (minDist > 0.3f) {
                    minDist = 0.3f;
                }

                RwCameraSetNearClipPlane(Scene.m_pRwCamera, (float)((x87d)NOTSA_FTOL(int32, (x87d)minDist * (x87d)100.0) * (x87d)0.01f));
            }
        }
    } else {
        const auto vehType = vehicle->m_nVehicleSubType; // 0x516BAB: [vehicle + 0x594] (m_nVehicleSubType), not m_nVehicleType (+0x590)
        if (vehType == VEHICLE_TYPE_PLANE || vehType == VEHICLE_TYPE_HELI) {
            if (gCurDistForCam > 0.3f) {
                if (cam.m_vecSource.z - CalculateGroundHeight(eGroundHeightType::ENTITY_BB_BOTTOM) > 10.f) {
                    float nearClip = 5.f * gCurDistForCam;

                    const x87d distScaled = DistToTarget() * (x87d)0.1f;
                    if (distScaled < nearClip) {
                        nearClip = (float)distScaled;
                    }

                    if (nearClip > Scene.m_pRwCamera->nearPlane) {
                        RwCameraSetNearClipPlane(Scene.m_pRwCamera, nearClip);
                    }
                }
            } else if (vehType == VEHICLE_TYPE_HELI) {
                RwCameraSetNearClipPlane(Scene.m_pRwCamera, 0.1f);
            }
        }
    }

    float nearest = 999999.f; // 0x497423F0 - unused by the function
    CCollision::CheckPeds(*source, cam.m_vecFront, nearest);
}

static NOTSA_GLOBAL(preMirrorMat, 0xB6FE40, (CMatrix), {});

// 0x51A560
void CCamera::SetCameraUpForMirror() {
    preMirrorMat = m_mCameraMatrix;
    m_mCameraMatrix = m_mMatMirror;
    CopyCameraMatrixToRWCam(true);
    CalculateDerivedValues(true, false);
}

// 0x51A5A0
void CCamera::RestoreCameraAfterMirror() {
    SetMatrix(preMirrorMat);
    CopyCameraMatrixToRWCam(true);
    CalculateDerivedValues(false, false);
}

// 0x51A5D0
bool CCamera::ConeCastCollisionResolve(const CVector& pos, const CVector& lookAt, CVector& outDest, float radius, float minDist, float& outDist) {
    if (pos == lookAt) {
        return false;
    }

    if (CCollision::CameraConeCastVsWorldCollision(CSphere{ lookAt, radius }, CSphere{ pos, radius }, outDist, minDist)) {
        outDest = lerp(lookAt, pos, outDist);
        return true;
    } else {
        outDest = pos;
        outDist = 1.f;
        return false;
    }
}

// Minimum height above the water level for the fixed cameras of `TryToStartNewCamMode`
static NOTSA_GLOBAL(gFixedCamMinHeightAboveWater, 0x8CC8C0, (float), { 1.0f }); // NOTSA name: 1.0
static NOTSA_GLOBAL(gFixedCamMinHeightAboveWaterBoat, 0x8CC8C4, (float), { -2.0f }); // NOTSA name: -2.0

namespace {
// 0x50B830 (unnamed in the original) - Is the active cam's source at or below the water level?
bool IsActiveCamUnderWater() {
    const CVector& src = TheCamera.m_aCams[TheCamera.m_nActiveCam].m_vecSource;
    float level;
    // 0x50B865: `fcomp` + `test ah, 5` + `jp` - true unless `level < src.z`, so a NaN counts as under water
    return CWaterLevel::GetWaterLevel(src.x, src.y, src.z, level, true, nullptr) && !(level < src.z);
}

// 0x59C790 - `CMatrix::TransformVector`, but with the add order of the original
CVector TransformVectorOriginal(const CMatrix& m, const CVector& v) {
    const auto &r = m.GetRight(), &f = m.GetForward(), &u = m.GetUp();
    return CVector{
        (u.x * v.z + f.x * v.y) + r.x * v.x,
        (u.y * v.z + r.y * v.x) + f.y * v.y,
        (u.z * v.z + r.z * v.x) + f.z * v.y
    };
}

// The player's coords moved along (normalised) `dir` by `fwd` and sideways by `sideX`/`sideY` (the fixed cam candidates of `TryToStartNewCamMode`)
CVector OffsetFromPlayer(const CVector& pos, const CVector& dir, float fwd, float sideX, float sideY) {
    return CVector{
        (pos.x + dir.x * fwd) + dir.y * sideX,
        (dir.y * fwd + pos.y) + dir.x * sideY,
        pos.z + dir.z * fwd
    };
}

// Move the position onto the ground below it (or onto the roof above it)
void SnapToGroundOrRoof(CVector& pos, float heightOffset) {
    bool       found    = false;
    const auto groundZ  = CWorld::FindGroundZFor3DCoord(CVector{ pos.x, pos.y, pos.z + 5.f }, &found);
    if (found) {
        pos.z = groundZ + heightOffset;
    } else {
        const auto roofZ = CWorld::FindRoofZFor3DCoord(pos.x, pos.y, pos.z - 5.f, &found);
        if (found) {
            pos.z = roofZ + heightOffset;
        }
    }
}

// Rotate (the XY of) the velocity by `angleOffset` around the heading (the original keeps `cos` in extended precision)
void RotateHeading(CVector& vel, float angleOffset) {
    const x87d angle = X87R(CGeneral::GetATanOfXYExt(vel.x, vel.y) + static_cast<double>(angleOffset)); // 0x51F5DD / 0x51F82C / 0x51FB14 / 0x51FD8F: `fadd [const]` on the unrounded atan result
    const double cosA  = x87::cos(angle);
    const float  sinA  = static_cast<float>(x87::sin(angle));
    vel.x = static_cast<float>(X87R(cosA + static_cast<double>(vel.x)));
    vel.y = sinA + vel.y;
}

// Don't let the position go below the water surface (if there is any)
void ClampAboveWater(CVector& pos) {
    float level;
    if (!CWaterLevel::GetWaterLevelNoWaves(pos, &level)) {
        return;
    }

    float margin = gFixedCamMinHeightAboveWater;
    if (const auto* const veh = FindPlayerVehicle(); veh && veh->m_nVehicleType == VEHICLE_TYPE_BOAT) {
        margin = gFixedCamMinHeightAboveWaterBoat;
    }
    if (pos.z < margin + level) {
        pos.z = margin + level;
    }
}

// Is the player's vehicle a boat that is not (target-wise) the Skimmer?
bool IsPlayerBoatWithoutSkimmerTarget(const CCamera& cam) {
    const auto* const veh = FindPlayerVehicle();
    return veh && veh->m_nVehicleType == VEHICLE_TYPE_BOAT && cam.m_pTargetEntity->m_nModelIndex != MODEL_SKIMMER;
}

bool IsLineOfSightClearFromPlayer(const CVector& target) {
    return CWorld::GetIsLineOfSightClear(FindPlayerCoors(), target, true, false, false, false, false, false, false);
}
}

// 0x51E560
bool CCamera::TryToStartNewCamMode(int32 camSequence) {
    // Common finish of the fixed cam cases: the cam is made fixed at `pos`, true if the cam is not under water afterwards
    const auto StartFixedCam = [this](const CVector& pos) {
        SetCamPositionForFixedMode(pos, CVector{ 0.f, 0.f, 0.f });
        TakeControl(FindPlayerEntity(), MODE_FIXED, eSwitchType::JUMPCUT, 2);
        return !IsActiveCamUnderWater();
    };

    switch (camSequence) {
    case 0: {
        auto* const veh = FindPlayerVehicle();
        if (!veh) {
            return false;
        }
        if (veh->m_nVehicleType == VEHICLE_TYPE_BOAT && m_pTargetEntity->m_nModelIndex != MODEL_SKIMMER) {
            return false;
        }
        if (veh->m_nModelIndex == MODEL_RHINO) {
            return false;
        }

        CVector target = TransformVectorOriginal(veh->GetMatrix(), CVector{ -1.4f, -2.3f, 0.3f });
        target += veh->GetPosition();
        if (!CWorld::GetIsLineOfSightClear(veh->GetPosition(), target, true, false, false, false, false, false, false)) {
            return false;
        }

        TakeControl(veh, MODE_WHEELCAM, eSwitchType::JUMPCUT, 2);
        return true;
    }
    case 1: {
        CVector pos = FindPlayerCoors();
        CVector vel = FindPlayerSpeed();
        vel.z       = 0.f;
        vel.Normalise();
        pos = OffsetFromPlayer(pos, vel, 20.f, 3.f, -3.f);

        if (IsPlayerBoatWithoutSkimmerTarget(*this)) {
            return false;
        }

        SnapToGroundOrRoof(pos, 1.5f);

        if (!IsLineOfSightClearFromPlayer(pos)) {
            return false;
        }

        const CVector toPlayer = FindPlayerCoors() - pos;
        const CVector toPlayer2D{ toPlayer.x, toPlayer.y, 0.f };
        if (toPlayer2D.Magnitude() > 40.f) {
            const CVector& speed = FindPlayerSpeed();
            if (((toPlayer2D.y * speed.y) + (toPlayer2D.x * speed.x)) + (speed.z * 0.f) > 0.f) {
                return false;
            }
        }
        if (toPlayer2D.Magnitude() < 4.5f) {
            return false;
        }

        return StartFixedCam(pos);
    }
    case 2: {
        if (IsPlayerBoatWithoutSkimmerTarget(*this)) {
            return false;
        }

        CVector pos = FindPlayerCoors();
        CVector vel = FindPlayerSpeed();
        vel.z       = 0.f;
        vel.Normalise();
        pos = OffsetFromPlayer(pos, vel, 16.f, 2.5f, -2.5f);

        SnapToGroundOrRoof(pos, 0.5f);

        if (!IsLineOfSightClearFromPlayer(pos)) {
            return false;
        }

        const CVector toPlayer = FindPlayerCoors() - pos;
        const CVector toPlayer2D{ toPlayer.x, toPlayer.y, 0.f };
        if (toPlayer2D.Magnitude() > 29.f) {
            const CVector& speed = FindPlayerSpeed();
            if (((toPlayer2D.y * speed.y) + (speed.z * 0.f)) + (toPlayer2D.x * speed.x) > 0.f) {
                return false;
            }
        }
        if (toPlayer2D.Magnitude() < 2.f) {
            return false;
        }

        SetCamPositionForFixedMode(pos, CVector{ 0.f, 0.f, 0.f });
        TakeControl(FindPlayerEntity(), MODE_FIXED, eSwitchType::JUMPCUT, 2);
        RwCameraSetNearClipPlane(Scene.m_pRwCamera, 0.15f);
        return !IsActiveCamUnderWater();
    }
    case 3: {
        CVector pos = FindPlayerCoors();
        CVector vel = FindPlayerSpeed();
        vel.z       = 0.f;
        vel.Normalise();
        pos   = OffsetFromPlayer(pos, vel, 30.f, 8.f, -8.f);
        pos.z = pos.z + 16.f;

        if (!IsLineOfSightClearFromPlayer(pos)) {
            return false;
        }

        SetCamPositionForFixedMode(pos, CVector{ 0.f, 0.f, 0.f });
        TakeControl(FindPlayerEntity(), MODE_FIXED, eSwitchType::JUMPCUT, 2);
        if (IsActiveCamUnderWater()) {
            return false;
        }
        RwCameraSetNearClipPlane(Scene.m_pRwCamera, 0.15f);
        return true;
    }
    case 5: {
        CVector pos = FindPlayerCoors();
        CVector vel = FindPlayerSpeed();
        vel.z       = 0.f;
        vel.Normalise();
        pos = OffsetFromPlayer(pos, vel, 30.f, -6.f, 6.f);

        SnapToGroundOrRoof(pos, 3.5f);

        if (!IsLineOfSightClearFromPlayer(pos)) {
            return false;
        }

        return StartFixedCam(pos);
    }
    case 6:
        TakeControl(FindPlayerEntity(), MODE_1STPERSON, eSwitchType::JUMPCUT, 2);
        return true;
    case 7: {
        if (FindPlayerPed()->GetWantedLevel() <= eWantedLevel::WANTED_CLEAN || !FindPlayerVehicle()) {
            return false;
        }
        if (IsPlayerBoatWithoutSkimmerTarget(*this)) {
            return false;
        }

        auto* const pool = GetVehiclePool();
        for (auto i = pool->GetSize(); i > 0;) {
            i--;

            auto* const veh = pool->GetAt(i);
            if (!veh || veh->m_nVehicleType != VEHICLE_TYPE_AUTOMOBILE || veh == FindPlayerVehicle()) {
                continue;
            }
            if (!veh->vehicleFlags.bIsLawEnforcer || veh->GetStatus() != STATUS_PHYSICS) {
                continue;
            }

            const float dx = veh->GetPosition().x - FindPlayerCoors().x;
            const float dy = veh->GetPosition().y - FindPlayerCoors().y;
            if (!((FindPlayerCoors() - veh->GetPosition()).Magnitude() < 30.f)) {
                continue;
            }

            const auto& playerFwd = FindPlayerVehicle()->GetForward();
            if (!((dy * playerFwd.y + dx * playerFwd.x) < 0.f)) {
                continue;
            }

            const auto& vehFwd = veh->GetForward();
            if (!((playerFwd.y * vehFwd.y + playerFwd.x * vehFwd.x) > 0.8f)) {
                continue;
            }

            TakeControl(veh, MODE_CAM_ON_A_STRING, eSwitchType::JUMPCUT, 2);
            if (!IsActiveCamUnderWater()) {
                return true;
            }
        }
        return false;
    }
    case 8: {
        if (FindPlayerPed()->GetWantedLevel() <= eWantedLevel::WANTED_CLEAN || !FindPlayerVehicle()) {
            return false;
        }
        if (IsPlayerBoatWithoutSkimmerTarget(*this)) {
            return false;
        }

        auto* const pool = GetVehiclePool();
        for (auto i = pool->GetSize(); i > 0;) {
            i--;

            auto* const veh = pool->GetAt(i);
            if (!veh || veh->m_nVehicleType != VEHICLE_TYPE_AUTOMOBILE || veh == FindPlayerVehicle()) {
                continue;
            }
            if (!veh->vehicleFlags.bIsLawEnforcer) {
                continue;
            }

            const float dx = veh->GetPosition().x - FindPlayerCoors().x;
            const float dy = veh->GetPosition().y - FindPlayerCoors().y;
            if (!((FindPlayerCoors() - veh->GetPosition()).Magnitude() < 30.f)) {
                continue;
            }

            const auto& playerFwd = FindPlayerVehicle()->GetForward();
            if (!((dy * playerFwd.y + dx * playerFwd.x) < 0.f)) {
                continue;
            }

            const auto& vehFwd = veh->GetForward();
            if (!((playerFwd.y * vehFwd.y + playerFwd.x * vehFwd.x) > 0.8f)) {
                continue;
            }

            CVector target = TransformVectorOriginal(veh->GetMatrix(), CVector{ -1.4f, -2.3f, 0.3f });
            target += veh->GetPosition();
            if (!CWorld::GetIsLineOfSightClear(veh->GetPosition(), target, true, false, false, false, false, false, false)) {
                return false;
            }

            TakeControl(veh, MODE_WHEELCAM, eSwitchType::JUMPCUT, 2);
            if (!IsActiveCamUnderWater()) {
                return true;
            }
        }
        return false;
    }
    case 15: {
        if (!FindPlayerVehicle()) {
            return false;
        }

        CVector pos = FindPlayerCoors();
        CVector vel = FindPlayerSpeed();
        vel.z       = 0.f;
        vel.Normalise();
        pos.x = vel.x * 34.f + pos.x;
        pos.y = pos.y + vel.y * 34.f;
        pos.z = FindPlayerCoors().z + 0.5f; // NOTE: The original first adds `vel.z * 34.f`, but then overwrites it
        if (FindPlayerVehicle()->m_nVehicleType == VEHICLE_TYPE_BOAT) {
            pos.z += 1.f;
        }

        if (!IsLineOfSightClearFromPlayer(pos)) {
            return false;
        }

        const CVector toPlayer = FindPlayerCoors() - pos;
        if (toPlayer.Magnitude() > 44.f) {
            const CVector& speed = FindPlayerSpeed();
            if (((toPlayer.y * speed.y) + (speed.z * 0.f)) + (toPlayer.x * speed.x) > 0.f) {
                return false;
            }
        }
        if (toPlayer.Magnitude() < 3.f) {
            return false;
        }

        return StartFixedCam(pos);
    }
    case 16: {
        if (!FindPlayerVehicle()) {
            return false;
        }

        CVector pos = FindPlayerCoors();
        CVector vel = FindPlayerSpeed();
        vel.z       = 0.f;
        vel.Normalise();
        RotateHeading(vel, 1.04719758f); // PI / 3
        vel.Normalise();
        pos.x = vel.x * 30.f + pos.x;
        pos.y = pos.y + vel.y * 30.f;
        pos.z = FindPlayerCoors().z - 5.5f; // NOTE: The original first adds `vel.z * 30.f`, but then overwrites it

        bool       found = false;
        const auto roofZ = CWorld::FindRoofZFor3DCoord(pos.x, pos.y, pos.z, &found);
        if (found) {
            pos.z = roofZ + 0.5f;
        } else {
            ClampAboveWater(pos);
        }

        if (!IsLineOfSightClearFromPlayer(pos)) {
            return false;
        }

        const CVector toPlayer = FindPlayerCoors() - pos;
        if (toPlayer.Magnitude() > 50.f) {
            return false;
        }
        if (toPlayer.Magnitude() < 3.f) {
            return false;
        }

        return StartFixedCam(pos);
    }
    case 17: {
        if (!FindPlayerVehicle()) {
            return false;
        }

        CVector pos = FindPlayerCoors();
        CVector vel = FindPlayerSpeed();
        vel.z       = 0.f;
        vel.Normalise();
        RotateHeading(vel, 3.31612563f); // 190 degrees
        vel.Normalise();
        pos.x = vel.x * 25.f + pos.x;
        pos.y = pos.y + vel.y * 25.f;
        pos.z = FindPlayerCoors().z - 1.f; // NOTE: The original first adds `vel.z * 25.f`, but then overwrites it

        bool       found = false;
        const auto roofZ = CWorld::FindRoofZFor3DCoord(pos.x, pos.y, pos.z, &found);
        if (found) {
            pos.z = roofZ + 0.5f;
        } else {
            ClampAboveWater(pos);
        }

        if (!IsLineOfSightClearFromPlayer(pos)) {
            return false;
        }

        const CVector toPlayer = FindPlayerCoors() - pos;
        if (toPlayer.Magnitude() > 50.f) {
            const CVector& speed = FindPlayerSpeed();
            if (((toPlayer.y * speed.y) + (speed.z * 0.f)) + (toPlayer.x * speed.x) > 0.f) {
                return false;
            }
        }
        if (toPlayer.Magnitude() < 2.f) {
            return false;
        }

        return StartFixedCam(pos);
    }
    case 18:
    case 19: {
        const bool bIs18 = camSequence == 18;

        CVector pos = FindPlayerCoors();
        if (const auto* const veh = FindPlayerVehicle(); veh && veh->m_nVehicleType == VEHICLE_TYPE_BOAT) {
            pos.z += bIs18 ? 23.f : 4.f;
        } else {
            pos.z -= bIs18 ? 23.f : 1.f;
        }

        CVector vel = FindPlayerSpeed();
        RotateHeading(vel, bIs18 ? 2.53072739f /* 145 degrees */ : 0.488692194f /* 28 degrees */);
        vel.z = 0.f;
        vel.Normalise();

        const float dist = bIs18 ? 15.f : 12.5f;
        pos.x = pos.x + vel.x * dist;
        pos.y = pos.y + vel.y * dist;
        pos.z = vel.z * dist + pos.z;

        // BUG: Compares the ground Z to 1.0 and only then moves the camera to the ground. The `found` result is ignored
        bool       found   = false;
        const auto groundZ = CWorld::FindGroundZFor3DCoord(pos, &found);
        if (groundZ == 1.f) {
            if (pos.z < groundZ) {
                pos.z = groundZ + 0.5f;
            }
        } else {
            ClampAboveWater(pos);
        }

        if (!IsLineOfSightClearFromPlayer(pos)) {
            return false;
        }

        const CVector toPlayer = FindPlayerCoors() - pos;
        if (toPlayer.Magnitude() > (bIs18 ? 57.f : 36.f)) {
            return false;
        }
        if (toPlayer.Magnitude() < (bIs18 ? 1.f : 2.f)) {
            return false;
        }

        return StartFixedCam(pos);
    }
    case 20:
        if (!m_aCams[m_nActiveCam].Process_DW_HeliChaseCam(true)) {
            return false;
        }
        TakeControl(FindPlayerEntity(), MODE_DW_HELI_CHASE, eSwitchType::JUMPCUT, 2);
        return !IsActiveCamUnderWater();
    case 21:
        if (!m_aCams[m_nActiveCam].Process_DW_CamManCam(true)) {
            return false;
        }
        TakeControl(FindPlayerEntity(), MODE_DW_CAM_MAN, eSwitchType::JUMPCUT, 2);
        return !IsActiveCamUnderWater();
    case 22:
        if (!m_aCams[m_nActiveCam].Process_DW_BirdyCam(true)) {
            return false;
        }
        TakeControl(FindPlayerEntity(), MODE_DW_BIRDY, eSwitchType::JUMPCUT, 2);
        return !IsActiveCamUnderWater();
    case 23:
        if (!m_aCams[m_nActiveCam].Process_DW_PlaneSpotterCam(true)) {
            return false;
        }
        TakeControl(FindPlayerEntity(), MODE_DW_PLANE_SPOTTER, eSwitchType::JUMPCUT, 2);
        return !IsActiveCamUnderWater();
    case 24:
    case 25:
        TheCamera.m_bUseNearClipScript = false;
        return false;
    case 26:
        if (!m_aCams[m_nActiveCam].Process_DW_PlaneCam1(true)) {
            return false;
        }
        TakeControl(FindPlayerEntity(), MODE_DW_PLANECAM1, eSwitchType::JUMPCUT, 2);
        return !IsActiveCamUnderWater();
    case 27:
        if (!m_aCams[m_nActiveCam].Process_DW_PlaneCam2(true)) {
            return false;
        }
        TakeControl(FindPlayerEntity(), MODE_DW_PLANECAM2, eSwitchType::JUMPCUT, 2);
        return !IsActiveCamUnderWater();
    case 28:
        if (!m_aCams[m_nActiveCam].Process_DW_PlaneCam3(true)) {
            return false;
        }
        TakeControl(FindPlayerEntity(), MODE_DW_PLANECAM3, eSwitchType::JUMPCUT, 2);
        return !IsActiveCamUnderWater();
    case 29:
        TakeControl(FindPlayerEntity(), MODE_CAM_ON_A_STRING, eSwitchType::JUMPCUT, 2);
        return true;
    default: // 4, 9..14, out of range
        return false;
    }
}

// 0x520190
bool CCamera::CameraColDetAndReact(CVector* source, CVector* target) {
    CEntity* const ignored = CWorld::pIgnoreEntity;
    const CVector  diff    = *source - *target;
    CAM26("col.in", "srcx,srcy,srcz,tgtx,tgty,tgtz,curDist", source->x, source->y, source->z, target->x, target->y, target->z, gCurDistForCam);

    // 0x5201CB-0x5201E7 / 0x52044E-0x52045E: the exe inlines the length with the terms added in `z, y, x` order (CVector::Magnitude adds x, y, z)
    // (the length stays unrounded in st0: 0x5201E7 `fmul [v0]; fmul 0.2939` / 0x52045A `fdivr` are applied to it before the store)
    const auto LengthZYX = [](x87d x, x87d y, x87d z) -> x87d { return std::sqrt((z * z + y * y) + x * x); };

    // 0x5201C5-0x5201CF: `fsub; fst [z]; fmul [z]`: the z difference stays unrounded in st0 and is multiplied by its own float-rounded copy; x/y were stored as float first
    const x87d zdiffU = (x87d)source->z - target->z;
    float radius = (float)(std::sqrt((zdiffU * diff.z + (x87d)diff.y * diff.y) + (x87d)diff.x * diff.x) * gpCamColVars[0] * 0.2939f);

    if (gCurCamColVars > 9 && ignored) {
        x87d xlimit;
        if (ignored->GetIsTypeVehicle() && ignored->AsVehicle()->m_nVehicleSubType == VEHICLE_TYPE_AUTOMOBILE) {
            if (ignored->m_nModelIndex != gCamColLastModelIdx) {
                gCamColLowestSphereZ = 100.f;
                if (const auto* const cd = ignored->GetColModel()->m_pColData) {
                    for (auto i = 0u; i < cd->m_nNumSpheres; i++) {
                        const auto& sp = cd->m_pSpheres[i];
                        if (sp.m_vecCenter.z - sp.m_fRadius < gCamColLowestSphereZ) {
                            gCamColLowestSphereZ = sp.m_vecCenter.z - sp.m_fRadius;
                        }
                    }
                }
                gCamColLastModelIdx = ignored->m_nModelIndex;
            }

            if (!ignored->m_matrix) {
                ignored->AllocateMatrix();
                ignored->m_placement.UpdateMatrix(ignored->m_matrix);
            }
            const CMatrix& mat = *ignored->m_matrix;
            const CVector& pos = ignored->GetPosition();
            // x87: the whole expression stays unrounded (0x5202CF-0x520303), `limit` is only rounded when it is stored into `radius`
            xlimit = (((((x87d)target->z - pos.z) * mat.GetUp().z
                      + ((x87d)target->y - pos.y) * mat.GetUp().y)
                      + ((x87d)target->x - pos.x) * mat.GetUp().x) - gCamColLowestSphereZ); // NOTE: addition order as in the original
            if (xlimit < 0.2f) {
                xlimit = 0.2f;
            }
        } else {
            const auto& bb = CModelInfo::GetModelInfo(ignored->m_nModelIndex)->GetColModel()->GetBoundingBox();
            const float sz = bb.m_vecMax.z - bb.m_vecMin.z;
            const float hx = (bb.m_vecMax.x - bb.m_vecMin.x) * 0.5f;
            const float hy = (bb.m_vecMax.y - bb.m_vecMin.y) * 0.5f;
            float limit = sz * 0.5f;
            if (!(hx < hy)) { // 0x520392: an unordered compare takes this side as well
                if (hy < limit) {
                    limit = hy;
                }
            } else if (hx < limit) {
                limit = hx;
            }
            xlimit = limit;
        }

        if (gpCamColVars[1] < xlimit) {
            if (gpCamColVars[1] < radius) {
                radius = gpCamColVars[1];
            }
        } else if (xlimit < radius) {
            radius = (float)xlimit;
        }
    }

    if (gpCamColVars[1] < radius) {
        radius = gpCamColVars[1];
    }
    if (radius < 0.65f) {
        radius = 0.65f;
    }

    float minDist = gpCamColVars[2];
    if (gCurCamColVars < 10) {
        minDist = (float)((x87d)(gCurCamColVars < 4 ? 0.18f : 0.3f) / LengthZYX((x87d)source->x - target->x, (x87d)source->y - target->y, (x87d)source->z - target->z));
    }

    bool bIsBike = false;
    if (gCurCamColVars > 9 && ignored && ignored->GetIsTypeVehicle() && ignored->AsVehicle()->m_nVehicleType == VEHICLE_TYPE_BIKE) {
        bIsBike = true;
        minDist = 0.05f;
    }

    gCamColLastRadius = radius;

    CVector dest;
    float   dist = 1.f; // NOTSA: original leaves this uninitialized if `source == target`
    const bool bHit = ConeCastCollisionResolve(*source, *target, dest, radius, minDist, dist);
    if (bHit && dist <= gpCamColVars[3]) {
        RwCameraSetNearClipPlane(Scene.m_pRwCamera, gpCamColVars[4]);
    }

    CAM26("col.cast", "radius,minDist,dist,hit,curDist,lastSrcx,lastSrcy,lastSrcz", radius, minDist, dist, bHit ? 1.f : 0.f, gCurDistForCam, gCamColLastSource.x, gCamColLastSource.y, gCamColLastSource.z);
    if (!(dist < gCurDistForCam)) { // 0x520500-0x52050B: `dist >= gCurDistForCam`, an unordered compare takes this side as well
        if (!(gCamColLastSourceInit & 1)) { // MSVC static-init guard
            gCamColLastSourceInit |= 1;
            gCamColLastSource = CVector{ 0.f, 0.f, 0.f };
        }
        const x87d mdx = (x87d)source->x - gCamColLastSource.x, mdy = (x87d)source->y - gCamColLastSource.y, mdz = (x87d)source->z - gCamColLastSource.z;
        if ((x87d)0.01f * 0.01f < (mdz * mdz + mdy * mdy) + mdx * mdx) { // 0x52054A-0x52058C: sum in `z, y, x` order, the product of the 2 constants is exact (x87)
            // x87: (dist - cur) * (timestep * v5) stays unrounded up to the final store of `cur + step` (0x52058C-0x5205C6)
            x87d step = ((x87d)dist - gCurDistForCam) * ((x87d)CTimer::GetTimeStep() * gpCamColVars[5]);
            if (step > 0.05f) {
                step = 0.05f;
            }
            gCurDistForCam = (float)(step + gCurDistForCam);
        }
        gCamColLastSource = *source;
    } else {
        gCurDistForCam = dist;
    }
    if (gCurDistForCam > 1.f) {
        gCurDistForCam = 1.f;
    }

    // 0x5205E6-0x52062C: x/y: (diff * cur) is kept unrounded until the add; z: the product is stored as float first
    source->x = (float)((x87d)diff.x * gCurDistForCam + target->x);
    source->y = (float)((x87d)diff.y * gCurDistForCam + target->y);
    source->z = (float)((x87d)diff.z * gCurDistForCam) + target->z;

    CAM26("col.out", "srcx,srcy,srcz,curDist,diffx,diffy,diffz", source->x, source->y, source->z, gCurDistForCam, diff.x, diff.y, diff.z);
    if (bIsBike && gCurDistForCam < 0.5f) {
        RwCameraSetNearClipPlane(Scene.m_pRwCamera, 0.05f);
    }
    return bHit;
}

// CamControl: the mode the camera is going to switch to (decided over the course of `CamControl`)
static NOTSA_GLOBAL(gNewCamMode, 0xB70140, (eCamMode), {}); // NOTSA name
// CamControl: > 0 if a mode was requested (used if the target is a vehicle, then reset to -1)
static NOTSA_GLOBAL(gRequestedCamMode, 0x8CC824, (int32), { -1 }); // NOTSA name
// CamControl: special aim cam (`MODE_SPECIAL_FIXED_FOR_SYPHON`): set if the fixed cam position was already set up
static NOTSA_GLOBAL(gSpecialAimCamPosSet, 0xB7013D, (bool), {}); // NOTSA name
// CamControl: arrest cam
static NOTSA_GLOBAL(gWasPlayerArrested, 0xB7013C, (bool), {});   // NOTSA name
static NOTSA_GLOBAL(gLastPlayerPedState, 0xB70138, (int32), {});  // NOTSA name
static NOTSA_GLOBAL(gArrestCamMode, 0xB70134, (int32), {});    // NOTSA name (an eCamMode)
// CamControl: the (3 sets of 5) values for `m_fCarZoomBase` (see `SetZoomValueCamStringScript`)
static NOTSA_GLOBAL(gCarZoomBaseValues, 0x8CC3E0, (float[3][5]), { { -1.0f, -0.2f, -3.2f, 0.05f, -2.41f }, { 1.0f, 1.4f, 0.65f, 1.9f, 6.49f }, { 6.0f, 6.0f, 15.9f, 15.9f, 15.0f } }); // NOTSA name
// CamControl: zoom of the ped cam when in a cull zone that closes in the camera
static NOTSA_GLOBAL(gPedCloseInZoom, 0x8CCF14, (float), { 0.5f }); // NOTSA name: 0.5
// CamControl: tweakable values
static NOTSA_GLOBAL(gGarageCamDistVeh, 0x8CCF1C, (float), { -10.0f }); // NOTSA name: -10.0
static NOTSA_GLOBAL(gGarageCamHeightVeh, 0x8CCF18, (float), { 2.0f }); // NOTSA name: 2.0
static NOTSA_GLOBAL(gGarageCamDistPed, 0x8CCF10, (float), { -10.0f }); // NOTSA name: -10.0
static NOTSA_GLOBAL(gGarageCamHeightPed, 0x8CCF0C, (float), { 2.0f }); // NOTSA name: 2.0
static NOTSA_GLOBAL(gAimCamDistThreshold, 0x8CCF08, (float), { 3.0f }); // NOTSA name: 3.0 (when the target is a dead ped)
static NOTSA_GLOBAL(gAimCamDistThresholdStay, 0x8CCF04, (float), { 4.0f }); // NOTSA name: 4.0
static NOTSA_GLOBAL(gAimCamTargetMaxAngleDeg, 0x8CC46C, (float), { 30.0f }); // NOTSA name: 30.0

namespace {
// 0x5404A0 - Select (or D-Pad up) just pressed (`CPad` doesn't have this)
bool CycleCameraModeUpJustDown(const CPad& pad) {
    switch (pad.Mode) {
    case 0:
    case 2:
    case 3: return pad.IsSelectPressed();
    case 1: return pad.IsDPadUpPressed();
    default: return false;
    }
}

// Moves `value` towards `target` by (at most) `step`
void StepTowards(float& value, float target, float step) {
    if (target <= value) {
        const auto next = value - step;
        value = next < target ? target : next;
    } else {
        const auto next = step + value;
        value = next > target ? target : next;
    }
}

// 0x72D6D0
CVector GetCenterOfZone(const CZoneDef& zone) {
    return CVector{
        static_cast<float>(zone.m_vec2X + zone.m_vec1X) * 0.5f + static_cast<float>(zone.m_cornerX),
        static_cast<float>(zone.m_vec2Y + zone.m_vec1Y) * 0.5f + static_cast<float>(zone.m_cornerY),
        static_cast<float>(zone.m_minZ + zone.m_maxZ) * 0.5f
    };
}

// The bigger of the sums of the extents (along the 2 vectors) of a stairs zone
int32 GetStairsZoneExtent(const CZoneDef& zone) {
    const int32 sumX = std::abs(int32{ zone.m_vec1X }) + std::abs(int32{ zone.m_vec2X });
    const int32 sumY = std::abs(int32{ zone.m_vec1Y }) + std::abs(int32{ zone.m_vec2Y });
    return sumY < sumX ? sumX : sumY;
}

// CGarage::FindDoorsWithGarage (0x449FF0)
void FindGarageDoors(CGarage* garage, CObject*& door1, CObject*& door2) {
    garage->FindDoorsWithGarage(&door1, &door2);
}

CVector GetCenterOfGarage(const CGarage& garage) {
    return CVector{
        (garage.m_fRightCoord + garage.m_fLeftCoord) * 0.5f,
        (garage.m_fBackCoord + garage.m_fFrontCoord) * 0.5f,
        0.f
    };
}

bool IsLineOfSightClearForGarageCam(const CVector& origin, const CVector& target) {
    return CWorld::GetIsLineOfSightClear(origin, target, true, false, false, false, false, false, true);
}

// Places the fixed camera `dist` away from the doors of a garage (or from `target` if there are none)
void PlaceFixedCamNearGarageDoors(CCamera& cam, const CVector& refPos, CObject* door1, CObject* door2, float dist, float heightOffset) {
    CVector p1{}, p2{}, right{};
    if (door1) {
        auto* const dummy = door1->m_pDummyObject;
        p1    = dummy->GetPosition();
        right = dummy->GetMatrix().GetRight();
    }
    if (door2) {
        auto* const dummy = door2->m_pDummyObject;
        p2    = dummy->GetPosition();
        right = dummy->GetMatrix().GetRight();
    }

    CVector mid;
    if (door1) {
        mid = door2 ? ((p2 - p1) * 0.5f + p1) : p1;
    } else if (door2) {
        mid = p2;
    } else {
        const CVector& targetPos = cam.m_pTargetEntity->GetPosition();
        mid                      = targetPos;
        right                    = CVector{ targetPos.x - refPos.x, targetPos.y - refPos.y, targetPos.z - refPos.z };
        right.z                  = 0.f;
        right.Normalise();
    }

    CVector pos = mid + right * dist;
    pos.z       = pos.z + heightOffset;
    cam.SetCamPositionForFixedMode(pos, CVector{ 0.f, 0.f, 0.f });
}

// The part of `CamControl` (0x528351..0x528A64) that places the fixed camera for when the player is in a vehicle that is in a garage's camera zone
void PlaceFixedCamForVehicleInGarage(CCamera& cam, CAttributeZone* stairsZone) {
    CObject *door1{}, *door2{};
    CVector refPos;
    const CVector targetPos = cam.m_pTargetEntity->GetPosition();
    if (cam.m_pToGarageWeAreIn) {
        FindGarageDoors(cam.m_pToGarageWeAreIn, door1, door2);
        refPos = GetCenterOfGarage(*cam.m_pToGarageWeAreIn);
    } else {
        // BUG: The original doesn't set the door pointers in this case (so it reads uninitialized stack memory)
        refPos = targetPos;

        // NOTSA: The original looks for a point on either side of the target that is visible from it, but the result is never used
        // (it's only compared with the camera position which is then overwritten). The tests are kept for their side effects (scan code)
        const CVector& camSrc = cam.GetActiveCam().m_vecSource;
        if (stairsZone && std::sqrt((targetPos.x - camSrc.x) * (targetPos.x - camSrc.x) + (targetPos.y - camSrc.y) * (targetPos.y - camSrc.y)) > 15.f) {
            const CVector dir{ 1.f, 0.f, 0.f }; // The original normalises a zero vector (which results in this)
            const float   scale = static_cast<float>(GetStairsZoneExtent(stairsZone->zoneDef)) * 2.f;
            if (!IsLineOfSightClearForGarageCam(targetPos, targetPos + scale * dir)) {
                (void)IsLineOfSightClearForGarageCam(targetPos, targetPos - scale * dir);
            }
        }
    }

    // NOTSA: The result is unused in the original, kept for the side effects (scan code)
    bool found{};
    (void)CWorld::FindGroundZFor3DCoord(targetPos, &found);

    PlaceFixedCamNearGarageDoors(cam, refPos, door1, door2, gGarageCamDistVeh, gGarageCamHeightVeh);
    cam.m_bGarageFixedCamPositionSet = true;
}

// The part of `CamControl` (0x5291EB..0x529B9A) that places the fixed camera for when the player (on foot) is in a garage's camera zone (or in a stairs zone)
void PlaceFixedCamForPedInGarage(CCamera& cam, CAttributeZone* stairsZone, bool bInStairsZone) {
    CEntity* const target = cam.m_pTargetEntity;

    CVector pointA{}, pointB{}, refPos{};
    CObject *door1{}, *door2{};
    int32    mode{ 1 }; // 1: use `pointA`, 2: use `pointB`

    if (!cam.m_pToGarageWeAreIn) {
        if (!bInStairsZone) {
            return;
        }

        pointA = cam.GetActiveCam().m_vecSource;
        if (stairsZone) {
            refPos = GetCenterOfZone(stairsZone->zoneDef);

            const CVector targetPos = target->GetPosition();
            pointB   = targetPos - refPos;
            pointB.z = 0.f;
            pointB.Normalise();

            const int32 extent = GetStairsZoneExtent(stairsZone->zoneDef);
            const float scale  = static_cast<float>(extent) + static_cast<float>(extent);

            // Try to find a point (on either side of the target) that is visible from the target
            CVector candidate = targetPos + scale * pointB;
            if (IsLineOfSightClearForGarageCam(targetPos, candidate)) {
                pointA = candidate;
            } else {
                candidate = targetPos - scale * pointB;
                if (IsLineOfSightClearForGarageCam(targetPos, candidate)) {
                    pointA = candidate;
                }
            }
        }
    } else {
        FindGarageDoors(cam.m_pToGarageWeAreIn, door1, door2);
        if (door1) {
            pointA = CVector{ door1->GetPosition().x, door1->GetPosition().y, 0.f };
        } else if (door2) {
            mode = 2; // NOTE: `pointB` is not initialized in the original here
        } else {
            pointA = CVector{ target->GetPosition().x, target->GetPosition().y, 0.f };
        }
    }

    // 0x529507
    if (cam.m_pToGarageWeAreIn) {
        refPos = GetCenterOfGarage(*cam.m_pToGarageWeAreIn);
    } else if (!stairsZone) {
        refPos = CVector{ target->GetPosition().x, target->GetPosition().y, 0.f };
    }

    CVector dir = (mode == 1 ? pointA : pointB) - refPos;

    bool       found{};
    const auto groundZ = CWorld::FindGroundZFor3DCoord(target->GetPosition(), &found);
    const float camGroundZ = found ? groundZ : target->GetPosition().z - 0.2f;

    dir.z = 0.f;
    if (mode == 1) {
        if (!cam.m_pToGarageWeAreIn && bInStairsZone) {
            dir.Normalise();
            if (stairsZone) {
                const auto scale = static_cast<float>(static_cast<x87d>(GetStairsZoneExtent(stairsZone->zoneDef)) * 0.7f + 3.75f);
                pointA           = refPos + scale * dir;
            } else {
                pointA = pointA + 3.75f * dir;
            }
        } else {
            dir.Normalise();
            pointA = pointA + 13.f * dir;
        }
    } else {
        dir.Normalise();
        pointA = pointB + 13.f * dir;
    }

    if (cam.m_nPedZoom == 4 && !bInStairsZone) {
        pointA   = refPos;
        pointA.z = (refPos.z + FindPlayerPed()->GetPosition().z) + 2.1f;
        if (auto* const garage = cam.m_pToGarageWeAreIn; garage && pointA.z > garage->m_fRightCoord) { // BUG: Compares a Z coord. to a X one (`m_fRightCoord`)
            pointA.z = garage->m_fRightCoord;
        }
    } else {
        pointA.z = camGroundZ + 3.1f;
    }
    cam.SetCamPositionForFixedMode(pointA, CVector{ 0.f, 0.f, 0.f });
    cam.m_bGarageFixedCamPositionSet = true;

    // 0x52990C - The camera is placed near the doors of the garage
    if (cam.m_pToGarageWeAreIn) {
        CObject *doorA{}, *doorB{};
        FindGarageDoors(cam.m_pToGarageWeAreIn, doorA, doorB);
        PlaceFixedCamNearGarageDoors(cam, GetCenterOfGarage(*cam.m_pToGarageWeAreIn), doorA, doorB, gGarageCamDistPed, gGarageCamHeightPed);
        cam.m_bGarageFixedCamPositionSet = true;
    }
}
} // namespace

// 0x527FA0
void CCamera::CamControl() {
    const auto initialMode = static_cast<int16>(GetActiveCam().m_nMode);

    m_bObbeCinematicPedCamOn                   = false;
    m_bObbeCinematicCarCamOn                   = false;
    m_bUseTransitionBeta                       = false;
    m_bUseSpecialFovTrain                      = false;
    m_bJustCameOutOfGarage                     = false;
    m_bTargetJustCameOffTrain                  = false;
    m_bInATunnelAndABigVehicle                 = false;
    m_bJustJumpedOutOf1stPersonBecauseOfTarget = false;

    bool bJumpCut      = false; // Switch to the new mode immediately (instead of interpolating)
    bool bInStairsZone = false; // Is the player in a "stairs" zone (the camera is placed outside)

    gCamModeChangedByPlayer = false;

    if (!GetActiveCam().m_pCamTargetEntity && !m_pTargetEntity) {
        m_pTargetEntity = CWorld::Players[CWorld::PlayerInFocus].m_pPed;
        CEntity::RegisterReference(m_pTargetEntity);
    }

    // Check whether the cull zone is "close in" every `m_nCheckCullZoneThisNumFrames` frames
    m_nZoneCullFrameNumWereAt++;
    if (static_cast<int32>(m_nZoneCullFrameNumWereAt) > static_cast<int32>(m_nCheckCullZoneThisNumFrames)) {
        m_nZoneCullFrameNumWereAt = 1;
    }
    m_bCullZoneChecksOn = m_nZoneCullFrameNumWereAt == m_nCheckCullZoneThisNumFrames;
    if (m_bCullZoneChecksOn == true) {
        m_bFailedCullZoneTestPreviously = CCullZones::CamCloseInForPlayer();
    }

    if (m_bLookingAtPlayer == true) {
        CPad::GetPad(0)->bCamera = false;
        FindPlayerPed()->SetIsVisible(true);
    }

    if (!CTimer::m_UserPause && !CTimer::m_CodePause && !m_bIdleOn) {
        float zoomOffsetCar = 0.f; // local_a4: target of the buffered close-in height offset of the car cam
        float zoomOffsetPed = 0.f; // local_88: ^ ped cam

        if (m_bTargetJustBeenOnTrain == true && (m_pTargetEntity->GetType() != ENTITY_TYPE_VEHICLE || m_pTargetEntity->AsVehicle()->m_nVehicleType != VEHICLE_TYPE_TRAIN)) {
            Restore();
            m_bTargetJustCameOffTrain       = true;
            m_bTargetJustBeenOnTrain        = false;
            m_bWantsToSwitchWidescreenOff   = m_bWideScreenOn == true;
        }

        const auto targetType = m_pTargetEntity->GetType();
        if (targetType == ENTITY_TYPE_VEHICLE) {
            [&] { // Using a lambda so `return` can be used to skip to the next part
                auto* const veh = m_pTargetEntity->AsVehicle();

                if (gRequestedCamMode > 0) {
                    gNewCamMode        = static_cast<eCamMode>(gRequestedCamMode);
                    gRequestedCamMode  = -1;
                }

                if (veh->m_nVehicleType == VEHICLE_TYPE_TRAIN) {
                    gNewCamMode = MODE_BEHINDCAR;
                    return;
                }

                // Change the zoom
                if (CycleCameraModeUpJustDown(*CPad::GetPad(0)) || CPad::GetPad(0)->sub_5404F0()) {
                    if (CReplay::Mode != MODE_PLAYBACK && !m_bWideScreenOn && !m_bFailedCullZoneTestPreviously
                        && (m_bLookingAtPlayer == true || m_nWhoIsInControlOfTheCamera == 2)
                        && !CGameLogic::IsCoopGameGoingOn()
                    ) {
                        const bool bZoomIn = CycleCameraModeUpJustDown(*CPad::GetPad(0));
                        auto       zoom    = static_cast<int32>(m_nCarZoom) + (bZoomIn ? -1 : +1);
                        m_nCarZoom         = zoom;
                        if (zoom > 5) {
                            m_nCarZoom = 0;
                        } else if (zoom < 0) {
                            m_nCarZoom = 5;
                        }

                        if (m_nCarZoom == 4) {
                            m_nCarZoom = CycleCameraModeUpJustDown(*CPad::GetPad(0)) ? 3 : 5;
                        } else if (m_nCarZoom == 0 && m_bDisableFirstPersonInCar) {
                            m_nCarZoom = CycleCameraModeUpJustDown(*CPad::GetPad(0)) ? 5 : 1;
                        }
                    }
                }

                if (m_bFailedCullZoneTestPreviously && m_nCarZoom != 4 && m_nCarZoom != 0) {
                    gNewCamMode = MODE_CAM_ON_A_STRING;
                }

                // Setup the mode depending on the vehicle's type
                auto vehType     = veh->m_nVehicleType;
                bool bCheckGarage{};
                if (vehType == VEHICLE_TYPE_BOAT) {
                    if (veh->m_nModelIndex == MODEL_SKIMMER) {
                        vehType      = VEHICLE_TYPE_AUTOMOBILE;
                        bCheckGarage = true;
                    } else {
                        gNewCamMode = MODE_BEHINDBOAT;
                    }
                } else if (vehType == VEHICLE_TYPE_AUTOMOBILE || vehType == VEHICLE_TYPE_BIKE) {
                    bCheckGarage = true;
                }

                if (bCheckGarage) {
                    CAttributeZone* stairsZone{};
                    if (vehType == VEHICLE_TYPE_BIKE && CCullZones::CamStairsForPlayer()) {
                        stairsZone = CCullZones::FindZoneWithStairsAttributeForPlayer();
                        if (stairsZone) {
                            bInStairsZone = true;
                        }
                    }

                    if (CGarages::IsPointInAGarageCameraZone(veh->GetPosition()) || bInStairsZone) {
                        if (((!m_bGarageFixedCamPositionSet && m_bLookingAtPlayer == true) || m_nWhoIsInControlOfTheCamera == 2)
                            && (m_pToGarageWeAreIn || stairsZone)
                        ) {
                            PlaceFixedCamForVehicleInGarage(*this, stairsZone);
                        }

                        if ((CGarages::CameraShouldBeOutside() || bInStairsZone)
                            && m_bGarageFixedCamPositionSet == true
                            && (m_bLookingAtPlayer == true || m_nWhoIsInControlOfTheCamera == 2)
                        ) {
                            if (m_pToGarageWeAreIn || stairsZone) {
                                gNewCamMode          = MODE_FIXED;
                                m_bPlayerIsInGarage  = true;
                            }
                        } else {
                            if (m_bPlayerIsInGarage) {
                                m_bJustCameOutOfGarage = true;
                                m_bPlayerIsInGarage    = false;
                            }
                            gNewCamMode = MODE_CAM_ON_A_STRING;
                        }
                    } else {
                        if (m_bPlayerIsInGarage) {
                            m_bJustCameOutOfGarage = true;
                            m_bPlayerIsInGarage    = false;
                        }
                        m_bGarageFixedCamPositionSet = false;
                        gNewCamMode                  = MODE_CAM_ON_A_STRING;
                    }
                }

                // Zoom
                int32 arrPos{};
                GetArrPosForVehicleType(static_cast<eVehicleType>(veh->GetVehicleAppearance()), arrPos);

                const auto carZoom = static_cast<int32>(m_nCarZoom);
                if (carZoom == 0 && !m_bPlayerIsInGarage) {
                    m_fCarZoomBase = 0.f;
                    gNewCamMode    = MODE_1STPERSON;
                } else if (carZoom == 1) {
                    m_fCarZoomBase = gCarZoomBaseValues[0][arrPos];
                } else if (carZoom == 2) {
                    m_fCarZoomBase = gCarZoomBaseValues[1][arrPos];
                } else if (carZoom == 3) {
                    m_fCarZoomBase = gCarZoomBaseValues[2][arrPos];
                }

                if (carZoom == 4 && !m_bPlayerIsInGarage) {
                    m_fCarZoomBase = 1.f;
                }

                if (m_fCarZoomTotal == 0.f) {
                    m_fCarZoomTotal = m_fCarZoomBase;
                }

                const float zoomStep = CTimer::GetTimeStep() * 0.12f;
                [[maybe_unused]] const float czBefore = m_fCarZoomSmoothed; // BOOTLOG26 (log only, pure read)
                if (m_bUseScriptZoomValueCar == true) {
                    StepTowards(m_fCarZoomSmoothed, m_fCarZoomValueScript, zoomStep);
                } else if (m_bFailedCullZoneTestPreviously) {
                    zoomOffsetCar = 0.65f;
                    StepTowards(m_fCarZoomSmoothed, -0.65f, zoomStep);
                } else {
                    StepTowards(m_fCarZoomSmoothed, m_fCarZoomBase, zoomStep);
                    if (carZoom == 3 && m_fCarZoomBase == 0.f) {
                        m_fCarZoomSmoothed = m_fCarZoomBase;
                    }
                }
                CAM26("zoom.step", "carZoom,czBefore,czAfter,czBase,czTotal,zoomStep,useScript,failCull,arrPos,vehModel,who,mode", (float)carZoom, czBefore, m_fCarZoomSmoothed, m_fCarZoomBase, m_fCarZoomTotal, zoomStep, // BOOTLOG26 (log only, pure reads)
                    m_bUseScriptZoomValueCar ? 1.f : 0.f, m_bFailedCullZoneTestPreviously ? 1.f : 0.f, (float)arrPos, (float)veh->m_nModelIndex, (float)m_nWhoIsInControlOfTheCamera, (float)GetActiveCam().m_nMode);

                auto& cam = GetActiveCam();
                WellBufferMe(zoomOffsetCar, cam.m_fCloseInCarHeightOffset, cam.m_fCloseInCarHeightOffsetSpeed, 0.1f, 0.25f, false);
            }();
        } else if (targetType == ENTITY_TYPE_PED) {
            [&] { // Using a lambda so `return` can be used to skip to the next part
                CPad* const pad = CPad::GetPad(0);

                // Change the zoom
                if (CycleCameraModeUpJustDown(*pad) || pad->sub_5404F0()) {
                    if (CReplay::Mode != MODE_PLAYBACK && !m_bWideScreenOn && !m_bFailedCullZoneTestPreviously && !m_bFirstPersonBeingUsed
                        && (m_bLookingAtPlayer == true || m_nWhoIsInControlOfTheCamera == 2)
                        && !CGameLogic::IsCoopGameGoingOn()
                    ) {
                        const auto zoom = static_cast<int32>(m_nPedZoom) + (CycleCameraModeUpJustDown(*pad) ? -1 : +1);
                        m_nPedZoom      = zoom;
                        if (zoom > 3) {
                            m_nPedZoom = 1;
                        } else if (zoom < 1) {
                            m_nPedZoom = 3;
                        }
                    }
                }

                gNewCamMode = MODE_FOLLOWPED;

                // First person
                bool bResetFirstPerson = true;
                if ((m_bLookingAtPlayer == true || m_bEnable1rstPersonCamCntrlsScript)
                    && m_pTargetEntity->GetIsTypePed()
                    && (!m_bWideScreenOn || m_bEnable1rstPersonCamCntrlsScript)
                    && !m_aCams[0].Using3rdPersonMouseCam()
                ) {
                    if (!FindPlayerPed()->GetIntelligence()->GetTaskManager().GetTaskSecondary(TASK_SECONDARY_ATTACK)) {
                        // NOTSA: The result of these 2 is discarded (they only read the mouse input)
                        if (pad->LookAroundLeftRight() == 0) { // LookAroundLeftRight
                            pad->LookAroundUpDown();          // LookAroundUpDown
                        }
                    }

                    if (!m_bFirstPersonBeingUsed) {
                        bResetFirstPerson = false;
                    } else if (pad->GetPedWalkLeftRight() == 0
                        && pad->GetPedWalkUpDown() == 0
                        && pad->NewState.ButtonSquare == 0
                        && pad->NewState.ButtonTriangle == 0
                        && pad->NewState.ButtonCross == 0
                        && pad->NewState.ButtonCircle == 0
                        && pad->NewState.Select == 0
                    ) {
                        const auto timeSinceInput = CTimer::GetTimeInMS() - m_nFirstPersonCamLastInputTime;
                        if (static_cast<double>(timeSinceInput) <= 2850.0) {
                            if (!pad->GetEnterTargeting()) {
                                bResetFirstPerson = false;
                            } else {
                                m_bJustJumpedOutOf1stPersonBecauseOfTarget = true;
                            }
                        }
                    }
                }
                if (bResetFirstPerson) {
                    m_bFirstPersonBeingUsed = false;
                }

                if (!FindPlayerPed()->IsPedInControl() || FindPlayerPed()->GetPlayerData()->m_fMoveBlendRatio > 0.f) {
                    m_bFirstPersonBeingUsed = false;
                }
                if (m_bFirstPersonBeingUsed) {
                    gNewCamMode = MODE_1STPERSON;
                    CPad::GetPad(0)->bCamera = true;
                }

                // Zoom
                const auto& activeCam = GetActiveCam();
                m_fPedZoomBase = m_nPedZoom == 1 ? activeCam.m_fTargetZoomGroundOne
                               : m_nPedZoom == 3 ? activeCam.m_fTargetZoomGroundThree
                                                 : activeCam.m_fTargetZoomGroundTwo;

                const float zoomStep = CTimer::GetTimeStep() * 0.12f;
                if (m_bUseScriptZoomValuePed == true) {
                    StepTowards(m_fPedZoomSmoothed, m_fPedZoomValueScript, zoomStep);
                } else if (m_bFailedCullZoneTestPreviously) {
                    zoomOffsetPed = 0.7f;
                    StepTowards(m_fPedZoomSmoothed, gPedCloseInZoom, zoomStep);
                } else {
                    StepTowards(m_fPedZoomSmoothed, m_fPedZoomBase, zoomStep);
                    if (m_nPedZoom == 3 && m_fPedZoomBase == 0.f) {
                        m_fPedZoomSmoothed = m_fPedZoomBase;
                    }
                }

                auto& cam = GetActiveCam();
                WellBufferMe(zoomOffsetPed, cam.m_fCloseInPedHeightOffset, cam.m_fCloseInPedHeightOffsetSpeed, 0.1f, 0.025f, false);

                // Garage / stairs
                CAttributeZone* stairsZone{};
                if (CCullZones::CamStairsForPlayer()) {
                    stairsZone = CCullZones::FindZoneWithStairsAttributeForPlayer();
                    if (stairsZone) {
                        bInStairsZone = true;
                    }
                }

                if (CGarages::IsPointInAGarageCameraZone(m_pTargetEntity->GetPosition()) || bInStairsZone) {
                    if (!m_bGarageFixedCamPositionSet && m_bLookingAtPlayer == true) {
                        PlaceFixedCamForPedInGarage(*this, stairsZone, bInStairsZone);
                    }

                    if ((CGarages::CameraShouldBeOutside() || bInStairsZone)
                        && m_bLookingAtPlayer == true
                        && m_bGarageFixedCamPositionSet == true
                    ) {
                        if (m_pToGarageWeAreIn || bInStairsZone) {
                            gNewCamMode         = MODE_FIXED;
                            m_bPlayerIsInGarage = true;
                        }
                    } else {
                        if (m_bPlayerIsInGarage) {
                            m_bJustCameOutOfGarage = true;
                            m_bPlayerIsInGarage    = false;
                        }
                        gNewCamMode = MODE_FOLLOWPED;
                    }
                } else {
                    if (m_bPlayerIsInGarage) {
                        m_bJustCameOutOfGarage = true;
                        m_bPlayerIsInGarage    = false;
                    }
                    m_bGarageFixedCamPositionSet = false;
                }

                // Weapon mode
                if (!CPad::GetPad(0)->GetTarget()) {
                    const auto weaponMode = static_cast<eCamMode>(m_PlayerWeaponMode.m_nMode);
                    if (weaponMode != MODE_NONE
                        && weaponMode != MODE_HELICANNON_1STPERSON
                        && weaponMode != MODE_AIMWEAPON_FROMCAR
                        && weaponMode != MODE_AIMWEAPON_ATTACHED
                        && (weaponMode != MODE_CAMERA || !FindPlayerPed()->m_pAttachedTo)
                    ) {
                        ClearPlayerWeaponMode();
                    }
                }

                if (m_PlayerMode.m_nMode != MODE_NONE) {
                    gNewCamMode = static_cast<eCamMode>(m_PlayerMode.m_nMode);
                }

                const auto weaponMode = static_cast<eCamMode>(m_PlayerWeaponMode.m_nMode);
                if (weaponMode == MODE_NONE || bInStairsZone) {
                    return;
                }

                const bool bIsRangedWeaponMode = notsa::contains({ MODE_SNIPER, MODE_ROCKETLAUNCHER, MODE_ROCKETLAUNCHER_HS, MODE_M16_1STPERSON, MODE_HELICANNON_1STPERSON, MODE_CAMERA }, weaponMode);
                if (bIsRangedWeaponMode || GetActiveCam().GetWeaponFirstPersonOn()) {
                    if (CWorld::Players[CWorld::PlayerInFocus].m_pPed->m_nPedState == PEDSTATE_SEEK_CAR
                        && gNewCamMode != MODE_TOP_DOWN_PED
                        && !GetActiveCam().GetWeaponFirstPersonOn()
                    ) {
                        gNewCamMode = MODE_FOLLOWPED;
                    } else {
                        gNewCamMode = weaponMode;
                    }
                    return;
                }

                if (gNewCamMode == MODE_TOP_DOWN_PED) {
                    return;
                }

                auto* const player = FindPlayerPed();
                if (!player->m_pTargetedObject && !player->GetPlayerData()->m_bFreeAiming) {
                    return;
                }

                const CVector targetPos = m_pTargetEntity->GetPosition();
                const CVector toAimTarget = m_vecAimingTargetCoors - targetPos;
                const CVector toCam       = GetActiveCam().m_vecSource - targetPos;
                // NOTSA: The original also computed `GetATanOfXY(toAimTarget)`, but never used it

                // Is the targeted ped dead? (then the camera is placed near it)
                bool  bTargetIsDeadPed = false;
                float deadPedDistThreshold = 0.f; // local_a4
                if (const auto* const targeted = player->m_pTargetedObject; targeted && targeted->GetIsTypePed()) {
                    if (targeted->AsPed()->m_nPedState == PEDSTATE_DEAD || targeted->AsPed()->m_nPedState == PEDSTATE_DIE) {
                        bTargetIsDeadPed     = true;
                        deadPedDistThreshold = gAimCamDistThreshold;
                    }
                }

                const float distToAimTarget = std::sqrt(toAimTarget.y * toAimTarget.y + toAimTarget.x * toAimTarget.x);
                const float angleToCam      = CGeneral::GetATanOfXY(toCam.x, toCam.y);

                gNewCamMode = weaponMode;
                float camDist{}; // local_50
                if (weaponMode == MODE_AIMWEAPON && bTargetIsDeadPed) {
                    if (player->m_pTargetedObject && (!m_bTransitionState || GetActiveCam().m_nMode == MODE_SPECIAL_FIXED_FOR_SYPHON)) {
                        float threshold = deadPedDistThreshold;
                        if (GetActiveCam().m_nMode == MODE_SPECIAL_FIXED_FOR_SYPHON && player->m_pTargetedObject->GetIsTypePed()) {
                            threshold = gAimCamDistThresholdStay;
                        }
                        if (distToAimTarget < threshold) {
                            camDist     = 5.6f;
                            gNewCamMode = MODE_SPECIAL_FIXED_FOR_SYPHON;
                        }
                    }
                }

                if (gNewCamMode != MODE_SPECIAL_FIXED_FOR_SYPHON) {
                    gSpecialAimCamPosSet = false;
                    return;
                }

                if (!gSpecialAimCamPosSet) {
                    CVector camPos{
                        static_cast<float>(X87R(x87::cos(static_cast<double>(angleToCam)) * static_cast<double>(camDist)) + static_cast<x87d>(targetPos.x)),
                        static_cast<float>(X87R(x87::sin(static_cast<double>(angleToCam)) * static_cast<double>(camDist)) + static_cast<x87d>(targetPos.y)),
                        targetPos.z + 1.15f
                    };

                    CColPoint colPoint;
                    CEntity*  hitEntity{};
                    if (CWorld::ProcessLineOfSight(targetPos, camPos, colPoint, hitEntity, true, false, false, true, false, true, true, false)) {
                        SetCamPositionForFixedMode(colPoint.m_vecPoint, CVector{ 0.f, 0.f, 0.f });
                    } else {
                        SetCamPositionForFixedMode(camPos, CVector{ 0.f, 0.f, 0.f });
                    }
                    gSpecialAimCamPosSet = true;
                }
            }();
        }
    }

    // 0x52A002 - Two player mode
    if (m_bCooperativeCamMode && CWorld::Players[0].m_pPed && CWorld::Players[1].m_pPed) {
        auto* const ped1 = CWorld::Players[0].m_pPed;
        auto* const ped2 = CWorld::Players[1].m_pPed;
        if (!ped1->bInVehicle || !ped2->bInVehicle || !ped1->m_pVehicle || !ped2->m_pVehicle) {
            gNewCamMode = m_nModeForTwoPlayersNotBothInCar;
        } else {
            m_pTargetEntity = ped1->m_pVehicle; // NOTE: No reference registered
            if (ped1->m_pVehicle == ped2->m_pVehicle) {
                gNewCamMode = m_bAllowShootingWith2PlayersInCar
                    ? m_nModeForTwoPlayersSameCarShootingAllowed
                    : m_nModeForTwoPlayersSameCarShootingNotAllowed;
            } else {
                gNewCamMode = m_nModeForTwoPlayersSeparateCars;
            }
        }
    }

    // Arrest cam
    const auto playerState = CWorld::Players[CWorld::PlayerInFocus].m_pPed->m_nPedState;
    bool bPlayerLeftArrestState = false; // local_b1 in the decompilation
    if (playerState == PEDSTATE_ARRESTED) {
        gWasPlayerArrested = true;
    } else if (gWasPlayerArrested) {
        bPlayerLeftArrestState = true;
        gWasPlayerArrested     = false;
    }

    bool bStartArrestCam = false;
    if (gLastPlayerPedState != PEDSTATE_ARRESTED && playerState == PEDSTATE_ARRESTED) {
        bStartArrestCam = m_nCarZoom != 0 || m_pTargetEntity->GetType() != ENTITY_TYPE_VEHICLE;
    }
    gLastPlayerPedState = playerState;
    if (bStartArrestCam) {
        gNewCamMode                    = MODE_ARRESTCAM_ONE;
        gArrestCamMode                 = MODE_ARRESTCAM_ONE;
        GetActiveCam().m_bResetStatics = true;
    } else if (playerState == PEDSTATE_ARRESTED) {
        gNewCamMode = static_cast<eCamMode>(gArrestCamMode);
    }

    // Dead cam
    if (CWorld::Players[CWorld::PlayerInFocus].m_pPed->m_nPedState == PEDSTATE_DEAD) {
        m_bObbeCinematicCarCamOn = false;

        const auto activeMode = GetActiveCam().m_nMode;
        if (activeMode == MODE_PED_DEAD_BABY) {
            gNewCamMode = MODE_PED_DEAD_BABY;
        } else if (activeMode == MODE_ARRESTCAM_ONE) {
            gNewCamMode = activeMode;
        } else {
            // Is any ped nearby arresting the player?
            bool bBeingArrested = false;
            if (m_pTargetEntity->GetIsTypePed()) {
                auto* const targetPed = m_pTargetEntity->AsPed();
                for (auto i = 0; i < 16; i++) {
                    auto* const entity = targetPed->GetIntelligence()->GetPedEntity(i);
                    if (!entity) {
                        continue;
                    }

                    const auto* const task = static_cast<CTaskSimpleArrestPed*>(entity->AsPed()->GetIntelligence()->GetTaskManager().FindActiveTaskByType(TASK_SIMPLE_ARREST_PED));
                    if (!task || task->m_Ped != FindPlayerPed()) {
                        continue;
                    }

                    if ((entity->GetPosition() - targetPed->GetPosition()).Magnitude() < 4.f) {
                        bBeingArrested = true;
                        break;
                    }
                }
            }
            GetActiveCam().m_bResetStatics = true;
            gNewCamMode                    = bBeingArrested ? MODE_ARRESTCAM_ONE : MODE_PED_DEAD_BABY;
        }
    }

    // Copies the "fixed mode" data to the active camera
    const auto CopyFixedModeDataToActiveCam = [this](bool bLookingAtVector) {
        auto& cam = GetActiveCam();
        cam.m_vecCamFixedModeVector = m_vecFixedModeVector;
        CEntity::ChangeEntityReference(cam.m_pCamTargetEntity, m_pTargetEntity);
        cam.m_vecCamFixedModeSource   = m_vecFixedModeSource;
        cam.m_vecCamFixedModeUpOffSet = m_vecFixedModeUpOffSet;
        cam.m_bCamLookingAtVector     = bLookingAtVector;
        CAM26("ctl.copyfix", "activeIdx,fixx,fixy,fixz,lookVec,entModel", (float)m_nActiveCam, m_vecFixedModeSource.x, m_vecFixedModeSource.y, m_vecFixedModeSource.z, bLookingAtVector ? 1.f : 0.f, (float)(m_pTargetEntity ? m_pTargetEntity->m_nModelIndex : -1));
        cam.m_vecLastAboveWaterCamPosition = m_aCams[(m_nActiveCam + 1) % 2].m_vecLastAboveWaterCamPosition;
    };

    // The cam modes at which the camera isn't put directly behind the player
    const auto SetCamDirectlyBehindPlayerIfNeeded = [this](std::initializer_list<eCamMode> exceptModes) {
        if (!notsa::contains(exceptModes, gNewCamMode) && !m_bUseMouse3rdPerson) {
            SetCameraDirectlyBehindForFollowPed_CamOnAString();
        }
    };

    if (m_bRestoreByJumpCut == true) {
        SetCamDirectlyBehindPlayerIfNeeded({
            MODE_FOLLOWPED, MODE_M16_1STPERSON, MODE_SNIPER, MODE_ROCKETLAUNCHER, MODE_ROCKETLAUNCHER_HS, MODE_CAMERA,
            MODE_SYPHON, MODE_SYPHON_CRIM_IN_FRONT, MODE_SPECIAL_FIXED_FOR_SYPHON, MODE_CAM_ON_A_STRING, MODE_BEHINDCAR
        });

        GetActiveCam().m_nMode = m_nModeToGoTo;
        gNewCamMode            = m_nModeToGoTo;
        m_bJust_Switched       = true;
        GetActiveCam().m_bResetStatics = true;
        CopyFixedModeDataToActiveCam(false);
        m_bRestoreByJumpCut = false;
        GetActiveCam().m_bResetStatics = true;
        CAM26("zoom.set.jumpcut", "czBefore,czBase,newMode", m_fCarZoomSmoothed, m_fCarZoomBase, (float)m_nModeToGoTo); // BOOTLOG26 (log only, pure reads)
        m_fCarZoomSmoothed = m_fCarZoomBase;
        m_fPedZoomSmoothed = m_fPedZoomBase;
        m_bTransitionState    = false;
        m_bDoingSpecialInterp = false;
    }

    if (gbModelViewer) {
        gNewCamMode = MODE_MODELVIEW;
    }

    // Is the cinematic cam allowed?
    bool bCinematicCamAllowed = true; // [esp+0x12]
    if (m_pTargetEntity) {
        if (m_pTargetEntity->GetIsTypeVehicle()) {
            if (m_nCarZoom == 5) {
                m_bObbeCinematicCarCamOn = true;
            }
        } else if (m_nPedZoom == 5) {
            m_bObbeCinematicPedCamOn = true;
        }
    }

    if (auto* const playerVeh = FindPlayerVehicle(); playerVeh && playerVeh->m_nVehicleType == VEHICLE_TYPE_TRAIN) {
        m_bObbeCinematicCarCamOn = true;
    }

    if (m_pTargetEntity && m_pTargetEntity->GetIsTypeVehicle()) {
        if (auto* const player = FindPlayerPed(); player && notsa::contains({ PEDSTATE_ARRESTED, PEDSTATE_DEAD }, player->m_nPedState)) {
            m_bObbeCinematicPedCamOn = false;
            bCinematicCamAllowed     = false;
            if (player->m_nPedState == PEDSTATE_ARRESTED) {
                gNewCamMode = MODE_ARRESTCAM_ONE;
            } else if (player->m_nPedState == PEDSTATE_DEAD) {
                gNewCamMode = MODE_PED_DEAD_BABY;
            }
        }
    }

    if (m_bTargetJustBeenOnTrain == true
        || notsa::contains({
            MODE_PED_DEAD_BABY, MODE_PLAYER_FALLEN_WATER, MODE_SYPHON_CRIM_IN_FRONT, MODE_SYPHON, MODE_SNIPER, MODE_SPECIAL_FIXED_FOR_SYPHON,
            MODE_ROCKETLAUNCHER, MODE_ROCKETLAUNCHER_HS, MODE_ARRESTCAM_ONE, MODE_ARRESTCAM_TWO, MODE_M16_1STPERSON, MODE_FIGHT_CAM,
            MODE_SNIPER_RUNABOUT, MODE_ROCKETLAUNCHER_RUNABOUT, MODE_ROCKETLAUNCHER_RUNABOUT_HS, MODE_M16_1STPERSON_RUNABOUT, MODE_FIGHT_CAM_RUNABOUT,
            MODE_1STPERSON_RUNABOUT, MODE_HELICANNON_1STPERSON, MODE_CAMERA
        }, gNewCamMode)
        || m_nWhoIsInControlOfTheCamera == 1
        || m_bJustCameOutOfGarage
        || m_bPlayerIsInGarage
        || GetActiveCam().m_nMode == MODE_PED_DEAD_BABY
    ) {
        bCinematicCamAllowed = false;
    }

    if (m_bCinemaCamera) {
        m_bObbeCinematicCarCamOn = true;
        bCinematicCamAllowed     = true;
    }

    if (!(m_bObbeCinematicPedCamOn && bCinematicCamAllowed)) {
        if (m_bObbeCinematicCarCamOn && bCinematicCamAllowed) {
            CPostEffects::m_bSpeedFXUserFlagCurrentFrame = false;
            if (m_pTargetEntity->GetIsTypeVehicle()) {
                const auto vehSubType = m_pTargetEntity->AsVehicle()->m_nVehicleSubType;
                if (vehSubType == VEHICLE_TYPE_PLANE) {
                    ProcessObbeCinemaCameraPlane();
                } else if (m_pTargetEntity->AsVehicle()->GetVehicleAppearance() == VEHICLE_APPEARANCE_HELI) {
                    ProcessObbeCinemaCameraHeli();
                } else if (vehSubType == VEHICLE_TYPE_BOAT) {
                    ProcessObbeCinemaCameraBoat();
                } else if (vehSubType == VEHICLE_TYPE_TRAIN) {
                    ProcessObbeCinemaCameraTrain();
                } else {
                    ProcessObbeCinemaCameraCar();
                }
            }
        } else {
            if (m_bPlayerIsInGarage && m_bObbeCinematicCarCamOn) {
                bJumpCut = true;
            }
            bCinematicCamAllowed                = false;
            bDidWeProcessAnyCinemaCam           = false;
        }
    }

    // Decides whether (and how) to switch to the new cam mode
    [&] { // Using a lambda so `return` can be used to jump to the end of this section
        if (m_bLookingAtPlayer == true) {
            bool bSkipAimingAndTwoPlayerChecks = false; // Skip right to the 2 player modes check at 0x52A994
            if (notsa::contains({ MODE_TOPDOWN, MODE_1STPERSON, MODE_TOP_DOWN_PED }, gNewCamMode)) {
                bJumpCut = true;
            } else if (notsa::contains({ MODE_CAM_ON_A_STRING, MODE_BEHINDBOAT }, gNewCamMode)) {
                if (notsa::contains({ MODE_TOPDOWN, MODE_1STPERSON, MODE_TOP_DOWN_PED }, GetActiveCam().m_nMode)) {
                    bJumpCut = true;
                }
            } else if (gNewCamMode == MODE_FIXED) {
                if (GetActiveCam().m_nMode == MODE_TOPDOWN) {
                    bJumpCut = true;
                }
                bSkipAimingAndTwoPlayerChecks = true;
            }

            bool bSkipTwoPlayerChecks = false;
            if (!bSkipAimingAndTwoPlayerChecks) {
                bool bSkipTwoPlayerEnterCheck = false; // Skip the check below, and go right to 0x52A994
                if (notsa::contains({ MODE_AIMWEAPON, MODE_AIMWEAPON_FROMCAR, MODE_AIMWEAPON_ATTACHED }, gNewCamMode) && m_pTargetEntity && m_pTargetEntity->GetIsTypePed()) {
                    auto* const targetPed   = m_pTargetEntity->AsPed();
                    const bool  bHasJetpack = targetPed->GetIntelligence()->GetTaskJetPack() != nullptr;
                    if (gNewCamMode == MODE_AIMWEAPON && GetActiveCam().m_nMode == MODE_FOLLOWPED && !bHasJetpack) {
                        // Switch immediately if the camera is too far away from where it's supposed to be (heading, or distance)
                        constexpr x87d PI      = static_cast<x87d>(std::numbers::pi_v<float>);
                        constexpr x87d HALF_PI = static_cast<x87d>(std::numbers::pi_v<float> / 2.f);
                        constexpr x87d TWO_PI  = static_cast<x87d>(std::numbers::pi_v<float> * 2.f);

                        x87d aimHeading;
                        if (auto* const targeted = targetPed->m_pTargetedObject) {
                            const CVector dir = targeted->GetPosition() - targetPed->GetPosition();
                            aimHeading        = X87R(x87::atan2(-static_cast<double>(dir.x), static_cast<double>(dir.y)) - static_cast<double>(HALF_PI)); // 53-bit fpatan result, the fsub rounds to 24 bits
                        } else {
                            aimHeading = X87R(targetPed->GetHeadingExt() - static_cast<double>(HALF_PI)); // 0x52A88D: GetHeading's FPATAN result is unrounded in ST0, the fsub rounds once
                        }

                        const x87d camHeading = GetActiveCam().m_fHorizontalAngle;
                        if (aimHeading > camHeading + PI) {
                            aimHeading -= TWO_PI;
                        } else if (aimHeading < camHeading - PI) {
                            aimHeading += TWO_PI;
                        }

                        const x87d maxHeadingDiff = static_cast<x87d>(gAimCamTargetMaxAngleDeg) * static_cast<x87d>(0.0174532924f);
                        const x87d maxDistance    = (static_cast<x87d>(m_fPedZoomSmoothed) + (x87d)2.0) * static_cast<x87d>(1.5f);
                        if (maxHeadingDiff < std::abs(X87R(aimHeading - camHeading))
                            || maxDistance < static_cast<double>((targetPed->GetPosition() - m_mCameraMatrix.GetPosition()).Magnitude())
                        ) {
                            bJumpCut = true;
                        }
                        if (m_bUseMouse3rdPerson) {
                            bJumpCut = false;
                        }
                        bSkipTwoPlayerEnterCheck = true;
                    } else {
                        bJumpCut = true;
                    }
                }

                if (!bSkipTwoPlayerEnterCheck) {
                    if (gNewCamMode == MODE_TWOPLAYER) {
                        if (GetActiveCam().m_nMode != MODE_TWOPLAYER_IN_CAR_AND_SHOOTING) {
                            bJumpCut             = true;
                            bSkipTwoPlayerChecks = true;
                        }
                    } else if (gNewCamMode == MODE_TWOPLAYER_IN_CAR_AND_SHOOTING) {
                        if (GetActiveCam().m_nMode != MODE_TWOPLAYER) {
                            bJumpCut             = true;
                            bSkipTwoPlayerChecks = true;
                        }
                    }
                }
            }

            if (!bSkipTwoPlayerChecks) {
                // Switch immediately if going out of a 2 player mode
                const auto activeMode = GetActiveCam().m_nMode;
                if ((activeMode == MODE_TWOPLAYER && gNewCamMode != MODE_TWOPLAYER_IN_CAR_AND_SHOOTING)
                    || (activeMode == MODE_TWOPLAYER_IN_CAR_AND_SHOOTING && gNewCamMode != MODE_TWOPLAYER)
                ) {
                    bJumpCut = true;
                }
            }

            // 0x52A9CA - Decide whether to switch immediately (depending on the current and new modes)
            const auto activeMode = GetActiveCam().m_nMode;
            if (notsa::contains({ MODE_TOPDOWN, MODE_TOP_DOWN_PED }, gNewCamMode)) {
                // Going between these 2 is smooth. Going from the dead cam is not.
                if (activeMode == (gNewCamMode == MODE_TOPDOWN ? MODE_TOP_DOWN_PED : MODE_TOPDOWN) || activeMode == MODE_PED_DEAD_BABY) {
                    bJumpCut = activeMode == MODE_PED_DEAD_BABY;
                }
            } else if (m_pTargetEntity->GetIsTypePed() && notsa::contains({
                MODE_1STPERSON, MODE_SNIPER, MODE_M16_1STPERSON, MODE_ROCKETLAUNCHER, MODE_ROCKETLAUNCHER_HS, MODE_SNIPER_RUNABOUT,
                MODE_ROCKETLAUNCHER_RUNABOUT, MODE_ROCKETLAUNCHER_RUNABOUT_HS, MODE_M16_1STPERSON_RUNABOUT, MODE_FIGHT_CAM_RUNABOUT,
                MODE_1STPERSON_RUNABOUT, MODE_HELICANNON_1STPERSON, MODE_ARRESTCAM_ONE, MODE_ARRESTCAM_TWO, MODE_CAMERA
            }, gNewCamMode)) {
                bJumpCut = true;
            } else if (gNewCamMode == MODE_FIXED) {
                if (m_bPlayerIsInGarage == true) {
                    if (notsa::contains({
                        MODE_SNIPER, MODE_HELICANNON_1STPERSON, MODE_ROCKETLAUNCHER, MODE_ROCKETLAUNCHER_HS, MODE_M16_1STPERSON, MODE_TOP_DOWN_PED
                    }, activeMode)
                        || bInStairsZone
                        || notsa::contains({
                            MODE_1STPERSON, MODE_SNIPER_RUNABOUT, MODE_ROCKETLAUNCHER_RUNABOUT, MODE_ROCKETLAUNCHER_RUNABOUT_HS,
                            MODE_M16_1STPERSON_RUNABOUT, MODE_FIGHT_CAM_RUNABOUT, MODE_1STPERSON_RUNABOUT, MODE_CAMERA
                        }, activeMode)
                    ) {
                        if (m_pTargetEntity && m_pTargetEntity->GetIsTypeVehicle()) {
                            bJumpCut = true;
                        }
                    }
                } else if (activeMode == MODE_PED_DEAD_BABY) {
                    bJumpCut = true;
                }
            } else if (gNewCamMode == MODE_FOLLOWPED) {
                bool bSwitchToFollowPedImmediately = false; // bl
                if (activeMode == MODE_AIMWEAPON) {
                    auto* const targetPed = m_pTargetEntity->AsPed();
                    if (targetPed->CanWeRunAndFireWithWeapon() && !targetPed->bIsDucking) {
                        // Switch immediately if the camera isn't looking in the direction the ped is
                        auto&        cam            = GetActiveCam();
                        const x87d PI             = static_cast<x87d>(std::numbers::pi_v<float>);
                        const x87d HALF_PI        = static_cast<x87d>(std::numbers::pi_v<float> / 2.f);
                        const x87d TWO_PI         = static_cast<x87d>(std::numbers::pi_v<float> * 2.f);
                        x87d       heading        = X87R(targetPed->GetHeadingExt() - static_cast<double>(HALF_PI)); // 0x52AB34: unrounded FPATAN heading, one rounding at the fsub
                        const x87d camHeading     = cam.m_fHorizontalAngle;
                        if (heading > camHeading + PI) {
                            heading -= TWO_PI;
                        } else if (heading < camHeading - PI) {
                            heading += TWO_PI;
                        }

                        const x87d maxHeadingDiff = static_cast<x87d>(gAimCamTargetMaxAngleDeg) * static_cast<x87d>(0.0174532924f);
                        if (maxHeadingDiff < std::abs(heading - camHeading) || !targetPed->bIsStanding) {
                            bSwitchToFollowPedImmediately = true;
                        }
                        if (m_bUseMouse3rdPerson) {
                            bSwitchToFollowPedImmediately = false;
                            m_bJustCameOutOfGarage        = true;
                        }
                    }
                }

                const auto activeMode2 = GetActiveCam().m_nMode;
                if (notsa::contains({
                    MODE_1STPERSON, MODE_SNIPER, MODE_M16_1STPERSON, MODE_ROCKETLAUNCHER, MODE_ROCKETLAUNCHER_HS, MODE_PED_DEAD_BABY,
                    MODE_ARRESTCAM_ONE, MODE_ARRESTCAM_TWO, MODE_PILLOWS_PAPS, MODE_SNIPER_RUNABOUT, MODE_ROCKETLAUNCHER_RUNABOUT,
                    MODE_ROCKETLAUNCHER_RUNABOUT_HS, MODE_M16_1STPERSON_RUNABOUT, MODE_FIGHT_CAM_RUNABOUT, MODE_1STPERSON_RUNABOUT,
                    MODE_HELICANNON_1STPERSON, MODE_TOPDOWN, MODE_TOP_DOWN_PED, MODE_CAMERA
                }, activeMode2) || bSwitchToFollowPedImmediately || bPlayerLeftArrestState) {
                    if (!m_bJustCameOutOfGarage) {
                        if (notsa::contains({
                            MODE_SNIPER, MODE_ROCKETLAUNCHER, MODE_ROCKETLAUNCHER_HS, MODE_M16_1STPERSON, MODE_1STPERSON,
                            MODE_SNIPER_RUNABOUT, MODE_ROCKETLAUNCHER_RUNABOUT, MODE_ROCKETLAUNCHER_RUNABOUT_HS, MODE_M16_1STPERSON_RUNABOUT,
                            MODE_FIGHT_CAM_RUNABOUT, MODE_1STPERSON_RUNABOUT, MODE_HELICANNON_1STPERSON, MODE_CAMERA
                        }, activeMode2)) {
                            // Make the ped face where the camera is looking
                            auto&       cam      = GetActiveCam();
                            // 0x52ACC9: the unrounded atan result minus pi/2 (`fsub [0x858FE4]`), stored twice (`fst` + `fstp`)
                            const float heading  = (float)(X87R(CGeneral::GetATanOfXYExt(cam.m_vecFront.x, cam.m_vecFront.y) - (double)(std::numbers::pi_v<float> / 2.f)));
                            m_pTargetEntity->AsPed()->m_fCurrentRotation = heading;
                            m_pTargetEntity->AsPed()->m_fAimingRotation  = heading;
                        }

                        m_bUseTransitionBeta = true;
                        bJumpCut             = true;
                        // NOTSA: The original computes `cam.m_vecSource - player pos` here, but then overwrites it
                        if (GetActiveCam().m_nMode == MODE_TOP_DOWN_PED) {
                            GetActiveCam().m_fTransitionBeta = CGeneral::GetATanOfXY(0.001f, 1.f);
                        } else {
                            GetActiveCam().m_fTransitionBeta = (float)(X87R(CGeneral::GetATanOfXYExt(GetActiveCam().m_vecFront.x, GetActiveCam().m_vecFront.y) + (double)std::numbers::pi_v<float>)); // 0x52ADA6 (`fadd [0x858CB8]` on the unrounded result)
                        }
                    }
                }
            } else {
                if (notsa::contains({ MODE_LIGHTHOUSE, MODE_ARRESTCAM_ONE, MODE_ARRESTCAM_TWO, MODE_PED_DEAD_BABY }, gNewCamMode) || activeMode == MODE_PED_DEAD_BABY) {
                    bJumpCut = true;
                }
            }

            // 0x52ADD6
            if (gNewCamMode != GetActiveCam().m_nMode && !GetActiveCam().m_pCamTargetEntity) {
                bJumpCut = true;
            }

            if (m_bPlayerIsInGarage) {
                if (m_pToGarageWeAreIn
                    && notsa::contains({ BOMBSHOP_TIMED, BOMBSHOP_ENGINE, BOMBSHOP_REMOTE }, m_pToGarageWeAreIn->m_nType)
                    && m_pTargetEntity->GetIsTypeVehicle()
                    && m_pTargetEntity->m_nModelIndex == MODEL_MRWHOOP
                    && gNewCamMode != GetActiveCam().m_nMode
                ) {
                    bJumpCut = true;
                }

                if (const auto* const camTarget = GetActiveCam().m_pCamTargetEntity) {
                    // Switch immediately if the target is behind the fixed camera
                    const CVector camTargetPos = camTarget->GetPosition();
                    const CVector fromFixedCam = camTargetPos - m_vecFixedModeSource;
                    const CVector fromCam      = camTargetPos - GetActiveCam().m_vecSource;
                    if (((fromCam.x * fromFixedCam.x) + (fromCam.z * fromFixedCam.z)) + (fromCam.y * fromFixedCam.y) < 0.f) {
                        bJumpCut = true;
                    }
                }
            }

            const bool bModesDiffer = gNewCamMode != GetActiveCam().m_nMode;
            bool       bSwitchNow   = false;
            if (bModesDiffer) {
                if (!m_bTransitionState) {
                    if (!bJumpCut) {
                        if (!m_bWaitForInterpolToFinish) {
                            StartTransition(gNewCamMode);
                        }
                        return;
                    }
                    bSwitchNow = true;
                } else {
                    bSwitchNow = bJumpCut;
                }
            }

            if (bSwitchNow) {
                if (!m_bPlayerIsInGarage || m_bJustCameOutOfGarage) {
                    SetCamDirectlyBehindPlayerIfNeeded({
                        MODE_FOLLOWPED, MODE_M16_1STPERSON, MODE_SNIPER, MODE_ROCKETLAUNCHER, MODE_ROCKETLAUNCHER_HS, MODE_CAMERA,
                        MODE_SYPHON, MODE_1STPERSON, MODE_SYPHON_CRIM_IN_FRONT, MODE_SPECIAL_FIXED_FOR_SYPHON
                    });
                }

                GetActiveCam().m_nMode = gNewCamMode;
                m_bJust_Switched       = true;
                CopyFixedModeDataToActiveCam(m_bLookingAtVector);
                CAM26("zoom.set.switch", "czBefore,czBase,newMode", m_fCarZoomSmoothed, m_fCarZoomBase, (float)gNewCamMode); // BOOTLOG26 (log only, pure reads)
                m_fCarZoomSmoothed    = m_fCarZoomBase;
                m_fPedZoomSmoothed    = m_fPedZoomBase;
                m_bTransitionState    = false;
                m_bDoingSpecialInterp = false;
                m_bStartInterScript   = false;
                GetActiveCam().m_bResetStatics = true;
                return;
            }

            // 0x52AEDC
            if (!m_bTransitionState || !bModesDiffer) {
                if (gNewCamMode == MODE_FIXED && m_pTargetEntity != GetActiveCam().m_pCamTargetEntity && m_bPlayerIsInGarage) {
                    if (m_bTransitionState) {
                        m_bDoingSpecialInterp = true;
                    }
                    StartTransition(MODE_FIXED);
                }
                return;
            }

            // The transition is in progress, and the new mode isn't the current one
            if (!m_bWaitForInterpolToFinish && m_bLookingAtPlayer) {
                const CVector toPlayer = FindPlayerPed()->GetPosition() - m_mCameraMatrix.GetPosition();
                if (m_pTargetEntity && m_pTargetEntity->GetIsTypePed() && toPlayer.Magnitude() > 17.5f) {
                    if (gNewCamMode == MODE_SYPHON || gNewCamMode == MODE_SYPHON_CRIM_IN_FRONT) {
                        m_bWaitForInterpolToFinish = true;
                    }
                }
            }
            if (m_bWaitForInterpolToFinish == true) {
                return;
            }
            m_bDoingSpecialInterp = true;
            StartTransition(gNewCamMode);
        } else {
            // 0x52B215 - Not looking at the player (scripted)
            bool bSwitchNow       = false;
            bool bUseWeaponCamMode = false;
            if (m_bEnable1rstPersonCamCntrlsScript == true || m_bAllow1rstPersonWeaponsCamera == true) {
                if (gNewCamMode == MODE_1STPERSON) {
                    if (GetActiveCam().m_nMode != MODE_1STPERSON) {
                        bSwitchNow = true;
                    }
                } else {
                    const auto weaponMode = static_cast<eCamMode>(m_PlayerWeaponMode.m_nMode);
                    if (notsa::contains({ MODE_SNIPER, MODE_1STPERSON, MODE_ROCKETLAUNCHER, MODE_ROCKETLAUNCHER_HS }, weaponMode)
                        && CPad::GetPad(0)->GetTarget()
                        && m_bAllow1rstPersonWeaponsCamera
                    ) {
                        bSwitchNow        = true;
                        bUseWeaponCamMode = true;
                    } else if (GetActiveCam().m_nMode != m_nModeToGoTo) {
                        m_bStartInterScript      = true;
                        m_nTypeOfSwitch          = eSwitchType::JUMPCUT;
                        CPad::GetPad(0)->bCamera = false;
                    }
                }
            }

            if (!m_bTransitionState) {
                if (m_bStartInterScript == true && m_nTypeOfSwitch == eSwitchType::INTERPOLATION) {
                    gNewCamMode = m_nModeToGoTo;
                    StartTransition(m_nModeToGoTo);
                    return;
                }
                if (!bSwitchNow && !(m_bStartInterScript == true && m_nTypeOfSwitch == eSwitchType::JUMPCUT)) {
                    return;
                }
            } else {
                if (m_bStartInterScript == true) {
                    if (m_nTypeOfSwitch == eSwitchType::INTERPOLATION) {
                        gNewCamMode           = m_nModeToGoTo;
                        m_bDoingSpecialInterp = true;
                        StartTransition(m_nModeToGoTo);
                        return;
                    }
                    if (!bSwitchNow && m_nTypeOfSwitch != eSwitchType::JUMPCUT) {
                        return;
                    }
                } else if (!bSwitchNow) {
                    return;
                }
            }

            m_bTransitionState    = false;
            m_bDoingSpecialInterp = false;
            if (m_bEnable1rstPersonCamCntrlsScript == true && gNewCamMode == MODE_1STPERSON) {
                GetActiveCam().m_nMode = gNewCamMode;
            } else if (bUseWeaponCamMode) {
                GetActiveCam().m_nMode = static_cast<eCamMode>(m_PlayerWeaponMode.m_nMode);
            } else {
                GetActiveCam().m_nMode = m_nModeToGoTo;
            }
            m_bJust_Switched               = true;
            GetActiveCam().m_bResetStatics = true;
            CopyFixedModeDataToActiveCam(m_bLookingAtVector);
            m_bJust_Switched   = true;
            CAM26("zoom.set.restore", "czBefore,czBase,newMode", m_fCarZoomSmoothed, m_fCarZoomBase, (float)GetActiveCam().m_nMode); // BOOTLOG26 (log only, pure reads)
            m_fCarZoomSmoothed = m_fCarZoomBase;
            m_fPedZoomSmoothed = m_fPedZoomBase;
        }
    }();

    // 0x52B4FB
    m_bStartInterScript = false;
    if (!GetActiveCam().m_pCamTargetEntity) {
        GetActiveCam().m_pCamTargetEntity = m_pTargetEntity;
        CEntity::RegisterReference(GetActiveCam().m_pCamTargetEntity);
    }

    // Hide the player in the first person modes
    const auto currentMode = GetActiveCam().m_nMode;
    if (currentMode == MODE_FLYBY
        || (m_pTargetEntity->GetIsTypePed() && notsa::contains({
            MODE_1STPERSON, MODE_SNIPER, MODE_M16_1STPERSON, MODE_CAMERA, MODE_HELICANNON_1STPERSON, MODE_ROCKETLAUNCHER, MODE_ROCKETLAUNCHER_HS
        }, currentMode))
    ) {
        if (FindPlayerPed()->GetIsVisible()) {
            FindPlayerPed()->SetIsVisible(false);
            if (auto* const hold = FindPlayerPed()->GetIntelligence()->GetTaskHold(false); hold && hold->m_pEntityToHold) {
                hold->m_pEntityToHold->SetIsVisible(false);
            }
        }
    } else {
        FindPlayerPed()->SetIsVisible(true);
    }

    if (GetActiveCam().m_nMode == MODE_FIXED) {
        FindPlayerPed()->SetIsVisible(gPlayerPedVisible);
    }

    bool bRestoredWithJumpCut = false;
    if (!bCinematicCamAllowed && m_nWhoIsInControlOfTheCamera == 2) {
        RestoreWithJumpCut();
        bRestoredWithJumpCut = true;
        m_bCamDirectlyBehind = true;
        if (auto* const player = FindPlayerPed()) {
            m_fPedOrientForBehindOrInFront = CGeneral::GetATanOfXY(player->GetForward().x, player->GetForward().y);
        }
    }

    CAM26("zoom.end", "carZoom,czs,czBase,czTotal,czScript,useScript,failCull,inGarage,tgtType,tgtModel,who,activeMode,lookPlayer,lookVec", // BOOTLOG26 (log only, pure reads)
        (float)m_nCarZoom, m_fCarZoomSmoothed, m_fCarZoomBase, m_fCarZoomTotal, m_fCarZoomValueScript, m_bUseScriptZoomValueCar ? 1.f : 0.f, m_bFailedCullZoneTestPreviously ? 1.f : 0.f, m_bPlayerIsInGarage ? 1.f : 0.f,
        (float)(m_pTargetEntity ? (int)m_pTargetEntity->GetType() : -1), (float)(m_pTargetEntity ? m_pTargetEntity->m_nModelIndex : -1), (float)m_nWhoIsInControlOfTheCamera, (float)GetActiveCam().m_nMode,
        m_bLookingAtPlayer ? 1.f : 0.f, m_bLookingAtVector ? 1.f : 0.f);
    CAM26("ctl.end", "activeIdx,initMode,finalMode,newMode,modeToGoTo,who,inGarage,garageSet,fixx,fixy,fixz,entModel,justSw", (float)m_nActiveCam, (float)initialMode, (float)GetActiveCam().m_nMode, (float)gNewCamMode, (float)m_nModeToGoTo, (float)m_nWhoIsInControlOfTheCamera, m_bPlayerIsInGarage ? 1.f : 0.f, m_bGarageFixedCamPositionSet ? 1.f : 0.f, m_vecFixedModeSource.x, m_vecFixedModeSource.y, m_vecFixedModeSource.z, (float)(m_pTargetEntity ? m_pTargetEntity->m_nModelIndex : -1), m_bJust_Switched ? 1.f : 0.f);
    // Play the "cam mode changed" sound
    const auto finalMode = GetActiveCam().m_nMode;
    if (initialMode != static_cast<int16>(finalMode) || bRestoredWithJumpCut || finalMode == MODE_FOLLOWPED || finalMode == MODE_CAM_ON_A_STRING) {
        if (CPad::GetPad(0)->sub_540530()
            && CReplay::Mode != MODE_PLAYBACK
            && (m_bLookingAtPlayer == true || m_nWhoIsInControlOfTheCamera == 2)
            && !m_bWideScreenOn
            && (m_nWhoIsInControlOfTheCamera != 2 || (gCamModeChangedByPlayer == true && CPad::GetPad(0)->DisablePlayerControls == 0))
        ) {
            AudioEngine.ReportFrontendAudioEvent(AE_FRONTEND_DISPLAY_INFO, 0.f, 1.f);
        }
    }
}

// 0x5B24A0
void CCamera::DeleteCutSceneCamDataMemory() {
    for (auto& splines : m_aPathArray) {
        delete splines.m_pArrPathData;
        splines.m_pArrPathData = nullptr;
    }
}

// 0x5B24D0
void CCamera::LoadPathSplines(FILE* file) {
    DeleteCutSceneCamDataMemory();

    int32  sectionIdx   = -1;
    bool   bExpectCount = true;
    int32  linesLeft    = 0;
    float* cursor       = nullptr;

    while (const char* line = CFileLoader::LoadLine(file)) {
        if (line[0] == '#' || line[0] == '\0') {
            continue;
        }

        if (linesLeft == 0) {
            if (bExpectCount) { // Start of a new section: a line containing the number of entries
                if (++sectionIdx > 3) {
                    return;
                }

                (void)sscanf(line, "%d", &linesLeft);

                // Sections 0 and 1 have 4 floats per line, 2 and 3 have 10
                const size_t numFloatsPerLine = (sectionIdx == 0 || sectionIdx == 1) ? 4 : 10;
                auto* const  data             = static_cast<float*>(operator new(linesLeft * numFloatsPerLine * sizeof(float) + sizeof(float)));
                m_aPathArray[sectionIdx].m_pArrPathData = data;
                data[0] = (float)linesLeft;
                cursor  = data + 1;

                bExpectCount = false;
            } else if (line[0] == ';') { // End of section marker
                bExpectCount = true;
            }
        } else {
            linesLeft--;

            char* ctx{};
            for (char* tok = strtok_s(const_cast<char*>(line), ", \t", &ctx); tok; tok = strtok_s(nullptr, ", \t", &ctx)) {
                *cursor++ = (float)atof(tok);
            }
        }
    }
}

// 0x50AB50
void CCamera::GetScreenRect(CRect* rect) const {
    rect->left  = 0.0f;
    rect->right = SCREEN_WIDTH;

    if (m_bWideScreenOn) {
        // exe: the reduction is multiplied by 0.01f (0x858C58), not divided by 100; `half * red * 0.01` stays in extended precision
        const x87d reduction = (x87d)(RsGlobal.maximumHeight / 2) * (x87d)m_fScreenReductionPercentage * (x87d)0.01f;
        rect->top    = (float)(reduction - (x87d)SCREEN_SCALE_Y(22.0f));
        rect->bottom = (float)(((x87d)SCREEN_HEIGHT - reduction) - (x87d)SCREEN_SCALE_Y(14.0f));
    } else {
        rect->top    = 0.0f;
        rect->bottom = SCREEN_HEIGHT;
    }
}

// 0x50CB60
void CCamera::SetCamCollisionVarDataSet(int32 index) {
    if (index == gCurCamColVars) {
        return;
    }

    gCurCamColVars = index;
    gCurDistForCam = 1.0f;
    gpCamColVars   = gCamColVars[index];
}

// 0x50CCA0
void CCamera::SetColVarsVehicle(eVehicleType vehicleType, int32 camVehicleZoom) {
    switch (vehicleType) {
        case VEHICLE_TYPE_AUTOMOBILE:
        case VEHICLE_TYPE_PLANE:
            SetCamCollisionVarDataSet(camVehicleZoom + 9);
            return;
        case VEHICLE_TYPE_MTRUCK:
            SetCamCollisionVarDataSet(camVehicleZoom + 12);
            return;
        case VEHICLE_TYPE_QUAD:
            SetCamCollisionVarDataSet(camVehicleZoom + 15);
            return;
        case VEHICLE_TYPE_HELI:
            SetCamCollisionVarDataSet(camVehicleZoom + 18);
            return;
        case VEHICLE_TYPE_BOAT:
            SetCamCollisionVarDataSet(camVehicleZoom + 21);
            return;
        case VEHICLE_TYPE_TRAIN:
            SetCamCollisionVarDataSet(camVehicleZoom + 24);
            return;
    }
}

// 0x515BC0
void CCamera::StartTransitionWhenNotFinishedInter(eCamMode newCamMode) {
    m_bDoingSpecialInterp = true;
    StartTransition(newCamMode);
}

// 0x515200
/**
 * @brief Initiates a camera transition to a new camera mode.
 * 
 * This function handles the transition between different camera modes, setting up all necessary parameters
 * for a smooth camera movement. It manages aspects such as:
 * - Camera rotation and positioning
 * - Transition timing and interpolation fractions
 * - Special handling for weapon modes
 * - Entity references and target updates
 * 
 * The transition process includes:
 * 1. Setting up default transition values
 * 2. Handling player rotation for weapon modes
 * 3. Setting up the new camera parameters
 * 4. Managing specific camera mode transitions
 * 5. Initializing transition state and interpolation values
 * 6. Storing starting speeds and final transition parameters
 * 
 * @param newCamMode The camera mode to transition to (type eCamMode)
 * 
 * @note This function is central to the game's camera system and affects how the camera behaves
 * when switching between different views (e.g., from following a ped to aiming a weapon).
 * 
 * @see eCamMode
 * @see CCam
 */
void CCamera::StartTransition(eCamMode newCamMode) {
    CAM26RA("trans.ra"); CAM26("trans", "newMode,activeIdx,activeMode", (float)newCamMode, (float)m_nActiveCam, (float)m_aCams[m_nActiveCam].m_nMode);
    CCam& activeCam             = m_aCams[m_nActiveCam];
    const auto activeCamMode    = activeCam.m_nMode;

    // Unused flag, not used in the game.
    // In GTA III/VC it was used for the Colt Python.
    m_bItsOkToLookJustAtThePlayer = false;

    // Default values
    m_bUseTransitionBeta          = false;
    m_fFractionInterToStopMoving  = 0.25f;
    m_fFractionInterToStopCatchUp = 0.75f;

    // Handle player rotation for weapon modes
    if (m_pTargetEntity && m_pTargetEntity->GetIsTypePed() && notsa::contains({ MODE_SNIPER, MODE_ROCKETLAUNCHER, MODE_ROCKETLAUNCHER_HS, MODE_M16_1STPERSON, MODE_SNIPER_RUNABOUT, MODE_ROCKETLAUNCHER_RUNABOUT, MODE_ROCKETLAUNCHER_RUNABOUT_HS, MODE_M16_1STPERSON_RUNABOUT, MODE_FIGHT_CAM_RUNABOUT, MODE_HELICANNON_1STPERSON, MODE_CAMERA, MODE_1STPERSON_RUNABOUT }, activeCamMode)) {
        // 0x5152A9: the result of `GetATanOfXY` stays unrounded on the x87 stack; `fsub [0x858FE4]` (pi/2) rounds it, `fst` + `fstp` store the same value twice
        const float angle                            = (float)(X87R(CGeneral::GetATanOfXYExt(activeCam.m_vecFront.x, activeCam.m_vecFront.y) - (double)HALF_PI));
        m_pTargetEntity->AsPed()->m_fCurrentRotation = angle;
        m_pTargetEntity->AsPed()->m_fAimingRotation  = angle;
    }

    // Setup new camera
    activeCam.m_vecCamFixedModeVector = m_vecFixedModeVector;
    CEntity::ChangeEntityReference(activeCam.m_pCamTargetEntity, m_pTargetEntity);

    activeCam.m_vecCamFixedModeSource   = m_vecFixedModeSource;
    activeCam.m_vecCamFixedModeUpOffSet = m_vecFixedModeUpOffSet;
    activeCam.m_bCamLookingAtVector     = m_bLookingAtVector;
    if (m_bItsOkToLookJustAtThePlayer) {
        activeCam.m_nMode = newCamMode;
    }

    // Handle specific camera mode transitions
    switch (newCamMode) {
    case MODE_BEHINDCAR:
    case MODE_BEHINDBOAT:
        activeCam.m_fBetaSpeed = 0.0f;
        break;
    case MODE_FOLLOWPED: {
        if (m_bJustCameOutOfGarage) {
            activeCam.m_fHorizontalAngle = (float)(X87R(CGeneral::GetATanOfXYExt(activeCam.m_vecFront.x, activeCam.m_vecFront.y) + (double)PI)); // 0x515463 (`fadd [0x858CB8]` on the unrounded result)
            activeCam.m_fTransitionBeta  = 0.0f;
        }

        m_bCamDirectlyInFront |= m_bTargetJustCameOffTrain;

        if (activeCamMode == MODE_CAM_ON_A_STRING) {
            m_bUseTransitionBeta        = true;
            // 0x5154CA: the atan result stays unrounded on the x87 stack. The original runs the inlined `LimitRadianAngle` + `fabs(...) <= pi/2` on a
            // freshly loaded constant 0.0 (0x858B50), NOT on the angle (`fld 0.0` sits on top of it), so the 235 degree branch (0x8631DC) is always taken.
            activeCam.m_fTransitionBeta = (float)(X87R(CGeneral::GetATanOfXYExt(activeCam.m_vecFront.x, activeCam.m_vecFront.y) + (double)std::bit_cast<float>(0x40833FAFu)));
        }
        break;
    }
    case MODE_SNIPER:
    case MODE_ROCKETLAUNCHER:
    case MODE_M16_1STPERSON:
    case MODE_SNIPER_RUNABOUT:
    case MODE_ROCKETLAUNCHER_RUNABOUT:
    case MODE_1STPERSON_RUNABOUT:
    case MODE_M16_1STPERSON_RUNABOUT:
    case MODE_FIGHT_CAM_RUNABOUT:
    case MODE_HELICANNON_1STPERSON:
    case MODE_CAMERA:
    case MODE_ROCKETLAUNCHER_HS:
    case MODE_ROCKETLAUNCHER_RUNABOUT_HS: {
        CEntity* vehicle             = FindPlayerVehicle();
        CMatrix* playerMat           = vehicle ? &vehicle->GetMatrix() : &FindPlayerPed()->GetMatrix();
        activeCam.m_fHorizontalAngle = (float)x87::atan2((double)playerMat->GetForward().x, (double)playerMat->GetForward().y); // 0x515417: inline `fld x; fld y; fpatan` (NOT `GetATanOfXY`)
        activeCam.m_fVerticalAngle   = 0.0f;
        break;
    }
    case MODE_CAM_ON_A_STRING: {
        if (m_bLookingAtPlayer && !m_bJustCameOutOfGarage) {
            m_bUseTransitionBeta = true;
            // 0x5155BC: both arms (`bl` = activeCamMode == MODE_FIXED) store the atan result as is (`fstp [cam + 0x210]`), no offset is added
            activeCam.m_fTransitionBeta = CGeneral::GetATanOfXY(activeCam.m_vecFront.x, activeCam.m_vecFront.y);
        }
        break;
    }
    case MODE_PED_DEAD_BABY:
        activeCam.m_fVerticalAngle = DegreesToRadians(15.0f);
        break;
    }

    // Backup horizontal angle before Init.
    const float horizAngle = activeCam.m_fHorizontalAngle;

    int targetCoorsDuration = 600; // Like android version instead bool.
    m_nTransitionDuration   = 1'350;

    // Switch active camera
    if (activeCamMode == MODE_FOLLOWPED && newCamMode == MODE_CAM_ON_A_STRING
        || activeCamMode == MODE_CAM_ON_A_STRING && newCamMode == MODE_FOLLOWPED) {
        activeCam.m_nMode = newCamMode;
    } else {
        activeCam.Init();
        activeCam.m_nMode            = newCamMode;
        activeCam.m_fHorizontalAngle = horizAngle;
    }

    [&]() -> const void {
        if (newCamMode == MODE_CAM_ON_A_STRING && notsa::contains({ MODE_SYPHON_CRIM_IN_FRONT, MODE_FOLLOWPED, MODE_SYPHON, MODE_SPECIAL_FIXED_FOR_SYPHON, MODE_AIMWEAPON }, activeCamMode)) {
            m_fFractionInterToStopMoving  = 0.1f;
            m_fFractionInterToStopCatchUp = 0.9f;
            m_nTransitionDuration         = 750;
            return;
        }

        switch (activeCamMode) {
        case MODE_SYPHON_CRIM_IN_FRONT:
            if (newCamMode == MODE_SYPHON) {
                m_nTransitionDuration = 1'800;
                return;
            }
            break;
        case MODE_SPECIAL_FIXED_FOR_SYPHON:
            m_fFractionInterToStopMoving  = 0.2f;  // dword_8CCCCC
            m_fFractionInterToStopCatchUp = 0.8f;  // *&dword_8CCCC8
            m_nTransitionDuration         = 1'000; // dword_8CCCC4
            return;
        case MODE_FIXED:
            m_fFractionInterToStopMoving  = 0.05f;
            m_fFractionInterToStopCatchUp = 0.95f;
            return;
        }

        if (m_bPlayerWasOnBike && newCamMode == MODE_FOLLOWPED) {
            if (activeCamMode == MODE_CAM_ON_A_STRING) {
                m_nTransitionDuration         = 800;
                m_fFractionInterToStopMoving  = 0.02f;
                m_fFractionInterToStopCatchUp = 0.98f;
                return;
            }
        } else {
            switch (newCamMode) {
            case MODE_CAM_ON_A_STRING:
            case MODE_BEHINDBOAT:
                if (notsa::contains({ MODE_SNIPER_RUNABOUT, MODE_ROCKETLAUNCHER_RUNABOUT, MODE_ROCKETLAUNCHER_RUNABOUT_HS, MODE_1STPERSON_RUNABOUT, MODE_M16_1STPERSON_RUNABOUT, MODE_FIGHT_CAM_RUNABOUT, MODE_CAMERA }, activeCamMode)) {
                    m_fFractionInterToStopMoving  = 0.0f;
                    m_fFractionInterToStopCatchUp = 1.0f;
                    m_nTransitionDuration         = 1;
                    return;
                }
                break;
            case MODE_AIMWEAPON:
                m_fFractionInterToStopMoving  = 0.0f; // dword_B70044 ?
                m_fFractionInterToStopCatchUp = 1.0f; // *&dword_8CCCC0
                m_nTransitionDuration         = 400;  // dword_8CCCBC
                targetCoorsDuration           = 350;
                return;
            }

            if (!notsa::contains({ MODE_FOLLOWPED, MODE_SYPHON_CRIM_IN_FRONT, MODE_SYPHON, MODE_SPECIAL_FIXED_FOR_SYPHON }, newCamMode)) {
                m_nTransitionDuration = 1'350;
                return;
            }
        }
        if (!notsa::contains({ MODE_SYPHON_CRIM_IN_FRONT, MODE_FOLLOWPED, MODE_SYPHON, MODE_AIMWEAPON }, activeCamMode)) {
            m_nTransitionDuration = 1'350;
            return;
        }
        m_fFractionInterToStopMoving  = 0.1f;
        m_fFractionInterToStopCatchUp = 0.9f;
        m_nTransitionDuration         = 350;
        targetCoorsDuration           = 350;
    }();

    // Initialize transition state
    m_bTransitionState       = true;
    m_nTimeTransitionStart   = CTimer::GetTimeInMS();
    m_bTransitionJUSTStarted = true;

    // Store starting interpolation values
    if (m_bDoingSpecialInterp) {
        m_vecStartingSourceForInterPol = m_vecSourceDuringInter;
        m_vecStartingTargetForInterPol = m_vecTargetDuringInter;
        m_vecStartingUpForInterPol     = m_vecUpDuringInter;
        m_fStartingAlphaForInterPol    = m_fAlphaDuringInterPol;
        m_fStartingBetaForInterPol     = m_fBetaDuringInterPol;
    } else {
        m_vecStartingSourceForInterPol = activeCam.m_vecSource;
        m_vecStartingTargetForInterPol = activeCam.m_vecTargetCoorsForFudgeInter;
        m_vecStartingUpForInterPol     = activeCam.m_vecUp;
        m_fStartingAlphaForInterPol    = activeCam.m_fTrueAlpha;
        m_fStartingBetaForInterPol     = activeCam.m_fTrueBeta;
    }

    // Update active camera parameters
    activeCam.m_bCamLookingAtVector     = m_bLookingAtVector;
    activeCam.m_vecCamFixedModeVector   = m_vecFixedModeVector;
    activeCam.m_vecCamFixedModeSource   = m_vecFixedModeSource;
    activeCam.m_vecCamFixedModeUpOffSet = m_vecFixedModeUpOffSet;
    activeCam.m_nMode                   = newCamMode;
    CEntity::ChangeEntityReference(activeCam.m_pCamTargetEntity, m_pTargetEntity);

    // Store starting speeds
    m_fStartingFOVForInterPol    = activeCam.m_fFOV;
    m_vecSourceSpeedAtStartInter = activeCam.m_vecSourceSpeedOverOneFrame;
    m_vecTargetSpeedAtStartInter = activeCam.m_vecTargetSpeedOverOneFrame;
    m_vecUpSpeedAtStartInter     = activeCam.m_vecUpOverOneFrame;
    m_fAlphaSpeedAtStartInter    = activeCam.m_fAlphaSpeedOverOneFrame;
    m_fBetaSpeedAtStartInter     = activeCam.m_fBetaSpeedOverOneFrame;
    m_fFOVSpeedAtStartInter      = activeCam.m_fFovSpeedOverOneFrame;

    // Setup final transition parameters
    if (m_bLookingAtPlayer) {
        m_fFractionInterToStopMovingTarget  = 0.0f;
        m_fFractionInterToStopCatchUpTarget = 1.0f;
        m_nTransitionDurationTargetCoors    = targetCoorsDuration;
    } else {
        if (m_bScriptParametersSetForInterp) {
            m_fFractionInterToStopMoving  = m_fScriptPercentageInterToStopMoving;
            m_fFractionInterToStopCatchUp = m_fScriptPercentageInterToCatchUp;
            m_nTransitionDuration         = m_nScriptTimeForInterpolation;
        }
        m_nTransitionDurationTargetCoors    = m_nTransitionDuration;
        m_fFractionInterToStopMovingTarget  = m_fFractionInterToStopMoving;
        m_fFractionInterToStopCatchUpTarget = m_fFractionInterToStopCatchUp;
    }
#ifdef NOTSA_STATEHASH
    { char b86[64]; std::snprintf(b86, sizeof b86, "newMode=%d lookingAtPlayer=%d", (int)newCamMode, (int)m_bLookingAtPlayer); Ct86Row(*this, "S", b86); } // BOOTLOG86 (log only, pure reads)
#endif
}

auto CCamera::GetFrustumPoints() -> std::array<CVector, 5> {
    CVector pts[5]{};

    // First, the corners
    const auto farPlane  = RwCameraGetFarClipPlane(m_pRwCamera);
    const auto farVWSize = CVector2D{ *RwCameraGetViewWindow(m_pRwCamera) } * farPlane;
    const auto corners   = CRect{ -farVWSize, farVWSize }.GetCorners3D(farPlane);

    // Copy it into pts
    rng::copy(corners, pts);

    // Last is the center point
    pts[4] = CVector{ 0.f, 0.f, 0.f };

    // Transform them to world space
    RwV3dTransformPoints(pts, pts, 5, GetRwMatrix());

    // top left, top right, bottom right, bottom left, center
    return std::to_array(pts);
}
