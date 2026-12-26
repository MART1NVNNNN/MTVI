// MTVI by Martin Pham (called MT6 up to 0.9.78) - manual transmission, steering wheel and force feedback for GTA VI (Xbox 1.0.2.1).
// Written with Claude. Based on Manual Transmission by ikt and Wheel Bridge by maruyamajin (mrmJin), both with their OK.
// Gearbox facts (function 0x145199c60, field offsets, drive states) from jackonick/Manual-6 SPEC.md (GPL-3.0).
// Wheel input/FFB ideas from ikt's GTAVManualTransmission. License: GPL-3.0-or-later.
// 0.9.78: road feel and cabin steering wheel ported from Wheel Bridge by maruyamajin (GPL-3.0-or-later), with his OK.
#define DIRECTINPUT_VERSION 0x0800
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winsock.h>
#include <tlhelp32.h>
#include <dinput.h>
#include <xinput.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdlib.h>
#include <mmsystem.h>
#include <setupapi.h>
#include <hidsdi.h>

typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64; typedef int32_t i32; typedef int64_t i64;

// ---------------- Menyoo plugin ABI (SDK v1/v2 fields only) ----------------
typedef void (*ActionCb)(uintptr_t);
typedef void (*ToggleCb)(bool, uintptr_t);
typedef void (*SliderCb)(float, uintptr_t);
typedef struct { u32 api_version; const char *name, *ver, *author, *desc; } MenyooPluginInfo;
typedef struct {
    u32 api_version, struct_size;
    void (*log)(u32, const char*);
    void (*notify)(const char*, const char*, const char*);
    u64 (*game_base)(void);
    u64 (*lookup_rva)(const char*);
    bool (*safe_read)(u64, u8*, size_t);
    bool (*safe_write)(u64, const u8*, size_t);
    u64 (*local_ped)(void);
    u64 (*current_vehicle)(void);
    bool (*get_player_pos)(float*);
    bool (*teleport_player)(float, float, float);
    u32 (*register_submenu)(const char*, const char*);
    u32 (*add_action)(u32, const char*, const char*, ActionCb, uintptr_t);
    u32 (*add_toggle)(u32, const char*, const char*, bool, ToggleCb, uintptr_t);
    u32 (*add_slider)(u32, const char*, const char*, float, float, float, float, SliderCb, uintptr_t);
    u32 (*register_child_submenu)(u32, const char*, const char*);
    bool (*spawn_vehicle)(u64, bool);
    bool (*spawn_ped)(u64, u8);
    bool (*give_item)(u32, u32);
    bool (*equip_wardrobe_item)(u32, u32);
    bool (*set_weather)(i32, bool);
    bool (*set_time)(i32, i32, i32);
    bool (*set_time_scale)(float);
    void (*draw_overlay_rect)(i32, i32, i32, i32, u32);
    void (*draw_overlay_text)(i32, i32, const char*, u32);
} MenyooPluginApi;

static const MenyooPluginApi *G;

// ---------------- game facts (GTA VI Xbox 1.0.2.1) ----------------
#define UPDATE_RVA 0x5199c60ull
static const u8 PROLOGUE[8] = {0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54};
#define OFF_RATIOS 0x28
#define OFF_DRIVE  0x50
#define OFF_CLUTCH 0x58
#define OFF_ENGAGED 0xc4
#define OFF_WANTED 0xcc
#define OFF_GEARS  0xd4
#define OFF_HIGH   0xd8
#define OFF_LOW    0xdc
#define OFF_REV    0xe4
#define OFF_FIRST  0xe8
#define DRIVE_NONE 3
#define DRIVE_CLUTCH 4
#define RADS_TO_RPM 9.549297f

// ---------------- settings ----------------
enum { MODE_GAME = 0, MODE_AUTO = 1, MODE_MANUAL = 2 };
static volatile int g_sel = 1, g_rev_sel; // like ikt's sequential/automatic: 1 = drive, 0 = neutral, -1 = reverse (1 -> N -> R)
static DWORD WINAPI xinput_guard(void *p);
static void hud_new_fields(void);
static volatile u64 g_struct_ctl;
static volatile float g_front_static = 5500.0f, g_front_ratio = 1.0f, g_lsum, g_mass_lat; static volatile int g_load_ok, g_load_bad; static u64 g_load_chk; // 0.9.64: real wheel loads
static volatile float g_ffront, g_mass = 1500.0f; static float g_msxy, g_msyy; static u64 g_mass_car;
static volatile u64 g_wp_p8, g_wp_w0, g_wp_seen, g_wp_w[4]; static volatile int g_wp_nw;
static volatile float g_ch_orig[3]; // the game's own value of each channel (before MT6)
static int g_chan_steer_on; // 1 = MT6 writes the steering into the car's control channel (off: through the virtual pad)
enum { B_UP, B_DOWN, B_MODE, B_CLUTCH, B_TOGGLE, B_CRUISE, B_HR, B_H1, B_H2, B_H3, B_H4, B_H5, B_H6, B_H7, B_REV, B_COUNT };
enum { CL_KEY, CL_WHEEL, CL_PAD, CL_COUNT, CL_GAME = 3 };
// wheel buttons -> GTA VI controller actions (game's default pad layout, from Manual-6 SPEC)
enum { GA_HANDBRAKE, GA_HORN, GA_LOOKBACK, GA_CAMERA, GA_LOOKLEFT, GA_LOOKRIGHT, GA_EXIT, GA_PHONE, GA_VEHMENU, GA_RADAR, GA_CHAR, GA_PAUSE, GA_DUCK, GA_MELEE, GA_DRIVEBY, GA_IND_L, GA_IND_R, GA_LIGHTS, GA_RADIO, GA_RADIO_PREV, GA_RADIO_NEXT, GA_RADIO_OFF, GA_CAM_UP, GA_CAM_DOWN, GA_CAM_LEFT, GA_CAM_RIGHT, GA_COUNT };
static const unsigned short GA_PAD[GA_COUNT] = {0x1000, 0x0040, 0x0080, 0x0020, 0, 0, 0x8000, 0x0001, 0x0004, 0x0002, 0x0008, 0x0010, 0x4000, 0x2000, 0x0200, 0x0004, 0x0008, 0x2000, 0x0004, 0x0100, 0x0200, 0x8000, 0, 0, 0, 0};
// 0 = held while the button is held, 1 = a short tap on press, 2 = a double tap on press (GTA VI default layout)
static const unsigned char GA_MODE[GA_COUNT] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 3, 3, 3, 0, 0, 0, 0};
// keyboard key sent instead of a pad button (this build's pad View button opens the map; F7 is the camera key)
static unsigned char GA_VK[GA_COUNT] = {0, 0, 0, VK_F7}; // 0.9.72: LarpSandwich has it on F6 (cam_key_init)
static volatile u64 g_po_t; // 0.9.72: last DualSense report MT6 could write the wheel's buttons into
// 3 = radio menu action: a tap if the Radio button is held, else hold D-pad left (open the radio menu), tap the button, let go
static const char *GA_KEY[GA_COUNT] = {"handbrake", "horn", "lookback", "camera", "lookleft", "lookright", "exit", "phone", "vehmenu", "radar", "charswitch", "pause", "duck", "melee", "driveby", "ind_left", "ind_right", "lights", "radio", "radio_prev", "radio_next", "radio_off", "cam_up", "cam_down", "cam_left", "cam_right"};
static const char *GA_VI[GA_COUNT] = {"Phanh tay", "Còi", "Nhìn sau", "Đổi góc camera", "Nhìn trái", "Nhìn phải", "Xuống xe", "Điện thoại", "Menu xe (đèn, radio...)", "Bản đồ / radar", "Đổi nhân vật", "Tạm dừng", "Cúi / tự lái", "Đập kính / đánh", "Bắn từ xe", "Xi nhan trái", "Xi nhan phải", "Đèn pha / đèn xa", "Radio (giữ = chọn đài)", "Radio: đài trước", "Radio: đài sau", "Radio: tắt", "Camera: xoay lên (D-pad)", "Camera: xoay xuống (D-pad)", "Camera: xoay trái (D-pad)", "Camera: xoay phải (D-pad)"};
static const char *GA_EN[GA_COUNT] = {"Handbrake", "Horn", "Look back", "Change camera", "Look left", "Look right", "Exit vehicle", "Phone", "Vehicle menu (lights, radio...)", "Map / radar", "Character switch", "Pause", "Duck / autodrive", "Smash / melee", "Drive-by", "Indicator left", "Indicator right", "Headlights / high beam", "Radio (hold = station menu)", "Radio: previous station", "Radio: next station", "Radio: off", "Camera: turn up (D-pad)", "Camera: turn down (D-pad)", "Camera: turn left (D-pad)", "Camera: turn right (D-pad)"};
typedef struct { int type; int code; } Bind; // type 0 none, 1 keyboard VK, 2 wheel button (dev*128+btn)

typedef struct {
    int enabled, mode;
    float up_lo, up_hi, dn_lo, dn_hi; int shift_delay_ms;
    int overrev_block; float overrev;
    int use_clutch_pedal, clutch_smooth; float clutch_point;
    int wheel_pad, xinput_slot; float steer_gain, steer_dead;
    int ax_steer, ax_throttle, ax_brake, ax_clutch, inv_throttle, inv_brake, inv_clutch;
    int ffb; float ffb_spring, ffb_damper;
    int hud, probe, log, lang, auto_src, src_notify, auto_rec, auto_lookback, direct_steer;
    Bind bind[CL_COUNT][B_COUNT];
    // v0.2: MT-style wheel setup + FFB
    int inv_steer, wheel_range, soft_lock, wheel_cal, hud_wheel;
    int thr_rest, thr_full, brk_rest, brk_full, clu_rest, clu_full;
    float ffb_gain, sat, damp_max, damp_min, damp_speed, detail, collision; int detail_lim, adf;
    // HUD (like MT's HUD options)
    int hud_gear, hud_mode, hud_speed, hud_rpm;
    int steer_min, steer_max, steer_center, ffb_invert;
    float steer_adz, pedal_adz;
    int gbind[GA_COUNT]; // wheel button code + 1 (0 = none)
    float gear_x, gear_y, mode_x, mode_y, spd_x, spd_y, rpm_x, rpm_y, rpm_w, rpm_h, rpm_red, wheel_x, wheel_y;
    // MT 5.9 force feedback model (FFBv3) - names and defaults follow MT's [FORCE_FEEDBACK_V3]
    int ffb_model;      // 1 = MT 5.9 (v3), 0 = MT 5.x slip-angle model
    float v3_sat, v3_latacc, v3_maxnm, v3_us_end, v3_us_min, v3_susp, v3_nl_low, v3_nl_mid, v3_nl_up;
    int v3_scrub, v3_rack;
    float v3_scrub_k, v3_scrub_brk, v3_scrub_relax, v3_scrub_full, v3_scrub_zero;
    float v3_loose_sat, v3_loose_us_end, v3_surface;
    float v3_rack_nm, v3_rack_thr, v3_rack_full, v3_visc_k, v3_visc_max, v3_coll, v3_coll_amin, v3_jlog_min, v3_jlog_max;
    float steer_boost; // lead the game's steering smoothing (0 = off)
    float comp_max;  // 1:1 steering: most extra steering MT6 may ask for at speed (x)
    float slip_opt, resp_curve; // MT: front tyre optimum slip angle (deg) + FFB response curve
    // MT driving assists / shifting options (defaults = MT's VehicleConfig.h)
    int abs_on, tcs_on, lc_on, cc_on, sl_on, up_cut, dn_blip, hshifter;
    float abs_slip, tcs_min, tcs_max, lc_rpm, lc_slip_min, lc_slip_max, cc_acc, sl_speed;
    int rev_ikt; // 0 = brake reverses like the stock game (default), 1 = ikt's MT: select R
    // HUD 0.9.33: every element placed / sized on its own
    float wheel_size, ped_x, ped_y, ped_size, ind_x, ind_y; int wheel_mark, wheel_degs, hud_ped, hud_ind;
    // 0.9.59: like MT V2 on V (PostOptSlipMin / PostOptSlipRatio / Gamma)
    float post_min, post_ratio, sat_gamma;
    float steer_keep; // 0.9.62: share of the game's speed steering reduction kept (0 = pure 1:1)
    float park_load; // 0.9.64: parked rim weight follows the real front-axle load (0 = off)
    int stall_on, soft_clip, cabin_wheel; float ffb_abs, ffb_mech, calm, heft, kerb_feel, surf_feel, wet_feel;
    float ffb_min, st_boost, st_soft, st_fast, st_fast_at, st_ratio, st_dz, shift_kick, hum, spin_feel, thump, rear_feel, crest, cyl_f; float x_damp, x_stop, x_air, x_csp, x_lock, x_awd, x_vib; // 0.9.81; 0.9.79 // heft = 0.9.76 planted feel while rolling; calm = 0.9.75 straight-line calm; 0.9.66: engine stall (ikt MT), FFB soft clip, ABS/lock-up judder, engine shudder
} Cfg;

static Cfg C = {
    1, MODE_MANUAL,
    0.60f, 0.92f, 0.30f, 0.55f, 600,
    1, 1.15f,
    0, 0, 0.5f,
    0, 0, 2.5f, 0.02f,
    0, 1, 2, 3, 0, 0, 0,
    1, 45.0f, 20.0f,
    1, 0, 0, 0, 1, 0, 0, 1, 1,
    {{{1, VK_OEM_6}, {1, VK_OEM_4}, {0, 0}, {0, 0}, {0, 0}}},
    0, 900, 720, 0, 1,
    0, 0, 0, 0, 0, 0,
    100.0f, 1.0f, 100.0f, 40.0f, 6.4f, 4.0f, 2.5f, 5000, 0, // MT defaults (ScriptSettings.hpp)
    1, 1, 1, 1,
    0, 0, 0, 0,
    0.25f, 0.25f,
    {0}, // wheel buttons -> game controls: assigned in the menu
    0.92f, 0.86f, 0.95f, 0.86f, 0.86f, 0.86f, 0.78f, 0.90f, 0.18f, 0.012f, 0.85f, 0.80f, 0.70f,
    0, 1.7f, 12.0f, 3.9f, 1.5f, 0.4f, 1.0f, 0.7f, 1.0f, 0.0f,
    1, 1,
    0.5f, 1.0f, 0.25f, 0.1f, 2.0f,
    1.0f, 2.25f, 1.0f,
    0.2f, 5.0f, 60.0f, 0.005f, 0.1f, 1.0f, 75.0f, 3.3f, 5.3f,
    0.0f, // steer_boost off
    1.5f,
    4.5f, 1.0f,
    0, 0, 0, 0, 0, 1, 1, 0,
    0.8f, 1.2f, 1.4f, 0.625f, 1.0f, 2.0f, 4.0f, 130.0f,
};

#define L(vi, en) (C.lang ? (en) : (vi))
static char g_dir[MAX_PATH], g_ini[MAX_PATH], g_logpath[MAX_PATH];
static char g_dir_override[MAX_PATH]; static int g_host_kero; static const char *g_menu_path = "F8 > Plugins > MTVI"; // 0.9.57: Kerosene host
static bool mt6_claim(const char *host);

// ---------------- log ----------------
static CRITICAL_SECTION g_logcs;
static void mlog(const char *fmt, ...) {
    char buf[1024]; va_list a; va_start(a, fmt); vsnprintf(buf, sizeof buf, fmt, a); va_end(a);
    EnterCriticalSection(&g_logcs);
    FILE *f = fopen(g_logpath, "a");
    if (f) { SYSTEMTIME t; GetLocalTime(&t); fprintf(f, "[%02d:%02d:%02d.%03d] %s\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, buf); fclose(f); }
    LeaveCriticalSection(&g_logcs);
    if (G) G->log(0, buf);
}

static u64 now_ms(void) { return GetTickCount64(); }
static int g_cfg_dirty;
static volatile float g_sh_own, g_tq_share = -1, g_rt[16]; static volatile int g_rt_0; static int g_sla, g_sla_auto = 1; static float sla_now(void) { float o = g_sh_own; return g_sla_auto && o > 0 ? o : g_sla / 100.0f; } static float g_rev_hold = 2.0f; static int g_hb_tog = 1; static volatile int g_hb_on; static bool g_driving_now; static bool dash_shown(void); static volatile int g_ui_open, g_ui_key = VK_END; static int g_port, g_port_ini, g_vpad_mode = -1, g_pad_mute = 1, g_preset; static volatile int g_wheel_id; static char g_wname_raw[128]; // 0.9.79
static volatile int g_tune_on; static volatile float g_tune_s; static unsigned g_tune_b[100], g_tune_n; static volatile float g_hand; // auto-tune; force on the rim now, -1..1
static int g_chan_on = 1;                       // feed the car's own STEERING / THROTTLE / BRAKE control channels
static volatile float g_chan_steer;             // what MT6 wants on the STEERING channel (wheel, linear)
static int g_nopad = 0;               // wheel drives the car directly (no virtual pad), like MT on V
static volatile float g_dthr, g_dbrk;  // raw pedals for the direct write
// 0.9.36: pedals straight into the car's THROTTLE/BRAKE channels (ikt's SetControlNormal on V), with the stock game's
// brake-to-reverse rule rebuilt from mt6_rev.csv (0.9.35 recording of the game's own channels while driving a pad):
//  forward: THROTTLE = gas, BRAKE = brake. Stopped (<0.3 m/s) with the brake held: BRAKE drops to 0 and ~220 ms later
//  the game reverses: THROTTLE = -brake, BRAKE = 0. Reversing + gas: the gas brakes (BRAKE = gas) while it still rolls
//  back faster than ~0.5 m/s, then drives forward (THROTTLE = gas).
static float g_fov[4]; static int g_dpad_look = 1; static int g_chan_ped = 1; static int g_ped_adz_on = 1; static volatile float g_pout_thr, g_pout_brk; static volatile int g_pdir = 1;
static volatile int g_show_gear; static volatile float g_show_rpm, g_show_share;
static volatile bool g_vpad_always; static bool g_host_vodka; static volatile bool g_ps_found;
// 0.9.41: when the PC port does not take the virtual pad (seen on LarpCity 1.3.1 with a DualSense on at start-up: the
// game's own THROTTLE stays 0 while MT6 sends the trigger), MT6 falls back to the port's keyboard bindings for the wheel's
// game buttons, a W tap to wake the engine and mouse moves for the camera. Detected and cleared automatically.
static volatile int g_vpad_ignored; static u64 g_inj_until[256];
static int g_xi_hooked = 1; // 0.9.61: 0 when the layer reads pads without an XInput import MT6 can take (LMB / larp under Kerosene)
static volatile int g_siren_req; // 0.9.61: take Kerosene's police siren parts off the car you're in
// 0.9.95: Tequila gives the horn its own key and reads a quick right-stick click as "yell at people", so those two go to
// the game's own controls by name (ctl_tick, script fiber); the port's key only if the game refuses.
static bool g_teq; static volatile u64 g_nc_t[2]; static volatile int g_nc_ok[2]; // 0 horn, 1 look behind; ok: 0 not known, 1 taken, -1 refused
static void key_set(int vk, bool down) { static bool st[256]; if (vk <= 0 || vk > 255 || st[vk] == down) { if (down && vk > 0 && vk < 256) g_inj_until[vk] = GetTickCount64() + 400; return; }
    st[vk] = down; g_inj_until[vk] = GetTickCount64() + 400;
    INPUT ki = {0}; ki.type = INPUT_KEYBOARD; ki.ki.wVk = (WORD)vk; ki.ki.wScan = (WORD)MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
    ki.ki.dwFlags = KEYEVENTF_SCANCODE | (down ? 0 : KEYEVENTF_KEYUP) | ((vk >= VK_PRIOR && vk <= VK_DOWN) ? KEYEVENTF_EXTENDEDKEY : 0);
    SendInput(1, &ki, sizeof ki); }
static volatile float g_nl_dbg, g_cen_dbg; static int g_hon_logged; static volatile int g_fov_view; static int g_ind_ms[2] = {90, 300}; // 0.9.46: indicator tap length (third / first person)
static int g_no_assist = 1; static void assist_patch(bool want);
static int g_steer_write = 1; // write the steering straight into the car (like MT's patch on V)

// ---------------- ini ----------------
static void ini_wi(const char *k, int v) { char s[32]; snprintf(s, sizeof s, "%d", v); WritePrivateProfileStringA("mt6", k, s, g_ini); }
static void ini_wf(const char *k, float v) { char s[32]; snprintf(s, sizeof s, "%.3f", v); WritePrivateProfileStringA("mt6", k, s, g_ini); }
static int ini_ri(const char *k, int d) { return GetPrivateProfileIntA("mt6", k, d, g_ini); }
static float ini_rf(const char *k, float d) { char s[32]; GetPrivateProfileStringA("mt6", k, "", s, sizeof s, g_ini); return s[0] ? (float)atof(s) : d; }
static const char *ACT_NAME[B_COUNT] = {"up", "down", "mode", "clutch", "toggle", "cruise", "hR", "h1", "h2", "h3", "h4", "h5", "h6", "h7", "rev"};
static const char *CL_PREFIX[CL_COUNT] = {"kb_", "wh_", "pd_"};
static const char *ACT_VI[B_COUNT] = {"Lên số", "Xuống số", "Đổi chế độ Tự động/Sàn", "Côn (giữ)", "Bật/tắt MTVI", "Bật/tắt Cruise Control", "Cần số H: R (lùi)", "Cần số H: số 1", "Cần số H: số 2", "Cần số H: số 3", "Cần số H: số 4", "Cần số H: số 5", "Cần số H: số 6", "Cần số H: số 7", "Số lùi R / về D (kiểu ikt)"};
static const char *ACT_EN[B_COUNT] = {"Shift up", "Shift down", "Switch Auto/Manual", "Clutch (hold)", "Toggle MTVI", "Toggle Cruise Control", "H-shifter: R", "H-shifter: 1", "H-shifter: 2", "H-shifter: 3", "H-shifter: 4", "H-shifter: 5", "H-shifter: 6", "H-shifter: 7", "Reverse R / back to D (ikt style)"};
#define BIND_KEYS (C.lang ? ACT_EN : ACT_VI)

#define CFG_INT(X) X(enabled) X(mode) X(shift_delay_ms) X(overrev_block) X(use_clutch_pedal) X(clutch_smooth) \
    X(wheel_pad) X(xinput_slot) X(ax_steer) X(ax_throttle) X(ax_brake) X(ax_clutch) X(inv_throttle) X(inv_brake) \
    X(inv_clutch) X(ffb) X(hud) X(log) X(lang) X(auto_src) X(src_notify) X(auto_rec) X(auto_lookback) X(rev_ikt) X(wheel_mark) X(wheel_degs) X(hud_ped) X(hud_ind) X(direct_steer) X(inv_steer) X(wheel_range) X(soft_lock) X(wheel_cal) X(hud_wheel) \
    X(thr_rest) X(thr_full) X(brk_rest) X(brk_full) X(clu_rest) X(clu_full) X(detail_lim) X(adf) \
    X(hud_gear) X(hud_mode) X(hud_speed) X(hud_rpm) X(steer_min) X(steer_max) X(steer_center) X(ffb_invert) \
    X(stall_on) X(soft_clip) X(abs_on) X(tcs_on) X(lc_on) X(cc_on) X(sl_on) X(up_cut) X(dn_blip) X(hshifter) X(ffb_model) X(v3_scrub) X(v3_rack) X(cabin_wheel)
#define CFG_FLT(X) X(up_lo) X(up_hi) X(dn_lo) X(dn_hi) X(overrev) X(clutch_point) X(steer_gain) X(steer_dead) \
    X(ffb_spring) X(ffb_damper) X(ffb_gain) X(sat) X(damp_max) X(damp_min) X(damp_speed) X(detail) X(collision) \
    X(steer_adz) X(pedal_adz) X(gear_x) X(gear_y) X(mode_x) X(mode_y) X(spd_x) X(spd_y) X(rpm_x) X(rpm_y) X(rpm_w) X(rpm_h) X(rpm_red) X(wheel_x) X(wheel_y) X(wheel_size) X(ped_x) X(ped_y) X(ped_size) X(ind_x) X(ind_y) X(slip_opt) X(resp_curve) X(comp_max) X(steer_boost) \
    X(v3_sat) X(v3_latacc) X(v3_maxnm) X(v3_us_end) X(v3_us_min) X(v3_susp) X(v3_nl_low) X(v3_nl_mid) X(v3_nl_up) \
    X(v3_scrub_k) X(v3_scrub_brk) X(v3_scrub_relax) X(v3_scrub_full) X(v3_scrub_zero) X(v3_rack_nm) X(v3_rack_thr) X(v3_rack_full) \
    X(v3_visc_k) X(v3_visc_max) X(v3_coll) X(v3_coll_amin) X(v3_jlog_min) X(v3_jlog_max) X(v3_loose_sat) X(v3_loose_us_end) X(v3_surface) \
    X(abs_slip) X(tcs_min) X(tcs_max) X(lc_rpm) X(lc_slip_min) X(lc_slip_max) X(cc_acc) X(sl_speed) X(post_min) X(post_ratio) X(sat_gamma) X(steer_keep) X(park_load) X(ffb_abs) X(ffb_mech) X(calm) X(heft) X(kerb_feel) X(surf_feel) X(wet_feel) \
    X(ffb_min) X(st_boost) X(st_soft) X(st_fast) X(st_fast_at) X(st_ratio) X(st_dz) X(shift_kick) X(hum) X(spin_feel) X(thump) X(rear_feel) X(crest) X(cyl_f) X(x_damp) X(x_stop) X(x_air) X(x_csp) X(x_lock) X(x_awd) X(x_vib)

static void cfg_save(void) {
#define W_I(n) ini_wi(#n, C.n);
#define W_F(n) ini_wf(#n, C.n);
    CFG_INT(W_I) CFG_FLT(W_F)
    for (int c = 0; c < CL_COUNT; c++) for (int i = 0; i < B_COUNT; i++) { char k[32]; snprintf(k, sizeof k, "%s%s", CL_PREFIX[c], ACT_NAME[i]); ini_wi(k, C.bind[c][i].type * 100000 + C.bind[c][i].code); }
    for (int i = 0; i < GA_COUNT; i++) { char k[32]; snprintf(k, sizeof k, "ga_%s", GA_KEY[i]); ini_wi(k, C.gbind[i]); }
}
static Cfg C0; // built-in defaults (copied before the ini is read)
static void cfg_load(void) {
    if (C.post_ratio == 0) { C.post_min = 0.5f; C.post_ratio = 1.5f; C.sat_gamma = 1.0f; } // 0.9.59 defaults = MT V2 on V
    C0 = C; bool fresh_ini = ini_ri("v097", 0) == 0 && ini_ri("v0931", 0) == 0;
    if (ini_ri("auto_src", -1) == -1) C.wheel_pad = 1; // v0.1.2: wheel allowed by default once auto switching exists
#define R_I(n) C.n = ini_ri(#n, C.n);
#define R_F(n) C.n = ini_rf(#n, C.n);
    if (ini_ri("lang", -1) == -1) C.lang = 1; // fresh install: English menu (Vietnamese under Misc > Language)
    { int wp = C.wheel_pad; CFG_INT(R_I) CFG_FLT(R_F) if (ini_ri("auto_src", -1) == -1) { C.wheel_pad = wp; C.auto_src = 1; } }
    if ((C.slip_opt > 3.49f && C.slip_opt < 3.51f) || (C.slip_opt > 5.99f && C.slip_opt < 6.01f)) C.slip_opt = 4.5f; // 0.6/0.7 default was too stiff (wheel shook on straights)
    g_chan_on = ini_ri("veh_chan", 1); g_chan_steer_on = ini_ri("chan_steer", 0);
    g_steer_write = ini_ri("steer_write", 1); g_no_assist = ini_ri("no_game_assist", 1); g_nopad = ini_ri("no_vpad", 0); g_chan_ped = ini_ri("chan_pedals", 1); g_ped_adz_on = ini_ri("chan_pedal_adz", 1); g_dpad_look = ini_ri("dpad_look", 1); g_fov[0] = ini_rf("fov_tp_foot", 0); g_fov[1] = ini_rf("fov_tp_veh", 0); g_fov[2] = ini_rf("fov_fp_foot", 0); g_fov[3] = ini_rf("fov_fp_veh", 0);
    if (ini_ri("v0924", 0) == 0) { g_chan_steer_on = 1; ini_wi("chan_steer", 1); ini_wi("v0924", 1); } // closed-loop 1:1 steering
    // 0.9.24 log: the front wheel angle followed the rim (virtual pad) whatever MT6 wrote into the STEERING channel (channel
    // x0.3 -> same wheel angle). That channel feeds the game's turning assist, not the wheels: feeding it more (0.9.22) pulled
    // the car into the turn, less (0.9.24) made it plough straight on. Leave it to the game.
    if (ini_ri("v0925", 0) == 0) { g_chan_steer_on = 0; ini_wi("chan_steer", 0); ini_wi("v0925", 1); }
    // 0.9.25's conclusion was wrong: the wheel angle it measured was MT6's own write (+0xd94). steerfind proved the
    // STEERING channel is the car's real steering input -> on again, now 1:1 like ikt
    if (ini_ri("v0963", 0) == 0) { ini_wi("loadfind", 1); ini_wi("v0963", 1); } // 0.9.63: one wheel-load recording on the next drive
    if (ini_ri("v0969", 0) == 0) { C.v3_scrub_k = 0.6f; C.v3_scrub_brk = 1.2f; C.park_load = 0.25f; ini_wi("v0969", 1); g_cfg_dirty = 1; } // 0.9.69: parked rim was a wall (1.85 Nm/deg, 3 Nm = 77% of an R3) - power steering feel, near MT defaults (0.5 / 1.0)
    if (ini_ri("v0970", 0) == 0) { C.v3_scrub_k = 1.0f; C.v3_scrub_brk = 1.9f; ini_wi("v0970", 1); g_cfg_dirty = 1; } // 0.9.70: user sat in a real VinFast (manual, engine on): parked rim firmer than 0.6/1.2 - middle of 1.85/3.0 (a wall) and 0.6/1.2 (too light)
    if (ini_ri("v0966", 0) == 0) { C.stall_on = C.use_clutch_pedal ? 1 : 0; C.soft_clip = 1; C.ffb_abs = 0.6f; C.ffb_mech = 0.6f; ini_wi("v0966", 1); g_cfg_dirty = 1; } // 0.9.66: ideas from WheelFFB, own code
    if (ini_ri("v0964", 0) == 0) { C.park_load = 0.25f; ini_wi("loadfind", 0); ini_wi("v0964", 1); g_cfg_dirty = 1; } // 0.9.64: real wheel loads in the FFB
    if (ini_ri("v0975", 0) == 0) { C.calm = 1.0f; ini_wi("v0975", 1); g_cfg_dirty = 1; } // 0.9.75: straight-line calm
    if (ini_ri("v0976", 0) == 0) { C.heft = 0.5f; ini_wi("v0976", 1); g_cfg_dirty = 1; } // 0.9.76: planted feel
    if (ini_ri("v0977", 0) == 0) { if (C.heft > 0.45f && C.heft < 0.55f) C.heft = 1.0f; ini_wi("v0977", 1); g_cfg_dirty = 1; } // 0.9.77: a value the player set himself stays
    if (ini_ri("v0978", 0) == 0) { C.cabin_wheel = 1; C.kerb_feel = C.surf_feel = C.wet_feel = 1.0f; ini_wi("v0978", 1); g_cfg_dirty = 1; } // 0.9.78: ideas from Wheel Bridge
    if (ini_ri("v0962", 0) == 0) { C.slip_opt = 5.5f; C.post_min = 0.4f; C.steer_keep = 0.25f; ini_wi("v0962", 1); g_cfg_dirty = 1; } // 0.9.62: the rim lightens again near the grip limit; a little of the game's speed steering kept
    if (ini_ri("v0960", 0) == 0) { C.sat_gamma = 1.0f; ini_wi("v0960", 1); g_cfg_dirty = 1; } // 0.9.60: gamma off - at ~30 fps it made the wheel weave at speed
    if (ini_ri("v0959", 0) == 0) { if (C.slip_opt < 7.5f) C.slip_opt = 7.5f; ini_wi("v0959", 1); g_cfg_dirty = 1; } // 0.9.59: MT V2's SlipOptMin 7.5 (4.5 made the force fade early in corners)
    if (ini_ri("v0933", 0) == 0) { hud_new_fields(); g_cfg_dirty = 1; ini_wi("v0933", 1); } // keeps the user's own positions
    if (ini_ri("v0931", 0) == 0) { C.ffb_model = 1; C.v3_sat = 1.7f; C.v3_latacc = 12.0f; C.v3_scrub = 0; g_cfg_dirty = 1; ini_wi("v0931", 1); }
    if (ini_ri("v0930", 0) == 0) { g_steer_write = 0; ini_wi("steer_write", 0); ini_wi("v0930", 1); }
    if (ini_ri("v0929", 0) == 0) { g_chan_steer_on = 1; ini_wi("chan_steer", 1); ini_wi("v0929", 1); }
    if (ini_ri("v0922", 0) == 0) { C.auto_rec = 0; g_cfg_dirty = 1; ini_wi("v0922", 1); } // enough driving data recorded
    if (ini_ri("v0916", 0) == 0) { g_nopad = 0; ini_wi("no_vpad", 0); ini_wi("v0916", 1); } // pedals need game controls (engine start etc.)
    if (ini_ri("v0913", 0) == 0) { g_steer_write = 1; ini_wi("steer_write", 1); ini_wi("v0913", 1); } // new direct method (front wheel angles): try it on once
    if (ini_ri("v0946", 0) == 0) { C.v3_susp = 0.0f; ini_wi("v0946", 1); g_cfg_dirty = 1; } // 0.9.46: old suspension effect off like MT 5.9 (rim shook after a rock)
    g_ind_ms[0] = ini_ri("ind_tap_tp", 90); g_ind_ms[1] = ini_ri("ind_tap_fp", 90);
    if (ini_ri("v0951", 0) == 0) { C.v3_scrub = 1; if (C.v3_scrub_brk < 1.0f) C.v3_scrub_brk = 1.0f; ini_wi("v0951", 1); g_cfg_dirty = 1; } // 0.9.51: tyre scrub on by default (ikt's MT 5.9 has it on); the user's own stiffness/breakaway kept
    if (ini_ri("v0955", 0) == 0) { ini_wi("steerfind", 0); ini_wi("no_game_assist", 1); ini_wi("v0955", 1); } // 0.9.55: research off, counter-steer off
    if (ini_ri("v0954", 0) == 0) { g_steer_write = 1; ini_wi("steer_write", 1); C.direct_steer = 1; ini_wi("v0954", 1); g_cfg_dirty = 1; } // 0.9.54: direct steering like ikt's MT on V - the game's own steering stage (smoothing + its counter-steer) drove the left-right swing at speed (log 13/12 21:30, also on 0.9.31)
    if (ini_ri("v0953", 0) == 0) { g_chan_ped = 0; ini_wi("chan_pedals", 0); if (C.v3_nl_low < 0.05f) C.v3_nl_low = 0.7f; ini_wi("v0953", 1); g_cfg_dirty = 1; } // 0.9.53: 0.9.31 driving feel - gas/brake via the virtual pad again
    if (ini_ri("v0948", 0) == 0) { g_ind_ms[1] = 90; ini_wi("ind_tap_fp", 90); ini_wi("v0948", 1); } // 0.9.48: first-person 300ms opened radio/char wheel - back to 90ms like third person
    if (ini_ri("v099", 0) == 0) { // 0.9.9: damper / detail back to the MT (GTA V) values
        if (C.damp_max > 179.0f && C.damp_max < 181.0f) C.damp_max = 100.0f;
        if (C.damp_min > 49.0f && C.damp_min < 51.0f) C.damp_min = 40.0f;
        if (C.detail > 4.9f && C.detail < 5.1f) C.detail = 4.0f;
        ini_wi("v099", 1); g_cfg_dirty = 1; }
    if (ini_ri("v098", 0) == 0) { C.steer_boost = 0; ini_wi("v098", 1); g_cfg_dirty = 1; } // 0.9.8: steering lead off (caused the shaking)
    if (ini_ri("v097", 0) == 0) { C.ffb_model = 0; ini_wi("v097", 1); g_cfg_dirty = 1; } // 0.9.7: back to the MT 5.x model by default
    if (ini_ri("v096", 0) == 0) { // 0.9.2's change never reached the ini when those keys were missing: apply and save
        if (C.v3_sat > 1.69f && C.v3_sat < 1.71f) C.v3_sat = 1.3f;
        ini_wi("v096", 1); ini_wi("v092", 1); g_cfg_dirty = 1; }
    if (ini_ri("v092", 0) == 0) { // 0.9.2: lighter main force, stronger lead for the first-person hands
        if (C.v3_sat > 1.69f && C.v3_sat < 1.71f) C.v3_sat = 1.3f;
        ini_wi("v092", 1); }
    static const char *OLD[4] = {"bind_up", "bind_down", "bind_mode", "bind_clutch"};
    for (int i = 0; i < 4; i++) { // migrate v0.1 single bindings
        int v = ini_ri(OLD[i], -1); if (v < 0) continue;
        int ty = v / 100000, code = v % 100000;
        if (ty == 1) { C.bind[CL_KEY][i].type = 1; C.bind[CL_KEY][i].code = code; }
        if (ty == 2) { C.bind[CL_WHEEL][i].type = 2; C.bind[CL_WHEEL][i].code = code; }
        WritePrivateProfileStringA("mt6", OLD[i], NULL, g_ini);
    }
    for (int c = 0; c < CL_COUNT; c++) for (int i = 0; i < B_COUNT; i++) {
        char k[32]; snprintf(k, sizeof k, "%s%s", CL_PREFIX[c], ACT_NAME[i]);
        int v = ini_ri(k, C.bind[c][i].type * 100000 + C.bind[c][i].code);
        C.bind[c][i].type = v / 100000; C.bind[c][i].code = v % 100000;
    }
    for (int i = 0; i < GA_COUNT; i++) { char k[32]; snprintf(k, sizeof k, "ga_%s", GA_KEY[i]); C.gbind[i] = ini_ri(k, C.gbind[i]); }
    if (fresh_ini) { C.ffb_model = 1; C.v3_sat = 1.7f; C.slip_opt = 5.5f; g_cfg_dirty = 1; } // a first install ran every old migration in the wrong order and ended on the old force model
    C.probe = 0;
}

// ---------------- wheel (DirectInput) ----------------
#define MAXDEV 4
static IDirectInput8W *g_di;
static struct { IDirectInputDevice8W *dev; bool ffb, wheel, based; WCHAR name[128]; DIJOYSTATE2 st; bool ok; long base[8]; IDirectInputEffect *spring, *damper; } g_dev[MAXDEV];
static int g_ndev;
static HWND g_hwnd;

typedef struct {
    float steer, throttle, brake, clutch;  // normalized
    unsigned short pad_btn; float look_x, look_y;
    bool btn[B_COUNT];
    bool active;
} Input;
static volatile Input g_in;
static volatile u64 g_player, g_player_seen;
static SRWLOCK g_dtlock = SRWLOCK_INIT;
// player position from Menyoo (tick thread) - the car whose physics body sits there is the player's car
static volatile float g_ppos[3]; static volatile u64 g_ppos_t;
// physics state of the player's car, copied in the physics thread (drivetrain context, see SPEC notes):
//  +0x170 linear velocity (world), +0x180 angular velocity (z = yaw rate), +0x190 right, +0x1a0 forward, +0x1b0 up, +0x1c0 position
//  wheel object: +0x14 rotation speed (rad/s), +0xb94 ground speed (m/s), +0xd94 steering angle (rad, front wheels)
typedef struct { float vel[3], ang[3], right[3], fwd[3], up[3], pos[3]; float steer_l, steer_r; float wspeed[4], comp[4], rot[4], drive[4], flat[4]; int nw; u64 t; double ts; u8 mat[4]; float load[4]; int nreal; float depth[4]; u16 m16[4]; u8 off[4]; } Phys;
//  wheel object +0x80: suspension compression (m)
static Phys g_phys; static volatile u64 g_pos_ident_t; static volatile int g_lookback;
// ---- MT driving assists state ----
static volatile int g_abs_act, g_tcs_act, g_lc_state, g_cc_act, g_cc_msg, g_sl_act; static volatile float g_cc_speed;
static volatile int g_lockf, g_stalled, g_stall_req, g_stall_kick; static volatile float g_stall_prog; static volatile u64 g_crank_until, g_stall_t; // 0.9.66
static volatile int g_shift_dir; static volatile u64 g_shift_t; static volatile int g_a_gear; static volatile float g_a_share;
static volatile int g_h_req = -2; static volatile float g_game_dz = 0.232f, g_pad_sent; static volatile int g_dz_n; static volatile int g_pad_ovr; static volatile float g_pad_thr, g_pad_brk, g_xlt;            // H-shifter: -2 nothing pressed (neutral), -1 R, 1..7
static float g_wr[4] = {0.34f, 0.34f, 0.34f, 0.34f}; // learned wheel radius (m)
static float mapf(float x, float x0, float x1, float y0, float y1);
static float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
// a port of MT's DrivingAssists / CruiseControl / SpeedLimiter / LaunchControl, acting on the driver's pedals (0..1)
static void assists(float *thr, float *brk, float *clu, bool cc_edge, bool in_car) {
    static int lc; static float cc_thr, sl_thr, last_vf, acc; static u64 last_t;
    g_abs_act = g_tcs_act = g_sl_act = 0;
    if (in_car && !C.enabled && g_stalled) { g_stalled = 0; g_stall_req = 2; } // 0.9.66: never leave the engine dead with MT6 off
    if (!in_car || !C.enabled) { lc = 0; g_lc_state = 0; if (g_cc_act) { g_cc_act = 0; } return; }
    Phys ph; AcquireSRWLockShared(&g_dtlock); ph = g_phys; ReleaseSRWLockShared(&g_dtlock);
    u64 t = GetTickCount64();
    bool ok = t - ph.t < 300;
    float vf = ok ? ph.vel[0] * ph.fwd[0] + ph.vel[1] * ph.fwd[1] + ph.vel[2] * ph.fwd[2] : 0;
    float spd = ok ? sqrtf(ph.vel[0] * ph.vel[0] + ph.vel[1] * ph.vel[1] + ph.vel[2] * ph.vel[2]) : 0;
    if (ok && ph.t != last_t) { float dt = (ph.t - last_t) / 1000.0f; if (dt > 0.005f && dt < 0.2f) acc = acc * 0.8f + (vf - last_vf) / dt * 0.2f; last_vf = vf; last_t = ph.t; }
    const float dtf = 0.004f;
    bool shifting = t - g_shift_t < 300;
    // wheel slip: tyre surface speed / ground speed (MT LinearSlipRatio)
    float slip[4] = {1, 1, 1, 1}, excess[4] = {0};
    int nw = ok ? ph.nw : 0;
    for (int i = 0; i < nw; i++) {
        float gs = ph.wspeed[i], ro = ph.rot[i];
        if (fabsf(gs) > 3 && *thr < 0.05f && *brk < 0.05f && fabsf(ro) > 1) { float r = gs / ro; if (r > 0.15f && r < 0.8f) g_wr[i] = g_wr[i] * 0.99f + r * 0.01f; }
        float ty = ro * g_wr[i];
        slip[i] = fabsf(gs) > 0.5f ? ty / gs : (fabsf(ty) > 1.0f ? 2.0f : 1.0f);
        excess[i] = fabsf(ty) - fabsf(gs);
    }
    static float dmax[4]; bool driven[4] = {0}; // which wheels the engine drives (learned from the tyre forces)
    for (int i = 0; i < nw; i++) { float dv = fabsf(ph.drive[i]); dmax[i] = dmax[i] * 0.9995f; if (*thr > 0.2f && dv > dmax[i]) dmax[i] = dv; }
    { float top = 0; for (int i = 0; i < nw; i++) if (dmax[i] > top) top = dmax[i]; for (int i = 0; i < nw; i++) driven[i] = top > 300 && dmax[i] > top * 0.4f; }
    // --- cruise control (MT CruiseControl::Update) ---
    if (cc_edge) {
        if (!C.cc_on) g_cc_msg = 3;
        else if (g_cc_act) { g_cc_act = 0; g_cc_msg = 2; }
        else if (vf > 3.0f) { g_cc_act = 1; g_cc_speed = vf; cc_thr = 0; g_cc_msg = 1; }
    }
    if (g_cc_act && (*brk > 0.1f || *clu > 0.5f || vf < 1.0f || !C.cc_on)) { g_cc_act = 0; g_cc_msg = 2; }
    if (g_cc_act) {
        float ta = clampf((g_cc_speed - vf) * 0.4f, -C.cc_acc, C.cc_acc);
        if (!shifting) cc_thr = clampf(cc_thr + (ta - acc) * dtf, 0, 1);
        *thr = clampf(*thr + cc_thr, 0, 1);
    }
    // --- speed limiter (MT SpeedLimiter::Update) ---
    if (C.sl_on) {
        float tgt = C.sl_speed / 3.6f;
        if (vf > tgt - 5.0f / 3.6f && *thr > sl_thr) {
            sl_thr = clampf(sl_thr + ((tgt - vf) - acc) * dtf, -1, 1);
            float nt = clampf(*thr + sl_thr, 0, 1); if (nt < *thr) { *thr = nt; g_sl_act = 1; }
        } else sl_thr = 0;
    }
    // --- launch control (MT LaunchControl::Update) ---
    if (C.lc_on && g_a_gear == 1 && ok) {
        switch (lc) {
        case 0: if (spd < 0.1f && *brk > 0.1f) lc = 1; break;
        case 1: if ((*brk <= 0.01f && *thr <= 0.01f) || spd > 0.1f) lc = 0; else if (*brk > 0.1f && *thr > 0.1f) lc = 2; break;
        case 2:
            if (*brk <= 0.01f && *thr <= 0.01f) lc = 0;
            else if (spd > 2.5f || *brk <= 0.1f) lc = 3;
            else { *brk = 0; *clu = 1; if (g_a_share > C.lc_rpm) *thr = 0; }
            break;
        case 3:
            if ((*brk <= 0.01f && *thr <= 0.01f) || spd > 30.0f) lc = 0;
            else { float ex = 0; for (int i = 0; i < nw; i++) if (driven[i] && excess[i] > ex) ex = excess[i];
                   if (ex > C.lc_slip_min) { *thr *= clampf(mapf(ex, C.lc_slip_min, C.lc_slip_max, 1, 0), 0, 1); g_tcs_act = 1; } }
            break;
        }
    } else lc = 0;
    g_lc_state = lc;
    // --- ABS (MT GetABS: a wheel locks while braking -> release) ---
    if (C.abs_on && *brk > 0.05f) {
        bool locked = false;
        for (int i = 0; i < nw; i++) if (fabsf(ph.wspeed[i]) > 2.0f && slip[i] < C.abs_slip && ph.comp[i] > 0) locked = true;
        if (locked) { *brk *= 0.25f; g_abs_act = 1; }
    }
    { int lk = 0; if (*brk > 0.3f) for (int i = 0; i < nw && i < 2; i++) if (fabsf(ph.wspeed[i]) > 4.0f && slip[i] < C.abs_slip && ph.comp[i] > 0) lk = 1; g_lockf = lk; }
    // --- 0.9.66: engine stall, as ikt's MT functionEngStall (StallingRPM 0.09, StallingRate 3.75, StallingSlip 0.40).
    // The clutch is let out in gear while the wheels turn too slowly for the engine -> it stalls (engine off, no auto start).
    // Restart: clutch down (or neutral) + throttle, like turning the key. Push start: roll above the stall speed, clutch out.
    {
        static u64 car, lt; static float vmax[16]; static int hold_n;
        if (car != g_player) { car = g_player; memset(vmax, 0, sizeof vmax); g_stall_prog = 0; g_stalled = 0; }
        u64 tn = now_ms(); float dt = lt ? (tn - lt) / 1000.0f : 0; lt = tn; if (dt > 0.1f) dt = 0.1f;
        int gr = g_a_gear; float share = g_a_share, v = fabsf(vf);
        float eng = clampf(1.0f - *clu / (C.clutch_point > 0.05f ? C.clutch_point : 0.5f), 0, 1);   // 1 = clutch fully out
        // learn this gear's top speed (speed / rev share), only while the clutch is out and the revs are well off idle
        if (gr >= 1 && gr < 16 && eng > 0.95f && share > 0.5f && share < 1.05f && v > 3.0f) { float vm = v / share; vmax[gr] = vmax[gr] > 0 ? vmax[gr] + (vm - vmax[gr]) * 0.02f : vm; }
        float minS = (gr >= 1 && gr < 16 && vmax[gr] > 0) ? 0.07f * vmax[gr] : 0;   // ikt 0.09 of the rev range with GTA V's 0.2 idle; GTA VI idles at 0.12 of the redline
        bool can = C.stall_on && C.enabled && C.mode == MODE_MANUAL && in_car && ok;
        if (!can) { g_stall_prog = 0; if (g_stalled && in_car && ok) { g_stalled = 0; g_stall_req = 2; mlog("stall: option/mode changed - engine back on"); } }
        else if (!g_stalled) {
            if (minS > 0.2f && eng > 0 && share > 0.05f && share < 0.16f && v < minS) {
                float sd = clampf((minS - v) / minS, 0, 1), fr = clampf(mapf(eng, 0.40f, 1.0f, 0, 1), 0, 1);
                g_stall_prog += fr * sd * 3.75f * dt;
            } else if (g_stall_prog > 0) g_stall_prog -= 3.75f * dt;
            if (g_stall_prog < 0) g_stall_prog = 0;
            if (g_stall_prog > 1.0f) { g_stall_prog = 0; g_stalled = 1; g_stall_t = tn; g_stall_req = 1; g_stall_kick = 1; mlog("stall: gear %d speed %.1f m/s below %.1f (top in gear %.1f) - engine stalled", gr, v, minS, vmax[gr]); }
        } else {
            bool clutch_in = eng < 0.05f || gr == 0;
            if (clutch_in && *thr > 0.5f) hold_n++; else hold_n = 0;
            if (hold_n == 1 && tn - g_stall_t > 800) { g_stalled = 0; g_stall_req = 2; g_crank_until = tn + 450; mlog("stall: restart (clutch in + throttle)"); }
            else if (minS > 0.2f && v > minS * 1.2f && eng > 0.6f && gr >= 1) { g_stalled = 0; g_stall_req = 2; g_crank_until = tn + 250; mlog("stall: push start at %.1f m/s", v); }
            *thr = 0;  // engine off: no drive
        }
    }
    // --- TCS, throttle mode (MT GetTCS: a driven wheel spins faster than the ground) ---
    if (C.tcs_on && *thr > 0.05f && lc != 3) {
        float mx = 0;
        for (int i = 0; i < nw; i++) if (driven[i] && ph.comp[i] > 0 && slip[i] > mx) mx = slip[i];
        if (mx > C.tcs_min) { *thr *= clampf(mapf(mx, C.tcs_min, C.tcs_max, 1, 0), 0, 1); g_tcs_act = 1; }
    }
    // --- shift options (MT ShiftOptions: cut throttle on upshift, blip throttle on downshift) ---
    if (C.mode == MODE_MANUAL && t - g_shift_t < 150) {
        if (g_shift_dir > 0 && C.up_cut) *thr = 0;
        if (g_shift_dir < 0 && C.dn_blip && g_a_share < 0.9f) *thr = *thr > 0.6f ? *thr : 0.6f;
    }
}
// g_direct_cmd = wheel position (-1..1)
static volatile float g_direct_cmd; static volatile int g_direct_on; static volatile float g_steer_in_game, g_steer_out_game;
enum { SRC_WHEEL = 0, SRC_KEY = 1, SRC_PAD = 2 };
static volatile int g_src = SRC_KEY; static u64 g_other_act; static volatile u64 g_xpad_act; static volatile float g_drv_rt, g_xrt;
static volatile LONG g_pending;          // manual shift requests (+up / -down)
static volatile LONG g_mode_toggle;
static int g_dr; static int drive_get(void); static void drive_set(int v); static const char *const DRIVE_NAME[5][2] = {{"Tự động", "Automatic"}, {"Tự động D/R", "Automatic D/R"}, {"Bán tự động", "Semi-auto"}, {"Số sàn", "Manual"}, {"Của game", "Game"}};
static volatile int g_capture = -1, g_capture_cls; static u64 g_capture_until;
static volatile LONG g_toggle_req;
static volatile int g_captured_msg = -1;

// ---- setup wizard (like MT's wheel setup) ----
enum { WZ_OFF, WZ_CENTER, WZ_STEER, WZ_THR, WZ_BRK, WZ_CLU, WZ_UP, WZ_DOWN, WZ_DONE };
static volatile int g_wz; static u64 g_wz_t0; static volatile int g_wz_msg = -1; static volatile u64 g_wz_autostart;
static long wz_rest[32], wz_ext[32]; static int wz_cand = -1, wz_got_clutch;
static volatile int g_wz_only; // 0 = full setup, else only that step (menu "configure" items)
static long wz_min[32], wz_max[32]; static int wz_first[32];
static void wz_start(void) { g_wz_t0 = now_ms(); wz_cand = -1; wz_got_clutch = C.use_clutch_pedal; g_wz_only = 0; g_wz = WZ_CENTER; }
static void wz_start_only(int step) { wz_start(); g_wz_only = step; }
// ---- vehicle motion from the player's position (tick thread) ----
static volatile float g_speed, g_zacc; static volatile int g_coll_force; static volatile u64 g_coll_until;
static volatile int g_in_veh;              // the player sits in a vehicle (driver seat check)
static volatile int g_veh_any = 1; static volatile u64 g_inside_t; // last time the player was seen inside the locked car's cabin         // Menyoo has a current/last vehicle (used to find the car)
static volatile u64 g_hand_ptr; static volatile u64 g_hq[128]; static volatile LONG g_hq_n; // handling blocks seen (all cars) // handling data of the player's car (gearbox +0x08, Manual-6 SPEC)
static volatile float g_alpha_f; static volatile u32 g_mat_dbg; static volatile float g_delta, g_det_dbg, g_sat_dbg; static volatile float g_front_l = 0.8f; static volatile int g_front_n;
static volatile u64 g_lock_w0, g_lock_seen; static volatile float g_red[40], g_car_speed; static volatile int g_red_n[40];
// the game's steering reduction at this speed: learned value, else a fit of recorded data (1 / (1 + 0.1 (v - 4.7)))
static float steer_red(float v) {
    int bin = (int)(v / 2.0f); if (bin > 39) bin = 39; if (bin < 0) bin = 0;
    float f = v > 4.7f ? 1.0f / (1.0f + 0.1f * (v - 4.7f)) : 1.0f;
    if (f > 1.0f) f = 1.0f; float lo = 1.0f / (C.comp_max > 1.0f ? C.comp_max : 1.0f); if (f < lo) f = lo; return f;
} // learned CG -> front axle distance of the player's car

// 1:1 steering on the car's control channel, closed loop (0.9.24): the formula above (made for the virtual pad) gave the
// front wheels 10-15 % too much angle at speed when written straight into the channel -> the car darted and the rim got
// pulled into the turn. Now MT6 measures the real front wheel angle and keeps it equal to rim angle x the car's full lock.
//   L      = the car's full tyre lock (rad), learned parked/slow where the game does not reduce the steering
//   kb[b]  = channel value per unit of rim, per 2 m/s speed band, corrected until measured angle == target angle
static float g_kb[32], g_lock_l, g_kb_dbg_t, g_kb_dbg_m; static u64 g_kb_car;
static float steer_closed(float cmd, bool learn) {
    float sp = fabsf(g_car_speed); int b = (int)(sp / 2.0f); if (b > 31) b = 31;
    if (g_kb_car != g_player) { g_kb_car = g_player; memset(g_kb, 0, sizeof g_kb); g_lock_l = 0; }
    if (g_kb[b] == 0) g_kb[b] = b < 2 ? 1.0f : (C.direct_steer ? 0.88f / steer_red(b * 2.0f + 1.0f) : 1.0f);
    static float lcmd; static u64 stable_t; u64 t = now_ms();
    if (fabsf(cmd - lcmd) > 0.01f) { lcmd = cmd; stable_t = t; }
    float meas = g_delta;                                    // measured front wheel angle (rad, + right), same sign as the rim
    if (learn && t - stable_t > 250 && fabsf(cmd) > 0.03f) {
        if (b < 2 && fabsf(cmd) > 0.2f) {                    // slow: the game gives the full angle -> learn the car's lock
            float L = meas / cmd; if (L > 0.15f && L < 1.2f) g_lock_l = g_lock_l > 0 ? g_lock_l * 0.98f + L * 0.02f : L; }
        else if (b >= 2 && g_lock_l > 0) {
            float target = cmd * g_lock_l;
            if (meas * target > 0 && fabsf(meas) > 0.004f) {
                float r = target / meas; if (r > 1.1f) r = 1.1f; if (r < 0.9f) r = 0.9f;
                g_kb[b] *= 1.0f + (r - 1.0f) * 0.05f;
                if (g_kb[b] < 0.3f) g_kb[b] = 0.3f; if (g_kb[b] > 3.0f) g_kb[b] = 3.0f;
                g_kb_dbg_t = target; g_kb_dbg_m = meas; } } }
    float o = cmd * g_kb[b]; if (o > 1) o = 1; if (o < -1) o = -1; return o;
}

static BOOL CALLBACK find_win(HWND h, LPARAM lp) {
    DWORD pid; GetWindowThreadProcessId(h, &pid);
    if (pid == GetCurrentProcessId() && IsWindowVisible(h) && !GetWindow(h, GW_OWNER)) {
        RECT r; GetClientRect(h, &r);
        if (r.right * r.bottom > 640 * 360) { *(HWND*)lp = h; return FALSE; }
    }
    return TRUE;
}

static BOOL CALLBACK enum_dev(LPCDIDEVICEINSTANCEW d, LPVOID ctx) {
    (void)ctx;
    if (g_ndev >= MAXDEV) return DIENUM_STOP;
    IDirectInputDevice8W *dev;
    if (FAILED(IDirectInput8_CreateDevice(g_di, &d->guidInstance, &dev, NULL))) return DIENUM_CONTINUE;
    IDirectInputDevice8_SetDataFormat(dev, &c_dfDIJoystick2);
    DIDEVCAPS caps = {sizeof caps}; IDirectInputDevice8_GetCapabilities(dev, &caps);
    bool ffb = (caps.dwFlags & DIDC_FORCEFEEDBACK) != 0;
    HRESULT hr = E_FAIL;
    if (ffb && g_hwnd) hr = IDirectInputDevice8_SetCooperativeLevel(dev, g_hwnd, DISCL_EXCLUSIVE | DISCL_BACKGROUND);
    if (FAILED(hr)) { ffb = false; IDirectInputDevice8_SetCooperativeLevel(dev, g_hwnd, DISCL_NONEXCLUSIVE | DISCL_BACKGROUND); }
    DIPROPRANGE pr = {{sizeof pr, sizeof(DIPROPHEADER), 0, DIPH_DEVICE}, -32768, 32767};
    IDirectInputDevice8_SetProperty(dev, DIPROP_RANGE, &pr.diph);
    int i = g_ndev++;
    g_dev[i].dev = dev; g_dev[i].ffb = ffb;
    wcsncpy(g_dev[i].name, d->tszProductName, 127);
    if (ffb && !g_wheel_id) { WideCharToMultiByte(CP_UTF8, 0, d->tszProductName, -1, g_wname_raw, sizeof g_wname_raw - 1, NULL, NULL); MemoryBarrier(); g_wheel_id = (int)d->guidProduct.Data1; }
    { WCHAR low[128]; wcsncpy(low, d->tszProductName, 127); low[127] = 0; _wcslwr(low);
      // wheel side = the wheel base and anything plugged next to it (separate pedals, shifter, handbrake, button box);
      // controller side = gamepads only. Name hints first, then the DirectInput device type.
      static const WCHAR *RIG[] = {L"wheel", L"racing", L"pedal", L"shifter", L"handbrake", L"hand brake", L"clutch", L"button box",
          L"moza", L"fanatec", L"thrustmaster", L"simagic", L"simucube", L"logitech g", L"heusinkveld", L"asetek", L"cammus", L"conspit", L"sim"};
      static const WCHAR *PAD[] = {L"controller", L"gamepad", L"game pad", L"xbox", L"dualsense", L"dualshock", L"wireless", L"8bitdo", L"switch pro"};
      bool rig = (caps.dwFlags & DIDC_FORCEFEEDBACK) != 0, pad = false;
      for (size_t k = 0; k < sizeof RIG / sizeof *RIG; k++) if (wcsstr(low, RIG[k])) rig = true;
      for (size_t k = 0; k < sizeof PAD / sizeof *PAD; k++) if (wcsstr(low, PAD[k])) pad = true;
      BYTE ty = GET_DIDEVICE_TYPE(d->dwDevType);
      if (!rig && !pad) { if (ty == DI8DEVTYPE_DRIVING || ty == DI8DEVTYPE_SUPPLEMENTAL || ty == DI8DEVTYPE_JOYSTICK || ty == DI8DEVTYPE_FLIGHT) rig = true; else pad = true; }
      g_dev[i].wheel = rig && !(pad && !(caps.dwFlags & DIDC_FORCEFEEDBACK) && ty == DI8DEVTYPE_GAMEPAD); }
    mlog("input: device %d '%ls' ffb=%d %s", i, d->tszProductName, ffb, g_dev[i].wheel ? "WHEEL" : "PAD");
    return DIENUM_CONTINUE;
}

static int g_ffb_dev = -1;
static IDirectInputEffect *g_fx_const, *g_fx_damper, *g_fx_sine, *g_fx_coll, *g_fx_visc; static IDirectInputEffect *g_fx_spring, *g_fx_iner; static float g_rackw; static u64 g_shock_done;
static void ffb_make(int i) {
    if (!g_dev[i].ffb || g_ffb_dev >= 0) return;
    IDirectInputDevice8W *dev = g_dev[i].dev;
    DIPROPDWORD ac = {{sizeof ac, sizeof(DIPROPHEADER), 0, DIPH_DEVICE}, DIPROPAUTOCENTER_OFF};
    IDirectInputDevice8_SetProperty(dev, DIPROP_AUTOCENTER, &ac.diph);
    DWORD axes[1] = {DIJOFS_X}; LONG dir[1] = {0};
    DICONSTANTFORCE cf = {0};
    DIEFFECT e = {sizeof e};
    e.dwFlags = DIEFF_CARTESIAN | DIEFF_OBJECTOFFSETS; e.dwDuration = INFINITE; e.dwGain = DI_FFNOMINALMAX;
    e.dwTriggerButton = DIEB_NOTRIGGER; e.cAxes = 1; e.rgdwAxes = axes; e.rglDirection = dir;
    e.cbTypeSpecificParams = sizeof cf; e.lpvTypeSpecificParams = &cf;
    IDirectInputDevice8_CreateEffect(dev, &GUID_ConstantForce, &e, &g_fx_const, NULL);
    DICONDITION cond = {0, 0, 0, 10000, 10000, 0};
    e.cbTypeSpecificParams = sizeof cond; e.lpvTypeSpecificParams = &cond;
    IDirectInputDevice8_CreateEffect(dev, &GUID_Friction, &e, &g_fx_damper, NULL); // MT uses a friction effect for its "damper"
    if (!g_fx_damper) IDirectInputDevice8_CreateEffect(dev, &GUID_Damper, &e, &g_fx_damper, NULL);
    IDirectInputDevice8_CreateEffect(dev, &GUID_Damper, &e, &g_fx_visc, NULL); // steering column damping: slow, smooth returns, stable at speed
    IDirectInputDevice8_CreateEffect(dev, &GUID_Inertia, &e, &g_fx_iner, NULL); // started only when the rack-weight slider asks for it
    if (g_fx_visc) IDirectInputEffect_Start(g_fx_visc, 1, 0);
    if (g_fx_const) IDirectInputEffect_Start(g_fx_const, 1, 0);
    if (g_fx_damper) IDirectInputEffect_Start(g_fx_damper, 1, 0);
    { DIPERIODIC per = {0, 0, 0, 45000}; e.cbTypeSpecificParams = sizeof per; e.lpvTypeSpecificParams = &per;
      IDirectInputDevice8_CreateEffect(dev, &GUID_Sine, &e, &g_fx_sine, NULL); if (g_fx_sine) IDirectInputEffect_Start(g_fx_sine, 1, 0);
      DIPERIODIC cp = {0, 0, 0, 100000}; DIEFFECT ce = e; ce.dwDuration = 200000; ce.cbTypeSpecificParams = sizeof cp; ce.lpvTypeSpecificParams = &cp;
      IDirectInputDevice8_CreateEffect(dev, &GUID_Square, &ce, &g_fx_coll, NULL); } // MT collision: square, 100 ms period, 200 ms
    g_ffb_dev = i;
    mlog("ffb: device %d constant=%p damper=%p", i, (void*)g_fx_const, (void*)g_fx_damper);
}
// tyre scrub as the wheel's own spring (stable: the base runs it, no USB/frame delay): pulls to `off` (-10000..10000 of
// the axis), `coef` force per full half-range, capped at `sat`
static void ffb_spring_set(int off, int coef, int sat) {
    if (!g_fx_spring) return; if (coef < 0) coef = 0; if (coef > 10000) coef = 10000; if (sat < 0) sat = 0; if (sat > 10000) sat = 10000;
    if (off > 10000) off = 10000; if (off < -10000) off = -10000;
    static int lo = 1 << 30, lc = -1, ls = -1; if (abs(off - lo) < 40 && abs(coef - lc) < 50 && abs(sat - ls) < 50) return; lo = off; lc = coef; ls = sat;
    DWORD axes[1] = {DIJOFS_X}; LONG dir[1] = {0}; DICONDITION cond = {off, coef, coef, (DWORD)sat, (DWORD)sat, 0};
    DIEFFECT e = {sizeof e}; e.dwFlags = DIEFF_CARTESIAN | DIEFF_OBJECTOFFSETS; e.cAxes = 1; e.rgdwAxes = axes; e.rglDirection = dir;
    e.cbTypeSpecificParams = sizeof cond; e.lpvTypeSpecificParams = &cond;
    IDirectInputEffect_SetParameters(g_fx_spring, &e, DIEP_TYPESPECIFICPARAMS | DIEP_START);
}
// leave the wheel free when the game closes: stop and unload every effect so the base keeps nothing
static volatile LONG g_ffb_released;
static void ffb_release(void) {
    if (InterlockedExchange(&g_ffb_released, 1)) return;
    IDirectInputEffect *fx[] = {g_fx_const, g_fx_damper, g_fx_sine, g_fx_coll, g_fx_visc, g_fx_spring, g_fx_iner};
    for (int i = 0; i < 7; i++) if (fx[i]) { IDirectInputEffect_Stop(fx[i]); IDirectInputEffect_Unload(fx[i]); }
    if (g_ffb_dev >= 0 && g_ffb_dev < g_ndev && g_dev[g_ffb_dev].dev) {
        IDirectInputDevice8_SendForceFeedbackCommand(g_dev[g_ffb_dev].dev, DISFFC_RESET);
        IDirectInputDevice8_Unacquire(g_dev[g_ffb_dev].dev);
    }
}
static void ffb_rumble(int mag, DWORD period_us) {
    if (!g_fx_sine) return; if (mag < 0) mag = 0; if (mag > 10000) mag = 10000;
    static int last = -1; static u64 lt; u64 tn = now_ms(); if (mag == last && (mag == 0 || tn - lt < 150)) return; last = mag; lt = tn;
    DWORD axes[1] = {DIJOFS_X}; LONG dir[1] = {0};
    DIPERIODIC per = {(DWORD)mag, 0, 0, period_us};
    DIEFFECT e = {sizeof e}; e.dwFlags = DIEFF_CARTESIAN | DIEFF_OBJECTOFFSETS; e.cAxes = 1; e.rgdwAxes = axes; e.rglDirection = dir;
    e.cbTypeSpecificParams = sizeof per; e.lpvTypeSpecificParams = &per; e.dwDuration = 400000;
    IDirectInputEffect_SetParameters(g_fx_sine, &e, DIEP_DURATION | DIEP_TYPESPECIFICPARAMS | DIEP_START);
}
static void ffb_visc(int k) {
    if (!g_fx_visc) return; if (k < 0) k = 0; if (k > 10000) k = 10000;
    static int last = -1; if (abs(k - last) < 50) return; last = k;
    DWORD axes[1] = {DIJOFS_X}; LONG dir[1] = {0}; DICONDITION cond = {0, k, k, 10000, 10000, 0};
    DIEFFECT e = {sizeof e}; e.dwFlags = DIEFF_CARTESIAN | DIEFF_OBJECTOFFSETS; e.cAxes = 1; e.rgdwAxes = axes; e.rglDirection = dir;
    e.cbTypeSpecificParams = sizeof cond; e.lpvTypeSpecificParams = &cond;
    IDirectInputEffect_SetParameters(g_fx_visc, &e, DIEP_TYPESPECIFICPARAMS | DIEP_START);
}
static void ffb_iner(int k) {
    if (!g_fx_iner) return; if (k < 0) k = 0; if (k > 10000) k = 10000; static int last = 0; if (abs(k - last) < 50) return; last = k;
    DWORD axes[1] = {DIJOFS_X}; LONG dir[1] = {0}; DICONDITION cond = {0, k, k, 10000, 10000, 0};
    DIEFFECT e = {sizeof e}; e.dwFlags = DIEFF_CARTESIAN | DIEFF_OBJECTOFFSETS; e.cAxes = 1; e.rgdwAxes = axes; e.rglDirection = dir;
    e.cbTypeSpecificParams = sizeof cond; e.lpvTypeSpecificParams = &cond;
    HRESULT hr = IDirectInputEffect_SetParameters(g_fx_iner, &e, DIEP_TYPESPECIFICPARAMS | DIEP_START); mlog("rack weight: %d (%08lx)", k, (unsigned long)hr); }
static void ffb_play(int force, int damper) {
    if (force > 10000) force = 10000; if (force < -10000) force = -10000;
    if (damper < 0) damper = 0; if (damper > 10000) damper = 10000;
    DWORD axes[1] = {DIJOFS_X}; LONG dir[1] = {0};
    if (g_fx_const) {
        DICONSTANTFORCE cf = {force};
        DIEFFECT e = {sizeof e}; e.dwFlags = DIEFF_CARTESIAN | DIEFF_OBJECTOFFSETS; e.cAxes = 1; e.rgdwAxes = axes; e.rglDirection = dir;
        e.cbTypeSpecificParams = sizeof cf; e.lpvTypeSpecificParams = &cf;
        e.dwDuration = 300000; // 0.3 s, renewed every update: if the game dies mid-drive the base lets go by itself
        IDirectInputEffect_SetParameters(g_fx_const, &e, DIEP_DURATION | DIEP_TYPESPECIFICPARAMS | DIEP_START);
    }
    if (g_fx_damper) {
        DICONDITION cond = {0, damper, damper, 10000, 10000, 0};
        DIEFFECT e = {sizeof e}; e.dwFlags = DIEFF_CARTESIAN | DIEFF_OBJECTOFFSETS; e.cAxes = 1; e.rgdwAxes = axes; e.rglDirection = dir;
        e.cbTypeSpecificParams = sizeof cond; e.lpvTypeSpecificParams = &cond; e.dwDuration = 300000;
        IDirectInputEffect_SetParameters(g_fx_damper, &e, DIEP_DURATION | DIEP_TYPESPECIFICPARAMS | DIEP_START);
    }
}
static void ffb_update(void) {}
static void ffb_collision(int mag) { // MT PlayFFBCollision
    if (!g_fx_coll) return; if (mag < 0) mag = -mag; if (mag > 10000) mag = 10000;
    DWORD axes[1] = {DIJOFS_X}; LONG dir[1] = {0}; DIPERIODIC per = {(DWORD)mag, 0, 0, 100000};
    DIEFFECT e = {sizeof e}; e.dwFlags = DIEFF_CARTESIAN | DIEFF_OBJECTOFFSETS; e.cAxes = 1; e.rgdwAxes = axes; e.rglDirection = dir;
    e.dwDuration = 200000; e.cbTypeSpecificParams = sizeof per; e.lpvTypeSpecificParams = &per;
    IDirectInputEffect_SetParameters(g_fx_coll, &e, DIEP_DURATION | DIEP_TYPESPECIFICPARAMS | DIEP_START);
}
static float mapf(float x, float x0, float x1, float y0, float y1) { return x1 == x0 ? y0 : y0 + (x - x0) * (y1 - y0) / (x1 - x0); }
// MT calcSlipRatio + GetProfiledFFBValue(profile 0)
// surface under a tyre (GTA VI material id at wheel +0x1388, found from your drive: 2/3 = road, 0x59 = road paint,
// 0x38-0x3a, 0x13-0x23 = dirt/grass/gravel). Loose = anything that isn't road.
static bool mat_paved(u8 m) { return m == 0 || m == 1 || m == 2 || m == 3 || m == 0x59; }
static float mt_slip_ratio(float slip, float opt) {
    float a = fabsf(slip), r;
    float pm = clampf(C.post_min, 0, 1), pr = C.post_ratio > 1.05f ? C.post_ratio : 1.05f; // 0.9.59: like MT V2 - past the optimum the force falls to PostOptSlipMin, never to 0 (full lock left the rim empty)
    if (a <= opt) r = a / opt; else { r = mapf(a, opt, pr * opt, 1.0f, pm); if (r < pm) r = pm; }
    float deg = opt * 57.29578f;
    float nv = mapf(deg, 7.5f, 25.0f, 1.6f, 1.0f); if (nv > 1.6f) nv = 1.6f; if (nv < 1.0f) nv = 1.0f;
    float g = C.resp_curve * nv, x = r;
    r = x + (1.0f - x) * (powf(x, g) * ((g + 1.0f) - g * x));
    return slip >= 0 ? r : -r;
}

// ---- 0.9.78: road feel per wheel. Ported to C from Wheel Bridge's SuspFeel.h / SimFeel.h (maruyamajin, GPL-3.0-or-later,
// used with his OK). Wheel order FL, FR, RL, RR and the travel at wheel +0x84 were checked against our own 17.12 recording
// (load r = 0.94-0.95; the right side loads up in a left turn, the front under braking).
//  kick: one front wheel hits a kerb -> the rim is pulled toward that side (+ = right); thump: both fronts, landings, bottoming out;
//  light: cresting; surf[]: which kind of ground the fronts are on (each material number learns how rough it is).
enum { SF_UNK, SF_SMOOTH, SF_ROUGH, SF_SOFT, SF_LOOSE, SF_N };
static const char *SF_NAME[SF_N] = {"learning", "smooth road", "rough road", "soft off-road", "loose off-road"};
typedef struct { u16 id; u8 used, cls; float rough; u32 n, off; } SurfStat;
static SurfStat g_sst[128];
static SurfStat *surf_stat(u16 id) { u32 h = (id * 40503u) & 127; for (int k = 0; k < 128; k++) { SurfStat *q = &g_sst[(h + k) & 127]; if (!q->used) { q->used = 1; q->id = id; return q; } if (q->id == id) return q; } return &g_sst[h]; }
typedef struct { double prev[4], slow[4], last, landed; bool have, bot[4], air; double air_t, travel; u64 car;
    float kick, thump, light, rear, surf[SF_N]; u64 kick_t, thump_t; float kick_f, thump_f; } RoadFeel;
// extra parked weight (Nm at the rim, + resists a turn to the right): the tyres twist, then break away. It gives only a third back on the
// way home, so letting go can't start the rim swinging.
static float g_park_f;
static float park_step(float rim, float sp, float peak, float stiff) {
    static float an, last, out; static bool have; static u64 lt; u64 t = now_ms(); float dt = lt ? (t - lt) / 1000.0f : 0; lt = t; if (!have || dt > 0.25f || peak <= 0.01f) { have = true; an = last = rim; out = 0; return 0; } if (dt <= 0) return out;
    float v = (rim - last) / dt; last = rim; float K = 0.055f * clampf(stiff, 0.3f, 1.8f), reach = peak / K, off = rim - an; if (off > reach) an = rim - reach; else if (off < -reach) an = rim + reach; an += (rim - an) * clampf(sp * dt * 4, 0, 1); off = rim - an;
    float f = K * off; if (off * v < 0 && fabsf(v) > 8) f *= 0.35f; out += (f - out) * clampf(dt / 0.02f, 0, 1); return out; }
static RoadFeel g_rf = { .travel = 0.265, .light = 1, .landed = -1 };
static double dclamp(double v, double a, double b) { return v < a ? a : v > b ? b : v; }
static void road_feel_step(const Phys *ph, float sp) {
    RoadFeel *f = &g_rf; double t = ph->ts; f->kick = f->thump = 0;
    bool ok = ph->nw >= 4 && isfinite(t);
    for (int i = 0; i < 4 && ok; i++) if (!isfinite(ph->depth[i]) || ph->depth[i] < 0 || ph->depth[i] > 1.0f) ok = false;
    if (f->car != g_player) { f->car = g_player; f->have = false; f->travel = 0.265; f->air = false; f->landed = -1; f->light = 1; }
    bool air = ok && ph->load[0] < 250 && ph->load[1] < 250 && ph->load[2] < 250 && ph->load[3] < 250, landed = false;
    if (air && !f->air) f->air_t = t;
    if (!air && f->air && t - f->air_t > 0.12) landed = true;
    f->air = air;
    if (!ok || air) { f->have = false; for (int k = 0; k < SF_N; k++) f->surf[k] *= 0.9f; f->light += (1 - f->light) * 0.3f; return; }
    if (landed) f->landed = t;
    double dt = t - f->last;
    if (!f->have || !(dt > 0.002 && dt < 0.1)) { for (int i = 0; i < 4; i++) { f->prev[i] = ph->depth[i]; f->slow[i] = 0; f->bot[i] = false; } f->last = t; f->have = true;
        if (landed) { f->thump = 0.5f; f->thump_f = f->thump; f->thump_t = now_ms(); } return; }
    double v[4], q[4], as = dclamp(dt / 0.25, 0, 1);
    for (int i = 0; i < 4; i++) { v[i] = dclamp((ph->depth[i] - f->prev[i]) / dt, -4, 4); f->prev[i] = ph->depth[i]; q[i] = v[i] - f->slow[i]; f->slow[i] += (v[i] - f->slow[i]) * as;
        if (ph->depth[i] > f->travel && ph->depth[i] < 0.6f) f->travel = ph->depth[i]; }
    f->last = t;
    bool ld = f->landed >= 0 && t - f->landed < 0.4; double gn = ld ? 1.6 : 1.0, cap = ld ? 0.8 : 0.5;
    double diff = v[0] - v[1], over = fabs(diff) - (ld ? 0.25 : 0.4); if (over < 0) over = 0;
    double kick = over * 0.35 * gn; if (kick > cap) kick = cap; if (diff > 0) kick = -kick;       // front left -> rim to the left
    double both = v[0] < v[1] ? v[0] : v[1], th = 0; if (both > 0.25) { th = (both - 0.25) * 0.35 * gn; if (th > cap) th = cap; }
    double stop = f->travel * 0.94; if (stop < 0.2) stop = 0.2;
    for (int i = 0; i < 4; i++) { bool at = ph->depth[i] >= stop;
        if (at && !f->bot[i] && v[i] > 0.3) { double b = 0.25 + v[i] * 0.2; if (b > 0.8) b = 0.8; if (i > 1) b *= 0.6; if (b > th) th = b; if (i < 2) kick += (i == 0 ? -1.0 : 1.0) * b * 0.5; }
        f->bot[i] = ph->depth[i] >= stop - 0.01 && (f->bot[i] || at); }
    kick = dclamp(kick, -0.8, 0.8);
    double ext = -0.5 * (v[0] + v[1]) - 0.25; if (ext < 0) ext = 0; double l = 1.0 - (ext * 0.4 > 0.4 ? 0.4 : ext * 0.4);
    f->light += (float)((l - f->light) * dclamp(dt / (l < f->light ? 0.02 : 0.2), 0, 1));
    float on[SF_N] = {0};
    for (int i = 0; i < 2; i++) { SurfStat *q2 = surf_stat(ph->m16[i]); double rq = fabs(q[i]); if (rq > 0.4) rq = 0.4; bool off = ph->off[i] != 0;
        if (sp > 3.0f) { q2->n++; if (off) q2->off++; q2->rough += (float)((rq - q2->rough) * (q2->n < 50 ? 1.0 / q2->n : 0.02));
            if (q2->n >= 50) { u8 c = q2->off * 2 <= q2->n ? (q2->rough < 0.07f ? SF_SMOOTH : SF_ROUGH) : (q2->rough < 0.11f ? SF_SOFT : SF_LOOSE);
                if (c != q2->cls) { if (!q2->cls) mlog("road: material %u is %s (roughness %.3f)", q2->id, SF_NAME[c], q2->rough); q2->cls = c; } } }
        on[q2->cls ? q2->cls : off ? SF_SOFT : SF_SMOOTH] += 0.5f; }
    for (int k = 0; k < SF_N; k++) f->surf[k] += (float)((on[k] - f->surf[k]) * dclamp(dt / 0.2, 0, 1));
    u64 tn = now_ms(); float go = clampf((sp - 0.5f) / 2.0f, 0, 1);
    { double rv = fabs(q[2]) > fabs(q[3]) ? fabs(q[2]) : fabs(q[3]); float rr = (float)clampf((float)(rv - 0.3) * 0.5f, 0, 1) * go; f->rear = rr > f->rear ? rr : f->rear * 0.6f; } // back wheels: a light buzz
    f->kick = (float)kick * go; f->thump = (float)th * go;
    if (fabsf(f->kick) > 0.02f) {
        // MT6: the suspension bounces after a rock and would throw the rim right-left-right (0.9.46): the rebound counts for a third
        float k = f->kick; if (tn - f->kick_t < 250 && k * f->kick_f < 0) k *= 0.3f;
        if (tn - f->kick_t > 60 || fabsf(k) > fabsf(f->kick_f)) { f->kick_f = k; f->kick_t = tn; } }
    if (f->thump > 0.02f && (tn - f->thump_t > 120 || f->thump > f->thump_f)) { f->thump_f = f->thump; f->thump_t = tn; }
    { static u64 lg; if ((fabsf(f->kick) > 0.1f || f->thump > 0.15f) && tn - lg > 400) { lg = tn; mlog("road: kick %.2f thump %.2f | FL %.2f FR %.2f RL %.2f RR %.2f m/s | %.0f km/h%s", f->kick, f->thump, v[0], v[1], v[2], v[3], sp * 3.6f, ld ? " landing" : ""); } }
}
static float smooth01f(float a, float b, float x) { x = clampf((x - a) / (b - a), 0, 1); return x * x * (3 - 2 * x); }
// the road gets wet in ~20 s of rain and dries in ~2 min: lighter steering, and from 70 km/h in heavy wet the front floats in slow waves
static volatile float g_rain; static float g_wet; static volatile u64 g_cab_rec; static volatile int g_cab_live;
static float wet_factor(float sp) {
    static u64 lt; u64 tn = now_ms(); float dt = lt ? (tn - lt) / 1000.0f : 0; lt = tn; if (dt > 0.2f) dt = 0.2f; static float t; t += dt; if (t > 100000) t = 0;
    float rain = clampf(g_rain, 0, 1); g_wet += (rain - g_wet) * (1 - expf(-dt / (rain > g_wet ? 20.0f : 120.0f)));
    float a = clampf(C.wet_feel, 0, 2); if (a <= 0 || g_wet < 0.001f) return 1.0f;
    float k = 1.0f - 0.18f * g_wet * a * 0.5f;          // 1 = Wheel Bridge's default (50%)
    float q = smooth01f(0.5f, 1.0f, g_wet) * smooth01f(70 / 3.6f, 130 / 3.6f, sp) * a * 0.5f, wave = 0.5f + 0.5f * sinf(t * 1.7f) * sinf(t * 0.63f + 1.0f);
    return clampf(k * (1.0f - clampf(q * (0.25f + 0.35f * wave), 0, 0.6f)), 0.3f, 1.0f);
}
// 0.9.59: MT V2's Gamma on the main force: below 1 small forces grow (a light spring around the centre)
static float sat_gam(float v) {
    float g = C.sat_gamma; if (g < 0.3f || g > 1.0f || g > 0.999f) return v;
    float a = fabsf(v) / 10000.0f; if (a <= 0 || a >= 1) return v;
    float o = powf(a, g) * 10000.0f; return v < 0 ? -o : o;
}
static long axis_raw(int idx) {
    int d = idx / 8, a = idx % 8;
    if (d >= g_ndev || !g_dev[d].ok) return 0;
    DIJOYSTATE2 *s = &g_dev[d].st;
    switch (a) {
    case 0: return s->lX; case 1: return s->lY; case 2: return s->lZ; case 3: return s->lRx;
    case 4: return s->lRy; case 5: return s->lRz; case 6: return s->rglSlider[0]; default: return s->rglSlider[1];
    }
}
static float pedal(int idx, int inv) { float n = (axis_raw(idx) + 32768.0f) / 65535.0f; if (inv) n = 1 - n; return n < 0 ? 0 : n > 1 ? 1 : n; }
// which: 0 throttle, 1 brake, 2 clutch. Uses the setup wizard's rest/full values when present.
static float pedal_n(int which) {
    int ax = which == 0 ? C.ax_throttle : which == 1 ? C.ax_brake : C.ax_clutch;
    int rest = which == 0 ? C.thr_rest : which == 1 ? C.brk_rest : C.clu_rest;
    int full = which == 0 ? C.thr_full : which == 1 ? C.brk_full : C.clu_full;
    int inv = which == 0 ? C.inv_throttle : which == 1 ? C.inv_brake : C.inv_clutch;
    if (C.wheel_cal && full != rest) {
        float n = (axis_raw(ax) - rest) / (float)(full - rest);
        n = (n - 0.02f) / 0.96f; // small deadzone at both ends
        return n < 0 ? 0 : n > 1 ? 1 : n;
    }
    return pedal(ax, inv);
}
// wheel angle in degrees (+ right)
static float wheel_deg(void) {
    float v;
    if (C.steer_max - C.steer_min > 4000) {
        long raw = axis_raw(C.ax_steer);
        float half = (C.steer_max - C.steer_min) * 0.5f;
        v = (raw - C.steer_center) / half;
    } else v = axis_raw(C.ax_steer) / 32767.0f;
    if (C.inv_steer) v = -v;
    return v * C.wheel_range * 0.5f;
}

static bool wheel_btn(int code) { int d = code / 128, b = code % 128; return d < g_ndev && g_dev[d].ok && (g_dev[d].st.rgbButtons[b] & 0x80); }

static bool game_focused(void) { DWORD pid = 0; GetWindowThreadProcessId(GetForegroundWindow(), &pid); return pid == GetCurrentProcessId(); }
static bool bind_down(Bind b);
static int g_creep_on; static int g_dr; static volatile int g_dr_refuse, g_dr_defer; static volatile u64 g_tip_t; // 0.9.83: 0 as always, 1 automatic with D/N/R, 2 semi-automatic
static bool dr_on(void);
static bool act_down(int a) { for (int c = 0; c < CL_COUNT; c++) if (bind_down(C.bind[c][a])) return true; return false; }
static bool bind_down(Bind b) {
    if (b.type == 1) return game_focused() && (GetAsyncKeyState(b.code) & 0x8000);
    if (b.type == 2) return wheel_btn(b.code);
    return false;
}

static int g_dr_btn[5]; static const char *const DR_KEY[5] = {"dr_d", "dr_r", "dr_n", "dr_p", "dr_hold"}, *const DR_CH[5] = {"D", "R", "N", "P", "Auto Hold"}; // rim buttons + 1
static volatile int g_park, g_ah_on, g_ah_say; static int g_ah = 1, g_ah_last = 1; // Auto Hold: 0 off, 1 a deep press at a standstill, 2 every stop
static void ah_set(int v) { g_ah = v; if (v) g_ah_last = v; ini_wi("auto_hold", v); }
 static volatile int g_dr_cap; static volatile u64 g_dr_cap_t; static volatile bool g_dr_x; // rim buttons + 1 for D and R; cap: 1 / 2 waits for a press
#include "mtvi_carv.h"
static void dr_ask(int which) { g_dr_cap_t = now_ms(); g_dr_cap = which; }
static void dr_capture(void) { // the next new press on the rim becomes the D or the R button
    static u8 was[8][128]; static int c0; int c = g_dr_cap; if (c && now_ms() - g_dr_cap_t > 20000) c = g_dr_cap = 0; bool arm = c && c != c0; c0 = c;
    for (int d = 0; d < g_ndev && d < 8; d++) { if (!g_dev[d].wheel || !g_dev[d].ok) continue; for (int b = 0; b < 128; b++) { u8 n = g_dev[d].st.rgbButtons[b] & 0x80; bool hit = n && !was[d][b] && !arm; was[d][b] = n;
            if (hit && c >= 10 && c == g_dr_cap) { int q = c - 10; if (q < CF_N) { g_cf[q] = d * 128 + b + 1; ini_wi(CF_KEY[q], g_cf[q]); mlog("car button: %s = rim button %d", CF_EN[q], g_cf[q]); } g_dr_cap = 0; continue; }
            if (hit && c && c == g_dr_cap) { int code = d * 128 + b + 1; bool taken = false; for (int q = 0; q < 5; q++) if (q != c - 1 && g_dr_btn[q] == code) taken = true; if (taken) continue; g_dr_btn[c - 1] = code; ini_wi(DR_KEY[c - 1], code); mlog("lever button: %s = rim button %d", DR_CH[c - 1], code); g_dr_cap = 0; } } } }
static void ah_step(bool in_car, float brk, float gas, float sp, u64 t) {
    static u64 st, deep; static bool pb; bool b = g_dr_btn[4] && wheel_btn(g_dr_btn[4] - 1); if (b && !pb && in_car && !g_ui_open) { ah_set(g_ah ? 0 : g_ah_last); g_ah_say = 1; mlog("auto hold: %s", g_ah == 2 ? "every stop" : g_ah ? "deep press" : "off"); } pb = b;
    bool was = g_ah_on; if (!in_car || !g_ah || C.mode == MODE_GAME) { g_ah_on = 0; st = deep = 0; if (was) mlog("hold: off"); return; }
    if (sp > 0.25f) { st = 0; deep = 0; if (sp > 1) g_ah_on = 0; } else { if (!st) st = t; if (brk > 0.8f) { if (!deep) deep = t; } else deep = 0;
        if (!g_ah_on && t - st > 150 && gas < 0.03f && (g_ah == 2 ? brk > 0.08f : deep && t - deep > 150 && t - st > 300)) g_ah_on = 1; }
    if (g_ah_on && gas > 0.05f) g_ah_on = 0; if (was != (g_ah_on != 0)) mlog("hold: %s", g_ah_on ? "on" : "off"); }
static bool dr_on(void) { return g_dr == 1 && C.mode == MODE_AUTO && g_src == SRC_WHEEL && C.enabled; }
static bool rev_sel(void) { return C.rev_ikt || dr_on(); }
static int shown_gear(void) { return !dr_on() ? g_show_gear : g_sel < 0 ? -1 : g_sel == 0 ? 0 : g_show_gear < 1 ? 1 : g_show_gear; }
#define DR_HOLD 400
// The paddles as a gear lever: right D, left R, both N. D and R only at a standstill with the foot on the brake, like a real car. Without
// gearbox paddles of their own the two indicator buttons do it: a tap still signals, holding one down moves the lever.
static void dr_step(bool u, bool d, bool shared, float brk, float sp, u64 t) {
    static bool pu, pd, done; static u64 t0; bool any = u || d; g_dr_defer = shared && sp < 0.8f && brk > 0.08f;
    if (any && !pu && !pd) { t0 = t; done = false; } pu = u; pd = d; if (!any || done || t - t0 < (shared ? DR_HOLD : 90)) return;
    if (shared && !(sp < 0.8f && brk > 0.08f)) return;
    done = true; int want = u && d ? 0 : u ? 1 : -1, was = g_sel; if (want == was) return;
    if (want == 0) { if (sp < 3) g_sel = 0; } else if (sp < 0.8f && brk > 0.08f) g_sel = want; else if (sp < 2 || was != 1) g_dr_refuse = 1; // rolling in D the paddles only change gear
    if (g_sel) g_park = 0; if (g_sel != was) mlog("lever: %s", g_sel > 0 ? "D" : g_sel < 0 ? "R" : "N"); }
static void dr_tick(bool in_car) {
    dr_capture(); static bool was; g_dr_x = false; if (!in_car || !dr_on()) { if (was) { was = false; g_sel = 1; g_dr_defer = 0; g_park = 0; } return; } if (!was) { was = true; g_sel = 1; }
    if (g_ui_open) return;
    float sp = fabsf(g_car_speed), pbr = pedal_n(1); u64 t = now_ms();
    { static bool pn, pp; bool n = g_dr_btn[2] && wheel_btn(g_dr_btn[2] - 1), q = g_dr_btn[3] && g_dr_btn[3] != C.gbind[GA_HANDBRAKE] && wheel_btn(g_dr_btn[3] - 1); // N and P on buttons of their own; on the handbrake's button it stays the handbrake
      if (n && !pn && sp < 3) { g_sel = 0; g_park = 0; mlog("lever: N"); } if (q && !pp) { if (sp < 0.5f) { g_sel = 0; g_park = 1; mlog("lever: P"); } else g_dr_refuse = 1; } pn = n; pp = q; }
    if (g_dr_btn[1]) { // D and R at a press, both together N, both held for a second P. In D the D button is free again (the handbrake may sit on it)
        static bool lock, nb, pd; static u64 tb; bool x = wheel_btn(g_dr_btn[1] - 1), b = g_dr_btn[0] && wheel_btn(g_dr_btn[0] - 1); g_dr_x = x; g_dr_defer = 0;
        if (x && b) { if (!tb) { tb = t; nb = pd = false; lock = true; } if (!nb && t - tb > 40 && sp < 3) { nb = true; if (g_sel || g_park) { g_sel = 0; g_park = 0; mlog("lever: N"); } } if (!pd && t - tb > 1000 && sp < 0.5f) { pd = true; g_park = 1; mlog("lever: P"); } } else tb = 0;
        if (lock) { if (!x && !b) lock = false; dr_step(false, false, false, 0, sp, t); return; }
        bool rest = sp < 0.8f && pbr > 0.08f; dr_step(b && g_sel != 1 && (rest || g_sel == 0), x, false, g_sel == 0 && b && !g_park ? 1 : pbr, sp, t); return; }
    Bind bu = C.bind[CL_WHEEL][B_UP], bd = C.bind[CL_WHEEL][B_DOWN]; int ir = C.gbind[GA_IND_R], il = C.gbind[GA_IND_L]; bool shared = bu.type != 2 || bd.type != 2 || bu.code + 1 == ir || bd.code + 1 == il;
    bool u = bu.type == 2 ? wheel_btn(bu.code) : ir && wheel_btn(ir - 1), d = bd.type == 2 ? wheel_btn(bd.code) : il && wheel_btn(il - 1); dr_step(u, d, shared, pedal_n(1), fabsf(g_car_speed), now_ms()); }
// 0.9.45: list the game controllers, wheel side first, acquire them and set up FFB. Called at start-up and again when a
// wheel shows up later (wheel base switched on / Pit House connected after the game started).
static void dev_setup(void) {
    IDirectInput8_EnumDevices(g_di, DI8DEVCLASS_GAMECTRL, enum_dev, NULL, DIEDFL_ATTACHEDONLY);
    // 0.9.35: the wheel side always first. Bindings are stored as device*8+axis / device*128+button and were made with
    // the wheel as device 0; Windows lists a DualSense that is on at start-up ahead of the wheel, which moved every
    // axis onto the pad (wheel dead, gas+brake 0.5). Stable sort: wheels keep their order, then the pads.
    { int n = 0; for (int pass = 0; pass < 2; pass++) for (int i = n; i < g_ndev; i++) if (g_dev[i].wheel == (pass == 0)) {
          if (i != n) { __typeof__(g_dev[0]) tmp = g_dev[i]; memmove(&g_dev[n + 1], &g_dev[n], (size_t)(i - n) * sizeof g_dev[0]); g_dev[n] = tmp; }
          n++; }
      for (int i = 0; i < g_ndev; i++) mlog("input: order %d = '%ls' %s", i, g_dev[i].name, g_dev[i].wheel ? "WHEEL" : "PAD"); }
    for (int i = 0; i < g_ndev; i++) { IDirectInputDevice8_Acquire(g_dev[i].dev); ffb_make(i); }
}
static BOOL CALLBACK count_dev(LPCDIDEVICEINSTANCEW d, LPVOID ctx) { (void)d; (*(int*)ctx)++; return DIENUM_CONTINUE; }
static volatile int g_dev_gen;
static DWORD WINAPI input_thread(LPVOID p) {
    (void)p;
    for (int i = 0; i < 200 && !g_hwnd; i++) { EnumWindows(find_win, (LPARAM)&g_hwnd); if (!g_hwnd) Sleep(100); }
    if (SUCCEEDED(DirectInput8Create(GetModuleHandleW(NULL), DIRECTINPUT_VERSION, &IID_IDirectInput8W, (void**)&g_di, NULL))) {
        dev_setup();
        ffb_update();
    } else mlog("wheel: DirectInput8Create failed");
    mlog("input: %d game controller(s), window %p", g_ndev, (void*)g_hwnd);
    { bool w = false; for (int d = 0; d < g_ndev; d++) w |= g_dev[d].wheel; { WCHAR ep[MAX_PATH] = {0}; GetModuleFileNameW(NULL, ep, MAX_PATH); _wcslwr(ep); g_host_vodka = wcsstr(ep, L"vodka") != NULL; }
      // 0.9.38: VODKA 0.6.2 ignores a DualSense while any XInput pad is plugged in (its "duplicate controller input" fix),
      // and it keeps one device for the game itself (no "controller disconnected" pause). So on VODKA the virtual pad is
      // plugged in only while the wheel drives; Larp keeps it plugged in all the time as before.
      g_vpad_always = w && !g_host_vodka; g_vpad_mode = ini_ri("vpad_mode", -1);
      if (g_vpad_mode == 0) g_vpad_always = w; else if (g_vpad_mode == 1) g_vpad_always = false; else if (g_vpad_mode == 2) g_nopad = 1;
      if (w) mlog("xinput: wheel found - host %s, virtual pad %s", g_host_vodka ? "VODKA" : "Larp", g_vpad_always ? "stays connected (no 'controller disconnected')" : "only while the wheel drives"); }
    { bool w = false; for (int d = 0; d < g_ndev; d++) w |= g_dev[d].wheel; if (w && !C.wheel_cal) g_wz_msg = 2; }
    bool prev[B_COUNT] = {0}; bool prevkeys[256] = {0}; bool prevbtn[MAXDEV][128]; memset(prevbtn, 0, sizeof prevbtn); bool steer_init_reset = false;
    float last_spring = -1, last_damper = -1; int last_ffb = -1, last_en = -1;
    for (;;) {
        { // 0.9.45: the wheel was not there when the game started (base off, Pit House not connected yet) -> MT6 had no wheel
          // until the game was restarted. While no wheel is known, watch the raw device count (cheap, every second); when it
          // changes and DirectInput lists more controllers than we have, list them again (wheel first) and carry on.
          static u64 rs_t; static UINT rs_raw = (UINT)-1;
          bool have_wheel = false; for (int d = 0; d < g_ndev; d++) have_wheel |= g_dev[d].wheel;
          if (g_di && !have_wheel && g_ffb_dev < 0 && now_ms() - rs_t > 1000) {
              rs_t = now_ms(); UINT nraw = 0; GetRawInputDeviceList(NULL, &nraw, sizeof(RAWINPUTDEVICELIST));
              static u64 rs_full; bool slow = now_ms() - rs_full > 5000;     // also every 5 s: a wheel already plugged in but not
              if (nraw != rs_raw || slow) {                                    // listed yet (driver / Pit House still starting)
                  bool first = rs_raw == (UINT)-1; rs_raw = nraw; rs_full = now_ms();
                  int cnt = 0; if (!first) IDirectInput8_EnumDevices(g_di, DI8DEVCLASS_GAMECTRL, count_dev, &cnt, DIEDFL_ATTACHEDONLY);
                  if (!first && cnt > g_ndev) {
                      mlog("input: %d controller(s) attached now (had %d) - listing them again", cnt, g_ndev);
                      int old = g_ndev; g_ndev = 0;
                      for (int d = 0; d < old; d++) if (g_dev[d].dev) { IDirectInputDevice8_Unacquire(g_dev[d].dev); IDirectInputDevice8_Release(g_dev[d].dev); }
                      memset(g_dev, 0, sizeof g_dev);
                      dev_setup(); ffb_update(); g_dev_gen++;
                      memset(prevbtn, 0, sizeof prevbtn); steer_init_reset = true;
                      bool w = false; for (int d = 0; d < g_ndev; d++) w |= g_dev[d].wheel;
                      if (w) { mlog("input: wheel connected after start-up - ready"); if (!C.wheel_cal) g_wz_msg = 2; }
                  }
              }
          }
        }
        for (int i = 0; i < g_ndev; i++) {
            IDirectInputDevice8W *dev = g_dev[i].dev;
            IDirectInputDevice8_Poll(dev);
            HRESULT hr = IDirectInputDevice8_GetDeviceState(dev, sizeof(DIJOYSTATE2), &g_dev[i].st);
            if (FAILED(hr)) { IDirectInputDevice8_Acquire(dev); g_dev[i].ok = false; } else g_dev[i].ok = true;
        }
        if (C.ffb_spring != last_spring || C.ffb_damper != last_damper || C.ffb != last_ffb || C.enabled != last_en) {
            last_spring = C.ffb_spring; last_damper = C.ffb_damper; last_ffb = C.ffb; last_en = C.enabled; ffb_update();
        }
        // ---- which device is the player using? (like MT on GTA V: last one touched wins)
        bool any_wheel = false; for (int d = 0; d < g_ndev; d++) any_wheel |= g_dev[d].wheel;
        { // 0.9.42: a real controller next to the wheel (DualSense...) -> the virtual pad is plugged in only while the wheel
          // drives, on LarpCity too. LarpCity 1.3.1 gives each pad its own slot/device and the game follows the one it was
          // given (a DualSense touched in the menus): with the virtual pad always in slot 0 the DualSense sat in slot 1 and
          // the game never heard the wheel (no engine start, no buttons). Plugged in only while driving, the virtual pad
          // takes slot 0 from the DualSense and hands it back after - the slot the game listens to stays the same.
          // Wheel alone: always plugged in as before (no "controller disconnected").
          bool pad_there = g_ps_found; for (int d = 0; d < g_ndev; d++) if (!g_dev[d].wheel && g_dev[d].ok) pad_there = true;
          bool want = any_wheel && !pad_there && !g_host_vodka;
          if (want != g_vpad_always) { g_vpad_always = want; mlog("xinput: virtual pad %s", want ? "always plugged in (wheel only)" : "plugged in only while the wheel drives (a controller is there too)"); } }
        static long last_steer; static bool steer_init;
        bool wheel_act = false, wheel_rim = false, pad_act = false, key_act = false;
        if (any_wheel) {
            // deliberate use only: turning the rim ~10 degrees within 100 ms, or pressing a pedal down (not a foot resting on it,
            // not the wheel drifting by itself), so switching to keyboard or controller sticks
            long st = axis_raw(C.ax_steer); static int scnt; static bool pprev;
            if (steer_init_reset) { steer_init = false; steer_init_reset = false; }
            if (!steer_init) { last_steer = st; steer_init = true; }
            // the rim moving by itself (FFB shaking it, hands off) must not steal the input back from the controller/keyboard
            static u64 other_t; if (g_src != SRC_WHEEL) { if (other_t == 0) other_t = now_ms(); } else other_t = 0;
            long rim_thr = g_src == SRC_WHEEL ? 700 : 2200;                       // ~30 deg in 100 ms to take over again
            if (labs(st - last_steer) > rim_thr && (g_src == SRC_WHEEL || now_ms() - g_other_act > 1500)) wheel_rim = true;
            if (++scnt >= 25) { scnt = 0; last_steer = st; }
            bool pdown = pedal_n(0) > 0.30f || pedal_n(1) > 0.30f || (C.use_clutch_pedal && pedal_n(2) > 0.30f);
            if (pdown && !pprev) wheel_act = true;
            if (g_src == SRC_WHEEL && pdown) wheel_act = true;
            pprev = pdown;
        }
        for (int d = 0; d < g_ndev; d++) {
            if (!g_dev[d].ok) continue;
            bool newbtn = false;
            for (int b = 0; b < 128; b++) if ((g_dev[d].st.rgbButtons[b] & 0x80) && !prevbtn[d][b]) newbtn = true;
            if (g_dev[d].wheel) { wheel_act |= newbtn; continue; }
            static int tickcnt[MAXDEV];
            bool moved = false;
            if (!g_dev[d].based) { for (int a = 0; a < 8; a++) g_dev[d].base[a] = axis_raw(d * 8 + a); g_dev[d].based = true; }
            static long rest[MAXDEV][8]; static bool rested[MAXDEV]; static int rgen; if (rgen != g_dev_gen) { rgen = g_dev_gen; memset(rested, 0, sizeof rested); memset(tickcnt, 0, sizeof tickcnt); }
            if (!rested[d]) { for (int a = 0; a < 8; a++) rest[d][a] = axis_raw(d * 8 + a); rested[d] = true; }
            for (int a = 0; a < 8; a++) {
                if (g_src == SRC_WHEEL && (a == 3 || a == 4)) continue;   // 0.9.56: triggers (Rx/Ry) shaken by the game's trigger effects
                long v = axis_raw(d * 8 + a); long th1 = g_src == SRC_WHEEL ? 9000 : 4000, th2 = g_src == SRC_WHEEL ? 12000 : 7000;
                if ((labs(v - g_dev[d].base[a]) > th1 || labs(v - rest[d][a]) > th2) && !(g_src == SRC_WHEEL && (a == 3 || a == 4))) moved = true; }
            if (++tickcnt[d] >= 25) { tickcnt[d] = 0; for (int a = 0; a < 8; a++) g_dev[d].base[a] = axis_raw(d * 8 + a); } // compare with 100 ms ago
            pad_act |= newbtn || moved;
        }
        if (now_ms() - g_xpad_act < 50) pad_act = true;
        if (game_focused())
            for (int k = 8; k < 256; k++) {
                if ((k >= VK_F1 && k <= VK_F24) || k == g_ui_key || g_ui_open) continue;
                if (k == VK_SHIFT || k == VK_CONTROL || k == VK_MENU || k == VK_LSHIFT || k == VK_RSHIFT || k == VK_LCONTROL || k == VK_RCONTROL || k == VK_LMENU || k == VK_RMENU) continue;
                bool bound = false; for (int b = 0; b < B_COUNT; b++) if (C.bind[CL_KEY][b].type == 1 && C.bind[CL_KEY][b].code == k) bound = true;
                if (bound) continue;
                if (g_inj_until[k] > now_ms()) continue;   // a key MT6 sent itself (0.9.41 keyboard fallback)
                if ((GetAsyncKeyState(k) & 0x8000) && !prevkeys[k]) { key_act = true; break; }
            }
        int src = g_src;
        // pedal press / wheel button > controller > keyboard > rim turned
        if (wheel_act) src = SRC_WHEEL; else if (pad_act) src = SRC_PAD; else if (key_act) src = SRC_KEY; else if (wheel_rim) src = SRC_WHEEL;
        if (pad_act || key_act) g_other_act = now_ms();
        if (src != g_src) mlog("input source: %s -> %s", g_src == SRC_WHEEL ? "wheel" : g_src == SRC_PAD ? "controller" : "keyboard", src == SRC_WHEEL ? "wheel" : src == SRC_PAD ? "controller" : "keyboard");
        g_src = src;
        bool use_wheel = C.auto_src ? (src == SRC_WHEEL) : true;

        Input in = {0};
        bool in_car_a = g_player && g_in_veh && now_ms() - g_player_seen < 400;
        static bool ccp; bool ccb = act_down(B_CRUISE), cc_edge = ccb && !ccp; ccp = ccb;
        dr_tick(in_car_a); cf_poll(in_car_a); hbx_poll();
        { static bool rp; bool rb = act_down(B_REV); if (rb && !rp && rev_sel() && !dr_on() && C.mode != MODE_GAME) {
              if (g_sel == -1) g_sel = 1; else if (fabsf(g_car_speed) < 5.0f) g_sel = -1; } rp = rb; }
        { int h = -2; if (act_down(B_HR)) h = -1; for (int k = 1; k <= 7; k++) if (act_down(B_H1 + k - 1)) h = k; g_h_req = h; }
        bool h_neutral = (C.hshifter && C.mode == MODE_MANUAL && g_h_req == -2) || (rev_sel() && C.mode != MODE_GAME && g_sel == 0);
        g_rev_sel = C.enabled && C.mode != MODE_GAME && ((C.hshifter && C.mode == MODE_MANUAL && g_h_req == -1) || (rev_sel() && g_sel == -1));
        g_pad_ovr = 0;
        if (any_wheel && use_wheel) {
            float s;
            if (C.wheel_cal) s = wheel_deg() / (C.soft_lock * 0.5f);  // MT: soft lock = the car's full steering lock, no deadzone
            else { s = axis_raw(C.ax_steer) / 32767.0f * C.steer_gain; if (fabsf(s) < C.steer_dead) s = 0; }
            if (s > 1) s = 1; if (s < -1) s = -1;
            { // 0.9.79: the player's own steering curve; all at their defaults = 1:1
                float a = fabsf(s), sg = s < 0 ? -1.0f : 1.0f, dz = clampf(C.st_dz, 0, 0.3f); a = a <= dz ? 0 : (a - dz) / (1 - dz);
                if (C.st_soft > 0) a = powf(a, 1 + 0.6f * clampf(C.st_soft, 0, 1));
                if (C.st_boost > 0) a += (powf(a, 0.65f) - a) * clampf(C.st_boost, 0, 1);
                if (C.st_fast > 0) a *= 1 + 0.6f * C.st_fast * clampf(fabsf(g_car_speed) * 3.6f / (C.st_fast_at > 20 ? C.st_fast_at : 20), 0, 1);
                if (C.st_ratio > 0.3f) a /= C.st_ratio; if (a > 1) a = 1; s = sg * a; }
            if (in_car_a) s = slip_help(s);
            g_direct_cmd = s;
            // 1:1 like MT: the game shrinks the steering at speed; ask for more so the front wheels end up where the wheel is
            bool in_car_now = g_player && g_in_veh && now_ms() - g_player_seen < 400;
            if (C.direct_steer && in_car_now) { float rd = steer_red(g_car_speed), kp = clampf(C.steer_keep, 0, 1); s = s * (1.0f - kp * (1.0f - rd)) / rd; if (s > 1) s = 1; if (s < -1) s = -1; } // 0.9.62: keep part of the game's reduction so a quick turn at speed doesn't push the front tyres past their grip
            if (in_car_now && C.steer_boost > 0) { // the game eases its steering towards the stick; lead it so the car (and the hands
                float cur = -g_steer_in_game, err = s - cur;          // in first person) follow the rim without the lag
                // only a lead in the direction already steered, never around centre: there it fought the game's own
                // smoothing and the front wheels flicked left-right with the rim held still
                if (fabsf(s) > 0.04f && fabsf(err) > 0.02f && err * s > 0) { s += C.steer_boost * err; if (s > 1) s = 1; if (s < -1) s = -1; } }
            // anti-deadzone (MT): jump over the game's stick deadzone. Its exact size is learned from what the game reads,
            // so a wheel at centre gives exactly 0 and a tiny move gives a tiny steer (no flip-flop around centre)
            float adz = C.wheel_cal ? g_game_dz : C.steer_adz;
            if (s != 0) s = C.wheel_cal ? (s > 0 ? 1 : -1) * (0.21f + 0.79f * powf(fabsf(s), 1.0f / 1.155f)) // exact inverse of GTA VI's stick curve (fitted from mt6.log)
                              : (s > 0 ? 1 : -1) * (adz + (1 - adz) * fabsf(s));
            g_pad_sent = s;
            // ikt on V: SetSteeringInputAngle(-effSteer) with the game's steering input patched out - no speed reduction,
            // no smoothing. On GTA VI the STEERING channel (read at game+0x5047db0 -> control block -> p8+0x260 -> wheels)
            // already carries the game's smoothing + speed reduction, so the rim goes in 1:1, nothing divided
            // (0.9.22 divided by the reduction again -> ~1.5x too much angle at speed -> pulled into the turn).
            (void)steer_closed; { float cs = g_direct_cmd; if (cs > 1) cs = 1; if (cs < -1) cs = -1; g_chan_steer = cs; }
            { static u64 lt; if (in_car_now && g_chan_steer_on && now_ms() - lt > 2000) { lt = now_ms(); int b = (int)(fabsf(g_car_speed) / 2.0f); if (b > 31) b = 31;
                mlog("steer1:1: speed %.1f | rim %.3f -> channel %.3f | game's own %.3f | car's steering (p8+0x260) %.3f", g_car_speed, g_direct_cmd, g_chan_steer, g_ch_orig[0], g_steer_out_game); } }
            in.steer = s;
            float pt = pedal_n(0), pb = pedal_n(1), clu = C.use_clutch_pedal ? pedal_n(2) : 0;
            if (act_down(B_CLUTCH) || h_neutral) clu = 1;
            clu = clutch_feel(clu, in_car_a, g_show_gear, pt);
            g_ped_gas = pt; g_ped_brk = pb; if (pb < 0.05f) g_brk_wait = 0; if (g_eng_off) pt = 0; else if (g_eng_t) { u64 e = now_ms() - g_eng_t; if (e < 700) pt *= e / 700.0f; else g_eng_t = 0; } // just started: the gas comes in over a moment, no leap
            if (g_rev_sel) { float tmp = pt; pt = pb; pb = tmp; } // R (H-shifter gate or 1->N->R like ikt): the gas pedal drives backwards
            assists(&pt, &pb, &clu, cc_edge, in_car_a);
            g_dthr = pt; g_dbrk = pb;
            { static u64 stop_t, rel_t, rev_t; static bool fresh; float sp = fabsf(g_car_speed); u64 tn = now_ms(); float ot = pt, ob = pb;
              // Up to 0.25 s this is MT6's own way since 0.9.36: stop, keep the brake down, reverse. A longer g_rev_hold (the player's choice)
              // holds the car that long first, eases into reverse, and a new press while rolling back brakes.
              bool soft = g_rev_hold > 0.25f; u32 hold = soft ? (u32)(clampf(g_rev_hold, 0.2f, 5) * 1000) : 220;
              if (!in_car_a) { g_pdir = 1; stop_t = rel_t = 0; fresh = false; }
              else if (dr_on()) { g_pdir = 1; stop_t = rel_t = 0; fresh = false; ot = g_sel == 0 ? 0 : g_rev_sel ? -pb : pt; ob = g_rev_sel ? pt : pb; } // the lever says which way; in R the two were swapped above
              else if (g_pdir > 0) {
                  if (pb > (soft ? 0.2f : 0.05f) && pt < 0.05f && sp < 0.3f && !g_hb_on && !g_eng_off && !g_brk_wait) { if (!stop_t) stop_t = tn; if (!soft) ob = 0; if (tn - stop_t >= hold) { g_pdir = -1; stop_t = rel_t = 0; rev_t = tn; fresh = false; } }
                  else stop_t = 0; }
              if (in_car_a && g_pdir < 0) {
                  if (pt > 0.05f) { if (sp > 0.5f) { ot = 0; ob = pt; } else { g_pdir = 1; ot = pt; ob = 0; } }
                  else if (!soft) { ot = -pb; ob = 0; }
                  else if (pb < 0.05f) { ot = 0; ob = 0; if (!rel_t) rel_t = tn; if (tn - rel_t > 400) { fresh = true; if (sp < 0.3f) g_pdir = 1; } }
                  else { rel_t = 0; if (fresh) { ot = 0; ob = pb; if (sp < 0.3f) { g_pdir = 1; stop_t = tn; fresh = false; } }
                         else { ot = -pb * clampf((tn - rev_t) / 1000.0f + 0.15f, 0, 1); ob = 0; } } }
              ah_step(in_car_a, g_rev_sel ? pt : pb, g_rev_sel ? pb : pt, sp, tn);
              if (g_ah_on) { if (ot < 0 && !dr_on()) g_ah_on = 0; else if (ob < 0.7f) ob = 0.7f; }       // MT6's own reverse (brake held on) still gets its turn
              if (g_park) { ot = 0; ob = 1; }
              pedal_extra(&ot, &ob, clu, in_car_a);
              hb_rev_step(&ot, &ob, pedal_n(0), sp, in_car_a, g_rev_sel, !g_park && !(dr_on() && g_sel == 0));
              // 0.9.44: the pedal anti-deadzone (MT's, imported from the GTA V settings, 0.25) like when the pedals went through
              // the virtual pad (0.9.31 feel): half a pedal = 0.625. Off = the pedal 1:1 into the car (real-car linear).
              // measured on LarpCity 1.3.1 (log 18:08-18:25: game THROTTLE vs pedal through the pad) = 0.18 + 0.82 x pedal:
              // MT's anti-deadzone 0.25 minus the game's own trigger dead zone (~0.088) -> exactly the 0.9.31 feel
              if (g_ped_adz_on) { const float gdz = 0.088f; float a = (C.pedal_adz - gdz) / (1 - gdz); if (a < 0) a = 0;
                  ot = ot > 0.01f ? a + (1 - a) * ot : ot < -0.01f ? -(a + (1 - a) * -ot) : 0;
                  ob = ob > 0.01f ? a + (1 - a) * ob : 0; }
              g_pout_thr = ot; g_pout_brk = ob; }
            in.throttle = pt > 0.01f ? C.pedal_adz + (1 - C.pedal_adz) * pt : 0;
            in.brake = pb > 0.01f ? C.pedal_adz + (1 - C.pedal_adz) * pb : 0;
            { static u8 wp[8][128]; static int wn; // 0.9.72: which wheel button was pressed and what it is bound to (first 300 presses)
              for (int d = 0; d < g_ndev && d < 8; d++) if (g_dev[d].wheel && g_dev[d].ok) for (int b = 0; b < 128; b++) {
                  u8 v = g_dev[d].st.rgbButtons[b] & 0x80; if (v && !wp[d][b] && wn < 300) { wn++; const char *nm = "nothing";
                      for (int a = 0; a < GA_COUNT; a++) if (C.gbind[a] == d * 128 + b + 1) { nm = GA_KEY[a]; break; }
                      mlog("wheel button %d (game action: %s)", d * 128 + b + 1, nm); } wp[d][b] = v; } }
            { static bool gprev[GA_COUNT]; static u64 gt0[GA_COUNT]; u64 tn = now_ms();
              for (int a = 0; a < GA_COUNT; a++) {
                int ab = g_indswap && a == GA_IND_L ? GA_IND_R : g_indswap && a == GA_IND_R ? GA_IND_L : a;
                bool dn = C.gbind[ab] && wheel_btn(C.gbind[ab] - 1);
                if (g_dr_defer && (a == GA_IND_L || a == GA_IND_R)) { static u64 p0[2]; int q = a == GA_IND_R; if (dn && !gprev[a]) p0[q] = tn; if (!dn && gprev[a] && tn - p0[q] < DR_HOLD - 40) gt0[a] = tn; }
                else if (dn && !gprev[a]) gt0[a] = tn;
                bool dn0 = gprev[a]; gprev[a] = dn;
                if (dn && a != GA_HANDBRAKE && dr_on() && ((g_dr_btn[1] && C.gbind[a] == g_dr_btn[1]) || (g_dr_btn[2] && C.gbind[a] == g_dr_btn[2]) || (g_dr_btn[3] && C.gbind[a] == g_dr_btn[3])) && fabsf(g_car_speed) < 0.8f) { gt0[a] = 0; continue; } // X moves the lever here, not its game job
                if (a == GA_HANDBRAKE) { // 0.9.83: a tap puts the handbrake on until the next tap (0.9.88: the gas only with its own switch); held down it works as before
                    static u64 t0; static bool eat, was_ui; float sp = fabsf(g_car_speed); bool old = g_hb_on; static u64 hb_car[2]; if (g_hb_on && in_car_a) { if (!hb_car[0] && !hb_car[1]) { hb_car[0] = g_kv_a; hb_car[1] = g_kv_b; } else if ((g_kv_a || g_kv_b) && (hb_car[0] != g_kv_a || hb_car[1] != g_kv_b)) g_hb_on = 0; } if (!g_hb_on) hb_car[0] = hb_car[1] = 0;
                    if (!g_hb_tog) { g_hb_on = 0; eat = false; } else if (!in_car_a) eat = false;
                    else if (g_ui_open) { eat = dn; was_ui = true; }
                    else { if (was_ui) { was_ui = false; eat = dn; } if (dn && !dn0 && dr_on() && C.gbind[a] == g_dr_btn[0] && (g_dr_x || (g_dr_btn[1] && g_sel != 1 && sp < 0.8f && (g_sel == 0 || pedal_n(1) > 0.08f)))) eat = true; if (dn && !dn0 && !eat) { t0 = tn; if (g_hb_on) { g_hb_on = 0; eat = true; } }
                        if (dn && !eat && sp < 0.3f && tn - t0 > 60) { g_hb_on = 1; eat = true; }                      // stopped with it pulled: stays on
                        if (!dn && dn0 && !eat && tn - t0 < 300) g_hb_on = 1; if (!dn) eat = false;
                        if (g_hb_on && g_hb_gas && pt > 0.2f) g_hb_on = 0; }
                    if (old != (g_hb_on != 0)) mlog("handbrake: %s at %.1f m/s", g_hb_on ? "held" : "off", sp);
                    if ((dn && !(eat && !g_hb_on)) || (g_hb_on && in_car_a)) in.pad_btn |= GA_PAD[a]; continue; }
                u64 e = tn - gt0[a];
                // 0.9.46: indicators in first person need a longer press (90 ms only clicked on and straight off)
                u64 tap = (a == GA_IND_L || a == GA_IND_R) ? (u64)g_ind_ms[g_fov_view == 3 ? 1 : 0] : 90;
                if (gt0[a] == tn && (a == GA_IND_L || a == GA_IND_R)) InterlockedExchange(&g_ind_hit[a == GA_IND_R], 1);
                if (dn && gt0[a] == tn && (a == GA_IND_L || a == GA_IND_R)) mlog("indicator: %s, %s view, pad D-pad tap %llu ms", a == GA_IND_L ? "left" : "right", g_fov_view == 3 ? "first person" : g_fov_view == 1 ? "third person" : "other", tap);
                bool on = GA_MODE[a] == 0 ? dn : GA_MODE[a] == 1 ? (gt0[a] && e < tap) : GA_MODE[a] == 2 ? (gt0[a] && (e < 70 || (e >= 150 && e < 220))) : false;
                if (GA_VK[a]) { // keyboard tap: key down on press, up 60 ms later
                    static bool kdown[GA_COUNT];
                    if (dn && e < 60 && !kdown[a] && game_focused()) { INPUT ki = {0}; ki.type = INPUT_KEYBOARD; ki.ki.wScan = (WORD)MapVirtualKeyW(GA_VK[a], MAPVK_VK_TO_VSC); ki.ki.dwFlags = KEYEVENTF_SCANCODE; SendInput(1, &ki, sizeof ki); kdown[a] = true; }
                    if (kdown[a] && e >= 60) { INPUT ki = {0}; ki.type = INPUT_KEYBOARD; ki.ki.wScan = (WORD)MapVirtualKeyW(GA_VK[a], MAPVK_VK_TO_VSC); ki.ki.dwFlags = KEYEVENTF_SCANCODE | KEYEVENTF_KEYUP; SendInput(1, &ki, sizeof ki); kdown[a] = false; }
                    continue;
                }
                if (GA_MODE[a] == 3 && gt0[a]) {
                    if (gprev[GA_RADIO]) on = e < 90;                      // radio menu already open by the Radio button
                    else { if (e < 800) in.pad_btn |= 0x0004; on = e >= 450 && e < 540; } // open it, press, close
                }
                if (on) in.pad_btn |= GA_PAD[a];
                { static bool lbp; if (a == GA_LOOKBACK && dn != lbp) { lbp = dn; if (dn) mlog("lookback: wheel button pressed (pad R3)"); } }
                if (dn && a == GA_LOOKLEFT) in.look_x = -1; if (dn && a == GA_LOOKRIGHT) in.look_x = 1;
                // 0.9.38: the R3 reports its D-pad as plain buttons (no POV hat in 0.9.37's log) - bind them here
                if (dn && g_dpad_look) { if (a == GA_CAM_LEFT) in.look_x = -1; if (a == GA_CAM_RIGHT) in.look_x = 1;
                                         if (a == GA_CAM_UP) in.look_y = 1; if (a == GA_CAM_DOWN) in.look_y = -1; }
              } }
            if (g_hbx_v > 0.35f && in_car_a) in.pad_btn |= GA_PAD[GA_HANDBRAKE]; // a USB handbrake, past a third of its travel
            if (g_hb_rev) in.pad_btn &= ~GA_PAD[GA_HANDBRAKE]; // 0.9.90: held by hold_tick meanwhile
            // 0.9.37: the wheel's D-pad (POV hat) turns the camera like a pad's right stick - what the Larp build did on its
            // own (it read the wheel's hat); VODKA doesn't, so MT6 does it. Not in ikt's MT: menu option, ini dpad_look.
            if (g_dpad_look) { for (int d = 0; d < g_ndev; d++) if (g_dev[d].wheel && g_dev[d].ok) {
                DWORD pv = g_dev[d].st.rgdwPOV[0];
                if (LOWORD(pv) != 0xFFFF && pv < 36000) { float ang = pv * (3.14159265f / 18000.0f);
                    in.look_x = sinf(ang); in.look_y = cosf(ang);
                    static DWORD lastpv = 0xFFFFFFFF; if (pv != lastpv) { lastpv = pv; mlog("dpad look: wheel hat %lu -> camera %.2f %.2f", pv, in.look_x, in.look_y); }
                    break; } } }
            { // 0.9.41: does the game take the virtual pad? (its own THROTTLE should follow the trigger MT6 sends)
              static u64 miss_t, ok_t, wake_t; u64 tn = now_ms(); bool seated = in_car_a && g_struct_ctl;
              float sent = pt > 0.01f ? C.pedal_adz + (1 - C.pedal_adz) * pt : 0;
              if (seated && sent > 0.4f && tn - wake_t > 400) {
                  if (g_ch_orig[1] < 0.05f) { ok_t = 0; if (!miss_t) miss_t = tn; if (!g_vpad_ignored && tn - miss_t > 1500) { g_vpad_ignored = 1;
                      mlog("vpad: the game has not taken the virtual pad yet (its THROTTLE stays 0 while MTVI sends %.2f)", sent);
} }
                  else if (fabsf(g_ch_orig[1] - sent) < 0.2f) { miss_t = 0; if (!ok_t) ok_t = tn; if (g_vpad_ignored && tn - ok_t > 600) { g_vpad_ignored = 0; mlog("vpad: the game takes the virtual pad again - fallback off"); } } }
              else miss_t = 0;
              // 0.9.43: the keyboard fallback is off - LarpCity ignores injected keys while a pad is in use, and since 0.9.42
              // the virtual pad sits in the slot the game listens to. It only ever fired for ~1 s after switching from the
              // controller to the wheel (the port notices a newly plugged pad once a second). Detection stays, as a log line.
              bool fb = !g_xi_hooked && game_focused(); // 0.9.61: no virtual pad on this layer (LMB): keyboard fallback for engine start + wheel buttons
              // engine still off with the gas down: a short W (the port's keyboard throttle) wakes it, like a pad's trigger
              { static bool w; bool want = fb && pt > 0.3f && g_show_rpm < 100.0f && (tn - wake_t < 250 || tn - wake_t > 2000);
                if (want && !w && tn - wake_t > 2000) { wake_t = tn; if (!g_stalled) g_stall_req = 3; mlog("vpad fallback: engine off with the gas down - W tap + engine on (native)"); } // 0.9.67: LMB 0.7 ignores the W tap (keyboard_driving off) - start it through the game itself
                bool on = want && tn - wake_t < 250; if (on != w) { key_set('W', on); w = on; } }
              // wheel buttons -> the port's keyboard bindings (LarpCity controls.ini / VODKA bindings.ini defaults)
              bool kb = fb && tn - g_po_t > 500; // 0.9.72: a DualSense carries the buttons + camera itself (ds_overlay) - keys and mouse only without one
              static const struct { unsigned short bit; u8 vk_larp, vk_vodka; } KM[] = {
                  {0x0001, VK_UP, VK_UP}, {0x0002, VK_DOWN, VK_DOWN}, {0x0004, VK_LEFT, VK_LEFT}, {0x0008, VK_RIGHT, VK_RIGHT},
                  {0x0010, VK_ESCAPE, VK_ESCAPE}, {0x0020, 'V', 'V'}, {0x0040, 'G', VK_CONTROL}, {0x0080, 'C', 'C'},
                  {0x0100, VK_TAB, VK_TAB}, {0x0200, 'Q', 'Q'}, {0x1000, VK_SPACE, VK_SPACE}, {0x2000, 'H', 'H'}, {0x8000, 'F', 'F'} };
              if (g_teq) { bool look = g_lookback || (in.pad_btn & 0x0080), horn = (in.pad_btn & 0x0040) != 0;
                  if (kb && horn) g_nc_t[0] = tn; if (kb && look) g_nc_t[1] = tn;
                  key_set('N', kb && horn && g_nc_ok[0] < 0);
                  static u64 ct; bool c = kb && look && g_nc_ok[1] < 0; if (c && !ct) ct = tn; if (!c && ct && tn - ct > 1200) ct = 0; key_set('C', ct != 0); } // never a tap
              for (size_t k = 0; k < sizeof KM / sizeof *KM; k++) if (!g_teq || !(KM[k].bit & 0x00C0)) key_set((g_host_vodka || !g_xi_hooked) ? KM[k].vk_vodka : KM[k].vk_larp, kb && (in.pad_btn & KM[k].bit)); // LMB gets VODKA's key layout (bindings.ini)
              { static bool lbk; bool lb = kb && g_lookback && !g_teq; if (lb != lbk) { key_set('C', lb); lbk = lb; } }
              // camera turn (wheel D-pad / look buttons) -> relative mouse moves
              { static u64 mt; float dt = mt ? (tn - mt) / 1000.0f : 0; mt = tn; if (dt > 0.1f) dt = 0.1f;
                if (kb && (in.look_x != 0 || in.look_y != 0) && dt > 0) { static float ax, ay; ax += in.look_x * 900.0f * dt; ay += -in.look_y * 600.0f * dt;
                    INPUT mi = {0}; mi.type = INPUT_MOUSE; mi.mi.dx = (LONG)ax; mi.mi.dy = (LONG)ay; mi.mi.dwFlags = MOUSEEVENTF_MOVE;
                    if (mi.mi.dx || mi.mi.dy) { SendInput(1, &mi, sizeof mi); ax -= mi.mi.dx; ay -= mi.mi.dy; } } } }
            in.clutch = clu;
            in.active = true;
        } else if (g_src == SRC_PAD) { // controller: the assists act on the real triggers
            float pt = g_xrt, pb = g_xlt, clu = act_down(B_CLUTCH) || h_neutral ? 1.0f : 0.0f;
            assists(&pt, &pb, &clu, cc_edge, in_car_a);
            g_pad_thr = pt; g_pad_brk = pb; g_pad_ovr = in_car_a && C.enabled; in.clutch = clu;
        } else { float pt = 0, pb = 0, clu = h_neutral ? 1.0f : 0.0f; assists(&pt, &pb, &clu, cc_edge, in_car_a); in.clutch = clu; }
        for (int b = 0; b < B_COUNT; b++) in.btn[b] = act_down(b);
        if (in.btn[B_CLUTCH] && in.clutch < 1) in.clutch = 1;
        if (g_wz_autostart && now_ms() > g_wz_autostart) { g_wz_autostart = 0; if (!C.wheel_cal) wz_start(); }
        // ---- setup wizard ----
        if (g_wz) {
            u64 t = now_ms(), el = t - g_wz_t0;
            int step = g_wz;
            bool newbtn = false; int nb = -1;
            for (int d = 0; d < g_ndev; d++) if (g_dev[d].wheel && g_dev[d].ok)
                for (int b = 0; b < 128; b++) if ((g_dev[d].st.rgbButtons[b] & 0x80) && !prevbtn[d][b]) { newbtn = true; nb = d * 128 + b; }
            #define WZ_NEXT(n) do { g_wz = (n); g_wz_t0 = t; wz_cand = -1; } while (0)
            if (step == WZ_CENTER && el > 1500) {
                for (int i = 0; i < 32; i++) { wz_rest[i] = axis_raw(i); wz_ext[i] = wz_rest[i]; wz_min[i] = wz_max[i] = wz_rest[i]; wz_first[i] = 0; }
                WZ_NEXT(g_wz_only ? g_wz_only : WZ_STEER);
            } else if (step == WZ_STEER) {
                int best = -1; long bestr = 0;
                for (int i = 0; i < 32; i++) {
                    if (!(i / 8 < g_ndev && g_dev[i / 8].wheel)) continue;
                    long r = axis_raw(i);
                    if (r < wz_min[i]) wz_min[i] = r; if (r > wz_max[i]) wz_max[i] = r;
                    if (!wz_first[i] && labs(r - wz_rest[i]) > 6000) wz_first[i] = r > wz_rest[i] ? 1 : -1;
                    if (wz_max[i] - wz_min[i] > bestr) { bestr = wz_max[i] - wz_min[i]; best = i; }
                }
                wz_cand = best;
                if (best >= 0 && wz_max[best] - wz_rest[best] > 8000 && wz_rest[best] - wz_min[best] > 8000 && labs(axis_raw(best) - wz_rest[best]) < 2500) {
                    C.ax_steer = best; C.inv_steer = wz_first[best] > 0; // the first turn was to the LEFT
                    C.steer_min = (int)wz_min[best]; C.steer_max = (int)wz_max[best]; C.steer_center = (int)wz_rest[best];
                    mlog("wizard: steering axis %d invert %d min %d centre %d max %d", best, C.inv_steer, C.steer_min, C.steer_center, C.steer_max);
                    for (int i = 0; i < 32; i++) wz_ext[i] = wz_rest[i];
                    if (g_wz_only) WZ_NEXT(WZ_DONE); else WZ_NEXT(WZ_THR);
                } else if (el > 40000) { if (g_wz_only) WZ_NEXT(WZ_DONE); else WZ_NEXT(WZ_THR); }
            } else if (step == WZ_THR || step == WZ_BRK || step == WZ_CLU) {
                for (int i = 0; i < 32; i++) {
                    if (!(i / 8 < g_ndev && g_dev[i / 8].wheel) || i == C.ax_steer) continue;
                    if (step >= WZ_BRK && i == C.ax_throttle) continue;
                    if (step == WZ_CLU && i == C.ax_brake) continue;
                    long d = axis_raw(i) - wz_rest[i];
                    if (labs(d) > labs(wz_ext[i] - wz_rest[i])) wz_ext[i] = axis_raw(i);
                    if (wz_cand < 0 && labs(d) > 20000) wz_cand = i;
                }
                if (wz_cand >= 0 && labs(axis_raw(wz_cand) - wz_rest[wz_cand]) < 5000) {
                    int ax = wz_cand, rest = (int)wz_rest[ax], full = (int)wz_ext[ax];
                    if (step == WZ_THR) { C.ax_throttle = ax; C.thr_rest = rest; C.thr_full = full; }
                    if (step == WZ_BRK) { C.ax_brake = ax; C.brk_rest = rest; C.brk_full = full; }
                    if (step == WZ_CLU) { C.ax_clutch = ax; C.clu_rest = rest; C.clu_full = full; wz_got_clutch = 1; }
                    mlog("wizard: step %d axis %d rest %d full %d", step, ax, rest, full);
                    for (int i = 0; i < 32; i++) wz_ext[i] = wz_rest[i];
                    WZ_NEXT(g_wz_only ? WZ_DONE : step + 1);
                } else if (el > 40000 || (step == WZ_CLU && newbtn && wz_cand < 0)) WZ_NEXT(g_wz_only ? WZ_DONE : step + 1);
            } else if (step == WZ_UP || step == WZ_DOWN) {
                if (newbtn && el > 300) {
                    int k = step == WZ_UP ? B_UP : B_DOWN; C.bind[CL_WHEEL][k].type = 2; C.bind[CL_WHEEL][k].code = nb;
                    mlog("wizard: %s = wheel button %d", ACT_NAME[k], nb); WZ_NEXT(step + 1);
                } else if (el > 40000) WZ_NEXT(step + 1);
            } else if (step == WZ_DONE) {
                C.wheel_cal = 1; C.wheel_pad = 1; C.use_clutch_pedal = wz_got_clutch; cfg_save();
                g_wz = WZ_OFF; g_wz_only = 0; g_wz_msg = 1; mlog("wizard: done");
            }
            in.active = false; // the car doesn't move while setting up
            memset(in.btn, 0, sizeof in.btn);
        }
        // ---- force feedback: a port of MT's WheelInput::PlayFFBGround (SAT from slip angle + friction by speed + detail + soft lock + collision) ----
        static int ffb_div; static bool ffb_zeroed;
        if (g_ffb_dev >= 0 && ++ffb_div >= 2) {
            ffb_div = 0;
            bool in_car = C.enabled && g_player && g_in_veh && now_ms() - g_player_seen < 400;
            bool wheel_on = !C.auto_src || g_src == SRC_WHEEL;
            if (!C.ffb || !wheel_on || g_wz || !in_car) { // on foot / menu / setup: wheel completely free, like MT
                if (!ffb_zeroed) { ffb_play(0, 0); ffb_visc(0); ffb_spring_set(0, 0, 0); ffb_rumble(0, 50000); ffb_zeroed = true; }
            } else {
                ffb_zeroed = false;
                float gain = C.ffb_gain / 100.0f;
                Phys ph; AcquireSRWLockShared(&g_dtlock); ph = g_phys; ReleaseSRWLockShared(&g_dtlock);
                bool phys_ok = now_ms() - ph.t < 300;
                float vf = 0, vl = 0, yaw = 0, sp = 0;
                if (phys_ok) {
                    vf = ph.vel[0] * ph.fwd[0] + ph.vel[1] * ph.fwd[1] + ph.vel[2] * ph.fwd[2];
                    vl = ph.vel[0] * ph.right[0] + ph.vel[1] * ph.right[1] + ph.vel[2] * ph.right[2];
                    yaw = ph.ang[0] * ph.up[0] + ph.ang[1] * ph.up[1] + ph.ang[2] * ph.up[2];
                    sp = sqrtf(vf * vf + vl * vl);
                }
                // --- SAT (MT calculateSat): front tyre slip angle -> slip ratio -> force ---
                float sat = 0;
                static float alpha_f; static u64 last_pt;
                if (phys_ok && ph.t != last_pt) {
                    last_pt = ph.t;
                    // front wheel angle (rad, + right): the bicycle-model equivalent of both wheels (Ackermann: cot average)
                    float tl = tanf(ph.steer_l), tr = tanf(ph.steer_r), delta;
                    if (fabsf(tl) > 1e-4f && fabsf(tr) > 1e-4f && tl * tr > 0) delta = atanf(2.0f * tl * tr / (tl + tr)); else delta = 0.5f * (ph.steer_l + ph.steer_r);
                    g_delta = delta;
                    // distance CG -> front axle differs per car: learn it while driving slowly (tyres don't slip at low speed)
                    if (vf > 2.0f && vf < 7.0f && fabsf(yaw) > 0.15f && fabsf(delta) > 0.03f) {
                        float Le = (vl - vf * tanf(delta)) / yaw;
                        if (Le > 0.2f && Le < 2.5f) { g_front_l = g_front_l * 0.97f + Le * 0.03f; g_front_n++; }
                    }
                    float vlf = vl - yaw * g_front_l;                             // lateral speed at the front axle
                    float avf = fabsf(vf) < 0.5f ? 0.5f : fabsf(vf);
                    float beta = atan2f(vlf, avf);
                    float alpha = vf >= 0 ? beta - delta : -(beta + delta);
                    alpha_f = alpha_f * 0.5f + alpha * 0.5f; g_alpha_f = alpha_f;
                }
                if (phys_ok) {
                    float velFac = mapf(sp, 0.5f, 2.0f, 0.0f, 1.0f); if (velFac < 0) velFac = 0; if (velFac > 1) velFac = 1;
                    float opt = C.slip_opt / 57.29578f; if (opt < 0.01f) opt = 0.01f;
                    float slip_sat = -C.sat * 10000.0f * mt_slip_ratio(alpha_f, opt) * velFac; // + = pushes left (MT/DirectInput sign)
                    // below ~10 m/s and in reverse the measured slip angle is not reliable in GTA VI (the game helps the car turn),
                    // so blend into a plain caster return there: always towards the centre, grows with the wheel angle
                    float d = g_delta / 0.5f; if (d > 1) d = 1; if (d < -1) d = -1;
                    float cs = sp / 8.0f; if (cs > 1) cs = 1;             // 0.9.60: back to 0.9.58 (0.9.59's sp/3 pulled the wheel to one side at walking pace)
                    float caster = C.sat * 4500.0f * d * cs;
                    float wgt = vf > 0 ? (vf - 4.0f) / 8.0f : 0; /* 0.9.60: back to 0.9.58 (slip unreliable at low speed) */ if (wgt < 0) wgt = 0; if (wgt > 1) wgt = 1;
                    sat = sat_gam(wgt * slip_sat + (1 - wgt) * caster);
                    if (C.adf > 0 && sat != 0) sat = sat > 0 ? mapf(sat, 0, 10000, (float)C.adf, 10000) : mapf(sat, -10000, 0, -10000, (float)-C.adf);
                }
                // --- detail (MT calculateDetail): 1000 * DetailMult * (-compSpeed[FL] + compSpeed[FR]) ---
                float det = 0;
                if (phys_ok && ph.nw >= 3) {
                    static float lc0, lc1, ldet; static double lct;
                    if (ph.ts != lct) {
                        float dtc = (float)(ph.ts - lct);
                        float raw = (dtc > 0.001f && dtc < 0.1f) ? 1000.0f * C.detail * (-(ph.comp[0] - lc0) / dtc + (ph.comp[1] - lc1) / dtc) : 0;
                        // keep only quick bumps: the body rolling when you steer also moves the suspension, and fed back to the
                        // wheel it pushed it further into the turn (wheel ran lock to lock at low speed). Remove the slow part.
                        static float slow; float k = dtc > 0 && dtc < 0.1f ? dtc / (0.15f + dtc) : 1.0f;
                        slow += (raw - slow) * k;
                        float spf = sp / 5.0f; if (spf > 1) spf = 1;             // no road to feel when standing still
                        ldet = (raw - slow) * spf;
                        lc0 = ph.comp[0]; lc1 = ph.comp[1]; lct = ph.ts;
                    }
                    det = ldet;
                }
                { static float pk; static u64 pkt; if (fabsf(det) > pk || now_ms() - pkt > 1000) { pk = fabsf(det); pkt = now_ms(); } g_det_dbg = pk; g_sat_dbg = sat; }
                if (det > C.detail_lim) det = (float)C.detail_lim; if (det < -C.detail_lim) det = (float)-C.detail_lim;
                // --- damper (MT calculateDamper, gain 50) ---
                float dmp = mapf(fabsf(vf), 0, C.damp_speed > 0.1f ? C.damp_speed : 0.1f, C.damp_max, C.damp_min);
                if (dmp < C.damp_min) dmp = C.damp_min; if (dmp > C.damp_max * 2) dmp = C.damp_max * 2;
                // MT's "damper" is a friction effect. Friction makes the wheel stick-slip when it returns by itself (jerky, slow),
                // so once the car rolls, hand most of it to a smooth viscous damper; parked it stays friction (heavy, still).
                float roll = sp / 3.0f; if (roll > 1) roll = 1;
                int dmpi = (int)(dmp * 50.0f * (1.0f - 0.35f * roll) * (gain > 1 ? 1 : gain));
                float visc_extra = dmp * 50.0f * 0.25f * roll;
                int total = (int)((sat + det) * gain);
                if (C.ffb_model == 1 && phys_ok) {
                    // ---- MT 5.9 force feedback (FFBv3), rebuilt from its settings and changelog: main force from the front tyres'
                    // lateral force, vertical load for surface shape and weight transfer, tyre scrub + rack resistance + viscous damping
                    // instead of friction. Torques in Nm are scaled by the wheelbase's rated torque (WheelbaseMaximumTorqueNm).
                    static double lts; static float lvl, lyaw, ary, adot, lp1, lp10, lploadf, loadref, lsall, lfront; static bool loadinit;
                    float nm2di = 10000.0f / (C.v3_maxnm > 0.5f ? C.v3_maxnm : 3.9f);
                    if (ph.ts != lts) {
                        float dt = (float)(ph.ts - lts);
                        if (dt > 0.001f && dt < 0.1f) {
                            float dvl = (vl - lvl) / dt, dyaw = (yaw - lyaw) / dt;
                            float ay = dvl - yaw * vf - g_front_l * dyaw;                 // lateral accel at the front axle (+ right)
                            float k = dt / (0.03f + dt); ary += (ay - ary) * k;            // ~30 ms smoothing
                            // MT V3: front tyres' lateral force. Smoothed a little (40 ms) - a tyre landing after a bump spikes it
                            float ff = ph.nw >= 2 ? ph.flat[0] + ph.flat[1] : 0; g_ffront += (ff - g_ffront) * (dt / (0.04f + dt));
                            // the car's mass from its own forces: all four tyres' lateral force = mass x lateral acceleration
                            if (g_mass_car != g_player) { g_mass_car = g_player; g_msxy = g_msyy = 0; g_mass = 1500.0f; g_lsum = 0; g_load_ok = 0; g_load_bad = 0; g_mass_lat = 0; g_front_static = 5500.0f; g_front_ratio = 1.0f; }
                            { // 0.9.64: the game's own tyre loads. Their sum is m*g (gravity holds on average), so the mass is exact within
                              // ~2 s instead of being learned in corners; the front axle's share vs. its parked share = weight transfer.
                              float L4 = 0, Lf = 0; for (int i = 0; i < ph.nw && i < 4; i++) L4 += ph.load[i]; if (ph.nw >= 2) Lf = ph.load[0] + ph.load[1];
                              if (ph.nw >= 2 && L4 > 1000.0f && L4 < 400000.0f && Lf >= 0) {
                                  if (!g_load_ok) { g_lsum = L4; g_front_static = Lf > 500.0f ? Lf : L4 * 0.5f; g_load_ok = 1; }
                                  g_lsum += (L4 - g_lsum) * (dt / (8.0f + dt));  // 8 s: bumps and landings average out
                                  float m = g_lsum / 9.81f; if (ph.nreal == 4 && !g_load_bad && m > 300.0f && m < 40000.0f) g_mass = m; // 6-wheel trucks: 4 of 6 read, not the whole weight
                                  g_front_static += (Lf - g_front_static) * (dt / ((sp < 0.5f ? 1.0f : 60.0f) + dt));   // 0.9.65: static front load - fast parked, 60 s while driving (10 s drifted with braking: 11.5k-13.1k N on the Dubsta)
                                  float share = g_front_static / (g_lsum > 1 ? g_lsum : 1), want = share * g_lsum;
                                  float r = want > 100.0f ? Lf / want : 1.0f; g_front_ratio += (r - g_front_ratio) * (dt / (0.159f + dt)); } } // 1 Hz like MT's NormalLoadLowerCrossHz: bumps don't shake the rim } }
                            float sall = 0; for (int i = 0; i < ph.nw && i < 4; i++) sall += ph.flat[i];
                            lsall += (sall - lsall) * (dt / (0.159f + dt));                 // 0.9.47: 1 Hz low-pass, like MT's NormalLoadLowerCrossHz
                            lfront += (ff - lfront) * (dt / (0.159f + dt));                 // 0.9.52: same, front axle only
                            float ayc = dvl - yaw * vf;
                            if (sp > 5.0f && fabsf(ayc) > 2.0f && fabsf(ayc) < 15.0f) { g_msxy += fabsf(sall) * fabsf(ayc); g_msyy += ayc * ayc;
                                if (g_msyy > 400.0f) { float m = g_msxy / g_msyy; g_mass_lat = m; if ((!g_load_ok || g_load_bad || ph.nreal != 4) && m > 500.0f && m < 6000.0f) g_mass = m; }
                                if (g_msyy > 20000.0f) { g_msxy *= 0.5f; g_msyy *= 0.5f; } }
                            // 0.9.64: every car checks its own tyre loads against an independent mass (cornering forces = mass x lateral accel).
                            // Agree within 20% -> loads used; disagree (odd car, trailer, broken read) -> this car falls back to the old way.
                            if (g_load_ok && ph.nreal == 4 && g_msyy > 2500.0f && g_load_chk != g_player) { // 0.9.67: wait for more corners (one car read x1.31 after the first bend)
                                float ml = g_lsum / 9.81f, r = g_mass_lat > 1 ? ml / g_mass_lat : 0; g_load_chk = g_player;
                                g_load_bad = !(r > 0.7f && r < 1.45f);
                                mlog("loadcheck: car %llx  mass from tyre loads %.0f kg, from cornering %.0f kg (x%.2f), front share %.0f%% -> %s", (unsigned long long)g_player, ml, g_mass_lat, r,
                                     100.0f * g_front_static / (g_lsum > 1 ? g_lsum : 1), g_load_bad ? "MISMATCH, old FFB for this car" : "OK, real loads in use");
                                if (g_load_bad) g_mass = g_mass_lat; }
                            // vertical load: front right minus front left suspension (surface shape) and both (weight transfer)
                            float diff = ph.comp[1] - ph.comp[0], sum = ph.comp[0] + ph.comp[1];
                            lp1 += (diff - lp1) * (dt / (0.159f + dt)); lp10 += (diff - lp10) * (dt / (0.0159f + dt));
                            if (!loadinit) { loadref = sum; loadinit = true; }
                            loadref += (sum - loadref) * (dt / (5.0f + dt));                // slow reference = static load
                            lploadf += ((sum - loadref) - lploadf) * (dt / (0.159f + dt));
                        }
                        lvl = vl; lyaw = yaw; lts = ph.ts; road_feel_step(&ph, sp);
                    }
                    float x = fabsf(g_alpha_f) / (C.slip_opt / 57.29578f);          // understeer: past the optimum the force fades
                    bool loose_f = ph.nw >= 2 && !mat_paved(ph.mat[0]) && !mat_paved(ph.mat[1]);
                    int nloose = 0; for (int i = 0; i < ph.nw && i < 4; i++) if (!mat_paved(ph.mat[i])) nloose++;
                    float us_end = loose_f ? C.v3_loose_us_end : C.v3_us_end;          // MT: LooseSurfaceUndersteerFadeEnd
                    float fade = x <= 1 ? 1.0f : mapf(x, 1.0f, us_end > 1.01f ? us_end : 1.01f, 1.0f, C.v3_us_min);
                    { float fl = C.v3_us_min > C.post_min ? C.v3_us_min : C.post_min; if (fade < fl) fade = fl; } // 0.9.59: keeps at least PostOptSlipMin (MT V2: 0.5) at full lock
                    // 0.9.47: MT 5.9 has no load multiplier on the main force (read from its own ffb-telemetry CSV). MT6's one scaled
                    // corner force by 0.58-1.42 at random (front suspension sum) - corners felt light or odd. Off: like MT.
                    // 0.9.64: real front-axle load. Tyre aligning torque grows with the load (longer contact patch): trail-braking
                    // into a corner = heavier, full throttle out of it = lighter. Hard braking (~1 g) puts ~13% more on the front.
                    float load = (g_load_ok && !g_load_bad) ? 1.0f + C.v3_nl_low * clampf((g_front_ratio - 1.0f) / 0.5f, -0.6f, 0.6f)
                                           : 1.0f + C.v3_nl_low * clampf(lploadf / 0.05f, -0.6f, 0.6f);   // 0.9.53: back to 0.9.31's steering feel (user: most stable)
                    float velf = clampf(mapf(sp, 0.5f, 3.0f, 0.0f, 1.0f), 0, 1);
                    // front lateral force from the front slip angle (as MT's SAT input). The measured lateral acceleration
                    // used before reached the rim ~0.2 s late (game steering smoothing + yaw build-up), which made the
                    // hands-off wheel oscillate at 60+ km/h. Linear up to the optimum slip, scaled to MT's LatAcc settings.
                    // MT V3 (ikt): normalized = front tyres' lateral force / (mass x LatAccFull) x 10000, x SAT, x understeer.
                    // GTA VI's own tyre forces (0.9.31): before, the force came from the car's sliding computed by MT6, which
                    // jumped on bumps (rim rocked) and when the rear stepped out on the throttle (rim snapped back).
                    float wgt_s = vf > 0 ? clampf((vf - 1.0f) / 4.0f, 0, 1) : 0; /* 0.9.60: back to 0.9.58 */          // parked / reversing: caster return below
                    float mainf = C.v3_sat * (g_ffront / (g_mass * (C.v3_latacc > 1 ? C.v3_latacc : 12.0f))) * fade * load * velf * wgt_s * 10000.0f;
                    { static u64 lg; if (now_ms() - lg > 2000) { lg = now_ms(); mlog("v3: load %s front %.0f/%.0f N static %.0f ratio %.2f x%.2f | speed %.1f front tyre force %.0f N all %.0f N mass %.0f kg -> main %.0f (fade %.2f) + normal load %.0f centre %.2f", g_load_bad ? "bad" : g_load_ok ? "on" : "off", ph.nw >= 2 ? ph.load[0] : 0.0f, ph.nw >= 2 ? ph.load[1] : 0.0f, g_front_static, g_front_ratio, load, sp, g_ffront, lsall, g_mass, mainf, fade, g_nl_dbg, g_cen_dbg); } }
                    (void)ary;
                    g_nl_dbg = 0; // 0.9.53: 0.9.47's added normal-load force removed (0.9.31 feel)
                    if (loose_f) mainf *= C.v3_loose_sat;                             // MT: LooseSurfaceSATStrength
                    { // surface texture (MT SurfaceMult): loose ground shakes the rim, more with speed; road paint gives a tick
                        static u8 lastm[4]; static u64 tick_until; int paint = 0;
                        for (int i = 0; i < 2 && i < ph.nw; i++) { if (ph.mat[i] == 0x59 && lastm[i] != 0x59) paint = 1; lastm[i] = ph.mat[i]; }
                        if (paint && sp > 3) tick_until = now_ms() + 60;
                        float amp = C.v3_surface * (nloose / 4.0f) * clampf(sp / 12.0f, 0, 1) * 1800.0f;
                        float hz = clampf(8.0f + sp * 1.5f, 8, 45);
                        if (C.surf_feel > 0 && ph.nw >= 4) { // 0.9.78: each ground its own feel, on the base's own sine (the port's frame rate is too low to draw it)
                            float go = clampf(sp / 6.0f, 0, 1), ar = g_rf.surf[SF_ROUGH] * 650.0f, as = g_rf.surf[SF_SOFT] * 750.0f, al = g_rf.surf[SF_LOOSE] * 1700.0f;
                            static float grain = 1; static u64 gt; static u32 seed = 12345; if (now_ms() - gt > 90) { gt = now_ms(); seed = seed * 1664525u + 1013904223u; grain = 0.6f + 0.8f * ((seed >> 8) / 16777216.0f); }
                            if (al >= ar && al >= as) { amp = al * grain; hz = 42.0f; }            // gravel, dirt: crunch, grains not a tone
                            else if (ar >= as) { amp = ar; hz = 18.0f + (sp < 30 ? sp : 30) * 0.5f; }   // cobbles, broken tarmac: chatter
                            else { amp = as; hz = 4.0f + (sp < 25 ? sp : 25) * 0.12f; }            // grass, sand: slow wobble
                            amp *= go * C.surf_feel; }
                        if (now_ms() < tick_until) amp += C.v3_surface * 1200.0f;
                        // 0.9.66: ABS cycling / front lock-up judders the rim (~13 Hz); a lugging, stalling or cranking engine shudders it
                        if ((g_abs_act || g_lockf) && sp > 5.0f) { float a2 = C.ffb_abs * 2600.0f; if (a2 > amp) { amp = a2; hz = 13.0f; } }
                        if (g_stall_kick) { g_stall_kick = 0; ffb_collision((int)(C.detail_lim / 2)); } // MT: the stall jolts the rim
                        { u64 tn2 = now_ms(); float a3 = 0;
                          if (tn2 < g_crank_until) a3 = C.ffb_mech * 1500.0f; else if (g_stall_prog > 0.15f) a3 = C.ffb_mech * 2200.0f * clampf(g_stall_prog, 0, 1);
                          if (a3 > amp) { amp = a3; hz = tn2 < g_crank_until ? 22.0f : 9.0f; } }
                        if (C.rear_feel > 0 && g_rf.rear > 0.05f && ph.nw >= 4) { float a4 = C.rear_feel * g_rf.rear * 1800.0f; if (a4 > amp) { amp = a4; hz = 31.0f; } }
                        if (C.spin_feel > 0 && phys_ok && g_dthr > 0.2f) { float ex = 0; for (int i = 0; i < ph.nw && i < 4; i++) if (fabsf(ph.drive[i]) > 300) { float e2 = fabsf(ph.rot[i] * g_wr[i]) - fabsf(ph.wspeed[i]); if (e2 > ex) ex = e2; }
                            float a5 = C.spin_feel * 2600.0f * clampf((ex - 2.0f) / 6.0f, 0, 1); if (a5 > amp) { amp = a5; hz = 24.0f; } }
                        if (C.hum > 0 && g_show_rpm > 300) { float a6 = C.hum * (350.0f + 500.0f * clampf(g_show_share, 0, 1)) * (g_tq_share >= 0 ? 0.45f + 0.9f * clampf(g_tq_share, 0, 1.3f) : 1); if (a6 > amp) { amp = a6; hz = clampf(g_show_rpm / 60.0f * C.cyl_f / 4.0f, 10, 60); } } // half the firing rate: what a hand can feel
                        static int la = -1; if (amp > C.x_vib * 100) amp = C.x_vib * 100; int ai = (int)(amp * (gain > 1 ? 1 : gain)); if (ai < 80) ai = 0; if (abs(ai - la) > 60 || (ai == 0 && la != 0)) { la = ai; ffb_rumble(ai, (DWORD)(1000000.0f / hz)); }
                        g_mat_dbg = ph.mat[0] | (ph.mat[1] << 8) | (ph.mat[2] << 16) | ((u32)ph.mat[3] << 24);
                    }
                    float d = g_delta / 0.5f; d = clampf(d, -1, 1);                 // low-speed self-centring (caster) where tyres say little
                    float cs = clampf(sp / 10.0f, 0, 1), lowb = 1.0f - wgt_s; /* 0.9.60: back to 0.9.58 */
                    mainf += C.v3_sat * 2000.0f * d * cs * lowb;
                    { // 0.9.81, all off by default: AWD pull, front lock-up, airborne, pull into the slide
                        if (C.x_awd > 0 && phys_ok && ph.nw >= 4 && fabsf(ph.drive[0]) + fabsf(ph.drive[1]) > 300 && fabsf(ph.drive[2]) + fabsf(ph.drive[3]) > 300) mainf += C.x_awd * 1500.0f * d * clampf(g_dthr, 0, 1) * clampf(sp / 5.0f, 0, 1);
                        if (C.x_lock > 0 && g_lockf) mainf *= 1 - 0.8f * clampf(C.x_lock, 0, 1);
                        if (C.x_air > 0 && g_rf.air) mainf *= 1 - clampf(C.x_air, 0, 1);
                        if (C.x_csp > 0 && phys_ok && vf > 5) { float vlat = ph.vel[0] * ph.right[0] + ph.vel[1] * ph.right[1] + ph.vel[2] * ph.right[2], b = atan2f(vlat, vf) * 57.29578f, k = clampf((fabsf(b) - 6) / 24, 0, 1); mainf += (b < 0 ? 1 : -1) * C.x_csp * 3500.0f * k; } }
                    mainf = sat_gam(mainf);                                              // 0.9.59: MT V2's Gamma (light spring round the centre)                         // low speed / reverse: plain caster return                // soft: rolling away from full lock the rim comes back calmly
                    // 0.9.75: straight-line calm. Rim + car is a loop with a delay in it (the port runs ~30 real fps: the tyres answer a frame or
                    // two late, plus 40 ms smoothing); near the centre a stiff centring force then rocks the rim left-right on a straight.
                    // Within ~30 deg of centre and rolling: softer centring, softer bumps, more damping. Corners keep the full force.
                    static float tick_ms = 16.7f; { static double lt; if (ph.ts != lt) { float q = (float)(ph.ts - lt) * 1000.0f; lt = ph.ts; if (q > 4.0f && q < 120.0f) tick_ms += (q - tick_ms) * 0.05f; } }
                    float near_c; { float a = fabsf(wheel_deg()) / 30.0f; near_c = a >= 1 ? 0 : 1 - a * a * (3 - 2 * a); }
                    float calm = clampf(C.calm, 0, 1.5f) * near_c * clampf((sp - 4.0f) / 8.0f, 0, 1);
                    // 0.9.76: "light, not planted": on a straight the force was only ~6% of the R3 (0.2 Nm). The centring is no longer softened
                    // there (0.9.75 did) but a little stronger everywhere (12% at the default 0.5); the calm comes from damping, which is also what feels heavy.
                    float heft = clampf(C.heft, 0, 2) * clampf((sp - 1.0f) / 4.0f, 0, 1);
                    mainf *= 1.0f + 0.15f * heft;
                    { // 0.9.77 (Camacho log 22.12: 0.2-0.8 Nm at 35-45 km/h with 20-50 deg of rim, ~0.1 Nm within 15 deg): lift the small
                      // forces, leave the big ones. Heavy cars get more: MT's model divides by the mass, so a 3-ton pickup felt like a hatchback.
                      float x = fabsf(mainf) / 10000.0f; x = x > 1 ? 0 : (1 - x) * (1 - x);
                      float mw = clampf(0.4f * (g_mass / 1800.0f - 1.0f), -0.08f, 0.25f);
                      mainf *= 1.0f + (0.25f + mw) * heft * x;
                      // crawling (5-40 km/h) the tyres say little: at full lock only ~0.3 Nm. More caster return there - weight that also straightens the rim.
                      mainf += 1300.0f * heft * d * clampf(sp / 3.0f, 0, 1) * clampf((12.0f - sp) / 7.0f, 0, 1); }
                    // the weight comes mostly from the force that also brings the rim back
                    { // the main force may not jump: limits the snap when a corner ends or the car pulls away at full lock
                        static float mf; static u64 mft; u64 tn = now_ms(); float dts = mft ? (tn - mft) / 1000.0f : 0; mft = tn;
                        if (dts > 0.1f) dts = 0.1f; float lim = 25000.0f * dts;    // full scale in 0.4 s at most
                        if (mainf > mf + lim) mainf = mf + lim; else if (mainf < mf - lim) mainf = mf - lim; mf = mainf; }
                    g_cen_dbg = 0; // 0.9.52: 0.9.51's 0.3 s centre smoothing removed - a late centring force makes the rim wander slowly
                    float surf = C.v3_nl_mid * (lp10 - lp1) * 120000.0f * clampf(sp / 5.0f, 0, 1);    // bumps 1-10 Hz
                    surf += C.v3_susp * det;                                         // old suspension effect (0 = off, like MT)
                    { // 0.9.46: hitting a rock set the suspension bouncing and the rim was pushed left-right-left at up to half force.
                      // Bumps keep their knock (rise in ~80 ms) but can't rattle the rim: capped at 25% and slew-limited.
                      static float sf_; static u64 sft; u64 tn = now_ms(); float dts = sft ? (tn - sft) / 1000.0f : 0; sft = tn;
                      if (dts > 0.1f) dts = 0.1f; float lim = 30000.0f * dts;
                      surf *= 1.0f - 0.45f * calm;                                 // 0.9.75
                      surf = clampf(surf, -2500.0f, 2500.0f);
                      if (surf > sf_ + lim) surf = sf_ + lim; else if (surf < sf_ - lim) surf = sf_ - lim; sf_ = surf; }
                    float road_k = 1.0f; // 0.9.78: kerbs, landings, crests, wet and soft ground
                    if (ph.nw >= 4) {
                        u64 tn = now_ms(); float kf = clampf(C.kerb_feel, 0, 2);
                        if (kf > 0) {
                            float age = (float)(tn - g_rf.kick_t); // DirectInput sign: + pushes left, so a kick to the right is negative
                            if (g_rf.kick_t && age < 400) { surf *= 1.0f - (kf > 1 ? 1 : kf) * expf(-age / 120.0f); surf += clampf(-g_rf.kick_f * kf * 5000.0f, -3000.0f, 3000.0f) * expf(-age / 60.0f); }
                            float ta = (float)(tn - g_rf.thump_t) / 1000.0f;
                            if (g_rf.thump_t && ta < 0.15f) surf += clampf(g_rf.thump_f * kf * C.thump * 4000.0f, 0, 2500.0f) * sinf(ta * 22.0f * 6.2831853f) * expf(-ta / 0.045f);
                            road_k *= 1.0f - (1.0f - clampf(g_rf.light, 0.6f, 1.0f)) * (kf > 1 ? 1 : kf) * clampf(C.crest, 0, 1); }
                        road_k *= 1.0f - 0.12f * clampf(C.surf_feel, 0, 1) * g_rf.surf[SF_SOFT]; }
                    road_k *= wet_factor(sp);
                    // tyre scrub: parked, the tyres twist like a stiff spring until they break away; it relaxes as the car rolls
                    float wdeg = wheel_deg(), scrub = 0;
                    float tyre_deg = wdeg * (C.soft_lock > 0 ? 66.0f / C.soft_lock : 0.07f); // ~33 deg of tyre at full lock
                    static float anchor; static bool ainit; if (!ainit) { anchor = tyre_deg; ainit = true; }
                    if (C.v3_scrub) {
                        float off = tyre_deg - anchor, tq = C.v3_scrub_k * off;
                        if (fabsf(tq) > C.v3_scrub_brk) { tq = tq > 0 ? C.v3_scrub_brk : -C.v3_scrub_brk; anchor = tyre_deg - tq / C.v3_scrub_k; }
                        anchor += (tyre_deg - anchor) * clampf(sp * 0.008f / C.v3_scrub_relax, 0, 1); // relaxes with distance travelled
                        float sf = clampf(mapf(sp, C.v3_scrub_full, C.v3_scrub_zero, 1.0f, 0.0f), 0, 1);
                        // run it on the wheel's own spring: as a computed force it lagged and set the parked rim shaking
                        float k_unit = C.v3_scrub_k * (C.soft_lock > 0 ? 66.0f / C.soft_lock : 0.07f) * nm2di;   // force per rim degree
                        float coef = k_unit * (C.wheel_range * 0.5f);                                            // per half range
                        float g1 = gain > 1 ? 1 : gain;
                        float anchor_w = anchor / (C.soft_lock > 0 ? 66.0f / C.soft_lock : 0.07f);                // rim degrees
                        int soff = (int)(anchor_w / (C.wheel_range * 0.5f) * 10000.0f); if (C.inv_steer) soff = -soff;
                        float satv = C.v3_scrub_brk * nm2di * 0.65f * ((g_load_ok && !g_load_bad) ? clampf(powf(clampf(g_front_static / 5500.0f, 0.4f, 3.0f), C.park_load), 0.85f, 1.2f) : 1.0f); // 0.9.64: heavier front axle = heavier parked  // 0.9.51: was 0.35 - parked steering felt light even at 3 Nm (1 Nm reached); now ~2 Nm at 3 Nm                                             // base springs can't be as stiff: keep it gentle
                        ffb_spring_set(soff, (int)(coef * sf * g1), (int)(satv * sf * g1));
                        // 0.9.81: the base's spring tops out at about 22 (of 10000) per rim degree, so above ~1.9 the "standstill weight" slider
                        // did next to nothing. What is asked beyond that now comes from a force worked out here, plus the base's own friction.
                        { float lf = (g_load_ok && !g_load_bad) ? clampf(powf(clampf(g_front_static / 5500.0f, 0.4f, 3.0f), C.park_load), 0.8f, 1.6f) : 1, pk = C.v3_scrub_brk * lf - 1.9f; // 0.9.82: front load and stiffness count here (on the spring both were lost in its ceiling)
                          g_park_f = park_step(wdeg, sp, pk > 0 ? pk * 0.65f : 0, C.v3_scrub_k) * sf; }
                        scrub = g_park_f * nm2di; (void)tq;
                    } else { anchor = tyre_deg; g_park_f = 0; ffb_spring_set(0, 0, 0); }
                    // rack resistance + viscous damping, against the wheel's motion
                    static float lw, wv; float wvel = (wdeg - lw) / 0.008f; lw = wdeg; wv += (wvel - wv) * 0.3f;
                    // rack resistance and viscous damping run as the wheel's own friction/damper effects: computed here
                    // from the rim speed they arrive late and make the rim chatter (the parked shaking of 0.9.1-0.9.4)
                    int hw_fric = C.v3_rack ? (int)((C.v3_rack_nm + 0.05f * heft) * nm2di) : 0; // 0.9.76: little extra friction - more would stop the self-centring
                                         // 0.2 Nm ~ 500
                    float hw_visc = C.v3_rack ? C.v3_visc_max * nm2di * 8.0f : 0;                  // 0.1 Nm ~ 2000 at full
                    if (g_tyd > 0 && phys_ok && ph.nw >= 4) { static float ld; float q = ph.load[0] - ph.load[1]; ld += (q - ld) * 0.02f; surf += clampf((q - ld) * 0.25f, -1200, 1200) * g_tyd * clampf(sp / 5, 0, 1); }
                    surf += ffb_extra(sp); ffb_iner((int)(g_rackw * 5000));
                    if (g_shock_t && g_shock_t != g_shock_done) { g_shock_done = g_shock_t; ffb_collision((int)(g_shock_a * 5000.0f * (gain > 1 ? 1 : gain))); }
                    total = (int)((mainf * road_k + surf) * gain + scrub * (gain > 1 ? 1 : gain));
                    dmpi = (int)((hw_fric + dmpi / 8) * C.x_damp + (C.v3_scrub && C.v3_scrub_brk > 1.9f ? (C.v3_scrub_brk - 1.9f) * 0.30f * nm2di * clampf(mapf(sp, C.v3_scrub_full, C.v3_scrub_zero, 1.0f, 0.0f), 0, 1) : 0));                                        // light: rack friction + a little of MT's damper
                    bool returning = wdeg * wv < 0 && fabsf(wv) > 60.0f;  // 0.9.53: 0.9.31 value              // 0.9.50: catch the self-centre a bit earlier (was 60)
                    visc_extra = hw_visc * clampf(sp / 25.0f, 0, 1) + (returning ? 2200.0f * clampf(sp / 8.0f, 0, 1) : 0); // 0.9.53: 0.9.31 value (0.9.50 had 3600): 2200 -> 3600, smoother return out of a corner (less snap)
                    visc_extra += heft * 600.0f;                                                    // 0.9.76
                    visc_extra += calm * (800.0f + 25.0f * sp) * clampf(tick_ms / 16.7f, 1.0f, 1.7f); // 0.9.75: more damping when the port runs slow
                    { // 0.9.75: small slow swing the 0.9.49 guard (40 deg/s) never saw: 2 reversals at over 10 deg/s within 1.5 s near the centre
                        static int sg0; static u64 r1, r2, until; static float ws, wl; static u64 wt; u64 tn = now_ms(); float wd = wheel_deg();
                        if (wt && tn > wt) ws += ((wd - wl) / ((tn - wt) / 1000.0f) - ws) * 0.15f; wl = wd; wt = tn;
                        int sg = ws > 10 ? 1 : ws < -10 ? -1 : 0; if (sg && sg != sg0) { if (sg0) { r1 = r2; r2 = tn; } sg0 = sg; }
                        if (sp > 5 && near_c > 0.2f && r1 && tn - r1 < 1500) until = tn + 1000;
                        if (tn < until) visc_extra += 2500.0f * clampf(C.calm, 0, 1.5f);
                        // what the rim really does, every 2 s: swing (deg), reversals, force range
                        static u64 lg; static float lo, hi, mlo, mhi, slo, shi; static int nr, sgl, on; static u64 on_n, all_n;
                        if (sg && sg != sgl) { if (sgl) nr++; sgl = sg; } if (wd < lo) lo = wd; if (wd > hi) hi = wd; if (mainf < mlo) mlo = mainf; if (mainf > mhi) mhi = mainf; if (surf < slo) slo = surf; if (surf > shi) shi = surf;
                        all_n++; on_n += tn < until; (void)on;
                        if (tn - lg > 2000) { if (sp > 0.5f) mlog("rim: speed %.0f km/h | %.1f..%.1f deg, %d reversals in 2 s | main %.0f..%.0f bumps %.0f..%.0f | hand %.2f Nm max mass %.0f | game tick %.0f ms | calm %.2f guard %d%%", sp * 3.6f, lo, hi, nr, mlo, mhi, slo, shi, (mhi > -mlo ? mhi : -mlo) * gain / nm2di, g_mass, tick_ms, calm, (int)(on_n * 100 / (all_n ? all_n : 1)));
                            if (sp > 0.5f) mlog("road: rain %.2f wet %.2f force x%.2f | ground smooth %.1f rough %.1f soft %.1f loose %.1f | off-road %d%d mat %u/%u", g_rain, g_wet, road_k, g_rf.surf[1], g_rf.surf[2], g_rf.surf[3], g_rf.surf[4], ph.off[0], ph.off[1], ph.m16[0], ph.m16[1]);
                            lg = tn; lo = hi = wd; mlo = mhi = mainf; slo = shi = surf; nr = 0; on_n = all_n = 0; } }
                    g_sat_dbg = mainf;
                }
                // --- soft lock (MT calculateSoftLock): only when the in-game lock is smaller than the wheel's rotation ---
                float steerMult = C.wheel_range / (float)(C.soft_lock > 0 ? C.soft_lock : C.wheel_range);
                float eff = wheel_deg() / (C.wheel_range * 0.5f) * steerMult; // same as MT effSteer
                static float hist[3]; static int hi; static float last_eff; static int last_dir;
                hist[hi] = eff - last_eff; hi = (hi + 1) % 3; last_eff = eff;
                float spd = (hist[0] + hist[1] + hist[2]) / 3.0f;
                if (fabsf(spd) > 0.0004f) last_dir = spd > 0 ? 1 : -1;            // keep the last direction while holding still (no stutter)
                if (steerMult > 1.01f && fabsf(eff) > 1.0f) {
                    float sg = eff > 0 ? 1.0f : -1.0f;
                    dmpi = (last_dir == (int)sg) ? (int)(10000 * clampf(C.x_stop, 0, 1)) : 0;
                    total = (int)mapf(fabsf(eff), 1.0f, steerMult, (float)total * sg, 40000.0f * C.x_stop) * (int)sg;
                }
                if (g_tune_on && sp > 3.0f && steerMult < 100) { static u64 tt; u64 tn = now_ms(); float d8 = (tn - tt) / 1000.0f; tt = tn; if (d8 > 0 && d8 < 0.2f) { g_tune_s += d8; int b = (int)(abs(total) / 200); g_tune_b[b > 99 ? 99 : b]++; g_tune_n++; } }
                if (C.soft_clip) { float x = total / 10000.0f, ax = fabsf(x); // 0.9.66: above 80% the force bends over (tanh) instead of hitting the wall flat - details stay at the limit
                    if (ax > 0.8f) { ax = 0.8f + 0.2f * tanhf((ax - 0.8f) / 0.2f); total = (int)((x < 0 ? -ax : ax) * 10000.0f); } }
                if (total > 10000) total = 10000; if (total < -10000) total = -10000;
                g_hand += (total / 10000.0f - g_hand) * 0.2f;
                if (C.ffb_min > 0 && total) { float x = total / 10000.0f, ax = fabsf(x), k = ax / 0.02f; if (k > 1) k = 1; ax = k * C.ffb_min + (1 - C.ffb_min) * ax; total = (int)((x < 0 ? -ax : ax) * 10000.0f); } // 0.9.79: past a gear wheel's dead band
                { static int lgr = -99; static u64 lgt; int gr = g_show_gear; if (gr != lgr) { if (lgr != -99 && C.shift_kick > 0 && now_ms() - lgt > 250) { ffb_collision((int)(C.shift_kick * 2800.0f * (gain > 1 ? 1 : gain))); lgt = now_ms(); } lgr = gr; } }
                if (C.inv_steer) total = -total; if (C.ffb_invert) total = -total;
                ffb_play(total, dmpi);
                { // hands-off wobble guard: GTA VI eases the steering, so the rim + car loop can start swinging (~1 Hz) after a
                  // bump. When the rim reverses quickly three times within 2 s, add strong column damping for a moment.
                    static float lwd; static u64 lwt; static float wvs; static int lsg; static u64 rev[3]; static u64 osc_until;
                    float wd = wheel_deg(); u64 tn = now_ms();
                    if (lwt && tn > lwt) { float v = (wd - lwd) / ((tn - lwt) / 1000.0f); wvs += (v - wvs) * 0.25f; }
                    lwd = wd; lwt = tn;
                    int sg = wvs > 40.0f ? 1 : wvs < -40.0f ? -1 : 0;
                    if (sg && sg != lsg) { if (lsg) { rev[0] = rev[1]; rev[1] = rev[2]; rev[2] = tn; } lsg = sg; }
                    // 0.9.49: trigger on 2 fast reversals (was 3) and damp harder, scaled by speed - the shimmy at 40+ was not caught in time
                    if (sp > 6.0f && rev[1] && tn - rev[1] < 1300) osc_until = tn + 1400;
                    if (tn < osc_until) visc_extra += 7000.0f + 120.0f * sp;
                    // 0.9.53: 0.9.51 hands-on guard removed (0.9.31 feel)
                }
                ffb_visc((int)((800.0f + 90.0f * sp + visc_extra) * C.x_damp * (gain > 1 ? 1 : gain))); // light: enough to calm the wheel, not so much it hides the road // more damping at speed keeps the wheel calm on the straight
                // --- collision (MT): longitudinal acceleration over 5 g -> square pulse ---
                if (phys_ok) {
                    static float hv[8]; static u64 ht[8]; static int hk; static u64 last_coll;
                    if (ph.t != ht[(hk + 7) & 7]) { hv[hk] = vf; ht[hk] = ph.t; hk = (hk + 1) & 7; }
                    for (int j = 0; j < 8; j++) if (ht[j] && ph.t - ht[j] >= 40 && ph.t - ht[j] <= 120) {
                        float g = fabsf(vf - hv[j]) / ((ph.t - ht[j]) / 1000.0f) / 9.81f;
                        float gmin = C.ffb_model == 1 ? C.v3_coll_amin / 9.81f : 5.0f;
                        if (g > gmin && now_ms() - last_coll > 250) {
                            last_coll = now_ms();
                            int res;
                            if (C.ffb_model == 1) { // MT 5.9: strength from the jerk (log scale)
                                float jl = log10f(g * 9.81f / 0.04f);
                                res = (int)(clampf(mapf(jl, C.v3_jlog_min, C.v3_jlog_max, 0.15f, 1.0f), 0.15f, 1.0f) * 10000.0f * C.v3_coll * gain);
                            } else res = (int)(mapf(g, 5, 50, 500, 10000) * C.collision * gain);
                            ffb_collision(res); mlog("collision %.1f g -> %d", g, res);
                        }
                        break;
                    }
                }
            }
        }
        if (g_ui_open) { memset(in.btn, 0, sizeof in.btn); in.pad_btn = g_hb_on && !g_hb_rev ? GA_PAD[GA_HANDBRAKE] : 0; in.look_x = in.look_y = 0; memset(prev, 1, sizeof prev); } // a paddle still held when the panel closes does not shift
        // capture a new binding
        if (g_capture >= 0) {
            int got_type = 0, got_code = 0;
            int cls = g_capture_cls;
            for (int d = 0; d < g_ndev && !got_type && cls != CL_KEY; d++) {
                if (((cls == CL_WHEEL || cls == CL_GAME)) != g_dev[d].wheel) continue;
                for (int b = 0; b < 128; b++) {
                    bool dn = g_dev[d].ok && (g_dev[d].st.rgbButtons[b] & 0x80);
                    if (dn && !prevbtn[d][b]) { got_type = 2; got_code = d * 128 + b; break; }
                }
            }
            if (!got_type && cls == CL_KEY && game_focused())
                for (int k = 8; k < 256; k++) {
                    if (k == VK_F4 || k == VK_F7 || k == VK_F8 || k == VK_RETURN || k == VK_BACK || k == VK_UP || k == VK_DOWN || k == VK_LEFT || k == VK_RIGHT) continue;
                    if (k == VK_SHIFT || k == VK_CONTROL || k == VK_MENU) continue;
                    bool dn = (GetAsyncKeyState(k) & 0x8000) != 0;
                    if (dn && !prevkeys[k]) { got_type = 1; got_code = k; break; }
                }
            if (got_type) {
                if (cls == CL_GAME) C.gbind[g_capture] = got_code + 1; else { C.bind[cls][g_capture].type = got_type; C.bind[cls][g_capture].code = got_code; }
                cfg_save();
                mlog("bind %s %d = type %d code %d", cls == CL_GAME ? "ga" : CL_PREFIX[cls], g_capture, got_type, got_code);
                g_captured_msg = cls * 32 + g_capture; g_capture = -1;
                memset(prev, 1, sizeof prev); // don't fire the action on the capturing press
            } else if (now_ms() > g_capture_until) { g_captured_msg = 1000; g_capture = -1; }
        } else {
            if (in.btn[B_UP] && !prev[B_UP]) InterlockedIncrement(&g_pending);
            if (in.btn[B_DOWN] && !prev[B_DOWN]) InterlockedDecrement(&g_pending);
            if (in.btn[B_MODE] && !prev[B_MODE]) InterlockedIncrement(&g_mode_toggle);
            if (in.btn[B_TOGGLE] && !prev[B_TOGGLE]) InterlockedIncrement(&g_toggle_req);
            for (int b = 0; b < B_COUNT; b++) prev[b] = in.btn[b];
        }
        for (int k = 0; k < 256; k++) prevkeys[k] = (GetAsyncKeyState(k) & 0x8000) != 0;
        for (int d = 0; d < g_ndev; d++) for (int b = 0; b < 128; b++) prevbtn[d][b] = g_dev[d].ok && (g_dev[d].st.rgbButtons[b] & 0x80);
        { // what the driver asks for on the throttle, from whichever device is in use (for Manual-6's player finder)
            float rt = 0;
            if (g_src == SRC_WHEEL && any_wheel) rt = pedal_n(0);
            else if (g_src == SRC_PAD) {
                rt = g_xrt;
                for (int d = 0; d < g_ndev; d++) if (!g_dev[d].wheel && g_dev[d].ok) { float v = (axis_raw(d * 8 + 4) + 32768.0f) / 65535.0f; if (v > rt) rt = v; }
            } else if (game_focused() && ((GetAsyncKeyState('W') & 0x8000) || (GetAsyncKeyState(VK_UP) & 0x8000))) rt = 1;
            { float lt = 0; if (g_src == SRC_PAD) { lt = g_xlt; for (int d = 0; d < g_ndev; d++) if (!g_dev[d].wheel && g_dev[d].ok) { float v = (axis_raw(d * 8 + 3) + 32768.0f) / 65535.0f; if (v > lt) lt = v; } } else if (g_src == SRC_KEY && game_focused() && ((GetAsyncKeyState('S') & 0x8000) || (GetAsyncKeyState(VK_DOWN) & 0x8000))) lt = 1; g_drv_lt = lt; }
            g_drv_rt = rt;
        }
        g_direct_on = C.enabled && C.direct_steer && in.active;
        assist_patch(g_no_assist && C.enabled && in.active && g_src == SRC_WHEEL);
        *(Input*)&g_in = in;
        Sleep(4);
    }
    return 0;
}

// ---------------- virtual XInput pad from the wheel ----------------
typedef DWORD (WINAPI *XIGS)(DWORD, XINPUT_STATE*);
typedef DWORD (WINAPI *XIGC)(DWORD, DWORD, XINPUT_CAPABILITIES*);
static XIGS real_gs; static XIGC real_gc; static DWORD g_packet;
// 0.9.58: the first (system/loader) XInput functions. If another hook ends up calling MT6 again (hook A -> MT6 -> hook A ->
// MT6 ...), the inner call goes straight here, so two hooks that took each other back can never loop (0.9.57 stack overflow).
static XIGS first_gs; static XIGC first_gc; static __thread int g_gs_depth, g_gc_depth;

// only while sitting in a vehicle (like MT): on foot the wheel must not walk the character around
static bool wheel_feeding(void) { return C.enabled && C.wheel_pad && !g_nopad && g_in.active && g_in_veh; }

// PlayStation pads (DualSense / DualShock 4): the game reads them itself (not XInput) and can hold them so DirectInput
// sees nothing. Read their HID reports in shared mode, only to notice "the player touched the controller".
static void sony_scan_report(const u8 *b, DWORD n, unsigned short pid) {
    if (n < 10) return;
    int o, btn;                                                   // offset of LX, offset of the first buttons byte
    if (b[0] == 0x01 && n >= 64) { o = 1; btn = (pid == 0x05C4 || pid == 0x09CC) ? 5 : 8; }   // USB
    else if (b[0] == 0x31 && n >= 12) { o = 2; btn = 9; }          // DualSense Bluetooth (full)
    else if (b[0] == 0x11 && n >= 12) { o = 3; btn = 7; }          // DS4 Bluetooth (full)
    else if (b[0] == 0x01) { o = 1; btn = 5; }                      // Bluetooth simple report
    else return;
    if ((DWORD)(btn + 2) >= n) return;
    bool act = false;
    for (int k = 0; k < 4; k++) if (abs((int)b[o + k] - 128) > 50) act = true;
    int trg_o = btn == 5 ? 8 : btn == 7 ? 10 : o + 4;                               // L2/R2
    // 0.9.56: L2/R2 count only when the wheel isn't driving - with a wired DualSense the game's adaptive-trigger
    // vibration (pedal pressed -> trigger effect) moved the triggers and flipped the input wheel <-> controller
    if (g_src != SRC_WHEEL && (DWORD)(trg_o + 1) < n && (b[trg_o] > 40 || b[trg_o + 1] > 40)) act = true;
    u8 face = b[btn] & 0xF0, dpad = b[btn] & 0x0F, b2 = b[btn + 1], b3 = b[btn + 2] & 0x03;   // face buttons, d-pad (8 = none), L1/R1..., PS/touchpad
    if (face || (dpad != 8 && dpad < 8) || b2 || b3) act = true;
    if (act) g_xpad_act = now_ms();
}
static DWORD WINAPI sony_thread(LPVOID p) {
    (void)p;
    // Windows' own hid.dll by full path: mods like Dispatch Life install a proxy named hid.dll next to larp.exe, and
    // a plain import would bind MT6 to that proxy (MT6 would fail to load if it lacked an export)
    typedef void (__stdcall *GetGuidF)(GUID *); typedef BOOLEAN (__stdcall *GetAttrF)(HANDLE, PHIDD_ATTRIBUTES);
    static GetGuidF pGetGuid; static GetAttrF pGetAttr;
    { wchar_t sp[MAX_PATH]; UINT n = GetSystemDirectoryW(sp, MAX_PATH);
      if (n && n < MAX_PATH - 12) { wcscat(sp, L"\\hid.dll"); HMODULE hm = LoadLibraryW(sp);
          if (hm) { pGetGuid = (GetGuidF)(void*)GetProcAddress(hm, "HidD_GetHidGuid"); pGetAttr = (GetAttrF)(void*)GetProcAddress(hm, "HidD_GetAttributes"); } } }
    if (!pGetGuid || !pGetAttr) { mlog("sony: system hid.dll not available"); return 0; }
    GUID hg; pGetGuid(&hg);
    for (;;) {
        HDEVINFO di = SetupDiGetClassDevsW(&hg, NULL, NULL, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
        HANDLE h = INVALID_HANDLE_VALUE; unsigned short pid = 0;
        if (di != INVALID_HANDLE_VALUE) {
            SP_DEVICE_INTERFACE_DATA ifd = {sizeof ifd};
            for (DWORD i = 0; h == INVALID_HANDLE_VALUE && SetupDiEnumDeviceInterfaces(di, NULL, &hg, i, &ifd); i++) {
                DWORD need = 0; SetupDiGetDeviceInterfaceDetailW(di, &ifd, NULL, 0, &need, NULL);
                if (!need || need > 4096) continue;
                SP_DEVICE_INTERFACE_DETAIL_DATA_W *dd = malloc(need); dd->cbSize = sizeof *dd;
                if (SetupDiGetDeviceInterfaceDetailW(di, &ifd, dd, need, NULL, NULL)) {
                    HANDLE t = CreateFileW(dd->DevicePath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
                    if (t == INVALID_HANDLE_VALUE) t = CreateFileW(dd->DevicePath, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
                    if (t != INVALID_HANDLE_VALUE) {
                        HIDD_ATTRIBUTES a = {sizeof a};
                        if (pGetAttr(t, &a) && a.VendorID == 0x054C &&
                            (a.ProductID == 0x0CE6 || a.ProductID == 0x0DF2 || a.ProductID == 0x05C4 || a.ProductID == 0x09CC)) {
                            CloseHandle(t); t = CreateFileW(dd->DevicePath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
                            if (t != INVALID_HANDLE_VALUE) { h = t; pid = a.ProductID; t = INVALID_HANDLE_VALUE; }
                        }
                        if (t != INVALID_HANDLE_VALUE) CloseHandle(t);
                    }
                }
                free(dd);
            }
            SetupDiDestroyDeviceInfoList(di);
        }
        if (h == INVALID_HANDLE_VALUE) { Sleep(5000); continue; }
        g_ps_found = true; mlog("input: PlayStation controller found (pid %04x), watching it for device switching", pid);
        u8 buf[128]; DWORD got;
        while (ReadFile(h, buf, sizeof buf, &got, NULL)) sony_scan_report(buf, got, pid);
        CloseHandle(h); g_ps_found = false; mlog("input: PlayStation controller disconnected"); Sleep(2000);
    }
    return 0;
}
static DWORD WINAPI my_gs(DWORD i, XINPUT_STATE *s) {
    if (g_gs_depth) return first_gs ? first_gs(i, s) : ERROR_DEVICE_NOT_CONNECTED;
    g_gs_depth++; DWORD r = real_gs ? real_gs(i, s) : ERROR_DEVICE_NOT_CONNECTED; g_gs_depth--;
    if (r == ERROR_SUCCESS && s) {
        XINPUT_GAMEPAD *p = &s->Gamepad;
        if (p->wButtons || p->bLeftTrigger > 40 || p->bRightTrigger > 40 || abs(p->sThumbLX) > 12000 || abs(p->sThumbLY) > 12000 ||
            abs(p->sThumbRX) > 12000 || abs(p->sThumbRY) > 12000) g_xpad_act = now_ms();
        g_xrt = p->bRightTrigger / 255.0f; g_xlt = p->bLeftTrigger / 255.0f;
        if (g_pad_ovr && !wheel_feeding()) { p->bRightTrigger = (BYTE)(g_pad_thr * 255.0f); p->bLeftTrigger = (BYTE)(g_pad_brk * 255.0f); }
    }
    if (r == ERROR_SUCCESS && s && g_lookback && !wheel_feeding()) s->Gamepad.wButtons |= 0x0080;
    // once the game has seen the wheel as a pad, keep that pad "connected" (centred, nothing pressed) while the wheel is
    // idle, on foot or when you switch to keyboard: otherwise the game pauses with "controller disconnected"
    // (present from game start whenever a wheel is plugged in, so the game binds the player to this pad from the start)
    bool shown = g_vpad_always && !g_nopad;
    if (!wheel_feeding() && shown && (int)i == C.xinput_slot && s && r != ERROR_SUCCESS && C.enabled && C.wheel_pad) {
        memset(s, 0, sizeof *s); s->dwPacketNumber = g_packet; return ERROR_SUCCESS; }
    if (!wheel_feeding() || (int)i != C.xinput_slot || !s) return r;
    if (r != ERROR_SUCCESS) memset(s, 0, sizeof *s);
    Input in = *(Input*)&g_in;
    SHORT lx = (SHORT)(in.steer * 32767.0f);
    if (r != ERROR_SUCCESS || abs(lx) > abs(s->Gamepad.sThumbLX)) s->Gamepad.sThumbLX = lx;
    BYTE rt = (BYTE)(in.throttle * 255.0f), lt = (BYTE)(in.brake * 255.0f);
    if (rt > s->Gamepad.bRightTrigger) s->Gamepad.bRightTrigger = rt;
    if (lt > s->Gamepad.bLeftTrigger) s->Gamepad.bLeftTrigger = lt;
    s->Gamepad.wButtons |= in.pad_btn;
    if (g_lookback) s->Gamepad.wButtons |= 0x0080; // R3 = look behind (game's pad layout)
    if (in.look_x != 0) s->Gamepad.sThumbRX = (SHORT)(in.look_x * 32767.0f);
    if (in.look_y != 0) s->Gamepad.sThumbRY = (SHORT)(in.look_y * 32767.0f);
    s->dwPacketNumber = ++g_packet;
    return ERROR_SUCCESS;
}
static DWORD WINAPI my_gc(DWORD i, DWORD f, XINPUT_CAPABILITIES *c) {
    if (g_gc_depth) return first_gc ? first_gc(i, f, c) : ERROR_DEVICE_NOT_CONNECTED;
    g_gc_depth++; DWORD r = real_gc ? real_gc(i, f, c) : ERROR_DEVICE_NOT_CONNECTED; g_gc_depth--;
    if (r == ERROR_SUCCESS || !wheel_feeding() || (int)i != C.xinput_slot || !c) return r;
    memset(c, 0, sizeof *c); c->Type = XINPUT_DEVTYPE_GAMEPAD; c->SubType = XINPUT_DEVSUBTYPE_GAMEPAD;
    return ERROR_SUCCESS;
}

static int iat_hook(HMODULE mod, const char *dll, const char *fn, void *repl, void **orig) {
    u8 *base = (u8*)mod;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
    IMAGE_DATA_DIRECTORY dd = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dd.VirtualAddress) return 0;
    int n = 0;
    for (IMAGE_IMPORT_DESCRIPTOR *d = (IMAGE_IMPORT_DESCRIPTOR*)(base + dd.VirtualAddress); d->Name; d++) {
        if (_stricmp((char*)(base + d->Name), dll)) continue;
        IMAGE_THUNK_DATA *names = (IMAGE_THUNK_DATA*)(base + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        IMAGE_THUNK_DATA *iat = (IMAGE_THUNK_DATA*)(base + d->FirstThunk);
        for (; names->u1.AddressOfData; names++, iat++) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
            IMAGE_IMPORT_BY_NAME *ibn = (IMAGE_IMPORT_BY_NAME*)(base + names->u1.AddressOfData);
            if (strcmp((char*)ibn->Name, fn)) continue;
            if ((void*)iat->u1.Function == repl) continue; // already ours
            DWORD old; VirtualProtect(&iat->u1.Function, 8, PAGE_READWRITE, &old);
            *orig = (void*)iat->u1.Function; iat->u1.Function = (ULONG_PTR)repl;
            VirtualProtect(&iat->u1.Function, 8, old, &old); n++;
        }
    }
    return n;
}


// ---- 0.9.68: the controller stays quiet while the wheel drives (LMB / larp-type layers) ----
// LMB drives a DualSense itself over HID (its 'PlayStation pad reader'): rumble motors and trigger effects go out in
// output reports (USB id 0x02, 48 bytes; Bluetooth id 0x31, 78 bytes with a CRC32). While the wheel is the input,
// MT6 zeroes the motors and switches the trigger effects off in those reports; the light bar and the rest go through.
// On the controller again, the game's next report rumbles as before. VODKA hands rumble to MT6's virtual pad already.
#define DSQ_MAX 1024
static bool g_layer_dll;
static u32 crc32_ds(const u8 *b, size_t n) { u32 c = ~0u; static const u8 seed = 0xA2;
    for (int i = -1; i < (int)n; i++) { c ^= i < 0 ? seed : b[i]; for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1))); } return ~c; }
// 1.0: over Bluetooth Windows takes the pad's longest report (547 bytes), so Tequila and LMB 0.9 pad theirs with zeros, and they
// use Sony's own layout (00 10, then the flags at byte 3), not 02 and the flags at byte 2. Both were missed before: the motors went through.
// Reports 0x32..0x38 stream the actuators (64 signed samples from byte 13; the speaker's sound behind them stays).
static bool ds_crc_ok(const u8 *b, DWORD body) { u32 c = crc32_ds(b, body), k; memcpy(&k, b + body, 4); return c == k; }
static const void *ds_quiet(HANDLE h, const void *buf, DWORD len, u8 *tmp) {
    if (!g_pad_mute || g_src != SRC_WHEEL || !buf || len < 48 || len > DSQ_MAX) return buf;
    const u8 *b = (const u8*)buf; int off = 0; DWORD body = 0;
    if (b[0] == 0x02 && len <= 64) off = 1;
    else if (b[0] == 0x31 && len >= 78) { off = !(b[1] & 0x0F) && b[2] == 0x10 ? 3 : 2; body = 74; }
    else if (b[0] >= 0x32 && b[0] <= 0x38 && b[11] == 0x92 && len >= 78u + 64u * (b[0] - 0x31)) body = 74 + 64 * (b[0] - 0x31);
    else return buf;
    u8 f0 = off ? b[off] : 0; if (off && !(f0 & 0x0F)) return buf;      // no rumble / trigger data in this report
    DWORD ft = GetFileType(h); if (ft == FILE_TYPE_DISK || ft == FILE_TYPE_PIPE) return buf;  // only devices, never a file on disk
    if (body && !ds_crc_ok(b, body)) return buf;                         // not a DualSense report after all
    memcpy(tmp, buf, len); u8 *p = tmp + off;
    if (!off) memset(tmp + 13, 0, 64);
    if (f0 & 0x03) { p[2] = 0; p[3] = 0; }                               // motors off
    if (f0 & 0x04) { memset(p + 10, 0, 11); p[10] = 0x05; }              // right trigger effect off
    if (f0 & 0x08) { memset(p + 21, 0, 11); p[21] = 0x05; }              // left trigger effect off
    if (body) { u32 c = crc32_ds(tmp, body); memcpy(tmp + body, &c, 4); }
    static u32 seen; u32 bit = 1u << (b[0] & 15); if (!(seen & bit)) { seen |= bit; mlog("pad quiet: the wheel drives - the DualSense's %s muted (report 0x%02x, %lu bytes, motors %u %u)", off ? "rumble and trigger effects are" : "haptics are", b[0], len, off ? b[off + 2] : 0, off ? b[off + 3] : 0); }
    return tmp; }
typedef BOOL (WINAPI *WriteFile_t)(HANDLE, LPCVOID, DWORD, LPDWORD, LPOVERLAPPED);
typedef LONG (NTAPI *NtWriteFile_t)(HANDLE, HANDLE, void*, void*, void*, void*, ULONG, void*, void*);
typedef BOOL (WINAPI *DevIo_t)(HANDLE, DWORD, LPVOID, DWORD, LPVOID, DWORD, LPDWORD, LPOVERLAPPED);
static WriteFile_t real_wf; static NtWriteFile_t real_nwf; static DevIo_t real_dio;
static u8 *dsq_buf(void) { static u8 ring[32][DSQ_MAX]; static volatile LONG at; return ring[InterlockedIncrement(&at) & 31]; } // an overlapped write still reads its buffer after the call returns
static BOOL WINAPI my_wf(HANDLE h, LPCVOID b, DWORD n, LPDWORD w, LPOVERLAPPED o) {
    return real_wf(h, n >= 48 && n <= DSQ_MAX && g_src == SRC_WHEEL ? ds_quiet(h, b, n, dsq_buf()) : b, n, w, o); }
static LONG NTAPI my_nwf(HANDLE h, HANDLE e, void *a, void *c, void *io, void *b, ULONG n, void *off, void *k) {
    // overlapped writes may still read the buffer after the call returns: only rewrite synchronous ones (no event, no APC)
    if (e || a) return real_nwf(h, e, a, c, io, b, n, off, k);
    u8 t[DSQ_MAX]; return real_nwf(h, e, a, c, io, (void*)ds_quiet(h, b, n, t), n, off, k); }
static BOOL WINAPI my_dio(HANDLE h, DWORD code, LPVOID in, DWORD inn, LPVOID out, DWORD outn, LPDWORD r, LPOVERLAPPED o) {
    u8 t[DSQ_MAX]; if (code == 0x000B0195u /* IOCTL_HID_SET_OUTPUT_REPORT */ && !o) in = (LPVOID)ds_quiet(h, in, inn, t);
    return real_dio(h, code, in, inn, out, outn, r, o); }

// ---- 0.9.73: the 'DualSense PS5' haptics mod stays quiet too while the wheel drives (Bluetooth) ----
// It streams the actuators itself in reports 0x32 (142 bytes) and 0x36 (398, with the speaker's sound): 64 signed samples
// from byte 13. While the wheel is the input those samples are zeroed; the speaker's sound in 0x36 goes through.
static WriteFile_t real_wf5;
static BOOL WINAPI my_wf5(HANDLE h, LPCVOID b, DWORD n, LPDWORD w, LPOVERLAPPED o) {
    return real_wf5(h, n >= 48 && n <= DSQ_MAX && g_src == SRC_WHEEL ? ds_quiet(h, b, n, dsq_buf()) : b, n, w, o); }
static DWORD WINAPI ps5mod_thread(LPVOID p) { (void)p;
    for (int i = 0; i < 600; i++) { HMODULE m = GetModuleHandleW(L"dualsense-ps5.dll");
        if (m) { int k = iat_hook(m, "kernel32.dll", "WriteFile", (void*)my_wf5, (void**)&real_wf5); mlog("DualSense PS5 mod found: quiet hook WriteFile %d", k); return 0; }
        Sleep(500); }
    return 0; }

// ---- 0.9.72: the wheel's buttons and D-pad go in through the DualSense's own reports (LMB / LarpSandwich) ----
// These layers read the DualSense over HID (ReadFile + GetOverlappedResultEx) and have no XInput to add a virtual pad to.
// The keyboard + mouse stand-ins of 0.9.61 depend on each port's key table and on the mouse being captured by the game,
// so the D-pad camera did nothing. While the wheel drives, its buttons and camera are added to each report the port reads:
// the same buttons, timings and right stick VODKA gets from the virtual pad. The real pad's own data stays as it is.
typedef BOOL (WINAPI *ReadFile_t)(HANDLE, LPVOID, DWORD, LPDWORD, LPOVERLAPPED);
typedef BOOL (WINAPI *GorEx_t)(HANDLE, LPOVERLAPPED, LPDWORD, DWORD, BOOL);
static ReadFile_t real_rf; static GorEx_t real_gor;
static struct { OVERLAPPED *volatile ov; u8 *volatile buf; volatile DWORD len; HANDLE volatile h; } g_rd[8];
static int ds_pid(HANDLE h) { // DualSense / DualSense Edge? (asked once per handle)
    static HANDLE hs[16]; static int ids[16]; static volatile LONG n; LONG c = n < 16 ? n : 16;
    for (LONG i = c - 1; i >= 0; i--) if (hs[i] == h && ids[i]) return ids[i] > 0;
    if (GetFileType(h) == FILE_TYPE_DISK || GetFileType(h) == FILE_TYPE_PIPE) return 0;
    HIDD_ATTRIBUTES a = {0}; a.Size = sizeof a; int ok = HidD_GetAttributes(h, &a) && a.VendorID == 0x054c && (a.ProductID == 0x0ce6 || a.ProductID == 0x0df2);
    if (ok) { LONG i = InterlockedIncrement(&n) - 1; if (i < 16) { hs[i] = h; ids[i] = 1; } }
    return ok; }
static void ds_overlay(u8 *b, DWORD len) {
    int st, bt; if (b[0] == 0x01 && len == 64) { st = 1; bt = 8; } else if (b[0] == 0x31 && len == 78) { st = 2; bt = 9; } else return;
    if (g_layer_dll) { // Tequila, LMB 0.9: only the pad's own sticks and triggers are kept out while the wheel drives; its buttons stay with the player, the wheel's go in through the keys as before
        if (C.enabled && g_pad_mute && g_src == SRC_WHEEL && wheel_feeding()) { b[st] = b[st + 1] = 128; b[st + 4] = b[st + 5] = 0; if (abs((int)b[st + 2] - 128) < 26) b[st + 2] = 128; if (abs((int)b[st + 3] - 128) < 26) b[st + 3] = 128;
            static bool told; if (!told) { told = true; mlog("pad kept out: the wheel drives - the DualSense's left stick and triggers do not reach the game (report 0x%02x)", b[0]); } }
        return; }
    if (C.enabled) g_po_t = now_ms();
    Input in = *(Input*)&g_in; bool wheel = wheel_feeding(); unsigned short pb = wheel ? in.pad_btn : 0;
    if (g_lookback) pb |= 0x0080;
    if (wheel) {
        if (in.look_x != 0) b[st + 2] = (u8)clampf(127.5f + in.look_x * 127.5f, 0, 255);
        if (in.look_y != 0) b[st + 3] = (u8)clampf(127.5f - in.look_y * 127.5f, 0, 255); }
    if (pb & 0x000F) { int up = !!(pb & 1), dn = !!(pb & 2), lf = !!(pb & 4), rt = !!(pb & 8); // hat: 0 up, clockwise, 8 none
        int y = up - dn, x = rt - lf, hat = 8;
        if (y > 0) hat = x > 0 ? 1 : x < 0 ? 7 : 0; else if (y < 0) hat = x > 0 ? 3 : x < 0 ? 5 : 4; else if (x) hat = x > 0 ? 2 : 6;
        if (hat != 8) b[bt] = (u8)((b[bt] & 0xF0) | hat); }
    if (pb & 0x1000) b[bt] |= 0x20; if (pb & 0x2000) b[bt] |= 0x40; if (pb & 0x4000) b[bt] |= 0x10; if (pb & 0x8000) b[bt] |= 0x80;
    if (pb & 0x0100) b[bt + 1] |= 0x01; if (pb & 0x0200) b[bt + 1] |= 0x02; if (pb & 0x0020) b[bt + 1] |= 0x10; if (pb & 0x0010) b[bt + 1] |= 0x20;
    if (pb & 0x0040) b[bt + 1] |= 0x40; if (pb & 0x0080) b[bt + 1] |= 0x80;
    static bool said; static unsigned short lp; static int lk;
    if (!said) { said = true; mlog("pad overlay: the wheel's buttons and D-pad go into the DualSense's reports (id 0x%02x, %lu bytes)", b[0], len); }
    int k = wheel ? (in.look_x > 0 ? 1 : in.look_x < 0 ? 2 : 0) | (in.look_y > 0 ? 4 : in.look_y < 0 ? 8 : 0) : 0;
    if (pb != lp || k != lk) { lp = pb; lk = k; mlog("pad overlay: buttons %04x camera %.1f %.1f", pb, wheel ? in.look_x : 0.0f, wheel ? in.look_y : 0.0f); } }
static BOOL WINAPI my_rf(HANDLE h, LPVOID b, DWORD n, LPDWORD got, LPOVERLAPPED o) {
    if (o && b && (n == 64 || n == 78) && ds_pid(h)) { int s = -1;
        for (int i = 0; i < 8; i++) if (g_rd[i].ov == o) { s = i; break; }
        for (int i = 0; s < 0 && i < 8; i++) if (!InterlockedCompareExchangePointer((void *volatile *)&g_rd[i].ov, o, NULL)) s = i;
        if (s >= 0) { g_rd[s].buf = (u8*)b; g_rd[s].len = n; g_rd[s].h = h; } }
    return real_rf(h, b, n, got, o); }
static BOOL WINAPI my_gor(HANDLE h, LPOVERLAPPED o, LPDWORD got, DWORD ms, BOOL al) {
    BOOL r = real_gor(h, o, got, ms, al); DWORD err = GetLastError();
    if (o) for (int i = 0; i < 8; i++) if (g_rd[i].ov == o) {
        if (g_rd[i].h == h) { if (r) { if (got && *got <= g_rd[i].len) ds_overlay(g_rd[i].buf, *got); g_rd[i].ov = NULL; } }
        else g_rd[i].ov = NULL;   // the same stack address used for another read
        break; }
    SetLastError(err); return r; }
static void cam_key_init(void) { // the port's own camera key: LarpSandwich moved it to F6, the others have F7
    int k = ini_ri("camera_key", 0); char ep[MAX_PATH] = {0}; GetModuleFileNameA(NULL, ep, MAX_PATH);
    char *e = strrchr(ep, '\\'); if (e) { *e = 0; e = strrchr(ep, '\\'); if (e) *e = 0; }
    if (k <= 0 || k > 254) { char f[MAX_PATH + 32]; snprintf(f, sizeof f, "%s\\LarpSandwich.exe", ep); k = GetFileAttributesA(f) != INVALID_FILE_ATTRIBUTES ? VK_F6 : VK_F7; }
    GA_VK[GA_CAMERA] = (unsigned char)k;
    if (k >= VK_F1 && k <= VK_F24) mlog("camera key: F%d", k - VK_F1 + 1); else mlog("camera key: VK %d", k); }

// ---------------- gearbox hook ----------------
typedef struct { u64 r11, r10, r9, r8, rdx, rcx, rax, flags, ret; } Regs;
static float xmm(Regs *r, int n) { float v; memcpy(&v, (u8*)r - 0x68 + 0x10 * n, 4); return v; }

static u64 g_base, g_after;
static DWORD g_tls = TLS_OUT_OF_INDEXES;
typedef struct { int n; struct { u64 ret, gb; i32 hi, lo; } e[16]; } UnderWay;

static SRWLOCK g_lock = SRWLOCK_INIT;
typedef struct { u64 gb; u64 seen; float thr; int score; } Cand;
#define NCAND 96
static Cand g_cand[NCAND];
static volatile int g_held = -1;
static u64 g_last_shift, g_refused_at;
// g_show_gear / g_show_rpm / g_show_share declared near the top (0.9.41)
static struct { u64 gb; i32 state; float clutch; bool on; } g_saved;
static SRWLOCK g_savelock = SRWLOCK_INIT;

static bool ptr_ok(u64 p) { return p >= 0x10000 && (p >> 47) == 0 && (p & 7) == 0; }
#define RD(T, a) (*(volatile T*)(uintptr_t)(a))

static void cand_see(u64 gb, float thr, float rt, bool cut, bool feeding) {
    u64 t = now_ms();
    AcquireSRWLockExclusive(&g_lock);
    int at = -1, oldest = 0;
    for (int i = 0; i < NCAND; i++) {
        if (g_cand[i].gb == gb) { at = i; break; }
        if (g_cand[i].seen < g_cand[oldest].seen) oldest = i;
    }
    if (at < 0) { at = oldest; g_cand[at].gb = gb; g_cand[at].score = 0; }
    g_cand[at].seen = t; g_cand[at].thr = thr;
    if (feeding) { // Manual-6's finder: the player's throttle follows RT
        int gain;
        if (rt > 0.05f && rt < 0.95f) gain = fabsf(thr - rt) < 0.1f ? 3 : -1;
        else if (rt <= 0.05f) gain = thr > 0.3f ? -1 : 0;
        else gain = thr > 0.9f ? 1 : -1;
        if (gain < 0 && cut && thr < 0.05f) gain = 0;
        int cost = g_player == gb ? 4 : 20;
        int s = g_cand[at].score + (gain > 0 ? gain : gain < 0 ? -cost : 0);
        g_cand[at].score = s < 0 ? 0 : s > 80 ? 80 : s;
    }
    ReleaseSRWLockExclusive(&g_lock);
}

// ---- drivetrain hook (0x145198890): the wheels of the car being simulated, same thread as the gearbox call ----
#define DRIVETRAIN_RVA 0x5198890ull
static DWORD g_tls_dt = TLS_OUT_OF_INDEXES;
typedef struct { int n; u64 p8; u64 wheels[10]; bool is_player; } DtInfo;
// ---- 0.9.63 research: per-wheel load finder. 10 times a second while you drive, the first 0x1400 bytes of each wheel
// object, the car's motion and the handling block go to mt6_load.bin (180 s of driving, then it stops by itself).
// Offline: a float whose 4-wheel sum ~ mass x 9.81 parked, that moves front under braking and outside in a corner = load.
#define LR_WB 0x1400
typedef struct { char tag[4]; u32 n; double ts; float vel[3], ang[3], right[3], fwd[3], up[3], mass, thr, brk, steer; u8 w[4][LR_WB]; } LoadRec;
static LoadRec g_lr[24]; static volatile LONG g_lr_w, g_lr_r; static volatile int g_lr_on; static double g_lr_t, g_lr_drive; static u64 g_lr_hand;
static void lr_capture(const DtInfo *d, const Phys *ph) {
    if (!g_lr_on) return;
    double t = ph->ts; if (t - g_lr_t < 0.1) return;
    float sp = sqrtf(ph->vel[0] * ph->vel[0] + ph->vel[1] * ph->vel[1] + ph->vel[2] * ph->vel[2]);
    if (g_lr_t > 0 && t - g_lr_t < 1.0) g_lr_drive += sp > 1.0f ? t - g_lr_t : 0;
    g_lr_t = t;
    if (g_lr_w - g_lr_r >= 24) return;  // writer behind: skip a sample
    LoadRec *r = &g_lr[g_lr_w % 24]; memcpy(r->tag, "MT6L", 4); r->n = (u32)ph->nw; r->ts = t;
    memcpy(r->vel, ph->vel, 12); memcpy(r->ang, ph->ang, 12); memcpy(r->right, ph->right, 12); memcpy(r->fwd, ph->fwd, 12); memcpy(r->up, ph->up, 12);
    r->mass = g_mass; r->thr = g_in.throttle; r->brk = g_in.brake; r->steer = g_in.steer;
    memset(r->w, 0, sizeof r->w);
    for (int i = 0; i < ph->nw && i < 4; i++) G->safe_read(d->wheels[i], r->w[i], LR_WB);
    InterlockedIncrement(&g_lr_w);
}
static void kq_push(const char *s, int log);
static DWORD WINAPI lr_writer(void *p) { (void)p;
    char fn[MAX_PATH]; snprintf(fn, MAX_PATH, "%s\\mt6_load.bin", g_dir);
    FILE *f = fopen(fn, "wb"); if (!f) { mlog("loadfind: cannot write %s", fn); g_lr_on = 0; return 0; }
    mlog("loadfind: recording to %s - drive 3 minutes: park 10 s, hard accel, hard brake, left and right corners", fn);
    u32 rows = 0;
    for (;;) {
        while (g_lr_r < g_lr_w) { fwrite(&g_lr[g_lr_r % 24], sizeof(LoadRec), 1, f); InterlockedIncrement(&g_lr_r); rows++; }
        if (g_hand_ptr && g_hand_ptr != g_lr_hand) { u8 h[0x400]; if (G->safe_read(g_hand_ptr, h, sizeof h)) { g_lr_hand = g_hand_ptr; fwrite("MT6H", 4, 1, f); fwrite(h, sizeof h, 1, f); } }
        if (g_lr_drive > 180.0 || rows > 4000) break;
        Sleep(50); }
    fclose(f); g_lr_on = 0; ini_wi("loadfind", 0);
    mlog("loadfind: done, %u samples, %.0f s of driving", rows, g_lr_drive);
    kq_push(L("Đã ghi xong dò tải bánh - thoát game rồi nhắn Claude", "Wheel load recording done - close the game and tell Claude"), 0);
    return 0; }

static volatile int g_nwhl; static u64 g_whl[10]; static u8 g_dtsnap[0x800]; static volatile u64 g_dt_seen;
static void __cdecl on_dt(Regs *r) {
    u64 ctx = r->rcx; if (!ptr_ok(ctx)) return;
    DtInfo *d = (DtInfo*)TlsGetValue(g_tls_dt);
    if (!d) { d = (DtInfo*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *d); TlsSetValue(g_tls_dt, d); }
    if (!d) return;
    d->n = 0; d->p8 = 0;
    u64 p8 = RD(u64, ctx + 8); if (!ptr_ok(p8)) return;
    i32 n = RD(i32, p8 + 0x64); if (n < 1 || n > 10) return;
    d->p8 = p8; d->n = n;
    for (int i = 0; i < n; i++) d->wheels[i] = RD(u64, p8 + 0x2e8 + 8 * i);
    d->is_player = false;
    // which car is the player's: lock onto the car whose body holds the player (by wheel object, so nearby
    // cars - traffic, a car you hit - can never take over), unlock when the player gets out
    u64 t = now_ms(), w0 = d->wheels[0];
    float dist2 = 1e9f; bool inside = false, inside_wide = false;
    if (t - g_ppos_t < 1000) {
        float dx = g_ppos[0] - RD(float, p8 + 0x1c0), dy = g_ppos[1] - RD(float, p8 + 0x1c4), dz = g_ppos[2] - RD(float, p8 + 0x1c8);
        dist2 = dx * dx + dy * dy + dz * dz;
        // the player's position in the car's own frame: sitting in it = within the cabin's width, not beside the door
        float lx = dx * RD(float, p8 + 0x190) + dy * RD(float, p8 + 0x194) + dz * RD(float, p8 + 0x198);
        float ly = dx * RD(float, p8 + 0x1a0) + dy * RD(float, p8 + 0x1a4) + dz * RD(float, p8 + 0x1a8);
        float lz = dx * RD(float, p8 + 0x1b0) + dy * RD(float, p8 + 0x1b4) + dz * RD(float, p8 + 0x1b8);
        inside = fabsf(lx) < 0.80f && fabsf(ly) < 4.0f && lz > -1.5f && lz < 1.5f;
        inside_wide = fabsf(lx) < 1.00f && fabsf(ly) < 4.5f && lz > -1.8f && lz < 1.8f;   // hysteresis while seated
    }
    u64 lk = g_lock_w0;
    if (lk && (!g_veh_any || t - g_lock_seen > 400)) { g_lock_w0 = lk = 0; }
    if (lk) {
        if (w0 == lk) {
            if (dist2 > 36.0f && dist2 < 1e8f) { g_lock_w0 = 0; mlog("player car released (%.1f m away)", sqrtf(dist2)); }
            else { d->is_player = true; g_lock_seen = t; if (inside_wide) g_inside_t = t; }
        }
    } else if (g_veh_any && inside) {
        g_lock_w0 = w0; g_lock_seen = t; d->is_player = true; g_front_l = 0.8f; g_front_n = 0;
        for (int i = 0; i < 40; i++) { g_red[i] = 0; g_red_n[i] = 0; }
        g_inside_t = t;
        mlog("player car locked (wheel %llx, %.2f m from the player)", w0, sqrtf(dist2));
    }
    if (d->is_player) {
        // drivetrain context (a copy of the car's state): +0x264 = game's processed steering input (-1..1),
        // +0x260 = after the game's speed-dependent steering reduction. Learn that reduction per speed so the
        // wheel input can make up for it (MT-style 1:1 steering).
        float in = RD(float, p8 + 0x264), out = RD(float, p8 + 0x260);
        float vx = RD(float, p8 + 0x170), vy = RD(float, p8 + 0x174), vz = RD(float, p8 + 0x178);
        float v = sqrtf(vx * vx + vy * vy + vz * vz);
        g_steer_in_game = in; g_steer_out_game = out; g_car_speed = v;
        { // DIRECT STEERING (like MT on V): the car's persistent steering block (drivetrain object +0x240, called from
          // game+0x26fbeb) holds +0x264 = steering input, +0x260 = steering after the game's speed reduction. Write the
          // rim position into both right before the car's drivetrain runs, so the game's input smoothing and speed
          // reduction are bypassed. Only on the real update (not the prediction copy on the stack).
            static u64 lastlog; static int hits; static float wr, kr[4] = {-0.5f, -0.5f, 0, 0}; static int kn;
            bool real = g_base && (r->ret - g_base) == 0x26fbf0ull;
            if (real) { g_wp_p8 = p8; g_wp_w0 = d->wheels[0]; g_wp_seen = now_ms(); g_wp_nw = d->n < 4 ? d->n : 4; for (int i = 0; i < g_wp_nw; i++) g_wp_w[i] = d->wheels[i]; }
            int nwh = d->n < 4 ? d->n : 4;
            // the game sets each wheel's steer angle (wheel +0xd94) from +0x260 before this call: learn wheel/out per wheel
            // (Ackermann: inner and outer differ) while the game is steering by itself
            if (real && fabsf(out) > 0.05f) for (int i = 0; i < 2 && i < nwh; i++) { float k = RD(float, d->wheels[i] + 0xd94) / out;
                if (k < -0.05f && k > -1.5f) { kr[i] = kn < 50 ? k : kr[i] * 0.98f + k * 0.02f; } }
            if (real && fabsf(out) > 0.05f && kn < 1000) kn++;
            if (g_steer_write && real && g_direct_on && g_src == SRC_WHEEL) {
                float w = -g_direct_cmd; if (w > 1) w = 1; if (w < -1) w = -1;
                RD(float, p8 + 0x264) = w; RD(float, p8 + 0x260) = w;
                // and the front wheels themselves (what MT's SetSteeringAngle does on V)
                for (int i = 0; i < 2 && i < nwh; i++) RD(float, d->wheels[i] + 0xd94) = kr[i] * w;
                wr = w; hits++;
            }
            if (g_nopad && real && g_direct_on && g_src == SRC_WHEEL) { // pedals straight into the car too (MT's SetControlNormal on V)
                RD(float, p8 + 0x250) = g_dthr; RD(float, p8 + 0x254) = g_dbrk;
            }
            u64 tn = now_ms();
            if (tn - lastlog > 1000) { lastlog = tn;
                float vf2 = vx * RD(float, p8 + 0x1a0) + vy * RD(float, p8 + 0x1a4) + vz * RD(float, p8 + 0x1a8);
                float yawr = RD(float, p8 + 0x180) * RD(float, p8 + 0x1b0) + RD(float, p8 + 0x184) * RD(float, p8 + 0x1b4) + RD(float, p8 + 0x188) * RD(float, p8 + 0x1b8);
                mlog("direct: nopad %d thr %.2f brk %.2f (car %.2f %.2f) rpm/gear see gear line", g_nopad, g_dthr, g_dbrk, RD(float, p8 + 0x250), RD(float, p8 + 0x254));
                mlog("direct: on %d real %d hits %d wrote %.3f | in %.3f out %.3f | wheel0 %.3f wheel1 %.3f k %.2f %.2f | speed %.1f yaw %.3f eff_angle %.3f",
                     g_steer_write, real, hits, wr, in, out, RD(float, d->wheels[0] + 0xd94), RD(float, d->wheels[1] + 0xd94), kr[0], kr[1], v, yawr, vf2 > 2 ? yawr * 2.7f / vf2 : 0.0f); hits = 0; }
        }
        { // research (direct steering, like MT's patch on V): where does this context live, who called, what does it point to
            static u64 last; u64 tn = now_ms(); static int n;
            if (n < 12 && tn - last > 3000) { last = tn; n++; volatile u64 here = (u64)&here;
                mlog("dtdiag ret %llx ctx %llx p8 %llx sp %llx  in %.3f out %.3f wheel0 steer %.3f", r->ret, ctx, p8, here, in, out, RD(float, d->wheels[0] + 0xd94));
                if (n <= 3) { static u64 qb[0x80]; for (int pass = 0; pass < 2; pass++) { u64 base = pass ? p8 : ctx;
                    memset(qb, 0, sizeof qb); for (u32 o = 0; o < sizeof qb; o += 0x100) G->safe_read(base + o, (u8*)qb + o, 0x100);
                    for (int k = 0; k < 0x80; k += 4) mlog("dtdiag %s+%03x: %016llx %016llx %016llx %016llx", pass ? "p8" : "ctx", k * 8, qb[k], qb[k + 1], qb[k + 2], qb[k + 3]); } }
            }
        }
        if (fabsf(in) > 0.04f) {
            float rr = out / in; int bin = (int)(v / 2.0f); if (bin > 39) bin = 39;
            if (rr > 0.03f && rr < 1.3f) { g_red[bin] = g_red_n[bin] ? g_red[bin] * 0.95f + rr * 0.05f : rr; if (g_red_n[bin] < 100000) g_red_n[bin]++; }
        }
    }
}
static volatile float g_e_revs, g_e_idle, g_e_red; static volatile u64 g_e_gb; // for the engine reader
static void __cdecl on_enter(Regs *r) {
    u64 gb = r->rcx;
    if (!ptr_ok(gb)) return;
    AcquireSRWLockExclusive(&g_savelock);
    if (g_saved.on && g_saved.gb == gb) { RD(i32, gb + OFF_DRIVE) = g_saved.state; RD(float, gb + OFF_CLUTCH) = g_saved.clutch; g_saved.on = false; }
    ReleaseSRWLockExclusive(&g_savelock);

    float thr = xmm(r, 1), idle = xmm(r, 2), red = xmm(r, 3), revs;
    memcpy(&revs, (u8*)&r->ret + 0x28, 4);
    i32 engaged = RD(i32, gb + OFF_ENGAGED), wanted = RD(i32, gb + OFF_WANTED), gears = RD(i32, gb + OFF_GEARS);
    i32 hi = RD(i32, gb + OFF_HIGH), lo = RD(i32, gb + OFF_LOW), rev = RD(i32, gb + OFF_REV), first = RD(i32, gb + OFF_FIRST);
    bool cut = engaged != wanted || (red > 0 && revs >= 0.95f * red);
    bool feeding = wheel_feeding();
    (void)feeding; cand_see(gb, thr, g_drv_rt, cut, true);
    { // every car driving around (traffic too) hands its handling block to the dumper: no need to sit in each car
      u64 h = RD(u64, gb + 8); static u64 recent[8]; static int ri; bool seen = false;
      for (int i = 0; i < 8; i++) if (recent[i] == h) seen = true;
      if (!seen && ptr_ok(h)) { recent[ri] = h; ri = (ri + 1) & 7; LONG k = InterlockedIncrement(&g_hq_n) - 1; g_hq[k & 127] = h; } }
    { DtInfo *d0 = g_tls_dt != TLS_OUT_OF_INDEXES ? (DtInfo*)TlsGetValue(g_tls_dt) : NULL;
      if (d0 && d0->is_player && d0->p8) { // the locked player car: authoritative
          g_pos_ident_t = now_ms();
          if (gb != g_player) { g_player = gb; g_player_seen = g_pos_ident_t; g_held = -1; g_hand_ptr = RD(u64, gb + 8); mlog("player gearbox %llx (by position), handling %llx", gb, g_hand_ptr); }
      } }
    if (gb != g_player) return;
    g_player_seen = now_ms(); g_e_revs = revs; g_e_idle = idle; g_e_red = red; g_e_gb = gb;
    { DtInfo *d = g_tls_dt != TLS_OUT_OF_INDEXES ? (DtInfo*)TlsGetValue(g_tls_dt) : NULL;
      if (d && d->n > 0 && d->p8) {
          AcquireSRWLockExclusive(&g_dtlock);
          g_nwhl = d->n; for (int i = 0; i < d->n; i++) g_whl[i] = d->wheels[i];
          G->safe_read(d->p8, g_dtsnap, sizeof g_dtsnap); g_dt_seen = g_player_seen;
          Phys ph = {0};
          memcpy(ph.vel, g_dtsnap + 0x170, 12); memcpy(ph.ang, g_dtsnap + 0x180, 12); memcpy(ph.right, g_dtsnap + 0x190, 12);
          memcpy(ph.fwd, g_dtsnap + 0x1a0, 12); memcpy(ph.up, g_dtsnap + 0x1b0, 12); memcpy(ph.pos, g_dtsnap + 0x1c0, 12);
          ph.nw = d->n > 4 ? 4 : d->n; ph.nreal = d->n;
          for (int i = 0; i < ph.nw; i++) { float w = 0, c = 0, ro = 0, dr = 0; G->safe_read(d->wheels[i] + 0xb94, (u8*)&w, 4); G->safe_read(d->wheels[i] + 0x80, (u8*)&c, 4);
              G->safe_read(d->wheels[i] + 0x14, (u8*)&ro, 4); G->safe_read(d->wheels[i] + 0xb44, (u8*)&dr, 4); ph.wspeed[i] = w; ph.comp[i] = c; ph.rot[i] = ro; ph.drive[i] = dr;
              G->safe_read(d->wheels[i] + 0xbbc, (u8*)&ph.load[i], 4); // 0.9.64: wheel +0xbbc = tyre vertical load (N) - 4-wheel sum = 99.3% of m*g parked (17.12 recording)
              G->safe_read(d->wheels[i] + 0x84, (u8*)&ph.depth[i], 4); G->safe_read(d->wheels[i] + 0x128, (u8*)&ph.m16[i], 2); G->safe_read(d->wheels[i] + 0x13c, &ph.off[i], 1); // 0.9.78
              u32 mt = 0; G->safe_read(d->wheels[i] + 0x1388, (u8*)&mt, 4); ph.mat[i] = (u8)mt; // wheel +0x1388: surface material under the tyre
              float fv[3] = {0}; G->safe_read(d->wheels[i] + 0xb30, (u8*)fv, 12);              // wheel +0xb30: tyre force (world, N) - corr 0.93
              ph.flat[i] = fv[0] * ph.right[0] + fv[1] * ph.right[1] + fv[2] * ph.right[2]; } // with lateral accel in the 0.9.30 recording
          if (d->n >= 2) { G->safe_read(d->wheels[0] + 0xd94, (u8*)&ph.steer_l, 4); G->safe_read(d->wheels[1] + 0xd94, (u8*)&ph.steer_r, 4); }
          ph.t = g_player_seen; { LARGE_INTEGER q, f; QueryPerformanceCounter(&q); QueryPerformanceFrequency(&f); ph.ts = (double)q.QuadPart / (double)f.QuadPart; } g_phys = ph; lr_capture(d, &ph);
          ReleaseSRWLockExclusive(&g_dtlock);
      } }
    bool sane = gears >= 2 && gears <= 16 && first >= 0 && first < gears && engaged >= 0 && engaged < gears && hi < gears && lo >= 0 && lo <= hi;
    if (!sane) return;
    int top = gears - 1;
    g_show_gear = (rev >= 0 && engaged == rev) ? -1 : (engaged < first ? 0 : engaged - first + 1);
    g_show_rpm = revs * RADS_TO_RPM; g_show_share = red > 0 ? revs / red : 0;
    g_a_gear = g_show_gear; g_a_share = g_show_share;
    if (!C.enabled || C.mode == MODE_GAME) { g_held = -1; return; }

    u64 table = RD(u64, gb + OFF_RATIOS);
    float ratio[16] = {0};
    if (ptr_ok(table & ~7ull)) for (int g = 0; g < gears; g++) ratio[g] = RD(float, table + 4 * g);
    float now_ratio = ratio[engaged]; g_rt_0 = first; for (int g = 0; g < 16; g++) g_rt[g] = ratio[g];
    bool trusted = now_ratio > 0 && red > idle && idle > 0 && revs >= 0 && revs <= 1.5f * red;
    #define REVS_AT(g) (trusted && ratio[g] > 0 ? revs * ratio[g] / now_ratio / red : -1.0f)

    int gear = g_held;
    if (gear < first || gear > top) gear = engaged > first ? engaged : first;
    u64 t = now_ms();
    LONG pending = InterlockedExchange(&g_pending, 0);
    { static u64 sel_gb; if (sel_gb != gb) { sel_gb = gb; g_sel = 1; } }
    float spd_ = fabsf(g_car_speed); bool dr = dr_on();
    if (dr) { if (g_sel != 1) gear = first; if (pending && (g_sel != 1 || spd_ < 2)) pending = 0; if (pending) g_tip_t = t; }
    else if (!C.rev_ikt) g_sel = 1;
    else if (!(C.mode == MODE_MANUAL && C.hshifter)) {
        if (g_sel != 1) {
            if (pending > 0) { g_sel = g_sel == -1 ? 0 : 1; pending = 0; }
            else if (pending < 0) { if (g_sel == 0) g_sel = -1; pending = 0; }
            gear = first;
        } else if (pending < 0 && gear <= first && !(C.mode == MODE_AUTO && engaged > first)) { g_sel = 0; pending = 0; gear = first; }
    } else g_sel = 1;
    if (C.mode == MODE_MANUAL && C.hshifter && g_h_req != -2) { // H-shifter: the gate you're in is the gear (R uses 1st; the game reverses)
        int h = g_h_req; int want = h >= 1 ? first + h - 1 : first; if (want > top) want = top;
        { static int rw = -1; if (g_cshift && want != gear && g_in.clutch < 0.5f && spd_ > 1) { if (rw != want) g_refused_at = t; rw = want; want = gear; } else rw = -1; }
        if (want < gear) { float rv = REVS_AT(want); if (C.overrev_block && rv > C.overrev) { g_refused_at = t; want = gear; } }
        gear = want;
    } else if (C.mode == MODE_MANUAL) {
        if (g_cshift && pending && g_dr != 2 && g_src == SRC_WHEEL && C.use_clutch_pedal && g_in.clutch < 0.5f && spd_ > 1) { pending = 0; g_refused_at = t; } // no clutch, no gear
        for (; pending > 0; pending--) if (gear < top) gear++;
        for (; pending < 0; pending++)
            if (gear > first) {
                float rv = REVS_AT(gear - 1);
                if (C.overrev_block && rv > C.overrev) g_refused_at = t; else gear--;
            }
        if (g_dr == 2 && !C.hshifter && engaged == wanted && t - g_last_shift > 450 && trusted) { // semi-automatic: down by itself as the car slows, up only at the limiter
            float share = revs / red; if (gear > first && gear == engaged && (share < 0.24f || spd_ < 1.5f) && REVS_AT(gear - 1) < 0.8f) { gear--; g_last_shift = t; } else if (gear < top && gear == engaged && share > 0.985f && thr > 0.5f && spd_ > 3) { gear++; g_last_shift = t; } }
    } else { // MODE_AUTO
        if (pending > 0 && gear < top) { gear++; g_last_shift = t; }          // paddles still work as tiptronic
        else if (pending < 0 && gear > first && !(REVS_AT(gear - 1) > C.overrev)) { gear--; g_last_shift = t; }
        else if (dr && (g_sel != 1 || (g_tip_t && t - g_tip_t < 5000 && spd_ > 3 && revs / red < 0.97f && revs / red > 0.2f))) ; // R and N: no shifts. After a paddle the gear stays 5 s
        else if (engaged == wanted && t - g_last_shift > (u64)C.shift_delay_ms && trusted) {
            float k = thr < 0 ? 0 : thr > 1 ? 1 : thr;
            float share = revs / red;
            float up = C.up_lo + (C.up_hi - C.up_lo) * k, dn = C.dn_lo + (C.dn_hi - C.dn_lo) * k;
            // 0.9.38: revs come from the driven wheels, so a car stuck with spinning wheels (kerb, grass) "upshifted" to
            // 4th at 0 km/h and had no pull left. Below ~7 km/h: no upshift, and back down towards 1st.
            bool crawl = fabsf(g_car_speed) < 2.0f;
            if (crawl && gear > first && gear == engaged) { gear--; g_last_shift = t; }
            else if (!crawl && gear == engaged && share >= up && gear < top && REVS_AT(gear + 1) > 0.20f) { gear++; g_last_shift = t; } // 0.9.49: was > dn+0.05 - with wide gear ratios the next gear lands low (e.g. 0.46) so it NEVER upshifted and pinned the engine at redline
            else if (gear == engaged && gear > first && share < dn && REVS_AT(gear - 1) < up - 0.05f) { gear--; g_last_shift = t; }
        }
    }
    { static int prev = -1; static u64 prev_gb; if (prev_gb == gb && prev >= first && gear != prev) { g_shift_dir = gear > prev ? 1 : -1; g_shift_t = t; } prev = gear; prev_gb = gb; }
    g_held = gear;
    int lo_bound = lo > first ? lo : first, hi_bound = hi > first ? hi : first;
    if (gear < lo_bound) gear = lo_bound; if (gear > hi_bound) gear = hi_bound;
    bool fwd_only = spd_ < 3 && (dr ? g_sel == 1 : !C.rev_ikt && g_rev_hold > 0.25f && g_creep_on && g_chan_ped && g_src == SRC_WHEEL && g_pdir > 0); // creeping forward: the box leaves R by itself
    i32 new_lo = (gear == first && rev >= 0 && rev < first && !fwd_only) ? (lo < rev ? lo : rev) : gear;

    UnderWay *u = (UnderWay*)TlsGetValue(g_tls);
    if (!u) { u = (UnderWay*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *u); TlsSetValue(g_tls, u); }
    if (!u || u->n >= 16) return;
    u->e[u->n].ret = r->ret; u->e[u->n].gb = gb; u->e[u->n].hi = hi; u->e[u->n].lo = lo; u->n++;
    RD(i32, gb + OFF_HIGH) = gear; RD(i32, gb + OFF_LOW) = new_lo;
    r->ret = g_after;
}

static void __cdecl on_return(u64 rax, u64 *slot) {
    (void)rax;
    UnderWay *u = (UnderWay*)TlsGetValue(g_tls);
    if (!u || u->n <= 0) { mlog("FATAL: return stub without a saved return"); TerminateProcess(GetCurrentProcess(), 3); }
    u->n--;
    u64 gb = u->e[u->n].gb;
    *slot = u->e[u->n].ret;
    RD(i32, gb + OFF_HIGH) = u->e[u->n].hi; RD(i32, gb + OFF_LOW) = u->e[u->n].lo;
    float c = g_in.clutch;
    if (C.enabled && C.mode != MODE_GAME && gb == g_player && c > 0.02f) {
        i32 own = RD(i32, gb + OFF_DRIVE);
        if (own >= 0 && own <= 4) {
            bool full = !C.clutch_smooth ? c >= C.clutch_point : c >= 0.97f;
            if (full || C.clutch_smooth) {
                AcquireSRWLockExclusive(&g_savelock);
                g_saved.gb = gb; g_saved.state = own; g_saved.clutch = RD(float, gb + OFF_CLUTCH); g_saved.on = true;
                ReleaseSRWLockExclusive(&g_savelock);
                if (full) RD(i32, gb + OFF_DRIVE) = DRIVE_NONE;
                else { RD(i32, gb + OFF_DRIVE) = DRIVE_CLUTCH; RD(float, gb + OFF_CLUTCH) = 1.0f - c; }
            }
        }
    }
}

// --- thunks (same layout as Manual-6's hook.rs) ---
static u8 *near_page(u64 base) {
    const u64 GR = 0x10000; u64 above = (base + GR - 1) & ~(GR - 1);
    for (u64 k = 0; k < (1u << 14); k++) {
        u64 hints[2] = {base > (k + 1) * GR ? base - (k + 1) * GR : 0, above + k * GR};
        for (int h = 0; h < 2; h++) {
            if (!hints[h]) continue;
            void *p = VirtualAlloc((void*)(uintptr_t)(hints[h] & ~(GR - 1)), 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
            if (p) return (u8*)p;
        }
    }
    return NULL;
}
static int emit(u8 *c, int n, const u8 *b, int len) { memcpy(c + n, b, len); return n + len; }
static int emit64(u8 *c, int n, u64 v) { memcpy(c + n, &v, 8); return n + 8; }

static int before_thunk(u8 *c, u64 before, const u8 *replaced, int rlen, u64 resume) {
    int n = 0;
    static const u8 push[] = {0x9C,0x50,0x51,0x52,0x41,0x50,0x41,0x51,0x41,0x52,0x41,0x53, 0x48,0x81,0xEC,0x88,0,0,0};
    n = emit(c, n, push, sizeof push);
    for (int x = 0; x < 6; x++) { u8 m[] = {0xF3,0x0F,0x7F,(u8)(0x44 | x << 3),0x24,(u8)(0x20 + 0x10 * x)}; n = emit(c, n, m, 6); }
    static const u8 lea[] = {0x48,0x8D,0x8C,0x24,0x88,0,0,0, 0x48,0xB8};
    n = emit(c, n, lea, sizeof lea); n = emit64(c, n, before);
    static const u8 call[] = {0xFF,0xD0}; n = emit(c, n, call, 2);
    for (int x = 0; x < 6; x++) { u8 m[] = {0xF3,0x0F,0x6F,(u8)(0x44 | x << 3),0x24,(u8)(0x20 + 0x10 * x)}; n = emit(c, n, m, 6); }
    static const u8 pop[] = {0x48,0x81,0xC4,0x88,0,0,0, 0x41,0x5B,0x41,0x5A,0x41,0x59,0x41,0x58,0x5A,0x59,0x58,0x9D};
    n = emit(c, n, pop, sizeof pop);
    n = emit(c, n, replaced, rlen);
    static const u8 jmp[] = {0xFF,0x25,0,0,0,0}; n = emit(c, n, jmp, 6); n = emit64(c, n, resume);
    return n;
}
static int after_code(u8 *c, u64 after) {
    int n = 0;
    static const u8 a[] = {0x48,0x83,0xEC,0x08,0x50,0x48,0x83,0xEC,0x30, 0xF3,0x0F,0x7F,0x44,0x24,0x20,
                           0x48,0x89,0xC1,0x48,0x8D,0x54,0x24,0x38, 0x48,0xB8};
    n = emit(c, n, a, sizeof a); n = emit64(c, n, after);
    static const u8 b[] = {0xFF,0xD0, 0xF3,0x0F,0x6F,0x44,0x24,0x20, 0x48,0x83,0xC4,0x30,0x58,0xC3};
    return emit(c, n, b, sizeof b);
}

static u64 scan_title(void) {
    MEMORY_BASIC_INFORMATION mi; u8 *p = (u8*)0x10000;
    while (VirtualQuery(p, &mi, sizeof mi) == sizeof mi) {
        u64 b = (u64)(uintptr_t)mi.BaseAddress;
        if (mi.State == MEM_COMMIT && !(b & 0xffff) && !(mi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) {
            u8 hdr[2]; u8 pro[8];
            if (G->safe_read(b, hdr, 2) && hdr[0] == 'M' && hdr[1] == 'Z' &&
                G->safe_read(b + UPDATE_RVA, pro, 8) && !memcmp(pro, PROLOGUE, 8)) return b;
        }
        u8 *next = (u8*)mi.BaseAddress + mi.RegionSize;
        if (next <= p) break; p = next;
        if ((u64)(uintptr_t)p >= 0x7FFFFFFF0000ull) break;
    }
    return 0;
}
// ---- vehicle control channels (GTA VI's own C++ vehicle inputs, named by joaat: "STEERING", "THROTTLE", "BRAKE") ----
// veh_ctrl_get_steering / _throttle / _brake are what the car reads every frame. MT6 replaces them: for the player's car
// (found by matching the channel to what MT6 itself is steering) it hands back the wheel and pedals directly - the GTA VI
// counterpart of MT's control/steering writes on V. Anything else goes to the game's original function untouched.
typedef u64 (*ChanRead)(void *, float *, u64);
static ChanRead tr_read;
#define H_STEER 0x74d5e091u
#define H_THR   0xea0151dcu
#define H_BRK   0x0e83633cu
static void *volatile g_pctl; static volatile int g_pctl_sign = 1;
static volatile float g_ch_out[3]; static volatile LONG g_ch_calls[3], g_ch_over[3];
static u64 g_rets[8]; static LONG g_retn[8];
static bool chan_active(void) { return g_chan_on && C.enabled && g_player && g_in_veh && g_src == SRC_WHEEL && now_ms() - g_player_seen < 400; }
// which control object is the player's: its STEERING follows what MT6 sends (sign included). Strict: high correlation over
// many reads, and a lock only moves when the old object has gone quiet.
static volatile u64 g_struct_ctl_unused; // (declared above) the player's control object found from the car itself (no guessing)
static void chan_find_struct(void) {
    u64 veh = G->current_vehicle ? G->current_vehicle() : 0;
    if (!g_in_veh || !ptr_ok(veh)) { g_struct_ctl = 0; return; }
    u32 idx = 0; if (!G->safe_read(veh + 0x9c, (u8*)&idx, 4)) return;
    if ((idx & 0x3e0000) != 0x40000) return;                    // same guard as the game's lookup
    typedef u64 (*Look)(u32); u64 ctl = ((Look)(uintptr_t)(g_base + 0x4ec2d10))(idx);
    u64 own = 0; if (!ptr_ok(ctl) || !G->safe_read(ctl + 8, (u8*)&own, 8) || (own & ~15ull) != veh) return;
    if (g_struct_ctl != ctl) {
        g_struct_ctl = ctl;
        g_pctl_sign = -1;   // 0.9.71: always, see chan_learn
        if ((u64)(uintptr_t)g_pctl != ctl) { g_pctl = (void*)(uintptr_t)ctl;
            mlog("chan: player's control object %llx (from the car %llx, no guessing)", ctl, veh); } } }
static void chan_learn(void *ctl, float v) {
    static void *cand[16]; static float sxy[16], sxx[16], syy[16]; static int cn[16]; static u64 seen_lock;
    if (ctl == g_pctl) seen_lock = now_ms();
    float x = g_pad_sent;
    // 0.9.71: found from the car itself -> the channel's sign is a fact of the game's code (-1), not something to guess. It was
    // 'learned' by comparing with the virtual pad; LMB / LarpSandwich have no virtual pad, so ~60 reads of idle rim jitter
    // flipped it to +1 (log: corr 0.923 at standstill) and the car turned the opposite way of the rim.
    if (g_struct_ctl) return;
    if (!g_xi_hooked) return;   // no virtual pad reaches the game here: nothing to compare with
    if (!(C.enabled && g_player && g_in_veh && fabsf(x) > 0.25f && fabsf(v) > 0.02f)) return;
    int i; for (i = 0; i < 16 && cand[i] != ctl; i++);
    if (i == 16) { static int rr; i = rr++ & 15; cand[i] = ctl; sxy[i] = sxx[i] = syy[i] = 0; cn[i] = 0; }
    sxy[i] += x * v; sxx[i] += x * x; syy[i] += v * v; cn[i]++;
    if (cn[i] > 150) {
        float c = sxy[i] / sqrtf(sxx[i] * syy[i] + 1e-9f);
        if (fabsf(c) > 0.95f && g_pctl != ctl && (!g_pctl || now_ms() - seen_lock > 1000)) {
            g_pctl = ctl; g_pctl_sign = c > 0 ? 1 : -1; seen_lock = now_ms();
            mlog("chan: player's control object %p (sign %d, corr %.3f, %d reads)", ctl, g_pctl_sign, c, cn[i]); }
        if (cn[i] > 2000) { sxy[i] *= 0.5f; sxx[i] *= 0.5f; syy[i] *= 0.5f; cn[i] = 1000; }
    }
}
// every read of a vehicle control channel goes through here (game+0x4ec2da0: ctl, out {value, flag}, key = hash << 32)
static u64 my_read(void *ctl, float *out, u64 key) {
    u64 r = tr_read(ctl, out, key);
    u32 h = (u32)(key >> 32); int k = h == H_STEER ? 0 : h == H_THR ? 1 : h == H_BRK ? 2 : -1;
    if (k < 0 || !out) return r;
    float v = out[0];
    InterlockedIncrement(&g_ch_calls[k]);
    if (k == 0) chan_learn(ctl, v);
    if (ctl != g_pctl) return r;
    g_ch_orig[k] = v;
    if (k == 0) { u64 ra = (u64)(uintptr_t)__builtin_return_address(0); int e;
        for (e = 0; e < 8 && g_rets[e] && g_rets[e] != ra; e++);
        if (e < 8) { g_rets[e] = ra; g_retn[e]++; } }
    // reverse style 0 (game, default): holding the brake at a stop reverses like the stock game - the game turns it into a
    // negative THROTTLE, so the pedals are left to it while it reverses.
    // reverse style 1 (ikt's HandlePedalsGround): in a forward gear the brake only brakes; in R the gas pedal drives
    // backwards (GTA VI: negative THROTTLE) and the brake brakes. g_dthr/g_dbrk are already swapped in R
    static volatile float last_thr; if (k == 1) last_thr = v;
    bool game_rev = !rev_sel() && (last_thr < -0.02f || g_show_gear == -1);
    // 0.9.22 overrode the steering here as soon as the car was found and the user felt the car + rim pulled into the
    // turn at 50+ km/h; 0.9.21 (no override, steering through the virtual pad) felt right. So: steering override only
    // when switched on (ini chan_steer=1), pedal override only for ikt-style reverse (it needs it)
    bool ped_stock = dr_on() || (!C.rev_ikt && (g_chan_ped || g_vpad_ignored));  // 0.9.53: off by default (0.9.31 = virtual pad); on by itself if the game ignores the pad   // 0.9.36: MT6 does the stock reverse itself (no virtual pad needed)
    bool want = k == 0 ? g_chan_steer_on : (C.rev_ikt || ped_stock);
    if (want && chan_active() && !(k > 0 && game_rev && !ped_stock)) {
        float o = k == 0 ? g_pctl_sign * g_chan_steer
                : ped_stock ? (k == 1 ? g_pout_thr : g_pout_brk)
                : k == 1 ? (g_rev_sel ? -g_dbrk : g_dthr) : (g_rev_sel ? g_dthr : g_dbrk);
        out[0] = o; g_ch_out[k] = o; InterlockedIncrement(&g_ch_over[k]);
    } else g_ch_out[k] = v;
    return r;
}
// replace a function: entry -> jmp to our C function; trampoline = the stolen bytes + jmp back
static bool replace_fn(u64 entry, const u8 *expect, int steal, void *repl, void **tramp, const char *name) {
    u8 cur[16]; if (!G->safe_read(entry, cur, 16) || memcmp(cur, expect, steal)) { mlog("chan: %s skipped (bytes differ)", name); return false; }
    u8 *p = near_page(entry); if (!p) return false;
    int n = 0; static const u8 ja[] = {0xFF,0x25,0,0,0,0};
    n = emit(p, n, ja, 6); n = emit64(p, n, (u64)(uintptr_t)repl);
    u8 *t = p + 32; int m = 0; m = emit(t, m, cur, steal); m = emit(t, m, ja, 6); m = emit64(t, m, entry + steal);
    DWORD old; VirtualProtect(p, 4096, PAGE_EXECUTE_READ, &old); FlushInstructionCache(GetCurrentProcess(), p, 4096);
    *tramp = t;
    i64 rel = (i64)(uintptr_t)p - (i64)(entry + 5); if (rel > INT32_MAX || rel < INT32_MIN) return false;
    u8 j[8]; memcpy(j, cur, 8); j[0] = 0xE9; i32 r32 = (i32)rel; memcpy(j + 1, &r32, 4); for (int i = 5; i < steal && i < 8; i++) j[i] = 0x90;
    if (!VirtualProtect((void*)(uintptr_t)entry, 8, PAGE_EXECUTE_READWRITE, &old)) return false;
    u64 v; memcpy(&v, j, 8); InterlockedExchange64((volatile LONG64*)(uintptr_t)entry, (LONG64)v);
    VirtualProtect((void*)(uintptr_t)entry, 8, old, &old); FlushInstructionCache(GetCurrentProcess(), (void*)(uintptr_t)entry, 8);
    mlog("chan: %s replaced at %llx", name, entry); return true;
}
// research: who uses the player's scaled steering (game+0x4fe3410 = STEERING x per-vehicle factor): its callers are
// where the game turns the input into the car's steering (and smooths it)
typedef float (*ScGet)(void *); static ScGet tr_sc; static u64 g_scr[8]; static LONG g_scn[8];
static float my_sc(void *c) { float v = tr_sc(c);
    if (c == g_pctl) { u64 ra = (u64)(uintptr_t)__builtin_return_address(0); int e; for (e = 0; e < 8 && g_scr[e] && g_scr[e] != ra; e++); if (e < 8) { g_scr[e] = ra; g_scn[e]++; } }
    return v; }
// 0.9.55: the game's own counter-steer. game+0x5047db0 builds the car's steering from the STEERING channel:
//   +0x20 = STEERING (0x74d5e091) - [obj+0xf0]   (game+0x5048024: vsubss xmm0,xmm0,xmm6)
// [obj+0xf0] is the game's own steering correction; it made the car swing left-right at speed with a wheel
// (steerfind 13/12 21:54: X+0x20 written at game+0x5048043 every frame). ikt's MT on V takes the game's steering
// out completely. While the wheel drives, that one subtraction is skipped; the bytes go back otherwise.
static int g_asst_ok = -1, g_asst_on;
static void assist_patch(bool want) {
    if (!g_base) return; u64 a = g_base + 0x5048024;
    static const u8 ORIG[4] = {0xC5,0xFA,0x5C,0xC6}, NOP4[4] = {0x0F,0x1F,0x40,0x00};
    if (g_asst_ok < 0) { u8 b[4]; g_asst_ok = G->safe_read(a, b, 4) && (!memcmp(b, ORIG, 4) || !memcmp(b, NOP4, 4));
        mlog("assist: game counter-steer at game+5048024 %s", g_asst_ok ? "found" : "NOT found (other game build) - left alone"); }
    if (!g_asst_ok || (int)want == g_asst_on) return;
    DWORD old; if (!VirtualProtect((void*)(uintptr_t)a, 4, PAGE_EXECUTE_READWRITE, &old)) return;
    u32 v; memcpy(&v, want ? NOP4 : ORIG, 4); InterlockedExchange((volatile LONG*)(uintptr_t)a, (LONG)v);
    VirtualProtect((void*)(uintptr_t)a, 4, old, &old); FlushInstructionCache(GetCurrentProcess(), (void*)(uintptr_t)a, 4);
    g_asst_on = want; mlog("assist: game counter-steer %s", want ? "OFF (wheel drives)" : "back ON"); }
static void install_chan_hooks(void) {
    static const u8 E_SC[] = {0x56,0x48,0x83,0xEC,0x40};                       // push rsi; sub rsp,40
    replace_fn(g_base + 0x4fe3410, E_SC, 5, (void*)my_sc, (void**)&tr_sc, "scaled steering");
    static const u8 E_RD[] = {0x41,0x56,0x56,0x57,0x53,0x48,0x83,0xEC,0x28};   // push r14/rsi/rdi/rbx; sub rsp,28
    replace_fn(g_base + 0x4ec2da0, E_RD, 9, (void*)my_read, (void**)&tr_read, "vehicle control channel reader");
}

// ---- 0.9.40 field of view (ported from LarpCity's fov.rs, GPL-3.0, build 1.0.2.1): the game makes the main viewport from
// a copy of the camera frame (game+0x4a24896: call game+0x874e80, rdx = frame, +0x50 = vertical FOV in degrees). The
// copy's FOV is widened there, so projection, culling and DLSS/frame generation follow and nothing compounds.
// First person from camInterface::ms_GameplayDirector (game+0x99fece8) +0xbec; a cinematic/cutscene camera
// (ms_DominantRenderedDirector game+0x98c14e8 != gameplay) is left alone. Values = horizontal degrees at 16:9 of the
// view's own normal width (better than Larp's single 50 deg reference: first person in a car is ~43 deg vertical).
static float g_fov_unused_;        // (declared earlier)
// g_fov: 0 third on foot, 1 third vehicle, 2 first on foot, 3 first vehicle; 0 = game's
static const float FOV_BASE_V[4] = {50.0f, 50.0f, 54.0f, 43.0f};
static const char *FOV_KEY[4] = {"fov_tp_foot", "fov_tp_veh", "fov_fp_foot", "fov_fp_veh"};
static volatile int g_fov_view = -1; static volatile float g_fov_in, g_fov_out;
static float fov_factor(int v) { float h = g_fov[v]; if (h <= 1.0f) return 1.0f;
    float want = tanf(h * 3.14159265f / 360.0f) * 9.0f / 16.0f, base = tanf(FOV_BASE_V[v] * 3.14159265f / 360.0f);
    float f = want / base; return f < 1.0f ? 1.0f : f; }
static void __cdecl fov_adjust(u8 *frame) {
    if (!frame || !ptr_ok((u64)(uintptr_t)frame)) return;
    float fov = *(float*)(frame + 0x50);
    if (!(fov > 1.0f && fov < 130.0f)) return;
    u64 gp = *(u64*)(uintptr_t)(g_base + 0x99fece8), dom = *(u64*)(uintptr_t)(g_base + 0x98c14e8);
    int view = -1;
    if (ptr_ok(gp) && dom == gp) { bool fp = *(volatile u8*)(uintptr_t)(gp + 0xbec) != 0; bool veh = g_player && g_in_veh && now_ms() - g_player_seen < 500;
        view = (fp ? 2 : 0) + (veh ? 1 : 0); }
    static float cur = 1.0f; static u64 last;
    u64 t = now_ms(); float dt = last ? (t - last) / 1000.0f : 0; last = t;
    float want = view >= 0 ? fov_factor(view) : 1.0f;
    if (view < 0 || g_fov_view < 0 || dt > 0.5f) cur = want; else cur += (want - cur) * (1.0f - expf(-dt / 0.15f));
    g_fov_view = view; g_fov_in = fov;
    if (cur <= 1.0005f) { g_fov_out = fov; return; }
    float w = (fov - 20.0f) / ((view >= 0 ? FOV_BASE_V[view] : 50.0f) - 20.0f); if (w > 1) w = 1; if (w <= 0) { g_fov_out = fov; return; } // scopes / zoom: less or none
    float f = 1.0f + (cur - 1.0f) * w;
    float o = 2.0f * atanf(tanf(fov * 3.14159265f / 360.0f) * f) * 360.0f / (2.0f * 3.14159265f); if (o > 130.0f) o = 130.0f;
    *(float*)(frame + 0x50) = o; g_fov_out = o; }
static void install_fov_hook(void) {
    u64 site = g_base + 0x4a24896, orig = g_base + 0x874e80; u8 b[5];
    if (!G->safe_read(site, b, 5) || b[0] != 0xE8) { mlog("fov: call site not found, FOV options do nothing"); return; }
    i32 rel; memcpy(&rel, b + 1, 4); u64 tgt = site + 5 + (i64)rel;
    u64 chain = orig;
    if (tgt != orig) { u8 h[4] = {0}; G->safe_read(tgt, h, 4);
        if (h[0] == 0x50 && h[1] == 0x51 && h[2] == 0x52 && h[3] == 0x41) mlog("fov: an earlier MTVI in this game session hooked it - taking it over");
        else { chain = tgt; mlog("fov: another mod (Larp's own FOV?) hooked it - chained after it"); } }
    u8 *p = near_page(site); if (!p) { mlog("fov: no memory near the game"); return; }
    static const u8 pre[] = {0x50,0x51,0x52,0x41,0x50,0x41,0x51,0x41,0x52,0x41,0x53,   // push rax rcx rdx r8 r9 r10 r11
        0x48,0x81,0xEC,0x80,0x00,0x00,0x00};                                          // sub rsp,0x80
    int n = emit(p, 0, pre, sizeof pre);
    for (int i = 0; i < 6; i++) { u8 m[] = {0xF3,0x0F,0x7F,(u8)(0x44 | (i << 3)),0x24,(u8)(0x20 + i * 16)}; n = emit(p, n, m, 6); } // movdqu [rsp+20+i*16], xmm_i
    static const u8 mv[] = {0x48,0x89,0xD1, 0x48,0xB8}; n = emit(p, n, mv, 5); n = emit64(p, n, (u64)(uintptr_t)fov_adjust); // mov rcx,rdx; mov rax,fn
    static const u8 cl[] = {0xFF,0xD0}; n = emit(p, n, cl, 2);                         // call rax
    for (int i = 0; i < 6; i++) { u8 m[] = {0xF3,0x0F,0x6F,(u8)(0x44 | (i << 3)),0x24,(u8)(0x20 + i * 16)}; n = emit(p, n, m, 6); }
    static const u8 post[] = {0x48,0x81,0xC4,0x80,0x00,0x00,0x00, 0x41,0x5B,0x41,0x5A,0x41,0x59,0x41,0x58,0x5A,0x59,0x58, 0xFF,0x25,0,0,0,0};
    n = emit(p, n, post, sizeof post); n = emit64(p, n, chain);
    DWORD old; VirtualProtect(p, 4096, PAGE_EXECUTE_READ, &old); FlushInstructionCache(GetCurrentProcess(), p, 4096);
    i64 r2 = (i64)(uintptr_t)p - (i64)(site + 5); if (r2 > INT32_MAX || r2 < INT32_MIN) { mlog("fov: stub too far"); return; }
    if (!VirtualProtect((void*)(uintptr_t)site, 5, PAGE_EXECUTE_READWRITE, &old)) return;
    i32 r32 = (i32)r2; memcpy((u8*)(uintptr_t)site + 1, &r32, 4);
    VirtualProtect((void*)(uintptr_t)site, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), (void*)(uintptr_t)site, 5);
    for (int i = 0; i < 4; i++) g_fov[i] = ini_rf(FOV_KEY[i], 0);
    mlog("fov: hooked (tp foot %.0f, tp car %.0f, fp foot %.0f, fp car %.0f; 0 = game's)", g_fov[0], g_fov[1], g_fov[2], g_fov[3]);
}
static void s_fov(float v, uintptr_t u) { int i = (int)u & 3; g_fov[i] = v < 1 ? 0 : v; ini_wf(FOV_KEY[i], g_fov[i]); }
static bool g_hooked;
static const char *install_hook(void) {
    if (g_hooked) return NULL;
    g_base = G->game_base();
    if (!g_base) g_base = scan_title();
    if (!g_base) return L("chưa thấy game (đang chờ game nạp xong)", "game not found yet (waiting for it to load)");
    u64 entry = g_base + UPDATE_RVA;
    u8 found[8];
    if (!G->safe_read(entry, found, 8)) return L("không đọc được hàm hộp số", "cannot read the gearbox function");
    if (memcmp(found, PROLOGUE, 8)) {
        mlog("bytes at %llx: %02x %02x %02x %02x %02x %02x %02x %02x", entry, found[0], found[1], found[2], found[3], found[4], found[5], found[6], found[7]);
        return L("sai bản game (cần GTA VI Xbox 1.0.2.1) hoặc mod khác đã móc vào hàm hộp số", "wrong game build (needs GTA VI Xbox 1.0.2.1) or another mod hooked the gearbox");
    }
    u8 *page = near_page(entry);
    if (!page) return L("không cấp được bộ nhớ gần game", "cannot allocate memory near the game");
    int n = after_code(page, (u64)(uintptr_t)on_return);
    g_after = (u64)(uintptr_t)page;
    u8 *thunk = page + ((n + 15) & ~15);
    before_thunk(thunk, (u64)(uintptr_t)on_enter, PROLOGUE, 8, entry + 8);
    DWORD old; VirtualProtect(page, 4096, PAGE_EXECUTE_READ, &old);
    FlushInstructionCache(GetCurrentProcess(), page, 4096);
    i64 rel = (i64)(uintptr_t)thunk - (i64)(entry + 5);
    if (rel > INT32_MAX || rel < INT32_MIN) return L("thunk quá xa", "hook thunk out of reach");
    u8 jmp[8] = {0xE9, 0, 0, 0, 0, 0x90, 0x90, 0x90}; i32 r32 = (i32)rel; memcpy(jmp + 1, &r32, 4);
    if (!VirtualProtect((void*)(uintptr_t)entry, 8, PAGE_EXECUTE_READWRITE, &old)) return L("VirtualProtect lỗi", "VirtualProtect failed");
    u64 v; memcpy(&v, jmp, 8);
    InterlockedExchange64((volatile LONG64*)(uintptr_t)entry, (LONG64)v); // entry is 16-aligned: one atomic store
    VirtualProtect((void*)(uintptr_t)entry, 8, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void*)(uintptr_t)entry, 8);
    mlog("gearbox hooked at %llx (base %llx), thunk %p", entry, g_base, (void*)thunk);
    g_hooked = true;
    { // drivetrain hook (wheel data), optional
        u64 e2 = g_base + DRIVETRAIN_RVA; u8 f2[8];
        if (G->safe_read(e2, f2, 8) && !memcmp(f2, PROLOGUE, 8)) {
            u8 *p2 = near_page(e2);
            if (p2) {
                before_thunk(p2, (u64)(uintptr_t)on_dt, PROLOGUE, 8, e2 + 8);
                VirtualProtect(p2, 4096, PAGE_EXECUTE_READ, &old); FlushInstructionCache(GetCurrentProcess(), p2, 4096);
                i64 rel2 = (i64)(uintptr_t)p2 - (i64)(e2 + 5);
                if (rel2 <= INT32_MAX && rel2 >= INT32_MIN) {
                    u8 j2[8] = {0xE9, 0, 0, 0, 0, 0x90, 0x90, 0x90}; i32 q = (i32)rel2; memcpy(j2 + 1, &q, 4);
                    VirtualProtect((void*)(uintptr_t)e2, 8, PAGE_EXECUTE_READWRITE, &old);
                    u64 v2; memcpy(&v2, j2, 8); InterlockedExchange64((volatile LONG64*)(uintptr_t)e2, (LONG64)v2);
                    VirtualProtect((void*)(uintptr_t)e2, 8, old, &old); FlushInstructionCache(GetCurrentProcess(), (void*)(uintptr_t)e2, 8);
                    mlog("drivetrain hooked at %llx", e2);
                }
            }
        } else mlog("drivetrain hook skipped (bytes differ)");
    }
    install_chan_hooks(); install_fov_hook();
    return NULL;
}


// ---------------- finding the player's gearbox from Menyoo's current vehicle ----------------
static struct { int kind; u32 o1, o2; } g_rel; // 0 unknown, 1 embedded at veh+o1, 2 pointer at veh+o1, 3 *(*(veh+o1)+o2)
static u64 g_rel_veh, g_rel_retry;

static bool rd_ok(u64 a, void *dst, size_t n) { return G->safe_read(a, (u8*)dst, n); }
static u64 rel_apply(u64 veh) {
    u64 p = 0;
    if (g_rel.kind == 1) return veh + g_rel.o1;
    if (g_rel.kind == 2 && rd_ok(veh + g_rel.o1, &p, 8)) return p;
    if (g_rel.kind == 3 && rd_ok(veh + g_rel.o1, &p, 8) && ptr_ok(p) && rd_ok(p + g_rel.o2, &p, 8)) return p;
    return 0;
}
static void learn_relation(u64 veh, u64 gb) {
    static u8 vb[0x4000], sb[0x1000];
    memset(vb, 0, sizeof vb);
    for (u32 o = 0; o < sizeof vb; o += 0x100) rd_ok(veh + o, vb + o, 0x100);
    if (gb >= veh && gb - veh < sizeof vb) { g_rel.kind = 1; g_rel.o1 = (u32)(gb - veh); goto found; }
    for (u32 o = 0; o < sizeof vb; o += 8) if (*(u64*)(vb + o) == gb) { g_rel.kind = 2; g_rel.o1 = o; goto found; }
    for (u32 o = 0; o < 0x2000; o += 8) {
        u64 p = *(u64*)(vb + o); if (!ptr_ok(p) || p == veh) continue;
        if (gb >= p && gb - p < 0x1000) { g_rel.kind = 4; g_rel.o1 = o; g_rel.o2 = (u32)(gb - p); goto found; }
        if (!rd_ok(p, sb, sizeof sb)) continue;
        for (u32 o2 = 0; o2 < sizeof sb; o2 += 8) if (*(u64*)(sb + o2) == gb) { g_rel.kind = 3; g_rel.o1 = o; g_rel.o2 = o2; goto found; }
    }
    mlog("vehicle %llx -> gearbox %llx: link not found (finder still works)", veh, gb);
    return;
found:
    mlog("vehicle -> gearbox link: kind %d off1 0x%x off2 0x%x (for ikt / SPEC)", g_rel.kind, g_rel.o1, g_rel.o2);
}
static u64 rel_apply2(u64 veh) {
    if (g_rel.kind == 4) { u64 p = 0; if (rd_ok(veh + g_rel.o1, &p, 8) && ptr_ok(p)) return p + g_rel.o2; return 0; }
    return rel_apply(veh);
}
static void find_player(void) {
    u64 t = now_ms();
    u64 veh = G->current_vehicle ? G->current_vehicle() : 0;
    static bool veh_api_ok;
    if (ptr_ok(veh)) veh_api_ok = true;
    else if (veh_api_ok) { if (g_player) { g_player = 0; } return; } // on foot: no player gearbox
    Cand snap[NCAND]; AcquireSRWLockShared(&g_lock); memcpy(snap, g_cand, sizeof snap); ReleaseSRWLockShared(&g_lock);
    // 1) a learned vehicle -> gearbox link
    if (g_rel.kind && ptr_ok(veh)) {
        u64 gb = rel_apply2(veh);
        for (int i = 0; i < NCAND; i++) if (gb && snap[i].gb == gb && t - snap[i].seen < 1000) {
            if (gb != g_player) { g_player = gb; g_player_seen = t; g_held = -1; mlog("player gearbox %llx (link, veh %llx)", gb, veh); }
            return;
        }
    }
    if (t - g_pos_ident_t < 1000) { if (g_player && t - g_player_seen > 1500) g_player = 0; return; } // position identification is working
    // 2) Manual-6's finder: the gearbox whose throttle follows the driver's pedal / trigger / W key
    u64 best = 0; int bs = 0;
    for (int i = 0; i < NCAND; i++) if (t - snap[i].seen < 1000 && snap[i].score > bs) { bs = snap[i].score; best = snap[i].gb; }
    if (bs >= 20 && best != g_player) {
        g_player = best; g_player_seen = t; g_held = -1; mlog("player gearbox %llx (throttle finder, score %d)", best, bs);
        static u64 tried_veh;
        if (!g_rel.kind && ptr_ok(veh) && veh != tried_veh) { tried_veh = veh; learn_relation(veh, best); }
    }
    if (g_player && t - g_player_seen > 1500) g_player = 0;
}

// ---------------- vehicle data recorder (to find tyre / suspension / velocity fields) ----------------
static volatile int g_rec; static u64 g_rec_t0, g_rec_last; static FILE *g_recf;
static struct { u32 off; int n; } g_arr[6]; static int g_narr;
static void rec_start(void) {
    char p[MAX_PATH]; SYSTEMTIME st; GetLocalTime(&st);
    snprintf(p, sizeof p, "%s\\mt6_probe_%02d%02d%02d.bin", g_dir, st.wHour, st.wMinute, st.wSecond);
    g_recf = fopen(p, "wb"); if (!g_recf) { G->notify("MTVI", L("Ghi dữ liệu", "Recorder"), L("Không tạo được file", "Cannot create the file")); return; }
    g_narr = -1; g_rec_t0 = now_ms(); g_rec_last = 0; g_rec = 1; mlog("recorder: %s", p);
}
static void rec_stop(void) { if (g_recf) fclose(g_recf); g_recf = NULL; g_rec = 0; mlog("recorder: stopped"); }
static void rec_sample(u64 t, const float *pos, float speed) {
    u64 veh = G->current_vehicle ? G->current_vehicle() : 0;
    if (!ptr_ok(veh) || !g_recf) return;
    static u8 vb[0x4000]; memset(vb, 0, sizeof vb);
    for (u32 o = 0; o < sizeof vb; o += 0x100) rd_ok(veh + o, vb + o, 0x100);
    if (g_narr < 0) { // find arrays of pointers (wheels are usually one)
        g_narr = 0;
        for (u32 o = 0; o < 0x3000 && g_narr < 6; o += 8) {
            u64 p = *(u64*)(vb + o); if (!ptr_ok(p) || p == veh) continue;
            u64 q[12]; if (!rd_ok(p, q, sizeof q)) continue;
            int n = 0; while (n < 12 && ptr_ok(q[n]) && q[n] != p) n++;
            if (n >= 4 && n <= 10) { g_arr[g_narr].off = o; g_arr[g_narr].n = n; g_narr++; mlog("recorder: pointer array at veh+0x%x, %d items", o, n); }
        }
    }
    Input in = *(Input*)&g_in;
    struct { char magic[4]; u32 ver; u64 t; float pos[3], speed, steer, thr, brk, rpm; i32 gear; u64 veh, gb; u32 narr; } h =
        {{'M','T','6','S'}, 2, t - g_rec_t0, {pos[0], pos[1], pos[2]}, speed, in.steer, g_drv_rt, in.brake, g_show_rpm, g_show_gear, veh, g_player, (u32)g_narr};
    fwrite(&h, sizeof h, 1, g_recf);
    fwrite(vb, sizeof vb, 1, g_recf);
    u8 gbb[0x100] = {0}; if (g_player) rd_ok(g_player, gbb, sizeof gbb); fwrite(gbb, sizeof gbb, 1, g_recf);
    { // v2: drivetrain context (stack copy) + each wheel object of the player's car
        static u8 snap[0x800]; u64 wl[10]; int nw;
        AcquireSRWLockShared(&g_dtlock); memcpy(snap, g_dtsnap, sizeof snap); nw = g_nwhl; memcpy(wl, g_whl, sizeof wl); ReleaseSRWLockShared(&g_dtlock);
        fwrite(snap, sizeof snap, 1, g_recf);
        u32 n32 = (u32)nw; fwrite(&n32, 4, 1, g_recf);
        static u8 wb[0x1400];
        for (int i = 0; i < nw; i++) { memset(wb, 0, sizeof wb); if (ptr_ok(wl[i])) for (u32 o = 0; o < sizeof wb; o += 0x100) rd_ok(wl[i] + o, wb + o, 0x100); fwrite(&wl[i], 8, 1, g_recf); fwrite(wb, sizeof wb, 1, g_recf); }
    }
    for (int a = 0; a < g_narr; a++) {
        u64 p = *(u64*)(vb + g_arr[a].off); u64 q[10] = {0}; rd_ok(p, q, 8 * g_arr[a].n);
        u32 hdr[2] = {g_arr[a].off, (u32)g_arr[a].n}; fwrite(hdr, sizeof hdr, 1, g_recf);
        for (int i = 0; i < g_arr[a].n; i++) {
            static u8 eb[0x400]; memset(eb, 0, sizeof eb);
            if (ptr_ok(q[i])) for (u32 o = 0; o < sizeof eb; o += 0x100) rd_ok(q[i] + o, eb + o, 0x100);
            fwrite(&q[i], 8, 1, g_recf); fwrite(eb, sizeof eb, 1, g_recf);
        }
    }
}

// ---------------- menu ----------------
static const char *MODE_VI[3] = {"GAME", "TỰ ĐỘNG", "SỐ SÀN"}, *MODE_EN[3] = {"GAME", "AUTO", "MANUAL"};
#define MODE_NAME (C.lang ? MODE_EN : MODE_VI)
#define TGL(field) static void t_##field(bool v, uintptr_t u) { (void)u; C.field = v; cfg_save(); }
#define SLD(field) static void s_##field(float v, uintptr_t u) { (void)u; C.field = v; cfg_save(); }
#define SLDI(field) static void s_##field(float v, uintptr_t u) { (void)u; C.field = (int)(v + 0.5f); cfg_save(); }
TGL(enabled) TGL(overrev_block) TGL(use_clutch_pedal) TGL(clutch_smooth) TGL(wheel_pad) TGL(inv_throttle) TGL(inv_brake)
TGL(inv_clutch) TGL(ffb) TGL(hud) TGL(probe) TGL(log) TGL(auto_src) TGL(inv_steer) TGL(hud_wheel)
SLD(steer_adz) SLD(pedal_adz) SLDI(wheel_range) SLDI(soft_lock) SLD(ffb_gain) SLD(sat) SLD(damp_max) SLD(damp_min) SLD(damp_speed) SLD(detail) SLD(collision) SLDI(detail_lim) SLDI(adf) SLD(slip_opt) SLD(resp_curve) SLD(post_min) SLD(post_ratio) SLD(sat_gamma) SLD(steer_keep) SLD(park_load) SLD(ffb_abs) SLD(ffb_mech) SLD(calm) SLD(heft)
static void a_siren_off(uintptr_t u) { (void)u; g_siren_req = 1; }
static void a_loadfind(uintptr_t u) { (void)u; if (g_lr_on) { G->notify("MTVI", L("Đang ghi rồi", "Already recording"), ""); return; } g_lr_drive = 0; g_lr_t = 0; g_lr_hand = 0; g_lr_on = 1; ini_wi("loadfind", 1); CreateThread(NULL, 0, lr_writer, NULL, 0, NULL); G->notify("MTVI", L("Bắt đầu ghi dò tải bánh", "Wheel load recording started"), L("Lái 3 phút theo hướng dẫn", "Drive 3 minutes as told")); }
static void a_wizard(uintptr_t u) { (void)u; if (!g_ndev) { G->notify("MTVI", L("Không thấy vô lăng", "No wheel found"), ""); return; } wz_start(); }
static void a_wizard_stop(uintptr_t u) { (void)u; g_wz = WZ_OFF; g_wz_only = 0; }
static void a_cal(uintptr_t step) { if (!g_ndev) return; wz_start_only((int)step); }
TGL(wheel_mark) TGL(wheel_degs) TGL(hud_ped) TGL(hud_ind)
SLD(wheel_size) SLD(ped_x) SLD(ped_y) SLD(ped_size) SLD(ind_x) SLD(ind_y)
// new HUD fields placed where 0.9.32 drew those things (old wheel: centre at wheel_x+120 px / wheel_y+25 px, R 58;
// pedals at +270 px / -20 px; indicators at mode -300 px / +40 px), wheel now 64 px and the pedals a bit smaller
static void hud_new_fields(void) {
    float ox = C.wheel_x, oy = C.wheel_y;
    C.wheel_size = 64; C.wheel_mark = 1; C.wheel_degs = 1;
    C.wheel_x = ox + (120.0f - 32.0f) / 1920.0f; C.wheel_y = oy + (25.0f - 32.0f) / 1080.0f;
    C.hud_ped = 1; C.ped_x = C.wheel_x + 84.0f / 1920.0f; C.ped_y = C.wheel_y; C.ped_size = 70;
    C.hud_ind = 1; C.ind_x = C.mode_x - 300.0f / 1920.0f; C.ind_y = C.mode_y + 40.0f / 1080.0f; }
static void a_hud_reset(uintptr_t u) { (void)u;
    C.gear_x = C0.gear_x; C.gear_y = C0.gear_y; C.mode_x = C0.mode_x; C.mode_y = C0.mode_y; C.spd_x = C0.spd_x; C.spd_y = C0.spd_y;
    C.rpm_x = C0.rpm_x; C.rpm_y = C0.rpm_y; C.rpm_w = C0.rpm_w; C.rpm_h = C0.rpm_h; C.wheel_x = C0.wheel_x; C.wheel_y = C0.wheel_y;
    hud_new_fields(); cfg_save(); G->notify("MTVI", "HUD", L("Đã đặt lại vị trí", "Layout reset")); }
TGL(auto_rec) TGL(ffb_invert) TGL(auto_lookback) TGL(rev_ikt) TGL(direct_steer)
TGL(stall_on) TGL(soft_clip) TGL(abs_on) TGL(tcs_on) TGL(lc_on) TGL(cc_on) TGL(sl_on) TGL(up_cut) TGL(dn_blip) TGL(hshifter)
SLD(abs_slip) SLD(tcs_min) SLD(tcs_max) SLD(lc_rpm) SLD(lc_slip_min) SLD(lc_slip_max) SLD(cc_acc) SLD(sl_speed) SLD(comp_max) SLD(steer_boost)
TGL(ffb_model) TGL(v3_scrub) TGL(v3_rack) TGL(cabin_wheel)
SLD(kerb_feel) SLD(surf_feel) SLD(wet_feel)
static void t_chan_on(bool v, uintptr_t u) { (void)u; g_chan_on = v; ini_wi("veh_chan", v); }
static void t_chan_steer(bool v, uintptr_t u) { (void)u; g_chan_steer_on = v; ini_wi("chan_steer", v); }
static void s_ind_tp(float v, uintptr_t u) { (void)u; g_ind_ms[0] = (int)v; ini_wi("ind_tap_tp", (int)v); }
static void s_ind_fp(float v, uintptr_t u) { (void)u; g_ind_ms[1] = (int)v; ini_wi("ind_tap_fp", (int)v); }
static void t_dpad_look(bool v, uintptr_t u) { (void)u; g_dpad_look = v; ini_wi("dpad_look", v); }
static void t_ped_adz(bool v, uintptr_t u) { (void)u; g_ped_adz_on = v; ini_wi("chan_pedal_adz", v); }
static void t_chan_ped(bool v, uintptr_t u) { (void)u; g_chan_ped = v; ini_wi("chan_pedals", v); }
static void t_nopad(bool v, uintptr_t u) { (void)u; g_nopad = v; ini_wi("no_vpad", v); }
static void t_no_assist(bool v, uintptr_t u) { (void)u; g_no_assist = v; ini_wi("no_game_assist", v); }
static void t_steer_write(bool v, uintptr_t u) { (void)u; g_steer_write = v; ini_wi("steer_write", v); }
SLD(v3_sat) SLD(v3_latacc) SLD(v3_maxnm) SLD(v3_us_end) SLD(v3_us_min) SLD(v3_susp) SLD(v3_nl_low) SLD(v3_nl_mid)
SLD(v3_scrub_k) SLD(v3_scrub_brk) SLD(v3_scrub_relax) SLD(v3_scrub_zero) SLD(v3_rack_nm) SLD(v3_rack_full) SLD(v3_visc_k) SLD(v3_visc_max) SLD(v3_loose_sat) SLD(v3_loose_us_end) SLD(v3_surface)
static void a_rec(uintptr_t u) { (void)u; if (g_rec) rec_stop(); else rec_start(); }
SLDI(mode) SLD(up_lo) SLD(up_hi) SLD(dn_lo) SLD(dn_hi) SLDI(shift_delay_ms) SLD(clutch_point) SLD(steer_gain) SLD(steer_dead)
SLDI(ax_steer) SLDI(ax_throttle) SLDI(ax_brake) SLDI(ax_clutch) SLDI(xinput_slot) SLD(ffb_spring) SLD(ffb_damper) SLD(overrev)
static void t_lang(bool v, uintptr_t u) { (void)u; C.lang = v; cfg_save();
    G->notify("MTVI", v ? "Language: English" : "Ngôn ngữ: Tiếng Việt", v ? "Plugins > Reload Plugins to apply" : "Vào Plugins > Reload Plugins để áp dụng"); }
static void a_bind2(uintptr_t v) { g_capture_cls = (int)(v / 16); g_capture = (int)(v % 16); g_capture_until = now_ms() + 8000;
    static const char *how_vi[3] = {"Bấm phím trong 5 giây...", "Bấm nút trên vô lăng trong 5 giây...", "Bấm nút trên tay cầm trong 5 giây..."};
    static const char *how_en[3] = {"Press a key within 5 s...", "Press a wheel button within 5 s...", "Press a controller button within 5 s..."};
    G->notify("MTVI", BIND_KEYS[v % 16], C.lang ? how_en[v / 16] : how_vi[v / 16]); }
static void a_clear2(uintptr_t v) { C.bind[v / 16][v % 16].type = 0; C.bind[v / 16][v % 16].code = 0; cfg_save(); G->notify("MTVI", BIND_KEYS[v % 16], L("Đã xoá", "Cleared")); }
TGL(hud_gear) TGL(hud_mode) TGL(hud_rpm) TGL(src_notify)
SLDI(hud_speed) SLD(gear_x) SLD(gear_y) SLD(mode_x) SLD(mode_y) SLD(spd_x) SLD(spd_y) SLD(rpm_x) SLD(rpm_y) SLD(rpm_w) SLD(rpm_h) SLD(rpm_red) SLD(wheel_x) SLD(wheel_y)

static void add_bind_items(u32 menu, int cls) {
    for (int a = 0; a < B_COUNT; a++) {
        char lab[96], b[64]; (void)b;
        snprintf(lab, sizeof lab, "%s %s", L("Gán:", "Assign:"), BIND_KEYS[a]);
        char *ls = _strdup(lab);
        G->add_action(menu, ls, L("Chọn rồi bấm nút/phím trong 5 giây", "Select, then press within 5 s"), a_bind2, (uintptr_t)(cls * 16 + a));
    }
    for (int a = 0; a < B_COUNT; a++) {
        char lab[96]; snprintf(lab, sizeof lab, "%s %s", L("Xoá:", "Clear:"), BIND_KEYS[a]);
        G->add_action(menu, _strdup(lab), "", a_clear2, (uintptr_t)(cls * 16 + a));
    }
}

static void a_bindga(uintptr_t a) { g_capture_cls = CL_GAME; g_capture = (int)a; g_capture_until = now_ms() + 8000; }
static void a_clearga(uintptr_t a) { C.gbind[a] = 0; cfg_save(); G->notify("MTVI", C.lang ? GA_EN[a] : GA_VI[a], L("Đã xoá", "Cleared")); }
static void build_menu(void) {
    // Layout follows ikt's Manual Transmission menu: settings / controls / HUD
    u32 m = G->register_submenu("MTVI", L("MTVI cho GTA VI - Manual-6 + MT của ikt", "MTVI for GTA VI - Manual-6 + ikt's MT"));
    bool v2 = G->api_version >= 2 && G->struct_size >= offsetof(MenyooPluginApi, register_child_submenu) + sizeof(void*);
    #define SUB(parent, vi, en, dvi, den) (v2 ? G->register_child_submenu(parent, L(vi, en), L(dvi, den)) : parent)
    G->add_toggle(m, L("Bật MTVI", "Enable MTVI"), L("Tắt = hộp số gốc của game", "Off = stock gearbox"), C.enabled, t_enabled, 0);
    G->add_slider(m, L("Chế độ số: 0 Game | 1 Tự động | 2 Số sàn", "Shift mode: 0 Game | 1 Automatic | 2 Sequential"), L("Như mục Shift mode trong MT", "Like MT's shift mode"), (float)C.mode, 0, 2, 1, s_mode, 0);
    G->add_toggle(m, L("Lùi xe kiểu ikt (chọn số R)", "ikt-style reverse (select R)"), L("Tắt: đạp phanh lúc dừng thì xe tự lùi như game gốc. Bật: như MT của ikt - phanh chỉ phanh; lẫy xuống 2 lần (1 > N > R) hoặc nút 'Số lùi R' để vào R, rồi đạp ga để lùi", "Off: hold the brake at a stop to reverse like the stock game. On: like ikt's MT - the brake only brakes; shift down twice (1 > N > R) or press the 'Reverse R' button, then the gas pedal reverses"), C.rev_ikt, t_rev_ikt, 0);

    G->add_action(m, L("Ghi dò tải từng bánh (3 phút lái)", "Record wheel loads (3 min of driving)"), L("Cho Claude tìm tải bánh thật", "For Claude to find the real wheel loads"), a_loadfind, 0);
    G->add_action(m, L("Gỡ còi cảnh sát khỏi xe đang ngồi", "Remove police siren from this car"), L("Bỏ còi hú đã gắn bằng Kerosene (Police Siren). Ngồi trong xe rồi chọn", "Takes off the siren added with Kerosene's Police Siren. Sit in the car first"), a_siren_off, 0);
    u32 ms = SUB(m, "Cài đặt Manual Transmission", "Manual Transmission settings", "Tính năng, sang số, tự động", "Features, shifting, automatic");
    u32 mfeat = SUB(ms, "Tính năng", "Features", "Côn, chặn quá tua", "Clutch, over-rev protection");
    u32 mshift = SUB(ms, "Tuỳ chọn sang số", "Shifting options", "Bảo vệ xuống số", "Downshift protection");
    u32 mauto = SUB(ms, "Tinh chỉnh tự động", "Automatic finetuning", "Điểm lên/xuống số", "Shift points");

    u32 mc = SUB(m, "Điều khiển", "Controls", "Bàn phím, tay cầm, vô lăng", "Keyboard, controller, wheel");
    u32 mda = SUB(m, "Hỗ trợ lái", "Driving assists", "ABS, TCS, launch control, cruise control", "ABS, TCS, launch control, cruise control");
    u32 mkb = SUB(mc, "Bàn phím", "Keyboard", "Gán phím", "Key bindings");
    u32 mpd = SUB(mc, "Tay cầm", "Controller", "Gán nút tay cầm", "Controller bindings");
    u32 mw = SUB(mc, "Vô lăng & pedal", "Wheel & pedals", "R3 / vô lăng DirectInput", "DirectInput wheel");
    u32 max_ = SUB(mw, "Thiết lập trục (analog)", "Analog input setup", "Lái, ga, phanh, côn", "Steering, throttle, brake, clutch");
    u32 mffb = SUB(mw, "Lực phản hồi (FFB)", "Force feedback options", "SAT, damper, rung đường, va chạm", "SAT, damper, detail, collision");
    u32 mlock = SUB(mw, "Soft lock", "Soft lock options", "Góc quay, góc lái", "Rotation, steering lock");
    u32 mbtn = SUB(mw, "Nút vô lăng", "Button input setup", "Lẫy và nút trên vô lăng", "Paddles and wheel buttons");

    u32 mh = SUB(m, "HUD", "HUD options", "Số, vòng tua, tốc độ, vô lăng", "Gear, RPM, speed, wheel");
    u32 mhg = SUB(mh, "Số & chế độ", "Gear and shift mode", "Vị trí", "Position");
    u32 mhs = SUB(mh, "Đồng hồ tốc độ", "Speedometer", "", "");
    u32 mhr = SUB(mh, "Vòng tua (RPM)", "RPM gauge", "", "");
    u32 mhw = SUB(mh, "Vô lăng & pedal", "Wheel & pedal info", "", "");
    u32 mdev = SUB(m, "Khác", "Misc / developer", "Log, ghi dữ liệu xe, ngôn ngữ", "Log, recorder, language");

    // settings
    { u32 mfov = SUB(mfeat, "Góc nhìn (FOV)", "Field of view (FOV)", "Như LarpCity: độ ngang ở 16:9, 0 = của game", "Like LarpCity: horizontal degrees at 16:9, 0 = the game's");
      static const char *VI[4] = {"FOV ngôi 3, đi bộ", "FOV ngôi 3, trong xe", "FOV ngôi 1, đi bộ", "FOV ngôi 1, trong xe"};
      static const char *EN[4] = {"FOV third person, on foot", "FOV third person, vehicle", "FOV first person, on foot", "FOV first person, vehicle"};
      static const int ORD[4] = {3, 1, 0, 2};
      for (int k = 0; k < 4; k++) { int i = ORD[k]; G->add_slider(mfov, L(VI[i], EN[i]), L("0 = của game. Chỉ nới rộng, không thu hẹp", "0 = the game's. Only ever widens"), g_fov[i], 0.0f, 130.0f, 1.0f, s_fov, (uintptr_t)i); } }
    G->add_toggle(mfeat, L("D-pad vô lăng xoay camera", "Wheel D-pad turns the camera"), L("Như bản Larp: D-pad trên vô lăng xoay góc nhìn như cần phải tay cầm (thêm, MT của ikt không có)", "Like the Larp build: the wheel's D-pad turns the camera like a pad's right stick (extra, not in ikt's MT)"), g_dpad_look, t_dpad_look, 0);
    G->add_toggle(mfeat, L("Tự nhìn ra sau khi lùi xe", "Look back automatically when reversing"), L("Vào số lùi và xe chạy lùi thì camera tự nhìn ra sau", "Camera looks back while the car reverses"), C.auto_lookback, t_auto_lookback, 0);
    G->add_toggle(mfeat, L("Dùng côn (pedal / nút)", "Clutch (pedal / button)"), L("Đạp côn = máy rú tự do", "Clutch in = engine revs free"), C.use_clutch_pedal, t_use_clutch_pedal, 0);
    G->add_slider(mfeat, L("Điểm ngắt côn", "Clutch bite threshold"), "", C.clutch_point, 0.1f, 0.95f, 0.05f, s_clutch_point, 0);
    G->add_toggle(mfeat, L("Côn mượt (thử nghiệm)", "Progressive clutch (experimental)"), "", C.clutch_smooth, t_clutch_smooth, 0);
    G->add_toggle(mshift, L("Bảo vệ xuống số", "Downshift protection"), L("Chặn xuống số làm máy quá tua", "Refuses over-revving downshifts"), C.overrev_block, t_overrev_block, 0);
    G->add_slider(mshift, L("Ngưỡng quá tua (x redline)", "Over-rev limit (x redline)"), "", C.overrev, 1.0f, 1.5f, 0.05f, s_overrev, 0);
    G->add_toggle(mshift, L("Ngắt ga khi lên số", "Cut throttle on upshift"), L("Như MT, chỉ ở chế độ số sàn", "Like MT, sequential mode"), C.up_cut, t_up_cut, 0);
    G->add_toggle(mshift, L("Nhồi ga khi xuống số", "Blip throttle on downshift"), L("Như MT, chỉ ở chế độ số sàn", "Like MT, sequential mode"), C.dn_blip, t_dn_blip, 0);
    G->add_toggle(mshift, L("Cần số H (số sàn)", "H-pattern shifter (sequential mode)"), L("Gán nút cần số ở Điều khiển > Vô lăng > Nút vô lăng. Không vào cấp nào = số N. R: đạp ga để lùi", "Assign the gates in Controls > Wheel > Buttons. No gate = neutral. R: gas drives backwards"), C.hshifter, t_hshifter, 0);
    // driving assists (MT DriveAssists)
    G->add_toggle(mda, L("Chết máy (như MT của ikt)", "Engine stalling (ikt MT)"), L("Nhả côn khi xe quá chậm so với số đang vào thì chết máy. Nổ lại: đạp côn (hoặc về N) + đạp ga. Cần pedal côn", "Let the clutch out too slow for the gear and the engine dies. Restart: clutch in (or N) + throttle. Needs a clutch"), C.stall_on, t_stall_on, 0);
    G->add_toggle(mda, L("Chống bó phanh (ABS)", "Anti-lock Braking"), L("Bánh bị bó khi phanh thì nhả bớt phanh", "Eases the brake when a wheel locks"), C.abs_on, t_abs_on, 0);
    G->add_slider(mda, L("ABS: ngưỡng bó bánh", "ABS: lock-up slip"), L("Tốc độ lốp / tốc độ xe dưới mức này = bó", "Tyre speed / car speed below this = locked"), C.abs_slip, 0.3f, 0.99f, 0.01f, s_abs_slip, 0);
    G->add_toggle(mda, L("Chống trượt bánh (TCS)", "Traction Control"), L("Bánh dẫn động quay trượt thì giảm ga", "Cuts throttle when a driven wheel spins"), C.tcs_on, t_tcs_on, 0);
    G->add_slider(mda, L("TCS: bắt đầu giảm ga", "TCS: slip min"), "", C.tcs_min, 1.0f, 2.0f, 0.01f, s_tcs_min, 0);
    G->add_slider(mda, L("TCS: cắt hết ga", "TCS: slip max"), "", C.tcs_max, 1.0f, 3.0f, 0.01f, s_tcs_max, 0);
    G->add_toggle(mda, L("Launch control", "Launch Control"), L("Số 1, đứng yên: giữ phanh + đạp ga, nhả phanh để xuất phát", "1st gear, standing: hold brake + gas, release the brake to launch"), C.lc_on, t_lc_on, 0);
    G->add_slider(mda, L("Launch: vòng tua giữ (x redline)", "Launch: RPM (x redline)"), "", C.lc_rpm, 0.3f, 1.0f, 0.025f, s_lc_rpm, 0);
    G->add_slider(mda, L("Launch: trượt tối thiểu (m/s)", "Launch: slip min (m/s)"), "", C.lc_slip_min, 0, 5, 0.1f, s_lc_slip_min, 0);
    G->add_slider(mda, L("Launch: trượt tối đa (m/s)", "Launch: slip max (m/s)"), "", C.lc_slip_max, 0.5f, 10, 0.1f, s_lc_slip_max, 0);
    G->add_toggle(mda, L("Cruise control", "Cruise Control"), L("Gán nút Bật/tắt Cruise Control trong Điều khiển. Phanh/côn là tắt", "Assign the Toggle Cruise Control button in Controls. Brake/clutch cancels"), C.cc_on, t_cc_on, 0);
    G->add_slider(mda, L("Cruise: gia tốc tối đa (m/s²)", "Cruise: max acceleration (m/s²)"), "", C.cc_acc, 0.5f, 10, 0.5f, s_cc_acc, 0);
    G->add_toggle(mda, L("Giới hạn tốc độ", "Speed limiter"), "", C.sl_on, t_sl_on, 0);
    G->add_slider(mda, L("Tốc độ giới hạn (km/h)", "Speed limit (km/h)"), "", C.sl_speed, 20, 400, 5, s_sl_speed, 0);
    G->add_slider(mauto, L("Lên số khi ga nhẹ", "Upshift point, light throttle"), L("Tỉ lệ vòng tua", "RPM share"), C.up_lo, 0.3f, 1.0f, 0.01f, s_up_lo, 0);
    G->add_slider(mauto, L("Lên số khi hết ga", "Upshift point, full throttle"), "", C.up_hi, 0.5f, 1.0f, 0.01f, s_up_hi, 0);
    G->add_slider(mauto, L("Xuống số khi ga nhẹ", "Downshift point, light throttle"), "", C.dn_lo, 0.1f, 0.8f, 0.01f, s_dn_lo, 0);
    G->add_slider(mauto, L("Xuống số khi hết ga (kickdown)", "Downshift point, full throttle"), "", C.dn_hi, 0.1f, 0.9f, 0.01f, s_dn_hi, 0);
    G->add_slider(mauto, L("Thời gian giữa 2 lần sang số (ms)", "Min time between shifts (ms)"), "", (float)C.shift_delay_ms, 200, 2000, 50, s_shift_delay_ms, 0);

    // controls
    G->add_toggle(mc, L("Tự chuyển vô lăng / bàn phím / tay cầm", "Auto switch wheel / keyboard / controller"), L("Đụng thiết bị nào thì dùng thiết bị đó", "Last device touched takes over"), C.auto_src, t_auto_src, 0);
    G->add_toggle(mc, L("Thông báo khi đổi thiết bị", "Notify on device switch"), L("Hiện ô 'Đang dùng ...' bên trái mỗi lần đổi", "Shows the 'Now using ...' popup on each switch"), C.src_notify, t_src_notify, 0);
    add_bind_items(mkb, CL_KEY);
    add_bind_items(mpd, CL_PAD);
    G->add_action(mw, L("Thiết lập vô lăng (từng bước)", "Wheel setup wizard"), L("Nhận diện vô lăng, pedal, lẫy", "Detects wheel, pedals, paddles"), a_wizard, 0);
    G->add_action(mw, L("Huỷ thiết lập đang chạy", "Cancel running setup"), "", a_wizard_stop, 0);
    G->add_toggle(mw, L("Lái bằng vô lăng", "Use the wheel"), L("Vô lăng + pedal thành tay cầm ảo cho game", "Wheel + pedals become a virtual pad"), C.wheel_pad, t_wheel_pad, 0);
    G->add_toggle(mw, L("Dò trục / nút (trên màn hình)", "Show input probe on screen"), "", C.probe, t_probe, 0);
    G->add_action(max_, L("Thiết lập LÁI (xoay hết trái, hết phải)", "Configure steering"), L("Mở hộp thiết lập như MT", "Opens the setup box like MT"), a_cal, WZ_STEER);
    G->add_action(max_, L("Thiết lập GA (đạp hết rồi nhả)", "Configure throttle"), "", a_cal, WZ_THR);
    G->add_action(max_, L("Thiết lập PHANH (đạp hết rồi nhả)", "Configure brake"), "", a_cal, WZ_BRK);
    G->add_action(max_, L("Thiết lập CÔN (đạp hết rồi nhả)", "Configure clutch"), "", a_cal, WZ_CLU);
    G->add_slider(max_, L("Trục lái", "Steering axis"), L("Số trục: xem bằng Dò trục", "See axis numbers in the probe"), (float)C.ax_steer, 0, 31, 1, s_ax_steer, 0);
    G->add_toggle(max_, L("Đảo chiều lái", "Invert steering"), "", C.inv_steer, t_inv_steer, 0);
    G->add_slider(max_, L("Trục ga", "Throttle axis"), "", (float)C.ax_throttle, 0, 31, 1, s_ax_throttle, 0);
    G->add_toggle(max_, L("Đảo ga", "Invert throttle"), "", C.inv_throttle, t_inv_throttle, 0);
    G->add_slider(max_, L("Trục phanh", "Brake axis"), "", (float)C.ax_brake, 0, 31, 1, s_ax_brake, 0);
    G->add_toggle(max_, L("Đảo phanh", "Invert brake"), "", C.inv_brake, t_inv_brake, 0);
    G->add_slider(max_, L("Trục côn", "Clutch axis"), "", (float)C.ax_clutch, 0, 31, 1, s_ax_clutch, 0);
    G->add_toggle(max_, L("Đảo côn", "Invert clutch"), "", C.inv_clutch, t_inv_clutch, 0);
    G->add_slider(max_, L("Chống vùng chết lái (ADZ)", "Steering anti-deadzone"), L("Như MT: 0.25 = vượt vùng chết tay cầm của game, lái mượt hơn", "Like MT: 0.25 skips the game's stick deadzone"), C.steer_adz, 0, 0.5f, 0.01f, s_steer_adz, 0);
    G->add_slider(max_, L("Chống vùng chết ga/phanh", "Throttle/brake anti-deadzone"), "", C.pedal_adz, 0, 0.5f, 0.01f, s_pedal_adz, 0);
    G->add_slider(max_, L("Vùng chết lái", "Steering deadzone"), "", C.steer_dead, 0, 0.2f, 0.01f, s_steer_dead, 0);
    G->add_slider(max_, L("Khe tay cầm ảo (0-3)", "Virtual pad slot (0-3)"), "", (float)C.xinput_slot, 0, 3, 1, s_xinput_slot, 0);
    G->add_toggle(mffb, L("Bật FFB", "Enable FFB"), "", C.ffb, t_ffb, 0);
    G->add_toggle(mffb, L("Đảo chiều lực", "Invert force direction"), L("Bật nếu vô lăng bị kéo ra xa thay vì về giữa", "Turn on if the wheel pulls away from centre"), C.ffb_invert, t_ffb_invert, 0);
    G->add_slider(mffb, L("Tổng lực (%)", "Global gain (%)"), "", C.ffb_gain, 0, 200, 5, s_ffb_gain, 0);
    G->add_slider(mffb, L("Lực hồi lái (SAT)", "SAT amplitude"), L("Như MT: lực kéo về giữa theo góc trượt lốp trước", "Like MT: self-aligning force from front tyre slip"), C.sat, 0, 3, 0.05f, s_sat, 0);
    G->add_slider(mffb, L("Góc trượt tối ưu (độ)", "Optimum slip angle (deg)"), L("Nhỏ = lực lên nhanh, xe mất bám là nhẹ vô lăng", "Small = force builds fast, goes light when grip is lost"), C.slip_opt, 1, 15, 0.5f, s_slip_opt, 0);
    G->add_slider(mffb, L("Đường cong lực", "Response curve"), L("Như MT ResponseCurve", "Like MT ResponseCurve"), C.resp_curve, 0.2f, 3, 0.1f, s_resp_curve, 0);
    G->add_slider(mffb, L("Lực còn lại khi quá giới hạn bám", "Post-optimum minimum (MT PostOptSlipMin)"), L("Như MT V2: 0.5. Quẹo hết cỡ vô lăng vẫn ghì, không trôi", "Like MT V2: 0.5. At full lock the rim keeps its weight"), C.post_min, 0, 1, 0.05f, s_post_min, 0);
    G->add_slider(mffb, L("Độ dài đoạn giảm lực sau giới hạn", "Post-optimum fade ratio (MT PostOptSlipRatio)"), L("Như MT V2: 1.5", "Like MT V2: 1.5"), C.post_ratio, 1.1f, 4, 0.1f, s_post_ratio, 0);
    G->add_slider(mlock, L("Giữ bớt góc lái khi chạy nhanh", "Keep some speed steering reduction"), L("0 = 1:1 hoàn toàn. 0.25 (mặc định): quẹo gắt lúc chạy nhanh bánh trước ít bị trượt hơn. Cao hơn = ăn lái hơn nhưng bớt thật", "0 = pure 1:1. 0.25 (default): quick turns at speed overload the front tyres less. Higher = more grip, less 1:1"), C.steer_keep, 0, 1, 0.05f, s_steer_keep, 0);
    G->add_slider(mffb, L("Gamma lực (lò xo quanh tâm)", "Force gamma (MT Gamma)"), L("1 = tắt (mặc định). Nhỏ hơn = quanh tâm cứng tay hơn nhưng dễ đảo khi chạy nhanh", "1 = off (default). Lower = firmer round the centre but can weave at speed"), C.sat_gamma, 0.4f, 1, 0.05f, s_sat_gamma, 0);
    {   // 0.9.78: road feel and cabin wheel, from Wheel Bridge
        u32 mr = SUB(mffb, "Mặt đường & vô lăng trong xe", "Road feel & cabin wheel", "Leo lề, mặt đường, mưa, vô lăng trong xe (từ Wheel Bridge)", "Kerbs, surfaces, rain, cabin wheel (from Wheel Bridge)");
        G->add_toggle(mr, L("Vô lăng trong xe quay 1:1", "Cabin wheel turns 1:1"), L("Vô lăng trong game quay đúng góc tay bạn. Mỗi xe mới: giữ thẳng 1 giây rồi đánh lái một vòng để MTVI học", "The in-game wheel follows your rim. New car: hold straight for a second, then turn once so MTVI learns it"), C.cabin_wheel, t_cabin_wheel, 0);
        G->add_slider(mr, L("Leo lề, xóc, tiếp đất", "Kerbs, bumps, landings"), L("Leo lề bên nào vô lăng giật bên đó. 0 = như bản 0.9.77", "The rim kicks toward the side that hits. 0 = as 0.9.77"), C.kerb_feel, 0, 2, 0.05f, s_kerb_feel, 0);
        G->add_slider(mr, L("Cảm giác từng loại mặt đường", "Surface feel"), L("Sỏi rào rạo, cỏ cát bồng bềnh, đường xấu rung. 0 = như bản 0.9.77", "Gravel crunches, grass wobbles, rough road chatters. 0 = as 0.9.77"), C.surf_feel, 0, 2, 0.05f, s_surf_feel, 0);
        G->add_slider(mr, L("Đường ướt", "Wet roads"), L("Mưa: lái nhẹ hơn, chạy nhanh thì đầu xe bồng bềnh. 0 = tắt", "Rain: lighter steering, the front floats at speed. 0 = off"), C.wet_feel, 0, 2, 0.05f, s_wet_feel, 0);
    }
    {   // MT 5.9 force feedback model (FFBv3)
        u32 m3 = SUB(mffb, "Mô hình FFB MT 5.9 (v3)", "MT 5.9 force feedback (v3)", "Như MT 5.9: lực từ lốp, tải đứng, ma sát lốp, cản thước lái", "Like MT 5.9: tyre forces, vertical load, tyre scrub, rack");
        G->add_toggle(m3, L("Dùng mô hình MT 5.9 (v3)", "Use MT 5.9 model (v3)"), L("Tắt = mô hình MT cũ (góc trượt + damper)", "Off = older MT model (slip angle + damper)"), C.ffb_model, t_ffb_model, 0);
        G->add_slider(m3, L("Lực chính (SATAmpMult)", "SAT amplitude"), L("Bên MT của bạn: 1.7", "Your MT: 1.7"), C.v3_sat, 0.1f, 5, 0.05f, s_v3_sat, 0);
        G->add_slider(m3, L("Gia tốc ngang = lực tối đa (m/s²)", "Lateral accel at full FFB (m/s²)"), L("Nhỏ = nặng nhanh hơn khi vào cua", "Lower = heavier sooner in corners"), C.v3_latacc, 3, 30, 0.5f, s_v3_latacc, 0);
        G->add_slider(m3, L("Lực tối đa của đế vô lăng (Nm)", "Wheelbase max torque (Nm)"), L("MOZA R3 = 3.9. Đặt đúng để các lực Nm ra đúng", "MOZA R3 = 3.9. Set it so Nm forces scale right"), C.v3_maxnm, 1, 30, 0.1f, s_v3_maxnm, 0);
        G->add_slider(m3, L("Thiếu lái: nhẹ hẳn ở (x góc tối ưu)", "Understeer fade end"), "", C.v3_us_end, 1.05f, 4, 0.05f, s_v3_us_end, 0);
        G->add_slider(m3, L("Thiếu lái: lực còn lại tối thiểu", "Understeer minimum strength"), "", C.v3_us_min, 0, 1, 0.05f, s_v3_us_min, 0);
        G->add_slider(m3, L("Tải đứng: dồn trọng lượng (<1 Hz)", "Normal load lower strength"), L("Phanh dồn đầu = vô lăng nặng hơn", "Braking loads the front = heavier"), C.v3_nl_low, 0, 2, 0.05f, s_v3_nl_low, 0);
        G->add_toggle(m3, L("Nén lực mềm khi gần tối đa", "Soft clip near max force"), L("Trên 80% lực bị uốn cong thay vì cụt - R3 yếu vẫn cảm nhận chi tiết", "Above 80% the force bends instead of clipping"), C.soft_clip, t_soft_clip, 0);
        G->add_slider(m3, L("Rung vô lăng khi ABS / bó bánh", "ABS / lock-up judder"), L("0 = tắt", "0 = off"), C.ffb_abs, 0, 1.5f, 0.05f, s_ffb_abs, 0);
        G->add_slider(m3, L("Độ đầm vô lăng khi chạy", "Planted feel while driving"), L("Nặng và chắc tay hơn khi xe lăn bánh. 0 = như bản cũ, 1 = mặc định, 2 = rất đầm", "Heavier, firmer rim while rolling. 0 = as before, 1 = default"), C.heft, 0, 2, 0.05f, s_heft, 0);
        G->add_slider(m3, L("Giữ vô lăng êm khi chạy thẳng", "Straight-line calm"), L("Bớt lắc quanh giữa khi chạy thẳng. 0 = tắt (như bản cũ), 1 = mặc định", "Less rocking around the centre on a straight. 0 = off (as before), 1 = default"), C.calm, 0, 1.5f, 0.05f, s_calm, 0);
        G->add_slider(m3, L("Rung khi máy ì / chết máy / đề máy", "Engine lug / stall / crank shudder"), L("0 = tắt", "0 = off"), C.ffb_mech, 0, 1.5f, 0.05f, s_ffb_mech, 0);
        G->add_slider(m3, L("Xe nặng đầu = đứng yên lái nặng hơn", "Heavy front axle = heavier when parked"), L("Theo tải bánh trước thật (0 = tắt)", "From the real front-axle load (0 = off)"), C.park_load, 0, 1, 0.05f, s_park_load, 0);
        G->add_slider(m3, L("Tải đứng: mặt đường (1-10 Hz)", "Normal load mid strength"), L("Cảm giác mặt đường, ổ gà, lề", "Road surface, bumps, kerbs"), C.v3_nl_mid, 0, 4, 0.05f, s_v3_nl_mid, 0);
        G->add_slider(m3, L("Rung giảm xóc kiểu cũ", "Suspension strength (old)"), L("MT 5.9 để 0", "MT 5.9: 0"), C.v3_susp, 0, 2, 0.05f, s_v3_susp, 0);
        G->add_slider(m3, L("Đường đất/cỏ: lực chính", "Loose surface SAT strength"), L("Lốp trên đất, cỏ, sỏi", "Tyres on dirt, grass, gravel"), C.v3_loose_sat, 0, 2, 0.05f, s_v3_loose_sat, 0);
        G->add_slider(m3, L("Đường đất/cỏ: thiếu lái nhẹ hẳn ở", "Loose surface understeer fade end"), "", C.v3_loose_us_end, 1.05f, 5, 0.05f, s_v3_loose_us_end, 0);
        G->add_slider(m3, L("Rung theo mặt đường (SurfaceMult)", "Surface effect (SurfaceMult)"), L("Rung khi chạy trên đất, cỏ, sỏi; tích nhẹ khi cán vạch sơn", "Shakes on dirt, grass, gravel; a tick over road paint"), C.v3_surface, 0, 3, 0.05f, s_v3_surface, 0);
        G->add_toggle(m3, L("Ma sát lốp khi đứng yên (tyre scrub)", "Tyre scrub"), L("Đứng yên đánh lái nặng như xe thật", "Parked steering is heavy like a real car"), C.v3_scrub, t_v3_scrub, 0);
        G->add_slider(m3, L("Tyre scrub: độ cứng (Nm/độ)", "Tyre scrub stiffness (Nm/deg)"), "", C.v3_scrub_k, 0, 3, 0.05f, s_v3_scrub_k, 0);
        G->add_slider(m3, L("Tyre scrub: lực trượt (Nm)", "Tyre scrub breakaway (Nm)"), "", C.v3_scrub_brk, 0, 5, 0.05f, s_v3_scrub_brk, 0);
        G->add_slider(m3, L("Tyre scrub: chiều dài nhả (m)", "Tyre scrub relaxation length (m)"), "", C.v3_scrub_relax, 0.05f, 2, 0.05f, s_v3_scrub_relax, 0);
        G->add_slider(m3, L("Tyre scrub: hết ở tốc độ (m/s)", "Tyre scrub zero strength speed (m/s)"), "", C.v3_scrub_zero, 0.5f, 10, 0.1f, s_v3_scrub_zero, 0);
        G->add_toggle(m3, L("Cản thước lái (rack resistance)", "Rack resistance"), "", C.v3_rack, t_v3_rack, 0);
        G->add_slider(m3, L("Cản thước lái (Nm)", "Rack resistance torque (Nm)"), "", C.v3_rack_nm, 0, 2, 0.05f, s_v3_rack_nm, 0);
        G->add_slider(m3, L("Cản đủ ở tốc độ xoay (độ/s)", "Full resistance speed (deg/s)"), "", C.v3_rack_full, 10, 300, 5, s_v3_rack_full, 0);
        G->add_slider(m3, L("Giảm chấn nhớt (Nm per độ/s)", "Viscous damping (Nm per deg/s)"), "", C.v3_visc_k, 0, 0.05f, 0.001f, s_v3_visc_k, 0);
        G->add_slider(m3, L("Giảm chấn nhớt tối đa (Nm)", "Viscous damping max (Nm)"), "", C.v3_visc_max, 0, 2, 0.05f, s_v3_visc_max, 0);
    }
    G->add_slider(mffb, L("Damper khi đứng yên", "Damper max (low speed)"), "", C.damp_max, 0, 200, 1, s_damp_max, 0);
    G->add_slider(mffb, L("Damper khi chạy nhanh", "Damper min (high speed)"), "", C.damp_min, 0, 200, 1, s_damp_min, 0);
    G->add_slider(mffb, L("Tốc độ hết damper (m/s)", "Damper min speed (m/s)"), "", C.damp_speed, 0, 40, 0.5f, s_damp_speed, 0);
    G->add_slider(mffb, L("Rung mặt đường", "Detail effect multiplier"), "", C.detail, 0, 10, 0.1f, s_detail, 0);
    G->add_slider(mffb, L("Giới hạn rung", "Detail effect limit"), "", (float)C.detail_lim, 0, 10000, 250, s_detail_lim, 0);
    G->add_slider(mffb, L("Lực va chạm", "Collision effect multiplier"), "", C.collision, 0, 5, 0.1f, s_collision, 0);
    G->add_slider(mffb, L("Lực chống vùng chết", "Anti-deadzone force"), "", (float)C.adf, 0, 3000, 100, s_adf, 0);
    G->add_toggle(mlock, L("Kênh điều khiển xe của game (mới nhất)", "Game's vehicle control channels (newest)"), L("Đưa vô lăng và pedal thẳng vào kênh STEERING/THROTTLE/BRAKE của xe như MT", "Feeds the wheel and pedals straight into the car's STEERING/THROTTLE/BRAKE channels, like MT"), g_chan_on, t_chan_on, 0);
    G->add_toggle(mlock, L("Bỏ phần game tự bẻ lái (như MT của ikt)", "Remove the game's own counter-steer (like ikt's MT)"), L("Game tự cộng một chút đánh lái chống trượt, làm xe lạng qua lại khi chạy nhanh. Bật = bánh xe chỉ theo vô lăng", "The game adds its own steering correction that made the car swing at speed. On = the wheels follow only your wheel"), g_no_assist, t_no_assist, 0);
    G->add_toggle(mlock, L("Ga/phanh thẳng vào xe (không qua tay cầm ảo)", "Gas/brake straight into the car (no virtual pad)"), L("Như SetControlNormal của ikt. Lùi xe vẫn như game gốc: dừng hẳn, giữ phanh thì lùi", "Like ikt's SetControlNormal. Reverse stays stock: stop, hold the brake to reverse"), g_chan_ped, t_chan_ped, 0);
    G->add_toggle(mlock, L("Bù vùng chết bàn đạp (cảm giác như MT bên GTA 5)", "Pedal anti-deadzone (MT on GTA V feel)"), L("Bật: như MT bên GTA 5 và bản 0.9.31, nửa chân ga = 62%. Tắt: bàn đạp 1:1 như xe thật, nửa chân = 50%", "On: like MT on GTA V and 0.9.31, half pedal = 62%. Off: pedal 1:1 like a real car, half pedal = 50%"), g_ped_adz_on, t_ped_adz, 0);
    G->add_toggle(mlock, L("Lái thẳng vào xe 1:1 (như ikt)", "Steer the car directly 1:1 (like ikt)"), L("Bật: bánh trước theo vô lăng ngay, đúng góc 1:1, MTVI tự đo và chỉnh. Tắt: lái qua tay cầm ảo (game làm mượt, hơi trễ)", "On: the front wheels follow the rim at once, true 1:1 angle, measured and corrected by MTVI. Off: through the virtual pad (game smoothing, a little lag)"), g_chan_steer_on, t_chan_steer, 0);
    u32 mold = SUB(mlock, "Cách lái cũ (chỉ tác dụng khi tắt Kênh điều khiển)", "Old steering methods (only when the control channels are off)", "Các cách lái thử trước khi có Kênh điều khiển xe. Đang bật Kênh điều khiển thì bật/tắt ở đây không đổi gì", "Tried before the control channels; no effect while those are on");
    G->add_toggle(mold, L("Vô lăng riêng, không qua tay cầm ảo (mới)", "Wheel on its own, no virtual pad (new)"), L("Lái, ga, phanh ghi thẳng vào xe như MT trên GTA 5", "Steering and pedals written straight into the car like MT on V"), g_nopad, t_nopad, 0);
    G->add_toggle(mold, L("Lái trực tiếp như MT trên GTA 5 (mới)", "Direct steering like MT on V (new)"), L("Ghi thẳng góc lái vào xe, bỏ qua bước làm mượt của game", "Writes the steering straight into the car, bypassing the game's smoothing"), g_steer_write, t_steer_write, 0);
    G->add_toggle(mold, L("Lái 1:1 như MT", "1:1 steering like MT"), L("Bù phần game tự giảm góc lái khi chạy nhanh: bánh xe quay đúng theo vô lăng", "Makes up for the game's speed steering reduction: the wheels follow your wheel"), C.direct_steer, t_direct_steer, 0);
    G->add_slider(mold, L("1:1: bù tối đa (x)", "1:1: max compensation (x)"), L("Cao = bánh xe theo vô lăng sát hơn khi chạy nhanh nhưng dễ lắc. 1.5 là an toàn", "Higher = closer to 1:1 at speed but twitchier. 1.5 is safe"), C.comp_max, 1.0f, 5.0f, 0.1f, s_comp_max, 0);
    G->add_slider(mold, L("Bánh xe theo vô lăng nhanh hơn", "Steering response boost"), L("Game làm mượt góc lái nên tay nhân vật và bánh xe trễ sau vô lăng. 0 = tắt, 1 = mặc định", "The game smooths steering so the wheels and hands lag the rim. 0 = off, 1 = default"), C.steer_boost, 0, 3, 0.1f, s_steer_boost, 0);
    G->add_slider(mlock, L("Góc quay vô lăng (Pit House)", "Physical degrees (as in Pit House)"), "", (float)C.wheel_range, 180, 1080, 10, s_wheel_range, 0);
    G->add_slider(mlock, L("Góc lái trong game", "Steering soft lock (deg)"), L("Như MT: vô lăng quay tới góc này = bánh xe đánh hết lái. Nhỏ hơn góc vô lăng thì có tường lực ở cuối", "Like MT: this rotation = full lock. Smaller than the wheel's range gives an end wall"), (float)C.soft_lock, 90, 1080, 10, s_soft_lock, 0);
    G->add_slider(mlock, L("Độ nhạy (khi chưa thiết lập)", "Gain (before setup)"), "", C.steer_gain, 0.5f, 6, 0.1f, s_steer_gain, 0);
    add_bind_items(mbtn, CL_WHEEL);
    u32 mga = SUB(mw, "Nút vô lăng: chức năng game", "Wheel buttons: game controls", "Phanh tay, còi, camera, nhìn sau...", "Handbrake, horn, camera, look back...");
    G->add_slider(mga, L("Xi nhan: độ dài bấm, góc nhìn thứ 3 (ms)", "Indicator press, third person (ms)"), L("Mặc định 90", "Default 90"), (float)g_ind_ms[0], 40, 1000, 10, s_ind_tp, 0);
    G->add_slider(mga, L("Xi nhan: độ dài bấm, góc nhìn thứ nhất (ms)", "Indicator press, first person (ms)"), L("Mặc định 90. Đừng để quá ~180, game sẽ mở radio/đổi nhân vật", "Default 90. Keep under ~180 or the game opens radio/character wheel"), (float)g_ind_ms[1], 40, 1000, 10, s_ind_fp, 0);
    for (int a = 0; a < GA_COUNT; a++) { char lab[96]; snprintf(lab, sizeof lab, "%s %s", L("Gán:", "Assign:"), C.lang ? GA_EN[a] : GA_VI[a]); G->add_action(mga, _strdup(lab), L("Chọn rồi bấm nút trên vô lăng", "Select, then press a wheel button"), a_bindga, a); }
    for (int a = 0; a < GA_COUNT; a++) { char lab[96]; snprintf(lab, sizeof lab, "%s %s", L("Xoá:", "Clear:"), C.lang ? GA_EN[a] : GA_VI[a]); G->add_action(mga, _strdup(lab), "", a_clearga, a); }

    // HUD
    G->add_toggle(mh, L("Bật HUD", "Enable HUD"), "", C.hud, t_hud, 0);
    G->add_toggle(mhg, L("Hiện số", "Gear"), "", C.hud_gear, t_hud_gear, 0);
    G->add_slider(mhg, "Gear X", "", C.gear_x, 0, 1, 0.005f, s_gear_x, 0);
    G->add_slider(mhg, "Gear Y", "", C.gear_y, 0, 1, 0.005f, s_gear_y, 0);
    G->add_toggle(mhg, L("Hiện chế độ (S/A/G, C = côn)", "Shift mode (S/A/G, C = clutch)"), "", C.hud_mode, t_hud_mode, 0);
    G->add_slider(mhg, "Shift Mode X", "", C.mode_x, 0, 1, 0.005f, s_mode_x, 0);
    G->add_slider(mhg, "Shift Mode Y", "", C.mode_y, 0, 1, 0.005f, s_mode_y, 0);
    G->add_slider(mhs, L("Đồng hồ: 0 tắt | 1 km/h | 2 mph", "Speedometer: 0 off | 1 kph | 2 mph"), "", (float)C.hud_speed, 0, 2, 1, s_hud_speed, 0);
    G->add_slider(mhs, "Speedometer X", "", C.spd_x, 0, 1, 0.005f, s_spd_x, 0);
    G->add_slider(mhs, "Speedometer Y", "", C.spd_y, 0, 1, 0.005f, s_spd_y, 0);
    G->add_toggle(mhr, L("Hiện vòng tua", "Enable"), "", C.hud_rpm, t_hud_rpm, 0);
    G->add_slider(mhr, L("Vạch đỏ (tỉ lệ)", "Redline (share)"), "", C.rpm_red, 0.5f, 1, 0.01f, s_rpm_red, 0);
    G->add_slider(mhr, "X", "", C.rpm_x, 0, 1, 0.005f, s_rpm_x, 0);
    G->add_slider(mhr, "Y", "", C.rpm_y, 0, 1, 0.005f, s_rpm_y, 0);
    G->add_slider(mhr, L("Rộng", "Width"), "", C.rpm_w, 0.02f, 0.6f, 0.005f, s_rpm_w, 0);
    G->add_slider(mhr, L("Cao", "Height"), "", C.rpm_h, 0.002f, 0.05f, 0.001f, s_rpm_h, 0);
    G->add_toggle(mhw, L("Hiện vô lăng & pedal", "Display steering wheel info"), "", C.hud_wheel, t_hud_wheel, 0);
    G->add_slider(mhw, L("Vô lăng: trái / phải (X)", "Wheel X"), "", C.wheel_x, 0, 1, 0.002f, s_wheel_x, 0);
    G->add_slider(mhw, L("Vô lăng: lên / xuống (Y)", "Wheel Y"), "", C.wheel_y, 0, 1, 0.002f, s_wheel_y, 0);
    G->add_slider(mhw, L("Vô lăng: kích thước", "Wheel size"), "", C.wheel_size, 32, 160, 2, s_wheel_size, 0);
    G->add_toggle(mhw, L("Vô lăng: vạch cam ở đỉnh", "Wheel: top marker"), "", C.wheel_mark, t_wheel_mark, 0);
    G->add_toggle(mhw, L("Vô lăng: hiện số độ", "Wheel: show degrees"), "", C.wheel_degs, t_wheel_degs, 0);
    G->add_toggle(mhw, L("Hiện pedal", "Show pedals"), "", C.hud_ped, t_hud_ped, 0);
    G->add_slider(mhw, L("Pedal: trái / phải (X)", "Pedals X"), "", C.ped_x, 0, 1, 0.002f, s_ped_x, 0);
    G->add_slider(mhw, L("Pedal: lên / xuống (Y)", "Pedals Y"), "", C.ped_y, 0, 1, 0.002f, s_ped_y, 0);
    G->add_slider(mhw, L("Pedal: kích thước (%)", "Pedals size (%)"), "", C.ped_size, 30, 200, 5, s_ped_size, 0);
    G->add_toggle(mhg, L("Hiện đèn báo ABS/TCS/LC/CC/LIM", "Assist indicators"), "", C.hud_ind, t_hud_ind, 0);
    G->add_slider(mhg, L("Đèn báo: trái / phải (X)", "Indicators X"), "", C.ind_x, 0, 1, 0.002f, s_ind_x, 0);
    G->add_slider(mhg, L("Đèn báo: lên / xuống (Y)", "Indicators Y"), "", C.ind_y, 0, 1, 0.002f, s_ind_y, 0);
    G->add_action(mh, L("Đặt lại vị trí HUD mặc định", "Reset HUD layout"), L("Xong: Plugins > Reload Plugins để thanh trượt cập nhật", "Then Plugins > Reload Plugins to refresh the sliders"), a_hud_reset, 0);

    // misc
    G->add_toggle(mdev, "Language: English (on) / Tiếng Việt (off)", L("Đổi xong: Plugins > Reload Plugins", "Then: Plugins > Reload Plugins"), C.lang, t_lang, 0);
    G->add_action(mdev, L("Ghi dữ liệu xe 70 giây (dò lốp, giảm xóc)", "Record vehicle data for 70 s"), L("Lên xe rồi bấm, làm theo chữ đỏ", "Get in a car, press, follow the red text"), a_rec, 0);
    G->add_toggle(mdev, L("Tự ghi dữ liệu xe khi lái (3 phút)", "Auto-record vehicle data while driving (3 min)"), L("Cứ lái bình thường, MTVI tự ghi để Claude dò lốp, giảm xóc, góc lái", "Just drive; MTVI records data for Claude to find tyre/suspension/steering fields"), C.auto_rec, t_auto_rec, 0);
    G->add_toggle(mdev, L("Ghi log chi tiết", "Verbose log"), "", C.log, t_log, 0);
}

static const char *bind_name(Bind b, char *buf, size_t n) {
    if (b.type == 1) { UINT sc = MapVirtualKeyA(b.code, MAPVK_VK_TO_VSC); char k[64] = "";
        if (!GetKeyNameTextA((LONG)(sc << 16), k, sizeof k)) snprintf(k, sizeof k, "VK %d", b.code); snprintf(buf, n, L("phím %s", "key %s"), k); }
    else if (b.type == 2) snprintf(buf, n, L("nút %d (thiết bị %d)", "button %d (device %d)"), b.code % 128 + 1, b.code / 128);
    else snprintf(buf, n, "%s", L("chưa gán", "not assigned"));
    return buf;
}

#include "rvakeys.h"
// one-time dump of each new car's handling block, so the per-car fields (mass, grip, steering lock...) can be found
static void dump_one(u64 h, bool mine);
static void dump_handling(void) {
    static LONG rd; static u64 done[256]; static int nd;
    if (g_player && g_in_veh) { u64 h = g_hand_ptr; bool d = false; for (int i = 0; i < nd; i++) if (done[i] == h) d = true;
        static u64 mine_done; if (ptr_ok(h) && h != mine_done) { mine_done = h; dump_one(h, true); if (!d && nd < 256) done[nd++] = h; } }
    LONG n = g_hq_n; if (n - rd > 128) rd = n - 128;
    for (int c = 0; rd < n && c < 4; rd++, c++) { // a few per tick
        u64 h = g_hq[rd & 127]; bool d = false; for (int i = 0; i < nd; i++) if (done[i] == h) d = true;
        if (d || nd >= 256) continue; done[nd++] = h; dump_one(h, false);
    }
}
static void mods_watch(void) {
    static u8 prev[0x600]; static u64 pveh; static int writes;
    u64 veh = G->current_vehicle ? G->current_vehicle() : 0;
    if (!g_in_veh || !ptr_ok(veh) || writes > 300) return;
    u64 mc = 0; if (!G->safe_read(veh + 0xcc8, (u8*)&mc, 8) || !ptr_ok(mc)) return;
    static u8 cur[0x600]; memset(cur, 0, sizeof cur);
    for (u32 o = 0; o < sizeof cur; o += 0x100) G->safe_read(mc + o, cur + o, 0x100);
    i32 n = *(i32*)(cur + 0x304); u64 arr = *(u64*)(cur + 0x308);
    bool first = pveh != veh; if (!first && !memcmp(prev, cur, sizeof cur)) return;
    char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\mt6_mods.txt", g_dir); FILE *f = fopen(p, "a"); if (!f) return; writes++;
    SYSTEMTIME st; GetLocalTime(&st);
    fprintf(f, "=== %02d:%02d:%02d veh %llx modcomp %llx kit %08x installed %d arr %llx%s\n", st.wHour, st.wMinute, st.wSecond, veh, mc,
            *(u32*)(cur + 0x2e0), n, arr, first ? " (full)" : "");
    for (u32 o = 0; o < sizeof cur; o += 4) if (first || *(u32*)(cur + o) != *(u32*)(prev + o))
        fprintf(f, "  +%03x: %08x -> %08x\n", o, first ? 0 : *(u32*)(prev + o), *(u32*)(cur + o));
    if (n > 0 && n < 64 && ptr_ok(arr)) for (int i = 0; i < n; i++) {
        u64 it = 0; u8 b[0x40] = {0}; G->safe_read(arr + 8 * i, (u8*)&it, 8);
        if (ptr_ok(it)) G->safe_read(it, b, sizeof b);
        fprintf(f, "  item %d %llx:", i, it); for (int k = 0; k < 0x40; k += 4) fprintf(f, " %08x", *(u32*)(b + k)); fprintf(f, "\n"); }
    fclose(f); memcpy(prev, cur, sizeof cur); pveh = veh; }
static void dump_one(u64 h, bool mine) {
    static u8 b[0x800]; memset(b, 0, sizeof b);
    for (u32 o = 0; o < sizeof b; o += 0x100) G->safe_read(h + o, b + o, 0x100);
    char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\mt6_handling.txt", g_dir);
    FILE *f = fopen(p, "a"); if (!f) return;
    Phys ph = g_phys;
    if (mine) fprintf(f, "=== MY car handling %llx  veh %llx  tyre lock %.3f/%.3f rad  front L %.2f\n", h, G->current_vehicle ? G->current_vehicle() : 0, ph.steer_l, ph.steer_r, g_front_l);
    else fprintf(f, "=== car handling %llx\n", h);
    for (u32 o = 0; o < sizeof b; o += 16) {
        fprintf(f, "%04x:", o);
        for (int k = 0; k < 4; k++) { float v; u32 u; memcpy(&v, b + o + 4 * k, 4); memcpy(&u, b + o + 4 * k, 4); if (fabsf(v) > 1e-6f && fabsf(v) < 1e7f) fprintf(f, " %12.5g", v); else fprintf(f, "   0x%08x", u); }
        fprintf(f, "\n");
    }
    fclose(f);
}
// find the car's real handling (mass, grip, steering lock): follow every pointer in the vehicle and in a wheel object,
// keep blocks that hold a mass-like float (300..60000 kg) near floats typical of handling, and write them out
static void scan_from(FILE *f, const char *tag, u64 base, u32 len) {
    static u8 obj[0x3000], blk[0x400]; if (len > sizeof obj) len = sizeof obj; memset(obj, 0, len);
    for (u32 o = 0; o < len; o += 0x100) G->safe_read(base + o, obj + o, 0x100);
    int found = 0;
    for (u32 o = 0; o + 8 <= len && found < 24; o += 8) {
        u64 p; memcpy(&p, obj + o, 8); if (!ptr_ok(p) || p == base) continue;
        memset(blk, 0, sizeof blk); for (u32 k = 0; k < sizeof blk; k += 0x100) G->safe_read(p + k, blk + k, 0x100);
        int mass_at = -1, small = 0;
        for (u32 k = 0; k < 0x100; k += 4) { float v; memcpy(&v, blk + k, 4); if (v >= 300 && v <= 60000 && v == (float)(int)v && mass_at < 0) mass_at = k;
            if (v > 0.05f && v < 5.0f) small++; }
        if (mass_at < 0 || small < 12) continue;
        found++;
        fprintf(f, "=== %s +%04x -> %llx  (mass? +%03x)\n", tag, o, p, mass_at);
        for (u32 k = 0; k < sizeof blk; k += 16) {
            fprintf(f, "%04x:", k);
            for (int q = 0; q < 4; q++) { float v; u32 u; memcpy(&v, blk + k + 4 * q, 4); memcpy(&u, blk + k + 4 * q, 4); if (fabsf(v) > 1e-6f && fabsf(v) < 1e7f) fprintf(f, " %12.5g", v); else fprintf(f, "   0x%08x", u); }
            fprintf(f, "\n");
        }
    }
}
static void dump_vehicle_scan(void) {
    static u64 done_w0; u64 w0 = g_lock_w0; if (!w0 || w0 == done_w0 || !g_in_veh) return; done_w0 = w0;
    char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\mt6_veh.txt", g_dir);
    FILE *f = fopen(p, "a"); if (!f) return;
    u64 veh = G->current_vehicle ? G->current_vehicle() : 0;
    fprintf(f, "##### car: veh %llx wheel0 %llx handling(gearbox) %llx tyre lock %.3f\n", veh, w0, g_hand_ptr, g_phys.steer_l);
    if (ptr_ok(veh)) scan_from(f, "veh", veh, 0x3000);
    scan_from(f, "wheel0", w0, 0x1400);
    if (ptr_ok(g_hand_ptr)) scan_from(f, "gearhand", g_hand_ptr, 0x200);
    fclose(f); mlog("vehicle scan written to mt6_veh.txt");
}
static void dump_rvas(void) {
    if (!G->lookup_rva) return;
    char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\mt6_rvas.txt", g_dir);
    FILE *f = fopen(p, "w"); if (!f) return;
    int n = 0;
    fprintf(f, "game_base %llx\n", G->game_base());
    for (size_t i = 0; i < sizeof RVA_KEYS / sizeof *RVA_KEYS; i++) {
        u64 v = G->lookup_rva(RVA_KEYS[i]);
        if (v) { fprintf(f, "%s %llx\n", RVA_KEYS[i], v); n++; }
    }
    fclose(f); mlog("rva table: %d of %d keys known to Menyoo -> mt6_rvas.txt", n, (int)(sizeof RVA_KEYS / sizeof *RVA_KEYS));
}
// ---------------- plugin entry points ----------------
static bool g_inited; static const char *g_hook_err;
__declspec(dllexport) int32_t menyoo_plugin_init(const MenyooPluginApi *api, MenyooPluginInfo *info) {
    if (!api || api->api_version < 1) return -1;
    if (!g_dir_override[0] && !mt6_claim("Menyoo")) return -1; // 0.9.57: another MT6 (the Kerosene addon) already runs
    G = api;
    { static bool ax; if (!ax) { ax = true; atexit(ffb_release); } }
    if (info) { info->api_version = 3; info->name = "MTVI"; info->ver = "1.0"; info->author = "Martin + Claude"; info->desc = "Manual Transmission cho GTA VI"; }
    if (g_inited) { cfg_load(); build_menu(); mlog("MTVI re-initialised (menu rebuilt)"); return 0; }
    g_inited = true;
    HMODULE self; GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, (LPCSTR)menyoo_plugin_init, &self);
    GetModuleFileNameA(self, g_dir, MAX_PATH); char *s = strrchr(g_dir, '\\'); if (s) *s = 0;
    if (g_dir_override[0]) { strncpy(g_dir, g_dir_override, MAX_PATH - 1); size_t dl = strlen(g_dir); if (dl && (g_dir[dl - 1] == '\\' || g_dir[dl - 1] == '/')) g_dir[dl - 1] = 0; }
    snprintf(g_ini, MAX_PATH, "%s\\mt6.ini", g_dir); snprintf(g_logpath, MAX_PATH, "%s\\mt6.log", g_dir);
    InitializeCriticalSection(&g_logcs);
    FILE *f = fopen(g_logpath, "w"); if (f) fclose(f);
    C.st_fast_at = 80; C.st_ratio = 1; C.shift_kick = 0.3f; C.spin_feel = 0.4f; C.thump = 1; C.rear_feel = 0.4f; C.crest = 1; C.cyl_f = 6; C.x_damp = 1; C.x_stop = 1; C.x_vib = 30; // 0.9.79
    bool fresh = GetFileAttributesA(g_ini) == INVALID_FILE_ATTRIBUTES;
    if (fresh) { C.lang = PRIMARYLANGID(GetUserDefaultUILanguage()) != LANG_VIETNAMESE; ini_wi("lang", C.lang); }
    { cfg_load(); if (fresh) g_cfg_dirty = 1; if (g_cfg_dirty) { g_cfg_dirty = 0; cfg_save(); } }
    mlog("MTVI 1.0 starting (%s, API v%u, %u bytes)", g_host_kero ? "Kerosene addon" : g_dir_override[0] ? "on ViceHook alone" : "Menyoo plugin", api->api_version, api->struct_size);
    g_tls = TlsAlloc(); g_tls_dt = TlsAlloc();
    dump_rvas();
    g_hook_err = install_hook();
    if (g_hook_err) mlog("hook NOT installed: %s", g_hook_err);
    g_teq = GetModuleHandleA("tequila_native.dll") != NULL;
    HMODULE exe = GetModuleHandleW(NULL);
    int a = iat_hook(exe, "xinput1_4.dll", "XInputGetState", (void*)my_gs, (void**)&real_gs);
    int b = iat_hook(exe, "xinput1_4.dll", "XInputGetCapabilities", (void*)my_gc, (void**)&real_gc);
    mlog("xinput hooks: GetState %d, GetCapabilities %d", a, b);
    g_xi_hooked = a != 0;
    if (!g_xi_hooked) mlog("xinput: no XInput import to take (larp-type layer) - the wheel's game buttons and the engine start go through the keyboard bindings");
    if (!g_xi_hooked && !g_host_vodka) { // 0.9.68: LMB / larp drive the DualSense themselves - mute it while the wheel drives
        { static const char *LAY[2] = {"tequila_native.dll", "larp_runtime.dll"}; for (int i = 0; i < 2; i++) { HMODULE m = GetModuleHandleA(LAY[i]); if (m) { exe = m; g_layer_dll = true; mlog("pad: the port drives the DualSense from %s", LAY[i]); break; } } } // 0.9.99
        int w1 = iat_hook(exe, "kernel32.dll", "WriteFile", (void*)my_wf, (void**)&real_wf);
        int w2 = iat_hook(exe, "ntdll.dll", "NtWriteFile", (void*)my_nwf, (void**)&real_nwf);
        int w3 = iat_hook(exe, "kernel32.dll", "DeviceIoControl", (void*)my_dio, (void**)&real_dio);
        mlog("pad quiet hooks: WriteFile %d, NtWriteFile %d, DeviceIoControl %d", w1, w2, w3);
        int o1 = iat_hook(exe, "kernel32.dll", "GetOverlappedResultEx", (void*)my_gor, (void**)&real_gor);   // before ReadFile: both or none
        int o2 = o1 ? iat_hook(exe, "kernel32.dll", "ReadFile", (void*)my_rf, (void**)&real_rf) : 0;
        mlog("pad overlay hooks: GetOverlappedResultEx %d, ReadFile %d", o1, o2); }
    else { // 1.0: VODKA writes the DualSense's rumble itself too, beside XInput
        int w1 = iat_hook(exe, "kernel32.dll", "WriteFile", (void*)my_wf, (void**)&real_wf), w2 = iat_hook(exe, "ntdll.dll", "NtWriteFile", (void*)my_nwf, (void**)&real_nwf), w3 = iat_hook(exe, "kernel32.dll", "DeviceIoControl", (void*)my_dio, (void**)&real_dio);
        mlog("pad quiet hooks: WriteFile %d, NtWriteFile %d, DeviceIoControl %d", w1, w2, w3); }
    cam_key_init();
    CreateThread(NULL, 0, ps5mod_thread, NULL, 0, NULL); // 0.9.74: on VODKA too
    if (!first_gs) first_gs = real_gs; if (!first_gc) first_gc = real_gc;
    CreateThread(NULL, 0, input_thread, NULL, 0, NULL);
    CreateThread(NULL, 0, sony_thread, NULL, 0, NULL);
    CreateThread(NULL, 0, xinput_guard, NULL, 0, NULL);
    if (ini_ri("loadfind", 0)) { g_lr_on = 1; CreateThread(NULL, 0, lr_writer, NULL, 0, NULL); }
    build_menu();
    if (!g_hook_err && (g_host_kero || !g_dir_override[0])) G->notify("MTVI", L("Đã sẵn sàng", "Ready"), g_menu_path);
    return 0;
}

static const char *SRC_VI[3] = {"VÔ LĂNG", "BÀN PHÍM", "TAY CẦM"}, *SRC_EN[3] = {"WHEEL", "KEYBOARD", "PAD"};
#define SRC_NAME (C.lang ? SRC_EN : SRC_VI)
// Menyoo draws into a 1920x1080 virtual canvas and panics on rects that leave it: clip everything
#define CANVAS_W 1920
#define CANVAS_H 1080
// ---- steering wheel icon (0.9.33): line-art wheel drawn per pixel with anti-aliasing (signed distance field), cached
// as horizontal runs and redrawn only when the angle (0.25 deg) or size changes
static float sdc(float x, float y, float r) { return sqrtf(x * x + y * y) - r; }
static float sdb(float x, float y, float hw, float hh) { float qx = fabsf(x) - hw, qy = fabsf(y) - hh;
    float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0, in = qx > qy ? qx : qy; return sqrtf(ox * ox + oy * oy) + (in < 0 ? in : 0); }
static float smn(float a, float b, float k) { float h = 0.5f + 0.5f * (b - a) / k; if (h < 0) h = 0; if (h > 1) h = 1; return b * (1 - h) + a * h - k * h * (1 - h); }
typedef struct { short x, y, w; u32 c; } Run;
// Menyoo only takes a limited number of rectangles per plugin and frame: 0.9.33's anti-aliased line art needed ~1500
// and everything (wheel AND pedals) vanished. Filled wheel: one rectangle per solid span of each pixel row (~140),
// plus a faint one-pixel edge at the ends of a span while the budget allows (softens the stair steps).
#define WHEEL_BUDGET 120
static Run g_wruns[400]; static int g_nwruns, g_wr_h = 1; static int g_wr_key = -99999, g_wr_size = -1;
static float wheel_cov(float xr, float yr, float R) {
    float rr = sqrtf(xr * xr + yr * yr), Ri = 0.80f * R;
    float ring = fmaxf(rr - R, Ri - rr);
    float band = sdb(xr, yr - 0.05f * R, 0.95f * R, 0.17f * R);
    float wedge = fmaxf(sdb(xr, yr - 0.45f * R, 0.36f * R, 0.42f * R), fabsf(xr) - (0.20f * R + 0.30f * (yr - 0.05f * R)));
    float hub = sdc(xr, yr - 0.08f * R, 0.36f * R);
    float plate = fmaxf(smn(smn(band, hub, 0.12f * R), wedge, 0.10f * R), rr - Ri * 1.02f);
    float d = smn(ring, plate, 0.06f * R), cen = sdc(xr, yr - 0.08f * R, 0.13f * R);
    float c1 = fminf(fmaxf(0.5f - d, 0), 1), c2 = fminf(fmaxf(0.5f + cen, 0), 1); return fminf(c1, c2); }
static void wheel_icon_build(float deg, int R, int mark) {
    (void)mark; int key = (int)lroundf(deg * 2.0f); if (key == g_wr_key && R == g_wr_size) return;
    g_wr_key = key; g_wr_size = R; g_nwruns = 0;
    int N = 2 * R + 4; float c = N * 0.5f, a = deg * 3.14159265f / 180.0f, ca = cosf(a), sa = sinf(a);
    static float cov[200]; static Run edge[400]; int ne = 0;
    int h = (R + 23) / 24; if (h < 1) h = 1; g_wr_h = h;          // bigger icons: taller rows, same rectangle count
    for (int py = 0; py < N && py < 200; py += h) {
        for (int px = 0; px < N && px < 200; px++) { float x = px + 0.5f - c, y = py + h * 0.5f - c; cov[px] = wheel_cov(x * ca + y * sa, -x * sa + y * ca, (float)R); }
        for (int px = 0; px < N; ) {
            if (cov[px] < 0.5f) { px++; continue; }
            int s0 = px; while (px < N && cov[px] >= 0.5f) px++;
            if (g_nwruns < 400) { Run *q = &g_wruns[g_nwruns++]; q->x = (short)(s0 - (int)c); q->y = (short)(py - (int)c); q->w = (short)(px - s0); q->c = 0xF2F2F2F0; }
            int ends[2] = {s0 - 1, px};
            for (int e = 0; e < 2; e++) { int ex = ends[e]; if (ex < 0 || ex >= N) continue; float v = cov[ex];
                if (v > 0.12f && ne < 400) { Run *q = &edge[ne++]; q->x = (short)(ex - (int)c); q->y = (short)(py - (int)c); q->w = 1; q->c = v > 0.33f ? 0xF2F2F2A0 : 0xF2F2F258; } } } }
    for (int i = 0; i < ne && g_nwruns < WHEEL_BUDGET; i++) g_wruns[g_nwruns++] = edge[i];  // soft edges only within the budget
}
static void safe_rect(int x, int y, int w, int h, u32 rgba) {
    if (!G->draw_overlay_rect) return;
    if (x < 0) { w += x; x = 0; } if (y < 0) { h += y; y = 0; }
    if (x + w > CANVAS_W - 1) w = CANVAS_W - 1 - x; if (y + h > CANVAS_H - 1) h = CANVAS_H - 1 - y;
    if (w <= 0 || h <= 0 || x >= CANVAS_W - 1 || y >= CANVAS_H - 1) return;
    G->draw_overlay_rect(x, y, w, h, rgba);
}
static void text(int x, int y, const char *s, u32 rgba) {
    if (x < 0) x = 0; if (y < 0) y = 0; if (x > CANVAS_W - 200) x = CANVAS_W - 200; if (y > CANVAS_H - 40) y = CANVAS_H - 40;
    if (G->api_version >= 2 && G->draw_overlay_text) G->draw_overlay_text(x, y, s, rgba); }

// ---- steering-input finder (hardware write watchpoints, like a debugger): which game instructions write the player's
// steering in (p8+0x264), steering out (p8+0x260) and the front-left wheel angle (wheel+0xd94). The answer is where
// GTA VI smooths the steering - the spot ikt patches on V ("Steering input"). Read-only: nothing in the game is changed.
typedef struct { u64 rip, c[3]; LONG n; } WpHit;
static WpHit g_wph[3][24]; static volatile LONG g_wplock, g_wp_on; static u64 g_wp_lo, g_wp_hi; static volatile u64 g_wp_src, g_wp_src2;
static LONG CALLBACK wp_veh(EXCEPTION_POINTERS *e) {
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP || !g_wp_on) return EXCEPTION_CONTINUE_SEARCH;
    CONTEXT *c = e->ContextRecord; DWORD64 d6 = c->Dr6; int k = d6 & 1 ? 0 : d6 & 2 ? 1 : d6 & 4 ? 2 : -1;
    if (k < 0) return EXCEPTION_CONTINUE_SEARCH;
    u64 rip = (u64)(uintptr_t)e->ExceptionRecord->ExceptionAddress, cs[3] = {0}; int nc = 0;
    u64 *sp = (u64*)(uintptr_t)c->Rsp;
    // game+0x2c7520 copies the steering block into p8+0x240 from the pointer kept at [rsp+0x90] -> stage 2 watches that
    if (k == 0 && rip == g_base + 0x2c7532 && !g_wp_src) g_wp_src = sp[0x90 / 8];
    // ...and p8+0x280 from the object at [rsp+0x70] (copied at game+0x2c754c): stage 3 watches that object
    if (rip == g_base + 0x2c7555 && !g_wp_src2) g_wp_src2 = sp[0x70 / 8];
    for (int i = 0; i < 96 && nc < 3; i++) { u64 v = sp[i]; if (v > g_wp_lo && v < g_wp_hi) cs[nc++] = v; }
    while (InterlockedExchange(&g_wplock, 1)) YieldProcessor();
    int j; for (j = 0; j < 24 && g_wph[k][j].n && !(g_wph[k][j].rip == rip && g_wph[k][j].c[0] == cs[0]); j++);
    if (j < 24) { if (!g_wph[k][j].n) { g_wph[k][j].rip = rip; memcpy(g_wph[k][j].c, cs, sizeof cs); } g_wph[k][j].n++; }
    InterlockedExchange(&g_wplock, 0);
    c->Dr6 = 0; return EXCEPTION_CONTINUE_EXECUTION; }
static void wp_set_all(u64 a0, u64 a1, u64 a2, bool on) {
    HANDLE sn = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0); if (sn == INVALID_HANDLE_VALUE) return;
    THREADENTRY32 te; te.dwSize = sizeof te; DWORD me = GetCurrentThreadId(), pid = GetCurrentProcessId(); int nt = 0;
    if (Thread32First(sn, &te)) do {
        if (te.th32OwnerProcessID != pid || te.th32ThreadID == me) continue;
        HANDLE h = OpenThread(THREAD_GET_CONTEXT | THREAD_SET_CONTEXT | THREAD_SUSPEND_RESUME, FALSE, te.th32ThreadID); if (!h) continue;
        if (SuspendThread(h) != (DWORD)-1) {
            CONTEXT c; memset(&c, 0, sizeof c); c.ContextFlags = CONTEXT_DEBUG_REGISTERS;
            if (GetThreadContext(h, &c)) {
                if (on) { c.Dr0 = a0; c.Dr1 = a1; c.Dr2 = a2; c.Dr7 = 1 | 4 | 16 | (0xDull << 16) | (0xDull << 20) | (0xDull << 24); }
                else { c.Dr0 = c.Dr1 = c.Dr2 = 0; c.Dr7 = 0; }
                c.Dr6 = 0; if (SetThreadContext(h, &c)) nt++; }
            ResumeThread(h); }
        CloseHandle(h);
    } while (Thread32Next(sn, &te));
    CloseHandle(sn); mlog("steerfind: watchpoints %s on %d threads", on ? "set" : "cleared", nt); }
static DWORD WINAPI steerfind_thread(void *p) { (void)p;
    u64 p8 = g_wp_p8, w0 = g_wp_w0; if (!ptr_ok(p8) || !ptr_ok(w0)) { mlog("steerfind: no car"); InterlockedExchange(&g_wp_on, 0); return 0; }
    g_wp_lo = g_base + 0x1000; g_wp_hi = g_base + 0x6000000; memset(g_wph, 0, sizeof g_wph);
    PVOID vh = AddVectoredExceptionHandler(1, wp_veh);
    mlog("steerfind: watching p8 %llx (+264 in, +260 out) and wheel %llx (+d94) for 8 s", p8, w0);
    g_wp_src = 0; g_wp_src2 = 0;
    wp_set_all(p8 + 0x264, p8 + 0x260, w0 + 0xd94, true);
    Sleep(3000);
    wp_set_all(0, 0, 0, false); Sleep(200);
    static const char *NM[3] = {"steer IN p8+264", "steer OUT p8+260", "wheel angle +d94"};
    for (int k = 0; k < 3; k++) for (int j = 0; j < 24 && g_wph[k][j].n; j++) { WpHit *h = &g_wph[k][j];
        mlog("steerfind: %s written at game+%llx x%ld  callers %llx %llx %llx", NM[k], h->rip - g_base, h->n,
             h->c[0] ? h->c[0] - g_base : 0, h->c[1] ? h->c[1] - g_base : 0, h->c[2] ? h->c[2] - g_base : 0); }
    u64 src = g_wp_src;
    if (ptr_ok(src)) { // stage 2: the source block (its +0x24 is what lands in p8+0x264)
        float f[16] = {0}; G->safe_read(src, (u8*)f, sizeof f); char b[400]; int n = 0;
        for (int i = 0; i < 16; i++) n += snprintf(b + n, sizeof b - n, " %.3f", f[i]);
        mlog("steerfind: source block %llx (owner %llx):%s", src, src - 0x290, b);
        memset(g_wph, 0, sizeof g_wph);
        wp_set_all(src + 0x24, src + 0x20, src + 0x28, true);
        Sleep(6000);
        wp_set_all(0, 0, 0, false); Sleep(200);
        static const char *NM2[3] = {"SRC +24 (steer in)", "SRC +20", "SRC +28"};
        for (int k = 0; k < 3; k++) for (int j = 0; j < 24 && g_wph[k][j].n; j++) { WpHit *h = &g_wph[k][j];
            mlog("steerfind2: %s written at game+%llx x%ld  callers %llx %llx %llx", NM2[k], h->rip - g_base, h->n,
                 h->c[0] ? h->c[0] - g_base : 0, h->c[1] ? h->c[1] - g_base : 0, h->c[2] ? h->c[2] - g_base : 0); }
        u64 x = g_wp_src2;
        if (ptr_ok(x)) { // stage 3: the control object whose +0x24 becomes the car's steering input
            float f[24] = {0}; G->safe_read(x, (u8*)f, sizeof f); char b[600]; int n = 0;
            for (int i = 0; i < 24; i++) n += snprintf(b + n, sizeof b - n, " %.3f", f[i]);
            u64 own = 0; G->safe_read(x + 8, (u8*)&own, 8);
            mlog("steerfind: control object %llx (+8 %llx, car %llx):%s", x, own, G->current_vehicle ? G->current_vehicle() : 0, b);
            memset(g_wph, 0, sizeof g_wph);
            wp_set_all(x + 0x24, x + 0x20, x + 0x2c, true);
            Sleep(6000);
            wp_set_all(0, 0, 0, false); Sleep(200);
            static const char *NM3[3] = {"X +24 (steer in)", "X +20", "X +2c"};
            for (int k = 0; k < 3; k++) for (int j = 0; j < 24 && g_wph[k][j].n; j++) { WpHit *h = &g_wph[k][j];
                mlog("steerfind3: %s written at game+%llx x%ld  callers %llx %llx %llx", NM3[k], h->rip - g_base, h->n,
                     h->c[0] ? h->c[0] - g_base : 0, h->c[1] ? h->c[1] - g_base : 0, h->c[2] ? h->c[2] - g_base : 0); }
        } else mlog("steerfind: control object not caught");
    } else mlog("steerfind: source block not caught");
    InterlockedExchange(&g_wp_on, 0); if (vh) RemoveVectoredExceptionHandler(vh);
    G->notify("MTVI", L("Dò tay lái xong", "Steering finder done"), L("Tắt game rồi nhắn Claude", "Close the game and tell Claude"));
    return 0; }
static void steerfind_start(void) { if (InterlockedExchange(&g_wp_on, 1)) return; CreateThread(NULL, 0, steerfind_thread, NULL, 0, NULL); }
// ---- tyre-force recorder (for MT 5.9 FFB V3 on GTA VI's own tyre forces): 50 Hz, 150 s of driving, once per session
static FILE *g_tyf; static u64 g_tyf_t0, g_tyf_last; static int g_tyf_done, g_tyf_rows;
static void tyre_rec_tick(u64 t) {
    { static int en = -1; if (en < 0) en = ini_ri("tyrerec", 0); if (!en) return; } // done its job (0.9.30)
    if (g_tyf_done || !g_in_veh || t - g_wp_seen > 300 || !ptr_ok(g_wp_p8)) return;
    if (!g_tyf) { if (fabsf(g_car_speed) < 5.0f) return;
        char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\mt6_tyre.csv", g_dir); g_tyf = fopen(p, "w"); if (!g_tyf) { g_tyf_done = 1; return; }
        fprintf(g_tyf, "t,rim,out,vx,vy,vz,ax,ay,az,rx,ry,rz,fx,fy,fz,ux,uy,uz"); 
        for (int w = 0; w < 4; w++) { for (int o = 0xb00; o < 0xb80; o += 4) fprintf(g_tyf, ",w%d_%x", w, o); fprintf(g_tyf, ",w%d_d94", w); }
        fprintf(g_tyf, "\n"); g_tyf_t0 = t; mlog("tyre recorder: started"); }
    if (t - g_tyf_last < 20) return; g_tyf_last = t;
    float v[20] = {0}; G->safe_read(g_wp_p8 + 0x170, (u8*)v, 0x50); float out = 0; G->safe_read(g_wp_p8 + 0x260, (u8*)&out, 4);
    fprintf(g_tyf, "%llu,%.4f,%.4f", t - g_tyf_t0, g_direct_cmd, out);
    static const int idx[15] = {0,1,2, 4,5,6, 8,9,10, 12,13,14, 16,17,18};
    for (int i = 0; i < 15; i++) fprintf(g_tyf, ",%.4f", v[idx[i]]);
    for (int w = 0; w < 4; w++) { float f[32] = {0}, a = 0; if (w < g_wp_nw && ptr_ok(g_wp_w[w])) { G->safe_read(g_wp_w[w] + 0xb00, (u8*)f, 0x80); G->safe_read(g_wp_w[w] + 0xd94, (u8*)&a, 4); }
        for (int i = 0; i < 32; i++) fprintf(g_tyf, ",%.4g", f[i]); fprintf(g_tyf, ",%.4f", a); }
    fprintf(g_tyf, "\n"); g_tyf_rows++;
    if (t - g_tyf_t0 > 150000) { fclose(g_tyf); g_tyf = NULL; g_tyf_done = 1; mlog("tyre recorder: done, %d rows", g_tyf_rows);
        G->notify("MTVI", L("Đã ghi xong lực lốp", "Tyre forces recorded"), L("Tắt game rồi nhắn Claude", "Close the game and tell Claude")); } }
// ---- 0.9.35 reverse-rule recorder: how the stock game turns the brake into reverse (controller / keyboard only), so
// 0.9.36 can feed THROTTLE/BRAKE straight into the car (like ikt's SetControlNormal) and still reverse like the game
static FILE *g_rvf; static u64 g_rv_t0, g_rv_last, g_rv_driven; static int g_rv_done, g_rv_rows;
static void rev_rec_tick(u64 t) {
    { static int en = -1; if (en < 0) en = ini_ri("revrec", 0); if (!en) return; }
    if (g_rv_done || !g_in_veh || !g_pctl || g_src == SRC_WHEEL) return;
    if (t - g_rv_last < 20) return;
    if (!g_rvf) { char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\mt6_rev.csv", g_dir); g_rvf = fopen(p, "w"); if (!g_rvf) { g_rv_done = 1; return; }
        fprintf(g_rvf, "t,src,speed,thr,brk,gear,steer\n"); g_rv_t0 = t; g_rv_last = t; mlog("reverse recorder: started (drive with the controller)");
        G->notify("MTVI", L("Đang ghi luật lùi xe", "Recording the reverse rule"), L("Lái bằng tay cầm ~2 phút: dừng, giữ L2 lùi, nhả, R2 chạy tới", "Drive ~2 min with the pad: stop, hold L2 to reverse, release, R2 forward")); }
    if (t - g_rv_last < 200) g_rv_driven += t - g_rv_last;
    g_rv_last = t;
    fprintf(g_rvf, "%llu,%d,%.3f,%.3f,%.3f,%d,%.3f\n", t - g_rv_t0, g_src, g_car_speed, g_ch_orig[1], g_ch_orig[2], g_show_gear, g_ch_orig[0]); g_rv_rows++;
    if (g_rv_driven > 150000 || g_rv_rows > 12000) { fclose(g_rvf); g_rvf = NULL; g_rv_done = 1; mlog("reverse recorder: done, %d rows", g_rv_rows);
        G->notify("MTVI", L("Đã ghi xong luật lùi xe", "Reverse rule recorded"), L("Tắt game rồi nhắn Claude", "Close the game and tell Claude")); } }
static SRWLOCK g_iatlock = SRWLOCK_INIT;
static void rehook_xinput(void) {
    // Kerosene/ViceHook hooks the XInput import after MT6 and passes every call on to MT6: taking the import back would
    // make the two call each other forever (0.9.57 crash 0xc00000fd). Only Menyoo needs MT6 put back in front.
    if (g_dir_override[0]) return;
    AcquireSRWLockExclusive(&g_iatlock);
    HMODULE exe = GetModuleHandleW(NULL);
    int n = iat_hook(exe, "xinput1_4.dll", "XInputGetState", (void*)my_gs, (void**)&real_gs);
    if (n) { static int cnt; if (cnt++ < 20) mlog("xinput: re-hooked XInputGetState after another hook replaced it"); }
    iat_hook(exe, "xinput1_4.dll", "XInputGetCapabilities", (void*)my_gc, (void**)&real_gc);
    ReleaseSRWLockExclusive(&g_iatlock); }
// Menyoo takes the XInput import back while the game is still loading - long before the first plugin tick - and the
// game then shows 'controller disconnected'. Keep MT6's virtual pad in place from the very start, not only in-game.
static DWORD WINAPI xinput_guard(void *p) { (void)p; for (;;) { rehook_xinput(); Sleep(100); } return 0; }
__declspec(dllexport) void menyoo_plugin_tick(void) {
    static u64 last_find, last_try, first_try;
    u64 t = now_ms();
    if (!g_hooked && t - last_try > 1000) {
        last_try = t; if (!first_try) first_try = t;
        const char *e = install_hook();
        if (!e) { g_hook_err = NULL; G->notify("MTVI", L("Đã sẵn sàng", "Ready"), g_menu_path); }
        else if (e != g_hook_err) { g_hook_err = e; mlog("hook not installed yet: %s", e); if (t - first_try > 30000 || strstr(e, "sai")) G->notify("MTVI", L("LỖI", "ERROR"), e); }
    }
    { // sitting in a car = the player's position is inside the locked car's cabin (checked every physics step in on_dt)
      u64 cv = G->current_vehicle ? G->current_vehicle() : 0; static bool cv_ok; if (ptr_ok(cv)) cv_ok = true;
      g_veh_any = ptr_ok(cv) || !cv_ok;
      g_in_veh = g_veh_any && g_player && t - g_inside_t < 300; }
    tyre_rec_tick(t); rev_rec_tick(t);
    if (g_tyf) { char ln[96]; snprintf(ln, sizeof ln, L("MTVI ghi lực lốp: %d%%  (lái bình thường, có cua)", "MTVI recording tyre forces: %d%%"), (int)((t - g_tyf_t0) / 1500)); text(40, CANVAS_H - 60, ln, 0x80C8FFFF); }
    if (t - last_find > 250) { last_find = t; find_player(); dump_handling(); dump_vehicle_scan(); chan_find_struct(); mods_watch();
        { static u64 since; static bool done; static int en = -1; if (en < 0) en = ini_ri("steerfind", 0); if (en && !done && g_in_veh && t - g_wp_seen < 500) { if (!since) since = t;
              if (t - since > 30000 && fabsf(g_car_speed) > 5.0f) { done = true; steerfind_start(); } } else if (!g_in_veh) since = 0; }
        // Menyoo 3.6+ "reclaims" the game's XInput import after other modules load, which unhooks MT6's virtual pad.
        // Put MT6 back in front (it then calls Menyoo's hook, so both keep working).
        rehook_xinput(); }
    { int cm2 = g_cc_msg; if (cm2) { g_cc_msg = 0; char b[64];
        if (cm2 == 1) { snprintf(b, sizeof b, "%s %.0f km/h", L("BẬT", "ON"), g_cc_speed * 3.6f); G->notify("MTVI", "Cruise Control", b); }
        else if (cm2 == 2) G->notify("MTVI", "Cruise Control", L("TẮT", "OFF"));
        else G->notify("MTVI", "Cruise Control", L("Chưa bật trong menu Hỗ trợ lái", "Enable it in Driving assists first")); } }
    if (InterlockedExchange(&g_toggle_req, 0)) { C.enabled = !C.enabled; cfg_save(); G->notify("MTVI", "MTVI", C.enabled ? L("BẬT", "ON") : L("TẮT", "OFF")); }
    LONG mt = InterlockedExchange(&g_mode_toggle, 0);
    if (mt) { drive_set((drive_get() + 1) & 3); cfg_save(); G->notify("MTVI", L("Chế độ", "Mode"), DRIVE_NAME[drive_get()][C.lang]); }
    int cm = g_captured_msg;
    if (cm >= 0) { g_captured_msg = -1; char b[96];
        if (cm >= 1000) G->notify("MTVI", L("Gán nút", "Binding"), L("Hết 5 giây, chưa nhận nút nào", "5 s passed, nothing pressed"));
        else if (cm / 32 == CL_GAME) { Bind gb = {2, C.gbind[cm % 32] - 1}; G->notify("MTVI", C.lang ? GA_EN[cm % 32] : GA_VI[cm % 32], bind_name(gb, b, sizeof b)); }
        else G->notify("MTVI", BIND_KEYS[cm % 32], bind_name(C.bind[cm / 32][cm % 32], b, sizeof b)); }
    { float pp[3]; if (G->get_player_pos && G->get_player_pos(pp)) { g_ppos[0] = pp[0]; g_ppos[1] = pp[1]; g_ppos[2] = pp[2]; g_ppos_t = t; } }
    // vehicle motion from the player's position: speed, vertical bumps, collisions
    {
        static LARGE_INTEGER qf, q0; static float px, py, pz, vx, vy, vz, zacc; static bool have;
        if (!qf.QuadPart) QueryPerformanceFrequency(&qf);
        LARGE_INTEGER q; QueryPerformanceCounter(&q);
        float p[3];
        bool in_car = g_player && t - g_player_seen < 500;
        if (in_car && G->get_player_pos && G->get_player_pos(p)) {
            float dt = have ? (float)(q.QuadPart - q0.QuadPart) / (float)qf.QuadPart : 0;
            float dx = p[0] - px, dy = p[1] - py, dz = p[2] - pz;
            bool moved = !have || dx != 0 || dy != 0 || dz != 0;
            if (have && !moved && dt < 0.25f) { /* repeated frame: keep last values */ }
            else if (have && dt > 0.004f && dt < 0.25f) {
                if (dx * dx + dy * dy + dz * dz > 2500) { have = false; }
                else {
                    float nvx = dx / dt, nvy = dy / dt, nvz = dz / dt;
                    float ax = (nvx - vx) / dt, ay = (nvy - vy) / dt, az = (nvz - vz) / dt;
                    float sp = sqrtf(nvx * nvx + nvy * nvy);
                    g_speed = g_speed * 0.7f + sp * 0.3f;
                    if (az > 60) az = 60; if (az < -60) az = -60;
                    zacc = zacc * 0.5f + az * 0.5f; g_zacc = zacc;
                    (void)ax; (void)ay;
                    vx = nvx; vy = nvy; vz = nvz;
                }
            }
            if (moved && (dt == 0 || dt > 0.004f)) { px = p[0]; py = p[1]; pz = p[2]; q0 = q; have = true; }
            else if (!moved && dt >= 0.25f) { q0 = q; g_speed = 0; }
        } else { have = false; g_speed = 0; g_zacc = 0; }
    }
    bool rec_in_car = g_player && g_in_veh && t - g_player_seen < 500;
    // automatic background recording: starts by itself while you drive normally, stops after 3 minutes of driving
    static bool auto_done; static int auto_samples;
    if (C.auto_rec && !auto_done && !g_rec && rec_in_car && g_speed > 2) { rec_start(); if (g_rec) { g_rec = 2; auto_samples = 0; } }
    if (g_rec == 2) {
        if (rec_in_car && t - g_rec_last >= 200) { float p2[3] = {0}; if (G->get_player_pos) G->get_player_pos(p2); g_rec_last = t; rec_sample(t, p2, g_speed); auto_samples++; }
        int pct = auto_samples * 100 / 900; char line[96];
        snprintf(line, sizeof line, L("MTVI tự ghi dữ liệu xe: %d%%", "MTVI recording vehicle data: %d%%"), pct > 100 ? 100 : pct);
        text(40, CANVAS_H - 60, line, 0x80C8FFFF);
        if (auto_samples >= 900) { rec_stop(); auto_done = true; G->notify("MTVI", L("Đã ghi xong dữ liệu xe", "Vehicle data recorded"), L("Nhắn Claude để phân tích", "Tell Claude to analyse it")); }
    }
    if (g_rec == 1 && rec_in_car && t - g_rec_last >= 100) { float p2[3] = {0}; if (G->get_player_pos) G->get_player_pos(p2); g_rec_last = t; rec_sample(t, p2, g_speed); }
    if (g_rec == 1) {
        u64 el = (t - g_rec_t0) / 1000;
        static const char *STEP_VI[] = {"Đứng yên, không đạp gì", "Tăng tốc thẳng, đạp hết ga", "Phanh gấp đến khi dừng",
            "Chạy ~40 km/h, đánh lái lượn trái phải (zigzag)", "Vào cua gắt cho xe trượt / bốc đầu bánh", "Chạy qua lề đường, ổ gà, đường xấu"};
        static const char *STEP_EN[] = {"Stand still, no pedals", "Accelerate straight, full throttle", "Brake hard to a stop",
            "~40 km/h, weave left and right", "Hard corner, make it slide", "Drive over kerbs, potholes, rough road"};
        const char **STEP = C.lang ? STEP_EN : STEP_VI;
        int k = el < 10 ? 0 : el < 25 ? 1 : el < 32 ? 2 : el < 45 ? 3 : el < 55 ? 4 : 5;
        char line[200]; snprintf(line, sizeof line, L("MTVI ĐANG GHI DỮ LIỆU XE  %llus / 70s  -  %s  (%.0f km/h)", "MTVI RECORDING  %llus / 70s  -  %s  (%.0f km/h)"), el, STEP[k], g_speed * 3.6f);
        text(40, 120, line, 0xFF5050FF);
        if (!rec_in_car) text(40, 160, L("CHƯA LÊN XE / CHƯA NHẬN XE - chỉ ghi khi đang lái", "NOT IN A CAR - recording only while driving"), 0xFFD040FF);
        if (el >= 70) { rec_stop(); G->notify("MTVI", L("Ghi xong", "Recording done"), "mt6_probe_*.bin"); }
    }
    if (g_wz_msg == 1) { g_wz_msg = -1; G->notify("MTVI", L("Thiết lập vô lăng xong", "Wheel setup done"), L("Đã lưu trục, pedal và lẫy", "Axes, pedals and paddles saved")); }
    if (g_wz_msg == 2) { static u64 shown; if (!shown) shown = t; if (t - shown > 15000) { g_wz_msg = -1;
        G->notify("MTVI", L("Chưa thiết lập vô lăng", "Wheel not set up"), L("F8 > Plugins > MTVI > Điều khiển > Vô lăng & pedal > Thiết lập", "F8 > Plugins > MTVI > Controls > Wheel & pedals > Wheel setup")); } }
    { // auto look-back while reversing
        // 0.9.39: like GTA V - keep reversing a moment and the camera swings round. No longer needs the gearbox to read R
        // (with the pedals in the THROTTLE channel the shown gear can lag): the car's own velocity along its nose decides.
        // On after ~0.6 s rolling backwards faster than ~3 km/h, off when it stops reversing or the gas is pressed.
        static u64 back_t; static int lb_prev; int lb = 0; float vf = 0; bool fresh = false;
        if (C.enabled && C.auto_lookback && g_player && t - g_player_seen < 500 && g_in_veh) {
            Phys ph; AcquireSRWLockShared(&g_dtlock); ph = g_phys; ReleaseSRWLockShared(&g_dtlock);
            vf = ph.vel[0] * ph.fwd[0] + ph.vel[1] * ph.fwd[1] + ph.vel[2] * ph.fwd[2]; fresh = t - ph.t < 500;
            bool back = fresh && (vf < -0.8f || (lb_prev && vf < -0.3f)) && (g_src == SRC_WHEEL ? g_dthr : g_pad_thr) < 0.05f;
            if (back) { if (!back_t) back_t = t; if (t - back_t >= 600 || lb_prev) lb = 1; } else back_t = 0;
        } else back_t = 0;
        if (lb != lb_prev) mlog("lookback: %s (speed along the nose %.2f m/s, gear %d, src %d)", lb ? "ON - camera looks back" : "off", vf, g_show_gear, g_src);
        lb_prev = lb; g_lookback = lb;
    }
    static int shown_src = -1;
    if (C.auto_src && C.enabled && g_src != shown_src) { if (shown_src >= 0 && C.src_notify) G->notify("MTVI", L("Đang dùng", "Now using"), SRC_NAME[g_src]); shown_src = g_src; }
    int W = CANVAS_W, H = CANVAS_H; // Menyoo's overlay canvas
    g_driving_now = C.enabled && g_player && g_in_veh && t - g_player_seen < 500 && g_struct_ctl; bool driving_now = C.enabled && g_player && g_in_veh && t - g_player_seen < 500 && g_struct_ctl; // 0.9.41: seated (control object found), not walking up to the car
    if (C.hud && driving_now) {
        bool dh = dash_shown(); // the speedometer already shows gear, speed and revs
        char gs[8]; int g = shown_gear();
        if (g < 0) strcpy(gs, "R"); else if (g == 0) strcpy(gs, "N"); else snprintf(gs, sizeof gs, "%d", g);
        bool top = g_show_share > C.rpm_red;
        if (C.hud_gear && !dh) text((int)(C.gear_x * W), (int)(C.gear_y * H), gs, t - g_refused_at < 700 ? 0xFF4040FF : top ? 0xFFB030FF : 0xFFFFFFFF);
        if (C.hud_mode && !dh) {
            char m[64]; snprintf(m, sizeof m, "%s%s", C.mode == MODE_MANUAL ? "S" : C.mode == MODE_AUTO ? "A" : "G", g_in.clutch > 0.1f && C.mode != MODE_GAME ? " C" : "");
            text((int)(C.mode_x * W), (int)(C.mode_y * H), m, 0x3CC8FFFF);
        }
        { // dashboard indicators (like MT): ABS / TCS / launch control / cruise control / limiter / H-shifter neutral
            int ix = (int)(C.ind_x * W), iy = (int)(C.ind_y * H); char b[48]; if (!C.hud_ind) ix = -100000;
            if (C.abs_on) { text(ix, iy, "ABS", g_abs_act ? 0xFFA000FF : 0x808080A0); } ix += 70;
            if (C.tcs_on || C.lc_on) { text(ix, iy, "TCS", g_tcs_act ? 0xFFA000FF : 0x808080A0); } ix += 70;
            if (C.lc_on && g_lc_state >= 1) { text(ix, iy, "LC", g_lc_state == 2 ? 0xFF8000FF : 0xFFFF00FF); } ix += 50;
            if (g_cc_act) { snprintf(b, sizeof b, "CC %.0f", g_cc_speed * 3.6f); text(ix, iy, b, 0x40E060FF); } ix += 110;
            if (C.sl_on) { snprintf(b, sizeof b, "LIM %.0f", C.sl_speed); text(ix, iy, b, g_sl_act ? 0xFFA000FF : 0x808080A0); }
            if (C.hshifter && C.mode == MODE_MANUAL && g_h_req == -2) text((int)(C.gear_x * W) - 40, (int)(C.gear_y * H) - 50, "N", 0xFFFFFFFF);
            else if (rev_sel() && C.mode != MODE_GAME && g_sel == 0) text((int)(C.gear_x * W) - 40, (int)(C.gear_y * H) - 50, "N", 0xFFFFFFFF);
            else if (rev_sel() && C.mode != MODE_GAME && g_sel == -1) text((int)(C.gear_x * W) - 40, (int)(C.gear_y * H) - 50, "R", 0xFFFFFFFF);
        }
        if (C.hud_speed && !dh) {
            char sp[32]; float v = C.hud_speed == 2 ? g_speed * 2.23694f : g_speed * 3.6f;
            snprintf(sp, sizeof sp, "%3.0f %s", v, C.hud_speed == 2 ? "mph" : "km/h");
            text((int)(C.spd_x * W), (int)(C.spd_y * H), sp, 0xFFFFFFFF);
        }
        if (C.hud_rpm && !dh && G->draw_overlay_rect) {
            int x = (int)(C.rpm_x * W), y = (int)(C.rpm_y * H), w = (int)(C.rpm_w * W), h = (int)(C.rpm_h * H); if (h < 4) h = 4;
            float sh = g_show_share; if (sh > 1) sh = 1; if (sh < 0) sh = 0;
            safe_rect(x, y, w, h, 0x00000090);
            safe_rect(x, y, (int)(w * sh), h, sh > C.rpm_red ? 0xFF4040E0 : 0xFFFFFFE0);
            safe_rect(x + (int)(w * C.rpm_red), y, 2, h, 0xFF4040FF);
        }
    }
    // wizard panel (with live bars), like MT's wheel setup
    if (g_wz) {
        static const char *WZ_VI[] = {"", "Để vô lăng ở GIỮA, nhả hết pedal...", "Xoay vô lăng HẾT bên TRÁI, rồi HẾT bên PHẢI, rồi trả về GIỮA",
            "Đạp HẾT chân GA rồi nhả ra", "Đạp HẾT chân PHANH rồi nhả ra", "Đạp HẾT chân CÔN rồi nhả ra (không có côn: bấm 1 nút trên vô lăng)",
            "Bóp lẫy LÊN số (lẫy phải)", "Bóp lẫy XUỐNG số (lẫy trái)", "Đang lưu..."};
        static const char *WZ_EN[] = {"", "Keep the wheel CENTRED, release all pedals...", "Turn the wheel fully LEFT, then fully RIGHT, then back to CENTRE",
            "Press the THROTTLE fully, then release", "Press the BRAKE fully, then release", "Press the CLUTCH fully, then release (no clutch: press any wheel button)",
            "Pull the shift UP paddle (right)", "Pull the shift DOWN paddle (left)", "Saving..."};
        int st = g_wz; int x = W / 2 - 420, y = H / 5;
        if (G->draw_overlay_rect) safe_rect(x - 20, y - 20, 880, 230, 0x000000C0);
        char line[200]; if (g_wz_only) snprintf(line, sizeof line, "%s", L("THIẾT LẬP VÔ LĂNG MTVI", "MTVI WHEEL SETUP")); else snprintf(line, sizeof line, "%s  (%d/7)", L("THIẾT LẬP VÔ LĂNG MTVI", "MTVI WHEEL SETUP"), st > 7 ? 7 : st);
        text(x, y, line, 0x3CC8FFFF); y += 40;
        text(x, y, C.lang ? WZ_EN[st] : WZ_VI[st], 0xFFFFFFFF); y += 40;
        u64 el = t - g_wz_t0; if (st >= WZ_STEER && st <= WZ_DOWN) { snprintf(line, sizeof line, L("Tự bỏ qua sau %d giây", "Skipped in %d s"), (int)((40000 - (el > 40000 ? 40000 : el)) / 1000)); text(x, y, line, 0xA0A0A0FF); }
        y += 40;
        if (G->draw_overlay_rect) {
            const char *nm[4] = {L("Lái", "Steer"), L("Ga", "Thr"), L("Phanh", "Brk"), L("Côn", "Clu")};
            float v[4] = {wheel_deg() / (C.wheel_range * 0.5f), pedal_n(0), pedal_n(1), pedal_n(2)};
            if (st >= WZ_THR && st <= WZ_CLU) { // live: how far the pedal being set up moves (any axis)
                float mv = 0; for (int i = 0; i < 32; i++) if (i / 8 < g_ndev && g_dev[i / 8].wheel && i != C.ax_steer) { float f = labs(axis_raw(i) - wz_rest[i]) / 65535.0f; if (f > mv) mv = f; }
                v[st - WZ_THR + 1] = mv;
            }
            if (st == WZ_STEER && wz_cand >= 0) v[0] = (axis_raw(wz_cand) - wz_rest[wz_cand]) / 32767.0f;
            for (int i = 0; i < 4; i++) {
                int bx = x + i * 210; text(bx, y, nm[i], 0xFFFFFFFF);
                safe_rect(bx, y + 34, 180, 14, 0x404040FF);
                if (i == 0) { int c = bx + 90, w = (int)(v[0] * 90); safe_rect(w >= 0 ? c : c + w, y + 34, abs(w) + 2, 14, 0x3CC8FFFF); }
                else safe_rect(bx, y + 34, (int)(v[i] * 180), 14, i == 1 ? 0x40E060FF : i == 2 ? 0xFF4040FF : 0x4080FFFF);
            }
        }
    }
    if (g_capture >= 0) { // binding box, like MT's "press a button" prompt
        static const char *how_vi[3] = {"Bấm PHÍM muốn gán", "Bấm NÚT trên VÔ LĂNG muốn gán", "Bấm NÚT trên TAY CẦM muốn gán"};
        static const char *how_en[3] = {"Press the KEY to assign", "Press the WHEEL BUTTON to assign", "Press the CONTROLLER BUTTON to assign"};
        int x = W / 2 - 380, y = H / 4; char line[200];
        if (G->draw_overlay_rect) safe_rect(x - 20, y - 20, 800, 160, 0x000000C0);
        int cc = g_capture_cls == CL_GAME ? CL_WHEEL : g_capture_cls;
        snprintf(line, sizeof line, "%s: %s", L("GÁN NÚT", "ASSIGN"), g_capture_cls == CL_GAME ? (C.lang ? GA_EN[g_capture] : GA_VI[g_capture]) : BIND_KEYS[g_capture]); text(x, y, line, 0x3CC8FFFF); y += 40;
        text(x, y, C.lang ? how_en[cc] : how_vi[cc], 0xFFFFFFFF); y += 40;
        u64 left = g_capture_until > t ? (g_capture_until - t) / 1000 + 1 : 0;
        snprintf(line, sizeof line, L("Còn %llu giây", "%llu s left"), left); text(x, y, line, 0xA0A0A0FF);
    }
    // wheel + pedals display (like MT's HUD wheel)
    if (C.hud && C.hud_wheel && G->draw_overlay_rect && g_ndev && !g_wz && (C.probe || (driving_now && g_src == SRC_WHEEL))) {
        if (C.hud_ped) { // pedals first: they must never lose out to the wheel
            float pv[3] = {pedal_n(0), pedal_n(1), pedal_n(2)}; u32 pc[3] = {0x40E060FF, 0xFF4040FF, 0x4080FFFF};
            float k = C.ped_size / 100.0f; if (k < 0.3f) k = 0.3f; int bw = (int)(14 * k + 0.5f), bh = (int)(90 * k + 0.5f), gap = (int)(22 * k + 0.5f);
            int px = (int)(C.ped_x * W), py = (int)(C.ped_y * H);
            for (int i = 0; i < 3; i++) { int bx = px + i * gap, h = (int)(pv[i] * bh);
                safe_rect(bx, py, bw, bh, 0x30303090); safe_rect(bx, py + bh - h, bw, h, pc[i]); }
        }
        { // filled steering wheel (vanh, 3 chau, lo giua), turned by the real rim angle; ~140-190 rectangles
            int R = (int)(C.wheel_size * 0.5f + 0.5f); if (R < 12) R = 12; if (R > 90) R = 90;
            int cx = (int)(C.wheel_x * W) + R, cy = (int)(C.wheel_y * H) + R;
            float dg = wheel_deg(); wheel_icon_build(dg, R, C.wheel_mark);
            for (int i = 0; i < g_nwruns; i++) safe_rect(cx + g_wruns[i].x, cy + g_wruns[i].y, g_wruns[i].w, g_wr_h, g_wruns[i].c);
            if (C.wheel_mark) { float a = dg * 3.14159265f / 180.0f, rm = R * 0.90f; int ms = R / 6 < 4 ? 4 : R / 6;
                safe_rect(cx + (int)lroundf(sinf(a) * rm) - ms / 2, cy - (int)lroundf(cosf(a) * rm) - ms / 2, ms, ms, 0xFF8C1AFF); }
            if (C.wheel_degs) { char deg[16]; snprintf(deg, sizeof deg, "%d", (int)lroundf(dg)); text(cx - 14, cy + R + 6, deg, 0xFFFFFFFF); }
        }
    }
    if (C.probe) {
        char line[256]; int y = H / 6; const int X0 = W * 52 / 100;
        snprintf(line, sizeof line, "MTVI: %d thiết bị | hook %s | xe %s | đang dùng %s", g_ndev, g_hook_err ? "LỖI" : "OK",
                 g_player ? "đã nhận" : "chưa", SRC_NAME[g_src]);
        text(X0, y, line, 0xFFFFFFFF); y += 28;
        for (int d = 0; d < g_ndev; d++) {
            char nm[128]; WideCharToMultiByte(CP_UTF8, 0, g_dev[d].name, -1, nm, sizeof nm, NULL, NULL);
            int n = snprintf(line, sizeof line, "TB%d %s (%s):", d, nm, g_dev[d].wheel ? "vô lăng" : "tay cầm");
            for (int a = 0; a < 8; a++) n += snprintf(line + n, sizeof line - n, " [%d]%+.2f", d * 8 + a, axis_raw(d * 8 + a) / 32768.0f);
            text(X0, y, line, 0xFFFFFFFF); y += 28;
            n = snprintf(line, sizeof line, "   nút đang bấm:");
            for (int b = 0; b < 128; b++) if (g_dev[d].ok && (g_dev[d].st.rgbButtons[b] & 0x80)) n += snprintf(line + n, sizeof line - n, " %d", b + 1);
            text(X0, y, line, 0xFFFFFFFF); y += 28;
        }
        Input in = *(Input*)&g_in;
        snprintf(line, sizeof line, "lái %+.2f  ga %.2f  phanh %.2f  côn %.2f", in.steer, in.throttle, in.brake, in.clutch);
        text(X0, y, line, 0xFFFF60FF); y += 28;
        char b1[64], b2[64];
        snprintf(line, sizeof line, "%s: %s / %s", L("Lên số", "Up"), bind_name(C.bind[CL_KEY][B_UP], b1, sizeof b1), bind_name(C.bind[CL_WHEEL][B_UP], b2, sizeof b2));
        text(X0, y, line, 0xFFFFFFFF);
    }
    static u64 last_log;
    static u64 last_log2;
    { static u64 lc; if (C.log && t - lc > 1000) { lc = t;
        mlog("chan: on %d active %d ctl %p sign %d | reads %ld/%ld/%ld over %ld/%ld/%ld | steer game %.3f -> %.3f (pad %.3f) | thr %.2f -> %.2f | brk %.2f -> %.2f | ped %d dir %d pedals %.2f/%.2f",
             g_chan_on, chan_active(), g_pctl, g_pctl_sign, g_ch_calls[0], g_ch_calls[1], g_ch_calls[2], g_ch_over[0], g_ch_over[1], g_ch_over[2],
             g_ch_orig[0], g_ch_out[0], g_pad_sent, g_ch_orig[1], g_ch_out[1], g_ch_orig[2], g_ch_out[2], g_chan_ped, g_pdir, g_dthr, g_dbrk);
        { static u64 lr; if (t - lr > 10000) { lr = t; char b[512]; int n = 0;
            for (int e = 0; e < 8 && g_rets[e]; e++) n += snprintf(b + n, sizeof b - n, " %llx:%ld", g_rets[e] - g_base, g_retn[e]);
            mlog("chan: steering readers of the player's car:%s", n ? b : " none");
            n = 0; for (int e = 0; e < 8 && g_scr[e]; e++) n += snprintf(b + n, sizeof b - n, " %llx:%ld", g_scr[e] - g_base, g_scn[e]);
            mlog("chan: scaled-steering users of the player's car:%s", n ? b : " none"); } }
        for (int k = 0; k < 3; k++) { g_ch_calls[k] = 0; g_ch_over[k] = 0; } } }
    if (C.log && g_player && g_in_veh && t - last_log2 > 1000) { last_log2 = t; Phys ph = g_phys;
        mlog("steer: wheel %.3f speed %.1f red %.2f game_in %.3f game_out %.3f tyre %.3f/%.3f rad, front L %.2f (%d) road %.0f sat %.0f surface %08x",
             g_direct_cmd, g_car_speed, steer_red(g_car_speed), g_steer_in_game, g_steer_out_game, ph.steer_l, ph.steer_r, g_front_l, g_front_n, g_det_dbg, g_sat_dbg, g_mat_dbg); }
    if (C.log && g_player && t - last_log > 500) { last_log = t;
        mlog("gear %d rpm %.0f share %.2f mode %d held %d clutch %.2f thr(pedal) %.2f", g_show_gear, g_show_rpm, g_show_share, C.mode, g_held, g_in.clutch, g_in.throttle); }
}

static void solo_attach(HMODULE me), solo_detach(void);
BOOL WINAPI DllMain(HINSTANCE h, DWORD r, LPVOID p) { if (r == DLL_PROCESS_ATTACH) solo_attach(h); if (r == DLL_PROCESS_DETACH) { ffb_release(); if (!p) solo_detach(); } return TRUE; }
__declspec(dllexport) void menyoo_plugin_shutdown(void) {
    // The DLL is pinned: hooks stay in place but pass through when disabled.
    C.enabled = 0; g_player = 0; g_cab_live = 0; g_cab_rec = 0; ffb_release();
    mlog("MTVI shut down (disabled; DLL stays loaded)");
}

// =====================================================================================================================
// 0.9.57: MT6 as a Kerosene addon (Kerosene + ViceHook instead of Menyoo). The same DLL, renamed MT6.asi and put next
// to Kerosene.asi in VODKA\mods, is found by Kerosene's addon scan. A small table with Menyoo's shape forwards MT6's
// calls to Kerosene's addon API (menu, notifications) and to ViceHook (natives, overlay drawing), so the rest of MT6
// runs unchanged. Only one MT6 runs per game process (a named mutex): Menyoo's copy or this one, whichever starts first.
// Kerosene addon API: include/kerosene_addon.h, MIT (ACDevkit/Kerosene, by NaVAWU). ViceHook SDK: MIT (0x000NULL).
// =====================================================================================================================
#include "kerosene_addon.h"

static HANDLE g_claim; static char g_claim_host[16];
static bool mt6_claim(const char *host) {
    if (g_claim) return strcmp(g_claim_host, host) == 0;
    char n[64]; snprintf(n, sizeof n, "Local\\MT6_one_per_game_%lu", GetCurrentProcessId());
    HANDLE h = CreateMutexA(NULL, FALSE, n);
    if (!h) return true;
    if (GetLastError() == ERROR_ALREADY_EXISTS) { CloseHandle(h); return false; }
    g_claim = h; strncpy(g_claim_host, host, sizeof g_claim_host - 1); return true;
}

static const KeroseneApiV1 *K;
static DWORD g_fiber_tid;
// ViceHook exports, looked up by name (no import library needed)
static void (*vh_nativeInit)(u64); static void (*vh_nativePush64)(u64); static u64 *(*vh_nativeCall)(void);
static void (*vh_drawRect)(float, float, float, float, u32); static void (*vh_drawText)(const char*, float, float, float, u32, int);
static void *(*vh_getGameBase)(void); static int (*vh_nativeExists)(u64); // BOOL
static bool vh_load(void) {
    HMODULE m = GetModuleHandleA("ViceHook.dll"); if (!m) return false;
    vh_nativeInit = (void*)GetProcAddress(m, "nativeInit"); vh_nativePush64 = (void*)GetProcAddress(m, "nativePush64");
    vh_nativeCall = (void*)GetProcAddress(m, "nativeCall"); vh_drawRect = (void*)GetProcAddress(m, "drawRect");
    vh_drawText = (void*)GetProcAddress(m, "drawText"); vh_getGameBase = (void*)GetProcAddress(m, "getGameBase"); vh_nativeExists = (void*)GetProcAddress(m, "nativeExists");
    return vh_nativeInit && vh_nativePush64 && vh_nativeCall && vh_getGameBase;
}
typedef struct { u64 a, b; } Ent;
static u64 *nat(u64 id, int n, const u64 *cells) { vh_nativeInit(id); for (int i = 0; i < n; i++) vh_nativePush64(cells[i]); return vh_nativeCall(); }
static Ent n_player_ped(void) { u64 *r = nat(0x6471F11FF69D8A77ull, 0, NULL); Ent e = {0, 0}; if (r) { e.a = r[0]; e.b = r[1]; } return e; }
static bool n_exists(Ent e) { if (!e.a && !e.b) return false; u64 c[2] = {e.a, e.b}; u64 *r = nat(0xD1F0E9882BD42914ull, 2, c); return r && (u32)r[0]; }
static bool n_in_any_vehicle(Ent p) { u64 c[5] = {p.a, p.b, 0, 0, 0}; u64 *r = nat(0xE2DA35F466854298ull, 5, c); return r && (u32)r[0]; }
static Ent n_vehicle_using(Ent p) { u64 c[3] = {p.a, p.b, 0}; u64 *r = nat(0xE5D157829F6B52FEull, 3, c); Ent e = {0, 0}; if (r) { e.a = r[0]; e.b = r[1]; } return e; }
static bool n_coords(Ent e, float *o) { u64 c[3] = {e.a, e.b, 0}; u64 *r = nat(0x6C660BB25792A0F9ull, 3, c); if (!r) return false;
    memcpy(o, &r[0], 8); memcpy(o + 2, &r[1], 4); return isfinite(o[0]) && isfinite(o[1]) && isfinite(o[2]); }

// CVehicle* from the 16-byte reference: the game's own resolver (Kerosene's vehmods.cpp: 0x00D35050, build 1794606036)
#define KR_GAME_STAMP 1794606036u
#define KR_VEH_RESOLVE 0x00D35050ull
static int g_kres_ok; // 0 unchecked, 1 usable, -1 not this build
static void *g_kjb[5]; static volatile LONG g_kguard; static volatile DWORD g_kguard_tid;
static LONG CALLBACK kguard_veh(EXCEPTION_POINTERS *e) {
    if (g_kguard && GetCurrentThreadId() == g_kguard_tid && e->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION) { g_kguard = 0; __builtin_longjmp(g_kjb, 1); }
    return EXCEPTION_CONTINUE_SEARCH;
}
static __attribute__((noinline)) u64 k_resolve(u64 base, Ent v) {
    static u64 guid[2] __attribute__((aligned(16))); guid[0] = v.a; guid[1] = v.b;
    volatile u64 r = 0;
    if (__builtin_setjmp(g_kjb) == 0) {
        g_kguard_tid = GetCurrentThreadId(); g_kguard = 1;
        r = ((u64 (*)(const void*))(base + KR_VEH_RESOLVE))(guid);
        g_kguard = 0;
    } else { r = 0; static int n; if (n++ < 5) mlog("kerosene: vehicle resolver faulted (skipped)"); }
    return r;
}
static bool k_check_build(u64 base) {
    u32 pe = 0, stamp = 0; u8 code[8];
    if (!base || !ReadProcessMemory(GetCurrentProcess(), (void*)(base + 0x3C), &pe, 4, NULL) || pe < 0x40 || pe > 0x1000) return false;
    if (!ReadProcessMemory(GetCurrentProcess(), (void*)(base + pe + 8), &stamp, 4, NULL) || stamp != KR_GAME_STAMP) { mlog("kerosene: game build stamp %u, not 1.0.2.1 - no vehicle resolver", stamp); return false; }
    MEMORY_BASIC_INFORMATION mi;
    if (!VirtualQuery((void*)(base + KR_VEH_RESOLVE), &mi, sizeof mi) || mi.State != MEM_COMMIT || !(mi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))) return false;
    if (!ReadProcessMemory(GetCurrentProcess(), (void*)(base + KR_VEH_RESOLVE), code, 8, NULL)) return false;
    AddVectoredExceptionHandler(1, kguard_veh);
    return true;
}


// ---- 0.9.78: the steering wheel in the cabin turns 1:1 with the real rim. Method and pose-learning from Wheel Bridge
// (CabinWheel.h / PoseProbe.h, maruyamajin, GPL-3.0-or-later, used with his OK), which follows ViceHook's pose.cpp (MIT, Ethan Aldrich).
// Every frame the game fetches each bone's local rotation with one call (game+0x4da5991 -> game+0x4da5a80). That call goes
// through here; only the steering-wheel bone of the player's car is changed. The bone record belongs to the car model, so
// another car of the same model close by turns its wheel too.
#define POSE_CALL 0x4da5991ull
#define POSE_FN   0x4da5a80ull
typedef struct { double x, y, z, w; } Quat;
static Quat q_mul(Quat a, Quat b) { Quat r = {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z}; return r; }
static Quat q_norm(Quat q) { double n = sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w); if (!(n > 1e-9)) { Quat i = {0, 0, 0, 1}; return i; } q.x /= n; q.y /= n; q.z /= n; q.w /= n; return q; }
typedef struct { u64 rec; Quat rest; double ax, ay, az; int seen; bool have_rest, ready; u64 used; } CabinLearn;
static CabinLearn g_cl[16]; static CabinLearn *volatile g_cab; static volatile LONG g_cab_lock;
static volatile float g_cab_deg; static volatile int g_cab_hold; static volatile LONG g_cab_seen, g_cab_set; // hold: 0 centred, +1/-1 held to that side, 2 neither
typedef void (*PoseFn)(float *, const void *, const u16 *, const float *);
static PoseFn volatile g_pose_next; static int g_pose_hook;   // 0 not tried, 1 in, -1 no
static void cabin_learn(CabinLearn *l, Quat g, int hold) {
    g = q_norm(g);
    Quat c = {-l->rest.x, -l->rest.y, -l->rest.z, l->rest.w}, d = q_mul(c, g); if (d.w < 0) { d.x = -d.x; d.y = -d.y; d.z = -d.z; d.w = -d.w; }
    double s = sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
    if (hold == 0 && !l->have_rest) { // straight ahead: the wheel's pose at rest, from 20 steady readings
        if (!l->seen || s > 0.0087) { l->rest = g; l->seen = 1; return; }
        if (++l->seen >= 20) l->have_rest = true; return; }
    if ((hold != 1 && hold != -1) || !l->have_rest || l->ready || s < 0.035) return;   // under 4 degrees: the game has not turned it yet
    double k = hold / s; l->ax = d.x * k; l->ay = d.y * k; l->az = d.z * k; l->ready = true;
}
static void my_pose(float *out, const void *data, const u16 *places, const float *record) {
    g_pose_next(out, data, places, record);
    if (!record || (u64)(uintptr_t)record != g_cab_rec) return;
    CabinLearn *l = g_cab; if (!l || !g_cab_live) return;
    InterlockedIncrement(&g_cab_seen);
    if (!l->ready) { if (!InterlockedExchange(&g_cab_lock, 1)) { Quat q = {out[0], out[1], out[2], out[3]}; if (isfinite(q.x + q.y + q.z + q.w)) cabin_learn(l, q, g_cab_hold); InterlockedExchange(&g_cab_lock, 0); } if (!l->ready) return; }
    double h = g_cab_deg * 3.14159265358979 / 360.0, s = sin(h); Quat a = {l->ax * s, l->ay * s, l->az * s, cos(h)}, q = q_mul(l->rest, a);
    out[0] = (float)q.x; out[1] = (float)q.y; out[2] = (float)q.z; out[3] = (float)q.w; InterlockedIncrement(&g_cab_set);
}
static bool pose_hook(u64 base) {
    if (g_pose_hook) return g_pose_hook > 0; g_pose_hook = -1;
    static const u8 SIG[14] = {0x41,0x0F,0xB7,0x40,0x02,0xC5,0xE1,0x76,0xDB,0x25,0xFF,0x7F,0x00,0x00}, PRE[8] = {0x4D,0x89,0xE9,0x41,0x89,0xC6,0xC5,0xF8};
    u64 call = base + POSE_CALL; u8 b[5], sg[14], pr[8];
    if (!G->safe_read(call, b, 5) || b[0] != 0xE8 || !G->safe_read(base + POSE_FN, sg, 14) || memcmp(sg, SIG, 14) || !G->safe_read(call - 9, pr, 8) || memcmp(pr, PRE, 8)) { mlog("cabin wheel: the pose code is not where it was in 1.0.2.1 - off"); return false; }
    i32 rel; memcpy(&rel, b + 1, 4); u64 tgt = call + 5 + (i64)rel; g_pose_next = (PoseFn)(uintptr_t)tgt; // the game's own, or ViceHook's bone poses if they came first
    u8 *p = near_page(call); if (!p) { mlog("cabin wheel: no memory near the game - off"); return false; }
    static const u8 J[6] = {0xFF,0x25,0,0,0,0}; int n = emit(p, 0, J, 6); emit64(p, n, (u64)(uintptr_t)my_pose);
    DWORD old; VirtualProtect(p, 4096, PAGE_EXECUTE_READ, &old); FlushInstructionCache(GetCurrentProcess(), p, 4096);
    i64 r2 = (i64)(uintptr_t)p - (i64)(call + 5); if (r2 > INT32_MAX || r2 < INT32_MIN) { mlog("cabin wheel: stub too far - off"); return false; }
    if (!VirtualProtect((void*)(uintptr_t)call, 5, PAGE_EXECUTE_READWRITE, &old)) return false;
    // four bytes inside one aligned 8-byte word: a thread in there sees the old call or the new one, never half of each
    u64 at = call + 1, w = at & ~7ull; int off = (int)(at - w); bool ok = false;
    if (off <= 4) { LONG64 was = *(volatile LONG64*)(uintptr_t)w, now = was; i32 r32 = (i32)r2; memcpy((u8*)&now + off, &r32, 4); ok = InterlockedCompareExchange64((volatile LONG64*)(uintptr_t)w, now, was) == was; }
    VirtualProtect((void*)(uintptr_t)call, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), (void*)(uintptr_t)call, 5);
    if (!ok) { mlog("cabin wheel: could not place the hook - off"); return false; }
    g_pose_hook = 1; mlog("cabin wheel: pose call hooked%s", tgt == base + POSE_FN ? "" : " (after another mod's)"); return true;
}
static bool n_has(u64 id) { return !vh_nativeExists || vh_nativeExists(id); }
static bool nat_vec(const u64 *r, float *o) { if (!r) return false; memcpy(o, r, 12); return isfinite(o[0]) && isfinite(o[1]) && isfinite(o[2]); }
static bool bone_local(Ent v, int i, float *l) {
    u64 c[3] = {v.a, v.b, (u64)i}; float w[4] = {0}; if (!nat_vec(nat(0xCB97E35A7D305AF1ull, 3, c), w)) return false; w[3] = 0;
    u64 c2[4] = {v.a, v.b, 0, 0}; memcpy(&c2[2], w, 16); return nat_vec(nat(0xD3651963B68394E5ull, 4, c2), l); }
static u32 joaat_(const char *s) { u32 h = 0; for (; *s; s++) { h += (u8)*s; h += h << 10; h ^= h >> 6; } h += h << 3; h ^= h >> 11; h += h << 15; return h; }
// the car's skeleton (virtual at vtable +0xA8): its parts' bone records, 0x50 bytes each
static __attribute__((noinline)) u64 skel_of(u64 ent) {
    volatile u64 r = 0; u64 vt = 0, fn = 0; if (!G->safe_read(ent, (u8*)&vt, 8) || !ptr_ok(vt) || !G->safe_read(vt + 0xA8, (u8*)&fn, 8)) return 0;
    if (fn < g_base || fn > g_base + 0x5f41000) return 0;
    if (__builtin_setjmp(g_kjb) == 0) { g_kguard_tid = GetCurrentThreadId(); g_kguard = 1; r = ((u64 (*)(u64))(uintptr_t)fn)(ent); g_kguard = 0; } else { r = 0; mlog("cabin wheel: skeleton call faulted (skipped)"); }
    return r; }
static u64 cabin_record(Ent v, u64 ent) {
    u64 sk = skel_of(ent); int parts = 0; if (!ptr_ok(sk) || !G->safe_read(sk + 0x14, (u8*)&parts, 4) || parts < 1) { mlog("cabin wheel: no skeleton for this car"); return 0; }
    if (parts > 8) parts = 8; u64 at[8]; int cnt[8], np = 0, bones = 0;
    for (int p = 0; p < parts; p++) { u64 q = 0, rec = 0; u16 n = 0; if (!G->safe_read(sk + 0x18 + p * 8, (u8*)&q, 8) || !ptr_ok(q) || !G->safe_read(q + 0x6C, (u8*)&n, 2) || !G->safe_read(q + 0x28, (u8*)&rec, 8)) return 0;
        if (n && ptr_ok(rec)) { at[np] = rec; cnt[np++] = n; bones += n; } }
    int idx = -1; const char *how = "by name"; static const char *NM[3] = {"steeringwheel", "steering_wheel", "steer_wheel"};
    if (n_has(0x3893EDB145357016ull)) for (int k = 0; k < 3 && idx < 0; k++) { u64 c[3] = {v.a, v.b, joaat_(NM[k])}; u64 *r = nat(0x3893EDB145357016ull, 3, c); if (r) idx = (int)(i32)(u32)r[0]; }
    float l[4] = {0}; bool loc = n_has(0xCB97E35A7D305AF1ull) && n_has(0xD3651963B68394E5ull);
    if (idx < 0 && loc) { float best = 0.18f; how = "by its place"; // just ahead of and below the driver's eyes
        for (int i = 0; i < bones && i < 1000; i++) if (bone_local(v, i, l)) { float dx = l[0] + 0.35f, dy = l[1] - 0.30f, dz = l[2] - 0.55f, d = sqrtf(dx * dx + dy * dy + dz * dz); if (d < best) { best = d; idx = i; } } }
    if (idx < 0 || idx >= bones) { mlog("cabin wheel: no steering-wheel bone in this car (%d bones)", bones); return 0; }
    if (!loc || !bone_local(v, idx, l)) l[0] = l[1] = l[2] = 0;
    int i = idx; for (int p = 0; p < np; p++) { if (i < cnt[p]) { mlog("cabin wheel: bone %d of %d (%s) at %.2f %.2f %.2f", idx, bones, how, l[0], l[1], l[2]); return at[p] + (u64)i * 0x50; } i -= cnt[p]; }
    return 0; }
#include "mtvi_feat.h"
static bool hd_owns(void); static void hd_tick(bool in, Ent v), hd_off(void);
static void cabin_tick(bool in, Ent v, u64 ent) { // script fiber, every frame
    static u64 car, since, rain_t, rep; u64 t = now_ms();
    if (t - rain_t > 1000) { rain_t = t; if (n_has(0x3ECFDDB46CE4A0B3ull)) { u64 *r = nat(0x3ECFDDB46CE4A0B3ull, 0, NULL); float f = 0; if (r) memcpy(&f, r, 4); if (isfinite(f)) g_rain = clampf(f, 0, 1); } }
    { static u64 kc, ks; if (!in || !ptr_ok(ent)) kc = 0; else if (ent != kc) { kc = ent; ks = t; } else if (ks && t - ks > 600) { ks = 0; car_enter(v); } } // 0.9.79
    if (hd_owns()) { g_cab_live = 0; g_cab_rec = 0; car = 0; return; } // 0.9.96: the driver animation turns the cabin wheel itself
    if (!in || !ptr_ok(ent) || !C.enabled || !C.cabin_wheel) { g_cab_live = 0; g_cab_rec = 0; car = 0; return; }
    if (ent != car) { car = ent; since = t; g_cab_live = 0; g_cab_rec = 0; return; }
    if (since && t - since > 1500) { since = 0; if (!C.cabin_wheel) { return; } // one look per car, once it has settled
        if (pose_hook((u64)vh_getGameBase())) { u64 rec = cabin_record(v, ent);
            if (rec) { CabinLearn *l = NULL, *old = &g_cl[0]; for (int i = 0; i < 16; i++) { if (g_cl[i].rec == rec) l = &g_cl[i]; if (g_cl[i].used < old->used) old = &g_cl[i]; }
                if (!l) { l = old; memset(l, 0, sizeof *l); l->rec = rec; }
                l->used = t; g_cab = l; g_cab_seen = g_cab_set = 0; MemoryBarrier(); g_cab_rec = rec; rep = t; } } }
    if (!g_cab_rec) return;
    float deg = wheel_deg(), half = C.wheel_range * 0.5f; int now = fabsf(deg) < 0.03f * half ? 0 : deg > 0.2f * half ? 1 : deg < -0.2f * half ? -1 : 2;
    static int st = 2; static u64 st_t; if (now != st) { st = now; st_t = t; }
    g_cab_hold = t - st_t > 400 ? st : 2;            // held there long enough for the game's own (slower) wheel to have followed
    g_cab_deg = deg; g_cab_live = g_src == SRC_WHEEL;
    if (t - rep > 10000) { rep = t; CabinLearn *l = g_cab; mlog("cabin wheel: %ld poses seen, %ld set, rim %.0f deg, %s", g_cab_seen, g_cab_set, deg, l->ready ? "learned" : l->have_rest ? "turn the wheel to one side for half a second" : "hold the wheel straight"); }
}

// state read on the script fiber every frame, served to MT6 from any thread
static Ent g_kv; static volatile u64 g_k_veh; static float g_k_pos[3]; static volatile u64 g_k_pos_t; static SRWLOCK g_k_lock = SRWLOCK_INIT;
static void k_update_state(void) {
    if (!vh_nativeCall) return;
    Ent p = n_player_ped(), cv = {0, 0}; u64 veh = 0; float pos[3];
    if (n_exists(p)) {
        if (n_in_any_vehicle(p)) {
            Ent v = n_vehicle_using(p);
            if (n_exists(v)) { cv = v;
                if (g_siren_req) { g_siren_req = 0; // 0.9.61: Kerosene's Police Siren = 4 parts every police preset shares; take them off
                    static const u32 SP[4] = {0x4FD248B1u, 0xE98F6CA0u, 0xECEABCD5u, 0x8B99F1D5u};
                    for (int i = 0; i < 4; i++) { u64 c[3] = {v.a, v.b, SP[i]}; nat(0xBAF45734DD937C4Eull, 3, c); }
                    mlog("siren: removed the 4 police siren parts from %llx:%llx", v.a, v.b);
                    G->notify("MTVI", L("Đã gỡ còi cảnh sát khỏi xe này", "Police siren removed from this car"), L("Bấm còi thử: không còn hú", "Try the horn: no siren"));
                }
                if (g_stall_req) { int rq = g_stall_req; g_stall_req = 0; // 0.9.66: SET_VEHICLE_ENGINE_ON(veh, on, instantly, disableAutoStart)
                    u64 c[5] = {v.a, v.b, rq >= 2 ? 1u : 0u, rq == 2 ? 0u : 1u, rq == 1 ? 1u : 0u}; nat(0x3465D18749B305EBull, 5, c); // 3 = on at once (fallback wake)
                    mlog("engine: %s", rq == 3 ? "ON (fallback wake)" : rq == 2 ? "ON (cranking)" : "OFF (stall)"); }
                u64 base = (u64)vh_getGameBase();
                if (!g_kres_ok) g_kres_ok = k_check_build(base) ? 1 : -1;
                if (g_kres_ok > 0) veh = k_resolve(base, v);
                static u64 logged; if (veh && veh != logged) { logged = veh; mlog("kerosene: player's car %llx (ref %llx:%llx)", veh, v.a, v.b); }
            }
        }
        if (n_coords(p, pos)) { AcquireSRWLockExclusive(&g_k_lock); memcpy(g_k_pos, pos, sizeof pos); g_k_pos_t = now_ms(); ReleaseSRWLockExclusive(&g_k_lock); }
    }
    if (g_siren_req && !veh) { static u64 t0; if (!t0) t0 = now_ms(); if (now_ms() - t0 > 3000) { g_siren_req = 0; t0 = 0; G->notify("MTVI", L("Hãy ngồi vào xe trước", "Get in the car first"), L("Rồi chọn lại Gỡ còi cảnh sát", "Then pick Remove police siren again")); } }
    cabin_tick(veh != 0, cv, veh); g_kv = cv;
    g_k_veh = ptr_ok(veh) ? veh : 0;
}

// notifications and log lines from other threads wait for the fiber
static struct { char s[256]; int log; } g_kq[16]; static int g_kq_n; static SRWLOCK g_kq_lock = SRWLOCK_INIT;
static void kq_push(const char *s, int log) { AcquireSRWLockExclusive(&g_kq_lock); if (g_kq_n < 16) { strncpy(g_kq[g_kq_n].s, s, 255); g_kq[g_kq_n].s[255] = 0; g_kq[g_kq_n].log = log; g_kq_n++; } ReleaseSRWLockExclusive(&g_kq_lock); }
static void kq_flush(void) {
    AcquireSRWLockExclusive(&g_kq_lock); int n = g_kq_n; static struct { char s[256]; int log; } q[16]; memcpy(q, g_kq, sizeof q); g_kq_n = 0; ReleaseSRWLockExclusive(&g_kq_lock);
    for (int i = 0; i < n; i++) { if (q[i].log) K->log(K->context, KEROSENE_LOG_INFO, q[i].s); else K->notify(K->context, q[i].s); }
}
static bool on_fiber(void) { return g_fiber_tid && GetCurrentThreadId() == g_fiber_tid; }

// ---- the Menyoo-shaped table ----
static void ks_log(u32 lv, const char *m) { (void)lv; (void)m; } // MT6 keeps its own mt6.log; ViceHook.log stays clean
static void ks_notify(const char *t, const char *sub, const char *msg) {
    if (!g_note) return; char b[256]; snprintf(b, sizeof b, "%s: %s%s%s", t ? t : "MTVI", sub ? sub : "", (msg && *msg) ? " - " : "", msg ? msg : "");
    if (on_fiber()) K->notify(K->context, b); else kq_push(b, 0);
}
static u64 ks_game_base(void) { return vh_getGameBase ? (u64)vh_getGameBase() : 0; }
static u64 ks_lookup_rva(const char *k) { (void)k; return 0; }
static bool ks_safe_read(u64 a, u8 *d, size_t n) { SIZE_T got = 0; return a >= 0x10000 && ReadProcessMemory(GetCurrentProcess(), (void*)a, d, n, &got) && got == n; }
static bool ks_safe_write(u64 a, const u8 *d, size_t n) { SIZE_T got = 0; return a >= 0x10000 && WriteProcessMemory(GetCurrentProcess(), (void*)a, d, n, &got) && got == n; }
static u64 ks_local_ped(void) { return 0; }
static u64 ks_current_vehicle(void) { return g_k_veh; }
static bool ks_get_player_pos(float *o) {
    AcquireSRWLockShared(&g_k_lock); bool ok = g_k_pos_t && now_ms() - g_k_pos_t < 500; if (ok) memcpy(o, g_k_pos, sizeof g_k_pos); ReleaseSRWLockShared(&g_k_lock); return ok; }

typedef struct { void *cb; uintptr_t user; } KThunk;
static KThunk g_kth[768]; static int g_kth_n;
static KThunk *kth(void *cb, uintptr_t u) { if (g_kth_n >= (int)(sizeof g_kth / sizeof *g_kth)) return NULL; g_kth[g_kth_n].cb = cb; g_kth[g_kth_n].user = u; return &g_kth[g_kth_n++]; }
static void KEROSENE_CALL kt_action(void *t) { KThunk *k = t; ((ActionCb)k->cb)(k->user); }
static void KEROSENE_CALL kt_toggle(void *t, int32_t v) { KThunk *k = t; ((ToggleCb)k->cb)(v != 0, k->user); }
static void KEROSENE_CALL kt_float(void *t, float v) { KThunk *k = t; ((SliderCb)k->cb)(v, k->user); }

static u32 ks_register_submenu(const char *title, const char *desc) { (void)desc; return K->menu_create(K->context, title); }
static u32 ks_register_child_submenu(u32 parent, const char *title, const char *desc) {
    KeroMenu m = K->menu_create(K->context, title); if (m && parent) K->add_link(K->context, parent, title, desc ? desc : "", m); return m; }
static u32 ks_add_action(u32 menu, const char *l, const char *d, ActionCb cb, uintptr_t u) {
    KThunk *t = kth((void*)cb, u); return t ? K->add_action(K->context, menu, l, d ? d : "", kt_action, t) : 0; }
static u32 ks_add_toggle(u32 menu, const char *l, const char *d, bool init, ToggleCb cb, uintptr_t u) {
    KThunk *t = kth((void*)cb, u); return t ? K->add_toggle(K->context, menu, l, d ? d : "", init ? 1 : 0, kt_toggle, t) : 0; }
static u32 ks_add_slider(u32 menu, const char *l, const char *d, float v, float mn, float mx, float st, SliderCb cb, uintptr_t u) {
    KThunk *t = kth((void*)cb, u); if (!t) return 0;
    const char *fmt = st >= 0.999f ? "%.0f" : st >= 0.0999f ? "%.1f" : st >= 0.00999f ? "%.2f" : "%.3f";
    if (v < mn) v = mn; if (v > mx) v = mx;
    return K->add_float(K->context, menu, l, d ? d : "", v, mn, mx, st, fmt, kt_float, t); }
// Menyoo's 1920x1080 canvas -> ViceHook's 0..1 window coordinates
static bool k_draw_ok(void) { return on_fiber() && vh_drawRect && !(K->get_state && (K->get_state(K->context) & KEROSENE_STATE_CLEAN_MODE)); }
static void ks_rect(i32 x, i32 y, i32 w, i32 h, u32 rgba) { if (k_draw_ok()) vh_drawRect(x / 1920.0f, y / 1080.0f, w / 1920.0f, h / 1080.0f, rgba); }
static void ks_text(i32 x, i32 y, const char *s, u32 rgba) { if (k_draw_ok() && vh_drawText) vh_drawText(s, x / 1920.0f, y / 1080.0f, 0.026f, rgba, 0); }

static int ui_key_wait; static void hud_edit_open(void), ui_test_open(void), report_zip(void), ui_say(const char *s), ui_keys_check(void), ui_wizard_open(void), tune_start(void), ui_binds_open(int set), ui_cal_pedals(void), code_copy(void), code_paste(void), ui_about(void), ui_close(bool save);
#include <mmsystem.h>
#include <setupapi.h>
#include <hidsdi.h>
#include <hidpi.h>
#include "mtvi_mouse.h"
#include "mtvi_keys.h"
#include "mtvi_snd.h"
#include "mtvi_leds.h"
static float uW = 1920, uH = 1080, uS = 1, uX, uY; static void U_rect(float x, float y, float w, float h, u32 c), U_poly(const float *p, int n, u32 c), U_skew(float x, float y, float w, float h, u32 c), U_text(const char *s, float x, float mid, float px, u32 c, int al, int f); static bool ga_btn(int a);
typedef struct { u32 bg, bar, card, line, line2, fg, dim, acc, on, acct, rim, off; } UiTheme; static UiTheme UT;
static void snd_play(const unsigned char *w, int n, float vol);
#include "mtvi_car.h"
#include "mtvi_hd.h"
#include "mtvi_cam.h"
#include "mtvi_cv.h"
#include "mtvi_dash.h"
#include "mtvi_extra.h"
static void report_zip(void) { // log and settings only, packed with Windows' own tar
    char d[MAX_PATH], c[MAX_PATH * 3]; snprintf(d, sizeof d, "%s\\MTVI_bao_loi.zip", g_dir); DeleteFileA(d); cfg_save(); snprintf(c, sizeof c, "tar.exe -a -cf \"%s\" -C \"%s\" mt6.log mt6.ini", d, g_dir); STARTUPINFOA si = {sizeof si}; PROCESS_INFORMATION pi; si.dwFlags = STARTF_USESHOWWINDOW;
    if (CreateProcessA(NULL, c, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) { CloseHandle(pi.hProcess); CloseHandle(pi.hThread); mlog("report: %s", d); ui_say(L("Đã gói vào MTVI_bao_loi.zip, nằm trong thư mục cài đặt của MTVI.", "Packed as MTVI_bao_loi.zip in MTVI's settings folder.")); } else ui_say(L("Không gói được.", "Could not pack it.")); }
#include "mtvi_rows.h"
#include "mtvi_ui.h"
static MenyooPluginApi g_kapi;
static bool ctl_set(u32 id, float v) { u64 c[3] = {0, id, 0}; memcpy(&c[2], &v, 4); u64 *r = nat(0x045C4FA1175DA798ull, 3, c); return r && (r[0] & 0xFF); } // SET_CONTROL_VALUE_NEXT_FRAME
static float ctl_get(u32 id) { u64 c[2] = {0, id}; u64 *r = nat(0xACD84A9C13C36472ull, 2, c); float f = 0; if (r) memcpy(&f, r, 4); return isfinite(f) ? f : 0; }
static void ctl_tick(bool in) {
    if (!g_teq) return;
    static const char *NM[2][2] = {{"INPUT_VEH_HORN", NULL}, {"INPUT_VEH_LOOK_BEHIND", "INPUT_LOOK_BEHIND"}}; static bool was[2]; static int miss[2];
    static int have = -1; if (have < 0) { have = n_has(0x045C4FA1175DA798ull) && n_has(0xACD84A9C13C36472ull); if (!have) { g_nc_ok[0] = g_nc_ok[1] = -1; mlog("controls by name: not in this build - keys instead"); } }
    if (!have) return;
    for (int i = 0; i < 2; i++) { bool want = in && g_nc_ok[i] >= 0 && g_nc_t[i] && now_ms() - g_nc_t[i] < 80;
        if (want && was[i] && !g_nc_ok[i]) { float best = 0; for (int q = 0; q < 2; q++) if (NM[i][q]) best = fmaxf(best, fabsf(ctl_get(joaat_(NM[i][q]))));
            if (best > 0.5f) { g_nc_ok[i] = 1; mlog("controls by name: the game takes %s", NM[i][0]); }
            else if (++miss[i] >= 12) { g_nc_ok[i] = -1; mlog("controls by name: the game does not take %s - its key instead", NM[i][0]); } }
        if (want && g_nc_ok[i] >= 0) for (int q = 0; q < 2; q++) if (NM[i][q]) ctl_set(joaat_(NM[i][q]), 1.0f);
        was[i] = want; } }
static void KEROSENE_CALL k_tick(void *u, double dt) {
    (void)u; (void)dt;
    g_fiber_tid = GetCurrentThreadId();
    g_k_menu = K->get_state && (K->get_state(K->context) & KEROSENE_STATE_MENU_OPEN);
    nw_tick();
    kq_flush();
    k_update_state();
    menyoo_plugin_tick();
    { bool dn = g_driving_now && g_k_veh; vel_tick(dn, g_kv); if (dn) { g_kv_a = g_kv.a; g_kv_b = g_kv.b; } snd_tick(dn); led_tick(dn); lights_tick(dn, g_kv); carfn_tick(dn, g_kv); eng_tick(dn); trip_tick(dn, g_kv); damage_tick(dn, g_kv); health_tick(dn, g_kv); hold_tick(dn, g_kv); ctl_tick(dn); hd_tick(dn, g_kv); cam_tick(dn, g_kv); Phys ph; AcquireSRWLockShared(&g_dtlock); ph = g_phys; ReleaseSRWLockShared(&g_dtlock); simhub_tick(dn, &ph); dash_frame(dn, g_kv); }
    ui_frame();
}
static void KEROSENE_CALL k_effects_off(void *u, const KeroEventV1 *e) { (void)u; (void)e; /* Turn Everything Off: MT6 stays as the player set it (a gearbox, not a cheat) */ }

static volatile int g_kero_saw; // Kerosene has looked at MTVI
__declspec(dllexport) int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1 *out) {
    g_kero_saw = 1;
    out->abi_major = KEROSENE_ADDON_ABI_MAJOR; out->abi_minor = KEROSENE_ADDON_ABI_MINOR;
    snprintf(out->id, sizeof out->id, "martin.mt6");
    snprintf(out->name, sizeof out->name, "MTVI by Martin Pham");
    snprintf(out->version, sizeof out->version, "1.0");
    return KEROSENE_OK;
}
static void pick_dir(char *o, const char *kero);
static int32_t host_start(const KeroseneApiV1 *api, const char *kero_dir);
__declspec(dllexport) int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1 *api) {
    if (!api || api->abi_major != KEROSENE_ADDON_ABI_MAJOR) return KEROSENE_UNSUPPORTED_ABI;
    if (!mt6_claim("Kerosene")) { api->log(api->context, KEROSENE_LOG_WARNING, "another MTVI already runs in this game - this one stays off"); return KEROSENE_ERROR; }
    char dd[MAX_PATH] = {0};
    if (!api->get_data_dir || api->get_data_dir(api->context, dd, sizeof dd) != KEROSENE_OK) dd[0] = 0;
    return host_start(api, dd);
}
static int32_t host_start(const KeroseneApiV1 *api, const char *kero_dir) { // kero_dir NULL: no Kerosene
    if (!vh_load()) { api->log(api->context, KEROSENE_LOG_ERROR, "ViceHook.dll not found"); return KEROSENE_ERROR; }
    K = api; g_kth_n = 0; pick_dir(g_dir_override, kero_dir);
    g_menu_path = kero_dir ? "F4 > Addons > MTVI" : ""; g_host_kero = kero_dir != NULL;
    memset(&g_kapi, 0, sizeof g_kapi);
    g_kapi.api_version = 2; g_kapi.struct_size = sizeof g_kapi;
    g_kapi.log = ks_log; g_kapi.notify = ks_notify; g_kapi.game_base = ks_game_base; g_kapi.lookup_rva = ks_lookup_rva;
    g_kapi.safe_read = ks_safe_read; g_kapi.safe_write = ks_safe_write; g_kapi.local_ped = ks_local_ped;
    g_kapi.current_vehicle = ks_current_vehicle; g_kapi.get_player_pos = ks_get_player_pos;
    g_kapi.register_submenu = ks_register_submenu; g_kapi.add_action = ks_add_action; g_kapi.add_toggle = ks_add_toggle;
    g_kapi.add_slider = ks_add_slider; g_kapi.register_child_submenu = ks_register_child_submenu;
    g_kapi.draw_overlay_rect = ks_rect; g_kapi.draw_overlay_text = ks_text;
    if (menyoo_plugin_init(&g_kapi, NULL) != 0) return KEROSENE_ERROR;
    ui_init(); g_roll = ini_ri("hill_roll", 0); g_rev_hold = ini_rf("rev_hold", 2.0f); g_dr = ini_ri("drive_kind", 0); for (int q = 0; q < 5; q++) g_dr_btn[q] = ini_ri(DR_KEY[q], 0); g_ah = ini_ri("auto_hold", 1); if (g_ah < 0 || g_ah > 2) g_ah = 1; if (g_ah) g_ah_last = g_ah;
    if (ini_ri("v0985", 0) == 0) { ini_wi("v0985", 1); // Martin's rim: the layout he set in LMB 0.8.1 (paddles D / R, indicators on 2 and 3) carried to his other builds, once
        if (!g_dr_btn[0] && !g_dr_btn[1] && C.gbind[GA_HANDBRAKE] == 32 && C.gbind[GA_IND_L] == 13 && C.gbind[GA_IND_R] == 14) { g_dr_btn[0] = 14; g_dr_btn[1] = 13; ini_wi("dr_d", 14); ini_wi("dr_r", 13); C.gbind[GA_IND_L] = 2; C.gbind[GA_IND_R] = 3; if (!C.bind[CL_WHEEL][B_UP].type) C.bind[CL_WHEEL][B_UP] = (Bind){2, 13}; if (!C.bind[CL_WHEEL][B_DOWN].type) C.bind[CL_WHEEL][B_DOWN] = (Bind){2, 12}; C.mode = MODE_AUTO; g_dr = 1; ini_wi("drive_kind", 1); cfg_save(); mlog("lever: paddles D / R, indicators moved to 2 and 3"); } }
    g_hb_tog = ini_ri("hb_toggle", 1); g_creep = ini_rf("idle_creep", 0.8f); if (ini_ri("v0982", 0) == 0) { ini_wi("v0982", 1); g_creep = 0.8f; ini_wf("idle_creep", g_creep); } dash_init(); input_hooks(); nw_put();
    api->register_tick(api->context, k_tick, NULL);
    if (KEROSENE_API_HAS(api, subscribe) && api->subscribe) api->subscribe(api->context, KEROSENE_EVENT_EFFECTS_OFF, k_effects_off, NULL);
    return KEROSENE_OK;
}
__declspec(dllexport) void KEROSENE_CALL kerosene_addon_shutdown(void) {
    // switched off in Addon Settings: the stock gearbox, as Menyoo's shutdown does; switched on again -> init re-runs
    g_k_menu = 0; g_v_menu = 0; if (on_fiber()) { cam_off(); hd_off(); } g_simhub = 0; trk_close(); ui_close(false); mouse_stop(); led_stop(); PlaySoundA(NULL, NULL, 0);
    menyoo_plugin_shutdown();
}
#include "mtvi_solo.h"
