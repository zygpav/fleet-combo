// ComboShip Story mode: Hyrule's Megaton Hammer in Termina, on a C button.
//
// On the Hyrule page, C-left/down/right on the hammer puts it on that C button. Termina has a two-handed
// overhead weapon of its own, the Great Fairy's Sword (heavy swings, a quake when it hits the ground), so the
// button holds that item underneath and Link swings it the same way, while everything you see is Hyrule's
// hammer: the button shows its icon (Interface_DrawItemIconTexture asks Combo_MMForeignButtonIcon), and
// Link's hand holds Ocarina of Time's hammer model (from oot.o2r) in place of the sword.
//
// Which button is the hammer is kept with the slot (bits 12-13 of combo.story.termGear). Putting another item
// on that button, or the Great Fairy's Sword on another one, ends it; a leftover hammer button with no
// Great Fairy's Sword in the inventory is cleared when Link next spawns.
#ifdef COMBO_BUILD

#include "ComboExport.h"
#include <libultraship/libultraship.h>
#include "2s2h/GameInteractor/GameInteractor.h"
#include "2s2h/BenPort.h"

extern "C" {
#include <variables.h>
#include <functions.h>
#include <macros.h>
extern int gComboStoryMode;
extern PlayState* gPlayState;
extern Gfx* gPlayerLeftHandTwoHandSwordDLs[];
extern Gfx* gPlayerLeftHandClosedDLs[];
}

namespace {

constexpr int kHumanHandIndex = 2 * PLAYER_FORM_HUMAN; // both LODs: [8], [9]

int sHammerButton = 0; // EQUIP_SLOT_C_LEFT..C_RIGHT, 0 = none
bool sHooked = false;

Gfx sHammerHandDL[8];
Mtx sHammerMtx;
bool sBuilt = false;
Gfx* sOrigTwoHand[2] = { nullptr, nullptr };
bool sSwapped = false;

// OoT's get-item hammer (objects/object_gi_hammer/gGiHammerDL) moved into the hand's frame. Measured from
// the models: the hammer's handle runs along a = (0.559, 0.633, -0.536) toward the head, its head along
// b = (-0.549, 0.766, 0.333); the Great Fairy's Sword in the hand runs along +X with its edge in Y, gripped
// at the origin. So: handle -> +X, head -> +Y, grip (12 units up from the handle's end) -> origin.
void BuildHammer() {
    if (sBuilt) {
        return;
    }
    sBuilt = true;
    const f32 a[3] = { 0.559f, 0.633f, -0.536f };
    const f32 b[3] = { -0.549f, 0.766f, 0.333f };
    const f32 c[3] = { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] };
    const f32* rows[3] = { a, b, c };
    const f32 mean[3] = { 7.5f, 10.75f, -6.16f };
    const f32 gripT = -50.0f; // along a, from the model's centre
    const f32 grip[3] = { mean[0] + a[0] * gripT, mean[1] + a[1] * gripT, mean[2] + a[2] * gripT };
    const f32 s = 42.0f; // the model is in world units, the hand's frame 100x (Link's 0.01 scale); sized for child Link

    MtxF mf;
    for (int i = 0; i < 3; i++) {
        f32 t = 0.0f;
        for (int j = 0; j < 3; j++) {
            mf.mf[j][i] = s * rows[i][j];
            t -= s * rows[i][j] * grip[j];
        }
        mf.mf[3][i] = t;
        mf.mf[i][3] = 0.0f;
    }
    mf.mf[3][3] = 1.0f;
    Matrix_MtxFToMtx(&mf, &sHammerMtx);

    Gfx* g = sHammerHandDL;
    gSPDisplayList(g++, gPlayerLeftHandClosedDLs[kHumanHandIndex]);
    gSPMatrix(g++, &sHammerMtx, G_MTX_PUSH | G_MTX_MUL | G_MTX_MODELVIEW);
    gSPDisplayList(g++, (Gfx*)"__OTR__@oot:objects/object_gi_hammer/gGiHammerDL");
    gSPPopMatrix(g++, G_MTX_MODELVIEW);
    gSPEndDisplayList(g++);
}

bool HammerOnButton() {
    return gComboStoryMode && sHammerButton >= EQUIP_SLOT_C_LEFT && sHammerButton <= EQUIP_SLOT_C_RIGHT &&
           BUTTON_ITEM_EQUIP(0, sHammerButton) == ITEM_SWORD_GREAT_FAIRY;
}

