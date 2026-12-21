/* Exercise the real saved combination against game-shaped resources and a
   simulated game clock. No player saves or running game are accessed. */
typedef struct {
    _Alignas(16) BYTE series[0x90], reaction[0x100], program[0x50], code[0x20];
    BYTE var[0x50], loose[0x20], *actions[1], *vars[1];
} TestTear;
typedef struct {
    _Alignas(16) BYTE mode[0xe0], charge[0x80], ejector[0x240], damage[0x40], hit[0xd0];
    BYTE *settings[1], *components[3], *series[2];
} TestMode;
static TestTear tear_test[4];
static TestMode fire_test[3];
static _Alignas(16) BYTE timer[0x48100], awareness[0x3d0];
static int hits[2], obstruction, alert;
static BYTE *shooter, *test_program, *expected_program;
static bool friendly, dead_host, fail_graph;

static void fake_tear(TestTear *t, TestMode *mode, int index, int machine, const char *part)
{
    const LabTear *profile=lab_tear(part);
    CHECK(profile);
    const LabGraph *schema=lab_graphs+profile->graph;
    *(BYTE **)mode->hit=lab.game+0x19444e0;
    memcpy(mode->hit+8,lab_hit_assets[machine],16);
    mode->series[index]=t->series;
    ref_array(mode->hit+0xc0,mode->series,index+1);
    *(BYTE **)t->series=lab.game+0x19447f0;
    memcpy(t->series+8,profile->series,16);
    t->actions[0]=t->reaction;
    ref_array(t->series+0x70,t->actions,1);
    *(BYTE **)t->reaction=lab.game+0x1945460;
    *(BYTE **)(t->reaction+0x90)=t->program;
    *(BYTE **)t->program=lab.game+0x184e960;
    *(BYTE **)(t->program+0x20)=lab.game+0x184e900;
    memcpy(t->program+8,profile->override_id,16);
    *(BYTE **)(t->program+0x40)=t->code;
    memcpy(t->code+8,schema->program,16);
    t->vars[0]=t->var;
    ref_array(t->program+0x30,t->vars,1);
    *(BYTE **)t->var=lab.game+0x1826d58;
    memcpy(t->var+0x20,schema->loose,16);
    *(BYTE **)(t->var+0x40)=t->loose;
    *(BYTE **)t->loose=lab.game+0x18b0f70;
}

static void fake_weapon(int i, int choice)
{
    TestMode *m=fire_test+i;
    const LabWeapon *w=donor_weapon(choice);
    const LabDonor *d=lab_donors+choice-1;
    CHECK(w && w->beam==(i==1) && donor_drop(d->part));
    fake_source(sources+i,d);
    fake_tear(tear_test+i+2,m,0,d->machine,d->part);
    m->components[0]=sources[i].resource;
    m->components[1]=m->mode;
    m->components[2]=m->hit;
    ref_array(sources[i].setup+0x68,m->components,3);
    *(BYTE **)m->mode=lab.game+0x197b278;
    memcpy(m->mode+8,w->mode,16);
    *(BYTE **)(m->mode+0x70)=m->ejector;
    *(BYTE **)(m->mode+0xd8)=m->charge;
    *(BYTE **)m->charge=lab.game+0x1975c28;
    *(float *)(m->charge+0x28)=i ? 3.67f : 1.f;
    *(float *)(m->charge+0x34)=1.f;
    *(float *)(m->charge+0x58)=i ? 3.9f : 0.f;
    m->charge[0x5d]=(BYTE)i;
    BYTE *mesh=sources[i].mesh;
    const float boxes[2][6]={{-0.34477f,-1.382666f,-0.72313f,0.34477f,1.386873f,0.70049f},
                             {-0.62612f,-1.640873f,-0.54070f,0.62688f,1.665286f,0.54334f}};
    memcpy(mesh+0x20,boxes[i],24);
    *(int *)(mesh+0x60)=*(int *)(mesh+0x64)=7;
    *(BYTE **)(mesh+0x68)=mesh;
    *(BYTE **)m->ejector=lab.game+(i ? 0x1975660 : 0x1975258);
    *(float *)(m->ejector+0x2c)=i ? 2.f : 0.05f;
    *(float *)(m->ejector+0x98)=i ? 0.f : 20.f;
    *(float *)(m->ejector+0x9c)=i ? 200.f : 80.f;
    if (i) {
        *(float *)(m->ejector+0x190)=100.f;
        m->settings[0]=m->damage;
        ref_array(m->ejector+0x1d0,m->settings,1);
    } else {
        *(float *)(m->ejector+0x1ec)=140.f;
        *(BYTE **)(m->ejector+0x1e0)=m->damage;
    }
    *(BYTE **)m->damage=lab.game+0x18a8098;
    memcpy(m->damage+8,w->damage,16);
    *(BYTE **)(m->damage+0x20)=m->damage;
    m->damage[8]^=1;
    CHECK(!read_gun(sources[i].setup,w));
    m->damage[8]^=1;
    *(float *)(m->charge+0x34)=0;
    CHECK(!read_gun(sources[i].setup,w));
    *(float *)(m->charge+0x34)=1;
    tear_test[i+2].var[0x20]^=1;
    CHECK(!tear_program(sources[i].setup,d->machine,donor_drop(d->part),NULL));
    tear_test[i+2].var[0x20]^=1;
}

