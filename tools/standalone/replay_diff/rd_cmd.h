/* RD-MISSION (rdin98): frame-indexed stand commands of the REPLAY-DIFF harness, ORIGINAL exe leg (included by rd_orig.c after rd_input.h). Counterpart of source/standalone/LockstepCmd.cpp (port leg). See RD_MISSION.md.
 * RD_CMD=<file.rdin.cmd> (text, written by rdin_compile.py next to the .rdin): '#' comment lines, then "<frame> <name>[:arg...]" per line, ascending, each executed ONCE at the lockstep tick of that frame
 * (frame 0 = the arm frame), right after the pad injection of rd_input_apply and before CGame::Process (the parity "injector pump" position). Inert without the variable.
 * Commands: mission:N  = the port's `mission:N` stand command (SDLWrapper.cpp InjMissionTry -> MissionDebugModule.cpp NotsaInjectStartMission, the "free start" of main.scm mission N), as calls into exe functions:
 *   try (every tick until it starts): IsPlayerOnAMission 0x464D50 && FailCurrentMission(0xA444B0)==0 -> [cutscene loaded (0xB5F84C == 2): CCutsceneMgr::DeleteCutsceneData 0x4D5ED0], FailCurrentMission = 2;
 *   if FailCurrentMission > 0 || IsPlayerOnAMission -> retry next tick; else start: bPlayerIsOffTheMap(0xA444A4)=0, CGame::currArea(0xB72914)=0, player ped (0xB7CD98) area code (+0x2F)=0,
 *   [currArea==0: ped->m_pEnex (+0x78C)=0, CEntryExitManager::ms_entryExitStackPosn (0x96A7C4)=0, CTimeCycle::StopExtraColour 0x55FF20(0)], CMissionCleanup::Process 0x468560 (this = CTheScripts::MissionCleanUp 0xA90850),
 *   offset = CTheScripts::MultiScriptArray[N] (0xA444C8), CFileMgr::ChangeDir 0x538730("\\"), SetDir 0x5387D0(""), OpenFile 0x538900("data\\script\\main.scm","rb"), Seek 0x538990, Read 0x538950 (69000 bytes -> MissionBlock 0xA7A6A0),
 *   CloseFile 0x5389D0, then InitializeAndStartNewScript: WipeLocalVariableMemoryForMissionScript 0x464BB0, StartNewScript 0x464C20(MissionBlock), script+0xC6 (m_UsesMissionCleanup)=1, +0xDC (m_ThisMustBeTheOnlyMissionRunning)=1,
 *   +0x10 (m_BaseIP)=MissionBlock, bAlreadyRunningAMissionScript (0xA444B1)=1, CGameLogic::ClearSkip 0x441560(0). (CTimer::Suspend/Resume of the port path only act when CTimer::m_sbEnableTimeDebug, never in these runs: omitted.)
 * Trace lines: "C k <text>" per executed command / mission-start event, "M k onm fail cut" per tick (ignored by rd_diff.py). */
