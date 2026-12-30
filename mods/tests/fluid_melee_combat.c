#undef NDEBUG
#include <assert.h>
#define MOD_LOG_NAME L"HFW-FluidMeleeCombat-fixture.log"
#include "../FluidMeleeCombat/FluidMeleeCombat.c"

/* Standalone Windows fixture. No loader, game process, or saves. Run from a
   scratch folder with the stock INI beside the test EXE. Optional argv[1]
   checks the installed Steam image's code sites without executing it. */
static BYTE timer[0xc0], actor[0x328], player[0x80], humanoid[0x208], state[0x80];
static BYTE dodge[0xf0], dodge_res[0x58], pool[0x58], regen[0x40], usage[0x20];
static BYTE down[0x98], down_res[0x40], stagger[0x78], stagger_res[0x60];
static BYTE melee[0x400], weapon[0x150], light[0x108], wield[0x58], item[0xb0];
static BYTE clip[0x108], entry[16], manager[0xc0], methods[0xe0], query[0xb8];
static BYTE mover[0x270], slots[0xc0];
static BYTE impact[0x2a0], shape[0xd0], blade[0x90], target[0x48], msg[0x28];
static bool rolling, charging, blocked, submit, attacking;
static bool pinned, pin_on_submit, change_attack, floor_tag, expire;
static int interrupts, releases, called, locomotion_tests;
static float result_seconds;

static void putp(Object base, size_t at, const void *p) { memcpy(base+at,&p,8); }
static void puti(Object base, size_t at, int n) { memcpy(base+at,&n,4); }
static void putw16(Object base, size_t at, uint16_t n) { memcpy(base+at,&n,2); }
static void putf(Object base, size_t at, float n) { memcpy(base+at,&n,4); }
static void putd(Object base, size_t at, double n) { memcpy(base+at,&n,8); }
static void object(Object base, size_t vtable, Id id)
{
    putp(base,0,game+vtable);
    memcpy(base+8,&id,16);
}
static void now(double seconds) { putd(timer,0xa8,seconds); }
static Object get(int slot) { assert(!slot); return player; }
static Object lookup(Object components, Object type)
{
    if (components == item+0xa0 && type == game+0x21a7800) return melee;
    assert(components == actor+0xa0);
    if (type == game+0x21a2dc0) return down;
    if (type == game+0x21aae20) return stagger;
    if (type == game+0x219c770) return dodge;
    if (type == game+0x220a450) return mover;
    assert(false);
    return NULL;
}
static bool active(Object animation, int id, int extra)
{
    assert(animation == manager && !extra);
    return id == 4 ? rolling : id == 5 ? charging : id == 7 ? floor_tag : id == 6 && attacking;
}
static bool can_release(Object s) { assert(s==down); return !pinned; }
static void release_row(Object s, Object row)
{
    assert(s==down && !pinned && row && row==ptr(s,0x60) && integer(s,0x78)==1);
    ++releases;
    putp(s,0x60,NULL); puti(s,0x78,0);
}
static void original_score(Object m, Object c, Object q, Object prior, Object best, BYTE flag, Object frustum)
{
    assert(m==melee && c==target && prior==actor && best==item && frustum==shape);
    assert(!memcmp(q,query,0x20) && !memcmp(q+0x28,query+0x28,sizeof query-0x28));
    assert(ptr(q,0x20)==(blocked ? target+0x20 : NULL));
    if (flag) assert(q==query);
    ++called;
}
static void original_factor(Object model, Object message)
{
    assert(model==actor);
    result_seconds=number(message,0x14);
}
static void original_impact(Object hit_instance, Object victim)
{
    assert(hit_instance==impact && victim==target);
    on_factor(actor,msg);
}
static void event(Object m, Object e)
{
    assert(m==melee && e==msg);
    if (!strcmp((const char *)ptr(e,0x18),"MeleeMoveStart") && e[0x20]) m[0x3c9]=1;
}
static void send_event(const char *name, BYTE begin)
{
    putp(msg,0x18,name); msg[0x20]=begin;
    on_event(melee,msg);
}
static void original_check(Object d, Object m)
{
    if (d[0xa5] || blocked) m[0x10]=1;
}
static void veto(Object obj, Object m)
{
    assert(obj==down || obj==stagger);
    m[0x10]=1;
}
static void tick(Object d, Object update)
{
    assert(d==dodge && !update);
    BYTE check[0x18]={0};
    putp(check,0,game+0x1919718);
    on_check(d,check);
    if (integer(down,0x78)>0) on_down(down,check);
    if (stagger[0x50]) on_stagger(stagger,check);
    submit=!check[0x10];
    if (expire) { putd(d,0x80,-DBL_MAX); return; }
    if (submit) {
        putd(d,0x80,game_seconds());
        putd(d,0x88,-DBL_MAX); /* f16b98 consumes the accepted input. */
        putf(slots,0x10,.00001f); slots[0x20]=1;
        if (pin_on_submit) pinned=true;
        if (change_attack) putd(melee,0x1c0,game_seconds());
    }
}
static void confirm(Object d, Object update)
{
    assert(d==dodge && !update);
    if (rolling) putd(d,0x80,-DBL_MAX);
}
static void stop(Object m, Object event_arg) { assert(m==melee && !event_arg); ++interrupts; }

static void setup(void)
{
    putp(game,0x8982c40,timer);
    putp(actor,0x300,humanoid); putp(player,0x48,actor); putp(humanoid,0x1a8,state);
    putp(state,0,game+0x19614a0); putp(state,0x30,actor);
    putp(humanoid,0x1f0,wield); putp(wield,0x38,item);
    putp(melee,0x30,weapon); putp(melee,0x78,light); putp(melee,0x358,actor+0x20);
    putp(melee,0x250,entry); putp(entry,0,clip); putp(clip,0,game+0x1928c08);
    putp(clip,0x20,"CC_light_1"); puti(melee,0x388,5);
    putp(dodge,0x30,dodge_res); putp(dodge,0x48,actor); putp(dodge,0x58,manager);
    putp(manager,0,methods); putp(methods,0xc8,(void *)active); puti(dodge,0x60,4);
    putp(methods,0xc0,(void *)active); puti(down,0x6c,7); puti(down,0x68,1);
    putp(mover,0,game+0x1988c60); putp(mover,0x48,actor);
    puti(manager,0x50,3); putp(manager,0x58,slots);
    putp(slots,0,"Dodge"); putp(slots,0x40,"Knockdown");
    putp(slots,0x80,"Dodge_Exhausted"); puti(dodge,0x70,2);
    putd(dodge,0x80,-DBL_MAX); putd(dodge,0x88,-DBL_MAX); dodge[0xa5]=1;
    putp(stagger,0x30,stagger_res); putp(down,0x30,down_res); putp(down,0x48,actor);
    object(dodge_res,0x1921898,dodge_id); object(pool,0x1957300,reserve_id);
    object(regen,0x19577b0,regen_id); object(weapon,0x19296b0,weapon_id);
    object(light,0x19287a0,light_id); object(down_res,0x1927e98,down_id);
    object(stagger_res,0x192dfd0,stagger_id);
    putp(impact,0x278,blade); putp(blade,0x80,actor); putp(impact,0x288,shape);
    object(shape,0x19288c0,(Id)ID(a289b87ab4a942c4,ba584772ca418a18));
    get_player=get; component=lookup; score=original_score;
    hit_effect=original_impact; model_factor=original_factor; melee_event=event;
    update_dodge=tick; post_animation=confirm; dodge_check=original_check;
    down_check=stagger_check=veto; interrupt_swing=stop;
    can_end_down=can_release; end_down=release_row;
}

