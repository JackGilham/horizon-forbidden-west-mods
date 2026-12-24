/* Find every borrowed style, texture, shader and sound in a Skills page laid
   out like the stock resource, including the ways in which it nests them. */
#include "../GhostProgression/Art.c"
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

GhostObject ghost_image;
static GhostObject stats_component;
GhostObject ghost_component(GhostObject actor, unsigned descriptor)
{
    assert(descriptor == 0x217cb10);
    return actor ? stats_component : NULL;
}

static GhostObject pool[400];
static int made;
static GhostObject make(unsigned vtable)
{
    assert(made < (int)ARRAYSIZE(pool));
    GhostObject r = pool[made++] = calloc(1, 0x400);
    assert(r);
    *(GhostObject *)r = ghost_image + vtable;
    return r;
}
static void put(GhostObject r, unsigned offset, GhostObject value) { *(GhostObject *)(r + offset) = value; }
static void push(GhostObject r, unsigned offset, GhostObject value)
{
    Refs *refs = (Refs *)(r + offset);
    refs->items = realloc(refs->items, (refs->count + 1u) * sizeof *refs->items);
    assert(refs->items);
    refs->items[refs->count++] = value;
    refs->capacity = refs->count;
}
static GhostObject art_object(int i)
{
    GhostObject r = make(wanted[i].vtable);
    memcpy(r + 8, wanted[i].id, 16);
    return r;
}
static GhostObject wrap(unsigned vtable, GhostObject value)
{
    GhostObject r = make(vtable);
    put(r, 0x20, value);
    return r;
}

enum { page_panel = 0x183d5e0, text = 0x183e590 };
static GhostObject expected[ART_COUNT];
static GhostObject build_page(void)
{
    static const unsigned containers[] = {0x183d5e0, 0x183eb98, 0x183d728, 0x1837d58, 0x183cc70, 0x183ec78, 0x183ec28, 0x19be7b8};
    GhostObject page = make(page_panel), brush = make(style_class);
    push(page, 0x1d0, NULL);
    for (int i = 0; i < ART_COUNT; ++i) {
        GhostObject item = expected[i] = art_object(i);
        GhostObject holder = make(containers[i % ARRAYSIZE(containers)]);
        if (wanted[i].vtable == style_class) {
            GhostObject label = make(text), one = wrap(0x183e4f8, item);
            if (i & 1) {
                GhostObject several = make(0x183c7c8);
                push(several, 0x20, wrap(0x183e4f8, make(style_class)));
                push(several, 0x20, one);
                put(label, 0x40, several);
            } else put(label, 0x40, one);
            push(holder, 0x1d0, label);
        } else if (wanted[i].vtable == texture) {
            if (i & 1) {
                GhostObject picture = make(image);
                put(picture, 0x1d0, wrap(0x183e2e0, item));
                push(holder, 0x1d0, picture);
            } else {
                GhostObject style = make(i & 2 ? 0x1842940 : 0x1843a38);
                put(style, i & 2 ? 0x288 : 0x380, item);
                push(brush, 0x28, style);
            }
        } else if (wanted[i].vtable == effect) {
            GhostObject shader = make(0x183ec28);
            put(shader, 0x1e0, item);
            push(holder, 0x1d0, shader);
        } else if (wanted[i].vtable == image) push(holder, 0x1d0, item);
        else {
            GhostObject event = make(0x183d4a8);
            push(event, 0x38, make(0x18336e8));
            push(event, 0x38, item);
            push(holder, 0x1a0, event);
        }
        GhostObject prefab = make(0x1842520), template = make(0x183e928);
        put(prefab, 0x50, holder);
        push(template, 0x60, prefab);
        push(page, 0x1d0, i % 3 ? template : i % 2 ? prefab : holder);
    }
    GhostObject painted = make(image);
    put(painted, 0x40, wrap(0x183e4f8, brush));
    push(page, 0x1d0, painted);
    return page;
}

static void test_art(void)
{
    for (int i = 0; i < ART_COUNT; ++i)
        for (int j = 0; j <= i; ++j)
            assert(wanted[i].vtable && (i == j || memcmp(wanted[i].id, wanted[j].id, 16)));
    GhostArt art;
    ghost_find_art(NULL, &art);
    assert(!art.found && !art.item[0]);
    GhostObject page = build_page();
    ghost_find_art(page, &art);
    assert(art.found == ART_COUNT);
    for (int i = 0; i < ART_COUNT; ++i) assert(art.item[i] == expected[i]);

    /* An object of another type or identity is never borrowed. */
    expected[ART_NODE][8] ^= 1;
    *(GhostObject *)expected[STYLE_BODY] = ghost_image + texture;
    *(GhostObject *)expected[ART_PAINT] = NULL;
    ghost_find_art(page, &art);
    assert(art.found == ART_COUNT - 3 && !art.item[ART_NODE] && !art.item[STYLE_BODY] && !art.item[ART_PAINT]);

    /* A resource that contains itself must not be followed forever. */
    GhostObject loop = make(page_panel);
    push(loop, 0x1d0, loop);
    ghost_find_art(loop, &art);
    assert(!art.found);
}

static void test_icons(void)
{
    GhostObject icons[GHOST_STAT_COUNT], actor = make(1), pictures[GHOST_STAT_COUNT];
    ghost_find_icons(NULL, icons);
    ghost_find_icons(actor, icons);
    assert(!icons[0]);
    GhostObject resource = make(0x1915440);
    stats_component = make(0x1915760);
    ghost_find_icons(actor, icons);
    put(stats_component, 0x30, resource);
    push(resource, 0x20, NULL);
    push(resource, 0x20, make(0x1915548)); /* A bonus without a stat. */
    for (int i = GHOST_STAT_COUNT - 1; i >= 0; --i) {
        GhostObject bonus = make(0x1915548), stat = make(0x1915278), description = make(0x19bece0);
        memcpy(stat + 8, icon_stats[i], 16);
        put(description, 0x38, pictures[i] = make(texture));
        if (i != GHOST_VALOR) put(stat, 0x28, description);
        put(bonus, 0x20, stat);
        push(resource, 0x20, bonus);
    }
    ghost_find_icons(actor, icons);
    for (int i = 0; i < GHOST_STAT_COUNT; ++i) assert(icons[i] == (i == GHOST_VALOR ? NULL : pictures[i]));
}

int main(void)
{
    ghost_image = VirtualAlloc(NULL, 0x2400000, MEM_RESERVE, PAGE_NOACCESS);
    assert(ghost_image);
    test_art();
    test_icons();
    puts("Ghost Levels native style, texture, shader, sound and icon lookup fixtures passed.");
    return 0;
}
