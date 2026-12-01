// ComboShip Story mode: Hyrule's boomerang in Termina, on a C button.
//
// On the Hyrule page, C-left/down/right on the boomerang puts it on that C button. Underneath the button
// holds Termina's unused Slingshot item (human Link only, no ammo count, nothing else uses it); pressing it
// makes Link throw (Player_UseItem -> Player_Action_ComboBoomerang in z_player.c, the Deku Nut throw) and
// lets go of one of Termina's own boomerangs, the Zora fins' actor (ovl_En_Boom): it flies out, homes in on
// the Z-targeted enemy, hits it, picks up items on the way and comes back to Link. What you see is Hyrule's:
// the button shows Ocarina of Time's boomerang icon and the boomerang in flight is its model (oot.o2r).
//
// Which button is the boomerang is kept with the slot (bits 14-15 of combo.story.termGear). A Slingshot item
// left on a C button with no boomerang button set is the boomerang's leftover and is cleared.
#ifdef COMBO_BUILD

#include "ComboExport.h"
#include <libultraship/libultraship.h>
#include "2s2h/GameInteractor/GameInteractor.h"
#include "2s2h/BenPort.h"
#include "2s2h/Enhancements/FrameInterpolation/FrameInterpolation.h"

extern "C" {
#include <variables.h>
#include <functions.h>
#include <macros.h>
#include "overlays/actors/ovl_En_Boom/z_en_boom.h"
extern int gComboStoryMode;
extern PlayState* gPlayState;
}

