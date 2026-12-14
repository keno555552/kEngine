#include "inputCore.h"

namespace {
	/// ===== 十字キーの方向番号：0 = 押されていない、1 = 上、時計回りに 4 方向は 1～4、8 方向は 1～8 =====

	/// DirectInput：POV の角度（0～35999、上が 0、右が 9000）→ 方向番号
	/// 中央（押されていない）は LOWORD が 0xFFFF
	/// +4499／+2249 は「境界の値は手前の方向に入る」元の判定（> 下限 && <= 上限）に合わせるため
	int POVTo4Dir(DWORD pov) {
		if (LOWORD(pov) == 0xFFFF) { return 0; }
		return static_cast<int>(((pov + 4499) / 9000) % 4) + 1;
	}
	int POVTo8Dir(DWORD pov) {
		if (LOWORD(pov) == 0xFFFF) { return 0; }
		return static_cast<int>(((pov + 2249) / 4500) % 8) + 1;
	}

	/// XInput：十字キーのボタン bit → 方向番号（同時押しは上 → 右 → 下 → 左の順で優先）
	int XButtonsTo4Dir(WORD buttons) {
		if (buttons & XINPUT_GAMEPAD_DPAD_UP) { return 1; }
		if (buttons & XINPUT_GAMEPAD_DPAD_RIGHT) { return 2; }
		if (buttons & XINPUT_GAMEPAD_DPAD_DOWN) { return 3; }
		if (buttons & XINPUT_GAMEPAD_DPAD_LEFT) { return 4; }
		return 0;
	}
	int XButtonsTo8Dir(WORD buttons) {
		const bool up = buttons & XINPUT_GAMEPAD_DPAD_UP;
		const bool right = buttons & XINPUT_GAMEPAD_DPAD_RIGHT;
		const bool down = buttons & XINPUT_GAMEPAD_DPAD_DOWN;
		const bool left = buttons & XINPUT_GAMEPAD_DPAD_LEFT;
		/// 斜めを先に判定
		if (up && right) { return 2; }
		if (down && right) { return 4; }
		if (down && left) { return 6; }
		if (up && left) { return 8; }
		if (up) { return 1; }
		if (right) { return 3; }
		if (down) { return 5; }
		if (left) { return 7; }
		return 0;
	}

	/// 前フレームと今フレームの方向番号から「押した瞬間／離した瞬間」の方向を返す（なければ 0）
	int DirTriggerOn(int pre, int cur) { return (pre != cur) ? cur : 0; }
	int DirTriggerOff(int pre, int cur) { return (pre != cur) ? pre : 0; }
}

void InputCore::Initialize(DirectXCore* directXDirver, TimeManager* timeManager) {
	driver_ = directXDirver;
	timer = std::make_unique<Timer>();
	timer->Init0(3, timeManager);
}

void InputCore::Finalize() {
	timer.reset();
}

void InputCore::KeysUpdata()   {
	/// keyboard
	if (config::GetKeyboardState()) {
		memcpy(preKeys_, keys_, sizeof keys_);
		driver_->GetDirectInputKeyboard()->Acquire();
		driver_->GetDirectInputKeyboard()->GetDeviceState(sizeof(keys_), keys_);
	}

	/// mouse
	if (config::GetMouseState()) {
		preMouse_ = mouse_;
		driver_->GetDirectInputMouse()->Acquire();
		driver_->GetDirectInputMouse()->GetDeviceState(sizeof(DIMOUSESTATE), &mouse_);
		GetCursorPos(&mousePos_);
		ScreenToClient(driver_->GetHWND(), &mousePos_);
	}

	/// Gamepad
	if (config::GetGamePadState()) {
		if (config::GetGamePadType() == DIRECTINPUT) {
			prePadData_ = padData_;
			driver_->GetDirectInputGamepad()->Acquire();
			driver_->GetDirectInputGamepad()->Poll();
			driver_->GetDirectInputGamepad()->GetDeviceState(sizeof(DIJOYSTATE), &padData_);
		}
		memcpy(&XprePadData_, &XpadData_, sizeof(XINPUT_STATE));
		XINPUT_STATE currentState;
		XInputGetState(config::GetXInputIp(), &currentState);
		if (XInputGetState(config::GetXInputIp(), &currentState) == ERROR_SUCCESS) {
			if (currentState.dwPacketNumber != XpadData_.dwPacketNumber) {
				memcpy(&XpadData_, &currentState, sizeof(XINPUT_STATE));
			}
		}
	}

	Keys3sUpdata();
}

