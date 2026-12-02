// ComboShip Story mode: Termina's Pictograph Box in Hyrule, on a C button.
//
// On the Termina page, C-left/down/right on the Pictograph Box puts it on that C button (Hyrule's Lens of
// Truth item underneath, never used: the press is taken here, VB_OVERRIDE_BUTTON_ITEM_USED). Pressing it
// raises the box: Link goes into Hyrule's own first-person view (the C-up look) with Majora's Mask's focus
// frame over it.
//   A      takes a picture: the screen (without the HUD) is read back at the N64's 320x240, the middle
//          160x112 kept in grey like Termina's pictographs, and shown with "Keep this picture?".
//   R      shows the picture you kept last (again to put it away).
//   B, C   put the box away (Hyrule's first-person view's own way out).
// The kept picture goes with the slot (combo.story.hyrulePicto, Termina's 5-bit packing) through the
// launcher; it is Hyrule's own, separate from the one in Termina's save.
#include "ComboExport.h"
#include <libultraship/libultraship.h>
#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/Enhancements/custom-message/CustomMessageManager.h"
#include "soh/Enhancements/custom-message/CustomMessageTypes.h"
#include "soh/frame_interpolation.h"

#include <cstring>

extern "C" {
#include "soh/framebuffer_effects.h"
#include "z64.h"
#include "macros.h"
#include "functions.h"
#include "variables.h"
extern int gComboStoryMode;
extern PlayState* gPlayState;
}


