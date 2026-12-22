// Slipstrike core: computer players.
// Each bot plans a few times a second (attack, support or guard) and steers every physics step.
// They use the same CarInput as a human and only ever read the public match state.
#pragma once

#include "Slip/Match.h"

namespace slip
{
enum class Skill { Easy, Normal, Hard };

struct SkillTuning
{
	Real think;     // seconds between decisions
	Real aimError;  // radians of slowly drifting error
	Real topSpeed;
	Real horizon;   // how far ahead it reads the ball
	Real reach;     // highest ball it will jump for
	bool boosts, flips, aerials, reads; // reads: falls back when an opponent will get there first
	Real readMargin; // how much sooner the opponent must arrive before it falls back
	Real readDepth;  // only falls back when the ball is at most this far into the other half
	bool places;     // shoots away from the goalkeeper
	bool retreats;   // when beaten, sprints back between the ball and its goal
	Real carry;      // how much of the ball's current motion it corrects for when striking
	Real guardPush = 0.36; // how far off its line it guards, as a share of the distance to the ball
	Real swing = 1.5;      // how wide it swings out to line up a strike
	Real refuelAt = 8.0;   // attacks with less boost than this detour to a pad
	Real hurry = 1.04;     // arrival speed against the speed needed to meet the ball exactly
	Real flipAt = 0.24;    // seconds before contact to start a flip shot
	Real challenge = 0.0;  // goes in anyway, though beaten to the ball, when goal-side and this close
	Real detour = 0.0;     // radians it will swing off the straight line to aim while under pressure; 0 = always lines up fully
	// Rotation: what it does when it is not the one attacking.
	bool hustles = false;     // caught ahead of the ball, sprints home, in reverse if that is quicker than turning round
	bool steersClear = false; // does not knock the ball towards its own goal on the way back
	bool minds = false;       // only leaves for boost when its goal is not in danger
	Real lateCost = 0.0;      // seconds of handicap per metre ahead of the ball when choosing who attacks
	Real covered = 0.0;       // extra seconds it may be beaten by and still go in, when a team-mate is goal-side
	Real backsUp = 0.0;       // hits a ball behind it in reverse gear when it is at most this far away

	static SkillTuning For(Skill s)
	{
		switch (s)
		{
		case Skill::Easy: return {0.38, 0.26, 1150.0, 1.6, 170.0, false, false, false, false, 9.0, 0.0, false, false, 0.3};
		case Skill::Normal: return {0.20, 0.13, 1850.0, 2.6, 280.0, true, true, false, true, 0.7, 1200.0, false, false, 0.5, 0.36, 1.5, 8.0, 1.04, 0.24, 0.0, 0.9, true, false, false, 0.0, 0.0, 1200.0};
		// Chosen by round-robin against six styles of bot, so it is not tuned to beat only one of them.
		default: return {0.15, 0.025, 2350.0, 3.8, 330.0, true, true, true, true, -0.13, 3070.0, false, true, -0.08, 0.36, 1.6, 8.0, 1.04, 0.18, 1500.0, 0.35, true, true, true, 0.05, 0.9, 1500.0};
		}
	}
};

struct PathPoint { Real t = 0.0; Vec3 pos, vel; };

class BotController
{
public:
	void Reset(std::uint64_t seed = 1) { bots.clear(); rng = seed * 0xD1342543DE82EF95ull | 1ull; attacker[0] = attacker[1] = -1; }
	void Add(int car, Skill skill) { Add(car, SkillTuning::For(skill)); }
	void Add(int car, const SkillTuning& t) { Bot b; b.car = car; b.t = t; bots.push_back(b); }
	const std::vector<PathPoint>& Path() const { return path; }

