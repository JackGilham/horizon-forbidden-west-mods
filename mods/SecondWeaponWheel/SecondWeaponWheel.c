#define MOD_LOG_NAME L"HFW-SecondWeaponWheel.log"
#include "../GameBuild.h"
#include "../Inventory.h"
#include "../WheelBinding.h"
#include <MinHook.h>
#include <stddef.h>
#include <stdlib.h>

static Object game;
#include "Equipment.h"
#include "QuickSwap.h"
#include "Library.h"
#include "PageHud.h"

static Binding toggle[2];
static void (*stock_button)(Object, Object);
static void (*stock_gather)(Object, Object, BYTE, bool);
static void (*stock_load)(Object);
static void (*stock_selection)(Object);
static bool (*stock_wield_check)(Object);
static _Atomic(Object) mouse_release_controller;
static volatile LONG load_generation;
static _Atomic bool ready, pending;
static _Atomic unsigned settling_selection;
static unsigned selection_revision;
static SRWLOCK wheel_lock = SRWLOCK_INIT;
static const uint64_t closed = UINT64_C(0xffefffffffffffff);
static struct {
    Object actor, controller, equipment;
    ItemId owner;
    LONG generation;
    uint64_t opened;
    bool down, pad, recovery, bound, dirty, checked_stash, migrating;
    ULONGLONG retry_at;
    WheelPair pair;
    int index;
    const char *notice;
} session;

/* Stock Inventory can rebuild its model inside an equipment operation. Publish
   the layouts separately so reading cards never waits on assignment or disk. */
static SRWLOCK card_state_lock = SRWLOCK_INIT;
static Library card_history;
static struct {
    Object actor, equipment;
    ItemId owner;
    LONG generation;
    WheelPair pair;
    bool assigning;
    unsigned revision;
} card_state;

static void publish_cards(const WheelPair *pair, bool assigning)
{
    AcquireSRWLockExclusive(&card_state_lock);
    card_state.actor=session.actor;
    card_state.equipment=session.equipment;
    card_state.owner=session.owner;
    card_state.generation=session.generation;
    card_state.pair=*pair;
    card_state.assigning=assigning;
    ++card_state.revision;
    if (session.index >= 0) {
        card_history.pairs[session.index]=*pair;
        card_history.count=library.count;
    }
    ReleaseSRWLockExclusive(&card_state_lock);
}

static bool foreground(void)
{
    DWORD pid = 0;
    HWND window = GetForegroundWindow();
    return window && GetWindowThreadProcessId(window, &pid) && pid == GetCurrentProcessId();
}

/* On normal wheel release, stock skips selecting the hovered entity when
   its sector AND ammo numbers equal Current. A gameplay page switch can
   replace that sector's weapon without changing either number. */
static bool needs_mouse_release(Object ctrl,const void *caller)
{
    if (caller!=game+0x122b3d9 || mouse_release_controller!=ctrl ||
        *(uint64_t *)(ctrl+0x98)!=closed || !foreground()) return false;
    int sector=*(int *)(ctrl+0x8c);
    Object *entities=(Object *)ref_at(ctrl,0xc0);
    if (sector<0 || sector>=WHEEL_SLOTS || !entities || *(int *)(ctrl+0xb8)!=WHEEL_SLOTS ||
        *(int *)(ctrl+0xbc)<WHEEL_SLOTS || !entities[sector]) return false;
    Object actor=ref_at(ctrl,0x48);
    if (!actor) return false;
    AcquireSRWLockShared(&card_state_lock);
    Object equipment=card_state.equipment;
    bool bound=!card_state.assigning && card_state.generation==load_generation &&
               card_state.actor==actor && !memcmp(actor+8,&card_state.owner,sizeof(ItemId));
    ItemId wanted=card_state.pair.page[card_state.pair.active].slot[sector];
    ReleaseSRWLockShared(&card_state_lock);
    if (!bound || !equipment || equal_id(&wanted,&empty_id) || !stable_context(actor,equipment)) return false;
    int count=0;
    Object *row=equipment_group(equipment,WEAPON_GROUP,&count);
    if (!row || count!=WHEEL_SLOTS || !owned_weapon(actor,row[sector]) ||
        memcmp(row[sector]+8,&wanted,sizeof wanted) || ref_at(row[sector],0x88)!=entities[sector]) return false;
    Object wield=component(actor+0xa0,game+0x21ff780);
    if (!wield) return false;
    Object pending_item=ref_at(wield,0x60);
    return entities[sector]!=(pending_item ? pending_item : ref_at(wield,0x58));
}

