/* Header values from player group 5537. The decoder below supplies
   synthetic rotations so the selected source and play time are observable. */
static const struct { int node, parent, clip, header; float duration; } fixture_clips[POSE_COUNT]={
    [BEAM_RAISE]={9647,9653,2853,0x670,.9009f},
    [FRONT_BLOCK]={7394,7393,2422,0x670,1.8018f},
    [BLAST_HOLD]={9650,9649,2855,0x670,.6006f},
    [BLAST_LOOP]={9651,9649,2856,0x670,3.33666658f},
    [SHIELD_IDLE]={2292,2290,1353,0x680,15.64896679f},
    [ORB_HOLD]={9648,9653,2854,0x670,1.13446665f}
};
static BYTE pose_clips[POSE_COUNT][0xb0], pose_map[0x30];
static int sampled[POSE_COUNT];
static float sample_at[POSE_COUNT];
static bool invalid_arm, missing_arm;

static PoseFormat *test_format(PoseFormat *format, unsigned count)
{
    assert(count==83);
    *format=(PoseFormat){2800,16};
    return format;
}
static Object test_buffer(PoseStorage *storage, const PoseFormat *format, unsigned count)
{
    Object data=storage->data;
    assert(count==83 && !((uintptr_t)data&15) && format->size==storage->format.size);
    puti(data,8,83); putp(data,0x20,data+0x50); putp(data,0x28,data+0x30);
    puti(data,0x30,83); puti(data,0x34,3); putp(data,0x58,data+0x100);
    return data;
}
static void test_sample(Object animation, float t, Object rig, Object map, Object buffer, Object scratch)
{
    int id=0;
    while (id<POSE_COUNT && animation!=pose_clips[id]) ++id;
    assert(id<POSE_COUNT && !rig && !scratch && map==pose_map);
    assert(t>=0 && t<fixture_clips[id].duration);
    if (id==FRONT_BLOCK && !cfg.reaction) assert(t>=.099f && t<=.241f);
    if (id==BEAM_RAISE && cfg.motion==MOTION_CLASSIC) assert(t>=.019f && t<=.261f);
    ++sampled[id];
    sample_at[id]=t;
    Object rotations=ptr(ptr(buffer,0x20),8);
    memset(buffer+0x38,0xff,12);
    for (int i=0;i<83;++i) putf(rotations,i*16+12,1);
    float x=id==FRONT_BLOCK ? -.6f : .6f;
    if (id==BLAST_HOLD || id==ORB_HOLD) x=.15f+.1f*t;
    if (id==BLAST_LOOP || id==SHIELD_IDLE) x=.4f+.1f*sinf(6.2831853f*t/fixture_clips[id].duration);
    for (int i=40;i<=41;++i) {
        putf(rotations,i*16,x); putf(rotations,i*16+12,sqrtf(1-x*x));
    }
    if (invalid_arm) putf(rotations,41*16,NAN);
    if (missing_arm) puti(buffer,0x3c,0);
}
/* Look at the parry layer alone. continuity_tests covers the easing. */
static void forget_pose(void)
{
    memset(&carry,0,sizeof carry);
    carrying=false;
}

/* Recover the upper arm and forearm in model space to test the actual
   elbow and wrist directions, independent of quaternion sign. */
static void check_block_reach(Object rows, const BYTE *original, const GuardPose *block)
{
    float turn[3]={0};
    for (int side=-1;side<=1;side++) {
        float low=0;
        for (int height=-1;height<=1;height++) {
            memcpy(rows,original,4096);
            GuardMotion motion={.drive=1,.brace=1,.recoil=1,.side=side,.lift=height};
            assert(blend_guard(rows,NULL,block,1,1,motion));
            float world[4]={0,0,0,1};
            float wrist=0;
            for (int j=0;j<=40;++j) {
                if (j>7 && j<38) continue;
                float q[4]; memcpy(q,rows+j*48,16);
                assert(unit_rotation(q));
                compose_rotation(world,world,q);
                if (j<39) continue;
                float x=world[0], y=world[1], z=world[2], w=world[3];
                wrist-=2*(x*y-w*z);
                if (j==39) {
                    float elbow=-2*(y*z+w*x);
                    if (height<0) low=elbow;
                    if (height>0) assert(elbow>low+.35f);
                }
            }
            if (side) assert(side*wrist>.85f);
            if (!height) turn[side+1]=number(rows,5*48+4);
            assert(!memcmp(rows+42*48,original+42*48,4096-42*48));
        }
    }
    assert(turn[0]>turn[1] && turn[1]>turn[2]);
    memcpy(rows,original,4096);
    puts("Left, centre and cross-body reach at three heights, spine turn and elbow lift passed.");
}

