/*
 * Copyright (c) 2022, Transmash-Tomsk, Ltd.
 * All rights reserved.
 *
 *
 * Author: Ildar Valetov
 */
#include "peripherals.h"
#include "fsl_iomuxc.h"
#include "fsl_gpio.h"
#include "fsl_debug_console.h"
#include "FreeRTOS.h"
#include "portable.h"
#include "semphr.h"
#include "fsl_lpi2c_freertos.h"
#include "ina260.h"
#include "read_write_lock.h"
#include "settings.h"

//#define DEBUG_READ

lpi2c_rtos_handle_t master_rtos_handle;
ina_struct_t ina;
static ina_error_t ina_batt_err;
static ina_error_t ina_load_err;
extern ReadWriteLock_t *ina260_lock;
extern volatile uint64_t global_tick_counter;

static void ina260_reinit(uint8_t err);

static status_t i2c_read_word(uint16_t dev, uint8_t addr, uint16_t *data)
{
    lpi2c_master_transfer_t xfer;
    uint8_t buff[2];
    status_t status;

    memset(&xfer, 0, sizeof(xfer));
    xfer.slaveAddress = dev;
    xfer.direction = kLPI2C_Read;
    xfer.subaddress = (uint32_t)addr;
    xfer.subaddressSize = 1;
    xfer.data = buff;
    xfer.dataSize = 2;
    xfer.flags = kLPI2C_TransferDefaultFlag;

    status = LPI2C_RTOS_Transfer(&master_rtos_handle, &xfer);
    if (status == kStatus_Success)
    {
        *data = (uint16_t)((buff[0] << 8) | buff[1]);
    }

    return status;
}

static status_t i2c_write_word(uint16_t dev, uint8_t addr, uint16_t data)
{
    lpi2c_master_transfer_t xfer;
    uint8_t buff[2];
    status_t status;

    buff[1] = (uint8_t)(data & 0x00FF);
    buff[0] = (uint8_t)((data & 0xFF00) >> 8);

    memset(&xfer, 0, sizeof(xfer));
    xfer.slaveAddress = dev;
    xfer.direction = kLPI2C_Write;
    xfer.subaddress = (uint32_t)addr;
    xfer.subaddressSize = 1;
    xfer.data = buff;
    xfer.dataSize = 2;
    xfer.flags = kLPI2C_TransferDefaultFlag;

    status = LPI2C_RTOS_Transfer(&master_rtos_handle, &xfer);
    return status;
}

static status_t ina260_read_register(uint16_t dev, uint16_t reg, uint16_t *data)
{
    status_t status;
    uint8_t cmd = (uint8_t)(reg & 0xFF);
    uint8_t err = 0;

    while (err++ < INA260_I2C_TRY_MAX)
    {
        status = i2c_read_word(dev, cmd, data);
        switch (status) {
        case kStatus_Success:
            return status;
            break;
        case kStatus_LPI2C_Busy:
        case kStatus_LPI2C_ArbitrationLost:
        case kStatus_LPI2C_Timeout:
            ina260_reinit(err);
            break;
        }
    }
    return status;
}

static status_t ina260_write_register(uint16_t dev, uint16_t reg, uint16_t data)
{
    status_t status;
    uint8_t cmd = (uint8_t)(reg & 0xFF);
    uint8_t err = 0;

    while (err++ < INA260_I2C_TRY_MAX)
    {
        status = i2c_write_word(dev, cmd, data);
        switch (status) {
        case kStatus_Success:
            return status;
            break;
        case kStatus_LPI2C_Busy:
        case kStatus_LPI2C_ArbitrationLost:
        case kStatus_LPI2C_Timeout:
            ina260_reinit(err);
            break;
        }
    }
    return status;
}

static void ina260_error_init(ina_error_t *err)
{
    err->local_cnt = 0;
}

static void ina260_error_inc(ina_error_t *err, status_t status)
{
    if (status == kStatus_Success)
    {
        err->error = false;
        err->glob_cnt = 0;
    }
    else
    {
        err->local_cnt++;
        if (err->glob_cnt++ > INA260_ERROR_MAX)
            err->error = true;
    }
}

static int ina260_error_sum(ina_error_t *err)
{
    if (err->local_cnt > 0)
        return -1;

    return 0;
}

