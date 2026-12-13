/* RD-INPUT: frame-indexed pad replay of the REPLAY-DIFF harness, ORIGINAL exe leg (included by rd_orig.c). Counterpart of source/standalone/LockstepInput.cpp (port leg). See RD_INPUT.md.
 * RD_INPUT=<file.rdin> (text, written by rdin_compile.py): '#' comment lines, then "<frame> <24 int16>" per line, ascending, HOLD semantics, frame 0 = the arm frame. Inert without the variable.
 * Injection point (original exe): at the tick (rd_orig.c tick(), i.e. inside CTimer::Update 0x561B10, before CGame::Process -> CPad::UpdatePads 0x541DD0) the held record is copied into pad 0's
 * PCTempJoyState (pad 0 = 0xB73458, +0xA8 = 0xB73500, 48 bytes = CControllerState). CPad::Update (0x541C40, called by UpdatePads) reconciles Temp key/joy/mouse state into NewState
 * (ReconcileTwoControllersInput 0x53F530: buttons -> 255, axes kept) and clears the Temp states; the same state is therefore what CGame::Process reads in the same frame. */
#define RDIN_PAD0_JOY 0xB73500u /* CPad pad0 0xB73458 + 0xA8 (PCTempJoyState) */
#define RDIN_PAD0_NEW 0xB73458u /* CPad pad0 + 0 (NewState) */
typedef struct { u32 f; short v[24]; } rdin_rec;
static rdin_rec* g_in; static u32 g_in_n, g_in_i; static short g_in_cur[24]; static int g_in_on;
static u32 rdin_fnv(const void* p, int n){ u32 h = 2166136261u; const unsigned char* b = (const unsigned char*)p; while(n--){ h ^= *b++; h *= 16777619u; } return h; }
static void rd_input_load(const char* path){
  FILE* f = fopen(path, "r"); char line[1024]; u32 cap = 0;
  if(!f){ if(g_f){ fprintf(g_f, "FATAL RD_INPUT cannot open %s\n", path); fflush(g_f); } return; }
  while(fgets(line, sizeof line, f)){
    char* q = line; char* e; rdin_rec r; int i;
    if(line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;
    memset(&r, 0, sizeof r); r.f = strtoul(q, &e, 10); q = e;
    for(i = 0; i < 24; i++){ r.v[i] = (short)strtol(q, &e, 10); q = e; }
    if(g_in_n == cap){ cap = cap ? cap * 2 : 64; g_in = (rdin_rec*)realloc(g_in, cap * sizeof(rdin_rec)); }
    g_in[g_in_n++] = r;
  }
  fclose(f); g_in_on = g_in_n != 0;
}
/* k = 0-based traced frame (0 = the arm frame). Trace line "I k <fnv32 of the injected 48 bytes> <fnv32 of NewState as it was at the tick = what frame k-1 consumed>". */
static void rd_input_apply(u32 k){
  u32 seen = 0; static int mp;
  if(!g_in_on) return;
  if(!mp){ DWORD o; unsigned char* p = (unsigned char*)0x53F3C0; mp = 1; VirtualProtect(p, 1, PAGE_EXECUTE_READWRITE, &o); p[0] = 0xC3; VirtualProtect(p, 1, o, &o); } /* from the arm frame on: CPad::UpdateMouse (0x53F3C0, thiscall, no stack args) = ret, no DirectInput mouse of the machine (the menu route before the arm point still uses it) */
  while(g_in_i < g_in_n && g_in[g_in_i].f <= k){ memcpy(g_in_cur, g_in[g_in_i].v, sizeof g_in_cur); g_in_i++; }
  __try { seen = rdin_fnv((void*)RDIN_PAD0_NEW, 48); memcpy((void*)RDIN_PAD0_JOY, g_in_cur, 48);
    memset((void*)0xB72CB0, 0, 624); memset((void*)0xB73404, 0, 20); /* hermetic pad: real keyboard (TempKeyState) and mouse (TempMouseControllerState) of the machine never reach the game */ } __except(1) { }
  if(g_f){ unsigned char* ns = (unsigned char*)RDIN_PAD0_NEW; int i; fprintf(g_f, "I %u %08x %08x ", k, rdin_fnv(g_in_cur, 48), seen); for(i = 0; i < 48; i++) fprintf(g_f, "%02x", ns[i]); fprintf(g_f, "\n"); }
}
