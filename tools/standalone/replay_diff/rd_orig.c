/* REPLAY-DIFF probe v0: in-process frame tracer for the ORIGINAL gta_sa.exe (v1.0 US compact), loaded as a vorbisFile.dll proxy (the exe imports vorbisFile statically, so
 * DllMain runs before the exe's entry point; the 7 imports are forwarded to vorbisFile_real.dll, see rd_orig.def). Reads the game's globals at their original addresses.
 * Env: RD_OUT=<trace file>  RD_PIN=<bits> 1 = time-/pointer-derived srand() seeds replaced by a constant (GameInit, LoadSplashes, CEntity::CreateEffects, CPostEffects::Grain), 2 = CTimer clock (fn at 0x5617A0) = anchor + frame*RD_STEP ms,
 *      8 = RNG re-seeded to a constant at the first traced frame = the ARM POINT (the loading screen consumes a real-time dependent number of rand() calls),
 *      16 = frame counter (0xB7CB4C) jumps FORWARD to the next multiple of 0x100000 at the arm point (game logic uses fc % n; the menu length differs per run), the pinned clock anchor is shifted back by the same number of slots (continuous clock), 4 = psTimer (0x745270, RsTimer/OS_TimeMS) = 1000 + frame*RD_STEP once the frame counter is > 0     RD_STEP=<ms, default 16>   RD_MAXF=<frames, default 20000>
 * Hooks (whole-function replacement by jmp, never calling the original): CRT rand 0x821B1E / srand 0x821B11 (one global LCG like source/standalone/GameRand.h), CTimer fn 0x5617A0, psTimer 0x745270.
 * Tick = the CTimer::Update call of the timer function (return address in 0x561B10..0x561C10): one trace line per frame, taken at the start of CTimer::Update.
 * Line: "F fc tms rng ncalls px py pz hp peds vehs scrhash"   (floats as hex bit patterns);  "S fc ra arg" for every srand() call. */
#include <windows.h>
#include <intrin.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned long long u64; typedef unsigned u32;
static FILE* g_f; static u32 g_pin, g_step = 16, g_maxf = 20000;
#define FC_GRANULE 0x100000u
static u32 g_rfrom, g_rlog, g_nf; /* RD_RFROM=<n>: R lines only from the n-th traced frame on */ /* pin bit 32 + RD_RLOG=<n>: "R fc ra" for every rand() call of the first n traced frames */
static volatile u32 g_seed = 1, g_calls; static int g_started; static u64 g_anchor; static int g_anchor_set;
#define U32(a) (*(volatile u32*)(size_t)(a))
static u64 realq(void){ LARGE_INTEGER q; QueryPerformanceCounter(&q); return (u64)q.QuadPart; }
#include "rd_audio_tab.h"
#include "rd_input.h"   /* RD-INPUT */
#include "rd_cmd.h"     /* RD-MISSION (rdin98): frame-indexed stand commands (mission:N), inert without RD_CMD */
static u32 g_aseed = 0x5EED5EED, g_acalls; /* pin bit 128: separate RNG stream for rand() calls made from audio code (plan row 6); Lockstep.cpp does the same for the port */
static int in_audio(u32 ra){ int i, in = 0; for(i = 0; i < g_audio_tab_n; i++){ if(ra >= g_audio_tab[i]) in = !in; else break; } return in; }
static u32 g_rs_lo, g_rs_hi; /* RD_RSTACK=<lo>-<hi> (hex): with pin bit 32, a rand() call whose return address is in [lo,hi) also logs "T fc ra: <call-site candidates found on the stack>" (who called the caller: A-B noise hunting) */
static void rstack(u32 ra){ u32* sp = (u32*)_AddressOfReturnAddress(); int i, n = 0; fprintf(g_f, "T %u %08x:", U32(0xB7CB4C), ra);
  for(i = 1; i < 160 && n < 16; i++){ u32 v = 0; __try { v = sp[i]; if(v > 0x401006 && v < 0x850000){ unsigned char* c = (unsigned char*)(size_t)v; if(c[-5] == 0xE8 || c[-6] == 0xFF || c[-3] == 0xFF || c[-2] == 0xFF){ fprintf(g_f, " %08x", v); n++; } } } __except(1) { break; } }
  fprintf(g_f, "\n");
  fprintf(g_f, "U %u ents:", U32(0xB7CB4C)); /* stack words that look like a CEntity (vtable in .rdata): this ptr, model index (+0x22), type (+0x36 & 7) */
  for(i = 1; i < 160; i++){ u32 v; __try { v = sp[i]; if(v > 0x10000 && v < 0x7F000000 && (v & 3) == 0){ u32 vt = *(volatile u32*)(size_t)v; if(vt >= 0x860000 && vt < 0x880000) fprintf(g_f, " %08x/m%u/t%u", v, (u32)*(volatile unsigned short*)(size_t)(v + 0x22), (u32)(*(volatile unsigned char*)(size_t)(v + 0x36) & 7)); } } __except(1) { } }
  fprintf(g_f, "\n"); }
