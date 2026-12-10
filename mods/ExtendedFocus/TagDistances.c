#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string.h>
#include <MinHook.h>

typedef struct {
    int count, capacity;
    BYTE **items;
} Refs;

/* Steam 1.5.80.0, HUD group 20156. The secondary AwarenessMarkerResource
   marker type (+0x40) is registered on a direct tag. The ordinary awareness
   marker uses +0x20 and a different representation (slot 11662). */
enum { hud_count = 16087, tag_rep = 10505, tag_icon = 30, icon_binding = 11245,
       scale_binding = 10578, donor_binding = 12874, donor_text = 54, donor_style = 439,
       donor_format = 2352 };
enum { rep_vt = 0x199d608, image_vt = 0x1995e18, text_vt = 0x19961c0,
       distance_vt = 0x199df38, style_vt = 0x1995ea0, format_vt = 0x188ae20,
       icon_binding_vt = 0x199e0d8, scalar_vt = 0x199d7f0,
       text_type = 0x22167d0, distance_type = 0x22232e0, format_type = 0x20d7d90 };
static const BYTE rep_id[16] = {0x77,0xbd,0xc7,0x36,0x83,0xf7,0x46,0xc4,0x8e,0xea,0xd3,0xc8,0x2f,0x0e,0x84,0xeb};
static const BYTE tag_type_id[16] = {0x95,0x77,0x7b,0x6d,0x9c,0xff,0x4c,0x4a,0x91,0xbe,0x03,0xeb,0xb2,0xdc,0x20,0x47};
static const BYTE donor_id[16] = {0xb1,0xea,0xa9,0x9a,0x84,0xf9,0x4b,0xa6,0x85,0x95,0xdb,0xc9,0x99,0xad,0xb9,0xb7};
static const BYTE label_id[16] = {0x73,0xd4,0xef,0xa5,0x1c,0x51,0x4b,0x93,0x80,0xcd,0xc5,0xb5,0xeb,0x72,0x47,0x1f};
static const BYTE binding_id[16] = {0x95,0xe0,0x75,0x58,0x59,0x2c,0x45,0xc1,0xa2,0x81,0xd9,0xf6,0x54,0x64,0x26,0x0f};
static const BYTE format_id[16] = {0x99,0x43,0x2e,0x2d,0x89,0xc3,0x42,0x59,0x91,0xd8,0x02,0x45,0x75,0x83,0x19,0x4c};

static BYTE *image;
static BYTE *(*construct)(void *);
static void *(*allocate)(size_t);
static void (*release)(BYTE *);
static void (*destroy_refs)(Refs *);
static void (*stock_init_group)(const Refs *, void *);

static BYTE *ref(BYTE *r, size_t offset) { return *(BYTE **)(r + offset); }
static BOOL type_is(BYTE *r, unsigned vt) { return r && ref(r, 0) == image + vt; }
static void retain(BYTE *r) { InterlockedIncrement((volatile LONG *)(r + 0x18)); }

static BYTE *create(unsigned descriptor, const BYTE id[16])
{
    BYTE *r = construct(image + descriptor);
    if (r) {
        retain(r);
        memcpy(r + 8, id, 16);
    }
    return r;
}

