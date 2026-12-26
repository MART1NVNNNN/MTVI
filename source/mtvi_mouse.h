// ---- the panel's own mouse (0.9.80). The game pins or hides the cursor while it plays, and older ViceHook copies (VISE
// brings one, 0.17) can't keep the pointer for a plugin, so MTVI counts the moves itself: a low-level hook on its own
// thread, there only while the panel is open. Nothing it takes reaches the game.
// 0.9.81: the keyboard the same way, and the raw mouse data the port asks Windows for (it arrives before any hook) is blanked.
static volatile LONG mh_hits; static volatile BYTE mk_dn[256], mk_ate[256]; static volatile LONG mk_ok; static volatile u64 mh_off_t;
static bool mh_use = true; // 0.9.93: false where ViceHook keeps the pointer for a plugin itself. ReShade puts its own procedure in place of a plugin's low-level keyboard hook, and under VODKA Windows then calls it at a wrong address: the game closed at the first key with the panel open
static bool in_block(void) { return g_ui_open || (mh_off_t && now_ms() - mh_off_t < 150); }
static volatile LONG mh_on, mh_btn, mh_wheel, mh_held, mh_ate, mh_ok, mh_moves; static volatile float mh_x = 0.5f, mh_y = 0.5f; static volatile LONG mh_quit; static HANDLE mh_thr; static DWORD mh_tid;
static bool mh_client(HWND *w, RECT *r) { DWORD pid = 0; *w = GetForegroundWindow(); GetWindowThreadProcessId(*w, &pid); return pid == GetCurrentProcessId() && GetClientRect(*w, r) && r->right > 0 && r->bottom > 0; }
static bool mh_pinned(void) { RECT c; CURSORINFO ci = {sizeof ci}; if (GetClipCursor(&c) && c.right - c.left <= 4 && c.bottom - c.top <= 4) return true; return GetCursorInfo(&ci) && !(ci.flags & CURSOR_SHOWING); }
static LRESULT CALLBACK mh_proc(int code, WPARAM msg, LPARAM l) {
    if (code != HC_ACTION) return CallNextHookEx(NULL, code, msg, l);
    const MSLLHOOKSTRUCT *m = (const MSLLHOOKSTRUCT*)l; LONG bit = 0; bool down = false;
    switch (msg) { case WM_LBUTTONDOWN: down = true; case WM_LBUTTONUP: bit = 1; break; case WM_RBUTTONDOWN: down = true; case WM_RBUTTONUP: bit = 2; break; case WM_MBUTTONDOWN: down = true; case WM_MBUTTONUP: bit = 4; break; }
    if (bit && !down) { mh_btn &= ~bit; if (mh_ate & bit) { mh_ate &= ~bit; return 1; } return CallNextHookEx(NULL, code, msg, l); } // the game gets the release only if it got the press
    HWND w; RECT r; if (!mh_on || !mh_client(&w, &r)) return CallNextHookEx(NULL, code, msg, l);
    if (bit) { mh_btn |= bit; mh_ate |= bit; if (bit == 1) mh_hits++; return 1; }
    if (msg == WM_MOUSEWHEEL) { mh_wheel += (short)HIWORD(m->mouseData); return 1; }
    if (msg == WM_MOUSEMOVE && !(m->flags & LLMHF_INJECTED)) { mh_moves++; POINT c;
        if (mh_pinned() && GetCursorPos(&c)) { mh_held = 1; float x = mh_x + (float)(m->pt.x - c.x) / r.right, y = mh_y + (float)(m->pt.y - c.y) / r.bottom; mh_x = x < 0 ? 0 : x > 1 ? 1 : x; mh_y = y < 0 ? 0 : y > 1 ? 1 : y; return 1; } // a held cursor stays put: the step is from where it is
        c = m->pt; if (ScreenToClient(w, &c)) { mh_held = 0; mh_x = (float)c.x / r.right; mh_y = (float)c.y / r.bottom; } }
    return CallNextHookEx(NULL, code, msg, l); }
static bool mk_any(void) { for (int i = 0; i < 256; i++) if (mk_ate[i]) return true; return false; }
static LRESULT CALLBACK mk_proc(int code, WPARAM msg, LPARAM l) {
    if (code != HC_ACTION) return CallNextHookEx(NULL, code, msg, l);
    const KBDLLHOOKSTRUCT *k = (const KBDLLHOOKSTRUCT*)l; int vk = k->vkCode & 255; bool down = msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN;
    if (!down) { mk_dn[vk] = 0; if (mk_ate[vk]) { mk_ate[vk] = 0; return 1; } return CallNextHookEx(NULL, code, msg, l); }
    if (mk_ate[vk] && !mh_on) return 1;              // the key that closed the panel, still held: its repeats stay out too
    bool sys = vk == VK_LWIN || vk == VK_RWIN || vk == VK_SNAPSHOT || vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU || vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL || (k->flags & LLKHF_ALTDOWN);
    HWND w; RECT r; if (!mh_on || g_wz || sys || !mh_client(&w, &r)) return CallNextHookEx(NULL, code, msg, l);
    if (!mk_ate[vk] && (GetAsyncKeyState(vk) & 0x8000)) return 1;   // was already down when the panel opened
    mk_dn[vk] = mk_ate[vk] = 1; return 1; }
