#pragma once

/* Controller parry: names, both kinds of pad sample, combination timing,
   hidden buttons, an attack leaked by the first button, and vibration. */
#define B(button) (1u<<(button))
static BYTE pad_sample[0x1e0], pad_manager[16], pad_action[6][0x240];
static int pad_origin[6][2], pad_kind;
static BYTE mixer[0x40], volumes[0x18], rumble_entries[2*0x18];
static int mixed;

static int fake_pad_type(Object m, int index) { assert(m==pad_manager && !index); return pad_kind; }

static void pad_reset(const char *binding, bool steam)
{
    memset(&pad,0,sizeof pad);
    memset(pad_sample,0,sizeof pad_sample);
    cfg.pad=parse_pad(binding);
    pad_kind=steam ? STEAM_PAD : 1;
    pad_type=fake_pad_type;
    putp(game,0x2343800,pad_manager);
    pad_gate=~0ull;
    /* Start with everything released. A button already down is ignored. */
    if (!steam) filter_pad(pad_sample,900);
}

/* Rows follow the installed game's table: light melee, heavy melee, aim,
   Walk, weapon wheel, and weapon technique on the same button as light. */
static void steam_rows(bool walk, bool translated)
{
    static const int code[]={233,234,215,WALK_ACTION,251,216};
    static const int key[]={409,601,600,420,408,409};
    puti(game,0x89772f0,6);
    for (int i=0;i<6;++i) {
        Object entry=game+0x89797d0+0x18*i;
        puti(entry,0,code[i]); puti(entry,4,i==1 ? 235 : -1); putp(entry,8,pad_action[i]);
        pad_origin[i][0]=translated ? key[i] : 420;
        putp(pad_action[i],0,pad_origin[i]);
        putp(pad_action[i],8,(BYTE *)pad_origin[i]+(code[i]==WALK_ACTION && !walk ? 0 : 4));
    }
    strcpy((char *)pad_action[3]+0x3c,"6a81abee-fb02-11e9-ab6c-6c2b59c965b6");
}

static void pad_feed(unsigned buttons, ULONGLONG at)
{
    memset(pad_sample,0,sizeof pad_sample);
    for (int b=0;b<PAD_BUTTONS;++b) if (buttons&B(b)) pad_sample[0x20+b]=255;
    filter_pad(pad_sample,at);
}

/* light, heavy, aim, walk, wheel, technique */
static void steam_feed(const char *down, ULONGLONG at)
{
    static const int code[]={233,234,215,WALK_ACTION,251,216};
    memset(pad_sample,0,sizeof pad_sample);
    for (int i=0;i<6;++i) if (down[i]=='1') pad_sample[0x20+code[i]]=255;
    if (down[1]=='1') pad_sample[0x20+235]=255;
    filter_pad(pad_sample,at);
}

static void pad_names(void)
{
    PadBinding b=parse_pad("Auto"); assert(b.automatic && !b.count);
    b=parse_pad("unbound"); assert(!b.automatic && !b.count && !strcmp(b.label,"Unbound"));
    b=parse_pad(" rb + RT "); assert(b.count==2 && b.button[0]==PAD_RB && b.button[1]==PAD_RT && !strcmp(b.label,"rb+RT"));
    b=parse_pad("L4"); assert(b.count==1 && b.button[0]==BACK_BUTTON);
    b=parse_pad("LB+RB+West"); assert(b.count==3 && b.button[2]==PAD_WEST);
    b=parse_pad("RB+RB"); assert(b.count==1);
    b=parse_pad("RightStick"); assert(b.count==1 && b.button[0]==PAD_RSTICK);
    static const char *const bad[]={"","RB+","+RB","RB+Unbound","Triangel","LB+RB+LT+RT",
        "RightStick+RightStick+RightStick+RightStick+RightStick+RightStick+RightStick"};
    for (size_t i=0;i<ARRAYSIZE(bad);++i) assert(parse_pad(bad[i]).automatic);
}

