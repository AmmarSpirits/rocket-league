// Headless checks for the car: every move in the control list, plus collisions and a stress run.
#include "Slip/PhysicsWorld.h"
#include "testing.h"
#include <chrono>

static const Real PI_ = 3.14159265358979323846;
static PhysicsWorld Solo(const Vec3& at, Real yaw)
{
	PhysicsWorld w; w.ball.pos = {-5000, 0, 96};
	w.AddCar(CarState::Spawn(at, yaw, w.carTuning)); w.cars[0].boost = 100; return w;
}
template <class F> static void Run(PhysicsWorld& w, Real seconds, F&& each)
{
	const int n = int(seconds / DT + 0.5);
	for (int i = 0; i < n; ++i) { each(i * DT); w.Step(DT); }
}
static void Idle(PhysicsWorld& w, Real seconds) { for (auto& i : w.inputs) i = CarInput(); Run(w, seconds, [](Real) {}); }

static void TestDriving()
{
	std::printf("Driving\n");
	PhysicsWorld w = Solo({-4000, 0, 0}, 0); CarState& c = w.cars[0]; CarInput& in = w.inputs[0];
	const Vec3 p0 = c.pos; Idle(w, 3);
	EXPECT(c.wheelsDown == 4 && Length(c.vel) < 0.5 && Length(c.pos - p0) < 1, "parks still on four wheels (speed %.3f, moved %.2f)", Length(c.vel), Length(c.pos - p0));
	in.throttle = 1; Run(w, 1, [](Real) {}); const Real v1 = c.vel.x;
	Run(w, 2, [](Real) {});
	EXPECT(v1 > 1000 && c.vel.x > 1380 && c.vel.x <= 1455, "accelerates: %.0f after 1 s, %.0f after 3 s", v1, c.vel.x);
	in.throttle = -1; Real t = 0; while (c.vel.x > 0 && t < 3) { w.Step(DT); t += DT; }
	EXPECT(t < 0.6, "brakes to a stop in %.2f s", t);
	Run(w, 1, [](Real) {}); EXPECT(c.vel.x < -800, "reverses at %.0f", c.vel.x);

	PhysicsWorld b = Solo({-5000, 1500, 0}, 0); b.inputs[0].throttle = 1; b.inputs[0].boost = true;
	Real top = 0; t = 0; while (b.cars[0].boost > 0) { b.Step(DT); t += DT; top = std::max(top, Length(b.cars[0].vel)); }
	EXPECT(top > 2300 && b.carTuning.fastSpeed < top && std::fabs(t - 3.125) < 0.05, "boost reaches %.0f and a full tank lasts %.2f s", top, t);

	auto turn = [](bool slide) { PhysicsWorld x = Solo({-2000, 0, 0}, 0); x.inputs[0].throttle = 1; Run(x, 1.2, [](Real) {});
		x.inputs[0].steer = 1; x.inputs[0].slide = slide; Run(x, 0.6, [](Real) {}); const CarState& s = x.cars[0];
		const Real yaw = std::atan2(s.Forward().y, s.Forward().x), course = std::atan2(s.vel.y, s.vel.x); return Vec3(yaw, course, s.wheelsDown); };
	const Vec3 g = turn(false), sl = turn(true);
	EXPECT(g.x > 0.8 && std::fabs(g.x - g.y) < 0.3 && g.z == 4, "steers right with grip (turned %.0f deg, slip %.0f deg)", g.x * 57.3, (g.x - g.y) * 57.3);
	EXPECT(sl.x > g.x && sl.x - sl.y > 0.45 && sl.z == 4, "powerslide swings the tail (turned %.0f deg, slip %.0f deg)", sl.x * 57.3, (sl.x - sl.y) * 57.3);
}

