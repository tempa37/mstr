#ifndef _TCP_SERVER_H_
#define _TCP_SERVER_H_

#include <stdint.h>
#include "lwip/sockets.h"

#define TCP_SERVER_STACKSIZE    1000

#define TCP_KEEPALIVE_ENABLE    1
#define TCP_KEEPALIVE_IDLE      5
#define TCP_KEEPALIVE_INTERVAL  5
#define TCP_KEEPALIVE_COUNT     3

#define TCP_PORT        500

#define SOCK_ACCEPT     0
#define SOCK_READ       1
#define SOCK_WRITE      2
#define SOCK_CLOSE      3

#define TCP_BUFF_SIZE   512

int tcp_server_init(uint16_t port);
void tcp_server_routine(int listen_sock);
int tcp_server_create_socket(uint16_t port);
int tcp_server_accept_client(int listen_socket, struct timeval tv);
void tcp_server_close_socket(int socket);

#endif /* _TCP_SERVER_H_ */
