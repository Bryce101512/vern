// Listens to the sound engine with numbers instead of ears.
//   test_sound [folder]   also writes .wav files to the folder
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <functional>
#include <string>

#include "../app/src/main/cpp/audio/mixer.h"
#include "../app/src/main/cpp/audio/voice_chat.h"
#include "../app/src/main/cpp/world/surface.h"

using namespace vern;

static int failures = 0;
#define EXPECT(cond) \
    do { if (!(cond)) { std::printf("FAIL line %d: %s\n", __LINE__, #cond); ++failures; } } while (0)

using Audio = std::vector<float>;  // interleaved stereo
static std::string folder;

static void save(const char* name, const Audio& a) {
    if (folder.empty()) return;
    std::ofstream f(folder + "/" + name + ".wav", std::ios::binary);
    const auto u32 = [&](uint32_t v) { f.write(reinterpret_cast<char*>(&v), 4); };
    const auto u16 = [&](uint16_t v) { f.write(reinterpret_cast<char*>(&v), 2); };
    f << "RIFF"; u32(uint32_t(36 + a.size() * 2)); f << "WAVEfmt "; u32(16); u16(1); u16(2); u32(kSampleRate); u32(kSampleRate * 4); u16(4); u16(16);
    f << "data"; u32(uint32_t(a.size() * 2));
    for (float v : a) u16(uint16_t(int16_t(clampf(v, -1, 1) * 32767)));
}
static Audio listen(Mixer& m, float seconds) {
    Audio a(size_t(seconds * kSampleRate) * 2);
    for (size_t i = 0; i < a.size(); i += 384) m.render(a.data() + i, int(std::min<size_t>(192, (a.size() - i) / 2)));
    return a;
}
static float energy(const Audio& a, int ear, float from = 0, float to = 1e9f) {
    double s = 0; size_t n = 0;
    for (size_t i = size_t(from * kSampleRate); i < a.size() / 2 && float(i) < to * kSampleRate; ++i) { const float v = a[i * 2 + size_t(ear)]; s += double(v * v); ++n; }
    return float(std::sqrt(s / double(std::max<size_t>(n, 1))));
}
// Share of sharp, fast-changing sound: a simple measure of brightness.
static float brightness(const Audio& a, int ear) {
    double d = 0, s = 1e-12;
    for (size_t i = 1; i < a.size() / 2; ++i) { const float v = a[i * 2 + size_t(ear)], p = a[i * 2 - 2 + size_t(ear)]; d += double((v - p) * (v - p)); s += double(v * v); }
    return float(std::sqrt(d / s));
}
static size_t onset(const Audio& a, int ear) {
    float peak = 0;
    for (size_t i = 0; i < a.size() / 2; ++i) peak = std::max(peak, std::fabs(a[i * 2 + size_t(ear)]));
    for (size_t i = 0; i < a.size() / 2; ++i) if (std::fabs(a[i * 2 + size_t(ear)]) > peak * 0.25f) return i;
    return 0;
}
static std::unique_ptr<Mixer> stillAir(float enclosure = 0) {
    auto m = std::make_unique<Mixer>();
    Surroundings s;
    s.enclosure = enclosure; s.wind = s.city = 0; s.wallDistance = 9;
    m->setSurroundings(s);
    m->setListener({{0, 1.6f, 0}, {}});
    listen(*m, 3);
    return m;
}
static Audio hit(Mixer& m, Vec3 at, float blocked = 0, Sound s = Sound::HitAmmoBox, float seconds = 0.6f) {
    PlayOptions o; o.position = at; o.blocked = blocked;
    m.play(s, o);
    return listen(m, seconds);
}

static void bank() {
    const auto t0 = std::chrono::steady_clock::now();
    SoundBank b;
    std::printf("  all sounds made in %.0f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    for (int s = 0; s < int(Sound::Count); ++s) {
        EXPECT(b.variants(Sound(s)) > 0);
        for (int v = 0; v < b.variants(Sound(s)); ++v) {
            float peak = 0, mean = 0;
            for (float x : b.get(Sound(s), v)) { peak = std::max(peak, std::fabs(x)); mean += x; EXPECT(std::isfinite(x)); }
            EXPECT(peak > 0.1f && peak < 0.95f && std::fabs(mean / float(b.get(Sound(s), v).size())) < 0.01f);
        }
    }
}
static void direction() {
    auto m = stillAir();
    const Audio right = hit(*m, {3, 1.6f, 0}), left = hit(*m, {-3, 1.6f, 0}), front = hit(*m, {0, 1.6f, -3}), back = hit(*m, {0, 1.6f, 3});
    const float ratio = energy(right, 1) / energy(right, 0);
    const int lag = int(onset(right, 0)) - int(onset(right, 1));
    std::printf("  from the right: right ear %.1fx louder and %.2f ms sooner\n", double(ratio), lag / 48.0);
    EXPECT(ratio > 1.7f && energy(left, 0) / energy(left, 1) > 1.7f);
    EXPECT(lag > 15 && lag < 45);
    EXPECT(std::fabs(energy(front, 0) / energy(front, 1) - 1) < 0.1f);
    EXPECT(brightness(back, 0) < brightness(front, 0) * 0.93f);
    // Turning the head moves the sound.
    m->setListener({{0, 1.6f, 0}, yawRotation(1.5708f)});  // face left: what was ahead is now on the right
    const Audio turned = hit(*m, {0, 1.6f, -3});
    EXPECT(energy(turned, 1) > energy(turned, 0) * 1.7f);
}
static void distanceAndWalls() {
    auto m = stillAir();
    const float near = energy(hit(*m, {0, 1.6f, -2}), 0), far = energy(hit(*m, {0, 1.6f, -20}), 0);
    std::printf("  20 m away is %.0f dB quieter than 2 m\n", double(20 * std::log10(near / far)));
    EXPECT(near / far > 6 && near / far < 14);
    EXPECT(onset(hit(*m, {0, 1.6f, -34.3f}), 0) > size_t(0.09f * kSampleRate));  // sound takes a tenth of a second
    const Audio open = hit(*m, {0, 1.6f, -5}), wall = hit(*m, {0, 1.6f, -5}, 1);
    std::printf("  behind a wall: %.0f%% as loud, %.0f%% as bright\n", double(100 * energy(wall, 0) / energy(open, 0)), double(100 * brightness(wall, 0) / brightness(open, 0)));
    EXPECT(energy(wall, 0) < energy(open, 0) * 0.45f && brightness(wall, 0) < brightness(open, 0) * 0.6f);
}
static void echoes() {
    auto field = stillAir(0), street = stillAir(1);
    const Audio a = hit(*field, {0, 1.6f, -3}, 0, Sound::HitCrate, 1.5f), b = hit(*street, {0, 1.6f, -3}, 0, Sound::HitCrate, 1.5f);
    const float tailA = energy(a, 0, 0.5f, 0.9f), tailB = energy(b, 0, 0.5f, 0.9f);
    std::printf("  half a second later: open field %.1f dB, between buildings %.1f dB\n", 20 * std::log10(double(tailA)), 20 * std::log10(double(tailB)));
    EXPECT(tailB > tailA * 3);
    EXPECT(energy(b, 0, 1.3f) < energy(b, 0, 0.0f, 0.3f) * 0.1f);  // and it dies away
    save("crate_field", a); save("crate_street", b);
}
// The same shot in a field and between buildings.
static void gunEcho() {
    const auto fire = [](float enclosure, float walls, const char* name) {
        auto m = std::make_unique<Mixer>();
        Surroundings s; s.enclosure = enclosure; s.wallDistance = walls; s.wind = s.city = 0;
        m->setSurroundings(s); m->setListener({{0, 1.6f, 0}, {}}); listen(*m, 3);
        PlayOptions o; o.position = {0.1f, 1.4f, -0.6f}; o.gain = 2; o.echo = 2.6f;
        m->play(Sound::ShotRifle, o);
        const Audio a = listen(*m, 3);
        save(name, a);
        return a;
    };
    const Audio field = fire(0, 45, "shot_field"), street = fire(0.55f, 9, "shot_street"), square = fire(0.35f, 24, "shot_square");
    const auto db = [](const Audio& a, float from, float to) { return 20 * std::log10(double(energy(a, 0, from, to)) + 1e-9); };
    for (const auto& [name, a] : {std::pair<const char*, const Audio*>{"field", &field}, {"street", &street}, {"square", &square}})
        std::printf("  a shot in a %-6s: %3.0f dB at once, %3.0f after a quarter of a second, %3.0f after half, %3.0f after one\n", name, db(*a, 0, 0.05f), db(*a, 0.2f, 0.3f), db(*a, 0.45f, 0.55f), db(*a, 0.95f, 1.05f));
    EXPECT(db(street, 0.2f, 0.3f) > db(field, 0.2f, 0.3f) + 5 && db(street, 0.45f, 0.55f) > db(field, 0.45f, 0.55f) + 9);
    EXPECT(db(street, 2.5f, 3) < -60);
}
// An explosion is deep, long and louder than a rifle, and arrives late from far away.
// Close by it leaves you hearing everything as if through a wall for some seconds.
static void explosion() {
    const auto hear = [](Sound sound, float gain, float far, const char* name) {
        auto m = stillAir(0.5f);
        listen(*m, 3);
        PlayOptions o; o.position = {0, 1, -far}; o.gain = gain; o.echo = 3.2f;
        m->play(sound, o);
        const Audio a = listen(*m, 4);
        save(name, a);
        return a;
    };
    const Audio boom = hear(Sound::Blast, 11, 25, "blast_25m"), shot = hear(Sound::ShotRifle, 4, 25, "rifle_25m"), far = hear(Sound::Blast, 15, 340, "blast_340m");
    std::printf("  at 25 m: explosion %.3f, rifle %.3f; brightness %.2f against %.2f; at 340 m it arrives after %.2f s\n", energy(boom, 0, 0, 1), energy(shot, 0, 0, 1), brightness(boom, 0), brightness(shot, 0), float(onset(far, 0)) / kSampleRate);
    EXPECT(energy(boom, 0, 0, 1) > 2 * energy(shot, 0, 0, 1) && brightness(boom, 0) < 0.6f * brightness(shot, 0));
    EXPECT(energy(boom, 0, 1, 2) > 0.004f);  // the rumble rolls on
    EXPECT(std::fabs(float(onset(far, 0)) / kSampleRate - 1.0f) < 0.15f);
    auto m = stillAir();
    const auto click = [&] { PlayOptions o; o.position = {0, 1.5f, -3}; o.gain = 1.5f; m->play(Sound::HitMetal, o); return listen(*m, 0.5f); };
    listen(*m, 2);
    const Audio clear = click();
    m->deafen(0.9f);
    listen(*m, 0.3f);
    const Audio dull = click();
    listen(*m, 11);
    const Audio after = click();
    std::printf("  a knock: %.4f before, %.4f with ringing ears, %.4f twelve seconds later\n", energy(clear, 0, 0, 0.1f), energy(dull, 0, 0, 0.1f), energy(after, 0, 0, 0.1f));
    EXPECT(energy(dull, 0, 0, 0.1f) < 0.5f * energy(clear, 0, 0, 0.1f) && energy(after, 0, 0, 0.1f) > 0.8f * energy(clear, 0, 0, 0.1f));
}
// The tank growls when it works, clatters when it rolls, and is silent when switched off.
static void tankSound() {
    const auto hear = [](float rpm, float load, float tracks, float far, const char* name) {
        auto m = stillAir();
        TankSound t; t.position = {0, 1, -far}; t.rpm = rpm; t.load = load; t.tracks = tracks;
        m->setTank(t);
        listen(*m, 1.5f);
        const Audio a = listen(*m, 2.5f);
        save(name, a);
        for (float v : a) EXPECT(std::isfinite(v) && std::fabs(v) <= 1);
        return energy(a, 0);
    };
    const float idle = hear(0.16f, 0, 0, 4, "tank_idle"), drive = hear(0.75f, 1, 9, 4, "tank_driving"), far = hear(0.75f, 1, 9, 120, "tank_far"), off = hear(0, 0, 0, 4, "tank_off");
    std::printf("  idling %.4f, driving %.4f, 120 m away %.4f, off %.5f\n", idle, drive, far, off);
    EXPECT(idle > 0.008f && drive > 1.5f * idle && drive < 0.35f && far < 0.3f * drive && far > 0.0005f && off < 0.0005f);
}
static void chaos() {
    Mixer m;
    uint32_t r = 5;
    Audio all;
    const auto t0 = std::chrono::steady_clock::now();
    for (int k = 0; k < 100; ++k) {
        for (int i = 0; i < 6; ++i) {
            r = r * 1664525u + 1013904223u;
            PlayOptions o;
            o.position = {float(r >> 8 & 15) - 8, 1, float(r >> 12 & 15) - 8};
            o.gain = 3;
            m.play(Sound((r >> 20) % uint32_t(Sound::Count)), o);
        }
        m.setListener({{0, 1.6f, 0}, yawRotation(float(k) * 0.3f)});
        const Audio a = listen(m, 0.1f);
        all.insert(all.end(), a.begin(), a.end());
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    float peak = 0;
    for (float v : all) { EXPECT(std::isfinite(v)); peak = std::max(peak, std::fabs(v)); }
    std::printf("  600 loud sounds in 10 s: peak %.2f, used %.1f%% of one core here\n", double(peak), ms / 100.0);
    EXPECT(peak <= 1.0f && peak > 0.3f);
}
static void ambience() {
    Mixer m;
    Surroundings s; s.enclosure = 0.7f; s.wind = 0.45f; s.leaves = {6, 5, -3}; s.leavesGain = 1;
    m.setSurroundings(s);
    m.setListener({{0, 1.6f, 0}, {}});
    Audio a = listen(m, 14);
    const double db = 20 * std::log10(double(energy(a, 0, 4)));
    std::printf("  wind and city at %.0f dB\n", db);
    EXPECT(db < -28 && db > -58);
    for (int i = 0; i < 20; ++i) {  // a walk, for the .wav file
        PlayOptions o; o.position = {i & 1 ? 0.12f : -0.12f, 0, -0.2f}; o.gain = 0.4f;
        m.play(i < 7 ? Sound::StepAsphalt : i < 14 ? Sound::StepConcrete : Sound::StepGrass, o);
        const Audio b = listen(m, 0.5f);
        a.insert(a.end(), b.begin(), b.end());
    }
    save("walk", a);
    const float step = energy(hit(m, {0.1f, 0, -0.2f}, 0, Sound::StepAsphalt, 0.15f), 0);
    EXPECT(step > energy(a, 0, 4, 14) * 1.5f);  // footsteps stand out from the wind
}

// Something with the rhythm and pitch of talking.
static std::vector<float> babble(float seconds, float level) {
    std::vector<float> v(size_t(seconds * kSampleRate));
    float phase = 0;
    for (size_t i = 0; i < v.size(); ++i) {
        const float t = float(i) / kSampleRate;
        phase += (120 + 25 * std::sin(t * 5)) / kSampleRate;
        const float syllable = std::max(0.0f, std::sin(t * 22)) * (std::fmod(t, 2.0f) < 1.6f ? 1.0f : 0.0f);
        float x = 0;
        for (int h = 1; h < 24; ++h) x += std::sin(6.2831853f * phase * float(h)) / float(h) * (h > 3 && h < 7 ? 1.8f : 1.0f);
        v[i] = x * syllable * level * 0.4f;
    }
    return v;
}
static void voice() {
    Mixer m;
    m.setSurroundings({0, 20, 0, 0, {}, 0});
    m.setListener({{0, 1.6f, 0}, {}});
    Microphone mic;
    mic.working = true;
    VoiceChat talker(&m, &mic), hearer(&m, &mic);
    std::vector<float> speech = babble(6, 0.2f);
    uint32_t r = 3;
    for (float& x : speech) { r = r * 1664525u + 1013904223u; x += (float(r >> 8) / 16777216.0f - 0.5f) * 0.002f; }  // room noise

    // Packets cross an uneven network: up to 60 ms of jitter.
    std::deque<std::pair<float, std::vector<uint8_t>>> wire;
    size_t packets = 0, bytes = 0;
    float last = 0;
    Audio out;
    m.setSpeaker(1, {2, 1.6f, 0}, 0);
    for (int frame = 0; frame < 90 * 7; ++frame) {
        const float t = float(frame) / 90;
        const size_t from = size_t(t * kSampleRate), n = kSampleRate / 90;
        if (from + n < speech.size()) mic.samples.push(speech.data() + from, n);
        talker.capture(true, [&](const std::vector<uint8_t>& p) {
            r = r * 1664525u + 1013904223u;
            last = std::max(last, t + 0.05f + float(r >> 16) / 65536.0f * 0.06f);
            wire.push_back({last, p});
            ++packets; bytes += p.size();
        });
        while (!wire.empty() && wire.front().first <= t) { hearer.hear(1, wire.front().second); wire.pop_front(); }
        hearer.update(1.0f / 90);
        const Audio a = listen(m, 1.0f / 90);
        out.insert(out.end(), a.begin(), a.end());
    }
    save("voice", out);
    std::printf("  %zu packets, %.1f kbit/s while talking, heard at %.0f dB\n", packets, double(bytes) * 8 / (double(packets) * 0.02) / 1000, 20 * std::log10(double(energy(out, 1, 0.5f, 5.5f))));
    EXPECT(packets > 200 && packets < 310);
    EXPECT(energy(out, 1, 0.5f, 5.5f) > 0.02f && energy(out, 1, 0.5f, 5.5f) > energy(out, 0, 0.5f, 5.5f) * 1.3f);
    // No dropouts inside a phrase: every syllable has to come through.
    int silent = 0;
    for (float t = 0.5f; t < 1.5f; t += 0.285f) silent += energy(out, 1, t, t + 0.285f) < 0.008f;
    EXPECT(silent == 0);

    // A quiet room sends nothing. Neither does mute.
    size_t sent = 0;
    const auto count = [&](const std::vector<uint8_t>&) { ++sent; };
    std::vector<float> hush(kSampleRate / 50);
    for (int i = 0; i < 400; ++i) {
        for (float& x : hush) { r = r * 1664525u + 1013904223u; x = (float(r >> 8) / 16777216.0f - 0.5f) * 0.006f; }
        mic.samples.push(hush.data(), hush.size());
        if (i == 60) sent = 0;
        talker.capture(true, count);
    }
    EXPECT(sent == 0);
    talker.toggleMute();
    EXPECT(talker.mic() == MicState::Muted);
    mic.samples.push(speech.data(), 9600);
    talker.capture(true, count);
    EXPECT(sent == 0);
    talker.toggleMute();
    mic.samples.push(speech.data(), 9600);
    talker.capture(false, count);  // nobody there to hear it
    EXPECT(sent == 0);

    // After a network stall the backlog is dropped, not played late.
    for (int i = 0; i < 60; ++i) m.pushSpeech(2, speech.data() + i * 960, 960);  // 1.2 seconds at once
    m.setSpeaker(2, {0, 1.6f, -1}, 0);
    EXPECT(energy(listen(m, 0.3f), 0) > 0.01f);
    EXPECT(energy(listen(m, 0.5f), 0, 0.2f) < 0.002f);
    // Junk from the network must be harmless.
    for (int i = 0; i < 3000; ++i) {
        std::vector<uint8_t> junk(1 + (r >> 20) % 200);
        for (uint8_t& b : junk) { r = r * 1664525u + 1013904223u; b = uint8_t(r >> 24); }
        hearer.hear(int(r >> 28) - 2, junk);
    }
    for (float v : listen(m, 1)) EXPECT(std::isfinite(v) && std::fabs(v) <= 1);
}
static void radio() {
    Mixer m;
    m.setSurroundings({0, 20, 0, 0, {}, 0});
    m.setListener({{0, 1.6f, 0}, {}});
    const std::vector<float> speech = babble(3, 0.3f);
    const auto at = [&](float metres) {
        m.setSpeaker(0, {metres, 1.6f, 0}, 0);
        Audio out;
        for (int i = 0; i < 100; ++i) { m.pushSpeech(0, speech.data() + i * 960, 960); const Audio a = listen(m, 0.02f); out.insert(out.end(), a.begin(), a.end()); }
        listen(m, 0.5f);
        return out;
    };
    const Audio near = at(3), middle = at(20), far = at(150);
    std::printf("  voice at 3 m %.0f dB, 20 m %.0f dB, 150 m (radio) %.0f dB\n", 20 * std::log10(double(energy(near, 1, 0.5f))), 20 * std::log10(double(energy(middle, 1, 0.5f))), 20 * std::log10(double(energy(far, 1, 0.5f))));
    EXPECT(energy(near, 1, 0.5f) > energy(middle, 1, 0.5f) * 1.5f);
    EXPECT(energy(far, 1, 0.5f) > 0.015f);                                                     // still understandable
    EXPECT(std::fabs(energy(far, 1, 0.5f) / energy(far, 0, 0.5f) - 1) < 0.1f);                  // and in both ears
    save("voice_radio", far);
}
static void surfaces() {
    EXPECT(surfaceAt({0, 0, 0}) == Surface::Asphalt && surfaceAt({6, 0.14f, 0}) == Surface::Concrete);
    EXPECT(surfaceAt({15, 0, -3}) == Surface::Grass && surfaceAt({-9, 12.8f, -16}) == Surface::Concrete && surfaceAt({40, 0, -40}) == Surface::Asphalt);
}

static void engine() {
    const auto run = [](float rpm, float load, float skid, float speed, Vec3 at, const char* name) {
        auto m = stillAir();
        EngineSound e;
        e.position = at; e.rpm = rpm; e.load = load; e.skid = skid; e.speed = speed;
        m->setEngine(e);
        listen(*m, 1);
        const Audio a = listen(*m, 2);
        save(name, a);
        return a;
    };
    const auto both = [](const Audio& a) { return std::hypot(energy(a, 0), energy(a, 1)); };
    // How many times a second the sound repeats, from its strongest echo of itself.
    const auto beat = [](const Audio& a) {
        float best = 0; size_t lagAt = 1;
        for (size_t lag = 200; lag < 2400; ++lag) {
            float sum = 0;
            for (size_t i = 0; i < 24000; ++i) sum += a[i * 2] * a[(i + lag) * 2];
            if (sum > best * 1.05f) { best = sum; lagAt = lag; }
        }
        return float(kSampleRate) / float(lagAt);
    };
    const Vec3 ahead{0, 0.9f, -1.4f};
    const Audio off = run(0, 0, 0, 0, ahead, "engine_off"), idle = run(850, 0, 0, 0, ahead, "engine_idle");
    const Audio pull = run(3000, 1, 0, 12, ahead, "engine_pulling"), far = run(3000, 1, 0, 12, {0, 0.9f, -60}, "engine_far");
    const Audio skid = run(3000, 0, 1, 12, ahead, "skid"), coast = run(3000, 0, 0, 12, ahead, "coasting");
    std::printf("  loudness: off %.4f, idle %.3f, pulling %.3f, 60 m away %.4f; idle beats %.1f a second\n", both(off), both(idle), both(pull), both(far), beat(idle));
    EXPECT(both(off) < 0.002f);
    EXPECT(both(idle) > 0.01f && both(pull) > 1.3f * both(idle) && both(pull) < 0.6f);
    EXPECT(both(far) < 0.25f * both(pull) && both(far) > 0.0005f);
    EXPECT(both(skid) > 1.2f * both(coast));
    // 850 turns a minute is 14.2 a second, two firings each: a multiple of half a turn.
    const float turns = beat(idle) / (850.0f / 120.0f);
    EXPECT(std::fabs(turns - std::round(turns)) < 0.08f);
    float peak = 0;
    for (float v : pull) peak = std::max(peak, std::fabs(v));
    EXPECT(peak < 1.0f);
}

static void rotor() {
    const auto run = [](float speed, float load, float engine, Vec3 at, const char* name) {
        auto m = stillAir();
        RotorSound r;
        r.position = at; r.speed = speed; r.load = load; r.engine = engine;
        m->setRotor(r);
        listen(*m, 3);
        const Audio a = listen(*m, 2);
        save(name, a);
        return a;
    };
    const auto both = [](const Audio& a) { return std::hypot(energy(a, 0), energy(a, 1)); };
    const Vec3 above{-0.4f, 2.66f, 0.6f};
    const Audio off = run(0, 0, 0, above, "rotor_off"), hover = run(1, 1, 1, above, "rotor_hover"), climb = run(1, 1.6f, 1, above, "rotor_climb"), far = run(1, 1, 1, {0, 40, -120}, "rotor_far");
    // Blades go by 25.6 times a second.
    float best = 0; size_t lagAt = 1;
    for (size_t lag = 1200; lag < 3200; ++lag) {
        float sum = 0;
        for (size_t i = 0; i < 48000; ++i) sum += hover[i * 2] * hover[(i + lag) * 2];
        if (sum > best) { best = sum; lagAt = lag; }
    }
    float peak = 0;
    for (const Audio* a : {&hover, &climb}) for (float v : *a) peak = std::max(peak, std::fabs(v));
    std::printf("  from the pilot's seat: hover %.3f, climbing hard %.3f, peak %.2f; 126 m away %.4f; %.1f beats a second\n", both(hover), both(climb), peak, both(far), float(kSampleRate) / float(lagAt));
    EXPECT(both(off) < 0.002f && both(hover) > 0.03f && both(climb) > 1.1f * both(hover) && both(climb) < 0.45f && peak < 1);
    EXPECT(both(far) > 0.0005f && both(far) < 0.3f * both(hover));
    EXPECT(std::fabs(float(kSampleRate) / float(lagAt) - 25.6f) < 0.8f);
}

static void minigun() {
    const auto run = [](Vec3 at, bool talking, bool firing, const char* name) {
        auto m = stillAir();
        MinigunSound g;
        g.position = at; g.spin = 1; g.firing = firing;
        m->setMinigun(g);
        m->setSpeaker(2, {0.8f, 0, 0.3f}, 0);
        float phase = 0;
        Audio a;
        for (int block = 0; block < 300; ++block) {  // three seconds, with a friend humming beside us
            float voice[480];
            for (float& v : voice) { phase += 1000.0f / kSampleRate; v = talking ? std::sin(6.2831853f * phase) * 0.25f : 0; }
            m->pushSpeech(2, voice, 480);
            Audio part(960);
            m->render(part.data(), 480);
            if (block >= 200) a.insert(a.end(), part.begin(), part.end());
        }
        save(name, a);
        return a;
    };
    const auto both = [](const Audio& a) { return std::hypot(energy(a, 0), energy(a, 1)); };
    const auto tone = [](const Audio& a, float hz) {  // how much of one pitch
        double c = 0, s = 0;
        const size_t n = a.size() / 2;
        for (size_t i = 0; i < n; ++i) { const double p = 6.283185307 * hz * double(i) / kSampleRate; c += a[i * 2 + 1] * std::cos(p); s += a[i * 2 + 1] * std::sin(p); }
        return float(std::hypot(c, s) / double(n));
    };
    const Vec3 nose{-0.42f, -1.0f, -1.3f};  // from the pilot's head
    const Audio chat = run(nose, true, false, "minigun_chat"), loud = run(nose, true, true, "minigun_near"), alone = run(nose, false, true, "minigun_alone"), far = run({60, 120, -330}, false, true, "minigun_far");
    const float voice = tone(chat, 1000), left = std::fabs(tone(loud, 1000) - tone(alone, 1000));
    std::printf("  in the cockpit %.2f, 360 m away %.3f; a friend beside you: %.4f without the guns, %.5f under them\n", both(loud), both(far), voice, left);
    EXPECT(both(loud) > 0.35f && left < 0.04f * voice);
    EXPECT(both(far) > 0.03f && both(far) < 0.3f * both(loud));
    float peak = 0;
    for (float v : loud) peak = std::max(peak, std::fabs(v));
    EXPECT(peak <= 1);
    // From far away it is a buzz with hardly anything above 1000 Hz.
    Audio low = far;
    float l = 0;
    double under = 0, total = 0;
    for (size_t i = 0; i < low.size() / 2; ++i) { l += 0.1227f * (far[i * 2] - l); under += double(l) * l; total += double(far[i * 2]) * far[i * 2]; }
    EXPECT(under > 0.6 * total);
}

int main(int argc, char** argv) {
    if (argc > 1) folder = argv[1];
    struct { const char* name; void (*run)(); } tests[] = {
        {"sound bank", bank}, {"direction", direction}, {"distance and walls", distanceAndWalls}, {"echoes", echoes}, {"gunshots echo off buildings", gunEcho},
        {"explosions", explosion}, {"tank engine and tracks", tankSound}, {"many loud sounds", chaos}, {"wind and footsteps", ambience}, {"voice chat", voice}, {"radio", radio}, {"surfaces", surfaces}, {"engine and tyres", engine}, {"rotor", rotor}, {"minigun", minigun}};
    for (const auto& t : tests) {
        const int before = failures;
        t.run();
        std::printf("%s %s\n", failures == before ? "pass" : "FAIL", t.name);
    }
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
