#include "physics_world.h"

#include "../world/surface.h"
#include "jeep_spec.h"
#include "tank_spec.h"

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
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Vehicle/VehicleCollisionTester.h>
#include <Jolt/Physics/Vehicle/VehicleConstraint.h>
#include <Jolt/Physics/Vehicle/TrackedVehicleController.h>
#include <Jolt/Physics/Vehicle/WheeledVehicleController.h>
#include <Jolt/RegisterTypes.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <map>
#include <set>
#include <utility>

namespace vern {
namespace {

namespace layer {
constexpr JPH::ObjectLayer Static = 0, Moving = 1, Held = 2, Walker = 3, Outline = 4, Vehicle = 5, Ghost = 6, Pocket = 7, Tracks = 8, Count = 9;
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
    bool ShouldCollide(JPH::ObjectLayer l) const override { return l == layer::Moving || l == layer::Held || l == layer::Ghost || l == layer::Pocket; }
};
// What stops a bullet.
class Solids final : public JPH::ObjectLayerFilter {
    bool ShouldCollide(JPH::ObjectLayer l) const override { return l == layer::Static || l == layer::Moving || l == layer::Vehicle; }
};

}  // namespace

// What crashes into metal: the map and other cars. Small things just bounce off.
class CrashSurfaces final : public JPH::ObjectLayerFilter {
    bool ShouldCollide(JPH::ObjectLayer l) const override { return l == layer::Static || l == layer::Vehicle; }
};

// The bodywork of one car.
struct Bodywork {
    const CarModel* model = nullptr;
    std::unique_ptr<SoftBody> metal;
    bool crumple = false;
    float approach = 0;      // fastest it has come at a wall or the ground in this crash
    std::vector<Vec3> hits;  // where it touched something during this step, in the car's space
};

// Runs inside step(), on the same thread, because we use one physics thread.
class KnockListener final : public JPH::ContactListener {
public:
    std::vector<PhysicsWorld::Impact> knocks;
    static float weight(const JPH::Body& other, const JPH::Body& self) {
        if (!other.IsDynamic()) return 1;
        const float a = other.GetMotionProperties()->GetInverseMass(), b = self.GetMotionProperties()->GetInverseMass();
        return a + b > 0 ? b / (a + b) : 1;
    }
    std::map<BodyId, Bodywork>* cars = nullptr;
    const std::set<BodyId>* crushable = nullptr;
    BodyId tank = kNoBody;

    // A moving tank is not stopped by an empty car: see PhysicsWorld::flatten.
    JPH::ValidateResult OnContactValidate(const JPH::Body& a, const JPH::Body& b, JPH::RVec3Arg, const JPH::CollideShapeResult& touch) override {
        const BodyId ia = a.GetID().GetIndexAndSequenceNumber(), ib = b.GetID().GetIndexAndSequenceNumber();
        if (ia != tank && ib != tank) return JPH::ValidateResult::AcceptAllContactsForThisBodyPair;
        const JPH::Body& it = ia == tank ? a : b;
        if (!crushable->count(ia == tank ? ib : ia)) return JPH::ValidateResult::AcceptAllContactsForThisBodyPair;
        if (it.GetLinearVelocity().LengthSq() + it.GetAngularVelocity().LengthSq() > 0.03f) return JPH::ValidateResult::RejectAllContactsForThisBodyPair;
        return touch.mPenetrationDepth > 0.08f ? JPH::ValidateResult::RejectContact : JPH::ValidateResult::AcceptContact;  // standing on a wreck
    }