static void TestJumps()
{
	std::printf("Jumps and dodges\n");
	auto apex = [](Real hold, bool second) { PhysicsWorld w = Solo({0, 0, 0}, 0); Idle(w, 0.5); Real top = 0; const Real z0 = w.cars[0].pos.z;
		Run(w, 2.5, [&](Real t) { w.inputs[0].jump = t < hold || (second && t > 0.4 && t < 0.45); top = std::max(top, w.cars[0].pos.z - z0); });
		return w.cars[0].wheelsDown == 4 ? top : -1.0; };
	const Real tap = apex(0.02, false), held = apex(0.25, false), dbl = apex(0.25, true);
	EXPECT(tap > 50 && held > tap * 1.5 && dbl > held * 1.4, "tap %.0f cm, held %.0f cm, double %.0f cm, all land on wheels", tap, held, dbl);

	struct D { const char* name; Real pitch, yaw; } dirs[] = {{"front flip", 1, 0}, {"backflip", -1, 0}, {"side flip", 0, 1}, {"diagonal flip", 0.7, -0.7}};
	for (const D& d : dirs)
	{
		PhysicsWorld w = Solo({0, 0, 0}, 0); Idle(w, 0.5); CarState& c = w.cars[0]; Real turned = 0, gain = 0; bool flipped = false;
		Run(w, 2.6, [&](Real t) { CarInput in; in.jump = t < 0.1 || (t > 0.2 && t < 0.25); if (t > 0.15 && t < 0.3) { in.pitch = d.pitch; in.yaw = d.yaw; } w.inputs[0] = in;
			if (c.dodge >= 0) turned += Length(c.spin) * DT; flipped |= c.Up().z < -0.5; if (t > 0.3 && t < 0.32) gain = c.vel.x * d.pitch + c.vel.y * d.yaw; });
		EXPECT(flipped && turned > 5.6 && turned < 7 && gain > 430 && c.wheelsDown == 4 && c.Up().z > 0.98, "%s: %.0f deg of spin, +%.0f speed, lands on wheels", d.name, turned * 57.3, gain);
	}
}

static void TestAir()
{
	std::printf("Aerial control\n");
	auto spin = [](Real p, Real y, Real r) { PhysicsWorld w = Solo({0, 0, 900}, 0); w.inputs[0].pitch = p; w.inputs[0].yaw = y; w.inputs[0].roll = r; Run(w, 0.3, [](Real) {}); return w.cars[0]; };
	const CarState up = spin(-1, 0, 0), yaw = spin(0, 1, 0), roll = spin(0, 0, 1);
	EXPECT(up.Forward().z > 0.3, "pitch up raises the nose (%.2f)", up.Forward().z);
	EXPECT(yaw.Forward().y > 0.2, "air steer turns right (%.2f)", yaw.Forward().y);
	EXPECT(roll.Right().z < -0.5, "air roll drops the right side (%.2f)", roll.Right().z);
	PhysicsWorld w = Solo({-3000, 0, 0}, 0); Idle(w, 0.3); Real top = 0, at = 0;
	Run(w, 2.6, [&](Real t) { CarInput in; in.jump = t < 0.2; in.pitch = t > 0.05 && t < 0.42 ? -1 : (t < 0.62 && t >= 0.42 ? 0.5 : 0); in.boost = t > 0.1; w.inputs[0] = in; if (w.cars[0].pos.z > top) { top = w.cars[0].pos.z; at = t; } });
	EXPECT(top > 1000, "boosted aerial climbs to %.0f cm by %.1f s", top, at);
}

static void TestWalls()
{
	std::printf("Walls, ceiling and recovery\n");
	for (int boost = 0; boost < 2; ++boost)
	{
		PhysicsWorld w = Solo({0, 1000, 0}, PI_ / 2); CarState& c = w.cars[0]; Real in = 0, out = 0, top = 0; int lost = 0; Vec3 lostAt; bool wall = false, ceiling = false;
		Run(w, 3.2, [&](Real) { w.inputs[0].throttle = 1; w.inputs[0].boost = boost; c.boost = 100; if (c.pos.y < 3540) in = Length(c.vel); if (!out && c.pos.z > 345) out = Length(c.vel);
			if (c.pos.y > 3400 && !ceiling && c.pos.z < 1400 && !c.Grounded()) { ++lost; lostAt = c.pos; } if (c.Up().y < -0.97 && c.wheelsDown == 4) wall = true; if (c.Up().z < -0.97 && c.wheelsDown == 4) ceiling = true; top = std::max(top, c.pos.z); });
		const Real ideal = std::sqrt(std::max(0.0, in * in - 2 * 670 * 317));
		EXPECT(wall && out > ideal * 0.93 && lost == 0, "%s onto the wall: %.0f in, %.0f out, wheels lost for %d steps (last y %.0f z %.0f), top %.0f cm", boost ? "boosts" : "drives", in, out, lost, lostAt.y, lostAt.z, top);
		if (boost) EXPECT(ceiling, "keeps going onto the ceiling");
	}
	PhysicsWorld e = Solo({3000, 3000, 0}, PI_ / 4); Real top = 0; int laps = 0; CarState& ec = e.cars[0];
	Run(e, 3, [&](Real) { e.inputs[0].throttle = 1; e.inputs[0].boost = true; ec.boost = 100; top = std::max(top, ec.pos.z); laps += ec.wheelsDown == 4; });
	EXPECT(top > 900 && e.arena.Clearance(ec.pos) > 0, "climbs a rounded corner to %.0f cm", top);
	for (int press = 0; press < 2; ++press)
	{
		PhysicsWorld w = Solo({0, 0, 60}, 0.4); CarState& c = w.cars[0]; c.rot = c.rot * Quat::FromAxisAngle({1, 0, 0}, PI_ * 0.98); Idle(w, 0.7);
		const bool onRoof = c.Up().z < -0.8 && c.wheelsDown == 0;
		if (press) { Run(w, 1.6, [&](Real t) { w.inputs[0].jump = t < 0.05; }); } else Idle(w, 3.2);
		EXPECT(onRoof && c.wheelsDown == 4 && c.Up().z > 0.98, "on its roof, recovers %s", press ? "with a jump" : "by itself");
	}
}

