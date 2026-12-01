// ComboShip Story mode: Hyrule's Farore's Wind in Termina.
//
// A on Farore's Wind on the Hyrule page readies it; when the pause menu closes it is cast for 12 magic:
//  - with no warp point, it sets one where Link stands;
//  - with one set, it takes Link back to it (green fade, as in Hyrule) and the point is used up.
// Like the Song of Soaring, it can't be used where Termina forbids soaring. The warp point is kept until it
// is used, the file changes, or Termina's three days start over.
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
}

namespace {

constexpr s16 kFaroreCost = 12; // OoT sMagicSpellCosts

struct WarpPoint {
    bool set = false;
    u16 entrance = 0;
    s8 room = 0;
    Vec3f pos = { 0.0f, 0.0f, 0.0f };
    s16 yaw = 0;
    s32 day = 0; // the cycle's day it was set on; a new cycle (day going back) dispels it
};

bool sPending = false;
WarpPoint sPoint;
bool sHooked = false;
bool sResetMeter = false; // the cast is instant: stop the meter flashing once the magic is taken

bool Allowed(PlayState* play) {
    return play->interfaceCtx.restrictions.songOfSoaring == 0;
}

bool CanCast(PlayState* play, Player* player) {
    if (play->pauseCtx.state != 0 || play->pauseCtx.debugEditor != 0 || Player_InCsMode(play)) {
        return false;
    }
    if (play->transitionTrigger != TRANS_TRIGGER_OFF || play->transitionMode != TRANS_MODE_OFF) {
        return false;
    }
    return !(player->stateFlags1 & (PLAYER_STATE1_DEAD | PLAYER_STATE1_TALKING));
}

void PlayerUpdate(Actor* actor) {
    PlayState* play = gPlayState;
    Player* player = (Player*)actor;
    if (play == nullptr) {
        return;
    }
    if (!gComboStoryMode) {
        sPending = false;
        sPoint.set = false;
        return;
    }
    if (sResetMeter && gSaveContext.magicState == MAGIC_STATE_METER_FLASH_1) {
        sResetMeter = false;
        Magic_Reset(play);
    }
    // A new cycle starts over on day 1 (or 0, before the first dawn): the point goes with it.
    if (sPoint.set && (s32)gSaveContext.save.day < sPoint.day) {
        sPoint.set = false;
    }
    if (!sPending || !CanCast(play, player)) {
        return;
    }
    sPending = false;
    const bool grounded = (actor->bgCheckFlags & BGCHECKFLAG_GROUND) != 0;
    if (!Allowed(play) || (!sPoint.set && !grounded) || !Magic_Consume(play, kFaroreCost, MAGIC_CONSUME_NOW)) {
        Audio_PlaySfx(NA_SE_SY_ERROR);
        return;
    }
    sResetMeter = true;
    if (!sPoint.set) {
        sPoint.set = true;
        sPoint.entrance = gSaveContext.save.entrance;
        sPoint.room = play->roomCtx.curRoom.num;
        sPoint.pos = actor->world.pos;
        sPoint.yaw = actor->shape.rot.y;
        sPoint.day = (s32)gSaveContext.save.day;
        Actor_PlaySfx(actor, NA_SE_PL_MAGIC_WIND_NORMAL);
        return;
    }
    // Return: through the RETURN respawn slot, which Player reads on arrival (respawnFlag 2).
    Play_SetRespawnData(play, RESPAWN_MODE_RETURN, sPoint.entrance, sPoint.room,
                        PLAYER_PARAMS(0xFF, PLAYER_START_MODE_D), &sPoint.pos, sPoint.yaw);
    gSaveContext.respawn[RESPAWN_MODE_RETURN].tempSwitchFlags = 0;
    gSaveContext.respawn[RESPAWN_MODE_RETURN].unk_18 = 0;
    gSaveContext.respawn[RESPAWN_MODE_RETURN].tempCollectFlags = 0;
    play->nextEntrance = sPoint.entrance;
    gSaveContext.respawnFlag = 2;
    play->transitionTrigger = TRANS_TRIGGER_START;
    play->transitionType = TRANS_TYPE_FADE_GREEN;
    gSaveContext.nextTransitionType = TRANS_TYPE_FADE_GREEN;
    sPoint.set = false;
    Actor_PlaySfx(actor, NA_SE_PL_MAGIC_WIND_WARP);
}

void EnsureHooks() {
    if (sHooked || GameInteractor::Instance == nullptr) {
        return;
    }
    sHooked = true;
    GameInteractor::Instance->RegisterGameHookForID<GameInteractor::OnActorUpdate>(
        ACTOR_PLAYER, [](Actor* actor) { PlayerUpdate(actor); });
}

} // namespace

extern "C" int Combo_MMFaroreReady(void) {
    EnsureHooks();
    if (sPending || !gSaveContext.save.saveInfo.playerData.isMagicAcquired ||
        gSaveContext.save.saveInfo.playerData.magic < kFaroreCost) {
        return 0;
    }
    sPending = true;
    return 1;
}

// Outlined on the page while a warp point is set (or a cast is readied).
extern "C" int Combo_MMFaroreMarked(void) {
    return (sPending || sPoint.set) ? 1 : 0;
}

extern "C" void Combo_MMFaroreEnsureHooks(void) {
    EnsureHooks();
}

// A new file: no warp point carried over.
extern "C" void Combo_MMFaroreReset(void) {
    sPending = false;
    sPoint.set = false;
}

#endif // COMBO_BUILD
