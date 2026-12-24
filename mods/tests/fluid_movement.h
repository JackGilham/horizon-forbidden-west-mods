/* Real callback logic, synthetic player, input, damage and animation state. */
static BYTE controller[0x160], air_res[0x120];
static Object flight_component(Object list, Object type)
{
    if (list==actor+0xa0 && type==game+0x21ddb20) return controller;
    return test_lookup(list,type);
}
static void tap_in_air(double time)
{
    now(time);
    putd(dodge,0x88,time);
    air_input(actor,dodge,-DBL_MAX);
}
static void land(void)
{
    putp(state,0,game+0x19614a0);
    mover[0x151]=1;
    air_input(actor,dodge,timestamp(dodge,0x88));
    assert(!air.spent && !air.queued && !air_owner && !awaiting_landing);
}
static void jump(void)
{
    putp(state,0,game+0x195c858);
    putp(state,0x58,air_res);
    state[0x68]=1;
    mover[0x151]=0;
    putf(actor,0xf0,1); putf(actor,0xf4,0); putf(actor,0xfc,0); putf(actor,0x100,1);
}
static void check_air_travel(double start, int hz, float x, float y, float vx, float vy)
{
    jump();
    putf(controller,0x140,x); putf(controller,0x13c,y);
    tap_in_air(start);
    assert(air.queued && timestamp(dodge,0x88)==-DBL_MAX);
    float dt=1.f/hz;
    double dx=0, dy=0;
    for (int j=0;j<hz/3;++j) {
        double t=start+j/(double)hz;
        /* A quarter-turn changes local axes. Native world velocity
           stays the same, including its component across the dash. */
        if (j==2) {
            state[0x68]=2;
            putf(actor,0xf0,0); putf(actor,0xf4,1); putf(actor,0xfc,-1); putf(actor,0x100,0);
            putf(controller,0x140,-1);
            tap_in_air(t);
            assert(air.spent && !air.queued && timestamp(dodge,0x88)==-DBL_MAX);
        }
        Vector native={j<2 ? vx : vy,j<2 ? vy : -vx,3,4}, v=native, again=native;
        putd(actor,0xd8,42+dx);
        putd(actor,0xe0,19+dy);
        air_step(actor,state,&v,t,dt); air_step(actor,state,&again,t,dt);
        assert(!memcmp(&v,&again,sizeof v) && v.z==3 && v.w==4);
        if (!j) assert(air.measuring==cfg.diagnostics);
        if (j/(double)hz>.2) assert(!memcmp(&v,&native,sizeof v));
        dx+=dt*(j<2 ? v.x : -v.y);
        dy+=dt*(j<2 ? v.y : v.x);
        /* Only time outside the first 200 ms may carry native velocity.
           At 73 Hz this includes 40% of the fifteenth movement tick. */
        double after=fmax(0,(j+1)/(double)hz-.2);
        double distance=2.4/hypot(x,y);
        if ((j+1)/(double)hz>=.2) {
            assert(fabs(dx-distance*x-after*vx)<.00001);
            assert(fabs(dy-distance*y-after*vy)<.00001);
        } else {
            assert(fabs(dx*y-dy*x)<.00001 && dx*x+dy*y>0);
        }
    }
    assert(!air_owner && !air.measuring);
    tap_in_air(start+.4); assert(!air.queued && awaiting_landing);
    land();
}