static void presets(void)
{
    wchar_t value[64];
    assert(read_setting_text(filename,L"Combat",L"Preset",value,ARRAYSIZE(value)));
    assert(!wcscmp(value,L"Fluid"));
    assert(configure(&cfg,L"Vanilla") && !loading_resources() && !cfg.shorter && !cfg.windup &&
           !cfg.ground_dodge && !cfg.active_hits && !cfg.parry);
    assert(configure(&cfg,L"Dodge") && cfg.reserve && !cfg.cancels && !cfg.shorter && !cfg.damage &&
           !cfg.ground_dodge && !cfg.active_hits);
    assert(configure(&cfg,L"Recovery") && !loading_resources() && cfg.recovery && cfg.shorter &&
           cfg.ground_dodge && !cfg.active_hits);
    assert(configure(&cfg,L"Responsive") && cfg.reserve && cfg.shorter && !cfg.windup && !cfg.damage);
    assert(cfg.playback==1 && !cfg.direct_roll && !cfg.parry);
    assert(configure(&cfg,L"HZDFreedom") && cfg.unlimited && cfg.extended && cfg.redirect && cfg.damage);
    assert(!configure(&cfg,L"Misspelt") && !cfg.cancels);
    assert(configure(&cfg,value) && !cfg.unlimited && cfg.extended && cfg.recovery && cfg.reserve);
    assert(cfg.turn==300 && cfg.range==6 && cfg.impact && cfg.cancels && cfg.handling);
    assert(cfg.damage && cfg.multiplier==1.5f && cfg.windup && cfg.shorter && cfg.hold==.25f);
    assert(cfg.fresh==.25f && cfg.down_limit==.55f && cfg.prolonged==.9f && cfg.startup==0);
    assert(cfg.active_hits && cfg.ground_dodge && cfg.ground_delay==.18f);
    assert(cfg.early_getup && cfg.floor_minimum==.25f);
    assert(cfg.ramp==.06f && cfg.taper==.42f && cfg.pulse==.16f && cfg.travel==.5f);
    assert(cfg.catchup==.75f && cfg.catchup_speed==6 && cfg.ease==.1f);
    assert(cfg.playback==1.15f && cfg.direct_roll);
    assert(cfg.parry && cfg.key.code[0]==130 && cfg.pad.automatic && cfg.interrupt);
    assert(cfg.combo_window==.08f && cfg.rumble==1);
    assert(cfg.window==.35f && cfg.cooldown==1 && cfg.arc==360 && cfg.facing==-1 && cfg.follow==.35f);
    assert(cfg.guard_cost_percent==30);
    assert(cfg.breather && cfg.hold_guard);
    assert(cfg.motion==MOTION_BLAST && shield_motion(L"invalid")==MOTION_BLAST);
    assert(shield_motion(L"idle")==MOTION_IDLE && shield_motion(L"Orb")==MOTION_ORB &&
           shield_motion(L"CLASSIC")==MOTION_CLASSIC);
    assert(cfg.cancel_on_attack && cfg.success_cooldown==.3f && cfg.trace_after==.6f);
    assert(cfg.hit_pause==.045f && cfg.direction==1 && fabs(cfg.tilt-.31415927f)<1e-6);
    assert(cfg.flash_spread==1 && cfg.heavy_recoil==.45f);
    assert(cfg.shield && cfg.shield_width==2.24f && cfg.shield_impact==.45f && cfg.burst_time==1);
    assert(cfg.step_distance==.25f && cfg.step_time==.15f && cfg.arm_drive==.95f && cfg.torso_drive==1);
    assert(cfg.reaction==1 && cfg.reaction_time==.65f && cfg.shove==1.4f && cfg.shove_time==.55f &&
           cfg.hit_stop==.14f && cfg.kick==1 && cfg.valor==8 && !strcmp(cfg.valor_text,"Parry") && cfg.pose_impact==.3f);
    assert(cfg.pulse_scale==.12f && cfg.recoil==.08f && cfg.pulse_rise==.04f &&
           cfg.pulse_fall==.12f && cfg.flash_offset==.1f);
    assert(cfg.slam && cfg.slam_delay==0);
    assert(cfg.counter_time==1.2f && cfg.counter==1.5f && cfg.severity==75);
    assert(cfg.repel_humans && cfg.repel_light && cfg.repel_medium && cfg.feedback && cfg.burst && cfg.impact_sound);
    assert(cfg.pose_rise==.11f && cfg.pose_blend==.045f && cfg.pose_fade==.18f && cfg.cue_retry==.1f);
    assert(cfg.shield_collapse==.1f);
    assert(cfg.footwork==1 && cfg.floor_grace==.070f);
    assert(fabs(cfg.stand-.18)<1e-6 && fabs(cfg.long_stand-.24)<1e-6);
    assert(cfg.miss==0 && cfg.heavy==0 && cfg.power==0);
    cfg.diagnostics=false;
}

static void resources(void)
{
    Object *rows=calloc(23437,sizeof(Object));
    assert(rows);
    Group g={23437,23437,rows};
    rows[131]=dodge_res; rows[176]=pool; rows[9951]=regen;
    puti(pool,0x20,4); puti(pool,0x24,100); puti(pool,0x28,100);
    puti(pool,0x40,1); puti(pool,0x44,1); putp(pool,0x48,rows+9951);
    putp(dodge_res,0x50,usage); putp(regen,0x38,usage);
    putf(dodge_res,0x48,50); putf(dodge_res,0x4c,.5f); putf(regen,0x30,.75f);
    prepare(&g);
    assert(integer(pool,0x28)==100 && number(regen,0x30)==.75f);
    puti(pool,0x20,3); putp(regen,0x38,NULL); prepare(&g);
    assert(integer(pool,0x24)==100 && number(dodge_res,0x4c)==.5f);
    putp(regen,0x38,usage); prepare(&g);
    assert(integer(pool,0x24)==150 && integer(pool,0x28)==150);
    assert(number(regen,0x30)==.35f && number(dodge_res,0x4c)==.25f && number(dodge_res,0x48)==50);
    puti(pool,0x24,100); puti(pool,0x28,100); putf(dodge_res,0x4c,.5f); putf(regen,0x30,.75f);
    cfg.unlimited=true; prepare(&g); cfg.unlimited=false;
    assert(number(dodge_res,0x48)==0);
    g.count=1428; rows[0]=weapon; rows[1096]=light; putp(weapon,0x20,light);
    putf(light,0x90,5.5f); putf(light,0xe0,180);
    light[8]^=1; prepare(&g); assert(number(light,0x90)==5.5f);
    light[8]^=1; prepare(&g); assert(number(light,0x90)==6 && number(light,0xe0)==300);
    free(rows);
}

