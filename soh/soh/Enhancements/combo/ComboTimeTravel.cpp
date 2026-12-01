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
void Trace(const char* fmt, int a = 0, int b = 0, int c = 0) {
    FILE* f = fopen("logs/combo_time.log", "a");
    if (f != nullptr) {
        fprintf(f, fmt, a, b, c);
        fputc('\n', f);
        fclose(f);
    }
}

int sEra = ERA_FOLLOW_AGE;
int sWaitFrames = 0;
int sState = TT_OFF;
bool sHooked = false;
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
}

void BuildPrompt() {
    const std::string age = LINK_IS_ADULT ? "Become a child" : "Grow up";
    const std::string era = EraIsAdult() ? "Return to the past" : "Go to the future";
    // Two choices and B to stay (the shape of the Song of Soaring's prompt).
    sPromptMsg = CustomMessage(std::string("\x08The Song of Time echoes...&&") + CustomMessage::TWO_WAY_CHOICE() +
                                   "%g" + age + "&" + era + "%w\x09",
                               TEXTBOX_TYPE_BLUE);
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

void OnSongAction() {
    PlayState* play = gPlayState;
    if (!gComboStoryMode || play == nullptr || sState != TT_OFF) {
        return;
    }
    if (play->msgCtx.lastPlayedSong != OCARINA_SONG_TIME || NearSongSpot(play)) {
        return;
    }
    // Ours: Link puts the ocarina away (as the Song of Soaring does) rather than waiting, ocarina in hand,
    // for something nearby to answer the song.
    play->msgCtx.ocarinaMode = OCARINA_MODE_04;
    sWaitFrames = 0;
    Trace("song of time (adult %d, era %d)", (int)LINK_IS_ADULT, sEra);
    sState = TT_WAIT_CLOSE;
}

void OnFrame() {
    PlayState* play = gPlayState;
    if (play == nullptr || sState == TT_OFF) {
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
            // The song's own effect (the time wipe) runs its course first.
            if (Actor_Find(&play->actorCtx, ACTOR_OCEFF_WIPE, ACTORCAT_ITEMACTION) != nullptr) {
                return;
            }
            if (++sWaitFrames < 10) {
                return;
            }
            sWaitFrames = 0;
            BuildPrompt();
            Trace("prompt");
            Message_StartTextbox(play, TEXT_COMBO_STORY_TIME, NULL);
            sState = TT_PROMPT;
            return;
        case TT_PROMPT: {
            if (msgCtx->msgMode == MSGMODE_NONE) {
                sState = TT_OFF; // closed some other way (B, a cutscene): nothing chosen
                Trace("prompt closed without a choice");
                return;
            }
            // As the Better Save Menu reads its choices: only an answered choice counts.
            if (Message_GetState(msgCtx) != TEXT_STATE_CHOICE || !Message_ShouldAdvance(play)) {
                return;
            }
            sState = TT_OFF;
            // B answers too (Message_ShouldAdvance takes A or B): B is "stay".
            const bool stay = CHECK_BTN_ALL(play->state.input[0].press.button, BTN_B);
            const int choice = stay ? 2 : msgCtx->choiceIndex;
            Trace("choice %d (adult %d, era %d)", choice, (int)LINK_IS_ADULT, sEra);
            Message_CloseTextbox(play);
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
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnOcarinaSongAction>([]() { OnSongAction(); });
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnGameFrameUpdate>([]() { OnFrame(); });
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnSceneInit>([](int16_t) { sState = TT_OFF; });
    GameInteractor::Instance->RegisterGameHookForID<GameInteractor::OnOpenText>(
        TEXT_COMBO_STORY_TIME, [](uint16_t* textId, bool* loadFromMessageTable) {
            sPromptMsg.LoadIntoFont();
            *loadFromMessageTable = false;
        });
}

} // namespace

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
