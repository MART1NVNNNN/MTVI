// ---- 0.9.86, the control-thread side: car-function buttons, engine button, clutch, engine braking, hill load, counter-steer help, damage,
// rack weight, a USB handbrake. Models from Wheel Bridge (SimFeel.h, HillPhysics.h, ClutchShock.h, DamageFeel.h; maruyamajin, GPL-3.0-or-later).
enum { CF_BEAM, CF_FLASH, CF_HAZ, CF_CABIN, CF_DOOR_L, CF_DOOR_R, CF_HOOD, CF_TRUNK, CF_WIN, CF_ENGINE, CF_CAM, CF_REC, CF_TRIP, CF_N };
static const char *const CF_KEY[CF_N] = {"cf_beam", "cf_flash", "cf_hazard", "cf_cabin", "cf_door_l", "cf_door_r", "cf_hood", "cf_trunk", "cf_windows", "cf_engine", "cf_camera", "cf_record", "cf_trip"};
static const char *const CF_VI[CF_N] = {"Đèn pha bật tắt", "Nháy pha (giữ nút)", "Đèn khẩn cấp", "Đèn trong xe", "Cửa tài", "Cửa phụ", "Nắp máy", "Cốp sau", "Kính xe", "Nổ máy, tắt máy", "Camera ghế lái MTVI", "Góc quay phim kế tiếp", "Đồng hồ hành trình về 0"};
static const char *const CF_EN[CF_N] = {"High beam on, off", "Flash (hold)", "Hazard lights", "Interior light", "Driver door", "Passenger door", "Bonnet", "Boot", "Windows", "Engine on, off", "MTVI driver camera", "Next filming view", "Trip back to 0"};
static int g_cf[CF_N]; static volatile LONG g_cf_hit; static volatile u32 g_cf_held; static volatile LONG g_ind_hit[2];
// settings, all in one table (see CV in mtvi_car.h)
static float g_ebr, g_hill, g_shock, g_clt = 1, g_cli, g_csa, g_dmg, g_tyd; static int g_cshift, g_engkey, g_indswap, g_note = 1;
static int g_hb_gas; static volatile u64 g_kv_a, g_kv_b; static volatile int g_eng_off, g_brk_wait; static volatile u64 g_eng_t; static volatile float g_ped_gas, g_ped_brk, g_drv_lt; /* engine: 0 on, 1 off, 2 being cranked */ static volatile float g_shock_a; static volatile u64 g_shock_t; static volatile float g_dmg_pull, g_dmg_wob, g_dmg_hz;
static int g_hbx = -1, g_hbx_dir; static long g_hbx_rest; static volatile int g_hbx_cal; static volatile float g_hbx_v; static u64 g_hbx_t;
static float sm01(float a, float b, float v) { float t = clampf((v - a) / (b - a), 0, 1); return t * t * (3 - 2 * t); }
static void cf_poll(bool in_car) { // edges for the script fiber; nothing while the panel is open
    static u32 was; u32 now = 0; for (int i = 0; i < CF_N; i++) if (g_cf[i] && wheel_btn(g_cf[i] - 1)) now |= 1u << i;
    if (!in_car || g_ui_open || g_dr_cap) { was = now; g_cf_held = 0; return; } u32 hit = now & ~was; was = now; g_cf_held = now; if (hit) InterlockedOr(&g_cf_hit, (LONG)hit); }
