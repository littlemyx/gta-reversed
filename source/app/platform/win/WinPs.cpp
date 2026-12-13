#include "StdInc.h"

#ifdef NOTSA_STANDALONE_RUN
#include "standalone/Lockstep.h"
#endif
#include <platform/win/WinPlatform.h>
#include <platform/platform.h>
#ifndef NOTSA_PORTABLE
#include <ddraw.h>
#include <dsound.h>
#endif
#include "VideoMode.h"
#include "VideoModeSelectDialog.h"
#include "LoadingScreen.h"
#include "C_PcSave.h"
#include <windows.h>

#ifdef NOTSA_USE_SDL3
#include <SDL3/SDL.h>
#include "WindowedMode.hpp"
#endif
#include "winincl.h"
#ifndef NOTSA_PORTABLE
#include "intrin.h"
#else
#include "portable/app_platform.h"
#include "portable/app_window.h"
#ifdef NOTSA_STATEHASH
namespace notsa::rr { void BootLog189Write(const char* what, int a, int b, float f); } // BOOTLOG189 (log only)
#endif
#endif

//! Disable "This function was depracated"
//#pragma warning (disable : 28159 4996)

static inline char gCpuVendor[13] = "GTAReversed!"; // = "UnknownVendr";

#ifndef NOTSA_USE_SDL3 // For SDL we do a `new`
static NOTSA_GLOBAL(PsGlobal, 0xC8CF88, (psGlobalType), {});
#endif

// 0x7455E0 - Get available videomem
#ifndef NOTSA_PORTABLE // (portable: video memory is not queried, see psInitialize)
static HRESULT GetVideoMemInfo(LPDWORD total, LPDWORD available) {
	LPDIRECTDRAW7 dd;

    if (HRESULT hr = DirectDrawCreateEx(NULL, (LPVOID*)&dd, IID_IDirectDraw7, NULL); FAILED(hr)) {
        return hr;
    }

	DDSCAPS2 caps;
	ZeroMemory(&caps, sizeof(DDSCAPS2));
	caps.dwCaps = DDSCAPS_VIDEOMEMORY;
	HRESULT hr = dd->GetAvailableVidMem(&caps, total, available);
	dd->Release();

    return hr;
}

//! Check if D3D9 can be loaded (Originally this checked for versions 7 => 9, but GTA can only run with 9, so... :D
static BOOL CheckDirectX() {
    const auto hD3D9DLL = LoadLibrary("D3D9.DLL");
    if (hD3D9DLL == NULL) {
        return FALSE;
    }
    FreeLibrary(hD3D9DLL);
    return TRUE;
}
#endif // !NOTSA_PORTABLE

//! 0x745840 - Check if DirectSound can be loaded
static BOOL CheckDirectSound() {
#ifdef NOTSA_PORTABLE
    notsa::portable::Unsupported("sound hardware probe (DirectSound); a sound device is assumed, the OpenAL backend reports it if opening the device fails"); // W-A12
    return TRUE;
#else
    LPDIRECTSOUND ds;

    if (FAILED(DirectSoundCreate(NULL, &ds, NULL))) {
        return FALSE;
    }

    DSCAPS  caps{ sizeof(DSCAPS) };
    HRESULT hr = ds->GetCaps(&caps);

    ds->Release();

    return SUCCEEDED(hr);
#endif
}

// 0x7465B0
static void InitialiseLanguage() {
    // TODO: Use `GetLocaleInfoEx`
#ifdef NOTSA_PORTABLE
    const auto langIds        = notsa::portable::GetLangIds(); // SDL preferred locale -> Win32 primary language id
    const auto sysDefaultLCID = langIds.sys;
    const auto usrDefaultLCID = langIds.usr;
    const auto kbLayoutLCID   = langIds.kb;
#else
    const auto sysDefaultLCID = PRIMARYLANGID(GetSystemDefaultLCID());
	const auto usrDefaultLCID = PRIMARYLANGID(GetUserDefaultLCID());
    const auto kbLayoutLCID   = PRIMARYLANGID(LOWORD(GetKeyboardLayout(0)));
#endif

	FrontEndMenuManager.m_nTitleLanguage = sysDefaultLCID;

    FrontEndMenuManager.m_nTextLanguage = (int32)[&] {
	    switch (kbLayoutLCID) {
		case LANG_GERMAN:  return eLanguage::GERMAN;
		case LANG_SPANISH: return eLanguage::SPANISH;
		case LANG_FRENCH:  return eLanguage::FRENCH;
		case LANG_ITALIAN: return eLanguage::ITALIAN;
		default:           return eLanguage::AMERICAN;
	    }
    }();

    FrontEndMenuManager.m_nPrefsLanguage = [&] {
        switch (usrDefaultLCID) {
        case LANG_SPANISH: return eLanguage::SPANISH;
        default:           return eLanguage::AMERICAN;
        }
    }();

    // Reload text
	TheText.Unload(false);
	TheText.Load(false);
}

