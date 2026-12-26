// ---- MTVI 0.9.79: ports, wheels, presets, per-car memory, setup codes, auto-tune. Wheel types and the auto-tune idea
// follow Wheel Bridge's FfbTune.h (maruyamajin, GPL-3.0-or-later, used with his OK).
static const char *PORT_NAME[4] = {"VODKA", "Larp More Better", "LarpSandwich", "LarpCity"};
static int port_detect(void) { // which PC port runs this: from the files next to the running exe
    char ep[MAX_PATH] = {0}, low[MAX_PATH], f[MAX_PATH + 40]; GetModuleFileNameA(NULL, ep, MAX_PATH); strcpy(low, ep); _strlwr(low);
    if (strstr(low, "vodka")) return 0;
    char *e = strrchr(ep, '\\'); if (e) { *e = 0; e = strrchr(ep, '\\'); if (e) *e = 0; }
    snprintf(f, sizeof f, "%s\\LarpSandwich.exe", ep); if (GetFileAttributesA(f) != INVALID_FILE_ATTRIBUTES) return 2;
    snprintf(f, sizeof f, "%s\\lmb.toml", ep); if (GetFileAttributesA(f) != INVALID_FILE_ATTRIBUTES) return 1;
    return 3; }
static void port_apply(void) { // the camera key follows the port; a key the player chose himself stays
    if (g_teq) PORT_NAME[3] = "Tequila";
    g_port = g_port_ini > 0 && g_port_ini <= 4 ? g_port_ini - 1 : port_detect();
    if (ini_ri("camera_key", 0) <= 0) GA_VK[GA_CAMERA] = g_port == 2 ? VK_F6 : VK_F7; }

typedef struct { const char *name; float nm; int deg, drive; const char *match; u16 pid[4]; } WheelModel;
typedef struct { const char *name; u16 vid; int n; WheelModel m[6]; } WheelBrand;
// peak torque, widest rotation, drive (0 gear, 1 belt or hybrid, 2 direct)
static const WheelBrand WB[3] = {
    {"MOZA", 0x346E, 6, {{"R3", 3.9f, 2160, 2, "r3", {0x05, 0x15}}, {"R5", 5.5f, 2700, 2, "r5", {0x04, 0x14}}, {"R9", 9, 2700, 2, "r9", {0x02, 0x12}}, {"R12", 12, 2700, 2, "r12", {0x06, 0x16}}, {"R16", 16, 2700, 2, "r16", {0xFFFF}}, {"R21", 21, 2700, 2, "r21", {0xFFFF}}}},
    {"Logitech", 0x046D, 4, {{"G29 / G920", 2.3f, 900, 0, "g29", {0xC24F, 0xC262, 0xC29B}}, {"G923", 2.3f, 900, 0, "g923", {0xC266, 0xC26E, 0xC267}}, {"RS50", 8, 2700, 2, "rs50", {0xFFFF}}, {"G Pro", 11, 2700, 2, "pro", {0xC268, 0xC272}}}},
    {"Thrustmaster", 0x044F, 6, {{"T128", 2, 900, 1, "t128", {0xFFFF}}, {"T150", 2, 1080, 1, "t150", {0xFFFF}}, {"T248", 3.5f, 1080, 1, "t248", {0xFFFF}}, {"T300", 3.9f, 1080, 1, "t300", {0xFFFF}}, {"T598", 5, 1080, 2, "t598", {0xFFFF}}, {"T818", 10, 1080, 2, "t818", {0xFFFF}}}}};
static char g_wname[128]; static int g_wbrand = 3, g_wmodel, g_wdrive = 2;
static void wheel_model_set(int b, int m) {
    if (b < 0 || b > 2 || m < 0 || m >= WB[b].n) return;
    g_wbrand = b; g_wmodel = m; const WheelModel *w = &WB[b].m[m]; C.v3_maxnm = w->nm; g_wdrive = w->drive; C.ffb_min = w->drive == 0 ? 0.08f : w->drive == 1 ? 0.04f : 0;
    ini_wi("wheel_brand", b); ini_wi("wheel_model", m); ini_wi("wheel_drive", g_wdrive); }
