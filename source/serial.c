/*
 * Copyright (c) 2022, Transmash-Tomsk, Ltd.
 * All rights reserved.
 *
 *
 * Author: Ildar Valetov
 */
#include "peripherals.h"
#include "fsl_debug_console.h"
#include "FreeRTOS.h"
#include "portable.h"
#include "semphr.h"
#include "serial.h"
#include "modbus.h"
#include "settings.h"
#include "tcp_server.h"
#include "read_write_lock.h"
#include "charger.h"
#include "fsl_gpio.h"
#include "oled_display.h"

#define SERIAL_REG_NUM      37

extern ReadWriteLock_t *charger_lock;

AT_NONCACHEABLE_SECTION_INIT(edma_buff_t edma_buff[2]);
SemaphoreHandle_t lpuart_event[2];
xfer_t xfer[2];

void serial_callback(uint16_t reg, uint16_t val);

static inline void serial_edma_read(LPUART_Type *base, lpuart_edma_handle_t *handle, uint32_t port)
{
    RS485(port, INPUT);
    LPUART_TransferAbortReceiveEDMA(base, handle);
    LPUART_ReceiveEDMA(base, handle, &xfer[port].rx);
}

static inline void lpuart_irq_handler(LPUART_Type *base, lpuart_edma_handle_t *handle, uint32_t port)
{
    uint32_t rx_count;
    volatile uint32_t status = LPUART_GetStatusFlags(base);

    if (kLPUART_IdleLineFlag & status)
    {
        LPUART_ClearStatusFlags(base, kLPUART_IdleLineFlag);

        if (kStatus_NoTransferInProgress ==
                LPUART_TransferGetReceiveCountEDMA(base, handle, &rx_count))
        {
            rx_count = 0;
        }
        if (rx_count > 0)
        {
            BaseType_t reschedule = pdFALSE;
            (void)xSemaphoreGiveFromISR(lpuart_event[port], &reschedule);
            portYIELD_FROM_ISR(reschedule);
        }

        serial_edma_read(base, handle, port);
    }
    else if (kLPUART_RxOverrunFlag & status)
    {
        LPUART_ClearStatusFlags(base, kLPUART_RxOverrunFlag);
    }
    else if (kLPUART_NoiseErrorFlag & status)
    {
        LPUART_ClearStatusFlags(base, kLPUART_NoiseErrorFlag);
    }
    else if (kLPUART_FramingErrorFlag & status)
    {
        LPUART_ClearStatusFlags(base, kLPUART_FramingErrorFlag);
    }
    else if (kLPUART_ParityErrorFlag & status)
    {
        LPUART_ClearStatusFlags(base, kLPUART_ParityErrorFlag);
    }

    LPUART_TransferEdmaHandleIRQ(base, handle);
}

void LPUART1_IRQHandler(void)
{
    lpuart_irq_handler(LPUART1, &LPUART1_LPUART_eDMA_Handle, RS1);
    SDK_ISR_EXIT_BARRIER;
}

void LPUART2_IRQHandler(void)
{
    lpuart_irq_handler(LPUART2, &LPUART2_LPUART_eDMA_Handle, RS2);
    SDK_ISR_EXIT_BARRIER;
}

static inline void lpuart_user_callback(LPUART_Type *base, lpuart_edma_handle_t *handle, status_t status, uint32_t port)
{
    if (kStatus_LPUART_TxIdle == status)
    {
        serial_edma_read(base, handle, port);
    }

    if (kStatus_LPUART_RxIdle == status)
    {
        serial_edma_read(base, handle, port);
    }
}

void LPUART1_UserCallback(LPUART_Type *base, lpuart_edma_handle_t *handle, status_t status, void *userData)
{
    userData = userData;
    lpuart_user_callback(base, handle, status, RS1);
}

void LPUART2_UserCallback(LPUART_Type *base, lpuart_edma_handle_t *handle, status_t status, void *userData)
{
    userData = userData;
    lpuart_user_callback(base, handle, status, RS2);
}

static void serial_set_config(uint32_t port)
{
    lpuart_config_t *conf = NULL;

    if (port == RS1)
        conf = &LPUART1_config;
    else if (port == RS2)
        conf = &LPUART2_config;

    conf->baudRate_Bps = settings.serial[port].baudrate;

    if (settings.serial[port].databits == 7)
        conf->dataBitsCount = kLPUART_SevenDataBits;

    if (settings.serial[port].stopbits == 2)
        conf->stopBitCount = kLPUART_TwoStopBit;

    if (settings.serial[port].parity == PARITY_ODD)
        conf->parityMode = kLPUART_ParityOdd;
    else if (settings.serial[port].parity == PARITY_EVEN)
        conf->parityMode = kLPUART_ParityEven;

    if (port == RS1)
        LPUART1_init();
    else if (port == RS2)
        LPUART2_init();
}

