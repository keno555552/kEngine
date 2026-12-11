#pragma once
#include "Object/Object.h"
#include <vector>
#include <functional>
#include "Vector3.h"
#include "kEngine.h"
#include "BaseScene.h"
#include "Data/Geometry/Corner/Corner.h"
#include "Math/Geometry/Collision/crashDecision.h"
#include "Data/Game/MapChip/CollisionResult.h"
#include "GAME/Object/Backpack/Backpack.h"
#include "Math/Kinematics/Gravity.h"
#include "GAME/Setting/GameConfig.h"
#include "GAME/EffectController/EffectController.h"
#include "Tool/StateCounter/StateCounter.h"

class Bullet;
class Sight;
class Player :public Object
{
public:
	/// コンストラクタ
	Player(kEngine* system, const Vector3& position = Vector3{ 0,0,0 });
	~Player();

	/// 基本関数
	void Update(Camera* camera) override;
	void Draw() override;

	/// ========== 外部からの指令（受け取るだけ。実行は Update の中） ========== ///
	/// ムーブメント
	void MoveLeft() { input_.left = true; }
	void MoveRight() { input_.right = true; }
	void MoveJump() { input_.jump = true; }
	void PushDown() { input_.down = true; }

	/// 動きストッパー
	void StopLeft() { input_.left = false; }
	void StopRight() { input_.right = false; }
	void StopJump() { input_.jump = false; }
	void StopDown() { input_.down = false; }

	/// 掘る関連
	void StopSwingAt(size_t index, bool bounce = false);
	void StopSwingDig() { swingDigDone_ = true; }
	bool CanSwingDig() const { return !swingDigDone_; }

	/// 手持ちもの使用
	void RequestUse(const Vector3& aimPos) { input_.use = true; input_.aimPos = aimPos; }
	void RequestUse() { RequestUse(GetAimPosition()); }

	void RequestDash() { input_.dash = true; }

	/// HP操作
	void GetDamage(float damage, const Vector3& attackerPos);
	void GetHeal(float heal) { hp_.Heal(heal); }

	/// ================ 当たり判定（CollisionManager） ================= ///
	AABB& GetAABB();
	/// 今フレームの振りの当たり判定（つるはし全体・補間済み）。振っていなければ空
	const std::vector<OBB>& GetSwingHitBoxes() const { return swingHitBoxes_; }
	void SetCollisionResult(const CollisionResult& result);

	/// ======================= 位置・移動関連 ========================== ///
	/// 位置・移動関連
	Vector3 GetVelocity() { return velocity_ + dashVelocity_; }
	Vector3 GetPosition() { return mainPosition.transform.translate; }
	void SetVelocity(const Vector3& velocity) { velocity_ = velocity; }
	void SetPosition(const Vector3& position) { mainPosition.transform.translate = position; }

	/// ========================= 情報交流 ============================= ///
	/// 掘るリクエストを受け取る（あれば true、Scene が Break する）
	bool ConsumeDigRequest(Vector3& outPos);
	/// 狙いところ
	Vector3 GetAimPosition() const;
	/// HP管理
	int GetHP() const { return static_cast<int>(hp_.GetState()); }
	void SetHP(int hp) { hp_.SetHP(static_cast<float>(hp)); }
	const StateCounter& GetHPCounter() const { return hp_; }   // UI 用（比例・表示値）
	/// Air管理
	float GetAir() const { return air_.GetState(); }
	void SetAir(float air) { air_.SetHP(static_cast<float>(air)); }
	const StateCounter& GetAirCounter() const { return air_; }   // UI 用（比例・表示値）


	/// 手持ちもの関連
	BPItem& GetInventory() { return inventery_; }
	/// 状態管理
	bool IsDisableDamage() const { return disableDamage_; }
	bool IsDead() const { return playerState_ == PlayerState::kDead; }
	bool IsDeathAnimEnd() const { return deathPhase_ == DeathPhase::kLie; }

	/// ===================== Scene との受け渡し ======================== ///
	/// 弾丸管理
	void InputBulletList(std::vector<Bullet*>* bulletList) { bulletList_ = bulletList; };

	/// ========================= 未分類
	void Shoot() { Shoot(GetAimPosition()); }
	bool PopRecoil(Vector3& dir);
	bool IsOnGround() { return onGround_; }
	void SetOnGround(bool onGround) { onGround_ = onGround; }

private:

	/// ================== 状態関連 ================== ///
	/// 方向
	enum class LRDirection { kRight, kLeft, None };

	/// マップとの当たり判定情報
	struct CollisionMapInfo {
		bool ceilingHit = false; // 天井に当の当たり判定
		bool floorHit = false;   // 床に当の当たり判定
		bool wallHit = false;    // 壁に当の当たり判定
		Vector3 moveVector = {}; // 移動量
	};

	/// State
	enum class PlayerState {
		kNormal,
		kDamage,
		kDead,
		numStates
	};

	/// 死亡動画フェイス用
	enum class DeathPhase {
		kNone,
		kFall,
		kBounce,
		kLie
	}deathPhase_ = DeathPhase::kNone;
	Timer deathTimer_;

	/// 入力指令（毎フレーム Update の最後に消す）
	struct Input {
		bool left = false;
		bool right = false;
		bool jump = false;
		bool down = false;
		bool use = false;
		bool dash = false;
		Vector3 aimPos{};
	} input_;

