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

#ifndef BUBBLEGAME_INTERNAL_H
#define BUBBLEGAME_INTERNAL_H

// Internal shared declarations for the bubblegame_*.cpp translation units.
// Not part of the public BubbleGame interface (see bubblegame.h).

#include "frozenbubble.h"
#include "bubblegame.h"
#include "audiomixer.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

// A mini board's launch rect is laid out for a full-size bubble (it is drawn
// at 32px); a 16px shot leaves from its centre, half a mini bubble in, as the
// original's (left + right) / 2 - BUBBLE_SIZE / 2 with the size halved puts it.
constexpr int kMiniLaunchInset = 8;

inline int LaunchSubstepCount(int bubbleSize, float deltaScale) {
    if (!std::isfinite(deltaScale) || deltaScale <= 0.0f) return 1;
    const float distance = static_cast<float>(BUBBLE_SPEED) * deltaScale;
    const float collisionRadius = static_cast<float>(bubbleSize) * 0.82f;
    return std::max(1, static_cast<int>(std::ceil(distance / collisionRadius)));
}

// Exponential smoothing toward a freshly-read value, for a per-frame input
// that is noisier than what it represents. FrozenBubble::deltaScale is
// derived from SDL_GetTicks(), whose whole-millisecond resolution makes a
// steady 60fps frame's own "elapsed" alternate between 16ms and 17ms every
// single frame -- an exact, persistent few-percent oscillation in
// deltaScale, not incidental noise. That is invisible to the real bubble's
// own incremental per-frame movement, but the aim guide re-simulates its
// entire multi-hundred-step preview path from scratch every frame, so that
// oscillation accumulates over the path length and visibly shimmers the
// dotted line even while the aim angle itself is perfectly still. A rate of
// 0.2 damps that alternation to a small fraction of its raw size within a
// couple of frames while still tracking a real, sustained change (an actual
// frame-rate drop, or the player changing the speed-multiplier setting)
// within a handful of frames -- imperceptible for a preview line, unlike
// the flicker it replaces.
inline float SmoothTowards(float current, float target, float rate = 0.2f) {
    if (!std::isfinite(target)) return current;
    return current + (target - current) * rate;
}

struct SingleBubble {
    int assignedArray; // assigned board to use
    int bubbleId; // id to use bubble image
    float posX, posY; // current position as floats for accurate movement
    float oldPosX, oldPosY; // old position as floats
    SDL_Point pos; // integer position for rendering/collision
    SDL_Point oldpos; // old integer position
    float direction = PI/2.0f; // angle
    bool falling = false; // is falling from the top
    bool launching = false; // is launched from shooter
    int leftLimit, rightLimit, topLimit; // limit before bouncing
    bool lowGfx = false; // running on lowgfx
    int bubbleSize = 32; // bubble size (change when creating for small variants)
    // Screen Y this bubble must fall past before a chain reaction swings it
    // back up to its target. Screen-space, so it belongs to the board's slot
    // rather than being one global number -- see ChainArcThreshold.
    int chainArcThreshold = 380;
    // Set on probe bubbles the bot AI flies through a board to see where a
    // shot would land. They must not be heard, only measured.
    bool simulated = false;
    // Fired with the swap button: the pocketed bubble. Drawing only (the
    // ring BubbleGame::DrawSwapShotRing puts round it in flight).
    bool swapShot = false;
    // Launch speed relative to BUBBLE_SPEED: 0.5 on a 3-5 player game's mini
    // boards, as the original halves $BUBBLE_SPEED with the bubble size
    // there (iter_players). Mini shots used to fly at full speed, twice as
    // fast for their board.
    float speedScale = 1.0f;
    float speedX = 0, speedY = 0, genSpeed = 0; // used for falling bubbles
    bool chainExists = false; // enable chain reaction animation
    SDL_Point chainDest = {}; //where to land when chain reacting
    bool chainGoingUp = false; // flag that chain reaction bubble is going up (physics phase)
    int chainRow = -1, chainCol = -1; // grid position for chain reaction landing
    bool chainReachedDest = false; // flag that chain reaction bubble reached destination
    bool exploding = false; // if bubble is exploding animation
    bool shouldClear = false; // if the bubble should be deleted now
    int waitForFall = 0; // frames to wait before falling
    SDL_Rect rect = {}; // rendering rect

    void CopyBubbleProperties(Bubble *prop) {
        bubbleId = (*prop).bubbleId;
        pos = (*prop).pos;
    }

    void GenerateFreeFall(GameplayRng &rng, bool explode = false, int waitTime = 0) {
        speedX = (rng.Range(3.0f) - 1.5) / (bubbleSize >= 32 ? 1 : 2);
        speedY = (-rng.Range(4.0f) - 2) / (bubbleSize >= 32 ? 1 : 2);
        if (!explode) {
            falling = true;
            waitForFall = waitTime;
        }
        else exploding = true;
    }

