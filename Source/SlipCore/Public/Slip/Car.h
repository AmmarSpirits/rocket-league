// Slipstrike core: one rocket car. Suspension, grip, wall driving, jumps, dodges, air control, boost.
// Rotation signs (matching Unreal axes): +Y spin is nose down, +Z spin turns right, -X spin rolls right.
#pragma once

#include "Slip/Arena.h"

namespace slip
{
struct CarInput
{
	Real throttle = 0.0; // -1 reverse .. 1 forward
	Real steer = 0.0;    // + right
	Real pitch = 0.0;    // + nose down
	Real yaw = 0.0;      // + right
	Real roll = 0.0;     // + right
	bool jump = false, boost = false, slide = false;
};

struct CarTuning
{
	Vec3 hull{61.0, 43.0, 19.0};     // collision box half size
	Vec3 hullOffset{8.0, 0.0, 9.0};  // box centre relative to centre of mass
	Real mass = 180.0;
	Real gravity = -670.0;
	Real maxSpeed = 2350.0, fastSpeed = 2200.0;

	Real wheelFront = 50.0, wheelRear = -44.0, wheelSide = 37.0, wheelTop = 2.0, wheelRadius = 15.0;
	Real suspRest = 36.0, suspStiff = 200.0, suspDamp = 17.0;
	Real suspDroop = 8.0; // tyres keep gripping this far past full extension, e.g. where a ramp flattens out

	Real driveSpeed = 1450.0, driveAccel = 1650.0, driveAccelTop = 180.0;
	Real brake = 3500.0, coast = 520.0, airThrottle = 66.0;
	Real grip = 16.0, slideGrip = 1.2, maxGripAccel = 5200.0;
	Real turnRate = 14.0, slideTurnRate = 5.0, slideTurnGain = 1.5;
	Real stick = 420.0, stickPerSpeed = 0.28; // pull towards the surface, enables walls and ceiling
	Real cling = 1800.0; // how hard grounded tyres resist being bounced off the surface
	Real landingAlign = 60.0;
	Real settleAlign = 120.0, settleDamp = 14.0; // keeps the chassis level with the surface it drives on

	Real boostAccel = 1000.0, boostUse = 32.0;

	Real jumpSpeed = 300.0, jumpLift = 1400.0, jumpLiftTime = 0.2, secondJumpWindow = 1.35;
	Real dodgeSpeed = 510.0, dodgeTime = 0.65, dodgeSpin = 11.0;

	Real airPitch = 13.0, airYaw = 9.5, airRoll = 34.0;
	Real airPitchDamp = 2.9, airYawDamp = 2.0, airRollDamp = 4.6;
	Real maxSpin = 5.5, maxDodgeSpin = 12.0;

	Real hullBounce = 0.25, hullFriction = 0.22;

	Vec3 Inertia() const // per unit mass
	{
		const Vec3 q(hull.x * hull.x, hull.y * hull.y, hull.z * hull.z);
		return {(q.y + q.z) / 3.0, (q.x + q.z) / 3.0, (q.x + q.y) / 3.0};
	}
	Vec3 Wheel(int i) const { return {i < 2 ? wheelFront : wheelRear, (i & 1) ? wheelSide : -wheelSide, wheelTop}; }
	Real RideHeight() const { return suspRest - (stick - gravity) / suspStiff - wheelTop; }
	Real HullRadius() const { return Length(hull); }
	Real TurnRadius(Real speed) const { return 150.0 + speed * (0.105 + speed * 0.000155); }
	Real DriveAccel(Real speed) const
	{
		const Real knee = driveSpeed - 50.0;
		if (speed < knee) return Lerp(driveAccel, driveAccelTop, speed / knee);
		return speed < driveSpeed ? Lerp(driveAccelTop, 0.0, (speed - knee) / 50.0) : 0.0;
	}
};

struct CarState
{
	Vec3 pos, vel, spin; // spin is world-space angular velocity
	Quat rot;
	Real boost = 34.0;

