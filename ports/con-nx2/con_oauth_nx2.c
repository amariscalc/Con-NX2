#include "con_oauth.h"
#include "con_oauth_nx2.h"
#include <switch.h>
#include <stdlib.h>
#include <string.h>
extern void sodium_memzero(void *,size_t);
static int random_hex(char *out,size_t bytes){
    unsigned char buf[32];if(bytes>sizeof(buf)||R_FAILED(csrngInitialize()))return -1;
    Result r=csrngGetRandomBytes(buf,bytes);csrngExit();if(R_FAILED(r)){sodium_memzero(buf,sizeof(buf));return -1;}
    const char d[]="0123456789abcdef";for(size_t i=0;i<bytes;i++){out[i*2]=d[buf[i]>>4];out[i*2+1]=d[buf[i]&15];}out[bytes*2]=0;sodium_memzero(buf,sizeof(buf));return 0;
}
/* Public client IDs from upstream Con's SonyClients.swift, not account secrets. */
static const char account_client[]="09515159-7237-4370-9b40-3806e67c0891";
static const char entitlement_client[]="dc523cc2-b51b-4190-bff0-3397c06871b3";
static int browser_grant(int kind,const char *client,const char *device,char *token,size_t cap,FILE *log){
    char state[CN_AUTH_STATE],url[CN_AUTH_URL],*returned=calloc(1,CN_AUTH_VALUE),*value=calloc(1,CN_AUTH_VALUE);
    WebCommonConfig *cfg=calloc(1,sizeof(*cfg));WebCommonReply *reply=calloc(1,sizeof(*reply));
    int status=CN_AUTH_BROWSER;Result r=0;WebExitReason exit_reason=WebExitReason_ExitButton;
    if(!returned||!value||!cfg||!reply||random_hex(state,32)||con_oauth_url(kind,client,state,device,url,sizeof(url)))goto done;
    /* Use the system browser and its TLS verification. No injected scripts,
     * no cookie extraction. Whether these applets share cookies is unverified. */
    r=webPageCreate(cfg,url);if(R_FAILED(r))goto done;
    r=webConfigSetCallbackUrl(cfg,con_oauth_redirect(kind));if(R_FAILED(r))goto done;
    r=webConfigSetWhitelist(cfg,"^https://([A-Za-z0-9-]+[.])*sony[.]com/.*\n^https://([A-Za-z0-9-]+[.])*playstation[.]com/.*\n^com[.]scee[.]psxandroid[.]scecompcall://redirect.*\n^gaikai://local.*");if(R_FAILED(r))goto done;
    r=webConfigSetDisplayUrlKind(cfg,true);if(R_FAILED(r))goto done;
    r=webConfigShow(cfg,reply);if(R_FAILED(r))goto done;
    r=webReplyGetExitReason(reply,&exit_reason);if(R_FAILED(r))goto done;
    if(exit_reason!=WebExitReason_LastUrl){status=CN_AUTH_CANCEL;goto done;}
    size_t len=0;r=webReplyGetLastUrl(reply,returned,CN_AUTH_VALUE,&len);if(R_FAILED(r)||!len||len>=CN_AUTH_VALUE)goto done;
    status=con_oauth_callback(kind,returned,state,value,CN_AUTH_VALUE);
    if(status==CN_AUTH_OK&&token){if(strlen(value)>=cap){status=CN_AUTH_INVALID;}else strcpy(token,value);}
done:
    if(log){fprintf(log,"Native OAuth stage %d result %d applet 0x%08x exit %u\n",kind,status,(unsigned)r,(unsigned)exit_reason);fflush(log);}
    sodium_memzero(state,sizeof(state));sodium_memzero(url,sizeof(url));
    if(returned){sodium_memzero(returned,CN_AUTH_VALUE);free(returned);}if(value){sodium_memzero(value,CN_AUTH_VALUE);free(value);}
    if(cfg){sodium_memzero(cfg,sizeof(*cfg));free(cfg);}if(reply){sodium_memzero(reply,sizeof(*reply));free(reply);}
    return status;
}
int con_native_authenticate(char *token,size_t cap,FILE *log){
    if(!token||!cap)return CN_AUTH_INVALID;
    sodium_memzero(token,cap);
    char device[49];if(random_hex(device,24))return CN_AUTH_BROWSER;
    int r=browser_grant(CN_AUTH_ACCOUNT,account_client,device,NULL,0,log);
    if(r==CN_AUTH_OK)r=browser_grant(CN_AUTH_ENTITLEMENT,entitlement_client,device,token,cap,log);
    sodium_memzero(device,sizeof(device));return r;
}
