// ---- 0.9.86, the script side: the car's real lights, its engine's own numbers, doors and windows, damage, trip, SimHub, turbo, dyno.
// Engine layout, UDP format and driving models follow Wheel Bridge (GameCar.h, SimHubOut.h, DamageFeel.h, TripComputer.h, TurboSound.h;
// maruyamajin, GPL-3.0-or-later, used with his OK).
static float f3(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static struct { float g[2]; float hist[4][150]; int hi; u64 ht; float slip, vf, vl; } GS;
static bool n_flag(u64 id, int n, const u64 *c) { if (!n_has(id)) return false; u64 *r = nat(id, n, c); return r && (r[0] & 0xFF); }
static void veh_call(u64 id, Ent v, int n, u64 a, u64 b, u64 c) { if (!n_has(id)) return; u64 q[5] = {v.a, v.b, a, b, c}; nat(id, 2 + n, q); }
static bool same_ent(Ent a, Ent b) { return a.a == b.a && a.b == b.b; }
static u64 vec2(const float *v, u64 *c) { float a[4] = {v[0], v[1], v[2], 0}; memcpy(c, a, 16); return 0; }

// --- lights ---
static struct { bool left, right, low, high, brake, cabin, read, beam, flash, haz, cab, win, sent; int raw; double l0, r0; u64 at; bool door[6]; bool tl, tr; } CL_;
static float g_ind_snd; static double sec_now(void) { return now_ms() / 1000.0; }
static bool lamp_blink(bool on, double t0) { return on && ((int)((sec_now() - t0) / 0.35) & 1) == 0; } // steady or blinking in the game, the lamp blinks either way
static bool light_state(Ent v, u32 grp) { u64 c[3] = {v.a, v.b, grp}; return n_flag(0x67AB7A0838693A63ull, 3, c); }
static bool lamp_l(void) { return lamp_blink(CL_.left, CL_.l0); } static bool lamp_r(void) { return lamp_blink(CL_.right, CL_.r0); }
static void lights_tick(bool in, Ent v) {
    static Ent car; static u64 due; u64 t = now_ms(); if (!in) { memset(&CL_, 0, sizeof CL_); car = (Ent){0, 0}; g_ind_hit[0] = g_ind_hit[1] = 0; return; }
    if (!same_ent(car, v)) { memset(&CL_, 0, sizeof CL_); car = v; }
    for (int i = 0; i < 2; i++) if (InterlockedExchange(&g_ind_hit[i], 0)) { bool *a = i ? &CL_.tr : &CL_.tl, *b = i ? &CL_.tl : &CL_.tr; *a = !*a; *b = false; } // counted from the rim, used only if the game's own state cannot be read
    if (t >= due) { due = t + 60; bool have = n_has(0x67AB7A0838693A63ull); int r = 0; if (have) { static const u32 G_[6] = {0xE91D4563u, 0xF9C8D7FCu, 0xC6A2C4F2u, 0xE3A0BAC9u, 0x6D5BC0DCu, 0xBD3F844Bu}; for (int i = 0; i < 6; i++) if (light_state(v, G_[i])) r |= 1 << i; if (r) CL_.read = true; }
        static int lr = -1; static int nl; if (r != lr && nl < 200) { nl++; lr = r; mlog("lights: %s left %d right %d low %d high %d brake %d cabin %d", have ? "game says" : "no such native here,", r & 1, r >> 1 & 1, r >> 2 & 1, r >> 3 & 1, r >> 4 & 1, r >> 5 & 1); }
        static double ls[2]; double s = sec_now(); if (r & 1) ls[0] = s; if (r & 2) ls[1] = s; bool L_, R_; if (CL_.read) { L_ = s - ls[0] < 0.7; R_ = s - ls[1] < 0.7; if (ls[0] == 0) L_ = false; if (ls[1] == 0) R_ = false; CL_.low = r >> 2 & 1; CL_.high = r >> 3 & 1; } else { L_ = CL_.tl; R_ = CL_.tr; CL_.high = CL_.sent; CL_.low = CL_.sent; }
        static bool seen; if (r & 3) seen = true; if (CL_.read && !seen) { L_ = CL_.tl; R_ = CL_.tr; } if (CL_.haz) L_ = R_ = true; if (L_ && !CL_.left) CL_.l0 = R_ && CL_.right ? CL_.r0 : s; if (R_ && !CL_.right) CL_.r0 = L_ ? CL_.l0 : s; CL_.left = L_; CL_.right = R_; CL_.brake = r >> 4 & 1; CL_.cabin = r >> 5 & 1; }
    if (g_ind_snd > 0.01f) { static bool was; bool now = lamp_l() || lamp_r(); if (now != was) { was = now; snd_play(now ? WAV_TICK : WAV_TOCK, now ? sizeof WAV_TICK : sizeof WAV_TOCK, g_ind_snd); } } }

// --- what the rim buttons do to the car ---
static int g_cam_on; static volatile int g_rec_view; static void trip_reset(void);
static void carfn_tick(bool in, Ent v) {
    u32 hit = (u32)InterlockedExchange(&g_cf_hit, 0), held = g_cf_held; u64 t = now_ms(); static Ent car; static u64 out_t;
    if (!in) { if (!out_t) out_t = t; if (t - out_t > 1500) { car = (Ent){0, 0}; g_eng_off = 0; } return; }
    #define HIT(f) (hit >> (f) & 1)
    if (HIT(CF_CAM)) { g_cam_on = !g_cam_on; ini_wi("cam_on", g_cam_on); } if (HIT(CF_REC)) g_rec_view = (g_rec_view + 1) % 9; if (HIT(CF_TRIP)) trip_reset();
    if (HIT(CF_BEAM)) { CL_.beam = !(CL_.beam || CL_.high); } CL_.flash = held >> CF_FLASH & 1; bool beam = CL_.beam || CL_.flash; // the game takes the high beam back within a second, so it is asked again
    if (beam != CL_.sent || (beam && t - CL_.at > 250)) { veh_call(0x6AD351829D60F5F1ull, v, 1, beam ? 2 : 0, 0, 0); veh_call(0x9408EC238C9C66B2ull, v, 1, beam, 0, 0); CL_.sent = beam; CL_.at = t; }
    if (HIT(CF_HAZ)) { CL_.haz = !CL_.haz; veh_call(0x1561A233A564614Aull, v, 2, 1, CL_.haz, 0); veh_call(0x1561A233A564614Aull, v, 2, 0, CL_.haz, 0); }
    if (HIT(CF_CABIN)) { CL_.cab = !CL_.cab; veh_call(0x0A0EB658A09199B2ull, v, 1, CL_.cab, 0, 0); }
    static const int DO[4][2] = {{CF_DOOR_L, 0}, {CF_DOOR_R, 1}, {CF_HOOD, 4}, {CF_TRUNK, 5}}; for (int i = 0; i < 4; i++) if (HIT(DO[i][0])) { int d = DO[i][1]; if (CL_.door[d]) veh_call(0xE02F15F695C3DB46ull, v, 2, d, 0, 0); else veh_call(0x5B98DBEDAAF31C6Dull, v, 3, d, 0, 0); CL_.door[d] = !CL_.door[d]; }
    if (HIT(CF_WIN)) { CL_.win = !CL_.win; if (CL_.win) veh_call(0x96BAA334B9DDFC73ull, v, 0, 0, 0, 0); else for (int w = 0; w < 4; w++) veh_call(0xDA11EA31D6B94BA3ull, v, 1, w, 0, 0); }
    static bool armed; static u64 ped_t, crank_t; bool fresh = out_t && t - out_t > 1500; out_t = 0; 
    if (!same_ent(car, v)) { bool first = !car.a && !car.b; car = v; g_eng_off = 0; if (g_engkey && (g_src == SRC_WHEEL || g_wheel_id) && (fresh || first) && fabsf(g_car_speed) < 1) { g_ped_gas = g_ped_brk = 0; g_eng_off = 1; g_stall_req = 1; armed = false; ped_t = 0; mlog("engine: got in, off until a pedal or the start button"); } }
    { static u64 again; if (g_eng_off == 1 && t >= again) { again = t + 300; u64 c[2] = {v.a, v.b}; if (n_has(0xD33613CFE552CF8Aull) && n_flag(0xD33613CFE552CF8Aull, 2, c)) g_stall_req = 1; } } // the game starts it by itself while you sit down
    int start = 0; if (HIT(CF_ENGINE)) { if (g_eng_off == 1 || g_stalled) start = 1; else if (!g_eng_off) { g_eng_off = 1; g_stall_req = 1; armed = false; ped_t = 0; mlog("engine: stopped with the button"); } }
    if (g_eng_off == 1 && !g_ui_open) { bool whl = g_src == SRC_WHEEL; float gas = whl ? g_ped_gas : g_drv_rt, brk = whl ? g_ped_brk : g_drv_lt; if (gas < 0.08f && brk < 0.08f) { armed = true; ped_t = 0; } else if (!armed && !whl) { if (!ped_t) ped_t = t; if (t - ped_t > 2500) armed = true; } // a pad whose triggers never read as let go must not leave the car dead
        else if (armed && (gas > 0.15f || brk > 0.15f)) { if (!ped_t) ped_t = t; if (t - ped_t > (gas > 0.15f ? 60 : 250)) start = gas > 0.15f ? 2 : 3; } else ped_t = 0; }
    if (start) { g_stalled = 0; g_eng_off = 2; crank_t = t; g_stall_req = 2; g_crank_until = t + 900; g_brk_wait = g_ped_brk > 0.05f; mlog("engine: cranking, by the %s", start == 1 ? "button" : start == 2 ? "gas" : "brake"); }
    if (g_eng_off == 2 && ((t - crank_t > 900 && g_show_rpm > 300) || t - crank_t > 2500)) { g_eng_off = 0; g_eng_t = t; g_brk_wait = g_ped_brk > 0.05f; mlog("engine: running after %llu ms, %.0f rpm", (unsigned long long)(t - crank_t), g_show_rpm); if (g_show_rpm < 100) g_stall_req = 3; }
    #undef HIT
}
// --- the engine's own numbers: found next to the gearbox by its revs, idle and redline, so a wrong object cannot pass ---
static struct { bool ok, tank; float thr, spd, tq, boost, temp, rated, nitro, left, fuel, cap; u64 at; bool turbo; int above; } EN;
static float ef(const u8 *b, int o) { float f; memcpy(&f, b + o, 4); return f; }
static bool eng_at(u64 e, u8 *b) { // e: the engine object
    if (!ptr_ok(e) || (e & 3) || !G->safe_read(e, b, 0xD4)) return false; float id = ef(b, 0x74), rd = ef(b, 0x70), sp = ef(b, 0x34), th = ef(b, 0x30), bo = ef(b, 0x44), te = ef(b, 0x68), ra = ef(b, 0x78), tq = ef(b, 0x3C);
    return fabsf(id - g_e_idle) < 0.05f && fabsf(rd - g_e_red) < 0.05f && fabsf(sp - g_e_revs) < 0.2f * rd && th >= -1.01f && th <= 1.01f && bo >= -1.01f && bo <= 1.01f && te > -60 && te < 400 && ra >= 1 && ra < 20000 && fabsf(tq) < 20000; }
static void eng_tick(bool in) {
    static u64 due, eng, gb, tried; static int tries; u64 t = now_ms(); if (!in) { EN.ok = false; eng = gb = 0; return; } if (t < due) return; due = t + 50; if (g_e_gb != gb) { gb = g_e_gb; eng = 0; tries = 0; tried = 0; memset(&EN, 0, sizeof EN); } if (!gb || !(g_e_red > 100)) return;
    u8 b[0xD4]; if (eng && !eng_at(eng, b) && !eng_at(eng, b)) { eng = 0; EN.ok = false; tries = 0; }
    if (!eng) { if (tries >= 6 || t - tried < 1500 || !(g_e_revs > 0)) return; tried = t; tries++; u8 snap[0x80]; AcquireSRWLockShared(&g_dtlock); memcpy(snap, g_dtsnap, sizeof snap); ReleaseSRWLockShared(&g_dtlock);
        for (int k = 0; k < 9 && !eng; k++) { u64 q; if (k < 8) memcpy(&q, snap + k * 8, 8); else q = gb - 0x200; if (!ptr_ok(q)) continue; static u8 w[0x400]; if (!G->safe_read(q, w, sizeof w)) { memset(w, 0, sizeof w); if (!G->safe_read(q, w, 0x180)) continue; }
            for (int o = 0; o + 0xD4 < (int)sizeof w && !eng; o += 8) if (fabsf(ef(w, o + 0x74) - g_e_idle) < 0.05f && fabsf(ef(w, o + 0x70) - g_e_red) < 0.05f && eng_at(q + o, b)) { eng = q + o; mlog("engine: found at link %d + %x (idle %.1f redline %.1f)", k, o, g_e_idle, g_e_red); }
            for (int o = 0; o < 0x100 && !eng; o += 8) { u64 p; memcpy(&p, w + o, 8); if (ptr_ok(p) && eng_at(p, b)) { eng = p; mlog("engine: found through link %d [%x]", k, o); } } }
        if (!eng) { if (tries == 6) mlog("engine: not found on this port, fuel and nitro stay hidden"); return; } }
    EN.ok = true; EN.at = t; EN.thr = clampf(ef(b, 0x30), 0, 1); EN.spd = ef(b, 0x34); EN.tq = ef(b, 0x3C); EN.boost = ef(b, 0x44); EN.temp = ef(b, 0x68); EN.rated = ef(b, 0x78); EN.nitro = ef(b, 0xBC); if (!(EN.nitro > 0.01f && EN.nitro < 10)) EN.nitro = 0;
    if (!EN.turbo) { EN.above = !EN.nitro && EN.boost > 0.1f && EN.tq > 1.02f * EN.rated ? EN.above + 1 : 0; if (EN.above >= 3) { EN.turbo = true; mlog("engine: turbo fitted"); } }
    u8 d[0xF8]; u64 p = 0; EN.tank = false; if (G->safe_read(eng - 0xF8, d, 0xF8)) { memcpy(&p, d + 0xF0, 8); float ca = ef(d, 0xD0), fu = ef(d, 0xD4), ni = ef(d, 0xA4); if (p == eng && ca >= 0 && ca < 20000 && fu >= -0.01f && fu <= ca + 0.01f && ni > -0.001f && ni < 1.001f) { EN.left = ni; EN.cap = ca; EN.fuel = fu; EN.tank = ca > 0; } } static u64 lg; if (t - lg > 10000) { lg = t; mlog("engine: torque %.0f of %.0f, boost %.2f, %.0f C, nitro %.2f (%.0f%%), fuel %.1f of %.1f%s", EN.tq, EN.rated, EN.boost, EN.temp, EN.nitro, EN.left * 100, EN.fuel, EN.cap, p == eng ? "" : " (tank not readable)"); } }

// --- damage ---
static void damage_tick(bool in, Ent v) {
    static Ent car; static float bend[4], pv[2], body; static double pt; static bool burst[2]; static u64 poll; if (!in || !same_ent(car, v)) { car = in ? v : (Ent){0, 0}; memset(bend, 0, sizeof bend); burst[0] = burst[1] = false; body = -1; pt = 0; g_dmg_pull = g_dmg_wob = 0; if (!in) return; } if (g_dmg <= 0) return;
    Phys ph; AcquireSRWLockShared(&g_dtlock); ph = g_phys; ReleaseSRWLockShared(&g_dtlock); float x = f3(ph.vel, ph.right), y = f3(ph.vel, ph.fwd); double dt = ph.ts - pt; if (dt <= 0) return;
    if (pt && dt < 0.1 && !g_rf.air) { float dx = x - pv[0], dy = y - pv[1], dv = hypotf(dx, dy); if (isfinite(dv) && dv >= 4) { float a = clampf((dv - 4) / 14, 0, 1), sd = fabsf(dx) / (fabsf(dx) + fabsf(dy) + 1e-6f), sh = 0.5f + 0.5f * sd; bool rt = dx < 0, fr = dy < 0 || fabsf(dy) < 0.3f * fabsf(dx); int c = fr ? (rt ? 1 : 0) : (rt ? 3 : 2); bend[c] = fminf(1, bend[c] + a * sh); bend[c ^ 1] = fminf(1, bend[c ^ 1] + a * (1 - sh)); mlog("damage: hit of %.1f m/s at corner %d, bends FL %.2f FR %.2f", dv, c, bend[0], bend[1]); } }
    pv[0] = x; pv[1] = y; pt = ph.ts; u64 t = now_ms(); if (t - poll > 500) { poll = t; u64 c[4] = {v.a, v.b, 0, 0}; if (n_has(0x81CC3E91BDEEC47Aull)) { u64 *r = nat(0x81CC3E91BDEEC47Aull, 2, c); float b = -1; if (r) memcpy(&b, r, 4); if (isfinite(b)) { if (body >= 0 && b > body + 50) { memset(bend, 0, sizeof bend); mlog("damage: repaired"); } body = b; } } for (int w = 0; w < 2; w++) { c[2] = w; burst[w] = n_flag(0x0522993D57192214ull, 4, c); } }
    float sp = fabsf(y), s = clampf(sp / 20, 0, 1), p = 0.22f * (bend[1] - bend[0]) * (0.35f + 0.65f * s); if (burst[0] != burst[1]) p += (burst[1] ? 0.30f : -0.30f) * (0.4f + 0.6f * s); g_dmg_pull = clampf(p, -0.45f, 0.45f) * clampf(sp / 2, 0, 1); float s2 = clampf((sp - 3) / 25, 0, 1); g_dmg_wob = fminf(0.12f, 0.08f * fmaxf(bend[0], bend[1]) * s2 + (burst[0] || burst[1] ? 0.04f * s2 : 0)); g_dmg_hz = fminf(sp / 2.0735f, 18); }

// --- body and tyres for the gauge skins (0.9.89): the game's own health and burst state, twice a second ---
static struct { float body; bool flat; } HL = {1, false};
static void health_tick(bool in, Ent v) {
    static u64 due; if (!in) { HL.body = 1; HL.flat = false; due = 0; return; } u64 t = now_ms(); if (t < due) return; due = t + 500; u64 c[4] = {v.a, v.b, 0, 0};
    if (n_has(0x81CC3E91BDEEC47Aull)) { u64 *r = nat(0x81CC3E91BDEEC47Aull, 2, c); float b = -1; if (r) memcpy(&b, r, 4); if (isfinite(b) && b >= -5000 && b <= 5000) HL.body = clampf(b / 1000, 0, 1); }
    static const int W[4] = {0, 1, 4, 5}; bool f = false; if (n_has(0x0522993D57192214ull)) for (int i = 0; i < 4 && !f; i++) { c[2] = W[i]; c[3] = 0; f = n_flag(0x0522993D57192214ull, 4, c); } HL.flat = f; }

// --- gas against the handbrake (0.9.90): the game shuts the gas while its handbrake button is down at a standstill, so there the car is held here instead ---
static void hold_tick(bool in, Ent v) {
    static Ent on; static u64 due; u64 t = now_ms(); bool want = in && g_hb_rev == 1; if (on.a || on.b) { if (!want || !same_ent(on, v)) { veh_call(0x7DC679BC88D6D0F1ull, on, 1, 0, 0, 0); on = (Ent){0, 0}; } }
    if (want && ((!on.a && !on.b) || t >= due)) { due = t + 250; veh_call(0x7DC679BC88D6D0F1ull, v, 1, 1, 0, 0); on = v; }
    if (!in || !g_hb_rev || !n_has(0x91692E90E3664484ull) || !n_has(0x95BE623A0D24F67Eull)) return; Phys ph; AcquireSRWLockShared(&g_dtlock); ph = g_phys; ReleaseSRWLockShared(&g_dtlock); if (ph.nw < 4 || t - ph.t > 200 || g_rf.air) return;
    u64 c[3] = {v.a, v.b, 0}, *q = nat(0x95BE623A0D24F67Eull, 3, c); if (!q) return; float w[3]; memcpy(w, &q[0], 8); memcpy(w + 2, &q[1], 4); if (!isfinite(w[0] + w[1] + w[2])) return; float fw = f3(w, ph.fwd); if (fabsf(fw) < 0.01f || fabsf(fw) > 4) return;
    float a = -clampf(fw, -0.6f, 0.6f); for (int i = 0; i < 3; i++) w[i] += ph.fwd[i] * a; u64 s[4] = {v.a, v.b, 0, 0}; memcpy(&s[2], w, 8); memcpy(&s[3], w + 2, 4); nat(0x91692E90E3664484ull, 4, s); }

// --- trip, dyno, turbo ---
static struct { double km, litres, sec, near_km, near_l, car_km; float fuel; } TR; static float g_dyno[53]; static u8 g_dyno_n[53]; static float g_turbo;
static void trip_reset(void) { TR.km = TR.litres = TR.sec = 0; }
static u64 g_crv_key, g_crv_at; static int g_crv_new;
static void curve_save(void) { if (!g_crv_key || g_crv_new < 40) return; char k[24], v[53 * 7 + 8]; int n = 0; for (int i = 0; i < 53; i++) n += snprintf(v + n, sizeof v - n, i ? ",%d" : "%d", g_dyno_n[i] >= 3 ? (int)clampf(g_dyno[i], 0, 20000) : 0); snprintf(k, sizeof k, "%016llx", (unsigned long long)g_crv_key); WritePrivateProfileStringA("dyno", k, v, g_ini); g_crv_new = 0; }
static void curve_load(void) { g_sh_own = 0; g_crv_new = 0; g_crv_key = g_car_key; if (!g_crv_key) return; char k[24], v[53 * 7 + 8]; snprintf(k, sizeof k, "%016llx", (unsigned long long)g_crv_key); GetPrivateProfileStringA("dyno", k, "", v, sizeof v, g_ini); char *p = v; for (int i = 0; i < 53 && *p; i++) { char *e; long q = strtol(p, &e, 10); if (e == p) break; if (q > 0 && q <= 20000) { g_dyno[i] = (float)q; g_dyno_n[i] = 20; } p = *e == ',' ? e + 1 : e; } }
static float curve_at(float rv) { // torque there, bridging gaps of two steps; -1 not known
    #define KN(b) ((b) >= 0 && (b) < 53 && g_dyno_n[b] >= 3)
    float x = rv / 0.02f - 0.5f; int i = (int)floorf(x), lo = i, hi = i + 1; while (lo >= 0 && i - lo < 2 && !KN(lo)) lo--; while (hi < 53 && hi - i - 1 < 2 && !KN(hi)) hi++; if (!KN(lo) || !KN(hi)) { int n = (int)(rv / 0.02f); return KN(n) ? g_dyno[n] : -1; } return g_dyno[lo] + (g_dyno[hi] - g_dyno[lo]) * (x - lo) / (hi - lo);
    #undef KN
}
static float best_upshift(float drop) { // the revs from which the next gear pulls harder than this one; 0 = not learned yet
    if (!(drop > 0.2f) || !(drop < 0.999f)) return 0; float from = 0, top = 0.97f; while (top > 0.88f && curve_at(top) < 0) top -= 0.005f; for (float w = top; w >= 0.5f; w -= 0.005f) { float a = curve_at(w), b = curve_at(w * drop); if (a < 0 || b < 0) return from; if (a >= b * drop) return from > 0 ? from : top > 0.969f ? 0.97f : 0; from = w; } return from; }
static void curve_step(double st) {
    static float ls, rate; static int lg = -9; static float said; if (g_car_key && g_car_key != g_crv_key && now_ms() - g_crv_at > 1500) curve_load(); float s = g_show_share, d = st > 0 ? (float)((s - ls) / st) : 0; ls = s; rate += (clampf(d, 0, 1) - rate) * 0.25f; if (EN.thr > 0.97f && g_crv_new < 1000) g_crv_new++; int g = g_show_gear, i = g - 1 + g_rt_0; float b = 0; if (g >= 1 && i + 1 < 16 && g_rt[i] > 0 && g_rt[i + 1] > 0) b = best_upshift(g_rt[i + 1] / g_rt[i]);
    g_sh_own = b > 0 ? b - clampf(rate * 0.2f, 0, 0.07f) : 0; if (b > 0 && g != lg && fabsf(b - said) > 0.02f) { said = b; mlog("shift light: gear %d best at %.0f%% of the redline", g, b * 100); } lg = g; static u64 due; if (now_ms() > due) { if (due) curve_save(); due = now_ms() + 30000; } }
// the turbo: a whistle that follows the boost and the revs, and the rush of air when the foot lifts
static struct { double bt, rt, vt, b, r, v, lv, p1, p2, blow, ba, a1, a2, b1, b2, noise; u32 sd; } TS = {.bt = -1, .b = -1, .p2 = 0.3, .sd = 0x2545F491};
static double ts_band(double in, double hz, double q, double *s1, double *s2) { double g = tan(3.14159265 * fmin(hz, 17000) / 44100), k = 1 / q, v1 = (*s1 + g * (in - *s2)) / (1 + g * (g + k)), v2 = *s2 + g * v1; *s1 = 2 * v1 - *s1; *s2 = 2 * v2 - *s2; return k * v1; }
static bool ts_silent(void) { return TS.v < 1e-4 || (TS.lv < 1e-4 && TS.blow < 1e-3); }
static void ts_render(short *o, int n) {
    double dt = 1 / 44100.0, slow = 1 - exp(-dt / 0.06), quick = 1 - exp(-dt / 0.02); for (int i = 0; i < n; i++) { TS.b += (TS.bt - TS.b) * slow; TS.r += (TS.rt - TS.r) * slow; TS.v += (TS.vt - TS.v) * quick; double push = dclamp((TS.b + 0.15) / 1.15, 0, 1); TS.lv += (push * push * (0.35 + 0.65 * TS.r) - TS.lv) * slow; double hz = 1700 + 2500 * push + 1000 * TS.r; TS.p1 += hz * dt; TS.p1 -= floor(TS.p1); TS.p2 += hz * 1.007 * dt; TS.p2 -= floor(TS.p2);
        TS.sd ^= TS.sd << 13; TS.sd ^= TS.sd >> 17; TS.sd ^= TS.sd << 5; double w = TS.sd / 2147483648.0 - 1, s = TS.lv * (0.10 * sin(6.2831853 * TS.p1) + 0.05 * sin(6.2831853 * TS.p2) + 0.22 * ts_band(w, hz * 0.8, 1.2, &TS.a1, &TS.a2));
        if (TS.blow > 1e-3) { double t = TS.ba; TS.ba += dt; s += 1.1 * TS.blow * fmin(1, t / 0.008) * exp(-t / 0.13) * (0.8 + 0.2 * cos(6.2831853 * 24 * t)) * ts_band(w, 900 + 2600 * exp(-t / 0.10), 1.6, &TS.b1, &TS.b2); if (t > 0.9) TS.blow = 0; } s *= TS.v; o[i] = (short)(s / sqrt(1 + s * s) * 32000); } }
static void turbo_step(double st) {
    static double pk = -1, wait, top = 10, held = -1; static bool arm, hold; static int lg = -9; bool on = g_turbo > 0.01f && EN.turbo, let = false; double boost = EN.boost, rv = g_show_share, ped = g_dthr; int g = g_show_gear; top = rv > 0.95 ? 0 : fmin(10, top + st); bool same = g == lg; lg = g;
    if (ped > 0.5 && same && top < 0.6 && rv > 0.8) { held = fmax(held, boost); hold = held > boost + 0.01; boost = held; } else { let = hold && !(EN.thr > 0.4f && ped > 0.5 && same); hold = false; held = boost; } // at the rev limit the game lets the boost go with the foot still down; the sound keeps it
    wait = fmax(0, wait - st); pk = fmax(boost, pk - 1.5 * st); if (boost > 0.9 * pk && boost > 0.4) arm = true; if (on && ((arm && EN.thr < 0.4f && wait <= 0 && pk - boost >= 0.3) || (let && pk > 0.4 && wait <= 0))) { TS.blow = dclamp(pk, 0, 1); TS.ba = 0; arm = false; wait = 1; pk = boost; }
    TS.bt = dclamp(boost, -1, 1); TS.rt = dclamp(rv, 0, 1.1); TS.vt = on ? dclamp(g_turbo, 0, 1) : 0; }
static void turbo_feed(bool in) { // a stream of its own, so the other sounds do not cut it
#ifndef MTVI_TEST
    enum { NB = 7, NS = 1102 }; static HWAVEOUT h; static WAVEHDR hd[NB]; static short bf[NB][NS]; static u64 idle, bad; u64 t = now_ms(); if (!in || g_turbo <= 0.01f || !EN.ok || t - EN.at > 500) TS.vt = 0; bool want = in && EN.ok && EN.turbo && g_turbo > 0.01f;
    if (!h) { if (!want || t < bad) return; WAVEFORMATEX f = {WAVE_FORMAT_PCM, 1, 44100, 88200, 2, 16, 0}; if (waveOutOpen(&h, WAVE_MAPPER, &f, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) { h = NULL; bad = t + 10000; mlog("turbo sound: no audio device"); return; } memset(hd, 0, sizeof hd); idle = t; mlog("turbo sound: on"); }
    for (int i = 0; i < NB; i++) { if ((hd[i].dwFlags & WHDR_PREPARED) && !(hd[i].dwFlags & WHDR_DONE)) continue; if (hd[i].dwFlags & WHDR_PREPARED) waveOutUnprepareHeader(h, &hd[i], sizeof hd[i]); memset(&hd[i], 0, sizeof hd[i]); ts_render(bf[i], NS); hd[i].lpData = (LPSTR)bf[i]; hd[i].dwBufferLength = NS * 2; waveOutPrepareHeader(h, &hd[i], sizeof hd[i]); waveOutWrite(h, &hd[i], sizeof hd[i]); }
    if (!ts_silent() || want) idle = t; if (t - idle > 3000) { waveOutReset(h); for (int i = 0; i < NB; i++) if (hd[i].dwFlags & WHDR_PREPARED) waveOutUnprepareHeader(h, &hd[i], sizeof hd[i]); waveOutClose(h); h = NULL; }
#endif
    (void)in; }
static void trip_tick(bool in, Ent v) {
    static Ent car; static u64 lt; u64 t = now_ms(); double dt = lt ? (t - lt) / 1000.0 : 0; lt = t; if (!in) { TR.fuel = -1; g_tq_share = -1; g_sh_own = 0; curve_save(); turbo_feed(false); return; } if (!same_ent(car, v)) { car = v; TR.fuel = -1; TR.near_km = TR.near_l = TR.car_km = 0; curve_save(); memset(g_dyno, 0, sizeof g_dyno); memset(g_dyno_n, 0, sizeof g_dyno_n); g_crv_key = 0; g_crv_at = t; g_sh_own = 0; }
    if (dt > 0 && dt < 1 && g_speed > 0.3f && g_speed < 200) { double d = g_speed * dt / 1000, k = exp(-d / 3); TR.km += d; TR.car_km += d; TR.sec += dt; TR.near_km = TR.near_km * k + d; TR.near_l *= k; }
    if (EN.ok && EN.tank) { if (TR.fuel >= 0) { double u = TR.fuel - EN.fuel; if (u > 0 && u < 1) { TR.litres += u; TR.near_l += u; } } TR.fuel = EN.fuel; } else TR.fuel = -1;
    static u64 da; if (EN.ok && EN.at != da) { double st = da ? (EN.at - da) / 1000.0 : 0.05; da = EN.at; g_tq_share = EN.rated > 0 ? fabsf(EN.tq) / EN.rated : -1; if (EN.thr > 0.97f && EN.tq > 0 && g_e_red > 100 && (!EN.turbo || EN.boost > 0.85f)) { int b = (int)(EN.spd / g_e_red / 0.02f); if (b >= 2 && b < 53) { g_dyno[b] += (EN.tq - g_dyno[b]) * fmaxf(0.05f, 1.0f / (g_dyno_n[b] + 1)); if (g_dyno_n[b] < 250) g_dyno_n[b]++; } }
        curve_step(st); turbo_step(st); } turbo_feed(true); }

// --- SimHub: the Forza Horizon "Data Out" packet, to this PC only ---
static int g_simhub, g_sh_port = 5300;
static void simhub_tick(bool in, const Phys *ph) {
    static SOCKET s = INVALID_SOCKET; static bool wsa; static u64 due; u64 t = now_ms(); if (!g_simhub) { if (s != INVALID_SOCKET) { closesocket(s); s = INVALID_SOCKET; } return; } if (t < due) return; due = t + 15; if (!wsa) { WSADATA d; if (WSAStartup(MAKEWORD(2, 2), &d)) { g_simhub = 0; return; } wsa = true; }
    if (s == INVALID_SOCKET) { s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP); if (s == INVALID_SOCKET) return; u_long nb = 1; ioctlsocket(s, FIONBIO, &nb); mlog("SimHub: sending to 127.0.0.1:%d", g_sh_port); }
    u8 p[324] = {0};
    #define PF(o, v) do { float f_ = (float)(v); if (!isfinite(f_)) f_ = 0; memcpy(p + (o), &f_, 4); } while (0)
    i32 on = in ? 1 : 0; u32 ms = (u32)t; memcpy(p, &on, 4); memcpy(p + 4, &ms, 4); if (in) { float redr = g_show_share > 0.02f ? g_show_rpm / g_show_share : 0, idle = g_e_idle * 9.5493f; PF(8, redr); PF(12, idle); PF(16, g_show_rpm); PF(20, GS.g[0] * 9.81f); PF(28, GS.g[1] * 9.81f);
        PF(32, f3(ph->vel, ph->right)); PF(36, f3(ph->vel, ph->up)); PF(40, f3(ph->vel, ph->fwd)); PF(44, f3(ph->ang, ph->right)); PF(48, -f3(ph->ang, ph->up)); PF(52, f3(ph->ang, ph->fwd)); PF(56, atan2f(ph->fwd[0], ph->fwd[1])); PF(60, asinf(clampf(ph->fwd[2], -1, 1))); PF(64, asinf(clampf(-ph->right[2], -1, 1)));
        for (int i = 0; i < 4; i++) { float sl = fabsf(ph->wspeed[i]) > 1 ? fabsf(ph->rot[i]) * g_wr[i] / fabsf(ph->wspeed[i]) - 1 : 0; PF(84 + i * 4, clampf(sl * 10, -10, 10)); PF(100 + i * 4, ph->rot[i]); PF(180 + i * 4, clampf(fabsf(sl) * 10, 0, 10)); } PF(244, ph->pos[0]); PF(248, ph->pos[2]); PF(252, ph->pos[1]); PF(256, g_speed); if (EN.ok) { PF(260, EN.tq * EN.spd); PF(264, EN.tq); PF(284, EN.turbo && EN.boost > 0 ? EN.boost * 14.5f : 0); PF(288, EN.tank ? EN.fuel / EN.cap : 1); } PF(292, TR.km * 1000);
        p[315] = (u8)(clampf(g_dthr, 0, 1) * 255); p[316] = (u8)(clampf(g_dbrk, 0, 1) * 255); p[317] = (u8)(clampf(g_in.clutch, 0, 1) * 255); p[318] = g_hb_on || ga_btn(GA_HANDBRAKE) ? 255 : 0; int g = shown_gear(); p[319] = g < 0 ? 0 : g == 0 ? 11 : g > 10 ? 10 : g; p[320] = (u8)(int8_t)(clampf(wheel_deg() / (C.wheel_range * 0.5f), -1, 1) * 127); }
    struct sockaddr_in a = {0}; a.sin_family = AF_INET; a.sin_port = htons((u16)g_sh_port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); sendto(s, (char*)p, sizeof p, 0, (struct sockaddr*)&a, sizeof a);
    #undef PF
}
// --- when the gauges step back ---
static int g_hud_dim, g_hud_phone = 1, g_hud_pause = 1;
static float hud_level(void) { // 1 full .. 0 hidden
    static u64 due; static float k = 1; u64 t = now_ms(); if (t >= due) { due = t + 200; k = 1; if (g_hud_dim && n_has(0x3D4E6E6637D30DF7ull)) { u64 *r = nat(0x3D4E6E6637D30DF7ull, 0, NULL); int h = r ? (int)(i32)r[0] : 12; if (h >= 0 && h < 24 && (h >= 20 || h < 6)) k = 0.6f; }
        if (g_hud_phone) { Ent p = n_player_ped(); u64 c[3] = {p.a, p.b, 0}; if (n_flag(0x7D0DA88AD501AD08ull, 3, c)) k *= 0.3f; } if (g_hud_pause && (n_flag(0x20D007B80AB8D37Full, 0, NULL) || (g_player_seen && t - g_player_seen > 700))) k = 0; } return k; }
