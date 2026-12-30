#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdbool.h>
#undef NDEBUG
#include <assert.h>

static bool in_game = true;
static HWND test_foreground(void) { return in_game ? (HWND)(uintptr_t)1 : NULL; }
static DWORD test_window_pid(HWND window, DWORD *pid)
{
    assert(window);
    *pid = GetCurrentProcessId();
    return 1;
}
#define GetForegroundWindow test_foreground
#define GetWindowThreadProcessId test_window_pid
#define wheel_sound_request test_surge_request
#include "../OutfitWheel/OutfitWheel.c"
#undef wheel_sound_request
static BYTE combat[0x78], combat_config[0x78], triple[0xd8], triple_selected[0xd8];
static BYTE triple_back[0x40], triple_lit[0x40];

static BYTE actor[0x180], player[0x200], controller[0x200], inventory[0xb0], outfit[0x188], equipment[8];
static BYTE config[0x70], slot[32], settings[0x40], part[0x30], handle[32], record[0x30], entity[0x30];
static BYTE resources[10][0x110], items[10][0x120], handles[10][32], records[10][0x30];
static Object parts[] = {part};
static InventorySlot stacks[16], global_context;
static BYTE mgr[0x30], context[8], sample[0x1e0];
static char names[10][16];
static BYTE input_state[0x48c0], axis_config[0xd0], axis_binding[0x30];
static BYTE economy[0x1c8], palette_ref[8], palette[0xb0];
static BYTE tribe[0x30], class_tag[0x30], description[0x30], localized_name[8], text_vt[0x30];
static Object tag_list[] = {tribe,NULL,class_tag};
static float stick[4];
static BYTE weapon_config[0xf0], actions[6];
static int action_keys[6]={157,158,159,160,161,162};
static BYTE last_buttons[0x1e0];
static bool masked[6];
static int last_weapon_slot = -1, weapon_selections;
static int equip_count, plain_count, last_action, hover_count, active_index;
static Object last_equipped;
static bool locked;
static BYTE outfit_entity[0xb0], upgrade_component[0x60], weave_component[0x60];
static BYTE upgrade_save[0x30], weave_save[0x38], upgrade_vt[8], weave_vt[8];
static BYTE sockets[4][0x18], socket_definitions[4][0x38];
static BYTE base_skills[0x30], path[0x40], stages[2][0x50], stats[6][0x30];
static BYTE levels[10][0x30], descriptions[6][0x40], skill_text[6][0x10], skill_vt[0x28], skill_art[6][0x30];
static Object base_rows[4], stage_rows[2][6], stage_refs[]={stages[0],stages[1]};
static int skill_lookups, combat_lookups;
static const char *const skill_labels[]={"Power Attack+","Resonator Buildup","Resonator Damage","Valor Surge Master","Resonator Blast+","Energized Duration"};
static Object base_for(Object res) { assert(res==resources[1] || res==resources[2] || res==resources[3]); ++skill_lookups; return base_skills; }
static Object upgrades_for(Object res) { assert(res==resources[1]); return path; }
static int live_strings;
static void fake_string(char **s, const char *text)
{
    *s = _strdup(text);
    assert(*s);
    ++live_strings;
}
static char **skill_string(Object text,char **out) { fake_string(out,(char *)ref_at(text,8)); return out; }
static Object saved_data[] = {upgrade_save, NULL, weave_save};
static Object upgrade_type(Object data) { assert(data==upgrade_save); return game+0x21e9de0; }
static Object weave_type(Object data) { assert(data==weave_save); return game+0x21e6fa0; }
static int max_upgrade(Object item) { assert(item==items[1] || item==items[3]); return 5; }

static void put(Object o, size_t n, Object value) { *(Object *)(o+n) = value; }
static Object fake_player(int index) { assert(!index); return player; }
static Object fake_component(Object store, Object type)
{
    if (store == outfit_entity+0xa0) {
        if (type == game+0x21e9230) return upgrade_component;
        assert(type==game+0x21e71b0);
        return weave_component;
    }
    assert(store == actor+0xa0);
    if (type == game+0x21b5020) { ++combat_lookups; return combat; }
    if (type == game+0x21e41d0) return inventory;
    if (type == game+0x21cad60) return outfit;
    assert(type == game+0x21e7310);
    return equipment;
}
static Object fake_settings(Object r) { assert(r); return settings; }
static int fake_slot(Object o, Object s) { assert(o == outfit && s == slot); return 0; }
static int fake_item_index(Object e, Object item) { assert(e == equipment); return item == items[active_index] ? 0 : -1; }
static bool fake_equip(Object a, Object item, Object s, bool look)
{
    assert(a == actor && s == slot && !look);
    ++equip_count;
    last_equipped = item;
    outfit[0x180] = look; /* EquipOutfitItem always drops an applied look. */
    return true;
}
static bool fake_set_equipment(Object e, Object item, int index, bool force)
{
    assert(e == equipment && index == 0 && !force);
    ++plain_count;
    last_equipped = item;
    return true;
}
static int global_key(const InventoryMap *m, const ItemId *id) { assert(m->used == 1 && (Object)id == game+0x1831870); return 0; }
static bool fact(Object c, const ItemId *id, BYTE *v) { assert(c == context && same_id(id,&disabled_fact)); *v = locked; return true; }
static void fake_name(char **s, Object res, BYTE full) { assert((full!=0)==(res!=resources[8] && res!=resources[9])); fake_string(s,(char *)ref_at(res,0x48)); }
static void drop_string(char **s) { assert(*s && live_strings>0); free(*s); *s = NULL; --live_strings; }
static int get_slot(void *unused, int p) { assert(!unused && !p); return 0; }
static bool buttons(void *unused, int n, BYTE *out) { assert(!unused && !n); memcpy(out,sample,sizeof sample); return true; }
static float *axis(Object input, float *out, int n)
{
    assert(input == input_state && n==2);
    int owner = *wheel_axis_owner(input);
    assert(owner != -1);
    if (owner == n) memcpy(out,stick,sizeof stick);
    else memset(out,0,sizeof stick);
    return out;
}
static char **class_name(Object resource,char **value)
{
    assert(resource == localized_name);
    fake_string(value,"Warrior");
    return value;
}
static bool slot_pressed(Object input,Object action)
{
    assert(input==input_state && action>=actions && action<actions+6);
    int i=(int)(action-actions), key=0x20+action_keys[i];
    return !masked[i] && sample[key] && !last_buttons[key];
}
static void mask_slot(Object input,Object action,BYTE mode,BYTE *flags)
{
    assert(input==input_state && mode==3 && flags && !*flags);
    masked[action-actions]=true;
}
static void stock_aim(Object c, Object input)
{
    assert(c==controller && input);
    ++hover_count;
    if (*(uint64_t *)(c+0x98)==CLOSED_TIME || c[0xa0]) return;
    for (int i=0;i<6;++i) {
        if (!masked[i] && sample[0x20+action_keys[i]]) {
            masked[i]=true; last_weapon_slot=i; ++weapon_selections;
            break;
        }
    }
}
static void stock_dispatch(Object c, int action) { assert(c==controller); last_action = action; }
static Object icon_for(Object item) { return item; }

