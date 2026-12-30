#define MOD_LOG_NAME L"HFW-OutfitWheel.log"
#include "../GameBuild.h"
#include "../Inventory.h"
#include <MinHook.h>
#include <stdbool.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>

static Object game;
#include "Bindings.h"
#include "Outfits.h"
#include "WheelHud.h"
#include "SurgeHud.h"

#define CLOSED_TIME UINT64_C(0xffefffffffffffff)
static int (*input_slot)(void *, int);
static bool (*read_buttons)(void *, int, BYTE *);
static float *(*read_axis)(Object, float *, int);
static bool (*action_pressed)(Object, Object);
static void (*consume_action)(Object, Object, BYTE, BYTE *);
static void (*stock_hover)(Object, Object);
static void (*stock_action)(Object, int);
static OutfitList outfits;
static bool last_valor; /* Only the category survives a close, never focus or a selection. */
static struct Session {
    bool open, focus, pad, allowed, wait_stick, suppressed, suppression_shown, valor, outfits_loaded;
    Object controller;
    ItemId actor;
    uint64_t opened;
    unsigned held;
    int page, sector, family;
    bool have_pointer;
    Point last_pointer;
} session;

static bool foreground(void)
{
    DWORD pid = 0;
    HWND win = GetForegroundWindow();
    return win && GetWindowThreadProcessId(win, &pid) && pid == GetCurrentProcessId();
}

static Object current_actor(Object controller, Object *player)
{
    *player = local_player(0);
    Object actor = ref_at(controller,0x48);
    return actor && *player && actor == ref_at(*player,0x48) ? actor : NULL;
}

static bool belongs(Object controller, Object actor)
{
    return session.open && controller == session.controller && actor && same_id(&session.actor, actor+8);
}

/* The base controller glyph follows the active device until a button sample
   identifies its family. Keyboard bindings already carry their own glyph. */
static const char *prompt_for(const Binding *b, int family, char out[64])
{
    static const char *const glyphs[][3] = {
        {"Right","Xbox_Dpad_Right","Steam_Lpad_Right"},{"Left","Xbox_Dpad_Left","Steam_Lpad_Left"},
        {"Up","Xbox_Dpad_Up","Steam_Lpad_Up"},{"Down","Xbox_Dpad_Down","Steam_Lpad_Down"},
        {"Triangle","Xbox_Y","Steam_Y"},{"Circle","Xbox_B","Steam_B"},
        {"Cross","Xbox_A","Steam_A"},{"Square","Xbox_X","Steam_X"},
        {"Shoulder_Left_1","Xbox_Left_Shoulder","Steam_Left_Bumper"},{"Shoulder_Left_2","Xbox_Left_Trigger","Steam_Left_Trigger"},
        {"Shoulder_Right_1","Xbox_Right_Shoulder","Steam_Right_Bumper"},{"Shoulder_Right_2","Xbox_Right_Trigger","Steam_Right_Trigger"},
        {"Left_Analog_Button","Xbox_Left_Thumbstick_Button","Steam_Left_Thumbstick_button"},
        {"Right_Analog_Button","Xbox_Right_Thumbstick_Button","Steam_Right_Pad_button"}
    };
    if (b->code[0] >= 0 && b->code[0] < (int)ARRAYSIZE(glyphs)) {
        snprintf(out,64,"<icon name=%s>",glyphs[b->code[0]][family >= 0 && family <= 2 ? family : 0]);
    } else {
        if (wheel_size == 1.0f || b->code[0] < 0) return b->label;
        snprintf(out,64,"%s",b->label);
    }
    if (wheel_size != 1.0f) {
        /* Native inline icons have their own integer percentage, independent of the font. */
        size_t end = strlen(out) - 1;
        snprintf(out+end,64-end," scale=%d>",scaled_pixels(100));
    }
    return out;
}

static int pad_family(const BYTE *sample, int previous)
{
    const BYTE *down = sample + 0x20;
    for (int i = 0; i <= 15; ++i) if (down[i]) return 0;
    for (int i = 25; i <= 40; ++i) if (down[i]) return 1;
    for (int i = 42; i <= 59; ++i) if (down[i]) return 2;
    return previous;
}

