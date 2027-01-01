#include "mixer.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vern {
namespace {

constexpr int kBlock = 64;
constexpr float kRate = float(kSampleRate);
constexpr float kSoundSpeed = 343.0f;
constexpr int kVoices = 40;
constexpr float kRadioNear = 24.0f, kRadioFar = 34.0f;  // metres over which speech becomes radio

float coefficient(float hz) { return 1.0f - std::exp(-6.2831853f * std::min(hz, 20000.0f) / kRate); }

struct Random {
    uint32_t s = 0x9e3779b9u;
    float next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return float(int32_t(s)) / 2147483648.0f; }
};

// Places one mono source in the space around the head.
class Placed {
public:
    void reset() { *this = Placed{}; }
    // gain: loudness at one metre. rolloff: how fast it fades (1 is natural).
    void aim(const Pose& head, Vec3 position, float gain, float rolloff, float blocked, float echo = 1) {
        const Vec3 local = rotate(conjugate(head.rotation), position - head.position);
        const float d = std::max(length(local), 0.05f);
        const Vec3 dir = local * (1.0f / d);
        const float loud = gain * std::pow(1.0f / std::max(d, 1.0f), rolloff) * mixf(1.0f, 0.32f, blocked);
        const float close = clampf(d / 0.3f, 0, 1);  // sounds at your own head have no side
        const float behind = clampf(dir.z, 0, 1);
        const float side = std::asin(clampf(dir.x, -1, 1)) * close;
        const float lag = 0.0875f / kSoundSpeed * (std::fabs(side) + std::sin(std::fabs(side))) * kRate;
        for (int e = 0; e < 2; ++e) {
            const float toward = (e ? dir.x : -dir.x) * close;
            goalDelay_[e] = toward < 0 ? lag : 0.0f;
            goalGain_[e] = loud * mixf(0.42f, 1.0f, toward * 0.5f + 0.5f) * mixf(1.0f, 0.86f, behind);
            float hz = 2400.0f * std::pow(18000.0f / 2400.0f, clampf((toward + 0.75f) / 1.2f, 0, 1));
            hz *= mixf(1.0f, 0.50f, behind) * std::exp(-d / 140.0f);
            hz = mixf(hz, std::min(hz, 750.0f), blocked);
            goalCut_[e] = coefficient(std::max(hz, 250.0f));
        }
        blocked_ = blocked;
        send_ = gain * std::pow(1.0f / std::max(d, 1.0f), rolloff * 0.55f) * 0.5f * echo * mixf(1.0f, 0.6f, blocked);
        if (fresh_) {
            for (int e = 0; e < 2; ++e) { gain_[e] = goalGain_[e]; delay_[e] = goalDelay_[e]; cut_[e] = goalCut_[e]; }
            fresh_ = false;
        }
    }
    void add(const float* in, float* out, float* echo) {
        float stepGain[2], stepDelay[2], stepCut[2];
        for (int e = 0; e < 2; ++e) {
            stepGain[e] = (goalGain_[e] - gain_[e]) / kBlock;
            stepDelay[e] = (goalDelay_[e] - delay_[e]) / kBlock;
            stepCut[e] = (goalCut_[e] - cut_[e]) / kBlock;
        }
        for (int i = 0; i < kBlock; ++i) {
            line_[at_ & 63] = in[i];
            for (int e = 0; e < 2; ++e) {
                gain_[e] += stepGain[e];
                delay_[e] += stepDelay[e];
                cut_[e] += stepCut[e];
                const int whole = int(delay_[e]);
                const float part = delay_[e] - float(whole);
                const float a = line_[(at_ - unsigned(whole)) & 63], b = line_[(at_ - unsigned(whole) - 1) & 63];
                low_[e] += cut_[e] * (a + (b - a) * part - low_[e]);
                low2_[e] += cut_[e] * (low_[e] - low2_[e]);  // walls get the steeper of the two curves
                out[i * 2 + e] += mixf(low_[e], low2_[e], blocked_) * gain_[e];
            }
            echo[i] += in[i] * send_;
            ++at_;
        }
    }

private:
    bool fresh_ = true;
    unsigned at_ = 0;
    std::array<float, 64> line_{};
    float gain_[2] = {}, delay_[2] = {}, cut_[2] = {}, low_[2] = {}, low2_[2] = {};
    float goalGain_[2] = {}, goalDelay_[2] = {}, goalCut_[2] = {};
    float send_ = 0, blocked_ = 0;
};

