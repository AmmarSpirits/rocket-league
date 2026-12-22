// Slipstrike core: ball flight, bounce, spin and rolling.
#pragma once

#include "Slip/Arena.h"

namespace slip
{
struct BallTuning
{
	Real radius = 96.0;
	Real gravity = -670.0;
	Real restitution = 0.62;
	Real friction = 0.32;
	Real drag = 0.028;        // fraction of speed lost per second in flight
	Real rollingDrag = 0.22;  // extra loss per second while rolling
	Real inertia = 0.5;       // I = inertia * m * r^2, between a solid ball and a shell
	Real maxSpeed = 6000.0;
	Real maxSpin = 9.0;
	Real restSpeed = 45.0;    // impacts slower than this do not bounce
};

struct BallState
{
	Vec3 pos, vel, spin;
};

struct BallImpact
{
	bool hit = false;
	Real speed = 0.0; // closing speed, drives sound and particles
	Vec3 point, normal;
};

inline void StepBall(BallState& s, const BallTuning& t, const Arena& arena, Real dt, BallImpact* impact = nullptr)
{
	s.vel.z += t.gravity * dt;
	s.vel *= 1.0 - t.drag * dt;
	s.vel = ClampLength(s.vel, t.maxSpeed);
	s.pos += s.vel * dt;

	bool rolling = false;
	// Several passes so the ball settles correctly where two surfaces meet.
	for (int pass = 0; pass < 5; ++pass)
	{
		const Real gap = arena.Clearance(s.pos) - t.radius;
		if (gap >= 0.0) break;
		const Vec3 n = arena.Normal(s.pos);
		s.pos -= n * gap;

		const Real vn = Dot(s.vel, n);
		if (vn >= 0.0) continue;
		const bool bounce = -vn > t.restSpeed;
		rolling |= !bounce;
		const Real jn = -(1.0 + (bounce ? t.restitution : 0.0)) * vn;
		const Vec3 arm = n * -t.radius;
		Vec3 slip = s.vel + Cross(s.spin, arm);
		slip -= n * Dot(slip, n);
		const Real slipSpeed = Length(slip);
		s.vel += n * jn;
		if (slipSpeed > 1e-6)
		{
			const Real jt = std::min(t.friction * jn, slipSpeed * t.inertia / (1.0 + t.inertia));
			const Vec3 dv = slip * (-jt / slipSpeed);
			s.vel += dv;
			s.spin += Cross(arm, dv) * (1.0 / (t.inertia * t.radius * t.radius));
		}
		if (impact && -vn > impact->speed)
		{
			impact->hit = true;
			impact->speed = -vn;
			impact->normal = n;
			impact->point = s.pos + arm;
		}
	}
	if (rolling)
	{
		s.vel *= 1.0 - t.rollingDrag * dt;
		s.spin *= 1.0 - t.rollingDrag * dt;
	}
	s.spin = ClampLength(s.spin, t.maxSpin);
}
} // namespace slip
