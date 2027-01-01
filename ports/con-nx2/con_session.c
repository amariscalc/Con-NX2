/* PS5 allocation flow based on Con CloudSession and CloudAuthorization, 7910b068. */
#include "con_session.h"
#include "con_catalog.h"
#include "con_oauth.h"
#include "third_party/cjson/cJSON.h"
#include <arpa/inet.h>
#include <sys/socket.h>
#include <stdlib.h>
#include <string.h>
extern void sodium_memzero(void *,size_t);
typedef cJSON Json;
#define GET cJSON_GetObjectItemCaseSensitive
static const char *str(Json *o,const char *k){return cJSON_GetStringValue(GET(o,k));}
static int copy(char *out,size_t cap,const char *s){
    if(!s||!*s||strlen(s)>=cap)return 0;
    for(const unsigned char *p=(const unsigned char*)s;*p;p++)if(*p<33||*p>126)return 0;
    strcpy(out,s);return 1;
}
static int portnum(Json *v){
    if(cJSON_IsNumber(v)&&v->valuedouble==v->valueint&&v->valueint>0&&v->valueint<=65535)return v->valueint;
    const char *s=cJSON_GetStringValue(v);
    if(!s||!*s||strlen(s)>5||strspn(s,"0123456789")!=strlen(s))return 0;
    int n=atoi(s);return n<=65535?n:0;
}
static void erase(char *s){if(s){sodium_memzero(s,strlen(s));free(s);}}
static void clear_json(Json *v){
    if(!v)return;
    Json *child=NULL;cJSON_ArrayForEach(child,v)clear_json(child);
    if(v->valuestring)sodium_memzero(v->valuestring,strlen(v->valuestring));
}
static void release(Json *v){clear_json(v);cJSON_Delete(v);}
static int call(const SessionOps *ops,Session *s,unsigned stage,Json *req,Json **reply){
    char *post=req?cJSON_PrintUnformatted(req):NULL,*data=NULL;size_t len=0;
    release(*reply);*reply=NULL;
    if(req&&!post)return CN_CAT_MEMORY;
    s->rotated=0;int rc=ops->request(s,stage,post,&data,&len);erase(post);
    if(!rc){
        if(!len&&(stage==AUTHORIZE||stage==SELECT_DC))*reply=cJSON_CreateObject();
        else if(data&&len<2000000&&!memchr(data,0,len)&&!strstr(data,"\\u0000"))
            *reply=cJSON_ParseWithLengthOpts(data,len+1,NULL,1);
        if(!*reply)rc=BAD_RESPONSE;
    }
    if(data){sodium_memzero(data,len);free(data);}
    return rc;
}
static const char spec_json[]=
"{\"requestGameSpecification\":{"
"\"protocolVersion\":12,\"capabilities\":[\"cloudDrivenSenkushaTest\",\"cronos\"],\"npEnv\":\"np\","
"\"model\":\"Switch 2\",\"platform\":\"Switch 2\",\"httpUserAgent\":\"Con-NX2/0.0.8\","
"\"audioUploadEnabled\":false,\"partyCapability\":false,\"homesharing\":false,"
"\"language\":\"en\",\"audioChannels\":\"2\",\"audioEncoderProfile\":\"default\","
"\"videoEncoderProfile\":\"hw5.0\",\"connectedControllers\":[\"ds5\"],\"input\":{\"controllers\":[\"ds5\"]},"
"\"encryptionSupported\":true,\"resolutionSetting\":\"720\",\"clientWidth\":1280,\"clientHeight\":720,"
"\"adaptiveStreamMode\":\"resize\",\"useClientBwLadder\":true,\"redirectUri\":\"gaikai://local\","
"\"cloudEndpoint\":\"https://cc.prod.gaikai.com\",\"gkCloudAuthCode\":\"\",\"streamServerAuthCode\":\"\","
"\"videoStreamSettings\":{\"clientHeight\":720,\"supportedMaxResolution\":720,\"preferredMaxResolution\":720,"
"\"supportedVideoEncoderProfiles\":[\"hevc_hw4\"],\"supportedDynamicRange\":\"sdr\",\"preferredDynamicRange\":\"sdr\",\"hqMode\":1},"
"\"audioStreamSettings\":{\"audioEncoderProfile\":\"default\",\"maxAudioChannels\":\"2\",\"preferredNumberAudioChannels\":\"2\"}}}";
static int valid_center(const char *s){
    return s&&*s&&strlen(s)<=128&&strspn(s,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-. ")==strlen(s);
}
static int measure(const SessionOps *ops,Session *s,Json *reply,Json *req,const char *credential,ConCloudProbeResult *best){
    Json *list=reply,*row=NULL;
    const char *keys[]={"dataCenters","datacenters","dataCenterList","datacenterList"};
    if(cJSON_IsObject(reply))for(unsigned i=0;i<4;i++)if(cJSON_IsArray(GET(reply,keys[i]))){list=GET(reply,keys[i]);break;}
    if(!cJSON_IsArray(list)||cJSON_GetArraySize(list)>100)return BAD_RESPONSE;
    Json *pings=cJSON_AddArrayToObject(req,"pingResults");if(!pings)return CN_CAT_MEMORY;
    uint64_t start=ops->now();
    cJSON_ArrayForEach(row,list){
        if(s->http->cancel&&s->http->cancel(s->http->user))return CN_CAT_CANCEL;
        if(ops->now()-start>=90000)break;
        const char *name=str(row,"dataCenter"),*ip=str(row,"publicIp");
        int port=portnum(GET(row,"port"));struct in_addr addr;
        if(!valid_center(name)||!ip||inet_pton(AF_INET,ip,&addr)!=1||!con_public_ipv4((const unsigned char*)&addr)||!port)continue;
        ConCloudProbeConfig cfg;ConCloudProbeResult r={0};
        if(con_cloud_probe_config_default(&cfg)!=CON_OK)return NO_CENTER;
        cfg.address=ip;cfg.port=(uint16_t)port;cfg.credential=credential;cfg.measure_mtu=1;
        if(ops->probe(&cfg,&r)!=CON_OK||r.status!=CON_PROBE_OK||!r.rtt_us||r.rtt_us>60000000||!r.rtt_samples)continue;
        if(r.mtu_in<576||r.mtu_in>1454||r.mtu_out<576||r.mtu_out>1454)continue;
        Json *item=cJSON_CreateObject();if(!item)return CN_CAT_MEMORY;
        int ms=(int)((r.rtt_us+999)/1000);
        cJSON_AddStringToObject(item,"dataCenter",name);cJSON_AddStringToObject(item,"publicIp",ip);
        cJSON_AddNumberToObject(item,"port",port);cJSON_AddNumberToObject(item,"rtt",ms);
        cJSON_AddItemToObject(item,"rtts",cJSON_CreateIntArray(&ms,1));
        cJSON_AddNumberToObject(item,"mtu_in",r.mtu_in);cJSON_AddNumberToObject(item,"mtu_out",r.mtu_out);
        cJSON_AddBoolToObject(item,"measured",1);
        if(!best->rtt_us||r.rtt_us<best->rtt_us){*best=r;cJSON_InsertItemInArray(pings,0,item);}
        else cJSON_AddItemToArray(pings,item);
    }
    return best->rtt_us?0:NO_CENTER;
}
int con_session_launch(const SessionOps *ops,ConHttp *h,const char *device,const char *license,ConTicket *out){
    if(!out)return BAD_RESPONSE;
    con_ticket_clear(out);
    if(!ops||!h||!device||!license||!*license||strlen(license)>128||
       strspn(license,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")!=strlen(license))return BAD_RESPONSE;
    Session *s=calloc(1,sizeof(*s));char *secret=calloc(1,16384);
    Json *reply=NULL,*req=NULL,*spec=NULL;int rc=CN_CAT_MEMORY;
    char ids[2][37]={{0}};const char *idkeys[]={"gkClientId","streamServerClientId"};
    if(!s||!secret)goto done;
    s->http=h;
#define CALL(stage) do{rc=call(ops,s,stage,req,&reply);if(rc)goto done;rc=BAD_RESPONSE;}while(0)
    CALL(CLIENTS);
    for(int i=0;i<2;i++)if(!copy(ids[i],37,str(reply,idkeys[i])))goto done;
    req=cJSON_Parse("{\"product\":\"psnow\",\"platform\":\"Switch 2\",\"sessionId\":\"\"}");if(!req)goto done;
    CALL(CONFIG);
    if(!copy(s->key,sizeof(s->key),str(reply,"configKey")))goto done;
    release(req);req=cJSON_Parse(spec_json);spec=GET(req,"requestGameSpecification");
    if(!spec||!cJSON_AddStringToObject(spec,"entitlementId",license))goto done;
    CALL(START);
    if(!copy(s->id,sizeof(s->id),str(reply,"sessionId")))goto done;
    for(int i=0;i<2;i++){
        if(GET(reply,idkeys[i])&&!copy(ids[i],37,str(reply,idkeys[i])))goto done;
        rc=ops->grant(i?CN_AUTH_STREAM:CN_AUTH_CLOUD,ids[i],device,secret,CN_AUTH_VALUE,h->log);
        if(rc)goto done;
        rc=BAD_RESPONSE;
        if(!*secret||!cJSON_SetValuestring(GET(spec,i?"streamServerAuthCode":"gkCloudAuthCode"),secret))goto done;
        sodium_memzero(secret,16384);
    }
    CALL(AUTHORIZE);
    if(!s->rotated&&GET(reply,"sessionKey")&&!copy(s->key,sizeof(s->key),str(reply,"sessionKey")))goto done;
    CALL(LOCK);
    if(!cJSON_IsTrue(GET(reply,"lockAcquired"))){rc=SESSION_BUSY;goto done;}
    strcpy(secret,s->key);
    CALL(CENTERS);
    uint64_t start=ops->now();ConCloudProbeResult best={0};
    rc=measure(ops,s,reply,req,secret,&best);if(rc)goto done;
    uint64_t elapsed=ops->now()-start;
    Json *chosen=cJSON_GetArrayItem(GET(req,"pingResults"),0);
    CALL(SELECT_DC);
    Json *port=GET(reply,"port");if(!port)port=GET(GET(reply,"network"),"port");
    int selected=portnum(port?port:GET(chosen,"port"));if(!selected)goto done;
    if(!cJSON_AddStringToObject(req,"dataCenter",str(chosen,"dataCenter")))goto done;
    cJSON_DeleteItemFromObjectCaseSensitive(req,"pingResults");
    Json *net=cJSON_AddObjectToObject(req,"network");if(!net)goto done;
    cJSON_AddNumberToObject(net,"port",selected);cJSON_AddNumberToObject(net,"rtt",(best.rtt_us+999)/1000);
    cJSON_AddNumberToObject(net,"mtu",best.mtu_in);cJSON_AddNumberToObject(net,"mtuUpstream",best.mtu_out);
    cJSON_AddNumberToObject(req,"streamTestTime",elapsed);cJSON_AddNumberToObject(req,"stateExecutionTime",elapsed);
    uint64_t queued=ops->now();
    for(;;){
        if(ops->now()-queued>=900000){rc=QUEUE_TIMEOUT;break;}
        CALL(ALLOCATE);
        char *data=cJSON_PrintUnformatted(reply);if(!data)goto done;
        ConQueueInfo q;rc=con_allocation_parse(data,strlen(data),out,&q,best.mtu_in,best.mtu_out,(unsigned)best.rtt_us);erase(data);
        if(rc!=CN_ALLOC_QUEUED&&rc!=CN_ALLOC_MIGRATING)break;
        if(ops->now()-queued+(unsigned)q.poll_seconds*1000>=900000){rc=QUEUE_TIMEOUT;break;}
        if(ops->wait(rc,&q,h->user)){rc=CN_CAT_CANCEL;break;}
    }
done:
    if(rc)con_ticket_clear(out);
    if(s){sodium_memzero(s,sizeof(*s));free(s);}
    if(secret){sodium_memzero(secret,16384);free(secret);}
    release(req);release(reply);return rc;
}