static void wheel_detect(void) { // on the script thread, once the wheel is there
    static int seen = -1; if (seen == g_wheel_id || !g_wheel_id) return; seen = g_wheel_id;
    u16 vid = LOWORD(g_wheel_id), pid = HIWORD(g_wheel_id); char low[128]; strcpy(low, g_wname); _strlwr(low);
    int b = -1, m = -1; for (int i = 0; i < 3; i++) if (WB[i].vid == vid) b = i;
    if (b >= 0) { for (int j = WB[b].n - 1; j >= 0 && m < 0; j--) if (strstr(low, WB[b].m[j].match)) m = j;
        for (int j = 0; j < WB[b].n && m < 0; j++) for (int k = 0; k < 4; k++) if (WB[b].m[j].pid[k] && WB[b].m[j].pid[k] == pid) m = j; }
    bool same = ini_ri("wheel_id", 0) == g_wheel_id;
    mlog("wheel: '%s' %04X:%04X -> %s %s%s", g_wname, vid, pid, b >= 0 ? WB[b].name : "another brand", b >= 0 && m >= 0 ? WB[b].m[m].name : "?", same ? " (known)" : " (new)");
    if (same) { g_wbrand = ini_ri("wheel_brand", b >= 0 ? b : 3); g_wmodel = ini_ri("wheel_model", m >= 0 ? m : 0); g_wdrive = ini_ri("wheel_drive", 2); if (g_wbrand < 0 || g_wbrand > 2 || g_wmodel < 0 || g_wmodel >= WB[g_wbrand].n) { g_wbrand = 3; g_wmodel = 0; } return; }
    ini_wi("wheel_id", g_wheel_id); g_wbrand = b >= 0 ? b : 3;
    bool first = ini_ri("wheel_first", 0) == 0; ini_wi("wheel_first", 1);
    if (b >= 0 && m >= 0) { float old = C.v3_maxnm; wheel_model_set(b, m);
        // a base much stronger than the one before starts gently: the same share of a 12 Nm motor would pull at the arms
        if ((!first || !C.wheel_cal) && C.v3_maxnm > 5.0f) { C.ffb_gain = clampf(130.0f * 3.9f / C.v3_maxnm, 30, 100); mlog("wheel: %.1f Nm base, overall strength starts at %.0f%%", C.v3_maxnm, C.ffb_gain); }
        (void)old; g_cfg_dirty = 1; }
    else ini_wi("wheel_brand", g_wbrand); }

// ---- presets: the player's own values are kept apart and come back with "Mine" ----
#define PF_N 11
static float *pf(int i) { float *p[PF_N] = {&C.ffb_gain, &C.heft, &C.calm, &C.st_ratio, &C.steer_keep, &C.st_soft, &C.hum, &C.cyl_f, &C.shift_kick, &C.kerb_feel, &C.surf_feel}; return p[i]; }
static const float PRE[6][PF_N] = {{0}, // gain is a factor on the player's own
    {1.10f, 1.2f, 1.0f, 0.80f, 0.20f, 0.0f, 0.0f, 6, 0.5f, 1.1f, 1.0f},   // sport
    {0.80f, 0.6f, 1.2f, 1.10f, 0.35f, 0.2f, 0.0f, 4, 0.2f, 0.8f, 0.8f},   // city
    {0.95f, 1.0f, 1.2f, 1.30f, 0.40f, 0.2f, 0.1f, 6, 0.3f, 0.7f, 0.7f},   // SUV
    {0.85f, 0.3f, 0.4f, 0.75f, 0.00f, 0.0f, 0.0f, 6, 0.4f, 0.6f, 0.7f},   // drift
    {1.05f, 1.2f, 1.0f, 1.15f, 0.30f, 0.1f, 0.4f, 8, 0.8f, 1.0f, 1.0f}};  // muscle
