#define NOMINMAX ///<<<必ずすべでのファイルの先頭に書くこと
#include "Player.h"
#include <algorithm>
#include <numbers>
#include "GAME/Object/Bullet/Bullet.h"
#include "GAME/Object/Sight/Sight.h"

Player::Player(kEngine* system, const Vector3& position) {
	Object::IntObject(system);

	/// リソースローティング
	MH_playerModel_ = system_->SetModelObj("GAME/resources/Object/player/player.obj");
	MH_pickaxe_ = system_->SetModelObj("GAME/resources/Object/pickaxe/pickaxe.obj");


	TH_playerTexture_ = system_->LoadTexture("GAME/resources/Object/player/playerUV.png");
	TH_playerTexture_damaged_ = system_->LoadTexture("GAME/resources/Object/player/playerUV_damage.png");
	TH_playerTexture_dead_ = system_->LoadTexture("GAME/resources/Object/player/playerUV_dead.png");

	TH_White5x5_ = system_->LoadTexture("kEngine/EngineAssets/TemplateResource/texture/white5x5.png");

	SH_JUMP_ = system_->SoundLoadSE("GAME/resources/sound/SE/player_jump.wav");
	SH_SHOOT_ = system_->SoundLoadSE("GAME/resources/sound/SE/player_attack.wav");
	SH_DAMAGE_ = system_->SoundLoadSE("GAME/resources/sound/SE/playerDamage.wav");

	/// モデル（見た目は自分で持つ）
	Object::CreateModelData(MH_playerModel_);
	mainPosition.transform.translate = position;
	mainPosition.transform.rotate.y = 0.0f;
	mainPosition.transform.scale = { 0.5f, 0.5f, 0.5f };
	objectParts_[0].materialConfig->lightModelType = LightModelType::HalfLambert;
	objectParts_[0].materialConfig->reflectiveStrength = 1.3f;

	/// 持ち物（つるはし）
	// つるはし
	pickaxe_ = std::make_unique<Object>();
	pickaxe_->IntObject(system_);
	pickaxe_->CreateModelData(MH_pickaxe_);
	swingTimer_.InitM(GameConfig::kSwingTime, system_->GetTimeManager());
	pickaxe_->mainPosition.transform.scale = { 1.5f, 1.5f, 1.5f };
	
	dashCD_.InitM(GameConfig::kDashCooldown, system_->GetTimeManager());
	digCD_.InitM(GameConfig::kDigInterval, system_->GetTimeManager());
	stuckTimer_.InitM(GameConfig::kSwingStuckTime, system_->GetTimeManager());


	/// 状態更新関数の登録
	stateUpdateFunc_[(int)PlayerState::kNormal] = [this]()						{ NormalUpdate(); };
	stateUpdateFunc_[(int)PlayerState::kDamage] = [this]()						{ DamageUpdate(); };
	stateUpdateFunc_[(int)PlayerState::kDead]	= [this]()						{ DeathUpdate(); };

	/// 持ち物使用関数の登録
	useFunc_		[(int)BPItemID::None]		= [this](const Vector3& aimPos) {};
	useFunc_		[(int)BPItemID::HandGun]		= [this](const Vector3& aimPos) { Shoot(aimPos); };
	useFunc_		[(int)BPItemID::Pickaxe]	= [this](const Vector3& aimPos) { Dig(aimPos); };

	/// CDタイマーの初期化
	shootCD_.Init0(GameConfig::kShootInterval, system_->GetTimeManager());

	/// ダメージエフェクトタイマーの初期化
	damageEffectTimer_.InitM(GameConfig::kPlayerDamageEffectTime, system_->GetTimeManager());


	/// 近接攻撃関連
	nearAttackChangeTimer_.InitM(GameConfig::kNearAttackChangeTime, system_->GetTimeManager());
	nearAttackEffectTimer_.InitM(GameConfig::kNearAttackEffectTime, system_->GetTimeManager());

	/// 照準
	MH_sight_ = system_->SetModelObj("GAME/resources/Object/targeter/targeter.obj");
	sight_ = std::make_unique<Sight>(system_, this);
	sight_->IntObject(system_);
	sight_->CreateModelData(MH_sight_);
	sight_->mainPosition.transform.scale = { 0.5f, 0.5f, 0.5f };
	sight_->objectParts_[0].materialConfig->textureColor = { 0.8f,0.2f,0.2f,1.0f };

	/// Playerデータ設定
	hp_.Init(GameConfig::kPlayerMaxHP, 0.0f, system_->GetTimeManager());
	hp_.SetDisplaySpeed(0.5f);

	air_.Init(GameConfig::kPlayerMaxAir, 0.0f, system_->GetTimeManager());
	air_.SetRegen(GameConfig::kAirRegenAmount, GameConfig::kAirRegenInterval, GameConfig::kAirRegenDelay);
	air_.SetDisplaySpeed(2.0f);   // 消費がすぐ見えるように HP より速く追いかける

	/// bugCheck
	checkTimer_.Init0(1.0f, system_->GetTimeManager());


	/// 初期装備（仮）
	inventery_.ObtainItem(BPItemID::HandGun);
	inventery_.ObtainItem(BPItemID::Pickaxe);
	inventery_.Equip(BPItemID::HandGun);
}

