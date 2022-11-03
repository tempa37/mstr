/*
 * Copyright (c) 2022, Transmash-Tomsk, Ltd.
 * All rights reserved.
 *
 *
 * Author: Ildar Valetov
 */

#include "fsl_debug_console.h"
#include "FreeRTOS.h"
#include "portable.h"
#include "semphr.h"

#include "peripherals.h"
#include "oled_display.h"
#include "ImageData.h"

#define TRANSFER_SIZE   (OLED_WIDTH * OLED_HEIGHT * 2)

AT_NONCACHEABLE_SECTION_INIT(uint8_t masterTxData[TRANSFER_SIZE]) = {0};
SemaphoreHandle_t lpspi_event;

/*!
 * @brief LPSPI1 Transfer Callback
 */
void LPSPI1_MasterUserCallback(LPSPI_Type *base, lpspi_master_edma_handle_t *handle, status_t status, void *userData)
{
    BaseType_t reschedule;
    (void)xSemaphoreGiveFromISR(lpspi_event, &reschedule);
    portYIELD_FROM_ISR(reschedule);
}

/*!
 * @brief spi_write() function writes data_size bytes to LPSPI1
 */
static int spi_write(uint8_t *data, size_t data_size)
{
    lpspi_transfer_t masterXfer;

    assert(data != NULL);

    if (data_size == 0)
        return kStatus_InvalidArgument;

    /* Start master transfer */
    masterXfer.txData = data;
    masterXfer.rxData = NULL;
    masterXfer.dataSize = data_size;
    masterXfer.configFlags = kLPSPI_MasterPcs0 | kLPSPI_MasterByteSwap | kLPSPI_MasterPcsContinuous;

    LPSPI_MasterTransferEDMA(LPSPI1_PERIPHERAL, &LPSPI1_handle, &masterXfer);

    /* Wait until transfer completed */
    if (xSemaphoreTake(lpspi_event, portMAX_DELAY) != pdTRUE)
    {
        return kStatus_Fail;
    }

    return kStatus_Success;
}

static int oled_display_write(oled_write_t *write)
{
    assert(write != NULL);

    switch (write->reg) {
    case REG_CMD:
        OLED_DATA(RESET);
        spi_write(write->data, write->data_size);
        break;
    case REG_DATA:
        OLED_DATA(SET);
        spi_write(write->data, write->data_size);
        break;
    default:
        return kStatus_InvalidArgument;
    }

    return kStatus_Success;
}

static void oled_display_config(void)
{
    uint8_t *data = masterTxData;
    oled_write_t write;

    write.data = masterTxData;
    // command lock
    data[0] = 0xFD;
    write.reg = REG_CMD;
    write.data_size = 1;
    oled_display_write(&write);

    data[0] = 0x12;
    write.reg = REG_DATA;
    oled_display_write(&write);
    // command lock
    data[0] = 0xFD;
    write.reg = REG_CMD;
    oled_display_write(&write);

    data[0] = 0xB1;
    write.reg = REG_DATA;
    oled_display_write(&write);

    data[0] = 0xAE;     // display off
    data[1] = 0xA4;     // Normal Display mode
    data[2] = 0x15;     // set column address
    write.reg = REG_CMD;
    write.data_size = 3;
    oled_display_write(&write);

    data[0] = 0x00;     // column address start 00
    data[1] = 0x7F;     // column address end 127
    write.reg = REG_DATA;
    write.data_size = 2;
    oled_display_write(&write);

    data[0] = 0x75;     // set row address
    write.reg = REG_CMD;
    write.data_size = 1;
    oled_display_write(&write);

    data[0] = 0x00;     // row address start 00
    data[1] = 0x7F;     // row address end 127
    write.reg = REG_DATA;
    write.data_size = 2;
    oled_display_write(&write);

    data[0] = 0xB3;
    write.reg = REG_CMD;
    write.data_size = 1;
    oled_display_write(&write);

    data[0] = 0xF1;
    write.reg = REG_DATA;
    oled_display_write(&write);

    data[0] = 0xCA;
    write.reg = REG_CMD;
    oled_display_write(&write);

    data[0] = 0x7F;
    write.reg = REG_DATA;
    oled_display_write(&write);

    data[0] = 0xA0;     // set re-map & data format
    write.reg = REG_CMD;
    oled_display_write(&write);

    data[0] = 0x74;     // Horizontal address increment
    write.reg = REG_DATA;
    oled_display_write(&write);

    data[0] = 0xA1;     // set display start line
    write.reg = REG_CMD;
    oled_display_write(&write);

    data[0] = 0x00;     // start 00 line
    write.reg = REG_DATA;
    oled_display_write(&write);

    data[0] = 0xA2;     // set display offset
    write.reg = REG_CMD;
    oled_display_write(&write);

    data[0] = 0x00;
    write.reg = REG_DATA;
    oled_display_write(&write);

    data[0] = 0xAB;
    data[1] = 0x01;
    data[2] = 0xB4;
    write.reg = REG_CMD;
    write.data_size = 3;
    oled_display_write(&write);

    data[0] = 0xA0;
    data[1] = 0xB5;
    data[2] = 0x55;
    write.reg = REG_DATA;
    oled_display_write(&write);

    data[0] = 0xC1;
    write.reg = REG_CMD;
    write.data_size = 1;
    oled_display_write(&write);

    data[0] = 0xC8;
    data[1] = 0x80;
    data[2] = 0xC0;
    write.reg = REG_DATA;
    write.data_size = 3;
    oled_display_write(&write);

    data[0] = 0xC7;
    write.reg = REG_CMD;
    write.data_size = 1;
    oled_display_write(&write);

    data[0] = 0x0F;
    write.reg = REG_DATA;
    oled_display_write(&write);

    data[0] = 0xB1;
    write.reg = REG_CMD;
    oled_display_write(&write);

    data[0] = 0x32;
    write.reg = REG_DATA;
    oled_display_write(&write);

    data[0] = 0xB2;
    write.reg = REG_CMD;
    oled_display_write(&write);

    data[0] = 0xA4;
    data[1] = 0x00;
    data[2] = 0x00;
    write.reg = REG_DATA;
    write.data_size = 3;
    oled_display_write(&write);

    data[0] = 0xBB;
    write.reg = REG_CMD;
    write.data_size = 1;
    oled_display_write(&write);

    data[0] = 0x17;
    write.reg = REG_DATA;
    oled_display_write(&write);

    data[0] = 0xB6;
    write.reg = REG_CMD;
    oled_display_write(&write);

    data[0] = 0x01;
    write.reg = REG_DATA;
    oled_display_write(&write);

    data[0] = 0xBE;
    write.reg = REG_CMD;
    oled_display_write(&write);

    data[0] = 0x05;
    write.reg = REG_DATA;
    oled_display_write(&write);

    data[0] = 0xA6;
    write.reg = REG_CMD;
    oled_display_write(&write);
}