static void TestContacts()
{
	std::printf("Hitting things\n");
	// Launch the car right next to the ball so the closing speed really is the one named.
	auto strike = [](Real speed) { PhysicsWorld w = Solo({-160 - speed * 0.02, 0, 0}, 0); w.ball.pos = {0, 0, 96}; w.cars[0].vel = {speed, 0, 0}; Real best = 0, closing = 0;
		Run(w, 1, [&](Real) { best = std::max(best, Length(w.ball.vel)); for (auto& e : w.contacts) closing = std::max(closing, e.speed); }); return Vec3(closing, best, 0); };
	const Vec3 nudge = strike(180), soft = strike(500), mid = strike(1400), hard = strike(2300);
	EXPECT(nudge.y > 60 && nudge.y < 220, "gentle nudge at %.0f moves the ball at %.0f", nudge.x, nudge.y);
	EXPECT(soft.y < mid.y && mid.y < hard.y && hard.y > hard.x * 1.2, "harder hits go faster: %.0f->%.0f, %.0f->%.0f, %.0f->%.0f", soft.x, soft.y, mid.x, mid.y, hard.x, hard.y);
	// A driver balancing the ball with throttle alone must be able to keep it on the roof.
	PhysicsWorld d = Solo({-4500, 0, 0}, 0); Idle(d, 0.3); d.cars[0].vel = {500, 0, 0}; d.ball.pos = d.cars[0].pos + Vec3(14, 0, 9 + 19 + 97); d.ball.vel = {500, 0, 0}; Real carried = 0; bool on = true;
	Run(d, 5, [&](Real t) { const Real want = 0.03 * (d.ball.pos.x - d.cars[0].pos.x - 8) + 0.012 * (d.ball.vel.x - d.cars[0].vel.x);
		d.inputs[0].throttle = std::copysign(Clamp(std::fabs(want), 0.03, 1), want); on &= d.ball.pos.z > 125; if (on) carried = t; });
	EXPECT(carried > 4.9, "ball can be dribbled on the roof (held %.1f of 5 s, still moving at %.0f)", carried, d.cars[0].vel.x);

	PhysicsWorld p = Solo({4200, 2000, 0}, 0); p.ball.pos = {4600, 2000, 96}; Real deepest = 0, fastest = 0, clip = 0;
	Run(p, 6, [&](Real) { p.inputs[0].throttle = 1; p.inputs[0].boost = true; p.cars[0].boost = 100; Vec3 a, n; Real dep; if (p.Overlap(p.cars[0], a, n, dep)) deepest = std::max(deepest, dep); fastest = std::max(fastest, Length(p.ball.vel)); clip = std::max(clip, 96 - p.arena.Clearance(p.ball.pos)); });
	EXPECT(deepest < 3 && clip < 1 && fastest <= 6000, "ball pinned to the wall: %.2f cm in car, %.2f cm in wall, top speed %.0f", deepest, clip, fastest);
	PhysicsWorld h = Solo({-700, 0, 0}, 0); h.AddCar(CarState::Spawn({700, 20, 0}, PI_, h.carTuning)); h.ball.pos = {0, 3000, 96}; h.cars[0].vel = {2000, 0, 0}; h.cars[1].vel = {-2000, 0, 0}; Real bump = 0;
	Run(h, 2, [&](Real) { for (auto& e : h.contacts) bump = std::max(bump, e.speed); });
	EXPECT(bump > 3000 && IsFinite(h.cars[0].pos) && Length(h.cars[0].pos - h.cars[1].pos) > 80, "head-on crash at %.0f separates cleanly", bump);
}

