#pragma once
#include <memory>
#include <unordered_map>
#include "Object/Object.h"
#include "Object/Sprite.h"
#include "tool/TimeManager/TimeManager.h"
#include "GAME/Object/Backpack/Backpack.h"

/// ============== 液体ゲージ（3D、カメラの前に置く）============== ///
static inline const Vector3 kWaterTubeOffset = { -3.8f, 0.65f, 10.0f };   // カメラから見た位置（右 / 上 / 前）
static inline const float   kWaterTubeScale = 0.57f;
static inline const float   kWaterTop = 2.7748f;                 // 液体モデルの頂（ローカル Y）
static inline const float   kWaterBottom = -2.8f;                   // 液体モデルの底（ローカル Y）
static inline const Vector4 kHPWaterColor		= {  59.0f / 255.0f, 150.0f / 255.0f,   0.0f / 255.0f, 1.0f };
static inline const Vector4 kHPWaterColor2		= { 140.0f / 255.0f, 239.0f / 255.0f, 137.0f / 255.0f, 1.0f };
static inline const Vector4 kLHPWaterColor1		= { 120.0f / 255.0f,  20.0f / 255.0f,  18.0f / 255.0f, 1.0f };
static inline const Vector4 kLHPWaterColor1_2	= {  26.0f / 255.0f,   3.0f / 255.0f,   3.0f / 255.0f, 1.0f };
static inline const Vector4 kLHPWaterColor2		= { 255.0f / 255.0f, 115.0f / 255.0f, 115.0f / 255.0f, 1.0f };
static inline const Vector4 kLHPWaterColor2_2	= { 140.0f / 255.0f, 239.0f / 255.0f, 137.0f / 255.0f, 1.0f };
static inline const Vector4 kMPWaterColor		= {  80.0f / 255.0f, 103.0f / 255.0f, 145.0f / 255.0f, 1.0f };
static inline const Vector4 kMPWaterColor2		= { 169.0f / 255.0f, 176.0f / 255.0f, 230.0f / 255.0f, 1.0f };
static inline const float   kWaterColorChangeTime = 0.5f;   // 色が変わる時間（秒）

/// ============== 手持ち表示（左下）============== ///
static inline const Vector2 kInHandCenter = { 92.0f, 635.0f };   // リングの中心（inHandSelecter.png 上）
static inline const Vector2 kInHandPivot = { 0.0f, 720.0f };    // 回転の軸（左下の角）
static inline const Vector2 kInHandIconSize = { 95.0f, 95.0f };    // アイコンの大きさ（中心で回すため）
static inline const float   kInHandWheelR = 110.0f;              // 回転の半径（軸はリング中心の真下）
static inline const float   kInHandSwapAngle = 1.0f;                // 隣のアイコンとの角度（rad）
static inline const float   kInHandSpin = 1.5f;                // アイコン自身の回転の倍率
static inline const float   kInHandSwapTime = 0.25f;               // 切り替え時間
static inline const float   kLayerInHandRing = 60.0f;               // リング（手前）
static inline const float   kLayerInHandIcon = 59.0f;               // アイコン（リングの後ろ → はみ出た所は隠れる）

class kEngine;
class Player;
class ScreenUI
{
public:
	ScreenUI(kEngine* kEngine);

	void Initialize();
	void Finalize();

	void SetPlayer(Player* player) { player_ = player; }

	void Update(Camera* camera);
	void Draw();

private:

	kEngine* system_ = nullptr;				// 借り
	Player* player_ = nullptr;				// 借り

private:
	/// ============== テキスチャハンドル ============== ///
	int MH_waterTube_{};

	int TH_InHandSelecter{};
	std::vector<int> TH_InHandIcon_{};

private:
	/// =================== 実体 =================== ///

	std::unique_ptr <SimpleSprite> inHandSelecter_{};
	std::unordered_map<BPItemID, std::unique_ptr<SimpleSprite>> icons_;
	std::unordered_map<BPItemID, bool> iconVisible_;   // このフレーム描くか
	std::unique_ptr<Object> waterTube_{};

private:

	/// =================== 液体ゲージ =================== ///
	Vector3 tubeOffset_ = kWaterTubeOffset;
	float   tubeScale_ = kWaterTubeScale;
	float   waterLevel_[2] = { 1.0f, 1.0f };          // 0～1（今は ImGui で、後で HP / 気に繋ぐ）
	Vector2 waterTilt_[2] = { { 0.0f, 0.0f },{ 0.0f, 0.0f } };
	Timer waterColorChangeTimer_;
	bool waterColorChangingIsUp_ = false;   // 色が変わる途中か

	/// =================== 調整値（ImGui で触る）=================== ///
	Vector2 center_ = kInHandCenter;
	Vector2 pivot_ = kInHandPivot;
	float swapAngle_ = kInHandSwapAngle;
	float spin_ = kInHandSpin;
	float swapTime_ = kInHandSwapTime;
	bool  reverse_ = false;          // 回る向きを逆に
	bool  previewAll_ = false;          // 止まっていても隣を表示（調整用）

	/// =================== 切り替え演出 =================== ///
	BPItemID shown_ = BPItemID::None;    // 今リングにいる物
	int swapDir_ = +1;
	Timer swapTimer_;

private:
	/// アイコンを置く（angle = 0 でリング中心）
	void PlaceIcon(SimpleSprite* icon, float angle);
	/// 持っている装備の一覧（kBPEquipOrder の順）
	std::vector<BPItemID> GetOwnedEquips() const;

	/// 液体ゲージの初期化 / 更新
	void InitWaterTube();
	void UpdateWaterTube(Camera* camera);

#ifdef USE_IMGUI
	void ImGuiPart();
#endif
};