static void damage_group(int group_size, const Amount *rows, size_t count)
{
    Object *items=calloc(group_size,sizeof(Object));
    BYTE settings[32][0x70]={0}, clamps[32][0x28]={0}, light_type[0x28]={0}, heavy_type[0x28]={0};
    assert(items && count<=ARRAYSIZE(settings));
    object(light_type,0x18a7420,health_light);
    object(heavy_type,0x18a7420,health_heavy);
    Group group={group_size,group_size,items};
    for (size_t i=0; i<count; ++i) {
        const Amount *row=rows+i;
        assert(row->index<group_size && !items[row->index]);
        Object data=items[row->index]=settings[i];
        if (row->kind==CAP) {
            object(data,0x18acc38,row->id);
            puti(data,0x20,1); puti(data,0x24,1); putp(data,0x28,clamps[i]);
            putp(clamps[i],0,heavy_type); putf(clamps[i],8,(float)row->stock); putf(clamps[i],0x18,75);
        } else {
            object(data,0x18a8098,row->id);
            putp(data,0x20,row->kind==HEALTH_L ? light_type : heavy_type);
            putf(data,0x50,(float)row->stock); putf(data,0x60,25);
        }
    }
    BYTE unrelated[0x70]={0};
    items[0]=unrelated;
    putf(unrelated,0x50,20);
    cfg.damage=false; prepare(&group); cfg.damage=true;
    assert(number(settings[0],0x50)==rows[0].stock);
    /* A late mismatched entry must leave the entire group alone. */
    putf(settings[count-1],0x50,7); prepare(&group);
    assert(number(settings[count-1],0x50)==7);
    if (count>1) assert(number(settings[0],0x50)==rows[0].stock);
    putf(settings[count-1],0x50,(float)rows[count-1].stock);
    putp(settings[0],0x20,unrelated); prepare(&group);
    assert(number(settings[0],0x50)==rows[0].stock);
    putp(settings[0],0x20,rows[0].kind==HEALTH_L ? light_type : heavy_type);
    if (group_size==1428) {
        puti(items[421],0x20,2); prepare(&group);
        assert(number(items[22],0x50)==31);
        puti(items[421],0x20,1);
    }
    prepare(&group); prepare(&group);
    for (size_t i=0; i<count; ++i) {
        if (rows[i].kind==CAP) {
            assert(number(clamps[i],8)==rows[i].stock*1.5f && number(clamps[i],0x18)==75);
        } else {
            assert(number(settings[i],0x50)==rows[i].stock*1.5f && number(settings[i],0x60)==25);
        }
    }
    if (group_size==1428)
        assert(number(items[22],0x50)==46.5f && number(items[755],0x50)==81 &&
               number(ptr(items[421],0x28),8)==81);
    if (group_size==54) assert(number(items[4],0x50)==25.5f);
    assert(number(unrelated,0x50)==20);
    free(items);
}

static void legacy_rolls(void)
{
    Settings saved=cfg;
    cfg.ramp=.09f; cfg.taper=0;
    for (int hz=30; hz<=120; hz*=2) {
        Roll roll={0};
        double distance=0;
        float previous=1,peak=1;
        for (int i=1; i<=hz; ++i) {
            Vector v={3,4,-3,2};
            bool held = extend(&roll,1,(double)i/hz,1.f/hz,true,true,&v);
            assert(v.z==-3 && v.w==2);
            assert((i <= .25*hz) == !held);
            assert(roll.applied >= 1 && roll.applied <= 2.25001f);
            assert(fabsf(roll.applied-previous) <= 1.875f/(cfg.ramp*hz)+.00001f);
            peak=fmaxf(peak,roll.applied);
            previous=roll.applied;
            distance+=sqrt(v.x*v.x+v.y*v.y)/hz;
            Vector repeat={3,4,-3,2};
            float elapsed=roll.held;
            assert(extend(&roll,1,(double)i/hz,1.f/hz,true,true,&repeat)==held);
            assert(repeat.x==v.x && repeat.y==v.y && elapsed==roll.held);
        }
        assert(fabs(distance-7.5)<.006 && peak>2.24f && fabsf(previous-1.5f)<.006f);
        for (int speed=8; speed<=12; speed+=4) {
            Roll short_roll={0};
            double metres=0;
            for (int i=1; i<=hz*3/5; ++i) {
                Vector v={speed,0,0,1};
                extend(&short_roll,1,(double)i/hz,1.f/hz,true,true,&v);
                assert(v.x <= speed*1.5f+6.0001f);
                metres+=v.x/hz;
            }
            assert(fabs(metres-(speed==8 ? 7.125 : 10.6))<.005);
        }
        Vector invalid={41,0,0,0};
        assert(!extend(&roll,1,1,1.f/hz,true,true,&invalid) && invalid.x==41);
        Vector released={2,0,0,1};
        assert(extend(&roll,1,1.005,.005f,true,false,&released) && fabsf(released.x-3)<.025f);
        ++roll_generation;
        Vector tap={4,3,0,1};
        assert(!extend(&roll,1,1.01,.01f,true,false,&tap));
        assert(!roll.extended && !roll.held && !roll.owed && tap.x==4);
        assert(!extend(&roll,1,1.02,.01f,false,true,&tap));
        assert(!extend(&roll,1,1.03,.01f,true,true,&tap));
        Roll brief={0};
        for (int i=1; i<=hz; ++i) {
            Vector v={4,3,0,1};
            bool pressed=i<=.22*hz || (i>.3*hz && i<=.5*hz);
            assert(!extend(&brief,1,(double)i/hz,1.f/hz,true,pressed,&v));
            assert(v.x==4 && v.y==3);
        }
    }
    cfg=saved;
}

