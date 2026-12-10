#define wheel_sound_request fixture_sound_request
#define wheel_sound_prepare fixture_sound_prepare
#define wheel_sound_queue fixture_sound_queue
#define wheel_sound_remove fixture_sound_remove
#define wheel_sound_matches fixture_sound_matches
#include "../ValorSurgeSwitcher/WheelSound.c"
#undef NDEBUG
#include <assert.h>

static BYTE combat[0x100], hud[0x110], reward_a[0x50], reward_b[0x50];
static BYTE timelines[3][0x48], timeline_keys[3][32], sound_items[3][0x40], resource[32], visual[0x40];
static struct { Notification event; Object reward; } queued[8];
static unsigned count, stopped, played, visual_starts;
static bool defer, asynchronous;
static int rank;

static void stopped_sound(Object item, bool finish)
{
    assert(!finish && armed(item));
    ++stopped;
    item[0x36] = 0;
}

static void start_tier(Object target, int tier)
{
    assert(target == hud);
    ++visual_starts;
    if (tier <= 0) return;
    if (tier == 1) sound_items[0][0x36] = 1;
    int index = tier == *(int *)(pointer_at(hud, 0xb8) + 0x38) ? 2 : 1;
    sound_items[index][0x36] = 1;
    visual[0x36] = 1;
}

static void tick_audio(void)
{
    for (size_t i = 0; i < ARRAYSIZE(sound_items); ++i) {
        if (armed(sound_items[i])) ++played;
        sound_items[i][0x36] = 0;
    }
}

static void notify_hud(Object owner, Object reward)
{
    assert(owner == combat);
    *(Object *)(hud + 0xb8) = reward;
    apply_tier(hud, rank, true);
}

static void send_notice(Object owner, const Notification *event, Object *reward)
{
    assert(owner == combat && event->adjustment == 0 && event->padding == 42);
    if (asynchronous) {
        assert(count < ARRAYSIZE(queued));
        queued[count].event = *event;
        queued[count++].reward = *reward;
    } else event->notify(owner, *reward);
}

static void equip(Object owner, Object reward)
{
    if (pointer_at(owner, 0x68) == reward) { owner[0x60] = 0; return; }
    if (defer) {
        owner[0x60] = 1;
        *(Object *)(owner + 0x58) = reward;
        return;
    }
    owner[0x60] = 0;
    *(Object *)(owner + 0x68) = reward;
    Notification event = {notify_hud, 0, 42};
    dispatch(owner, &event, &reward);
    assert(event.notify == notify_hud);
}

static void send_queued(unsigned i)
{
    assert(i < count);
    queued[i].event.notify(combat, queued[i].reward);
    tick_audio();
}

void test_wheel_sound(void)
{
    static const BYTE id[] = {
        0xf7,0xa9,0xe6,0x6e,0xca,0x7d,0x4b,0x75,0x89,0x6f,0x19,0x27,0x99,0x7f,0x5e,0x6f
    };
    image = VirtualAlloc(NULL, 0x19a1000, MEM_RESERVE, PAGE_NOACCESS);
    assert(image && VirtualAlloc(image + 0x199fbb8, 0x50, MEM_COMMIT, PAGE_READWRITE));
    *(void (**)(Object, bool))(image + 0x199fbb8 + 0x30) = stopped_sound;
    *(Object *)resource = image + 0x199f928;
    memcpy(resource + 8, id, sizeof id);
    for (size_t i = 0; i < ARRAYSIZE(timelines); ++i) {
        *(Object *)(hud + 0xc8 + 8 * i) = timelines[i];
        *(Object *)timelines[i] = image + 0x19a0718;
        *(int *)(timelines[i] + 0x38) = 2;
        *(Object *)(timelines[i] + 0x40) = timeline_keys[i];
        *(Object *)(timeline_keys[i] + 8) = visual;
        *(Object *)(timeline_keys[i] + 24) = sound_items[i];
        *(Object *)sound_items[i] = image + 0x199fbb8;
        *(Object *)(sound_items[i] + 0x20) = resource;
    }
    stock_equip = equip;
    stock_dispatch = send_notice;
    stock_notify = notify_hud;
    stock_tier = start_tier;
    *(int *)(reward_a + 0x38) = *(int *)(reward_b + 0x38) = 3;
    rank = 1;

    fixture_sound_request(combat, reward_a);
    tick_audio();
    assert(stopped == 2 && !played && visual_starts == 1 && visual[0x36]);
    /* A normal charge notification refreshes and plays both time-zero items. */
    apply_tier(hud, rank, false);
    tick_audio();
    assert(played == 2);

    defer = true;
    fixture_sound_request(combat, reward_b);
    assert(pending.combat == combat && !count);
    request(combat, reward_b, false, true); /* Still streaming or running. */
    assert(pending.combat == combat);
    defer = false;
    asynchronous = true;
    rank = 3;
    request(combat, reward_b, false, true); /* Native retry commits later. */
    assert(!pending.combat && count == 1);
    native_equip(combat, reward_a);        /* Ordinary Skills/action notification. */
    assert(count == 2);
    unsigned before = played;
    send_queued(0);
    assert(played == before && stopped == 3);
    send_queued(1);
    assert(played == before + 1 && !notifying);

    /* Native same-target request takes over the wheel's pending request. */
    defer = true;
    fixture_sound_request(combat, reward_b);
    native_equip(combat, reward_b);
    assert(!pending.combat);
    defer = false;
    request(combat, reward_b, false, true);
    assert(count == 3);
    send_queued(2);
    assert(played == before + 2);

    /* Selecting the committed surge cancels the pending wheel switch. */
    defer = true;
    fixture_sound_request(combat, reward_a);
    fixture_sound_request(combat, reward_b);
    assert(!pending.combat && !combat[0x60] && count == 3);

    /* If natural charge already armed this same sound before the equip,
       the player should still hear it. */
    defer = asynchronous = false;
    apply_tier(hud, rank, false);
    fixture_sound_request(combat, reward_a);
    tick_audio();
    assert(played == before + 3);
    /* An unchanged sound type with a different resource must stay audible. */
    resource[8] ^= 1;
    fixture_sound_request(combat, reward_b);
    tick_audio();
    assert(played == before + 4);
    assert(VirtualFree(image, 0, MEM_RELEASE));
    image = NULL;
}
