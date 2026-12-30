#pragma once

/* Exercise the real row, input and gameplay callbacks against small native
   layout fixtures. None of the function pointers below execute game code. */
static BYTE foe[0x328], other[0x328], person[0x60], receiver[0x60], buddy[0x50], fact[0x48];
static BYTE bank[0x4900], input_msg[0x20], action[4], collision[0xb0], damage_component[0xc0];
static BYTE rewards[0xf0], recoiling[0x1e0];
static BYTE event_link[0x50], event_data[0xe0], row[0x70], human_type[0x50], robot[0x50], light_hp[0x50];
static BYTE scene[16], scene_vt[0x48], wing[0x40], flash[0x40], wing_instance[0x290], flash_instance[0x290];
static BYTE module[0x500], event_owner[0x28], wing_config[0xb0];
static BYTE shock_config[0xb0], sound[0x280], audio_device[0x80];
static BYTE guard_fx[2][0x40], guard_audio[2][0x280], guard_components[2][0xb0];
static int played, block_sparks, break_sparks, block_sounds, break_sounds;
static Pose break_pose;
static BYTE mesh_asset[0xd0], mesh_instance[0xd0];
static int additions, removals, moves, quit_count, links_count, burst_stops;
static Pose shown, flash_pose;
static bool human, focus_ok=true;
static Id test_size;
static float want_severity=75;
static int want_part=7;
static int packets, descriptions, cleared, registered, emitted, stopped, forwarded;
static float submitted;
static unsigned pause_count;
static int breathers;
static BYTE shield_component[0xa0], shield_settings[0x58];
static int debits, pool_reads;
static float adjustment=1;
static Object test_pool(Object owner, int kind)
{
    assert(owner==actor && kind==5);
    ++pool_reads;
    return shield_component;
}

static float test_severity(Object settings, float parameter)
{
    assert(settings==row && parameter==number(collision,0x8c));
    return number(settings,0x60);
}

static float test_cost(Object stamina, float cost, Object usage_type, int mode)
{
    assert(stamina==shield_component && !usage_type && !mode);
    return cost*adjustment;
}

static void test_spend(Object stamina, float cost, Object usage_type, int mode)
{
    assert(TryAcquireSRWLockExclusive(&guard_lock));
    ReleaseSRWLockExclusive(&guard_lock);
    ++debits;
    float adjusted=test_cost(stamina,cost,usage_type,mode);
    putf(stamina,0x50,fmaxf(0,number(stamina,0x50)-adjusted));
}
static void test_breather(Object ai, Object local)
{
    assert(local==player && ai==ptr(game,0x8983168));
    assert(TryAcquireSRWLockExclusive(&guard_lock));
    ReleaseSRWLockExclusive(&guard_lock);
    ++breathers;
}
static void model_pause(Object enemy, Object msg, int mode)
{
    assert(enemy==foe && mode==1 && !((uintptr_t)msg&15));
    assert(ptr(msg,0)==game+0x18b14b8 && !ptr(msg,8));
    assert(number(msg,0x10)==0 && number(msg,0x14)==cfg.hit_pause && cfg.hit_pause>0);
    ++pause_count;
}

static Object test_lookup(Object list, Object type)
{
    if (list==foe+0xa0 && type==game+0x21dd440) return human ? person : NULL;
    if (list==foe+0xa0 && type==game+0x21c2750) return recoiling;
    if (list==actor+0xa0) {
        if (type==game+0x21b49f0) return receiver;
        if (type==game+0x21b5020) return rewards;
        if (type==game+0x21a3080 || type==game+0x21bc370 || type==game+0x21e6c30) return NULL;
    }
    return lookup(list,type);
}

static Id *get_size(Object facts, Id *out, const Id *key, Object name)
{
    assert(facts==timer && !memcmp(key,foe+8,16) && name==fact && integer(fact,0x18)==1);
    *out=test_size;
    return out;
}

static void original_input(Object d, Object m) { assert(d==dodge && m==input_msg); }
static bool physical_button;
static int local_input(Object ignored, int id) { assert(!ignored && !id); return 0; }
static bool read_sample(Object ignored, int slot, Object sample)
{
    assert(!ignored && !slot);
    sample[0x20+130]=physical_button;
    return true;
}
static bool is_focused(void) { return focus_ok; }
static Object index_of_action(Object in, Object a, BYTE *zero)
{
    assert(in==bank && a==action && !*zero);
    return action;
}
static void press_at(double time, bool hold)
{
    Object key=bank+0x28+36*130;
    key[0xc]=key[4]; key[4]=hold;
    now(time);
    on_combat_input(dodge,input_msg);
}
static void attempt(double time)
{
    press_at(time-.01,false);
    press_at(time,true);
}
static Object describe(Object info, BYTE kind, Object source, Object refs, Object model, BYTE flag)
{
    assert(source==actor && kind==9 && refs==actor+0x190 && model==actor && !flag);
    assert(!((uintptr_t)info&15));
    ++descriptions;
    return info;
}
static Object new_event(Object mgr, Object parent, BYTE chain, Object info)
{
    assert(!mgr && !parent && chain==1 && info);
    return event_link;
}
static Object attacker_model(Object source) { assert(source==actor); return actor; }
static int default_part(Object enemy) { assert(enemy==foe); return 7; }
static void finish_description(Object info) { assert(info); --descriptions; }
static Object init_packet(Object data, Object event, Object header, float hp, const float *impulse,
                          float severity, int part)
{
    assert(!((uintptr_t)data&15) && event==event_link && ptr(header,0)==human_type);
    assert(integer(header,8)==(8|64) && hp==0 && severity==want_severity && part==want_part);
    for (size_t i=0; i<4; ++i) assert(!impulse[i]);
    putp(data,0x40,retain(event_owner));
    return data;
}
static void send_packet(Object enemy, Object data)
{
    assert(enemy==foe && !memcmp(data+0x98,collision+0x48,24) && data[0xb0]);
    assert(number(data,0x50)==-1 && descriptions==1);
    ++packets;
}
static void release_object(Object obj)
{
    assert(integer(obj,0x18)>0);
    InterlockedDecrement((LONG *)(obj+0x18));
}
static void clear_packet(Object ref) { assert(!ptr(ref,0x20)); ++cleared; }
static void stock_row(Object strike, Object contact, Object setting, Object data,
                      Object flags, Object found, Object part)
{
    assert(strike==impact && contact==collision && data==collision+0x30 && flags && *found==0 && *part==42);
    submitted=number(setting,0x50);
    assert(!memcmp(setting,row,0x50) && !memcmp(setting+0x54,row+0x54,0x1c));
    ++forwarded;
}
static float contact_at(double time, Object from, Object to, Object type)
{
    int before=forwarded, flags=0;
    BYTE found=0, part=42;
    now(time);
    putp(collision,0,to+0x20); putp(event_data,0x90,from+0x20);
    putp(damage_component,0x68,from+0x20); putp(row,0x20,type);
    on_melee_row(impact,collision,row,collision+0x30,(Object)&flags,&found,&part);
    assert(!found && part==42 && number(row,0x50)==25.5f && !descriptions && !integer(fact,0x18));
    return forwarded==before ? -1 : submitted;
}
static Object create_effect(Object asset, BYTE visible, Object unused, const Pose *at)
{
    assert(visible && !unused && (asset==wing || asset==flash || asset==guard_fx[0] || asset==guard_fx[1]));
    if (asset==flash && shield.instance) flash_pose=*at;
    else if (asset==guard_fx[1]) {
        assert(!shield.instance && guard.hidden && (guard.cues&CUE_BLOCK));
        break_pose=*at;
        ++break_sparks;
    } else if (asset==guard_fx[0] || (asset==wing && shield.instance && (guard.cues&CUE_BLOCK))) {
        assert(isfinite(at->position[0]) && at->position[1]>.2 && at->position[2]>.2);
        assert(asset==guard_fx[0] || !effects.guard_hits[0].particles);
        ++block_sparks;
    }
    else assert(at->position[0]==-.38f && at->position[1]==.65f && at->position[2]==1.35f);
    Object instance=asset==flash ? flash_instance : wing_instance;
    assert(!integer(instance,0x18));
    putp(instance,0x270,timer); puti(instance,0x8c,0x10000000);
    return instance;
}
static void add_effect(Object owner, Object entry_ptr)
{
    if (entry_ptr==mesh_instance+0x60) {
        assert(owner==scene && additions==removals && integer(mesh_instance,0x18)==1);
        ++additions; puti(mesh_instance,0x8c,0x10000200);
        return;
    }
    assert(owner==scene && (entry_ptr==wing_instance+0x60 || entry_ptr==flash_instance+0x60));
    ++registered;
}
static void emit_effect(Object instance)
{
    assert(integer(instance,0x18)==1 && registered==emitted+1);
    ++emitted;
}
static void end_effect(Object *slot)
{
    assert(*slot==wing_instance || *slot==flash_instance);
    if (*slot==wing_instance) ++stopped;
    else ++burst_stops;
    putp(*slot,0x270,NULL); puti(*slot,0x8c,0);
    release_object(*slot);
    *slot=NULL;
}
static void gameplay(Object m) { assert(m==module); }
static void fx_tick(double time) { now(time); on_effect_tick(module); }
static void play_impact(Object audio)
{
    assert(integer(audio,0x18)==2 && !audio[0x74] && audio_device[0x20]);
    if (audio==guard_audio[0]) ++block_sounds;
    else if (audio==guard_audio[1]) ++break_sounds;
    else assert(audio==sound);
    ++played;
}