// The street answering back: a clear slap from the nearest walls, a few later ones
// from buildings further along, and a wash of everything else. In a field: nothing.
class Echo {
public:
    void run(const float* in, float* out, const Surroundings& s) {
        wet_ += (s.enclosure * 0.34f - wet_) * 0.01f;
        const float goal = clampf(2.0f * s.wallDistance / kSoundSpeed, 0.012f, 0.16f) * kRate;
        for (int i = 0; i < kBlock; ++i) {
            slapDelay_ += (goal - slapDelay_) * 0.0002f;
            early_[at_ % kEarly] = in[i];
            const float left = tap(slapDelay_), right = tap(slapDelay_ * 1.31f + 37.0f);
            slapLow_[0] += 0.30f * (left - slapLow_[0]);
            slapLow_[1] += 0.30f * (right - slapLow_[1]);

            float taps[8], sum = 0;
            for (int k = 0; k < 8; ++k) { taps[k] = lines_[k][at_ % kLengths[k]]; sum += taps[k]; }
            sum *= 0.25f;
            float further[2] = {};
            for (int k = 0; k < 4; ++k) {  // each has travelled further, so it is later, duller and softer
                farLow_[k] += (0.20f - 0.030f * float(k)) * (tap(std::min(slapDelay_ * kFurther[k] + 911.0f * float(k), float(kEarly - 4))) - farLow_[k]);
                further[k & 1] += farLow_[k] * (0.95f - 0.15f * float(k));
                further[1 - (k & 1)] += farLow_[k] * (0.45f - 0.05f * float(k));
            }
            const float feed = (slapLow_[0] + slapLow_[1]) * 0.35f + (further[0] + further[1]) * 0.12f;
            for (int k = 0; k < 8; ++k) {
                damp_[k] += 0.34f * (taps[k] - sum - damp_[k]);
                lines_[k][at_ % kLengths[k]] = damp_[k] * kKeep[k] + feed + 1e-20f;
            }
            out[i * 2] += wet_ * (slapLow_[0] * 0.9f + further[0] + taps[0] + taps[2] + taps[4] + taps[6]);
            out[i * 2 + 1] += wet_ * (slapLow_[1] * 0.9f + further[1] + taps[1] + taps[3] + taps[5] + taps[7]);
            ++at_;
        }
    }

private:
    static constexpr unsigned kEarly = 48000;
    static constexpr float kFurther[4] = {2.3f, 3.7f, 5.2f, 7.4f};
    static constexpr unsigned kLengths[8] = {1867, 2053, 2251, 2399, 2687, 2957, 3253, 3581};
    static constexpr float kKeep[8] = {0.80f, 0.785f, 0.77f, 0.755f, 0.735f, 0.715f, 0.695f, 0.67f};
    float tap(float delay) const {
        const unsigned d = unsigned(delay);
        const float part = delay - float(d);
        const float a = early_[(at_ + kEarly * 4 - d) % kEarly], b = early_[(at_ + kEarly * 4 - d - 1) % kEarly];
        return a + (b - a) * part;
    }
    unsigned at_ = kEarly;
    float wet_ = 0, slapDelay_ = 2000, slapLow_[2] = {}, farLow_[4] = {}, damp_[8] = {};
    std::array<float, kEarly> early_{};
    std::array<std::array<float, 3600>, 8> lines_{};
};

}  // namespace

struct Mixer::Impl {
    enum class Kind : uint8_t { Play, Listener, Surroundings, Speaker, Engine, Rotor, Minigun, Deafen, Tank };
    struct Command {
        Kind kind;
        Sound sound;
        int index;
        PlayOptions options;
        Pose head;
        Surroundings around;
        EngineSound engine;
        RotorSound rotor;
        MinigunSound minigun;
        TankSound tank;
    };
    struct Voice {
        const std::vector<float>* wave = nullptr;
        double at = 0;
        int wait = 0;             // sound has not reached us yet
        PlayOptions options;
        Placed placed;
    };
    struct Speaker {
        Ring<float> speech{32768};
        bool talking = false;
        Vec3 position;
        float blocked = 0, radio = 0;
        Placed placed;
        float high = 0, highIn = 0, low1 = 0, low2 = 0;
    };

