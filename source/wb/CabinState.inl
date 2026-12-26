// From Wheel Bridge 0.9.4.1-beta, src/WheelBridge.cpp (maruyamajin, GPL-3.0-or-later): the cabin wheel and gear stick, unchanged.
namespace cabin_state {
uint8_t* call = nullptr;   // the pass's call of the fetch, once pointed at ours
void* before = nullptr;    // what it called before
bool tried = false;
Entity veh;
uint64_t vehAt = 0, report = 0;
bool wheelSaved = false;       // this car model's learned wheel is in the ini
int wheelBone = -1;            // for the driver animation: the steering wheel's bone,
int stickBone = -1;            // and the gear stick's
}
void cabinWheelStop() {
    using namespace cabin_state;
    for (auto& x : wb::probe::g_limbOn) x.store(false);
    wb::probe::g_headHide.store(false);
    wb::probe::g_wheelNudge.store(0);
    wb::probe::g_wheelRec = 0;
    if (call && wb::probe::restore(call, before)) call = nullptr;
}
// The entry of the game's pose function: whose skeleton this one is (PoseProbe.h).
// Put there once and kept, like the gearbox hook; a reloaded copy takes it over.
extern "C" void poseBefore(wb::hook::Regs* r) { wb::probe::posing(reinterpret_cast<const void*>(r->rcx)); }
void poseEntryHook(uint8_t* pass) {
    using namespace wb::probe;
    static const uint8_t kStart[8] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54};   // four pushes
    const auto entry = reinterpret_cast<uint64_t>(pass);
    auto no = [](const std::wstring& why) { log(L"Driver animation: " + why + L"; hands, feet and hiding the head are off."); };
    if (g_passSlot == TLS_OUT_OF_INDEXES) g_passSlot = TlsAlloc();
    if (g_passSlot == TLS_OUT_OF_INDEXES || entry % 8) return no(L"the pose code can't be hooked");
    HMODULE pinned{};
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&poseBefore), &pinned);
    const uint64_t routine = reinterpret_cast<uint64_t>(&poseBefore);
    uint8_t now[8];
    std::memcpy(now, pass, 8);
    std::vector<uint8_t> first(kStart, kStart + 8);
    if (std::memcmp(now, kStart, 8) != 0) {
        if (now[0] == 0xE9) {
            int32_t back;
            std::memcpy(&back, now + 1, 4);
            const uint64_t target = entry + 5 + static_cast<int64_t>(back);
            auto* block = reinterpret_cast<uint8_t*>(target - wb::hook::kBlockCodeOffset);
            uint64_t magic = 0;
            if (readable(block, 24)) std::memcpy(&magic, block, 8);
            if (magic == wb::hook::kBlockMagic && wb::hook::thunkLayout(block + wb::hook::kBlockCodeOffset) == 2) {
                reinterpret_cast<std::atomic<uint64_t>*>(block + wb::hook::kBlockRoutineOffset)->store(routine);
                g_passOn.store(true);
                return;
            }
        }
        if (now[0] != 0xE9) return no(L"the pose code isn't what build 1.0.2.1 has");
        // Another mod's jump (ViceHook's bone poses): ours goes first, then on to it.
        int32_t rel;
        std::memcpy(&rel, now + 1, 4);
        const uint64_t on = entry + 5 + static_cast<int64_t>(rel);
        first = {0xFF, 0x25, 0, 0, 0, 0};
        wb::hook::put64(first, on);
    }
    uint8_t* block = allocateNear(entry, 4096);
    uint8_t jump[8];
    if (!block || !wb::hook::entryJump(entry, reinterpret_cast<uint64_t>(block + wb::hook::kBlockCodeOffset), jump)) return no(L"no memory near the pose code");
    // Behind another hook: only the jump itself. Its moved copy of the start may
    // come back to the bytes right after (three pushes moved: back at +6).
    if (first.size() != 8) std::memcpy(jump + 5, now + 5, 3);
    std::memcpy(block, &wb::hook::kBlockMagic, 8);
    std::memcpy(block + wb::hook::kBlockRoutineOffset, &routine, 8);
    const auto thunk = wb::hook::entryThunk(reinterpret_cast<uint64_t>(block), first.data(), first.size(), entry + 8);
    std::memcpy(block + wb::hook::kBlockCodeOffset, thunk.data(), thunk.size());
    FlushInstructionCache(GetCurrentProcess(), block, 4096);
    DWORD old = 0;
    if (!VirtualProtect(pass, 8, PAGE_EXECUTE_READWRITE, &old)) return no(L"the pose code can't be changed");
    LONG64 value;
    std::memcpy(&value, jump, 8);
    InterlockedExchange64(reinterpret_cast<volatile LONG64*>(pass), value);
    VirtualProtect(pass, 8, old, &old);
    FlushInstructionCache(GetCurrentProcess(), pass, 8);
    g_passOn.store(true);
}
// The entity behind a script reference, and its skeleton (null when it is gone).
const void* skeletonFor(const Entity& e) {
    static const auto gameFn = proc<void* (*)(const char*)>(GetModuleHandleW(L"ViceHook.dll"), "gameFn");
    static auto* const ref = gameFn ? static_cast<uint8_t*>(gameFn("entity.ref")) : nullptr;
    if (!e.valid() || !ref || ref[5] != 0xE8) return nullptr;
    using RefFn = void*(__fastcall*)(const Entity*);
    const void* ent = reinterpret_cast<RefFn>(ref + 10 + *reinterpret_cast<int32_t*>(ref + 6))(&e);
    return ent ? wb::probe::skeletonOf(ent) : nullptr;
}
bool cabinWheelHook() {
    using namespace cabin_state;
    if (call) return true;
    if (tried) return false;
    tried = true;
    HMODULE hook = GetModuleHandleW(L"ViceHook.dll");
    auto gameFn = proc<void* (*)(const char*)>(hook, "gameFn");
    auto* ref = gameFn ? static_cast<uint8_t*>(gameFn("entity.ref")) : nullptr;
    if (!ref) { log(L"Cabin wheel: this ViceHook can't find the game's code; off."); return false; }
    int n1 = 0, n2 = 0;
    auto* body = wb::probe::findOnce(ref,
        kPosePattern, &n1);
    auto* fetch = wb::probe::findOnce(ref,
        "41 0F B7 40 02 C5 E1 76 DB 25 FF 7F 00 00 C5 F9 6F 04 82 41 0F B7 00 25 FF 7F 00 00 C5 F9 6F 0C 82 41 0F B7 40 04 C5 F9 76 E3 25 FF 7F 00 00", &n2);
    if (!body || !fetch) { log(fmt(L"Cabin wheel: the pose code isn't in this game build (%d and %d matches); off.", n1, n2)); return false; }
    uint8_t* c = body - 19 + 0x251;
    void* now0 = wb::probe::target(c);
    if (!now0) { log(L"Cabin wheel: the pose call isn't where it was in 1.0.2.1; off."); return false; }
    wb::probe::g_local = reinterpret_cast<wb::probe::LocalFn>(now0);
    if (!wb::probe::redirect(c, now0, reinterpret_cast<void*>(&wb::probe::hkLocal))) { log(L"Cabin wheel: couldn't hook the pose call; off."); return false; }
    call = c; before = now0;
    poseEntryHook(body - 19);
    log(fmt(L"Cabin wheel: hooked the game's pose code%ls.", now0 == fetch ? L"" : L" (after ViceHook's own bone poses)"));
    return true;
}
// The steering-wheel bone of this car: by its name, else the bone just
// ahead of and below the driver's eyes. Its record in the skeleton data.
uintptr_t cabinWheelRecord(Natives& n, const Entity& veh, const wb::cam::Vec& eye) {
    constexpr uint64_t kBoneByName = 0x3893EDB145357016ull, kBonePos = 0xCB97E35A7D305AF1ull;
    HMODULE hook = GetModuleHandleW(L"ViceHook.dll");
    auto gameFn = proc<void* (*)(const char*)>(hook, "gameFn");
    auto* ref = gameFn ? static_cast<uint8_t*>(gameFn("entity.ref")) : nullptr;
    if (!ref || ref[5] != 0xE8) return 0;
    using RefFn = void*(__fastcall*)(const Entity*);
    const void* ent = reinterpret_cast<RefFn>(ref + 10 + *reinterpret_cast<int32_t*>(ref + 6))(&veh);
    wb::probe::Parts parts;
    uintptr_t lo, hi;
    int bones = 0;
    if (!wb::probe::recordRange(ent, lo, hi, bones, &parts)) { log(L"Cabin wheel: no skeleton for this car."); return 0; }
    int index = -1;
    const wchar_t* how = L"";
    for (const char* name : {"steeringwheel", "steering_wheel", "steer_wheel"}) {
        if (!n.has(kBoneByName)) break;
        uint64_t* r = n.run(kBoneByName, {veh.a, veh.b, joaat(name)});
        const int i = r ? static_cast<int>(static_cast<int32_t>(r[0] & 0xFFFFFFFF)) : -1;
        if (i >= 0) { index = i; how = L"by name"; break; }
    }
    auto local = [&](int i, wb::cam::Vec& l) {
        wb::cam::Vec w;
        if (!n.has(kBonePos) || !vecOf(n.run(kBonePos, {veh.a, veh.b, static_cast<uint64_t>(i)}), w)) return false;
        uint64_t a, b;
        vcells(w, a, b);
        return vecOf(n.run(kGetOffsetGivenWorld, {veh.a, veh.b, a, b}), l);
    };
    wb::cam::Vec at;
    if (index < 0) {
        // Where a steering wheel sits: about 0.45 m ahead of the eyes and 0.2 m down.
        const wb::cam::Vec guess = eye + wb::cam::Vec{0.0, 0.45, -0.2};
        double best = 0.18;
        for (int i = 0; i < bones && i < 1000; ++i) {
            wb::cam::Vec l;
            if (!local(i, l)) continue;
            const double d = wb::cam::length(l - guess);
            if (d < best) { best = d; index = i; }
        }
        how = L"by its place (no name found)";
    }
    if (index < 0) { log(L"Cabin wheel: no steering-wheel bone found in this car."); return 0; }
    const bool placed = local(index, at);
    cabin_state::wheelBone = index;
#if WB_RESEARCH
    if (placed) {   // shift paddles that could move by themselves: what else is at the wheel
        std::wstring by, named;
        for (int k = 0; k < bones && k < 1500 && by.size() < 900; ++k) {
            wb::cam::Vec l;
            if (k == index || !local(k, l) || wb::cam::length(l - at) > 0.26) continue;
            by += fmt(L" %d(%.1f %.1f %.1f)", k, (l.x - at.x) * 100, (l.y - at.y) * 100, (l.z - at.z) * 100);
        }
        for (const char* stem : {"paddle", "paddle_shift", "paddleshift", "shift_paddle", "shifter", "gear_paddle", "gearpaddle", "paddle_shifter", "steeringwheel_paddle"})
            for (const char* side : {"_l", "_r", "_left", "_right", "_lf", "_rf", ""}) {
                uint64_t* r = n.has(kBoneByName) ? n.run(kBoneByName, {veh.a, veh.b, joaat((std::string(stem) + side).c_str())}) : nullptr;
                const int k = r ? static_cast<int>(static_cast<int32_t>(r[0] & 0xFFFFFFFF)) : -1;
                if (k >= 0) named += fmt(L" %hs%hs=%d", stem, side, k);
            }
        log(L"Shift paddles: bones round the steering wheel (cm from its hub):" + (by.empty() ? L" none" : by) + L"; by name:" + (named.empty() ? L" none" : named));
    }
#endif
    int i = index;
    for (int p = 0; p < parts.count; ++p) {
        if (i < static_cast<int>(parts.n[p])) {
            log(fmt(L"Cabin wheel: steering wheel is bone %d (%ls), at %.2f %.2f %.2f in the car.", index, how,
                    placed ? at.x : 0.0, placed ? at.y : 0.0, placed ? at.z : 0.0));
            return parts.at[p] + static_cast<uintptr_t>(i) * 0x50;
        }
        i -= static_cast<int>(parts.n[p]);
    }
    return 0;
}
// The gear stick's bone: by name, else the bone where a stick sits (beside
// and below the driver, toward the middle of the car). Its record.
int cabinStickRecords(Natives& n, const Entity& veh, const wb::cam::Vec& eye, uintptr_t wheelRec, uintptr_t* out) {
    constexpr uint64_t kBoneByName = 0x3893EDB145357016ull, kBonePos = 0xCB97E35A7D305AF1ull;
    HMODULE hook = GetModuleHandleW(L"ViceHook.dll");
    auto gameFn = proc<void* (*)(const char*)>(hook, "gameFn");
    auto* ref = gameFn ? static_cast<uint8_t*>(gameFn("entity.ref")) : nullptr;
    if (!ref || ref[5] != 0xE8) return 0;
    int found = 0;
    using RefFn = void*(__fastcall*)(const Entity*);
    const void* ent = reinterpret_cast<RefFn>(ref + 10 + *reinterpret_cast<int32_t*>(ref + 6))(&veh);
    wb::probe::Parts parts;
    uintptr_t lo, hi;
    int bones = 0;
    if (!wb::probe::recordRange(ent, lo, hi, bones, &parts)) return 0;
    wb::cam::Vec at{};
    int index = -1;
    const wchar_t* how = L"";
    for (const char* name : {"gearstick", "gear_stick", "gearlever", "gear_lever", "gearshift", "gear_shift", "shifter", "gear", "stick"}) {
        if (!n.has(kBoneByName)) break;
        uint64_t* r = n.run(kBoneByName, {veh.a, veh.b, joaat(name)});
        const int i = r ? static_cast<int>(static_cast<int32_t>(r[0] & 0xFFFFFFFF)) : -1;
        if (i >= 0) { index = i; how = L"by name"; break; }
    }
    auto local = [&](int i, wb::cam::Vec& l) {
        wb::cam::Vec w;
        if (!n.has(kBonePos) || !vecOf(n.run(kBonePos, {veh.a, veh.b, static_cast<uint64_t>(i)}), w)) return false;
        uint64_t a, b;
        vcells(w, a, b);
        return vecOf(n.run(kGetOffsetGivenWorld, {veh.a, veh.b, a, b}), l);
    };
    auto recordOf = [&](int i) -> uintptr_t {
        for (int p = 0; p < parts.count; ++p) {
            if (i < static_cast<int>(parts.n[p])) return parts.at[p] + static_cast<uintptr_t>(i) * 0x50;
            i -= static_cast<int>(parts.n[p]);
        }
        return 0;
    };
    if (index < 0) {
        // Where a stick sits: the car's middle (x 0), about 0.3 m ahead of the eyes, 0.45 m down.
        const wb::cam::Vec guess{0.0, eye.y + 0.30, eye.z - 0.45};
        double best = 0.27;       // (the car can be moving: a few cm off then)
        std::wstring closeBy;   // for the log: every bone around the console, to find the stick in new cars
        for (int i = 0; i < bones && i < 1000; ++i) {
            wb::cam::Vec l;
            if (!local(i, l) || recordOf(i) == wheelRec) continue;
            const double d = wb::cam::length(l - guess);
            if (d < 0.45 && closeBy.size() < 900) closeBy += fmt(L" %d@(%.2f %.2f %.2f)", i, l.x, l.y, l.z);
            if (d < best) { best = d; index = i; }
        }
        log(fmt(L"Cabin gear stick: looking closeBy %.2f %.2f %.2f; bones close by:%ls", guess.x, guess.y, guess.z, closeBy.empty() ? L" none" : closeBy.c_str()));
        how = L"by its place (no name found)";
    }
    if (index < 0) { log(L"Cabin gear stick: no gear stick bone found in this car."); return 0; }
    const bool placed = local(index, at);
    cabin_state::stickBone = index;
    // Every bone at the same spot (copies of the part) moves with it.
    std::wstring list;
    for (int i = 0; i < bones && i < 1000 && found < wb::probe::kStickRecs; ++i) {
        wb::cam::Vec l;
        if (i != index && (!placed || !local(i, l) || wb::cam::length(l - at) > 0.01)) continue;
        const uintptr_t rec = recordOf(i);
        if (!rec || rec == wheelRec) continue;
        out[found++] = rec;
        list += fmt(L" %d", i);
    }
    log(fmt(L"Cabin gear stick: bone%ls (%ls), at %.2f %.2f %.2f in the car.", list.c_str(), how,
            placed ? at.x : 0.0, placed ? at.y : 0.0, placed ? at.z : 0.0));
    return found;
}
// Each tick: ease the stick toward the gear held.
void cabinStickTick() {
    using namespace wb::probe;
    static double fwd = 0, right = 0;
    static uint64_t last = 0;
    const uint64_t now = GetTickCount64();
    const double dt = std::clamp((now - last) / 1000.0, 0.0, 0.1);
    last = now;
    int gear = g_heldGearNo.load();
    if (gear == -2) gear = g_gearShown.load() == -2 ? -1 : g_gearShown.load();
    const auto spot = wb::cabin::stickSpot(gear, g_forwardGears.load());
    const double tgtF = spot.row * 13.0, tgtR = spot.col * 9.0;
    // Through neutral: across only while near the middle row, as in a gate.
    const double k = 1.0 - std::exp(-dt / 0.05);
    const bool across = std::fabs(tgtR - right) > 0.5;
    if (across && std::fabs(fwd) > 2.0) fwd += (0.0 - fwd) * k;
    else { right += (tgtR - right) * k; if (!across || std::fabs(fwd) <= 2.0) fwd += (tgtF - fwd) * k; }
    g_stickForward.store(static_cast<float>(fwd));
    g_stickRight.store(static_cast<float>(right));
}

