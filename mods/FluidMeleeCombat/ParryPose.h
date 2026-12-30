#pragma once

/* Sample ordinary NSA transforms like task 817f00. No animation graph
   inputs, combat rewards, trajectories, stagger, IK or event tracks. */
typedef struct { uint32_t size, alignment; } PoseFormat;
typedef struct { Object data; PoseFormat format; } PoseStorage;
static PoseFormat *(*pose_format)(PoseFormat *,unsigned);
static Object (*make_buffer)(PoseStorage *,const PoseFormat *,unsigned);
static void (*sample_pose)(Object,float,Object,Object,Object,Object);

/* Both player rig variants have 83 channels. Channel zero is the world
   transform. The other 82 match the skeleton, in order. */
static bool guard_skeleton(Object skeleton)
{
    static const Id skeleton_id=ID(c06f8e3524824069,bd54f2e0c139a306);
    static const Id arm_id=ID(0391fc4ff3d611e8,9c1f1866da149ee9);
    return resource(skeleton,0x187f510,&skeleton_id) && integer(skeleton,0x20)==82 &&
           ptr(skeleton,0x28) && !memcmp(ptr(skeleton,0x28)+39*0x20,&arm_id,sizeof arm_id);
}

static Object joint_rows(Object pose)
{
    Object layout=ptr(pose,0x10), stack=ptr(pose,0x38);
    if (!guard_skeleton(ptr(pose,8)) ||
        !layout || word_at(layout,0x10)!=82 || !integer(pose,0x20) || !stack ||
        ptr(stack,0x40)!=layout || !ptr(stack,0x10)) return NULL;
    int depth=integer(stack,0x1c), stride=integer(stack,0x20);
    if (depth<1 || depth>integer(stack,0x18) || depth>512 || stride<82*0x30 ||
        stride>65536 || integer(stack,0x24)<82*0x30) return NULL;
    return ptr(stack,0x10)+(size_t)(depth-1)*stride;
}

/* Player group 5537. The standing idle uses a larger NSA header than
   the attacks. Only the blast hold and loop have a linked transition. */
typedef enum { BEAM_RAISE, FRONT_BLOCK, BLAST_HOLD, BLAST_LOOP, SHIELD_IDLE, ORB_HOLD, POSE_COUNT } PoseClip;
typedef struct {
    unsigned node, parent;
    int id, header;
    float duration;
    enum Notice applied;
} PoseSource;
static const PoseSource pose_sources[POSE_COUNT]={
    [BEAM_RAISE] ={9647,9653,2853,0x670, .9009000f,GUARD_POSE},
    [FRONT_BLOCK]={7394,7393,2422,0x670,1.8018000f,BLOCK_POSE},
    [BLAST_HOLD] ={9650,9649,2855,0x670, .6006000f,BLAST_HOLD_POSE},
    [BLAST_LOOP] ={9651,9649,2856,0x670,3.3366666f,BLAST_LOOP_POSE},
    [SHIELD_IDLE]={2292,2290,1353,0x680,15.648967f,IDLE_POSE},
    [ORB_HOLD]   ={9648,9653,2854,0x670,1.1344666f,ORB_POSE}
};

static Object missing_source(PoseClip which, const char *stage)
{
    static volatile LONG reported[POSE_COUNT];
    if (cfg.diagnostics && !reported[which] && !InterlockedExchange(&reported[which],1)) {
        char text[160];
        snprintf(text,sizeof text,"%.3f  Skipped shield pose %u. Failed the %s check.\r\n",
                 game_seconds(),pose_sources[which].node,stage);
        write_mod_status(text,TRUE);
    }
    return NULL;
}