// 0x747420
RwBool psInitialize() {
#ifndef NOTSA_PORTABLE // (portable: high-DPI is a window property in SDL3)
    SetProcessDPIAware();
#endif
#ifdef NOTSA_USE_SDL3
    auto ps = new psGlobalType;
#else
    auto ps = &PsGlobal;
#endif

    RsGlobal.ps = ps;

    ps->lastMousePos.y = 0.f;
    ps->lastMousePos.x = 0.f;
    ps->fullScreen    = FALSE;
    ps->diInterface   = NULL;
    ps->diMouse       = NULL;
    ps->diDevice1     = NULL;
    ps->diDevice2     = NULL;
    
    CFileMgr::Initialise();
    const auto usrdir = InitUserDirectories();
    s_PcSaveHelper.SetSaveDirectory(usrdir);

    gGameState = GAME_STATE_INITIAL;

#ifndef NOTSA_PORTABLE // (portable: no cpuid on arm64, gCpuVendor keeps its placeholder; W-A10)
    int regs[4]{};
    __cpuid(regs, 0); // EAX=0: Highest Function Parameter and Manufacturer ID
    std::memcpy(gCpuVendor, &regs[1], 4);
    std::memcpy(gCpuVendor + 4, &regs[3], 4);
    std::memcpy(gCpuVendor + 8, &regs[2], 4);
    gCpuVendor[12] = '\0';
#endif
    NOTSA_LOG_DEBUG("CPU vendor: {}", gCpuVendor);

    // Figure out Windows version (TODO: Use `IsWindowsVersion*` from VersionHelpers.h instead)
#ifdef NOTSA_PORTABLE
    s_OSStatus.OSVer = WinVer::WIN_VISTA_OR_LATER; // W-A10: there is no Windows version; "modern" is the only value that disables the Win9x/NT special cases
#else
    s_OSStatus.OSVer = [&] {
        OSVERSIONINFO verInfo{ sizeof(OSVERSIONINFO) };	
	    GetVersionEx(&verInfo);

        if (verInfo.dwPlatformId == VER_PLATFORM_WIN32_NT) {
            switch (const auto mv = verInfo.dwMajorVersion) {
            case 4:  return WinVer::WIN_NT;
            case 5:  return WinVer::WIN_2000_XP_2003;
            case 6:  return WinVer::WIN_VISTA_OR_LATER;
            default: return mv < 4 ? WinVer::WIN_NT : WinVer::WIN_VISTA_OR_LATER;
            }
        } else if (verInfo.dwPlatformId == VER_PLATFORM_WIN32_WINDOWS) {
            return verInfo.dwMajorVersion > 4 || verInfo.dwMajorVersion == 4 && verInfo.dwMinorVersion != 0
                ? WinVer::WIN_98
                : WinVer::WIN_95;
        }
        NOTSA_UNREACHABLE(); // If this is reached the game wouldn't run anyways, so might as well just crash it.
        return WinVer::WIN_98; // run build: NOTSA_UNREACHABLE only logs and returns (C4715); dead code where it is __assume(false)
    }();
#endif

#ifndef NOTSA_PORTABLE // (portable: OSVer is never WIN_95 and there is no DirectX to check for)
    if (s_OSStatus.OSVer == WinVer::WIN_95) {
        MessageBoxW(
            NULL,
            (LPCWSTR)TheText.Get("WIN_95"),	 // Grand Theft Auto San Andreas cannot run on Windows 95
            (LPCWSTR)TheText.Get("WIN_TTL"), // Grand Theft Auto San Andreas
            MB_OK
        );

        return FALSE;
    }

    // Originally figured out available dx version and only allowed dx9, but we've simplified it.
    if (!CheckDirectX()) {
        MessageBoxW(
            NULL,
            (LPCWSTR)TheText.Get("WIN_DX"),	 // Grand Theft Auto San Andreas requires at least DirectX version 8.1
            (LPCWSTR)TheText.Get("WIN_TTL"), // Grand Theft Auto San Andreas
            MB_OK
        );
        return FALSE;
    }
#endif

    // CheckDirectX() Checks for Dx9 only, so use that
    s_OSStatus.DxVer = 0x900;

    if (!CheckDirectSound()) {
#ifdef NOTSA_PORTABLE
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "Grand Theft Auto San Andreas", "Grand Theft Auto San Andreas requires a sound card", nullptr); // (the GXT strings are UTF-16)
#else
        MessageBoxW(
            NULL,
            (LPCWSTR)TheText.Get("WIN_NSC"), // Grand Theft Auto San Andreas requires a sound card (I guess?)
            (LPCWSTR)TheText.Get("WIN_TTL"), // Grand Theft Auto San Andreas
            MB_ICONEXCLAMATION
        );
#endif
        return FALSE;
    }

