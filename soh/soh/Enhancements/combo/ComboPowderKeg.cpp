// ComboShip Story mode: Termina's Powder Keg in Hyrule.
//
// A on the Powder Keg on the Termina page readies one; when the pause menu closes, Link sets it down in
// front of him with its fuse lit, and he can pick it up and carry or throw it like a bomb. It is Hyrule's
// own bomb actor (EnBom) underneath, so everything that reacts to bombs reacts to it, but it is drawn with
// Majora's Mask's keg model, burns a longer fuse, and goes off with a much bigger blast.
//
// One keg at a time (as in Termina); kegs aren't used up, since the Termina save isn't live here.
#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/frame_interpolation.h"
#include <string>

extern "C" {
#include "z64.h"
#include "macros.h"
#include "functions.h"
#include "variables.h"
#include "overlays/actors/ovl_En_Bom/z_en_bom.h"
extern int gComboStoryMode;
extern PlayState* gPlayState;
}

// Outside the anonymous namespace: OPEN_DISPS declares the frame-interpolation calls at block scope, and
// inside a namespace those would name namespace-scoped (unresolved) functions.
static void KegDraw(Actor* thisx, PlayState* play);

namespace {

constexpr s16 kKegFuse = 160;          // frames from being set down to the blast (a bomb burns 70)
constexpr f32 kKegScale = 0.03f;       // Majora's Mask's keg scale
constexpr f32 kExtraRadiusPerFrame = 14.0f; // on top of the bomb's 8/frame: about 2.5x a bomb's blast

bool sPending = false;
EnBom* sKeg = nullptr;
bool sHooked = false;
bool sKegFresh = false; // its fuse is set on its first update (Actor_Spawn defers the actor's init)

// After EnBom's own update each frame.
void KegUpdate(void* actorPtr) {
    if (sKeg == nullptr || actorPtr != (void*)sKeg) {
        return;
    }
    Actor* a = &sKeg->actor;
    if (sKegFresh) {
        sKegFresh = false;
        sKeg->timer = kKegFuse;
    }
    if (a->params == BOMB_BODY) {
        Actor_SetScale(a, kKegScale); // a bomb stays invisible until its fuse is short; a keg is always there
        a->shape.rot.z = 0;
    } else {
        // Exploding: the blast sphere grows faster than a bomb's.
        auto& sphere = sKeg->explosionCollider.elements[0].dim.worldSphere;
        if (sKeg->timer == 10) {
            // First frame of the blast: a second, bigger burst and a harder quake.
            Vec3f pos = a->world.pos;
            Vec3f zero = { 0.0f, 0.0f, 0.0f };
            Vec3f accel = { 0.0f, 0.1f, 0.0f };
            pos.y += 25.0f;
            EffectSsBomb2_SpawnLayered(gPlayState, &pos, &zero, &accel, 220, 60);
            Camera_AddQuake(&gPlayState->mainCamera, 2, 0x10, 0x10);
        }
        sphere.radius += (s16)kExtraRadiusPerFrame;
    }
}

bool CanSetDown(PlayState* play, Player* player) {
    if (play->pauseCtx.state != 0 || play->pauseCtx.debugState != 0 || Player_InCsMode(play)) {
        return false;
    }
    if (!(player->actor.bgCheckFlags & BGCHECKFLAG_GROUND)) {
        return false;
    }
    return !(player->stateFlags1 &
             (PLAYER_STATE1_LOADING | PLAYER_STATE1_TALKING | PLAYER_STATE1_DEAD | PLAYER_STATE1_CARRYING_ACTOR |
              PLAYER_STATE1_HANGING_OFF_LEDGE | PLAYER_STATE1_CLIMBING_LEDGE | PLAYER_STATE1_CLIMBING_LADDER |
              PLAYER_STATE1_ON_HORSE | PLAYER_STATE1_IN_WATER | PLAYER_STATE1_IN_ITEM_CS | PLAYER_STATE1_IN_CUTSCENE |
              PLAYER_STATE1_GETTING_ITEM | PLAYER_STATE1_FIRST_PERSON));
}

void PlayerUpdate() {
    PlayState* play = gPlayState;
    if (!sPending || play == nullptr) {
        return;
    }
    if (!gComboStoryMode) {
        sPending = false;
        return;
    }
    Player* player = GET_PLAYER(play);
    if (player == nullptr || !CanSetDown(play, player)) {
        return;
    }
    sPending = false;
    const s16 yaw = player->actor.shape.rot.y;
    const f32 x = player->actor.world.pos.x + Math_SinS(yaw) * 40.0f;
    const f32 z = player->actor.world.pos.z + Math_CosS(yaw) * 40.0f;
    Actor* a = Actor_Spawn(&play->actorCtx, play, ACTOR_EN_BOM, x, player->actor.world.pos.y + 10.0f, z, 0, yaw, 0,
                           BOMB_BODY);
    if (a == nullptr) {
        return;
    }
    sKeg = (EnBom*)a;
    sKeg->timer = kKegFuse;
    sKegFresh = true;
    a->draw = KegDraw;
    Actor_SetScale(a, kKegScale);
    a->colChkInfo.mass = MASS_HEAVY;
    Audio_PlayActorSound2(a, NA_SE_EV_PUT_DOWN_WOODBOX);
}

void EnsureHooks() {
    if (sHooked || GameInteractor::Instance == nullptr) {
        return;
    }
    sHooked = true;
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnPlayerUpdate>([]() { PlayerUpdate(); });
    GameInteractor::Instance->RegisterGameHookForID<GameInteractor::OnActorUpdate>(
        ACTOR_EN_BOM, [](void* actor) { KegUpdate(actor); });
    GameInteractor::Instance->RegisterGameHookForID<GameInteractor::OnActorKill>(ACTOR_EN_BOM, [](void* actor) {
        if (actor == (void*)sKeg) {
            sKeg = nullptr;
        }
    });
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnSceneInit>([](int16_t) {
        sKeg = nullptr; // the scene's actors are gone
        sPending = false;
    });
}

} // namespace

static void KegDraw(Actor* thisx, PlayState* play) {
    EnBom* bom = (EnBom*)thisx;
    if (thisx->params != BOMB_BODY) {
        return;
    }
    OPEN_DISPS(play->state.gfxCtx);
    Gfx_SetupDL_25Opa(play->state.gfxCtx);
    gSPMatrix(POLY_OPA_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    // The fuse's glow, as Hyrule's bomb flashes red before it blows.
    gDPSetEnvColor(POLY_OPA_DISP++, 255, 255 - (s16)bom->flashIntensity, 255 - (s16)bom->flashIntensity, 255);
    gSPDisplayList(POLY_OPA_DISP++, (Gfx*)"__OTR__@mm:overlays/ovl_En_Bom/gPowderKegBarrelDL");
    gSPDisplayList(POLY_OPA_DISP++, (Gfx*)"__OTR__@mm:overlays/ovl_En_Bom/gPowderKegGoronSkullDL");
    CLOSE_DISPS(play->state.gfxCtx);
    Collider_UpdateSpheres(0, &bom->explosionCollider);
}


// Called on the game thread whenever the Termina page draws, so the hooks are in before a keg is readied.
extern "C" void Combo_PowderKegEnsureHooks(void) {
    EnsureHooks();
}

// A on the Powder Keg. Returns false (refusal sound) when a keg is already out.
extern "C" int Combo_PowderKegReady(void) {
    EnsureHooks();
    if (sKeg != nullptr || sPending) {
        return 0;
    }
    sPending = true;
    return 1;
}

extern "C" int Combo_PowderKegPending(void) {
    return sPending ? 1 : 0;
}
