#pragma once
#include "../FloatSetting.h"
#include <stdbool.h>
#include <stdio.h>

/* Steam 1.5.80 EButton indices and rich-text EIconType names. The native
   rich-text renderer translates base controller icons to the current pad. */
enum PromptDevice { keyboard_device, controller_device, device_count };
enum SurgeDirection { previous_surge, next_surge, direction_count };
typedef struct { int code; char icon[40]; } SurgeButton;
typedef struct { SurgeButton buttons[device_count][direction_count]; } SurgeBindings;
static SurgeBindings bindings;

static bool keyboard_button(const wchar_t *name, SurgeButton *out)
{
    static const struct { const wchar_t *name; int code; const char *icon; } named[] = {
        {L"Esc",86,"Key_Esc"}, {L"Minus",89,"Key_Minus"}, {L"Space",90,"Key_Space"},
        {L"Grave",91,"Key_Oquote"}, {L"Quote",92,"Key_Cquote"}, {L"LeftBracket",93,"Key_Lhook"},
        {L"RightBracket",94,"Key_Rhook"}, {L"Backslash",95,"Key_Bslash"}, {L"Slash",96,"Key_Fslash"},
        {L"Semicolon",97,"Key_Semicolon"}, {L"Equals",98,"Key_Local_Sym_Equals"},
        {L"Comma",99,"Key_Comma"}, {L"Period",100,"Key_Dot"}, {L"Enter",101,"Key_Enter"},
        {L"Backspace",102,"Key_Backspace"}, {L"Tab",103,"Key_Tab"}, {L"Left",104,"Key_Left"},
        {L"Right",105,"Key_Right"}, {L"Up",106,"Key_Up"}, {L"Down",107,"Key_Down"},
        {L"Home",108,"Key_Home"}, {L"End",109,"Key_End"}, {L"PageUp",110,"Key_Pgup"},
        {L"PageDown",111,"Key_Pgdn"}, {L"Insert",112,"Key_Ins"}, {L"Delete",113,"Key_Del"},
        {L"LAlt",135,"Key_Lalt"}, {L"RAlt",136,"Key_Ralt"}, {L"LCtrl",137,"Key_Lctrl"},
        {L"RCtrl",138,"Key_Rctrl"}, {L"LShift",139,"Key_Lshift"}, {L"RShift",140,"Key_Rshift"},
        {L"Mouse1",201,"Mouse_Left"}, {L"Mouse2",203,"Mouse_Right"}, {L"Mouse3",202,"Mouse_Middle"},
        {L"Mouse4",204,"Mouse_XButton1"}, {L"Mouse5",205,"Mouse_XButton2"}
    };
    if (!_wcsicmp(name, L"None")) { *out = (SurgeButton){.code = -1}; return true; }
    wint_t c = towupper(name[0]);
    if (c && !name[1] && ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) {
        out->code = c >= 'A' ? 166 + c - 'A' : 156 + c - '0';
        snprintf(out->icon, sizeof out->icon, "Key_%c", (int)c);
        return true;
    }
    for (int f = 1; f <= 12; ++f) {
        wchar_t key[4];
        swprintf(key, ARRAYSIZE(key), L"F%d", f);
        if (!_wcsicmp(key, name)) {
            out->code = 143 + f;
            snprintf(out->icon, sizeof out->icon, "Key_F%d", f);
            return true;
        }
    }
    for (size_t i = 0; i < ARRAYSIZE(named); ++i) {
        if (!_wcsicmp(name, named[i].name)) {
            out->code = named[i].code;
            strcpy(out->icon, named[i].icon);
            return true;
        }
    }
    return false;
}

static bool controller_button(const wchar_t *name, SurgeButton *out)
{
    static const struct { const wchar_t *name; int code; const char *icon; } pads[] = {
        {L"DPadRight",0,"Right"}, {L"DPadLeft",1,"Left"}, {L"DPadUp",2,"Up"}, {L"DPadDown",3,"Down"},
        {L"North",4,"Triangle"}, {L"East",5,"Circle"}, {L"South",6,"Cross"}, {L"West",7,"Square"},
        {L"LB",8,"Shoulder_Left_1"}, {L"LT",9,"Shoulder_Left_2"},
        {L"RB",10,"Shoulder_Right_1"}, {L"RT",11,"Shoulder_Right_2"},
        {L"LeftStick",12,"Left_Analog_Button"}, {L"RightStick",13,"Right_Analog_Button"},
        {L"None",-1,""}
    };
    for (size_t i = 0; i < ARRAYSIZE(pads); ++i) {
        if (_wcsicmp(name, pads[i].name)) continue;
        out->code = pads[i].code;
        strcpy(out->icon, pads[i].icon);
        return true;
    }
    return false;
}

static void load_bindings(const wchar_t *filename, SurgeBindings *out)
{
    static const wchar_t *const keys[] = {L"PreviousSurge", L"NextSurge"};
    static const wchar_t *const default_keys[] = {L"T", L"Y"};
    static const wchar_t *const default_pad[] = {L"DPadUp", L"DPadDown"};
    for (int i = 0; i < direction_count; ++i) {
        wchar_t value[64];
        SurgeButton *key = &out->buttons[keyboard_device][i];
        SurgeButton *pad = &out->buttons[controller_device][i];
        if (!read_setting_text(filename, L"Keyboard", keys[i], value, ARRAYSIZE(value)) ||
            !keyboard_button(value, key)) keyboard_button(default_keys[i], key);
        if (!read_setting_text(filename, L"Controller", keys[i], value, ARRAYSIZE(value)) ||
            !controller_button(value, pad)) controller_button(default_pad[i], pad);
    }
    for (int device = 0; device < device_count; ++device) {
        SurgeButton *pair = out->buttons[device];
        if (pair[previous_surge].code == pair[next_surge].code)
            pair[next_surge] = (SurgeButton){.code = -1};
    }
}

static unsigned bound_directions(const SurgeBindings *settings, const BYTE *held)
{
    unsigned down = 0;
    for (int i = 0; i < direction_count; ++i) {
        int key = settings->buttons[keyboard_device][i].code;
        int pad = settings->buttons[controller_device][i].code;
        /* PlayStation, Xbox and Steam use the same order at these offsets. */
        if ((key >= 0 && held[key]) || (pad >= 0 && (held[pad] || held[25 + pad] || held[42 + pad])))
            down |= 1u << i;
    }
    return down;
}