#ifdef NOTSA_PORTABLE
    {
        size_t total{}, avail{};
        notsa::portable::QueryPhysMemory(total, avail);
        s_OSStatus.RAM.TotalPhys    = total;
        s_OSStatus.RAM.AvailPhys    = avail;
        s_OSStatus.RAM.TotalVirtual = total; // W-A9: no separate virtual figure (the 32-bit address space limit of the original does not apply)
        s_OSStatus.RAM.AvailVirtual = avail;
    }
    notsa::portable::Unsupported("video memory query (DirectDraw GetAvailableVidMem; unified memory on Apple Silicon)"); // W-A9
    s_OSStatus.VRAM.Total = s_OSStatus.VRAM.Avail = s_OSStatus.RAM.TotalPhys; // unified memory (VideoMode.cpp compares Avail against a size_t expression: 0 only worked through unsigned wrap)
#else
    MEMORYSTATUS memstat{ sizeof(MEMORYSTATUS) };
    GlobalMemoryStatus(&memstat); // TODO: `GlobalMemoryStatusEx`
    s_OSStatus.RAM.TotalPhys    = memstat.dwTotalPhys;
    s_OSStatus.RAM.AvailPhys    = memstat.dwAvailPhys;
    s_OSStatus.RAM.TotalVirtual = memstat.dwTotalVirtual;
    s_OSStatus.RAM.AvailVirtual = memstat.dwAvailVirtual;

    VERIFY(SUCCEEDED(GetVideoMemInfo(&s_OSStatus.VRAM.Total, &s_OSStatus.VRAM.Avail)));
    VERIFY(SUCCEEDED(CoInitialize(NULL)));
#endif

    // Load setting only after everything was checked - TODO: Move this out from here, it's not platform specific
    FrontEndMenuManager.LoadSettings();

    return TRUE;
}

// 0x7458A0
void psTerminate() {
#ifdef NOTSA_USE_SDL3
    delete RsGlobal.ps;
#endif
}

// 0x7451B0
void psWindowSetText(const char* str) {
#ifdef NOTSA_PORTABLE
    SDL_SetWindowTitle(PSGLOBAL(sdlWindow), str);
#else
    SetWindowTextA(PSGLOBAL(window), str);
#endif
}

// 0x7451D0
void psErrorMessage(const char* str) {
#ifdef NOTSA_PORTABLE
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, RsGlobal.appName, str, PSGLOBAL(sdlWindow));
#else
    MessageBoxA(nullptr, str, RsGlobal.appName, MB_ICONERROR | MB_TASKMODAL | MB_TOPMOST);
#endif
}

// 0x7451F0
void psWarningMessage(const char* str) {
#ifdef NOTSA_PORTABLE
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, RsGlobal.appName, str, PSGLOBAL(sdlWindow));
#else
    MessageBoxA(nullptr, str, RsGlobal.appName, MB_ICONWARNING | MB_TASKMODAL | MB_TOPMOST);
#endif
}

// 0x745210
bool psCameraBeginUpdate(RwCamera* camera) {
    if (RwCameraBeginUpdate(Scene.m_pRwCamera)) {
        return true;
    }
    RsEventHandler(rsACTIVATE, nullptr);
    return false;
}

// 0x745240
RwCamera* psCameraShowRaster(RwCamera* camera) {
    // Mobile anyway flags = 0x0
    const auto flags = FrontEndMenuManager.m_bPrefsFrameLimiter || CLoadingScreen::IsActive() ? rwRASTERFLIPWAITVSYNC : rwRASTERFLIPDONTWAIT;
#ifdef NOTSA_PORTABLE
    // MAC-W2: SDL3's vsync swap waits for a display link tick without a timeout (hangs when the display sleeps / the window is not on screen): bounded wait + timed limiter
    return RwCameraShowRaster(camera, PSGLOBAL(window), notsa::portable::PresentPace(flags));
#endif
    return RwCameraShowRaster(camera, PSGLOBAL(window), flags);
}