static void tapered_rolls(void)
{
    for (int hz=30; hz<=120; hz*=2) {
        float dt=1.f/hz;
        for (int speed=8; speed<=12; speed+=4) {
            Roll roll={0};
            double distance=0;
            float last=1, peak=1;
            int at=0;
            bool fading=false;
            for (int i=1; i<=hz; ++i) {
                Vector v={0,-speed,-2,3}, repeat=v;
                double time=(double)i/hz;
                bool boosted=extend(&roll,1,time,dt,true,true,&v);
                if (time<=.25 || time-dt>=.73) assert(!boosted && v.y==-speed);
                assert(v.x==0 && v.z==-2 && v.w==3);
                assert(-v.y>=speed && -v.y<=1.5f*speed+6.0001f);
                if (roll.applied<last) fading=true;
                if (fading) assert(roll.applied<=last+.00001f);
                if (roll.applied>peak) { peak=roll.applied; at=i; }
                last=roll.applied;
                distance-=v.y*dt;
                if (i==hz*3/5) assert(fabs(distance-(speed==8 ? 7.094729 : 9.953674))<.001);
                float held=roll.held;
                assert(extend(&roll,1,time,dt,true,false,&repeat)==boosted);
                assert(repeat.y==v.y && roll.held==held);
            }
            assert(last==1 && fading && fabs((at-.5)/hz-.31)<=dt);
            /* The integral of each half of the smooth curve is half its duration. */
            assert(fabs(distance-speed-(speed*.5+6)*.24)<.001);
        }
        Roll slow={0}, tap={0};
        float last=3;
        for (int i=1; i<=hz; ++i) {
            Vector v={16.f*(1.f-(float)i/hz),0,0,1}, short_press={8,0,0,1};
            double time=(double)i/hz;
            extend(&slow,1,time,dt,true,time<=.35,&v);
            if (time>.36) assert(slow.applied<=last+.00001f);
            last=slow.applied;
            assert(!extend(&tap,1,time,dt,true,time<.25,&short_press) && short_press.x==8);
        }
        assert(!tap.extended && slow.extended && last==1);
        ++locomotion_tests;
    }

    Roll roll={0};
    Vector v={8,0,0,1};
    assert(!extend(&roll,1,.1,.1f,true,true,&v));
    assert(!extend(&roll,1,.2,.1f,true,true,&v));
    assert(!extend(&roll,1,.249,.049f,true,true,&v));
    assert(!extend(&roll,1,.25,.001f,true,false,&v) && !roll.extended);
    assert(!extend(&roll,1,.35,.1f,true,true,&v));
    assert(!extend(&roll,1,.45,.1f,true,true,&v));
    assert(!extend(&roll,1,.5,.05f,true,true,&v) && roll.extended);
    assert(extend(&roll,1,.6,.1f,true,false,&v) && v.x>14 && v.x<16);
    v=(Vector){0,0,0,1};
    assert(!extend(&roll,1,.7,.1f,true,false,&v) && !v.x);
    v.x=8;
    assert(extend(&roll,1,.8,.1f,true,false,&v) && v.x<14);
    ++roll_generation;
    v.x=8;
    assert(!extend(&roll,1,.81,.01f,true,true,&v) && !roll.extended && v.x==8);
    assert(!extend(&roll,2,.82,.01f,true,true,&v) && roll.held==.01f);
    assert(!extend(&roll,2,.8,.01f,true,true,&v) && roll.held==.01f);
    assert(!extend(&roll,2,.9,.1f,true,true,&v));
    assert(!extend(&roll,2,1,.1f,true,true,&v));
    assert(!extend(&roll,2,1.02,.02f,true,true,&v));
    assert(!extend(&roll,2,1.14,.12f,true,false,&v) && roll.held==0);
    assert(!extend(&roll,2,1.17,.03f,true,true,&v) && !roll.extended);
}
static void targeting(void)
{
    putp(query,0x20,target+0x20);
    for (int i=0;i<6;++i) {
        blocked=i!=1;
        query[0x14]=i!=0;
        query[0x98]=i==3 ? 2 : 0;
        weapon[0x7c]=i==4 ? 1 : 0;
        puti(query,8,i==5 ? 2 : 0);
        on_score(melee,target,query,actor,item,i==2,shape);
        assert(ptr(query,0x20)==target+0x20);
    }
    blocked=false;
    assert(called==6);
}

static void try_dodge(double at, double age, bool expected)
{
    now(at); putd(dodge,0x88,at-age); putd(dodge,0x80,-DBL_MAX);
    submit=false;
    on_update(dodge,NULL);
    assert(submit==expected && dodge[0xa5]==1 && current.window==NORMAL);
}
static void after(void)
{
    rolling=true;
    on_post(dodge,NULL);
    rolling=false;
}

static void combat(void)
{
    Settings saved=cfg;
    cfg.active_hits=false; cfg.miss=.1f; cfg.heavy=.12f; cfg.power=.165f;
    assert(spear(actor)==melee);
    putp(humanoid,0x1f0,NULL); assert(!spear(actor)); putp(humanoid,0x1f0,wield);
    now(1); putd(melee,0x1c0,1); send_event("Damage",1);
    try_dodge(1.01,.01,false);
    putf(msg,0x14,.2f); on_impact(impact,target);
    assert(result_seconds==.1f && number(msg,0x14)==.2f && !light_contact.move);
    send_event("Damage",0); try_dodge(1.04,.01,false);
    try_dodge(1.28,.26,false);
    blocked=true; try_dodge(1.29,.01,false); blocked=false;
    try_dodge(1.30,.2,true);
    assert(interrupts==1); on_post(dodge,NULL); assert(interrupts==1);
    putd(melee,0x1c0,1.31); after(); assert(interrupts==1);
    try_dodge(1.32,0,false);
    now(2); send_event("Damage",1); send_event("Damage",0);
    try_dodge(2.09,.01,false); try_dodge(2.11,.01,true);
    after(); assert(interrupts==2);
    putf(msg,0x14,.067f); on_impact(impact,target); assert(result_seconds==.067f);
    shape[8]^=1; putf(msg,0x14,.2f); on_impact(impact,target); assert(result_seconds==.2f);
    shape[8]^=1; putp(blade,0x80,item); on_impact(impact,target); assert(result_seconds==.2f);
    putp(blade,0x80,actor);
    putp(clip,0x20,"CC_MultiHit_2"); putd(melee,0x1c0,3);
    now(3); send_event("Damage",1); send_event("Damage",0);
    on_impact(impact,target); /* Deferred CC_light_1 while MultiHit_2 is active. */
    assert(!swing.hit && !swing.frozen_until && result_seconds==.1f);
    try_dodge(3.3,0,false); send_event("SecondaryDamage",0); try_dodge(3.6,0,true);
    putp(clip,0x20,"CC_chargedAttack"); putd(melee,0x1c0,4); now(4);
    send_event("Damage",1); send_event("Damage",0);
    try_dodge(4.16,.03,false); try_dodge(4.17,.03,true);
    putp(clip,0x20,"CC_fromRoll_Heavy"); putd(melee,0x1c0,5); now(5);
    send_event("Damage",1); send_event("Damage",0);
    try_dodge(5.11,0,false); try_dodge(5.13,0,true);
    BYTE live[0x50]={0}, evt[0x70]={0};
    putp(evt,0,game+0x19294e8); puti(melee,0x1b4,1);
    putp(live,0x10,evt);putp(evt,0x20,"Damage");puti(melee,0x1b0,1);putp(melee,0x1b8,live);
    try_dodge(5.3,0,false); puti(melee,0x1b0,0);
    puti(melee,0x278,1); try_dodge(5.31,0,false);
    puti(melee,0x27c,1); putp(melee,0x280,entry); try_dodge(5.32,0,true);
    puti(melee,0x278,2); after(); assert(interrupts==6);
    puti(melee,0x278,0); putp(melee,0x250,NULL); puti(melee,0x1c8,2);
    charging=true; try_dodge(6,0,true); after(); assert(interrupts==7);
    charging=false; try_dodge(6.1,0,false);
    BYTE jump[0x20]={0};
    current=(Choice){.veto=down,.window=RISING};
    on_down(down,jump); assert(jump[0x10]);
    current=(Choice){0};
    cfg=saved;
}