static void cue_tests(void)
{
    /* A turn of the game loop can deliver impact before the first raise.
       A missing scene must not drop sound or schedule it twice. */
    int visuals=emitted, voices=played;
    attempt(48);
    assert(contact_at(48.02,foe,actor,robot)==-1 && guard.cues==(CUE_FLASH|CUE_SOUND));
    putp(game,0x26c5e68,NULL);
    fx_tick(48.03); fx_tick(48.04);
    assert(guard.cues==CUE_FLASH && emitted==visuals && played==voices+1);
    putp(game,0x26c5e68,scene);
    fx_tick(48.05); fx_tick(48.06);
    assert(!guard.cues && !sparks.effect && emitted==visuals+1 && played==voices+1);

    attempt(49);
    assert(contact_at(49.01,foe,actor,robot)==-1);
    audio_device[0x20]=0;
    fx_tick(49.02); fx_tick(49.03);
    assert(guard.cues==CUE_SOUND && emitted==visuals+2 && played==voices+1);
    audio_device[0x20]=1;
    putp(game,0x8952338,NULL); fx_tick(49.04);
    putp(game,0x8952338,timer); game[0x894db71]=0; fx_tick(49.05);
    assert(guard.cues==CUE_SOUND && played==voices+1); game[0x894db71]=1;
    fx_tick(49.06); fx_tick(49.07);
    assert(!guard.cues && emitted==visuals+2 && played==voices+2);

    /* A rejected or interrupted attempt cannot leak into a later frame. */
    attempt(50); putp(game,0x897a818,NULL); fx_tick(50.01);
    assert(guard.cues==CUE_RAISE); putp(game,0x897a818,timer);
    rolling=true; fx_tick(50.02); rolling=false; fx_tick(50.04);
    assert(!guard.cues && emitted==visuals+2 && played==voices+2);
    attempt(51); fx_tick(51.15);
    assert(!guard.cues && emitted==visuals+2);
    attempt(52); assert(contact_at(52.01,foe,actor,robot)==-1);
    fx_tick(52.13);
    assert(!guard.cues && emitted==visuals+2 && played==voices+2);
    cfg.feedback=cfg.burst=false;
    attempt(53); assert(!guard.cues && contact_at(53.02,foe,actor,robot)==-1);
    fx_tick(53.03); assert(played==voices+3 && emitted==visuals+2 && !guard.cues);
    cfg.impact_sound=false; cfg.burst=true;
    attempt(54); assert(contact_at(54.02,foe,actor,robot)==-1);
    fx_tick(54.03); assert(played==voices+3 && emitted==visuals+3 && !guard.cues);
    cfg.feedback=true; cfg.burst=false;
    attempt(55); assert(contact_at(55.01,foe,actor,robot)==-1);
    fx_tick(55.02); assert(sparks.effect && played==voices+3 && emitted==visuals+4);
    fx_tick(55.21); assert(!sparks.effect);
    /* A brief walking gap can precede the first effect tick. */
    attempt(56); mover[0x151]=0; press_at(56.033,false); fx_tick(56.033);
    assert(guard.armed && !guard.cues && sparks.effect && emitted==visuals+5);
    mover[0x151]=1; fx_tick(56.23); assert(!sparks.effect);
    attempt(57); mover[0x151]=0; putp(humanoid,0x1a8,NULL);
    press_at(57.033,false); fx_tick(57.033);
    assert(!guard.armed && guard.hidden && !sparks.effect && emitted==visuals+5);
    putp(humanoid,0x1a8,state); mover[0x151]=1;
    attempt(58); putd(melee,0x1c0,58.05); fx_tick(58.06);
    assert(!guard.armed && guard.hidden && !guard.cues && !sparks.effect && emitted==visuals+5);
    putd(melee,0x1c0,-DBL_MAX);
    cfg.impact_sound=cfg.burst=true;
}

static Object *make_mesh(Object *slot, Object resource_ptr, const Pose *at)
{
    assert(!*slot && resource_ptr==mesh_asset && integer(mesh_asset,0x18)==2);
    assert(integer(mesh_instance,0x18)==0 && !((uintptr_t)at&15));
    putp(mesh_instance,0,game+0x1833020); putp(mesh_instance,0x60,game+0x1833190);
    putp(mesh_instance,0xc0,mesh_asset); puti(mesh_instance,0x8c,0x200);
    *slot=retain(mesh_instance); shown=*at;
    return slot;
}
static void move_mesh(Object instance, const Pose *at)
{
    assert(instance==mesh_instance && additions==removals+1 && !((uintptr_t)at&15));
    shown=*at; ++moves;
}
static void remove_from_scene(Object owner, Object entry_ptr)
{
    /* cue_tests keeps the scene alive while its particle manager is
       absent. Remove the previous burst from that same scene only. */
    if (entry_ptr==flash_instance+0x60) {
        assert(owner==scene && !ptr(game,0x897a818) && (integer(flash_instance,0x8c)&0x10000000));
        puti(flash_instance,0x8c,0);
        return;
    }
    assert(owner==scene && entry_ptr==mesh_instance+0x60 && additions==removals+1);
    assert(integer(mesh_instance,0x8c)&0x10000000);
    ++removals; puti(mesh_instance,0x8c,0x200);
}
static void quit_game(void)
{
    assert(closing && !effects.mesh && !effects.wing && !effects.impact && !effects.sound);
    for (int i=0;i<2;++i)
        assert(!integer(guard_fx[i],0x18) && !integer(guard_audio[i],0x18));
    assert(!shield.instance && !sparks.effect && !burst.effect && additions==removals);
    assert(!integer(mesh_instance,0x18) && !integer(wing_instance,0x18) && !integer(flash_instance,0x18));
    ++quit_count;
}
static void asset_links(const Group *g, Object a, Object b, BYTE loading)
{
    assert(g && !a && !b && !loading);
    ++links_count;
}
static float step_velocity(double time, float dt)
{
    Vector v={3,-1,2,4}, duplicate=v;
    parry_step(state,actor,dodge,&v,time,dt);
    parry_step(state,actor,dodge,&duplicate,time,dt);
    assert(!memcmp(&v,&duplicate,sizeof v) && v.x==3 && v.z==2 && v.w==4);
    return v.y+1;
}

static void step_tests(void)
{
    Settings saved=cfg;
    cfg.extended=cfg.feedback=cfg.burst=cfg.impact_sound=false;
    assert(walking_velocity_needed());
    putd(melee,0x1c0,-DBL_MAX); putd(dodge,0x80,-DBL_MAX);
    const int hz[]={30,60,73,120};
    for (unsigned i=0;i<ARRAYSIZE(hz);++i) {
        double t=80.+i, distance=0;
        float dt=1.f/hz[i];
        attempt(t); assert(guard.armed && guard.step.active);
        for (int n=0;n<=hz[i]/4;++n) {
            double at=t+n/(double)hz[i];
            if (n) press_at(at,false);
            float added=step_velocity(at,dt);
            assert(!guard.step.planting);
            assert(added>=0 && added<=2.51f);
            distance+=added*dt;
        }
        assert(fabs(distance-.25)<1e-5);
    }
    attempt(85); assert(step_velocity(85,.033f)>0);
    assert(contact_at(85.033,foe,actor,robot)==-1);
    assert(step_velocity(85.033,.033f)==0 && guard.counter);
    attempt(86); rolling=true; assert(step_velocity(86,.02f)==0);
    rolling=false; assert(step_velocity(86.02,.02f)==0);
    attempt(87); putd(dodge,0x80,87); assert(step_velocity(87,.02f)==0);
    putd(dodge,0x80,-DBL_MAX); assert(step_velocity(87.02,.02f)==0);
    attempt(88); putd(melee,0x1c0,88); assert(step_velocity(88,.02f)==0);
    putd(melee,0x1c0,-DBL_MAX);
    attempt(89); mover[0x151]=0; assert(step_velocity(89,.02f)==0);
    assert(!strcmp(guard_state(actor,dodge,NULL),"no floor contact")); mover[0x151]=1;
    assert(guard.armed && step_velocity(89.02,.02f)==0);
    attempt(90); stagger[0x50]=1; assert(step_velocity(90,.02f)==0);
    assert(!strcmp(guard_state(actor,dodge,NULL),"hit reaction")); stagger[0x50]=0;
    attempt(91); putp(game,0x8982c40,other); assert(step_velocity(91,.02f)==0);
    putp(game,0x8982c40,timer);
    attempt(92); assert(step_velocity(92,.15f)==0 && step_velocity(92.04,.02f)==0);
    attempt(93); focus_ok=false; assert(step_velocity(93,.02f)==0); focus_ok=true;
    attempt(94); assert(step_velocity(94.12,.02f)==0);
    cfg.step_distance=0; assert(!walking_velocity_needed());
    attempt(95); assert(guard.armed && !guard.step.active && !step_velocity(95,.02f));
    cfg=saved;
    puts("Parry travel at 30/60/73/120 Hz, repeated reads, contact, interruptions and independent toggles passed.");
}

