/* TLS-verified, bounded transport for the upstream entitlement endpoint.
 * Only this fixed HTTPS origin may receive the short-lived bearer grant. */
#include "con_http.h"
#include "con_catalog.h"
#include <curl/curl.h>
#include "con_service.h"
#include <strings.h>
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
static int header_ok(const char *v){
    if(!v||!*v||strlen(v)>=16384)return 0;
    for(;*v;v++)if((unsigned char)*v<33||(unsigned char)*v>126)return 0;
    return 1;
}
static size_t rotate(char *p,size_t a,size_t b,void *user){
    Session *s=user;
    if(a&&b>SIZE_MAX/a)return 0;
    size_t n=a*b;
    const char prefix[]="X-Gaikai-Session:";
    if(n>=sizeof(prefix)-1&&!strncasecmp(p,prefix,sizeof(prefix)-1)){
        char *end=p+n;p+=sizeof(prefix)-1;
        while(p<end&&(*p==' '||*p=='\t'))p++;
        while(end>p&&(end[-1]=='\r'||end[-1]=='\n'||end[-1]==' '))end--;
        if(end<=p||(size_t)(end-p)>=sizeof(s->key))return 0;
        for(char *i=p;i<end;i++)if((unsigned char)*i<33||(unsigned char)*i>126)return 0;
        s->rotated=1;wipe(s->key,sizeof(s->key));memcpy(s->key,p,(size_t)(end-p));
    }
    return n;
}
static int add_header(struct curl_slist **list,const char *prefix,const char *value){
    size_t n=strlen(prefix)+strlen(value)+1;
    char *buf=malloc(n);if(!buf)return 0;
    snprintf(buf,n,"%s%s",prefix,value);
    struct curl_slist *next=curl_slist_append(*list,buf);
    wipe(buf,n);free(buf);if(!next)return 0;*list=next;return 1;
}
static int transfer(ConHttp *h,Session *session,unsigned page,const char *url,const char *post,char **body,size_t *len){
    *body=NULL;*len=0;
    if(h->cancel&&h->cancel(h->user))return CN_CAT_CANCEL;
    CURL *c=curl_easy_init();if(!c)return CN_CAT_MEMORY;
    int result=CN_CAT_NETWORK;long status=0;CURLcode rc=CURLE_FAILED_INIT;
    struct curl_slist *headers=NULL;
    Receive recv={.http=h};
    if(!add_header(&headers,"Accept: ","application/json"))goto done;
    if(session){
        if(post&&!add_header(&headers,"Content-Type: ","application/json"))goto done;
        if(session->id[0]&&!add_header(&headers,"X-Gaikai-SessionId: ",session->id))goto done;
        if(session->key[0]&&!add_header(&headers,"X-Gaikai-Session: ",session->key))goto done;
    }else if(!add_header(&headers,"Authorization: Bearer ",h->token))goto done;
#define SET(k,v) do{rc=curl_easy_setopt(c,k,v);if(rc!=CURLE_OK)goto done;}while(0)
    if(session){
        SET(CURLOPT_HEADERFUNCTION,rotate);SET(CURLOPT_HEADERDATA,session);
        SET(CURLOPT_USERAGENT,"Con-NX2/0.0.8");
        if(post)SET(CURLOPT_POSTFIELDS,post);
    }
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
    else if(rc==CURLE_OK&&status>=200&&status<300&&(recv.size||session)){*body=recv.data;*len=recv.size;recv.data=NULL;result=CN_CAT_OK;}
done:
    if(h->log){fprintf(h->log,"%s %u HTTP %ld curl %d result %d\n",session?"Session stage":"Commerce page",page,status,(int)rc,result);fflush(h->log);}
    if(recv.data){wipe(recv.data,recv.size);free(recv.data);}
    for(struct curl_slist *p=headers;p;p=p->next)if(p->data)wipe(p->data,strlen(p->data));
    curl_easy_cleanup(c);curl_slist_free_all(headers);return result;
}

int con_http_entitlement_page(void *user,unsigned page,char **body,size_t *len){
    if(!body||!len)return CN_CAT_INVALID;
    *body=NULL;*len=0;ConHttp *h=user;
    if(!h||!bearer(h->token)||page>=CN_CATALOG_PAGES)return CN_CAT_INVALID;
    char url[256];snprintf(url,sizeof(url),"https://commerce.api.np.km.playstation.net/commerce/api/v1/users/me/internal_entitlements?fields=game_meta&entitlement_type=5&start=%u&size=300",page*CN_CATALOG_PAGE);
    return transfer(h,NULL,page,url,NULL,body,len);
}
int con_service_request(Session *s,unsigned stage,const char *post,char **body,size_t *len){
    static const char *actions[ACTIONS]={"","","","authorize","lock?forceLogout=false","datacenters","datacenters/select","allocate"};
    if(!s||!s->http||!body||!len||stage>=ACTIONS||(stage==CLIENTS)!=(post==NULL))return CN_CAT_INVALID;
    if(stage>=START&&!header_ok(s->key))return CN_CAT_INVALID;
    if(stage>=AUTHORIZE&&(!s->id[0]||strspn(s->id,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")!=strlen(s->id)))return CN_CAT_INVALID;
    if((stage<START&&s->key[0])||(stage<AUTHORIZE&&s->id[0]))return CN_CAT_INVALID;
    char path[300];
    const char *url="https://cc.prod.gaikai.com/v1/client_ids?virtType=cronos";
    if(stage==CONFIG)url="https://config.cc.prod.gaikai.com/v1/config";
    if(stage==START)url="https://cc.prod.gaikai.com/v1/sessions/start?npEnv=np";
    if(stage>=AUTHORIZE){snprintf(path,sizeof(path),"https://cc.prod.gaikai.com/v1/sessions/%s/%s",s->id,actions[stage]);url=path;}
    return transfer(s->http,s,stage,url,post,body,len);
}