static void paint(Object actor)
{
    char focus[64], next[64], change[64], hint[112];
    const Controls *c = &controls[session.pad];
    int hint_key = 1 + session.valor*8 + session.pad*4 + (session.pad ? session.family+1 : 0);
    if (hud.has_valor && hud.hint_key != hint_key) {
        bool show = outfits_enabled && c->category.code[0] >= 0;
        if (show) {
            snprintf(hint,sizeof hint,"%s  %s",prompt_for(&c->category,session.family,change),
                     session.valor ? "Outfits" : "Valor Surges");
            label(hud.switch_hint,hint);
        }
        visible(hud.switch_hint,show,0);
        hud.hint_key = hint_key;
    }
    if (session.valor) {
        paint_surges(actor,session.focus ? session.sector : -1,session.pad,prompt_for(&c->focus,session.family,focus));
        return;
    }
    paint_selection(&outfits, session.page, session.sector, session.focus, session.pad, session.allowed,
                    prompt_for(&c->focus,session.family,focus), prompt_for(&c->page,session.family,next));
}

static void cancel_session(void)
{
    if (session.open) release_page_details();
    session.open = false;
    session.focus = false;
    outfits.count = 0;
    surges = (struct SurgeList){0};
}

static unsigned buttons_down(const BYTE *sample)
{
    bool focus = held(sample,&controls[1].focus);
    bool page = held(sample,&controls[0].page) || held(sample,&controls[1].page);
    bool category = outfits_enabled && hud.has_valor &&
                    (held(sample,&controls[0].category) || held(sample,&controls[1].category));
    return (unsigned)focus | ((unsigned)page << 1) | ((unsigned)held(sample,&controls[0].focus) << 2) |
           ((unsigned)category << 3);
}

static void show_surges(Object actor)
{
    collect_surges(actor);
    refresh_fonts();
    set_ring_art(true);
}

static void show_outfits(Object actor)
{
    Wardrobe w;
    bool have = wardrobe(actor,&w);
    /* A remembered Valor opening defers the inventory scan until this switch.
       Subsequent switches in the same hold keep the current outfit page. */
    if (have && !session.outfits_loaded) {
        have = collect_outfits(&w,&outfits);
        session.outfits_loaded = have;
        session.page = outfits.equipped < 0 ? 0 : outfits.equipped / SECTORS;
    }
    session.allowed = have && outfits.count && can_change_outfit();
    set_ring_art(false);
    paint_page(&outfits,have ? &w : NULL,session.page);
}

static void open_session(Object controller, Object actor, uint64_t time, const BYTE *sample, bool valor)
{
    if (session.open) cancel_session();
    session = (struct Session){.open=true, .controller=controller, .opened=time, .sector=-1,
                               .held=buttons_down(sample), .pad=!sample[0x1b8], .family=-1,
                               .valor=hud.has_valor && (!outfits_enabled || valor)};
    session.family = pad_family(sample, -1);
    hud.hint_key = 0;
    if (!session.pad) session.have_pointer = mouse_point(&session.last_pointer);
    memcpy(&session.actor, actor+8, sizeof session.actor);
    outfits.equipped = -1;
    if (session.valor) show_surges(actor);
    else show_outfits(actor);
    paint(actor);
}

enum { INVENTORY_SELECTION = 2 };

/* The stock wheel reserves the physical stick mapped to InventorySelection.
   The camera checks that owner before applying either stick or mouse look.
   The input manager resets both owner slots every frame. */
static int *wheel_axis_owner(Object input)
{
    Object settings = input ? ref_at(input,0x4870) : NULL;
    Object binding = settings ? ref_at(settings,0x88) : NULL;
    if (!binding) return NULL;
    int stick = *(int *)(binding+0x28);
    if (stick < 0 || stick > 1) return NULL;
    if (settings[0xc0] == 1 || (settings[0xc0] == 2 && input[0x4878]))
        stick = 1-stick;
    return (int *)(input+0x48b0) + stick;
}

