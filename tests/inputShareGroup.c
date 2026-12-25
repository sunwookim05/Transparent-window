/* Four production managers and twelve workers on ephemeral loopback ports.
 * Schannel is real; input, DNS, identity lifetime and firewall effects are isolated. */
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <assert.h>
#include <stdio.h>
#include "../inc/InputShare.h"
static WCHAR testRoot[256];
static INPUT injected[16384]; static LONG injectedCount;
static UINT WINAPI recordInput(UINT count,LPINPUT inputs,int size) {
    assert(count == 1 && size == sizeof(INPUT)); LONG index=InterlockedIncrement(&injectedCount)-1;
    assert(index < 16384); injected[index]=*inputs; return count;
}
static SHORT WINAPI noKeys(int key) { (void)key; return 0; }
static BOOL fixtureIdentity(void* identity,const WCHAR* name);
static void fixtureClose(void* identity) { (void)identity; }
static INT WSAAPI fixtureResolve(PCWSTR name,PCWSTR service,const ADDRINFOW* hints,PADDRINFOW* addresses);
#ifdef SHARE_GROUP_DEBUG
static void tracePacket(void* link,const void* packet);
#endif
#define SHARE_SETTINGS_KEY testRoot
#define SHARE_NO_FIREWALL
#define SHARE_NO_CLIPBOARD
#define SHARE_NO_AUDIO
#define SHARE_SEND_INPUT recordInput
#define GetAsyncKeyState noKeys
#define SHARE_GROUP_LOCAL_ADDRESS(address) ((ntohl((address).s_addr)>>24) == 127)
#define SHARE_CONNECT_RESOLVE fixtureResolve
#define SHARE_CONNECT_LOCAL_ADDRESS(address) ((ntohl((address).s_addr)>>24) == 127)
#define SHARE_GROUP_IDENTITY_OPEN fixtureIdentity
#define SHARE_GROUP_IDENTITY_CLOSE fixtureClose
#ifdef SHARE_GROUP_DEBUG
#define SHARE_GROUP_TRACE tracePacket
#endif
#include "../src/InputShare.c"