void InputCore::Keys3sUpdata() {
	///今はいいが,後で3秒更新するにした方がいい
	if (timer->parameter_ == 0) {
		CheckIsKeyboardConnet();
		CheckIsMouseConnet();
		CheckIsGamepadConnet();
	}
	timer->foreverUp();
}

#pragma region keyboard関連

bool InputCore::keyTriggerOn(int key) {
	if (!preKeys_[key] && keys_[key]) { return true; }
	return false;
}

bool InputCore::keyTriggerOff(int key) {
	if (preKeys_[key] && !keys_[key]) { return true; }
	return false;
}

bool InputCore::keyIsPush(int key) {
	if (keys_[key]) { return true; }
	return false;
}

void InputCore::CheckIsKeyboardConnet() {
	bool flag1 = config::GetKeyboardState();
	bool flag2 = SUCCEEDED(driver_->GetDirectInput()->GetDeviceStatus(GUID_SysKeyboard));

	if (flag1 && !flag2) {
		driver_->ReleaseDirectXInputKeyBoard();
	}

	if (!flag1 && flag2) {
		driver_->SetDirectXInputKeyBoard();
	}
}

#pragma endregion

#pragma region mouse関連
int InputCore::mousePosX() {
	return mousePos_.x;
}

int InputCore::mousePosY() {
	return mousePos_.y;
}

int InputCore::mousePosXIns() {
	return mouse_.lX;;
}

int InputCore::mousePosYIns() {
	return mouse_.lY;;
}

bool InputCore::mouseTriggerOn(int key) {
	if (!(preMouse_.rgbButtons[key] & 0x80) && (mouse_.rgbButtons[key] & 0x80)) { return true; }
	return false;
}

bool InputCore::mouseTriggerOff(int key) {
	if ((preMouse_.rgbButtons[key] & 0x80) && !(mouse_.rgbButtons[key] & 0x80)) { return true; }
	return false;
}

bool InputCore::mouseIsPush(int key) {
	if (mouse_.rgbButtons[key] & 0x80) { return true; }
	return false;
}

int InputCore::mouseScrollSpeed() {
	if (mouse_.lZ > 0) { return  1; }
	if (mouse_.lZ < 0) { return -1; }
	return 0;
}

int InputCore::mouseScrollSpeedOrigin() {
	return mouse_.lZ;
}

void InputCore::CheckIsMouseConnet() {
	bool flag1 = config::GetMouseState();
	bool flag2 = SUCCEEDED(driver_->GetDirectInput()->GetDeviceStatus(GUID_SysMouse));

	if (flag1 && !flag2) {
		driver_->ReleaseDirectXInputMouse();
	}

	if (!flag1 && flag2) {
		driver_->SetDirectXInputMouse();
	}
}


#pragma endregion

#pragma region GamePad関連

bool InputCore::gamepadTriggerOn(int key) {
	if (config::GetGamePadType() == XINPUT) { return gamepadXITriggerOn(XIKeyChange(key)); }
	if (config::GetGamePadType() == DIRECTINPUT) { return gamepadDITriggerOn(DIKeyChange(key)); }
	return 0;
}

bool InputCore::gamepadTriggerOff(int key) {
	if (config::GetGamePadType() == XINPUT) { return gamepadXITriggerOff(XIKeyChange(key)); }
	if (config::GetGamePadType() == DIRECTINPUT) { return gamepadDITriggerOff(DIKeyChange(key)); }
	return 0;
}

bool InputCore::gamepadIsPush(int key) {
	if (config::GetGamePadType() == XINPUT) { return gamepadXIIsPush(XIKeyChange(key)); }
	if (config::GetGamePadType() == DIRECTINPUT) { return gamepadDIIsPush(DIKeyChange(key)); }
	return 0;
}