/* Reacquire everything per sample so reloads cannot leave stale assets. */
static Object pose_source(Object network, PoseClip which)
{
    const PoseSource *expected=pose_sources+which;
    Object def=ptr(network,0), active=ptr(network,0xb8);
    if (!def || integer(def,0xb0)!=10399 || !active) return missing_source(which,"animation network");
    unsigned set=word_at(active,0x10), index=expected->node;
    Object node=ptr(ptr(def,0xb8),index*8);
    if (set>=6 || !node || integer(node,0)!=104 || word_at(node,8)!=index ||
        word_at(node,0xa)!=expected->parent || word_at(node,0x1a)!=30 ||
        !ptr(node,0x48)) return missing_source(which,"player animation node");
    Object handle=ptr(node,0x48)+set*0x50+0x10;
    Object source=ptr(handle,0);
    if (integer(handle,8)!=0xa0 || !source || word_at(source,0xa)!=0x17 ||
        integer(source,0x74)!=expected->id || integer(source,0x78)!=0x13dc8f14)
        return missing_source(which,"clip ID and rig map");
    /* 87f080 replaces source+7c with a registry slot (1 for NSA here).
       Verify format 2 on the loaded clip and its actual decoder below. */
    Object clip=ptr(source,0x10), map=ptr(source,0x18);
    if (!clip || clip[4]!=2 || !clip[5] || ptr(clip,8)!=game+0x1e58a78 ||
        ptr(game,0x1e58a78)!=game+0x87f350) return missing_source(which,"loaded NSA decoder");
    /* The decoder indexes the sampled block at time * rate. Check
       the block's actual frame count as well as the header duration. */
    const float rate=29.97003f;
    int frames=1+(int)(expected->duration*rate+.5f);
    if (integer(clip,0x10)!=integer(source,0x68) ||
        integer(clip,0x10)!=expected->header || integer(clip,0x20)!=82 ||
        !(fabsf(number(clip,0x18)-expected->duration)<.00001f) ||
        !(fabsf(number(clip,0x1c)-rate)<.00001f) ||
        !ptr(clip,0x28) || !ptr(clip,0x30) || !ptr(clip,0x40) || !ptr(clip,0x48) ||
        !ptr(clip,0x88) || !ptr(clip,0x90) || !ptr(clip,0xa0) ||
        !ptr(clip,0xa8) || integer(ptr(clip,0xa8),0)!=frames)
        return missing_source(which,"clip data");
    if (!ptr(map,0x20) || !ptr(map,8) || integer(ptr(map,8),0)!=83 ||
        integer(ptr(map,8),4)!=3) return missing_source(which,"rig channels");
    Object remap=ptr(map,0x20), table=ptr(remap,8);
    if (!table || word_at(remap,6)!=82) return missing_source(which,"remap size");
    for (unsigned i=0;i<82;++i)
        if (word_at(table,i*2)!=i+1) return missing_source(which,"joint order");
    return source;
}

/* The frontal stagger's upper arm is roughly a quarter turn away from
   the blast guard. Let the spine and elbow absorb the hit while the
   shield keeps its support. Classic retains the original full blend. */
static const struct { BYTE joint; float strength, contact; } guard_mask[]={
    {5,.18f,1},{6,.32f,1},{7,.45f,1},{8,.38f,1},{9,.48f,.35f},{10,.48f,.35f},{11,.45f,.35f},
    {38,1,.30f},{39,1,.20f},{40,1,1},{41,1,.35f}
};
typedef struct { float q[4]; float weight; } GuardJoint;
typedef struct { GuardJoint joints[ARRAYSIZE(guard_mask)]; } GuardPose;
enum { LEFT_CLAVICLE=7, LEFT_UPPER, LEFT_ELBOW };
typedef struct {
    float drive, brace, recoil;
    float side, lift, compression;
    float native;
} GuardMotion;

static bool unit_rotation(const float *q)
{
    float norm=0;
    for (int i=0;i<4;++i) norm+=q[i]*q[i];
    return norm>.95f && norm<1.05f;
}

/* Interpolate along the short arc even when the two clips chose
   opposite signs for the same rotation. Both inputs are validated. */
static void mix_rotation(float *out, const float *a, const float *b, float t)
{
    float dot=0,norm=0;
    for (int i=0;i<4;++i) dot+=a[i]*b[i];
    for (int i=0;i<4;++i) {
        out[i]=a[i]*(1-t)+b[i]*(dot<0 ? -t : t);
        norm+=out[i]*out[i];
    }
    float scale=1/sqrtf(norm);
    for (int i=0;i<4;++i) out[i]*=scale;
}

/* Copy just the relevant channels so both clips can reuse the same
   decoder scratch space. A missing channel never pulls a limb to zero. */
static bool guard_channels(void *into, Object buffer)
{
    GuardPose *out=into;
    Object rotations=ptr(ptr(buffer,0x20),8), used=ptr(buffer,0x28);
    if (!rotations || !used || integer(used,0)!=83 || integer(used,4)!=3) return false;
    for (size_t i=0;i<ARRAYSIZE(guard_mask);++i) {
        unsigned j=guard_mask[i].joint, channel=j+1;
        GuardJoint *joint=out->joints+i;
        joint->weight=((uint32_t)integer(used,8+4*(channel/32)) & (0x80000000u>>(channel%32)))!=0;
        if (!joint->weight) {
            if (j==39 || j==40) return false;
            continue;
        }
        memcpy(joint->q,rotations+channel*16,sizeof joint->q);
        if (!unit_rotation(joint->q)) return false;
    }
    return true;
}

