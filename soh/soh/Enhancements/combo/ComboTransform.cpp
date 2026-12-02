// ComboShip Story mode: Termina's transformation masks in Hyrule (stage 1: the body and its nature).
//
// Wearing the Deku, Goron, Zora or Fierce Deity Mask from the Termina page turns Link into that form. Both
// games' Link skeletons have the same 21 limbs in the same order, so Hyrule's own animations drive Termina's
// form bodies directly: Player_DrawGameplay asks Combo_FormDraw, which draws Majora's Mask's skeleton for
// the form (from mm.o2r, inside an "mm" resource bracket) with Link's current joint table.
//
// What each form is like so far:
//   Deku          small; can't swim (as in Termina, water sends him back to where he stood).
//   Goron         heavy: sinks and walks along the bottom, fire- and heat-proof.
//   Zora          breathes underwater and swims twice as fast.
//   Fierce Deity  Termina's strongest form.
// While transformed Link keeps only the ocarina among his items (Termina's forms play their own
// instruments); B still attacks. The forms' own moves (Goron roll, Zora fins, Deku bubble...) come next.
#include <libultraship/libultraship.h>
#include <ship/resource/CrossRMRegistry.h>
#include <ship/resource/ResourceManagerScope.h>
#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/frame_interpolation.h"
#include <cstring>
#include <string>
#include <unordered_map>

extern "C" {
#include "z64.h"
#include "macros.h"
#include "functions.h"
#include "variables.h"
extern int gComboStoryMode;
extern PlayState* gPlayState;
int Combo_StoryWornMask(void);
}