static float g_mine[PF_N]; static bool g_mine_ok;
static void mine_load(void) { char k[16]; for (int i = 0; i < PF_N; i++) { snprintf(k, sizeof k, "mine_%d", i); g_mine[i] = ini_rf(k, *pf(i)); } g_mine_ok = true; }
static u64 g_car_key; static void car_remember(void);
static void ui_say(const char *s);
static int drive_get(void) { return C.mode == MODE_AUTO ? (g_dr == 1 ? 1 : 0) : C.mode == MODE_MANUAL ? (g_dr == 2 ? 2 : 3) : 4; }
static void drive_set(int v) { int o = drive_get(); g_dr = v == 1 ? 1 : v == 2 ? 2 : 0; C.mode = v < 2 ? MODE_AUTO : v < 4 ? MODE_MANUAL : MODE_GAME; g_held = -1; ini_wi("drive_kind", g_dr); if (o != v) mlog("drive mode: %s", DRIVE_NAME[v][1]); if (v == 1 && !g_dr_btn[1]) { dr_ask(2); ui_say(L("Bấm nút X trên vô lăng để làm số R.", "Press the rim button for R.")); } car_remember(); } static int g_percar = 1, g_pergear = 1;
static void car_remember(void) { if (!g_car_key) return; char k[24], v[32]; snprintf(k, sizeof k, "%016llx", (unsigned long long)g_car_key);
    snprintf(v, sizeof v, "%d,%d,%d", g_preset, C.mode, g_dr); WritePrivateProfileStringA("cars", k, v, g_ini); }
static void preset_apply(int p) {
    if (p < 0 || p > 5 || p == g_preset) return; if (!g_mine_ok) mine_load();
    if (g_preset == 0) { char k[16]; for (int i = 0; i < PF_N; i++) { g_mine[i] = *pf(i); snprintf(k, sizeof k, "mine_%d", i); ini_wf(k, g_mine[i]); } }
    for (int i = 0; i < PF_N; i++) *pf(i) = p == 0 ? g_mine[i] : i == 0 ? clampf(g_mine[0] * PRE[p][0], 10, 200) : PRE[p][i];
    mlog("preset: %d -> %d", g_preset, p); g_preset = p; ini_wi("preset", p); g_cfg_dirty = 1; }
static void preset_set(int p) { preset_apply(p); if (g_percar) car_remember(); }
static void car_enter(Ent v) { // script fiber: the model's key, the same in every session
    u64 c[2] = {v.a, v.b}; u64 *r = n_has(0x6DEF2C9A2589560Cull) ? nat(0x6DEF2C9A2589560Cull, 2, c) : NULL; g_car_key = r ? r[0] : 0; if (!g_car_key) return;
    char k[24], s[32] = {0}; snprintf(k, sizeof k, "%016llx", (unsigned long long)g_car_key); GetPrivateProfileStringA("cars", k, "", s, sizeof s, g_ini);
    int p = 0, m = -1, dk = 0; int got = sscanf(s, "%d,%d,%d", &p, &m, &dk); bool known = got >= 1; if (got < 3) { dk = g_dr; if (m == MODE_AUTO || m == MODE_MANUAL) m = -1; } // saved before 0.9.83: the mode in use now stays
    if (g_percar) preset_apply(known ? p : 0);
    if (g_pergear && known && m >= 0 && m <= 2 && (m != C.mode || dk != g_dr)) { C.mode = m; g_dr = dk == 1 || dk == 2 ? dk : 0; ini_wi("drive_kind", g_dr); g_held = -1; g_cfg_dirty = 1; }
    mlog("car: model %s %s preset %d mode %d", k, known ? "known" : "new", g_preset, C.mode); }

// the panel's layout: [0] wide, [1] tall
static int ui_tall = 1; static float ui_sz[2] = {0.72f, 0.86f}, ui_fx[2] = {0.5f, 0.985f}, ui_fy[2] = {0.5f, 0.5f};
static int ui_size_get(void) { static const float S[4] = {0.58f, 0.72f, 0.86f, 1.0f}; int b = 0; for (int i = 1; i < 4; i++) if (fabsf(S[i] - ui_sz[ui_tall]) < fabsf(S[b] - ui_sz[ui_tall])) b = i; return b; }
static void ui_size_set(int i) { static const float S[4] = {0.58f, 0.72f, 0.86f, 1.0f}; ui_sz[ui_tall] = S[i & 3]; }