static __attribute__((noinline)) bool wield_check(Object ctrl)
{
    return stock_wield_check(ctrl) || needs_mouse_release(ctrl,__builtin_return_address(0));
}

static void finish_mouse_release(Object ctrl,const void *caller)
{
    /* The dispatcher runs this tail after every closed action, including
       cancel. Other calls to stock_selection may occur before release. */
    if (caller==game+0x122b98a && mouse_release_controller==ctrl) mouse_release_controller=NULL;
}

static void feedback(const char *display, const char *log)
{
    session.notice = display;
    write_mod_status(log, TRUE);
}

static bool player_context(Object ctrl, Object actor, Object equipment)
{
    LONG epoch = load_generation;
    if (epoch == session.generation && actor == session.actor && ctrl == session.controller &&
        equipment == session.equipment && !memcmp(&session.owner, actor+8, sizeof(ItemId))) return false;
    ZeroMemory(&session, sizeof session);
    session.controller = ctrl;
    session.actor = actor;
    session.equipment = equipment;
    session.generation = epoch;
    session.opened = closed;
    pending = false;
    mouse_release_controller=NULL;
    settling_selection = false;
    memcpy(&session.owner, actor+8, sizeof(ItemId));
    return true;
}

static bool save_layout_changes(void)
{
    session.dirty=session.index>=0 && !store_pair(&session.index,&session.pair);
    publish_cards(&session.pair,session.recovery);
    if (session.dirty) feedback("Could not save wheel", "Could not persist edited wheel slots. Will retry.\r\n");
    return !session.dirty;
}

/* While native equipment is being replaced, the numeric current/previous
   still describe the old six sectors. A second page flip can happen before
   the game observes the newly wielded weapon (particularly in Inventory). */
static PageQuickSwap capture_quick(const WheelPair *pair)
{
    const Loadout *page=&pair->page[pair->active];
    if (!settling_selection) return native_history(session.controller,page);
    PageQuickSwap quick=pair->quick[pair->active];
    quick.marked=read_pick(session.controller,MARKED_PICK,page);
    return quick;
}

static void restore_quick(const WheelPair *pair)
{
    const Loadout *page=&pair->page[pair->active];
    const PageQuickSwap *quick=&pair->quick[pair->active];
    NativePick picks[]={native_pick(page,&quick->marked),native_pick(page,&quick->previous)};
    if (picks[0].sector>=0 && !quick_swap_enabled()) picks[0]=(NativePick){-1,-1};
    memcpy(session.controller+MARKED_PICK,picks,sizeof picks);
    if (++selection_revision==0) ++selection_revision;
    settling_selection=selection_revision;
}

/* Stock measures the actually wielded instance after equipment changes,
   then copies the old numeric current into previous. Reconcile that one
   transition by identity. Subsequent weapon and ammo changes stay native. */
