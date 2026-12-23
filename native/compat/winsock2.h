/* Winsock sul minimo che serve al motore: i tipi e i nomi. Il giocatore
 * singolo usa il driver locale; WSAStartup risponde che la rete non c'è e il
 * driver TCP si disattiva da sé (platform/win32/win32_nolf.cpp). */
#pragma once
#include <windows.h>
/* Tipi con il layout di Winsock, indipendenti da quelli della Vita. */
struct in_addr { union { struct { unsigned char s_b1, s_b2, s_b3, s_b4; } S_un_b; struct { unsigned short s_w1, s_w2; } S_un_w; unsigned long S_addr; } S_un; };
#define s_addr S_un.S_addr
struct sockaddr { unsigned short sa_family; char sa_data[14]; };
struct sockaddr_in { short sin_family; unsigned short sin_port; struct in_addr sin_addr; char sin_zero[8]; };
struct hostent { char *h_name; char **h_aliases; short h_addrtype; short h_length; char **h_addr_list; };
#define h_addr h_addr_list[0]
#define AF_INET 2
#define PF_INET 2
#define SOCK_STREAM 1
#define SOCK_DGRAM 2
#define SOL_SOCKET 0xffff
#define SO_BROADCAST 0x20
#define SO_REUSEADDR 4
#define SO_SNDBUF 0x1001
#define SO_RCVBUF 0x1002
#define IPPROTO_UDP 17
#define IPPROTO_IP 0
#define INADDR_ANY 0ul
#define INADDR_BROADCAST 0xfffffffful
#define INADDR_NONE 0xfffffffful
typedef unsigned int SOCKET;
#define INVALID_SOCKET ((SOCKET)~0)
#define SOCKET_ERROR (-1)
typedef struct WSAData { WORD wVersion, wHighVersion; char szDescription[257], szSystemStatus[129]; unsigned short iMaxSockets, iMaxUdpDg; char *lpVendorInfo; } WSADATA, *LPWSADATA;
#define FIONBIO 0x8004667e
#ifdef __cplusplus
extern "C" {
#endif
int WSAStartup(WORD version, LPWSADATA data);
int WSACleanup(void);
int WSAGetLastError(void);
int closesocket(SOCKET s);
int ioctlsocket(SOCKET s, long cmd, unsigned long *arg);
int nolf_send(SOCKET s, const char *b, int len, int flags);
int nolf_recv(SOCKET s, char *b, int len, int flags);
int nolf_connect(SOCKET s, const struct sockaddr *a, int len);
SOCKET nolf_socket(int af, int type, int proto);
int nolf_bind(SOCKET s, const struct sockaddr *a, int len);
int nolf_getsockname(SOCKET s, struct sockaddr *a, int *len);
int nolf_setsockopt(SOCKET s, int level, int name, const char *v, int len);
int nolf_sendto(SOCKET s, const char *b, int len, int flags, const struct sockaddr *a, int alen);
int nolf_recvfrom(SOCKET s, char *b, int len, int flags, struct sockaddr *a, int *alen);
struct hostent *nolf_gethostbyname(const char *n);
int nolf_gethostname(char *n, int len);
unsigned long nolf_inet_addr(const char *s);
char *nolf_inet_ntoa(struct in_addr a);
#define send nolf_send
#define recv nolf_recv
#define connect nolf_connect
#define socket nolf_socket
#define bind nolf_bind
#define getsockname nolf_getsockname
#define setsockopt nolf_setsockopt
#define sendto nolf_sendto
#define recvfrom nolf_recvfrom
#define gethostbyname nolf_gethostbyname
#define gethostname nolf_gethostname
#define inet_addr nolf_inet_addr
#define inet_ntoa nolf_inet_ntoa
#undef htons
#undef ntohs
#undef htonl
#undef ntohl
#define htons(x) __builtin_bswap16(x)
#define ntohs(x) __builtin_bswap16(x)
#define htonl(x) __builtin_bswap32(x)
#define ntohl(x) __builtin_bswap32(x)
#ifdef __cplusplus
}
#endif
#define WSABASEERR 10000
#define WSAEINTR 10004
#define WSAEBADF 10009
#define WSAEACCES 10013
#define WSAEFAULT 10014
#define WSAEINVAL 10022
#define WSAEMFILE 10024
#define WSAEWOULDBLOCK 10035
#define WSAEINPROGRESS 10036
#define WSAEALREADY 10037
#define WSAENOTSOCK 10038
#define WSAEDESTADDRREQ 10039
#define WSAEMSGSIZE 10040
#define WSAEPROTOTYPE 10041
#define WSAENOPROTOOPT 10042
#define WSAEPROTONOSUPPORT 10043
#define WSAESOCKTNOSUPPORT 10044
#define WSAEOPNOTSUPP 10045
#define WSAEPFNOSUPPORT 10046
#define WSAEAFNOSUPPORT 10047
#define WSAEADDRINUSE 10048
#define WSAEADDRNOTAVAIL 10049
#define WSAENETDOWN 10050
#define WSAENETUNREACH 10051
#define WSAENETRESET 10052
#define WSAECONNABORTED 10053
#define WSAECONNRESET 10054
#define WSAENOBUFS 10055
#define WSAEISCONN 10056
#define WSAENOTCONN 10057
#define WSAESHUTDOWN 10058
#define WSAETOOMANYREFS 10059
#define WSAETIMEDOUT 10060
#define WSAECONNREFUSED 10061
#define WSAELOOP 10062
#define WSAENAMETOOLONG 10063
#define WSAEHOSTDOWN 10064
#define WSAEHOSTUNREACH 10065
#define WSAENOTEMPTY 10066
#define WSAEPROCLIM 10067
#define WSAEUSERS 10068
#define WSAEDQUOT 10069
#define WSAESTALE 10070
#define WSAEREMOTE 10071
#define WSASYSNOTREADY 10091
#define WSAVERNOTSUPPORTED 10092
#define WSANOTINITIALISED 10093
#define WSAEDISCON 10101
#define WSAHOST_NOT_FOUND 11001
#define WSATRY_AGAIN 11002
#define WSANO_RECOVERY 11003
#define WSANO_DATA 11004
