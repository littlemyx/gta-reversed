// P2B-02b: RwCamera* on top of librw (rw::Camera, D3D9 backend).
//   RwCamera{Create,Destroy,BeginUpdate,EndUpdate,Clear,ShowRaster,FrustumTestSphere,SetNearClipPlane,SetFarClipPlane,SetProjection,SetViewWindow},
//   RwD3D9SetStencilClear, RwD3D9CameraAttachWindow.
// Function classes (see .notes/P2B_SHIM_PLAN.md): D = direct, A = adapter, W = written here because librw has nothing equivalent.
//
// What the game reads from a camera and where it comes from:
//   frustumPlanes[0..5] {plane,closestX/Y/Z}  librw buildPlanes() runs from the camera's sync callback (Frame::syncDirty, called by
//                                             BeginUpdate): far, near, right, top, left, bottom = RW's order (FxManager reads [2..5]).
//   viewMatrix                                librw cameraSync(): the RW "world -> clip" matrix CCamera::m_mViewMatrix attaches to.
//   zScale/zShift                             librw calczShiftScale() (RW's formula, from the device z range) on Create/SetNear/SetFar/SetProjection.
//   recipViewWindow                           NOT a librw field (WindowedMode.cpp was its only reader and is not built): RwCameraGetRecipViewWindow()
//                                             in rwextra.h computes 1/viewWindow on demand.
//   D3D view / projection                     RW uploaded D3DTS_VIEW / D3DTS_PROJECTION in BeginUpdate for the fixed-function pipelines; librw only
//                                             fills cam->devView / cam->devProj (its shaders read them), so BeginUpdate here uploads them too. The
//                                             matrices are bit-identical to what _rwD3D9CameraBeginUpdate built (checked in WindowedMode.cpp).
// Only needs fakerw + librw + the CRT (also built by the PCH-less unit test tests/standalone/rw_frame_camera_test.cpp).
#ifdef NOTSA_RW_LIBRW
#include "fakerw.h"

#ifndef NOTSA_PORTABLE
// librw's D3D9 device internals (d3ddevice, d3d9Globals)
#include <src/d3d/rwd3dimpl.h>
#endif

#ifndef NOTSA_PORTABLE
#include "camera_sync.h"   // 01r: the exe's camera sync callback 0x7EE5A0 (lifted from the asm, bit-exact vs the exe), replaces librw's cameraSync
#endif

#include <cassert>
#ifndef NOTSA_PORTABLE
#include <crtdbg.h>
#endif
#include <Windows.h>
#include "standalone/Fixups.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace rw { void calczShiftScale(Camera* cam); } // camera.cpp (librw): zScale/zShift from the device z range, not in a header (superseded by CalcZShiftScale below)

static_assert(rwSPHEREOUTSIDE == rw::Camera::SPHEREOUTSIDE && rwSPHEREBOUNDARY == rw::Camera::SPHEREBOUNDARY && rwSPHEREINSIDE == rw::Camera::SPHEREINSIDE);
static_assert(rwPERSPECTIVE == rw::Camera::PERSPECTIVE && rwPARALLEL == rw::Camera::PARALLEL);
static_assert(rwRASTERFLIPWAITVSYNC == rw::Raster::FLIPWAITVSYNCH);