static void windups(void)
{
    Settings saved=cfg;
    cfg.startup=.05f; cfg.active_hits=false;
    int before=interrupts;
    puti(melee,0x1c8,0); putp(melee,0x250,entry); puti(entry,8,6);
    putp(clip,0x20,"CC_From_Move_Heavy"); putf(clip,0x28,.734f);
    putd(melee,0x1c0,6.2); putd(melee,0x248,6.4);
    now(6.4); send_event("MeleeMoveStart",1);
    attacking=true;
    try_dodge(6.43,0,false); /* Request was queued early, actual wind-up just started. */
    try_dodge(6.46,.1,false);
    attacking=false; try_dodge(6.47,0,false); attacking=true;
    cfg.windup=false; try_dodge(6.48,0,false); cfg.windup=true;
    blocked=true; try_dodge(6.49,0,false); blocked=false;
    try_dodge(6.50,.03,true); assert(pending.window==WINDUP && pending.relaxed);
    assert(interrupts==before+1); after(); assert(interrupts==before+1);
    putp(clip,0x20,"CC_MultiHit_2"); putf(clip,0x28,.267f);
    putd(melee,0x1c0,6.51); putd(melee,0x248,6.51);
    now(6.51); send_event("MeleeMoveStart",1);
    try_dodge(6.58,0,true); send_event("Damage",1);
    after(); assert(interrupts==before+2); /* Confirmation never interrupts twice. */
    try_dodge(6.59,0,false); send_event("Damage",0);
    try_dodge(6.60,0,false); /* Between the primary and secondary hit. */
    send_event("SecondaryDamage",1); try_dodge(6.61,0,false);
    send_event("SecondaryDamage",0);
    putp(clip,0x20,"CC_light_1"); send_event("MeleeMoveStart",1);
    try_dodge(6.62,0,false); /* Different clip within the committed action. */
    putd(melee,0x1c0,6.63); putd(melee,0x248,6.63);
    send_event("Damage",0); try_dodge(6.71,0,false); /* Missed opening edge. */
    putd(melee,0x1c0,6.72); putd(melee,0x248,6.72);
    putf(clip,0x28,.1f); try_dodge(6.83,0,false); /* Past authored onset. */
    putf(clip,0x28,-1); try_dodge(6.84,0,false);
    send_event("MeleeMoveStart",1); try_dodge(6.85,0,true);
    putd(melee,0x1c0,6.86); after(); assert(interrupts==before+3);
    attacking=false; melee[0x3c9]=0;
    cfg=saved;
}

static int down_ticks;
static void stock_down(Object s, Object update)
{
    assert(s==down && !update);
    ++down_ticks;
}
static void countdowns(void)
{
    BYTE rows[0x30]={0}, first[0x48]={0}, second[0x48]={0};
    object(first,0x1927fc0,(Id)ID(a649132783f7408d,8af1ebd8f948eb22));
    object(second,0x1927fc0,(Id)ID(6369e0624ff54dca,9f46e9a2e6747a80));
    update_down=stock_down;
    putp(down,0x80,rows); puti(down,0x78,2); puti(down,0x7c,2); putf(down,0x74,1);
    putp(rows,0,first); putp(rows,0x18,second);
    putf(rows,8,2.5f); putf(rows,12,2.f); putf(rows,0x20,1); putf(rows,0x24,.35f);
    on_down_update(down,NULL); assert(number(rows,12)==2);
    down[0x58]=1; putp(down,0x48,target);
    on_down_update(down,NULL); assert(number(rows,12)==2);
    putp(down,0x48,actor); down[0x89]=1;
    on_down_update(down,NULL); assert(number(rows,12)==2);
    down[0x89]=0; puti(down,0x7c,1);
    on_down_update(down,NULL); assert(number(rows,12)==2);
    puti(down,0x7c,2); first[8]^=1;
    on_down_update(down,NULL); assert(number(rows,12)==2);
    first[8]^=1; on_down_update(down,NULL);
    assert(number(rows,12)==.55f && number(rows,8)==2.5f && number(rows,0x24)==.35f);
    putf(rows,12,.43f); putf(rows,0x24,1);
    on_down_update(down,NULL); assert(number(rows,12)==.43f && number(rows,0x24)==.55f);
    putf(rows,8,-1); putf(rows,12,2); putf(rows,0x20,FLT_MAX); putf(rows,0x24,FLT_MAX);
    on_down_update(down,NULL);
    assert(number(rows,12)==2 && number(rows,0x24)==FLT_MAX && number(down,0x74)==1);
    assert(down_ticks==8);
    down[0x58]=0; puti(down,0x78,0); puti(down,0x7c,0); putp(down,0x80,NULL);
}

static void reactions(void)
{
    puti(down,0x78,1);down[0x58]=1;
    try_dodge(7,0,false);
    down[0x89]=1;
    try_dodge(7.1,0,false);try_dodge(7.27,.02,false);try_dodge(7.29,.04,true);
    puti(down,0x78,0);
    down[0x58]=down[0x89]=0;try_dodge(7.5,0,false);
    puti(down,0x78,1);down[0x58]=1;
    try_dodge(8,0,false);try_dodge(8.4,0,false);try_dodge(8.8,0,false);
    puti(down,0x78,0);down[0x89]=1;
    try_dodge(9,0,false);try_dodge(9.23,0,false);try_dodge(9.25,.01,true);
    down[0x58]=down[0x89]=0;
    BYTE response[0x100]={0};
    object(response,0x1945460,(Id)ID(2d2bb5e5906f45f0,a7fb02b81fdd040b));
    hit=(Hit){(uintptr_t)actor,10,classify(response)};
    stagger[0x50]=1;putf(stagger,0x64,.29f);try_dodge(10.29,0,false);
    putf(stagger,0x64,.31f);try_dodge(10.31,.01,true);
    hit.kind=LARGE_HIT;try_dodge(10.4,0,false);
    putf(stagger,0x64,.5f);try_dodge(10.5,0,true);
    hit.kind=PUSHED;try_dodge(10.55,0,false);
    putf(stagger,0x64,.65f);try_dodge(10.65,0,true);
    hit.kind=NO_HIT;try_dodge(10.66,0,false);
    hit.kind=LARGE_HIT; putp(state,0,NULL);try_dodge(10.67,0,false);
    putp(state,0,game+0x19614a0);
    rolling=true;try_dodge(10.68,0,false);rolling=false;
    stagger[0x50]=0;
}

static void immediate_cancels(void)
{
    int before=interrupts;
    putp(clip,0x20,"CC_From_Move_Heavy"); putf(clip,0x28,.734f);
    putd(melee,0x1c0,12); putd(melee,0x248,12); puti(melee,0x1c8,1);
    attacking=true; now(12); send_event("MeleeMoveStart",1);
    try_dodge(12.001,.002,false); /* Input before the swing. */
    try_dodge(12.002,0,true);
    assert(pending.window==WINDUP && interrupts==before+1 && number(slots,0x10)==cfg.pulse);
    /* An accepted exit still forfeits the swing if the graph never rolls. */
    now(12.26); expire=true; on_update(dodge,NULL); expire=false;
    assert(!pending.actor && interrupts==before+1);
    after(); assert(interrupts==before+1);

    BYTE live[0x50]={0}, evt[0x70]={0};
    putp(clip,0x20,"CC_MultiHit_2"); putd(melee,0x1c0,12.3);
    now(12.4); send_event("Damage",1);
    putp(live,0x10,evt); putp(evt,0,game+0x19294e8); putp(evt,0x20,"Damage");
    puti(melee,0x1b0,1); putp(melee,0x1b8,live); puti(melee,0x1b4,0);
    try_dodge(12.41,0,false); puti(melee,0x1b4,1);
    puti(live,0,1); try_dodge(12.42,0,false);
    puti(live,4,1); try_dodge(12.43,0,false); putp(live,8,target);
    puti(melee,0x1c8,3); try_dodge(12.44,0,false); puti(melee,0x1c8,0);
    puti(melee,0x278,2); try_dodge(12.45,0,false); puti(melee,0x278,1);
    putp(clip,0x20,"unknown"); try_dodge(12.46,0,false); putp(clip,0x20,"CC_MultiHit_2");
    blocked=true; try_dodge(12.47,0,false); blocked=false;
    assert(interrupts==before+1);
    try_dodge(12.48,0,true);
    assert(pending.window==MID_SWING && pending.relaxed && interrupts==before+2);
    after(); assert(interrupts==before+2 && !pending.actor);

    puti(melee,0x278,0); puti(melee,0x1b0,0); putp(melee,0x1b8,NULL);
    send_event("Damage",0); try_dodge(12.49,0,true);
    assert(pending.window==MID_SWING && interrupts==before+3); after();
    send_event("SecondaryDamage",1); send_event("SecondaryDamage",0);
    try_dodge(12.491,0,true); assert(pending.window==SWING && interrupts==before+4); after();
    putp(clip,0x20,"CC_chargedAttack"); putd(melee,0x1c0,12.6);
    now(12.7); send_event("Damage",1); send_event("Damage",0);
    change_attack=true; try_dodge(12.71,0,true); change_attack=false;
    assert(interrupts==before+4 && number(slots,0x10)==.00001f); after();
    send_event("Damage",1); send_event("Damage",0);
    try_dodge(12.711,0,true); assert(pending.window==SWING && interrupts==before+5);
    after(); attacking=false; melee[0x3c9]=0;
    putd(melee,0x1c0,-DBL_MAX); putp(melee,0x250,NULL);

    /* The pulse only extends a live, valid Dodge boolean and never shortens it. */
    putf(slots,0x10,.19f); extend_request(dodge); assert(number(slots,0x10)==.19f);
    putf(slots,0x10,.01f); slots[0x20]=0; extend_request(dodge); slots[0x20]=1;
    slots[0xd]=1; extend_request(dodge); slots[0xd]=0;
    puti(dodge,0x64,1); extend_request(dodge); puti(dodge,0x64,3); extend_request(dodge);
    puti(dodge,0x64,0); cfg.pulse=0; extend_request(dodge); cfg.pulse=.16f;
    assert(number(slots,0x10)==.01f); extend_request(dodge); assert(number(slots,0x10)==.16f);
}

