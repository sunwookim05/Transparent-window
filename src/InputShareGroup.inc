/* Up to three independent Schannel sessions share one local input owner.
 * No network or registry I/O is performed while the routing lock is held. */
struct ShareGroup {
    InputShare* root;
    InputShare* links[INPUT_SHARE_COMPUTERS-1];
    SRWLOCK lock;
    SRWLOCK identityLock;
    WCHAR names[INPUT_SHARE_COMPUTERS][INPUT_SHARE_NAME];
    WCHAR settingsKey[512];
    InputShareLayout layout;
    int order[INPUT_SHARE_COMPUTERS], selected, active, transferTo, transferFrom;
    BOOL autoReconnect, pending, dialer[INPUT_SHARE_COMPUTERS], suspended[INPUT_SHARE_COMPUTERS], manual[INPUT_SHARE_COMPUTERS];
    volatile LONG listening;
    BOOL previouslyEnabled;
    BOOL blocked[INPUT_SHARE_COMPUTERS], transferKeys[256], localReleased;
    BOOL capturedKeys[256]; DWORD capturedButtons;
    DWORD transferButtons, generation, transferGeneration, transferSide, transferPosition, originSide, originPosition;
    ULONGLONG retryAt[INPUT_SHARE_COMPUTERS], deadline;
    ULONGLONG busyUntil;
    InputShareError busyError;
    unsigned failures[INPUT_SHARE_COMPUTERS];
    InputShareStatus states[INPUT_SHARE_COMPUTERS];
    InputShareError errors[INPUT_SHARE_COMPUTERS];
    USHORT listenPort;
    DWORD clipboardMasks[INPUT_SHARE_COMPUTERS];
    WCHAR mainComputer[INPUT_SHARE_NAME],mainAuthor[INPUT_SHARE_NAME];
    ULONGLONG mainRevision;
    BOOL audioEnabled[INPUT_SHARE_COMPUTERS];
    int audioVolume[INPUT_SHARE_COMPUTERS];
    BOOL mediaEnabled[INPUT_SHARE_COMPUTERS];
};
enum { SHARE_RIGHT, SHARE_LEFT, SHARE_DOWN, SHARE_UP };
static DWORD WINAPI shareGroupListener(void* parameter);
static void shareGroupCancel(InputShare* root, BOOL warp);

