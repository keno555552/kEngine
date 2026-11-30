#pragma once

typedef struct Vector2 {

	///定義
	float x, y;

	///演算子再定義
	Vector2 operator+(const Vector2& target)const;
	Vector2 operator-(const Vector2& target)const;
	Vector2 operator*(const Vector2& target)const;
	Vector2 operator/(const Vector2& target)const;
	Vector2 operator*(const float& target)const;
	friend Vector2 operator*(float scalar, const Vector2& vec);
	Vector2 operator/(const float& target)const;

	///int
	Vector2 operator*(const int& target)const;
	friend Vector2 operator*(int scalar, const Vector2& vec);

	bool operator==(const Vector2& target)const;
	bool operator!=(const Vector2& target)const;
}Vector2;