namespace {
#ifndef NOTSA_PORTABLE
using rw::d3d::d3d9Globals;
#endif

RwUInt32 s_StencilClear = 0; // RwD3D9SetStencilClear (the exe's StencilClearValue, default 0)

#ifndef NOTSA_PORTABLE
// 01r: sync callback of every camera (0x7EE5A0 ported bit-exactly in camera_sync.h): view matrix, frustum corners, planes (table _rwInvSqrt), bound box
void NotsaCameraSyncCB(rw::ObjectWithFrame* obj) {
    rwx::CameraSync(reinterpret_cast<rw::Camera*>(obj));
}
#endif

// 01r: the exe's zScale / zShift (0x7EE200), evaluated as the asm does. librw's calczShiftScale is algebraically the same for the perspective case but
// shrinks the device range differently (it updates N before using it for F); here delta = (F - N) * 1e-4f is taken once. n, f are 1/near, 1/far for a
// perspective camera, near, far for a parallel one; zScale = (F' - N') / (f - n), zShift = 0.5 * ((F' + N') - (n + f) * zScale) with F' = float(F - delta).
void CalcZShiftScale(RwCamera* cam) {
    if (!rw::engine) {
        return;
    }
    const double dNear = rw::engine->device.zNear, dFar = rw::engine->device.zFar;
    double       n, f;
    if (cam->projection == rw::Camera::PARALLEL) {
        n = cam->nearPlane;
        f = cam->farPlane;
    } else {
        f = 1.0 / static_cast<double>(cam->farPlane);
        n = 1.0 / static_cast<double>(cam->nearPlane);
    }
    const double delta = (dFar - dNear) * static_cast<double>(0.0001f);
    const float  far2  = static_cast<float>(dFar - delta);
    const double near2 = delta + dNear;
    const double zs    = (static_cast<double>(far2) - near2) / (f - n);
    cam->zScale        = static_cast<float>(zs);
    cam->zShift        = static_cast<float>(0.5 * ((static_cast<double>(far2) + near2) - (n + f) * zs));
}

#ifndef NOTSA_PORTABLE
bool DepthFormatHasStencil(D3DFORMAT f) {
    return f == D3DFMT_D24S8 || f == D3DFMT_D24X4S4 || f == D3DFMT_D24FS8 || f == D3DFMT_D15S1;
}

// Same "release video memory, Reset(), restore" dance librw only runs from showRaster()/beginUpdate(): see ResetDeviceNow() in engine.cpp (02a).
// showRaster() re-creates the device as soon as the requested presentation interval differs from present.PresentationInterval and never
// dereferences the raster, so the interval is flipped on purpose and the original one is requested.
bool ResetDeviceNow() {
    if (!rw::d3d::d3ddevice || !rw::engine) {
        return false;
    }
    auto&      present = d3d9Globals.present;
    const bool vsync   = present.PresentationInterval == D3DPRESENT_INTERVAL_ONE;
    present.PresentationInterval = vsync ? D3DPRESENT_INTERVAL_IMMEDIATE : D3DPRESENT_INTERVAL_ONE;
    rw::engine->device.showRaster(reinterpret_cast<rw::Raster*>(1), vsync ? rw::Raster::FLIPWAITVSYNCH : 0);
    return rw::d3d::d3ddevice->TestCooperativeLevel() == D3D_OK;
}
#endif
} // namespace
#ifdef NOTSA_PORTABLE

// Stream R / R-3b: the stencil clear value RwD3D9SetStencilClear stored, for portable/render/camera_gl3.cpp (RwCameraClear twin)
RwUInt32 NotsaRwGetStencilClear() { return s_StencilClear; }
#endif

// D (+ zScale/zShift init, librw leaves the whole camera uninitialised past the fields create() sets): a new camera has no frame, no
// rasters and RW's defaults (view window 1x1, near 0.05, far 10, fog 5, perspective).
RwCamera* RwCameraCreate(void) {
    RwCamera* cam = rw::Camera::create();
    if (cam) {
#ifndef NOTSA_PORTABLE
        cam->originalSync = NotsaCameraSyncCB;   // librw's world plugin wraps the sync callback (worldCameraSync -> originalSync): replace the inner one
#else
        // portable build (R3b-3): keeps librw's own cameraSync. The lifted exe callback marshals 32 bit guest pointers (ILP32 only: it crashes on arm64); librw's
        // plane normalisation / view matrix expression order differ from the exe's by ~1e-4 (frustum sphere test edge cases), until a 64 bit safe lift exists (F stream)
#endif
        CalcZShiftScale(cam);
    }
    return cam;
}

// D: librw asserts the camera is neither in a world nor in a clump (RW reports an error and fails); the frame is detached.
RwBool RwCameraDestroy(RwCamera* camera) {
    if (!camera || camera->world || camera->clump) {
        return FALSE;
    }
    camera->destroy();
    if (RwEngineInstance->curCamera == camera) {
        RwEngineInstance->curCamera = nullptr;
    }
    return TRUE;
}

