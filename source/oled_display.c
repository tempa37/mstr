/*
 * Copyright (c) 2022, Transmash-Tomsk, Ltd.
 * All rights reserved.
 *
 *
 * Author: Ildar Valetov
 */
#include <stdio.h>
#include "fsl_debug_console.h"
#include "FreeRTOS.h"
#include "portable.h"
#include "semphr.h"

#include "peripherals.h"
#include "oled_display.h"
#include "GUI_paint.h"

#define TRANSFER_SIZE   (OLED_WIDTH * OLED_HEIGHT * 2)

AT_NONCACHEABLE_SECTION_INIT(uint8_t edma_buffer[TRANSFER_SIZE]) = {0};
static uint8_t image_buffer[TRANSFER_SIZE];
SemaphoreHandle_t lpspi_event = NULL;

/*!
 * @brief LPSPI1 Transfer Callback
 */
void LPSPI1_MasterUserCallback(LPSPI_Type *base, lpspi_master_edma_handle_t *handle, status_t status, void *userData)
{
    BaseType_t reschedule = pdFALSE;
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
    uint8_t *data = edma_buffer;
    oled_write_t write;

    write.data = edma_buffer;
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
    uint8_t *data = edma_buffer;
    oled_write_t write;

    write.data = edma_buffer;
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

void oled_display_show(uint8_t x_start, uint8_t y_start, uint8_t x_end, uint8_t y_end)
{
    uint8_t *data = edma_buffer;
    oled_write_t write;

    write.data = edma_buffer;

    data[0] = 0x15;
    write.reg = REG_CMD;
    write.data_size = 1;
    oled_display_write(&write);

    data[0] = x_start;
    data[1] = x_end - 1;
    write.reg = REG_DATA;
    write.data_size = 2;
    oled_display_write(&write);

    data[0] = 0x75;
    write.reg = REG_CMD;
    write.data_size = 1;
    oled_display_write(&write);

    data[0] = y_start;
    data[1] = y_end - 1;
    write.reg = REG_DATA;
    write.data_size = 2;
    oled_display_write(&write);

    data[0] = 0x5C;
    write.reg = REG_CMD;
    write.data_size = 1;
    oled_display_write(&write);
}

void oled_display_clear(void)
{
    uint8_t *data = edma_buffer;
    oled_write_t write;

    write.data = edma_buffer;

    oled_display_show(0, 0, OLED_WIDTH, OLED_HEIGHT);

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
    uint8_t *data = edma_buffer;
    oled_write_t write;
    int idx = 0;

    write.data = edma_buffer;

    oled_display_show(0, 0, OLED_WIDTH, OLED_HEIGHT);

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

void oled_display_render_part(const uint8_t *image, uint8_t x_start, uint8_t y_start, uint8_t x_end, uint8_t y_end)
{
    uint8_t *data = edma_buffer;
    oled_write_t write;
    unsigned int idx = 0;

    write.data = edma_buffer;

    oled_display_show(x_start, y_start, x_end, y_end);

    for (int i = 0; i < y_end - y_start; i++)
    {
        for (int j = 0; j < (x_end - x_start) * 2; j++)
        {
            data[idx++] = image[j + i * (x_end - x_start) * 2];
        }
    }

    write.reg = REG_DATA;
    write.data_size = idx;
    oled_display_write(&write);
}

static void oled_display_set_charge_val(bool charge, uint8_t value)
{
    const uint8_t percent[] = {12, 17, 22, 27, 32, 37, 42, 47, 52, 57, 63};
    char buffer[16] = {0};
    uint16_t color;
    uint8_t width;

    Paint_ClearWindows(8, 8, 63, 24, BLACK);
    Paint_ClearWindows(80, 8, 120, 24, BLACK);
    Paint_ClearWindows(22, 28, 106, 40, BLACK);

    sprintf(buffer, "%u%%", value);
    Paint_DrawString_EN(80, 8, buffer, &Courier16R, BLACK, WHITE);

    if (charge)
    {
        color = GREEN;
        if (value == 100)
            Paint_DrawString_EN(36, 28, "заряжено", &Courier12R, BLACK, WHITE);
        else
            Paint_DrawString_EN(22, 28, "идёт зарядка", &Courier12R, BLACK, WHITE);
    }
    else
    {
        if (value > 20)
            color = WHITE;
        else
            color = RED;
    }

    Paint_DrawRectangle(9, 9, percent[value / 10], 24, color, DOT_PIXEL_1X1, DRAW_FILL_FULL);
}

static void oled_display_set_input_type(bool battery)
{
    Paint_ClearWindows(4, 46, 124, 62, BLACK);

    if (battery)
    {
        Paint_DrawString_EN(48, 46, "АКБ", &Courier16R, BLACK, WHITE);
    }
    else
    {
        Paint_DrawString_EN(4, 46, "ВХОДНАЯ СЕТЬ", &Courier16R, BLACK, WHITE);
    }
}

static void oled_display_set_params(float voltage, float current)
{
    char buffer[16] = {0};

    Paint_ClearWindows(55, 70, 90, 82, BLACK);
    Paint_ClearWindows(55, 84, 90, 96, BLACK);

    sprintf(buffer, "%.1fВ", voltage);
    Paint_DrawString_EN(55, 70, buffer, &Courier12R, BLACK, WHITE);

    memset(buffer, 0, sizeof(buffer));
    sprintf(buffer, "%.1fА", current);
    Paint_DrawString_EN(55, 84, buffer, &Courier12R, BLACK, WHITE);
}

static void oled_display_set_calibr(bool calibr)
{
    Paint_ClearWindows(16, 98, 114, 110, BLACK);

    if (calibr)
        Paint_DrawString_EN(16, 98, "нет калибровки", &Courier12R, BLACK, YELLOW);
}

static void oled_display_set_rs485(bool rs485_1, bool rs485_2)
{
    Paint_ClearWindows(6, 115, 64, 125, BLACK);

    if (rs485_1)
        Paint_DrawString_EN(6, 115, "RS-1", &Courier10R, BLACK, WHITE);

    if (rs485_2)
        Paint_DrawString_EN(40, 115, "RS-2", &Courier10R, BLACK, WHITE);
}

static void oled_display_set_batt_error(bool error)
{
    Paint_ClearWindows(4, 4, 120, 40, BLACK);

    if (error)
    {
        Paint_DrawString_EN(29, 8, "нет АКБ", &Courier16R, BLACK, RED);
    }
    else
    {
        Paint_DrawRectangle(6, 6, 66, 26, WHITE, DOT_PIXEL_2X2, DRAW_FILL_EMPTY);
        Paint_DrawRectangle(67, 10, 72, 23, WHITE, DOT_PIXEL_1X1, DRAW_FILL_FULL);
    }
}

static void oled_display_set_sys_error(bool error)
{
    Paint_ClearWindows(4, 4, 124, 62, BLACK);

    if (error)
    {
        Paint_DrawString_EN(33, 8, "ОШИБКА", &Courier16R, BLACK, RED);
    }
    else
    {
        Paint_DrawRectangle(6, 6, 66, 26, WHITE, DOT_PIXEL_2X2, DRAW_FILL_EMPTY);
        Paint_DrawRectangle(67, 10, 72, 23, WHITE, DOT_PIXEL_1X1, DRAW_FILL_FULL);
    }
}

void oled_display_routine(void)
{
    uint8_t *image = image_buffer;

    oled_display_clear();

    Paint_NewImage(image, OLED_WIDTH, OLED_HEIGHT, 0, BLACK);
    Paint_SetScale(65);
    Paint_SelectImage(image);
    Paint_ClearWindows(0, 0, OLED_WIDTH, OLED_HEIGHT, BLACK);

    Paint_DrawRectangle(1, 1, 128, 128, WHITE, DOT_PIXEL_1X1, DRAW_FILL_EMPTY);

    Paint_DrawRectangle(6, 6, 66, 26, WHITE, DOT_PIXEL_2X2, DRAW_FILL_EMPTY);
    Paint_DrawRectangle(67, 10, 72, 23, WHITE, DOT_PIXEL_1X1, DRAW_FILL_FULL);
    Paint_DrawString_EN(80, 8, "100%", &Courier16R, BLACK, WHITE);

    Paint_DrawString_EN(22, 28, "идёт зарядка", &Courier12R, BLACK, WHITE);
    Paint_DrawString_EN(4, 46, "ВХОДНАЯ СЕТЬ", &Courier16R, BLACK, WHITE);

    Paint_DrawString_EN(6, 70, "Uвых = ", &Courier12R, BLACK, WHITE);
    Paint_DrawString_EN(6, 84, "Iвых = ", &Courier12R, BLACK, WHITE);

    Paint_DrawString_EN(55, 70, "12.4В", &Courier12R, BLACK, WHITE);
    Paint_DrawString_EN(55, 84, "0.6А", &Courier12R, BLACK, WHITE);

    Paint_DrawString_EN(16, 98, "нет калибровки", &Courier12R, BLACK, YELLOW);

    Paint_DrawString_EN(6, 115, "RS-1", &Courier10R, BLACK, WHITE);
    Paint_DrawString_EN(40, 115, "RS-2", &Courier10R, BLACK, WHITE);
    Paint_DrawString_EN(100, 115, "v1.9", &Courier10R, BLACK, WHITE);

    Paint_DrawRectangle(9, 9, 63, 24, GREEN, DOT_PIXEL_1X1, DRAW_FILL_FULL);

    oled_display_render(image);

    DELAY_MS(2000);

    float voltage[] = {1.22, 12.144, 12.27, 14.45, 16.564, 24.324, 12.786, 12.874, 12.981, 14.653, 14.034};
    float current[] = {0.11, 0.22, 0.33, 0.44, 0.55, 0.66, 0.76, 0.983, 1.23, 1.5674, 1.653};
    bool rs485_1[] = {false, true, false, true, false, true, false, false, true, true, false};
    bool rs485_2[] = {false, false, true, true, false, false, true, false, true, false, true};

    while (1)
    {
        for (int i = 0; i < 11; i++)
        {
            oled_display_set_charge_val(true, i * 10);
            //oled_display_render_part(image, 0, 0, OLED_WIDTH, 40);
            oled_display_set_input_type(false);
            //oled_display_render_part(image, 0, 0, OLED_WIDTH, 62);
            oled_display_set_params(voltage[i], current[i]);
            oled_display_set_calibr(true);
            oled_display_set_rs485(rs485_1[i], rs485_2[i]);
            oled_display_render(image);
            DELAY_MS(1000);
        }

        for (int i = 0; i < 11; i++)
        {
            oled_display_set_charge_val(false, i * 10);
            //oled_display_render_part(image, 0, 0, OLED_WIDTH, 40);
            oled_display_set_input_type(true);
            //oled_display_render_part(image, 0, 0, OLED_WIDTH, 62);
            oled_display_set_params(voltage[i], current[i]);
            oled_display_set_calibr(false);
            oled_display_set_rs485(rs485_1[i], rs485_2[i]);
            oled_display_render(image);
            DELAY_MS(1000);
        }

        oled_display_set_batt_error(true);
        oled_display_render(image);
        DELAY_MS(1000);
        oled_display_set_sys_error(true);
        oled_display_render(image);
        DELAY_MS(1000);
        oled_display_set_batt_error(false);
    }
}
