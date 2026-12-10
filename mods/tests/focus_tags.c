#include "../ExtendedFocus/TagDistances.c"
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static int attempts, fail_at, live_objects, live_buffers, forwarded;
static BYTE *objects[hud_count];
static BYTE stock[10][256];

static void fake_release(BYTE *r)
{
    LONG refs = InterlockedDecrement((volatile LONG *)(r + 0x18));
    assert(refs >= 0);
    if (refs) return;
    if (type_is(r, distance_vt)) {
        if (ref(r, 0x20)) fake_release(ref(r, 0x20));
        if (ref(r, 0x28)) fake_release(ref(r, 0x28));
    } else if (type_is(r, text_vt) && ref(r, 0xb8)) {
        fake_release(ref(r, 0xb8));
    } else if (type_is(r, format_vt) && ref(r, 0x20)) {
        free(ref(r, 0x20));
        --live_buffers;
    }
    --live_objects;
    free(r);
}

static BYTE *fake_construct(void *type)
{
    if (++attempts == fail_at) return NULL;
    assert(type == image + text_type || type == image + distance_type || type == image + format_type);
    BYTE *r = calloc(1, 256);
    assert(r);
    *(BYTE **)r = image + (type == image + text_type ? text_vt : type == image + format_type ? format_vt : distance_vt);
    ++live_objects;
    return r;
}

static void *fake_allocate(size_t size)
{
    if (++attempts == fail_at) return NULL;
    void *p = malloc(size);
    assert(p);
    ++live_buffers;
    return p;
}

static void fake_destroy(Refs *a)
{
    for (int i = 0; i < a->count; ++i) fake_release(a->items[i]);
    if (a->items) --live_buffers;
    free(a->items);
}

static void stock_dispatch(const Refs *group, void *message)
{
    assert(group && message == stock);
    ++forwarded;
}

static void check_layout(int failure, BOOL children_first)
{
    const int slots[] = {tag_rep, tag_icon, icon_binding, scale_binding, donor_binding,
                         donor_text, donor_format, donor_style};
    const unsigned vts[] = {rep_vt, image_vt, icon_binding_vt, scalar_vt, distance_vt,
                            text_vt, format_vt, style_vt};
    memset(stock, 0, sizeof stock);
    for (size_t i = 0; i < ARRAYSIZE(slots); ++i) {
        BYTE *r = objects[slots[i]] = stock[i];
        *(BYTE **)r = image + vts[i];
        retain(r); /* standing reference owned by the stock fixture */
    }
    BYTE *rep = objects[tag_rep], *root = objects[tag_icon], *donor = objects[donor_binding];
    BYTE *text = objects[donor_text], *style = objects[donor_style], *format = objects[donor_format];
    /* Stock ObjectUUIDs from 20156:10505, 43067:1 and 20156:12874. */
    memcpy(rep + 8, "\x77\xbd\xc7\x36\x83\xf7\x46\xc4\x8e\xea\xd3\xc8\x2f\x0e\x84\xeb", 16);
    memcpy(stock[8] + 8, "\x95\x77\x7b\x6d\x9c\xff\x4c\x4a\x91\xbe\x03\xeb\xb2\xdc\x20\x47", 16);
    memcpy(donor + 8, "\xb1\xea\xa9\x9a\x84\xf9\x4b\xa6\x85\x95\xdb\xc9\x99\xad\xb9\xb7", 16);
    *(BYTE **)(rep + 0x20) = stock[8];
    *(BYTE **)(rep + 0x28) = root;
    *(BYTE **)(objects[icon_binding] + 0x28) = root;
    *(BYTE **)(donor + 0x20) = format;
    *(BYTE **)(donor + 0x28) = text;
    *(BYTE **)(text + 0xb8) = style;
    Refs *bindings = (Refs *)(rep + 0x30), *children = (Refs *)(root + 0x68);
    *bindings = (Refs){2, 2, malloc(2 * sizeof(BYTE *))};
    assert(bindings->items);
    bindings->items[0] = objects[icon_binding];
    bindings->items[1] = objects[scale_binding];
    retain(bindings->items[0]);
    retain(bindings->items[1]);
    Refs before = *bindings;
    live_buffers = 1;
    attempts = 0;
    fail_at = failure;
    assert(!live_objects);

    /* A different marker type, a modified icon binding or a changed root
       must pass through without constructing any resources. */
    stock[8][8] ^= 1;
    assert(!add_distance(objects));
    stock[8][8] ^= 1;
    *(BYTE **)(objects[icon_binding] + 0x28) = text;
    assert(!add_distance(objects));
    *(BYTE **)(objects[icon_binding] + 0x28) = root;
    children->count = 1;
    assert(!add_distance(objects));
    children->count = 0;
    assert(!attempts);

    if (failure) {
        assert(!add_distance(objects) && !live_objects && live_buffers == 1);
        assert(!memcmp(bindings, &before, sizeof before) && !children->items);
    } else {
        assert(add_distance(objects));
        assert(attempts == 6 && live_buffers == 3 && live_objects == 3);
        assert(bindings->count == 3 && children->count == 1);
        assert(bindings->items[0] == objects[icon_binding] && bindings->items[1] == objects[scale_binding]);
        BYTE *binding = bindings->items[2], *label = children->items[0];
        BYTE *own_format = ref(binding, 0x20);
        assert(ref(binding, 0x28) == label && ref(label, 0xb8) == style);
        assert(own_format != format && ref(donor, 0x20) == format && !ref(format, 0x20));
        assert(type_is(own_format, format_vt) && *(WORD *)(own_format + 0x28) == strlen("<distance>m"));
        assert(!strcmp((char *)ref(own_format, 0x20), "<distance>m"));
        assert(label[0x20] == 4 && *(float *)(label + 0x44) < -20 && !label[0x60]);
        assert(!memcmp(label + 8, label_id, 16) && !memcmp(binding + 8, binding_id, 16));
        assert(!add_distance(objects) && attempts == 6);
        if (children_first) fake_destroy(children);
    }
    fake_destroy(bindings);
    if (!failure && !children_first) fake_destroy(children);
    assert(!live_objects && !live_buffers);
    for (size_t i = 0; i < ARRAYSIZE(slots); ++i) assert(*(LONG *)(stock[i] + 0x18) == 1);
}

int main(void)
{
    image = VirtualAlloc(NULL, 0x2300000, MEM_RESERVE, PAGE_NOACCESS);
    assert(image);
    construct = fake_construct;
    allocate = fake_allocate;
    release = fake_release;
    destroy_refs = fake_destroy;
    stock_init_group = stock_dispatch;
    check_layout(0, FALSE);
    for (int failure = 0; failure <= 6; ++failure) check_layout(failure, TRUE);
    int previous = attempts;
    Refs unrelated = {32, 32, NULL};
    for (int i = 0; i < 100000; ++i) init_group(&unrelated, stock);
    assert(forwarded == 100000 && attempts == previous);
    assert(VirtualFree(image, 0, MEM_RELEASE));
    puts("Tag layout, ref ownership, allocation failures, duplicate loads and non-HUD dispatch passed.");
    return 0;
}