static int stick_sector(Object input)
{
    _Alignas(16) float axis[4] = {0};
    int *owner = wheel_axis_owner(input);
    if (owner) {
        if (*owner == -1) *owner = INVENTORY_SELECTION;
        read_axis(input,axis,INVENTORY_SELECTION);
    }
    float strength = axis[0]*axis[0]+axis[1]*axis[1];
    if (strength < 0.25f) {
        session.wait_stick = false;
        return session.sector;
    }
    if (session.wait_stick || strength < 0.81f) return session.sector;
    return side_sector(axis[0],-axis[1],0.9f,session.valor);
}

static void set_page(Object actor, int page)
{
    session.page = page;
    Wardrobe w;
    bool have = wardrobe(actor,&w);
    paint_page(&outfits,have ? &w : NULL,page);
}

static void weapon_focus(void)
{
    session.focus = false;
    session.sector = -1;
}

/* Use fresh presses of the stock wheel's six remappable actions. Its mode-3
   consumption prevents a held shortcut replaying later as a weapon input. */
static int weapon_shortcut(Object controller, Object input, bool consume)
{
    Object config = ref_at(controller,0x30);
    if (!config) return -1;
    int first = -1;
    for (int i = 0; i < SECTORS; ++i) {
        Object action = ref_at(config,0xb8+i*sizeof(Object));
        if (!action || !action_pressed(input,action)) continue;
        if (!consume) return i;
        if (first < 0) first = i;
        BYTE flags = 0;
        consume_action(input,action,3,&flags);
    }
    return first;
}

static int moved_pointer_target(void)
{
    Point mouse;
    if (!mouse_point(&mouse) || (mouse.x == 0 && mouse.y == 0)) return POINTER_UNKNOWN;
    if (session.have_pointer && fabsf(mouse.x-session.last_pointer.x) <= 2 &&
        fabsf(mouse.y-session.last_pointer.y) <= 2) return POINTER_UNKNOWN;
    session.last_pointer = mouse;
    session.have_pointer = true;
    return mouse_target(mouse,session.valor);
}

