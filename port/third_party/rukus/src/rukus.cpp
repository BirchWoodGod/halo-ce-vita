/*
rukus.cpp: rukus.h on Jolt Physics (Jolt/, MIT, by Jorrit Rouwe and
contributors). Jolt's jobs run on the caller's thread
(JobSystemSingleThreaded); its memory goes through the hooks rukus_init is
given.

SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: MIT
*/

#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/GroupFilterTable.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/NarrowPhaseQuery.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/Constraints/SixDOFConstraint.h>
#include <Jolt/Physics/Constraints/PointConstraint.h>
#include <Jolt/Physics/Constraints/DistanceConstraint.h>
#include <Jolt/Physics/Constraints/SliderConstraint.h>
#include <Jolt/Physics/Body/BodyLockInterface.h>
#include <Jolt/Physics/Ragdoll/Ragdoll.h>
#include <Jolt/Skeleton/Skeleton.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <utility>

#include "rukus.h"

using namespace JPH;

namespace
{

/* ---------- the library */

bool initialized = false;
void (*log_hook)(const char *line) = nullptr;

void log_line(const char *format, ...)
{
	char line[512];
	va_list arguments;

	if (!log_hook)
		return;
	va_start(arguments, format);
	vsnprintf(line, sizeof(line), format, arguments);
	va_end(arguments);
	log_hook(line);
}

inline Vec3 vec(float const *v) { return Vec3(v[0], v[1], v[2]); }
inline Quat quat_as_given(float const *q) { return Quat(q[0], q[1], q[2], q[3]); }
inline Quat quat(float const *q) { return Quat(q[0], q[1], q[2], q[3]).Normalized(); }

inline void store(Vec3Arg v, float *out)
{
	out[0] = v.GetX();
	out[1] = v.GetY();
	out[2] = v.GetZ();
}

inline void store(QuatArg q, float *out)
{
	out[0] = q.GetX();
	out[1] = q.GetY();
	out[2] = q.GetZ();
	out[3] = q.GetW();
}

/* a 3x3 row-major matrix as Jolt's (the identity's fourth row and column) */
Mat44 matrix(float const *m)
{
	Mat44 out = Mat44::sIdentity();

	out.SetColumn3(0, Vec3(m[0], m[3], m[6]));
	out.SetColumn3(1, Vec3(m[1], m[4], m[7]));
	out.SetColumn3(2, Vec3(m[2], m[5], m[8]));
	return out;
}

/* a shape's own friction and restitution (rukus_material); the only
materials Rukus makes */
class material final : public PhysicsMaterial
{
public:
	float friction, restitution;
	material(float f, float r) : friction(f), restitution(r) {}
};

RefConst<PhysicsMaterial> material_of(struct rukus_material const *m)
{
	if (!m)
		return nullptr;
	return new material(m->friction, m->restitution);
}

/* a shape handed out: one reference added */
rukus_shape *hand_out(Shape const *shape)
{
	if (!shape)
		return nullptr;
	shape->AddRef();
	return (rukus_shape *)shape;
}

inline Shape const *shape_of(rukus_shape const *shape)
{
	return (Shape const *)shape;
}

rukus_shape *result_of(Shape::ShapeResult const &result, const char *what)
{
	if (result.HasError())
	{
		log_line("%s: %s", what, result.GetError().c_str());
		return nullptr;
	}
	return hand_out(result.Get());
}

int mesh_last_pieces = 0;

/* ---------- worlds */

/* a body's Jolt user data: the caller's 32 bits, and Rukus's above them */
const uint64 USER_MASK = 0xffffffffull;
const uint64 SHAPE_MATERIALS = 1ull << 32;

class layer_interface final : public BroadPhaseLayerInterface
{
public:
	unsigned char broad[RUKUS_LAYERS];

	uint GetNumBroadPhaseLayers() const override { return 2; }
	BroadPhaseLayer GetBroadPhaseLayer(ObjectLayer layer) const override
	{
		return BroadPhaseLayer(layer < RUKUS_LAYERS && broad[layer] ? 1 : 0);
	}
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
	const char *GetBroadPhaseLayerName(BroadPhaseLayer layer) const override
	{
		return layer.GetValue() ? "moving" : "static";
	}
#endif
};

class object_vs_broad final : public ObjectVsBroadPhaseLayerFilter
{
public:
	/* (each layer: the broad phase layers holding a layer it meets) */
	unsigned char meets[RUKUS_LAYERS];

	bool ShouldCollide(ObjectLayer layer, BroadPhaseLayer broad_layer) const override
	{
		return layer < RUKUS_LAYERS && ((meets[layer] >> broad_layer.GetValue()) & 1);
	}
};

class object_vs_object final : public ObjectLayerPairFilter
{
public:
	unsigned short collides[RUKUS_LAYERS];

	bool ShouldCollide(ObjectLayer a, ObjectLayer b) const override
	{
		return a < RUKUS_LAYERS && b < RUKUS_LAYERS && ((collides[a] >> b) & 1);
	}
};

struct world_state;

class contacts final : public ContactListener
{
public:
	world_state *world = nullptr;

	void OnContactAdded(const Body &a, const Body &b, const ContactManifold &manifold, ContactSettings &settings) override
	{
		report(a, b, manifold, settings, true);
	}
	void OnContactPersisted(const Body &a, const Body &b, const ContactManifold &manifold, ContactSettings &settings) override
	{
		report(a, b, manifold, settings, false);
	}

private:
	void report(const Body &a, const Body &b, const ContactManifold &manifold, ContactSettings &settings, bool added);
};

/* the step's temporary memory: a fixed block, and past it, should a step
need more, its own blocks */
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

struct body_slot
{
	BodyID id;
	bool added;
	/* (a rig's part: the rig destroys it) */
	bool rig;
};

/* the pairs of bodies a joint keeps from meeting: every joined body outside
a rig is in group 0 with its own number as its sub group */
class joined_pairs final : public GroupFilter
{
public:
	static uint64 key(uint32 a, uint32 b)
	{
		return a < b ? ((uint64)a << 32) | b : ((uint64)b << 32) | a;
	}

	virtual bool CanCollide(const CollisionGroup &a, const CollisionGroup &b) const override
	{
		uint64 pair = key(a.GetSubGroupID(), b.GetSubGroupID());

		for (uint64 held : pairs)
		{
			if (held == pair)
				return false;
		}
		return true;
	}

	Array<uint64> pairs;
};

struct joint_slot
{
	Ref<TwoBodyConstraint> constraint;
	int kind = RUKUS_JOINT_NONE;
	int body_a = -1, body_b = -1;
	bool added = false;
	bool apart = false;
};

struct world_state
{
	explicit world_state(uint temporary_bytes) : temporary(temporary_bytes) {}