static void slam_rolls(void)
{
    int before=interrupts;
    BYTE live[0x50]={0}, evt[0x70]={0};
    object(clip,0x1928c08,slam_id); putp(clip,0x20,"CC_hitLand");
    putp(melee,0x250,entry); puti(entry,8,6); puti(melee,0x1c8,4); attacking=true;
    putd(melee,0x1c0,13); putd(melee,0x248,13.1);
    assert(!safe_queue(melee) && move_index(melee)==-1);
    mover[0x151]=1; try_dodge(13.11,0,false); /* Same tag during take-off. */
    mover[0x151]=0; now(13.2); send_event("Damage",1);
    try_dodge(13.2,0,false); mover[0x151]=1;
    try_dodge(13.21,.01,false); /* No pre-landing input. */
    cfg.slam=false; try_dodge(13.22,0,false); cfg.slam=true;
    clip[8]^=1; try_dodge(13.23,0,false); clip[8]^=1;
    attacking=false; try_dodge(13.24,0,false); attacking=true;
    puti(melee,0x278,2); try_dodge(13.25,0,false); puti(melee,0x278,0);
    cfg.active_hits=false; try_dodge(13.26,0,false); cfg.active_hits=true;
    blocked=true; try_dodge(13.27,0,false); blocked=false;
    try_dodge(13.28,0,true);
    assert(pending.window==SLAM_ROLL && pending.cancel && interrupts==before+1);
    after(); now(13.434); send_event("Damage",0);
    cfg.active_hits=false; try_dodge(13.44,0,true); after(); cfg.active_hits=true;
    /* A buffered heavy can remain type 1. Import the already live frame-zero
       damage interval when the first text event was missed. */
    puti(melee,0x1c8,1); putd(melee,0x1c0,13.5);
    puti(melee,0x1b0,1); puti(melee,0x1b4,1); putp(melee,0x1b8,live);
    putp(live,0x10,evt); putp(evt,0x20,"Damage");
    object(evt,0x19294e8,(Id)ID(d4f9fc2a57c8497c,be82a2457ddf1d8c));
    evt[8]^=1; try_dodge(13.52,0,false); evt[8]^=1;
    cfg.slam_delay=.05f; try_dodge(13.53,0,false); try_dodge(13.59,0,true); after();
    cfg.slam_delay=0; puti(melee,0x1b0,0); putp(melee,0x1b8,NULL);
    putd(melee,0x1c0,13.8); now(14.04); send_event("Damage",0);
    try_dodge(14.05,0,true); after();
    assert(interrupts==before+4 && !pending.actor);
    attacking=false; mover[0x151]=0; putd(melee,0x1c0,-DBL_MAX); putp(melee,0x250,NULL);
    memset(clip+8,0,16);
    puts("Slam landing, damage import, active hits, delayed roll, input consumption and air isolation passed.");
}

static void ground_rolls(void)
{
    BYTE row[0x18]={0}, first[0x48]={0};
    object(first,0x1927fc0,(Id)ID(a649132783f7408d,8af1ebd8f948eb22));
    down[0x58]=1; putp(down,0x60,first); putp(down,0x80,row);
    puti(down,0x78,1); puti(down,0x7c,1); putp(row,0,first);
    putf(row,8,1); putf(row,12,.4f);
    try_dodge(15,0,false); mover[0x151]=1;
    try_dodge(15.2,0,false); floor_tag=true;
    try_dodge(15.4,0,false); try_dodge(15.57,0,false);
    mover[0x151]=0; try_dodge(15.59,0,false); mover[0x151]=1;
    try_dodge(15.6,0,false); try_dodge(15.77,0,false);
    try_dodge(15.79,.2,false); /* Earlier than the latest landing. */
    pinned=true; try_dodge(15.8,0,false); pinned=false;
    cfg.ground_dodge=false; try_dodge(15.81,0,false); cfg.ground_dodge=true;
    mover[0x151]=0; try_dodge(15.815,0,false); mover[0x151]=1;
    try_dodge(15.82,0,false);
    puti(down,0x68,-1); try_dodge(16.02,0,false); puti(down,0x68,1);
    putf(row,12,-FLT_MAX); try_dodge(16.03,0,false); putf(row,12,.3f);
    first[8]^=1; try_dodge(16.04,0,false); first[8]^=1;
    puti(down,0x78,2); try_dodge(16.05,0,false); puti(down,0x78,1);
    blocked=true; try_dodge(16.06,0,false); blocked=false;
    pin_on_submit=true; try_dodge(16.07,0,true); pin_on_submit=false;
    assert(pinned && !releases && number(slots,0x10)==.00001f);
    pinned=false; try_dodge(16.08,0,true);
    assert(releases==1 && pending.window==GROUND_ROLL && number(slots,0x10)==cfg.pulse);
    after(); assert(releases==1 && !pending.actor);
    /* The timer can end while the graph is still in Knockdown. */
    putp(down,0x80,NULL); puti(down,0x7c,0);
    pinned=true; try_dodge(16.1,0,false); pinned=false;
    try_dodge(16.11,0,true);
    assert(releases==1 && pending.window==GROUND_ROLL && number(slots,0x10)==cfg.pulse);
    after();
    floor_tag=false; down[0x58]=0; mover[0x151]=0;
    try_dodge(16.12,0,false); assert(!fall.active && !fall.grounded);
}

static BYTE net[0xc0], timing[0x60], dash_timing[0x60], pose_msg[0x20];
static bool expect_open;
static float observed_delta;

