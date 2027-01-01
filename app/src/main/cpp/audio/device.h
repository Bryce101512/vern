// Connects the mixer and microphone to the headset's hardware (Android AAudio).
#pragma once

#include <atomic>

#include "mixer.h"
#include "voice_chat.h"

struct AAudioStreamStruct;

namespace vern {

class AudioDevice {
public:
    AudioDevice(Mixer* mixer, Microphone* microphone) : mixer_(mixer), microphone_(microphone) {}
    ~AudioDevice() { stop(); }

    void startSpeakers();
    void startMicrophone();  // only after the player has allowed it
    void stop();             // both, for when the headset is taken off
    void poll();             // reopens a stream after e.g. headphones are plugged in

private:
    AAudioStreamStruct* speakers_ = nullptr;
    AAudioStreamStruct* mic_ = nullptr;
    Mixer* mixer_;
    Microphone* microphone_;
    std::atomic<bool> speakersLost_{false}, micLost_{false};
    friend struct AudioCallbacks;
};

}  // namespace vern
