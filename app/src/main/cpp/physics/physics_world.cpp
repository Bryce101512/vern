#include "physics_world.h"

#include <Jolt/Jolt.h>

#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayerInterfaceTable.h>
#include <Jolt/Physics/Collision/BroadPhase/ObjectVsBroadPhaseLayerFilterTable.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/ObjectLayerPairFilterTable.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>

#include <algorithm>
#include <utility>

namespace vern {
namespace {

namespace layer {
constexpr JPH::ObjectLayer Static = 0, Moving = 1, Held = 2, Walker = 3, Outline = 4, Count = 5;
}
namespace phase {
constexpr JPH::BroadPhaseLayer Static{0}, Moving{1};
constexpr JPH::uint Count = 2;
}

constexpr float kGravity = 9.81f;
constexpr float kWalkerRadius = 0.22f;
constexpr float kJumpSpeed = 3.1f;  // clears about half a metre

JPH::Vec3 toJolt(Vec3 v) { return {v.x, v.y, v.z}; }
JPH::Quat toJolt(Quat q) { return JPH::Quat(q.x, q.y, q.z, q.w).Normalized(); }
Vec3 fromJolt(JPH::Vec3Arg v) { return {v.GetX(), v.GetY(), v.GetZ()}; }
Quat fromJolt(JPH::QuatArg q) { return {q.GetX(), q.GetY(), q.GetZ(), q.GetW()}; }

void startJoltOnce() {
    static const bool started = [] {
        JPH::RegisterDefaultAllocator();
        JPH::Factory::sInstance = new JPH::Factory();
        JPH::RegisterTypes();
        return true;
    }();
    (void)started;
}

// A standing capsule whose origin is at the feet.
JPH::RefConst<JPH::Shape> walkerShape(float height) {
    const float half = std::max(0.01f, height * 0.5f - kWalkerRadius);
    return new JPH::RotatedTranslatedShape(JPH::Vec3(0, half + kWalkerRadius, 0), JPH::Quat::sIdentity(),
                                           new JPH::CapsuleShape(half, kWalkerRadius));
}

// Things a hand can take, as opposed to other players.
class LooseObjects final : public JPH::ObjectLayerFilter {
    bool ShouldCollide(JPH::ObjectLayer l) const override { return l == layer::Moving || l == layer::Held; }
};

}  // namespace

// Runs inside step(), on the same thread, because we use one physics thread.
class KnockListener final : public JPH::ContactListener {
public:
    std::vector<PhysicsWorld::Impact> knocks;
    void OnContactAdded(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& m, JPH::ContactSettings&) override {
        const JPH::RVec3 at = m.GetWorldSpaceContactPointOn1(0);
        const float speed = std::fabs((b.GetPointVelocity(at) - a.GetPointVelocity(at)).Dot(m.mWorldSpaceNormal));
        if (speed < 0.35f || knocks.size() > 64) return;
        for (const JPH::Body* body : {&a, &b})
            if (body->GetObjectLayer() == layer::Moving || body->GetObjectLayer() == layer::Held)
                knocks.push_back({body->GetID().GetIndexAndSequenceNumber(), fromJolt(JPH::Vec3(at)), speed});
    }
};

struct PhysicsWorld::Impl {
    KnockListener knocks;
    JPH::BroadPhaseLayerInterfaceTable phases{layer::Count, phase::Count};
    JPH::ObjectLayerPairFilterTable pairs{layer::Count};
    std::unique_ptr<JPH::ObjectVsBroadPhaseLayerFilterTable> layerVsPhase;
    JPH::TempAllocatorImpl scratch{4 * 1024 * 1024};
    JPH::JobSystemSingleThreaded jobs{JPH::cMaxPhysicsJobs};
    JPH::PhysicsSystem system;
    JPH::Ref<JPH::CharacterVirtual> walker;
    float walkerHeight = 1.8f;
    float fallSpeed = 0.0f;  // vertical speed, up is positive

    JPH::BodyInterface& bodies() { return system.GetBodyInterface(); }
    const JPH::BodyInterface& bodies() const { return system.GetBodyInterface(); }

