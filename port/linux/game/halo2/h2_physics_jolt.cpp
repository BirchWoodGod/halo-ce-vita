/*
H2_PHYSICS_JOLT.CPP

h2_physics_jolt.h's C face on Jolt Physics (port/third_party/jolt, MIT, its
LICENSE beside it; the same copy the ragdolls use) for Halo 2 mode's physics:
the props (ragdolls_props.c) and the vehicles' rigid hulls (h2_jolt_hull.c).
A world of its own, apart from the ragdolls' (physics_jolt.cpp): this one is
the game's state on the machine that runs the game. Three layers: the level
(static), the props and hulls (they meet everything), the units (kinematic:
they meet the props only). Jolt's memory hooks, factory and types are
physics_jolt.cpp's, set once for both worlds; its jobs run on the caller's
thread.

The same ABI rule as physics_jolt.h: ints, floats and pointers only.
*/

#include <Jolt/Jolt.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/NarrowPhaseQuery.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "h2_physics_jolt.h"

extern "C" void platform_log(const char *format, ...);
/* (physics_jolt.cpp, Halo 2 mode's builds) Jolt's memory hooks, factory and
types set, once; the hooks' counts */
extern "C" void physics_jolt_h2_register(void);
extern "C" void physics_jolt_h2_memory(unsigned int *now, unsigned int *peak, unsigned int *allocations);

using namespace JPH;