void SetHandModel(bool hammer) {
    if (hammer == sSwapped) {
        return;
    }
    if (hammer) {
        BuildHammer();
        sOrigTwoHand[0] = gPlayerLeftHandTwoHandSwordDLs[kHumanHandIndex];
        sOrigTwoHand[1] = gPlayerLeftHandTwoHandSwordDLs[kHumanHandIndex + 1];
        gPlayerLeftHandTwoHandSwordDLs[kHumanHandIndex] = sHammerHandDL;
        gPlayerLeftHandTwoHandSwordDLs[kHumanHandIndex + 1] = sHammerHandDL;
    } else {
        gPlayerLeftHandTwoHandSwordDLs[kHumanHandIndex] = sOrigTwoHand[0];
        gPlayerLeftHandTwoHandSwordDLs[kHumanHandIndex + 1] = sOrigTwoHand[1];
    }
    sSwapped = hammer;
}

void PlayerUpdate(Actor* actor) {
    if (sHammerButton != 0 && !HammerOnButton()) {
        sHammerButton = 0; // something else went on that button
    }
    SetHandModel(HammerOnButton());
}

// A hammer button carried over without its flag: the Great Fairy's Sword item on a C button with no Great
// Fairy's Sword in the inventory is the hammer's leftover. Clear it.
void PlayerInit(Actor* actor) {
    PlayState* play = gPlayState;
    if (play == nullptr || sHammerButton != 0 || INV_CONTENT(ITEM_SWORD_GREAT_FAIRY) == ITEM_SWORD_GREAT_FAIRY) {
        return;
    }
    for (int btn = EQUIP_SLOT_C_LEFT; btn <= EQUIP_SLOT_C_RIGHT; btn++) {
        if (BUTTON_ITEM_EQUIP(0, btn) == ITEM_SWORD_GREAT_FAIRY) {
            BUTTON_ITEM_EQUIP(0, btn) = ITEM_NONE;
            C_SLOT_EQUIP(0, btn) = SLOT_NONE;
            Interface_LoadItemIcon(play, btn);
        }
    }
}

void EnsureHooks() {
    if (sHooked || GameInteractor::Instance == nullptr) {
        return;
    }
    sHooked = true;
    GameInteractor::Instance->RegisterGameHookForID<GameInteractor::OnActorUpdate>(
        ACTOR_PLAYER, [](Actor* actor) { PlayerUpdate(actor); });
    GameInteractor::Instance->RegisterGameHookForID<GameInteractor::OnActorInit>(
        ACTOR_PLAYER, [](Actor* actor) { PlayerInit(actor); });
}

} // namespace

// The Hyrule page: C-left/down/right on the hammer. Human Link only (the Great Fairy's Sword is his alone).
extern "C" int Combo_MMHammerAssign(PlayState* play, int btn) {
    EnsureHooks();
    if (btn < EQUIP_SLOT_C_LEFT || btn > EQUIP_SLOT_C_RIGHT ||
        gSaveContext.save.playerForm != PLAYER_FORM_HUMAN) {
        return 0;
    }
    // One two-handed item at a time: the hammer replaces the Great Fairy's Sword on any other button.
    for (int other = EQUIP_SLOT_C_LEFT; other <= EQUIP_SLOT_C_RIGHT; other++) {
        if (other != btn && BUTTON_ITEM_EQUIP(0, other) == ITEM_SWORD_GREAT_FAIRY) {
            BUTTON_ITEM_EQUIP(0, other) = ITEM_NONE;
            C_SLOT_EQUIP(0, other) = SLOT_NONE;
            Interface_LoadItemIcon(play, other);
        }
    }
    BUTTON_ITEM_EQUIP(0, btn) = ITEM_SWORD_GREAT_FAIRY;
    C_SLOT_EQUIP(0, btn) = SLOT_SWORD_GREAT_FAIRY;
    Interface_LoadItemIcon(play, btn);
    sHammerButton = btn;
    return 1;
}

extern "C" int Combo_MMHammerAssigned(void) {
    return HammerOnButton() ? 1 : 0;
}

// Interface_DrawItemIconTexture: the icon for a button showing a Hyrule item (an OoT resource path, drawn
// against oot.o2r), or NULL.
extern "C" const char* Combo_MMBoomerangButtonIcon(s16 button);

extern "C" const char* Combo_MMForeignButtonIcon(s16 button) {
    if (button == sHammerButton && HammerOnButton()) {
        return "__OTR__textures/icon_item_static/gItemIconHammerTex";
    }
    return Combo_MMBoomerangButtonIcon(button);
}

extern "C" int Combo_MMHammerGetButton(void) {
    return sHammerButton;
}

extern "C" void Combo_MMHammerSetButton(int btn) {
    sHammerButton = (btn >= EQUIP_SLOT_C_LEFT && btn <= EQUIP_SLOT_C_RIGHT) ? btn : 0;
}

extern "C" void Combo_MMHammerEnsureHooks(void) {
    EnsureHooks();
}

#endif // COMBO_BUILD