static void update_selection(Object ctrl)
{
    finish_mouse_release(ctrl,__builtin_return_address(0));
    unsigned revision=settling_selection;
    stock_selection(ctrl);
    if (!revision || !TryAcquireSRWLockExclusive(&wheel_lock)) return;
    if (revision==settling_selection && ctrl==session.controller && session.bound && !session.recovery &&
        session.generation==load_generation && ref_at(ctrl,0x48)==session.actor &&
        equal_id(&session.owner,(const ItemId *)(session.actor+8))) {
        const Loadout *page=&session.pair.page[session.pair.active];
        const PageQuickSwap *quick=&session.pair.quick[session.pair.active];
        WeaponPick current=read_pick(ctrl,CURRENT_PICK,page);
        bool wielding=!equal_id(&current.weapon,&empty_id);
        bool remembered=!equal_id(&quick->current.weapon,&empty_id);
        const WeaponPick *previous=&quick->previous;
        if (remembered && memcmp(&quick->current,&current,sizeof current) &&
            (equal_id(&previous->weapon,&empty_id) || !memcmp(previous,&current,sizeof current)))
            previous=&quick->current;
        NativePick pick=native_pick(page,previous);
        bool changed=memcmp(ctrl+PREVIOUS_PICK,&pick,sizeof pick)!=0;
        /* A transient empty hand must not consume a remembered history. */
        bool settled=wielding || (!remembered && equal_id(&quick->previous.weapon,&empty_id));
        if ((changed || settled) && stable_context(session.actor,session.equipment)) {
            if (changed) memcpy(ctrl+PREVIOUS_PICK,&pick,sizeof pick);
            if (settled) settling_selection=false;
        }
    }
    ReleaseSRWLockExclusive(&wheel_lock);
}

static bool get_pair(Object actor, Object equipment, const Deposit *deposited)
{
    Loadout live;
    if (!snapshot(actor, equipment, &live)) return false;
    ItemId anchor = melee_anchor(actor, equipment);
    WheelPair pair = {.anchor=anchor, .page={[0]=live}};
    StoredItems stored=library.count ? stored_items(actor) : (StoredItems){0};
    int index=-1;
    /* Another history entry can resemble the intermediate native slots
       after only part of an upgrade succeeds. Finish the identified record. */
    if (session.migrating && equal_id(&session.pair.anchor,&anchor)) {
        WheelPair candidate=session.pair;
        clear_stored(&candidate,&stored,deposited);
        WheelPair observed=pair;
        clear_stored(&observed,&stored,deposited);
        if (matches_old_second(&candidate,&observed.page[0]) ||
            !memcmp(&candidate.page[1],&observed.page[0],sizeof live)) {
            pair=candidate;
            index=session.index;
        }
    }
    session.migrating=false;
    if (index<0) index=match_pair(&library,actor,&live,&anchor,&stored,deposited,&pair);
    if (index==-1) clear_stored(&pair,&stored,deposited);
    session.checked_stash=stored.count!=0;
    free(stored.items);
    if (index == -2) {
        session.bound = false;
        session.notice = "Assign a distinctive weapon in Inventory";
        return false;
    }
    bool filtered=memcmp(&pair.page[pair.active],&live,sizeof live) ||
        (index>=0 && memcmp(&pair.page[pair.active],&library.pairs[index].page[pair.active],sizeof live));
    if (filtered) {
        pair.quick[pair.active]=native_history(session.controller,&live);
        prune_quick_picks(&pair);
    }
    if (session.index!=index || session.pair.active!=pair.active || !equal_id(&session.pair.anchor,&anchor))
        settling_selection=false;
    session.pair = pair;
    session.index = index;
    /* A v1 game save on II can still physically equip a weapon now owned
       by I. Only retire recorded duplicates in their original II sectors. */
    if (index>=0 && pair.active==1 && matches_old_second(&pair,&live) &&
        memcmp(&live,&pair.page[1],sizeof live)) {
        session.bound=false;
        session.migrating=true;
        publish_cards(&pair,true);
        for (int i=0;i<WHEEL_SLOTS;++i) {
            if (equal_id(&live.slot[i],&pair.page[1].slot[i])) continue;
            int count=0;
            Object *row=equipment_group(equipment,WEAPON_GROUP,&count);
            if (!row || count!=WHEEL_SLOTS || !stable_context(actor,equipment) ||
                !owned_weapon(actor,row[i]) || item_index(equipment,row[i])!=i ||
                memcmp(row[i]+8,&live.slot[i],sizeof(ItemId))) return false;
            unequip(equipment,row[i],true);
        }
        if (!stable_context(actor,equipment) || !snapshot(actor,equipment,&live) ||
            memcmp(&live,&pair.page[1],sizeof live)) return false;
    }
    session.bound = true;
    session.migrating=false;
    if (filtered) restore_quick(&pair);
    if (index>=0 && (upgrade_pending || memcmp(&pair.old_second,&library.pairs[index].old_second,sizeof(Loadout)) ||
        memcmp(pair.page,library.pairs[index].page,sizeof pair.page))) return save_layout_changes();
    publish_cards(&pair,false);
    return true;
}

