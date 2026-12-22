// Slipstrike core: match flow. Kickoffs, scoring, clock, overtime, boost pads and player stats.
// Blue defends the -X goal and attacks +X. Orange is the mirror image.
#pragma once

#include "Slip/PhysicsWorld.h"

#include <cstdint>
#include <utility>

namespace slip
{
enum class Phase { Countdown, Playing, Goal, Finished };
constexpr int Blue = 0, Orange = 1;

struct MatchRules
{
	int teamSize = 1;
	Real length = 300.0, countdown = 3.0, goalPause = 3.0;
	Real startBoost = 34.0;
	bool freePlay = false; // no clock, no countdown
};

struct BoostPad
{
	Vec3 pos;
	bool big = false;
	Real wait = 0.0; // seconds until it is back
	bool Ready() const { return wait <= 0.0; }
	Real Radius() const { return big ? 210.0 : 150.0; }
	Real Amount() const { return big ? 100.0 : 12.0; }
	Real Respawn() const { return big ? 10.0 : 4.0; }
};

struct PlayerInfo
{
	int team = Blue, goals = 0, assists = 0, touches = 0;
};

struct MatchEvents // what happened during the latest step, for sound, effects and UI
{
	int countdown = 0; // 3, 2, 1 on the step each number appears
	bool go = false, overtime = false, finished = false;
	int goalTeam = -1, scorer = -1, assister = -1;
	Real goalSpeed = 0.0;
	Vec3 goalPos;
	std::vector<std::pair<int, int>> pickups; // car, pad
};

class Match
{
public:
	PhysicsWorld world;
	MatchRules rules;
	std::vector<PlayerInfo> players; // same order as world.cars
	std::vector<BoostPad> pads;
	MatchEvents events;
	Phase phase = Phase::Countdown;
	Real phaseTime = 0.0, clock = 0.0; // the clock counts up in overtime
	bool overtime = false;
	int score[2] = {0, 0};
	int lastGoal = -1; // team that scored most recently

	void Start(const MatchRules& r, std::uint64_t seed = 1)
	{
		rules = r;
		rng = seed * 0x9E3779B97F4A7C15ull | 1ull;
		world.cars.clear(); world.inputs.clear(); world.carEvents.clear(); players.clear();
		score[Blue] = score[Orange] = 0;
		overtime = world.flip = false;
		lastGoal = -1;
		clock = r.length;
		for (int team = 0; team < (r.freePlay ? 1 : 2); ++team)
			for (int i = 0; i < r.teamSize; ++i)
			{
				world.AddCar(CarState());
				PlayerInfo p; p.team = team; players.push_back(p);
			}
		pads = Layout();
		Kickoff();
	}

	void Step(Real dt)
	{
		events = MatchEvents();
		const Real before = phaseTime;
		phaseTime += dt;
		switch (phase)
		{
		case Phase::Countdown:
		{
			const int was = before <= 0.0 ? int(rules.countdown) + 1 : int(std::ceil(rules.countdown - before));
			const int now = int(std::ceil(rules.countdown - phaseTime));
			if (now < was && now > 0) events.countdown = now;
			if (phaseTime < rules.countdown) return;
			SetPhase(Phase::Playing);
			events.go = true;
			return;
		}
		case Phase::Playing:
			world.Step(dt);
			time += dt;
			TrackTouches();
			UpdatePads(dt);
			if (const int g = world.arena.GoalAt(world.ball.pos, world.ballTuning.radius)) { Score(g > 0 ? Blue : Orange); return; }
			if (rules.freePlay) return;
			if (overtime) clock += dt;
			else if (clock > 0.0) clock = std::max(0.0, clock - dt);
			// Time is up, but play runs on until the ball touches the floor.
			else if (world.ball.pos.z < world.ballTuning.radius + 4.0) TimeUp();
			return;
		case Phase::Goal:
			world.Step(dt);
			UpdatePads(dt);
			if (phaseTime < rules.goalPause) return;
			if (overtime) Finish();
			else if (!rules.freePlay && clock <= 0.0) TimeUp();
			else Kickoff();
			return;
		case Phase::Finished:
			world.Step(dt);
			return;
		}
	}

	int Winner() const { return score[Blue] == score[Orange] ? -1 : (score[Blue] > score[Orange] ? Blue : Orange); }
	// +1 when this team attacks towards +X.
	static Real AttackSign(int team) { return team == Blue ? 1.0 : -1.0; }