static int __cdecl my_rand(void){ if((g_pin & 128) && g_started && in_audio((u32)(size_t)_ReturnAddress())){ if((g_pin & 32) && g_rlog && g_f && g_nf <= g_rlog && g_nf >= g_rfrom) fprintf(g_f, "R %u %08xA\n", U32(0xB7CB4C), (u32)(size_t)_ReturnAddress()); g_aseed = g_aseed * 214013u + 2531011u; g_acalls++; return (int)((g_aseed >> 16) & 0x7FFF); } if((g_pin & 32) && g_rlog && g_f && g_started && g_nf <= g_rlog && g_nf >= g_rfrom) fprintf(g_f, "R %u %08x %d\n", U32(0xB7CB4C), (u32)(size_t)_ReturnAddress(), (int)(((g_seed * 214013u + 2531011u) >> 16) & 0x7FFF)); if(g_rs_hi && (u32)(size_t)_ReturnAddress() >= g_rs_lo && (u32)(size_t)_ReturnAddress() < g_rs_hi && g_f) rstack((u32)(size_t)_ReturnAddress()); g_seed = g_seed * 214013u + 2531011u; g_calls++; return (int)((g_seed >> 16) & 0x7FFF); }
static void __cdecl my_srand(u32 s){
  u32 a = (u32)(size_t)_ReturnAddress();
  /* time-derived seeds: GameInit 0x5BF3B0 (srand(RsTimer())), CLoadingScreen::LoadSplashes 0x5900B0 (srand(QPC)) */
  if((g_pin & 1) && ((a >= 0x5BF3B0 && a < 0x5BF3E0) || (a >= 0x5900B0 && a < 0x590300) || (a >= 0x5339F0 && a < 0x533A00) /* CEntity::CreateEffects: this + days */ || (a >= 0x7037C0 && a < 0x703900) /* CPostEffects::Grain: OS_TimeMS */)) s = 0x13572468;
  if(g_f && g_started) fprintf(g_f, "S %u %08x %08x\n", U32(0xB7CB4C), a, s);   /* fc, return address, seed AFTER the pin */
  g_seed = s;
}
static u32 fnv(u32 h, const void* p, int n){ const unsigned char* b = (const unsigned char*)p; while(n--){ h ^= *b++; h *= 16777619u; } return h; }
static void tick(void){
  u32 nf = g_nf; if(!g_f || nf >= g_maxf) return;
  if(!g_started){ __try { if(!U32(0xB7CD98)) return; } __except(1) { return; } g_started = 1; if(g_pin & 8) g_seed = 0x2468ACE1;
    if(g_pin & 16){ u32 fc0 = U32(0xB7CB4C), to = (fc0 / FC_GRANULE + 1) * FC_GRANULE; if(g_pin & 2) g_anchor -= (u64)(to - fc0) * g_step * U32(0xB7CB2C); U32(0xB7CB4C) = to; }
    g_calls = 0; g_aseed = 0x5EED5EED; g_acalls = 0; }   /* trace from the first frame with a player ped (game started); pin bit 8 re-seeds the RNG there */
  if(g_pin & 256) { /* pin bit 256: CdStream tick barrier (plan row 7), same as Lockstep.cpp: wait until no CdStream channel has a read queued or in flight (gCdStreams 0x8E3FFC, gStreamCount 0x8E4090, struct 0x30: +4 nSectorsToRead, +0xE bInUse) */
    DWORD t0 = GetTickCount();
    for(;;){ int busy = 0; __try { u32 st = U32(0x8E3FFC), cnt = U32(0x8E4090), k; if(U32(0x8E3FE4) && st) for(k = 0; k < cnt && k < 16; k++) if(U32(st + k*0x30 + 4) || *(unsigned char*)(size_t)(st + k*0x30 + 0xE)) busy = 1; } __except(1) { busy = 0; }
      if(!busy || GetTickCount() - t0 > 10000) break; Sleep(0); }
  }
  g_nf = ++nf;
  rd_input_apply(nf - 1);   /* RD-INPUT (rd_input.h): frame-indexed pad replay, inert without RD_INPUT */
  rd_cmd_apply(nf - 1);     /* RD-MISSION (rd_cmd.h): frame-indexed stand commands, inert without RD_CMD */
  u32 fc = U32(0xB7CB4C), tms = U32(0xB7CB84), ped = 0, hp = 0, np = 0, nv = 0, sh = 2166136261u; float pos[3] = {0, 0, 0};
  __try {
    ped = U32(0xB7CD98);
    if(ped){ u32 m = U32(ped + 0x14); memcpy(pos, (void*)(size_t)(m ? m + 0x30 : ped + 4), 12); hp = U32(ped + 0x540); }
    u32 pp = U32(0xB74490), vp = U32(0xB74494);
    if(pp){ u32 fl = U32(pp + 4), n = U32(pp + 8); for(u32 i = 0; i < n; i++) if(!(*(unsigned char*)(size_t)(fl + i) & 0x80)) np++; }
    if(vp){ u32 fl = U32(vp + 4), n = U32(vp + 8); for(u32 i = 0; i < n; i++) if(!(*(unsigned char*)(size_t)(fl + i) & 0x80)) nv++; }
    sh = fnv(sh, (void*)0xA49960, 269000);
    if(g_pin & 1024){ /* RD-AB-11 pin bit 1024: "P fc slot model pos(3) movespeed(3) curRot aimRot" for every used slot of the ped pool (stride 0x7C4), same values as Lockstep.cpp (ignored by rd_diff.py) */
      u32 pl = U32(0xB74490), base = U32(pl), fl = U32(pl + 4), n = U32(pl + 8), i;
      if(g_pin & 16384){ u32 mi = U32(0xA9B0C8 + 4 * 17613), col = mi ? U32(mi + 0x14) : 0; /* RD-AB-12: "B fc model-17613 (Grove building under the gang) col model state" */
        fprintf(g_f, "B %u mi=%d col=%d slot=%u flags=%02x data=%d refs=%u\n", fc, mi != 0, col != 0, col ? (u32)*(unsigned char*)(size_t)(col + 0x28) : 0u, col ? (u32)*(unsigned char*)(size_t)(col + 0x29) : 0u, col ? U32(col + 0x2C) != 0 : 0, mi ? (u32)*(unsigned short*)(size_t)(mi + 8) : 0u); }
      if(g_pin & 32768){ u32 vp = U32(0xB74494), vb = U32(vp), vf = U32(vp + 4), vn = U32(vp + 8), vi; /* RD-AB-17 pin bit 32768: "Q fc slot model pos(3) movespeed(3) turnspeed(3) fwd(3) status" for every used vehicle pool slot (stride 0xA18); counterpart in Lockstep.cpp */
        for(vi = 0; vi < vn; vi++) if(!(*(unsigned char*)(size_t)(vf + vi) & 0x80)){ u32 vd = vb + vi * 0xA18, vm = U32(vd + 0x14), *vq = (u32*)(size_t)(vm ? vm + 0x30 : vd + 4);
          fprintf(g_f, "Q %u %u %u %08x,%08x,%08x %08x,%08x,%08x %08x,%08x,%08x %08x,%08x,%08x %u\n", fc, vi, (u32)*(unsigned short*)(size_t)(vd + 0x22), vq[0], vq[1], vq[2], U32(vd + 0x44), U32(vd + 0x48), U32(vd + 0x4C), U32(vd + 0x50), U32(vd + 0x54), U32(vd + 0x58), vm ? U32(vm + 0x10) : 0, vm ? U32(vm + 0x14) : 0, vm ? U32(vm + 0x18) : 0, (u32)(*(unsigned char*)(size_t)(vd + 0x42) >> 3)); } }
      for(i = 0; i < n; i++) if(!(*(unsigned char*)(size_t)(fl + i) & 0x80)){ u32 pd = base + i * 0x7C4, m = U32(pd + 0x14), *pp = (u32*)(size_t)(m ? m + 0x30 : pd + 4);
        fprintf(g_f, "P %u %u %u %08x,%08x,%08x %08x,%08x,%08x %08x,%08x %08x,%08x %08x,%08x\n", fc, i, (u32)*(unsigned short*)(size_t)(pd + 0x22), pp[0], pp[1], pp[2], U32(pd + 0x44), U32(pd + 0x48), U32(pd + 0x4C), U32(pd + 0x558), U32(pd + 0x55C), U32(pd + 0x4D8), U32(pd + 0x4DC), U32(pd + 0x550), U32(pd + 0x554));
        if(g_pin & 8192) fprintf(g_f, "K %u %u dmg=%08x ent=%d vel=%08x,%08x,%08x posn=%08x,%08x,%08x ptype=%d\n", fc, i, U32(pd + 0xD8), U32(pd + 0xDC) != 0, U32(pd + 0xE0), U32(pd + 0xE4), U32(pd + 0xE8), U32(pd + 0xEC), U32(pd + 0xF0), U32(pd + 0xF4), (int)*(short*)(size_t)(pd + 0xF8)); /* pin bit 8192: last-collision damage record of the ped (CPhysical +0xD8..0xF8) */
        if(g_pin & 16384){ u32 so = U32(pd + 0x568), ce = U32(pd + 0x584), at = U32(pd + 0xFC); /* RD-AB-12 pin bit 16384: "G fc slot standingOn contact attachedTo pedflags" - entity = type:model:flags(+0x1C), ped flags (+0x46C) and the ped's physical flags (+0x40) */
          fprintf(g_f, "G %u %u so=", fc, i); if(so) fprintf(g_f, "%u:%u:%08x", (u32)(*(unsigned char*)(size_t)(so + 0x36) & 7), (u32)*(unsigned short*)(size_t)(so + 0x22), U32(so + 0x1C)); else fprintf(g_f, "-");
          fprintf(g_f, " ce="); if(ce) fprintf(g_f, "%u:%u:%08x", (u32)(*(unsigned char*)(size_t)(ce + 0x36) & 7), (u32)*(unsigned short*)(size_t)(ce + 0x22), U32(ce + 0x1C)); else fprintf(g_f, "-");
          fprintf(g_f, " sc=%u/%u fl=%08x,%08x,%08x\n", (u32)*(unsigned short*)0xB7CD78, ce ? (u32)*(unsigned short*)(size_t)(ce + 0x2C) : 0u, U32(pd + 0x40), U32(pd + 0x46C), U32(pd + 0x470)); (void)at; }
        if(g_pin & 4096){ u32 pi, d, t, w; int nt; typedef u32 (__fastcall *GU)(void*, void*); typedef int (__fastcall *GT)(void*, void*); /* pin bit 4096: "C fc slot chain" = per primary-task slot the task types of the sub-task chain, each with task dwords 2..7 */
          fprintf(g_f, "C %u %u", fc, i); for(pi = 0; pi < 5; pi++){ t = U32(U32(pd + 0x47C) + 4 + 4 * pi); fprintf(g_f, " |"); for(d = 0; t && d < 8; d++){ nt = ((GT)(size_t)U32(U32(t) + 0x10))((void*)(size_t)t, 0); fprintf(g_f, "%d[", nt); for(w = 2; w < (nt == 917 ? 24 : 8); w++) fprintf(g_f, "%s%08x", w > 2 ? "," : "", U32(t + w * 4)); fprintf(g_f, "]>"); t = ((GU)(size_t)U32(U32(t) + 8))((void*)(size_t)t, 0); } } fprintf(g_f, "\n"); }
        if(g_pin & 2048) fprintf(g_f, "Q %u %u %08x,%08x %08x,%08x,%08x %08x,%08x,%08x\n", fc, i, U32(pd + 0x518), U32(pd + 0x520), U32(pd + 0x578), U32(pd + 0x57C), U32(pd + 0x580), U32(m ? m : pd + 4), U32(m ? m + 4 : pd + 8), U32(m ? m + 8 : pd + 0xC)); /* slope pitch/roll, field_578, matrix right.xyz or placement */
        if(g_pin & 2048){ u32 cl = U32(pd + 0x18), cd = cl ? U32(cl + U32(0xB5F878)) : 0, as = cd ? U32(cd) : 0, na = 0; /* pin bit 2048: "A fc slot animId flags blendAmt blendDelta curTime speed timeStep nodes(hash of KFCurr/KFPrev/remaining) node0(KFCurr,KFPrev,rem,theta)" per association */
          while(as && na++ < 12){ u32 nn = *(unsigned short*)(size_t)(as + 8), nodes = U32(as + 0xC), h = 2166136261u, k; for(k = 0; k < nn && nodes; k++){ u32 nd = nodes + k * 0x18; h = fnv(h, (void*)(size_t)(nd + 8), 2 + 2 + 4); }
            fprintf(g_f, "A %u %u %u %04x %08x,%08x,%08x,%08x,%08x %08x %08x,%08x,%08x,%08x\n", fc, i, (u32)*(unsigned short*)(size_t)(as + 0x28), (u32)*(unsigned short*)(size_t)(as + 0x2A), U32(as + 0x14), U32(as + 0x18), U32(as + 0x1C), U32(as + 0x20), U32(as + 0x24), h, nodes ? (u32)*(unsigned short*)(size_t)(nodes + 8) : 0, nodes ? (u32)*(unsigned short*)(size_t)(nodes + 0xA) : 0, nodes ? U32(nodes + 0xC) : 0, nodes ? U32(nodes) : 0);
            as = U32(as); } }
      }
    }
    { static const char* dp; static int dpi; if(!dpi){ dpi = 1; dp = getenv("RD_DUMPSCR"); } if(dp && nf <= 4){ char fn[512]; FILE* df; sprintf(fn, "%s.%u", dp, nf); if((df = fopen(fn, "wb"))){ fwrite((void*)0xA49960, 1, 269000, df); fclose(df); } } }   /* RD_DUMPSCR=<prefix>: raw script space at traced frames 1..4 (A-B frame-1 hash hunt) */
  } __except(1) { }
  { static const char* sp; static int spi; if(!spi){ spi = 1; sp = getenv("RD_DUMPSTR"); } if(sp && nf <= 6){ char fn[512]; FILE* df; unsigned char* tab = (unsigned char*)malloc(26316 * 2); u32 k; if(tab){ for(k = 0; k < 26316; k++){ tab[k*2] = *(volatile unsigned char*)(size_t)(0x8E4CC0 + k * 20 + 0x10); tab[k*2+1] = *(volatile unsigned char*)(size_t)(0x8E4CC0 + k * 20 + 6); } sprintf(fn, "%s.%u", sp, nf); if((df = fopen(fn, "wb"))){ fwrite(tab, 1, 26316 * 2, df); fclose(df); } free(tab); } } }   /* RD_DUMPSTR=<prefix>: per model id (load state, flags) of CStreamingInfo at traced frames 1..6 (A-B streaming hunt; counterpart NOTSA_LOCKSTEP_DUMPSTR) */
  { static const char* pp; static int ppi; if(!ppi){ ppi = 1; pp = getenv("RD_DUMPPN"); } if(pp && nf == 10){ char fn[512]; FILE* df; u32 a; sprintf(fn, "%s.%u", pp, nf); if((df = fopen(fn, "wb"))){ for(a = 0; a < 64; a++){ u32 nodes = U32(0x96F854 + a * 4); if(nodes){ u32 hd[3]; hd[0] = a; hd[1] = U32(0x970114 + a * 4); hd[2] = U32(0x970234 + a * 4); fwrite(hd, 4, 3, df); fwrite((void*)(size_t)nodes, 1, (hd[1] + hd[2]) * 28, df); } } fclose(df); } } }   /* RD_DUMPPN=<prefix>: path nodes of every loaded area at traced frame 10 (A-B population hunt; counterpart NOTSA_LOCKSTEP_DUMPPN) */
  if(g_pin & 64) { u32 pn_lo = 0, pn_hi = 0, pa; int rwc[3] = {0, 0, 0}; { static const u32 pools[3] = { 0xB74498, 0xB744A0, 0xB7449C }, strides[3] = { 0x38, 0x38, 0x19C }; u32 q, i; for(q = 0; q < 3; q++) __try { u32 pl = U32(pools[q]), base = U32(pl), map = U32(pl + 4), sz = U32(pl + 8); for(i = 0; i < sz && i < 20000; i++) if(!(*(unsigned char*)(size_t)(map + i) & 0x80) && U32(base + i * strides[q] + 0x18)) rwc[q]++; } __except(1) { } }  /* rw=<buildings>,<dummies>,<objects> with an RwObject (CEntity +0x18) */ for(pa = 0; pa < 64; pa++) if(U32(0x96F854 + pa * 4)) { if(pa < 32) pn_lo |= 1u << pa; else pn_hi |= 1u << (pa - 32); } /* pin bit 64: "D fc ..." debugging probes, same values as source/standalone/Lockstep.cpp (ignored by rd_diff.py) */
    fprintf(g_f, "D %u run=%d cd=%d cars=%08x,%08x,%08x,%08x perc=%08x,%08x,%08x,%08x zt=%d tw=%d ti=%d pk=%d,%d,%d bc=%d,%d,%d pn=%08x%08x rw=%d,%d,%d gd=%08x np=%08x,%08x,%08x,%08x pcnt=%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u\n", fc, (int)*(unsigned char*)0xB5F851, (int)*(signed char*)0x9690C0,
            U32(0xC0BC30), U32(0xC0BC34), U32(0xC0BC38), U32(0xC0BC3C), U32(0xC0BC4C), U32(0xC0BC50), U32(0xC0BC54), U32(0xC0BC58), (int)U32(0xC0BC6C), (int)U32(0xC0BC70), (int)U32(0xC0BC74), (int)*(short*)0x9788DA, (int)*(short*)(0x9788DA + 3 * 0x20), (int)*(short*)(0x9788DA + 0x23 * 0x20), (int)*(unsigned short*)0xBA8704, (int)*(unsigned short*)(0xBA8704 + 3 * 40), (int)*(unsigned short*)(0xBA8704 + 0x23 * 40), pn_hi, pn_lo, rwc[0], rwc[1], rwc[2], U32(0xB6F11C), U32(0xC0BC40), U32(0xC0BC44), U32(0xC0BC48), U32(0xC0E978), U32(0xC0EC24), U32(0xC0EC28), U32(0xC0EC2C), U32(0xC0EC30), U32(0xC0EC34), U32(0xC0EC38), U32(0xC0EC3C), U32(0xC0EC40), U32(0xC0EC44), U32(0xC0EC48), U32(0xC0EC4C), U32(0xC0EC50), U32(0xC0EC54), U32(0xC0EC58), U32(0xC0EC5C), U32(0xC0EC60), U32(0xC0EC64), U32(0xC0EC68), U32(0xC0EC6C), U32(0xC0EC70));
  }
  fprintf(g_f, "F %u %u %08x %u %08x %08x %08x %u %u %u %08x\n", fc, tms, g_seed, g_calls, *(u32*)&pos[0], *(u32*)&pos[1], *(u32*)&pos[2], hp, np, nv, sh);
  g_calls = 0; if((nf & 63) == 0) fflush(g_f);
}
/* Pinned CTimer clock. The Idle() frame lock (app_game.cpp, 0x53E930) spins until 14 ms of GetCurrentTimeInCycles() passed, so a clock frozen inside a frame would hang:
 * the reads made by CTimer::Update / CTimer::Initialise (the "frame reads") return anchor + fc*step, every other read anchor + (fc+1)*step ("end of the frame's slot").
 * Consecutive frames therefore differ by exactly `step` (>= 14) in both kinds, and the very first Idle of a game session (g_LastTickTime = 0) sees 16 ms at fc = 0. */
