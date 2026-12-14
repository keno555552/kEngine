#pragma once
#include "DirectXCore.h"
#include "tool/TimeManager/TimeManager.h"
#include "config.h"
#include <cassert>

class InputCore
{
public:
	void Initialize(DirectXCore* directXDirver, TimeManager* timeManager);
	void Finalize();

	void KeysUpdata();
	void Keys3sUpdata();

	/// keyboard関連
	// 押した瞬間はtrue、離した瞬間と押しっぱなしは分別つかない(false)
	bool keyTriggerOn(int key);
	// 離した瞬間はtrue、押した瞬間と押しっぱなしは分別つかない(false)
	bool keyTriggerOff(int key);
	// 押されている間はtrue、離したらfalse
	bool keyIsPush(int key);
	// キーボードが接続されているかどうかを確認する
	void CheckIsKeyboardConnet();

	/// mouse関連
	// マウスの座標Xを返す
	int mousePosX();
	// マウスの座標Yを返す
	int mousePosY();
	// 前フレームからのマウスの移動量 X（DirectInput の lX）
	int mousePosXIns();
	// 前フレームからのマウスの移動量 Y（DirectInput の lY）
	int mousePosYIns();
	// マウスのkeyが押された瞬間はtrue、0:左、1:右、2:中押
	bool mouseTriggerOn(int key);
	// マウスのkeyが離された瞬間はtrue、0:左、1:右、2:中押
	bool mouseTriggerOff(int key);
	// マウスのkeyが押されている間はtrue、0:左、1:右、2:中押
	bool mouseIsPush(int key);
	// マウスのスクロールの速度を返す、上に回すと1、下に回すと-1、止まっていると0
	int mouseScrollSpeed();
	// スクロールの生の値（1 ノッチ ±120、上が +）
	int mouseScrollSpeedOrigin();
	// マウスが接続されているかどうかを確認する
	void CheckIsMouseConnet();

	/// GamePad関連
	// ===== ゲームパッドのボタン（key には VK_PAD_xxx を渡す。XInput／DirectInput はエンジンが自動で変換） =====
	// VK_PAD_A          : Xbox A      / PS4 ×
	// VK_PAD_B          : Xbox B      / PS4 ○
	// VK_PAD_X          : Xbox X      / PS4 □
	// VK_PAD_Y          : Xbox Y      / PS4 △
	// VK_PAD_LSHOULDER  : Xbox LB     / PS4 L1
	// VK_PAD_RSHOULDER  : Xbox RB     / PS4 R1
	// VK_PAD_LTRIGGER   : Xbox LT     / PS4 L2
	// VK_PAD_RTRIGGER   : Xbox RT     / PS4 R2
	// VK_PAD_BACK       : Xbox View   / PS4 Share
	// VK_PAD_START      : Xbox Menu   / PS4 Options
	// VK_PAD_LTHUMB_PRESS / VK_PAD_RTHUMB_PRESS : スティック押し込み（L3／R3）
	// ※ 十字キーは gamepad4Direction() 系を使う
	// kEngine 側の名前は GetGamepad4Direction()。DirectInput では VK_PAD_DPAD_xxx が使えない