namespace {

constexpr int kPhotoW = 160;
constexpr int kPhotoH = 112;
constexpr int kPhotoLeft = (SCREEN_WIDTH - kPhotoW) / 2;  // 80
constexpr int kPhotoTop = (SCREEN_HEIGHT - kPhotoH) / 2;  // 64
constexpr int kPhotoI5Size = kPhotoW * kPhotoH * 5 / 8;   // 11200
constexpr u16 kUnderlying = ITEM_LENS;

enum PictoState {
    PB_OFF,
    PB_LENS,    // looking through it
    PB_SHOOT,   // A pressed: read the screen back on the next draw
    PB_DEVELOP, // read back asked for; the frame's display list runs after this game frame
    PB_PHOTO,   // the new picture up, "Keep this picture?"
    PB_VIEW,    // the kept picture up (R)
};

int sButton = 0; // 1..3 = C-left/down/right, 0 = none
bool sHooked = false;
PictoState sState = PB_OFF;
int sDevelopFrames = 0;
bool sPromptCancelled = false;
int sFlash = 0;

u16 sCapture[SCREEN_WIDTH * SCREEN_HEIGHT];
u8 sPhotoI8[kPhotoW * kPhotoH];    // the picture on screen (new or kept)
u8 sKeptI5[kPhotoI5Size];
bool sKeptValid = false;

CustomMessage sKeepMsg;

void Trace(const char* fmt, int a = 0, int b = 0) {
    FILE* f = fopen("logs/combo_picto.log", "a");
    if (f != nullptr) {
        fprintf(f, fmt, a, b);
        fputc('\n', f);
        fclose(f);
    }
}
int sLastTracedDraw = -1;

bool OnButton() {
    return gComboStoryMode && sButton >= 1 && sButton <= 3 && gSaveContext.equips.buttonItems[sButton] == kUnderlying;
}

// Termina's packing for its pictograph (Play_CompressI8ToI5 / Play_DecompressI5ToI8).
void CompressI8ToI5(const u8* src, u8* dest, size_t size) {
    s32 bitsLeft = 8;
    u32 destPixel = 0;
    for (size_t i = 0; i < size; i++) {
        u32 srcPixel = (src[i] * 0x1F + 0x80) / 0xFF;
        s32 shift = bitsLeft - 5;
        if (shift > 0) {
            destPixel |= srcPixel << shift;
        } else {
            destPixel |= srcPixel >> -shift;
            *dest++ = (u8)destPixel;
            shift += 8;
            destPixel = srcPixel << shift;
        }
        bitsLeft = shift;
    }
    if (bitsLeft < 8) {
        *dest = (u8)destPixel;
    }
}

void DecompressI5ToI8(const u8* src, u8* dest, size_t size) {
    s32 bitsLeft = 8;
    u32 srcPixel = *src++;
    for (size_t i = 0; i < size; i++) {
        u32 destPixel;
        s32 shift = bitsLeft - 5;
        if (shift > 0) {
            destPixel = srcPixel >> shift;
        } else {
            destPixel = srcPixel << -shift;
            srcPixel = *src++;
            shift += 8;
            destPixel |= srcPixel >> shift;
        }
        dest[i] = (u8)((destPixel & 0x1F) * 0xFF / 0x1F);
        bitsLeft = shift;
    }
}

// The read-back screen (RGBA16, 320x240) -> the middle 160x112 in grey (Termina's intensity mix).
void Develop() {
    for (int y = 0; y < kPhotoH; y++) {
        for (int x = 0; x < kPhotoW; x++) {
            const u16 p = sCapture[(kPhotoTop + y) * SCREEN_WIDTH + (kPhotoLeft + x)];
            const u32 r = (p >> 11) & 0x1F;
            const u32 g = (p >> 6) & 0x1F;
            const u32 b = (p >> 1) & 0x1F;
            u32 v = ((r * 2 + g * 4 + b) * 0xFF) / (7 * 0x1F);
            sPhotoI8[y * kPhotoW + x] = (u8)(v > 0xFF ? 0xFF : v);
        }
    }
}

void BuildKeepMsg() {
    sKeepMsg = CustomMessage(std::string("\x08Keep this picture?&&") + CustomMessage::TWO_WAY_CHOICE() +
                                 "%gYes&No%w\x09",
                             TEXTBOX_TYPE_BLUE);
    sKeepMsg.Format();
}

bool InFirstPerson(Player* player) {
    return player->unk_6AD != 0;
}

// The C press (Player_ProcessItemButtons): raise the box, or refuse.
void Raise(PlayState* play, Player* player) {
    const bool ok = (sState == PB_OFF) && !InFirstPerson(player) && (player->csAction == 0) &&
                    !(player->stateFlags1 & (PLAYER_STATE1_CARRYING_ACTOR | PLAYER_STATE1_ON_HORSE)) &&
                    (player->actor.bgCheckFlags & BGCHECKFLAG_GROUND) &&
                    Camera_CheckValidMode(Play_GetCamera(play, 0), 6);
    if (!ok) {
        Sfx_PlaySfxCentered(NA_SE_SY_ERROR);
        return;
    }
    player->unk_6AD = 1; // Hyrule's first-person look (Player_ActionHandler_0 -> 13)
    sState = PB_LENS;
    Trace("raise");
    Sfx_PlaySfxCentered(NA_SE_SY_CAMERA_ZOOM_DOWN);
}

void FrameUpdate() {
    PlayState* play = gPlayState;
    if (play == nullptr || !gComboStoryMode) {
        sState = PB_OFF;
        return;
    }
    Player* player = GET_PLAYER(play);
    MessageContext* msgCtx = &play->msgCtx;
    if (sFlash > 0) {
        sFlash--;
    }

    switch (sState) {
        case PB_OFF:
            break;
        case PB_LENS:
        case PB_VIEW:
            if (!InFirstPerson(player)) {
                sState = PB_OFF; // put away
            }
            break;
        case PB_SHOOT:
            break; // the draw hook asks for the read-back
        case PB_DEVELOP:
            if (++sDevelopFrames >= 2) {
                Develop();
                BuildKeepMsg();
                sPromptCancelled = false;
                sState = PB_PHOTO;
                Message_StartTextbox(play, TEXT_COMBO_PICTO_KEEP, NULL);
            }
            break;
        case PB_PHOTO:
            if (msgCtx->msgMode != MSGMODE_NONE) {
                if (CHECK_BTN_ALL(play->state.input[0].press.button, BTN_B)) {
                    sPromptCancelled = true;
                }
                break;
            }
            if (!sPromptCancelled && msgCtx->choiceIndex == 0) {
                CompressI8ToI5(sPhotoI8, sKeptI5, sizeof(sPhotoI8));
                sKeptValid = true;
                Sfx_PlaySfxCentered(NA_SE_SY_DECIDE);
            }
            sState = PB_OFF;
            break;
    }
}

} // namespace

