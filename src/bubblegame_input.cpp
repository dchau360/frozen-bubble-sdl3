/*
 * Frozen-Bubble SDL2 C++ Port
 * Copyright (c) 2000-2012 The Frozen-Bubble Team
 * Copyright (c) 2026 dchau360
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * version 2, as published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software Foundation,
 * Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA
 */

#include "frozenbubble.h"
#include "bubblegame.h"
#include "audiomixer.h"
#include "highscoremanager.h"
#include "transitionmanager.h"
#include "gamesettings.h"
#include "platform.h"
#include "textinput.h"

#include <fstream>
#include <sstream>
#include <set>
#include <queue>
#include <map>

#include <cmath>
#include <algorithm>
#include "bubblegame_internal.h"

bool BubbleGame::HandleFinishedTap(float lx, float ly) {
    if (continuePrompt && gameFinish) {
        auto hit = [&](const SDL_Rect& r) {
            return r.w > 0 && lx >= r.x && lx < r.x + r.w && ly >= r.y && ly < r.y + r.h;
        };
        if (hit(continueBtnRect)) ResolveContinuePrompt(false);
        else if (hit(startOverBtnRect)) ResolveContinuePrompt(true);
        else if (hit(highscoresBtnRect)) {
            continueFocus = kContinueFocusHighscores;
            OpenOnlineHighscores();
        }
        // A tap anywhere else picks neither: the prompt is a real choice, so
        // it is never answered by a stray tap the way the panel before it is.
        return true;
    }
    if (!currentSettings.networkGame || !gameFinish) return false;
    auto inside = [&](const SDL_Rect& r) {
        return r.w > 0 && lx >= r.x && lx < r.x + r.w && ly >= r.y && ly < r.y + r.h;
    };
    if (ShowsMatchOverButtons()) {
        if (inside(statsExitBtn)) { QuitToTitle(); return true; }
        if (inside(statsDiscordBtn)) {
            PlaySFX("menu_selected");
            openDiscord();
            return true;
        }
    }
    if (statsTournamentBtn.w > 0 &&
        lx >= statsTournamentBtn.x && lx < statsTournamentBtn.x + statsTournamentBtn.w &&
        ly >= statsTournamentBtn.y && ly < statsTournamentBtn.y + statsTournamentBtn.h) {
        QuitToTitle();
        return true;
    }
    if (statsChatBtn.w <= 0) return false;
    if (lx < statsChatBtn.x || lx >= statsChatBtn.x + statsChatBtn.w ||
        ly < statsChatBtn.y || ly >= statsChatBtn.y + statsChatBtn.h)
        return false;
    if (chattingMode) FinishInGameChat(true);
    else StartInGameChat();
    return true;
}

bool BubbleGame::HandleRoyaleCornerTap(float lx, float ly) {
    if (!currentSettings.networkGame || currentSettings.playerCount <= 5 ||
        gameFinish || chattingMode) {
        return false;
    }
    static const SDL_Rect kCornerRects[4] = {
        {14, 13, 140, 218},   // slot 0 = top-left
        {486, 13, 140, 218},  // slot 1 = top-right
        {14, 241, 140, 218},  // slot 2 = bottom-left
        {486, 241, 140, 218}, // slot 3 = bottom-right
    };
    int tappedSlot = -1;
    for (int s = 0; s < 4; ++s) {
        const SDL_Rect& r = kCornerRects[s];
        if (lx >= r.x && lx < r.x + r.w && ly >= r.y && ly < r.y + r.h) {
            tappedSlot = s;
            break;
        }
    }
    if (tappedSlot < 0) return false;

    const bool spectating = (bubbleArrays[0].playerState != BubbleArray::PlayerState::ALIVE);
    for (int i = 1; i < currentSettings.playerCount; ++i) {
        const int effSlot = (bubbleArrays[i].displaySlot >= 0 && bubbleArrays[i].displaySlot < 4)
                                ? bubbleArrays[i].displaySlot
                                : bubbleArrays[i].parkedSlot;
        if (bubbleArrays[i].boardVisible &&
            effSlot == tappedSlot &&
            bubbleArrays[i].playerState == BubbleArray::PlayerState::ALIVE) {
            if (spectating) {
                if (netViewPinnedIdx == i) {
                    netViewPinnedIdx = -1;
                } else {
                    netViewPinnedIdx = i;
                }
                netViewAuto = true;
                ApplyNetViewAuto();
                PlaySFX("menu_change");
            } else {
                SetSendMalusToOne(sendMalusToOne == i ? -1 : i);
                PlaySFX("menu_change");
            }
            return true;
        }
    }
    return spectating;
}

