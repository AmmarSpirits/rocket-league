// Headless checks for the arena shape and ball physics. No Unreal needed.
#include "Slip/Ball.h"

#include "testing.h"
#include <chrono>

static void TestArena(const Arena& a)
{
	std::printf("Arena shape\n");
	const ArenaDims& d = a.dims;
	Real worst = 0.0; Vec3 at;
	for (int i = 0; i < 3000000; ++i)
	{
		const Real ex = d.halfLength + d.goalDepth + 60;
		const Vec3 p(Rand(-ex, ex), Rand(-d.halfWidth - 60, d.halfWidth + 60), Rand(-60, d.height + 60));
		const Real slope = std::fabs(a.Clearance(p + RandDir() * 0.5) - a.Clearance(p)) / 0.5;
		if (slope > worst) { worst = slope; at = p; }
	}
	EXPECT(worst < 1.09, "surface has no gaps or steps (steepest %.4f at %.0f,%.0f,%.0f)", worst, at.x, at.y, at.z);
	Real t = 0;
	EXPECT(a.Raycast({0, 0, 500}, {0, 0, -1}, 9000, t) && std::fabs(t - 500) < 0.5, "floor ray %.2f", t);
	EXPECT(a.Raycast({0, 0, 1000}, {0, 1, 0}, 9000, t) && std::fabs(t - 3900) < 0.5, "side wall ray %.2f", t);
	EXPECT(a.Raycast({0, 0, 1000}, {1, 0, 0}, 9000, t) && std::fabs(t - 5400) < 0.5, "end wall ray %.2f", t);
	EXPECT(a.Raycast({0, 0, 300}, {1, 0, 0}, 9000, t) && std::fabs(t - 6300) < 0.5, "ray through goal mouth %.2f", t);
}

static void TestBounce(const Arena& a, const BallTuning& bt)
{
	std::printf("Bounce and roll\n");
	BallState b; b.pos = {0, 0, 1000};
	bool bounced = false; Real apex = 0;
	for (int i = 0; i < 120 * 6; ++i)
	{
		BallImpact hit; StepBall(b, bt, a, DT, &hit);
		if (hit.hit && bounced) break;
		if (hit.hit) bounced = true;
		if (bounced) apex = std::max(apex, b.pos.z);
	}
	const Real ratio = (apex - bt.radius) / (1000 - bt.radius);
	EXPECT(ratio > 0.32 && ratio < 0.42, "first bounce returns %.0f%% of drop height", ratio * 100);
	for (int i = 0; i < 120 * 20; ++i) StepBall(b, bt, a, DT);
	EXPECT(Length(b.vel) < 1 && std::fabs(b.pos.z - bt.radius) < 0.5, "settles without jitter (speed %.4f)", Length(b.vel));

	BallState r; r.pos = {-3000, 0, bt.radius}; r.vel = {1000, 0, 0};
	for (int i = 0; i < 120 * 2; ++i) StepBall(r, bt, a, DT);
	const Real slip = std::fabs(r.vel.x - r.spin.y * bt.radius);
	EXPECT(slip < 5 && r.vel.x > 300, "slides into a true roll (speed %.0f, slip %.2f)", r.vel.x, slip);

	BallState w; w.pos = {0, 0, 1000}; w.vel = {0, 4000, 0};
	BallImpact hit; int n = 0;
	while (!hit.hit && n++ < 600) StepBall(w, bt, a, DT, &hit);
	EXPECT(hit.hit && w.vel.y < -2000 && w.vel.y > -4000, "wall rebound %.0f from 4000", w.vel.y);
}

