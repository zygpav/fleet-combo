// ComboShip Story mode: the "Termina" side of Hyrule's Select Item page.
//
// On a story file, L (Z with the GameCube page switcher) flips the Select Item page between Link's
// Hyrule items and what he carries from Termina: Majora's Mask's own items (Powder Keg, Pictograph Box,
// Great Fairy's Sword, the three trade slots) on the top row, and the 24 masks below, in the mask page's
// order. The icons and names are Majora's Mask's, drawn from mm.o2r inside a combo resource bracket.
//
// What Link owns comes from the slot's Majora's Mask save (resident in 2ship) through a provider the
// launcher hands in (SOH_SetForeignProvider). Items that don't work in Hyrule yet are drawn greyed;
// choosing one plays the refusal sound.
#ifdef COMBO_BUILD

#include "ComboExport.h"
#include <libultraship/libultraship.h>
#include <algorithm>
#include <cstring>
#include <string>
#include <unordered_map>
#include "soh/Enhancements/game-interactor/GameInteractor_Hooks.h"

extern "C" {
#include "z64.h"
#include "macros.h"
#include "functions.h"
#include "variables.h"
#include "overlays/misc/ovl_kaleido_scope/z_kaleido_scope.h"
#include "textures/parameter_static/parameter_static.h"
extern int gComboStoryMode;
int Combo_PowderKegReady(void);
int Combo_PowderKegPending(void);
void Combo_PowderKegEnsureHooks(void);
int Combo_GfsAssign(PlayState* play, int btn);
int Combo_GfsAssigned(void);
int Combo_GfsGetButton(void);
void Combo_GfsSetButton(int btn);
void Combo_GfsEnsureHooks(void);
int Combo_PictoAssign(PlayState* play, int btn);
int Combo_PictoAssigned(void);
int Combo_PictoGetButton(void);
void Combo_PictoSetButton(int btn);
void Combo_PictoEnsureHooks(void);
int Combo_StoryEraGet(void);
void Combo_StoryEraSet(int era);
void Combo_StoryTimeEnsureHooks(void);
}

