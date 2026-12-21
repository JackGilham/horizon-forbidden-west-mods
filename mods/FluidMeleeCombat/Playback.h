#pragma once

/* Player animation manager 5537:0 and its network 5537:898. */
static const Id manager_id = ID(83c7c12617354c5c,ba2d1201af703ecf);
static const Id network_id = ID(262629646bc94900,924af56f77f5b7da);
static Handler animate;
static bool (*duration_test)(Object,Object,Object,uint16_t);
static bool (*bool_test)(Object,Object,Object,uint16_t);
static bool (*active_test)(Object,Object,Object,uint16_t);

static bool player_manager(Object manager, Object actor)
{
    return actor && ptr(manager,0x48) == actor &&
           resource(ptr(manager,0x30),0x18c20e0,&manager_id);
}

static bool in_reaction(Object actor)
{
    Object down = find(actor,0x21a2dc0), stagger = find(actor,0x21aae20);
    return (down && (down[0x58] || down[0x89] || integer(down,0x78)>0)) ||
           (stagger && stagger[0x50]);
}

static bool playing_strike(Object manager, Object actor)
{
    Object melee = spear(actor);
    if (!melee || !safe_queue(melee) || move_index(melee) < 0) return false;
    Object entry = ptr(melee,0x250);
    if (!entry || !tag(manager,integer(entry,8)) || tag(manager,integer(melee,0x388))) return false;
    Object dodge = find(actor,0x219c770);
    return ptr(dodge,0x58) == manager && ptr(dodge,0x48) == actor &&
           !tag(manager,integer(dodge,0x60)) && !in_reaction(actor);
}

static uint16_t word_at(Object obj, size_t offset)
{
    uint16_t value;
    memcpy(&value,obj+offset,sizeof value);
    return value;
}

/* In player network 5537:898, Navigation (355) row 107 is the 100 ms
   Close_Combat_Dodge transition (6076). Its four conditions are Dodge,
   the timing event on Close_Combat, Melee_Combo active and variant zero.
   Only the second condition is ours. A dash has an identical event test
   in a different row, so checking the event number alone is insufficient. */
static Object navigation(Object network)
{
    Object def = ptr(network,0);
    if (!def || integer(def,0xb0) != 10399) return NULL;
    Object nav = ptr(ptr(def,0xb8),355*8);
    if (!nav || integer(nav,0) != 10 || word_at(nav,8) != 355 || word_at(nav,0x1a) != 1)
        return NULL;
    Object machine = ptr(ptr(nav,0x48),0);
    if (!machine || word_at(machine,0xa) != 0x2a || word_at(machine,0x12) != 235 ||
        word_at(machine,0x2a) != 1347 || !ptr(machine,0x18)) return NULL;
    return machine;
}

static Object dodge_timing(Object network)
{
    Object machine=navigation(network);
    if (!machine) return NULL;
    Object row = ptr(machine,0x18)+107*0x30;
    static const uint16_t checks[] = {1095,1096,1097,1098};
    if (word_at(row,0x2a) != 6076 || word_at(row,0x20) != ARRAYSIZE(checks) ||
        !ptr(row,0) || memcmp(ptr(row,0),checks,sizeof checks)) return NULL;
    Object condition = ptr(ptr(machine,0x30),1096*8);
    return condition && word_at(condition,0) == 0x26a && !condition[2] &&
           word_at(condition,0x48) == 5306 && integer(condition,0x54) == -1 &&
           integer(condition,0x58) == 97 ? condition : NULL;
}

typedef struct { Object network, timing, moving; bool parry; Object breakout, getup; } RollGate;
static _Thread_local RollGate evaluating;

static Object player_network(Object manager)
{
    Object asset=ptr(ptr(manager,0x30),0x58), instance=ptr(manager,0xb8);
    Object network=ptr(instance,0x40);
    return resource(asset,0x1825868,&network_id) && ptr(instance,0x38)==asset &&
           network && ptr(asset,0xf8)==ptr(network,0) ? network : NULL;
}

/* Confirm both normal Close_Combat_To_OnGround_Default transitions.
   The game still tests movement, attack inputs, charge, repair and perch.
   Never change other transitions using the same 200 or 201 event. */
