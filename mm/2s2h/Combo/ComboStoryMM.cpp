// ComboShip Story mode, Majora's Mask side: the shared record (combo/story/ComboStory.h), the story save,
// and Song of Soaring as the way back to Hyrule.
#ifdef COMBO_BUILD

#include "story/ComboStory.h"
#include "ComboExport.h"
#include "2s2h/BenPort.h"
#include "2s2h/CustomMessage/CustomMessage.h"
#include "2s2h/GameInteractor/GameInteractor.h"
#include "2s2h/SaveManager/SaveManager.h"
#include <libultraship/libultraship.h>
#include <algorithm>
#include <string>

extern "C" {
#include <variables.h>
#include <functions.h>
#include <macros.h>
#include <z64ocarina.h>
s32 Map_CurRoomHasMapI(PlayState* play);
void Combo_MMOpenOwlMap(PlayState* play);
void Combo_RequestCrossSwitch(int ootEntrance);
extern u32 sOcarinaAvailableSongFlags;
void Kaleido_LoadItemNameStatic(void** segment, u32 texIndex);

}

// 1 = the slot being played is a story file. Pushed by the launcher before every MM boot/resume.
extern "C" int gComboStoryMode = 0;

namespace {

ComboStoryShared sPending = {};
bool sHasPending = false;
unsigned char sPlayerName[8] = { 0x3E, 0x3E, 0x3E, 0x3E, 0x3E, 0x3E, 0x3E, 0x3E };

int Clamp(int value, int lo, int hi) {
    return std::max(lo, std::min(hi, value));
}

bool Has(u8 item) {
    return INV_CONTENT(item) == item;
}

void Give(u8 item) {
    gSaveContext.save.saveInfo.inventory.items[SLOT(item)] = item;
}

struct MaskBit {
    u8 item;
    uint8_t bit;
};
const MaskBit kMasks[] = {
    { ITEM_MASK_KEATON, COMBO_STORY_MASK_KEATON }, { ITEM_MASK_BUNNY, COMBO_STORY_MASK_BUNNY },
    { ITEM_MASK_GORON, COMBO_STORY_MASK_GORON },   { ITEM_MASK_ZORA, COMBO_STORY_MASK_ZORA },
    { ITEM_MASK_TRUTH, COMBO_STORY_MASK_TRUTH },
};

void StoryApply(const ComboStoryShared& s) {
    if (s.version == 0) {
        return;
    }
    auto& pd = gSaveContext.save.saveInfo.playerData;
    auto& inv = gSaveContext.save.saveInfo.inventory;
    pd.healthCapacity = (s16)Clamp(std::max<int>(pd.healthCapacity, s.healthCapacity), 0x30, 0x140);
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
    if (s.bow && CUR_UPG_VALUE(UPG_QUIVER) < std::max<int>(s.quiverTier, 1)) {
        Inventory_ChangeUpgrade(UPG_QUIVER, std::max<int>(s.quiverTier, 1));
    }
    const bool hadMagic = pd.isMagicAcquired;
    if (s.magicTier >= 1) {
        pd.isMagicAcquired = true;
    }
    if (s.magicTier >= 2) {
        pd.isDoubleMagicAcquired = true;
    }
    if (!hadMagic && pd.isMagicAcquired) {
        pd.magic = pd.isDoubleMagicAcquired ? 0x60 : 0x30; // a new meter starts full, like OoT's fairy
    }
    if (s.doubleDefense && !pd.doubleDefense) {
        pd.doubleDefense = true;
        inv.defenseHearts = 20;
    }
    if (s.hookshot && !Has(ITEM_HOOKSHOT)) {
        Give(ITEM_HOOKSHOT);
    }
    if (s.lens && !Has(ITEM_LENS_OF_TRUTH)) {
        Give(ITEM_LENS_OF_TRUTH);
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
    for (const MaskBit& m : kMasks) {
        if ((s.masks & m.bit) && !Has(m.item)) {
            Give(m.item);
        }
    }
    if (!s.hasAmounts) {
        return;
    }
    pd.health = (s16)Clamp(s.health, 0x10, pd.healthCapacity);
    pd.rupees = (s16)Clamp(s.rupees, 0, CUR_CAPACITY(UPG_WALLET));
    if (Has(ITEM_BOMB)) {
        AMMO(ITEM_BOMB) = (s8)Clamp(s.bombs, 0, CUR_CAPACITY(UPG_BOMB_BAG));
    }
    if (Has(ITEM_BOW)) {
        AMMO(ITEM_BOW) = (s8)Clamp(s.arrows, 0, CUR_CAPACITY(UPG_QUIVER));
    }
    // Sticks and nuts: Termina has its own bags for these, so they only carry over once Link has one.
    if (Has(ITEM_DEKU_STICK)) {
        AMMO(ITEM_DEKU_STICK) = (s8)Clamp(s.sticks, 0, std::max<int>(CUR_CAPACITY(UPG_DEKU_STICKS), 10));
    }
    if (Has(ITEM_DEKU_NUT)) {
        AMMO(ITEM_DEKU_NUT) = (s8)Clamp(s.nuts, 0, std::max<int>(CUR_CAPACITY(UPG_DEKU_NUTS), 20));
    }
    if (Has(ITEM_BOMBCHU)) {
        AMMO(ITEM_BOMBCHU) = (s8)Clamp(s.bombchus, 0, CUR_CAPACITY(UPG_BOMB_BAG));
    }
}

// --- Song of Soaring: the way back to Hyrule ---------------------------------------------------------

enum SoarState { SOAR_IDLE, SOAR_ASK_HYRULE, SOAR_ASK_WHERE };
SoarState sSoar = SOAR_IDLE;

bool KnowsSoaring() {
    return CHECK_QUEST_ITEM(QUEST_SONG_SOARING);
}

bool CanReturnToHyrule() {
    // Human Link (or any form) carrying the Ocarina of Time. During the first cycle Skull Kid has it.
    return gComboStoryMode && Has(ITEM_OCARINA_OF_TIME);
}

void RegisterStoryHooks() {
    // With the ocarina back, the Song of Soaring always plays, learned or not: it is the way home.
    // The Termina wall (En_Gakufu) keeps its own tune.
    GameInteractor::Instance->RegisterGameHookForID<GameInteractor::ShouldVanillaBehavior>(
        VB_SONG_AVAILABLE_TO_PLAY, [](GIVanillaBehavior, bool* should, va_list originalArgs) {
            va_list args;
            va_copy(args, originalArgs);
            uint8_t* songIndex = va_arg(args, uint8_t*);
            va_end(args);
            if (*songIndex == OCARINA_SONG_SOARING && !*should && CanReturnToHyrule() &&
                !(sOcarinaAvailableSongFlags & (1 << OCARINA_SONG_TERMINA_WALL))) {
                *should = true;
            }
        });

    // The prompt's answer.
    GameInteractor::Instance->RegisterGameHookForID<GameInteractor::ShouldVanillaBehavior>(
        VB_MSG_CAPTURE_MSGMODE_TEXT_DONE, [](GIVanillaBehavior, bool* should, va_list) {
            if (sSoar == SOAR_IDLE || gPlayState == nullptr ||
                gPlayState->msgCtx.ocarinaMode != OCARINA_MODE_PROCESS_RESTRICTED_SONG) {
                return;
            }
            *should = true;
            Input* input = CONTROLLER1(&gPlayState->state);
            const bool pressedA = CHECK_BTN_ALL(input->press.button, BTN_A);
            const bool pressedB = CHECK_BTN_ALL(input->press.button, BTN_B);
            if (!pressedA && !pressedB) {
                return;
            }
            const SoarState state = sSoar;
            const int choice = pressedA ? gPlayState->msgCtx.choiceIndex : -1;
            sSoar = SOAR_IDLE;
            Audio_PlaySfx(NA_SE_SY_DECIDE);
            if (state == SOAR_ASK_WHERE && choice == 0) {
                Combo_MMOpenOwlMap(gPlayState); // closes the box itself
                return;
            }
            Message_CloseTextbox(gPlayState);
            gPlayState->msgCtx.ocarinaMode = OCARINA_MODE_END;
            const bool hyrule = (state == SOAR_ASK_HYRULE && choice == 0) || (state == SOAR_ASK_WHERE && choice == 1);
            if (hyrule) {
                // Persist + switch on the next OnGameStateMainStart; the launcher picks the arrival
                // (where Link left Hyrule).
                Combo_RequestCrossSwitch(-1);
            }
        });

    GameInteractor::Instance->RegisterGameHookForID<GameInteractor::OnOpenText>(
        0x1B95, [](u16* textId, bool* loadFromMessageTable) {
            if (sSoar == SOAR_IDLE || gPlayState == nullptr) {
                return;
            }
            CustomMessage::Entry entry;
            entry.nextMessageID = 0x1B95;
            if (sSoar == SOAR_ASK_WHERE) {
                entry.msg = "Where will you soar?\x11\xC3Termina\x11Hyrule\x11Stay here";
            } else {
                entry.msg = "Travel to %gHyrule%w?\x11\x02\x11\xC2Yes\x11No";
            }
            CustomMessage::LoadCustomMessageIntoFont(entry);
            *loadFromMessageTable = false;
        });
}

} // namespace

// z_message.c, Song of Soaring branch of MSGMODE_TEXT_CLOSING. True = handled here (the vanilla branch
// is skipped this frame).
extern "C" int Combo_MMStorySoaringIntercept(PlayState* play) {
    if (!CanReturnToHyrule()) {
        return 0;
    }
    if (play->interfaceCtx.restrictions.songOfSoaring != 0 || Map_CurRoomHasMapI(play) ||
        play->sceneId == SCENE_SECOM || play->msgCtx.ocarinaSongEffectActive) {
        return 0; // vanilla refusal / wait
    }
    const bool owlMap = KnowsSoaring() && gSaveContext.save.saveInfo.playerData.owlActivationFlags != 0;
    sSoar = owlMap ? SOAR_ASK_WHERE : SOAR_ASK_HYRULE;
    Message_StartTextbox(play, 0x1B95, NULL);
    play->msgCtx.ocarinaMode = OCARINA_MODE_PROCESS_RESTRICTED_SONG;
    return 1;
}

extern "C" COMBO_EXPORT void MM_SetStoryMode(int on) {
    gComboStoryMode = on ? 1 : 0;
    static bool sHooked = false;
    if (on && !sHooked) {
        sHooked = true;
        RegisterStoryHooks();
    }
    sSoar = SOAR_IDLE;
}

extern "C" COMBO_EXPORT void MM_SetStoryPlayerName(const unsigned char* name8) {
    if (name8 == nullptr) {
        return;
    }
    for (int i = 0; i < 8; i++) {
        sPlayerName[i] = (name8[i] <= 0x3F) ? name8[i] : 0x3E; // same font codes in both games
    }
}

extern "C" COMBO_EXPORT void MM_StoryExport(ComboStoryShared* out) {
    if (out == nullptr) {
        return;
    }
    const auto& pd = gSaveContext.save.saveInfo.playerData;
    ComboStoryShared s = {};
    s.version = COMBO_STORY_SHARED_VERSION;
    s.healthCapacity = pd.healthCapacity;
    s.walletTier = (uint8_t)std::min<int>(CUR_UPG_VALUE(UPG_WALLET), 2);
    s.bombBagTier = (uint8_t)CUR_UPG_VALUE(UPG_BOMB_BAG);
    s.quiverTier = (uint8_t)CUR_UPG_VALUE(UPG_QUIVER);
    s.magicTier = (uint8_t)((pd.isMagicAcquired ? 1 : 0) + (pd.isDoubleMagicAcquired ? 1 : 0));
    s.doubleDefense = pd.doubleDefense ? 1 : 0;
    s.bow = Has(ITEM_BOW) ? 1 : 0;
    s.hookshot = Has(ITEM_HOOKSHOT) ? 1 : 0;
    s.lens = Has(ITEM_LENS_OF_TRUTH) ? 1 : 0;
    s.fireArrow = Has(ITEM_ARROW_FIRE) ? 1 : 0;
    s.iceArrow = Has(ITEM_ARROW_ICE) ? 1 : 0;
    s.lightArrow = Has(ITEM_ARROW_LIGHT) ? 1 : 0;
    for (const MaskBit& m : kMasks) {
        if (Has(m.item)) {
            s.masks |= m.bit;
        }
    }
    s.health = pd.health;
    s.rupees = pd.rupees;
    s.bombs = (uint8_t)std::max<int>(AMMO(ITEM_BOMB), 0);
    s.arrows = (uint8_t)std::max<int>(AMMO(ITEM_BOW), 0);
    s.sticks = (uint8_t)std::max<int>(AMMO(ITEM_DEKU_STICK), 0);
    s.nuts = (uint8_t)std::max<int>(AMMO(ITEM_DEKU_NUT), 0);
    s.bombchus = (uint8_t)std::max<int>(AMMO(ITEM_BOMBCHU), 0);
    s.hasAmounts = 1;
    *out = s;
}

extern "C" COMBO_EXPORT void MM_StorySetPending(const ComboStoryShared* rec) {
    if (rec == nullptr || rec->version == 0) {
        sHasPending = false;
        return;
    }
    sPending = *rec;
    sHasPending = true;
}

// title_setup.c, story entry: after the slot's save is in gSaveContext.
extern "C" void Combo_MMStoryApplyPending(void) {
    // One name for both files: keep the MM save's name in step with the OoT file's.
    bool named = false;
    for (int i = 0; i < 8; i++) {
        named = named || sPlayerName[i] != 0x3E;
    }
    if (gComboStoryMode && named) {
        for (int i = 0; i < 8; i++) {
            gSaveContext.save.saveInfo.playerData.playerName[i] = sPlayerName[i];
        }
    }
    if (gComboStoryMode && sHasPending) {
        StoryApply(sPending);
    }
    sHasPending = false;
}

// title_setup.c, story entry when the slot has no MM save yet: Link's first trip to Termina. A plain
// Majora's Mask new file — the opening in the Lost Woods plays, and the first cycle is the real one.
extern "C" void Combo_MMStoryCreateSave(int fileNum) {
    Sram_InitNewSave();
    gSaveContext.fileNum = (s16)fileNum;
    auto& pd = gSaveContext.save.saveInfo.playerData;
    for (int i = 0; i < 8; i++) {
        pd.playerName[i] = sPlayerName[i];
    }
    const char newf[6] = { 'Z', 'E', 'L', 'D', 'A', '3' };
    for (int i = 0; i < 6; i++) {
        pd.newf[i] = newf[i];
    }
    gSaveContext.save.entrance = ENTRANCE(CUTSCENE, 0);
    gSaveContext.save.cutsceneIndex = 0;
    gSaveContext.save.shipSaveInfo.saveType = SAVETYPE_VANILLA;
    // No OnSaveInit: its only listener is the randomizer's file setup, which a story save must not get.
    SaveManager_SaveCurrentForCombo();
}

// --- What Hyrule's pause menu shows on its Termina side (soh ComboForeignPage.cpp) -----------------------

// The whole 48-slot inventory (24 items, then 24 masks) of the save in gSaveContext. The launcher only
// calls this while this slot's save is the resident one.
extern "C" COMBO_EXPORT int MM_StoryInventory(unsigned char* out48) {
    if (out48 == nullptr || gSaveContext.fileNum > 2) {
        return 0;
    }
    for (int i = 0; i < 48; i++) {
        out48[i] = gSaveContext.save.saveInfo.inventory.items[i];
    }
    return 1;
}

// Majora's Mask's 32x32 RGBA32 icon for an item ("__OTR__icon_item_static_yar/...").
extern "C" COMBO_EXPORT const char* MM_ItemIconPath(int item) {
    if (item < 0 || item >= ITEM_MASK_GIANT + 1) {
        return nullptr;
    }
    return (const char*)gItemIcons[item];
}

// Majora's Mask's IA4 128x16 item name (English) for the info panel.
extern "C" COMBO_EXPORT const char* MM_ItemNamePath(int item) {
    if (item < 0 || item >= ITEM_MASK_GIANT + 1) {
        return nullptr;
    }
    void* path = nullptr;
    Kaleido_LoadItemNameStatic(&path, (u32)item);
    return (const char*)path;
}

// The display list Majora's Mask draws a mask with on Link's head (D_801C0B20 in z_player_lib.c), by item id,
// so Hyrule can draw the masks it has no model of its own for.
extern "C" const char* D_801C0B20[];
extern "C" u8 Player_MaskIdToItemId(s32 maskIdMinusOne);

extern "C" COMBO_EXPORT const char* MM_MaskDLPath(int item) {
    for (int i = 0; i < 24; i++) {
        if (Player_MaskIdToItemId(i) == item) {
            return D_801C0B20[i];
        }
    }
    return nullptr;
}

#endif // COMBO_BUILD