static const WCHAR* nodeNames[]={L"CONTROLLER",L"DESKTOP-B",L"DESKTOP-C",L"DESKTOP-D"};
static InputShare* nodes[4]; static ShareIdentity identities[4];
static HANDLE simultaneousConnect;
static volatile LONG simultaneousResolvers;
static const char* stage="configuration";
#ifdef SHARE_GROUP_DEBUG
static void tracePacket(void* object,const void* value) {
    InputShare* link=object; const SharePacket* packet=value;
    if (packet->type == SP_PING || packet->type == SP_MOVE || packet->type == SP_KEY || packet->type == SP_BUTTON) return;
    fwprintf(stderr,L"%ls device%d type%lu (%lu,%lu,%lu,%lu) control%ld root%ld pending%d active%d\n",link->snapshot.localName,link->deviceIndex,
        packet->type,packet->a,packet->b,packet->c,packet->d,link->control,link->groupRoot->control,link->group->pending,link->group->active);
}
#endif
static BOOL fixtureIdentity(void* destination,const WCHAR* name) {
    for (int i=0;i<4;i++) if (!lstrcmpiW(name,nodeNames[i])) { *(ShareIdentity*)destination=identities[i]; return TRUE; }
    return FALSE;
}
static INT WSAAPI fixtureResolve(PCWSTR name,PCWSTR service,const ADDRINFOW* hints,PADDRINFOW* addresses) {
    (void)service;
    if (simultaneousConnect && (!lstrcmpiW(name,nodeNames[0]) || !lstrcmpiW(name,nodeNames[1]))) {
        if (InterlockedIncrement(&simultaneousResolvers) == 2) SetEvent(simultaneousConnect);
        assert(WaitForSingleObject(simultaneousConnect,5000) == WAIT_OBJECT_0);
    }
    for (int i=0;i<4;i++) if (!lstrcmpiW(name,nodeNames[i])) {
        WCHAR port[16]; swprintf(port,16,L"%u",nodes[i]->group->listenPort);
        return GetAddrInfoW(L"127.0.0.1",port,hints,addresses);
    }
    return WSAHOST_NOT_FOUND;
}
static void waitMode(InputShare* root,int device) {
    ULONGLONG until=GetTickCount64()+10000; InputShareSnapshot state;
    do {
        InputShare_snapshot(root,&state);
        BOOL released=TRUE;
        if (!device) for (int i=0;i<3;i++) if (root->group->links[i]->releaseControl) released=FALSE;
        if (state.activeComputer == device && (device ? state.controlling && !root->group->pending : !state.controlling && !root->group->pending && released)) return;
        Sleep(5);
    } while (GetTickCount64() < until);
    fprintf(stderr,"Mode timeout [%s]: want=%d active=%d control=%ld pending=%d from=%d to=%d connections=%d\n",stage,device,state.activeComputer,root->control,root->group->pending,root->group->transferFrom,root->group->transferTo,state.connectedComputers);
    for (int i=0;i<3;i++) fprintf(stderr,"link%d dev%d control%ld req%ld connected%ld state%d err%d\n",i,root->group->links[i]->deviceIndex,
        root->group->links[i]->control,root->group->links[i]->requestControl,root->group->links[i]->connected,root->group->links[i]->snapshot.status,root->group->links[i]->snapshot.error);
    assert(!"Mode transition timed out");
}
static void waitConnections(InputShare* root,int total) {
    ULONGLONG until=GetTickCount64()+15000; InputShareSnapshot state;
    do { InputShare_snapshot(root,&state); if (state.connectedComputers == total) return; Sleep(5); } while (GetTickCount64() < until);
    fprintf(stderr,"Connection timeout: want=%d have=%d rootError=%d\n",total,state.connectedComputers,state.error);
    for (int i=1;i<4;i++) fwprintf(stderr,L"  %ls status=%d error=%d reconnect=%u\n",state.computers[i].name,state.computers[i].status,state.computers[i].error,state.computers[i].reconnectSeconds);
    assert(!"Connection count timed out");
}
static void waitHeld(InputShare* receiver,UINT key,BOOL held,DWORD buttons) {
    ULONGLONG until=GetTickCount64()+10000; InputShare* link=NULL;
    do {
        for (int i=0;i<3;i++) if (receiver->group->links[i]->control == 2) link=receiver->group->links[i];
        if (link && link->heldKeys[key].down == held && link->heldButtons == buttons) return;
        Sleep(5);
    } while (GetTickCount64() < until);
    assert(!"Held input did not arrive");
}
static InputShare* receivingLink(InputShare* root) {
    for (int i=0;i<3;i++) if (root->group->links[i]->control == 2) return root->group->links[i];
    assert(!"No receiving link"); return NULL;
}
static void rawMove(InputShare* root,LONG x,LONG y) {
    RAWMOUSE mouse={.lLastX=x,.lLastY=y}; shareRawMouse(root,(HANDLE)1,&mouse);
}
static void edge(InputShare* root,DWORD side) {
    root->cooldown=0;
    MSLLHOOKSTRUCT mouse={.pt={root->screen.left+(root->screen.right-root->screen.left)/2,root->screen.top+(root->screen.bottom-root->screen.top)/2}};
    if (side == SHARE_RIGHT) mouse.pt.x=root->screen.right-1;
    if (side == SHARE_LEFT) mouse.pt.x=root->screen.left;
    if (side == SHARE_DOWN) mouse.pt.y=root->screen.bottom-1;
    if (side == SHARE_UP) mouse.pt.y=root->screen.top;
    assert(!InputShare_mouse(root,WM_MOUSEMOVE,&mouse));
}
static void pinFixture(ShareIdentity* identity,const WCHAR* name) {
    BYTE fingerprint[32]; DWORD size=sizeof(fingerprint);
    assert(CertGetCertificateContextProperty(identity->certificate,CERT_SHA256_HASH_PROP_ID,fingerprint,&size));
    assert(shareTrust(name,fingerprint,TRUE) == 1);
}
static void checkConfiguration(void) {
    InputShare* root=InputShare_create(NULL,0); assert(root && !root->enabled && !root->thread);
    assert(InputShare_setComputer(root,1,L"PC-A") && InputShare_setComputer(root,2,L"PC-B") && InputShare_setComputer(root,3,L"PC-C"));
    assert(!InputShare_setComputer(root,4,L"PC-D") && !InputShare_setComputer(root,2,L"pc-a") && !InputShare_setComputer(root,1,root->snapshot.localName));
    InputShare_setLayout(root,SHARE_LAYOUT_GRID); InputShare_swapPositions(root,0,3);
    InputShare_selectComputer(root,3); InputShare_setSensitivity(root,175); InputShare_setAutoReconnect(root,FALSE);
    InputShare_setClipboardSharing(root,2,TRUE,FALSE);InputShare_setClipboardSharing(root,3,FALSE,TRUE);
    InputShare_destroy(root);
    root=InputShare_create(NULL,0); assert(root && !root->enabled && !root->thread);
    InputShareSnapshot state; InputShare_snapshot(root,&state);
    assert(state.layout == SHARE_LAYOUT_GRID && state.order[0] == 3 && state.order[3] == 0);
    assert(state.selectedComputer == 3 && state.sensitivity == 175 && !state.autoReconnect && !wcscmp(state.computers[2].name,L"PC-B"));
    assert(state.computers[1].textSharing&&state.computers[1].fileSharing);
    assert(state.computers[2].textSharing&&!state.computers[2].fileSharing);
    assert(!state.computers[3].textSharing&&state.computers[3].fileSharing);
    InputShare_setLayout(root,(InputShareLayout)-1); InputShare_setLayout(root,(InputShareLayout)9); InputShare_snapshot(root,&state); assert(state.layout == SHARE_LAYOUT_GRID);
    InputShare_destroy(root); RegDeleteTreeW(HKEY_CURRENT_USER,testRoot);
}
static void checkForgottenApprovals(void) {
    InputShare* root=InputShare_create(NULL,0); assert(root);
    const BYTE fingerprint[32]={1,2,3};
    LONG generations[3];
    for (int i=0;i<3;i++) {
        InputShare* link=root->group->links[i]; link->enabled=TRUE;
        generations[i]=link->trustGeneration;
        assert(shareRemember(link,nodeNames[i+1],fingerprint,generations[i]));
    }
    InputShare_forget(root);
    for (int i=0;i<3;i++) {
        InputShare* link=root->group->links[i];
        assert(shareTrust(nodeNames[i+1],fingerprint,FALSE) == 0);
        assert(!shareRemember(link,nodeNames[i+1],fingerprint,generations[i]));
        assert(shareTrust(nodeNames[i+1],fingerprint,FALSE) == 0);
    }
    InputShare_destroy(root); RegDeleteTreeW(HKEY_CURRENT_USER,testRoot);
}
static void checkDeferredHandoff(void) {
    InputShare* root=InputShare_create(NULL,0); assert(root); ShareGroup* group=root->group;
    root->enabled=TRUE; root->connected=TRUE; root->control=1;
    for (int i=0;i<3;i++) {
        group->links[i]->enabled=TRUE; group->links[i]->connected=TRUE; group->links[i]->working=TRUE;
        group->links[i]->deviceIndex=i+1; swprintf(group->names[i+1],INPUT_SHARE_NAME,L"TEST-%d",i);
    }
    InputShare* first=group->links[0]; InputShare* second=group->links[1];
    group->active=0; first->control=1; first->controlToken=10;
    assert(queuePacket(first,sharePacket(SP_KEY,'X',45,0,10)) && queuePacket(first,sharePacket(SP_KEY,'X',45,1,10)));
    groupBeginTransfer(first,SHARE_RIGHT,20000); assert(group->pending && group->transferTo == 2 && first->control == 1);
    SharePacket marker,oldDown,oldUp;
    assert(popPacket(first,&oldDown) && popPacket(first,&oldUp) && oldDown.type == SP_KEY && !oldDown.c && oldUp.c == 1);
    assert(popPacket(first,&marker) && marker.type == SP_RETURN && marker.b == 1);
    KBDLLHOOKSTRUCT key={.vkCode='B',.scanCode=48};
    assert(InputShare_keyboard(root,WM_KEYDOWN,&key) && InputShare_keyboard(root,WM_KEYUP,&key));
    SharePacket ack=sharePacket(SP_RELEASED,(LONG)marker.c,0,0,10); groupReleased(first,&ack);
    assert(group->pending && group->active == 1 && second->requestControl);
    SharePacket take; assert(popPacket(second,&take) && take.type == SP_TAKE && take.b == SHARE_RIGHT);
    second->control=1; second->requestControl=0; shareGroupGranted(second);
    SharePacket down,up;
    assert(popPacket(second,&down) && popPacket(second,&up));
    assert(down.type == SP_KEY && down.a == 'B' && !down.c && up.c == 1 && down.d == second->controlToken && up.d == second->controlToken);
    assert(!group->pending);
    group->pending=TRUE; group->transferFrom=1; group->transferTo=3; group->transferGeneration=55;
    InputShare_return(root); groupReleased(second,&(SharePacket){.a=55}); assert(group->active == -1 && !group->pending);
    for (int i=0;i<3;i++) { group->links[i]->connected=FALSE; group->links[i]->working=FALSE; }
    root->enabled=FALSE; InputShare_destroy(root); RegDeleteTreeW(HKEY_CURRENT_USER,testRoot);
}
static void checkSimultaneousTwoPeers(void) {
    stage="two-PC simultaneous connect";
    for (int i=0;i<2;i++) {
        assert(identityOpen(&identities[i],nodeNames[i],TRUE));
        if (i) pinFixture(&identities[i],nodeNames[i]);
        nodes[i]=InputShare_create(NULL,0); assert(nodes[i] && !nodes[i]->enabled);
        lstrcpynW(nodes[i]->snapshot.localName,nodeNames[i],INPUT_SHARE_NAME);
        for (int j=0;j<3;j++) lstrcpynW(nodes[i]->group->links[j]->snapshot.localName,nodeNames[i],INPUT_SHARE_NAME);
        swprintf(nodes[i]->group->settingsKey,512,L"%ls\\Two%d",testRoot,i); nodes[i]->group->listenPort=0;
        InputShare_setAutoReconnect(nodes[i],FALSE);
    }
    for (int i=0;i<2;i++) InputShare_enable(nodes[i],TRUE);
    ULONGLONG until=GetTickCount64()+10000;
    while ((!nodes[0]->group->listening || !nodes[1]->group->listening) && GetTickCount64() < until) Sleep(5);
    assert(nodes[0]->group->listening && nodes[1]->group->listening);
    // A completely unregistered incoming computer must reach the root snapshot.
    assert(InputShare_connect(nodes[0],nodeNames[1]));
    InputShareSnapshot pending; until=GetTickCount64()+10000;
    do { InputShare_snapshot(nodes[1],&pending); if (pending.pendingApproval) break; Sleep(5); } while (GetTickCount64() < until);
    assert(pending.pendingApproval && pending.pendingRequestId && pending.pendingComputer == 1);
    assert(!wcscmp(pending.pendingName,nodeNames[0]) && !wcscmp(pending.computers[1].name,nodeNames[0]));
    assert(InputShare_approveRequest(nodes[1],pending.pendingRequestId,TRUE));
    waitConnections(nodes[0],2); waitConnections(nodes[1],2);
    InputShare_disconnect(nodes[0]); InputShare_disconnect(nodes[1]);
    until=GetTickCount64()+5000;
    while ((groupDeviceLink(nodes[0]->group,1) || groupDeviceLink(nodes[1]->group,1)) && GetTickCount64() < until) Sleep(5);
    assert(!groupDeviceLink(nodes[0]->group,1) && !groupDeviceLink(nodes[1]->group,1));
    simultaneousConnect=CreateEventW(NULL,TRUE,FALSE,NULL); simultaneousResolvers=0; assert(simultaneousConnect);
    assert(InputShare_connect(nodes[0],nodeNames[1]) && InputShare_connect(nodes[1],nodeNames[0]));
    waitConnections(nodes[0],2); waitConnections(nodes[1],2);
    CloseHandle(simultaneousConnect); simultaneousConnect=NULL;
    // The single surviving connection carries input in either direction.
    edge(nodes[0],SHARE_RIGHT); waitMode(nodes[0],1); assert(nodes[1]->control == 2);
    InputShare* outgoing=groupDeviceLink(nodes[0]->group,1); assert(outgoing && outgoing->control == 1);
    SharePacket staleBusy=sharePacket(SP_BUSY,(LONG)outgoing->controlToken,SHARE_BUSY,0,0);
    assert(shareGroupPacket(outgoing,NULL,&staleBusy) && outgoing->control == 1 && nodes[0]->control == 1);
    InputShare_return(nodes[0]); waitMode(nodes[0],0);
    until=GetTickCount64()+5000; while (nodes[1]->control && GetTickCount64() < until) Sleep(5); assert(!nodes[1]->control);
    InputShare_setEdgeSwitching(nodes[1],FALSE); edge(nodes[0],SHARE_RIGHT); waitMode(nodes[0],0);
    InputShare_snapshot(nodes[0],&pending); assert(pending.error == SHARE_EDGES_DISABLED && pending.connectedComputers == 2);
    InputShare_setEdgeSwitching(nodes[1],TRUE); InputShare_recordHotkey(nodes[1],TRUE);
    edge(nodes[0],SHARE_RIGHT); waitMode(nodes[0],0);
    InputShare_snapshot(nodes[0],&pending); assert(pending.error == SHARE_RECORDING_ACTIVE && pending.connectedComputers == 2);
    InputShare_recordHotkey(nodes[1],FALSE);
    edge(nodes[1],SHARE_RIGHT); waitMode(nodes[1],1); assert(nodes[0]->control == 2);
    InputShare_return(nodes[1]); waitMode(nodes[1],0);
    for (int i=0;i<2;i++) { InputShare_destroy(nodes[i]); nodes[i]=NULL; identityClose(&identities[i]); }
    RegDeleteTreeW(HKEY_CURRENT_USER,testRoot);
}
static void checkFourNodes(void) {
    for (int i=0;i<4;i++) {
        assert(identityOpen(&identities[i],nodeNames[i],TRUE)); pinFixture(&identities[i],nodeNames[i]);
        nodes[i]=InputShare_create(NULL,0); assert(nodes[i] && !nodes[i]->enabled);
        lstrcpynW(nodes[i]->snapshot.localName,nodeNames[i],INPUT_SHARE_NAME);
        for (int j=0;j<3;j++) lstrcpynW(nodes[i]->group->links[j]->snapshot.localName,nodeNames[i],INPUT_SHARE_NAME);
        swprintf(nodes[i]->group->settingsKey,512,L"%ls\\Node%d",testRoot,i); nodes[i]->group->listenPort=0;
    }
    for (int i=1;i<4;i++) InputShare_enable(nodes[i],TRUE);
    ULONGLONG until=GetTickCount64()+10000;
    while ((!nodes[1]->group->listening || !nodes[2]->group->listening || !nodes[3]->group->listening) && GetTickCount64() < until) Sleep(5);
    assert(nodes[1]->group->listening && nodes[2]->group->listening && nodes[3]->group->listening);
    InputShare* source=nodes[0]; for (int i=1;i<4;i++) assert(InputShare_setComputer(source,i,nodeNames[i]));
    InputShare_enable(source,TRUE); waitConnections(source,4);
    for (int i=1;i<4;i++) waitConnections(nodes[i],2);
    stage="row initial"; edge(source,SHARE_RIGHT); waitMode(source,1);
    KBDLLHOOKSTRUCT key={.vkCode='A',.scanCode=30}; MSLLHOOKSTRUCT mouse={0};
    assert(InputShare_keyboard(source,WM_KEYDOWN,&key)); assert(InputShare_mouse(source,WM_LBUTTONDOWN,&mouse));
    waitHeld(nodes[1],'A',TRUE,1);
    stage="row first transfer"; rawMove(source,source->screen.right-source->screen.left+50,0); waitMode(source,2); waitHeld(nodes[2],'A',TRUE,1);
    assert(!nodes[1]->control);
    for (int i=0;i<3;i++) assert(!nodes[1]->group->links[i]->heldKeys['A'].down && !nodes[1]->group->links[i]->heldButtons);
    assert(InputShare_keyboard(source,WM_KEYUP,&key)); assert(InputShare_mouse(source,WM_LBUTTONUP,&mouse)); waitHeld(nodes[2],'A',FALSE,0);
    stage="row second transfer"; rawMove(source,source->screen.right-source->screen.left+50,0); waitMode(source,3);
    InputShare_return(source); waitMode(source,0);
    InputShare_setLayout(source,SHARE_LAYOUT_GRID);
    stage="grid down"; edge(source,SHARE_DOWN); waitMode(source,2);
    rawMove(source,source->screen.right-source->screen.left+50,0); waitMode(source,3);
    stage="grid up"; rawMove(source,0,-(source->screen.bottom-source->screen.top+50)); waitMode(source,1);
    rawMove(source,-(source->screen.right-source->screen.left+50),0); waitMode(source,0);
    edge(source,SHARE_DOWN); waitMode(source,2);
    InputShare* receiver=receivingLink(nodes[2]); POINT before=receiver->receivedPoint;
    rawMove(source,10,10);
    until=GetTickCount64()+5000; while (receiver->receivedPoint.x != before.x+10 && GetTickCount64() < until) Sleep(5);
    before=receiver->receivedPoint; InputShare_setSensitivity(source,150); rawMove(source,2,2);
    until=GetTickCount64()+5000; while ((receiver->receivedPoint.x != before.x+3 || receiver->receivedPoint.y != before.y+3) && GetTickCount64() < until) Sleep(5);
    assert(receiver->receivedPoint.x == before.x+3 && receiver->receivedPoint.y == before.y+3);
    before=receiver->receivedPoint; InputShare_setSensitivity(source,25);
    for (int i=0;i<4;i++) rawMove(source,1,1);
    until=GetTickCount64()+5000; while (receiver->receivedPoint.x != before.x+1 && GetTickCount64() < until) Sleep(5);
    assert(receiver->receivedPoint.x == before.x+1 && receiver->receivedPoint.y == before.y+1); InputShare_setSensitivity(source,100);
    // Another physical controller may connect, but cannot take over an owned PC.
    assert(InputShare_setComputer(nodes[1],2,nodeNames[2])); waitConnections(nodes[1],3);
    InputShare_swapPositions(nodes[1],1,2); edge(nodes[1],SHARE_RIGHT); waitMode(nodes[1],0);
    assert(source->control == 1 && nodes[2]->control == 2); waitConnections(source,4);
    // Only the failed link retries; input to the other PC remains active.
    SetEvent(nodes[3]->group->links[0]->abort); SetEvent(nodes[3]->group->links[0]->wake);
    waitConnections(source,3); assert(source->control == 1 && nodes[2]->control == 2); waitConnections(source,4);
    InputShare_setAutoReconnect(source,FALSE);
    SetEvent(nodes[3]->group->links[0]->abort); SetEvent(nodes[3]->group->links[0]->wake); waitConnections(source,3);
    Sleep(1800); waitConnections(source,3); InputShare_setAutoReconnect(source,TRUE); waitConnections(source,4);
    InputShare_selectComputer(source,3); InputShare_disconnect(source); waitConnections(source,3);
    Sleep(1800); waitConnections(source,3);
    // A free transport does not allow a fifth registered computer to join.
    ShareIdentity outsiderIdentity={0}; assert(identityOpen(&outsiderIdentity,L"OUTSIDER",TRUE));
    InputShare* outsider=shareCreatePeer(NULL,0,FALSE); assert(outsider); outsider->enabled=TRUE;
    lstrcpyW(outsider->snapshot.localName,L"OUTSIDER"); InputShareError outsideError=SHARE_OK;
    SOCKET outsideSocket=shareConnectSocket(outsider,nodeNames[0],&outsideError); assert(outsideSocket != INVALID_SOCKET && outsideError == SHARE_OK);
    ShareTls* outsideTls=calloc(1,sizeof(*outsideTls)); assert(outsideTls); outsideTls->socket=outsideSocket; outsideTls->stop=outsider->abort;
    assert(tlsHandshake(outsideTls,&outsiderIdentity,FALSE,nodeNames[0]));
    assert(!sharePair(outsider,outsideTls,FALSE,nodeNames[0],L"127.0.0.1") && outsider->snapshot.error == SHARE_CAPACITY);
    tlsClose(outsideTls); free(outsideTls); InputShare_destroy(outsider); identityClose(&outsiderIdentity);
    InputShareSnapshot capacity; InputShare_snapshot(source,&capacity); assert(!wcscmp(capacity.computers[3].name,nodeNames[3]));
    assert(InputShare_connect(source,nodeNames[3])); waitConnections(source,4);
    assert(source->control == 1 && nodes[2]->control == 2);
    // Physical input at the receiving machine returns control without disconnecting.
    MSLLHOOKSTRUCT local={.pt={100,100}}; assert(!InputShare_mouse(nodes[2],WM_MOUSEMOVE,&local)); waitMode(source,0); waitConnections(source,4);
    HANDLE threads[16]; int count=0;
    for (int i=0;i<4;i++) {
        assert(DuplicateHandle(GetCurrentProcess(),nodes[i]->thread,GetCurrentProcess(),&threads[count++],0,FALSE,DUPLICATE_SAME_ACCESS));
        for (int j=0;j<3;j++) assert(DuplicateHandle(GetCurrentProcess(),nodes[i]->group->links[j]->thread,GetCurrentProcess(),&threads[count++],0,FALSE,DUPLICATE_SAME_ACCESS));
    }
    for (int i=0;i<4;i++) { InputShare_destroy(nodes[i]); nodes[i]=NULL; }
    assert(WaitForMultipleObjects((DWORD)count,threads,TRUE,10000) == WAIT_OBJECT_0);
    for (int i=0;i<count;i++) CloseHandle(threads[i]);
    for (int i=0;i<4;i++) identityClose(&identities[i]);
}
int main(void) {
    _set_error_mode(_OUT_TO_STDERR);
    swprintf(testRoot,256,L"Software\\SystemTransparency.Tests\\Group-%lu",GetCurrentProcessId());
    WSADATA winsock; assert(!WSAStartup(MAKEWORD(2,2),&winsock));
    checkConfiguration(); checkForgottenApprovals(); checkDeferredHandoff(); checkSimultaneousTwoPeers(); checkFourNodes();
    for (int i=0;i<injectedCount;i++) assert((injected[i].type == INPUT_MOUSE ? injected[i].mi.dwExtraInfo : injected[i].ki.dwExtraInfo) == SHARE_INPUT_MARK);
    RegDeleteTreeW(HKEY_CURRENT_USER,testRoot); WSACleanup();
    puts("PC sharing: production TCP connector and real TLS, unregistered incoming approval, simultaneous two-PC Connect without retry, bidirectional control, three peers, row/grid handovers, input cleanup/order, controller arbitration, fractional sensitivity, isolated retries, saved layout and shutdown passed.");
    return 0;
}
