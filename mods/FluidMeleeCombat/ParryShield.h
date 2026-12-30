#pragma once

/* A render instance only. Never attach a Shieldwing entity to the
   player, start gliding or create a collision or damage component. */
static struct {
    Object instance, scene, world;
    uintptr_t actor;
    double pressed;
    Pose face;
    /* The width and motion on the last visible tick. A quick second press
       or an overlapping blow starts from here. sway holds the turn, the
       lift and the signed pulse. Both are display values only. */
    float fraction, opened_from;
    float sway[3], sway_from[3];
    double hit_at, eased_at;
} shield;

static void lower_shield(void)
{
    if (!shield.instance) return;
    if (shield.scene==ptr(game,0x26c5e68)) remove_visual(shield.scene,shield.instance);
    response.release(shield.instance);
    memset(&shield,0,sizeof shield);
}

/* SkinnedModel has two pose buffers. Read model-space matrix translations
   using the same current slot as the joint getter at a68e32. */
static bool arm_position(Object actor, float arm[3])
{
    Object model=ptr(actor,0xc8);
    if (ptr(model,0)!=game+0x18c3180 || ptr(model,0x48)!=actor) return false;
    unsigned slot=(unsigned)integer(model,0x240);
    float scale=number(model,0xa4);
    if (slot>1 || !(scale>.5f && scale<1.5f)) return false;
    Object pose=model+(slot+1)*0xc0, matrices=ptr(pose,0x40);
    if (!matrices || !guard_skeleton(ptr(pose,0x20))) return false;
    for (unsigned i=0;i<3;++i) {
        float elbow=number(matrices,40*0x30+i*16+12);
        float wrist=number(matrices,41*0x30+i*16+12);
        arm[i]=scale*(.3f*elbow+.7f*wrist);
        if (!isfinite(arm[i]) || fabsf(arm[i])>2.25f) return false;
    }
    return arm[2]>.35f && arm[2]<2.1f;
}

/* Rotate around the tracked centre. The forward axis turns towards the
   hit, while the right and up axes stay perpendicular on diagonal hits. */
static void tilt_shield(Pose *aim, const Pose *body, const float lean[2])
{
    *aim=*body;
    if (!(cfg.tilt>0 && (lean[0] || lean[1]))) return;
    float yaw=cfg.tilt*lean[0], pitch=cfg.tilt*lean[1];
    float cy=cosf(yaw), sy=sinf(yaw), cp=cosf(pitch), sp=sinf(pitch);
    for (unsigned i=0;i<3;++i) {
        float side=body->basis[0][i], front=body->basis[1][i], up=body->basis[2][i];
        float forward=sy*side+cy*front;
        aim->basis[0][i]=cy*side-sy*front;
        aim->basis[1][i]=cp*forward+sp*up;
        aim->basis[2][i]=cp*up-sp*forward;
    }
}

/* Share of the maximum tilt on each axis, capped along the diagonal. */
static void lean_towards(const BlockPoint *point, float amount, float lean[2])
{
    float radius=hypotf(point->side,point->lift);
    float share=amount>0 && radius>0 ? fminf(radius*amount,1)/radius : 0;
    lean[0]=share*point->side;
    lean[1]=share*point->lift;
}

/* Project onto the moving face and keep the burst inside an inset ellipse.
   Mesh 49604:1 spans 4.4811 x 3.6008 local units before uniform scaling. */
static void place_flash(const BlockPoint *point, const float centre[3], const Pose *body,
                        const Pose *aim, float width, float offset[3])
{
    float rx=.40f*width, rz=.32f*width;
    float x=point->side*rx*.8f, z=0;
    if (point->measured) {
        x=0;
        for (unsigned i=0;i<3;++i) {
            float delta=(point->x-centre[0])*body->basis[0][i]+
                        (point->z-centre[2])*body->basis[2][i];
            x+=delta*aim->basis[0][i];
            z+=delta*aim->basis[2][i];
        }
    }
    float scale=cfg.flash_spread/fmaxf(1,hypotf(x/rx,z/rz));
    offset[0]=scale*x;
    offset[2]=scale*z;
}

/* Turn the frame the wing hangs in to the attacker, with the arm measured in
   it. The pose reaches the same turn a few frames later. */