static int ina260_batt_config(void)
{
    status_t status;
    uint16_t data = 0;

    ina260_error_init(&ina_batt_err);

    // time for conversion = 64 * 1.1 + 64 * 8.244 = 598.016 ms
    data = (INA260_CONF_READ_ONLY | INA260_CONF_AVG_64 | INA260_CONF_VBUSCT_1MS | INA260_CONF_ISHCT_8MS | INA260_CONF_MODE_ALL);
    status = ina260_write_register(INA260_BATT_ADDR, INA260_CONFIG_REG, data);
    ina260_error_inc(&ina_batt_err, status);

    return ina260_error_sum(&ina_batt_err);
}

static int ina260_load_config(void)
{
    status_t status;
    uint16_t data = 0;

    ina260_error_init(&ina_load_err);

    // time for conversion = 64 * 4.156 + 64 * 4.156 = 531.968 ms
    data = (INA260_CONF_READ_ONLY | INA260_CONF_AVG_64 | INA260_CONF_VBUSCT_4MS | INA260_CONF_ISHCT_4MS | INA260_CONF_MODE_ALL);
    status = ina260_write_register(INA260_LOAD_ADDR, INA260_CONFIG_REG, data);
    ina260_error_inc(&ina_load_err, status);

    return ina260_error_sum(&ina_load_err);
}

static int ina260_is_batt_configured(void)
{
    status_t status;
    uint16_t data;
    uint16_t result = 0;

    ina260_error_init(&ina_batt_err);
    // time for conversion = 64 * 1.1 + 64 * 8.244 = 598.016 ms
    result = (INA260_CONF_READ_ONLY | INA260_CONF_AVG_64 | INA260_CONF_VBUSCT_1MS | INA260_CONF_ISHCT_8MS | INA260_CONF_MODE_ALL);
    status = ina260_read_register(INA260_BATT_ADDR, INA260_CONFIG_REG, &data);
    if (status == kStatus_Success)
        if (data != result)
            return 1;
    ina260_error_inc(&ina_batt_err, status);

    return ina260_error_sum(&ina_batt_err);
}

static int ina260_is_load_configured(void)
{
    status_t status;
    uint16_t data;
    uint16_t result = 0;

    ina260_error_init(&ina_load_err);
    // time for conversion = 64 * 4.156 + 64 * 4.156 = 531.968 ms
    result = (INA260_CONF_READ_ONLY | INA260_CONF_AVG_64 | INA260_CONF_VBUSCT_4MS | INA260_CONF_ISHCT_4MS | INA260_CONF_MODE_ALL);
    status = ina260_read_register(INA260_LOAD_ADDR, INA260_CONFIG_REG, &data);
    if (status == kStatus_Success)
        if (data != result)
            return 1;
    ina260_error_inc(&ina_load_err, status);

    return ina260_error_sum(&ina_load_err);
}

static uint32_t ina260_get_interval(void)
{
    static uint64_t prev_time = 0;
    uint32_t interval;
    uint64_t curr_time;

    curr_time = global_tick_counter;
    if ((prev_time == 0) || ((curr_time - prev_time) > INA260_INTERVAL_TIMEOUT))
        interval = 0;
    else
        interval = (uint32_t)(curr_time - prev_time);

    prev_time = curr_time;
    return interval;
}

static void ina260_calc_charge_level(ina_struct_t *ina)
{
    float ibat;
    uint32_t interval;

    ibat = INA260_CURRENT_FORMAT(ina->batt_data.current);
    interval = ina260_get_interval();

    ina->charge.capacity += ((ibat * interval) / 3600.0);
    if (ina->charge.capacity > calibr.capacity)
        ina->charge.capacity = calibr.capacity;
    else if (ina->charge.capacity < 0)
        ina->charge.capacity = 0;

    ina->charge.percent = (uint8_t)((ina->charge.capacity / calibr.capacity) * 100);
    if (ina->charge.percent < 100)
        ina->charge.percent++;
}

static void ina260_get_charger_state(ina_struct_t *ina)
{
    double current;
    bool input_power;
    static uint8_t charge_full = 0;

    ina->charge.battery = true;
    ina->charge.charge = false;
    ina->charge.power = false;

    current = INA260_CURRENT_FORMAT(ina->batt_data.current);
    input_power = GPIO_PinRead(GPIO3, 3U);
    if (input_power)
    {
        ina->charge.power = true;
        if (current <= INA260_IBAT_ERROR)
            ina->charge.battery = false;
        if (current > INA260_IBAT_ERROR)
        {
            ina->charge.charge = true;
            if (current <= INA260_IBAT_CHARGE_FULL)
            {
                if (charge_full++ >= 3)
                {
                    charge_full = 0;
                    ina->charge.is_full = true;
                }
            }
            else
            {
                charge_full = 0;
                ina->charge.is_full = false;
            }
        }
    }

    if (ina->charge.is_full && !calibr.is_active)
    {
        ina->charge.capacity = calibr.capacity;
    }
}