static BOOL groupReadDword(HKEY key,const WCHAR* name,DWORD* value) {
    DWORD type=0,size=sizeof(*value);
    return RegQueryValueExW(key,name,NULL,&type,(BYTE*)value,&size) == ERROR_SUCCESS && type == REG_DWORD && size == sizeof(*value);
}
static BOOL groupReadName(HKEY key,const WCHAR* name,WCHAR* value) {
    DWORD type=0,size=INPUT_SHARE_NAME*sizeof(WCHAR); WCHAR text[INPUT_SHARE_NAME]={0};
    if (RegQueryValueExW(key,name,NULL,&type,(BYTE*)text,&size) != ERROR_SUCCESS || type != REG_SZ ||
            size < sizeof(WCHAR) || size > sizeof(text) || size%sizeof(WCHAR) || text[size/sizeof(WCHAR)-1] ||
            (*text && !InputShare_validName(text))) return FALSE;
    lstrcpynW(value,text,INPUT_SHARE_NAME); return TRUE;
}
static InputShare* groupDeviceLink(ShareGroup* group,int device) {
    for (int i=0;i<3;i++) {
        InputShare* link=group->links[i];
        if (link && link->deviceIndex == device && (link->working || link->connected)) return link;
    }
    return NULL;
}
static BOOL groupNamesEqual(const WCHAR* first,const WCHAR* second) {
    return shareNameMatches(first,second) || shareNameMatches(second,first);
}
static void groupChanged(InputShare* root) {
    InterlockedExchange(&root->saveSettings,1); SetEvent(root->wake); shareNotify(root);
    if (!root->owner && !root->thread) InputShare_flushSettings(root);
}
static void shareGroupSave(InputShare* root) {
    ShareGroup* group=root->group; if (!group || !root->facade) return;
    WCHAR names[4][INPUT_SHARE_NAME],mainComputer[INPUT_SHARE_NAME],mainAuthor[INPUT_SHARE_NAME];
    ULONGLONG mainRevision;
    DWORD order[4],dialers[4],clipboards[4],audioEnabled[4],audioVolumes[4],mediaEnabled[4],layout,selected,reconnect,sensitivity;
    AcquireSRWLockShared(&group->lock);
    memcpy(names,group->names,sizeof(names));
    for (int i=0;i<4;i++) { order[i]=(DWORD)group->order[i]; dialers[i]=group->dialer[i] != FALSE; clipboards[i]=group->clipboardMasks[i]; audioEnabled[i]=group->audioEnabled[i] != FALSE; audioVolumes[i]=(DWORD)group->audioVolume[i]; mediaEnabled[i]=group->mediaEnabled[i] != FALSE; }
    lstrcpynW(mainComputer,group->mainComputer,INPUT_SHARE_NAME);lstrcpynW(mainAuthor,group->mainAuthor,INPUT_SHARE_NAME);mainRevision=group->mainRevision;
    layout=(DWORD)group->layout; selected=(DWORD)group->selected; reconnect=group->autoReconnect != FALSE; sensitivity=(DWORD)root->sensitivity;
    ReleaseSRWLockShared(&group->lock);
    HKEY key;
    if (RegCreateKeyExW(HKEY_CURRENT_USER,group->settingsKey,0,NULL,0,KEY_SET_VALUE,NULL,&key,NULL) != ERROR_SUCCESS) return;
    DWORD version=1;
    RegSetValueExW(key,L"GroupVersion",0,REG_DWORD,(BYTE*)&version,sizeof(version));
    RegSetValueExW(key,L"Layout",0,REG_DWORD,(BYTE*)&layout,sizeof(layout));
    RegSetValueExW(key,L"SelectedComputer",0,REG_DWORD,(BYTE*)&selected,sizeof(selected));
    RegSetValueExW(key,L"AutoReconnect",0,REG_DWORD,(BYTE*)&reconnect,sizeof(reconnect));
    RegSetValueExW(key,L"Sensitivity",0,REG_DWORD,(BYTE*)&sensitivity,sizeof(sensitivity));
    RegSetValueExW(key,L"AudioMain",0,REG_SZ,(BYTE*)mainComputer,(DWORD)((wcslen(mainComputer)+1)*sizeof(WCHAR)));
    RegSetValueExW(key,L"AudioAuthor",0,REG_SZ,(BYTE*)mainAuthor,(DWORD)((wcslen(mainAuthor)+1)*sizeof(WCHAR)));
    RegSetValueExW(key,L"AudioRevision",0,REG_QWORD,(BYTE*)&mainRevision,sizeof(mainRevision));
    for (int i=0;i<4;i++) {
        WCHAR value[48]; swprintf(value,48,L"Position%d",i);
        RegSetValueExW(key,value,0,REG_DWORD,(BYTE*)&order[i],sizeof(DWORD));
        if (!i) continue;
        swprintf(value,48,L"Computer%d",i);
        RegSetValueExW(key,value,0,REG_SZ,(BYTE*)names[i],(DWORD)((wcslen(names[i])+1)*sizeof(WCHAR)));
        swprintf(value,48,L"Dialer%d",i);
        RegSetValueExW(key,value,0,REG_DWORD,(BYTE*)&dialers[i],sizeof(DWORD));
        swprintf(value,48,L"Clipboard%d",i);
        RegSetValueExW(key,value,0,REG_DWORD,(BYTE*)&clipboards[i],sizeof(DWORD));
        swprintf(value,48,L"AudioEnabled%d",i);RegSetValueExW(key,value,0,REG_DWORD,(BYTE*)&audioEnabled[i],sizeof(DWORD));
        swprintf(value,48,L"AudioVolume%d",i);RegSetValueExW(key,value,0,REG_DWORD,(BYTE*)&audioVolumes[i],sizeof(DWORD));
        swprintf(value,48,L"MediaEnabled%d",i);RegSetValueExW(key,value,0,REG_DWORD,(BYTE*)&mediaEnabled[i],sizeof(DWORD));
    }
    RegCloseKey(key);
}
static void shareGroupSnapshot(InputShare* root,InputShareSnapshot* snapshot) {
    ShareGroup* group=root->group;
    AcquireSRWLockShared(&root->stateLock); *snapshot=root->snapshot; ReleaseSRWLockShared(&root->stateLock);
    snapshot->enabled=root->enabled != 0; snapshot->edgeSwitching=root->edgeSwitching != 0;
    snapshot->controlling=root->control == 1; snapshot->receiving=root->control == 2;
    snapshot->hotkeyModifiers=root->hotkeyModifiers; snapshot->hotkeyKey=root->hotkeyKey;
    snapshot->recordingHotkey=root->recordingHotkey; snapshot->sensitivity=root->sensitivity;
    snapshot->connectedComputers=1; snapshot->activeComputer=0; snapshot->pendingApproval=FALSE;
    ULONGLONG now=GetTickCount64();
    AcquireSRWLockShared(&group->lock);
    snapshot->layout=group->layout; snapshot->selectedComputer=group->selected; snapshot->autoReconnect=group->autoReconnect;
    memcpy(snapshot->order,group->order,sizeof(group->order));
    lstrcpynW(snapshot->mainComputer,group->mainComputer,INPUT_SHARE_NAME);
    snapshot->isMainComputer=*group->mainComputer && groupNamesEqual(group->mainComputer,root->snapshot.localName);
    memset(snapshot->computers,0,sizeof(snapshot->computers));
    lstrcpynW(snapshot->computers[0].name,root->snapshot.localName,INPUT_SHARE_NAME);
    snapshot->computers[0].connected=TRUE; snapshot->computers[0].status=SHARE_CONNECTED;
    for (int device=1;device<4;device++) {
        InputShareComputer* computer=&snapshot->computers[device];
        lstrcpynW(computer->name,group->names[device],INPUT_SHARE_NAME);
        computer->status=root->enabled ? group->states[device] : SHARE_OFF; computer->error=group->errors[device];
        computer->textSharing=(group->clipboardMasks[device]&1) != 0;
        computer->fileSharing=(group->clipboardMasks[device]&2) != 0;
        InputShare* link=groupDeviceLink(group,device);
        if (link) {
            InputShareSnapshot peer; InputShare_snapshot(link,&peer);
            computer->status=peer.status; computer->error=peer.error;
            computer->connected=link->connected != 0; computer->pendingApproval=peer.pendingApproval;
            computer->clipboardSupported=link->connected && link->clipboardPeer;
            computer->peerTextSharing=(link->clipboardRemoteMask&1) != 0;
            computer->peerFileSharing=(link->clipboardRemoteMask&2) != 0;
            if (!*computer->name && peer.pendingApproval && *link->reservedName) lstrcpynW(computer->name,link->reservedName,INPUT_SHARE_NAME);
            if (peer.pendingApproval && !snapshot->pendingApproval) {
                snapshot->pendingApproval=TRUE;
                snapshot->pendingRequestId=peer.pendingRequestId; snapshot->pendingComputer=device;
                lstrcpynW(snapshot->pendingName,peer.pendingName,INPUT_SHARE_NAME);
                lstrcpynW(snapshot->pendingAddress,peer.pendingAddress,64);
            }
        }
        if (computer->connected) snapshot->connectedComputers++;
        clipSnapshot(root,device,computer);
        audioSnapshot(root,device,computer);
        mediaSnapshot(root,device,computer);
        if (root->enabled && !computer->connected && !link && *computer->name && group->autoReconnect &&
                group->dialer[device] && !group->suspended[device] && !group->blocked[device]) {
            computer->status=SHARE_RECONNECTING;
            computer->reconnectSeconds=group->retryAt[device] > now ? (UINT)((group->retryAt[device]-now+999)/1000) : 0;
        }
    }
    if (group->active >= 0 && group->active < 3 && root->control == 1)
        snapshot->activeComputer=group->links[group->active]->deviceIndex;
    InputShareComputer* selected=&snapshot->computers[group->selected];
    snapshot->status=snapshot->pendingApproval ? SHARE_APPROVAL : selected->status;
    snapshot->error=selected->error; lstrcpynW(snapshot->peerName,selected->name,INPUT_SHARE_NAME);
    if (group->busyUntil > now) { snapshot->status=SHARE_FAILED; snapshot->error=group->busyError; }
    if (root->snapshot.status == SHARE_FAILED && root->snapshot.error != SHARE_OK) {
        snapshot->status=SHARE_FAILED; snapshot->error=root->snapshot.error;
    }
    int localPosition=0,peerPosition=0;
    for (int i=0;i<4;i++) { if (!group->order[i]) localPosition=i; if (group->order[i] == group->selected) peerPosition=i; }
    snapshot->peerOnLeft=peerPosition < localPosition;
    ReleaseSRWLockShared(&group->lock);
}
static void shareGroupConnectionChanged(InputShare* link) {
    InputShare* root=link->groupRoot; if (!root) return;
    ShareGroup* group=root->group; int connected=0;
    AcquireSRWLockShared(&group->lock);
    for (int i=0;i<3;i++) if (group->links[i] && group->links[i]->connected) connected++;
    ReleaseSRWLockShared(&group->lock); InterlockedExchange(&root->connected,connected != 0);
}
static int groupNeighbor(ShareGroup* group,int device,DWORD side) {
    int position=-1;
    for (int i=0;i<4;i++) if (group->order[i] == device) position=i;
    if (position < 0 || side > SHARE_UP) return -1;
    int columns=group->layout == SHARE_LAYOUT_GRID ? 2 : 4;
    int x=position%columns,y=position/columns;
    for (int step=0;step<3;step++) {
        x+=side == SHARE_RIGHT ? 1 : side == SHARE_LEFT ? -1 : 0;
        y+=side == SHARE_DOWN ? 1 : side == SHARE_UP ? -1 : 0;
        if (x < 0 || x >= columns || y < 0 || y >= 4/columns) return -1;
        int next=group->order[y*columns+x];
        if (!next) return 0;
        InputShare* link=groupDeviceLink(group,next);
        if (link && link->connected && !link->releaseControl) return next;
    }
    return -1;
}
static POINT groupEntry(RECT screen,DWORD side,DWORD position) {
    position=min(position,65535);
    LONG x=screen.left+(LONG)((LONGLONG)position*max(1,screen.right-screen.left-1)/65535);
    LONG y=screen.top+(LONG)((LONGLONG)position*max(1,screen.bottom-screen.top-1)/65535);
    if (side == SHARE_RIGHT) x=screen.left+2;
    if (side == SHARE_LEFT) x=screen.right-3;
    if (side == SHARE_DOWN) y=screen.top+2;
    if (side == SHARE_UP) y=screen.bottom-3;
    return (POINT){x,y};
}
static void groupClearQueue(InputShare* root) { SharePacket packet; while (popPacket(root,&packet)) { } InterlockedExchange(&root->queueFailed,0); }
static void groupTakeLocked(InputShare* root,InputShare* link,DWORD side,DWORD position,BOOL snapshotKeys) {
    ShareGroup* group=root->group;
    if (snapshotKeys) {
        memcpy(group->transferKeys,root->physicalKeys,sizeof(group->transferKeys)); group->transferButtons=root->physicalButtons;
        memcpy(group->capturedKeys,root->physicalKeys,sizeof(group->capturedKeys)); group->capturedButtons=root->physicalButtons;
    }
    memcpy(link->physicalKeys,group->transferKeys,sizeof(link->physicalKeys)); link->physicalButtons=group->transferButtons;
    if (!++group->generation) ++group->generation;
    link->controlToken=group->generation; link->entrySide=side;
    group->busyUntil=0;
    group->active=link->linkIndex; group->pending=TRUE; group->transferFrom=-1; group->deadline=GetTickCount64()+3000;
    InterlockedExchange(&root->control,1); InterlockedExchange(&link->requestControl,1);
    SharePacket take=sharePacket(SP_TAKE,(LONG)position,(LONG)side,(LONG)link->controlToken,0);
    queuePacket(link,take);
}