static void parry_sequence_tests(void)
{
    Settings saved=cfg;
    /* Preserve the previous timing and custom setting regression cases. */
    cfg.window=.22f;
    cfg.follow=.10f;
    cfg.diagnostics=true;
    cfg.feedback=cfg.burst=cfg.impact_sound=false;
    putd(melee,0x1c0,-DBL_MAX); putf(actor,0x110,1);
    unsigned pauses=pause_count;
    int reactions=packets;
    test_size=large_id;
    attempt(100);
    assert(contact_at(100.100,foe,actor,robot)==-1 && guard.deflected);
    assert(guard.point.measured && guard.point.heavy && guard.point.side==1);
    assert(guard.counter && packets==reactions && pause_count==pauses+1);
    assert(contact_at(100.199,foe,actor,robot)==-1 && pause_count==pauses+1);
    press_at(100.2005,false);
    assert(contact_at(100.201,foe,actor,robot)==25.5f);
    assert(contact_at(100.202,foe,actor,robot)==25.5f);
    assert(contact_at(100.203,foe,actor,light_hp)==25.5f);
    assert(contact_at(100.204,other,actor,robot)==25.5f);
    putp(damage_component,0x98,event_link);
    assert(contact_at(100.205,foe,actor,robot)==25.5f);
    assert(guard.traced==((1u<<REPEAT_STOPPED)|(1u<<REPEAT_PASSED)|(1u<<OTHER_ROW)|
                          (1u<<OTHER_ENEMY)|(1u<<NEW_CHAIN)));
    attempt(100.399); assert(!guard.armed && guard.pressed==100);
    press_at(100.3995,false); press_at(100.400,true);
    assert(guard.armed && !guard.deflected && !guard.step.active && !guard.step.planting);
    assert(guard.counter && !guard.point.heavy && !step_velocity(100.40,.02f));
    assert(contact_at(100.42,foe,actor,robot)==-1 && pause_count==pauses+2);
    /* A new swing after impact must keep the counter, even during hit pause. */
    putd(melee,0x1c0,100.43); press_at(100.44,false);
    assert(contact_at(100.445,foe,actor,robot)==-1);
    assert(contact_at(100.45,actor,foe,light_hp)==38.25f && !guard.counter);
    assert(contact_at(100.46,actor,foe,light_hp)==25.5f);
    putd(melee,0x1c0,-DBL_MAX);
    attempt(100.72); assert(guard.armed && !guard.step.active);
    press_at(101.05,true); assert(!guard.armed);
    attempt(101.719); assert(!guard.armed);
    press_at(101.7195,false); press_at(101.720,true);
    assert(guard.armed && guard.step.active);
    putd(melee,0x1c0,101.80);
    press_at(101.81,false);
    assert(guard.hidden && !guard.armed && !guard.step.active && !guard.step.planting);
    assert(contact_at(101.84,foe,actor,robot)==25.5f && !guard.counter);
    /* Damage callback first, with no input tick to catch the new swing. */
    attempt(103); putd(melee,0x1c0,103.08);
    assert(contact_at(103.12,foe,actor,robot)==25.5f && !guard.armed && guard.hidden);
    assert(pause_count==pauses+2 && packets==reactions);
    /* A same-tick interrupt is still the old attack after the exit tag expires. */
    attacking=true; putd(melee,0x1c0,104);
    attempt(104); assert(guard.clip_tag>=0); attacking=false;
    press_at(104.14,false); assert(guard.armed && guard.clip_tag<0);
    cfg.hit_pause=0; cfg.counter=1;
    assert(contact_at(104.18,foe,actor,robot)==-1 && !guard.counter && pause_count==pauses+2);
    attempt(104.48); assert(guard.armed && !guard.step.active);
    cfg.cancel_on_attack=false; cfg.success_cooldown=0;
    putd(melee,0x1c0,104.52); press_at(104.53,false);
    assert(contact_at(104.55,foe,actor,robot)==-1);
    attempt(104.90); assert(!guard.armed);
    press_at(105.6,true); assert(!guard.armed);
    cfg=saved; putd(melee,0x1c0,-DBL_MAX); test_size=(Id){0};
    putp(damage_component,0x98,other);
    puts("Spear cancellation before and after contact, repeat cooldowns, single counters, pause and contact traces passed.");
}

static void timed_guard_tests(void)
{
    Settings saved=cfg;
    cfg.trace_after=0;
    BYTE ai[0x78]={0}, settings[8]={0}, methods_local[0x50]={0};
    Object old_vt=ptr(actor,0);
    ai_breather=test_breather;
    putp(actor,0,methods_local); putp(methods_local,0x48,game+0x11a7c20);
    putp(actor,0x308,player); putp(game,0x8983168,ai);
    putp(ai,0,game+0x19003a8); putp(ai,0x68,settings); putp(settings,0,game+0x1900218);
    cfg.feedback=cfg.burst=cfg.impact_sound=false;
    putp(damage_component,0x98,event_link);
    unsigned pauses=pause_count;
    attempt(110); press_at(110.15,false);
    assert(contact_at(110.267,foe,actor,robot)==-1 && breathers==1);
    assert(contact_at(110.268,foe,actor,light_hp)==25.5f);
    attempt(110.567);
    assert(guard.armed && !guard.step.active && guard.counter);
    assert(contact_at(110.6007,foe,actor,robot)==-1 && guard.armed);
    assert(breathers==1 && pause_count==pauses+1 && guard.success==110.267);
    putp(damage_component,0x98,other);
    assert(contact_at(110.61,foe,actor,robot)==-1 && !guard.armed && breathers==2);
    putp(damage_component,0x98,event_link);
    press_at(110.617,false);
    assert(contact_at(110.617,foe,actor,robot)==-1 && breathers==2 && guard.success==110.61);
    assert(contact_at(110.618,foe,actor,robot)==25.5f);
    putp(damage_component,0x98,other);
    attempt(112); press_at(112.2,false);
    putp(actor,0x308,NULL);
    assert(contact_at(112.301,foe,actor,robot)==-1 && breathers==2);
    putp(actor,0x308,player);
    press_at(112.5,false);
    assert(contact_at(112.652,foe,actor,robot)==25.5f);
    attempt(113); press_at(113.2,false);
    putd(dodge,0x80,113.21);
    assert(contact_at(113.21,foe,actor,robot)==25.5f);
    press_at(113.22,false); assert(!guard.armed && guard.hidden);
    putd(dodge,0x80,-DBL_MAX);
    attempt(114); putd(dodge,0x88,114.1); press_at(114.1,false);
    cfg.breather=false;
    assert(contact_at(114.2,foe,actor,robot)==-1 && breathers==2);
    putd(dodge,0x88,-DBL_MAX);
    attempt(115); assert(contact_at(115.30,foe,actor,robot)==25.5f);
    putp(game,0x8983168,NULL); putp(actor,0x308,NULL); putp(actor,0,old_vt);
    cfg=saved;
    puts("Timed contacts, overlapping re-press, repeat chain, AI breather, accepted roll and stale input passed.");
}

static void held_guard_tests(void)
{
    Settings saved=cfg;
    cfg.arc=180; cfg.facing=0; cfg.guard_cost_percent=40;
    cfg.hold_guard=true;
    cfg.trace_after=0;
    cfg.feedback=cfg.burst=cfg.impact_sound=false;
    int previous=packets, requests=breathers;
    unsigned pauses=pause_count;
    guard=(Guard){0};
    putf(row,0x60,75); putf(collision,0x8c,.4f);
    putp(damage_component,0x98,event_link);
    putp(foe,0xd0,person);
    putf(shield_component,0x50,60);
    int reads=pool_reads;
    attempt(120);
    press_at(120.2,true); press_at(120.35,true);
    assert(guard.armed && guard.sustain && !guard.braced && pool_reads==reads);
    press_at(120.367,true); press_at(120.5,true); press_at(120.7,true);
    assert(!guard.armed && guard.braced && pool_reads==reads+1);
    assert(contact_at(120.71,foe,actor,robot)==-1 && debits==1);
    assert(number(shield_component,0x50)==30 && guard.sustain && !guard.counter);
    press_at(120.9,true); press_at(121.01,true);
    assert(contact_at(121.044,foe,actor,robot)==-1 && debits==1 && guard.pressed==120);
    assert(contact_at(121.045,foe,actor,light_hp)==25.5f);
    putp(damage_component,0x98,other);
    assert(fabsf(contact_at(121.05,foe,actor,robot)-15.3f)<.001f);
    assert(debits==2 && number(shield_component,0x50)==0 && !defending(&guard));
    assert(!guard.counter && packets==previous && breathers==requests && pause_count==pauses);
    press_at(121.2,true); putf(shield_component,0x50,60); press_at(121.3,true);
    assert(!defending(&guard) && contact_at(121.32,foe,actor,robot)==25.5f);

    /* A cooldown press never extends the tap's timed window. Held past
       it, the same press becomes an ordinary guard until its release. */
    putf(shield_component,0x50,60);
    attempt(122); press_at(122.15,false); press_at(122.25,true);
    assert(guard.armed && !guard.sustain && guard.pressed==122);
    press_at(122.4,true);
    assert(!guard.armed && guard.braced && guard.plain && guard.pressed==122.4 && guard.tried==122);
    press_at(122.402,false);
    assert(!defending(&guard) && contact_at(122.405,foe,actor,robot)==25.5f && debits==2);
    /* First ordinary contact arrives before the first post-window input.
       Modifiers are applied once. A release is effective immediately. */
    adjustment=.5f;
    attempt(123); press_at(123.27,true);
    assert(contact_at(123.351,foe,actor,robot)==-1 && guard.braced && debits==3);
    assert(number(shield_component,0x50)==45);
    adjustment=1;
    press_at(123.36,false);
    assert(!defending(&guard) && fabs(guard.release_age-.36)<1e-6);
    putp(damage_component,0x98,event_link);
    assert(contact_at(123.365,foe,actor,robot)==25.5f);
    /* A held follow-up can absorb another attack without renewing a
       perfect counter, moving it to a different enemy, or pausing again. */
    test_size=large_id;
    attempt(124); press_at(124.08,true);
    assert(contact_at(124.1,foe,actor,robot)==-1 && guard.counter && guard.sustain);
    press_at(124.12,true);
    putp(damage_component,0x98,other);
    assert(contact_at(124.15,foe,actor,robot)==-1 && debits==4 && guard.counter);
    press_at(124.28,true); press_at(124.38,true);
    assert(guard.success==124.1 && guard.block_at==124.15 && pause_count==pauses+1);
    putd(melee,0x1c0,124.41); press_at(124.41,true);
    assert(guard.hidden && !defending(&guard) && guard.counter);
    assert(contact_at(124.45,actor,foe,light_hp)==38.25f);
    putd(melee,0x1c0,-DBL_MAX);
    putf(shield_component,0x50,0);
    attempt(125); press_at(125.2,true); press_at(125.38,true);
    assert(!defending(&guard) && contact_at(125.41,foe,actor,robot)==25.5f);
    attempt(126); assert(contact_at(126.12,foe,actor,robot)==-1 && guard.counter);
    putf(shield_component,0x50,60);
    attempt(127); press_at(127.25,true); press_at(127.38,true);
    puti(shield_settings,0x20,4);
    assert(contact_at(127.4,foe,actor,robot)==25.5f && !defending(&guard) && debits==4);
    puti(shield_settings,0x20,5);
    attempt(128); press_at(128.25,true); press_at(128.4,true);
    rolling=true; press_at(128.41,true);
    assert(!defending(&guard) && guard.hidden);
    assert(contact_at(128.42,foe,actor,robot)==25.5f);
    rolling=false; press_at(128.45,true);
    assert(guard.braced && guard.plain && !guard.armed && !guard.hidden && guard.tried==128);
    attempt(129); press_at(129.25,true); press_at(129.4,true);
    mover[0x151]=0; press_at(129.44,true); assert(guard.braced);
    press_at(129.48,true); assert(!defending(&guard));
    press_at(129.49,true); assert(!defending(&guard));
    mover[0x151]=1; press_at(129.5,true);
    assert(guard.braced && guard.plain && guard.pressed==129.5);
    attempt(130); press_at(130.2,true); press_at(130.4,true);
    putf(row,0x60,NAN);
    assert(contact_at(130.41,foe,actor,robot)==25.5f && !defending(&guard) && debits==4);
    putf(row,0x60,50);
    attempt(131); press_at(131.2,true); press_at(131.4,true);
    BYTE inactive[0x40]={0};
    putp(actor,0x78,inactive);
    assert(contact_at(131.41,foe,actor,robot)==25.5f && !defending(&guard) && debits==4);
    putp(actor,0x78,NULL);
    attempt(132); press_at(132.22,true); press_at(132.4,true);
    putd(foe,0xe0,-1);
    assert(contact_at(132.41,foe,actor,robot)==25.5f && guard.braced && debits==4);
    putd(foe,0xe0,1); putf(shield_component,0x50,15);
    putp(impact,0x270,other);
    assert(contact_at(132.45,foe,actor,robot)==25.5f && debits==5 && !defending(&guard));
    putp(impact,0x270,NULL); putf(shield_component,0x50,60);
    /* An overlapping pair of successful parries must not charge the
       held shield for A's tail after B has become the counter target. */
    attempt(133); putp(damage_component,0x98,event_link);
    assert(contact_at(133.01,foe,actor,robot)==-1);
    press_at(133.12,false); press_at(133.31,true);
    putp(damage_component,0x98,other);
    assert(contact_at(133.32,foe,actor,robot)==-1);
    putp(damage_component,0x98,event_link);
    assert(contact_at(133.344,foe,actor,robot)==-1 && guard.success==133.32 && debits==5);
    assert(contact_at(133.36,foe,actor,robot)==-1 && debits==5);
    assert(contact_at(133.361,foe,actor,robot)==-1 && debits==6);
    putf(row,0x60,0); test_size=(Id){0};
    cfg=saved;
    puts("Hold transition, release, same-chain accounting, native cost, break, empty pool, tap priority and interruption passed.");
}

