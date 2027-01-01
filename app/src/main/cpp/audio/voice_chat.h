// Microphone in, compressed speech out, and the reverse for everyone else.
#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <vector>

#include "mixer.h"
#include "ring.h"

struct OpusEncoder;
struct OpusDecoder;

namespace vern {

// Filled by the audio device. `working` is false until you allow the microphone.
struct Microphone {
    Ring<float> samples{32768};  // mono, 48 kHz
    std::atomic<bool> working{false};
};

enum class MicState { Unavailable, Muted, Quiet, Talking };

class VoiceChat {
public:
    VoiceChat(Mixer* mixer, Microphone* microphone);
    ~VoiceChat();

    void toggleMute();
    MicState mic() const;

    // Reads the microphone and calls `send` with each 20 ms packet of speech.
    // Nothing is sent while muted, silent, or when nobody is there to hear it.
    using Send = std::function<void(const std::vector<uint8_t>&)>;
    void capture(bool someoneListening, const Send& send);

    void hear(int speaker, const std::vector<uint8_t>& packet);
    bool isTalking(int speaker) const { return speaker >= 0 && speaker < kMaxSpeakers && heard_[speaker].recent > 0; }
    void update(float dt);

private:
    struct Heard {
        OpusDecoder* decoder = nullptr;
        float recent = 0;   // seconds left of "is talking"
        float level = 0.05f;
    };
    Mixer* mixer_;
    Microphone* microphone_;
    OpusEncoder* encoder_ = nullptr;
    Heard heard_[kMaxSpeakers];
    bool muted_ = false;
    float noise_ = 0.003f;      // how loud the room is when nobody speaks
    int hold_ = 0;              // packets to keep sending after speech stops
    float highIn_ = 0, highOut_ = 0;
    std::vector<float> before_; // the previous 20 ms, so the first consonant is not cut off
};

}  // namespace vern
