// ============================================================================
// wasm/shim/Xinput.h
// XInput for the browser build: no controller is ever connected (every call
// returns ERROR_DEVICE_NOT_CONNECTED), so the input and rumble threads idle the
// way they do on a PC with no pad. The XINPUT_GAMEPAD_* values come from the
// unit shim, which regen_constants.sh checks against mingw's real header; the
// structs it only forward-declares are completed here.
// ============================================================================
#pragma once
#include <windows.h>
#include "../../tests/unit/shim/Xinput.h"
struct XINPUT_GAMEPAD { WORD wButtons; BYTE bLeftTrigger, bRightTrigger; SHORT sThumbLX, sThumbLY, sThumbRX, sThumbRY; };
struct XINPUT_STATE { DWORD dwPacketNumber; XINPUT_GAMEPAD Gamepad; };
struct XINPUT_VIBRATION { WORD wLeftMotorSpeed, wRightMotorSpeed; };
struct XINPUT_CAPABILITIES { BYTE Type, SubType; WORD Flags; XINPUT_GAMEPAD Gamepad; XINPUT_VIBRATION Vibration; };
struct XINPUT_BATTERY_INFORMATION { BYTE BatteryType, BatteryLevel; };
#ifndef XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE
#define XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE 8689
#endif
#define XUSER_MAX_COUNT 4
#define BATTERY_DEVTYPE_GAMEPAD 0
#define BATTERY_TYPE_DISCONNECTED 0
#define BATTERY_TYPE_WIRED 1
#define BATTERY_LEVEL_EMPTY 0
#define BATTERY_LEVEL_FULL 3
static inline DWORD XInputGetState(DWORD, XINPUT_STATE*) { return ERROR_DEVICE_NOT_CONNECTED; }
static inline DWORD XInputSetState(DWORD, XINPUT_VIBRATION*) { return ERROR_DEVICE_NOT_CONNECTED; }
static inline DWORD XInputGetCapabilities(DWORD, DWORD, XINPUT_CAPABILITIES*) { return ERROR_DEVICE_NOT_CONNECTED; }
static inline DWORD XInputGetBatteryInformation(DWORD, BYTE, XINPUT_BATTERY_INFORMATION*) { return ERROR_DEVICE_NOT_CONNECTED; }
