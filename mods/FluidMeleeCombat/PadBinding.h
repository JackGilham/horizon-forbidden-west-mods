#pragma once
#include "../FloatSetting.h"
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

/* Engine button numbers, shared by every pad. BACK_BUTTON stands for
   whichever button the player assigned to the game's Walk action in Steam.
   The game has no number of its own for a back button. */
enum { PAD_NORTH=4, PAD_EAST=5, PAD_SOUTH=6, PAD_WEST=7, PAD_LB=8, PAD_LT=9, PAD_RB=10, PAD_RT=11,
       PAD_LSTICK=12, PAD_RSTICK=13, PAD_BUTTONS=16, BACK_BUTTON=16 };

typedef struct {
    bool automatic;
    int count, button[3];
    char label[48];
} PadBinding;

static const PadBinding pad_back={.count=1,.button={BACK_BUTTON},.label="back button"};
static const PadBinding pad_combo={.count=2,.button={PAD_RB,PAD_RT},.label="RB+RT"};
static const PadBinding pad_auto={.automatic=true,.label="Auto"};

static int pad_button(const char *name)
{
    static const struct { const char *name; int button; } names[]={
        {"L4",BACK_BUTTON},{"R4",BACK_BUTTON},{"L5",BACK_BUTTON},{"R5",BACK_BUTTON},{"BackButton",BACK_BUTTON},
        {"LB",PAD_LB},{"L1",PAD_LB},{"LT",PAD_LT},{"L2",PAD_LT},{"ZL",PAD_LT},
        {"RB",PAD_RB},{"R1",PAD_RB},{"RT",PAD_RT},{"R2",PAD_RT},{"ZR",PAD_RT},
        {"North",PAD_NORTH},{"East",PAD_EAST},{"South",PAD_SOUTH},{"West",PAD_WEST},
        {"LeftStick",PAD_LSTICK},{"L3",PAD_LSTICK},{"RightStick",PAD_RSTICK},{"R3",PAD_RSTICK},
        {"DPadRight",0},{"DPadLeft",1},{"DPadUp",2},{"DPadDown",3}
    };
    for (size_t i=0;i<ARRAYSIZE(names);++i) if (!_stricmp(name,names[i].name)) return names[i].button;
    return -1;
}

/* One name, or up to three joined with +. Auto and anything unreadable
   use the back button when Steam has one assigned, otherwise RB+RT. */
static PadBinding parse_pad(const char *text)
{
    PadBinding out={0};
    char copy[64];
    if (strlen(text)>=sizeof copy) return pad_auto;
    strcpy(copy,text);
    for (char *part=copy;part;) {
        char *next=strchr(part,'+');
        if (next) *next++=0;
        while (*part==' ' || *part=='\t') ++part;
        size_t length=strlen(part);
        while (length && (part[length-1]==' ' || part[length-1]=='\t')) part[--length]=0;
        if (!out.count && !next && !_stricmp(part,"Unbound")) return (PadBinding){.label="Unbound"};
        int button=pad_button(part);
        if (button<0) return pad_auto;
        bool repeated=false;
        for (int i=0;i<out.count;++i) repeated|=out.button[i]==button;
        if (!repeated) {
            if (out.count==(int)ARRAYSIZE(out.button)) return pad_auto;
            size_t used=strlen(out.label);
            snprintf(out.label+used,sizeof out.label-used,"%s%s",out.count ? "+" : "",part);
            out.button[out.count++]=button;
        }
        part=next;
    }
    return out;
}

static PadBinding pad_setting(const wchar_t *file, const wchar_t *key)
{
    wchar_t value[128];
    char text[128];
    if (!read_setting_text(file,L"Controller",key,value,ARRAYSIZE(value)) ||
        !WideCharToMultiByte(CP_UTF8,0,value,-1,text,sizeof text,NULL,NULL)) return pad_auto;
    return parse_pad(text);
}
