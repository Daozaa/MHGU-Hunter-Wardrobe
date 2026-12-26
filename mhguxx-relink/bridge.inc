// The stock RM around API memoizes call_next. Smooth swaps may advance
// several native phases in one update, so use Relink's repeatable layer.
// The RM layer stays in front. Chain the port's frame and partmodel handlers.
static U (*register_hle)(const char*,GuestFn);
static U (*hook_get)(U);
static bool (*hook_set)(U,U);
static void (*original_fn)(Cpu*,U),(*dispatch_fn)(Cpu*,U);
static _Thread_local Cpu *ctx_cpu;
static U workbuf;
static struct { U addr,installed,previous; } bound[48];
static U bound_count;
static bool attach(U off,const char *name,GuestFn fn){
    U addr=GU(off);
    U prev=hook_get(addr);
    if(bound_count>=sizeof bound/sizeof *bound)return false;
    if(prev)LOG("Chaining %s via %x",name,prev);
    U id=register_hle(name,fn);
    if(!id || !hook_set(addr,id)){LOG("Unable to bind %s at %x",name,addr);return false;}
    bound[bound_count++]=(typeof(*bound)){addr,id,prev};
    return true;
}
static void detach_since(U first){
    while(bound_count>first){
        U i=--bound_count;
        if(hook_get(bound[i].addr)==bound[i].installed)hook_set(bound[i].addr,bound[i].previous);
    }
}
static void detach_all(void){detach_since(0);}
static U invoke_game(U addr,const U *args,U n,bool original){
    Cpu *c=ctx_cpu;
    Cpu saved=*c;
    if(n>4){
        c->r[13]-=16;
        memcpy(G2H(c->r[13]),args+4,(n-4)*4);
    }
    memcpy(c->r,args,4*(n<4?n:4));
    if(original)for(U i=0;i<bound_count;i++)if(bound[i].addr==addr && bound[i].previous){
        addr=bound[i].previous;original=false;break;
    }
    if(original)original_fn(c,addr);else dispatch_fn(c,addr);
    U result=c->r[0];
    *c=saved;
    return result;
}
#define CALL(addr,...) invoke_game(addr,(U[]){__VA_ARGS__},sizeof((U[]){__VA_ARGS__})/4,false)
#define LINK(off,func,old) do {if(attach(off,"HunterWardrobe." #func,wrap_##func))old=prev_##func;}while(0)
#define SIG1 U a
#define SIG2 U a,U b
#define SIG3 U a,U b,U d
#define SIG4 U a,U b,U d,U e
#define SIG5 U a,U b,U d,U e,U f
#define VAL1 a
#define VAL2 a,b
#define VAL3 a,b,d
#define VAL4 a,b,d,e
#define VAL5 a,b,d,e,f
#define REG1 c->r[0]
#define REG2 REG1,c->r[1]
#define REG3 REG2,c->r[2]
#define REG4 REG3,c->r[3]
#define REG5 REG4,LD32(c->r[13])
#define ASSIGN_U c->r[0]=
#define ASSIGN_void
#define BRIDGE(off,fn,type,n) \
 static type fn(SIG##n); \
 static void wrap_##fn(Cpu *c){Cpu *prev=ctx_cpu;ctx_cpu=c; ASSIGN_##type fn(REG##n);ctx_cpu=prev;} \
 static type prev_##fn(SIG##n){return (type)invoke_game(GU(off),(U[]){VAL##n},n,true);}
BRIDGE(0x3da8fc,title_tick,U,1)
BRIDGE(0x3e21b8,card_tick,U,1)
BRIDGE(0x15339c,route_path,U,5)
BRIDGE(0x152960,read_resource,U,2)
BRIDGE(0x288d10,part_resources,U,3)
BRIDGE(0x27b34c,route_ticket,U,5)
BRIDGE(0x2861f0,update_actor,U,1)
BRIDGE(0x27b410,request_once,void,1)
BRIDGE(0x288954,finish_swap,void,1)
BRIDGE(0x539da4,visible_part,void,2)
BRIDGE(0xbb0758,fx_commit,U,4)
BRIDGE(0xc02910,play_source,void,1)
BRIDGE(0x27bdd8,update_parts,U,2)
BRIDGE(0x5e635c,hw_opt_redraw,void,1)
BRIDGE(0x5e7000,hw_opt_forgame,void,1)

