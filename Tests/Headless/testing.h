#pragma once
#include <cstdio>
#include <random>
#include "Slip/SlipMath.h"

using namespace slip;

static int gPassed = 0, gFailed = 0;
#define EXPECT(cond, ...) do { const bool ok_ = (cond); ok_ ? ++gPassed : ++gFailed; \
	std::printf(ok_ ? "  ok    " : "  FAIL  "); std::printf(__VA_ARGS__); std::printf("\n"); } while (0)

static const Real DT = 1.0 / 120.0;
static std::mt19937_64 gRng(20261222);
inline Real Rand(Real lo, Real hi) { return std::uniform_real_distribution<Real>(lo, hi)(gRng); }
inline Vec3 RandDir() { std::normal_distribution<Real> g; const Real x = g(gRng), y = g(gRng), z = g(gRng); return Normalized({x, y, z}); }
inline int Finish() { std::printf("\n%d passed, %d failed\n\n", gPassed, gFailed); return gFailed ? 1 : 0; }
