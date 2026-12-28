/* Pokemon RED - transporte de dos jugadores. C11 */
#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <conio.h>
typedef int socklen_t;
#else
#include <sys/socket.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <unistd.h>
#include <sys/random.h>
#include <time.h>
#define SOCKET int
#define INVALID_SOCKET -1
#endif
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
typedef struct sockaddr_in Addr;
#define SA(x) ((struct sockaddr*)&(x))
static uint64_t now(void){
#ifdef _WIN32
 return GetTickCount64();
#else
 struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1000ULL+t.tv_nsec/1000000;
#endif
}
static char name[21],other[21],endpoint[160]="analyzing-dolce.tun.ply.gg";
static int port=12191,host,state; // 0 espera, 1 presencia, 2 invitacion, 3 aceptada, 4 enlace
static uint64_t session,remote,seen,beat,pingAt;
static unsigned long up,down;
static Addr peer,local;
static SOCKET net,app;
static int same(Addr a,Addr b){return a.sin_port==b.sin_port && a.sin_addr.s_addr==b.sin_addr.s_addr;}
static Addr loop(int p){Addr a={0};a.sin_family=AF_INET;a.sin_port=htons(p);a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);return a;}
static SOCKET channel(int p){
 SOCKET s=socket(AF_INET,SOCK_DGRAM,0); Addr a=loop(p);
 if(s==INVALID_SOCKET)return INVALID_SOCKET;
#ifdef _WIN32
 int on=1;setsockopt(s,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,(char*)&on,sizeof on);
#endif
 if(bind(s,SA(a),sizeof a))return INVALID_SOCKET;
 return s;
}
#ifdef _WIN32
static PROCESS_INFORMATION proc;
static HANDLE job,writer;
static int listening(void){
 ULONG len=0;GetExtendedUdpTable(NULL,&len,FALSE,AF_INET,UDP_TABLE_OWNER_PID,0);
 PMIB_UDPTABLE_OWNER_PID t=malloc(len);int found=0;
 if(t&&!GetExtendedUdpTable(t,&len,FALSE,AF_INET,UDP_TABLE_OWNER_PID,0))
 for(DWORD i=0;i<t->dwNumEntries;i++)if(t->table[i].dwOwningPid==proc.dwProcessId&&ntohs((u_short)t->table[i].dwLocalPort)==24873)found=1;
 free(t);return found;
}
static void finish(void){
 if(proc.hProcess){DWORD n;WriteFile(writer,"q\r\n",3,&n,NULL);CloseHandle(writer);WaitForSingleObject(proc.hProcess,2000);}
 if(job)CloseHandle(job);
}
static int startRoom(void){
 SECURITY_ATTRIBUTES sa={sizeof(sa),NULL,TRUE};HANDLE reader;
 if(!CreatePipe(&reader,&writer,&sa,0)||!SetHandleInformation(writer,HANDLE_FLAG_INHERIT,0))return 0;
 job=CreateJobObjectW(NULL,NULL);
 JOBOBJECT_EXTENDED_LIMIT_INFORMATION lim={0};lim.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
 if(!job||!SetInformationJobObject(job,JobObjectExtendedLimitInformation,&lim,sizeof lim))return 0;
 STARTUPINFOW si={0};si.cb=sizeof si;si.dwFlags=STARTF_USESTDHANDLES;si.hStdInput=reader;
 si.hStdOutput=si.hStdError=CreateFileW(L"RED-room.log",GENERIC_WRITE,FILE_SHARE_READ,&sa,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
 wchar_t cmd[]=L"azahar-room.exe --room-name PokemonRED --preferred-app Pokemon --port 24873 --max_members 2";
 if(!CreateProcessW(L"engine\\azahar-room.exe",cmd,NULL,NULL,TRUE,CREATE_SUSPENDED|CREATE_NO_WINDOW,NULL,NULL,&si,&proc))return 0;
 CloseHandle(reader);CloseHandle(si.hStdOutput);
 if(!AssignProcessToJobObject(job,proc.hProcess)){TerminateProcess(proc.hProcess,1);return 0;}
 ResumeThread(proc.hThread);CloseHandle(proc.hThread);atexit(finish);
 for(int i=0;i<100;i++){if(WaitForSingleObject(proc.hProcess,100)!=WAIT_TIMEOUT)return 0;if(listening())return 1;}
 return 0;
}
static int key(void){return _kbhit()?_getch():0;}
#else
static int key(void){struct timeval t={0};fd_set r;FD_ZERO(&r);FD_SET(0,&r);return select(1,&r,NULL,NULL,&t)>0?getchar():0;}
#endif
static int valid(char *n){if(!*n||strlen(n)>20)return 0;for(;*n;n++)if(!isalnum((unsigned char)*n)&&!strchr("._-",*n))return 0;return 1;}
static void sendpkt(char type,const void*data,int n){
 char b[2048]="RED3";b[4]=type;memcpy(b+5,&session,8);memcpy(b+13,&remote,8);
 if(n)memcpy(b+21,data,n);
 sendto(net,b,21+n,0,SA(peer),sizeof peer);
}
static void reset(void){
 state=0;remote=0;seen=0;up=down=0;other[0]=0;if(!host)local=loop(0);
 puts("ESPERANDO | Sin enlace. Se requiere una nueva invitacion.");
}
static void pulse(void){
 if(host&&!state)return;
 char type=host?(state==4?'Y':state==2?'I':'W'):(state>=3?'A':'H');
 sendpkt(type,name,strlen(name));
}
static void packet(void){
 char b[2048];Addr from;socklen_t l=sizeof from;
 int n=recvfrom(net,b,sizeof b,0,SA(from),&l);
 if(n<21||memcmp(b,"RED3",4))return;
 uint64_t source,dest;memcpy(&source,b+5,8);memcpy(&dest,b+13,8);
 if(!source||(!host&&!same(from,peer))||(state&&(!same(from,peer)||source!=remote)))return;
 char type=b[4];n-=21;
 if(dest!=session&&!(host&&type=='H'&&!dest))return;
 if(type=='Q'&&state){reset();return;}
 if(type=='D'&&state==4&&n>0&&local.sin_port){
 if(sendto(app,b+21,n,0,SA(local),sizeof local)==n&&++down==1)puts("RX | Primer datagrama recibido del otro extremo.");return;}
 if(type=='P'&&host&&state&&n==8){sendpkt('R',b+21,8);return;}
 if(type=='R'&&!host&&state&&n==8&&!memcmp(b+21,&pingAt,8)){
 printf("PLAYIT | RTT %llu ms | enviados %lu recibidos %lu\n",(unsigned long long)(now()-pingAt),up,down);return;}
 if(n<1||n>20||memchr(b+21,0,n))return;
 b[n+21]=0;if(!valid(b+21)||(state&&strcmp(other,b+21)))return;
 if(host?!strchr("HA",type):!strchr("WIY",type))return;
 if(!type)return;
 if(!state){
 if(host?type!='H':type!='W')return;
 peer=from;remote=source;strcpy(other,b+21);state=1;
 printf("PRESENTE | %s | %s\n",other,host?"I = invitar, X = rechazar":"Esperando invitacion");
 }
 seen=now();
 if(host&&type=='A'&&state==2){state=4;beat=0;}
 else if(!host&&type=='I'&&state==1){state=2;printf("INVITACION de %s | A = aceptar, Q = salir\n",other);}
 else if(!host&&type=='Y'&&state==3){state=4;beat=0;}
 else return;
 if(state==4)puts("ENLACE ACTIVO | Azahar > Multijugador > Conexion directa > 127.0.0.1 puerto 24873 sin clave. Verifica los jugadores dentro de Azahar.");
}
int main(int argc,char**argv){
 setbuf(stdout,NULL);setbuf(stdin,NULL);
#ifdef _WIN32
 WSADATA ws;if(WSAStartup(MAKEWORD(2,2),&ws))return 1;
 wchar_t path[4096];if(!GetModuleFileNameW(NULL,path,4096))return 1;*wcsrchr(path,L'\\')=0;SetCurrentDirectoryW(path);
 if(rand_s((unsigned*)&session)||rand_s(((unsigned*)&session)+1))return 1;
#else
 if(getrandom(&session,8,0)!=8)return 1;
#endif
 puts("POKEMON RED 0.3 | Playit + Azahar | Q = cerrar");
 char mode[16];
 if(argc>=3){host=!strcmp(argv[1],"host");snprintf(name,sizeof name,"%.20s",argv[2]);}
 else {printf("1 Alojar   2 Conectar > ");if(!fgets(mode,sizeof mode,stdin)||!strchr("12",mode[0]))return 1;host=mode[0]=='1';
 printf("Tu alias (letras sin tildes, numeros, . - _) > ");if(!fgets(name,sizeof name,stdin))return 1;name[strcspn(name,"\r\n")]=0;}
 if(!valid(name)){puts("Alias invalido.");return 1;}
 FILE *f=fopen("playit.txt","r");if(f){if(fscanf(f,"%159s%d",endpoint,&port)!=2||port<1||port>65535){puts("Revisar playit.txt");return 1;}fclose(f);}
 if(!host){
 struct addrinfo h={0},*a;h.ai_family=AF_INET;h.ai_socktype=SOCK_DGRAM;
 if(getaddrinfo(endpoint,NULL,&h,&a)){puts("No se pudo resolver el destino de Playit.");return 2;}
 peer=*(Addr*)a->ai_addr;peer.sin_port=htons(port);freeaddrinfo(a);
 printf("Destino %s:%d. Si no responde, revisar agente, tunel y anfitrion.\n",endpoint,port);}
 net=channel(host?24872:0);app=channel(host?0:24873);local=loop(host?24873:0);
#ifdef TEST_ROOM
 if(host)local=loop(TEST_ROOM);
#endif
 if(net==INVALID_SOCKET||app==INVALID_SOCKET){puts("Puerto ocupado. Cerra el prototipo anterior o la sala local.");return 2;}
 if(host){
#ifdef _WIN32
 if(!startRoom()){printf("No inicio engine/azahar-room.exe. Revisa la carpeta, puerto 24873 y RED-room.log. Windows %lu\n",GetLastError());return 3;}
#endif
 puts("SALA | Playit debe apuntar a 127.0.0.1 UDP 24872. Azahar local: 127.0.0.1:24873. Esperando invitado.");}
 uint64_t report=now();
 for(;;){
#ifdef _WIN32
 if(host&&WaitForSingleObject(proc.hProcess,0)!=WAIT_TIMEOUT){puts("Sala finalizada.");break;}
#endif
 int c=tolower(key());
 if(c=='q'){if(state)sendpkt('Q',NULL,0);break;}
 if(host&&c=='x'&&state){sendpkt('Q',NULL,0);reset();}
 if(host&&c=='i'&&state==1){state=2;beat=0;printf("Invitando a %s...\n",other);}
 if(!host&&c=='a'&&state==2){state=3;beat=0;puts("Aceptando...");}
 uint64_t t=now();if(state&&t-seen>12000)reset();
 if(!beat||t-beat>=1000){pulse();beat=t;}
 if(t-report>=5000){report=t;
 if(!state)puts("Esperando respuesta del otro equipo...");
 else if(!host){pingAt=t;sendpkt('P',&t,8);}
 else printf("Sala | enviados %lu recibidos %lu\n",up,down);}
 fd_set r;FD_ZERO(&r);FD_SET(net,&r);if(state==4)FD_SET(app,&r);
 struct timeval tv={0,30000};
 if(select((int)(net>app?net:app)+1,&r,NULL,NULL,&tv)<=0)continue;
 if(FD_ISSET(net,&r))packet();
 if(state==4&&FD_ISSET(app,&r)){
 char d[2000];Addr src;socklen_t l=sizeof src;int n=recvfrom(app,d,sizeof d,0,SA(src),&l);
 if(n<=0||src.sin_addr.s_addr!=htonl(INADDR_LOOPBACK)||(host&&!same(src,local)))continue;
 if(!host)local=src;
 sendpkt('D',d,n);if(++up==1)puts("TX | Primer datagrama local enviado.");
 }
 }
 return 0;
}
