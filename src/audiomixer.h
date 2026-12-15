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

#ifndef AUDIOMIXER_H
#define AUDIOMIXER_H

#include <SDL3/SDL.h>
#include <SDL3_mixer/SDL_mixer.h>
#include <map>
#include <string>
#include <vector>

#include "gamesettings.h"

class AudioMixer final
{
public:
    void PlayMusic(const char *track);
    void PlaySFX(const char *sfx, float pitchRatio = 1.0f, float pan = 0.0f);
    // Split from the old PauseMusic(bool), where passing true *resumed* — the
    // one thing the name promised it would not do.
    void PauseMusic();
    void ResumeMusic();
    void MuteAll(bool enable = false);
    // GameSettings' music switch just changed: off pauses the track, on
    // brings it back -- the one last asked for, if music was off when it was
    // asked for. paused: the game is paused, so leave it for the unpause.
    void MusicSwitched(bool on, bool paused);
    bool IsHalted() { return haltedMixer; };
    // GameSettings' music volume changed: apply it to the playing track.
    void MusicVolumeChanged();
    // One step of the Sound effects / Music volume (settings panel, in-game
    // menu): dir > 0 turns a switched-off sound back on at its old level,
    // then raises it; dir < 0 lowers it and, below 10%, switches it off.
    // paused as for MusicSwitched.
    void StepVolume(bool music, int dir, bool paused);

#ifdef FROZEN_BUBBLE_TEST_ACCESS
    // Test-only counters: how many SFX actually got past every early-return
    // guard (i.e. would be audible). See audiomixer.cpp's PlaySFX().
    static int TestSfxPlayCount() { return testSfxPlayCount; }
    static void TestResetSfxPlayCount() { testSfxPlayCount = 0; }
#endif

    AudioMixer(const AudioMixer& obj) = delete;
    void Dispose();
    static AudioMixer* Instance();
private:
    std::map<std::string, MIX_Audio *> sfxFiles;
    MIX_Audio* GetSFX(const char *);

    AudioMixer();
    ~AudioMixer();
    static AudioMixer* ptrInstance;
    GameSettings* gameSettings;

    bool mixerEnabled = true, haltedMixer = false;
#ifdef FROZEN_BUBBLE_TEST_ACCESS
    static int testSfxPlayCount;
#endif
    MIX_Mixer* mixer = nullptr;
    MIX_Track* musicTrack = nullptr;
    MIX_Audio* curMusicAudio = nullptr;
    std::string requestedMusic;   // the last PlayMusic track, played or not
    std::vector<MIX_Track*> sfxTracks;
};

#endif // AUDIOMIXER_H