    BodyId add(JPH::Shape* shape, Pose pose, float mass, float rolling = 0.25f) {
        JPH::BodyCreationSettings s(shape, toJolt(pose.position), toJolt(pose.rotation), JPH::EMotionType::Dynamic,
                                    layer::Moving);
        s.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
        s.mMassPropertiesOverride.mMass = mass;
        s.mMotionQuality = JPH::EMotionQuality::LinearCast;  // thrown things must not pass through walls
        s.mFriction = 0.6f;
        s.mRestitution = 0.25f;
        s.mAngularDamping = rolling;
        return bodies().CreateAndAddBody(s, JPH::EActivation::Activate).GetIndexAndSequenceNumber();
    }
};

PhysicsWorld::PhysicsWorld() {
    startJoltOnce();
    impl_ = std::make_unique<Impl>();
    Impl& w = *impl_;
    w.phases.MapObjectToBroadPhaseLayer(layer::Static, phase::Static);
    w.phases.MapObjectToBroadPhaseLayer(layer::Moving, phase::Moving);
    w.phases.MapObjectToBroadPhaseLayer(layer::Held, phase::Moving);
    w.phases.MapObjectToBroadPhaseLayer(layer::Walker, phase::Moving);
    w.phases.MapObjectToBroadPhaseLayer(layer::Outline, phase::Moving);
    w.pairs.EnableCollision(layer::Outline, layer::Moving);
    w.pairs.EnableCollision(layer::Outline, layer::Walker);
    w.pairs.EnableCollision(layer::Static, layer::Moving);
    w.pairs.EnableCollision(layer::Static, layer::Held);
    w.pairs.EnableCollision(layer::Static, layer::Walker);
    w.pairs.EnableCollision(layer::Moving, layer::Moving);
    w.pairs.EnableCollision(layer::Moving, layer::Held);
    w.pairs.EnableCollision(layer::Moving, layer::Walker);
    w.pairs.EnableCollision(layer::Held, layer::Held);
    w.layerVsPhase = std::make_unique<JPH::ObjectVsBroadPhaseLayerFilterTable>(w.phases, phase::Count, w.pairs, layer::Count);
    w.system.Init(2048, 0, 4096, 2048, w.phases, *w.layerVsPhase, w.pairs);
    w.system.SetGravity(JPH::Vec3(0, -kGravity, 0));
    // Jolt's defaults suit metre-sized things. Ours fit in a hand: allow less
    // overlap, and recompute contacts each step or a slow ball never stops.
    JPH::PhysicsSettings tuned = w.system.GetPhysicsSettings();
    tuned.mPenetrationSlop = 0.004f;
    tuned.mSpeculativeContactDistance = 0.01f;
    tuned.mUseBodyPairContactCache = false;
    w.system.SetPhysicsSettings(tuned);
    w.system.SetContactListener(&w.knocks);
}

PhysicsWorld::~PhysicsWorld() = default;

void PhysicsWorld::addSolids(const std::vector<Solid>& solids) {
    const auto add = [&](Vec3 lo, Vec3 hi) {
        const Vec3 half = (hi - lo) * 0.5f;
        const float rounding = std::min(0.02f, 0.3f * std::min({half.x, half.y, half.z}));
        JPH::BodyCreationSettings s(new JPH::BoxShape(toJolt(half), rounding), toJolt((lo + hi) * 0.5f),
                                    JPH::Quat::sIdentity(), JPH::EMotionType::Static, layer::Static);
        s.mFriction = 0.8f;
        impl_->bodies().CreateAndAddBody(s, JPH::EActivation::DontActivate);
    };
    add({-1000, -2, -1000}, {1000, 0, 1000});
    for (const Solid& s : solids) add(s.lo, s.hi);
    impl_->system.OptimizeBroadPhase();
}

// ------------------------------------------------------------ loose objects

BodyId PhysicsWorld::addBox(Vec3 half, Pose pose, float mass) {
    return impl_->add(new JPH::BoxShape(toJolt(half), 0.15f * std::min({half.x, half.y, half.z})), pose, mass);
}
BodyId PhysicsWorld::addCylinder(float radius, float halfHeight, Pose pose, float mass) {
    return impl_->add(new JPH::CylinderShape(halfHeight, radius, 0.1f * std::min(radius, halfHeight)), pose, mass, 0.9f);
}
BodyId PhysicsWorld::addSphere(float radius, Pose pose, float mass) {
    return impl_->add(new JPH::SphereShape(radius), pose, mass, 2.6f);  // or it would roll forever
}

Pose PhysicsWorld::pose(BodyId id) const {
    JPH::RVec3 p;
    JPH::Quat q;
    impl_->bodies().GetPositionAndRotation(JPH::BodyID(id), p, q);
    return {fromJolt(JPH::Vec3(p)), fromJolt(q)};
}
Vec3 PhysicsWorld::velocity(BodyId id) const { return fromJolt(impl_->bodies().GetLinearVelocity(JPH::BodyID(id))); }
void PhysicsWorld::setVelocity(BodyId id, Vec3 linear, Vec3 angular) {
    impl_->bodies().SetLinearAndAngularVelocity(JPH::BodyID(id), toJolt(linear), toJolt(angular));
}
void PhysicsWorld::teleport(BodyId id, Pose pose) {
    impl_->bodies().SetPositionAndRotation(JPH::BodyID(id), toJolt(pose.position), toJolt(pose.rotation),
                                           JPH::EActivation::Activate);
    setVelocity(id, {}, {});
}
Vec3 PhysicsWorld::spin(BodyId id) const { return fromJolt(impl_->bodies().GetAngularVelocity(JPH::BodyID(id))); }
bool PhysicsWorld::asleep(BodyId id) const { return !impl_->bodies().IsActive(JPH::BodyID(id)); }
bool PhysicsWorld::touching(BodyId a, BodyId b) const {
    return impl_->system.WereBodiesInContact(JPH::BodyID(a), JPH::BodyID(b));
}
std::vector<BodyId> PhysicsWorld::walkerTouches() const {
    std::vector<BodyId> out;
    if (!impl_->walker) return out;
    for (const auto& c : impl_->walker->GetActiveContacts())
        if (c.mHadCollision && !c.mBodyB.IsInvalid()) out.push_back(c.mBodyB.GetIndexAndSequenceNumber());
    return out;
}

void PhysicsWorld::setMotion(BodyId id, bool held, bool gravity) {
    const JPH::BodyID body(id);
    const JPH::ObjectLayer wanted = held ? layer::Held : layer::Moving;
    if (impl_->bodies().GetObjectLayer(body) != wanted) impl_->bodies().SetObjectLayer(body, wanted);
    const float factor = gravity ? 1.0f : 0.0f;
    if (impl_->bodies().GetGravityFactor(body) != factor) {
        impl_->bodies().SetGravityFactor(body, factor);
        impl_->bodies().ActivateBody(body);
    }
}

void PhysicsWorld::place(BodyId id, Pose pose) {
    const JPH::BodyID body(id);
    if (impl_->bodies().IsActive(body)) impl_->bodies().SetLinearAndAngularVelocity(body, JPH::Vec3::sZero(), JPH::Vec3::sZero());
    impl_->bodies().SetPositionAndRotationWhenChanged(body, toJolt(pose.position), toJolt(pose.rotation), JPH::EActivation::DontActivate);
}

BodyId PhysicsWorld::addOutline(Vec3 feet, float height) {
    JPH::BodyCreationSettings s(walkerShape(height), toJolt(feet), JPH::Quat::sIdentity(), JPH::EMotionType::Kinematic, layer::Outline);
    s.mFriction = 0.5f;
    return impl_->bodies().CreateAndAddBody(s, JPH::EActivation::Activate).GetIndexAndSequenceNumber();
}

void PhysicsWorld::moveOutline(BodyId id, Vec3 feet, float height, float dt) {
    const JPH::BodyID body(id);
    const float tall = impl_->bodies().GetShape(body)->GetLocalBounds().GetSize().GetY();
    if (std::fabs(tall - std::clamp(height, 0.5f, 2.2f)) > 0.08f)
        impl_->bodies().SetShape(body, walkerShape(std::clamp(height, 0.5f, 2.2f)), false, JPH::EActivation::Activate);
    if (length(feet - pose(id).position) > 1.5f) teleport(id, {feet, {}});
    else impl_->bodies().MoveKinematic(body, toJolt(feet), JPH::Quat::sIdentity(), dt);
}

void PhysicsWorld::removeBody(BodyId id) {
    impl_->bodies().RemoveBody(JPH::BodyID(id));
    impl_->bodies().DestroyBody(JPH::BodyID(id));
}

void PhysicsWorld::driveTo(BodyId id, Pose target, float maxSpeed, float dt) {
    const Pose now = pose(id);
    Vec3 v = (target.position - now.position) * (1.0f / dt);
    const float speed = length(v);
    if (speed > maxSpeed) v = v * (maxSpeed / speed);
    // The rotation still needed, as axis times angle.
    Quat turn = normalize(target.rotation * conjugate(now.rotation));
    if (turn.w < 0) turn = {-turn.x, -turn.y, -turn.z, -turn.w};
    const Vec3 axis{turn.x, turn.y, turn.z};
    const float s = length(axis);
    Vec3 spin;
    if (s > 1e-5f) spin = axis * (2.0f * std::atan2(s, turn.w) / (s * dt));
    const float rate = length(spin);
    if (rate > 25.0f) spin = spin * (25.0f / rate);
    setVelocity(id, v, spin);
}

BodyId PhysicsWorld::nearestBody(Vec3 point, float radius) const {
    JPH::SphereShape probe(radius);
    probe.SetEmbedded();
    JPH::CollideShapeSettings settings;
    JPH::ClosestHitCollisionCollector<JPH::CollideShapeCollector> hit;
    impl_->system.GetNarrowPhaseQuery().CollideShape(
        &probe, JPH::Vec3::sReplicate(1.0f), JPH::RMat44::sTranslation(toJolt(point)), settings, JPH::RVec3::sZero(), hit,
        JPH::SpecifiedBroadPhaseLayerFilter(phase::Moving), LooseObjects());
    return hit.HadHit() ? hit.mHit.mBodyID2.GetIndexAndSequenceNumber() : kNoBody;
}

float PhysicsWorld::raycast(Vec3 origin, Vec3 direction, float maxDistance, bool staticOnly) const {
    const JPH::RRayCast ray(toJolt(origin), toJolt(normalize(direction) * maxDistance));
    JPH::RayCastResult hit;
    const JPH::NarrowPhaseQuery& query = impl_->system.GetNarrowPhaseQuery();
    const bool found = staticOnly ? query.CastRay(ray, hit, JPH::SpecifiedBroadPhaseLayerFilter(phase::Static))
                                  : query.CastRay(ray, hit);
    return found ? hit.mFraction * maxDistance : maxDistance;
}

// ------------------------------------------------------------------ walking

void PhysicsWorld::createWalker(Vec3 feet) {
    JPH::CharacterVirtualSettings s;
    s.mShape = walkerShape(impl_->walkerHeight);
    s.mMaxSlopeAngle = JPH::DegreesToRadians(48.0f);
    s.mMass = 80.0f;
    s.mMaxStrength = 260.0f;
    s.mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -kWalkerRadius);
    impl_->walker = new JPH::CharacterVirtual(&s, toJolt(feet), JPH::Quat::sIdentity(), &impl_->system);
}