int InputCore::gamepad4Direction() {
	if (config::GetGamePadType() == XINPUT) { return gamepadXI4Direction(); }
	if (config::GetGamePadType() == DIRECTINPUT) { return gamepadDI4Direction(); }
	return 0;
}

int InputCore::gamepad4DirectionTriggerOn() {
	if (config::GetGamePadType() == XINPUT) { return gamepadXI4DirectionTriggerOn(); }
	if (config::GetGamePadType() == DIRECTINPUT) { return gamepadDI4DirectionTriggerOn(); }
	return 0;
}

int InputCore::gamepad4DirectionTriggerOff() {
	if (config::GetGamePadType() == XINPUT) { return gamepadXI4DirectionTriggerOff(); }
	if (config::GetGamePadType() == DIRECTINPUT) { return gamepadDI4DirectionTriggerOff(); }
	return 0;
}

int InputCore::gamepad8Direction() {
	if (config::GetGamePadType() == XINPUT) { return gamepadXI8Direction(); }
	if (config::GetGamePadType() == DIRECTINPUT) { return gamepadDI8Direction(); }
	return 0;
};


int InputCore::gamepad8DirectionTriggerOn() {
	if (config::GetGamePadType() == XINPUT) { return gamepadXI8DirectionTriggerOn(); }
	if (config::GetGamePadType() == DIRECTINPUT) { return gamepadDI8DirectionTriggerOn(); }
	return 0;
}

int InputCore::gamepad8DirectionTriggerOff() {
	if (config::GetGamePadType() == XINPUT) { return gamepadXI8DirectionTriggerOff(); }
	if (config::GetGamePadType() == DIRECTINPUT) { return gamepadDI8DirectionTriggerOff(); }
	return 0;
}

int InputCore::gamepadDirectionFloat() {
	if (config::GetGamePadType() == XINPUT) { return gamepadXIDirectionFloat(); }
	if (config::GetGamePadType() == DIRECTINPUT) { return gamepadDIDirectionFloat(); }
	return 0;
}

float InputCore::gamepadLStick01X() {
	if (config::GetGamePadType() == XINPUT) { return gamepadXILStick01X(); }
	if (config::GetGamePadType() == DIRECTINPUT) { return gamepadDILStick01X(); }
	return 0;
}

float InputCore::gamepadLStick01Y() {
	if (config::GetGamePadType() == XINPUT) { return gamepadXILStick01Y(); }
	if (config::GetGamePadType() == DIRECTINPUT) { return gamepadDILStick01Y(); }
	return 0;
}

int InputCore::gamepadLStickX() {
	if (config::GetGamePadType() == XINPUT) { return gamepadXILStickX(); }
	if (config::GetGamePadType() == DIRECTINPUT) { return gamepadDILStickX(); }
	return 0;
}

int InputCore::gamepadLStickY() {
	if (config::GetGamePadType() == XINPUT) { return gamepadXILStickY(); }
	if (config::GetGamePadType() == DIRECTINPUT) { return gamepadDILStickY(); }
	return 0;
}

float InputCore::gamepadRStick01X() {
	if (config::GetGamePadType() == XINPUT) { return gamepadXIRStick01X(); }
	if (config::GetGamePadType() == DIRECTINPUT) { return gamepadDIRStick01X(); }
	return 0;
}

float InputCore::gamepadRStick01Y() {
	if (config::GetGamePadType() == XINPUT) { return gamepadXIRStick01Y(); }
	if (config::GetGamePadType() == DIRECTINPUT) { return gamepadDIRStick01Y(); }
	return 0;
}

int InputCore::gamepadRStickX() {
	if (config::GetGamePadType() == XINPUT) { return gamepadXIRStickX(); }
	if (config::GetGamePadType() == DIRECTINPUT) { return gamepadDIRStickX(); }
	return 0;
}

int InputCore::gamepadRStickY() {
	if (config::GetGamePadType() == XINPUT) { return gamepadXIRStickY(); }
	if (config::GetGamePadType() == DIRECTINPUT) { return gamepadDIRStickY(); }
	return 0;
}

