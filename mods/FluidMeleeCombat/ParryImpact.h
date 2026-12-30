#pragma once

/* What a timed parry does outside Aloy's own pose: a short freeze, valor on
   the HUD and a stagger that the attacker can actually show. The camera kick
   lives with the other borrowed assets in ParryEffects.h. */

/* The game's own slow motion list. 0xd95ac0 blends every entry on real time
   and gives the lowest scale to the whole world, so this can never speed up
   or cancel slow motion from focus, the wheel or a skill. Both calls lock the
   list themselves. A thread pool timer ends the freeze, so a menu, a death or
   a world change cannot leave it running. */
static struct {
    int (*begin)(Object,float,float,float,float);
    void (*end)(Object,int *,float,float);
    PTP_TIMER timer;
    SRWLOCK lock;
    Object list;
    int handle;
} freeze={.lock=SRWLOCK_INIT,.handle=-1};

static Object time_scales(void)
{
    return ptr(ptr(game,0x8983150),0x590);
}

static void end_freeze(float ease)
{
    AcquireSRWLockExclusive(&freeze.lock);
    if (freeze.handle!=-1 && freeze.list && freeze.list==time_scales())
        freeze.end(freeze.list,&freeze.handle,ease,ease);
    freeze.handle=-1;
    ReleaseSRWLockExclusive(&freeze.lock);
}

static void CALLBACK freeze_over(PTP_CALLBACK_INSTANCE instance, void *context, PTP_TIMER timer)
{
    (void)instance; (void)context; (void)timer;
    end_freeze(.08f);
}

/* Leave 70 ms to reach the freeze, so the flash and the first of the
   recoil are on screen before it holds. The camera keeps moving. */
static bool hit_stop(void)
{
    Object list=time_scales();
    if (!list || !freeze.timer) return false;
    ULARGE_INTEGER due={.QuadPart=(ULONGLONG)-(LONGLONG)(cfg.hit_stop*1e7f)};
    FILETIME at={due.LowPart,due.HighPart};
    AcquireSRWLockExclusive(&freeze.lock);
    if (freeze.handle==-1 || freeze.list!=list) {
        freeze.list=list;
        freeze.handle=freeze.begin(list,.06f,1,.07f,.07f);
    }
    SetThreadpoolTimer(freeze.timer,&at,0,0);
    ReleaseSRWLockExclusive(&freeze.lock);
    return true;
}

static void stop_freezing(void)
{
    if (!freeze.timer) return;
    SetThreadpoolTimer(freeze.timer,NULL,0,0);
    WaitForThreadpoolTimerCallbacks(freeze.timer,TRUE);
    end_freeze(0);
}

/* CombatRewardsComponent adds points, fills the valor gauge and posts the
   HUD line from one message. Its table maps a reward to its settings, and it
   scales the points by EnemySize from the enemy's UUID alone. Lend it private
   settings for the length of the call. The shared resource never changes. */
enum { REWARD_BYTES=0x48, REWARD_ENTRY=0x20 };
static void (*grant_reward)(Object,Object);
static _Alignas(16) BYTE valor_reward[REWARD_BYTES], valor_label[0x40], valor_source[0x40];

