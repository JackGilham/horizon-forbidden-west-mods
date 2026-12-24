#pragma once

/* Inventory, the carried side of the stash and the trader use separate
   instances of the same 110x110 prefab. Stored weapons have no wheel
   assignment. */
typedef struct { BYTE panel[16], font[16]; } CardArt;
static const CardArt grid_art[]={
    { /* Inventory 71865:8879 */
      {0x5c,0x4b,0x09,0x05,0x27,0xe0,0x33,0x69,0xa9,0x61,0x4d,0x7e,0xdf,0x7b,0x09,0xd7},
      {0xbf,0x84,0x4c,0x4f,0xb0,0x26,0x3b,0x24,0xb2,0x1a,0x5a,0x29,0x42,0x7a,0xba,0x1f} },
    { /* Stash, carried 72859:2046 */
      {0x4a,0xa2,0xe9,0x25,0xcf,0x1d,0x39,0xde,0x93,0xfa,0xe9,0x45,0x7c,0xe9,0x56,0x20},
      {0xd6,0xa2,0x43,0xd8,0xed,0x7b,0x30,0xad,0xbd,0x23,0x2e,0xfb,0x45,0x9e,0x0f,0x2f} },
    { /* Trader 39307:1897 */
      {0x14,0x4a,0x3e,0x9c,0xcc,0x8f,0x32,0xd2,0xb9,0xa6,0x07,0x10,0xa2,0x21,0xcb,0xf0},
      {0xa6,0x13,0xea,0x9a,0x21,0x43,0x36,0x1c,0xbf,0xae,0x6a,0x8f,0xad,0x02,0x07,0xe1} },
};
static const char badge_key[] = "second_weapon_wheel_slot";
static Object (*stock_factory)(Object,Object);
static void (*stock_population)(Object), (*stock_equipped_refresh)(Object), (*stock_stash_population)(Object);
static void (*stock_sell_population)(Object), (*stock_trader_begin)(Object,BYTE);
static void *(*menu_alloc)(size_t);
static void (*push_tag)(void *,Object);
static bool (*model_bool)(Object,Object,const BYTE *), (*model_object)(Object,Object,char **,Object *);
static Object (*lookup_node)(Object,char **,int);
typedef struct { int count, capacity; Object *items; } MenuRefs;

static bool valid_refs(const MenuRefs *a)
{
    return a->count>=0 && a->capacity>=a->count && a->count<=65536 && (!a->capacity || a->items);
}

static Object child_at(Object root, size_t at, int index)
{
    if (!root) return NULL;
    const MenuRefs *a = (const MenuRefs *)(root+at);
    return valid_refs(a) && index>=0 && index<a->count ? a->items[index] : NULL;
}

static Object make_ui_resource(int descriptor, BYTE id)
{
    Object r = construct(game+descriptor);
    if (r) {
        InterlockedIncrement((volatile LONG *)(r+0x18));
        memcpy(r+8,page_prefix,15);
        r[23]=id;
    }
    return r;
}

/* A MenuTextResource binds one XPath to an engine-owned string node. */
static Object numeral_binding(BYTE id,const char *key)
{
    Object binding=make_ui_resource(0x2007ad0,id);
    if (!binding) return NULL;
    Object query=menu_alloc(0x30);
    if (!query) { release(binding); return NULL; }
    ZeroMemory(query,0x30); /* Text operation, no next operator. */
    *(MenuRefs *)(binding+0x20)=(MenuRefs){1,1,(Object *)query};
    query[0x10]=3; /* Relative to the current model. */
    make_string((char **)(query+8),"");
    Object entry=menu_alloc(16);
    if (!entry) { release(binding); return NULL; }
    ZeroMemory(entry,16);
    make_string((char **)entry,key);
    *(int *)(entry+8)=-1;
    *(MenuRefs *)(query+0x18)=(MenuRefs){1,1,(Object *)entry};
    return binding;
}

/* Own each binding wrapper used by the new tag. The stock style classes
   themselves are shared resources and stay alive through these references. */