// Drawing with OPEN_DISPS stays at file scope (its block-scope declarations need external linkage).
void ComboPicto_DrawStrips(GraphicsContext* gfxCtx, int top) {
    OPEN_DISPS(gfxCtx);
    Gfx_SetupDL_39Overlay(gfxCtx);
    gDPPipeSync(OVERLAY_DISP++);
    gDPSetRenderMode(OVERLAY_DISP++, G_RM_XLU_SURF, G_RM_XLU_SURF2);
    gDPSetCombineMode(OVERLAY_DISP++, G_CC_PRIMITIVE, G_CC_PRIMITIVE);
    gDPSetPrimColor(OVERLAY_DISP++, 0, 0, 200, 200, 200, 250);
    gDPFillRectangle(OVERLAY_DISP++, kPhotoLeft - 10, top - 10, kPhotoLeft + kPhotoW + 11, top + kPhotoH + 7);
    gDPPipeSync(OVERLAY_DISP++);
    gDPSetRenderMode(OVERLAY_DISP++, G_RM_OPA_SURF, G_RM_OPA_SURF2);
    gDPSetCombineMode(OVERLAY_DISP++, G_CC_MODULATEI_PRIM, G_CC_MODULATEI_PRIM);
    gDPSetPrimColor(OVERLAY_DISP++, 0, 0, 250, 160, 160, 255); // Termina's sepia
    for (int strip = 0; strip < kPhotoH / 8; strip++) {
        u8* tex = sPhotoI8 + strip * kPhotoW * 8;
        gSPInvalidateTexCache(OVERLAY_DISP++, (uintptr_t)tex);
        gDPLoadTextureBlock(OVERLAY_DISP++, tex, G_IM_FMT_I, G_IM_SIZ_8b, kPhotoW, 8, 0, G_TX_NOMIRROR | G_TX_WRAP,
                            G_TX_NOMIRROR | G_TX_WRAP, G_TX_NOMASK, G_TX_NOMASK, G_TX_NOLOD, G_TX_NOLOD);
        const int y = top + strip * 8;
        gSPTextureRectangle(OVERLAY_DISP++, kPhotoLeft << 2, y << 2, (kPhotoLeft + kPhotoW) << 2, (y + 8) << 2,
                            G_TX_RENDERTILE, 0, 0, 1 << 10, 1 << 10);
    }
    CLOSE_DISPS(gfxCtx);
}

void ComboPicto_DrawFocusFrame(GraphicsContext* gfxCtx) {
    static const s16 kCorner[4][2] = { { 80, 60 }, { 220, 60 }, { 80, 160 }, { 220, 160 } };
    static const s16 kCornerST[4][2] = { { 0, 0 }, { 512, 0 }, { 0, 512 }, { 512, 512 } };

    OPEN_DISPS(gfxCtx);
    Gfx_SetupDL_39Overlay(gfxCtx);
    gDPSetAlphaCompare(OVERLAY_DISP++, G_AC_THRESHOLD);
    gDPSetRenderMode(OVERLAY_DISP++, G_RM_XLU_SURF, G_RM_XLU_SURF2);
    gDPSetCombineMode(OVERLAY_DISP++, G_CC_MODULATEIA_PRIM, G_CC_MODULATEIA_PRIM);
    gDPSetPrimColor(OVERLAY_DISP++, 0, 0, 255, 255, 155, 255);

    gSPComboRMPush(OVERLAY_DISP++, "mm");
    gDPLoadTextureBlock_4b(OVERLAY_DISP++, "__OTR__interface/parameter_static/gPictoBoxFocusBorderTex", G_IM_FMT_IA,
                           16, 16, 0, G_TX_MIRROR | G_TX_WRAP, G_TX_MIRROR | G_TX_WRAP, 4, 4, G_TX_NOLOD, G_TX_NOLOD);
    gSPComboRMPop(OVERLAY_DISP++);
    for (int i = 0; i < 4; i++) {
        gSPTextureRectangle(OVERLAY_DISP++, kCorner[i][0] << 2, kCorner[i][1] << 2, (kCorner[i][0] + 16) << 2,
                            (kCorner[i][1] + 16) << 2, G_TX_RENDERTILE, kCornerST[i][0], kCornerST[i][1], 1 << 10,
                            1 << 10);
    }

    gSPComboRMPush(OVERLAY_DISP++, "mm");
    gDPLoadTextureBlock_4b(OVERLAY_DISP++, "__OTR__interface/parameter_static/gPictoBoxFocusIconTex", G_IM_FMT_I, 32,
                           16, 0, G_TX_NOMIRROR | G_TX_WRAP, G_TX_NOMIRROR | G_TX_WRAP, G_TX_NOMASK, G_TX_NOMASK,
                           G_TX_NOLOD, G_TX_NOLOD);
    gSPComboRMPop(OVERLAY_DISP++);
    gSPTextureRectangle(OVERLAY_DISP++, 142 << 2, 108 << 2, (142 + 32) << 2, (108 + 16) << 2, G_TX_RENDERTILE, 0, 0,
                        1 << 10, 1 << 10);

    gSPComboRMPush(OVERLAY_DISP++, "mm");
    gDPLoadTextureBlock_4b(OVERLAY_DISP++, "__OTR__interface/parameter_static/gPictoBoxFocusTextTex", G_IM_FMT_I, 32,
                           8, 0, G_TX_NOMIRROR | G_TX_WRAP, G_TX_NOMIRROR | G_TX_WRAP, G_TX_NOMASK, G_TX_NOMASK,
                           G_TX_NOLOD, G_TX_NOLOD);
    gSPComboRMPop(OVERLAY_DISP++);
    gSPTextureRectangle(OVERLAY_DISP++, 204 << 2, 177 << 2, (204 + 32) << 2, (177 + 8) << 2, G_TX_RENDERTILE, 0, 0,
                        1 << 10, 1 << 10);
    CLOSE_DISPS(gfxCtx);
}

