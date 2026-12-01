// ComboShip Story mode: Hyrule's Din's Fire in Termina.
//
// A on Din's Fire on the Hyrule page readies it; when the pause menu closes it is cast for 12 magic, as in
// Hyrule. It follows Ocarina of Time's MagicFire step by step: the dome swells out of Link for 30 frames,
// holds for 25, then bursts outward and fades, with the orange screen tint. It is drawn with OoT's own
// dome (display lists, texture and vertices from oot.o2r), and it burns with a fire-arrow hit, which is
// how Majora's Mask's enemies know fire.
#ifdef COMBO_BUILD

#include "ComboExport.h"
#include <libultraship/libultraship.h>
#include <ship/resource/CrossRMRegistry.h>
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

static void DinsDraw();

namespace {

constexpr s16 kDinsCost = 12; // OoT sMagicSpellCosts

enum DinsAction { DINS_OFF, DINS_INIT, DINS_EXPAND_SLOWLY, DINS_STOP_EXPANDING, DINS_EXPAND_QUICKLY };
enum DinsTint { TINT_NONE, TINT_FADE_IN, TINT_MAINTAIN, TINT_FADE_OUT, TINT_FINISHED };

bool sPending = false;
int sAction = DINS_OFF;
s32 sActionTimer = 0;
f32 sScale = 0.0f;
f32 sScalingSpeed = 0.0f;
f32 sAlphaMul = 0.0f;
int sTint = TINT_NONE;
s32 sTintTimer = 0;
f32 sTintIntensity = 0.0f;
Vec3f sPos = { 0.0f, 0.0f, 0.0f };
bool sHooked = false;

ColliderCylinder sCollider;
bool sColliderReady = false;
Player* sColliderOwner = nullptr;

ColliderCylinderInit sCylinderInit = {
    {
        COL_MATERIAL_NONE,
        AT_ON | AT_TYPE_PLAYER,
        AC_NONE,
        OC1_NONE,
        OC2_TYPE_PLAYER,
        COLSHAPE_CYLINDER,
    },
    {
        ELEM_MATERIAL_UNK0,
        { DMG_FIRE_ARROW, 0x00, 0x02 },
        { 0x00000000, 0x00, 0x00 },
        ATELEM_ON | ATELEM_SFX_NONE,
        ACELEM_NONE,
        OCELEM_NONE,
    },
    { 9, 9, 0, { 0, 0, 0 } },
};

// OoT's sVertexIndices (z_magic_fire.c): the dome's rim vertices whose alpha follows the fade.
const u8 kVertexIndices[] = {
    3,  4,  5,  6,  7,  8,  9,  10, 16, 17, 18, 19, 25, 26, 27, 32, 35, 36, 37, 38,
    39, 45, 46, 47, 52, 53, 54, 59, 60, 61, 67, 68, 69, 70, 71, 72, 0,  1,  11, 12,
    14, 20, 21, 23, 28, 30, 33, 34, 40, 41, 43, 48, 50, 55, 57, 62, 64, 65, 73, 74,
};

bool CanCast(PlayState* play, Player* player) {
    if (play->pauseCtx.state != 0 || play->pauseCtx.debugEditor != 0 || Player_InCsMode(play)) {
        return false;
    }
    return !(player->stateFlags1 & (PLAYER_STATE1_DEAD | PLAYER_STATE1_TALKING));
}

void Stop() {
    // The meter flashes while the spell lasts (as in Hyrule); stop it so magic can be used again.
    if (sAction != DINS_OFF && gPlayState != nullptr && gSaveContext.magicState == MAGIC_STATE_METER_FLASH_1) {
        Magic_Reset(gPlayState);
    }
    sAction = DINS_OFF;
    sTint = TINT_NONE;
}

void PlayerUpdate(Actor* actor) {
    PlayState* play = gPlayState;
    Player* player = (Player*)actor;
    if (play == nullptr) {
        return;
    }
    if (!gComboStoryMode) {
        sPending = false;
        Stop();
        return;
    }
    if (sPending && CanCast(play, player)) {
        sPending = false;
        if (Magic_Consume(play, kDinsCost, MAGIC_CONSUME_NOW)) {
            sAction = DINS_INIT;
            sTint = TINT_NONE;
            sTintTimer = 0;
            sTintIntensity = 0.0f;
            sActionTimer = 0;
            Actor_PlaySfx(actor, NA_SE_PL_MAGIC_FIRE);
        } else {
            Audio_PlaySfx(NA_SE_SY_ERROR);
        }
    }
    if (sAction == DINS_OFF) {
        return;
    }
    if (play->msgCtx.msgMode == MSGMODE_SONG_PLAYED) {
        Stop();
        return;
    }
    sPos = actor->world.pos;

    // The burn: a cylinder round Link sized to the dome, hitting as a fire arrow.
    if (!sColliderReady || sColliderOwner != player) {
        Collider_InitAndSetCylinder(play, &sCollider, actor, &sCylinderInit);
        sColliderReady = true;
        sColliderOwner = player;
    }
    if (sAction == DINS_EXPAND_SLOWLY || sAction == DINS_STOP_EXPANDING) {
        Collider_UpdateCylinder(actor, &sCollider);
        sCollider.dim.radius = (s16)(sScale * 325.0f);
        sCollider.dim.height = (s16)(sScale * 450.0f);
        sCollider.dim.yShift = (s16)(sScale * -225.0f);
        CollisionCheck_SetAT(play, &play->colChkCtx, &sCollider.base);
    }

    switch (sAction) {
        case DINS_INIT:
            sActionTimer = 30;
            sScale = 0.0f;
            sAlphaMul = 0.0f;
            sScalingSpeed = 0.08f;
            sAction = DINS_EXPAND_SLOWLY;
            break;
        case DINS_EXPAND_SLOWLY:
            Math_StepToF(&sAlphaMul, 1.0f, 1.0f / 30.0f);
            if (sActionTimer > 0) {
                Math_SmoothStepToF(&sScale, 0.4f, sScalingSpeed, 0.1f, 0.001f);
            } else {
                sActionTimer = 25;
                sAction = DINS_STOP_EXPANDING;
            }
            break;
        case DINS_STOP_EXPANDING:
            if (sActionTimer <= 0) {
                sActionTimer = 15;
                sAction = DINS_EXPAND_QUICKLY;
                sScalingSpeed = 0.05f;
            }
            break;
        case DINS_EXPAND_QUICKLY:
            sAlphaMul -= 8.0f / 119.00001f;
            sScale += sScalingSpeed;
            if (sAlphaMul <= 0.0f) {
                Stop();
                return;
            }
            break;
    }
    switch (sTint) {
        case TINT_NONE:
            if (sTintTimer <= 0) {
                sTintTimer = 20;
                sTint = TINT_FADE_IN;
            }
            break;
        case TINT_FADE_IN:
            sTintIntensity = 1.0f - (sTintTimer / 20.0f);
            if (sTintTimer <= 0) {
                sTintTimer = 45;
                sTint = TINT_MAINTAIN;
            }
            break;
        case TINT_MAINTAIN:
            if (sTintTimer <= 0) {
                sTintTimer = 5;
                sTint = TINT_FADE_OUT;
            }
            break;
        case TINT_FADE_OUT:
            sTintIntensity = sTintTimer / 5.0f;
            if (sTintTimer <= 0) {
                sTint = TINT_FINISHED;
            }
            break;
    }
    if (sActionTimer > 0) {
        sActionTimer--;
    }
    if (sTintTimer > 0) {
        sTintTimer--;
    }
}

// The rim fade lives in the dome's vertices (as in OoT, which edits them in place).
void SetRimAlpha() {
    auto rm = Ship::CrossRMRegistry::Get("oot");
    if (rm == nullptr) {
        return;
    }
    Vtx* vtx = (Vtx*)rm->GetResourceRawPointer("__OTR__overlays/ovl_Magic_Fire/sSphereVtx");
    if (vtx == nullptr) {
        return;
    }
    u8 alpha = (u8)(s32)(sAlphaMul * 255);
    for (int i = 0; i < 36; i++) {
        vtx[kVertexIndices[i]].n.a = alpha;
    }
    alpha = (u8)(s32)(sAlphaMul * 76);
    for (int i = 36; i < 60; i++) {
        vtx[kVertexIndices[i]].n.a = alpha;
    }
}

} // namespace