void cabinWheelTick(Natives& n, const Entity& veh) {
    using namespace cabin_state;
    {   // the rain, for wet roads (SimFeel.h)
        static uint64_t rainAt = 0;
        static int rainLogged = -1;
        const uint64_t t = GetTickCount64();
        constexpr uint64_t kRainLevel = 0x3ECFDDB46CE4A0B3ull;
        if (t - rainAt >= 1000 && n.has(kRainLevel)) {
            rainAt = t;
            float rain = 0;
            if (uint64_t* r = n.run(kRainLevel, {})) std::memcpy(&rain, r, sizeof(rain));
            if (std::isfinite(rain)) {
                g_rain.store(std::clamp(rain, 0.0f, 1.0f));
                const int tenth = static_cast<int>(std::lround(std::clamp(rain, 0.0f, 1.0f) * 10));
                if (tenth != rainLogged) { rainLogged = tenth; log(fmt(L"Weather: rain %d%%.", tenth * 10)); }
            }
        }
    }
    wb::probe::g_wheelApply.store(g_cfg.cabinWheel, std::memory_order_relaxed);
    if (wb::probe::g_passOn.load()) wb::probe::g_carSkeleton.store(skeletonFor(veh));
    if (!g_cfg.cabinStick) wb::probe::stickClear();
    else cabinStickTick();
    if ((!g_cfg.cabinWheel && !g_cfg.cabinStick) || !veh.valid()) {
        wb::probe::g_wheelRec = 0;
        wb::probe::stickClear();
        cabin_state::veh = {};
        return;
    }
    const uint64_t now = GetTickCount64();
    if (!(veh == cabin_state::veh)) { cabin_state::veh = veh; vehAt = now; wb::probe::g_wheelRec = 0; wb::probe::stickClear(); return; }
    if (!wheelSaved && g_carModel && !wb::probe::g_wheelGuessed.load() && wb::probe::g_wheelRec.load() && wb::probe::g_wheelReady.load(std::memory_order_acquire)) {
        wheelSaved = true;
        const auto& l = wb::probe::g_wheelPose;
        iniWrite(L"Learned", fmt(L"CabinWheelPose.%016llX", static_cast<unsigned long long>(g_carModel)).c_str(),
                 fmt(L"%.6f %.6f %.6f %.6f %.6f %.6f %.6f", l.rest.x, l.rest.y, l.rest.z, l.rest.w, l.ax, l.ay, l.az).c_str(), iniFile().c_str());
    }
    if (wb::probe::g_wheelRec.load() || now - vehAt < 1500 || vehAt == 0) {
        if (wb::probe::g_wheelRec.load() && now >= report) {
            report = now + 10000;
            const auto& l = wb::probe::g_wheelLearn;
            log(fmt(L"Cabin wheel: %llu poses seen, %llu set to the real wheel (%.0f deg now); %ls. Most turned: real wheel %.0f%% of its lock, the game's own wheel %.1f deg from rest.",
                    static_cast<unsigned long long>(wb::probe::g_wheelSeen.load()), static_cast<unsigned long long>(wb::probe::g_wheelSet.load()),
                    wb::probe::g_wheelDeg.load(), l.ready() ? L"learned" : wb::probe::g_wheelReady.load() ? L"set as in other cars" : L"turn the wheel both ways to teach it",
                    l.maxSteer * 100.0, l.maxGameTurnDeg));
            if (wb::probe::g_stickRecs[0].load())
                log(fmt(L"Cabin gear stick: poses set %llu / %llu / %llu / %llu (0 = the game never poses that bone), tilt %.0f fwd %.0f right.",
                        static_cast<unsigned long long>(wb::probe::g_stickSet[0].load()), static_cast<unsigned long long>(wb::probe::g_stickSet[1].load()),
                        static_cast<unsigned long long>(wb::probe::g_stickSet[2].load()), static_cast<unsigned long long>(wb::probe::g_stickSet[3].load()),
                        wb::probe::g_stickForward.load(), wb::probe::g_stickRight.load()));
        }
        return;
    }
    vehAt = 0;   // one look per car
    cabin_state::wheelBone = -1; cabin_state::stickBone = -1;
    if (!cabinWheelHook()) return;
    const auto& c = g_cockpit;
    const wb::cam::Vec eye = c.learned ? c.learnedEye : wb::cam::Vec{-0.35, -0.15, 0.75};
    const uintptr_t rec = cabinWheelRecord(n, veh, eye);
    while (wb::probe::g_wheelLock.test_and_set(std::memory_order_acquire)) {}
    wb::probe::g_wheelLearn = {};
    wb::probe::g_wheelReady.store(false);
    wb::probe::g_wheelGuessed.store(false);
    wb::probe::g_wheelGuess = {};
    {   // a car not driven before: its own pose of the wheel, to start from
        float v[4];
        if (rec && g_link.mem.get(rec, v, sizeof(v)) && std::fabs(v[0] * v[0] + v[1] * v[1] + v[2] * v[2] + v[3] * v[3] - 1) < 0.01) {
            wb::probe::g_wheelGuess.rest = wb::cabin::normalized({v[0], v[1], v[2], v[3]});
            wb::probe::g_wheelGuess.on = true;
        }
    }
    wb::probe::g_wheelLock.clear(std::memory_order_release);
    wb::probe::g_wheelSeen = 0; wb::probe::g_wheelSet = 0;
    wheelSaved = false;
    {   // this car model's wheel, learned before: right from the start
        double v[7];
        const std::wstring k = g_carModel ? iniString(L"Learned", fmt(L"CabinWheelPose.%016llX", static_cast<unsigned long long>(g_carModel)).c_str(), L"") : std::wstring();
        if (rec && swscanf(k.c_str(), L"%lf %lf %lf %lf %lf %lf %lf", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6]) == 7 &&
            std::fabs(v[0] * v[0] + v[1] * v[1] + v[2] * v[2] + v[3] * v[3] - 1) < 0.01 && std::fabs(v[4] * v[4] + v[5] * v[5] + v[6] * v[6] - 1) < 0.05) {
            wb::cabin::Learner l;
            l.rest = {v[0], v[1], v[2], v[3]}; l.ax = v[4]; l.ay = v[5]; l.az = v[6];
            l.haveRest = l.haveAxis = true;
            while (wb::probe::g_wheelLock.test_and_set(std::memory_order_acquire)) {}
            wb::probe::g_wheelLearn = l; wb::probe::g_wheelPose = l;
            wb::probe::g_wheelPose.rest = wb::cabin::straight(l.rest, l.ax, l.ay, l.az);
            wb::probe::g_wheelReady.store(true, std::memory_order_release);
            wb::probe::g_wheelLock.clear(std::memory_order_release);
            wheelSaved = true;
            log(L"Cabin wheel: this car's wheel is known from before.");
        }
    }
    wb::probe::g_wheelRec = g_cfg.cabinWheel ? rec : 0;
    if (g_cfg.cabinStick) {
        uintptr_t recs[wb::probe::kStickRecs]{};
        cabinStickRecords(n, veh, eye, rec, recs);
        for (int k = 0; k < wb::probe::kStickRecs; ++k) {
            wb::probe::g_stickRestOk[k].store(false);
            wb::probe::g_stickSet[k].store(0);
            wb::probe::g_stickRecs[k].store(recs[k]);
        }
    }
    report = now + 3000;
}

