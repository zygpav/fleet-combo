// ComboShip Story mode, OoT side: what a story file shares with Majora's Mask (see combo/story/ComboStory.h),
// and the launcher-facing switches (story on/off for the loaded slot, where Link left Hyrule).
#ifdef COMBO_BUILD
#include "story/ComboStory.h"
#include "ComboExport.h"
#include <libultraship/libultraship.h>
#include <algorithm>

extern "C" {
#include "z64.h"
#include "macros.h"
#include "functions.h"
#include "variables.h"
}

// Read by the story features (Song of Soaring travel, portals). Pushed by the launcher whenever a slot
// is bound: 1 = the loaded file is a story file.
extern "C" int gComboStoryMode = 0;

namespace {

ComboStoryShared sPending = {};
bool sHasPending = false;

int Clamp(int value, int lo, int hi) {
    return std::max(lo, std::min(hi, value));
}

bool Has(u8 item) {
    return INV_CONTENT(item) != ITEM_NONE;
}

void Give(u8 item) {
    gSaveContext.inventory.items[SLOT(item)] = item;
}

} // namespace

extern "C" COMBO_EXPORT void SOH_SetStoryMode(int on) {
    gComboStoryMode = on ? 1 : 0;
}

extern "C" COMBO_EXPORT int SOH_IsCurrentSaveRando(void) {
    return IS_RANDO ? 1 : 0;
}

// Where Link stood when he left Hyrule: the entrance of the scene he was in (his respawn point there).
extern "C" COMBO_EXPORT int SOH_StoryDepartureEntrance(void) {
    if (gSaveContext.fileNum > 2) {
        return -1;
    }
    return gSaveContext.entranceIndex;
}

// The loaded file's name (8 font codes), for the matching Majora's Mask save.
extern "C" COMBO_EXPORT void SOH_StoryPlayerName(unsigned char* out8) {
    if (out8 == nullptr) {
        return;
    }
    // SoH keeps file names in its NES font codes (A = 0xAB, a = 0xC5, 0 = 0xA1, space = 0xDF); Majora's
    // Mask uses 0-9 = 0x00, A-Z = 0x0A, a-z = 0x24, space = 0x3E.
    for (int i = 0; i < 8; i++) {
        const unsigned char c = (unsigned char)gSaveContext.playerName[i];
        unsigned char mm = 0x3E;
        if (c <= 0x3F) {
            mm = c; // already in the shared low range
        } else if (c >= 0xA1 && c <= 0xAA) {
            mm = (unsigned char)(c - 0xA1);
        } else if (c >= 0xAB && c <= 0xC4) {
            mm = (unsigned char)(c - 0xAB + 0x0A);
        } else if (c >= 0xC5 && c <= 0xDE) {
            mm = (unsigned char)(c - 0xC5 + 0x24);
        }
        out8[i] = mm;
    }
}

extern "C" COMBO_EXPORT void SOH_StoryExport(ComboStoryShared* out) {
    if (out == nullptr) {
        return;
    }
    ComboStoryShared s = {};
    s.version = COMBO_STORY_SHARED_VERSION;
    s.healthCapacity = gSaveContext.healthCapacity;
    s.walletTier = (uint8_t)std::min<int>(CUR_UPG_VALUE(UPG_WALLET), 2);
    s.bombBagTier = (uint8_t)CUR_UPG_VALUE(UPG_BOMB_BAG);
    s.quiverTier = (uint8_t)CUR_UPG_VALUE(UPG_QUIVER);
    s.magicTier = (uint8_t)(gSaveContext.isMagicAcquired + gSaveContext.isDoubleMagicAcquired);
    s.doubleDefense = gSaveContext.isDoubleDefenseAcquired ? 1 : 0;
    s.bow = Has(ITEM_BOW) ? 1 : 0;
    s.hookshot = Has(ITEM_HOOKSHOT) ? 1 : 0; // the slot holds the Longshot once upgraded
    s.lens = Has(ITEM_LENS) ? 1 : 0;
    s.fireArrow = Has(ITEM_ARROW_FIRE) ? 1 : 0;
    s.iceArrow = Has(ITEM_ARROW_ICE) ? 1 : 0;
    s.lightArrow = Has(ITEM_ARROW_LIGHT) ? 1 : 0;
    s.health = gSaveContext.health;
    s.rupees = gSaveContext.rupees;
    s.bombs = (uint8_t)AMMO(ITEM_BOMB);
    s.arrows = (uint8_t)AMMO(ITEM_BOW);
    s.sticks = (uint8_t)AMMO(ITEM_STICK);
    s.nuts = (uint8_t)AMMO(ITEM_NUT);
    s.bombchus = (uint8_t)AMMO(ITEM_BOMBCHU);
    s.hasAmounts = 1;
    *out = s;
}

