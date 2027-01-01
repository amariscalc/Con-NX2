/* C port of the public OAuth request/callback formats from Con upstream
 * Sources/SoleCore/PSNCallback.swift and SoleCloud/CloudSession.swift,
 * CloudEntitlement.swift at 7910b068. No credentials or raw URLs logged. */
#include "con_oauth.h"
#include <stdio.h>
#include <string.h>
#include <ctype.h>
static const char account_redirect[]="com.scee.psxandroid.scecompcall://redirect";
static const char entitlement_redirect[]="https://psnow.playstation.com/app/2.2.0/133/5cdcc037d/grc-response.html";
static const char cloud_redirect[]="gaikai://local";
static int hexchar(unsigned char c){return(c>='0'&&c<='9')?c-'0':(c>='a'&&c<='f')?c-'a'+10:(c>='A'&&c<='F')?c-'A'+10:-1;}
static int hextext(const char *s,size_t n){if(!s||strlen(s)!=n)return 0;for(size_t i=0;i<n;i++)if(hexchar((unsigned char)s[i])<0)return 0;return 1;}
static int uuid(const char *s){if(!s||strlen(s)!=36)return 0;for(size_t i=0;i<36;i++){if(i==8||i==13||i==18||i==23){if(s[i]!='-')return 0;}else if(hexchar((unsigned char)s[i])<0)return 0;}return 1;}
const char *con_oauth_redirect(int kind){
    if(kind==CN_AUTH_ACCOUNT)return account_redirect;
    if(kind==CN_AUTH_ENTITLEMENT)return entitlement_redirect;
    if(kind==CN_AUTH_CLOUD||kind==CN_AUTH_STREAM)return cloud_redirect;
    return NULL;
}
static int append(char *out,size_t cap,size_t *n,const char *s,int encode){
    const char digits[]="0123456789ABCDEF";
    for(;*s;s++){unsigned char c=(unsigned char)*s;int safe=(c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.'||c=='~';
        if(encode&&!safe){if(cap-*n<=3)return -1;out[(*n)++]='%';out[(*n)++]=digits[c>>4];out[(*n)++]=digits[c&15];}
        else {if(cap-*n<=1)return -1;out[(*n)++]=(char)c;}
    }out[*n]=0;return 0;
}
static int param(char *out,size_t cap,size_t *n,const char *name,const char *value){
    return append(out,cap,n,name,0)||append(out,cap,n,"=",0)||append(out,cap,n,value,1)||append(out,cap,n,"&",0);
}
int con_oauth_url(int kind,const char *client,const char *state,const char *device,char *out,size_t cap){
    const char *redirect=con_oauth_redirect(kind);size_t n=0;if(!out||!cap)return -1;*out=0;
    if(!redirect||!hextext(state,64)||!uuid(client)||(kind!=CN_AUTH_ACCOUNT&&!hextext(device,48)))return -1;
    const char *scope=kind==CN_AUTH_ACCOUNT?"psn:mobile.v2.core psn:clientapp":kind==CN_AUTH_ENTITLEMENT?"kamaji:get_internal_entitlements":kind==CN_AUTH_STREAM?"id_token:duid id_token:online_id openid oauth:create_authn_ticket_for_cloud_console_signin":"id_token:psn.basic_claims kamaji:s2s.subscriptionsPremium.get id_token:duid id_token:online_id openid psn:s2s";
    if(append(out,cap,&n,"https://ca.account.sony.com/api/authz/v3/oauth/authorize?",0))goto fail;
#define P(k,v) if(param(out,cap,&n,k,v))goto fail
    P("client_id",client);P("redirect_uri",redirect);P("response_type",kind==CN_AUTH_ENTITLEMENT?"token":"code");P("scope",scope);P("state",state);P("prompt",kind==CN_AUTH_ACCOUNT?"login":"none");P("service_entity","urn:service-entity:psn");
    if(kind==CN_AUTH_ACCOUNT){P("access_type","offline");P("ui","pr");P("service_logo","ps");}
    else {P("duid",device);if(kind==CN_AUTH_ENTITLEMENT){P("smcid","pc:psnow");P("applicationId","psnow");}else {P("smcid","qlite");P("applicationId","qlite");P("mid","qlite");P("service_logo","ps");}}
#undef P
    out[n-1]=0;return 0;
fail:*out=0;return -1;
}
static void wipe(void *ptr,size_t n){volatile unsigned char *p=ptr;while(n--)*p++=0;}
static int decode(const char *p,size_t n,char *out,size_t cap){
    size_t i=0;while(n--){unsigned char c=(unsigned char)*p++;if(c=='%'){if(n<2)return -1;int a=hexchar((unsigned char)p[0]),b=hexchar((unsigned char)p[1]);if(a<0||b<0)return -1;c=(unsigned char)(a*16+b);p+=2;n-=2;}
        /* '+' remains literal, matching Foundation URLComponents. */
        if(c<=32||c>=127||i+1>=cap)return -1;
        out[i++]=(char)c;
    }out[i]=0;return 0;
}
int con_oauth_callback(int kind,const char *url,const char *state,char *out,size_t cap){
    const char *redirect=con_oauth_redirect(kind);if(!out||!cap)return CN_AUTH_INVALID;out[0]=0;
    if(!url||strlen(url)>=CN_AUTH_VALUE||!redirect||!hextext(state,64))return CN_AUTH_INVALID;
    size_t r=strlen(redirect);if(strncmp(url,redirect,r))return CN_AUTH_INVALID;
    const char *p=url+r;if(kind!=CN_AUTH_ENTITLEMENT&&*p=='/')p++;
    if(*p!='?'&&!(kind==CN_AUTH_ENTITLEMENT&&*p=='#'))return CN_AUTH_INVALID;
    if(kind!=CN_AUTH_ENTITLEMENT&&strchr(p,'#'))return CN_AUTH_INVALID;
    int states=0,values=0,errors=0;
    const char *wanted=kind==CN_AUTH_ENTITLEMENT?"access_token":"code";
    char name[64],v[CN_AUTH_VALUE];p++;
    while(*p){const char *end=p+strcspn(p,"&#");const char *eq=memchr(p,'=',(size_t)(end-p));
        if(!eq||decode(p,(size_t)(eq-p),name,sizeof(name))||decode(eq+1,(size_t)(end-eq-1),v,sizeof(v)))goto fail;
        if(!strcmp(name,"state")){if(++states!=1||strcmp(v,state))goto fail;}
        else if(!strcmp(name,wanted)){if(++values!=1||!*v||strlen(v)>=cap)goto fail;strcpy(out,v);}
        else if(!strcmp(name,"error")){if(++errors!=1||!*v)goto fail;}
        if(!*end)break;
        p=end+1;
    }
    if(states==1&&errors==1&&!values){wipe(v,sizeof(v));wipe(out,cap);return CN_AUTH_DENIED;}
    if(states==1&&values==1&&!errors){wipe(v,sizeof(v));return CN_AUTH_OK;}
fail:wipe(v,sizeof(v));wipe(out,cap);return CN_AUTH_INVALID;
}