static void TestStress()
{
	std::printf("Stress: 6 cars with random inputs, 120 runs of 15 s\n");
	Real hull = 0, ballClip = 0, inCar = 0, fastBall = 0, fastCar = 0; int bad = 0; long steps = 0; Vec3 hullAt; int maxStuck = 0;
	const auto start = std::chrono::steady_clock::now();
	for (int run = 0; run < 120; ++run)
	{
		PhysicsWorld w; w.ball.pos = {Rand(-4000, 4000), Rand(-2500, 2500), 900}; w.ball.vel = RandDir() * 3000;
		for (int i = 0; i < 6; ++i) { w.AddCar(CarState::Spawn({-3500.0 + i * 1400, Rand(-2500, 2500), 0}, Rand(-3, 3), w.carTuning)); }
		std::vector<Real> next(6, 0); std::vector<int> stuck(6, 0);
		for (int s = 0; s < 1800; ++s, ++steps)
		{
			for (size_t i = 0; i < 6; ++i)
			{
				CarState& c = w.cars[i];
				if ((next[i] -= DT) <= 0) { next[i] = Rand(0.05, 0.7); CarInput& in = w.inputs[i]; in.throttle = Rand(-0.6, 1.6); in.steer = in.yaw = Rand(-1.3, 1.3); in.pitch = Rand(-1.3, 1.3); in.roll = Rand(-1.3, 1.3); in.jump = Rand(0, 1) < 0.4; in.boost = Rand(0, 1) < 0.6; in.slide = Rand(0, 1) < 0.2; c.boost = 100; }
			}
			w.Step(DT);
			if (!IsFinite(w.ball.pos)) { ++bad; break; }
			ballClip = std::max(ballClip, 96 - w.arena.Clearance(w.ball.pos)); fastBall = std::max(fastBall, Length(w.ball.vel));
			for (size_t i = 0; i < 6; ++i)
			{
				const CarState& c = w.cars[i]; if (!IsFinite(c.pos) || !IsFinite(c.spin)) { ++bad; break; }
				fastCar = std::max(fastCar, Length(c.vel)); Vec3 a, n; Real dep; if (w.Overlap(c, a, n, dep)) inCar = std::max(inCar, dep);
				for (int k = 0; k < 8; ++k) { const Vec3 h = w.carTuning.hull; const Vec3 p = c.pos + c.rot.Rotate(w.carTuning.hullOffset + Vec3(k & 1 ? h.x : -h.x, k & 2 ? h.y : -h.y, k & 4 ? h.z : -h.z)); const Real x = -w.arena.Clearance(p); if (x > hull) { hull = x; hullAt = c.pos; } }
				stuck[i] = (!c.Grounded() && Length(c.vel) < 30) ? stuck[i] + 1 : 0; maxStuck = std::max(maxStuck, stuck[i]);
			}
		}
	}
	const Real us = std::chrono::duration<Real, std::micro>(std::chrono::steady_clock::now() - start).count() / Real(steps);
	EXPECT(bad == 0, "no NaN or infinity in %ld steps", steps);
	EXPECT(hull < 30, "cars stay inside the arena (deepest corner %.1f cm near %.0f,%.0f,%.0f)", hull, hullAt.x, hullAt.y, hullAt.z);
	EXPECT(ballClip < 2, "ball stays inside the arena (%.2f cm)", ballClip);
	EXPECT(inCar < 6, "ball never sits inside a car (%.2f cm)", inCar);
	EXPECT(fastBall <= 6000.01 && fastCar < 5000, "speeds stay bounded (ball %.0f, car %.0f)", fastBall, fastCar);
	EXPECT(maxStuck < 480, "no car stuck off its wheels for long (worst %.1f s)", maxStuck * DT);
	std::printf("        %.1f us per step for 6 cars and the ball (budget at 120 Hz: 8333 us)\n", us);
}

int main() { TestDriving(); TestJumps(); TestAir(); TestWalls(); TestContacts(); TestStress(); return Finish(); }
