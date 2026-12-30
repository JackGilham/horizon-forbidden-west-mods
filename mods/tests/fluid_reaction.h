/* The combat stance from t_std_idle_01_shield on the adult rig: parent,
   rotation and position of every joint the reaction reads or places. The
   numbers were decoded from player group 5537. */
typedef struct { int joint, parent; float q[4], at[3]; } StanceJoint;
static const StanceJoint stance[]={
    {0,-1,{-0.0000035f,0.0000002f,0.0000033f,1.0000000f},{0.00000f,0.00000f,0.00000f}},
    {1,0,{-0.0000035f,0.0000002f,0.0000033f,1.0000000f},{0.11807f,0.13314f,0.00000f}},
    {2,1,{0.5391647f,0.6063934f,0.4805498f,0.3326566f},{-0.12047f,-0.09638f,0.69859f}},
    {3,2,{0.0082085f,-0.0418602f,-0.0860803f,0.9953746f},{0.00424f,0.05521f,0.00048f}},
    {4,3,{0.0173042f,-0.0413439f,-0.1130712f,0.9925755f},{0.00542f,0.04858f,0.00091f}},
    {5,4,{0.0233288f,-0.0407630f,-0.0811835f,0.9955921f},{0.00446f,0.04872f,0.00126f}},
    {6,5,{0.0093756f,-0.0416824f,-0.0224135f,0.9988355f},{0.00146f,0.04897f,0.00066f}},
    {7,6,{0.0007525f,-0.0421009f,0.0006382f,0.9991129f},{0.00002f,0.04900f,0.00006f}},
    {33,7,{0.1982286f,0.0013312f,0.0213608f,0.9799221f},{0.00000f,0.20635f,-0.03812f}},
    {34,33,{-0.2407421f,0.1958070f,-0.0138811f,0.9505315f},{0.00260f,0.05409f,-0.00059f}},
    {35,34,{0.0106067f,0.1945610f,-0.0127616f,0.9807500f},{0.00052f,0.05396f,-0.00011f}},
    {36,35,{0.0066067f,0.1930816f,-0.0057087f,0.9811439f},{0.00009f,0.05400f,-0.00002f}},
    {38,7,{0.8368673f,-0.5417939f,0.0735981f,0.0263808f},{-0.05592f,0.12879f,-0.03586f}},
    {39,38,{-0.0149144f,0.2516833f,0.1708454f,0.9524940f},{0.00000f,-0.21487f,0.00000f}},
    {40,39,{0.7682698f,0.0000118f,0.0000585f,0.6401261f},{0.00000f,-0.26062f,0.00000f}},
    {41,40,{0.0085151f,0.5693441f,-0.0360565f,0.8212641f},{0.00001f,-0.24227f,0.00000f}},
    {71,2,{0.8501149f,-0.4187868f,-0.1167177f,0.2971518f},{-0.10485f,-0.00022f,0.00008f}},
    {72,71,{0.3401310f,0.0000001f,0.0000004f,0.9403781f},{0.00000f,0.46181f,0.00000f}},
    {73,72,{-0.5726059f,0.1477516f,-0.2663493f,0.7611504f},{0.00000f,0.38817f,0.00000f}},
    {76,2,{-0.4572454f,0.2567618f,0.2100473f,0.8251547f},{0.10485f,-0.00022f,0.00008f}},
    {77,76,{0.5548279f,-0.0000012f,-0.0000130f,0.8319652f},{0.00000f,-0.46181f,0.00000f}},
    {78,77,{-0.6040915f,0.0441682f,-0.1847536f,0.7739437f},{0.00000f,-0.38817f,0.00000f}}
};
/* The same joints as guard_mask in 7394 at 150 ms and 9650 at 300 ms. */
static const float real_block[][4]={
    {0.006576f,-0.078707f,-0.033842f,0.996302f},
    {-0.017602f,-0.078847f,-0.019342f,0.996544f},
    {-0.015474f,-0.077876f,-0.001816f,0.996841f},
    {0.002714f,0.004192f,0.556538f,0.830807f},
    {0.063824f,0.352746f,0.203071f,0.911186f},
    {0.599811f,0.000000f,0.000000f,0.800141f},
    {0.115315f,0.501638f,-0.423587f,0.745410f},
    {-0.746496f,0.636006f,-0.148782f,0.126902f},
    {0.447405f,0.132583f,0.094960f,0.879337f},
    {0.730308f,0.000000f,0.000000f,0.683118f},
    {0.085157f,-0.045323f,-0.057828f,0.993655f}
};
static const float real_guard[][4]={
    {-0.036644f,0.069456f,-0.041281f,0.996057f},
    {-0.027786f,0.074860f,-0.014376f,0.996703f},
    {-0.011887f,0.078672f,-0.001886f,0.996828f},
    {-0.051456f,-0.054304f,0.513189f,0.855009f},
    {0.158370f,-0.089522f,0.664622f,0.724695f},
    {0.117075f,-0.000001f,-0.000006f,0.993123f},
    {-0.044418f,0.026297f,-0.128058f,0.990422f},
    {0.812482f,-0.533893f,-0.165077f,0.166071f},
    {-0.327226f,0.326385f,0.436964f,0.771660f},
    {0.673175f,0.000007f,0.000045f,0.739483f},
    {0.110671f,0.248047f,0.010335f,0.962350f}
};
_Static_assert(ARRAYSIZE(real_block)==ARRAYSIZE(guard_mask),"guard joints");
static void real_sample(Object animation, float t, Object rig, Object map, Object buffer, Object scratch)
{
    test_sample(animation,t,rig,map,buffer,scratch);
    const float (*pose)[4]=animation==pose_clips[FRONT_BLOCK] ? real_block : real_guard;
    Object rotations=ptr(ptr(buffer,0x20),8);
    for (unsigned i=0;i<ARRAYSIZE(guard_mask);++i) memcpy(rotations+(guard_mask[i].joint+1)*16,pose[i],16);
}
typedef struct { float at[82][3], turn[82][4]; } Figure;