	void Kickoff()
	{
		static const Vec3 spots[5] = {{-2700, -1700, 0}, {-2700, 1700, 0}, {-4000, -450, 0}, {-4000, 450, 0}, {-4700, 0, 0}};
		int order[5] = {0, 1, 2, 3, 4};
		for (int i = 4; i > 0; --i) std::swap(order[i], order[int(Random() % std::uint64_t(i + 1))]);
		int used[2] = {0, 0};
		for (size_t i = 0; i < world.cars.size(); ++i)
		{
			// Both teams get the same spots, turned half way round, so every kickoff is fair.
			const Real side = AttackSign(players[i].team);
			const Vec3 at = spots[order[used[players[i].team]++ % 5]] * side;
			world.cars[i] = CarState::Spawn(at, std::atan2(-at.y, -at.x), world.carTuning);
			world.cars[i].boost = rules.startBoost;
			world.inputs[i] = CarInput();
		}
		for (BoostPad& p : pads) p.wait = 0.0;
		ResetBall({0.0, 0.0, 0.0});
		SetPhase(rules.freePlay ? Phase::Playing : Phase::Countdown);
	}

	void ResetBall(const Vec3& floorSpot)
	{
		world.ball = BallState();
		world.ball.pos = {floorSpot.x, floorSpot.y, floorSpot.z + world.ballTuning.radius};
		world.ballActive = true;
		world.lastTouch = -1;
		touches.clear();
	}

	// Original pad layout: a ring round the centre circle, lanes to each goal and big pads near the walls.
	static std::vector<BoostPad> Layout()
	{
		std::vector<BoostPad> out;
		auto add = [&](Real x, Real y, bool big) {
			for (int sx = 1; sx >= -1; sx -= 2)
				for (int sy = 1; sy >= -1; sy -= 2)
				{
					if ((x == 0.0 && sx < 0) || (y == 0.0 && sy < 0)) continue;
					BoostPad p; p.pos = {x * sx, y * sy, 0.0}; p.big = big; out.push_back(p);
				}
		};
		add(2700, 3350, true); add(0, 2350, true);
		add(1150, 480, false); add(480, 1150, false);                       // centre ring
		add(2300, 0, false); add(3500, 0, false); add(4650, 550, false);     // goal lane
		add(2200, 1450, false); add(3650, 1500, false); add(4350, 2500, false); add(1400, 2850, false);
		return out;
	}

private:
	struct Touch { int car; Real time; };
	std::vector<Touch> touches;
	Real time = 0.0;
	std::uint64_t rng = 1;

	std::uint64_t Random() { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return rng; }
	void SetPhase(Phase p) { phase = p; phaseTime = 0.0; }
	void Finish() { SetPhase(Phase::Finished); events.finished = true; }
	void TimeUp()
	{
		if (Winner() >= 0) { Finish(); return; }
		overtime = true;
		clock = 0.0;
		Kickoff();
		events.overtime = true;
	}

	void TrackTouches()
	{
		for (const ContactEvent& c : world.contacts)
		{
			if (c.b != -1) continue;
			if (!touches.empty() && touches.back().car == c.a)
			{
				if (time - touches.back().time > 0.3) ++players[size_t(c.a)].touches;
				touches.back().time = time;
				continue;
			}
			++players[size_t(c.a)].touches;
			touches.push_back({c.a, time});
		}
	}

	void Score(int team)
	{
		++score[team];
		lastGoal = team;
		events.goalTeam = team;
		events.goalPos = world.ball.pos;
		events.goalSpeed = Length(world.ball.vel);
		// Credit the last attacker to touch it, and a team-mate who touched it shortly before.
		for (size_t k = touches.size(); k-- > 0;)
		{
			const Touch& t = touches[k];
			if (players[size_t(t.car)].team != team) continue;
			if (events.scorer < 0) events.scorer = t.car;
			else if (t.car != events.scorer && time - t.time < 6.0) { events.assister = t.car; break; }
		}
		if (events.scorer >= 0) ++players[size_t(events.scorer)].goals;
		if (events.assister >= 0) ++players[size_t(events.assister)].assists;
		for (CarState& c : world.cars) // goal blast
		{
			const Vec3 away = c.pos - world.ball.pos;
			const Real dist = Length(away), reach = 1900.0;
			if (dist < reach) c.vel += Normalized(away) * Lerp(1500.0, 250.0, dist / reach) + Vec3(0, 0, 320.0 * (1.0 - dist / reach));
		}
		world.ballActive = false;
		SetPhase(Phase::Goal);
	}

	void UpdatePads(Real dt)
	{
		for (size_t k = 0; k < pads.size(); ++k)
		{
			BoostPad& p = pads[k];
			if (p.wait > 0.0) { p.wait = std::max(0.0, p.wait - dt); continue; }
			for (size_t i = 0; i < world.cars.size(); ++i)
			{
				CarState& c = world.cars[i];
				if (c.boost >= 100.0 || c.pos.z > 170.0 || std::hypot(c.pos.x - p.pos.x, c.pos.y - p.pos.y) > p.Radius()) continue;
				c.boost = std::min(100.0, c.boost + p.Amount());
				p.wait = p.Respawn();
				events.pickups.emplace_back(int(i), int(k));
				break;
			}
		}
	}
};
} // namespace slip