static void arm_tests(Object rows, const BYTE *original, const GuardPose *raise, const GuardPose *block)
{
    Settings saved=cfg;
    assert(guard_mask[LEFT_CLAVICLE].joint==38 && guard_mask[LEFT_UPPER].joint==39 &&
           guard_mask[LEFT_ELBOW].joint==40);
    cfg.arm_drive=1;
    check_block_reach(rows,original,block);
    /* Recover the model-space target through a rotated parent chain. */
    const float hips[]={0,.70710678f,.70710678f,0};
    memcpy(rows+2*48,hips,16);
    assert(blend_guard(rows,raise,NULL,0,1,(GuardMotion){.drive=1}));
    float world[4]={0,0,0,1};
    for (int j=0;j<=39;++j) {
        if (j>7 && j<38) continue;
        float local[4]; memcpy(local,rows+j*48,sizeof local);
        assert(unit_rotation(local));
        compose_rotation(world,world,local);
    }
    /* Local -Y runs from the left shoulder to the elbow. */
    float x=world[0], y=world[1], z=world[2], w=world[3];
    assert(fabsf(-2*(x*y-w*z)+.58f)<.01f && 2*(x*x+z*z)-1>.77f);
    assert(fabsf(-2*(y*z+w*x)+.22f)<.01f);
    assert(number(rows,5*48)>0 && number(rows,5*48+4)<0);
    float extended=number(rows,40*48);
    assert(extended>.66f && extended<.67f);
    assert(!memcmp(rows+39*48+16,original+39*48+16,32));
    assert(!memcmp(rows+42*48,original+42*48,4096-42*48));
    memcpy(rows,original,4096);
    assert(blend_guard(rows,NULL,block,1,1,(GuardMotion){.drive=1,.brace=1,.recoil=1}));
    assert(number(rows,40*48)>.88f && number(rows,40*48)>extended);
    memcpy(rows,original,4096); putf(rows,2*48,NAN);
    assert(blend_guard(rows,raise,NULL,0,1,(GuardMotion){.drive=1}));
    assert(fabsf(number(rows,39*48)-.6f)<1e-5f);
    memcpy(rows,original,4096);
    cfg=saved;
}

static void footwork_tests(Object rows, const BYTE *original, Object pose)
{
    Settings saved=cfg;
    cfg.floor_grace=0;
    Vector v={0};
    attempt(73);
    parry_step(state,actor,dodge,&v,73,.06f);
    assert(guard.step.planting && v.y>0 && guard.step.elapsed==.06f);
    press_at(73.06,false); show_parry(manager,actor,pose);
    assert(number(rows,76*48)<-.12f && number(rows,77*48)>.18f);
    assert(number(rows,71*48)>0 && number(rows,72*48)==0);
    for (int first=71;first<=76;first+=5) {
        float foot[4]={0,0,0,1};
        for (int i=first;i<first+3;++i) {
            float q[4]; memcpy(q,rows+48*i,16);
            assert(unit_rotation(q) && !memcmp(rows+48*i+16,original+48*i+16,32));
            compose_rotation(foot,foot,q);
        }
        assert(fabsf(foot[0])<1e-5f && fabsf(foot[3]-1)<1e-5f);
    }
    assert(!memcmp(rows,original,5*48) && !memcmp(rows+79*48,original+79*48,4096-79*48));
    memcpy(rows,original,4096);
    v=(Vector){0};
    parry_step(state,actor,dodge,&v,73.06,.09f);
    press_at(73.15,false); show_parry(manager,actor,pose);
    assert(number(rows,71*48)>.09f && number(rows,72*48)>0);
    assert(!memcmp(rows+76*48,original+76*48,3*48));
    memcpy(rows,original,4096);
    press_at(73.20,false); show_parry(manager,actor,pose);
    assert(number(rows,72*48)>.15f);
    memcpy(rows,original,4096);
    press_at(73.32,false); show_parry(manager,actor,pose);
    assert(!memcmp(rows+71*48,original+71*48,11*48));
    memcpy(rows,original,4096);
    GuardStep early={.elapsed=.02f,.planting=true};
    step_pose(rows,&early,.15f,0);
    assert(number(rows,71*48)>0 && number(rows,71*48)<.01f);
    memcpy(rows,original,4096); putf(rows,78*48,NAN);
    step_pose(rows,&early,.04f,0);
    assert(!memcmp(rows,original,78*48));
    memcpy(rows,original,4096);
    cfg.footwork=0;
    attempt(74); assert(!guard.step.planting && guard.armed);
    press_at(74.033,false); show_parry(manager,actor,pose);
    float partial=number(rows,40*48);
    memcpy(rows,original,4096);
    mover[0x151]=0; press_at(74.033,false);
    assert(!guard.armed && !guard.hidden);
    mover[0x151]=1; press_at(74.066,false); show_parry(manager,actor,pose);
    assert(number(rows,40*48)>0 && number(rows,40*48)<partial);
    memcpy(rows,original,4096);
    press_at(74.22,false); show_parry(manager,actor,pose);
    assert(!memcmp(rows,original,4096));
    cfg=saved;
    puts("Left-foot lead, rear follow, ankle compensation, short step, invalid leg and interrupted raise passed.");
}

