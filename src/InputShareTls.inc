/* Windows Schannel owns TLS, certificate possession proofs and record integrity.
 * The application pins a peer's certificate after the first local approval. */
typedef struct {
    PCCERT_CONTEXT certificate;
    CredHandle client, server;
    BOOL haveClient, haveServer;
    WCHAR temporaryKey[128];
} ShareIdentity;
typedef struct {
    SOCKET socket;
    CtxtHandle context;
    BOOL haveContext;
    SecPkgContext_StreamSizes sizes;
    BYTE encrypted[65536], plain[32768];
    DWORD encryptedCount, plainCount, plainOffset;
    HANDLE stop;
} ShareTls;

static void identityClose(ShareIdentity* identity) {
    if (identity->haveClient) FreeCredentialsHandle(&identity->client);
    if (identity->haveServer) FreeCredentialsHandle(&identity->server);
    if (identity->certificate) CertFreeCertificateContext(identity->certificate);
    if (*identity->temporaryKey) {
        NCRYPT_PROV_HANDLE provider=0; NCRYPT_KEY_HANDLE key=0;
        if (NCryptOpenStorageProvider(&provider,MS_KEY_STORAGE_PROVIDER,0) == ERROR_SUCCESS) {
            if (NCryptOpenKey(provider,&key,identity->temporaryKey,0,0) == ERROR_SUCCESS) NCryptDeleteKey(key,0);
            NCryptFreeObject(provider);
        }
    }
    memset(identity,0,sizeof(*identity));
}

static PCCERT_CONTEXT createShareCertificate(const WCHAR* computer, const WCHAR* keyName) {
    NCRYPT_PROV_HANDLE provider = 0; NCRYPT_KEY_HANDLE key = 0;
    PCCERT_CONTEXT certificate = NULL;
    if (NCryptOpenStorageProvider(&provider,MS_KEY_STORAGE_PROVIDER,0) != ERROR_SUCCESS) return NULL;
    SECURITY_STATUS status = keyName ? NCryptOpenKey(provider,&key,keyName,0,0) : NTE_BAD_KEYSET;
    if (status != ERROR_SUCCESS) {
        status = NCryptCreatePersistedKey(provider,&key,NCRYPT_RSA_ALGORITHM,keyName,0,0);
        DWORD bits = 2048;
        if (status == ERROR_SUCCESS) status = NCryptSetProperty(key,NCRYPT_LENGTH_PROPERTY,(BYTE*)&bits,sizeof(bits),0);
        if (status == ERROR_SUCCESS) status = NCryptFinalizeKey(key,0);
    }
    if (status == ERROR_SUCCESS) {
        WCHAR subject[INPUT_SHARE_NAME + 16]; DWORD size = 0;
        swprintf(subject,sizeof(subject)/sizeof(subject[0]),L"CN=%ls",computer);
        if (CertStrToNameW(X509_ASN_ENCODING,subject,CERT_X500_NAME_STR,NULL,NULL,&size,NULL)) {
            BYTE* encoded = malloc(size);
            if (encoded && CertStrToNameW(X509_ASN_ENCODING,subject,CERT_X500_NAME_STR,NULL,encoded,&size,NULL)) {
                CERT_NAME_BLOB name = {size,encoded};
                CRYPT_KEY_PROV_INFO info = {0};
                info.pwszContainerName = (WCHAR*)keyName;
                info.pwszProvName = (WCHAR*)MS_KEY_STORAGE_PROVIDER;
                info.dwKeySpec = 0; /* CNG provider metadata uses zero, not a CAPI key slot. */
                CRYPT_ALGORITHM_IDENTIFIER algorithm = {szOID_RSA_SHA256RSA,{0,NULL}};
                SYSTEMTIME until; GetSystemTime(&until); until.wYear += 5;
                if (until.wMonth == 2 && until.wDay == 29) until.wDay = 28;
                certificate = CertCreateSelfSignCertificate(key,&name,
                    keyName ? 0 : CERT_CREATE_SELFSIGN_NO_KEY_INFO,keyName ? &info : NULL,&algorithm,NULL,&until,NULL);
                if (certificate && !keyName) {
                    /* Tests use ephemeral keys; the context owns this handle. */
                    CERT_KEY_CONTEXT context = {.cbSize=sizeof(context),.hNCryptKey=key,.dwKeySpec=CERT_NCRYPT_KEY_SPEC};
                    if (CertSetCertificateContextProperty(certificate,CERT_KEY_CONTEXT_PROP_ID,0,&context)) key = 0;
                    else { CertFreeCertificateContext(certificate); certificate = NULL; }
                }
            }
            free(encoded);
        }
    }
    if (key) NCryptFreeObject(key);
    NCryptFreeObject(provider);
    return certificate;
}

