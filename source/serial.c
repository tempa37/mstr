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

AT_NONCACHEABLE_SECTION_INIT(edma_buff_t edma_buff[2]);
SemaphoreHandle_t lpuart_event[2];
xfer_t xfer[2];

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

void serial_routine(uint32_t port)
{
    modbus_data_t mb_data;
    uint32_t len;
    LPUART_Type *base;
    lpuart_edma_handle_t *handle;

    uint16_t data[5] = {0, 1, 2, 3, 4};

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

    RS485(port, INPUT);
    LPUART_ReceiveEDMA(base, handle, &xfer[port].rx);

    while (1)
    {
        if (xSemaphoreTake(lpuart_event[port], portMAX_DELAY) == pdTRUE)
        {
            modbus_rtu_read(&mb_data);
            len = modbus_rtu_response(&mb_data);

            if (len)
            {
                xfer[port].tx.data = edma_buff[port].tx;
                xfer[port].tx.dataSize = len;

                RS485(port, OUTPUT);
                LPUART_SendEDMA(base, handle, &xfer[port].tx);
            }
            data[0]++;
            data[1]++;
            data[2]++;
            data[3]++;
            data[4]++;
        }
    }
}
