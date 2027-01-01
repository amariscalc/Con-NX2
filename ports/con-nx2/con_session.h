#ifndef CON_SESSION_H
#define CON_SESSION_H
#include "con_allocation.h"
#include "con_http.h"
#include "con_service.h"
typedef struct {
    int (*request)(Session *,unsigned,const char *,char **,size_t *);
    int (*grant)(int,const char *,const char *,char *,size_t,FILE *);
    int (*probe)(const ConCloudProbeConfig *,ConCloudProbeResult *);
    uint64_t (*now)(void);
    int (*wait)(int,const ConQueueInfo *,void *);
} SessionOps;
int con_session_launch(const SessionOps *,ConHttp *,const char *,const char *,ConTicket *);
#endif