static BOOL identityOpen(ShareIdentity* identity, const WCHAR* computer, BOOL temporary) {
    memset(identity,0,sizeof(*identity));
    HCERTSTORE store = temporary ? NULL : CertOpenStore(CERT_STORE_PROV_SYSTEM_W,0,0,
        CERT_SYSTEM_STORE_CURRENT_USER,L"SystemTransparencyLAN");
    if (!temporary && !store) return FALSE;
    PCCERT_CONTEXT found = NULL;
    while (store && (found=CertEnumCertificatesInStore(store,found)) != NULL) {
        WCHAR name[INPUT_SHARE_NAME] = {0};
        CertGetNameStringW(found,CERT_NAME_SIMPLE_DISPLAY_TYPE,0,NULL,name,INPUT_SHARE_NAME);
        if (!lstrcmpiW(name,computer) && CertVerifyTimeValidity(NULL,found->pCertInfo) == 0) {
            identity->certificate = CertDuplicateCertificateContext(found);
            break;
        }
    }
    if (found) CertFreeCertificateContext(found);
    if (!identity->certificate) {
        if (temporary) {
            static volatile LONG serial;
            swprintf(identity->temporaryKey,128,L"SystemTransparency.Tests.InputShare.%lu.%llu.%ld",
                GetCurrentProcessId(),(unsigned long long)GetTickCount64(),InterlockedIncrement(&serial));
        }
        identity->certificate = createShareCertificate(computer,temporary ? identity->temporaryKey : L"SystemTransparency.InputSharing.Identity");
        if (identity->certificate && store && !CertAddCertificateContextToStore(store,identity->certificate,CERT_STORE_ADD_REPLACE_EXISTING,NULL)) {
            CertFreeCertificateContext(identity->certificate); identity->certificate = NULL;
        }
    }
    if (store) CertCloseStore(store,0);
    if (!identity->certificate) {
        return FALSE;
    }
    SCHANNEL_CRED credentials = {0};
    credentials.dwVersion = SCHANNEL_CRED_VERSION;
    credentials.cCreds = 1; credentials.paCred = &identity->certificate;
    credentials.grbitEnabledProtocols = SP_PROT_TLS1_2_CLIENT;
    credentials.dwMinimumCipherStrength = 128;
    credentials.dwFlags = SCH_USE_STRONG_CRYPTO | SCH_CRED_MANUAL_CRED_VALIDATION | SCH_CRED_NO_DEFAULT_CREDS;
    TimeStamp expiry;
    SECURITY_STATUS status = AcquireCredentialsHandleW(NULL,UNISP_NAME_W,SECPKG_CRED_OUTBOUND,NULL,&credentials,NULL,NULL,&identity->client,&expiry);
    identity->haveClient = status == SEC_E_OK;
    credentials.grbitEnabledProtocols = SP_PROT_TLS1_2_SERVER;
    credentials.dwFlags = SCH_USE_STRONG_CRYPTO | SCH_CRED_NO_SYSTEM_MAPPER;
    status = AcquireCredentialsHandleW(NULL,UNISP_NAME_W,SECPKG_CRED_INBOUND,NULL,&credentials,NULL,NULL,&identity->server,&expiry);
    identity->haveServer = status == SEC_E_OK;
    if (!identity->haveClient || !identity->haveServer) { identityClose(identity); return FALSE; }
    return TRUE;
}

static BOOL shareStopped(HANDLE stop) { return stop && WaitForSingleObject(stop,0) == WAIT_OBJECT_0; }