    // Bodywork meeting something hard: instead of letting the rigid bodies
    // bounce, switch that contact off and let the metal take the blow.
    void crashes(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& m, JPH::ContactSettings& settings) {
        for (const bool first : {true, false}) {
            const JPH::Body &car = first ? a : b, &other = first ? b : a;
            if (car.GetObjectLayer() != layer::Vehicle || (other.GetObjectLayer() != layer::Static && other.GetObjectLayer() != layer::Vehicle)) continue;
            const auto found = cars->find(car.GetID().GetIndexAndSequenceNumber());
            if (found == cars->end() || !found->second.crumple) continue;
            if (car.GetShape()->GetSubShapeUserData(first ? m.mSubShapeID1 : m.mSubShapeID2) == 0) continue;  // the rigid cabin
            const JPH::RVec3 at = m.GetWorldSpaceContactPointOn1(0);
            const float closing = std::fabs((b.GetPointVelocity(at) - a.GetPointVelocity(at)).Dot(m.mWorldSpaceNormal));
            Bodywork& w = found->second;
            const float limit = w.model->crashSpeed;
            if (!w.metal->awake() && closing < limit) continue;
            settings.mIsSensor = true;
            if (closing >= limit) w.metal->wake();
            for (JPH::uint i = 0; i < m.mRelativeContactPointsOn1.size() && w.hits.size() < 48; ++i)
                w.hits.push_back(fromJolt(car.GetRotation().Conjugated() * JPH::Vec3(m.GetWorldSpaceContactPointOn1(i) - car.GetPosition())));
        }
    }
    void OnContactPersisted(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& m, JPH::ContactSettings& settings) override {
        crashes(a, b, m, settings);
    }
    void OnContactAdded(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& m, JPH::ContactSettings& settings) override {
        crashes(a, b, m, settings);
        const JPH::RVec3 at = m.GetWorldSpaceContactPointOn1(0);
        const float speed = std::fabs((b.GetPointVelocity(at) - a.GetPointVelocity(at)).Dot(m.mWorldSpaceNormal));
        if (speed < 0.35f || knocks.size() > 64) return;
        for (const JPH::Body* body : {&a, &b})
            if (body->GetObjectLayer() == layer::Moving || body->GetObjectLayer() == layer::Pocket || body->GetObjectLayer() == layer::Held || body->GetObjectLayer() == layer::Vehicle)
                knocks.push_back({body->GetID().GetIndexAndSequenceNumber(), fromJolt(JPH::Vec3(at)), speed,
                                  fromJolt(m.mWorldSpaceNormal) * (body == &a ? -1.0f : 1.0f), weight(body == &a ? b : a, *body)});
    }
};

// Jolt turns both front wheels equally; real steering linkages do not.
class JeepController final : public JPH::WheeledVehicleController {
public:
    using JPH::WheeledVehicleController::WheeledVehicleController;

protected:
    void PreCollide(float dt, JPH::PhysicsSystem& system) override {
        JPH::WheeledVehicleController::PreCollide(dt, system);
        for (int i = 0; i < 2; ++i) mConstraint.GetWheel(JPH::uint(i))->SetSteerAngle(jeep::roadAngle(i, GetRightInput()));
    }
};
class JeepControllerSettings final : public JPH::WheeledVehicleControllerSettings {
public:
    JPH::VehicleController* ConstructController(JPH::VehicleConstraint& constraint) const override {
        return new JeepController(*this, constraint);
    }
};

// A real tank of this kind has no steps in its drive: each track runs at whatever speed
// the driver asks for. So there is no gearbox here either, which would only jerk.
class TankController final : public JPH::TrackedVehicleController {
public:
    using JPH::TrackedVehicleController::TrackedVehicleController;
    float wanted[2] = {};  // metres per second

protected:
    void PostCollide(float dt, JPH::PhysicsSystem& system) override {
        JPH::TrackedVehicleController::PostCollide(dt, system);
        for (int side = 0; side < 2; ++side) {
            mTracks[side].mAngularVelocity = wanted[side] / tank::kEndRadius;
            for (JPH::uint w : mTracks[side].mWheels) static_cast<JPH::WheelTV*>(mConstraint.GetWheel(w))->CalculateAngularVelocity(mConstraint);
        }
    }
    // Each wheel pushes the hull towards the speed of its track, as hard as it grips and no harder.
    bool SolveLongitudinalAndLateralConstraints(float) override {
        bool pushed = false;
        int down = 0;
        for (const JPH::Wheel* w : mConstraint.GetWheels()) down += w->HasContact();
        const float share = tank::kMass * 0.6f / float(std::max(down, 1));
        for (JPH::Wheel* base : mConstraint.GetWheels()) {
            if (!base->HasContact()) continue;
            auto* w = static_cast<JPH::WheelTV*>(base);
            const float slip = (mConstraint.GetVehicleBody()->GetPointVelocity(w->GetContactPosition()) - w->GetContactPointVelocity()).Dot(w->GetContactLongitudinal());
            const float steep = w->GetContactNormal().GetY() < 0.6f ? 0.08f : 1.0f;  // it does not drive up walls
            const float grip = steep * w->mCombinedLongitudinalFriction * w->GetSuspensionLambda(), hold = w->mCombinedLateralFriction * w->GetSuspensionLambda();
            const float impulse = clampf(w->GetLongitudinalLambda() + (wanted[w->mTrackIndex] - slip) * share, -grip, grip);
            pushed |= w->SolveLongitudinalConstraintPart(mConstraint, impulse, impulse);
            pushed |= w->SolveLateralConstraintPart(mConstraint, -hold, hold);
        }
        return pushed;
    }
};
class TankControllerSettings final : public JPH::TrackedVehicleControllerSettings {
public:
    JPH::VehicleController* ConstructController(JPH::VehicleConstraint& constraint) const override { return new TankController(*this, constraint); }
};

// Tracks do not climb onto a car that is about to be flat. flatten() gives the jolt instead.
class TrackGround final : public JPH::BodyFilter {
public:
    const std::set<BodyId>* crushable = nullptr;
    JPH::BodyID own;
    bool ShouldCollide(const JPH::BodyID& id) const override { return id != own && !crushable->count(id.GetIndexAndSequenceNumber()); }
};

struct PhysicsWorld::Impl {
    std::shared_ptr<const Map> map;
    std::map<BodyId, JPH::Ref<JPH::VehicleConstraint>> cars;
    std::map<BodyId, std::array<float, 4>> tyres;
    std::map<BodyId, Bodywork> metal;
    std::set<BodyId> guns, pocket, crushable;
    BodyId tank = kNoBody;
    TrackGround trackGround;
    float crumpleTime = 0;
    uint32_t crumpleTurn = 0;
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

