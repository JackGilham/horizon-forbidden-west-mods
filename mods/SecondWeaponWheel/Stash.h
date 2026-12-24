#pragma once

static bool (*stock_deposit)(Object,Object *,int);

/* Keep only the transferred UUID and the identity of its play session. The
   game's deposit operation consumes its item reference on every exit. */
static SRWLOCK deposits_lock=SRWLOCK_INIT;
static Deposit *deposits;
static _Atomic bool have_deposits;
static ULONGLONG retry_deposits_at;

static Object local_stash_owner(Object overflow)
{
    Object player=local_player(0), actor=player ? ref_at(player,0x48) : NULL;
    return actor && overflow && component(actor+0xa0,game+0x21e3620)==overflow &&
           ref_at(overflow,0x48)==actor ? actor : NULL;
}

static bool bind_stash(Object actor,const Deposit *proof)
{
    Object equipment=component(actor+0xa0,game+0x21e7310);
    Object ctrl=component(actor+0xa0,game+0x21e6c30);
    if (!ctrl || !equipment || !stable_context(actor,equipment)) return false;
    player_context(ctrl,actor,equipment);
    ItemId anchor=melee_anchor(actor,equipment);
    bool provisional=session.index<0 && library.count && (proof || (!session.checked_stash && stash_map(actor)));
    return (session.bound && !provisional && equal_id(&session.pair.anchor,&anchor)) ||
           get_pair(actor,equipment,proof);
}

static bool clear_session_stored(const StoredItems *stored,const Deposit *deposited)
{
    WheelPair next=session.pair;
    if (!clear_stored(&next,stored,deposited)) return false;
    unsigned page=next.active;
    if (memcmp(&next.page[page],&session.pair.page[page],sizeof(Loadout))) {
        next.quick[page]=capture_quick(&session.pair);
        prune_quick_picks(&next);
        restore_quick(&next);
    }
    session.pair=next;
    return true;
}

static bool reconcile_stash(Object actor)
{
    StoredItems stored=stored_items(actor);
    bool changed=clear_session_stored(&stored,NULL);
    if (stored.count) session.checked_stash=true;
    free(stored.items);
    return (changed || session.dirty) && save_layout_changes();
}

/* An inventory rebuild can run inside a wheel operation. Defer confirmed
   transfers until its edit has finished, even if the item is withdrawn in
   the meantime. Neither lock is held across the native transfer. */
static void drain_deposits(void)
{
    if (!have_deposits || GetTickCount64()<retry_deposits_at) return;
    AcquireSRWLockExclusive(&deposits_lock);
    Deposit *list=deposits;
    deposits=NULL;
    have_deposits=false;
    ReleaseSRWLockExclusive(&deposits_lock);
    Object player=local_player(0), actor=player ? ref_at(player,0x48) : NULL;
    Deposit **tail=&list;
    while (*tail) {
        Deposit *event=*tail;
        if (event->generation!=load_generation || (actor && (actor!=event->actor ||
            memcmp(actor+8,&event->owner,sizeof(ItemId))))) {
            *tail=event->next;
            free(event);
        } else tail=&event->next;
    }
    if (!list) return;
    if (actor && bind_stash(actor,list)) {
        if (clear_session_stored(NULL,list) || session.dirty) save_layout_changes();
        while (list) {
            Deposit *next=list->next;
            free(list);
            list=next;
        }
    } else {
        retry_deposits_at=GetTickCount64()+100;
        AcquireSRWLockExclusive(&deposits_lock);
        *tail=deposits;
        deposits=list;
        have_deposits=true;
        ReleaseSRWLockExclusive(&deposits_lock);
    }
}

static bool take_wheel_lock(void)
{
    if (!TryAcquireSRWLockExclusive(&wheel_lock)) return false;
    drain_deposits();
    return true;
}

static void leave_wheel_lock(void)
{
    drain_deposits();
    ReleaseSRWLockExclusive(&wheel_lock);
}

static void stash_open(Object overflow)
{
    Object actor=local_stash_owner(overflow);
    if (!actor || !take_wheel_lock()) return;
    if (bind_stash(actor,NULL) && (!session.checked_stash || session.dirty)) reconcile_stash(actor);
    leave_wheel_lock();
}

/* Count exact instance IDs in a complete native map. A type match or an
   inconsistent view during a transfer is insufficient evidence to clear slots. */
static int instance_count(const InventoryMap *map,const ItemId *id)
{
    if (!map || map->used<0 || map->capacity<map->used || map->capacity>65536 ||
        (map->capacity && !map->slots)) return -1;
    int seen=0, matches=0;
    for (int i=0;i<map->capacity;++i) {
        const InventorySlot *slot=&map->slots[i];
        if (!slot->hash) continue;
        if (!slot->item || ++seen>map->used) return -1;
        if (!memcmp(slot->item+8,id,sizeof *id)) ++matches;
    }
    return seen==map->used ? matches : -1;
}

/* A sold weapon is absent from a complete bag. Empty its slot so the rest of
   the page stays usable. A weapon still in the bag, or a bag that cannot be
   read in full, keeps every assignment. */
static bool clear_missing(Object actor,WheelPair *pair,unsigned page)
{
    Object carried=component(actor+0xa0,game+0x21e41d0);
    if (!carried) return false;
    Deposit missing[WHEEL_SLOTS], *list=NULL;
    for (int i=0;i<WHEEL_SLOTS;++i) {
        const ItemId *id=&pair->page[page].slot[i];
        if (equal_id(id,&empty_id) || instance_count((const InventoryMap *)(carried+0x60),id)!=0) continue;
        missing[i]=(Deposit){.weapon=*id,.next=list};
        list=&missing[i];
    }
    return list && clear_stored(pair,NULL,list);
}

static bool deposit_weapon(Object overflow,Object *ref,int quantity)
{
    Deposit event={.generation=load_generation};
    Object actor=ready ? local_stash_owner(overflow) : NULL;
    Object item=actor && ref ? *ref : NULL;
    if (owned_weapon(actor,item) && (quantity<=0 || quantity>=*(int *)(item+0x50))) {
        event.actor=actor;
        memcpy(&event.owner,actor+8,sizeof(ItemId));
        memcpy(&event.weapon,item+8,sizeof(ItemId));
    }
    bool accepted=stock_deposit(overflow,ref,quantity);
    if (!accepted || !event.actor || equal_id(&event.weapon,&empty_id) || event.generation!=load_generation ||
        local_stash_owner(overflow)!=actor || memcmp(actor+8,&event.owner,sizeof(ItemId))) return accepted;
    Object carried=component(actor+0xa0,game+0x21e41d0);
    if (!carried || instance_count((const InventoryMap *)(overflow+0x58),&event.weapon)!=1 ||
        instance_count((const InventoryMap *)(carried+0x60),&event.weapon)!=0) return accepted;
    Deposit *delayed=malloc(sizeof *delayed);
    if (delayed) {
        *delayed=event;
        AcquireSRWLockExclusive(&deposits_lock);
        delayed->next=deposits;
        deposits=delayed;
        have_deposits=true;
        ReleaseSRWLockExclusive(&deposits_lock);
        if (take_wheel_lock()) leave_wheel_lock();
    } else write_mod_status("Could not queue stash transfer. Recheck the stash before withdrawal.\r\n",TRUE);
    return accepted;
}