static void pad_combinations(void)
{
    /* Real presses on the test pad landed 0 to 20 ms apart. */
    for (int gap=0;gap<=80;gap+=10) for (int order=0;order<2;++order) {
        pad_reset("Auto",false);
        ULONGLONG t=1000;
        pad_feed(0,t);
        unsigned lead=order ? B(PAD_RT) : B(PAD_RB);
        if (gap) {
            pad_feed(lead,t+=5);
            assert(pad_sample[0x20+(order ? PAD_RT : PAD_RB)]==255 && !take_pad(t).press);
        }
        pad_feed(B(PAD_RB)|B(PAD_RT)|B(PAD_WEST),t+=gap);
        assert(!pad_sample[0x20+PAD_RB] && !pad_sample[0x20+PAD_RT] && pad_sample[0x20+PAD_WEST]==255);
        PadPress p=take_pad(t);
        assert(p.held && p.press && p.combo && !p.back && !p.gap);
        assert(!take_pad(t).press && take_pad(t).held);
        /* Letting go of one ends the hold. The other stays hidden. */
        pad_feed(B(PAD_RT),t+=300);
        assert(!take_pad(t).held && !pad_sample[0x20+PAD_RT]);
        pad_feed(B(PAD_RT)|B(PAD_RB),t+=300);
        p=take_pad(t); assert(p.held && p.press && !pad_sample[0x20+PAD_RB]);
        pad_feed(0,t+=10); pad_feed(B(PAD_RT),t+=10);
        assert(pad_sample[0x20+PAD_RT]==255 && !take_pad(t).held);
    }
    /* A light attack into a heavy one keeps both attacks. */
    pad_reset("Auto",false);
    pad_feed(B(PAD_RB),1000); pad_feed(B(PAD_RB)|B(PAD_RT),1100);
    assert(pad_sample[0x20+PAD_RB]==255 && pad_sample[0x20+PAD_RT]==255);
    PadPress p=take_pad(1100); assert(!p.press && !p.held && p.gap==100 && !take_pad(1100).gap);
    pad_feed(B(PAD_RT),1110); pad_feed(B(PAD_RB)|B(PAD_RT),1120);
    assert(!take_pad(1120).press && pad_sample[0x20+PAD_RB]==255);
    pad_feed(0,1130); pad_feed(B(PAD_RB)|B(PAD_RT),1140); assert(take_pad(1140).press);
    /* Aiming, the weapon wheel and anything but combat on foot. */
    static const unsigned blockers[]={B(PAD_LT),B(PAD_LB)};
    for (int i=0;i<3;++i) {
        pad_reset("Auto",false);
        if (i==2) pad_gate=1000;
        pad_feed(B(PAD_RB)|B(PAD_RT)|(i<2 ? blockers[i] : 0),1000);
        assert(pad_sample[0x20+PAD_RB]==255 && pad_sample[0x20+PAD_RT]==255 && !take_pad(1000).press);
    }
    /* The trigger is analogue. A resting finger is not a press. */
    pad_reset("Auto",false);
    memset(pad_sample,0,sizeof pad_sample); pad_sample[0x20+PAD_RB]=255; pad_sample[0x20+PAD_RT]=40;
    filter_pad(pad_sample,1000); assert(!take_pad(1000).press && pad_sample[0x20+PAD_RT]==40);
    /* Three buttons, and a combination that includes the aim trigger. */
    pad_reset("LB+LT+RB",false);
    pad_feed(B(PAD_LB)|B(PAD_LT)|B(PAD_RB),1000); assert(take_pad(1000).press);
    /* A single button passes through off foot and is taken in combat. */
    pad_reset("RightStick",false); pad_gate=0;
    pad_feed(B(PAD_RSTICK),1000); assert(!take_pad(1000).press && pad_sample[0x20+PAD_RSTICK]==255);
    pad_gate=~0ull; pad_feed(B(PAD_RSTICK),1010); assert(!take_pad(1010).press);
    pad_feed(0,1020); pad_feed(B(PAD_RSTICK),1030);
    p=take_pad(1030); assert(p.press && !p.combo && !pad_sample[0x20+PAD_RSTICK]);
    pad_reset("Unbound",false);
    pad_feed(~0u,1000); p=take_pad(1000); assert(!p.press && !p.held && pad_sample[0x20+PAD_RB]==255);
    /* A pause drops the hold and an old press. */
    pad_reset("Auto",false);
    pad_feed(B(PAD_RB)|B(PAD_RT),1000); assert(!take_pad(1101).press);
    assert(take_pad(1200).held && !take_pad(1251).held);
}

