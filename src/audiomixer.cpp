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

#include "audiomixer.h"
#include "platform.h"

const struct MusicFile
{
    const char *id;
    const char *file;
} musicFiles[3] = {
    { "intro", "/snd/introzik.ogg" },
    { "main1p", "/snd/frozen-mainzik-1p.ogg" },
    { "main2p", "/snd/frozen-mainzik-2p.ogg" },
};

AudioMixer *AudioMixer::ptrInstance = NULL;

#ifdef FROZEN_BUBBLE_TEST_ACCESS
int AudioMixer::testSfxPlayCount = 0;
#endif

AudioMixer *AudioMixer::Instance()
{
    if(ptrInstance == NULL)
        ptrInstance = new AudioMixer();
    return ptrInstance;
}

AudioMixer::AudioMixer()
{
    gameSettings = GameSettings::Instance();

    if (!MIX_Init()) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "MIX_Init failed: %s", SDL_GetError());
        mixerEnabled = false;
        return;
    }

    int freq = gameSettings->useClassicAudio() ? 22050 : 44100;
    SDL_AudioSpec spec = {SDL_AUDIO_S16, 2, freq};

    mixer = MIX_CreateMixerDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec);
    if (!mixer) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Could not open audio mixer! Music will be disabled. (%s)", SDL_GetError());
        mixerEnabled = false;
        return;
    }

    musicTrack = MIX_CreateTrack(mixer);
}

MIX_Audio* AudioMixer::GetSFX(const char *sfx){
    std::string key(sfx);
    auto it = sfxFiles.find(key);
    if(it == sfxFiles.end() || it->second == nullptr) {
        char rel[128];
        snprintf(rel, sizeof(rel), "/snd/%s.ogg", sfx);
        MIX_Audio* audio = MIX_LoadAudio(mixer, ASSET(rel).c_str(), true);
        if (!audio) {
            fprintf(stderr, "Warning: failed to load sound /snd/%s.ogg\n", sfx);
            /* Don't cache nullptr — retry on next call in case the asset
             * becomes available (e.g. after a data-dir change or a re-extract). */
            if (it != sfxFiles.end())
                sfxFiles.erase(it);
            return nullptr;
        }
        sfxFiles[key] = audio;
        return audio;
    }

    return it->second;
}

AudioMixer::~AudioMixer(){
}

void AudioMixer::Dispose(){
    // Clean up SFX tracks
    for (MIX_Track* t : sfxTracks) {
        MIX_StopTrack(t, 0);
        MIX_DestroyTrack(t);
    }
    sfxTracks.clear();

    // Clean up cached SFX audio
    for (auto& pair : sfxFiles) {
        if (pair.second) MIX_DestroyAudio(pair.second);
    }
    sfxFiles.clear();

    // Clean up music
    if (musicTrack) {
        MIX_StopTrack(musicTrack, 0);
        MIX_DestroyTrack(musicTrack);
        musicTrack = nullptr;
    }
    if (curMusicAudio) {
        MIX_DestroyAudio(curMusicAudio);
        curMusicAudio = nullptr;
    }

    if (mixer) {
        MIX_DestroyMixer(mixer);
        mixer = nullptr;
    }

    MIX_Quit();
    // Destroying by hand ran the destructor but left the allocation behind.
    // delete does both, matching NetworkClient::Dispose().
    ptrInstance = nullptr;
    delete this;
}

void AudioMixer::PlayMusic(const char *track)
{
    if (track) requestedMusic = track;
    if(mixerEnabled == false || !gameSettings->canPlayMusic() || haltedMixer == true) return;

    // Stop current music
    if (musicTrack) {
        MIX_StopTrack(musicTrack, 0);
    }

    // Free previous music audio
    if (curMusicAudio) {
        MIX_DestroyAudio(curMusicAudio);
        curMusicAudio = nullptr;
    }

    if (!track) return;

    std::string path;
    for (const MusicFile &musFile: musicFiles)
    {
        if (0 == strcmp(track, musFile.id))
        {
            path = ASSET(musFile.file);
            break;
        }
    }

    // predecode=true so the audio is fully in memory and seekable -- an
    // infinite loop silently stops at the loop point instead of looping if
    // the input isn't seekable, and the streamed (non-predecoded) OGG decode
    // path isn't.
    curMusicAudio = MIX_LoadAudio(mixer, path.c_str(), true);
    if (!curMusicAudio)
        fprintf(stderr, "Warning: failed to load music %s\n", path.c_str());
    if(curMusicAudio && musicTrack) {
        MIX_SetTrackAudio(musicTrack, curMusicAudio);
        // The loop count has to be requested via MIX_PlayTrack's properties,
        // not a MIX_SetTrackLoops call beforehand -- MIX_PlayTrack(track, 0)
        // (re)starts the track with *default* parameters, which silently
        // resets the loop count back to 0 (no loop), undoing SetTrackLoops.
        // Together with predecode=true above, this is what actually made
        // music loop instead of stopping after one play-through.
        SDL_PropertiesID opts = SDL_CreateProperties();
        SDL_SetNumberProperty(opts, MIX_PROP_PLAY_LOOPS_NUMBER, -1);
        MIX_PlayTrack(musicTrack, opts);
        SDL_DestroyProperties(opts);
        MIX_SetTrackGain(musicTrack, gameSettings->musicVolume() / 10.0f);
    }
}

