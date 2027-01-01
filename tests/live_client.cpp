// Joins a real server as one or two walking, waving players, using exactly the
// connection code the headset uses (system TLS through a Java VM).
//   live_client host port seconds players [plain]
#include <jni.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <thread>
#include <vector>

#include "../app/src/main/cpp/game/game.h"
#include "../app/src/main/cpp/net/tls_stream.h"

using namespace vern;

// Lets a test player repeat what it hears, so one person can test voice chat.
// It listens until you pause, waits a moment, then plays it back.
class Parrot final : public Link {
public:
    explicit Parrot(Link* real) : real_(real) {}
    LinkStatus status() const override { return real_->status(); }
    void send(Bytes m) override { real_->send(std::move(m)); }
    bool receive(Bytes* m) override {
        if (!real_->receive(m)) return false;
        VoicePacket v;
        if (decode(*m, &v) && !playing_) {
            if (heard_.size() < 400) heard_.push_back(v.speech);  // eight seconds
            quiet_ = 0;
        }
        return true;
    }
    void tick(float dt) {
        quiet_ += dt;
        if (!playing_ && !heard_.empty() && quiet_ > 1.0f) { playing_ = true; at_ = 0; next_ = 0; }
        if (!playing_) return;
        for (next_ -= dt; next_ <= 0 && at_ < heard_.size(); next_ += 0.02f) { real_->send(encode(VoicePacket{kNobody, heard_[at_++]})); ++repeated; }
        if (at_ < heard_.size()) return;
        done_ += dt;  // stay deaf briefly, or it would repeat its own echo from your microphone
        if (done_ > 1.0f) { heard_.clear(); playing_ = false; done_ = 0; }
    }
    int repeated = 0;

private:
    Link* real_;
    std::vector<Bytes> heard_;
    bool playing_ = false;
    size_t at_ = 0;
    float quiet_ = 0, next_ = 0, done_ = 0;
};

int main(int argc, char** argv) {
    if (argc < 5) { std::printf("usage: live_client host port seconds players [plain]\n"); return 2; }
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    const bool plain = argc > 5 && !std::strcmp(argv[5], "plain");
    const float seconds = float(std::atof(argv[3]));
    const int count = std::atoi(argv[4]);

    JavaVM* vm = nullptr;
    if (!plain) {
        JNIEnv* env = nullptr;
        std::vector<JavaVMOption> options;
        std::string trust = std::getenv("VERN_TRUST") ? std::string("-Djavax.net.ssl.trustStore=") + std::getenv("VERN_TRUST") : "";
        std::string secret = "-Djavax.net.ssl.trustStorePassword=changeit";
        if (!trust.empty()) { options.push_back({trust.data(), nullptr}); options.push_back({secret.data(), nullptr}); }
        JavaVMInitArgs args{JNI_VERSION_1_6, jint(options.size()), options.data(), JNI_FALSE};
        if (JNI_CreateJavaVM(&vm, reinterpret_cast<void**>(&env), &args) != JNI_OK) return 2;
    }
    const SceneMesh scene = buildRavenCityBlock(false);
    std::vector<std::unique_ptr<NetClient>> links;
    std::vector<std::unique_ptr<Game>> games;
    std::vector<std::unique_ptr<Parrot>> parrots;
    // The first player of a pair talks (a buzzing sound), the last one repeats it.
    Microphone microphone;
    Mixer mixer;
    int heardBack = 0;
    float buzzAt = 0;
    for (int i = 0; i < count; ++i) {
        links.push_back(std::make_unique<NetClient>([&] { return plain ? makePlainStream() : makeTlsStream(vm); }, argv[1], std::atoi(argv[2])));
        links[size_t(i)]->setActive(true);
        games.push_back(std::make_unique<Game>());
        parrots.push_back(std::make_unique<Parrot>(links[size_t(i)].get()));
        if (i == 0 && count > 1) { microphone.working = true; games[0]->addSound(&mixer, &microphone); }
        games[size_t(i)]->start(scene, i == count - 1 ? static_cast<Link*>(parrots[size_t(i)].get()) : links[size_t(i)].get(), unsigned(i + 1));
    }
    const auto begin = std::chrono::steady_clock::now();
    const auto elapsed = [&] { return std::chrono::duration<float>(std::chrono::steady_clock::now() - begin).count(); };
    float online = -1;      // when everyone first got in
    int frames = 0, together = 0;
    float t = 0;
    while (t < (online < 0 ? 180.0f : online + seconds)) {  // a sleeping server may need a minute or two
        bool all = true;
        for (int i = 0; i < count; ++i) {
            PlayerInput in;
            const float a = t * 0.5f + float(i) * 2.0f;
            in.head = {{0, 1.65f, 0}, yawRotation(a)};
            in.moveY = count == 1 && std::fmod(t, 40.0f) > 25.0f ? 0.0f : 0.45f;  // stands still now and then
            in.hands[0] = {true, {{-0.25f, 1.1f, -0.25f}, {}}, 0.2f, 0};
            in.hands[1] = {true, {{0.35f, 1.65f, -0.25f + 0.15f * std::sin(t * 7)}, {}}, 0, 0};
            for (int h = 0; h < 2; ++h) in.hands[h].pose.position = rotate(yawRotation(a), in.hands[h].pose.position);
            games[size_t(i)]->update(in, 1.0f / 90);
            all &= games[size_t(i)]->online().joined();
        }
        parrots.back()->tick(1.0f / 90);
        if (count > 1) {  // three seconds of buzzing, seven of silence
            float pcm[534];
            for (float& x : pcm) { buzzAt += 1.0f / 48000; x = std::fmod(t, 10.0f) < 3.0f ? 0.2f * std::sin(6.2831853f * 180 * buzzAt + 2 * std::sin(6.2831853f * 7 * buzzAt)) : 0; }
            microphone.samples.push(pcm, 534);
            float ears[534 * 2];
            mixer.render(ears, 534);
            heardBack += games[0]->hears(games.back()->online().myId());
        }
        if (all && online < 0) { online = t; std::printf("online after %.1f s\n", t); std::fflush(stdout); }
        if (online >= 0) {
            ++frames;
            bool seen = true;
            for (const auto& g : games) seen &= int(g->online().others().size()) >= count - 1;
            together += all && seen;
        }
        std::this_thread::sleep_until(begin + std::chrono::duration<double>((t + 1.0f / 90)));
        t = elapsed();
    }
    if (online < 0) { std::printf("never got online\n"); return 1; }
    const float share = float(together) / float(std::max(frames, 1));
    std::printf("connected and seeing each other %.0f%% of the time\n", double(share * 100));
    std::printf("voice packets repeated: %d\n", parrots.back()->repeated);
    if (count > 1) std::printf("first player heard them for %.1f s\n", double(heardBack) / 90);
    const bool voiceWorks = count < 2 || seconds < 12 || heardBack > 90;
    games.clear();
    parrots.clear();
    links.clear();
    return share > 0.8f && voiceWorks ? 0 : 1;
}