namespace
{

/* ---------- layers */

namespace layers
{
	const ObjectLayer STATIC = 0;
	const ObjectLayer MOVING = 1;
	const ObjectLayer UNIT = 2;
	const uint COUNT = 3;
}

namespace broad
{
	const BroadPhaseLayer STATIC(0);
	const BroadPhaseLayer MOVING(1);
	const uint COUNT = 2;
}

class layer_interface final : public BroadPhaseLayerInterface
{
public:
	uint GetNumBroadPhaseLayers() const override { return broad::COUNT; }
	BroadPhaseLayer GetBroadPhaseLayer(ObjectLayer layer) const override
	{
		return layer == layers::STATIC ? broad::STATIC : broad::MOVING;
	}
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
	const char *GetBroadPhaseLayerName(BroadPhaseLayer layer) const override { return "layer"; }
#endif
};

class object_vs_broad final : public ObjectVsBroadPhaseLayerFilter
{
public:
	bool ShouldCollide(ObjectLayer layer, BroadPhaseLayer broad_layer) const override
	{
		return layer == layers::MOVING || broad_layer == broad::MOVING;
	}
};

class object_vs_object final : public ObjectLayerPairFilter
{
public:
	bool ShouldCollide(ObjectLayer a, ObjectLayer b) const override
	{
		/* (the props and hulls meet everything; the level and the units
		only those) */
		return a == layers::MOVING || b == layers::MOVING;
	}
};

/* (the hulls' contact notes, one step's; a hull body's user data is its slot
+ 1) */
struct hull_notes
{
	h2_physics_jolt_contact contacts[256];
	int count;
	unsigned int touching[2];
	float level_friction = 0.6f, level_restitution = 0.f;
} hull;

/* a Halo 2 prop's shape's material: its own friction and restitution; the
level's as the props see it */
class prop_material final : public PhysicsMaterial
{
public:
	float friction, restitution;
	prop_material(float f, float r) : friction(f), restitution(r) {}
};

struct prop_notes
{
	float level_friction = 0.9f, level_restitution = 0.2f;
} props;

/* (a prop body's user data: this bit) */
const uint64 PROP_BODY = 1ull << 40;

class contacts final : public ContactListener
{
	/* one side's friction and restitution: a prop's shape's own, the level's,
	else the body's */
	static void side_material(const Body &body, const SubShapeID &part, float &friction, float &restitution)
	{
		if (body.GetUserData() & PROP_BODY)
		{
			const prop_material *material = static_cast<const prop_material *>(body.GetShape()->GetMaterial(part));
			if (material && material != PhysicsMaterial::sDefault)
			{
				friction = material->friction;
				restitution = material->restitution;
				return;
			}
		}
		if (body.GetObjectLayer() == layers::STATIC)
		{
			friction = props.level_friction;
			restitution = props.level_restitution;
			return;
		}
		friction = body.GetFriction();
		restitution = body.GetRestitution();
	}
	/* (a prop: the two sides' values combined as the square root of their
	product) */
	static void prop_contact(const Body &a, const Body &b, const ContactManifold &manifold, ContactSettings &settings)
	{
		if (!((a.GetUserData() | b.GetUserData()) & PROP_BODY))
			return;
		float fa, ra, fb, rb;
		side_material(a, manifold.mSubShapeID1, fa, ra);
		side_material(b, manifold.mSubShapeID2, fb, rb);
		settings.mCombinedFriction = sqrtf(fa * fb);
		settings.mCombinedRestitution = sqrtf(ra * rb);
	}
	static void hull_contact(const Body &a, const Body &b, const ContactManifold &manifold, ContactSettings &settings, bool added)
	{
		int slot_a = (int)a.GetUserData() - 1, slot_b = (int)b.GetUserData() - 1;
		bool hull_a = a.GetObjectLayer() == layers::MOVING && slot_a >= 0, hull_b = b.GetObjectLayer() == layers::MOVING && slot_b >= 0;

		if (a.GetUserData() & PROP_BODY)
			hull_a = false;
		if (b.GetUserData() & PROP_BODY)
			hull_b = false;
		if (!hull_a && !hull_b)
			return;
		/* (hull against level: the hull's shape's friction and restitution
		with the level's, the square root of the product) */
		if (hull_a != hull_b && !((a.GetUserData() | b.GetUserData()) & PROP_BODY))
		{
			const Body &one = hull_a ? a : b;

			settings.mCombinedFriction = sqrtf(one.GetFriction() * hull.level_friction);
			settings.mCombinedRestitution = sqrtf(one.GetRestitution() * hull.level_restitution);
		}
		if (hull_a)
			hull.touching[slot_a >> 5] |= 1u << (slot_a & 31);
		if (hull_b)
			hull.touching[slot_b >> 5] |= 1u << (slot_b & 31);
		if (added)
		{
			RVec3 at = manifold.GetWorldSpaceContactPointOn1(0);
			float closing = (a.GetPointVelocity(at) - b.GetPointVelocity(at)).Dot(manifold.mWorldSpaceNormal);

			for (int side = 0; side < 2; side++)
			{
				if (!(side ? hull_b : hull_a) || closing <= 0.f)
					continue;
				int index = hull.count++;

				if (index < (int)(sizeof(hull.contacts) / sizeof(hull.contacts[0])))
				{
					hull.contacts[index].slot = side ? slot_b : slot_a;
					hull.contacts[index].other = (side ? hull_a : hull_b) ? (side ? slot_a : slot_b) : -1;
					hull.contacts[index].speed = closing;
					Vec3 point(at), normal = side ? -manifold.mWorldSpaceNormal : manifold.mWorldSpaceNormal;

					point.StoreFloat3((Float3 *)hull.contacts[index].point);
					normal.StoreFloat3((Float3 *)hull.contacts[index].normal);
				}
			}
		}
	}
public:
	void OnContactAdded(const Body &a, const Body &b, const ContactManifold &manifold, ContactSettings &settings) override
	{
		prop_contact(a, b, manifold, settings);
		hull_contact(a, b, manifold, settings, true);
	}
	void OnContactPersisted(const Body &a, const Body &b, const ContactManifold &manifold, ContactSettings &settings) override
	{
		prop_contact(a, b, manifold, settings);
		hull_contact(a, b, manifold, settings, false);
	}
};

/* ---------- the knobs (read once, at the first world's making):
HALO_JOLT_STEPS collision steps a tick (the game's 30 a second),
HALO_JOLT_VELOCITY_STEPS / HALO_JOLT_POSITION_STEPS the solver's iterations,
HALO_JOLT_SLEEP_VELOCITY / HALO_JOLT_SLEEP_TIME a body's rest */

struct knobs
{
	int collision_steps = 1;
	int velocity_steps = 6;
	int position_steps = 1;
	float sleep_velocity = 0.06f;
	float sleep_time = 0.5f;
	bool read = false;
} knob;

int knob_int(const char *name, int fallback, int low, int high)
{
	const char *value = getenv(name);
	int number;

	if (!value || !*value)
		return fallback;
	number = atoi(value);
	return number < low ? low : number > high ? high : number;
}

void knobs_read(void)
{
	knob.collision_steps = knob_int("HALO_JOLT_STEPS", knob.collision_steps, 1, 8);
	knob.velocity_steps = knob_int("HALO_JOLT_VELOCITY_STEPS", knob.velocity_steps, 1, 30);
	knob.position_steps = knob_int("HALO_JOLT_POSITION_STEPS", knob.position_steps, 0, 10);
	if (getenv("HALO_JOLT_SLEEP_VELOCITY"))
		knob.sleep_velocity = (float)atof(getenv("HALO_JOLT_SLEEP_VELOCITY"));
	if (getenv("HALO_JOLT_SLEEP_TIME"))
		knob.sleep_time = (float)atof(getenv("HALO_JOLT_SLEEP_TIME"));
	knob.read = true;
}


/* (h2_physics_jolt_add_mesh) the last level mesh made, and what it was made
from (mesh_key); h2_physics_jolt_forget_meshes lets it go */
ShapeRefC level_kept;
unsigned long long level_kept_key;

unsigned long long mesh_key(float const *vertices, int vertex_count, int const *triangles, int triangle_count)
{
	unsigned long long key = 1469598103934665603ULL ^ ((unsigned long long)vertex_count << 32) ^ (unsigned)triangle_count;
	uint32 word;

	for (int k = 0; k < 3 * vertex_count; k++)
	{
		std::memcpy(&word, &vertices[k], 4);
		key = (key ^ word) * 1099511628211ULL;
	}
	for (int k = 0; k < 3 * triangle_count; k++)
		key = (key ^ (uint32)triangles[k]) * 1099511628211ULL;
	return key;
}

/* a large mesh is made in spatial pieces of at most this many triangles
under one static compound, so its build never holds the whole at once */
const int MESH_PIECE_TRIANGLES = 4096;

int mesh_piece_triangles(void)
{
	return MESH_PIECE_TRIANGLES;
}

/* the step's temporary memory: a fixed 1 MB, and past it, should a step need
more, its own blocks */
class step_temporary final : public TempAllocator
{
public:
	JPH_OVERRIDE_NEW_DELETE