static bool side_handles_hover(Object controller, Object input)
{
    uint64_t opened = *(uint64_t *)(controller+0x98);
    Object player = NULL, actor = current_actor(controller,&player);
    if (!actor || opened == CLOSED_TIME) {
        if (controller == session.controller) cancel_session();
        return false;
    }
    if (controller[0xa0]) {
        /* Pending quick tap. The stock handler turns this into a visible wheel
           when the player aims. Let it retain ownership during the transition. */
        if (belongs(controller,actor) && session.opened == opened && session.focus)
            session.suppressed = true;
        return false;
    }

    BYTE sample[0x1e0] = {0};
    bool rebuilt = false;
    int slot = input_slot(NULL, *(int *)(player+0x70));
    if (!foreground() || slot < 0 || !read_buttons(NULL,slot,sample) || !attach_hud(controller,&rebuilt)) {
        /* Preserve release isolation if focus or the HUD disappears. Old HUD
           elements can already be destroyed at this point. */
        if (belongs(controller,actor) && session.opened == opened) {
            if (session.focus) session.suppressed = true;
            session.sector = -1;
            if (session.suppressed) return true;
        }
        return false;
    }
    bool fresh = !belongs(controller,actor) || session.opened != opened;
    if (fresh || rebuilt) {
        bool interrupted = !fresh && (session.focus || session.suppressed);
        bool valor = fresh ? remember_category && last_valor : session.valor;
        open_session(controller,actor,opened,sample,valor);
        session.suppressed = interrupted;
        if (interrupted) return true;
        if (session.pad) return false;
    }
    if (session.suppressed) {
        if (!session.suppression_shown) {
            visible(hud.root,false,0);
            session.suppression_shown = true;
        }
        return true;
    }

    unsigned down = buttons_down(sample), pressed = down & ~session.held;
    session.held = down;
    bool pad = !sample[0x1b8];
    int family = pad_family(sample, session.family);
    bool changed_device = session.pad != pad;
    bool dirty = changed_device || (pad && family != session.family);
    session.family = family;
    session.pad = pad;
    if (changed_device) {
        weapon_focus();
        session.have_pointer = false;
        session.wait_stick = true;
    }
    if (pressed & 8) {
        session.valor = !session.valor;
        last_valor = session.valor;
        session.focus = true;
        session.sector = -1;
        session.wait_stick = true;
        if (!pad) session.have_pointer = mouse_point(&session.last_pointer);
        if (session.valor) show_surges(actor);
        else show_outfits(actor);
        paint(actor);
        return true;
    }
    if (session.valor) {
        Object combat = actor_combat(actor);
        int count = 0;
        Object *catalogue = combat ? reward_catalogue(combat,&count) : NULL;
        if (combat != surges.combat || catalogue != surges.catalogue || count != surges.count) {
            session.sector = -1;
            session.wait_stick = true;
            show_surges(actor);
            paint(actor);
            return session.focus;
        }
        if (update_surge_status()) dirty = true;
    }
    bool available = session.valor || (session.allowed && outfits.count);
    if (pad && (pressed & 1) && (session.focus || available)) {
        if (session.focus) weapon_focus();
        else { session.focus = true; session.sector = -1; session.wait_stick = true; }
        paint(actor);
        return true;
    }
    int target = pad ? POINTER_UNKNOWN : moved_pointer_target();
    bool modifier = !pad && (down & 4);
    bool inspect_slots = !pad && (modifier || session.focus || target >= NO_SECTOR ||
                                  target == POINTER_GAP || (pressed & 2));
    int number = inspect_slots ? weapon_shortcut(controller,input,modifier) : -1;
    if (number >= 0) {
        if (!modifier) {
            weapon_focus();
            paint(actor);
            return false;
        }
        session.focus = true;
        session.sector = session.valor ? next_in_tree(number,session.sector) : session.allowed ? number : -1;
        paint(actor);
        return true;
    }
    if (!session.valor && (pressed & 2) && session.allowed && outfits.count > SECTORS && (!pad || session.focus)) {
        set_page(actor,(session.page+1) % ((outfits.count+SECTORS-1)/SECTORS));
        session.focus = true;
        session.sector = -1;
        session.wait_stick = true;
        paint(actor);
        return true;
    }
    if (!pad && target == POINTER_WEAPON && session.focus) { weapon_focus(); dirty = true; }
    if (!pad && available && (target >= NO_SECTOR || target == POINTER_GAP)) {
        if (!session.focus) dirty = true;
        session.focus = true;
    }
    if (!session.focus) {
        if (dirty) paint(actor);
        return false;
    }
    int sector = session.sector;
    if (pad) sector = stick_sector(input);
    else if (target == POINTER_GAP || target == POINTER_OUTSIDE) sector = -1;
    else if (target >= NO_SECTOR && available) sector = target;
    if (sector != session.sector || dirty) {
        session.sector = sector;
        paint(actor);
    }
    return true;
}

static void update_hover(Object controller, Object input)
{
    if (!side_handles_hover(controller,input)) {
        stock_hover(controller,input);
        return;
    }
    /* Includes focus transitions, paging and interrupted holds. Stock hover's
       final claim is unconditional even when a competing owner blocked aim. */
    int *owner = wheel_axis_owner(input);
    if (owner) *owner = INVENTORY_SELECTION;
}

static void finish_action(Object controller, int action, bool normal_close)
{
    if (!session.open || session.controller != controller) { stock_action(controller,action); return; }
    bool closed = *(uint64_t *)(controller+0x98) == CLOSED_TIME;
    Object player = NULL, actor = current_actor(controller,&player);
    bool isolate = belongs(controller,actor) && (session.focus || session.suppressed);
    if (!closed) {
        stock_action(controller,isolate ? 0 : action);
        return;
    }
    Outfit selected;
    int index = session.page*SECTORS + session.sector;
    int sector = session.sector;
    bool confirm = isolate && session.focus && !session.suppressed && normal_close &&
                   (action == 6 || action == 7) && sector >= 0 && foreground();
    bool outfit = confirm && !session.valor && session.allowed && index < outfits.count;
    bool surge = confirm && session.valor && sector < SURGE_SLOTS && surges.items[sector].reward;
    Object combat = surges.combat;
    if (outfit) selected = outfits.items[index];
    /* Action 0 keeps the current weapon and runs normal closed-wheel cleanup.
       Action 7 can stow a weapon. Consume both while the side ring owns release. */
    if (isolate) action = 0;
    ItemId owner = session.actor;
    cancel_session();
    stock_action(controller,action);
    if (outfit || surge) {
        player = local_player(0);
        actor = player ? ref_at(player,0x48) : NULL;
        if (actor && same_id(&owner,actor+8) && foreground()) {
            if (surge) commit_surge(actor,sector,combat);
            else commit_outfit(actor,&selected);
        }
    }
}