static void ina260_get_info(ina_struct_t *ina)
{
    ina->info.mode = INA260_MODE_DISCHARGE;
    ina->info.source = INA260_SOURCE_BATT;

    if (ina->batt_error.error)
    {
        ina->info.mode = INA260_MODE_FAULT;
    }
    else
    {
        if (!ina->charge.battery)
        {
            ina->info.mode = INA260_MODE_NOBATT;
        }
        else
        {
            if (ina->charge.charge)
            {
                ina->info.mode = INA260_MODE_CHARGING;
                if (ina->charge.is_full)
                    ina->info.mode = INA260_MODE_CHARGED;
            }
        }
    }

    switch (ina->info.mode) {
    case INA260_MODE_FAULT:
    case INA260_MODE_NOBATT:
        ina->info.level = 0;
        break;
    default:
        ina->info.level = ina->charge.percent;
    }

    if (ina->charge.power)
        ina->info.source = INA260_SOURCE_INPUT;
}

static void ina260_set_err(ina_struct_t *ina)
{
    bool input_power;

    ina->info.source = INA260_SOURCE_BATT;
    ina->info.mode = INA260_MODE_FAULT;
    ina->info.level = 0;

    input_power = GPIO_PinRead(GPIO3, 3U);
    if (input_power)
        ina->info.source = INA260_SOURCE_INPUT;
}

static inline void ina260_set_load_err(ina_struct_t *ina)
{
    memset(&ina->load_data, 0, sizeof(ina_data_t));
}

static uint8_t ina260_vbat_to_cap(float vbat)
{
    uint8_t percent = 0;

    if ((vbat > 3.069) && (vbat <= 3.194))
        percent = 5;
    else if ((vbat > 3.194) && (vbat <= 3.222))
        percent = 10;
    else if ((vbat > 3.222) && (vbat <= 3.231))
        percent = 15;
    else if ((vbat > 3.231) && (vbat <= 3.238))
        percent = 20;
    else if ((vbat > 3.238) && (vbat <= 3.243))
        percent = 25;
    else if ((vbat > 3.243) && (vbat <= 3.247))
        percent = 30;
    else if ((vbat > 3.247) && (vbat <= 3.250))
        percent = 35;
    else if ((vbat > 3.250) && (vbat <= 3.252))
        percent = 40;
    else if ((vbat > 3.252) && (vbat <= 3.254))
        percent = 45;
    else if ((vbat > 3.254) && (vbat <= 3.257))
        percent = 50;
    else if ((vbat > 3.257) && (vbat <= 3.266))
        percent = 55;
    else if ((vbat > 3.266) && (vbat <= 3.280))
        percent = 60;
    else if ((vbat > 3.280) && (vbat <= 3.285))
        percent = 65;
    else if ((vbat > 3.285) && (vbat <= 3.287))
        percent = 70;
    else if ((vbat > 3.287) && (vbat <= 3.289))
        percent = 75;
    else if ((vbat > 3.289) && (vbat <= 3.291))
        percent = 80;
    else if ((vbat > 3.291) && (vbat <= 3.295))
        percent = 85;
    else if ((vbat > 3.295) && (vbat <= 3.297))
        percent = 90;
    else if ((vbat > 3.297) && (vbat <= 3.310))
        percent = 95;
    else if (vbat > 3.310)
        percent = 100;

    return percent;
}

static int ina260_set_initial_capacity(ina_struct_t *ina)
{
    float vbat;

    vbat = INA260_VOLT_BATT_FORMAT(ina->batt_data.voltage);

    if (ina->charge.capacity == 0.0)
    {
        if (calibr.is_active)
        {
            ina->charge.capacity = 0.1;
        }
        else
        {
            if (charge.level == 0)
                ina->charge.capacity = (float)(calibr.capacity * ina260_vbat_to_cap(vbat) / 100.0);
            else
                ina->charge.capacity = (float)(calibr.capacity * charge.level / 100.0);
        }
    }

    return 0;
}