    bool IsCollision(Bubble *bubble) {
        if (bubble->bubbleId == -1) return false;
        if (pos.y < topLimit) return true; // end if out of bounds ontop
        const double threshold = bubbleSize * 0.82;
        const double distanceCollision = threshold * threshold;
        const double dx = bubble->pos.x - pos.x;
        const double xs = dx * dx;
        if (xs > distanceCollision) return false;
        const double dy = bubble->pos.y - pos.y;
        return (xs + dy * dy) < distanceCollision; 
    }

    // realFrames: the real time this step covers, in 60 fps frames
    // (BubbleGame::stepRealFrames). Exploding bubbles move by it, so a 144 Hz
    // browser no longer flings them twice as fast; < 0 keeps the old
    // once-per-step motion, which a replay recorded before simRulesVersion 2
    // needs to play back as it was recorded.
    void UpdatePosition(float deltaScale, float realFrames = -1.0f) {
        const float ds = deltaScale;
        if (launching) {
            // Update old positions
            oldPosX = posX;
            oldPosY = posY;

            float dx = ((float)BUBBLE_SPEED) * speedScale * cosf(direction) * ds;
            float dy = ((float)BUBBLE_SPEED) * speedScale * sinf(direction) * ds;

            // Update float positions
            posX += dx;  // Move in direction of angle (cos gives correct sign)
            posY -= dy;  // Always move up (negative Y)

            // Sync integer positions for rendering/collision
            oldpos = pos;
            pos.x = (int)posX;
            pos.y = (int)posY;
            if (pos.x < leftLimit) {
                if (!simulated) AudioMixer::Instance()->PlaySFX("rebound");
                posX = 2.0f * leftLimit - posX;
                pos.x = (int)posX;
                direction -= 2.0f * (direction-PI/2.0f);
            }
            if (pos.x > rightLimit - bubbleSize) {
                if (!simulated) AudioMixer::Instance()->PlaySFX("rebound");
                posX = 2.0f * (rightLimit - bubbleSize) - posX;
                pos.x = (int)posX;
                direction += 2.0f * (PI/2.0f-direction);
            }
        }
        else if (falling) {
            if (waitForFall > 0) {
                waitForFall--;
            }
            else {
                if (!chainExists) {
                    // Falling bubbles should have both horizontal and vertical movement
                    posX += speedX * 0.5 * ds;
                    posY += genSpeed * 0.5 * ds;
                    genSpeed += FREEFALL_CONSTANT * 0.5 * ds;
                    pos.x = (int)posX;
                    pos.y = (int)posY;
                }
                else {
                    // Chain reaction movement - physics-based parabolic arc like original FB
                    // BUT only start the swooping animation after bubble falls below threshold (maxy)
                    // This creates visible delay after explosion and makes arc animation visible
                    const float maxy = static_cast<float>(chainArcThreshold);
                    const float acceleration = FREEFALL_CONSTANT * 3.0f;

                    // Only start chain reaction physics if bubble has fallen below maxy OR already started
                    if (posY > maxy || chainGoingUp) {
                        if (!chainGoingUp) {
                            // First time: calculate horizontal speed needed to reach destination
                            float time_to_zero = genSpeed / acceleration;
                            float distance_to_zero = genSpeed * (genSpeed / acceleration + 1.0f) / 2.0f;
                            float tobe_sqrted = 1.0f + 8.0f / acceleration * (posY - chainDest.y + distance_to_zero);

                            if (tobe_sqrted < 0) {
                                // Avoid sqrt of negative number
                                speedX = 0;
                            } else {
                                float time_to_destination = (-1.0f + sqrt(tobe_sqrted)) / 2.0f;
                                if (time_to_zero + time_to_destination == 0) {
                                    // Avoid division by zero
                                    speedX = 0;
                                } else {
                                    speedX = (chainDest.x - posX) / (time_to_zero + time_to_destination);
                                }
                            }
                            chainGoingUp = true;
                        }

                        // Apply physics: decelerate (going up), then accelerate (falling back down)
                        genSpeed -= acceleration * ds;
                        posX += speedX * ds;

                        // Stop horizontal movement if we've reached destination X
                        if (fabs(posX - chainDest.x) < fabs(speedX * ds)) {
                            posX = chainDest.x;
                            speedX = 0;
                        }

                        posY += genSpeed * ds;

                        // Check if reached destination Y (going upward, so Y decreases)
                        // Trigger when we've reached or passed the target
                        if (posY <= chainDest.y) {
                            posY = chainDest.y;
                            posX = chainDest.x;
                            shouldClear = true;
                            chainReachedDest = true;
                            SDL_Log("Chain reaction: bubble %d reached dest at (%.1f,%.1f)", bubbleId, posX, posY);
                        }

                        pos.x = (int)posX;
                        pos.y = (int)posY;
                    } else {
                        // Before reaching maxy threshold, just fall normally
                        posY += genSpeed * ds;
                        genSpeed += FREEFALL_CONSTANT * 0.5 * ds;
                        pos.x = (int)posX;
                        pos.y = (int)posY;
                    }
                }
                // A chain bubble dips below the board before it swoops back
                // up; at a high step scale that dip went past 470 and the
                // bubble was deleted mid-flight, so its chain never landed.
                // It is only dropped once far off screen (it always turns).
                if (chainExists && realFrames >= 0.0f) {
                    if (pos.y > 960) shouldClear = true;
                } else if (pos.y > 470) {
                    shouldClear = true;
                }
            }
        }
        else if (exploding) {
            const float k = realFrames >= 0.0f ? 0.5f * realFrames : 0.5f;
            posX += speedX * k;
            posY += speedY * k;
            speedY += FREEFALL_CONSTANT * k;
            pos.x = (int)posX;
            pos.y = (int)posY;
            if(pos.y > 470) shouldClear = true;
        }
    }

