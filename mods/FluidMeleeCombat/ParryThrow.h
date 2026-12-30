#pragma once

/* The answer to a timed win. 7394 is the game's own long shield stagger. She
   is thrown back with the shield knocked across, drops into a deep lunge and
   recovers. Take every joint from the hips out, and face it to the attacker.
   Its feet slide natively, since the game moves her under it at 5.5 m/s.
   parry_shove covers that ground here. The clip's root and ground rows are
   identity, so its hips are already in model space. */

/* Every joint the parry can move. Fingers and props stay with the game. */
static const BYTE carried[]={2,3,4,5,6,7,8,9,10,11,33,34,35,36,38,39,40,41,71,72,73,74,75,76,77,78,79,80};
typedef struct {
    float q[ARRAYSIZE(carried)][4], hips[3];
    bool has[ARRAYSIZE(carried)];
} BodyPose;

/* What the pose last showed, for the wing drawn on another tick. */
static _Atomic float posed_turn;
static _Atomic bool throw_ready;

static bool body_channels(void *into, Object buffer)
{
    BodyPose *out=into;
    Object places=ptr(ptr(buffer,0x20),0), turns=ptr(ptr(buffer,0x20),8), used=ptr(buffer,0x28);
    if (!places || !turns || !used || integer(used,0)!=83 || integer(used,4)!=3) return false;
    for (unsigned i=0;i<ARRAYSIZE(carried);++i) {
        unsigned channel=carried[i]+1u;
        out->has[i]=((uint32_t)integer(used,8+4*(channel/32)) & (0x80000000u>>(channel%32)))!=0;
        memcpy(out->q[i],turns+channel*16,16);
        if (out->has[i] && !unit_rotation(out->q[i])) return false;
    }
    memcpy(out->hips,places+(HIPS+1)*16,12);
    return out->has[0] && fabsf(out->hips[0])<1 && fabsf(out->hips[1])<1 &&
           out->hips[2]>.2f && out->hips[2]<1.4f;
}

/* Run a little fast. The throw then ends with the push. */
static double throw_clip(double since) { return .02+1.2*since; }

static float throw_share(const Guard *g, double since, float rise)
{
    if (!(cfg.reaction>0) || !g->deflected || g->block_at>g->success || !(since>=0)) return 0;
    const float early=.12f;
    return smooth_weight((float)since/rise)*
           (1-smooth_weight((float)(since-(win_time()-early))/(early+cfg.pose_fade)));
}

/* Radians from her own forward to the attacker, positive to the left. Face a
   blow from the side or behind, then turn back during the recovery. */
static float blow_turn(const Guard *g, double since)
{
    const float *push=g->point.push;
    if (!push[0] && !push[1]) return 0;
    float turn=fmaxf(-1.92f,fminf(1.92f,atan2f(push[0],-push[1])));
    float back=.45f*win_time();
    return turn*(1-smooth_weight((float)(since-(win_time()-back))/(back+cfg.pose_fade)));
}

/* Lowest ankle or toe in model space, for a hip row in the given frame. */
static float lowest_foot(Object rows, const float base[4], const float origin[3])
{
    static const unsigned toes[]={79,74};
    float q[4], hips[4], at[3], low=INFINITY;
    memcpy(q,rows+HIPS*0x30,sizeof q);
    memcpy(at,rows+HIPS*0x30+0x10,sizeof at);
    compose_rotation(hips,base,q);
    rotate(at,base,at);
    for (int i=0;i<2;++i) {
        Leg leg=read_leg(rows,legs[i],hips);
        float toe[3];
        memcpy(toe,rows+toes[i]*0x30+0x10,sizeof toe);
        rotate(toe,leg.world[2],toe);
        low=fminf(low,origin[2]+at[2]+leg.ankle[2]+fminf(0,toe[2]));
    }
    return low;
}

/* Blend the clip over the finished rows. Everything is checked before the
   first row changes. The shield arm trails the rest of her, since it turns
   the furthest. shown receives the turn that is actually visible. */
static bool throw_body(Object rows, const BodyPose *body, float turn, float weight, float arm, float *shown)
{
    if (!(weight>0)) return false;
    float root[7], ground[7], from[ARRAYSIZE(carried)][4], to[ARRAYSIZE(carried)][4], hips[3];
    memcpy(root,rows+ROOT*0x30,sizeof root);
    memcpy(ground,rows+GROUND*0x30,sizeof ground);
    memcpy(hips,rows+HIPS*0x30+0x10,sizeof hips);
    if (!unit_rotation(root) || !unit_rotation(ground) || !isfinite(dot3(hips,hips)) ||
        !isfinite(dot3(root+4,root+4)) || !isfinite(dot3(ground+4,ground+4))) return false;
    for (unsigned i=0;i<ARRAYSIZE(carried);++i) {
        memcpy(from[i],rows+carried[i]*0x30,16);
        if (!unit_rotation(from[i])) return false;
    }
    float yaw[4], base[4], at[3], target[3];
    spin(yaw,0,0,turn);
    compose_rotation(base,root,ground);
    rotate(at,root,ground+4);
    rotate(target,yaw,body->hips);
    for (int i=0;i<3;++i) {
        at[i]+=root[4+i];
        target[i]-=at[i];
    }
    float inverse[]={-base[0],-base[1],-base[2],base[3]};
    rotate(target,inverse,target);
    float stood=lowest_foot(rows,base,at);
    for (unsigned i=0;i<ARRAYSIZE(carried);++i) {
        memcpy(to[i],body->has[i] ? body->q[i] : from[i],sizeof to[i]);
        if (carried[i]==HIPS) {
            compose_rotation(to[i],yaw,to[i]);
            local_rotation(to[i],base,to[i]);
        }
        memcpy(rows+carried[i]*0x30,to[i],16);
    }
    memcpy(rows+HIPS*0x30+0x10,target,sizeof target);
    float landed=lowest_foot(rows,base,at);
    for (unsigned i=0;i<ARRAYSIZE(carried);++i) {
        mix_rotation(to[i],from[i],to[i],carried[i]>=38 && carried[i]<=41 ? arm : weight);
        memcpy(rows+carried[i]*0x30,to[i],16);
    }
    for (int i=0;i<3;++i) hips[i]+=(target[i]-hips[i])*weight;
    memcpy(rows+HIPS*0x30+0x10,hips,sizeof hips);
    /* Halfway between a lunge and a straight stance the legs reach further
       than either. Raise the hips by whatever would go under the ground. */
    float up[]={0,0,stood+(landed-stood)*weight-lowest_foot(rows,base,at)};
    if (up[2]>0 && up[2]<.3f) {
        rotate(up,inverse,up);
        for (int i=0;i<3;++i) hips[i]+=up[i];
        memcpy(rows+HIPS*0x30+0x10,hips,sizeof hips);
    }
    *shown=turn*weight;
    return true;
}

/* Both for the wing. It turns to the attacker with the first tick of a win. */
static float wing_turn(const Guard *g, double now)
{
    double since=now-g->success;
    return throw_share(g,since,cfg.pose_blend)>0 && atomic_load_explicit(&throw_ready,memory_order_relaxed) ?
           blow_turn(g,since) : 0;
}