static void motion_tests(Object rows, const BYTE *original, Object pose, BYTE sources[][0xa0])
{
    Settings saved=cfg;
    assert(cfg.motion==MOTION_BLAST);
    cfg.hold_guard=true;
    putf(shield_component,0x50,60);
    GuardClips clips;
    GuardPose p;
    const double start=fixture_clips[BLAST_HOLD].duration-.10;
    GuardJoint full={{.6f,0,0,.8f},1}, absent={0};
    GuardJoint part=pose_mix(&full,&absent,.75f);
    assert(part.weight==.25f && part.q[0]==.6f);
    part=pose_mix(&part,&full,.5f);
    assert(part.weight==.625f && unit_rotation(part.q));

    for (int mode=MOTION_BLAST;mode<=MOTION_ORB;++mode) {
        cfg.motion=(ShieldMotion)mode;
        int lead=mode==MOTION_BLAST ? BLAST_HOLD : mode==MOTION_IDLE ? BEAM_RAISE : ORB_HOLD;
        int loop=mode==MOTION_BLAST ? BLAST_LOOP : SHIELD_IDLE;
        double duration=fixture_clips[loop].duration;
        double transition=mode==MOTION_BLAST ? start : mode==MOTION_IDLE ? .4 : .1;
        for (int hz=30;hz<=120;hz*=2) {
            for (int i=1;i<=hz;++i) {
                double age=(double)i/hz;
                memset(sampled,0,sizeof sampled);
                assert(shield_motion_pose(&p,&clips,net,age,(float)age) && clips.native==1);
                assert(sampled[lead]==(age<transition+.1) && sampled[loop]==(age>transition));
                if (sampled[loop]) assert(fabs(sample_at[loop]-(age-transition))<1e-6);
                if (sampled[lead]) assert(fabs(sample_at[lead]-age)<1e-6);
                assert(unit_rotation(p.joints[LEFT_ELBOW].q));
            }
        }
        assert(shield_motion_pose(&p,&clips,net,transition+duration-1e-10,0));
        assert(sample_at[loop]<duration && sample_at[loop]>duration-.00001);
        assert(sample_clip(&p,net,loop,duration) && sample_at[loop]==0);
        assert(shield_motion_pose(&p,&clips,net,transition+.125+duration*1000,0) && sample_at[loop]==.125f);
    }

    cfg.motion=MOTION_IDLE;
    sources[BEAM_RAISE][0x74]^=1;
    assert(shield_motion_pose(&p,&clips,net,.1,.1f) && clips.first==SHIELD_IDLE && sample_at[SHIELD_IDLE]==0);
    assert(shield_motion_pose(&p,&clips,net,.45,.45f) && clips.first==SHIELD_IDLE &&
           fabsf(sample_at[SHIELD_IDLE]-.05f)<1e-6f);
    sources[BEAM_RAISE][0x74]^=1;
    cfg.motion=MOTION_BLAST;
    memset(sampled,0,sizeof sampled);
    assert(shield_motion_pose(&p,&clips,net,(double)cfg.window,cfg.window));
    assert(clips.native==1 && sampled[BLAST_HOLD]==1 && !sampled[BLAST_LOOP]);
    sources[BLAST_HOLD][0x74]^=1;
    assert(shield_motion_pose(&p,&clips,net,fixture_clips[BLAST_HOLD].duration,0));
    assert(clips.native==1 && sampled[BLAST_LOOP]==1 && !sampled[BEAM_RAISE]);
    sources[BLAST_HOLD][0x74]^=1;
    for (int missing=BLAST_HOLD;missing<=BLAST_LOOP;++missing) {
        sources[missing][0x74]^=1;
        for (int ms=-1;ms<=101;++ms) {
            double age=start+ms*.001;
            assert(shield_motion_pose(&p,&clips,net,age,(float)age));
            float t=smooth_weight(ms/100.f);
            assert(fabsf(clips.native-(missing==BLAST_HOLD ? t : 1-t))<.00001f);
        }
        sources[missing][0x74]^=1;
    }

    attempt(78);
    press_at(78.06,false); press_at(78.38,false);
    memset(sampled,0,sizeof sampled);
    show_parry(manager,actor,pose);
    assert(!guard.braced && !guard.armed && sampled[BLAST_HOLD]==1 && !sampled[BLAST_LOOP]);
    assert(sample_at[BLAST_HOLD]==cfg.window && number(rows,39*48)>0);
    memcpy(rows,original,4096);
    press_at(78.55,false); show_parry(manager,actor,pose); assert(!memcmp(rows,original,4096));
    attempt(80);
    press_at(80.15,true); show_parry(manager,actor,pose);
    assert(guard.armed && number(rows,39*48)>.14f && number(rows,39*48)<.16f);
    assert(!memcmp(rows,original,39*48) && !memcmp(rows+41*48,original+41*48,4096-41*48));
    assert(!memcmp(rows+39*48+16,original+39*48+16,32));
    memcpy(rows,original,4096);
    press_at(80.3,true);
    press_at(80+start+.05,true); show_parry(manager,actor,pose);
    float halfway=number(rows,40*48);
    assert(halfway>.25f && halfway<.31f);
    memcpy(rows,original,4096);
    guard.block_at=80+start+.03;
    memset(sampled,0,sizeof sampled);
    show_parry(manager,actor,pose);
    assert(sampled[BLAST_HOLD]==1 && sampled[BLAST_LOOP]==1 && sampled[FRONT_BLOCK]==1);
    assert(number(rows,40*48)<halfway);
    memcpy(rows,original,4096);
    press_at(80.65,true); show_parry(manager,actor,pose);
    assert(guard.braced && number(rows,40*48)<-.5f);
    assert(number(rows,39*48)>.1f && sample_at[FRONT_BLOCK]<=.191f);
    memcpy(rows,original,4096);
    press_at(80+start+.5,true); show_parry(manager,actor,pose);
    assert(sample_at[BLAST_LOOP]==.5f);
    float first=number(rows,40*48);
    memcpy(rows,original,4096);
    press_at(81+start+.5,true); show_parry(manager,actor,pose);
    assert(sample_at[BLAST_LOOP]==1.5f && fabsf(number(rows,40*48)-first)>.02f);
    BYTE held[4096]; memcpy(held,rows,4096);
    memcpy(rows,original,4096);
    show_parry(manager,actor,pose); assert(!memcmp(rows,held,4096));
    memcpy(rows,original,4096);
    forget_pose();
    rolling=true; show_parry(manager,actor,pose); rolling=false;
    assert(!memcmp(rows,original,4096));
    putd(melee,0x1c0,81.99); show_parry(manager,actor,pose); putd(melee,0x1c0,-DBL_MAX);
    assert(!memcmp(rows,original,4096));
    guard.block_at=82.01;
    press_at(82.1,true);
    sources[FRONT_BLOCK][0x74]^=1; show_parry(manager,actor,pose); sources[FRONT_BLOCK][0x74]^=1;
    assert(number(rows,40*48)>.65f);
    memcpy(rows,original,4096);
    show_parry(manager,actor,pose); assert(number(rows,40*48)<-.5f);
    memcpy(rows,original,4096);
    press_at(82+start,true); show_parry(manager,actor,pose);
    assert(sample_at[BLAST_LOOP]==2 && number(rows,40*48)>.2f);
    memcpy(rows,original,4096);
    press_at(82+start+.1,false); press_at(82+start+.19,false); show_parry(manager,actor,pose);
    assert(fabsf(sample_at[BLAST_LOOP]-2.1f)<1e-5f && number(rows,40*48)<.2f);
    memcpy(rows,original,4096);
    press_at(82+start+.3,false); show_parry(manager,actor,pose);
    assert(!memcmp(rows,original,4096) && !defending(&guard));
    attempt(84);
    guard.deflected=true; guard.armed=false; guard.success=84.08;
    press_at(84.16,true); show_parry(manager,actor,pose);
    assert(guard.braced && number(rows,40*48)<-.5f && number(rows,39*48)>0);
    memcpy(rows,original,4096);
    guard.point=(BlockPoint){.side=1,.heavy=true};
    show_parry(manager,actor,pose);
    assert(number(rows,5*48+4)<0 && number(rows,40*48)>-.5f);
    memcpy(rows,original,4096);
    press_at(84.72,true); show_parry(manager,actor,pose);
    assert(guard.braced && fabs(sample_at[BLAST_LOOP]-(.72-start))<1e-6);
    press_at(84.78,false);
    memcpy(rows,original,4096);
    cfg=saved;
    puts("Shield animations, 30/60/120 Hz, exact loop boundaries, sparse joints, overlapping hits, fallback and release passed.");
}

