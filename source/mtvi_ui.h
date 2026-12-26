// ---- MTVI's own panel (0.9.79; tall layout, size and own mouse 0.9.80), drawn with ViceHook's overlay on a 1440 x 810 canvas, scaled to the window.
// Every row comes from mtvi_rows.h. Nothing is drawn or read while it is closed, except the open key.
#include "mtvi_fonts.h"
typedef struct { u32 size; float x, y; BOOL inside; u32 buttons; i32 wheel; } VhMouse_;
typedef struct { WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; } VhPad_;
static void (*vh_textFont)(const char*, float, float, float, u32, int, int); static void (*vh_poly)(const float*, int, u32);
static int (*vh_createFont)(const char*, int, BOOL); static float (*vh_widthFont)(const char*, float, int);
static BOOL (*vh_mouse)(VhMouse_*); static void (*vh_block)(u32); static BOOL (*vh_pad)(VhPad_*);
static int (*vh_ownPush)(HMODULE, const char*, u32); static BOOL (*vh_ownPop)(int); static BOOL (*vh_ownTop)(int);
static int uf[5] = {-1, -1, -1, -1, -1}; static float uf_lh = 1.574f; // regular, semibold, bold, logo, gauge figures; line height of the font
static HMODULE ui_mod;

static int ui_tone = 2, ui_light;
static const char *TONE[4][2] = {{"Đen trắng", "Black and white"}, {"Pantone 2027 Aqua Splash", "Pantone 2027 Aqua Splash"}, {"Xanh sáng", "Bright blue"}, {"Cam", "Orange"}};
static const u32 TONEC[4] = {0, 0x85ced1, 0x1abeff, 0xff7a1a};
static u32 mixc(u32 a, u32 b, float k) { u32 o = 0; for (int s = 0; s <= 16; s += 8) o |= (u32)lroundf(((a >> s) & 255) * k + ((b >> s) & 255) * (1 - k)) << s; return o; }
#define OPQ(c) (((u32)(c) << 8) | 0xFFu)
static void ui_theme(void) {
    bool mono = ui_tone == 0; u32 a = mono ? (ui_light ? 0x1a1a1a : 0xf4f4f4) : TONEC[ui_tone]; float m = mono ? 0 : 1;
    if (ui_light) UT = (UiTheme){(mixc(a, 0xfafafa, 0.03f * m) << 8) | 0xF7, OPQ(mixc(a, 0xededed, 0.08f * m)), OPQ(0xffffff), OPQ(0xd9dcdd), OPQ(0x9aa0a3), OPQ(0x14181a), OPQ(0x50575b), OPQ(a), mono ? OPQ(0xffffff) : OPQ(0x0c1113), mono ? OPQ(0x14181a) : OPQ(mixc(a, 0, 0.42f)), OPQ(0x2a2f32), OPQ(0xc1c7ca)};
    else UT = (UiTheme){(mixc(a, 0x0c0c0c, 0.02f * m) << 8) | 0xF5, OPQ(mixc(a, 0x141414, 0.045f * m)), OPQ(mixc(a, 0x1f1f1f, 0.06f * m)), OPQ(mixc(a, 0x272727, 0.06f * m)), OPQ(mixc(a, 0x464646, 0.12f * m)), OPQ(0xf5f6f6), OPQ(mixc(a, 0xa8a8a8, 0.1f * m)), OPQ(a), OPQ(0x0c1113), OPQ(a), OPQ(mixc(a, 0x474747, 0.1f * m)), OPQ(mixc(a, 0x353535, 0.08f * m))}; }

// ---- drawing ----
static float uCW = 1440, uCH = 810; // window size, scale, canvas origin, canvas size
static bool uT; // this frame is the tall layout
static float ui_base(void) { return fminf(uW / uCW, uH / uCH); }
static void ui_place(void) { uCW = uT ? 600 : 1440; uCH = uT ? 1060 : 810; ui_sz[uT] = clampf(ui_sz[uT], 0.45f, 1); uS = ui_base() * ui_sz[uT]; uX = (uW - uCW * uS) * clampf(ui_fx[uT], 0, 1); uY = (uH - uCH * uS) * clampf(ui_fy[uT], 0, 1); }
static void U_rect(float x, float y, float w, float h, u32 c) { if (w > 0 && h > 0) vh_drawRect((uX + x * uS) / uW, (uY + y * uS) / uH, w * uS / uW, h * uS / uH, c); }
static void U_poly(const float *p, int n, u32 c) { if (!vh_poly || n > 60) return; float q[120]; for (int i = 0; i < n; i++) { q[2 * i] = (uX + p[2 * i] * uS) / uW; q[2 * i + 1] = (uY + p[2 * i + 1] * uS) / uH; } vh_poly(q, n, c); }
static void U_skew(float x, float y, float w, float h, u32 c) { float k = 0.1247f * h, p[8] = {x + k, y, x + w + k, y, x + w - k, y + h, x - k, y + h}; if (vh_poly) U_poly(p, 4, c); else U_rect(x, y, w, h, c); }
static float U_w(const char *s, float px, int f) { if (!s[0]) return 0; return vh_widthFont && uf[f] >= 0 ? vh_widthFont(s, px * uS / uH, uf[f]) * uW / uS : strlen(s) * px * 0.5f; }
static void U_text(const char *s, float x, float mid, float px, u32 c, int al, int f) { // mid = the middle of the line
    if (!s || !s[0]) return; float top = mid - px * uf_lh * 0.5f, sz = px * uS / uH, xx = (uX + x * uS) / uW, yy = (uY + top * uS) / uH;
    if (vh_textFont && uf[f] >= 0) vh_textFont(s, xx, yy, sz, c, al, uf[f]); else vh_drawText(s, xx, yy, sz, c, al); }
static void U_fit(const char *s, float x, float mid, float w, float px, u32 c, int f) { // one line, cut with dots when it is too long
    if (U_w(s, px, f) <= w) { U_text(s, x, mid, px, c, 0, f); return; } char b[256]; int n = snprintf(b, 250, "%s", s); if (n > 249) n = 249;
    while (n > 0) { n--; while (n > 0 && ((unsigned char)b[n] & 0xC0) == 0x80) n--; while (n > 0 && b[n - 1] == ' ') n--; strcpy(b + n, "..."); if (U_w(b, px, f) <= w) break; } U_text(b, x, mid, px, c, 0, f); }
static void U_frame(float x, float y, float w, float h, u32 c) { U_rect(x, y, w, 1.3f, c); U_rect(x, y + h - 1.3f, w, 1.3f, c); U_rect(x, y, 1.3f, h, c); U_rect(x + w - 1.3f, y, 1.3f, h, c); }
static float U_wrap(const char *s, float x, float y, float w, float px, float lh, u32 c, int f, bool draw) { // returns the height
    char line[512] = "", word[128], tryl[640]; float y0 = y; const char *p = s;
    while (*p) { int n = 0; while (*p && *p != ' ' && n < 126) word[n++] = *p++; word[n] = 0; while (*p == ' ') p++;
        snprintf(tryl, sizeof tryl, "%s%s%s", line, line[0] ? " " : "", word);
        if (line[0] && U_w(tryl, px, f) > w) { if (draw) U_text(line, x, y + lh / 2, px, c, 0, f); y += lh; snprintf(line, sizeof line, "%s", word); } else snprintf(line, sizeof line, "%.511s", tryl); }
    if (line[0]) { if (draw) U_text(line, x, y + lh / 2, px, c, 0, f); y += lh; } return y - y0; }

// ---- input ----
static float mx_, my_, mpx, mpy; static bool m_dn, m_hit, m_rel; static int m_wh; static bool m_soft; // soft: MTVI draws the pointer
static void ui_layout_save(void);
static bool k_up, k_dn, k_lt, k_rt, k_ok, k_esc, k_pg_l, k_pg_r;
static int ui_page, ui_sel, ui_top, ui_adv, ui_modal, ui_step, ui_drag = -1, ui_own, ui_calseq, ui_hover = -1, ui_hopt = -1;
static int ui_wdrag; static float ui_gx, ui_gy; static bool ui_kbd; static char ui_msg[200]; static u64 ui_msg_t; static float ui_snap[UR_N]; static bool ui_dirty;
enum { UM_NONE, UM_WIZ, UM_BINDS, UM_TEXT, UM_TEST }; static int ui_bset; static char ui_ttl[80], ui_txt[8][160]; static int ui_ntxt;
static void ui_say(const char *s) { snprintf(ui_msg, sizeof ui_msg, "%s", s); ui_msg_t = now_ms(); }
static bool ui_in(float x, float y, float w, float h) { return mx_ >= x && mx_ < x + w && my_ >= y && my_ < y + h; }
static bool ui_click(float x, float y, float w, float h) { return m_hit && ui_in(x, y, w, h); }
static const char *vk_name(int k, char *b, int n) {
    static const struct { int k; const char *s; } N[] = {{VK_END, "End"}, {VK_HOME, "Home"}, {VK_PRIOR, "Page Up"}, {VK_NEXT, "Page Down"}, {VK_INSERT, "Insert"}, {VK_DELETE, "Delete"}, {VK_PAUSE, "Pause"}, {VK_SCROLL, "Scroll Lock"}, {VK_TAB, "Tab"}, {VK_CAPITAL, "Caps Lock"}, {VK_OEM_3, "`"}, {VK_OEM_5, "\\"}, {VK_OEM_4, "["}, {VK_OEM_6, "]"}, {VK_OEM_1, ";"}, {VK_OEM_7, "'"}, {VK_OEM_MINUS, "-"}, {VK_OEM_PLUS, "="}, {VK_OEM_COMMA, ","}, {VK_OEM_PERIOD, "."}, {VK_OEM_2, "/"}};
    for (size_t i = 0; i < sizeof N / sizeof *N; i++) if (N[i].k == k) return N[i].s;
    if (k >= VK_F1 && k <= VK_F24) snprintf(b, n, "F%d", k - VK_F1 + 1); else if (k >= VK_NUMPAD0 && k <= VK_NUMPAD9) snprintf(b, n, "Num %d", k - VK_NUMPAD0); else if ((k >= 'A' && k <= 'Z') || (k >= '0' && k <= '9')) snprintf(b, n, "%c", k); else snprintf(b, n, "0x%02X", k); return b; }
static const char *key_taken(int k) { // keys the port, Kerosene, ViceHook or VISE use (from their own sources and this PC's setup)
    if (k == GA_VK[GA_CAMERA]) return L("đổi góc nhìn", "the camera view");
    switch (k) { case VK_F1: case VK_F2: case VK_F3: case VK_F4: case VK_F11: case VK_F12: return g_host_kero ? "Kerosene" : PORT_NAME[g_port]; case VK_HOME: return g_host_kero ? "Kerosene" : NULL; case VK_F5: case VK_F6: case VK_F7: case VK_F8: case VK_F9: case VK_F10: return PORT_NAME[g_port];
        case VK_INSERT: case VK_OEM_3: return "ViceHook"; case VK_DELETE: return "VISE"; case VK_ESCAPE: case VK_RETURN: case VK_UP: case VK_DOWN: case VK_LEFT: case VK_RIGHT: case VK_BACK: case VK_SPACE: case VK_TAB: return L("menu", "menus");
        case 'W': case 'A': case 'S': case 'D': case 'E': case 'F': case 'Q': case 'R': case 'C': case 'V': case 'M': case 'H': case 'G': return L("game", "the game"); }
    for (int b = 0; b < B_COUNT; b++) if (C.bind[CL_KEY][b].type == 1 && C.bind[CL_KEY][b].code == k) return BIND_KEYS[b];
    return NULL; }
