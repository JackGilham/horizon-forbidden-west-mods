/* The saved build from the second 0.4.0 crash. The two distinct helper
   transforms on a Bristleback resolve to the same head joint. */
static const MachineLabEntry *test_machine(const char *name)
{
    for (int i=0;i<(int)MACHINE_LAB_COUNT;++i)
        if (!strcmp(machine_lab_catalogue[i].name,name)) return &machine_lab_catalogue[i];
    CHECK(false);
    return NULL;
}

static LabBuild tusks(void)
{
    return (LabBuild){.donor={
        donor_named("Apex Thunderjaw","Rapidfire Cannon - Left"),
        donor_named("Apex Slaughterspine","Spinetail Lancer - Left")}};
}

static void load_tusks(LabBuild build, const BYTE *host, bool reuse)
{
    int start=issued;
    const LabDonor *left=&lab_donors[build.donor[0]-1], *right=&lab_donors[build.donor[1]-1];
    root=machine_lab_catalogue[left->machine].root_uuid;
    CHECK(ml_build_request(id,host,build) && pending_models);
    for (int i=0;i<2;++i) {
        const LabDonor *source=&lab_donors[build.donor[i]-1];
        CHECK(lab.ticket==&donor_streams[source->machine]);
        CHECK(lab.ticket->owners>=2 && lab.ticket->proxy);
        if (!reuse) {
            publish_root();
            *(BYTE **)(locators[issued-1]+0x20)=sources[i].setup;
        }
        root=i ? host : machine_lab_catalogue[right->machine].root_uuid;
        step(actor);
        CHECK(lab.phase==LOADING && donor_streams[source->machine].proxy);
    }
    CHECK(issued==start+(reuse ? 1 : 3));
    memcpy(collection+8,host,16);
    publish_root();
    step(actor);
    CHECK(lab.phase==SPAWNING);
}

static void test_bristleback(void)
{
    LabBuild build=tusks();
    const BYTE *old_id=id,*old_root=root;
    const MachineLabEntry *base=test_machine("Apex Fire Bristleback");
    const LabFrame *frame=&lab_frames[base-machine_lab_catalogue];
    CHECK(!strcmp(lab_pieces[frame->first].name,"Tusks - Left"));
    CHECK(!strcmp(lab_pieces[frame->first+1].name,"Tusks - Right"));
    id=base->setup_uuid;
    _Alignas(16) BYTE host[0x80]={0}, physics[2][0x80]={0};
    *(BYTE **)host=lab.game+0x19a3760;
    memcpy(host+8,id,16);
    *(LONG *)(host+0x18)=1;
    BYTE *objects[]={host};
    Group group={1,1,objects};
    observe((BYTE *)&manager_vtable,&group,true);
    create_object=create_replacement_stub;
    for (int i=0;i<2;++i) fake_source(&sources[i],&lab_donors[build.donor[i]-1]);
    /* Move installed refs out of the reusable fixture's row storage to
       represent multiple independent machines still using their parts. */
    BYTE *held[3][2]={0};
    int start=issued;
    for (int n=0;n<3;++n) {
        load_tusks(build,base->root_uuid,n!=0);
        publish_entity();
        BYTE *entity=alive[created-1];
        InitializeCriticalSection((void *)(entity+0x298));
        host_slots(entity,frame);
        for (int i=0;i<2;++i) {
            BYTE *row=model_rows[frame->count+2-i];
            *(int *)(row+0x130)=17;
            *(BYTE **)(row+0xc0)=physics[i];
            *(BYTE **)(physics[i]+0x48)=entity;
        }
        *(BYTE **)(entity+0x250)=actor;
        reject_call=n==2 ? 2 : 0;
        delay_removal=n==2;
        *(BYTE **)(entity+0x70)=NULL;
        step(actor); CHECK(lab.phase==FITTING && !swapped);
        *(BYTE **)(entity+0x70)=test_rep;
        *(DWORD *)(entity+0x98)=0x20000000;
        step(actor); CHECK(lab.phase==FITTING && !swapped);
        *(DWORD *)(entity+0x98)=0;
        *(DWORD *)(test_rep+0x1a8)=0x44000000;
        step(actor); CHECK(lab.phase==FITTING && !swapped);
        *(DWORD *)(test_rep+0x1a8)=0;
        step(actor); CHECK(lab.phase==FITTING && !swapped);
        *(DWORD *)(test_rep+0x1a8)=0x40000000;
        *(int *)(rig+0xa0)=1;
        step(actor); CHECK(lab.phase==FITTING && !swapped);
        *(int *)(rig+0xa0)=0;
        step(actor); CHECK(lab.phase==FITTING && !swapped && pending_models);
        step(actor);
        CHECK(lab.phase==IDLE && swapped==2 && !native_calls && !pending_models);
        CHECK(installed_models && registered[start] && registered[start+1]);
        if (n==2) CHECK(removed_index==created-1 && alive[created-1] && lab.last==points[created-2]);
        for (int i=0;i<2;++i) {
            BYTE *row=model_rows[frame->count+2-i];
            *(BYTE **)(row+0xc0)=NULL;
            if (n==2 && i==1) {
                CHECK(*(BYTE **)(row+0xc8)==host_models[i]);
                continue;
            }
            held[n][i]=*(BYTE **)(row+0xc8);
            CHECK(*(BYTE **)(held[n][i]+0x20)==sources[i].mesh);
            CHECK(*(BYTE **)(held[n][i]+0x40)==sources[i].shape);
            CHECK(*(int *)(held[n][i]+0x18)==2);
            CHECK(!memcmp(row+0xe0,pieces[i]+0x40,16) && *(int *)(row+0x130)==17);
            *(BYTE **)(row+0xc8)=NULL;
        }
        DeleteCriticalSection((void *)(entity+0x298));
    }
    delay_removal=false;
    reject_call=0;
    spawn_successfully();
    CHECK(ml_remove_last()); step(actor);
    CHECK(!lab.last && registered[start] && registered[start+1]);
    step(NULL); step(actor);
    CHECK(registered[start] && registered[start+1] && issued==retired+2);
    drop(&held[0][0]); drop(&held[0][1]); step(actor);
    CHECK(registered[start] && registered[start+1]);
    drop(&held[1][0]); drop(&held[1][1]); step(actor);
    CHECK(registered[start] && !registered[start+1] && issued==retired+1);
    drop(&held[2][0]); step(actor);
    CHECK(!installed_models && !registered[start] && issued==retired);
    CHECK(*(LONG *)(host+0x18)==1);
    release_installed(0);
    observe((BYTE *)&manager_vtable,&group,false);
    id=old_id; root=old_root;
    memcpy(collection+8,root,16);
    create_object=create_stub;
    puts("Machine Lab Apex Fire Bristleback paired tusks, shared streaming, earlier spawns and delayed removal passed.");
}

