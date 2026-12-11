#pragma once
#include "Object\Object.h"
#include "kEngine.h"
#include "Math\Geometry\Collision\crashDecision.h"
#include "GAME\Setting\GameConfig.h"

class Enemy :public Object
{
	public:
	Enemy(kEngine* system, const Vector3& position = Vector3{ 0,0,0 });
	~Enemy();
	void Update(Camera* camera) override;
	void Draw() override;
	Vector3 GetPosition() { return mainPosition.transform.translate; }
	void SetPosition(const Vector3& position) { mainPosition.transform.translate = position; }
	bool IsAlive() const { return isAlive_; }
	void SetAlive(bool isAlive) { isAlive_ = isAlive; }
	bool IsInvincible() const { return !invincibleTimer_.GetIsMax(); }


	/// ========== 落下 ========== ///
	bool IsFalling() const { return isFalling_; }
	void StartFall() { isFalling_ = true; velocityY_ = 0.0f; }
	void Land() { isFalling_ = false; velocityY_ = 0.0f; }
	Vector3 GetVelocity() const { return { 0.0f, velocityY_, 0.0f }; }

	float GetState() const { return static_cast<float>(hp_); }
	void SetHP(float hp) { hp_ = static_cast<int>(hp); }
	void GetDamage(float damage = 1);
	
	void SetFaceRight(bool isFaceRight) { isFaceRight_ = isFaceRight; }
	bool IsFaceRight() const { return isFaceRight_; }

	AABB& GetAABB();

private:

	/// ======== モデルハンドル ======== ///
	int MH_Model_{};

	int TH_White5x5_{};
	int TH_Model_{};

	int SH_Damage_{};

	/// ========== 落下関連 ========== ///
	bool isFalling_ = false;
	float velocityY_ = 0.0f;

	/// ========== 回転関連 ========== ///
	/// ターンレート
	float turningRate_ = 0.0f;
	/// ターンタイマー
	Timer turnTimer_;

	/// ========== 状態関連 ========== ///
	Timer damageEffectTimer_;
	Timer invincibleTimer_;

	/// ===== アニメーション関連 ===== ///
	Timer animationTimer_;
	bool isTimeUp_ = true;

private:

	/// 当たり判定
	AABB hitBox_{};

	/// HP
	int hp_ = 2;

	/// フラグ
	bool isAlive_ = true;
	/// Face right
	bool isFaceRight_ = true;
};