// 0x745270
uint32 psTimer() {
#ifdef NOTSA_STANDALONE_RUN
    if (uint32 v; notsa::lockstep::PsTimer(v)) { return v; } // REPLAY-DIFF pin bit 4
#endif
    return OS_TimeMS();
}

// 0x7452B0
RwImage* psGrabScreen(RwCamera* camera) {
#ifdef NOTSA_PORTABLE
    // W-A11: D3D9 front buffer read-back has no GL3 equivalent yet; callers (JPegCompressScreen) dereference the result, so it is a black image, not nullptr
    return notsa::portable::GrabScreenBlank(camera);
#else
    auto* device = static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice());
    assert(device);

    D3DDISPLAYMODE displayMode{};
    VERIFY(SUCCEEDED(device->GetDisplayMode(0, &displayMode)));

    IDirect3DSurface9* surface = nullptr;
    VERIFY(SUCCEEDED(device->CreateOffscreenPlainSurface(displayMode.Width, displayMode.Height, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &surface, nullptr)));
    VERIFY(SUCCEEDED(device->GetFrontBufferData(0, surface)));

    D3DLOCKED_RECT lockedRect{};
#ifndef FIX_BUGS
    // It's not needed as ClientToScreen func works with fullscreen mode.
    if (PSGLOBAL(fullScreen)) { // todo: Doesn't work properly with III.VC.SA.WindowedMode.asi
        VERIFY(SUCCEEDED(surface->LockRect(&lockedRect, nullptr, D3DLOCK_READONLY)));
    } else {
#endif
        RECT rect;
#ifdef FIX_BUGS
        // SA code gets the whole window of the game, which includes the titlebar etc.
        //
        // BUG: There should be bugs for older versions of Windows IIRC.
        // One example would be Vista version of the func doesn't count Aero effects of windows.
        //
        // TODO: Test with dual monitors etc.

        GetClientRect(PSGLOBAL(window), &rect);

        // GetClientRect returns relative positions unlike GetWindowRect.
        // i.e. will return { 0, 0, width, height }.
        ClientToScreen(PSGLOBAL(window), (POINT*)(&rect)); // kinda hacky but should work.
        rect.right += rect.left;
        rect.bottom += rect.top;
#else
        GetWindowRect(PSGLOBAL(window), &rect);
#endif
        displayMode.Height = rect.bottom - rect.top;
        displayMode.Width = rect.right - rect.left;
        VERIFY(SUCCEEDED(surface->LockRect(&lockedRect, &rect, D3DLOCK_READONLY)));
#ifndef FIX_BUGS
    }
#endif

    RwImage* image = RwImageCreate(int32(displayMode.Width), int32(displayMode.Height), 32);
    if (image) {
        RwImageAllocatePixels(image);

        auto* pixels = (RwRGBA*)RwImageGetPixels(image);
        auto* imagePixels = (uint8*)lockedRect.pBits;
        assert(pixels && imagePixels);

        for (auto h = 0u; h < displayMode.Height; h++) {
            for (auto w = 0u; w < displayMode.Width; w++) {
                pixels->red   = imagePixels[sizeof(RwRGBA) * w + 2];
                pixels->green = imagePixels[sizeof(RwRGBA) * w + 1];
                pixels->blue  = imagePixels[sizeof(RwRGBA) * w + 0];
                pixels->alpha = 255;
                pixels++;
            }
            imagePixels += lockedRect.Pitch;
        }
    }

    { // FIX_BUGS
        surface->UnlockRect();
        surface->Release();
        delete surface;
    }

    return image;
#endif
}

// 0x7453E0
void psMouseSetVisibility(bool visible) {
#ifdef NOTSA_PORTABLE
    if (visible) { SDL_ShowCursor(); } else { SDL_HideCursor(); }
#else
    ::ShowCursor(visible);
#endif
}