static void ui_text_modal(const char *t) { ui_modal = UM_TEXT; snprintf(ui_ttl, sizeof ui_ttl, "%s", t); ui_ntxt = 0; }
static void ui_keys_check(void) { char a[24], b[24]; ui_text_modal(L("Phím đang dùng", "Keys in use"));
    const char *t = key_taken(g_ui_key);
    if (t) snprintf(ui_txt[ui_ntxt++], 160, L("%s: mở bảng MTVI. TRÙNG với %s, nên đổi trong Công cụ.", "%s: MTVI panel. CLASHES with %s, change it under Tools."), vk_name(g_ui_key, a, 24), t);
    else snprintf(ui_txt[ui_ntxt++], 160, L("%s: mở bảng MTVI. Không trùng.", "%s: MTVI panel. No clash."), vk_name(g_ui_key, a, 24));
    snprintf(ui_txt[ui_ntxt++], 160, L("%s: đổi góc nhìn (%s)", "%s: camera view (%s)"), vk_name(GA_VK[GA_CAMERA], b, 24), PORT_NAME[g_port]);
    if (!g_host_kero) snprintf(ui_txt[ui_ntxt++], 160, L("F1 đến F12: %s", "F1 to F12: %s"), PORT_NAME[g_port]);
    else { snprintf(ui_txt[ui_ntxt++], 160, L("F5 đến F10: %s", "F5 to F10: %s"), PORT_NAME[g_port]);
    snprintf(ui_txt[ui_ntxt++], 160, "F1 %s F4, F11, F12, Home: Kerosene", L("đến", "to")); }
    snprintf(ui_txt[ui_ntxt++], 160, "Insert, `: ViceHook     Delete: VISE");
    snprintf(ui_txt[ui_ntxt++], 160, "%s", L("Còn trống: End, Page Up, Page Down, Pause, Scroll Lock", "Free: End, Page Up, Page Down, Pause, Scroll Lock")); }
static void ui_about(void) { ui_text_modal("MTVI 1.0 by Martin Phạm");
    snprintf(ui_txt[ui_ntxt++], 160, "%s", L("Hộp số, vô lăng và lực phản hồi cho GTA VI. Viết cùng Claude.", "Gearbox, steering wheel and force feedback for GTA VI. Written with Claude."));
    snprintf(ui_txt[ui_ntxt++], 160, "%s", L("Dựa trên Manual Transmission của ikt, được ikt đồng ý.", "Based on Manual Transmission by ikt, with his OK."));
    snprintf(ui_txt[ui_ntxt++], 160, "%s", L("Cảm giác đường, đồng hồ, đèn vòng tua: Wheel Bridge của maruyamajin (mrmJin), được đồng ý.", "Road feel, gauges, rev lights: Wheel Bridge by maruyamajin (mrmJin), with his OK."));
    snprintf(ui_txt[ui_ntxt++], 160, "%s", L("Chạy trên ViceHook (Ethan Aldrich), gắn được vào Kerosene (NaVAWU). Font Saira (Omnibus-Type).", "Runs on ViceHook (Ethan Aldrich), fits into Kerosene (NaVAWU). Saira font (Omnibus-Type)."));
    snprintf(ui_txt[ui_ntxt++], 160, "%s", L("Giấy phép GPL-3.0. Mã nguồn đi kèm.", "GPL-3.0 licence. Source code included.")); }
static void hud_edit_open(void) { g_hwedit = 1; hw_sel = -1; }
static void ui_test_open(void) { ui_modal = UM_TEST; }
static void ui_wizard_open(void) { ui_modal = UM_WIZ; ui_step = 0; }
static void ui_binds_open(int set) { ui_modal = UM_BINDS; ui_bset = set; ui_sel = ui_top = 0; }
static void ui_cal_pedals(void) { if (!g_ndev) { ui_say(L("Không thấy vô lăng.", "No wheel found.")); return; } a_cal(WZ_THR); ui_calseq = 1; }

// ---- setup code: the feel pages as one line of text ----
static bool code_row(int i) { const UiRow *r = &UR[i]; return r->page >= 2 && r->page <= 5 && r->type != RT_ACTION && strcmp(r->key, "preset") && strcmp(r->key, "percar") && strcmp(r->key, "path") && r->key[0] != 0; }
static void code_copy(void) {
    static char b[4096]; int n = snprintf(b, sizeof b, "MTVI1"); for (int i = 0; i < UR_N; i++) if (code_row(i)) n += snprintf(b + n, sizeof b - n, ";%s=%g", UR[i].key, ur_get(i));
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, n + 1); if (!h) return; memcpy(GlobalLock(h), b, n + 1); GlobalUnlock(h);
    if (OpenClipboard(NULL)) { EmptyClipboard(); if (!SetClipboardData(CF_TEXT, h)) GlobalFree(h); CloseClipboard(); ui_say(L("Đã chép. Dán (Ctrl+V) vào tin nhắn để gửi.", "Copied. Paste it into a message to send it.")); } else GlobalFree(h); }
static int code_parse(const char *p) { // applies what it knows, inside each row's limits; anything else is ignored
    if (strncmp(p, "MTVI1", 5)) return -1; int done = 0; p += 5;
    while (*p == ';') { p++; char k[24]; int n = 0; while (*p && *p != '=' && *p != ';' && n < 23) k[n++] = *p++; k[n] = 0; if (*p != '=') break; p++;
        char num[32]; n = 0; while (*p && *p != ';' && n < 31) num[n++] = *p++; num[n] = 0; char *e; float v = strtof(num, &e); if (e == num || !isfinite(v)) continue;
        for (int i = 0; i < UR_N; i++) if (code_row(i) && !strcmp(UR[i].key, k)) { ur_set(i, clampf(v, UR[i].mn, UR[i].type == RT_TOGGLE ? 1 : UR[i].type == RT_CHOICE ? (float)(UR[i].nopt - 1) : UR[i].mx)); done++; } }
    return done; }
static void code_paste(void) {
    int n = -1; if (OpenClipboard(NULL)) { HANDLE h = GetClipboardData(CF_TEXT); const char *s = h ? GlobalLock(h) : NULL; if (s) { static char b[4096]; while (*s == ' ' || *s == '\n' || *s == '\r') s++; snprintf(b, sizeof b, "%s", s); GlobalUnlock(h); n = code_parse(b); } CloseClipboard(); }
    if (n < 0) ui_say(L("Bộ nhớ tạm không có mã MTVI.", "There is no MTVI code on the clipboard.")); else { char m[96]; snprintf(m, sizeof m, L("Đã dán %d mục. Không ưng thì bấm Hoàn tác.", "Pasted %d settings. Undo brings yours back."), n); ui_say(m); ui_dirty = true; } }

// ---- auto-tune: 45 s of driving, then the peaks (95%) go to a comfortable share of the base ----
static void tune_start(void) { memset(g_tune_b, 0, sizeof g_tune_b); g_tune_n = 0; g_tune_s = 0; g_tune_on = 1; ui_say(L("Đóng bảng rồi lái bình thường 45 giây, có vài khúc cua.", "Close the panel and drive normally for 45 seconds, corners included.")); }
static float tune_result(float p95, float gain, float nm) { // what the strength should be; never more than a third either way per run
    float want = 0.55f * clampf(4.0f / (nm > 0.5f ? nm : 3.9f), 0.25f, 1.0f); return clampf(gain * clampf(want / (p95 > 0.05f ? p95 : 0.05f), 0.7f, 1.3f), 15, 200); }
static void tune_tick(void) {
    if (!g_tune_on || g_tune_s < 45) return; g_tune_on = 0; unsigned acc = 0, want = (unsigned)(g_tune_n * 0.95f); float p95 = 1; for (int i = 0; i < 100; i++) { acc += g_tune_b[i]; if (acc >= want) { p95 = (i + 1) * 0.02f; break; } }
    float old = C.ffb_gain; C.ffb_gain = roundf(tune_result(p95, old, C.v3_maxnm)); g_cfg_dirty = 1; char m[160]; snprintf(m, sizeof m, L("Tổng lực %.0f%% -> %.0f%%", "Overall strength %.0f%% -> %.0f%%"), old, C.ffb_gain);
    mlog("tune: p95 %.2f over %.0f s: %s", p95, g_tune_s, m); G->notify("MTVI", L("Tự cân lực xong", "Auto-tune done"), m); ui_say(m); }

// ---- open, close ----
static void ui_log_changes(void) { char b[900]; int n = 0; for (int i = 0; i < UR_N && n < 820; i++) if (UR[i].type != RT_ACTION && fabsf(ur_get(i) - ui_snap[i]) > 1e-4f) n += snprintf(b + n, sizeof b - n, " %s %g->%g", UR[i].key, ui_snap[i], ur_get(i)); mlog("panel: changed%s", n ? b : " nothing"); }
static void ui_open(void) { if (!vh_drawText) return; g_ui_open = 1; ui_modal = 0; ui_drag = -1; ui_key_wait = 0; ui_msg[0] = 0; ui_dirty = false; ui_wdrag = 0; uT = ui_tall; ui_place(); mouse_on(true, (uX + uCW * uS * 0.5f) / uW, (uY + uCH * uS * 0.4f) / uH); for (int i = 0; i < UR_N; i++) ui_snap[i] = UR[i].type == RT_ACTION ? 0 : ur_get(i);
    if (vh_ownPush && !ui_own) ui_own = vh_ownPush(ui_mod, "MTVI", mh_use ? 1 | 2 | 8 : 2 | 4 | 8); // without the hooks the keys are read the normal way, which a keyboard block would shut for MTVI too; the game's own reads are masked in mtvi_mouse.h
    m_dn = true; mlog("panel: open"); }
static u64 ui_closed_t; static void ui_close(bool save) { if (!g_ui_open) return; g_ui_open = 0; ui_closed_t = now_ms(); ui_layout_save(); g_hwedit = 0; if (save) dash_save(); ui_log_changes(); mlog("panel: mouse %s, %ld moves; %s %.0f%%", mouse_state(), mouse_moves(), ui_tall ? "tall" : "wide", ui_sz[ui_tall] * 100); mouse_on(false, 0, 0); if (ui_own && vh_ownPop) vh_ownPop(ui_own); ui_own = 0; if (save) { cfg_save(); ini_wi("ui_tone", ui_tone); ini_wi("ui_light", ui_light); ini_wi("ui_adv", ui_adv); } mlog("panel: closed"); }
static void ui_undo(void) { // presets first: they move other rows
    for (int i = 0; i < UR_N; i++) if (!strcmp(UR[i].key, "preset") && ur_get(i) != ui_snap[i]) ur_set(i, ui_snap[i]);
    for (int i = 0; i < UR_N; i++) if (UR[i].type != RT_ACTION && fabsf(ur_get(i) - ui_snap[i]) > 1e-4f && strcmp(UR[i].key, "pvp") && !(!strcmp(UR[i].key, "pcam") && ui_snap[i] > 1.5f)) ur_set(i, ui_snap[i]); 
    ui_dirty = false; ui_say(L("Đã quay về lúc vừa mở bảng.", "Back to how it was when you opened the panel.")); }
