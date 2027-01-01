#ifndef CON_OAUTH_H
#define CON_OAUTH_H
#include <stddef.h>
enum { CN_AUTH_ACCOUNT, CN_AUTH_ENTITLEMENT, CN_AUTH_CLOUD, CN_AUTH_STREAM };
enum { CN_AUTH_OK=0, CN_AUTH_INVALID=-1, CN_AUTH_DENIED=-2, CN_AUTH_CANCEL=-3, CN_AUTH_BROWSER=-4 };
#define CN_AUTH_STATE 65
#define CN_AUTH_URL 2048
#define CN_AUTH_VALUE 4096
const char *con_oauth_redirect(int kind);
int con_oauth_url(int kind,const char *client,const char *state,const char *device,char *out,size_t cap);
int con_oauth_callback(int kind,const char *url,const char *state,char *out,size_t cap);
#endif