    SoundBank bank;
    Ring<Command> commands{1024};
    Voice voices[kVoices];
    Speaker speakers[kMaxSpeakers];
    Pose head;
    Surroundings around;
    Echo echo;
    Random random;
    Placed leaves;
    EngineSound engine;
    Placed motor, tyres;
    float turn = 0, rpm = 0, load = 0, skid = 0, motorLow = 0, motorLow2 = 0, airLow = 0, roadLow = 0, squealPhase = 0, squealWander = 0;
    float fires = 1;
    int lastCylinder = -1;
    void runEngine(float* out, float* echoIn);
    TankSound tank;
    Placed diesel, clatter;
    float tankRpm = 0, tankLoad = 0, tankTracks = 0, tankTurret = 0, tankTurn = 0, tankLow = 0, tankLow2 = 0, tankAir = 0, linkPhase = 0, linkRing[3] = {}, linkHit = 0, tankRoad = 0, motorHum = 0, motorHum2 = 0;
    void runTank(float* out, float* echoIn);
    RotorSound rotor;
    Placed blades, turbine;
    float rotorTurn = 0, rotorSpeed = 0, rotorLoad = 0, turbineOn = 0, thumpLow = 0, slapLow = 0, slapHigh = 0, whine = 0, whine2 = 0, tailTurn = 0, jetLow = 0;
    void runRotor(float* out, float* echoIn);
    // What the guns did in each of the last blocks: it takes sound a while to get here.
    static constexpr size_t kPast = 2400;  // a little over three seconds
    MinigunSound minigun;
    std::array<std::pair<float, float>, kPast> gunPast{};  // firing, spin
    size_t gunNow = 0;
    Placed roar, whirr;
    float fire = 0, gunSpin = 0, beat = 0, beatStep = 50.0f / kRate, thud = 0, roll = 0, rollLow = 0;
    struct Round { const std::vector<float>* wave = nullptr; size_t at = 0; float gain = 0; };
    std::array<Round, 28> rounds{};        // still ringing
    size_t nextRound = 0;
    float gunLow = 0, farLow[2] = {}, hum1 = 0, hum2 = 0, motorNoise = 0;
    float deaf = 0;                        // 0 hearing everything, 1 nothing but the guns
    void runMinigun(float* out, float* echoIn);
    float stunned = 0, stunLow[2] = {}, ringing = 0;  // after an explosion close by
    int stunWait = 0;
    void ringEars();
    float windSlow = 0, windGoal = 0.5f, windLow[2] = {}, windMid[2] = {}, hum[2] = {}, leafLow = 0, leafIn = 0;
    int gustIn = 0;
    float limiter = 1;
    float block[kBlock * 2] = {};
    int blockAt = kBlock;
    uint32_t pick = 1;

    void accept(const Command& c);
    void renderBlock();
    void ambience(float* out, float* echoIn);
    void speak(Speaker& s, float* out, float* echoIn);
};

Mixer::Mixer() : impl_(std::make_unique<Impl>()) {}
Mixer::~Mixer() = default;

// ------------------------------------------------------------- game thread

void Mixer::setListener(Pose head) {
    Impl::Command c{};
    c.kind = Impl::Kind::Listener;
    c.head = head;
    impl_->commands.push(c);
}
void Mixer::setSurroundings(const Surroundings& s) {
    Impl::Command c{};
    c.kind = Impl::Kind::Surroundings;
    c.around = s;
    impl_->commands.push(c);
}
void Mixer::play(Sound sound, const PlayOptions& options) {
    Impl::Command c{};
    c.kind = Impl::Kind::Play;
    c.sound = sound;
    c.options = options;
    impl_->commands.push(c);
}
void Mixer::setTank(const TankSound& t) {
    Impl::Command c;
    c.kind = Impl::Kind::Tank;
    c.tank = t;
    impl_->commands.push(c);
}
void Mixer::setRotor(const RotorSound& r) {
    Impl::Command c;
    c.kind = Impl::Kind::Rotor;
    c.rotor = r;
    impl_->commands.push(c);
}
void Mixer::setMinigun(const MinigunSound& m) {
    Impl::Command c;
    c.kind = Impl::Kind::Minigun;
    c.minigun = m;
    impl_->commands.push(c);
}
void Mixer::deafen(float amount) {
    Impl::Command c{};
    c.kind = Impl::Kind::Deafen;
    c.options.gain = clampf(amount, 0, 1);
    impl_->commands.push(c);
}
void Mixer::setEngine(const EngineSound& e) {
    Impl::Command c{};
    c.kind = Impl::Kind::Engine;
    c.engine = e;
    impl_->commands.push(c);
}
void Mixer::setSpeaker(int speaker, Vec3 position, float blocked) {
    Impl::Command c{};
    c.kind = Impl::Kind::Speaker;
    c.index = speaker;
    c.options.position = position;
    c.options.blocked = blocked;
    if (speaker >= 0 && speaker < kMaxSpeakers) impl_->commands.push(c);
}
void Mixer::pushSpeech(int speaker, const float* samples, int count) {
    if (speaker >= 0 && speaker < kMaxSpeakers) impl_->speakers[speaker].speech.push(samples, size_t(count));
}