Player::~Player() = default;

void Player::Update(Camera* camera) {
	totelDeltaTime_ = system_->GetDeltaTime();
	hp_.Update(totelDeltaTime_);
	air_.Update(totelDeltaTime_);

	ApplyDamageRequest();   // 受けた指令 → 状態の切り替え
	StateUpdate();          // 今の状態が動作を呼ぶ
	if (!IsDead()) ToolUpdate();
	CDUpdate();             // CD 更新
	input_ = {};            // 入力指令はここで全部消す

	if (!IsDead()) {
		sight_->SetItem(inventery_.GetEquipped());
		sight_->Update(camera);
	}
}

void Player::Draw() {
	Object::Draw();
	if (!IsDead() && inventery_.GetEquipped() == BPItemID::Pickaxe) pickaxe_->Draw();
	if (!IsDead()) sight_->Draw();
#ifdef USE_IMGUI
	ImGui();
#endif
}


AABB& Player::GetAABB() {

	const Vector3& s = mainPosition.transform.scale;
	float halfWidth = GameConfig::kPlayerWidth * GameConfig::kPlayerHitScale * 0.5f;
	float halfHeight = GameConfig::kPlayerHeight * GameConfig::kPlayerHitScale * 0.5f;
	float halfDepth = GameConfig::kPlayerWidth * GameConfig::kPlayerHitScale * 0.5f;

	Vector3 center = mainPosition.transform.translate;

	hitBox_.min = center - Vector3(halfWidth, halfHeight, halfDepth);
	hitBox_.max = center + Vector3(halfWidth, halfHeight, halfDepth);

	return hitBox_;
}

void Player::SetCollisionResult(const CollisionResult& result) {

	CollisionMapInfo collisionMapInfo;
	collisionMapInfo.ceilingHit = result.ceilingHit;
	collisionMapInfo.floorHit = result.landed;
	collisionMapInfo.wallHit = result.xIsMainAxis;
	collisionMapInfo.moveVector = result.correction;

	MovePlayerByResult(collisionMapInfo);
	OnGroundChanger(collisionMapInfo);
}

