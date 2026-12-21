#pragma once
#include "Build.h"
#include "PartCatalogue.h"

_Static_assert(ARRAYSIZE(lab_frames) == MACHINE_LAB_COUNT, "Regenerate the Machine Lab parts catalogue");

/* 1.5.80.0 Destructibility.EnablePart. The exported path takes the model
   lock, changes protection, updates the model and sends the part event.
   All references below are borrowed only for this game-thread call. */
static void (*enable_part)(BYTE *, BYTE *, BYTE, BYTE);

static bool init_assembly(BYTE *game)
{
    if (*(BYTE **)(game+0x18ac740)!=game+0x930080 || *(BYTE **)(game+0x18aca08)!=game+0x930070 ||
        *(BYTE **)(game+0x18acaf8)!=game+0x932c00 ||
        memcmp(game+0x93f6c0,"\x48\x85\xc9\x0f\x84\xfa\x01\x00\x00\x44\x88\x4c\x24\x20",14) ||
        memcmp(game+0x93f7b6,"\x48\x8b\x85\xe0\x00\x00\x00\x48\x83\xc0\x30\x4c\x39\x00",14) ||
        memcmp(game+0x93696b,"\x48\x8b\x81\xe0\x00\x00\x00\x46\x3a\x44\x30\x2c",12)) return false;
    for (size_t i=0; i<MACHINE_LAB_COUNT; ++i) {
        const LabFrame *frame=&lab_frames[i];
        if (memcmp(frame->setup,machine_lab_catalogue[i].setup_uuid,16) ||
            frame->count>LAB_PART_LIMIT || (size_t)frame->first+frame->count>ARRAYSIZE(lab_pieces)) return false;
    }
    enable_part=(void *)(game+0x93f6c0);
    return true;
}

typedef enum { FIT_WAIT, FIT_DONE, FIT_MISMATCH, FIT_REFUSED, FIT_LOST } FitResult;
static bool same_build_entity(BYTE *entity);

typedef struct {
    BYTE *body, *model, *rows;
    int count, first;
} LiveParts;

static bool live_parts(BYTE *game, BYTE *entity, const LabFrame *frame, LiveParts *out)
{
    BYTE *body=*(BYTE **)(entity+0xd0), *model=*(BYTE **)(entity+0xc8);
    BYTE *attachment=*(BYTE **)(entity+0x78);
    if ((attachment && !attachment[0x31]) || !model || *(BYTE **)(model+0x48)!=entity ||
        !body || *(BYTE **)body!=game+0x18ac740 || *(BYTE **)(body+0x48)!=entity ||
        (*(DWORD *)(entity+0x98)&0x80000000)) return false;
    BYTE *resource=*(BYTE **)(body+0x30);
    if (!resource || *(BYTE **)resource!=game+0x18aca08 || memcmp(resource+8,frame->resource,16)) return false;
    int n=*(int *)(body+0xd8), first=*(int *)(body+0xe8), meshes=*(int *)(model+0x58);
    BYTE *rows=*(BYTE **)(body+0xe0);
    if (!rows || n<1 || n>1024 || n>*(int *)(body+0xdc) || first<0 || meshes<n ||
        first>meshes-n || meshes>4096 || !*(BYTE **)(model+0x60)) return false;
    *out=(LiveParts){body,model,rows,n,first};
    return true;
}

#include "Donors.h"