void BubbleGame::HandleMouseAim(float mx, float my) {
    if (chattingMode) return;
    if (!currentSettings.mouseEnabled) return;
    if (currentSettings.playerCount < 1) return;
    // A dead player's board is frozen (UpdatePenguin clears their keyboard/gamepad
    // shooter flags the same way), but mouse/touch aim+fire are injected as a
    // separate path that bypasses that gate entirely -- without this, a player
    // who has already lost the round could keep aiming and firing by mouse for
    // as long as the round runs on for everyone else.
    if (bubbleArrays[0].playerState != BubbleArray::PlayerState::ALIVE) return;
    BubbleArray& bArr = bubbleArrays[0];
    const SDL_Rect& r = bArr.shooterSprite.rect;
    float sx = r.x + r.w * 0.5f;
    float sy = r.y + r.h * 0.5f;
    float dx = mx - sx;
    float dy = sy - my;  // flip y: up = positive
    // Only aim when mouse is above the shooter barrel (prevent backward shots)
    if (my > sy - 5.f) return;
    float ang = atan2f(dy, dx);
    if (ang < 0.1f) ang = 0.1f;
    if (ang > (float)PI - 0.1f) ang = (float)PI - 0.1f;
    bArr.mouseTargetAngle = ang;
}

bool BubbleGame::IsTouchBackSwipe(float startX, float startY,
                                  float endX, float endY) const {
    if (chattingMode) return false;
    if (currentSettings.playerCount < 1) return false;

    const SDL_Rect& r = bubbleArrays[0].shooterSprite.rect;
    // Same cutoff HandleMouseAim uses to reject backward shots, so the two
    // agree by construction: anything this function accepts is something aiming
    // has already declined to act on.
    const float aimCutoff = (r.y + r.h * 0.5f) - 5.f;
    if (startY <= aimCutoff) return false;

    const float dx = endX - startX;
    const float dy = endY - startY;
    // Long, and clearly horizontal. The menus use 40px, but a stray 40px here
    // would end the round rather than move a highlight.
    if (dx > -100.f) return false;
    return fabsf(dy) < fabsf(dx) * 0.6f;
}

void BubbleGame::HandleMouseFire(bool fromTouch, bool skipShot) {
    if (chattingMode) return;
    if (!currentSettings.mouseEnabled) return;
    if (currentSettings.playerCount < 1) return;
    // See the matching check in HandleMouseAim: mouseFirePending is applied in
    // UpdatePenguin() unconditionally, after the keyboard/gamepad path has
    // already cleared shooterAction for a dead player -- without this, a
    // stray click or tap in the game area (IsGameFinished() only covers the
    // whole round ending, not this player losing while others still play)
    // would fire a bubble for a board that has already lost.
    if (bubbleArrays[0].playerState != BubbleArray::PlayerState::ALIVE) return;
    bubbleArrays[0].mouseFirePending = true;
    // Recorded alongside the pending fire rather than read back at launch time:
    // by then the event that caused it is long gone, and mouse and touch are the
    // same code path from here on. Only the input badge distinguishes them.
    bubbleArrays[0].mouseFireWasTouch = fromTouch;
    bubbleArrays[0].mouseFireNext = skipShot && FireNextAllowed();
}

void BubbleGame::StartInGameChat() {
    if (!currentSettings.networkGame || chattingMode) return;
#ifdef __WASM_PORT__
    // SDL3's Emscripten backend cannot summon the mobile soft keyboard, so on
    // touch devices compose the message in a native browser prompt and send it
    // immediately instead of opening the in-canvas editor.
    if (WasmHasTouch()) {
        char msg[256] = "";
        if (WasmPromptText("Chat message:", "", msg, sizeof(msg)) && msg[0] != '\0') {
            chattingMode = true;
            snprintf(chatInputBuf, sizeof(chatInputBuf), "%s", msg);
            FinishInGameChat(true);
        }
        return;
    }
#endif
    chattingMode = true;
    chatInputBuf[0] = '\0';
    SDL_StartTextInput(SDL_GetKeyboardFocus());
    // Where the composing line is drawn, so the platform can lift the view
    // clear of the on-screen keyboard rather than covering it. Without this the
    // field sits behind the keyboard on a phone and you type blind.
    SetTextInputAreaLogical(const_cast<SDL_Renderer*>(renderer), {8, 300, 624, 20});
    SDL_Log("In-game chat opened (betweenRounds=%d)", gameFinish);
}

void BubbleGame::FinishInGameChat(bool sendMessage) {
    if (!chattingMode) return;

    if (EffectsEnabled() && sendMessage && chatInputBuf[0] != '\0') {
        NetworkClient* netClient = NetworkClient::Instance();
        if (netClient && netClient->IsConnected() && netClient->GetState() == IN_GAME) {
            char talkMsg[258];
            snprintf(talkMsg, sizeof(talkMsg), "t%s", chatInputBuf);
            netClient->SendGameData(talkMsg);
            SDL_Log("In-game chat sent (betweenRounds=%d, length=%zu)",
                    gameFinish, strlen(chatInputBuf));

            InGameChatMsg self;
            self.nick = netClient->GetPlayerNick();
            if (self.nick.empty()) self.nick = "Me";
            self.text = chatInputBuf;
            self.framesLeft = 300;  // 5 seconds at 60 fps
            inGameChatMessages.push_back(self);
            if (inGameChatMessages.size() > 10)
                inGameChatMessages.erase(inGameChatMessages.begin());
        }
    }

    chatInputBuf[0] = '\0';
    chattingMode = false;
    SDL_StopTextInput(SDL_GetKeyboardFocus());
    SDL_Log("In-game chat closed (sent=%d)", sendMessage);
}

