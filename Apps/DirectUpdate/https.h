/* SPDX-License-Identifier: MPL-2.0
 * HTTPS transport adapted from Apps/AmiPiUpdater/AmiPiUpdater.c. */
#include <exec/exec.h>
#include <dos/dos.h>
#include <dos/dostags.h>
#include <dos/rdargs.h>
#include <workbench/startup.h>
#include <intuition/intuition.h>
#include <intuition/gadgetclass.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/gadtools.h>
#include <proto/graphics.h>
#include <libraries/gadtools.h>
#include <libraries/asl.h>
#include <interfaces/asl.h>
#include <proto/bsdsocket.h>
#include <proto/amisslmaster.h>
#include <proto/amissl.h>
#include <libraries/amisslmaster.h>
#include <amissl/tags.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <openssl/ssl.h>

struct ExecIFace *IExec;
struct DOSIFace *IDOS;
static size_t str_len(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
static int mem_eq(const void *a, const void *b, size_t n)
{
    const uint8_t *x = a, *y = b;
    while (n--) if (*x++ != *y++) return 0;
    return 1;
}
static void mem_copy(void *d, const void *s, size_t n) { uint8_t *x = d; const uint8_t *y = s; while (n--) *x++ = *y++; }
/* Append s to d (size max, always terminated); returns d */
static char *add(char *d, size_t max, const char *s)
{
    size_t n = str_len(d);
    while (*s && n + 1 < max) d[n++] = *s++;
    d[n] = 0;
    return d;
}
static char *add_num(char *d, size_t max, uint32_t v)
{
    char t[12], *p = t + 11;
    *p = 0;
    do *--p = '0' + v % 10; while (v /= 10);
    return add(d, max, p);
}
/* First place of key in [s, end), or NULL */
static const char *find(const char *s, const char *end, const char *key)
{
    size_t n = str_len(key);
    for (; s && (size_t)(end-s) >= n; s++) if (mem_eq(s, key, n)) return s;
    return NULL;
}
struct SocketIFace *ISocket;
struct AmiSSLMasterIFace *IAmiSSLMaster;
struct AmiSSLIFace *IAmiSSL;
static int socket_errno;
void *memcpy(void *d, const void *s, size_t n) { mem_copy(d, s, n); return d; }
void *memset(void *d, int c, size_t n) { uint8_t *p = d; while (n--) *p++ = c; return d; }
static void *alloc(size_t n)
{
    struct TagItem tags[] = { { AVT_Type, MEMF_PRIVATE }, { TAG_DONE, 0 } };
    return IExec->AllocVecTagList(IExec, n, tags);
}
static SSL_CTX *tls;
static struct Library *socket_base,*master;
static void (*report)(const char *,const char *);
static void say(const char *a,const char *b){
    if(report){report(a,b);return;}
    IDOS->PutStr(IDOS,a);
    if(b)IDOS->PutStr(IDOS,b);
    IDOS->PutStr(IDOS,"\n");
}
static void net_close(void){
    if(tls)IAmiSSL->SSL_CTX_free(IAmiSSL,tls);
    if(IAmiSSL && IAmiSSLMaster)IAmiSSLMaster->CloseAmiSSL(IAmiSSLMaster);
    if(IAmiSSLMaster)IExec->DropInterface(IExec,(struct Interface*)IAmiSSLMaster);
    if(master)IExec->CloseLibrary(IExec,master);
    if(ISocket)IExec->DropInterface(IExec,(struct Interface*)ISocket);
    if(socket_base)IExec->CloseLibrary(IExec,socket_base);
    tls=NULL;IAmiSSL=NULL;IAmiSSLMaster=NULL;master=NULL;ISocket=NULL;socket_base=NULL;
}

/* https://host/path: host into host, the path (from its '/') returned; NULL if not https or too long */
static const char *split_url(const char *url, char *host, size_t max)
{
    const char *p;
    size_t n = 0;
    if (str_len(url)<9 || !mem_eq(url, "https://", 8)) return NULL;
    p=url+8;
    while (*p && *p != '/' && *p != ':') { if (n + 1 >= max) return NULL; host[n++] = *p++; }
    host[n] = 0;
    return n && *p == '/' ? p : NULL;
}

/* Status, Location and where the body starts, from a reply of n bytes; 0 if the header is not complete */
static int http_header(const char *reply, size_t n, int *status, char *location, size_t max, size_t *body)
{
    const char *end = reply + n, *stop = find(reply, end, "\r\n\r\n"), *p;
    if (!stop || n < 12 || !mem_eq(reply, "HTTP/1.", 7)) return 0;
    *status = (reply[9] - '0') * 100 + (reply[10] - '0') * 10 + (reply[11] - '0');
    *body = stop + 4 - reply;
    location[0] = 0;
    for (p = reply; p && p < stop; p = find(p, stop, "\r\n")) {
        if (*p == '\r') p += 2;
        if (stop-p>=10 && (p[0] == 'L' || p[0] == 'l') && mem_eq(p + 1, "ocation: ", 9)) {
            size_t k = 0;
            for (p += 10; p < stop && *p != '\r' && k + 1 < max; ) location[k++] = *p++;
            location[k] = 0;
        }
        if (p < stop && *p != '\r') p++;
    }
    return 1;
}



static int ssl_open(int online)
{
    if(online)socket_base = IExec->OpenLibrary(IExec, "bsdsocket.library", 4);

    struct TagItem tags[] = { { AmiSSL_UsesOpenSSLStructs, FALSE }, { AmiSSL_GetIAmiSSL, (uint32)&IAmiSSL },
                              { AmiSSL_ISocket, 0 }, { AmiSSL_ErrNoPtr, (uint32)&socket_errno }, { TAG_DONE, 0 } };
    if (online && (!socket_base || !(ISocket = (struct SocketIFace *)IExec->GetInterface(IExec, socket_base, "main", 1, NULL)))) {
        say("No TCP/IP stack (bsdsocket.library): is the network up?", NULL);
        return 0;
    }
    tags[2].ti_Data = (uint32)ISocket;
    master = IExec->OpenLibrary(IExec, "amisslmaster.library", AMISSLMASTER_MIN_VERSION);
    if (!master || !(IAmiSSLMaster = (struct AmiSSLMasterIFace *)IExec->GetInterface(IExec, master, "main", 1, NULL))
        || IAmiSSLMaster->OpenAmiSSLTagList(IAmiSSLMaster, AMISSL_CURRENT_VERSION, tags)) {
        say("AmiSSL 5.25 or newer is needed (amisslmaster.library).", NULL);
        return 0;
    }
    if(!online)return 1;
    tls = IAmiSSL->SSL_CTX_new(IAmiSSL, IAmiSSL->TLS_client_method(IAmiSSL));
    if (!tls || !IAmiSSL->SSL_CTX_set_default_verify_paths(IAmiSSL, tls)) {
        say("AmiSSL has no certificates (AmiSSL:Certs).", NULL);
        return 0;
    }
    IAmiSSL->SSL_CTX_set_verify(IAmiSSL, tls, SSL_VERIFY_PEER, NULL);
    return 1;
}

/* GET url over TLS with the host's certificate checked, following up to 5 redirects. The body in a new buffer
   (FreeVec it) and its length, or NULL. */
static uint8_t *fetch(const char *url, size_t *length, const char *accept)
{
    static char host[128], location[2048], request[2560];
    const char *path;
    int status;
    size_t used, size, body;
    for (int hop = 0; hop < 6; hop++) {
        struct hostent *he;
        struct sockaddr_in addr;
        uint8_t *buf;
        SSL *ssl;
        long s;
        int n;
        if (!(path = split_url(url, host, sizeof host))) return NULL;
        if(!((str_len(host)==10 && mem_eq(host,"github.com",10)) ||
             (str_len(host)==str_len("release-assets.githubusercontent.com") &&
              mem_eq(host,"release-assets.githubusercontent.com",str_len(host)))))return NULL;
        /* right after the system starts the name server may not be known yet */
        for (int tries = 0; !(he = ISocket->gethostbyname(ISocket, (STRPTR)host)) && tries < 20; tries++) IDOS->Delay(IDOS, 50);
        if (!he) { say("Cannot resolve ", host); return NULL; }
        memset(&addr, 0, sizeof addr);
        addr.sin_len = sizeof addr;
        addr.sin_family = AF_INET;
        addr.sin_port = 443;
        mem_copy(&addr.sin_addr, he->h_addr_list[0], 4);
        if ((s = ISocket->socket(ISocket, AF_INET, SOCK_STREAM, 0)) < 0) return NULL;
        if (ISocket->connect(ISocket, s, (struct sockaddr *)&addr, sizeof addr) < 0) {
            say("Cannot connect to ", host);
            ISocket->CloseSocket(ISocket, s);
            return NULL;
        }
        ssl = IAmiSSL->SSL_new(IAmiSSL, tls);
        if(!ssl){ISocket->CloseSocket(ISocket,s);return NULL;}
        if(IAmiSSL->SSL_set_fd(IAmiSSL,ssl,s)!=1 ||
           IAmiSSL->SSL_set1_host(IAmiSSL,ssl,host)!=1){
            IAmiSSL->SSL_free(IAmiSSL,ssl);ISocket->CloseSocket(ISocket,s);return NULL;
        }
        IAmiSSL->SSL_ctrl(IAmiSSL, ssl, SSL_CTRL_SET_TLSEXT_HOSTNAME, TLSEXT_NAMETYPE_host_name, host);

        if (IAmiSSL->SSL_connect(IAmiSSL, ssl) != 1) {
            say("TLS failed or the certificate is not valid for ", host);
            IAmiSSL->SSL_free(IAmiSSL, ssl); ISocket->CloseSocket(ISocket, s);
            return NULL;
        }
        request[0] = 0;
        add(add(add(add(add(add(add(request, sizeof request, "GET "), sizeof request, path), sizeof request,
            " HTTP/1.0\r\nHost: "), sizeof request, host), sizeof request, "\r\nUser-Agent: DirectUpdate/1.2\r\nAccept: "),
            sizeof request, accept), sizeof request, "\r\nConnection: close\r\n\r\n");
        if(IAmiSSL->SSL_write(IAmiSSL,ssl,request,str_len(request))!=(int)str_len(request)){
            IAmiSSL->SSL_free(IAmiSSL,ssl);ISocket->CloseSocket(ISocket,s);return NULL;
        }
        size = 65536; used = 0;
        buf = alloc(size);
        while (buf && (n = IAmiSSL->SSL_read(IAmiSSL, ssl, buf + used, size - used)) > 0) {
            used += n;
            if (used == size) {
                uint8_t *bigger = size < (64u << 20) ? alloc(size * 2) : NULL;
                if (bigger) mem_copy(bigger, buf, used);
                IExec->FreeVec(IExec, buf);
                buf = bigger; size *= 2;
            }
        }
        IAmiSSL->SSL_shutdown(IAmiSSL, ssl); IAmiSSL->SSL_free(IAmiSSL, ssl); ISocket->CloseSocket(ISocket, s);
        if (!buf) { say("Out of memory", NULL); return NULL; }
        if (!http_header((char *)buf, used, &status, location, sizeof location, &body)) {
            IExec->FreeVec(IExec, buf); say("No HTTP answer from ", host); return NULL;
        }
        if (status >= 301 && status <= 308 && location[0]) {
            IExec->FreeVec(IExec, buf);
            mem_copy(request, location, str_len(location) + 1);
            url = request;
            continue;
        }
        if (status != 200) {
            char t[16] = "";
            IExec->FreeVec(IExec, buf);
            say("The server answered ", add_num(t, sizeof t, status));
            return NULL;
        }
        *length = used - body;
        mem_copy(buf, buf + body, *length);
        return buf;
    }
    return NULL;
}
