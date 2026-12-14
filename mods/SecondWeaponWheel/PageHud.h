#pragma once
#include <math.h>

static Object (*construct)(Object), (*add_child)(Object, Object);
static void (*release)(Object);
#include "../WheelWidget.h"

static void (*hud_parts)(Object, Object *, Object *);
static Object (*hud_find)(Object, Object);
static void (*make_string)(char **, const char *), (*release_string)(char **);
static bool (*set_text)(Object, char **);
static void (*visible)(Object, bool, float);

static const BYTE page_prefix[15] = {0x19,0x55,0x77,0x88,0x4a,0x32,0x45,0xdc,0xa9,0x1d,0x17,0x54,0x2a,0xea,0xd8};
static struct {
    Object host, marks[2], message, sectors[6];
    ItemId identity;
    int page;
    ULONGLONG start, hide_at, retry_at;
    bool sweeping;
} hud;

static bool label(Object element, const char *text)
{
    char *value = NULL;
    make_string(&value, text);
    if (!value) return false;
    set_text(element, &value); /* Native return value means text changed. */
    release_string(&value);
    return true;
}

static bool page_hud(Object controller, ULONGLONG now, bool fresh)
{
    Object manager = NULL, config = NULL;
    hud_parts(controller, &manager, &config);
    if (!manager || !config || !ref_at(config, 0x70)) return false;
    Object host = hud_find(manager, ref_at(config, 0x70));
    if (!host) return false;
    bool same_host = !memcmp(host + 8, &hud.identity, sizeof(ItemId));
    if (!fresh && host == hud.host && same_host) return true;
    if (same_host && now < hud.retry_at) return false;
    hud.host = NULL;
    memcpy(&hud.identity, host + 8, sizeof(ItemId));
    hud.retry_at = now + 500;
    Object typeface = ref_at(config, 0xf8), divider = ref_at(config, 0x188);
    if (!typeface) return false;
    /* The weapon portrait starts at -170. Place the label in the gap
       between the portrait and the inner edge of the ammunition ring. */
    Object group = wheel_widget(page_prefix, host, 0, GROUP_TYPE, NULL, 0, -186, 0, 0, 0, FIXED_BOX);
    if (!group) return false;
    visible(group, false, 0);
    for (int i = 0; i < 2; ++i) {
        Object mark = wheel_widget(page_prefix, group, (BYTE)(1+i), TEXT_TYPE, typeface,
                                   0, 0, 160, 27, 0, MEASURE_TEXT);
        if (!mark || !label(mark, i ? "II" : "I")) return false;
        hud.marks[i] = mark;
        visible(mark, false, 0);
    }
    /* The stock divider has uneven ink at its two ends. Overlay its mirror
       at the same anchor so the visible stroke stays centered on both glyphs. */
    if (divider) {
        Object line=wheel_widget(page_prefix,group,3,IMAGE_TYPE,divider,0,13,42,2,0,FIXED_BOX);
        Object mirror=wheel_widget(page_prefix,group,5,IMAGE_TYPE,divider,0,13,42,2,0,FLIP_IMAGE_HORIZONTAL);
        if (line && mirror) {
            float opacity=1.0f-sqrtf(1.0f-*(float *)(divider+0x8c));
            *(float *)(ref_at(line,0x28)+0x8c)=*(float *)(line+0x8c)=opacity;
            *(float *)(ref_at(mirror,0x28)+0x8c)=*(float *)(mirror+0x8c)=opacity;
            visible(line,true,0);
            visible(mirror,true,0);
        }
    }
    hud.message = wheel_widget(page_prefix, group, 4, TEXT_TYPE, typeface,
                               0, -164, 360, 26, 0, MEASURE_TEXT);
    /* Group 4254's six single-sector highlight brushes. Overlay our own
       copies so stock selection, rarity and multi-ammo art keep their state. */
    static const float centers[][3] = {
        {0,-236,180}, {204.4f,-118,120}, {204.4f,118,60},
        {0,236,0}, {-204.4f,118,300}, {-204.4f,-118,240}
    };
    Object slots = ref_at(config, 0x290);
    Object brush = slots && *(int *)(config+0x288) == 6 ? ref_at(slots, 0x30) : NULL;
    for (unsigned i = 0; i < ARRAYSIZE(hud.sectors); ++i) {
        hud.sectors[i] = brush ? wheel_widget(page_prefix, host, (BYTE)(10+i), IMAGE_TYPE, brush,
                                      centers[i][0], centers[i][1], 296, 130, centers[i][2], COPY_IMAGE_FLIPS) : NULL;
        if (hud.sectors[i]) visible(hud.sectors[i], false, 0);
    }
    hud.sweeping = false;
    if (hud.message) visible(hud.message, false, 0);
    visible(group, true, 0);
    hud.host = host;
    hud.retry_at = 0;
    hud.page = -1;
    hud.hide_at = 0;
    return true;
}

static void paint_page(int page, ULONGLONG now, bool animate)
{
    if (page != hud.page) {
        hud.sweeping = animate && hud.page >= 0;
        /* Children have their own IsShown bit even after showing their parent. */
        visible(hud.marks[page ^ 1], false, 0);
        visible(hud.marks[page], true, 0);
        if (!hud.sweeping) {
            for (int i = 0; i < WHEEL_SLOTS; ++i)
                if (hud.sectors[i] && hud.sectors[i][0x78]) visible(hud.sectors[i], false, 0);
        }
        hud.start = now;
        hud.page = page;
    }
    if (hud.sweeping) {
        ULONGLONG elapsed = now - hud.start;
        for (int i = 0; i < 6; ++i) {
            Object brush = hud.sectors[i];
            if (!brush) continue;
            int order = page ? i : 5-i;
            float phase = ((float)elapsed - 16.0f * order) / 100.0f;
            bool lit = phase > 0 && phase < 1;
            if (lit) *(float *)(brush+0x8c) = 0.72f * phase * (1.0f-phase);
            if (!!brush[0x78] != lit) visible(brush, lit, 0);
        }
        hud.sweeping = elapsed < 180;
    }
    if (hud.hide_at && now >= hud.hide_at) {
        visible(hud.message, false, 0);
        hud.hide_at = 0;
    }
}

static void wheel_notice(const char *text, ULONGLONG now)
{
    if (hud.message && label(hud.message, text)) {
        visible(hud.message, true, 0);
        hud.hide_at = now + 2000;
    }
}
