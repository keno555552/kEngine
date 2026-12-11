#pragma once
#include "LinearAlgebra/Vector3.h"

/// OBB
struct OBB final {
	Vector3 orientations[3];
	Vector3 center;
	Vector3 size;
};