namespace {

typedef int (*FnInventory)(unsigned char* out48);
typedef const char* (*FnPath)(int item);

FnInventory sInventory = nullptr;
FnPath sIconPath = nullptr;
FnPath sNamePath = nullptr;

constexpr int kCols = 6;
constexpr int kRows = 5;
constexpr int kSlots = kCols * kRows;
constexpr int kIcon = 24;    // drawn size (the 32x32 icon scaled down so five rows fit the page)
constexpr int kStepX = 32;   // same column pitch as the Hyrule page
constexpr int kStepY = 26;
constexpr int kLeft = -96;   // page-local, like pauseCtx->itemVtx
constexpr int kTop = 64;

// Majora's Mask inventory slots shown on the top row (SLOT_* in mm/include/z64item.h).
constexpr int kTopRowSlots[kCols] = {
    0x0C, // SLOT_POWDER_KEG
    0x0D, // SLOT_PICTOGRAPH_BOX
    0x10, // SLOT_SWORD_GREAT_FAIRY
    0x05, // SLOT_TRADE_DEED
    0x0B, // SLOT_TRADE_KEY_MAMA
    0x11, // SLOT_TRADE_COUPLE
};
constexpr int kMaskSlotBase = 0x18; // SLOT_MASK_POSTMAN: the 24 masks follow in mask-page order
constexpr unsigned char kItemNone = 0xFF;

bool sActive = false;
int sCursor = 0;
unsigned char sInv[48];
bool sInvValid = false;

int SlotItem(int slot) {
    if (!sInvValid || slot < 0 || slot >= kSlots) {
        return kItemNone;
    }
    const int row = slot / kCols;
    const int col = slot % kCols;
    const int invSlot = (row == 0) ? kTopRowSlots[col] : (kMaskSlotBase + (row - 1) * kCols + col);
    return sInv[invSlot];
}

// --- Termina's masks worn in Hyrule ---------------------------------------------------------------------
// Majora's Mask item ids (mm/include/z64item.h): the 24 masks run ITEM_MASK_DEKU (0x32)..ITEM_MASK_GIANT (0x49).
constexpr int kMMMaskFirst = 0x32;
constexpr int kMMMaskLast = 0x49;

FnPath sMaskDLPath = nullptr;
int sDrawnMask = kItemNone; // the Termina mask on Link's face

// Masks both games have become Hyrule's own mask, with everything OoT does with it.
int HyruleMaskFor(int mmItem) {
    switch (mmItem) {
        case 0x3A: return PLAYER_MASK_KEATON;
        case 0x39: return PLAYER_MASK_BUNNY;
        case 0x36: return PLAYER_MASK_TRUTH;
        default: return PLAYER_MASK_NONE;
    }
}

bool IsMask(int mmItem) {
    return mmItem >= kMMMaskFirst && mmItem <= kMMMaskLast;
}

constexpr int kMMPowderKeg = 0x0C; // ITEM_POWDER_KEG
constexpr int kMMGreatFairySword = 0x10; // ITEM_SWORD_GREAT_FAIRY
constexpr int kMMPictoBox = 0x0D;         // ITEM_PICTOGRAPH_BOX

// What works in Hyrule so far: the Powder Keg, and wearing the masks (child Link only; adult Link has no
// mask fit).
bool UsableHere(int mmItem) {
    if (mmItem == kMMPowderKeg) {
        return true;
    }
    if (mmItem == kMMGreatFairySword) {
        return !LINK_IS_ADULT; // goes on a C button
    }
    if (mmItem == kMMPictoBox) {
        return true; // goes on a C button
    }
    return IsMask(mmItem) && !LINK_IS_ADULT &&
           (HyruleMaskFor(mmItem) != PLAYER_MASK_NONE || sMaskDLPath != nullptr);
}

bool IsWorn(PlayState* play, int mmItem) {
    if (mmItem == kMMGreatFairySword) {
        return Combo_GfsAssigned() != 0;
    }
    if (mmItem == kMMPictoBox) {
        return Combo_PictoAssigned() != 0;
    }
    if (!IsMask(mmItem) || sDrawnMask != mmItem) {
        return false;
    }
    const int hyrule = HyruleMaskFor(mmItem);
    if (hyrule == PLAYER_MASK_NONE) {
        return true;
    }
    Player* player = GET_PLAYER(play);
    return player != nullptr && player->currentMask == hyrule;
}

// A on a mask: put it on, or take it off if Link is wearing it.
void WearMask(PlayState* play, int mmItem) {
    Player* player = GET_PLAYER(play);
    if (player == nullptr) {
        return;
    }
    if (IsWorn(play, mmItem)) {
        player->currentMask = PLAYER_MASK_NONE;
        sDrawnMask = kItemNone;
    } else {
        player->currentMask = HyruleMaskFor(mmItem); // NONE for a mask drawn from Termina's model
        sDrawnMask = mmItem;
    }
    gSaveContext.ship.maskMemory = player->currentMask;
}

void Refresh() {
    sInvValid = sInventory != nullptr && sInventory(sInv) != 0;
}

void SetQuad(Vtx* v, int x, int y, int w, int h, int texW, int texH) {
    for (int i = 0; i < 4; i++) {
        v[i].v.ob[2] = 0;
        v[i].v.flag = 0;
        v[i].v.tc[0] = v[i].v.tc[1] = 0;
        v[i].v.cn[0] = v[i].v.cn[1] = v[i].v.cn[2] = v[i].v.cn[3] = 255;
    }
    v[0].v.ob[0] = v[2].v.ob[0] = x;
    v[1].v.ob[0] = v[3].v.ob[0] = x + w;
    v[0].v.ob[1] = v[1].v.ob[1] = y;
    v[2].v.ob[1] = v[3].v.ob[1] = y - h;
    v[1].v.tc[0] = v[3].v.tc[0] = texW << 5;
    v[2].v.tc[1] = v[3].v.tc[1] = texH << 5;
}

void SlotPos(PauseContext* pauseCtx, int slot, int* x, int* y) {
    *x = kLeft + (slot % kCols) * kStepX + (kStepX - kIcon) / 2;
    *y = kTop - (slot / kCols) * kStepY + pauseCtx->offsetY;
}

void UpdateCursor(PlayState* play) {
    PauseContext* pauseCtx = &play->pauseCtx;
    Input* input = &play->state.input[0];
    const int old = sCursor;
    int col = sCursor % kCols;
    int row = sCursor / kCols;

    if (pauseCtx->cursorSpecialPos == PAUSE_CURSOR_PAGE_LEFT) {
        if (pauseCtx->stickRelX > 30) {
            pauseCtx->cursorSpecialPos = 0;
            pauseCtx->nameDisplayTimer = 0;
            sCursor = row * kCols;
            Audio_PlaySfxGeneral(NA_SE_SY_CURSOR, &gSfxDefaultPos, 4, &gSfxDefaultFreqAndVolScale,
                                 &gSfxDefaultFreqAndVolScale, &gSfxDefaultReverb);
        }
        return;
    }
    if (pauseCtx->cursorSpecialPos == PAUSE_CURSOR_PAGE_RIGHT) {
        if (pauseCtx->stickRelX < -30) {
            pauseCtx->cursorSpecialPos = 0;
            pauseCtx->nameDisplayTimer = 0;
            sCursor = row * kCols + kCols - 1;
            Audio_PlaySfxGeneral(NA_SE_SY_CURSOR, &gSfxDefaultPos, 4, &gSfxDefaultFreqAndVolScale,
                                 &gSfxDefaultFreqAndVolScale, &gSfxDefaultReverb);
        }
        return;
    }

    if (pauseCtx->stickRelX < -30) {
        if (col == 0) {
            KaleidoScope_MoveCursorToSpecialPos(play, PAUSE_CURSOR_PAGE_LEFT);
            return;
        }
        col--;
    } else if (pauseCtx->stickRelX > 30) {
        if (col == kCols - 1) {
            KaleidoScope_MoveCursorToSpecialPos(play, PAUSE_CURSOR_PAGE_RIGHT);
            return;
        }
        col++;
    }
    if (pauseCtx->stickRelY > 30) {
        row = (row + kRows - 1) % kRows;
    } else if (pauseCtx->stickRelY < -30) {
        row = (row + 1) % kRows;
    }
    sCursor = row * kCols + col;
    if (sCursor != old) {
        pauseCtx->nameDisplayTimer = 0;
        Audio_PlaySfxGeneral(NA_SE_SY_CURSOR, &gSfxDefaultPos, 4, &gSfxDefaultFreqAndVolScale,
                             &gSfxDefaultFreqAndVolScale, &gSfxDefaultReverb);
    }

    // A wears a mask; anything else is not usable in Hyrule yet.
    const int item = SlotItem(sCursor);
    if (item != kItemNone && CHECK_BTN_ANY(input->press.button, BTN_A | BTN_CLEFT | BTN_CDOWN | BTN_CRIGHT)) {
        if (CHECK_BTN_ALL(input->press.button, BTN_A) && IsMask(item) && UsableHere(item)) {
            WearMask(play, item);
            Audio_PlaySfxGeneral(NA_SE_PL_CHANGE_ARMS, &gSfxDefaultPos, 4, &gSfxDefaultFreqAndVolScale,
                                 &gSfxDefaultFreqAndVolScale, &gSfxDefaultReverb);
        } else if (item == kMMGreatFairySword && !CHECK_BTN_ALL(input->press.button, BTN_A) &&
                   Combo_GfsAssign(play, CHECK_BTN_ALL(input->press.button, BTN_CLEFT)   ? 1
                                         : CHECK_BTN_ALL(input->press.button, BTN_CDOWN) ? 2
                                                                                         : 3)) {
            // On that C button now (Hyrule's hammer underneath; see ComboGreatFairySword.cpp).
            Audio_PlaySfxGeneral(NA_SE_SY_DECIDE, &gSfxDefaultPos, 4, &gSfxDefaultFreqAndVolScale,
                                 &gSfxDefaultFreqAndVolScale, &gSfxDefaultReverb);
        } else if (item == kMMPictoBox && !CHECK_BTN_ALL(input->press.button, BTN_A) &&
                   Combo_PictoAssign(play, CHECK_BTN_ALL(input->press.button, BTN_CLEFT)   ? 1
                                           : CHECK_BTN_ALL(input->press.button, BTN_CDOWN) ? 2
                                                                                           : 3)) {
            // On that C button now (see ComboPictoBox.cpp).
            Audio_PlaySfxGeneral(NA_SE_SY_DECIDE, &gSfxDefaultPos, 4, &gSfxDefaultFreqAndVolScale,
                                 &gSfxDefaultFreqAndVolScale, &gSfxDefaultReverb);
        } else if (CHECK_BTN_ALL(input->press.button, BTN_A) && item == kMMPowderKeg && Combo_PowderKegReady()) {
            // Readied: Link sets it down, fuse lit, when the menu closes.
            Audio_PlaySfxGeneral(NA_SE_SY_DECIDE, &gSfxDefaultPos, 4, &gSfxDefaultFreqAndVolScale,
                                 &gSfxDefaultFreqAndVolScale, &gSfxDefaultReverb);
        } else {
            Audio_PlaySfxGeneral(NA_SE_SY_ERROR, &gSfxDefaultPos, 4, &gSfxDefaultFreqAndVolScale,
                                 &gSfxDefaultFreqAndVolScale, &gSfxDefaultReverb);
        }
    }
}

} // namespace