BOOL InputShare_setComputer(InputShare* root,int computer,const WCHAR* name) {
    if (!root || !root->facade || computer < 1 || computer > 3 || !name || (*name && !InputShare_validName(name))) return FALSE;
    ShareGroup* group=root->group; BOOL valid=TRUE;
    AcquireSRWLockExclusive(&group->lock);
    if (*name && groupNamesEqual(name,root->snapshot.localName)) valid=FALSE;
    for (int i=1;i<4;i++) if (i != computer && *name && *group->names[i] && groupNamesEqual(name,group->names[i])) valid=FALSE;
    InputShare* link=groupDeviceLink(group,computer);
    if (valid && wcscmp(name,group->names[computer])) {
        BOOL newPeer=!*name || !*group->names[computer] || !groupNamesEqual(name,group->names[computer]);
        if (link) { InterlockedExchange(&link->disconnect,1); SetEvent(link->abort); SetEvent(link->wake); }
        lstrcpynW(group->names[computer],name,INPUT_SHARE_NAME);
        group->suspended[computer]=FALSE; group->blocked[computer]=FALSE; group->dialer[computer]=TRUE;
        group->retryAt[computer]=0; group->failures[computer]=0;
        if (newPeer) { group->clipboardMasks[computer]=3; group->audioEnabled[computer]=FALSE;group->audioVolume[computer]=100;group->mediaEnabled[computer]=TRUE; }
    }
    ReleaseSRWLockExclusive(&group->lock);
    if (valid) { audioRefresh(root,computer,TRUE); groupChanged(root); }
    return valid;
}
void InputShare_selectComputer(InputShare* root,int computer) {
    if (!root || !root->facade || computer < 1 || computer > 3) return;
    AcquireSRWLockExclusive(&root->group->lock); root->group->selected=computer; ReleaseSRWLockExclusive(&root->group->lock); groupChanged(root);
}
void InputShare_setLayout(InputShare* root,InputShareLayout layout) {
    if (!root || !root->facade || (unsigned)layout > SHARE_LAYOUT_GRID) return;
    shareGroupReturn(root);
    AcquireSRWLockExclusive(&root->group->lock); root->group->layout=layout; ReleaseSRWLockExclusive(&root->group->lock); groupChanged(root);
}
void InputShare_swapPositions(InputShare* root,int first,int second) {
    if (!root || !root->facade || first < 0 || first > 3 || second < 0 || second > 3 || first == second) return;
    shareGroupReturn(root);
    AcquireSRWLockExclusive(&root->group->lock);
    int value=root->group->order[first]; root->group->order[first]=root->group->order[second]; root->group->order[second]=value;
    ReleaseSRWLockExclusive(&root->group->lock); groupChanged(root);
}
void InputShare_setSensitivity(InputShare* root,int percent) {
    if (!root) return;
    root->sensitivity=max(25,min(300,percent)); root->remainderX=root->remainderY=0;
    if (root->facade) groupChanged(root);
}
void InputShare_setAutoReconnect(InputShare* root,BOOL enabled) {
    if (!root || !root->facade) return;
    AcquireSRWLockExclusive(&root->group->lock); root->group->autoReconnect=enabled != FALSE; ReleaseSRWLockExclusive(&root->group->lock); groupChanged(root);
}
void InputShare_setClipboardSharing(InputShare* root,int computer,BOOL text,BOOL files) {
    if (!root || !root->facade || computer < 1 || computer > 3) return;
    AcquireSRWLockExclusive(&root->group->lock);
    root->group->clipboardMasks[computer]=(text ? 1u : 0u)|(files ? 2u : 0u);
    ReleaseSRWLockExclusive(&root->group->lock);
    clipPolicyChanged(root,computer); groupChanged(root);
}