	contacts contact_listener;
	Array<Ref<Ragdoll>> rigs;
	Array<Array<int>> rig_bodies;
	unsigned int rig_groups = 0;
	layer_interface layer_map;
	object_vs_broad broad_filter;
	object_vs_object pair_filter;
	PhysicsSystem system;
	step_temporary temporary;
	JobSystemSingleThreaded jobs { cMaxPhysicsJobs };
	Array<body_slot> bodies;
	Array<joint_slot> joints;
	Ref<joined_pairs> joined = new joined_pairs;
	rukus_contact_callback callback = nullptr;
	void *callback_context = nullptr;
};

inline world_state *state(rukus_world *world) { return (world_state *)world; }
inline world_state const *state(rukus_world const *world) { return (world_state const *)world; }

BodyID body_id(world_state const *w, int body)
{
	if (!w || body < 0 || body >= (int)w->bodies.size())
		return BodyID();
	return w->bodies[(size_t)body].id;
}

int keep(world_state *w, BodyID id, bool added, bool rig)
{
	body_slot slot;

	slot.id = id;
	slot.added = added;
	slot.rig = rig;
	w->bodies.push_back(slot);
	return (int)w->bodies.size() - 1;
}

void body_info(const Body &body, const SubShapeID &part, struct rukus_body_info &info)
{
	uint64 user = body.GetUserData();

	info.layer = (int)body.GetObjectLayer();
	info.motion = body.IsStatic() ? RUKUS_STATIC : body.IsKinematic() ? RUKUS_KINEMATIC : RUKUS_DYNAMIC;
	info.user = (unsigned int)(user & USER_MASK);
	info.friction = body.GetFriction();
	info.restitution = body.GetRestitution();
	info.has_material = 0;
	info.material.friction = info.material.restitution = 0.f;
	if (user & SHAPE_MATERIALS)
	{
		const PhysicsMaterial *m = body.GetShape()->GetMaterial(part);
		if (m && m != PhysicsMaterial::sDefault)
		{
			const material *ours = static_cast<const material *>(m);
			info.has_material = 1;
			info.material.friction = ours->friction;
			info.material.restitution = ours->restitution;
		}
	}
}

void contacts::report(const Body &a, const Body &b, const ContactManifold &manifold, ContactSettings &settings,
	bool added)
{
	if (!world || !world->callback)
		return;
	struct rukus_contact contact;
	RVec3 at = manifold.GetWorldSpaceContactPointOn1(0);

	contact.added = added ? 1 : 0;
	body_info(a, manifold.mSubShapeID1, contact.a);
	body_info(b, manifold.mSubShapeID2, contact.b);
	store(Vec3(at), contact.point);
	store(manifold.mWorldSpaceNormal, contact.normal);
	store(-manifold.mWorldSpaceNormal, contact.reversed_normal);
	contact.closing_speed = (a.GetPointVelocity(at) - b.GetPointVelocity(at)).Dot(manifold.mWorldSpaceNormal);
	contact.depth = manifold.mPenetrationDepth;
	world->callback(world->callback_context, &contact, &settings.mCombinedFriction, &settings.mCombinedRestitution);
}

Ragdoll *rig_of(world_state const *w, int rig)
{
	if (!w || rig < 0 || rig >= (int)w->rigs.size())
		return nullptr;
	return w->rigs[(size_t)rig];
}

/* the joints between parts a and b of a tree (parents before children),
up to most; most + 1 when further */
int tree_distance(struct rukus_rig_part const *parts, int a, int b, int most)
{
	for (int up_a = 0, x = a; up_a <= most && x >= 0; up_a++, x = parts[x].parent)
	{
		for (int up_b = 0, y = b; up_a + up_b <= most && y >= 0; up_b++, y = parts[y].parent)
		{
			if (x == y)
				return up_a + up_b;
		}
	}
	return most + 1;
}

/* a joint let go and forgotten */
void joint_drop(world_state *w, int joint)
{
	joint_slot &slot = w->joints[(size_t)joint];

	if (!slot.constraint)
		return;
	if (slot.added)
		w->system.RemoveConstraint(slot.constraint);
	if (slot.apart)
	{
		uint64 pair = joined_pairs::key((uint32)slot.body_a, (uint32)slot.body_b);
		Array<uint64> &pairs = w->joined->pairs;

		for (size_t index = 0; index < pairs.size(); index++)
		{
			if (pairs[index] == pair)
			{
				pairs[index] = pairs.back();
				pairs.pop_back();
				break;
			}
		}
	}
	slot = joint_slot();
}

/* the joints of a body that is going */
void joints_drop_of_body(world_state *w, int body)
{
	for (size_t joint = 0; joint < w->joints.size(); joint++)
	{
		if (w->joints[joint].constraint && (w->joints[joint].body_a == body || w->joints[joint].body_b == body))
			joint_drop(w, (int)joint);
	}
}

/* a direction square to axis, nearest to normal */
Vec3 square_to(Vec3Arg axis, Vec3Arg normal)
{
	Vec3 out = normal - axis * axis.Dot(normal);

	return out.LengthSq() > 1.0e-12f ? out.Normalized() : axis.GetNormalizedPerpendicular();
}

}

