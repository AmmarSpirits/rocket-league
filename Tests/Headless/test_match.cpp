// Headless checks for match rules.
#include "Slip/Match.h"
#include "testing.h"

template <class F> static void Until(Match& m, Real maxSeconds, F&& done)
{
	for (int i = 0; i < int(maxSeconds / DT) && !done(); ++i) m.Step(DT);
}
static void ToPlay(Match& m) { Until(m, 10, [&] { return m.phase == Phase::Playing; }); }
static void Shoot(Match& m, Real sign) { m.world.ball.pos = {4600 * sign, 0, 300}; m.world.ball.vel = {3000 * sign, 0, 0}; }

static void TestKickoff()
{
	std::printf("Kickoff\n");
	Match m; MatchRules r; r.teamSize = 3; m.Start(r, 7);
	const Vec3 p0 = m.world.cars[0].pos; int seen = 0, count = 0; bool go = false; Real t = 0;
	for (; t < 5 && !go; t += DT) { m.world.inputs[0].throttle = 1; m.Step(DT); if (m.events.countdown) { seen = seen * 10 + m.events.countdown; ++count; } go = m.events.go; }
	EXPECT(seen == 321 && count == 3 && std::fabs(t - 3) < 0.05, "counts %d then goes after %.2f s", seen, t);
	EXPECT(Length(m.world.cars[0].pos - p0) < 1e-9, "cars are held during the countdown");
	bool fair = true, apart = true;
	for (int k = 0; k < 50; ++k)
	{
		m.Kickoff();
		for (size_t i = 0; i < 3; ++i) { const Vec3 a = m.world.cars[i].pos, b = m.world.cars[i + 3].pos; fair &= std::hypot(a.x + b.x, a.y + b.y) < 1e-6; }
		for (size_t i = 0; i < 6; ++i) for (size_t j = i + 1; j < 6; ++j) apart &= Length(m.world.cars[i].pos - m.world.cars[j].pos) > 400;
	}
	EXPECT(fair && apart, "50 random 3v3 kickoffs are mirrored and nobody overlaps");
}

static void TestScoring()
{
	std::printf("Scoring\n");
	Match m; m.Start(MatchRules()); ToPlay(m); m.world.cars[0].boost = 5;
	m.world.cars[0] = CarState::Spawn({3000, 0, 0}, 0, m.world.carTuning); m.world.cars[0].vel = {2200, 0, 0}; m.world.ball.pos = {3400, 0, 96};
	int team = -1, scorer = -1; Until(m, 4, [&] { if (m.events.goalTeam >= 0) { team = m.events.goalTeam; scorer = m.events.scorer; } return team >= 0; });
	EXPECT(team == Blue && m.score[Blue] == 1 && scorer == 0 && m.players[0].goals == 1, "blue drives the ball in: %d-%d, scorer credited", m.score[0], m.score[1]);
	const Real clock = m.clock; Until(m, 5, [&] { return m.phase == Phase::Countdown; });
	const Vec3 b = m.world.ball.pos;
	EXPECT(m.phase == Phase::Countdown && std::hypot(b.x, b.y) < 1e-9 && m.world.ballActive && m.world.cars[0].boost == 34 && m.world.cars[0].pos.x < -2000, "kickoff resets ball, cars and boost");
	EXPECT(m.clock == clock, "clock is stopped during the celebration");
	ToPlay(m); Shoot(m, -1); Until(m, 2, [&] { return m.phase == Phase::Goal; });
	EXPECT(m.score[Orange] == 1 && m.players[0].goals == 1, "a goal at the other end counts for orange: %d-%d", m.score[0], m.score[1]);
}

