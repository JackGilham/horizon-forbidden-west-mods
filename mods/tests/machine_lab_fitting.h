/* Physical rows in reverse catalogue order, plus non-part model entries.
   Model visibility and destructibility are deliberately independent. */
static _Alignas(16) BYTE body[0x110], rig[0x250], definition[0xa8], rows[LAB_PART_LIMIT][0x58],
    model_rows[LAB_PART_LIMIT+3][0x140], pieces[LAB_PART_LIMIT][0xa0], attachment[64];
static int native_calls;
static bool refuse, missing_mesh, replace_entity, adding;

static void fit_stub(BYTE *d, BYTE *part, BYTE value, BYTE extra)
{
    CHECK(d==body && !extra && value<=1);
    CHECK(!adding || value);
    adding=value;
    ++native_calls;
    if (refuse) return;
    for (int i=0;i<*(int *)(body+0xd8);++i) {
        if (*(BYTE **)(rows[i]+0x30)!=part) continue;
        CHECK(rows[i][0x2c]!=value);
        rows[i][0x2c]=value;
        if (!missing_mesh) model_rows[i+3][0x138]=(BYTE)(value<<2);
        if (replace_entity) alive[created-1]=entities[0];
        return;
    }
    CHECK(false);
}

static void attach_parts(BYTE *entity, const LabFrame *frame)
{
    native_calls=0;
    adding=refuse=missing_mesh=replace_entity=false;
    *(BYTE **)(entity+0xd0)=body;
    *(BYTE **)(entity+0xc8)=rig;
    *(BYTE **)(entity+0x78)=attachment;
    attachment[0x31]=1;
    *(BYTE **)body=lab.game+0x18ac740;
    *(BYTE **)definition=lab.game+0x18aca08;
    memcpy(definition+8,frame->resource,16);
    *(BYTE **)(body+0x30)=definition;
    *(BYTE **)(body+0x48)=*(BYTE **)(rig+0x48)=entity;
    *(int *)(body+0xd8)=*(int *)(body+0xdc)=frame->count;
    *(int *)(body+0xe8)=3;
    *(int *)(rig+0x58)=frame->count+3;
    *(BYTE **)(body+0xe0)=rows[0];
    *(BYTE **)(rig+0x60)=model_rows[0];
    for (int i=0;i<frame->count;++i) {
        const LabPiece *piece=&lab_pieces[frame->first+i];
        int j=frame->count-i-1;
        *(BYTE **)pieces[i]=lab.game+0x18acaf8;
        memcpy(pieces[i]+8,piece->id,16);
        *(BYTE **)(rows[j]+0x30)=pieces[i];
        *(BYTE **)(pieces[i]+0x50)=*(BYTE **)rows[j]=pieces[i]+0x28;
        rows[j][0x2c]=pieces[i][0x20]=piece->fitted;
        model_rows[j+3][0x138]=(BYTE)(piece->fitted<<2);
    }
}

static void test_fitting(Setup *chosen)
{
    step(actor);
    ground=true;
    root=chosen->entry->root_uuid;
    const LabFrame *frame=&lab_frames[chosen->entry-machine_lab_catalogue];
    LabBuild two={0};
    lab_flip(&two,0); lab_flip(&two,1);
    CHECK(!ml_build_request(id,root,two));
    enable_part=fit_stub;
    LabBuild invalid=two;
    lab_flip(&invalid,LAB_PART_LIMIT-1);
    CHECK(!ml_build_request(id,root,invalid));
    CHECK(ml_build_request(id,root,two));
    publish_root(); step(actor); publish_entity();
    BYTE *entity=alive[created-1];
    InitializeCriticalSection((void *)(entity+0x298));
    step(actor);
    CHECK(lab.phase==FITTING);
    attach_parts(entity,frame);
    attachment[0x31]=0;
    step(actor);
    CHECK(lab.phase==FITTING && !native_calls);
    attachment[0x31]=1;
    step(actor);
    CHECK(lab.phase==IDLE && lab.last && native_calls==2 && strstr(lab.status,"2 parts changed"));
    BYTE *previous=lab.last;
    DeleteCriticalSection((void *)(entity+0x298));

    for (int test=0;test<5;++test) {
        CHECK(ml_build_request(id,root,two));
        publish_root(); step(actor); publish_entity();
        entity=alive[created-1];
        InitializeCriticalSection((void *)(entity+0x298));
        attach_parts(entity,frame);
        if (test==0) pieces[1][8]^=1;
        if (test==1) refuse=true;
        if (test==2) missing_mesh=true;
        if (test==3) replace_entity=true;
        if (test==4) definition[8]^=1;
        removed_index=-1;
        step(actor);
        if (test==4) { CHECK(lab.phase==FITTING); lab.deadline=0; step(actor); }
        CHECK(lab.phase==IDLE && lab.last==previous && ml_spawn_can_remove());
        CHECK(removed_index==(test==3 ? -1 : created-1));
        if (test==0 || test==4) CHECK(!native_calls);
        if (test==3) CHECK(native_calls==1);
        DeleteCriticalSection((void *)(entity+0x298));
    }

    /* Exercise every generated bit, including the 171-piece layout, with a
       single simulated point. The earlier successful spawn remains separate. */
    lab.point=points[created-1];
    alive[created-1]=entity;
    memcpy(lab.fitting_id,entity+8,16);
    InitializeCriticalSection((void *)(entity+0x298));
    int supported=0, total=0;
    for (int i=0;i<(int)MACHINE_LAB_COUNT;++i) {
        frame=&lab_frames[i];
        CHECK(!memcmp(frame->setup,machine_lab_catalogue[i].setup_uuid,16));
        if (!frame->count) continue;
        CHECK(frame->count<=LAB_PART_LIMIT);
        LabBuild build={0};
        attach_parts(entity,frame);
        for (int j=0;j<frame->count;++j) {
            lab_flip(&build,j);
            const LabPiece *piece=&lab_pieces[frame->first+j];
            if (piece->partner) {
                CHECK(piece->partner<=frame->count);
                const LabPiece *other=&lab_pieces[frame->first+piece->partner-1];
                CHECK(other->partner==j+1 && other->fitted!=piece->fitted);
            }
        }
        CHECK(valid_build(frame,&build));
        CHECK(fit_parts(lab.game,entity,frame,&build)==FIT_DONE && native_calls==frame->count);
        total+=native_calls;
        ++supported;
    }
    CHECK(supported==135 && total==6174);
    DeleteCriticalSection((void *)(entity+0x298));
    lab.point=NULL;
    step(NULL); step(actor);
    CHECK(retired==issued);
    puts("Machine Lab simulated 6174 part changes across 135 bases and checked rejection, timeout and replacement.");
}
