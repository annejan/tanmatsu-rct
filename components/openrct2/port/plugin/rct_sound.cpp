// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-only
//
// The engine's sound calls (audio/AudioMixer.h), in place of upstream's
// audio/AudioMixer.cpp and the SDL mixer of openrct2-ui/audio. The mixer
// itself is in the app (port/app/rct_mixer.c); a channel is a number there,
// which the engine keeps as its "void*". The rules for volume, pan and rate
// are upstream's (openrct2-ui/audio/AudioChannel.cpp and AudioMixer.cpp).

#include "rct_host.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <openrct2/Context.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/audio/AudioMixer.h>
#include <openrct2/audio/audio.h>
#include <openrct2/config/Config.h>
#include <openrct2/core/IStream.hpp>
#include <openrct2/object/Object.h>
#include <openrct2/ui/UiContext.h>
#include <openrct2/ui/WindowManager.h>
#include <string_view>
#include <string>

using namespace OpenRCT2;
using namespace OpenRCT2::Audio;

namespace
{
    void* toChannel(uint32_t handle)
    {
        return reinterpret_cast<void*>(static_cast<uintptr_t>(handle));
    }

    uint32_t toHandle(void* channel)
    {
        return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(channel));
    }

    void setPan(uint32_t handle, float pan)
    {
        pan = std::clamp(pan, 0.0f, 1.0f);
        const float decibels = std::abs(pan - 0.5f) * 2.0f * 100.0f;
        const int quiet = static_cast<int>(32768.0f / std::pow(10.0f, decibels / 20.0f));
        rct_host_snd_pan(handle, pan <= 0.5f ? 32768 : quiet, pan <= 0.5f ? quiet : 32768);
    }

    void setRate(uint32_t handle, double rate)
    {
        rct_host_snd_rate(handle, static_cast<uint32_t>(std::max(0.001, rate) * 65536.0));
    }

    void* playFile(const char* path, int32_t loop)
    {
        if (path == nullptr || path[0] == 0)
            return nullptr;
        return toChannel(rct_host_snd_file(path, loop));
    }
} // namespace

// Once a picture: the volumes of the options window, as upstream's mixer
// reads them for every block.
// The game plays without its music files (443 MB with RollerCoaster Tycoon
// 2). The first time a park asks for one that is not on the card, the
// player reads why the rides are silent; a file on the card remembers that.
static void TellMissingMusic()
{
    static bool told;
    if (told || gScreenFlags != SCREEN_FLAGS_PLAYING || rct_host_snd_missing() == 0)
        return;
    told = true;
    static const char* const marker = "/sd/rct/user/no-music.txt";
    if (FILE* f = fopen(marker, "r"))
    {
        fclose(f);
        return;
    }
    if (FILE* f = fopen(marker, "w"))
    {
        fputs("The message about missing music files was shown once. Remove this file to see it again.\n", f);
        fclose(f);
    }
    rct_host_log("Sound: music files are missing, the player is told once");
    OpenRCT2::GetContext()->GetUiContext()->GetWindowManager()->ShowError(
        std::string_view("No ride music on the SD card"),
        std::string_view("The game plays without it. For music copy Data/css*.dat (see the README)."));
}

void RctSoundFrame()
{
    TellMissingMusic();
    static int lastSound = -1, lastMusic = -1, lastMaster = -1, lastTitle = -1;
    const int master = gConfigSound.master_sound_enabled ? gConfigSound.master_volume : 0;
    const int title = (gScreenFlags & SCREEN_FLAGS_TITLE_DEMO) != 0;
    if (master == lastMaster && gConfigSound.sound_volume == lastSound && gConfigSound.ride_music_volume == lastMusic
        && title == lastTitle)
        return;
    lastMaster = master;
    lastSound = gConfigSound.sound_volume;
    lastMusic = gConfigSound.ride_music_volume;
    lastTitle = title;
    const float all = static_cast<float>(master) / 100.0f;
    float sound = all * std::pow(static_cast<float>(lastSound) / 100.0f, 10.0f / 6.0f);
    const float music = all * std::pow(static_cast<float>(lastMusic) / 100.0f, 10.0f / 6.0f);
    if (title)
        sound = std::min(sound, 0.75f);
    rct_host_snd_gains(static_cast<int>(sound * 32768.0f), static_cast<int>(music * 32768.0f));
}