	// Call once per physics step, before Match::Step.
	void Update(Match& m, Real dt)
	{
		if (m.phase == Phase::Countdown) { for (Bot& b : bots) { b.move = Move::None; b.thinkIn = 0.0; } age = 1.0; return; }
		// The ball's path only changes when something touches it, so refresh at 30 Hz or on contact.
		age += dt;
		if (age > 1.0 / 30.0 || path.empty() || !m.world.contacts.empty())
		{
			Predict(m.world);
			age = 0.0;
			if (m.phase == Phase::Playing) RankTeams(m);
		}
		for (Bot& b : bots)
		{
			CarInput in;
			if (m.phase == Phase::Playing)
			{
				b.noiseIn -= dt;
				if (b.noiseIn <= 0.0) { b.noiseIn = 0.5 + 0.6 * Unit(); b.noise = b.t.aimError * (Unit() + Unit() + Unit() - 1.5) * 1.4; }
				b.thinkIn -= dt;
				if (b.thinkIn <= 0.0) { b.thinkIn = b.t.think * (0.8 + 0.4 * Unit()); Think(b, m); }
				in = Act(b, m, dt);
			}
			else
			{
				b.move = Move::None;
				if (!m.world.cars[size_t(b.car)].Grounded()) Level(m, m.world.cars[size_t(b.car)], in);
			}
			m.world.inputs[size_t(b.car)] = in;
		}
	}

private:
	enum class Move { None, FlipShot, JumpShot, Aerial, SpeedFlip };
	enum class Job { Attack, Support, Guard, Kickoff, Refuel };
	struct Bot
	{
		int car = 0;
		SkillTuning t = SkillTuning::For(Skill::Normal);
		Real thinkIn = 0.0, noise = 0.0, noiseIn = 0.0;
		Job job = Job::Support;
		Vec3 target, hitDir;
		Real speed = 0.0;
		bool boost = false;
		Move move = Move::None;
		Real moveTime = 0.0, meetIn = 0.0, stuck = 0.0, backOff = 0.0;
		bool dodged = false, home = false; // home: sprinting back to defend
		bool reversing = false;
		Vec3 meet;
	};

	std::vector<Bot> bots;
	std::vector<PathPoint> path;
	Real age = 1.0; // seconds since the path was computed
	std::vector<int> rank;       // 0 = first to the ball on its team
	Real best[2] = {0.0, 0.0};   // each team's quickest time to the ball
	Real goalIn[2] = {1e9, 1e9}; // when the ball will enter each team's own goal
	int attacker[2] = {-1, -1};
	std::uint64_t rng = 1;

	Real Unit() { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return Real(rng >> 11) * (1.0 / 9007199254740992.0); }
	static Vec3 Flat(const Vec3& v) { return {v.x, v.y, 0.0}; }
	static Vec3 Turned(const Vec3& v, Real a) { return {v.x * std::cos(a) - v.y * std::sin(a), v.x * std::sin(a) + v.y * std::cos(a), v.z}; }
	const PathPoint& At(Real t) const { return path[std::min(path.size() - 1, size_t((std::max(0.0, t) + age) * 60.0))]; }

	void Predict(const PhysicsWorld& w)
	{
		path.clear();
		goalIn[0] = goalIn[1] = 1e9;
		BallState b = w.ball;
		for (int i = 0; i <= 240; ++i)
		{
			path.push_back({i / 60.0, b.pos, b.vel});
			if (const int g = w.arena.GoalAt(b.pos, w.ballTuning.radius)) { goalIn[g > 0 ? Orange : Blue] = i / 60.0; break; }
			StepBall(b, w.ballTuning, w.arena, 1.0 / 60.0);
		}
	}

	// Rough driving time to a spot: turning round first, or backing up when the car can do that and it is quicker.
	static Real Eta(const CarState& c, const Vec3& to, const SkillTuning& t)
	{
		const Vec3 d = Flat(to - c.pos);
		const Real dist = std::max(0.0, Length(d) - 130.0);
		const Vec3 dir = Normalized(d, {1, 0, 0});
		const Real angle = std::acos(Clamp(Dot(dir, Normalized(Flat(c.Forward()), dir)), -1.0, 1.0));
		const Real along = Dot(c.vel, dir), away = std::max(0.0, -along) / 3500.0; // braking first when driving the wrong way
		auto run = [&](Real top, Real acc) {
			const Real v = std::max(0.0, along);
			top = std::max(v, top);
			const Real accT = (top - v) / acc, accD = 0.5 * (v + top) * accT;
			return dist < accD ? (std::sqrt(v * v + 2.0 * acc * dist) - v) / acc : accT + (dist - accD) / top;
		};
		const bool fuel = t.boosts && c.boost > 12.0;
		Real time = run(fuel ? 2150.0 : 1420.0, fuel ? 1500.0 : 850.0) + angle * 0.34 + std::max(0.0, angle - 1.6) * 0.5;
		if (angle > 1.9 && dist < t.backsUp) time = std::min(time, run(1380.0, 850.0) + (3.14159265 - angle) * 0.34);
		return time + away + (c.Grounded() ? 0.0 : 0.35);
	}

