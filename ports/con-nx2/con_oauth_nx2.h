#ifndef CON_OAUTH_NX2_H
#define CON_OAUTH_NX2_H
#include <stdio.h>
#include <stddef.h>
/* The caller owns an ephemeral entitlement token; wipe after catalogue fetch. */
int con_native_authenticate(char device[49],char *,size_t,FILE *);
int con_browser_grant(int,const char *,const char *,char *,size_t,FILE *);
#endif