void Player::StopSwingAt(size_t index, bool bounce) {
	if (index >= swingHitAngles_.size()) return;

	stuckAngle_ = swingHitAngles_[index];
	stuckSide_ = (std::cos(swingAimAngle_) >= 0.0f) ? 1.0f : -1.0f;   // ToolUpdate の side と同じ決め方
	stuckBounce_ = bounce ? GameConfig::kSwingBounceAngle : 0.0f;
	isSwingStuck_ = true;
	/// 弾かれた時は長め（戻る動き）、止まっただけなら短く
	stuckTimer_.Init0(bounce ? GameConfig::kSwingBounceTime : GameConfig::kSwingStuckTime, system_->GetTimeManager());
	swingTimer_.InitM(GameConfig::kSwingTime, system_->GetTimeManager());   // 振りは終わり

	/// 止まった所より先の判定は無し
	swingHitBoxes_.resize(index + 1);
	swingHitAngles_.resize(index + 1);
}

void Player::GetDamage(float damage, const Vector3& attackerPos) {
	if (damageRequest_.has) return;
	damageRequest_ = { true, damage, attackerPos };
}

Vector3 Player::GetAimPosition() const {
	return sight_->GetMouseOnPlane();
}

bool Player::PopRecoil(Vector3& dir) {
	if (!hasRecoil_) return false;
	dir = recoilDir_;
	hasRecoil_ = false;
	return true;
}

void Player::Shoot(const Vector3& mousePos) {

	/// 出来ない条件に該当したら終了
	// 弾のリストがセットされてない
	if (bulletList_ == nullptr)return;
	// 射撃CD中
	if (shootCD_.parameter_ != shootCD_.maxTime_)return;
	// 気が足りなければ撃てない
	if (!air_.TryConsume(GameConfig::kAirCostHandGunShoot)) return;

	/// 弾の生成：銃口から（無ければ体の中心）。向きは体 → 照準（銃の向きと同じ）
	Vector3 spawnPos = mainPosition.transform.translate;
	Vector3 muzzle{};
	if (sight_->GetMuzzlePosition(muzzle)) {
		spawnPos = muzzle;
		spawnPos.z = mainPosition.transform.translate.z;   // 奥行きは体に合わせる（敵・ブロックとの判定のため）
	}
	Vector3 shootDirection = mousePos - mainPosition.transform.translate;
	Bullet* newBullet = new Bullet(system_, spawnPos, Normalize(shootDirection));
	bulletList_->emplace_back(newBullet);
	shootCD_.Reset0();
	/// 反動のイベントを残す
	recoilDir_ = Normalize(shootDirection);
	hasRecoil_ = true;

	/// 音再生
	system_->SoundPlaySE(SH_SHOOT_);
}

OBB Player::MakePickaxeOBB(const Vector3& origin, float angle) const {
	const Vector3& s = pickaxe_->mainPosition.transform.scale;
	const Vector3& m = GameConfig::kPickaxeModelHalfSize;
	const Vector3 half = { m.x * s.x, m.y * s.y, GameConfig::kSwingHitHalfDepth };

	/// 奥行きは体に合わせる（つるはしは体の後ろ z+0.3 にあるので、そのままだと敵とずれる）
	const Vector3 center = { origin.x, origin.y, mainPosition.transform.translate.z };
	OBB obb = MakeOBB(center, { 0.0f, 0.0f, GameConfig::kPickaxeModelAngle - angle }, half);

	/// 原点と判定の中心がずれているモデル用（モデルの軸方向にずらす）
	const Vector3& o = GameConfig::kPickaxeHitCenterOffset;
	obb.center += obb.orientations[0] * (o.x * s.x) + obb.orientations[1] * (o.y * s.y);
	return obb;
}

bool Player::ConsumeDigRequest(Vector3& outPos) {
	if (!hasDigRequest_) return false;
	hasDigRequest_ = false;
	outPos = digRequestPos_;
	return true;
}

void Player::Dig(const Vector3& aimPos) {
	if (!digCD_.GetIsMax()) return;                     // CD 中
	digCD_.Reset0();
	StartSwing(aimPos);                                 // 振るのは距離に関係なく
}

