/* Real Schannel interoperability on loopback, with temporary identities.
 * Application packets and key/button cleanup use a recording SendInput mock.
 * No physical input, firewall rule or application setting is changed. */
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <assert.h>
#include <stdio.h>
#include "../inc/InputShare.h"
static InputShare* volatile mockAnchorPeer;
static void observeRecordedInput(const INPUT* input);
static WCHAR shareTestRoot[256];
static INPUT injected[1024];
static LONG injectedCount;
static UINT WINAPI recordInput(UINT count, LPINPUT input, int size) {
    assert(count == 1 && size == sizeof(INPUT));
    LONG index=InterlockedIncrement(&injectedCount)-1;
    assert(index < 1024); injected[index]=*input; observeRecordedInput(input); return 1;
}
#define SHARE_SETTINGS_KEY shareTestRoot
#define SHARE_NO_FIREWALL
#define SHARE_SEND_INPUT recordInput
static SHORT WINAPI testKeyState(int key) { (void)key; return 0; }
#define GetAsyncKeyState testKeyState
#include "../src/InputShare.c"

static void observeRecordedInput(const INPUT* input) {
    InputShare* peer=mockAnchorPeer;
    if (peer && input->type == INPUT_MOUSE && (input->mi.dwFlags & MOUSEEVENTF_ABSOLUTE)) {
        MSLLHOOKSTRUCT event={0};
        event.pt.x=peer->screen.left+(LONG)((LONGLONG)input->mi.dx*(peer->screen.right-peer->screen.left)/65536);
        event.pt.y=peer->screen.top+(LONG)((LONGLONG)input->mi.dy*(peer->screen.bottom-peer->screen.top)/65536);
        event.dwExtraInfo=input->mi.dwExtraInfo; event.flags=LLMHF_INJECTED;
        InputShare_observeMouse(peer,WM_MOUSEMOVE,&event);
    }
}

static void initTestPeer(InputShare* peer, const WCHAR* name) {
    memset(peer,0,sizeof(*peer)); peer->enabled=TRUE; peer->edgeSwitching=TRUE;
    peer->stop=CreateEventW(NULL,TRUE,FALSE,NULL); peer->wake=CreateEventW(NULL,FALSE,FALSE,NULL);
    peer->approvalEvent=CreateEventW(NULL,FALSE,FALSE,NULL); peer->screen=(RECT){0,0,1920,1080};
    lstrcpynW(peer->snapshot.localName,name,INPUT_SHARE_NAME);
    peer->abort=CreateEventW(NULL,TRUE,FALSE,NULL);
    peer->anchorReady=CreateEventW(NULL,FALSE,FALSE,NULL);
    assert(peer->stop && peer->abort && peer->wake && peer->approvalEvent && peer->anchorReady);
    assert(initializePacketQueue(peer));
}
static void closeTestPeer(InputShare* peer) {
    CloseHandle(peer->stop); CloseHandle(peer->abort); CloseHandle(peer->wake); CloseHandle(peer->approvalEvent); CloseHandle(peer->anchorReady);
    _aligned_free(peer->packetPool);
}

typedef struct {
    ShareIdentity* identity;
    InputShare peer;
    SOCKET listener;
    int mode;
    BOOL paired;
    BOOL allow;
    BOOL sawApproval;
    InputShare* client;
} ServerTest;

static void toggleEdges(InputShare* peer) {
    BOOL before=peer->edgeSwitching;
    KBDLLHOOKSTRUCT key={.vkCode=VK_LCONTROL}; InputShare_keyboard(peer,WM_KEYDOWN,&key);
    key.vkCode=VK_LMENU; InputShare_keyboard(peer,WM_SYSKEYDOWN,&key);
    key.vkCode='E'; assert(InputShare_keyboard(peer,WM_KEYDOWN,&key));
    assert(peer->edgeSwitching == !before);
    for (int i=0;i<5;i++) assert(InputShare_keyboard(peer,WM_KEYDOWN,&key));
    assert(peer->edgeSwitching == !before); /* Autorepeat must not toggle again. */
    assert(InputShare_keyboard(peer,WM_KEYUP,&key));
    key.vkCode=VK_LMENU; assert(!InputShare_keyboard(peer,WM_SYSKEYUP,&key));
    key.vkCode=VK_LCONTROL; assert(!InputShare_keyboard(peer,WM_KEYUP,&key));
    assert(!peer->edgeKeyDown && !peer->edgeModifiers);
    assert(!peer->physicalKeys[VK_LCONTROL] && !peer->physicalKeys[VK_LMENU]);
}