static void air_tests(void)
{
    object(air_res,0x1961438,air_id);
    putp(controller,0x48,actor);
    jump();
    state[0x68]=3; tap_in_air(48);
    assert(!air.queued && timestamp(dodge,0x88)==48);
    state[0x68]=1; down[0x58]=1; tap_in_air(48.1); assert(!air.queued);
    down[0x58]=0; focus_ok=false; tap_in_air(48.2); assert(!air.queued);
    focus_ok=true; air_res[8]^=1; tap_in_air(48.3); assert(!air.queued); air_res[8]^=1;
    putf(controller,0x140,.1f);
    tap_in_air(48.4);
    Vector neutral={2,1,3,4};
    air_step(actor,state,&neutral,48.4,.02f);
    assert(!air.spent && !air_owner && neutral.x==2 && neutral.y==1 && timestamp(dodge,0x88)==-DBL_MAX);
    const int rates[]={30,60,73,120};
    const float directions[][2]={{0,1},{0,-1},{1,0},{-1,0},{1,1},{1,-1},{-1,1},{-1,-1},{.6f,.8f}};
    InitializeCriticalSection((void *)(actor+0x298));
    for (size_t i=0;i<ARRAYSIZE(rates);++i) {
        for (size_t j=0;j<ARRAYSIZE(directions);++j) {
            cfg.diagnostics=j<2;
            check_air_travel(50+i,rates[i],directions[j][0],directions[j][1],-3,7);
        }
    }
    DeleteCriticalSection((void *)(actor+0x298));
    cfg.diagnostics=false;
    check_air_travel(54,73,0,-.2f,0,0);
    check_air_travel(55,73,0,-1,0,-9);
    jump(); tap_in_air(56); air_step(actor,state,&neutral,56,.02f); assert(air.spent);
    down[0x58]=1; air_input(actor,dodge,-DBL_MAX); down[0x58]=0;
    Vector stopped={4,5,6,7};
    air_step(actor,state,&stopped,56,.02f);
    assert(stopped.x==4 && stopped.y==5 && !air_owner && awaiting_landing);
    land(); tap_in_air(56.1); assert(!air.queued && timestamp(dodge,0x88)==56.1);
}

static int deliveries, messages;
static void deliver_hit(Object a, Object packet) { assert(a && packet); ++deliveries; }
static void text_event(Object d, Object message) { assert(d==dodge && message); ++messages; }
static void protection_tests(void)
{
    BYTE packet[0xc0]={0}, link[0x30]={0}, source[0xa0]={0}, event[0x30]={0};
    putp(packet,0x20,link); putp(link,0x18,source); putp(source,0x90,foe+0x20); source[0x48]=9;
    putp(event,0,game+0x1825b90); puti(event,0x10,1029);
    dispatch_damage=deliver_hit; roll_event=text_event;
    rolling=true; now(60);
    on_roll_event(dodge,event); on_damage(actor,packet); assert(deliveries==1 && !protected_actor);
    InterlockedIncrement(&roll_generation);
    track_boost(actor,true,61);
    now(61.1); on_damage(actor,packet); assert(deliveries==2);
    event[0x20]=1; on_roll_event(dodge,event); assert(!protected_actor); event[0x20]=0;
    puti(event,0x10,2029); on_roll_event(dodge,event); assert(!protected_actor);
    puti(event,0x10,1029); on_roll_event(dodge,event);
    on_damage(actor,packet); assert(deliveries==2);
    now(61.274); on_roll_event(dodge,event); on_damage(actor,packet); assert(deliveries==2 && messages==5);
    on_damage(foe,packet); assert(deliveries==3);
    puti(packet,8,2); on_damage(actor,packet); puti(packet,8,0);
    source[0x48]=14; on_damage(actor,packet); source[0x48]=7;
    putp(source,0x90,actor+0x20); on_damage(actor,packet); putp(source,0x90,foe+0x20);
    assert(deliveries==6);
    now(61.275); on_damage(actor,packet); assert(deliveries==7);
    InterlockedIncrement(&roll_generation); now(62); on_roll_event(dodge,event);
    now(62.04); track_boost(actor,true,62.04); on_damage(actor,packet); assert(deliveries==7);
    actor[8]^=1; on_damage(actor,packet); actor[8]^=1; assert(deliveries==8);
    InterlockedIncrement(&roll_generation); on_damage(actor,packet); assert(deliveries==9);
    track_boost(actor,false,62.1);
    /* Simulate different update rates. Keep the native end at the first
       sample after 367 ms, then check a fixed deadline from that event. */
    const int rates[]={30,60,73,120,144};
    for (unsigned i=0;i<ARRAYSIZE(rates);++i) {
        int hz=rates[i];
        double start=63+i, end=start+ceil(.367*hz)/hz;
        Roll roll={0};
        InterlockedIncrement(&roll_generation);
        for (int n=1;n<=hz/3;++n) {
            double time=start+(double)n/hz;
            bool armed=roll.extended;
            Vector velocity_sample={0,8,0,0};
            extend(&roll,(uintptr_t)actor,time,1.f/hz,true,true,&velocity_sample);
            if (!armed && roll.extended) track_boost(actor,true,time);
        }
        assert(roll.extended && !protected_actor);
        now(end); on_roll_event(dodge,event);
        int before=deliveries;
        for (int frame=0;frame<=hz/5;++frame) {
            now(end+(double)frame/hz);
            on_damage(actor,packet);
            if (frame*1000>=175*hz) ++before;
            assert(deliveries==before);
        }
        track_boost(actor,false,end+.2);
    }
    rolling=false;
    puts("Held rolls protected at 174 ms, expired at 175 ms, with elapsed-time checks at 30/60/73/120/144 Hz.");
}

