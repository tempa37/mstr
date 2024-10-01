/*
 * Copyright (c) 2024, Transmash-Tomsk, Ltd.
 * All rights reserved.
 *
 *
 * Author: Ildar Valetov
 */
#include "FreeRTOS.h"
#include "task.h"
#include "lwip/err.h"
#include "lwip/sys.h"
#include "lwip/netdb.h"

#include "udp_server.h"
#include "modbus.h"
#include "read_write_lock.h"
#include "charger.h"
#include "fsl_gpio.h"

extern ReadWriteLock_t *charger_lock;

static uint8_t udp_rx_buff[UDP_BUFF_SIZE];
static uint8_t udp_tx_buff[UDP_BUFF_SIZE];

void udp_server_callback(uint16_t reg, uint16_t val);

int udp_server_create_socket(uint16_t port)
{
    struct sockaddr_storage dest_addr;
    int listen_sock, err, opt;

    struct sockaddr_in *dest_addr_ip4 = (struct sockaddr_in *)&dest_addr;
    dest_addr_ip4->sin_addr.s_addr = htonl(INADDR_ANY);
    dest_addr_ip4->sin_family = AF_INET;
    dest_addr_ip4->sin_port = htons(port);

    listen_sock = socket(AF_INET, SOCK_DGRAM, 0);
    if (listen_sock < 0)
        return -1;

    opt = 1;
    setsockopt(listen_sock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    err = bind(listen_sock, (struct sockaddr *)&dest_addr, sizeof(dest_addr));
    if (err != 0)
    {
        close(listen_sock);
        return -1;
    }

    return listen_sock;
}

int udp_server_init(uint16_t port)
{
    int sock;

    sock = udp_server_create_socket(port);
    if (sock < 0)
        vTaskDelete(NULL);

    return sock;
}

void udp_server_routine(int listen_sock)
{
    int sock_state, nbr;
    modbus_data_t mb_data;
    uint32_t len;
    uint16_t data[10] = {0};

    sock_state = SOCK_READ;

    mb_data.rx = udp_rx_buff;
    mb_data.tx = udp_tx_buff;
    mb_data.data = data;

    socklen_t client_addr_len;
    struct sockaddr_in client_addr;

    client_addr_len = sizeof(client_addr);

    while (1)
    {
        switch (sock_state) {
        case SOCK_READ:
            nbr = recvfrom(listen_sock, udp_rx_buff, sizeof(udp_rx_buff), 0,
                            (struct sockaddr *)&client_addr, &client_addr_len);
            if (nbr < 0)
            {
                sock_state = SOCK_CLOSE;
                continue;
            }
            modbus_tcp_read(&mb_data);

            modbus_get_registers(data);

            len = modbus_tcp_response(&mb_data, udp_server_callback);
            if (len)
                sock_state = SOCK_WRITE;
            break;
        case SOCK_WRITE:
            nbr = sendto(listen_sock, udp_tx_buff, len, 0,
                        (struct sockaddr *)&client_addr, client_addr_len);
            if (nbr < 0)
            {
                sock_state = SOCK_CLOSE;
                continue;
            }
            sock_state = SOCK_READ;
            break;
        case SOCK_CLOSE:
            close(listen_sock);
            listen_sock = udp_server_init(UDP_PORT);
            sock_state = SOCK_READ;
            break;
        }
    }
}

void udp_server_callback(uint16_t reg, uint16_t val)
{
    modbus_set_register(reg, val);
}
