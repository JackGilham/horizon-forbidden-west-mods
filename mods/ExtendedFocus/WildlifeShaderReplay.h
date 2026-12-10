#ifndef EXTENDED_FOCUS_WILDLIFE_SHADER_REPLAY_H
#define EXTENDED_FOCUS_WILDLIFE_SHADER_REPLAY_H

static Object wildlife_shader_type;
static void *wildlife_replay_original __attribute__((used));
typedef struct { void (*call)(Object rep); intptr_t adjustment; } WildlifeReplayRefresh;
_Static_assert(sizeof(WildlifeReplayRefresh) == 16, "Steam shader refresh command");
static WildlifeReplayRefresh wildlife_replay_refresh;
static void (*queue_wildlife_replay)(Object shader, const WildlifeReplayRefresh *cmd);

/* The native scalar setter sends this same command after writing a record.
   On a handoff that leaves the records untouched, enqueue the refresh alone.
   The engine handles the render-thread transfer and the render object's lifetime. */
static void refresh_wildlife_replay(Object entity)
{
    if (!entity || !queue_wildlife_replay || !wildlife_shader_type) return;
    Object shader = component(entity, wildlife_shader_type);
    if (shader && ptr(shader, 0x48) == entity)
        queue_wildlife_replay(shader, &wildlife_replay_refresh);
}

static void __attribute__((used, noinline)) apply_wildlife_replay(
    Object rep, Object bucket, Object record, float *evaluated, BYTE *changed)
{
    static const char name[] = "ComponentsHighlight";
    Object shader = ptr(rep, 0x20);
    if (!shader || *(DWORD *)(bucket + 0x18) != 0x85f3e0ccu || record[0x51] != 2)
        return;
    int mesh = *(int *)(record + 0x58);
    if (mesh < -1) return;
    Object key = ptr(bucket, 0);
    if (!key || *(int *)(key - 8) != sizeof name - 1 || memcmp(key, name, sizeof name - 1))
        return;

    if (!pulse_visual_owner(shader, mesh == -1)) return;
    if (!(evaluated[0] >= 1.0f)) evaluated[0] = 1.0f;
    /* The saved dirty flag forces one final submission of the native
       value after handoff even if the stock curve has already settled. */
    *changed = 1;
}

/* The evaluator's scratch vector and changed flag are render-frame locals.
   BL already carries the native animation resubscription decision. Change
   only this binding's output and dirty flag, leaving the actor free to sleep.
   R13 is the variable bucket, R15 the current record and CL its changed flag.
   Reuse the evaluator's aligned outgoing argument area, then reload ECX before
   the displaced binding-version load and comparison. */
static __attribute__((naked)) void wildlife_replay_gate(void)
{
    __asm__(
        "cmpl $0x85f3e0cc, 0x18(%r13)\n jne 1f\n"
        "cmpb $2, 0x51(%r15)\n jne 1f\n"
        "cmpl $-1, 0x58(%r15)\n jl 1f\n"
        "mov 0xd0(%rsp), %rcx\n"
        "mov %r13, %rdx\n mov %r15, %r8\n"
        "lea 0x60(%rsp), %r9\n lea 0xe0(%rsp), %rax\n mov %rax, 0x20(%rsp)\n"
        "call apply_wildlife_replay\n"
        "movzbl 0xe0(%rsp), %ecx\n"
        "1: jmp *wildlife_replay_original(%rip)\n");
}