// A: Camera::beginUpdate = syncDirty (LTMs, camera frustum/view matrix), device beginUpdate (view/proj into devView/devProj, window-size
// reset, render surfaces, viewport, BeginScene) + the fixed-function view/projection upload RW did. The exe (0x7EF370) sets `curCamera` first, syncs the
// dirty frames, calls the device's begin-update and returns NULL if that failed (curCamera stays set). It does NOT touch `renderFrame` ("Camera display
// count", the env-map pipeline's once-per-frame key): the only writer in the whole exe is the world's render callback 0x750430 (inc word [engine + 8] at
// 0x750453), reached through RpWorldRender 0x74F570, which the game never calls (no call/jmp/data reference anywhere in the exe) - SA renders through its
// own CRenderer -> RpAtomicRender. So renderFrame stays at its initial 0 for the whole run (the env-map guard `RenderFrame != renderFrame` never fires).
#ifndef NOTSA_PORTABLE
RwCamera* RwCameraBeginUpdate(RwCamera* camera) {
    if (!camera || !camera->getFrame() || !camera->frameBuffer || !rw::d3d::d3ddevice) {
        return nullptr;
    }
    RwEngineInstance->curCamera = camera;
    camera->beginUpdate();
    rw::d3d::d3ddevice->SetTransform(D3DTS_VIEW, reinterpret_cast<const D3DMATRIX*>(&camera->devView));
    rw::d3d::d3ddevice->SetTransform(D3DTS_PROJECTION, reinterpret_cast<const D3DMATRIX*>(&camera->devProj));
    return camera;
}
#endif

// 01r: RpWorldRender's counter bump (exe 0x750453, the world render callback 0x750430)
void NotsaRwBumpRenderFrame() {
    RwEngineInstance->renderFrame++;
}

// 0x74F570: RW's world render. The one observable effect without BSP sectors (librw has none) is the exe's render callback 0x750430, which makes the world
// current and increments renderFrame (the env-map pipeline's once-per-frame key). The game never calls this function (no reference anywhere in the exe);
// it lives here, next to the counter, so that it links wherever the camera does (world.cpp is built without rwglobals.cpp in several unit tests).
RpWorld* RpWorldRender(RpWorld* world);
RpWorld* RpWorldRender(RpWorld* world) {
    NotsaRwBumpRenderFrame();
    return world;
}

#ifndef NOTSA_PORTABLE
// D: EndScene; RW clears curCamera outside an update.
RwCamera* RwCameraEndUpdate(RwCamera* camera) {
    if (!camera || !rw::d3d::d3ddevice) {
        return nullptr;
    }
    camera->endUpdate();
    RwEngineInstance->curCamera = nullptr;
    return camera;
}

