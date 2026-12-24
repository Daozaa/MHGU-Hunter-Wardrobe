// GU 1.4.0. Only the armor draw reads the live joint array. The particle
// queue callback consumes a same-frame world transform, never an actor pointer.
typedef struct { float x,y,z; } FxVec;
typedef struct {
    U actor, kind, stamp, submitted, context;
    FxVec hip, origin;
    float age;
    bool waist, waiting, started;
} Transition;
static Transition fx;
static U fx_actor, fx_seen, fx_begin_quest;
static U (*commit_scene)(U,U,U,U);
static bool fx_build(void) {
    return AT(GU(0xbb0758))==0xe92d4ff0 && AT(GU(0xbb075c))==0xe24dd034 &&
           AT(GU(0xb8a9d4))==0xe12fff32 && AT(GU(0xbb0770))==0x0a00000b &&
           AT(GU(0xbae520))==0xe92d4070 && AT(GU(0xbae53c))==0xeb038679 &&
           AT(GU(0x88bfcc))==0xe92d41f0 && AT(GU(0x88c060))==0xe594c010 &&
           AT(GU(0x8a5e20))==0xe92d4ff0 && AT(GU(0x8a5e90))==0xeb2d27e6 &&
           AT(GU(0x8a5fe0))==0xe7c4a013 && AT(GU(0x8a6058))==0xe5841080;
}
static void start_fx(U a,U style,bool waist,bool preview) {
    fx.kind=0;
    if (!commit_scene || !a || !style || style>=FX_OFF) return;
    fx=(Transition){.actor=a,.kind=style,.waist=waist,.waiting=!waist&&!preview};
    LOG("transition style=%u waist=%u preview=%u",style,waist,preview);
}
static void finish_fx(U a,bool complete) {
    if (!fx.kind || !fx.waiting || fx.actor!=a) return;
    if (!complete) fx.kind=0;
    fx.waiting=false;
    fx.age=0;
}
static void tick_fx(float dt) {
    if (frame-fx_seen>3) fx_begin_quest=0;
    if (!fx.kind) return;
    fx.age += (dt>0 && dt<5 ? dt : 1.f)/60.f;
    if (fx_actor!=fx.actor || frame-fx_seen>3 ||
        fx.age>(fx.waiting ? 3.f : fx.kind==FX_BURST ? .7f : 1.06f)) fx.kind=0;
}
static void capture_fx(U actor,U context) {
    if (fx.waiting || actor!=fx_actor || fx.stamp==frame) return;
    U map=AT(actor+0x498), joints=AT(actor+0x494), index=map? BYTE(map+1):255;
    if (!joints || index==255 || index>=AT(actor+0x490)) return;
    FxVec hip;
    cp(&hip,G2H(joints+160*index+64),sizeof(hip));
    if (!(__builtin_fabsf(hip.x)<1.e6f && __builtin_fabsf(hip.y)<1.e6f &&
          __builtin_fabsf(hip.z)<1.e6f)) return;
    fx.hip=hip;
    fx.stamp=frame;
    fx.context=context;
}
#include "particles.inc"
static U fx_commit(U manager,U ctx,U opt,U multi) {
    // GU clears bit 8 when it has selected the first material. This
    // happens before us in busy areas. Mode 1 is the HUD, never emit there.
    if (fx.kind && fx.stamp==frame && fx.context==ctx && !fx.waiting &&
        fx.submitted!=frame && !multi && (AT(ctx+0x168)&~0x100u)==0x10000) {
        U slot=AT(ctx+0x50);
        U r=slot<AT(manager+0x54) ? AT(manager+0x2c+4*slot) : 0;
        if (r && AT(r+0x54)==1 && !BYTE(r+12) && AT(r+4) && AT(r+8)) {
            fx.submitted=frame;
            if (!fx.started) {
                fx.origin=fx.hip;
                fx.age=0;
                fx.started=true;
                LOG("world FX=%u waist=%u",fx.kind,fx.waist);
            }
            draw_world_fx(manager,ctx,r);
        }
    }
    return commit_scene(manager,ctx,opt,multi);
}