/* A manager can disappear after submission but before the first fit.
   Simulate reclaimed group storage by invalidating its ref counters. */
static void test_manager_retirement(void)
{
    const BYTE *host=root;
    LabBuild build=tusks();
    spawn_successfully();
    create_object=create_replacement_stub;
    for (int i=0;i<2;++i) fake_source(&sources[i],&lab_donors[build.donor[i]-1]);
    load_tusks(build,host,false);
    CHECK(lab.point && lab.last && allocated==2 && pending_models);
    int before=retired;
    /* A model can still have an external owner at manager teardown. */
    BYTE *held=swaps.models[1];
    CHECK(InterlockedIncrement((LONG *)(held+0x18))==2);
    *(LONG *)(setup+0x18)=0;
    for (int i=0;i<2;++i)
        *(LONG *)(sources[i].mesh+0x18)=*(LONG *)(sources[i].shape+0x18)=0;
    *(void **)(lab.game+0x8982a88)=&second_manager_vtable;
    step(actor);
    CHECK(retired==before && !lab.point && !lab.last && !pending_models);
    CHECK(!lab.ticket && !lab.last_ticket && lab.phase==IDLE);
    CHECK(installed_models && installed_models->count==1 && !installed_models->leases[0].stream);
    CHECK(installed_models->leases[0].model==held && *(BYTE **)(held+0x20)==sources[1].mesh);
    drop(&held);
    step(actor);
    CHECK(!installed_models && retired==before);
    for (int i=0;i<2;++i) {
        Stream *stream=&donor_streams[lab_donors[build.donor[i]-1].machine];
        CHECK(!stream->proxy && !stream->owners && !*(LONG *)(private_models[i]+0x18));
    }
    *(LONG *)(setup+0x18)=1;
    puts("Machine Lab retired manager did not touch invalid group data or dispatch stale ticket releases.");
}