static int ina260_process(ina_struct_t *ina)
{
    static bool cflag = false;

    if (ina260_set_initial_capacity(ina) == 0)
        ina260_calc_charge_level(ina);
    ina260_get_charger_state(ina);
    ina260_get_info(ina);

    if (ina->charge.is_full && calibr.is_active && !cflag)
    {
        cflag = true;
        calibr.is_active = false;
        calibr.capacity = ina->charge.capacity;
        settings_calibr_save(&calibr);
    }

    return 0;
}

static int ina260_batt_monitor(ina_struct_t *ina)
{
    status_t status;
    ina_data_t ina_temp;

    memset(&ina_temp, 0, sizeof(ina_data_t));
    ina260_error_init(&ina_batt_err);

    status = ina260_read_register(INA260_BATT_ADDR, INA260_CONFIG_REG, &ina_temp.config);
    ina260_error_inc(&ina_batt_err, status);

    status = ina260_read_register(INA260_BATT_ADDR, INA260_CURRENT_REG, &ina_temp.current);
    ina260_error_inc(&ina_batt_err, status);

    status = ina260_read_register(INA260_BATT_ADDR, INA260_VOLTAGE_REG, &ina_temp.voltage);
    ina260_error_inc(&ina_batt_err, status);

    status = ina260_read_register(INA260_BATT_ADDR, INA260_POWER_REG, &ina_temp.power);
    ina260_error_inc(&ina_batt_err, status);

    if (ina260_error_sum(&ina_batt_err) != 0)
        return -1;

    ina->batt_data = ina_temp;

    return 0;
}

static int ina260_load_monitor(ina_struct_t *ina)
{
    status_t status;
    ina_data_t ina_temp;

    memset(&ina_temp, 0, sizeof(ina_data_t));
    ina260_error_init(&ina_load_err);

    status = ina260_read_register(INA260_LOAD_ADDR, INA260_CONFIG_REG, &ina_temp.config);
    ina260_error_inc(&ina_load_err, status);

    status = ina260_read_register(INA260_LOAD_ADDR, INA260_CURRENT_REG, &ina_temp.current);
    ina260_error_inc(&ina_load_err, status);

    status = ina260_read_register(INA260_LOAD_ADDR, INA260_VOLTAGE_REG, &ina_temp.voltage);
    ina260_error_inc(&ina_load_err, status);

    status = ina260_read_register(INA260_LOAD_ADDR, INA260_POWER_REG, &ina_temp.power);
    ina260_error_inc(&ina_load_err, status);

    if (ina260_error_sum(&ina_load_err) != 0)
        return -1;

    ina->load_data = ina_temp;

    return 0;
}

static void ina260_print(ina_data_t *ina)
{
    PRINTF("CONFIG = %u\r\n", ina->config);
    PRINTF("CURRENT = %.2f\r\n", INA260_CURRENT_FORMAT(ina->current));
    PRINTF("VOLTAGE = %.3f\r\n", INA260_VOLTAGE_FORMAT(ina->voltage));
    PRINTF("POWER = %.2f\r\n", INA260_POWER_FORMAT(ina->power));
}

static void ina260_restore(void)
{
    uint32_t cpu_clock = CLOCK_GetCpuClkFreq();

    IOMUXC_SetPinMux(IOMUXC_GPIO_AD_B1_00_GPIO1_IO16, 0U);
    IOMUXC_SetPinMux(IOMUXC_GPIO_AD_B1_01_GPIO1_IO17, 0U);
    IOMUXC_SetPinConfig(IOMUXC_GPIO_AD_B1_00_GPIO1_IO16, 0x10B0U);
    IOMUXC_SetPinConfig(IOMUXC_GPIO_AD_B1_01_GPIO1_IO17, 0x10B0U);

    gpio_pin_config_t scl_config = {kGPIO_DigitalOutput, 0, kGPIO_NoIntmode};
    gpio_pin_config_t sda_config = {kGPIO_DigitalOutput, 0, kGPIO_NoIntmode};

    GPIO_PinInit(GPIO1, 16U, &scl_config);
    GPIO_PinInit(GPIO1, 17U, &sda_config);

    for (uint8_t i = 0; i < 9; i++)
    {
        GPIO_PinWrite(GPIO1, 16U, 0U);
        SDK_DelayAtLeastUs(10, cpu_clock);
        GPIO_PinWrite(GPIO1, 16U, 1U);
        SDK_DelayAtLeastUs(10, cpu_clock);
    }

    GPIO_PinWrite(GPIO1, 16U, 0U);
    GPIO_PinWrite(GPIO1, 17U, 1U);
    SDK_DelayAtLeastUs(10, cpu_clock);
    GPIO_PinWrite(GPIO1, 16U, 1U);
    SDK_DelayAtLeastUs(10, cpu_clock);
    GPIO_PinWrite(GPIO1, 16U, 0U);
    SDK_DelayAtLeastUs(10, cpu_clock);
    GPIO_PinWrite(GPIO1, 17U, 0U);
    SDK_DelayAtLeastUs(10, cpu_clock);
    GPIO_PinWrite(GPIO1, 16U, 1U);
    SDK_DelayAtLeastUs(10, cpu_clock);

    IOMUXC_SetPinMux(IOMUXC_GPIO_AD_B1_00_LPI2C1_SCL, 1U);
    IOMUXC_SetPinMux(IOMUXC_GPIO_AD_B1_01_LPI2C1_SDA, 1U);
    IOMUXC_SetPinConfig(IOMUXC_GPIO_AD_B1_00_LPI2C1_SCL, 0x18B0U);
    IOMUXC_SetPinConfig(IOMUXC_GPIO_AD_B1_01_LPI2C1_SDA, 0x18B0U);
}