static void ui_init(void) {
    HMODULE m = GetModuleHandleA("ViceHook.dll"); if (!m) return; GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)ui_init, &ui_mod);
    vh_textFont = (void*)GetProcAddress(m, "drawTextFont"); vh_poly = (void*)GetProcAddress(m, "drawPoly"); vh_createFont = (void*)GetProcAddress(m, "createFont"); vh_widthFont = (void*)GetProcAddress(m, "getTextWidthFont");
    vh_mouse = (void*)GetProcAddress(m, "getMouseState"); vh_block = (void*)GetProcAddress(m, "blockGameInput"); vh_pad = (void*)GetProcAddress(m, "getPadState");
    vh_ownPush = (void*)GetProcAddress(m, "inputOwnerPush"); vh_ownPop = (void*)GetProcAddress(m, "inputOwnerPop"); vh_ownTop = (void*)GetProcAddress(m, "inputOwnerIsTop"); if (!vh_ownPop || !vh_ownTop) vh_ownPush = NULL; mh_use = !(vh_ownPush && vh_mouse);
    static const struct { const char *f; const unsigned char *d; size_t n; int fb; } FT[5] = {{"mtvi_reg.ttf", FONT_REG, sizeof FONT_REG, 3}, {"mtvi_semi.ttf", FONT_SEMI, sizeof FONT_SEMI, 0}, {"mtvi_bold.ttf", FONT_BOLD, sizeof FONT_BOLD, 0}, {"mtvi_logo.ttf", FONT_LOGO, sizeof FONT_LOGO, 1}, {"mtvi_num.ttf", FONT_NUM, sizeof FONT_NUM, -1}};
    bool own = vh_createFont != NULL; for (int i = 0; i < 5; i++) { char p[MAX_PATH + 32]; snprintf(p, sizeof p, "%s\\%s", g_dir, FT[i].f);
        if (GetFileAttributesA(p) == INVALID_FILE_ATTRIBUTES) { FILE *o = fopen(p, "wb"); if (o) { fwrite(FT[i].d, 1, FT[i].n, o); fclose(o); } }
        int id = -1; if (vh_createFont) { WCHAR w[MAX_PATH + 32]; char u[2 * MAX_PATH]; MultiByteToWideChar(CP_ACP, 0, p, -1, w, MAX_PATH + 32); WideCharToMultiByte(CP_UTF8, 0, w, -1, u, sizeof u, NULL, NULL); id = vh_createFont(u, 0, FALSE); }
        if (id < 0) { if (i < 4) own = false; id = vh_textFont ? FT[i].fb : -1; } uf[i] = id; }
    uf_lh = own ? 1.574f : 1.33f;
    ui_tall = ini_ri("ui_tall", 1) != 0; ui_sz[0] = ini_rf("ui_sz0", 0.72f); ui_sz[1] = ini_rf("ui_sz1", 0.86f); ui_fx[0] = ini_rf("ui_fx0", 0.5f); ui_fx[1] = ini_rf("ui_fx1", 0.985f); ui_fy[0] = ini_rf("ui_fy0", 0.5f); ui_fy[1] = ini_rf("ui_fy1", 0.5f); ui_tone = ini_ri("ui_tone", 2) & 3; ui_light = ini_ri("ui_light", 0); ui_adv = ini_ri("ui_adv", 0); ui_theme();
    { int k = ini_ri("ui_key", VK_END); if (k > 7 && k < 255) g_ui_key = k; } g_percar = ini_ri("percar", 1); g_pergear = ini_ri("pergear", 1); g_pad_mute = ini_ri("pad_mute", 1); g_preset = ini_ri("preset", 0); if (g_preset < 0 || g_preset > 5) g_preset = 0;
    g_port_ini = ini_ri("port", 0); port_apply(); if (g_port == 0 && ini_ri("v0993", 0) == 0) { ini_wi("v0993", 1); if (g_ui_key == VK_END) { g_ui_key = VK_NEXT; ini_wi("ui_key", g_ui_key); } } char b[24]; mlog("panel: key %s, port %s%s, fonts %s, poly %d mouse %d owner %d, input %s", vk_name(g_ui_key, b, 24), PORT_NAME[g_port], g_port_ini ? " (chosen)" : "", own ? "Saira" : "Windows", vh_poly != NULL, vh_mouse != NULL, vh_ownPush != NULL, mh_use ? "own hooks" : "ViceHook's"); }

static bool rep(bool dn, int i) { static u64 t0[8], tl[8]; static bool was[8]; u64 t = now_ms(); if (!dn) { was[i] = false; return false; } if (!was[i]) { was[i] = true; t0[i] = t; return true; } if (t - t0[i] > 380 && t - tl[i] > 55) { tl[i] = t; return true; } return false; }
static void ui_layout_save(void) { ini_wi("ui_tall", ui_tall); ini_wf("ui_sz0", ui_sz[0]); ini_wf("ui_sz1", ui_sz[1]); ini_wf("ui_fx0", ui_fx[0]); ini_wf("ui_fx1", ui_fx[1]); ini_wf("ui_fy0", ui_fy[0]); ini_wf("ui_fy1", ui_fy[1]); }
static void ui_zoom(float d) { ui_sz[uT] = clampf(ui_sz[uT] + d, 0.45f, 1); char m[80]; snprintf(m, sizeof m, L("Cỡ bảng %.0f%%", "Panel size %.0f%%"), ui_sz[uT] * 100); ui_say(m); }
static bool ga_btn(int a) { return C.gbind[a] && wheel_btn(C.gbind[a] - 1); }
static void ui_input(void) {
    bool f = game_focused(); 
#define KD(k) (f && key_dn(k))
    DWORD hat = 0xFFFF; for (int d = 0; d < g_ndev; d++) if (g_dev[d].wheel && g_dev[d].ok) { DWORD p = g_dev[d].st.rgdwPOV[0]; if (LOWORD(p) != 0xFFFF && p < 36000) hat = p / 9000; }
    VhPad_ pd = {0}; if (vh_pad && g_src != SRC_WHEEL) vh_pad(&pd);
    k_up = rep(KD(VK_UP) || hat == 0 || ga_btn(GA_CAM_UP) || (pd.buttons & 1), 0); k_dn = rep(KD(VK_DOWN) || hat == 2 || ga_btn(GA_CAM_DOWN) || (pd.buttons & 2), 1);
    k_lt = rep(KD(VK_LEFT) || hat == 3 || ga_btn(GA_CAM_LEFT) || (pd.buttons & 4), 2); k_rt = rep(KD(VK_RIGHT) || hat == 1 || ga_btn(GA_CAM_RIGHT) || (pd.buttons & 8), 3);
    static bool pok, pes, pl, pr; bool ok = KD(VK_RETURN) || ga_btn(GA_HANDBRAKE) || (pd.buttons & 0x1000), es = KD(VK_ESCAPE) || KD(VK_BACK) || ga_btn(GA_MELEE) || (pd.buttons & 0x2000), l = KD(VK_PRIOR) || KD('Q') || (pd.buttons & 0x100), rr = KD(VK_NEXT) || KD('E') || (pd.buttons & 0x200);
    for (int d = 0; d < g_ndev; d++) if (g_dev[d].wheel) { if (C.bind[CL_WHEEL][B_DOWN].type == 2 && wheel_btn(C.bind[CL_WHEEL][B_DOWN].code)) l = true; if (C.bind[CL_WHEEL][B_UP].type == 2 && wheel_btn(C.bind[CL_WHEEL][B_UP].code)) rr = true; break; }
    if (g_ui_key == VK_PRIOR) l = false; if (g_ui_key == VK_NEXT) rr = false;
    k_ok = ok && !pok; k_esc = es && !pes; k_pg_l = l && !pl; k_pg_r = rr && !pr; pok = ok; pes = es; pl = l; pr = rr;
    if (k_up || k_dn || k_lt || k_rt || k_ok || k_pg_l || k_pg_r) ui_kbd = true;
    { bool mi = KD(VK_OEM_MINUS) || KD(VK_SUBTRACT), pl2 = KD(VK_OEM_PLUS) || KD(VK_ADD); if (!ui_key_wait) { if (rep(mi, 4)) ui_zoom(-0.04f); if (rep(pl2, 5)) ui_zoom(0.04f); } }
    static i32 lw; static float ox, oy; static int from; VhMouse_ m = {sizeof(VhMouse_), 0}; bool held = false, mine = mouse_get(&m.x, &m.y, &m.buttons, &m.wheel, &held), have = mine || (vh_mouse && vh_mouse(&m));
    if (from != 1 + mine) { from = 1 + mine; lw = m.wheel; } if (!f) m.buttons = 0;
    if (!have && !vh_mouse) { POINT p; if (f && GetCursorPos(&p) && ScreenToClient(g_hwnd, &p)) { m.x = p.x / uW; m.y = p.y / uH; m.buttons = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) ? 1 : 0; have = true; } }
    if (!have) { m.buttons = 0; m.wheel = lw; } mpx = m.x * uW; mpy = m.y * uH; mx_ = (mpx - uX) / uS; my_ = (mpy - uY) / uS; if (fabsf(mpx - ox) + fabsf(mpy - oy) > 3) { ui_kbd = false; ox = mpx; oy = mpy; }
    bool dn = m.buttons & 1; m_hit = dn && !m_dn; m_rel = !dn && m_dn; m_dn = dn; m_wh = 0; static bool wi; if (wi && have) m_wh = (m.wheel - lw) / 120; if (have) { lw = m.wheel; wi = true; } if (m_hit) ui_kbd = false;
    CURSORINFO ci = {sizeof ci}; m_soft = held || !(GetCursorInfo(&ci) && (ci.flags & CURSOR_SHOWING)); }

// the rim: outer ring, three spokes, hub, a mark on top; turned by the player's real angle
static void ui_rim(float cx, float cy, float deg) {
    float a = deg * 3.14159265f / 180, ca = cosf(a), sa = sinf(a);
#define RX(x, y) (cx + (x) * ca - (y) * sa)
#define RY(x, y) (cy + (x) * sa + (y) * ca)
    const int N = 40; for (int i = 0; i < N; i++) { float t0 = i * 6.2831853f / N - 0.004f, t1 = (i + 1) * 6.2831853f / N + 0.004f, q[8]; float R1 = 135, R0 = 109; const float v[4][2] = {{sinf(t0) * R1, -cosf(t0) * R1}, {sinf(t1) * R1, -cosf(t1) * R1}, {sinf(t1) * R0, -cosf(t1) * R0}, {sinf(t0) * R0, -cosf(t0) * R0}};
        for (int k = 0; k < 4; k++) { q[2 * k] = RX(v[k][0], v[k][1]); q[2 * k + 1] = RY(v[k][0], v[k][1]); } U_poly(q, 4, i == 0 || i == N - 1 ? UT.acc : UT.rim); }
    static const float SP[3][12] = {{-112, -34, -42, -38, -26, -14, -26, 24, -48, 14, -112, 0}, {112, -34, 42, -38, 26, -14, 26, 24, 48, 14, 112, 0}, {-22, 14, 22, 14, 26, 60, 30, 112, -30, 112, -26, 60}};
    for (int s = 0; s < 3; s++) { float q[12]; for (int k = 0; k < 6; k++) { q[2 * k] = RX(SP[s][2 * k], SP[s][2 * k + 1]); q[2 * k + 1] = RY(SP[s][2 * k], SP[s][2 * k + 1]); } U_poly(q, 6, UT.rim); }
    { float q[8] = {RX(-32, -20), RY(-32, -20), RX(32, -20), RY(32, -20), RX(32, 24), RY(32, 24), RX(-32, 24), RY(-32, 24)}; U_poly(q, 4, UT.rim); }
    float h[40]; for (int i = 0; i < 20; i++) { h[2 * i] = cx + sinf(i * 0.314159f) * 21; h[2 * i + 1] = cy - cosf(i * 0.314159f) * 21; } U_poly(h, 20, UT.acc); }

static bool ui_btn(float x, float y, float w, float h, const char *s, int style, bool foc) { // 0 outline, 1 filled skew, 2 pressed
    bool hv = ui_in(x, y, w, h) && !ui_kbd; if (style == 1) { U_skew(x, y, w, h, UT.acc); U_text(s, x + w / 2, y + h / 2, 17, UT.on, 1, 2); }
    else { U_rect(x, y, w, h, style == 2 ? UT.fg : hv || foc ? UT.line2 : UT.card); U_frame(x, y, w, h, UT.line2); U_text(s, x + w / 2, y + h / 2, 16, style == 2 ? (UT.bg | 0xFF) : UT.fg, 1, 1); }
    return ui_click(x, y, w, h); }
static bool ui_cardb(float x, float y, float w, float h, const char *n, const char *t, bool on, float px) {
    bool hv = ui_in(x, y, w, h) && !ui_kbd; U_rect(x, y, w, h, on ? UT.acc : UT.card); if (hv && !on) U_frame(x, y, w, h, UT.line2); u32 c = on ? UT.on : UT.fg;
    U_text(n, x + 18, y + 14 + px * 0.6f, px, c, 0, 2); U_wrap(t, x + 18, y + h - 38, w - 30, 14.5f, 20, c, 0, true); return ui_click(x, y, w, h); }