extern "C" {

/* ---------- the library */

int rukus_init(struct rukus_hooks const *hooks)
{
	if (initialized)
		return 1;
	RegisterDefaultAllocator();
	if (hooks)
	{
		if (hooks->allocate)
			Allocate = hooks->allocate;
		if (hooks->reallocate)
			Reallocate = hooks->reallocate;
		if (hooks->free)
			Free = hooks->free;
		if (hooks->aligned_allocate)
			AlignedAllocate = hooks->aligned_allocate;
		if (hooks->aligned_free)
			AlignedFree = hooks->aligned_free;
		log_hook = hooks->log;
	}
	Trace = log_line;
	Factory::sInstance = new Factory();
	RegisterTypes();
	initialized = true;
	return 1;
}

int rukus_initialized(void)
{
	return initialized;
}

/* ---------- math */

void rukus_quat_normalize(float const in[4], float out[4])
{
	store(quat(in), out);
}

void rukus_quat_from_to(float const from[3], float const to[3], float out[4])
{
	store(Quat::sFromTo(vec(from), vec(to)), out);
}

void rukus_quat_rotation(float const axis[3], float angle, float out[4])
{
	store(Quat::sRotation(vec(axis), angle), out);
}

/* ---------- shapes */

rukus_shape *rukus_shape_sphere(float radius, struct rukus_material const *m)
{
	if (!(radius > 0.f))
		return nullptr;
	return hand_out(new SphereShape(radius, material_of(m)));
}

rukus_shape *rukus_shape_box(float const half[3], float convex_radius, struct rukus_material const *m)
{
	return hand_out(new BoxShape(vec(half), convex_radius, material_of(m)));
}

rukus_shape *rukus_shape_capsule(float half_height, float radius, struct rukus_material const *m)
{
	if (!(radius > 0.f))
		return nullptr;
	return hand_out(new CapsuleShape(half_height, radius, material_of(m)));
}

rukus_shape *rukus_shape_capsule_between(float const a[3], float const b[3], float radius,
	struct rukus_material const *m, float position[3], float rotation[4])
{
	if (!(radius > 0.f))
		return nullptr;
	Vec3 from = vec(a), to = vec(b), axis = to - from;
	float length = axis.Length();

	store(0.5f * (from + to), position);
	if (length < 1.0e-4f)
	{
		store(Quat::sIdentity(), rotation);
		return hand_out(new SphereShape(radius, material_of(m)));
	}
	store(Quat::sFromTo(Vec3::sAxisY(), axis / length), rotation);
	return hand_out(new CapsuleShape(0.5f * length, radius, material_of(m)));
}

rukus_shape *rukus_shape_cylinder(float half_height, float radius, float convex_radius)
{
	return hand_out(new CylinderShape(half_height, radius, convex_radius));
}

rukus_shape *rukus_shape_hull(float const *points, int point_count, float convex_radius, struct rukus_material const *m)
{
	if (!points || point_count <= 0)
		return nullptr;
	Array<Vec3> hull_points;
	hull_points.reserve((size_t)point_count);
	for (int index = 0; index < point_count; index++)
		hull_points.push_back(vec(points + 3 * index));
	ConvexHullShapeSettings settings(hull_points, convex_radius, material_of(m));
	return result_of(settings.Create(), "hull");
}

rukus_shape *rukus_shape_transformed(rukus_shape *shape, float const position[3], float const rotation[4])
{
	if (!shape)
		return nullptr;
	return hand_out(new RotatedTranslatedShape(vec(position), quat_as_given(rotation), shape_of(shape)));
}

rukus_shape *rukus_shape_compound(struct rukus_compound_part const *parts, int count)
{
	if (!parts || count < 1)
		return nullptr;
	StaticCompoundShapeSettings compound;
	for (int index = 0; index < count; index++)
	{
		if (!parts[index].shape)
			return nullptr;
		compound.AddShape(vec(parts[index].position), quat_as_given(parts[index].rotation), shape_of(parts[index].shape));
	}
	return result_of(compound.Create(), "compound");
}

rukus_shape *rukus_shape_mesh(float const *vertices, int vertex_count, int const *triangles, int triangle_count,
	struct rukus_mesh_options const *options)
{
	int piece_most = options && options->piece_triangles > 0 ? options->piece_triangles : triangle_count;
	Array<int> order;
	Array<std::pair<int, int>> pieces, stack;

	mesh_last_pieces = 0;
	if (!vertices || !triangles || vertex_count <= 0 || triangle_count <= 0)
		return nullptr;
	/* (the triangles ordered into pieces of at most piece_most, each split at
	the median of its triangles' centres along its longest side) */
	order.resize((size_t)triangle_count);
	for (int index = 0; index < triangle_count; index++)
		order[(size_t)index] = index;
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

	Array<int> remap((size_t)vertex_count, -1);
	StaticCompoundShapeSettings compound;
	ShapeRefC whole;
	for (std::pair<int, int> const &piece : pieces)
	{
		if (options && options->stop && options->stop(options->context))
			return nullptr;
		VertexList points;
		IndexedTriangleList list;

		list.reserve((size_t)(piece.second - piece.first));
		for (int k = piece.first; k < piece.second; k++)
		{
			int const *t = &triangles[3 * order[(size_t)k]];
			int corner[3];
			for (int c = 0; c < 3; c++)
			{
				int v = t[c] >= 0 && t[c] < vertex_count ? t[c] : 0;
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
			log_line("mesh: %s", shape.GetError().c_str());
			continue;
		}
		if (pieces.size() == 1)
			whole = shape.Get();
		else
			compound.AddShape(Vec3::sZero(), Quat::sIdentity(), shape.Get());
	}
	if (options && options->stop && options->stop(options->context))
		return nullptr;
	if (pieces.size() > 1)
	{
		if (compound.mSubShapes.empty())
			return nullptr;
		mesh_last_pieces = (int)compound.mSubShapes.size();
		if (compound.mSubShapes.size() == 1)
			return hand_out(compound.mSubShapes[0].mShapePtr);
		Shape::ShapeResult shape = compound.Create();
		if (shape.HasError())
		{
			log_line("mesh: %s", shape.GetError().c_str());
			return nullptr;
		}
		whole = shape.Get();
	}
	else if (whole)
		mesh_last_pieces = 1;
	return hand_out(whole);
}

int rukus_shape_mesh_last_pieces(void)
{
	return mesh_last_pieces;
}

rukus_shape *rukus_shape_offset_center_of_mass(rukus_shape *shape, float const offset[3])
{
	if (!shape)
		return nullptr;
	OffsetCenterOfMassShapeSettings settings(vec(offset), shape_of(shape));
	return result_of(settings.Create(), "centre of mass");
}

void rukus_shape_center_of_mass(rukus_shape const *shape, float center[3])
{
	store(shape ? shape_of(shape)->GetCenterOfMass() : Vec3::sZero(), center);
}

void rukus_shape_inertia(rukus_shape const *shape, float mass, float inertia[9])
{
	std::memset(inertia, 0, 9 * sizeof(float));
	if (!shape)
		return;
	MassProperties own = shape_of(shape)->GetMassProperties();
	own.ScaleToMass(mass);
	for (int row = 0; row < 3; row++)
		for (int column = 0; column < 3; column++)
			inertia[3 * row + column] = own.mInertia(row, column);
}

void rukus_shape_release(rukus_shape *shape)
{
	if (shape)
		shape_of(shape)->Release();
}

/* ---------- worlds */

void rukus_world_desc_init(struct rukus_world_desc *desc)
{
	std::memset(desc, 0, sizeof(*desc));
}

rukus_world *rukus_world_create(struct rukus_world_desc const *desc)
{
	if (!initialized || !desc || desc->max_bodies <= 0)
		return nullptr;
	world_state *w = new world_state(desc->temporary_bytes ? desc->temporary_bytes : 1024 * 1024);

	for (int layer = 0; layer < RUKUS_LAYERS; layer++)
	{
		w->layer_map.broad[layer] = desc->broad[layer] ? 1 : 0;
		w->pair_filter.collides[layer] = desc->collides[layer];
	}
	for (int layer = 0; layer < RUKUS_LAYERS; layer++)
	{
		w->broad_filter.meets[layer] = 0;
		for (int other = 0; other < RUKUS_LAYERS; other++)
		{
			if ((desc->collides[layer] >> other) & 1)
				w->broad_filter.meets[layer] |= (unsigned char)(1 << w->layer_map.broad[other]);
		}
	}
	w->callback = desc->contact;
	w->callback_context = desc->contact_context;
	w->contact_listener.world = w;
	w->system.Init((uint)desc->max_bodies, 0, desc->max_body_pairs > 0 ? (uint)desc->max_body_pairs : 4096,
		desc->max_contact_constraints > 0 ? (uint)desc->max_contact_constraints : 1024, w->layer_map, w->broad_filter,
		w->pair_filter);
	w->system.SetGravity(vec(desc->gravity));
	w->system.SetContactListener(&w->contact_listener);
	{
		PhysicsSettings settings = w->system.GetPhysicsSettings();

		if (desc->velocity_steps > 0)
			settings.mNumVelocitySteps = (uint)desc->velocity_steps;
		if (desc->position_steps > 0)
			settings.mNumPositionSteps = (uint)desc->position_steps;
		if (desc->sleep_velocity > 0.f)
			settings.mPointVelocitySleepThreshold = desc->sleep_velocity;
		if (desc->sleep_time > 0.f)
			settings.mTimeBeforeSleep = desc->sleep_time;
		w->system.SetPhysicsSettings(settings);
	}
	return (rukus_world *)w;
}

void rukus_world_destroy(rukus_world *world)
{
	world_state *w = state(world);

	if (!w)
		return;
	for (size_t joint = 0; joint < w->joints.size(); joint++)
		joint_drop(w, (int)joint);
	for (Ref<Ragdoll> &rig : w->rigs)
	{
		if (rig)
			rig->RemoveFromPhysicsSystem();
	}
	w->rigs.clear();
	BodyInterface &bodies = w->system.GetBodyInterfaceNoLock();
	for (body_slot const &slot : w->bodies)
	{
		if (slot.id.IsInvalid() || slot.rig)
			continue;
		if (slot.added)
			bodies.RemoveBody(slot.id);
		bodies.DestroyBody(slot.id);
	}
	delete w;
}

void rukus_world_step(rukus_world *world, float dt, int collision_steps)
{
	world_state *w = state(world);

	if (w)
		w->system.Update(dt, collision_steps > 0 ? collision_steps : 1, &w->temporary, &w->jobs);
}

void rukus_world_optimize(rukus_world *world)
{
	if (world)
		state(world)->system.OptimizeBroadPhase();
}

int rukus_world_body_count(rukus_world const *world)
{
	return world ? (int)state(world)->system.GetNumBodies() : 0;
}

int rukus_world_max_bodies(rukus_world const *world)
{
	return world ? (int)state(world)->system.GetMaxBodies() : 0;
}

int rukus_world_active_bodies(rukus_world const *world)
{
	return world ? (int)state(world)->system.GetNumActiveBodies(EBodyType::RigidBody) : 0;
}

float rukus_world_ray(rukus_world *world, float const origin[3], float const direction[3])
{
	if (!world)
		return -1.f;
	RRayCast ray { RVec3(vec(origin)), vec(direction) };
	RayCastResult hit;
	return state(world)->system.GetNarrowPhaseQuery().CastRay(ray, hit) ? hit.mFraction : -1.f;
}

/* ---------- bodies */

void rukus_body_desc_init(struct rukus_body_desc *desc)
{
	BodyCreationSettings defaults;

	std::memset(desc, 0, sizeof(*desc));
	desc->rotation[3] = 1.f;
	desc->motion = RUKUS_STATIC;
	desc->friction = defaults.mFriction;
	desc->restitution = defaults.mRestitution;
	desc->linear_damping = defaults.mLinearDamping;
	desc->angular_damping = defaults.mAngularDamping;
	desc->gravity_factor = defaults.mGravityFactor;
	desc->mass_mode = RUKUS_MASS_FROM_SHAPE;
}

int rukus_body_create(rukus_world *world, struct rukus_body_desc const *desc)
{
	world_state *w = state(world);

	if (!w || !desc || !desc->shape)
		return -1;
	EMotionType motion = desc->motion == RUKUS_DYNAMIC ? EMotionType::Dynamic :
		desc->motion == RUKUS_KINEMATIC ? EMotionType::Kinematic : EMotionType::Static;
	BodyCreationSettings body(shape_of(desc->shape), RVec3(vec(desc->position)), quat(desc->rotation), motion,
		(ObjectLayer)desc->layer);

	body.mFriction = desc->friction;
	body.mRestitution = desc->restitution;
	body.mLinearDamping = desc->linear_damping;
	body.mAngularDamping = desc->angular_damping;
	body.mGravityFactor = desc->gravity_factor;
	if (desc->max_linear_velocity > 0.f)
		body.mMaxLinearVelocity = desc->max_linear_velocity;
	if (desc->flags & RUKUS_BODY_LINEAR_CAST)
		body.mMotionQuality = EMotionQuality::LinearCast;
	if (desc->flags & RUKUS_BODY_NEVER_SLEEP)
		body.mAllowSleeping = false;
	if (desc->flags & RUKUS_BODY_EDGE_REMOVAL)
		body.mEnhancedInternalEdgeRemoval = true;
	if (desc->flags & RUKUS_BODY_KINEMATIC_MEETS_DYNAMIC_ONLY)
		body.mCollideKinematicVsNonDynamic = false;
	if (desc->velocity_steps > 0)
		body.mNumVelocityStepsOverride = (uint)desc->velocity_steps;
	if (desc->position_steps > 0)
		body.mNumPositionStepsOverride = (uint)desc->position_steps;
	body.mUserData = (uint64)desc->user | ((desc->flags & RUKUS_BODY_SHAPE_MATERIALS) ? SHAPE_MATERIALS : 0);
	switch (desc->mass_mode)
	{
	case RUKUS_MASS_GIVEN:
		body.mOverrideMassProperties = EOverrideMassProperties::CalculateInertia;
		body.mMassPropertiesOverride.mMass = desc->mass;
		break;
	case RUKUS_MASS_AND_INERTIA_GIVEN:
		body.mOverrideMassProperties = EOverrideMassProperties::MassAndInertiaProvided;
		body.mMassPropertiesOverride.mMass = desc->mass;
		body.mMassPropertiesOverride.mInertia = matrix(desc->inertia);
		break;
	default:
		break;
	}
	BodyInterface &bodies = w->system.GetBodyInterfaceNoLock();
	BodyID id;
	bool add = !(desc->flags & RUKUS_BODY_START_DISABLED);
	EActivation activation = (desc->flags & RUKUS_BODY_START_ACTIVE) ? EActivation::Activate : EActivation::DontActivate;
	if (add)
		id = bodies.CreateAndAddBody(body, activation);
	else
	{
		Body *made = bodies.CreateBody(body);
		if (made)
			id = made->GetID();
	}
	if (id.IsInvalid())
	{
		log_line("no body (%d of at most %d)", (int)w->system.GetNumBodies(), (int)w->system.GetMaxBodies());
		return -1;
	}
	return keep(w, id, add, false);
}

void rukus_body_destroy(rukus_world *world, int body)
{
	world_state *w = state(world);
	BodyID id = body_id(w, body);

	if (id.IsInvalid() || w->bodies[(size_t)body].rig)
		return;
	joints_drop_of_body(w, body);
	BodyInterface &bodies = w->system.GetBodyInterfaceNoLock();
	if (w->bodies[(size_t)body].added)
		bodies.RemoveBody(id);
	bodies.DestroyBody(id);
	w->bodies[(size_t)body].id = BodyID();
	w->bodies[(size_t)body].added = false;
}

void rukus_body_set_enabled(rukus_world *world, int body, int enabled)
{
	world_state *w = state(world);
	BodyID id = body_id(w, body);

	if (id.IsInvalid() || w->bodies[(size_t)body].rig || (enabled != 0) == w->bodies[(size_t)body].added)
		return;
	if (enabled)
		w->system.GetBodyInterfaceNoLock().AddBody(id, EActivation::DontActivate);
	else
		w->system.GetBodyInterfaceNoLock().RemoveBody(id);
	w->bodies[(size_t)body].added = enabled != 0;
}

int rukus_body_enabled(rukus_world const *world, int body)
{
	world_state const *w = state(world);
	BodyID id = body_id(w, body);

	return !id.IsInvalid() && w->bodies[(size_t)body].added;
}

void rukus_body_get_transform(rukus_world *world, int body, float position[3], float rotation[4])
{
	world_state *w = state(world);
	BodyID id = body_id(w, body);

	if (id.IsInvalid())
		return;
	RVec3 p;
	Quat q;
	w->system.GetBodyInterfaceNoLock().GetPositionAndRotation(id, p, q);
	position[0] = (float)p.GetX();
	position[1] = (float)p.GetY();
	position[2] = (float)p.GetZ();
	store(q, rotation);
}

void rukus_body_set_transform(rukus_world *world, int body, float const position[3], float const rotation[4],
	int activate)
{
	world_state *w = state(world);
	BodyID id = body_id(w, body);

	if (!id.IsInvalid())
		w->system.GetBodyInterfaceNoLock().SetPositionAndRotation(id, RVec3(vec(position)), quat(rotation),
			activate ? EActivation::Activate : EActivation::DontActivate);
}

void rukus_body_move_kinematic(rukus_world *world, int body, float const position[3], float const rotation[4],
	float dt, float settle_distance, float settle_rotation)
{
	world_state *w = state(world);
	BodyID id = body_id(w, body);

	if (id.IsInvalid())
		return;
	BodyInterface &bodies = w->system.GetBodyInterfaceNoLock();
	RVec3 to(vec(position)), at;
	Quat turn = quat(rotation), was;

	if (settle_distance > 0.f || settle_rotation > 0.f)
	{
		bodies.GetPositionAndRotation(id, at, was);
		if (Vec3(at - to).LengthSq() < settle_distance * settle_distance && was.IsClose(turn, settle_rotation))
		{
			if (bodies.IsActive(id))
				bodies.SetLinearAndAngularVelocity(id, Vec3::sZero(), Vec3::sZero());
			return;
		}
	}
	bodies.MoveKinematic(id, to, turn, dt);
}

void rukus_body_get_velocity(rukus_world *world, int body, float linear[3], float angular[3])
{
	world_state *w = state(world);
	BodyID id = body_id(w, body);

	if (id.IsInvalid())
		return;
	Vec3 l, a;
	w->system.GetBodyInterfaceNoLock().GetLinearAndAngularVelocity(id, l, a);
	if (linear)
		store(l, linear);
	if (angular)
		store(a, angular);
}

void rukus_body_set_velocity(rukus_world *world, int body, float const linear[3], float const angular[3])
{
	world_state *w = state(world);
	BodyID id = body_id(w, body);

	if (!id.IsInvalid())
		w->system.GetBodyInterfaceNoLock().SetLinearAndAngularVelocity(id, vec(linear), vec(angular));
}

void rukus_body_add_velocity(rukus_world *world, int body, float const linear[3])
{
	world_state *w = state(world);
	BodyID id = body_id(w, body);

	if (id.IsInvalid())
		return;
	BodyInterface &bodies = w->system.GetBodyInterfaceNoLock();
	bodies.SetLinearVelocity(id, bodies.GetLinearVelocity(id) + vec(linear));
	bodies.ActivateBody(id);
}

void rukus_body_add_impulse(rukus_world *world, int body, float const impulse[3], float const point[3])
{
	world_state *w = state(world);
	BodyID id = body_id(w, body);

	if (id.IsInvalid())
		return;
	if (point)
		w->system.GetBodyInterfaceNoLock().AddImpulse(id, vec(impulse), RVec3(vec(point)));
	else
		w->system.GetBodyInterfaceNoLock().AddImpulse(id, vec(impulse));
}

void rukus_body_add_angular_impulse(rukus_world *world, int body, float const impulse[3])
{
	world_state *w = state(world);
	BodyID id = body_id(w, body);

	if (!id.IsInvalid())
		w->system.GetBodyInterfaceNoLock().AddAngularImpulse(id, vec(impulse));
}

float rukus_body_mass(rukus_world *world, int body)
{
	world_state *w = state(world);
	BodyID id = body_id(w, body);

	if (id.IsInvalid())
		return 0.f;
	BodyLockRead lock(w->system.GetBodyLockInterface(), id);
	if (!lock.Succeeded() || !lock.GetBody().IsDynamic())
		return 0.f;
	return 1.f / lock.GetBody().GetMotionProperties()->GetInverseMass();
}

void rukus_body_activate(rukus_world *world, int body)
{
	world_state *w = state(world);
	BodyID id = body_id(w, body);

	if (!id.IsInvalid())
		w->system.GetBodyInterfaceNoLock().ActivateBody(id);
}

void rukus_body_deactivate(rukus_world *world, int body)
{
	world_state *w = state(world);
	BodyID id = body_id(w, body);

	if (!id.IsInvalid())
		w->system.GetBodyInterfaceNoLock().DeactivateBody(id);
}

int rukus_body_active(rukus_world *world, int body)
{
	world_state *w = state(world);
	BodyID id = body_id(w, body);

	return !id.IsInvalid() && w->system.GetBodyInterfaceNoLock().IsActive(id);
}

void rukus_body_drive(rukus_world *world, int body, float const position[3], float const rotation[4], float dt,
	float weight)
{
	world_state *w = state(world);
	BodyID id = body_id(w, body);

	if (id.IsInvalid() || !(dt > 0.f) || !(weight > 0.f))
		return;
	weight = std::min(weight, 1.f);
	BodyInterface &bodies = w->system.GetBodyInterfaceNoLock();
	RVec3 now;
	Quat turned;
	bodies.GetPositionAndRotation(id, now, turned);
	Vec3 there = vec(position);
	Quat goal = quat(rotation);
	if (there.IsNaN() || goal.IsNaN())
		return;
	/* (the velocity and spin that reach the pose in dt: a kinematic body's,
	as the engine moves one) */
	Vec3 linear = (there - Vec3(now)) / dt;
	Vec3 axis;
	float angle;
	(goal * turned.Conjugated()).Normalized().GetAxisAngle(axis, angle);
	Vec3 angular = axis * (angle / dt);
	Vec3 v = bodies.GetLinearVelocity(id), spin = bodies.GetAngularVelocity(id);
	bodies.SetLinearAndAngularVelocity(id, v + (linear - v) * weight, spin + (angular - spin) * weight);
	bodies.ActivateBody(id);
}

/* ---------- ragdoll rigs */

int rukus_rig_create(rukus_world *world, struct rukus_rig_desc const *desc)
{
	world_state *w = state(world);

	if (!w || !desc || !desc->parts || desc->count <= 0)
		return -1;
	struct rukus_rig_part const *in = desc->parts;
	int count = desc->count;
	Ref<Skeleton> skeleton = new Skeleton;
	Ref<RagdollSettings> settings = new RagdollSettings;
	char name[16];

	for (int part = 0; part < count; part++)
	{
		if (in[part].parent >= part || !in[part].shape)
			return -1;
		snprintf(name, sizeof(name), "p%d", part);
		skeleton->AddJoint(name, in[part].parent);
	}
	settings->mSkeleton = skeleton;
	settings->mParts.resize((size_t)count);
	for (int index = 0; index < count; index++)
	{
		struct rukus_rig_part const *b = &in[index];
		RagdollSettings::Part &part = settings->mParts[(size_t)index];

		part.SetShape(shape_of(b->shape));
		part.mPosition = RVec3(vec(b->position));
		part.mRotation = quat(b->rotation);
		part.mMotionType = EMotionType::Dynamic;
		part.mObjectLayer = (ObjectLayer)b->layer;
		part.mFriction = b->friction;
		part.mRestitution = b->restitution;
		part.mLinearDamping = b->linear_damping;
		part.mAngularDamping = b->angular_damping;
		if (b->max_linear_velocity > 0.f)
			part.mMaxLinearVelocity = b->max_linear_velocity;
		part.mMotionQuality = (b->flags & RUKUS_BODY_LINEAR_CAST) ? EMotionQuality::LinearCast : EMotionQuality::Discrete;
		if (b->flags & RUKUS_BODY_EDGE_REMOVAL)
			part.mEnhancedInternalEdgeRemoval = true;
		if (desc->velocity_steps > 0)
			part.mNumVelocityStepsOverride = (uint)desc->velocity_steps;
		if (desc->position_steps > 0)
			part.mNumPositionStepsOverride = (uint)desc->position_steps;
		if (b->mass > 0.f)
		{
			part.mOverrideMassProperties = EOverrideMassProperties::CalculateInertia;
			part.mMassPropertiesOverride.mMass = b->mass;
		}
		else
			part.mOverrideMassProperties = EOverrideMassProperties::CalculateMassAndInertia;
		if (b->parent < 0 || b->joint == RUKUS_JOINT_NONE)
			continue;
		Quat turn_parent = quat(in[b->parent].rotation), turn = quat(b->rotation);
		Vec3 pivot = vec(b->position);
		uint velocity_steps = (uint)std::max(0, desc->velocity_steps);
		uint position_steps = (uint)std::max(0, desc->position_steps);
		if (b->joint == RUKUS_JOINT_HINGE)
		{
			Ref<HingeConstraintSettings> hinge = new HingeConstraintSettings;
			Vec3 axis1 = (turn_parent * vec(&b->parent_axes[0])).Normalized();
			Vec3 axis2 = (turn * vec(&b->axes[0])).Normalized();
			Vec3 normal1 = turn_parent * vec(&b->parent_axes[3]);
			Vec3 normal2 = turn * vec(&b->axes[3]);

			normal1 = (normal1 - axis1 * axis1.Dot(normal1)).Normalized();
			normal2 = (normal2 - axis2 * axis2.Dot(normal2)).Normalized();
			hinge->mPoint1 = hinge->mPoint2 = RVec3(pivot);
			hinge->mHingeAxis1 = axis1;
			hinge->mHingeAxis2 = axis2;
			hinge->mNormalAxis1 = normal1;
			hinge->mNormalAxis2 = normal2;
			hinge->mLimitsMin = b->limits[0];
			hinge->mLimitsMax = b->limits[1];
			hinge->mMaxFrictionTorque = b->joint_friction;
			hinge->mNumVelocityStepsOverride = velocity_steps;
			hinge->mNumPositionStepsOverride = position_steps;
			part.mToParent = hinge;
		}
		else
		{
			Ref<SixDOFConstraintSettings> joint = new SixDOFConstraintSettings;
			Vec3 x1 = (turn_parent * vec(&b->parent_axes[0])).Normalized();
			Vec3 x2 = (turn * vec(&b->axes[0])).Normalized();
			Vec3 y1 = turn_parent * vec(&b->parent_axes[3]);
			Vec3 y2 = turn * vec(&b->axes[3]);

			y1 = (y1 - x1 * x1.Dot(y1)).Normalized();
			y2 = (y2 - x2 * x2.Dot(y2)).Normalized();
			joint->mNumVelocityStepsOverride = velocity_steps;
			joint->mNumPositionStepsOverride = position_steps;
			joint->mPosition1 = joint->mPosition2 = RVec3(pivot);
			joint->mAxisX1 = x1;
			joint->mAxisY1 = y1;
			joint->mAxisX2 = x2;
			joint->mAxisY2 = y2;
			joint->mSwingType = ESwingType::Pyramid;
			joint->MakeFixedAxis(SixDOFConstraintSettings::TranslationX);
			joint->MakeFixedAxis(SixDOFConstraintSettings::TranslationY);
			joint->MakeFixedAxis(SixDOFConstraintSettings::TranslationZ);
			for (int axis = 0; axis < 3; axis++)
			{
				SixDOFConstraintSettings::EAxis which =
					(SixDOFConstraintSettings::EAxis)(SixDOFConstraintSettings::RotationX + axis);
				joint->SetLimitedAxis(which, b->limits[2 * axis], b->limits[2 * axis + 1]);
				joint->mMaxFriction[which] = b->joint_friction;
			}
			part.mToParent = joint;
		}
	}
	/* (the masses and inertia made steady for the joints: Jolt's) */
	settings->Stabilize();
	{
		Array<Mat44> joints((size_t)count);
		for (int part = 0; part < count; part++)
			joints[(size_t)part] = Mat44::sRotationTranslation(quat(in[part].rotation), vec(in[part].position));
		/* (parts joined, or overlapping at the start, never meet) */
		settings->DisableParentChildCollisions(joints.data(), 0.f);
		if (desc->no_collision_joints > 1)
		{
			GroupFilterTable *table = const_cast<GroupFilterTable *>(
				static_cast<GroupFilterTable const *>(settings->mParts[0].mCollisionGroup.GetGroupFilter()));
			if (table)
			{
				for (int a = 0; a < count; a++)
					for (int b = a + 1; b < count; b++)
					{
						if (tree_distance(in, a, b, desc->no_collision_joints) <= desc->no_collision_joints)
							table->DisableCollision(a, b);
					}
			}
		}
	}
	settings->CalculateBodyIndexToConstraintIndex();
	settings->CalculateConstraintIndexToBodyIdxPair();
	Ref<Ragdoll> ragdoll = settings->CreateRagdoll(++w->rig_groups, 0, &w->system);
	if (!ragdoll)
		return -1;
	ragdoll->AddToPhysicsSystem(EActivation::Activate);
	BodyInterface &bodies = w->system.GetBodyInterfaceNoLock();
	Array<int> numbers;
	for (int part = 0; part < count; part++)
	{
		BodyID id = ragdoll->GetBodyID(part);
		bodies.SetLinearAndAngularVelocity(id, vec(in[part].velocity), vec(in[part].angular_velocity));
		numbers.push_back(keep(w, id, true, true));
	}
	for (size_t slot = 0; slot < w->rigs.size(); slot++)
	{
		if (!w->rigs[slot])
		{
			w->rigs[slot] = ragdoll;
			w->rig_bodies[slot] = std::move(numbers);
			return (int)slot;
		}
	}
	w->rigs.push_back(ragdoll);
	w->rig_bodies.push_back(std::move(numbers));
	return (int)w->rigs.size() - 1;
}

void rukus_rig_destroy(rukus_world *world, int rig)
{
	world_state *w = state(world);
	Ragdoll *r = rig_of(w, rig);

	if (!r)
		return;
	for (int number : w->rig_bodies[(size_t)rig])
		joints_drop_of_body(w, number);
	r->RemoveFromPhysicsSystem();
	for (int number : w->rig_bodies[(size_t)rig])
	{
		w->bodies[(size_t)number].id = BodyID();
		w->bodies[(size_t)number].added = false;
	}
	w->rig_bodies[(size_t)rig].clear();
	w->rigs[(size_t)rig] = nullptr;
}

int rukus_rig_part_count(rukus_world const *world, int rig)
{
	Ragdoll *r = rig_of(state(world), rig);

	return r ? (int)r->GetBodyCount() : 0;
}

int rukus_rig_body(rukus_world const *world, int rig, int part)
{
	world_state const *w = state(world);
	Ragdoll *r = rig_of(w, rig);

	if (!r || part < 0 || part >= (int)w->rig_bodies[(size_t)rig].size())
		return -1;
	return w->rig_bodies[(size_t)rig][(size_t)part];
}

int rukus_rig_active(rukus_world *world, int rig)
{
	Ragdoll *r = rig_of(state(world), rig);

	return r && r->IsActive();
}

void rukus_rig_set_active(rukus_world *world, int rig, int active)
{
	world_state *w = state(world);
	Ragdoll *r = rig_of(w, rig);

	if (!r)
		return;
	if (active)
		r->Activate();
	else
	{
		BodyInterface &bodies = w->system.GetBodyInterfaceNoLock();
		for (BodyID id : r->GetBodyIDs())
			bodies.DeactivateBody(id);
	}
}

/* ---------- joints */

void rukus_joint_desc_init(struct rukus_joint_desc *desc)
{
	if (!desc)
		return;
	memset(desc, 0, sizeof(*desc));
	desc->kind = RUKUS_JOINT_BALL;
	desc->body_a = desc->body_b = -1;
	desc->axis_a[0] = desc->axis_b[0] = 1.f;
	desc->normal_a[1] = desc->normal_b[1] = 1.f;
}

int rukus_joint_create(rukus_world *world, struct rukus_joint_desc const *desc)
{
	world_state *w = state(world);

	if (!w || !desc)
		return -1;
	BodyID id_a = body_id(w, desc->body_a), id_b = body_id(w, desc->body_b);
	if (id_a.IsInvalid() || (desc->body_b >= 0 && id_b.IsInvalid()) || desc->body_a == desc->body_b)
	{
		log_line("joint: no such body (%d, %d)", desc->body_a, desc->body_b);
		return -1;
	}
	const BodyLockInterface &lock = w->system.GetBodyLockInterfaceNoLock();
	Body *a = lock.TryGetBody(id_a);
	Body *b = desc->body_b >= 0 ? lock.TryGetBody(id_b) : &Body::sFixedToWorld;
	if (!a || !b)
		return -1;
	/* (each side in the world as the bodies are now) */
	Quat turn_a = a->GetRotation(), turn_b = desc->body_b >= 0 ? b->GetRotation() : Quat::sIdentity();
	RVec3 from_a = a->GetPosition(), from_b = desc->body_b >= 0 ? b->GetPosition() : RVec3::sZero();
	RVec3 pivot_a = from_a + turn_a * vec(desc->pivot_a), pivot_b = from_b + turn_b * vec(desc->pivot_b);
	Vec3 axis_a = turn_a * vec(desc->axis_a), axis_b = turn_b * vec(desc->axis_b);
	if (axis_a.LengthSq() < 1.0e-12f || axis_b.LengthSq() < 1.0e-12f)
	{
		log_line("joint: an axis of no length");
		return -1;
	}
	axis_a = axis_a.Normalized();
	axis_b = axis_b.Normalized();
	Vec3 normal_a = square_to(axis_a, turn_a * vec(desc->normal_a));
	Vec3 normal_b = square_to(axis_b, turn_b * vec(desc->normal_b));
	uint velocity_steps = (uint)std::max(0, desc->velocity_steps);
	uint position_steps = (uint)std::max(0, desc->position_steps);
	Ref<TwoBodyConstraintSettings> made;

	switch (desc->kind)
	{
	case RUKUS_JOINT_HINGE:
	{
		Ref<HingeConstraintSettings> hinge = new HingeConstraintSettings;

		hinge->mPoint1 = pivot_a;
		hinge->mPoint2 = pivot_b;
		hinge->mHingeAxis1 = axis_a;
		hinge->mHingeAxis2 = axis_b;
		hinge->mNormalAxis1 = normal_a;
		hinge->mNormalAxis2 = normal_b;
		if (desc->limited)
		{
			hinge->mLimitsMin = std::min(desc->limits[0], 0.f);
			hinge->mLimitsMax = std::max(desc->limits[1], 0.f);
		}
		hinge->mMaxFrictionTorque = desc->friction;
		made = hinge;
		break;
	}
	case RUKUS_JOINT_SWING_TWIST:
	{
		Ref<SixDOFConstraintSettings> joint = new SixDOFConstraintSettings;

		joint->mPosition1 = pivot_a;
		joint->mPosition2 = pivot_b;
		joint->mAxisX1 = axis_a;
		joint->mAxisY1 = normal_a;
		joint->mAxisX2 = axis_b;
		joint->mAxisY2 = normal_b;
		joint->mSwingType = ESwingType::Pyramid;
		joint->MakeFixedAxis(SixDOFConstraintSettings::TranslationX);
		joint->MakeFixedAxis(SixDOFConstraintSettings::TranslationY);
		joint->MakeFixedAxis(SixDOFConstraintSettings::TranslationZ);
		for (int axis = 0; axis < 3; axis++)
		{
			SixDOFConstraintSettings::EAxis which =
				(SixDOFConstraintSettings::EAxis)(SixDOFConstraintSettings::RotationX + axis);
			joint->SetLimitedAxis(which, desc->limits[2 * axis], desc->limits[2 * axis + 1]);
			joint->mMaxFriction[which] = desc->friction;
		}
		made = joint;
		break;
	}
	case RUKUS_JOINT_BALL:
	{
		Ref<PointConstraintSettings> ball = new PointConstraintSettings;

		ball->mPoint1 = pivot_a;
		ball->mPoint2 = pivot_b;
		made = ball;
		break;
	}
	case RUKUS_JOINT_SPRING:
	{
		Ref<DistanceConstraintSettings> spring = new DistanceConstraintSettings;

		spring->mPoint1 = pivot_a;
		spring->mPoint2 = pivot_b;
		spring->mMinDistance = std::max(0.f, std::min(desc->limits[0], desc->limits[1]));
		spring->mMaxDistance = std::max(0.f, std::max(desc->limits[0], desc->limits[1]));
		if (desc->frequency > 0.f)
		{
			spring->mLimitsSpringSettings.mMode = ESpringMode::FrequencyAndDamping;
			spring->mLimitsSpringSettings.mFrequency = desc->frequency;
			spring->mLimitsSpringSettings.mDamping = desc->damping;
		}
		made = spring;
		break;
	}
	case RUKUS_JOINT_SLIDER:
	{
		Ref<SliderConstraintSettings> slider = new SliderConstraintSettings;

		slider->mAutoDetectPoint = false;
		slider->mPoint1 = pivot_a;
		slider->mPoint2 = pivot_b;
		slider->mSliderAxis1 = axis_a;
		slider->mSliderAxis2 = axis_b;
		slider->mNormalAxis1 = normal_a;
		slider->mNormalAxis2 = normal_b;
		if (desc->limited)
		{
			slider->mLimitsMin = std::min(desc->limits[0], 0.f);
			slider->mLimitsMax = std::max(desc->limits[1], 0.f);
		}
		slider->mMaxFrictionForce = desc->friction;
		made = slider;
		break;
	}
	default:
		log_line("joint: no kind %d", desc->kind);
		return -1;
	}
	/* (each settings' space is the world's, Jolt's default) */
	made->mNumVelocityStepsOverride = velocity_steps;
	made->mNumPositionStepsOverride = position_steps;

	joint_slot slot;
	slot.constraint = made->Create(*a, *b);
	if (!slot.constraint)
		return -1;
	slot.kind = desc->kind;
	slot.body_a = desc->body_a;
	slot.body_b = desc->body_b;
	slot.added = true;
	/* (the two kept apart: outside a rig, each in the joined group under its
	own number; a rig's part keeps its rig's group and meets as it did) */
	if (!desc->collide && desc->body_b >= 0 && !w->bodies[(size_t)desc->body_a].rig && !w->bodies[(size_t)desc->body_b].rig)
	{
		a->SetCollisionGroup(CollisionGroup(w->joined, 0, (CollisionGroup::SubGroupID)desc->body_a));
		b->SetCollisionGroup(CollisionGroup(w->joined, 0, (CollisionGroup::SubGroupID)desc->body_b));
		w->joined->pairs.push_back(joined_pairs::key((uint32)desc->body_a, (uint32)desc->body_b));
		slot.apart = true;
	}
	w->system.AddConstraint(slot.constraint);
	BodyInterface &bodies = w->system.GetBodyInterfaceNoLock();
	if (w->bodies[(size_t)desc->body_a].added && a->IsDynamic())
		bodies.ActivateBody(id_a);
	if (desc->body_b >= 0 && w->bodies[(size_t)desc->body_b].added && b->IsDynamic())
		bodies.ActivateBody(id_b);
	for (size_t index = 0; index < w->joints.size(); index++)
	{
		if (!w->joints[index].constraint)
		{
			w->joints[index] = slot;
			return (int)index;
		}
	}
	w->joints.push_back(slot);
	return (int)w->joints.size() - 1;
}

void rukus_joint_destroy(rukus_world *world, int joint)
{
	world_state *w = state(world);

	if (!w || joint < 0 || joint >= (int)w->joints.size())
		return;
	joint_drop(w, joint);
}

void rukus_joint_set_enabled(rukus_world *world, int joint, int enabled)
{
	world_state *w = state(world);

	if (!w || joint < 0 || joint >= (int)w->joints.size() || !w->joints[(size_t)joint].constraint)
		return;
	w->joints[(size_t)joint].constraint->SetEnabled(enabled != 0);
}

int rukus_joint_enabled(rukus_world const *world, int joint)
{
	world_state const *w = state(world);

	if (!w || joint < 0 || joint >= (int)w->joints.size() || !w->joints[(size_t)joint].constraint)
		return 0;
	return w->joints[(size_t)joint].constraint->GetEnabled() ? 1 : 0;
}

float rukus_joint_position(rukus_world const *world, int joint)
{
	world_state const *w = state(world);

	if (!w || joint < 0 || joint >= (int)w->joints.size() || !w->joints[(size_t)joint].constraint)
		return 0.f;
	joint_slot const &slot = w->joints[(size_t)joint];
	if (slot.kind == RUKUS_JOINT_HINGE)
		return static_cast<HingeConstraint const *>(slot.constraint.GetPtr())->GetCurrentAngle();
	if (slot.kind == RUKUS_JOINT_SLIDER)
		return static_cast<SliderConstraint const *>(slot.constraint.GetPtr())->GetCurrentPosition();
	return 0.f;
}

}
