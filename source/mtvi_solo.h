// 0.9.97: MTVI without Kerosene. ViceHook loads MTVI.asi and runs it as a script of its own; a small table with the shape
// of Kerosene's addon API stands in for Kerosene, so the rest of MTVI is the same code either way.
// Kerosene there: it takes MTVI in as an addon, as before. Not there, or too old to look for addons: MTVI starts alone.
static HMODULE g_self; static volatile LONG g_solo_reg; static volatile int g_solo; // 0 not started alone, 1 running, 2 put aside by a ViceHook reload
static void (*vh_wait)(DWORD); static void (*vh_reg)(HMODULE, void (*)(void)); static void (*vh_toast)(const char*); static void (*vh_log)(const char*); static void (*vh_onUnload)(HMODULE, void (*)(void));
static void solo_main(void);
BOOL WINAPI K32EnumProcessModules(HANDLE, HMODULE*, DWORD, DWORD*);

static KeroMenu KEROSENE_CALL so_menu(void *c, const char *t) { (void)c; (void)t; static u32 n; return ++n; }
static KeroItem so_n;
static KeroItem KEROSENE_CALL so_action(void *c, KeroMenu m, const char *l, const char *d, KeroActionFn f, void *u) { (void)c; (void)m; (void)l; (void)d; (void)f; (void)u; return ++so_n; }
static KeroItem KEROSENE_CALL so_toggle(void *c, KeroMenu m, const char *l, const char *d, int32_t i, KeroToggleFn f, void *u) { (void)c; (void)m; (void)l; (void)d; (void)i; (void)f; (void)u; return ++so_n; }
static KeroItem KEROSENE_CALL so_float(void *c, KeroMenu m, const char *l, const char *d, float i, float a, float b, float s, const char *q, KeroFloatFn f, void *u) { (void)c; (void)m; (void)l; (void)d; (void)i; (void)a; (void)b; (void)s; (void)q; (void)f; (void)u; return ++so_n; }
static KeroItem KEROSENE_CALL so_link(void *c, KeroMenu m, const char *l, const char *d, KeroMenu t) { (void)c; (void)m; (void)l; (void)d; (void)t; return ++so_n; }
static void KEROSENE_CALL so_notify(void *c, const char *s) { (void)c; if (vh_toast) vh_toast(s); }
static void KEROSENE_CALL so_log(void *c, int32_t lv, const char *s) { (void)c; (void)lv; if (vh_log) { char b[400]; snprintf(b, sizeof b, "MTVI: %s", s); vh_log(b); } }
static int32_t KEROSENE_CALL so_tick(void *c, KeroTickFn f, void *u) { (void)c; (void)f; (void)u; return KEROSENE_OK; }
static uint32_t KEROSENE_CALL so_state(void *c) { (void)c; return 0; }
static int32_t KEROSENE_CALL so_sub(void *c, uint32_t e, KeroEventFn f, void *u) { (void)c; (void)e; (void)f; (void)u; return 0; }
static KeroseneApiV1 g_so;

