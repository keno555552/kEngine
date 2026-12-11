#include "Enemy.h"
#include "Math/Kinematics/Gravity.h"
#include <numbers>

Enemy::Enemy(kEngine* system, const Vector3& position) {
	Object::IntObject(system);

	MH_Model_ = system_->SetModelObj("GAME/resources/Object/enemy/enemy.obj");
	TH_White5x5_ = system_->LoadTexture("kEngine/EngineAssets/TemplateResource/texture/white5x5.png");
	TH_Model_ = system_->LoadTexture("GAME/resources/Object/enemy/enemy.png");

	SH_Damage_ = system_->SoundLoadSE("GAME/resources/Sound/SE/enemyDamage.wav");

	/// モデル（見た目は自分で持つ）
	Object::CreateModelData(MH_Model_);
	mainPosition.transform.translate = position;
	mainPosition.transform.scale = { 0.5f, 0.5f, 0.5f };
	objectParts_[0].transform.translate.y = -1.0f;

	/// Timer 初期化
	turnTimer_.Init0(GameConfig::kEnemyTurnTime, system_->GetTimeManager());
	damageEffectTimer_.InitM(GameConfig::kEnemyDamageEffectTime, system_->GetTimeManager());
	invincibleTimer_.InitM(GameConfig::kEnemyInvincibleTime, system_->GetTimeManager());   // 最初は無敵じゃない
	animationTimer_.Init0(GameConfig::kEnemyAnimationTime, system_->GetTimeManager());

}

Enemy::~Enemy() {
}

void Enemy::Update(Camera* camera) {

	if (!isAlive_)return;

	float deltaTime = system_->GetDeltaTime();

	// ======== 轉身控制（依 isFaceRight_ 與當前 Y 軸角度對比）======== //
	float targetYaw = isFaceRight_ ? 0.0f : std::numbers::pi_v<float>;
	float currentYaw = mainPosition.transform.rotate.y;
	// 將差值規範到 [-pi, pi]
	float diff = targetYaw - currentYaw;
	while (diff > std::numbers::pi_v<float>) diff -= 2.0f * std::numbers::pi_v<float>;
	while (diff < -std::numbers::pi_v<float>) diff += 2.0f * std::numbers::pi_v<float>;

	if (std::abs(diff) > 0.001f) {
		float turnSpeed = std::numbers::pi_v<float> / GameConfig::kEnemyTurnTime;
		float step = std::clamp(diff, -turnSpeed * deltaTime, turnSpeed * deltaTime);
		mainPosition.transform.rotate.y += step;
	} else {
		mainPosition.transform.rotate.y = targetYaw;
	}

	/// ======== 移動 ======== //
	if (isFalling_) {
		/// 落下中は左右に動かない。速度だけ計算（実際に動かすのは CollisionManager）
		velocityY_ = GravityCalc(velocityY_, GameConfig::gravity, GameConfig::limitFallSpeed, deltaTime);
	} else if (isFaceRight_) {
		mainPosition.transform.translate.x += GameConfig::kEnemyAcceleration * deltaTime;
	} else {
		mainPosition.transform.translate.x -= GameConfig::kEnemyAcceleration * deltaTime;
	}

	/// ====== 被ダメージエフェクト制御 ====== ///
	if (damageEffectTimer_.parameter_ != damageEffectTimer_.maxTime_) {
		damageEffectTimer_.ToMix();
	} else {
		if (objectParts_[0].materialConfig->textureHandle == TH_White5x5_) {
			objectParts_[0].materialConfig->enableLighting = true;
			objectParts_[0].materialConfig->textureHandle = TH_Model_;
		}
	}
	/// 無敵時間
	if (!invincibleTimer_.GetIsMax()) invincibleTimer_.ToMix();

	/// ====== アニメーション制御 ====== ///

	if (isTimeUp_) {
		animationTimer_.ToMix();
		if (animationTimer_.parameter_ == animationTimer_.maxTime_)isTimeUp_ = false;
	} else {
		animationTimer_.ToZero();
		if (animationTimer_.parameter_ == 0.0f)isTimeUp_ = true;
	}

	objectParts_[0].transform.scale.x = GameConfig::kEnemyAnimationSmallSize + (GameConfig::kEnemyAnimationBigSize - GameConfig::kEnemyAnimationSmallSize) * animationTimer_.linearity();

	Object::Update(camera);
}

void Enemy::Draw() {
	if (!isAlive_)return;
	Object::Draw();
}

void Enemy::GetDamage(float damage) {

	if (IsInvincible()) return;      // 無敵中は受けない
	invincibleTimer_.Reset0();

	hp_ -= static_cast<int>(damage);

	if (hp_ <= 0) {
		isAlive_ = false;
	}

	damageEffectTimer_.Reset0();

	objectParts_[0].materialConfig->enableLighting = false;
	objectParts_[0].materialConfig->textureHandle = TH_White5x5_;


	system_->SoundPlaySE(SH_Damage_,0.6f);
}

AABB& Enemy::GetAABB() {
	const Vector3& s = mainPosition.transform.scale;
	float halfWidth = 0.5f * std::abs(s.x);
	float halfHeight = 0.3f * std::abs(s.y);
	float halfDepth = 0.5f * std::abs(s.z);
	hitBox_.min = mainPosition.transform.translate - Vector3(halfWidth, halfHeight, halfDepth);
	hitBox_.max = mainPosition.transform.translate + Vector3(halfWidth, halfHeight, halfDepth);
	return hitBox_;
}