namespace {

int sBoomButton = 0; // EQUIP_SLOT_C_LEFT..C_RIGHT, 0 = none
bool sHooked = false;

bool BoomOnButton() {
    return gComboStoryMode && sBoomButton >= EQUIP_SLOT_C_LEFT && sBoomButton <= EQUIP_SLOT_C_RIGHT &&
           BUTTON_ITEM_EQUIP(0, sBoomButton) == ITEM_SLINGSHOT;
}

void ClearButton(PlayState* play, int btn) {
    BUTTON_ITEM_EQUIP(0, btn) = ITEM_NONE;
    C_SLOT_EQUIP(0, btn) = SLOT_NONE;
    if (play != nullptr) {
        Interface_LoadItemIcon(play, btn);
    }
}

void PlayerUpdate(Actor* actor) {
    if (sBoomButton != 0 && !BoomOnButton()) {
        sBoomButton = 0; // something else went on that button
    }
}

// Leftovers: a Slingshot item on a C button that is not the boomerang's.
void PlayerInit(Actor* actor) {
    PlayState* play = gPlayState;
    if (play == nullptr) {
        return;
    }
    for (int btn = EQUIP_SLOT_C_LEFT; btn <= EQUIP_SLOT_C_RIGHT; btn++) {
        if (BUTTON_ITEM_EQUIP(0, btn) == ITEM_SLINGSHOT && (btn != sBoomButton || !gComboStoryMode)) {
            ClearButton(play, btn);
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

// Termina's boomerang actor, drawn as Hyrule's (ovl_En_Boom's draw with Ocarina of Time's model: its spin,
// and the trail at the blade's ends).
void Combo_MMBoomerangDraw(Actor* thisx, PlayState* play) {
    EnBoom* boom = (EnBoom*)thisx;
    static Vec3f sTip1 = { -960.0f, 0.0f, 0.0f };
    static Vec3f sTip2 = { 960.0f, 0.0f, 0.0f };
    Vec3f tip1;
    Vec3f tip2;

    OPEN_DISPS(play->state.gfxCtx);

    Matrix_RotateYS(boom->actor.world.rot.y, MTXMODE_APPLY);
    Matrix_RotateZS(0x1F40, MTXMODE_APPLY);
    Matrix_RotateXS(boom->actor.world.rot.x, MTXMODE_APPLY);
    Matrix_MultVec3f(&sTip1, &tip1);
    Matrix_MultVec3f(&sTip2, &tip2);

    if (func_80126440(play, &boom->collider, &boom->weaponInfo, &tip1, &tip2)) {
        EffectBlure_AddVertex((EffectBlure*)Effect_GetByIndex(boom->effectIndex), &tip1, &tip2);
    }

    Gfx_SetupDL25_Opa(play->state.gfxCtx);
    Matrix_RotateYS(boom->unk_1CD * 0x2EE0, MTXMODE_APPLY);

    MATRIX_FINALIZE_AND_LOAD(POLY_OPA_DISP++, play->state.gfxCtx);
    gSPDisplayList(POLY_OPA_DISP++, (Gfx*)"__OTR__@oot:objects/gameplay_keep/gBoomerangRefDL");

    CLOSE_DISPS(play->state.gfxCtx);
}

// Player_UseItem: may the boomerang go now?
extern "C" s32 Combo_MMBoomerangCanThrow(PlayState* play, Player* player) {
    (void)play;
    (void)player;
    return BoomOnButton() ? 1 : 0;
}

// Player_Action_ComboBoomerang, on the throw's release frame: one boomerang, from Link's right hand, toward
// the Z-targeted actor if there is one (ovl_En_Boom homes in), else straight ahead.
extern "C" Actor* Combo_MMBoomerangSpawn(PlayState* play, Player* player) {
    Vec3f pos = player->bodyPartsPos[PLAYER_BODYPART_RIGHT_HAND];
    pos.y = player->actor.world.pos.y + 30.0f;
    EnBoom* boom =
        (EnBoom*)Actor_Spawn(&play->actorCtx, play, ACTOR_EN_BOOM, pos.x, pos.y, pos.z, player->actor.focus.rot.x,
                             player->actor.shape.rot.y, 0, ZORA_BOOMERANG_LEFT);
    if (boom == nullptr) {
        return nullptr;
    }
    boom->moveTo = player->focusActor;
    if (boom->moveTo != nullptr) {
        boom->unk_1CF = 0x10;
    }
    boom->unk_1CC = boom->unk_1CF + 0x24; // how long it flies out
    boom->actor.draw = Combo_MMBoomerangDraw;
    // Not flagged as a Zora throw (PLAYER_STATE1_ZORA_BOOMERANG_THROWN): that puts the camera on the boomerang,
    // which Hyrule's doesn't do. zoraBoomerangActor alone keeps it to one at a time (ovl_En_Boom clears it).
    player->zoraBoomerangActor = &boom->actor;
    return &boom->actor;
}

// The Hyrule page: C-left/down/right on the boomerang. Human Link only.
extern "C" int Combo_MMBoomerangAssign(PlayState* play, int btn) {
    EnsureHooks();
    if (btn < EQUIP_SLOT_C_LEFT || btn > EQUIP_SLOT_C_RIGHT ||
        gSaveContext.save.playerForm != PLAYER_FORM_HUMAN) {
        return 0;
    }
    for (int other = EQUIP_SLOT_C_LEFT; other <= EQUIP_SLOT_C_RIGHT; other++) {
        if (other != btn && BUTTON_ITEM_EQUIP(0, other) == ITEM_SLINGSHOT) {
            ClearButton(play, other);
        }
    }
    BUTTON_ITEM_EQUIP(0, btn) = ITEM_SLINGSHOT;
    C_SLOT_EQUIP(0, btn) = SLOT_NONE;
    Interface_LoadItemIcon(play, btn);
    sBoomButton = btn;
    return 1;
}

extern "C" int Combo_MMBoomerangAssigned(void) {
    return BoomOnButton() ? 1 : 0;
}

// Combo_MMForeignButtonIcon (ComboHammerMM.cpp): the boomerang button's icon, or NULL.
extern "C" const char* Combo_MMBoomerangButtonIcon(s16 button) {
    if (button == sBoomButton && BoomOnButton()) {
        return "__OTR__textures/icon_item_static/gItemIconBoomerangTex";
    }
    return nullptr;
}

extern "C" int Combo_MMBoomerangGetButton(void) {
    return sBoomButton;
}

extern "C" void Combo_MMBoomerangSetButton(int btn) {
    sBoomButton = (btn >= EQUIP_SLOT_C_LEFT && btn <= EQUIP_SLOT_C_RIGHT) ? btn : 0;
}

extern "C" void Combo_MMBoomerangEnsureHooks(void) {
    EnsureHooks();
}

#endif // COMBO_BUILD
