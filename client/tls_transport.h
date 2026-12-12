#include <time.h>
#include <wincrypt.h>
#include "bearssl.h"
static br_ssl_client_context client;
static br_x509_minimal_context verifier;
static unsigned char tls_buffer[BR_SSL_BUFSIZE_BIDI];
static unsigned char data_buffer[8192];

typedef struct {
    br_x509_decoder_context decoder;
    br_x509_trust_anchor anchor;
    unsigned char dn[512];
    size_t dn_len;
    int overflow;
} Identity;

static void append_dn(void *arg, const void *buf, size_t len)
{
    Identity *identity = arg;
    if (len > sizeof(identity->dn) - identity->dn_len) {
        identity->overflow = 1;
        return;
    }
    memcpy(identity->dn + identity->dn_len, buf, len);
    identity->dn_len += len;
}

static int read_identity(Identity *identity, const char *path)
{
    FILE *file = fopen(path, "rb");
    br_x509_pkey *key;
    size_t len;
    if (!file) return 0;
    len = fread(data_buffer, 1, sizeof(data_buffer), file);
    if (!len || ferror(file) || !feof(file)) { fclose(file); return 0; }
    fclose(file);
    memset(identity, 0, sizeof(*identity));
    br_x509_decoder_init(&identity->decoder, append_dn, identity);
    br_x509_decoder_push(&identity->decoder, data_buffer, len);
    key = br_x509_decoder_get_pkey(&identity->decoder);
    if (!key || identity->overflow || !identity->dn_len ||
        !br_x509_decoder_isCA(&identity->decoder)) return 0;
    identity->anchor.dn.data = identity->dn;
    identity->anchor.dn.len = identity->dn_len;
    identity->anchor.flags = BR_X509_TA_CA;
    identity->anchor.pkey = *key;
    return 1;
}

static int seed_tls(void)
{
#ifdef _WIN32
    HCRYPTPROV provider;
    unsigned char bytes[32];
    BOOL okay;
    if (!CryptAcquireContextA(&provider, NULL, NULL, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT)) {
        printf("CryptAcquireContext ECHEC %lu\n", (unsigned long)GetLastError());
        return 0;
    }
    okay = CryptGenRandom(provider, sizeof(bytes), bytes);
    if (!okay) printf("CryptGenRandom ECHEC %lu\n", (unsigned long)GetLastError());
    CryptReleaseContext(provider, 0);
    if (okay) br_ssl_engine_inject_entropy(&client.eng, bytes, sizeof(bytes));
    memset(bytes, 0, sizeof(bytes));
    return okay != 0;
#else
    return 1; /* BearSSL uses the Linux OS generator. */
#endif
}


static Identity pinned;
static br_sslio_context secure_stream;
static SOCKET secure_socket;
static DWORD secure_start;
static int secure_io(unsigned char *buf, size_t size, int writing)
{
    int n;
    do {
        if (!wait_socket(secure_socket, writing, secure_start)) return -1;
        n = writing ? send(secure_socket,(const char*)buf,(int)size,0)
                    : recv(secure_socket,(char*)buf,(int)size,0);
    } while (n == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK);
    return n > 0 ? n : -1;
}
static int secure_read(void *ctx,unsigned char *buf,size_t n) { (void)ctx; return secure_io(buf,n,0); }
static int secure_write(void *ctx,const unsigned char *buf,size_t n) { (void)ctx; return secure_io((unsigned char*)buf,n,1); }
static int begin_tls(SOCKET sock,DWORD start)
{
    static const uint16_t suites[]={BR_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256};
    char path[MAX_PATH], *end;
    time_t timestamp=time(NULL);
    if (!GetModuleFileNameA(NULL,path,sizeof(path)) || !(end=strrchr(path,92)) || end-path>MAX_PATH-12) return 0;
    strcpy(end+1,"RETRO.CER");
    if (!read_identity(&pinned,path)) { strcpy(reply_text,english ? "RETRO.CER missing or invalid. Prepare the Windows 98 folder from your relay." : "RETRO.CER absent ou invalide. Exporter le certificat du lanceur Win11."); return 0; }
    if (timestamp==(time_t)-1) { strcpy(reply_text,"Verifier la date de Windows 98."); return 0; }
    br_ssl_client_init_full(&client,&verifier,&pinned.anchor,1);
    br_x509_minimal_set_time(&verifier,(uint32_t)(timestamp/86400UL)+719528UL,(uint32_t)(timestamp%86400UL));
    br_ssl_engine_set_versions(&client.eng,BR_TLS12,BR_TLS12);
    br_ssl_engine_set_suites(&client.eng,suites,1);
    br_ssl_engine_set_buffer(&client.eng,tls_buffer,sizeof(tls_buffer),1);
    if (!seed_tls() || !br_ssl_client_reset(&client,"retroprompt.local",0)) { strcpy(reply_text,"Initialisation TLS impossible."); return 0; }
    secure_socket=sock; secure_start=start;
    br_sslio_init(&secure_stream,&client.eng,secure_read,NULL,secure_write,NULL);
    return 1;
}
static int transfer(SOCKET sock,char *buffer,int size,int writing,DWORD start)
{
    (void)sock; (void)start;
    if (writing) return br_sslio_write_all(&secure_stream,buffer,size)==0;
    return br_sslio_read_all(&secure_stream,buffer,size)==0;
}
