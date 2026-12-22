// Slipstrike core: small math library shared by the simulation.
// Axes match Unreal: X along the pitch, Y right, Z up. Units are centimetres and seconds.
#pragma once

#include <algorithm>
#include <cmath>

namespace slip
{
using Real = double;

inline Real Clamp(Real v, Real lo, Real hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline Real Lerp(Real a, Real b, Real t) { return a + (b - a) * t; }
inline Real SmoothStep(Real t)
{
	t = Clamp(t, 0.0, 1.0);
	return t * t * (3.0 - 2.0 * t);
}

struct Vec3
{
	Real x = 0.0, y = 0.0, z = 0.0;

	Vec3() = default;
	Vec3(Real inX, Real inY, Real inZ) : x(inX), y(inY), z(inZ) {}

	Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
	Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
	Vec3 operator-() const { return {-x, -y, -z}; }
	Vec3 operator*(Real s) const { return {x * s, y * s, z * s}; }
	Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
	Vec3& operator-=(const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
	Vec3& operator*=(Real s) { x *= s; y *= s; z *= s; return *this; }
};

inline Real Dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 Cross(const Vec3& a, const Vec3& b)
{
	return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline Real LengthSq(const Vec3& v) { return Dot(v, v); }
inline Real Length(const Vec3& v) { return std::sqrt(LengthSq(v)); }
inline Vec3 Normalized(const Vec3& v, const Vec3& fallback = Vec3(0.0, 0.0, 1.0))
{
	const Real len = Length(v);
	return len > 1e-9 ? v * (1.0 / len) : fallback;
}
inline Vec3 ClampLength(const Vec3& v, Real maxLen)
{
	const Real sq = LengthSq(v);
	return sq > maxLen * maxLen ? v * (maxLen / std::sqrt(sq)) : v;
}
inline bool IsFinite(const Vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

struct Quat
{
	Real w = 1.0, x = 0.0, y = 0.0, z = 0.0;

	static Quat FromAxisAngle(const Vec3& unitAxis, Real radians)
	{
		const Real s = std::sin(radians * 0.5);
		return {std::cos(radians * 0.5), unitAxis.x * s, unitAxis.y * s, unitAxis.z * s};
	}
	Quat operator*(const Quat& o) const
	{
		return {w * o.w - x * o.x - y * o.y - z * o.z,
		        w * o.x + x * o.w + y * o.z - z * o.y,
		        w * o.y - x * o.z + y * o.w + z * o.x,
		        w * o.z + x * o.y - y * o.x + z * o.w};
	}
	Quat Conjugate() const { return {w, -x, -y, -z}; }
	void Normalize()
	{
		const Real len = std::sqrt(w * w + x * x + y * y + z * z);
		if (len < 1e-12) { *this = Quat(); return; }
		w /= len; x /= len; y /= len; z /= len;
	}
	Vec3 Rotate(const Vec3& v) const
	{
		const Vec3 q(x, y, z);
		const Vec3 t = Cross(q, v) * 2.0;
		return v + t * w + Cross(q, t);
	}
	Vec3 Unrotate(const Vec3& v) const { return Conjugate().Rotate(v); }
	// Advance by a world-space angular velocity.
	void Integrate(const Vec3& omega, Real dt)
	{
		const Real speed = Length(omega);
		if (speed < 1e-9) return;
		*this = FromAxisAngle(omega * (1.0 / speed), speed * dt) * *this;
		Normalize();
	}
};
} // namespace slip
