// ComboShip Story mode: the "Hyrule" side of Termina's Select Item page.
//
// On a story file, L flips the Select Item page between Link's Termina items and what he carries from
// Hyrule: the tools and spells Termina never had, his trade items and upgrades, and his Hyrule equipment
// (swords and shields, tunics and boots). Ocarina of Time builds the page (SOH_StoryHyrulePage) and hands
// over its own icons and names, drawn from oot.o2r inside a combo resource bracket.
//
// Items that don't work in Termina yet are drawn greyed; choosing one plays the refusal sound.
#ifdef COMBO_BUILD

#include "ComboExport.h"
#include <libultraship/libultraship.h>
#include "2s2h/GameInteractor/GameInteractor.h"

extern "C" {
#include <variables.h>
#include <functions.h>
#include <macros.h>
#include "overlays/kaleido_scope/ovl_kaleido_scope/z_kaleido_scope.h"
extern int gComboStoryMode;
}

namespace {

typedef int (*FnPage)(unsigned char* out24);
typedef const char* (*FnPath)(int item);

FnPage sPage = nullptr;
FnPath sIconPath = nullptr;
FnPath sNamePath = nullptr;

constexpr int kSlots = 24;
constexpr unsigned char kItemNone = 0xFF;

bool sActive = false;
unsigned char sItems[kSlots];
bool sItemsValid = false;
// Termina's own cursor, put back when the page flips home.
s16 sSavedPoint = 0;
s16 sSavedX = 0;
s16 sSavedY = 0;

// Nothing from Hyrule works in Termina yet (later stages port them one by one).
bool UsableHere(int /*ootItem*/) {
    return false;
}

int CursorItem(PauseContext* pauseCtx) {
    const int slot = pauseCtx->cursorPoint[PAUSE_ITEM];
    if (!sItemsValid || slot < 0 || slot >= kSlots) {
        return kItemNone;
    }
    return sItems[slot];
}

} // namespace

extern "C" COMBO_EXPORT void MM_SetForeignProvider(FnPage page, FnPath icon, FnPath name) {
    sPage = page;
    sIconPath = icon;
    sNamePath = name;
}

extern "C" int Combo_MMForeignPageAvailable(void) {
    return gComboStoryMode && sPage != nullptr && sIconPath != nullptr;
}

extern "C" int Combo_MMForeignPageActive(void) {
    if (sActive && !Combo_MMForeignPageAvailable()) {
        sActive = false;
    }
    return sActive ? 1 : 0;
}

extern "C" void Combo_MMForeignPageReset(void) {
    sActive = false;
}

// L on Select Item: flip between Termina and Hyrule.
extern "C" void Combo_MMForeignPageToggle(PlayState* play) {
    PauseContext* pauseCtx = &play->pauseCtx;
    sActive = !sActive;
    if (sActive) {
        sItemsValid = sPage != nullptr && sPage(sItems) != 0;
        sSavedPoint = pauseCtx->cursorPoint[PAUSE_ITEM];
        sSavedX = pauseCtx->cursorXIndex[PAUSE_ITEM];
        sSavedY = pauseCtx->cursorYIndex[PAUSE_ITEM];
        pauseCtx->cursorItem[PAUSE_ITEM] = PAUSE_ITEM_NONE;
    } else {
        pauseCtx->cursorPoint[PAUSE_ITEM] = sSavedPoint;
        pauseCtx->cursorXIndex[PAUSE_ITEM] = sSavedX;
        pauseCtx->cursorYIndex[PAUSE_ITEM] = sSavedY;
        pauseCtx->cursorSlot[PAUSE_ITEM] = sSavedPoint;
        const u8 item = gSaveContext.save.saveInfo.inventory.items[sSavedPoint];
        pauseCtx->cursorItem[PAUSE_ITEM] = (item != ITEM_NONE) ? item : PAUSE_ITEM_NONE;
    }
    if (pauseCtx->cursorSpecialPos != 0) {
        KaleidoScope_MoveCursorFromSpecialPos(play);
    }
    pauseCtx->nameDisplayTimer = 0;
    Audio_PlaySfx(NA_SE_SY_WIN_OPEN);
}

