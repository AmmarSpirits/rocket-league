// Plays full matches between bots and checks that they really play football.
#include "Slip/Bots.h"
#include "testing.h"
#include <atomic>
#include <chrono>
#include <functional>
#include <thread>

struct Result { int score[2] = {0, 0}; int touches = 0, credited = 0, goals = 0, pads = 0; Real crowd = 0, firstTouch = 0, rolled = 0; bool finite = true, finished = false; };

static Result Play(Skill blue, Skill orange, int size, std::uint64_t seed, bool orangeIdle = false)
{
	Match m; BotController bots; MatchRules r; r.teamSize = size; m.Start(r, seed); bots.Reset(seed);
	for (int i = 0; i < size * 2; ++i) if (i < size || !orangeIdle) bots.Add(i, i < size ? blue : orange);
	Result out; long steps = 0, crowd = 0, rolled = 0; int kicks = 0; bool waiting = false; Real since = 0;
	for (long s = 0; s < long(900 / DT) && m.phase != Phase::Finished; ++s)
	{
		bots.Update(m, DT); m.Step(DT);
		if (m.events.go) { waiting = true; since = 0; ++kicks; }
		if (waiting) { since += DT; for (auto& c : m.world.contacts) if (c.b < 0) waiting = false; if (!waiting) out.firstTouch += since; }
		if (m.events.goalTeam >= 0) { ++out.goals; out.credited += m.events.scorer >= 0; }
		out.pads += int(m.events.pickups.size());
		if (m.phase != Phase::Playing) continue;
		++steps; int near = 0;
		for (int i = 0; i < size * 2; ++i) { const CarState& c = m.world.cars[size_t(i)]; out.finite &= IsFinite(c.pos); if (i < size) near += Length(c.pos - m.world.ball.pos) < 600; rolled += c.Up().z < 0 && c.hullTouch; }
		crowd += near >= 2;
	}
	out.finished = m.phase == Phase::Finished; out.score[0] = m.score[0]; out.score[1] = m.score[1];
	for (auto& p : m.players) out.touches += p.touches;
	out.crowd = Real(crowd) / Real(std::max(1L, steps)); out.rolled = Real(rolled) / Real(std::max(1L, steps * size * 2)); out.firstTouch /= std::max(1, kicks);
	return out;
}

struct Series { int wins = 0, losses = 0, blue = 0, orange = 0, touches = 0, credited = 0, goals = 0, pads = 0, games = 0; Real crowd = 0, firstTouch = 0, rolled = 0; bool ok = true; };
static Series PlayMany(Skill a, Skill b, int size, int games, bool idle = false)
{
	std::vector<Result> res(static_cast<size_t>(games)); std::atomic<int> next{0}; std::vector<std::thread> pool;
	const int threads = std::min(games, 10); // leaves the rest of the machine free
	for (int k = 0; k < threads; ++k) pool.emplace_back([&] { for (int g; (g = next++) < games;) res[size_t(g)] = Play(a, b, size, std::uint64_t(g) * 77 + 5, idle); });
	for (auto& t : pool) t.join();
	Series s; s.games = games;
	for (auto& r : res) { s.wins += r.score[0] > r.score[1]; s.losses += r.score[0] < r.score[1]; s.blue += r.score[0]; s.orange += r.score[1]; s.touches += r.touches; s.credited += r.credited; s.goals += r.goals; s.pads += r.pads; s.crowd += r.crowd / games; s.firstTouch += r.firstTouch / games; s.rolled += r.rolled / games; s.ok &= r.finite && r.finished; }
	std::printf("        goals/match %.1f-%.1f, touches %.0f, boost pickups %.0f, first touch %.2f s, 2+ team-mates on the ball %.0f%%, on roof %.1f%%\n", Real(s.blue) / games, Real(s.orange) / games, Real(s.touches) / games, Real(s.pads) / games, s.firstTouch, s.crowd * 100, s.rolled * 100);
	return s;
}

int main()
{
	const auto start = std::chrono::steady_clock::now();
	std::printf("Bots\n");
	const Series idle = PlayMany(Skill::Normal, Skill::Easy, 1, 10, true);
	EXPECT(idle.ok && idle.wins == 10 && idle.blue >= 60, "normal scores freely on a parked car: %d goals in 10 matches", idle.blue);
	const Series even = PlayMany(Skill::Normal, Skill::Normal, 1, 20);
	EXPECT(even.ok && even.goals >= 40 && even.goals <= 300, "normal v normal: %d goals in 20 matches, all finish", even.goals);
	EXPECT(even.firstTouch < 3.2, "contests kickoffs in %.2f s", even.firstTouch);
	const Series hn = PlayMany(Skill::Hard, Skill::Normal, 1, 20), ne = PlayMany(Skill::Normal, Skill::Easy, 1, 20), he = PlayMany(Skill::Hard, Skill::Easy, 1, 10);
	EXPECT(ne.ok && ne.wins >= 16, "normal beats easy %d-%d", ne.wins, ne.losses);
	EXPECT(hn.ok && hn.wins >= 13, "hard beats normal %d-%d", hn.wins, hn.losses);
	EXPECT(he.ok && he.wins == 10, "hard beats easy %d-%d", he.wins, he.losses);
	EXPECT(ne.orange + he.orange > 0, "easy still manages to score (%d goals)", ne.orange + he.orange);
	const Series two = PlayMany(Skill::Normal, Skill::Normal, 2, 10), three = PlayMany(Skill::Hard, Skill::Hard, 3, 10);
	EXPECT(two.ok && two.goals >= 15 && two.crowd < 0.25, "2v2: %d goals, team-mates share the pitch", two.goals);
	EXPECT(three.ok && three.goals >= 15 && three.crowd < 0.30, "3v3: %d goals, team-mates share the pitch", three.goals);
	EXPECT(two.credited * 10 >= two.goals * 7, "most goals come from an attacker (%d of %d)", two.credited, two.goals);
	std::printf("        %.1f s for %d full matches\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(), idle.games + even.games + hn.games + ne.games + he.games + two.games + three.games);
	return Finish();
}
