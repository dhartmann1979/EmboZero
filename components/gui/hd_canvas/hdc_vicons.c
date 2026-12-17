/**
 * @file hdc_vicons.c
 * Vector versions of the small status bar icons. On the HD canvas a mono
 * icon of 8 pixels height would be scaled up 2.4x and look blocky; these
 * draw the same symbol with anti-aliased shapes in panel resolution.
 * Coordinates are mono pixels relative to the icon's top-left corner.
 */
#include "hdc.h"
#include <assets_icons.h>
#include <math.h>
#include <stddef.h>

#define PI_F 3.14159265f
#define LW   2.0f /* line width in panel pixels */
/* holes and halos use the opposite of the drawing mode */
#define INV  (m == HdcClear ? HdcSet : HdcClear)

static void v_battery(HdcMode m, float x, float y) {
    /* body outline; the power service fills the level and the percentage */
    hdc_v_rrect(m, x + 0.1f, y + 0.1f, 23.8f, 7.8f, 1.6f, 1.7f, 255);
    hdc_v_rrect(m, x + 24.3f, y + 2.3f, 1.5f, 3.4f, 0.6f, 0, 255);
}

static void v_sd_body(HdcMode m, float x, float y) {
    const float p[] = {
        x + 0.4f, y + 0.4f, x + 10.6f, y + 0.4f, x + 10.6f, y + 6.6f, x + 7.4f, y + 6.6f,
        x + 6.6f, y + 7.6f, x + 0.4f, y + 7.6f,
    };
    hdc_v_poly(m, p, 6, 255);
}

static void v_sd(HdcMode m, float x, float y) {
    v_sd_body(m, x, y);
    for(int k = 0; k < 3; k++)
        hdc_v_capsule(INV, x + 8.0f, y + 1.6f + 2.0f * k, x + 9.3f, y + 1.6f + 2.0f * k, 1.9f, 255);
    hdc_v_capsule(INV, x + 3.2f, y + 7.6f, x + 4.4f, y + 7.6f, 1.6f, 255);
}

static void v_sd_fail(HdcMode m, float x, float y) {
    v_sd_body(m, x, y);
    hdc_v_capsule(INV, x + 3.6f, y + 2.0f, x + 7.0f, y + 5.4f, 2.0f, 255);
    hdc_v_capsule(INV, x + 7.0f, y + 2.0f, x + 3.6f, y + 5.4f, 2.0f, 255);
}

static void bt_rune(HdcMode m, float x, float y) {
    const float c = x + 2.5f;
    hdc_v_capsule(m, c, y + 0.6f, c, y + 7.4f, LW, 255);
    hdc_v_capsule(m, c, y + 0.6f, x + 4.4f, y + 2.3f, LW, 255);
    hdc_v_capsule(m, x + 4.4f, y + 2.3f, x + 0.6f, y + 5.5f, LW, 255);
    hdc_v_capsule(m, c, y + 7.4f, x + 4.4f, y + 5.7f, LW, 255);
    hdc_v_capsule(m, x + 4.4f, y + 5.7f, x + 0.6f, y + 2.5f, LW, 255);
}

static void v_bt_idle(HdcMode m, float x, float y) {
    bt_rune(m, x, y);
}

static void v_bt_conn(HdcMode m, float x, float y) {
    bt_rune(m, x, y);
    hdc_v_disc(m, x + 7.2f, y + 4.0f, 0.65f, 255);
    hdc_v_disc(m, x + 9.4f, y + 4.0f, 0.65f, 255);
    hdc_v_disc(m, x + 11.6f, y + 4.0f, 0.65f, 255);
    hdc_v_disc(m, x + 14.2f, y + 4.0f, 1.5f, 255);
}

static void v_beacon(HdcMode m, float x, float y) {
    const float cx = x + 3.5f, cy = y + 2.6f;
    hdc_v_disc(m, cx, cy, 0.9f, 255);
    hdc_v_arc(m, cx, cy, 2.0f, -PI_F * 0.25f, PI_F * 0.25f, 1.6f, 255);
    hdc_v_arc(m, cx, cy, 2.0f, PI_F * 0.75f, PI_F * 1.25f, 1.6f, 255);
    hdc_v_arc(m, cx, cy, 3.2f, -PI_F * 0.25f, PI_F * 0.25f, 1.6f, 255);
    hdc_v_arc(m, cx, cy, 3.2f, PI_F * 0.75f, PI_F * 1.25f, 1.6f, 255);
    hdc_v_capsule(m, cx, cy, cx, y + 7.2f, LW, 255);
    hdc_v_capsule(m, x + 1.6f, y + 7.4f, x + 5.4f, y + 7.4f, LW, 255);
}

