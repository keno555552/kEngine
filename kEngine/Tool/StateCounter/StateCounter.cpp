#include "StateCounter.h"
#include <algorithm>

void StateCounter::Init(float maxHp, float defense, TimeManager* timeManager,
	float invincibleTime, float redDelay, float redDrainSpeed) {
	timeManager_ = timeManager;
	maxState_ = maxHp;
	state_ = maxHp;
	displayState_ = maxHp;
	redState_ = maxHp;
	defense_ = defense;
	redDrainSpeed_ = redDrainSpeed;
	invincibleTimer_.InitM(invincibleTime, timeManager);   // 最初は無敵じゃない
	redDelayTimer_.InitM(redDelay, timeManager);
	wasDamaged_ = false;
	useRedState_ = false;
	regenPerRound_ = 0.0f;
	regenDelayTimer_.InitM(0.0f, timeManager);
	regenInterval_ = 0.0f;
	regenRoundTimer_.Init0(0.0f, timeManager);
}

/// =========================== ダメージを作用する =========================== ///

float StateCounter::ApplyDamage(float attack) {
	if (IsImmortal() || IsDead() || IsInvincible()) return 0.0f;

	/// 防御が攻撃以上でも最低 1
	const float damage = std::min(state_, std::max(1.0f, attack - defense_));
	state_ -= damage;

	invincibleTimer_.Reset0();
	redDelayTimer_.Reset0();   // 紅血はしばらく元の位置で待つ
	regenDelayTimer_.Reset0();
	wasDamaged_ = true;
	return damage;
}

void StateCounter::ApplyHeal(float amount) {
	if (IsImmortal()) return;
	state_ = std::min(maxState_, state_ + amount);
}

/// ============================== 一般関数 =============================== ///

float StateCounter::Damage(float attack) {
	return ApplyDamage(attack);                  // 表示は Update で少しずつ
}

float StateCounter::SuddenDamage(float attack) {
	const float damage = ApplyDamage(attack);
	if (damage > 0.0f) displayState_ = state_;         // 表示も即座に
	return damage;
}

void StateCounter::Heal(float amount) {
	ApplyHeal(amount);                           // 表示は Update で少しずつ
}

void StateCounter::SuddenHeal(float amount) {
	ApplyHeal(amount);
	displayState_ = state_;                            // 表示も即座に
	redState_ = std::max(redState_, displayState_);
}

void StateCounter::Update(float deltaTime) {
	wasDamaged_ = false;
	if (!invincibleTimer_.GetIsMax()) invincibleTimer_.ToMix();

	/// 自動回復：使って / 受けてから delay 待つ → roundInterval ごとに amountPerRound 回復
	///  ※ IsDead では止めない（気は 0 になっても回復する）。HP で止めたいなら SetRegen しない
	if (regenPerRound_ > 0.0f && !IsImmortal()) {
		if (!regenDelayTimer_.GetIsMax()) {
			regenDelayTimer_.ToMix();
			regenRoundTimer_.Reset0();                  // 待っている間はラウンドも数えない
		} else if (regenInterval_ <= 0.0f) {
			ApplyHeal(regenPerRound_ * deltaTime);      // 連続回復（1 秒の量として）
		} else {
			regenRoundTimer_.ToMix();
			if (regenRoundTimer_.GetIsMax()) {
				ApplyHeal(regenPerRound_);
				regenRoundTimer_.Reset0();
			}
		}
	}

	/// 表示用 HP：上下どちらにも少しずつ hp を追いかける（Sudden の時はもう同じ値）
	const float step = maxState_ * displaySpeed_ * deltaTime;
	if (displayState_ > state_)      displayState_ = std::max(state_, displayState_ - step);
	else if (displayState_ < state_) displayState_ = std::min(state_, displayState_ + step);

	/// 紅血：使わないなら表示と同じ。使うなら表示より下には行かず、待ってから表示まで縮む
	if (!useRedState_) {
		redState_ = displayState_;
		return;
	}
	redState_ = std::max(redState_, displayState_);
	if (!redDelayTimer_.GetIsMax()) {
		redDelayTimer_.ToMix();
	} else if (redState_ > displayState_) {
		redState_ = std::max(displayState_, redState_ - maxState_ * redDrainSpeed_ * deltaTime);
	}
}

bool StateCounter::TryConsume(float amount) {
	if (IsImmortal()) return true;
	if (state_ < amount) return false;

	state_ -= amount;
	regenDelayTimer_.Reset0();   // 使った直後はしばらく回復しない
	return true;
}

void StateCounter::SetRegen(float amountPerRound, float roundInterval, float delay) {
	regenPerRound_ = amountPerRound;
	regenInterval_ = roundInterval;
	regenDelayTimer_.InitM(delay, timeManager_);
	regenRoundTimer_.Init0(roundInterval, timeManager_);
}

void StateCounter::SetHP(float hp) { 
	state_ = hp;
	if (state_ > maxState_) state_ = maxState_;
	if (state_ < 0.0f) state_ = 0.0f; 
}