static BOOL add_distance(BYTE **items)
{
    BYTE *rep = items[tag_rep], *icon = items[tag_icon], *donor = items[donor_binding];
    BYTE *text = items[donor_text], *style = items[donor_style], *format = items[donor_format];
    if (!type_is(rep, rep_vt) || memcmp(rep + 8, rep_id, 16) ||
        !ref(rep, 0x20) || memcmp(ref(rep, 0x20) + 8, tag_type_id, 16) ||
        !type_is(icon, image_vt) || ref(rep, 0x28) != icon ||
        !type_is(donor, distance_vt) || memcmp(donor + 8, donor_id, 16) ||
        !type_is(text, text_vt) || ref(donor, 0x28) != text ||
        !type_is(format, format_vt) || ref(donor, 0x20) != format ||
        !type_is(style, style_vt) || ref(text, 0xb8) != style)
        return FALSE;

    Refs *bindings = (Refs *)(rep + 0x30), *children = (Refs *)(icon + 0x68);
    if (children->count || children->capacity < 0 || bindings->count != 2 ||
        bindings->capacity < 2 || !bindings->items || bindings->items[0] != items[icon_binding] ||
        bindings->items[1] != items[scale_binding] || !type_is(items[icon_binding], icon_binding_vt) ||
        ref(items[icon_binding], 0x28) != icon || !type_is(items[scale_binding], scalar_vt))
        return FALSE;

    /* Allocate everything before changing the stock tree. Both new arrays use
       the game's allocator so the ordinary HUD destructors can own them. */
    BYTE *label = create(text_type, label_id), *binding = create(distance_type, binding_id);
    /* LocalizedTextResource stores the current language's counted UTF-8
       bytes at +0x20/+0x28. Its destructor frees them with the game allocator.
       Give only this binding the suffixed template. */
    static const char metres[] = "<distance>m";
    BYTE *tag_format = create(format_type, format_id);
    if (type_is(tag_format, format_vt)) {
        BYTE *bytes = allocate(sizeof metres);
        if (bytes) {
            memcpy(bytes, metres, sizeof metres);
            *(BYTE **)(tag_format + 0x20) = bytes;
            *(WORD *)(tag_format + 0x28) = sizeof metres - 1;
        }
    }
    Refs new_children = {0, 1, allocate(sizeof(BYTE *))};
    Refs new_bindings = {0, 3, allocate(3 * sizeof(BYTE *))};
    if (!type_is(label, text_vt) || !type_is(binding, distance_vt) ||
        !type_is(tag_format, format_vt) || !ref(tag_format, 0x20) ||
        !new_children.items || !new_bindings.items) {
        destroy_refs(&new_children);
        destroy_refs(&new_bindings);
        if (label) release(label);
        if (binding) release(binding);
        if (tag_format) release(tag_format);
        return FALSE;
    }

    /* Centre the auto-sized number above the stock 40-pixel tag. Parenting it
       to the icon lets the native icon control its visibility and projection. */
    label[0x20] = 4;                         /* EHUDSnap: Center Screen */
    *(float *)(label + 0x44) = -34.0f;
    *(float *)(label + 0x58) = 0;            /* immediate show/hide */
    *(float *)(label + 0x5c) = 0;
    label[0x60] = FALSE;
    memcpy(label + 0x80, text + 0x80, 4 * sizeof(float));
    label[0xa2] = TRUE;                      /* respect interface text size */
    *(int *)(label + 0xc8) = 1;              /* EHUDTextMode: AutoSize */
    retain(style);
    *(BYTE **)(label + 0xb8) = style;
    *(BYTE **)(binding + 0x20) = tag_format; /* transfer our reference */
    retain(label);
    *(BYTE **)(binding + 0x28) = label;

    /* Transfer the two existing binding references. The new objects' initial
       references are transferred to their arrays. Old storage now owns no refs. */
    new_children.items[new_children.count++] = label;
    memcpy(new_bindings.items, bindings->items, 2 * sizeof(BYTE *));
    new_bindings.items[2] = binding;
    new_bindings.count = 3;
    Refs old_children = *children, old_bindings = *bindings;
    *children = new_children;
    *bindings = new_bindings;
    old_bindings.count = 0;
    destroy_refs(&old_children);
    destroy_refs(&old_bindings);
    return TRUE;
}

/* The streaming task owns this group until the stock dispatcher sends MsgInit.
   Every other group takes a count check. There is no per-frame mod callback. */
static void init_group(const Refs *group, void *message)
{
    if (group && group->count == hud_count && group->capacity >= hud_count && group->items) {
        add_distance(group->items);
    }
    stock_init_group(group, message);
}

void install_tag_distances(BYTE *game)
{
    if (stock_init_group) return;
    image = game;
    /* The dispatcher's single direct caller passes the deserialised ref array
       and MsgInit immediately after all group load observers have finished. */
    if (memcmp(image + 0x69e432, "\x48\x8b\x0f\x48\x83\xc1\x28", 7) ||
        memcmp(image + 0x69e43e, "\xe8\x5d\x28\xc3\xff", 5) ||
        memcmp(image + 0x2d0ca0, "\x48\x89\x54\x24\x10\x48\x89\x4c\x24\x08", 10) ||
        ref(image + distance_vt, 0x20) != image + 0x14a2870 ||
        ref(image + text_type, 0x18) != image + 0x1441c20 ||
        ref(image + distance_type, 0x18) != image + 0x14a1d60 ||
        ref(image + format_type, 0x18) != image + 0x6be340 ||
        ref(image + format_vt, 0x20) != image + 0x6bee20) {
        return;
    }
    construct = (void *) (image + 0x2034a0);
    allocate = (void *) (image + 0x1e6100);
    release = (void *) (image + 0x2084c0);
    destroy_refs = (void *) (image + 0x100dd0);
    MH_STATUS status = MH_Initialize();
    if ((status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED) ||
        MH_CreateHook(image + 0x2d0ca0, init_group, (void **)&stock_init_group) != MH_OK) {
        return;
    }
    if (MH_EnableHook(image + 0x2d0ca0) != MH_OK) {
        MH_RemoveHook(image + 0x2d0ca0);
        stock_init_group = NULL;
        return;
    }
}
