/* Simulate resource graphs separately from the host's reverse-ordered live
   slots. Native resource creation, ref ownership and joint binding are stubs. */
typedef struct {
    _Alignas(16) BYTE setup[0x80], resource[0x50], part[0xa0], state[0x40], model[0x80];
    BYTE mesh[0x90], shape[0xb0], *components[2], *parts[2];
} TestSource;
static TestSource sources[2];

/* Clearing a resolved donor's last ticket can invalidate its entire
   resource graph. Never let the test's static arrays hide that bug. */
static void check_release_order(const BYTE *uuid)
{
    for (int k=0;k<2;++k) {
        TestSource *s=&sources[k];
        if (!*(BYTE **)s->setup) continue;
        Setup *source=lookup(s->setup+8);
        if (!source || memcmp(uuid,source->entry->root_uuid,16)) continue;
        CHECK(*(LONG *)(s->mesh+0x18)==1 && *(LONG *)(s->shape+0x18)==1);
    }
}
static _Alignas(16) BYTE private_models[LAB_PART_LIMIT][0x80], host_models[LAB_PART_LIMIT][0x80],
    host_states[LAB_PART_LIMIT][0x30], host_tag[16], slot_tag[16], pose[48];
static int allocated, swapped, reject_call;
static bool wrong_joint, refuse_swap;
static _Alignas(16) BYTE test_rep[0x220];
static void begin_stub(BYTE *model,unsigned reason)
{
    CHECK(model==rig && reason==0x20000 && !*(int *)(rig+0xa0));
    *(int *)(rig+0xa0)=1;
}
static void end_stub(BYTE *model)
{
    CHECK(model==rig && *(int *)(rig+0xa0)==1);
    *(int *)(rig+0xa0)=0;
}

static void ref_array(BYTE *p, BYTE **items, int count)
{
    *(int *)p=*(int *)(p+4)=count;
    *(BYTE ***)(p+8)=items;
}

static void fake_source(TestSource *s, const LabDonor *d)
{
    const LabFrame *frame=&lab_frames[d->machine];
    memset(s,0,sizeof *s);
    *(BYTE **)s->setup=lab.game+0x19a3760;
    *(LONG *)(s->setup+0x18)=1;
    memcpy(s->setup+8,frame->setup,16);
    s->components[1]=s->resource;
    ref_array(s->setup+0x68,s->components,2);
    *(BYTE **)s->resource=lab.game+0x18aca08;
    memcpy(s->resource+8,frame->resource,16);
    s->parts[0]=s->part;
    ref_array(s->resource+0x40,s->parts,2);
    *(BYTE **)s->part=lab.game+0x18acaf8;
    memcpy(s->part+8,d->part,16);
    *(BYTE **)(s->part+0x50)=s->state;
    *(BYTE **)s->state=lab.game+0x18acfb8;
    *(BYTE **)(s->state+0x20)=s->model;
    *(BYTE **)s->model=lab.game+0x18c1498;
    memcpy(s->model+8,d->model,16);
    *(BYTE **)(s->model+0x20)=s->mesh;
    *(BYTE **)(s->model+0x40)=s->shape;
    s->model[0x48]=2;
    *(BYTE **)s->mesh=lab.game+0x1832ed0;
    memcpy(s->mesh+8,d->mesh,16);
    *(BYTE **)s->shape=lab.game+0x1853b28;
    *(LONG *)(s->shape+0x18)=*(LONG *)(s->mesh+0x18)=1;
}

static BYTE *create_replacement_stub(BYTE *type)
{
    if (type==lab.game+0x2123c40) return create_stub(type);
    CHECK(type==lab.game+0x211c160 && allocated<LAB_PART_LIMIT);
    BYTE *p=private_models[allocated++];
    CHECK(!*(LONG *)(p+0x18));
    memset(p,0,0x80);
    *(BYTE **)p=lab.game+0x18c1498;
    return p;
}

static void model_init_stub(BYTE *p)
{
    CHECK(*(LONG *)(p+0x18)==1 && p[0x48]==2);
    CHECK(*(BYTE **)(p+0x20) && *(BYTE **)(p+0x40) && !*(int *)(p+0x70));
}

