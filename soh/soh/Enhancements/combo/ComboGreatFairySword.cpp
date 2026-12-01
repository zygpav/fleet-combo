// ComboShip Story mode: Termina's Great Fairy's Sword in Hyrule, on a C button (child Link).
//
// On the Termina page, C-left/down/right on the Great Fairy's Sword puts it on that C button. Hyrule's own
// big two-handed, C-button weapon is the Megaton Hammer, so the button holds the hammer item underneath and
// Link swings it the hammer's way (heavy overhead blows, a quake on the ground), while everything you see
// is Termina's sword: the button shows its icon (Interface_DrawItemIconTexture asks
// Combo_ForeignButtonIcon) and child Link's hand holds Majora's Mask's sword model (from mm.o2r) instead of
// the hammer, which child Link has no model for anyway.
//
// Which button it is goes with the slot (bits 8-9 of combo.story.hyruleMask). Putting another item on that
// button ends it; a leftover button with the hammer item and no hammer in the inventory is cleared when
// Link next spawns.
#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/frame_interpolation.h"

extern "C" {
#include "z64.h"
#include "macros.h"
#include "functions.h"
#include "variables.h"
extern int gComboStoryMode;
extern PlayState* gPlayState;
extern Gfx* sPlayerLeftHandHammerDLs[];
}

namespace {

constexpr int kChildNear = 1; // sPlayerLeftHandHammerDLs: [adult near, child near, adult far, child far]
constexpr int kChildFar = 3;

int sGfsButton = 0; // 1..3 = C-left/down/right, 0 = none
bool sHooked = false;

Gfx sGfsHandNear[4];
Gfx sGfsHandFar[4];
bool sBuilt = false;
Gfx* sOrig[2] = { nullptr, nullptr };
bool sSwapped = false;

void Build() {
    if (sBuilt) {
        return;
    }
    sBuilt = true;
    // Majora's Mask draws this sword in the left hand's own frame, which Hyrule's child Link shares.
    Gfx* g = sGfsHandNear;
    gSPDisplayList(g++, (Gfx*)"__OTR__objects/object_link_child/gLinkChildLeftFistNearDL");
    gSPDisplayList(g++, (Gfx*)"__OTR__@mm:objects/object_link_child/gLinkHumanGreatFairysSwordDL");
    gSPEndDisplayList(g++);
    g = sGfsHandFar;
    gSPDisplayList(g++, (Gfx*)"__OTR__objects/object_link_child/gLinkChildLeftFistFarDL");
    gSPDisplayList(g++, (Gfx*)"__OTR__@mm:objects/object_link_child/gLinkHumanGreatFairysSwordDL");
    gSPEndDisplayList(g++);
}

bool OnButton() {
    return gComboStoryMode && !LINK_IS_ADULT && sGfsButton >= 1 && sGfsButton <= 3 &&
           gSaveContext.equips.buttonItems[sGfsButton] == ITEM_HAMMER;
}

void SetHandModel(bool gfs) {
    if (gfs == sSwapped) {
        return;
    }
    if (gfs) {
        Build();
        sOrig[0] = sPlayerLeftHandHammerDLs[kChildNear];
        sOrig[1] = sPlayerLeftHandHammerDLs[kChildFar];
        sPlayerLeftHandHammerDLs[kChildNear] = sGfsHandNear;
        sPlayerLeftHandHammerDLs[kChildFar] = sGfsHandFar;
    } else {
        sPlayerLeftHandHammerDLs[kChildNear] = sOrig[0];
        sPlayerLeftHandHammerDLs[kChildFar] = sOrig[1];
    }
    sSwapped = gfs;
}

void PlayerUpdate() {
    if (sGfsButton != 0 && !LINK_IS_ADULT && gSaveContext.equips.buttonItems[sGfsButton] != ITEM_HAMMER) {
        sGfsButton = 0; // something else went on that button
    }
    SetHandModel(OnButton());
}

void ClearLeftovers() {
    PlayState* play = gPlayState;
    if (play == nullptr || sGfsButton != 0 || LINK_IS_ADULT || INV_CONTENT(ITEM_HAMMER) == ITEM_HAMMER) {
        return;
    }
    for (int btn = 1; btn <= 3; btn++) {
        if (gSaveContext.equips.buttonItems[btn] == ITEM_HAMMER) {
            gSaveContext.equips.buttonItems[btn] = ITEM_NONE;
            gSaveContext.equips.cButtonSlots[btn - 1] = SLOT_NONE;
        }
    }
}

void EnsureHooks() {
    if (sHooked || GameInteractor::Instance == nullptr) {
        return;
    }
    sHooked = true;
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnPlayerUpdate>([]() { PlayerUpdate(); });
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnSceneInit>([](int16_t) { ClearLeftovers(); });
}

} // namespace

// The Termina page: C-left/down/right on the Great Fairy's Sword. Child Link only.
extern "C" int Combo_GfsAssign(PlayState* play, int btn) {
    EnsureHooks();
    if (btn < 1 || btn > 3 || LINK_IS_ADULT) {
        return 0;
    }
    // One at a time: it replaces the hammer item on any other button.
    for (int other = 1; other <= 3; other++) {
        if (other != btn && gSaveContext.equips.buttonItems[other] == ITEM_HAMMER) {
            gSaveContext.equips.buttonItems[other] = ITEM_NONE;
            gSaveContext.equips.cButtonSlots[other - 1] = SLOT_NONE;
        }
    }
    gSaveContext.equips.buttonItems[btn] = ITEM_HAMMER;
    gSaveContext.equips.cButtonSlots[btn - 1] = SLOT_HAMMER;
    Interface_LoadItemIcon1(play, btn);
    sGfsButton = btn;
    return 1;
}

extern "C" int Combo_GfsAssigned(void) {
    return OnButton() ? 1 : 0;
}

extern "C" const char* Combo_ForeignButtonIcon(s16 button) {
    if (button == sGfsButton && OnButton()) {
        return "__OTR__icon_item_static_yar/gItemIconGreatFairysSwordTex";
    }
    return nullptr;
}

extern "C" int Combo_GfsGetButton(void) {
    return sGfsButton;
}

extern "C" void Combo_GfsSetButton(int btn) {
    sGfsButton = (btn >= 1 && btn <= 3) ? btn : 0;
}

extern "C" void Combo_GfsEnsureHooks(void) {
    EnsureHooks();
}