static __attribute__((used,noinline)) void dispatch_from_game(Object controller, int action, const BYTE *caller_sp)
{
    if (!session.open || controller != session.controller) { stock_action(controller,action); return; }
    /* Only this stock call site dispatches wheel actions. The caller saves
       was-open at rsp+30 and allowed at rbp+200 (rbp == rsp+100). Action 7
       survives its permission gate even on a forced close. Use both flags
       before treating an empty weapon hover as a side-ring confirmation. */
    bool normal = false;
    if ((action == 6 || action == 7) && *(uint64_t *)(controller+0x98) == CLOSED_TIME &&
        *(Object const *)(caller_sp-sizeof(void *)) == game+0x1226d6b) {
        normal = caller_sp[0x30] == 1 && caller_sp[0x300] == 1;
    }
    finish_action(controller,action,normal);
}

/* Windows x64: RCX and EDX already hold the stock arguments. Capture the
   caller's stack pointer before a compiler prologue can move it. */
__attribute__((naked)) static void dispatch_action(Object controller __attribute__((unused)),
                                                   int action __attribute__((unused)))
{
    __asm__("lea 8(%rsp), %r8\n\tjmp dispatch_from_game");
}

static bool matching_sites(Object image)
{
    return !memcmp(image+0x1441100,"\xc5\xfa\x10\x0a\xc5\xf8\x2e\x89\x40\x02\x00\x00",12) &&
           !memcmp(image+0x143e8d0,"\xc5\xfa\x10\x0a\xc5\xf8\x2e\x89\x78\x01\x00\x00",12) &&
           !memcmp(image+0x143d280,"\x40\x53\x48\x83\xec\x20\x48\x8b\x05\x93\xe6\xba\x00",13) &&
           !memcmp(image+0x122bd30,"\x48\x8b\xc4\x55\x57\x41\x55\x41\x56",9) &&
           !memcmp(image+0x122be07,"\xe8\x74\x86\x13\x00",5) &&
           !memcmp(image+0x122c0c3,"\x48\x8b\x92\xb8\x00\x00\x00",7) &&
           !memcmp(image+0x1363c80,"\x40\x53\x48\x83\xec\x20\x4c\x8d\x44\x24\x40",11) &&
           !memcmp(image+0x1364200,"\x40\x56\x41\x54\x41\x56\x41\x57",8) &&
           !memcmp(image+0x122be53,"\xc7\x84\x86\xb0\x48\x00\x00\x02\x00\x00\x00",11) &&
           !memcmp(image+0x122b1f0,"\x48\x89\x5c\x24\x20\x55\x56\x57",8) &&
           !memcmp(image+0x1226bc8,"\xe8\x63\x51\x00\x00",5) &&
           !memcmp(image+0x1226369,"\x48\x8d\xac\x24\x30\xfe\xff\xff\x48\x81\xec\xd0\x02\x00\x00",15) &&
           !memcmp(image+0x12265fd,"\x88\x8d\x00\x02\x00\x00",6) &&
           !memcmp(image+0x122660c,"\xc6\x44\x24\x30\x01",5) &&
           !memcmp(image+0x1226d66,"\xe8\x85\x44\x00\x00",5) &&
           !memcmp(image+0x10f8220,"\x48\x89\x5c\x24\x08\x48\x89\x74\x24\x10",10) &&
           !memcmp(image+0x10f8405,"\x88\x98\x80\x01\x00\x00",6) &&
           !memcmp(image+0x12300a0,"\x40\x53\x55\x57\x41\x55\x41\x56\x48\x83\xec\x40",12) &&
           !memcmp(image+0x123d640,"\x48\x83\xec\x28\x48\x8b\x41\x48\x48\x85\xc0",11) &&
           !memcmp(image+0x153431c,"\xe8\xcf\x85\x06\x00",5) &&
           !memcmp(image+0xe8b0b4,"\x48\x8b\x59\x40\x48\x63\x41\x38",8);
}

