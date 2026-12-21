#pragma once
#include "../WheelBinding.h"

typedef struct { Binding focus, page, category; } Controls;
static Controls controls[2];
static bool outfits_enabled = true, valor_enabled, remember_category = true;

static bool overlap(const Binding *a, const Binding *b)
{
    for (size_t i = 0; i < ARRAYSIZE(a->code); ++i)
        for (size_t j = 0; j < ARRAYSIZE(b->code); ++j)
            if (a->code[i] >= 0 && a->code[i] == b->code[j]) return true;
    return false;
}

static void load_controls(void)
{
    outfits_enabled = read_finite_setting(L"OutfitWheel.ini",L"Wheels",L"Outfits",1) != 0;
    valor_enabled = read_finite_setting(L"OutfitWheel.ini",L"Wheels",L"ValorSurges",1) != 0;
    /* On/Off gives Mod Settings a toggle. Older INIs have no entry. */
    wchar_t value[32];
    remember_category = !read_setting_text(L"OutfitWheel.ini",L"Wheels",L"RememberCategory",value,ARRAYSIZE(value)) ||
                        (_wcsicmp(value,L"Off") && _wcsicmp(value,L"False") && _wcsicmp(value,L"No") &&
                         _wcsicmp(value,L"Disabled") && wcscmp(value,L"0"));
    for (int pad = 0; pad <= 1; ++pad) {
        Controls *c = &controls[pad];
        c->focus = pad ? wheel_binding(L"OutfitWheel.ini", true,L"SwitchWheel","LeftStick") :
                                    wheel_binding(L"OutfitWheel.ini", false,L"OutfitModifier","Shift");
        c->page = wheel_binding(L"OutfitWheel.ini",pad,L"NextPage",pad ? "RightStick" : "B");
        c->category = wheel_binding(L"OutfitWheel.ini",pad,L"SwitchCategory",pad ? "DPadUp" : "T");
        if (overlap(&c->focus,&c->page)) c->page = binding("None",pad);
        if ((pad && c->focus.code[0] < 0) || overlap(&c->focus,&c->category) || overlap(&c->page,&c->category))
            c->category = binding("None",pad);
    }
}