static BOOL socketWait(SOCKET socket, BOOL writing, HANDLE stop, ULONGLONG deadline) {
    while (!shareStopped(stop) && GetTickCount64() < deadline) {
        fd_set set; FD_ZERO(&set); FD_SET(socket,&set);
        struct timeval timeout = {0,100000};
        int result = select(0,writing ? NULL : &set,writing ? &set : NULL,NULL,&timeout);
        if (result > 0) return TRUE;
        if (result == SOCKET_ERROR) return FALSE;
    }
    return FALSE;
}

static BOOL socketSend(SOCKET socket, const BYTE* bytes, DWORD size, HANDLE stop, ULONGLONG deadline) {
    while (size && !shareStopped(stop)) {
        int sent = send(socket,(const char*)bytes,(int)size,0);
        if (sent > 0) { bytes += sent; size -= sent; }
        else if (sent == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK) {
            if (!socketWait(socket,TRUE,stop,deadline)) return FALSE;
        } else return FALSE;
        if (GetTickCount64() >= deadline) return FALSE;
    }
    return !size;
}

static BOOL tlsMore(ShareTls* tls, ULONGLONG deadline) {
    if (tls->encryptedCount == sizeof(tls->encrypted)) return FALSE;
    if (!socketWait(tls->socket,FALSE,tls->stop,deadline)) return FALSE;
    int count = recv(tls->socket,(char*)tls->encrypted + tls->encryptedCount,
        sizeof(tls->encrypted) - tls->encryptedCount,0);
    if (count <= 0) return FALSE;
    tls->encryptedCount += count;
    return TRUE;
}

static void tlsClose(ShareTls* tls) {
    if (tls->socket != INVALID_SOCKET) { shutdown(tls->socket,SD_BOTH); closesocket(tls->socket); }
    if (tls->haveContext) DeleteSecurityContext(&tls->context);
    tls->socket = INVALID_SOCKET; tls->haveContext = FALSE;
    SecureZeroMemory(tls->encrypted,sizeof(tls->encrypted));
    SecureZeroMemory(tls->plain,sizeof(tls->plain));
}

static BOOL tlsHandshake(ShareTls* tls, ShareIdentity* identity, BOOL server, const WCHAR* target) {
    ULONGLONG deadline = GetTickCount64() + 10000;
    BOOL first = TRUE;
    if (server && !tlsMore(tls,deadline)) return FALSE;
    for (int round = 0; round < 64 && !shareStopped(tls->stop); round++) {
        SecBuffer in[2] = {{tls->encryptedCount,SECBUFFER_TOKEN,tls->encrypted},{0,SECBUFFER_EMPTY,NULL}};
        SecBufferDesc input = {SECBUFFER_VERSION,2,in};
        SecBuffer out = {0,SECBUFFER_TOKEN,NULL}; SecBufferDesc output = {SECBUFFER_VERSION,1,&out};
        ULONG attributes = 0; TimeStamp expiry;
        SECURITY_STATUS status;
        if (server) status = AcceptSecurityContext(&identity->server,first ? NULL : &tls->context,&input,
            ASC_REQ_STREAM | ASC_REQ_CONFIDENTIALITY | ASC_REQ_REPLAY_DETECT | ASC_REQ_SEQUENCE_DETECT |
            ASC_REQ_MUTUAL_AUTH | ASC_REQ_ALLOCATE_MEMORY,SECURITY_NATIVE_DREP,&tls->context,&output,&attributes,&expiry);
        else status = InitializeSecurityContextW(&identity->client,first ? NULL : &tls->context,(WCHAR*)target,
            ISC_REQ_STREAM | ISC_REQ_CONFIDENTIALITY | ISC_REQ_REPLAY_DETECT | ISC_REQ_SEQUENCE_DETECT |
            ISC_REQ_ALLOCATE_MEMORY | ISC_REQ_MANUAL_CRED_VALIDATION | ISC_REQ_USE_SUPPLIED_CREDS,
            0,SECURITY_NATIVE_DREP,first ? NULL : &input,0,&tls->context,&output,&attributes,&expiry);
        if (status == SEC_E_OK || status == SEC_I_CONTINUE_NEEDED) { tls->haveContext = TRUE; first = FALSE; }
        if (out.pvBuffer) {
            BOOL sent = socketSend(tls->socket,out.pvBuffer,out.cbBuffer,tls->stop,deadline);
            FreeContextBuffer(out.pvBuffer);
            if (!sent) return FALSE;
        }
        if (status == SEC_E_INCOMPLETE_MESSAGE) { if (!tlsMore(tls,deadline)) return FALSE; continue; }
        if (status != SEC_E_OK && status != SEC_I_CONTINUE_NEEDED) return FALSE;
        DWORD extra = in[1].BufferType == SECBUFFER_EXTRA ? in[1].cbBuffer : 0;
        if (extra) memmove(tls->encrypted,tls->encrypted + tls->encryptedCount-extra,extra);
        tls->encryptedCount = extra;
        if (status == SEC_E_OK) {
            if (!(attributes & (server ? ASC_RET_CONFIDENTIALITY : ISC_RET_CONFIDENTIALITY))) return FALSE;
            return QueryContextAttributesW(&tls->context,SECPKG_ATTR_STREAM_SIZES,&tls->sizes) == SEC_E_OK;
        }
        if (!extra && !tlsMore(tls,deadline)) return FALSE;
    }
    return FALSE;
}