static bool row_vis(int i) { return UR[i].page == ui_page && (ui_adv || !UR[i].adv); }
static int row_opts(int i, const char **o) { // choice labels of a row (the wheel's models depend on the brand)
    if (!strcmp(UR[i].key, "model")) { if (g_wbrand > 2) return 0; for (int k = 0; k < WB[g_wbrand].n; k++) o[k] = WB[g_wbrand].m[k].name; return WB[g_wbrand].n; }
    for (int k = 0; k < UR[i].nopt; k++) o[k] = UO[UR[i].opt][k].n[C.lang]; return UR[i].nopt; }
static void row_changed(int i, float v) { float old = ur_get(i); ur_set(i, v); if (fabsf(ur_get(i) - old) > 1e-5f) { ui_dirty = true; if (!ui_msg[0] || now_ms() - ui_msg_t > 200) ui_msg[0] = 0; } }
static void row_key(int i, int dir, bool ok) {
    const UiRow *r = &UR[i]; float v = ur_get(i); if (r->type == RT_ACTION) { if (!strcmp(r->key, "skin") && dir) skin_next(dir); else if (ok) ur_act(i); }
    else if (r->type == RT_TOGGLE) { if (ok || dir) row_changed(i, v > 0.5f ? 0 : 1); }
    else if (r->type == RT_CHOICE) { const char *o[8]; int n = row_opts(i, o), k = (int)v + (ok ? 1 : dir); if (n) row_changed(i, (float)((k % n + n) % n)); }
    else if (dir) { float s = r->st * (r->mx - r->mn) / r->st > 60 * r->st ? r->st * (key_dn(VK_SHIFT) ? 10 : 1) : r->st; v = roundf(v / r->st) * r->st + dir * s; row_changed(i, clampf(v, r->mn, r->mx)); } }
static void fmt_val(const UiRow *r, float v, char *b, int n) { int d = r->st >= 1 ? 0 : r->st >= 0.1f ? 1 : r->st >= 0.01f ? 2 : 3; snprintf(b, n, "%.*f%s", d, v, r->unit); if (!C.lang) for (char *c = b; *c; c++) if (*c == '.' && c > b && c[-1] >= '0' && c[-1] <= '9') { *c = ','; break; }
    }

static float ui_def(int i) { // the built-in value of a row, NAN where there is none
    const char *k = UR[i].key; if (g_wbrand <= 2 && !strcmp(k, "x0_5")) return WB[g_wbrand].m[g_wmodel].nm; if (!strcmp(k, "minf")) return g_wdrive == 0 ? 8 : g_wdrive == 1 ? 4 : 0; return UD[i]; }
static bool def_off(int i, float v) { float d = ui_def(i); return isfinite(d) && fabsf(v - d) > UR[i].st * 0.4f; }
static void def_text(int i, char *b, int n) { // "1,0", "On", or the choice's name
    float d = ui_def(i); const UiRow *r = &UR[i]; const char *o[8]; if (r->type == RT_SLIDER) fmt_val(r, d, b, n); else if (r->type == RT_TOGGLE) snprintf(b, n, "%s", d > 0.5f ? L("Bật", "On") : L("Tắt", "Off")); else { int c = row_opts(i, o); snprintf(b, n, "%s", (int)d < c ? o[(int)d] : ""); } }
// a tick on the bar where the built-in value sits, and next to the number a button that goes back to it
static void def_mark(int i, float x, float w, float my) { float d = ui_def(i); if (isfinite(d)) U_rect(x + w * clampf((d - UR[i].mn) / (UR[i].mx - UR[i].mn), 0, 1) - 1.5f, my - 9, 3, 18, UT.fg); }
static float def_chip(int i, float xr, float mid, float v) { // returns its width
    if (!def_off(i, v) || ui_drag == i) return 0; char d[24], b[64]; def_text(i, d, sizeof d); snprintf(b, sizeof b, L("Về mặc định %s", "Back to %s"), d); float w = U_w(b, 13, 1) + 18; bool hv = ui_in(xr - w, mid - 13, w, 26) && !ui_kbd; U_rect(xr - w, mid - 13, w, 26, hv ? UT.acc : UT.off); U_text(b, xr - w / 2, mid, 13, hv ? UT.on : UT.fg, 1, 1);
    if (ui_click(xr - w, mid - 13, w, 26)) { ui_sel = i; row_changed(i, ui_def(i)); } return w + 10; }
static float ui_tip_y;
static void ui_row(int i, float y, bool sel) {
    const UiRow *r = &UR[i]; float X0 = 32, X1 = 950; bool hv = ui_in(20, y, 944, 60) && !ui_kbd; if (hv) { ui_hover = i; ui_hopt = -1; ui_tip_y = y; } if (sel && ui_kbd) { ui_hover = i; ui_hopt = -1; ui_tip_y = y; }
    if ((sel && ui_kbd) || hv) U_rect(20, y + 1, 944, 58, UT.card); if (sel && ui_kbd) U_rect(20, y + 1, 4, 58, UT.acc);
    const char *hp = r->h[C.lang]; U_text(r->n[C.lang], X0, hp[0] ? y + 20 : y + 30, 17, UT.fg, 0, 1); if (hp[0]) U_text(hp, X0, y + 42, 14, UT.dim, 0, 0); U_rect(X0, y + 59, X1 - X0, 1, UT.line);
    float v = r->type == RT_ACTION ? 0 : ur_get(i);
    if (r->type == RT_SLIDER) {
        float x = 632, w = 220, k = clampf((v - r->mn) / (r->mx - r->mn), 0, 1), my = y + 30; U_rect(x, my - 3, w, 6, UT.off); U_rect(x, my - 3, w * k, 6, UT.acc); def_mark(i, x, w, my); U_skew(x + w * k - 6, my - 11, 12, 22, UT.fg);
        char b[32]; fmt_val(r, v, b, sizeof b); U_text(b, X1, my, 19, UT.fg, 2, 2); def_chip(i, 612, y + 18, v);
        if (ui_click(x - 12, y + 6, w + 24, 48)) { ui_drag = i; ui_sel = i; }
        if (ui_drag == i && m_dn) { float nv = r->mn + clampf((mx_ - x) / w, 0, 1) * (r->mx - r->mn); nv = clampf(roundf((nv - r->mn) / r->st) * r->st + r->mn, r->mn, r->mx); if (fabsf(nv - v) > r->st * 0.4f) row_changed(i, nv); } }
    else if (r->type == RT_TOGGLE) { bool on = v > 0.5f; U_skew(884, y + 17, 60, 26, on ? UT.acc : UT.off); U_skew(on ? 914 : 889, y + 21, 25, 18, on ? UT.on : UT.dim); if (ui_click(620, y, 344, 60)) { ui_sel = i; row_changed(i, on ? 0 : 1); } }
    else if (r->type == RT_CHOICE) { const char *o[8]; int n = row_opts(i, o); float x = X1, ws[8]; for (int k = n - 1; k >= 0; k--) { ws[k] = U_w(o[k], 15, 1) + 26; x -= ws[k] + (k < n - 1 ? 2 : 0); }
        if (!n) U_text(g_wname[0] ? g_wname : L("Chưa thấy vô lăng", "No wheel yet"), X1, y + 30, 16, UT.dim, 2, 1);
        for (int k = 0; k < n; k++) { bool on = k == (int)(v + 0.5f), h2 = ui_in(x, y + 8, ws[k], 44) && !ui_kbd; U_rect(x, y + 8, ws[k], 44, on ? UT.acc : h2 ? UT.line2 : UT.card); if (!on) U_frame(x, y + 8, ws[k], 44, UT.line); U_text(o[k], x + ws[k] / 2, y + 30, 15, on ? UT.on : UT.fg, 1, 1);
            if (h2) ui_hopt = k; if (ui_click(x, y + 8, ws[k], 44)) { ui_sel = i; row_changed(i, (float)k); } x += ws[k] + 2; } }
    else { const char *t = r->btn[C.lang]; char b[24]; if (!strcmp(r->key, "key")) t = ui_key_wait == 1 ? "..." : vk_name(g_ui_key, b, 24); if (!strcmp(r->key, "tune") && g_tune_on) { snprintf(b, sizeof b, "%.0f / 45 s", g_tune_s); t = b; } if (!strcmp(r->key, "skin")) t = strncmp(g_skin_name, "neon-", 5) ? g_skin_name : "Neon"; char eb[24]; if (!strcmp(r->key, "engb") && g_cf[CF_ENGINE]) { snprintf(eb, sizeof eb, L("Nút %d", "Button %d"), g_cf[CF_ENGINE] % 128); t = eb; } if (!strcmp(r->key, "neon") || !strcmp(r->key, "neonc")) t = neon_name(r->key[4]); if (r->key[0] == 'd' && r->key[1] == 'r' && r->key[2] && !r->key[3]) { static const char K[] = "drnph"; int q = (int)(strchr(K, r->key[2]) - K); if (g_dr_cap == q + 1) t = L("Bấm nút...", "Press..."); else if (g_dr_btn[q]) { snprintf(b, sizeof b, L("Nút %d", "Button %d"), g_dr_btn[q]); t = b; } }
        float w = U_w(t, 15, 1) + 36; if (w < 96) w = 96; if (ui_btn(X1 - w, y + 8, w, 44, t, 0, sel && ui_kbd)) { ui_sel = i; ur_act(i); } } }

static bool ui_tiptext(char ttl[160], char txt[640]) {
    if (ui_hover < 0) return false; const UiRow *r = &UR[ui_hover]; snprintf(ttl, 160, "%s", r->n[C.lang]); snprintf(txt, 640, "%s", r->i[C.lang]);
    if (ui_hopt >= 0) { if (!strcmp(r->key, "model") && g_wbrand <= 2) { const WheelModel *w = &WB[g_wbrand].m[ui_hopt]; snprintf(ttl, 160, "%s %s", WB[g_wbrand].name, w->name);
            const char *dt = NULL; for (int i = 0; i < UR_N; i++) if (!strcmp(UR[i].key, "drive")) dt = UO[UR[i].opt][w->drive].i[C.lang]; snprintf(txt, 640, L("Lực mạnh nhất khoảng %.1f Nm, xoay tối đa %d°. %s", "Peak force about %.1f Nm, turns up to %d°. %s"), w->nm, w->deg, dt ? dt : ""); }
        else if (r->opt >= 0 && UO[r->opt][ui_hopt].i[C.lang] && UO[r->opt][ui_hopt].i[C.lang][0]) { snprintf(ttl, 160, "%s: %s", r->n[C.lang], UO[r->opt][ui_hopt].n[C.lang]); snprintf(txt, 640, "%s", UO[r->opt][ui_hopt].i[C.lang]); } }
    if (r->type != RT_ACTION && isfinite(ui_def(ui_hover))) { char d[64]; def_text(ui_hover, d, sizeof d); size_t n = strlen(txt); if (d[0]) snprintf(txt + n, 640 - n, def_off(ui_hover, ur_get(ui_hover)) ? L("%sMặc định: %s.", "%sDefault: %s.") : L("%sMặc định: %s, đang để đúng mức này.", "%sDefault: %s, as it is now."), n ? " " : "", d); }
    return true; }
static void ui_tip(void) {
    char ttl[160], txt[640]; if (!ui_tiptext(ttl, txt)) return;
    float h1 = U_wrap(ttl, 0, 0, 364, 20, 26, 0, 2, false), h2 = U_wrap(txt, 0, 0, 364, 16, 23, 0, 0, false), h = 20 + h1 + 8 + h2 + 20, y = clampf(ui_tip_y - 6, 146, 736 - h);
    U_rect(1000, y, 408, h, UT.fg); u32 c = UT.bg | 0xFF; U_wrap(ttl, 1022, y + 20, 364, 20, 26, c, 2, true); U_wrap(txt, 1022, y + 28 + h1, 364, 16, 23, c, 0, true); }