	Real wheelDrop[4] = {36.0, 36.0, 36.0, 36.0}; // anchor to ground, for wheel visuals
	bool wheelDown[4] = {false, false, false, false};
	int wheelsDown = 0;
	Vec3 ground{0.0, 0.0, 1.0};
	Real groundTime = 0.0, airTime = 0.0;

	bool jumpHeld = false, jumped = false, usedSecond = false, lifting = false;
	Real jumpTime = 0.0;
	Real dodge = -1.0; // seconds into a dodge, negative when not dodging
	Vec3 dodgeFwd, dodgeSide;
	Real dodgePitch = 0.0, dodgeRoll = 0.0;

	bool boosting = false, sliding = false, fast = false, hullTouch = false;
	Real sinceHullFloor = 10.0; // time since the body, not the wheels, touched the floor
	Real flippedTime = 0.0, righting = 0.0;
	Real sinceBallHit = 10.0;

	Vec3 Forward() const { return rot.Rotate({1.0, 0.0, 0.0}); }
	Vec3 Right() const { return rot.Rotate({0.0, 1.0, 0.0}); }
	Vec3 Up() const { return rot.Rotate({0.0, 0.0, 1.0}); }
	bool Grounded() const { return wheelsDown >= 3; }

	static CarState Spawn(const Vec3& where, Real yaw, const CarTuning& t)
	{
		CarState s;
		s.pos = {where.x, where.y, where.z + t.RideHeight()};
		s.rot = Quat::FromAxisAngle({0.0, 0.0, 1.0}, yaw);
		return s;
	}
};

struct CarEvents
{
	bool jump = false, secondJump = false, dodge = false, landed = false;
	Real landSpeed = 0.0, hullImpact = 0.0;
	Vec3 hullPoint, hullNormal;
};

// Angular velocity change from a (mass-normalised) angular impulse.
inline Vec3 SpinFrom(const CarState& s, const Vec3& inertia, const Vec3& angularImpulse)
{
	const Vec3 l = s.rot.Unrotate(angularImpulse);
	return s.rot.Rotate({l.x / inertia.x, l.y / inertia.y, l.z / inertia.z});
}

namespace detail
{
inline void HullVsArena(CarState& s, const CarTuning& t, const Arena& arena, CarEvents* ev)
{
	s.hullTouch = false;
	const Vec3 centre = s.pos + s.rot.Rotate(t.hullOffset);
	if (arena.Clearance(centre) > t.HullRadius() + 2.0) return;

	// Sample the box surface densely enough that goal posts cannot slip between points.
	Vec3 arms[66];
	int count = 0;
	for (int ix = -2; ix <= 2; ++ix)
		for (int iy = -2; iy <= 2; ++iy)
			for (int iz = -1; iz <= 1; ++iz)
				if (std::abs(ix) == 2 || std::abs(iy) == 2 || iz != 0)
					arms[count++] = s.rot.Rotate(t.hullOffset + Vec3(t.hull.x * ix * 0.5, t.hull.y * iy * 0.5, t.hull.z * iz));

	const Vec3 inertia = t.Inertia();
	for (int pass = 0; pass < 5; ++pass)
	{
		Real deepest = 0.0, weight = 0.0;
		Vec3 arm, n;
		for (int i = 0; i < count; ++i)
		{
			const Vec3 p = s.pos + arms[i];
			const Real c = arena.Clearance(p);
			if (c >= 0.0) continue;
			deepest = std::max(deepest, -c);
			weight -= c;
			arm -= arms[i] * c;
			n -= arena.Normal(p) * c;
		}
		if (weight <= 0.0) break;
		s.hullTouch = true;
		arm *= 1.0 / weight;
		n = Normalized(n);
		if (n.z > 0.5) s.sinceHullFloor = 0.0;
		s.pos += n * deepest;

		const Vec3 v = s.vel + Cross(s.spin, arm);
		const Real vn = Dot(v, n);
		if (vn >= 0.0) continue;
		if (ev && -vn > ev->hullImpact)
		{
			ev->hullImpact = -vn;
			ev->hullPoint = s.pos + arm;
			ev->hullNormal = n;
		}
		auto effective = [&](const Vec3& dir) { return 1.0 + Dot(Cross(SpinFrom(s, inertia, Cross(arm, dir)), arm), dir); };
		const Real jn = -(1.0 + (vn < -120.0 ? t.hullBounce : 0.0)) * vn / effective(n);
		Vec3 j = n * jn;
		const Vec3 slip = v - n * vn;
		const Real slipSpeed = Length(slip);
		if (slipSpeed > 1e-6)
		{
			const Vec3 dir = slip * (1.0 / slipSpeed);
			j -= dir * std::min(t.hullFriction * jn, slipSpeed / effective(dir));
		}
		s.vel += j;
		s.spin += SpinFrom(s, inertia, Cross(arm, j));
	}
}
} // namespace detail

inline void StepCar(CarState& s, const CarInput& in, const CarTuning& t, const Arena& arena, Real dt, CarEvents* ev = nullptr)
{
	const Vec3 worldUp(0.0, 0.0, 1.0);
	const Vec3 inertia = t.Inertia();
	const Vec3 startVel = s.vel;
	s.sinceBallHit += dt;
	s.sinceHullFloor += dt;
	if (s.jumped) s.jumpTime += dt;
	const bool leaving = s.jumped && s.jumpTime < 0.1; // just jumped: do not let the wheels grab again

	// --- Suspension -----------------------------------------------------------------------------
	const Vec3 up0 = s.Up();
	Vec3 dVel, dSpin, normalSum;
	s.wheelsDown = 0;
	for (int i = 0; i < 4; ++i)
	{
		const Vec3 arm = s.rot.Rotate(t.Wheel(i));
		const Vec3 top = s.pos + arm;
		Real dist = t.suspRest;
		s.wheelDown[i] = false;
		s.wheelDrop[i] = t.suspRest;
		if (leaving || !arena.Raycast(top, -up0, t.suspRest + t.suspDroop, dist)) continue;
		const Vec3 n = arena.Normal(top - up0 * dist);
		if (Dot(n, up0) < 0.35) continue;
		s.wheelDown[i] = true;
		s.wheelDrop[i] = dist;
		++s.wheelsDown;
		normalSum += n;
		Real push = t.suspStiff * std::max(0.0, t.suspRest - dist) - t.suspDamp * Dot(s.vel + Cross(s.spin, arm), n);
		if (dist > t.suspRest) push = std::min(push, 0.0); // fully extended: the spring cannot push
		push = std::max(push, s.groundTime > 0.0 ? -t.cling : 0.0);
		const Vec3 j = n * (push * 0.25 * dt);
		dVel += j;
		dSpin += SpinFrom(s, inertia, Cross(arm, j));
	}
	if (s.wheelsDown > 0) s.ground = Normalized(normalSum);
	const Vec3 n = s.ground;

	if (s.Grounded())
	{
		if (s.airTime > 0.08 && ev)
		{
			ev->landed = true;
			ev->landSpeed = std::max(0.0, -Dot(startVel, n));
		}
		s.groundTime += dt;
		s.airTime = 0.0;
		s.jumped = s.usedSecond = s.lifting = false;
		s.jumpTime = s.righting = 0.0;
		if (s.dodge > 0.3) s.dodge = -1.0;
	}
	else
	{
		s.groundTime = 0.0;
		s.airTime += dt;
	}

	// --- Follow curved surfaces: carry velocity and heading around the bend with no speed loss ---
	if (s.groundTime > 0.03)
	{
		const Vec3 a = arena.Normal(s.pos), b = arena.Normal(s.pos + s.vel * dt);
		const Vec3 axis = Cross(a, b);
		const Real sine = Length(axis);
		if (sine > 1e-7 && Dot(a, b) > 0.95 && Dot(a, n) > 0.9 && Dot(s.vel, b - a) < 0.0)
		{
			const Quat turn = Quat::FromAxisAngle(axis * (1.0 / sine), std::asin(Clamp(sine, 0.0, 1.0)));
			s.vel = turn.Rotate(s.vel);
			s.spin = turn.Rotate(s.spin);
			s.rot = turn * s.rot;
			s.rot.Normalize();
		}
	}
	s.vel += dVel;
	s.spin += dSpin;
	if (s.groundTime > 0.03)
	{
		// The bend above already turned the car, so any leftover pitch or roll relative to the surface
		// is settled here. Without this the springs turn it a second time and lift the front wheels.
		const Vec3 surface = arena.Normal(s.pos);
		if (Dot(surface, n) > 0.9)
		{
			const Vec3 tilt = s.spin - surface * Dot(s.spin, surface);
			s.spin -= tilt * (1.0 - std::exp(-t.settleDamp * dt));
			s.spin += Cross(s.Up(), surface) * (t.settleAlign * dt);
		}
	}
	const Vec3 f = s.Forward(), u = s.Up();

	// --- Gravity and boost ----------------------------------------------------------------------
	const bool dodging = s.dodge >= 0.0;
	s.vel.z += t.gravity * dt * (dodging && s.dodge < 0.25 ? 0.35 : 1.0);
	s.boosting = in.boost && s.boost > 0.0;
	if (s.boosting)
	{
		s.boost = std::max(0.0, s.boost - t.boostUse * dt);
		s.vel += f * (t.boostAccel * dt);
	}
	const Real throttle = s.boosting ? 1.0 : Clamp(in.throttle, -1.0, 1.0);

	// --- Tyres ----------------------------------------------------------------------------------
	s.sliding = false;
	if (s.wheelsDown > 0)
	{
		const Real hold = s.wheelsDown * 0.25;
		const Vec3 fwd = Normalized(f - n * Dot(f, n), f);
		const Vec3 side = Cross(n, fwd);
		const Real vf = Dot(s.vel, fwd), vs = Dot(s.vel, side), speed = std::fabs(vf);
		const bool steep = n.z < 0.5;
		s.sliding = in.slide && Length(s.vel) > 250.0;

		Real dv;
		if (std::fabs(throttle) > 0.02)
		{
			const bool braking = throttle * vf < 0.0 && speed > 25.0;
			dv = braking ? std::copysign(std::min(t.brake * dt, speed), throttle) : throttle * t.DriveAccel(speed) * dt;
		}
		else dv = steep ? 0.0 : -std::copysign(std::min(t.coast * dt, speed), vf);
		s.vel += fwd * (dv * hold);

		// Parked on a wall the tyres let go, so the car slides back down.
		Real grip = in.slide ? t.slideGrip : t.grip;
		if (steep) grip *= Clamp(Length(s.vel) / 500.0 + std::fabs(throttle), 0.05, 1.0);
		const Real limit = t.maxGripAccel * dt;
		s.vel += side * (Clamp(-vs * (1.0 - std::exp(-grip * dt)), -limit, limit) * hold);

		const Real wanted = Clamp(in.steer, -1.0, 1.0) * vf / t.TurnRadius(speed) * (in.slide ? t.slideTurnGain : 1.0);
		const Real rate = in.slide ? t.slideTurnRate : t.turnRate;
		s.spin += n * ((wanted - Dot(s.spin, n)) * (1.0 - std::exp(-rate * dt)) * hold);

		s.vel -= n * ((t.stick + t.stickPerSpeed * Length(s.vel)) * dt * hold);
		if (!s.Grounded()) s.spin += Cross(u, n) * (t.landingAlign * dt);
	}
	else if (!dodging && s.righting <= 0.0)
	{
		// --- Air control ------------------------------------------------------------------------
		Vec3 w = s.rot.Unrotate(s.spin);
		w.x += (-Clamp(in.roll, -1.0, 1.0) * t.airRoll - w.x * t.airRollDamp) * dt;
		w.y += (Clamp(in.pitch, -1.0, 1.0) * t.airPitch - w.y * t.airPitchDamp) * dt;
		w.z += (Clamp(in.yaw, -1.0, 1.0) * t.airYaw - w.z * t.airYawDamp) * dt;
		s.spin = s.rot.Rotate(w);
		s.vel += f * (throttle * t.airThrottle * dt);
	}

	// --- Jump, double jump, dodge, self-righting --------------------------------------------------
	const bool press = in.jump && !s.jumpHeld;
	s.jumpHeld = in.jump;
	s.flippedTime = (s.sinceHullFloor < 0.1 && s.wheelsDown == 0 && u.z < 0.6) ? s.flippedTime + dt : 0.0;
	if ((press && s.flippedTime > 0.04) || s.flippedTime > 1.6)
	{
		s.righting = 0.8;
		s.flippedTime = 0.0;
		s.vel.z += 290.0;
		s.dodge = -1.0;
		if (ev) ev->jump = true;
	}
	else if (press && s.Grounded())
	{
		s.vel += u * t.jumpSpeed;
		s.jumped = s.lifting = true;
		s.jumpTime = 0.0;
		if (ev) ev->jump = true;
	}
	else if (press && !s.usedSecond && s.righting <= 0.0 && (!s.jumped || s.jumpTime < t.secondJumpWindow))
	{
		s.usedSecond = true;
		s.lifting = false;
		const Real forward = Clamp(in.pitch, -1.0, 1.0), sideways = Clamp(in.yaw + in.roll, -1.0, 1.0);
		const Real mag = std::hypot(forward, sideways);
		if (mag > 0.5)
		{
			s.dodge = 0.0;
			s.dodgeFwd = Normalized({f.x, f.y, 0.0}, Normalized({-u.x, -u.y, 0.0}, {1.0, 0.0, 0.0}));
			s.dodgeSide = Cross(worldUp, s.dodgeFwd);
			s.dodgePitch = forward / mag;
			s.dodgeRoll = sideways / mag;
			s.vel += (s.dodgeFwd * s.dodgePitch + s.dodgeSide * s.dodgeRoll) * t.dodgeSpeed;
			if (s.vel.z < 0.0) s.vel.z *= 0.3;
			if (ev) ev->dodge = true;
		}
		else
		{
			s.vel += u * t.jumpSpeed;
			if (ev) ev->secondJump = true;
		}
	}
	if (s.lifting)
	{
		if (in.jump && s.jumpTime < t.jumpLiftTime) s.vel += u * (t.jumpLift * dt);
		else s.lifting = false;
	}
	if (s.dodge >= 0.0)
	{
		// One clean revolution. Pulling the opposite way cancels the pitch part.
		const Real ramp = 0.08;
		const Real shape = Clamp(std::min(s.dodge + dt, t.dodgeTime - s.dodge) / ramp, 0.0, 1.0);
		const Real keep = 1.0 - Clamp(-in.pitch * s.dodgePitch, 0.0, 1.0);
		s.spin = (s.dodgeSide * (s.dodgePitch * keep) - s.dodgeFwd * s.dodgeRoll) * (t.dodgeSpin * shape);
		s.dodge += dt;
		if (s.dodge >= t.dodgeTime) s.dodge = -1.0;
	}
	if (s.righting > 0.0)
	{
		s.righting -= dt;
		const Real angle = std::acos(Clamp(u.z, -1.0, 1.0));
		s.spin = Normalized(Cross(u, worldUp), f) * std::min(6.5, angle * 9.0);
	}

	// --- Integrate --------------------------------------------------------------------------------
	s.vel = ClampLength(s.vel, t.maxSpeed);
	s.spin = ClampLength(s.spin, s.dodge >= 0.0 || s.righting > 0.0 ? t.maxDodgeSpin : t.maxSpin);
	s.pos += (startVel + s.vel) * (0.5 * dt);
	s.rot.Integrate(s.spin, dt);
	detail::HullVsArena(s, t, arena, ev);
	const Real speed = Length(s.vel);
	s.fast = speed > (s.fast ? t.fastSpeed - 100.0 : t.fastSpeed);
}
} // namespace slip
