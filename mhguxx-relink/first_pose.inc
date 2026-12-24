// GU 1.4.0 links the shared hunter joints in 0x288b0c. Physics normally
// supplies the descendant transforms a frame later. Seed only the new
// armor parts, after animation and before their first draw (including depth).
enum { JOINT_STRIDE = 0xa0, JOINT_LIMIT = 256, HUNTER_JOINT_MAX = 19 };
static bool pose_supported;
typedef struct {
    U owner, since, mask;
} InitialPose;
static InitialPose poses[5];

static bool pose_build(void) {
    // Link owner, copy shared joint, and local TRS -> parent world matrix.
    return AT(GU(0x288b28)) == 0xe3010370 && AT(GU(0x288b80)) == 0xeb1b12fa &&
           AT(GU(0x307120)) == 0xe5900004 && AT(GU(0x30712c)) == 0xe5d12093 &&
           AT(GU(0x307140)) == 0xe5900494 && AT(GU(0x3071f4)) == 0xe12fff1e &&
           AT(GU(0x94e7b4)) == 0xe92d4c10 && AT(GU(0x94e8e4)) == 0xe5900494 &&
           AT(GU(0x94e960)) == 0xe5840040;
}

static void seed_armor_pose(U actor, U part) {
    U count = AT(part + 0x490), joints = AT(part + 0x494);
    U shared = AT(actor + 0x490), map = AT(actor + 0x498);
    if (!joints || !count || count > JOINT_LIMIT || !map || !shared || shared > JOINT_LIMIT ||
        !AT(actor + 0x494) || AT(part + 0x1370) != actor)
        return;
    // The game's callback order can put cloth children ahead of parents.
    // Walk parent indices instead. Leave unlinked roots, cycles and unknown
    // layouts untouched. Do not advance animation, collision or cloth twice.
    enum { UNSET, ANCHORED, VISITING, SKIP };
    Byte state[JOINT_LIMIT], chain[JOINT_LIMIT];
    for (U i = 0; i < count; ++i) {
        U joint = joints + i * JOINT_STRIDE, id = BYTE(joint + 0x93);
        state[i] = SKIP;
        if (id <= HUNTER_JOINT_MAX) {
            U source = BYTE(map + id);
            if (source == 255 || source >= shared || AT(joint + 4) != part + 0x136c)
                continue;
            CALL(GU(0x307120),part + 0x136c, joint);
            state[i] = ANCHORED;
        } else {
            U parent = BYTE(joint + 0x91);
            if (parent != 255 && parent < count)
                state[i] = UNSET;
        }
    }
    for (U i = 0; i < count; ++i) {
        if (state[i] != UNSET) continue;
        U cursor = i, depth = 0;
        while (state[cursor] == UNSET) {
            state[cursor] = VISITING;
            chain[depth++] = (Byte)cursor;
            cursor = BYTE(joints + cursor * JOINT_STRIDE + 0x91);
        }
        bool attached = state[cursor] == ANCHORED;
        while (depth) {
            U index = chain[--depth];
            if (attached)
                CALL(GU(0x94e7b4),part, joints + index * JOINT_STRIDE);
            state[index] = attached ? ANCHORED : SKIP;
        }
    }
}

static void first_armor_draw(U actor, U part) {
    if (!actor) return;
    for (U m = 0; m < 5; ++m) {
        InitialPose *pose = poses + m;
        if (pose->owner != actor) continue;
        if (frame - pose->since > 2) {
            pose->owner = 0;
            continue;
        }
        for (U i = 1; i < 5; ++i) {
            U bit = 1u << i;
            if (!(pose->mask & bit) || AT(actor + 0x2384 + 4*i) != part) continue;
            pose->mask &= ~bit;
            if (!pose->mask) pose->owner = 0;
            if (part_state(actor,i) == PART_READY) seed_armor_pose(actor,part);
            return;
        }
    }
}
