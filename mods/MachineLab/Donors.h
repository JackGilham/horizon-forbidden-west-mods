#pragma once

/* 1.5.80.0. Destructibility's indexed model change takes a temporary
   ModelPart, preserves the enabled flag and rebuilds physics and tags.
   The outer ChangePartState path would also run foreign gameplay scripts. */
_Static_assert(ARRAYSIZE(lab_donors)==LAB_DONOR_COUNT && LAB_DONOR_COUNT<=UINT16_MAX, "Regenerate donors");
_Static_assert(MACHINE_LAB_COUNT<=UINT8_MAX, "Widen donor machine indices");
static struct {
    void (*init_resource)(BYTE *);
    void (*begin)(BYTE *,unsigned);
    void (*end)(BYTE *);
    void (*observe)(BYTE *,int,int,BYTE *);
    BYTE *waiting_model,*waiting_rep,*waiting_draw;
    bool settled;
    void (*init_row)(BYTE *);
    void (*fill_row)(BYTE *, BYTE *);
    void (*replace)(BYTE *, int, BYTE *, const void *);
    const char *problem;
    BYTE *models[LAB_PART_LIMIT]; /* Creator refs transfer to the donor leases at finish. */
} swaps;

static void init_swaps(BYTE *game)
{
    if (memcmp(game+0x2084ce,"\xf0\x0f\xc1\x41\x18\x25\xff\xff\x3f\x00",10) ||
        game[0x211c164]!=4 || *(BYTE **)(game+0x211c178)!=game+0xa50840 ||
        *(BYTE **)(game+0x211c180)!=game+0xa508a0 || *(BYTE **)(game+0x1853b28)!=game+0x25a520 ||
        *(BYTE **)(game+0x18c31f0)!=game+0xa65b40 ||
        *(BYTE **)(game+0x18acfb8)!=game+0x932f40 ||
        *(BYTE **)(game+0x18c1498)!=game+0xa48b80 || *(BYTE **)(game+0x1832ed0)!=game+0x358280 ||
        memcmp(game+0xa50950,"\x48\x8b\xc4\x48\x89\x48\x08\x55\x53\x57\x48\x8d\x68\xa1\x48\x81",16) ||
        memcmp(game+0xa4def0,"\xc5\xf8\x10\x1d\x28\x49\xf7\x00\xc5\xf8\x10\x25\x00\x4b\xf7\x00",16) ||
        memcmp(game+0xa4e200,"\x48\x89\x5c\x24\x08\x57\x48\x83\xec\x20\x48\x8b\xfa\x48\x8b\xd9",16) ||
        memcmp(game+0xa4e2a0,"\x0f\xb7\x40\x42\x66\xc1\xe8\x0f\x84\xc0\x74\x34",12) ||
        memcmp(game+0xa4e009,"\x48\x8b\x82\xc8\x00\x00\x00\x48\x85\xc0\x74\x04\xf0\xff\x40\x18",16) ||
        memcmp(game+0x936d1a,"\x4c\x8b\x4c\x2e\x30\x4c\x8d\x44\x24\x50\x49\x83\xc1\x78\x41\x8b",16) ||
        memcmp(game+0x93ce40,"\x4c\x89\x4c\x24\x20\x89\x54\x24\x10\x56\x41\x54\x41\x56\x41\x57",16) ||
        memcmp(game+0x93d1cd,"\xe8\x3e\xdb\x10\x00\x48\x8b\x5c\x24\x38",10)) return;
    for (int i=0;i<LAB_DONOR_COUNT;++i)
        if (lab_donors[i].machine>=MACHINE_LAB_COUNT ||
            (i && lab_donors[i-1].machine>lab_donors[i].machine)) return;
    /* The native outer ChangePartState transaction adds the part-change
       notification (0x20000) to the indexed mesh change (0x80000). */
    if (*(BYTE **)(game+0x18c3238)!=game+0xa668f0 ||
        memcmp(game+0x944e52,"\xba\x00\x00\x02\x00\x4a\x8b\x1c\xc0\xe8\xb0\x57\x10\x00",14) ||
        memcmp(game+0xa4a610,"\x48\x89\x5c\x24\x08\x48\x89\x74\x24\x10\x57\x48\x83\xec\x20",15) ||
        memcmp(game+0xa4a680,"\x48\x89\x6c\x24\x10\x48\x89\x74\x24\x18\x57\x48\x83\xec\x60",15)) return;
    swaps.begin=(void *)(game+0xa4a610);
    swaps.end=(void *)(game+0xa4a680);
    swaps.init_resource=(void *)(game+0xa50950);
    swaps.init_row=(void *)(game+0xa4def0);
    swaps.fill_row=(void *)(game+0xa4e200);
    swaps.replace=(void *)(game+0x93ce40);
}

