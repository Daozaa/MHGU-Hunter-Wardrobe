// SPDX-License-Identifier: MIT
// Hunter Wardrobe for Relink, Windows x64. Game thread only. No retained pointers.
#pragma once
#include <stdint.h>
#include "host/mod_native_resources.h"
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
// For Toon-compatible sidecars. Buffer valid during callback only. Return 1 to accept.
typedef int (*HwVisitFn)(void *user,const void *bytes,uint32_t size);
typedef int (*HwVisitV2)(uint32_t index,const char *relative,HwVisitFn fn,void *user);
typedef struct {
    RmInterfaceHeader header;
    HwQueryV1 query;
} HwSelectionService;