	// First moment the car can meet the ball at a playable height.
	bool Intercept(const CarState& c, const SkillTuning& t, PathPoint& out) const
	{
		bool any = false;
		for (size_t i = 0; i < path.size(); i += 2)
		{
			const PathPoint& p = path[i];
			const Real when = p.t - age;
			if (when < 0.0 || p.pos.z > t.reach) continue;
			if (when > t.horizon && any) break;
			out = p; out.t = when; any = true;
			if (Eta(c, p.pos, t) <= when + 0.03) return true;
		}
		if (!any) out = path.back();
		return false;
	}

	void RankTeams(const Match& m)
	{
		const size_t n = m.world.cars.size();
		rank.assign(n, 0);
		std::vector<Real> cost(n);
		for (size_t i = 0; i < n; ++i)
		{
			const CarState& c = m.world.cars[i];
			SkillTuning t = SkillTuning::For(Skill::Normal); // humans are read as a normal player
			for (const Bot& b : bots) if (b.car == int(i)) t = b.t;
			PathPoint p;
			const int team = m.players[i].team;
			cost[i] = Intercept(c, t, p) ? p.t : std::max(p.t, Eta(c, p.pos, t));
			const Real late = (c.pos.x - p.pos.x) * Match::AttackSign(team);
			if (late > 100.0) cost[i] += 0.9 + late * 0.01 * t.lateCost; // wrong side of the ball
			if (attacker[team] == int(i)) cost[i] -= 0.25; // avoid two players swapping back and forth
		}
		for (int team = 0; team < 2; ++team)
		{
			best[team] = 1e9;
			for (size_t i = 0; i < n; ++i)
			{
				if (m.players[i].team != team) continue;
				for (size_t k = 0; k < n; ++k)
					if (k != i && m.players[k].team == team && (cost[k] < cost[i] || (cost[k] == cost[i] && k < i))) ++rank[i];
				if (rank[i] == 0) { attacker[team] = int(i); best[team] = cost[i]; }
			}
		}
	}

	Vec3 Inside(const Match& m, Vec3 p, Real margin) const
	{
		const ArenaDims& d = m.world.arena.dims;
		const bool mouth = std::fabs(p.y) < d.goalHalfWidth - 150.0;
		const Real lx = d.halfLength - (mouth ? -150.0 : margin), ly = d.halfWidth - margin;
		return {Clamp(p.x, -lx, lx), Clamp(p.y, -ly, ly), 0.0};
	}

	// Best pad on the way to somewhere, or -1.
	int FindPad(const Match& m, const CarState& c, const Vec3& goal, Real maxDetour, Real bigBonus = 1400.0) const
	{
		int found = -1; Real bestCost = maxDetour;
		const Real direct = Length(Flat(goal - c.pos));
		for (size_t i = 0; i < m.pads.size(); ++i)
		{
			const BoostPad& p = m.pads[i];
			const Real there = Length(Flat(p.pos - c.pos));
			if (p.wait > there / 1400.0) continue;
			const Real cost = there + Length(Flat(goal - p.pos)) - direct - (p.big ? bigBonus : 0.0);
			if (cost < bestCost) { bestCost = cost; found = int(i); }
		}
		return found;
	}
	// Our goal is exposed: this car is the last one back, and an opponent can shoot before it could recover.
	bool Exposed(const Bot& b, const Match& m) const
	{
		const int team = m.players[size_t(b.car)].team;
		const Real sign = Match::AttackSign(team), ball = m.world.ball.pos.x * sign;
		for (size_t i = 0; i < m.world.cars.size(); ++i)
			if (int(i) != b.car && m.players[i].team == team && m.world.cars[i].pos.x * sign < ball - 300.0) return false;
		return best[1 - team] < 2.6 && ((m.world.cars[size_t(b.car)].pos.x * sign > ball - 200.0 && ball < 2500.0) || ball < -800.0);
	}

