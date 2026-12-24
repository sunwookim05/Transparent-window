#ifndef SYSTEM_TRANSPARENCY_INPUT_SHARE_H
#define SYSTEM_TRANSPARENCY_INPUT_SHARE_H
#include <windows.h>

#define INPUT_SHARE_NAME 256
#define INPUT_SHARE_PORT 49433
typedef struct InputShare InputShare;
typedef enum {
    SHARE_OFF, SHARE_READY, SHARE_CONNECTING, SHARE_APPROVAL,
    SHARE_CONNECTED, SHARE_FAILED
} InputShareStatus;
typedef enum {
    SHARE_OK, SHARE_NAME_INVALID, SHARE_SELF, SHARE_NOT_LOCAL,
    SHARE_NETWORK_ERROR, SHARE_IDENTITY_ERROR, SHARE_IDENTITY_CHANGED,
    SHARE_DENIED, SHARE_TIMEOUT, SHARE_PROTOCOL_ERROR, SHARE_QUEUE_FULL, SHARE_INPUT_ERROR
} InputShareError;
typedef struct {
    InputShareStatus status;
    InputShareError error;
    BOOL enabled, controlling, receiving, pendingApproval, peerOnLeft, edgeSwitching;
    BOOL recordingHotkey;
    DWORD hotkeyModifiers;
    UINT hotkeyKey;
    WCHAR localName[INPUT_SHARE_NAME], peerName[INPUT_SHARE_NAME];
    WCHAR pendingName[INPUT_SHARE_NAME], pendingAddress[64];
} InputShareSnapshot;

InputShare* InputShare_create(HWND owner, UINT notification);
void InputShare_destroy(InputShare* self);
void InputShare_snapshot(InputShare* self, InputShareSnapshot* snapshot);
void InputShare_enable(InputShare* self, BOOL enabled);
BOOL InputShare_connect(InputShare* self, const WCHAR* computer);
void InputShare_disconnect(InputShare* self);
void InputShare_return(InputShare* self);
void InputShare_setEdgeSwitching(InputShare* self, BOOL enabled);
void InputShare_rawInput(InputShare* self, HRAWINPUT input);
void InputShare_recordHotkey(InputShare* self, BOOL recording);
BOOL InputShare_isRecordingHotkey(InputShare* self);
BOOL InputShare_capturesKey(InputShare* self, UINT key);
BOOL InputShare_setHotkey(InputShare* self, DWORD modifiers, UINT key);
void InputShare_flushSettings(InputShare* self);
void InputShare_approve(InputShare* self, BOOL allow);
void InputShare_position(InputShare* self, BOOL peerOnLeft);
void InputShare_forget(InputShare* self);
void InputShare_reset(InputShare* self);
void InputShare_removeInstallation(void);
BOOL InputShare_keyboard(InputShare* self, WPARAM message, const KBDLLHOOKSTRUCT* key);
BOOL InputShare_mouse(InputShare* self, WPARAM message, const MSLLHOOKSTRUCT* mouse);
BOOL InputShare_validName(const WCHAR* name);
#endif
