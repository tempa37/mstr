/*
 * Copyright (c) 2022, Transmash-Tomsk, Ltd.
 * All rights reserved.
 *
 *
 * Author: Ildar Valetov
 */
#include <stdio.h>
#include <math.h>

#include "fsl_debug_console.h"
#include "FreeRTOS.h"
#include "portable.h"
#include "semphr.h"

#include "peripherals.h"
#include "oled_display.h"
#include "GUI_paint.h"
#include "charger.h"
#include "settings.h"
#include "read_write_lock.h"

#define TRANSFER_SIZE   (OLED_WIDTH * OLED_HEIGHT * 2)

AT_NONCACHEABLE_SECTION_INIT(uint8_t edma_buffer[TRANSFER_SIZE]) = {0};
static uint8_t image_buffer[TRANSFER_SIZE];
SemaphoreHandle_t lpspi_event = NULL;

extern ReadWriteLock_t *charger_lock;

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
    // Set Command Lock
    data[0] = 0xFD;
    write.reg = REG_CMD;
    write.data_size = 1;
    oled_display_write(&write);
    // Unlock OLED driver IC MCU interface from entering command
    data[0] = 0x12;
    write.reg = REG_DATA;
    oled_display_write(&write);
    // Set Command Lock
    data[0] = 0xFD;
    write.reg = REG_CMD;
    oled_display_write(&write);
    // Command A2,B1,B3,BB,BE,C1 accessible if in unlock state
    data[0] = 0xB1;
    write.reg = REG_DATA;
    oled_display_write(&write);

    data[0] = 0xAE;     // display off
    data[1] = 0xA4;     // All OFF display mode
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
    // Front Clock Divider (DivSet)/Oscillator Frequency
    data[0] = 0xB3;
    write.reg = REG_CMD;
    write.data_size = 1;
    oled_display_write(&write);
    // DivSet divide by 2
    data[0] = 0xF1;
    write.reg = REG_DATA;
    oled_display_write(&write);
    // Set MUX Ratio
    data[0] = 0xCA;
    write.reg = REG_CMD;
    oled_display_write(&write);
    // 127MUX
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

    data[0] = 0xAB;     // Function Selection
    data[1] = 0x01;     // default
    data[2] = 0xB4;     // Set Segment Low Voltage
    write.reg = REG_CMD;
    write.data_size = 3;
    oled_display_write(&write);

    data[0] = 0xA0;     // external VSL
    data[1] = 0xB5;     // default
    data[2] = 0x55;     // default
    write.reg = REG_DATA;
    oled_display_write(&write);
    // Set Contrast Current for Color A,B,C
    data[0] = 0xC1;
    write.reg = REG_CMD;
    write.data_size = 1;
    oled_display_write(&write);

    data[0] = 0xC8;     // Color A
    data[1] = 0x80;     // Color B
    data[2] = 0xC0;     // Color C
    write.reg = REG_DATA;
    write.data_size = 3;
    oled_display_write(&write);
    // Master Contrast Current Control
    data[0] = 0xC7;
    write.reg = REG_CMD;
    write.data_size = 1;
    oled_display_write(&write);
    // no change (default)
    data[0] = 0x0F;
    write.reg = REG_DATA;
    oled_display_write(&write);
    // Set Reset (Phase 1) / Pre-charge (Phase 2) period
    data[0] = 0xB1;
    write.reg = REG_CMD;
    oled_display_write(&write);
    // Phase 1 = 5 DCLKs / Phase 2 = 3 DCLKs
    data[0] = 0x32;
    write.reg = REG_DATA;
    oled_display_write(&write);
    // Display Enhancement
    data[0] = 0xB2;
    write.reg = REG_CMD;
    oled_display_write(&write);
    // enhance display performance
    data[0] = 0xA4;
    data[1] = 0x00;
    data[2] = 0x00;
    write.reg = REG_DATA;
    write.data_size = 3;
    oled_display_write(&write);
    // Set Pre-charge voltage
    data[0] = 0xBB;
    write.reg = REG_CMD;
    write.data_size = 1;
    oled_display_write(&write);
    // default
    data[0] = 0x17;
    write.reg = REG_DATA;
    oled_display_write(&write);
    // Set Second Pre-charge Period
    data[0] = 0xB6;
    write.reg = REG_CMD;
    oled_display_write(&write);
    // 1 DCLKS
    data[0] = 0x01;
    write.reg = REG_DATA;
    oled_display_write(&write);
    // Set VCOMH Voltage
    data[0] = 0xBE;
    write.reg = REG_CMD;
    oled_display_write(&write);
    // 0.82 x VCC (default)
    data[0] = 0x05;
    write.reg = REG_DATA;
    oled_display_write(&write);
    // Reset to normal display
    data[0] = 0xA6;
    write.reg = REG_CMD;
    oled_display_write(&write);
}