typedef struct { u32 f; char s[120]; } rdcmd_rec;
static rdcmd_rec* g_cm; static u32 g_cm_n, g_cm_i; static int g_cm_on, g_ms_pend = -1;
static void rd_cmd_load(const char* path){
  FILE* f = fopen(path, "r"); char line[512]; u32 cap = 0;
  if(!f){ if(g_f){ fprintf(g_f, "FATAL RD_CMD cannot open %s\n", path); fflush(g_f); } return; }
  while(fgets(line, sizeof line, f)){
    char* q = line; char* e; rdcmd_rec r; size_t n;
    if(line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;
    memset(&r, 0, sizeof r); r.f = strtoul(q, &e, 10); q = e; while(*q == ' ') q++;
    n = strcspn(q, "\r\n"); if(n >= sizeof r.s) n = sizeof r.s - 1; memcpy(r.s, q, n); r.s[n] = 0;
    if(g_cm_n == cap){ cap = cap ? cap * 2 : 16; g_cm = (rdcmd_rec*)realloc(g_cm, cap * sizeof(rdcmd_rec)); }
    g_cm[g_cm_n++] = r;
  }
  fclose(f); g_cm_on = g_cm_n != 0;
}
typedef unsigned char (__cdecl *rdc_fb)(void);
typedef void (__cdecl *rdc_fv)(void);
typedef void (__cdecl *rdc_fc)(const char*);
typedef void (__cdecl *rdc_fz)(char);
typedef void* (__cdecl *rdc_fopen)(const char*, const char*);
typedef int (__cdecl *rdc_fseek)(void*, int, int);
typedef int (__cdecl *rdc_fread)(void*, void*, int);
typedef void (__cdecl *rdc_fclose)(void*);
typedef void* (__cdecl *rdc_fss)(void*);
typedef void (__fastcall *rdc_fth)(void*, void*);
static int rd_start_mission(u32 k, int id){
  u32 ped = U32(0xB7CD98), off; void* file; unsigned char* scr;
  *(volatile unsigned char*)0xA444A4 = 0;                 /* CTheScripts::bPlayerIsOffTheMap */
  U32(0xB72914) = 0;                                      /* CGame::currArea = AREA_CODE_NORMAL_WORLD */
  if(ped) *(volatile unsigned char*)(size_t)(ped + 0x2F) = 0;   /* FindPlayerPed()->SetAreaCode(NORMAL_WORLD) */
  if(U32(0xB72914) == 0){ if(ped) U32(ped + 0x78C) = 0; U32(0x96A7C4) = 0; ((rdc_fz)0x55FF20)(0); }
  ((rdc_fth)0x468560)((void*)0xA90850, 0);                /* CTheScripts::MissionCleanUp.Process() */
  off = U32(0xA444C8 + 4 * (u32)id);
  ((rdc_fc)0x538730)("\\"); ((rdc_fc)0x5387D0)("");
  file = ((rdc_fopen)0x538900)("data\\script\\main.scm", "rb");
  if(file){ ((rdc_fseek)0x538990)(file, (int)off, 0); ((rdc_fread)0x538950)(file, (void*)0xA7A6A0, 69000); ((rdc_fclose)0x5389D0)(file); }
  if(g_f) fprintf(g_f, "C %u mission:%d start offset=%u file=%d first=%02x%02x%02x%02x%02x%02x%02x%02x\n", k, id, off, file != 0, *(unsigned char*)0xA7A6A0, *(unsigned char*)0xA7A6A1, *(unsigned char*)0xA7A6A2, *(unsigned char*)0xA7A6A3, *(unsigned char*)0xA7A6A4, *(unsigned char*)0xA7A6A5, *(unsigned char*)0xA7A6A6, *(unsigned char*)0xA7A6A7);
  ((rdc_fv)0x464BB0)();                                   /* WipeLocalVariableMemoryForMissionScript */
  scr = (unsigned char*)((rdc_fss)0x464C20)((void*)0xA7A6A0);   /* StartNewScript(MissionBlock) */
  scr[0xC6] = 1; scr[0xDC] = 1; *(u32*)(scr + 0x10) = 0xA7A6A0;   /* m_UsesMissionCleanup, m_ThisMustBeTheOnlyMissionRunning, m_BaseIP */
  *(volatile unsigned char*)0xA444B1 = 1;                 /* CTheScripts::bAlreadyRunningAMissionScript */
  ((rdc_fz)0x441560)(0);                                  /* CGameLogic::ClearSkip(false) */
  return 1;
}
static int rd_mission_try(u32 k){
  volatile signed char* fail = (volatile signed char*)0xA444B0;
  if(((rdc_fb)0x464D50)() && *fail == 0){ int cut = U32(0xB5F84C) == 2; if(cut) ((rdc_fv)0x4D5ED0)(); *fail = 2; if(g_f) fprintf(g_f, "C %u mission: a mission is running: failing it first (cutscene deleted=%d)\n", k, cut); }
  if(*fail > 0 || ((rdc_fb)0x464D50)()) return 0;
  return rd_start_mission(k, g_ms_pend);
}
/* k = 0-based traced frame (0 = the arm frame); called from tick() after rd_input_apply */
static void rd_cmd_apply(u32 k){
  if(!g_cm_on) return;
  __try {
    while(g_cm_i < g_cm_n && g_cm[g_cm_i].f <= k){
      const char* s = g_cm[g_cm_i].s; g_cm_i++;
      if(!strncmp(s, "mission:", 8)){ g_ms_pend = atoi(s + 8); if(g_f) fprintf(g_f, "C %u %s\n", k, s); }
      else if(g_f) fprintf(g_f, "C %u UNKNOWN %s\n", k, s);
    }
    if(g_ms_pend >= 0 && rd_mission_try(k)) g_ms_pend = -1;
  } __except(1) { if(g_f) fprintf(g_f, "C %u EXCEPTION in cmd\n", k); }
  if(g_f) fprintf(g_f, "M %u %d %d %d\n", k, (int)((rdc_fb)0x464D50)(), (int)*(volatile signed char*)0xA444B0, (int)U32(0xB5F84C));
}