static void compose_rotation(float *out, const float *a, const float *b)
{
    float product[4];
    for (int i=0;i<3;++i) {
        int j=(i+1)%3, k=(i+2)%3;
        product[i]=a[3]*b[i]+b[3]*a[i]+a[j]*b[k]-a[k]*b[j];
    }
    product[3]=a[3]*b[3]-a[0]*b[0]-a[1]*b[1]-a[2]*b[2];
    memcpy(out,product,sizeof product);
}

/* The verified rig runs root -> ground -> hips -> spine 3..7 -> left
   clavicle 38. Its spine points up along local Y. Distribute the lean
   and left shoulder lead over three joints, keeping the pelvis free. */
static void drive_torso(GuardPose *result, GuardMotion action, float weight)
{
    if (!cfg.torso_drive) return;
    float amount=weight*cfg.torso_drive;
    float strength=amount*(.45f+.55f*action.drive-.32f*action.recoil)*(1-action.native);
    if (!strength && !action.side && !action.lift && !action.compression) return;
    /* Spread the turn across the spine. The left shoulder leads further
       across on the right. Give at the waist under a heavy impact. */
    float pitch=.0406884f*strength-amount*(.019f*action.lift+.048f*action.compression);
    float twist=-.0697369f*strength-amount*.0436f*action.side;
    float lean[]={pitch,twist,0,sqrtf(1-pitch*pitch-twist*twist)};
    for (unsigned i=0;i<3;++i) {
        GuardJoint *j=result->joints+i;
        if (j->weight) compose_rotation(j->q,j->q,lean);
    }
}

/* Each pair aims both segments, rather than just spinning the whole arm.
   Model-space shoulder->elbow and elbow->wrist directions at full reach:
     left  (-.92,.34,-.20), (-.05,.58,.81)
     right ( .42,.88,-.22), ( .84,.03,.54)
   Both use the same -Y bone axes and positive X hinge as the base pose.
   Pitch the arm before converting back through the animated clavicle. */
static void aim_guard_arm(float *upper, float *bend, GuardMotion action)
{
    static const float reach[2][4]={
        {.8006227f,.5239465f,-.1698044f,.2359021f},
        {.8659415f,-.2445586f,-.4362584f,.0038724f}
    };
    static const float hinge[2][4]={
        {.6777453f,0,0,.7352967f},{.6079671f,0,0,.7939622f}
    };
    if (action.side) {
        unsigned i=action.side>0;
        float side=fabsf(signed_unit(action.side));
        mix_rotation(upper,upper,reach[i],side);
        mix_rotation(bend,bend,hinge[i],side);
    }
    if (action.lift) {
        float half=.30543f*action.lift; /* 35 degrees at full height */
        float lift[]={sinf(half),0,0,cosf(half)};
        compose_rotation(upper,lift,upper);
    }
    if (action.compression) {
        float half=.17453f*action.compression;
        float absorb[]={sinf(half),0,0,cosf(half)};
        compose_rotation(bend,bend,absorb);
    }
}

/* Left arm bones extend down local -Y and the elbow flexes about X.
   Use model-space upper-arm targets so the guard stays forward while
   the native clip turns the chest. Keep the game's clavicle and wrist.
   The elbow opens outside the left shoulder before driving forward.
   Shoulder-to-elbow directions in model space (left is negative X):
   (-.83,.41,-.38), (-.58,.78,-.22), (-.74,.60,-.29). */
