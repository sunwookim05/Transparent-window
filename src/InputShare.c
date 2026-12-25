#define WIN32_LEAN_AND_MEAN
#define SECURITY_WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <security.h>
#include <schannel.h>
#include <wincrypt.h>
#include <ncrypt.h>
#include <stdio.h>
#include <stdlib.h>
#include <malloc.h>
#include <wchar.h>
#include <ole2.h>
#include <shlobj.h>
#include <shellapi.h>
#include <wctype.h>
#include "InputShare.h"

#ifndef SHARE_SETTINGS_KEY
#define SHARE_SETTINGS_KEY L"Software\\SystemTransparency\\InputShare"
#endif
#define SHARE_INPUT_MARK ((ULONG_PTR)0x53545043)
#define SHARE_MAGIC 0x53545043u
#define SHARE_VERSION 2u
#define SHARE_QUEUE 1024
typedef enum { SP_HELLO=1, SP_ACCEPT, SP_DENY, SP_PING, SP_TAKE, SP_GRANT,
    SP_RETURN, SP_MOVE, SP_BUTTON, SP_KEY, SP_BUSY, SP_EDGE, SP_RELEASED, SP_CLIPBOARD, SP_AUDIO, SP_MEDIA } SharePacketType;
typedef struct { DWORD magic, version, type, a, b, c, d, e; } SharePacket;
typedef struct { SLIST_ENTRY entry; SharePacket packet; } ShareQueueNode;
typedef struct { WORD scan, flags; BOOL down; } ShareHeldKey;
typedef struct ShareGroup ShareGroup;
typedef struct ClipShare ClipShare;
typedef struct ClipMessage ClipMessage;
typedef struct AudioShare AudioShare;
typedef struct AudioLink AudioLink;
typedef struct MediaShare MediaShare;
typedef struct MediaLink MediaLink;
#define SHARE_MEDIA_CAPABILITY 0x4d454431u
#define SHARE_AUDIO_CAPABILITY 0x41554431u
#define SHARE_CLIP_CAPABILITY 0x434C5031u
#define SHARE_CLIP_FRAGMENT 4096u
#define SHARE_CLIP_MAX (4u*1024u*1024u)

struct InputShare {
    volatile LONG references, enabled, closing, control, requestControl, releaseControl, disconnect;
    volatile LONG command, approval, connected, trustGeneration, edgeSwitching, saveSettings;
    HANDLE stop, abort, wake, approvalEvent, thread;
    HWND owner; UINT notification;
    SRWLOCK stateLock, trustLock;
    InputShareSnapshot snapshot;
    WCHAR target[INPUT_SHARE_NAME];
    SLIST_HEADER availablePackets, pendingPackets;
    ShareQueueNode* packetPool;
    SLIST_ENTRY* packetBatch;
    volatile LONG queueFailed;
    BOOL physicalKeys[256];
    BOOL hotkeyLatched, recordingHotkey, recordedKeys[256];
    DWORD hotkeyModifiers, recordedModifiers;
    UINT hotkeyKey, recordedKey;
    RECT screen, peerScreen;
    POINT receivedPoint, rawAbsolutePoint;
    HANDLE rawDevice;
    BOOL rawRegistered, rawAbsoluteKnown;
    volatile LONG entryY;
    ULONGLONG cooldown;
    ShareHeldKey heldKeys[256]; DWORD heldButtons;
    BOOL enteredFromLeft;
    ShareGroup* group;
    InputShare* groupRoot;
    BOOL facade, inbound;
    int linkIndex, deviceIndex, sensitivity, remainderX, remainderY;
    volatile LONG working;
    SOCKET incoming;
    WCHAR reservedName[INPUT_SHARE_NAME];
    DWORD controlToken, entrySide, physicalButtons;
    LONG edgeReported;
    volatile LONG approvalSequence;
    ClipShare* clipboard;
    volatile LONG clipboardPeer, clipboardRemoteMask, clipboardEpoch;
    SRWLOCK clipboardLock;
    ClipMessage *clipboardHead, *clipboardTail;
    DWORD clipboardQueued, clipboardOffset, clipboardMessages;
    BYTE* clipboardIncoming;
    DWORD clipboardKind,clipboardId,clipboardTotal,clipboardUsed;
    AudioShare* audio;
    AudioLink* audioLink;
    volatile LONG audioPeer;
    MediaShare* media;
    MediaLink* mediaLink;
    volatile LONG mediaPeer;
};

#include "InputShareTls.inc"

static InputShare* shareGroupCreate(InputShare* root, BOOL enabled);
static void shareGroupDestroy(InputShare* root);
static void shareGroupSnapshot(InputShare* root, InputShareSnapshot* snapshot);
static void shareGroupSave(InputShare* root);
static void shareGroupEnable(InputShare* root, BOOL enabled);
static BOOL shareGroupConnect(InputShare* root, const WCHAR* name);
static void shareGroupDisconnect(InputShare* root, BOOL all);
static void shareGroupReturn(InputShare* root);
static BOOL shareGroupClaim(InputShare* link, const WCHAR* name);
static void shareGroupPaired(InputShare* link, BOOL server);
static InputShareError shareGroupClaimControl(InputShare* link);
static void shareGroupControlOff(InputShare* link, LONG previous);
static void shareGroupGranted(InputShare* link);
static BOOL shareGroupPacket(InputShare* link, ShareTls* tls, const SharePacket* packet);
static BOOL shareGroupKeyboard(InputShare* root, WPARAM message, const KBDLLHOOKSTRUCT* key);
static BOOL shareGroupMouse(InputShare* root, WPARAM message, const MSLLHOOKSTRUCT* mouse);
static void shareGroupMotion(InputShare* root, LONG dx, LONG dy);
static DWORD WINAPI shareGroupPeerWorker(void* parameter);
static void shareGroupPosition(InputShare* root, BOOL left);
static void shareGroupForget(InputShare* root);
static void shareGroupReset(InputShare* root);
static void shareGroupApprove(InputShare* root, BOOL allow);
static BOOL shareGroupApproveRequest(InputShare* root, DWORD request, BOOL allow);
static void shareGroupConnectionChanged(InputShare* link);
static ClipShare* clipCreate(InputShare* root);
static BOOL clipAvailable(InputShare* root);
static void clipEnable(InputShare* root,BOOL enabled);
static void clipStop(InputShare* root);
static void clipFree(InputShare* root);
static void clipLinkOpened(InputShare* link);
static void clipLinkClosed(InputShare* link);
static BOOL clipWriteOne(InputShare* link,ShareTls* tls);
static BOOL clipPending(InputShare* link);
static BOOL clipReadPacket(InputShare* link,ShareTls* tls,const SharePacket* packet);
static void clipPolicyChanged(InputShare* root,int device);
static void clipSnapshot(InputShare* root,int device,InputShareComputer* computer);
static AudioShare* audioCreate(InputShare* root);
static void audioRefresh(InputShare* root,int device,BOOL policy);
static void audioStop(InputShare* root);
static void audioFree(InputShare* root);
static void audioLinkOpened(InputShare* link);
static void audioLinkClosed(InputShare* link);
static BOOL audioPending(InputShare* link);
static BOOL audioWriteOne(InputShare* link,ShareTls* tls);
static BOOL audioReadPacket(InputShare* link,ShareTls* tls,const SharePacket* packet);
static void audioSnapshot(InputShare* root,int device,InputShareComputer* computer);
static MediaShare* mediaCreate(InputShare* root);
static void mediaRefresh(InputShare* root,int device,BOOL policy);
static void mediaStop(InputShare* root);
static void mediaFree(InputShare* root);
static void mediaLinkOpened(InputShare* link);
static void mediaLinkClosed(InputShare* link);
static BOOL mediaPending(InputShare* link);
static BOOL mediaWriteOne(InputShare* link,ShareTls* tls);
static BOOL mediaReadPacket(InputShare* link,ShareTls* tls,const SharePacket* packet);
static void mediaSnapshot(InputShare* root,int device,InputShareComputer* computer);

BOOL InputShare_validName(const WCHAR* name) {
    if (!name || !*name || wcslen(name) >= INPUT_SHARE_NAME || *name == L'.' || *name == L'-') return FALSE;
    for (const WCHAR* p=name; *p; p++)
        if (!((*p >= L'A' && *p <= L'Z') || (*p >= L'a' && *p <= L'z') ||
            (*p >= L'0' && *p <= L'9') || *p == L'.' || *p == L'-' || *p == L'_' ||
            (*p >= 0x80 && *p < 0xd800) || *p >= 0xe000)) return FALSE;
    return name[wcslen(name)-1] != L'.';
}

static RECT shareScreen(void) {
    /* Low-level hook positions are physical. Query metrics in that same space
     * without changing the DPI mode of the app's settings windows. */
    typedef HANDLE (WINAPI* SetDpiProc)(HANDLE);
    SetDpiProc set=(SetDpiProc)(void*)GetProcAddress(GetModuleHandleW(L"user32.dll"),"SetThreadDpiAwarenessContext");
    HANDLE previous=set ? set((HANDLE)(INT_PTR)-4) : NULL;
    if (set && !previous) previous=set((HANDLE)(INT_PTR)-3);
    LONG x=GetSystemMetrics(SM_XVIRTUALSCREEN), y=GetSystemMetrics(SM_YVIRTUALSCREEN);
    RECT screen={x,y,x+max(1,GetSystemMetrics(SM_CXVIRTUALSCREEN)),y+max(1,GetSystemMetrics(SM_CYVIRTUALSCREEN))};
    if (set && previous) set(previous);
    return screen;
}