static void ina260_reinit(uint8_t err)
{
    LPI2C_RTOS_Deinit(&master_rtos_handle);
    if (err > 1)
        ina260_restore();
    ina260_init();
}

void ina260_init(void)
{
    status_t status;
    lpi2c_master_config_t master_config;

    LPI2C_MasterGetDefaultConfig(&master_config);
    status = LPI2C_RTOS_Init(&master_rtos_handle, LPI2C1_PERIPHERAL, &master_config, LPI2C1_CLOCK_FREQ);
    if (status != kStatus_Success)
    {
        PRINTF("LPI2C master: Error initializing LPI2C!\r\n");
        vTaskSuspend(NULL);
    }
}

void ina260_routine(void)
{
    ina_struct_t ina_temp;
    ina_status_t ina_stat = INA260_STAT_CHECK;
    int batt_error, load_error;
    uint8_t timer_check;

    memset(&ina_temp, 0, sizeof(ina_struct_t));

#ifdef DEBUG_READ
    DELAY_MS(2000);
    uint16_t data[8];
    uint16_t regs[8] = {
            0x00, 0x01, 0x02, 0x03, 0x06, 0x07, 0xFE, 0xFF
    };

    memset(data, 0xFFFF, sizeof(data));
    for (int i = 0; i < 8; i++)
    {
        ina260_read_register(regs[i], &data[i]);
        PRINTF("[0x%02X] = 0x%04X\r\n", regs[i], data[i]);
    }
#endif

    while (1)
    {
        switch (ina_stat) {
        case INA260_STAT_CHECK:
            timer_check = 0;
            batt_error = ina260_is_batt_configured();
            switch (batt_error) {
            case 1:
                ina_stat = INA260_STAT_CONFIG;
                break;
            case 0:
                ina_stat = INA260_STAT_DATA;
                break;
            default:
                ina_stat = INA260_STAT_PROC;
            }
            load_error = ina260_is_load_configured();
            switch (load_error) {
            case 1:
                load_error = ina260_load_config();
                break;
            }
            break;
        case INA260_STAT_CONFIG:
            batt_error = ina260_batt_config();
            switch (batt_error) {
            case 0:
                ina_stat = INA260_STAT_DATA;
                DELAY_MS(INA260_ROUTINE_DELAY);
                break;
            default:
                ina_stat = INA260_STAT_PROC;
            }
            break;
        case INA260_STAT_DATA:
            batt_error = ina260_batt_monitor(&ina_temp);
            switch (batt_error) {
            default:
                ina_stat = INA260_STAT_PROC;
            }
            load_error = ina260_load_monitor(&ina_temp);
            break;
        case INA260_STAT_PROC:
            switch (batt_error) {
            case 0:
                ina260_process(&ina_temp);
                break;
            default:
                ina260_set_err(&ina_temp);
            }

            if (load_error != 0)
                ina260_set_load_err(&ina_temp);

            ina_temp.batt_error = ina_batt_err;
            ina_temp.load_error = ina_load_err;

            WriterLock(ina260_lock);
            ina = ina_temp;
            WriterUnlock(ina260_lock);

            if (timer_check > INA260_CHECK_TIMEOUT)
            {
                ina_stat = INA260_STAT_CHECK;
            }
            else
            {
                ina_stat = INA260_STAT_DATA;
                DELAY_MS(INA260_ROUTINE_DELAY);
            }
            timer_check++;
            break;
        }
    }
}