static bool drive_arm(Object rows, GuardPose *result, GuardMotion action, float weight)
{
    static const float shoulder[3][4]={
        {.8217343f,.4371245f,-.1720737f,.3225918f},
        {.9038308f,.2612891f,-.2728054f,.2009856f},
        {.8592813f,.3528817f,-.2507756f,.2724366f}
    };
    static const float flex[3][4]={
        {.7877196f,0,0,.6160339f},{.6662249f,0,0,.7457509f},{.9006942f,0,0,.4344536f}
    };
    GuardJoint *arm=result->joints+LEFT_UPPER, *elbow=result->joints+LEFT_ELBOW;
    /* Leave the authored arm intact on the raise, in the loop and on a
       central hit. A high, lateral or heavy blow can still steer it. */
    float steer=fmaxf(fabsf(action.side),fmaxf(fabsf(action.lift),action.compression));
    float drive=cfg.arm_drive*(1-action.native*(1-.5f*steer));
    if (!arm->weight || !elbow->weight || !drive) return false;
    float parent[4]={0,0,0,1};
    for (int j=0;j<=8;++j) {
        int index=j==8 ? LEFT_CLAVICLE : j-5;
        float q[4];
        if (index>=0 && result->joints[index].weight) memcpy(q,result->joints[index].q,sizeof q);
        else memcpy(q,rows+(j==8 ? 38 : j)*0x30,sizeof q);
        if (!unit_rotation(q)) return false;
        compose_rotation(parent,parent,q);
    }
    if (!unit_rotation(parent)) return false;
    float inverse[]={-parent[0],-parent[1],-parent[2],parent[3]};
    float upper[4], bend[4], from[4];
    mix_rotation(upper,shoulder[0],shoulder[1],action.drive);
    mix_rotation(upper,upper,shoulder[2],action.brace);
    mix_rotation(bend,flex[0],flex[1],action.drive);
    mix_rotation(bend,bend,flex[2],action.brace);
    aim_guard_arm(upper,bend,action);
    compose_rotation(upper,inverse,upper);
    /* Give the native and directed poses the same fade from the game's
       original pose. Fading twice can pull the elbow the long way around
       when the block clip and the flex target face opposite directions. */
    memcpy(from,rows+39*0x30,sizeof from);
    mix_rotation(upper,from,upper,weight);
    memcpy(from,rows+40*0x30,sizeof from);
    mix_rotation(bend,from,bend,weight);
    mix_rotation(arm->q,upper,arm->q,1-drive);
    mix_rotation(elbow->q,bend,elbow->q,1-drive);
    return true;
}

/* Keep a missing channel's share of the game pose through both blends.
   A transition and a hit can overlap, but the mask applies only once. */
static GuardJoint pose_mix(const GuardJoint *a, const GuardJoint *b, float t)
{
    float wa=a ? a->weight*(1-t) : 0, wb=b ? b->weight*t : 0;
    GuardJoint out={.weight=wa+wb};
    if (wa && wb) mix_rotation(out.q,a->q,b->q,wb/out.weight);
    else if (wa || wb) memcpy(out.q,wa ? a->q : b->q,sizeof out.q);
    return out;
}

/* Validate all original rows before committing any part of the pose. */
static bool blend_guard(Object rows, const GuardPose *raise, const GuardPose *block,
                        float impact, float weight, GuardMotion action)
{
    GuardPose result={0};
    for (size_t i=0;i<ARRAYSIZE(guard_mask);++i) {
        const GuardJoint *a=raise ? raise->joints+i : NULL, *b=block ? block->joints+i : NULL;
        float contact=block ? impact : 0;
        if (a && a->weight && b && b->weight)
            contact*=1-action.native*(1-guard_mask[i].contact);
        GuardJoint target=pose_mix(a,b,contact);
        if (!target.weight) continue;
        float from[4], w=weight*guard_mask[i].strength*target.weight;
        memcpy(from,rows+guard_mask[i].joint*0x30,sizeof from);
        if (!unit_rotation(from)) return false;
        mix_rotation(result.joints[i].q,from,target.q,w);
        result.joints[i].weight=1;
    }
    drive_torso(&result,action,weight);
    bool driven=drive_arm(rows,&result,action,weight);
    for (size_t i=0;i<ARRAYSIZE(guard_mask);++i)
        if (result.joints[i].weight) memcpy(rows+guard_mask[i].joint*0x30,result.joints[i].q,16);
    if (driven) notice(PARRY_DRIVE);
    return true;
}

/* The two legs use opposite local Y axes but their X axes both point
   left. A negative thigh pitch advances the knee. Counter the combined
   pitch at the ankle so the sole keeps the angle supplied by the game. */
static void step_leg(float joint[3][4], float reach, float bend)
{
    float thigh=-reach-.46f*bend;
    float angle[3]={thigh,bend,-thigh-bend};
    for (int i=0;i<3;++i) {
        float half=.5f*angle[i];
        float turn[]={sinf(half),0,0,cosf(half)};
        compose_rotation(joint[i],joint[i],turn);
    }
}

