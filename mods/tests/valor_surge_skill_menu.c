#include "../ValorSurgeSwitcher/SkillMenu.c"
#undef NDEBUG
#include <assert.h>

/* Exercise startup rollback using isolated scratch pages, with no game loaded.
   Simulate a second writer changing one operand during a failed install. */
void test_skill_rollback(void)
{
    SIZE_T size = read_operands[1].offset + 1;
    Object scratch = VirtualAlloc(NULL, size, MEM_RESERVE, PAGE_NOACCESS);
    assert(scratch);
    image = scratch;
    DWORD old;
    for (size_t i = 0; i < ARRAYSIZE(read_operands); ++i) {
        DisplayOperand *operand = &read_operands[i];
        Object address = scratch + operand->offset;
        assert(VirtualAlloc(address, 1, MEM_COMMIT, PAGE_READWRITE));
        *address = 0x58;
        assert(VirtualProtect(address, 1, PAGE_READONLY, &old));
        assert(write_operand(operand, true) && *address == 0x68 && operand->touched);
        MEMORY_BASIC_INFORMATION info;
        assert(VirtualQuery(address, &info, sizeof info) && info.Protect == PAGE_READONLY);
    }
    Object first = scratch + read_operands[0].offset;
    assert(VirtualProtect(first, 1, PAGE_READWRITE, &old));
    *first = 0x42;
    skill_menu_remove();
    assert(!skill_menu_enabled() && image == scratch && *first == 0x42 && read_operands[0].touched);
    assert(scratch[read_operands[1].offset] == 0x58 && !read_operands[1].touched);
    *first = 0x68;
    skill_menu_remove();
    assert(!image && !read_operands[0].touched && *first == 0x58);
    MEMORY_BASIC_INFORMATION info;
    assert(VirtualQuery(first, &info, sizeof info) && info.Protect == PAGE_READONLY);
    assert(VirtualFree(scratch, 0, MEM_RELEASE));
}
