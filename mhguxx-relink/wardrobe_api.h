// SPDX-License-Identifier: MIT
// Hunter Wardrobe for Relink. Selection is queried on the game thread.
#pragma once
#include <stdint.h>
#include "host/wardrobe_assets.h"
enum {
    HW_SAVE_CARD=1, HW_QUEST=2, HW_DRAWN=4, HW_WAIST_HIDDEN=8, HW_SWITCHING=16,
    HW_LEGACY_NRO=32, HW_HIDE_SHEATHED=64, HW_EXPRESSION=128, HW_VOICE=256,
    HW_WEAPON_NRO_ACTIVE=512, HW_OUTFIT_NRO_ACTIVE=1024
};
typedef struct {
    uint32_t size, abi, flags, weapon_kind;  // GU w00..w14, UINT32_MAX if absent
    uint32_t weapon_model, weapon_key, outfit_key, mount_mode;
    char weapon_tag[64], outfit_tag[64]; // optional author ID from nativeNX/wardrobe_id.txt
} HwSelectionV1;
// 1 = current requested appearance, 0 = no local actor, -1 = invalid arguments.
// This is a selection snapshot, not a guarantee of GPU visibility or asset readiness.
typedef int (*HwQueryV1)(HwSelectionV1 *out, uint32_t capacity);
typedef struct {
    RmInterfaceHeader header;
    HwQueryV1 query;
} HwSelectionService;

// Optional game-thread services. Both providers are independently installable.
// free-transmog / transmog.editor, ABI 1. Only the local housekeeper editor.
enum {
    FT_OPEN=1, FT_ARMOR=2, FT_WEAPON=4, FT_CAT_1=8, FT_CAT_2=16
};
typedef struct {
    RmInterfaceHeader header;
    uint32_t (*state)(void);
} FtEditorService;

// hunter-wardrobe / wardrobe.coverage, ABI 1. These are requested parts;
// during a swap the old model may still be attached. Slot bits 0..4 are
// body, arms, waist, legs, head. Bit 7 covers a weapon and its scabbard,
// never an insect. Palico seats use bits 0 and 4 only. No borrowed pointers.
typedef struct {
    uint32_t size, abi, flags, weapon_kind; // same flags as HwSelectionV1
    uint32_t hunter_mask, hide_mode;       // 0 off, 1 sheathed, 2 always
    uint32_t palico_mask[2], suspended;    // actually released FT_* groups
} HwCoverageV1;
typedef struct {
    RmInterfaceHeader header;
    // As in hw_query_v1. On 0, only the global hide mode can apply.
    int (*query)(HwCoverageV1 *out, uint32_t capacity);
} HwCoverageService;
