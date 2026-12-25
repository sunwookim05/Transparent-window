#ifndef SYSTEM_TRANSPARENCY_INPUT_SHARE_H
#define SYSTEM_TRANSPARENCY_INPUT_SHARE_H
#include <windows.h>

#define INPUT_SHARE_NAME 256
#define INPUT_SHARE_PORT 49433
#define INPUT_SHARE_COMPUTERS 4
typedef struct InputShare InputShare;
typedef enum { SHARE_LAYOUT_ROW, SHARE_LAYOUT_GRID } InputShareLayout;
typedef enum {
    SHARE_OFF, SHARE_READY, SHARE_CONNECTING, SHARE_APPROVAL,
    SHARE_CONNECTED, SHARE_FAILED, SHARE_RECONNECTING
} InputShareStatus;
typedef enum {
    SHARE_OK, SHARE_NAME_INVALID, SHARE_SELF, SHARE_NOT_LOCAL,
    SHARE_NETWORK_ERROR, SHARE_IDENTITY_ERROR, SHARE_IDENTITY_CHANGED,
    SHARE_DENIED, SHARE_TIMEOUT, SHARE_PROTOCOL_ERROR, SHARE_QUEUE_FULL, SHARE_INPUT_ERROR,
    SHARE_CAPACITY, SHARE_BUSY, SHARE_EDGES_DISABLED, SHARE_RECORDING_ACTIVE, SHARE_PEER_NOT_READY
} InputShareError;
typedef enum {
    SHARE_AUDIO_OFF, SHARE_AUDIO_SELECT_MAIN, SHARE_AUDIO_CONNECT_MAIN,
    SHARE_AUDIO_UPGRADE, SHARE_AUDIO_WAIT_PERMISSION, SHARE_AUDIO_OTHER_MAIN,
    SHARE_AUDIO_SENDING, SHARE_AUDIO_RECEIVING, SHARE_AUDIO_WAITING,
    SHARE_AUDIO_DEVICE_ERROR, SHARE_AUDIO_MUTED
} InputShareAudioStatus;
typedef struct {
    WCHAR name[INPUT_SHARE_NAME];
    InputShareStatus status;
    InputShareError error;
    BOOL connected, pendingApproval;
    UINT reconnectSeconds;
    BOOL clipboardSupported, textSharing, fileSharing, peerTextSharing, peerFileSharing;
    BOOL transferring;
    DWORD transferError;
    ULONGLONG transferredBytes, transferBytes, bytesPerSecond;
    WCHAR transferName[MAX_PATH];
    BOOL audioSupported, audioSharing;
    int audioVolume;
    InputShareAudioStatus audioStatus;
    HRESULT audioError;
    BOOL mediaSharing, mediaSupported;
    HRESULT mediaError;
} InputShareComputer;
typedef struct {
    InputShareStatus status;
    InputShareError error;
    BOOL enabled, controlling, receiving, pendingApproval, peerOnLeft, edgeSwitching;
    BOOL recordingHotkey;
    DWORD hotkeyModifiers;
    UINT hotkeyKey;
    WCHAR localName[INPUT_SHARE_NAME], peerName[INPUT_SHARE_NAME];
    WCHAR pendingName[INPUT_SHARE_NAME], pendingAddress[64];
    InputShareLayout layout;
    int order[INPUT_SHARE_COMPUTERS], selectedComputer, activeComputer, connectedComputers, sensitivity;
    BOOL autoReconnect;
    DWORD pendingRequestId;
    int pendingComputer;
    InputShareComputer computers[INPUT_SHARE_COMPUTERS];
    WCHAR mainComputer[INPUT_SHARE_NAME];
    BOOL isMainComputer;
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
BOOL InputShare_approveRequest(InputShare* self, DWORD request, BOOL allow);
void InputShare_position(InputShare* self, BOOL peerOnLeft);
void InputShare_forget(InputShare* self);
void InputShare_reset(InputShare* self);
void InputShare_removeInstallation(void);
BOOL InputShare_keyboard(InputShare* self, WPARAM message, const KBDLLHOOKSTRUCT* key);
BOOL InputShare_mouse(InputShare* self, WPARAM message, const MSLLHOOKSTRUCT* mouse);
BOOL InputShare_validName(const WCHAR* name);
BOOL InputShare_setComputer(InputShare* self, int computer, const WCHAR* name);
void InputShare_selectComputer(InputShare* self, int computer);
void InputShare_setLayout(InputShare* self, InputShareLayout layout);
void InputShare_swapPositions(InputShare* self, int first, int second);
void InputShare_setSensitivity(InputShare* self, int percent);
void InputShare_setAutoReconnect(InputShare* self, BOOL enabled);
void InputShare_setClipboardSharing(InputShare* self, int computer, BOOL text, BOOL files);
void InputShare_cancelTransfer(InputShare* self, int computer);
BOOL InputShare_setMainComputer(InputShare* self, int computer); /* -1 none, 0 this PC */
void InputShare_setAudioSharing(InputShare* self, int computer, BOOL enabled);
void InputShare_setAudioVolume(InputShare* self, int computer, int percent);
void InputShare_setMediaSharing(InputShare* self, int computer, BOOL enabled);
#endif