static void TestGoals(const Arena& a, const BallTuning& bt)
{
	std::printf("Goal detection\n");
	auto shoot = [&](Vec3 from, Vec3 vel) {
		BallState b; b.pos = from; b.vel = vel;
		for (int i = 0; i < 240; ++i) { StepBall(b, bt, a, DT); if (int g = a.GoalAt(b.pos, bt.radius)) return g; }
		return 0;
	};
	EXPECT(shoot({3000, 0, 300}, {3500, 0, 200}) == 1, "shot into +X goal scores");
	EXPECT(shoot({-3000, 400, 300}, {-3500, 0, 200}) == -1, "shot into -X goal scores");
	EXPECT(shoot({3000, 0, 1200}, {3500, 0, 200}) == 0, "shot over the crossbar does not");
	EXPECT(shoot({3000, 1400, 300}, {3500, 0, 200}) == 0, "shot wide of the post does not");
	EXPECT(a.GoalAt({5400 + 90, 0, 200}, bt.radius) == 0, "ball partly over the line does not count");
}

static void TestFuzz(const Arena& a, const BallTuning& bt)
{
	std::printf("Stress: 4000 random launches, 10 s each\n");
	const Real k = bt.inertia * bt.radius * bt.radius;
	Real deepest = 0, fastest = 0, worstGain = -1e18; int bad = 0, goals = 0; long steps = 0; Vec3 deepAt;
	const auto start = std::chrono::steady_clock::now();
	for (int n = 0; n < 4000; ++n)
	{
		BallState b;
		do b.pos = {Rand(-6200, 6200), Rand(-3900, 3900), Rand(0, 2000)}; while (a.Clearance(b.pos) < bt.radius);
		b.vel = RandDir() * Rand(0, bt.maxSpeed);
		b.spin = RandDir() * Rand(0, bt.maxSpin);
		bool scored = false;
		for (int i = 0; i < 1200; ++i, ++steps)
		{
			const Real e0 = 0.5 * LengthSq(b.vel) + 0.5 * k * LengthSq(b.spin) - bt.gravity * b.pos.z;
			StepBall(b, bt, a, DT);
			if (!IsFinite(b.pos) || !IsFinite(b.vel) || !IsFinite(b.spin)) { ++bad; break; }
			const Real e1 = 0.5 * LengthSq(b.vel) + 0.5 * k * LengthSq(b.spin) - bt.gravity * b.pos.z;
			worstGain = std::max(worstGain, (e1 - e0) / (e0 + 1e5));
			const Real depth = bt.radius - a.Clearance(b.pos);
			if (depth > deepest) { deepest = depth; deepAt = b.pos; }
			fastest = std::max(fastest, Length(b.vel));
			scored |= a.GoalAt(b.pos, bt.radius) != 0;
		}
		goals += scored;
	}
	const Real ns = std::chrono::duration<Real, std::nano>(std::chrono::steady_clock::now() - start).count() / Real(steps);
	EXPECT(bad == 0, "no NaN or infinity in %ld steps", steps);
	EXPECT(deepest < 2.0, "never clips a surface (deepest %.3f cm at %.0f,%.0f,%.0f)", deepest, deepAt.x, deepAt.y, deepAt.z);
	EXPECT(fastest <= bt.maxSpeed * 1.02, "speed stays capped (fastest %.0f)", fastest);
	EXPECT(worstGain < 0.01, "contacts never add energy (worst step %+.3f%%)", worstGain * 100);
	EXPECT(goals > 0, "%d of 4000 launches ended up in a goal", goals);
	std::printf("        %.0f ns per ball step\n", ns);
}

static void TestDeterminism(const Arena& a, const BallTuning& bt)
{
	std::printf("Determinism\n");
	auto run = [&] { BallState b; b.pos = {100, 200, 900}; b.vel = {2500, -1800, 900}; b.spin = {1, 2, 3};
		for (int i = 0; i < 3600; ++i) StepBall(b, bt, a, DT); return b.pos; };
	const Vec3 p = run(), q = run();
	EXPECT(p.x == q.x && p.y == q.y && p.z == q.z, "same launch gives the same result");
}

int main()
{
	const Arena arena; const BallTuning ball;
	TestArena(arena); TestBounce(arena, ball); TestGoals(arena, ball); TestFuzz(arena, ball); TestDeterminism(arena, ball);
	return Finish();
}