static DWORD WINAPI driveSession(void* parameter) {
    ServerTest* test=parameter; InputShare* sender=test->client;
    ULONGLONG until=GetTickCount64()+10000;
    while ((!sender->connected || !test->peer.connected) && GetTickCount64() < until) Sleep(5);
    assert(sender->connected && test->peer.connected);
    assert(!sender->snapshot.peerOnLeft && test->peer.snapshot.peerOnLeft);
    Sleep(750); mockAnchorPeer=sender;
    MSLLHOOKSTRUCT mouse={.pt={sender->screen.right-1,sender->screen.top+100}};
    assert(!InputShare_mouse(sender,WM_MOUSEMOVE,&mouse));
    until=GetTickCount64()+5000;
    while ((sender->control != 1 || test->peer.control != 2) && GetTickCount64() < until) Sleep(5);
    assert(sender->control == 1 && test->peer.control == 2);
    POINT entry=test->peer.receivedPoint;
    mouse.pt=(POINT){sender->anchor.x+40,sender->anchor.y-20};
    assert(InputShare_mouse(sender,WM_MOUSEMOVE,&mouse));
    mouse.pt=(POINT){sender->anchor.x-15,sender->anchor.y+30};
    assert(InputShare_mouse(sender,WM_MOUSEMOVE,&mouse));
    until=GetTickCount64()+5000;
    while ((test->peer.receivedPoint.x != entry.x+25 || test->peer.receivedPoint.y != entry.y+10) && GetTickCount64() < until) Sleep(5);
    assert(test->peer.receivedPoint.x == entry.x+25 && test->peer.receivedPoint.y == entry.y+10);
    KBDLLHOOKSTRUCT key={.vkCode='A',.scanCode=30};
    assert(InputShare_keyboard(sender,WM_KEYDOWN,&key));
    assert(InputShare_mouse(sender,WM_LBUTTONDOWN,&mouse));
    until=GetTickCount64()+5000;
    while ((!test->peer.heldKeys['A'].down || !test->peer.heldButtons) && GetTickCount64() < until) Sleep(5);
    assert(test->peer.heldKeys['A'].down && test->peer.heldButtons == 1);
    toggleEdges(sender); assert(!sender->edgeSwitching && !sender->control);
    until=GetTickCount64()+5000;
    while ((sender->control || test->peer.control || test->peer.heldKeys['A'].down || test->peer.heldButtons) && GetTickCount64() < until) Sleep(5);
    assert(sender->connected && test->peer.connected && !sender->control && !test->peer.control);
    assert(!test->peer.heldKeys['A'].down && !test->peer.heldButtons);
    sender->cooldown=0;
    mouse.pt=(POINT){sender->screen.right-1,sender->screen.top+100};
    assert(!InputShare_mouse(sender,WM_MOUSEMOVE,&mouse) && !sender->requestControl);
    InputShare_setEdgeSwitching(&test->peer,FALSE);
    toggleEdges(sender); assert(sender->edgeSwitching);
    assert(!InputShare_mouse(sender,WM_MOUSEMOVE,&mouse));
    until=GetTickCount64()+5000;
    while (sender->requestControl && GetTickCount64() < until) Sleep(5);
    assert(!sender->requestControl && !sender->control && !test->peer.control);
    assert(sender->connected && test->peer.connected); /* Disabled receiver refused takeover. */
    InputShare_setEdgeSwitching(&test->peer,TRUE); sender->cooldown=0;
    assert(!InputShare_mouse(sender,WM_MOUSEMOVE,&mouse));
    until=GetTickCount64()+5000;
    while ((sender->control != 1 || test->peer.control != 2) && GetTickCount64() < until) Sleep(5);
    assert(sender->control == 1 && test->peer.control == 2);
    InputShare_return(sender);
    until=GetTickCount64()+5000;
    while ((sender->control || test->peer.control) && GetTickCount64() < until) Sleep(5);
    assert(!sender->control && !test->peer.control);
    // Input already queued when a return happens must not drop the connection.
    assert(queuePacket(sender,sharePacket(SP_KEY,'X',45,0,0)));
    Sleep(100); assert(sender->connected && test->peer.connected && !test->peer.heldKeys['X'].down);
    InputShare_disconnect(sender);
    until=GetTickCount64()+5000;
    while ((sender->connected || test->peer.connected) && GetTickCount64() < until) Sleep(5);
    assert(!sender->connected && !test->peer.connected && !test->peer.heldKeys['A'].down && !test->peer.heldButtons);
    mockAnchorPeer=NULL;
    return 0;
}

