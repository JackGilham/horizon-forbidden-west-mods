/* Fake components exercise the same ride-only request and despawn guards
   as a real streamed mount. The first socket is not the player's seat. */
static _Alignas(16) BYTE controller[0x60], seat[0x68], other_seat[0x68], override_component[0xe0],
    controller_data[0x50], seat_data[0x40], other_data[0x40], override_data[0x40], animation[0x60];
static BYTE *mount_seats[]={other_seat,seat}, *rider, *mount_target;
static int overrides;

static BYTE *mount_component(BYTE *set, BYTE *type)
{
    CHECK(set==mount_target+0xa0);
    if (type==lab.game+0x21b6580) return controller;
    if (type==lab.game+0x21c4430) return override_component;
    if (type==lab.game+0x2116480) return seat;
    CHECK(type==lab.game+0x211c000);
    return animation;
}

static MountRange *mount_range(BYTE *entity, MountRange *range)
{
    CHECK(entity==mount_target);
    *range=(MountRange){mount_seats,mount_seats+2};
    return range;
}

static void override_stub(BYTE *entity, BYTE *player_actor, BYTE flag, BYTE mode)
{
    CHECK(entity==mount_target && player_actor==actor && !flag && !mode);
    ++overrides;
    rider=player_actor;
}

static BYTE override_state(BYTE *entity) { CHECK(entity==mount_target); return rider!=NULL; }
static BYTE *override_owner(BYTE *entity) { CHECK(entity==mount_target); return rider; }

static void test_riding(void)
{
    int base=-1, mounts=0;
    for (int i=0;i<(int)MACHINE_LAB_COUNT;++i) {
        if (rideable(&lab_frames[i])) ++mounts;
        if (!strcmp(machine_lab_catalogue[i].name,"Charger")) base=i;
    }
    CHECK(base>=0 && mounts==8);
    const LabFrame *frame=&lab_frames[base];
    LabBuild build={.ride=true};
    CHECK(!ml_build_request(id,root,build));
    riding.game=lab.game;
    riding.component=mount_component; riding.seats=mount_range;
    riding.override=override_stub; riding.overridden=override_state; riding.owner=override_owner;
    CHECK(!ml_build_request(id,root,build)); /* The field variant has no rider rig. */
    const BYTE *prior_id=id, *prior_root=root;
    id=machine_lab_catalogue[base].setup_uuid;
    root=machine_lab_catalogue[base].root_uuid;
    BYTE mount_setup[80]={0};
    *(BYTE **)mount_setup=lab.game+0x19a3760;
    *(LONG *)(mount_setup+0x18)=1;
    memcpy(mount_setup+8,id,16);
    BYTE *objects[]={mount_setup};
    Group group={1,1,objects};
    observe((BYTE *)&manager_vtable,&group,true);
    CHECK(ml_build_request(id,root,build));
    memcpy(collection+8,root,16);
    publish_root();
    step(actor);
    CHECK(lab.phase==SPAWNING);
    publish_entity();
    mount_target=alive[created-1];
    InitializeCriticalSection((void *)(mount_target+0x298));
    attach_parts(mount_target,frame);
    *(BYTE **)(controller+0x48)=*(BYTE **)(override_component+0x48)=mount_target;
    *(BYTE **)(seat+0x48)=*(BYTE **)(other_seat+0x48)=mount_target;
    *(BYTE **)(controller+0x30)=controller_data;
    *(BYTE **)(seat+0x30)=seat_data;
    *(BYTE **)(other_seat+0x30)=other_data;
    *(BYTE **)(override_component+0x30)=override_data;
    memcpy(controller_data+8,frame->controller,16);
    memcpy(override_data+8,frame->override_id,16);
    seat_data[0x20]=controller_data[0x38]=0x71;
    seat[0x51]=3;
    *(int *)(animation+0x50)=1;
    *(BYTE **)(animation+0x58)=actor;
    step(actor);
    CHECK(lab.phase==FITTING && !overrides);
    *(BYTE **)(mount_target+0x68)=proxies[issued-1];
    step(actor);
    CHECK(lab.phase==FITTING && !overrides);
    override_component[0x38]=1;
    *(int *)(override_component+0xd8)=-1;
    step(actor);
    CHECK(lab.phase==FITTING && !overrides);
    *(int *)(override_component+0xd8)=0;
    seat[0x50]=1;
    step(actor);
    CHECK(lab.phase==FITTING && !overrides);
    seat[0x50]=0;
    step(actor);
    CHECK(lab.phase==BINDING && !ml_remove_last() && !ml_spawn_available() && lab.last_ticket);
    step(actor);
    CHECK(lab.phase==IDLE && overrides==1 && !native_calls && lab.last_mount==frame && strstr(lab.status,"Overridden"));
    *(BYTE **)(seat+0x58)=actor;
    CHECK(!ml_remove_last());
    *(BYTE **)(seat+0x58)=NULL;
    seat[0x51]=2;
    CHECK(!ml_remove_last());
    seat[0x51]=3;
    CHECK(ml_remove_last());
    step(actor);
    CHECK(!lab.last && !lab.last_mount && retired==issued && *(LONG *)(mount_setup+0x18)==1);
    DeleteCriticalSection((void *)(mount_target+0x298));
    observe((BYTE *)&manager_vtable,&group,false);
    /* A compatible chassis may donate one of its own parts to a different
       point and still run the normal override and dismount checks. */
    int donor=0;
    while (donor<LAB_DONOR_COUNT && (lab_donors[donor].machine!=base ||
           !memcmp(lab_donors[donor].model,lab_pieces[frame->first].model,16))) ++donor;
    CHECK(donor<LAB_DONOR_COUNT);
    fake_source(sources,&lab_donors[donor]);
    objects[0]=sources[0].setup;
    observe((BYTE *)&manager_vtable,&group,true);
    build.donor[0]=donor+1;
    rider=NULL;
    create_object=create_replacement_stub;
    int before=issued;
    CHECK(ml_build_request(id,root,build));
    publish_root(); step(actor);
    CHECK(issued==before+1 && lab.phase==SPAWNING && allocated==1);
    publish_entity();
    mount_target=alive[created-1];
    InitializeCriticalSection((void *)(mount_target+0x298));
    *(BYTE **)(controller+0x48)=*(BYTE **)(override_component+0x48)=mount_target;
    *(BYTE **)(seat+0x48)=*(BYTE **)(other_seat+0x48)=mount_target;
    host_slots(mount_target,frame);
    step(actor); CHECK(lab.phase==FITTING && !swapped);
    step(actor);
    CHECK(swapped==1 && lab.phase==BINDING && !ml_remove_last());
    step(actor);
    CHECK(lab.phase==IDLE && lab.last_mount==frame && overrides==2 && ml_remove_last());
    step(actor);
    CHECK(issued==retired+1 && !lab.last && !lab.last_mount && installed_models);
    release_installed(frame->count);
    CHECK(issued==retired && !installed_models);
    CHECK(*(LONG *)(sources[0].setup+0x18)==1 && *(LONG *)(sources[0].mesh+0x18)==1);
    DeleteCriticalSection((void *)(mount_target+0x298));
    observe((BYTE *)&manager_vtable,&group,false);
    create_object=create_stub;
    id=prior_id; root=prior_root;
    memcpy(collection+8,root,16);
    puts("Machine Lab mount fixture passed rig eligibility, initialization, ownership and safe dismount checks.");
}
