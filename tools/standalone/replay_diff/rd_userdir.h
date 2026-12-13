/* RDP94: private user-files directory for the ORIGINAL exe (the exe has no way to redirect Documents\GTA San Andreas User Files: it reads the registry value
 * HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\Shell Folders\Personal in CFileMgr::InitUserDirectories 0x744FB0, the ONLY code that references that key and the
 * "GTA San Andreas User Files" string; the three result buffers 0xC92368 (user dir), 0xC92268 (Gallery), 0xC92168 (User Tracks) are read everywhere else).
 * rd_orig.c replaces 0x744FB0 by rd_userdirs() and, as a second line of defence, guards the exe's kernel32 file-API imports (rd_blocked).
 * Included by rd_orig.c (RD_UD_* = the exe's buffers) and by rd_ud_test.c (RD_UD_* = local arrays; a unit test that needs no game). Plain C, no Windows calls except CreateDirectoryA. */
#ifndef RD_UD_D
#define RD_UD_D ((char*)0xC92368)
#define RD_UD_G ((char*)0xC92268)
#define RD_UD_T ((char*)0xC92168)
#endif
static char g_ud_private[260];   /* RD_USERDIR, backslashes, no trailing slash, lower-cased copy in g_ud_privl */
static char g_ud_privl[260], g_ud_docs[260];   /* lower-cased, forward slashes: the private dir and %USERPROFILE%\Documents */
static void rd_ud_norm(char* o, size_t n, const char* p){ size_t i = 0; for(; p[i] && i + 1 < n; i++){ char c = p[i]; if(c == '\\') c = '/'; else if(c >= 'A' && c <= 'Z') c = (char)(c + 32); o[i] = c; } o[i] = 0; }
static void rd_ud_init(const char* userdir, const char* userprofile){
  size_t i, n; strncpy(g_ud_private, userdir, sizeof g_ud_private - 1);
  for(i = 0; g_ud_private[i]; i++) if(g_ud_private[i] == '/') g_ud_private[i] = '\\';
  n = strlen(g_ud_private); while(n > 3 && g_ud_private[n-1] == '\\') g_ud_private[--n] = 0;
  rd_ud_norm(g_ud_privl, sizeof g_ud_privl, g_ud_private);
  g_ud_docs[0] = 0; if(userprofile && *userprofile){ char t[260]; _snprintf(t, sizeof t, "%s\\Documents", userprofile); t[259] = 0; rd_ud_norm(g_ud_docs, sizeof g_ud_docs, t); }
}
/* 1 = the path (as the exe passed it, ANSI) must NOT be opened: it is inside Documents, or names the user-files folder anywhere, and is not inside the private dir */
static int rd_blocked(const char* path){
  char l[1024]; size_t n; if(!path) return 0; rd_ud_norm(l, sizeof l, path);
  n = strlen(g_ud_privl); if(n && !strncmp(l, g_ud_privl, n) && (l[n] == 0 || l[n] == '/')) return 0;
  if(strstr(l, "san andreas user files")) return 1;
  n = strlen(g_ud_docs); if(n && !strncmp(l, g_ud_docs, n) && (l[n] == 0 || l[n] == '/')) return 1;
  return 0;
}
static char* rd_userdirs(void){   /* replacement of CFileMgr::InitUserDirectories (cdecl, returns the user dir buffer) */
  char* d = RD_UD_D;
  if(d[0]) return d;
  strncpy(d, g_ud_private, 255); d[255] = 0;
  strncpy(RD_UD_G, g_ud_private, 240); RD_UD_G[240] = 0; strcat(RD_UD_G, "\\Gallery");
  strncpy(RD_UD_T, g_ud_private, 240); RD_UD_T[240] = 0; strcat(RD_UD_T, "\\User Tracks");
  CreateDirectoryA(d, 0); CreateDirectoryA(RD_UD_G, 0); CreateDirectoryA(RD_UD_T, 0);
  return d;
}