static int combat_state(BYTE *e) { CHECK(e==shooter); return alert ? 4 : 1; }
static BYTE is_friendly(BYTE *e) { CHECK(e==shooter); return friendly; }
static BYTE is_dead(BYTE *e) { return e==shooter && dead_host; }
static BYTE *marker_stub(BYTE *set,BYTE *type)
{
    CHECK(set==shooter+0xa0 && type==lab.game+0x2197a90);
    return awareness;
}
static void threat_stub(BYTE *e,BYTE *a,BYTE *state,int *accuracy,float *elapsed,BYTE *flag,BYTE *found)
{
    CHECK(e==shooter && a==actor);
    *state=5; *accuracy=alert==1 ? 1 : 0; *elapsed=0; *flag=0; *found=1;
}
static bool bullet_stub(const double *from,const double *to,int layer,const BYTE *ignore,bool flag,BYTE mask,
                        int mode,double *pos,float *normal,float *fraction,BYTE **entity,void **object,
                        uint32_t *part,uint32_t *material)
{
    (void)normal; (void)object; (void)part; (void)material;
    CHECK(layer==0x36 && ignore==shooter && !flag && !mask && !mode);
    if (to[0]>actor_pose.position[0]) return false;
    CHECK(from[0]>=actor_pose.position[0]);
    *fraction=(float)((from[0]-actor_pose.position[0])/(from[0]-to[0]));
    *entity=obstruction ? awareness : actor;
    memcpy(pos,actor_pose.position,3*sizeof(double));
    return true;
}
static void damage_stub(BYTE *victim,BYTE *link,BYTE chain,BYTE *attacker,BYTE *target,
                        const double *pos,const float *dir,float distance,BYTE *material,BYTE *settings,BYTE flag)
{
    CHECK(victim==actor && !link && chain==1 && attacker==shooter && !target && !material && !flag);
    CHECK(pos[0]==actor_pose.position[0] && dir[0]<-0.99 && distance>29 && distance<31);
    CHECK(settings==fire_test[0].damage || settings==fire_test[1].damage);
    ++hits[settings==fire_test[1].damage];
}
static BYTE *graph_stub(BYTE *p)
{
    if (fail_graph && p!=test_program) return NULL;
    return p;
}
static void reaction_stub(BYTE *a,int i,BYTE *d,float severity,float duration)
{
    (void)a; (void)i; (void)d;
    CHECK(severity==2 && duration==1);
    CHECK(make_tear_instance(test_program,lab.game+0x10a9ffc)==test_program);
    CHECK(make_tear_instance(test_program,lab.game+0x10a9ffb)==expected_program);
}