static Object copy_style_class(Object source,BYTE id)
{
    if (!source || ref_at(source,0)!=game+0x183e4f8) return NULL;
    Object value=ref_at(source,0x20);
    if (!value || ref_at(value,0)!=game+0x18438a8) return NULL;
    Object style=make_ui_resource(0x2008b20,id);
    if (style) retain_in(style,0x20,value);
    return style;
}

static Object copy_picker_style(Object source)
{
    if (!source || ref_at(source,0)!=game+0x183c7c8) return NULL;
    const MenuRefs *styles=(const MenuRefs *)(source+0x20);
    if (!valid_refs(styles) || styles->count!=5) return NULL;
    Object copy=make_ui_resource(0x2006840,62);
    if (!copy) return NULL;
    Object *items=menu_alloc(styles->count*sizeof *items);
    if (!items) { release(copy); return NULL; }
    MenuRefs *owned=(MenuRefs *)(copy+0x20);
    *owned=(MenuRefs){0,styles->count,items};
    for (int i=0;i<styles->count;++i) {
        items[i]=copy_style_class(styles->items[i],(BYTE)(63+i));
        if (!items[i]) { release(copy); return NULL; }
        ++owned->count;
    }
    return copy;
}

static void attach_numeral(Object tag,Object context,Object donor,Object controller)
{
    BYTE id=controller ? 60 : 40;
    MenuRefs *children=(MenuRefs *)(tag+0x20);
    if (!valid_refs(children)) return;
    for (int i=0;i<children->count;++i) {
        Object child=children->items[i];
        Object resource=child ? ref_at(child,0x50) : NULL;
        if (resource && resource[23]==id && !memcmp(resource+8,page_prefix,15)) return;
    }
    Object visual=make_ui_resource(0x2009830,id);
    if (!visual) return;
    Object source=ref_at(donor,0x40);
    Object style=controller ? copy_picker_style(source) : copy_style_class(source,50);
    if (!style) { release(visual); return; }
    retain_in(visual,0x40,style);
    release(style);
    Object binding=numeral_binding(id+1,controller ? picker_page_key : badge_key);
    if (!binding) { release(visual); return; }
    if (controller) retain_in(binding,0x30,controller);
    retain_in(visual,0x1d0,binding);
    release(binding);
    visual[0x84]=0;
    visual[0x70]=visual[0x7c]=1; /* Fit the numeral. */
    if (controller) {
        *(int *)(visual+0x114)=3; /* Center, middle in the 690x590 picker panel. */
        *(int *)(visual+0x118)=3;
        *(int *)(visual+0x1d8)=2; /* Centered text. */
        *(int *)(visual+0x64)=-70;
    } else {
        *(int *)(visual+0x114)=2; /* Right, top of an inventory card. */
        *(int *)(visual+0x118)=2;
        *(int *)(visual+0x14c)=30;
        *(int *)(visual+0x144)=1;
    }
    Object leaf=stock_factory(visual,context);
    if (leaf) {
        push_tag(children,leaf);
        *(Object *)(leaf+0x30)=tag;
    }
    release(visual);
}

/* The assignment layer has a central panel with the sector controller and
   a sibling prompt. Its heading supplies the font and centered text style. */
static const BYTE picker_panel_id[]={0x33,0xeb,0x73,0x5b,0xc1,0x3d,0x47,0xca,0x96,0x33,0xa4,0x28,0x45,0x76,0x03,0x16};
static const BYTE picker_controller_id[]={0x3e,0xda,0x99,0xc5,0x57,0x59,0x43,0x30,0x94,0xe2,0x55,0xef,0x09,0x4b,0x77,0x39};
static const BYTE picker_prompt_id[]={0xd2,0x2f,0xd8,0xd7,0x72,0xfb,0x45,0x7a,0xa5,0x0b,0x35,0x10,0x6f,0xb0,0x5b,0xdc};
static const BYTE picker_font_id[]={0xfa,0xcb,0x23,0x5a,0xb0,0xba,0x44,0x80,0xb8,0xa5,0xf6,0x9f,0x18,0x8e,0xfe,0xff};