// The path of a music object's track: ObjectAsset keeps it to itself. Music
// comes from the game's folder, never from a zip file.
std::string RctAssetPath(const ObjectAsset& asset)
{
    struct Twin
    {
        std::string zipPath;
        std::string path;
    };
    static_assert(sizeof(Twin) == sizeof(ObjectAsset), "ObjectAsset changed");
    const auto& twin = reinterpret_cast<const Twin&>(asset);
    return twin.zipPath.empty() ? twin.path : std::string();
}

uint64_t RctAssetSoundLength(const ObjectAsset& asset)
{
    const std::string path = RctAssetPath(asset);
    return path.empty() ? 0 : rct_host_snd_length(path.c_str());
}

void Mixer_Init(const char* device)
{
}

void* Mixer_Play_Effect(SoundId id, int32_t loop, int32_t volume, float pan, double rate, int32_t deleteondone)
{
    if (!gConfigSound.sound_enabled || static_cast<uint32_t>(id) >= RCT2SoundCount)
        return nullptr;
    const uint32_t handle = rct_host_snd_effect(static_cast<int>(id), loop, deleteondone);
    if (handle == 0)
        return nullptr;
    rct_host_snd_volume(handle, volume);
    setPan(handle, pan);
    setRate(handle, rate);
    return toChannel(handle);
}

void Mixer_Stop_Channel(void* channel)
{
    rct_host_snd_stop(toHandle(channel));
}

void Mixer_Channel_Volume(void* channel, int32_t volume)
{
    rct_host_snd_volume(toHandle(channel), volume);
}

void Mixer_Channel_Pan(void* channel, float pan)
{
    setPan(toHandle(channel), pan);
}

void Mixer_Channel_Rate(void* channel, double rate)
{
    setRate(toHandle(channel), rate);
}

int32_t Mixer_Channel_IsPlaying(void* channel)
{
    return rct_host_snd_playing(toHandle(channel));
}

uint64_t Mixer_Channel_GetOffset(void* channel)
{
    return rct_host_snd_offset(toHandle(channel));
}

int32_t Mixer_Channel_SetOffset(void* channel, uint64_t offset)
{
    return rct_host_snd_seek(toHandle(channel), offset);
}

void Mixer_Channel_SetGroup(void* channel, MixerGroup group)
{
    rct_host_snd_group(toHandle(channel), static_cast<int>(group));
}

void* Mixer_Play_Music(int32_t pathId, int32_t loop, int32_t streaming)
{
    // Upstream reads a file that is not "streaming" whole into memory and
    // plays it without end (the noise of the crowd). Here every file plays
    // from the card.
    return playFile(context_get_path_legacy(pathId), streaming ? loop : MIXER_LOOP_INFINITE);
}

void* Mixer_Play_Music(const char* path, int32_t loop)
{
    return playFile(path, loop);
}

void* Mixer_Play_Music(std::unique_ptr<IStream> stream, int32_t loop)
{
    // Not used: ride/RideAudio.cpp gives the path (patch_engine.py).
    return nullptr;
}

void Mixer_SetVolume(float volume)
{
}

int32_t DStoMixerVolume(int32_t volume)
{
    return static_cast<int32_t>(MIXER_VOLUME_MAX * (std::pow(10.0f, static_cast<float>(volume) / 2000)));
}

float DStoMixerPan(int32_t pan)
{
    return ((static_cast<float>(pan) + -DSBPAN_LEFT) / DSBPAN_RIGHT) / 2;
}

double DStoMixerRate(int32_t frequency)
{
    return static_cast<double>(frequency) / 22050;
}