/* Resolve only through the currently pinned SpawnSetup. Both resource
   arrays hold Ref<T>, unlike the live actor's inline destructibility rows. */
static BYTE *unique_resource(BYTE *array, BYTE *vtable, const char id[16])
{
    int n=*(int *)array;
    BYTE **items=*(BYTE ***)(array+8), *found=NULL;
    if (!items || n<=0 || n>1024 || n>*(int *)(array+4)) return NULL;
    for (int i=0;i<n;++i) {
        BYTE *obj=items[i];
        if (!obj || *(BYTE **)obj!=vtable || memcmp(obj+8,id,16)) continue;
        if (found) return NULL;
        found=obj;
    }
    return found;
}

static BYTE *initial_model(BYTE *game, BYTE *part, const char model_id[16])
{
    BYTE *state=*(BYTE **)(part+0x50);
    if (!state || *(BYTE **)state!=game+0x18acfb8) return NULL;
    BYTE *model=*(BYTE **)(state+0x20);
    return model && *(BYTE **)model==game+0x18c1498 && !memcmp(model+8,model_id,16) &&
           model[0x48]==2 && *(BYTE **)(model+0x40) ? model : NULL;
}

/* Native collision creation dereferences the resolved EntityResource even
   for a non-rideable host. Wait for streaming before editing any slots. */
static bool entity_resolved(BYTE *entity)
{
    BYTE *proxy=*(BYTE **)(entity+0x68);
    return proxy && (*(uint64_t *)(proxy+8)&(UINT64_C(1)<<59)) &&
           *(BYTE **)proxy && *(BYTE **)(*(BYTE **)proxy+0x20);
}

/* Constraints are populated after the model rows. The replacement routine
   indexes the live array using the definition's count. */
static bool constraints_ready(BYTE *body)
{
    BYTE *definition=*(BYTE **)(body+0x30);
    int expected=*(int *)(definition+0x60);
    if (!expected) return true;
    int count=*(int *)(body+0xf0);
    BYTE **items=*(BYTE ***)(definition+0x68);
    if (expected<0 || expected>4096 || expected>*(int *)(definition+0x64) ||
        !items || count<expected || count>*(int *)(body+0xf4) || !*(BYTE **)(body+0xf8)) return false;
    for (int i=0;i<expected;++i) if (!items[i]) return false;
    return true;
}

static bool swap_error(const char *why)
{
    swaps.problem=why;
    return false;
}

static bool rig_ready(BYTE *game, const LiveParts *live)
{
    if (!entity_resolved(*(BYTE **)(live->body+0x48))) return swap_error("Host resource unavailable");
    if (!constraints_ready(live->body)) return swap_error("Constraints unavailable");
    /* The SkinnedModel getter selects one of the two poses. Resolving a
       non-root joint requires the current pose's matrix buffer. */
    if (*(BYTE **)live->model!=game+0x18c3180) return swap_error("Unsupported host rig");
    int pose=*(int *)(live->model+0x240);
    if ((pose!=0 && pose!=1) || !*(BYTE **)(live->model+(pose+1)*0xc0+0x40))
        return swap_error("Host pose unavailable");
    return true;
}

static bool rigid_mesh(BYTE *game, BYTE *model, const LabDonor *donor)
{
    BYTE *collision=*(BYTE **)(model+0x40);
    if (!collision || *(BYTE **)collision!=game+0x1853b28) return false;
    if ((collision[0x60]&0x7f)==0x35) {
        BYTE *shape=*(BYTE **)(collision+0xa8);
        if (!shape || !*(BYTE **)(shape+0x20)) return false;
    }
    BYTE *mesh=*(BYTE **)(model+0x20);
    return mesh && *(BYTE **)mesh==game+0x1832ed0 && !memcmp(mesh+8,donor->mesh,16) &&
           !(mesh[0x43]&0x80) && !*(BYTE **)(model+0x38);
}

/* ModelPartResource owns its string, derived mesh tables and tags. Construct
   a private resource for each mount and let MsgInit build those tables.
   Only the immutable mesh and rigid collision shape come from the donor. */
