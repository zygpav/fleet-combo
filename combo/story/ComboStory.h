// ComboShip Story mode: the state the two games share on a story file (no randomizer).
//
// A story file is an ordinary Ocarina of Time quest plus an ordinary Majora's Mask save in the same
// slot. Link carries one set of hearts, one wallet and one supply of ammo between the two worlds, and
// the items that exist in both games are owned in both. Each game reads/writes its own save; the
// launcher keeps this record per slot (container "combo.story.shared") and moves it across on every
// hand-off: the game being left exports, the launcher merges, the game being entered applies.
//
// Merge rule: everything that only ever grows (capacity, upgrade tiers, items owned) takes the larger
// of the two values, so a gain in either world reaches the other. Running amounts (current hearts,
// rupees, ammo) come from the game Link just left, because that is where he spent or found them.
#pragma once

#include <stdint.h>

#define COMBO_STORY_SHARED_VERSION 1

// Mask bits for ComboStoryShared::masks (the masks both games have).
enum ComboStoryMask {
    COMBO_STORY_MASK_KEATON = 1 << 0,
    COMBO_STORY_MASK_BUNNY = 1 << 1,
    COMBO_STORY_MASK_GORON = 1 << 2,
    COMBO_STORY_MASK_ZORA = 1 << 3,
    COMBO_STORY_MASK_TRUTH = 1 << 4,
};

typedef struct ComboStoryShared {
    uint32_t version; // COMBO_STORY_SHARED_VERSION, 0 = empty
    // Grow-only (max)
    int16_t healthCapacity; // in 1/16 hearts (0x10 = one heart), both games use the same unit
    uint8_t walletTier;     // 0 = child wallet (99), 1 = 200, 2 = 500
    uint8_t bombBagTier;    // 0 = none, 1..3
    uint8_t quiverTier;     // 0 = none, 1..3
    uint8_t magicTier;      // 0 = none, 1 = single, 2 = double
    uint8_t doubleDefense;  // 0/1
    uint8_t bow;            // 0/1
    uint8_t hookshot;       // 0/1 (OoT's Longshot counts as a Hookshot in Termina)
    uint8_t lens;           // 0/1
    uint8_t fireArrow;      // 0/1
    uint8_t iceArrow;       // 0/1
    uint8_t lightArrow;     // 0/1
    uint8_t masks;          // ComboStoryMask bits
    // Running amounts (taken from the game Link just left)
    int16_t health;
    int16_t rupees;
    uint8_t bombs;
    uint8_t arrows;
    uint8_t sticks;
    uint8_t nuts;
    uint8_t bombchus;
    uint8_t hasAmounts; // 0 until a game has exported once (then the amounts above are real)
} ComboStoryShared;

#ifdef __cplusplus
#include <algorithm>

namespace ComboStory {

// Fold what game `from` just exported into the slot's record.
inline void Merge(ComboStoryShared& into, const ComboStoryShared& from) {
    into.version = COMBO_STORY_SHARED_VERSION;
    into.healthCapacity = std::max(into.healthCapacity, from.healthCapacity);
    into.walletTier = std::max(into.walletTier, from.walletTier);
    into.bombBagTier = std::max(into.bombBagTier, from.bombBagTier);
    into.quiverTier = std::max(into.quiverTier, from.quiverTier);
    into.magicTier = std::max(into.magicTier, from.magicTier);
    into.doubleDefense = std::max(into.doubleDefense, from.doubleDefense);
    into.bow = std::max(into.bow, from.bow);
    into.hookshot = std::max(into.hookshot, from.hookshot);
    into.lens = std::max(into.lens, from.lens);
    into.fireArrow = std::max(into.fireArrow, from.fireArrow);
    into.iceArrow = std::max(into.iceArrow, from.iceArrow);
    into.lightArrow = std::max(into.lightArrow, from.lightArrow);
    into.masks |= from.masks;
    into.health = from.health;
    into.rupees = from.rupees;
    into.bombs = from.bombs;
    into.arrows = from.arrows;
    into.sticks = from.sticks;
    into.nuts = from.nuts;
    into.bombchus = from.bombchus;
    into.hasAmounts = 1;
}

} // namespace ComboStory
#endif