static bool synchronize_edit(Object actor, Object equipment,const PageQuickSwap *before)
{
    if (!session.bound) return get_pair(actor, equipment,NULL);
    if (session.dirty && !save_layout_changes()) return false;
    if (session.recovery) return true;
    if (session.index<0 && library.count && !session.checked_stash && stash_map(actor))
        return get_pair(actor,equipment,NULL);
    Loadout live;
    if (!snapshot(actor, equipment, &live)) return false;
    ItemId anchor = melee_anchor(actor, equipment);
    if (!equal_id(&anchor, &session.pair.anchor)) return get_pair(actor, equipment,NULL);
    if (!memcmp(&live, &session.pair.page[session.pair.active], sizeof live)) return true;
    ItemHints hints;
    if (!resolve_bank(actor,&live,&hints)) return false;
    session.pair.quick[session.pair.active]=before ? *before : capture_quick(&session.pair);
    claim_equipped(&session.pair,&live);
    restore_quick(&session.pair);
    return save_layout_changes();
}

static bool synchronize(Object actor, Object equipment)
{
    return synchronize_edit(actor,equipment,NULL);
}

#include "Stash.h"

static bool switch_wheel(Object actor, Object equipment)
{
    if (!stable_context(actor, equipment)) {
        feedback("Loadout locked", "Switch blocked by fixed loadout or player transition.\r\n");
        return false;
    }
    if (session.recovery) {
        bool touched = false;
        const Loadout *original = &session.pair.page[session.pair.active];
        ItemHints hints;
        if (resolve_bank(actor, original, &hints) &&
            assign_bank(actor, equipment, original, &hints, &touched)) {
            session.recovery = false;
            restore_quick(&session.pair);
            publish_cards(&session.pair,false);
            feedback("Wheel restored", "The original wheel was restored.\r\n");
        } else feedback("Restore weapons in Inventory", "The original wheel still needs recovery.\r\n");
        return false;
    }
    if (!synchronize(actor, equipment)) return false;
    Loadout before;
    if (!snapshot(actor, equipment, &before)) return false;
    WheelPair next = session.pair;
    unsigned target = next.active ^ 1;
    claim_equipped(&next,&before);
    int count = 0;
    Object *row = equipment_group(equipment, WEAPON_GROUP, &count);
    if (!row || count != WHEEL_SLOTS) return false;
    for (int i = 0; i < count; ++i) {
        if (row[i] && (!owned_weapon(actor, row[i]) || item_index(equipment, row[i]) != i)) {
            feedback("Weapons are still loading", "Source weapon is pending native assignment.\r\n");
            return false;
        }
    }
    ItemHints destinations, restore;
    bool resolved=resolve_bank(actor,&next.page[target],&destinations);
    if (!resolved && reconcile_stash(actor)) {
        next=session.pair;
        claim_equipped(&next,&before);
        resolved=resolve_bank(actor,&next.page[target],&destinations);
    }
    if (session.dirty) return false;
    if (!resolved && clear_missing(actor,&next,target))
        resolved=resolve_bank(actor,&next.page[target],&destinations);
    if (!resolved || !resolve_bank(actor, &before, &restore)) {
        feedback("A saved weapon is unavailable", "Could not resolve every carried weapon by instance ID.\r\n");
        return false;
    }
    unsigned source = next.active;
    next.quick[source]=capture_quick(&next);
    next.active = target;
    if (!store_pair(&session.index, &next)) {
        feedback("Could not save wheel", "Could not persist both layouts. Switch cancelled.\r\n");
        return false;
    }
    publish_cards(&next,true);
    bool touched = false;
    if (assign_bank(actor, equipment, &next.page[target], &destinations, &touched)) {
        session.pair = next;
        restore_quick(&next);
        publish_cards(&next,false);
        feedback(NULL, target ? "Switched to wheel II.\r\n" : "Switched to wheel I.\r\n");
        return true;
    }
    next.active = source;
    session.pair = next;
    publish_cards(&next,true);
    bool restored = !touched || (stable_context(actor, equipment) && resolve_bank(actor, &before, &restore) &&
                                 assign_bank(actor, equipment, &before, &restore, &touched));
    session.recovery = !restored;
    if (restored && touched) restore_quick(&next);
    publish_cards(&next,!restored);
    if (!store_pair(&session.index, &next))
        write_mod_status("Could not persist the source-page indicator after a rejected switch.\r\n", TRUE);
    feedback(restored ? "Weapon change unavailable" : "Press again to restore wheel",
             restored ? "Native assignment declined. Source wheel retained.\r\n" :
                        "Incomplete native assignment. Retained both layouts for recovery.\r\n");
    return false;
}