static bool stock_duration(Object result, Object definition, Object network, uint16_t source)
{
    assert(definition && network && source==5306);
    return (*result=0);
}

static void stock_pose(Object m, Object message)
{
    assert(m==manager && ptr(message,0x10)==target);
    observed_delta=number(message,0x18);
    BYTE value=0;
    assert(!on_duration(&value,dash_timing,net,5306) && !value);
    assert(!on_duration(&value,timing,target,5306) && !value);
    assert(on_duration(&value,timing,net,5306)==expect_open && value==expect_open);
    message[8]=1;
}

static void pose(float dt, float expected, bool opens)
{
    expect_open=opens;
    pose_msg[8]=0;
    putf(pose_msg,0x18,dt);
    on_pose(manager,pose_msg);
    assert(pose_msg[8] && number(pose_msg,0x18)==dt && !evaluating.timing);
    assert(fabsf(observed_delta-expected)<.000001f);
}

static void animations(void)
{
    static BYTE animation[0x98], network_asset[0x110], instance[0x48], def[0xc0];
    static BYTE nodes[10399*8], nav[0x60], attrs[16], machine[0x48], rows[235*0x30], tests[1347*8];
    uint16_t checks[]={1095,1096,1097,1098};
    object(animation,0x18c20e0,manager_id); object(network_asset,0x1825868,network_id);
    putp(manager,0x30,animation); putp(manager,0x48,actor); putp(manager,0xb8,instance);
    putp(animation,0x58,network_asset); putp(instance,0x38,network_asset);
    putp(instance,0x40,net); putp(network_asset,0xf8,def); putp(net,0,def);
    puti(def,0xb0,10399); putp(def,0xb8,nodes); putp(nodes,355*8,nav);
    puti(nav,0,10); putw16(nav,8,355); putw16(nav,0x1a,1); putp(nav,0x48,attrs);
    putp(attrs,0,machine); putw16(machine,0xa,0x2a); putw16(machine,0x12,235);
    putp(machine,0x18,rows); putw16(machine,0x2a,1347); putp(machine,0x30,tests);
    Object row=rows+107*0x30;
    putp(row,0,checks); putw16(row,0x2a,6076); putw16(row,0x20,4);
    putp(tests,1096*8,timing); putw16(timing,0,0x26a); putw16(timing,0x48,5306);
    puti(timing,0x54,-1); puti(timing,0x58,97); memcpy(dash_timing,timing,sizeof timing);
    putp(pose_msg,0,game+0x18b1708); putp(pose_msg,0x10,target);
    animate=stock_pose; duration_test=stock_duration;
    putp(melee,0x250,entry); puti(entry,8,6); puti(melee,0x1c8,0);
    putd(melee,0x1c0,18); putd(melee,0x248,18); putf(clip,0x28,.4f);
    attacking=true;
    for (size_t i=0;i<ARRAYSIZE(strikes);++i) {
        putp(clip,0x20,strikes[i].name);
        pose(.02f,.023f,false);
    }
    puti(melee,0x1c8,2); putp(clip,0x20,"CC_chargedAttack");
    pose(.02f,.023f,false); pose(0,0,false); pose(.12f,.12f,false);
    charging=true; pose(.02f,.02f,false); charging=false;
    rolling=true; pose(.02f,.02f,false); rolling=false;
    stagger[0x50]=1; pose(.02f,.02f,false); stagger[0x50]=0;
    down[0x58]=1; pose(.02f,.02f,false); down[0x58]=0;
    puti(melee,0x1c8,4); pose(.02f,.02f,false); puti(melee,0x1c8,0);
    putp(clip,0x20,"Rider_CC_Light_1"); pose(.02f,.02f,false);
    putp(clip,0x20,"CC_light_1"); attacking=false; pose(.02f,.02f,false); attacking=true;
    pose_msg[0x1c]=1; pose(.02f,.02f,false); pose_msg[0x1c]=0;
    putp(manager,0x48,target); pose(.02f,.02f,false); putp(manager,0x48,actor);
    animation[8]^=1; pose(.02f,.02f,false); animation[8]^=1;
    now(18); send_event("MeleeMoveStart",1);
    try_dodge(18.36,0,false); /* 400ms / 1.15 ends before 360ms. */
    cfg.playback=1; pose(.02f,.02f,false);
    blocked=true; try_dodge(18.37,0,false); blocked=false; pose(.02f,.02f,false);
    try_dodge(18.38,0,true); assert(pending.cancel); pose(.02f,.02f,true);
    BYTE value=0;
    assert(!on_duration(&value,timing,net,5306) && !value);
    checks[1]=1130; pose(.02f,.02f,false); checks[1]=1096;
    timing[0x58]^=1; pose(.02f,.02f,false); timing[0x58]^=1;
    network_asset[8]^=1; pose(.02f,.02f,false); network_asset[8]^=1;
    slots[0xa0]=1; pose(.02f,.02f,false); slots[0xa0]=0;
    slots[0x20]=0; pose(.02f,.02f,false); slots[0x20]=1;
    cfg.direct_roll=false; pose(.02f,.02f,false); cfg.direct_roll=true;
    down[0x58]=1; pose(.02f,.02f,false); down[0x58]=0;
    putd(dodge,0x80,18.39); pose(.02f,.02f,false); putd(dodge,0x80,18.38);
    pose(.02f,.02f,true); after(); pose(.02f,.02f,false);
    int before=interrupts; putd(dodge,0x90,18.39); try_dodge(18.39,0,true);
    assert(interrupts==before && !pending.cancel);
    after(); cfg.playback=1.15f;
    putp(row,0,NULL); attacking=false;
}

#include "fluid_parry.h"
#include "fluid_movement.h"
#include "fluid_pose.h"
#include "fluid_impact.h"
#include "fluid_reaction.h"

/* Check our signatures and MinHook's ability to decode the actual entry
   instructions on a private copy. Never call a game function or load a save. */
