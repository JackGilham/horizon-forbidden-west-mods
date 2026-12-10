#include "../ExtendedFocus/PulseHighlights.c"
#undef NDEBUG
#include <assert.h>
#include <stddef.h>
#include <stdio.h>

typedef struct {
    Object bucket, record, rep;
    float evaluated[4];
    BYTE changed, continued_changed, submitted, binding[12];
    BYTE aggregate_before, aggregate_after, whole_forced, revision_changed;
} ReplayFrame;

static void (*installed_site)(void) __attribute__((used));
_Static_assert(offsetof(ReplayFrame, evaluated) == 24 && offsetof(ReplayFrame, changed) == 40 &&
               offsetof(ReplayFrame, binding) == 43 && offsetof(ReplayFrame, aggregate_before) == 55 &&
               offsetof(ReplayFrame, aggregate_after) == 56 && offsetof(ReplayFrame, whole_forced) == 57,
               "native replay fixture layout");

/* Enter immediately after the native evaluator. Exercise the game's original
   animation-aggregation branch before the hook and its per-binding submission
   decision after the hook. Both outcomes are returned to the fixture. */
static __attribute__((naked)) void run_site(ReplayFrame *frame __attribute__((unused)))
{
    __asm__("push %rbx\n push %rbp\n push %rsi\n push %rdi\n"
            "push %r12\n push %r13\n push %r15\n sub $0x108, %rsp\n"
            "mov %rcx, %r12\n mov (%r12), %r13\n mov 8(%r12), %r15\n"
            "mov 16(%r12), %rax\n mov %rax, 0xc8(%rsp)\n"
            "movups 24(%r12), %xmm0\n movups %xmm0, 0x58(%rsp)\n"
            "movzbl 40(%r12), %eax\n mov %al, 0xd8(%rsp)\n"
            "movzbl 55(%r12), %ebx\n xor %ebp, %ebp\n movzbl 57(%r12), %edi\n"
            "lea 43(%r12), %rsi\n call *installed_site(%rip)\n"
            "mov %al, 42(%r12)\n mov %cl, 41(%r12)\n mov %bl, 56(%r12)\n"
            "movzbl 0xd8(%rsp), %eax\n mov %al, 40(%r12)\n"
            "movups 0x58(%rsp), %xmm0\n movups %xmm0, 24(%r12)\n"
            "add $0x108, %rsp\n pop %r15\n pop %r13\n pop %r12\n"
            "pop %rdi\n pop %rsi\n pop %rbp\n pop %rbx\n ret");
}

static void check_sample(ReplayFrame *frame, float incoming, BYTE dirty, float expected, BYTE expected_dirty)
{
    float values[] = {incoming, -3.5f, 16.25f, -0.0f};
    BYTE native_record[0x60];
    memcpy(native_record, frame->record, sizeof native_record);
    memcpy(frame->evaluated, values, sizeof values);
    frame->changed = dirty;
    memcpy(frame->binding + 8, frame->record + 12, sizeof(DWORD));
    if (frame->revision_changed) frame->binding[8] ^= 1;
    if (installed_site) {
        BYTE previous_dirty = frame->binding[5];
        run_site(frame);
        assert(frame->continued_changed == expected_dirty);
        assert(frame->submitted == (expected_dirty || previous_dirty || frame->whole_forced || frame->revision_changed));
        assert(frame->binding[5] == expected_dirty);
        assert(frame->aggregate_after == (frame->aggregate_before || dirty));
    } else {
        apply_wildlife_replay(frame->rep, frame->bucket, frame->record, frame->evaluated,
                              &frame->changed);
    }
    assert(!memcmp(&frame->evaluated[0], &expected, sizeof expected));
    assert(!memcmp(frame->evaluated + 1, values + 1, 3 * sizeof(float)));
    assert(frame->changed == expected_dirty);
    assert(!memcmp(frame->record, native_record, sizeof native_record));
}