static bool test_bool(Object result, Object definition, Object network, uint16_t source)
{
    assert(definition && network && source==7508);
    *result=0;
    return false;
}

static void automatic_recovery(Object rows, Object tests)
{
    BYTE conditions[4][0x50]={0}, value=0, first[0x48]={0}, row[0x18]={0};
    static BYTE stamps[10399*0x30];
    uint16_t checks[]={99,100,101,102}, ids[]={7538,82,70,81};
    Object exit=rows+13*48;
    putp(exit,0,checks); putw16(exit,0x20,4); putw16(exit,0x2a,7927);
    for (int i=0;i<4;++i) {
        putp(tests,(99+i)*8,conditions[i]);
        putw16(conditions[i],0,i ? 0x274 : 0x269);
        putw16(conditions[i],0x48,ids[i]);
    }
    putp(net,8,stamps); puti(net,0x28,24);
    assert(getup_condition(net)==conditions[0]);
    conditions[1][0x4c]=1; assert(!getup_condition(net)); conditions[1][0x4c]=0;
    checks[3]=103; assert(!getup_condition(net)); checks[3]=102;
    active_test=test_bool;
    cfg.ground_dodge=false;
    object(first,0x1927fc0,(Id)ID(a649132783f7408d,8af1ebd8f948eb22));
    putp(row,0,first); putf(row,8,1); putf(row,12,.4f);
    puti(down,0x78,1); puti(down,0x7c,1); putp(down,0x60,first); putp(down,0x80,row);
    putd(dodge,0x88,-DBL_MAX); putd(dodge,0x80,-DBL_MAX);
    now(65); choose(dodge,actor,65);
    now(65.3); choose(dodge,actor,65.3);
    assert(!stand_gate(manager,actor).getup); /* Still timed. */
    mover[0x151]=0; now(65.32); choose(dodge,actor,65.32);
    assert(!landed_actor);
    puti(down,0x78,0); putp(down,0x60,NULL); putp(down,0x80,NULL);
    now(65.35); choose(dodge,actor,65.35); assert(!stand_gate(manager,actor).getup);
    mover[0x151]=1; now(65.5); choose(dodge,actor,65.5);
    now(65.749); choose(dodge,actor,65.749); assert(!stand_gate(manager,actor).getup);
    now(65.75); choose(dodge,actor,65.75);
    assert(!current_landing(actor,65.75,.18f,65.31)); /* Pre-bounce request. */
    assert(current_landing(actor,65.75,.18f,65.7));
    pinned=true; assert(!stand_gate(manager,actor).getup); pinned=false;
    actor[8]^=1; assert(!stand_gate(manager,actor).getup); actor[8]^=1;
    rolling=true; assert(!stand_gate(manager,actor).getup); rolling=false;
    evaluating=stand_gate(manager,actor);
    assert(evaluating.getup==conditions[0]);
    puti(stamps,7510*0x30+0x20,23); /* Falling only. */
    assert(!on_active(&value,conditions[0],net,7508));
    puti(stamps,7522*0x30+0x20,22); /* Stale impact. */
    assert(!on_active(&value,conditions[0],net,7508));
    puti(stamps,7522*0x30+0x20,23);
    assert(!on_active(&value,conditions[0],other,7508));
    assert(!on_active(&value,conditions[1],net,7508));
    assert(on_active(&value,conditions[0],net,7508) && value==1);
    evaluating=(RollGate){0};
    assert(!on_active(&value,conditions[0],net,7508));
    down[0x89]=1; now(65.78); choose(dodge,actor,65.78);
    assert(!landed_actor && !stand_gate(manager,actor).getup);
    down[0x89]=0; cfg.ground_dodge=true;
    putp(net,8,NULL); putp(exit,0,NULL);
    puts("Automatic get-up after release and 250 ms on the floor, bounce reset, fall, pins and animation checks passed.");
}
static void floor_tests(void)
{
    BYTE machine[0x40]={0}, node[0x60]={0}, rows[57*48]={0}, attrs[16]={0};
    BYTE tests[176*8]={0}, condition[0x50]={0}, check[2]={109,0}, result=0;
    Object nodes=ptr(ptr(net,0),0xb8), exit=rows+54*48;
    putp(nodes,7372*8,node); puti(node,0,10); putw16(node,8,7372); putw16(node,0x1a,1);
    putp(node,0x48,attrs); putp(attrs,0,machine); putp(machine,0x18,rows);
    putw16(machine,0xa,0x2a); putw16(machine,0x12,57); putw16(machine,0x2a,176);
    putp(exit,0,check); putw16(exit,0x20,1); putw16(exit,0x2a,7968);
    putp(machine,0x30,tests); putp(tests,109*8,condition);
    putw16(condition,0,0x274); puti(condition,0x48,158); condition[0x4c]=1;
    assert(floor_breakout(net)==condition);
    bool_test=test_bool; down[0x58]=1; floor_tag=true; mover[0x151]=1;
    puti(down,0x78,0); putp(down,0x60,NULL); slots[0x20]=1; slots[0xa0]=0;
    pending=(Pending){.actor=(uintptr_t)actor,.at=64,.cancel=true,.window=GROUND_ROLL};
    putd(dodge,0x80,64);
    now(64);
    Recovery contact={.active=true,.grounded=true,.timed=true,.landed=63.75,.last=64};
    publish_landing(actor,&contact);
    evaluating=roll_gate(manager,actor);
    assert(evaluating.breakout==condition && !on_bool(&result,condition,actor,7508));
    assert(!on_bool(&result,timing,net,7508) && !result);
    assert(on_bool(&result,condition,net,7508) && result);
    pinned=true; assert(!roll_gate(manager,actor).breakout); pinned=false;
    mover[0x151]=0; assert(!roll_gate(manager,actor).breakout); mover[0x151]=1;
    puti(down,0x78,1); assert(!roll_gate(manager,actor).breakout); puti(down,0x78,0);
    check[0]=96; assert(!roll_gate(manager,actor).breakout); check[0]=109;
    cfg.ground_exit=false; assert(!roll_gate(manager,actor).breakout); cfg.ground_exit=true;
    evaluating=(RollGate){0}; pending=(Pending){0};
    automatic_recovery(rows,tests);
    evaluating=(RollGate){0}; pending=(Pending){0}; floor_tag=false; down[0x58]=0;
    putp(nodes,7372*8,NULL); putd(dodge,0x80,-DBL_MAX);
}

static void movement_tests(void)
{
    setup(); component=flight_component; game_focused=is_focused;
    assert(cfg.air_dodge && cfg.ground_exit && cfg.protection==.175f && cfg.air_time==.2f &&
           cfg.air_distance==2.4f && cfg.air_deadzone==.15f && cfg.parry_pose);
    air_tests(); protection_tests(); floor_tests();
    puts("Air input, 2.4 m in all directions at 30/60/73/120 Hz, momentum, landing, held protection and knockdown exits passed.");
}
