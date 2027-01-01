#include "../ports/con-nx2/con_session.h"
#include "../ports/con-nx2/con_catalog.h"
#include "../ports/con-nx2/con_oauth.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
enum {OK,BUSY,DENIED,CANCEL,TIMEOUT,UNREACHABLE,MALFORMED};
static int scenario,waits,probes;
static unsigned next;
static uint64_t clock_ms;
static uint64_t now(void){return clock_ms;}
static int wait_step(int state,const ConQueueInfo *q,void *user){
    (void)user;
    assert(waits?state==CN_ALLOC_MIGRATING&&q->migration_percent==50:state==CN_ALLOC_QUEUED&&q->position==7);
    waits++;clock_ms+=scenario==TIMEOUT?900000:q->poll_seconds*1000;
    return scenario==CANCEL;
}
static int probe(const ConCloudProbeConfig *cfg,ConCloudProbeResult *r){
    assert(!strcmp(cfg->credential,"locked")&&cfg->port==2053);
    probes++;
    assert(strcmp(cfg->address,"127.0.0.1"));
    r->status=CON_PROBE_OK;r->rtt_us=probes==1?30000:20000;r->rtt_samples=2;
    r->mtu_in=1454;r->mtu_out=1254;
    return scenario==UNREACHABLE?-1:CON_OK;
}
static int grant(int kind,const char *id,const char *device,char *out,size_t cap,FILE *log){
    (void)log;assert(strlen(id)==36&&!strcmp(device,"device")&&cap>8);
    if(scenario==DENIED)return CN_AUTH_DENIED;
    strcpy(out,kind==CN_AUTH_CLOUD?"cloud":"stream");return 0;
}
static int request(Session *s,unsigned stage,const char *post,char **data,size_t *len){
    assert(stage==next);if(stage!=ALLOCATE)next++;
    assert(!s->http->token);
    const char *v="{}";
    switch(stage){
    case CLIENTS:assert(!post);v="{\"gkClientId\":\"12345678-1234-1234-1234-123456789012\",\"streamServerClientId\":\"12345678-1234-1234-1234-123456789013\"}";break;
    case CONFIG:v="{\"configKey\":\"key\"}";break;
    case START:assert(strstr(post,"\"entitlementId\":\"owned\""));v="{\"sessionId\":\"sid\"}";break;
    case AUTHORIZE:assert(strstr(post,"\"stream\"")&&strstr(post,"\"cloud\""));v="{\"sessionKey\":\"locked\"}";break;
    case LOCK:v=scenario==BUSY?"{\"lockAcquired\":false}":"{\"lockAcquired\":true}";break;
    case CENTERS:v="[{\"dataCenter\":\"local\",\"publicIp\":\"127.0.0.1\",\"port\":2053},{\"dataCenter\":\"slow\",\"publicIp\":\"8.8.8.8\",\"port\":2053},{\"dataCenter\":\"fast\",\"publicIp\":\"1.1.1.1\",\"port\":2053}]";break;
    case SELECT_DC:assert(strstr(post,"\"fast\"")<strstr(post,"\"slow\""));v="{\"network\":{\"port\":2054}}";break;
    case ALLOCATE:
        assert(strstr(post,"\"dataCenter\":\"fast\"")&&strstr(post,"\"port\":2054")&&!strstr(post,"pingResults"));
        if(scenario==MALFORMED)v="{";
        else if(!waits)v="{\"queued\":true,\"queuePosition\":7}";
        else if(waits==1)v="{\"dataMigration\":true,\"dataMigrationPercentageComplete\":50}";
        else v="{\"launchSlot\":{\"publicIp\":\"8.8.8.8\",\"port\":2053,\"sessionId\":\"test\",\"handshakeKey\":\"KioqKioqKioqKioqKioqKg==\",\"launchSpecification\":{\"test\":true}}}";
        break;
    default:assert(0);
    }
    *len=strlen(v);*data=malloc(*len+1);assert(*data);strcpy(*data,v);return 0;
}
int main(void){
    const SessionOps ops={request,grant,probe,now,wait_step};ConHttp h={0};ConTicket t;
    int expected[]={0,SESSION_BUSY,CN_AUTH_DENIED,CN_CAT_CANCEL,QUEUE_TIMEOUT,NO_CENTER,BAD_RESPONSE};
    for(scenario=OK;scenario<=MALFORMED;scenario++){
        next=waits=probes=clock_ms=0;memset(&t,1,sizeof(t));
        assert(con_session_launch(&ops,&h,"device","owned",&t)==expected[scenario]);
        if(!scenario)assert(waits==2&&probes==2&&t.config.rtt_us==20000&&t.config.port==2053&&t.config.address==t.address);
        else for(size_t i=0;i<sizeof(t);i++)assert(!((unsigned char*)&t)[i]);
        con_ticket_clear(&t);
    }
    puts("Session orchestration 7/7 PASS (mock service, browser and probe).");
}
