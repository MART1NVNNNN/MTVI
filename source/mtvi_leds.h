// ---- rev lights (0.9.81): MOZA over its serial port, Logitech G27 / G29 / G923 (PlayStation) over HID. Commands from Wheel Bridge
// (maruyamajin, GPL-3.0-or-later, used with his OK), which has them from Monocoque, Boxflat and hid-lg4ff. All I/O on its own thread.
static int g_led_on, g_led_proto, g_led_from = 60, g_led_full = 92, g_led_flash = 1; static volatile LONG g_led_want = -1, g_led_quit; static HANDLE g_led_thr; static volatile int g_led_state; // 1 lit, -1 port busy, -2 none
static const GUID LED_PORTS = {0x4d36e978, 0xe325, 0x11ce, {0xbf, 0xc1, 0x08, 0x00, 0x2b, 0xe1, 0x03, 0x18}};
static bool led_port(char *out, DWORD cap) {
    HDEVINFO s = SetupDiGetClassDevsA(&LED_PORTS, NULL, NULL, DIGCF_PRESENT); if (s == INVALID_HANDLE_VALUE) return false; bool ok = false; SP_DEVINFO_DATA di = {sizeof di};
    for (DWORD i = 0; !ok && SetupDiEnumDeviceInfo(s, i, &di); i++) { char hw[1024] = {0}; if (!SetupDiGetDeviceRegistryPropertyA(s, &di, SPDRP_HARDWAREID, NULL, (BYTE*)hw, sizeof hw - 2, NULL)) continue; _strupr(hw); if (!strstr(hw, "VID_346E")) continue;
        HKEY k = SetupDiOpenDevRegKey(s, &di, DICS_FLAG_GLOBAL, 0, DIREG_DEV, KEY_READ); if (k == INVALID_HANDLE_VALUE) continue; DWORD ty = 0, n = cap - 1; memset(out, 0, cap); ok = RegQueryValueExA(k, "PortName", NULL, &ty, (BYTE*)out, &n) == ERROR_SUCCESS && ty == REG_SZ; RegCloseKey(k); }
    SetupDiDestroyDeviceInfoList(s); return ok; }
static HANDLE led_moza_open(void) {
    char pn[64], path[80]; if (!led_port(pn, sizeof pn)) { g_led_state = -2; return INVALID_HANDLE_VALUE; } snprintf(path, sizeof path, "\\\\.\\%s", pn);
    HANDLE h = CreateFileA(path, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL); if (h == INVALID_HANDLE_VALUE) { if (g_led_state != -1) mlog("rev lights: %s is in use (error %lu) - MOZA Pit House open?", pn, GetLastError()); g_led_state = -1; return h; }
    DCB d = {sizeof d}; if (GetCommState(h, &d)) { d.BaudRate = 115200; d.ByteSize = 8; d.Parity = NOPARITY; d.StopBits = ONESTOPBIT; d.fDtrControl = DTR_CONTROL_ENABLE; d.fRtsControl = RTS_CONTROL_ENABLE; SetCommState(h, &d); }
    COMMTIMEOUTS to = {MAXDWORD, 0, 0, 0, 15}; SetCommTimeouts(h, &to); mlog("rev lights: MOZA on %s", pn); return h; }
static bool led_msg(HANDLE h, BYTE *m, int n) { unsigned s = 0x0d; for (int i = 0; i + 1 < n; i++) s += m[i]; m[n - 1] = (BYTE)s; DWORD w = 0; return WriteFile(h, m, n, &w, NULL) && (int)w == n; }
static volatile u64 g_led_test; static volatile LONG g_led_mode;
static void led_test(void) { g_led_on = 1; ini_wi("led", 1); g_led_test = now_ms(); InterlockedExchange(&g_led_mode, 1); mlog("rev lights: test"); }
static int led_sweep(int w) { u64 a = now_ms() - g_led_test; if (!g_led_test || a > 4500) return w; if (a > 3300) return (a / 120) & 1 ? 1023 : 0; int k = (int)(a / 110), q = k % 20; return (1 << (q < 11 ? q : 20 - q)) - 1; } // up, down, then a flash
static void led_rpmmode(HANDLE h) { static const BYTE ID[2] = {0x17, 0x15}; for (int i = 0; i < 2; i++) { BYTE m[7] = {0x7e, 2, 0x3f, ID[i], 4, 1, 0}; led_msg(h, m, 7); } } // the rim's own light setting: follow the game's revs. Only when the test is pressed
// 0 both kinds (as Wheel Bridge does), 1 ES rims and older firmware (R3, R5 bundles), 2 newer rims
static bool led_moza(HANDLE h, int mask) {
    if (g_led_proto != 1) { BYTE m[11] = {0x7e, 6, 0x3f, 0x17, 0x1a, 0, (BYTE)mask, (BYTE)((mask >> 8) & 3), 0, 0, 0}; if (!led_msg(h, m, 11)) return false; }
    if (g_led_proto != 2) { BYTE m[11] = {0x7e, 6, 0x41, 0x13, 0xfd, 0xde, 0, 0, (BYTE)((mask >> 8) & 3), (BYTE)mask, 0}; if (!led_msg(h, m, 11)) return false; }
    return true; }