	void Think(Bot& b, const Match& m)
	{
		const CarState& c = m.world.cars[size_t(b.car)];
		const int team = m.players[size_t(b.car)].team;
		const Real sign = Match::AttackSign(team);
		const ArenaDims& d = m.world.arena.dims;
		const Vec3 ownGoal(-sign * d.halfLength, 0.0, 0.0);
		const BallState& ball = m.world.ball;
		const int place = rank[size_t(b.car)];
		const bool threat = goalIn[team] < 1e8, exposed = Exposed(b, m);
		b.home = false;
		b.boost = b.t.boosts;
		b.hitDir = {sign, 0.0, 0.0};

		if (Length(Flat(ball.pos)) < 1.0 && Length(ball.vel) < 1.0 && place == 0)
		{
			b.job = Job::Kickoff;
			b.target = ball.pos;
			b.speed = b.t.topSpeed;
			return;
		}

		PathPoint p;
		const bool canReach = Intercept(c, b.t, p);
		bool attack = place == 0;
		// Beaten to the ball with play coming at our goal: get goal-side instead of diving in.
		const Vec3 toBall = Flat(ball.pos - c.pos);
		const Vec3 toMeet = Flat(p.pos - c.pos); // judged where the ball will be playable, not where it flies now
		const bool challenge = toMeet.x * sign > 0.3 * Length(toMeet) && Length(toBall) < b.t.challenge;
		Real margin = b.t.readMargin;
		for (size_t i = 0; i < m.world.cars.size() && b.t.covered > 0.0; ++i)
			if (int(i) != b.car && m.players[i].team == team && (ball.pos.x - m.world.cars[i].pos.x) * sign > 500.0) { margin += b.t.covered; break; }
		if (attack && b.t.reads && !threat && !challenge && best[1 - team] + margin < best[team] && ball.pos.x * sign < b.t.readDepth) attack = false;

		if (attack)
		{
			b.job = Job::Attack;
			if (c.boost < b.t.refuelAt && b.t.boosts && !threat && p.t > 1.8 && !(b.t.minds && exposed))
			{
				const int pad = FindPad(m, c, p.pos, 500.0);
				if (pad >= 0) { b.job = Job::Refuel; b.target = m.pads[size_t(pad)].pos; b.speed = b.t.topSpeed; return; }
			}
			PlanStrike(b, m, c, p, canReach, sign, threat);
			if (b.t.aerials && b.move == Move::None) TryAerial(b, m, c, p, canReach, sign);
			return;
		}

		const bool last = place == m.rules.teamSize - 1;
		const Vec3 soon = Flat(At(0.7).pos);
		if (last || m.rules.teamSize == 1)
		{
			b.job = Job::Guard;
			const Vec3 out = soon - ownGoal;
			// Push up when play is far away, drop back when it is close.
			b.target = ownGoal + Normalized(out, {sign, 0, 0}) * Clamp(Length(out) * b.t.guardPush, 420.0, 3000.0);
		}
		else
		{
			b.job = Job::Support;
			const Real side = m.world.cars[size_t(attacker[team])].pos.y > soon.y ? -1.0 : 1.0;
			b.target = {soon.x - sign * 1700.0, soon.y * 0.45 + side * 500.0, 0.0};
		}
		b.target = Inside(m, b.target, 350.0);
		// Give team-mates room.
		for (size_t i = 0; i < m.world.cars.size(); ++i)
		{
			if (int(i) == b.car || m.players[i].team != team) continue;
			const Vec3 gap = Flat(b.target - m.world.cars[i].pos);
			const Real dist = Length(gap);
			if (dist < 650.0) b.target += Normalized(gap, {0, 1, 0}) * (650.0 - dist);
		}
		const bool late = (c.pos.x - soon.x) * sign > -500.0; // not yet safely behind the ball
		const bool danger = b.t.minds && exposed;
		if (c.boost < 55.0 && !threat)
		{
			const int pad = FindPad(m, c, b.target, danger ? 130.0 : c.boost < 25.0 ? 1500.0 : 600.0, danger ? 0.0 : 1400.0);
			if (pad >= 0) { b.job = Job::Refuel; b.target = m.pads[size_t(pad)].pos; }
		}
		const Real dist = Length(Flat(b.target - c.pos));
		b.speed = b.job == Job::Refuel ? std::min(b.t.topSpeed, 1500.0) : Clamp(dist * 1.5, 0.0, b.t.topSpeed);
		b.boost = b.t.boosts && dist > 2600.0 && c.boost > 30.0;
		// A pad on the way must not make it stop and turn round.
		if (late && b.t.hustles && best[1 - team] < 2.6 && (dist > 500.0 || b.job == Job::Refuel)) { b.speed = b.t.topSpeed; b.boost = b.t.boosts; b.home = true; }
	}