static void ui_side(void) {
    U_rect(988, 135, 452, 609, UT.bar); float sh = clampf(g_show_share, 0, 1); int lit = (int)(clampf((sh - 0.45f) / 0.47f, 0, 1) * 10 + 0.5f); for (int i = 0; i < 10; i++) U_skew(1036 + i * 36, 158, 30, 10, i < lit ? UT.acc : UT.off);
    float dg = g_ndev ? wheel_deg() : 0; ui_rim(1214, 326, dg); char b[64], gs[8]; int g = shown_gear(); if (g < 0) strcpy(gs, "R"); else if (g == 0) strcpy(gs, "N"); else snprintf(gs, sizeof gs, "%d", g);
    float y = 548; U_text(gs, 1042, y, 72, UT.acct, 1, 2);
    snprintf(b, sizeof b, "%.0f", C.hud_speed == 2 ? g_speed * 2.23694f : g_speed * 3.6f); U_text(b, 1112, y - 8, 34, UT.fg, 0, 2); U_text(C.hud_speed == 2 ? "mph" : "km/h", 1112, y + 20, 14, UT.dim, 0, 0);
    snprintf(b, sizeof b, "%.0f°", dg); U_text(b, 1220, y - 8, 34, UT.fg, 0, 2); U_text(L("góc lái", "steering"), 1220, y + 20, 14, UT.dim, 0, 0);
    snprintf(b, sizeof b, "%.1f", fabsf(g_hand) * C.v3_maxnm); U_text(b, 1408, y - 8, 34, UT.fg, 2, 2); U_text("Nm", 1408, y + 20, 14, UT.dim, 2, 0);
    U_rect(1020, 600, 388, 6, UT.off); { float f = clampf(g_hand, -1, 1), w = fabsf(f) * 194; U_rect(f < 0 ? 1214 : 1214 - w, 600, w, 6, UT.acc); U_rect(1213, 596, 2, 14, UT.fg); } // which way the rim is pulled
    U_text(!g_ndev ? L("Chưa thấy vô lăng", "No wheel found") : g_wet > 0.2f ? L("Đường ướt", "Wet road") : g_rf.surf[SF_LOOSE] > 0.5f ? L("Đất, sỏi", "Dirt, gravel") : g_rf.surf[SF_SOFT] > 0.5f ? L("Cỏ, cát", "Grass, sand") : g_rf.surf[SF_ROUGH] > 0.5f ? L("Đường xấu", "Rough road") : L("Đường êm", "Smooth road"), 1214, 640, 15, UT.dim, 1, 0); }

// size and layout buttons; the right edge is given, the left edge comes back
static float ui_winbtns(float xr, float y, float h, bool lay) {
    float x = xr - h; if (ui_btn(x, y, h, h, "+", 0, false)) ui_zoom(0.06f); x -= h + 6; if (ui_btn(x, y, h, h, "-", 0, false)) ui_zoom(-0.06f);
    if (lay) { const char *t = uT ? L("Bảng ngang", "Wide") : L("Bảng dọc", "Tall"); float w = U_w(t, 16, 1) + 24; x -= w + 6; if (ui_btn(x, y, w, h, t, 0, false)) { ui_tall = !ui_tall; ui_top = 0; ui_msg[0] = 0; } } return x; }
static void ui_grip(void) { u32 c = ui_wdrag == 2 || ui_in(uCW - 30, uCH - 30, 30, 30) ? UT.acc : UT.dim; for (int i = 0; i < 3; i++) for (int k = 0; k <= i; k++) U_rect(uCW - 7 - k * 6, uCH - 7 - (i - k) * 6, 3, 3, c); }
static void ui_device(char *d, int n) { if (!g_ndev || !g_wheel_id) snprintf(d, n, "%s · %s", PORT_NAME[g_port], L("Chưa thấy vô lăng", "No wheel found")); else if (g_wbrand <= 2) snprintf(d, n, L("%s · Đang dùng: %s %s", "%s · Using: %s %s"), PORT_NAME[g_port], g_src == SRC_WHEEL ? WB[g_wbrand].name : SRC_NAME[g_src], g_src == SRC_WHEEL ? WB[g_wbrand].m[g_wmodel].name : ""); else snprintf(d, n, "%s · %.60s", PORT_NAME[g_port], g_wname); }
static void ui_chip(int i, float sx, float y) { if (ui_tone == i) { U_skew(sx - 4, y - 4, 36, 30, UT.fg); U_skew(sx - 2, y - 2, 32, 26, UT.bg | 0xFF); } if (i == 0) { U_skew(sx, y, 14, 22, OPQ(0x5a5a5a)); U_skew(sx + 14, y, 14, 22, OPQ(0xf4f4f4)); } else U_skew(sx, y, 28, 22, OPQ(TONEC[i])); if (ui_click(sx - 8, y - 11, 44, 44)) { ui_tone = i; ui_theme(); } }
static void ui_top_bar(bool full) {
    U_rect(0, 0, 1440, 810, UT.bg); U_text("MTVI", 32, 40, 44, UT.fg, 0, 3); float lx = 32 + U_w("MTVI", 44, 3) + 18; U_text("by Martin Phạm", lx, 29, 16, UT.fg, 0, 1);
    char d[200]; ui_device(d, sizeof d);
    U_rect(lx, 47, 8, 8, g_wheel_id ? UT.acc : UT.off); U_text(d, lx + 15, 51, 14, UT.dim, 0, 0);
    float x = 1408; const char *ln[2] = {"Tiếng Việt", "English"}; float w1 = U_w(ln[1], 15, 1) + 32, w0 = U_w(ln[0], 15, 1) + 32; x -= w1; for (int i = 1; i >= 0; i--) { float w = i ? w1 : w0; if (!i) x -= w0; bool on = C.lang == i; U_rect(x, 17, w, 44, on ? UT.fg : UT.card); U_text(ln[i], x + w / 2, 39, 15, on ? (UT.bg | 0xFF) : UT.fg, 1, 1); if (ui_click(x, 17, w, 44) && !on) { C.lang = i; ui_dirty = true; } }
    U_frame(x, 17, w0 + w1, 44, UT.line2); if (!full) { ui_winbtns(x - 18, 17, 44, false); return; }
    const char *lt = ui_light ? L("Nền tối", "Dark") : L("Nền sáng", "Light"); float w = U_w(lt, 15, 1) + 32; x -= w + 18; if (ui_btn(x, 17, w, 44, lt, 0, false)) { ui_light = !ui_light; ui_theme(); }
    x -= 18 + 4 * 44; for (int i = 0; i < 4; i++) ui_chip(i, x + i * 44 + 8, 28);
    U_text(TONE[ui_tone][C.lang], x - 6, 39, 15, UT.fg, 2, 1); ui_winbtns(x - 24 - U_w(TONE[ui_tone][C.lang], 15, 1), 17, 44, true); }

static void ui_done(void) { ui_close(true); if (ui_dirty) G->notify("MTVI", L("Đã lưu", "Saved"), ""); }
static void ui_footer(void) {
    U_rect(0, 744, 1440, 1, UT.line); char b[24], m[260]; if (ui_msg[0] && now_ms() - ui_msg_t < 9000) snprintf(m, sizeof m, "%s", ui_msg); else if (ui_dirty) snprintf(m, sizeof m, "%s", L("Đang áp dụng ngay. Đóng bảng là tự lưu.", "Applied at once. Closing the panel saves.")); else snprintf(m, sizeof m, L("%s mở và đóng, Q và E đổi trang. Kéo chữ MTVI để dời bảng, kéo góc dưới phải hoặc phím - + để đổi cỡ.", "%s opens and closes, Q and E change page. Drag the MTVI name to move the panel, the lower right corner or - + to resize it."), vk_name(g_ui_key, b, 24));
    U_text(m, 32, 778, 15, UT.dim, 0, 0);
    float x = 1400 - 104; if (ui_btn(x, 756, 100, 44, L("Lưu", "Save"), 1, false)) { ui_done(); return; } const char *u = L("Hoàn tác", "Undo"), *a = L("Nâng cao", "Advanced"); float w = U_w(u, 16, 1) + 44; x -= w + 14; if (ui_btn(x, 756, w, 44, u, 0, false)) ui_undo(); w = U_w(a, 16, 1) + 44; x -= w + 10; if (ui_btn(x, 756, w, 44, a, ui_adv ? 2 : 0, false)) { ui_adv = !ui_adv; ui_top = 0; } }

static void port_pick(int i) { g_port_ini = i + 1; ini_wi("port", g_port_ini); port_apply(); ui_dirty = true; ui_say(L("Đã chọn bản port. Phần tay cầm ảo đổi ở lần mở game sau.", "Port chosen. The virtual controller follows at the next start.")); }

// ---- the tall layout: one narrow column, 600 x 1060 ----
static void ui_row_t(int i, float y, bool sel) {
    const UiRow *r = &UR[i]; float X0 = 20, X1 = 580; bool hv = ui_in(10, y, 574, 70) && !ui_kbd; if (hv || (sel && ui_kbd)) { ui_hover = i; ui_hopt = -1; U_rect(10, y + 1, 574, 68, UT.card); } if (sel && ui_kbd) U_rect(10, y + 1, 4, 68, UT.acc);
    U_rect(X0, y + 69, X1 - X0, 1, UT.line); float v = r->type == RT_ACTION ? 0 : ur_get(i); const char *n = r->n[C.lang], *hp = r->h[C.lang];
    if (r->type == RT_SLIDER) { char b[32]; fmt_val(r, v, b, sizeof b); U_text(b, X1, y + 20, 18, UT.fg, 2, 2); float vw = U_w(b, 18, 2); vw += def_chip(i, X1 - vw - 12, y + 18, v); U_fit(n, X0, y + 20, 540 - vw, 17, UT.fg, 1);
        float x = X0 + 6, w = 548, k = clampf((v - r->mn) / (r->mx - r->mn), 0, 1), my = y + 49; U_rect(x, my - 3, w, 6, UT.off); U_rect(x, my - 3, w * k, 6, UT.acc); def_mark(i, x, w, my); U_skew(x + w * k - 6, my - 11, 12, 22, UT.fg);
        if (ui_click(x - 8, y + 34, w + 16, 34)) { ui_drag = i; ui_sel = i; }
        if (ui_drag == i && m_dn) { float nv = r->mn + clampf((mx_ - x) / w, 0, 1) * (r->mx - r->mn); nv = clampf(roundf((nv - r->mn) / r->st) * r->st + r->mn, r->mn, r->mx); if (fabsf(nv - v) > r->st * 0.4f) row_changed(i, nv); } }
    else if (r->type == RT_TOGGLE) { bool on = v > 0.5f; U_fit(n, X0, hp[0] ? y + 22 : y + 35, 480, 17, UT.fg, 1); if (hp[0]) U_fit(hp, X0, y + 47, 480, 14, UT.dim, 0); U_skew(514, y + 22, 60, 26, on ? UT.acc : UT.off); U_skew(on ? 544 : 519, y + 26, 25, 18, on ? UT.on : UT.dim); if (ui_click(10, y, 574, 70)) { ui_sel = i; row_changed(i, on ? 0 : 1); } }
    else if (r->type == RT_CHOICE) { const char *o[8]; int c = row_opts(i, o); U_fit(n, X0, y + 18, 556, 17, UT.fg, 1); if (!c) { U_fit(g_wname[0] ? g_wname : L("Chưa thấy vô lăng", "No wheel yet"), X0, y + 48, 556, 15, UT.dim, 1); return; }
        float ws[8], sum = 0, px = 14; for (int k = 0; k < c; k++) sum += ws[k] = U_w(o[k], 14, 1) + 14; float tot = X1 - X0 - 2 * (c - 1), q = tot / sum; if (q < 1) px = 14 * q; float x = X0, eq = tot / c; bool even = true; for (int k = 0; k < c; k++) if (ws[k] > eq) even = false;
        for (int k = 0; k < c; k++) { float w = even ? eq : ws[k] * q; bool on = k == (int)(v + 0.5f), h2 = ui_in(x, y + 32, w, 33) && !ui_kbd; U_rect(x, y + 33, w, 31, on ? UT.acc : h2 ? UT.line2 : UT.off); U_text(o[k], x + w / 2, y + 48.5f, px, on ? UT.on : UT.fg, 1, 1); if (h2) ui_hopt = k; if (ui_click(x, y + 32, w, 33)) { ui_sel = i; row_changed(i, (float)k); } x += w + 2; } }
    else { const char *t = r->btn[C.lang]; char b[24]; if (!strcmp(r->key, "key")) t = ui_key_wait == 1 ? "..." : vk_name(g_ui_key, b, 24); if (!strcmp(r->key, "tune") && g_tune_on) { snprintf(b, sizeof b, "%.0f / 45 s", g_tune_s); t = b; } if (!strcmp(r->key, "skin")) t = strncmp(g_skin_name, "neon-", 5) ? g_skin_name : "Neon"; char eb[24]; if (!strcmp(r->key, "engb") && g_cf[CF_ENGINE]) { snprintf(eb, sizeof eb, L("Nút %d", "Button %d"), g_cf[CF_ENGINE] % 128); t = eb; } if (!strcmp(r->key, "neon") || !strcmp(r->key, "neonc")) t = neon_name(r->key[4]); if (r->key[0] == 'd' && r->key[1] == 'r' && r->key[2] && !r->key[3]) { static const char K[] = "drnph"; int q = (int)(strchr(K, r->key[2]) - K); if (g_dr_cap == q + 1) t = L("Bấm nút...", "Press..."); else if (g_dr_btn[q]) { snprintf(b, sizeof b, L("Nút %d", "Button %d"), g_dr_btn[q]); t = b; } }
        float w = U_w(t, 16, 1) + 30; if (w < 90) w = 90; U_fit(n, X0, hp[0] ? y + 22 : y + 35, 545 - w, 17, UT.fg, 1); if (hp[0]) U_fit(hp, X0, y + 47, 545 - w, 14, UT.dim, 0); if (ui_btn(X1 - w, y + 13, w, 44, t, 0, sel && ui_kbd)) { ui_sel = i; ur_act(i); } } }

