#include "BackPoint.h"
#include "kEngine.h"
#include "GAME/Object/Driller/Driller.h"

BackPoint::BackPoint(kEngine* system, const Vector3& position) {
	IntObject(system);

	/// モデルハンドル
	MH_Model_ = system_->SetModelObj("GAME/resources/object/backpoint/backpoint.obj");
	
	CreateModelData(MH_Model_);
	basePosition_ = position;
	mainPosition.transform.translate = position;
	mainPosition.transform.scale = { 0.5f, 0.5f, 0.5f };


	animationTimer_.Init0(kBackPointAnimationTime, system_->GetTimeManager());

}

BackPoint::~BackPoint() {
}

void BackPoint::LinkDriller(Driller* driller) {
	driller_ = driller;
	if (driller_) driller_->SetSpawnPoint(basePosition_);
}

void BackPoint::Update(Camera* camera) {

	/// 触れたら Driller を呼ぶ
	if (driller_ && isBack_ && !driller_->IsCalled()) {
		driller_->Call();
	}
 	
	mainPosition.transform.rotate.y += kBackPointTurnTime * system_->GetDeltaTime();

	/// 往復アニメーション（ToMix / ToZero の戻り値で折り返す）
	if (isTimeUp_) {
		if (animationTimer_.ToMix()) isTimeUp_ = false;
	} else {
		if (animationTimer_.ToZero()) isTimeUp_ = true;
	}
	/// はみ出した 1 フレームで NaN にならないように 0～1 に収める
	float ratio = std::clamp(animationTimer_.parameter_ / animationTimer_.maxTime_, 0.0f, 1.0f);
	float t = easyInOut(0.0f, 1.0f, ratio, 1.2f);

	objectParts_[0].transform.translate.y = -0.5f + 0.5f * t;
	objectParts_[0].transform.scale.y = 0.5f + 0.5f * t;
	objectParts_[0].transform.scale.z = 1.0f + 0.5f * (1.0f - t);
	objectParts_[0].transform.scale.x = 1.0f + 0.5f * (1.0f - t);
	objectParts_[0].materialConfig->textureColor.w = 0.5f + 0.499f * t;

}

AABB BackPoint::GetAABB() {
	hitBox_.min = basePosition_ - kBackPointCallHalfSize;
	hitBox_.max = basePosition_ + kBackPointCallHalfSize;
	return hitBox_;
}