static void hbx_poll(void) { // a USB handbrake: the axis that moves most in ten seconds, not one already used
    static long rest[64]; static int st; u64 t = now_ms();
    if (g_hbx_cal) { if (st != 1) { st = 1; g_hbx_t = t; for (int i = 0; i < 64; i++) rest[i] = axis_raw(i); }
        for (int i = 0; i < g_ndev * 8 && i < 64; i++) { if (!g_dev[i / 8].wheel || i == C.ax_steer || i == C.ax_throttle || i == C.ax_brake || i == C.ax_clutch) continue; long d = axis_raw(i) - rest[i]; if (labs(d) > 20000) { g_hbx = i; g_hbx_dir = d > 0 ? 1 : -1; g_hbx_rest = rest[i]; ini_wi("hb_axis", i); ini_wi("hb_axis_dir", g_hbx_dir); ini_wi("hb_axis_rest", (int)g_hbx_rest); g_hbx_cal = 0; st = 0; mlog("handbrake axis %d, rest %ld", i, g_hbx_rest); return; } }
        if (t - g_hbx_t > 10000) { g_hbx_cal = 0; st = 0; mlog("handbrake axis: nothing moved"); } return; } st = 0;
    if (g_hbx < 0 || g_hbx / 8 >= g_ndev || !g_dev[g_hbx / 8].ok) { g_hbx_v = 0; return; } long sp = g_hbx_dir > 0 ? 32767 - g_hbx_rest : g_hbx_rest + 32768; if (sp < 8000) sp = 8000; g_hbx_v = clampf((axis_raw(g_hbx) - g_hbx_rest) * g_hbx_dir / (float)sp, 0, 1); }
static float clutch_feel(float clu, bool in_car, int gear, float gas) { // travel, inertia and what a dumped pedal does
    static float lag = 1; static u64 lt; static bool open, rel; static u64 from; u64 t = now_ms(); float dt = lt ? (t - lt) / 1000.0f : 0; lt = t;
    if (g_clt < 0.99f && clu > 0) { float p = C.clutch_point > 0.05f ? C.clutch_point : 0.5f; clu = 1 - clampf((p - clu) / (g_clt * p), 0, 1); }
    float k = 1 - clu; if (g_shock > 0 && in_car && C.use_clutch_pedal && C.mode == MODE_MANUAL && gear != 0) { // under 80 ms from the first bite to fully up is a dump, 350 ms is smooth
        if (k < 0.15f) { open = true; rel = false; } else if (open) { if (!rel) { rel = true; from = t; } if (k >= 0.9f) { open = rel = false; float r = clampf((350.0f - (t - from)) / 270.0f, 0, 1); if (r > 0.02f) { g_shock_a = clampf(r * (0.35f + 0.65f * gas) * (gear <= 1 ? 1 : gear == 2 ? 0.85f : 0.7f) * g_shock, 0, 1); g_shock_t = t; mlog("clutch: rough, %.0f%%", g_shock_a * 100); } } } } else open = rel = false;
    if (g_cli <= 0 || !in_car || !(dt < 0.2f) || k < lag) lag = k; else lag += (k - lag) * (1 - expf(-dt / (g_cli * (0.06f + 0.22f * clampf(g_show_share, 0, 1))))); if (g_cli > 0 && lag > 0.995f) lag = 1; return g_cli > 0 ? 1 - lag : clu; }
static float car_grade(const Phys *p) { float h = sqrtf(p->fwd[0] * p->fwd[0] + p->fwd[1] * p->fwd[1]); return h < 0.5f ? 0 : clampf(p->fwd[2] / h, -0.35f, 0.35f); }
static void pedal_extra(float *ot, float *ob, float clu, bool in_car) { // on what goes to the car, after the gearbox logic
    if (!in_car) return; u64 t = now_ms(); float k = 1 - clu, sp = fabsf(g_car_speed); int g = g_show_gear;
    if (g_eng_off) { *ot = 0; return; }
    if (g_ebr > 0 && g >= 1 && *ot >= 0 && *ot < 0.1f && *ob < 0.35f && sp > 3) { float r = clampf(g_show_share, 0, 1), eb = clampf(g_ebr * 0.30f * (1 - sm01(0.02f, 0.10f, *ot)) * k * clampf(1.1f - 0.11f * g, 0.4f, 1) * r * sqrtf(r) * sm01(3, 8, sp), 0, 0.35f); if (eb > 0.01f) *ob = clampf(*ob + eb, 0, 1); }
    if (g_hill > 0 && fabsf(*ot) > 0.01f && k >= 0.3f) { static const float KD[8] = {1, 1, 1.65f, 2.4f, 3.2f, 4, 4.8f, 5.6f}; Phys ph; AcquireSRWLockShared(&g_dtlock); ph = g_phys; ReleaseSRWLockShared(&g_dtlock); if (t - ph.t < 200) { int gi = g < 1 ? 0 : g > 7 ? 7 : g; float up = clampf(car_grade(&ph) * (*ot < 0 ? -1 : 1), 0, 0.3f); if (up >= 0.02f) {
            float d = up * KD[gi] * clampf(sqrtf(g_mass / 1450.0f), 0.7f, 1.5f) * g_hill * 8, sl = clampf((1 - k) / 0.7f, 0, 1) * 0.8f, fade = clampf(1 - sp * 3.6f / (12 + 6.0f * (gi > 1 ? gi - 1 : 0)), 0, 1); *ot *= 1 - clampf(0.4f * (d > 0.5f ? d - 0.5f : 0) * (1 - sl), 0, 0.75f) * fade; } } }
    float s = (t - g_shock_t) / 1000.0f; if (g_shock_t && s < 0.3f && *ot > 0 && fmodf(s, 1 / 12.0f) < 0.5f / 12) *ot *= 1 - 0.8f * g_shock_a * (1 - s / 0.3f); }