static u64 __cdecl my_timer(void){
  u32 ra = (u32)(size_t)_ReturnAddress();
  int upd = ra >= 0x561B10 && ra < 0x561C10, ini = ra >= 0x5617E0 && ra < 0x561890;
  if(upd) tick();   /* may jump fc / shift the anchor (pin 16), so fc is read after it */
  u32 fc = U32(0xB7CB4C), div = U32(0xB7CB2C);
  if(!(g_pin & 2)) return realq();
  if(g_started) { /* anchor fixed from the arm point on */ } else if(fc) g_anchor_set = 0; else if(!g_anchor_set){ g_anchor = realq(); g_anchor_set = 1; }
  return g_anchor + (u64)(fc + ((upd || ini) ? 0 : 1)) * g_step * div;
}
static u32 __cdecl my_pstimer(void){
  u32 fc = U32(0xB7CB4C);
  if((g_pin & 4) && fc) return 1000 + fc * g_step;
  { LARGE_INTEGER q, f; QueryPerformanceCounter(&q); QueryPerformanceFrequency(&f); return (u32)(q.QuadPart * 1000 / f.QuadPart); }
}
/* RDP94: private user-files dir + file-API guard (rd_userdir.h). RD_USERDIR=<dir> is REQUIRED: without it the process is killed before the exe starts. Guard log: <RD_OUT>.guard ("U api path" = access inside the
 * private dir, "B api path" = BLOCKED access to Documents / any "GTA San Andreas User Files" outside the private dir). */