static void stand(Object rows)
{
    memset(rows,0,4096);
    for (int i=0;i<82;++i) {
        putf(rows,i*48+12,1);
        for (int k=0;k<3;++k) putf(rows,i*48+32+4*k,1);
    }
    for (unsigned i=0;i<ARRAYSIZE(stance);++i) {
        memcpy(rows+stance[i].joint*48,stance[i].q,16);
        memcpy(rows+stance[i].joint*48+16,stance[i].at,12);
    }
}
static Figure figure(Object rows)
{
    Figure f={0};
    f.turn[0][3]=1;
    for (unsigned i=0;i<ARRAYSIZE(stance);++i) {
        int j=stance[i].joint, up=stance[i].parent;
        float q[4], at[3];
        memcpy(q,rows+j*48,16); memcpy(at,rows+j*48+16,12);
        assert(unit_rotation(q));
        if (up<0) { memcpy(f.turn[j],q,16); memcpy(f.at[j],at,12); continue; }
        rotate(at,f.turn[up],at);
        for (int k=0;k<3;++k) f.at[j][k]=f.at[up][k]+at[k];
        compose_rotation(f.turn[j],f.turn[up],q);
    }
    return f;
}
static float apart(const float *a, const float *b)
{
    float d[]={a[0]-b[0],a[1]-b[1],a[2]-b[2]};
    return sqrtf(dot3(d,d));
}
static float turned(const float *a, const float *b)
{
    float dot=0;
    for (int i=0;i<4;++i) dot+=a[i]*b[i];
    return 114.59156f*acosf(fminf(1,fabsf(dot)));
}

/* Joint numbers in the skeleton: chest 7, head 36, left shoulder 39 to
   wrist 41, ankles 73 and 78. The left boot leads in this stance. */
