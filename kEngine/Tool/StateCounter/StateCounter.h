#pragma once
#include "Tool/TimeManager/TimeManager.h"

/// HP の管理（プレイヤー・敵・ブロック共通）
///  - ダメージ = max(1, 攻撃 - 防御)（防御が高くても最低 1 は減る）
///  - maxHp がマイナス = 不死（壊れない）
///  - 無敵時間：受けた後しばらく受けない
///  - 紅血：受けた直後は元の値のまま → 少し待ってから hp まで縮む（HP バーの演出用）
class StateCounter {
public:
	void Init(float maxHp, float defense, TimeManager* timeManager,
		float invincibleTime = 0.0f, float redDelay = 0.5f, float redDrainSpeed = 2.0f);

	/// ダメージ（表示は少しずつ減る）。実際に減った量を返す（0 = 受けなかった）
	float Damage(float attack);
	/// ダメージ（表示も一瞬で減る）
	float SuddenDamage(float attack);
	/// 回復（表示は少しずつ増える）
	void Heal(float amount);
	/// 回復（表示も一瞬で増える）
	void SuddenHeal(float amount);
	/// 毎フレーム（タイマーと紅血）
	void Update(float deltaTime);

	/// ============ 消費・自動回復（気など）============ ///
	/// 消費：足りなければ何もしない → false（防御・無敵・最低 1 は関係ない）
	bool TryConsume(float amount);
	/// 足りるか
	bool CanConsume(float amount) const { return IsImmortal() || state_ >= amount; }
	/// 自動回復
	///  amountPerRound：1 回の回復量
	///  roundInterval ：何秒ごとに回復するか（0 以下 = 毎フレーム連続で、amountPerRound を「1 秒の量」として扱う）
	///  delay         ：使って / 受けてから回復が始まるまでの時間
	///  amountPerRound = 0 → 回復しない
	void SetRegen(float amountPerRound, float roundInterval, float delay);

	/// ============ データやり取り ============ ///
	float GetState() const { return state_; }
	float GetMaxState() const { return maxState_; }
	float GetDefense() const { return defense_; }
	float GetDisplayRatio() const { return (maxState_ > 0.0f) ? displayState_ / maxState_ : 1.0f; }   // 表示用 0～1
	float GetRatio() const { return (maxState_ > 0.0f) ? state_ / maxState_ : 1.0f; }       // 0～1
	float GetRedRatio() const { return (maxState_ > 0.0f) ? redState_ / maxState_ : 1.0f; } // 紅血の位置 0～1
	bool IsDead() const { return !IsImmortal() && state_ <= 0.0f; }
	bool IsImmortal() const { return maxState_ < 0.0f; }
	bool IsInvincible() const { return !invincibleTimer_.GetIsMax(); }
	bool IsUsingRedHp() const { return useRedState_; }
	/// 表示が追いかける速さ（maxHP 何倍 / 秒）
	void SetDisplaySpeed(float speed) { displaySpeed_ = speed; }
	/// 紅血を使うか
	void SetUseRedHP(bool enable) { useRedState_ = enable; }
	/// このフレームにダメージを受けたか（Update で戻る）
	bool WasDamaged() const { return wasDamaged_; }

	void SetHP(float hp);
	void SetDefense(float defense) { defense_ = defense; }

private:
	TimeManager* timeManager_ = nullptr;  // 借り

	Timer regenDelayTimer_;      // 回復が始まるまで
	Timer regenRoundTimer_;      // 次の回復まで
	float regenPerRound_ = 0.0f;
	float regenInterval_ = 0.0f;

	float state_ = 1.0f;
	float maxState_ = 1.0f;
	float defense_ = 0.0f;

	float displayState_ = 1.0f;      // 表示用（hp を追いかける）
	float displaySpeed_ = 4.0f;
	bool useRedState_ = false;

	Timer invincibleTimer_;      // 無敵
	Timer redDelayTimer_;        // 紅血が縮み始めるまで
	float redState_ = 1.0f;         // 紅血（遅れて追いかける hp）
	float redDrainSpeed_ = 2.0f; // 紅血の縮む速さ（maxHp 何倍 / 秒）

	bool wasDamaged_ = false;


private:
	/// 実際に hp を変える（表示は触らない）
	float ApplyDamage(float attack);
	void ApplyHeal(float amount);
};