// ------------------------------------------------------------ audio thread

void Mixer::Impl::accept(const Command& c) {
    switch (c.kind) {
        case Kind::Listener: head = c.head; break;
        case Kind::Surroundings: around = c.around; break;
        case Kind::Engine: engine = c.engine; break;
        case Kind::Rotor: rotor = c.rotor; break;
        case Kind::Tank: tank = c.tank; break;
        case Kind::Minigun: minigun = c.minigun; break;
        case Kind::Deafen: stunned = std::max(stunned, c.options.gain); stunWait = int(kRate * 0.12f); break;
        case Kind::Speaker:
            speakers[c.index].position = c.options.position;
            speakers[c.index].blocked = c.options.blocked;
            break;
        case Kind::Play: {
            Voice* slot = nullptr;  // a free one, or whichever is nearest its end
            double least = 1e18;
            for (Voice& v : voices) {
                if (!v.wave) { slot = &v; break; }
                const double left = double(v.wave->size()) - v.at;
                if (left < least) { least = left; slot = &v; }
            }
            pick = pick * 1664525u + 1013904223u;
            slot->wave = &bank.get(c.sound, int((pick >> 16) % uint32_t(bank.variants(c.sound))));
            slot->at = 0;
            slot->options = c.options;
            slot->wait = c.options.inHead ? 0 : int(length(c.options.position - head.position) / kSoundSpeed * kRate);
            slot->placed.reset();
            break;
        }
    }
}

void Mixer::Impl::ambience(float* out, float* echoIn) {
    if (--gustIn <= 0) {
        gustIn = 150 + int((random.next() * 0.5f + 0.5f) * 1800);
        windGoal = 0.25f + 0.75f * (random.next() * 0.5f + 0.5f);
    }
    windSlow += (windGoal * around.wind - windSlow) * 0.0016f;
    const float strength = windSlow * windSlow;
    const float cut = coefficient(180.0f + 700.0f * windSlow), cut2 = coefficient(900.0f + 1500.0f * windSlow), deep = coefficient(70.0f);
    float rustle[kBlock];
    for (int i = 0; i < kBlock; ++i) {
        for (int e = 0; e < 2; ++e) {
            const float n = random.next();
            windLow[e] += cut * (n - windLow[e]);
            windMid[e] += cut2 * (n - windMid[e]);
            hum[e] += deep * (n - hum[e]);
            out[i * 2 + e] += windLow[e] * strength * 0.30f + (windMid[e] - windLow[e]) * strength * 0.020f + hum[e] * 0.050f * around.city;
        }
        const float n = random.next();
        leafLow += 0.55f * (n - leafLow);
        const float high = leafLow - leafIn;
        leafIn += 0.18f * (leafLow - leafIn);
        rustle[i] = high * (0.15f + strength);
    }
    if (around.leavesGain > 0.001f) {
        leaves.aim(head, around.leaves, around.leavesGain * 0.20f, 0.9f, 0);
        leaves.add(rustle, out, echoIn);
    }
}

