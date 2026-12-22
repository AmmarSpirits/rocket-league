// Slipstrike core: everything that moves, plus contacts between cars and the ball.
#pragma once

#include "Slip/Ball.h"
#include "Slip/Car.h"

#include <vector>

namespace slip
{
struct ContactEvent
{
	int a = -1, b = -1; // car indices; b is -1 for the ball
	Real speed = 0.0;
	Vec3 point, normal;
};

class PhysicsWorld
{
public:
	Arena arena;
	BallTuning ballTuning;
	CarTuning carTuning;
	Real ballMass = 30.0;

	BallState ball;
	bool ballActive = true; // off while a goal is being celebrated
	std::vector<CarState> cars;
	std::vector<CarInput> inputs;

	// Results of the latest step.
	BallImpact ballImpact;
	std::vector<CarEvents> carEvents;
	std::vector<ContactEvent> contacts;
	int lastTouch = -1;
	bool flip = false; // swaps processing order every step, so no seat gets to the ball first by default

	int AddCar(const CarState& s)
	{
		cars.push_back(s);
		inputs.emplace_back();
		carEvents.emplace_back();
		return int(cars.size()) - 1;
	}

	void Step(Real dt)
	{
		contacts.clear();
		flip = !flip;
		ballImpact = BallImpact();
		for (size_t i = 0; i < cars.size(); ++i)
		{
			carEvents[i] = CarEvents();
			StepCar(cars[i], inputs[i], carTuning, arena, dt, &carEvents[i]);
		}
		if (ballActive) StepBall(ball, ballTuning, arena, dt, &ballImpact);
		for (size_t i = 0; i < cars.size(); ++i)
			for (size_t j = i + 1; j < cars.size(); ++j) CarVsCar(int(i), int(j));
		if (!ballActive) return;
		for (int pass = 0; pass < 3; ++pass)
		{
			bool any = false;
			for (size_t k = 0; k < cars.size(); ++k) any |= CarVsBall(int(flip ? cars.size() - 1 - k : k), pass == 0);
			if (!any) break;
			StepBall(ball, ballTuning, arena, 0.0); // zero time: only pushes the ball back inside the walls
		}
		// If the ball is still pinned between a car and a wall, the car is the one that gives way.
		for (CarState& c : cars)
		{
			Vec3 point, n; Real depth;
			if (!Overlap(c, point, n, depth)) continue;
			c.pos -= n * depth;
			const Real into = Dot(c.vel - ball.vel, n);
			if (into > 0.0) c.vel -= n * into;
		}
	}

	// How far the ball is inside a car's hull. False when they are apart.
	bool Overlap(const CarState& c, Vec3& point, Vec3& n, Real& depth) const
	{
		const Vec3 centre = c.pos + c.rot.Rotate(carTuning.hullOffset), h = carTuning.hull;
		const Vec3 l = c.rot.Unrotate(ball.pos - centre);
		const Vec3 q(Clamp(l.x, -h.x, h.x), Clamp(l.y, -h.y, h.y), Clamp(l.z, -h.z, h.z));
		const Vec3 d = l - q;
		const Real dist = Length(d);
		if (dist >= ballTuning.radius) return false;
		Vec3 local;
		if (dist > 1e-6)
		{
			local = d * (1.0 / dist);
			depth = ballTuning.radius - dist;
		}
		else // ball centre is inside the hull: leave through the nearest face
		{
			const Real gx = h.x - std::fabs(l.x), gy = h.y - std::fabs(l.y), gz = h.z - std::fabs(l.z);
			if (gz <= gx && gz <= gy) { local = {0.0, 0.0, l.z < 0.0 ? -1.0 : 1.0}; depth = ballTuning.radius + gz; }
			else if (gy <= gx) { local = {0.0, l.y < 0.0 ? -1.0 : 1.0, 0.0}; depth = ballTuning.radius + gy; }
			else { local = {l.x < 0.0 ? -1.0 : 1.0, 0.0, 0.0}; depth = ballTuning.radius + gx; }
		}
		n = c.rot.Rotate(local);
		point = centre + c.rot.Rotate(q);
		return true;
	}

private:
	bool CarVsBall(int index, bool canStrike)
	{
		CarState& c = cars[size_t(index)];
		Vec3 point, n; Real depth;
		if (!Overlap(c, point, n, depth)) return false;
		lastTouch = index;
		const Real wb = 1.0 / ballMass, wc = 1.0 / carTuning.mass;
		ball.pos += n * (depth * wb / (wb + wc));
		c.pos -= n * (depth * wc / (wb + wc));

		const Vec3 inertia = carTuning.Inertia();
		const Vec3 rc = point - c.pos, rb = n * -ballTuning.radius;
		const Vec3 rel = ball.vel + Cross(ball.spin, rb) - c.vel - Cross(c.spin, rc);
		const Real closing = -Dot(rel, n);
		if (closing <= 0.0) return true;

		const Real kn = wb + wc * (1.0 + Dot(Cross(SpinFrom(c, inertia, Cross(rc, n)), rc), n));
		const Real jn = (1.0 + (closing > 120.0 ? 0.2 : 0.0)) * closing / kn;
		Vec3 j = n * jn;
		const Vec3 slip = rel + n * closing;
		const Real slipSpeed = Length(slip);
		if (slipSpeed > 1e-6)
		{
			const Real kt = wb * (1.0 + 1.0 / ballTuning.inertia) + wc;
			j -= slip * (std::min(0.45 * jn, slipSpeed / kt) / slipSpeed);
		}
		ball.vel += j * wb;
		ball.spin += Cross(rb, j) * (wb / (ballTuning.inertia * ballTuning.radius * ballTuning.radius));
		c.vel -= j * wc;
		c.spin -= SpinFrom(c, inertia, Cross(rc, j)) * wc;

		// Arcade strike: solid hits send the ball further than plain physics, soft touches are untouched.
		if (canStrike && closing > 160.0 && c.sinceBallHit > 0.12)
		{
			Vec3 dir = n * 0.75 + c.Forward() * (0.25 * (Dot(c.vel, c.Forward()) >= 0.0 ? 1.0 : -1.0));
			if (dir.z > 0.0) dir.z *= 0.6;
			const Real gain = Lerp(0.62, 0.34, Clamp((closing - 500.0) / 3500.0, 0.0, 1.0));
			ball.vel += Normalized(dir, n) * (closing * gain * Clamp((closing - 160.0) / 200.0, 0.0, 1.0));
		}
		ball.vel = ClampLength(ball.vel, ballTuning.maxSpeed);
		ball.spin = ClampLength(ball.spin, ballTuning.maxSpin);
		if (canStrike) contacts.push_back({index, -1, closing, point, n});
		c.sinceBallHit = 0.0;
		return true;
	}