static void row_init_stub(BYTE *p)
{
    CHECK(!((uintptr_t)p&15));
    p[0x138]=0x72;
}

static void row_fill_stub(BYTE *p, BYTE *model)
{
    CHECK(InterlockedIncrement((LONG *)(model+0x18))==2);
    *(BYTE **)(p+0xc8)=model;
    memcpy(p+0xd0,model+8,16);
}

static void swap_stub(BYTE *d, int index, BYTE *temp, const void *arg)
{
    const ModelTags *tags=arg;
    CHECK(d==body && index>=3 && index<*(int *)(rig+0x58));
    CHECK(tags->count==2 && tags->data[0]==17 && tags->data[16]==42);
    BYTE *old=model_rows[index];
    CHECK((old[0x138]&4) && !(temp[0x138]&0x40));
    CHECK(!memcmp(temp+0xe0,old+0xe0,0x50) && *(int *)(rig+0xa0)==1);
    ++swapped;
    if (refuse_swap || reject_call==swapped) return;
    BYTE *model=*(BYTE **)(temp+0xc8);
    CHECK(InterlockedIncrement((LONG *)(model+0x18))==3);
    memcpy(old+0xc8,temp+0xc8,0x68);
    old[0x138]=0x64;
    if (wrong_joint) ++*(int *)(old+0x130);
    if (replace_entity) alive[created-1]=entities[0];
}

static void host_slots(BYTE *entity, const LabFrame *frame)
{
    attach_parts(entity,frame);
    *(BYTE **)(entity+0x70)=test_rep;
    *(BYTE **)(test_rep+0x78)=entity;
    *(DWORD *)(test_rep+0x1a8)=0x40000000;
    *(BYTE **)(test_rep+0x90)=*(BYTE **)(rig+0x40)=test_rep;
    swaps.settled=false;
    *(BYTE **)rig=lab.game+0x18c3180;
    *(BYTE **)(rig+0x100)=pose;
    *(BYTE **)(entity+0x68)=proxies[issued-1];
    host_tag[0]=17;
    slot_tag[0]=42;
    for (int i=0;i<frame->count;++i) {
        const LabPiece *piece=&lab_pieces[frame->first+i];
        int j=frame->count-i-1;
        BYTE *row=model_rows[j+3], *host=host_models[i];
        *(BYTE **)(pieces[i]+0x50)=*(BYTE **)rows[j]=host_states[i];
        *(BYTE **)host_states[i]=lab.game+0x18acfb8;
        *(BYTE **)(host_states[i]+0x20)=*(BYTE **)(row+0xc8)=host;
        *(BYTE **)host=lab.game+0x18c1498;
        memcpy(host+8,piece->model,16);
        *(BYTE **)(host+0x20)=NULL;
        *(BYTE **)(host+0x40)=actor;
        host[0x48]=2;
        *(int *)(host+0x70)=*(int *)(host+0x74)=1;
        *(BYTE **)(host+0x78)=host_tag;
        *(int *)(pieces[i]+0x78)=*(int *)(pieces[i]+0x7c)=1;
        *(BYTE **)(pieces[i]+0x80)=slot_tag;
        memset(pieces[i]+0x40,i+1,16);
        memcpy(row+0xe0,pieces[i]+0x40,16);
        memset(row+0xf0,i+2,64);
        *(int *)(row+0x130)=i+20;
        row[0x138]|=0x40;
    }
    swapped=0;
    wrong_joint=refuse_swap=false;
}

static int donor_named(const char *machine, const char *piece)
{
    for (int i=0;i<LAB_DONOR_COUNT;++i)
        if (!strcmp(machine_lab_catalogue[lab_donors[i].machine].name,machine) &&
            !strcmp(lab_donors[i].name,piece)) return i+1;
    CHECK(false);
    return 0;
}