	// Choose where to drive so that the hit sends the ball the right way.
	void PlanStrike(Bot& b, const Match& m, const CarState& c, const PathPoint& p, bool canReach, Real sign, bool threat)
	{
		const ArenaDims& d = m.world.arena.dims;
		Vec3 want;
		if (threat || p.pos.x * sign < -d.halfLength * 0.45) // clear it: forwards and out towards the nearer side
			want = Vec3(sign * 1500.0, (p.pos.y >= 0.0 ? 1.0 : -1.0) * 750.0, 0.0) - Flat(p.vel) * 0.4;
		else // shoot
		{
			Real across = Clamp(p.pos.y * 0.3, -550.0, 550.0);
			if (b.t.places)
				for (size_t i = 0; i < m.world.cars.size(); ++i)
				{
					const Vec3& o = m.world.cars[i].pos;
					if (Match::AttackSign(m.players[i].team) != sign && o.x * sign > d.halfLength - 2600.0 && std::fabs(o.y) < 1100.0)
						across = o.y > 0.0 ? -600.0 : 600.0;
				}
			want = Normalized(Flat(Vec3(sign * (d.halfLength + 250.0), across, 0.0) - p.pos)) * 1900.0 - Flat(p.vel) * b.t.carry;
		}
		Vec3 hit = Turned(Normalized(want, {sign, 0.0, 0.0}), b.noise);
		const Vec3 rel = Flat(c.pos - p.pos);
		bool backwards = false;
		if (b.t.detour > 0.0 && Length(rel) > 1.0)
		{
			// Under pressure, hit it from where the car already is and only bend the line a little.
			const Vec3 straight = Normalized(rel) * -1.0;
			const Real slack = std::max(0.0, best[sign > 0.0 ? Orange : Blue] - p.t), limit = b.t.detour + (threat ? 0.0 : slack * 1.2);
			const Real angle = std::atan2(straight.x * hit.y - straight.y * hit.x, Dot(straight, hit));
			if (std::fabs(angle) > limit) hit = Turned(straight, std::copysign(limit, angle));
			// Is that line heading for our own goal?
			const Real toLine = p.pos.x * sign + d.halfLength;
			backwards = hit.x * sign < -0.1 && std::fabs(p.pos.y + hit.y / -(hit.x * sign) * toLine) < d.goalHalfWidth + 350.0;
		}
		b.hitDir = hit;

		const Real along = Dot(rel, hit);
		const Vec3 lateral = rel - hit * along;
		const Real off = Length(lateral), dist = Length(rel);
		if (backwards || (b.t.detour <= 0.0 && b.t.retreats && (c.pos.x - p.pos.x) * sign > 0.0 && p.pos.x * sign < 2800.0))
		{
			// Beaten: get goal-side first, passing the ball on whichever side the car is already on.
			const Vec3 ownGoal(-sign * d.halfLength, 0.0, 0.0);
			const Vec3 spot = ownGoal + (Flat(p.pos) - ownGoal) * 0.5;
			const Real pass = (c.pos.x - p.pos.x) * sign > 250.0 ? 0.0 : (c.pos.y > p.pos.y ? 320.0 : -320.0);
			b.target = Inside(m, spot + Vec3(0.0, pass, 0.0), 200.0);
			b.speed = b.t.topSpeed;
			b.home = b.t.hustles;
			return;
		}
		if (along > -70.0)
		{
			// In front of the ball: loop round behind it, wide enough not to knock it backwards.
			const Vec3 out = off > 40.0 ? lateral * (1.0 / off) : Vec3(0.0, p.pos.y > 0.0 ? -1.0 : 1.0, 0.0);
			b.target = Inside(m, Flat(p.pos) - hit * 620.0 + out * 430.0, 160.0);
			b.speed = b.t.topSpeed;
			return;
		}
		const Real lead = std::min(off * b.t.swing, Clamp(-along * 0.7, 0.0, 1300.0));
		b.target = Inside(m, Flat(p.pos) - hit * (lead + 30.0), 105.0);
		b.speed = canReach ? Clamp(dist / std::max(p.t, 0.05) * b.t.hurry, 650.0, b.t.topSpeed) : b.t.topSpeed;
	}