static InputShare* shareGroupCreate(InputShare* root,BOOL enabled) {
    root->enabled=FALSE;
    ShareGroup* group=calloc(1,sizeof(*group));
    if (!group) { InputShare_destroy(root); return NULL; }
    root->group=group; root->facade=TRUE; group->root=root;
    group->selected=1; group->active=group->transferTo=group->transferFrom=-1;
    group->autoReconnect=TRUE; group->listenPort=INPUT_SHARE_PORT;
    lstrcpynW(group->settingsKey,SHARE_SETTINGS_KEY,512);
    for (int i=0;i<4;i++) { group->order[i]=i; group->states[i]=SHARE_READY; group->clipboardMasks[i]=3; group->audioVolume[i]=100; group->mediaEnabled[i]=TRUE; }
    HKEY key; DWORD version=0;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,SHARE_SETTINGS_KEY,0,KEY_QUERY_VALUE,&key) == ERROR_SUCCESS) {
        DWORD value;
        groupReadDword(key,L"GroupVersion",&version);
        if (version == 1) {
            if (groupReadDword(key,L"Layout",&value) && value <= SHARE_LAYOUT_GRID) group->layout=(InputShareLayout)value;
            if (groupReadDword(key,L"SelectedComputer",&value) && value >= 1 && value <= 3) group->selected=(int)value;
            if (groupReadDword(key,L"AutoReconnect",&value) && value <= 1) group->autoReconnect=(BOOL)value;
            if (groupReadDword(key,L"Sensitivity",&value) && value >= 25 && value <= 300) root->sensitivity=(int)value;
            DWORD revisionType=0,revisionSize=sizeof(group->mainRevision);
            if (!groupReadName(key,L"AudioMain",group->mainComputer) || !groupReadName(key,L"AudioAuthor",group->mainAuthor) ||
                RegQueryValueExW(key,L"AudioRevision",NULL,&revisionType,(BYTE*)&group->mainRevision,&revisionSize) != ERROR_SUCCESS || revisionType != REG_QWORD || revisionSize != sizeof(group->mainRevision) ||
                group->mainRevision > 0x7fffffffffffffffULL || (group->mainRevision && !*group->mainAuthor) || (!group->mainRevision && (*group->mainAuthor || *group->mainComputer))) {
                group->mainComputer[0]=group->mainAuthor[0]=0;group->mainRevision=0;
            }
            int order[4]; unsigned seen=0;
            for (int i=0;i<4;i++) {
                WCHAR field[48]; swprintf(field,48,L"Position%d",i);
                if (!groupReadDword(key,field,&value) || value > 3 || (seen & (1u<<value))) { seen=0; break; }
                seen|=1u<<value; order[i]=(int)value;
            }
            if (seen == 15) memcpy(group->order,order,sizeof(order));
            for (int i=1;i<4;i++) {
                WCHAR field[48],name[INPUT_SHARE_NAME]={0}; swprintf(field,48,L"Computer%d",i);
                if (groupReadName(key,field,name)) {
                    BOOL valid=!*name || !groupNamesEqual(name,root->snapshot.localName);
                    for (int j=1;j<i;j++) if (*name && *group->names[j] && groupNamesEqual(name,group->names[j])) valid=FALSE;
                    if (valid) lstrcpynW(group->names[i],name,INPUT_SHARE_NAME);
                }
                swprintf(field,48,L"Dialer%d",i); value=1;
                group->dialer[i]=!groupReadDword(key,field,&value) || value == 1;
                swprintf(field,48,L"Clipboard%d",i);
                if (groupReadDword(key,field,&value) && value <= 3) group->clipboardMasks[i]=value;
                swprintf(field,48,L"AudioEnabled%d",i);if(groupReadDword(key,field,&value)&&value<=1)group->audioEnabled[i]=(BOOL)value;
                swprintf(field,48,L"AudioVolume%d",i);if(groupReadDword(key,field,&value)&&value<=100)group->audioVolume[i]=(int)value;
                swprintf(field,48,L"MediaEnabled%d",i);if(groupReadDword(key,field,&value)&&value<=1)group->mediaEnabled[i]=(BOOL)value;
            }
        }
        RegCloseKey(key);
    }
    if (version != 1 && *root->snapshot.peerName && !groupNamesEqual(root->snapshot.peerName,root->snapshot.localName)) {
        lstrcpynW(group->names[1],root->snapshot.peerName,INPUT_SHARE_NAME); group->dialer[1]=TRUE;
        if (root->snapshot.peerOnLeft) { group->order[0]=1; group->order[1]=0; }
    }
    for (int i=0;i<3;i++) {
        InputShare* link=shareCreatePeer(NULL,0,FALSE);
        if (!link) { InputShare_destroy(root); return NULL; }
        group->links[i]=link; link->group=group; link->groupRoot=root; link->linkIndex=i;
        InterlockedIncrement(&root->references);
    }
    root->clipboard=clipCreate(root);
    root->audio=audioCreate(root);
    root->media=mediaCreate(root);
    if (enabled) InputShare_enable(root,TRUE);
    return root;
}
static void shareGroupDestroy(InputShare* root) {
    ShareGroup* group=root->group;
    for (int i=0;i<3;i++) if (group->links[i]) {
        InputShare* link=group->links[i];
        InterlockedExchange(&link->closing,1); InterlockedExchange(&link->enabled,0);
        SetEvent(link->stop); SetEvent(link->abort); SetEvent(link->wake); SetEvent(link->approvalEvent);
    }
    for (int i=0;i<3;i++) if (group->links[i]) InputShare_destroy(group->links[i]);
}
static void shareGroupEnable(InputShare* root,BOOL enabled) {
    ShareGroup* group=root->group;
    if (!enabled) shareGroupReturn(root);
    clipEnable(root,enabled);
    audioRefresh(root,0,TRUE);
    if (enabled) root->screen=shareScreen();
    AcquireSRWLockExclusive(&group->lock);
    if (enabled && !group->previouslyEnabled) for (int i=1;i<4;i++) group->suspended[i]=FALSE;
    if (!enabled) memset(group->manual,0,sizeof(group->manual));
    group->previouslyEnabled=enabled;
    ReleaseSRWLockExclusive(&group->lock);
    for (int i=0;i<3;i++) InputShare_enable(group->links[i],enabled);
    if (enabled && !root->thread) {
        AcquireSRWLockExclusive(&group->lock);
        for (int i=1;i<4;i++) group->suspended[i]=FALSE;
        ReleaseSRWLockExclusive(&group->lock);
        InterlockedIncrement(&root->references);
        for (int i=0;i<3;i++) InterlockedIncrement(&group->links[i]->references);
        root->thread=CreateThread(NULL,0,shareGroupListener,root,0,NULL);
        if (!root->thread) {
            for (int i=0;i<3;i++) shareReleaseReference(group->links[i]);
            InterlockedDecrement(&root->references); InterlockedExchange(&root->enabled,0);
            shareStatus(root,SHARE_FAILED,SHARE_NETWORK_ERROR);
        }
    }
    shareSave(root); SetEvent(root->wake); shareNotify(root);
}
static BOOL groupAssignLocked(ShareGroup* group,int device,SOCKET incoming) {
    if (device > 0) {
        InputShare* existing=groupDeviceLink(group,device);
        if (existing) {
            if (!existing->disconnect) group->manual[device]=FALSE;
            return !existing->disconnect;
        }
    }
    for (int i=0;i<3;i++) {
        InputShare* link=group->links[i];
        if (link->working || link->connected || link->closing || !link->enabled) continue;
        link->deviceIndex=device; link->incoming=incoming; link->inbound=incoming != INVALID_SOCKET; link->reservedName[0]=0;
        if (device > 0) {
            lstrcpynW(link->target,group->names[device],INPUT_SHARE_NAME);
            group->states[device]=SHARE_CONNECTING; group->errors[device]=SHARE_OK;
            group->manual[device]=FALSE;
        } else link->target[0]=0;
        InterlockedExchange(&link->disconnect,0); ResetEvent(link->abort);
        InterlockedExchange(&link->working,1); InterlockedExchange(&link->command,incoming == INVALID_SOCKET ? 1 : 2);
        SetEvent(link->wake); return TRUE;
    }
    return FALSE;
}
static BOOL shareGroupConnect(InputShare* root,const WCHAR* name) {
    ShareGroup* group=root->group;
    if (!name || !*name) { shareStatus(root,SHARE_FAILED,SHARE_NAME_INVALID); return FALSE; }
    if (!InputShare_setComputer(root,group->selected,name)) {
        shareStatus(root,SHARE_FAILED,groupNamesEqual(name,root->snapshot.localName) ? SHARE_SELF : SHARE_NAME_INVALID); return FALSE;
    }
    InputShare_enable(root,TRUE); if (!root->enabled) return FALSE;
    AcquireSRWLockExclusive(&group->lock);
    int device=group->selected; group->suspended[device]=group->blocked[device]=FALSE; group->dialer[device]=TRUE; group->manual[device]=TRUE;
    group->failures[device]=0; group->retryAt[device]=0;
    groupAssignLocked(group,device,INVALID_SOCKET);
    ReleaseSRWLockExclusive(&group->lock);
    shareStatus(root,SHARE_READY,SHARE_OK); groupChanged(root); return TRUE;
}
static void shareGroupDisconnect(InputShare* root,BOOL all) {
    ShareGroup* group=root->group;
    AcquireSRWLockExclusive(&group->lock);
    for (int i=1;i<4;i++) if (all || i == group->selected) {
        group->suspended[i]=TRUE; group->manual[i]=FALSE; group->states[i]=SHARE_READY; group->errors[i]=SHARE_OK;
        InputShare* link=groupDeviceLink(group,i);
        if (link) { InterlockedExchange(&link->disconnect,1); SetEvent(link->abort); SetEvent(link->wake); }
    }
    ReleaseSRWLockExclusive(&group->lock); SetEvent(root->wake); shareNotify(root);
}
static void shareGroupApprove(InputShare* root,BOOL allow) {
    InputShareSnapshot snapshot; InputShare_snapshot(root,&snapshot);
    if (snapshot.pendingApproval) InputShare_approveRequest(root,snapshot.pendingRequestId,allow);
}
static BOOL shareGroupApproveRequest(InputShare* root,DWORD request,BOOL allow) {
    for (int i=0;i<3;i++) if (InputShare_approveRequest(root->group->links[i],request,allow)) return TRUE;
    return FALSE;
}
static void shareGroupPosition(InputShare* root,BOOL left) {
    ShareGroup* group=root->group; int local=0,peer=0;
    shareGroupReturn(root);
    AcquireSRWLockExclusive(&group->lock);
    for (int i=0;i<4;i++) { if (!group->order[i]) local=i; if (group->order[i] == group->selected) peer=i; }
    int wanted=left ? max(0,local-1) : min(3,local+1);
    if (wanted == local) {
        int other=left ? 1 : 2;
        group->order[local]=group->order[other]; group->order[other]=0;
        if (peer == other) peer=local;
        local=other; wanted=left ? 0 : 3;
    }
    int value=group->order[peer]; group->order[peer]=group->order[wanted]; group->order[wanted]=value;
    ReleaseSRWLockExclusive(&group->lock); groupChanged(root);
}
static void shareGroupForget(InputShare* root) {
    ShareGroup* group=root->group; shareGroupReturn(root); shareGroupDisconnect(root,TRUE);
    AcquireSRWLockExclusive(&root->trustLock);
    InterlockedIncrement(&root->trustGeneration);
    for (int i=0;i<3;i++) InterlockedIncrement(&group->links[i]->trustGeneration);
    WCHAR path[512]; swprintf(path,512,L"%ls\\Trusted",SHARE_SETTINGS_KEY); RegDeleteTreeW(HKEY_CURRENT_USER,path);
    ReleaseSRWLockExclusive(&root->trustLock); shareNotify(root);
}
static void shareGroupReset(InputShare* root) {
    ShareGroup* group=root->group;
    AcquireSRWLockExclusive(&group->lock);
    memset(group->names,0,sizeof(group->names)); memset(group->failures,0,sizeof(group->failures));
    memset(group->retryAt,0,sizeof(group->retryAt)); memset(group->blocked,0,sizeof(group->blocked));
    memset(group->dialer,0,sizeof(group->dialer)); group->layout=SHARE_LAYOUT_ROW; group->selected=1; group->autoReconnect=TRUE;
    for (int i=0;i<4;i++) { group->order[i]=i; group->suspended[i]=FALSE; group->states[i]=SHARE_READY; group->errors[i]=SHARE_OK; group->clipboardMasks[i]=3;group->audioEnabled[i]=FALSE;group->audioVolume[i]=100; group->mediaEnabled[i]=TRUE; }
    group->mainComputer[0]=group->mainAuthor[0]=0;group->mainRevision=0;
    root->sensitivity=100; ReleaseSRWLockExclusive(&group->lock);
}