static void body_tests(Object rows)
{
    BYTE original[4096];
    stand(rows); memcpy(original,rows,4096);
    const Figure before=figure(rows);
    assert(before.at[78][1]>before.at[73][1]+.8f && before.at[41][2]>.8f);
    for (int bearing=0;bearing<360;bearing+=15) for (int way=-1;way<=1;way+=2) {
        float rad=bearing*.017453293f, push[]={-sinf(rad),-cosf(rad)};
        BlowReaction r={.push={push[0],push[1]},.way=way,.strength=1,.arm=1};
        assert(!react_body(rows,&r) && !memcmp(rows,original,4096));
        /* Give under the blow. */
        r.absorb=1;
        assert(react_body(rows,&r));
        Figure f=figure(rows);
        float tipped=0, gave=0;
        for (int k=0;k<2;++k) {
            tipped+=push[k]*((f.at[33][k]-f.at[2][k])-(before.at[33][k]-before.at[2][k]));
            gave+=push[k]*(f.at[2][k]-before.at[2][k]);
        }
        assert(tipped>.05f && fabsf(gave-.14f)<.001f);
        assert(fabsf(before.at[2][2]-f.at[2][2]-.14f)<.001f);
        for (int k=0;k<2;++k) {
            int ankle=k ? 78 : 73;
            assert(apart(f.at[ankle],before.at[ankle])<.004f && turned(f.turn[ankle],before.turn[ankle])<.1f);
        }
        assert(turned(f.turn[36],before.turn[36])<.6f*turned(f.turn[7],before.turn[7]));
        /* Throw it aside at each height. */
        float height[3];
        for (int lift=-1;lift<=1;++lift) {
            memcpy(rows,original,4096);
            r.absorb=0; r.sweep=1; r.lift=lift;
            assert(react_body(rows,&r));
            f=figure(rows);
            float across=f.at[41][0]-f.at[39][0];
            assert(way*across>.22f && f.at[41][1]>f.at[39][1]+.15f);
            height[lift+1]=f.at[41][2]-f.at[39][2];
            assert(before.at[2][2]-f.at[2][2]>.09f);
        }
        assert(height[0]+.1f<height[1] && height[1]+.05f<height[2]);
        /* Everything the reaction does not own stays exactly as it was. */
        for (int j=0;j<82;++j) {
            bool owned=false;
            for (unsigned i=0;i<ARRAYSIZE(carried);++i) owned|=carried[i]==j;
            if (!owned) assert(!memcmp(rows+j*48,original+j*48,16));
            if (j!=HIPS) assert(!memcmp(rows+j*48+16,original+j*48+16,32));
        }
        memcpy(rows,original,4096);
    }
    /* Only the boot behind the push digs in, then lifts on its way back. */
    BlowReaction dig={.push={0,-1},.way=-1,.strength=1,.arm=1,.sweep=1,.stance=.13f,.hop=.04f};
    assert(react_body(rows,&dig));
    Figure f=figure(rows);
    assert(apart(f.at[78],before.at[78])<.004f);
    assert(fabsf(before.at[73][1]-f.at[73][1]-.13f)<.01f && f.at[73][2]>before.at[73][2]+.03f);
    memcpy(rows,original,4096);
    dig.push[1]=1;
    assert(react_body(rows,&dig));
    f=figure(rows);
    assert(apart(f.at[73],before.at[73])<.02f && f.at[78][1]>before.at[78][1]+.10f);
    /* A bad rotation or position anywhere leaves the whole pose alone. */
    for (unsigned i=0;i<ARRAYSIZE(reacting);++i) for (int part=0;part<2;++part) {
        BYTE spoiled[4096];
        memcpy(rows,original,4096); putf(rows,reacting[i]*48+16*part,NAN); memcpy(spoiled,rows,4096);
        assert(!react_body(rows,&dig) && !memcmp(rows,spoiled,4096));
    }
    memcpy(rows,original,4096);
    puts("Body reaction from 24 bearings, both throws at three heights, planted boots and rejected rows passed.");
}

static Vector shoved(double time, float dt)
{
    Vector v={0}, again={0};
    now(time);
    parry_step(state,actor,dodge,&v,time,dt); parry_shove(state,actor,dodge,&v,time,dt);
    parry_step(state,actor,dodge,&again,time,dt); parry_shove(state,actor,dodge,&again,time,dt);
    assert(v.x==again.x && v.y==again.y);
    return v;
}
static void place_foe(double degrees)
{
    double rad=degrees*.017453292519943295;
    putd(foe,0xd8,3*sin(rad)); putd(foe,0xe0,3*cos(rad));
}