	// Acceleration needed from boost to be at `to` in t seconds after a jump.
	static Vec3 FlightNeed(const CarState& c, const Vec3& to, Real t, Real gravity, Real lift)
	{
		const Vec3 drift = c.pos + (c.vel + c.Up() * lift) * t + Vec3(0.0, 0.0, 0.5 * gravity * t * t);
		return (to - drift) * (2.0 / (t * t));
	}
	void TryAerial(Bot& b, const Match& m, const CarState& c, const PathPoint& ground, bool canReach, Real sign)
	{
		if (!c.Grounded() || c.Up().z < 0.95 || c.boost < 30.0 || Length(c.vel) < 500.0) return;
		for (size_t i = 45; i < std::min<size_t>(path.size(), 150); i += 5)
		{
			PathPoint p = path[i];
			p.t -= age;
			if (p.pos.z < 380.0 || p.pos.z > 1250.0) continue;
			if (canReach && ground.t < p.t + 0.35) return; // easier to wait for it to come down
			const Vec3 goal(sign * (m.world.arena.dims.halfLength + 200.0), 0.0, 250.0);
			const Vec3 dir = Normalized(goal - p.pos);
			const Vec3 spot = p.pos - dir * 115.0;
			const Vec3 flat = Normalized(Flat(spot - c.pos), {sign, 0, 0});
			if (Dot(flat, dir) < 0.35 || Dot(flat, Normalized(Flat(c.Forward()), flat)) < 0.9) continue;
			const Real need = Length(FlightNeed(c, spot, p.t, m.world.carTuning.gravity, 480.0));
			if (need > 780.0 || need * p.t / 1000.0 * 32.0 > c.boost) continue;
			b.move = Move::Aerial; b.moveTime = 0.0; b.dodged = false; b.meet = spot; b.meetIn = p.t;
			return;
		}
	}

	// Turn the car towards a direction in the air.
	static void Point(const CarState& c, const Vec3& forward, const Vec3& up, CarInput& in)
	{
		const Vec3 turn = c.rot.Unrotate(Cross(c.Forward(), forward) * (Dot(c.Forward(), forward) < 0.0 ? 2.0 : 1.0) + c.Forward() * Dot(Cross(c.Up(), up), c.Forward()) * 0.8);
		const Vec3 w = c.rot.Unrotate(c.spin);
		in.roll = Clamp(-(turn.x * 3.0 - w.x * 0.35), -1.0, 1.0);
		in.pitch = Clamp(turn.y * 4.5 - w.y * 0.75, -1.0, 1.0);
		in.yaw = Clamp(turn.z * 4.5 - w.z * 0.8, -1.0, 1.0);
	}
	// Get the wheels under the car before landing, on whatever surface is coming up.
	static void Level(const Match& m, const CarState& c, CarInput& in)
	{
		Vec3 up = m.world.arena.Normal(c.pos + c.vel * 0.25);
		if (up.z < -0.5) up = {0.0, 0.0, 1.0};
		const Vec3 along = c.vel - up * Dot(c.vel, up);
		const Vec3 nose = c.Forward() - up * Dot(c.Forward(), up);
		Point(c, Normalized(Length(along) > 250.0 ? along : nose, c.Forward()), up, in);
		in.throttle = 1.0;
	}

	// At the mouth of a goal with the post in the way: come out through the middle first.
	static Vec3 PastPost(const Match& m, const CarState& c, const Vec3& target)
	{
		const ArenaDims& d = m.world.arena.dims;
		if (std::fabs(c.pos.x) < d.halfLength - 300.0 || std::fabs(c.pos.y) > d.goalHalfWidth || std::fabs(target.y) < d.goalHalfWidth - 120.0) return target;
		const Vec3 way = Flat(target - c.pos);
		for (int i = 1; i <= 6 && Length(way) * i / 6.0 < 700.0; ++i)
		{
			Vec3 p = c.pos + way * (i / 6.0);
			p.z = 60.0;
			if (m.world.arena.Clearance(p) < 58.0) return {std::copysign(d.halfLength - 420.0, c.pos.x), Clamp(target.y, 260.0 - d.goalHalfWidth, d.goalHalfWidth - 260.0), 0.0};
		}
		return target;
	}