float InputCore::gamepadL201() {
	if (config::GetGamePadType() == XINPUT) { return gamepadXIL201(); }
	if (config::GetGamePadType() == DIRECTINPUT) { return gamepadDIL201(); }
	return 0;
}

float InputCore::gamepadR201() {
	if (config::GetGamePadType() == XINPUT) { return gamepadXIR201(); }
	if (config::GetGamePadType() == DIRECTINPUT) { return gamepadDIR201(); }
	return 0;
}

int InputCore::gamepadL2() {
	if (config::GetGamePadType() == XINPUT) { return gamepadXIL2(); }
	if (config::GetGamePadType() == DIRECTINPUT) { return gamepadDIL2(); }
	return 0;
}

int InputCore::gamepadR2() {
	if (config::GetGamePadType() == XINPUT) { return gamepadXIR2(); }
	if (config::GetGamePadType() == DIRECTINPUT) { return gamepadDIR2(); }
	return 0;
}

#pragma region XInput関連

bool InputCore::gamepadXITriggerOn(int key) {
	if (key == VK_PAD_LTRIGGER) { 				/// Button[06] = Direct(PS4): L2
		if (!(XprePadData_.Gamepad.bLeftTrigger > 10) && (XpadData_.Gamepad.bLeftTrigger > 10)) { return true; } else { return false; }
	}
	if (key == VK_PAD_RTRIGGER) { 				/// Button[07] = Direct(PS4): R2
		if (!(XprePadData_.Gamepad.bRightTrigger > 10) && (XpadData_.Gamepad.bRightTrigger > 10)) { return true; } else { return false; }
	}
	return (!(XprePadData_.Gamepad.wButtons & key) && (XpadData_.Gamepad.wButtons & key));
}

bool InputCore::gamepadXITriggerOff(int key) {
	if (key == VK_PAD_LTRIGGER) { 				/// Button[06] = Direct(PS4): L2
		if ((XprePadData_.Gamepad.bLeftTrigger > 10) && !(XpadData_.Gamepad.bLeftTrigger > 10)) { return true; }
		else { return false; }
	}
	if (key == VK_PAD_RTRIGGER) { 				/// Button[07] = Direct(PS4): R2
		if ((XprePadData_.Gamepad.bRightTrigger > 10) && !(XpadData_.Gamepad.bRightTrigger > 10)) { return true; }
		else { return false; }
	}
	return ((XprePadData_.Gamepad.wButtons & key) && !(XpadData_.Gamepad.wButtons & key));
}

bool InputCore::gamepadXIIsPush(int key) {
	if (key == VK_PAD_LTRIGGER) { 				/// Button[06] = Direct(PS4): L2
		if (XpadData_.Gamepad.bLeftTrigger > 10) { return true; }
		else { return false; }
	}
	if (key == VK_PAD_RTRIGGER) { 				/// Button[07] = Direct(PS4): R2
		if (XpadData_.Gamepad.bRightTrigger > 10) { return true; }
		else { return false; }
	}
	return (XpadData_.Gamepad.wButtons & key);
}

int InputCore::gamepadXI4Direction() {
	return XButtonsTo4Dir(XpadData_.Gamepad.wButtons);
}

int InputCore::gamepadXI4DirectionTriggerOn() {
	return DirTriggerOn(XButtonsTo4Dir(XprePadData_.Gamepad.wButtons), XButtonsTo4Dir(XpadData_.Gamepad.wButtons));
}

int InputCore::gamepadXI4DirectionTriggerOff() {
	return DirTriggerOff(XButtonsTo4Dir(XprePadData_.Gamepad.wButtons), XButtonsTo4Dir(XpadData_.Gamepad.wButtons));
}

int InputCore::gamepadXI8Direction() {
	return XButtonsTo8Dir(XpadData_.Gamepad.wButtons);
}

int InputCore::gamepadXI8DirectionTriggerOn() {
	return DirTriggerOn(XButtonsTo8Dir(XprePadData_.Gamepad.wButtons), XButtonsTo8Dir(XpadData_.Gamepad.wButtons));
}

