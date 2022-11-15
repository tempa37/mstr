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

#define LPUART_TRANSFER_SIZE    512

lpuart_transfer_t send_xfer;
lpuart_transfer_t recv_xfer;

AT_NONCACHEABLE_SECTION_INIT(uint8_t tx_edma_buff[LPUART_TRANSFER_SIZE]) = {0};
AT_NONCACHEABLE_SECTION_INIT(uint8_t rx_edma_buff[LPUART_TRANSFER_SIZE]) = {0};

SemaphoreHandle_t lpuart_event = NULL;
uint32_t rx_bytes;

static inline void serial_edma_read(void)
{
    RS485(INPUT);
    LPUART_TransferAbortReceiveEDMA(LPUART2, &LPUART2_LPUART_eDMA_Handle);
    LPUART_ReceiveEDMA(LPUART2, &LPUART2_LPUART_eDMA_Handle, &recv_xfer);
}

void LPUART2_IRQHandler(void)
{
    uint32_t rx_count;
    volatile uint32_t status = LPUART_GetStatusFlags(LPUART2);

    if (kLPUART_IdleLineFlag & status)
    {
        LPUART_ClearStatusFlags(LPUART2, kLPUART_IdleLineFlag);

        if (kStatus_NoTransferInProgress ==
                LPUART_TransferGetReceiveCountEDMA(LPUART2, &LPUART2_LPUART_eDMA_Handle, &rx_count))
        {
            rx_count = 0;
        }
        if (rx_count > 0)
        {
            rx_bytes = rx_count;
            BaseType_t reschedule = pdFALSE;
            (void)xSemaphoreGiveFromISR(lpuart_event, &reschedule);
            portYIELD_FROM_ISR(reschedule);
        }

        serial_edma_read();
    }
    else if (kLPUART_RxOverrunFlag & status)
    {
        LPUART_ClearStatusFlags(LPUART2, kLPUART_RxOverrunFlag);
    }
    else if (kLPUART_NoiseErrorFlag & status)
    {
        LPUART_ClearStatusFlags(LPUART2, kLPUART_NoiseErrorFlag);
    }
    else if (kLPUART_FramingErrorFlag & status)
    {
        LPUART_ClearStatusFlags(LPUART2, kLPUART_FramingErrorFlag);
    }
    else if (kLPUART_ParityErrorFlag & status)
    {
        LPUART_ClearStatusFlags(LPUART2, kLPUART_ParityErrorFlag);
    }

    LPUART_TransferEdmaHandleIRQ(LPUART2, &LPUART2_LPUART_eDMA_Handle);
    SDK_ISR_EXIT_BARRIER;
}

void LPUART2_UserCallback(LPUART_Type *base, lpuart_edma_handle_t *handle, status_t status, void *userData)
{
    userData = userData;

    if (kStatus_LPUART_TxIdle == status)
    {
        serial_edma_read();
    }

    if (kStatus_LPUART_RxIdle == status)
    {
        serial_edma_read();
    }
}

void serial_init(void)
{
    LPUART_EnableInterrupts(LPUART2, kLPUART_IdleLineInterruptEnable |
                                    kLPUART_RxOverrunInterruptEnable |
                                    kLPUART_NoiseErrorInterruptEnable |
                                    kLPUART_FramingErrorInterruptEnable |
                                    kLPUART_ParityErrorInterruptEnable);
    EnableIRQ(LPUART2_IRQn);

    send_xfer.data = tx_edma_buff;
    send_xfer.dataSize = LPUART_TRANSFER_SIZE;

    recv_xfer.data = rx_edma_buff;
    recv_xfer.dataSize = LPUART_TRANSFER_SIZE;

    lpuart_event = xSemaphoreCreateBinary();
}

void serial_routine(void)
{
    modbus_data_t mb_data;
    uint32_t len;

    static uint16_t data[5] = {0, 1, 2, 3, 4};

    mb_data.rx = rx_edma_buff;
    mb_data.tx = tx_edma_buff;
    mb_data.data = data;

    RS485(INPUT);
    LPUART_ReceiveEDMA(LPUART2, &LPUART2_LPUART_eDMA_Handle, &recv_xfer);

    while (1)
    {
        if (xSemaphoreTake(lpuart_event, portMAX_DELAY) == pdTRUE)
        {
            modbus_rtu_read(&mb_data);
            len = modbus_rtu_response(&mb_data);

            if (len)
            {
                send_xfer.data = tx_edma_buff;
                send_xfer.dataSize = len;

                RS485(OUTPUT);
                LPUART_SendEDMA(LPUART2, &LPUART2_LPUART_eDMA_Handle, &send_xfer);
            }
            data[0]++;
            data[1]++;
            data[2]++;
            data[3]++;
            data[4]++;
        }
    }
}