// A four-cylinder engine fires twice per turn. Each firing is a thump; no two
// cylinders are quite alike, which gives the lumpy note of an old jeep.
void Mixer::Impl::runEngine(float* out, float* echoIn) {
    rpm += (engine.rpm - rpm) * 0.06f;
    load += (engine.load - load) * 0.05f;
    skid += (engine.skid - skid) * 0.05f;
    if (rpm < 120 && skid < 0.01f && engine.speed < 0.3f) return;
    const float running = clampf((rpm - 150.0f) / 500.0f, 0, 1);
    const float step = rpm / 60.0f / kRate;  // turns per sample
    const float cut = coefficient(260.0f + rpm * 0.16f + load * 1500.0f), air = coefficient(500.0f + load * 2200.0f);
    const float road = clampf(engine.speed / 25.0f, 0, 1), roadCut = coefficient(160.0f + road * 620.0f);
    constexpr float kUneven[4] = {1.0f, 0.86f, 0.95f, 0.80f};
    float in[kBlock], rubber[kBlock];
    for (int i = 0; i < kBlock; ++i) {
        turn += step;
        if (turn >= 2.0f) turn -= 2.0f;      // four firings every two turns
        const float beat = turn * 2.0f;
        const int cylinder = int(beat) & 3;
        if (cylinder != lastCylinder) {
            lastCylinder = cylinder;
            fires = std::fabs(random.next()) > (1 - engine.health) * 0.55f ? 1.0f : 0.12f;  // misfire
        }
        const float t = beat - std::floor(beat);
        const float thump = (std::exp(-t * (7.0f - 3.0f * load)) - 0.16f) * kUneven[cylinder] * fires;
        motorLow += cut * (thump - motorLow);
        motorLow2 += cut * (motorLow - motorLow2);
        const float n = random.next();
        airLow += air * (n - airLow);
        in[i] = running * (motorLow2 * (0.75f + 0.55f * load) + airLow * (0.05f + 0.22f * load) * (0.5f + thump) + std::sin(6.2831853f * turn) * 0.10f);
        roadLow += roadCut * (n - roadLow);
        squealWander += 0.0006f * (n - squealWander);
        squealPhase += (820.0f + squealWander * 9000.0f + engine.speed * 9.0f) / kRate;
        squealPhase -= std::floor(squealPhase);
        rubber[i] = roadLow * road * 1.1f + skid * (std::tanh(3.0f * std::sin(6.2831853f * squealPhase) + n * 1.2f) * 0.16f + n * 0.05f);
    }
    // Kept low enough to talk over, which a real jeep is not.
    motor.aim(head, engine.position, 0.50f, 0.85f, engine.blocked);
    motor.add(in, out, echoIn);
    tyres.aim(head, engine.position + Vec3{0, -0.6f, 0}, 0.60f, 0.9f, engine.blocked);
    tyres.add(rubber, out, echoIn);
}

// Twelve big cylinders, so close together that they blend into a growl, and steel links
// slapping the road one after the other.
void Mixer::Impl::runTank(float* out, float* echoIn) {
    tankRpm += (tank.rpm - tankRpm) * 0.03f;
    tankLoad += (tank.load - tankLoad) * 0.03f;
    tankTracks += (tank.tracks - tankTracks) * 0.05f;
    tankTurret += (tank.turret - tankTurret) * 0.08f;
    if (tankRpm < 0.01f && tankTracks < 0.05f && tankTurret < 0.01f) return;
    const float running = clampf(tankRpm / 0.12f, 0, 1), fires = (26.0f + 118.0f * tankRpm) / kRate;
    const float cut = coefficient(120.0f + 420.0f * tankRpm + 380.0f * tankLoad), air = coefficient(300.0f + 900.0f * tankLoad), road = coefficient(210.0f);
    const float links = tankTracks / 0.16f / kRate, loud = clampf(tankTracks / 7.0f, 0, 1);
    constexpr float kRings[3] = {487, 1130, 2210};
    float in[kBlock], steel[kBlock];
    for (int i = 0; i < kBlock; ++i) {
        tankTurn += fires;
        if (tankTurn >= 6) tankTurn -= 6;
        const int cylinder = int(tankTurn);
        const float t = tankTurn - float(cylinder), n = random.next();
        const float uneven = 0.82f + 0.18f * float((cylinder * 5) % 6) / 5;
        const float thump = (std::exp(-t * 4.2f) - 0.235f) * uneven;
        tankLow += cut * (thump - tankLow);
        tankLow2 += cut * (tankLow - tankLow2);
        tankAir += air * (n - tankAir);
        in[i] = running * (std::tanh(tankLow2 * (2.2f + 1.4f * tankLoad)) * 0.85f + tankAir * (0.10f + 0.34f * tankLoad) * (0.6f + thump));
        linkPhase += links;
        if (linkPhase >= 1) { linkPhase -= std::floor(linkPhase); linkHit = 0.6f + 0.4f * std::fabs(random.next()); }
        linkHit *= 0.9975f;
        tankRoad += road * (n - tankRoad);
        float clank = 0;
        for (int k = 0; k < 3; ++k) {
            linkRing[k] += kRings[k] / kRate; linkRing[k] -= std::floor(linkRing[k]);
            clank += std::sin(6.2831853f * linkRing[k]) * (0.30f - 0.08f * float(k));
        }
        motorHum += 312.0f * tankTurret / kRate; motorHum -= std::floor(motorHum);
        motorHum2 += 941.0f * tankTurret / kRate; motorHum2 -= std::floor(motorHum2);
        steel[i] = loud * (linkHit * (clank * 0.30f + n * 0.20f) + tankRoad * 1.5f) + tankTurret * ((2 * motorHum - 1) * 0.07f + std::sin(6.2831853f * motorHum2) * 0.05f);
    }
    diesel.aim(head, tank.position, 1.05f, 0.80f, tank.blocked);
    diesel.add(in, out, echoIn);
    clatter.aim(head, tank.position + Vec3{0, -0.6f, 0}, 0.85f, 0.85f, tank.blocked);
    clatter.add(steel, out, echoIn);
}