// Apply the shared record to the loaded OoT save. Grow-only values only ever raise what OoT has;
// amounts are set (clamped to what OoT can carry).
static void StoryApply(const ComboStoryShared& s) {
    if (s.version == 0) {
        return;
    }
    const int capacity = Clamp(std::max<int>(gSaveContext.healthCapacity, s.healthCapacity), 0x30, 0x140);
    gSaveContext.healthCapacity = capacity;
    if (CUR_UPG_VALUE(UPG_WALLET) < s.walletTier) {
        Inventory_ChangeUpgrade(UPG_WALLET, s.walletTier);
    }
    if (CUR_UPG_VALUE(UPG_BOMB_BAG) < s.bombBagTier) {
        Inventory_ChangeUpgrade(UPG_BOMB_BAG, s.bombBagTier);
    }
    if (s.bombBagTier > 0 && !Has(ITEM_BOMB)) {
        Give(ITEM_BOMB);
    }
    if (s.bow && !Has(ITEM_BOW)) {
        Give(ITEM_BOW);
    }
    if (CUR_UPG_VALUE(UPG_QUIVER) < std::max<int>(s.quiverTier, s.bow ? 1 : 0)) {
        Inventory_ChangeUpgrade(UPG_QUIVER, std::max<int>(s.quiverTier, 1));
    }
    const bool hadMagic = gSaveContext.isMagicAcquired;
    if (s.magicTier >= 1) {
        gSaveContext.isMagicAcquired = true;
    }
    if (s.magicTier >= 2) {
        gSaveContext.isDoubleMagicAcquired = true;
    }
    if (!hadMagic && gSaveContext.isMagicAcquired) {
        // A meter gained in Termina arrives full (TitleSetup already staged the refill target).
        gSaveContext.magic = gSaveContext.isDoubleMagicAcquired ? 0x60 : 0x30;
        gSaveContext.magicFillTarget = gSaveContext.magic;
    }
    if (s.doubleDefense && !gSaveContext.isDoubleDefenseAcquired) {
        gSaveContext.isDoubleDefenseAcquired = true;
        gSaveContext.inventory.defenseHearts = 20;
    }
    if (s.hookshot && !Has(ITEM_HOOKSHOT)) {
        Give(ITEM_HOOKSHOT);
    }
    if (s.lens && !Has(ITEM_LENS)) {
        Give(ITEM_LENS);
    }
    if (s.fireArrow && !Has(ITEM_ARROW_FIRE)) {
        Give(ITEM_ARROW_FIRE);
    }
    if (s.iceArrow && !Has(ITEM_ARROW_ICE)) {
        Give(ITEM_ARROW_ICE);
    }
    if (s.lightArrow && !Has(ITEM_ARROW_LIGHT)) {
        Give(ITEM_ARROW_LIGHT);
    }
    if (!s.hasAmounts) {
        return;
    }
    gSaveContext.health = (s16)Clamp(s.health, 0x10, capacity);
    gSaveContext.rupees = (s16)Clamp(s.rupees, 0, CUR_CAPACITY(UPG_WALLET));
    if (Has(ITEM_BOMB)) {
        AMMO(ITEM_BOMB) = (s8)Clamp(s.bombs, 0, CUR_CAPACITY(UPG_BOMB_BAG));
    }
    if (Has(ITEM_BOW)) {
        AMMO(ITEM_BOW) = (s8)Clamp(s.arrows, 0, CUR_CAPACITY(UPG_QUIVER));
    }
    if (Has(ITEM_STICK)) {
        AMMO(ITEM_STICK) = (s8)Clamp(s.sticks, 0, CUR_CAPACITY(UPG_STICKS));
    }
    if (Has(ITEM_NUT)) {
        AMMO(ITEM_NUT) = (s8)Clamp(s.nuts, 0, CUR_CAPACITY(UPG_NUTS));
    }
    if (Has(ITEM_BOMBCHU)) {
        AMMO(ITEM_BOMBCHU) = (s8)Clamp(s.bombchus, 0, 50);
    }
}

// The launcher hands over the record before OoT is resumed; TitleSetup applies it once the save is open.
extern "C" COMBO_EXPORT void SOH_StorySetPending(const ComboStoryShared* s) {
    if (s == nullptr) {
        sHasPending = false;
        return;
    }
    sPending = *s;
    sHasPending = true;
}

extern "C" void Combo_StoryApplyPending(void) {
    if (!sHasPending) {
        return;
    }
    sHasPending = false;
    if (gComboStoryMode) {
        StoryApply(sPending);
    }
}

// Story files hold any ocarina: the first one Link gets is Saria's Fairy Ocarina.
extern "C" int Combo_StoryHasOcarina(void) {
    return Has(ITEM_OCARINA_FAIRY) ? 1 : 0; // the slot holds the Ocarina of Time once upgraded
}
#endif