static void steam_pads(void)
{
    /* No back button assigned, so RB+RT through the game's own actions. */
    pad_reset("Auto",true); steam_rows(false,true);
    ULONGLONG t=1000;
    for (int i=0;i<8;++i) steam_feed("000000",t+=PAD_POLL_MS);
    steam_feed("110001",t+=10);
    PadPress p=take_pad(t); assert(p.press && p.combo && !p.back);
    assert(!pad_sample[0x20+233] && !pad_sample[0x20+234] && !pad_sample[0x20+235] && !pad_sample[0x20+216]);
    steam_feed("000000",t+=10); steam_feed("111001",t+=10);
    assert(!take_pad(t).press && pad_sample[0x20+233]==255 && pad_sample[0x20+216]==255);
    /* Assign Walk while playing. It takes over, is always hidden, needs no
       context, and ordinary attacks are left alone. */
    steam_feed("000000",t+=10); steam_rows(true,true);
    for (int i=0;i<3;++i) steam_feed("000000",t+=PAD_POLL_MS);
    pad_gate=0; steam_feed("000100",t+=10);
    p=take_pad(t); assert(p.press && p.held && p.back && !p.combo && !pad_sample[0x20+WALK_ACTION]);
    pad_gate=~0ull; steam_feed("110000",t+=10);
    p=take_pad(t); assert(!p.press && !p.held && pad_sample[0x20+233]==255 && pad_sample[0x20+234]==255);
    /* One empty read while the game rebuilds its lists changes nothing. */
    steam_feed("000100",t+=10); steam_rows(false,true); steam_feed("000100",t+=PAD_POLL_MS);
    assert(take_pad(t).held);
    steam_rows(true,true); steam_feed("000100",t+=PAD_POLL_MS); assert(take_pad(t).held);
    /* Unassigned for a second, so the combination returns. */
    steam_rows(false,true);
    for (int i=0;i<8;++i) steam_feed("000000",t+=PAD_POLL_MS);
    steam_feed("110000",t+=10); assert(take_pad(t).press);
    /* The name decides which row is Walk, not its number alone. */
    pad_reset("Auto",true); steam_rows(true,true); pad_action[3][0x3c]='7';
    for (int i=0;i<4;++i) steam_feed("000000",t+=PAD_POLL_MS);
    steam_feed("000100",t+=10); assert(!take_pad(t).press && pad_sample[0x20+WALK_ACTION]==255);
    /* A pad Steam cannot translate falls back to the melee actions. */
    pad_reset("RB+RT",true); steam_rows(false,false);
    for (int i=0;i<4;++i) steam_feed("000000",t+=PAD_POLL_MS);
    steam_feed("110000",t+=10); assert(take_pad(t).press && !pad_sample[0x20+233]);
    steam_feed("000000",t+=10); steam_feed("111000",t+=10); assert(!take_pad(t).press);
    /* BackButton never borrows ordinary buttons. */
    pad_reset("BackButton",true); steam_rows(false,true);
    for (int i=0;i<4;++i) steam_feed("000000",t+=PAD_POLL_MS);
    steam_feed("110000",t+=10); assert(!take_pad(t).press && pad_sample[0x20+233]==255);
    /* A damaged count, list or missing manager is ignored safely. */
    pad_reset("Auto",true); puti(game,0x89772f0,5000); steam_feed("110100",t+=10); assert(!pad.rows);
    steam_rows(true,true); putp(pad_action[3],8,NULL); putp(pad_action[0],8,(BYTE *)pad_origin[0]+4000);
    for (int i=0;i<4;++i) steam_feed("000000",t+=PAD_POLL_MS);
    assert(!pad.back);
    putp(game,0x2343800,NULL); steam_feed("000000",t+=PAD_POLL_MS); assert(!pad.steam);
}

static void pad_original(void *unused, int index, BYTE *sample)
{
    (void)unused; (void)index;
    sample[0x20+PAD_RB]=sample[0x20+PAD_RT]=255;
}

static void pad_tick(double time, unsigned buttons)
{
    pad_feed(buttons,GetTickCount64());
    press_at(time,false);
}