	void Drive(const Match& m, Bot& b, const CarState& c, Vec3 target, Real speed, bool boost, CarInput& in)
	{
		target = PastPost(m, c, target);
		const Vec3 l = c.rot.Unrotate(target - c.pos);
		const Real angle = std::atan2(l.y, l.x), dist = std::hypot(l.x, l.y), v = Dot(c.vel, c.Forward());
		const bool strike = b.job == Job::Attack && dist < b.t.backsUp;
		b.reversing = std::fabs(angle) > 1.9 && (strike || (b.home && v < 450.0));
		if (b.reversing)
		{
			// Backing up is as fast as driving, saves the turn and keeps the nose towards the play.
			in.throttle = -1.0;
			in.steer = Clamp(-std::atan2(-l.y, -l.x) * 2.8, -1.0, 1.0);
			return;
		}
		in.steer = Clamp(angle * 2.8, -1.0, 1.0);
		in.slide = std::fabs(angle) > 1.3 && v > 750.0;
		// Too fast to make the turn: ease off instead of circling the target.
		const Real r = m.world.carTuning.TurnRadius(std::fabs(v));
		const Vec3 pivot(0.0, l.y >= 0.0 ? r : -r, 0.0);
		if (Length(Vec3(l.x, l.y, 0.0) - pivot) < r * 0.94) speed = std::min(speed, 520.0);
		const Real gap = speed - v;
		in.throttle = speed < 40.0 ? (std::fabs(v) < 40.0 ? 0.0 : Clamp(-v / 200.0, -1.0, 1.0)) : Clamp(gap / 150.0, -1.0, 1.0);
		if (in.throttle >= 0.0 && in.throttle < 0.05 && speed >= 40.0) in.throttle = 0.05;
		in.boost = boost && speed > 1500.0 && gap > 60.0 && std::fabs(angle) < 0.28;
		if (b.t.flips && !in.boost && speed > 1700.0 && dist > (b.home ? 1500.0 : 2300.0) && std::fabs(angle) < 0.1 && v > 950.0 && v < 1750.0 && c.Up().z > 0.97)
		{
			b.move = Move::SpeedFlip; b.moveTime = 0.0; b.dodged = false;
		}
	}

	// Heading home with the ball in the way: pass it on the side the car is already on.
	Vec3 AroundBall(const Bot& b, const Match& m, const CarState& c) const
	{
		const Real sign = Match::AttackSign(m.players[size_t(b.car)].team);
		const Vec3 way = Flat(b.target - c.pos), dir = Normalized(way);
		const Vec3 toBall = Flat(m.world.ball.pos - c.pos);
		const Vec3 then = Flat(At(Dot(toBall, dir) / std::max(500.0, Length(c.vel))).pos), rel = then - Flat(c.pos);
		const Real along = Dot(rel, dir), wide = Length(rel - dir * along);
		if (m.world.ball.pos.z > 330.0 || along < 0.0 || along > Length(way) + 100.0 || along > 1800.0 || wide > 270.0 || dir.x * sign > 0.25) return b.target;
		const Vec3 side(-dir.y, dir.x, 0.0);
		return Inside(m, then + side * (Dot(rel, side) > 0.0 ? -330.0 : 330.0), 130.0);
	}

	void Dodge(Bot& b, const CarState& c, const Vec3& towards, CarInput& in)
	{
		const Vec3 f = Normalized(Flat(c.Forward()), {1, 0, 0}), d = Normalized(Flat(towards), f);
		in.jump = true;
		in.pitch = Dot(d, f);
		in.yaw = Dot(d, Vec3(-f.y, f.x, 0.0));
		b.dodged = true;
	}