/* Called only on a fresh edge in the stock visible-wheel path. Apply on
   its next native equipment query so stock builds BOTH its gameplay entity
   array and HUD from live items. No previous-frame entity is inserted. */
static void apply_pending(Object equipment, BYTE group, bool holes)
{
    pending = false;
    Object player = local_player(0);
    Object actor = player ? ref_at(player, 0x48) : NULL;
    if (!actor || actor != session.actor || equipment != session.equipment ||
        memcmp(&session.owner, actor+8, sizeof(ItemId)) || session.generation != load_generation ||
        group != WEAPON_GROUP || !holes || !foreground()) return;
    Object ctrl = component(actor + 0xa0, game + 0x21e6c30);
    if (ctrl && ctrl == session.controller && *(uint64_t *)(ctrl+0x98) == session.opened &&
        ctrl[0xd9] && !ctrl[0xa0] && switch_wheel(actor,equipment))
        mouse_release_controller=session.pad ? NULL : ctrl;
}

static __attribute__((noinline)) void gather(Object equipment, Object out, BYTE group, bool holes)
{
    if (ready && __builtin_return_address(0) == game + 0x1226427 && pending &&
        take_wheel_lock()) {
        apply_pending(equipment, group, holes);
        leave_wheel_lock();
    }
    stock_gather(equipment, out, group, holes);
}

static void on_button(Object ctrl, Object input)
{
    uint64_t opened = *(uint64_t *)(ctrl+0x98);
    if (!input || opened == closed || ctrl[0xa0] || !foreground()) {
        if (mouse_release_controller==ctrl) mouse_release_controller=NULL;
        session.opened = closed;
        pending = false;
        return;
    }
    Object player = local_player(0);
    Object actor = ref_at(ctrl, 0x48);
    if (!player || !actor || ref_at(player, 0x48) != actor) return;
    bool new_world = load_generation != session.generation || ctrl != session.controller ||
                     actor != session.actor || memcmp(&session.owner, actor+8, sizeof(ItemId));
    bool fresh = new_world || opened != session.opened;
    if (fresh) {
        Object equipment = component(actor + 0xa0, game + 0x21e7310);
        if (!equipment) return;
        player_context(ctrl, actor, equipment);
    }
    Object sample = input + 0x4640;
    bool pad = !sample[0x1b8];
    if ((fresh || pad) && mouse_release_controller==ctrl) mouse_release_controller=NULL;
    const Binding *button = &toggle[pad];
    bool down = held(sample, button);
    bool pressed = !fresh && pad == session.pad && !session.down && down;
    session.pad = pad;
    session.down = down;
    session.opened = opened;
    ULONGLONG now = GetTickCount64();
    bool shown = page_hud(ctrl, now, fresh);
    if (fresh || pressed || !session.bound) {
        if (!fresh && !pressed && now<session.retry_at) return;
        Object equipment = component(actor + 0xa0, game + 0x21e7310);
        if (!equipment || !stable_context(actor, equipment)) {
            if (pressed && shown) wheel_notice("Loadout locked", now);
            return;
        }
        if (equipment != session.equipment) session.bound = session.recovery = false;
        session.equipment = equipment;
        if (!synchronize(actor, equipment)) {
            session.retry_at=now+500;
            if (shown && session.notice) { wheel_notice(session.notice, now); session.notice = NULL; }
            return;
        }
    }
    if (shown) paint_page(session.pair.active, now, !fresh);
    if (shown && session.notice) {
        wheel_notice(session.notice, now);
        session.notice = NULL;
    }
    if (pressed) {
        pending = true;
        /* Stock physical claim, released by the game's own input manager. */
        for (unsigned i = 0; i < ARRAYSIZE(button->code); ++i) {
            int code = button->code[i];
            if (code < 0 || !sample[0x20+code]) continue;
            Object claim = input + 0x2aa8 + 24 * code;
            claim[0] = 3;
            *(Object *)(claim+8) = NULL;
            claim[0x10] = 0;
        }
    }
}