	// gamepadのボタンが押された瞬間はtrue、離した瞬間と押しっぱなしは分別つかない(false)
	bool gamepadTriggerOn(int key);
	// gamepadのボタンが離された瞬間はtrue、押した瞬間と押しっぱなしは分別つかない(false)
	bool gamepadTriggerOff(int key);
	// gamepadが押されている間はtrue、離したらfalse
	bool gamepadIsPush(int key);
	// 出力1-4、順序は上右下左,0は押されてない
	int gamepad4Direction();
	// 方向が変わったフレームは1-4、順序は上右下左、離した瞬間は0
	int gamepad4DirectionTriggerOn();
	// 方向が変わったフレームだけ前の方向は1-4、順序は上右下左、押した瞬間は0
	int gamepad4DirectionTriggerOff();
	// 出力1-8、順序は 1:上、2:右上、3:右、4:右下、5:下、6:左下、7:左、8:左上、0は押されていない
	int gamepad8Direction();
	// 押した瞬間は1-8、順序は 1:上、2:右上、3:右、4:右下、5:下、6:左下、7:左、8:左上、離した瞬間は0
	int gamepad8DirectionTriggerOn();
	// 離した瞬間は1-8、順序は 1:上、2:右上、3:右、4:右下、5:下、6:左下、7:左、8:左上、押した瞬間は0
	int gamepad8DirectionTriggerOff();
	// DirectInput：POV の生の値 0～35999（1/100 度）、押されていないときは -1。XInput は未実装（常に 0）
	int gamepadDirectionFloat();
	// 左スティックの座標を返す、-1.0～1.0、押されていないときは0.0、デッドゾーン（±7000）内は 0.0。
	float gamepadLStick01X();
	// 左スティックの座標を返す、-1.0～1.0、押されていないときは0.0、デッドゾーン（±7000）内は 0.0。
	float gamepadLStick01Y();
	// 左スティックの座標を返す、-32768～32767、押されていないときは0、デッドゾーンなし。
	int gamepadLStickX();
	// 左スティックの座標を返す、-32768～32767、押されていないときは0、デッドゾーンなし。
	int gamepadLStickY();
	// 右スティックの座標を返す、-1.0～1.0、押されていないときは0.0、デッドゾーン（±7000）内は 0.0。
	float gamepadRStick01X();
	// 右スティックの座標を返す、-1.0～1.0、押されていないときは0.0、デッドゾーン（±7000）内は 0.0。
	float gamepadRStick01Y();
	// ※ DirectInput：int 版は Y が下 +（01 版は上 +）、右スティックの X／Y が 01 版と逆（要修正）
	// 右スティックの座標を返す、-32768～32767、押されていないときは0、デッドゾーンなし。
	int gamepadRStickX();
	// 右スティックの座標を返す、-32768～32767、押されていないときは0、デッドゾーンなし。
	int gamepadRStickY();
	// L2（LT）の押し込み量 0.0～1.0。DirectInput はデッドゾーンあり（±7000）
	float gamepadL201();
	// R2（RT）の押し込み量 0.0～1.0。DirectInput はデッドゾーンあり（±7000）
	float gamepadR201();
	// L2（LT）の押し込み量 0～65535
	int gamepadL2();
	// R2（RT）の押し込み量 0～65535
	int gamepadR2();
	// gamepadが接続されているかどうかを確認する
	bool CheckIsGamepadConnet();
	// VK_PAD_xxx → DirectInput のボタン番号（対応なしはそのまま返す ※十字キーは非対応）
	int DIKeyChange(int input);
	// VK_PAD_xxx → XInput のボタン bit（LT／RT はそのまま返す）
	int XIKeyChange(int input);

private:
	DirectXCore* driver_ = nullptr;    // 借り
	BYTE keys_[256] = { 0 };
	BYTE preKeys_[256] = { 0 };
	DIMOUSESTATE mouse_ = { 0 };
	DIMOUSESTATE preMouse_ = { 0 };
	POINT mousePos_ = { 0 };
	DIJOYSTATE padData_;
	DIJOYSTATE prePadData_ = { 0 };
	WORD XpadKeysData_ = { 0 };
	WORD XprePadKeysData_ = { 0 };
	XINPUT_STATE XpadData_ = { 0 };
	XINPUT_STATE XprePadData_ = { 0 };

	std::unique_ptr<Timer> timer{};

private:

	/// XInput
	bool gamepadXITriggerOn(int key);
	bool gamepadXITriggerOff(int key);
	bool gamepadXIIsPush(int key);
	int gamepadXI4Direction();
	int gamepadXI4DirectionTriggerOn();
	int gamepadXI4DirectionTriggerOff();
	int gamepadXI8Direction();
	int gamepadXI8DirectionTriggerOn();
	int gamepadXI8DirectionTriggerOff();
	int gamepadXIDirectionFloat();
	float gamepadXILStick01X();
	float gamepadXILStick01Y();
	int gamepadXILStickX();
	int gamepadXILStickY();
	float gamepadXIRStick01X();
	float gamepadXIRStick01Y();
	int gamepadXIRStickX();
	int gamepadXIRStickY();
	float gamepadXIL201();
	float gamepadXIR201();
	int gamepadXIL2();
	int gamepadXIR2();

	/// DirectInput
	bool gamepadDITriggerOn(int key);
	bool gamepadDITriggerOff(int key);
	bool gamepadDIIsPush(int key);
	int gamepadDI4Direction();
	int gamepadDI4DirectionTriggerOn();
	int gamepadDI4DirectionTriggerOff();
	int gamepadDI8Direction();
	int gamepadDI8DirectionTriggerOn();
	int gamepadDI8DirectionTriggerOff();
	int gamepadDIDirectionFloat();
	float gamepadDILStick01X();
	float gamepadDILStick01Y();
	int gamepadDILStickX();
	int gamepadDILStickY();
	float gamepadDIRStick01X();
	float gamepadDIRStick01Y();
	int gamepadDIRStickX();
	int gamepadDIRStickY();
	float gamepadDIL201();
	float gamepadDIR201();
	int gamepadDIL2();
	int gamepadDIR2();
};