int InputCore::gamepadXI8DirectionTriggerOff() {
	return DirTriggerOff(XButtonsTo8Dir(XprePadData_.Gamepad.wButtons), XButtonsTo8Dir(XpadData_.Gamepad.wButtons));
}

int InputCore::gamepadXIDirectionFloat() {
	return 0;
}

float InputCore::gamepadXILStick01X() {
	float result = ((float)XpadData_.Gamepad.sThumbLX);
	if (result > -7000.0f && result < 7000.0f) {
		return 0.0f;
	} else {
		result /= 32767.0f;
		return result;
	}
	return -1.0f;
}

float InputCore::gamepadXILStick01Y() {
	float result = ((float)XpadData_.Gamepad.sThumbLY);
	if (result > -7000.0f && result < 7000.0f) {
		return 0.0f;
	} else {
		result /= 32767.0f;
		return result;
	}
	return -1.0f;
}

int InputCore::gamepadXILStickX() {
	return XpadData_.Gamepad.sThumbLX;
}

int InputCore::gamepadXILStickY() {
	return XpadData_.Gamepad.sThumbLY;
}

float InputCore::gamepadXIRStick01X() {
	float result = ((float)XpadData_.Gamepad.sThumbRX);
	if (result > -7000.0f && result < 7000.0f) {
		return 0.0f;
	} else {
		result /= 32767.0f;
		return result;
	}
	return -1.0f;
}

float InputCore::gamepadXIRStick01Y() {
	float result = ((float)XpadData_.Gamepad.sThumbRY);
	if (result > -7000.0f && result < 7000.0f) {
		return 0.0f;
	} else {
		result /= 32767.0f;
		return result;
	}
	return -1.0f;
}

int InputCore::gamepadXIRStickX() {
	return XpadData_.Gamepad.sThumbRX;
}

int InputCore::gamepadXIRStickY() {
	return XpadData_.Gamepad.sThumbRY;
}

float InputCore::gamepadXIL201() {
	float result = ((float)XpadData_.Gamepad.bLeftTrigger);
	result /= 255.0f;
	return result;
}

float InputCore::gamepadXIR201() {
	float result = ((float)XpadData_.Gamepad.bRightTrigger);
	result /= 255.0f;
	return result;
}

int InputCore::gamepadXIL2() {
	float result = ((float)XpadData_.Gamepad.bLeftTrigger);
	result = result / 255.0f * 65535.0f;
	return (int)result;
}

int InputCore::gamepadXIR2() {
	float result = ((float)XpadData_.Gamepad.bRightTrigger);
	result = result / 255.0f * 65535.0f;
	return (int)result;
}

#pragma endregion

#pragma region DirectInput関連

/// 通常配置
/// Button[00] = Direct(PS4): []
/// Button[01] = Direct(PS4): X
/// Button[02] = Direct(PS4): 0
/// Button[03] = Direct(PS4): A
/// Button[04] = Direct(PS4): L1
/// Button[05] = Direct(PS4): R1
/// Button[06] = Direct(PS4): L2
/// Button[07] = Direct(PS4): R2
/// Button[08] = Direct(PS4): Share
/// Button[09] = Direct(PS4): Start
/// Button[10] = Direct(PS4): 左ステック押し
/// Button[11] = Direct(PS4): 右ステック押し
/// Button[12] = Direct(PS4): PSButton
/// Button[13] = Direct(PS4): 中央パッド


bool InputCore::gamepadDITriggerOn(int key) {
	if (!(prePadData_.rgbButtons[key] & 0x80) && (padData_.rgbButtons[key] & 0x80)) { return true; }
	return false;
}

bool InputCore::gamepadDITriggerOff(int key) {
	if ((prePadData_.rgbButtons[key] & 0x80) && !(padData_.rgbButtons[key] & 0x80)) { return true; }
	return false;
}

bool InputCore::gamepadDIIsPush(int key) {
	if (padData_.rgbButtons[key] & 0x80) { return true; }
	return false;
}

int InputCore::gamepadDI4Direction() {
	return POVTo4Dir(padData_.rgdwPOV[0]);
}