// A: Camera::clear + the stencil clear VALUE (librw always clears stencil to 0). The rwCAMERACLEAR{IMAGE,Z,STENCIL} bits are the
// D3DCLEAR_{TARGET,ZBUFFER,STENCIL} bits, z is cleared to 1.0. IDirect3DDevice9::Clear fails as a whole when D3DCLEAR_STENCIL is
// requested for a depth format without stencil, so the bit is dropped then (RW checked the format too).
RwCamera* RwCameraClear(RwCamera* camera, RwRGBA* colour, RwInt32 clearMode) {
    if (!camera || !camera->frameBuffer || !rw::d3d::d3ddevice) {
        return nullptr;
    }
    RwUInt32 mode = static_cast<RwUInt32>(clearMode) & (rwCAMERACLEARIMAGE | rwCAMERACLEARZ | rwCAMERACLEARSTENCIL);
    if ((mode & rwCAMERACLEARSTENCIL) && !DepthFormatHasStencil(d3d9Globals.present.AutoDepthStencilFormat)) {
        mode &= ~static_cast<RwUInt32>(rwCAMERACLEARSTENCIL);
    }
    // The exe (_rwD3D9CameraClear 0x7F7DC8..0x7F7DD7): `test al, 6 / mov edx, [camera + 0x64] (zBuffer) / test edx, edx / jne / and al, 0xF9` - a camera without a z raster (the
    // real-time shadow cameras, mirror / blur cameras) has no depth surface bound (librw setRenderSurfaces: SetDepthStencilSurface(NULL)) and RW drops the Z and STENCIL bits.
    // Without it IDirect3DDevice9::Clear(TARGET | ZBUFFER) fails as a whole (D3DERR_INVALIDCALL) and the camera texture is never cleared: the player's real-time shadow texture
    // then accumulated the previous frame's inverted image and flickered with the frame parity (see .notes/reports/SHADOW.md).
    if (!camera->zBuffer) {
        mode &= ~static_cast<RwUInt32>(rwCAMERACLEARZ | rwCAMERACLEARSTENCIL);
    }
    // The exe's main-camera path (frame buffer raster type != CAMERATEXTURE, `cmp byte [raster + 0x20], 5` at 0x7F7C48 -> 0x7F7F03..0x7F7F3B) builds the D3D clear flags as
    // TARGET (mode & 1) | ZBUFFER (mode & 2) and ORs STENCIL whenever Z *or* STENCIL was requested and the device has a stencil buffer (`_RwHasStencilBuffer`, 0xC97C3C):
    // a Z-only clear of the main camera (Idle()'s `rwCAMERACLEARZ` clear, WinMain, PostEffects) clears the stencil buffer too. Camera-texture rasters (path 1,
    // 0x7F7D79..0x7F7DF8) use the requested bits unchanged (minus Z/STENCIL without a z raster, handled above).
    if (camera->frameBuffer->type != rw::Raster::CAMERATEXTURE && (mode & (rwCAMERACLEARZ | rwCAMERACLEARSTENCIL)) && DepthFormatHasStencil(d3d9Globals.present.AutoDepthStencilFormat)) {
        mode |= rwCAMERACLEARSTENCIL;
    }
    RwRGBA black{0, 0, 0, 0};
    camera->clear(colour ? colour : &black, mode); // sets the render surfaces + viewport, clears with stencil value 0
    if ((mode & rwCAMERACLEARSTENCIL) && s_StencilClear != 0) {
        rw::d3d::d3ddevice->Clear(0, nullptr, D3DCLEAR_STENCIL, 0, 1.0f, s_StencilClear); // same surfaces / viewport as the clear above
    }
    return camera;
}