// After the world, before the HUD (Play_Draw -> OnPlayDrawEnd).
void ComboPicto_Draw() {
    PlayState* play = gPlayState;
    if (play == nullptr || sState == PB_OFF) {
        return;
    }
    GraphicsContext* gfxCtx = play->state.gfxCtx;
    if (sLastTracedDraw != (int)sState) {
        sLastTracedDraw = (int)sState;
        Trace("draw state %d", (int)sState);
    }
    switch (sState) {
        case PB_SHOOT: {
            OPEN_DISPS(gfxCtx);
            Gfx* gfx = OVERLAY_DISP;
            FB_WriteFramebufferSliceToCPU(&gfx, sCapture, false);
            OVERLAY_DISP = gfx;
            CLOSE_DISPS(gfxCtx);
            sDevelopFrames = 0;
            sState = PB_DEVELOP;
            sFlash = 6;
            break;
        }
        case PB_LENS:
            ComboPicto_DrawFocusFrame(gfxCtx);
            break;
        case PB_PHOTO:
            ComboPicto_DrawStrips(gfxCtx, kPhotoTop - 33); // up, out of the message box's way
            break;
        case PB_VIEW:
            ComboPicto_DrawStrips(gfxCtx, kPhotoTop);
            break;
        default:
            break;
    }
    if (sFlash > 0) {
        OPEN_DISPS(gfxCtx);
        Gfx_SetupDL_39Overlay(gfxCtx);
        gDPPipeSync(OVERLAY_DISP++);
        gDPSetRenderMode(OVERLAY_DISP++, G_RM_XLU_SURF, G_RM_XLU_SURF2);
        gDPSetCombineMode(OVERLAY_DISP++, G_CC_PRIMITIVE, G_CC_PRIMITIVE);
        gDPSetPrimColor(OVERLAY_DISP++, 0, 0, 255, 255, 255, sFlash * 40);
        gDPFillRectangle(OVERLAY_DISP++, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
        CLOSE_DISPS(gfxCtx);
    }
}

namespace {

void ClearLeftovers() {
    if (sButton != 0 || INV_CONTENT(ITEM_LENS) == ITEM_LENS) {
        return;
    }
    for (int btn = 1; btn <= 3; btn++) {
        if (gSaveContext.equips.buttonItems[btn] == kUnderlying) {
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
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnGameFrameUpdate>([]() { FrameUpdate(); });
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnPlayDrawEnd>([]() { ComboPicto_Draw(); });
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnPlayerUpdate>([]() {
        if (sButton != 0 && gSaveContext.equips.buttonItems[sButton] != kUnderlying) {
            sButton = 0; // something else went on that button
        }
    });
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnSceneInit>([](int16_t) {
        sState = PB_OFF;
        ClearLeftovers();
    });
    GameInteractor::Instance->RegisterGameHookForID<GameInteractor::OnOpenText>(
        TEXT_COMBO_PICTO_KEEP, [](uint16_t* textId, bool* loadFromMessageTable) {
            sKeepMsg.LoadIntoFont();
            *loadFromMessageTable = false;
        });
    REGISTER_VB_SHOULD(VB_OVERRIDE_BUTTON_ITEM_USED, {
        s32* i = va_arg(args, s32*);
        Player* player = va_arg(args, Player*);
        s32* item = va_arg(args, s32*);
        if (gPlayState != nullptr && OnButton() && *i == sButton) {
            *item = ITEM_NONE_FE; // nothing for Hyrule's item code to do
            Raise(gPlayState, player);
        }
    });
}

} // namespace

// Player_Action_8084B1D8 (Hyrule's first-person view), each frame while it is up: with the box raised, A
// takes a picture and R shows the kept one instead of ending the view. Returns the buttons to leave alone.
extern "C" u16 Combo_PictoFirstPerson(PlayState* play, Player* player) {
    if (!gComboStoryMode || (sState != PB_LENS && sState != PB_VIEW)) {
        return 0;
    }
    const u16 press = play->state.input[0].press.button;
    if (sState == PB_LENS && CHECK_BTN_ALL(press, BTN_A)) {
        sState = PB_SHOOT;
        Sfx_PlaySfxCentered(NA_SE_SY_CAMERA_ZOOM_UP);
    } else if (CHECK_BTN_ALL(press, BTN_R)) {
        if (sState == PB_VIEW) {
            sState = PB_LENS;
        } else if (sKeptValid) {
            DecompressI5ToI8(sKeptI5, sPhotoI8, sizeof(sPhotoI8));
            sState = PB_VIEW;
        } else {
            Sfx_PlaySfxCentered(NA_SE_SY_ERROR);
        }
    }
    return BTN_A | BTN_R;
}

// The Termina page: C-left/down/right on the Pictograph Box. Either age.
extern "C" int Combo_PictoAssign(PlayState* play, int btn) {
    EnsureHooks();
    if (btn < 1 || btn > 3) {
        return 0;
    }
    for (int other = 1; other <= 3; other++) {
        if (other != btn && other == sButton && gSaveContext.equips.buttonItems[other] == kUnderlying) {
            gSaveContext.equips.buttonItems[other] = ITEM_NONE;
            gSaveContext.equips.cButtonSlots[other - 1] = SLOT_NONE;
        }
    }
    gSaveContext.equips.buttonItems[btn] = kUnderlying;
    gSaveContext.equips.cButtonSlots[btn - 1] = SLOT_LENS;
    Interface_LoadItemIcon1(play, btn);
    sButton = btn;
    return 1;
}

extern "C" int Combo_PictoAssigned(void) {
    return OnButton() ? 1 : 0;
}

extern "C" const char* Combo_PictoButtonIcon(s16 button) {
    if (button == sButton && OnButton()) {
        return "__OTR__icon_item_static_yar/gItemIconPictographBoxTex";
    }
    return nullptr;
}

extern "C" int Combo_PictoGetButton(void) {
    return sButton;
}

extern "C" void Combo_PictoSetButton(int btn) {
    sButton = (btn >= 1 && btn <= 3) ? btn : 0;
}

extern "C" void Combo_PictoEnsureHooks(void) {
    EnsureHooks();
}

// The launcher keeps the picture with the slot (combo.story.hyrulePicto).
extern "C" COMBO_EXPORT int SOH_StoryGetHyrulePicto(u8* out, int size) {
    if (!sKeptValid || out == nullptr || size < kPhotoI5Size) {
        return 0;
    }
    memcpy(out, sKeptI5, kPhotoI5Size);
    return kPhotoI5Size;
}

extern "C" COMBO_EXPORT void SOH_StorySetHyrulePicto(const u8* data, int size) {
    if (data == nullptr || size != kPhotoI5Size) {
        sKeptValid = false;
        return;
    }
    memcpy(sKeptI5, data, kPhotoI5Size);
    sKeptValid = true;
}