static void start(void)
{
    if (game || !(game = supported_image())) return;
    if (!matching_sites(game)) { report("Outfit and Valor Surge Wheel: executable sites differ."); return; }
    load_controls();
    if (!outfits_enabled && !valor_enabled) { report("Both side wheels are disabled."); return; }
    load_wheel_display();
    learned_rank = (void *)(game+0xfff280);
    dynamic_text = (void *)(game+0x14fac30);
    local_player = (void *)(game+0x9164b0);
    component = (void *)(game+0x8fa230);
    outfit_settings = (void *)(game+0x10f6180);
    slot_index = (void *)(game+0x10ee210);
    item_index = (void *)(game+0x1230ab0);
    find_key = (void *)(game+0x348c40);
    read_bool = (void *)(game+0x34e130);
    equip_item = (void *)(game+0x10f8220);
    set_equipment = (void *)(game+0x12300a0);
    display_name = (void *)(game+0x1209b50);
    release_string = (void *)(game+0x107850);
    item_icon = (void *)(game+0x120a1a0);
    maximum_upgrade = (void *)(game+0x123d640);
    skill_settings = (void *)(game+0x159c8f0);
    upgrade_settings = (void *)(game+0xe8b0a0);
    hud_parts = (void *)(game+0x122df30);
    hud_find = (void *)(game+0x1438ff0);
    construct = (void *)(game+0x2034a0);
    release = (void *)(game+0x2084c0);
    add_child = (void *)(game+0x1447360);
    visible = (void *)(game+0x143ad30);
    set_text = (void *)(game+0x1441090);
    set_text_box = (void *)(game+0x1441100);
    set_image_box = (void *)(game+0x143e8d0);
    make_string = (void *)(game+0x107750);
    set_texture = (void *)(game+0x143e940);
    layout_text = (void *)(game+0x1441810);
    resize_text = (void *)(game+0x14416c0);
    style_font_size = (void *)(game+0x143d280);
    hud_position = (void *)(game+0x143b370);
    find_child = (void *)(game+0x143b2e0);
    input_slot = (void *)(game+0xd36450);
    read_buttons = (void *)(game+0xd36c50);
    read_axis = (void *)(game+0x1364480);
    action_pressed = (void *)(game+0x1363c80);
    consume_action = (void *)(game+0x1364200);
    MH_STATUS status = MH_Initialize();
    if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED) { report("Outfit and Valor Surge Wheel: hook initialization failed."); return; }
    bool audio_failed = valor_enabled && (!wheel_sound_prepare(game) || !wheel_sound_queue() || MH_ApplyQueued() != MH_OK);
    if (audio_failed) {
        wheel_sound_remove();
        valor_enabled = false;
        report("Valor Surge audio hooks unavailable. Valor wheel disabled.\r\n");
        if (!outfits_enabled) return;
    }
    Object hover = game+0x122bd30, action = game+0x122b1f0;
    if (MH_CreateHook(hover,(void *)update_hover,(void **)&stock_hover) == MH_OK) {
        if (MH_CreateHook(action,(void *)dispatch_action,(void **)&stock_action) == MH_OK) {
            if (MH_QueueEnableHook(hover) == MH_OK && MH_QueueEnableHook(action) == MH_OK && MH_ApplyQueued() == MH_OK) {
                write_mod_status(valor_enabled ? "Outfit and Valor Surge Wheel 1.2.7 playtest ready with Valor Surges." :
                                                 "Outfit and Valor Surge Wheel 1.2.7 playtest ready with outfits only.",audio_failed);
                return;
            }
            MH_RemoveHook(action);
        }
        MH_RemoveHook(hover);
    }
    if (valor_enabled) wheel_sound_remove();
    report("Outfit and Valor Surge Wheel: could not install both hooks.");
}

__declspec(dllexport) void plugin_initialize(struct LoaderCallbacks *callbacks)
{
    if (callbacks) callbacks->on_win_main = start;
}