static bool warnings, ignition;
static int seen[2], pulses[2];
static _Alignas(16) BYTE bounds_data[2][0x30],draw_model[0x90],draw_rows[LAB_PART_LIMIT+3][0x1a0];

static bool test_cue(uint64_t serial,const double from[3],const double to[3],float progress,bool laser,bool firing)
{
    CHECK(serial && from[0]>to[0] && progress>=0 && progress<=1);
    if (firing) { ++pulses[laser]; return ignition; }
    ++seen[laser];
    return warnings;
}

static void rebuild_stub(BYTE *model)
{
    CHECK(model==rig);
    end_stub(model);
    if (swapped<2) return;
    *(int *)(rig+0x90)=*(int *)(rig+0x94)=2;
    *(BYTE **)(rig+0x98)=bounds_data[0];
    for (int i=0;i<2;++i) {
        BYTE *row=model_rows[*(int *)(rig+0x58)-1-i], *data=bounds_data[i];
        BYTE *mesh=*(BYTE **)(*(BYTE **)(row+0xc8)+0x20);
        CHECK(mesh==sources[i].mesh && !bounds_current(model,row));
        memcpy(data,mesh+0x20,12);
        memcpy(data+0x10,mesh+0x2c,12);
        *(BYTE **)(data+0x20)=row;
        CHECK(bounds_current(model,row));
    }
}

static void combat_frames(int ticks)
{
    for (int i=0;i<ticks;++i) {
        *(double *)(timer+0x48080)+=0.025;
        update_weapons(actor);
    }
}

static void test_weapon_cues(void)
{
    projection.view=(Placement){.basis={{1,0,0},{0,1,0},{0,0,1}}};
    projection.focus=0.5;
    projection.viewport=(RECT){0,0,1920,1080};
    projection.attempted=true;
    projection.frame.owner=(HWND)(uintptr_t)1;
    const double origin[3]={-4,20,2}, aim[3]={0,4,-1}, behind[3]={0,-1,0}, high[3]={0,20,12};
    CHECK(!queue_cue(1,behind,aim,0,true,false));
    CHECK(!queue_cue(1,high,aim,0,true,false) && !projection.frame.count);
    CHECK(!queue_cue(1,origin,aim,0,true,false) && projection.frame.count==1);
    display.shown=projection.frame;
    display.shown.stamp=GetTickCount64();
    CHECK(queue_cue(1,origin,aim,0.5f,true,false));
    CHECK(!queue_cue(1,high,aim,0.5f,true,false));
    CHECK(!queue_cue(2,origin,aim,0.5f,true,false));
    CHECK(!queue_cue(1,origin,aim,1,true,true));
    display.shown.cues[0].firing=true;
    CHECK(queue_cue(1,origin,aim,1,true,true));
    display.shown.stamp-=CUE_TIMEOUT;
    CHECK(!queue_cue(1,origin,aim,1,true,true));
    WeaponCue c=display.shown.cues[0];
    POINT src,dst;
    CHECK(cue_pixels(&c,1920,1080,&src,&dst));
    CHECK(src.x==768 && src.y==444 && dst.x==960 && dst.y==780);
    /* Draw to an isolated memory bitmap. No game, foreground window or
       desktop screenshot is involved. Inspect the core and the tracer. */
    BITMAPINFO info={.bmiHeader={.biSize=sizeof(BITMAPINFOHEADER),.biWidth=256,.biHeight=-128,
                                 .biPlanes=1,.biBitCount=32,.biCompression=BI_RGB}};
    void *pixels=NULL;
    HDC dc=CreateCompatibleDC(NULL);
    HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&pixels,NULL,0);
    CHECK(dc && bitmap && pixels);
    HGDIOBJ old=SelectObject(dc,bitmap);
    CHECK(old && PatBlt(dc,0,0,256,128,BLACKNESS));
    c.firing=false; c.progress=0.25f;
    CHECK(draw_cue(dc,&c,45,64,211,64,1));
    CHECK(GetPixel(dc,45,64)!=0 && GetPixel(dc,128,64)==0);
    c.firing=true; c.progress=1;
    CHECK(draw_cue(dc,&c,45,64,211,64,1));
    CHECK(GetPixel(dc,128,64)==RGB(255,249,220) && GetPixel(dc,128,67)==RGB(193,106,255));
    c.laser=false;
    CHECK(draw_cue(dc,&c,45,64,211,64,1) && GetPixel(dc,128,65)==RGB(255,154,55));
    CHECK(!draw_cue(NULL,&c,45,64,211,64,1));
    SelectObject(dc,old); DeleteObject(bitmap); DeleteDC(dc);
    display.shown=(CueFrame){0};
    projection.frame=(CueFrame){0};
    projection.attempted=false;
    puts("Machine Lab charge, shot, viewport clipping, stale display and GDI tracer checks passed.");
}