static void face_attacker(Pose *body, float arm[3], float turn)
{
    float posed=atomic_load_explicit(&posed_turn,memory_order_relaxed);
    float c=cosf(posed), s=sinf(posed), x=arm[0];
    arm[0]=c*x+s*arm[1];
    arm[1]=c*arm[1]-s*x;
    c=cosf(turn); s=sinf(turn);
    for (int i=0;i<3;++i) {
        float side=body->basis[0][i], front=body->basis[1][i];
        body->basis[0][i]=c*side+s*front;
        body->basis[1][i]=c*front-s*side;
    }
}

static bool shield_pose(Object actor, Pose *out, Pose *face, float fraction, float pulse,
                        const Guard *g, const float lean[2], float turn)
{
    BlockPoint seen=g->point;
    const BlockPoint *point=&seen;
    CRITICAL_SECTION *access=(void *)(actor+0x298);
    if (!TryEnterCriticalSection(access)) return false;
    Pose body;
    memcpy(&body,actor+0xd8,sizeof body);
    float arm[3]={0};
    bool tracked=arm_position(actor,arm);
    LeaveCriticalSection(access);
    if (turn) {
        face_attacker(&body,arm,turn);
        /* The contact was measured against her old facing. */
        if (fabsf(turn)>.2f) seen.measured=false;
        seen.side*=cosf(turn);
    }
    float centre[3]={-cfg.spark_left,cfg.spark_offset,cfg.spark_height};
    if (tracked) {
        /* Follow the wrist through the raise. Keep the curved plane in
           front of the torso even when the hand starts beside the hip. */
        centre[0]+=arm[0]+.38f;
        centre[1]+=fmaxf(.45f,arm[1]+.23f)-.65f;
        centre[2]+=arm[2]+.08f-1.35f;
        notice(SHIELD_ARM);
    }
    /* 49604:1 is already upright in X/Z. Offset its asymmetric local
       bounds so the shield centre, rather than its pivot, follows the arm. */
    static const float pivot[3]={.04814124f,-.44957121f,-.03811771f};
    float width=fraction*(1+cfg.pulse_scale*pulse)*cfg.shield_width;
    float scale=width/4.48109674f;
    centre[1]-=cfg.recoil*fabsf(pulse)*(point->heavy ? 1+cfg.heavy_recoil : 1);
    tilt_shield(face,&body,lean);
    *out=*face;
    float offset[]={0,cfg.flash_offset,0};
    if (cfg.flash_spread && (g->cues&(CUE_FLASH|CUE_BLOCK))) place_flash(point,centre,&body,face,width,offset);
    for (int axis=0;axis<3;++axis) {
        float length=0;
        for (int i=0;i<3;++i) {
            float v=face->basis[axis][i];
            length+=v*v;
            out->basis[axis][i]=v*scale;
            float base=body.basis[axis][i]*centre[axis];
            out->position[i]+=base-v*scale*pivot[axis];
            face->position[i]+=base+v*offset[axis];
            if (!isfinite(out->position[i])) return false;
        }
        if (!(length>.8f && length<1.2f)) return false;
    }
    return true;
}