static bool key_dn(int k) { k &= 255; if (mk_ok == 1 && mh_on && !g_wz && k > 6 && k != VK_MENU && k != VK_CONTROL && k != VK_LCONTROL && k != VK_RCONTROL) { if (k == VK_SHIFT) return mk_dn[VK_LSHIFT] || mk_dn[VK_RSHIFT] || mk_dn[VK_SHIFT]; return mk_dn[k] != 0; } return (GetAsyncKeyState(k) & 0x8000) != 0; }
// what the port reads itself
static UINT (WINAPI *real_grid)(HRAWINPUT, UINT, LPVOID, PUINT, UINT); static UINT (WINAPI *real_grib)(PRAWINPUT, PUINT, UINT); static SHORT (WINAPI *real_gaks)(int); static SHORT (WINAPI *real_gks)(int); static BOOL (WINAPI *real_gkbs)(PBYTE);
// 0.9.95: Kerosene keeps its menu keys from the exe only; where the port reads the keyboard in a DLL of its own (Tequila,
// LMB 0.9), Up / Down in the menu also took the phone out. The same keys are kept from that DLL here while its menu is open.
static volatile int g_k_menu; static bool g_k_dll; static volatile BYTE nk_ate[256];
static bool nav_key(int k) { return (k >= VK_LEFT && k <= VK_DOWN) || k == VK_RETURN || k == VK_BACK || (k >= VK_NUMPAD0 && k <= VK_DIVIDE); }
static bool nav_eat(int k, bool down) { k &= 255; if (!g_k_dll || !nav_key(k)) return false; if (!down) { nk_ate[k] = 0; return false; } if (g_k_menu) nk_ate[k] = 1; return nk_ate[k] != 0; } // a key that closed the menu stays out until it is let go
static void raw_nav(RAWINPUT *r) { if (r->header.dwType != RIM_TYPEKEYBOARD || (r->data.keyboard.Flags & RI_KEY_BREAK)) return; int k = r->data.keyboard.VKey & 255;
    if (g_k_dll && nav_key(k) && (g_k_menu || nk_ate[k])) { r->data.keyboard.VKey = 0xFF; r->data.keyboard.MakeCode = 0; r->data.keyboard.Message = WM_NULL; } }
static void raw_mask(RAWINPUT *r) {
    if (r->header.dwType == RIM_TYPEMOUSE) { r->data.mouse.lLastX = r->data.mouse.lLastY = 0; r->data.mouse.usButtonFlags &= 0x0002 | 0x0008 | 0x0020 | 0x0080 | 0x0200; } // releases go through
    else if (r->header.dwType == RIM_TYPEKEYBOARD && !(r->data.keyboard.Flags & RI_KEY_BREAK)) { r->data.keyboard.VKey = 0xFF; r->data.keyboard.MakeCode = 0; r->data.keyboard.Message = WM_NULL; } }
static UINT WINAPI my_grid(HRAWINPUT h, UINT cmd, LPVOID d, PUINT sz, UINT hs) { UINT r = real_grid(h, cmd, d, sz, hs); if (d && cmd == RID_INPUT && r != (UINT)-1 && r >= sizeof(RAWINPUTHEADER) + 16) { if (in_block()) raw_mask(d); else raw_nav(d); } return r; }
static UINT WINAPI my_grib(PRAWINPUT d, PUINT sz, UINT hs) { UINT n = real_grib(d, sz, hs); if (d && n != (UINT)-1 && (in_block() || g_k_dll)) { RAWINPUT *r = d; for (UINT i = 0; i < n; i++) { if (r->header.dwSize < sizeof(RAWINPUTHEADER)) break; if (in_block()) raw_mask(r); else raw_nav(r); r = (RAWINPUT*)(((ULONG_PTR)r + r->header.dwSize + 7) & ~(ULONG_PTR)7); } } return n; }
static SHORT WINAPI my_gaks(int k) { if (in_block()) return 0; SHORT s = real_gaks(k); return nav_eat(k, s < 0) ? 0 : s; }
static SHORT WINAPI my_gks(int k) { return in_block() ? (SHORT)(real_gks(k) & 1) : nav_key(k & 255) && g_k_dll && (g_k_menu || nk_ate[k & 255]) ? (SHORT)(real_gks(k) & 1) : real_gks(k); }
static BOOL WINAPI my_gkbs(PBYTE b) { BOOL r = real_gkbs(b); if (r && b && in_block()) for (int i = 0; i < 256; i++) b[i] &= 1; return r; }
static void input_hooks(void) {
    HMODULE exe = GetModuleHandleA(NULL); static const char *LAY[2] = {"tequila_native.dll", "larp_runtime.dll"}; for (int i = 0; i < 2; i++) { HMODULE m = GetModuleHandleA(LAY[i]); if (m) { exe = m; g_k_dll = true; mlog("panel: the port reads its keys in %s", LAY[i]); break; } } real_grid = GetRawInputData; real_grib = GetRawInputBuffer; real_gaks = GetAsyncKeyState; real_gks = GetKeyState; real_gkbs = GetKeyboardState;
    int a = iat_hook(exe, "user32.dll", "GetRawInputData", (void*)my_grid, (void**)&real_grid), b = iat_hook(exe, "user32.dll", "GetRawInputBuffer", (void*)my_grib, (void**)&real_grib), c = iat_hook(exe, "user32.dll", "GetAsyncKeyState", (void*)my_gaks, (void**)&real_gaks), d = iat_hook(exe, "user32.dll", "GetKeyState", (void*)my_gks, (void**)&real_gks), e = iat_hook(exe, "user32.dll", "GetKeyboardState", (void*)my_gkbs, (void**)&real_gkbs);
    mlog("panel: keeps input from the game: raw mouse %d/%d, keys %d/%d/%d", a, b, c, d, e); }