/// 手持ちものの位置・振り
void Player::StartSwing(const Vector3& aimPos) {
	const Vector3& p = mainPosition.transform.translate;
	swingAimAngle_ = std::atan2(aimPos.y - p.y, aimPos.x - p.x);
	swingTimer_.Reset0();
	hasPrevSwingAngle_ = false;   // 前の振りとつながないように
	swingDigDone_ = false;   // 新しい振り → また掘れる
}

void Player::ToolUpdate() {

	swingHitBoxes_.clear();
	swingHitAngles_.clear();
	if (inventery_.GetEquipped() != BPItemID::Pickaxe) return;

	auto SetToolRotate = [this](float side, float angle) {
		side;   // 左右対称のモデルなので鏡像はいらない
		auto& r = pickaxe_->mainPosition.transform.rotate;
		r.y = 0.0f;
		r.z = GameConfig::kPickaxeModelAngle - angle;   // エンジンの Z 回転は画面上で時計回り → 符号を反転
	};

	const Vector3& p = mainPosition.transform.translate;

	/// 振っている間は振り始めの方向、それ以外は今の狙い
	float aimAngle = swingAimAngle_;
	if (swingTimer_.GetIsMax()) {
		Vector3 aim = GetAimPosition();
		aimAngle = std::atan2(aim.y - p.y, aim.x - p.x);
	}
	/// 左を狙っている時は回る向きを逆に（上から下へ振るように）
	const float side = (std::cos(aimAngle) >= 0.0f) ? 1.0f : -1.0f;

	/// 構え → 振り切り（t^2：最後に勢いよく）
	float offset = GameConfig::kSwingStartAngle;
	if (!swingTimer_.GetIsMax()) {
		swingTimer_.ToMix();
		float t = std::clamp(swingTimer_.parameter_ / swingTimer_.maxTime_, 0.0f, 1.0f);
		offset = GameConfig::kSwingStartAngle + (GameConfig::kSwingEndAngle - GameConfig::kSwingStartAngle) * (t * t);
	}
	const float angle = aimAngle + side * offset;
	auto& tr = pickaxe_->mainPosition.transform;

	/// ブロックに止められた：その場で固まる / 弾かれて少し戻る → 待機へ
	if (isSwingStuck_) {
		stuckTimer_.ToMix();
		if (stuckTimer_.GetIsMax()) {
			isSwingStuck_ = false;
		} else {
			/// 戻り：最初に速く、だんだん止まる（ease-out）。振りと逆向き（+side）に戻す
			const float t = std::clamp(stuckTimer_.parameter_ / stuckTimer_.maxTime_, 0.0f, 1.0f);
			const float back = stuckBounce_ * (1.0f - (1.0f - t) * (1.0f - t));
			const float a = stuckAngle_ + stuckSide_ * back;

			const float s = stuckSide_;
			const Vector3 hand = p + Vector3{ GameConfig::kToolHandOffset.x * s, GameConfig::kToolHandOffset.y, GameConfig::kToolHandOffset.z };
			tr.translate = hand + Vector3{ std::cos(a), std::sin(a), 0.0f } * GameConfig::kToolGripLength;
			SetToolRotate(s, a);
			return;
		}
	}

	if (swingTimer_.GetIsMax()) {
		/// 待機：向いている側の奥の手で持つ（向きは固定）
		const float idleAngle = (side > 0.0f) ? GameConfig::kToolIdleAngle : std::numbers::pi_v<float> -GameConfig::kToolIdleAngle;
		const Vector3 hand = p + Vector3{ GameConfig::kToolIdleOffset.x * side, GameConfig::kToolIdleOffset.y, GameConfig::kToolIdleOffset.z };
		tr.translate = hand + Vector3{ std::cos(idleAngle), std::sin(idleAngle), 0.0f } * GameConfig::kToolGripLength;
		SetToolRotate(side, idleAngle);
	} else {
		/// 振っている間は攻撃方向を向く（MoveUpdata の旋回を上書き）
		mainPosition.transform.rotate.y = (side > 0.0f)
			? std::numbers::pi_v<float> *0.5f     // 右（kRight と同じ）
			: -std::numbers::pi_v<float> *0.5f;   // 左
		turnFirstRotationY_ = mainPosition.transform.rotate.y;
		turnTimer_ = GameConfig::kTimeTurn;
		/// 振り：手を支点に回す
		const Vector3 hand = p + Vector3{ GameConfig::kToolHandOffset.x * side, GameConfig::kToolHandOffset.y, GameConfig::kToolHandOffset.z };
		tr.translate = hand + Vector3{ std::cos(angle), std::sin(angle), 0.0f } * GameConfig::kToolGripLength;
		SetToolRotate(side, angle);

		/// 振りの軌跡：前フレームの角度から今の角度まで、弧に沿って丸を並べる
		const float radius = GameConfig::kToolGripLength + GameConfig::kToolHeadLength;
		const float from = hasPrevSwingAngle_ ? prevSwingAngle_ : angle;
		const float arc = std::abs(angle - from) * radius;    // 今フレームで頭が動いた弧の長さ
		const int count = std::max(1, static_cast<int>(std::ceil(arc / GameConfig::kSwingTrailSpacing)));

		for (int i = 1; i <= count; ++i) {
			const float a = from + (angle - from) * static_cast<float>(i) / static_cast<float>(count);
			const Vector3 dirA = { std::cos(a), std::sin(a), 0.0f };
			EffectController::Play(GameFx::SwingTrail, hand + dirA * radius);

			/// 当たり判定：モデルの原点（tr.translate と同じ式）
			swingHitBoxes_.push_back(MakePickaxeOBB(hand + dirA * GameConfig::kToolGripLength, a));
			swingHitAngles_.push_back(a);
		}
		prevSwingAngle_ = angle;
		hasPrevSwingAngle_ = true;

	}
}

