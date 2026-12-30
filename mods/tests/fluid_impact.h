/* The freeze, camera kick, valor and body part stagger of a timed win, each
   against small stand-ins for the native lists. No game code runs here. */
static BYTE main_loop[0x598], slow_list[0x20];
static volatile LONG begun, ended;
static float end_ease;
static int begin_freeze(Object list, float scale, float camera, float in, float camera_in)
{
    assert(list==slow_list && scale==.06f && camera==1 && in==.07f && camera_in==.07f);
    InterlockedIncrement(&begun);
    return 5;
}
static void finish_freeze(Object list, int *handle, float ease, float camera_ease)
{
    assert(list==slow_list && *handle==5 && ease==camera_ease);
    *handle=-1;
    end_ease=ease;
    InterlockedIncrement(&ended);
}
static bool thawed(LONG count)
{
    for (int i=0;i<200 && ended!=count;++i) Sleep(5);
    return ended==count;
}

static double win_at(double at)
{
    attempt(at);
    assert(contact_at(at+.05,foe,actor,robot)==-1 && guard.deflected);
    return at+.05;
}

static void freeze_tests(double at)
{
    Object before=ptr(game,0x8983150);
    putp(game,0x8983150,main_loop); putp(main_loop,0x590,slow_list);
    freeze.begin=begin_freeze; freeze.end=finish_freeze;
    cfg.hit_stop=.04f;
    assert(parry_feedback());
    /* No timer means no freeze, since nothing would end it. */
    double hit=win_at(at); fx_tick(hit+.01);
    assert(!begun && !(guard.cues&CUE_FREEZE));
    freeze.timer=CreateThreadpoolTimer(freeze_over,NULL,NULL);
    assert(freeze.timer);
    hit=win_at(at+=3);
    assert(guard.cues==CUE_FREEZE);
    fx_tick(hit+.01); fx_tick(hit+.02);
    assert(begun==1 && !guard.cues && thawed(1) && end_ease==.08f && freeze.handle==-1);
    /* A late frame drops it. A second win during one only extends it. */
    hit=win_at(at+=3); fx_tick(hit+.12); assert(begun==1 && !guard.cues);
    cfg.hit_stop=.25f;
    hit=win_at(at+=3); fx_tick(hit+.01); assert(begun==2 && hit_stop() && begun==2 && ended==1);
    /* Quitting ends it on the spot. */
    stop_freezing(); assert(ended==2 && !end_ease && freeze.handle==-1);
    /* A new world has a new list. Never hand it an old handle. */
    cfg.hit_stop=.04f; assert(hit_stop() && begun==3);
    putp(main_loop,0x590,NULL); Sleep(120);
    assert(ended==2 && freeze.handle==-1 && !hit_stop());
    putp(main_loop,0x590,slow_list);
    CloseThreadpoolTimer(freeze.timer); freeze.timer=NULL;
    cfg.hit_stop=0;
    putp(game,0x8983150,before);
}

static BYTE shake_asset[0x30];
static int shakes, shake_step;
static int new_shake(Object unused, BYTE kind, Object none, Object asset)
{
    assert(!unused && kind==0xff && !none && asset==shake_asset && shake_step==0 && integer(asset,0x18)==2);
    shake_step=1;
    return 9;
}
static void start_shake(Object unused, int id) { assert(!unused && id==9 && shake_step==1); shake_step=2; }
static void scale_shake(Object unused, int id, float scale)
{
    assert(!unused && id==9 && scale==3 && shake_step==2);
    shake_step=3;
}
static void free_shake(Object unused, int *id) { assert(!unused && *id==9 && shake_step==3); *id=-1; shake_step=0; ++shakes; }

static void kick_tests(double at)
{
    Object *items=calloc(23437,sizeof(Object));
    assert(items);
    Group group={23437,23437,items};
    items[131]=dodge_res; items[8817]=shake_asset;
    object(shake_asset,0x188c2a0,kick_shake);
    cfg.kick=1.5f;
    effects.new_shake=new_shake; effects.start_shake=start_shake;
    effects.scale_shake=scale_shake; effects.free_shake=free_shake;
    prepare(&group); prepare(&group);
    assert(effects.kick==shake_asset && integer(shake_asset,0x18)==1);
    double hit=win_at(at); fx_tick(hit+.01); assert(!shakes && !guard.cues); /* no shake manager */
    putp(game,0x897a530,timer);
    hit=win_at(at+=3); assert(guard.cues==CUE_KICK);
    fx_tick(hit+.01); fx_tick(hit+.02);
    assert(shakes==1 && !guard.cues && integer(shake_asset,0x18)==1);
    shake_asset[8]^=1; prepare(&group); assert(!effects.kick && !integer(shake_asset,0x18));
    hit=win_at(at+=3); fx_tick(hit+.01); assert(shakes==1 && !guard.cues);
    shake_asset[8]^=1; prepare(&group); assert(effects.kick);
    forget_assets(&group); assert(!effects.kick && !integer(shake_asset,0x18));
    putp(game,0x897a530,NULL);
    cfg.kick=0;
    free(items);
}

