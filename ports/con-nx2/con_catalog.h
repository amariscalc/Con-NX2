#ifndef CON_CATALOG_H
#define CON_CATALOG_H
#include <stddef.h>
#include <stdint.h>
enum { CN_CATALOG_PAGE=300,CN_CATALOG_LIMIT=4096,CN_CATALOG_PAGES=100,CN_CATALOG_BODY=5000000 };
enum { CN_CAT_OK=0,CN_CAT_INVALID=-10,CN_CAT_MEMORY=-11,CN_CAT_NETWORK=-12,CN_CAT_DENIED=-13,CN_CAT_LIMIT=-14,CN_CAT_CANCEL=-15 };
typedef struct { char product[129],license[129],name[201]; uint64_t concept; unsigned rank; } ConOwnedTitle;
typedef struct { ConOwnedTitle *titles;size_t count,capacity; } ConCatalog;
void con_catalog_clear(ConCatalog *);
int con_catalog_parse_page(ConCatalog *,const char *,size_t,size_t *rows,uint64_t *fingerprint);
typedef int (*ConCatalogFetch)(void *,unsigned page,char **body,size_t *len);
int con_catalog_fetch(ConCatalog *,ConCatalogFetch,void *);
#endif