static DWORD WINAPI approveTest(void* parameter) {
    ServerTest* test=parameter;
    ULONGLONG until=GetTickCount64()+15000;
    while (GetTickCount64() < until) {
        InputShareSnapshot snapshot; InputShare_snapshot(&test->peer,&snapshot);
        if (snapshot.pendingApproval) {
            assert(!injectedCount); test->sawApproval=TRUE;
            InputShare_approve(&test->peer,test->allow); return 0;
        }
        Sleep(5);
    }
    return 1;
}

static DWORD WINAPI serverTest(void* parameter) {
    ServerTest* test=parameter;
    SOCKET socket=accept(test->listener,NULL,NULL); assert(socket != INVALID_SOCKET);
    u_long nonblocking=1; ioctlsocket(socket,FIONBIO,&nonblocking);
    ShareTls* tls=calloc(1,sizeof(*tls)); assert(tls);
    tls->socket=socket; tls->stop=test->peer.abort;
    assert(tlsHandshake(tls,test->identity,TRUE,NULL));
    WCHAR name[INPUT_SHARE_NAME]; BYTE fingerprint[32];
    assert(sharePeerCertificate(tls,name,fingerprint));
    assert(!lstrcmpW(name,test->mode == 2 ? L"UntrustedSender" : L"Sender"));
    test->paired=sharePair(&test->peer,tls,TRUE,NULL,L"127.0.0.1");
    if (test->paired && test->mode == 4) {
        shareSession(&test->peer,tls,TRUE);
    } else if (test->paired && test->mode != 3) {
        SharePacket packet;
        assert(packetRead(tls,&packet,GetTickCount64()+5000) && packet.type == SP_HELLO && packet.c == 1920);
        assert(packetWrite(tls,sharePacket(SP_HELLO,0,0,1920,1080)));
        /* Multiple TLS records can arrive together and must stay distinct. */
        for (int i=0;i<3;i++) {
            assert(packetRead(tls,&packet,GetTickCount64()+5000));
            assert(packet.type == SP_PING && packet.a == (DWORD)i);
        }
        assert(packetWrite(tls,sharePacket(SP_PING,123,0,0,0)));
        /* Malformed application framing cannot be treated as input. */
        assert(!packetRead(tls,&packet,GetTickCount64()+5000));
    }
    tlsClose(tls); free(tls); return 0;
}