static RollGate ground_gate(Object manager)
{
    Object network=player_network(manager), machine=navigation(network);
    if (!machine || !ptr(machine,0x30)) return (RollGate){0};
    static const uint16_t checks[][10]={
        {1100,1101,1102,1103,1104,1105,1106,1107,1108,1109},
        {1120,1121,1122,1123,1124,1125,1126,1127,1128}
    };
    Object tests[2];
    for (int i=0; i<2; ++i) {
        Object row=ptr(machine,0x18)+(i ? 172 : 115)*0x30;
        uint16_t count=i ? 9 : 10;
        if (word_at(row,0x2a)!=(i ? 6141 : 6084) || word_at(row,0x20)!=count ||
            !ptr(row,0) || memcmp(ptr(row,0),checks[i],count*2)) return (RollGate){0};
        Object condition=ptr(ptr(machine,0x30),(i ? 1125 : 1106)*8);
        if (!condition || word_at(condition,0)!=0x26a || condition[2] || word_at(condition,0x48)!=5306 ||
            integer(condition,0x54)!=201-i || integer(condition,0x58)!=201-i) return (RollGate){0};
        tests[i]=condition;
    }
    return (RollGate){.network=network,.timing=tests[0],.moving=tests[1],.parry=true};
}
static bool leaving_for_parry(Object manager, Object actor);
static void show_parry(Object manager, Object actor, Object pose);

static Object hit_responses(Object network)
{
    Object def=ptr(network,0);
    if (!def || integer(def,0xb0)!=10399) return NULL;
    Object node=ptr(ptr(def,0xb8),7372*8);
    if (!node || integer(node,0)!=10 || word_at(node,8)!=7372 || word_at(node,0x1a)!=1)
        return NULL;
    Object machine=ptr(ptr(node,0x48),0);
    if (!machine || word_at(machine,0xa)!=0x2a || word_at(machine,0x12)!=57 ||
        word_at(machine,0x2a)!=176 || !ptr(machine,0x18)) return NULL;
    return machine;
}

/* Ending the timer only drops the Knockdown control. HitResponses then
   waits for OnGround_Poses before entering GetUp. Its existing row 54
   blends Knockdown or GetUp back to Base without that wait. Scope this
   one condition to an accepted floor roll. Never set the Mount input. */
static Object floor_breakout(Object network)
{
    Object machine=hit_responses(network);
    if (!machine) return NULL;
    Object row=ptr(machine,0x18)+54*0x30;
    if (word_at(row,0x2a)!=7968 || word_at(row,0x20)!=1 ||
        !ptr(row,0) || word_at(ptr(row,0),0)!=109) return NULL;
    Object condition=ptr(ptr(machine,0x30),109*8);
    return condition && word_at(condition,0)==0x274 && integer(condition,0x48)==158 &&
           condition[0x4c]==1 ? condition : NULL;
}

/* HitResponses row 13 transitions from Physics to GetUp. Check all
   four conditions and allow only the first (OnGround_Poses active) to
   also recognise Floor_Hit. Keep Die, Swim and Knockdown under game
   control, including the native blend and choice of stand-up animation. */
static Object getup_condition(Object network)
{
    Object machine=hit_responses(network);
    if (!machine || !ptr(machine,0x30)) return NULL;
    static const uint16_t checks[]={99,100,101,102}, controls[]={82,70,81};
    Object row=ptr(machine,0x18)+13*0x30;
    if (word_at(row,0x2a)!=7927 || word_at(row,0x20)!=4 || !ptr(row,0) ||
        memcmp(ptr(row,0),checks,sizeof checks)) return NULL;
    Object tests=ptr(machine,0x30);
    for (unsigned i=0;i<ARRAYSIZE(controls);++i) {
        Object test=ptr(tests,(100+i)*8);
        if (!test || word_at(test,0)!=0x274 || integer(test,0x48)!=controls[i] || test[0x4c])
            return NULL;
    }
    Object condition=ptr(tests,99*8);
    return condition && word_at(condition,0)==0x269 && !condition[2] &&
           word_at(condition,0x48)==7538 ? condition : NULL;
}

static bool floor_released(Object actor, Object dodge)
{
    Object down=find(actor,0x21a2dc0);
    return on_floor(actor,down,dodge) && !integer(down,0x78) && !ptr(down,0x60) &&
           !ptr(actor,0x80) && !(integer(actor,0x98)&0xa0000100) && can_end_down(down);
}

static RollGate stand_gate(Object manager, Object actor)
{
    if (!atomic_load_explicit(&landed_actor,memory_order_relaxed)) return (RollGate){0};
    double now=game_seconds();
    if (!current_landing(actor,now,cfg.floor_minimum,now)) return (RollGate){0};
    Object dodge=find(actor,0x219c770);
    if (ptr(dodge,0x58)!=manager || ptr(dodge,0x48)!=actor ||
        tag(manager,integer(dodge,0x60)) || !floor_released(actor,dodge)) return (RollGate){0};
    Object network=player_network(manager), condition=getup_condition(network);
    notice(condition ? GETUP_READY : GETUP_SKIP);
    return (RollGate){.network=network,.getup=condition};
}