static DWORD shareModifier(UINT key) {
    if (key == VK_CONTROL || key == VK_LCONTROL || key == VK_RCONTROL) return MOD_CONTROL;
    if (key == VK_MENU || key == VK_LMENU || key == VK_RMENU) return MOD_ALT;
    if (key == VK_SHIFT || key == VK_LSHIFT || key == VK_RSHIFT) return MOD_SHIFT;
    if (key == VK_LWIN || key == VK_RWIN) return MOD_WIN;
    return 0;
}
static DWORD shareModifiers(InputShare* self) {
    DWORD modifiers=0;
    const UINT keys[]={VK_CONTROL,VK_LCONTROL,VK_RCONTROL,VK_MENU,VK_LMENU,VK_RMENU,VK_SHIFT,VK_LSHIFT,VK_RSHIFT,VK_LWIN,VK_RWIN};
    for (unsigned i=0;i<sizeof(keys)/sizeof(*keys);i++) if (self->physicalKeys[keys[i]]) modifiers|=shareModifier(keys[i]);
    return modifiers;
}
static BOOL shareValidHotkey(DWORD modifiers, UINT key) {
    if (!modifiers || (modifiers & ~(MOD_CONTROL|MOD_ALT|MOD_SHIFT|MOD_WIN))) return FALSE;
    if (key) return key >= 8 && key <= 255 && key != VK_ESCAPE && !shareModifier(key);
    return (modifiers & (modifiers-1)) != 0; /* At least two modifiers alone. */
}

static void shareNotify(InputShare* self) {
    if (self->group && !self->facade) { shareGroupConnectionChanged(self); shareNotify(self->groupRoot); return; }
    HWND owner = self->owner;
    if (owner && !self->closing) PostMessageW(owner,self->notification,0,0);
}

static void shareStatus(InputShare* self, InputShareStatus status, InputShareError error) {
    AcquireSRWLockExclusive(&self->stateLock);
    self->snapshot.status=status; self->snapshot.error=error;
    ReleaseSRWLockExclusive(&self->stateLock);
    shareNotify(self);
}

static void shareSave(InputShare* self) {
    if (self->group && !self->facade) return;
    InputShareSnapshot snapshot; InputShare_snapshot(self,&snapshot);
    HKEY key;
    if (RegCreateKeyExW(HKEY_CURRENT_USER,SHARE_SETTINGS_KEY,0,NULL,0,KEY_SET_VALUE,NULL,&key,NULL) != ERROR_SUCCESS) return;
    DWORD enabled=self->enabled != 0, left=snapshot.peerOnLeft != FALSE, edges=self->edgeSwitching != 0;
    RegSetValueExW(key,L"Enabled",0,REG_DWORD,(BYTE*)&enabled,sizeof(enabled));
    RegSetValueExW(key,L"PeerOnLeft",0,REG_DWORD,(BYTE*)&left,sizeof(left));
    RegSetValueExW(key,L"EdgeSwitching",0,REG_DWORD,(BYTE*)&edges,sizeof(edges));
    RegSetValueExW(key,L"HotkeyModifiers",0,REG_DWORD,(BYTE*)&self->hotkeyModifiers,sizeof(DWORD));
    RegSetValueExW(key,L"HotkeyKey",0,REG_DWORD,(BYTE*)&self->hotkeyKey,sizeof(DWORD));
    RegSetValueExW(key,L"ComputerName",0,REG_SZ,(BYTE*)snapshot.peerName,(DWORD)((wcslen(snapshot.peerName)+1)*sizeof(WCHAR)));
    RegCloseKey(key);
    if (self->facade) shareGroupSave(self);
}

static void shareSavePreferences(InputShare* self) {
    DWORD edges=self->edgeSwitching != 0;
    RegSetKeyValueW(HKEY_CURRENT_USER,SHARE_SETTINGS_KEY,L"EdgeSwitching",REG_DWORD,&edges,sizeof(edges));
    RegSetKeyValueW(HKEY_CURRENT_USER,SHARE_SETTINGS_KEY,L"HotkeyModifiers",REG_DWORD,&self->hotkeyModifiers,sizeof(DWORD));
    RegSetKeyValueW(HKEY_CURRENT_USER,SHARE_SETTINGS_KEY,L"HotkeyKey",REG_DWORD,&self->hotkeyKey,sizeof(DWORD));
    if (self->facade) shareGroupSave(self);
}

static int shareTrust(const WCHAR* name, const BYTE fingerprint[32], BOOL save) {
    HKEY key; WCHAR path[512];
    if (!InputShare_validName(name)) return -1;
    swprintf(path,512,L"%ls\\Trusted\\%ls",SHARE_SETTINGS_KEY,name);
    if (save) {
        if (RegCreateKeyExW(HKEY_CURRENT_USER,path,0,NULL,0,KEY_SET_VALUE,NULL,&key,NULL) != ERROR_SUCCESS) return -1;
        LSTATUS status=RegSetValueExW(key,L"Certificate",0,REG_BINARY,fingerprint,32);
        RegCloseKey(key); return status == ERROR_SUCCESS ? 1 : -1;
    }
    LSTATUS opened=RegOpenKeyExW(HKEY_CURRENT_USER,path,0,KEY_QUERY_VALUE,&key);
    if (opened == ERROR_FILE_NOT_FOUND) return 0;
    if (opened != ERROR_SUCCESS) return -1;
    BYTE pinned[32]; DWORD size=sizeof(pinned), type=0;
    LSTATUS result=RegQueryValueExW(key,L"Certificate",NULL,&type,pinned,&size);
    RegCloseKey(key);
    return result == ERROR_SUCCESS && type == REG_BINARY && size == 32 && !memcmp(pinned,fingerprint,32) ? 1 : -1;
}

static BOOL shareRemember(InputShare* self, const WCHAR* name, const BYTE fingerprint[32], LONG generation) {
    InputShare* owner=self->groupRoot ? self->groupRoot : self;
    AcquireSRWLockExclusive(&owner->trustLock);
    BOOL saved=self->enabled && !self->closing && !self->disconnect && self->trustGeneration == generation &&
        shareTrust(name,fingerprint,TRUE) == 1;
    ReleaseSRWLockExclusive(&owner->trustLock); return saved;
}

