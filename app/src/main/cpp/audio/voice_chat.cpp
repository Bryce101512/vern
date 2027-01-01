#include "voice_chat.h"

#include <opus.h>

#include <algorithm>
#include <cmath>

#include "../core/log.h"

namespace vern {
namespace {

constexpr int kFrame = kSampleRate / 50;  // 20 ms
constexpr int kBitsPerSecond = 24000;
constexpr int kMaxPacket = 400;

float loudness(const float* x, int n) {
    float sum = 0;
    for (int i = 0; i < n; ++i) sum += x[i] * x[i];
    return std::sqrt(sum / float(n));
}

}  // namespace

VoiceChat::VoiceChat(Mixer* mixer, Microphone* microphone) : mixer_(mixer), microphone_(microphone), before_(kFrame) {
    int error = 0;
    encoder_ = opus_encoder_create(kSampleRate, 1, OPUS_APPLICATION_VOIP, &error);
    if (error != OPUS_OK) { VLOGE("Voice encoder failed: %d", error); encoder_ = nullptr; return; }
    opus_encoder_ctl(encoder_, OPUS_SET_BITRATE(kBitsPerSecond));
    opus_encoder_ctl(encoder_, OPUS_SET_COMPLEXITY(4));
    opus_encoder_ctl(encoder_, OPUS_SET_SIGNAL(OPUS_SIGNAL_VOICE));
}

VoiceChat::~VoiceChat() {
    if (encoder_) opus_encoder_destroy(encoder_);
    for (Heard& h : heard_) if (h.decoder) opus_decoder_destroy(h.decoder);
}

void VoiceChat::toggleMute() {
    muted_ = !muted_;
    PlayOptions o;
    o.inHead = true;
    mixer_->play(muted_ ? Sound::MicOff : Sound::MicOn, o);
}

MicState VoiceChat::mic() const {
    if (!microphone_->working) return MicState::Unavailable;
    if (muted_) return MicState::Muted;
    return hold_ > 0 ? MicState::Talking : MicState::Quiet;
}

void VoiceChat::capture(bool someoneListening, const Send& send) {
    // After a hitch, drop old sound instead of talking in the past.
    if (microphone_->samples.size() > size_t(kFrame * 10)) microphone_->samples.skip(microphone_->samples.size() - size_t(kFrame * 3));
    bool someoneTalking = false;
    for (const Heard& h : heard_) someoneTalking |= h.recent > 0;
    while (microphone_->samples.size() >= size_t(kFrame)) {
        float in[kFrame];
        microphone_->samples.pop(in, kFrame);
        if (muted_ || !encoder_) { hold_ = 0; continue; }
        for (float& x : in) {  // remove rumble and any constant offset
            highOut_ = 0.988f * (highOut_ + x - highIn_);
            highIn_ = x;
            x = highOut_;
        }
        const float level = loudness(in, kFrame);
        // Learn the room: drop to quieter moments quickly, rise slowly.
        noise_ += (level - noise_) * (level < noise_ ? 0.10f : 0.002f);
        noise_ = clampf(noise_, 0.0004f, 0.03f);
        // While others talk, ask for more, so their voice from our speakers is not sent back.
        const float needed = std::max(noise_ * 3.2f, 0.0035f) * (someoneTalking ? 2.2f : 1.0f);
        const bool speech = level > needed;
        const bool starting = speech && hold_ == 0;
        if (speech) hold_ = 22;  // 0.45 s, bridges the gaps between words
        else if (hold_ > 0) --hold_;

        if (hold_ > 0 && someoneListening) {
            const auto encode = [&](const float* x) {
                std::vector<uint8_t> packet(kMaxPacket);
                const int n = opus_encode_float(encoder_, x, kFrame, packet.data(), kMaxPacket);
                if (n <= 1) return;
                packet.resize(size_t(n));
                send(packet);
            };
            if (starting) encode(before_.data());
            encode(in);
        }
        std::copy(in, in + kFrame, before_.begin());
    }
}

void VoiceChat::hear(int speaker, const std::vector<uint8_t>& packet) {
    if (speaker < 0 || speaker >= kMaxSpeakers || packet.empty() || packet.size() > kMaxPacket) return;
    Heard& h = heard_[speaker];
    if (!h.decoder) {
        int error = 0;
        h.decoder = opus_decoder_create(kSampleRate, 1, &error);
        if (error != OPUS_OK) { h.decoder = nullptr; return; }
    }
    float pcm[kFrame * 6];
    const int n = opus_decode_float(h.decoder, packet.data(), opus_int32(packet.size()), pcm, kFrame * 6, 0);
    if (n <= 0) return;
    // Bring quiet and loud talkers to a similar level.
    const float level = loudness(pcm, n);
    if (level > 0.004f) h.level += (level - h.level) * 0.06f;
    const float gain = clampf(0.13f / std::max(h.level, 0.01f), 0.5f, 6.0f);
    for (int i = 0; i < n; ++i) pcm[i] = std::tanh(pcm[i] * gain);
    mixer_->pushSpeech(speaker, pcm, n);
    h.recent = 0.25f;
}

void VoiceChat::update(float dt) {
    for (Heard& h : heard_) h.recent = std::max(0.0f, h.recent - dt);
}

}  // namespace vern
