#ifndef EXTENDED_FOCUS_PULSE_TRIGGER_H
#define EXTENDED_FOCUS_PULSE_TRIGGER_H

static void *pulse_trigger_original __attribute__((used));
static void *pulse_trigger_check __attribute__((used));
static double pulse_trigger_range_sq[2] __attribute__((used));

/* The object graph identifies its target resource when it starts. Keep UUIDs,
   never pointers into streamed groups. Publish the first word last; the x64
   gate only reads these append-only slots. A full bucket falls back to stock. */
typedef struct { uint64_t first, last; } TriggerProfile;
static TriggerProfile object_profiles[1024][8] __attribute__((used));
static SRWLOCK profile_lock;

static void remember_object_profile(const BYTE *resource)
{
    if (!resource || !resource[0x29]) return;
    TriggerProfile id;
    memcpy(&id, resource + 8, sizeof id);
    if (!id.first) return;
    TriggerProfile *bucket = object_profiles[id.first & 1023];
    for (unsigned i = 0; i < 8; ++i) {
        uint64_t first = __atomic_load_n(&bucket[i].first, __ATOMIC_ACQUIRE);
        if (!first) break;
        if (first == id.first && bucket[i].last == id.last) return;
    }
    AcquireSRWLockExclusive(&profile_lock);
    for (unsigned i = 0; i < 8; ++i) {
        if (bucket[i].first == id.first && bucket[i].last == id.last) break;
        if (!bucket[i].first) {
            bucket[i].last = id.last;
            __atomic_store_n(&bucket[i].first, id.first, __ATOMIC_RELEASE);
            break;
        }
    }
    ReleaseSRWLockExclusive(&profile_lock);
}

/* Steam 1.5.80.0. This branch is reached after native broad-phase and target
   validity checks. Full Focus goes straight to the native collision-trigger
   check. Quick pulses normally wait until the wave has reached the target.
   Allow in-range wildlife and registered object targets to enter it early. The stock
   code still owns the subscription, the comparison, the wave hit and its event.
   Never change the real wave-hit byte at [rbp+0x78]. */
static __attribute__((naked)) void pulse_trigger_gate(void)
{
    __asm__(
        "cmpb %r13b, 0x78(%rbp)\n jne 4f\n"
        "cmpb $1, %dil\n jne 4f\n"
        "test %r14, %r14\n jz 4f\n"
        "cmpb $0, 0x29(%r14)\n je 4f\n"
        "push %rax\n"
        /* Positive finite IEEE float, including positive subnormals. */
        "mov 0x70(%rbp), %eax\n dec %eax\n cmp $0x7f7fffff, %eax\n jae 3f\n"
        /* xmm7 holds planar distance squared; [rbp-0x98] is the target Z
           sampled by the game under its pose lock in this iteration. */
        "sub $32, %rsp\n movups %xmm0, (%rsp)\n movups %xmm1, 16(%rsp)\n"
        "mov 0x60(%rbp), %rax\n movsd -0x98(%rbp), %xmm0\n"
        "subsd 16(%rax), %xmm0\n mulsd %xmm0, %xmm0\n"
        "cvtss2sd %xmm7, %xmm1\n addsd %xmm1, %xmm0\n"
        "lea pulse_trigger_range_sq(%rip), %rax\n"
        "cmpb $0, 0x68(%rbp)\n je 1f\n add $8, %rax\n"
        "1: movsd (%rax), %xmm1\n ucomisd %xmm0, %xmm1\n"
        "movups (%rsp), %xmm0\n movups 16(%rsp), %xmm1\n lea 32(%rsp), %rsp\n"
        "jb 3f\n"
        "mov 8(%r14), %rax\n cmp wildlife(%rip), %rax\n jne 5f\n"
        "mov 16(%r14), %rax\n cmp wildlife+8(%rip), %rax\n je 2f\n"
        "5: push %rcx\n push %rdx\n"
        "mov 8(%r14), %rdx\n mov %edx, %eax\n and $1023, %eax\n shl $7, %eax\n"
        "lea object_profiles(%rip), %rcx\n add %rax, %rcx\n lea 128(%rcx), %rax\n"
        "6: cmpq $0, (%rcx)\n je 8f\n cmp (%rcx), %rdx\n jne 7f\n"
        "push %rdx\n mov 16(%r14), %rdx\n cmp 8(%rcx), %rdx\n pop %rdx\n je 9f\n"
        "7: add $16, %rcx\n cmp %rax, %rcx\n jne 6b\n"
        "8: pop %rdx\n pop %rcx\n jmp 3f\n"
        "9: pop %rdx\n pop %rcx\n"
        "2: pop %rax\n jmp *pulse_trigger_check(%rip)\n"
        "3: pop %rax\n"
        "4: jmp *pulse_trigger_original(%rip)\n");
}