static bool is_file(const char *p) { DWORD a = GetFileAttributesA(p); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }
static bool is_dir(const char *p) { DWORD a = GetFileAttributesA(p); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY); }
static bool has_i(const char *s, const char *w) { size_t n = strlen(w); for (; *s; s++) if (!_strnicmp(s, w, n)) return true; return false; }
static bool mod_dir(HMODULE m, char *o) { if (!GetModuleFileNameA(m, o, MAX_PATH)) return false; char *s = strrchr(o, '\\'); if (!s) return false; *s = 0; return true; }
// The mods folder. ViceHook runs a copy of the .asi from %TEMP% and answers GetModuleFileName with the real place; another
// ViceHook may not, so the places beside ViceHook.dll and the game are looked at too.
static bool solo_mods(char *o) {
    char d[4][MAX_PATH] = {{0}}, t[MAX_PATH + 16]; if (!mod_dir(g_self, d[0])) d[0][0] = 0; if (!mod_dir(GetModuleHandleA("ViceHook.dll"), d[1])) d[1][0] = 0;
    if (d[1][0] && strlen(d[1]) < MAX_PATH - 6) sprintf(d[2], "%s\\mods", d[1]);
    if (mod_dir(NULL, d[3]) && strlen(d[3]) < MAX_PATH - 6) strcat(d[3], "\\mods"); else d[3][0] = 0;
    for (int q = 1; q < 5; q++) { int i = q & 3; if (!d[i][0] || has_i(d[i], "\\Temp\\ViceHook")) continue; snprintf(t, sizeof t, "%s\\MTVI.asi", d[i]); if (is_file(t)) { strcpy(o, d[i]); return true; } }
    if (d[0][0]) { strcpy(o, d[0]); return !has_i(d[0], "\\Temp\\ViceHook"); }
    return false; }
// Settings, log and skins: the addon folder of Kerosene when MTVI has settings there, else mods\MTVI. The same rule under
// both hosts, so putting Kerosene in or taking it out keeps the player's settings.
static void pick_dir(char *o, const char *kero) {
    char m[MAX_PATH] = {0}, a[MAX_PATH + 64], b[MAX_PATH + 64], t[MAX_PATH + 80]; bool ok = solo_mods(m);
    if (kero && *kero) { snprintf(a, sizeof a, "%s", kero); size_t n = strlen(a); if (n && (a[n - 1] == '\\' || a[n - 1] == '/')) a[n - 1] = 0; } else snprintf(a, sizeof a, "%s\\Kerosene\\addons\\martin.mt6", m);
    snprintf(b, sizeof b, "%s\\MTVI", m);
    snprintf(t, sizeof t, "%s\\mt6.ini", a); bool ia = is_file(t); snprintf(t, sizeof t, "%s\\mt6.ini", b); bool ib = ok && is_file(t);
    snprintf(t, sizeof t, "%s\\skins", a); bool sa = is_dir(t); snprintf(t, sizeof t, "%s\\skins", b); bool sb = ok && is_dir(t);
    const char *w = ia ? a : ib ? b : sa ? a : sb ? b : kero && *kero ? a : b; if (w == b && ok) CreateDirectoryA(b, NULL);
    snprintf(o, MAX_PATH, "%s", w); }

static HMODULE kero_module(void) { // Kerosene.asi under any file name that starts so
    HMODULE m = GetModuleHandleA("Kerosene.asi"); if (m) return m;
    static HMODULE l[1024]; DWORD n = 0; if (!K32EnumProcessModules(GetCurrentProcess(), l, sizeof l, &n)) return NULL; n /= sizeof(HMODULE); if (n > 1024) n = 1024;
    for (DWORD i = 0; i < n; i++) { char p[MAX_PATH]; if (l[i] == g_self || !GetModuleFileNameA(l[i], p, MAX_PATH)) continue; char *s = strrchr(p, '\\'); s = s ? s + 1 : p; size_t k = strlen(s); if (!_strnicmp(s, "kerosene", 8) && k > 4 && !_stricmp(s + k - 4, ".asi")) return l[i]; }
    return NULL; }

static void solo_unload(void) { if (g_solo != 1) return; g_solo = 2; g_fiber_tid = GetCurrentThreadId(); kerosene_addon_shutdown(); }
// A ViceHook reload (Insert) loads a fresh copy while this one, pinned for its hooks, still holds the game: the copy hands the run back.
__declspec(dllexport) int32_t mtvi_solo_resume(void) {
    if (g_solo != 2 || !vh_reg) return 0; g_solo = 3; if (vh_onUnload) vh_onUnload(g_self, solo_unload); vh_reg(g_self, solo_main); return 1; }