/* Holding the button always means guard as soon as Aloy is free. It
   must never mean a second timed window or a free block. */
static void resumed_guard_tests(void)
{
    Settings saved=cfg;
    cfg.hold_guard=true;
    cfg.feedback=cfg.burst=cfg.impact_sound=false;
    cfg.trace_after=0;
    guard=(Guard){0};
    putd(melee,0x1c0,-DBL_MAX); putd(foe,0xe0,3); putd(foe,0xd8,0);
    putf(row,0x60,50); putf(shield_component,0x50,60);
    putp(damage_component,0x98,event_link);
    int before=debits, reactions=packets;
    /* A miss, then a held press well inside the cooldown. */
    attempt(160); press_at(160.1,false); press_at(160.36,false); press_at(160.55,false);
    press_at(160.6,true);
    assert(guard.plain && guard.braced && !guard.armed && guard.tried==160 && guard.pressed==160.6);
    assert(!guard.step.active && !guard.cues && !step_velocity(160.6,.02f));
    assert(contact_at(160.61,foe,actor,robot)==-1 && debits==before+1 && number(shield_component,0x50)==45);
    assert(!guard.counter && !guard.deflected && packets==reactions);
    press_at(160.8,true); press_at(161,true); press_at(161.2,true);
    assert(guard.plain && !guard.armed && guard.pressed==160.6);
    press_at(161.21,false); assert(!defending(&guard) && !guard.wanted);
    /* The raise above never pushed the next timed attempt back. */
    press_at(161.22,true); assert(guard.armed && !guard.plain && guard.tried==161.22);
    press_at(161.3,false); press_at(161.5,false); press_at(161.6,false);
    /* Mashing only ever blocks at full price while the button is down. */
    putf(shield_component,0x50,60); putp(damage_component,0x98,other);
    for (int i=0;i<5;++i) {
        press_at(161.65+i*.1,true); assert(!guard.armed && guard.plain);
        press_at(161.70+i*.1,false); assert(!defending(&guard));
        assert(contact_at(161.71+i*.1,foe,actor,robot)==25.5f);
    }
    assert(debits==before+1 && !guard.counter);
    /* A press during a roll or a stagger waits, then guards. */
    press_at(163,false); rolling=true; press_at(163.1,true); press_at(163.3,true);
    assert(!defending(&guard) && guard.wanted && guard.tried==161.22);
    rolling=false; stagger[0x50]=1; press_at(163.5,true); assert(!defending(&guard));
    stagger[0x50]=0; press_at(163.6,true); assert(guard.plain && guard.braced);
    /* A spear attack still lowers it until the next press. */
    putd(melee,0x1c0,163.7); press_at(163.71,true); press_at(163.9,true);
    assert(!defending(&guard) && !guard.wanted);
    putd(melee,0x1c0,-DBL_MAX);
    /* Never interrupt a swing or a charge for a hold. */
    press_at(164.1,false); press_at(164.3,false);
    attempt(164.5); press_at(164.6,false); press_at(164.8,false); press_at(164.9,false);
    int stops=interrupts;
    attacking=true; press_at(165,true); press_at(165.2,true);
    assert(guard.wanted && !defending(&guard) && interrupts==stops);
    attacking=false; charging=true; press_at(165.3,true); assert(!defending(&guard));
    charging=false; press_at(165.4,true); assert(guard.plain && interrupts==stops);
    /* Released while waiting. Nothing is left over. */
    press_at(165.5,false); rolling=true; press_at(165.6,true); press_at(165.7,false);
    rolling=false; press_at(165.8,false); assert(!defending(&guard) && !guard.wanted);
    /* After a quick win the hold keeps its counter and target. */
    attempt(167); assert(contact_at(167.1,foe,actor,robot)==-1 && guard.counter);
    press_at(167.15,false); press_at(167.2,true);
    assert(guard.plain && guard.counter && guard.success==167.1 && guard.enemy==(uintptr_t)foe);
    press_at(167.3,false); press_at(167.41,true); assert(guard.armed && !guard.plain);
    press_at(167.5,false);
    /* A break stays down for the whole press, even if stamina returns. */
    putf(shield_component,0x50,10); putp(damage_component,0x98,event_link);
    attempt(169); press_at(169.2,true); press_at(169.4,true); assert(guard.braced && !guard.plain);
    assert(fabsf(contact_at(169.5,foe,actor,robot)-15.3f)<.001f && !guard.wanted);
    putf(shield_component,0x50,60); press_at(169.6,true); press_at(169.8,true);
    assert(!defending(&guard));
    /* Tap-only play has no waiting guard. */
    press_at(169.9,false); cfg.hold_guard=false;
    press_at(169.95,true); press_at(170.1,true); assert(!defending(&guard) && !guard.wanted);
    press_at(170.2,false);
    putf(row,0x60,0); putd(foe,0xe0,1); putd(foe,0xd8,1.74);
    putp(damage_component,0x98,event_link);
    cfg=saved;
    puts("Held presses in cooldown, rolls, staggers and swings, mashing, breaks and tap-only controls passed.");
}

static void floor_guard_tests(void)
{
    Settings saved=cfg;
    cfg.window=.22f;
    putd(melee,0x1c0,-DBL_MAX);
    cfg.floor_grace=0;
    attempt(60); fx_tick(60.02);
    mover[0x151]=0;
    press_at(60.10,false); fx_tick(60.10);
    assert(!guard.armed && !guard.hidden && shield.instance);
    float start=shown.basis[0][0];
    mover[0x151]=1;
    press_at(60.15,false); fx_tick(60.15);
    assert(shield.instance && fabsf(shown.basis[0][0]-start*.5f)<1e-5f);
    fx_tick(60.21); assert(!shield.instance);

    /* A gap one or two simulation ticks long can keep the original
       deadline. It never permits a new press or more forward motion. */
    cfg.floor_grace=saved.floor_grace;
    mover[0x151]=0; attempt(61); assert(!guard.armed); mover[0x151]=1;
    attempt(62); fx_tick(62.01);
    mover[0x151]=0; press_at(62.033,false); fx_tick(62.033);
    assert(guard.armed && !guard.step.active && shield.instance);
    mover[0x151]=1; press_at(62.066,false); fx_tick(62.066);
    assert(guard.armed && !guard.step.active && shield.instance && guard.pressed==62);
    assert(!step_velocity(62.066,.033f));
    mover[0x151]=0; press_at(62.1,false);
    /* A damage callback can see the grace expire before the next input.
       Landing between those callbacks must not revive that attempt. */
    assert(guard.armed && contact_at(62.14,foe,actor,robot)==25.5f);
    fx_tick(62.14); assert(!guard.armed && shield.instance);
    mover[0x151]=1;
    assert(contact_at(62.15,foe,actor,robot)==25.5f && !guard.counter);
    press_at(62.25,false); fx_tick(62.25);
    assert(!guard.armed && !shield.instance);
    attempt(63); mover[0x151]=0; press_at(63.033,false);
    press_at(63.067,false); assert(guard.armed && guard.last_floor==63);
    assert(contact_at(63.070,foe,actor,robot)==-1 && guard.counter);
    fx_tick(63.070); assert(shield.instance);
    rolling=true; press_at(63.08,false); fx_tick(63.08);
    rolling=false; mover[0x151]=1; press_at(63.11,false); fx_tick(63.11);
    assert(guard.hidden && guard.counter && !shield.instance);
    attempt(64); mover[0x151]=0; stagger[0x50]=1; press_at(64.03,false);
    stagger[0x50]=0; mover[0x151]=1; assert(guard.hidden && !guard.armed);
    attempt(65); press_at(65.185,false);
    mover[0x151]=0; press_at(65.215,false);
    assert(guard.armed && contact_at(65.221,foe,actor,robot)==25.5f);
    press_at(65.222,false); assert(!guard.armed);
    mover[0x151]=1;
    cfg=saved;
    puts("70 ms walking grace, strict starts, expiry before input, 220 ms cap, step cutoff and interruptions passed.");
}

