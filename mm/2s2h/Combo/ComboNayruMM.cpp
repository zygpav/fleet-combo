// ComboShip Story mode: Hyrule's Nayru's Love in Termina.
//
// A on Nayru's Love on the Hyrule page readies it; when the pause menu closes it is cast (24 magic, as in
// Hyrule) and Link is wrapped in Ocarina of Time's blue crystal (its own display lists, from oot.o2r) and
// takes no damage for 1200 frames, flickering out at the end exactly like Hyrule's. Majora's Mask has the
// same invincibility mechanism Hyrule's spell uses (a negative Player::invincibilityTimer).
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
extern int gComboStoryMode;
extern PlayState* gPlayState;
}

static void NayruDraw();

namespace {

constexpr s16 kNayruCost = 24; // OoT sMagicSpellCosts
constexpr s32 kNayruDuration = 1200; // OoT's nayrusLoveTimer limit

bool sPending = false;
bool sActive = false;
s32 sTimer = 0;     // frames since cast (OoT's nayrusLoveTimer)
s32 sDrawTimer = 0; // frames of the crystal's grow-in (OoT's MagicDark timer)
s16 sRotY = 0;
u8 sAlpha = 0;
Vec3f sPos = { 0.0f, 0.0f, 0.0f };
bool sPosValid = false;
bool sHooked = false;

bool CanCast(PlayState* play, Player* player) {
    if (play->pauseCtx.state != 0 || play->pauseCtx.debugEditor != 0 || Player_InCsMode(play)) {
        return false;
    }
    return !(player->stateFlags1 & (PLAYER_STATE1_DEAD | PLAYER_STATE1_TALKING));
}

void End(Player* player) {
    if (sActive && player != nullptr) {
        player->invincibilityTimer = 0;
    }
    // The meter flashes while the spell lasts (as in Hyrule); stop it so magic can be used again.
    if (sActive && gPlayState != nullptr && gSaveContext.magicState == MAGIC_STATE_METER_FLASH_1) {
        Magic_Reset(gPlayState);
    }
    sActive = false;
    sTimer = 0;
    sPosValid = false;
}

void PlayerUpdate(Actor* actor) {
    PlayState* play = gPlayState;
    Player* player = (Player*)actor;
    if (play == nullptr) {
        return;
    }
    if (!gComboStoryMode) {
        sPending = false;
        End(player);
        return;
    }
    if (sPending && CanCast(play, player)) {
        sPending = false;
        if (Magic_Consume(play, kNayruCost, MAGIC_CONSUME_NOW)) {
            sActive = true;
            sTimer = 0;
            sDrawTimer = 0;
            sAlpha = 0;
            Actor_PlaySfx(actor, NA_SE_PL_MAGIC_SOUL_BALL);
        } else {
            Audio_PlaySfx(NA_SE_SY_ERROR);
        }
    }
    if (!sActive) {
        return;
    }
    // A song ends it, as in Hyrule.
    const s32 msgMode = play->msgCtx.msgMode;
    if (sTimer >= kNayruDuration || msgMode == MSGMODE_SONG_PLAYED ||
        (player->stateFlags1 & PLAYER_STATE1_DEAD)) {
        End(player);
        return;
    }
    player->invincibilityTimer = -100;

    // The crystal's fade, from MagicDark_DiamondUpdate.
    const u8 growIn = (sDrawTimer < 20) ? (u8)(sDrawTimer * 12) : 255;
    s32 alpha;
    if (sTimer >= 1180) {
        alpha = 15595 - (sTimer * 13);
        if (sTimer & 1) {
            alpha >>= 1;
        }
    } else if (sTimer >= 1100) {
        alpha = (u8)(sTimer << 7) + 127;
    } else {
        alpha = 255;
    }
    if (alpha > growIn) {
        alpha = growIn;
    }
    sAlpha = (u8)CLAMP(alpha, 0, 255);
    sRotY += 0x3E8;
    sDrawTimer++;
    sTimer++;
    Actor_PlaySfx_Flagged(actor, (sTimer < 1100 ? NA_SE_PL_MAGIC_SOUL_NORMAL : NA_SE_PL_MAGIC_SOUL_FLASH) - SFX_FLAG);

    // Follow Link's waist, easing vertically like Hyrule's crystal.
    const Vec3f& waist = player->bodyPartsPos[PLAYER_BODYPART_WAIST];
    if (!sPosValid) {
        sPos = waist;
        sPosValid = true;
    }
    sPos.x = waist.x;
    sPos.z = waist.z;
    const f32 dy = waist.y - sPos.y;
    if (dy < -2.0f) {
        sPos.y = waist.y + 2.0f;
    } else if (dy > 2.0f) {
        sPos.y = waist.y - 2.0f;
    }
}

} // namespace

