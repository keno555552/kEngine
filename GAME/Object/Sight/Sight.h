#pragma once
#include "Object\Object.h"
#include "GAME/Object/Backpack/Backpack.h"   // BPItemID
#include <array>
#include <memory>
#include <string>

class Player;
class Sight :public Object
{
public:
	/// 道具ごとの見た目の設定（道具を増やす時は Sight.cpp の表に足す）
	struct HoldSetting {
		std::string modelPath;          // 空 = Sight では描かない道具
		float scale = 1.0f;
		float holdDistance = 0.0f;      // プレイヤーの中心から、狙う方向へ
		float holdZ = 0.0f;             // 手前に出す（プレイヤーに埋まらないように）
		float modelAngle = 0.0f;        // モデルの向き（+X = 0、+Y = π/2）
		bool flipWhenLeft = false;      // 左を狙う時、上下をひっくり返すか（銃など）
		bool useColor = false;          // 色を上書きするか
		Vector4 color = { 1.0f, 1.0f, 1.0f, 1.0f };
	};

	Sight(kEngine* system, Player* player);
	~Sight();
	void Update(Camera* camera) override;
	void Draw() override;

	/// 持っている道具を変える（表にない道具 = 何も描かない）
	void SetItem(BPItemID id) { current_ = id; }

	Vector3 GetMouseOnPlane() const { return mouseOnPlane_; }
	Vector3 GetAngleSightToTarget() const { return angleSightToTarget_; }
	/// 今の道具の発射位置（モデルの "shootPosition"）。無ければ false
	bool GetMuzzlePosition(Vector3& out) const;

private:
	Player* player_ = nullptr;  // 借り
	// mouse projected onto player's plane (z same as player)
	Vector3 mouseOnPlane_{};
	Vector3 angleSightToTarget_{};

	/// 道具ごとの見た目
	BPItemID current_ =	BPItemID::None;

	std::array<HoldSetting, (size_t)BPItemID::kCount>					settings_{};
	std::array<std::unique_ptr<Object>, (size_t)BPItemID::kCount>		models_{};
	/// 道具ごとの発射位置（モデルの "shootPosition"。無い道具は登録されない）
	std::array<ArrowPoint, (size_t)BPItemID::kCount>					muzzles_{};

private:
	/// 今の道具のモデルを、狙う方向に向ける
	void UpdateHoldPose();
};