static void runConnection(ShareIdentity* serverIdentity, ShareIdentity* clientIdentity, int mode, BOOL allow) {
    ServerTest test={.identity=serverIdentity,.mode=mode,.allow=allow};
    initTestPeer(&test.peer,L"Receiver");
    test.listener=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP); assert(test.listener != INVALID_SOCKET);
    struct sockaddr_in address={.sin_family=AF_INET,.sin_addr={.s_addr=htonl(INADDR_LOOPBACK)}};
    assert(!bind(test.listener,(struct sockaddr*)&address,sizeof(address)) && !listen(test.listener,1));
    int length=sizeof(address); assert(!getsockname(test.listener,(struct sockaddr*)&address,&length));
    HANDLE server=CreateThread(NULL,0,serverTest,&test,0,NULL); assert(server);
    HANDLE approver=(mode == 0 || mode == 2) ? CreateThread(NULL,0,approveTest,&test,0,NULL) : NULL;
    SOCKET connection=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP); assert(connection != INVALID_SOCKET);
    assert(!connect(connection,(struct sockaddr*)&address,sizeof(address)));
    u_long nonblocking=1; ioctlsocket(connection,FIONBIO,&nonblocking);
    ShareTls* tls=calloc(1,sizeof(*tls)); assert(tls); tls->socket=connection;
    InputShare client; initTestPeer(&client,mode == 2 ? L"UntrustedSender" : L"Sender"); tls->stop=client.abort;
    assert(tlsHandshake(tls,clientIdentity,FALSE,L"Receiver"));
    BOOL paired=sharePair(&client,tls,FALSE,L"Receiver",L"127.0.0.1");
    HANDLE driver=NULL;
    if (mode == 2) assert(!paired && client.snapshot.error == SHARE_DENIED);
    else if (mode == 3) assert(!paired && client.snapshot.error == SHARE_IDENTITY_CHANGED);
    else if (mode == 4) {
        assert(paired); test.client=&client;
        driver=CreateThread(NULL,0,driveSession,&test,0,NULL); assert(driver);
        shareSession(&client,tls,FALSE);
    } else {
        assert(paired);
        assert(packetWrite(tls,sharePacket(SP_HELLO,0,0,1920,1080)));
        SharePacket packet; assert(packetRead(tls,&packet,GetTickCount64()+5000) && packet.type == SP_HELLO);
        for (int i=0;i<3;i++) assert(packetWrite(tls,sharePacket(SP_PING,i,0,0,0)));
        assert(packetRead(tls,&packet,GetTickCount64()+5000) && packet.type == SP_PING && packet.a == 123);
        SharePacket invalid={0}; assert(tlsWrite(tls,&invalid,sizeof(invalid)));
    }
    tlsClose(tls); free(tls);
    assert(WaitForSingleObject(server,15000) == WAIT_OBJECT_0);
    DWORD code=1; GetExitCodeThread(server,&code); assert(!code); CloseHandle(server);
    if (approver) { assert(WaitForSingleObject(approver,15000) == WAIT_OBJECT_0); GetExitCodeThread(approver,&code); assert(!code && test.sawApproval); CloseHandle(approver); }
    else assert(!test.sawApproval);
    if (mode == 2) assert(!test.paired);
    if (driver) { assert(WaitForSingleObject(driver,15000) == WAIT_OBJECT_0); GetExitCodeThread(driver,&code); assert(!code); CloseHandle(driver); }
    closesocket(test.listener); closeTestPeer(&test.peer); closeTestPeer(&client);
}

static void checkInput(void) {
    InputShare self; initTestPeer(&self,L"Test");
    SharePacket packet=sharePacket(SP_KEY,'A',30,0,0);
    assert(!shareApplyInput(&self,&packet) && !injectedCount);
    self.control=2;
    assert(shareApplyInput(&self,&packet));
    packet=sharePacket(SP_KEY,VK_RCONTROL,29,2,0); assert(shareApplyInput(&self,&packet));
    packet=sharePacket(SP_BUTTON,0,0,0,0); assert(shareApplyInput(&self,&packet));
    assert(self.heldKeys['A'].down && self.heldKeys[VK_RCONTROL].down && self.heldButtons == 1);
    int before=injectedCount; shareReleaseHeld(&self);
    assert(injectedCount == before+3 && !self.heldKeys['A'].down && !self.heldButtons);
    for (int i=0;i<injectedCount;i++) assert((injected[i].type == INPUT_KEYBOARD ? injected[i].ki.dwExtraInfo : injected[i].mi.dwExtraInfo) == SHARE_INPUT_MARK);
    packet=sharePacket(SP_KEY,256,0,0,0); assert(!shareApplyInput(&self,&packet));
    packet=sharePacket(SP_BUTTON,7,0,0,0); assert(!shareApplyInput(&self,&packet));
    self.control=1; self.connected=TRUE;
    KBDLLHOOKSTRUCT key={.vkCode='B',.scanCode=48};
    assert(InputShare_keyboard(&self,WM_KEYDOWN,&key));
    assert(popPacket(&self,&packet) && packet.type == SP_KEY && packet.a == 'B' && !packet.c);
    key.flags=LLKHF_INJECTED; assert(!InputShare_keyboard(&self,WM_KEYDOWN,&key));
    key.flags=0; key.dwExtraInfo=SHARE_INPUT_MARK; assert(!InputShare_keyboard(&self,WM_KEYDOWN,&key));
    key.dwExtraInfo=0; key.vkCode=VK_LCONTROL; assert(InputShare_keyboard(&self,WM_KEYDOWN,&key));
    key.vkCode=VK_LMENU; assert(InputShare_keyboard(&self,WM_KEYDOWN,&key));
    key.vkCode=VK_F12; assert(InputShare_keyboard(&self,WM_KEYDOWN,&key) && self.releaseControl);
    while (popPacket(&self,&packet)) { }
    self.releaseControl=0; self.control=1;
    MSLLHOOKSTRUCT mouse={.pt={15,20}}; self.anchor=(POINT){10,10};
    assert(InputShare_mouse(&self,WM_MOUSEMOVE,&mouse));
    assert(popPacket(&self,&packet) && packet.type == SP_MOVE && packet.a == 5 && packet.b == 10);
    mouse.flags=LLMHF_INJECTED; assert(!InputShare_mouse(&self,WM_MOUSEMOVE,&mouse));
    for (int i=0;i<SHARE_QUEUE;i++) assert(queuePacket(&self,sharePacket(SP_PING,i,0,0,0)));
    assert(!queuePacket(&self,sharePacket(SP_PING,0,0,0,0)) && self.queueFailed);
    for (int i=0;i<SHARE_QUEUE;i++) assert(popPacket(&self,&packet) && packet.a == (DWORD)i);
    assert(!popPacket(&self,&packet));
    closeTestPeer(&self);
}