// 0x7453F0
void psMouseSetPos(RwV2d* pos) {
#ifndef NOTSA_PORTABLE
#ifdef NOTSA_STANDALONE_RUN
    // NOTSA_STANDALONE_WINDOWED_OFFSCREEN=1 (headless runs, engine.cpp WindowedEmuPlaceWindow): the window is off the desktop, so SetCursorPos would only drag the user's cursor to the screen edge
    // and the WM_MOUSEMOVE would not reach the game. Store what that message stores instead (__MainWndProc WM_MOUSEMOVE 0x748323: m_nMousePosWinX/Y = client coordinates)
    static const bool s_Offscreen = std::getenv("NOTSA_STANDALONE_WINDOWED_OFFSCREEN") != nullptr && std::getenv("NOTSA_STANDALONE_WINDOWED_OFFSCREEN")[0] == '1';
    if (s_Offscreen) {
        FrontEndMenuManager.m_nMousePosWinX = NOTSA_FTOL(int32, pos->x);
        FrontEndMenuManager.m_nMousePosWinY = NOTSA_FTOL(int32, pos->y);
    } else
#endif
    {
        POINT point = { .x = LONG(pos->x), .y = LONG(pos->y) };
        ::ClientToScreen(PSGLOBAL(window), &point);
        ::SetCursorPos(point.x, point.y);
    }
#endif
#ifdef NOTSA_USE_SDL3
    // The exe's SetCursorPos produces a WM_MOUSEMOVE (__MainWndProc WM_MOUSEMOVE 0x748323: m_nMousePosWinX/Y = lParam), which is how CentreMousePointer centred the menu cursor.
    // The SDL mouse is in relative mode (UIRenderer.cpp, PLAYTEST-1 U3): it ignores the Windows cursor and queues nothing for the warp, so do both parts by hand.
    if (PSGLOBAL(sdlWindow)) {
#ifdef NOTSA_PORTABLE
        SDL_WarpMouseInWindow(PSGLOBAL(sdlWindow), notsa::portable::MouseFromGame(pos->x), notsa::portable::MouseFromGame(pos->y)); // game pixels -> window points
#else
        SDL_WarpMouseInWindow(PSGLOBAL(sdlWindow), pos->x, pos->y);
#endif
    }
    FrontEndMenuManager.m_nMousePosWinX = NOTSA_FTOL(int32, pos->x);
    FrontEndMenuManager.m_nMousePosWinY = NOTSA_FTOL(int32, pos->y);
#endif
    PSGLOBAL(lastMousePos) = *pos;
}

// 0x745470
char* psPathnameCreate(const char* buffer) {
    const auto pathSize = std::strlen(buffer) + 1u;
    auto path = (char*)CMemoryMgr::Malloc(pathSize);
    if (path) {
        strcpy_s(path, pathSize, buffer);

        while (auto ch = std::strchr(path, '/')) {
            *ch = psPathGetSeparator();
        }
    }

    return path;
}

// 0x7454E0
void psPathnameDestroy(char* buffer) {
    if (buffer) {
        RwFree(buffer);
    }
}

// 0x745500
char psPathGetSeparator() {
    return '\\';
}

// 0x745520
bool psInstallFileSystem() {
    return true;
}

// 0x745530
bool psNativeTextureSupport() {
    return RwD3D9DeviceSupportsDXTTexture();
}

// 0x745540
RsEventStatus psDebugMessageHandler(RsEvent event, void* param) {
    if (rsINITDEBUG == event) {
        RwDebugSetHandler(psDebugMessageHandler);
#if defined(DEBUG) && defined(RWTRACE)
        RwDebugSetTraceState(true);
#else
        RwDebugSetTraceState(false);
#endif
    }

    return rsEVENTNOTPROCESSED;
}

// 0x7458B0
bool psAlwaysOnTop(bool alwaysOnTop) {
#ifdef NOTSA_PORTABLE
    return SDL_SetWindowAlwaysOnTop(PSGLOBAL(sdlWindow), alwaysOnTop);
#else
    const auto hwnd = PSGLOBAL(window);

    RECT winRect;
    VERIFY(GetWindowRect(hwnd, &winRect));

    return SetWindowPos(
        hwnd,
        alwaysOnTop ? HWND_TOPMOST : HWND_NOTOPMOST,
        winRect.left,                 winRect.top,
        winRect.right - winRect.left, winRect.bottom - winRect.top,
        NULL
    );
#endif
}