void serial_init(uint32_t port)
{
    LPUART_Type *base;
    IRQn_Type interrupt;

    switch (port) {
    case RS1:
        base = LPUART1;
        interrupt = LPUART1_IRQn;
        break;
    case RS2:
        base = LPUART2;
        interrupt = LPUART2_IRQn;
        break;
    }

    serial_set_config(port);

    LPUART_EnableInterrupts(base, kLPUART_IdleLineInterruptEnable |
                                  kLPUART_RxOverrunInterruptEnable |
                                  kLPUART_NoiseErrorInterruptEnable |
                                  kLPUART_FramingErrorInterruptEnable |
                                  kLPUART_ParityErrorInterruptEnable);
    EnableIRQ(interrupt);

    xfer[port].tx.data = edma_buff[port].tx;
    xfer[port].tx.dataSize = LPUART_TRANSFER_SIZE;

    xfer[port].rx.data = edma_buff[port].rx;
    xfer[port].rx.dataSize = LPUART_TRANSFER_SIZE;

    lpuart_event[port] = xSemaphoreCreateBinary();
}

static void serial_mode_slave_routine(uint32_t port)
{
    modbus_data_t mb_data;
    uint32_t len;
    LPUART_Type *base;
    lpuart_edma_handle_t *handle;
    uint16_t data[10] = {0};
    charger_struct_t chg_temp;

    mb_data.rx = edma_buff[port].rx;
    mb_data.tx = edma_buff[port].tx;
    mb_data.data = data;

    switch (port) {
    case RS1:
        base = LPUART1;
        handle = &LPUART1_LPUART_eDMA_Handle;
        break;
    case RS2:
        base = LPUART2;
        handle = &LPUART2_LPUART_eDMA_Handle;
        break;
    }

    modbus_set_slave_id(port, (uint8_t)settings.gateway[port].id);

    RS485(port, INPUT);
    LPUART_ReceiveEDMA(base, handle, &xfer[port].rx);

    while (1)
    {
        if (xSemaphoreTake(lpuart_event[port], portMAX_DELAY) == pdTRUE)
        {
            modbus_rtu_read(port, &mb_data);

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

            len = modbus_rtu_response(&mb_data, serial_callback);
            if (len)
            {
                xfer[port].tx.data = edma_buff[port].tx;
                xfer[port].tx.dataSize = len;

                RS485(port, OUTPUT);
                LPUART_SendEDMA(base, handle, &xfer[port].tx);
            }
        }
    }
}

static void serial_mode_master_routine(uint32_t port)
{
    modbus_data_t mb_data;
    LPUART_Type *base;
    lpuart_edma_handle_t *handle;
    uint32_t response, len;
    uint16_t data[64];
    bool bq_enable = false, ina_enable = false;
    uint16_t calibr_val[12];
    uint16_t calibr_addr[12] = {25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36};
    int bq_idx = 0;
    int ina_idx = 4;
    bool ship_mode = false;
    bool upd_enable = false;

    mb_data.rx = edma_buff[port].rx;
    mb_data.tx = edma_buff[port].tx;
    mb_data.data = data;

    response = pdMS_TO_TICKS(settings.gateway[port].response);

    switch (port) {
    case RS1:
        base = LPUART1;
        handle = &LPUART1_LPUART_eDMA_Handle;
        break;
    case RS2:
        base = LPUART2;
        handle = &LPUART2_LPUART_eDMA_Handle;
        break;
    }

    while (1)
    {
        ReaderLock(charger_lock);
        bq_enable = charger.bq_calibr_active;
        ina_enable = charger.ina_calibr_active;
        memcpy(calibr_val, charger.calibr_val, 12 * sizeof(uint16_t));
        upd_enable = charger.update_active;
        ReaderUnlock(charger_lock);

        if (bq_enable)
            len = modbus_rtu_master_output(0x01, calibr_addr[bq_idx],
                                           calibr_val[bq_idx], &mb_data);
        else if (ina_enable)
            len = modbus_rtu_master_output(0x01, calibr_addr[ina_idx],
                                           calibr_val[ina_idx], &mb_data);
        else if (upd_enable)
            len = modbus_rtu_master_output(0x01, 0, 0x1234, &mb_data);
        else
            len = modbus_rtu_master_request(0x01, 0, SERIAL_REG_NUM, &mb_data);

        xfer[port].tx.data = edma_buff[port].tx;
        xfer[port].tx.dataSize = len;

        RS485(port, OUTPUT);
        LPUART_SendEDMA(base, handle, &xfer[port].tx);

        if (xSemaphoreTake(lpuart_event[port], response) == pdTRUE)
        {
            if (modbus_rtu_master_response(&mb_data) == 0)
            {
                if (bq_enable)
                {
                    if (bq_idx++ == 3)
                    {
                        bq_idx = 0;
                        WriterLock(charger_lock);
                        charger.bq_calibr_active = false;
                        WriterUnlock(charger_lock);
                    }
                    DELAY_MS(10);
                    continue;
                }

                if (ina_enable)
                {
                    if (ina_idx++ == 11)
                    {
                        ina_idx = 4;
                        WriterLock(charger_lock);
                        charger.ina_calibr_active = false;
                        WriterUnlock(charger_lock);
                    }
                    DELAY_MS(10);
                    continue;
                }

                if (upd_enable)
                {
                    oled_display_update();
                    vTaskDelete(NULL);
                }

                WriterLock(charger_lock);
                memcpy(&charger.data, data, sizeof(uint16_t) * SERIAL_REG_NUM);
                charger.stat.error = false;
                if (charger.data.bq.ship_mode && !ship_mode)
                {
                    ship_mode = true;
                    oled_display_shutdown();
                }
                WriterUnlock(charger_lock);
            }
            DELAY_MS(500);
        }
        else
        {
            WriterLock(charger_lock);
            charger.stat.error = true;
            charger.data.error = 0x03;
            WriterUnlock(charger_lock);
        }
        charger_routine();
    }
}