static BOOL tlsWrite(ShareTls* tls, const void* message, DWORD size) {
    if (size > tls->sizes.cbMaximumMessage || size > 4096) return FALSE;
    BYTE bytes[8192];
    DWORD total = tls->sizes.cbHeader + size + tls->sizes.cbTrailer;
    if (total > sizeof(bytes)) return FALSE;
    memcpy(bytes + tls->sizes.cbHeader,message,size);
    SecBuffer buffers[4] = {
        {tls->sizes.cbHeader,SECBUFFER_STREAM_HEADER,bytes},
        {size,SECBUFFER_DATA,bytes + tls->sizes.cbHeader},
        {tls->sizes.cbTrailer,SECBUFFER_STREAM_TRAILER,bytes + tls->sizes.cbHeader + size},
        {0,SECBUFFER_EMPTY,NULL}};
    SecBufferDesc descriptor = {SECBUFFER_VERSION,4,buffers};
    if (EncryptMessage(&tls->context,0,&descriptor,0) != SEC_E_OK) return FALSE;
    return socketSend(tls->socket,bytes,buffers[0].cbBuffer + buffers[1].cbBuffer + buffers[2].cbBuffer,tls->stop,GetTickCount64()+2000);
}

static BOOL tlsRead(ShareTls* tls, void* message, DWORD size, ULONGLONG deadline) {
    BYTE* destination = message;
    while (size) {
        DWORD available = tls->plainCount - tls->plainOffset;
        if (available) {
            DWORD count = min(size,available);
            memcpy(destination,tls->plain + tls->plainOffset,count);
            destination += count; size -= count; tls->plainOffset += count;
            continue;
        }
        tls->plainCount = tls->plainOffset = 0;
        if (!tls->encryptedCount && !tlsMore(tls,deadline)) return FALSE;
        SecBuffer buffers[4] = {{tls->encryptedCount,SECBUFFER_DATA,tls->encrypted},{0,SECBUFFER_EMPTY,NULL},{0,SECBUFFER_EMPTY,NULL},{0,SECBUFFER_EMPTY,NULL}};
        SecBufferDesc descriptor = {SECBUFFER_VERSION,4,buffers};
        SECURITY_STATUS status = DecryptMessage(&tls->context,&descriptor,0,NULL);
        if (status == SEC_E_INCOMPLETE_MESSAGE) { if (!tlsMore(tls,deadline)) return FALSE; continue; }
        if (status != SEC_E_OK) return FALSE;
        DWORD extra = 0;
        for (int i = 0; i < 4; i++) {
            if (buffers[i].BufferType == SECBUFFER_DATA && buffers[i].cbBuffer) {
                if (buffers[i].cbBuffer > sizeof(tls->plain)) return FALSE;
                memcpy(tls->plain,buffers[i].pvBuffer,buffers[i].cbBuffer); tls->plainCount = buffers[i].cbBuffer;
            }
            if (buffers[i].BufferType == SECBUFFER_EXTRA) extra = buffers[i].cbBuffer;
        }
        if (extra) memmove(tls->encrypted,tls->encrypted + tls->encryptedCount-extra,extra);
        tls->encryptedCount = extra;
    }
    return TRUE;
}