static bool solo_hand_back(void) {
    static HMODULE l[1024]; DWORD n = 0; if (!K32EnumProcessModules(GetCurrentProcess(), l, sizeof l, &n)) return false; n /= sizeof(HMODULE); if (n > 1024) n = 1024;
    for (DWORD i = 0; i < n; i++) { if (l[i] == g_self) continue; int32_t (*f)(void) = (void*)GetProcAddress(l[i], "mtvi_solo_resume"); if (f && f()) return true; }
    return false; }
static bool solo_start(void) {
    if (!mt6_claim("ViceHook")) { if (solo_hand_back()) so_log(NULL, 0, "the copy already in the game goes on"); else so_log(NULL, 0, "another MTVI already runs in this game - this one stays off"); return false; }
    memset(&g_so, 0, sizeof g_so); g_so.size = sizeof g_so; g_so.abi_major = KEROSENE_ADDON_ABI_MAJOR; g_so.abi_minor = KEROSENE_ADDON_ABI_MINOR; g_so.kerosene_version = "";
    g_so.register_tick = so_tick; g_so.menu_create = so_menu; g_so.add_action = so_action; g_so.add_toggle = so_toggle; g_so.add_float = so_float; g_so.add_link = so_link; g_so.notify = so_notify; g_so.log = so_log; g_so.get_state = so_state; g_so.subscribe = so_sub;
    if (host_start(&g_so, NULL) != KEROSENE_OK) return false;
    if (!g_hook_err) { char q[24], b[96]; snprintf(b, sizeof b, L("Bấm %s để mở bảng", "Press %s for the panel"), vk_name(g_ui_key, q, 24)); ks_notify("MTVI", b, NULL); }
    g_solo = 1; if (vh_onUnload) vh_onUnload(g_self, solo_unload); so_log(NULL, 0, "1.0 runs on ViceHook alone"); return true; }
static void solo_main(void) { // a script of ViceHook's: must never return
    u64 t0 = GetTickCount64(); bool run = false;
    if (g_solo == 3) run = solo_start();
    else for (;;) { vh_wait(250); if (K) break; u64 t = GetTickCount64() - t0; if (t < 3000) continue;
        if (kero_module() && (g_kero_saw || t < 60000)) continue; // Kerosene knows MTVI: whether it runs is the player's choice there
        run = solo_start(); break; }
    while (run && g_solo == 1) { k_tick(NULL, 0); vh_wait(0); }
    for (;;) vh_wait(5000); }
static bool solo_register(void) {
    HMODULE v = GetModuleHandleA("ViceHook.dll"); if (!v) return false;
    vh_wait = (void*)GetProcAddress(v, "scriptWait"); vh_reg = (void*)GetProcAddress(v, "scriptRegister"); vh_toast = (void*)GetProcAddress(v, "showNotification"); vh_log = (void*)GetProcAddress(v, "logLine"); vh_onUnload = (void*)GetProcAddress(v, "unloadHandlerRegister");
    if (!vh_wait || !vh_reg) return true; // too old to run scripts: only Kerosene can start MTVI
    if (!InterlockedExchange(&g_solo_reg, 1)) vh_reg(g_self, solo_main); return true; }
static DWORD WINAPI solo_late(void *p) { for (int i = 0; i < 600 && !solo_register(); i++) Sleep(200); FreeLibraryAndExitThread((HMODULE)p, 0); return 0; }
static void solo_attach(HMODULE me) { g_self = me; if (solo_register()) return; // some launchers load the .asi files before ViceHook
    HMODULE r; if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCSTR)solo_attach, &r)) return; HANDLE h = CreateThread(NULL, 0, solo_late, r, 0, NULL); if (h) CloseHandle(h); else FreeLibrary(r); }
static void solo_detach(void) { if (!g_solo_reg) return; HMODULE v = GetModuleHandleA("ViceHook.dll"); void (*u)(HMODULE) = v ? (void*)GetProcAddress(v, "scriptUnregister") : NULL; if (u) u(g_self); }