static HANDLE led_logi_open(int *len) {
    GUID g; HidD_GetHidGuid(&g); HDEVINFO s = SetupDiGetClassDevsA(&g, NULL, NULL, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE); if (s == INVALID_HANDLE_VALUE) return s; HANDLE got = INVALID_HANDLE_VALUE; SP_DEVICE_INTERFACE_DATA it = {sizeof it};
    for (DWORD i = 0; got == INVALID_HANDLE_VALUE && SetupDiEnumDeviceInterfaces(s, NULL, &g, i, &it); i++) { union { SP_DEVICE_INTERFACE_DETAIL_DATA_A d; char b[1024]; } u; u.d.cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_A); if (!SetupDiGetDeviceInterfaceDetailA(s, &it, &u.d, sizeof u, NULL, NULL)) continue;
        char lo[1024]; snprintf(lo, sizeof lo, "%s", u.d.DevicePath); _strlwr(lo); char *v = strstr(lo, "vid_046d&pid_"); if (!v) continue; int pid = (int)strtol(v + 13, NULL, 16); if (pid != 0xC29B && pid != 0xC24F && pid != 0xC260 && pid != 0xC266 && pid != 0xC267) continue;
        HANDLE h = CreateFileA(u.d.DevicePath, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL); if (h == INVALID_HANDLE_VALUE) continue; PHIDP_PREPARSED_DATA pp; HIDP_CAPS c = {0}; if (HidD_GetPreparsedData(h, &pp)) { HidP_GetCaps(pp, &c); HidD_FreePreparsedData(pp); }
        if (c.OutputReportByteLength >= 8 && c.OutputReportByteLength <= 64) { got = h; *len = c.OutputReportByteLength; mlog("rev lights: Logitech 046D:%04X", pid); } else CloseHandle(h); }
    SetupDiDestroyDeviceInfoList(s); if (got == INVALID_HANDLE_VALUE) g_led_state = -2; return got; }
static bool led_logi(HANDLE h, int len, int mask) { int lit = 0; while (lit < 10 && (mask >> lit) & 1) lit++; BYTE b[64] = {0}; b[1] = 0xF8; b[2] = 0x12; b[3] = (BYTE)((1 << ((lit + 1) / 2)) - 1); b[7] = 1; DWORD w = 0; return (WriteFile(h, b, len, &w, NULL) && (int)w == len) || HidD_SetOutputReport(h, b, len); }
static DWORD WINAPI led_main(void *u) {
    (void)u; HANDLE h = INVALID_HANDLE_VALUE; int len = 0, last = -1, kind = 0; u64 tried = 0, sent = 0;
    while (!g_led_quit) { Sleep(33); int w = g_led_want < 0 ? -1 : led_sweep(g_led_want); u64 t = now_ms(); int vid = LOWORD(g_wheel_id), k = vid == 0x346E ? 1 : vid == 0x046D ? 2 : 0;
        if (w < 0 || !k || k != kind) { if (h != INVALID_HANDLE_VALUE) { if (last > 0) { if (kind == 1) led_moza(h, 0); else led_logi(h, len, 0); } CloseHandle(h); h = INVALID_HANDLE_VALUE; } last = -1; kind = k; if (w < 0 || !k) { if (w >= 0) g_led_state = -2; continue; } }
        if (w == last && t - sent < 500) continue; if (h == INVALID_HANDLE_VALUE) { if (tried && t - tried < 5000) continue; tried = t; h = k == 1 ? led_moza_open() : led_logi_open(&len); if (h == INVALID_HANDLE_VALUE) continue; }
        if (k == 1 && InterlockedExchange(&g_led_mode, 0)) { led_rpmmode(h); Sleep(60); } if (k == 1 ? led_moza(h, w) : led_logi(h, len, w)) { last = w; sent = t; g_led_state = 1; } else { mlog("rev lights: write failed (error %lu)", GetLastError()); CloseHandle(h); h = INVALID_HANDLE_VALUE; last = -1; } }
    if (h != INVALID_HANDLE_VALUE) { if (last > 0) { if (kind == 1) led_moza(h, 0); else led_logi(h, len, 0); } CloseHandle(h); } return 0; }
static void led_tick(bool driving) {
    if (!g_led_on) { g_led_want = -1; return; } if (!g_led_thr) { g_led_quit = 0; g_led_thr = CreateThread(NULL, 0, led_main, NULL, 0, NULL); }
    float p = driving ? g_show_share * 100 : 0, full = g_sla_auto && g_sh_own > 0 ? g_sh_own * 100 : g_led_full, from = g_led_from < full - 1 ? g_led_from : full - 1; int lit = p < from ? 0 : (int)ceilf((p - from) / (full - from) * 10); if (lit > 10) lit = 10; int m = (1 << lit) - 1; if (g_led_flash && p >= full && (now_ms() / 90) & 1) m = 0; g_led_want = m; }
static void led_stop(void) { if (!g_led_thr) return; g_led_quit = 1; if (WaitForSingleObject(g_led_thr, 1500) == WAIT_OBJECT_0) { CloseHandle(g_led_thr); g_led_thr = NULL; } }
