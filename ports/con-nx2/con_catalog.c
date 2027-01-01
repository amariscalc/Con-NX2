/* Owned PS5 entitlement subset, adapted from upstream CloudEntitlement.swift.
 * These are candidates, not a guarantee of cloud availability or subscription. */
#include "con_catalog.h"
#include "third_party/cjson/cJSON.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
static cJSON *field(const cJSON *o,const char *name){
    cJSON *v=NULL,*p=NULL;if(!cJSON_IsObject(o))return NULL;
    cJSON_ArrayForEach(p,o)if(p->string&&!strcmp(p->string,name)){if(v)return NULL;v=p;}
    return v;
}
static const char *str(const cJSON *o,const char *key){return cJSON_GetStringValue(field(o,key));}
static int id(const char *s){if(!s||!*s||strlen(s)>128)return 0;for(;*s;s++)if(!((*s>='a'&&*s<='z')||(*s>='A'&&*s<='Z')||(*s>='0'&&*s<='9')||*s=='_'||*s=='-'))return 0;return 1;}
static uint64_t integer(const cJSON *v){
    if(cJSON_IsNumber(v)){double d=v->valuedouble;if(d>=0&&d<=9007199254740991.0&&floor(d)==d)return (uint64_t)d;return 0;}
    const char *s=cJSON_GetStringValue(v);uint64_t n=0;if(!s||!*s)return 0;
    for(;*s;s++){if(*s<'0'||*s>'9'||n>(UINT64_MAX-9)/10)return 0;n=n*10+(unsigned)(*s-'0');}return n;
}
static int suffix(const char *s,const char *end){size_t n=s?strlen(s):0,m=strlen(end);return n>=m&&!strcmp(s+n-m,end);}
static void display_name(char out[201],const char *name,const char *fallback){
    /* Do not let remote strings emit console control sequences. Preserve valid
     * ASCII and UTF-8 bytes; trim at a complete code-point boundary. */
    if(!name||!*name)name=fallback;
    size_t i=0;for(;*name&&i<200;name++){unsigned char c=(unsigned char)*name;if(c<32||c==127)continue;out[i++]=(char)c;}
    if(*name){while(i&&((unsigned char)out[i-1]&0xc0)==0x80)i--;if(i&&(unsigned char)out[i-1]>=0xc0)i--;}
    if(!i){strncpy(out,fallback,200);out[200]=0;}else out[i]=0;
}
static int add(ConCatalog *c,const ConOwnedTitle *t){
    for(size_t i=0;i<c->count;i++)if(!strcmp(c->titles[i].product,t->product)){if(t->rank>c->titles[i].rank)c->titles[i]=*t;return 0;}
    if(c->count==CN_CATALOG_LIMIT)return CN_CAT_LIMIT;
    if(c->count==c->capacity){size_t cap=c->capacity?c->capacity*2:64;if(cap>CN_CATALOG_LIMIT)cap=CN_CATALOG_LIMIT;void *p=realloc(c->titles,cap*sizeof(*c->titles));if(!p)return CN_CAT_MEMORY;c->titles=p;c->capacity=cap;}
    c->titles[c->count++]=*t;return 0;
}
void con_catalog_clear(ConCatalog *c){if(!c)return;if(c->titles){volatile unsigned char *p=(volatile unsigned char*)c->titles;size_t n=c->capacity*sizeof(*c->titles);while(n--)*p++=0;free(c->titles);}memset(c,0,sizeof(*c));}
int con_catalog_parse_page(ConCatalog *c,const char *body,size_t len,size_t *rows,uint64_t *fingerprint){
    if(!c||!body||!rows||!fingerprint||!len||len>=CN_CATALOG_BODY||memchr(body,0,len))return CN_CAT_INVALID;
    /* cJSON exposes C strings: reject embedded NUL JSON escapes before parse. */
    for(size_t i=0;i+5<len;i++)if(!memcmp(body+i,"\\u0000",6))return CN_CAT_INVALID;
    char *text=malloc(len+1);if(!text)return CN_CAT_MEMORY;memcpy(text,body,len);text[len]=0;
    cJSON *root=cJSON_ParseWithLengthOpts(text,len+1,NULL,1);free(text);
    cJSON *array=field(root,"entitlements");int n=cJSON_IsArray(array)?cJSON_GetArraySize(array):-1;
    if(n<0||n>CN_CATALOG_PAGE){cJSON_Delete(root);return CN_CAT_INVALID;}
    *rows=(size_t)n;*fingerprint=1469598103934665603ULL;
    cJSON *row=NULL;int rc=0;
    cJSON_ArrayForEach(row,array){
        if(!cJSON_IsObject(row)){rc=CN_CAT_INVALID;break;}
        const char *product=str(row,"product_id"),*license=str(row,"id");
        /* Fingerprint all rows, even ineligible ones, to detect repetition. */
        const char *keys[]={license,product};for(int k=0;k<2;k++){const unsigned char *s=(const unsigned char *)keys[k];if(s)for(;*s;s++){*fingerprint^=*s;*fingerprint*=1099511628211ULL;}*fingerprint^=0xff;*fingerprint*=1099511628211ULL;}
        if(!cJSON_IsTrue(field(row,"active_flag"))||!id(product)||!id(license))continue;
        cJSON *meta=field(row,"game_meta");const char *pkg=str(meta,"package_type");
        if(integer(field(row,"feature_type"))!=3&&!suffix(pkg,"GD")&&!suffix(pkg,"GS"))continue;
        if(!strstr(product,"-PPSA")&&!strstr(license,"-PPSA"))continue;
        const char *launch=license;
        if(strstr(product,"-PPSA")&&strstr(license,"-CUSA"))launch=product;
        else if(strstr(license,"-CUSA"))continue;
        ConOwnedTitle t={0};strcpy(t.product,product);strcpy(t.license,launch);
        t.concept=integer(field(row,"conceptId"));if(!t.concept)t.concept=integer(field(row,"concept_id"));if(!t.concept)t.concept=integer(field(meta,"conceptId"));if(!t.concept)t.concept=integer(field(meta,"concept_id"));
        t.rank=(strstr(launch,"-PPSA")?4:0)+(integer(field(row,"license_type"))==4?2:0)+(suffix(pkg,"GS")?1:0);
        display_name(t.name,str(meta,"name"),product);rc=add(c,&t);if(rc)break;
    }
    cJSON_Delete(root);return rc;
}
int con_catalog_fetch(ConCatalog *c,ConCatalogFetch fetch,void *user){
    if(!c||!fetch)return CN_CAT_INVALID;
    con_catalog_clear(c);uint64_t seen[CN_CATALOG_PAGES];int rc=CN_CAT_LIMIT;
    for(unsigned page=0;page<CN_CATALOG_PAGES;page++){
        char *data=NULL;size_t len=0,n=0;uint64_t fp=0;
        rc=fetch(user,page,&data,&len);if(!rc)rc=con_catalog_parse_page(c,data,len,&n,&fp);
        if(data){volatile char *p=data;size_t wipe=len<CN_CATALOG_BODY?len:0;while(wipe--)*p++=0;free(data);}
        if(rc)break;
        if(n<CN_CATALOG_PAGE)return CN_CAT_OK;
        for(unsigned j=0;j<page;j++)if(fp==seen[j]){rc=CN_CAT_INVALID;goto done;}
        seen[page]=fp;rc=CN_CAT_LIMIT;
    }
done:con_catalog_clear(c);return rc;
}