	explicit step_temporary(uint size) : primary(size) {}

	void *Allocate(uint size) override
	{
		if (size == 0)
			return nullptr;
		if (primary.CanAllocate(size))
			return primary.Allocate(size);
		return AlignedAllocate(size, JPH_RVECTOR_ALIGNMENT);
	}

	void Free(void *address, uint size) override
	{
		if (!address)
			return;
		if (primary.OwnsMemory(address))
			primary.Free(address, size);
		else
			AlignedFree(address);
	}

private:
	TempAllocatorImpl primary;
};

struct world
{
	contacts contact_listener;
	layer_interface layer_map;
	object_vs_broad broad_filter;
	object_vs_object pair_filter;
	PhysicsSystem system;
	step_temporary temporary { 1024 * 1024 };
	JobSystemSingleThreaded jobs { cMaxPhysicsJobs };
	Array<BodyID> bodies;
	Array<bool> added;
	unsigned long long step_us = 0;
	unsigned int steps = 0;
};

world *the_world = nullptr;
unsigned int world_generation = 0;

inline Vec3 vec(float const *v) { return Vec3(v[0], v[1], v[2]); }
inline Quat quat(float const *q) { return Quat(q[0], q[1], q[2], q[3]).Normalized(); }

BodyID body_id(int body)
{
	if (!the_world || body < 0 || body >= (int)the_world->bodies.size())
		return BodyID();
	return the_world->bodies[body];
}

int keep(BodyID id, bool added)
{
	the_world->bodies.push_back(id);
	the_world->added.push_back(added);
	return (int)the_world->bodies.size() - 1;
}

void trace(const char *format, ...)
{
	char line[512];
	va_list arguments;

	va_start(arguments, format);
	vsnprintf(line, sizeof(line), format, arguments);
	va_end(arguments);
	platform_log("h2 jolt: %s", line);
}

}

