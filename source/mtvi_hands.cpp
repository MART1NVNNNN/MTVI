// MTVI 0.9.96: the driver's hands, feet, gear stick and hidden head in first person, and the game's own first-person camera.
// The code in wb/ is Wheel Bridge 0.9.4.1-beta's (maruyamajin / mrmJin, https://github.com/maruyamajin/wheel-bridge,
// GPL-3.0-or-later), unchanged. This file only gives it what it asks for from MTVI. GPL-3.0-or-later.
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <initializer_list>
#include <iterator>
#include <string>
#include <vector>
#include "mtvi_hands.h"
#include "wb/Camera.h"
#include "wb/WheelHook.h"
#include "wb/WheelLink.h"
#include "wb/PoseProbe.h"
#include "wb/BoneTree.h"
#include "wb/DriverPose.h"
#define WB_RESEARCH 0

namespace {
MtwHost H;
struct Entity { uint64_t a = 0, b = 0; bool valid() const { return a || b; } bool operator==(const Entity& o) const { return a == o.a && b == o.b; } };
std::wstring fmt(const wchar_t* f, ...) { wchar_t b[2048]; va_list a; va_start(a, f); _vsnwprintf(b, 2047, f, a); va_end(a); b[2047] = 0; return b; }
void log(const std::wstring& s) { char b[1000]; int n = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), static_cast<int>(std::min<size_t>(s.size(), 480)), b, 980, nullptr, nullptr); b[n > 0 ? n : 0] = 0; H.log(b); }
// ViceHook's gameFn("entity.ref") is this place in game build 1.0.2.1 (its call at +5 is the game's own lookup). MTVI has
// checked the build; asked for here, it also works where the ViceHook that runs is an older one without gameFn.
void* gameFnHere(const char* name) { return !std::strcmp(name, "entity.ref") && H.entity_ref ? reinterpret_cast<void*>(H.entity_ref) : nullptr; }
template <class T> T proc(HMODULE, const char* name) { return !std::strcmp(name, "gameFn") ? reinterpret_cast<T>(reinterpret_cast<void*>(&gameFnHere)) : nullptr; }
struct Natives {
    uint64_t* run(uint64_t id, std::initializer_list<uint64_t> c) { return H.nat(id, static_cast<int>(c.size()), c.begin()); }
    bool has(uint64_t id) { return H.has(id); }
};
constexpr uint64_t kGetPedBoneIndex = 0x41A551CEC0BD72F7ull, kGetPedBoneCoords = 0xBF1794B1E83F8039ull, kGetOffsetGivenWorld = 0xD3651963B68394E5ull, kGetOffsetInWorld = 0x4F1ED7B7E7660CD7ull,
    kGetFinalCamCoord = 0x13D4BE90ACAD1FDAull, kIsGameplayCamRendering = 0xB7CB1BED799F158Eull, kIsCinematicCamRendering = 0xCE552407408387F8ull, kIsFirstPersonVehicleCam = 0x7A1B32DF74B52D9Aull, kGetEntityModel = 0x6DEF2C9A2589560Cull;
uint32_t joaat(const char* s) { uint32_t h = 0; for (; *s; ++s) { h += static_cast<uint8_t>(*s >= 'A' && *s <= 'Z' ? *s + 32 : *s); h += h << 10; h ^= h >> 6; } h += h << 3; h ^= h >> 11; h += h << 15; return h; }
void vcells(const wb::cam::Vec& v, uint64_t& a, uint64_t& b) { const float xy[2] = {float(v.x), float(v.y)}, zw[2] = {float(v.z), 0.0f}; std::memcpy(&a, xy, 8); std::memcpy(&b, zw, 8); }
bool vecOf(const uint64_t* r, wb::cam::Vec& out) { if (!r) return false; float f[4]; std::memcpy(f, r, 16); if (!std::isfinite(f[0]) || !std::isfinite(f[1]) || !std::isfinite(f[2])) return false; out = {f[0], f[1], f[2]}; return true; }
// what is learned (each car's wheel and seat) goes to its own small file
std::wstring g_ini;
std::wstring iniFile() { return g_ini; }
std::wstring iniString(const wchar_t* sec, const wchar_t* key, const wchar_t* none) { wchar_t b[512]; GetPrivateProfileStringW(sec, key, none, b, 512, g_ini.c_str()); return b; }
void iniWrite(const wchar_t* sec, const wchar_t* key, const wchar_t* v, const wchar_t* file) { WritePrivateProfileStringW(sec, key, v, file); }
struct { bool cabinWheel = false, cabinStick = false, driverHands = false, driverStick = false, driverFeet = false; double handLetGo = 65, rimSize = 0, rimDepth = 0; struct { bool hideHead = false, hideDriver = false; } cam; } g_cfg;
struct { bool rendering = false, learned = false, headEyeSet = false, headLogged = false; Entity veh; wb::cam::Vec learnedEye, headEye; uint64_t seatSince = 0; int n = 0; } g_cockpit;
struct { int cam = -1; } g_record;
bool readMem(uint64_t at, void* out, size_t n, void*) { SIZE_T got = 0; return at >= 0x10000 && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(at), out, n, &got) && got == n; }
struct { wb::link::Mem mem{&readMem, nullptr}; } g_link;
std::atomic<bool> g_phoneUp{false}, g_wheelPaused{false}, g_hudBlocked{false}, g_wheelConnected{false}, g_manualActive{false};
std::atomic<int> g_heldGearNo{-2}, g_gearShown{-1}, g_forwardGears{6};
std::atomic<float> g_speedMs{0}, g_clutchPct{0}, g_padThrottle{0}, g_padBrake{0}, g_rain{0};
uint64_t g_carModel = 0;
uint8_t* allocateNear(uintptr_t target, size_t size) {
    const uintptr_t step = 0x10000, at0 = target & ~(step - 1);
    for (uintptr_t d = step; d < 0x70000000; d += step) for (uintptr_t at : {at0 - d, at0 + d}) if (void* p = VirtualAlloc(reinterpret_cast<void*>(at), size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE)) return static_cast<uint8_t*>(p);
    return nullptr;
}
#include "wb/PosePattern.inl"
#include "wb/CabinState.inl"
#include "wb/DriverPose.inl"
#include "wb/GameFp.inl"