static BYTE manager[0x210], logic[0x3a0], templates[168*6], stock[0x170], donor[0xd8], frame[0x170];
static BYTE window[8], display[8], prefs[8], window_vt[0xb0], display_vt[0x190], prefs_vt[0x200];
static Object stock_children[160], children[160], configs[160], widgets[160];
static BYTE level_template[0xd8], weave_template[0xd8], diamond_empty[0x40], diamond_full[0x40];
static BYTE weave_locked[0x40], weave_empty[0x40], weave_full[0x40];
static BYTE divider_template[0xd8], divider_art[0x40];
static BYTE arrow_template[0xd8], arrow_art[0x40];
static BYTE arc_templates[SECTORS][0xd8], arc_art[SECTORS][0x40];
static int node_count;
static Point mouse;
static char last_title[256], last_prompt[128], last_category[128];
static char label_text[128][1024];

static void hud_objects(Object c, Object *m, Object *cfg) { assert(c==controller); *m=manager; *cfg=logic; }
static Object hud_root(Object m, Object cfg) { assert(m==manager && cfg==donor); return stock; }
static Object make_resource(Object type)
{
    assert(type==game+GROUP_TYPE || type==game+IMAGE_TYPE || type==game+TEXT_TYPE);
    return calloc(1,0xe0);
}
static void drop_resource(Object res)
{
    assert(res);
    for (int i=0; i<6; ++i)
        if (res==skill_art[i]) assert(InterlockedDecrement((volatile LONG *)(res+0x18))>=0);
}
static Object attach(Object parent, Object cfg)
{
    assert(node_count < (int)ARRAYSIZE(configs));
    Object element = calloc(1,0x260);
    assert(element);
    configs[node_count] = cfg;
    widgets[node_count++] = element;
    put(element,0x28,cfg);
    put(element,0x40,parent);
    put(element,0x50,(Object)children);
    *(int *)(element+0x248)=15;
    *(float *)(element+0x240)=(float)*(int *)(cfg+0x50);
    int ix = (*(int *)(parent+0x48))++;
    ((Object *)ref_at(parent,0x50))[ix] = element;
    return element;
}
static int visibility_calls;
static void show(Object el, bool shown, float t) { assert(el && t==0); el[0x78]=shown; ++visibility_calls; }
static void fake_resize(Object el);
static bool text_to(Object el, char **s)
{
    Object cfg=ref_at(el,0x28);
    int mode=*(int *)(cfg+0xc8);
    /* In 0.1.1 this first SetText measured a fixed 36-unit glyph against
       a 22-unit box, even on a hidden element. Native mode 5 never returned. */
    assert(mode!=5);
    assert(!strstr(*s,"Key_Special_Check"));
    assert(!strstr(*s,"<input-action-icon name=WeaponSlot"));
    if (el==hud.prompt || el==hud.pages) assert(mode==0);
    if (el==hud.title || el==hud.category) assert(mode==1);
    if (!strcmp(label_text[cfg[23]],*s)) return false;
    assert(strlen(*s)<sizeof label_text[0]);
    strcpy(label_text[cfg[23]],*s);
    fake_resize(el);
    if (el==hud.title) snprintf(last_title,sizeof last_title,"%s",*s);
    if (el==hud.prompt) snprintf(last_prompt,sizeof last_prompt,"%s",*s);
    if (el==hud.category) snprintf(last_category,sizeof last_category,"%s",*s);
    return true;
}
static int texture_writes;
static void texture(Object el, Object tex) { assert(el && tex); ++texture_writes; put(el,0x148,tex); }
static int fake_style_font(Object style) { assert(style==frame); return 15; }
static void fake_layout(Object el) { assert(el && *(int *)(el+0x248)>0); }
static void fake_resize(Object el)
{
    Object cfg=ref_at(el,0x28);
    const char *text = label_text[cfg[23]];
    int font = *(int *)(el+0x248);
    if (*(int *)(cfg+0xc8)==HUD_TEXT_AUTO_SIZE) {
        *(float *)(el+0x20)=(float)strlen(text)*font*0.6f;
    } else if (*(int *)(cfg+0xc8)==HUD_TEXT_WRAP_AUTO_SIZE) {
        /* Approximate word advances only. Actual glyph metrics and break rules come from the game. */
        float width = *(float *)(el+0x240), line = 0, widest = 0, space = 0;
        int lines = 1;
        while (*text) {
            if (*text==' ') { space += font*0.4f; ++text; continue; }
            float word = 0;
            while (*text && *text!=' ') {
                if (((unsigned char)*text & 0xc0)!=0x80) word += font*0.6f;
                ++text;
            }
            if (line && line+space+word>width) {
                widest = fmaxf(widest,line);
                line = 0; ++lines;
            }
            line += (line ? space : 0)+word;
            space = 0;
        }
        *(float *)(el+0x20)=fmaxf(widest,line);
        *(float *)(el+0x24)=(float)(lines*font);
    }
}
static void fake_text_box(Object el, const float *box)
{
    *(float *)(el+0x240)=*(float *)(el+0x20)=box[0];
    *(float *)(el+0x244)=*(float *)(el+0x24)=box[1];
}
static void fake_image_box(Object el, const float *box)
{
    *(float *)(el+0x20)=box[0];
    *(float *)(el+0x24)=box[1];
}
static float *position(Object el, float *out, bool centred)
{
    memset(out,0,4*sizeof *out);
    if (!centred && el==frame) { out[0]=-960; out[1]=-540; return out; }
    if (!centred) { out[0]=420; out[1]=-120; }
    for (; el; el=ref_at(el,0x40)) {
        Object cfg = ref_at(el,0x28);
        out[0] += *(float *)(cfg+0x40);
        out[1] += *(float *)(cfg+0x44);
    }
    return out;
}
static Object frame_for(Object tree, Object cfg) { assert(tree==frame && cfg==donor); return frame; }
static void convert(Object d, float *x, float *y, float aspect) { assert(d==display && aspect>1); *x *= 960; *y *= 540; }
static void get_mouse(Object d, float *x, float *y) { assert(d==display); *x=mouse.x; *y=mouse.y; }
static void move_mouse(Object d, float x, float y) { (void)d; (void)x; (void)y; assert(!"Outfit wheel warped the mouse"); }
static bool special(Object p) { assert(p==prefs); return false; }
static const int *origin(Object w) { static const int zero[2]; assert(w==window); return zero; }

