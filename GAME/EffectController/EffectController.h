#pragma once
#include <array>
#include <random>
#include <vector>
#include "Transform.h"

class kEngine;

/// このゲームで使うエフェクト（増えたらここと .cpp の kTable に追加）
enum class GameFx {
	HitRock,     // 弾が壁に当たった
	BreakDirt,   // ブロックが壊れた（3種類からランダム）
	BreakRock,   // ブロックが壊れた（3種類からランダム）
	SwingTrail,  // つるはしを振った軌跡（頭の位置に毎フレーム）
	DashSteam,   // ダッシュの蒸気（足元に毎フレーム）
	Count
};

/// ゲーム全体のエフェクト窓口。パスはここだけが知っている
class EffectController
{
public:
	/// 全エフェクトを読み込む（各シーンの Initialize で呼んでよい：2回目からは同じハンドル）
	static void Initialize(kEngine* system, bool isMust = false);
	static void Finalize();
	/// 向きを付けて発射（エフェクトは +Y が「前」として作る → +Y を direction に向ける）
	static void Play(GameFx fx, const Vector3& position);
	/// Transform で補正して発射（向きの計算は呼ぶ側で）
	static void Play(GameFx fx, const Transform& transform);

	static void Load(GameFx fx, const char* path);

private:
	static inline kEngine* system_ = nullptr;
	static inline std::array<std::vector<int>, (size_t)GameFx::Count> handles_{};
	static inline std::mt19937 rng_{ std::random_device{}() };
};