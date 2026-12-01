// ComboShip Story mode, phase 2: the Song of Time chooses Link's age and Hyrule's era, separately.
//
// Playing the Song of Time in Hyrule (anywhere that isn't one of the song's own spots: time blocks, the
// Door of Time, ocarina spots, frogs, Gossip Stones) asks:
//   - Link's age:  child Link grows up / adult Link becomes a child; the world stays in the era it is in.
//   - The era:     Hyrule moves to the other era (seven years on, or back); Link stays the age he is.
//   - Stay.
// The era is which of the scene's layers is loaded (Play_Init asks Combo_StoryEraIsAdult instead of Link's
// age), so an adult Link can walk the child era and a child Link the adult one. Everything else in Hyrule
// still goes by Link's own age, as it always has. Doing both is plain time travel.
//
// The era is kept with the slot (bits 10-11 of combo.story.hyruleMask: 0 = follows Link's age,
// 1 = child era, 2 = adult era).
#ifdef COMBO_BUILD

#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/Enhancements/custom-message/CustomMessageManager.h"
#include "soh/Enhancements/custom-message/CustomMessageTypes.h"
#include "soh/Enhancements/SwitchAge.h"
#include <string>
#include <cstdio>

extern "C" {
#include "z64.h"
#include "macros.h"
#include "functions.h"
#include "variables.h"
extern int gComboStoryMode;
extern PlayState* gPlayState;
}