// Each blade pushes a slug of air past you: a soft thump, and a slap on top when
// it works hard. Under it the turbine whistles and the tail rotor buzzes.
void Mixer::Impl::runRotor(float* out, float* echoIn) {
    rotorSpeed += (rotor.speed - rotorSpeed) * 0.03f;
    rotorLoad += (rotor.load - rotorLoad) * 0.02f;
    turbineOn += (rotor.engine - turbineOn) * 0.004f;
    if (rotorSpeed < 0.02f && turbineOn < 0.02f) return;
    const float passes = rotorSpeed * 25.6f / kRate;           // blades going by, per sample
    const float low = coefficient(75.0f + 55.0f * rotorSpeed), slapCut = coefficient(900.0f), slapFloor = coefficient(220.0f), jetCut = coefficient(3200.0f);
    const float loud = rotorSpeed * rotorSpeed, work = clampf(rotorLoad, 0, 1.8f);
    float air[kBlock], jet[kBlock];
    for (int i = 0; i < kBlock; ++i) {
        rotorTurn += passes;
        rotorTurn -= std::floor(rotorTurn);
        const float n = random.next(), t = rotorTurn;
        const float push = std::exp(-t * 9.0f) * (1 - std::exp(-t * 60.0f));
        thumpLow += low * (push * 2.4f - 0.24f - thumpLow);
        slapLow += slapCut * (n - slapLow);
        slapHigh += slapFloor * (slapLow - slapHigh);
        const float swish = (slapLow - slapHigh) * (0.10f + push * (0.9f + 1.1f * work));
        air[i] = loud * (thumpLow * (0.55f + 0.55f * work) + swish * (0.45f + 0.35f * work));
        whine += (420.0f + 1450.0f * rotorSpeed) / kRate; whine -= std::floor(whine);
        whine2 += (611.0f + 2130.0f * rotorSpeed) / kRate; whine2 -= std::floor(whine2);
        tailTurn += rotorSpeed * 120.0f / kRate; tailTurn -= std::floor(tailTurn);
        jetLow += jetCut * (n - jetLow);
        const float buzz = (tailTurn < 0.5f ? 4 * tailTurn - 1 : 3 - 4 * tailTurn);
        jet[i] = turbineOn * ((std::sin(6.2831853f * whine) + 0.6f * std::sin(6.2831853f * whine2)) * 0.022f + jetLow * (0.05f + 0.05f * work)) + buzz * loud * 0.030f;
    }
    // Kept low enough to talk over, which a real one is certainly not.
    blades.aim(head, rotor.position, 0.55f, 0.95f, rotor.blocked * 0.7f);
    blades.add(air, out, echoIn);
    turbine.aim(head, rotor.position, 0.48f, 0.85f, rotor.blocked);
    turbine.add(jet, out, echoIn);
}