extern "C" {

int h2_physics_jolt_create(int maximum_bodies, float const gravity[3])
{
	h2_physics_jolt_destroy();
	physics_jolt_h2_register();
	if (!knob.read)
		knobs_read();
	the_world = new world();
	world_generation++;
	/* (pairs and contacts: what a few awake props need, not what every body
	at once might - the contacts' room is taken from the temporary allocator
	each step) */
	the_world->system.Init((uint)maximum_bodies, 0, 4096, 1024,
		the_world->layer_map, the_world->broad_filter, the_world->pair_filter);
	the_world->system.SetGravity(vec(gravity));
	the_world->system.SetContactListener(&the_world->contact_listener);
	{
		PhysicsSettings settings = the_world->system.GetPhysicsSettings();

		settings.mNumVelocitySteps = (uint)knob.velocity_steps;
		settings.mNumPositionSteps = (uint)knob.position_steps;
		settings.mPointVelocitySleepThreshold = knob.sleep_velocity;
		settings.mTimeBeforeSleep = knob.sleep_time;
		the_world->system.SetPhysicsSettings(settings);
	}
	platform_log("h2 jolt: world for %d bodies: %d collision steps a tick, %d velocity and %d position iterations, "
		"sleep under %.3f m/s for %.2f s",
		maximum_bodies, knob.collision_steps, knob.velocity_steps, knob.position_steps,
		(double)knob.sleep_velocity, (double)knob.sleep_time);
	return 1;
}

void h2_physics_jolt_destroy(void)
{
	if (!the_world)
		return;
	BodyInterface &bodies = the_world->system.GetBodyInterfaceNoLock();
	for (size_t index = 0; index < the_world->bodies.size(); index++)
	{
		if (the_world->bodies[index].IsInvalid())
			continue;
		if (the_world->added[index])
			bodies.RemoveBody(the_world->bodies[index]);
		bodies.DestroyBody(the_world->bodies[index]);
	}
	delete the_world;
	the_world = nullptr;
}

unsigned int h2_physics_jolt_generation(void)
{
	return world_generation;
}

void h2_physics_jolt_forget_meshes(void)
{
	level_kept = nullptr;
	level_kept_key = 0;
}

int h2_physics_jolt_exists(void)
{
	return the_world != nullptr;
}

int h2_physics_jolt_add_mesh(float const *vertices, int vertex_count, int const *triangles, int triangle_count)
{
	if (!the_world || triangle_count <= 0)
		return -1;
	/* (a large mesh - a campaign level's structure and scenery, 78000
	triangles - is made in spatial pieces of MESH_PIECE_TRIANGLES, one after
	another, under one static compound: Jolt's build of a mesh holds some 250
	bytes a triangle at once. Every triangle is kept; the props and hulls
	remove the pieces' seams' edges as they do the triangles'
	(mEnhancedInternalEdgeRemoval)) */
	/* (the same level mesh as the last one made - the world made again
	after a revert: the props are the game state's, the level's mesh is not
	- kept, not made again) */
	unsigned long long key = mesh_key(vertices, vertex_count, triangles, triangle_count);
	if (level_kept && key == level_kept_key)
	{
		trace("mesh: %d triangles: the level's kept from before", triangle_count);
		BodyCreationSettings body(level_kept, RVec3::sZero(), Quat::sIdentity(), EMotionType::Static, layers::STATIC);
		BodyID id = the_world->system.GetBodyInterfaceNoLock().CreateAndAddBody(body, EActivation::DontActivate);
		if (id.IsInvalid())
			return -1;
		return keep(id, true);
	}
	/* (another level mesh - a switch to another structure BSP of the level:
	the kept one let go before this one is built, not held beside its build) */
	if (level_kept && key != level_kept_key && triangle_count > mesh_piece_triangles())
	{
		level_kept = nullptr;
		level_kept_key = 0;
	}
	Array<int> order((size_t)triangle_count);
	Array<std::pair<int, int>> pieces;
	for (int index = 0; index < triangle_count; index++)
		order[(size_t)index] = index;
	{
		int piece_most = mesh_piece_triangles();
		Array<std::pair<int, int>> stack;

		stack.push_back(std::make_pair(0, triangle_count));
		while (!stack.empty())
		{
			std::pair<int, int> range = stack.back();
			stack.pop_back();
			if (range.second - range.first <= piece_most)
			{
				pieces.push_back(range);
				continue;
			}
			/* (split at the median of the triangles' centres along the
			range's longest side) */
			float low[3] = { 1e30f, 1e30f, 1e30f }, high[3] = { -1e30f, -1e30f, -1e30f };
			for (int k = range.first; k < range.second; k++)
			{
				int const *t = &triangles[3 * order[(size_t)k]];
				for (int axis = 0; axis < 3; axis++)
				{
					float centre = vertices[3 * t[0] + axis] + vertices[3 * t[1] + axis] + vertices[3 * t[2] + axis];
					low[axis] = std::min(low[axis], centre);
					high[axis] = std::max(high[axis], centre);
				}
			}
			int axis = 0;
			for (int a = 1; a < 3; a++)
			{
				if (high[a] - low[a] > high[axis] - low[axis])
					axis = a;
			}
			int middle = range.first + (range.second - range.first) / 2;
			std::nth_element(order.begin() + range.first, order.begin() + middle, order.begin() + range.second,
				[&](int a, int b)
				{
					int const *ta = &triangles[3 * a], *tb = &triangles[3 * b];
					float ca = vertices[3 * ta[0] + axis] + vertices[3 * ta[1] + axis] + vertices[3 * ta[2] + axis];
					float cb = vertices[3 * tb[0] + axis] + vertices[3 * tb[1] + axis] + vertices[3 * tb[2] + axis];
					return ca < cb || (ca == cb && a < b);
				});
			stack.push_back(std::make_pair(middle, range.second));
			stack.push_back(std::make_pair(range.first, middle));
		}
	}
	Array<int> remap((size_t)vertex_count, -1);
	StaticCompoundShapeSettings compound;
	ShapeRefC whole;
	for (std::pair<int, int> const &piece : pieces)
	{
		VertexList points;
		IndexedTriangleList list;

		list.reserve((size_t)(piece.second - piece.first));
		for (int k = piece.first; k < piece.second; k++)
		{
			int const *t = &triangles[3 * order[(size_t)k]];
			int corner[3];
			for (int c = 0; c < 3; c++)
			{
				int v = t[c];
				if (v < 0 || v >= vertex_count)
					v = 0;
				if (remap[(size_t)v] < 0)
				{
					remap[(size_t)v] = (int)points.size();
					points.push_back(Float3(vertices[3 * v], vertices[3 * v + 1], vertices[3 * v + 2]));
				}
				corner[c] = remap[(size_t)v];
			}
			list.push_back(IndexedTriangle((uint32)corner[0], (uint32)corner[1], (uint32)corner[2], 0));
		}
		/* (the remap made ready for the next piece) */
		for (int k = piece.first; k < piece.second; k++)
		{
			int const *t = &triangles[3 * order[(size_t)k]];
			for (int c = 0; c < 3; c++)
				remap[(size_t)(t[c] >= 0 && t[c] < vertex_count ? t[c] : 0)] = -1;
		}
		MeshShapeSettings settings(std::move(points), std::move(list));
		Shape::ShapeResult shape = settings.Create();
		if (shape.HasError())
		{
			/* (a piece all of degenerate triangles has none to keep) */
			trace("mesh: %s", shape.GetError().c_str());
			continue;
		}
		if (pieces.size() == 1)
			whole = shape.Get();
		else
			compound.AddShape(Vec3::sZero(), Quat::sIdentity(), shape.Get());
	}
	if (pieces.size() > 1)
	{
		if (compound.mSubShapes.empty())
			return -1;
		if (compound.mSubShapes.size() == 1)
			whole = compound.mSubShapes[0].mShapePtr;
		else
		{
			Shape::ShapeResult shape = compound.Create();
			if (shape.HasError())
			{
				trace("mesh: %s", shape.GetError().c_str());
				return -1;
			}
			whole = shape.Get();
		}
		trace("mesh: %d triangles made in %d pieces of %d at most", triangle_count, (int)compound.mSubShapes.size(),
				mesh_piece_triangles());
	}
	if (!whole)
		return -1;
	/* (a level's, in pieces: kept for the next world of this map) */
	if (pieces.size() > 1)
	{
		level_kept = whole;
		level_kept_key = key;
	}
	BodyCreationSettings body(whole, RVec3::sZero(), Quat::sIdentity(), EMotionType::Static, layers::STATIC);
	BodyID id = the_world->system.GetBodyInterfaceNoLock().CreateAndAddBody(body, EActivation::DontActivate);
	if (id.IsInvalid())
		return -1;
	return keep(id, true);
}

int h2_physics_jolt_add_body(struct h2_physics_jolt_body_desc const *desc)
{
	if (!the_world)
		return -1;
	RefConst<Shape> shape;
	if (desc->point_count >= 4)
	{
		Array<Vec3> points;
		for (int index = 0; index < desc->point_count; index++)
			points.push_back(vec(desc->points + 3 * index));
		ConvexHullShapeSettings settings(points, desc->convex_radius);
		Shape::ShapeResult result = settings.Create();
		if (result.HasError())
		{
			trace("hull: %s", result.GetError().c_str());
			return -1;
		}
		shape = result.Get();
	}
	else if (desc->radius > 0.f && desc->half_height > 0.f)
	{
		Quat turn = Quat::sIdentity();
		RefConst<Shape> inner;
		if (desc->cylinder_axis >= 0)
		{
			/* (Jolt's cylinder stands along Y) */
			if (desc->cylinder_axis == 0)
				turn = Quat::sRotation(Vec3::sAxisZ(), -0.5f * JPH_PI);
			else if (desc->cylinder_axis == 2)
				turn = Quat::sRotation(Vec3::sAxisX(), 0.5f * JPH_PI);
			inner = new CylinderShape(desc->half_height, desc->radius,
				desc->convex_radius < desc->radius ? desc->convex_radius : 0.5f * desc->radius);
		}
		else
		{
			/* (a capsule upright: along Z, the game's up) */
			turn = Quat::sRotation(Vec3::sAxisX(), 0.5f * JPH_PI);
			inner = new CapsuleShape(desc->half_height, desc->radius);
		}
		shape = new RotatedTranslatedShape(vec(desc->centre), turn, inner);
	}
	else
	{
		trace("no shape: %d points, radius %g, half height %g", desc->point_count, desc->radius, desc->half_height);
		return -1;
	}
	EMotionType motion = desc->motion == H2_PHYSICS_JOLT_DYNAMIC ? EMotionType::Dynamic :
		desc->motion == H2_PHYSICS_JOLT_KINEMATIC ? EMotionType::Kinematic : EMotionType::Static;
	ObjectLayer layer = desc->motion == H2_PHYSICS_JOLT_DYNAMIC ? layers::MOVING :
		desc->motion == H2_PHYSICS_JOLT_KINEMATIC ? layers::UNIT : layers::STATIC;
	BodyCreationSettings body(shape, RVec3(vec(desc->position)), quat(desc->rotation), motion, layer);
	body.mFriction = desc->friction;
	body.mRestitution = desc->restitution;
	body.mLinearDamping = desc->linear_damping;
	body.mAngularDamping = desc->angular_damping;
	if (desc->motion == H2_PHYSICS_JOLT_DYNAMIC)
	{
		body.mMotionQuality = EMotionQuality::LinearCast;
		if (desc->mass > 0.f)
		{
			body.mOverrideMassProperties = EOverrideMassProperties::CalculateInertia;
			body.mMassPropertiesOverride.mMass = desc->mass;
		}
	}
	if (desc->motion == H2_PHYSICS_JOLT_KINEMATIC)
		body.mCollideKinematicVsNonDynamic = false;
	BodyID id = the_world->system.GetBodyInterfaceNoLock().CreateAndAddBody(body,
		desc->start_active ? EActivation::Activate : EActivation::DontActivate);
	if (id.IsInvalid())
	{
		trace("no body (%d of at most %d)", (int)the_world->system.GetNumBodies(), (int)the_world->system.GetMaxBodies());
		return -1;
	}
	return keep(id, true);
}

int h2_physics_jolt_add_hull(struct h2_physics_jolt_hull_desc const *desc)
{
	if (!the_world || desc->shape_count < 1 || desc->shape_count > H2_PHYSICS_JOLT_HULL_SHAPES)
		return -1;
	StaticCompoundShapeSettings compound;
	for (int shape = 0; shape < desc->shape_count; shape++)
	{
		Array<Vec3> points;
		for (int index = 0; index < desc->count[shape]; index++)
			points.push_back(vec(desc->vertices + 3 * (desc->first[shape] + index)));
		ConvexHullShapeSettings settings(points, desc->convex_radius);
		Shape::ShapeResult result = settings.Create();
		if (result.HasError())
		{
			trace("hull shape %d: %s", shape, result.GetError().c_str());
			return -1;
		}
		compound.AddShape(Vec3::sZero(), Quat::sIdentity(), result.Get());
	}
	Shape::ShapeResult whole = compound.Create();
	if (whole.HasError())
	{
		trace("hull: %s", whole.GetError().c_str());
		return -1;
	}
	/* (Halo 2's centre of mass: the shapes' own moved to it, the body's
	origin - the object's position - where it was) */
	OffsetCenterOfMassShapeSettings offset(vec(desc->centre) - whole.Get()->GetCenterOfMass(), whole.Get());
	Shape::ShapeResult shape = offset.Create();
	if (shape.HasError())
	{
		trace("hull centre: %s", shape.GetError().c_str());
		return -1;
	}
	BodyCreationSettings body(shape.Get(), RVec3(vec(desc->position)), quat(desc->rotation), EMotionType::Dynamic, layers::MOVING);
	body.mFriction = desc->friction;
	body.mRestitution = desc->restitution;
	body.mLinearDamping = desc->linear_damping;
	body.mAngularDamping = desc->angular_damping;
	body.mGravityFactor = desc->gravity_factor;
	body.mMotionQuality = EMotionQuality::LinearCast;
	body.mAllowSleeping = false;
	body.mEnhancedInternalEdgeRemoval = true;
	body.mUserData = (uint64)(desc->slot + 1);
	body.mOverrideMassProperties = EOverrideMassProperties::MassAndInertiaProvided;
	body.mMassPropertiesOverride.mMass = desc->mass;
	{
		float const *i = desc->inertia;
		Mat44 inertia = Mat44::sIdentity();

		inertia.SetColumn3(0, Vec3(i[0], i[3], i[6]));
		inertia.SetColumn3(1, Vec3(i[1], i[4], i[7]));
		inertia.SetColumn3(2, Vec3(i[2], i[5], i[8]));
		body.mMassPropertiesOverride.mInertia = inertia;
	}
	BodyID id = the_world->system.GetBodyInterfaceNoLock().CreateAndAddBody(body, EActivation::Activate);
	if (id.IsInvalid())
	{
		trace("no hull body (%d of at most %d)", (int)the_world->system.GetNumBodies(), (int)the_world->system.GetMaxBodies());
		return -1;
	}
	return keep(id, true);
}

int h2_physics_jolt_add_prop(struct h2_physics_jolt_prop_desc const *desc)
{
	if (!the_world || desc->shape_count < 1 || !(desc->mass > 0.f))
		return -1;
	StaticCompoundShapeSettings compound;
	RefConst<Shape> single;
	Vec3 single_at = Vec3::sZero();
	Quat single_turn = Quat::sIdentity();
	for (int index = 0; index < desc->shape_count; index++)
	{
		h2_physics_jolt_shape const *in = &desc->shapes[index];
		RefConst<PhysicsMaterial> material = new prop_material(in->friction, in->restitution);
		RefConst<Shape> shape;
		Vec3 at = Vec3::sZero();
		Quat turn = Quat::sIdentity();
		switch (in->type)
		{
		case H2_PHYSICS_JOLT_SHAPE_SPHERE:
			if (!(in->radius > 0.f))
				continue;
			shape = new SphereShape(in->radius, material);
			at = vec(in->a);
			break;
		case H2_PHYSICS_JOLT_SHAPE_PILL:
		{
			Vec3 a = vec(in->a), b = vec(in->b), axis = b - a;
			float length = axis.Length();
			if (!(in->radius > 0.f))
				continue;
			if (length < 1.0e-4f)
			{
				shape = new SphereShape(in->radius, material);
				at = 0.5f * (a + b);
				break;
			}
			/* (Jolt's capsule stands along Y) */
			shape = new CapsuleShape(0.5f * length, in->radius, material);
			at = 0.5f * (a + b);
			turn = Quat::sFromTo(Vec3::sAxisY(), axis / length);
			break;
		}
		case H2_PHYSICS_JOLT_SHAPE_BOX:
		{
			/* (Havok's box its half extents, its radius about them: Jolt's
			its outside, rounded inside by the radius - the same solid) */
			Vec3 half = vec(in->half) + Vec3::sReplicate(in->radius);
			float least = half.ReduceMin();
			if (!(least > 0.f))
				continue;
			float rounding = in->radius > 0.f ? in->radius : std::min(cDefaultConvexRadius, 0.5f * least);
			shape = new BoxShape(half, std::min(rounding, 0.5f * least), material);
			at = vec(in->centre);
			turn = quat(in->rotation);
			break;
		}
		case H2_PHYSICS_JOLT_SHAPE_HULL:
		{
			if (in->point_count < 4)
				continue;
			Array<Vec3> points;
			for (int k = 0; k < in->point_count; k++)
				points.push_back(vec(in->points + 3 * k));
			/* (the points are the hull's outside; Havok's radius, when there is
			one, already put out from them by the caller) */
			ConvexHullShapeSettings settings(points, in->radius > 0.f ? in->radius : 0.02f, material);
			Shape::ShapeResult result = settings.Create();
			if (result.HasError())
			{
				trace("prop hull: %s", result.GetError().c_str());
				continue;
			}
			shape = result.Get();
			break;
		}
		default:
			continue;
		}
				if (desc->shape_count == 1)
		{
			single = shape;
			single_at = at;
			single_turn = turn;
		}
		else
			compound.AddShape(at, turn, shape);
	}
	RefConst<Shape> whole;
	if (single)
	{
		if (single_at.IsNearZero(1.0e-12f) && single_turn.IsClose(Quat::sIdentity()))
			whole = single;
		else
			whole = new RotatedTranslatedShape(single_at, single_turn, single);
	}
	else
	{
		if (compound.mSubShapes.empty())
			return -1;
		Shape::ShapeResult result = compound.Create();
		if (result.HasError())
		{
			trace("prop compound: %s", result.GetError().c_str());
			return -1;
		}
		whole = result.Get();
	}
	/* (Halo 2's centre of mass) */
	OffsetCenterOfMassShapeSettings offset(vec(desc->centre) - whole->GetCenterOfMass(), whole);
	Shape::ShapeResult shape = offset.Create();
	if (shape.HasError())
	{
		trace("prop centre: %s", shape.GetError().c_str());
		return -1;
	}
	BodyCreationSettings body(shape.Get(), RVec3(vec(desc->position)), quat(desc->rotation), EMotionType::Dynamic, layers::MOVING);
	/* (the body's own: what a contact the listener does not see takes) */
	body.mFriction = desc->shapes[0].friction;
	body.mRestitution = desc->shapes[0].restitution;
	body.mLinearDamping = desc->linear_damping;
	body.mAngularDamping = desc->angular_damping;
	body.mMotionQuality = EMotionQuality::LinearCast;
	body.mEnhancedInternalEdgeRemoval = true;
	body.mUserData = PROP_BODY;
	body.mOverrideMassProperties = EOverrideMassProperties::MassAndInertiaProvided;
	body.mMassPropertiesOverride.mMass = desc->mass;
	{
		float const *i = desc->inertia;
		Mat44 inertia = Mat44::sIdentity();

		inertia.SetColumn3(0, Vec3(i[0], i[3], i[6]));
		inertia.SetColumn3(1, Vec3(i[1], i[4], i[7]));
		inertia.SetColumn3(2, Vec3(i[2], i[5], i[8]));
		/* (no tensor in the tag: the shapes' own at Halo 2's mass) */
		if (!(i[0] > 0.f && i[4] > 0.f && i[8] > 0.f))
		{
			MassProperties own = shape.Get()->GetMassProperties();
			own.ScaleToMass(desc->mass);
			inertia = own.mInertia;
		}
		body.mMassPropertiesOverride.mInertia = inertia;
	}
	BodyID id = the_world->system.GetBodyInterfaceNoLock().CreateAndAddBody(body, EActivation::DontActivate);
	if (id.IsInvalid())
	{
		trace("no prop body (%d of at most %d)", (int)the_world->system.GetNumBodies(), (int)the_world->system.GetMaxBodies());
		return -1;
	}
	return keep(id, true);
}

void h2_physics_jolt_prop_material(float friction, float restitution)
{
	props.level_friction = friction;
	props.level_restitution = restitution;
}

void h2_physics_jolt_hull_material(float friction, float restitution)
{
	hull.level_friction = friction;
	hull.level_restitution = restitution;
}

void h2_physics_jolt_add_angular_impulse(int body, float const impulse[3])
{
	BodyID id = body_id(body);
	if (!id.IsInvalid())
		the_world->system.GetBodyInterfaceNoLock().AddAngularImpulse(id, vec(impulse));
}

float h2_physics_jolt_ray(float const origin[3], float const direction[3])
{
	if (!the_world)
		return -1.f;
	RRayCast ray { RVec3(vec(origin)), vec(direction) };
	RayCastResult hit;
	return the_world->system.GetNarrowPhaseQuery().CastRay(ray, hit) ? hit.mFraction : -1.f;
}

int h2_physics_jolt_take_contacts(struct h2_physics_jolt_contact *contacts, int most)
{
	int count = hull.count < (int)(sizeof(hull.contacts) / sizeof(hull.contacts[0])) ? hull.count :
		(int)(sizeof(hull.contacts) / sizeof(hull.contacts[0]));

	if (count > most)
		count = most;
	memcpy(contacts, hull.contacts, sizeof(contacts[0]) * (size_t)count);
	return count;
}

int h2_physics_jolt_hull_touching(int slot)
{
	return slot >= 0 && slot < H2_PHYSICS_JOLT_HULLS && (hull.touching[slot >> 5] >> (slot & 31)) & 1;
}

void h2_physics_jolt_remove_body(int body)
{
	BodyID id = body_id(body);
	if (id.IsInvalid())
		return;
	BodyInterface &bodies = the_world->system.GetBodyInterfaceNoLock();
	if (the_world->added[body])
		bodies.RemoveBody(id);
	bodies.DestroyBody(id);
	the_world->bodies[body] = BodyID();
	the_world->added[body] = false;
}

void h2_physics_jolt_optimize(void)
{
	if (the_world)
		the_world->system.OptimizeBroadPhase();
}

void h2_physics_jolt_set_transform(int body, float const position[3], float const rotation[4], int activate)
{
	BodyID id = body_id(body);
	if (!id.IsInvalid())
		the_world->system.GetBodyInterfaceNoLock().SetPositionAndRotation(id, RVec3(vec(position)), quat(rotation),
			activate ? EActivation::Activate : EActivation::DontActivate);
}

void h2_physics_jolt_move_kinematic(int body, float const position[3], float const rotation[4], float dt)
{
	BodyID id = body_id(body);
	if (id.IsInvalid())
		return;
	BodyInterface &bodies = the_world->system.GetBodyInterfaceNoLock();
	RVec3 to(vec(position));
	Quat turn = quat(rotation);
	/* (a parked vehicle - within 2 mm and about a tenth of a degree of
	where its body is, the game's own settling -: left where it is, so it
	sleeps; a kinematic body moved each tick stays awake, and one awake body
	costs a whole step's work) */
	RVec3 at;
	Quat was;
	bodies.GetPositionAndRotation(id, at, was);
	if (Vec3(at - to).LengthSq() < 0.002f * 0.002f && was.IsClose(turn, 1e-6f))
	{
		if (bodies.IsActive(id))
			bodies.SetLinearAndAngularVelocity(id, Vec3::sZero(), Vec3::sZero());
		return;
	}
	bodies.MoveKinematic(id, to, turn, dt);
}

void h2_physics_jolt_get_transform(int body, float position[3], float rotation[4])
{
	BodyID id = body_id(body);
	if (id.IsInvalid())
		return;
	RVec3 p;
	Quat q;
	the_world->system.GetBodyInterfaceNoLock().GetPositionAndRotation(id, p, q);
	position[0] = (float)p.GetX();
	position[1] = (float)p.GetY();
	position[2] = (float)p.GetZ();
	rotation[0] = q.GetX();
	rotation[1] = q.GetY();
	rotation[2] = q.GetZ();
	rotation[3] = q.GetW();
}

void h2_physics_jolt_get_velocity(int body, float linear[3], float angular[3])
{
	BodyID id = body_id(body);
	if (id.IsInvalid())
		return;
	Vec3 l, a;
	the_world->system.GetBodyInterfaceNoLock().GetLinearAndAngularVelocity(id, l, a);
	if (linear)
		l.StoreFloat3((Float3 *)linear);
	if (angular)
		a.StoreFloat3((Float3 *)angular);
}

void h2_physics_jolt_set_velocity(int body, float const linear[3], float const angular[3])
{
	BodyID id = body_id(body);
	if (!id.IsInvalid())
		the_world->system.GetBodyInterfaceNoLock().SetLinearAndAngularVelocity(id, vec(linear), vec(angular));
}

void h2_physics_jolt_add_impulse(int body, float const impulse[3], float const point[3])
{
	BodyID id = body_id(body);
	if (id.IsInvalid())
		return;
	if (point)
		the_world->system.GetBodyInterfaceNoLock().AddImpulse(id, vec(impulse), RVec3(vec(point)));
	else
		the_world->system.GetBodyInterfaceNoLock().AddImpulse(id, vec(impulse));
}

float h2_physics_jolt_mass(int body)
{
	BodyID id = body_id(body);
	if (id.IsInvalid())
		return 0.f;
	BodyLockRead lock(the_world->system.GetBodyLockInterface(), id);
	if (!lock.Succeeded() || !lock.GetBody().IsDynamic())
		return 0.f;
	return 1.f / lock.GetBody().GetMotionProperties()->GetInverseMass();
}

void h2_physics_jolt_activate(int body)
{
	BodyID id = body_id(body);
	if (!id.IsInvalid())
		the_world->system.GetBodyInterfaceNoLock().ActivateBody(id);
}

void h2_physics_jolt_deactivate(int body)
{
	BodyID id = body_id(body);
	if (!id.IsInvalid())
		the_world->system.GetBodyInterfaceNoLock().DeactivateBody(id);
}

int h2_physics_jolt_active(int body)
{
	BodyID id = body_id(body);
	return !id.IsInvalid() && the_world->system.GetBodyInterfaceNoLock().IsActive(id);
}

void h2_physics_jolt_set_enabled(int body, int enabled)
{
	BodyID id = body_id(body);
	if (id.IsInvalid() || (bool)enabled == the_world->added[body])
		return;
	if (enabled)
		the_world->system.GetBodyInterfaceNoLock().AddBody(id, EActivation::DontActivate);
	else
		the_world->system.GetBodyInterfaceNoLock().RemoveBody(id);
	the_world->added[body] = enabled != 0;
}

void h2_physics_jolt_step(float dt, int collision_steps)
{
	if (!the_world)
		return;
	if (collision_steps <= 0)
		collision_steps = knob.collision_steps;
	hull.count = 0;
	hull.touching[0] = hull.touching[1] = 0;
	/* (no body awake: nothing a step could move, and a body asleep stays so
	until something wakes it; the hulls' notes are cleared above as for any
	step) */
	if (the_world->system.GetNumActiveBodies(EBodyType::RigidBody) == 0)
	{
		the_world->steps++;
		return;
	}
	auto started = std::chrono::steady_clock::now();
	the_world->system.Update(dt, collision_steps, &the_world->temporary, &the_world->jobs);
	the_world->step_us += (unsigned long long)std::chrono::duration_cast<std::chrono::microseconds>(
		std::chrono::steady_clock::now() - started).count();
	the_world->steps++;
}

void h2_physics_jolt_get_stats(struct h2_physics_jolt_stats *stats)
{
	std::memset(stats, 0, sizeof(*stats));
	physics_jolt_h2_memory(&stats->bytes_now, &stats->bytes_peak, &stats->allocations);
	if (!the_world)
		return;
	stats->bodies = (int)the_world->system.GetNumBodies();
	stats->active_bodies = (int)the_world->system.GetNumActiveBodies(EBodyType::RigidBody);
	stats->step_ms_total = (float)(the_world->step_us / 1000.0);
	stats->steps = the_world->steps;
}

}