	/// 被弾指令（処理したら消す）
	struct DamageRequest {
		bool has = false;
		float amount = 0.0f;
		Vector3 from{};
	} damageRequest_;

private:
	/// ================== ステートパターン ================== ///
	/// 状態更新の関数配列
	std::array<std::function<void()>, (size_t)PlayerState::numStates> stateUpdateFunc_;
	/// 手持ち使用の関数配列
	std::array<std::function<void(const Vector3&)>, (size_t)BPItemID::kCount> useFunc_;
private:
	/// ================== ハンドル関連 ================== ///
	///モデルハンドル
	int MH_playerModel_{};
	int MH_pickaxe_{};
	int MH_sight_{};

	/// テキスチャハンドル
	int TH_playerTexture_{};
	int TH_playerTexture_damaged_{};
	int TH_playerTexture_dead_{};
	int TH_White5x5_{};

	///サントハンドル
	int SH_JUMP_{};
	int SH_SHOOT_{};
	int SH_DAMAGE_{};
private:

	/// 持ち物関連
	std::unique_ptr<Object> pickaxe_ = nullptr;

	/// 照準
	std::unique_ptr<Sight> sight_;

	/// 弾丸のid
	std::vector<Bullet*>* bulletList_ = nullptr;
private:
	/// ================== プレイヤースディータス ================== ///
	/// HP
	StateCounter hp_;
	/// Air
	StateCounter air_;
	/// Player状態
	PlayerState playerState_ = PlayerState::kNormal;
	/// バックパック
	BPItem inventery_{};

	/// ========== 掘削
	Timer digCD_;
	bool hasDigRequest_ = false;
	Vector3 digRequestPos_{};

	/// ========== 振り
	Timer swingTimer_;
	float swingAimAngle_ = 0.0f;   // 振り始めた時の狙い方向（ラジアン）
	float prevSwingAngle_ = 0.0f;
	bool hasPrevSwingAngle_ = false;
	float stuckSide_ = 1.0f;      // 止まった振りの向き（+1 右 / -1 左）
	float stuckBounce_ = 0.0f;    // 弾かれて戻る角度（0 = 戻らない）

	/// debug用
	Timer checkTimer_;

	/// ================== 移動関連の ================== ///
	/// 移動速度
	Vector3 velocity_{};
	/// 方向/開始時の方向
	LRDirection lrDirection_ = LRDirection::kRight;
	/// 旋回開始時の角度
	float turnFirstRotationY_ = 0.0f;
	/// 旋回タイマー
	float turnTimer_{};
	/// 接地状態フラグ
	bool onGround_ = true;

	/// dash関連
	Timer dashCD_;         // Dash のクールダウン
	Vector3 dashVelocity_{};

	/// ================== 当たり判定関連 ================== ///
	/// プレイヤーの当たり判定
	AABB hitBox_{};

	/// 振りの当たり判定
	std::vector<OBB> swingHitBoxes_;

	/// つるはしの止まるどころ
	std::vector<float> swingHitAngles_;   // swingHitBoxes_ と同じ番号の角度（止める時に使う）
	bool swingDigDone_ = false;			  // この振りの掘りは終わった
	bool isSwingStuck_ = false;           // ブロックに止められて固まっている
	float stuckAngle_ = 0.0f;             // 固まっている角度
	Timer stuckTimer_;

private:
	// 計算用
	float totelDeltaTime_{};
	Timer damageEffectTimer_;
	bool disableDamage_ = false;

	

private:
	/// ================ 攻撃関連 ================ ///
	Timer shootCD_;
	/// 反動のイベント（Scene が取り出してカメラへ）
	bool hasRecoil_ = false;
	Vector3 recoilDir_{};

	/// ========== 動作スウイッチ
	bool isNearAttack_ = false;
	bool isNearAttackEffect_ = false;
	AABB nearAttackBox_{};
	Timer nearAttackChangeTimer_;
	Timer nearAttackEffectTimer_;

private:

	Vector3 CornerPosition(const Vector3& center, Corner4 corner);

	void BitMapBugCheck();
	void CDUpdate();
	void NearAttackUpdate();

	/// 状態の更新
	void StateUpdate();
	/// 状態ことの更新
	void NormalUpdate();
	void DamageUpdate();
	void DeathUpdate();
	void UseUpdate();
	/// ============================== 動作の更新
	/// 移動の更新
	void MoveUpdata();
	void DashUpdata();        // 入力・CD・気を見て、マウス方向に速度を足す

	/// 下処理
	void OnGroundChanger(const CollisionMapInfo& info);
	void MovePlayerByResult(const CollisionMapInfo& info);

	/// 掘り処理
	void Dig(const Vector3& aimPos);
	void Shoot(const Vector3& mousePos);
	/// 攻撃処理
	/// つるはし全体の OBB（origin = モデルの原点、angle = 振りの角度）	
	OBB MakePickaxeOBB(const Vector3& origin, float angle) const;

	/// 手持ちものの位置・振り
	void StartSwing(const Vector3& aimPos);
	void ToolUpdate();

	/// 射撃処理
	void StartDeath(const Vector3& attackerPos);
	void SetFaceTexture(int handle);

	void ApplyDamageRequest();
	void DamageAndEffectPart();

#ifdef USE_IMGUI
	void ImGui();
#endif
};

#pragma region TODO（アイデアメモ）
// - ジャンプ中のブランク時間（コヨーテタイム？）：旧 kBlank = 0.0f
// - 行動キュー：std::vector<std::function<void()>> で入力バッファ？
// - 武器切替：isGun_ → 武器 enum に
// - Pickaxe：MH_pickaxe_ はロード済み、Object 生成まだ
#pragma endregion