	void CarVsCar(int ia, int ib)
	{
		CarState& a = cars[size_t(ia)];
		CarState& b = cars[size_t(ib)];
		const Vec3 h = carTuning.hull;
		const Vec3 ca = a.pos + a.rot.Rotate(carTuning.hullOffset), cb = b.pos + b.rot.Rotate(carTuning.hullOffset);
		const Vec3 d = cb - ca;
		if (LengthSq(d) > 4.0 * LengthSq(h)) return;
		const Vec3 A[3] = {a.Forward(), a.Right(), a.Up()}, B[3] = {b.Forward(), b.Right(), b.Up()};
		const Real he[3] = {h.x, h.y, h.z};

		Real best = 1e18, depth = 0.0;
		Vec3 n;
		auto separated = [&](Vec3 axis, Real bias) {
			const Real len = Length(axis);
			if (len < 1e-4) return false;
			axis *= 1.0 / len;
			Real reach = 0.0;
			for (int i = 0; i < 3; ++i) reach += he[i] * (std::fabs(Dot(A[i], axis)) + std::fabs(Dot(B[i], axis)));
			const Real along = Dot(d, axis), overlap = reach - std::fabs(along);
			if (overlap < 0.0) return true;
			if (overlap * bias < best) { best = overlap * bias; depth = overlap; n = along < 0.0 ? -axis : axis; }
			return false;
		};
		for (int i = 0; i < 3; ++i) if (separated(A[i], 1.0) || separated(B[i], 1.0)) return;
		for (int i = 0; i < 3; ++i) for (int k = 0; k < 3; ++k) if (separated(Cross(A[i], B[k]), 1.1)) return;

		// Contact point: average of corners poking into the other hull, else between the nearest corners.
		Vec3 sum, supA, supB; int hits = 0; Real farA = -1e18, farB = -1e18;
		for (int k = 0; k < 8; ++k)
		{
			const Vec3 corner((k & 1) ? h.x : -h.x, (k & 2) ? h.y : -h.y, (k & 4) ? h.z : -h.z);
			const Vec3 pa = ca + a.rot.Rotate(corner), pb = cb + b.rot.Rotate(corner);
			auto inside = [&](const Vec3& l) { return std::fabs(l.x) <= h.x + 0.5 && std::fabs(l.y) <= h.y + 0.5 && std::fabs(l.z) <= h.z + 0.5; };
			if (inside(b.rot.Unrotate(pa - cb))) { sum += pa; ++hits; }
			if (inside(a.rot.Unrotate(pb - ca))) { sum += pb; ++hits; }
			if (Dot(pa, n) > farA) { farA = Dot(pa, n); supA = pa; }
			if (-Dot(pb, n) > farB) { farB = -Dot(pb, n); supB = pb; }
		}
		const Vec3 point = hits ? sum * (1.0 / hits) : (supA + supB) * 0.5;

		a.pos -= n * (depth * 0.5);
		b.pos += n * (depth * 0.5);
		const Vec3 inertia = carTuning.Inertia(), ra = point - a.pos, rb = point - b.pos;
		const Vec3 rel = b.vel + Cross(b.spin, rb) - a.vel - Cross(a.spin, ra);
		const Real closing = -Dot(rel, n);
		if (closing <= 0.0) return;
		const Real k = 2.0 + Dot(Cross(SpinFrom(a, inertia, Cross(ra, n)), ra), n) + Dot(Cross(SpinFrom(b, inertia, Cross(rb, n)), rb), n);
		const Real jn = (1.0 + (closing > 100.0 ? 0.35 : 0.0)) * closing / k;
		Vec3 j = n * jn;
		const Vec3 slip = rel + n * closing;
		const Real slipSpeed = Length(slip);
		if (slipSpeed > 1e-6) j -= slip * (std::min(0.15 * jn, slipSpeed / k) / slipSpeed);
		a.vel -= j; b.vel += j;
		a.spin -= SpinFrom(a, inertia, Cross(ra, j));
		b.spin += SpinFrom(b, inertia, Cross(rb, j));
		contacts.push_back({ia, ib, closing, point, n});
	}
};
} // namespace slip
