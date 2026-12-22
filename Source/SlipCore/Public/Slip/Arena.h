// Slipstrike core: the arena as one continuous distance field.
// Wheels, car bodies, the ball and the bots all query this, so curves are truly smooth
// and there are no mesh seams to catch on.
#pragma once

#include "Slip/SlipMath.h"

namespace slip
{
struct ArenaDims
{
	Real halfLength = 5400.0;    // centre spot to end wall
	Real halfWidth = 3900.0;     // centre spot to side wall
	Real height = 2000.0;
	Real cornerRadius = 1500.0;  // sweeping rounded corners in plan view
	Real floorRamp = 340.0;      // floor-to-wall curve
	Real ceilingRamp = 520.0;    // wall-to-ceiling curve
	Real goalHalfWidth = 930.0;
	Real goalHeight = 680.0;
	Real goalDepth = 900.0;
	Real goalRamp = 180.0;       // curve at the back of the goal
	Real rampTaper = 600.0;      // distance over which the end ramp flattens out beside a goal
};

class Arena
{
public:
	ArenaDims dims;

	// Distance from p to the nearest surface. Positive inside the arena, negative in solid.
	Real Clearance(const Vec3& p) const
	{
		const Real ax = std::fabs(p.x), ay = std::fabs(p.y);
		const ArenaDims& d = dims;
		if (ay < d.goalHalfWidth && p.z < d.goalHeight)
		{
			if (ax > d.halfLength) return Pocket(ax, ay, p.z);
			// In front of the opening the end wall is only its rim (posts and crossbar).
			const Real rim = std::min(d.goalHalfWidth - ay, d.goalHeight - p.z);
			return std::min(p.z, std::hypot(d.halfLength - ax, rim));
		}
		const Real field = Field(ax, ay, p.z);
		return ax > d.halfLength ? std::max(field, Pocket(ax, ay, p.z)) : field;
	}

	// Unit surface normal, pointing into the arena.
	Vec3 Normal(const Vec3& p) const
	{
		const Real e = 0.5;
		return Normalized(Vec3(
			Clearance({p.x + e, p.y, p.z}) - Clearance({p.x - e, p.y, p.z}),
			Clearance({p.x, p.y + e, p.z}) - Clearance({p.x, p.y - e, p.z}),
			Clearance({p.x, p.y, p.z + e}) - Clearance({p.x, p.y, p.z - e})));
	}

	// March a ray to the first surface. dir must be unit length.
	bool Raycast(const Vec3& origin, const Vec3& dir, Real maxDist, Real& outDist) const
	{
		Real t = 0.0;
		for (int i = 0; i < 160 && t <= maxDist; ++i)
		{
			const Real c = Clearance(origin + dir * t);
			if (c < 0.02) { outDist = t; return true; }
			t += c * 0.92; // the field is very slightly steeper than 1 where ramps taper
		}
		return false;
	}

	// +1 when the whole ball is over the +X goal line, -1 for the -X goal, 0 otherwise.
	int GoalAt(const Vec3& ball, Real radius) const
	{
		if (std::fabs(ball.y) > dims.goalHalfWidth || ball.z > dims.goalHeight) return 0;
		if (ball.x > dims.halfLength + radius) return 1;
		if (ball.x < -dims.halfLength - radius) return -1;
		return 0;
	}

private:
	// Inner fillet between two perpendicular surfaces at distances a and b.
	static Real Fillet(Real a, Real b, Real r)
	{
		return (r > 0.0 && a < r && b < r) ? r - std::hypot(r - a, r - b) : std::min(a, b);
	}
	Real Field(Real ax, Real ay, Real z) const
	{
		const ArenaDims& d = dims;
		const Real qx = ax - (d.halfLength - d.cornerRadius), qy = ay - (d.halfWidth - d.cornerRadius);
		const Real wall = (qx > 0.0 && qy > 0.0) ? d.cornerRadius - std::hypot(qx, qy)
		                                       : std::min(d.halfLength - ax, d.halfWidth - ay);
		const Real ramp = d.floorRamp * SmoothStep((ay - d.goalHalfWidth) / d.rampTaper);
		return std::min(Fillet(wall, z, ramp), Fillet(wall, d.height - z, d.ceilingRamp));
	}
	Real Pocket(Real ax, Real ay, Real z) const
	{
		const ArenaDims& d = dims;
		const Real back = d.halfLength + d.goalDepth - ax;
		return std::min({d.goalHalfWidth - ay, d.goalHeight - z, Fillet(back, z, d.goalRamp)});
	}
};
} // namespace slip