	CarInput Act(Bot& b, const Match& m, Real dt)
	{
		CarInput in;
		const CarState& c = m.world.cars[size_t(b.car)];
		const BallState& ball = m.world.ball;
		const Vec3 toBall = ball.pos - c.pos;

		if (b.move != Move::None)
		{
			b.moveTime += dt;
			const Real t = b.moveTime;
			if ((t > 0.35 && c.Grounded()) || t > 3.2) b.move = Move::None;
			else if (b.move == Move::Aerial)
			{
				b.meetIn -= dt;
				const PathPoint& now = At(b.meetIn);
				if (b.meetIn < 0.02 || Length(now.pos - b.meet) > 330.0) { b.move = Move::None; Level(m, c, in); return in; }
				const Vec3 need = FlightNeed(c, b.meet, b.meetIn, m.world.carTuning.gravity, t < 0.2 ? 300.0 * (1.0 - t / 0.2) : 0.0);
				const Vec3 dir = Length(need) > 120.0 ? Normalized(need) : Normalized(toBall);
				in.jump = t < 0.2;
				if (t > 0.05) Point(c, dir, {0, 0, 1}, in);
				if (!b.dodged && t > 0.25 && t < 0.32 && need.z > 350.0) { in = CarInput(); in.jump = true; b.dodged = true; }
				in.boost = Dot(c.Forward(), dir) > 0.8 && Length(need) > 200.0;
				return in;
			}
			else
			{
				const bool shot = b.move != Move::SpeedFlip;
				const Real hold = b.move == Move::JumpShot ? 0.2 : 0.07;
				const Vec3 aim = shot ? toBall : c.Forward();
				in.throttle = 1.0;
				if (t < hold) in.jump = true;
				else if (!b.dodged && t > hold + 0.03 && (b.move != Move::JumpShot || Length(toBall) < 235.0)) Dodge(b, c, aim, in);
				else if (c.dodge < 0.0) Level(m, c, in);
				return in;
			}
		}
		if (!c.Grounded())
		{
			Level(m, c, in);
			in.jump = c.flippedTime > 0.06 && !c.jumpHeld; // on its roof
			return in;
		}

		// Wedged against something: go the other way for a moment, swinging round towards the target.
		if (b.backOff > 0.0)
		{
			b.backOff -= dt;
			in.throttle = b.reversing ? 1.0 : -1.0;
			in.steer = (c.rot.Unrotate(b.target - c.pos).y > 0.0) == b.reversing ? 0.8 : -0.8;
			return in;
		}
		b.stuck = (b.speed > 400.0 && Length(c.vel) < 70.0) ? b.stuck + dt : 0.0;
		if (b.stuck > 0.3) { b.stuck = 0.0; b.backOff = 0.4; }

		const bool striking = b.job == Job::Attack || b.job == Job::Kickoff;
		if (striking && c.Up().z > 0.85)
		{
			const Vec3 flat = Flat(toBall), dir = Normalized(flat, {1, 0, 0});
			const Real closing = Dot(c.vel - ball.vel, dir), hitIn = (Length(flat) - 140.0) / std::max(closing, 200.0);
			const Real height = At(hitIn).pos.z, facing = Dot(dir, Normalized(Flat(c.Forward()), dir));
			if (facing > 0.93 && Dot(dir, b.hitDir) > 0.45 && hitIn > 0.0)
			{
				if (b.t.flips && height < 170.0 && hitIn < b.t.flipAt && closing > 350.0) { b.move = Move::FlipShot; b.moveTime = 0.0; b.dodged = false; }
				else if (height >= 170.0 && height < b.t.reach && hitIn < (height - 70.0) / 420.0 + 0.06) { b.move = Move::JumpShot; b.moveTime = 0.0; b.dodged = !b.t.flips; }
				if (b.move != Move::None) { in.jump = true; in.throttle = 1.0; return in; }
			}
		}
		if (b.t.steersClear && !striking) b.target = AroundBall(b, m, c);
		if (b.job == Job::Guard && Length(Flat(b.target - c.pos)) < 260.0)
			Drive(m, b, c, c.pos + Normalized(Flat(toBall), {1, 0, 0}) * 500.0, Dot(Normalized(Flat(toBall)), c.Forward()) > 0.8 ? 0.0 : 380.0, false, in);
		else Drive(m, b, c, b.target, b.speed, b.boost, in);
		return in;
	}
};
} // namespace slip
