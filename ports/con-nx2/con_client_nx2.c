#include "con_session.h"
#include "con_ticket.h"
#include "con_player_nx2.h"
#include "con_oauth_nx2.h"
#include "con_oauth.h"
#include "con_catalog.h"
#include "con_http.h"
#include <arpa/inet.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
extern void sodium_memzero(void *,size_t);
static uint64_t millis(void){struct timespec t;if(clock_gettime(CLOCK_MONOTONIC,&t))return 0;return (uint64_t)t.tv_sec*1000+t.tv_nsec/1000000;}
#include "qrcodegen.h"
static int phone_test(PadState *pad){
    Framebuffer fb={0};
    struct sockaddr_in addr={0};
    addr.sin_len=sizeof(addr);addr.sin_family=AF_INET;
    addr.sin_addr.s_addr=(uint32_t)gethostid();
    uint32_t ip=ntohl(addr.sin_addr.s_addr);
    if((ip>>24)!=10&&(ip>>20)!=0xac1&&(ip>>16)!=0xc0a8)return -1;
    uint8_t bytes[12];
    if(R_FAILED(csrngInitialize()))return -1;
    Result rr=csrngGetRandomBytes(bytes,sizeof(bytes));csrngExit();
    if(R_FAILED(rr))return -1;
    char path[25],url[80],request[48],host[16];
    for(int i=0;i<12;i++)snprintf(path+2*i,3,"%02x",bytes[i]);
    int fd=socket(AF_INET,SOCK_STREAM,0),rc=-1;
    if(fd<0)return -1;
    socklen_t len=sizeof(addr);
    if(bind(fd,(struct sockaddr *)&addr,len)||listen(fd,3)||getsockname(fd,(struct sockaddr *)&addr,&len)||
       !inet_ntop(AF_INET,&addr.sin_addr,host,sizeof(host)))goto done;
    snprintf(url,sizeof(url),"http://%s:%u/%s",host,(unsigned)ntohs(addr.sin_port),path);
    snprintf(request,sizeof(request),"GET /%s HTTP/1.",path);
    uint8_t qr[qrcodegen_BUFFER_LEN_FOR_VERSION(6)],tmp[sizeof(qr)];
    if(!qrcodegen_encodeText(url,tmp,qr,qrcodegen_Ecc_MEDIUM,1,6,qrcodegen_Mask_AUTO,true))goto done;
    if(R_FAILED(framebufferCreate(&fb,nwindowGetDefault(),1280,720,PIXEL_FORMAT_RGBA_8888,2))||
       R_FAILED(framebufferMakeLinear(&fb)))goto done;
    int side=qrcodegen_getSize(qr),scale=700/(side+8);
    u32 stride=0;uint8_t *pixels=framebufferBegin(&fb,&stride);
    if(!pixels||stride<5120)goto done;
    memset(pixels,255,(size_t)stride*720);
    for(int y=0;y<side;y++)for(int x=0;x<side;x++)if(qrcodegen_getModule(qr,x,y))
        for(int row=0;row<scale;row++){
            uint32_t *dst=(uint32_t *)(pixels+((720-side*scale)/2+y*scale+row)*stride)+(1280-side*scale)/2+x*scale;
            for(int col=0;col<scale;col++)dst[col]=0xff000000u;
        }
    framebufferEnd(&fb);
    uint64_t start=millis();if(!start)goto done;
    rc=0;
    while(appletMainLoop()&&millis()-start<120000){
        padUpdate(pad);if(padGetButtonsDown(pad)&HidNpadButton_Plus)break;
        struct pollfd p={fd,POLLIN,0};int n=poll(&p,1,60);
        if(n<0)break;
        if(!(p.revents&POLLIN))continue;
        int client=accept(fd,NULL,NULL);if(client<0)continue;
        p=(struct pollfd){client,POLLIN,0};
        char buf[512];size_t used=0;uint64_t begin=millis();
        while(used<sizeof(buf)&&millis()-begin<1200&&poll(&p,1,300)>0){
            int got=recv(client,buf+used,sizeof(buf)-used,0);if(got<=0)break;
            used+=(size_t)got;if(memchr(buf,'\n',used))break;
        }
        if(used>strlen(request)&&!memcmp(buf,request,strlen(request))){
            static const char page[]="HTTP/1.1 200 OK\r\nCache-Control: no-store\r\nContent-Type: text/plain; charset=utf-8\r\nConnection: close\r\n\r\nCon-NX2 0.0.9 - Conexion local correcta. Solo prueba de red. No se ha iniciado sesion en PSN.";
            if(send(client,page,sizeof(page)-1,0)==(int)sizeof(page)-1)rc=1;
        }
        close(client);if(rc)break;
    }
done:
    if(fb.has_init)framebufferClose(&fb);
    close(fd);return rc;
}
static int pairing(ConTicket *ticket,PadState *pad,int test,FILE *f){
    unsigned attempts=0,rejected=0;
    uint8_t key[CN_TICKET_KEY]={0};
    int fd=-1,ok=-1;
    if(R_FAILED(csrngInitialize()))return -1;
    Result rr=csrngGetRandomBytes(key,sizeof(key));csrngExit();
    if(R_FAILED(rr))goto done;
    fd=socket(AF_INET,SOCK_STREAM,0);if(fd<0)goto done;
    struct sockaddr_in local={0};
    local.sin_len=sizeof(local);local.sin_family=AF_INET;
    local.sin_addr.s_addr=(uint32_t)gethostid();local.sin_port=0;
    if(!local.sin_addr.s_addr||local.sin_addr.s_addr==htonl(INADDR_NONE)||
       (ntohl(local.sin_addr.s_addr)>>24)==127)goto done;
    if(bind(fd,(struct sockaddr *)&local,sizeof(local))||listen(fd,2))goto done;
    socklen_t len=sizeof(local);if(getsockname(fd,(struct sockaddr *)&local,&len))goto done;
    char ip[16];if(!inet_ntop(AF_INET,&local.sin_addr,ip,sizeof(ip)))goto done;
    printf("\x1b[2J\x1b[HCon NX2 - %s\n\nAddress: %s\nPort: %u\nKey (one use):\n",test?"OFFLINE LAN test":"private LAN pairing",ip,ntohs(local.sin_port));
    for(unsigned i=0;i<sizeof(key);i++)printf("%02x",key[i]);
    printf("\n\n%s\nPLUS cancels. Pairing expires in 10 minutes.\n",test?"PC: python3 send_ticket.py --offline-test\nNo PlayStation connection in this mode.":"Authorize the game on Con desktop.\nOnly the allocated stream is transferred.");
    consoleUpdate(NULL);
    uint64_t start=millis();if(!start)goto done;
    uint64_t until=start+600000;
    while(appletMainLoop()&&millis()<until){
        padUpdate(pad);if(padGetButtonsDown(pad)&HidNpadButton_Plus)break;
        struct pollfd p={fd,POLLIN,0};int ret=poll(&p,1,100);
        if(ret<0)break;
        if(!ret||!(p.revents&POLLIN))continue;
        int client=accept(fd,NULL,NULL);if(client<0)continue;
        attempts++;
        int received=test?con_ticket_receive_test(ticket,client,key,5000):con_ticket_receive(ticket,client,key,5000);
        if(!received){
            /* No replay: close listener and wipe pairing key after first valid packet. */
            unsigned char ack=1;(void)send(client,&ack,1,0);ok=0;close(client);break;
        }
        rejected++;close(client);
        printf("Rejected handoff (%u). Try again.\n",rejected);consoleUpdate(NULL);
    }
done:
    if(fd>=0)close(fd);
    sodium_memzero(key,sizeof(key));
    if(f){fprintf(f,"Pairing attempts %u rejected %u accepted %d\n",attempts,rejected,ok==0);fflush(f);}
    return ok;
}
static int choose(PadState *pad){
    printf("\x1b[2J\x1b[HCon NX2 0.0.9 - experimental\n\nA: Standalone PlayStation sign-in and library (experimental)\nB: Phone QR network test (same Wi-Fi, no PSN login, PLUS cancels)\nY: Optional desktop-authorized diagnostic\nX: Offline encrypted LAN pairing test\nPLUS: Exit\n\nSign in only in the system Sony browser.\n");
    while(appletMainLoop()){
        padUpdate(pad);uint64_t b=padGetButtonsDown(pad);
        if(b&HidNpadButton_Plus)return -1;
        if(b&HidNpadButton_B)return 3;
        if(b&HidNpadButton_A)return 2;
        if(b&HidNpadButton_Y)return 0;
        if(b&HidNpadButton_X)return 1;
        consoleUpdate(NULL);svcSleepThread(16000000);
    }
    return -1;
}
static void result_screen(PadState *pad,const char *result){
    printf("\x1b[2J\x1b[HCon NX2 0.0.9\n\n%s\n\nLog: /switch/con-nx2/client.log\nPLUS: Exit\n",result);
    while(appletMainLoop()){
        padUpdate(pad);if(padGetButtonsDown(pad)&HidNpadButton_Plus)break;
        consoleUpdate(NULL);svcSleepThread(16000000);
    }
}
static int catalog_cancel(void *user){
    PadState *pad=user;if(!appletMainLoop())return 1;padUpdate(pad);return (padGetButtonsDown(pad)&HidNpadButton_Plus)!=0;
}
static int catalog_list(PadState *pad,const ConCatalog *c){
    size_t selected=0;int redraw=1;
    while(appletMainLoop()){
        if(redraw){
            printf("\x1b[2J\x1b[HPS5 owned library candidates: %zu\nCloud availability not validated.\n\n",c->count);
            size_t base=selected/12*12;
            for(size_t i=base;i<c->count&&i<base+12;i++)printf("%s %.76s\n",i==selected?">":" ",c->titles[i].name);
            printf("\nD-pad: select | A: request stream | PLUS: exit\n");consoleUpdate(NULL);redraw=0;
        }
        padUpdate(pad);uint64_t b=padGetButtonsDown(pad);
        if(b&HidNpadButton_Plus)break;
        if((b&HidNpadButton_A)&&c->count)return (int)selected;
        if((b&HidNpadButton_Up)&&selected){selected--;redraw=1;}
        if((b&HidNpadButton_Down)&&selected+1<c->count){selected++;redraw=1;}
        if((b&HidNpadButton_Left)&&selected){selected=selected>=12?selected-12:0;redraw=1;}
        if((b&HidNpadButton_Right)&&selected+1<c->count){selected=selected+12<c->count?selected+12:c->count-1;redraw=1;}
        svcSleepThread(16000000);
    }
    return -1;
}
static int queue_wait(int state,const ConQueueInfo *q,void *user){
    printf("\x1b[2J\x1b[H");
    if(state==CN_ALLOC_MIGRATING){
        printf("Moving game data");
        if(q->migration_percent>=0)printf(" %d%%",q->migration_percent);
    }else{
        printf("Waiting for a server");
        if(q->position>=0)printf("   Position: %d",q->position);
        if(q->wait_seconds>=0)printf("   Estimated wait: %d s",q->wait_seconds);
    }
    printf("\n");
    printf("PLUS: cancel\n");consoleUpdate(NULL);
    for(int i=0;i<q->poll_seconds*1000;i+=16){
        if(catalog_cancel(user))return 1;
        svcSleepThread(16000000);
    }
    return 0;
}
static int grant(int kind,const char *client,const char *device,char *value,size_t cap,FILE *log){
    consoleExit(NULL);
    int rc=con_browser_grant(kind,client,device,value,cap,log);
    consoleInit(NULL);
    printf("Preparing stream... PLUS: cancel\n");consoleUpdate(NULL);
    return rc;
}
static int standalone(PadState *pad,FILE *log,ConTicket *ticket){
    char device[49]={0};int ready=0;
    char *token=calloc(1,CN_AUTH_VALUE);ConCatalog catalog={0};
    if(!token||!ticket){free(token);result_screen(pad,"Not enough memory.");return 0;}
    consoleExit(NULL);
    int rc=con_native_authenticate(device,token,CN_AUTH_VALUE,log);
    consoleInit(NULL);
    if(rc!=CN_AUTH_OK){
        result_screen(pad,rc==CN_AUTH_DENIED?"Sony refused authorization. See log.":rc==CN_AUTH_CANCEL?"Browser closed before callback. See log.":"Native browser/callback failed. See log.");
    }else{
        printf("\x1b[2J\x1b[HLoading your PS5 owned library...\nPLUS: cancel\n");consoleUpdate(NULL);
        int sockets=R_SUCCEEDED(socketInitializeDefault());int http=sockets&&con_http_start()==0;
        ConHttp h={.token=token,.log=log,.cancel=catalog_cancel,.user=pad};
        rc=http?con_catalog_fetch(&catalog,con_http_entitlement_page,&h):CN_CAT_NETWORK;
        sodium_memzero(token,CN_AUTH_VALUE);
        h.token=NULL;
        if(log){fprintf(log,"Owned library result %d candidates %zu\n",rc,catalog.count);fflush(log);}
        if(rc==CN_CAT_OK){
            int choice=catalog_list(pad,&catalog);
            if(choice>=0){
                const SessionOps ops={con_service_request,grant,con_cloud_probe_run,millis,queue_wait};
                printf("\x1b[2J\x1b[HRequesting cloud session... PLUS: cancel\n");consoleUpdate(NULL);
                rc=con_session_launch(&ops,&h,device,catalog.titles[choice].license,ticket);
                ready=rc==CN_ALLOC_READY;
                if(log){fprintf(log,"Standalone allocation result %d\n",rc);fflush(log);}
                if(!ready)result_screen(pad,rc==SESSION_BUSY?"Another session is active. It was left running.":
                    rc==NO_CENTER?"No reachable cloud data center.":rc==QUEUE_TIMEOUT?"Queue timed out after 15 minutes.":
                    rc==CN_CAT_CANCEL||rc==CN_AUTH_CANCEL?"Request cancelled.":
                    rc==CN_CAT_DENIED||rc==CN_AUTH_DENIED?"Cloud authorization denied.":"Cloud session unavailable. See log.");
            }
        }
        else result_screen(pad,rc==CN_CAT_DENIED?"Entitlement access denied. Sign in again.":rc==CN_CAT_CANCEL?"Library request cancelled.":rc==CN_CAT_LIMIT?"Library exceeded diagnostic safety limit.":"Library request failed. See log.");
        if(http)con_http_stop();
        if(sockets&&!ready)socketExit();
    }
    sodium_memzero(device,sizeof(device));
    sodium_memzero(token,CN_AUTH_VALUE);free(token);con_catalog_clear(&catalog);
    return ready;
}
int main(void){
    consoleInit(NULL);padConfigureInput(1,HidNpadStyleSet_NpadStandard);
    PadState pad;padInitializeDefault(&pad);
    mkdir("sdmc:/switch/con-nx2",0777);
    FILE *f=fopen("sdmc:/switch/con-nx2/client.log","w");
    ConTicket *t=calloc(1,sizeof(*t));ConNx2 *s=NULL;ConPlayer *p=NULL;
    int mode=choose(&pad);
    if(f){fprintf(f,"Con NX2 0.0.9; engine ABI %u; mode %d\n",con_engine_abi_version(),mode);fflush(f);}
    if(mode==3){
        int sockets=R_SUCCEEDED(socketInitializeDefault());
        consoleExit(NULL);
        int rc=sockets?phone_test(&pad):-1;
        if(sockets)socketExit();
        consoleInit(NULL);
        if(f){fprintf(f,"Phone LAN test result %d\n",rc);fclose(f);}
        free(t);
        result_screen(&pad,rc==1?"Phone reached Switch 2. LAN test only. No PSN login.":rc==0?"Phone test cancelled or expired.":"Cannot start phone test. Check Wi-Fi.");
        consoleExit(NULL);return 0;
    }
    if(mode==2&&!standalone(&pad,f,t)){
        if(f)fclose(f);
        free(t);consoleExit(NULL);return 0;
    }
    int socket_ok=mode==2||(mode>=0&&R_SUCCEEDED(socketInitializeDefault()));
    int paired=mode==2||(mode>=0&&t&&socket_ok&&pairing(t,&pad,mode,f)==0);
    const char *result=mode<0?"Cancelled.":!socket_ok?"Network initialization failed.":!paired?"Pairing cancelled or timed out.":"Session ended.";
    if(mode==1&&paired){
        result="PASS: encrypted offline handoff accepted. No PlayStation connection attempted.";
        if(f)fprintf(f,"Offline encrypted LAN pairing PASS; engine not started.\n");
    }
    int streaming=(mode==0||mode==2)&&paired;
    if(streaming){
        consoleExit(NULL);
        s=con_nx2_create();
        int rc=s?con_nx2_start(s,&t->config):CON_ERR_NOT_READY;
        if(f){fprintf(f,"Allocated session start result: %d\n",rc);fflush(f);}
        if(rc!=CON_OK)result="Engine could not start the allocated session.";
        /* Rust copies the configuration during start. Do not retain ticket. */
        con_ticket_clear(t);
        if(rc==CON_OK){p=con_player_create(s);if(!p)result="Native player initialization failed.";}
        if(p){
            uint64_t begin=millis(),report=begin;unsigned last=CNX2_IDLE;
            const uint64_t exit_buttons=HidNpadButton_L|HidNpadButton_R|HidNpadButton_Plus;
            while(appletMainLoop()){
                ConNx2Status st=con_nx2_status(s);
                if(last!=st.state){if(f){fprintf(f,"State %u reason %u stage %u\n",st.state,st.reason,st.stage);fflush(f);}last=st.state;}
                if(st.state==CNX2_FINISHED||st.state==CNX2_FAILED||st.state==CNX2_IDLE){result=st.state==CNX2_FAILED?"Stream failed. See log.":"Stream ended.";break;}
                if(st.state==CNX2_CONNECTING&&millis()-begin>120000){result="Connection timed out.";if(f)fprintf(f,"Connection timeout\n");break;}
                uint64_t now=millis();
                if(now-report>=5000){
                    ConPlayerStats stats=con_player_stats(p);
                    if(f){fprintf(f,"Elapsed %llu ms state %u pictures %u video dropped %u audio dropped %u audio %u errors v/a/i/r %u/%u/%u/%u\n",(unsigned long long)(now-begin),st.state,stats.pictures,st.video_dropped,st.audio_dropped,stats.audio_submitted,stats.video_errors,stats.audio_errors,stats.input_errors,stats.recovery_errors);fflush(f);}
                    report=now;
                }
                int step=con_player_step(p,&pad);
                if((padGetButtons(&pad)&exit_buttons)==exit_buttons){result="Stream stopped by user.";break;}
                if(step!=CON_OK){result="Player step failed.";if(f)fprintf(f,"Player step result: %d\n",step);break;}
                svcSleepThread(1000000);
            }
            ConPlayerStats st=con_player_stats(p);
            if(f)fprintf(f,"Pictures %u video errors %u audio errors %u audio sent %u input errors %u\n",st.pictures,st.video_errors,st.audio_errors,st.audio_submitted,st.input_errors);
        }
    }else if(!paired&&f)fprintf(f,"Pairing cancelled or unavailable.\n");
    con_nx2_stop(s);con_player_destroy(p);con_nx2_destroy(s);
    con_ticket_clear(t);free(t);if(socket_ok)socketExit();
    if(f){fprintf(f,"Exit\n");fclose(f);}
    if(streaming)consoleInit(NULL);
    if(mode>=0)result_screen(&pad,result);
    consoleExit(NULL);
    return 0;
}