static void ui_live(float y) { // what the wheel and the car do right now, when no row is explained
    float sh = clampf(g_show_share, 0, 1); int lit = (int)(clampf((sh - 0.45f) / 0.47f, 0, 1) * 14 + 0.5f); for (int i = 0; i < 14; i++) U_skew(24 + i * 40, y + 14, 34, 8, i < lit ? UT.acc : UT.off);
    char b[64], gs[8]; int g = shown_gear(); if (g < 0) strcpy(gs, "R"); else if (g == 0) strcpy(gs, "N"); else snprintf(gs, sizeof gs, "%d", g); U_text(gs, 56, y + 76, 58, UT.acct, 1, 2); float m = y + 66, d = y + 94;
    snprintf(b, sizeof b, "%.0f", C.hud_speed == 2 ? g_speed * 2.23694f : g_speed * 3.6f); U_text(b, 130, m, 32, UT.fg, 0, 2); U_text(C.hud_speed == 2 ? "mph" : "km/h", 130, d, 14, UT.dim, 0, 0);
    snprintf(b, sizeof b, "%.0f°", g_ndev ? wheel_deg() : 0); U_text(b, 290, m, 32, UT.fg, 0, 2); U_text(L("góc lái", "steering"), 290, d, 14, UT.dim, 0, 0); snprintf(b, sizeof b, "%.1f", fabsf(g_hand) * C.v3_maxnm); U_text(b, 580, m, 32, UT.fg, 2, 2); U_text("Nm", 580, d, 14, UT.dim, 2, 0);
    U_rect(20, y + 122, 560, 6, UT.off); float f = clampf(g_hand, -1, 1), w = fabsf(f) * 280; U_rect(f < 0 ? 300 : 300 - w, y + 122, w, 6, UT.acc); U_rect(299, y + 118, 2, 14, UT.fg); }

static void ui_tall_main(void) {
    U_rect(0, 0, 600, 1060, UT.bg); U_text("MTVI", 20, 30, 38, UT.fg, 0, 3); float lx = 32 + U_w("MTVI", 38, 3), xb = ui_winbtns(580, 9, 40, true); U_fit("by Martin Phạm", lx, 20, xb - lx - 8, 15, UT.fg, 1); char d[200]; if (g_ndev && g_wheel_id && g_wbrand <= 2) snprintf(d, sizeof d, "%s · %s %s", PORT_NAME[g_port], WB[g_wbrand].name, WB[g_wbrand].m[g_wmodel].name); else ui_device(d, sizeof d); U_rect(lx, 37, 7, 7, g_wheel_id ? UT.acc : UT.off); U_fit(d, lx + 13, 40, xb - lx - 21, 13, UT.dim, 0);
    for (int i = 0; i < 4; i++) ui_chip(i, 26 + i * 44, 67); const char *lt = ui_light ? L("Nền tối", "Dark") : L("Nền sáng", "Light"); if (ui_btn(210, 58, 116, 40, lt, 0, false)) { ui_light = !ui_light; ui_theme(); }
    for (int i = 0; i < 2; i++) if (ui_btn(356 + i * 113, 58, 111, 40, i ? "English" : "Tiếng Việt", C.lang == i ? 2 : 0, false) && C.lang != i) { C.lang = i; ui_dirty = true; }
    U_rect(0, 106, 600, 108, UT.bar); for (int i = 0; i <= UP_N; i++) { float x = 20 + (i & 3) * 140, y = 109 + (i >> 2) * 34; bool a = i == UP_N, on = a ? ui_adv : i == ui_page, h2 = ui_in(x, y, 140, 34) && !ui_kbd; if (on && !a) U_skew(x + 2, y + 1, 134, 32, UT.acc); else if (a) { U_rect(x + 2, y + 2, 136, 30, on ? UT.fg : UT.bg); U_frame(x + 2, y + 2, 136, 30, UT.line2); } else if (h2) U_skew(x + 2, y + 1, 134, 32, UT.card);
        U_text(a ? L("Nâng cao", "Advanced") : UP[i][C.lang], x + 69, y + 17, 15, a ? (on ? (UT.bg | 0xFF) : UT.dim) : on ? UT.on : UT.fg, 1, 1); if (ui_click(x, y, 140, 34)) { if (a) { ui_adv = !ui_adv; ui_top = 0; } else if (!on) { ui_page = i; ui_sel = -1; ui_top = 0; } } }
    if (k_pg_l || k_pg_r) { ui_page = (ui_page + (k_pg_r ? 1 : UP_N - 1)) % UP_N; ui_sel = -1; ui_top = 0; }
    float y0 = 218; if (ui_page == 0) { for (int i = 0; i < 4; i++) if (ui_btn(20 + (i & 1) * 282, 222 + (i >> 1) * 46, 278, 42, PORT_NAME[i], g_port == i ? 2 : 0, false) && g_port != i) port_pick(i); y0 = 316; }
    if (ui_page == 1) { for (int i = 0; i < 3; i++) if (ui_btn(20 + i * 188, 222, 184, 42, WB[i].name, g_wbrand == i ? 2 : 0, false) && g_wbrand != i) { wheel_model_set(i, 0); ui_dirty = true; } y0 = 270; }
    int vis[UR_N], n = 0; for (int i = 0; i < UR_N; i++) if (row_vis(i)) vis[n++] = i; int cap = (int)((852 - y0) / 70), at = -1; for (int i = 0; i < n; i++) if (vis[i] == ui_sel) at = i;
    if (at < 0 && ui_kbd && n) { at = 0; ui_sel = vis[0]; }
    if (k_dn && at < n - 1) ui_sel = vis[++at]; if (k_up && at > 0) ui_sel = vis[--at]; if (ui_kbd && at >= 0) { if (at < ui_top) ui_top = at; if (at >= ui_top + cap) ui_top = at - cap + 1; if (k_lt || k_rt || k_ok) row_key(vis[at], k_rt ? 1 : k_lt ? -1 : 0, k_ok); }
    if (m_wh && ui_drag < 0) ui_top -= m_wh * 2; if (ui_top > n - cap) ui_top = n - cap; if (ui_top < 0) ui_top = 0;
    ui_hover = -1; for (int k = 0; k < cap && ui_top + k < n; k++) ui_row_t(vis[ui_top + k], y0 + k * 70, vis[ui_top + k] == ui_sel);
    if (n > cap) { float h = cap * 70.0f, th = h * cap / n; U_rect(589, y0, 5, h, UT.off); U_rect(589, y0 + (h - th) * ui_top / (n - cap), 5, th, UT.acc); if (m_dn && ui_drag < 0 && !ui_wdrag && ui_in(585, y0, 15, h)) ui_top = (int)roundf(clampf((my_ - y0 - th / 2) / (h - th), 0, 1) * (n - cap)); }
    char ttl[160], txt[640]; if (ui_tiptext(ttl, txt)) { U_rect(0, 854, 600, 146, UT.fg); u32 c = UT.bg | 0xFF; float h1 = U_wrap(ttl, 20, 864, 560, 17, 22, c, 2, true), px = 15; while (px > 11.5f && U_wrap(txt, 0, 0, 560, px, px * 1.35f, 0, 0, false) > 126 - h1) px -= 0.5f; U_wrap(txt, 20, 868 + h1, 560, px, px * 1.35f, c, 0, true); } else { U_rect(0, 854, 600, 146, UT.bar); ui_live(854); }
    U_rect(0, 1000, 600, 1, UT.line); char b[24], m[260]; if (ui_msg[0] && now_ms() - ui_msg_t < 9000) snprintf(m, sizeof m, "%s", ui_msg); else snprintf(m, sizeof m, L("%s đóng bảng, Q và E đổi trang. Kéo chữ MTVI để dời, kéo góc dưới phải hoặc phím - + để đổi cỡ.", "%s closes, Q and E change page. Drag the MTVI name to move, the lower right corner or - + to resize."), vk_name(g_ui_key, b, 24));
    { float px = 13; while (px > 10 && U_wrap(m, 0, 0, 310, px, px * 1.35f, 0, 0, false) > 54) px -= 0.5f; float h = U_wrap(m, 0, 0, 310, px, px * 1.35f, 0, 0, false); U_wrap(m, 20, 1030 - h / 2, 310, px, px * 1.35f, UT.dim, 0, true); }
    if (ui_btn(474, 1009, 88, 42, L("Lưu", "Save"), 1, false)) { ui_done(); return; } if (ui_btn(346, 1009, 114, 42, L("Hoàn tác", "Undo"), 0, false)) ui_undo(); if (k_esc) ui_done(); }