    static JPH::RefConst<JPH::Shape> hullShape(const CarModel& model, const SoftBody& metal, bool wheels);
    void unbury(JPH::Body& body, const Bodywork& work);
    void crumple(float dt);
    void refit(BodyId id);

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
    w.phases.MapObjectToBroadPhaseLayer(layer::Vehicle, phase::Moving);
    w.phases.MapObjectToBroadPhaseLayer(layer::Ghost, phase::Moving);
    w.phases.MapObjectToBroadPhaseLayer(layer::Pocket, phase::Moving);
    w.phases.MapObjectToBroadPhaseLayer(layer::Tracks, phase::Moving);  // no body is in this: it is what tracks feel for
    w.pairs.EnableCollision(layer::Tracks, layer::Static);
    w.pairs.EnableCollision(layer::Tracks, layer::Vehicle);
    w.pairs.EnableCollision(layer::Pocket, layer::Static);
    w.pairs.EnableCollision(layer::Pocket, layer::Moving);
    w.pairs.EnableCollision(layer::Pocket, layer::Vehicle);
    w.pairs.EnableCollision(layer::Vehicle, layer::Static);
    w.pairs.EnableCollision(layer::Vehicle, layer::Moving);
    w.pairs.EnableCollision(layer::Vehicle, layer::Walker);
    w.pairs.EnableCollision(layer::Vehicle, layer::Vehicle);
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
    w.knocks.cars = &w.metal;
    w.knocks.crushable = &w.crushable;
    w.system.SetContactListener(&w.knocks);
}

PhysicsWorld::~PhysicsWorld() {
    for (auto& [id, car] : impl_->cars) {
        impl_->system.RemoveStepListener(car);
        impl_->system.RemoveConstraint(car);
    }
}

struct PhysicsWorld::Map {
    JPH::RefConst<JPH::Shape> boxes, land;
};

std::shared_ptr<const PhysicsWorld::Map> PhysicsWorld::makeMap(const std::vector<Solid>& solids, const CountryHills& land) {
    startJoltOnce();
    auto map = std::make_shared<Map>();
    JPH::StaticCompoundShapeSettings parts;
    const auto add = [&](Vec3 lo, Vec3 hi) {
        const Vec3 half = (hi - lo) * 0.5f;
        const float rounding = std::min(0.02f, 0.3f * std::min({half.x, half.y, half.z}));
        parts.AddShape(toJolt((lo + hi) * 0.5f), JPH::Quat::sIdentity(), new JPH::BoxShape(toJolt(half), rounding));
    };
    // Flat ground on both sides of the river, and the river's bed.
    add({-1000, -4, -1000}, {1000, 0, kRiverZ - kRiverHalf});
    add({-1000, -4, kRiverZ + kRiverHalf}, {1000, 0, 1000});
    add({-1000, -4, kRiverZ - kRiverHalf}, {1000, kRiverBed, kRiverZ + kRiverHalf});
    for (const Solid& s : solids) add(s.lo, s.hi);
    map->boxes = parts.Create().Get();

    // Everything that slopes: river banks and hills.
    JPH::VertexList vertices;
    for (Vec3 p : land.points) vertices.push_back({p.x, p.y, p.z});
    JPH::IndexedTriangleList list;
    for (size_t i = 0; i + 2 < land.triangles.size(); i += 3) {
        const uint32_t a = land.triangles[i], b = land.triangles[i + 1], c = land.triangles[i + 2];
        const auto flatHere = [&](uint32_t k) { return std::fabs(land.points[k].y) < 0.03f || land.points[k].y < kRiverBed + 0.01f; };
        const bool level = std::fabs(land.points[a].y - land.points[b].y) + std::fabs(land.points[a].y - land.points[c].y) < 0.001f;
        if (!(level && flatHere(a))) list.push_back({a, b, c, 0});
    }
    JPH::MeshShapeSettings mesh(std::move(vertices), std::move(list));
    mesh.Sanitize();
    map->land = mesh.Create().Get();
    return map;
}

void PhysicsWorld::addMap(const std::shared_ptr<const Map>& map) {
    impl_->map = map;
    for (const JPH::Shape* shape : {map->boxes.GetPtr(), map->land.GetPtr()}) {
        JPH::BodyCreationSettings s(shape, JPH::Vec3::sZero(), JPH::Quat::sIdentity(), JPH::EMotionType::Static, layer::Static);
        s.mFriction = 0.8f;
        impl_->bodies().CreateAndAddBody(s, JPH::EActivation::DontActivate);
    }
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
    if (const auto car = impl_->cars.find(id); car != impl_->cars.end()) {
        const bool on = gravity;
        if (car->second->GetEnabled() == on) return;
        car->second->SetEnabled(on);
        impl_->bodies().SetGravityFactor(body, on ? 1.0f : 0.0f);
        impl_->bodies().ActivateBody(body);
        return;
    }
    const JPH::ObjectLayer wanted = held ? (impl_->guns.count(id) ? layer::Ghost : layer::Held) : impl_->pocket.count(id) ? layer::Pocket : layer::Moving;
    if (!impl_->metal.count(id) && impl_->bodies().GetObjectLayer(body) != wanted) impl_->bodies().SetObjectLayer(body, wanted);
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

void PhysicsWorld::placeMoving(BodyId id, Pose pose, Vec3 linear, Vec3 angular) {
    const bool moving = length(linear) + length(angular) > 0.02f;
    impl_->bodies().SetPositionAndRotationWhenChanged(JPH::BodyID(id), toJolt(pose.position), toJolt(pose.rotation),
                                                      moving ? JPH::EActivation::Activate : JPH::EActivation::DontActivate);
    if (moving || !asleep(id)) setVelocity(id, linear, angular);
}

// ---------------------------------------------------------------- bodywork

JPH::RefConst<JPH::Shape> PhysicsWorld::Impl::hullShape(const CarModel& model, const SoftBody& metal, bool wheels) {
    JPH::StaticCompoundShapeSettings parts;
    JPH::uint32 n = 0;
    for (const CarModel::HullBox& h : model.fittedHull(metal)) {
        const Vec3 half = (h.hi - h.lo) * 0.5f;
        JPH::Ref<JPH::BoxShape> box = new JPH::BoxShape(toJolt(half), std::min(0.02f, 0.4f * std::min({half.x, half.y, half.z})));
        box->SetUserData(h.face < 0 ? 0 : 1);  // tells the contact listener which parts are soft
        parts.AddShape(toJolt((h.lo + h.hi) * 0.5f), JPH::Quat::sIdentity(), box, n++);
    }
    if (wheels)
        for (const Vec3& c : model.wheels) {
            const float r = model.wheelRadius(metal, c);
            parts.AddShape(JPH::Vec3(c.x, r, c.z), JPH::Quat::sRotation(JPH::Vec3::sAxisZ(), 0.5f * JPH::JPH_PI), new JPH::CylinderShape(0.09f, r, 0.02f), n++);
        }
    const JPH::RefConst<JPH::Shape> body = parts.Create().Get();
    // The balance point stays put however the metal bends.
    return JPH::OffsetCenterOfMassShapeSettings(toJolt(model.centre) - body->GetCenterOfMass(), body).Create().Get();
}

// The boxes other things bump into follow the crushed metal.
void PhysicsWorld::Impl::refit(BodyId id) {
    const Bodywork& w = metal.at(id);
    bodies().SetShape(JPH::BodyID(id), hullShape(*w.model, *w.metal, !cars.count(id) && !w.model->helicopter), false, JPH::EActivation::Activate);
}

static BodyId addWreckable(const CarModel& model, Pose pose, JPH::BodyInterface& bodies, std::map<BodyId, Bodywork>& metal, JPH::RefConst<JPH::Shape> shape, float friction, float damping, std::unique_ptr<SoftBody> soft) {
    Bodywork work;
    work.model = &model;
    work.metal = std::move(soft);
    JPH::BodyCreationSettings s(shape, toJolt(pose.position), toJolt(pose.rotation), JPH::EMotionType::Dynamic, layer::Vehicle);
    s.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
    s.mMassPropertiesOverride.mMass = model.mass;
    s.mFriction = friction;
    s.mAngularDamping = damping;
    s.mMaxLinearVelocity = 120;
    if (model.helicopter) s.mLinearDamping = 0;  // physics/helicopter.cpp works out its drag
    const BodyId id = bodies.CreateAndAddBody(s, JPH::EActivation::DontActivate).GetIndexAndSequenceNumber();
    metal[id] = std::move(work);
    return id;
}

BodyId PhysicsWorld::addSedan(Pose pose) {
    auto soft = std::make_unique<SoftBody>(sedanModel().cage);
    const auto shape = Impl::hullShape(sedanModel(), *soft, true);
    return addWreckable(sedanModel(), pose, impl_->bodies(), impl_->metal, shape, 0.60f, 0.25f, std::move(soft));
}

BodyId PhysicsWorld::addHelicopter(Pose pose) {
    auto soft = std::make_unique<SoftBody>(heliModel().cage);
    const auto shape = Impl::hullShape(heliModel(), *soft, false);
    return addWreckable(heliModel(), pose, impl_->bodies(), impl_->metal, shape, 0.70f, 0.10f, std::move(soft));
}

void PhysicsWorld::setCrumple(BodyId id, bool on) {
    Bodywork& w = impl_->metal.at(id);
    if (w.crumple == on) return;
    w.crumple = on;
    if (!on && w.metal->awake()) { w.metal->rest(); impl_->refit(id); }
}
const SoftBody& PhysicsWorld::metal(BodyId id) const { return *impl_->metal.at(id).metal; }
const CarModel& PhysicsWorld::carModel(BodyId id) const { return *impl_->metal.at(id).model; }
void PhysicsWorld::setMetal(BodyId id, const std::vector<Vec3>& moved) {
    impl_->metal.at(id).metal->setShape(moved);
    impl_->refit(id);
}
void PhysicsWorld::mendMetal(BodyId id, float amount) {
    impl_->metal.at(id).metal->mend(amount);
    impl_->refit(id);
}
float PhysicsWorld::metalDistance(BodyId id, Vec3 from) const {
    const SoftBody& metal = *impl_->metal.at(id).metal;
    const Vec3 p = (inverse(pose(id)) * Pose{from, {}}).position;
    float least = 1e18f;
    for (size_t i = 0; i < metal.cage().nodes.size(); ++i) { const Vec3 d = metal.node(i) - p; least = std::min(least, dot(d, d)); }
    return std::sqrt(least);
}

void PhysicsWorld::dent(BodyId id, Vec3 from, float deep) {
    SoftBody& metal = *impl_->metal.at(id).metal;
    if (deep < 0.01f) return;
    const Vec3 p = (inverse(pose(id)) * Pose{from, {}}).position;
    const float near = metalDistance(id, from);
    constexpr float kWide = 1.5f, kMost = 0.85f;
    std::vector<Vec3> moved(metal.cage().nodes.size());
    for (size_t i = 0; i < moved.size(); ++i) {
        moved[i] = metal.moved(i);
        if (metal.cage().nodes[i].inverseMass == 0) continue;
        const Vec3 way = metal.node(i) - p;
        const float far = length(way), share = clampf(1 - (far - near) / kWide, 0, 1);
        if (share <= 0) continue;
        // Away from the blast. Right on top of it, straight into the car.
        const Vec3 in = far > 0.25f ? way * (1 / far) : normalize(impl_->metal.at(id).model->centre - metal.node(i));
        moved[i] = moved[i] + in * (deep * smooth01(share));
        if (const float total = length(moved[i]); total > kMost) moved[i] = moved[i] * (kMost / total);
    }
    setMetal(id, moved);
}

float PhysicsWorld::crumpleMicroseconds() const { return impl_->crumpleTime; }

// A floor pan crushed up into the cabin leaves nothing below to rest on, and the wreck
// would sink into the street. The middle of the cabin never goes under the ground.
void PhysicsWorld::Impl::unbury(JPH::Body& body, const Bodywork& work) {
    const Pose car{fromJolt(JPH::Vec3(body.GetPosition())), fromJolt(body.GetRotation())};
    const Vec3 middle = (car * Pose{(work.model->coreLo + work.model->coreHi) * 0.5f, {}}).position;
    constexpr float kAbove = 1.5f, kKeep = 0.30f;
    const JPH::RRayCast down(toJolt(middle + Vec3{0, kAbove, 0}), JPH::Vec3(0, -(kAbove + kKeep), 0));
    JPH::RayCastResult hit;
    if (!system.GetNarrowPhaseQuery().CastRay(down, hit, JPH::SpecifiedBroadPhaseLayerFilter(phase::Static)) || hit.mFraction < 0.02f) return;
    const float deep = kKeep - (hit.mFraction * (kAbove + kKeep) - kAbove);
    if (deep <= 0.002f) return;
    body.SetPositionAndRotationInternal(body.GetPosition() + JPH::Vec3(0, std::min(deep, 0.08f), 0), body.GetRotation());
    JPH::Vec3 v = body.GetLinearVelocity();
    if (v.GetY() < 0) body.SetLinearVelocity(JPH::Vec3(v.GetX() * 0.97f, v.GetY() * 0.2f, v.GetZ() * 0.97f));
}

// After the ordinary physics step: let the metal of every crashing car take its
// share of what just happened, and slow the cars down by as much force as it gave.
void PhysicsWorld::Impl::crumple(float dt) {
    const auto began = std::chrono::steady_clock::now();
    bool any = false;
    JPH::SphereShape probe(0.09f);
    probe.SetEmbedded();
    std::set<BodyId> done;
    std::vector<BodyId> order;
    for (const auto& [id, work] : metal) order.push_back(id);
    if (crumpleTurn++ & 1) std::reverse(order.begin(), order.end());  // nobody always goes first
    for (const BodyId id : order) {
        Bodywork& work = metal.at(id);
        const std::vector<Vec3> hits = std::exchange(work.hits, {});
        JPH::Body* body = system.GetBodyLockInterfaceNoLock().TryGetBody(JPH::BodyID(id));
        if (!body) continue;
        if (body->IsActive() && body->IsDynamic()) unbury(*body, work);
        if (!work.crumple || !work.metal->awake()) continue;
        any = true;
        const Pose car{fromJolt(JPH::Vec3(body->GetPosition())), fromJolt(body->GetRotation())};
        const Quat toLocal = conjugate(car.rotation);
        const JPH::MotionProperties& mp = *body->GetMotionProperties();
        const JPH::Mat44 inertia = mp.GetInverseInertiaForRotation(JPH::Mat44::sIdentity());
        Chassis chassis;
        chassis.velocity = rotate(toLocal, fromJolt(body->GetLinearVelocity()));
        chassis.spin = rotate(toLocal, fromJolt(body->GetAngularVelocity()));
        chassis.centre = work.model->centre;
        chassis.inverseMass = mp.GetInverseMass();
        chassis.inverseInertia = {inertia(0, 0), inertia(1, 1), inertia(2, 2)};

        // Feel for surfaces: from inside the cabin out through every node near a hit.
        std::vector<SoftContact> contacts;
        std::vector<JPH::BodyID> others;
        std::vector<bool> mates;  // is the other one crumpling too?
        size_t shared = 0;
        const auto& nodes = work.metal->cage().nodes;
        const float reach = 0.10f + length(chassis.velocity) * dt;
        const JPH::IgnoreSingleBodyFilter notSelf{JPH::BodyID(id)};
        for (size_t i = 0; i < nodes.size(); ++i) {
            if (!nodes[i].outside || nodes[i].inverseMass == 0) continue;
            const Vec3 p = work.metal->node(i);
            bool near = false;
            for (const Vec3& hit : hits) near |= dot(hit - p, hit - p) < 1.0f || dot(hit - nodes[i].rest, hit - nodes[i].rest) < 0.5f;
            if (!near) continue;
            const Vec3 lo = work.model->coreLo, hi = work.model->coreHi;
            const Vec3 from{clampf(p.x, lo.x, hi.x), clampf(p.y, lo.y, hi.y), clampf(p.z, lo.z, hi.z)};
            const Vec3 out = p - from;
            const float far = length(out);
            if (far < 0.02f) continue;
            const Vec3 cast = rotate(car.rotation, out * ((far + reach) / far));
            const JPH::RShapeCast shot(&probe, JPH::Vec3::sReplicate(1), JPH::RMat44::sTranslation(toJolt((car * Pose{from, {}}).position)), toJolt(cast));
            JPH::ShapeCastSettings settings;
            JPH::ClosestHitCollisionCollector<JPH::CastShapeCollector> hit;
            system.GetNarrowPhaseQuery().CastShape(shot, settings, JPH::RVec3::sZero(), hit, {}, CrashSurfaces(), notSelf);
            if (!hit.HadHit() || hit.mHit.mFraction <= 0) continue;
            const Vec3 normal = fromJolt(-hit.mHit.mPenetrationAxis.NormalizedOr(JPH::Vec3::sAxisY()));
            SoftContact c;
            c.node = uint16_t(i);
            c.normal = rotate(toLocal, normal);
            Vec3 at = fromJolt(JPH::Vec3(hit.mHit.mContactPointOn2));
            const JPH::Body* other = system.GetBodyLockInterfaceNoLock().TryGetBody(hit.mHit.mBodyID2);
            if (other && other->IsDynamic()) {
                size_t k = 0;
                while (k < others.size() && others[k] != other->GetID()) ++k;
                if (k == others.size()) { others.push_back(other->GetID()); mates.push_back(false); }
                c.other = int(k);
                c.velocity = rotate(toLocal, fromJolt(other->GetPointVelocity(toJolt(at))));
                // Its metal may already be pushed in further than its box.
                const auto theirs = metal.find(other->GetID().GetIndexAndSequenceNumber());
                if (theirs != metal.end() && theirs->second.metal->awake()) {
                    const Bodywork& t = theirs->second;
                    if (t.crumple) { mates[k] = true; ++shared; }
                    const Pose them{fromJolt(JPH::Vec3(other->GetPosition())), fromJolt(other->GetRotation())};
                    const Vec3 gone = rotate(them.rotation, movedAt(*t.metal, t.model->bind((inverse(them) * Pose{at, {}}).position)));
                    at = at + normal * std::min(0.0f, dot(gone, normal));
                    // Metal against metal: the first car takes half, the other meets it there.
                    const float deep = -dot((car * Pose{p, {}}).position - at, normal);
                    if (t.crumple && deep > 0 && !done.count(theirs->first)) at = at - normal * (0.5f * deep);
                }
            }
            c.point = (inverse(car) * Pose{at, {}}).position;
            // The ordinary step has already moved the car. Start from where it was.
            c.point = c.point - (c.velocity - chassis.velocityAt(c.point)) * dt;
            contacts.push_back(c);
        }
        std::vector<SoftPush> pushes(others.size());
        // Between two crumpling cars there is one force, which each of them works
        // out for itself. Each counts for half, or the blow would land twice.
        const float own = contacts.empty() ? 1.0f : 1.0f - 0.5f * float(shared) / float(contacts.size());
        const Vec3 velocity = chassis.velocity, spin = chassis.spin;
        Vec3 away;
        for (const SoftContact& c : contacts) if (c.other < 0) away = away + c.normal;
        work.metal->step(dt, chassis, std::move(contacts), &pushes);
        if (length(away) > 0.5f) {  // crushed metal gives little back
            away = normalize(away);
            work.approach = std::max(work.approach, -dot(velocity, away));
            const float leaving = dot(chassis.velocity, away), most = 0.18f * work.approach + 0.3f;
            if (leaving > most) chassis.velocity = chassis.velocity - away * (leaving - std::max(most, std::min(leaving, dot(velocity, away))));
        }
        chassis.velocity = mix(velocity, chassis.velocity, own);
        chassis.spin = mix(spin, chassis.spin, own);
        body->SetLinearVelocity(toJolt(rotate(car.rotation, chassis.velocity)));
        body->SetAngularVelocity(toJolt(rotate(car.rotation, chassis.spin)));
        bodies().ActivateBody(JPH::BodyID(id));
        for (size_t k = 0; k < others.size(); ++k) {
            JPH::Body* other = system.GetBodyLockInterfaceNoLock().TryGetBody(others[k]);
            const float part = mates[k] ? 0.5f : 1.0f;
            const Vec3 impulse = rotate(car.rotation, pushes[k].impulse * part), twist = rotate(car.rotation, pushes[k].twist * part);
            if (!other || length(impulse) < 0.01f) continue;
            bodies().ActivateBody(others[k]);
            const Vec3 arm = fromJolt(JPH::Vec3(other->GetCenterOfMassPosition())) - car.position;
            const JPH::MotionProperties& theirs = *other->GetMotionProperties();
            other->SetLinearVelocity(other->GetLinearVelocity() + toJolt(impulse * theirs.GetInverseMass()));
            other->SetAngularVelocityClamped(other->GetAngularVelocity() +
                                             theirs.GetInverseInertiaForRotation(JPH::Mat44::sRotation(other->GetRotation())) * toJolt(twist - cross(arm, impulse)));
        }
        if (!work.metal->awake()) { refit(id); work.approach = 0; }
        done.insert(id);
    }
    crumpleTime = any ? std::chrono::duration<float, std::micro>(std::chrono::steady_clock::now() - began).count() : 0;
}

// ----------------------------------------------------------------- the jeep

BodyId PhysicsWorld::addJeep(Pose pose) {
    using namespace JPH;
    Impl& w = *impl_;
    Bodywork work;
    work.model = &jeepModel();
    work.metal = std::make_unique<SoftBody>(work.model->cage);
    const RefConst<Shape> shape = Impl::hullShape(*work.model, *work.metal, false);

    BodyCreationSettings s(shape, toJolt(pose.position), toJolt(pose.rotation), EMotionType::Dynamic, layer::Vehicle);
    s.mOverrideMassProperties = EOverrideMassProperties::CalculateInertia;
    s.mMassPropertiesOverride.mMass = jeep::kMass;
    s.mFriction = 0.4f;
    s.mLinearDamping = 0.02f;
    Body* chassis = w.bodies().CreateBody(s);
    w.bodies().AddBody(chassis->GetID(), EActivation::Activate);

    VehicleConstraintSettings car;
    car.mUp = JPH::Vec3(0, 1, 0);
    car.mForward = JPH::Vec3(0, 0, -1);
    for (int i = 0; i < 4; ++i) {
        auto* wheel = new WheelSettingsWV;
        wheel->mPosition = toJolt(jeep::wheelTop(i));
        wheel->mWheelForward = JPH::Vec3(0, 0, -1);
        wheel->mRadius = jeep::kWheelRadius;
        wheel->mWidth = jeep::kWheelWidth;
        wheel->mSuspensionMinLength = jeep::kSpringMin;
        wheel->mSuspensionMaxLength = jeep::kSpringMax;
        wheel->mSuspensionSpring = SpringSettings(ESpringMode::FrequencyAndDamping, i < 2 ? 1.65f : 1.80f, 0.42f);
        wheel->mInertia = 1.9f;
        wheel->mMaxSteerAngle = i < 2 ? jeep::kMaxRoadAngle : 0.0f;
        wheel->mMaxBrakeTorque = i < 2 ? 2100.0f : 1300.0f;  // weight shifts forward when braking
        wheel->mMaxHandBrakeTorque = i < 2 ? 0.0f : 3500.0f;
        car.mWheels.push_back(wheel);
    }
    auto* drive = new JeepControllerSettings;
    drive->mEngine.mMaxTorque = 300.0f;
    drive->mEngine.mMinRPM = 850.0f;
    drive->mEngine.mMaxRPM = 4800.0f;
    drive->mEngine.mInertia = 0.35f;
    drive->mTransmission.mGearRatios = {3.55f, 2.10f, 1.38f, 1.0f};
    drive->mTransmission.mReverseGearRatios = {-3.4f};
    drive->mTransmission.mSwitchTime = 0.28f;
    drive->mTransmission.mClutchReleaseTime = 0.25f;
    drive->mTransmission.mShiftUpRPM = 3700.0f;
    drive->mTransmission.mShiftDownRPM = 1700.0f;
    drive->mDifferentials.resize(2);
    for (int i = 0; i < 2; ++i) {
        drive->mDifferentials[size_t(i)].mLeftWheel = i * 2;
        drive->mDifferentials[size_t(i)].mRightWheel = i * 2 + 1;
        drive->mDifferentials[size_t(i)].mDifferentialRatio = 4.1f;
        drive->mDifferentials[size_t(i)].mEngineTorqueRatio = 0.5f;
    }
    car.mController = drive;
    car.mAntiRollBars.resize(2);
    for (int i = 0; i < 2; ++i) {
        car.mAntiRollBars[size_t(i)].mLeftWheel = i * 2;
        car.mAntiRollBars[size_t(i)].mRightWheel = i * 2 + 1;
        car.mAntiRollBars[size_t(i)].mStiffness = 1400.0f;
    }
    JPH::Ref<VehicleConstraint> constraint = new VehicleConstraint(*chassis, car);
    constraint->SetVehicleCollisionTester(new VehicleCollisionTesterCastCylinder(layer::Vehicle, 0.06f));
    VehicleConstraint* self = constraint;
    const BodyId id = chassis->GetID().GetIndexAndSequenceNumber();
    std::array<float, 4>* tyres = &(w.tyres[id] = {1, 1, 1, 1});
    constraint->SetCombineFriction([self, tyres](uint wheel, float& along, float& across, const Body&, const SubShapeID&) {
        const Vec3 at = fromJolt(JPH::Vec3(self->GetWheel(wheel)->GetContactPosition()));
        const Surface surface = surfaceAt(at);
        const float grip = (surface == Surface::Grass ? 0.62f : surface == Surface::Dirt ? 0.75f : surface == Surface::Water ? 0.55f : 1.0f) * (*tyres)[wheel];
        along *= grip;
        across *= grip;
    });
    w.system.AddConstraint(constraint);
    w.system.AddStepListener(constraint);
    w.cars[id] = constraint;
    w.metal[id] = std::move(work);
    return id;
}

void PhysicsWorld::drive(BodyId id, float throttle, float steer, float brake, float handbrake) {
    JPH::VehicleConstraint& car = *impl_->cars.at(id);
    static_cast<JPH::WheeledVehicleController*>(car.GetController())->SetDriverInput(throttle, steer, brake, handbrake);
    if (std::fabs(throttle) + std::fabs(steer) > 0.01f) impl_->bodies().ActivateBody(JPH::BodyID(id));
    const float deep = kWaterLevel - pose(id).position.y;  // fording the river takes effort
    if (deep > 0) impl_->bodies().AddForce(JPH::BodyID(id), toJolt(velocity(id) * (-jeep::kMass * 1.1f * std::min(deep, 1.0f))), JPH::EActivation::DontActivate);
}

void PhysicsWorld::setTyreGrip(BodyId id, int wheel, float grip) { impl_->tyres.at(id)[size_t(wheel)] = grip; }

PhysicsWorld::VehicleState PhysicsWorld::vehicle(BodyId id) const {
    const JPH::VehicleConstraint& car = *impl_->cars.at(id);
    const auto* drive = static_cast<const JPH::WheeledVehicleController*>(car.GetController());
    VehicleState s;
    for (int i = 0; i < 4; ++i) {
        const auto* wheel = static_cast<const JPH::WheelWV*>(car.GetWheel(JPH::uint(i)));
        s.spring[i] = wheel->GetSuspensionLength();
        if (!wheel->HasContact()) continue;
        ++s.wheelsDown;
        const float moving = clampf(length(velocity(id)) / 3.0f, 0, 1);  // slip means nothing at a crawl
        const float sideways = clampf((std::fabs(wheel->mLateralSlip) - 0.10f) / 0.25f, 0, 1);
        const float spinning = clampf((std::fabs(wheel->mLongitudinalSlip) - 0.15f) / 0.60f, 0, 1);
        s.slip = std::max(s.slip, std::max(sideways, spinning) * moving);
    }
    s.rpm = drive->GetEngine().GetCurrentRPM();
    s.gear = drive->GetTransmission().GetCurrentGear();
    s.speed = dot(velocity(id), rotate(pose(id).rotation, {0, 0, -1}));
    return s;
}

// -------------------------------------------------------------------- tank

BodyId PhysicsWorld::addTank(Pose pose) {
    using namespace JPH;
    Impl& w = *impl_;
    Bodywork work;
    work.model = &tankModel();
    work.metal = std::make_unique<SoftBody>(work.model->cage);
    const RefConst<Shape> shape = Impl::hullShape(*work.model, *work.metal, false);

    BodyCreationSettings s(shape, toJolt(pose.position), toJolt(pose.rotation), EMotionType::Dynamic, layer::Vehicle);
    s.mOverrideMassProperties = EOverrideMassProperties::CalculateInertia;
    s.mMassPropertiesOverride.mMass = tank::kMass;
    s.mFriction = 0.35f;
    s.mLinearDamping = 0.03f;
    s.mAngularDamping = 0.15f;
    Body* hull = w.bodies().CreateBody(s);
    w.bodies().AddBody(hull->GetID(), EActivation::Activate);

    VehicleConstraintSettings car;
    car.mUp = JPH::Vec3(0, 1, 0);
    car.mForward = JPH::Vec3(0, 0, -1);
    auto* drive = new TankControllerSettings;
    for (int side = 0; side < 2; ++side) {
        VehicleTrackSettings& track = drive->mTracks[side];
        track.mDrivenWheel = uint(car.mWheels.size()) + uint(tank::kWheels - 1);
        for (int i = 0; i < tank::kWheels; ++i) {
            const bool end = i == 0 || i == tank::kWheels - 1;
            auto* wheel = new WheelSettingsTV;
            wheel->mPosition = toJolt(tank::wheelTop(side, i));
            wheel->mWheelForward = JPH::Vec3(0, 0, -1);
            wheel->mRadius = end ? tank::kEndRadius : tank::kWheelRadius;
            wheel->mWidth = tank::kTrackWidth;
            wheel->mSuspensionMinLength = tank::kSpringMin;
            wheel->mSuspensionMaxLength = end ? tank::kSpringMin : tank::kSpringMax;
            wheel->mSuspensionSpring = SpringSettings(ESpringMode::FrequencyAndDamping, 1.55f, 0.90f);
            wheel->mLongitudinalFriction = 1.35f;
            wheel->mLateralFriction = 0.85f;
            track.mWheels.push_back(uint(car.mWheels.size()));
            car.mWheels.push_back(wheel);
        }
        track.mInertia = 12.0f;
        track.mMaxBrakeTorque = 22000.0f;
        track.mAngularDamping = 0.6f;
    }
    drive->mTransmission.mMode = ETransmissionMode::Manual;  // and never put into gear
    car.mController = drive;
    JPH::Ref<VehicleConstraint> constraint = new VehicleConstraint(*hull, car);
    w.trackGround.crushable = &w.crushable;
    w.trackGround.own = hull->GetID();
    auto* tester = new VehicleCollisionTesterCastCylinder(layer::Tracks, 0.06f);
    tester->SetBodyFilter(&w.trackGround);
    constraint->SetVehicleCollisionTester(tester);
    VehicleConstraint* self = constraint;
    constraint->SetCombineFriction([self](uint wheel, float& along, float& across, const Body&, const SubShapeID&) {
        const Surface surface = surfaceAt(fromJolt(JPH::Vec3(self->GetWheel(wheel)->GetContactPosition())));
        const float grip = surface == Surface::Grass || surface == Surface::Dirt ? 0.85f : surface == Surface::Water ? 0.65f : 1.0f;
        along *= grip;
        across *= grip;
    });
    w.system.AddConstraint(constraint);
    w.system.AddStepListener(constraint);
    const BodyId id = hull->GetID().GetIndexAndSequenceNumber();
    w.cars[id] = constraint;
    w.metal[id] = std::move(work);
    w.tank = w.knocks.tank = id;
    return id;
}

void PhysicsWorld::driveTracks(BodyId id, float left, float right) {
    JPH::VehicleConstraint& car = *impl_->cars.at(id);
    auto* drive = static_cast<TankController*>(car.GetController());
    drive->wanted[0] = left;
    drive->wanted[1] = right;
    drive->SetDriverInput(0, 1, 1, 0);
    if (std::fabs(left) + std::fabs(right) > 0.01f) impl_->bodies().ActivateBody(JPH::BodyID(id));
    const float deep = kWaterLevel - pose(id).position.y;
    if (deep > 0) impl_->bodies().AddForce(JPH::BodyID(id), toJolt(velocity(id) * (-tank::kMass * 0.5f * std::min(deep, 1.0f))), JPH::EActivation::DontActivate);
}

PhysicsWorld::TrackState PhysicsWorld::tracks(BodyId id) const {
    const JPH::VehicleConstraint& car = *impl_->cars.at(id);
    const auto* drive = static_cast<const JPH::TrackedVehicleController*>(car.GetController());
    TrackState s;
    for (int side = 0; side < 2; ++side) {
        s.speed[side] = drive->GetTracks()[side].mAngularVelocity * tank::kEndRadius;
        for (int i = 0; i < tank::kWheels; ++i) {
            const JPH::Wheel* wheel = car.GetWheel(JPH::uint(side * tank::kWheels + i));
            s.spring[side][i] = wheel->GetSuspensionLength();
            s.down |= wheel->HasContact();
        }
    }
    return s;
}

void PhysicsWorld::setCrushable(BodyId car, bool on) {
    if (on) impl_->crushable.insert(car);
    else impl_->crushable.erase(car);
}

float PhysicsWorld::flatten(BodyId car, BodyId tank, float dt) {
    if (!impl_->crushable.count(car) || length(velocity(tank)) + length(spin(tank)) < 0.15f) return 0;
    SoftBody& metal = *impl_->metal.at(car).metal;
    const Pose over = pose(tank), toTank = inverse(over), under = pose(car);
    const Vec3 between = (toTank * under).position;
    const float reach = impl_->metal.at(car).model->length * 0.5f + 0.9f;
    if (std::fabs(between.x) > tank::kHalfWide + reach || std::fabs(between.z) > tank::kHalfLong + reach || std::fabs(between.y) > 2.5f) return 0;
    const Pose toCar = inverse(under);
    std::vector<Vec3> moved(metal.cage().nodes.size());
    float gave = 0;
    bool inside = false;
    Vec3 where;
    for (size_t i = 0; i < moved.size(); ++i) {
        moved[i] = metal.moved(i);
        Vec3 p = (toTank * under * Pose{metal.node(i), {}}).position;
        const float ahead = tank::kHalfLong + 0.10f - std::fabs(p.z);  // from either end inward
        if (std::fabs(p.x) > tank::kHalfWide || ahead < 0 || p.y < 0) continue;
        // The tracks come down at a slant in front. Between them, the belly.
        const float low = std::fabs(p.x) > tank::kHalfTrack - tank::kTrackWidth * 0.5f - 0.05f ? 0.20f : 0.36f;
        const float most = mixf(1.05f, low, clampf(ahead / 0.85f, 0, 1));
        inside = true;
        if (p.y <= most) continue;
        const float down = std::min(p.y - most, 9.0f * dt);
        p.y -= down;
        p.x = std::copysign(std::min(std::fabs(p.x) + 0.10f * down, std::max(std::fabs(p.x), tank::kHalfWide - 0.02f)), p.x);  // squeezed out sideways
        const Vec3 now = (toCar * over * Pose{p, {}}).position;
        const Vec3 was = moved[i];
        moved[i] = now - metal.cage().nodes[i].rest;
        if (const float far = length(moved[i]); far > 1.12f) moved[i] = moved[i] * (1.12f / far);
        const float really = length(moved[i] - was);  // nothing, once it cannot go any further
        if (really < 0.003f) { moved[i] = was; continue; }
        gave += really;
        where = where + p * really;
    }
    if (inside) {  // pinned to the ground
        const float hold = std::exp(-7.0f * dt);
        setVelocity(car, velocity(car) * hold, spin(car) * hold);
    }
    if (gave > 0.02f) {
        setMetal(car, moved);
        // It lifts that end of the tank a little, and takes some of its speed.
        const Vec3 v = velocity(tank);
        where = where * (1 / gave);
        where.x *= 0.25f;  // or it would be thrown off its course
        push(tank, (over * Pose{where, {}}).position, Vec3{-v.x * 9.0f, 120.0f, -v.z * 9.0f} * std::min(gave, 6.0f));
    }
    return gave;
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

void PhysicsWorld::passPeople(BodyId id) { impl_->pocket.insert(id); }

BodyId PhysicsWorld::addGun(Vec3 half, Pose pose, float mass) {
    const BodyId id = addBox(half, pose, mass);
    impl_->guns.insert(id);
    return id;
}

PhysicsWorld::Strike PhysicsWorld::bullet(Vec3 from, Vec3 to, BodyId ignore) const {
    Strike s;
    const JPH::RRayCast ray(toJolt(from), toJolt(to - from));
    JPH::RayCastResult hit;
    const JPH::IgnoreSingleBodyFilter others{JPH::BodyID(ignore)};
    if (!impl_->system.GetNarrowPhaseQuery().CastRay(ray, hit, {}, Solids(), others)) return s;
    s.body = hit.mBodyID.GetIndexAndSequenceNumber();
    s.share = hit.mFraction;
    s.position = mix(from, to, hit.mFraction);
    const JPH::Body* body = impl_->system.GetBodyLockInterfaceNoLock().TryGetBody(hit.mBodyID);
    if (body) {
        s.fixed = body->IsStatic();
        s.normal = fromJolt(body->GetWorldSpaceSurfaceNormal(hit.mSubShapeID2, toJolt(s.position)));
        if (dot(s.normal, to - from) > 0) s.normal = s.normal * -1.0f;
    }
    return s;
}

void PhysicsWorld::push(BodyId id, Vec3 at, Vec3 impulse) { impl_->bodies().AddImpulse(JPH::BodyID(id), toJolt(impulse), toJolt(at)); }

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

void PhysicsWorld::step(float dt) {
    impl_->system.Update(dt, 1, &impl_->scratch, &impl_->jobs);
    impl_->crumple(dt);
}

}  // namespace vern