void PhysicsWorld::walk(const WalkInput& input, float dt) {
    Impl& w = *impl_;
    JPH::CharacterVirtual& c = *w.walker;
    const JPH::DefaultBroadPhaseLayerFilter phases = w.system.GetDefaultBroadPhaseLayerFilter(layer::Walker);
    const JPH::DefaultObjectLayerFilter layers = w.system.GetDefaultLayerFilter(layer::Walker);

    // Grow or shrink with the player. Growing fails under a low ceiling, which
    // is right: you stay crouched until there is room.
    const float height = std::clamp(input.height, 0.5f, 2.2f);
    if (std::fabs(height - w.walkerHeight) > 0.04f &&
        c.SetShape(walkerShape(height), 0.03f, phases, layers, {}, {}, w.scratch))
        w.walkerHeight = height;

    const bool grounded = onGround();
    JPH::Vec3 v = toJolt(input.velocity);
    JPH::CharacterVirtual::ExtendedUpdateSettings update;
    if (input.climbing) {
        w.fallSpeed = std::clamp(input.velocity.y, -3.5f, 3.5f);  // kept when letting go
        update.mStickToFloorStepDown = update.mWalkStairsStepUp = JPH::Vec3::sZero();
    } else {
        if (grounded && w.fallSpeed < 0.1f) {
            w.fallSpeed = 0.0f;
            if (input.jump) w.fallSpeed = kJumpSpeed;
            v += JPH::Vec3(1, 0, 1) * c.GetGroundVelocity();
        }
        w.fallSpeed -= kGravity * dt;
        v.SetY(w.fallSpeed);
        update.mStickToFloorStepDown = w.fallSpeed > 0 || !grounded ? JPH::Vec3::sZero() : JPH::Vec3(0, -0.3f, 0);
        update.mWalkStairsStepUp = JPH::Vec3(0, 0.35f, 0);
    }
    c.SetLinearVelocity(v);
    const float before = float(c.GetPosition().GetY());
    c.ExtendedUpdate(dt, JPH::Vec3(0, -kGravity, 0), update, phases, layers, {}, {}, w.scratch);

    // Bumped a ceiling: stop rising.
    const float climbed = (float(c.GetPosition().GetY()) - before) / dt;
    if (w.fallSpeed > 0 && climbed < w.fallSpeed * 0.5f) w.fallSpeed = std::max(0.0f, climbed);
    if (onGround() && w.fallSpeed < 0) w.fallSpeed = 0;
}

