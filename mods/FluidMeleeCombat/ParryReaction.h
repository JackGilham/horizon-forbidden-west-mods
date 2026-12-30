#pragma once

/* Whole-body answer to a stopped blow, layered over the finished guard.
   The shield gives, the back rocks away from the attacker and the hips
   sink. A timed win then drives the arm and shoulders through the blow.
   All directions are model space: X right, Y forward, Z up.

   2a05f0 writes 82 rows of rotation (0), position in metres (10) and
   scale (20). Lengths, hinges and the 20 cm drop at the hips were checked
   against 7394, the game's own shield stagger. Nothing here feeds back
   into movement. parry_shove covers the ground. */
enum { ROOT, GROUND, HIPS, NECK=33 };
static const unsigned leaning[]={5,6,7}, neck[]={NECK,NECK+1};
static const unsigned legs[2][3]={{76,77,78},{71,72,73}};
/* Every rotation read below. All are checked before any row changes. */
static const BYTE reacting[]={0,1,2,3,4,5,6,7,NECK,NECK+1,38,39,40,71,72,73,76,77,78};

static void rotate(float out[3], const float q[4], const float v[3])
{
    float t[3], result[3];
    for (int i=0;i<3;++i) {
        int j=(i+1)%3, k=(i+2)%3;
        t[i]=2*(q[j]*v[k]-q[k]*v[j]);
    }
    for (int i=0;i<3;++i) {
        int j=(i+1)%3, k=(i+2)%3;
        result[i]=v[i]+q[3]*t[i]+q[j]*t[k]-q[k]*t[j];
    }
    memcpy(out,result,sizeof result);
}

/* inverse(a) * b, the rotation that takes frame a to frame b. */
static void local_rotation(float *out, const float *a, const float *b)
{
    float inverse[]={-a[0],-a[1],-a[2],a[3]};
    compose_rotation(out,inverse,b);
}

/* Rotation vector in radians. */
static void spin(float *out, float x, float y, float z)
{
    float angle=sqrtf(x*x+y*y+z*z), share=angle>1e-6f ? sinf(.5f*angle)/angle : .5f;
    float q[]={x*share,y*share,z*share,cosf(.5f*angle)};
    memcpy(out,q,sizeof q);
}

static float dot3(const float a[3], const float b[3]) { return a[0]*b[0]+a[1]*b[1]+a[2]*b[2]; }

/* Shortest turn between two directions. False if either has no length
   or they face opposite ways. */
static bool turn_between(float *out, const float a[3], const float b[3])
{
    float length=sqrtf(dot3(a,a)*dot3(b,b)), w=length+dot3(a,b);
    if (!(length>1e-8f && w>1e-4f*length)) return false;
    float q[]={a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0],w};
    float scale=1/sqrtf(dot3(q,q)+w*w);
    for (int i=0;i<4;++i) out[i]=q[i]*scale;
    return true;
}

/* Upper arm and elbow for unit shoulder->elbow and elbow->wrist directions.
   Both bones run down local -Y and the elbow bends about local X. */
static bool aim_segments(const float elbow[3], const float wrist[3], float *upper, float *bend)
{
    static const float bone[]={0,-1,0}, fold[]={0,0,-1};
    float along=dot3(elbow,wrist), across[3], front[3], roll[4];
    for (int i=0;i<3;++i) across[i]=wrist[i]-along*elbow[i];
    if (!turn_between(upper,bone,elbow)) return false;
    rotate(front,upper,fold);
    if (!turn_between(roll,front,across)) return false;
    compose_rotation(upper,roll,upper);
    spin(bend,acosf(fmaxf(-1,fminf(1,along))),0,0);
    return true;
}

typedef struct {
    float push[2];         /* unit, away from the attacker */
    float absorb, sweep;   /* 0 to 1 */
    float way, lift;       /* -1 throws the blow left, 1 right. Up positive */
    float strength, arm;   /* body, then arm share */
    float stance;          /* metres the trailing foot digs in */
    float hop;             /* metres that foot clears on its way back */
} BlowReaction;