namespace {

enum Form { FORM_NONE = -1, FORM_FIERCE_DEITY, FORM_GORON, FORM_ZORA, FORM_DEKU };

struct FormModel {
    const char* skeleton;
    const char* eyes;  // segment 8 (NULL: the form's head draws its own)
    const char* mouth; // segment 9
    bool lodLimbs;     // the skeleton's limbs carry near/far display lists
};

const FormModel kModels[] = {
    { "__OTR__objects/object_link_boy/gLinkFierceDeitySkel", nullptr, nullptr, true },
    { "__OTR__objects/object_link_goron/gLinkGoronSkel", "__OTR__objects/object_link_goron/gLinkGoronEyesOpenTex",
      nullptr, false },
    { "__OTR__objects/object_link_zora/gLinkZoraSkel", "__OTR__objects/object_link_zora/gLinkZoraEyesOpenTex",
      "__OTR__objects/object_link_zora/gLinkZoraMouthClosedTex", true },
    { "__OTR__objects/object_link_nuts/gLinkDekuSkel", nullptr, nullptr, true },
};

bool sHooked = false;
int sLastForm = FORM_NONE;
int sFlash = 0;

int CurrentForm() {
    if (!gComboStoryMode) {
        return FORM_NONE;
    }
    switch (Combo_StoryWornMask()) {
        case 0x35: return FORM_FIERCE_DEITY;
        case 0x33: return FORM_GORON;
        case 0x34: return FORM_ZORA;
        case 0x32: return FORM_DEKU;
        default: return FORM_NONE;
    }
}

// Majora's Mask's skeleton for the form, loaded with Termina's resource manager active (its limbs load
// through whatever manager is active), checked once: NULL if anything is missing, and Link stays himself.
FlexSkeletonHeader* Skeleton(int form) {
    static FlexSkeletonHeader* sSkel[4] = {};
    static bool sTried[4] = {};
    if (sTried[form]) {
        return sSkel[form];
    }
    sTried[form] = true;
    auto mm = Ship::CrossRMRegistry::Get("mm");
    if (mm == nullptr) {
        return nullptr;
    }
    FlexSkeletonHeader* skel;
    {
        Ship::ResourceManagerScope scope(mm);
        skel = (FlexSkeletonHeader*)mm->GetResourceRawPointer(kModels[form].skeleton);
    }
    if (skel == nullptr || skel->sh.segment == nullptr || skel->sh.limbCount != PLAYER_LIMB_MAX - 1) {
        return nullptr;
    }
    for (int i = 0; i < skel->sh.limbCount; i++) {
        if (skel->sh.segment[i] == nullptr) {
            return nullptr;
        }
    }
    sSkel[form] = skel;
    return skel;
}

// Each frame, after Player_Update: the form's nature.
void PlayerUpdate() {
    PlayState* play = gPlayState;
    if (play == nullptr) {
        return;
    }
    Player* player = GET_PLAYER(play);
    const int form = CurrentForm();
    if (form != sLastForm) {
        if (form != FORM_NONE || sLastForm != FORM_NONE) {
            sFlash = 12; // the change's flash
            Sfx_PlaySfxCentered(NA_SE_SY_CAMERA_ZOOM_DOWN);
        }
        sLastForm = form;
        if (form == FORM_NONE) {
            // Back to Link's own tunic and boots.
            player->currentTunic = CUR_EQUIP_VALUE(EQUIP_TYPE_TUNIC) - 1;
            player->currentBoots = CUR_EQUIP_VALUE(EQUIP_TYPE_BOOTS) - 1;
        }
    }
    switch (form) {
        case FORM_GORON:
            player->currentTunic = PLAYER_TUNIC_GORON; // heat-proof
            player->currentBoots = PLAYER_BOOTS_IRON;  // heavy: sinks, walks the bottom
            break;
        case FORM_ZORA:
            player->currentTunic = PLAYER_TUNIC_ZORA; // breathes underwater
            break;
        case FORM_DEKU:
            // A Deku can't swim: water sends him back to where he last stood, like a fall (Termina's way).
            if ((player->stateFlags1 & PLAYER_STATE1_IN_WATER) && play->transitionTrigger == TRANS_TRIGGER_OFF) {
                Play_TriggerVoidOut(play);
            }
            break;
        default:
            break;
    }
    if (sFlash > 0) {
        sFlash--;
    }
}

void EnsureHooks() {
    if (sHooked || GameInteractor::Instance == nullptr) {
        return;
    }
    sHooked = true;
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnPlayerUpdate>([]() { PlayerUpdate(); });
    REGISTER_VB_SHOULD(VB_PLAYER_MODIFY_SWIM_SPEED, {
        [[maybe_unused]] Player* player = va_arg(args, Player*);
        f32* value = va_arg(args, f32*);
        if (CurrentForm() == FORM_ZORA) {
            *value *= 2.0f;
        }
    });
    // Only the ocarina while transformed.
    REGISTER_VB_SHOULD(VB_OVERRIDE_BUTTON_ITEM_USED, {
        s32* i = va_arg(args, s32*);
        [[maybe_unused]] Player* player = va_arg(args, Player*);
        s32* item = va_arg(args, s32*);
        if (CurrentForm() != FORM_NONE && *i >= 1 && *i <= 3 && *item < ITEM_NONE_FE &&
            *item != ITEM_OCARINA_FAIRY && *item != ITEM_OCARINA_TIME) {
            *item = ITEM_NONE_FE;
            Sfx_PlaySfxCentered(NA_SE_SY_ERROR);
        }
    });
}

} // namespace

// The form's limbs: Hyrule's own placement (root, head turn, aiming...), Termina's display lists.
// A limb's display list is a plain "__OTR__objects/..." path in Termina's archive; Hyrule's gSPDisplayList
// would resolve that at once against Hyrule's own resources (and find nothing). As "__OTR__@mm:<path>" it is
// left to the renderer, which loads it, and everything in it, from Termina's.
Gfx* RoutedToMM(Gfx* dl) {
    static std::unordered_map<const void*, std::string> sRouted;
    if (dl == nullptr) {
        return nullptr;
    }
    auto it = sRouted.find(dl);
    if (it == sRouted.end()) {
        const char* path = (const char*)dl;
        if (strncmp(path, "__OTR__", 7) != 0 || path[7] == '@') {
            return dl;
        }
        it = sRouted.emplace(dl, std::string("__OTR__@mm:") + (path + 7)).first;
    }
    return (Gfx*)it->second.c_str();
}

