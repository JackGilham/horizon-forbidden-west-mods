#pragma once

/* The game samples the player's pad at 1c6f30. A Steam Input pad fills one
   code per game action there, any other pad fills codes 0 to 15. Read the
   parry button from that sample, then clear it so the game never sees it. */
static void (*read_pad)(void *, int, BYTE *);
static int (*pad_type)(Object, int);

enum { STEAM_PAD=3, FIRST_ACTION=211, WALK_ACTION=253, LAST_ACTION=293, ACTION_ROWS=96,
       PAD_PRESSED=64, PAD_POLL_MS=250, PAD_STALE_MS=250, PAD_PRESS_MS=100, PAD_GATE_MS=200 };
#define ANY_ORIGIN 0x80000000u

/* Steam's button origins in the numbering 44030 converts them to. */
static const short pad_keys[PAD_BUTTONS]={403,402,400,401,413,411,410,412,408,600,409,601,406,407,404,405};
/* Aim, weapon wheel, light and heavy melee. Used only while no action
   reports that button, for example on a pad Steam cannot translate. */
static const short stock_action[PAD_BUTTONS]={[PAD_LB]=251,[PAD_LT]=215,[PAD_RB]=233,[PAD_RT]=234};

static struct {
    /* Every action row, refreshed a few times a second. */
    struct { int code, second; unsigned buttons, seen; int empty; } row[ACTION_ROWS];
    int rows;
    unsigned mapped;
    bool steam, back;
    ULONGLONG polled, sampled;
    /* Latched buttons stay hidden from the game until all are released.
       Barred ones keep their normal action until all are released. */
    const PadBinding *used;
    ULONGLONG since[3], pressed;
    bool was[3], latched, barred, held, pending;
    int gap;
} pad;
static SRWLOCK pad_lock=SRWLOCK_INIT;
/* Wall clock until which the player is known to be fighting on foot. */
static _Atomic ULONGLONG pad_gate;

typedef struct { bool held, press, combo, back; int gap; } PadPress;

static unsigned action_origins(Object action)
{
    Object first=ptr(action,0), end=ptr(action,8);
    size_t size=(size_t)(end-first);
    if (!first || end<=first || size>64 || size%4) return 0;
    unsigned mask=ANY_ORIGIN;
    for (size_t at=0;at<size;at+=4)
        for (int b=0;b<PAD_BUTTONS;++b) if (integer(first,at)==pad_keys[b]) mask|=1u<<b;
    return mask;
}

/* The game rebuilds each origin list every frame. Adopt a list only after
   two equal reads, and an empty one only after a second. */
static void poll_actions(ULONGLONG now)
{
    static const char walk[]="6a81abee-fb02-11e9-ab6c-6c2b59c965b6";
    pad.polled=now;
    Object manager=ptr(game,0x2343800);
    int count=integer(game,0x89772f0);
    pad.steam=manager && pad_type(manager,0)==STEAM_PAD && count>0 && count<=ACTION_ROWS;
    pad.rows=pad.steam ? count : 0;
    pad.mapped=0;
    pad.back=false;
    for (int i=0;i<pad.rows;++i) {
        Object entry=game+0x89797d0+0x18*i, action=ptr(entry,8);
        int code=integer(entry,0), second=integer(entry,4);
        bool known=action && code>=FIRST_ACTION && code<=LAST_ACTION;
        unsigned seen=known ? action_origins(action) : 0;
        pad.row[i].code=known ? code : -1;
        pad.row[i].second=known && second>=FIRST_ACTION && second<=LAST_ACTION ? second : -1;
        if (seen!=pad.row[i].seen) pad.row[i].empty=0;
        else if (seen || ++pad.row[i].empty>=4) pad.row[i].buttons=seen;
        pad.row[i].seen=seen;
        pad.mapped|=pad.row[i].buttons;
        if (code==WALK_ACTION && pad.row[i].buttons && !memcmp(action+0x3c,walk,sizeof walk)) pad.back=true;
    }
}

static bool row_uses(int i, int button)
{
    if (pad.row[i].code<0) return false;
    if (button==BACK_BUTTON) return pad.back && pad.row[i].code==WALK_ACTION;
    if (pad.mapped>>button&1) return pad.row[i].buttons>>button&1;
    return stock_action[button] && pad.row[i].code==stock_action[button];
}