static float joint_change(Object rows, const BYTE *before)
{
    float most=0;
    for (unsigned i=0;i<ARRAYSIZE(carried);++i) {
        float a[4], b[4], dot=0;
        memcpy(a,rows+carried[i]*48,16); memcpy(b,before+carried[i]*48,16);
        assert(unit_rotation(a));
        for (int j=0;j<4;++j) dot+=a[j]*b[j];
        most=fmaxf(most,114.59156f*acosf(fminf(1,fabsf(dot))));
    }
    return most;
}

/* Drive input, effects and pose together through each way the guard can
   be replaced. No frame may jump, and none of it may delay the exit. */
static void continuity_tests(Object rows, const BYTE *original, Object pose)
{
    enum { REPRESS, SECOND_BLOW, ROLL, SPEAR, HIT_REACTION, WALK_OFF, RESUMED, ROUTES };
    Settings saved=cfg;
    BYTE before[4096];
    InitializeCriticalSection((void *)(actor+0x298));
    InitializeCriticalSection((void *)(foe+0x298));
    cfg.hold_guard=true;
    cfg.feedback=cfg.burst=cfg.impact_sound=cfg.breather=cfg.shield=false;
    putf(row,0x60,50); putd(foe,0xe0,3); putd(foe,0xd8,0);
    const int rates[]={30,60,120};
    for (int route=0;route<ROUTES;++route) for (unsigned r=0;r<ARRAYSIZE(rates);++r) {
        const int hz=rates[r];
        const double start=200+20*route+5*r, dt=1./hz;
        /* The fastest wanted motion is the first brace, about 70 degrees
           in 45 ms with these clips. Nothing else may outrun it, and the
           frame of a replacement must stay well below it. */
        const float limit=hz==30 ? 56 : hz==60 ? 31 : 20;
        const double event=route==REPRESS ? .45 : route==SECOND_BLOW ? .85 : route==WALK_OFF ? .10 : .75;
        const int turn=(int)ceil(event*hz-1e-6);
        guard=(Guard){0}; forget_pose();
        putf(shield_component,0x50,60); putp(damage_component,0x98,event_link);
        attempt(start);
        memcpy(before,original,4096);
        float shown=0;
        int settled=-1;
        for (int n=1;n<=hz*3/2;++n) {
            double t=start+n*dt, since=(n-turn)*dt;
            bool hold=route!=REPRESS || n*dt<.05 || (since>=0 && since<.05);
            if (route==REPRESS && n==(hz+9)/10) assert(contact_at(t,foe,actor,robot)==-1);
            if (route==SECOND_BLOW && n==(int)ceil(.7*hz)) assert(contact_at(t,foe,actor,robot)==-1);
            if (route==SECOND_BLOW && n==turn) {
                putp(damage_component,0x98,other);
                assert(contact_at(t,foe,actor,robot)==-1);
            }
            if (n==turn) {
                if (route==ROLL) rolling=true;
                if (route==SPEAR) putd(melee,0x1c0,t);
                if (route==HIT_REACTION || route==RESUMED) stagger[0x50]=1;
                if (route==WALK_OFF) {
                    Vector v={0,1,0,0};
                    parry_step(state,actor,dodge,&v,t,(float)dt);
                }
            }
            if (route==RESUMED && since>=.02) stagger[0x50]=0;
            if (route==WALK_OFF && n<turn) {
                Vector v={0};
                parry_step(state,actor,dodge,&v,t-dt,(float)dt);
            }
            memcpy(rows,original,4096);
            press_at(t,hold); fx_tick(t); show_parry(manager,actor,pose);
            float moved=joint_change(rows,before);
            assert(moved<limit);
            if (n==turn) assert(moved<(hz==30 ? 16 : 8));
            if (n==turn-1) shown=joint_change(rows,original);
            /* A repeated query on one tick sees exactly the same pose. */
            memcpy(before,rows,4096); memcpy(rows,original,4096);
            show_parry(manager,actor,pose);
            assert(!memcmp(rows,before,4096));
            if (n==turn) {
                if (route==ROLL || route==SPEAR || route==HIT_REACTION) {
                    /* Only the look lingers. The guard itself is gone. */
                    assert(!defending(&guard) && guard.hidden && moved>0);
                    assert(joint_change(rows,original)<shown);
                }
                if (route==REPRESS) assert(guard.armed && guard.pressed==t && joint_change(rows,original)>8);
            }
            if (since>=0 && settled<0 && joint_change(rows,original)<.01f) settled=n-turn;
        }
        if (route==ROLL || route==SPEAR || route==HIT_REACTION)
            assert(shown>20 && settled>0 && settled*dt<=yield_time+dt+1e-6 && !carrying);
        if (route==RESUMED) assert(settled<0 && guard.plain && guard.braced);
        rolling=false; stagger[0x50]=0; putd(melee,0x1c0,-DBL_MAX);
        press_at(start+1.6,false);
    }
    /* A first raise and a first blow keep their original timing. */
    guard=(Guard){0}; forget_pose();
    attempt(400);
    for (int n=1;n<=12;++n) {
        BYTE eased[4096];
        press_at(400+n/60.,true);
        if (n==8) assert(contact_at(400+n/60.,foe,actor,robot)==-1);
        memcpy(rows,original,4096); show_parry(manager,actor,pose); memcpy(eased,rows,4096);
        float impact=0; bool thrown=false;
        memcpy(rows,original,4096);
        assert(pose_guard(&guard,manager,actor,pose,400+n/60.,&impact,&thrown) && !memcmp(rows,eased,4096));
    }
    /* Another actor, world or a long gap never inherits an old pose. */
    press_at(400.4,true); show_parry(manager,actor,pose); assert(carrying);
    rolling=true; press_at(400.6,true); memcpy(rows,original,4096); show_parry(manager,actor,pose); rolling=false;
    assert(!memcmp(rows,original,4096) && !carrying);
    putf(row,0x60,0); press_at(401,false);
    guard=(Guard){0}; live_guard=0; forget_pose();
    DeleteCriticalSection((void *)(actor+0x298)); DeleteCriticalSection((void *)(foe+0x298));
    memcpy(rows,original,4096);
    cfg=saved;
    puts("Quick re-press, second blow, roll, spear, stagger, walking and resumed guard stay continuous at 30/60/120 Hz.");
}