void AudioMixer::PlaySFX(const char *sfx, float pitchRatio, float pan)
{
    if(mixerEnabled == false || gameSettings->canPlaySFX() == false || haltedMixer == true) return;

    MIX_Audio* audio = GetSFX(sfx);
    if (!audio) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Could not load SFX '%s': %s", sfx, SDL_GetError());
        return;
    }

    // Reuse a finished SFX track, or create a new one
    MIX_Track* track = nullptr;
    for (MIX_Track* t : sfxTracks) {
        if (!MIX_TrackPlaying(t)) {
            track = t;
            break;
        }
    }
    if (!track) {
        track = MIX_CreateTrack(mixer);
        if (!track) {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Could not create SFX track: %s", SDL_GetError());
            return;
        }
        sfxTracks.push_back(track);
    }

    if (pitchRatio < 0.5f) pitchRatio = 0.5f;
    if (pitchRatio > 2.0f) pitchRatio = 2.0f;
    if (pan < -1.0f) pan = -1.0f;
    if (pan > 1.0f) pan = 1.0f;

    MIX_SetTrackAudio(track, audio);
    MIX_SetTrackLoops(track, 0);
    MIX_SetTrackGain(track, gameSettings->sfxVolume() / 10.0f);
    MIX_SetTrackFrequencyRatio(track, pitchRatio);
    if (pan == 0.0f) {
        MIX_SetTrackStereo(track, nullptr);
    } else {
        MIX_StereoGains gains;
        gains.left = pan > 0.0f ? (1.0f - pan) : 1.0f;
        gains.right = pan < 0.0f ? (1.0f + pan) : 1.0f;
        MIX_SetTrackStereo(track, &gains);
    }
#ifdef FROZEN_BUBBLE_TEST_ACCESS
    // Past every early-return guard: this sound would actually be audible.
    ++testSfxPlayCount;
#endif
    MIX_PlayTrack(track, 0);
}

void AudioMixer::MusicVolumeChanged() {
    if (musicTrack) MIX_SetTrackGain(musicTrack, gameSettings->musicVolume() / 10.0f);
}

void AudioMixer::StepVolume(bool music, int dir, bool paused) {
    GameSettings* gs = gameSettings;
    const bool on = music ? gs->canPlayMusic() : gs->canPlaySFX();
    const int vol = music ? gs->musicVolume() : gs->sfxVolume();
    if (dir > 0 && !on) {
        if (music) { gs->setMusicEnabled(true); MusicSwitched(true, paused); }
        else gs->setSfxEnabled(true);
    } else if (dir > 0) {
        if (music) gs->setMusicVolume(vol + 1); else gs->setSfxVolume(vol + 1);
    } else if (on && vol <= 1) {
        if (music) { gs->setMusicEnabled(false); MusicSwitched(false, paused); }
        else gs->setSfxEnabled(false);
    } else if (on) {
        if (music) gs->setMusicVolume(vol - 1); else gs->setSfxVolume(vol - 1);
    }
    if (music) MusicVolumeChanged();
    PlaySFX("menu_change");   // at the new effects level, so it can be judged
}

void AudioMixer::PauseMusic(){
    if (!musicTrack) return;
    MIX_PauseTrack(musicTrack);
}

void AudioMixer::ResumeMusic(){
    if (!musicTrack || !gameSettings->canPlayMusic()) return;
    MIX_ResumeTrack(musicTrack);
}

void AudioMixer::MusicSwitched(bool on, bool paused) {
    if (!on) {
        PauseMusic();
        return;
    }
    if (haltedMixer) return;
    if (!curMusicAudio) {
        // Music was off when this track was asked for, so nothing is loaded.
        if (requestedMusic.empty()) return;
        PlayMusic(requestedMusic.c_str());
        if (paused) PauseMusic();
    } else if (!paused) {
        ResumeMusic();
    }
}

void AudioMixer::MuteAll(bool enable){
    if(enable == true) {
        haltedMixer = false;
        // Muting used to stop the music outright, so unmuting had no track to
        // go back to and every caller had to name one -- which restarted it
        // from the beginning, and in-game named "main1p" whatever was actually
        // playing. Pausing means unmuting resumes where it left off.
        ResumeMusic();
    } else {
        PauseMusic();
        for (MIX_Track* t : sfxTracks) MIX_StopTrack(t, 0);
        haltedMixer = true;
    }
}