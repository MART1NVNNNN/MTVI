// 0.9.98: the ports that read the keyboard from the window's own messages (Tequila, LMB 0.9: WM_KEYDOWN sets a bit per key) got
// the arrow keys of an open menu too, and Up took the phone out. MTVI stands in the game window's procedure and keeps a menu's
// keys from the game: Kerosene's, VISE's and its own panel's. Only presses are kept; a release always goes through.
static WNDPROC volatile nw_prev; static HWND nw_wnd; static bool nw_ansi; static volatile LONG nw_out, nw_kept; static volatile int g_v_menu; static volatile BYTE nw_ate[256]; static UINT nw_msg;
static HMODULE kero_module(void);
static bool nw_sys(int k) { return k == VK_LWIN || k == VK_RWIN || k == VK_SNAPSHOT || k == VK_MENU || k == VK_LMENU || k == VK_RMENU || k == VK_CONTROL || k == VK_LCONTROL || k == VK_RCONTROL; }
static bool nw_wants(int k) {
    if (in_block() && !nw_sys(k)) return true;
    bool typing = nw_out && (k == VK_BACK || k == VK_RETURN || (k >= VK_NUMPAD0 && k <= VK_DIVIDE)); // Kerosene behind MTVI in the window: its text box needs these
    if (g_k_menu && nav_key(k) && !typing) return true;
    return g_v_menu && (nav_key(k) || (k >= VK_PRIOR && k <= VK_HOME) || k == VK_TAB || k == VK_ESCAPE); }
static LRESULT CALLBACK nw_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    static int deep; if (m == nw_msg && nw_msg) return 0x4D545649;
    if (m == WM_KEYDOWN || (m == WM_SYSKEYDOWN && !(l & (1 << 29)))) { int k = (int)(w & 255); if (nw_ate[k] || ((!(l & (1 << 30)) || nav_key(k)) && nw_wants(k))) { if (!nw_ate[k]) nw_kept++; nw_ate[k] = 1; return 0; } }
    else if (m == WM_KEYUP || m == WM_SYSKEYUP) nw_ate[w & 255] = 0;
    else if (m == WM_KILLFOCUS) for (int i = 0; i < 256; i++) nw_ate[i] = 0;
    WNDPROC p = nw_prev; if (!p || deep > 24) return nw_ansi ? DefWindowProcA(h, m, w, l) : DefWindowProcW(h, m, w, l);
    deep++; LRESULT q = nw_ansi ? CallWindowProcA(p, h, m, w, l) : CallWindowProcW(p, h, m, w, l); deep--; return q; }
typedef struct { HWND h; long a; } NwBest;
static BOOL CALLBACK nw_find(HWND h, LPARAM p) {
    DWORD pid = 0; char c[64] = ""; GetWindowThreadProcessId(h, &pid); if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || !GetClassNameA(h, c, 64)) return TRUE;
    NwBest *b = (NwBest*)p; if (!strcmp(c, "sgaWindowClass")) { b->h = h; return FALSE; }
    if (!strcmp(c, "ConsoleWindowClass") || (GetWindowLongPtrA(h, GWL_EXSTYLE) & (WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW))) return TRUE; // overlays of other mods
    RECT r = {0}; GetClientRect(h, &r); long a = (r.right - r.left) * (r.bottom - r.top); if (a > b->a) { b->h = h; b->a = a; } return TRUE; }
static void nw_put(void) {
    NwBest b = {0}; EnumWindows(nw_find, (LPARAM)&b); if (!b.h) return;
    if (!nw_msg) nw_msg = RegisterWindowMessageA("MTVI_KeysBeat");
    bool an = !IsWindowUnicode(b.h); WNDPROC now = (WNDPROC)(an ? GetWindowLongPtrA(b.h, GWLP_WNDPROC) : GetWindowLongPtrW(b.h, GWLP_WNDPROC)); if (!now || now == nw_proc) { nw_wnd = b.h; return; }
    nw_ansi = an; nw_prev = now; WNDPROC was = (WNDPROC)(an ? SetWindowLongPtrA(b.h, GWLP_WNDPROC, (LONG_PTR)nw_proc) : SetWindowLongPtrW(b.h, GWLP_WNDPROC, (LONG_PTR)nw_proc));
    if (!was) { static int once; if (!once++) mlog("menu keys: the game window does not take MTVI's procedure (error %lu)", GetLastError()); return; }
    nw_prev = was; nw_wnd = b.h; HMODULE o = NULL, k = kero_module(); GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)was, &o); nw_out = k && o == k;
    mlog("menu keys: kept from the game in its window %p%s", (void*)b.h, nw_out ? " (in front of Kerosene's)" : ""); }
// VISE says itself whether its menu is open
static int32_t (*nv_state)(char*, size_t, size_t*); static bool nv_open(void) { static char j[8192]; size_t n = 0; if (nv_state(j, sizeof j, &n) != 0 || n >= sizeof j) return false; j[n] = 0; const char *s = strstr(j, "\"menu_open\":"); return s && !strncmp(s + 12, "true", 4); }
static BOOL CALLBACK nv_wins(HWND h, LPARAM p) { DWORD pid = 0; char c[64] = ""; RECT r = {0}; GetWindowThreadProcessId(h, &pid); if (pid != GetCurrentProcessId() || !GetClassNameA(h, c, 64)) return TRUE; GetWindowRect(h, &r); if (r.right - r.left > 300 && (*(int*)p)++ < 12) mlog("  window %p '%s' %ldx%ld visible %d style %08lx", (void*)h, c, r.right - r.left, r.bottom - r.top, IsWindowVisible(h), (unsigned long)GetWindowLongPtrA(h, GWL_EXSTYLE)); return TRUE; }
static void nw_tick(void) { // script thread, every frame
    static u64 at, vt, dt; static bool del; u64 t = now_ms();
    if (t - at > 2000) { at = t; if (nw_wnd && !IsWindow(nw_wnd)) { nw_wnd = NULL; nw_prev = NULL; }
        static LONG_PTR seen; if (!nw_wnd) { nw_put(); seen = 0; } else { LONG_PTR top = nw_ansi ? GetWindowLongPtrA(nw_wnd, GWLP_WNDPROC) : GetWindowLongPtrW(nw_wnd, GWLP_WNDPROC); // someone else in front now: does the window still ask MTVI?
            if (top && top != (LONG_PTR)nw_proc && top != seen) { DWORD_PTR a = 0; if (SendMessageTimeoutA(nw_wnd, nw_msg, 0, 0, SMTO_ABORTIFHUNG, 15, &a)) { seen = top; if (a != 0x4D545649) { mlog("menu keys: another mod took MTVI out of the window - back in"); nw_put(); } } } }
        if (!nv_state) { HMODULE v = GetModuleHandleA("vise-menu.asi"); if (v) nv_state = (void*)GetProcAddress(v, "vise_menu_dev_state"); } }
    if (nv_state && t - vt > 60) { vt = t; int o = nv_open(); if (o != g_v_menu) { static int n; if (n++ < 30) mlog("VISE menu: %s", o ? "open" : "closed"); g_v_menu = o; } }
    bool d = (GetAsyncKeyState(VK_DELETE) & 0x8000) != 0; if (d && !del && game_focused()) dt = t; del = d; // Delete is VISE's key on this setup: what came of it
    if (dt && t - dt > 700) { dt = 0; static int n; if (n++ < 6) { mlog("Delete pressed: VISE %s, its menu %s", nv_state ? "is there" : "is not loaded", g_v_menu ? "open" : "closed"); if (nv_state) { int k = 0; EnumWindows(nv_wins, (LPARAM)&k); } } } }
