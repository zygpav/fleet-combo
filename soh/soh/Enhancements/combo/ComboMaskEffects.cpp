// ComboShip Story mode: what Termina's masks do when Link wears them in Hyrule.
//
// The masks Hyrule has too (Keaton, Bunny Hood, Mask of Truth...) already work the Hyrule way; these are
// Termina's own effects, made with Hyrule's pieces:
//   Blast Mask       B sets off an explosion at Link's face (it hurts him, as in Termina), then about ten
//                    seconds before it is ready again; meanwhile B is the sword.
//   Stone Mask       Enemies, the Gerudo Fortress guards and the castle courtyard guards don't notice Link
//                    (they are told he is far away; walking into them still hurts).
//   Gibdo Mask       ReDeads and Gibdos leave Link alone (no freezing scream either).
//   Captain's Hat    Stalchildren leave Link alone.
//   Bunny Hood       Termina's 1.5x running speed (unless Ship's own Bunny Hood setting already does).
//   Great Fairy's    Rupees, hearts and other drops nearby drift to Link.
//   Bremen Mask      Cuccos and dogs nearby follow Link.
#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/Enhancements/BunnyHood.h"

extern "C" {
#include "z64.h"
#include "macros.h"
#include "functions.h"
#include "variables.h"
#include "overlays/actors/ovl_En_Bom/z_en_bom.h"
extern int gComboStoryMode;
extern PlayState* gPlayState;
int Combo_StoryWornMask(void);
}