// Fifty rounds a second from each gun run together into one tearing growl. Each round is a
// recorded rifle shot, started again before the last one has died away, with a
// push of air under it. The crack is gone after a few hundred metres, which
// leaves the deep buzz people know from a distance, and the rumble rolls on after it stops.
void Mixer::Impl::runMinigun(float* out, float* echoIn) {
    gunNow = (gunNow + 1) % kPast;
    gunPast[gunNow] = {minigun.firing ? 1.0f : 0.0f, minigun.spin};
    const float d = length(minigun.position - head.position);
    const size_t late = std::min(kPast - 1, size_t(d / kSoundSpeed * kRate / float(kBlock)));
    const auto [firing, spinning] = gunPast[(gunNow + kPast - late) % kPast];
    fire += (firing - fire) * (firing > fire ? 0.5f : 0.12f);
    gunSpin += (spinning - gunSpin) * 0.05f;
    roll += (firing - roll) * (firing > roll ? 0.010f : 0.0016f);
    const float near = 1 - smooth01((d - 6) / 34);
    const float goal = fire * near;
    deaf += (goal - deaf) * (goal > deaf ? 0.35f : 0.0022f);   // your ears need most of a second to come back
    bool ringing = false;
    for (const Round& r : rounds) ringing |= r.wave != nullptr;
    if (!ringing && fire < 0.001f && gunSpin < 0.01f && roll < 0.002f) return;

    const float deep = coefficient(190), rumble = coefficient(150), away = coefficient(700.0f + 15000.0f * std::exp(-d / 85.0f));
    float in[kBlock], motorIn[kBlock];
    for (int i = 0; i < kBlock; ++i) {
        beat += beatStep;
        if (beat >= 1) {
            beat -= 1;
            beatStep = (50.0f + 2.0f * random.next()) / kRate;  // never quite even
            thud = 0;
            if (firing > 0.5f) {
                const int kinds = bank.variants(Sound::ShotHeavy);
                rounds[nextRound] = {&bank.get(Sound::ShotHeavy, std::min(kinds - 1, int((random.next() * 0.5f + 0.5f) * float(kinds)))), 0, 0.86f + 0.14f * random.next()};
                nextRound = (nextRound + 1) % rounds.size();
            }
        }
        const float t = beat / beatStep / kRate, n = random.next();  // seconds since the last round
        gunLow += deep * (n - gunLow);
        rollLow += rumble * (n - rollLow);
        thud += (70.0f + 120.0f * std::exp(-t * 90.0f)) / kRate;
        float v = fire * std::sin(6.2831853f * thud) * std::exp(-t * 62.0f) * 0.34f;
        for (Round& r : rounds) {
            if (!r.wave) continue;
            v += (*r.wave)[r.at] * r.gain * 1.9f;
            if (++r.at >= r.wave->size()) r.wave = nullptr;
        }
        v = std::tanh(v * 1.5f) + roll * (rollLow * 1.9f + gunLow * 0.7f) * 0.55f;
        farLow[0] += away * (v - farLow[0]);
        farLow[1] += away * (farLow[0] - farLow[1]);
        in[i] = farLow[1];
        hum1 += gunSpin * 395.0f / kRate; hum1 -= std::floor(hum1);
        hum2 += gunSpin * 1183.0f / kRate; hum2 -= std::floor(hum2);
        motorNoise += 0.25f * (n - motorNoise);
        motorIn[i] = gunSpin * ((2 * hum1 - 1) * 0.35f + std::sin(6.2831853f * hum2) * 0.25f + motorNoise * 0.30f);
    }
    roar.aim(head, minigun.position, 3.9f, 0.60f, minigun.blocked * 0.75f);
    roar.add(in, out, echoIn);
    whirr.aim(head, minigun.position, 0.20f, 0.9f, minigun.blocked);
    whirr.add(motorIn, out, echoIn);
}

