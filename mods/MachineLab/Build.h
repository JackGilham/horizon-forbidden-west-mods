#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/* A queued build is a value snapshot. Each set bit requests the opposite
   of the setup's initial state. Never change untouched, game-managed parts. */
enum { LAB_PART_LIMIT = 192, LAB_DONOR_COUNT = 5966, LAB_WEAPONS = 1, LAB_SYSTEMS, LAB_ARMOR };
typedef struct {
    uint64_t changed[LAB_PART_LIMIT / 64];
    uint64_t disarmed[LAB_PART_LIMIT / 64];
    uint16_t donor[LAB_PART_LIMIT]; /* One-based during this session. Zero uses the host model. */
    bool ride;
} LabBuild;
typedef struct {
    const char *name;
    char id[16];
    uint8_t category;
    bool fitted;
    uint8_t partner; /* 1-based, zero for an independent piece. */
    char model[16];
} LabPiece;
typedef struct {
    const char *name;
    char part[16], model[16], mesh[16];
    uint8_t machine, category;
} LabDonor;
typedef struct {
    char setup[16], resource[16];
    uint16_t first, count;
    char controller[16], override_id[16];
} LabFrame;

extern const LabPiece lab_pieces[];
extern const LabFrame lab_frames[];
extern const LabDonor lab_donors[];

static inline bool lab_changed(const LabBuild *build, int slot)
{
    return (build->changed[slot / 64] >> (slot % 64)) & 1;
}

static inline void lab_flip(LabBuild *build, int slot)
{
    build->changed[slot / 64] ^= UINT64_C(1) << (slot % 64);
}

static inline bool disarmed(const LabBuild *build, int slot)
{
    return (build->disarmed[slot/64] >> (slot%64)) & 1;
}

static inline void set_disarmed(LabBuild *build, int slot, bool off)
{
    uint64_t bit=UINT64_C(1)<<(slot%64);
    if (off) build->disarmed[slot/64]|=bit;
    else build->disarmed[slot/64]&=~bit;
}

static inline bool edited_slot(const LabBuild *build, int slot)
{
    return build->donor[slot] || lab_changed(build,slot);
}

static inline int lab_changes(const LabBuild *build)
{
    int count = 0;
    for (int i=0;i<LAB_PART_LIMIT;++i) count+=edited_slot(build,i);
    return count;
}

static inline bool has_donors(const LabBuild *build)
{
    for (int i=0;i<LAB_PART_LIMIT;++i) if (build->donor[i]) return true;
    return false;
}

static inline bool rideable(const LabFrame *frame)
{
    static const char none[16]={0};
    return memcmp(frame->controller,none,16)!=0;
}

static inline bool valid_build(const LabFrame *frame, const LabBuild *build)
{
    if (!frame->count || frame->count>LAB_PART_LIMIT || (build->ride && !rideable(frame))) return false;
    for (int i=0;i<LAB_PART_LIMIT;++i) {
        if (disarmed(build,i) && !build->donor[i]) return false;
        if (!edited_slot(build,i)) continue;
        if (i>=frame->count) return false;
        const LabPiece *piece=&lab_pieces[frame->first+i];
        if (build->donor[i]) {
            if (build->donor[i]>LAB_DONOR_COUNT || piece->fitted==lab_changed(build,i)) return false;
            const LabDonor *donor=&lab_donors[build->donor[i]-1];
            if (!memcmp(piece->model,donor->model,16)) return false;
        }
        if (piece->partner && !piece->fitted && !lab_changed(build,piece->partner-1)) return false;
    }
    return true;
}