static BYTE reward_settings[0xd0], reward_table[4*REWARD_ENTRY], stock_reward[REWARD_BYTES], stock_copy[REWARD_BYTES];
static int granted;
static bool surge;
static void take_reward(Object component_ptr, Object message)
{
    assert(component_ptr==rewards && TryAcquireSRWLockExclusive(&guard_lock));
    ReleaseSRWLockExclusive(&guard_lock);
    assert(!memcmp(ptr(message,0x10)-0x20+8,foe+8,16) && !memcmp(message+0x38,reward_settings+0xc0,16));
    Object lent=ptr(reward_table,2*REWARD_ENTRY+0x10), label=ptr(lent,0x40);
    assert(lent!=stock_reward && ptr(lent,0)==ptr(stock_reward,0) && integer(lent,0x18)>1000 && !ptr(lent,0x30));
    for (int i=0;i<3;++i) assert(number(lent,0x20+4*i)==8);
    assert(ptr(label,0)==game+0x188ae20 && integer(label,0x18)>1000 && word_at(label,0x28)==5 &&
           !memcmp(ptr(label,0x20),"Parry",6));
    if (!surge) putf(rewards,0x80,number(rewards,0x80)+8);
    ++granted;
}
static HANDLE busy_ready, busy_done;
static DWORD WINAPI hold_actor(void *arg)
{
    (void)arg;
    EnterCriticalSection((void *)(actor+0x298));
    SetEvent(busy_ready);
    WaitForSingleObject(busy_done,5000);
    LeaveCriticalSection((void *)(actor+0x298));
    return 0;
}

static void valor_tests(double at)
{
    static const Id reward_id=ID(1122334455667788,99aabbccddeeff00);
    grant_reward=take_reward;
    putp(rewards,0,game+0x19373e0); putp(rewards,0x48,actor); putp(rewards,0x30,reward_settings);
    putp(rewards,0xe0,reward_table); puti(rewards,0xec,4);
    memcpy(reward_settings+0xc0,&reward_id,16);
    Object entry=reward_table+2*REWARD_ENTRY;
    memcpy(entry,&reward_id,16); puti(entry,0x18,1); putp(entry,0x10,stock_reward);
    putp(stock_reward,0,game+0x19372e8); puti(stock_reward,0x18,3); putf(stock_reward,0x20,2);
    putp(stock_reward,0x30,timer); putp(stock_reward,0x40,timer);
    memcpy(stock_copy,stock_reward,sizeof stock_copy);
    cfg.valor=8;
    /* Once per win, on the player's own update, and for the right enemy. */
    double hit=win_at(at);
    assert(guard.valor && !granted);
    press_at(hit+.02,false); press_at(hit+.04,false);
    assert(granted==1 && !guard.valor && number(rewards,0x80)==8);
    assert(ptr(entry,0x10)==stock_reward && !memcmp(stock_copy,stock_reward,sizeof stock_copy));
    /* Nothing for a miss or a held block. */
    attempt(at+=3); press_at(at+.6,false); assert(granted==1);
    attempt(at+=3); for (int n=1;n<=30;++n) press_at(at+n/60.,true);
    assert(contact_at(at+.5,foe,actor,robot)==-1); press_at(at+.52,false); assert(granted==1);
    /* A busy player only delays it, for up to a second. */
    busy_ready=CreateEventW(NULL,FALSE,FALSE,NULL); busy_done=CreateEventW(NULL,FALSE,FALSE,NULL);
    hit=win_at(at+=3);
    HANDLE thread=CreateThread(NULL,0,hold_actor,NULL,0,NULL);
    assert(thread && WaitForSingleObject(busy_ready,5000)==WAIT_OBJECT_0);
    press_at(hit+.02,false); assert(granted==1 && guard.valor);
    SetEvent(busy_done); assert(WaitForSingleObject(thread,5000)==WAIT_OBJECT_0);
    press_at(hit+.04,false); assert(granted==2 && !guard.valor);
    CloseHandle(thread); CloseHandle(busy_ready); CloseHandle(busy_done);
    /* Unexpected data leaves the game's rewards alone. A surge takes none. */
    Id foe_id; memcpy(&foe_id,foe+8,16);
    surge=true; assert(award_valor(actor,&foe_id)==VALOR_NONE && granted==3); surge=false;
    puti(entry,0x18,0); assert(award_valor(actor,&foe_id)==VALOR_NONE); puti(entry,0x18,1);
    putp(stock_reward,0,NULL); assert(award_valor(actor,&foe_id)==VALOR_NONE); putp(stock_reward,0,game+0x19372e8);
    putp(rewards,0x48,foe); assert(award_valor(actor,&foe_id)==VALOR_NONE); putp(rewards,0x48,actor);
    puti(rewards,0xec,1<<20); assert(award_valor(actor,&foe_id)==VALOR_NONE && granted==3);
    memset(rewards,0,sizeof rewards);
    cfg.valor=0;
}