static void pad_parries(void)
{
    const unsigned both=B(PAD_RB)|B(PAD_RT);
    memset(down+0x58,0,0x38); stagger[0x50]=0; mover[0x151]=1; rolling=charging=attacking=false;
    putd(dodge,0x80,-DBL_MAX); putd(melee,0x1c0,-DBL_MAX); puti(melee,0x1c8,0);
    puti(action,0,0); focus_ok=true; human=false;
    putp(shield_component,0x48,actor); putf(shield_component,0x50,100); putf(row,0x60,20);
    pad_reset("Auto",false); pad_gate=0;
    /* The first tick opens the context. The press then arms the guard. */
    pad_tick(900,0); pad_tick(900.02,both);
    assert(guard.armed && guard.combo && guard.pressed==900.02 && pad_gate>GetTickCount64());
    pad_tick(900.04,both); assert(guard.armed && guard.pressed==900.02);
    rumble_event=0;
    assert(contact_at(900.05,foe,actor,robot)==-1 && guard.deflected);
    assert(rumble_event && (rumble_event&3)==RUMBLE_PARRY);
    pad_tick(900.06,0);
    /* Hold for a paid block, then a break. One pulse each. */
    cfg.hold_guard=true;
    pad_tick(903,0); pad_tick(903.02,both); pad_tick(903.3,both); pad_tick(903.5,both);
    assert(guard.braced && guard.held);
    rumble_event=0; assert(contact_at(903.52,foe,actor,robot)==-1);
    assert((rumble_event&3)==RUMBLE_BLOCK && rumble_event);
    putf(shield_component,0x50,1); pad_tick(903.7,both); pad_tick(903.9,both); pad_tick(904.1,both);
    rumble_event=0; assert(fabsf(contact_at(904.12,foe,actor,robot)-15.3f)<.001f);
    assert((rumble_event&3)==RUMBLE_BREAK && !defending(&guard));
    putf(shield_component,0x50,100); pad_tick(904.2,0);
    cfg.hold_guard=false;
    /* The light attack began a frame before the trigger joined in. It is
       cut on the press, even when a parry may not interrupt swings. */
    for (int allowed=0;allowed<2;++allowed) {
        double t=910+allowed*5;
        cfg.interrupt=allowed;
        pad_tick(t,0); pad_tick(t+.016,B(PAD_RB));
        attacking=true; putd(melee,0x1c0,t+.017);
        int before=interrupts;
        pad_tick(t+.033,both); assert(guard.armed && interrupts==before+1);
        attacking=false; pad_tick(t+.05,both); assert(guard.armed && interrupts==before+1);
        /* An older swing still follows the InterruptSwing setting. */
        pad_tick(t+2,0); attacking=true; putd(melee,0x1c0,t+1.5); before=interrupts;
        pad_tick(t+2.02,both); assert(guard.armed && interrupts==before+allowed);
        attacking=false; pad_tick(t+2.5,0);
    }
    cfg.interrupt=true;
    /* The swing starts just after the press. It is cut once, and the
       guard stays up. A later attack still lowers it. */
    pad_tick(920,0); pad_tick(920.02,both); assert(guard.armed);
    int before=interrupts;
    putd(melee,0x1c0,920.05); pad_tick(920.053,both); assert(guard.armed && interrupts==before);
    attacking=true; pad_tick(920.07,both);
    assert(guard.armed && interrupts==before+1 && guard.attack==920.05);
    pad_tick(920.09,both); assert(guard.armed && interrupts==before+1);
    putd(melee,0x1c0,920.25); pad_tick(920.26,both);
    assert(!guard.armed && interrupts==before+1);
    attacking=false; pad_tick(921,0);
    /* The keyboard has no leaked button, so its rule is unchanged. */
    press_at(923,false); press_at(923.02,true); assert(guard.armed && !guard.combo);
    putd(melee,0x1c0,923.05); press_at(923.06,true); assert(!guard.armed); press_at(923.1,false);
    /* The trigger came first and began a heavy charge. */
    putd(melee,0x1c0,-DBL_MAX); Object held_clip=ptr(melee,0x250);
    pad_tick(926,0); pad_tick(926.01,B(PAD_RT));
    putp(melee,0x250,NULL); puti(melee,0x1c8,2); charging=true; before=interrupts;
    pad_tick(926.03,both); assert(guard.armed && interrupts==before+1);
    charging=false; putp(melee,0x250,held_clip); puti(melee,0x1c8,0); pad_tick(927,0);
    /* No context while the controls are inactive. */
    puti(action,0,-1); pad_tick(930,0); assert(!pad_gate); pad_tick(930.02,both);
    assert(!guard.armed && pad_sample[0x20+PAD_RB]==255);
    puti(action,0,0); pad_tick(930.1,0); pad_tick(931,0);
    /* The hook filters only the player's pad. */
    read_pad=pad_original;
    memset(pad_sample,0,sizeof pad_sample);
    on_read_pad(NULL,1,pad_sample); assert(pad_sample[0x20+PAD_RB]==255);
    on_read_pad(NULL,0,pad_sample); assert(!pad_sample[0x20+PAD_RB] && !pad_sample[0x20+PAD_RT]);
    pad_tick(932,0);
}