static void wheel_button(Object ctrl, Object input)
{
    if (ready && take_wheel_lock()) {
        on_button(ctrl, input);
        leave_wheel_lock();
    }
    stock_button(ctrl, input);
}

static void load_game(Object context)
{
    InterlockedIncrement(&load_generation);
    mouse_release_controller=NULL;
    settling_selection=false;
    stock_load(context);
}

#include "AssignmentPicker.h"
#include "InventoryCards.h"

static bool matching_sites(Object image)
{
    return picker_sites(image) && card_sites(image) &&
           !memcmp(image+0x1225e40,"\x40\x53\x48\x83\xec\x20\x48\x8b\x99\xf0\x00\x00\x00",13) &&
           !memcmp(image+0x122b238,"\x4c\x8b\x40\x60\x4c\x8b\x48\x58\x4d\x85\xc0\x49\x8b\xc1\x49\x0f\x45\xc0",18) &&
           !memcmp(image+0x122b3d4,"\xe8\x67\xaa\xff\xff\x84\xc0\x75\x0a",9) &&
           !memcmp(image+0x122b985,"\xe8\xe6\xf4\xff\xff",5) &&
           !memcmp(image+0x15ae2f5,"\x48\x8b\x05\xc4\x9e\x3a\x07\x4c\x8b\x15\xcd\x9e\x3a\x07",14) &&
           !memcmp(image+0x122ae70,"\x40\x53\x56\x57\x41\x57\x48\x83\xec\x48",10) &&
           !memcmp(image+0x122b0fa,"\x49\x89\x47\x7c\x48\x8b\x44\x24\x70\x49\x89\x87\x84\x00\x00\x00",16) &&
           !memcmp(image+0x1228029,"\x48\x89\x47\x74",4) &&
           !memcmp(image+0x1226422, "\xe8\x69\xab\x00\x00\x33\xd2\x48\x8d\x8f\xb8\x00\x00\x00",14) &&
           !memcmp(image+0x120d5b0,"\x48\x89\x4c\x24\x08\x53\x55\x56\x41\x57",10) &&
           !memcmp(image+0x1226bd3, "\xe8\xc8\x12\x00\x00",5) &&
           !memcmp(image+0x1227ea0, "\x40\x56\x57\x48\x83\xec\x38",7) &&
           !memcmp(image+0x1230f90, "\x48\x89\x5c\x24\x08\x48\x89\x6c\x24\x10",10) &&
           !memcmp(image+0x12300a0, "\x40\x53\x55\x57\x41\x55\x41\x56",8) &&
           !memcmp(image+0x12306c0, "\x48\x89\x5c\x24\x10\x48\x89\x6c\x24\x20",10) &&
           !memcmp(image+0x158712c, "\x45\x33\xc9\xe8\x6c\x8f\xca\xff",8) &&
           !memcmp(image+0x134b340, "\x48\x89\x5c\x24\x08\x57\x48\x83\xec\x30",10);
}