static void ui_main(void) {
    ui_top_bar(true); U_rect(0, 79, 1440, 56, UT.bar); float tw = 1388.0f / UP_N;
    for (int i = 0; i < UP_N; i++) { float x = 26 + i * tw; bool on = i == ui_page, hv = ui_in(x, 79, tw, 56) && !ui_kbd; if (on) U_skew(x, 79, tw - 4, 56, UT.acc); else if (hv) U_skew(x, 79, tw - 4, 56, UT.card); U_text(UP[i][C.lang], x + tw / 2 - 2, 107, 16, on ? UT.on : UT.fg, 1, 1); if (ui_click(x, 79, tw, 56) && !on) { ui_page = i; ui_sel = -1; ui_top = 0; } }
    U_text("Q", 13, 107, 15, UT.dim, 1, 2); U_text("E", 1427, 107, 15, UT.dim, 1, 2);
    if (k_pg_l || k_pg_r) { ui_page = (ui_page + (k_pg_r ? 1 : UP_N - 1)) % UP_N; ui_sel = -1; ui_top = 0; }
    float y0 = 150; if (ui_page == 0) { for (int i = 0; i < 4; i++) { char t[48]; snprintf(t, sizeof t, L("Góc nhìn %s", "Camera %s"), i == 2 ? "F6" : "F7"); if (ui_cardb(32 + i * 234, 158, 222, 104, PORT_NAME[i], t, g_port == i, 22) && g_port != i) port_pick(i); } y0 = 272; }
    if (ui_page == 1) { for (int i = 0; i < 3; i++) { char t[96] = ""; for (int k = 0; k < WB[i].n; k++) { strcat(t, k ? ", " : ""); strcat(t, WB[i].m[k].name); } if (ui_cardb(32 + i * 312, 158, 300, 104, WB[i].name, t, g_wbrand == i, 24) && g_wbrand != i) { wheel_model_set(i, 0); ui_dirty = true; } } y0 = 272; }
    int vis[UR_N], n = 0; for (int i = 0; i < UR_N; i++) if (row_vis(i)) vis[n++] = i; int cap = (int)((742 - y0) / 60), at = -1; for (int i = 0; i < n; i++) if (vis[i] == ui_sel) at = i;
    if (at < 0 && ui_kbd && n) { at = 0; ui_sel = vis[0]; }
    if (k_dn && at < n - 1) ui_sel = vis[++at]; if (k_up && at > 0) ui_sel = vis[--at]; if (ui_kbd && at >= 0) { if (at < ui_top) ui_top = at; if (at >= ui_top + cap) ui_top = at - cap + 1; if (k_lt || k_rt || k_ok) row_key(vis[at], k_rt ? 1 : k_lt ? -1 : 0, k_ok); }
    if (m_wh && ui_drag < 0) ui_top -= m_wh * 2; if (ui_top > n - cap) ui_top = n - cap; if (ui_top < 0) ui_top = 0;
    ui_side(); ui_hover = -1; for (int k = 0; k < cap && ui_top + k < n; k++) ui_row(vis[ui_top + k], y0 + k * 60, vis[ui_top + k] == ui_sel);
    if (n > cap) { float h = cap * 60.0f, th = h * cap / n; U_rect(972, y0, 5, h, UT.off); U_rect(972, y0 + (h - th) * ui_top / (n - cap), 5, th, UT.acc); if (m_dn && ui_drag < 0 && !ui_wdrag && ui_in(964, y0, 22, h)) ui_top = (int)roundf(clampf((my_ - y0 - th / 2) / (h - th), 0, 1) * (n - cap)); }
    ui_tip(); ui_footer(); if (k_esc) ui_done(); }

static void ui_binds(void) {
    ui_top_bar(false); U_rect(0, 79, 1440, 1, UT.line); U_text(ui_bset == 2 ? L("Nút vô lăng: chức năng xe", "Rim buttons: car functions") : ui_bset ? L("Nút vô lăng: chức năng game", "Rim buttons: game functions") : L("Nút vô lăng: hộp số", "Rim buttons: gearbox"), 32, 112, 28, UT.fg, 0, 2);
    static const int BA[] = {B_UP, B_DOWN, B_MODE, B_CLUTCH, B_CRUISE, B_REV, B_TOGGLE, B_HR, B_H1, B_H2, B_H3, B_H4, B_H5, B_H6, B_H7}; int n = ui_bset == 2 ? CF_N : ui_bset ? GA_COUNT : (int)(sizeof BA / sizeof *BA) - (C.hshifter ? 0 : 8), cap = 10;
    if (k_dn && ui_sel < n - 1) ui_sel++; if (k_up && ui_sel > 0) ui_sel--; if (ui_sel < 0) ui_sel = 0; if (ui_kbd) { if (ui_sel < ui_top) ui_top = ui_sel; if (ui_sel >= ui_top + cap) ui_top = ui_sel - cap + 1; } ui_top -= m_wh * 2; if (ui_top > n - cap) ui_top = n - cap; if (ui_top < 0) ui_top = 0;
    for (int k = 0; k < cap && ui_top + k < n; k++) { int i = ui_top + k, a = ui_bset ? i : BA[i]; float y = 138 + k * 60; bool sel = i == ui_sel && ui_kbd, wait = ui_bset == 2 ? g_dr_cap == a + 10 : g_capture >= 0 && g_capture == a && (g_capture_cls == CL_GAME) == (ui_bset == 1); if (sel || (ui_in(20, y, 1400, 60) && !ui_kbd)) U_rect(20, y + 1, 1400, 58, UT.card); if (sel) U_rect(20, y + 1, 4, 58, UT.acc); U_rect(32, y + 59, 1376, 1, UT.line);
        U_text(ui_bset == 2 ? (C.lang ? CF_EN[a] : CF_VI[a]) : ui_bset ? (C.lang ? GA_EN[a] : GA_VI[a]) : BIND_KEYS[a], 32, y + 30, 17, UT.fg, 0, 1); char b[96]; Bind bd = {0, 0}; if (ui_bset == 2) { if (g_cf[a]) { bd.type = 2; bd.code = g_cf[a] - 1; } } else if (ui_bset) { if (C.gbind[a]) { bd.type = 2; bd.code = C.gbind[a] - 1; } } else bd = C.bind[CL_WHEEL][a];
        U_text(wait ? L("Bấm nút trên vô lăng...", "Press a rim button...") : bd.type ? bind_name(bd, b, sizeof b) : L("Chưa gán", "Not set"), 1130, y + 30, 17, wait ? UT.acct : bd.type ? UT.fg : UT.dim, 2, bd.type ? 2 : 0);
        bool as = ui_btn(1158, y + 8, 120, 44, L("Gán", "Assign"), 0, sel) || (sel && k_ok); bool cl = ui_btn(1288, y + 8, 120, 44, L("Xoá", "Clear"), 0, false) || (sel && k_lt);
        if (as && g_capture < 0) { if (ui_bset == 2) dr_ask(a + 10); else if (ui_bset) a_bindga(a); else a_bind2(CL_WHEEL * 16 + a); ui_dirty = true; } if (cl) { if (ui_bset == 2) { g_cf[a] = 0; ini_wi(CF_KEY[a], 0); } else if (ui_bset) a_clearga(a); else a_clear2(CL_WHEEL * 16 + a); } }
    if (ui_btn(1408 - 160, 756, 156, 44, L("Quay lại", "Back"), 1, false) || (k_esc && g_capture < 0)) { ui_modal = 0; ui_sel = -1; ui_top = 0; } U_text(L("Mũi tên chọn, Enter gán, mũi tên trái xoá.", "Arrows choose, Enter assigns, left arrow clears."), 32, 778, 15, UT.dim, 0, 0); }

static void ui_textbox(void) { ui_top_bar(false); U_rect(0, 79, 1440, 1, UT.line); U_text(ui_ttl, 32, 150, 34, UT.fg, 0, 2); for (int i = 0; i < ui_ntxt; i++) { U_text(ui_txt[i], 32, 220 + i * 48, 19, UT.fg, 0, 0); U_rect(32, 243 + i * 48, 1376, 1, UT.line); }
    if (ui_btn(1408 - 160, 756, 156, 44, L("Quay lại", "Back"), 1, false) || k_esc || k_ok) ui_modal = 0; }

static void ui_test(void) { // every rim button as a numbered box, tinted when it already has a job
    ui_top_bar(false); U_rect(0, 79, 1440, 1, UT.line); U_text(L("Bảng thử nút", "Button test"), 32, 112, 28, UT.fg, 0, 2); int d = 0; while (d < g_ndev && !g_dev[d].wheel) d++; if (d >= g_ndev) { U_text(L("Chưa thấy vô lăng", "No wheel found"), 32, 180, 20, UT.dim, 0, 1); }
    else { for (int i = 0; i < 64; i++) { float x = 32 + (i % 16) * 86, y = 150 + (i / 16) * 82; bool on = g_dev[d].st.rgbButtons[i] & 0x80, used = false; char b[96] = ""; const char *job = "";
            for (int a = 0; a < GA_COUNT; a++) if (C.gbind[a] == d * 128 + i + 1) { used = true; job = C.lang ? GA_EN[a] : GA_VI[a]; } for (int a = 0; a < CF_N; a++) if (g_cf[a] == d * 128 + i + 1) { used = true; job = C.lang ? CF_EN[a] : CF_VI[a]; } for (int a = 0; a < B_COUNT; a++) if (C.bind[CL_WHEEL][a].type == 2 && C.bind[CL_WHEEL][a].code == d * 128 + i) { used = true; job = BIND_KEYS[a]; }
            U_rect(x, y, 80, 74, on ? UT.acc : UT.card); if (used) U_rect(x, y + 70, 80, 4, UT.acct); snprintf(b, sizeof b, "%d", i + 1); U_text(b, x + 40, y + 26, 22, on ? UT.on : UT.fg, 1, 2); U_fit(job, x + 5, y + 54, 70, 11, on ? UT.on : UT.dim, 0); }
        DWORD h = g_dev[d].st.rgdwPOV[0]; char b[64]; snprintf(b, sizeof b, "D-pad: %s", LOWORD(h) == 0xFFFF ? "-" : h < 4500 || h >= 31500 ? L("lên", "up") : h < 13500 ? L("phải", "right") : h < 22500 ? L("xuống", "down") : L("trái", "left")); U_text(b, 32, 506, 18, UT.fg, 0, 1);
        const char *nm[4] = {L("Lái", "Steering"), L("Ga", "Gas"), L("Phanh", "Brake"), L("Côn", "Clutch")}; float v[4] = {clampf(wheel_deg() / (C.wheel_range * 0.5f), -1, 1) * 0.5f + 0.5f, clampf(g_dthr, 0, 1), clampf(g_dbrk, 0, 1), clampf(g_in.clutch, 0, 1)}; for (int i = 0; i < 4; i++) { float y = 550 + i * 44; U_text(nm[i], 32, y, 17, UT.fg, 0, 1); U_rect(180, y - 6, 700, 12, UT.off); U_rect(180, y - 6, 700 * v[i], 12, UT.acc); } }
    U_text(L("Bấm nút trên vô lăng, ô của nút đó sáng lên.", "Press a rim button and its box lights up."), 32, 778, 15, UT.dim, 0, 0); if (ui_btn(1408 - 160, 756, 156, 44, L("Quay lại", "Back"), 1, false) || k_esc) ui_modal = 0; }

static void ui_hwedit(void) { // the panel steps aside; each block can be dragged, the wheel sizes it
    uX = uY = 0; uS = uH / 1080; float mx = mpx / uW, my = mpy / uH, W = uW / uS; if (!m_dn) hw_sel = -1; int over = -1;
    for (int i = 0; i < HW_N; i++) { if (i ? !g_hw[i] : !g_dash) continue; float asp = i ? HW_ASP[i] : dash_asp(), h = hw_s[i], w = h * asp * uH / uW, x = hw_x[i] - w / 2, y = hw_y[i] - h / 2; if (mx >= x && mx < x + w && my >= y && my < y + h) over = i; float px = x * W, py = y * 1080, pw = w * W, ph = h * 1080; bool on = hw_sel == i || (hw_sel < 0 && over == i); U_frame(px, py, pw, ph, on ? UT.acc : UT.dim); U_rect(px, py - 22, U_w(HW_NAME[i][C.lang], 14, 1) + 16, 22, on ? UT.acc : UT.card); U_text(HW_NAME[i][C.lang], px + 8, py - 11, 14, on ? UT.on : UT.fg, 0, 1); }
    if (m_hit && over >= 0) { hw_sel = over; hw_gx = mx - hw_x[over]; hw_gy = my - hw_y[over]; } if (hw_sel >= 0) { hw_x[hw_sel] = clampf(mx - hw_gx, 0.02f, 0.98f); hw_y[hw_sel] = clampf(my - hw_gy, 0.03f, 0.97f); } int z = hw_sel >= 0 ? hw_sel : over; if (z >= 0 && m_wh) hw_s[z] = clampf(hw_s[z] * (1 + 0.06f * m_wh), 0.05f, 0.7f);
    float bw = 760, x = W / 2 - bw / 2; U_rect(x, 480, bw, 60, UT.bg | 0xFF); mx_ = mpx / uS; my_ = mpy / uS; U_text(L("Kéo để dời, lăn chuột để đổi cỡ. Esc hoặc Xong để quay lại.", "Drag to move, scroll to resize. Esc or Done to go back."), x + 20, 510, 17, UT.fg, 0, 1); if (ui_btn(x + bw - 124, 488, 104, 44, L("Xong", "Done"), 1, false) || k_esc) { g_hwedit = 0; k_esc = false; dash_save(); m_hit = false; } }

