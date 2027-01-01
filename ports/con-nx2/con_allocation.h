#ifndef CON_ALLOCATION_H
#define CON_ALLOCATION_H
#include "con_ticket.h"
enum { CN_ALLOC_INVALID=-1,CN_ALLOC_READY=0,CN_ALLOC_QUEUED=1,CN_ALLOC_MIGRATING=2 };
typedef struct { int position,wait_seconds,migration_percent,poll_seconds; } ConQueueInfo;
/* Parse a service response only; never opens sockets or starts the engine. */
int con_allocation_parse(const char *,size_t,ConTicket *,ConQueueInfo *,unsigned mtu_in,unsigned mtu_out,unsigned rtt_us);
#endif