static void shove_tests(void)
{
    Settings saved=cfg;
    cfg.step_distance=0; cfg.extended=false;
    assert(walking_velocity_needed());
    const int rates[]={30,60,73,120};
    double at=600;
    for (unsigned r=0;r<ARRAYSIZE(rates);++r) for (int bearing=0;bearing<360;bearing+=45)
        for (int heavy=0;heavy<2;++heavy) {
            at+=3;
            float dt=1.f/rates[r];
            place_foe(bearing);
            attempt(at);
            Vector still=shoved(at,dt);
            assert(!still.x && !still.y);
            assert(contact_at(at+.05,foe,actor,robot)==-1 && guard.shove.active);
            guard.point.heavy=heavy;
            double x=0, y=0, first=0, last=0;
            for (int n=0;n<=(int)(.6*rates[r])+1;++n) {
                double t=at+.05+n*(double)dt;
                /* Letting go of the button does not cut it short. */
                if (n) press_at(t,false);
                Vector v=shoved(t,dt);
                double speed=hypot(v.x,v.y);
                if (n==1) first=speed;
                else if (n>1) assert(speed<=last+1e-5);
                last=speed;
                x+=v.x*dt; y+=v.y*dt;
            }
            double want=1.4*(heavy ? 1.45 : 1), rad=bearing*.017453292519943295;
            assert(fabs(x+want*sin(rad))<1e-4 && fabs(y+want*cos(rad))<1e-4);
            assert(first>5 && first<12 && !last && !guard.shove.active);
        }
    /* Holding the stick towards the attacker cannot cancel the push, and
       full control is back as it ends. */
    at+=3; place_foe(0); attempt(at);
    assert(contact_at(at+.05,foe,actor,robot)==-1);
    double walked=0;
    float control=0;
    for (int n=0;n<=36;++n) {
        Vector v={0,5,0,0};
        double t=at+.05+n/60.;
        if (n) press_at(t,false); else now(t);
        parry_shove(state,actor,dodge,&v,t,1/60.f);
        if (n<=18) assert(v.y<0);
        control=v.y;
        if (n<33) walked+=v.y/60;
    }
    assert(walked<-.55 && control==5);
    /* Rough ground drops the floor for a few ticks. Keep going through it,
       stop pushing in the air and carry on after a landing. */
    for (int gap=1;gap<=2;++gap) {
        at+=3; attempt(at);
        assert(contact_at(at+.05,foe,actor,robot)==-1);
        int pushed=0;
        for (int n=0;n<=33;++n) {
            double t=at+.05+n/60.;
            bool airborne=n>=5 && n<5+(gap==1 ? 4 : 10);
            mover[0x151]=!airborne;
            if (n) press_at(t,false);
            float v=shoved(t,1/60.f).y;
            if (v<0) ++pushed;
            if (airborne) assert((v<0)==(n<9));
        }
        assert(pushed==(gap==1 ? 33 : 27));
    }
    /* Whatever takes over from the guard also ends the push, for good. */
    for (int route=0;route<6;++route) {
        at+=3;
        place_foe(0);
        attempt(at);
        assert(contact_at(at+.05,foe,actor,robot)==-1);
        assert(shoved(at+.05,.0167f).y<0);
        if (route==0) rolling=true;
        if (route==1) putd(melee,0x1c0,at+.06);
        if (route==2) stagger[0x50]=1;
        if (route==3) putd(dodge,0x80,at+.06);
        if (route==4) focus_ok=false;
        if (route==5) putp(game,0x8982c40,other);
        assert(!shoved(at+.0667,.0167f).y);
        rolling=false; stagger[0x50]=0; focus_ok=true;
        putd(melee,0x1c0,-DBL_MAX); putd(dodge,0x80,-DBL_MAX); putp(game,0x8982c40,timer);
        if (route!=5) assert(!shoved(at+.0834,.0167f).y);
        guard=(Guard){0}; live_guard=0;
    }
    /* A held block, an ordinary guard and the setting at zero never push. */
    at+=3; attempt(at);
    for (int n=1;n<=30;++n) press_at(at+n/60.,true);
    assert(guard.braced && contact_at(at+.5,foe,actor,robot)==-1 && guard.block_at==at+.5);
    assert(!shoved(at+.5,.0167f).y);
    guard=(Guard){0}; live_guard=0;
    cfg.shove=0; assert(!walking_velocity_needed());
    at+=3; attempt(at); assert(contact_at(at+.05,foe,actor,robot)==-1 && !guard.shove.active);
    assert(!shoved(at+.05,.0167f).y);
    cfg=saved;
    guard=(Guard){0}; live_guard=0;
    puts("Pushback distance and direction at 30/60/73/120 Hz, heavy blows, steering, rough ground, six interruptions and held blocks passed.");
}