static void checkMotion(void) {
    injectedCount=0;
    InputShare self; initTestPeer(&self,L"Motion");
    self.screen=(RECT){-2560,-1440,1920,2160}; self.control=2;
    self.receivedPoint=(POINT){-100,200};
    const POINT steps[]={{13,-7},{-4,11},{-17,-8},{8,4}};
    POINT expected=self.receivedPoint;
    for (int i=0;i<100;i++) {
        POINT step=steps[i%4]; expected.x+=step.x; expected.y+=step.y;
        SharePacket packet=sharePacket(SP_MOVE,step.x,step.y,0,0);
        assert(shareHandlePacket(&self,NULL,&packet));
        assert(self.receivedPoint.x == expected.x && self.receivedPoint.y == expected.y);
        INPUT* last=&injected[injectedCount-1];
        assert(self.screen.left+(LONG)((LONGLONG)last->mi.dx*(self.screen.right-self.screen.left)/65536) == expected.x);
        assert(self.screen.top+(LONG)((LONGLONG)last->mi.dy*(self.screen.bottom-self.screen.top)/65536) == expected.y);
    }
    self.enteredFromLeft=TRUE;
    SharePacket packet=sharePacket(SP_MOVE,1000000,-1000000,0,0);
    assert(shareHandlePacket(&self,NULL,&packet));
    assert(self.receivedPoint.x == self.screen.right-1 && self.receivedPoint.y == self.screen.top);
    self.enteredFromLeft=FALSE; packet=sharePacket(SP_MOVE,-1000000,1000000,0,0);
    assert(shareHandlePacket(&self,NULL,&packet));
    assert(self.receivedPoint.x == self.screen.left && self.receivedPoint.y == self.screen.bottom-1);
    const LONG extents[]={1,1080,1440,1920,2160,2560,3840,4480,7680,15360};
    for (unsigned i=0;i<sizeof(extents)/sizeof(*extents);i++) {
        LONG extent=extents[i];
        for (LONG pixel=0;pixel<extent;pixel++)
            assert((LONGLONG)shareAbsoluteCoordinate(pixel,extent)*extent/65536 == pixel);
    }
    self.anchorPending=1; self.anchor=(POINT){0,0};
    MSLLHOOKSTRUCT mouse={.pt={-100,400}};
    InputShare_observeMouse(&self,WM_MOUSEMOVE,&mouse); assert(self.anchorPending);
    mouse.dwExtraInfo=SHARE_INPUT_MARK;
    InputShare_observeMouse(&self,WM_LBUTTONDOWN,&mouse); assert(self.anchorPending);
    InputShare_observeMouse(&self,WM_MOUSEMOVE,&mouse);
    assert(!self.anchorPending && self.anchor.x == -100 && self.anchor.y == 400);
    assert(WaitForSingleObject(self.anchorReady,0) == WAIT_OBJECT_0);
    closeTestPeer(&self);
}

