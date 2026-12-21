/* Included by the spawn fixture to exercise the shared ticket lifecycle. */
#include "../MachineLab/MaterialCatalogue.h"

static _Alignas(16) BYTE pouch[160], stash[160], resource[256], stack[128], entity_location[48];
static Object entity_ref = entity_location;
static int carried, saved, grants, deposits, free_space, auto_stash;
static bool stash_enabled;
static const LabMaterial *ingredient;

static Object component_stub(Object owner, Object type)
{
    CHECK(owner == actor + 0xa0);
    if (type == lab.game + 0x21e41d0) return pouch;
    CHECK(type == lab.game + 0x21e3620);
    return stash;
}

static int find_stub_slot(const InventoryMap *map, const ItemId *key)
{
    CHECK(!memcmp(key, ingredient->key, 16));
    return map->used ? 0 : -1;
}

static int pouch_stub(Object owner, const ItemId *key)
{
    CHECK(owner == pouch && !memcmp(key, ingredient->key, 16));
    return carried;
}

static int stash_stub(Object owner, Object item)
{
    CHECK(owner == stash && item == resource);
    return saved;
}

static Object grant_stub(Object owner, Object item, int how_many, BYTE show)
{
    CHECK(owner == pouch && item == resource && how_many > 0 && show == 1);
    ++grants;
    int accepted = min(free_space, how_many);
    carried += accepted;
    saved += auto_stash;
    return accepted ? stack : NULL;
}

static BYTE can_store_stub(Object owner, Object item)
{
    CHECK(owner == stash && item == resource);
    return stash_enabled;
}

static BYTE store_stub(Object owner, Object item, int how_many, BYTE show)
{
    CHECK(stash_enabled && owner == stash && item == resource && how_many > 0 && show == 1);
    ++deposits;
    saved += how_many;
    return 1;
}

static void load_material(int quantity)
{
    CHECK(ml_material_request(ingredient, quantity) && !ml_spawn_can_remove());
    CHECK(!ml_material_request(ingredient, 1) && !ml_remove_last());
    publish_root();
    *(Object *)(locators[issued - 1] + 0x20) = resource;
}

static void test_materials(void)
{
    CHECK(!ml_material_supported());
    lab.materials_ready = true;
    inventory.game = lab.game;
    inventory.component = component_stub;
    inventory.find = find_stub_slot;
    inventory.carried = pouch_stub;
    inventory.stored = stash_stub;
    inventory.add = grant_stub;
    inventory.can_store = can_store_stub;
    inventory.store = store_stub;
    *(Object *)(pouch + 0x48) = *(Object *)(stash + 0x48) = actor;
    *(Object *)resource = lab.game + 0x1962d98;
    resource[0xb1] = 1;
    resource[0xd2] = 6;
    *(Object **)(resource + 0x20) = &entity_ref;
    ingredient = &lab_materials[0];
    root = ingredient->uuid;
    memcpy(resource + 8, root, 16);
    memcpy(entity_location + 0x10, ingredient->key, 16);
    BYTE *last = lab.last;
    Stream *ticket = lab.last_ticket;
    CHECK(last && ticket && !ml_material_request(NULL, 1) && !ml_material_request(ingredient, 0));
    CHECK(!ml_material_request(ingredient, LAB_QUANTITY_LIMIT + 1));
    ground = false;
    free_space = 20;
    load_material(5);
    resource[8] ^= 1;
    step(actor);
    CHECK(!grants && ml_spawn_busy());
    resource[8] ^= 1;
    step(actor);
    CHECK(grants == 1 && carried == 5 && !saved && !deposits && !ml_spawn_busy());
    CHECK(lab.last == last && lab.last_ticket == ticket && ml_spawn_can_remove());
    CHECK(strstr(ml_spawn_status(), ingredient->name) && strstr(ml_spawn_status(), "5 of 5"));
    /* A partially filled pouch and an automatic deposit leave only two to add. */
    free_space = 2;
    stash_enabled = true;
    auto_stash = 1;
    load_material(5);
    step(actor);
    CHECK(grants == 2 && carried == 7 && saved == 3 && deposits == 1);
    free_space = auto_stash = 0;
    load_material(10);
    step(actor);
    CHECK(grants == 3 && carried == 7 && saved == 13 && deposits == 2);
    stash_enabled = false;
    load_material(1);
    step(actor);
    CHECK(grants == 4 && saved == 13 && deposits == 2 && strstr(ml_spawn_status(), "No "));
    free_space = 2;
    load_material(5);
    step(actor);
    step(actor);
    CHECK(grants == 5 && carried == 9 && deposits == 2 && strstr(ml_spawn_status(), "2 of 5"));
    entity_location[0x10] ^= 1;
    load_material(1);
    step(actor);
    CHECK(!ml_spawn_busy() && grants == 5 && strstr(ml_spawn_status(), "mismatch"));
    entity_location[0x10] ^= 1;
    InventorySlot slot = {.item = stack, .hash = 1};
    memcpy(&slot.key, ingredient->key, 16);
    InventoryMap *map = (InventoryMap *)(stash + 0x58);
    *map = (InventoryMap){&slot, 1, 1};
    load_material(1);
    step(actor);
    CHECK(ml_spawn_busy() && grants == 5);
    *(Object *)(stack + 0x48) = proxies[issued - 1];
    step(actor);
    CHECK(!ml_spawn_busy() && grants == 6 && carried == 10);
    *map = (InventoryMap){0};
    load_material(1);
    lab.deadline = 0;
    step(actor);
    CHECK(!ml_spawn_busy() && grants == 6 && lab.last == last && lab.last_ticket == ticket);
    load_material(1);
    step(NULL);
    CHECK(!ml_spawn_busy() && grants == 6 && !ml_spawn_can_remove() && retired == issued);
}
