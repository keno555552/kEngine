#pragma once
#include "tool/TimeManager/TimeManager.h"
#include "Object/Object.h"

/// アニメーション速度
static inline const float kBackPointAnimationTime = 1.0f;

/// 回転速度
static inline const float kBackPointTurnTime = 1.0f;

/// 召喚範囲（中心からの半分。見た目のアニメーションに影響されない）
static inline const Vector3 kBackPointCallHalfSize = { 5.0f, 1.5f, 1.0f };



class Driller;
class BackPoint :public Object
{
public:
	BackPoint(kEngine* system, const Vector3& position = Vector3{ 0,0,0 });
	~BackPoint();
	void Update(Camera* camera) override;

	/// Driller を預かる（出現位置＝自分の位置）
	void LinkDriller(Driller* driller);

	Vector3 GetPosition() { return mainPosition.transform.translate; }
	void SetPosition(const Vector3& position) { mainPosition.transform.translate = position; basePosition_ = position; }
	bool GetIsBack() const { return isBack_; }
	void SetIsBack(bool isBack) { isBack_ = isBack; }

	AABB GetAABB();


private:

	/// ======== モデルハンドル ======== ///
	int MH_Model_{};


	/// ======== オブジェクト ======== ///
	Driller* driller_ = nullptr;

	/// ===== アニメーション関連 ===== ///

	Vector3 basePosition_{};
	Timer animationTimer_;
	bool isTimeUp_ = true;
	
	/// ===== ヒットボックス ===== ///
	AABB hitBox_{};

	/// ======== フラグ ======== ///
	bool isBack_ = false;

};
