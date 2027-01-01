#pragma once
#include "con_http.h"
enum { CLIENTS, CONFIG, START, AUTHORIZE, LOCK, CENTERS, SELECT_DC, ALLOCATE, ACTIONS };
enum { SESSION_BUSY=-21, NO_CENTER=-22, QUEUE_TIMEOUT=-23, BAD_RESPONSE=-24 };
typedef struct {
    char id[129],key[16384];
    int rotated;
    ConHttp *http;
} Session;
int con_service_request(Session *,unsigned,const char *,char **,size_t *);
