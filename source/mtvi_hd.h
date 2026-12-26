// ---- 0.9.96: driver animation and the game's own first person: Wheel Bridge 0.9.4.1's code (maruyamajin, GPL-3.0-or-later),
// built as it is in mtvi_hands.cpp; this hands it the wheel, the pedals and the gear.
#include "mtvi_hands.h"
static float g_cs_h, g_cs_f, g_cs_s, g_cs_dn; static int g_c_hh, g_c_hd; // mtvi_cam.h
static int g_hd_on, g_hd_feet, g_hd_stick, g_hd_gfp, g_seatcar = 1, g_hd_init; static float g_hd_let = 65, g_hd_rim, g_hd_dep, g_c_lang = 70; static bool cam_live(void), cam_filming(void);
static bool hd_want(void) { return C.enabled && (g_hd_on || g_hd_feet || g_hd_stick || g_hd_gfp); }
static bool hd_ready(void) { return g_hd_init == 1; }
static bool hd_owns(void) { return hd_want() && g_hd_init >= 0 && !mtw_failed(); }
static int hd_has(uint64_t id) { return n_has(id); } static uint64_t *hd_nat(uint64_t id, int n, const uint64_t *c) { return (uint64_t*)nat(id, n, (const u64*)c); } static void hd_log(const char *s) { mlog("%s", s); }
static void hd_off(void) { if (g_hd_init == 1) mtw_off(); }
static void seat_car(bool in) { // seat and hand places, kept for each car model
    static u64 key, chg; static float was[6]; float *const p[6] = {&g_cs_h, &g_cs_f, &g_cs_s, &g_cs_dn, &g_hd_rim, &g_hd_dep}; static const float LIM[6] = {20, 20, 20, 30, 5, 8}; char k[24], s[128]; if (!in || !g_seatcar || !g_car_key) { key = 0; return; }
    snprintf(k, sizeof k, "%016llx", (unsigned long long)g_car_key);
    if (g_car_key != key) { key = g_car_key; chg = 0; float v[6]; GetPrivateProfileStringA("seats", k, "", s, sizeof s, g_ini); if (sscanf(s, "%f,%f,%f,%f,%f,%f", v, v + 1, v + 2, v + 3, v + 4, v + 5) == 6) { for (int i = 0; i < 6; i++) if (isfinite(v[i])) *p[i] = clampf(v[i], -LIM[i], LIM[i]); mlog("seat: this car's own place"); } for (int i = 0; i < 6; i++) was[i] = *p[i]; return; }
    bool d = false; for (int i = 0; i < 6; i++) if (fabsf(*p[i] - was[i]) > 0.001f) { d = true; was[i] = *p[i]; } if (d) chg = now_ms();
    if (chg && now_ms() - chg > 1200) { chg = 0; snprintf(s, sizeof s, "%.2f,%.2f,%.2f,%.2f,%.2f,%.2f", *p[0], *p[1], *p[2], *p[3], *p[4], *p[5]); WritePrivateProfileStringA("seats", k, s, g_ini); } }
static void hd_tick(bool in, Ent v) { // script fiber, every frame
    seat_car(in); if (!hd_want()) { hd_off(); return; }
    if (!g_hd_init) { if (g_kres_ok <= 0) { if (g_kres_ok < 0) { g_hd_init = -1; mlog("driver animation: not this game build - off"); } return; }
        MtwHost h = {hd_nat, hd_has, hd_log, (u64)vh_getGameBase() + KR_VEH_RESOLVE}; char p[MAX_PATH + 32]; snprintf(p, sizeof p, "%s\\mtvi_hands.ini", g_dir); MultiByteToWideChar(CP_ACP, 0, p, -1, h.ini, 300); mtw_init(&h); g_hd_init = 1; mlog("driver animation: ready (code of Wheel Bridge 0.9.4.1 by mrmJin)"); }
    if (g_hd_init < 0) return; Ent ped = n_player_ped(); u64 pc[3] = {ped.a, ped.b, 0}; static u64 tel; if (n_flag(0x7D0DA88AD501AD08ull, 3, pc)) tel = now_ms();
    MtwIn m = {{v.a, v.b}, {ped.a, ped.b}}; m.driving = in; m.wheel = g_src == SRC_WHEEL; m.manual = C.mode == MODE_MANUAL; m.gear = g_show_gear; m.gears = 6; m.phone = tel && now_ms() - tel < 1000; m.cam_driver = cam_live() && !cam_filming(); m.cam_filming = cam_filming();
    m.deg = wheel_deg(); m.lock = (C.wheel_cal ? C.soft_lock : C.wheel_range) * 0.5f; m.speed = g_car_speed; m.gas = g_ped_gas; m.brake = g_ped_brk; m.clutch = clampf(g_in.clutch, 0, 1);
    m.hands = g_hd_on; m.feet = g_hd_feet; m.stick = g_hd_stick; m.cabin_wheel = C.cabin_wheel; m.hide_head = g_c_hh && (g_hd_on || g_hd_feet || g_hd_gfp); m.hide_driver = g_c_hd; m.game_fp = g_hd_gfp; m.let_go = g_hd_let; m.rim = g_hd_rim; m.depth = g_hd_dep; mtw_tick(&m); }
