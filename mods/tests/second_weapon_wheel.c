#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#undef NDEBUG
#include <assert.h>
#include <stdbool.h>

static HWND test_window(void) { return (HWND)(uintptr_t)1; }
static DWORD test_pid(HWND w, DWORD *pid) { assert(w); *pid = GetCurrentProcessId(); return 1; }
#define GetForegroundWindow test_window
#define GetWindowThreadProcessId test_pid
static wchar_t fixture_profile[MAX_PATH];
static HRESULT fixture_folder(HWND window,int id,HANDLE token,DWORD flags,wchar_t *path)
{
    assert(!window && id==CSIDL_LOCAL_APPDATA && !token && flags==SHGFP_TYPE_CURRENT && fixture_profile[0]);
    wcscpy(path,fixture_profile);
    return S_OK;
}
#define SHGetFolderPathW fixture_folder
#include "../SecondWeaponWheel/SecondWeaponWheel.c"

static BYTE actor[0x200], player[0x200], ctrl[0x200], eq[0x100], inv[0x100], guard[0x80];
static BYTE items[9][0xe0], resources[9][0xe0], handles[9][0x20], records[9][0x30];
static BYTE wield[0x90], weapon_entities[9][8];
static InventorySlot bag[9];
static BYTE overflow[0xa0];
static InventorySlot stash_slots[9];
static BYTE groups[2][32];
static BYTE profile[0x490], settings[0x130], settings_row[0x1d0];
static Object slots[6], spear[1];
static BYTE menu[0x210], inventory_menu[0x210], manager[0x4b00], sample[0x1e0], input[0x4900];
static Object listeners[1], raw_links[2];
static bool locked, force_failure, decline_confirmation, decline_unequip, focus = true;
static int assignments, removals, observed_button, redraws;
static char heading[256];

static void set_ref(Object p, int offset, void *v) { *(void **)(p+offset) = v; }
static Object get_player(int index) { assert(index == 0); return player; }
static Object get_component(Object from, Object type)
{
    assert(from == actor+0xa0);
    if (type == game+0x21e41d0) return inv;
    if (type == game+0x21e3620) return overflow;
    if (type == game+0x21e7310) return eq;
    if (type == game+0x21e6c30) return ctrl;
    if (type == game+0x21ff780) return wield;
    assert(type == game+0x21e4b70);
    return locked ? guard : NULL;
}
static int find_group(Object map, const BYTE *k) { assert(map == eq+0x50); return *k-1; }
static int find_index(Object e, Object item)
{
    assert(e == eq);
    if (item == spear[0]) return 0;
    for (int i = 0; i < 6; ++i) if (item == slots[i]) return i;
    return -1;
}
static void clear_slot(Object e, Object item, bool release_entity)
{
    int i = find_index(e,item);
    assert(i >= 0 && release_entity && slots[i] == item);
    if (decline_unequip) { decline_unequip=false; return; }
    slots[i] = NULL;
    ++removals;
}
static bool set_slot(Object e, Object item, int i, bool wield)
{
    assert(e == eq && i >= 0 && i < 6 && !wield);
    if (force_failure && i == 1) { force_failure = false; return false; }
    int old = find_index(e,item);
    if (old >= 0) slots[old] = slots[i];
    slots[i] = item;
    ++assignments;
    return true;
}

static void raw_map(Object m)
{
    Object current = ref_at(ref_at(m, 0x38d0), 0);
    observed_button = current[0x20 + (current[0x1b8] ? toggle[0].code[0] : 36)];
}
static bool focused(Object m) { assert(m == menu); return focus; }
static void draw(Object m) { assert(m == menu); ++redraws; }
static void str_new(char **s, const char *v) { *s = _strdup(v); assert(*s); }
static void str_drop(char **s) { free(*s); *s = NULL; }
static Object child_node(Object model, Object par, char **key, int i)
{
    assert(model == menu+0x100 && par==menu+0x108 && i==0 && !strcmp(*key,picker_page_key));
    return menu+0x108;
}
static void put_text(Object m, Object node, char **s)
{
    assert(m == menu+0x100 && node && strlen(*s) < sizeof heading);
    strcpy(heading,*s);
}
static bool choose_sector(Object m, int i)
{
    assert(m == menu && i == -1);
    *(int *)(m+0xf8) = i;
    return true;
}
static void confirm(Object m)
{
    int sector = *(int *)(m+0xf8);
    if (decline_confirmation) return;
    assert(sector >= 0 && set_slot(eq,ref_at(m,0x198)-0x28,sector,false));
}
static void unassign(Object m) { clear_slot(eq,ref_at(m,0x138),true); }
static void no_hud(Object c, Object *m, Object *cfg) { assert(c == ctrl); *m = NULL; *cfg = NULL; }

/* Model the separate native IsShown flags on a HUD group and its children. */
static BYTE hud_config[0x300], hud_host[0x180], font_donor[0xd0], line_donor[0xd0], style[0x20];
static BYTE widget_configs[12][0xd8], widgets[12][0x260];
static Object child_rows[13][7];
static int widget_count;
static void with_hud(Object c, Object *manager_out, Object *cfg)
{
    assert(c == ctrl); *manager_out = manager; *cfg = hud_config;
}
static Object get_host(Object m, Object config) { assert(m == manager && config == hud_config); return hud_host; }
static Object new_config(Object type)
{
    assert(type == game+TEXT_TYPE || type == game+GROUP_TYPE || type == game+IMAGE_TYPE);
    assert((unsigned)widget_count < ARRAYSIZE(widgets));
    return widget_configs[widget_count];
}
static Object new_widget(Object parent, Object cfg)
{
    int count = *(int *)(parent+0x48);
    Object *children = (Object *)ref_at(parent, 0x50);
    Object child = widgets[widget_count];
    set_ref(child,0x28,cfg); set_ref(child,0x50,child_rows[++widget_count]);
    children[count] = child; *(int *)(parent+0x48) = count+1;
    child[0x78] = cfg[0x60]; return child;
}
static void drop_config(Object cfg) { assert(*(LONG *)(cfg+0x18) > 0); }
static bool put_label(Object e, char **value)
{
    assert(strlen(*value) < 32); strcpy((char *)(e+0x140),*value); return true;
}
static void show(Object e, bool shown, float seconds) { assert(e && !seconds); e[0x78] = shown; }
static void verify_page_display(void)
{
    hud_parts=with_hud; hud_find=get_host; visible=show; set_text=put_label;
    construct=new_config; add_child=new_widget; release=drop_config;
    set_ref(hud_host,0x50,child_rows[0]); set_ref(hud_config,0x70,hud_config);
    set_ref(hud_config,0xf8,font_donor); set_ref(hud_config,0x188,line_donor);
    set_ref(font_donor,0xb8,style); set_ref(line_donor,0xb8,style);
    *(float *)(line_donor+0x8c)=0.533333f;
    BYTE sector_configs[6][0xa8]={0};
    set_ref(sector_configs[0],0x30,line_donor); set_ref(hud_config,0x290,sector_configs);
    *(int *)(hud_config+0x288)=6;
    assert(page_hud(ctrl,100,true) && widget_count==12);
    paint_page(0,100,false);
    assert(widgets[0][0x78] && hud.marks[0][0x78] && !hud.marks[1][0x78]);
    Object line=widgets[3], mirror=widgets[4];
    assert(line[0x78] && mirror[0x78]);
    Object a=ref_at(line,0x28), b=ref_at(mirror,0x28);
    assert(!a[0xc8] && b[0xc8] && !a[0xc9] && !b[0xc9]);
    assert(ref_at(a,0xb8)==ref_at(b,0xb8) && !memcmp(a+0x40,b+0x40,24));
    assert(*(float *)(a+0x40)==0 && *(float *)(ref_at(hud.marks[0],0x28)+0x40)==0);
    assert(*(float *)(ref_at(hud.marks[1],0x28)+0x40)==0);
    float alpha=*(float *)(line+0x8c);
    assert(alpha>0 && alpha==*(float *)(mirror+0x8c));
    assert(fabsf(1.0f-(1.0f-alpha)*(1.0f-alpha)-*(float *)(line_donor+0x8c))<0.00001f);
    assert(!strcmp((char *)(hud.marks[0]+0x140),"I"));
    paint_page(1,101,true); paint_page(1,141,true);
    assert(hud.sectors[0][0x78] && !hud.sectors[5][0x78]); paint_page(1,191,true);
    assert(!hud.marks[0][0x78] && hud.marks[1][0x78] && !strcmp((char *)(hud.marks[1]+0x140),"II"));
    assert(*(float *)(line+0xe0)==0 && *(float *)(mirror+0xe0)==0);
    paint_page(1,281,true);
    for (int i=0;i<6;++i) assert(!hud.sectors[i][0x78]);
    paint_page(0,290,true); paint_page(0,340,true);
    assert(*(float *)(line+0xe0)==0 && *(float *)(mirror+0xe0)==0);
    assert(page_hud(ctrl,400,true) && widget_count==12);
    paint_page(1,400,false); assert(hud.marks[1][0x78] && !hud.marks[0][0x78]);
}