typedef enum { VALOR_LATER, VALOR_NONE, VALOR_ADDED } ValorResult;
static ValorResult award_valor(Object actor, const Id *enemy)
{
    CRITICAL_SECTION *access=(void *)(actor+0x298);
    if (!TryEnterCriticalSection(access)) return VALOR_LATER;
    ValorResult result=VALOR_NONE;
    Object rewards=find(actor,0x21b5020), settings=ptr(rewards,0x30), table=ptr(rewards,0xe0);
    int slots=table ? integer(rewards,0xec) : 0;
    if (ptr(rewards,0)==game+0x19373e0 && ptr(rewards,0x48)==actor && settings && slots>0 && slots<=4096) {
        Object entry=NULL;
        for (int i=0;i<slots && !entry;++i) {
            Object at=table+i*REWARD_ENTRY;
            if (integer(at,0x18) && !memcmp(at,settings+0xc0,sizeof(Id))) entry=at;
        }
        Object stock=ptr(entry,0x10), label=game+0x188ae20, text=(Object)cfg.valor_text, lent=valor_reward;
        if (stock && ptr(stock,0)==game+0x19372e8) {
            /* The HUD keeps a reference to these for as long as it shows them. */
            const int shared=0x40000000;
            uint16_t length=(uint16_t)strlen(cfg.valor_text);
            memcpy(valor_label,&label,8);
            memcpy(valor_label+0x18,&shared,4);
            memcpy(valor_label+0x20,&text,8);
            memcpy(valor_label+0x28,&length,2);
            memcpy(valor_reward,stock,sizeof valor_reward);
            memcpy(valor_reward+0x18,&shared,4);
            for (int i=0;i<3;++i) memcpy(valor_reward+0x20+4*i,&cfg.valor,4);
            memset(valor_reward+0x30,0,8);
            label=valor_label;
            memcpy(valor_reward+0x40,&label,8);
            memcpy(valor_source+8,enemy,sizeof *enemy);
            _Alignas(16) BYTE message[0x60]={0};
            Object source=valor_source+0x20;
            memcpy(message+0x10,&source,8);
            memcpy(message+0x38,settings+0xc0,sizeof(Id));
            float before=number(rewards,0x80);
            int level=integer(rewards,0x74);
            memcpy(entry+0x10,&lent,8);
            grant_reward(rewards,message);
            memcpy(entry+0x10,&stock,8);
            if (number(rewards,0x80)!=before || integer(rewards,0x74)!=level) result=VALOR_ADDED;
        }
    }
    LeaveCriticalSection(access);
    return result;
}

/* The staggers a player can see are bound to body parts such as the head and
   the legs. The machine's default part only has a flinch and a ten second
   knockdown. Find a part whose own reaction answers this damage type, and
   hit it just hard enough for that one and no harder. */
static struct {
    void (*refresh)(Object);
    int (*locate)(Object,const Id *);
    Object (*series)(Object,const Id *);
    bool (*answers)(Object,Object);
} recoil;

static int recoil_part(Object enemy, Object type, float *severity)
{
    CRITICAL_SECTION *access=(void *)(enemy+0x298);
    if (!TryEnterCriticalSection(access)) return -1;
    int best=-1;
    float longest=0, limit=0;
    Object reactions=find(enemy,0x21c2750);
    bool known=ptr(reactions,0)==game+0x1944540 && ptr(reactions,0x48)==enemy;
    /* As every native reader does, 10a06f8 for one, after a part breaks off. */
    if (known && reactions[0x1d8]) recoil.refresh(reactions);
    Object parts=ptr(reactions,0x130), table=ptr(reactions,0xe0);
    int count=known && parts && table ? integer(reactions,0x128) : 0;
    if (count<0 || count>1024) count=0;
    for (int part=0;part<count;++part) {
        Object location=ptr(parts,part*8);
        Id key;
        if (!location) continue;
        memcpy(&key,location+8,sizeof key);
        int slot=recoil.locate(reactions+0xe0,&key);
        if (slot<0 || slot>=integer(reactions,0xec)) continue;
        Object entry=table+(size_t)slot*0x28, list=ptr(entry,0x18);
        int length=integer(entry,0x20) && list ? integer(entry,0x10) : 0;
        for (int i=0;i<length && length<=256;++i) {
            memcpy(&key,list+i*sizeof key,sizeof key);
            Object series=recoil.series(reactions,&key), rules=ptr(series,0x170), steps=ptr(rules,0x78);
            if (!steps || ptr(rules,0)!=game+0x19447f0 || rules[0xb0]) continue;
            int choices=integer(rules,0x70);
            for (int j=0;j<choices && choices<=64;++j) {
                Object step=ptr(steps,j*8);
                if (ptr(step,0)!=game+0x1945460 || step[0x28] || integer(step,0x44)<10) continue;
                float need=number(step,0x2c), length_s=number(step,0x48);
                if (!(need>1 && need<=150 && length_s>=.4f && length_s<=4 && length_s>longest)) continue;
                if (!recoil.answers(series,type)) break;
                best=part;
                longest=length_s;
                limit=need;
            }
        }
    }
    LeaveCriticalSection(access);
    /* Their limits are 75 on most machines and 50 on small ones, with the
       knockdowns from 99 and 74. The default setting lands in between. */
    if (best>=0) *severity=1.25f*limit*cfg.severity/75;
    return best;
}