static void release_installed(int count)
{
    for (int i=0;i<count;++i) {
        BYTE *row=model_rows[i+3];
        for (int k=0;k<allocated;++k) if (*(BYTE **)(row+0xc8)==private_models[k]) drop((BYTE **)(row+0xc8));
    }
    if (installed_models) step(actor);
    for (int i=0;i<allocated;++i) CHECK(!*(LONG *)(private_models[i]+0x18));
    allocated=0;
}

/* Exercise every destination, including the normally empty alternatives.
   When a shared point has two options, use a second build for the other. */
static void test_destinations(int cannon, int launcher)
{
    BYTE *entity=entities[created-1];
    alive[created-1]=entity;
    lab.point=points[created-1];
    memcpy(lab.fitting_id,entity+8,16);
    InitializeCriticalSection((void *)(entity+0x298));
    int destinations=0;
    for (int i=0;i<(int)MACHINE_LAB_COUNT;++i) {
        const LabFrame *frame=&lab_frames[i];
        if (!frame->count) continue;
        for (int alternate=0;alternate<2;++alternate) {
            LabBuild build={0};
            int expected=0;
            host_slots(entity,frame);
            for (int j=0;j<frame->count;++j) {
                const LabPiece *piece=&lab_pieces[frame->first+j];
                if (alternate==piece->fitted) continue;
                if (!piece->fitted) {
                    lab_flip(&build,j);
                    if (piece->partner) lab_flip(&build,piece->partner-1);
                }
                build.donor[j]=memcmp(piece->model,lab_donors[cannon-1].model,16) ? cannon : launcher;
                if (j%2) model_rows[frame->count-j+2][0x138]|=8;
                ++expected;
            }
            if (!expected) continue;
            CHECK(valid_build(frame,&build));
            CHECK(collect_donors(lab.game,sources[0].setup,lab_donors[cannon-1].machine,&build));
            CHECK(collect_donors(lab.game,sources[1].setup,lab_donors[launcher-1].machine,&build));
            CHECK(fit_parts(lab.game,entity,frame,&build)==FIT_WAIT && !swapped);
            CHECK(allocated==expected && fit_parts(lab.game,entity,frame,&build)==FIT_DONE);
            CHECK(swapped==expected);
            destinations+=swapped;
            for (int j=0;j<frame->count;++j) drop(&swaps.models[j]);
            release_installed(frame->count);
        }
    }
    CHECK(destinations==6174);
    DeleteCriticalSection((void *)(entity+0x298));
    lab.point=NULL;
    puts("Machine Lab simulated donor replacements on all 6174 destinations, including alternative and empty points.");
}