Vector3 Player::CornerPosition(const Vector3& center, Corner4 corner) {
	float halfWidth = GameConfig::kPlayerWidth / 2.0f;
	float halfHeight = GameConfig::kPlayerHeight / 2.0f;
	Vector3 offsetTable[(int)Corner4::kNumCorner] = {
		{ +halfWidth, -halfHeight, 0 }, // kRightBottom
		{ -halfWidth, -halfHeight, 0 }, // kLeftBottom
		{ +halfWidth, +halfHeight, 0 }, // kRightTop
		{ -halfWidth, +halfHeight, 0 }, // kLeftTop
	};

	Vector3 result;
	result.x = center.x + offsetTable[static_cast<uint32_t>(corner)].x;
	result.y = center.y + offsetTable[static_cast<uint32_t>(corner)].y;
	result.z = center.z + offsetTable[static_cast<uint32_t>(corner)].z;

	return result;
}

void Player::MoveUpdata() {
	/// 移動
	
	/// dash などで上限を超えている間は、通常の加速・減衰・上限をかけない
	const bool overSpeed = std::abs(velocity_.x) > GameConfig::kLimitRunSpeed;

	/// 上限を超えた分だけ、ゆっくり減らす（上限まで戻ったら通常に戻る）
	auto overSpeedDecay = [&]() {
		const float limit = GameConfig::kLimitRunSpeed;
		const float sign = (velocity_.x > 0.0f) ? 1.0f : -1.0f;
		float excess = (std::abs(velocity_.x) - limit) * std::exp(-GameConfig::kDashAttenuation * totelDeltaTime_);
		if (excess < 0.05f) excess = 0.0f;              // 指数はゼロにならないので、小さくなったら打ち切る
		velocity_.x = sign * (limit + excess);
		};

	// 左右移動捜索
	if (input_.left || input_.right) {

		Vector3 acceleration{};

		// 方向が変わったら、旋回タイマーをリセットする
		if (input_.right && !input_.left) {

			if (lrDirection_ != LRDirection::kRight) {
				lrDirection_ = LRDirection::kRight;
				turnFirstRotationY_ = mainPosition.transform.rotate.y;
				turnTimer_ = GameConfig::kTimeTurn;
			}

			acceleration.x = +GameConfig::kAcceleration;
		} else if (input_.left && !input_.right) {

			if (lrDirection_ != LRDirection::kLeft) {
				lrDirection_ = LRDirection::kLeft;
				turnFirstRotationY_ = mainPosition.transform.rotate.y;
				turnTimer_ = GameConfig::kTimeTurn;
			}

			acceleration.x = -GameConfig::kAcceleration;
		}

		// 計算しだした加速度を速度に加える
		velocity_.x += acceleration.x * totelDeltaTime_;

		// 入力がない場合速度を減衰をかける
		if (!input_.right && !input_.left) {
			velocity_.x *= std::exp(-GameConfig::kAttenuation * totelDeltaTime_);
			if (std::abs(velocity_.x) < 0.01f) {
				velocity_.x = 0.0f;
			}
		}

		// 速度上限
		velocity_.x = std::clamp(velocity_.x, -GameConfig::kLimitRunSpeed, GameConfig::kLimitRunSpeed);


	} else {
		// 非入力時は移動減衰をかける
		velocity_.x *= std::exp(-GameConfig::kAttenuation * totelDeltaTime_);
		if (velocity_.x < 0.01f && velocity_.x > -0.01f) {
			velocity_.x = 0.0f;
		}
		if (lrDirection_ != LRDirection::None) {
			lrDirection_ = LRDirection::None;
			turnFirstRotationY_ = mainPosition.transform.rotate.y;
			turnTimer_ = GameConfig::kTimeTurn;
		}
	}

	// 回転制御
	if (turnTimer_ > 0.0f) {
		turnTimer_ -= totelDeltaTime_;
		turnTimer_ = std::max(turnTimer_, 0.0f);

		float destinationRotationYTable[] = {
			std::numbers::pi_v<float> / 2.0f,                              // 右
			-std::numbers::pi_v<float> / 2.0f,                             // 左
			0.0f // なし
		};
		// 状態に応じた角度を取得する
		float destinationRotationY = destinationRotationYTable[static_cast<uint32_t>(lrDirection_)];
		float ratio = turnTimer_ / GameConfig::kTimeTurn; // 1 -> 0
		// 自キャラの角度を設定する（線形補間）
		mainPosition.transform.rotate.y = turnFirstRotationY_ * ratio + destinationRotationY * (1.0f - ratio);
	}

	if (onGround_ && input_.jump) {
		velocity_.y += GameConfig::kJumpAcceleration;
		system_->SoundPlaySE(SH_JUMP_);
	}
	DashUpdata();
	velocity_.y = GravityCalc(velocity_.y, GameConfig::gravity, GameConfig::limitFallSpeed, totelDeltaTime_);
}

