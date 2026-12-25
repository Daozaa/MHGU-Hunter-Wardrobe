// GU 1.4.0 calls the part loader immediately after equipment update.
// State 2 is waiting for ARC tickets. The old models are still bound at
// that point, but requesting any part clears the actor's ready bit.
enum { PART_READY = 1, PART_WAIT = 2, ACTOR_READY = 0x200,
       BODY_SLOTS = 0x1f, WEAPON_SLOTS = 0x180, SWAP_TIMEOUT = 90 };
typedef struct {
    U actor, since, mask;
    bool requested, old_waist_hidden;
} Swap;
static Swap swaps[5];
static void (*advance_parts)(U);
static void (*request_extra)(U);
static U prepared_actor;
// GU normally queues the equipped hunter's additional resources on the
// last pass. During a wardrobe swap they have already been requested.
static void request_once(U a) {
    if (prepared_actor != a) request_extra(a);
}
static bool tickets_ready(U a) {
    for (U i = 0; i < 35; ++i)
        if (CALL(GU(0x27b3c0),a,i)) return false;
    return true;
}
static U part_state(U actor, U slot) {
    U part = AT(actor + 0x2384 + slot * 4);
    return part ? AT(part + 0x1378) : PART_READY;
}
#include "first_pose.inc"
// Binding a new body marks every motion layer for a joint-track rebuild
// (939da4). GU's rebuild also zeroes the previous root samples (951574).
// On an unchanged action that replays all travel since the loop started.
// Rebuild once, retaining only the root tracks of continuing layers.
enum { MOTION_STRIDE=0x140, MOTION_LAYERS=8 };
static bool motion_supported;
static void continue_motion(U a) {
    U count=AT(a+0x4a4);
    if (!motion_supported || !count || count>MOTION_LAYERS ||
        !AT(a+0xf0) || !AT(a+0x494) || !AT(a+0xf00)) return;
    U keep=0;
    Byte samples[MOTION_LAYERS][0x60];
    for(U i=0;i<count;i++){
        U p=a+i*MOTION_STRIDE;
        if(!AT(p+0x5e0))return;
        if((BYTE(p+0x4b6)&2) && LD16(p+0x4b4)!=0xffff){
            keep|=1u<<i;
            cp(samples[i],G2H(p+0x530),sizeof samples[i]);
        }
    }
    if(!keep)return;
    CALL(GU(0x95123c),a);
    for(U i=0;i<count;i++)if(keep&(1u<<i))
        cp(G2H(a+i*MOTION_STRIDE+0x530),samples[i],sizeof samples[i]);
}
static void begin_swap(U a, U m, U dirty, bool hidden) {
    if (dirty & 62) poses[m].owner = 0;
    if (!advance_parts || !request_extra || AT(AT(a)+0x14c) != GU(0x27b410) ||
        AT(a + 0x2480) || !(AT(a + 0x2500) & ACTOR_READY) || AT(a + 0x13d0) != 3)
        return;
    for (U i = 0; i < 9; ++i)
        if (part_state(a,i) != PART_READY) return;
    swaps[m] = (Swap){.actor = a, .since = frame, .old_waist_hidden = hidden,
                      .mask = ((dirty & 62) ? BODY_SLOTS : 0) | ((dirty & 1) ? WEAPON_SLOTS : 0)};
}
// The last part's completion returns the actor to phase 2. Mirror the
// phase 2 branch of GU's update (0x27ba84) only when all tickets have
// settled, including any side resources requested by the last part.
static void finish_actor(U a) {
    if (AT(a + 0x13d0) != 2 || !(AT(a + 0x2500) & ACTOR_READY)) return;
    if (!tickets_ready(a)) return;
    CALL(AT(AT(a) + 0x150),a);
    AT(a + 0x13d0) = 3;
}
static void finish_swap(U a) {
    Swap *job = 0;
    for (U i = 0; i < 5; ++i)
        if (swaps[i].actor == a) { job = &swaps[i]; break; }
    if (!job) {
        advance_parts(a);
        return;
    }
    U changed = 0;
    bool waiting = false, valid = frame - job->since < SWAP_TIMEOUT;
    for (U i = 0; valid && i < 9; ++i) {
        U state = part_state(a,i);
        if (state == PART_READY) continue;
        if (state != PART_WAIT || !(job->mask & (1u << i))) {
            valid = false;
            break;
        }
        changed |= 1u << i;
        if (!CALL(GU(0x288c18),a,i)) waiting = true;
    }
    if (valid && changed && !job->requested) {
        request_extra(a);
        job->requested = true;
    }
    if (valid && changed && (waiting || !tickets_ready(a))) {
        AT(a + 0x2500) |= ACTOR_READY;
        return;
    }
    job->actor = 0;
    if (job->mask & BODY_SLOTS) finish_fx(a,valid && (changed & BODY_SLOTS));
    if (!changed || !valid) {
        // Another equipment request or a scene change can supersede us.
        // Restore GU's loading gate only while parts are still in flight.
        if (job->requested)
            for (U i = 0; i < 9; ++i)
                if (part_state(a,i) > PART_READY) {
                    AT(a + 0x2500) &= ~ACTOR_READY;
                    break;
                }
        advance_parts(a);
        return;
    }
    AT(a + 0x2500) &= ~ACTOR_READY;
    // No file waits here. Run the native prepare, bind, cloth and completion
    // stages together. Leave an unexpected state to GU on the next frame.
    for (U pass = 0; pass < 8; ++pass) {
        prepared_actor = a;
        advance_parts(a);
        prepared_actor = 0;
        bool done = true;
        for (U i = 0; i < 9; ++i) {
            U state = part_state(a,i);
            if (state == PART_READY) continue;
            if (state <= PART_WAIT || state > 8) return;
            done = false;
        }
        if (done) {
            finish_actor(a);
            if ((changed & 1) && job != &swaps[4] && AT(a+0x13d0)==3) continue_motion(a);
            U armor = changed & BODY_SLOTS & ~1u; // slot zero is the animated hunter
            if (pose_supported && armor && AT(a + 0x13d0) == 3 && (AT(a + 0x2500) & ACTOR_READY))
                poses[job-swaps] = (InitialPose){a,frame,armor};
            LOG("swap completed frames=%u passes=%u ready=%u",frame-job->since,pass+1,
                AT(a + 0x13d0) == 3 && (AT(a + 0x2500) & ACTOR_READY));
            return;
        }
    }
}