static DWORD WINAPI mh_main(void *u) {
    (void)u; void *(WINAPI *dpi)(void*) = (void*)GetProcAddress(GetModuleHandleA("user32.dll"), "SetThreadDpiAwarenessContext"); if (dpi) dpi((void*)(intptr_t)-4);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL); HHOOK h = NULL, hk = NULL; HMODULE me = NULL; GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)mh_main, &me); SetTimer(NULL, 0, 50, NULL); MSG m; int off = 0;
    while (!mh_quit && GetMessageA(&m, NULL, 0, 0) > 0) { // the thread asks twenty times a second whether the hook is wanted
        if (mh_on) { off = 0; if (!h) { h = SetWindowsHookExA(WH_MOUSE_LL, mh_proc, me, 0); mh_ok = h ? 1 : -1; hk = SetWindowsHookExA(WH_KEYBOARD_LL, mk_proc, me, 0); mk_ok = hk ? 1 : -1; } HWND w; RECT r; if (!mh_client(&w, &r)) for (int i = 0; i < 256; i++) mk_dn[i] = mk_ate[i] = 0; }
        else if (h && ((!mh_ate && !mk_any()) || ++off > 60)) { UnhookWindowsHookEx(h); h = NULL; if (hk) UnhookWindowsHookEx(hk); hk = NULL; mh_ok = mk_ok = 0; mh_ate = mh_btn = 0; for (int i = 0; i < 256; i++) mk_dn[i] = mk_ate[i] = 0; } }
    if (h) UnhookWindowsHookEx(h); if (hk) UnhookWindowsHookEx(hk); mh_ok = mk_ok = 0; return 0; }
static void mouse_on(bool on, float x, float y) {
    if (on) { mh_x = x; mh_y = y; mh_btn = 0; mh_moves = 0; mh_held = mh_pinned(); HWND w; RECT r; POINT c; if (!mh_held && mh_client(&w, &r) && GetCursorPos(&c) && ScreenToClient(w, &c)) { mh_x = (float)c.x / r.right; mh_y = (float)c.y / r.bottom; }
        if (mh_use && !mh_thr) { mh_quit = 0; mh_thr = CreateThread(NULL, 0, mh_main, NULL, 0, &mh_tid); } }
    if (!on) { mh_off_t = now_ms(); for (int i = 0; i < 256; i++) mk_dn[i] = 0; } mh_on = on; if (mh_thr) PostThreadMessageA(mh_tid, WM_NULL, 0, 0); }
static bool mouse_get(float *x, float *y, u32 *btn, i32 *wheel, bool *held) { if (mh_ok != 1) return false; mh_held = mh_pinned(); *x = mh_x; *y = mh_y; { static LONG seen; LONG n = mh_hits; *btn = mh_btn | (n != seen && !(mh_btn & 1) ? 1 : 0); seen = n; } *wheel = mh_wheel; *held = mh_held; return true; }
static void mouse_stop(void) { mh_on = 0; if (!mh_thr) return; mh_quit = 1; PostThreadMessageA(mh_tid, WM_NULL, 0, 0); if (WaitForSingleObject(mh_thr, 1000) == WAIT_OBJECT_0) { CloseHandle(mh_thr); mh_thr = NULL; } }
static const char *mouse_state(void) { return mh_ok == 1 ? mh_held ? "own, cursor held by the game" : "own, cursor free" : mh_ok < 0 ? "no hook, ViceHook's" : "none"; }
static long mouse_moves(void) { return mh_moves; }