void Mixer::Impl::speak(Speaker& s, float* out, float* echoIn) {
    // Speech arrives in uneven lumps. Collect a little before starting, and if
    // too much piles up after a stall, skip ahead rather than lag behind.
    const size_t ready = s.speech.size();
    if (!s.talking && ready >= size_t(kRate * 0.07f)) s.talking = true;
    if (s.talking && ready > size_t(kRate * 0.45f)) s.speech.skip(ready - size_t(kRate * 0.12f));
    if (!s.talking) return;
    float in[kBlock] = {};
    if (s.speech.pop(in, kBlock) < size_t(kBlock)) s.talking = false;  // end of a sentence, or a gap

    const float d = length(s.position - head.position);
    s.radio += (smooth01((d - kRadioNear) / (kRadioFar - kRadioNear)) - s.radio) * 0.05f;
    s.placed.aim(head, s.position, 1.8f * (1.0f - s.radio), 0.75f, s.blocked);
    s.placed.add(in, out, echoIn);
    if (s.radio < 0.01f) return;
    const float lowCut = coefficient(2900.0f), highCut = coefficient(380.0f);
    for (int i = 0; i < kBlock; ++i) {  // narrow, slightly overdriven, in both ears
        s.high += highCut * (in[i] - s.high);
        s.low1 += lowCut * (in[i] - s.high - s.low1);
        s.low2 += lowCut * (s.low1 - s.low2);
        const float v = std::tanh(s.low2 * 5.0f) * 0.20f * s.radio + random.next() * 0.0035f * s.radio;
        out[i * 2] += v;
        out[i * 2 + 1] += v;
    }
}

// The bang itself is heard in full. Then everything sounds as if through a wall, and comes back over some seconds.
void Mixer::Impl::ringEars() {
    if (stunned < 0.004f) return;
    if (stunWait > 0) { stunWait -= kBlock; return; }
    const float cut = coefficient(12000.0f * std::pow(0.028f, std::min(stunned * 1.4f, 1.0f))), quiet = 1 - 0.55f * stunned;
    for (int i = 0; i < kBlock; ++i) {
        ringing += 3700.0f / kRate; ringing -= std::floor(ringing);
        const float tone = std::sin(6.2831853f * ringing) * 0.020f * stunned;
        for (int e = 0; e < 2; ++e) {
            float& x = block[i * 2 + e];
            stunLow[e] += cut * (x - stunLow[e]);
            x = stunLow[e] * quiet + tone;
        }
    }
    stunned *= std::exp(-float(kBlock) / kRate / 1.7f);
}

void Mixer::Impl::renderBlock() {
    Command c;
    while (commands.pop(&c, 1)) accept(c);
    std::fill(std::begin(block), std::end(block), 0.0f);
    float echoIn[kBlock] = {};

    for (Voice& v : voices) {
        if (!v.wave) continue;
        if (v.wait > 0) { v.wait -= kBlock; continue; }
        float in[kBlock] = {};
        const std::vector<float>& w = *v.wave;
        for (int i = 0; i < kBlock && v.at + 1 < double(w.size()); ++i) {
            const size_t k = size_t(v.at);
            in[i] = w[k] + (w[k + 1] - w[k]) * float(v.at - double(k));
            v.at += double(v.options.pitch);
        }
        if (v.options.inHead) {
            for (int i = 0; i < kBlock; ++i) { block[i * 2] += in[i] * v.options.gain; block[i * 2 + 1] += in[i] * v.options.gain; }
        } else {
            v.placed.aim(head, v.options.position, v.options.gain, 1.0f, v.options.blocked, v.options.echo);
            v.placed.add(in, block, echoIn);
        }
        if (v.at + 1 >= double(w.size())) v.wave = nullptr;
    }
    for (Speaker& s : speakers) speak(s, block, echoIn);
    runEngine(block, echoIn);
    runRotor(block, echoIn);
    runTank(block, echoIn);
    ambience(block, echoIn);
    for (float& x : block) x *= 1 - 0.97f * deaf;  // everything but the guns
    runMinigun(block, echoIn);
    echo.run(echoIn, block, around);
    ringEars();

    // Turn down sudden peaks instead of letting them distort.
    float peak = 0;
    for (float x : block) peak = std::max(peak, std::fabs(x));
    const float wanted = peak > 0.85f ? 0.85f / peak : 1.0f;
    const float from = limiter;
    limiter = wanted < limiter ? wanted : limiter + (wanted - limiter) * 0.008f;
    for (int i = 0; i < kBlock * 2; ++i) {
        const float g = wanted < from ? wanted : mixf(from, limiter, float(i) / (kBlock * 2));
        block[i] = clampf(block[i] * g, -1, 1);
    }
}

void Mixer::render(float* out, int frames) {
    Impl& m = *impl_;
    for (int i = 0; i < frames; ++i) {
        if (m.blockAt >= kBlock) { m.renderBlock(); m.blockAt = 0; }
        out[i * 2] = m.block[m.blockAt * 2];
        out[i * 2 + 1] = m.block[m.blockAt * 2 + 1];
        ++m.blockAt;
    }
}

}  // namespace vern