static void reaction_tests(Object rows, Object pose);

static void pose_tests(void)
{
    Settings shipped=cfg;
    guard_only();
    BYTE pose[0x48]={0}, skeleton[0x40]={0}, layout[0x20]={0}, stack[0x50]={0};
    BYTE joints[82*32]={0}, body[2*4096]={0}, active_set[0x20]={0};
    BYTE nodes[POSE_COUNT][0xa0]={0}, handles[POSE_COUNT][0x1e0]={0}, sources[POSE_COUNT][0xa0]={0};
    int frames[POSE_COUNT]={28,55,19,101,470,35};
    BYTE flags[20]={0}, remap[0x10]={0}, table[164]={0};
    Object rows=body+4096, list=ptr(ptr(net,0),0xb8);
    object(skeleton,0x187f510,(Id)ID(c06f8e3524824069,bd54f2e0c139a306));
    puti(skeleton,0x20,82); putp(skeleton,0x28,joints);
    Id arm=ID(0391fc4ff3d611e8,9c1f1866da149ee9);
    memcpy(joints+39*32,&arm,16);
    putp(pose,8,skeleton); putp(pose,0x10,layout); puti(pose,0x20,1); putp(pose,0x38,stack);
    putw16(layout,0x10,82); putp(stack,0x10,body); puti(stack,0x18,2); puti(stack,0x1c,2);
    puti(stack,0x20,4096); puti(stack,0x24,4032); putp(stack,0x40,layout);
    assert(joint_rows(pose)==rows);
    stack[0x1c]=3; assert(!joint_rows(pose)); stack[0x1c]=2;
    joints[39*32]^=1; assert(!joint_rows(pose)); joints[39*32]^=1;
    putp(game,0x1e58a78,game+0x87f350); putp(net,0xb8,active_set);
    putp(pose_map,8,flags); puti(flags,0,83); puti(flags,4,3);
    putp(pose_map,0x20,remap); putw16(remap,6,82); putp(remap,8,table);
    for (int i=0;i<82;++i) putw16(table,2*i,i+1);
    for (int i=0;i<POSE_COUNT;++i) {
        int index=fixture_clips[i].node;
        Object node=nodes[i], source=sources[i], animation=pose_clips[i];
        putp(list,8*index,node); puti(node,0,104); putw16(node,8,index);
        putw16(node,0xa,fixture_clips[i].parent); putw16(node,0x1a,30); putp(node,0x48,handles[i]);
        putw16(source,0xa,0x17); putp(source,0x10,animation); putp(source,0x18,pose_map);
        puti(source,0x68,fixture_clips[i].header); puti(source,0x74,fixture_clips[i].clip);
        puti(source,0x78,0x13dc8f14); source[0x7c]=1; /* 87f080, live NSA slot */
        putp(animation,8,game+0x1e58a78); animation[4]=2; animation[5]=1;
        puti(animation,0x10,fixture_clips[i].header); puti(animation,0x20,82);
        putf(animation,0x18,fixture_clips[i].duration);
        putf(animation,0x1c,29.97003f); putp(animation,0xa8,frames+i);
        putp(animation,0x40,layout); putp(animation,0x48,layout);
        putp(animation,0x88,layout); putp(animation,0x90,layout);
        putp(animation,0x28,layout); putp(animation,0x30,layout); putp(animation,0xa0,layout);
        for (int set=0;set<6;++set) {
            putw16(active_set,0x10,set);
            putp(handles[i],set*0x50+0x10,source); puti(handles[i],set*0x50+0x18,0xa0);
            assert(pose_source(net,i)==source);
        }
        source[0x74]^=1; assert(!pose_source(net,i)); source[0x74]^=1;
        node[0xa]^=1; assert(!pose_source(net,i)); node[0xa]^=1;
        --frames[i]; assert(!pose_source(net,i)); ++frames[i];
        putf(animation,0x1c,30); assert(!pose_source(net,i)); putf(animation,0x1c,29.97003f);
        putp(animation,0x48,NULL); assert(!pose_source(net,i)); putp(animation,0x48,layout);
        putf(animation,0x18,NAN); assert(!pose_source(net,i));
        putf(animation,0x18,fixture_clips[i].duration+.01f); assert(!pose_source(net,i));
        putf(animation,0x18,fixture_clips[i].duration);
        source[0x68]^=0xf0; animation[0x10]^=0xf0; assert(!pose_source(net,i));
        source[0x68]^=0xf0; animation[0x10]^=0xf0;
        animation[4]=1; assert(!pose_source(net,i)); animation[4]=2;
        animation[5]=0; assert(!pose_source(net,i)); animation[5]=1;
        putp(animation,8,game+0x1e58aa0); assert(!pose_source(net,i)); putp(animation,8,game+0x1e58a78);
        table[4]^=1; assert(!pose_source(net,i)); table[4]^=1;
    }
    pose_format=test_format; make_buffer=test_buffer; sample_pose=test_sample;
    for (int i=0;i<82;++i) putf(rows,i*48+12,1);
    putf(rows,39*48+16,7); putf(rows,39*48+32,8);
    BYTE original[4096]; memcpy(original,rows,4096);
    GuardPose raise, block;
    invalid_arm=true;
    assert(!decode_pose(&raise,guard_channels,sources[0],.1f) && !memcmp(rows,original,4096));
    invalid_arm=false; missing_arm=true;
    assert(!decode_pose(&block,guard_channels,sources[1],.1f) && !memcmp(rows,original,4096));
    missing_arm=false;
    assert(decode_pose(&raise,guard_channels,sources[0],.1f) && decode_pose(&block,guard_channels,sources[1],.1f));
    arm_tests(rows,original,&raise,&block);
    ShieldMotion selected=cfg.motion;
    cfg.motion=MOTION_CLASSIC;
    Settings saved=cfg;
    cfg.arm_drive=cfg.torso_drive=0;
    /* The spine has equivalent rotations with opposite signs. The mask
       must apply exactly once at both ends and throughout the crossfade. */
    assert(guard_mask[2].joint==7);
    raise.joints[2]=(GuardJoint){{.6f,0,0,.8f},true};
    block.joints[2]=(GuardJoint){{-.6f,0,0,-.8f},true};
    float spine=0;
    for (int i=0;i<=4;++i) {
        memcpy(rows,original,4096);
        assert(blend_guard(rows,&raise,&block,i*.25f,.9f,(GuardMotion){0}));
        if (!i) spine=number(rows,7*48);
        assert(spine>.2f && fabsf(number(rows,7*48)-spine)<1e-6f);
        if (i==2) assert(fabsf(number(rows,39*48))<1e-6f);
    }
    memcpy(rows,original,4096);
    assert(blend_guard(rows,NULL,&block,.2f,.9f,(GuardMotion){0}));
    assert(number(rows,39*48)<0 && number(rows,39*48)>-.15f);
    memcpy(rows,original,4096);
    putf(rows,41*48,NAN);
    assert(!blend_guard(rows,&raise,&block,.1f,.9f,(GuardMotion){0}) && !memcmp(rows,original,41*48));
    memcpy(rows,original,4096);
    sampled[0]=sampled[1]=0;
    guard=(Guard){0}; live_guard=0; putd(melee,0x1c0,-DBL_MAX);
    attempt(70); assert(guard.armed);
    press_at(70.1,false); show_parry(manager,actor,pose);
    float raised=number(rows,39*48);
    assert(raised>.45f && sampled[0]==1 && !sampled[1]);
    assert(number(rows,39*48+16)==7 && number(rows,39*48+32)==8);
    assert(!memcmp(rows,original,39*48) && !memcmp(rows+41*48,original+41*48,4096-41*48));
    memcpy(rows,original,4096);
    press_at(70.26,false); show_parry(manager,actor,pose);
    assert(guard.armed && number(rows,39*48)>=raised);
    memcpy(rows,original,4096);
    press_at(70.39,false); show_parry(manager,actor,pose);
    assert(!guard.armed && number(rows,39*48)>0 && number(rows,39*48)<raised);
    memcpy(rows,original,4096);
    press_at(70.54,false); show_parry(manager,actor,pose); assert(!memcmp(rows,original,4096));
    attempt(71); guard.success=71.10; guard.armed=false; guard.deflected=true; guard.release_age=.10;
    press_at(71.10+cfg.pose_blend*.5,false); show_parry(manager,actor,pose);
    assert(sampled[1]==1 && fabsf(number(rows,39*48))<.0001f);
    memcpy(rows,original,4096);
    press_at(71.22,false); show_parry(manager,actor,pose);
    assert(sampled[1]==2 && number(rows,39*48)<-.45f);
    memcpy(rows,original,4096);
    forget_pose();
    rolling=true; show_parry(manager,actor,pose); rolling=false;
    assert(sampled[1]==2 && !memcmp(rows,original,4096));
    putd(melee,0x1c0,71.20); show_parry(manager,actor,pose); putd(melee,0x1c0,-DBL_MAX);
    assert(sampled[1]==2 && !memcmp(rows,original,4096));
    sources[1][0x74]^=1; show_parry(manager,actor,pose); sources[1][0x74]^=1;
    assert(number(rows,39*48)>.45f);
    memcpy(rows,original,4096);
    press_at(71.52,false); show_parry(manager,actor,pose); assert(!memcmp(rows,original,4096));
    cfg=saved;
    attempt(72); guard.success=72.005; guard.armed=false; guard.deflected=true; guard.release_age=.005;
    press_at(72.05,false); show_parry(manager,actor,pose);
    float braced[4]; memcpy(braced,rows+40*48,sizeof braced);
    assert(braced[0]>.5f && braced[3]>0 && unit_rotation(braced));
    memcpy(rows,original,4096);
    press_at(72.5,false); show_parry(manager,actor,pose); assert(!memcmp(rows,original,4096));
    footwork_tests(rows,original,pose);
    /* A long hold should settle into one source, react to the blow
       and settle again before the normal release blend. */
    cfg.hold_guard=true;
    putf(shield_component,0x50,60);
    attempt(76); press_at(76.20,true); press_at(76.41,true); press_at(76.6,true);
    assert(guard.braced);
    memcpy(rows,original,4096);
    show_parry(manager,actor,pose);
    float rest[4];
    memcpy(rest,rows+40*48,sizeof rest);
    assert(unit_rotation(rest) && rest[0]>.1f);
    guard.block_at=76.62;
    memcpy(rows,original,4096);
    press_at(76.7,true); show_parry(manager,actor,pose);
    assert(number(rows,40*48)>rest[0]);
    memcpy(rows,original,4096);
    press_at(76.90,true); press_at(77.06,true); show_parry(manager,actor,pose);
    assert(!memcmp(rest,rows+40*48,sizeof rest));
    memcpy(rows,original,4096);
    press_at(77.1,false); press_at(77.30,false); show_parry(manager,actor,pose);
    assert(!memcmp(rows,original,4096) && !defending(&guard));
    cfg=saved;
    cfg.motion=selected;
    motion_tests(rows,original,pose,sources);
    continuity_tests(rows,original,pose);
    cfg=shipped;
    reaction_tests(rows,pose);
    for (int i=0;i<POSE_COUNT;++i) putp(list,fixture_clips[i].node*8,NULL);
    putp(net,0xb8,NULL);
    puts("Left shoulder direction, elbow flex, torso lean, early brace, native fallback and roll/spear priority passed.");
}
