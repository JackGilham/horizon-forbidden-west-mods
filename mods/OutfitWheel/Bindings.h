#pragma once
#include "../WheelBinding.h"

typedef struct { Binding focus, page; } Controls;
static Controls controls[2];

static void load_controls(void)
{
    for (int pad = 0; pad <= 1; ++pad) {
        controls[pad].focus = pad ? wheel_binding(L"OutfitWheel.ini", true,L"SwitchWheel","LeftStick") :
                                    wheel_binding(L"OutfitWheel.ini", false,L"OutfitModifier","Shift");
        controls[pad].page = wheel_binding(L"OutfitWheel.ini", pad, L"NextPage", pad ? "RightStick" : "B");
        for (size_t i = 0; i < ARRAYSIZE(controls[pad].focus.code); ++i) {
            int code = controls[pad].focus.code[i];
            if (code < 0) continue;
            for (size_t j = 0; j < ARRAYSIZE(controls[pad].page.code); ++j)
                if (code == controls[pad].page.code[j]) controls[pad].page = binding("None",pad);
        }
    }
}