static void oled_display_reset(void)
{
    OLED_RESET(SET);
    DELAY_MS(10);
    OLED_RESET(RESET);
    DELAY_MS(10);
    OLED_RESET(SET);
    DELAY_MS(200);
}

static void oled_display_sleep(uint8_t cmd)
{
    uint8_t *data = edma_buffer;
    oled_write_t write;

    write.data = edma_buffer;

    data[0] = cmd;
    write.reg = REG_CMD;
    write.data_size = 1;
    oled_display_write(&write);
}

static void oled_display_reinit(void)
{
    oled_display_reset();
    oled_display_config();

    DELAY_MS(200);
}

void oled_display_init(void)
{
    lpspi_event = xSemaphoreCreateBinary();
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

static void oled_display_set_charge_val(bool charge, bool full, uint8_t value)
{
    const uint8_t percent[] = {12, 17, 22, 27, 32, 37, 42, 47, 52, 57, 63};
    char buffer[16] = {0};
    uint16_t color;
    uint8_t width;
    uint8_t sub_value;
    int len = 0;

    Paint_ClearWindows(8, 8, 63, 24, BLACK);
    Paint_ClearWindows(80, 8, 120, 24, BLACK);
    Paint_ClearWindows(22, 28, 106, 40, BLACK);

    len = sprintf(buffer, "%u%%", value);
    switch (len) {
    case 4:
        Paint_DrawString_EN(80, 8, buffer, &Courier16R, BLACK, WHITE);
        break;
    case 3:
        Paint_DrawString_EN(84, 8, buffer, &Courier16R, BLACK, WHITE);
        break;
    default:
        Paint_DrawString_EN(88, 8, buffer, &Courier16R, BLACK, WHITE);
        break;
    }

    if (charge)
    {
        color = GREEN;

        if (full)
            Paint_DrawString_EN(36, 28, "заряжено", &Courier12R, BLACK, WHITE);
        else
            Paint_DrawString_EN(46, 28, "заряд", &Courier12R, BLACK, WHITE);
    }
    else
    {
        if (value > 20)
            color = WHITE;
        else
            color = RED;

        Paint_DrawString_EN(42, 28, "разряд", &Courier12R, BLACK, WHITE);
    }

    sub_value = (value % 10) / 2;
    Paint_DrawRectangle(9, 9, percent[value / 10] + sub_value, 24, color, DOT_PIXEL_1X1, DRAW_FILL_FULL);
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

static void oled_display_set_params(float voltage, float current, int error)
{
    char buffer[16] = {0};
    bool out = false;

    Paint_ClearWindows(6, 70, 110, 82, BLACK);
    Paint_ClearWindows(6, 84, 110, 96, BLACK);
    Paint_ClearWindows(6, 98, 110, 110, BLACK);

    if (error == 0)
    {
        Paint_DrawString_EN(6, 70, "Uвых = ", &Courier12R, BLACK, WHITE);
        Paint_DrawString_EN(6, 84, "Iвых = ", &Courier12R, BLACK, WHITE);
        Paint_DrawString_EN(6, 98, "Выход: ", &Courier12R, BLACK, WHITE);

        sprintf(buffer, "%.2f В", voltage);
        Paint_DrawString_EN(55, 70, buffer, &Courier12R, BLACK, WHITE);

        memset(buffer, 0, sizeof(buffer));
        sprintf(buffer, "%.2f А", fabs(current));
        Paint_DrawString_EN(55, 84, buffer, &Courier12R, BLACK, WHITE);

        out = (GPIO_PinRead(GPIO1, 0U) == 0) ? true : false;
        if (out)
        {
            memset(buffer, 0, sizeof(buffer));
            sprintf(buffer, "Вкл");
            Paint_DrawString_EN(55, 98, buffer, &Courier12R, BLACK, WHITE);
        }
        else
        {
            memset(buffer, 0, sizeof(buffer));
            sprintf(buffer, "Выкл");
            Paint_DrawString_EN(55, 98, buffer, &Courier12R, BLACK, RED);
        }
    }
    else if (error == 1)
    {
        Paint_DrawString_EN(33, 80, "ОШИБКА", &Courier16R, BLACK, RED);
    }
}

static void oled_display_set_rs485(bool rs485_1, bool rs485_2)
{
    Paint_ClearWindows(6, 115, 64, 125, BLACK);

    if (rs485_1)
        Paint_DrawString_EN(6, 115, "RS-485", &Courier10R, BLACK, WHITE);

    //if (rs485_2)
    //    Paint_DrawString_EN(40, 115, "RS-2", &Courier10R, BLACK, WHITE);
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

static void oled_display_set_sys_error(int error)
{
    Paint_ClearWindows(4, 4, 120, 40, BLACK);

    if (error == 2)
    {
        Paint_DrawString_EN(20, 8, "НЕТ СВЯЗИ", &Courier16R, BLACK, RED);
    }
    else if (error == 1)
    {
        Paint_DrawString_EN(33, 8, "ОШИБКА", &Courier16R, BLACK, RED);
    }
    else if (error == 0)
    {
        Paint_DrawRectangle(6, 6, 66, 26, WHITE, DOT_PIXEL_2X2, DRAW_FILL_EMPTY);
        Paint_DrawRectangle(67, 10, 72, 23, WHITE, DOT_PIXEL_1X1, DRAW_FILL_FULL);
    }
}

static void oled_display_set_screen_init(uint8_t *image)
{
    char ver[10] = {0};

    Paint_NewImage(image, OLED_WIDTH, OLED_HEIGHT, 0, BLACK);
    Paint_SetScale(65);
    Paint_SelectImage(image);
    Paint_ClearWindows(0, 0, OLED_WIDTH, OLED_HEIGHT, BLACK);

    Paint_DrawRectangle(1, 1, 128, 128, WHITE, DOT_PIXEL_1X1, DRAW_FILL_EMPTY);

    sprintf(ver, "v%s", SOFTWARE_VER);
    Paint_DrawString_EN(100, 115, ver, &Courier10R, BLACK, WHITE);
}

static void oled_display_set_screen_clear(uint8_t *image)
{
    Paint_NewImage(image, OLED_WIDTH, OLED_HEIGHT, 0, BLACK);
    Paint_SetScale(65);
    Paint_SelectImage(image);
    Paint_ClearWindows(0, 0, OLED_WIDTH, OLED_HEIGHT, BLACK);
}

static void oled_display_set_screen_one_changes(void)
{
    charger_struct_t chg_temp;
    bool rs[2];
    float voltage, current;
    int err = 0;

    ReaderLock(charger_lock);
    chg_temp = charger;
    ReaderUnlock(charger_lock);

    rs[0] = (GPIO_PinRead(GPIO2, 30U) == 0) ? true : false;
    rs[1] = false;

    voltage = (float)(charger_calc_voltage(chg_temp.data.ina.voltage, chg_temp.data.cal) / 1000.0);
    current = (float)(charger_calc_current((int16_t)chg_temp.data.ina.current, chg_temp.data.cal) / 1000.0);

    if (chg_temp.data.error & 0x02)
        err = 1;
    if (chg_temp.stat.error)
        err = 2;

    oled_display_set_params(voltage, current, err);
    oled_display_set_rs485(rs[0], rs[1]);
}

static void oled_display_set_screen_two_changes(void)
{
    charger_struct_t chg_temp;
    int err = 0;

    ReaderLock(charger_lock);
    chg_temp = charger;
    ReaderUnlock(charger_lock);

    if (chg_temp.data.error & 0x01)
        err = 1;
    if (chg_temp.stat.error)
        err = 2;

    oled_display_set_sys_error(err);
    oled_display_set_input_type(!chg_temp.info.source);
    if (!chg_temp.stat.error && !(chg_temp.data.error & 0x01))
    {
        oled_display_set_batt_error(!chg_temp.stat.battery);
        if (chg_temp.stat.battery)
        {
            oled_display_set_charge_val(chg_temp.stat.charge,
                                        chg_temp.stat.is_full,
                                        chg_temp.info.level);
        }
    }
}

static void oled_display_set_screen_shutdown(uint8_t *image)
{
    Paint_NewImage(image, OLED_WIDTH, OLED_HEIGHT, 0, BLACK);
    Paint_SetScale(65);
    Paint_SelectImage(image);
    Paint_ClearWindows(0, 0, OLED_WIDTH, OLED_HEIGHT, BLACK);

    Paint_DrawRectangle(1, 1, 128, 128, WHITE, DOT_PIXEL_1X1, DRAW_FILL_EMPTY);
    Paint_DrawString_EN(15, 46, "ВЫКЛЮЧЕНИЕ", &Courier16R, BLACK, WHITE);
}

static void oled_display_set_screen_update(uint8_t *image)
{
    Paint_NewImage(image, OLED_WIDTH, OLED_HEIGHT, 0, BLACK);
    Paint_SetScale(65);
    Paint_SelectImage(image);
    Paint_ClearWindows(0, 0, OLED_WIDTH, OLED_HEIGHT, BLACK);

    Paint_DrawRectangle(1, 1, 128, 128, WHITE, DOT_PIXEL_1X1, DRAW_FILL_EMPTY);
    Paint_DrawString_EN(15, 46, "ОБНОВЛЕНИЕ", &Courier16R, BLACK, WHITE);
}

static void oled_display_set_ipaddr_init(uint8_t *image)
{
    char buff[128];

    Paint_DrawString_EN(2, 4, "IP-адрес", &Courier12R, BLACK, GREEN);

    memset(buff, 0, sizeof(buff));
    sprintf(buff, "%s", settings.network.ip_addr);
    Paint_DrawString_EN(2, 18, buff, &Courier12R, BLACK, WHITE);

    Paint_DrawString_EN(2, 34, "Маска", &Courier12R, BLACK, GREEN);

    memset(buff, 0, sizeof(buff));
    sprintf(buff, "%s", settings.network.ip_mask);
    Paint_DrawString_EN(2, 48, buff, &Courier12R, BLACK, WHITE);

    Paint_DrawString_EN(2, 64, "Шлюз", &Courier12R, BLACK, GREEN);

    memset(buff, 0, sizeof(buff));
    sprintf(buff, "%s", settings.network.ip_gtw);
    Paint_DrawString_EN(2, 78, buff, &Courier12R, BLACK, WHITE);

    Paint_DrawString_EN(2, 94, "MAC-адрес", &Courier12R, BLACK, GREEN);

    memset(buff, 0, sizeof(buff));
    sprintf(buff, "%s", settings.network.mac);
    Paint_DrawString_EN(2, 108, buff, &Courier12R, BLACK, WHITE);
}

void oled_display_routine(void)
{
    uint8_t *image = image_buffer;

    oled_display_reinit();
    oled_display_set_screen_clear(image);
    oled_display_set_ipaddr_init(image);
    oled_display_render(image);
    oled_display_sleep(OLED_SLEEP_OFF);
    DELAY_MS(10000);

    while (1)
    {
        oled_display_reinit();
        oled_display_set_screen_clear(image);
        oled_display_render(image);
        oled_display_sleep(OLED_SLEEP_OFF);
        DELAY_MS(2000);

        oled_display_set_screen_init(image);
        for (int i = 0; i < 3; i++)
        {
            oled_display_set_screen_one_changes();
            oled_display_render(image);
            DELAY_MS(700);
        }
        for (int i = 0; i < (3 * 2); i++)
        {
            oled_display_set_screen_one_changes();
            oled_display_set_screen_two_changes();
            oled_display_render(image);
            DELAY_MS(700);
        }
        oled_display_set_screen_init(image);
        for (int i = 0; i < 3; i++)
        {
            oled_display_set_screen_one_changes();
            oled_display_render(image);
            DELAY_MS(700);
        }
        oled_display_set_screen_clear(image);
        oled_display_render(image);
    }
}

void oled_display_shutdown(void)
{
    uint8_t *image = image_buffer;

    vTaskSuspend(oled_display_task);
    LPSPI_MasterTransferAbortEDMA(LPSPI1_PERIPHERAL, &LPSPI1_handle);
    xSemaphoreGive(lpspi_event);

    oled_display_reinit();
    oled_display_set_screen_shutdown(image);
    oled_display_render(image);
    oled_display_sleep(OLED_SLEEP_OFF);
}

void oled_display_update(void)
{
    uint8_t *image = image_buffer;

    vTaskSuspend(oled_display_task);
    LPSPI_MasterTransferAbortEDMA(LPSPI1_PERIPHERAL, &LPSPI1_handle);
    xSemaphoreGive(lpspi_event);

    oled_display_reinit();
    oled_display_set_screen_update(image);
    oled_display_render(image);
    oled_display_sleep(OLED_SLEEP_OFF);
}