void PhysicsWorld::followHead(Vec3 step, float dt) {
    if (length(step) < 0.0005f) return;
    Impl& w = *impl_;
    JPH::CharacterVirtual::ExtendedUpdateSettings update;
    update.mStickToFloorStepDown = JPH::Vec3::sZero();
    update.mWalkStairsStepUp = onGround() ? JPH::Vec3(0, 0.35f, 0) : JPH::Vec3::sZero();
    w.walker->SetLinearVelocity(toJolt(step * (1.0f / dt)));
    w.walker->ExtendedUpdate(dt, JPH::Vec3::sZero(), update, w.system.GetDefaultBroadPhaseLayerFilter(layer::Walker),
                             w.system.GetDefaultLayerFilter(layer::Walker), {}, {}, w.scratch);
}

Vec3 PhysicsWorld::walkerFeet() const { return fromJolt(JPH::Vec3(impl_->walker->GetPosition())); }

void PhysicsWorld::setWalkerFeet(Vec3 feet) {
    Impl& w = *impl_;
    w.walker->SetPosition(toJolt(feet));
    w.fallSpeed = 0;
    w.walker->RefreshContacts(w.system.GetDefaultBroadPhaseLayerFilter(layer::Walker),
                              w.system.GetDefaultLayerFilter(layer::Walker), {}, {}, w.scratch);
}

bool PhysicsWorld::walkerFits(Vec3 feet, float height) const {
    const JPH::RefConst<JPH::Shape> shape = walkerShape(height);
    JPH::CollideShapeSettings settings;
    JPH::AnyHitCollisionCollector<JPH::CollideShapeCollector> hit;
    const JPH::Mat44 at = JPH::Mat44::sTranslation(toJolt(feet + Vec3{0, 0.03f, 0}) + shape->GetCenterOfMass());
    impl_->system.GetNarrowPhaseQuery().CollideShape(shape, JPH::Vec3::sReplicate(1.0f), JPH::RMat44(at), settings,
                                                     JPH::RVec3::sZero(), hit,
                                                     JPH::SpecifiedBroadPhaseLayerFilter(phase::Static));
    return !hit.HadHit();
}

bool PhysicsWorld::onGround() const {
    return impl_->walker->GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;
}

std::vector<PhysicsWorld::Impact> PhysicsWorld::takeImpacts() { return std::exchange(impl_->knocks.knocks, {}); }

void PhysicsWorld::step(float dt) { impl_->system.Update(dt, 1, &impl_->scratch, &impl_->jobs); }

}  // namespace vern
