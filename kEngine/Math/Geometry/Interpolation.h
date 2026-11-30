#pragma once
#include "MathsIncluder.h"

/// <summary>
/// 線形補間（float / Vector2 / Vector3 / Vector4 共通）
/// </summary>
/// <param name="a">始点</param>
/// <param name="b">終点</param>
/// <param name="t">補間係数 0.0f～1.0f</param>
template <typename T>
T Lerp(const T& a, const T& b, float t) {
    return a + (b - a) * t;
}

//void Draw3DLine(const Line& line, const Matrix4x4& viewProjectionMatrix, const Matrix4x4& viewportMatrix, int color);

//void DrawGrid(const Matrix4x4& viewProjectionMatrix, const Matrix4x4& viewportMatrix);

Vector3 CubicSpline(
    const Vector3& v0, const Vector3& outTan0,
    const Vector3& v1, const Vector3& inTan1,
    float t, float dt
);

Quaternion CubicSplineQuat(
    const Quaternion& v0, const Quaternion& outTan0,
    const Quaternion& v1, const Quaternion& inTan1,
    float t, float dt
);