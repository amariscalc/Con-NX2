#include "../ports/con-nx2/con_catalog.h"
#include "../ports/con-nx2/con_http.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static const char valid[]="{\"entitlements\":["
"{\"id\":\"TEST-PPSA00000000-LOW\",\"product_id\":\"TEST-PPSA00000000-GAME\",\"active_flag\":true,\"feature_type\":3,\"game_meta\":{\"name\":\"Test Game\"}},"
"{\"id\":\"TEST-PPSA00000000-HIGH\",\"product_id\":\"TEST-PPSA00000000-GAME\",\"active_flag\":true,\"license_type\":4,\"game_meta\":{\"name\":\"Test \\u00e9 Game\",\"package_type\":\"PS5GS\",\"concept_id\":\"42\"}},"
"{\"id\":\"TEST-PPSA00000001-INACTIVE\",\"product_id\":\"TEST-PPSA00000001-GAME\",\"active_flag\":false,\"feature_type\":3},"
"{\"id\":\"TEST-PPSA00000002-DLC\",\"product_id\":\"TEST-PPSA00000002-GAME\",\"active_flag\":true,\"feature_type\":1},"
"{\"id\":\"TEST-CUSA00000000-PS4\",\"product_id\":\"TEST-CUSA00000000-GAME\",\"active_flag\":true,\"feature_type\":3},"
"{\"id\":\"TEST-CUSA00000000-CROSS\",\"product_id\":\"TEST-PPSA00000003-GAME\",\"active_flag\":true,\"feature_type\":3},"
"{\"id\":\"TEST-PPSA00000004-DUP\",\"product_id\":\"TEST-PPSA00000004-GAME\",\"active_flag\":true,\"active_flag\":false,\"feature_type\":3}]}";
typedef struct {int mode;unsigned calls;} Fixture;
static int mock(void *u,unsigned page,char **body,size_t *len){
    Fixture *f=u;f->calls++;*body=NULL;*len=0;
    if(f->mode==2)return CN_CAT_DENIED;
    if(page&&f->mode==0){*body=malloc(sizeof(valid));memcpy(*body,valid,sizeof(valid));*len=strlen(valid);return 0;}
    size_t cap=24000;*body=malloc(cap);assert(*body);
    size_t at=(size_t)snprintf(*body,cap,"{\"entitlements\":[");
    for(int i=0;i<300;i++)at+=(size_t)snprintf(*body+at,cap-at,"%s{\"id\":\"ROW%d\",\"active_flag\":false}",i?",":"",i);
    at+=(size_t)snprintf(*body+at,cap-at,"]}");assert(at<cap);*len=at;return 0;
}
static int cancel(void *u){(void)u;return 1;}
int main(void){
    ConCatalog c={0};size_t rows=0;uint64_t fp=0;
    assert(con_catalog_parse_page(&c,valid,strlen(valid),&rows,&fp)==0&&rows==7&&c.count==2);
    assert(!strcmp(c.titles[0].license,"TEST-PPSA00000000-HIGH")&&c.titles[0].concept==42);
    assert(!strcmp(c.titles[0].name,"Test \xc3\xa9 Game"));
    assert(!strcmp(c.titles[1].license,"TEST-PPSA00000003-GAME"));
    con_catalog_clear(&c);
    const char *invalid[]={"{\"entitlements\":{}}","{\"entitlements\":[42]}","{\"entitlements\":[] ,\"entitlements\":[]}","{\"entitlements\":[]} garbage","{\"entitlements\":[{\"id\":\"x\\u0000y\"}]}","{\"entitlements\":[", "[]"};
    for(size_t i=0;i<sizeof(invalid)/sizeof(*invalid);i++)assert(con_catalog_parse_page(&c,invalid[i],strlen(invalid[i]),&rows,&fp)==CN_CAT_INVALID);
    Fixture f={0};assert(con_catalog_fetch(&c,mock,&f)==0&&f.calls==2&&c.count==2);con_catalog_clear(&c);
    f=(Fixture){.mode=1};assert(con_catalog_fetch(&c,mock,&f)==CN_CAT_INVALID&&f.calls==2&&!c.count);
    f=(Fixture){.mode=2};assert(con_catalog_fetch(&c,mock,&f)==CN_CAT_DENIED&&!c.count);
    char *data=NULL;size_t len=0;assert(con_http_start()==0);
    ConHttp h={.token="bad\r\nheader"};assert(con_http_entitlement_page(&h,0,&data,&len)==CN_CAT_INVALID&&!data);
    h.token="synthetic-token";h.cancel=cancel;
    assert(con_http_entitlement_page(&h,100,&data,&len)==CN_CAT_INVALID&&!data);
    assert(con_http_entitlement_page(&h,0,&data,&len)==CN_CAT_CANCEL&&!data);
    con_http_stop();
    puts("Owned-library tests PASS: selection, deduplication, inactive/DLC/PS4 exclusion, JSON rejection, pagination, repeat guard, refusal and HTTP preflight (no service access).");
}
