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
#include "2s2h/BenPort.h"

extern "C" {
#include <variables.h>
#include <functions.h>
#include <macros.h>
#include "overlays/kaleido_scope/ovl_kaleido_scope/z_kaleido_scope.h"
#include "interface/parameter_static/parameter_static.h"
extern int gComboStoryMode;
void ResourceMgr_PatchGfxByName(const char* path, const char* patchName, int index, Gfx instruction);
void ResourceMgr_UnpatchGfxByName(const char* path, const char* patchName);
int Combo_MMNayruReady(void);
int Combo_MMNayruUsable(void);
int Combo_MMNayruReadied(void);
void Combo_MMNayruEnsureHooks(void);
int Combo_MMDinsReady(void);
int Combo_MMDinsReadied(void);
void Combo_MMDinsEnsureHooks(void);
int Combo_MMFaroreReady(void);
int Combo_MMFaroreMarked(void);
void Combo_MMFaroreEnsureHooks(void);
void Combo_MMFaroreReset(void);
int Combo_MMHammerAssign(PlayState* play, int btn);
int Combo_MMHammerAssigned(void);
int Combo_MMHammerGetButton(void);
void Combo_MMHammerSetButton(int btn);
void Combo_MMHammerEnsureHooks(void);
int Combo_MMBoomerangAssign(PlayState* play, int btn);
int Combo_MMBoomerangAssigned(void);
int Combo_MMBoomerangGetButton(void);
void Combo_MMBoomerangSetButton(int btn);
void Combo_MMBoomerangEnsureHooks(void);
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

// --- Hyrule gear worn in Termina ---------------------------------------------------------------------------
// OoT item ids (soh/include/z64item.h).
constexpr int kOoTNayrusLove = 0x13;
constexpr int kOoTDinsFire = 0x05;
constexpr int kOoTFaroresWind = 0x0D;
constexpr int kOoTHammer = 0x11;
constexpr int kOoTBoomerang = 0x0E;
constexpr int kOoTShieldDeku = 0x3E;
constexpr int kOoTShieldHylian = 0x3F;
constexpr int kOoTShieldMirror = 0x40;
constexpr int kOoTTunicKokiri = 0x41;
constexpr int kOoTTunicGoron = 0x42;
constexpr int kOoTTunicZora = 0x43;
constexpr int kOoTBootsKokiri = 0x44;
constexpr int kOoTBootsIron = 0x45;
constexpr int kOoTBootsHover = 0x46;

enum TermBoots { TERM_BOOTS_NORMAL, TERM_BOOTS_IRON, TERM_BOOTS_HOVER };
enum TermTunic { TERM_TUNIC_KOKIRI, TERM_TUNIC_GORON, TERM_TUNIC_ZORA };
int sTermBoots = TERM_BOOTS_NORMAL;
int sTermTunic = TERM_TUNIC_KOKIRI;
// A Hyrule shield on Link's arm in place of his own: 0 = his own, else 1 + (OoT shield - Deku Shield).
int sTermShield = 0;

// What works in Termina so far: the tunics (Link's tunic takes their colour), all three boots, and the
// shields (Termina's own shield models: the Deku and Hylian Shields carry as the Hero's Shield, the Mirror
// Shield as Termina's Mirror Shield, light reflection included). Weapons and the rest follow later.
bool UsableHere(int ootItem) {
    if (ootItem == kOoTHammer || ootItem == kOoTBoomerang) {
        return gSaveContext.save.playerForm == PLAYER_FORM_HUMAN; // goes on a C button
    }
    if (ootItem == kOoTNayrusLove || ootItem == kOoTDinsFire || ootItem == kOoTFaroresWind) {
        return Combo_MMNayruUsable() != 0; // needs Termina's magic meter
    }
    switch (ootItem) {
        case kOoTShieldDeku:
        case kOoTShieldHylian:
        case kOoTShieldMirror:
        case kOoTTunicKokiri:
        case kOoTTunicGoron:
        case kOoTTunicZora:
        case kOoTBootsKokiri:
        case kOoTBootsIron:
        case kOoTBootsHover:
            return true;
        default:
            return false;
    }
}

bool IsWorn(int ootItem) {
    if (ootItem == kOoTNayrusLove) {
        return Combo_MMNayruReadied() != 0;
    }
    if (ootItem == kOoTDinsFire) {
        return Combo_MMDinsReadied() != 0;
    }
    if (ootItem == kOoTFaroresWind) {
        return Combo_MMFaroreMarked() != 0;
    }
    if (ootItem == kOoTHammer) {
        return Combo_MMHammerAssigned() != 0;
    }
    if (ootItem == kOoTBoomerang) {
        return Combo_MMBoomerangAssigned() != 0;
    }
    switch (ootItem) {
        case kOoTShieldDeku:
        case kOoTShieldHylian:
        case kOoTShieldMirror:
            return sTermShield == 1 + (ootItem - kOoTShieldDeku);
        case kOoTTunicKokiri:
            return sTermTunic == TERM_TUNIC_KOKIRI;
        case kOoTTunicGoron:
            return sTermTunic == TERM_TUNIC_GORON;
        case kOoTTunicZora:
            return sTermTunic == TERM_TUNIC_ZORA;
        case kOoTBootsKokiri:
            return sTermBoots == TERM_BOOTS_NORMAL;
        case kOoTBootsIron:
            return sTermBoots == TERM_BOOTS_IRON;
        case kOoTBootsHover:
            return sTermBoots == TERM_BOOTS_HOVER;
        default:
            return false;
    }
}

// Human Link's tunic colour, through the same display-list patch points as 2ship's Human Tunic cosmetic
// (2s2h/BenGui/CosmeticEditor.cpp). A tunic colour the player picked in the cosmetic editor wins.
Gfx sStoryTunic[] = {
    gsDPSetPrimColor(0, 0, 0, 0, 0, 0),
    gsDPPipeSync(),
    gsSPEndDisplayList(),
};
struct TunicPatch {
    const char* dl;
    const char* name;
    int index;
};
const TunicPatch kTunicPatches[] = {
    { "objects/object_link_child/gLinkHumanWaistDL", "storyTunic", 5 },
    { "objects/object_link_child/gLinkHumanRightThighDL", "storyTunic", 10 },
    { "objects/object_link_child/gLinkHumanLeftThighDL", "storyTunic", 10 },
    { "objects/object_link_child/gLinkHumanHeadDL", "storyTunic", 92 },
    { "objects/object_link_child/gLinkHumanHatDL", "storyTunic", 10 },
    { "objects/object_link_child/gLinkHumanCollarDL", "storyTunic", 5 },
    { "objects/object_link_child/gLinkHumanLeftShoulderDL", "storyTunic1", 10 },
    { "objects/object_link_child/gLinkHumanLeftShoulderDL", "storyTunic2", 65 },
    { "objects/object_link_child/gLinkHumanRightShoulderDL", "storyTunic1", 10 },
    { "objects/object_link_child/gLinkHumanRightShoulderDL", "storyTunic2", 65 },
    { "objects/object_link_child/gLinkHumanTorsoDL", "storyTunic", 5 },
};
bool sTunicPatched = false;

// force: patch again even if already patched (the display lists can be reloaded from the archive, which
// drops patches; re-patching is idempotent).
void ApplyTunic(bool force = false) {
    const bool userColour = CVarGetInteger("gCosmetic.Player.HumanTunic.Changed", 0) != 0;
    const bool want = gComboStoryMode && sTermTunic != TERM_TUNIC_KOKIRI && !userColour;
    if (want) {
        // OoT's tunic colours (z_player_lib.c sTunicColors).
        const u8 rgb[3][3] = { { 30, 105, 27 }, { 100, 20, 0 }, { 0, 60, 100 } };
        sStoryTunic[0] = gsDPSetPrimColor(0, 0, rgb[sTermTunic][0], rgb[sTermTunic][1], rgb[sTermTunic][2], 255);
        if (!sTunicPatched || force) {
            for (const TunicPatch& p : kTunicPatches) {
                ResourceMgr_PatchGfxByName(p.dl, p.name, p.index, gsSPDisplayList(sStoryTunic));
            }
            sTunicPatched = true;
        }
    } else if (sTunicPatched) {
        for (const TunicPatch& p : kTunicPatches) {
            ResourceMgr_UnpatchGfxByName(p.dl, p.name);
        }
        sTunicPatched = false;
    }
}

// Hover Boots, as in OoT: stepping off solid ground, Link keeps his height for 19 frames before he falls.
struct HoverState {
    bool wasGrounded = false;
    bool usedThisAir = false;
    int timer = 0;
    f32 y = 0.0f;
} sHover;

void HoverBootsUpdate(Actor* actor) {
    Player* player = (Player*)actor;
    const bool grounded = (actor->bgCheckFlags & BGCHECKFLAG_GROUND) != 0;
    const bool eligible = gComboStoryMode && sTermBoots == TERM_BOOTS_HOVER &&
                          player->transformation == PLAYER_FORM_HUMAN && player->csAction == PLAYER_CSACTION_NONE &&
                          !(player->stateFlags1 & (PLAYER_STATE1_8000000 | PLAYER_STATE1_2000 | PLAYER_STATE1_4000 |
                                                   PLAYER_STATE1_200000 | PLAYER_STATE1_DEAD));
    if (!eligible || grounded) {
        sHover.wasGrounded = grounded;
        sHover.usedThisAir = false;
        sHover.timer = 0;
        return;
    }
    if (!sHover.usedThisAir && actor->velocity.y <= 0.0f) {
        sHover.usedThisAir = true;
        sHover.timer = 19;
        sHover.y = actor->world.pos.y;
    }
    if (sHover.timer > 0) {
        sHover.timer--;
        actor->world.pos.y = sHover.y;
        actor->velocity.y = 0.0f;
    }
}

// Iron Boots, as in OoT: Link sinks and walks along the bottom. Majora's Mask already has the whole of it
// for Zora Link's underwater walk (PLAYER_BOOTS_ZORA_UNDERWATER, OoT's iron-boots code), and nothing in
// it depends on the form, so human Link wears those boots while the Iron Boots are on.
bool sIronApplied = false;

void IronBootsUpdate(PlayState* play, Actor* actor) {
    Player* player = (Player*)actor;
    const bool want = gComboStoryMode && sTermBoots == TERM_BOOTS_IRON &&
                      player->transformation == PLAYER_FORM_HUMAN && !(player->stateFlags1 & PLAYER_STATE1_DEAD);
    if (want) {
        if (player->currentBoots != PLAYER_BOOTS_ZORA_UNDERWATER) {
            player->currentBoots = PLAYER_BOOTS_ZORA_UNDERWATER;
            func_80123140(play, player); // movement registers for the boots
        }
        sIronApplied = true;
    } else if (sIronApplied) {
        sIronApplied = false;
        if (player->transformation == PLAYER_FORM_HUMAN && player->currentBoots == PLAYER_BOOTS_ZORA_UNDERWATER) {
            player->currentBoots = PLAYER_BOOTS_HYLIAN; // Link floats back up next frame
            func_80123140(play, player);
        }
    }
}

// The shield override: Player_SetEquipmentData puts Link's own shield back whenever it runs, so this
// re-applies after every update (before the frame is drawn).
bool sShieldApplied = false;

void ShieldUpdate(Actor* actor) {
    Player* player = (Player*)actor;
    if (gComboStoryMode && sTermShield != 0 && player->transformation == PLAYER_FORM_HUMAN) {
        player->currentShield =
            (sTermShield == 1 + (kOoTShieldMirror - kOoTShieldDeku)) ? PLAYER_SHIELD_MIRROR_SHIELD : PLAYER_SHIELD_HEROS_SHIELD;
        sShieldApplied = true;
    } else if (sShieldApplied) {
        sShieldApplied = false;
        if (player->transformation == PLAYER_FORM_HUMAN) {
            player->currentShield = GET_CUR_EQUIP_VALUE(EQUIP_TYPE_SHIELD);
        }
    }
}

void RegisterGearHooks() {
    static bool sDone = false;
    if (sDone || GameInteractor::Instance == nullptr) {
        return;
    }
    sDone = true;
    Combo_MMNayruEnsureHooks();
    Combo_MMDinsEnsureHooks();
    Combo_MMFaroreEnsureHooks();
    Combo_MMHammerEnsureHooks();
    Combo_MMBoomerangEnsureHooks();
    // Each time Link is spawned (new scene, file load) the tunic patch is put back on.
    GameInteractor::Instance->RegisterGameHookForID<GameInteractor::OnActorInit>(ACTOR_PLAYER,
                                                                                  [](Actor*) { ApplyTunic(true); });
    GameInteractor::Instance->RegisterGameHookForID<GameInteractor::OnActorUpdate>(ACTOR_PLAYER,
                                                                                    [](Actor* actor) {
                                                                                        HoverBootsUpdate(actor);
                                                                                        ShieldUpdate(actor);
                                                                                        if (gPlayState != nullptr) {
                                                                                            IronBootsUpdate(gPlayState,
                                                                                                            actor);
                                                                                        }
                                                                                    });
}

// A on a piece of Hyrule gear puts it on (or back to the Kokiri tunic / normal boots).
bool WearGear(int ootItem) {
    if (ootItem == kOoTNayrusLove) {
        return Combo_MMNayruReady() != 0; // cast when the menu closes
    }
    if (ootItem == kOoTDinsFire) {
        return Combo_MMDinsReady() != 0; // cast when the menu closes
    }
    if (ootItem == kOoTFaroresWind) {
        return Combo_MMFaroreReady() != 0; // sets, or returns to, the warp point when the menu closes
    }
    switch (ootItem) {
        case kOoTTunicKokiri:
        case kOoTTunicGoron:
        case kOoTTunicZora:
            sTermTunic = ootItem - kOoTTunicKokiri;
            ApplyTunic();
            return true;
        case kOoTBootsKokiri:
            sTermBoots = TERM_BOOTS_NORMAL;
            return true;
        case kOoTBootsHover:
            sTermBoots = (sTermBoots == TERM_BOOTS_HOVER) ? TERM_BOOTS_NORMAL : TERM_BOOTS_HOVER;
            return true;
        case kOoTBootsIron:
            sTermBoots = (sTermBoots == TERM_BOOTS_IRON) ? TERM_BOOTS_NORMAL : TERM_BOOTS_IRON;
            return true;
        case kOoTShieldDeku:
        case kOoTShieldHylian:
        case kOoTShieldMirror: {
            // A again on the worn shield gives Link his own shield back.
            const int want = 1 + (ootItem - kOoTShieldDeku);
            sTermShield = (sTermShield == want) ? 0 : want;
            return true;
        }
        default:
            return false;
    }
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
    if (page == nullptr) {
        Combo_MMFaroreReset(); // the story file closed: no warp point carried to another file
    }
    RegisterGearHooks();
}

// The Hyrule gear Link wears in Termina: boots in the low nibble, tunic in the next, shield in the third. The launcher keeps it
// with the slot (container combo.story.termGear) and hands it back when the slot is bound.
extern "C" COMBO_EXPORT int MM_StoryGetTermGear(void) {
    return (sTermBoots & 0xF) | ((sTermTunic & 0xF) << 4) | ((sTermShield & 0xF) << 8) |
           ((Combo_MMHammerGetButton() & 0x3) << 12) | ((Combo_MMBoomerangGetButton() & 0x3) << 14);
}

extern "C" COMBO_EXPORT void MM_StorySetTermGear(int gear) {
    const int boots = gear & 0xF;
    const int tunic = (gear >> 4) & 0xF;
    sTermBoots = (boots <= TERM_BOOTS_HOVER) ? boots : TERM_BOOTS_NORMAL;
    sTermTunic = (tunic <= TERM_TUNIC_ZORA) ? tunic : TERM_TUNIC_KOKIRI;
    const int shield = (gear >> 8) & 0xF;
    sTermShield = (shield <= 3) ? shield : 0;
    Combo_MMHammerSetButton((gear >> 12) & 0x3);
    Combo_MMBoomerangSetButton((gear >> 14) & 0x3);
    // No display-list patching here: the launcher calls this while Hyrule is running, when Termina's
    // resources can't be touched. The tunic is (un)patched when Link next spawns in Termina.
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

    // A puts on Hyrule gear; anything not usable in Termina yet is refused.
    const int item = CursorItem(pauseCtx);
    if (item != kItemNone && CHECK_BTN_ANY(input->press.button, BTN_A | BTN_CLEFT | BTN_CDOWN | BTN_CRIGHT)) {
        int cBtn = 0;
        if (CHECK_BTN_ALL(input->press.button, BTN_CLEFT)) {
            cBtn = EQUIP_SLOT_C_LEFT;
        } else if (CHECK_BTN_ALL(input->press.button, BTN_CDOWN)) {
            cBtn = EQUIP_SLOT_C_DOWN;
        } else if (CHECK_BTN_ALL(input->press.button, BTN_CRIGHT)) {
            cBtn = EQUIP_SLOT_C_RIGHT;
        }
        if (CHECK_BTN_ALL(input->press.button, BTN_A) && WearGear(item)) {
            Audio_PlaySfx(NA_SE_SY_DECIDE);
        } else if (cBtn != 0 && item == kOoTHammer && Combo_MMHammerAssign(play, cBtn)) {
            Audio_PlaySfx(NA_SE_SY_DECIDE); // the hammer goes on that C button
        } else if (cBtn != 0 && item == kOoTBoomerang && Combo_MMBoomerangAssign(play, cBtn)) {
            Audio_PlaySfx(NA_SE_SY_DECIDE); // the boomerang goes on that C button
        } else {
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
    // The equipped outline (in Termina's own texture) behind the Hyrule gear Link is wearing.
    for (int i = 0, j = 0; i < kSlots; i++, j += 4) {
        if (sItems[i] != kItemNone && IsWorn(sItems[i])) {
            gDPSetPrimColor(POLY_OPA_DISP++, 0, 0, 255, 255, 255, pauseCtx->alpha);
            gSPVertex(POLY_OPA_DISP++, (uintptr_t)&pauseCtx->itemVtx[j], 4, 0);
            POLY_OPA_DISP = Gfx_DrawTexQuadIA8(POLY_OPA_DISP, (TexturePtr)gEquippedItemOutlineTex, 32, 32, 0);
        }
    }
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
