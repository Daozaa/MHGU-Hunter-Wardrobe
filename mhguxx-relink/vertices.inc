// Chain after the renderer has installed its own recorder. Marshal only the
// first stream, leaving the other vertex ranges and the original array intact.
static U vertex_prev[2],vertex_route[2];
static void on_vertex(Cpu *c){
    U *r=c->r;
    if(!r[1] && !r[3])r[2]=redirect(r[2],LD32(r[13]));
    dispatch_fn(c,vertex_prev[0]);
}
static void on_vertices(Cpu *c){
    U *r=c->r;
    if(!r[1] && r[2] && r[2]<=16 && r[3]){
        uint64_t a=LD64(r[3]),b=redirect(a,LD64(r[3]+8));
        if(a!=b){
            U at=workbuf+4096;
            memcpy(G2H(at),G2H(r[3]),r[2]*16);
            ST64(at,b);r[3]=at;
        }
    }
    dispatch_fn(c,vertex_prev[1]);
}
static void install(void){
    vertex_route[0]=register_hle("HunterWardrobe.vertex",on_vertex);
    vertex_route[1]=register_hle("HunterWardrobe.vertices",on_vertices);
    if(!vertex_route[0] || !vertex_route[1] || !AT(GU(0x191fc7c)) || !AT(GU(0x191fc80))){
        LOG("Vertex routes unavailable, keeping existing renderer");
        return;
    }
    for(U j=0;j<2;j++){
        U addr=GU(0x191fc7c)+4*j;
        vertex_prev[j]=AT(addr);
        AT(addr)=vertex_route[j];
    }
    ready=true;
    for (U i=0;i<nmodels;i++)
        if(models[i].voice){install_voice(base);break;}
    LOG("Vertex chain ready");
}
static void release_vertices(void){
    if(!ready)return;
    for(U j=0;j<2;j++){
        U addr=GU(0x191fc7c)+4*j;
        if(AT(addr)==vertex_route[j])AT(addr)=vertex_prev[j];
    }
    ready=false;
}