// NOTSA
static auto GetNativeResolutionOfCurrentSubsystem() {
#ifdef NOTSA_PORTABLE
    return notsa::portable::GetNativeResolution(); // SDL desktop mode of the primary display
#else
#ifdef USE_D3D9
    const auto d3d = Direct3DCreate9(D3D_SDK_VERSION);
#else
    const auto d3d = Direct3DCreate8(D3D_SDK_VERSION);
#endif
    const notsa::ScopeGuard released3d{[d3d] { d3d->Release(); }};
    assert(d3d != NULL);

    D3DDISPLAYMODE nativeRes;
    d3d->GetAdapterDisplayMode(RwEngineGetCurrentSubSystem(), &nativeRes);

    NOTSA_LOG_DEBUG("Got native resolution from RW subsystem ({}): {} x {}", RwEngineGetCurrentSubSystem(), nativeRes.Width, nativeRes.Height);

    return std::make_pair(nativeRes.Width, nativeRes.Height);
#endif
}

static BOOL CheckDefaultVideoModeSupported() {
#ifdef NOTSA_STANDALONE_RUN
    // NOTSA: explicit override of the default mode (only reached when the settings file holds no usable mode): NOTSA_STANDALONE_VIDEOMODE=<index>
    if (const char* ov = std::getenv("NOTSA_STANDALONE_VIDEOMODE")) {
        const auto vm = std::atoi(ov);
        if (vm >= 0 && vm < RwEngineGetNumVideoModes()) {
            NOTSA_LOG_DEBUG("NOTSA_STANDALONE_VIDEOMODE: using mode {}", vm);
            GcurSelVM = vm;
            return TRUE;
        }
        NOTSA_LOG_DEBUG("NOTSA_STANDALONE_VIDEOMODE={} is not a valid video mode index (0..{}): ignored", ov, RwEngineGetNumVideoModes() - 1);
    }
#endif

    // IMPROVEMENT/FIX_BUGS: The game will now default to native adapter
    // resolution instead of 800x600.

    const auto SearchVideoMode = [](int32 width, int32 height) {
        for (auto i = 0; i < RwEngineGetNumVideoModes(); i++) {
            RwVideoMode vmi;
            RwEngineGetVideoModeInfo(&vmi, i);
            if (vmi.width == width && vmi.height == height && vmi.depth == 32 && (vmi.flags & rwVIDEOMODEEXCLUSIVE)) {
                return i;
            }
        }
        return -1;
    };

    if (notsa::IsFixBugs()) {
        const auto&& [w, h] = GetNativeResolutionOfCurrentSubsystem();
        if (const auto vm = SearchVideoMode(w, h); vm != -1) {
            GcurSelVM = vm;
            return TRUE;
        }
        /* fallthrough if native res is not supported! */
    }

    if (const auto vm = SearchVideoMode(800, 600); vm != -1) {
        GcurSelVM = vm;
        return TRUE;
    }

#ifdef NOTSA_STANDALONE_RUN
    // Standalone on hosts without a 800x600 display mode (Wine on macOS lists only the scaled native modes): take the smallest 32 bit exclusive
    // mode with width >= 800 (override: NOTSA_STANDALONE_VIDEOMODE=<index>, checked first, see the top of this function)
    {
        int32 best = -1;
        RwUInt32 bestArea = ~0u;
        for (auto i = 0; i < RwEngineGetNumVideoModes(); i++) {
            RwVideoMode vmi;
            RwEngineGetVideoModeInfo(&vmi, i);
            if (vmi.width >= 800 && vmi.height >= 600 && vmi.depth == 32 && (vmi.flags & rwVIDEOMODEEXCLUSIVE) && RwUInt32(vmi.width * vmi.height) < bestArea) {
                best     = i;
                bestArea = vmi.width * vmi.height;
            }
        }
        if (best != -1) {
            NOTSA_LOG_DEBUG("No 800x600x32 video mode: using mode {}", best);
            GcurSelVM = best;
            return TRUE;
        }
    }
#endif
#ifdef NOTSA_PORTABLE
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "GTA: San Andreas", "Cannot find 800x600x32 video mode", PSGLOBAL(sdlWindow));
#else
    MessageBox(NULL, "Cannot find 800x600x32 video mode", "GTA: San Andreas", IDOK);
#endif
    return FALSE;
}

