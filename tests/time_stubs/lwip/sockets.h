#pragma once
#include <stddef.h>
#include <stdint.h>
#define AF_INET 2
#define SOCK_DGRAM 2
#define IPPROTO_UDP 17
struct in_addr {uint32_t s_addr;};
struct sockaddr {uint16_t sa_family;char data[14];};
struct sockaddr_in {uint16_t sin_family,sin_port;struct in_addr sin_addr;char pad[8];};
int lwip_socket(int,int,int);
int lwip_fcntl(int,int,int);
int lwip_bind(int,const struct sockaddr *,unsigned);
int lwip_connect(int,const struct sockaddr *,unsigned);
int lwip_send(int,const void *,size_t,int);
int lwip_recv(int,void *,size_t,int);
int lwip_close(int);