static Object card_factory(Object panel,Object context)
{
    Object tag=stock_factory(panel,context);
    if (!ready || !tag || !panel) return tag;
    if (!memcmp(panel+8,picker_panel_id,16)) {
        Object ctrl=child_at(panel,0x1d0,0), prompt=child_at(panel,0x1d0,1);
        if (!ctrl || memcmp(ctrl+8,picker_controller_id,16) ||
            !prompt || memcmp(prompt+8,picker_prompt_id,16)) return tag;
        Object font=child_at(prompt,0x1d0,0);
        if (font && !memcmp(font+8,picker_font_id,16)) attach_numeral(tag,context,font,ctrl);
        return tag;
    }
    for (unsigned i=0;i<ARRAYSIZE(grid_art);++i) {
        if (memcmp(panel+8,grid_art[i].panel,16)) continue;
        Object font=child_at(child_at(child_at(panel,0x1d0,1),0x60,1),0x1d0,0);
        if (font && !memcmp(font+8,grid_art[i].font,16)) attach_numeral(tag,context,font,NULL);
        break;
    }
    return tag;
}

static bool read_card_loadout(Object equipment, WheelPair *pair)
{
    Object player=local_player(0), actor=player ? ref_at(player,0x48) : NULL;
    if (!actor || !equipment || !stable_context(actor,equipment)) return false;
    ItemId anchor=melee_anchor(actor,equipment);
    LONG generation=load_generation;
    Loadout live;
    for (;;) {
        AcquireSRWLockShared(&card_state_lock);
        bool bound=card_state.actor==actor && card_state.equipment==equipment &&
                   card_state.generation==generation && equal_id(&anchor,&card_state.pair.anchor) &&
                   !memcmp(actor+8,&card_state.owner,sizeof(ItemId));
        bool assigning=card_state.assigning;
        unsigned revision=card_state.revision;
        if (bound) *pair=card_state.pair;
        ReleaseSRWLockShared(&card_state_lock);
        /* Stock can request a redraw halfway through installing six items. */
        if (bound && assigning) return generation==load_generation;
        bool observed=snapshot(actor,equipment,&live);
        AcquireSRWLockShared(&card_state_lock);
        bool changed=revision!=card_state.revision;
        ReleaseSRWLockShared(&card_state_lock);
        if (generation!=load_generation) return false;
        if (changed) continue;
        if (!observed) return false;
        if (!bound) break;
        claim_equipped(pair,&live);
        return true;
    }
    /* Inventory can be the first screen opened after loading a save.
       Match its equipped slots against history without changing equipment. */
    *pair=(WheelPair){.anchor=anchor,.page={[0]=live}};
    Library history;
    AcquireSRWLockShared(&card_state_lock);
    memcpy(&history,&card_history,offsetof(Library,pairs)+card_history.count*sizeof(WheelPair));
    ReleaseSRWLockShared(&card_state_lock);
    bool ok=find_pair_in(&history,actor,&live,&anchor,pair)!=-2;
    return ok;
}

enum CardField { CARD_ITEM, RIGHT_CAPTION, STOCK_ICON, STOCK_VISIBLE, ROW_VISIBLE, CARD_FIELD_COUNT };
static const char *const card_fields[CARD_FIELD_COUNT]={
    [RIGHT_CAPTION]=badge_key, /* Each menu names its own CARD_ITEM key. */
    [STOCK_ICON]="special_icon", [STOCK_VISIBLE]="is_top_right_visible",
    [ROW_VISIBLE]="is_visible"
};

static void write_caption(Object model, Object card, char **key, const char *text)
{
    Object node=*text ? model_child(model,card,key,0) : lookup_node(card,key,0);
    if (!node) return;
    char *value=NULL;
    make_string(&value,text);
    if (value) { model_text(model,node,&value); release_string(&value); }
}