#include "rd_userdir.h"
static FILE* g_gl; static u32 g_gnb, g_gnu;
static void glog(const char* tag, const char* api, const char* path){ if(!g_gl) return; fprintf(g_gl, "%s %s %s\n", tag, api, path ? path : "(null)"); fflush(g_gl); }
static int gchk(const char* api, const char* p){ if(rd_blocked(p)){ g_gnb++; glog("B", api, p); SetLastError(ERROR_ACCESS_DENIED); return 1; } { char l[1024]; rd_ud_norm(l, sizeof l, p ? p : ""); if(g_ud_privl[0] && strstr(l, g_ud_privl) == l && g_gnu++ < 400) glog("U", api, p); } return 0; }
static int gchkw(const char* api, const wchar_t* w){ char a[1024]; if(!w) return 0; if(!WideCharToMultiByte(CP_ACP, 0, w, -1, a, sizeof a, 0, 0)) a[0] = 0; return gchk(api, a); }
static HANDLE WINAPI g_CreateFileA(LPCSTR p, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES sa, DWORD c, DWORD f, HANDLE t){ if(gchk("CreateFileA", p)) return INVALID_HANDLE_VALUE; return CreateFileA(p, a, s, sa, c, f, t); }
static HANDLE WINAPI g_CreateFileW(LPCWSTR p, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES sa, DWORD c, DWORD f, HANDLE t){ if(gchkw("CreateFileW", p)) return INVALID_HANDLE_VALUE; return CreateFileW(p, a, s, sa, c, f, t); }
static BOOL WINAPI g_CreateDirectoryA(LPCSTR p, LPSECURITY_ATTRIBUTES sa){ if(gchk("CreateDirectoryA", p)) return FALSE; return CreateDirectoryA(p, sa); }
static BOOL WINAPI g_CreateDirectoryW(LPCWSTR p, LPSECURITY_ATTRIBUTES sa){ if(gchkw("CreateDirectoryW", p)) return FALSE; return CreateDirectoryW(p, sa); }
static BOOL WINAPI g_SetCurrentDirectoryA(LPCSTR p){ if(gchk("SetCurrentDirectoryA", p)) return FALSE; return SetCurrentDirectoryA(p); }
static BOOL WINAPI g_SetCurrentDirectoryW(LPCWSTR p){ if(gchkw("SetCurrentDirectoryW", p)) return FALSE; return SetCurrentDirectoryW(p); }
static BOOL WINAPI g_DeleteFileA(LPCSTR p){ if(gchk("DeleteFileA", p)) return FALSE; return DeleteFileA(p); }
static BOOL WINAPI g_DeleteFileW(LPCWSTR p){ if(gchkw("DeleteFileW", p)) return FALSE; return DeleteFileW(p); }
static HANDLE WINAPI g_FindFirstFileA(LPCSTR p, LPWIN32_FIND_DATAA d){ if(gchk("FindFirstFileA", p)) return INVALID_HANDLE_VALUE; return FindFirstFileA(p, d); }
static DWORD WINAPI g_GetFileAttributesA(LPCSTR p){ if(gchk("GetFileAttributesA", p)) return INVALID_FILE_ATTRIBUTES; return GetFileAttributesA(p); }
static BOOL WINAPI g_CopyFileA(LPCSTR a, LPCSTR b, BOOL f){ if(gchk("CopyFileA", a) || gchk("CopyFileA", b)) return FALSE; return CopyFileA(a, b, f); }
static BOOL WINAPI g_MoveFileA(LPCSTR a, LPCSTR b){ if(gchk("MoveFileA", a) || gchk("MoveFileA", b)) return FALSE; return MoveFileA(a, b); }
static int iat_patch(const char* fn, void* repl){   /* patch the exe image's import slot of kernel32!fn; 1 = patched */
  unsigned char* b = (unsigned char*)0x400000; IMAGE_DOS_HEADER* dh = (IMAGE_DOS_HEADER*)b; IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(b + dh->e_lfanew);
  IMAGE_DATA_DIRECTORY dd = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT]; IMAGE_IMPORT_DESCRIPTOR* d = (IMAGE_IMPORT_DESCRIPTOR*)(b + dd.VirtualAddress); int done = 0;
  for(; dd.VirtualAddress && d->Name; d++){
    if(_stricmp((const char*)(b + d->Name), "KERNEL32.dll")) continue;
    { IMAGE_THUNK_DATA* nm = (IMAGE_THUNK_DATA*)(b + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk)); IMAGE_THUNK_DATA* ft = (IMAGE_THUNK_DATA*)(b + d->FirstThunk);
      for(; nm->u1.AddressOfData; nm++, ft++){ if(nm->u1.Ordinal & 0x80000000u) continue; if(!strcmp((const char*)((IMAGE_IMPORT_BY_NAME*)(b + nm->u1.AddressOfData))->Name, fn)){ DWORD o; VirtualProtect(&ft->u1.Function, 4, PAGE_READWRITE, &o); ft->u1.Function = (DWORD)(size_t)repl; VirtualProtect(&ft->u1.Function, 4, o, &o); done = 1; } } }
  }
  return done;
}
static void rd_guard_install(void){
  static const struct { const char* n; void* f; } t[] = { {"CreateFileA", g_CreateFileA}, {"CreateFileW", g_CreateFileW}, {"CreateDirectoryA", g_CreateDirectoryA}, {"CreateDirectoryW", g_CreateDirectoryW}, {"SetCurrentDirectoryA", g_SetCurrentDirectoryA},
    {"SetCurrentDirectoryW", g_SetCurrentDirectoryW}, {"DeleteFileA", g_DeleteFileA}, {"DeleteFileW", g_DeleteFileW}, {"FindFirstFileA", g_FindFirstFileA}, {"GetFileAttributesA", g_GetFileAttributesA}, {"CopyFileA", g_CopyFileA}, {"MoveFileA", g_MoveFileA} };
  int i, ok = 0; char list[512]; list[0] = 0;
  for(i = 0; i < (int)(sizeof t / sizeof t[0]); i++){ int r = iat_patch(t[i].n, t[i].f); ok += r; if(r) { strcat(list, t[i].n); strcat(list, " "); } }
  if(g_gl) fprintf(g_gl, "I guard installed %d/%d: %s userdir=%s docs=%s\n", ok, (int)(sizeof t / sizeof t[0]), list, g_ud_private, g_ud_docs);
  if(!iat_patch("CreateFileA", g_CreateFileA)){ if(g_gl) fprintf(g_gl, "FATAL CreateFileA import not found\n"); TerminateProcess(GetCurrentProcess(), 4); }
}
/* forwarding stubs: the 7 vorbisFile imports of the exe go to vorbisFile_real.dll (a .def forwarder does not link under x86 here) */
static FARPROC g_fw[7];
static const char* const g_fwn[7] = {"ov_open_callbacks","ov_clear","ov_time_total","ov_time_tell","ov_read","ov_info","ov_time_seek"};
__declspec(naked) void __cdecl ov_open_callbacks(void){ __asm jmp dword ptr [g_fw+0] }
__declspec(naked) void __cdecl ov_clear(void){ __asm jmp dword ptr [g_fw+4] }
__declspec(naked) void __cdecl ov_time_total(void){ __asm jmp dword ptr [g_fw+8] }
__declspec(naked) void __cdecl ov_time_tell(void){ __asm jmp dword ptr [g_fw+12] }
__declspec(naked) void __cdecl ov_read(void){ __asm jmp dword ptr [g_fw+16] }
__declspec(naked) void __cdecl ov_info(void){ __asm jmp dword ptr [g_fw+20] }
__declspec(naked) void __cdecl ov_time_seek(void){ __asm jmp dword ptr [g_fw+24] }
static void patch(u32 at, void* to){ DWORD o; unsigned char* p = (unsigned char*)(size_t)at; VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &o); p[0] = 0xE9; *(int*)(p + 1) = (int)((size_t)to - (at + 5)); VirtualProtect(p, 5, o, &o); }
/* RD_BP=<hex address> RD_BPFC=<fc>: software breakpoint (int3 + vectored handler, re-armed by single-step) that logs "Z fc ncalls regs", "K" 72 stack dwords and "ST" the 80 FPU register bytes for traced frames fc and fc+1 (A-B hunt, inert without the env vars) */
static u32 g_bpa, g_bpfc, g_bprearm, g_bpn = 1; static unsigned char g_bpbyte;
static LONG CALLBACK bp_veh(EXCEPTION_POINTERS* ep){
  DWORD c = ep->ExceptionRecord->ExceptionCode; CONTEXT* x = ep->ContextRecord;
  if(c == EXCEPTION_BREAKPOINT && (u32)(size_t)ep->ExceptionRecord->ExceptionAddress == g_bpa){
    u32 fc = U32(0xB7CB4C), k; unsigned char* ra = (unsigned char*)x->FloatSave.RegisterArea;
    if(g_f && (fc >= g_bpfc && fc <= g_bpfc + g_bpn)){
      if(getenv("RD_BPGANG")){ u32 z = U32(0xC0BC68), j; fprintf(g_f, "X %u G type=%d model=%d zone=%08x gs=", fc, (int)U32(x->Edi), (int)x->Eax, z); for(j = 0; j < 10; j++) fprintf(g_f, "%s%u", j ? "," : "", (u32)*(unsigned char*)(size_t)(z + j)); fprintf(g_f, " ng="); for(j = 0; j < 10; j++) fprintf(g_f, "%s%u", j ? "," : "", U32(0xC0EC3C + 4 * j)); fprintf(g_f, " np=%08x\n", U32(0xC0BC48)); goto bp_done; }
      if(getenv("RD_BPINF")){ u32 ped = U32(x->Esp + 4), grp = U32(x->Esp + 8), ev = U32(x->Esp + 12); typedef int (__fastcall *GT)(void*, void*); int et = ev ? ((GT)(size_t)U32(U32(ev) + 4))((void*)(size_t)ev, 0) : -1; fprintf(g_f, "X %u I ra=%08x model=%u grp=%d evtype=%d\n", fc, U32(x->Esp), ped ? (u32)*(unsigned short*)(size_t)(ped + 0x22) : 0u, (int)(grp - 0xC09920) / 0x2d4, et); goto bp_done; }
      if(getenv("RD_BPSCAN")){ /* BP at 0x606739 (CEventScanner::ScanForPedPotentialCollisionEvents, after the candidate loop): ped=edi best=esi bestDistSq=[esp+0x90] */
        u32 ped = x->Edi, best = x->Esi, j, intel = U32(ped + 0x47C), mp, mb;
        mp = U32(ped + 0x14); fprintf(g_f, "X %u S ped=%08x m=%u pos=%08x,%08x,%08x spd=%08x,%08x,%08x fwd=%08x,%08x,%08x best=%08x bd=%08x ents=", fc, ped, (u32)*(unsigned short*)(size_t)(ped + 0x22), U32(mp + 0x30), U32(mp + 0x34), U32(mp + 0x38), U32(ped + 0x44), U32(ped + 0x48), U32(ped + 0x4C), U32(mp + 0x10), U32(mp + 0x14), U32(mp + 0x18), best, U32(x->Esp + 0x90));
        for(j = 0; j < 16; j++){ u32 e = U32(intel + 0x130 + 4 * j); if(e) fprintf(g_f, "%08x/%u/%u ", e, (u32)*(unsigned short*)(size_t)(e + 0x22), U32(e + 0x534)); }
        if(best){ mb = U32(best + 0x14); fprintf(g_f, " bpos=%08x,%08x,%08x bspd=%08x,%08x,%08x bfwd=%08x,%08x,%08x", U32(mb + 0x30), U32(mb + 0x34), U32(mb + 0x38), U32(best + 0x44), U32(best + 0x48), U32(best + 0x4C), U32(mb + 0x10), U32(mb + 0x14), U32(mb + 0x18)); }
        { u32 tk = 0, tt = 0; typedef u32 (__fastcall *GS)(void*, void*); typedef int (__fastcall *GT)(void*, void*); tk = intel ? ((GS)(size_t)0x6819D0)((void*)(size_t)(U32(ped + 0x47C) + 4), 0) : 0; if(tk){ tt = ((GT)(size_t)U32(U32(tk) + 0x10))((void*)(size_t)tk, 0); fprintf(g_f, " task=%u tw=", tt); for(j = 2; j < 10; j++) fprintf(g_f, "%08x,", U32(tk + 4 * j)); } fprintf(g_f, " rot=%08x,%08x,%08x", U32(ped + 0x558), U32(ped + 0x55C), U32(ped + 0x560));
          { u32 pi, d; typedef u32 (__fastcall *GU)(void*, void*); fprintf(g_f, " chain="); for(pi = 0; pi < 5; pi++){ u32 t = U32(U32(ped + 0x47C) + 4 + 4 * pi); fprintf(g_f, "|"); for(d = 0; t && d < 8; d++){ fprintf(g_f, "%d>", ((GT)(size_t)U32(U32(t) + 0x10))((void*)(size_t)t, 0)); t = ((GU)(size_t)U32(U32(t) + 8))((void*)(size_t)t, 0); } } } }
        fputc(10, g_f); goto bp_done; }
      if(getenv("RD_BPEVT")){ /* RD-AB-12: BP at CEventHandler::HandleEvents 0x4C3F10 (thiscall, ecx = handler = intel+0x34): "X fc E slot hist=nontemp,temp,stored n=<count> ev=type:prio:valid:tick,... pri=<top-level type of the 5 primary task slots>"; port counterpart: RD_EVTPROBE in EventHandler.cpp */
        u32 h = x->Ecx, ped = U32(h), intel = ped ? U32(ped + 0x47C) : 0, grp = h + 0x34, n = U32(grp + 8), j, pl = U32(0xB74490), base = U32(pl); typedef int (__fastcall *GT)(void*, void*); u32 hv[3];
        hv[0] = U32(h + 8); hv[1] = U32(h + 0xC); hv[2] = U32(h + 0x10);
        if(n > 16) n = 16;
        if(n || hv[0] || hv[1] || hv[2]){
          fprintf(g_f, "X %u E %u hist=", fc, (ped - base) / 0x7C4);
          for(j = 0; j < 3; j++){ u32 e = hv[j]; fprintf(g_f, "%s%d", j ? "," : "", e ? ((GT)(size_t)U32(U32(e) + 4))((void*)(size_t)e, 0) : -1); }
          fprintf(g_f, " n=%u ev=", n);
          for(j = 0; j < n; j++){ u32 e = U32(grp + 0xC + 4 * j); if(e) fprintf(g_f, "%d:%d:%u:%d,", ((GT)(size_t)U32(U32(e) + 4))((void*)(size_t)e, 0), ((GT)(size_t)U32(U32(e) + 8))((void*)(size_t)e, 0), (u32)*(unsigned char*)(size_t)(e + 8), (int)U32(e + 4)); else fprintf(g_f, "0,"); }
          fprintf(g_f, " pri="); for(j = 0; j < 5; j++){ u32 t = U32(intel + 4 + 4 * j); fprintf(g_f, "%s%d", j ? "," : "", t ? ((GT)(size_t)U32(U32(t) + 0x10))((void*)(size_t)t, 0) : -1); }
          fputc(10, g_f);
        }
        goto bp_done; }
      if(getenv("RD_BPPEC")){ /* RD-AB-14: BP at CPed::ProcessEntityCollision 0x5E2530 (thiscall ecx = ped, [esp+4] = entity, [esp+8] = colpoint array): "X fc P slot ent model type eflags pos.z ped.flags(+0x40) standing"; port counterpart: RD_PECPROBE in Ped.cpp */
        u32 ped = x->Ecx, ent = U32(x->Esp + 4), pl = U32(0xB74490), base = U32(pl), m = U32(ped + 0x14);
        fprintf(g_f, "X %u P %u ent=%u/%u/%08x z=%08x pf=%08x ce=%u e=%08x bi=%d\n", fc, (ped - base) / 0x7C4, (u32)*(unsigned short*)(size_t)(ent + 0x22), (u32)(*(unsigned char*)(size_t)(ent + 0x36) & 7), U32(ent + 0x1C), U32(m + 0x38), U32(ped + 0x40), U32(ped + 0x584) ? 1u : 0u, ent, (*(unsigned char*)(size_t)(ent + 0x36) & 7) == 1 ? (int)((ent - U32(U32(0xB74498))) / 0x38) : -1); goto bp_done; }
      if(getenv("RD_BPDTOR")){ /* RD-AB-14: BP at CEntity::~CEntity 0x535E90 (thiscall ecx = entity): "X fc D this model type flags ra" */
        u32 en = x->Ecx; fprintf(g_f, "X %u D e=%08x m=%u t=%u fl=%08x ra=%08x\n", fc, en, (u32)*(unsigned short*)(size_t)(en + 0x22), (u32)(*(unsigned char*)(size_t)(en + 0x36) & 7), U32(en + 0x1C), U32(x->Esp)); goto bp_done; }
      if(getenv("RD_BPIPL")){ /* RD-AB-14: BP at CIplStore::RemoveIpl 0x404B20 (cdecl, [esp+4] = slot): "X fc I slot name ra1 ra2"; port counterpart: RD_ENTPROBE in IplStore.cpp */
        typedef const char* (__cdecl *GN)(int); int sl = (int)U32(x->Esp + 4); fprintf(g_f, "X %u I %d %s ra=%08x,%08x\n", fc, sl, ((GN)(size_t)0x404A60)(sl), U32(x->Esp), U32(x->Esp + 0x20)); goto bp_done; }
      if(getenv("RD_BPREQ")){ /* RD-AB-14: BP at CStreaming::LoadScene 0x40EB70: the requested list walked as the loop at 0x40EBD2..0x40EC4D does (end->prev): "X fc Q id/flags6,..." ; port counterpart: RD_ENTPROBE in Streaming.cpp */
        u32 ecx = U32(0x8E4C54), end = U32(0x8E4C58), base = U32(0x9654B4), n = 0; int ax = (int)(short)*(unsigned short*)(size_t)(ecx + 2); u32 it = ax == -1 ? 0 : base + ax * 20;
        fprintf(g_f, "X %u Q from=%08x ", fc, it); while(it != end && n < 4000){ int pv = (int)(short)*(unsigned short*)(size_t)(it + 2); fprintf(g_f, "%u/%02x,", (it - 0x8E4CC0) / 20, (u32)*(unsigned char*)(size_t)(it + 6)); it = pv == -1 ? 0 : base + pv * 20; n++; } fprintf(g_f, " n=%u\n", n); goto bp_done; }
      if(getenv("RD_BPIPLS")){ /* RD-AB-14: BP at 0x405355 (CIplStore::LoadIpls, start of the slot loop after SetIplsRequired): "X fc L slot:loaded,loadRequested,disableDyn,ignore ..." for slots 1..255 that are valid and (loaded or loadRequested); port counterpart: RD_ENTPROBE in IplStore.cpp */
        u32 pl = U32(0x8E3FB0), ob = U32(pl), mp = U32(pl + 4), i; fprintf(g_f, "X %u L ", fc); for(i = 1; i < 256; i++){ u32 e = ob + i * 0x34; unsigned char ld = *(unsigned char*)(size_t)(e + 0x2D), rq = *(unsigned char*)(size_t)(e + 0x2E), dd = *(unsigned char*)(size_t)(e + 0x2F), ig = *(unsigned char*)(size_t)(e + 0x30); if((*(signed char*)(size_t)(mp + i)) < 0) continue; if(ld || rq || dd) fprintf(g_f, "%u:%u%u%u%u ", i, ld, rq, dd, ig); } fprintf(g_f, "\n"); goto bp_done; }
      if(getenv("RD_BPGF")){ /* RD-AB-15: BP at CTaskComplexGangFollower::ControlSubTask 0x662A10 (thiscall ecx = task, [esp+4] = ped): "X fc G pedslot ld=leaderslot grp=group sub=subtasktype mis=group+0x2d0 fl=task+0x3d cnt=CountMembers"; port counterpart: RD_ENTPROBE in TaskComplexGangFollower.cpp */
        u32 t = x->Ecx, ped = U32(x->Esp + 4), pl = U32(0xB74490), base = U32(pl), grp = U32(t + 0xC), ld = U32(t + 0x10), sub = U32(t + 8); typedef int (__fastcall *GT)(void*, void*); typedef int (__fastcall *GC)(void*);
        int st = sub ? ((GT)(size_t)U32(U32(sub) + 0x10))((void*)(size_t)sub, 0) : -1, cnt = grp ? ((GC)(size_t)0x5F6A50)((void*)(size_t)(grp + 8)) : -1;
        fprintf(g_f, "X %u G %u ld=%d grp=%d sub=%d mis=%u fl=%02x cnt=%d\n", fc, (ped - base) / 0x7C4, ld ? (int)((ld - base) / 0x7C4) : -1, grp ? (int)((grp - 0xC09920) / 0x2d4) : -1, st, grp ? (u32)*(unsigned char*)(size_t)(grp + 0x2d0) : 9u, (u32)*(unsigned char*)(size_t)(t + 0x3d), cnt); goto bp_done; }
      if(getenv("RD_BPPP")){ /* RD-AB-15: BP at 0x681D0B (CTaskManager::ManageTasks, right after the leaf task ProcessPed returned; esi = manager, ebp = leaf task, al = result): "X fc T pedslot leaftype result" ; port counterpart: RD_ENTPROBE in TaskManager.cpp */
        u32 pd = U32(x->Esi + 0x2C), pl = U32(0xB74490), base = U32(pl), lt = x->Ebp; typedef int (__fastcall *GT)(void*, void*); int ty = lt ? ((GT)(size_t)U32(U32(lt) + 0x10))((void*)(size_t)lt, 0) : -1;
        fprintf(g_f, "X %u T %u %d %u", fc, (pd - base) / 0x7C4, ty, (u32)(x->Eax & 0xFF)); if(ty == 900){ u32 k2, m = U32(pd + 0x14); fprintf(g_f, " pos=%08x,%08x,%08x raw", U32(m + 0x30), U32(m + 0x34), U32(m + 0x38)); for(k2 = 2; k2 < 20; k2++) fprintf(g_f, " %08x", U32(lt + k2 * 4)); } fputc(10, g_f); goto bp_done; }
      if(getenv("RD_BPAFF")){ /* RD-AB-12: BP at CEventPedCollisionWithPed::AffectsPed 0x4ACB10 (thiscall ecx = event, [esp+4] = ped): "X fc W slot vslot ms vms vsc vel fwd flags(ped+0x468..0x474) vflags health attached"; port counterpart: RD_EVTPROBE in EventPedCollisionWithPed.cpp */
        u32 ev = x->Ecx, ped = U32(x->Esp + 4), vic = U32(ev + 0x14), pl = U32(0xB74490), base = U32(pl), m = U32(ped + 0x14), vi = vic ? U32(vic + 0x47C) : 0, j;
        fprintf(g_f, "X %u W %u %d ms=%d vms=%d vsc=%d vel=%08x,%08x,%08x fwd=%08x,%08x,%08x fl=", fc, (ped - base) / 0x7C4, vic ? (int)((vic - base) / 0x7C4) : -1, (int)*(short*)(size_t)(ev + 0x30), (int)*(short*)(size_t)(ev + 0x32), vi ? (int)U32(vi + 0x274) : -1, U32(ev + 0x18), U32(ev + 0x1C), U32(ev + 0x20), U32(m + 0x10), U32(m + 0x14), U32(m + 0x18));
        for(j = 0; j < 4; j++) fprintf(g_f, "%08x,", U32(ped + 0x468 + 4 * j)); fprintf(g_f, " vfl="); for(j = 0; j < 4 && vic; j++) fprintf(g_f, "%08x,", U32(vic + 0x468 + 4 * j));
        fprintf(g_f, " hp=%08x att=%u vpt=%d", U32(ped + 0x540), U32(ped + 0xFC) ? 1u : 0u, vic ? (int)U32(vic + 0x4C4) : -1); fputc(10, g_f); goto bp_done; }
      if(getenv("RD_BPARG")){ u32 q = U32(x->Esp + 4); fprintf(g_f, "A %u ra=%08x this=%08x p=%08x,%08x,%08x", fc, U32(x->Esp), x->Ecx, U32(q), U32(q + 4), U32(q + 8)); if(getenv("RD_BPARG")[0] == 0x32){ u32 vp = U32(q + 0x14); fprintf(g_f, " evt_victim_model=%u", vp ? (u32)*(unsigned short*)(size_t)(vp + 0x22) : 9999u); } /* RD_BPARG=2: also the model of the CEventPedCollisionWithPed victim (event +0x14) */ fputc(10, g_f); goto bp_done; }
      fprintf(g_f, "Z %u %u eip=%08x eax=%08x ebx=%08x ecx=%08x edx=%08x esi=%08x edi=%08x ebp=%08x esp=%08x fl=%08x\n", fc, g_calls, g_bpa, x->Eax, x->Ebx, x->Ecx, x->Edx, x->Esi, x->Edi, x->Ebp, x->Esp, x->ContextFlags);
      if(getenv("RD_BPMEM")){ u32 t = x->Ecx, m = U32(t + 0x14); fprintf(g_f, "M %u this=%08x model=%u pos=%08x,%08x,%08x raw", fc, t, (u32)*(unsigned short*)(size_t)(t + 0x22), U32(m + 0x30), U32(m + 0x34), U32(m + 0x38)); { const char* mn = getenv("RD_BPMEMN"); u32 nn = mn ? (u32)atoi(mn) : 64; for(k = 0; k < nn; k++) fprintf(g_f, " %08x", U32(t + 0x1C + k * 4)); } fputc(10, g_f); }
      if(getenv("RD_BPMI")){ u32 t = x->Ecx, mi = U32(0xA9B0C8 + 4 * (u32)*(unsigned short*)(size_t)(t + 0x22)), j; fprintf(g_f, "N %u mi=%08x", fc, mi); for(k = 0; k < 24; k++){ u32 v = U32(mi + k * 4); fprintf(g_f, " [%02x]%08x", k * 4, v); if(v > 0x400000 && !(v & 3) && k > 2 && !IsBadReadPtr((void*)(size_t)v, 24)){ fprintf(g_f, "{"); for(j = 0; j < 6; j++) fprintf(g_f, "%08x ", U32(v + j * 4)); fprintf(g_f, "}"); } } fputc(10, g_f); }
      fprintf(g_f, "K"); for(k = 0; k < 72; k++) fprintf(g_f, " %08x", U32(x->Esp + k * 4)); fprintf(g_f, "\nST"); for(k = 0; k < 80; k++) fprintf(g_f, " %02x", ra[k]); fprintf(g_f, " sw=%04x tw=%04x\n", (u32)x->FloatSave.StatusWord & 0xFFFF, (u32)x->FloatSave.TagWord & 0xFFFF);
    }
    bp_done:
    *(unsigned char*)(size_t)g_bpa = g_bpbyte; x->Eip = g_bpa; x->EFlags |= 0x100; g_bprearm = 1; return EXCEPTION_CONTINUE_EXECUTION;
  }
  if(c == EXCEPTION_SINGLE_STEP && g_bprearm){ g_bprearm = 0; *(unsigned char*)(size_t)g_bpa = 0xCC; return EXCEPTION_CONTINUE_EXECUTION; }
  return EXCEPTION_CONTINUE_SEARCH;
}
/* RD-AB-16: RD_BPS=<hex addr>:<c|s>[,..] RD_PSFC=<fc> RD_PSN=<n> RD_PSSLOT=<ped pool slot> RD_PSN489: several software breakpoints inside a CPed method; the ped is ecx (c) or esi (s) at the address. For traced frames fc..fc+n and the ped in the slot logs
 * "X fc U <hex addr> pos=<matrix pos bits> raw <489 dwords from ped+0x1C>"; port counterpart: RdPedDump in Ped.cpp (RD_ENTPROBE). Compare with ucmp.py. */