// A: Raster::show on the camera's frame buffer = Present. RW's `pDev` was the destination HWND; librw presents to the device window
// (the only window in the standalone build) and ignores it. flags: rwRASTERFLIPWAITVSYNC == Raster::FLIPWAITVSYNCH.
#ifdef NOTSA_STANDALONE_RUN
// S5: NOTSA_STANDALONE_SCREENSHOT=<k> writes frame_<n>.bmp (back buffer, 24 bit) into the current directory before every k-th Present (k>=1, first 30 files)
static char s_MarkShot[48];   // pending "mark_<name>.bmp" request from the input script's `mark:` lines (outside the cadence and the cap)
static int  s_BurstLeft = 0, s_BurstTotal = 0;   // NOTSA_STANDALONE_SCREENSHOT_BURST=<n>: a script `mark:burst_<x>` saves the next n Presents as burst_<x>_<k>.bmp (consecutive frames)
static char s_BurstName[48];
static bool s_ShotArmed = false;   // NOTSA_STANDALONE_SCREENSHOT_ARM=<mark>: the every-k-th-frame cadence only starts once the input script reached `mark:<mark>` (frame-exact bursts)
void RequestMarkScreenshot(const char* name) {
    if (const char* b = std::getenv("NOTSA_STANDALONE_SCREENSHOT_BURST"); b && std::strncmp(name, "burst", 5) == 0 && std::atoi(b) > 0) {
        s_BurstLeft = s_BurstTotal = std::atoi(b);
        std::snprintf(s_BurstName, sizeof(s_BurstName), "%s", name);
        return;
    }
    if (const char* arm = std::getenv("NOTSA_STANDALONE_SCREENSHOT_ARM"); arm && std::strcmp(arm, name) == 0) {
        s_ShotArmed = true;
        return;
    }
    if (std::getenv("NOTSA_STANDALONE_SCREENSHOT")) {
        std::snprintf(s_MarkShot, sizeof(s_MarkShot), "mark_%s.bmp", name);
    }
}
static void ShimDumpBackBuffer() {
    static int  s_Every = -2;
    static int  s_Frame = 0, s_Written = 0;
    if (s_Every == -2) {
        const char* e = std::getenv("NOTSA_STANDALONE_SCREENSHOT");
        s_Every = e ? (std::atoi(e) > 0 ? std::atoi(e) : 1) : -1;
    }
    char markName[48]{};
    if (s_BurstLeft > 0) {
        std::snprintf(markName, sizeof(markName), "%s_%02d.bmp", s_BurstName, s_BurstTotal - s_BurstLeft);
        s_BurstLeft--;
    } else if (s_MarkShot[0]) {
        std::memcpy(markName, s_MarkShot, sizeof(markName));
        s_MarkShot[0] = 0;
    } else if ((std::getenv("NOTSA_STANDALONE_SCREENSHOT_ARM") && !s_ShotArmed) || s_Every < 0 || s_Written >= (std::getenv("NOTSA_STANDALONE_SCREENSHOT_MAX") ? std::atoi(std::getenv("NOTSA_STANDALONE_SCREENSHOT_MAX")) : 30) || (s_Frame++ % s_Every) != 0) {
        return;
    }
    IDirect3DDevice9* dev = rw::d3d::d3ddevice;
    IDirect3DSurface9 *bb = nullptr, *sys = nullptr;
    if (FAILED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb)) || !bb) {
        return;
    }
    D3DSURFACE_DESC d{};
    bb->GetDesc(&d);
    // a multisampled back buffer cannot be read back directly (the driver hands out sample 0 only = an un-anti-aliased image): resolve it first
    IDirect3DSurface9* resolved = nullptr;
    IDirect3DSurface9* src      = bb;
    if (d.MultiSampleType != D3DMULTISAMPLE_NONE) {
        if (SUCCEEDED(dev->CreateRenderTarget(d.Width, d.Height, d.Format, D3DMULTISAMPLE_NONE, 0, FALSE, &resolved, nullptr)) && SUCCEEDED(dev->StretchRect(bb, nullptr, resolved, nullptr, D3DTEXF_NONE))) {
            src = resolved;
        }
    }
    if (SUCCEEDED(dev->CreateOffscreenPlainSurface(d.Width, d.Height, d.Format, D3DPOOL_SYSTEMMEM, &sys, nullptr)) && SUCCEEDED(dev->GetRenderTargetData(src, sys))) {
        D3DLOCKED_RECT lr{};
        if (SUCCEEDED(sys->LockRect(&lr, nullptr, D3DLOCK_READONLY))) {
            char name[64];
            if (markName[0]) {
                std::snprintf(name, sizeof(name), "%s", markName);
            } else {
                std::snprintf(name, sizeof(name), "frame_%d.bmp", s_Written++);
            }
            if (FILE* f = std::fopen(name, "wb")) {
                const uint32_t rowBytes = (d.Width * 3 + 3) & ~3u, imgSize = rowBytes * d.Height;
                uint8_t        hdr[54] = { 'B', 'M' };
                auto           put32   = [&](int o, uint32_t v) { std::memcpy(hdr + o, &v, 4); };
                put32(2, 54 + imgSize); put32(10, 54); put32(14, 40); put32(18, d.Width); put32(22, d.Height);
                hdr[26] = 1; hdr[28] = 24; put32(34, imgSize);
                std::fwrite(hdr, 1, 54, f);
                std::vector<uint8_t> row(rowBytes, 0);
                for (int y = (int)d.Height - 1; y >= 0; y--) {
                    const uint8_t* src = (const uint8_t*)lr.pBits + (size_t)y * lr.Pitch;
                    for (UINT x = 0; x < d.Width; x++) {
                        if (d.Format == D3DFMT_R5G6B5) {
                            const uint16_t v = ((const uint16_t*)src)[x];
                            row[x * 3 + 0] = (uint8_t)((v & 31) * 255 / 31); row[x * 3 + 1] = (uint8_t)(((v >> 5) & 63) * 255 / 63); row[x * 3 + 2] = (uint8_t)(((v >> 11) & 31) * 255 / 31);
                        } else if (d.Format == D3DFMT_A2R10G10B10) { // the 4K display mode (format 35): 2:10:10:10, keep the high 8 bits of each channel
                            const uint32_t v = ((const uint32_t*)src)[x];
                            row[x * 3 + 0] = (uint8_t)((v & 1023) >> 2); row[x * 3 + 1] = (uint8_t)(((v >> 10) & 1023) >> 2); row[x * 3 + 2] = (uint8_t)(((v >> 20) & 1023) >> 2);
                        } else {
                            row[x * 3 + 0] = src[x * 4 + 0]; row[x * 3 + 1] = src[x * 4 + 1]; row[x * 3 + 2] = src[x * 4 + 2];
                        }
                    }
                    std::fwrite(row.data(), 1, rowBytes, f);
                }
                std::fclose(f);
            }
            sys->UnlockRect();
        }
    }
    if (sys) sys->Release();
    if (resolved) resolved->Release();
    bb->Release();
}
#endif