// Hyrule's animations are Link's; Termina's Goron and Zora stand their own way. The difference between
// Termina's human idle and the form's idle (frame 0 of link_normal_wait_free vs pg_wait / pz_wait), per
// limb, laid over every frame of Hyrule's animation: the form keeps Link's motion in its own stance (and
// the Goron's tucked-away "hat" piece stays tucked behind his head).
const s16 kPoseOffset[2][PLAYER_LIMB_MAX][3] = {
    // Goron
    { { 0, 0, 0 }, { 0, 0, 0 }, { 0, 417, 0 }, { 0, 0, 0 }, { -3332, -1245, -1084 }, { 0, 0, 351 },
      { -199, 447, 94 }, { 2427, 1076, -797 }, { 0, 0, 170 }, { -59, -691, -282 }, { 0, 1878, 0 },
      { 24, 431, 2018 }, { 0, 0, -4136 }, { 0, 0, 0 }, { -1661, -938, 809 }, { 3823, 3641, 2852 },
      { -2695, 2323, -213 }, { 1338, 1010, -932 }, { -3823, -3641, 2644 }, { -1209, -983, 500 }, { 0, 0, 0 },
      { 0, 0, 0 } },
    // Zora
    { { 0, 0, 0 }, { 0, 0, 0 }, { 0, 417, 0 }, { 0, 0, 0 }, { -2602, -2075, 665 }, { 0, 0, -3432 },
      { -1481, 982, 1819 }, { 1902, 1991, 939 }, { 0, 0, -3561 }, { 1333, -1318, 1529 }, { 0, 2659, 0 },
      { 24, 431, 3942 }, { 0, 0, 284 }, { 0, 0, 0 }, { -2353, 2885, 1901 }, { 0, 0, 3034 },
      { -2695, 2323, -213 }, { 2030, -2813, 160 }, { 0, 0, 2826 }, { -1209, -983, 500 }, { 0, 0, 0 },
      { 0, 0, 0 } },
};

s32 ComboForm_OverrideLimbDraw(PlayState* play, s32 limbIndex, Gfx** dList, Vec3f* pos, Vec3s* rot, void* data) {
    Gfx* keep = *dList;
    const int form = CurrentForm();
    if ((form == FORM_GORON || form == FORM_ZORA) && limbIndex > PLAYER_LIMB_ROOT && limbIndex < PLAYER_LIMB_MAX) {
        const s16* d = kPoseOffset[form == FORM_GORON ? 0 : 1][limbIndex];
        rot->x += d[0];
        rot->y += d[1];
        rot->z += d[2];
    }
    const Vec3f before = *pos;
    Player_OverrideLimbDrawGameplayCommon(play, limbIndex, dList, pos, rot, data);
    Player* player = (Player*)data;
    if (limbIndex == PLAYER_LIMB_ROOT && form >= 0 && player->unk_6C2 == 0) {
        // Hyrule scales the child's root motion by 0.64 (the adult's not at all); Termina's forms stand
        // at their own height (ageProperties->unk_08: Goron 0.74, Zora 1.0, Deku 0.3; Fierce Deity 1.0),
        // under the same movement-flag rules.
        static const f32 kRootScale[] = { 1.0f, 0.74f, 1.0f, 0.3f };
        const f32 k = kRootScale[form];
        if (!(player->skelAnime.movementFlags & 4) || (player->skelAnime.movementFlags & 1)) {
            pos->x = before.x * k;
            pos->z = before.z * k;
        }
        if (!(player->skelAnime.movementFlags & 4) || (player->skelAnime.movementFlags & 2)) {
            pos->y = before.y * k - player->unk_6C4;
        }
    }
    // The form skeletons' own sheath limb holds the human's sheath and shield; Termina draws nothing
    // there for the Fierce Deity, Goron and Zora (gPlayerSheath1xDLs), only the Deku's flower.
    if (limbIndex == PLAYER_LIMB_SHEATH && form != FORM_DEKU) {
        keep = nullptr;
    }
    *dList = RoutedToMM(keep);
    return false;
}