// After the world is drawn (OnPlayDrawWorldEnd): MagicFire_Draw, with OoT's resources.
static void DinsDraw() {
    PlayState* play = gPlayState;
    if (sAction <= DINS_INIT || play == nullptr) {
        return;
    }
    const u32 frames = play->gameplayFrames;
    OPEN_DISPS(play->state.gfxCtx);
    // The screen tint.
    POLY_XLU_DISP = Gfx_SetupDL57(POLY_XLU_DISP);
    gDPSetPrimColor(POLY_XLU_DISP++, 0, 0, (u8)(s32)(60 * sTintIntensity), (u8)(s32)(20 * sTintIntensity), 0,
                    (u8)(s32)(120 * sTintIntensity));
    gDPSetAlphaDither(POLY_XLU_DISP++, G_AD_DISABLE);
    gDPSetColorDither(POLY_XLU_DISP++, G_CD_DISABLE);
    gDPFillRectangle(POLY_XLU_DISP++, 0, 0, 319, 239);
    // The dome.
    Gfx_SetupDL25_Xlu(play->state.gfxCtx);
    gDPSetPrimColor(POLY_XLU_DISP++, 0, 0x80, 255, 200, 0, (u8)(sAlphaMul * 255));
    gDPSetEnvColor(POLY_XLU_DISP++, 255, 0, 0, (u8)(sAlphaMul * 255));
    Matrix_Translate(sPos.x, sPos.y, sPos.z, MTXMODE_NEW);
    Matrix_Scale(sScale, sScale, sScale, MTXMODE_APPLY);
    Matrix_Scale(0.15f, 0.15f, 0.15f, MTXMODE_APPLY);
    MATRIX_FINALIZE_AND_LOAD(POLY_XLU_DISP++, play->state.gfxCtx);
    gDPPipeSync(POLY_XLU_DISP++);
    gSPComboRMPush(POLY_XLU_DISP++, "oot");
    gSPTexture(POLY_XLU_DISP++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_ON);
    gDPSetTextureLUT(POLY_XLU_DISP++, G_TT_NONE);
    gDPLoadTextureBlock(POLY_XLU_DISP++, (TexturePtr) "__OTR__overlays/ovl_Magic_Fire/sTex", G_IM_FMT_I, G_IM_SIZ_8b, 64, 64, 0,
                        G_TX_NOMIRROR | G_TX_WRAP, G_TX_NOMIRROR | G_TX_WRAP, 6, 6, 15, G_TX_NOLOD);
    gDPSetTile(POLY_XLU_DISP++, G_IM_FMT_I, G_IM_SIZ_8b, 8, 0, 1, 0, G_TX_NOMIRROR | G_TX_WRAP, 6, 14,
               G_TX_NOMIRROR | G_TX_WRAP, 6, 14);
    gDPSetTileSize(POLY_XLU_DISP++, 1, 0, 0, 252, 252);
    gSPComboRMPop(POLY_XLU_DISP++);
    gSPDisplayList(POLY_XLU_DISP++, (Gfx*)"__OTR__@oot:overlays/ovl_Magic_Fire/sMaterialDL");
    gSPDisplayList(POLY_XLU_DISP++,
                   Gfx_TwoTexScroll(play->state.gfxCtx, 0, (frames * 2) % 512, 511 - ((frames * 5) % 512), 64, 64, 1,
                                    (frames * 2) % 256, 255 - ((frames * 20) % 256), 32, 32));
    gSPDisplayList(POLY_XLU_DISP++, (Gfx*)"__OTR__@oot:overlays/ovl_Magic_Fire/sModelDL");
    CLOSE_DISPS(play->state.gfxCtx);
    SetRimAlpha();
}

static void EnsureHooks() {
    if (sHooked || GameInteractor::Instance == nullptr) {
        return;
    }
    sHooked = true;
    GameInteractor::Instance->RegisterGameHookForID<GameInteractor::OnActorUpdate>(
        ACTOR_PLAYER, [](Actor* actor) { PlayerUpdate(actor); });
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnPlayDrawWorldEnd>([]() { DinsDraw(); });
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnSceneInit>([](s8, s8) {
        sColliderReady = false; // the collider belonged to the old scene's Link
        Stop();
    });
}

extern "C" int Combo_MMDinsReady(void) {
    EnsureHooks();
    if (sAction != DINS_OFF || sPending || !gSaveContext.save.saveInfo.playerData.isMagicAcquired ||
        gSaveContext.save.saveInfo.playerData.magic < kDinsCost) {
        return 0;
    }
    sPending = true;
    return 1;
}

extern "C" int Combo_MMDinsReadied(void) {
    return (sPending || sAction != DINS_OFF) ? 1 : 0;
}

extern "C" void Combo_MMDinsEnsureHooks(void) {
    EnsureHooks();
}

#endif // COMBO_BUILD