static void step_pose(Object rows, const GuardStep *step, float age, float release)
{
    if (!step->planting || !(step->elapsed>0 && age>0 && release<1)) return;
    /* Limit the accent to the part of the step already requested of
       the mover. An early deflection must not finish a full stride. */
    float t=age/cfg.step_time;
    float travel=cfg.step_distance*smooth_weight(fminf(age,step->elapsed)/cfg.step_time);
    float lead=smooth_weight(t/.80f);
    float follow=smooth_weight((age-.8f*cfg.step_time)/cfg.pose_fade);
    if (follow>=1 || travel<=0) return;
    float amount=cfg.pose_weight*cfg.footwork*(1-release);
    float lift=amount*fminf(1,travel/.09f);
    /* The lead boot lands just ahead of the body. The trailing leg
       reaches back against the drive, then bends to bring the foot in. */
    float left=amount*(lead-smooth_weight(t))*fminf(.45f,travel/.30f);
    float right=-amount*fminf(.40f,travel/.84f)*(1-follow);
    static const unsigned leg[]={76,77,78,71,72,73};
    float joint[6][4];
    for (unsigned i=0;i<ARRAYSIZE(leg);++i) {
        memcpy(joint[i],rows+leg[i]*0x30,16);
        if (!unit_rotation(joint[i])) return;
    }
    step_leg(joint,left,.56f*lift*4*lead*(1-lead));
    step_leg(joint+3,right,.42f*lift*4*follow*(1-follow));
    for (unsigned i=0;i<ARRAYSIZE(leg);++i) memcpy(rows+leg[i]*0x30,joint[i],16);
    notice(PARRY_FEET);
}

typedef bool (*ReadPose)(void *out, Object buffer);
static bool __attribute__((noinline)) decode_pose(void *out, ReadPose read, Object source, float seconds)
{
    Object clip=ptr(source,0x10);
    if (!clip || !(seconds>=0 && seconds<number(clip,0x18))) return false;
    _Alignas(16) BYTE scratch[4096]={0};
    PoseFormat format={0};
    pose_format(&format,83);
    if (format.alignment!=16 || format.size<2800 || format.size>sizeof scratch) return false;
    PoseStorage storage={scratch,format};
    Object buffer=make_buffer(&storage,&format,83);
    if (buffer!=scratch || integer(buffer,8)!=83 || !ptr(buffer,0x20)) return false;
    sample_pose(clip,seconds,NULL,ptr(source,0x18),buffer,NULL);
    return read(out,buffer);
}

static bool sample_pose_clip(void *out, ReadPose read, Object network, PoseClip which, double time)
{
    Object source=pose_source(network,which);
    if (!source) return false;
    Object clip=ptr(source,0x10);
    if (!clip) return false;
    float duration=number(clip,0x18);
    /* Fold only cyclic clips. Narrow after wrapping, guarding against
       a final fraction of a frame rounding up to the exclusive end. */
    if ((which==BLAST_LOOP || which==SHIELD_IDLE) && time>=duration)
        time=fmod(time,duration);
    float at=(float)time;
    if (at>=duration) at=nextafterf(duration,0);
    if (decode_pose(out,read,source,at)) return true;
    missing_source(which,"decoded transforms");
    return false;
}

static bool sample_clip(GuardPose *out, Object network, PoseClip which, double time)
{
    return sample_pose_clip(out,guard_channels,network,which,time);
}

/* The short sections used for Classic and the front of the block
   reaction ease to a stop before the longer stagger takes over. */
static float clip_progress(float progress)
{
    float t=fminf(progress,1);
    return t+t*t*(1-t);
}

typedef struct { PoseClip first, second; float native; } GuardClips;