static BYTE *make_replacement(BYTE *game, BYTE *source)
{
    GUID id;
    if (FAILED(make_guid(&id))) return NULL;
    BYTE *model=create_object(game+0x211c160);
    if (!model) return NULL;
    InterlockedIncrement((LONG *)(model+0x18));
    if (*(BYTE **)model!=game+0x18c1498 || *(BYTE **)(model+0x20) || *(BYTE **)(model+0x40)) {
        release_object(model);
        return NULL;
    }
    memcpy(model+8,&id,16);
    BYTE *mesh=*(BYTE **)(source+0x20), *shape=*(BYTE **)(source+0x40);
    InterlockedIncrement((LONG *)(mesh+0x18));
    InterlockedIncrement((LONG *)(shape+0x18));
    *(BYTE **)(model+0x20)=mesh;
    *(BYTE **)(model+0x40)=shape;
    model[0x48]=source[0x48]; /* Keyframed */
    swaps.init_resource(model);
    return model;
}

static bool collect_donors(BYTE *game, BYTE *setup, int machine, const LabBuild *build)
{
    const LabFrame *frame=&lab_frames[machine];
    BYTE *resource=NULL;
    for (int i=0;i<LAB_PART_LIMIT;++i) {
        if (!build->donor[i]) continue;
        const LabDonor *donor=&lab_donors[build->donor[i]-1];
        if (donor->machine!=machine) continue;
        if (!resource) {
            if (*(BYTE **)setup!=game+0x19a3760 || memcmp(setup+8,frame->setup,16)) return swap_error("Setup changed");
            resource=unique_resource(setup+0x68,game+0x18aca08,frame->resource);
            if (!resource) return swap_error("Missing parts list");
        }
        BYTE *part=unique_resource(resource+0x40,game+0x18acaf8,donor->part);
        BYTE *model=part ? initial_model(game,part,donor->model) : NULL;
        if (!model || !rigid_mesh(game,model,donor) || swaps.models[i]) return swap_error(donor->name);
        swaps.models[i]=make_replacement(game,model);
        if (!swaps.models[i]) return swap_error("Model creation failed");
    }
    return true;
}

enum { MAX_HOST_TAGS=64 };
typedef struct { int count, capacity; BYTE *data; } ModelTags;

static bool copy_tags(BYTE *array, ModelTags *out)
{
    int n=*(int *)array;
    BYTE *tags=*(BYTE **)(array+8);
    if (n<0 || n>*(int *)(array+4) || n>out->capacity-out->count || (n && !tags)) return false;
    if (n) memcpy(out->data+16*out->count,tags,16*n);
    out->count+=n;
    return true;
}

static BYTE *model_row(const LiveParts *live, int j)
{
    return *(BYTE **)(live->model+0x60)+(live->first+j)*0x140;
}

/* MeshHierarchyInfo.LocalBounds is a packed min/max pair. The rigid
   bounds cache stores each half in a separate vector followed by the row. */
static bool valid_bounds_storage(BYTE *rig)
{
    int n=*(int *)(rig+0x90), capacity=*(int *)(rig+0x94);
    return n>=0 && capacity>=n && capacity<=4096 && (!capacity || *(BYTE **)(rig+0x98));
}

static bool bounds_current(BYTE *rig, BYTE *row)
{
    int n=*(int *)(rig+0x90);
    BYTE *data=*(BYTE **)(rig+0x98), *model=*(BYTE **)(row+0xc8);
    BYTE *mesh=model ? *(BYTE **)(model+0x20) : NULL;
    if (!data || !mesh || n<1 || !valid_bounds_storage(rig) || n>*(int *)(rig+0x58)) return false;
    for (int i=0;i<n;++i,data+=0x30)
        if (*(BYTE **)(data+0x20)==row)
            return !memcmp(data,mesh+0x20,12) && !memcmp(data+0x10,mesh+0x2c,12);
    return false;
}

static float barrel_tip(BYTE *mesh)
{
    if (!mesh) return 0;
    const float *box=(const float *)(mesh+0x20);
    for (int i=0;i<3;++i)
        if (!(box[i]<box[i+3] && box[i]>-20 && box[i+3]<20)) return 0;
    return box[4]>0 ? box[4] : 0;
}

/* During initialization EndModelChange can update physical rows without
   sending MsgModelPartsChanged to the representation. Wait for the same
   eligible owner and rig on two separate fitting polls, before any edits. */
