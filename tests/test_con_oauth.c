#include "../ports/con-nx2/con_oauth.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static const char state[]="1234567890abcdef1234567890abcdef1234567890abcdef1234567890abcdef";
static const char device[]="1234567890abcdef1234567890abcdef1234567890abcdef";
static const char client[]="12345678-1234-1234-1234-123456789012";
static unsigned tests;
static void check(int kind,const char *url,int expected,const char *value){
    char out[128];memset(out,0xa5,sizeof(out));
    assert(con_oauth_callback(kind,url,state,out,sizeof(out))==expected);
    if(expected==0)assert(!strcmp(out,value));else assert(out[0]==0);
    tests++;
}
int main(void){
    char url[CN_AUTH_URL],buf[CN_AUTH_VALUE];for(int k=0;k<4;k++){
        assert(!con_oauth_url(k,client,state,device,url,sizeof(url)));
        assert(strstr(url,state)&&strstr(url,"https://ca.account.sony.com/api/authz/v3/oauth/authorize?"));
        assert(strstr(url,k==1?"response_type=token":"response_type=code"));
        assert(!strstr(url," "));tests++;
        snprintf(buf,sizeof(buf),"%s%cstate=%s&%s=sample%%2Bvalue",con_oauth_redirect(k),k==1?'#':'?',state,k==1?"access_token":"code");
        check(k,buf,0,"sample+value");
        strcat(buf,"&state=duplicate");check(k,buf,-1,NULL);
    }
    const char *redirect=con_oauth_redirect(0);
#define CASE(fmt,result) do{snprintf(buf,sizeof(buf),fmt,redirect,state);check(0,buf,result,NULL);}while(0)
    CASE("%s.evil?state=%s&code=sample",-1);
    CASE("%s:443?state=%s&code=sample",-1);
    CASE("%s?code=sample&x=%s",-1);
    CASE("%s?state=%s&code=one&code=two",-1);
    CASE("%s?state=%s&code=a%%0D",-1);
    CASE("%s?state=%s&code=a%%00",-1);
    CASE("%s?state=%s&code=%%xx",-1);
    CASE("%s?state=%s&code=sample#fragment",-1);
    CASE("%s?state=%s&error=access_denied",-2);
    CASE("%s?state=%s&error=access_denied&code=sample",-1);
    assert(con_oauth_url(0,"bad",state,device,url,sizeof(url))<0);
    assert(con_oauth_url(2,client,state,"bad",url,sizeof(url))<0);
    assert(con_oauth_url(2,client,state,device,url,10)<0);tests+=3;
    printf("Native OAuth URL/callback %u cases PASS\n",tests);
}
