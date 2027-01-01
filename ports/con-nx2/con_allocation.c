/* Adapted from Con CloudAllocation.swift. IPv4-only first native backend. */
#include "con_allocation.h"
#include "third_party/cjson/cJSON.h"
#include <arpa/inet.h>
#include <sys/socket.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
extern int sodium_base642bin(unsigned char *,size_t,const char *,size_t,const char *,size_t *,const char **,int);
extern void sodium_memzero(void *,size_t);
static cJSON *field(const cJSON *o,const char *name){cJSON *v=NULL,*p=NULL;if(!cJSON_IsObject(o))return NULL;cJSON_ArrayForEach(p,o)if(p->string&&!strcmp(p->string,name)){if(v)return NULL;v=p;}return v;}
static cJSON *pick(cJSON *slot,cJSON *root,const char *name){cJSON *v=field(slot,name);return v?v:field(root,name);}
static int integer(cJSON *v,int max,int fallback){if(cJSON_IsNumber(v)){double d=v->valuedouble;if(d>=0&&d<=max&&floor(d)==d)return(int)d;return fallback;}const char *s=cJSON_GetStringValue(v);if(!s||!*s)return fallback;unsigned n=0;for(;*s;s++){if(*s<'0'||*s>'9'||n>(unsigned)max/10u)return fallback;n=n*10u+(unsigned)(*s-'0');if(n>(unsigned)max)return fallback;}return(int)n;}
static int ip_public(const char *s,uint8_t a[4]){struct in_addr ip;if(!s||inet_pton(AF_INET,s,&ip)!=1)return 0;memcpy(a,&ip,4);
    return a[0]>0&&a[0]<224&&a[0]!=10&&a[0]!=127&&!(a[0]==169&&a[1]==254)&&!(a[0]==172&&a[1]>=16&&a[1]<=31)&&!(a[0]==192&&(a[1]==168||a[1]==0||(a[1]==88&&a[2]==99)))&&!(a[0]==198&&(a[1]==18||a[1]==19||(a[1]==51&&a[2]==100)))&&!(a[0]==203&&a[1]==0&&a[2]==113)&&!(a[0]==100&&a[1]>=64&&a[1]<=127);
}
int con_allocation_parse(const char *data,size_t n,ConTicket *t,ConQueueInfo *q,unsigned mi,unsigned mo,unsigned rtt){
    if(!t||!q)return CN_ALLOC_INVALID;
    con_ticket_clear(t);*q=(ConQueueInfo){.position=-1,.wait_seconds=-1,.migration_percent=-1,.poll_seconds=15};
    if(!data||!n||n>=2000000||memchr(data,0,n)||mi<576||mi>1454||mo<576||mo>1454||!rtt||rtt>60000000)return CN_ALLOC_INVALID;
    for(size_t i=0;i+5<n;i++)if(!memcmp(data+i,"\\u0000",6))return CN_ALLOC_INVALID;
    char *buf=malloc(n+1);if(!buf)return CN_ALLOC_INVALID;memcpy(buf,data,n);buf[n]=0;cJSON *root=cJSON_ParseWithLengthOpts(buf,n+1,NULL,1);sodium_memzero(buf,n+1);free(buf);
    int rc=CN_ALLOC_INVALID;if(!cJSON_IsObject(root))goto done;
    int poll=integer(field(root,"pollFrequency"),86400,15);q->poll_seconds=poll<5?5:poll>60?60:poll;
    if(cJSON_IsTrue(field(root,"dataMigration"))){q->migration_percent=integer(field(root,"dataMigrationPercentageComplete"),100,-1);rc=CN_ALLOC_MIGRATING;goto done;}
    if(cJSON_IsTrue(field(root,"queued"))){q->position=integer(field(root,"displayQueuePosition"),1000000,-1);if(q->position<0)q->position=integer(field(root,"queuePosition"),1000000,-1);q->wait_seconds=integer(field(root,"waitTimeEstimate"),86400,-1);rc=CN_ALLOC_QUEUED;goto done;}
    cJSON *slot=field(root,"launchSlot");if(!cJSON_IsObject(slot))goto done;
    const char *address=cJSON_GetStringValue(field(slot,"publicIp")),*private_ip=cJSON_GetStringValue(field(slot,"privateIp"));
    const char *session=cJSON_GetStringValue(pick(slot,root,"sessionId")),*key=cJSON_GetStringValue(pick(slot,root,"handshakeKey"));
    uint8_t bytes[4];int port=integer(field(slot,"port"),65535,0);
    if(!ip_public(address,bytes)||!port||!session||!*session||strlen(session)>=sizeof(t->session)||!key||strlen(key)!=24)goto done;
    for(const unsigned char *p=(const unsigned char*)session;*p;p++)if(*p<=32||*p>=127)goto done;
    if(con_cloud_config_default(&t->config)!=CON_OK)goto done;
    size_t written=0;if(sodium_base642bin(t->config.handshake_key,16,key,strlen(key),NULL,&written,NULL,1)||written!=16)goto done;
    unsigned nonzero=0;for(int i=0;i<16;i++)nonzero|=t->config.handshake_key[i];if(!nonzero)goto done;
    cJSON *spec=pick(slot,root,"launchSpecification");const char *specstr=cJSON_GetStringValue(spec);char *rendered=NULL;
    if(!specstr&&(cJSON_IsObject(spec)||cJSON_IsArray(spec))){rendered=cJSON_PrintUnformatted(spec);specstr=rendered;}
    int valid=specstr&&*specstr&&strlen(specstr)<sizeof(t->spec);if(valid)strcpy(t->spec,specstr);
    if(rendered){sodium_memzero(rendered,strlen(rendered));cJSON_free(rendered);}if(!valid)goto done;
    uint8_t prefix=0;if(private_ip){struct in_addr ip;if(inet_pton(AF_INET,private_ip,&ip)!=1)goto done;memcpy(bytes,&ip,4);prefix=bytes[3];}
    strcpy(t->address,address);strcpy(t->session,session);
    t->config.address=t->address;t->config.session_id=t->session;t->config.launch_spec=t->spec;
    t->config.port=(uint16_t)port;t->config.prefix=prefix;t->config.ps5=1;t->config.codec=CON_CODEC_H265;t->config.max_fps=60;t->config.mtu_in=mi;t->config.mtu_out=mo;t->config.rtt_us=rtt;
    rc=CN_ALLOC_READY;
done:cJSON_Delete(root);if(rc!=CN_ALLOC_READY)con_ticket_clear(t);return rc;
}