static BYTE panel[0x220], card_template[0x80], quantity_panel[0x200], font[0x200];
enum { CARD_TREES=4 }; /* Open Inventory twice, then the stash and the trader. */
static BYTE card_tags[CARD_TREES][0x70], visuals[CARD_TREES+1][0x220], bindings[CARD_TREES+1][0x50];
static BYTE owned_styles[CARD_TREES+5][0x30], badge_tags[CARD_TREES+1][0x70], style_array[0x30];
static unsigned visuals_used, bindings_used, styles_used, tags_used;
static Object tile_factory(Object resource, Object context)
{
    assert(context!=NULL);
    if (resource==panel) return context;
    assert(tags_used<ARRAYSIZE(badge_tags));
    Object leaf=badge_tags[tags_used++];
    retain_in(leaf,0x50,resource);
    return leaf;
}
static Object menu_construct(Object type)
{
    if (type==game+0x2009830) {
        assert(visuals_used<ARRAYSIZE(visuals));
        return visuals[visuals_used++];
    }
    if (type==game+0x2008b20) { assert(styles_used<ARRAYSIZE(owned_styles)); return owned_styles[styles_used++]; }
    if (type==game+0x2006840) return style_array;
    if (type==game+0x2007ad0) { assert(bindings_used<ARRAYSIZE(bindings)); return bindings[bindings_used++]; }
    assert(0); return NULL;
}
static void append_tag(void *array, Object tag)
{
    MenuRefs *refs=array;
    assert(refs->count<refs->capacity); refs->items[refs->count++]=tag;
}
static void check_field(Object binding,const char *key)
{
    assert(((MenuRefs *)(binding+0x20))->count==1);
    Object query=ref_at(binding,0x28), entry=ref_at(query,0x20);
    assert(query[0]==0 && !query[0x28] && query[0x10]==3 && *(int *)(query+0x18)==1);
    assert(!strcmp(*(char **)entry,key) && *(int *)(entry+8)==-1);
    free(*(char **)entry); free(entry); free(*(char **)(query+8)); free(query);
}
static void drop_reference(Object value) { assert(InterlockedDecrement((LONG *)(value+0x18))>=0); }
static void verify_card_layout(void)
{
    Object panel_kids[]={NULL,card_template}, templates[]={NULL,quantity_panel}, fonts[]={font};
    BYTE stock_tags[9][0x60]={0}, stock_resources[9][0x20]={0};
    Object children[CARD_TREES][10]={0};
    for (int i=0;i<9;++i) {
        set_ref(stock_tags[i],0x50,stock_resources[i]);
        for (int n=0;n<CARD_TREES;++n) children[n][i]=stock_tags[i];
    }
    *(MenuRefs *)(panel+0x1d0)=(MenuRefs){2,2,panel_kids};
    *(MenuRefs *)(card_template+0x60)=(MenuRefs){2,2,templates};
    *(MenuRefs *)(quantity_panel+0x1d0)=(MenuRefs){1,1,fonts};
    /* Reopen Inventory with a second set of streamed bindings. Protect the
       old bindings before activating its retained tags, as in TextTag::PageOn. */
    Object donors=VirtualAlloc(NULL,CARD_TREES*4096,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    BYTE classes[CARD_TREES][0x30]={0};
    assert(donors);
    construct=menu_construct; stock_factory=tile_factory; push_tag=append_tag; menu_alloc=malloc; release=drop_reference;
    assert(card_factory(panel,card_tags[0])==card_tags[0] && !tags_used);
    memcpy(panel+8,"\x60\x60\x2d\x56\xd4\xde\x37\x81\xa8\x4f\x0a\x6e\x5a\x2c\xc9\x94",16);
    assert(card_factory(panel,card_tags[0])==card_tags[0] && !tags_used);
    for (int n=0;n<CARD_TREES;++n) {
        Object tag=card_tags[n];
        const CardArt *art=&grid_art[n ? n-1 : 0];
        memcpy(panel+8,art->panel,16); memcpy(font+8,art->font,16);
        *(MenuRefs *)(tag+0x20)=(MenuRefs){9,10,children[n]};
        Object src=donors+n*4096, value=classes[n];
        set_ref(src,0,game+0x183e4f8); set_ref(src,0x20,value); set_ref(value,0,game+0x18438a8);
        set_ref(font,0x40,src);
        assert(card_factory(panel,tag)==tag && card_factory(panel,tag)==tag);
        assert(tags_used==(unsigned)n+1 && visuals_used==tags_used);
        DWORD prior;
        assert(VirtualProtect(src,4096,PAGE_NOACCESS,&prior));
    }
    for (int n=0;n<CARD_TREES;++n) {
        Object leaf=children[n][9], visual=ref_at(leaf,0x50), wrapper=ref_at(visual,0x40);
        assert(ref_at(leaf,0x30)==card_tags[n] && *(LONG *)(visual+0x18)==1);
        assert(wrapper==owned_styles[n] && *(LONG *)(wrapper+0x18)==1);
        assert(ref_at(wrapper,0x20)==classes[n] && *(int *)(visual+0x14c)==30);
        check_field(ref_at(visual,0x1d0),badge_key);
    }
    assert(VirtualFree(donors,0,MEM_RELEASE));
}

static void verify_picker_numeral(void)
{
    BYTE tag[0x70]={0}, controller[0x40]={0}, prompt[0x200]={0}, title[0x220]={0}, classes[5][0x30]={0};
    Object kids[3]={NULL,NULL,NULL}, parent_kids[]={controller,prompt}, prompt_kids[]={title};
    *(MenuRefs *)(tag+0x20)=(MenuRefs){2,3,kids};
    *(MenuRefs *)(panel+0x1d0)=(MenuRefs){2,2,parent_kids};
    *(MenuRefs *)(prompt+0x1d0)=(MenuRefs){1,1,prompt_kids};
    memcpy(panel+8,picker_panel_id,16); memcpy(prompt+8,picker_prompt_id,16); memcpy(title+8,picker_font_id,16);
    Object donors=VirtualAlloc(NULL,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    assert(donors);
    Object *wrappers=(Object *)(donors+0x40);
    set_ref(donors,0,game+0x183c7c8); set_ref(title,0x40,donors);
    *(MenuRefs *)(donors+0x20)=(MenuRefs){5,5,wrappers};
    for (int i=0;i<5;++i) {
        wrappers[i]=donors+0x80+i*0x40;
        set_ref(wrappers[i],0,game+0x183e4f8); set_ref(wrappers[i],0x20,classes[i]);
        set_ref(classes[i],0,game+0x18438a8);
    }
    assert(card_factory(panel,tag)==tag && !kids[2]);
    memcpy(controller+8,picker_controller_id,16);
    assert(card_factory(panel,tag)==tag && card_factory(panel,tag)==tag && kids[2]);
    Object visual=ref_at(kids[2],0x50), binding=ref_at(visual,0x1d0);
    assert(ref_at(kids[2],0x30)==tag && ref_at(binding,0x30)==controller);
    assert(*(int *)(visual+0x114)==3 && *(int *)(visual+0x118)==3 && *(int *)(visual+0x1d8)==2);
    assert(*(int *)(visual+0x64)==-70 && !visual[0x84]);
    check_field(binding,picker_page_key);
    DWORD prior;
    assert(VirtualProtect(donors,4096,PAGE_NOACCESS,&prior));
    Object styles=ref_at(visual,0x40);
    for (int i=0;i<5;++i) {
        Object wrapper=child_at(styles,0x20,i);
        assert(wrapper==owned_styles[CARD_TREES+i] && ref_at(wrapper,0x20)==classes[i]);
        assert(*(LONG *)(wrapper+0x18)==1 && *(LONG *)(classes[i]+0x18)==1);
    }
    free(ref_at(styles,0x28));
    assert(VirtualFree(donors,0,MEM_RELEASE));
}

typedef struct {
    BYTE card[0x50], item_value[0x48], badge_value[0x48], shown_value[0x48];
    BYTE special_value[0x48], visible_value[0x48];
    char badge[32];
    bool has_badge, shown;
    Object wedge;
} TestCard;
static TestCard grid_cards[4];
static Object grid_model;
static const char *grid_item_key="inventoryItem";
static TestCard *containing(Object node, size_t offset)
{
    for (int i=0;i<4;++i) if (node==(Object)&grid_cards[i]+offset) return &grid_cards[i];
    assert(0); return NULL;
}
static Object lookup_grid(Object parent, char **key, int index)
{
    TestCard *c=containing(parent,0);
    assert(!index);
    if (!strcmp(*key,grid_item_key)) return c->item_value;
    if (!strcmp(*key,"is_visible")) return c->visible_value;
    if (!strcmp(*key,"special_icon")) return c->special_value;
    if (!strcmp(*key,"is_top_right_visible")) return c->shown_value;
    assert(!strcmp(*key,badge_key)); return c->has_badge ? c->badge_value : NULL;
}
static Object child_grid(Object model,Object parent,char **key,int index)
{
    TestCard *c=containing(parent,0); assert(model==grid_model && !index);
    if (!strcmp(*key,"is_top_right_visible")) return c->shown_value;
    assert(!strcmp(*key,badge_key)); c->has_badge=true; return c->badge_value;
}
static bool grid_bool(Object model,Object node,const BYTE *val)
{
    assert(model==grid_model);
    containing(node,offsetof(TestCard,shown_value))->shown=*val; return true;
}
static bool grid_object(Object model,Object parent,char **key,Object *val)
{
    assert(model==grid_model); TestCard *card=containing(parent,0);
    assert(!strcmp(*key,"special_icon")); card->wedge=*val;
    set_ref(card->special_value,0x20,*val); *(int *)(card->special_value+0x30)=5;
    return true;
}
static void grid_text(Object model,Object node,char **val)
{
    assert(model==grid_model && strlen(*val)<32);
    strcpy(containing(node,offsetof(TestCard,badge_value))->badge,*val);
}
static void grid_stock(Object m)
{
    assert(m==inventory_menu);
    for (int i=0;i<4;++i) {
        TestCard *card=&grid_cards[i];
        /* An incremental refresh can leave a texture from the previous tab.
           Row 1 gets the native equipped outfit check. Row 2 has no icon. */
        if (m[0x121]==5 && i==0) continue;
        card->shown=i==3 || (m[0x121]==5 && i==1);
        card->wedge=card->shown ? spear[0] : NULL;
        set_ref(card->special_value,0x20,card->wedge); *(int *)(card->special_value+0x30)=5;
    }
}
static void verify_grid(void)
{
    /* Two bag items use the same resource but have different instance IDs. */
    BYTE content[0x40]={0}, icons[0x60]={0}, config[0xe0]={0};
    Object roots[]={content}, rows[4], wedges[6]={items[0],items[1],items[2],items[3],items[4],items[5]};
    grid_model=inventory_menu+0x90;
    set_ref(content,0,"content"); set_ref(inventory_menu,0x50,config); set_ref(config,0xd8,icons);
    *(MenuRefs *)(inventory_menu+0xa8)=(MenuRefs){1,1,roots};
    *(MenuRefs *)(content+0x10)=(MenuRefs){4,4,rows};
    *(MenuRefs *)(icons+0x20)=(MenuRefs){6,6,wedges};
    for (int i=0;i<4;++i) {
        TestCard *c=&grid_cards[i]; rows[i]=c->card; set_ref(c->card,0,"item");
        set_ref(c->item_value,0x20,items[i]); *(int *)(c->item_value+0x30)=5;
        *(int *)(c->visible_value+0x30)=1; c->visible_value[0x20]=1;
    }
    lookup_node=lookup_grid; model_child=child_grid; model_text=grid_text;
    model_bool=grid_bool; model_object=grid_object; stock_population=grid_stock; stock_equipped_refresh=grid_stock;
    for (int i=0;i<6;++i) slots[i]=i<2 ? items[i] : NULL;
    WheelPair pair={.anchor=melee_anchor(actor,eq)};
    assert(snapshot(actor,eq,&pair.page[0]));
    memcpy(&pair.page[1].slot[3],items[2]+8,sizeof(ItemId));
    set_ref(items[3],0x48,ref_at(items[2],0x48));
    card_state.actor=NULL; card_history=(Library){.count=1,.pairs={pair}};
    inventory_menu[0x121]=5; populate_cards(inventory_menu);
    for (int i=0;i<4;++i) assert(!grid_cards[i].has_badge);
    assert(grid_cards[1].shown && grid_cards[1].wedge==spear[0]);
    inventory_menu[0x121]=0;
    populate_cards(inventory_menu);
    assert(!strcmp(grid_cards[0].badge,"I") && grid_cards[0].wedge==wedges[0]);
    assert(!strcmp(grid_cards[1].badge,"I") && grid_cards[1].wedge==wedges[1]);
    assert(!strcmp(grid_cards[2].badge,"II") && grid_cards[2].wedge==wedges[3]);
    assert(!grid_cards[3].has_badge && grid_cards[3].shown && grid_cards[3].wedge==spear[0]);
    grid_cards[0].visible_value[0x20]=0; refresh_cards(inventory_menu);
    assert(!grid_cards[0].badge[0] && !grid_cards[0].shown);
    grid_cards[0].visible_value[0x20]=1; refresh_cards(inventory_menu);
    assert(!strcmp(grid_cards[0].badge,"I"));
    session.actor=actor;session.equipment=eq;session.generation=load_generation;
    memcpy(&session.owner,actor+8,sizeof(ItemId)); session.index=-1;
    pair.active=1; publish_cards(&pair,true);
    ZeroMemory(slots,sizeof slots); /* Native refresh halfway through a switch. */
    refresh_cards(inventory_menu);
    assert(!strcmp(grid_cards[2].badge,"II") && grid_cards[2].wedge==wedges[3]);
    assert(!strcmp(grid_cards[0].badge,"I") && grid_cards[0].wedge==wedges[0]);
    slots[3]=items[2]; publish_cards(&pair,false);
    slots[5]=items[0]; /* Native equip callback redraws before the edit is saved. */
    refresh_cards(inventory_menu);
    assert(!strcmp(grid_cards[0].badge,"II") && grid_cards[0].wedge==wedges[5]);
    inventory_menu[0x121]=5; refresh_cards(inventory_menu);
    for (int i=0;i<4;++i) assert(!grid_cards[i].badge[0]);
    assert(!grid_cards[0].shown && !grid_cards[0].wedge);
    assert(grid_cards[1].shown && grid_cards[1].wedge==spear[0]);
    inventory_menu[0x121]=0; populate_cards(inventory_menu);
    assert(!strcmp(grid_cards[0].badge,"II") && grid_cards[0].wedge==wedges[5]);
    resources[0][0xd2]=5; refresh_cards(inventory_menu);
    assert(!grid_cards[0].badge[0] && !grid_cards[0].shown);
    resources[0][0xd2]=0;
    pair.page[0]=(Loadout){0}; publish_cards(&pair,false);
    slots[3]=NULL; slots[5]=NULL; refresh_cards(inventory_menu);
    assert(!grid_cards[0].badge[0] && !grid_cards[0].wedge);
    assert(!grid_cards[2].badge[0] && !grid_cards[2].wedge);
}

/* The three trader tabs rewrite the same rows. Each starts with the helper's
   begin step, resets every stock marker and adds the active wheel's wedges. */
static BYTE trader_menu[0x3a0];
static unsigned trader_begins;
static void trader_begin(Object helper,BYTE category)
{
    assert(ref_at(helper,8)==grid_model && category==trader_menu[0x1a2]);
    ++trader_begins;
}
static void trader_tab(size_t helper)
{
    begin_trader_cards(trader_menu+helper,trader_menu[0x1a2]);
    for (int i=0;i<4;++i) {
        TestCard *card=&grid_cards[i];
        int at=trader_menu[0x1a2] ? -1 : item_index(eq,items[i]);
        card->shown=at>=0;
        card->wedge=at>=0 ? items[4+at%5] : NULL;
        set_ref(card->special_value,0x20,card->wedge); *(int *)(card->special_value+0x30)=5;
    }
}
static void sell_stock(Object m) { assert(m==trader_menu); trader_tab(0x310); }
static bool no_numerals(void)
{
    for (int i=0;i<4;++i) if (grid_cards[i].badge[0]) return false;
    return true;
}
static void verify_trader(void)
{
    BYTE content[0x40]={0}, buyback[0x40]={0}, icons[0x60]={0}, config[0xe0]={0};
    Object roots[]={buyback,content}, rows[4], wedges[6]={items[4],items[5],items[6],items[7],items[8],items[4]};
    grid_model=trader_menu+0x90; grid_item_key="item";
    set_ref(buyback,0,"actions"); set_ref(content,0,"content");
    set_ref(trader_menu,0x50,config); set_ref(config,0xb8,icons); set_ref(trader_menu,0x180,eq);
    set_ref(trader_menu,0x288,grid_model); set_ref(trader_menu,0x318,grid_model);
    *(MenuRefs *)(trader_menu+0xa8)=(MenuRefs){2,2,roots};
    *(MenuRefs *)(content+0x10)=(MenuRefs){4,4,rows};
    *(MenuRefs *)(icons+0x20)=(MenuRefs){6,6,wedges};
    ZeroMemory(grid_cards,sizeof grid_cards);
    for (int i=0;i<4;++i) {
        TestCard *c=&grid_cards[i]; rows[i]=c->card; set_ref(c->card,0,"item");
        set_ref(c->item_value,0x20,items[i]); *(int *)(c->item_value+0x30)=5;
        *(int *)(c->visible_value+0x30)=1; c->visible_value[0x20]=1;
    }
    stock_sell_population=sell_stock; stock_trader_begin=trader_begin;
    /* Wheel I holds items 0 and 1 and is equipped. Item 2 is on Wheel II.
       Item 3 uses the same weapon resource as item 2 but is unassigned. */
    for (int i=0;i<6;++i) slots[i]=i<2 ? items[i] : NULL;
    WheelPair pair={.anchor=melee_anchor(actor,eq)};
    assert(snapshot(actor,eq,&pair.page[0]));
    memcpy(&pair.page[1].slot[3],items[2]+8,sizeof(ItemId));
    pair.active=0; publish_cards(&pair,false);
    populate_sell_cards(trader_menu);
    assert(trader_begins==1);
    assert(!strcmp(grid_cards[0].badge,"I") && grid_cards[0].shown && grid_cards[0].wedge==wedges[0]);
    assert(!strcmp(grid_cards[1].badge,"I") && grid_cards[1].shown && grid_cards[1].wedge==wedges[1]);
    assert(!strcmp(grid_cards[2].badge,"II") && grid_cards[2].shown && grid_cards[2].wedge==wedges[3]);
    assert(!grid_cards[3].has_badge && !grid_cards[3].shown);
    /* With Wheel II equipped, the game marks item 2 and we add Wheel I. */
    slots[0]=slots[1]=NULL; slots[3]=items[2];
    pair.active=1; publish_cards(&pair,false);
    populate_sell_cards(trader_menu);
    assert(!strcmp(grid_cards[0].badge,"I") && grid_cards[0].shown && grid_cards[0].wedge==wedges[0]);
    assert(!strcmp(grid_cards[2].badge,"II") && grid_cards[2].wedge==wedges[3]);
    /* The game pads short rows with hidden cards that keep their old item. */
    grid_cards[1].visible_value[0x20]=0; populate_sell_cards(trader_menu);
    assert(!grid_cards[1].badge[0] && !grid_cards[1].shown);
    grid_cards[1].visible_value[0x20]=1; populate_sell_cards(trader_menu);
    assert(!strcmp(grid_cards[1].badge,"I"));
    /* Buy and Buyback keep only the game's own marker for the same cards. */
    trader_tab(0x280); assert(no_numerals());
    assert(!grid_cards[0].shown && !grid_cards[0].wedge);
    assert(grid_cards[2].shown && grid_cards[2].wedge==wedges[3]);
    populate_sell_cards(trader_menu); assert(!no_numerals());
    trader_tab(0x310); assert(no_numerals());
    /* Other Sell categories reuse the rows for items without a wheel. */
    populate_sell_cards(trader_menu); assert(!no_numerals());
    trader_menu[0x1a2]=5; populate_sell_cards(trader_menu);
    assert(no_numerals() && !grid_cards[2].shown);
    trader_menu[0x1a2]=0;
    /* An unreadable loadout keeps the game's marker and shows no numeral. */
    set_ref(trader_menu,0x180,NULL); populate_sell_cards(trader_menu);
    assert(no_numerals() && grid_cards[2].shown && grid_cards[2].wedge==wedges[3]);
    set_ref(trader_menu,0x180,eq);
    ready=false; populate_sell_cards(trader_menu); ready=true;
    assert(no_numerals());
    BYTE empty_helper[0x40]={0}; ready=false; stock_trader_begin=trader_begin;
    set_ref(empty_helper,8,grid_model); begin_trader_cards(empty_helper,0); ready=true;
    grid_item_key="inventoryItem"; grid_model=inventory_menu+0x90;
    pair=(WheelPair){.anchor=pair.anchor}; publish_cards(&pair,false);
    ZeroMemory(slots,sizeof slots);
}

static bool accept_transfer=true;
static int transfer_calls, stash_populations;
static bool transfer_fixture(Object storage,Object *ref,int quantity)
{
    assert(storage==overflow && ref && *ref);
    Object item=*ref;
    *ref=NULL;
    ++transfer_calls;
    if (!accept_transfer) return false;
    if (quantity>0 && quantity<*(int *)(item+0x50)) return true;
    int i=item[8]-1;
    assert(i>=0 && i<9 && bag[i].item==item && bag[i].hash && !stash_slots[i].hash);
    stash_slots[i]=bag[i]; bag[i].hash=0;
    --((InventoryMap *)(inv+0x60))->used;
    ++((InventoryMap *)(overflow+0x58))->used;
    for (int j=0;j<6;++j) if (slots[j]==item) slots[j]=NULL;
    return true;
}
static void withdraw_fixture(int i)
{
    assert(stash_slots[i].hash && !bag[i].hash);
    bag[i]=stash_slots[i]; stash_slots[i]=(InventorySlot){0};
    ++((InventoryMap *)(inv+0x60))->used;
    --((InventoryMap *)(overflow+0x58))->used;
}
static void stash_population_fixture(Object m)
{
    assert(ref_at(m,0x120)==overflow+0x20);
    ++stash_populations;
}
static ItemId fixture_id(int item)
{
    ItemId id;
    memcpy(&id,items[item]+8,sizeof id);
    return id;
}
static void load_fixture(void)
{
    HANDLE f=CreateFileW(library_path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    assert(f!=INVALID_HANDLE_VALUE && read_library(f));
    CloseHandle(f);
}

static void legacy_fixture(const WheelPair *pair)
{
    FILE *f=_wfopen(library_path,L"wb");
    DWORD header[]={1,1};
    assert(f && fwrite(header,sizeof header,1,f)==1 && fwrite(pair,sizeof(OldWheelPair),1,f)==1);
    assert(fclose(f)==0);
    load_fixture();
    card_history=library;
}

static void verify_exclusive_upgrade(void)
{
    for (int i=0;i<9;++i) bag[i].hash=i+1;
    WheelPair old={.anchor=melee_anchor(actor,eq),.active=1};
    old.page[0].slot[0]=fixture_id(0);
    old.page[0].slot[4]=fixture_id(1);
    old.page[1].slot[1]=fixture_id(1);
    old.page[1].slot[2]=fixture_id(0);
    old.page[1].slot[3]=fixture_id(2);
    legacy_fixture(&old);
    assert(upgrade_pending && has_old_layouts && library.version==LIBRARY_VERSION);
    assert(equal_id(&library.pairs[0].page[1].slot[2],&empty_id));
    assert(!memcmp(&library.pairs[0].old_second,&old.page[1],sizeof(Loadout)));
    ZeroMemory(slots,sizeof slots); slots[1]=items[1]; slots[2]=items[0]; slots[3]=items[2];
    ++load_generation; player_context(ctrl,actor,eq);
    decline_unequip=true;
    assert(!get_pair(actor,eq,NULL) && !session.bound && slots[1]==items[1] && !slots[2]);
    /* A second historical save exactly matches this intermediate layout. */
    WheelPair intermediate={.anchor=old.anchor,.active=1};
    assert(snapshot(actor,eq,&intermediate.page[1]));
    intermediate.page[0].slot[5]=fixture_id(6);
    library.pairs[library.count++]=intermediate;
    assert(get_pair(actor,eq,NULL) && session.pair.active==1 && !slots[1] && slots[3]==items[2]);
    assert(session.index==0 && !upgrade_pending && !memcmp(&session.pair.page[0],&old.page[0],sizeof(Loadout)));
    /* Reopen the same unmodified game save after the v2 sidecar was written. */
    slots[1]=items[1]; slots[2]=items[0]; load_fixture();
    ++load_generation; player_context(ctrl,actor,eq);
    assert(get_pair(actor,eq,NULL) && session.pair.active==1 && !slots[2] && !slots[1]);
    assert(session.pair.page[0].slot[0].bytes[0]==1);
    /* A refused replacement keeps both current memberships. Confirmation
       replaces the destination item and clears only the former sector. */
    set_ref(menu,0x198,items[0]+0x28); *(int *)(menu+0xf8)=3;
    WheelPair before=session.pair;
    decline_confirmation=true; assign_picker(menu); decline_confirmation=false;
    assert(!memcmp(&before,&session.pair,sizeof before));
    wchar_t valid_path[MAX_PATH];
    wcscpy(valid_path,library_path);
    wcscpy(library_path,L"?:\\invalid-layout");
    assign_picker(menu); /* Stock accepted the edit, then sidecar write failed. */
    assert(session.dirty && card_state.pair.page[1].slot[3].bytes[0]==1);
    wcscpy(library_path,valid_path);
    assert(synchronize(actor,eq) && !session.dirty);
    assert(slots[3]==items[0] && equal_id(&session.pair.page[0].slot[0],&empty_id));
    assert(session.pair.page[0].slot[4].bytes[0]==2 && session.pair.page[1].slot[3].bytes[0]==1);
    assert(!memcmp(&session.pair.old_second,&(Loadout){0},sizeof(Loadout)));
    load_fixture(); ++load_generation; player_context(ctrl,actor,eq);
    assert(get_pair(actor,eq,NULL) && session.pair.active==1 && session.index==0);
    switch_wheel(actor,eq); assert(!session.pair.active && !slots[0] && slots[4]==items[1]);
    set_ref(menu,0x198,items[0]+0x28); *(int *)(menu+0xf8)=5; assign_picker(menu);
    assert(session.pair.page[0].slot[5].bytes[0]==1 && equal_id(&session.pair.page[1].slot[3],&empty_id));
    /* Exact Wheel I wins when the old II looked identical on both pages. */
    old.page[1]=old.page[0]; old.active=1; legacy_fixture(&old);
    ZeroMemory(slots,sizeof slots); slots[0]=items[0]; slots[4]=items[1];
    ++load_generation; player_context(ctrl,actor,eq);
    assert(get_pair(actor,eq,NULL) && session.pair.active==0 && slots[0]==items[0]);
}

static void verify_stash_deposits(void)
{
    stock_deposit=transfer_fixture; stock_stash_population=stash_population_fixture;
    BYTE stash_menu[0x200]={0};
    set_ref(stash_menu,0x120,overflow+0x20);
    for (int i=0;i<9;++i) bag[i].hash=i+1;
    ZeroMemory(slots,sizeof slots);
    slots[0]=items[0]; slots[1]=items[1];
    WheelPair legacy={.anchor=melee_anchor(actor,eq)};
    assert(snapshot(actor,eq,&legacy.page[0]));
    legacy.page[1].slot[2]=fixture_id(0);
    legacy.page[1].slot[3]=fixture_id(2);
    legacy.page[1].slot[5]=fixture_id(3); /* same resource as 2 */
    legacy_fixture(&legacy);
    ++load_generation;
    /* A shared weapon and an inactive weapon were put away under 0.1.4.
       Legacy loadout binds once overflow contents become available. */
    Object ref=items[0]; assert(transfer_fixture(overflow,&ref,1) && !ref);
    ref=items[2]; assert(transfer_fixture(overflow,&ref,1) && !ref);
    set_ref(overflow,0x48,NULL);
    player_context(ctrl,actor,eq);
    assert(synchronize(actor,eq) && session.index==-1);
    set_ref(overflow,0x48,actor);
    populate_stash_cards(stash_menu);
    assert(stash_populations==1 && session.index==0 && library.count==1);
    WheelPair cleaned=legacy;
    cleaned.page[0].slot[0]=cleaned.page[1].slot[2]=cleaned.page[1].slot[3]=empty_id;
    assert(!memcmp(&session.pair,&cleaned,sizeof cleaned));
    Library disk={0};
    FILE *file=_wfopen(library_path,L"rb"); assert(file);
    assert(fread(&disk,1,sizeof disk,file)==offsetof(Library,pairs)+sizeof(WheelPair)); fclose(file);
    assert(disk.count==1 && !memcmp(&disk.pairs[0],&cleaned,sizeof cleaned));
    withdraw_fixture(0); withdraw_fixture(2);
    ++load_generation; player_context(ctrl,actor,eq);
    switch_wheel(actor,eq);
    assert(session.pair.active==1 && slots[5]==items[3] && !slots[2] && !slots[3]);
    /* Exercise a refused operation, a partial move, and a successful move
       while the wheel lock is held. Reclaim the instance before the drain. */
    slots[0]=items[1]; assert(synchronize(actor,eq));
    WheelPair moved=session.pair;
    assert(equal_id(&moved.page[0].slot[1],&empty_id));
    int calls=transfer_calls;
    accept_transfer=false; ref=items[1]; assert(!deposit_weapon(overflow,&ref,1) && !ref);
    accept_transfer=true; *(int *)(items[1]+0x50)=2;
    ref=items[1]; assert(deposit_weapon(overflow,&ref,1) && !ref);
    assert(!memcmp(&session.pair,&moved,sizeof moved));
    AcquireSRWLockExclusive(&wheel_lock);
    ref=items[1]; assert(deposit_weapon(overflow,&ref,2) && !ref && have_deposits);
    withdraw_fixture(1);
    leave_wheel_lock();
    *(int *)(items[1]+0x50)=1;
    assert(transfer_calls==calls+3 && !have_deposits);
    moved.page[1].slot[0]=empty_id;
    assert(!memcmp(&session.pair,&moved,sizeof moved));
    /* A legacy stored partner first becomes visible during a switch. A
       different missing item (e.g. sold) empties its slot in the same switch. */
    session.pair.page[0].slot[2]=fixture_id(2); session.pair.page[0].slot[4]=fixture_id(4);
    assert(store_pair(&session.index,&session.pair));
    ref=items[2]; assert(transfer_fixture(overflow,&ref,1));
    bag[4].hash=0; --((InventoryMap *)(inv+0x60))->used;
    assert(switch_wheel(actor,eq) && !session.pair.active && !session.notice);
    assert(!memcmp(&session.pair.page[0],&(Loadout){0},sizeof(Loadout)) && !slots[2] && !slots[4]);
    assert(session.pair.page[1].slot[5].bytes[0]==4);
    bag[4].hash=5; ++((InventoryMap *)(inv+0x60))->used;
    slots[4]=items[4]; assert(synchronize(actor,eq) && session.pair.page[0].slot[4].bytes[0]==5);
    /* A transient fixed loadout delays confirmation. Withdrawing during
       that interval cannot revive the old assignment. */
    locked=true;
    ref=items[4]; assert(deposit_weapon(overflow,&ref,1) && have_deposits);
    withdraw_fixture(4); locked=false; retry_deposits_at=0;
    assert(take_wheel_lock()); leave_wheel_lock();
    assert(!have_deposits && equal_id(&session.pair.page[0].slot[4],&empty_id));
}

static void verify_image(const char *path)
{
    wchar_t wide[MAX_PATH];
    assert(MultiByteToWideChar(CP_UTF8,0,path,-1,wide,ARRAYSIZE(wide)) && supported_game(wide));
    HANDLE f = CreateFileW(wide,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    assert(f != INVALID_HANDLE_VALUE);
    HANDLE map = CreateFileMappingW(f,NULL,PAGE_READONLY|SEC_IMAGE,0,0,NULL);
    assert(map);
    Object img = MapViewOfFile(map,FILE_MAP_READ,0,0,0);
    assert(img && matching_sites(img));
    assert(!memcmp(img+0x15a854b,"\x48\x8d\x0d\xe6\x36\x40\x00\x48\x89\x0b",10));
    assert(!memcmp(img+0x15a8560,"\x48\x8d\x0d\xc9\x31\x40\x00",7));
    assert(!memcmp(img+0x15a859c,"\x48\x89\x8b\xf0\x00\x00\x00",7));
    /* Build each trampoline on a private image mapping. No hook is enabled
       and the fixture never calls into the mapped executable. */
    const int sites[] = {0x1230f90,0x1227ea0,0x122ae70,0x1225e40,0x134b340,0x3985a0,0x15870a0,0x15416e0,0x15365e0,0x15383d0,0x1582330,0x15f3700,0x1550d20,0x120d5b0,0x384840};
    assert(MH_Initialize()==MH_OK);
    for (unsigned i=0; i<ARRAYSIZE(sites); ++i) {
        void *trampoline = NULL;
        assert(MH_CreateHook(img+sites[i],(void *)test_window,&trampoline)==MH_OK && trampoline);
        assert(MH_RemoveHook(img+sites[i])==MH_OK);
    }
    assert(MH_Uninitialize()==MH_OK);
    UnmapViewOfFile(img); CloseHandle(map); CloseHandle(f);
}

static void setup(void)
{
    game = VirtualAlloc(NULL, 0x8960000, MEM_RESERVE, PAGE_NOACCESS);
    assert(game && VirtualAlloc(game+0x19ab000, 4096, MEM_COMMIT, PAGE_READWRITE));
    assert(VirtualAlloc(game+0x8958000,4096,MEM_COMMIT,PAGE_READWRITE));
    set_ref(game,0x89581c0,profile); set_ref(game,0x89581d0,settings);
    *(int *)(settings+0x110)=*(int *)(settings+0x114)=1;
    set_ref(settings,0x118,settings_row); settings_row[0x180]=1;
    set_ref(game+0x19abc38, 0x90, (void *)choose_sector);
    set_ref(player,0x48,actor); set_ref(ctrl,0x48,actor); set_ref(eq,0x48,actor);
    set_ref(eq,0x50,groups); *(int *)(eq+0x5c) = 2;
    set_ref(groups[0],8,slots); set_ref(groups[1],8,spear);
    for (int i=0; i<2; ++i) {
        *(int *)groups[i] = *(int *)(groups[i]+4) = i ? 1 : 6;
        groups[i][0x18] = 1;
    }
    for (int i=0; i<9; ++i) {
        items[i][8] = (BYTE)(i+1); items[i][0x50] = 1;
        set_ref(items[i],0x48,handles[i]); set_ref(items[i],0x58,actor);
        set_ref(handles[i],0,records[i]); handles[i][15] = 8;
        set_ref(records[i],0x20,resources[i]);
        resources[i][0xb0] = i == 8 ? 2 : WEAPON_GROUP;
        bag[i].hash = i+1; bag[i].item = items[i];
    }
    *(InventoryMap *)(inv+0x60) = (InventoryMap){bag,9,9};
    set_ref(overflow,0x48,actor);
    *(InventoryMap *)(overflow+0x58)=(InventoryMap){stash_slots,0,9};
    for (int i=0; i<6; ++i) slots[i] = items[i];
    spear[0] = items[8]; actor[8] = 41; ctrl[0xd9] = 1; guard[0x58] = 1;
    local_player=get_player; component=get_component; group_lookup=find_group;
    item_index=find_index; equip=set_slot; unequip=clear_slot; hud_parts=no_hud;
    toggle[0]=binding("L",false); toggle[1]=binding("RT",true);
    set_ref(menu,0,game+0x19abc38); set_ref(menu,0xf0,game+0x19ab730);
    listeners[0]=menu+0xf0; menu[0xfc]=1; set_ref(menu,0x190,eq); set_ref(menu,0x198,items[6]+0x28);
    *(int *)(manager+0x4ab0)=*(int *)(manager+0x4ab4)=1; set_ref(manager,0x4ab8,listeners);
    raw_links[0]=sample; set_ref(manager,0x38d0,raw_links); sample[0x1b8]=1;
    stock_map=raw_map; has_picker_focus=focused; refresh_slots=draw; make_string=str_new; release_string=str_drop;
    model_child=child_node; model_text=put_text; stock_assign=confirm; stock_unassign=unassign;
    memset(ctrl+MARKED_PICK,0xff,sizeof(NativePick)*3);
    library.version=LIBRARY_VERSION; ready=true;
    wchar_t tmp[MAX_PATH];
    assert(GetTempPathW(ARRAYSIZE(tmp),tmp));
    assert(swprintf(library_path,ARRAYSIZE(library_path),L"%lssecond-wheel-fixture-%lu.bin",tmp,GetCurrentProcessId()) > 0);
}

static void click(bool pad)
{
    sample[0x1b8]=!pad;
    int code=pad ? 36 : toggle[0].code[0];
    sample[0x20+code]=0; map_picker(manager);
    sample[0x20+code]=1; map_picker(manager);
    assert(!observed_button && sample[0x20+code] && ref_at(manager,0x38d0)==(Object)raw_links);
    unsigned active=session.pair.active;
    map_picker(manager); assert(!observed_button && active==session.pair.active);
    sample[0x20+code]=0; map_picker(manager);
}

static NativePick wielded;
static void set_pick(int offset,int sector,int ammo)
{
    NativePick pick={sector,ammo};
    memcpy(ctrl+offset,&pick,sizeof pick);
}

static void check_pick(int offset,int sector,int ammo,int line)
{
    NativePick expected={sector,ammo};
    NativePick actual;
    memcpy(&actual,ctrl+offset,sizeof actual);
    if (memcmp(&actual,&expected,sizeof expected))
        fprintf(stderr,"Quick Swap check at line %d, field %x: expected %d/%d, got %d/%d\n",
                line,offset,sector,ammo,actual.sector,actual.ammo);
    assert(!memcmp(ctrl+offset,&expected,sizeof expected));
}
#define expect_pick(offset,sector,ammo) check_pick(offset,sector,ammo,__LINE__)

/* Stock 0x122ae70 copies current to previous on either a weapon or ammo
   change. An unspawned weapon can temporarily measure as sector -1. */
static void measure_wielded(Object controller)
{
    assert(controller==ctrl);
    if (memcmp(ctrl+CURRENT_PICK,&wielded,sizeof wielded)) {
        memcpy(ctrl+PREVIOUS_PICK,ctrl+CURRENT_PICK,sizeof wielded);
        memcpy(ctrl+CURRENT_PICK,&wielded,sizeof wielded);
    }
}

static void observe_wielded(int sector,int ammo)
{
    wielded=(NativePick){sector,ammo};
    update_selection(ctrl);
}

static void verify_independent_quick_swap(void)
{
    memset(stash_slots,0,sizeof stash_slots);
    ((InventoryMap *)(overflow+0x58))->used=0;
    ((InventoryMap *)(inv+0x60))->used=9;
    for (int i=0;i<9;++i) bag[i].hash=i+1;
    memset(slots,0,sizeof slots);
    slots[1]=items[3]; slots[4]=items[4]; /* II is the native saved page. */
    WheelPair pair={.anchor=melee_anchor(actor,eq),.active=1};
    assert(snapshot(actor,eq,&pair.page[1]));
    pair.page[0].slot[1]=fixture_id(0); pair.page[0].slot[4]=fixture_id(1);
    FILE *v2=_wfopen(library_path,L"wb");
    DWORD header[]={2,1};
    assert(v2 && fwrite(header,sizeof header,1,v2)==1 && fwrite(&pair,offsetof(WheelPair,quick),1,v2)==1);
    assert(fclose(v2)==0); load_fixture();
    ++load_generation; player_context(ctrl,actor,eq);
    stock_selection=measure_wielded;
    set_pick(MARKED_PICK,1,2); set_pick(PREVIOUS_PICK,4,1); set_pick(CURRENT_PICK,1,0);
    assert(synchronize(actor,eq) && session.pair.active==1);
    switch_wheel(actor,eq); assert(session.pair.active==0);
    expect_pick(MARKED_PICK,-1,-1); expect_pick(PREVIOUS_PICK,-1,-1);
    /* Rapid Inventory page flips before a native wield update cannot adopt
       the stale numeric sectors as this page's target or fallback. */
    switch_wheel(actor,eq); expect_pick(MARKED_PICK,1,2); expect_pick(PREVIOUS_PICK,4,1);
    observe_wielded(-1,0); assert(settling_selection);
    observe_wielded(1,0); assert(!settling_selection); expect_pick(PREVIOUS_PICK,4,1);
    switch_wheel(actor,eq); observe_wielded(1,0); expect_pick(PREVIOUS_PICK,-1,-1);
    set_pick(MARKED_PICK,4,0); observe_wielded(1,1); expect_pick(PREVIOUS_PICK,1,0);
    switch_wheel(actor,eq); expect_pick(MARKED_PICK,1,2);
    observe_wielded(4,0); expect_pick(PREVIOUS_PICK,4,1);
    /* Returning to I with the identical raw current (same sector/ammo,
       different instance) must still reconcile the page immediately. */
    switch_wheel(actor,eq); observe_wielded(4,0);
    assert(!settling_selection); expect_pick(MARKED_PICK,4,0); expect_pick(PREVIOUS_PICK,1,0);
    observe_wielded(4,1); expect_pick(PREVIOUS_PICK,4,0);
    /* Reorder the marked and wielded item with another occupied slot. */
    set_ref(menu,0x198,items[1]+0x28); *(int *)(menu+0xf8)=1; assign_picker(menu);
    expect_pick(MARKED_PICK,1,0); observe_wielded(1,1); expect_pick(PREVIOUS_PICK,1,0);
    switch_wheel(actor,eq); observe_wielded(4,0);
    set_pick(MARKED_PICK,-1,-1); /* Native player unmarks II only. */
    force_failure=true; switch_wheel(actor,eq);
    assert(session.pair.active==1 && !session.recovery); expect_pick(MARKED_PICK,-1,-1);
    switch_wheel(actor,eq); expect_pick(MARKED_PICK,1,0);
    load_fixture(); ++load_generation; player_context(ctrl,actor,eq);
    assert(get_pair(actor,eq,NULL) && !session.pair.active);
    switch_wheel(actor,eq); expect_pick(MARKED_PICK,-1,-1);
    /* Taking I's marked weapon onto II clears its former mark permanently. */
    set_ref(menu,0x198,items[1]+0x28); *(int *)(menu+0xf8)=2; assign_picker(menu);
    switch_wheel(actor,eq); expect_pick(MARKED_PICK,-1,-1);
    switch_wheel(actor,eq); set_pick(MARKED_PICK,2,1);
    Object ref=items[1]; assert(deposit_weapon(overflow,&ref,1));
    expect_pick(MARKED_PICK,-1,-1);
    withdraw_fixture(1);
    set_ref(menu,0x198,items[5]+0x28); *(int *)(menu+0xf8)=2; assign_picker(menu);
    expect_pick(MARKED_PICK,-1,-1);
    set_pick(MARKED_PICK,2,0);
    switch_wheel(actor,eq); settings_row[0x180]=0;
    switch_wheel(actor,eq); expect_pick(MARKED_PICK,-1,-1);
    settings_row[0x180]=1;
    assert(quick_swap_enabled());
    *(int *)(profile+0x488)=1; assert(!quick_swap_enabled()); *(int *)(profile+0x488)=0;
    WheelPair corrupt=session.pair;
    corrupt.quick[1].marked=(WeaponPick){fixture_id(5),INT_MAX};
    assert(!valid_pair(&corrupt));
}

static void verify_profile_upgrade(void)
{
    wchar_t tmp[MAX_PATH],dir[MAX_PATH],old_path[MAX_PATH],lock_path[MAX_PATH];
    assert(GetTempPathW(ARRAYSIZE(tmp),tmp));
    assert(swprintf(fixture_profile,ARRAYSIZE(fixture_profile),L"%lswheel-profile-%lu",tmp,GetCurrentProcessId())>0);
    assert(CreateDirectoryW(fixture_profile,NULL));
    assert(swprintf(dir,ARRAYSIZE(dir),L"%ls\\HFW Second Weapon Wheel",fixture_profile)>0 && CreateDirectoryW(dir,NULL));
    assert(swprintf(old_path,ARRAYSIZE(old_path),L"%ls\\loadouts.bin",dir)>0);
    assert(swprintf(lock_path,ARRAYSIZE(lock_path),L"%ls\\loadouts.lock",dir)>0);
    WheelPair legacy={0};
    legacy.page[0].slot[2]=fixture_id(1);
    DWORD header[]={2,1};
    FILE *file=_wfopen(old_path,L"wb");
    assert(file && fwrite(header,sizeof header,1,file)==1 && fwrite(&legacy,offsetof(WheelPair,quick),1,file)==1);
    assert(fclose(file)==0 && open_library() && library.count==1);
    WheelPair updated=library.pairs[0];
    updated.quick[0].marked=(WeaponPick){fixture_id(1),1};
    int index=0;
    assert(store_pair(&index,&updated) && CloseHandle(library_lock));
    assert(open_library() && !memcmp(&library.pairs[0],&updated,sizeof updated));
    assert(CloseHandle(library_lock));
    file=_wfopen(old_path,L"rb");
    DWORD original_header[2]; BYTE original_record[offsetof(WheelPair,quick)];
    assert(file && fread(original_header,sizeof original_header,1,file)==1 && !memcmp(original_header,header,sizeof header));
    assert(fread(original_record,sizeof original_record,1,file)==1 && !memcmp(original_record,&legacy,sizeof original_record));
    assert(fgetc(file)==EOF && fclose(file)==0);
    assert(DeleteFileW(library_path) && DeleteFileW(old_path) && DeleteFileW(lock_path));
    assert(RemoveDirectoryW(dir) && RemoveDirectoryW(fixture_profile));
}

static void verify_stationary_mouse_release(void)
{
    /* Same numeric current and hover, different instances at four o'clock.
       The game can already have a different fallback weapon in hand. */
    const int sector=2;
    ++load_generation;
    player_context(ctrl,actor,eq);
    memset(slots,0,sizeof slots);
    slots[sector]=items[0];
    session.pair=(WheelPair){.anchor=melee_anchor(actor,eq)};
    assert(snapshot(actor,eq,&session.pair.page[0]));
    session.pair.page[1].slot[sector]=fixture_id(1);
    session.pair.page[1].slot[0]=fixture_id(2);
    session.index=-1; session.bound=true; session.checked_stash=true;
    session.opened=333; *(uint64_t *)(ctrl+0x98)=session.opened; ctrl[0xd9]=1;
    settings_row[0x180]=0;
    set_pick(CURRENT_PICK,sector,0); set_pick(0x8c,sector,0);
    for (int i=0;i<3;++i) set_ref(items[i],0x88,weapon_entities[i]);
    pending=true;
    apply_pending(eq,WEAPON_GROUP,true);
    assert(session.pair.active==1 && mouse_release_controller==ctrl && slots[sector]==items[1]);
    Object entities[WHEEL_SLOTS]={0};
    entities[sector]=weapon_entities[1]; entities[0]=weapon_entities[2];
    set_ref(ctrl,0xc0,entities); *(int *)(ctrl+0xb8)=*(int *)(ctrl+0xbc)=WHEEL_SLOTS;
    set_ref(wield,0x58,weapon_entities[2]);
    assert(!needs_mouse_release(ctrl,game+0x122b3d9));
    /* Native sets the closed timestamp before action 6. It can take this
       path on the first destination update, without another hover callback. */
    *(uint64_t *)(ctrl+0x98)=closed;
    expect_pick(CURRENT_PICK,sector,0); expect_pick(0x8c,sector,0);
    finish_mouse_release(ctrl,game+0x122d73d);
    assert(needs_mouse_release(ctrl,game+0x122b3d9));
    assert(!needs_mouse_release(ctrl,game+0x122b284)); /* native quick tap */
    set_ref(wield,0x60,weapon_entities[1]); assert(!needs_mouse_release(ctrl,game+0x122b3d9));
    set_ref(wield,0x58,weapon_entities[1]); set_ref(wield,0x60,weapon_entities[2]);
    assert(needs_mouse_release(ctrl,game+0x122b3d9)); /* pending takes precedence */
    entities[sector]=weapon_entities[0]; assert(!needs_mouse_release(ctrl,game+0x122b3d9));
    entities[sector]=NULL; assert(!needs_mouse_release(ctrl,game+0x122b3d9));
    entities[sector]=weapon_entities[1];
    locked=true; assert(!needs_mouse_release(ctrl,game+0x122b3d9)); locked=false;
    ++load_generation; assert(!needs_mouse_release(ctrl,game+0x122b3d9)); --load_generation;
    finish_mouse_release(ctrl,game+0x122b98a);
    assert(!mouse_release_controller && !needs_mouse_release(ctrl,game+0x122b3d9));
    session.opened=334; *(uint64_t *)(ctrl+0x98)=session.opened; session.pad=true;
    pending=true; apply_pending(eq,WEAPON_GROUP,true);
    assert(!session.pair.active && !mouse_release_controller);
    assert(switch_wheel(actor,eq) && !mouse_release_controller); /* inventory path */
    set_ref(ctrl,0xc0,NULL); set_ref(wield,0x60,NULL); set_ref(wield,0x58,NULL);
    settings_row[0x180]=1;
}

/* Open the gameplay wheel, tap the binding and run the native query. */
static void tap_wheel(void)
{
    static uint64_t opened=5000;
    input[0x4640+0x1b8]=1; input[0x4660+toggle[0].code[0]]=0;
    *(uint64_t *)(ctrl+0x98)=++opened;
    on_button(ctrl,input);
    input[0x4660+toggle[0].code[0]]=1; on_button(ctrl,input); assert(pending);
    apply_pending(eq,WEAPON_GROUP,true); assert(!pending);
    input[0x4660+toggle[0].code[0]]=0; on_button(ctrl,input);
}

static void reopen_save(void)
{
    load_fixture(); card_history=library;
    ++load_generation; player_context(ctrl,actor,eq);
}

/* Buy and equip on II, return to I, then sell one of the new weapons. The
   layout file and the next game load still name the sold instance. */
static void verify_sold_weapon(void)
{
    InventoryMap *carried=(InventoryMap *)(inv+0x60);
    memset(stash_slots,0,sizeof stash_slots); ((InventoryMap *)(overflow+0x58))->used=0;
    for (int i=0;i<9;++i) bag[i].hash=i+1;
    carried->used=9;
    WheelPair pair={.anchor=melee_anchor(actor,eq)};
    pair.page[0].slot[0]=fixture_id(0); pair.page[0].slot[3]=fixture_id(1);
    pair.page[1].slot[1]=fixture_id(5); pair.page[1].slot[2]=fixture_id(6); pair.page[1].slot[4]=fixture_id(7);
    pair.quick[1].marked=(WeaponPick){fixture_id(6),1};
    pair.quick[1].previous=(WeaponPick){fixture_id(7),0};
    library=(Library){.version=LIBRARY_VERSION}; upgrade_pending=false;
    int index=-1; assert(store_pair(&index,&pair) && index==0);
    memset(slots,0,sizeof slots); slots[0]=items[0]; slots[3]=items[1];
    memset(ctrl+MARKED_PICK,0xff,sizeof(NativePick)*3);

    /* A carried weapon that is still loading, or a bag that disagrees with
       its own count, proves nothing. The slots and the file are untouched. */
    reopen_save();
    handles[6][15]=0; tap_wheel();
    assert(!session.pair.active && slots[0]==items[0] && !memcmp(session.pair.page,pair.page,sizeof pair.page));
    handles[6][15]=8; bag[6].hash=0; tap_wheel();
    assert(!session.pair.active && slots[0]==items[0] && !memcmp(session.pair.page,pair.page,sizeof pair.page));
    load_fixture(); assert(!memcmp(library.pairs[0].page,pair.page,sizeof pair.page));

    /* Sold: the bag is complete without it. The first tap switches. */
    --carried->used; reopen_save(); tap_wheel();
    assert(session.pair.active==1 && !session.notice && !session.recovery);
    assert(slots[1]==items[5] && !slots[2] && slots[4]==items[7] && !slots[0] && !slots[3]);
    WheelPair cleaned=pair;
    cleaned.active=1; cleaned.page[1].slot[2]=empty_id; cleaned.quick[1].marked=(WeaponPick){0};
    assert(!memcmp(&session.pair.page,&cleaned.page,sizeof cleaned.page));
    assert(!memcmp(&session.pair.quick[1],&cleaned.quick[1],sizeof cleaned.quick[1]));
    expect_pick(MARKED_PICK,-1,-1); expect_pick(PREVIOUS_PICK,4,0);

    /* Save on either wheel and reload. Both pages stay linked. */
    reopen_save(); assert(library.count==1 && !memcmp(library.pairs[0].page,cleaned.page,sizeof cleaned.page));
    tap_wheel(); assert(session.index==0 && !session.pair.active && slots[0]==items[0] && slots[3]==items[1]);
    reopen_save(); tap_wheel(); assert(session.index==0 && session.pair.active==1 && slots[1]==items[5] && !slots[2]);

    /* Getting the same instance back does not put it back on the wheel. */
    bag[6].hash=7; ++carried->used;
    tap_wheel(); tap_wheel(); assert(session.pair.active==1 && !slots[2] && library.count==1);
}

int main(int argc, char **argv)
{
    assert(argc==2); verify_image(argv[1]); setup();
    map_picker(manager); assert(!strcmp(heading,"I") && !session.pair.active);
    click(false); assert(session.pair.active==1 && removals==6 && !strcmp(heading,"II"));
    for (int i=0;i<6;++i) assert(!slots[i]);
    click(true); assert(session.pair.active==0 && assignments==6);
    for (int i=0;i<6;++i) assert(slots[i]==items[i]);
    click(true);
    *(int *)(menu+0xf8)=4; assign_picker(menu);
    assert(slots[4]==items[6] && session.pair.page[1].slot[4].bytes[0]==7);
    set_ref(menu,0x198,items[7]+0x28); *(int *)(menu+0xf8)=0; assign_picker(menu);
    Loadout edited; assert(snapshot(actor,eq,&edited));
    WheelPair found; assert(find_pair_in(&library,actor,&edited,&session.pair.anchor,&found)==0 && found.active==1);
    FILE *file=_wfopen(library_path,L"rb"); assert(file);
    Library disk={0}; assert(fread(&disk,1,sizeof disk,file)==offsetof(Library,pairs)+sizeof(WheelPair)); fclose(file);
    assert(disk.count==1 && !memcmp(disk.pairs[0].page,found.page,sizeof found.page));
    InterlockedIncrement(&load_generation); map_picker(manager);
    assert(session.pair.active==1);
    bag[2].hash=0;
    click(false); assert(session.pair.active==1 && !strcmp(heading,"A saved weapon is unavailable"));
    bag[2].hash=3;
    force_failure=true; click(false);
    Loadout recovered; assert(snapshot(actor,eq,&recovered) && !memcmp(&edited,&recovered,sizeof edited));
    click(false); assert(!session.pair.active);
    locked=true; click(true); assert(!session.pair.active); locked=false;
    focus=false; sample[0x20+36]=1; map_picker(manager); assert(observed_button && !session.pair.active);
    focus=true; sample[0x20+36]=0; map_picker(manager);
    set_ref(inventory_menu,0x1b8,eq); set_ref(inventory_menu,0x138,items[2]); unassign_inventory(inventory_menu);
    assert(!slots[2] && equal_id(&session.pair.page[0].slot[2],&empty_id));
    /* Gamepad and keyboard edges are distinct, and the gameplay binding
       remains functional when no HUD can be painted. */
    input[0x4640+0x1b8]=1; *(uint64_t *)(ctrl+0x98)=300;
    on_button(ctrl,input); assert(!pending);
    input[0x4660+176]=1; on_button(ctrl,input); assert(!pending);
    input[0x4660+176]=0; input[0x4660+177]=1; on_button(ctrl,input); assert(pending);
    apply_pending(eq,WEAPON_GROUP,true); assert(!pending && session.pair.active==1 && slots[4]==items[6]);
    on_button(ctrl,input); assert(!pending);
    input[0x4640+0x1b8]=0; input[0x4660+36]=1; on_button(ctrl,input); assert(!pending);
    input[0x4660+36]=0; on_button(ctrl,input);
    input[0x4660+36]=1; on_button(ctrl,input); assert(pending);
    ++load_generation; apply_pending(eq,WEAPON_GROUP,true); assert(!pending && session.pair.active==1);
    /* Use the same mouse button in the Inventory picker and the open wheel.
       The adjacent side button cannot queue a change, and a hold has one edge. */
    toggle[0]=binding("Mouse4",false);
    assert(toggle[0].code[0]==204 && binding("Mouse5",false).code[0]==205);
    click(false); assert(!session.pair.active);
    input[0x4640+0x1b8]=1; input[0x4660+205]=1;
    on_button(ctrl,input); assert(!pending);
    input[0x4660+204]=1; on_button(ctrl,input); assert(pending);
    assert(input[0x2aa8+24*204]==3 && input[0x2aa8+24*205]==0);
    apply_pending(eq,WEAPON_GROUP,true); assert(session.pair.active==1);
    on_button(ctrl,input); assert(!pending);
    verify_page_display();
    library.pairs[0].anchor = empty_id;
    Loadout blank = {0};
    library.pairs[0].page[1] = blank;
    assert(find_pair_in(&library,actor,&blank,&empty_id,&found)==0 && found.active==1);
    bag[0].hash=0;
    assert(find_pair_in(&library,actor,&blank,&empty_id,&found)==-1);
    verify_card_layout();
    verify_picker_numeral();
    verify_grid();
    verify_trader();
    verify_exclusive_upgrade();
    verify_stash_deposits();
    verify_independent_quick_swap();
    verify_stationary_mouse_release();
    verify_sold_weapon();
    assert(DeleteFileW(library_path));
    verify_profile_upgrade();
    puts("Passed Steam hook sites, bindings, loadouts, stationary mouse release, recovery, HUD, cards, trader Sell markers, stash transfers, sold weapons, per-wheel Quick Swap and migrations.");
}