/* Watch the whole pose from the press to the end, as the player would. */
static void weight_tests(Object rows, Object pose)
{
    enum { PLAIN, ROLL, SPEAR, SECOND, BLOCKED, ROUTES };
    Settings saved=cfg;
    BYTE original[4096], last[4096];
    stand(rows); memcpy(original,rows,4096);
    const Figure before=figure(rows);
    const int rates[]={30,60,120};
    double at=800;
    for (int route=0;route<ROUTES;++route) for (unsigned r=0;r<ARRAYSIZE(rates);++r) {
        int hz=rates[r];
        double dt=1./hz, cut=.20;
        at+=4;
        guard=(Guard){0}; forget_pose(); place_foe(0);
        putf(shield_component,0x50,60); putp(damage_component,0x98,event_link);
        attempt(at);
        if (route==BLOCKED) for (int n=1;n<=hz/2;++n) press_at(at+n*dt,true);
        double hit=route==BLOCKED ? at+.5 : at+3*dt;
        if (route!=BLOCKED) for (int n=1;n<=3;++n) press_at(at+n*dt,true);
        assert(contact_at(hit,foe,actor,robot)==-1);
        guard.point.side=guard.point.lift=0; guard.point.heavy=false;
        float drop=0, back=0, forward=0, open=0, most=0, travelled=0, boot=0;
        memcpy(last,original,4096);
        int stop=(int)ceil(cut*hz-1e-6), settled=-1;
        for (int n=0;n<=hz;++n) {
            double t=hit+n*dt;
            if (n) press_at(t,route==BLOCKED);
            if (n==stop && route==ROLL) rolling=true;
            if (n==stop && route==SPEAR) putd(melee,0x1c0,t);
            if (n==stop && route==SECOND) { guard.success=t; guard.point.push[0]=1; guard.point.push[1]=0; }
            if (n && (route==ROLL || route==SPEAR) && n>=stop) press_at(t+1e-7,false);
            memcpy(rows,original,4096);
            show_parry(manager,actor,pose);
            Figure f=figure(rows);
            float moved=0;
            if (n) for (unsigned i=0;i<ARRAYSIZE(carried);++i) {
                float a[4], b[4];
                memcpy(a,rows+carried[i]*48,16); memcpy(b,last+carried[i]*48,16);
                moved=fmaxf(moved,turned(a,b));
            }
            Figure then=figure(last);
            if (n) travelled=fmaxf(travelled,apart(f.at[HIPS],then.at[HIPS]));
            most=fmaxf(most,moved);
            float ahead=(f.at[33][1]-f.at[2][1])-(before.at[33][1]-before.at[2][1]);
            drop=fmaxf(drop,before.at[2][2]-f.at[2][2]);
            back=fmaxf(back,-ahead); forward=fmaxf(forward,ahead);
            open=fmaxf(open,f.at[39][0]-f.at[41][0]);
            boot=fmaxf(boot,apart(f.at[78],before.at[78]));
            memcpy(last,rows,4096);
            bool same=!memcmp(rows+HIPS*48,original+HIPS*48,48);
            if (same && settled<0 && n*dt>.1) settled=n;
            if (!same) settled=-1;
        }
        /* No frame may tear, even where one motion replaces another. */
        assert(most<(hz==30 ? 85 : hz==60 ? 58 : 34) && travelled<(hz==30 ? .16f : hz==60 ? .10f : .06f));
        assert(boot<.012f);
        if (route==BLOCKED) assert(drop>.04f && drop<.09f && back>.035f && back<.06f && open<.35f);
        else assert(drop>.11f && back>.07f);
        if (route==PLAIN) assert(forward>.02f && open>.36f && settled*dt>.70 && settled*dt<.95);
        if (route==ROLL || route==SPEAR) assert(settled>0 && settled*dt<=cut+yield_time+dt+1e-6);
        if (route==BLOCKED) assert(guard.sustain);
        rolling=false; putd(melee,0x1c0,-DBL_MAX);
        press_at(hit+1.5,false);
    }
    /* Off means the 0.18 pose, and the shield's own follow-up is separate. */
    guard=(Guard){0}; forget_pose(); cfg.reaction=0;
    attempt(at+5); assert(contact_at(at+5.05,foe,actor,robot)==-1);
    press_at(at+5.10,false); memcpy(rows,original,4096); show_parry(manager,actor,pose);
    assert(!memcmp(rows+HIPS*48,original+HIPS*48,48) && !memcmp(rows+NECK*48,original+NECK*48,96));
    cfg=saved;
    puts("Absorb, throw and settle at 30/60/120 Hz, with a roll, a spear attack, a second blow and a held block, stay continuous.");
}