    void Render(SDL_Renderer *rend, SDL_Texture *bubbles[]) {
        if (bubbleId == -1) return;
        rect.x = pos.x;
        rect.y = pos.y;
        rect.w = rect.h = bubbleSize;
        { SDL_FRect fr = ToFRect(rect); SDL_RenderTexture(rend, bubbles[bubbleId], nullptr, &fr); }
    };
};

// Malus bubble structure for attack system
struct MalusBubble {
    int assignedArray;  // Which player's board this malus bubble belongs to
    int bubbleId;       // Bubble color/id
    int cx, cy;         // Grid position where it will stick
    int stickY;         // Final Y grid position after sticking
    float posX, posY;   // Current falling position
    SDL_Point pos;      // Integer position for rendering
    bool shouldStick = false;  // Flag to trigger sticking
    bool shouldClear = false;  // Flag to delete the bubble

    void Render(SDL_Renderer *rend, SDL_Texture **bubbles, bool useMini) {
        SDL_Rect rect;
        rect.x = pos.x;
        rect.y = pos.y;
        // Use appropriate size based on whether this is for a mini player
        rect.w = rect.h = useMini ? 16 : 32;
        { SDL_FRect fr = ToFRect(rect); SDL_RenderTexture(rend, bubbles[bubbleId], nullptr, &fr); }
    }
};

// Free-flying bubbles (launched, falling, exploding) and pending malus
// bubbles, shared across the bubblegame_*.cpp translation units.
extern std::vector<SingleBubble> singleBubbles;
extern std::vector<MalusBubble> malusBubbles;

// Lowest occupied row in a column, or -1 when the column holds nothing.
//
// Malus bubbles rise from below and park one row under whatever they meet, so
// this is the scan both halves of that journey need: ProcessMalusQueue picks a
// column and a provisional landing row from it, and the stick handler repeats
// the scan many frames later because the board can change while the bubble is
// still rising. The two used to keep their own copies of the loop, seeded with
// 0 rather than -1, which silently conflated "the column's lowest bubble is the
// ceiling row" with "the column is empty" and parked a malus at row 1 with
// nothing above it. Detached grid bubbles are only ever cleaned up by
// CheckAirBubbles, which CheckPossibleDestroy runs only after a pop, so one
// landing in a dead column simply hung in mid-air until the player happened to
// pop something else. Returning -1 for an empty column makes the shared
// `row + 1` land it on the ceiling row instead, which is attached by
// definition.
inline int TopOccupiedRowInColumn(const BubbleArray &bArray, int cx) {
    int topRow = -1;
    for (int row = 0; row < static_cast<int>(bArray.bubbleMap.size()); ++row) {
        if (cx < static_cast<int>(bArray.bubbleMap[row].size()) &&
            bArray.bubbleMap[row][cx].bubbleId != -1 && row > topRow) {
            topRow = row;
        }
    }
    return topRow;
}

// Defined in bubblegame_shooter.cpp. Resolves the grid cell a launched bubble
// comes to rest in; the bot AI needs the same answer the real shot would get.
void GetClosestFreeCell(SingleBubble &sBubble, BubbleArray &bArray, int *row, int *col,
                        int anchorRow, int anchorCol, bool isMini);

// oddswap mirrors Perl's $pdata{$player}{oddswap}:
//   0 = standard (row 0 has 8 cells, no hex offset)
//   1 = flipped  (row 0 has 7 cells, 16px hex offset)
// Original: next_positions() uses even($b->{cy}+$pdata{$player}{oddswap})
// to select which offset direction to use for rows above/below.
inline std::vector<std::pair<int,int>> GridNeighborOffsets(int row, int oddswap = 0) {
    if ((row + oddswap) % 2 == 0)
        return {{-1,-1}, {-1,0}, {0,-1}, {0,1}, {1,-1}, {1,0}};
    else
        return {{-1,0}, {-1,1}, {0,-1}, {0,1}, {1,0}, {1,1}};
}

// Display name for player `idx` in stats/summary output (bubblegame_render.cpp).
std::string StatsPlayerName(const BubbleArray &arr, int idx, bool networkGame);

// Screen position for player `playerIdx`'s name/win-count label
// (bubblegame_render.cpp). `parkedSlot` is that player's BubbleArray field,
// only consulted for playerCount outside 3-5 (royale).
SDL_Point PlayerSlotPosition(int playerCount, int playerIdx, int parkedSlot);

// Clears all shining/prelight flags on a board (bubblegame_board.cpp).
void ResetPrelight(BubbleArray &bArray);

#endif // BUBBLEGAME_INTERNAL_H