static FitResult fit_locked(BYTE *game, BYTE *entity, const LabFrame *frame, const LabBuild *build)
{
    LiveParts live;
    if (!live_parts(game,entity,frame,&live)) return FIT_WAIT;
    if (has_donors(build) && (!rig_ready(game,&live) || !presentation_ready(entity,live.model))) return FIT_WAIT;
    /* Never assume row order. Check every requested UUID before the first
       change, even if the machine has an unexpected or incomplete loadout. */
    int positions[LAB_PART_LIMIT];
    for (int i=0;i<frame->count;++i) {
        if (!edited_slot(build,i)) continue;
        const LabPiece *piece=&lab_pieces[frame->first+i];
        positions[i]=-1;
        for (int j=0;j<live.count;++j) {
            BYTE *row=live.rows+j*0x58, *part=*(BYTE **)(row+0x30);
            if (!part || memcmp(part+8,piece->id,16)) continue;
            if (positions[i]>=0 || *(BYTE **)part!=game+0x18acaf8 || part[0x20]!=piece->fitted ||
                *(BYTE **)(part+0x98)) return FIT_MISMATCH;
            if (!*(BYTE **)row) return FIT_WAIT;
            if (!piece->fitted && *(BYTE **)row!=*(BYTE **)(part+0x50)) return FIT_MISMATCH;
            if (build->donor[i]) {
                BYTE ids[16*MAX_HOST_TAGS];
                ModelTags tags={0,MAX_HOST_TAGS,ids};
                if (!swap_ready(game,&live,j,piece,&lab_donors[build->donor[i]-1],swaps.models[i],&tags))
                    return FIT_MISMATCH;
            }
            positions[i]=j;
        }
        if (positions[i]<0) return FIT_MISMATCH;
    }
    /* Do not carry a pointer into a mutable array across a native callback.
       Check the resulting destructibility AND model flags before reporting success. */
    /* Vacate shared mounts before enabling an alternate sac. */
    for (int pass=0;pass<4;++pass) {
        for (int i=0;i<frame->count;++i) {
            if (!edited_slot(build,i)) continue;
            const LabPiece *piece=&lab_pieces[frame->first+i];
            bool wanted=piece->fitted!=lab_changed(build,i);
            if (pass<2 && (!lab_changed(build,i) || pass!=(int)wanted)) continue;
            if (pass==2 && !build->donor[i]) continue;
            int j=positions[i];
            if (!live_parts(game,entity,frame,&live) || j>=live.count) return FIT_REFUSED;
            BYTE *row=live.rows+j*0x58, *part=*(BYTE **)(row+0x30);
            if (!part || *(BYTE **)part!=game+0x18acaf8 || memcmp(part+8,piece->id,16) ||
                !*(BYTE **)row) return FIT_REFUSED;
            if (pass<2) {
                if (wanted && *(BYTE **)row!=*(BYTE **)(part+0x50)) return FIT_REFUSED;
                if (row[0x2c]!=wanted) {
                    enable_part(live.body,part,wanted,0);
                    if (!same_build_entity(entity)) return FIT_LOST;
                    if (!live_parts(game,entity,frame,&live) || j>=live.count ||
                        live.rows[j*0x58+0x2c]!=wanted) return FIT_REFUSED;
                }
            } else if (pass==2) {
                if (!row[0x2c] || !(model_row(&live,j)[0x138]&4)) return FIT_REFUSED;
                FitResult result=replace_model(game,entity,&live,frame,j,i,&lab_donors[build->donor[i]-1]);
                if (result!=FIT_DONE) return result;
            } else {
                BYTE *mesh=model_row(&live,j);
                if (row[0x2c]!=wanted || ((mesh[0x138]&4)!=0)!=wanted) return FIT_REFUSED;
                if (build->donor[i] && (*(BYTE **)(mesh+0xc8)!=swaps.models[i] ||
                    memcmp(mesh+0xe0,part+0x40,16) || *(BYTE **)row!=*(BYTE **)(part+0x50))) return FIT_REFUSED;
            }
        }
    }
    return FIT_DONE;
}

static FitResult fit_parts(BYTE *game, BYTE *entity, const LabFrame *frame, const LabBuild *build)
{
    /* The native model operation uses this same recursive actor lock. */
    CRITICAL_SECTION *access=(void *)(entity+0x298);
    if (!TryEnterCriticalSection(access)) return FIT_WAIT;
    FitResult result=fit_locked(game,entity,frame,build);
    LeaveCriticalSection(access);
    return result;
}