static bool pad_down(const BYTE *sample, int button)
{
    if (button<PAD_BUTTONS && sample[0x20+button]>=PAD_PRESSED) return true;
    for (int i=0;i<pad.rows;++i)
        if (row_uses(i,button) && sample[0x20+pad.row[i].code]>=PAD_PRESSED) return true;
    return false;
}

static void pad_hide(BYTE *sample, int button)
{
    if (button<PAD_BUTTONS) sample[0x20+button]=0;
    for (int i=0;i<pad.rows;++i) {
        if (!row_uses(i,button)) continue;
        sample[0x20+pad.row[i].code]=0;
        if (pad.row[i].second>=0) sample[0x20+pad.row[i].second]=0;
    }
}

static bool pad_uses(const PadBinding *b, int button)
{
    for (int i=0;i<b->count;++i) if (b->button[i]==button) return true;
    return false;
}

static void filter_pad(BYTE *sample, ULONGLONG now)
{
    AcquireSRWLockExclusive(&pad_lock);
    if (!pad.polled || now-pad.polled>=PAD_POLL_MS) poll_actions(now);
    pad.sampled=now;
    const PadBinding *b=!cfg.pad.automatic ? &cfg.pad : pad.back ? &pad_back : &pad_combo;
    bool down[3]={0}, all=b->count>0, any=false;
    for (int i=0;i<b->count;++i) {
        down[i]=pad_down(sample,b->button[i]);
        all&=down[i];
        any|=down[i];
    }
    if (b!=pad.used) {
        /* A button already down when the binding changes is not a press. */
        pad.used=b;
        pad.latched=false;
        pad.barred=any;
        memset(pad.was,0,sizeof pad.was);
    }
    ULONGLONG first=now;
    for (int i=0;i<b->count;++i) {
        if (down[i] && !pad.was[i]) pad.since[i]=now;
        if (down[i]) first=min(first,pad.since[i]);
        pad.was[i]=down[i];
    }
    if (!any) pad.latched=pad.barred=false;
    else if (!pad.latched && !pad.barred) {
        /* A back button has no other use, so it needs no context. The rest
           only count in combat on foot, away from aiming and the wheel. */
        bool shared=b->count>1 || b->button[0]!=BACK_BUTTON;
        bool busy=shared && (now>=atomic_load_explicit(&pad_gate,memory_order_relaxed) ||
            (!pad_uses(b,PAD_LT) && pad_down(sample,PAD_LT)) || (!pad_uses(b,PAD_LB) && pad_down(sample,PAD_LB)));
        bool late=now-first>(ULONGLONG)(cfg.combo_window*1000+.5f);
        if (all && !busy && !late) pad.latched=true;
        else if (all || late || busy) {
            pad.barred=true;
            if (all && !busy) pad.gap=(int)min(now-first,9999);
        }
    }
    bool held=pad.latched && all;
    if (held && !pad.held) {
        pad.pending=true;
        pad.pressed=now;
    }
    pad.held=held;
    for (int i=0;i<b->count;++i)
        if (pad.latched || b->button[i]==BACK_BUTTON) pad_hide(sample,b->button[i]);
    ReleaseSRWLockExclusive(&pad_lock);
}

static void on_read_pad(void *unused, int index, BYTE *sample)
{
    read_pad(unused,index,sample);
    if (!index && sample) filter_pad(sample,GetTickCount64());
}

/* Collect a press once. One left over from a pause or menu expires. */
static PadPress take_pad(ULONGLONG now)
{
    AcquireSRWLockExclusive(&pad_lock);
    PadPress out={.held=pad.held && now-pad.sampled<=PAD_STALE_MS,
                  .press=pad.pending && now-pad.pressed<=PAD_PRESS_MS,
                  .combo=pad.used && pad.used->count>1,.gap=pad.gap};
    out.back=pad.used && pad_uses(pad.used,BACK_BUTTON);
    pad.pending=false;
    pad.gap=0;
    ReleaseSRWLockExclusive(&pad_lock);
    return out;
}

static bool pad_in_use(ULONGLONG now)
{
    AcquireSRWLockShared(&pad_lock);
    bool active=pad.sampled && now-pad.sampled<=PAD_STALE_MS;
    ReleaseSRWLockShared(&pad_lock);
    return active;
}