static BOOL install_wildlife_replay(Object image)
{
#define REPLAY_SITE(rva, bytes) {rva, sizeof(bytes) - 1, bytes}
    static const struct { unsigned rva, size; const char *bytes; } sites[] = {
        /* Shader component lookup, component owner and entity model. */
        REPLAY_SITE(0x95a889, "\x48\x8d\x15\xd0\x27\x7b\x01\x48\x81\xc1\xa0\x00\x00\x00\xe8\x94\xf9\xf9\xff"),
        REPLAY_SITE(0x9af923, "\x48\x8d\x78\x48"),
        REPLAY_SITE(0x9af938, "\x48\x8b\x07\x48\x8b\x88\xc8\x00\x00\x00"),
        /* The stock scalar setter's command, binding reset and scheduling. */
        REPLAY_SITE(0x9afab0, "\x44\x89\x7c\x24\x28\x48\x8d\x05\xf4\x08\x00\x00\x48\x89\x44\x24\x20\x48\x8d\x54\x24\x20"
                              "\xc5\xf8\x10\x44\x24\x20\x49\x8b\xce\xc5\xf9\x7f\x44\x24\x20\xe8\x06\x6b\x00\x00"),
        REPLAY_SITE(0x9b0402, "\xc6\x40\x04\x00\x48\x83\xc0\x0c"),
        REPLAY_SITE(0x9b043c, "\x49\x8b\x4a\x28\x8b\x81\xa8\x01\x00\x00\x0f\xba\xf0\x1c\x0f\xba\xe8\x1b\x89\x81\xa8\x01\x00\x00\xc3"),
        REPLAY_SITE(0x9b65e0, "\x41\x56\x48\x83\xec\x50\x4c\x8b\xc2\x4c\x8b\xf1\x48\x8b\x51\x40\x48\x85\xd2"),
        /* Frame setup, component, variable bucket, record and evaluator outputs. */
        REPLAY_SITE(0x9b0460, "\x48\x89\x4c\x24\x08\x53\x56\x57\x48\x81\xec\xb0\x00\x00\x00"),
        REPLAY_SITE(0x9b0476, "\x48\x8b\x41\x28\x48\x8b\xf9\x48\x89\x44\x24\x38"),
        REPLAY_SITE(0x9b048d, "\x4c\x8b\x47\x20\x48\x8d\x43\x10\x49\x83\xc0\x50"),
        REPLAY_SITE(0x9b0530, "\x4c\x63\xeb\x48\x8b\xc8\x49\xc1\xe5\x05\x4d\x03\x28"),
        REPLAY_SITE(0x9b0574, "\x48\x8d\x84\x24\xe0\x00\x00\x00\x4d\x8b\x7d\x10\x48\x8b\x54\x24\x48\x4d\x03\xfc"
                              "\x48\x8b\x8c\x24\xd0\x00\x00\x00\x4d\x8b\xc7\x48\x89\x44\x24\x28\x4c\x8d\x4d\x04"
                              "\x48\x8d\x44\x24\x60\x4c\x03\xce\x48\x89\x44\x24\x20\xe8\xf2\x01\x00\x00"
                              "\x0f\xb6\x8c\x24\xe0\x00\x00\x00\x84\xdb"),
        /* Binding replay on the current or previous changed flag, scalar
           dispatch, final material write and resubscription for animation. */
        REPLAY_SITE(0x9b05b6, "\x84\xdb\x75\x04\x84\xc9\x74\x02\xb3\x01\x8b\x44\x2e\x08\x41\x39\x47\x0c\x75\x13"
                              "\x84\xc9\x75\x0f\x38\x4c\x2e\x05\x75\x09\x40\x84\xff\x0f\x84\xd0\x00\x00\x00\x88\x4c\x2e\x05"),
        REPLAY_SITE(0x9b05fd, "\x41\x0f\xb6\x47\x51\x83\xf8\x05"),
        REPLAY_SITE(0x9b066a, "\x41\xb9\x01\x00\x00\x00\xeb\x16"),
        REPLAY_SITE(0x9b0688, "\x48\x8b\x4c\x24\x38\x4c\x8d\x44\x24\x60\x40\x88\x7c\x24\x20\xe8\x24\x3d\xfd\xff\x41\x83\x7f\x58\xff"),
        REPLAY_SITE(0x9b0748, "\x48\x8b\x74\x24\x38\x8b\x46\x34\xc1\xe8\x08\xa8\x01\x74\x14\x8b\x86\xa8\x01\x00\x00\x0f\xba\xf0\x1c\x0f\xba\xe8\x1b\x89\x86\xa8\x01\x00\x00"),
        REPLAY_SITE(0x9b0780, "\x6a\x06\x9b\x00"),
        /* Native dictionary key hash, string pointer and length. */
        REPLAY_SITE(0x9bb6f6, "\x81\xcf\x00\x00\x00\x80\x49\x8b\x14\x24"),
        REPLAY_SITE(0x9bb771, "\x41\x8b\x4a\x18\x23\xc1\x3b\xc6\x7f\x5b\x3b\xcf\x75\x3c\x49\x8b\x02\x48\x63\x68\xf8\x41\x3b\x6e\x08")
    };
#undef REPLAY_SITE
    for (size_t i = 0; i < ARRAYSIZE(sites); ++i) {
        if (memcmp(image + sites[i].rva, sites[i].bytes, sites[i].size))
            return FALSE;
    }
    Object site = image + 0x9b05c0;
    if (MH_CreateHook(site, (LPVOID)wildlife_replay_gate, &wildlife_replay_original) != MH_OK)
        return FALSE;
    if (MH_EnableHook(site) != MH_OK) {
        MH_RemoveHook(site);
        return FALSE;
    }
    wildlife_shader_type = image + 0x210d060;
    wildlife_replay_refresh.call = (void *)(image + 0x9b03b0);
    queue_wildlife_replay = (void *)(image + 0x9b65e0);
    return TRUE;
}

#endif