int InputCore::gamepadDI4DirectionTriggerOn() {
	return DirTriggerOn(POVTo4Dir(prePadData_.rgdwPOV[0]), POVTo4Dir(padData_.rgdwPOV[0]));
}

int InputCore::gamepadDI4DirectionTriggerOff() {
	return DirTriggerOff(POVTo4Dir(prePadData_.rgdwPOV[0]), POVTo4Dir(padData_.rgdwPOV[0]));
}

int InputCore::gamepadDI8Direction() {
	return POVTo8Dir(padData_.rgdwPOV[0]);
}

int InputCore::gamepadDI8DirectionTriggerOn() {
	return DirTriggerOn(POVTo8Dir(prePadData_.rgdwPOV[0]), POVTo8Dir(padData_.rgdwPOV[0]));
}

int InputCore::gamepadDI8DirectionTriggerOff() {
	return DirTriggerOff(POVTo8Dir(prePadData_.rgdwPOV[0]), POVTo8Dir(padData_.rgdwPOV[0]));
}

int InputCore::gamepadDIDirectionFloat() {
	return padData_.rgdwPOV[0];
}

float InputCore::gamepadDILStick01X() {
	float result = ((float)padData_.lX - 32767.0f);
	if (result > -7000.0f && result < 7000.0f) {
		return 0.0f;
	} else {
		result /= 32767.0f;
		return result;
	}
	return -1.0f;
}

float InputCore::gamepadDILStick01Y() {
	float result = -((float)padData_.lY - 32767.0f);
	if (result > -7000.0f && result < 7000.0f) {
		return 0.0f;
	} else {
		result /= 32767.0f;
		return result;
	}
	return -1.0f;
}

int InputCore::gamepadDILStickX() {
	return int(padData_.lX - 32767.0f);
}

int InputCore::gamepadDILStickY() {
	return int(padData_.lY - 32767.0f);
}

float InputCore::gamepadDIRStick01X() {
	float result = ((float)padData_.lZ - 32767.0f);
	if (result > -7000.0f && result < 7000.0f) {
		return 0.0f;
	} else {
		result /= 32767.0f;
		return result;
	}
	return -1.0f;
}

float InputCore::gamepadDIRStick01Y() {
	float result = -((float)padData_.lRz - 32767.0f);
	if (result > -7000.0f && result < 7000.0f) {
		return 0.0f;
	} else {
		result /= 32767.0f;
		return result;
	}
	return -1.0f;
}

int InputCore::gamepadDIRStickX() {
	return int(padData_.lRz - 32767.0f);
}

int InputCore::gamepadDIRStickY() {
	return int(padData_.lZ - 32767.0f);
}


float InputCore::gamepadDIL201() {
	float result = ((float)padData_.lRx);
	if (result > -7000.0f && result < 7000.0f) {
		return 0.0f;
	} else {
		result /= 65535.0f;
		return result;
	}
	return -1.0f;
}

float InputCore::gamepadDIR201() {
	float result = ((float)padData_.lRy);
	if (result > -7000.0f && result < 7000.0f) {
		return 0.0f;
	} else {
		result /= 65535.0f;
		return result;
	}
	return -1.0f;
}

int InputCore::gamepadDIL2() {
	return padData_.lRx;
}

int InputCore::gamepadDIR2() {
	return padData_.lRy;
}

#pragma endregion

bool InputCore::CheckIsGamepadConnet() {
	bool hasState = config::GetGamePadState();
	bool isXInput = CheckXInputDeviceConnected();
	bool isDInput = SUCCEEDED(driver_->GetDirectInput()->GetDeviceStatus(GUID_Joystick));

	if (hasState && !isDInput) {
		driver_->ReleaseDirectXInputGamepad();
		config::SetGamePadType(NODEVICE);
	}

	if (!isXInput) {
		if (!hasState && isDInput) {
			driver_->SetDirectXInputGamepad();
			config::SetGamePadType(DIRECTINPUT);
		}
	} else {
		config::SetGamePadType(XINPUT);
	}

	if (!isXInput && !isDInput) {
		bool boool = false;
		config::SetConnectGamePad(&boool);
		return false;
	}
	return true;
}