std::vector<BubbleGame::GameMenuItem> BubbleGame::GameMenuItems() const {
    std::vector<GameMenuItem> items = {GameMenuItem::Resume};
    // The classic campaign's own two, where "level" and "start over" mean
    // what the continue prompt means by them (ArcadeContinueApplies).
    if (ArcadeContinueApplies() && !gameFinish) {
        items.push_back(GameMenuItem::RestartLevel);
        items.push_back(GameMenuItem::StartOver);
    }
    items.push_back(GameMenuItem::Sound);
    items.push_back(GameMenuItem::Music);
    items.push_back(GameMenuItem::ColorBlind);
    items.push_back(GameMenuItem::Controls);
    items.push_back(GameMenuItem::Quit);
    return items;
}

int BubbleGame::GameMenuRowCount() const {
    switch (gameMenuPage) {
        case GameMenuPage::Confirm: return 2;
        case GameMenuPage::Controls: return ControlsFirstKeyRow() + 5 + 1;
        default: return (int)GameMenuItems().size();
    }
}

PlayerKeys& BubbleGame::ControlsKeys() const {
    GameSettings* gs = GameSettings::Instance();
    PlayerKeys* all[5] = {&gs->player1Keys, &gs->player2Keys, &gs->player3Keys,
                          &gs->player4Keys, &gs->player5Keys};
    return *all[std::clamp(gameMenuControlsPlayer, 1, 5) - 1];
}

void BubbleGame::OpenGameMenu() {
    if (gameMenuOpen) return;
    if (chattingMode) FinishInGameChat(false);
    gameMenuOpen = true;
    gameMenuPage = GameMenuPage::Main;
    gameMenuFocus = 0;
    gameMenuAwaitBind = false;
    gameMenuStartMs = SDL_GetTicks();
    PlaySFX("menu_selected");
    if (!currentSettings.networkGame && !FrozenBubble::Instance()->GamePaused())
        FrozenBubble::Instance()->CallGamePause();
}

void BubbleGame::CloseGameMenu(bool quit) {
    if (!gameMenuOpen) return;
    gameMenuOpen = false;
    gameMenuAwaitBind = false;
    if (gameMenuPage == GameMenuPage::Controls) GameSettings::Instance()->SaveKeys();
    gameMenuPage = GameMenuPage::Main;
    FrozenBubble* fb = FrozenBubble::Instance();
    if (!currentSettings.networkGame && fb->GamePaused()) fb->CallGamePause();
    if (quit) {
        // Leaving from a pause: nothing is left to resume, and a later game
        // must not inherit this one's pause (AdvanceSimulation would move its
        // clocks on by however long this one sat paused).
        playedPause = false;
        modernPauseStartMs = 0;
        QuitToTitle();
    }
}

void BubbleGame::GameMenuBind(SDL_Scancode sc) {
    if (!GameMenuAwaitingBind()) return;
    PlayerKeys& keys = ControlsKeys();
    switch (gameMenuFocus - ControlsFirstKeyRow()) {
        case 0: keys.left = sc; break;
        case 1: keys.right = sc; break;
        case 2: keys.fire = sc; break;
        case 3: keys.center = sc; break;
        case 4: keys.fireNext = sc; break;
        default: break;
    }
    gameMenuAwaitBind = false;
    GameSettings::Instance()->SaveKeys();
    PlaySFX("typewriter");
}