static void mark_card(Object model, Object card, const WheelPair *pair, Object icons, char **keys,bool preserve_stock)
{
    /* Grid padding retains inventoryItem when it reuses an old row. The
       stock builders explicitly set is_visible on occupied and padding rows. */
    if (pair) {
        Object visible_node=lookup_node(card,&keys[ROW_VISIBLE],0);
        if (!visible_node || *(int *)(visible_node+0x30)!=1 || !visible_node[0x20]) pair=NULL;
    }
    Object node=pair ? lookup_node(card,&keys[CARD_ITEM],0) : NULL;
    Object item=node && *(int *)(node+0x30)==5 ? ref_at(node,0x20) : NULL;
    Object texture=NULL;
    const char *numeral="";
    if (item && memcmp(item+8,&empty_id,sizeof(ItemId))) {
        for (unsigned page=0;page<2 && !texture;++page) {
            for (int i=0;i<WHEEL_SLOTS;++i) {
                const ItemId *id=&pair->page[page].slot[i];
                if (memcmp(item+8,id,sizeof *id)) continue;
                Object resource=item_resource(item);
                if (resource && !resource[0xd2] && resource[0xb0]==WEAPON_GROUP) {
                    texture=child_at(icons,0x20,i);
                    if (texture) numeral=page ? "II" : "I";
                }
                break;
            }
        }
    }
    /* HFW reuses content[group]/item[index] when changing Inventory tabs.
       Stock population resets visibility and writes the equipped outfit's
       check. Only remove a leftover weapon wedge from a previously marked
       row. The outfit check and Apply Look texture belong to the game. */
    if (!texture && !preserve_stock && icons && lookup_node(card,&keys[RIGHT_CAPTION],0)) {
        Object special=lookup_node(card,&keys[STOCK_ICON],0);
        Object old=special && *(int *)(special+0x30)==5 ? ref_at(special,0x20) : NULL;
        for (int i=0;old && i<WHEEL_SLOTS;++i) {
            if (old!=child_at(icons,0x20,i)) continue;
            Object visible_node=lookup_node(card,&keys[STOCK_VISIBLE],0), none=NULL;
            const BYTE hide=0;
            if (visible_node) model_bool(model,visible_node,&hide);
            model_object(model,card,&keys[STOCK_ICON],&none);
            break;
        }
    }
    write_caption(model,card,&keys[RIGHT_CAPTION],numeral);
    Object shown=texture ? model_child(model,card,&keys[STOCK_VISIBLE],0) : NULL;
    if (shown) {
        const BYTE yes=1;
        model_object(model,card,&keys[STOCK_ICON],&texture);
        model_bool(model,shown,&yes);
    }
}

/* A single linear pass over the same content/item children visited by stock
   RefreshEquippedWeapons. Child keys are engine UTF-8 strings. */
static void mark_grid(Object model, const char *item_key, const WheelPair *pair, Object icons, bool preserve_stock)
{
    const MenuRefs *root=(const MenuRefs *)(model+0x18);
    if (!valid_refs(root) || !root->count) return;
    char *keys[CARD_FIELD_COUNT]={0};
    for (int i=0;i<CARD_FIELD_COUNT;++i) make_string(&keys[i],i==CARD_ITEM ? item_key : card_fields[i]);
    for (int i=0;i<root->count;++i) {
        Object group=root->items[i];
        if (!group || !ref_at(group,0) || strcmp(*(char **)group,"content")) continue;
        const MenuRefs *rows=(const MenuRefs *)(group+0x10);
        if (!valid_refs(rows)) continue;
        for (int j=0;j<rows->count;++j) {
            Object card=rows->items[j];
            if (card && ref_at(card,0) && !strcmp(*(char **)card,"item"))
                mark_card(model,card,pair,icons,keys,preserve_stock);
        }
    }
    for (int i=0;i<CARD_FIELD_COUNT;++i) release_string(&keys[i]);
}