static void direction_tests(void)
{
    Settings saved=cfg;
    /* Player facing west in a distant cell. A contact to her right is
       north in world coordinates, regardless of the attacker's bearing. */
    Pose body={{123456.5,-234567.25,813.0},{{0,1,0},{-1,0,0},{0,0,1}},0};
    Pose enemy=body;
    enemy.position[1]-=2;
    BYTE hit[0x60]={0};
    putd(hit,0x48,body.position[0]-.12);
    putd(hit,0x50,body.position[1]+.48);
    putd(hit,0x58,body.position[2]+1.91);
    BlockPoint p=block_point(&body,&enemy,hit);
    assert(p.measured && p.side==1 && p.lift==1 && fabsf(p.x-.48f)<1e-5f);
    putd(hit,0x58,NAN);
    p=block_point(&body,&enemy,hit);
    assert(!p.measured && p.side==-1 && !p.lift);
    putd(hit,0x58,body.position[2]+1); putd(hit,0x48,body.position[0]+6);
    assert(!block_point(&body,&enemy,hit).measured);
    /* A diagonal block must rotate the plane and keep the flash in bounds
       after accounting for the tracked arm, pivot, recoil and mesh scale. */
    cfg.shield_width=.5f; cfg.heavy_recoil=1;
    for (int side=-1;side<=1;side+=2) for (int up=-1;up<=1;up+=2) {
        Guard g={.cues=CUE_FLASH,.point={.measured=true,.side=side,.lift=up,
                                        .x=side*.97f,.z=1.33f+up*.9f,.heavy=true}};
        Pose model,face;
        float lean[2];
        lean_towards(&g.point,1,lean);
        assert(fabsf(hypotf(lean[0],lean[1])-1)<1e-6f);
        assert(shield_pose(actor,&model,&face,1,1,&g,lean,0));
        assert(side*face.basis[1][0]>.2f && up*face.basis[1][2]>.2f);
        assert(face.basis[1][1]>=cosf(cfg.tilt)-1e-6f);
        float across=0, height=0, normal=0;
        for (int j=0;j<3;++j) {
            double mid=model.position[j]+.04814124*model.basis[0][j]-
                       .44957121*model.basis[1][j]-.03811771*model.basis[2][j];
            double centre[]={-.26,.58-.16,1.33};
            assert(fabs(mid-centre[j])<1e-5);
            float d=(float)(face.position[j]-mid);
            across+=d*face.basis[0][j]; height+=d*face.basis[2][j]; normal+=d*face.basis[1][j];
            for (int k=0;k<3;++k) {
                float dot=0;
                for (int i=0;i<3;++i) dot+=face.basis[j][i]*face.basis[k][i];
                assert(fabsf(dot-(j==k))<1e-5f);
            }
        }
        assert(side*across>0 && up*height>0 && fabsf(normal-cfg.flash_offset)<1e-5f);
        assert(fabsf(hypotf(across/(.4f*.56f),height/(.32f*.56f))-1)<1e-5f);
    }
    /* On a timed win the wing stands between her and the attacker. */
    cfg.reaction=1;
    for (int bearing=-100;bearing<=100;bearing+=25) {
        float a=bearing*.01745329252f, straight[2]={0};
        Guard g={.success=5,.deflected=true,.point={.push={sinf(a),-cosf(a)}}};
        float turn=blow_turn(&g,1e-6);
        assert(fabsf(turn-a)<1e-4f);
        Pose own, model, face;
        memcpy(&own,actor+0xd8,sizeof own);
        assert(shield_pose(actor,&model,&face,1,0,&g,straight,turn));
        float facing=0, ahead=0;
        for (int i=0;i<3;++i) {
            float to=-(own.basis[0][i]*g.point.push[0]+own.basis[1][i]*g.point.push[1]);
            facing+=to*face.basis[1][i];
            ahead+=to*(float)(face.position[i]-own.position[i]);
        }
        assert(facing>.9999f && ahead>.3f && fabsf(face.basis[2][2]-own.basis[2][2])<1e-6f);
    }
    assert(impact_pulse(.04)>.9999f && impact_pulse(.085)>.9999f && impact_pulse(.11)<.95f);
    assert(brace_time(.06,cfg.pose_blend)==cfg.pose_blend && brace_time(.09,cfg.pose_blend)==cfg.pose_blend);
    cfg=saved;
    puts("Contact projection, fallback, four diagonal tilts, small wing flash bounds, heavy recoil and facing the attacker passed.");
}

static void all_angle_tests(void)
{
    Settings saved=cfg;
    assert(cfg.arc==360 && cfg.guard_cost_percent==30);
    cfg.hold_guard=true;
    cfg.feedback=cfg.burst=cfg.impact_sound=false;
    guard=(Guard){0};
    int before=debits;
    /* Bearings of six rejected in-window contacts in the 0.15 playtest. */
    double angles[]={173.4,-166.9,124.4,-96.8,116.5,-137.2,180};
    for (unsigned i=0;i<ARRAYSIZE(angles);++i) {
        double t=140+i, rad=angles[i]*.017453292519943295;
        putd(foe,0xd8,3*sin(rad)); putd(foe,0xe0,3*cos(rad));
        human=i%2!=0;
        attempt(t); press_at(t+.2,false);
        assert(contact_at(t+.350,foe,actor,human ? human_type : robot)==-1 && guard.deflected);
        assert(contact_at(t+.351,foe,actor,light_hp)==25.5f && debits==before);
    }
    human=false;
    putd(foe,0xd8,0); putd(foe,0xe0,0);
    attempt(147); assert(contact_at(147.1,foe,actor,robot)==-1);
    putd(foe,0xe0,NAN);
    attempt(148); assert(contact_at(148.1,foe,actor,robot)==-1);
    putd(foe,0xe0,-3);
    attempt(149); press_at(149.2,false);
    assert(contact_at(149.351,foe,actor,robot)==25.5f);
    attempt(150); assert(contact_at(150.26,foe,actor,robot)==25.5f);
    attempt(151); rolling=true; assert(contact_at(151.1,foe,actor,robot)==25.5f); rolling=false;
    cfg.diagnostics=true;
    putf(row,0x60,150); putf(shield_component,0x50,60);
    attempt(152); press_at(152.2,true); press_at(152.4,true);
    assert(contact_at(152.434,foe,actor,robot)==-1 && guard.braced && !guard.counter);
    assert(number(shield_component,0x50)==15 && debits==before+1);
    assert(contact_at(152.435,foe,actor,robot)==-1 && debits==before+1);
    putp(damage_component,0x98,other);
    assert(fabsf(contact_at(152.45,foe,actor,robot)-15.3f)<.001f);
    assert(!defending(&guard) && guard.hidden && guard.broken_at==152.45 && debits==before+2);
    assert(number(shield_component,0x50)==0 && !guard.cues);
    attempt(153); assert(contact_at(153.1,foe,actor,robot)==-1 && debits==before+2);
    putf(row,0x60,100); putf(shield_component,0x50,60);
    attempt(154); press_at(154.2,true);
    assert(contact_at(154.351,foe,actor,robot)==-1 && number(shield_component,0x50)==30);
    putp(damage_component,0x98,event_link);
    assert(fabsf(contact_at(154.36,foe,actor,robot)-15.3f)<.001f && debits==before+4);
    assert(number(shield_component,0x50)==0 && guard.hidden);
    putd(foe,0xd8,1.74); putd(foe,0xe0,1);
    putf(row,0x60,0); putf(shield_component,0x50,60);
    attempt(155);
    unsigned records=parry_lines;
    fx_tick(155.26); fx_tick(155.27);
    assert(parry_lines==records+1 && !defending(&guard));
    attempt(156);
    assert(contact_at(156.1,foe,actor,robot)==-1);
    follow_lines=FOLLOW_TRACE_LIMIT;
    assert(contact_at(156.11,foe,actor,robot)==-1 && follow_lines==FOLLOW_TRACE_LIMIT+1);
    assert(contact_at(156.12,foe,actor,light_hp)==25.5f && follow_lines==FOLLOW_TRACE_LIMIT+1);
    follow_lines=0;
    parry_lines=96;
    trace_parry(170,"guard released",12.446,NAN);
    assert(parry_lines==97);
    parry_lines=PARRY_TRACE_LIMIT-1;
    for (int i=0;i<3;++i) trace_parry(171+i,"limit test",.1,NAN);
    assert(parry_lines==PARRY_TRACE_LIMIT+1);
    parry_lines=0;
    cfg=saved;
    puts("Rear and side parries, held blocks, 30 percent cost, equal-cost break and event limit passed.");
}

