#pragma once
#include "Geometry/Interpolation.h"
#include "Vector2.h"
#include "Vector3.h"

template <typename T>
T Bezier(const T& p0, const T& p1, const T& p2, float t) {
	return Lerp(Lerp(p0, p1, t), Lerp(p1, p2, t), t);
}
