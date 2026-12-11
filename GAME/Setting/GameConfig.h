#pragma once

/// ゲーム全体の設定値（データだけ。処理は持たない）
/// static inline なので .cpp に定義は要らない。ImGui からも直接いじれる
class GameConfig {
public:
	GameConfig() = delete;   // インスタンスは作らない

	/// ================================================================ ///
	/// =                           物理                                = ///
	/// ================================================================ ///
	static inline float gravity = 10.0f;          // 落下加速度
	static inline float limitFallSpeed = 10.0f;   // 最大落下速度


	/// ================================================================ ///
	/// =                           プレイヤー                           = ///
	/// ================================================================ ///
	
	/// ================== プレイヤースディータス関連
	/// HP設定
	static inline const float kPlayerMaxHP = 10.0f;
	static inline const float kPlayerMaxMP = 100.0f;   // ダメージを受けた時のエフェクト時間

	static inline const float kPlayerLowHP = 0.3f;   // HPがこの割合以下になると赤くなる（0～1）

	/// ================== 速度関連
	static inline const float kAcceleration = 10.0f;				// 移動速度
	static inline const float kAttenuation = 12.0f;					// 移動減衰
	static inline const float kTimeTurn = 0.15f;					// 回転速度
	static inline const float kLimitRunSpeed = 3.0f;				// 移動限界速度
	static inline const float kJumpAcceleration = 7.0f;				// ジャンプ初速
	static inline const float kAttenuationLanding = 0.00000001f;	// 着地時の速度減衰率

	/// ================== Dash（マウス方向に一瞬で速度を足す）
	static inline const float kDashImpulse = 10.0f;     // 足す速度の大きさ
	static inline const float kDashCooldown = 0.5f;     // 次に dash できるまで
	static inline const float kAirCostDash = 30.0f;     // 気の消費
	static inline const float kDashAttenuation = 4.0f;   // 上限を超えた分の減衰（小さいほど長く滑る）

	/// ================== キャラクターの当たり判定サイズ
	static inline const float kPlayerWidth = 1.0f;
	static inline const float kPlayerHeight = 1.0f;
	static inline const float kPlayerHitScale = 0.9f;
	/// 被ダメージエフェクト
	static inline const float kPlayerDamageEffectTime = 1.0f;

	/// ================== 武器関連
	/// 手持ちの銃（見た目）
	static inline const float kGunScale = 0.5f;          // モデルの大きさ
	static inline const float kGunHoldDistance = 0.8f;   // 照準の三角と同じくらいの距離（三角は 0.93～1.18)
	static inline const float kGunHoldZ = -0.2f;         // 手前に出す（プレイヤーに埋まらないように）

	/// 拳銃関連
	static inline const float kHeadGunPower = 1.0f;		// 拳銃の攻撃力
	static inline const float kAirCostHandGunShoot = 33.0f;

	/// 掘り関連
	static inline const float kDigPower = 2.0f;			// つるはしの攻撃力

	/// 射撃が地面に撃つ時の石エフェクト
	static inline const float kRicochetBounce = 0.3f;   // 跳弾：面から外へ跳ねる強さ（0 = 面に沿って滑る、1 = 鏡のように反射）

	/// ================== CD
	/// 射撃間隔
	static inline const float kShootInterval = 1.0f / 2.0f;
	/// 掘削関連
	static inline const float kDigReach = 2.0f;       // 何マス先まで掘れるか
	static inline const float kDigInterval = 1.0f / 2.0f;   // 掘る間隔（秒）
	/// 近接攻撃判定ボックスサイズ
	static inline const float kNearAttackBoxWidth = 1.5f;
	static inline const float kNearAttackBoxHeight = 1.2f;
	/// 近接攻撃モーション時間
	static inline const float kNearAttackChangeTime = 0.2f;
	static inline const float kNearAttackEffectTime = 0.5f;
	/// 振り（つるはし）d
	static inline const float kSwingTime = 0.2f;          // 振り下ろしの時間
	static inline const float kSwingStartAngle = 1.6f;    // 構え：狙い方向から何ラジアン上
	static inline const float kSwingEndAngle = -0.6f;     // 振り切り：狙い方向から何ラジアン下
	static inline const float kSwingStuckTime = 0.12f;   // ブロックに止められた時、その場で固まる時間
	static inline const float kToolHoldDistance = 0.5f;   // 体の中心から手持ちものまで
	static inline const float kPickaxeModelAngle = 1.5708f;  // モデルの向きの補正（見て調整）
	static inline const float kSwingBounceTime = 0.5f;     // 硬いブロックに弾かれて戻る時間
	static inline const float kSwingBounceAngle = 0.436f;  // 弾かれて戻る角度（約 25°）