// In place of KaleidoScope_UpdateItemCursor while the Hyrule side is up.
extern "C" void Combo_MMForeignPageUpdate(PlayState* play) {
    PauseContext* pauseCtx = &play->pauseCtx;
    Input* input = CONTROLLER1(&play->state);

    pauseCtx->cursorColorSet = PAUSE_CURSOR_COLOR_SET_WHITE;
    pauseCtx->nameColorSet = PAUSE_NAME_COLOR_SET_WHITE;
    if ((pauseCtx->state != PAUSE_STATE_MAIN) || (pauseCtx->mainState != PAUSE_MAIN_STATE_IDLE) ||
        (pauseCtx->pageIndex != PAUSE_ITEM)) {
        return;
    }
    pauseCtx->cursorItem[PAUSE_ITEM] = PAUSE_ITEM_NONE; // no Termina name, description or equip

    const s16 old = pauseCtx->cursorPoint[PAUSE_ITEM];
    s16 x = pauseCtx->cursorXIndex[PAUSE_ITEM];
    s16 y = pauseCtx->cursorYIndex[PAUSE_ITEM];

    if (pauseCtx->cursorSpecialPos == PAUSE_CURSOR_PAGE_LEFT) {
        if (pauseCtx->stickAdjX > 30) {
            KaleidoScope_MoveCursorFromSpecialPos(play);
            pauseCtx->cursorXIndex[PAUSE_ITEM] = 0;
            pauseCtx->cursorPoint[PAUSE_ITEM] = y * 6;
            Audio_PlaySfx(NA_SE_SY_CURSOR);
        }
        return;
    }
    if (pauseCtx->cursorSpecialPos == PAUSE_CURSOR_PAGE_RIGHT) {
        if (pauseCtx->stickAdjX < -30) {
            KaleidoScope_MoveCursorFromSpecialPos(play);
            pauseCtx->cursorXIndex[PAUSE_ITEM] = 5;
            pauseCtx->cursorPoint[PAUSE_ITEM] = y * 6 + 5;
            Audio_PlaySfx(NA_SE_SY_CURSOR);
        }
        return;
    }

    pauseCtx->cursorColorSet = PAUSE_CURSOR_COLOR_SET_YELLOW;
    if (pauseCtx->stickAdjX < -30) {
        if (x == 0) {
            KaleidoScope_MoveCursorToSpecialPos(play, PAUSE_CURSOR_PAGE_LEFT);
            return;
        }
        x--;
    } else if (pauseCtx->stickAdjX > 30) {
        if (x == 5) {
            KaleidoScope_MoveCursorToSpecialPos(play, PAUSE_CURSOR_PAGE_RIGHT);
            return;
        }
        x++;
    }
    if (pauseCtx->stickAdjY > 30) {
        y = (y + 3) % 4;
    } else if (pauseCtx->stickAdjY < -30) {
        y = (y + 1) % 4;
    }
    pauseCtx->cursorXIndex[PAUSE_ITEM] = x;
    pauseCtx->cursorYIndex[PAUSE_ITEM] = y;
    pauseCtx->cursorPoint[PAUSE_ITEM] = y * 6 + x;
    pauseCtx->cursorSlot[PAUSE_ITEM] = pauseCtx->cursorPoint[PAUSE_ITEM];
    if (pauseCtx->cursorPoint[PAUSE_ITEM] != old) {
        pauseCtx->cursorShrinkRate = 4.0f;
        pauseCtx->nameDisplayTimer = 0;
        Audio_PlaySfx(NA_SE_SY_CURSOR);
    }

    // A or a C button on a Hyrule item: equipping comes with the item ports.
    const int item = CursorItem(pauseCtx);
    if (item != kItemNone && CHECK_BTN_ANY(input->press.button, BTN_A | BTN_CLEFT | BTN_CDOWN | BTN_CRIGHT)) {
        if (!UsableHere(item)) {
            Audio_PlaySfx(NA_SE_SY_ERROR);
        }
    }
}

