/*
 * Copyright (c) 2022, Transmash-Tomsk, Ltd.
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

#include "tcp_server.h"
#include "modbus.h"
#include "read_write_lock.h"
#include "charger.h"
#include "fsl_gpio.h"

extern ReadWriteLock_t *charger_lock;

static uint8_t tcp_rx_buff[TCP_BUFF_SIZE];
static uint8_t tcp_tx_buff[TCP_BUFF_SIZE];

void tcp_server_callback(uint16_t reg, uint16_t val);

int tcp_server_create_socket(uint16_t port)
{
    struct sockaddr_storage dest_addr;
    int listen_sock, err, opt;

    struct sockaddr_in *dest_addr_ip4 = (struct sockaddr_in *)&dest_addr;
    dest_addr_ip4->sin_addr.s_addr = htonl(INADDR_ANY);
    dest_addr_ip4->sin_family = AF_INET;
    dest_addr_ip4->sin_port = htons(port);

    listen_sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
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

    err = listen(listen_sock, 0);
    if (err != 0)
    {
        close(listen_sock);
        return -1;
    }

    return listen_sock;
}

int tcp_server_init(uint16_t port)
{
    int sock;

    sock = tcp_server_create_socket(port);
    if (sock < 0)
        vTaskDelete(NULL);

    return sock;
}

int tcp_server_accept_client(int listen_socket, struct timeval tv)
{
    struct sockaddr_storage source_addr;
    socklen_t addr_len = sizeof(source_addr);
    int sock, keep_idle, keep_interval, keep_count, keep_alive;
    int option;

    keep_alive = TCP_KEEPALIVE_ENABLE;
    keep_idle = TCP_KEEPALIVE_IDLE;
    keep_interval = TCP_KEEPALIVE_INTERVAL;
    keep_count = TCP_KEEPALIVE_COUNT;

    sock = accept(listen_socket, (struct sockaddr *)&source_addr, &addr_len);
    if (sock < 0)
    {
        return -1;
    }

    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, (const char *)&tv, sizeof(struct timeval));

    option = 1;
    setsockopt(sock, IPPROTO_TCP, TCP_NODELAY, (const void *)&option, sizeof(option));

    setsockopt(sock, SOL_SOCKET, SO_KEEPALIVE, &keep_alive, sizeof(int));
    setsockopt(sock, IPPROTO_TCP, TCP_KEEPIDLE, &keep_idle, sizeof(int));
    setsockopt(sock, IPPROTO_TCP, TCP_KEEPINTVL, &keep_interval, sizeof(int));
    setsockopt(sock, IPPROTO_TCP, TCP_KEEPCNT, &keep_count, sizeof(int));

    return sock;
}

void tcp_server_close_socket(int socket)
{
    shutdown(socket, SHUT_WR);
    shutdown(socket, SHUT_RD);
    close(socket);
}

void tcp_server_routine(int listen_sock)
{
    struct timeval recv_tv;
    int sock_state, client_sock, nbr;
    modbus_data_t mb_data;
    uint32_t len;
    uint16_t data[10] = {0};
    charger_struct_t chg_temp;

    recv_tv.tv_sec = 30;
    recv_tv.tv_usec = 0;

    sock_state = SOCK_ACCEPT;

    mb_data.rx = tcp_rx_buff;
    mb_data.tx = tcp_tx_buff;
    mb_data.data = data;

    while (1)
    {
        switch (sock_state) {
        case SOCK_ACCEPT:
            client_sock = tcp_server_accept_client(listen_sock, recv_tv);
            if (client_sock < 0)
                continue;
            tcp_server_close_socket(listen_sock);
            sock_state = SOCK_READ;
            break;
        case SOCK_READ:
            nbr = read(client_sock, tcp_rx_buff, sizeof(tcp_rx_buff));
            if (nbr <= 0)
            {
                sock_state = SOCK_CLOSE;
                continue;
            }
            modbus_tcp_read(&mb_data);

            ReaderLock(charger_lock);
            chg_temp = charger;
            ReaderUnlock(charger_lock);

            data[0] = (uint16_t)(charger_calc_voltage(chg_temp.data.ina.voltage, chg_temp.data.cal));
            data[1] = (uint16_t)(charger_calc_current((int16_t)chg_temp.data.ina.current, chg_temp.data.cal));
            data[2] = chg_temp.info.level;
            data[3] = chg_temp.info.source;
            data[4] = chg_temp.info.mode;
            data[5] = (GPIO_PinRead(GPIO2, 30U) == 0) ? true : false;
            data[6] = (GPIO_PinRead(GPIO1, 0U) == 0) ? true : false;

            len = modbus_tcp_response(&mb_data, tcp_server_callback);
            if (len)
                sock_state = SOCK_WRITE;
            break;
        case SOCK_WRITE:
            nbr = write(client_sock, tcp_tx_buff, len);
            if (nbr < 0)
            {
                sock_state = SOCK_CLOSE;
                continue;
            }
            sock_state = SOCK_READ;
            break;
        case SOCK_CLOSE:
            tcp_server_close_socket(client_sock);
            listen_sock = tcp_server_init(TCP_PORT);
            sock_state = SOCK_ACCEPT;
            break;
        }
    }
}

void tcp_server_callback(uint16_t reg, uint16_t val)
{
    switch (reg) {
    case 6:
        if (val)
            GPIO_PinWrite(GPIO1, 0U, 0);
        else
            GPIO_PinWrite(GPIO1, 0U, 1);
        break;
    }
}