static void shield_tests(Object *items)
{
    Object objects[25]={wing,mesh_asset};
    Group wings={25,25,objects}, attacks={1428,23437,items};
    BYTE model[0x250]={0}, skeleton[0x40]={0}, joints[82*32]={0}, mats[82*48]={0};
    Id arm=ID(0391fc4ff3d611e8,9c1f1866da149ee9);
    object(skeleton,0x187f510,(Id)ID(c06f8e3524824069,bd54f2e0c139a306));
    puti(skeleton,0x20,82); putp(skeleton,0x28,joints); memcpy(joints+39*32,&arm,16);
    putp(actor,0xc8,model); putp(model,0,game+0x18c3180); putp(model,0x48,actor);
    putf(model,0xa4,1); puti(model,0x240,1);
    putp(model,0x180+0x20,skeleton); putp(model,0x180+0x40,mats);
    putf(actor,0x110,1);
    for (unsigned j=40;j<=41;++j) {
        putf(mats,j*48+12,-.4f); putf(mats,j*48+28,.35f); putf(mats,j*48+44,1.25f);
    }
    effects.model=make_mesh; effects.move=move_mesh;
    effects.quit=quit_game; effects.links=asset_links;
    object(mesh_asset,0x1833070,wing_mesh);
    mesh_asset[8]^=1; prepare(&wings); assert(!effects.mesh); mesh_asset[8]^=1;
    prepare(&wings); prepare(&wings); assert(integer(mesh_asset,0x18)==1);
    cfg.feedback=cfg.burst=cfg.impact_sound=false;
    attempt(56); fx_tick(56);
    assert(additions==1 && shield.instance==mesh_instance && moves==0);
    float scale=cfg.shield_width/4.48109674f;
    assert(fabs(shown.basis[0][0]-.05f*scale)<1e-5);
    fx_tick(56.055); assert(fabs(shown.basis[0][0]-.5f*scale)<1e-5);
    fx_tick(56.11);
    assert(fabs(shown.position[0]+.4+scale*.04814124)<1e-5);
    assert(fabs(shown.position[1]-.58-scale*.44957121)<1e-5);
    assert(fabs(shown.position[2]-1.33-scale*.03811771)<1e-5);
    assert(shown.basis[0][0]==scale && shown.basis[2][2]==scale);
    putf(mats,41*48+12,-.2f); fx_tick(56.13);
    assert(moves==3 && additions==1 && fabs(shown.position[0]+.26+scale*.04814124)<1e-5);
    puti(model,0x240,3); fx_tick(56.15);
    assert(fabs(shown.position[0]+.38+scale*.04814124)<1e-5); puti(model,0x240,1);
    press_at(56.20,false); press_at(56.36,false); fx_tick(56.40);
    assert(!guard.armed && shield.instance && fabs(shown.basis[0][0]-.5f*scale)<1e-5);
    fx_tick(56.46); assert(!shield.instance && removals==1);
    direction_tests();
    Settings directional=cfg;
    cfg.direction=cfg.flash_spread=cfg.hit_pause=0;
    attempt(57); assert(contact_at(57.03,foe,actor,robot)==-1);
    fx_tick(57.04); fx_tick(57.07);
    assert(additions==2 && fabs(shown.basis[0][0]-scale*1.12f)<1e-5);
    assert(fabs(shown.position[1]-.50f-shown.basis[1][1]*.44957121f)<1e-5);
    assert(impact_pulse(1./30)>.9f && impact_pulse(2./30)>.8f);
    press_at(57.18,false); fx_tick(57.20); assert(shown.basis[0][0]==scale);
    fx_tick(57.24); assert(shown.basis[0][0]<scale);
    fx_tick(57.33); assert(!shield.instance && removals==2);
    attempt(58); fx_tick(58.01); rolling=true; fx_tick(58.02); rolling=false;
    assert(removals==3 && !shield.instance);
    attempt(59); fx_tick(59.01); putd(melee,0x1c0,59.02); fx_tick(59.03);
    assert(removals==4 && !shield.instance);
    assert(contact_at(59.12,foe,actor,robot)==25.5f && !guard.armed && guard.hidden);
    floor_guard_tests();
    on_links(&wings,NULL,NULL,0); assert(!effects.wing && !effects.mesh && effects.sound);
    on_links(&attacks,NULL,NULL,0); assert(!effects.impact && !effects.sound && links_count==2);
    prepare(&wings);
    cfg.feedback=cfg.burst=cfg.impact_sound=true; remember_effects(items); remember_impact(items);
    /* Queued or completed natural retirement must never unregister twice. */
    int stops=burst_stops;
    for (int i=0;i<3;++i) {
        assert(emit_parry(actor,scene,timer,60+i,FX_PARRY,NULL));
        if (!i) flash_instance[0x235]=1;
        else puti(flash_instance,0x8c,0);
        if (i==2) putp(flash_instance,0x270,NULL);
        retire(&burst); flash_instance[0x235]=0;
        assert(burst_stops==stops && !integer(flash_instance,0x18));
    }
    attempt(66); fx_tick(66.01); assert(contact_at(66.02,foe,actor,robot)==-1);
    fx_tick(66.03); assert(burst.effect && sparks.effect && shield.instance);
    assert(fabs(flash_pose.position[0]+.26)<1e-5 && fabs(flash_pose.position[2]-1.33)<1e-5);
    assert(fabs(flash_pose.position[1]-.68+.08*impact_pulse(.01))<1e-5);
    assert(flash_pose.basis[0][0]==1 && flash_pose.basis[1][1]==1 && flash_pose.basis[2][2]==1);
    cfg.direction=directional.direction; cfg.flash_spread=directional.flash_spread;
    cfg.hit_pause=directional.hit_pause;
    int flashes=emitted, voices=played;
    fx_tick(66.06); assert(emitted==flashes && played==voices);
    /* Now exercise a directed flash and native cue on a real callback. */
    putd(collision,0x58,1.91);
    attempt(67); assert(contact_at(67.01,foe,actor,robot)==-1);
    fx_tick(67.06);
    assert(flash_pose.position[0]>.15 && flash_pose.position[2]>1.50);
    assert(shown.basis[1][0]>0 && shown.basis[1][2]>0 && played==voices+1);
    putd(collision,0x58,1.20);
    cfg.hold_guard=true;
    Object hit_items[138]={0};
    Group impacts={138,138,hit_items};
    for (int i=0;i<2;++i) {
        object(guard_components[i],0x18b8990,guard_resources[i].component_id);
        object(guard_fx[i],0x184f1b8,guard_resources[i].particle_id);
        object(guard_audio[i],0x1882ce8,guard_resources[i].sound_id);
        putp(guard_components[i],0xa0,guard_fx[i]); putp(guard_audio[i],0x268,action);
        hit_items[guard_resources[i].component]=guard_components[i];
        hit_items[guard_resources[i].particles]=guard_fx[i];
        hit_items[guard_resources[i].sound]=guard_audio[i];
    }
    guard_fx[0][8]^=1; guard_audio[0][0x74]=1;
    prepare(&impacts);
    assert(!effects.guard_hits[0].particles && !effects.guard_hits[0].sound);
    guard_fx[0][8]^=1; guard_audio[0][0x74]=0;
    prepare(&impacts); prepare(&impacts);
    for (int i=0;i<2;++i)
        assert(integer(guard_fx[i],0x18)==1 && integer(guard_audio[i],0x18)==1);
    putf(shield_component,0x50,60); putf(row,0x60,75);
    attempt(68); fx_tick(68.05);
    press_at(68.2,true); fx_tick(68.2);
    press_at(68.4,true); fx_tick(68.4);
    press_at(68.6,true); fx_tick(68.6);
    assert(guard.braced && shield.instance && fabs(shown.basis[0][0]-.8f*scale)<1e-5);
    voices=played;
    assert(contact_at(68.64,foe,actor,robot)==-1 && guard.cues==(CUE_BLOCK|CUE_BLOCK_SOUND));
    audio_device[0x20]=0; fx_tick(68.68);
    assert(guard.cues==CUE_BLOCK_SOUND && block_sparks==1 && shown.basis[0][0]<.8f*scale);
    audio_device[0x20]=1; fx_tick(68.70); fx_tick(68.71);
    assert(!guard.cues && block_sparks==1 && played==voices+1 && block_sounds==1 && !guard.counter);
    press_at(68.8,true); fx_tick(68.8);
    press_at(69.0,true); fx_tick(69.0);
    assert(fabs(shown.basis[0][0]-.8f*scale)<1e-5);
    press_at(69.05,false); fx_tick(69.10);
    assert(!defending(&guard) && shield.instance && fabs(shown.basis[0][0]-.4f*scale)<1e-5);
    fx_tick(69.16); assert(!shield.instance);
    /* A near-instant win and release before the timed window ends must
       still lower smoothly from the pose that was actually displayed. */
    attempt(70); assert(contact_at(70,foe,actor,robot)==-1);
    fx_tick(70.02); press_at(70.2,true); fx_tick(70.2);
    press_at(70.32,false); fx_tick(70.37);
    assert(!defending(&guard) && shield.instance && fabs(guard.release_age-.32)<1e-6);
    assert(fabs(hypotf(shown.basis[0][0],shown.basis[0][1])-.5f*scale)<1e-5);
    /* Break during a hit reaction. Even if the manager and mixer both
       need a retry, particles must stay at the last visible shield. */
    putf(shield_component,0x50,15); putf(row,0x60,150);
    attempt(72); press_at(72.2,true); press_at(72.4,true); fx_tick(72.41);
    assert(guard.braced && shield.instance);
    Pose previous=shield.face;
    assert(fabsf(contact_at(72.43,foe,actor,robot)-15.3f)<.001f);
    stagger[0x50]=1; press_at(72.44,true); putp(guard_audio[1],0x268,NULL);
    putp(game,0x897a818,NULL); fx_tick(72.46);
    assert(!shield.instance && !defending(&guard) && !break_sparks && !break_sounds);
    putp(game,0x897a818,timer); putd(actor,0xd8,2); fx_tick(72.47); putd(actor,0xd8,0);
    assert(break_sparks==1 && !break_sounds);
    assert(guard.cues==CUE_BLOCK_SOUND && !memcmp(previous.position,break_pose.position,sizeof previous.position));
    putp(guard_audio[1],0x268,action); fx_tick(72.48); fx_tick(72.49);
    assert(!guard.cues && break_sounds==1 && break_sparks==1 && sparks.lifetime==.55f);
    stagger[0x50]=0; press_at(72.6,true); fx_tick(72.6);
    assert(!shield.instance && !defending(&guard) && sparks.effect);
    on_links(&impacts,NULL,NULL,0);
    for (int i=0;i<2;++i)
        assert(!integer(guard_fx[i],0x18) && !integer(guard_audio[i],0x18));
    putf(shield_component,0x50,60); putf(row,0x60,75);
    attempt(73); press_at(73.2,true); press_at(73.4,true);
    assert(contact_at(73.42,foe,actor,robot)==-1);
    fx_tick(73.44); fx_tick(73.53);
    assert(block_sparks==2 && block_sounds==1 && !guard.cues);
    prepare(&impacts);
    /* The next spear action or roll must lower the wing immediately,
       without suppressing a paid block or its delayed sound. */
    for (int i=0;i<2;++i) {
        double t=74+i;
        putf(shield_component,0x50,60);
        attempt(t); press_at(t+.2,true); press_at(t+.4,true); fx_tick(t+.41);
        assert(contact_at(t+.42,foe,actor,robot)==-1);
        if (!i) putd(melee,0x1c0,t+.43);
        else { rolling=true; press_at(t+.43,true); }
        audio_device[0x20]=0; fx_tick(t+.44);
        assert(!shield.instance && guard.cues==CUE_BLOCK_SOUND && block_sparks==3+i);
        audio_device[0x20]=1; fx_tick(t+.45); fx_tick(t+.46);
        assert(!guard.cues && block_sounds==2+i);
        putd(melee,0x1c0,-DBL_MAX); rolling=false;
    }
    /* Simultaneous parry and paid block. Preserve the timed contact
       while accounting for a separate chain on the other side. */
    putf(shield_component,0x50,60); putf(row,0x60,150);
    attempt(76); assert(contact_at(76.1,foe,actor,robot)==-1);
    putp(damage_component,0x98,other); putd(collision,0x48,-1.125);
    assert(contact_at(76.1,foe,actor,robot)==-1 && guard.point.side>0);
    assert(number(shield_component,0x50)==15 && guard.cues==(CUE_FLASH|CUE_SOUND));
    assert(!guard_view(&guard,76.1,cfg.shield_impact,cfg.shield_impact).ordinary);
    fx_tick(76.11); assert(burst.effect && !guard.cues && guard.counter);
    putp(damage_component,0x98,event_link); putd(collision,0x48,1.125);
    cfg.feedback=cfg.impact_sound=false;
    press_at(76.3,true); press_at(76.5,true);
    assert(fabsf(contact_at(76.51,foe,actor,robot)-15.3f)<.001f && !guard.cues);
    fx_tick(76.52); assert(!shield.instance && !burst.effect);
    /* Press again while the wing is folding. Reuse it from its current
       width, without a gap or a second model. */
    int models=additions;
    putf(shield_component,0x50,60); putf(row,0x60,50);
    attempt(78); fx_tick(78.01); assert(contact_at(78.05,foe,actor,robot)==-1);
    fx_tick(78.06); press_at(78.2,true); fx_tick(78.2); press_at(78.36,false); fx_tick(78.41);
    float width=hypotf(shown.basis[0][0],shown.basis[0][1]);
    assert(additions==models+1 && width>.4f*scale && width<.6f*scale);
    press_at(78.42,true); fx_tick(78.42);
    assert(guard.armed && additions==models+1 && shield.pressed==78.42);
    assert(fabsf(hypotf(shown.basis[0][0],shown.basis[0][1])-width)<1e-5f);
    for (int n=1;n<=12;++n) {
        press_at(78.42+n*.01,true); fx_tick(78.42+n*.01);
        float next=hypotf(shown.basis[0][0],shown.basis[0][1]);
        assert(next>=width-1e-6f); width=next;
    }
    assert(fabsf(width-scale)<1e-5f);
    /* A second blow from the other side turns the wing across. The old
       tilt and recoil must not vanish first. */
    press_at(78.6,true); press_at(78.8,true); fx_tick(78.8);
    putp(damage_component,0x98,event_link);
    assert(contact_at(78.9,foe,actor,robot)==-1); fx_tick(78.9);
    press_at(78.96,true); fx_tick(78.96);
    Pose turned=shown;
    assert(turned.basis[1][0]>.1f*scale);
    putp(damage_component,0x98,other); putd(collision,0x48,-1.125);
    assert(contact_at(78.97,foe,actor,robot)==-1); fx_tick(78.97);
    for (int j=0;j<3;++j) assert(fabs(shown.position[j]-turned.position[j])<.02 &&
                                fabsf(shown.basis[1][j]-turned.basis[1][j])<.02f*scale);
    fx_tick(79.03); assert(shown.basis[1][0]<-.1f*scale);
    putd(collision,0x48,1.125); putp(damage_component,0x98,event_link);
    press_at(79.1,false); fx_tick(79.25); assert(!shield.instance);
    /* Nothing left. Say so on the hold itself and on another try. */
    cfg.feedback=cfg.impact_sound=true;
    int bursts=break_sparks, cracks=break_sounds;
    putf(shield_component,0x50,0);
    attempt(80); fx_tick(80.05); press_at(80.2,true); fx_tick(80.2);
    assert(guard.armed && shield.instance);
    press_at(80.4,true);
    assert(!defending(&guard) && guard.hidden && guard.cues==(CUE_BLOCK|CUE_BLOCK_SOUND));
    fx_tick(80.41); fx_tick(80.42);
    assert(!shield.instance && !guard.cues && break_sparks==bursts+1 && break_sounds==cracks+1);
    press_at(80.5,true); fx_tick(80.5); assert(break_sounds==cracks+1);
    press_at(80.6,false); press_at(80.7,true); fx_tick(80.71);
    assert(!defending(&guard) && !shield.instance && break_sparks==bursts+2 && break_sounds==cracks+2);
    press_at(80.8,false);
    /* A timed win on empty keeps its own flash, sound and counter. */
    attempt(82); assert(contact_at(82.1,foe,actor,robot)==-1); press_at(82.11,true);
    assert(!defending(&guard) && !guard.hidden && guard.counter && guard.cues==(CUE_FLASH|CUE_SOUND));
    fx_tick(82.12); assert(burst.effect && shield.instance && break_sounds==cracks+2);
    fx_tick(82.35); assert(shield.instance);
    fx_tick(82.4); assert(!shield.instance);
    putf(shield_component,0x50,60); putf(row,0x60,0);
    attempt(84); assert(contact_at(84,foe,actor,robot)==-1); fx_tick(84.02);
    stops=burst_stops;
    on_quit(); assert(quit_count==1 && burst_stops==stops+1);
    prepare(&impacts);
    for (int i=0;i<2;++i)
        assert(!effects.guard_hits[i].particles && !effects.guard_hits[i].sound &&
               !integer(guard_fx[i],0x18) && !integer(guard_audio[i],0x18));
    cfg.hold_guard=false;
    prepare(&wings); remember_effects(items); remember_impact(items); fx_tick(66.07);
    assert(!effects.mesh && !effects.wing && !effects.impact && !effects.sound && !shield.instance);
    assert(!integer(mesh_asset,0x18)); putp(actor,0xc8,NULL); closing=false;
    puts("Shield size, arm tracking, block and break effects, voice retries, simultaneous hits, unload and shutdown passed.");
}