/* A stand-in for the whole stagger: the stance with its hips dropped and
   tipped back, the shield arm out and the thighs turned, all moving. */
static bool lost_channel;
static void throw_sample(Object animation, float t, Object rig, Object map, Object buffer, Object scratch)
{
    real_sample(animation,t,rig,map,buffer,scratch);
    if (animation!=pose_clips[FRONT_BLOCK]) return;
    Object places=buffer+0x700, turns=ptr(ptr(buffer,0x20),8);
    putp(buffer,0x50,places);
    for (int j=0;j<82;++j) {
        static const float none[4]={0,0,0,1};
        memcpy(turns+(j+1)*16,none,16);
    }
    for (unsigned i=2;i<ARRAYSIZE(stance);++i) {
        int j=stance[i].joint;
        float q[4], bend[4]={0,0,0,1};
        memcpy(q,stance[i].q,16);
        if (j==39) spin(bend,.9f+.4f*sinf(5*t),0,0);
        if (j==71 || j==76) spin(bend,(j==71 ? .2f : -.2f)*sinf(5*t),0,0);
        compose_rotation(q,q,bend);
        if (j==HIPS) {
            spin(bend,.5f*cosf(3*t),0,0);
            compose_rotation(q,bend,q);
        }
        memcpy(turns+(j+1)*16,q,16);
    }
    const float hips[]={-.03f,-.12f,.66f+.06f*cosf(6*t)};
    memcpy(places+(HIPS+1)*16,hips,12);
    if (lost_channel) puti(buffer,0x38,integer(buffer,0x38)&~(int)(0x80000000u>>10));
}

