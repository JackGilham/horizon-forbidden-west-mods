#pragma once

/* The native Quick Swap uses weapon sector AND ammo. Keep the actual item
   across page switches; another weapon can occupy the same sector. */
typedef struct { int sector, ammo; } NativePick;
typedef struct { ItemId weapon; int ammo; } WeaponPick;
typedef struct { WeaponPick marked, previous, current; } PageQuickSwap;
enum { MARKED_PICK=0x74, PREVIOUS_PICK=0x7c, CURRENT_PICK=0x84, MAX_AMMO_SLOTS=64 };

static WeaponPick read_pick(Object controller,int offset,const Loadout *page)
{
    NativePick pick;
    memcpy(&pick,controller+offset,sizeof pick);
    if (pick.sector>=0 && pick.sector<WHEEL_SLOTS && pick.ammo>=0 && pick.ammo<MAX_AMMO_SLOTS &&
        !equal_id(&page->slot[pick.sector],&empty_id))
        return (WeaponPick){page->slot[pick.sector],pick.ammo};
    return (WeaponPick){0};
}

static NativePick native_pick(const Loadout *page,const WeaponPick *pick)
{
    if (!equal_id(&pick->weapon,&empty_id))
        for (int i=0;i<WHEEL_SLOTS;++i)
            if (equal_id(&page->slot[i],&pick->weapon)) return (NativePick){i,pick->ammo};
    return (NativePick){-1,-1};
}

static PageQuickSwap native_history(Object controller,const Loadout *page)
{
    return (PageQuickSwap){read_pick(controller,MARKED_PICK,page),
                           read_pick(controller,PREVIOUS_PICK,page),read_pick(controller,CURRENT_PICK,page)};
}

/* SetQuickSwapTargetEnabled (0x15ae2f0) uses the active local profile
   and its 0x1d0-byte settings row. Only read its preference. */
static bool quick_swap_enabled(void)
{
    Object profile=ref_at(game,0x89581c0), settings=ref_at(game,0x89581d0);
    if (!profile || !settings) return false;
    int player=*(int *)(profile+0x488);
    Object rows=ref_at(settings,0x118);
    int count=*(int *)(settings+0x110);
    return rows && player>=0 && player<count && count<=*(int *)(settings+0x114) &&
           rows[(size_t)player*0x1d0+0x180]!=0;
}
