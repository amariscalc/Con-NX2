#ifndef CON_OAUTH_NX2_H
#define CON_OAUTH_NX2_H
#include <stdio.h>
#include <stddef.h>
/* The caller owns an ephemeral entitlement token; wipe after catalogue fetch. */
int con_native_authenticate(char *,size_t,FILE *);
#endif
