#pragma once
// What MTVI (C) and the driver animation (C++, mtvi_hands.cpp) say to each other.
#include <stdint.h>
#include <wchar.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { uint64_t *(*nat)(uint64_t id, int n, const uint64_t *cells); int (*has)(uint64_t id); void (*log)(const char *s); uint64_t entity_ref; wchar_t ini[300]; } MtwHost;
typedef struct { uint64_t veh[2], ped[2]; int driving, wheel, manual, gear, gears, phone, cam_driver, cam_filming; float deg, lock, speed, gas, brake, clutch; // deg: the rim, + right; lock: degrees to one side; gear: -1 R, 0 N
    int hands, feet, stick, cabin_wheel, hide_head, hide_driver, game_fp; float let_go, rim, depth; } MtwIn;
void mtw_init(const MtwHost *h); void mtw_tick(const MtwIn *in); void mtw_off(void); int mtw_hooked(void); int mtw_failed(void); int mtw_first_person(void); int mtw_eye(float *out);
int mtw_fp_hold(uint64_t a, uint64_t b, int waiting); int mtw_fp_on(void); void mtw_fp_release(void);
#ifdef __cplusplus
}
#endif