static void test_replay(void)
{
    _Alignas(16) BYTE bucket[0x20] = {0}, record[0x60], shader[0x80] = {0},
                      entity[0x100] = {0}, rep[0x60] = {0};
    struct { unsigned length, metadata; char text[20]; } name = {19, 0, "ComponentsHighlight"};
    *(const char **)bucket = name.text;
    *(unsigned *)(bucket + 0x18) = 0x85f3e0cc;
    *(Object *)(shader + 0x48) = entity;
    *(Object *)(rep + 0x20) = shader;
    entity[8] = 174;
    memset(record, 0x5c, sizeof record);
    *(int *)(record + 0x58) = 2;
    record[0x51] = 2;
    ReplayFrame frame = {.bucket = bucket, .record = record, .rep = rep};
    ActivePulse slot = {.weak.target = entity + 0x20};

    check_sample(&frame, 0, 0, 0, 0);
    assert(wildlife_replay_begin(&slot, entity));
    check_sample(&frame, 0, 0, 1, 1);
    frame.aggregate_before = 1; /* A different binding needs another actor update. */
    check_sample(&frame, 0, 0, 1, 1);
    frame.aggregate_before = 0;
    check_sample(&frame, .375f, 1, 1, 1);
    check_sample(&frame, -.125f, 0, 1, 1);
    check_sample(&frame, NAN, 0, 1, 1);
    check_sample(&frame, 1.75f, 0, 1.75f, 1);
    check_sample(&frame, INFINITY, 1, INFINITY, 1);

    record[0x51] = 3;
    check_sample(&frame, 0, 1, 0, 1);
    record[0x51] = 2;
    *(int *)(record + 0x58) = -1; /* Whole-model record. */
    check_sample(&frame, 0, 0, 0, 0);
    wildlife_replay_end(&slot);
    assert(set_pulse_visuals(&slot, entity, ObjectTint));
    check_sample(&frame, .125f, 0, 1, 1);
    wildlife_replay_end(&slot);
    check_sample(&frame, .125f, 0, .125f, 0);
    assert(wildlife_replay_begin(&slot, entity));
    *(int *)(record + 0x58) = -2;
    check_sample(&frame, 0, 0, 0, 0);
    *(int *)(record + 0x58) = 0;
    *(unsigned *)(bucket + 0x18) ^= 1;
    check_sample(&frame, 0, 0, 0, 0);
    *(unsigned *)(bucket + 0x18) ^= 1;
    name.text[17] = 'x'; /* Deliberate hash collision. */
    check_sample(&frame, 0, 0, 0, 0);
    name.text[17] = 'h';
    name.length = 12;
    check_sample(&frame, 0, 0, 0, 0);
    name.length = 19;
    check_sample(&frame, 0, 0, 1, 1);
    wildlife_replay_end(&slot);
    /* Native fade is already steady. The previous changed flag still sends
       its zero once; the next stable zero takes the native skip branch. */
    check_sample(&frame, 0, 0, 0, 0);
    check_sample(&frame, 0, 0, 0, 0);
    /* The still-running native curve supplies a different value next frame. */
    check_sample(&frame, .125f, 1, .125f, 1);
    check_sample(&frame, 0, 0, 0, 0);
    frame.whole_forced = 1;
    check_sample(&frame, .125f, 0, .125f, 0);
    frame.whole_forced = 0;
    frame.revision_changed = 1;
    check_sample(&frame, .25f, 0, .25f, 0);
}

/* More than eight wildlife can hash to one bucket. Stream-out of one owner
   and release of overlapping graph slots must leave the others registered. */
static void test_owner_reuse(void)
{
    enum { stride = 0x40, candidate_count = BUCKETS * (WAYS + 4) };
    Object candidates = calloc(candidate_count, stride);
    assert(candidates);
    ActivePulse slots[WAYS + 1] = {0};
    Object entities[WAYS + 1];
    int found = 0;
    WildlifeReplayBucket *bucket = wildlife_replay_bucket(candidates);
    for (int i = 0; i < candidate_count && found <= WAYS; ++i) {
        Object e = candidates + (size_t)i * stride;
        if (wildlife_replay_bucket(e) == bucket) {
            e[8] = (BYTE)(found + 1);
            entities[found] = e;
            slots[found++].weak.target = e + 0x20;
        }
    }
    assert(found == WAYS + 1);
    for (int i = 0; i <= WAYS; ++i) assert(wildlife_replay_begin(&slots[i], entities[i]));
    slots[1].weak.target = NULL;
    wildlife_replay_end(&slots[1]);
    BYTE component_bytes[0x60] = {0};
    *(Object *)(component_bytes + 0x48) = entities[WAYS];
    assert(wildlife_replay_owner(component_bytes));
    ActivePulse extra_slot = {.weak.target = entities[WAYS] + 0x20};
    assert(wildlife_replay_begin(&extra_slot, entities[WAYS]));
    assert(wildlife_replay_owner(component_bytes));
    wildlife_replay_end(&extra_slot);
    assert(wildlife_replay_owner(component_bytes));
    *(Object *)(component_bytes + 0x48) = entities[1];
    assert(!wildlife_replay_owner(component_bytes));
    for (int i = 0; i <= WAYS; ++i) wildlife_replay_end(&slots[i]);
    *(Object *)(component_bytes + 0x48) = entities[WAYS];
    assert(!wildlife_replay_owner(component_bytes));
    free(candidates);
}