#ifndef SHARE_GROUP_LOCAL_ADDRESS
#define SHARE_GROUP_LOCAL_ADDRESS shareLocalAddress
#endif
#ifndef SHARE_GROUP_CONNECT
#define SHARE_GROUP_CONNECT shareConnectSocket
#endif
#ifndef SHARE_GROUP_IDENTITY_OPEN
#define SHARE_GROUP_IDENTITY_OPEN(identity,name) identityOpen(identity,name,FALSE)
#endif
#ifndef SHARE_GROUP_IDENTITY_CLOSE
#define SHARE_GROUP_IDENTITY_CLOSE identityClose
#endif

static SOCKET groupListen(ShareGroup* group) {
    SOCKET socket=WSASocketW(AF_INET,SOCK_STREAM,IPPROTO_TCP,NULL,0,WSA_FLAG_NO_HANDLE_INHERIT);
    if (socket == INVALID_SOCKET) return socket;
    BOOL exclusive=TRUE; setsockopt(socket,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,(const char*)&exclusive,sizeof(exclusive));
    struct sockaddr_in address={.sin_family=AF_INET,.sin_port=htons(group->listenPort),.sin_addr={.s_addr=INADDR_ANY}};
    if (bind(socket,(struct sockaddr*)&address,sizeof(address)) == SOCKET_ERROR || listen(socket,4) == SOCKET_ERROR) {
        closesocket(socket); return INVALID_SOCKET;
    }
    int size=sizeof(address);
    if (!getsockname(socket,(struct sockaddr*)&address,&size)) group->listenPort=ntohs(address.sin_port);
    return socket;
}
static void groupSchedule(InputShare* root) {
    ShareGroup* group=root->group; ULONGLONG now=GetTickCount64();
    AcquireSRWLockExclusive(&group->lock);
    if (root->enabled && !root->closing) for (int device=1;device<4;device++) {
        if (!*group->names[device] || groupDeviceLink(group,device) || group->suspended[device] || group->blocked[device]) continue;
        if (!group->manual[device] && (!group->autoReconnect || !group->dialer[device] || group->retryAt[device] > now)) continue;
        groupAssignLocked(group,device,INVALID_SOCKET);
    }
    BOOL expired=group->pending && group->deadline && now >= group->deadline;
    ReleaseSRWLockExclusive(&group->lock);
    if (expired) shareGroupReturn(root);
}
static DWORD WINAPI shareGroupListener(void* parameter) {
    InputShare* root=parameter; ShareGroup* group=root->group; WSADATA winsock;
    BOOL haveWinsock=WSAStartup(MAKEWORD(2,2),&winsock) == 0,firewall=FALSE;
    SOCKET listener=INVALID_SOCKET; WSAEVENT accepted=haveWinsock ? WSACreateEvent() : WSA_INVALID_EVENT;
    ULONGLONG lastNotify=0;
    if (!haveWinsock || accepted == WSA_INVALID_EVENT) shareStatus(root,SHARE_FAILED,SHARE_NETWORK_ERROR);
    while (haveWinsock && accepted != WSA_INVALID_EVENT && !shareStopped(root->stop)) {
        InputShare_flushSettings(root);
        if (!root->enabled) {
            if (listener != INVALID_SOCKET) { closesocket(listener); listener=INVALID_SOCKET; }
            group->listening=FALSE;
            if (firewall) { shareFirewall(FALSE); firewall=FALSE; }
            shareStatus(root,SHARE_OFF,SHARE_OK);
            HANDLE events[]={root->stop,root->wake}; WaitForMultipleObjects(2,events,FALSE,INFINITE); continue;
        }
        if (listener == INVALID_SOCKET) {
            listener=groupListen(group);
            if (listener == INVALID_SOCKET || WSAEventSelect(listener,accepted,FD_ACCEPT) == SOCKET_ERROR) {
                if (listener != INVALID_SOCKET) { closesocket(listener); listener=INVALID_SOCKET; }
                shareStatus(root,SHARE_FAILED,SHARE_NETWORK_ERROR);
                HANDLE events[]={root->stop,root->wake}; WaitForMultipleObjects(2,events,FALSE,1000); continue;
            }
            group->listening=TRUE; firewall=shareFirewall(TRUE); shareStatus(root,SHARE_READY,SHARE_OK);
        }
        groupSchedule(root);
        ULONGLONG now=GetTickCount64();
        if (now-lastNotify >= 1000) { shareNotify(root); lastNotify=now; }
        HANDLE events[]={root->stop,root->wake,accepted};
        DWORD wait=WaitForMultipleObjects(3,events,FALSE,1000);
        if (wait != WAIT_OBJECT_0+2) continue;
        WSANETWORKEVENTS network; WSAEnumNetworkEvents(listener,accepted,&network);
        for (;;) {
            struct sockaddr_in address={0}; int size=sizeof(address);
            SOCKET socket=accept(listener,(struct sockaddr*)&address,&size);
            if (socket == INVALID_SOCKET) break;
            BOOL assigned=FALSE;
            if (root->enabled && !root->closing && SHARE_GROUP_LOCAL_ADDRESS(address.sin_addr)) {
                AcquireSRWLockExclusive(&group->lock); assigned=groupAssignLocked(group,-1,socket); ReleaseSRWLockExclusive(&group->lock);
            }
            if (!assigned) closesocket(socket);
        }
    }
    group->listening=FALSE;
    if (listener != INVALID_SOCKET) closesocket(listener);
    if (accepted != WSA_INVALID_EVENT) WSACloseEvent(accepted);
    if (firewall) shareFirewall(FALSE);
    if (haveWinsock) WSACleanup();
    for (int i=0;i<3;i++) shareReleaseReference(group->links[i]);
    shareReleaseReference(root); return 0;
}
static BOOL shareGroupClaim(InputShare* link,const WCHAR* name) {
    ShareGroup* group=link->group; BOOL valid=TRUE; int device=-1;
    AcquireSRWLockExclusive(&group->lock);
    if (link->disconnect || !link->groupRoot->enabled || link->groupRoot->closing) {
        ReleaseSRWLockExclusive(&group->lock); return FALSE;
    }
    for (int i=1;i<4;i++) if (*group->names[i] && groupNamesEqual(name,group->names[i])) device=i;
    for (int i=0;i<3;i++) {
        InputShare* other=group->links[i];
        if (other == link || (!other->working && !other->connected) || other->disconnect) continue;
        if ((device > 0 && other->deviceIndex == device) || (*other->reservedName && groupNamesEqual(name,other->reservedName))) {
            /* Concurrent Connect on both PCs must choose the same socket.
             * The ordinally smaller certificate name keeps its outgoing job.
             * Established sessions and visible approvals are never replaced. */
            BOOL preferInbound=CompareStringOrdinal(link->groupRoot->snapshot.localName,-1,name,-1,TRUE) == CSTR_GREATER_THAN;
            InputShareSnapshot previous; InputShare_snapshot(other,&previous);
            if (other->connected || previous.pendingApproval || other->inbound == link->inbound || link->inbound != preferInbound) valid=FALSE;
            else {
                other->deviceIndex=-1; other->reservedName[0]=0;
                InterlockedExchange(&other->disconnect,1); SetEvent(other->abort); SetEvent(other->wake);
            }
        }
    }
    if (device < 1) for (int i=1;i<4;i++) if (!*group->names[i] && !groupDeviceLink(group,i)) { device=i; break; }
    if (device < 1) valid=FALSE;
    if (valid) { link->deviceIndex=device; lstrcpynW(link->reservedName,name,INPUT_SHARE_NAME); }
    ReleaseSRWLockExclusive(&group->lock); return valid;
}
static void shareGroupPaired(InputShare* link,BOOL server) {
    ShareGroup* group=link->group;
    AcquireSRWLockExclusive(&group->lock);
    if (link->disconnect || !link->groupRoot->enabled || link->groupRoot->closing) { ReleaseSRWLockExclusive(&group->lock); return; }
    int device=link->deviceIndex;
    if (device >= 1 && device <= 3) {
        if (!*group->names[device]) lstrcpynW(group->names[device],link->snapshot.peerName,INPUT_SHARE_NAME);
        group->dialer[device]=!server; group->failures[device]=0; group->blocked[device]=FALSE;
    }
    ReleaseSRWLockExclusive(&group->lock); groupChanged(link->groupRoot);
}
static unsigned groupRetryDelay(ShareGroup* group,int device) {
    unsigned failure=min(group->failures[device]++,5u),delay=min(30000u,1000u<<failure),offset=0;
    for (const WCHAR* p=group->root->snapshot.localName;*p;p++) offset=offset*33u+(unsigned)*p;
    return delay+offset%401u;
}
static BOOL groupRetryBlocked(InputShareError error) {
    return error == SHARE_DENIED || error == SHARE_IDENTITY_CHANGED || error == SHARE_IDENTITY_ERROR ||
        error == SHARE_PROTOCOL_ERROR || error == SHARE_NAME_INVALID || error == SHARE_SELF;
}
static DWORD WINAPI shareGroupPeerWorker(void* parameter) {
    InputShare* link=parameter; InputShare* root=link->groupRoot; ShareGroup* group=link->group;
    WSADATA winsock; BOOL haveWinsock=WSAStartup(MAKEWORD(2,2),&winsock) == 0; ShareIdentity identity={0};
    if (!haveWinsock) shareStatus(link,SHARE_FAILED,SHARE_NETWORK_ERROR);
    while (haveWinsock && !shareStopped(link->stop)) {
        if (!link->enabled || !root->enabled) {
            if (InterlockedExchange(&link->command,0)) {
                AcquireSRWLockExclusive(&group->lock);
                SOCKET abandoned=link->incoming; link->incoming=INVALID_SOCKET; InterlockedExchange(&link->working,0);
                ReleaseSRWLockExclusive(&group->lock);
                if (abandoned != INVALID_SOCKET) closesocket(abandoned);
            }
            SHARE_GROUP_IDENTITY_CLOSE(&identity); memset(&identity,0,sizeof(identity));
            shareStatus(link,SHARE_OFF,SHARE_OK);
            HANDLE events[]={link->stop,link->wake}; WaitForMultipleObjects(2,events,FALSE,INFINITE); continue;
        }
        LONG command=InterlockedExchange(&link->command,0);
        if (!command) { HANDLE events[]={link->stop,link->wake}; WaitForMultipleObjects(2,events,FALSE,INFINITE); continue; }
        BOOL server=command == 2; WCHAR target[INPUT_SHARE_NAME]={0},address[64]={0}; SOCKET socket=INVALID_SOCKET;
        AcquireSRWLockExclusive(&group->lock);
        lstrcpynW(target,link->target,INPUT_SHARE_NAME); socket=link->incoming; link->incoming=INVALID_SOCKET;
        ReleaseSRWLockExclusive(&group->lock);
        InputShareError error=SHARE_OK;
        if (link->disconnect || !link->enabled || !root->enabled) error=SHARE_NETWORK_ERROR;
        if (!error && !identity.certificate) {
            AcquireSRWLockExclusive(&group->identityLock);
            BOOL opened=SHARE_GROUP_IDENTITY_OPEN(&identity,link->snapshot.localName);
            ReleaseSRWLockExclusive(&group->identityLock);
            if (!opened) error=SHARE_IDENTITY_ERROR;
        }
        if (!error && !server) { shareStatus(link,SHARE_CONNECTING,SHARE_OK); socket=SHARE_GROUP_CONNECT(link,target,&error); }
        if (!error && socket == INVALID_SOCKET) error=SHARE_NETWORK_ERROR;
        ShareTls* tls=NULL;
        if (!error) {
            struct sockaddr_in peer={0}; int size=sizeof(peer);
            if (!getpeername(socket,(struct sockaddr*)&peer,&size)) InetNtopW(AF_INET,&peer.sin_addr,address,64);
            u_long nonblocking=1; ioctlsocket(socket,FIONBIO,&nonblocking);
            BOOL noDelay=TRUE; setsockopt(socket,IPPROTO_TCP,TCP_NODELAY,(char*)&noDelay,sizeof(noDelay));
            tls=calloc(1,sizeof(*tls));
            if (!tls) error=SHARE_NETWORK_ERROR;
            else {
                tls->socket=socket; tls->stop=link->abort;
                if (!tlsHandshake(tls,&identity,server,target)) error=SHARE_NETWORK_ERROR;
                else if (!sharePair(link,tls,server,target,address)) {
                    InputShareSnapshot snapshot; InputShare_snapshot(link,&snapshot); error=snapshot.error ? snapshot.error : SHARE_NETWORK_ERROR;
                } else error=shareSession(link,tls,server);
            }
        }
        InterlockedExchange(&link->connected,0); shareControlOff(link);
        AcquireSRWLockExclusive(&link->stateLock); link->snapshot.pendingApproval=FALSE; ReleaseSRWLockExclusive(&link->stateLock);
        if (tls) { tlsClose(tls); free(tls); } else if (socket != INVALID_SOCKET) closesocket(socket);
        AcquireSRWLockExclusive(&group->lock);
        int device=link->deviceIndex;
        if (device >= 1 && device <= 3 && *group->names[device]) {
            if (link->disconnect || !root->enabled) error=SHARE_OK;
            group->errors[device]=error; group->states[device]=error ? SHARE_FAILED : SHARE_READY;
            group->retryAt[device]=GetTickCount64()+groupRetryDelay(group,device);
            group->blocked[device]=groupRetryBlocked(error);
        }
        link->reservedName[0]=0; InterlockedExchange(&link->working,0);
        ReleaseSRWLockExclusive(&group->lock); SetEvent(root->wake); shareNotify(link);
    }
    AcquireSRWLockExclusive(&group->lock); SOCKET pending=link->incoming; link->incoming=INVALID_SOCKET; ReleaseSRWLockExclusive(&group->lock);
    if (pending != INVALID_SOCKET) closesocket(pending);
    SHARE_GROUP_IDENTITY_CLOSE(&identity); if (haveWinsock) WSACleanup(); shareReleaseReference(link); return 0;
}