static void TestClock()
{
	std::printf("Clock and overtime\n");
	Match m; m.Start(MatchRules()); ToPlay(m); Real t = 0; bool ot = false;
	while (t < 400 && !ot) { m.Step(DT); t += DT; ot = m.events.overtime; }
	EXPECT(ot && std::fabs(t - 300) < 0.1 && m.phase == Phase::Countdown, "level after %.1f s, goes to overtime with a new kickoff", t);
	ToPlay(m); Until(m, 5, [] { return false; });
	EXPECT(m.clock > 4.9 && m.phase == Phase::Playing, "overtime clock counts up (%.1f)", m.clock);
	Shoot(m, 1); Until(m, 8, [&] { return m.phase == Phase::Finished; });
	EXPECT(m.phase == Phase::Finished && m.Winner() == Blue, "first overtime goal wins");

	MatchRules quick; quick.length = 2; Match e; e.Start(quick); ToPlay(e); e.score[Orange] = 1;
	e.world.ball.pos = {0, 2000, 1500}; e.world.ball.vel = {0, 0, 1000}; bool airborneAtZero = false;
	Until(e, 8, [&] { if (e.clock <= 0 && e.phase == Phase::Playing && e.world.ball.pos.z > 200) airborneAtZero = true; return e.phase == Phase::Finished; });
	EXPECT(airborneAtZero && e.phase == Phase::Finished && e.Winner() == Orange, "play runs on past zero until the ball lands, then the leader wins");
	Match l; l.Start(quick); ToPlay(l); l.score[Orange] = 1; Until(l, 1.95, [] { return false; }); l.world.ball.pos = {3000, 0, 500}; l.world.ball.vel = {3000, 0, 250};
	Until(l, 8, [&] { return l.overtime; });
	EXPECT(l.score[Blue] == 1 && l.overtime, "a shot already in the air at zero still counts and forces overtime");
}

static void TestPads()
{
	std::printf("Boost pads and free play\n");
	const auto pads = Match::Layout(); const Arena a; bool ok = true; int big = 0; Real gap = 1e9;
	for (size_t i = 0; i < pads.size(); ++i)
	{
		big += pads[i].big; ok &= a.Clearance(pads[i].pos + Vec3(0, 0, 60)) > 55; bool mx = false, my = false;
		for (size_t j = 0; j < pads.size(); ++j) { const Vec3 p = pads[i].pos, q = pads[j].pos; if (pads[i].big == pads[j].big) { mx |= p.x == -q.x && p.y == q.y; my |= p.x == q.x && p.y == -q.y; } if (i != j) gap = std::min(gap, Length(p - q)); }
		ok &= mx && my;
	}
	EXPECT(ok && gap > 450, "%zu pads (%d big) are symmetric, on the flat, at least %.0f cm apart", pads.size(), big, gap);
	Match m; m.Start(MatchRules()); ToPlay(m); size_t small = 0, large = 0;
	for (size_t i = 0; i < m.pads.size(); ++i) (m.pads[i].big ? large : small) = i;
	auto visit = [&](size_t pad, Real boost) { m.world.cars[0] = CarState::Spawn(m.pads[pad].pos, 0, m.world.carTuning); m.world.cars[0].boost = boost; m.Step(DT); return m.world.cars[0].boost; };
	const Real s = visit(small, 10), again = visit(small, 10), b = visit(large, 10);
	EXPECT(std::fabs(s - 22) < 1e-9 && again == 10 && b == 100, "small gives 12, a used pad gives nothing, big fills the tank");
	m.world.cars[0] = CarState::Spawn({-4000, 2000, 0}, 0, m.world.carTuning); Until(m, 4.1, [] { return false; });
	const bool back = m.pads[small].Ready(), notYet = !m.pads[large].Ready(); Until(m, 6.1, [] { return false; });
	EXPECT(back && notYet && m.pads[large].Ready(), "small returns after 4 s, big after 10 s");
	EXPECT(visit(small, 100) == 100 && m.pads[small].Ready(), "a full tank leaves the pad for others");

	MatchRules f; f.freePlay = true; Match p; p.Start(f); const Phase first = p.phase; Until(p, 400, [] { return false; });
	EXPECT(first == Phase::Playing && p.phase == Phase::Playing && !p.overtime, "free play starts at once and never times out");
	Shoot(p, 1); Until(p, 1, [&] { return p.phase == Phase::Goal; }); const bool scored = p.phase == Phase::Goal; Until(p, 4, [&] { return p.phase == Phase::Playing; });
	EXPECT(scored && p.phase == Phase::Playing && p.world.ballActive, "free play goal resets the ball");
}

int main() { TestKickoff(); TestScoring(); TestClock(); TestPads(); return Finish(); }