RwCamera* RwCameraShowRaster(RwCamera* camera, void* /*pDev*/, RwUInt32 flags) {
    if (!camera || !camera->frameBuffer || !rw::d3d::d3ddevice) {
        return nullptr;
    }
#ifdef NOTSA_STANDALONE_RUN
    ShimDumpBackBuffer();
    if (std::getenv("NOTSA_STANDALONE_MEMLOG")) {
        static int n = 0;
        if (++n % 100 == 0) {
            _CrtMemState st;
            _CrtMemCheckpoint(&st);
            size_t priv = 0;
            MEMORY_BASIC_INFORMATION mbi;
            for (char* a = nullptr; VirtualQuery(a, &mbi, sizeof(mbi)) && (uintptr_t)a < 0x7FFE0000; a += mbi.RegionSize) {
                if (mbi.State == MEM_COMMIT) priv += mbi.RegionSize;
            }
            notsa::standalone::Fixups::LogGameStateTrace(n, (unsigned long)(st.lSizes[1] + st.lSizes[2]), (unsigned long)(st.lCounts[1] + st.lCounts[2]), (unsigned long)(priv / 1024)); // game-state part of the memlog lives in Fixups.cpp (this file is also built PCH-less in the rw_* unit tests)
        }
    }
    if (std::getenv("NOTSA_STANDALONE_NOPRESENT")) { // S5 diagnostics: skip Present (leak hunting)
        return camera;
    }
    // NOTSA_STANDALONE_NOVSYNC=1 (off by default): present with sync interval 0 even when the game asks for rwRASTERFLIPWAITVSYNC (menu "frame limiter"
    // option, loading screens: psCameraShowRaster). Vsync-locked Present costs ~78 ms/frame on the dev PC; the game's software frame limiter and all
    // game-logic timing are untouched.
    static const bool s_NoVsync = [] {
        const char* v  = std::getenv("NOTSA_STANDALONE_NOVSYNC");
        const bool  on = v && *v && std::strcmp(v, "0") && _stricmp(v, "off") && _stricmp(v, "no") && _stricmp(v, "false");
        if (on) {
            notsa::standalone::Fixups::Log("NOTSA_STANDALONE_NOVSYNC: Present with sync interval 0 (the WAITVSYNC flag of RwCameraShowRaster is ignored)");
        }
        return on;
    }();
    if (s_NoVsync) {
        flags &= ~static_cast<RwUInt32>(rwRASTERFLIPWAITVSYNC);
    }
#endif
    camera->showRaster(flags);
    return camera;
}
#endif

// 0x7EE2D0: 6 planes in RW's order (far, near, right, top, left, bottom), distance = (n.y*c.y + n.x*c.x) + n.z*c.z - plane distance (x87 order);
// OUTSIDE (0) if it exceeds the radius for any plane, else BOUNDARY (1) if it is above -radius for any plane, else INSIDE (2). NaN counts as inside.
// Planes are those of the last sync (BeginUpdate / syncDirty).
RwFrustumTestResult RwCameraFrustumTestSphere(const RwCamera* camera, const RwSphere* sphere) {
    int res = rwSPHEREINSIDE;
    for (int i = 0; i < 6; i++) {
        const auto&  pl = camera->frustumPlanes[i].plane;
        const double d  = ((double)pl.normal.y * sphere->center.y + (double)pl.normal.x * sphere->center.x) + (double)pl.normal.z * sphere->center.z - (double)pl.distance;
        if (d > (double)sphere->radius) {
            return rwSPHEREOUTSIDE;
        }
        if (d > -(double)sphere->radius) {
            res = rwSPHEREBOUNDARY;
        }
    }
    return static_cast<RwFrustumTestResult>(res);
}

