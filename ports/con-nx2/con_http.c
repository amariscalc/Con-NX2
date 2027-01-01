/* TLS-verified, bounded transport for the upstream entitlement endpoint.
 * Only this fixed HTTPS origin may receive the short-lived bearer grant. */
#include "con_http.h"
#include "con_catalog.h"
#include <curl/curl.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
typedef struct { char *data;size_t size;ConHttp *http; } Receive;
static void wipe(void *ptr,size_t n){volatile unsigned char *p=ptr;while(n--)*p++=0;}
static int bearer(const char *s){if(!s||!*s||strlen(s)>=16384)return 0;for(;*s;s++)if(!((*s>='a'&&*s<='z')||(*s>='A'&&*s<='Z')||(*s>='0'&&*s<='9')||strchr("-._~+/=",*s)))return 0;return 1;}
static size_t receive(char *p,size_t size,size_t count,void *u){
    Receive *r=u;if(size&&count>SIZE_MAX/size)return 0;size_t n=size*count;
    if(n>=CN_CATALOG_BODY-r->size)return 0;
    char *next=realloc(r->data,r->size+n+1);if(!next)return 0;r->data=next;
    memcpy(next+r->size,p,n);r->size+=n;next[r->size]=0;return n;
}
static int progress(void *u,curl_off_t a,curl_off_t b,curl_off_t c,curl_off_t d){(void)a;(void)b;(void)c;(void)d;ConHttp *h=u;return h->cancel&&h->cancel(h->user);}
int con_http_start(void){return curl_global_init(CURL_GLOBAL_DEFAULT)==CURLE_OK?0:CN_CAT_NETWORK;}
void con_http_stop(void){curl_global_cleanup();}
int con_http_entitlement_page(void *user,unsigned page,char **body,size_t *len){
    if(!body||!len)return CN_CAT_INVALID;
    *body=NULL;*len=0;ConHttp *h=user;
    if(!h||!bearer(h->token)||page>=CN_CATALOG_PAGES)return CN_CAT_INVALID;
    if(h->cancel&&h->cancel(h->user))return CN_CAT_CANCEL;
    CURL *c=curl_easy_init();if(!c)return CN_CAT_MEMORY;
    int result=CN_CAT_NETWORK;long status=0;CURLcode rc=CURLE_FAILED_INIT;
    char url[256];snprintf(url,sizeof(url),"https://commerce.api.np.km.playstation.net/commerce/api/v1/users/me/internal_entitlements?fields=game_meta&entitlement_type=5&start=%u&size=300",page*CN_CATALOG_PAGE);
    size_t n=strlen(h->token)+23;char *authorization=malloc(n);struct curl_slist *headers=NULL,*next=NULL;
    Receive recv={.http=h};if(!authorization){result=CN_CAT_MEMORY;goto done;}
    snprintf(authorization,n,"Authorization: Bearer %s",h->token);
    headers=curl_slist_append(NULL,authorization);if(!headers){result=CN_CAT_MEMORY;goto done;}
    next=curl_slist_append(headers,"Accept: application/json");if(!next){result=CN_CAT_MEMORY;goto done;}headers=next;
#define SET(k,v) do{rc=curl_easy_setopt(c,k,v);if(rc!=CURLE_OK)goto done;}while(0)
    SET(CURLOPT_URL,url);SET(CURLOPT_HTTPHEADER,headers);SET(CURLOPT_SSL_VERIFYPEER,1L);SET(CURLOPT_SSL_VERIFYHOST,2L);
    SET(CURLOPT_FOLLOWLOCATION,0L);SET(CURLOPT_MAXREDIRS,0L);SET(CURLOPT_NOSIGNAL,1L);
#if LIBCURL_VERSION_NUM >= 0x075500
    SET(CURLOPT_PROTOCOLS_STR,"https");
#else
    SET(CURLOPT_PROTOCOLS,(long)CURLPROTO_HTTPS);
#endif
    if(h->ca_path)SET(CURLOPT_CAINFO,h->ca_path);
    SET(CURLOPT_CONNECTTIMEOUT,10L);SET(CURLOPT_TIMEOUT,25L);SET(CURLOPT_LOW_SPEED_LIMIT,100L);SET(CURLOPT_LOW_SPEED_TIME,10L);
    SET(CURLOPT_ACCEPT_ENCODING,"");SET(CURLOPT_WRITEFUNCTION,receive);SET(CURLOPT_WRITEDATA,&recv);
    SET(CURLOPT_NOPROGRESS,0L);SET(CURLOPT_XFERINFOFUNCTION,progress);SET(CURLOPT_XFERINFODATA,h);
#undef SET
    rc=curl_easy_perform(c);curl_easy_getinfo(c,CURLINFO_RESPONSE_CODE,&status);
    if(rc==CURLE_ABORTED_BY_CALLBACK)result=CN_CAT_CANCEL;
    else if(rc==CURLE_OK&&(status==401||status==403))result=CN_CAT_DENIED;
    else if(rc==CURLE_OK&&status==200&&recv.size){*body=recv.data;*len=recv.size;recv.data=NULL;result=CN_CAT_OK;}
done:
    if(h->log){fprintf(h->log,"Commerce page %u: HTTP %ld curl %d result %d\n",page,status,(int)rc,result);fflush(h->log);}
    if(recv.data){wipe(recv.data,recv.size);free(recv.data);}
    if(authorization){wipe(authorization,n);free(authorization);}
    for(struct curl_slist *p=headers;p;p=p->next)if(p->data)wipe(p->data,strlen(p->data));
    curl_easy_cleanup(c);curl_slist_free_all(headers);return result;
}