static BYTE exits[2][0x60];
static bool open_exit;
static void test_exit_pose(Object m, Object message)
{
    assert(m==manager);
    BYTE value=0;
    assert(!on_duration(&value,timing,net,5306));
    for (size_t i=0; i<2; ++i) {
        assert(!on_duration(&value,exits[i],other,5306));
        assert(on_duration(&value,exits[i],net,5306)==open_exit && value==open_exit);
    }
    message[8]=1;
}
static void test_exits(void)
{
    Object machine=navigation(net), rows=ptr(machine,0x18), tests=ptr(machine,0x30);
    uint16_t checks[2][10]={{1100,1101,1102,1103,1104,1105,1106,1107,1108,1109},
                            {1120,1121,1122,1123,1124,1125,1126,1127,1128}};
    for (int i=0; i<2; ++i) {
        Object exit_row=rows+(i ? 172 : 115)*0x30;
        putp(exit_row,0,checks[i]); putw16(exit_row,0x2a,i ? 6141 : 6084); putw16(exit_row,0x20,10-i);
        putp(tests,(i ? 1125 : 1106)*8,exits[i]); putw16(exits[i],0,0x26a); putw16(exits[i],0x48,5306);
        puti(exits[i],0x54,201-i); puti(exits[i],0x58,201-i);
    }
    Handler saved_pose=animate;
    animate=test_exit_pose;
    open_exit=true; pose_msg[8]=0; on_pose(manager,pose_msg); assert(pose_msg[8] && !evaluating.timing);
    open_exit=false; checks[1][5]^=1; pose_msg[8]=0; on_pose(manager,pose_msg); checks[1][5]^=1;
    down[0x58]=1; pose_msg[8]=0; on_pose(manager,pose_msg); down[0x58]=0;
    putd(melee,0x1c0,30.005); pose_msg[8]=0; on_pose(manager,pose_msg);
    putd(melee,0x1c0,guard.attack);
    open_exit=true; pose_msg[8]=0; on_pose(manager,pose_msg);
    animate=saved_pose;
    putp(rows+115*0x30,0,NULL); putp(rows+172*0x30,0,NULL);
}

#include "fluid_pad.h"

/* The older cases time the guard on its own. reaction_tests covers the
   body and the pushback with the shipped settings. */
static void guard_only(void)
{
    cfg.reaction=cfg.shove=cfg.hit_stop=cfg.kick=cfg.valor=0;
    cfg.pose_impact=.23f;
    cfg.shield_impact=.19f;
}