/* One leg in model space, measured from the hips. */
typedef struct {
    float local[3][4], world[3][4], offset[3][3];
    float thigh[3], shin[3], ankle[3];
} Leg;

static Leg read_leg(Object rows, const unsigned joint[3], const float hips[4])
{
    Leg leg;
    for (int i=0;i<3;++i) {
        memcpy(leg.local[i],rows+joint[i]*0x30,16);
        memcpy(leg.offset[i],rows+joint[i]*0x30+0x10,12);
        compose_rotation(leg.world[i],i ? leg.world[i-1] : hips,leg.local[i]);
    }
    rotate(leg.ankle,hips,leg.offset[0]);
    rotate(leg.thigh,leg.world[0],leg.offset[1]);
    rotate(leg.shin,leg.world[1],leg.offset[2]);
    for (int i=0;i<3;++i) leg.ankle[i]+=leg.thigh[i]+leg.shin[i];
    return leg;
}

/* Move the hip without moving its boot, then shift the boot if asked.
   Thigh, shin and foot turn, bone lengths never change. A leg that runs
   out of reach stays nearly straight. No row is touched here. */
static bool plant_leg(Leg *leg, const float hips[4], const float move[3], const float shift[3])
{
    float reach[3], ankle[3], knee[4], shin[4], swing[4];
    for (int i=0;i<3;++i) reach[i]=leg->thigh[i]+leg->shin[i]-move[i]+shift[i];
    float a=sqrtf(dot3(leg->thigh,leg->thigh)), b=sqrtf(dot3(leg->shin,leg->shin));
    float distance=sqrtf(dot3(reach,reach));
    if (!(a>.1f && b>.1f && a<1 && b<1 && distance>.05f && distance<3)) return false;
    distance=fmaxf(fabsf(a-b)+.02f,fminf(.998f*(a+b),distance));
    float was=acosf(fmaxf(-1,fminf(1,dot3(leg->thigh,leg->shin)/(a*b))));
    float flex=acosf(fmaxf(-1,fminf(1,(distance*distance-a*a-b*b)/(2*a*b))));
    /* Both knees open about local X. */
    spin(knee,flex-was,0,0);
    compose_rotation(shin,leg->local[1],knee);
    compose_rotation(shin,leg->world[0],shin);
    rotate(ankle,shin,leg->offset[2]);
    for (int i=0;i<3;++i) ankle[i]+=leg->thigh[i];
    if (!turn_between(swing,ankle,reach)) return false;
    compose_rotation(shin,swing,shin);
    compose_rotation(swing,swing,leg->world[0]);
    local_rotation(leg->local[0],hips,swing);
    local_rotation(leg->local[1],swing,shin);
    local_rotation(leg->local[2],shin,leg->world[2]);
    return true;
}

/* Turn a short chain in model space, sharing the angle between joints. */
static void turn_chain(Object rows, const unsigned *joint, unsigned count, float parent[4], const float angle[3])
{
    float share[4];
    spin(share,angle[0]/count,angle[1]/count,angle[2]/count);
    for (unsigned i=0;i<count;++i) {
        float q[4], world[4];
        memcpy(q,rows+joint[i]*0x30,sizeof q);
        compose_rotation(world,parent,q);
        compose_rotation(world,share,world);
        local_rotation(q,parent,world);
        memcpy(rows+joint[i]*0x30,q,sizeof q);
        memcpy(parent,world,sizeof world);
    }
}

/* The absorbing arm folds across the chest. The sweep opens it to one side
   at shoulder height, following a high or low blow. Shoulder->elbow and
   elbow->wrist, left then right. */