static bool on_active(Object result, Object definition, Object network, uint16_t source)
{
    bool active=active_test(result,definition,network,source);
    if (!active && evaluating.getup && definition==evaluating.getup && network==evaluating.network) {
        /* As in 8e9300, during evaluation a node's last completed frame
           is the network frame minus one. Never substitute Fly/FallCycle. */
        Object stamps=ptr(network,8);
        uint32_t frame=(uint32_t)integer(network,0x28);
        if (stamps && frame && (uint32_t)integer(stamps,7522*0x30+0x20)==frame-1) {
            result[0]=1;
            notice(GETUP_OPEN);
            return true;
        }
    }
    return active;
}

static bool on_bool(Object result, Object definition, Object network, uint16_t source)
{
    bool active=bool_test(result,definition,network,source);
    if (!active && evaluating.breakout && evaluating.breakout==definition && evaluating.network==network) {
        result[0]=1;
        notice(GROUND_EXIT);
        return true;
    }
    return active;
}

/* Called only from the player's ordinary pose pass. A request remains
   eligible while the original game-owned Dodge signal is still alive. */
static RollGate roll_gate(Object manager, Object actor)
{
    AcquireSRWLockShared(&pending_lock);
    Pending action = pending;
    ReleaseSRWLockShared(&pending_lock);
    bool ground=action.window==GROUND_ROLL;
    if (!action.cancel || action.actor != (uintptr_t)actor || !(ground ? cfg.ground_exit : cfg.direct_roll))
        return (RollGate){0};
    Object dodge = find(actor,0x219c770);
    if (ptr(dodge,0x58) != manager || ptr(dodge,0x48) != actor ||
        timestamp(dodge,0x80) != action.at || timestamp(dodge,0x90) == action.at ||
        (!ground && in_reaction(actor)) || tag(manager,integer(dodge,0x60))) return (RollGate){0};
    Object input = anim_slot(manager,integer(dodge,0x64),"Dodge");
    Object exhausted = anim_slot(manager,integer(dodge,0x70),"Dodge_Exhausted");
    if (!input || !input[0x20] || !exhausted || exhausted[0x20]) return (RollGate){0};
    Object network=player_network(manager);
    if (ground) {
        if (!current_landing(actor,game_seconds(),cfg.ground_delay,action.at) ||
            !floor_released(actor,dodge)) return (RollGate){0};
        Object gate=floor_breakout(network);
        if (!gate) notice(GROUND_SKIP);
        return (RollGate){.network=network,.breakout=gate};
    }
    if (network) {
        Object timing = dodge_timing(network);
        if (timing) {
            notice(ROLL_ENTER);
            return (RollGate){.network=network,.timing=timing};
        }
    }
    notice(ROLL_SKIP);
    return (RollGate){0};
}

static bool on_duration(Object result, Object definition, Object network, uint16_t source)
{
    bool active = duration_test(result,definition,network,source);
    if (!active && evaluating.timing && definition &&
        (definition == evaluating.timing || definition == evaluating.moving) &&
        network == evaluating.network) {
        result[0] = 1;
        notice(evaluating.parry ? PARRY_EXIT : ROLL_OPEN);
        return true;
    }
    return active;
}

/* MsgGetAnimatedPose has already received the model's hit-stop factor.
   Only advance the player's animation evaluation and its event tracks.
   The stock handler reads pose and delta, then sets the handled byte at +8.
   Other listeners, the mover and the post-update timers keep their own dt. */
static void on_pose(Object manager, Object message)
{
    Object actor = ptr(manager,0x48);
    if (ptr(message,0) != game+0x18b1708 || message[8] || message[0x1c] || !ptr(message,0x10) ||
        !player_manager(manager,actor) || actor != player_actor() || !walking(actor)) {
        animate(manager,message);
        return;
    }
    RollGate saved = evaluating;
    evaluating = cfg.direct_roll || cfg.ground_exit ? roll_gate(manager,actor) : (RollGate){0};
    if (!evaluating.timing && !evaluating.breakout && cfg.early_getup)
        evaluating=stand_gate(manager,actor);
    if (!evaluating.timing && !evaluating.breakout && !evaluating.getup &&
        cfg.parry && cfg.exit_time>0 && leaving_for_parry(manager,actor))
        evaluating=ground_gate(manager);
    float dt = number(message,0x18);
    if (cfg.playback > 1 && dt > 0 && dt <= .1f && !evaluating.timing &&
        playing_strike(manager,actor)) {
        _Alignas(16) BYTE copy[0x20];
        memcpy(copy,message,sizeof copy);
        dt *= cfg.playback;
        memcpy(copy+0x18,&dt,sizeof dt);
        animate(manager,copy);
        message[8] = copy[8];
        notice(FASTER_SWING);
    } else animate(manager,message);
    evaluating = saved;
    if (cfg.parry_pose && message[8]) show_parry(manager,actor,ptr(message,0x10));
}
