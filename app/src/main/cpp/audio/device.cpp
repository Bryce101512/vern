#include "device.h"

#include <aaudio/AAudio.h>

#include "../core/log.h"

namespace vern {

struct AudioCallbacks {
    static aaudio_data_callback_result_t speakers(AAudioStream*, void* user, void* data, int32_t frames) {
        static_cast<AudioDevice*>(user)->mixer_->render(static_cast<float*>(data), frames);
        return AAUDIO_CALLBACK_RESULT_CONTINUE;
    }
    static aaudio_data_callback_result_t mic(AAudioStream*, void* user, void* data, int32_t frames) {
        static_cast<AudioDevice*>(user)->microphone_->samples.push(static_cast<const float*>(data), size_t(frames));
        return AAUDIO_CALLBACK_RESULT_CONTINUE;
    }
    // A stream cannot be closed from here, so only leave a note for poll().
    static void speakersError(AAudioStream*, void* user, aaudio_result_t) { static_cast<AudioDevice*>(user)->speakersLost_ = true; }
    static void micError(AAudioStream*, void* user, aaudio_result_t) { static_cast<AudioDevice*>(user)->micLost_ = true; }
};

namespace {

AAudioStream* openStream(AAudioStreamBuilder* builder, const char* what) {
    AAudioStream* stream = nullptr;
    aaudio_result_t r = AAudioStreamBuilder_openStream(builder, &stream);
    AAudioStreamBuilder_delete(builder);
    if (r == AAUDIO_OK) r = AAudioStream_requestStart(stream);
    if (r != AAUDIO_OK) {
        VLOGE("Could not start the %s: %s", what, AAudio_convertResultToText(r));
        if (stream) AAudioStream_close(stream);
        return nullptr;
    }
    VLOGI("%s running at %d Hz, %d channels", what, AAudioStream_getSampleRate(stream), AAudioStream_getChannelCount(stream));
    return stream;
}

void closeStream(AAudioStream** stream) {
    if (!*stream) return;
    AAudioStream_requestStop(*stream);
    AAudioStream_close(*stream);
    *stream = nullptr;
}

}  // namespace

void AudioDevice::startSpeakers() {
    if (speakers_) return;
    speakersLost_ = false;
    AAudioStreamBuilder* b = nullptr;
    if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return;
    AAudioStreamBuilder_setDirection(b, AAUDIO_DIRECTION_OUTPUT);
    AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_FLOAT);
    AAudioStreamBuilder_setSampleRate(b, kSampleRate);
    AAudioStreamBuilder_setChannelCount(b, 2);
    AAudioStreamBuilder_setPerformanceMode(b, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    AAudioStreamBuilder_setUsage(b, AAUDIO_USAGE_GAME);
    AAudioStreamBuilder_setDataCallback(b, AudioCallbacks::speakers, this);
    AAudioStreamBuilder_setErrorCallback(b, AudioCallbacks::speakersError, this);
    speakers_ = openStream(b, "Speakers");
    if (speakers_) AAudioStream_setBufferSizeInFrames(speakers_, AAudioStream_getFramesPerBurst(speakers_) * 2);
}

void AudioDevice::startMicrophone() {
    if (mic_) return;
    micLost_ = false;
    AAudioStreamBuilder* b = nullptr;
    if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return;
    AAudioStreamBuilder_setDirection(b, AAUDIO_DIRECTION_INPUT);
    AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_FLOAT);
    AAudioStreamBuilder_setSampleRate(b, kSampleRate);
    AAudioStreamBuilder_setChannelCount(b, 1);
    // This preset switches on the headset's own echo and noise removal.
    AAudioStreamBuilder_setInputPreset(b, AAUDIO_INPUT_PRESET_VOICE_COMMUNICATION);
    AAudioStreamBuilder_setDataCallback(b, AudioCallbacks::mic, this);
    AAudioStreamBuilder_setErrorCallback(b, AudioCallbacks::micError, this);
    mic_ = openStream(b, "Microphone");
    microphone_->working = mic_ != nullptr;
}

void AudioDevice::stop() {
    closeStream(&speakers_);
    closeStream(&mic_);
    microphone_->working = false;
}

void AudioDevice::poll() {
    if (speakersLost_.exchange(false)) {
        closeStream(&speakers_);
        startSpeakers();
    }
    if (micLost_.exchange(false)) {
        closeStream(&mic_);
        startMicrophone();
    }
}

}  // namespace vern
