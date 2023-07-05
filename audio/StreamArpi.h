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

#pragma once

#include <atomic>
#include <functional>
#include <mutex>
#include <optional>
#include <vector>

#include <aidl/android/media/audio/common/AudioChannelLayout.h>

#include "core-impl/Stream.h"

extern "C" {
#include <tinyalsa/pcm.h>
#include "alsa_device_proxy.h"
}

namespace aidl::android::hardware::audio::core {

class StreamArpi : public StreamCommonImpl {
  public:
    StreamArpi(StreamContext* context, const Metadata& metadata);
    // Methods of 'DriverInterface'.
    ::android::status_t init() override;
    ::android::status_t drain(StreamDescriptor::DrainMode) override;
    ::android::status_t flush() override;
    ::android::status_t pause() override;
    ::android::status_t standby() override;
    ::android::status_t start() override;
    ::android::status_t transfer(void* buffer, size_t frameCount, size_t* actualFrameCount,
                                 int32_t* latencyMs) override;
    void shutdown() override;

  private:
    static std::optional<struct pcm_config> maybePopulateConfig(const StreamContext& context,
                                                                bool isInput);

    mutable std::mutex mLock;

    const size_t mFrameSizeBytes;
    const int mSampleRate;
    const bool mIsAsynchronous;
    const bool mIsInput;
    const std::optional<struct pcm_config> mConfig;
    // All fields below are only used on the worker thread.
    alsa_device_proxy mAlsaDeviceProxy;
};

class StreamOutArpi final : public StreamOut, public StreamArpi {
  public:
    friend class ndk::SharedRefBase;
    StreamOutArpi(StreamContext&& context,
		 const ::aidl::android::hardware::audio::common::SourceMetadata& sourceMetadata,
                 const std::optional<::aidl::android::media::audio::common::AudioOffloadInfo>&
                         offloadInfo);
  private:
      void onClose(StreamDescriptor::State) override { defaultOnClose(); }

};

}  // namespace aidl::android::hardware::audio::core