namespace {

enum Era { ERA_FOLLOW_AGE = 0, ERA_CHILD = 1, ERA_ADULT = 2 };
enum State { TT_OFF, TT_WAIT_CLOSE, TT_PROMPT };

// A small trace for the Song of Time prompt (logs/combo_time.log), to see the steps after a crash.
void Trace(const char* fmt, int a = 0, int b = 0, int c = 0, int d = 0) {
    FILE* f = fopen("logs/combo_time.log", "a");
    if (f != nullptr) {
        fprintf(f, fmt, a, b, c, d);
        fputc('\n', f);
        fclose(f);
    }
}

int sEra = ERA_FOLLOW_AGE;
int sWaitFrames = 0;
int sState = TT_OFF;
bool sHooked = false;
bool sPromptCancelled = false;
CustomMessage sPromptMsg;

bool EraIsAdult() {
    if (sEra == ERA_CHILD) {
        return false;
    }
    if (sEra == ERA_ADULT) {
        return true;
    }
    return LINK_IS_ADULT;
}

// The era after Link's age changes to `adult`: whatever it is now, stated explicitly unless it matches.
void KeepEraAcrossAgeChange(bool adultAfter) {
    const bool eraAdult = EraIsAdult();
    sEra = (eraAdult == adultAfter) ? ERA_FOLLOW_AGE : (eraAdult ? ERA_ADULT : ERA_CHILD);
}

// Reload the scene with Link where he stands (SwitchAge's respawn, without the age switch).
void ReloadInPlace(PlayState* play) {
    Player* player = GET_PLAYER(play);
    {
        // Some entrances lead to different scenes by era (the castle grounds / outside Ganon's Castle, the
        // market / its ruins): Link's spot in one means nothing in the other, so arrive at the entrance.
        const s32 layer = (EraIsAdult() ? 2 : 0) + (IS_DAY ? 0 : 1);
        const s32 entrance = gSaveContext.entranceIndex;
        if (gEntranceTable[entrance + layer].scene != play->sceneNum) {
            gSaveContext.respawnFlag = 0;
            play->nextEntranceIndex = (play->sceneNum == SCENE_HYRULE_CASTLE ||
                                       play->sceneNum == SCENE_OUTSIDE_GANONS_CASTLE)
                                          ? ENTR_CASTLE_GROUNDS_SOUTH_EXIT
                                          : entrance;
            play->transitionTrigger = TRANS_TRIGGER_START;
            play->transitionType = TRANS_TYPE_FADE_WHITE;
            gSaveContext.nextTransitionType = TRANS_TYPE_FADE_WHITE;
            return;
        }
    }
    gSaveContext.respawnFlag = 1;
    play->nextEntranceIndex = gSaveContext.entranceIndex;
    gSaveContext.respawn[RESPAWN_MODE_DOWN].entranceIndex = play->nextEntranceIndex;
    gSaveContext.respawn[RESPAWN_MODE_DOWN].roomIndex = play->roomCtx.curRoom.num;
    gSaveContext.respawn[RESPAWN_MODE_DOWN].pos = player->actor.world.pos;
    gSaveContext.respawn[RESPAWN_MODE_DOWN].yaw = player->actor.shape.rot.y;
    gSaveContext.entranceSpeed = 0.0f;
    if (play->roomCtx.curRoom.behaviorType2 < 4) {
        gSaveContext.respawn[RESPAWN_MODE_DOWN].playerParams = 0x0DFF;
    } else {
        gSaveContext.respawn[RESPAWN_MODE_DOWN].playerParams = 0x0D00 | GET_ACTIVE_CAM(play)->camDataIdx;
    }
    play->transitionTrigger = TRANS_TRIGGER_START;
    play->transitionType = TRANS_TYPE_FADE_WHITE;
    gSaveContext.nextTransitionType = TRANS_TYPE_FADE_WHITE;
    // respawnFlag 1 is the void-out respawn: skip its damage once, as SwitchAge does.
    static HOOK_ID hookId = 0;
    if (hookId != 0) {
        GameInteractor::Instance->UnregisterGameHookForID<GameInteractor::OnVanillaBehavior>(hookId);
    }
    hookId = REGISTER_VB_SHOULD(VB_INFLICT_VOID_DAMAGE, {
        *should = false;
        GameInteractor::Instance->UnregisterGameHookForID<GameInteractor::OnVanillaBehavior>(hookId);
        hookId = 0;
    });
}

void BuildPrompt() {
    const std::string age = LINK_IS_ADULT ? "Become a child" : "Grow up";
    const std::string era = EraIsAdult() ? "Return to the past" : "Go to the future";
    // Two choices and B to stay (the shape of the Song of Soaring's prompt).
    sPromptMsg = CustomMessage(std::string("\x08The Song of Time echoes...&&") + CustomMessage::TWO_WAY_CHOICE() +
                                   "%g" + age + "&" + era + "%w\x09",
                               TEXTBOX_TYPE_BLUE);
    sPromptMsg.Format(); // '&' -> newline, colors, and the MESSAGE_END terminator the decoder stops at
}

bool NearSongSpot(PlayState* play) {
    Actor* player = &GET_PLAYER(play)->actor;
    return Actor_FindNearby(play, player, ACTOR_OBJ_WARP2BLOCK, ACTORCAT_ITEMACTION, 300.0f) ||
           Actor_FindNearby(play, player, ACTOR_OBJ_TIMEBLOCK, ACTORCAT_ITEMACTION, 300.0f) ||
           Actor_FindNearby(play, player, ACTOR_EN_OKARINA_TAG, ACTORCAT_PROP, 120.0f) ||
           Actor_FindNearby(play, player, ACTOR_DOOR_TOKI, ACTORCAT_BG, 500.0f) ||
           Actor_FindNearby(play, player, ACTOR_EN_FR, ACTORCAT_NPC, 300.0f) ||
           Actor_FindNearby(play, player, ACTOR_EN_GS, ACTORCAT_NPC, 300.0f);
}

// The Song of Time is caught from its notes, before Hyrule's own song handling runs (no "You played..."
// box, no time wipe): the Song of Soaring's prompt opens from exactly this state, and it is a state Hyrule's
// message code is happy to open a new textbox from.
constexpr int kRing = 8;
const u8 kTimePitches[6] = { OCARINA_PITCH_A4, OCARINA_PITCH_D4, OCARINA_PITCH_F4,
                             OCARINA_PITCH_A4, OCARINA_PITCH_D4, OCARINA_PITCH_F4 };
u8 sRing[kRing];
int sRingLen = 0;
u8 sPrevPitch = OCARINA_PITCH_NONE;
volatile bool sMatched = false;

void ResetRing() {
    sRingLen = 0;
    sPrevPitch = OCARINA_PITCH_NONE;
}

void OnNote(uint8_t pitch, float, int8_t instrument) {
    if (instrument == OCARINA_INSTRUMENT_OFF) {
        ResetRing();
        return;
    }
    const bool counts = (pitch != sPrevPitch) && (pitch != OCARINA_PITCH_NONE);
    sPrevPitch = pitch;
    if (!counts) {
        return;
    }
    if (sRingLen == kRing) {
        for (int i = 1; i < kRing; i++) {
            sRing[i - 1] = sRing[i];
        }
        sRingLen--;
    }
    sRing[sRingLen++] = pitch;
    if (sRingLen < 6) {
        return;
    }
    for (int i = 0; i < 6; i++) {
        if (sRing[sRingLen - 6 + i] != kTimePitches[i]) {
            return;
        }
    }
    sMatched = true;
    sRingLen = 0;
}

// Song matched while Link plays freely: end the ocarina session ourselves (the Song of Soaring's way).
void TryTakeSong(PlayState* play) {
    MessageContext* msgCtx = &play->msgCtx;
    if (msgCtx->msgMode == MSGMODE_OCARINA_STARTING) {
        ResetRing();
    }
    if (!sMatched) {
        return;
    }
    sMatched = false;
    if (!gComboStoryMode || msgCtx->msgMode != MSGMODE_OCARINA_PLAYING ||
        msgCtx->ocarinaAction != OCARINA_ACTION_FREE_PLAY || NearSongSpot(play) ||
        !CHECK_QUEST_ITEM(QUEST_SONG_TIME)) {
        return; // a time block, the Door of Time, a lesson...: Hyrule's own Song of Time carries on
    }
    AudioOcarina_SetInstrument(OCARINA_INSTRUMENT_OFF);
    Sfx_PlaySfxCentered(NA_SE_SY_CORRECT_CHIME);
    msgCtx->ocarinaMode = OCARINA_MODE_04; // Link puts the ocarina away
    Message_CloseTextbox(play);
    sWaitFrames = 0;
    Trace("song of time (adult %d, era %d)", (int)LINK_IS_ADULT, sEra);
    sState = TT_WAIT_CLOSE;
}

void OnFrame() {
    PlayState* play = gPlayState;
    if (play == nullptr) {
        return;
    }
    if (sState == TT_OFF) {
        TryTakeSong(play);
        return;
    }
    MessageContext* msgCtx = &play->msgCtx;
    switch (sState) {
        case TT_WAIT_CLOSE:
            if (msgCtx->msgMode != MSGMODE_NONE) {
                return; // the ocarina's own textbox is still closing
            }
            {
                Player* player = GET_PLAYER(play);
                if (player == nullptr || (player->stateFlags2 & PLAYER_STATE2_OCARINA_PLAYING) ||
                    player->csAction != PLAYER_CSACTION_NONE) {
                    return; // still putting the ocarina away
                }
            }
            sWaitFrames = 0;
            BuildPrompt();
            Trace("prompt");
            Message_StartTextbox(play, TEXT_COMBO_STORY_TIME, NULL);
            sPromptCancelled = false;
            sState = TT_PROMPT;
            return;
        case TT_PROMPT: {
            // Read the answer once the box has closed (the Song of Soaring prompt's way): the choice box
            // closes over several frames, so the answering frame itself is easy to miss.
            if (msgCtx->msgMode != MSGMODE_NONE) {
                if (CHECK_BTN_ALL(play->state.input[0].press.button, BTN_B)) {
                    sPromptCancelled = true; // B closes the box with the cursor where it was: "stay"
                }
                return;
            }
            sState = TT_OFF;
            const int choice = sPromptCancelled ? 2 : msgCtx->choiceIndex;
            sPromptCancelled = false;
            Trace("choice %d (adult %d, era %d)", choice, (int)LINK_IS_ADULT, sEra);
            if (choice == 0) {
                KeepEraAcrossAgeChange(!LINK_IS_ADULT);
                SwitchAge(); // reloads the scene with Link where he stands, the other age
            } else if (choice == 1) {
                const bool toAdult = !EraIsAdult();
                sEra = (toAdult == (bool)LINK_IS_ADULT) ? ERA_FOLLOW_AGE : (toAdult ? ERA_ADULT : ERA_CHILD);
                ReloadInPlace(play);
            }
            return;
        }
    }
}

void EnsureHooks() {
    if (sHooked || GameInteractor::Instance == nullptr) {
        return;
    }
    sHooked = true;
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnOcarinaNote>(
        [](uint8_t pitch, float modulator, int8_t instrument) { OnNote(pitch, modulator, instrument); });
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnGameFrameUpdate>([]() { OnFrame(); });
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnSceneInit>([](int16_t scene) {
        if (gSaveContext.fileNum >= 0) {
            Trace("scene %d layer %d (adult %d, era %d)", (int)scene, (int)gSaveContext.sceneLayer,
                  (int)LINK_IS_ADULT, sEra);
        }
        sState = TT_OFF;
        ResetRing();
        sMatched = false;
    });
    GameInteractor::Instance->RegisterGameHookForID<GameInteractor::OnOpenText>(
        TEXT_COMBO_STORY_TIME, [](uint16_t* textId, bool* loadFromMessageTable) {
            sPromptMsg.LoadIntoFont();
            *loadFromMessageTable = false;
        });
}

} // namespace