static void sweep_arm(Object rows, const float chest[4], const BlowReaction *r)
{
    static const float tucked[2][3]={{-.42f,.62f,-.66f},{.42f,.38f,.82f}};
    static const float thrown[2][2][3]={
        {{-.86f,.46f,.20f},{-.80f,.50f,.33f}}, {{.24f,.96f,.12f},{.88f,.42f,.22f}}
    };
    float q[3][4], world[4], upper[4], target[4], bend[4];
    for (int i=0;i<3;++i) memcpy(q[i],rows+(38+i)*0x30,16);
    compose_rotation(world,chest,q[0]);
    compose_rotation(upper,world,q[1]);
    if (!aim_segments(tucked[0],tucked[1],target,bend)) return;
    float hold=r->arm*r->absorb*(1-r->sweep);
    mix_rotation(upper,upper,target,hold);
    mix_rotation(q[2],q[2],bend,hold);
    float aim[2][3];
    for (int i=0;i<2;++i) {
        memcpy(aim[i],thrown[r->way>0][i],12);
        aim[i][2]+=.34f*r->lift;
        float length=sqrtf(dot3(aim[i],aim[i]));
        for (int j=0;j<3;++j) aim[i][j]/=length;
    }
    if (!aim_segments(aim[0],aim[1],target,bend)) return;
    mix_rotation(upper,upper,target,r->arm*r->sweep);
    mix_rotation(q[2],q[2],bend,r->arm*r->sweep);
    local_rotation(q[1],world,upper);
    memcpy(rows+39*0x30,q[1],16);
    memcpy(rows+40*0x30,q[2],16);
}

static bool react_body(Object rows, const BlowReaction *r)
{
    if (!(r->strength>0 && (r->absorb>0 || r->sweep>0))) return false;
    for (unsigned i=0;i<ARRAYSIZE(reacting);++i) {
        float row[7];
        memcpy(row,rows+reacting[i]*0x30,sizeof row);
        if (!unit_rotation(row) || !isfinite(dot3(row+4,row+4))) return false;
    }
    float base[4]={0,0,0,1}, hips[4], chest[4], q[4];
    for (unsigned i=ROOT;i<leaning[0];++i) {
        memcpy(q,rows+i*0x30,sizeof q);
        if (i==HIPS) compose_rotation(hips,base,q);
        if (i<HIPS) compose_rotation(base,base,q);
        else compose_rotation(chest,i==HIPS ? base : chest,q);
    }
    /* Rock back 25 degrees, then lean 10 the other way into the throw.
       Tipping the spine towards (x,y) turns it about (-y,x). */
    float lean=r->strength*(.44f*r->absorb-.18f*r->sweep);
    float yaw=r->strength*(.20f*r->absorb*(1-r->sweep)-.50f*r->way*r->sweep);
    float body[]={-r->push[1]*lean,r->push[0]*lean,yaw};
    turn_chain(rows,leaning,ARRAYSIZE(leaning),chest,body);
    sweep_arm(rows,chest,r);
    /* Keep her eyes near the attacker while the shoulders move. */
    float gaze[]={-.6f*body[0],-.6f*body[1],-.6f*body[2]};
    turn_chain(rows,neck,ARRAYSIZE(neck),chest,gaze);

    /* Sink and give ground at the hips. The boots stay where the game put
       them, except that the trailing one digs in behind the push. */
    float back=r->strength*(.14f*r->absorb-.05f*r->sweep);
    float move[]={r->push[0]*back,r->push[1]*back,-r->strength*(.14f*r->absorb+.10f*r->sweep)};
    Leg leg[2]={read_leg(rows,legs[0],hips),read_leg(rows,legs[1],hips)};
    float gap=(leg[1].ankle[0]-leg[0].ankle[0])*r->push[0]+(leg[1].ankle[1]-leg[0].ankle[1])*r->push[1];
    /* Share it while they pass each other, so neither boot can jump. */
    float trail=smooth_weight(.5f+gap/.3f);
    for (int i=0;i<2;++i) {
        float dig=i ? trail : 1-trail;
        float shift[]={dig*r->stance*r->push[0],dig*r->stance*r->push[1],dig*r->hop};
        if (!plant_leg(leg+i,hips,move,shift)) return true;
    }
    for (int i=0;i<6;++i) memcpy(rows+legs[i/3][i%3]*0x30,leg[i/3].local[i%3],16);
    float inverse[]={-base[0],-base[1],-base[2],base[3]}, at[3];
    rotate(move,inverse,move);
    memcpy(at,rows+HIPS*0x30+0x10,sizeof at);
    for (int i=0;i<3;++i) at[i]+=move[i];
    memcpy(rows+HIPS*0x30+0x10,at,sizeof at);
    return true;
}