static void paint_cards(Object menu)
{
    if (!ready || !menu) return;
    WheelPair pair={0};
    /* Both native entry points finish their stock writes before we get here.
       Unavailable or unrecognised loadouts clear any recycled model labels. */
    bool weapons=menu[0x121]==0;
    Object config=ref_at(menu,0x50);
    bool known=weapons && read_card_loadout(ref_at(menu,0x1b8),&pair);
    mark_grid(menu+0x90,"inventoryItem",known ? &pair : NULL,config ? ref_at(config,0xd8) : NULL,weapons && !known);
}

/* The trader's tabs all rewrite one set of rows and start with this step of
   its grouping helper. Clear our numerals here so a weapon marked on Sell
   leaves nothing behind on Buy or Buyback. Stock resets its own markers. */
static void begin_trader_cards(Object helper, BYTE category)
{
    stock_trader_begin(helper,category);
    Object model=ready && helper ? ref_at(helper,8) : NULL;
    if (model) mark_grid(model,"item",NULL,NULL,true);
}

static void populate_sell_cards(Object menu)
{
    stock_sell_population(menu);
    WheelPair pair={0};
    if (!ready || !menu || menu[0x1a2] || !read_card_loadout(ref_at(menu,0x180),&pair)) return;
    Object config=ref_at(menu,0x50);
    mark_grid(menu+0x90,"item",&pair,config ? ref_at(config,0xb8) : NULL,true);
}

static void populate_cards(Object menu)
{
    /* Inventory can open first on a save still wearing legacy Wheel II.
       Reconcile before stock decides whether to offer Equip or Unequip. */
    if (ready && has_old_layouts && menu && !menu[0x121] && take_wheel_lock()) {
        Object equipment=ref_at(menu,0x1b8);
        if (!session.bound || session.generation!=load_generation || session.equipment!=equipment)
            equipment_context(equipment);
        leave_wheel_lock();
    }
    stock_population(menu);
    paint_cards(menu);
}
static void refresh_cards(Object menu) { stock_equipped_refresh(menu); paint_cards(menu); }
static void populate_stash_cards(Object menu)
{
    stock_stash_population(menu);
    if (ready && menu && ref_at(menu,0x120)) stash_open(ref_at(menu,0x120)-0x20);
}

static bool card_sites(Object image)
{
    return !memcmp(image+0x384840,"\x48\x89\x5c\x24\x10\x48\x89\x6c\x24\x18",10) &&
           !memcmp(image+0x38489b,"\x48\x8b\xcb\xff\x50\x20\x48\x8b\x58\x08",10) &&
           !memcmp(image+0x1582330,"\x48\x8b\xc4\x55\x56\x48\x8d\x68\xa1",9) &&
           !memcmp(image+0x158126e,"\x48\x83\xc1\xe0\xe8\x09\xcb\xc8\xff",9) &&
           !memcmp(image+0x15365e0,"\x40\x55\x53\x56\x57\x41\x54\x41\x55",9) &&
           !memcmp(image+0x15383d0,"\x48\x85\xc9\x0f\x84\xce\x06\x00\x00",9) &&
           !memcmp(image+0x15385b8,"\x83\x7b\x30\x05\x0f\x85\xdc\x01\x00\x00",10) &&
           !memcmp(image+0x15f3700,"\x48\x8b\xc4\x88\x50\x10\x55\x53\x56\x48\x8d\x68\xa1",13) &&
           !memcmp(image+0x1550d20,"\x48\x89\x4c\x24\x08\x55\x53\x56\x57\x41\x54\x41\x55",13) &&
           !memcmp(image+0x15510fb,"\x45\x0f\xb6\x86\xa2\x01\x00\x00\x49\x8b\xd5\xe8\xf5\x30\x00\x00",16) &&
           !memcmp(image+0x15521cf,"\x4d\x8b\xa4\x24\x80\x01\x00\x00",8) &&
           !memcmp(image+0x1552301,"\x49\x8b\x44\x24\x50\x4d\x8d\xbc\x24\x90\x00\x00\x00",13) &&
           !memcmp(image+0x1552318,"\x48\x8b\x90\xb8\x00\x00\x00",7);
}