static float slip_help(float s) { // turns the rim's command towards where the car is really going, once it slides
    if (g_csa <= 0) return s; static float a; Phys ph; AcquireSRWLockShared(&g_dtlock); ph = g_phys; ReleaseSRWLockShared(&g_dtlock); float w = 0;
    if (now_ms() - ph.t < 200) { float vf = ph.vel[0] * ph.fwd[0] + ph.vel[1] * ph.fwd[1] + ph.vel[2] * ph.fwd[2], vr = ph.vel[0] * ph.right[0] + ph.vel[1] * ph.right[1] + ph.vel[2] * ph.right[2]; if (vf > 5) { float b = atan2f(vr, vf) * 57.29578f, m = clampf((fabsf(b) - 5) / 30, 0, 1); w = (b > 0 ? 1 : -1) * m * g_csa * 0.8f; } }
    a += (w - a) * 0.08f; if (fabsf(a) < 0.002f) return s; return clampf(s + a, -1, 1); }
static volatile int g_hb_rev; static int g_hbr = 1; // 0 off, 1 the game's burnout switch, 2 brake and gas together; 3 = neither moved the revs on this port
static bool ga_btn(int a);
static void hb_rev_step(float *ot, float *ob, float gas, float sp, bool in_car, bool rev, bool drive) { // gas against the handbrake at a standstill: the wheels turn, the car stays
    static int way = 1; static u64 t0; static float base, top; static bool sure; u64 t = now_ms(); bool hb = g_hb_on || ga_btn(GA_HANDBRAKE) || g_hbx_v > 0.35f;
    bool act = g_hbr && in_car && hb && drive && way < 3 && gas > 0.06f && sp < (g_hb_rev ? 3.0f : 1.0f) && !g_eng_off && !g_stalled; if (!act) { g_hb_rev = 0; t0 = 0; return; }
    if (!t0) { t0 = t; base = top = g_show_share; } if (gas < 0.4f) { t0 = t; base = top = g_show_share; } if (g_show_share > top) top = g_show_share;
    if (!sure && t - t0 > 1200) { if (top - base > 0.08f || top > 0.3f) { sure = true; mlog("handbrake: gas turns the engine, way %d (revs %.0f%% to %.0f%%)", way, base * 100, top * 100); } else { way++; mlog("handbrake: way %d left the revs at %.0f%%, %s", way - 1, top * 100, way < 3 ? "trying the next" : "the game keeps the gas shut"); t0 = 0; if (way > 2) { g_hb_rev = 0; return; } } }
    g_hb_rev = way; *ot = rev ? -gas : gas; *ob = way == 2 ? 1 : 0; }
static float ffb_extra(float sp) { // damage: the bent side pulls, the bent wheel wobbles once a turn
    if (g_dmg <= 0) return 0; static float ph; static u64 lt; u64 t = now_ms(); float dt = (t - lt) / 1000.0f; lt = t; if (dt > 0.1f) dt = 0; ph += dt * g_dmg_hz; ph -= floorf(ph); (void)sp; return -g_dmg_pull * g_dmg * 7000 + g_dmg_wob * g_dmg * 8000 * sinf(ph * 6.2831853f); }