static void sites(const char *path)
{
    wchar_t wide[512];
    assert(MultiByteToWideChar(CP_UTF8,0,path,-1,wide,ARRAYSIZE(wide)) && supported_game(wide));
    HANDLE file = CreateFileW(wide,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    assert(file!=INVALID_HANDLE_VALUE);
    HANDLE map = CreateFileMappingW(file,NULL,PAGE_READONLY|SEC_IMAGE_NO_EXECUTE,0,0,NULL);
    assert(map);
    Object image = MapViewOfFile(map,FILE_MAP_READ,0,0,0);
    assert(image && matching_sites(image));
    IMAGE_DOS_HEADER *dos = (void *)image;
    IMAGE_NT_HEADERS64 *pe = (void *)(image+dos->e_lfanew);
    assert(wheel_sound_matches(image,pe->OptionalHeader.ImageBase));
    UnmapViewOfFile(image); CloseHandle(map); CloseHandle(file);
}
static void globals_page(size_t at)
{
    assert(VirtualAlloc(game + (at & ~(size_t)0xfff),4096,MEM_COMMIT,PAGE_READWRITE));
}

static void setup(void)
{
    game = VirtualAlloc(NULL,0x8990000,MEM_RESERVE,PAGE_NOACCESS);
    assert(game);
    globals_page(0x897a600); globals_page(0x2343800); globals_page(0x1831870);
    globals_page(0x8983150);
    put(game,0x8983150,economy); put(economy,0x1c0,palette_ref); put(palette_ref,0,palette);
    *(float *)(palette+0x40+6*16)=0.56f;
    put(input_state,0x4870,axis_config); put(axis_config,0x88,axis_binding);
    put(controller,0x30,weapon_config);
    for (int i=0; i<6; ++i) put(weapon_config,0xb8+8*i,actions+i);
    *(int *)(axis_binding+0x28)=1;
    put(game,0x897a600,mgr); put(game,0x2343800,display); put(game,0x2343750,prefs); put(game,0x23437c8,window);
    put(display,0,display_vt); put(prefs,0,prefs_vt); put(window,0,window_vt);
    put(display_vt,0x168,(Object)convert); put(display_vt,0x170,(Object)get_mouse); put(display_vt,0x148,(Object)move_mouse);
    put(prefs_vt,0x1f0,(Object)special); put(window_vt,0xa8,(Object)origin);
    put(manager,0x1c0,frame); put(manager,0x1f0,frame); put(frame,0x28,donor);
    *(float *)(frame+0x20)=1920; *(float *)(frame+0x24)=1080;
    put(stock,0x28,donor); put(stock,0x50,(Object)stock_children); put(donor,0xb8,frame);
    put(logic,0x70,donor); put(logic,0xf0,donor); put(logic,0xf8,donor);
    put(logic,0x160,donor);
    put(logic,0x298,arrow_template);
    *(float *)(logic+0x350)=182.5f;
    put(arrow_template,0,game+IMAGE_TYPE); put(arrow_template,0xb8,arrow_art);
    memcpy(arrow_template+0x80,(float[]){1,0.9f,0.8f,0.95f},16);
    arrow_template[0xc8]=1;
    for (int i=0;i<SECTORS;++i) {
        Object arc=arc_templates[i];
        put(templates+i*0xa8,0x40,arc);
        put(arc,0,game+IMAGE_TYPE); put(arc,0xb8,arc_art[i]);
        *(float *)(arc+0x40)=-sector_x[i]*0.7f;
        *(float *)(arc+0x44)=sector_y[i]*0.7f;
        *(float *)(arc+0x98)=i*60.0f;
        arc[0xc9]=i==3;
    }
    put(donor,0,game+IMAGE_TYPE); put(divider_template,0,game+IMAGE_TYPE);
    put(divider_template,0xb8,divider_art);
    *(float *)(divider_template+0x8c)=0.53333336f;
    *(float *)(divider_template+0x98)=*(float *)(divider_template+0x9c)=90;
    put(logic,0x238,level_template); put(level_template,0xb8,diamond_empty); put(logic,0x248,diamond_full);
    put(logic,0x198,weave_template); put(weave_template,0xb8,weave_locked);
    put(logic,0x1a8,weave_empty); put(logic,0x1b0,weave_full);
    *(float *)(weave_template+0x80)=0.48675f;
    *(float *)(logic+0x1c0+5*16)=0.4f;
    donor[0xc8]=donor[0xc9]=1;
    put(templates,0,triple); put(templates,0x20,triple_selected);
    put(triple,0xb8,triple_back); put(triple_selected,0xb8,triple_lit);
    put(logic,0x290,templates); *(int *)(logic+0x288)=6; put(templates,0x10,donor); put(templates,0x30,donor);
    put(player,0x48,actor); put(controller,0x48,actor); actor[8]=4;
    put(outfit,0x30,config); put(config,0,game+0x194aa40); put(config,0x60,slot);
    memcpy(slot+8,&outfit_slot_id,16);
    *(InventoryMap *)(inventory+0x60)=(InventoryMap){stacks,10,16};
    *(InventoryMap *)(mgr+0x18)=(InventoryMap){&global_context,1,1};
    global_context.item=context; global_context.hash=1;
    *(int *)(settings+0x28)=1; put(settings,0x30,(Object)parts); put(part,0x20,slot);
    put(handle,0,record); put(record,0x20,entity); record[0x10]=73;
    memcpy(class_tag+8,&class_tags[2],sizeof(ItemId));
    put(class_tag,0x20,description); put(description,0x20,localized_name);
    put(localized_name,0,text_vt); put(text_vt,0x20,(Object)class_name);
    for (int i=0; i<10; ++i) {
        stacks[i].hash=1; stacks[i].item=items[i]; stacks[i].key.bytes[0]=73;
        items[i][8]=(BYTE)(i+1); *(int *)(items[i]+0x50)=1;
        put(items[i],0x48,handles[i]); put(handles[i],0,records[i]);
        *(uint64_t *)(handles[i]+8)=(uint64_t)0x80 << 52;
        put(records[i],0x20,resources[i]); put(resources[i],0x20,handle);
        resources[i][0xb0]=3; resources[i][0xd2]=5;
        resources[i][0xd1]=6;
        if (i != 2) {
            *(int *)(resources[i]+0xd8)=ARRAYSIZE(tag_list);
            put(resources[i],0xe0,(Object)tag_list);
        }
        snprintf(names[i],sizeof names[i],"Outfit %d",i); put(resources[i],0x48,(Object)names[i]);
    }
    memcpy(resources[8]+8,&excluded[0],16); resources[9][0xd2]=1;
    maximum_upgrade=max_upgrade;
    put(items[1],0x88,outfit_entity);
    *(int *)(upgrade_component+0x54)=1;
    *(int *)(weave_component+0x50)=*(int *)(weave_component+0x54)=4;
    put(weave_component,0x58,(Object)sockets);
    for (int i=0; i<4; ++i) {
        put(sockets[i],0x10,socket_definitions[i]); socket_definitions[i][0x30]=i!=3;
    }
    strcpy(names[8],"Elite Valor"); strcpy(names[9],"Melee Damage +2");
    put(sockets[0],0,items[8]); /* Authored weave still locked. */
    sockets[1][8]=sockets[2][8]=1;
    put(sockets[2],0,items[9]); resources[9][0xd1]=5;
    sockets[3][8]=1; put(sockets[3],0,items[8]); /* Non-player socket. */
    put(items[3],0x80,(Object)saved_data); *(int *)(items[3]+0x78)=*(int *)(items[3]+0x7c)=3;
    put(upgrade_save,0,upgrade_vt); put(upgrade_vt,0,(Object)upgrade_type);
    *(int *)(upgrade_save+0x20)=-1;
    put(weave_save,0,weave_vt); put(weave_vt,0,(Object)weave_type);
    *(int *)(weave_save+0x20)=*(int *)(weave_save+0x24)=1;
    put(weave_save,0x28,(Object)sockets);
    put(items[5],0x80,(Object)&saved_data[2]); *(int *)(items[5]+0x78)=*(int *)(items[5]+0x7c)=1;
    skill_settings=base_for; upgrade_settings=upgrades_for;
    for (int i=1; i<=3; ++i) {
        *(int *)(resources[i]+0x38)=*(int *)(resources[i]+0x3c)=1;
        put(resources[i],0x40,(Object)parts);
    }
    *(int *)(base_skills+0x20)=*(int *)(base_skills+0x24)=4; put(base_skills,0x28,(Object)base_rows);
    *(int *)(path+0x30)=*(int *)(path+0x34)=2; put(path,0x38,(Object)stage_refs);
    put(skill_vt,0x20,(Object)skill_string);
    for (int i=0; i<6; ++i) {
        stats[i][8]=(BYTE)(30+i); put(stats[i],0x28,descriptions[i]);
        put(descriptions[i],0x20,skill_text[i]); put(descriptions[i],0x38,skill_art[i]);
        put(skill_text[i],0,skill_vt); put(skill_text[i],8,(Object)skill_labels[i]);
        if (i<4) {
            base_rows[i]=levels[i];
            put(levels[i],0x20,stats[i]); *(int *)(levels[i]+0x28)=i==0 ? 2 : 1;
        }
        stage_rows[1][i]=levels[4+i];
        put(levels[4+i],0x20,stats[i]);
        *(int *)(levels[4+i]+0x28)=i>=4 ? 2 : 1;
    }
    /* The first upgrade already listed Buildup; it must not be counted twice. */
    stage_rows[0][0]=levels[5];
    *(int *)(stages[0]+0x40)=*(int *)(stages[0]+0x44)=1; put(stages[0],0x48,(Object)stage_rows[0]);
    *(int *)(stages[1]+0x40)=*(int *)(stages[1]+0x44)=5; put(stages[1],0x48,(Object)&stage_rows[1][1]);
    local_player=fake_player; component=fake_component; outfit_settings=fake_settings;
    slot_index=fake_slot; item_index=fake_item_index; equip_item=fake_equip; set_equipment=fake_set_equipment;
    find_key=global_key; read_bool=fact; display_name=fake_name; release_string=drop_string; item_icon=icon_for;
    hud_parts=hud_objects; hud_find=hud_root; construct=make_resource; release=drop_resource; add_child=attach;
    visible=show; set_text=text_to; make_string=fake_string; set_texture=texture; hud_position=position; find_child=frame_for;
    layout_text=fake_layout; resize_text=fake_resize; set_text_box=fake_text_box; set_image_box=fake_image_box;
    style_font_size=fake_style_font;
    input_slot=get_slot; read_buttons=buttons; read_axis=axis; stock_hover=stock_aim; stock_action=stock_dispatch;
    action_pressed=slot_pressed; consume_action=mask_slot;
    controls[0]=(Controls){binding("Shift",false),binding("B",false),binding("T",false)};
    controls[1]=(Controls){binding("LeftStick",true),binding("RightStick",true),binding("DPadUp",true)};
    valor_enabled=true;
    active_index=1;
}

static int starting_owner = -1;
static void tick(void)
{
    int *owners = (int *)(input_state+0x48b0);
    int slot = *(int *)(axis_binding+0x28);
    if (axis_config[0xc0]==1 || (axis_config[0xc0]==2 && input_state[0x4878])) slot ^= 1;
    owners[0]=owners[1]=starting_owner;
    for (int i=0;i<6;++i) if (!sample[0x20+action_keys[i]]) masked[i]=false;
    int before=hover_count;
    update_hover(controller,input_state);
    memcpy(last_buttons,sample,sizeof sample);
    if (hover_count==before) assert(owners[slot]==2);
    else assert(owners[slot]==starting_owner);
    assert(owners[1-slot]==starting_owner);
}
static void press(int code) { sample[0x20+code]=1; tick(); sample[0x20+code]=0; tick(); }
static void open_ring(int time, bool pad)
{
    memset(sample,0,sizeof sample); sample[0x1b8]=!pad;
    mouse=(Point){960,540}; /* Stock open transition centres the pointer. */
    *(uint64_t *)(controller+0x98)=(uint64_t)time;
    tick();
    assert(session.open && !session.focus && session.sector==-1);
}
static void open_wheel(int time, bool pad)
{
    open_ring(time,pad);
    assert(!session.valor && outfits.count==8 && outfits.equipped==1);
}
static void close_wheel(int action, bool permitted)
{
    _Alignas(16) BYTE stack[0x320]={0};
    BYTE *caller_sp = stack+8;
    put(stack,0,game+0x1226d6b);
    caller_sp[0x30]=1;
    caller_sp[0x300]=(BYTE)permitted;
    *(uint64_t *)(controller+0x98)=CLOSED_TIME;
    dispatch_from_game(controller,action,caller_sp);
    assert(!session.open);
}
static void point_at(int n)
{
    Projection view;
    assert(projection(&view) && screen_point(&view,hud.icon[n],&mouse));
    tick();
}

static void check_localized_rows(void)
{
    char weave[] = "Повреждение брони при скрытной атаке + +1";
    char skill[] = "Увеличение урона при скрытной атаке дальнего боя +";
    char short_name[] = "Концентрация +";
    OutfitDetails saved = hud.details[1];
    OutfitDetails *d = &hud.details[1];
    d->weaves = d->skills = 2;
    d->weave[0].name = weave;
    d->weave[1].name = short_name;
    d->skill[0].name = skill;
    d->skill[1].name = short_name;
    hud.detail_slot = -2;
    paint_detail_icons(1);
    assert(*(int *)(ref_at(hud.weave_name[0],0x28)+0xc8)==HUD_TEXT_WRAP_AUTO_SIZE);
    assert(*(float *)(hud.weave_name[0]+0x24)>hud.category_font);
    assert(!strcmp(label_text[75],weave) && !strcmp(label_text[87],"+2   Увеличение урона при скрытной атаке дальнего боя +"));
    for (int i=0; i<2; ++i) {
        assert(*(int *)(hud.weave_name[i]+0x248)==hud.category_font);
        assert(*(int *)(hud.skill_name[i]+0x248)==hud.category_font);
        assert(*(float *)(hud.skill_name[i]+0xe4)>237.5f*wheel_size);
    }
    assert(*(float *)(hud.skill_name[0]+0x240)>300*wheel_size);
    float y = *(float *)(hud.weave_name[0]+0xe4)/wheel_size;
    float h = *(float *)(hud.weave_name[0]+0x24)/wheel_size;
    assert(y-h/2 >= 24.99f && y+h/2 <= 80.01f);

    /* Only the second weave overflows. Its name and socket icon move together
       and the first skill starts below it, even when both names are identical. */
    d->weave[1].name = weave;
    hud.detail_slot = -2;
    paint_detail_icons(1);
    Object second = hud.weave_name[1];
    assert(hud.weave_divider[0x78] && hud.skill_divider[0x78] && !strcmp(label_text[76],weave));
    assert(*(float *)(second+0xe4)==*(float *)(hud.weaves[1]+0xe4));
    float second_bottom = *(float *)(second+0xe4)+*(float *)(second+0x24)/2;
    assert(second_bottom>241*wheel_size);
    assert(*(float *)(hud.skill_name[0]+0xe4)-*(float *)(hud.skill_name[0]+0x24)/2>second_bottom);

    /* Stress a full page of long localized names, including a name longer
       than both old byte buffers. Keep the last skill and its rank visible. */
    char long_name[] = "Увеличение урона при скрытной атаке дальнего боя "
                       "Увеличение урона при скрытной атаке дальнего боя "
                       "Увеличение урона при скрытной атаке дальнего боя +";
    assert(strlen(long_name)>256);
    d->weaves = MAX_WEAVES;
    d->skills = MAX_SKILLS;
    for (int i=0; i<MAX_WEAVES; ++i) d->weave[i].name = long_name;
    for (int i=0; i<MAX_SKILLS; ++i) { d->skill[i].name = long_name; d->skill[i].rank = i+1; }
    d->skill[2].icon = NULL;
    int normal = hud.category_font;
    hud.category_font = scaled_pixels(18);
    hud.detail_slot = -2;
    paint_detail_icons(1);
    assert(!hud.weave_divider[0x78] && hud.skill_divider[0x78] && !hud.skill_icon[2][0x78]);
    assert(!strcmp(label_text[80],long_name) && !strncmp(label_text[92],"+6   ",5) && !strcmp(label_text[92]+5,long_name));
    FooterBounds bounds = footer_bounds();
    float last_weave = 0;
    for (int i=0; i<MAX_WEAVES+MAX_SKILLS; ++i) {
        bool is_weave = i<MAX_WEAVES;
        Object name = is_weave ? hud.weave_name[i] : hud.skill_name[i-MAX_WEAVES];
        float x = *(float *)(name+0xe0)/wheel_size, top = *(float *)(name+0xe4)/wheel_size;
        float half_w = *(float *)(name+0x20)/(2*wheel_size), half_h = *(float *)(name+0x24)/(2*wheel_size);
        assert(name[0x78] && x-half_w >= bounds.left-0.01f && x+half_w <= bounds.right+0.01f);
        assert(top-half_h >= 240.99f && top+half_h <= bounds.bottom+0.01f);
        if (is_weave) last_weave = fmaxf(last_weave,top+half_h);
        else assert(top-half_h > last_weave);
    }
    /* Long weaves still need the footer when skill labels are hidden. */
    skill_display = DETAILS_ICONS;
    hud.detail_slot = -2;
    paint_detail_icons(1);
    assert(hud.skill_divider[0x78] && hud.weave_name[5][0x78]);
    assert(!hud.skill_name[0][0x78] && !hud.skill_icon[2][0x78] && hud.skill_icon[5][0x78]);
    float icon_y = *(float *)(hud.skill_icon[0]+0xe4);
    assert(icon_y == *(float *)(hud.skill_icon[5]+0xe4));
    assert(icon_y > *(float *)(hud.weave_name[5]+0xe4));
    assert(icon_y + *(float *)(hud.skill_icon[0]+0x24)/2 <= bounds.bottom*wheel_size+0.01f);
    skill_display = DETAILS_FULL;
    hud.category_font = normal;
    hud.details[1] = saved;
    hud.detail_slot = -2;
    paint_detail_icons(1);
    assert(*(int *)(hud.skill_name[0]+0x248)==normal && hud.weave_divider[0x78]);
    assert(*(float *)(hud.weaves[0]+0xe4)<80*wheel_size && !hud.weave_name[1][0x78]);
}

static void check_icon_centre(Object icon, Object brush, int position)
{
    Object cfg=ref_at(icon,0x28);
    float x=*(float *)(cfg+0x40), y=*(float *)(cfg+0x44);
    assert(fabsf(hypotf(x,y)-193.75f*wheel_size)<0.001f);
    assert(side_sector(x,y,1,true)==position);
    float angle=(position-1)*(3.14159265f/9);
    assert(fabsf(x*cosf(angle)+y*sinf(angle))<0.001f);
    assert(!memcmp(cfg+0x40,ref_at(brush,0x28)+0x40,2*sizeof(float)));
}

static void check_arrow(int expected)
{
    for (int i=0;i<SECTORS;++i) {
        Object arc=hud.outfit_arc[i];
        if (!outfits_enabled) { assert(!arc); continue; }
        assert(arc && !!arc[0x78]==(!session.valor && expected==3*i+1));
    }
    for (int i=0;i<SURGE_SLOTS;++i) {
        Object arrow=hud.arrow[i];
        if (!hud.has_valor && i%3!=1) {
            assert(!arrow);
            continue;
        }
        assert(arrow && !!arrow[0x78]==(i==expected));
        if (i!=expected) continue;
        Object cfg=ref_at(arrow,0x28);
        assert(cfg[23]==ARROW_ID+i && ref_at(cfg,0xb8)==arrow_art);
        assert(!memcmp(cfg+0x80,arrow_template+0x80,16));
        assert(!memcmp(cfg+0xc8,arrow_template+0xc8,2));
        float x=*(float *)(cfg+0x40), y=*(float *)(cfg+0x44);
        assert(fabsf(hypotf(x,y)-182.5f*outfit_scale*wheel_size)<0.001f);
        assert(side_sector(x,y,1,true)==i);
        assert(*(float *)(cfg+0x98)==20*(1-i) && *(float *)(cfg+0x9c)==20*(1-i));
        assert(*(int *)(cfg+0x50)==lroundf(80*outfit_scale*wheel_size));
        assert(*(int *)(cfg+0x54)==lroundf(17*outfit_scale*wheel_size));
    }
}

static void check_outfit_arrow(int sector)
{
    assert(!session.valor);
    check_arrow(sector<0 ? -1 : 3*sector+1);
    if (sector<0) return;
    assert(hud.highlight[sector][0x78]);
    const int stock_order[]={0,5,4,3,2,1};
    int index=stock_order[sector];
    Object cfg=ref_at(hud.outfit_arc[sector],0x28), src=arc_templates[index];
    assert(cfg[23]==29+sector && ref_at(cfg,0xb8)==arc_art[index]);
    assert(!memcmp(cfg+0xc8,src+0xc8,2));
    assert(*(float *)(cfg+0x98)==index*60 && *(float *)(cfg+0x9c)==index*60);
    assert(*(float *)(cfg+0x40)==*(float *)(src+0x40)*outfit_scale*wheel_size);
    assert(*(float *)(cfg+0x44)==*(float *)(src+0x44)*outfit_scale*wheel_size);
    assert(*(int *)(cfg+0x50)==scaled_pixels(170) && *(int *)(cfg+0x54)==scaled_pixels(33));
}

#include "outfit_surges.h"

/* Inventory changes only the worn item while Apply Look is active. */
static void check_applied_look(void)
{
    int equips=equip_count;
    assert(!plain_count && !outfit[0x180]);
    outfit[0x180]=1;
    open_wheel(40,false); point_at(4); close_wheel(6,true);
    assert(plain_count==1 && equip_count==equips && last_equipped==items[4] && outfit[0x180]==1);
    open_wheel(41,false); point_at(active_index); close_wheel(6,true); /* Already worn. */
    assert(plain_count==1 && equip_count==equips && outfit[0x180]==1);
    open_wheel(42,false); point_at(2); locked=true; close_wheel(6,true); locked=false;
    assert(plain_count==1 && equip_count==equips && outfit[0x180]==1);
    outfit[0x180]=0;
    open_wheel(43,false); point_at(2); close_wheel(6,true);
    assert(plain_count==1 && equip_count==equips+1 && last_equipped==items[2]);
}

int main(int argc, char **argv)
{
    if (argc==5 && !strcmp(argv[1],"--display")) {
        load_wheel_display();
        assert((int)weave_display==atoi(argv[2]) && (int)skill_display==atoi(argv[3]));
        assert(show_valor_effects==atoi(argv[4]));
        return 0;
    }
    if ((argc==6 || argc==7) && !strcmp(argv[1],"--categories")) {
        load_controls();
        assert(controls[0].category.code[0]==atoi(argv[2]) && controls[1].category.code[0]==atoi(argv[3]));
        assert(outfits_enabled==atoi(argv[4]) && valor_enabled==atoi(argv[5]));
        assert(remember_category==(argc==6 || atoi(argv[6])));
        puts("Loaded expected wheel categories and switch bindings.");
        return 0;
    }
    if (argc==6 && !strcmp(argv[1],"--bindings")) {
        load_controls();
        assert(controls[0].focus.code[0]==atoi(argv[2]) && controls[0].page.code[0]==atoi(argv[3]));
        assert(controls[1].focus.code[0]==atoi(argv[4]) && controls[1].page.code[0]==atoi(argv[5]));
        puts("Loaded expected bindings from the INI beside the module.");
        return 0;
    }
    bool outfits_only = argc==4 && !strcmp(argv[3],"--outfits-only");
    assert(argc==2 || argc==3 || outfits_only);
    float percent = argc>=3 ? strtof(argv[2],NULL) : 100.0f;
    float scale = percent/100.0f;
    load_wheel_display();
    assert(wheel_size==scale);
    sites(argv[1]); setup();
    if (outfits_only) {
        load_controls();
        assert(outfits_enabled && !valor_enabled);
        last_valor=true; /* Even a previous Valor choice cannot override a disabled category. */
    }
    assert(binding("F12",false).code[0]==155 && binding("Mouse4",false).code[0]==204);
    assert(!strcmp(binding("Equals",false).label,"<icon name=Key_Local_Sym_Equals>"));
    assert(!strcmp(binding("LCtrl",false).label,"<icon name=Key_Lctrl>"));
    assert(!strcmp(binding("Grave",false).label,"<icon name=Key_Oquote>"));
    assert(binding("CapsLock",false).code[0]==130 && !strcmp(binding("CapsLock",false).label,"<icon name=Key_Capslock>"));
    assert(binding("BadKey",false).code[0]<0 && binding("None",true).code[0]<0);
    for (int i=0; i<6; ++i) assert(sector_for(sector_x[i],sector_y[i],1)==i);
    assert(sector_for(0,0,1)==-1);

    bool rebuilt = false;
    assert(attach_hud(controller,&rebuilt) && rebuilt && !hud.weave_divider && !hud.skill_divider);
    stock[8]++;
    put(logic,0x188,slot); /* Wrong resource type must not be read as an image. */
    assert(attach_hud(controller,&rebuilt) && !hud.weave_divider && !hud.skill_divider);
    stock[8]++;
    put(logic,0x188,divider_template);
    controller[0xa0]=1; *(uint64_t *)(controller+0x98)=1;
    sample[0x1b8]=1; sample[0x20+139]=1; tick();
    assert(!session.open && hover_count==1);
    controller[0xa0]=0; tick(); tick();
    assert(session.open && !session.focus && hud.root[0x78]);
    int attached_nodes=node_count;
    if (outfits_only) {
        assert(!session.valor && !hud.has_valor && !hud.triple && !hud.switch_hint);
        for (int i=0;i<node_count;++i) {
            int id=configs[i][23];
            assert(id<SURGE_ICON_ID || (id>=ARROW_ID && id<ARROW_ID+18 && (id-ARROW_ID)%3==1));
        }
        int before=hover_count;
        press(185); /* T */
        assert(!session.valor && !session.focus && hover_count==before+2);
    }
    Object upper=ref_at(hud.weave_divider,0x28), lower=ref_at(hud.skill_divider,0x28);
    assert(ref_at(upper,0xb8)==divider_art && ref_at(lower,0xb8)==divider_art);
    assert(*(float *)(upper+0x98)==0 && *(float *)(lower+0x98)==0);
    assert(*(float *)(upper+0x8c)==0.53333336f && *(float *)(lower+0x8c)==0.53333336f);
    assert(*(int *)(upper+0x50)==lroundf(164*scale) && *(float *)(upper+0x44)==21.5f*scale && *(int *)(upper+0x54)==lroundf(2*scale));
    assert(*(int *)(lower+0x50)==lroundf(220*scale) && *(float *)(lower+0x44)==237.5f*scale && *(int *)(lower+0x54)==lroundf(2*scale));
    Object wedge=ref_at(hud.base[0],0x28), icon=ref_at(hud.icon[0],0x28);
    assert(*(float *)(wedge+0x44)==-184.375f*scale && *(int *)(wedge+0x50)==lroundf(232*scale) && *(int *)(wedge+0x54)==lroundf(102*scale));
    Projection view;
    Point centre, top;
    assert(projection(&view) && screen_point(&view,hud.root,&centre) && screen_point(&view,hud.base[0],&top));
    /* Fixture projection is half a screen pixel per HUD unit. The right
       edge stays at its original screen X as the radius changes. */
    float radius = centre.y-top.y;
    assert(fabsf(radius-92.1875f*scale)<0.001f);
    float visible_radius = radius + *(int *)(wedge+0x54)*0.25f;
    assert(fabsf(centre.x+visible_radius-761.6875f)<=0.126f); /* Rounded widget height. */
    assert(mouse_target(centre,false)==NO_SECTOR);
    assert(mouse_target((Point){centre.x,centre.y-radius*0.68f},false)==NO_SECTOR);
    assert(mouse_target((Point){centre.x,centre.y-radius*0.70f},false)==0);
    for (int i=0; i<SECTORS; ++i) {
        Point sector;
        check_icon_centre(hud.icon[i],hud.rarity[i],3*i+1);
        assert(!memcmp(ref_at(hud.icon[i],0x28)+0x40,ref_at(hud.fallback[i],0x28)+0x40,2*sizeof(float)));
        assert(screen_point(&view,hud.icon[i],&sector) && mouse_target(sector,false)==i);
    }
    assert(mouse_target((Point){800,540},false)==POINTER_GAP && mouse_target((Point){810,540},false)==POINTER_WEAPON);
    assert(wedge[0xc8] && wedge[0xc9] && !icon[0xc8] && !icon[0xc9]);
    check_outfit_arrow(1);
    for (int i=0;i<node_count;++i) {
        BYTE id=configs[i][23];
        assert((id<41 || id>52) && (id<69 || id>74));
    }
    assert(hud.rarity[1][0x78] && *(float *)(hud.rarity[1]+0x80)==0.56f);
    assert(ref_at(hud.portrait,0x148)==items[1] && hud.backdrop[0x78] && *(float *)(hud.backdrop+0x80)==0.56f);
    assert(ref_at(hud.diamonds[1],0x148)==diamond_full && ref_at(hud.diamonds[2],0x148)==diamond_empty);
    assert(hud.diamonds[4][0x78] && !hud.diamonds[5][0x78]);
    assert(ref_at(hud.weaves[0],0x148)==weave_full && *(float *)(hud.weaves[0]+0x80)==0.4f);
    assert(hud.details[1].weaves==1 && hud.details[3].weaves==0 && hud.details[5].weaves==0);
    assert(hud.weaves[0][0x78] && !hud.weaves[1][0x78] && !hud.weaves[2][0x78]);
    assert(*(float *)(hud.diamonds[0]+0xe0)<0 && *(float *)(hud.diamonds[4]+0xe0)>0);
    assert(!strcmp(hud.details[1].weave[0].name,"Melee Damage +2"));
    assert(hud.weave_name[0][0x78] && !hud.weave_name[1][0x78] && !hud.weave_name[2][0x78]);
    float weave_width=*(float *)(hud.weave_name[0]+0x20);
    assert(fabsf(*(float *)(hud.weaves[0]+0xe0)+(weave_width+6*scale)/2)<0.001f);
    assert(hud.weave_divider[0x78] && hud.skill_divider[0x78]);
    assert(hud.details[1].skills==6 && hud.details[2].skills==4 && hud.details[3].skills==4);
    for (int i=0; i<6; ++i) {
        assert(hud.details[1].skill[i].rank==2 && hud.skill_name[i][0x78] && ref_at(hud.skill_icon[i],0x148)==skill_art[i]);
        float icon_height = (float)lroundf(26*scale);
        float y = *(float *)(hud.skill_name[i]+0xe4);
        if (!i) assert(fabsf(y-(241*scale+icon_height/2))<0.001f);
        if (i && y==*(float *)(hud.skill_name[i-1]+0xe4))
            assert(*(float *)(hud.skill_name[i]+0xe0)>*(float *)(hud.skill_name[i-1]+0xe0));
        else if (i) assert(y >= *(float *)(hud.skill_name[i-1]+0xe4)+icon_height-0.01f);
    }
    assert(!strcmp(label_text[ref_at(hud.skill_name[0],0x28)[23]],"+2   Power Attack+"));
    check_localized_rows();
    int reads=skill_lookups;
    tick(); tick(); assert(skill_lookups==reads);
    assert(!strcmp(last_category,"Warrior") && !hud.prompt[0x78]);
    char keyboard_page[64];
    if (percent==100) strcpy(keyboard_page,"1 / 2   <icon name=Key_B>");
    else snprintf(keyboard_page,sizeof keyboard_page,"1 / 2   <icon name=Key_B scale=%ld>",lroundf(percent));
    assert(!strcmp(label_text[27],keyboard_page));
    detail_label(hud.title,"Tenakth High Marshal With A Long Localized Name",hud.title_font);
    assert(hud.title_font==lroundf(15*scale) && hud.category_font==hud.title_font);
    assert(*(int *)(hud.title+0x248) < hud.title_font && *(float *)(hud.title+0x20)<=lroundf(222*scale));
    detail_label(hud.title,"Outfit 1",hud.title_font); assert(*(int *)(hud.title+0x248)==hud.title_font);
    int before_shift=visibility_calls;
    sample[0x20+139]=0; tick(); press(139);
    assert(!session.focus && session.sector==-1 && visibility_calls==before_shift);
    int before=hover_count;
    point_at(3); assert(session.sector==3 && !strcmp(last_title,"Outfit 3") && hover_count==before);
    check_outfit_arrow(3);
    assert(skill_lookups==reads && !hud.skill_name[4][0x78] && !hud.skill_icon[5][0x78]);
    assert(ref_at(hud.diamonds[0],0x148)==diamond_empty && !hud.weaves[1][0x78]);
    assert(!hud.weaves[0][0x78] && !hud.weave_name[0][0x78]);
    assert(!hud.weave_divider[0x78] && hud.skill_divider[0x78]);
    point_at(1);
    assert(hud.weave_name[0][0x78] && !strcmp(label_text[75],"Melee Damage +2"));
    assert(!hud.weave_name[1][0x78] && !hud.weaves[1][0x78] && hud.weave_divider[0x78]);
    point_at(3);
    finish_action(controller,7,false); assert(last_action==0 && session.open && !equip_count);
    close_wheel(6,true);
    for (int i=0; i<6; ++i) assert(!*(LONG *)(skill_art[i]+0x18));
    assert(last_action==0 && equip_count==1 && last_equipped==items[3]);

    axis_config[0xc0]=1;
    open_wheel(2,true);
    if (outfits_only) {
        int before=hover_count;
        press(27); /* Xbox D-pad Up */
        assert(!session.valor && !session.focus && hover_count==before+2);
    }
    stick[0]=1; press(37); tick();
    assert(session.focus && session.sector==-1);
    check_outfit_arrow(1);
    stick[0]=0; tick(); stick[1]=1; tick(); assert(session.sector==0);
    check_outfit_arrow(0);
    starting_owner=1; stick[1]=-1; tick(); assert(session.sector==0);
    starting_owner=-1; stick[1]=1;
    char expected_glyph[64];
    if (percent==100) strcpy(expected_glyph,"<icon name=Xbox_Left_Thumbstick_Button>");
    else snprintf(expected_glyph,sizeof expected_glyph,"<icon name=Xbox_Left_Thumbstick_Button scale=%ld>",lroundf(percent));
    assert(!strcmp(last_prompt,expected_glyph) && *(int *)(hud.prompt+0x248)==lroundf(15*scale));
    press(38); assert(session.page==1 && session.sector==-1);
    check_outfit_arrow(-1);
    stick[1]=0; tick(); stick[1]=1; tick();
    check_outfit_arrow(0);
    /* Rehash two equal resource keys. Only the chosen instance can equip. */
    InventorySlot tmp=stacks[6]; stacks[6]=stacks[7]; stacks[7]=tmp;
    close_wheel(7,true); assert(equip_count==2 && last_equipped==items[6]);
    axis_config[0xc0]=2; input_state[0x4878]=1;
    sockets[0][8]=1; /* The preinstalled weave now grants its bonus. */
    open_wheel(3,false); point_at(5);
    assert(hud.weave_divider[0x78] && !hud.skill_divider[0x78]);
    assert(hud.weaves[0][0x78] && hud.weave_name[0][0x78] && !strcmp(label_text[75],"Elite Valor"));
    press(139); point_at(1); assert(session.sector==1);
    assert(hud.details[1].weaves==2 && !strcmp(label_text[76],"Melee Damage +2"));
    close_wheel(7,false); assert(equip_count==2);
    sockets[0][8]=0;
    input_state[0x4878]=0;
    open_wheel(4,false); press(139); point_at(2); assert(!hud.category[0x78]); locked=true;
    close_wheel(6,true); assert(equip_count==2); locked=false;
    open_wheel(5,false); press(139); point_at(4); stacks[4].hash=0;
    close_wheel(6,true); assert(equip_count==2); stacks[4].hash=1;
    open_wheel(6,false); point_at(2); mouse=(Point){960,540}; tick();
    check_outfit_arrow(1);
    assert(!session.focus); close_wheel(6,true); assert(last_action==6 && equip_count==2);
    open_wheel(7,false); press(139); point_at(2); in_game=false; tick(); in_game=true; tick();
    close_wheel(6,true); assert(equip_count==2 && last_action==0);
    open_wheel(8,false); mouse=(Point){1800,900}; tick(); assert(session.sector==-1);
    point_at(5); assert(session.sector==5);
    actor[8]++; close_wheel(6,true); assert(equip_count==2);
    controls[0].focus=binding("H",false); controls[0].page=binding("Mouse4",false);
    open_wheel(9,false); press(139); assert(!session.focus);
    press(173); press(204); assert(session.focus && session.page==1);
    assert(!hud.prompt[0x78] && !hud.rarity[5][0x78]);
    assert(hud.base[5][0x78] && !hud.highlight[5][0x78] && !hud.icon[5][0x78]);
    point_at(0); check_outfit_arrow(0);
    point_at(5); assert(hud.highlight[5][0x78] && !hud.base[5][0x78]);
    check_outfit_arrow(-1);
    assert(!strcmp(last_title,"No Outfit Selected") && !hud.category[0x78]);
    assert(!hud.portrait[0x78] && !hud.diamonds[0][0x78] && !hud.weaves[0][0x78]);
    assert(!hud.weave_name[0][0x78] && !hud.skill_name[0][0x78] && !hud.skill_icon[0][0x78]);
    assert(!hud.weave_divider[0x78] && !hud.skill_divider[0x78]);
    close_wheel(6,true); assert(equip_count==2 && node_count==attached_nodes);
    open_wheel(10,false); press(204); assert(session.focus && session.page==1);
    action_keys[1]=155; /* Stock slot 2 has been rebound to F12. */
    sample[0x20+173]=1; sample[0x20+155]=1; tick();
    assert(session.focus && session.sector==1 && !strcmp(last_title,"Outfit 7") && !weapon_selections);
    check_outfit_arrow(1);
    sample[0x20+173]=0; tick();
    mouse=(Point){950,540}; tick();
    assert(!session.focus && session.page==1 && !weapon_selections);
    check_outfit_arrow(-1);
    sample[0x20+155]=0; tick();
    point_at(1); press(action_keys[2]);
    assert(!session.focus && last_weapon_slot==2 && weapon_selections==1);
    close_wheel(6,true); assert(last_action==6 && equip_count==2);
    controls[0].focus=binding("Shift",false);
    open_wheel(11,false); sample[0x20+140]=1; press(action_keys[4]); press(action_keys[3]);
    sample[0x20+140]=0; tick(); tick();
    assert(session.focus && session.sector==3 && weapon_selections==1);
    close_wheel(6,true); assert(equip_count==3 && last_equipped==items[3] && last_action==0);
    open_wheel(12,false); point_at(3); mouse=(Point){780,540}; tick();
    assert(session.focus && session.sector==-1);
    check_outfit_arrow(1);
    close_wheel(6,true); assert(equip_count==3 && last_action==0);
    check_applied_look();
    for (int i=0;i<6;++i) {
        open_wheel(13+i,false); sample[0x20+139]=1; press(action_keys[i]);
        assert(session.focus && session.sector==i);
        check_outfit_arrow(i);
        close_wheel(7,false);
    }
    if (outfits_only) {
        /* A rebuilt HUD may retain visible children after the donor is lost. */
        Object old_arrow=hud.arrow[16], old_arc=hud.outfit_arc[5];
        assert(old_arrow[0x78] && old_arc[0x78]);
        put(logic,0x298,NULL); stock[8]++;
        open_wheel(19,false);
        assert(!old_arrow[0x78] && !old_arc[0x78] && !hud.arrow[16] && hud.highlight[1][0x78]);
        close_wheel(6,true);
        put(logic,0x298,arrow_template); stock[8]++;
        open_wheel(20,false);
        assert(old_arrow==hud.arrow[16] && node_count==attached_nodes);
        check_outfit_arrow(1);
        close_wheel(6,true);
        /* The short pointer still works if just its curved base is missing. */
        old_arc=hud.outfit_arc[1];
        put(templates+5*0xa8,0x40,NULL); stock[8]++;
        open_wheel(21,false);
        assert(!old_arc[0x78] && !hud.outfit_arc[1] && hud.arrow[4][0x78]);
        close_wheel(6,true);
        put(templates+5*0xa8,0x40,arc_templates[5]); stock[8]++;
        assert(!requests && !combat_lookups && !hud.switch_hint && !hud.has_valor);
        puts("Passed six outfit pointers, HUD rebuild, original controls and no Valor widgets.");
    } else check_surge_wheel();
    stacks[6].hash=stacks[7].hash=0;
    memset(sample,0,sizeof sample); sample[0x1b8]=1;
    *(uint64_t *)(controller+0x98)=22; tick();
    assert(outfits.count==6 && !hud.pages[0x78]);
    press(204); assert(session.page==0 && !session.focus);
    close_wheel(6,true);
    tick(); /* Closed-wheel input goes straight back to the game. */
    assert(!session.open && !live_strings);
    if (!outfits_only) check_surge_rebuild();
    *(int *)(axis_binding+0x28)=-1;
    assert(!wheel_axis_owner(input_state));
    *(int *)(axis_binding+0x28)=2;
    assert(!wheel_axis_owner(input_state));
    put(axis_config,0x88,NULL);
    assert(!wheel_axis_owner(input_state));
    free(outfits.items);
    for (int i=0;i<node_count;++i) { free(widgets[i]); free(configs[i]); }
    VirtualFree(game,0,MEM_RELEASE);
    puts("Passed Apply Look on wheel outfit changes, installed Steam image, Cyrillic wrapping and overflow, six skill ranks, ring geometry, string and texture ownership, paging and release isolation.");
    return 0;
}