static void checkPhysicalScreen(void) {
    typedef HANDLE (WINAPI* SetDpiProc)(HANDLE);
    typedef HANDLE (WINAPI* GetDpiProc)(void);
    SetDpiProc set=(SetDpiProc)(void*)GetProcAddress(GetModuleHandleW(L"user32.dll"),"SetThreadDpiAwarenessContext");
    GetDpiProc get=(GetDpiProc)(void*)GetProcAddress(GetModuleHandleW(L"user32.dll"),"GetThreadDpiAwarenessContext");
    if (!set || !get) return;
    RECT expected=shareScreen();
    for (INT_PTR mode=-1;mode>=-4;mode--) {
        HANDLE previous=set((HANDLE)mode); if (!previous) continue;
        HANDLE before=get(); RECT actual=shareScreen();
        assert(EqualRect(&actual,&expected) && get() == before); set(previous);
    }
}

static void checkEdgePreference(void) {
    InputShare self; initTestPeer(&self,L"Edges");
    toggleEdges(&self); assert(!self.edgeSwitching);
    DWORD value=1,size=sizeof(value);
    assert(RegGetValueW(HKEY_CURRENT_USER,shareTestRoot,L"EdgeSwitching",RRF_RT_REG_DWORD,NULL,&value,&size) == ERROR_SUCCESS && !value);
    self.thread=CreateEventW(NULL,FALSE,FALSE,NULL); assert(self.thread);
    toggleEdges(&self); assert(self.edgeSwitching && self.saveSettings);
    value=1; size=sizeof(value);
    assert(RegGetValueW(HKEY_CURRENT_USER,shareTestRoot,L"EdgeSwitching",RRF_RT_REG_DWORD,NULL,&value,&size) == ERROR_SUCCESS && !value);
    CloseHandle(self.thread); self.thread=NULL;
    shareSaveEdges(&self);
    InputShare* restored=InputShare_create(NULL,0); assert(restored && restored->edgeSwitching); InputShare_destroy(restored);
    InputShare_setEdgeSwitching(&self,FALSE);
    restored=InputShare_create(NULL,0); assert(restored && !restored->edgeSwitching); InputShare_destroy(restored);
    closeTestPeer(&self);
}

int main(void) {
    _set_error_mode(_OUT_TO_STDERR);
    swprintf(shareTestRoot,256,L"Software\\SystemTransparency.Tests\\InputShare-%lu",GetCurrentProcessId());
    assert(InputShare_validName(L"DESKTOP-A") && InputShare_validName(L"desktop.office.local"));
    assert(!InputShare_validName(L"") && !InputShare_validName(L"PC\\Other") && !InputShare_validName(L"PC; command") && !InputShare_validName(L"bad\nname"));
    assert(shareNameMatches(L"Receiver.local",L"Receiver") && !shareNameMatches(L"ReceiverOther",L"Receiver"));
    WSADATA winsock; assert(!WSAStartup(MAKEWORD(2,2),&winsock));
    ShareIdentity sender={0},receiver={0},untrusted={0},changed={0};
    assert(identityOpen(&sender,L"Sender",TRUE));
    assert(identityOpen(&receiver,L"Receiver",TRUE));
    assert(identityOpen(&untrusted,L"UntrustedSender",TRUE));
    assert(identityOpen(&changed,L"Receiver",TRUE));
    runConnection(&receiver,&sender,0,TRUE);
    runConnection(&receiver,&sender,1,TRUE);
    runConnection(&receiver,&untrusted,2,FALSE);
    runConnection(&changed,&sender,3,TRUE);
    runConnection(&receiver,&sender,4,TRUE);
    injectedCount=0;
    identityClose(&sender); identityClose(&receiver); identityClose(&untrusted); identityClose(&changed);
    WSACleanup();
    checkInput();
    checkMotion(); checkPhysicalScreen(); checkEdgePreference();
    RegDeleteTreeW(HKEY_CURRENT_USER,shareTestRoot);
    puts("Input sharing: mutual TLS, approval and identity checks, framing, input gating, loop prevention, emergency return, bounded queue, accumulated movement, physical DPI coordinates, negative monitor origins, pixel normalization, anchor acknowledgement, Ctrl+Alt+E autorepeat/modifier release, persisted edge preference, disabled-peer rejection and re-enabling without disconnect passed.");
    return 0;
}
