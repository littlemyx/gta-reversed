/* RDP94 unit test of rd_userdir.h (no game needed): rd_userdirs() fills the three buffers from RD_USERDIR and creates only dirs below it; rd_blocked() rejects Documents / "User Files" paths, allows the private dir.
 * build: cl /nologo rd_ud_test.c /Fe:rd_ud_test.exe    run: rd_ud_test.exe <private-dir>   exit 0 = all ok (prints one line per check) */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static char b_d[256], b_g[256], b_t[256];
#define RD_UD_D b_d
#define RD_UD_G b_g
#define RD_UD_T b_t
#include "rd_userdir.h"
static int bad;
#define CHK(c) do { int ok_ = !!(c); printf("%s %s\n", ok_ ? "ok  " : "FAIL", #c); if(!ok_) bad++; } while(0)
int main(int argc, char** argv){
  char buf[600]; const char* up = getenv("USERPROFILE"); DWORD at;
  if(argc < 2) return 2;
  rd_ud_init(argv[1], up);
  CHK(rd_userdirs() == b_d);
  CHK(!strcmp(b_d, g_ud_private)); CHK(strstr(b_g, "\\Gallery") != 0); CHK(strstr(b_t, "\\User Tracks") != 0);
  CHK(!strncmp(b_g, g_ud_private, strlen(g_ud_private))); CHK(!strncmp(b_t, g_ud_private, strlen(g_ud_private)));
  at = GetFileAttributesA(b_d); CHK(at != INVALID_FILE_ATTRIBUTES && (at & FILE_ATTRIBUTE_DIRECTORY));
  at = GetFileAttributesA(b_g); CHK(at != INVALID_FILE_ATTRIBUTES && (at & FILE_ATTRIBUTE_DIRECTORY));
  at = GetFileAttributesA(b_t); CHK(at != INVALID_FILE_ATTRIBUTES && (at & FILE_ATTRIBUTE_DIRECTORY));
  CHK(rd_userdirs() == b_d);   /* second call: unchanged */
  _snprintf(buf, sizeof buf, "%s\\Documents\\GTA San Andreas User Files\\gta_sa.set", up); CHK(rd_blocked(buf));
  _snprintf(buf, sizeof buf, "%s/documents/gta san andreas user files", up); CHK(rd_blocked(buf));
  _snprintf(buf, sizeof buf, "%s\\Documents\\anything.txt", up); CHK(rd_blocked(buf));
  CHK(rd_blocked("D:\\x\\GTA San Andreas User Files\\Gallery"));
  _snprintf(buf, sizeof buf, "%s\\gta_sa.set", g_ud_private); CHK(!rd_blocked(buf));
  _snprintf(buf, sizeof buf, "%s\\GTASAsf1.b", b_d); CHK(!rd_blocked(buf));
  CHK(!rd_blocked("gta_sa.set")); CHK(!rd_blocked("data\\gta.dat")); CHK(!rd_blocked("C:\\gta-scratch\\rdp94\\orig\\models\\gta3.img"));
  CHK(!rd_blocked(0));
  printf("%s\n", bad ? "RESULT FAIL" : "RESULT PASS"); return bad ? 1 : 0;
}
