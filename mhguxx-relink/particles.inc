// Native GU IAPrimitivePolygon vertices. sPrimitive copies every strip
// immediately into the current scene queue, using GU's own depth buffer.
typedef struct {
    FxVec p;
    U rgba, uv, depth_power, normal, tangent;
} FxVertex;
_Static_assert(sizeof(FxVertex)==32,"GU effect vertex");
typedef struct { U renderer, flags; float *view; } FxBatch;
static FxVec plus(FxVec a,FxVec b) { return (FxVec){a.x+b.x,a.y+b.y,a.z+b.z}; }
static FxVec mul(FxVec a,float k) { return (FxVec){a.x*k,a.y*k,a.z*k}; }
static FxVec offset(FxVec a,FxVec v,float k) { return plus(a,mul(v,k)); }
static float sat(float v) { return v<0 ? 0 : v>1 ? 1 : v; }
static float wave(float turns) {
    turns+=32.f;
    float x=(turns-(int)turns)*2-1;
    float y=-4*x*(1-__builtin_fabsf(x));
    return y*(.775f+.225f*__builtin_fabsf(y));
}
static FxVec radial(float a) { return (FxVec){wave(a+.25f),0,wave(a)}; }
static float noise(U n) {
    n=n*747796405u+2891336453u;
    n=((n >> (4+(n>>28)))^n)*277803737u;
    return (float)((n^(n>>22))&65535)/65535.f;
}
static FxVertex fx_vert(FxVec p,U color) {
    return (FxVertex){p,color,0,0x01008000,0x80ff8080,0x818080ff};
}
static void strip(FxBatch b,FxVertex *v,U n) {
    FxVec p=v[n/2].p;
    float *m=b.view;
    float z=m[0]*p.x+m[1]*p.y+m[2]*p.z+m[3];
    if (!(z>1 && z<32000)) return;
    U params[2] __attribute__((aligned(8)))={b.flags,0};
    if(n>120)return;
    memcpy(G2H(workbuf+64),params,8);
    memcpy(G2H(workbuf+128),v,n*32);
    CALL(GU(0x8a5e20),b.renderer,workbuf+128,n*32,workbuf+64,3,(U)z,n,n+2);
}
// Torn silk strips. Each row bends independently as the cloth spins,
// with a raised fold down the middle and uneven cut ends.
static void silk(FxBatch b,FxVec center,float t,float scale) {
    for (U i=0;i<(fx.waist?23:45);++i) {
        float seed=noise(i+133), span=noise(i+87), w=noise(i+207);
        float u=(t-.102f*span)/(.72f+.22f*w);
        if (u<0||u>=1) continue;
        float angle=i*.381966f+seed*.09f;
        float out=1-(1-u)*(1-u)*(1-u);
        float spin=seed*2+u*(.72f+1.4f*span);
        float d=scale*(21+(45+87*seed)*out);
        FxVec p=offset(center,radial(angle+.072f*u),d);
        p.y+=scale*((noise(i+954)-.53f)*(fx.waist?26:128)+(75+150*span)*u-225*u*u);
        FxVec ax=radial(angle+spin), side=radial(angle+spin+.25f);
        float pitch=spin*.81f;
        FxVec along=mul(side,wave(pitch));
        along.y=wave(pitch+.25f);
        FxVec norm=mul(side,along.y);
        norm.y=-wave(pitch);
        float torn=(i%3==0) ? .34f : (.49f+.15f*noise(i+1971));
        float width=scale*torn*(3.2f+8.f*w), size=scale*torn*(10+20*span);
        float alpha=sat((1-u)*3.4f)*sat(.5f+u*9);
        FxVertex v[2][12];
        for (U k=0;k<=5;k++) {
            float f=k*.2f, phase=spin+f*.83f;
            FxVec row=offset(p,along,(f-.5f)*size*1.58f);
            row=offset(row,norm,width*.48f*wave(phase));
            row=offset(row,ax,width*.2f*wave(phase+.28f));
            float fold=wave(phase+.22f);
            float half=width*(.72f+.25f*wave(f*.5f)+.14f*wave(phase));
            FxVec left=offset(row,ax,-half), right=offset(row,ax,half*.87f);
            left=offset(left,norm,-.52f*width*fold);
            right=offset(right,norm,-.65f*width*wave(phase));
            if (k==0 || k==5) {
                left=offset(left,along,size*.25f);
                right=offset(right,along,-size*.28f);
            }
            U tint=(U)(222+23*fold)*0x10101u;
            FxVertex mid=fx_vert(row,0xffffff|((U)(alpha*170)<<24));
            v[0][2*k]=fx_vert(left,tint|((U)(alpha*90)<<24));
            v[0][2*k+1]=v[1][2*k]=mid;
            v[1][2*k+1]=fx_vert(right,0xf8f8f8|((U)(alpha*112)<<24));
        }
        strip(b,v[0],12);strip(b,v[1],12);
    }
}
// A short pressure wave. Ribbons have a soft leading edge and a longer
// wake. Their opacity falls to zero at the ends as well as across the wake.
static U mist(float a) {
    return 0xfff9f3u | ((U)(sat(a)*255+.5f)<<24);
}
static void wind_band(FxBatch b,FxVec *p,FxVec *edge,float *opacity,U steps,float peak) {
    FxVertex ribbon[34];
    for (U j=0;j<2;j++) {
        float width=j ? -.23f : 1.f;
        for (U k=0;k<=steps;k++) {
            ribbon[2*k]=fx_vert(p[k],mist(peak*opacity[k]));
            ribbon[2*k+1]=fx_vert(offset(p[k],edge[k],width),mist(0));
        }
        strip(b,ribbon,2*(steps+1));
    }
}
static void air_burst(FxBatch b,FxVec center,float t,float scale) {
    FxVec p[17],edge[17];
    float alpha[17];
    // The lower front peels away horizontally, upper gusts curl up past
    // the shoulders. Never form a closed ring or follow the camera.
    for (U i=0;i<10;i++) {
        float seed=noise(i+45), h=noise(i+729);
        bool low=i<4;
        float u=(t-.054f*h)/(.37f+.18f*seed);
        if (u<0 || u>=1) continue;
        float front=1-(1-u)*(1-u)*(1-u);
        float force=sat(.55f+5*u)*(1-u*u)*(1-.62f*u);
        float arc=.2f+.22f*seed;
        float start=i*.381966f+.18f*front;
        float r=scale*(21+front*(low?147:88+44*seed));
        for (U k=0;k<=16;k++) {
            float x=k*.0625f, a=start+arc*x, taper=wave(.5f*x);
            FxVec d=radial(a);
            p[k]=offset(center,d,r*(.70f+.30f*x+.08f*wave(x*.65f+h)));
            p[k].y+=scale*((low?-90.f:-64+91*h)+u*(low?25:100+80*seed)
                       +(x-.5f)*(low?23:95)+14*wave(x*.55f+seed));
            edge[k]=mul(d,scale*(-14-29*seed)*taper);
            edge[k].y=scale*taper*(low?9:-24-34*h);
            alpha[k]=force*taper*(.6f+.4f*x);
        }
        wind_band(b,p,edge,alpha,16,.78f);
        for (U k=0;k<=16;k++) {
            p[k]=offset(p[k],edge[k],-.09f);
            edge[k]=mul(edge[k],.115f);
        }
        wind_band(b,p,edge,alpha,16,.64f);
    }
    // Fast tapered streaks carry the initial impulse away from the body.
    for (U i=0;i<28;i++) {
        float seed=noise(i+931), h=noise(i+821);
        float u=(t-.05f*seed)/(.23f+.16f*h);
        if (u<0 || u>=1) continue;
        float force=(1-u*u)*sat(.35f+u*7);
        float a=i*.381966f;
        FxVec dir=radial(a), side=radial(a+.25f);
        dir.y=(h-.48f)*1.54f;
        float tip=(29+(122+64*seed)*(2*u-u*u));
        float tail=(12+u*u*(122+64*seed));
        for (U k=0;k<=6;k++) {
            float x=k/6.f, taper=4*x*(1-x);
            p[k]=offset(center,dir,scale*(tail+x*(tip-tail)));
            p[k]=offset(p[k],side,scale*(x*x*26-8)*seed);
            p[k].y+=scale*((noise(i+54)-.5f)*83+23*x*x);
            edge[k]=mul(side,scale*taper*(3+12*h));
            edge[k].y=scale*taper*(2+9*seed);
            alpha[k]=force*taper;
        }
        wind_band(b,p,edge,alpha,6,.57f);
    }
}
static void draw_world_fx(U manager,U ctx,U r) {
    // The same pass and vertex queue as GU's world-space EFL ribbons.
    // Do not touch the texture bindings of surrounding emitters.
    if (CALL(GU(0xbae520),manager,ctx,17,fx.actor)!=r) return;
    memset(G2H(workbuf+64),0,20);
    U index=CALL(GU(0x88bfcc),r+0x248,workbuf+64);
    if (index>=1024) return;
    bool cloth=fx.kind==FX_CLOTH;
    FxBatch b={r,(index<<16)|(1u<<5),G2H(r+0x60)};
    float scale=fx.waist?.55f:1.f;
    if (cloth) silk(b,fx.origin,fx.age,scale);
    else air_burst(b,fx.origin,fx.age*.87f,scale);
}