	/// 気設定（無限に回復し続ける。使うと少しの間止まる）
	static inline const float kPlayerMaxAir = 100.0f;
	static inline const float kAirRegenAmountPerSecond = 50.0f;   // 毎秒の回復量
	static inline const float kAirRegenInterval = 0.01f;   // 何秒ごとに回復（= 毎秒 50）
	static inline const float kAirRegenAmount = kAirRegenAmountPerSecond * kAirRegenInterval;     // 1 回の回復量
	static inline const float kAirRegenDelay = 1.0f;      // 使ってから回復が止まる時間

	/// ================== カメラ設定
	/// 撃った時にカメラが押される距離
	static inline const float kRecoilCameraPower = 0.30f;   

	/// Driller の着地・掘削の揺れ
	static inline const float kDrillerShakePower = 0.3f;   // 目の前で揺れる強さ
	static inline const float kDrillerShakeRange = 15.0f;  // この距離以上離れると揺れない
	static inline const float kDrillerShakeTime = 0.25f;   // 揺れる時間

	/// ================== 死亡演出関連
	static inline const float kDeathKnockbackX = 3.0f;        // 後ろへの吹っ飛び
	static inline const float kDeathKnockbackY = 2.5f;        // 浮き上がり
	static inline const float kDeathFallTime = 0.45f;         // 倒れきるまで
	static inline const float kDeathFallPower = 3.0f;         // 大きいほど最後に一気に「バタン」
	static inline const float kDeathFallAngle = 1.5707963f;  // 後ろ倒れ（逆なら符号反転）
	static inline const float kDeathBounceTime = 0.2f;        // 着地の跳ね返り
	static inline const float kDeathBounceRatio = 0.15f;      // 跳ね返りで起き上がる割合
	static inline const float kDeathAttenuation = 6.0f;       // 着地後の滑り減衰


	/// 手持ちもの（x は向いている側をプラスとする）
	static inline const Vector3 kToolIdleOffset = { -0.2f, -0.337f, 0.3f };   // 待機：向いている側の奥の手
	static inline const float   kToolIdleAngle = 0.345f;                       // 待機時の傾き（ラジアン）
	static inline const Vector3 kToolHandOffset = { 0.15f, 0.05f, 0.3f };   // 振り：手の位置（z- = 手前）
	static inline const float   kToolGripLength = 0.7f;                     // 手 → モデル中心（柄の長さ）
	static inline const float   kToolHeadLength = 0.37f;
	static inline const float   kSwingTrailSpacing = 0.05f;

	/// 振りの攻撃（判定 = つるはし全体）
	static inline const Vector3 kPickaxeModelHalfSize = { 0.25f, 0.307f, 0.0f };   // モデルの半分の大きさ（scale 1 の時）
	static inline const Vector3 kPickaxeHitCenterOffset = { 0.0f, 0.0f, 0.0f };    // モデル原点 → 判定の中心（モデル座標）
	static inline const float   kSwingHitHalfDepth = 1.0f;                         // 奥行き（2D なので大きめ）
	static inline const float   kSwingHitStep = 0.2f;							   // 補間する時の箱の間隔（中心どうしの距離）


	/// ================================================================ ///
	/// =							    敵                              = ///
	/// ================================================================ ///

	/// 移動速度
	static inline const float kEnemyAcceleration = 1.0f;

	/// 回転速度
	static inline const float kEnemyTurnTime = 0.15f;

	/// 敵被ダメージエフェクト
	static inline const float kEnemyDamageEffectTime = 0.1f;

	/// アニメーション速度
	static inline const float kEnemyAnimationTime = 1.0f;
	static inline const float kEnemyAnimationSmallSize = 0.7f;
	static inline const float kEnemyAnimationBigSize = 1.0f;

	/// 被ダメージ後の無敵時間（振りの時間 kSwingTime より長く）
	static inline const float kEnemyInvincibleTime = 0.3f;


	/// ================================================================ ///
	/// =						  ブロック関連                            = ///
	/// ================================================================ ///
};