#include "Bullet.h"
#include "kEngine.h"
#include "core/config.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include "ImguiManager.h"
#include "GAME/EffectController/EffectController.h"

// 定義 pi 常數
#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

Bullet::Bullet(kEngine* system, const Vector3& position, const Vector3& direction) {

	IntObject(system);
	MH_bullet_ = system_->SetModelObj("GAME/resources/object/bullet/bullet.obj");
	//whiteTextureHandle_ = system_->LoadTexture("./kEngine/EngineAssets/TemplateResource/texture/white5x5.png");
	//clicleTextureHandle_ = system_->LoadTexture("./kEngine/EngineAssets/TemplateResource/texture/circle_withAlpha.png");
	//effectTextureHandle_ = system_->LoadTexture("./GAME/resources/texture/gradationLine.png");

	CreateModelData(MH_bullet_);
	mainPosition.transform.translate = position;
	mainPosition.transform.scale = { 0.4f,0.4f,0.4f };
	objectParts_[0].materialConfig->lightModelType = LightModelType::FlameNeonGlow;
	objectParts_[0].materialConfig->renderModelType = RenderModelType::FlameNeonGlow;
	objectParts_[0].materialConfig->textureColor = ColorTo1({ 224,238,8,255 });
	objectParts_[0].materialConfig->textureColor2 = ColorTo1({ 225,0,0,255 });
	objectParts_[0].materialConfig->textureColor3 = ColorTo1({ 225,248,248,255 });
	objectParts_[0].materialConfig->intensity = 1.587f;
	objectParts_[0].materialConfig->heightScale = 1.783f;
	direction_ = Normalize(direction);

	prevPosition_ = position;

	// orient bullet in 2D: forward (+Y) rotates only around Z to face move direction
	if (!(direction_.x == 0.0f && direction_.y == 0.0f)) {
		float yaw = std::atan2(direction_.x, direction_.y); // zero when facing +Y
		mainPosition.transform.rotate.z = yaw;
		mainPosition.transform.rotate.x = 0.0f;
		mainPosition.transform.rotate.y = 0.0f;
	}

}

Bullet::~Bullet() {
}

void Bullet::Update(Camera* camera) {
	float dt = system_->GetDeltaTime();
	prevPosition_ = mainPosition.transform.translate;
	mainPosition.transform.translate += direction_ * speed_ * dt;
}

void Bullet::HitRockEffect(const Vector3& hitPos, const Vector3& normal) {
	/// 跳弾：面に沿った成分はそのまま（前へ）、面に垂直な成分は少しだけ外へ返す
	const float dn = Dot(direction_, normal);                 // 面に向かう量（打ち込んでいれば負）
	const Vector3 along = direction_ - normal * dn;           // 面に沿った成分
	const Vector3 out = normal * (-dn * GameConfig::kRicochetBounce);
	const Vector3 dir = along + out;

	/// HitRock は +Y に飛ぶように作ってある → +Y を dir に向ける（線の回転は反時計回り）
	const float angle = std::atan2(dir.y, dir.x);

	Transform t{};
	t.translate = hitPos;
	t.rotate = { 0.0f, 0.0f, angle - std::numbers::pi_v<float> *0.5f };
	EffectController::Play(GameFx::HitRock, t);
}