static bool shield_motion_pose(GuardPose *out, GuardClips *clips, Object network, double age, float arm_age)
{
    float settle=fminf(cfg.window,2*cfg.pose_rise);
    float classic=.02f+.24f*clip_progress(arm_age/settle);
    *clips=(GuardClips){BEAM_RAISE,BEAM_RAISE,0};
    if (cfg.motion==MOTION_CLASSIC) return sample_clip(out,network,BEAM_RAISE,classic);

    /* Transition 9652 lasts 100 ms. The last three frame intervals
       of 9650 line up with the first three of 9651 on the shield arm.
       Play at native speed, even when the timed window is customised.
       Beam and orb use their own return towards the idle posture. */
    const double blend=.10;
    PoseClip lead=cfg.motion==MOTION_ORB ? ORB_HOLD : cfg.motion==MOTION_IDLE ? BEAM_RAISE : BLAST_HOLD;
    PoseClip loop=cfg.motion==MOTION_BLAST ? BLAST_LOOP : SHIELD_IDLE;
    double start=lead==BLAST_HOLD ? pose_sources[lead].duration-blend : lead==BEAM_RAISE ? .40 : .10;
    float t=smooth_weight((float)((age-start)/blend));
    /* During a transition replace only a missing side with the Classic
       raise. Fade its arm correction by the same fraction as its clip. */
    GuardPose into;
    bool raised=t<1 && sample_clip(out,network,lead,age);
    if (t<1 && !raised && lead==BEAM_RAISE) {
        /* Idle shares its lead with Classic. If that asset is missing,
           ease into the idle's opening frame using the normal raise. */
        *clips=(GuardClips){loop,loop,1};
        return sample_clip(out,network,loop,fmax(0,age-start));
    }
    bool held=t>0 && sample_clip(t==1 ? out : &into,network,loop,age-start);
    if (!raised && !held) return sample_clip(out,network,BEAM_RAISE,classic);
    if (t==0 || t==1) {
        PoseClip only=raised ? lead : loop;
        *clips=(GuardClips){only,only,1};
        return true;
    }
    *clips=(GuardClips){lead,loop,1};
    if (!raised || !held) {
        bool available=sample_clip(raised ? &into : out,network,BEAM_RAISE,classic);
        if (!available) {
            if (!raised) *out=into;
            PoseClip only=raised ? lead : loop;
            *clips=(GuardClips){only,only,1};
            return true;
        }
        *clips=(GuardClips){raised ? lead : BEAM_RAISE, held ? loop : BEAM_RAISE, raised ? 1-t : t};
    }
    for (unsigned i=0;i<ARRAYSIZE(guard_mask);++i)
        out->joints[i]=pose_mix(out->joints+i,into.joints+i,t);
    return true;
}

#include "ParryReaction.h"
#include "ParryThrow.h"

/* The parry layer can change its mind between two frames. A fresh press
   restarts the raise, a second blow restarts the brace, and a roll, a
   spear attack, a hit reaction or a break removes it. Keep each joint's
   last offset from the game's own pose, then ease from there into the
   new result. The game's animation still plays underneath throughout.
   The hips also keep the ground they gave, so the boots stay down.
   Offsets and identities only. Inputs and protection never wait. */
typedef struct { float turn[ARRAYSIZE(carried)][4], hips[3]; } PoseOffset;
typedef struct {
    uintptr_t actor, world;
    double pressed, struck;
    bool shown, planting, thrown;
} PoseKey;
static struct {
    PoseKey key;
    double at, start;
    float span, impact;
    PoseOffset last, from;
} carry;
static SRWLOCK carry_lock=SRWLOCK_INIT;
static _Atomic bool carrying;

/* The game's own spear to dodge transition also takes 100 ms. */
static const float yield_time=.10f;

static bool pose_offset(const PoseOffset *offset)
{
    for (unsigned i=0;i<ARRAYSIZE(carried);++i)
        if (fabsf(offset->turn[i][3])<.99995f) return true; /* over about one degree */
    return dot3(offset->hips,offset->hips)>1e-6f; /* a millimetre */
}

static void read_carried(Object rows, PoseOffset *out)
{
    for (unsigned i=0;i<ARRAYSIZE(carried);++i) memcpy(out->turn[i],rows+carried[i]*0x30,16);
    memcpy(out->hips,rows+HIPS*0x30+0x10,12);
}