static void oled_display_reset(void)
{
    OLED_RESET(SET);
    DELAY_MS(100);
    OLED_RESET(RESET);
    DELAY_MS(100);
    OLED_RESET(SET);
    DELAY_MS(100);
}

void oled_display_init(void)
{
    uint8_t *data = masterTxData;
    oled_write_t write;

    write.data = masterTxData;
    lpspi_event = xSemaphoreCreateBinary();

    oled_display_reset();
    oled_display_config();

    DELAY_MS(200);
    // Turn on the OLED display
    data[0] = 0xAF;
    write.reg = REG_CMD;
    write.data_size = 1;
    oled_display_write(&write);
}

void oled_display_clear(void)
{
    uint8_t *data = masterTxData;
    oled_write_t write;

    write.data = masterTxData;

    data[0] = 0x15;
    write.reg = REG_CMD;
    write.data_size = 1;
    oled_display_write(&write);

    data[0] = 0x00;
    data[1] = 0x7F;
    write.reg = REG_DATA;
    write.data_size = 2;
    oled_display_write(&write);

    data[0] = 0x75;
    write.reg = REG_CMD;
    write.data_size = 1;
    oled_display_write(&write);

    data[0] = 0x00;
    data[1] = 0x7F;
    write.reg = REG_DATA;
    write.data_size = 2;
    oled_display_write(&write);

    data[0] = 0x5C;
    write.reg = REG_CMD;
    write.data_size = 1;
    oled_display_write(&write);

    for (int i = 0; i < TRANSFER_SIZE; i++)
        memset(data, 0, TRANSFER_SIZE);

    write.reg = REG_DATA;
    write.data_size = TRANSFER_SIZE / 2;
    oled_display_write(&write);

    write.data += (TRANSFER_SIZE / 2);
    write.data_size = TRANSFER_SIZE / 2;
    oled_display_write(&write);
}

void oled_display_render(const uint8_t *image)
{
    uint8_t *data = masterTxData;
    oled_write_t write;
    int idx = 0;

    write.data = masterTxData;

    data[0] = 0x15;
    write.reg = REG_CMD;
    write.data_size = 1;
    oled_display_write(&write);

    data[0] = 0x00;
    data[1] = 0x7F;
    write.reg = REG_DATA;
    write.data_size = 2;
    oled_display_write(&write);

    data[0] = 0x75;
    write.reg = REG_CMD;
    write.data_size = 1;
    oled_display_write(&write);

    data[0] = 0x00;
    data[1] = 0x7F;
    write.reg = REG_DATA;
    write.data_size = 2;
    oled_display_write(&write);

    data[0] = 0x5C;
    write.reg = REG_CMD;
    write.data_size = 1;
    oled_display_write(&write);

    for (int i = 0; i < OLED_HEIGHT; i++)
    {
        for (int j = 0; j < (OLED_WIDTH * 2); j++)
        {
            data[idx++] = image[j + i * 256];
        }
    }

    write.reg = REG_DATA;
    write.data_size = TRANSFER_SIZE / 2;
    oled_display_write(&write);

    write.data += (TRANSFER_SIZE / 2);
    write.data_size = TRANSFER_SIZE / 2;
    oled_display_write(&write);
}

void oled_display_routine(void)
{
    oled_display_clear();
    DELAY_MS(1000);
    oled_display_render(gImage_1in5_rgb);
}
