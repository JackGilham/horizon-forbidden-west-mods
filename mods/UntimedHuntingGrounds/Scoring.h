#pragma once

/* Both plug-ins use the same Full Stripes decision. Check the surrounding
   success and gold-resource guards separately from the branch displacement. */
enum { GOLD_DISTANCE = 0xe63e1c, LATE_FINISH = 15 };

static BOOL matches_hunting_scoring(const BYTE *game)
{
    static const BYTE success_gate[] = {0x80,0xfb,0x03,0x0f,0x85,0x3e,0x01,0x00,0x00};
    static const BYTE gold_resource[] = {0x4c,0x8b,0x80,0xc8,0,0,0,0x4d,0x85,0xc0,0x74,0x44};
    static const BYTE compare[] = {0xc5,0xf8,0x2f,0xc6,0x72};
    static const BYTE award[] = {0x48,0x8b,0x03,0xc7,0x40,0x48,0x03,0,0,0,0xe9,0xb7,0,0,0};
    return *(const BYTE *const *)(game + 0x1911618) == game + 0xe63d80 &&
           !memcmp(game + 0xe63dac, success_gate, sizeof success_gate) &&
           !memcmp(game + 0xe63de3, gold_resource, sizeof gold_resource) &&
           !memcmp(game + GOLD_DISTANCE - sizeof compare, compare, sizeof compare) &&
           !memcmp(game + GOLD_DISTANCE + 1, award, sizeof award);
}