#ifdef NOTSA_STATEHASH
void (*g_nc68Hook)(const void* camera, float nearClip) = nullptr; // BOOTLOG68 (log only, pure reads): installed by statehash.cpp (this file stays PCH-less)
void (*g_fc21Hook)(const void* camera, float farClip) = nullptr;  // BOOTLOG21 C rows (log only, pure reads): installed by statehash.cpp
void (*g_fq189VwHook)(const void* camera, float x, float y) = nullptr; // BOOTLOG189 (log only, pure reads): installed by statehash.cpp
#endif
// D: also refreshes zScale/zShift (librw) and marks the camera's frame dirty so the frustum is rebuilt on the next sync.
RwCamera* RwCameraSetNearClipPlane(RwCamera* camera, RwReal nearClip) {
    if (!camera) {
        return nullptr;
    }
#ifdef NOTSA_STATEHASH
    if (g_nc68Hook) {
        g_nc68Hook(camera, nearClip);
    }
#endif
    camera->setNearPlane(nearClip);
    CalcZShiftScale(camera);
    return camera;
}

RwCamera* RwCameraSetFarClipPlane(RwCamera* camera, RwReal farClip) {
    if (!camera) {
        return nullptr;
    }
#ifdef NOTSA_STATEHASH
    if (g_fc21Hook) {
        g_fc21Hook(camera, farClip);
    }
#endif
    camera->setFarPlane(farClip);
    CalcZShiftScale(camera);
    return camera;
}

// A: + zScale/zShift recompute (they depend on the projection type; librw only does that in setNear/setFar).
RwCamera* RwCameraSetProjection(RwCamera* camera, RwCameraProjection projection) {
    if (!camera || (projection != rwPERSPECTIVE && projection != rwPARALLEL)) {
        return nullptr;
    }
    camera->setProjection(projection);
    CalcZShiftScale(camera);
    return camera;
}

// D: recipViewWindow is derived on demand (RwCameraGetRecipViewWindow); the frame is marked dirty so frustum + view matrix are rebuilt.
RwCamera* RwCameraSetViewWindow(RwCamera* camera, const RwV2d* viewWindow) {
    if (!camera || !viewWindow || viewWindow->x == 0.0f || viewWindow->y == 0.0f) {
        return nullptr;
    }
    camera->setViewWindow(viewWindow);
#ifdef NOTSA_STATEHASH
    if (g_fq189VwHook) g_fq189VwHook(camera, viewWindow->x, viewWindow->y); // BOOTLOG189 (log only)
#endif
    return camera;
}

// W: RW's StencilClearValue (exe global 0xC97C44), the value RwCameraClear clears the stencil buffer to (StencilShadows sets 0).
void RwD3D9SetStencilClear(RwUInt32 stencilClear) {
    s_StencilClear = stencilClear;
}

#ifndef NOTSA_PORTABLE
// W: attach the camera's swap chain to another window (WindowedMode.cpp used it when switching between its main and top-level windows;
// librw has no API). Only the single device window exists in the standalone build, so attaching to it (or to null) is a no-op; another
// HWND becomes the device window and the device is reset in place (windowed: the back buffer takes the new client size).
RwBool RwD3D9CameraAttachWindow(void* camera, void* hwnd) {
    if (!camera || !rw::d3d::d3ddevice) {
        return FALSE;
    }
    HWND wnd = static_cast<HWND>(hwnd);
    if (!wnd || wnd == d3d9Globals.window) {
        return TRUE;
    }
    if (!IsWindow(wnd)) {
        return FALSE;
    }
    const HWND oldWindow = d3d9Globals.window;
    d3d9Globals.window                  = wnd;
    d3d9Globals.present.hDeviceWindow   = wnd;
    if (d3d9Globals.present.Windowed) {
        d3d9Globals.present.BackBufferWidth  = 0;
        d3d9Globals.present.BackBufferHeight = 0;
    }
    if (!ResetDeviceNow()) {
        d3d9Globals.window                = oldWindow;
        d3d9Globals.present.hDeviceWindow = oldWindow;
        ResetDeviceNow();
        return FALSE;
    }
    return TRUE;
}
#endif
#endif
