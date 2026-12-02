//
// Created by ssj5v on 17-05-2026.
//

#include "audio_source.h"
#include <algorithm>

#include "core/utils/logger.h"

void MMiniAudioSource::init()
{
    if (engineHandle == nullptr)
    {
        MERROR("MMiniAudioSource:: Trying to initialise audio source without valid engine handle");
        return;
    }

    ma_result result = ma_sound_init_from_data_source(engineHandle, nullptr, MA_SOUND_FLAG_NO_SPATIALIZATION, nullptr, &soundHandle);
    if (result != MA_SUCCESS)
    {
        MERROR("MMiniAudioSource:: Failed to initialise audio source");
        return;
    }

    applyAttenuationModel();
    MLOG("MMiniAudioSource:: Initialized audio source");
    initialized = true;
}

void MMiniAudioSource::applyAttenuationModel()
{
    ma_sound_set_attenuation_model(&soundHandle, ma_attenuation_model_linear);
}

void MMiniAudioSource::tick(const float& deltaTime)
{
    // no tick logic for now.
}

void MMiniAudioSource::cleanup()
{
    if (!initialized)
        return;

    ma_sound_uninit(&soundHandle);
    MLOG("MMiniAudioSource:: Cleaning up audio source");
}

void MMiniAudioSource::setClip(IAudioClip* inClip)
{
    if (!initialized)
    {
        MERROR("MMiniAudioSource:: Trying to set clip without initialized audio source");
        return;
    }

    // Always tear down the current sound before reinitializing,
    // regardless of whether the new clip is null or not.
    ma_sound_stop(&soundHandle);
    ma_sound_uninit(&soundHandle);

    this->clip = inClip;

    if (inClip == nullptr)
    {
        // Reinitialize as a silent/empty source so the handle stays valid.
        ma_sound_init_from_data_source(engineHandle, nullptr,
            MA_SOUND_FLAG_NO_SPATIALIZATION, nullptr, &soundHandle);
        applyAttenuationModel();
        MLOG("MMiniAudioSource:: Successfully reset clip");
        return;
    }

    // The path is an asset path; the engine's resource manager opens it
    // through the asset VFS.
    //   preloaded -> decode fully up front (cached per path by miniaudio)
    //   streaming -> MA_SOUND_FLAG_STREAM: decode incrementally from the
    //                source on a job thread. (Previously 0, which loads the
    //                whole encoded file into memory and decodes on the fly.)
    const auto* assetPath = clip->getFilePath().c_str();
    const ma_uint32 flags = clip->isPreloaded() ? MA_SOUND_FLAG_DECODE : MA_SOUND_FLAG_STREAM;

    const ma_result result = ma_sound_init_from_file(
        engineHandle, assetPath, flags, nullptr, nullptr, &soundHandle);

    if (result != MA_SUCCESS)
    {
        MERROR("MMiniAudioSource:: Failed to set sound clip");
        return;
    }
    applyAttenuationModel();
    MLOG("MMiniAudioSource:: Successfully set clip");
}

void MMiniAudioSource::setLooping(const bool& looping)
{
    if (!initialized)
        return;

    ma_sound_set_looping(&soundHandle, looping);
}

void MMiniAudioSource::setPosition(const SVector3& position)
{
    if (!initialized)
        return;

    ma_sound_set_position(&soundHandle, position.x, position.y, position.z);
}

void MMiniAudioSource::setDirection(const SVector3& direction)
{
    if (!initialized)
        return;

    ma_sound_set_direction(&soundHandle, direction.x, direction.y, direction.z);
}

void MMiniAudioSource::setVelocity(const SVector3& velocity)
{
    if (!initialized)
        return;

    ma_sound_set_velocity(&soundHandle, velocity.x, velocity.y, velocity.z);
}

void MMiniAudioSource::setRollOff(const float& rollOff)
{
    if (!initialized)
        return;

    ma_sound_set_rolloff(&soundHandle, rollOff);
}

void MMiniAudioSource::setMinDist(const float& minDist)
{
    if (!initialized)
        return;
    ma_sound_set_min_distance(&soundHandle, minDist);
}

void MMiniAudioSource::setMaxDist(const float& maxDist)
{
    if (!initialized)
        return;
    ma_sound_set_max_distance(&soundHandle, maxDist);
}

void MMiniAudioSource::setDopplerStrength(const float& strength)
{
    if (!initialized)
        return;

    ma_sound_set_doppler_factor(&soundHandle, std::clamp(strength, 0.0f, 1.0f));
}

void MMiniAudioSource::internal_testClip(SString clipPath)
{
    ma_sound_stop(&soundHandle);
    ma_sound_uninit(&soundHandle);
    ma_result result = ma_sound_init_from_file(
            engineHandle,
            clipPath.c_str(),
            0,
            nullptr,
            nullptr,
            &soundHandle);

    if (result != MA_SUCCESS)
    {
        MERROR("MMiniAudioSource:: Failed to set sound clip");
        return;
    }

    MLOG("MMiniAudioSource:: Successfully set clip");
}


void MMiniAudioSource::setVolume(const float& volume)
{
    if (!initialized)
        return;

    ma_sound_set_volume(&soundHandle, std::clamp(volume, 0.0f, 1.0f));
}

void MMiniAudioSource::setPitch(const float& pitch)
{
    if (!initialized)
        return;
    ma_sound_set_pitch(&soundHandle, pitch);
}

void MMiniAudioSource::setSpatializationEnabled(const bool& enabled)
{
    if (!initialized)
        return;
    ma_sound_set_spatialization_enabled(&soundHandle, enabled);
}

void MMiniAudioSource::play()
{
    if (!initialized)
        return;

    ma_sound_start(&soundHandle);
}

void MMiniAudioSource::stop()
{
    if (!initialized)
        return;

    ma_sound_stop(&soundHandle);
}