static BOOL shareLocalAddress(struct in_addr address) {
    DWORD host=ntohl(address.s_addr);
    if (!host || (host >> 24) == 127 || (host >> 28) >= 14) return FALSE;
    ULONG size=16384; IP_ADAPTER_ADDRESSES* adapters=malloc(size);
    if (!adapters) return FALSE;
    ULONG result=GetAdaptersAddresses(AF_INET,GAA_FLAG_SKIP_ANYCAST|GAA_FLAG_SKIP_MULTICAST|GAA_FLAG_SKIP_DNS_SERVER,NULL,adapters,&size);
    if (result == ERROR_BUFFER_OVERFLOW) {
        free(adapters); adapters=malloc(size);
        if (!adapters) return FALSE;
        result=GetAdaptersAddresses(AF_INET,GAA_FLAG_SKIP_ANYCAST|GAA_FLAG_SKIP_MULTICAST|GAA_FLAG_SKIP_DNS_SERVER,NULL,adapters,&size);
    }
    BOOL local=FALSE, own=FALSE;
    if (result == NO_ERROR) for (IP_ADAPTER_ADDRESSES* adapter=adapters;adapter;adapter=adapter->Next) {
        if (adapter->OperStatus != IfOperStatusUp || adapter->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        for (IP_ADAPTER_UNICAST_ADDRESS* item=adapter->FirstUnicastAddress;item;item=item->Next) {
            if (!item->Address.lpSockaddr || item->Address.lpSockaddr->sa_family != AF_INET) continue;
            DWORD ip=ntohl(((struct sockaddr_in*)item->Address.lpSockaddr)->sin_addr.s_addr);
            ULONG prefix=item->OnLinkPrefixLength;
            if (ip == host) own=TRUE;
            if (prefix && prefix <= 32) { DWORD mask=prefix == 32 ? MAXDWORD : MAXDWORD << (32-prefix); local |= (ip & mask) == (host & mask); }
        }
    }
    free(adapters); return local && !own;
}

static BOOL shareFirewall(BOOL add) {
#ifdef SHARE_NO_FIREWALL
    (void)add; return TRUE;
#else
    WCHAR executable[32768], system[MAX_PATH], command[33792];
    DWORD count=GetModuleFileNameW(NULL,executable,32768);
    if (!count || count >= 32768 || !GetSystemDirectoryW(system,MAX_PATH)) return FALSE;
    if (add) swprintf(command,33792,L"\"%ls\\netsh.exe\" advfirewall firewall add rule name=\"SystemTransparency PC Sharing\" dir=in action=allow program=\"%ls\" protocol=TCP localport=%d remoteip=LocalSubnet profile=private enable=yes edge=no",system,executable,INPUT_SHARE_PORT);
    else swprintf(command,33792,L"\"%ls\\netsh.exe\" advfirewall firewall delete rule name=\"SystemTransparency PC Sharing\"",system);
    STARTUPINFOW startup={.cb=sizeof(startup),.dwFlags=STARTF_USESHOWWINDOW,.wShowWindow=SW_HIDE};
    PROCESS_INFORMATION process={0};
    if (!CreateProcessW(NULL,command,NULL,NULL,FALSE,CREATE_NO_WINDOW,NULL,NULL,&startup,&process)) return FALSE;
    DWORD code=1;
    if (WaitForSingleObject(process.hProcess,5000) == WAIT_OBJECT_0) GetExitCodeProcess(process.hProcess,&code);
    CloseHandle(process.hThread); CloseHandle(process.hProcess); return code == 0;
#endif
}

static SharePacket sharePacket(SharePacketType type, LONG a, LONG b, LONG c, LONG d) {
    return (SharePacket){SHARE_MAGIC,SHARE_VERSION,(DWORD)type,(DWORD)a,(DWORD)b,(DWORD)c,(DWORD)d,0};
}

static BOOL packetWrite(ShareTls* tls, SharePacket packet) {
    DWORD* words=(DWORD*)&packet;
    for (unsigned i=0;i<sizeof(packet)/sizeof(DWORD);i++) words[i]=htonl(words[i]);
    return tlsWrite(tls,&packet,sizeof(packet));
}

static BOOL packetRead(ShareTls* tls, SharePacket* packet, ULONGLONG deadline) {
    if (!tlsRead(tls,packet,sizeof(*packet),deadline)) return FALSE;
    DWORD* words=(DWORD*)packet;
    for (unsigned i=0;i<sizeof(*packet)/sizeof(DWORD);i++) words[i]=ntohl(words[i]);
    return packet->magic == SHARE_MAGIC && packet->version == SHARE_VERSION &&
        packet->type >= SP_HELLO && packet->type <= SP_MEDIA &&
        (packet->type == SP_HELLO ? packet->e <= 15 : packet->type == SP_CLIPBOARD || packet->type == SP_MEDIA ?
            packet->e <= SHARE_CLIP_FRAGMENT && packet->d <= SHARE_CLIP_MAX && packet->c <= packet->d && packet->e <= packet->d-packet->c : packet->e == 0);
}

static BOOL initializePacketQueue(InputShare* self) {
    InitializeSListHead(&self->availablePackets); InitializeSListHead(&self->pendingPackets);
    self->packetPool=_aligned_malloc(sizeof(ShareQueueNode)*SHARE_QUEUE,MEMORY_ALLOCATION_ALIGNMENT);
    if (!self->packetPool) return FALSE;
    for (int i=0;i<SHARE_QUEUE;i++) InterlockedPushEntrySList(&self->availablePackets,&self->packetPool[i].entry);
    return TRUE;
}

static BOOL queuePacket(InputShare* self, SharePacket packet) {
    SLIST_ENTRY* entry=InterlockedPopEntrySList(&self->availablePackets);
    if (!entry) { InterlockedExchange(&self->queueFailed,1); SetEvent(self->wake); return FALSE; }
    ShareQueueNode* node=CONTAINING_RECORD(entry,ShareQueueNode,entry);
    node->packet=packet; InterlockedPushEntrySList(&self->pendingPackets,entry);
    SetEvent(self->wake); return TRUE;
}

static BOOL popPacket(InputShare* self, SharePacket* packet) {
    /* Reverse each atomic batch to preserve the UI hook's event order. */
    if (!self->packetBatch) {
        SLIST_ENTRY* entries=InterlockedFlushSList(&self->pendingPackets);
        while (entries) { SLIST_ENTRY* next=entries->Next; entries->Next=self->packetBatch; self->packetBatch=entries; entries=next; }
    }
    if (!self->packetBatch) return FALSE;
    SLIST_ENTRY* entry=self->packetBatch; self->packetBatch=entry->Next;
    *packet=CONTAINING_RECORD(entry,ShareQueueNode,entry)->packet;
    InterlockedPushEntrySList(&self->availablePackets,entry); return TRUE;
}

#ifndef SHARE_SEND_INPUT
#define SHARE_SEND_INPUT SendInput
#endif
static BOOL shareInject(INPUT input) {
    if (input.type == INPUT_MOUSE) input.mi.dwExtraInfo=SHARE_INPUT_MARK;
    else input.ki.dwExtraInfo=SHARE_INPUT_MARK;
    return SHARE_SEND_INPUT(1,&input,sizeof(input)) == 1;
}

static LONG shareAbsoluteCoordinate(LONG offset, LONG extent) {
    extent=max(1,extent); offset=max(0,min(extent-1,offset));
    /* Aim at the pixel center, including on monitors with negative origins. */
    return (LONG)min(65535,((LONGLONG)offset*65536+32768)/extent);
}

static BOOL shareWarp(RECT screen, LONG x, LONG y) {
    INPUT input={.type=INPUT_MOUSE};
    input.mi.dx=shareAbsoluteCoordinate(x-screen.left,screen.right-screen.left);
    input.mi.dy=shareAbsoluteCoordinate(y-screen.top,screen.bottom-screen.top);
    input.mi.dwFlags=MOUSEEVENTF_MOVE|MOUSEEVENTF_ABSOLUTE|MOUSEEVENTF_VIRTUALDESK;
    return shareInject(input);
}

static void shareReleaseHeld(InputShare* self) {
    for (int key=0;key<256;key++) if (self->heldKeys[key].down) {
        INPUT input={.type=INPUT_KEYBOARD};
        input.ki.wVk=(WORD)key; input.ki.wScan=self->heldKeys[key].scan;
        input.ki.dwFlags=KEYEVENTF_KEYUP | self->heldKeys[key].flags;
        shareInject(input); self->heldKeys[key].down=FALSE;
    }
    static const DWORD flags[]={MOUSEEVENTF_LEFTUP,MOUSEEVENTF_RIGHTUP,MOUSEEVENTF_MIDDLEUP,MOUSEEVENTF_XUP,MOUSEEVENTF_XUP};
    for (int i=0;i<5;i++) if (self->heldButtons & (1u<<i)) {
        INPUT input={.type=INPUT_MOUSE}; input.mi.dwFlags=flags[i]; input.mi.mouseData=i >= 3 ? (DWORD)(i-2) : 0;
        shareInject(input);
    }
    self->heldButtons=0;
}

static void shareControlOff(InputShare* self) {
    LONG previous=InterlockedExchange(&self->control,0);
    InterlockedExchange(&self->requestControl,0);
    shareReleaseHeld(self);
    self->cooldown=GetTickCount64()+700;
    if (self->group && !self->facade) { shareGroupControlOff(self,previous); shareNotify(self); return; }
    if (previous == 1) shareWarp(self->screen,self->snapshot.peerOnLeft ? self->screen.left+2 : self->screen.right-3,
        self->screen.top+(self->screen.bottom-self->screen.top)/2);
    shareNotify(self);
}

static BOOL shareApplyInput(InputShare* self, const SharePacket* packet) {
    if (self->control != 2) return FALSE;
    if (self->group && packet->d != self->controlToken) return TRUE;
    INPUT input={0};
    if (packet->type == SP_KEY) {
        if (!packet->a || packet->a > 255 || packet->b > 255 || packet->c > 3) return FALSE;
        input.type=INPUT_KEYBOARD; input.ki.wVk=(WORD)packet->a; input.ki.wScan=(WORD)packet->b;
        input.ki.dwFlags=(packet->c & 1 ? KEYEVENTF_KEYUP : 0) | (packet->c & 2 ? KEYEVENTF_EXTENDEDKEY : 0);
        if (!shareInject(input)) return FALSE;
        self->heldKeys[packet->a]=(ShareHeldKey){(WORD)packet->b,(WORD)(input.ki.dwFlags & KEYEVENTF_EXTENDEDKEY),!(packet->c & 1)};
        return TRUE;
    }
    if (packet->type != SP_BUTTON || packet->a > 6) return FALSE;
    static const DWORD down[]={MOUSEEVENTF_LEFTDOWN,MOUSEEVENTF_RIGHTDOWN,MOUSEEVENTF_MIDDLEDOWN,MOUSEEVENTF_XDOWN,MOUSEEVENTF_XDOWN};
    static const DWORD up[]={MOUSEEVENTF_LEFTUP,MOUSEEVENTF_RIGHTUP,MOUSEEVENTF_MIDDLEUP,MOUSEEVENTF_XUP,MOUSEEVENTF_XUP};
    input.type=INPUT_MOUSE;
    if (packet->a < 5) {
        if (packet->b > 1) return FALSE;
        input.mi.dwFlags=packet->b ? up[packet->a] : down[packet->a]; input.mi.mouseData=packet->a >= 3 ? packet->a-2 : 0;
        if (packet->b) self->heldButtons &= ~(1u<<packet->a); else self->heldButtons |= 1u<<packet->a;
    } else {
        if ((LONG)packet->b < -32768 || (LONG)packet->b > 32767) return FALSE;
        input.mi.dwFlags=packet->a == 5 ? MOUSEEVENTF_WHEEL : MOUSEEVENTF_HWHEEL; input.mi.mouseData=packet->b;
    }
    return shareInject(input);
}

static BOOL sharePeerCertificate(ShareTls* tls, WCHAR* name, BYTE fingerprint[32]) {
    PCCERT_CONTEXT certificate=NULL;
    if (QueryContextAttributesW(&tls->context,SECPKG_ATTR_REMOTE_CERT_CONTEXT,&certificate) != SEC_E_OK || !certificate) return FALSE;
    DWORD size=32;
    BOOL valid=CertVerifyTimeValidity(NULL,certificate->pCertInfo) == 0 &&
        CertGetNameStringW(certificate,CERT_NAME_SIMPLE_DISPLAY_TYPE,0,NULL,name,INPUT_SHARE_NAME) > 1 &&
        InputShare_validName(name) && CertGetCertificateContextProperty(certificate,CERT_SHA256_HASH_PROP_ID,fingerprint,&size) && size == 32;
    CertFreeCertificateContext(certificate); return valid;
}

static BOOL shareNameMatches(const WCHAR* entered, const WCHAR* certified) {
    if (!lstrcmpiW(entered,certified)) return TRUE;
    const WCHAR* dot=wcschr(entered,L'.');
    return dot && (size_t)(dot-entered) == wcslen(certified) && !_wcsnicmp(entered,certified,(size_t)(dot-entered));
}

static BOOL sharePair(InputShare* self, ShareTls* tls, BOOL server, const WCHAR* target, const WCHAR* address) {
    if (!self->enabled || self->disconnect || self->closing) return FALSE;
    LONG generation=self->trustGeneration;
    WCHAR name[INPUT_SHARE_NAME]={0}; BYTE fingerprint[32];
    if (!sharePeerCertificate(tls,name,fingerprint) || !lstrcmpiW(name,self->snapshot.localName) ||
        (!server && !shareNameMatches(target,name))) { shareStatus(self,SHARE_FAILED,SHARE_IDENTITY_ERROR); return FALSE; }
    if (self->group && !shareGroupClaim(self,name)) { packetWrite(tls,sharePacket(SP_DENY,SHARE_CAPACITY,0,0,0)); shareStatus(self,SHARE_FAILED,SHARE_CAPACITY); return FALSE; }
    int trusted=shareTrust(name,fingerprint,FALSE);
    if (trusted < 0) { shareStatus(self,SHARE_FAILED,SHARE_IDENTITY_CHANGED); return FALSE; }
    if (server && !trusted) {
        ResetEvent(self->approvalEvent); InterlockedExchange(&self->approval,0);
        AcquireSRWLockExclusive(&self->stateLock);
        self->snapshot.pendingApproval=TRUE;
        DWORD sequence=(DWORD)InterlockedIncrement(&self->approvalSequence);
        self->snapshot.pendingRequestId=self->group ? sequence*4u+(DWORD)self->linkIndex+1u : sequence;
        lstrcpynW(self->snapshot.pendingName,name,INPUT_SHARE_NAME);
        lstrcpynW(self->snapshot.pendingAddress,address,64);
        ReleaseSRWLockExclusive(&self->stateLock);
        shareStatus(self,SHARE_APPROVAL,SHARE_OK);
        HANDLE events[]={self->stop,self->approvalEvent,self->wake};
        ULONGLONG deadline=GetTickCount64()+45000;
        while (!shareStopped(self->stop) && self->enabled && !self->disconnect && !self->approval && GetTickCount64() < deadline)
            WaitForMultipleObjects(3,events,FALSE,250);
        AcquireSRWLockExclusive(&self->stateLock); self->snapshot.pendingApproval=FALSE; ReleaseSRWLockExclusive(&self->stateLock);
        if (self->approval != 1 || !self->enabled || self->disconnect || shareStopped(self->stop)) {
            packetWrite(tls,sharePacket(SP_DENY,0,0,0,0)); shareStatus(self,SHARE_FAILED,SHARE_DENIED); return FALSE;
        }
        if (!shareRemember(self,name,fingerprint,generation)) { shareStatus(self,SHARE_FAILED,SHARE_IDENTITY_ERROR); return FALSE; }
    }
    if (server) {
        self->clipboardPeer=FALSE;
        BOOL capable=clipAvailable(self->groupRoot);
        self->audioPeer=FALSE;
        BOOL audioCapable=self->groupRoot && self->groupRoot->audio;
        self->mediaPeer=FALSE;
        BOOL mediaCapable=self->groupRoot && self->groupRoot->media;
        if (!packetWrite(tls,sharePacket(SP_ACCEPT,capable ? SHARE_CLIP_CAPABILITY : 0,audioCapable ? SHARE_AUDIO_CAPABILITY : 0,mediaCapable ? SHARE_MEDIA_CAPABILITY : 0,0))) return FALSE;
    } else {
        SharePacket answer;
        if (!packetRead(tls,&answer,GetTickCount64()+50000)) { shareStatus(self,SHARE_FAILED,SHARE_PROTOCOL_ERROR); return FALSE; }
        if (answer.type != SP_ACCEPT) { shareStatus(self,SHARE_FAILED,answer.a == SHARE_CAPACITY ? SHARE_CAPACITY : SHARE_DENIED); return FALSE; }
        self->clipboardPeer=answer.a == SHARE_CLIP_CAPABILITY && clipAvailable(self->groupRoot);
        self->audioPeer=answer.b == SHARE_AUDIO_CAPABILITY && self->groupRoot && self->groupRoot->audio;
        self->mediaPeer=answer.c == SHARE_MEDIA_CAPABILITY && self->groupRoot && self->groupRoot->media;
        if (!self->enabled || self->disconnect || self->closing) return FALSE;
        if (!trusted && !shareRemember(self,name,fingerprint,generation)) { shareStatus(self,SHARE_FAILED,SHARE_IDENTITY_ERROR); return FALSE; }
    }
    if (!self->enabled || self->disconnect || self->closing || self->trustGeneration != generation) return FALSE;
    AcquireSRWLockExclusive(&self->stateLock);
    lstrcpynW(self->snapshot.peerName,name,INPUT_SHARE_NAME);
    ReleaseSRWLockExclusive(&self->stateLock);
    if (self->group) shareGroupPaired(self,server);
    return TRUE;
}

static BOOL shareBeginSending(InputShare* self, ShareTls* tls) {
    /* Cursor positions in WH_MOUSE_LL are not hardware movement deltas.
     * Raw Input supplies motion even while legacy movement is swallowed. */
    self->rawAbsoluteKnown=FALSE;
    if (self->releaseControl || !self->requestControl || self->disconnect || !self->enabled || !self->edgeSwitching) return TRUE;
    for (int key=8;key<256;key++) if (self->physicalKeys[key] || (!self->group && (GetAsyncKeyState(key) & 0x8000))) {
        self->physicalKeys[key]=TRUE;
        DWORD scan=MapVirtualKeyW((UINT)key,MAPVK_VK_TO_VSC_EX);
        DWORD flags=(scan & 0xff00) == 0xe000 ? 2 : 0;
        if (!packetWrite(tls,sharePacket(SP_KEY,key,scan & 0xff,flags,(LONG)self->controlToken))) return FALSE;
        INPUT release={.type=INPUT_KEYBOARD}; release.ki.wVk=(WORD)key;
        release.ki.dwFlags=KEYEVENTF_KEYUP | (flags ? KEYEVENTF_EXTENDEDKEY : 0);
        shareInject(release);
    }
    static const int buttonKeys[]={VK_LBUTTON,VK_RBUTTON,VK_MBUTTON,VK_XBUTTON1,VK_XBUTTON2};
    static const DWORD releases[]={MOUSEEVENTF_LEFTUP,MOUSEEVENTF_RIGHTUP,MOUSEEVENTF_MIDDLEUP,MOUSEEVENTF_XUP,MOUSEEVENTF_XUP};
    for (int i=0;i<5;i++) if (self->group ? (self->physicalButtons & (1u<<i)) != 0 : (GetAsyncKeyState(buttonKeys[i]) & 0x8000) != 0) {
        if (!packetWrite(tls,sharePacket(SP_BUTTON,i,0,0,(LONG)self->controlToken))) return FALSE;
        INPUT release={.type=INPUT_MOUSE}; release.mi.dwFlags=releases[i]; release.mi.mouseData=i >= 3 ? (DWORD)(i-2) : 0;
        shareInject(release);
    }
    if (self->releaseControl || !self->requestControl || self->disconnect || !self->enabled || !self->edgeSwitching) return TRUE;
    InterlockedExchange(&self->requestControl,0);
    InterlockedExchange(&self->control,1);
    if (self->group) shareGroupGranted(self);
    shareNotify(self); return TRUE;
}

static BOOL shareHandlePacket(InputShare* self, ShareTls* tls, const SharePacket* packet) {
    if (packet->type == SP_CLIPBOARD) return self->clipboardPeer && clipReadPacket(self,tls,packet);
    if (packet->type == SP_AUDIO) return self->audioPeer && audioReadPacket(self,tls,packet);
    if (packet->type == SP_MEDIA) return self->mediaPeer && mediaReadPacket(self,tls,packet);
    if (self->group) return shareGroupPacket(self,tls,packet);
    switch (packet->type) {
        case SP_PING: return TRUE;
        case SP_TAKE:
            if (packet->a > 65535 || packet->b > 1) return FALSE;
            if (!self->edgeSwitching || self->control || self->requestControl) return packetWrite(tls,sharePacket(SP_BUSY,0,0,0,0));
            self->enteredFromLeft=!packet->b;
            shareReleaseHeld(self);
            self->receivedPoint=(POINT){self->enteredFromLeft ? self->screen.left+2 : self->screen.right-3,
                self->screen.top+(LONG)((LONGLONG)packet->a*(self->screen.bottom-self->screen.top-1)/65535)};
            if (!shareWarp(self->screen,self->receivedPoint.x,self->receivedPoint.y)) return FALSE;
            InterlockedExchange(&self->control,2); shareNotify(self);
            return packetWrite(tls,sharePacket(SP_GRANT,0,0,0,0));
        case SP_GRANT:
            if (!self->requestControl && !self->control) return packetWrite(tls,sharePacket(SP_RETURN,32768,0,0,0));
            return self->requestControl && !self->control && shareBeginSending(self,tls);
        case SP_BUSY:
            InterlockedExchange(&self->requestControl,0); self->cooldown=GetTickCount64()+700; return TRUE;
        case SP_RETURN: {
            BOOL wasSending=self->control == 1;
            shareControlOff(self);
            if (wasSending && packet->a <= 65535)
                shareWarp(self->screen,self->snapshot.peerOnLeft ? self->screen.left+2 : self->screen.right-3,
                    self->screen.top+(LONG)((LONGLONG)packet->a*(self->screen.bottom-self->screen.top-1)/65535));
            return TRUE;
        }
        case SP_MOVE: {
            LONG dx=(LONG)packet->a, dy=(LONG)packet->b;
            if (dx < -1048576 || dx > 1048576 || dy < -1048576 || dy > 1048576) return FALSE;
            if (self->control != 2) return TRUE; /* A return may cross in-flight input. */
            /* SendInput is queued. Reading GetCursorPos here can return the
             * position before earlier packets, losing or reversing movement. */
            LONG x=(LONG)max(self->screen.left,min((LONGLONG)self->screen.right-1,(LONGLONG)self->receivedPoint.x+dx));
            LONG y=(LONG)max(self->screen.top,min((LONGLONG)self->screen.bottom-1,(LONGLONG)self->receivedPoint.y+dy));
            self->receivedPoint=(POINT){x,y};
            if ((self->enteredFromLeft && x == self->screen.left && dx < 0) ||
                    (!self->enteredFromLeft && x == self->screen.right-1 && dx > 0)) {
                LONG normalized=(LONG)((LONGLONG)(y-self->screen.top)*65535/max(1,self->screen.bottom-self->screen.top-1));
                shareControlOff(self);
                return packetWrite(tls,sharePacket(SP_RETURN,normalized,0,0,0));
            }
            return shareWarp(self->screen,x,y);
        }
        case SP_BUTTON: case SP_KEY:
            return self->control != 2 || shareApplyInput(self,packet);
        default: return FALSE;
    }
}

static InputShareError shareSession(InputShare* self, ShareTls* tls, BOOL server) {
    self->screen=shareScreen();
    SharePacket hello=sharePacket(SP_HELLO,self->screen.left,self->screen.top,
        self->screen.right-self->screen.left,self->screen.bottom-self->screen.top), peer;
    hello.e=(self->snapshot.peerOnLeft != FALSE) | (!server && self->clipboardPeer ? 2u : 0u) | (!server && self->audioPeer ? 4u : 0u) | (!server && self->mediaPeer ? 8u : 0u);
    if (!packetWrite(tls,hello) || !packetRead(tls,&peer,GetTickCount64()+5000) || peer.type != SP_HELLO ||
            !peer.c || !peer.d || peer.c > 1048576 || peer.d > 1048576 ||
            (LONG)peer.a < -1048576 || (LONG)peer.a > 1048576 || (LONG)peer.b < -1048576 || (LONG)peer.b > 1048576)
        return SHARE_PROTOCOL_ERROR;
    if (server) {
        AcquireSRWLockExclusive(&self->stateLock); self->snapshot.peerOnLeft=!(peer.e&1); ReleaseSRWLockExclusive(&self->stateLock);
        self->clipboardPeer=(peer.e&2) != 0 && clipAvailable(self->groupRoot);
        self->audioPeer=(peer.e&4) != 0 && self->groupRoot && self->groupRoot->audio;
        self->mediaPeer=(peer.e&8) != 0 && self->groupRoot && self->groupRoot->media;
    }
    self->peerScreen=(RECT){(LONG)peer.a,(LONG)peer.b,(LONG)peer.a+(LONG)peer.c,(LONG)peer.b+(LONG)peer.d};
    WSAEVENT network=WSACreateEvent();
    if (network == WSA_INVALID_EVENT || WSAEventSelect(tls->socket,network,FD_READ|FD_CLOSE) == SOCKET_ERROR) {
        if (network != WSA_INVALID_EVENT) WSACloseEvent(network);
        return SHARE_NETWORK_ERROR;
    }
    SharePacket discarded; while (popPacket(self,&discarded)) { }
    InterlockedExchange(&self->queueFailed,0); InterlockedExchange(&self->connected,1);
    clipLinkOpened(self);
    audioLinkOpened(self);
    mediaLinkOpened(self);
    self->cooldown=GetTickCount64()+700;
    shareStatus(self,SHARE_CONNECTED,SHARE_OK); shareSave(self);
    ULONGLONG lastReceived=GetTickCount64(), lastPing=lastReceived;
    InputShareError error=SHARE_OK;
    while (self->enabled && !self->disconnect && !shareStopped(self->stop)) {
        InputShare_flushSettings(self);
        if (self->queueFailed) { error=SHARE_QUEUE_FULL; break; }
        if (InterlockedExchange(&self->releaseControl,0)) {
            shareControlOff(self);
            if (!packetWrite(tls,sharePacket(SP_RETURN,32768,0,0,(LONG)self->controlToken))) { error=SHARE_NETWORK_ERROR; break; }
        }
        SharePacket packet;
        int sent=0;
        while (sent++ < 128 && popPacket(self,&packet))
            if (((packet.type == SP_MOVE || packet.type == SP_BUTTON || packet.type == SP_KEY) && self->control != 1) ||
                    (packet.type == SP_TAKE && (!self->requestControl || self->control))) continue;
            else if (!packetWrite(tls,packet)) { error=SHARE_NETWORK_ERROR; break; }
            else if (self->group && packet.type == SP_RETURN && packet.b == 1) InterlockedExchange(&self->control,0);
        if (error) break;
        if (!audioWriteOne(self,tls) || !mediaWriteOne(self,tls) || !clipWriteOne(self,tls)) { error=SHARE_NETWORK_ERROR; break; }
        ULONGLONG now=GetTickCount64();
        if (now-lastReceived > 6000) { error=SHARE_TIMEOUT; break; }
        if (now-lastPing >= 1000) {
            if (!packetWrite(tls,sharePacket(SP_PING,0,0,0,0))) { error=SHARE_NETWORK_ERROR; break; }
            lastPing=now;
        }
        fd_set readable; FD_ZERO(&readable); FD_SET(tls->socket,&readable);
        struct timeval immediate={0,0};
        if (tls->plainOffset < tls->plainCount || tls->encryptedCount || select(0,&readable,NULL,NULL,&immediate) > 0) {
            if (!packetRead(tls,&packet,GetTickCount64()+2000)) { error=SHARE_NETWORK_ERROR; break; }
            lastReceived=GetTickCount64();
            if (!shareHandlePacket(self,tls,&packet)) { error=SHARE_PROTOCOL_ERROR; break; }
            continue;
        }
        HANDLE events[]={self->stop,self->wake,network};
        if (self->packetBatch || QueryDepthSList(&self->pendingPackets) || audioPending(self) || mediaPending(self) || clipPending(self)) continue;
        DWORD result=WaitForMultipleObjects(3,events,FALSE,1000);
        if (result == WAIT_OBJECT_0+2) {
            WSANETWORKEVENTS occurred;
            if (WSAEnumNetworkEvents(tls->socket,network,&occurred) == SOCKET_ERROR || (occurred.lNetworkEvents & FD_CLOSE)) {
                error=SHARE_NETWORK_ERROR; break;
            }
        }
    }
    WSAEventSelect(tls->socket,NULL,0); WSACloseEvent(network);
    InterlockedExchange(&self->connected,0); mediaLinkClosed(self); audioLinkClosed(self); clipLinkClosed(self); shareControlOff(self);
    return error;
}

#ifndef SHARE_CONNECT_RESOLVE
#define SHARE_CONNECT_RESOLVE GetAddrInfoW
#endif
#ifndef SHARE_CONNECT_LOCAL_ADDRESS
#define SHARE_CONNECT_LOCAL_ADDRESS shareLocalAddress
#endif
static SOCKET shareConnectSocket(InputShare* self, const WCHAR* target, InputShareError* error) {
    ADDRINFOW hints={0}, *addresses=NULL;
    hints.ai_family=AF_INET; hints.ai_socktype=SOCK_STREAM; hints.ai_protocol=IPPROTO_TCP;
    WCHAR port[16]; swprintf(port,16,L"%d",INPUT_SHARE_PORT);
    if (SHARE_CONNECT_RESOLVE(target,port,&hints,&addresses)) { *error=SHARE_NETWORK_ERROR; return INVALID_SOCKET; }
    SOCKET connected=INVALID_SOCKET; *error=SHARE_NOT_LOCAL;
    for (ADDRINFOW* item=addresses;item && !shareStopped(self->stop) && self->enabled;item=item->ai_next) {
        if (item->ai_addrlen < sizeof(struct sockaddr_in) || !SHARE_CONNECT_LOCAL_ADDRESS(((struct sockaddr_in*)item->ai_addr)->sin_addr)) continue;
        *error=SHARE_NETWORK_ERROR;
        SOCKET socket=WSASocketW(AF_INET,SOCK_STREAM,IPPROTO_TCP,NULL,0,WSA_FLAG_NO_HANDLE_INHERIT);
        if (socket == INVALID_SOCKET) continue;
        u_long nonblocking=1; ioctlsocket(socket,FIONBIO,&nonblocking);
        int result=connect(socket,item->ai_addr,(int)item->ai_addrlen);
        if (result == 0 || (WSAGetLastError() == WSAEWOULDBLOCK && socketWait(socket,TRUE,self->abort,GetTickCount64()+5000))) {
            int status=1, size=sizeof(status);
            if (!getsockopt(socket,SOL_SOCKET,SO_ERROR,(char*)&status,&size) && !status) { connected=socket; *error=SHARE_OK; break; }
        }
        closesocket(socket);
    }
    FreeAddrInfoW(addresses); return connected;
}

static SOCKET shareListen(void) {
    SOCKET socket=WSASocketW(AF_INET,SOCK_STREAM,IPPROTO_TCP,NULL,0,WSA_FLAG_NO_HANDLE_INHERIT);
    if (socket == INVALID_SOCKET) return socket;
    BOOL exclusive=TRUE;
    setsockopt(socket,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,(const char*)&exclusive,sizeof(exclusive));
    struct sockaddr_in address={.sin_family=AF_INET,.sin_port=htons(INPUT_SHARE_PORT),.sin_addr={.s_addr=INADDR_ANY}};
    if (bind(socket,(struct sockaddr*)&address,sizeof(address)) == SOCKET_ERROR || listen(socket,4) == SOCKET_ERROR) {
        closesocket(socket); return INVALID_SOCKET;
    }
    return socket;
}

static void shareReleaseReference(InputShare* self) {
    if (InterlockedDecrement(&self->references)) return;
    InputShare* root=self->groupRoot;
    if (self->thread) CloseHandle(self->thread);
    CloseHandle(self->stop); CloseHandle(self->abort); CloseHandle(self->wake); CloseHandle(self->approvalEvent);
    _aligned_free(self->packetPool);
    if (self->facade) { mediaFree(self); audioFree(self); clipFree(self); }
    if (self->facade) free(self->group);
    SecureZeroMemory(self,sizeof(*self)); free(self);
    if (root) shareReleaseReference(root);
}

static DWORD WINAPI shareWorker(void* parameter) {
    InputShare* self=parameter;
    if (self->group) return shareGroupPeerWorker(self);
    WSADATA winsock;
    if (WSAStartup(MAKEWORD(2,2),&winsock)) { shareStatus(self,SHARE_FAILED,SHARE_NETWORK_ERROR); shareReleaseReference(self); return 0; }
    SOCKET listener=INVALID_SOCKET; ShareIdentity identity={0};
    WSAEVENT acceptEvent=WSACreateEvent(); BOOL firewall=FALSE;
    while (!shareStopped(self->stop)) {
        InputShare_flushSettings(self);
        if (!self->enabled) {
            if (listener != INVALID_SOCKET) { closesocket(listener); listener=INVALID_SOCKET; }
            identityClose(&identity);
            if (firewall) { shareFirewall(FALSE); firewall=FALSE; }
            shareStatus(self,SHARE_OFF,SHARE_OK);
            HANDLE events[]={self->stop,self->wake}; WaitForMultipleObjects(2,events,FALSE,INFINITE); continue;
        }
        if (!identity.certificate && !identityOpen(&identity,self->snapshot.localName,FALSE)) {
            shareStatus(self,SHARE_FAILED,SHARE_IDENTITY_ERROR);
            HANDLE events[]={self->stop,self->wake}; WaitForMultipleObjects(2,events,FALSE,INFINITE); continue;
        }
        if (listener == INVALID_SOCKET) {
            listener=shareListen();
            if (listener == INVALID_SOCKET || acceptEvent == WSA_INVALID_EVENT ||
                    WSAEventSelect(listener,acceptEvent,FD_ACCEPT) == SOCKET_ERROR) {
                if (listener != INVALID_SOCKET) { closesocket(listener); listener=INVALID_SOCKET; }
                shareStatus(self,SHARE_FAILED,SHARE_NETWORK_ERROR);
                HANDLE events[]={self->stop,self->wake}; WaitForMultipleObjects(2,events,FALSE,INFINITE); continue;
            }
            if (!firewall) firewall=shareFirewall(TRUE);
            shareStatus(self,SHARE_READY,SHARE_OK);
        }
        SOCKET socket=INVALID_SOCKET; BOOL server=FALSE; WCHAR target[INPUT_SHARE_NAME]={0}, address[64]={0};
        if (InterlockedExchange(&self->command,0)) {
            AcquireSRWLockShared(&self->stateLock); lstrcpynW(target,self->target,INPUT_SHARE_NAME); ReleaseSRWLockShared(&self->stateLock);
            InputShareError error=SHARE_OK;
            InterlockedExchange(&self->disconnect,0);
            ResetEvent(self->abort);
            shareStatus(self,SHARE_CONNECTING,SHARE_OK);
            socket=shareConnectSocket(self,target,&error);
            if (socket == INVALID_SOCKET) { shareStatus(self,SHARE_FAILED,error); continue; }
        } else {
            HANDLE events[]={self->stop,self->wake,acceptEvent};
            DWORD result=WaitForMultipleObjects(3,events,FALSE,INFINITE);
            if (result != WAIT_OBJECT_0+2) continue;
            WSANETWORKEVENTS occurred; WSAEnumNetworkEvents(listener,acceptEvent,&occurred);
            struct sockaddr_in peer={0}; int size=sizeof(peer);
            socket=accept(listener,(struct sockaddr*)&peer,&size);
            if (socket == INVALID_SOCKET) continue;
            if (!shareLocalAddress(peer.sin_addr)) { closesocket(socket); continue; }
            InetNtopW(AF_INET,&peer.sin_addr,address,64);
            server=TRUE; InterlockedExchange(&self->disconnect,0);
            ResetEvent(self->abort);
        }
        BOOL delay=FALSE;
        ShareTls* tls=calloc(1,sizeof(*tls));
        if (!tls) { closesocket(socket); shareStatus(self,SHARE_FAILED,SHARE_NETWORK_ERROR); continue; }
        tls->socket=socket; tls->stop=self->abort;
        u_long nonblocking=1; ioctlsocket(socket,FIONBIO,&nonblocking);
        BOOL noDelay=TRUE; setsockopt(socket,IPPROTO_TCP,TCP_NODELAY,(char*)&noDelay,sizeof(noDelay));
        if (!tlsHandshake(tls,&identity,server,target)) { shareStatus(self,SHARE_FAILED,SHARE_IDENTITY_ERROR); delay=server; }
        else if (sharePair(self,tls,server,target,address)) {
            InputShareError error=shareSession(self,tls,server);
            if (self->enabled) shareStatus(self,error ? SHARE_FAILED : SHARE_READY,error);
        } else delay=server;
        InterlockedExchange(&self->connected,0); shareControlOff(self);
        AcquireSRWLockExclusive(&self->stateLock); self->snapshot.pendingApproval=FALSE; ReleaseSRWLockExclusive(&self->stateLock);
        tlsClose(tls); free(tls);
        if (delay) WaitForSingleObject(self->stop,1000);
    }
    if (listener != INVALID_SOCKET) closesocket(listener);
    if (acceptEvent != WSA_INVALID_EVENT) WSACloseEvent(acceptEvent);
    identityClose(&identity); WSACleanup(); shareReleaseReference(self); return 0;
}

static InputShare* shareCreatePeer(HWND owner, UINT notification, BOOL loadSettings) {
    InputShare* self=calloc(1,sizeof(*self)); if (!self) return NULL;
    self->references=1; self->owner=owner; self->notification=notification; self->screen=shareScreen(); self->edgeSwitching=TRUE;
    self->hotkeyModifiers=MOD_CONTROL|MOD_ALT|MOD_WIN;
    self->sensitivity=100; self->incoming=INVALID_SOCKET; self->deviceIndex=-1;
    self->stop=CreateEventW(NULL,TRUE,FALSE,NULL); self->wake=CreateEventW(NULL,FALSE,FALSE,NULL);
    self->abort=CreateEventW(NULL,TRUE,FALSE,NULL);
    self->approvalEvent=CreateEventW(NULL,FALSE,FALSE,NULL);
    if (!self->stop || !self->abort || !self->wake || !self->approvalEvent || !initializePacketQueue(self)) {
        if (self->stop) CloseHandle(self->stop);
        if (self->wake) CloseHandle(self->wake);
        if (self->abort) CloseHandle(self->abort);
        if (self->approvalEvent) CloseHandle(self->approvalEvent);
        _aligned_free(self->packetPool);
        free(self); return NULL;
    }
    DWORD nameSize=INPUT_SHARE_NAME;
    GetComputerNameExW(ComputerNameDnsHostname,self->snapshot.localName,&nameSize);
    HKEY key; BOOL enabled=FALSE;
    if (loadSettings && RegOpenKeyExW(HKEY_CURRENT_USER,SHARE_SETTINGS_KEY,0,KEY_QUERY_VALUE,&key) == ERROR_SUCCESS) {
        DWORD type=0,size=sizeof(DWORD), value=0;
        if (RegQueryValueExW(key,L"Enabled",NULL,&type,(BYTE*)&value,&size) == ERROR_SUCCESS && type == REG_DWORD && size == 4 && value == 1) enabled=TRUE;
        size=sizeof(DWORD); value=0;
        if (RegQueryValueExW(key,L"PeerOnLeft",NULL,&type,(BYTE*)&value,&size) == ERROR_SUCCESS && type == REG_DWORD && size == 4 && value == 1) self->snapshot.peerOnLeft=TRUE;
        size=sizeof(DWORD); value=1;
        if (RegQueryValueExW(key,L"EdgeSwitching",NULL,&type,(BYTE*)&value,&size) == ERROR_SUCCESS && type == REG_DWORD && size == 4 && value <= 1) self->edgeSwitching=(LONG)value;
        DWORD modifiers=0,hotkey=0; size=sizeof(DWORD);
        if (RegQueryValueExW(key,L"HotkeyModifiers",NULL,&type,(BYTE*)&modifiers,&size) == ERROR_SUCCESS && type == REG_DWORD && size == 4) {
            size=sizeof(DWORD);
            if (RegQueryValueExW(key,L"HotkeyKey",NULL,&type,(BYTE*)&hotkey,&size) == ERROR_SUCCESS && type == REG_DWORD && size == 4 && shareValidHotkey(modifiers,hotkey)) {
                self->hotkeyModifiers=modifiers; self->hotkeyKey=hotkey;
            }
        }
        WCHAR name[INPUT_SHARE_NAME]={0}; size=sizeof(name);
        if (RegQueryValueExW(key,L"ComputerName",NULL,&type,(BYTE*)name,&size) == ERROR_SUCCESS && type == REG_SZ && size >= 2 && size <= sizeof(name) && name[size/2-1] == 0 && InputShare_validName(name))
            lstrcpynW(self->snapshot.peerName,name,INPUT_SHARE_NAME);
        RegCloseKey(key);
    }
    self->snapshot.status=SHARE_OFF;
    self->enabled=enabled;
    return self;
}

InputShare* InputShare_create(HWND owner, UINT notification) {
    InputShare* root=shareCreatePeer(owner,notification,TRUE);
    return root ? shareGroupCreate(root,root->enabled != 0) : NULL;
}

void InputShare_destroy(InputShare* self) {
    if (!self) return;
    InputShare_flushSettings(self);
    if (self->rawRegistered) {
        RAWINPUTDEVICE device={1,2,RIDEV_REMOVE,NULL}; RegisterRawInputDevices(&device,1,sizeof(device));
        self->rawRegistered=FALSE;
    }
    InterlockedExchange(&self->closing,1); InterlockedExchange(&self->enabled,0);
    self->owner=NULL; SetEvent(self->stop); SetEvent(self->abort); SetEvent(self->wake); SetEvent(self->approvalEvent);
    if (self->facade) { mediaStop(self); audioStop(self); clipStop(self); }
    if (self->facade) shareGroupDestroy(self);
    if (self->thread) WaitForSingleObject(self->thread,3000);
    shareReleaseReference(self);
}

void InputShare_snapshot(InputShare* self, InputShareSnapshot* snapshot) {
    memset(snapshot,0,sizeof(*snapshot));
    for (int i=0;i<4;i++) snapshot->order[i]=i;
    snapshot->selectedComputer=1; snapshot->sensitivity=100; snapshot->connectedComputers=1; snapshot->autoReconnect=TRUE;
    if (!self) return;
    if (self->facade) { shareGroupSnapshot(self,snapshot); return; }
    AcquireSRWLockShared(&self->stateLock); *snapshot=self->snapshot; ReleaseSRWLockShared(&self->stateLock);
    snapshot->enabled=self->enabled != 0; snapshot->controlling=self->control == 1; snapshot->receiving=self->control == 2;
    snapshot->edgeSwitching=self->edgeSwitching != 0;
    snapshot->hotkeyModifiers=self->hotkeyModifiers; snapshot->hotkeyKey=self->hotkeyKey;
    snapshot->recordingHotkey=self->recordingHotkey;
    snapshot->sensitivity=self->sensitivity >= 25 ? self->sensitivity : 100;
    for (int i=0;i<4;i++) snapshot->order[i]=i;
    snapshot->selectedComputer=1; snapshot->connectedComputers=self->connected ? 2 : 1;
    snapshot->activeComputer=self->control == 1 ? 1 : 0;
    lstrcpynW(snapshot->computers[0].name,snapshot->localName,INPUT_SHARE_NAME); snapshot->computers[0].connected=TRUE;
    lstrcpynW(snapshot->computers[1].name,snapshot->peerName,INPUT_SHARE_NAME); snapshot->computers[1].connected=self->connected != 0;
}

void InputShare_enable(InputShare* self, BOOL enabled) {
    if (!self || self->closing) return;
    if (enabled && self->owner && !self->rawRegistered) {
        RAWINPUTDEVICE device={1,2,RIDEV_INPUTSINK,self->owner};
        if (!RegisterRawInputDevices(&device,1,sizeof(device))) {
            InterlockedExchange(&self->enabled,0);
            shareStatus(self,SHARE_FAILED,SHARE_INPUT_ERROR); return;
        }
        self->rawRegistered=TRUE;
    }
    if (!enabled && self->rawRegistered) {
        RAWINPUTDEVICE device={1,2,RIDEV_REMOVE,NULL}; RegisterRawInputDevices(&device,1,sizeof(device));
        self->rawRegistered=FALSE;
    }
    InterlockedExchange(&self->enabled,enabled != FALSE);
    if (self->facade) { shareGroupEnable(self,enabled); return; }
    if (enabled && !self->thread) {
        InterlockedIncrement(&self->references);
        self->thread=CreateThread(NULL,0,shareWorker,self,0,NULL);
        if (!self->thread) { InterlockedDecrement(&self->references); InterlockedExchange(&self->enabled,0); shareStatus(self,SHARE_FAILED,SHARE_NETWORK_ERROR); }
    }
    if (!enabled) { InterlockedExchange(&self->disconnect,1); SetEvent(self->abort); }
    shareSave(self); SetEvent(self->wake); shareNotify(self);
}

BOOL InputShare_connect(InputShare* self, const WCHAR* computer) {
    if (self && self->facade) return shareGroupConnect(self,computer);
    if (!self || !InputShare_validName(computer)) { if (self) shareStatus(self,SHARE_FAILED,SHARE_NAME_INVALID); return FALSE; }
    if (shareNameMatches(computer,self->snapshot.localName)) { shareStatus(self,SHARE_FAILED,SHARE_SELF); return FALSE; }
    if (self->connected || self->snapshot.pendingApproval) InputShare_disconnect(self);
    AcquireSRWLockExclusive(&self->stateLock);
    lstrcpynW(self->target,computer,INPUT_SHARE_NAME); lstrcpynW(self->snapshot.peerName,computer,INPUT_SHARE_NAME);
    ReleaseSRWLockExclusive(&self->stateLock);
    InputShare_enable(self,TRUE); if (!self->enabled) return FALSE;
    shareStatus(self,SHARE_CONNECTING,SHARE_OK);
    InterlockedExchange(&self->command,1); SetEvent(self->wake); return TRUE;
}

void InputShare_disconnect(InputShare* self) {
    if (!self) return;
    if (self->facade) { shareGroupDisconnect(self,FALSE); return; }
    InterlockedExchange(&self->command,0); InterlockedExchange(&self->disconnect,1); SetEvent(self->abort); SetEvent(self->wake);
}
void InputShare_return(InputShare* self) {
    if (self && self->facade) { shareGroupReturn(self); return; }
    if (!self || (!self->connected && !self->requestControl && !self->control)) return;
    /* Let physical input return locally even if the network worker is waiting
     * for a stalled socket. The worker releases the peer's held input next. */
    InterlockedExchange(&self->control,0); InterlockedExchange(&self->requestControl,0);
    self->cooldown=GetTickCount64()+700;
    InterlockedExchange(&self->releaseControl,1); SetEvent(self->wake);
}
void InputShare_setEdgeSwitching(InputShare* self, BOOL enabled) {
    if (!self || self->closing) return;
    InterlockedExchange(&self->edgeSwitching,enabled != FALSE);
    if (!enabled) InputShare_return(self);
    InterlockedExchange(&self->saveSettings,1); SetEvent(self->wake);
    if (!self->thread && !self->owner) InputShare_flushSettings(self);
    shareNotify(self);
}

void InputShare_flushSettings(InputShare* self) {
    if (self && InterlockedExchange(&self->saveSettings,0)) shareSavePreferences(self);
}

BOOL InputShare_setHotkey(InputShare* self, DWORD modifiers, UINT key) {
    if (!self || self->closing || !shareValidHotkey(modifiers,key)) return FALSE;
    self->hotkeyModifiers=modifiers; self->hotkeyKey=key; self->recordingHotkey=FALSE;
    InterlockedExchange(&self->saveSettings,1); SetEvent(self->wake);
    if (!self->thread && !self->owner) InputShare_flushSettings(self);
    shareNotify(self); return TRUE;
}

static void shareClearLocalModifiers(InputShare* self) {
    BOOL win=self->physicalKeys[VK_LWIN] || self->physicalKeys[VK_RWIN];
    INPUT input={.type=INPUT_KEYBOARD};
    if (win) { input.ki.wVk=VK_CONTROL; shareInject(input); }
    /* Release Win while Ctrl is held to prevent the Start menu opening. */
    const UINT keys[]={VK_LWIN,VK_RWIN,VK_LMENU,VK_RMENU,VK_MENU,VK_LSHIFT,VK_RSHIFT,VK_SHIFT,VK_LCONTROL,VK_RCONTROL,VK_CONTROL};
    input.ki.dwFlags=KEYEVENTF_KEYUP;
    for (unsigned i=0;i<sizeof(keys)/sizeof(*keys);i++) if (self->physicalKeys[keys[i]]) {
        input.ki.wVk=(WORD)keys[i]; shareInject(input);
    }
    if (win) { input.ki.wVk=VK_CONTROL; shareInject(input); }
}

void InputShare_recordHotkey(InputShare* self, BOOL recording) {
    if (!self || self->closing) return;
    InputShare_return(self); self->recordingHotkey=recording != FALSE;
    self->recordedModifiers=shareModifiers(self); self->recordedKey=0;
    if (recording) shareClearLocalModifiers(self);
    shareNotify(self);
}
BOOL InputShare_isRecordingHotkey(InputShare* self) { return self && self->recordingHotkey; }
BOOL InputShare_capturesKey(InputShare* self, UINT key) {
    return self && (self->recordingHotkey || self->hotkeyLatched || (key < 256 && self->recordedKeys[key]));
}

static void shareRawMouse(InputShare* self, HANDLE device, const RAWMOUSE* mouse) {
    if (!self || !self->enabled || !self->connected || self->control != 1 || self->queueFailed ||
            !mouse || mouse->ulExtraInformation == (ULONG)SHARE_INPUT_MARK) return;
    LONG dx=mouse->lLastX,dy=mouse->lLastY;
    if (mouse->usFlags & MOUSE_MOVE_ABSOLUTE) {
        RECT bounds=self->screen;
        if (!(mouse->usFlags & MOUSE_VIRTUAL_DESKTOP)) {
            MONITORINFO monitor={.cbSize=sizeof(monitor)};
            if (!GetMonitorInfoW(MonitorFromPoint((POINT){0,0},MONITOR_DEFAULTTOPRIMARY),&monitor)) return;
            bounds=monitor.rcMonitor;
        }
        POINT point={bounds.left+(LONG)((LONGLONG)max(0,min(65535,dx))*(bounds.right-bounds.left-1)/65535),
            bounds.top+(LONG)((LONGLONG)max(0,min(65535,dy))*(bounds.bottom-bounds.top-1)/65535)};
        BOOL known=self->rawAbsoluteKnown && self->rawDevice == device;
        dx=point.x-self->rawAbsolutePoint.x; dy=point.y-self->rawAbsolutePoint.y;
        self->rawAbsolutePoint=point; self->rawDevice=device; self->rawAbsoluteKnown=TRUE;
        if (!known) return; /* The first sample establishes an origin, never a jump. */
    } else self->rawAbsoluteKnown=FALSE;
    if (!dx && !dy) return;
    if (dx < -1048576 || dx > 1048576 || dy < -1048576 || dy > 1048576) { InputShare_return(self); return; }
    int sensitivity=self->sensitivity >= 25 && self->sensitivity <= 300 ? self->sensitivity : 100;
    LONGLONG scaledX=(LONGLONG)dx*sensitivity+self->remainderX,scaledY=(LONGLONG)dy*sensitivity+self->remainderY;
    dx=(LONG)(scaledX/100); dy=(LONG)(scaledY/100);
    self->remainderX=(int)(scaledX%100); self->remainderY=(int)(scaledY%100);
    if (!dx && !dy) return;
    if (dx < -1048576 || dx > 1048576 || dy < -1048576 || dy > 1048576) { InputShare_return(self); return; }
    if (self->facade) shareGroupMotion(self,dx,dy);
    else queuePacket(self,sharePacket(SP_MOVE,dx,dy,0,0));
}

void InputShare_rawInput(InputShare* self, HRAWINPUT handle) {
    if (!self || !self->enabled || !self->connected || self->control != 1) return;
    RAWINPUT input; UINT size=sizeof(input);
    UINT read=GetRawInputData(handle,RID_INPUT,&input,&size,sizeof(RAWINPUTHEADER));
    if (read == (UINT)-1 || read < sizeof(RAWINPUTHEADER)+sizeof(RAWMOUSE) || input.header.dwType != RIM_TYPEMOUSE) return;
    shareRawMouse(self,input.header.hDevice,&input.data.mouse);
}
void InputShare_approve(InputShare* self, BOOL allow) {
    if (self && self->facade) { /* The facade forwards only the displayed request. */
        shareGroupApprove(self,allow); return;
    }
    if (!self) return;
    InputShareSnapshot snapshot; InputShare_snapshot(self,&snapshot);
    InputShare_approveRequest(self,snapshot.pendingRequestId,allow);
}

BOOL InputShare_approveRequest(InputShare* self, DWORD request, BOOL allow) {
    if (!self || !request) return FALSE;
    if (self->facade) return shareGroupApproveRequest(self,request,allow);
    AcquireSRWLockExclusive(&self->stateLock);
    BOOL pending=self->snapshot.pendingApproval && self->snapshot.pendingRequestId == request;
    if (pending) { InterlockedExchange(&self->approval,allow ? 1 : -1); SetEvent(self->approvalEvent); }
    ReleaseSRWLockExclusive(&self->stateLock); return pending;
}
void InputShare_position(InputShare* self, BOOL left) {
    if (!self) return;
    if (self->facade) { shareGroupPosition(self,left); return; }
    BOOL reconnect=self->connected != 0;
    WCHAR peer[INPUT_SHARE_NAME];
    AcquireSRWLockShared(&self->stateLock); lstrcpynW(peer,self->snapshot.peerName,INPUT_SHARE_NAME); ReleaseSRWLockShared(&self->stateLock);
    InputShare_disconnect(self);
    AcquireSRWLockExclusive(&self->stateLock); self->snapshot.peerOnLeft=left != FALSE; ReleaseSRWLockExclusive(&self->stateLock);
    shareSave(self); shareNotify(self);
    if (reconnect && InputShare_validName(peer)) InputShare_connect(self,peer);
}
void InputShare_forget(InputShare* self) {
    if (!self) return;
    if (self->facade) { shareGroupForget(self); return; }
    InputShare_disconnect(self);
    WCHAR path[512]; swprintf(path,512,L"%ls\\Trusted",SHARE_SETTINGS_KEY);
    AcquireSRWLockExclusive(&self->trustLock);
    InterlockedIncrement(&self->trustGeneration); RegDeleteTreeW(HKEY_CURRENT_USER,path);
    ReleaseSRWLockExclusive(&self->trustLock); shareNotify(self);
}
void InputShare_reset(InputShare* self) {
    if (!self) return;
    InputShare_enable(self,FALSE); InputShare_forget(self);
    InterlockedExchange(&self->edgeSwitching,TRUE);
    self->hotkeyModifiers=MOD_CONTROL|MOD_ALT|MOD_WIN; self->hotkeyKey=0;
    self->recordingHotkey=self->hotkeyLatched=FALSE;
    if (self->facade) shareGroupReset(self);
    AcquireSRWLockExclusive(&self->stateLock); self->snapshot.peerName[0]=0; self->snapshot.peerOnLeft=FALSE; ReleaseSRWLockExclusive(&self->stateLock);
    RegDeleteTreeW(HKEY_CURRENT_USER,SHARE_SETTINGS_KEY);
}

void InputShare_removeInstallation(void) {
    shareFirewall(FALSE);
    RegDeleteTreeW(HKEY_CURRENT_USER,SHARE_SETTINGS_KEY);
    HCERTSTORE store=CertOpenStore(CERT_STORE_PROV_SYSTEM_W,0,0,CERT_SYSTEM_STORE_CURRENT_USER|CERT_STORE_OPEN_EXISTING_FLAG,L"SystemTransparencyLAN");
    if (store) {
        PCCERT_CONTEXT certificate;
        while ((certificate=CertEnumCertificatesInStore(store,NULL)) != NULL) CertDeleteCertificateFromStore(certificate);
        CertCloseStore(store,0);
    }
    NCRYPT_PROV_HANDLE provider=0; NCRYPT_KEY_HANDLE key=0;
    if (NCryptOpenStorageProvider(&provider,MS_KEY_STORAGE_PROVIDER,0) == ERROR_SUCCESS) {
        if (NCryptOpenKey(provider,&key,L"SystemTransparency.InputSharing.Identity",0,0) == ERROR_SUCCESS) NCryptDeleteKey(key,0);
        NCryptFreeObject(provider);
    }
}

BOOL InputShare_keyboard(InputShare* self, WPARAM message, const KBDLLHOOKSTRUCT* key) {
    if (!self || !key || key->dwExtraInfo == SHARE_INPUT_MARK || (key->flags & LLKHF_INJECTED) || key->vkCode > 255) return FALSE;
    BOOL down=message == WM_KEYDOWN || message == WM_SYSKEYDOWN;
    BOOL up=message == WM_KEYUP || message == WM_SYSKEYUP;
    if (!down && !up) return FALSE;
    self->physicalKeys[key->vkCode]=down;
    DWORD modifiers=shareModifiers(self),modifier=shareModifier((UINT)key->vkCode);
    if (self->recordingHotkey) {
        BOOL swallowed=down || self->recordedKeys[key->vkCode];
        self->recordedKeys[key->vkCode]=down;
        if (down && key->vkCode == VK_ESCAPE) { InputShare_recordHotkey(self,FALSE); return TRUE; }
        self->recordedModifiers|=modifiers|modifier;
        if (down && !modifier) self->recordedKey=(UINT)key->vkCode;
        if (!modifiers && (!self->recordedKey || !self->physicalKeys[self->recordedKey]) && self->recordedModifiers) {
            if (!InputShare_setHotkey(self,self->recordedModifiers,self->recordedKey)) {
                self->recordedModifiers=0; self->recordedKey=0; shareNotify(self);
            }
        }
        return swallowed;
    }
    if (up && self->recordedKeys[key->vkCode]) { self->recordedKeys[key->vkCode]=FALSE; return TRUE; }
    if (self->hotkeyLatched) {
        if (!modifiers && (!self->hotkeyKey || !self->physicalKeys[self->hotkeyKey])) self->hotkeyLatched=FALSE;
        if (modifier || key->vkCode == self->hotkeyKey) return TRUE;
    }
    if (!self->enabled) return FALSE;
    if (down && modifiers == self->hotkeyModifiers && (!self->hotkeyKey || key->vkCode == self->hotkeyKey)) {
        self->hotkeyLatched=TRUE;
        InputShare_setEdgeSwitching(self,!self->edgeSwitching); shareClearLocalModifiers(self); return TRUE;
    }
    BOOL ctrl=(modifiers & MOD_CONTROL) != 0,alt=(modifiers & MOD_ALT) != 0;
    if (down && key->vkCode == VK_F12 && ctrl && alt && self->connected) {
        InputShare_return(self); return TRUE;
    }
    if (self->facade) return shareGroupKeyboard(self,message,key);
    if (self->control == 2 && down) { InputShare_return(self); return FALSE; }
    if (self->control != 1 || self->queueFailed) return FALSE;
    return queuePacket(self,sharePacket(SP_KEY,(LONG)key->vkCode,(LONG)key->scanCode,(up ? 1 : 0) | (key->flags & LLKHF_EXTENDED ? 2 : 0),0));
}

BOOL InputShare_mouse(InputShare* self, WPARAM message, const MSLLHOOKSTRUCT* mouse) {
    if (self && self->facade) return shareGroupMouse(self,message,mouse);
    if (!self || !self->enabled || !self->connected || !mouse || mouse->dwExtraInfo == SHARE_INPUT_MARK || (mouse->flags & LLMHF_INJECTED)) return FALSE;
    if (self->control == 2) { InputShare_return(self); return FALSE; }
    if (self->control != 1) {
        if (message == WM_MOUSEMOVE && self->edgeSwitching && !self->hotkeyLatched && !self->recordingHotkey &&
                !self->requestControl && GetTickCount64() >= self->cooldown &&
                (self->snapshot.peerOnLeft ? mouse->pt.x <= self->screen.left : mouse->pt.x >= self->screen.right-1)) {
            LONG y=(LONG)((LONGLONG)max(0,min(self->screen.bottom-self->screen.top-1,mouse->pt.y-self->screen.top))*65535/max(1,self->screen.bottom-self->screen.top-1));
            if (InterlockedCompareExchange(&self->requestControl,1,0) == 0)
                queuePacket(self,sharePacket(SP_TAKE,y,self->snapshot.peerOnLeft,0,0));
        }
        return FALSE;
    }
    if (self->queueFailed) return FALSE;
    if (message == WM_MOUSEMOVE) return TRUE; /* WM_INPUT is the only movement sender. */
    int button=-1; BOOL up=FALSE;
    switch (message) {
        case WM_LBUTTONDOWN: button=0; break; case WM_LBUTTONUP: button=0; up=TRUE; break;
        case WM_RBUTTONDOWN: button=1; break; case WM_RBUTTONUP: button=1; up=TRUE; break;
        case WM_MBUTTONDOWN: button=2; break; case WM_MBUTTONUP: button=2; up=TRUE; break;
        case WM_XBUTTONDOWN: case WM_XBUTTONUP:
            button=HIWORD(mouse->mouseData) == XBUTTON1 ? 3 : HIWORD(mouse->mouseData) == XBUTTON2 ? 4 : -1; up=message == WM_XBUTTONUP; break;
        case WM_MOUSEWHEEL: case WM_MOUSEHWHEEL:
            return queuePacket(self,sharePacket(SP_BUTTON,message == WM_MOUSEWHEEL ? 5 : 6,(short)HIWORD(mouse->mouseData),0,0));
    }
    return button >= 0 && queuePacket(self,sharePacket(SP_BUTTON,button,up,0,0));
}

#include "InputShareGroup.inc"
#include "InputShareClipboard.inc"
#include "InputShareAudio.inc"
#include "InputShareMedia.inc"