void BubbleGame::ActivateGameMenuRow(int row) {
    gameMenuFocus = row;
    if (gameMenuPage == GameMenuPage::Confirm) {
        if (row != 0) {   // Cancel: back to the row that asked
            PlaySFX("cancel");
            const std::vector<GameMenuItem> items = GameMenuItems();
            gameMenuPage = GameMenuPage::Main;
            gameMenuFocus = (int)(std::find(items.begin(), items.end(), gameMenuConfirm) - items.begin());
            return;
        }
        PlaySFX("menu_selected");
        const GameMenuItem what = gameMenuConfirm;
        if (what == GameMenuItem::Quit) {
            CloseGameMenu(true);
        } else {
            // Unpause first: ReloadGame starts the level's own clocks. The
            // unpause moves the run's clock on by the time spent paused when
            // the next frame runs, which a restarted level wants (its run
            // keeps going) and a new run, whose clock starts now, does not.
            CloseGameMenu(false);
            ResolveContinuePrompt(what == GameMenuItem::StartOver);
            if (what == GameMenuItem::StartOver && playedPause) {
                playedPause = false;
                modernPauseStartMs = 0;
                if (!audMixer->IsHalted()) audMixer->ResumeMusic();
            }
        }
        return;
    }
    if (gameMenuPage == GameMenuPage::Controls) {
        const int first = ControlsFirstKeyRow();
        if (row == GameMenuRowCount() - 1) {   // DONE
            PlaySFX("menu_selected");
            GameSettings::Instance()->SaveKeys();
            gameMenuPage = GameMenuPage::Main;
            const std::vector<GameMenuItem> items = GameMenuItems();
            gameMenuFocus = (int)(std::find(items.begin(), items.end(), GameMenuItem::Controls) - items.begin());
        } else if (row < first) {   // PLAYER n: steps on, like RIGHT
            gameMenuControlsPlayer = gameMenuControlsPlayer % currentSettings.playerCount + 1;
            PlaySFX("menu_change");
        } else {
            gameMenuAwaitBind = true;
            PlaySFX("menu_selected");
        }
        return;
    }
    const std::vector<GameMenuItem> items = GameMenuItems();
    if (row < 0 || row >= (int)items.size()) return;
    GameSettings* gs = GameSettings::Instance();
    switch (items[row]) {
        case GameMenuItem::Resume:
            PlaySFX("menu_selected");
            CloseGameMenu(false);
            break;
        case GameMenuItem::RestartLevel:
        case GameMenuItem::StartOver:
            PlaySFX("menu_selected");
            gameMenuConfirm = items[row];
            gameMenuPage = GameMenuPage::Confirm;
            gameMenuFocus = 1;   // the choice that throws something away is never the default
            break;
        case GameMenuItem::Quit:
            PlaySFX("menu_selected");
            if (currentSettings.networkGame) {
                gameMenuConfirm = GameMenuItem::Quit;
                gameMenuPage = GameMenuPage::Confirm;
                gameMenuFocus = 1;
            } else {
                CloseGameMenu(true);
            }
            break;
        case GameMenuItem::Sound:
            gs->setSfxEnabled(!gs->canPlaySFX());
            PlaySFX("menu_change");   // heard only when it was just turned on
            break;
        case GameMenuItem::Music: {
            const bool on = !gs->canPlayMusic();
            gs->setMusicEnabled(on);
            // A local game is paused under the menu, so the music comes back
            // when it resumes; online it carries on now.
            audMixer->MusicSwitched(on, !currentSettings.networkGame);
            PlaySFX("menu_change");
            break;
        }
        case GameMenuItem::ColorBlind:
            gs->setColorBlind(!gs->colorBlind());
            PlaySFX("menu_change");
            break;
        case GameMenuItem::Controls:
            PlaySFX("menu_selected");
            gameMenuPage = GameMenuPage::Controls;
            gameMenuFocus = ControlsFirstKeyRow();
            if (!currentSettings.localMultiplayer) gameMenuControlsPlayer = 1;
            break;
    }
}

void BubbleGame::GameMenuKey(SDL_Keycode key, SDL_Scancode sc) {
    if (GameMenuAwaitingBind()) {
        // ESC gives up on this one; anything else becomes the binding.
        if (key == SDLK_ESCAPE || key == SDLK_AC_BACK) {
            gameMenuAwaitBind = false;
            PlaySFX("cancel");
        } else if (sc != SDL_SCANCODE_UNKNOWN) {
            GameMenuBind(sc);
        }
        return;
    }
    const int count = GameMenuRowCount();
    const bool playerRow = gameMenuPage == GameMenuPage::Controls && gameMenuFocus < ControlsFirstKeyRow();
    switch (key) {
        case SDLK_LEFT: case SDLK_RIGHT:
            if (playerRow) {
                const int n = currentSettings.playerCount;
                gameMenuControlsPlayer = (gameMenuControlsPlayer - 1 + (key == SDLK_RIGHT ? 1 : n - 1)) % n + 1;
                PlaySFX("menu_change");
                break;
            }
            if (gameMenuPage == GameMenuPage::Confirm) {
                gameMenuFocus = 1 - gameMenuFocus;
                PlaySFX("menu_change");
            } else if (gameMenuPage == GameMenuPage::Main) {
                // LEFT/RIGHT set the SOUND and MUSIC volumes; ENTER (or a
                // tap) still switches them, and the colour-blind switch flips.
                const std::vector<GameMenuItem> items = GameMenuItems();
                if (gameMenuFocus >= 0 && gameMenuFocus < (int)items.size()) {
                    const GameMenuItem it = items[gameMenuFocus];
                    if (it == GameMenuItem::Sound || it == GameMenuItem::Music)
                        audMixer->StepVolume(it == GameMenuItem::Music, key == SDLK_RIGHT ? 1 : -1,
                                             !currentSettings.networkGame);
                    else if (it == GameMenuItem::ColorBlind)
                        ActivateGameMenuRow(gameMenuFocus);
                }
            }
            break;
        case SDLK_UP:
            gameMenuFocus = (gameMenuFocus + count - 1) % count;
            PlaySFX("menu_change");
            break;
        case SDLK_DOWN: case SDLK_TAB:
            gameMenuFocus = (gameMenuFocus + 1) % count;
            PlaySFX("menu_change");
            break;
        case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE:
            ActivateGameMenuRow(gameMenuFocus);
            break;
        case SDLK_ESCAPE: case SDLK_AC_BACK: case SDLK_P: case SDLK_PAUSE:
            if (gameMenuPage != GameMenuPage::Main) {
                // Back to the main page, from the row that opened this one.
                ActivateGameMenuRow(gameMenuPage == GameMenuPage::Confirm ? 1 : count - 1);
            } else {
                CloseGameMenu(false);
            }
            break;
        default:
            break;
    }
}

