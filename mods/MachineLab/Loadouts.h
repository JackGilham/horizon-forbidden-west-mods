#pragma once
#include "Catalogue.h"
#include "Build.h"

typedef struct {
    int machine;
    char part[16], mode[16], damage[16];
    bool beam;
    int burst;
} LabWeapon;
typedef struct { int machine; char mode[16], part[16]; } LabMode;
typedef struct { char program[16], loose[16]; bool pickup; } LabGraph;
typedef struct { char part[16], series[16], override_id[16]; unsigned graph; } LabTear;
#include "LoadoutCatalogue.h"

static inline const LabWeapon *lab_weapon(int machine, const char part[16])
{
    for (size_t i=0;i<ARRAYSIZE(lab_weapons);++i)
        if (lab_weapons[i].machine==machine && !memcmp(part,lab_weapons[i].part,16)) return lab_weapons+i;
    return NULL;
}

static inline const LabWeapon *donor_weapon(int choice)
{
    if (choice<=0 || choice>LAB_DONOR_COUNT) return NULL;
    const LabDonor *d=&lab_donors[choice-1];
    return lab_weapon(d->machine,d->part);
}

static inline const LabTear *lab_tear(const char part[16])
{
    size_t lo=0, hi=ARRAYSIZE(lab_tears);
    while (lo<hi) {
        size_t mid=lo+(hi-lo)/2;
        int cmp=memcmp(part,lab_tears[mid].part,16);
        if (!cmp) return &lab_tears[mid];
        if (cmp<0) hi=mid;
        else lo=mid+1;
    }
    return NULL;
}

static inline const LabTear *donor_drop(const char part[16])
{
    const LabTear *profile=lab_tear(part);
    return profile && lab_graphs[profile->graph].pickup ? profile : NULL;
}
