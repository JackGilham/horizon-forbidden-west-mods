#include "../ExtendedFocus/PulseHighlights.c"
#undef NDEBUG
#include <assert.h>
#include <stddef.h>
#include <stdio.h>

/* Supply the register and frame values the Steam evaluator has at the
   branch. Its two continuations only report where the real gate sent us. */
typedef struct {
    const BYTE *resource;
    const double *origin;
    double planar_squared, target_z;
    float radius;
    BYTE mode, underwater, hit;
} Sample;

enum Route { OutsideWave, StockWaveHit, EarlyTriggerCheck };
static void (*gate_under_test)(void) __attribute__((used));

_Static_assert(offsetof(Sample, planar_squared) == 16 && offsetof(Sample, radius) == 32 &&
               offsetof(Sample, hit) == 38, "test frame layout");

static __attribute__((naked)) void stock_branch(void)
{
    __asm__("movzbl 0x78(%rbp), %eax\n ret");
}

static __attribute__((naked)) void early_check(void)
{
    /* The genuine detector-hit byte must still be zero on this path. */
    __asm__("movzbl 0x78(%rbp), %eax\n add $2, %eax\n ret");
}

static __attribute__((naked)) enum Route run_gate(const Sample *s __attribute__((unused)))
{
    __asm__("push %rbp\n push %rdi\n push %r13\n push %r14\n"
            "sub $0x218, %rsp\n movaps %xmm7, 0x1f0(%rsp)\n"
            "lea 0xc0(%rsp), %rbp\n"
            "mov (%rcx), %r14\n mov 8(%rcx), %rax\n mov %rax, 0x60(%rbp)\n"
            "cvtsd2ss 16(%rcx), %xmm7\n mov 24(%rcx), %rax\n mov %rax, -0x98(%rbp)\n"
            "mov 32(%rcx), %eax\n mov %eax, 0x70(%rbp)\n"
            "movzbl 36(%rcx), %edi\n movzbl 37(%rcx), %eax\n mov %al, 0x68(%rbp)\n"
            "movzbl 38(%rcx), %eax\n mov %al, 0x78(%rbp)\n xor %r13d, %r13d\n"
            "call *gate_under_test(%rip)\n"
            "movaps 0x1f0(%rsp), %xmm7\n add $0x218, %rsp\n"
            "pop %r14\n pop %r13\n pop %rdi\n pop %rbp\n ret");
}

static void test_routes(void)
{
    BYTE resource[0x40] = {0};
    double origin[3] = {215., 180., 320.};
    memcpy(resource + 8, &wildlife, sizeof wildlife);
    resource[0x29] = 1;
    /* Recorded miss: the animal was near 97 m and the quick wave's final
       measured radius was 103.71 m. Warm the real test far ahead of the wave
       and leave the real hit on the normal branch when the wave arrives. */
    Sample sample = {resource, origin, 97. * 97., 320., 2.50f, 1, 0, 0};
    assert(run_gate(&sample) == EarlyTriggerCheck);
    sample.radius = 3.69f;
    assert(run_gate(&sample) == EarlyTriggerCheck);
    sample.radius = 103.71f; sample.hit = 1;
    assert(run_gate(&sample) == StockWaveHit);
    sample.hit = 0; sample.radius = 0;
    assert(run_gate(&sample) == OutsideWave);
    sample.radius = -1;
    assert(run_gate(&sample) == OutsideWave);
    sample.radius = NAN;
    assert(run_gate(&sample) == OutsideWave);
    sample.radius = 1; sample.mode = 0;
    assert(run_gate(&sample) == OutsideWave);
    sample.mode = 1; resource[0x29] = 0;
    assert(run_gate(&sample) == OutsideWave);
    resource[0x29] = 1;
    resource[8] ^= 1;
    assert(run_gate(&sample) == OutsideWave);
    resource[8] ^= 1; resource[23] ^= 1;
    assert(run_gate(&sample) == OutsideWave);
    resource[23] ^= 1;

    sample.target_z = origin[2] + 100.;
    assert(run_gate(&sample) == OutsideWave);
    sample.underwater = 1;
    assert(run_gate(&sample) == EarlyTriggerCheck);
    sample.target_z = origin[2] - 260.;
    assert(run_gate(&sample) == OutsideWave);
    sample.target_z = NAN;
    assert(run_gate(&sample) == OutsideWave);
    sample.target_z = origin[2]; sample.planar_squared = NAN;
    assert(run_gate(&sample) == OutsideWave);
    sample.planar_squared = 251. * 251.;
    assert(run_gate(&sample) == OutsideWave);
    sample.underwater = 0; sample.planar_squared = 127. * 127.;
    assert(run_gate(&sample) == OutsideWave);
    sample.planar_squared = 125. * 125.;
    assert(run_gate(&sample) == EarlyTriggerCheck);
    sample.hit = 1; sample.resource = NULL;
    assert(run_gate(&sample) == StockWaveHit);
    sample.hit = 0;
    assert(run_gate(&sample) == OutsideWave);

    BYTE object[0x40] = {0};
    object[0x29] = 1;
    object[8] = 0xd2;
    object[23] = 0x94;
    sample.resource = object;
    assert(run_gate(&sample) == OutsideWave);
    remember_object_profile(object);
    assert(run_gate(&sample) == EarlyTriggerCheck);
    object[23] ^= 1;
    assert(run_gate(&sample) == OutsideWave);
    remember_object_profile(object);
    assert(run_gate(&sample) == EarlyTriggerCheck);
    sample.resource = resource;
    memset(object_profiles, 0, sizeof object_profiles);
}