static void ease_pose(Object rows, const PoseOffset *base, const PoseKey *key, float impact, double now)
{
    bool recent=carry.key.actor==key->actor && carry.key.world==key->world &&
                now>=carry.at && now-carry.at<=.1;
    if (!recent) carry.span=0;
    else {
        /* Share the start and curve of the raise or brace that follows.
           On an exit the game's pose is already there, so begin at once. */
        float span=0;
        double start=carry.at;
        if (key->pressed!=carry.key.pressed) { span=cfg.pose_rise; start=key->pressed; }
        else if (key->shown!=carry.key.shown || key->planting!=carry.key.planting ||
                 (carry.key.thrown && !key->thrown)) span=yield_time;
        else if (key->struck!=carry.key.struck && carry.impact>0) { span=cfg.pose_blend; start=key->struck; }
        /* Nothing to ease from on a first raise. Leave its timing alone. */
        if (span && pose_offset(&carry.last)) {
            carry.from=carry.last;
            carry.start=start;
            carry.span=span;
        }
    }
    float t=carry.span ? smooth_weight((float)(now-carry.start)/carry.span) : 1;
    if (t>=1) carry.span=0;
    for (unsigned i=0;i<ARRAYSIZE(carried);++i) {
        Object row=rows+carried[i]*0x30;
        float q[4];
        memcpy(q,row,sizeof q);
        const float *under=base->turn[i];
        if (!unit_rotation(under) || !unit_rotation(q)) {
            static const float none[4]={0,0,0,1};
            memcpy(carry.last.turn[i],none,sizeof none);
            continue;
        }
        if (t<1) {
            float prior[4];
            compose_rotation(prior,under,carry.from.turn[i]);
            mix_rotation(q,prior,q,t);
            memcpy(row,q,sizeof q);
        }
        local_rotation(carry.last.turn[i],under,q);
    }
    float hips[3];
    memcpy(hips,rows+HIPS*0x30+0x10,sizeof hips);
    for (int i=0;i<3;++i) {
        float moved=hips[i]-base->hips[i];
        if (!isfinite(moved)) moved=0;
        else if (t<1) moved=carry.from.hips[i]*(1-t)+moved*t;
        hips[i]=base->hips[i]+moved;
        carry.last.hips[i]=moved;
    }
    if (t<1) memcpy(rows+HIPS*0x30+0x10,hips,sizeof hips);
    carry.key=*key;
    carry.at=now;
    carry.impact=impact;
    atomic_store_explicit(&carrying,carry.span || pose_offset(&carry.last),memory_order_relaxed);
}