// 0x7460A0
static RwUInt32 GetBestRefreshRate(RwUInt32 width, RwUInt32 height, RwUInt32 depth) {
#ifdef NOTSA_PORTABLE
    return notsa::portable::GetBestRefreshRate(width, height); // SDL fullscreen modes of the primary display (depth is not part of an SDL mode)
#else
#ifdef USE_D3D9
    const auto d3d = Direct3DCreate9(D3D_SDK_VERSION);
#else
    const auto d3d = Direct3DCreate8(D3D_SDK_VERSION);
#endif
    const notsa::ScopeGuard released3d{ [d3d] { d3d->Release(); } };

    assert(d3d != NULL);

    RwUInt32 refreshRate = UINT_MAX;

    const auto format = depth == 32
        ? D3DFMT_X8R8G8B8
        : depth == 24
            ? D3DFMT_R8G8B8
            : D3DFMT_R5G6B5;
    
#ifdef USE_D3D9
    for (auto i = d3d->GetAdapterModeCount(GcurSelSS, format); i-- > 0;) {
#else
    for (auto i = d3d->GetAdapterModeCount(GcurSel); i-- > 0;) {
#endif
        D3DDISPLAYMODE mode;

#ifdef USE_D3D9
        d3d->EnumAdapterModes(GcurSelSS, format, i, &mode);
#else
        d3d->EnumAdapterModes(GcurSel, i, &mode);
#endif

        if (mode.Width != width || mode.Height != height || mode.Format != format) {
            continue;
        }

        if (mode.RefreshRate == 0) {
            return 0;
        }

        if (mode.RefreshRate < refreshRate && mode.RefreshRate >= 60) {
            refreshRate = mode.RefreshRate;
        }
    }

    return refreshRate;
#endif
}

// 0x746190
bool psSelectDevice() {
    [[maybe_unused]] const auto wnd  = PSGLOBAL(window);
    [[maybe_unused]] const auto inst = PSGLOBAL(instance);

    if (!UseDefaultVM) {
        GnumSubSystems = RwEngineGetNumSubSystems();
        if (!GnumSubSystems) {
            NOTSA_LOG_DEBUG("No SubSystems to select from!");
            return FALSE;
        }

        /* Just to be sure ... */
        GnumSubSystems = std::min(MAX_SUBSYSTEMS, GnumSubSystems);

        /* Get the names of all the sub systems */
        for (auto i = 0; i < GnumSubSystems; i++) {
            RwEngineGetSubSystemInfo(&GsubSysInfo[i], i);
        }

        /* Get the default selection */
        GcurSelSS = RwEngineGetCurrentSubSystem();
    }

    MultipleSubSystems = GnumSubSystems > 1;

    // Select video mode to use
    if (MultipleSubSystems && !UseDefaultVM) {
#ifdef NOTSA_STANDALONE_RUN
        // NOTSA: the standalone exe has no IDD_DIALOG1 resource (the original exe's one is not part of our image), so DialogBoxParam fails with -1,
        // which is non-zero and used to leave GcurSelVM = -1 -> "Failed: RwEngineSetVideoMode(-1)" on every host that reports more than one
        // display adapter (e.g. Wine on macOS with an external monitor, a PC with two monitors). Skip the dialog: keep the default sub system
        // (adapter 0, the primary display) and pick the video mode with the same default search the single sub system case uses (below).
        NOTSA_LOG_DEBUG("{} sub systems: no video mode dialog in the standalone exe, using sub system {}", GnumSubSystems, GcurSelSS);
#else
        if (!CreateVidModeSelectDialog(inst, wnd)) {
            return FALSE; // User failed to select video mode
        }
#endif
    }

    // Set selected subsystem
    if (!RwEngineSetSubSystem(GcurSelSS)) {
        NOTSA_LOG_DEBUG("Failed: RwEngineSetSubSystem({})", GcurSelSS);
        return FALSE;
    }

    NOTSA_LOG_DEBUG("GcurSelSS={}", GcurSelSS);
    NOTSA_LOG_DEBUG("UseDefaultVM={} MultipleSubSystems={} IsVMNotSelected={} DisplayVideoMode={} PrefsVideoMode={}", (int)UseDefaultVM, (int)MultipleSubSystems, (int)IsVMNotSelected, FrontEndMenuManager.m_nDisplayVideoMode, FrontEndMenuManager.m_nPrefsVideoMode);

#ifdef NOTSA_STANDALONE_RUN
    // NOTSA: NOTSA_STANDALONE_WINDOWED=<W>x<H> (engine.cpp): the synthetic WxH mode (a window, no desktop mode change) wins over the saved / default / searched mode
    if (const auto wvm = NotsaRwWindowedVideoMode(); wvm >= 0) {
        GcurSelVM = wvm;
        NOTSA_LOG_DEBUG("NOTSA_STANDALONE_WINDOWED: using video mode {}", wvm);
    } else if (!UseDefaultVM) { // NOTSA: also with several sub systems (no dialog selected a mode), see above
#else
    if (!UseDefaultVM && !MultipleSubSystems) {
#endif
        const auto vmDisplay = FrontEndMenuManager.m_nDisplayVideoMode;
        if (!vmDisplay || !GetVideoModeList()[vmDisplay]) {
            if (IsVMNotSelected && !CheckDefaultVideoModeSupported()) {
                return FALSE;
            }
        } else {
            GcurSelVM = FrontEndMenuManager.m_nPrefsVideoMode = vmDisplay;
        }
    }

    FrontEndMenuManager.m_nCurrentScreenItem = 0;

    // Set selected videomode
    if (!RwEngineSetVideoMode(GcurSelVM)) {
        NOTSA_LOG_DEBUG("Failed: RwEngineSetVideoMode({})", GcurSelVM);
        return FALSE;
    }

    NOTSA_LOG_DEBUG("GcurSelVM={}", GcurSelVM);

    RwVideoMode vmi;
    RwEngineGetVideoModeInfo(&vmi, GcurSelVM);

#ifdef NOTSA_USE_SDL3
#ifdef NOTSA_PORTABLE
    SDL_SetWindowSize(PSGLOBAL(sdlWindow), notsa::portable::PointsFromPixels((int)vmi.width), notsa::portable::PointsFromPixels((int)vmi.height)); // video modes are in drawable pixels, SDL sizes in points
#else
    SDL_SetWindowSize(PSGLOBAL(sdlWindow), (int)(vmi.width), (int)(vmi.height));
#endif
#endif

    if (vmi.flags & rwVIDEOMODEEXCLUSIVE) {
        if (const auto rr = GetBestRefreshRate(vmi.width, vmi.height, vmi.depth); rr != -1) {
            NOTSA_LOG_DEBUG("Refresh Rate: {} Hz", rr);
            RwD3D9EngineSetRefreshRate(rr);
        }

        RsGlobal.maximumHeight = vmi.height;
        RsGlobal.maximumWidth  = vmi.width;
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog189Write("WinPs", (int)RsGlobal.maximumWidth, (int)RsGlobal.maximumHeight, 0.f); // BOOTLOG189 (log only)
#endif
        PSGLOBAL(fullScreen)   = true;
    }

    RwD3D9EngineSetMultiSamplingLevels(FrontEndMenuManager.m_nPrefsAntialiasing);

    return TRUE;
}

void WinPsInjectHooks() {
    RH_ScopedCategory("Win");
    RH_ScopedNamespaceName("Ps");

    RH_ScopedGlobalInstall(psInitialize, 0x747420, { .Locked = true }); // Locked because of SDL3 stuff
    RH_ScopedGlobalInstall(psTerminate, 0x7458A0, { .Locked = true }); // -||-
    RH_ScopedGlobalInstall(psWindowSetText, 0x7451B0);
    RH_ScopedGlobalInstall(psErrorMessage, 0x7451D0);
    RH_ScopedGlobalInstall(psWarningMessage, 0x7451F0);
    RH_ScopedGlobalInstall(psCameraBeginUpdate, 0x745210);
    RH_ScopedGlobalInstall(psCameraShowRaster, 0x745240);
    RH_ScopedGlobalInstall(psTimer, 0x745270);
    RH_ScopedGlobalInstall(psGrabScreen, 0x7452B0);
    RH_ScopedGlobalInstall(psMouseSetVisibility, 0x7453E0);
    RH_ScopedGlobalInstall(psMouseSetPos, 0x7453F0);
    RH_ScopedGlobalInstall(psPathnameCreate, 0x745470);
    RH_ScopedGlobalInstall(psPathnameDestroy, 0x7454E0);
    RH_ScopedGlobalInstall(psPathGetSeparator, 0x745500);
    RH_ScopedGlobalInstall(psInstallFileSystem, 0x745520);
    RH_ScopedGlobalInstall(psNativeTextureSupport, 0x745530);
    RH_ScopedGlobalInstall(psDebugMessageHandler, 0x745540);
    RH_ScopedGlobalInstall(psAlwaysOnTop, 0x7458B0);
    RH_ScopedGlobalInstall(psSelectDevice, 0x746190);

    RH_ScopedGlobalInstall(InitialiseLanguage, 0x7465B0);
    RH_ScopedGlobalInstall(CheckDirectSound, 0x745840);
    RH_ScopedGlobalInstall(GetVideoMemInfo, 0x7455E0);
}