static void stock_mixer(Object system, int index, Object device, Object at, void *mix)
{
    (void)index; (void)at; assert(mix==mixer+1);
    ++mixed;
    if (system[0] && device) { rumble_entries[0x18+8]=30; rumble_entries[0x18+9]=200; }
}
static void *find_rumble(Object map, RumbleSlot *out, Object *key)
{
    assert(map==mixer+0x20);
    *out=(RumbleSlot){map,*key==(Object)pad_manager ? 1 : 2};
    return out;
}

static void pad_rumble(void)
{
    mix_rumble=stock_mixer; rumble_slot=find_rumble;
    mixer[0]=1; putp(mixer,0x20,rumble_entries); puti(mixer,0x2c,2); putp(mixer,0x38,volumes);
    puti(rumble_entries,0x18+0x10,1); putf(volumes,0x10,1); putf(volumes,0x14,.5f);
    putp(game,0x897a570,mixer);
    BYTE *low=rumble_entries+0x18+8, *high=low+1;
#define MIX(device) on_rumble(mixer,0,(device),NULL,mixer+1)
    ULONGLONG t=GetTickCount64();
    pad.sampled=t; cfg.rumble=1; rumble_event=0;
    MIX(pad_manager); assert(*low==30 && *high==200);
    /* Raised to the pulse, never lowered, and scaled by the game's setting. */
    rumble(RUMBLE_PARRY); MIX(pad_manager); assert(*low>150 && *low<=217 && *high==200);
    putf(volumes,0x10,0); putf(volumes,0x14,0); MIX(pad_manager); assert(*low==30 && *high==200);
    putf(volumes,0x10,1); putf(volumes,0x14,1);
    /* A block never softens it. A break replaces it. */
    ULONGLONG parry=rumble_event; rumble(RUMBLE_BLOCK); assert(rumble_event==parry);
    rumble(RUMBLE_BREAK); assert((rumble_event&3)==RUMBLE_BREAK);
    /* Paused, an unknown pad, no pad, and another player. */
    mixer[0]=0; *low=0; MIX(pad_manager); assert(!*low); mixer[0]=1;
    MIX(NULL); MIX(volumes); assert(*low==30);
    on_rumble(mixer,1,pad_manager,NULL,mixer+1); assert(*low==30);
    puti(rumble_entries,0x18+0x10,0); MIX(pad_manager); assert(*low==30); puti(rumble_entries,0x18+0x10,1);
    assert(TryAcquireSRWLockExclusive((SRWLOCK *)(mixer+8))); ReleaseSRWLockExclusive((SRWLOCK *)(mixer+8));
    /* Fades out and ends. */
    float a,b,c,d;
    for (int kind=0;kind<3;++kind) {
        rumble_event=5000<<2|kind;
        assert(rumble_level(5000,&a,&b) && a==rumbles[kind].low && b==rumbles[kind].high);
        assert(rumble_level(5000+rumbles[kind].ms/2,&c,&d) && c<a && d<b && c>0);
        assert(!rumble_level(5000+rumbles[kind].ms,&c,&d) && !rumble_level(4999,&c,&d));
    }
    /* Off, and silent for a player using the keyboard. */
    rumble_event=0; cfg.rumble=0; rumble(RUMBLE_PARRY); assert(!rumble_event);
    cfg.rumble=1; pad.sampled=0; rumble(RUMBLE_PARRY); assert(!rumble_event);
    pad.sampled=1; rumble(RUMBLE_PARRY); assert(!rumble_event);
    assert(mixed>0);
#undef MIX
}

static void pad_tests(void)
{
    Settings saved=cfg;
    cfg.diagnostics=cfg.breather=false; cfg.hit_pause=0; cfg.hold_guard=false;
    pad_names();
    pad_combinations();
    steam_pads();
    pad_parries();
    pad_rumble();
    pad_reset("Unbound",false); pad_gate=0; rumble_event=0; putp(game,0x897a570,NULL);
    cfg=saved;
    puts("Controller names, combinations, Steam actions, leaked attacks and vibration passed.");
}
#undef B
