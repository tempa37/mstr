#ifndef _UDP_SERVER_H_
#define _UDP_SERVER_H_

#include <stdint.h>
#include "lwip/sockets.h"

#define UDP_SERVER_STACKSIZE    1000

#define UDP_PORT        500

#define SOCK_READ       1
#define SOCK_WRITE      2
#define SOCK_CLOSE      3

#define UDP_BUFF_SIZE   512

int udp_server_init(uint16_t port);
void udp_server_routine(int listen_sock);
int udp_server_create_socket(uint16_t port);

#endif /* _UDP_SERVER_H_ */