// In place of KaleidoScope_DrawItemSelect while the Hyrule side is up.
extern "C" void Combo_MMForeignPageDraw(PlayState* play) {
    PauseContext* pauseCtx = &play->pauseCtx;
    if (!sItemsValid || sIconPath == nullptr) {
        return;
    }

    OPEN_DISPS(play->state.gfxCtx);
    gDPPipeSync(POLY_OPA_DISP++);
    gDPSetCombineMode(POLY_OPA_DISP++, G_CC_MODULATEIA_PRIM, G_CC_MODULATEIA_PRIM);
    gSPComboRMPush(POLY_OPA_DISP++, "oot");
    for (int i = 0, j = 0; i < kSlots; i++, j += 4) {
        const int item = sItems[i];
        if (item == kItemNone) {
            continue;
        }
        const char* icon = sIconPath(item);
        if (icon == nullptr) {
            continue;
        }
        gDPSetPrimColor(POLY_OPA_DISP++, 0, 0, 255, 255, 255, pauseCtx->alpha);
        const bool grey = !UsableHere(item);
        if (grey) {
            gDPSetGrayscaleColor(POLY_OPA_DISP++, 109, 109, 109, 255);
            gSPGrayscale(POLY_OPA_DISP++, true);
        }
        gSPVertex(POLY_OPA_DISP++, (uintptr_t)&pauseCtx->itemVtx[j + 0], 4, 0);
        KaleidoScope_DrawTexQuadRGBA32(play->state.gfxCtx, (TexturePtr)icon, 32, 32, 0);
        if (grey) {
            gSPGrayscale(POLY_OPA_DISP++, false);
        }
    }
    gSPComboRMPop(POLY_OPA_DISP++);
    CLOSE_DISPS(play->state.gfxCtx);
}

// The info panel's item name for the Hyrule side (OoT's IA4 128x16 English names). Nonzero = handled.
extern "C" int Combo_MMForeignPageDrawName(PlayState* play) {
    PauseContext* pauseCtx = &play->pauseCtx;
    if (!Combo_MMForeignPageActive() || pauseCtx->pageIndex != PAUSE_ITEM) {
        return 0;
    }
    const int item = CursorItem(pauseCtx);
    if ((pauseCtx->state != PAUSE_STATE_MAIN) || (pauseCtx->mainState != PAUSE_MAIN_STATE_IDLE) ||
        (pauseCtx->cursorSpecialPos != 0) || (item == kItemNone) || (sNamePath == nullptr)) {
        return 1;
    }
    const char* name = sNamePath(item);
    if (name == nullptr) {
        return 1;
    }
    OPEN_DISPS(play->state.gfxCtx);
    pauseCtx->infoPanelVtx[16].v.ob[0] = pauseCtx->infoPanelVtx[18].v.ob[0] = -63;
    pauseCtx->infoPanelVtx[17].v.ob[0] = pauseCtx->infoPanelVtx[19].v.ob[0] = pauseCtx->infoPanelVtx[16].v.ob[0] + 128;
    pauseCtx->infoPanelVtx[17].v.tc[0] = pauseCtx->infoPanelVtx[19].v.tc[0] = 128 * (1 << 5);
    gSPVertex(POLY_OPA_DISP++, (uintptr_t)&pauseCtx->infoPanelVtx[16], 4, 0);
    gDPSetPrimColor(POLY_OPA_DISP++, 0, 0, 255, 255, 255, 255);
    gSPComboRMPush(POLY_OPA_DISP++, "oot");
    POLY_OPA_DISP = Gfx_DrawTexQuad4b(POLY_OPA_DISP, (TexturePtr)name, G_IM_FMT_IA, 128, 16, 0);
    gSPComboRMPop(POLY_OPA_DISP++);
    CLOSE_DISPS(play->state.gfxCtx);
    return 1;
}

#endif // COMBO_BUILD
