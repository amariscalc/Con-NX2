#ifndef CON_HTTP_H
#define CON_HTTP_H
#include <stdio.h>
#include <stddef.h>
typedef struct { const char *token,*ca_path; FILE *log;int (*cancel)(void *);void *user; } ConHttp;
int con_http_start(void);
void con_http_stop(void);
int con_http_entitlement_page(void *,unsigned,char **,size_t *);
#endif