void Player::DashUpdata() {
	/// ---- 追加速度の減衰 ----
	dashVelocity_ = dashVelocity_ * std::exp(-GameConfig::kDashAttenuation * totelDeltaTime_);
	if (std::abs(dashVelocity_.x) < 0.01f) dashVelocity_.x = 0.0f;   // 指数は 0 にならないので打ち切る
	if (std::abs(dashVelocity_.y) < 0.01f) dashVelocity_.y = 0.0f;

	/// ---- 噴射の蒸気（dash の速度が残っている間ずっと）----
	float movement = Length(dashVelocity_);
	if(movement > GameConfig::kDashImpulse * 0.5f ){
		Transform fx{};
		fx.translate = GetPosition();
		fx.rotate.z = std::atan2(dashVelocity_.y, dashVelocity_.x) - std::numbers::pi_v<float> / 2.0f;
		EffectController::Play(GameFx::DashSteam, fx);
	}

	/// ---- 発動 ----
	if (!input_.dash) return;
	if (!dashCD_.GetIsMax()) return;

	/// マウス方向
	Vector3 to = GetAimPosition() - GetPosition();
	to.z = 0.0f;
	const float len = std::sqrt(to.x * to.x + to.y * to.y);
	if (len < 0.001f) return;

	if (!air_.TryConsume(GameConfig::kAirCostDash)) return;   // 気が足りなければ出ない

	dashVelocity_ = { 
		to.x / len * GameConfig::kDashImpulse,
		to.y / len * GameConfig::kDashImpulse,
		0.0f };

	dashCD_.Reset0();


	/// 上向きの dash で落下速度に打ち消されないように
	if (dashVelocity_.y > 0.0f) velocity_.y = std::max(velocity_.y, 0.0f);
}