static void start(void)
{
    if (game || !(game = supported_image())) return;
    if (!matching_sites(game)) { report("Second Weapon Wheel: required game sites differ.\r\n"); return; }
    toggle[0] = wheel_binding(L"SecondWeaponWheel.ini", false, L"Toggle", "L");
    toggle[1] = wheel_binding(L"SecondWeaponWheel.ini", true, L"Toggle", "RT");
    if (!open_library()) { report("Second Weapon Wheel: layout storage is locked, invalid or unavailable.\r\n"); return; }
    card_history = library;
    local_player = (void *)(game+0x9164b0); component = (void *)(game+0x8fa230);
    group_lookup = (void *)(game+0x68d990); item_index = (void *)(game+0x1230ab0);
    equip = (void *)(game+0x12300a0); unequip = (void *)(game+0x12306c0);
    hud_parts = (void *)(game+0x122df30); hud_find = (void *)(game+0x1438ff0);
    construct = (void *)(game+0x2034a0); add_child = (void *)(game+0x1447360);
    release = (void *)(game+0x2084c0); visible = (void *)(game+0x143ad30);
    make_string = (void *)(game+0x107750); release_string = (void *)(game+0x107850);
    set_text = (void *)(game+0x1441090);
    init_picker();
    menu_alloc = (void *)(game+0x1e6100); push_tag = (void *)(game+0xfe310);
    model_object = (void *)(game+0xd4a480); model_bool = (void *)(game+0xd4ce90);
    lookup_node = (void *)(game+0x3a1cf0);
    const struct { int rva; void *replacement; void **original; } hooks[] = {
        {0x1230f90, (void *)gather, (void **)&stock_gather},
        {0x1227ea0, (void *)wheel_button, (void **)&stock_button},
        {0x122ae70, (void *)update_selection, (void **)&stock_selection},
        {0x1225e40, (void *)wield_check, (void **)&stock_wield_check},
        {0x134b340, (void *)load_game, (void **)&stock_load},
        {0x3985a0, (void *)map_picker, (void **)&stock_map},
        {0x15870a0, (void *)assign_picker, (void **)&stock_assign},
        {0x15416e0, (void *)unassign_inventory, (void **)&stock_unassign},
        {0x15365e0, (void *)populate_cards, (void **)&stock_population},
        {0x15383d0, (void *)refresh_cards, (void **)&stock_equipped_refresh},
        {0x1582330, (void *)populate_stash_cards, (void **)&stock_stash_population},
        {0x15f3700, (void *)begin_trader_cards, (void **)&stock_trader_begin},
        {0x1550d20, (void *)populate_sell_cards, (void **)&stock_sell_population},
        {0x120d5b0, (void *)deposit_weapon, (void **)&stock_deposit},
        {0x384840, (void *)card_factory, (void **)&stock_factory}
    };
    MH_STATUS status = MH_Initialize();
    if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED) { report("Hook initialization failed.\r\n"); return; }
    unsigned created = 0;
    for (; created < ARRAYSIZE(hooks); ++created)
        if (MH_CreateHook(game+hooks[created].rva, hooks[created].replacement, hooks[created].original) != MH_OK) break;
    if (created == ARRAYSIZE(hooks)) {
        unsigned i = 0;
        while (i < created && MH_QueueEnableHook(game+hooks[i].rva) == MH_OK) ++i;
        if (i == created && MH_ApplyQueued() == MH_OK) {
            ready = true;
            report("Second Weapon Wheel 1.1.3 ready.\r\n");
            return;
        }
    }
    while (created) MH_RemoveHook(game+hooks[--created].rva);
    report("Second Weapon Wheel: hooks unavailable.\r\n");
}

__declspec(dllexport) void plugin_initialize(struct LoaderCallbacks *callbacks)
{
    if (callbacks) callbacks->on_win_main = start;
}
