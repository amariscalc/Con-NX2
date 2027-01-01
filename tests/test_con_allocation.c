#include "../ports/con-nx2/con_allocation.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void check(const char *v,int expected){ConTicket *t=calloc(1,sizeof(*t));ConQueueInfo q;assert(t);int r=con_allocation_parse(v,strlen(v),t,&q,1454,1254,30000);assert(r==expected);if(r==CN_ALLOC_READY){assert(t->config.port==2053&&t->config.prefix==9&&t->config.codec==CON_CODEC_H265&&t->config.handshake_key[0]==42&&!strcmp(t->spec,"{\"test\":true}"));}else{for(size_t i=0;i<sizeof(*t);i++)assert(!((unsigned char*)t)[i]);}if(r==CN_ALLOC_QUEUED)assert(q.position==7&&q.poll_seconds==5);if(r==CN_ALLOC_MIGRATING)assert(q.migration_percent==50&&q.poll_seconds==60);con_ticket_clear(t);free(t);}
int main(void){
    check("{\"queued\":true,\"queuePosition\":\"7\",\"pollFrequency\":1}",CN_ALLOC_QUEUED);
    check("{\"dataMigration\":true,\"dataMigrationPercentageComplete\":50,\"pollFrequency\":100}",CN_ALLOC_MIGRATING);
    check("{\"launchSlot\":{\"publicIp\":\"8.8.8.8\",\"privateIp\":\"10.0.0.9\",\"port\":\"2053\",\"sessionId\":\"test\",\"handshakeKey\":\"KioqKioqKioqKioqKioqKg==\",\"launchSpecification\":{\"test\":true}}}",CN_ALLOC_READY);
    check("{\"launchSlot\":{\"publicIp\":\"192.0.2.1\",\"port\":2053,\"sessionId\":\"test\",\"handshakeKey\":\"KioqKioqKioqKioqKioqKg==\",\"launchSpecification\":{}}}",CN_ALLOC_INVALID);
    check("{\"launchSlot\":{\"publicIp\":\"8.8.8.8\",\"port\":0}}",CN_ALLOC_INVALID);
    check("{\"launchSlot\":{\"publicIp\":\"8.8.8.8\",\"port\":2053,\"sessionId\":\"test\",\"handshakeKey\":\"AAAAAAAAAAAAAAAAAAAAAA==\",\"launchSpecification\":{}}}",CN_ALLOC_INVALID);
    puts("Allocation response parser 6/6 PASS: ready, queue, migration, reserved address, port and handshake checks.");
}