void Player::OnGroundChanger(const CollisionMapInfo& info) {
	if (info.wallHit) { velocity_.x = 0.0f; dashVelocity_.x = 0.0f; }
	if (info.ceilingHit) { velocity_.y = 0.0f; dashVelocity_.y = 0.0f; }

	if (info.floorHit) {
		if (!onGround_) velocity_.x *= (1.0f - GameConfig::kAttenuationLanding);   // 着地した瞬間
		if (dashVelocity_.y < 0.0f) dashVelocity_.y = 0.0f;   // 下向き dash で着地
		velocity_.y = 0.0f;
		onGround_ = true;
	} else {
		onGround_ = false;
	}
}

void Player::MovePlayerByResult(const CollisionMapInfo& info) {
	mainPosition.transform.translate += info.moveVector;
}

void Player::BitMapBugCheck() {
	checkTimer_.ToMix();
	if (!checkTimer_.GetIsMax()) {
		return;
	}
	checkTimer_.Reset0();
}

void Player::CDUpdate() {

	if (shootCD_.parameter_ != shootCD_.maxTime_) shootCD_.ToMix();
	if (!digCD_.GetIsMax()) digCD_.ToMix();
	if (!dashCD_.GetIsMax()) dashCD_.ToMix();

}

void Player::NearAttackUpdate() {

	/// 近接攻撃触発
	//if (system_->GetTriggerOn(DIK_SPACE)) {
	//	if (!isNearAttack_) {
	//		nearAttackChangeTimer_.Reset0();
	//		isNearAttack_ = true;
	//
	//	}
	//}
	///<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<< 未完成
}

void Player::StateUpdate() {

	/// 状態ごとの更新
	stateUpdateFunc_[(int) playerState_]();

}

void Player::NormalUpdate() {
	MoveUpdata();
	UseUpdate();
}

void Player::DamageUpdate() {
	NormalUpdate();
	DamageAndEffectPart();
}


void Player::StartDeath(const Vector3& attackerPos) {
	playerState_ = PlayerState::kDead;     // 射撃も自動で不可になる

	/// 攻撃者の方を向く（kRight = +π/2 と同じ）
	const float faceSign = (attackerPos.x >= mainPosition.transform.translate.x) ? 1.0f : -1.0f;
	mainPosition.transform.rotate.y = faceSign * std::numbers::pi_v<float> *0.5f;
	turnTimer_ = 0.0f;

	/// 後ろへ吹っ飛ぶ
	velocity_.x = -faceSign * GameConfig::kDeathKnockbackX;
	velocity_.y = GameConfig::kDeathKnockbackY;
	onGround_ = false;

	deathPhase_ = DeathPhase::kFall;
	deathTimer_.Init0(GameConfig::kDeathFallTime, system_->GetTimeManager());
	SetFaceTexture(TH_playerTexture_damaged_);
}

