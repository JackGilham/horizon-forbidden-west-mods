#pragma once
#include "../FloatSetting.h"

/* Physical button numbers in Steam 1.5.80's EButton array. Controller entries
   describe the same physical control across PlayStation, Xbox and Steam. */
typedef struct {
    int code[3];
    char label[48];
} Binding;

typedef struct { Binding focus, page; } Controls;
static Controls controls[2];

static Binding binding(const char *name, bool pad)
{
    static const struct { const char *name; int code[3]; } pads[] = {
        {"LeftStick",{12,37,54}}, {"RightStick",{13,38,55}},
        {"North",{4,29,46}}, {"East",{5,30,47}}, {"South",{6,31,48}}, {"West",{7,32,49}},
        {"LB",{8,33,50}}, {"LT",{9,34,51}}, {"RB",{10,35,52}}, {"RT",{11,36,53}},
        {"DPadRight",{0,25,42}}, {"DPadLeft",{1,26,43}}, {"DPadUp",{2,27,44}}, {"DPadDown",{3,28,45}}
    };
    static const struct { const char *name; int code; const char *icon; } keys[] = {
        {"Space",90,"Key_Space"},{"Tab",103,"Key_Tab"},{"Enter",101,"Key_Enter"},{"Backspace",102,"Key_Backspace"},{"Esc",86,"Key_Esc"},
        {"CapsLock",130,"Key_Capslock"},
        {"Left",104,"Key_Left"},{"Right",105,"Key_Right"},{"Up",106,"Key_Up"},{"Down",107,"Key_Down"},{"Home",108,"Key_Home"},{"End",109,"Key_End"},
        {"PageUp",110,"Key_Pgup"},{"PageDown",111,"Key_Pgdn"},{"Insert",112,"Key_Ins"},{"Delete",113,"Key_Del"},
        {"LAlt",135,"Key_Lalt"},{"RAlt",136,"Key_Ralt"},{"LCtrl",137,"Key_Lctrl"},{"RCtrl",138,"Key_Rctrl"},{"LShift",139,"Key_Lshift"},{"RShift",140,"Key_Rshift"},
        {"Minus",89,"Key_Minus"},{"Equals",98,"Key_Local_Sym_Equals"},{"Comma",99,"Key_Comma"},{"Period",100,"Key_Dot"},{"Semicolon",97,"Key_Semicolon"},{"Quote",92,"Key_Cquote"},
        {"Grave",91,"Key_Oquote"},{"LeftBracket",93,"Key_Lhook"},{"RightBracket",94,"Key_Rhook"},{"Backslash",95,"Key_Bslash"},{"Slash",96,"Key_Fslash"},
        {"Mouse1",201,"Mouse_Left"},{"Mouse2",203,"Mouse_Right"},{"Mouse3",202,"Mouse_Middle"},{"Mouse4",204,"Mouse_XButton1"},{"Mouse5",205,"Mouse_XButton2"},
        {"WheelUp",206,"Mouse_Wheel_Up"},{"WheelDown",207,"Mouse_Wheel_Down"}
    };
    Binding b = {{-1,-1,-1}, "Unbound"};
    if (!pad && !_stricmp(name,"Shift"))
        return (Binding){{139,140,-1},"<icon name=Key_Lshift>"};
    if (pad) {
        for (size_t i = 0; i < ARRAYSIZE(pads); ++i) {
            if (_stricmp(name, pads[i].name)) continue;
            memcpy(b.code, pads[i].code, sizeof b.code);
            snprintf(b.label, sizeof b.label, "%s", pads[i].name);
            break;
        }
    } else {
        char c = (char)toupper((unsigned char)name[0]);
        if (c && !name[1] && ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) {
            b.code[0] = c >= 'A' ? 166 + c - 'A' : 156 + c - '0';
            snprintf(b.label, sizeof b.label, "<icon name=Key_%c>", c);
        } else {
            for (int i = 1; i <= 12; ++i) {
                char key[4];
                snprintf(key, sizeof key, "F%d", i);
                if (!_stricmp(name, key)) {
                    b.code[0] = 143 + i;
                    snprintf(b.label,sizeof b.label,"<icon name=Key_%s>",key);
                    break;
                }
            }
            for (size_t i = 0; i < ARRAYSIZE(keys); ++i) {
                if (_stricmp(name, keys[i].name)) continue;
                b.code[0] = keys[i].code;
                snprintf(b.label,sizeof b.label,"<icon name=%s>",keys[i].icon);
                break;
            }
        }
    }
    return b;
}

static Binding read_binding(bool pad, const wchar_t *key, const char *fallback)
{
    wchar_t value[128];
    char text[128];
    if (!read_setting_text(L"OutfitWheel.ini", pad ? L"Controller" : L"Keyboard", key, value, ARRAYSIZE(value)))
        return binding(fallback, pad);
    if (!WideCharToMultiByte(CP_UTF8, 0, value, -1, text, sizeof text, NULL, NULL))
        text[0] = 0;
    return binding(text, pad);
}

static void load_controls(void)
{
    for (int pad = 0; pad <= 1; ++pad) {
        controls[pad].focus = pad ? read_binding(true,L"SwitchWheel","LeftStick") :
                                    read_binding(false,L"OutfitModifier","Shift");
        controls[pad].page = read_binding(pad, L"NextPage", pad ? "RightStick" : "B");
        for (size_t i = 0; i < ARRAYSIZE(controls[pad].focus.code); ++i) {
            int code = controls[pad].focus.code[i];
            if (code < 0) continue;
            for (size_t j = 0; j < ARRAYSIZE(controls[pad].page.code); ++j)
                if (code == controls[pad].page.code[j]) controls[pad].page = binding("None",pad);
        }
    }
}

static bool held(const BYTE *sample, const Binding *b)
{
    for (size_t i = 0; i < ARRAYSIZE(b->code); ++i)
        if (b->code[i] >= 0 && sample[0x20 + b->code[i]]) return true;
    return false;
}