extern "C" COMBO_EXPORT void SOH_SetForeignProvider(FnInventory inventory, FnPath icon, FnPath name) {
    sInventory = inventory;
    sIconPath = icon;
    sNamePath = name;
}

extern "C" COMBO_EXPORT void SOH_SetForeignMaskProvider(FnPath maskDL) {
    sMaskDLPath = maskDL;
}

// The Termina mask Link wears in Hyrule (an MM item id, 0xFF for none), kept with the slot by the launcher
// (container combo.story.hyruleMask).
// Also carries the Great Fairy's Sword's C button in bits 8-9 and the era in bits 10-11.
extern "C" COMBO_EXPORT int SOH_StoryGetHyruleMask(void) {
    return (sDrawnMask & 0xFF) | ((Combo_GfsGetButton() & 0x3) << 8) | ((Combo_StoryEraGet() & 0x3) << 10) |
           ((Combo_PictoGetButton() & 0x3) << 12);
}

extern "C" COMBO_EXPORT void SOH_StorySetHyruleMask(int value) {
    const int mmItem = value & 0xFF;
    sDrawnMask = IsMask(mmItem) ? mmItem : kItemNone;
    Combo_GfsSetButton((value >> 8) & 0x3);
    Combo_StoryEraSet((value >> 10) & 0x3);
    Combo_PictoSetButton((value >> 12) & 0x3);
}