static bool update_shield(const Guard *g, Object actor, Object world, Object scene, double now, Pose *face)
{
    GuardView view=guard_view(g,now,cfg.shield_impact,cfg.shield_impact);
    bool hit=view.impact;
    double age=view.age, hold=view.hold;
    /* Only an existing shield can retract. A late asset or a new press
       must never create a shield once its display interval has passed. */
    bool retract=shield.instance && shield.pressed==g->pressed &&
                 age>=hold && age-hold<cfg.shield_collapse;
    bool floor=false;
    bool visible=!g->hidden && actor && world && scene && g->actor==(uintptr_t)actor && now>=g->pressed &&
                 age>=0 && (retract || ((hit || defending(g)) && age<hold)) &&
                 GetTickCount64()-g->sampled<=500 && game_focused() &&
                 !guard_state(actor,find(actor,0x219c770),&floor);
    if (visible && new_spear_action(g,spear(actor))) visible=false;
    if (shield.instance && (!visible || !(integer(shield.instance,0x8c)&0x10000000) ||
        shield.scene!=scene || shield.world!=world ||
        shield.actor!=(uintptr_t)actor)) lower_shield();
    if (!visible || (retract && !shield.instance)) return false;
    double struck=fmax(g->block_at,g->success);
    bool renewed=shield.instance && shield.pressed!=g->pressed;
    if (renewed) {
        shield.opened_from=shield.fraction;
        shield.pressed=g->pressed;
    }
    if (shield.instance && (renewed || shield.hit_at!=struck)) {
        memcpy(shield.sway_from,shield.sway,sizeof shield.sway);
        shield.eased_at=renewed ? g->pressed : struck;
    }
    shield.hit_at=struck;
    _Alignas(16) Pose at;
    /* A real contact gets the entire face immediately, including on
       the first tick. Never pass a singular transform to the renderer. */
    float whole=1-.20f*view.rest;
    float fraction=hit ? whole :
        shield.opened_from+(whole-shield.opened_from)*guard_raise((float)fmin(age,hold));
    if (retract) fraction*=1-smooth_weight((float)((age-hold)/cfg.shield_collapse));
    fraction=fmaxf(.05f,fraction);
    float pulse=hit ? impact_pulse(view.since)*(view.ordinary ? .65f : 1) : 0;
    float aim=hit ? cfg.direction*smooth_weight((float)view.since/cfg.pose_blend)*
                    (.75f+.25f*pulse)*(1-view.settle) : 0;
    /* A paid block gives inward. A timed deflection flares outward. */
    float sway[3]={0,0,view.ordinary ? -pulse : pulse};
    lean_towards(&g->point,aim,sway);
    if (hit && cfg.reaction>0) {
        /* Swing the face out with the arm that carries it. */
        float absorb, sweep;
        answer_blow(view.since,view.ordinary,&absorb,&sweep);
        sweep*=fminf(1,cfg.reaction)*(1-view.settle);
        sway[0]+=sweep*(throw_side(&g->point)-sway[0]);
    }
    float turn=wing_turn(g,now);
    sway[0]*=cosf(turn);
    /* Ease out of the previous motion over the time the arm takes to
       brace. The new blow keeps its own rise, so it lands just as fast. */
    float left=shield.instance ? 1-smooth_weight((float)(now-shield.eased_at)/cfg.pose_blend) : 0;
    for (unsigned i=0;i<ARRAYSIZE(sway);++i) sway[i]=signed_unit(sway[i]+left*shield.sway_from[i]);
    if (!shield_pose(actor,&at,face,fraction,sway[2],g,sway,turn)) return false;
    if (shield.instance) {
        effects.move(shield.instance,&at);
        shield.face=*face;
        shield.fraction=fraction;
        memcpy(shield.sway,sway,sizeof sway);
        if (pulse>0 && (cfg.pulse_scale || cfg.recoil)) notice(SHIELD_PULSE);
        return true;
    }
    if (!scene_ready(scene)) return false;
    AcquireSRWLockShared(&effect_lock);
    Object mesh=retain(effects.mesh);
    ReleaseSRWLockShared(&effect_lock);
    if (!mesh) { notice(SHIELD_MISSING); return false; }
    /* 2dddf0 returns an owned reference and dispatches MsgInit. */
    Object instance=NULL;
    effects.model(&instance,mesh,&at);
    response.release(mesh);
    if (!instance) return false;
    if (ptr(instance,0)!=game+0x1833020 || ptr(instance,0x60)!=game+0x1833190 ||
        ptr(instance,0xc0)!=mesh || !(integer(instance,0x8c)&0x200)) {
        response.release(instance);
        return false;
    }
    effects.add(scene,instance+0x60);
    if (!(integer(instance,0x8c)&0x10000000)) {
        response.release(instance);
        return false;
    }
    shield.instance=instance;
    shield.face=*face;
    shield.scene=scene;
    shield.world=world;
    shield.actor=(uintptr_t)actor;
    shield.pressed=g->pressed;
    shield.fraction=fraction;
    memcpy(shield.sway,sway,sizeof sway);
    shield.hit_at=struck;
    shield.eased_at=-DBL_MAX;
    notice(SHIELD_UP);
    if (pulse>0 && (cfg.pulse_scale || cfg.recoil)) notice(SHIELD_PULSE);
    return true;
}