static void test_donors(Setup *chosen)
{
    const LabFrame *frame=&lab_frames[chosen->entry-machine_lab_catalogue];
    const BYTE *host_root=root;
    int cannon=donor_named("Ravager","Ravager Cannon");
    int launcher=donor_named("Thunderjaw","Disc Launcher - Left");
    const LabDonor *a=&lab_donors[cannon-1], *b=&lab_donors[launcher-1];
    const MachineLabEntry *first=&machine_lab_catalogue[a->machine], *second=&machine_lab_catalogue[b->machine];
    LabBuild build={.donor={cannon,launcher,cannon}};
    CHECK(frame->count>=3 && valid_build(frame,&build) && !ml_build_request(id,root,build));
    create_object=create_replacement_stub;
    swaps.init_resource=model_init_stub;
    swaps.init_row=row_init_stub;
    swaps.fill_row=row_fill_stub;
    swaps.replace=swap_stub;
    swaps.begin=begin_stub; swaps.end=end_stub;
    LabBuild invalid=build;
    invalid.donor[2]=UINT16_MAX;
    CHECK(!ml_build_request(id,root,invalid));
    invalid=build;
    lab_flip(&invalid,1);
    CHECK(!ml_build_request(id,root,invalid));
    /* Every selectable donor resolves through its own setup, even when
       the source machine itself has no editable mount points. */
    for (int i=0;i<LAB_DONOR_COUNT;++i) {
        const LabDonor *choice=&lab_donors[i];
        fake_source(sources,choice);
        LabBuild one={.donor={i+1}};
        CHECK(collect_donors(lab.game,sources[0].setup,choice->machine,&one));
        drop(&swaps.models[0]);
        CHECK(*(LONG *)(sources[0].mesh+0x18)==1 && *(LONG *)(sources[0].shape+0x18)==1);
        allocated=0;
    }
    fake_source(sources,a);
    fake_source(sources+1,b);
    CHECK(!memcmp(first->setup_uuid,first->root_uuid,16) && !memcmp(second->setup_uuid,second->root_uuid,16));
    for (int test=0;test<9;++test) {
        int start=issued, previous=created;
        root=first->root_uuid;
        CHECK(ml_build_request(id,host_root,build));
        publish_root();
        *(BYTE **)(locators[issued-1]+0x20)=sources[0].setup;
        if (test==1) sources[0].mesh[0x43]=0x80;
        if (test==2) sources[0].parts[1]=sources[0].part;
        root=second->root_uuid;
        step(actor);
        sources[0].mesh[0x43]=0;
        sources[0].parts[1]=NULL;
        if (test==1 || test==2) {
            CHECK(!allocated && created==previous && lab.phase==IDLE && issued==start+1);
            continue;
        }
        CHECK(allocated==2 && lab.phase==LOADING && issued==start+2);
        if (test==3 || test==4) {
            if (test==3) { step(NULL); step(actor); }
            else { lab.deadline=0; step(actor); }
            CHECK(lab.phase==IDLE && created==previous && *(LONG *)(sources[0].mesh+0x18)==1);
            release_installed(0);
            continue;
        }
        publish_root();
        *(BYTE **)(locators[issued-1]+0x20)=sources[1].setup;
        root=host_root;
        step(actor);
        CHECK(allocated==3 && issued==start+3 && lab.phase==LOADING);
        publish_root();
        step(actor);
        CHECK(lab.phase==SPAWNING);
        publish_entity();
        BYTE *entity=alive[created-1];
        InitializeCriticalSection((void *)(entity+0x298));
        host_slots(entity,frame);
        *(BYTE **)(entity+0x68)=NULL;
        step(actor); CHECK(lab.phase==FITTING && !swapped);
        *(BYTE **)(entity+0x68)=proxies[issued-1];
        *(int *)(definition+0x60)=1;
        step(actor); CHECK(lab.phase==FITTING && !swapped);
        *(int *)(definition+0x60)=0;
        *(BYTE **)(rig+0x100)=NULL;
        step(actor); CHECK(lab.phase==FITTING && !swapped);
        *(BYTE **)(rig+0x100)=pose;
        step(actor); CHECK(lab.phase==FITTING && !swapped);
        if (test==5) host_models[2][8]^=1;
        refuse_swap=test==6;
        wrong_joint=test==7;
        replace_entity=test==8;
        removed_index=-1;
        step(actor);
        CHECK(lab.phase==IDLE && !native_calls);
        if (!test) {
            CHECK(swapped==3 && lab.last==points[created-1] && !strstr(lab.status,"cancelled"));
            CHECK(*(BYTE **)(model_rows[frame->count+2]+0xc8)==private_models[0]);
            CHECK(*(LONG *)(private_models[0]+0x18)==2 && *(LONG *)(sources[0].mesh+0x18)==3);
            CHECK(registered[start] && registered[start+1] && !pending_models && installed_models);
            CHECK(ml_remove_last()); step(actor);
        } else {
            CHECK(swapped==(test==5 ? 0 : 1));
            CHECK(removed_index==(test==8 ? -1 : created-1));
            CHECK((installed_models!=NULL)==(test==7 || test==8));
        }
        release_installed(frame->count);
        DeleteCriticalSection((void *)(entity+0x298));
        CHECK(*(LONG *)(sources[0].mesh+0x18)==1 && *(LONG *)(sources[1].shape+0x18)==1);
    }
    CHECK(issued==retired && *(LONG *)(sources[0].setup+0x18)==1 && *(LONG *)(sources[1].setup+0x18)==1);
    test_destinations(cannon,launcher);
    root=host_root;
    create_object=create_stub;
    puts("Machine Lab simulated 5966 donor lookups, mixed sources, repeated pieces, joint checks and cancellation.");
}