// The Termina mask Link has on (MM item id, 0xFF none): ComboMaskEffects.cpp.
extern "C" int Combo_StoryWornMask(void) {
    return sDrawnMask;
}

extern "C" void Combo_MaskEffectsEnsureHooks(void);
extern "C" int Combo_FormCurrent(void);
extern "C" void Combo_FormEnsureHooks(void);

// Player_PostLimbDrawGameplay, head limb: a Termina mask Hyrule has no model for, drawn from Majora's Mask's
// mask display list on the head's matrix.
extern "C" void Combo_StoryDrawWornMask(PlayState* play, Player* player) {
    if (gComboStoryMode) {
        Combo_GfsEnsureHooks(); // the Great Fairy's Sword's hooks, in before the pause menu is first opened
        Combo_PictoEnsureHooks(); // the Pictograph Box's
        Combo_MaskEffectsEnsureHooks(); // what the Termina masks do in Hyrule
        Combo_FormEnsureHooks();        // the transformation masks
        Combo_StoryTimeEnsureHooks(); // the Song of Time's age/era prompt
    }
    if (sDrawnMask == kItemNone) {
        return;
    }
    if (!gComboStoryMode || LINK_IS_ADULT) {
        sDrawnMask = kItemNone;
        return;
    }
    if (player->unk_6AD != 0) {
        return; // first-person (C-up look, aiming, the Pictograph Box): the camera sits in Link's head
    }
    if (Combo_FormCurrent() >= 0) {
        return; // a transformation mask: Link is the form (ComboTransform.cpp), not wearing it
    }
    const int hyrule = HyruleMaskFor(sDrawnMask);
    if (hyrule != PLAYER_MASK_NONE) {
        if (player->currentMask != hyrule) {
            sDrawnMask = kItemNone; // taken off (or swapped) the Hyrule way
        }
        return; // Hyrule draws its own model
    }
    if (player->currentMask != PLAYER_MASK_NONE) {
        sDrawnMask = kItemNone; // a Hyrule mask went on over it
        return;
    }
    const char* dl = (sMaskDLPath != nullptr) ? sMaskDLPath(sDrawnMask) : nullptr;
    if (dl == nullptr) {
        return;
    }
    // A Termina display list goes in as a routed path ("__OTR__@mm:<path>"): the interpreter resolves it,
    // and everything it references, against Majora's Mask's resources. Interned, one string per mask.
    static std::unordered_map<int, std::string> sRouted;
    auto it = sRouted.find(sDrawnMask);
    if (it == sRouted.end()) {
        static constexpr char kOtr[] = "__OTR__";
        const char* path = (strncmp(dl, kOtr, sizeof(kOtr) - 1) == 0) ? dl + sizeof(kOtr) - 1 : dl;
        it = sRouted.emplace(sDrawnMask, std::string("__OTR__@mm:") + path).first;
    }
    OPEN_DISPS(play->state.gfxCtx);
    // Segments some of Termina's mask models call into, which Termina's mask drawing sets up
    // (Player_DrawBlastMask, _CouplesMask, _GreatFairysMask...): plain defaults here, or the renderer reads
    // whatever those segments last held.
    static Gfx sSegNothing[] = { gsSPEndDisplayList() };
    static Gfx sSegEnvOpaque[] = { gsDPSetEnvColor(0, 0, 0, 255), gsSPEndDisplayList() };
    // The hair/ear joints (segment 0x0B, loaded in place of the modelview): the head's own matrix for each,
    // so they sit on the mask in their rest pose.
    Mtx* head = MATRIX_NEWMTX(play->state.gfxCtx);
    Mtx* joints = (Mtx*)Graph_Alloc(play->state.gfxCtx, 8 * sizeof(Mtx));
    for (int i = 0; i < 8; i++) {
        joints[i] = *head;
    }
    gSPSegment(POLY_OPA_DISP++, 0x08, (uintptr_t)sSegNothing);
    gSPSegment(POLY_OPA_DISP++, 0x09, (uintptr_t)sSegEnvOpaque);
    gSPSegment(POLY_OPA_DISP++, 0x0B, (uintptr_t)joints);
    gSPMatrix(POLY_OPA_DISP++, head, G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gSPDisplayList(POLY_OPA_DISP++, (Gfx*)it->second.c_str());
    CLOSE_DISPS(play->state.gfxCtx);
}

// The page exists on story files once the provider is in (the launcher only hands it in for story slots).
extern "C" int Combo_ForeignPageAvailable(void) {
    return gComboStoryMode && sInventory != nullptr && sIconPath != nullptr;
}

extern "C" int Combo_ForeignPageActive(void) {
    if (sActive && !Combo_ForeignPageAvailable()) {
        sActive = false;
    }
    return sActive ? 1 : 0;
}

// Called by the pause menu: L on Select Item flips between the Hyrule and the Termina side.
extern "C" void Combo_ForeignPageToggle(PlayState* play) {
    PauseContext* pauseCtx = &play->pauseCtx;
    sActive = !sActive;
    if (sActive) {
        Refresh();
        pauseCtx->cursorItem[PAUSE_ITEM] = PAUSE_ITEM_NONE; // no Hyrule name or equip hints over Termina
    } else {
        const int slot = pauseCtx->cursorPoint[PAUSE_ITEM];
        pauseCtx->cursorSlot[PAUSE_ITEM] = slot;
        pauseCtx->cursorItem[PAUSE_ITEM] =
            (gSaveContext.inventory.items[slot] != ITEM_NONE) ? gSaveContext.inventory.items[slot] : PAUSE_ITEM_NONE;
    }
    pauseCtx->cursorSpecialPos = 0;
    pauseCtx->nameDisplayTimer = 0;
    Audio_PlaySfxGeneral(NA_SE_SY_WIN_OPEN, &gSfxDefaultPos, 4, &gSfxDefaultFreqAndVolScale,
                         &gSfxDefaultFreqAndVolScale, &gSfxDefaultReverb);
}

// The pause menu closed or opened: always start on the Hyrule side.
extern "C" void Combo_ForeignPageReset(void) {
    sActive = false;
}

// Draws (and, while it has the cursor, updates) the Termina side in place of KaleidoScope_DrawItemSelect.
extern "C" void Combo_ForeignPageDraw(PlayState* play) {
    PauseContext* pauseCtx = &play->pauseCtx;
    GraphicsContext* gfxCtx = play->state.gfxCtx;

    pauseCtx->cursorColorSet = 0;
    pauseCtx->nameColorSet = 0;
    if ((pauseCtx->state == 6) && (pauseCtx->unk_1E4 == 0) && (pauseCtx->pageIndex == PAUSE_ITEM)) {
        pauseCtx->cursorItem[PAUSE_ITEM] = PAUSE_ITEM_NONE;
        UpdateCursor(play);
        if (pauseCtx->cursorSpecialPos == 0) {
            pauseCtx->cursorColorSet = 4;
        }
    }

    Vtx* vtx = (Vtx*)Graph_Alloc(gfxCtx, (kSlots + 1) * 4 * sizeof(Vtx));
    for (int i = 0; i < kSlots; i++) {
        int x;
        int y;
        SlotPos(pauseCtx, i, &x, &y);
        SetQuad(&vtx[i * 4], x, y, kIcon, kIcon, 32, 32);
    }
    // The cursor frame is sized for a 28px icon: anchor it 2px outside this slot's 24px icon.
    {
        int x;
        int y;
        SlotPos(pauseCtx, sCursor, &x, &y);
        SetQuad(&vtx[kSlots * 4], x - 2, y + 2, 28, 28, 32, 32);
    }

    OPEN_DISPS(gfxCtx);

    Gfx_SetupDL_42Opa(gfxCtx);
    gDPSetCombineMode(POLY_OPA_DISP++, G_CC_MODULATEIA_PRIM, G_CC_MODULATEIA_PRIM);

    Combo_PowderKegEnsureHooks();
    Combo_GfsEnsureHooks();
    Combo_PictoEnsureHooks();
    // The equipped outline behind the mask Link has on (and a readied Powder Keg).
    for (int i = 0; i < kSlots; i++) {
        const int item = SlotItem(i);
        if (item != kItemNone && (IsWorn(play, item) || (item == kMMPowderKeg && Combo_PowderKegPending()))) {
            gDPSetPrimColor(POLY_OPA_DISP++, 0, 0, 255, 255, 255, pauseCtx->alpha);
            gSPVertex(POLY_OPA_DISP++, (uintptr_t)&vtx[i * 4], 4, 0);
            POLY_OPA_DISP = KaleidoScope_QuadTextureIA8(POLY_OPA_DISP, (void*)gEquippedItemOutlineTex, 32, 32, 0);
        }
    }
    gDPPipeSync(POLY_OPA_DISP++);
    gDPSetCombineMode(POLY_OPA_DISP++, G_CC_MODULATEIA_PRIM, G_CC_MODULATEIA_PRIM);

    if (sInvValid && sIconPath != nullptr) {
        gSPComboRMPush(POLY_OPA_DISP++, "mm");
        for (int i = 0; i < kSlots; i++) {
            const int item = SlotItem(i);
            if (item == kItemNone) {
                continue;
            }
            const char* icon = sIconPath(item);
            if (icon == nullptr) {
                continue;
            }
            gDPSetPrimColor(POLY_OPA_DISP++, 0, 0, 255, 255, 255, pauseCtx->alpha);
            gSPVertex(POLY_OPA_DISP++, (uintptr_t)&vtx[i * 4], 4, 0);
            const bool grey = !UsableHere(item);
            if (grey) {
                gDPSetGrayscaleColor(POLY_OPA_DISP++, 109, 109, 109, 255);
                gSPGrayscale(POLY_OPA_DISP++, true);
            }
            gDPLoadTextureBlock(POLY_OPA_DISP++, icon, G_IM_FMT_RGBA, G_IM_SIZ_32b, 32, 32, 0,
                                G_TX_NOMIRROR | G_TX_WRAP, G_TX_NOMIRROR | G_TX_WRAP, G_TX_NOMASK, G_TX_NOMASK,
                                G_TX_NOLOD, G_TX_NOLOD);
            gSP1Quadrangle(POLY_OPA_DISP++, 0, 2, 3, 1, 0);
            if (grey) {
                gSPGrayscale(POLY_OPA_DISP++, false);
            }
        }
        gSPComboRMPop(POLY_OPA_DISP++);
    }

    CLOSE_DISPS(gfxCtx);

    if (pauseCtx->cursorSpecialPos == 0) {
        KaleidoScope_SetCursorVtx(pauseCtx, kSlots * 4, vtx);
        KaleidoScope_DrawCursor(play, PAUSE_ITEM);
    }
}

// The info panel's item name, for the Termina side (Majora's Mask's IA4 128x16 name textures). Returns
// nonzero when it drew, so the Hyrule name code is skipped.
extern "C" int Combo_ForeignPageDrawName(PlayState* play) {
    PauseContext* pauseCtx = &play->pauseCtx;
    if (!Combo_ForeignPageActive() || pauseCtx->pageIndex != PAUSE_ITEM) {
        return 0;
    }
    const int item = SlotItem(sCursor);
    if (pauseCtx->state != 6 || pauseCtx->unk_1E4 != 0 || pauseCtx->cursorSpecialPos != 0 || item == kItemNone ||
        sNamePath == nullptr) {
        return 1; // the Termina side owns the panel: nothing named here
    }
    const char* name = sNamePath(item);
    if (name == nullptr) {
        return 1;
    }

    OPEN_DISPS(play->state.gfxCtx);
    pauseCtx->infoPanelVtx[16].v.ob[0] = pauseCtx->infoPanelVtx[18].v.ob[0] = -63;
    pauseCtx->infoPanelVtx[17].v.ob[0] = pauseCtx->infoPanelVtx[19].v.ob[0] = pauseCtx->infoPanelVtx[16].v.ob[0] + 128;
    pauseCtx->infoPanelVtx[17].v.tc[0] = pauseCtx->infoPanelVtx[19].v.tc[0] = 0x1000;
    gSPVertex(POLY_OPA_DISP++, (uintptr_t)&pauseCtx->infoPanelVtx[16], 4, 0);
    gDPSetPrimColor(POLY_OPA_DISP++, 0, 0, 255, 255, 255, 255);
    gSPComboRMPush(POLY_OPA_DISP++, "mm");
    POLY_OPA_DISP = KaleidoScope_QuadTextureIA4(POLY_OPA_DISP, (void*)name, 128, 16, 0);
    gSPComboRMPop(POLY_OPA_DISP++);
    CLOSE_DISPS(play->state.gfxCtx);
    return 1;
}

// --- What Termina's pause menu shows on its Hyrule side (mm ComboForeignPageMM.cpp) ----------------------
// Six by four, OoT item ids (0xFF = empty): Hyrule-only items, trade items and upgrades, then the
// equipment Link owns (swords and shields, tunics and boots).

extern "C" const char* Combo_OoTItemNamePath(int item); // z_kaleido_scope_PAL.c (English names)

namespace {
u8 Owned(u8 item) {
    return (INV_CONTENT(item) == item) ? item : ITEM_NONE;
}
u8 OwnedEquip(int type, int inv, u8 item) {
    return CHECK_OWNED_EQUIP(type, inv) ? item : ITEM_NONE;
}
} // namespace

extern "C" COMBO_EXPORT int SOH_StoryHyrulePage(unsigned char* out24) {
    if (out24 == nullptr || gSaveContext.fileNum > 2) {
        return 0;
    }
    const u8 strength[4] = { ITEM_NONE, ITEM_BRACELET, ITEM_GAUNTLETS_SILVER, ITEM_GAUNTLETS_GOLD };
    const u8 scale[3] = { ITEM_NONE, ITEM_SCALE_SILVER, ITEM_SCALE_GOLDEN };
    const int str = CUR_UPG_VALUE(UPG_STRENGTH);
    const int scl = CUR_UPG_VALUE(UPG_SCALE);
    const u8 page[24] = {
        // Row 1: the tools and spells Termina never had
        Owned(ITEM_SLINGSHOT), Owned(ITEM_BOOMERANG), Owned(ITEM_HAMMER), Owned(ITEM_DINS_FIRE),
        Owned(ITEM_FARORES_WIND), Owned(ITEM_NAYRUS_LOVE),
        // Row 2: trade items, the Longshot, strength and scale
        gSaveContext.inventory.items[SLOT_TRADE_CHILD], gSaveContext.inventory.items[SLOT_TRADE_ADULT],
        (INV_CONTENT(ITEM_LONGSHOT) == ITEM_LONGSHOT) ? (u8)ITEM_LONGSHOT : (u8)ITEM_NONE,
        (str >= 1 && str <= 3) ? strength[str] : (u8)ITEM_NONE, (scl >= 1 && scl <= 2) ? scale[scl] : (u8)ITEM_NONE,
        ITEM_NONE,
        // Row 3: swords and shields
        OwnedEquip(EQUIP_TYPE_SWORD, EQUIP_INV_SWORD_KOKIRI, ITEM_SWORD_KOKIRI),
        OwnedEquip(EQUIP_TYPE_SWORD, EQUIP_INV_SWORD_MASTER, ITEM_SWORD_MASTER),
        OwnedEquip(EQUIP_TYPE_SWORD, EQUIP_INV_SWORD_BIGGORON, ITEM_SWORD_BGS),
        OwnedEquip(EQUIP_TYPE_SHIELD, EQUIP_INV_SHIELD_DEKU, ITEM_SHIELD_DEKU),
        OwnedEquip(EQUIP_TYPE_SHIELD, EQUIP_INV_SHIELD_HYLIAN, ITEM_SHIELD_HYLIAN),
        OwnedEquip(EQUIP_TYPE_SHIELD, EQUIP_INV_SHIELD_MIRROR, ITEM_SHIELD_MIRROR),
        // Row 4: tunics and boots
        OwnedEquip(EQUIP_TYPE_TUNIC, EQUIP_INV_TUNIC_KOKIRI, ITEM_TUNIC_KOKIRI),
        OwnedEquip(EQUIP_TYPE_TUNIC, EQUIP_INV_TUNIC_GORON, ITEM_TUNIC_GORON),
        OwnedEquip(EQUIP_TYPE_TUNIC, EQUIP_INV_TUNIC_ZORA, ITEM_TUNIC_ZORA),
        OwnedEquip(EQUIP_TYPE_BOOTS, EQUIP_INV_BOOTS_KOKIRI, ITEM_BOOTS_KOKIRI),
        OwnedEquip(EQUIP_TYPE_BOOTS, EQUIP_INV_BOOTS_IRON, ITEM_BOOTS_IRON),
        OwnedEquip(EQUIP_TYPE_BOOTS, EQUIP_INV_BOOTS_HOVER, ITEM_BOOTS_HOVER),
    };
    for (int i = 0; i < 24; i++) {
        out24[i] = page[i];
    }
    return 1;
}

extern "C" COMBO_EXPORT const char* SOH_ItemIconPath(int item) {
    if (item < 0 || item > ITEM_SCALE_GOLDEN) {
        return nullptr;
    }
    return (const char*)gItemIcons[item];
}

extern "C" COMBO_EXPORT const char* SOH_ItemNamePath(int item) {
    return Combo_OoTItemNamePath(item);
}

#endif // COMBO_BUILD