static void parry_tests(void)
{
    Settings saved=cfg;
    setup();
    guard_only();
    cfg.diagnostics=false;
    /* Also exercise tap-only mode with the legacy single-press fixtures. */
    cfg.hold_guard=false;
    cfg.arc=180; cfg.facing=0;
    shield_pool=test_pool; shield_cost=test_cost; spend_shield=test_spend;
    strike_severity=test_severity;
    putp(shield_component,0,game+0x1956e48); putp(shield_component,0x48,actor);
    putp(shield_component,0x30,shield_settings);
    object(shield_settings,0x1957300,shield_reserve_id); puti(shield_settings,0x20,5);
    component=test_lookup; enum_value=get_size; game_focused=is_focused;
    action_index=index_of_action; handle_input=original_input; submit_row=stock_row;
    input_slot=local_input; read_buttons=read_sample;
    response.model=attacker_model; response.describe=describe; response.create=new_event;
    response.finish=finish_description; response.part=default_part; response.init=init_packet;
    response.enqueue=send_packet; response.release=release_object; response.clear=clear_packet;
    response.message=model_pause;
    putp(game,0x18b14b8,game+0x978240);
    effects.create=create_effect; effects.emit=emit_effect; effects.tick=gameplay; effects.stop=end_effect;
    effects.play=play_impact; putp(game,0x894db68,audio_device); audio_device[0x20]=1;
    putp(game,0x8952338,timer); game[0x894db71]=1;
    putp(game,0x8982c98,timer); putp(game,0x8982a88,timer); putp(game,0x897a600,timer);
    putp(game,0x26c5e68,scene); putp(game,0x897a818,timer); putp(scene,0,scene_vt);
    putp(scene_vt,0x38,(void *)add_effect);
    effects.add=add_effect; effects.remove=remove_from_scene;
    assert(!scene_ready(scene)); putp(scene_vt,0x40,(void *)remove_from_scene);
    assert(scene_ready(scene));
    putp(input_msg,0x10,bank); putp(dodge_res,0x20,action);
    putp(receiver,0x30,buddy); putp(receiver,0x48,actor); putp(person,0x48,foe);
    object(buddy,0x19378d8,buddy_id); object(fact,0x1830bf0,size_id); putp(buddy,0x38,fact);
    object(human_type,0x18a7420,physical_type); object(robot,0x18a7420,machine_type);
    object(light_hp,0x18a7420,health_light); putp(robot,0x20,human_type);
    object(row,0x18a8098,shared_light[0].id); putf(row,0x50,25.5f); putf(collision,0x60,1);
    putd(collision,0x48,1.125); putd(collision,0x58,1.2);
    putp(impact,0x18,event_link+0x20); putp(event_link,0x38,event_data);
    putp(impact,0x280,damage_component); putp(damage_component,0,game+0x1929248);
    putp(damage_component,0x98,event_link); putp(foe,0xd0,person);
    object(wing_config,0x18b8990,wing_effect); object(wing,0x184f1b8,wing_particles);
    putp(wing_config,0xa0,wing); object(flash,0x184f1b8,impact_particles); flash[0x20]=1;
    Object *items=calloc(23437,sizeof(Object));
    assert(items);
    items[131]=dodge_res; items[5254]=wing_config;
    object(shock_config,0x18b8990,impact_effect); object(sound,0x1882ce8,impact_audio);
    putp(game+0x1882ce8,0x20,game+0x679b30); putp(sound,0x268,action);
    putp(shock_config,0x80,sound); putp(shock_config,0xa0,flash);
    items[0]=weapon; items[112]=shock_config; items[610]=sound; items[1030]=flash;
    sound[0x74]=1; flash[0x20]=0; remember_impact(items);
    assert(!effects.sound && !effects.impact);
    sound[0x74]=0; flash[0x20]=1;
    putp(shock_config,0x80,NULL); flash[8]^=1; remember_impact(items);
    assert(!effects.sound && !effects.impact);
    putp(shock_config,0x80,sound); flash[8]^=1;
    Settings normal=cfg;
    cfg=(Settings){.parry=true,.impact_sound=true};
    assert(loading_resources());
    Group spear_group={1428,23437,items};
    prepare(&spear_group);
    assert(effects.sound==sound && !effects.impact);
    cfg=normal;
    remember_impact(items); remember_impact(items);
    remember_effects(items); remember_effects(items);
    assert(integer(wing,0x18)==1 && integer(flash,0x18)==1 && integer(sound,0x18)==1);
    InitializeCriticalSection((void *)(actor+0x298));
    InitializeCriticalSection((void *)(foe+0x298));
    putf(actor,0xf0,1); putf(actor,0x100,1); putd(foe,0xe0,3); foe[8]=55; other[8]=56;
    memset(down+0x58,0,0x38); stagger[0x50]=0; mover[0x151]=1;
    rolling=false; attacking=true; puti(entry,8,6); puti(melee,0x1c8,0);
    puti(melee,0x1b0,0); puti(melee,0x278,0);
    int before=interrupts;
    attempt(30);
    assert(guard.armed && interrupts==before+1);
    test_exits();
    human=true;
    press_at(30.01,true);
    assert(interrupts==before+1);
    fx_tick(30.01); fx_tick(30.015);
    assert(emitted==1 && !played && !guard.cues && sparks.effect==wing_instance);
    attacking=false;
    assert(contact_at(30.02,foe,other,human_type)==25.5f);
    assert(contact_at(30.03,foe,actor,light_hp)==25.5f);
    putd(foe,0xe0,-3);
    assert(contact_at(30.04,foe,actor,human_type)==25.5f && guard.armed);
    putd(foe,0xe0,-.001); putd(foe,0xd8,1.74);
    assert(contact_at(30.05,foe,actor,human_type)==25.5f);
    putd(foe,0xe0,0); /* Exactly 90 degrees is included. */
    assert(contact_at(30.06,foe,actor,human_type)==-1 && guard.counter && packets==1);
    assert(contact_at(30.09,foe,actor,human_type)==-1 && packets==1);
    putd(foe,0xe0,1);
    putp(damage_component,0x98,other);
    assert(contact_at(30.10,foe,actor,human_type)==25.5f);
    fx_tick(30.11); assert(emitted==2 && played==1 && sparks.effect==wing_instance);
    press_at(30.22,true); fx_tick(30.22); assert(stopped==1 && emitted==2 && played==1);
    fx_tick(30.30); assert(stopped==1 && !sparks.effect);
    assert(contact_at(30.31,actor,other,light_hp)==25.5f && guard.counter);
    collision[0x20]=1; assert(contact_at(30.32,actor,foe,light_hp)==25.5f && guard.counter);
    collision[0x20]=0; row[8]^=1; assert(contact_at(30.33,actor,foe,light_hp)==25.5f);
    row[8]^=1; assert(contact_at(30.34,actor,foe,light_hp)==38.25f && !guard.counter);
    assert(contact_at(30.35,actor,foe,light_hp)==25.5f);
    /* A rejected press cannot move the cooldown deadline. Use explicit
       edges one millisecond apart so the simulated clock stays monotonic. */
    attempt(30.359); assert(!guard.armed && guard.pressed==30 && pause_count==1);
    press_at(30.9995,false); press_at(31,true); assert(guard.armed && guard.pressed==31);
    putd(actor,0xe0,NAN); fx_tick(31.01); assert(guard.cues==CUE_RAISE);
    putd(actor,0xe0,0); fx_tick(31.03); assert(!guard.cues && emitted==3 && played==1);
    press_at(31.2,false);
    assert(contact_at(31.351,foe,actor,human_type)==25.5f);
    fx_tick(31.36); assert(stopped==2 && played==1 && !sparks.effect);
    press_at(31.37,false); assert(!guard.armed);
    human=false;
    attempt(31.999); assert(!guard.armed && guard.pressed==31);
    test_size=small_id; press_at(31.9995,false); press_at(32,true);
    /* The opposite side at exactly 90 degrees, on the last allowed ms. */
    putd(foe,0xd8,-1.74); putd(foe,0xe0,-.001);
    assert(contact_at(32.2002,foe,actor,robot)==25.5f && guard.armed);
    putd(foe,0xe0,0); press_at(32.350,false);
    assert(guard.armed && contact_at(32.350,foe,actor,robot)==-1 && packets==2);
    putd(foe,0xd8,1.74); putd(foe,0xe0,1);
    test_size=medium_id; attempt(33);
    assert(contact_at(33.2002,foe,actor,robot)==-1 && packets==3);
    test_size=(Id)ID(2c6c2eaee5d247e4,919dd606b0649869);
    attempt(34); assert(contact_at(34.1,foe,actor,robot)==-1 && packets==3 && guard.counter);
    attempt(35); assert(contact_at(35.1,foe,actor,human_type)==-1 && packets==3);
    assert(contact_at(36.301,actor,foe,light_hp)==25.5f);
    test_size=(Id){0};
    attempt(37); assert(contact_at(37.1,foe,actor,robot)==-1 && packets==3);
    assert(packets==cleared && !integer(event_owner,0x18));
    focus_ok=false; attempt(38); assert(!guard.armed); focus_ok=true;
    rolling=true; attempt(39); assert(!guard.armed); rolling=false;
    down[0x58]=1; attempt(40); assert(!guard.armed); down[0x58]=0;
    putp(actor,0x80,foe); attempt(41); assert(!guard.armed); putp(actor,0x80,NULL);
    mover[0x151]=0; attempt(42); assert(!guard.armed); mover[0x151]=1;
    puti(action,0,-1); attempt(43); assert(!guard.armed); puti(action,0,0);
    cfg.counter=1; cfg.follow=0;
    attempt(44); assert(contact_at(44.1,foe,actor,robot)==-1 && !guard.counter);
    press_at(44.11,false); fx_tick(44.12); assert(emitted==4 && played==2);
    attempt(45); fx_tick(45.01); assert(sparks.effect==wing_instance);
    module[0x4b4]=1; fx_tick(45.02); assert(stopped==3 && !guard.actor); module[0x4b4]=0;
    attempt(45.2); guard.sampled-=600; assert(contact_at(45.3,foe,actor,robot)==25.5f);
    press_at(1,true); assert(!guard.armed && !guard.counter);
    cfg.window=.05f; cfg.exit_time=.2f; cfg.feedback=cfg.burst=cfg.impact_sound=false;
    attacking=true; attempt(46); press_at(46.125,false);
    assert(!guard.armed && leaving_for_parry(manager,actor));
    press_at(46.201,false); assert(!leaving_for_parry(manager,actor));
    attacking=false;
    assert(!integer(wing_instance,0x18) && !integer(flash_instance,0x18));
    press_at(46.99,false);
    bank[0x28+36*204+4]=bank[0x28+36*195+4]=1;
    press_at(46.995,false); assert(!guard.armed && !guard.held);
    bank[0x28+36*204+4]=bank[0x28+36*195+4]=0;
    physical_button=true; press_at(47,false); assert(guard.armed && guard.pressed==47);
    press_at(47.8,false); assert(!guard.armed);
    physical_button=false; press_at(47.81,false);
    cfg=saved; guard_only(); cfg.diagnostics=false; cfg.hold_guard=false;
    cue_tests();
    step_tests();
    parry_sequence_tests();
    timed_guard_tests();
    held_guard_tests();
    all_angle_tests();
    resumed_guard_tests();
    pad_tests();
    shield_tests(items);
    items[5254]=items[112]=NULL; remember_effects(items); remember_impact(items); free(items);
    assert(!integer(wing,0x18) && !integer(flash,0x18) && !integer(sound,0x18));
    DeleteCriticalSection((void *)(actor+0x298)); DeleteCriticalSection((void *)(foe+0x298));
    cfg=saved;
    puts("Parry input, interrupt, facing, timing, size filters, reaction packets and counter scope passed.");
    puts("Attempt sparks, success flash and sound, retries, duplicate contacts, toggles and cleanup passed.");
}