static void test_installed_branch(const char *filename)
{
    HANDLE file = CreateFileA(filename, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                              NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    assert(file != INVALID_HANDLE_VALUE);
    HANDLE mapping = CreateFileMappingW(file, NULL, PAGE_READONLY | SEC_IMAGE_NO_EXECUTE, 0, 0, NULL);
    assert(mapping);
    BYTE *stock = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
    BYTE *image = VirtualAlloc(NULL, 0x1079000, MEM_RESERVE, PAGE_NOACCESS);
    assert(stock && image);
    BYTE *caller = VirtualAlloc(image + 0x1070000, 0x1000, MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    BYTE *pages = VirtualAlloc(image + 0x1077000, 0x2000, MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    assert(caller && pages);
    memcpy(caller, stock + 0x1070000, 0x1000);
    memcpy(pages, stock + 0x1077000, 0x2000);
    assert(!install_pulse_trigger(image, 126, 250));
    assert(MH_Initialize() == MH_OK);
    image[0x1077fee] ^= 1;
    assert(!install_pulse_trigger(image, 126, 250));
    image[0x1077fee] ^= 1;
    assert(install_pulse_trigger(image, 126, 250));
    assert(image[0x10780e8] == 0xe9);
    assert(!memcmp(image + 0x1077db0, stock + 0x1077db0, 6));

    /* The original trampoline takes an actual wave hit to the native check,
       and an out-of-wave stock miss to the skip destination. Substitute only
       their bodies, after installation has verified the original bytes. */
    memcpy(image + 0x10780f2, "\x0f\xb6\x45\x78\xf7\xd8\x83\xc0\x02\xc3", 10);
    memcpy(image + 0x1078224, "\x31\xc0\xc3", 3);
    assert(FlushInstructionCache(GetCurrentProcess(), pages, 0x2000));
    gate_under_test = (void (*)(void))(image + 0x10780e8);
    test_routes();
    assert(MH_Uninitialize() == MH_OK);
    assert(!memcmp(image + 0x10780e8, stock + 0x10780e8, 10));
    assert(!memcmp(image + 0x1077db0, stock + 0x1077db0, 6));
    assert(VirtualFree(image, 0, MEM_RELEASE) && UnmapViewOfFile(stock));
    assert(CloseHandle(mapping) && CloseHandle(file));
    puts("Steam evaluator signature, MinHook installation and trampoline continuations passed.");
}

int main(int argc, char **argv)
{
    gate_under_test = pulse_trigger_gate;
    pulse_trigger_original = (void *)stock_branch;
    pulse_trigger_check = (void *)early_check;
    pulse_trigger_range_sq[0] = 126. * 126.;
    pulse_trigger_range_sq[1] = 250. * 250.;
    test_routes();
    if (argc == 2) test_installed_branch(argv[1]);
    puts("Wildlife and environmental object trigger timing, distance, profile matching and native wave routing passed.");
}