static void test_installed_replay(const char *path)
{
    HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                              NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    assert(file != INVALID_HANDLE_VALUE);
    HANDLE mapping = CreateFileMappingW(file, NULL, PAGE_READONLY | SEC_IMAGE_NO_EXECUTE, 0, 0, NULL);
    assert(mapping);
    Object stock = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
    Object image = VirtualAlloc(NULL, 0x2110000, MEM_RESERVE, PAGE_NOACCESS);
    assert(stock && image);
    Object shader_type_site = VirtualAlloc(image + 0x95a000, 0x1000, MEM_COMMIT, PAGE_READWRITE);
    Object owner = VirtualAlloc(image + 0x9af000, 0x1000, MEM_COMMIT, PAGE_READWRITE);
    Object update = VirtualAlloc(image + 0x9b0000, 0x1000, MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    Object dispatcher = VirtualAlloc(image + 0x9b6000, 0x1000, MEM_COMMIT, PAGE_READWRITE);
    Object names = VirtualAlloc(image + 0x9bb000, 0x1000, MEM_COMMIT, PAGE_READWRITE);
    assert(shader_type_site && owner && update && dispatcher && names);
    memcpy(shader_type_site, stock + 0x95a000, 0x1000);
    memcpy(owner, stock + 0x9af000, 0x1000);
    memcpy(update, stock + 0x9b0000, 0x1000);
    memcpy(dispatcher, stock + 0x9b6000, 0x1000);
    memcpy(names, stock + 0x9bb000, 0x1000);
    assert(MH_Initialize() == MH_OK);
    const unsigned site = 0x9b05c0;
    image[0x95a88c] ^= 1; /* The native lookup references a different component type. */
    assert(!install_wildlife_replay(image));
    assert(!wildlife_shader_type && !queue_wildlife_replay && image[site] == stock[site]);
    image[0x95a88c] ^= 1;
    image[site] ^= 1;
    assert(!install_wildlife_replay(image));
    image[site] ^= 1;
    assert(install_wildlife_replay(image));
    assert(wildlife_shader_type == image + 0x210d060);
    assert(image[site] == 0xe9);
    assert((Object)wildlife_replay_refresh.call == image + 0x9b03b0 &&
           wildlife_replay_refresh.adjustment == 0 && (Object)queue_wildlife_replay == image + 0x9b65e0);
    memcpy(image + 0x9b05e9, "\xb0\x01\xc3", 3); /* Output submitted. */
    memcpy(image + 0x9b06ad, "\x31\xc0\xc3", 3); /* Stable output skipped. */
    assert(FlushInstructionCache(GetCurrentProcess(), update, 0x1000));
    installed_site = (void (*)(void))(image + 0x9b05ae);
    test_replay();
    installed_site = NULL;
    assert(MH_Uninitialize() == MH_OK && !memcmp(image + site, stock + site, 8));
    assert(VirtualFree(image, 0, MEM_RELEASE) && UnmapViewOfFile(stock));
    assert(CloseHandle(mapping) && CloseHandle(file));
    puts("Steam replay signature, installed hook and native register/frame continuations passed.");
}

int main(int argc, char **argv)
{
    test_replay();
    test_owner_reuse();
    if (argc > 1) test_installed_replay(argv[1]);
    puts("Wildlife per-mesh shader replay tests passed.");
    return 0;
}