// Ocarina song check (code_800EC960.c): leave the Song of Time to the prompt.
extern "C" int Combo_StoryTimeClaimsSong(void) {
    PlayState* play = gPlayState;
    if (!gComboStoryMode || play == nullptr || sState != TT_OFF) {
        return 0;
    }
    MessageContext* msgCtx = &play->msgCtx;
    if (msgCtx->msgMode != MSGMODE_OCARINA_PLAYING || msgCtx->ocarinaAction != OCARINA_ACTION_FREE_PLAY ||
        !CHECK_QUEST_ITEM(QUEST_SONG_TIME) || NearSongSpot(play)) {
        return 0;
    }
    return 1;
}

// Play_Init: which era's scene layers to load.
extern "C" int Combo_StoryEraIsAdult(void) {
    if (!gComboStoryMode) {
        return LINK_IS_ADULT;
    }
    return EraIsAdult() ? 1 : 0;
}

extern "C" int Combo_StoryEraGet(void) {
    return sEra;
}

extern "C" void Combo_StoryEraSet(int era) {
    sEra = (era == ERA_CHILD || era == ERA_ADULT) ? era : ERA_FOLLOW_AGE;
}

extern "C" void Combo_StoryTimeEnsureHooks(void) {
    EnsureHooks();
}

#endif // COMBO_BUILD