void Player::DeathUpdate() {
	/// 物理：重力だけ。着地したら滑りを止める
	velocity_.y = GravityCalc(velocity_.y, GameConfig::gravity, GameConfig::limitFallSpeed, totelDeltaTime_);
	if (onGround_) velocity_.x *= std::exp(-GameConfig::kDeathAttenuation * totelDeltaTime_);

	float& rotX = objectParts_[0].transform.rotate.x;

	switch (deathPhase_) {
	case DeathPhase::kFall:
		/// T^r：だんだん速く倒れる
		rotX = GameConfig::kDeathFallAngle * deathTimer_.easyOut(GameConfig::kDeathFallPower);
		deathTimer_.ToMix();

		/// 倒れきった ＆ 着地した瞬間 → バタン
		if (deathTimer_.GetIsMax() && onGround_) {
			rotX = GameConfig::kDeathFallAngle;
			SetFaceTexture(TH_playerTexture_dead_);
			//system_->SoundPlaySE(SH_LOSE_);
			deathPhase_ = DeathPhase::kBounce;
			deathTimer_.Init0(GameConfig::kDeathBounceTime, system_->GetTimeManager());
		}
		break;

	case DeathPhase::kBounce:
		/// 一回だけ少し起き上がって戻る
		rotX = GameConfig::kDeathFallAngle * (1.0f - GameConfig::kDeathBounceRatio * std::sin(std::numbers::pi_v<float> *deathTimer_.linearity()));
		if (deathTimer_.ToMix()) {
			rotX = GameConfig::kDeathFallAngle;
			deathPhase_ = DeathPhase::kLie;
		}
		break;

	case DeathPhase::kLie:
		break;
	}
}

void Player::UseUpdate() {
	if (!input_.use) return;
	useFunc_[(size_t)inventery_.GetEquipped()](input_.aimPos);
}

void Player::SetFaceTexture(int handle) {
	auto& mc = objectParts_[0].materialConfig;
	mc->useModelTexture = false;
	mc->enableLighting = true;
	mc->textureHandle = handle;
}

void Player::ApplyDamageRequest() {
	if (!damageRequest_.has) return;
	const DamageRequest req = damageRequest_;
	damageRequest_ = {};

	if (playerState_ == PlayerState::kDead || disableDamage_) return;   // 状態が受け付けない
	hp_.Damage(req.amount);
	system_->SoundPlaySE(SH_DAMAGE_);

	if (hp_.IsDead()) {
		StartDeath(req.from);
		return;
	}
	system_->SoundPlaySE(SH_DAMAGE_);

	disableDamage_ = true;
	damageEffectTimer_.Reset0();
	playerState_ = PlayerState::kDamage;
}

void Player::DamageAndEffectPart() {
	if (damageEffectTimer_.GetIsMax()) {
		playerState_ = PlayerState::kNormal;
		return;
	}

	damageEffectTimer_.ToMix();

	const float kFlashPeriod = 0.2f; // seconds
	float t = std::fmod(damageEffectTimer_.parameter_, kFlashPeriod);
	bool flashOn = (t < kFlashPeriod * 0.5f);

	if (flashOn) {
		objectParts_[0].materialConfig->useModelTexture = false;
		objectParts_[0].materialConfig->enableLighting = false;
		objectParts_[0].materialConfig->textureHandle = TH_White5x5_;
	} else {
		objectParts_[0].materialConfig->useModelTexture = true;
		objectParts_[0].materialConfig->enableLighting = true;
		objectParts_[0].materialConfig->textureHandle = TH_playerTexture_;
	}

	if (damageEffectTimer_.parameter_ == damageEffectTimer_.maxTime_) {
		disableDamage_ = false;
		objectParts_[0].materialConfig->useModelTexture = true;
		objectParts_[0].materialConfig->enableLighting = true;
		objectParts_[0].materialConfig->textureHandle = TH_playerTexture_;
	}
}

#ifdef USE_IMGUI
void Player::ImGui() {
	
	//ImGui::Begin("Packaxe");
	//ImGui::SliderFloat2("pos",&GameConfig::kToolIdleOffset.x,-1.0f,1.0f);
	//ImGui::SliderFloat("rotate",&GameConfig::ToolIdleAngle,-5.0f,5.0f);
	//ImGui::End();

}
#endif