static u32 g_psa[8], g_psfc, g_psn = 1, g_pslot = 8, g_psrearm = 0xFFFF; static char g_psr[8]; static unsigned char g_psb[8]; static int g_psc;
static LONG CALLBACK ps_veh(EXCEPTION_POINTERS* ep){
  DWORD c = ep->ExceptionRecord->ExceptionCode; CONTEXT* x = ep->ContextRecord; int i;
  if(c == EXCEPTION_BREAKPOINT){
    for(i = 0; i < g_psc; i++) if((u32)(size_t)ep->ExceptionRecord->ExceptionAddress == g_psa[i]){
      u32 fc = U32(0xB7CB4C), k, t = g_psr[i] == 's' ? x->Esi : x->Ecx, base = U32(U32(0xB74490)), m = U32(t + 0x14);
      if(g_f && fc >= g_psfc && fc <= g_psfc + g_psn && t >= base && (t - base) / 0x7C4 == g_pslot){
        if(getenv("RD_PSLITE")){ fprintf(g_f, "X %u V %x pos=%08x,%08x,%08x spd=%08x,%08x,%08x ra=%08x\n", fc, g_psa[i], U32(m + 0x30), U32(m + 0x34), U32(m + 0x38), U32(t + 0x44), U32(t + 0x48), U32(t + 0x4C), U32(x->Esp)); goto ps_done; }
        fprintf(g_f, "X %u U %x pos=%08x,%08x,%08x raw", fc, g_psa[i], U32(m + 0x30), U32(m + 0x34), U32(m + 0x38)); for(k = 0; k < 489; k++) fprintf(g_f, " %08x", U32(t + 0x1C + k * 4)); fputc(10, g_f);
      }
      ps_done:
      *(unsigned char*)(size_t)g_psa[i] = g_psb[i]; x->Eip = g_psa[i]; x->EFlags |= 0x100; g_psrearm = i; return EXCEPTION_CONTINUE_EXECUTION;
    }
  }
  if(c == EXCEPTION_SINGLE_STEP && g_psrearm != 0xFFFF){ *(unsigned char*)(size_t)g_psa[g_psrearm] = 0xCC; g_psrearm = 0xFFFF; return EXCEPTION_CONTINUE_EXECUTION; }
  return EXCEPTION_CONTINUE_SEARCH;
}
/* RD-AB-13: RD_WATCH=<hex addr of a 16-bit global> RD_WFC=<fc> RD_WN=<n>: hardware write watchpoint (DR0, len 2) on the main thread, set by a helper thread (cannot wait inside DllMain).
 * Every write in traced frames fc..fc+n logs "V fc newvalue eip <call-site candidates on the stack>" (eip = the instruction after the write; for CWorld::ms_nCurrentScanCode 0xB7CD78 the inlined AdvanceCurrentScanCode). */