// Where the driver's eyes are in this car, from the head bone once they sit still (as MTVI's own camera takes it).
void eyes(Natives& n, const Entity& veh, const Entity& ped) {
    auto& c = g_cockpit; const uint64_t now = GetTickCount64();
    if (!(veh == c.veh)) { c = {}; c.veh = veh; c.seatSince = now; }
    if (c.headEyeSet || now - c.seatSince < 900 || wb::probe::g_headHide.load()) return;
    wb::cam::Vec w, l; uint64_t a, b; vcells({0, 0, 0}, a, b);
    if (!vecOf(n.run(kGetPedBoneCoords, {ped.a, ped.b, 21030, a, b}), w)) return;
    vcells(w, a, b);
    if (!vecOf(n.run(kGetOffsetGivenWorld, {veh.a, veh.b, a, b}), l) || std::fabs(l.x) > 1.5 || std::fabs(l.y) > 3 || std::fabs(l.z) > 2) return;
    l.y += 0.10; l.z += 0.07;
    if (c.n && wb::cam::length(l - c.headEye) > 0.05) { c.n = 0; return; }        // still sitting down
    ++c.n; c.headEye = c.n == 1 ? l : c.headEye + (l - c.headEye) * (1.0 / c.n);
    if (c.n >= 20) { c.headEyeSet = c.headLogged = true; log(fmt(L"Driver animation: eyes at %.2f %.2f %.2f in the car.", c.headEye.x, c.headEye.y, c.headEye.z)); }
}
bool g_wasOn = false;
Natives g_n;
}  // namespace

extern "C" void mtw_init(const MtwHost* h) { H = *h; g_ini = h->ini; }
extern "C" int mtw_hooked(void) { return cabin_state::call != nullptr; }
extern "C" int mtw_failed(void) { return cabin_state::tried && !cabin_state::call; }
extern "C" int mtw_first_person(void) { return driverpose::g_othersFp; }
extern "C" int mtw_eye(float* o) { if (!g_cockpit.headEyeSet) return 0; o[0] = float(g_cockpit.headEye.x); o[1] = float(g_cockpit.headEye.y); o[2] = float(g_cockpit.headEye.z); return 1; }
extern "C" int mtw_fp_on(void) { return gamefp::on(); }
extern "C" void mtw_fp_release(void) { gamefp::release(); }
extern "C" int mtw_fp_hold(uint64_t a, uint64_t b, int waiting) { return gamefp::hold({a, b}, driverpose::g_othersFp, waiting || !g_cockpit.headEyeSet); }
// Script fiber, every frame.
extern "C" void mtw_tick(const MtwIn* in) {
    const bool on = in->driving && (in->hands || in->feet || in->stick || in->hide_head || in->game_fp);
    const Entity veh{in->veh[0], in->veh[1]}, ped{in->ped[0], in->ped[1]};
    if (!on || !veh.valid() || !ped.valid()) {
        if (g_wasOn) { g_wasOn = false; driverpose::forget(); wb::probe::g_headHide.store(false); wb::probe::g_wheelRec = 0; wb::probe::stickClear(); cabin_state::veh = {}; driverpose::g_othersFp = false; g_cockpit = {}; }
        return;
    }
    g_wasOn = true;
    if (!(veh == g_cockpit.veh) || !g_carModel) { const uint64_t* r = g_n.has(kGetEntityModel) ? g_n.run(kGetEntityModel, {veh.a, veh.b}) : nullptr; g_carModel = r ? r[0] : 0; }
    g_cfg.cabinWheel = in->cabin_wheel || in->hands; g_cfg.cabinStick = in->stick;      // the hands need to know where the wheel is
    g_cfg.driverHands = in->hands; g_cfg.driverStick = in->stick && in->hands; g_cfg.driverFeet = in->feet;
    g_cfg.handLetGo = in->let_go; g_cfg.rimSize = in->rim; g_cfg.rimDepth = in->depth; g_cfg.cam.hideHead = in->hide_head; g_cfg.cam.hideDriver = in->hide_driver;
    eyes(g_n, veh, ped);
    g_cockpit.rendering = in->cam_driver; g_record.cam = in->cam_filming ? 1 : -1;
    g_phoneUp = in->phone != 0; g_hudBlocked = false; g_wheelConnected = in->wheel != 0; g_speedMs = in->speed;
    g_heldGearNo = in->gear < 0 ? 0 : in->gear == 0 ? -1 : in->gear; g_gearShown = g_heldGearNo.load(); g_forwardGears = in->gears; g_manualActive = in->manual != 0;
    g_clutchPct = in->clutch * 100; g_padThrottle = in->gas; g_padBrake = in->brake;
    wb::probe::g_wheelDeg = in->deg; wb::probe::g_wheelFrac = in->lock > 1 ? std::clamp(in->deg / in->lock, -1.0f, 1.0f) : 0.0f;
    cabinWheelTick(g_n, veh);
    wb::probe::g_wheelApply = in->wheel && (in->cabin_wheel || in->hands);
    driverpose::othersTick(g_n, veh, true);
    driverpose::headTick(g_n, ped, true);
    driverpose::tick(g_n, veh, ped, true);
}
extern "C" void mtw_off(void) { MtwIn z{}; mtw_tick(&z); gamefp::release(); }