static BOOL install_pulse_trigger(Object image, float land_range, float water_range)
{
    /* Check the instructions that supply our frame, pose, planar distance,
       mode and real hit byte, and both destinations of the original branch. */
#define TRIGGER_SITE(rva, bytes) {rva, sizeof(bytes) - 1, bytes}
    static const struct { unsigned rva, size; const char *bytes; } signatures[] = {
        TRIGGER_SITE(0x1077db0, "\x48\x8b\xc4\x4c\x89\x48\x20\x4c\x89\x40\x18\x88\x50\x10\x55\x57\x48\x8d\x68\xc8"),
        TRIGGER_SITE(0x1077dc4, "\x48\x81\xec\x28\x01\x00\x00"),
        TRIGGER_SITE(0x1077e8f, "\x0f\xb6\x7d\x48"),
        TRIGGER_SITE(0x1077f3a, "\xc4\xc1\x7b\x10\x86\xe8\x00\x00\x00\xc4\xc1\x78\x10\xb6\xd8\x00\x00\x00\xc5\xfb\x11\x44\x24\x68"),
        TRIGGER_SITE(0x1077f60, "\x48\x8b\x45\x60"),
        TRIGGER_SITE(0x1077f97, "\x4c\x8b\x70\x30"),
        TRIGGER_SITE(0x1077fee, "\xc5\xf0\x58\xf8"),
        TRIGGER_SITE(0x1077ffa, "\x88\x4d\x78"),
        TRIGGER_SITE(0x10780da, "\x45\x84\xe4\x0f\x84\xdf\x00\x00\x00\x40\x84\xff\x74\x0a\x44\x38\x6d\x78\x0f\x84\x32\x01\x00\x00\x45\x38\x6e\x29"),
        TRIGGER_SITE(0x10781b5, "\x88\x5e\x17\x84\xdb\x75\x14\x44\x88\x6d\x78\xeb\x0e"),
        TRIGGER_SITE(0x1078224, "\x45\x0f\xb6\xf5"),
        TRIGGER_SITE(0x1078255, "\x44\x88\x74\x24\x68\xe8\x21\x36\x8d\xff\x44\x88\x76\x13"),
        TRIGGER_SITE(0x1078397, "\x80\x7e\x14\x00\x0f\xb6\x5d\x78\x75\x31\x84\xdb\x74\x2d")
    };
#undef TRIGGER_SITE
    for (size_t i = 0; i < ARRAYSIZE(signatures); ++i) {
        if (memcmp(image + signatures[i].rva, signatures[i].bytes, signatures[i].size))
            return FALSE;
    }
    Object site = image + 0x10780e8;
    pulse_trigger_range_sq[0] = (double)land_range * land_range;
    pulse_trigger_range_sq[1] = (double)water_range * water_range;
    pulse_trigger_check = image + 0x10780f2;
    if (MH_CreateHook(site, (LPVOID)pulse_trigger_gate, &pulse_trigger_original) != MH_OK)
        return FALSE;
    if (MH_EnableHook(site) != MH_OK) {
        MH_RemoveHook(site);
        return FALSE;
    }
    return TRUE;
}

#endif