static void ui_wiz(void) {
    ui_top_bar(false); U_rect(0, 79, 1440, 56, UT.bar); static const char *ST[4][2] = {{"1. Bản port", "1. Port"}, {"2. Vô lăng", "2. Wheel"}, {"3. Cân lái và bàn đạp", "3. Calibrate"}, {"4. Xong", "4. Done"}};
    for (int i = 0; i < 4; i++) { float x = 26 + i * 347; if (i == ui_step) U_skew(x, 79, 343, 56, UT.acc); U_text(ST[i][C.lang], x + 171, 107, 17, i == ui_step ? UT.on : UT.fg, 1, 1); if (ui_click(x, 79, 347, 56)) ui_step = i; }
    static const char *Q[4][2] = {{"Bạn đang chơi bản nào?", "Which port do you play?"}, {"Vô lăng hãng nào?", "Which wheel?"}, {"Quay lái và đạp theo hướng dẫn", "Turn and press as shown"}, {"Lên xe chạy thử", "Get in and drive"}};
    static const char *LD[4][2] = {{"MTVI đã tự chọn theo file game. Mỗi bản có phím và cách nhận tay cầm khác nhau, nên kiểm tra lại giúp MTVI.", "MTVI picked one from the game files. Keys and controller handling differ, so please check it."}, {"Cắm USB và bật nguồn vô lăng trước. MTVI tự nhận đời máy, chọn lại nếu sai.", "Plug in the USB and switch the wheel on first. MTVI finds the model; change it if wrong."}, {"Bấm Bắt đầu, MTVI chỉ từng bước: lái, ga, phanh, côn, rồi hai lẫy. Vô lăng khác hãng cũng cài được.", "Press Start and follow each step: steering, gas, brake, clutch, then both paddles. Any brand works."}, {"Chạy thẳng một chút rồi ôm một cua để vô lăng trong xe học theo tay bạn. Nặng hay nhẹ quá thì mở mục Lực, bấm Tự cân lực.", "Drive straight, then take a corner so the cabin wheel learns your hands. Too heavy or light? Open Force and press Auto-tune."}};
    U_text(Q[ui_step][C.lang], 32, 196, 38, UT.fg, 0, 2); U_wrap(LD[ui_step][C.lang], 32, 228, 900, 18, 27, UT.dim, 0, true);
    if (ui_step == 0) for (int i = 0; i < 4; i++) { char t[64]; snprintf(t, sizeof t, L("Phím góc nhìn %s", "Camera key %s"), i == 2 ? "F6" : "F7"); if (ui_cardb(32 + (i & 1) * 464, 312 + (i >> 1) * 124, 452, 112, PORT_NAME[i], t, g_port == i, 24)) { g_port_ini = i + 1; ini_wi("port", g_port_ini); port_apply(); } }
    else if (ui_step == 1) { for (int i = 0; i < 3; i++) if (ui_cardb(32 + i * 312, 312, 300, 104, WB[i].name, "", g_wbrand == i, 26) && g_wbrand != i) wheel_model_set(i, 0); if (g_wbrand <= 2) for (int k = 0; k < WB[g_wbrand].n; k++) { char t[40]; snprintf(t, sizeof t, "%.1f Nm", WB[g_wbrand].m[k].nm); if (ui_cardb(32 + (k % 3) * 312, 432 + (k / 3) * 96, 300, 84, WB[g_wbrand].m[k].name, t, g_wmodel == k, 20)) wheel_model_set(g_wbrand, k); } else U_text(g_wname[0] ? g_wname : L("Chưa thấy vô lăng", "No wheel found"), 32, 460, 20, UT.dim, 0, 1); }
    else if (ui_step == 2) { U_text(C.wheel_cal ? L("Vô lăng đã cân rồi. Làm lại nếu muốn.", "The wheel is already set up. Run it again if you like.") : L("Chưa cân.", "Not set up yet."), 32, 340, 19, C.wheel_cal ? UT.acct : UT.fg, 0, 1); if (ui_btn(36, 376, 200, 52, L("Bắt đầu", "Start"), 1, true) || k_ok) { a_wizard(0); k_ok = false; } }
    ui_side(); if (ui_btn(1408 - 164, 756, 160, 44, ui_step == 3 ? L("Lái thôi", "Drive") : L("Tiếp", "Next"), 1, false) || (k_ok && ui_step != 2) || k_rt) { if (ui_step == 3) { ini_wi("setup_done", 1); ui_dirty = true; ui_done(); return; } ui_step++; } if (ui_btn(1408 - 330, 756, 150, 44, L("Quay lại", "Back"), 0, false) || k_lt || k_esc) { if (ui_step) ui_step--; else { ini_wi("setup_done", 1); ui_modal = 0; } } }

#define KD_(k) key_dn(k)
static void ui_frame(void) { // script fiber, every frame, after everything else MTVI draws
    if (g_wheel_id && !g_wname[0]) snprintf(g_wname, sizeof g_wname, "%s", g_wname_raw); wheel_detect(); tune_tick();
    { static u64 ct; if (g_cfg_dirty && now_ms() - ct > 1500) { ct = now_ms(); g_cfg_dirty = 0; cfg_save(); } }
    if (!vh_drawText || !vh_drawRect) return; bool f = game_focused(); static bool kp; bool kd = f && key_dn(g_ui_key), hit = kd && !kp; kp = kd;
    if (ui_key_wait) { // the next key becomes the open key (1) or the camera key (2)
        static bool arm; bool any = false; int got = 0; for (int k = 8; k < 255; k++) { if (k == VK_SHIFT || k == VK_CONTROL || k == VK_MENU || (k >= VK_LSHIFT && k <= VK_RMENU) || (k >= 0xC3 && k <= 0xDA)) continue; if (f && key_dn(k)) { any = true; got = k; } } if (!any) arm = true;
        if (arm && any) { arm = false; const char *t = got == VK_ESCAPE ? NULL : key_taken(got); char b[24], m[160]; if (got == VK_ESCAPE) ui_key_wait = 0; else if (ui_key_wait == 1 && t) { snprintf(m, sizeof m, L("%s đang dùng cho %s. Bấm phím khác.", "%s is taken by %s. Press another key."), vk_name(got, b, 24), t); ui_say(m); }
            else { if (ui_key_wait == 1) { g_ui_key = got; ini_wi("ui_key", got); kp = true; } else { GA_VK[GA_CAMERA] = (unsigned char)got; ini_wi("camera_key", got); } ui_key_wait = 0; snprintf(m, sizeof m, L("Đã đổi thành %s.", "Changed to %s."), vk_name(got, b, 24)); ui_say(m); } }
        else if (!ui_msg[0] || now_ms() - ui_msg_t > 3000) ui_say(L("Bấm phím bạn muốn dùng. Esc để thôi.", "Press the key you want. Esc cancels.")); hit = false; }
    RECT rc; if (g_hwnd && GetClientRect(g_hwnd, &rc) && rc.right > 200 && rc.bottom > 200) { uW = (float)rc.right; uH = (float)rc.bottom; }
    { static int lm = -1; if (C.mode != lm) { lm = C.mode; if (g_pergear) car_remember(); } }
    if (!g_ui_open && ui_closed_t && vh_block) { bool held = KD_(VK_ESCAPE) || KD_(VK_RETURN) || KD_(VK_BACK) || KD_(VK_LBUTTON); if (now_ms() - ui_closed_t < 200 || held) vh_block(mh_use ? 1 | 2 | 4 : 2 | 4); else ui_closed_t = 0; } // the key or click that closed the panel must not reach the game
    if (!g_ui_open) { static int first = -1; if (first < 0) first = ini_ri("setup_done", 0) == 0 && !C.wheel_cal; if (first > 0 && g_wheel_id && g_in_veh) { first = 0; ui_open(); ui_modal = UM_WIZ; ui_step = 0; } else if (hit) ui_open(); else return; hit = false; }
    if (hit) { ui_done(); return; }
    if (ui_calseq == 1 && !g_wz) { ui_calseq = 0; a_cal(WZ_BRK); }
    if (vh_ownPush && ui_own) { if (!vh_ownTop(ui_own)) { m_hit = m_dn = false; } } else if (vh_block) vh_block(1 | 2 | 8);
    uT = ui_tall && !ui_modal; ui_place(); if (g_wz) { m_dn = true; return; } // the step-by-step setup draws its own box
    static u64 capt; if (g_capture >= 0 || g_dr_cap) capt = now_ms(); // the rim button being assigned must not move the panel too
    ui_input(); if (ui_key_wait || now_ms() - capt < 400) k_up = k_dn = k_lt = k_rt = k_ok = k_esc = k_pg_l = k_pg_r = false; if (vh_ownPush && ui_own && !vh_ownTop(ui_own)) { k_up = k_dn = k_lt = k_rt = k_ok = k_esc = k_pg_l = k_pg_r = m_hit = false; }
    if (g_hwedit) { ui_hwedit(); uT = ui_tall && !ui_modal; ui_place(); mx_ = (mpx - uX) / uS; my_ = (mpy - uY) / uS; goto pointer; }
    if (!m_dn) { ui_drag = -1; if (ui_wdrag) { ui_wdrag = 0; ui_layout_save(); } }
    if (m_hit) { float bw = uT ? 40 + U_w("MTVI", 38, 3) + 120 : 420; if (ui_in(uCW - 30, uCH - 30, 30, 30)) { ui_wdrag = 2; ui_gx = uX; ui_gy = uY + uCH * uS - mpy; m_hit = false; } else if (ui_in(0, 0, uT ? fminf(bw, 290) : bw, uT ? 56 : 78)) { ui_wdrag = 1; ui_gx = mpx - uX; ui_gy = mpy - uY; m_hit = false; } }
    if (ui_wdrag == 1) { float fw = uW - uCW * uS, fh = uH - uCH * uS; if (fw > 1) ui_fx[uT] = clampf((mpx - ui_gx) / fw, 0, 1); if (fh > 1) ui_fy[uT] = clampf((mpy - ui_gy) / fh, 0, 1); }
    if (ui_wdrag == 2) { float x = uX, y = uY; ui_sz[uT] = clampf((mpy + ui_gy - y) / (uCH * ui_base()), 0.45f, 1); ui_place(); float fw = uW - uCW * uS, fh = uH - uCH * uS; if (fw > 1) ui_fx[uT] = clampf(x / fw, 0, 1); if (fh > 1) ui_fy[uT] = clampf(y / fh, 0, 1); }
    ui_place(); mx_ = (mpx - uX) / uS; my_ = (mpy - uY) / uS;
    if (ui_modal == UM_WIZ) ui_wiz(); else if (ui_modal == UM_BINDS) ui_binds(); else if (ui_modal == UM_TEXT) ui_textbox(); else if (ui_modal == UM_TEST) ui_test(); else if (uT) ui_tall_main(); else ui_main();
    if (g_ui_open) ui_grip();
pointer:;
    if (m_soft && g_ui_open) { static const float A[14] = {0, 0, 0, 24, 6, 18, 10, 27, 14, 25, 10, 17, 17, 17}; float p[14], z = uH / 1080 / uS; for (int i = 0; i < 14; i++) p[i] = (i & 1 ? my_ : mx_) + A[i] * z;  float o[14]; for (int i = 0; i < 14; i++) o[i] = p[i] + 1.5f; U_poly(o, 7, 0x000000C0); U_poly(p, 7, 0xFFFFFFFF); } }
