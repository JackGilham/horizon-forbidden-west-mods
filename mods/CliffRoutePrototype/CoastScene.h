/* The coastal handholds belong to scene 1:49817 on Steam 1.5.80.0.
   Its original 30 m activation radius stops short of the photographed cliff.
   Prepare both radii before the game initializes the freshly loaded scene. */
static void prepare_coast_scene(const Group *g)
{
    enum { group_size = 84610, scene_index = 49817 };
    static const BYTE scene_id[16] = {
        0x79,0x95,0x39,0x69,0x58,0xdc,0x49,0xbf,0x8b,0xfd,0xe1,0x5f,0xba,0xf1,0x8d,0x79
    };
    static SRWLOCK lock = SRWLOCK_INIT;
    if (!g || !g->objects || g->length != group_size || g->capacity < g->length)
        return;
    BYTE *scene = g->objects[scene_index];
    if (!scene || memcmp(scene + 8, scene_id, sizeof scene_id))
        return;
    if (*(const void **)scene != (BYTE *)GetModuleHandleW(NULL) + 0x18c6cf8 ||
        memcmp(scene + 0x168, scene_id, sizeof scene_id)) {
        write_mod_status("Skipped coastal scene: stock scene identity did not match.\r\n", TRUE);
        return;
    }

    float *encounter_radius = (float *)(scene + 0x2bc);
    float *activation_radius = (float *)(scene + 0x2c0);
    AcquireSRWLockExclusive(&lock);
    if (*encounter_radius == 20.0f && *activation_radius == 30.0f) {
        *encounter_radius = 110.0f;
        *activation_radius = 125.0f;
        write_mod_status("Extended coastal climbing scene to 110 m encounter and 125 m activation.\r\n", TRUE);
    } else if (*encounter_radius != 110.0f || *activation_radius != 125.0f) {
        write_mod_status("Skipped coastal scene: stock streaming radii did not match.\r\n", TRUE);
    }
    ReleaseSRWLockExclusive(&lock);
}