static void image_test(const wchar_t *path)
{
    assert(supported_game(path));
    FILE *file=_wfopen(path,L"rb");
    assert(file);
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 nt;
    assert(fread(&dos,sizeof dos,1,file)==1 && !fseek(file,dos.e_lfanew,SEEK_SET));
    assert(fread(&nt,sizeof nt,1,file)==1);
    for (unsigned i=0;i<nt.FileHeader.NumberOfSections;++i) {
        IMAGE_SECTION_HEADER section;
        assert(fread(&section,sizeof section,1,file)==1);
        if (memcmp(section.Name,".text",5) && memcmp(section.Name,".rdata",6)) continue;
        long pos=ftell(file);
        assert(section.VirtualAddress+section.SizeOfRawData<0x8990000);
        assert(!fseek(file,section.PointerToRawData,SEEK_SET));
        assert(fread(game+section.VirtualAddress,1,section.SizeOfRawData,file)==section.SizeOfRawData);
        assert(!fseek(file,pos,SEEK_SET));
    }
    fclose(file);
    assert((uintptr_t)ptr(game,0x1961550)==nt.OptionalHeader.ImageBase+0xa6da10);
    putp(game,0x1961550,game+0xa6da10);
    assert(compatible());
    cfg.extended=false;
    game[0xa6da10]^=1; assert(!compatible());
    cfg.step_distance=0; assert(!compatible());
    cfg.shove=0; assert(compatible());
    game[0xa6da10]^=1; cfg.step_distance=.25f; cfg.shove=1.4f; cfg.extended=true;
    game[0x11dd150]^=1; assert(!compatible()); cfg.air_dodge=false; assert(compatible());
    game[0x11dd150]^=1; cfg.air_dodge=true;
    float protection=cfg.protection;
    game[0x94e030]^=1; assert(!compatible()); cfg.protection=0; assert(compatible());
    game[0x94e030]^=1; cfg.protection=protection;
    game[0x87f350]^=1; assert(!compatible()); cfg.parry_pose=false; assert(compatible());
    game[0x87f350]^=1; cfg.parry_pose=true;
    game[0x2dddf0]^=1; assert(!compatible()); cfg.shield=false; assert(compatible());
    game[0x2dddf0]^=1; cfg.shield=true;
    game[0x6ae7d0]^=1; assert(!compatible()); game[0x6ae7d0]^=1;
    game[0xd31960]^=1; assert(!compatible()); game[0xd31960]^=1;
    game[0x8e7530]^=1; assert(!compatible()); cfg.ground_exit=false; assert(compatible());
    game[0x8e7530]^=1; cfg.ground_exit=true;
    game[0x8e9300]^=1; assert(!compatible()); cfg.early_getup=false; assert(compatible());
    game[0x8e9300]^=1; cfg.early_getup=true;
    game[0xf6f680]^=1; assert(!compatible()); cfg.parry=false; assert(compatible());
    game[0xf6f680]^=1; cfg.parry=true;
    game[0xda421f]^=1; assert(!compatible()); cfg.breather=false; assert(compatible());
    game[0xda421f]^=1; cfg.breather=true;
    game[0x1171710]^=1; assert(!compatible()); cfg.hold_guard=false; assert(compatible());
    game[0x1171710]^=1; cfg.hold_guard=true;
    game[0x94b880]^=1; assert(!compatible()); cfg.hit_pause=0; assert(compatible());
    game[0x94b880]^=1; cfg.hit_pause=.045f;
    game[0xf6f366]^=1; assert(!compatible()); game[0xf6f366]^=1;
    static const unsigned pad_sites[]={0x1c6f30,0x1c6ecb,0x1c6f83,0x1c6fc0,0x1c6fdb,0x8d0d0,0x8d0ec,0x4424a,0x443d8,0x443f4};
    static const unsigned rumble_sites[]={0x312320,0x312688,0x31269f,0x3126cf,0x3126f9,0x312718,0x142b2c0,0x2d7f40};
    PadBinding pad_choice=cfg.pad;
    for (size_t i=0;i<ARRAYSIZE(pad_sites);++i) {
        game[pad_sites[i]]^=1; assert(!compatible());
        cfg.pad=(PadBinding){0}; assert(compatible()); cfg.pad=pad_choice; game[pad_sites[i]]^=1;
    }
    for (size_t i=0;i<ARRAYSIZE(rumble_sites);++i) {
        game[rumble_sites[i]]^=1; assert(!compatible());
        cfg.rumble=0; assert(compatible()); cfg.rumble=1; game[rumble_sites[i]]^=1;
    }
    static const unsigned freeze_sites[]={0xd95550,0xd95740,0xd682b0,0x1000415};
    static const unsigned kick_sites[]={0xaef438,0x301ff0,0x302340,0x3022c0,0x302860};
    static const unsigned valor_sites[]={0xffdf60,0xffdfc2,0xffe0e2,0x10002f0,0x1000317,0x1001258};
    static const unsigned recoil_sites[]={0x10a06f8,0x10a0802,0x10a48a0,0x10aa890,0x1eca80,0x10a4a30};
    static const struct { const unsigned *site; size_t count; float *setting; } impact_sites[]={
        {freeze_sites,ARRAYSIZE(freeze_sites),&cfg.hit_stop}, {kick_sites,ARRAYSIZE(kick_sites),&cfg.kick},
        {valor_sites,ARRAYSIZE(valor_sites),&cfg.valor}, {recoil_sites,ARRAYSIZE(recoil_sites),&cfg.severity}
    };
    for (size_t i=0;i<ARRAYSIZE(impact_sites);++i) for (size_t j=0;j<impact_sites[i].count;++j) {
        float chosen=*impact_sites[i].setting;
        assert(chosen>0);
        game[impact_sites[i].site[j]]^=1; assert(!compatible());
        *impact_sites[i].setting=0; assert(compatible());
        *impact_sites[i].setting=chosen; game[impact_sites[i].site[j]]^=1;
    }
    game[0x1292630]^=1; assert(!compatible());
    cfg.feedback=cfg.burst=false; assert(compatible());
    game[0x145ca20]^=1; assert(!compatible()); cfg.impact_sound=false; assert(compatible());
    game[0x145ca20]^=1; cfg.impact_sound=true;
    game[0xd65480]^=1; assert(!compatible()); game[0xd65480]^=1;
    cfg.feedback=cfg.burst=true; game[0x1292630]^=1;
    game[0xf16d40]^=1; assert(!compatible()); game[0xf16d40]^=1;
    game[0xf76100]^=1; assert(!compatible());game[0xf76100]^=1;
    game[0x8e8b80]^=1; assert(!compatible()); cfg.direct_roll=false; assert(!compatible());
    cfg.parry=false; assert(compatible());
    game[0xa71e30]^=1; assert(!compatible()); cfg.playback=1; assert(!compatible());
    cfg.parry_pose=false; assert(!compatible()); cfg.ground_exit=false; assert(!compatible());
    cfg.early_getup=false; assert(compatible()); cfg.early_getup=true;
    cfg.parry_pose=true; cfg.ground_exit=true;
    cfg.direct_roll=true; cfg.parry=true; game[0x8e8b80]^=1; assert(!compatible());
    game[0xa71e30]^=1; cfg.playback=1.15f; assert(compatible());
    DWORD old;
    assert(VirtualProtect(game,0x1800000,PAGE_EXECUTE_READ,&old));
    assert(MH_Initialize()==MH_OK && create_hooks());
    assert(MH_EnableHook(MH_ALL_HOOKS)==MH_OK);
    assert(install_velocity() && ptr(game,0x1961550)==(Object)on_velocity);
    assert(MH_Uninitialize()==MH_OK);
    assert(compatible()==false);
    putp(game,0x1961550,game+0xa6da10);
    assert(compatible());
    puts("Steam build, all selected hook prologues, installation and restoration verified on a private image copy.");
}

int wmain(int argc, wchar_t **argv)
{
    game=VirtualAlloc(NULL,0x8990000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    assert(game);
    setup(); presets(); resources();
    damage_group(54,shared_light,ARRAYSIZE(shared_light));
    damage_group(1428,spear_hits,ARRAYSIZE(spear_hits));
    damage_group(217,combo_hits,ARRAYSIZE(combo_hits));
    legacy_rolls(); tapered_rolls(); targeting(); combat(); windups(); countdowns(); reactions();
    immediate_cancels(); slam_rolls(); ground_rolls(); animations();
    assert(locomotion_tests==3);
    parry_tests();
    movement_tests();
    pose_tests();
    if (argc>1) image_test(argv[1]);
    assert(VirtualFree(game,0,MEM_RELEASE));
    puts("Presets, damage and caps, extended rolls at 30/60/120 Hz, targeting, hit pause, grounded attack playback, dodge transitions, floor contact, pins and recovery passed.");
    return 0;
}