/* Part 0 is the body with a flinch and a knockdown, 1 the head, 2 a leg
   whose stagger answers another damage type, 3 is gone. */
static BYTE part_rows[3][0x18], part_table[4*0x28], series_ids[3][2*16], series_rows[4][0x178];
static BYTE rule_rows[4][0xb8], step_rows[5][0x50];
static Object part_list[4], step_list[4][2];
static int refreshed;
static void refresh_parts(Object at) { assert(at==recoiling); at[0x1d8]=0; ++refreshed; }
static int locate_part(Object map, const Id *key)
{
    assert(map==recoiling+0xe0);
    for (int i=0;i<3;++i) if (!memcmp(key,part_rows[i]+8,16)) return i+1;
    return -1;
}
static Object find_series(Object at, const Id *key)
{
    assert(at==recoiling);
    int i=((const BYTE *)key)[0]-1;
    assert(i>=0 && i<4);
    return series_rows[i];
}
static bool answers_type(Object series, Object type) { assert(type==human_type); return series!=series_rows[3]; }
static void reaction_step(int i, float limit, int priority, float seconds)
{
    putp(step_rows[i],0,game+0x1945460);
    putf(step_rows[i],0x2c,limit); puti(step_rows[i],0x44,priority); putf(step_rows[i],0x48,seconds);
}

static void recoil_tests(double at)
{
    recoil.refresh=refresh_parts; recoil.locate=locate_part; recoil.series=find_series; recoil.answers=answers_type;
    cfg.severity=75;
    float severity=75;
    assert(recoil_part(foe,human_type,&severity)==-1 && severity==75); /* no reaction component */
    putp(recoiling,0,game+0x1944540); putp(recoiling,0x48,foe); recoiling[0x1d8]=1;
    puti(recoiling,0x128,4); putp(recoiling,0x130,part_list); putp(recoiling,0xe0,part_table); puti(recoiling,0xec,4);
    reaction_step(0,1,5,.6f); reaction_step(1,250,10,10); reaction_step(2,75,10,1.2f);
    reaction_step(3,75,10,1.5f); reaction_step(4,75,10,8);
    static const int steps[4][2]={{0,1},{2,4},{1,1},{3,3}}, series_of[3][2]={{0,2},{0,1},{3,3}};
    for (int i=0;i<4;++i) {
        putp(series_rows[i],0x170,rule_rows[i]); putp(rule_rows[i],0,game+0x19447f0);
        puti(rule_rows[i],0x70,2); putp(rule_rows[i],0x78,step_list[i]);
        for (int j=0;j<2;++j) step_list[i][j]=step_rows[steps[i][j]];
    }
    for (int i=0;i<3;++i) {
        part_rows[i][8]=(BYTE)(i+1); part_list[i]=part_rows[i];
        Object entry=part_table+(i+1)*0x28;
        puti(entry,0x10,2); putp(entry,0x18,series_ids[i]); puti(entry,0x20,1);
        for (int j=0;j<2;++j) series_ids[i][16*j]=(BYTE)(series_of[i][j]+1);
    }
    assert(recoil_part(foe,human_type,&severity)==1 && severity==93.75f && refreshed==1);
    /* Small machines stagger at 50 and fall over from 74. */
    putf(step_rows[2],0x2c,50); assert(recoil_part(foe,human_type,&severity)==1 && severity==62.5f);
    cfg.severity=150; assert(recoil_part(foe,human_type,&severity)==1 && severity==125); cfg.severity=75;
    putf(step_rows[2],0x2c,75);
    /* Accumulated by something other than force, or no such stagger. */
    severity=75;
    rule_rows[1][0xb0]=1; assert(recoil_part(foe,human_type,&severity)==-1 && severity==75); rule_rows[1][0xb0]=0;
    putp(recoiling,0x48,actor); assert(recoil_part(foe,human_type,&severity)==-1); putp(recoiling,0x48,foe);
    /* A win sends it to the head, or to the default part without one. */
    memcpy(&test_size,&medium_id,sizeof test_size);
    int sent=packets;
    want_part=1; want_severity=93.75f; win_at(at); assert(packets==sent+1);
    part_list[1]=NULL; want_part=7; want_severity=75; win_at(at+=3); assert(packets==sent+2);
    memset(recoiling,0,sizeof recoiling);
}

static void impact_tests(void)
{
    Settings saved=cfg;
    bool closed=closing;
    Id size=test_size;
    closing=false;
    cfg.hit_stop=cfg.kick=cfg.valor=0;
    freeze_tests(700);
    kick_tests(740);
    valor_tests(760);
    recoil_tests(790);
    guard=(Guard){0}; live_guard=0;
    closing=closed;
    test_size=size;
    cfg=saved;
    puts("Parry freeze and its timer, camera kick, valor and a body part's own stagger passed.");
}
