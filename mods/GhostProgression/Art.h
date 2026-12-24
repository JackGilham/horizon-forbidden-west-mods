#pragma once
#include "Runtime.h"

/* The stock Skills page already loads every style, texture, shader and sound
   that Ghost Levels uses. Font styles precede colors so that a color wins. */
enum GhostArtItem {
    STYLE_TITLE, STYLE_CATEGORY, STYLE_NUMBER_LARGE, STYLE_NUMBER, STYLE_NUMBER_SMALL, STYLE_BODY, STYLE_STATUS,
    STYLE_BRIGHT, STYLE_SOFT, STYLE_DIM, STYLE_WARNING, STYLE_GAIN,
    STYLE_FIT, STYLE_QUIET_GRID, STYLE_COUNT,

    ART_NODE = STYLE_COUNT, ART_NODE_LOCKED, ART_NODE_LEARNED,
    ART_PAINT, ART_PAINT_2, ART_PAINT_3,
    ART_FOCUS_RING, ART_SKILL_POINT, ART_LEVEL_BAR, ART_CARD_PAINT,
    ART_CARD_SHADER, ART_RULE_SHADER,
    ART_SOUND_MOVE, ART_SOUND_ACCEPT, ART_SOUND_REFUND, ART_SOUND_BACK,
    ART_BACKDROP, ART_BACKDROP_LAST = ART_BACKDROP + 4,
    ART_COUNT
};

/* The pointers are borrowed from the live page. Retain any that you attach. */
typedef struct { GhostObject item[ART_COUNT]; int found; } GhostArt;
void ghost_find_art(GhostObject page_resource, GhostArt *art);
void ghost_find_icons(GhostObject actor, GhostObject icons[GHOST_STAT_COUNT]);