static void v_lock(HdcMode m, float x, float y) {
    hdc_v_arc(m, x + 3.5f, y + 2.6f, 1.85f, PI_F, 2 * PI_F, LW, 255);
    hdc_v_capsule(m, x + 1.65f, y + 2.6f, x + 1.65f, y + 3.8f, LW, 255);
    hdc_v_capsule(m, x + 5.35f, y + 2.6f, x + 5.35f, y + 3.8f, LW, 255);
    hdc_v_rrect(m, x + 0.3f, y + 3.4f, 6.4f, 4.4f, 0.9f, 0, 255);
    hdc_v_disc(INV, x + 3.5f, y + 5.2f, 0.7f, 255);
    hdc_v_capsule(INV, x + 3.5f, y + 5.2f, x + 3.5f, y + 6.5f, 1.3f, 255);
}

static void v_muted(HdcMode m, float x, float y) {
    const float p[] = {
        x + 0.6f, y + 2.8f, x + 2.4f, y + 2.8f, x + 5.0f, y + 0.6f,
        x + 5.0f, y + 7.4f, x + 2.4f, y + 5.2f, x + 0.6f, y + 5.2f,
    };
    hdc_v_poly(m, p, 6, 255);
    hdc_v_capsule(INV, x + 0.4f, y + 0.4f, x + 7.6f, y + 7.6f, 4.4f, 255);
    hdc_v_capsule(m, x + 0.6f, y + 0.6f, x + 7.4f, y + 7.4f, LW, 255);
}

static void v_hidden(HdcMode m, float x, float y) {
    hdc_v_rrect(m, x + 2.3f, y + 0.3f, 6.4f, 4.6f, 0.8f, 1.6f, 255);
    hdc_v_rrect(m, x + 2.3f, y + 0.3f, 6.4f, 1.6f, 0.8f, 0, 255);
    hdc_v_rrect(INV, x + 0.0f, y + 3.0f, 7.4f, 5.0f, 0.9f, 0, 255);
    hdc_v_rrect(m, x + 0.3f, y + 3.3f, 6.8f, 4.4f, 0.8f, 1.6f, 255);
    hdc_v_rrect(m, x + 0.3f, y + 3.3f, 6.8f, 1.5f, 0.8f, 0, 255);
}

static void v_rpc(HdcMode m, float x, float y) {
    /* two ends exchanging data */
    hdc_v_rrect(m, x + 0.2f, y + 0.2f, 2.8f, 2.8f, 0.6f, 1.5f, 255);
    hdc_v_rrect(m, x + 4.0f, y + 5.0f, 2.8f, 2.8f, 0.6f, 1.5f, 255);
    hdc_v_arc(m, x + 3.4f, y + 3.9f, 2.6f, -PI_F * 0.5f, 0, 1.5f, 255);
    hdc_v_arc(m, x + 3.6f, y + 3.9f, 2.6f, PI_F * 0.5f, PI_F, 1.5f, 255);
}

static void v_charging(HdcMode m, float x, float y) {
    const float p[] = {
        x + 6.6f, y + 0.4f, x + 1.8f, y + 5.6f, x + 4.4f, y + 5.6f,
        x + 2.8f, y + 9.6f, x + 7.4f, y + 4.2f, x + 4.8f, y + 4.2f,
    };
    /* halo first, so the bolt stands out on the level bar (the mask icon is
     * drawn here and left out on its own) */
    for(int i = 0; i < 6; i++) {
        const int j = (i + 1) % 6;
        hdc_v_capsule(INV, p[2 * i], p[2 * i + 1], p[2 * j], p[2 * j + 1], 3.6f, 255);
    }
    hdc_v_poly(m, p, 6, 255);
}

static void v_nothing(HdcMode m, float x, float y) {
    (void)m;
    (void)x;
    (void)y;
}

typedef struct {
    const void* icon;
    HdcViconDraw draw;
} Vicon;

#define VICON_EXTRA 8
static Vicon table[] = {
    {&I_Battery_26x8, v_battery},
    {&I_SDcardMounted_11x8, v_sd},
    {&I_SDcardFail_11x8, v_sd_fail},
    {&I_Bluetooth_Idle_5x8, v_bt_idle},
    {&I_Bluetooth_Connected_16x8, v_bt_conn},
    {&I_BLE_beacon_7x8, v_beacon},
    {&I_Lock_7x8, v_lock},
    {&I_Muted_8x8, v_muted},
    {&I_Hidden_window_9x8, v_hidden},
    {&I_Rpc_active_7x8, v_rpc},
    {&I_Charging_lightning_9x10, v_charging},
    {&I_Charging_lightning_mask_9x10, v_nothing},
    /* registered at run time */
    [12 ... 12 + VICON_EXTRA - 1] = {NULL, NULL},
};

void hdc_vicon_register(const void* icon, HdcViconDraw draw) {
    for(size_t i = 0; i < sizeof(table) / sizeof(table[0]); i++) {
        if(table[i].icon == icon || table[i].icon == NULL) {
            table[i].icon = icon;
            table[i].draw = draw;
            return;
        }
    }
}

bool hdc_vicon(const void* icon, HdcMode m, int x, int y) {
    if(!hdc_mirroring() || !icon) return false;
    for(size_t i = 0; i < sizeof(table) / sizeof(table[0]); i++) {
        if(table[i].icon == NULL) break;
        if(table[i].icon == icon) {
            table[i].draw(m, (float)x, (float)y);
            return true;
        }
    }
    return false;
}
