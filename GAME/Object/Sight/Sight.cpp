#include "Sight.h"
#include "GAME/Object/Player/Player.h"
#include "Matrix4x4.h"
#include "Vector4.h"
#include "Camera/Camera.h"
#include "core/config.h"
#include <numbers>
#include <cmath>

#include "Data/Render/CPUData/ModelData.h" // 仮

namespace {
	/// 道具 → 見た目の設定（道具を増やす時はここに case を足す）
	Sight::HoldSetting MakeHoldSetting(BPItemID id) {
		Sight::HoldSetting s{};
		switch (id) {
		case BPItemID::None:   /// 手ぶら：照準の三角（今までと同じ見た目）
			s.modelPath = "GAME/resources/Object/targeter/targeter.obj";
			s.scale = 0.5f;
			s.modelAngle = std::numbers::pi_v<float> / 2.0f;   // 三角は +Y 向き
			s.useColor = true;
			s.color = { 0.8f, 0.2f, 0.2f, 1.0f };
			break;

		case BPItemID::HandGun:    /// 手銃
			s.modelPath = "GAME/resources/Object/handGun/HandGun.gltf";
			s.scale = GameConfig::kGunScale;
			s.holdDistance = GameConfig::kGunHoldDistance;
			s.holdZ = GameConfig::kGunHoldZ;
			s.modelAngle = 0.0f;                               // 銃は +X 向き
			s.flipWhenLeft = true;
			break;

		default:               /// 表にない（つるはし等）= Sight では描かない
			break;
		}
		return s;
	}
}

Sight::Sight(kEngine* system, Player* player) :
	player_(player) {
	system_ = system;

	/// 道具ごとのモデルを用意（表にある物だけ）
	for (size_t i = 0; i < (size_t)BPItemID::kCount; ++i) {
		settings_[i] = MakeHoldSetting((BPItemID)i);
		const HoldSetting& s = settings_[i];
		if (s.modelPath.empty()) continue;

		auto obj = std::make_unique<Object>();
		obj->IntObject(system_);
		obj->CreateModelData(system_->SetModelObj(s.modelPath));
		/// 発射位置：モデルから読んで、このモデルに登録（ModelData を触るのはここだけ）
		if (auto* modelRes = system_->GetModel(obj->modelHandle_, 0)) {
			if (const auto data = modelRes->GetModelData()) {
				if (muzzles_[i].Init(*data, "shootPosition")) {
					muzzles_[i].SetParent(obj.get());
				}
			}
		}
		obj->mainPosition.transform.scale = { s.scale, s.scale, s.scale };
		if (s.useColor) {
			for (auto& part : obj->objectParts_) part.materialConfig->textureColor = s.color;
		}
		models_[i] = std::move(obj);
	}
}

Sight::~Sight() {
}

void Sight::Update(Camera* camera) {

    if (player_ != nullptr) {
        mainPosition.transform.translate = player_->mainPosition.transform.translate;
    }

    float mouseX = (float)system_->GetMousePosX();
    float mouseY = (float)system_->GetMousePosY();

    Ray ray = camera->ScreenPointToRay({ mouseX, mouseY });

	Vector3 origin = ray.origin;
	Vector3 dir = ray.direction;

	// 正確的 Ray 與 Z=0 平面交點
	float t = -origin.z / dir.z;
	mouseOnPlane_ = origin + dir * t;
	angleSightToTarget_ = mouseOnPlane_;

	/// 今の道具のモデルを狙う方向へ
	UpdateHoldPose();

	// 只用 2D 平面
	Vector3 playerPos = mainPosition.transform.translate;
	Vector3 toHit = { mouseOnPlane_.x - playerPos.x, mouseOnPlane_.y - playerPos.y, 0.0f };

	float angle = atan2(-toHit.y, toHit.x);

	// 模型 forward 是 +Y → 補 90 度
	angle += std::numbers::pi_v<float> / 2.0f;

	mainPosition.transform.rotate.z = angle;

}

void Sight::Draw() {
	if (auto& model = models_[(size_t)current_]) model->Draw();
}

void Sight::UpdateHoldPose() {
	auto& model = models_[(size_t)current_];
	if (!model) return;
	const HoldSetting& s = settings_[(size_t)current_];

	/// 狙う方向
	const Vector3 center = mainPosition.transform.translate;   // = プレイヤーの位置
	Vector3 to = { mouseOnPlane_.x - center.x, mouseOnPlane_.y - center.y, 0.0f };
	const float len = std::sqrt(to.x * to.x + to.y * to.y);
	if (len < 0.001f) return;
	const Vector3 dir = { to.x / len, to.y / len, 0.0f };
	const float angle = std::atan2(dir.y, dir.x);              // +X から反時計回り

	auto& tr = model->mainPosition.transform;
	tr.translate = center + dir * s.holdDistance;
	tr.translate.z += s.holdZ;

	/// Object の回転は時計回り →「モデルの向き − 角度」
	tr.rotate.z = s.modelAngle - angle;

	/// 左を狙う時：X 軸で 180° ひっくり返して上下を直す
	///  ※ X の反転で Y が鏡像になるので、Z の角度も逆にして打ち消す
	const bool flip = s.flipWhenLeft && dir.x < 0.0f;
	tr.rotate.x = flip ? std::numbers::pi_v<float> : 0.0f;
	tr.rotate.z = flip ? (angle - s.modelAngle)     // 反転あり：符号を逆に
		: (s.modelAngle - angle);    // 通常：Object の回転は時計回り
}

bool Sight::GetMuzzlePosition(Vector3& out) const {
	return muzzles_[(size_t)current_].GetWorldPosition(out);
}