// After the world is drawn (OnPlayDrawWorldEnd): the crystal, from OoT's Magic_Dark overlay.
static void NayruDraw() {
    PlayState* play = gPlayState;
    if (!sActive || !sPosValid || play == nullptr || sAlpha == 0) {
        return;
    }
    Player* player = GET_PLAYER(play);
    const bool adultSize = player != nullptr && (player->transformation == PLAYER_FORM_FIERCE_DEITY ||
                                                 player->transformation == PLAYER_FORM_GORON);
    const f32 base = adultSize ? 0.6f : 0.4f;
    f32 sx;
    f32 sy;
    if (sDrawTimer < 20) {
        sx = (1.6f - (sDrawTimer * 0.03f)) * base;
        sy = ((sDrawTimer * 0.01f) + 0.8f) * base;
    } else {
        sx = base;
        sy = base;
    }
    sx *= 1.3f;
    const s16 yaw = sRotY + Camera_GetCamDirYaw(GET_ACTIVE_CAM(play));
    const u32 frames = play->gameplayFrames;

    OPEN_DISPS(play->state.gfxCtx);
    Gfx_SetupDL25_Xlu(play->state.gfxCtx);
    Matrix_Translate(sPos.x, sPos.y, sPos.z, MTXMODE_NEW);
    Matrix_Scale(sx, sy, sx, MTXMODE_APPLY);
    Matrix_RotateYS(yaw, MTXMODE_APPLY);
    MATRIX_FINALIZE_AND_LOAD(POLY_XLU_DISP++, play->state.gfxCtx);
    gDPSetPrimColor(POLY_XLU_DISP++, 0, 0, 170, 255, 255, (s32)(sAlpha * 0.6f) & 0xFF);
    gDPSetEnvColor(POLY_XLU_DISP++, 0, 100, 255, 128);
    gSPDisplayList(POLY_XLU_DISP++, (Gfx*)"__OTR__@oot:overlays/ovl_Magic_Dark/sDiamondMaterialDL");
    gSPDisplayList(POLY_XLU_DISP++, Gfx_TwoTexScroll(play->state.gfxCtx, 0, frames * 2, frames * -4, 32, 32, 1, 0,
                                                     frames * -16, 64, 32));
    gSPDisplayList(POLY_XLU_DISP++, (Gfx*)"__OTR__@oot:overlays/ovl_Magic_Dark/sDiamondModelDL");
    CLOSE_DISPS(play->state.gfxCtx);
}

static void EnsureHooks() {
    if (sHooked || GameInteractor::Instance == nullptr) {
        return;
    }
    sHooked = true;
    GameInteractor::Instance->RegisterGameHookForID<GameInteractor::OnActorUpdate>(
        ACTOR_PLAYER, [](Actor* actor) { PlayerUpdate(actor); });
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnPlayDrawWorldEnd>([]() { NayruDraw(); });
}

// A on Nayru's Love. Returns 0 (refusal) if it can't be cast: no magic meter, too little magic, or it is
// already up.
extern "C" int Combo_MMNayruReady(void) {
    EnsureHooks();
    if (sActive || sPending || !gSaveContext.save.saveInfo.playerData.isMagicAcquired ||
        gSaveContext.save.saveInfo.playerData.magic < kNayruCost) {
        return 0;
    }
    sPending = true;
    return 1;
}

extern "C" int Combo_MMNayruUsable(void) {
    return gSaveContext.save.saveInfo.playerData.isMagicAcquired ? 1 : 0;
}

extern "C" int Combo_MMNayruReadied(void) {
    return (sPending || sActive) ? 1 : 0;
}

extern "C" void Combo_MMNayruEnsureHooks(void) {
    EnsureHooks();
}

#endif // COMBO_BUILD
