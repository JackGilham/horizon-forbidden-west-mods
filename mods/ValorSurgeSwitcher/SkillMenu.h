#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef bool (*SkillMenuContains)(unsigned char *reward);
typedef bool (*SkillMenuToggle)(unsigned char *combat, unsigned char *reward);

/* Uses the game's ELanguage value. Unknown language IDs use English. */
const char *skill_menu_unequip_text(unsigned language);
bool skill_menu_matches(unsigned char *image, uintptr_t relocated_base);
bool skill_menu_prepare(unsigned char *image, SkillMenuContains contains, SkillMenuToggle toggle);
/* Enables the queued wheel, HUD and Skills hooks as one startup operation. */
bool skill_menu_enable(void);
bool skill_menu_enabled(void);
/* Undo startup work if setup of any part of the mod fails, before entering WinMain. */
void skill_menu_remove(void);