static bool presentation_ready(BYTE *entity,BYTE *model)
{
    BYTE *rep=*(BYTE **)(entity+0x70);
    BYTE *draw=*(BYTE **)(model+0x40);
    bool ready=rep && draw && *(BYTE **)(rep+0x78)==entity && *(BYTE **)(rep+0x90)==draw &&
               !(*(DWORD *)(entity+0x98)&0xa0000000) && (*(DWORD *)(rep+0x1a8)&0x44000000)==0x40000000 &&
               !*(int *)(model+0xa0) && valid_bounds_storage(model);
    bool steady=ready && swaps.settled && swaps.waiting_model==model &&
                swaps.waiting_rep==rep && swaps.waiting_draw==draw;
    swaps.waiting_draw=draw;
    swaps.waiting_model=model;
    swaps.waiting_rep=rep;
    swaps.settled=ready;
    return steady;
}

static bool swap_ready(BYTE *game, const LiveParts *live, int j, const LabPiece *piece,
                       const LabDonor *donor, BYTE *replacement, ModelTags *tags)
{
    BYTE *row=live->rows+j*0x58, *part=*(BYTE **)(row+0x30), *mesh=model_row(live,j);
    BYTE *host=initial_model(game,part,piece->model);
    if (!rig_ready(game,live)) return false;
    if (!swaps.replace || !replacement || !rigid_mesh(game,replacement,donor))
        return swap_error("Donor model unavailable");
    if (!host || *(BYTE **)row!=*(BYTE **)(part+0x50) || *(BYTE **)(mesh+0xc8)!=host)
        return swap_error("Host part changed");
    if (memcmp(mesh+0xe0,part+0x40,16)) return swap_error("Attachment mismatch");
    if (!copy_tags(host+0x70,tags) || !copy_tags(part+0x78,tags)) return swap_error("Invalid host tags");
    BYTE *physics=*(BYTE **)(mesh+0xc0);
    if (physics && (mesh[0x138]&4) && !physics[0x6b]) {
        BYTE *owner=*(BYTE **)(physics+0x48);
        if (!owner || !*(BYTE **)(owner+0x250)) return swap_error("Host physics unavailable");
    }
    return true;
}

static FitResult replace_model(BYTE *game, BYTE *entity, LiveParts *live, const LabFrame *frame,
                               int j, int slot, const LabDonor *donor)
{
    BYTE ids[16*MAX_HOST_TAGS];
    ModelTags tags={0,MAX_HOST_TAGS,ids};
    BYTE *replacement=swaps.models[slot];
    if (!swap_ready(game,live,j,&lab_pieces[frame->first+slot],donor,replacement,&tags)) return FIT_REFUSED;
    BYTE *host=model_row(live,j);
    int joint=(host[0x138]&0x40) ? *(int *)(host+0x130) : -1;
    _Alignas(32) BYTE temp[0x140]={0};
    swaps.init_row(temp);
    swaps.fill_row(temp,replacement);
    /* The resolved mount is on the live row. Stock model resources have
       a null joint. Copy authored joint and local matrix, never pose caches. */
    memcpy(temp+0xe0,host+0xe0,0x50);
    temp[0x138]&=~0x40;
    BYTE *rig=live->model;
    if (swaps.observe) swaps.observe(rig,live->first+j,slot,*(BYTE **)(replacement+0x20));
    swaps.begin(rig,0x20000);
    swaps.replace(live->body,live->first+j,temp,&tags);
    swaps.end(rig);
    /* The installed row takes its own strong ref. Release the temporary
       row's refs in the same order as Destructibility.ChangePartState. */
    drop((BYTE **)(temp+0xc8));
    drop((BYTE **)(temp+0xc0));
    if (!same_build_entity(entity)) return FIT_LOST;
    if (!live_parts(game,entity,frame,live) || j>=live->count) return FIT_REFUSED;
    BYTE *after=model_row(live,j);
    if (joint>=0 && (after[0x138]&0x40) && *(int *)(after+0x130)!=joint) return FIT_REFUSED;
    if (*(BYTE **)(after+0xc8)!=replacement || memcmp(after+0xd0,replacement+8,16) ||
        memcmp(after+0xe0,temp+0xe0,0x50) || (after[0x138]&12)!=4) return FIT_REFUSED;
    return FIT_DONE;
}
