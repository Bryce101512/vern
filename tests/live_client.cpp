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
    for (int i = 0; i < count; ++i) {
        links.push_back(std::make_unique<NetClient>([&] { return plain ? makePlainStream() : makeTlsStream(vm); }, argv[1], std::atoi(argv[2])));
        links[size_t(i)]->setActive(true);
        games.push_back(std::make_unique<Game>());
        games[size_t(i)]->start(scene, links[size_t(i)].get(), unsigned(i + 1));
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
            in.moveY = 0.45f;
            in.hands[0] = {true, {{-0.25f, 1.1f, -0.25f}, {}}, 0.2f, 0};
            in.hands[1] = {true, {{0.35f, 1.65f, -0.25f + 0.15f * std::sin(t * 7)}, {}}, 0, 0};
            for (int h = 0; h < 2; ++h) in.hands[h].pose.position = rotate(yawRotation(a), in.hands[h].pose.position);
            games[size_t(i)]->update(in, 1.0f / 90);
            all &= games[size_t(i)]->online().joined();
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
    games.clear();
    links.clear();
    return share > 0.8f ? 0 : 1;
}