namespace {

constexpr int kMaskBunny = 0x39;
constexpr int kMaskGreatFairy = 0x40;
constexpr int kMaskGibdo = 0x41;
constexpr int kMaskCaptain = 0x44;
constexpr int kMaskStone = 0x45;
constexpr int kMaskBremen = 0x46;
constexpr int kMaskBlast = 0x47;

constexpr int kBlastCooldown = 310; // Termina's (Player blastMaskTimer)
constexpr f32 kUnnoticed = 30000.0f;

bool sHooked = false;
int sBlastCooldown = 0;
Actor* sBlastBomb = nullptr; // spawned this frame, its fuse set on its first update

int Worn() {
    return gComboStoryMode ? Combo_StoryWornMask() : 0xFF;
}

void Hide(Actor* actor) {
    actor->xzDistToPlayer = kUnnoticed;
    actor->yDistToPlayer = kUnnoticed;
    actor->xyzDistToPlayerSq = kUnnoticed * kUnnoticed;
}

bool StoneIgnores(Actor* actor) {
    if (actor->category == ACTORCAT_ENEMY) {
        return true;
    }
    switch (actor->id) {
        case ACTOR_EN_GE2:      // Gerudo Fortress patrols
        case ACTOR_EN_HEISHI1:  // castle courtyard guards
            return true;
        default:
            return false;
    }
}

// The B press, before Player_Update reads it.
void BlastMaskButton(PlayState* play, Player* player) {
    if (sBlastCooldown > 0) {
        sBlastCooldown--;
    }
    Input* input = &play->state.input[0];
    if (!CHECK_BTN_ALL(input->press.button, BTN_B) || sBlastCooldown > 0 || player->csAction != 0 ||
        play->msgCtx.msgMode != MSGMODE_NONE ||
        (player->stateFlags1 & (PLAYER_STATE1_CARRYING_ACTOR | PLAYER_STATE1_ON_HORSE | PLAYER_STATE1_IN_CUTSCENE |
                                PLAYER_STATE1_CLIMBING_LADDER | PLAYER_STATE1_HANGING_OFF_LEDGE))) {
        return;
    }
    Vec3f pos = player->actor.focus.pos;
    pos.x += Math_SinS(player->actor.shape.rot.y) * 10.0f;
    pos.z += Math_CosS(player->actor.shape.rot.y) * 10.0f;
    Actor* bomb = Actor_Spawn(&play->actorCtx, play, ACTOR_EN_BOM, pos.x, pos.y, pos.z, 0, 0, 0, BOMB_BODY);
    if (bomb == nullptr) {
        return;
    }
    bomb->draw = NULL; // just the blast
    sBlastBomb = bomb;
    sBlastCooldown = kBlastCooldown;
    input->press.button &= ~BTN_B; // no sword swing with it
}

void BeforeUpdate(Actor* actor) {
    PlayState* play = gPlayState;
    const int mask = Worn();
    if (play == nullptr) {
        return;
    }
    if (actor == sBlastBomb) {
        ((EnBom*)actor)->timer = 1; // goes off now
        sBlastBomb = nullptr;
        return;
    }
    if (mask == 0xFF) {
        return;
    }
    Player* player = GET_PLAYER(play);
    if (actor == &player->actor) {
        if (mask == kMaskBlast) {
            BlastMaskButton(play, player);
        }
        return;
    }
    switch (mask) {
        case kMaskStone:
            if (StoneIgnores(actor)) {
                Hide(actor);
            }
            break;
        case kMaskGibdo:
            if (actor->id == ACTOR_EN_RD) {
                Hide(actor);
            }
            break;
        case kMaskCaptain:
            if (actor->id == ACTOR_EN_SKB) {
                Hide(actor);
            }
            break;
        default:
            break;
    }
}

void AfterUpdate(Actor* actor) {
    PlayState* play = gPlayState;
    const int mask = Worn();
    if (play == nullptr || (mask != kMaskGreatFairy && mask != kMaskBremen)) {
        return;
    }
    Player* player = GET_PLAYER(play);
    Vec3f target = player->actor.world.pos;
    if (mask == kMaskGreatFairy && actor->id == ACTOR_EN_ITEM00 && actor->xzDistToPlayer < 400.0f &&
        actor->xzDistToPlayer > 10.0f) {
        // Drops drift in (Termina's mask draws in Stray Fairies).
        target.y += 20.0f;
        Math_ApproachF(&actor->world.pos.x, target.x, 0.15f, 8.0f);
        Math_ApproachF(&actor->world.pos.y, target.y, 0.15f, 8.0f);
        Math_ApproachF(&actor->world.pos.z, target.z, 0.15f, 8.0f);
    } else if (mask == kMaskBremen && (actor->id == ACTOR_EN_NIW || actor->id == ACTOR_EN_DOG) &&
               actor->xzDistToPlayer < 500.0f && actor->xzDistToPlayer > 60.0f) {
        // Follow along behind Link, at his pace.
        const f32 speed = CLAMP(player->linearVelocity, 2.0f, 8.0f);
        const s16 yaw = Math_Vec3f_Yaw(&actor->world.pos, &target);
        actor->world.pos.x += Math_SinS(yaw) * speed;
        actor->world.pos.z += Math_CosS(yaw) * speed;
        actor->world.rot.y = actor->shape.rot.y = yaw;
    }
}

void EnsureHooks() {
    if (sHooked || GameInteractor::Instance == nullptr) {
        return;
    }
    sHooked = true;
    GameInteractor::Instance->RegisterGameHook<GameInteractor::ShouldActorUpdate>(
        [](void* actor, bool* result) { BeforeUpdate((Actor*)actor); });
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnActorUpdate>(
        [](void* actor) { AfterUpdate((Actor*)actor); });
    REGISTER_VB_SHOULD(VB_PLAYER_MODIFY_RUN_SPEED, {
        Player* player = va_arg(args, Player*);
        f32* speedTarget = va_arg(args, f32*);
        if (Worn() == kMaskBunny && player->currentMask == PLAYER_MASK_BUNNY &&
            Ship_GetBunnyHoodMode() == BUNNY_HOOD_VANILLA) {
            *speedTarget *= 1.5f;
        }
    });
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnSceneInit>([](int16_t) {
        sBlastBomb = nullptr;
        sBlastCooldown = 0;
    });
}

} // namespace

extern "C" void Combo_MaskEffectsEnsureHooks(void) {
    EnsureHooks();
}