/* Returns true once the guard owns this frame's selected joints. */
static bool pose_guard(const Guard *state, Object manager, Object actor, Object pose, double now,
                       float *braced, bool *thrown)
{
    Guard g=*state;
    if (!(now>=g.pressed)) return false;
    GuardView view=guard_view(&g,now,cfg.pose_impact,win_time());
    if (g.hidden || !(view.age>=0 && view.age<view.hold+cfg.pose_fade)) return false;
    bool hit=view.impact;
    float age=(float)fmin(view.age,view.hold);
    Object dodge=find(actor,0x219c770);
    bool floor=false;
    if (ptr(dodge,0x58)!=manager || guard_state(actor,dodge,&floor)) return false;
    if (new_spear_action(&g,spear(actor))) return false;
    Object rows=joint_rows(pose), network=player_network(manager);
    if (!rows || !network) { notice(POSE_RIG); return false; }
    /* Only the parry layer holds at peak. Keep the normal animation,
       feet, movement and release deadline on the game clock. */
    float clip=hit ? brace_time(view.since,cfg.pose_blend) : 0;
    float arm_age=hit ? (float)(view.age-view.since)+clip : age;
    float impact=hit ? smooth_weight(clip/cfg.pose_blend)*(1-view.settle) : 0;
    float release=smooth_weight((float)(view.age-view.hold)/cfg.pose_fade);
    float weight=cfg.pose_weight*fmaxf(guard_raise(arm_age),impact)*(1-release);
    if (weight<=0) return false;
    float recoil=hit ? impact_pulse(view.since)*(view.ordinary ? .65f : 1) : 0;
    /* Lift out to the left first. Unwind the push as the arm lowers. */
    float reach=smooth_weight((arm_age-.35f*cfg.step_time)/(.65f*cfg.step_time));
    reach*=1-.25f*view.rest;
    float aim=impact*cfg.direction*(.75f+.25f*recoil);
    GuardMotion action={.drive=fmaxf(reach,impact)*(1-release),
                        .brace=impact*(.78f+.22f*recoil),.recoil=recoil,
                        .side=aim*g.point.side,.lift=aim*g.point.lift,
                        .compression=g.point.heavy ? recoil*cfg.heavy_recoil : 0};
    GuardPose raise, block;
    /* Keep the new guard on the bracing frames before the frontal
       stagger starts opening the elbow and dropping the guard. */
    float section=cfg.motion==MOTION_CLASSIC ? .14f : .09f;
    bool blocked=impact>0 && sample_clip(&block,network,FRONT_BLOCK,.10f+section*clip_progress(clip/cfg.pose_impact));
    /* Keep the loop on the press clock through recoil and repeated
       contacts. No state or decoder buffers survive the pose call. */
    GuardClips clips={0};
    bool raised=(cfg.motion!=MOTION_CLASSIC || impact<1 || !blocked) &&
                shield_motion_pose(&raise,&clips,network,fmin(view.age,view.hold),arm_age);
    if (!raised && !blocked) return false;
    if (cfg.motion!=MOTION_CLASSIC)
        action.native=(raised ? clips.native : 1)*(1-impact)+(blocked ? impact : 0);
    if (!blend_guard(rows,raised ? &raise : NULL,blocked ? &block : NULL,impact,weight,action)) {
        notice(POSE_SAMPLE);
        return false;
    }
    *braced=impact;
    step_pose(rows,&g.step,(float)(now-g.pressed),release);
    /* A timed win plays the game's own shield stagger from head to foot.
       The layered reaction below adds to it for a heavy blow or a setting
       over 100 percent. It also covers held blocks and a missing clip. */
    float share=hit ? throw_share(&g,view.since,cfg.pose_blend) : 0, turn=0;
    BodyPose body;
    if (share>0 && sample_pose_clip(&body,body_channels,network,FRONT_BLOCK,throw_clip(view.since))) {
        /* Let the blow land first, then swing round to it. */
        turn=blow_turn(&g,view.since)*smooth_weight((float)view.since/.1f);
        float amount=fminf(1,cfg.reaction)*fminf(1,cfg.pose_weight/.9f);
        *thrown=throw_body(rows,&body,turn,share*amount,
                           throw_share(&g,view.since,1.7f*cfg.pose_blend)*amount,&turn);
        if (*thrown) notice(PARRY_THROWN);
    }
    if (share>0 || !hit) atomic_store_explicit(&throw_ready,hit ? *thrown : pose_source(network,FRONT_BLOCK)!=NULL,
                                               memory_order_relaxed);
    atomic_store_explicit(&posed_turn,*thrown ? turn : 0,memory_order_relaxed);
    float power=cfg.reaction*(g.point.heavy ? 1+cfg.heavy_recoil : 1);
    if (*thrown) power-=1;
    if (hit && power>0) {
        const float *push=g.point.push;
        bool known=push[0] || push[1];
        float left=(1-view.settle)*(1-release);
        BlowReaction r={.push={known ? push[0] : 0,known ? push[1] : -1},
                    .way=throw_side(&g.point),.lift=cfg.direction*g.point.lift};
        answer_blow(view.since,view.ordinary,&r.absorb,&r.sweep);
        r.strength=cfg.pose_weight*power*left;
        r.arm=*thrown ? 0 : cfg.arm_drive*fminf(1,cfg.reaction)*left;
        /* Only a standing pair of boots has one to dig in. */
        float dug=g.step.planting && !*thrown ? fmaxf(r.absorb,r.sweep) : 0;
        r.stance=.13f*r.strength*dug;
        r.hop=.16f*cfg.footwork*dug*left*(1-left);
        if (react_body(rows,&r)) notice(PARRY_REACTION);
    }
    if (raised) {
        notice(pose_sources[clips.first].applied);
        if (clips.second!=clips.first) notice(pose_sources[clips.second].applied);
        if (cfg.motion!=MOTION_CLASSIC && clips.native<1) notice(CLASSIC_FALLBACK);
    }
    if (blocked) notice(BLOCK_POSE);
    else if (impact>0 && cfg.motion!=MOTION_CLASSIC && (cfg.arm_drive || cfg.torso_drive))
        notice(BLOCK_FALLBACK);
    return true;
}

static void show_parry(Object manager, Object actor, Object pose)
{
    bool live=atomic_load_explicit(&live_guard,memory_order_relaxed);
    if (!live && !atomic_load_explicit(&carrying,memory_order_relaxed)) return;
    AcquireSRWLockShared(&guard_lock);
    Guard g=guard;
    ReleaseSRWLockShared(&guard_lock);
    double now=game_seconds();
    if (!same_player(&g,actor) || !(now>=g.last && now-g.last<=.25) || GetTickCount64()-g.sampled>500) {
        atomic_store_explicit(&carrying,false,memory_order_relaxed);
        return;
    }
    Object rows=joint_rows(pose);
    PoseOffset base;
    float impact=0;
    bool thrown=false;
    if (rows) read_carried(rows,&base);
    bool shown=live && pose_guard(&g,manager,actor,pose,now,&impact,&thrown);
    if (!rows || !TryAcquireSRWLockExclusive(&carry_lock)) return;
    PoseKey key={.actor=g.actor,.world=g.world,.pressed=g.pressed,.struck=fmax(g.block_at,g.success),
                 .shown=shown,.planting=shown && g.step.planting,.thrown=thrown};
    ease_pose(rows,&base,&key,impact,now);
    ReleaseSRWLockExclusive(&carry_lock);
}