static u32 g_wfc, g_wn = 1; static HANDLE g_wth; static u32 g_wa; static int g_wdyn = -1; static u32 g_wdoff, g_wlen = 2; /* RD-AB-17: RD_WPED=1 makes RD_WDYN=<ped pool slot>:<hex offset> an offset into the ped's matrix (ped+0x14 deref; RD_WLEN=4, offset 0x30 = x) */ /* RD-AB-14: RD_WDYN=<building pool slot>:<hex offset> RD_WLEN=1|2|4 - the watch address is resolved from the building pool once the frame counter reaches RD_WFC-3 */
static LONG CALLBACK w_veh(EXCEPTION_POINTERS* ep){
  CONTEXT* x = ep->ContextRecord;
  if(ep->ExceptionRecord->ExceptionCode == EXCEPTION_SINGLE_STEP && (x->Dr6 & 1)){
    u32 fc = U32(0xB7CB4C), i, n = 0; x->Dr6 = 0;
    if(g_f && fc >= g_wfc && fc <= g_wfc + g_wn){
      fprintf(g_f, "V %u %u %08x:", fc, g_wlen == 4 ? *(volatile u32*)(size_t)g_wa : (u32)*(volatile unsigned short*)(size_t)g_wa, (u32)x->Eip);
      for(i = 0; i < 200 && n < 10; i++){ u32 v = 0; __try { v = U32(x->Esp + 4 * i); if(v > 0x401006 && v < 0x850000){ unsigned char* c = (unsigned char*)(size_t)v; if(c[-5] == 0xE8 || c[-6] == 0xFF || c[-3] == 0xFF || c[-2] == 0xFF){ fprintf(g_f, " %08x", v); n++; } } } __except(1) { break; } }
      fputc(10, g_f);
    }
    return EXCEPTION_CONTINUE_EXECUTION;
  }
  return EXCEPTION_CONTINUE_SEARCH;
}
static DWORD WINAPI w_thread(LPVOID p){ CONTEXT cx; (void)p; if(g_wdyn >= 0){ for(;;){ u32 fc = U32(0xB7CB4C), pl = U32(0xB74498); if(pl && U32(pl) && fc + 3 >= g_wfc && fc < 0x7FFFFFFF && fc >= 0x100000){ if(getenv("RD_WPED")){ u32 pp = U32(0xB74490), pb = pp ? U32(pp) : 0, mx = pb ? U32(pb + g_wdyn * 0x7C4 + 0x14) : 0; if(!mx){ Sleep(1); continue; } g_wa = mx + g_wdoff; break; } g_wa = g_wdoff == 0xFFFF ? U32(U32(pl) + 4) + g_wdyn : U32(pl) + g_wdyn * 0x38 + g_wdoff; break; } Sleep(1); } } SuspendThread(g_wth); cx.ContextFlags = CONTEXT_DEBUG_REGISTERS; if(GetThreadContext(g_wth, &cx)){ cx.Dr0 = g_wa; cx.Dr6 = 0; cx.Dr7 = 1 | (1 << 16) | ((g_wlen == 4 ? 3u : g_wlen == 2 ? 1u : 0u) << 18); SetThreadContext(g_wth, &cx); } ResumeThread(g_wth); return 0; }
BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID r){
  if(why == DLL_PROCESS_ATTACH){
    const char* e; HMODULE rv = LoadLibraryA("vorbisFile_real.dll"); int i; for(i = 0; i < 7; i++) g_fw[i] = rv ? GetProcAddress(rv, g_fwn[i]) : 0;
    if((e = getenv("RD_PIN"))) g_pin = strtoul(e, 0, 0);
    if((e = getenv("RD_STEP"))) g_step = atoi(e);
    if((e = getenv("RD_MAXF"))) g_maxf = atoi(e);
    if((e = getenv("RD_RLOG"))) g_rlog = atoi(e);
    if((e = getenv("RD_RSTACK"))) sscanf(e, "%x-%x", &g_rs_lo, &g_rs_hi);
    if((e = getenv("RD_RFROM"))) g_rfrom = atoi(e);
    if((e = getenv("RD_OUT"))) g_f = fopen(e, "w");
    if((e = getenv("RD_INPUT")) && *e) rd_input_load(e);   /* RD-INPUT */
    if((e = getenv("RD_CMD")) && *e) rd_cmd_load(e);       /* RD-MISSION (rd_cmd.h) */
    if(GetModuleHandleA(0) != (HMODULE)0x400000) return TRUE; /* not the original image */
    { const char* ud = getenv("RD_USERDIR"); char gp[600]; /* RDP94: no RD_USERDIR = no original exe (it would read/write Documents\GTA San Andreas User Files) */
      if(!ud || !*ud || !strchr(ud, ':') || !_strnicmp(ud, "C:\\Users\\littl\\Documents", 24) || strstr(ud, "San Andreas User Files")){ if(g_f){ fprintf(g_f, "FATAL RD_USERDIR missing or unsafe\n"); fflush(g_f); } TerminateProcess(GetCurrentProcess(), 3); return TRUE; }
      rd_ud_init(ud, getenv("USERPROFILE")); if((e = getenv("RD_OUT"))){ _snprintf(gp, sizeof gp, "%s.guard", e); gp[599] = 0; g_gl = fopen(gp, "w"); }
      rd_guard_install(); patch(0x744FB0, rd_userdirs);
      if(getenv("RD_SELFTEST")){ /* RDP94 proof run: the exe image is mapped, hooks installed, NO game code has run (DllMain of a static import precedes the entry point): call the exe's own import slot and the patched
        * function exactly as the game would, log the result, kill the process before the entry point. Needs RD_OUT (the .guard file). */
        typedef HANDLE (WINAPI *CFA)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE); typedef char* (__cdecl *UD)(void);
        unsigned char* p = (unsigned char*)0x744FB0; CFA slot = 0; char dp[600]; HANDLE hh; char* r; u32 k;
        { unsigned char* b = (unsigned char*)0x400000; IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(b + ((IMAGE_DOS_HEADER*)b)->e_lfanew); IMAGE_IMPORT_DESCRIPTOR* d = (IMAGE_IMPORT_DESCRIPTOR*)(b + nt->OptionalHeader.DataDirectory[1].VirtualAddress);
          for(; d->Name; d++){ if(_stricmp((const char*)(b + d->Name), "KERNEL32.dll")) continue; { IMAGE_THUNK_DATA* nm = (IMAGE_THUNK_DATA*)(b + d->OriginalFirstThunk), *ft = (IMAGE_THUNK_DATA*)(b + d->FirstThunk);
            for(; nm->u1.AddressOfData; nm++, ft++) if(!(nm->u1.Ordinal & 0x80000000u) && !strcmp((const char*)((IMAGE_IMPORT_BY_NAME*)(b + nm->u1.AddressOfData))->Name, "CreateFileA")) slot = (CFA)(size_t)ft->u1.Function; } } }
        fprintf(g_gl, "S hook 744FB0 bytes %02x %02x%02x%02x%02x (expect e9 ...) -> target %08x (rd_userdirs %08x)\n", p[0], p[1], p[2], p[3], p[4], (u32)(size_t)(p + 5 + *(int*)(p + 1)), (u32)(size_t)rd_userdirs);
        fprintf(g_gl, "S exe CreateFileA import slot -> %08x (guard %08x, kernel32 %08x)\n", (u32)(size_t)slot, (u32)(size_t)g_CreateFileA, (u32)(size_t)GetProcAddress(GetModuleHandleA("kernel32.dll"), "CreateFileA"));
        r = ((UD)(size_t)0x744FB0)(); fprintf(g_gl, "S 0x744FB0() = %s ; gallery=%s ; tracks=%s\n", r, (char*)0xC92268, (char*)0xC92168);
        { const char* up = getenv("USERPROFILE"); _snprintf(dp, sizeof dp, "%s\\Documents\\GTA San Andreas User Files\\gta_sa.set", up ? up : "C:\\Users\\x"); dp[599] = 0; }
        hh = slot ? slot(dp, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, 0, 0) : INVALID_HANDLE_VALUE;   /* read-only open of the user's real gta_sa.set through the exe's slot: must be refused */
        fprintf(g_gl, "S open Documents gta_sa.set via exe slot: %s (blocked count %u)\n", hh == INVALID_HANDLE_VALUE ? "REFUSED" : "OPENED!!", g_gnb); if(hh != INVALID_HANDLE_VALUE) CloseHandle(hh);
        for(k = 0; k < 1; k++) fflush(g_gl); fclose(g_gl); TerminateProcess(GetCurrentProcess(), 0); }
    }
    if((e = getenv("RD_BP"))){ DWORD o; g_bpa = strtoul(e, 0, 16); if((e = getenv("RD_BPFC"))) g_bpfc = atoi(e); if((e = getenv("RD_BPN"))) g_bpn = atoi(e); g_bpbyte = *(unsigned char*)(size_t)g_bpa; VirtualProtect((void*)(size_t)g_bpa, 1, PAGE_EXECUTE_READWRITE, &o); AddVectoredExceptionHandler(1, bp_veh); *(unsigned char*)(size_t)g_bpa = 0xCC; }
    if((e = getenv("RD_BPS"))){ char* q = _strdup(e); char* tok = strtok(q, ","); DWORD o; if((e = getenv("RD_PSFC"))) g_psfc = atoi(e); if((e = getenv("RD_PSN"))) g_psn = atoi(e); if((e = getenv("RD_PSSLOT"))) g_pslot = atoi(e);
      AddVectoredExceptionHandler(1, ps_veh); while(tok && g_psc < 8){ g_psa[g_psc] = strtoul(tok, 0, 16); g_psr[g_psc] = strchr(tok, 58) ? strchr(tok, 58)[1] : 'c'; g_psb[g_psc] = *(unsigned char*)(size_t)g_psa[g_psc]; VirtualProtect((void*)(size_t)g_psa[g_psc], 1, PAGE_EXECUTE_READWRITE, &o); *(unsigned char*)(size_t)g_psa[g_psc] = 0xCC; g_psc++; tok = strtok(0, ","); } }
    if((e = getenv("RD_WATCH"))){ HANDLE h = 0; g_wa = strtoul(e, 0, 16); if((e = getenv("RD_WDYN"))){ g_wdyn = atoi(e); g_wdoff = strtoul(strchr(e, 58) + 1, 0, 16); } if((e = getenv("RD_WLEN"))) g_wlen = atoi(e); if((e = getenv("RD_WFC"))) g_wfc = atoi(e); if((e = getenv("RD_WN"))) g_wn = atoi(e); AddVectoredExceptionHandler(1, w_veh);
      DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &g_wth, THREAD_ALL_ACCESS, FALSE, 0); h = CreateThread(0, 0, w_thread, 0, 0, 0); (void)h; }
    patch(0x821B1E, my_rand); patch(0x821B11, my_srand); patch(0x5617A0, my_timer); patch(0x745270, my_pstimer);
    if(g_pin & 512){ DWORD o; unsigned char* p = (unsigned char*)0x507750; VirtualProtect(p, 1, PAGE_EXECUTE_READWRITE, &o); p[0] = 0xC3; VirtualProtect(p, 1, o, &o); } /* pin bit 512: CAudioEngine::Service() (0x507750, thiscall, no stack args) = ret, as Lockstep.cpp NoAudio() in the port (= NOTSA_RR_NOAUDIO of the RR harness) */
  } else if(why == DLL_PROCESS_DETACH && g_f) fflush(g_f);
  return TRUE;
}