static void serial_mode_gateway_routine(uint32_t port)
{
    uint8_t tcp_rx_buff[TCP_BUFF_SIZE];
    uint8_t tcp_tx_buff[TCP_BUFF_SIZE];
    struct timeval recv_tv;
    int sock_state, client_sock;
    int listen_sock, nbr;
    modbus_data_t rtu_data, tcp_data;
    uint32_t len, response;
    LPUART_Type *base;
    lpuart_edma_handle_t *handle;

    recv_tv.tv_sec = settings.gateway[port].timeout;
    recv_tv.tv_usec = 0;

    response = pdMS_TO_TICKS(settings.gateway[port].response);
    sock_state = SOCK_ACCEPT;

    tcp_data.rx = tcp_rx_buff;
    tcp_data.tx = tcp_tx_buff;

    rtu_data.rx = edma_buff[port].rx;
    rtu_data.tx = edma_buff[port].tx;

    switch (port) {
    case RS1:
        base = LPUART1;
        handle = &LPUART1_LPUART_eDMA_Handle;
        break;
    case RS2:
        base = LPUART2;
        handle = &LPUART2_LPUART_eDMA_Handle;
        break;
    }

    listen_sock = tcp_server_init(settings.gateway[port].port);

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
            len = nbr;
            switch (settings.gateway[port].mode) {
            case MODE_MODBUS_TCP_RTU:
                modbus_tcp_rtu(&tcp_data, &rtu_data, &len);
                break;
            case MODE_MODBUS_RTU_TCP:
                memcpy(rtu_data.tx, tcp_data.rx, len);
                break;
            }
            xfer[port].tx.data = edma_buff[port].tx;
            xfer[port].tx.dataSize = len;
            RS485(port, OUTPUT);
            LPUART_SendEDMA(base, handle, &xfer[port].tx);
            sock_state = SOCK_WRITE;
            break;
        case SOCK_WRITE:
            if (xSemaphoreTake(lpuart_event[port], response) == pdTRUE)
            {
                if (modbus_crc_check(&rtu_data, &len) == false)
                    modbus_crc_error(&rtu_data, &len);
            }
            else
            {
                modbus_slave_timeout(&rtu_data, &len);
            }
            switch (settings.gateway[port].mode) {
            case MODE_MODBUS_TCP_RTU:
                modbus_rtu_tcp(&tcp_data, &rtu_data, &len);
                break;
            case MODE_MODBUS_RTU_TCP:
                memcpy(tcp_data.tx, rtu_data.rx, len);
                break;
            }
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
            listen_sock = tcp_server_init(settings.gateway[port].port);
            sock_state = SOCK_ACCEPT;
            break;
        }
    }
}

void serial_routine(uint32_t port)
{
    switch (settings.gateway[port].mode) {
    case MODE_MODBUS_RTU:
        serial_mode_slave_routine(port);
        break;
    case MODE_MODBUS_TCP_RTU:
    case MODE_MODBUS_RTU_TCP:
        serial_mode_gateway_routine(port);
        break;
    case MODE_MODBUS_RTU_MASTER:
        serial_mode_master_routine(port);
        break;
    }
}

void serial_callback(uint16_t reg, uint16_t val)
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

void serial_stm32_write(const uint8_t *pData, size_t Size)
{
    LPUART_Type *base = LPUART2;
    lpuart_edma_handle_t *handle = &LPUART2_LPUART_eDMA_Handle;

    memcpy(edma_buff[RS2].tx, pData, Size);

    xfer[RS2].tx.data = edma_buff[RS2].tx;
    xfer[RS2].tx.dataSize = Size;

    LPUART_SendEDMA(base, handle, &xfer[RS2].tx);
}

void serial_stm32_read(uint8_t *pData, size_t Size)
{
    if (xSemaphoreTake(lpuart_event[RS2], portMAX_DELAY) == pdTRUE)
    {
        memcpy(pData, edma_buff[RS2].rx, Size);
    }
}