// Hyrule's own after-limb work (body part positions for collision, held things), outside the "mm"
// bracket so what it draws resolves against Hyrule's resources.
void ComboForm_PostLimbDraw(PlayState* play, s32 limbIndex, Gfx** dList, Vec3s* rot, void* data) {
    OPEN_DISPS(play->state.gfxCtx);
    gSPComboRMPop(POLY_OPA_DISP++);
    Player_PostLimbDrawGameplay(play, limbIndex, dList, rot, data);
    gSPComboRMPush(POLY_OPA_DISP++, "mm");
    CLOSE_DISPS(play->state.gfxCtx);
}

extern "C" void* sEyeTextures[2][8];
extern "C" void* sMouthTextures[2][4];

// Player_DrawGameplay: draw Link as the form he is in. Returns 0 when he isn't transformed.
extern "C" s32 Combo_FormDraw(PlayState* play, Player* player, s32 lod) {
    EnsureHooks();
    const int form = CurrentForm();
    if (form == FORM_NONE) {
        return 0;
    }
    FlexSkeletonHeader* skel = Skeleton(form);
    if (skel == nullptr) {
        return 0;
    }
    const FormModel& model = kModels[form];

    OPEN_DISPS(play->state.gfxCtx);
    gSPComboRMPush(POLY_OPA_DISP++, "mm");
    if (model.eyes != nullptr) {
        __gSPSegment(POLY_OPA_DISP++, 0x08, (uintptr_t)model.eyes); // resolved in the "mm" bracket
    }
    if (model.mouth != nullptr) {
        __gSPSegment(POLY_OPA_DISP++, 0x09, (uintptr_t)model.mouth);
    }
    gDPSetEnvColor(POLY_OPA_DISP++, 255, 255, 255, 255);
    SkelAnime_DrawFlexLod(play, skel->sh.segment, player->skelAnime.jointTable, skel->dListCount,
                          ComboForm_OverrideLimbDraw, ComboForm_PostLimbDraw, player,
                          model.lodLimbs ? lod : 0);
    gSPComboRMPop(POLY_OPA_DISP++);
    // Leave segments 8 and 9 as Hyrule's own Link draw would (his eyes and mouth): a Termina path left
    // there is read, outside the bracket, as raw texture data by whatever else in the scene uses them.
    gSPSegment(POLY_OPA_DISP++, 0x08, (uintptr_t)SEGMENTED_TO_VIRTUAL(sEyeTextures[gSaveContext.linkAge][0]));
    gSPSegment(POLY_OPA_DISP++, 0x09, (uintptr_t)SEGMENTED_TO_VIRTUAL(sMouthTextures[gSaveContext.linkAge][0]));

    if (sFlash > 0) {
        // The change's flash, over the whole screen for a moment.
        gDPPipeSync(OVERLAY_DISP++);
        gDPSetRenderMode(OVERLAY_DISP++, G_RM_XLU_SURF, G_RM_XLU_SURF2);
        gDPSetCombineMode(OVERLAY_DISP++, G_CC_PRIMITIVE, G_CC_PRIMITIVE);
        gDPSetPrimColor(OVERLAY_DISP++, 0, 0, 255, 255, 255, sFlash * 20);
        gDPFillRectangle(OVERLAY_DISP++, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
    }
    CLOSE_DISPS(play->state.gfxCtx);
    return 1;
}

extern "C" void Combo_FormEnsureHooks(void) {
    EnsureHooks();
}

extern "C" int Combo_FormCurrent(void) {
    return CurrentForm();
}