static void groupReleaseLocalSnapshot(InputShare* root,const BOOL keys[256],DWORD buttons) {
    (void)root;
    for (int key=8;key<256;key++) if (keys[key]) {
        INPUT release={.type=INPUT_KEYBOARD}; release.ki.wVk=(WORD)key; release.ki.dwFlags=KEYEVENTF_KEYUP; shareInject(release);
    }
    const DWORD flags[]={MOUSEEVENTF_LEFTUP,MOUSEEVENTF_RIGHTUP,MOUSEEVENTF_MIDDLEUP,MOUSEEVENTF_XUP,MOUSEEVENTF_XUP};
    for (int i=0;i<5;i++) if (buttons & (1u<<i)) {
        INPUT release={.type=INPUT_MOUSE}; release.mi.dwFlags=flags[i]; release.mi.mouseData=i >= 3 ? (DWORD)(i-2) : 0; shareInject(release);
    }
}
static void shareGroupCancel(InputShare* root,BOOL warp) {
    ShareGroup* group=root->group; BOOL keys[256]={0}; DWORD buttons=0,side=0,position=32768; BOOL source=FALSE,hadFlow=FALSE;
    AcquireSRWLockExclusive(&group->lock);
    source=root->control == 1;
    hadFlow=root->control != 0 || group->active >= 0 || group->pending;
    if (source) { memcpy(keys,group->transferKeys,sizeof(keys)); buttons=group->transferButtons; }
    side=group->originSide; position=group->originPosition;
    group->generation++; group->active=group->transferFrom=group->transferTo=-1;
    group->pending=group->localReleased=FALSE; group->deadline=0;
    InterlockedExchange(&root->control,0); if (hadFlow) root->cooldown=GetTickCount64()+700; groupClearQueue(root);
    ReleaseSRWLockExclusive(&group->lock);
    if (hadFlow) for (int i=0;i<3;i++) InputShare_return(group->links[i]);
    if (source) {
        groupReleaseLocalSnapshot(root,keys,buttons);
        if (warp) { POINT point=groupEntry(root->screen,side^1u,position); shareWarp(root->screen,point.x,point.y); }
    }
    shareNotify(root);
}
static void shareGroupReturn(InputShare* root) { shareGroupCancel(root,TRUE); }
static InputShareError shareGroupClaimControl(InputShare* link) {
    ShareGroup* group=link->group; InputShare* root=link->groupRoot; InputShareError error=SHARE_OK;
    AcquireSRWLockExclusive(&group->lock);
    if (!root->enabled || root->closing) error=SHARE_PEER_NOT_READY;
    else if (!root->edgeSwitching) error=SHARE_EDGES_DISABLED;
    else if (root->recordingHotkey) error=SHARE_RECORDING_ACTIVE;
    else if (group->active >= 0 || group->pending) error=SHARE_BUSY;
    else { group->active=link->linkIndex; InterlockedExchange(&root->control,2); }
    ReleaseSRWLockExclusive(&group->lock); return error;
}
static void shareGroupControlOff(InputShare* link,LONG previous) {
    (void)previous;
    ShareGroup* group=link->group; InputShare* root=link->groupRoot;
    BOOL source=FALSE,keys[256]={0}; DWORD buttons=0,side=0,position=32768;
    AcquireSRWLockExclusive(&group->lock);
    if (group->active == link->linkIndex && (!group->pending || !link->connected || group->transferFrom != link->linkIndex)) {
        source=root->control == 1;
        if (source) { memcpy(keys,group->transferKeys,sizeof(keys)); buttons=group->transferButtons; }
        side=group->originSide; position=group->originPosition;
        group->active=group->transferFrom=group->transferTo=-1; group->pending=group->localReleased=FALSE; group->deadline=0;
        InterlockedExchange(&root->control,0); root->cooldown=GetTickCount64()+700; groupClearQueue(root);
    }
    ReleaseSRWLockExclusive(&group->lock);
    if (source) { groupReleaseLocalSnapshot(root,keys,buttons); POINT point=groupEntry(root->screen,side^1u,position); shareWarp(root->screen,point.x,point.y); }
}
static void shareGroupGranted(InputShare* link) {
    ShareGroup* group=link->group; InputShare* root=link->groupRoot;
    AcquireSRWLockExclusive(&group->lock);
    if (group->active == link->linkIndex && root->control == 1 && root->enabled && root->edgeSwitching) {
        SharePacket packet;
        while (popPacket(root,&packet)) { packet.d=link->controlToken; queuePacket(link,packet); }
        group->pending=FALSE; group->localReleased=TRUE; group->deadline=0;
    } else InterlockedExchange(&link->releaseControl,1);
    ReleaseSRWLockExclusive(&group->lock); SetEvent(link->wake);
}
static BOOL groupRoute(InputShare* root,SharePacket packet) {
    ShareGroup* group=root->group; BOOL routed=FALSE;
    AcquireSRWLockExclusive(&group->lock);
    if (group->active >= 0 && group->active < 3 && root->control == 1) {
        if (packet.type == SP_KEY && packet.a < 256) group->capturedKeys[packet.a]=!(packet.c&1);
        if (packet.type == SP_BUTTON && packet.a < 5) {
            if (packet.b) group->capturedButtons &= ~(1u<<packet.a); else group->capturedButtons |= 1u<<packet.a;
        }
        InputShare* link=group->links[group->active];
        if (group->pending) { queuePacket(root,packet); routed=TRUE; }
        else if (link->control == 1) { packet.d=link->controlToken; queuePacket(link,packet); routed=TRUE; }
    }
    ReleaseSRWLockExclusive(&group->lock);
    if (root->queueFailed) shareGroupReturn(root);
    return routed;
}
static void shareGroupMotion(InputShare* root,LONG dx,LONG dy) { groupRoute(root,sharePacket(SP_MOVE,dx,dy,0,0)); }
static BOOL shareGroupKeyboard(InputShare* root,WPARAM message,const KBDLLHOOKSTRUCT* key) {
    BOOL down=message == WM_KEYDOWN || message == WM_SYSKEYDOWN;
    if (root->control == 2 && down) { shareGroupReturn(root); return FALSE; }
    if (root->control != 1) return FALSE;
    return groupRoute(root,sharePacket(SP_KEY,(LONG)key->vkCode,(LONG)key->scanCode,
        (!down ? 1 : 0)|(key->flags&LLKHF_EXTENDED ? 2 : 0),0));
}
static BOOL shareGroupMouse(InputShare* root,WPARAM message,const MSLLHOOKSTRUCT* mouse) {
    if (!mouse || mouse->dwExtraInfo == SHARE_INPUT_MARK || (mouse->flags&LLMHF_INJECTED)) return FALSE;
    int button=-1; BOOL up=FALSE;
    switch (message) {
        case WM_LBUTTONDOWN: button=0; break; case WM_LBUTTONUP: button=0; up=TRUE; break;
        case WM_RBUTTONDOWN: button=1; break; case WM_RBUTTONUP: button=1; up=TRUE; break;
        case WM_MBUTTONDOWN: button=2; break; case WM_MBUTTONUP: button=2; up=TRUE; break;
        case WM_XBUTTONDOWN: case WM_XBUTTONUP: button=HIWORD(mouse->mouseData) == XBUTTON1 ? 3 : 4; up=message == WM_XBUTTONUP; break;
    }
    if (button >= 0) { if (up) root->physicalButtons &= ~(1u<<button); else root->physicalButtons |= 1u<<button; }
    if (!root->enabled || !root->connected) return FALSE;
    if (root->control == 2) { shareGroupReturn(root); return FALSE; }
    if (root->control == 1) {
        if (message == WM_MOUSEMOVE) return TRUE;
        if (button >= 0) return groupRoute(root,sharePacket(SP_BUTTON,button,up,0,0));
        if (message == WM_MOUSEWHEEL || message == WM_MOUSEHWHEEL) {
            return groupRoute(root,sharePacket(SP_BUTTON,message == WM_MOUSEWHEEL ? 5 : 6,(short)HIWORD(mouse->mouseData),0,0));
        }
        return FALSE;
    }
    if (message != WM_MOUSEMOVE || !root->edgeSwitching || root->hotkeyLatched || root->recordingHotkey || GetTickCount64() < root->cooldown) return FALSE;
    BOOL at[]={mouse->pt.x >= root->screen.right-1,mouse->pt.x <= root->screen.left,mouse->pt.y >= root->screen.bottom-1,mouse->pt.y <= root->screen.top};
    ShareGroup* group=root->group;
    AcquireSRWLockExclusive(&group->lock);
    if (group->active < 0 && !group->pending) for (DWORD side=0;side<4;side++) if (at[side]) {
        int next=groupNeighbor(group,0,side); if (next < 1) continue;
        InputShare* link=groupDeviceLink(group,next); if (!link || !link->connected || link->releaseControl) continue;
        LONG offset=side < SHARE_DOWN ? mouse->pt.y-root->screen.top : mouse->pt.x-root->screen.left;
        LONG extent=side < SHARE_DOWN ? root->screen.bottom-root->screen.top : root->screen.right-root->screen.left;
        DWORD position=(DWORD)((LONGLONG)max(0,min(extent-1,offset))*65535/max(1,extent-1));
        group->originSide=side; group->originPosition=position; root->rawAbsoluteKnown=FALSE;
        root->remainderX=root->remainderY=0; groupClearQueue(root); groupTakeLocked(root,link,side,position,TRUE); break;
    }
    ReleaseSRWLockExclusive(&group->lock); shareNotify(root); return FALSE;
}
static void groupBeginTransfer(InputShare* link,DWORD side,DWORD position) {
    ShareGroup* group=link->group; InputShare* root=link->groupRoot;
    AcquireSRWLockExclusive(&group->lock);
    if (group->active == link->linkIndex && !group->pending && link->control == 1 && root->edgeSwitching) {
        int next=groupNeighbor(group,link->deviceIndex,side);
        if (next >= 0) {
            memcpy(group->transferKeys,group->capturedKeys,sizeof(group->transferKeys)); group->transferButtons=group->capturedButtons;
            group->transferTo=next; group->transferFrom=link->linkIndex; group->transferSide=side; group->transferPosition=position;
            group->pending=TRUE; group->transferGeneration=++group->generation; group->deadline=GetTickCount64()+3000;
            /* Keep draining the old link's FIFO through the release marker.
             * New physical input is already routed to the facade's buffer. */
            InterlockedExchange(&link->requestControl,0);
            queuePacket(link,sharePacket(SP_RETURN,(LONG)position,1,(LONG)group->transferGeneration,(LONG)link->controlToken));
        }
    }
    ReleaseSRWLockExclusive(&group->lock); shareNotify(root);
}
static void groupRestoreLocal(InputShare* root,DWORD generation,DWORD side,DWORD position) {
    ShareGroup* group=root->group; InputShare local={0}; local.control=2; local.screen=root->screen; local.receivedPoint=groupEntry(local.screen,side,position);
    shareWarp(local.screen,local.receivedPoint.x,local.receivedPoint.y);
    BOOL keys[256]; DWORD buttons;
    AcquireSRWLockShared(&group->lock); memcpy(keys,group->transferKeys,sizeof(keys)); buttons=group->transferButtons; ReleaseSRWLockShared(&group->lock);
    for (int key=8;key<256;key++) if (keys[key]) {
        UINT scan=MapVirtualKeyW((UINT)key,MAPVK_VK_TO_VSC_EX);
        SharePacket held=sharePacket(SP_KEY,key,scan&255,(scan&0xff00) == 0xe000 ? 2 : 0,0); shareApplyInput(&local,&held);
    }
    for (int button=0;button<5;button++) if (buttons&(1u<<button)) { SharePacket held=sharePacket(SP_BUTTON,button,0,0,0); shareApplyInput(&local,&held); }
    for (;;) {
        SharePacket packet; BOOL next=FALSE,canceled=FALSE;
        AcquireSRWLockExclusive(&group->lock);
        canceled=!group->pending || group->transferGeneration != generation || !root->enabled;
        if (!canceled) next=popPacket(root,&packet);
        if (!next && !canceled) {
            group->pending=group->localReleased=FALSE; group->active=group->transferFrom=group->transferTo=-1; group->deadline=0;
            InterlockedExchange(&root->control,0); root->cooldown=GetTickCount64()+700;
        }
        ReleaseSRWLockExclusive(&group->lock);
        if (canceled) { shareReleaseHeld(&local); break; }
        if (!next) break;
        if (packet.type == SP_MOVE) {
            local.receivedPoint.x=(LONG)max(local.screen.left,min((LONGLONG)local.screen.right-1,(LONGLONG)local.receivedPoint.x+(LONG)packet.a));
            local.receivedPoint.y=(LONG)max(local.screen.top,min((LONGLONG)local.screen.bottom-1,(LONGLONG)local.receivedPoint.y+(LONG)packet.b));
            shareWarp(local.screen,local.receivedPoint.x,local.receivedPoint.y);
        } else shareApplyInput(&local,&packet);
    }
    shareNotify(root);
}
static void groupReleased(InputShare* link,const SharePacket* packet) {
    ShareGroup* group=link->group; InputShare* root=link->groupRoot;
    BOOL local=FALSE; DWORD generation=0,side=0,position=0;
    AcquireSRWLockExclusive(&group->lock);
    if (group->pending && group->transferFrom == link->linkIndex && group->transferGeneration == packet->a) {
        int device=group->transferTo; side=group->transferSide; position=group->transferPosition; generation=group->transferGeneration;
        if (!device) { local=TRUE; group->transferFrom=-1; }
        else {
            InputShare* next=groupDeviceLink(group,device);
            if (next && next->connected && !next->releaseControl) groupTakeLocked(root,next,side,position,FALSE);
            else group->deadline=GetTickCount64();
        }
    }
    ReleaseSRWLockExclusive(&group->lock);
    if (local) groupRestoreLocal(root,generation,side,position);
    shareNotify(root);
}
static BOOL groupAuthorized(InputShare* link,DWORD token) {
    ShareGroup* group=link->group; BOOL allowed;
    AcquireSRWLockShared(&group->lock);
    allowed=link->control == 2 && link->controlToken == token && group->active == link->linkIndex && link->groupRoot->control == 2;
    ReleaseSRWLockShared(&group->lock); return allowed;
}
static BOOL shareGroupPacket(InputShare* link,ShareTls* tls,const SharePacket* packet) {
    ShareGroup* group=link->group; InputShare* root=link->groupRoot;
#ifdef SHARE_GROUP_TRACE
    SHARE_GROUP_TRACE(link,packet);
#endif
    switch (packet->type) {
        case SP_PING: return TRUE;
        case SP_TAKE: {
            if (packet->a > 65535 || packet->b > SHARE_UP || !packet->c) return FALSE;
            InputShareError error=link->control || link->requestControl ? SHARE_BUSY : shareGroupClaimControl(link);
            if (error != SHARE_OK) return packetWrite(tls,sharePacket(SP_BUSY,(LONG)packet->c,error,0,0));
            link->controlToken=packet->c; link->entrySide=packet->b; link->edgeReported=0; shareReleaseHeld(link);
            link->receivedPoint=groupEntry(link->screen,packet->b,packet->a);
            if (!shareWarp(link->screen,link->receivedPoint.x,link->receivedPoint.y)) return FALSE;
            AcquireSRWLockExclusive(&group->lock);
            BOOL accepted=group->active == link->linkIndex && root->control == 2 && root->edgeSwitching && !link->releaseControl;
            if (accepted) InterlockedExchange(&link->control,2);
            ReleaseSRWLockExclusive(&group->lock);
            if (!accepted) { shareControlOff(link); return packetWrite(tls,sharePacket(SP_BUSY,(LONG)packet->c,SHARE_PEER_NOT_READY,0,0)); }
            shareNotify(link); return packetWrite(tls,sharePacket(SP_GRANT,(LONG)link->controlToken,0,0,0));
        }
        case SP_GRANT:
            if (packet->a != link->controlToken || !link->requestControl || link->control) return TRUE;
            return shareBeginSending(link,tls);
        case SP_BUSY:
            if (packet->a == link->controlToken && link->requestControl) {
                shareControlOff(link);
                AcquireSRWLockExclusive(&group->lock);
                group->busyError=packet->b == SHARE_BUSY || packet->b == SHARE_EDGES_DISABLED || packet->b == SHARE_RECORDING_ACTIVE ? (InputShareError)packet->b : SHARE_PEER_NOT_READY;
                group->busyUntil=GetTickCount64()+2000; ReleaseSRWLockExclusive(&group->lock); shareNotify(root);
            }
            return TRUE;
        case SP_RETURN:
            if (packet->d && packet->d != link->controlToken) return TRUE;
            shareControlOff(link);
            return packet->b == 1 ? packetWrite(tls,sharePacket(SP_RELEASED,(LONG)packet->c,0,0,(LONG)link->controlToken)) : TRUE;
        case SP_RELEASED: groupReleased(link,packet); return TRUE;
        case SP_EDGE:
            if (packet->a > SHARE_UP || packet->b > 65535) return FALSE;
            if (link->control == 1 && packet->c == link->controlToken) groupBeginTransfer(link,packet->a,packet->b);
            return TRUE;
        case SP_MOVE: {
            LONG dx=(LONG)packet->a,dy=(LONG)packet->b;
            if (dx < -1048576 || dx > 1048576 || dy < -1048576 || dy > 1048576) return FALSE;
            if (!groupAuthorized(link,packet->d)) return TRUE;
            LONG x=(LONG)max(link->screen.left,min((LONGLONG)link->screen.right-1,(LONGLONG)link->receivedPoint.x+dx));
            LONG y=(LONG)max(link->screen.top,min((LONGLONG)link->screen.bottom-1,(LONGLONG)link->receivedPoint.y+dy));
            link->receivedPoint=(POINT){x,y};
            int side=dx > 0 && x == link->screen.right-1 ? SHARE_RIGHT : dx < 0 && x == link->screen.left ? SHARE_LEFT :
                dy > 0 && y == link->screen.bottom-1 ? SHARE_DOWN : dy < 0 && y == link->screen.top ? SHARE_UP : -1;
            if (side < 0) link->edgeReported=0;
            if (side >= 0 && link->edgeReported != side+1) {
                link->edgeReported=side+1;
                LONG offset=side < SHARE_DOWN ? y-link->screen.top : x-link->screen.left;
                LONG extent=side < SHARE_DOWN ? link->screen.bottom-link->screen.top : link->screen.right-link->screen.left;
                LONG normalized=(LONG)((LONGLONG)offset*65535/max(1,extent-1));
                if (!packetWrite(tls,sharePacket(SP_EDGE,side,normalized,(LONG)link->controlToken,0))) return FALSE;
            }
            return shareWarp(link->screen,x,y);
        }
        case SP_KEY: case SP_BUTTON:
            return !groupAuthorized(link,packet->d) || shareApplyInput(link,packet);
        default: return FALSE;
    }
}