int InputCore::DIKeyChange(int input) {
	if (input == VK_PAD_A) { return 1; }	/// Button[00] = Direct(PS4): []
	if (input == VK_PAD_B) { return 2; }	/// Button[01] = Direct(PS4): X
	if (input == VK_PAD_X) { return 0; }	/// Button[02] = Direct(PS4): 0
	if (input == VK_PAD_Y) { return 3; }	/// Button[03] = Direct(PS4): A
	if (input == VK_PAD_RSHOULDER) { return 5; }	/// Button[04] = Direct(PS4): L1
	if (input == VK_PAD_LSHOULDER) { return 4; }	/// Button[05] = Direct(PS4): R1
	if (input == VK_PAD_LTRIGGER) { return 6; }	/// Button[06] = Direct(PS4): L2
	if (input == VK_PAD_RTRIGGER) { return 7; }	/// Button[07] = Direct(PS4): R2
	//if (input == ) { handle = VK_PAD_DPAD_UP; }		
	//if (input == ) { handle = VK_PAD_DPAD_DOWN; }	
	//if (input == ) { handle = VK_PAD_DPAD_LEFT; }	
	//if (input == ) { handle = VK_PAD_DPAD_RIGHT; }	
	if (input == VK_PAD_START) { return 9; }	/// Button[08] = Direct(PS4): Share
	if (input == VK_PAD_BACK) { return 8; }	/// Button[09] = Direct(PS4): Start
	if (input == VK_PAD_LTHUMB_PRESS) { return 10; }	/// Button[10] = Direct(PS4): 左ステック押し
	if (input == VK_PAD_RTHUMB_PRESS) { return 11; }	/// Button[11] = Direct(PS4): 右ステック押し
	if (input > 11) { return input; }
	return input;
}


int InputCore::XIKeyChange(int input) {
	if (input == VK_PAD_A) { return XINPUT_GAMEPAD_A; }							/// Button[00] = Direct(PS4): []
	if (input == VK_PAD_B) { return XINPUT_GAMEPAD_B; }							/// Button[01] = Direct(PS4): X
	if (input == VK_PAD_X) { return XINPUT_GAMEPAD_X; }							/// Button[02] = Direct(PS4): 0
	if (input == VK_PAD_Y) { return XINPUT_GAMEPAD_Y; }							/// Button[03] = Direct(PS4): A
	if (input == VK_PAD_RSHOULDER) { return XINPUT_GAMEPAD_RIGHT_SHOULDER; }	/// Button[04] = Direct(PS4): L1
	if (input == VK_PAD_LSHOULDER) { return XINPUT_GAMEPAD_LEFT_SHOULDER; }		/// Button[05] = Direct(PS4): R1
	//if (input == ) { return 4; }												/// Button[06] = Direct(PS4): L2
	//if (input == ) { return 5; }												/// Button[07] = Direct(PS4): R2
	if (input == VK_PAD_DPAD_UP) { return XINPUT_GAMEPAD_DPAD_UP; }
	if (input == VK_PAD_DPAD_DOWN) { return XINPUT_GAMEPAD_DPAD_DOWN; }
	if (input == VK_PAD_DPAD_LEFT) { return XINPUT_GAMEPAD_DPAD_LEFT; }
	if (input == VK_PAD_DPAD_RIGHT) { return XINPUT_GAMEPAD_DPAD_RIGHT; }
	if (input == VK_PAD_START) { return XINPUT_GAMEPAD_START; }	/// Button[08] = Direct(PS4): Share
	if (input == VK_PAD_BACK) { return XINPUT_GAMEPAD_BACK; }	/// Button[09] = Direct(PS4): Start
	if (input == VK_PAD_LTHUMB_PRESS) { return XINPUT_GAMEPAD_LEFT_THUMB; }	/// Button[10] = Direct(PS4): 左ステック押し
	if (input == VK_PAD_RTHUMB_PRESS) { return XINPUT_GAMEPAD_RIGHT_THUMB; }	/// Button[11] = Direct(PS4): 右ステック押し
	if (input > 11) { return input; }
	return input;
}

#pragma endregion