void BubbleGame::GameMenuTap(float x, float y) {
    if (GameMenuAwaitingBind()) {   // a tap gives up on the binding
        gameMenuAwaitBind = false;
        PlaySFX("cancel");
        return;
    }
    const int count = GameMenuRowCount();
    for (int i = 0; i < count && i < modernui::kListRows; ++i) {
        const SDL_Rect& r = gameMenuBtn[i];
        if (r.w > 0 && x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) {
            ActivateGameMenuRow(i);
            return;
        }
    }
}

void BubbleGame::HandleInput(SDL_Event *e) {
    // Map gamepad/D-pad to keyboard-equivalent actions
    if (e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        if (currentSettings.localMultiplayer) {
            // In local multiplayer, per-player movement is polled directly in UpdatePenguin.
            // Only handle global buttons (B=quit, START=pause) via fake key events.
            // A button also handled when game is finished so players can continue to next round.
            SDL_KeyboardEvent fake{};
            fake.type = SDL_EVENT_KEY_DOWN;
            fake.down = true;
            switch (e->gbutton.button) {
                case SDL_GAMEPAD_BUTTON_EAST:    fake.key = SDLK_ESCAPE; break;
                case SDL_GAMEPAD_BUTTON_START:   fake.key = SDLK_P; break;
                case SDL_GAMEPAD_BUTTON_SOUTH:
                    if (gameFinish) { fake.key = SDLK_SPACE; break; }
                    return;
                default: return;
            }
            SDL_Event fakeEvent;
            fakeEvent.type = SDL_EVENT_KEY_DOWN;
            fakeEvent.key = fake;
            HandleInput(&fakeEvent);
            return;
        }
        SDL_KeyboardEvent fake{};
        fake.type = SDL_EVENT_KEY_DOWN;
        fake.down = true;
        switch (e->gbutton.button) {
            case SDL_GAMEPAD_BUTTON_DPAD_LEFT:  fake.key = SDLK_LEFT; break;
            case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: fake.key = SDLK_RIGHT; break;
            // Up/down only mean something on the CONTINUE? prompt, where
            // they move to and from ONLINE HIGH SCORES.
            case SDL_GAMEPAD_BUTTON_DPAD_UP:
                if (!continuePrompt) return;
                fake.key = SDLK_UP;
                break;
            case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
                if (!continuePrompt) return;
                fake.key = SDLK_DOWN;
                break;
            case SDL_GAMEPAD_BUTTON_SOUTH:      fake.key = SDLK_SPACE; break;
            case SDL_GAMEPAD_BUTTON_EAST:       fake.key = SDLK_ESCAPE; break;
            case SDL_GAMEPAD_BUTTON_START:      fake.key = SDLK_P; break;
            case SDL_GAMEPAD_BUTTON_WEST:       fake.key = SDLK_T; break; // X=Chat
            case SDL_GAMEPAD_BUTTON_NORTH:      // Y=Discord results, once the match is over
                if (!ShowsMatchOverButtons()) return;
                fake.key = SDLK_D;
                break;
            default: return;
        }
        SDL_Event fakeEvent;
        fakeEvent.type = SDL_EVENT_KEY_DOWN;
        fakeEvent.key = fake;
        HandleInput(&fakeEvent);
        return;
    }

    switch(e->type) {
        case SDL_EVENT_TEXT_INPUT:
            if (chattingMode) {
                size_t curLen = strlen(chatInputBuf);
                size_t addLen = strlen(e->text.text);
                if (curLen + addLen < sizeof(chatInputBuf) - 1)
                    strcat(chatInputBuf, e->text.text);
            }
            return;
        case SDL_EVENT_KEY_DOWN:
            // The text editor owns every key while open. Characters arrive through
            // SDL_EVENT_TEXT_INPUT; consuming key-down events prevents gameplay actions.
            if (chattingMode) {
                if (e->key.key == SDLK_BACKSPACE) {
                    BackspaceUtf8(chatInputBuf);
                } else if (!e->key.repeat &&
                           (e->key.key == SDLK_RETURN || e->key.key == SDLK_KP_ENTER)) {
                    FinishInGameChat(true);
                } else if (!e->key.repeat &&
                           (e->key.key == SDLK_ESCAPE || e->key.key == SDLK_AC_BACK)) {
                    FinishInGameChat(false);
                }
#ifdef __WASM_PORT__
                // Reported live (desktop itch.io): every other character in a chat
                // message came through, but Space never did. Emscripten's SDL3 port
                // never emits a space through SDL_EVENT_TEXT_INPUT while composing --
                // confirmed the same gap in the nickname field's identical
                // TEXT_INPUT-only pipeline. Append it directly from the keydown
                // instead, same workaround LobbyChatTypingKey already uses for the
                // lobby's own chat box. Native builds don't need this (real SDL text
                // input already delivers a space character there) and must not get
                // it, or holding Space would insert two per press.
                else if (e->key.key == SDLK_SPACE) {
                    size_t len = strlen(chatInputBuf);
                    if (len + 1 < sizeof(chatInputBuf)) {
                        chatInputBuf[len] = ' ';
                        chatInputBuf[len + 1] = '\0';
                    }
                }
#endif
                return;
            }
            if(e->key.repeat) break;
            switch(e->key.key) {
                case SDLK_AC_BACK:
                case SDLK_ESCAPE:
                    QuitToTitle();
                    break;
                case SDLK_F11: // mute / unmute audio
                    // Unmuting resumes whatever was playing. It used to restart
                    // "main1p" from the top, which was both a restart and the
                    // wrong track in any game not using it.
                    if(audMixer->IsHalted() == true) audMixer->MuteAll(true);
                    else audMixer->MuteAll();
                    break;
                case SDLK_C: // toggle colorblind mode
                    {
                        GameSettings *settings = GameSettings::Instance();
                        const SDL_Scancode sc = e->key.scancode;
                        const PlayerKeys* allKeys[5] = {
                            &settings->player1Keys, &settings->player2Keys, &settings->player3Keys,
                            &settings->player4Keys, &settings->player5Keys
                        };
                        const int activePlayers = currentSettings.networkGame ? 1 : currentSettings.playerCount;
                        bool bound = false;
                        if (sc != SDL_SCANCODE_UNKNOWN) {
                            for (int pi = 0; pi < activePlayers && pi < 5; ++pi) {
                                const PlayerKeys& k = *allKeys[pi];
                                if (sc == k.left || sc == k.right || sc == k.fire || sc == k.center || sc == k.fireNext) {
                                    bound = true;
                                    break;
                                }
                            }
                        }
                        // Playback must not write settings.ini mid-round (the
                        // SessionMode boundary); the toggle simply does nothing
                        // there rather than persisting a presentation choice.
                        if (!bound && EffectsEnabled()) {
                            bool currentMode = settings->colorBlind();
                            settings->SetValue("GFX:ColorblindBubbles", currentMode ? "false" : "true");
                            SDL_Log("Colorblind mode: %s", currentMode ? "OFF" : "ON");
                        }
                    }
                    break;
                case SDLK_T:
                    if (currentSettings.networkGame) StartInGameChat();
                    break;
                case SDLK_D: {
                    // Not when D is one of the players' own game keys.
                    GameSettings *settings = GameSettings::Instance();
                    const SDL_Scancode sc = e->key.scancode;
                    const PlayerKeys* allKeys[5] = {
                        &settings->player1Keys, &settings->player2Keys, &settings->player3Keys,
                        &settings->player4Keys, &settings->player5Keys
                    };
                    const int activePlayers = currentSettings.networkGame ? 1 : currentSettings.playerCount;
                    bool bound = false;
                    if (sc != SDL_SCANCODE_UNKNOWN) {
                        for (int pi = 0; pi < activePlayers && pi < 5; ++pi) {
                            const PlayerKeys& k = *allKeys[pi];
                            if (sc == k.left || sc == k.right || sc == k.fire || sc == k.center || sc == k.fireNext) {
                                bound = true;
                                break;
                            }
                        }
                    }
                    if (!bound && ShowsMatchOverButtons() && HasDiscordInvite()) {
                        PlaySFX("menu_selected");
                        openDiscord();
                    }
                    break;
                }
                case SDLK_LEFT:
                case SDLK_RIGHT:
                    if (continuePrompt) {
                        continueFocus = e->key.key == SDLK_RIGHT ? kContinueFocusStartOver
                                                                 : kContinueFocusContinue;
                        PlaySFX("menu_change");
                    }
                    break;
                case SDLK_DOWN:
                    if (continuePrompt && ContinueHasHighscores() &&
                        continueFocus != kContinueFocusHighscores) {
                        continueFocus = kContinueFocusHighscores;
                        PlaySFX("menu_change");
                    }
                    break;
                case SDLK_UP:
                    if (continuePrompt && continueFocus == kContinueFocusHighscores) {
                        continueFocus = kContinueFocusContinue;
                        PlaySFX("menu_change");
                    }
                    break;
                case SDLK_TAB:
                    if (continuePrompt) {
                        continueFocus = (continueFocus + 1) % (ContinueHasHighscores() ? 3 : 2);
                        PlaySFX("menu_change");
                        break;
                    }
                    // >5-player royale only: page through remote boards. CycleNetViewPage()
                    // itself no-ops for <=5-player/non-network games; the chattingMode guard
                    // above already keeps this from firing while composing a chat message.
                    CycleNetViewPage();
                    break;
                // Single player targeting keys (original lines 1681-1690)
                // Keys 1-4 target opponents rp1-rp4, key 0 or 5 clears targeting
                case SDLK_1:
                case SDLK_2:
                case SDLK_3:
                case SDLK_4:
                case SDLK_0:
                    if (currentSettings.networkGame && currentSettings.playerCount > 5 &&
                        !gameFinish) {
                        // >5 royale: slot-relative keys. Alive: key k targets whatever
                        // living board is currently shown in mini-slot k-1; 0 clears back
                        // to random-per-attack (active regardless of the host's
                        // singlePlayerTargetting toggle, since >5-alive rooms always use
                        // one-target attacks). Dead (spectating): key k instead PINS that
                        // board into view -- it stays on screen even when the auto ranker
                        // would swap it out -- and 0 unpins back to pure auto.
                        bool spectating =
                            bubbleArrays[0].playerState != BubbleArray::PlayerState::ALIVE;
                        if (e->key.key == SDLK_0) {
                            if (spectating) {
                                netViewPinnedIdx = -1;
                                netViewAuto = true;
                                ApplyNetViewAuto();
                                PlaySFX("menu_change");
                            } else {
                                SetSendMalusToOne(-1);
                            }
                        } else {
                            int slot = (e->key.key == SDLK_1) ? 0
                                     : (e->key.key == SDLK_2) ? 1
                                     : (e->key.key == SDLK_3) ? 2 : 3;
                            for (int i = 1; i < currentSettings.playerCount; i++) {
                                const int effSlot = (bubbleArrays[i].displaySlot >= 0 && bubbleArrays[i].displaySlot < 4)
                                                        ? bubbleArrays[i].displaySlot
                                                        : bubbleArrays[i].parkedSlot;
                                if (bubbleArrays[i].boardVisible &&
                                    effSlot == slot &&
                                    bubbleArrays[i].playerState == BubbleArray::PlayerState::ALIVE) {
                                    if (spectating) {
                                        // Pinning implies watching auto view: leave
                                        // manual paging if active so the pin shows.
                                        netViewPinnedIdx = i;
                                        netViewAuto = true;
                                        ApplyNetViewAuto();
                                        PlaySFX("menu_change");
                                    } else {
                                        SetSendMalusToOne(i);
                                    }
                                    break;
                                }
                            }
                            // No living board in that slot: no-op.
                        }
                    } else if (currentSettings.networkGame && currentSettings.playerCount >= 3 &&
                               currentSettings.singlePlayerTargetting && !gameFinish) {
                        int target = -1;
                        if (e->key.key == SDLK_1) target = 1;
                        else if (e->key.key == SDLK_2 && currentSettings.playerCount >= 3) target = 2;
                        else if (e->key.key == SDLK_3 && currentSettings.playerCount >= 4) target = 3;
                        else if (e->key.key == SDLK_4 && currentSettings.playerCount >= 5) target = 4;
                        // SDLK_0 stays -1 to clear targeting
                        SetSendMalusToOne(target);
                    }
                    break;
                case SDLK_SPACE:
                    // Fire TV remote A button (mapped to SDLK_SPACE) should also continue
                    // the round when the game is finished — same as SDLK_RETURN below.
                    // During active play SDLK_SPACE is the fire key and is handled elsewhere,
                    // so only fall through here when gameFinish is set.
                    if (gameFinish && singleBubbles.size() == 0)
                        goto handle_return;
                    break;
                default:
                    // Any configured fire key (up arrow, C, V, etc.) continues round when finished
                    if (gameFinish && singleBubbles.size() == 0) {
                        GameSettings* gs2 = GameSettings::Instance();
                        SDL_Scancode sc = e->key.scancode;
                        if (sc == gs2->player1Keys.fire || sc == gs2->player2Keys.fire ||
                            sc == gs2->player3Keys.fire || sc == gs2->player4Keys.fire ||
                            sc == gs2->player5Keys.fire)
                            goto handle_return;
                    }
                    break;
                case SDLK_RETURN:
                handle_return:
                    // During play, RETURN opens chat. Between rounds it retains its
                    // next-round action; T or gamepad X opens chat in either state.
                    if (currentSettings.networkGame && !gameFinish) {
                        StartInGameChat();
                        break;
                    }
                    if (!gameFinish || (gameFinish && singleBubbles.size() > 0)) break;

                    // In network game, synchronize new game with opponent
                    if (currentSettings.networkGame) {
                        if (IsTournamentRound()) {
                            QuitToTitle();
                            break;
                        }
                        // If match is over (victories limit reached), return to lobby
                        if (gameMatchOver) {
                            SDL_Log("Match over - victories limit reached, returning to lobby");
                            QuitToTitle();
                            break;
                        }
                        // If all opponents have disconnected, no one to play with - return to lobby
                        if (connectedPlayerCount <= 1) {
                            SDL_Log("No connected opponents remain - returning to lobby");
                            QuitToTitle();
                            break;
                        }
                        // Send 'n' and start waiting - render loop will start game when both ready
                        // Guard: don't send 'n' again if already waiting (prevents double-counting at peers)
                        if (!waitingForOpponentNewGame) {
                            SDL_Log("Sending newgame signal 'n' to opponent (gameFinish=%d, gameWon=%d, gameLost=%d)",
                                    gameFinish, gameWon, gameLost);
                            if (SendReadyForNextRound()) {
                                waitingForOpponentNewGame = true;
                                // Don't reset opponentsReadyCount here — 'n' messages from peers may have
                                // already arrived before we pressed ENTER, and resetting would lose them.
                                // The count is reset in the render loop when the new game actually starts.
                                SDL_Log("Waiting for all opponents to be ready (already have %d/%d)...",
                                        opponentsReadyCount, connectedPlayerCount - 1);
                            }
                        }
                    } else {
                        // Single player or local multiplayer
                        if (gameMatchOver && currentSettings.localMultiplayer) {
                            SDL_Log("Local match over - victories limit reached, returning to menu");
                            QuitToTitle();
                        } else {
                            UpdateMultiplayerCompletionState();
                        }

                        if (gameMatchOver && currentSettings.localMultiplayer) {
                            break;
                        } else if (currentSettings.mpTraining && mpTrainDone) {
                            // Training ended: show highscores or return to title
                            if (pendingHighscore) {
                                pendingHighscore = false;
                                HighscoreManager::Instance()->ShowNewScorePanel(0);
                                HighscoreManager::Instance()->ShowScoreScreen(0);
                            } else {
                                QuitToTitle();
                            }
                        } else if (gameWon || gameMpDone) {
                            // An ad break every kLevelAdEvery levels of a
                            // solo game, as the player moves on from the
                            // cleared card (user request).
                            if (LevelBreakAdApplies(curLevel)) continueAd();
                            ++curLevel;
                            // If a highscore was earned and this would end the game, show score screen first
                            bool willEnd = (curLevel > (int)loadedLevels.size() && !currentSettings.randomLevels);
                            if (willEnd && pendingHighscore) {
                                pendingHighscore = false;
                                HighscoreManager::Instance()->ShowNewScorePanel(0);
                                HighscoreManager::Instance()->ShowScoreScreen(0);
                            } else {
                                ReloadGame(curLevel);
                            }
                        } else if (gameLost) {
                            // gameLost is only ever set for single-player (see
                            // CheckGameState/DoFrozenAnimation, both gated on
                            // playerCount < 2), so bubbleArrays[0] is the one
                            // player here. Score accumulates across levels
                            // within a life (see the isDefaultClassic comment
                            // in NewGame()), but dying ends that life -- the
                            // retry ReloadGame(curLevel) starts is a new one,
                            // and must not inherit the score the life that
                            // just ended built up. bArray.score was already
                            // read for the game-over panel and (opt-in) stats
                            // upload before gameLost was set, so it is safe to
                            // zero now.
                            bubbleArrays[0].score = 0;
                            // The classic solo campaign asks first: the
                            // CONTINUE? prompt decides between retrying this
                            // level and starting over from level 1
                            // (ResolveContinuePrompt). Other solo modes just
                            // retry the level.
                            if (ArcadeContinueApplies()) {
                                if (!continuePrompt) {
                                    continuePrompt = true;
                                    continueFocus = kContinueFocusContinue;
                                    PlaySFX("menu_selected");
                                } else if (continueFocus == kContinueFocusHighscores) {
                                    OpenOnlineHighscores();
                                } else {
                                    ResolveContinuePrompt(continueFocus == kContinueFocusStartOver);
                                }
                                break;
                            }
                            // A plain retry is a continue too: the run stops
                            // counting for the highscore tables.
                            runUsedContinue = true;
                            // A death ends a random-levels streak: back to 1.
                            if (currentSettings.randomLevels) curLevel = 1;
                            ReloadGame(curLevel);
                        }
                    }
                    break;
            }
            break;
    }
}