static void test_combat(void)
{
    test_weapon_cues();
    int available=0;
    for (int i=1;i<=LAB_DONOR_COUNT;++i) if (donor_weapon(i)) ++available;
    CHECK(available==21);
    for (size_t i=0;i<ARRAYSIZE(lab_tears);++i) CHECK(lab_tear(lab_tears[i].part)==lab_tears+i);
    LabBuild build=tusks(), stripped={0};
    const LabWeapon *gun=donor_weapon(build.donor[0]);
    const LabFrame *donor_frame=lab_frames+gun->machine;
    size_t binding=0;
    while (binding<ARRAYSIZE(lab_modes) && (lab_modes[binding].machine!=gun->machine ||
           memcmp(lab_modes[binding].mode,gun->mode,16))) ++binding;
    CHECK(binding<ARRAYSIZE(lab_modes));
    int shared=0;
    for (int i=0;i<donor_frame->count;++i) {
        const LabWeapon *w=lab_weapon(gun->machine,lab_pieces[donor_frame->first+i].id);
        if (!w || memcmp(w->mode,gun->mode,16)) continue;
        CHECK(!retired_mode(binding,donor_frame,&stripped));
        lab_flip(&stripped,i);
        ++shared;
    }
    CHECK(shared==2 && retired_mode(binding,donor_frame,&stripped));
    LabBuild shoulder={0};
    int left_modes=0;
    for (int i=0;i<donor_frame->count;++i)
        if (!strcmp(lab_pieces[donor_frame->first+i].name,"Disc Launcher - Left")) lab_flip(&shoulder,i);
    for (size_t i=0;i<ARRAYSIZE(lab_modes);++i)
        if (lab_modes[i].machine==gun->machine && retired_mode(i,donor_frame,&shoulder)) ++left_modes;
    CHECK(left_modes==3);
    const BYTE *old_id=id,*old_root=root;
    const MachineLabEntry *base=test_machine("Apex Fire Bristleback");
    int machine=(int)(base-machine_lab_catalogue);
    const LabFrame *frame=lab_frames+machine;
    id=base->setup_uuid;
    _Alignas(16) BYTE host[0x80]={0};
    *(BYTE **)host=lab.game+0x19a3760;
    memcpy(host+8,id,16);
    *(LONG *)(host+0x18)=1;
    BYTE *objects[]={host};
    Group group={1,1,objects};
    observe((BYTE *)&manager_vtable,&group,true);
    combat.ready=tearing.ready=true;
    tearing.game=lab.game; tearing.reaction=reaction_stub; tearing.instance=graph_stub;
    combat.dead=is_dead; combat.threat=threat_stub; combat.state=combat_state; combat.damage=damage_stub;
    riding.overridden=is_friendly; riding.component=marker_stub;
    *(BYTE **)(lab.game+0x8982fe8)=timer;
    *(BYTE **)(lab.game+0x8982d88)=*(BYTE **)(lab.game+0x8982c98)=actor;
    *(BYTE **)(actor+0x180)=actor;
    create_object=create_replacement_stub;
    for (int i=0;i<2;++i) {
        fake_weapon(i,build.donor[i]);
        fake_tear(tear_test+i,fire_test+2,i,machine,lab_pieces[frame->first+i].id);
    }
    fire_test[2].components[0]=fire_test[2].hit;
    ref_array(host+0x68,fire_test[2].components,1);
    load_tusks(build,base->root_uuid,false);
    publish_entity();
    shooter=alive[created-1];
    InitializeCriticalSection((void *)(shooter+0x298));
    host_slots(shooter,frame);
    memcpy(shooter+0xd8,&actor_pose,sizeof actor_pose);
    *(double *)(shooter+0xd8)+=32;
    combat.present=test_cue;
    swaps.end=rebuild_stub;
    *(BYTE **)(rig+0x40)=*(BYTE **)(test_rep+0x90)=draw_model;
    swaps.observe=observe_mount;
    for (int i=0;i<2;++i) *(int *)(model_rows[frame->count+2-i]+0x130)=17;
    step(actor); CHECK(lab.phase==FITTING && !swapped && !meshes.count);
    *(BYTE **)(awareness+0x48)=shooter;
    awareness[0x38]=1;
    step(actor);
    DonorBatch *b=installed_models;
    CHECK(b && b->point && b->count==2 && b->host->owners==2 && tearing.count==2);
    for (int i=0;i<2;++i) {
        ModelLease *lease=b->leases+i;
        CHECK(lease->gun && lease->tear && lease->index==frame->count+2-i);
        BYTE *mount=model_rows[lease->index];
        CHECK(lease->joint==17 && meshes.count==2);
        CHECK(fabs(lease->gun->windup-(i ? 3.67 : 1.0))<0.001);
        CHECK(fabs(lease->gun->rest-(i ? 5.9 : 2.0))<0.001);
        Placement pose={.basis={{0,1,0},{-1,0,0},{0,0,1}}};
        pose.position[0]=actor_pose.position[0]+30+barrel_tip(sources[i].mesh);
        pose.position[1]=actor_pose.position[1]+(i ? -1 : 1);
        pose.position[2]=actor_pose.position[2]+1;
        memcpy(mount+0x40,&pose,sizeof pose);
        double origin[3];
        CHECK(!muzzle_position(shooter,frame,lease,origin));
        *(BYTE **)(draw_model+0x20)=rig;
        *(BYTE **)(draw_model+0x28)=test_rep;
        *(int *)(draw_model+0x40)=*(int *)(draw_model+0x44)=frame->count+3;
        *(BYTE **)(draw_model+0x48)=draw_rows[0];
        BYTE **visible=(BYTE **)(draw_rows[lease->index]+0xe0);
        *visible=host_models[i];
        record_meshes(draw_model);
        CHECK(!muzzle_position(shooter,frame,lease,origin));
        *visible=sources[i].mesh;
        record_meshes(draw_model);
        CHECK(!muzzle_position(shooter,frame,lease,origin));
        *(BYTE **)(draw_rows[lease->index]+0xf0)=sources[i].mesh;
        record_meshes(draw_model);
        CHECK(muzzle_position(shooter,frame,lease,origin) && fabs(origin[0]-actor_pose.position[0]-30)<0.00001);
        mount[0x138]&=~0x20;
        CHECK(!muzzle_position(shooter,frame,lease,origin));
        mount[0x138]|=0x20;
        bounds_data[i][0]^=1;
        CHECK(!muzzle_position(shooter,frame,lease,origin));
        bounds_data[i][0]^=1;
        *(float *)(mount+0x58)=NAN;
        CHECK(!muzzle_position(shooter,frame,lease,origin));
        memcpy(mount+0x40,&pose,sizeof pose);
    }
    delay_removal=true;
    CHECK(ml_remove_last());
    lab.deadline=0;
    step(actor);
    CHECK(ml_spawn_can_remove() && b->point==lab.last && b->host->owners==2);
    delay_removal=false;
    raycast=bullet_stub;
    combat_frames(40);
    alert=1; combat_frames(40);
    alert=2; friendly=true; combat_frames(40);
    friendly=false; dead_host=true; combat_frames(40);
    dead_host=false; *(BYTE **)(awareness+0x390)=awareness; combat_frames(40);
    CHECK(!combat.shots);
    *(BYTE **)(awareness+0x390)=actor+0x20;
    combat_frames(180);
    CHECK(seen[0] && seen[1] && !combat.shots && !combat.impacts && !pulses[1]);
    warnings=true;
    combat_frames(165);
    CHECK(pulses[0] && pulses[1] && !combat.shots && !combat.impacts);
    alert=0; combat_frames(10); alert=2;
    ignition=true; obstruction=1;
    combat_frames(39);
    CHECK(!combat.shots);
    combat_frames(99);
    CHECK(combat.shots==3 && !combat.impacts);
    combat_frames(17);
    CHECK(combat.shots==4 && !combat.impacts);
    double ready=b->leases[1].gun->recovery;
    alert=0; combat_frames(8); alert=2;
    CHECK(b->leases[1].gun->recovery==ready);
    obstruction=0; combat_frames(196);
    CHECK(hits[0]>=3 && !hits[1]);
    combat_frames(200);
    CHECK(hits[1]==1);
    step(NULL); step(actor);
    CHECK(b->point && b->host->owners==1 && tearing.count==2);
    _Alignas(16) BYTE active[0x180]={0},damage[0x80]={0};
    for (int i=0;i<2;++i) {
        ModelLease *lease=b->leases+i;
        test_program=expected_program=tear_test[i].program+0x20;
        *(BYTE **)(active+0x178)=actor;
        *(BYTE **)(active+0x170)=tear_test[i].series;
        *(int *)(damage+0x68)=lease->index;
        lab_reaction(active,0,damage,2,1);
        *(BYTE **)(active+0x178)=shooter;
        *(int *)(damage+0x68)=b->leases[1-i].index;
        lab_reaction(active,0,damage,2,1);
        *(int *)(damage+0x68)=lease->index;
        fail_graph=true;
        lab_reaction(active,0,damage,2,1);
        CHECK(!lease->tear->used);
        fail_graph=false;
        expected_program=tear_test[i+2].program+0x20;
        lab_reaction(active,0,damage,2,1);
        CHECK(lease->tear->used && !current_tear && tearing.drops==i+1);
        expected_program=NULL;
        lab_reaction(active,0,damage,2,1);
        CHECK(!current_tear && tearing.drops==i+1);
        *(BYTE **)rows[lease->index-3]=actor;
        double origin[3];
        CHECK(!muzzle_position(shooter,frame,lease,origin));
        int before=hits[i];
        combat_frames(405);
        CHECK(hits[i]==before);
        if (!i) CHECK(hits[1]>1);
    }
    char report[180];
    CHECK(ml_combat_report(report,sizeof report) && strstr(report,"donor tear graphs 2"));
    CHECK(!ml_combat_report(report,sizeof report));
    raycast=ray_stub;
    release_installed(frame->count);
    CHECK(!installed_models && !tearing.count && issued==retired && *(LONG *)(host+0x18)==1);
    DeleteCriticalSection((void *)(shooter+0x298));
    observe((BYTE *)&manager_vtable,&group,false);
    combat.ready=tearing.ready=false;
    CHECK(!meshes.count && !*mesh_bucket(rig));
    swaps.end=end_stub; swaps.observe=NULL;
    memset(rig+0x90,0,16);
    *(BYTE **)(lab.game+0x8982fe8)=NULL;
    *(BYTE **)(actor+0x180)=NULL;
    id=old_id; root=old_root;
    memcpy(collection+8,root,16);
    create_object=create_stub;
    puts("Machine Lab paired weapon combat, cover, hit settings, two tear graphs and independent disarm passed.");
}
