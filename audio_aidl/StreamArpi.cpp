/*
 * Copyright (C) 2023 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include <limits>
#include <cmath>

#define LOG_TAG "AHAL_StreamArpi"
#include <android-base/logging.h>
#include <audio_utils/clock.h>

#include <Utils.h>
#include <error/expected_utils.h>

#include "alsa/Utils.h"
#include "core-impl/Module.h"
#include "StreamArpi.h"

extern "C" {
#include "alsa_device_profile.h"
}

using aidl::android::hardware::audio::common::SourceMetadata;
using aidl::android::media::audio::common::AudioOffloadInfo;
using android::OK;
using android::status_t;

namespace aidl::android::hardware::audio::core {

StreamArpi::StreamArpi(StreamContext* context, const Metadata& metadata)
    : StreamCommonImpl(context, metadata),
      mFrameSizeBytes(getContext().getFrameSize()),
      mSampleRate(getContext().getSampleRate()),
      mIsAsynchronous(!!getContext().getAsyncCallback()),
      mIsInput(isInput(metadata)),
      mConfig(maybePopulateConfig(getContext(), mIsInput)) {}

// static
std::optional<struct pcm_config> StreamArpi::maybePopulateConfig(const StreamContext& context,
                                                                bool isInput) {
    if (isInput) return std::nullopt;

    struct pcm_config config;
    config.channels = alsa::getChannelCountFromChannelMask(context.getChannelLayout(), false);
    if (config.channels == 0) {
        LOG(ERROR) << __func__ << ": invalid channel=" << context.getChannelLayout().toString();
        return std::nullopt;
    }
    config.format = alsa::aidl2c_AudioFormatDescription_pcm_format(context.getFormat());
    if (config.format == PCM_FORMAT_INVALID) {
        LOG(ERROR) << __func__ << ": invalid format=" << context.getFormat().toString();
        return std::nullopt;
    }
    config.rate = context.getSampleRate();
    if (config.rate == 0) {
        LOG(ERROR) << __func__ << ": invalid sample rate=" << config.rate;
        return std::nullopt;
    }
    return config;
}

::android::status_t StreamArpi::init() {
    return mConfig.has_value() ? ::android::OK : ::android::NO_INIT;
}

::android::status_t StreamArpi::drain(StreamDescriptor::DrainMode) {
    usleep(1000);
    return ::android::OK;
}

::android::status_t StreamArpi::flush() {
    usleep(1000);
    return ::android::OK;
}

::android::status_t StreamArpi::pause() {
    usleep(1000);
    return ::android::OK;
}

::android::status_t StreamArpi::transfer(void* buffer, size_t frameCount, size_t* actualFrameCount,
                                        int32_t* latencyMs) {
    const size_t bytesToTransfer = frameCount * mFrameSizeBytes;
    unsigned maxLatency = 0;
    if (mIsInput) {
        static constexpr float kMicrosPerSecond = MICROS_PER_SECOND;
        static constexpr float kScaleFactor = .8f;
        if (mIsAsynchronous) {
            usleep(500);
        } else {
            const size_t delayUs = static_cast<size_t>(
                    std::roundf(kScaleFactor * frameCount * kMicrosPerSecond / mSampleRate));
            usleep(delayUs);
        }
        uint8_t* byteBuffer = static_cast<uint8_t*>(buffer);
        for (size_t i = 0; i < frameCount * mFrameSizeBytes; ++i) {
            byteBuffer[i] = std::rand() % 255;
        }
        maxLatency = Module::kLatencyMs;
    } else {
        proxy_write(&mAlsaDeviceProxy, buffer, bytesToTransfer);
        maxLatency = proxy_get_latency(&mAlsaDeviceProxy);
    }
    *actualFrameCount = frameCount;
    maxLatency = std::min(maxLatency, static_cast<unsigned>(std::numeric_limits<int32_t>::max()));
    *latencyMs = maxLatency;
    return ::android::OK;
}

::android::status_t StreamArpi::standby() {
    proxy_close(&mAlsaDeviceProxy);
    return ::android::OK;
}

void StreamArpi::shutdown() {
    proxy_close(&mAlsaDeviceProxy);
}

#define PCM_CARD 0
#define PCM_DEVICE 0
#define PERIOD_SIZE  1024
#define PERIOD_COUNT 4

::android::status_t StreamArpi::start() {
    if (mIsInput) {
        usleep(500);
    } else {
        alsa_device_profile profile;
        profile_init(&profile, mIsInput ? PCM_IN : PCM_OUT);
        profile.card = PCM_CARD;
        profile.device = PCM_DEVICE;
        if (!profile_read_device_info(&profile)) {
            LOG(ERROR) << __func__
                       << ": unable to read device info, device";
            return ::android::UNKNOWN_ERROR;
        }

	profile.min_period_size = PERIOD_SIZE;
	profile.default_config.period_count = PERIOD_COUNT;

        // Always ask for alsa configure as required since the configuration should be supported
        // by the connected device. That is guaranteed by `setAudioPortConfig` and
        // `setAudioPatch`.
        if (int err = proxy_prepare(&mAlsaDeviceProxy, &profile,
                                    const_cast<struct pcm_config*>(&mConfig.value()),
                                    true /*is_bit_perfect*/);
            err != 0) {
	    LOG(ERROR) << __func__ << ": fail to prepare for device,"
                       << " error=" << err;
            return ::android::UNKNOWN_ERROR;
        }
        if (int err = proxy_open(&mAlsaDeviceProxy); err != 0) {
            LOG(ERROR) << __func__ << ": failed to open device," 
                       << " error=" << err;
            return ::android::UNKNOWN_ERROR;
        }
    }
    return ::android::OK;
}

StreamOutArpi::StreamOutArpi(StreamContext&& context, const SourceMetadata& sourceMetadata,
                           const std::optional<AudioOffloadInfo>& offloadInfo)
  : StreamOut(std::move(context), offloadInfo), StreamArpi(&mContextInstance, sourceMetadata) {}

}  // namespace aidl::android::hardware::audio::core