static void throw_tests(Object rows, Object pose)
{
    Settings saved=cfg;
    BYTE original[4096], last[4096];
    stand(rows);
    memcpy(original,rows,4096);
    BodyPose body;
    assert(sample_pose_clip(&body,body_channels,net,FRONT_BLOCK,.3) && body.has[0]);
    /* Her own root and ground rows can point anywhere. The clip still lands
       in model space, turned to the attacker, and only on its own joints. */
    for (int heading=0;heading<360;heading+=60) for (int bearing=-110;bearing<=110;bearing+=55) {
        float q[4], turn=bearing*.017453293f, shown=0;
        memcpy(rows,original,4096);
        spin(q,0,0,heading*.017453293f);
        memcpy(rows+GROUND*48,q,16);
        BYTE before[4096]; memcpy(before,rows,4096);
        assert(throw_body(rows,&body,turn,1,1,&shown) && fabsf(shown-turn)<1e-6f);
        Figure f=figure(rows);
        float want[4], at[3];
        spin(q,0,0,turn);
        compose_rotation(want,q,body.q[0]);
        rotate(at,q,body.hips);
        assert(turned(f.turn[HIPS],want)<.1f && apart(f.at[HIPS],at)<1e-4f);
        for (int j=0;j<82;++j) {
            bool owned=false;
            for (unsigned i=0;i<ARRAYSIZE(carried);++i) owned|=carried[i]==j;
            if (!owned) assert(!memcmp(rows+j*48,before+j*48,48));
            else if (j!=HIPS) assert(!memcmp(rows+j*48+16,before+j*48+16,32));
        }
        /* Half way is never under the lower of the two stances. */
        memcpy(rows,before,4096);
        float origin[3], base[4], low[3];
        memcpy(base,before+GROUND*48,16);
        memcpy(origin,before+GROUND*48+16,12);
        low[0]=lowest_foot(rows,base,origin);
        for (int n=1;n<8;++n) {
            memcpy(rows,before,4096);
            assert(throw_body(rows,&body,turn,n/8.f,n/8.f,&shown) && fabsf(shown-turn*n/8)<1e-6f);
            low[1]=lowest_foot(rows,base,origin);
            memcpy(rows,before,4096);
            assert(throw_body(rows,&body,turn,1,1,&shown));
            low[2]=lowest_foot(rows,base,origin);
            assert(low[1]>=fminf(low[0],low[2])-.002f);
        }
    }
    /* Nothing changes for a zero weight or a row that is not a rotation. */
    float shown=0;
    memcpy(rows,original,4096);
    assert(!throw_body(rows,&body,0,0,0,&shown) && !memcmp(rows,original,4096));
    for (unsigned i=0;i<ARRAYSIZE(carried)+3;++i) {
        BYTE spoiled[4096];
        memcpy(rows,original,4096);
        putf(rows,i<ARRAYSIZE(carried) ? carried[i]*48 : i==ARRAYSIZE(carried) ? HIPS*48+16 :
                  i==ARRAYSIZE(carried)+1 ? GROUND*48+16 : 0,NAN);
        memcpy(spoiled,rows,4096);
        assert(!throw_body(rows,&body,0,1,1,&shown) && !memcmp(rows,spoiled,4096));
    }
    /* A channel the clip leaves out keeps the game's joint. */
    lost_channel=true;
    memcpy(rows,original,4096);
    assert(sample_pose_clip(&body,body_channels,net,FRONT_BLOCK,.3) && !body.has[7] && carried[7]==9);
    assert(throw_body(rows,&body,0,1,1,&shown) && !memcmp(rows+9*48,original+9*48,16));
    lost_channel=false;

    /* The whole reaction as the player sees it. */
    enum { PLAIN, ROLL, SECOND, THEN_BLOCK, REAR, PARTIAL, STRONG, ROUTES };
    const Figure before=figure(original);
    const int rates[]={30,60,120};
    double at=900;
    for (int route=0;route<ROUTES;++route) for (unsigned r=0;r<ARRAYSIZE(rates);++r) {
        int hz=rates[r];
        double dt=1./hz, cut=.30;
        at+=4;
        cfg.reaction=route==PARTIAL ? .5f : route==STRONG ? 1.5f : 1;
        guard=(Guard){0}; forget_pose(); place_foe(route==REAR ? 170 : 0);
        putf(shield_component,0x50,60); putp(damage_component,0x98,event_link);
        attempt(at);
        for (int n=1;n<=3;++n) {
            press_at(at+n*dt,true);
            memcpy(rows,original,4096); show_parry(manager,actor,pose);
        }
        assert(throw_ready && !wing_turn(&guard,at+3*dt));
        double hit=at+3*dt;
        assert(contact_at(hit,foe,actor,robot)==-1);
        guard.point.side=guard.point.lift=0; guard.point.heavy=false;
        /* The wing faces the attacker at once. */
        assert(route==REAR ? fabsf(fabsf(wing_turn(&guard,hit+1e-6))-1.92f)<1e-4f : !wing_turn(&guard,hit+1e-6));
        memcpy(last,rows,4096);
        float most=0, travelled=0, moved_head=0, swing=0, shown_turn=0;
        int stop=(int)ceil(cut*hz-1e-6), settled=-1;
        for (int n=0;n<=(int)(1.2*hz);++n) {
            double t=hit+n*dt;
            bool hold=route==THEN_BLOCK;
            if (n) press_at(t,hold);
            if (n==stop && route==ROLL) { rolling=true; press_at(t+1e-7,false); }
            if (n==stop && route==SECOND) { guard.success=t; guard.point.push[0]=1; guard.point.push[1]=0; }
            if (n==stop && route==THEN_BLOCK) guard.block_at=t;
            memcpy(rows,original,4096);
            show_parry(manager,actor,pose);
            Figure f=figure(rows), then=figure(last);
            float step=0;
            for (unsigned i=0;i<ARRAYSIZE(carried);++i) {
                float a[4], b[4];
                memcpy(a,rows+carried[i]*48,16); memcpy(b,last+carried[i]*48,16);
                step=fmaxf(step,turned(a,b));
            }
            most=fmaxf(most,step);
            travelled=fmaxf(travelled,apart(f.at[HIPS],then.at[HIPS]));
            moved_head=fmaxf(moved_head,apart(f.at[36],before.at[36]));
            swing=fmaxf(swing,turned(f.turn[39],before.turn[39]));
            shown_turn=fmaxf(shown_turn,fabsf(atomic_load(&posed_turn)));
            memcpy(last,rows,4096);
            bool same=!memcmp(rows+HIPS*48,original+HIPS*48,48);
            if (same && settled<0 && n*dt>.1) settled=n;
            if (!same) settled=-1;
        }
        assert(most<(hz==30 ? 75 : hz==60 ? 42 : 24) && travelled<(hz==30 ? .20f : hz==60 ? .12f : .07f));
        if (route==PARTIAL) assert(moved_head>.10f && swing>20);
        else assert(moved_head>.28f && swing>60);
        if (route==REAR) assert(shown_turn>1.5f);
        else if (route!=SECOND) assert(!shown_turn);
        if (route==ROLL) assert(settled>0 && settled*dt<=cut+yield_time+dt+1e-6);
        if (route==PLAIN || route==PARTIAL || route==REAR) assert(settled*dt>.70 && settled*dt<.95);
        if (route==THEN_BLOCK) assert(guard.sustain && !atomic_load(&posed_turn));
        rolling=false;
        press_at(hit+1.5,false);
    }
    cfg=saved;
    memcpy(rows,original,4096);
    puts("Full-body throw in model space from every heading, planted boots, rejected rows and seven routes at 30/60/120 Hz passed.");
}

/* Runs while pose_tests still has its synthetic clips and skeleton in place. */
static void reaction_tests(Object rows, Object pose)
{
    Settings saved=cfg;
    BYTE original[4096];
    memcpy(original,rows,4096);
    InitializeCriticalSection((void *)(actor+0x298)); InitializeCriticalSection((void *)(foe+0x298));
    for (int i=0;i<3;++i) putd(actor,0xd8+8*i,0);
    cfg.hold_guard=true;
    cfg.feedback=cfg.burst=cfg.impact_sound=cfg.breather=cfg.shield=cfg.diagnostics=false;
    putf(row,0x60,50); putf(shield_component,0x50,60); putp(damage_component,0x98,event_link);
    putd(melee,0x1c0,-DBL_MAX);
    body_tests(rows);
    shove_tests();
    impact_tests();
    sample_pose=real_sample;
    weight_tests(rows,pose);
    sample_pose=throw_sample;
    throw_tests(rows,pose);
    sample_pose=test_sample;
    putf(row,0x60,0); guard=(Guard){0}; live_guard=0; forget_pose();
    DeleteCriticalSection((void *)(actor+0x298)); DeleteCriticalSection((void *)(foe+0x298));
    memcpy(rows,original,4096);
    cfg=saved;
}
