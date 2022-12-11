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
#include "ltc4162.h"
#include "read_write_lock.h"

lpi2c_rtos_handle_t master_rtos_handle;
ltc_data_t ltc_data;
ltc_error_t ltc_error;
extern ReadWriteLock_t *ltc4162_lock;

static void ltc4162_reinit(void);

static status_t i2c_read_word(uint8_t addr, uint16_t *data)
{
    lpi2c_master_transfer_t xfer;
    uint8_t buff[2];
    status_t status;

    memset(&xfer, 0, sizeof(xfer));
    xfer.slaveAddress = LTC4162_ADDR;
    xfer.direction = kLPI2C_Read;
    xfer.subaddress = (uint32_t)addr;
    xfer.subaddressSize = 1;
    xfer.data = buff;
    xfer.dataSize = 2;
    xfer.flags = kLPI2C_TransferDefaultFlag;

    status = LPI2C_RTOS_Transfer(&master_rtos_handle, &xfer);
    if (status == kStatus_Success)
    {
        *data = (uint16_t)((buff[1] << 8) | buff[0]);
    }

    return status;
}

static status_t i2c_write_word(uint8_t addr, uint16_t data)
{
    lpi2c_master_transfer_t xfer;
    uint8_t buff[2];
    status_t status;

    buff[0] = (uint8_t)(data & 0x00FF);
    buff[1] = (uint8_t)((data & 0xFF00) >> 8);

    memset(&xfer, 0, sizeof(xfer));
    xfer.slaveAddress = LTC4162_ADDR;
    xfer.direction = kLPI2C_Write;
    xfer.subaddress = (uint32_t)addr;
    xfer.subaddressSize = 1;
    xfer.data = buff;
    xfer.dataSize = 2;
    xfer.flags = kLPI2C_TransferDefaultFlag;

    status = LPI2C_RTOS_Transfer(&master_rtos_handle, &xfer);
    return status;
}

static status_t ltc4162_read_register(uint16_t reg, uint16_t *data)
{
    status_t status;
    uint8_t cmd = (uint8_t)(reg & 0xFF);

    status = i2c_read_word(cmd, data);
    switch (status) {
    case kStatus_LPI2C_Busy:
    case kStatus_LPI2C_ArbitrationLost:
    case kStatus_LPI2C_Timeout:
        ltc4162_reinit();
        break;
    }
    return status;
}

static status_t ltc4162_write_register(uint16_t reg, uint16_t data)
{
    status_t status;
    uint8_t cmd = (uint8_t)(reg & 0xFF);

    status = i2c_write_word(cmd, data);
    switch (status) {
    case kStatus_LPI2C_Busy:
    case kStatus_LPI2C_ArbitrationLost:
    case kStatus_LPI2C_Timeout:
        ltc4162_reinit();
        break;
    }
    return status;
}

static void ltc4162_error_init(void)
{
    ltc_error.local_cnt = 0;
}

static void ltc4162_error_inc(status_t status)
{
    if (status == kStatus_Success)
    {
        ltc_error.glob_stat = 0;
        ltc_error.glob_cnt = 0;
    }
    else
    {
        ltc_error.local_cnt++;
        if (ltc_error.glob_cnt++ > LTC4162_ERROR_MAX)
            ltc_error.glob_stat = 1;
    }
}

static int ltc4162_error_sum(void)
{
    if (ltc_error.local_cnt > 0)
        return -1;

    return 0;
}

static int ltc4162_config(void)
{
    status_t status;

    ltc4162_error_init();

    status = ltc4162_write_register(LTC4162_CONFIG_BITS_REG,
                                    (1u << LTC4162_TELEMETRY_SPEED_OFFSET) |
                                    (1u << LTC4162_FORCE_TELEMETRY_ON_OFFSET));
    ltc4162_error_inc(status);

    status = ltc4162_write_register(LTC4162_CHARGER_CONFIG_BITS_REG,
                                    (0u << LTC4162_EN_JEITA_OFFSET));
    ltc4162_error_inc(status);

    status = ltc4162_write_register(LTC4162_VCHARGE_SETTING_REG,
                                    LTC4162_VCHARGE_SETTING_ENUM_VCHARGE_LIFEPO4_3P4V);
    ltc4162_error_inc(status);

    return ltc4162_error_sum();
}

static int ltc4162_is_configured(void)
{
    status_t status;
    uint16_t data;
    uint16_t result;

    ltc4162_error_init();

    result = (1u << LTC4162_TELEMETRY_SPEED_OFFSET) | (1u << LTC4162_FORCE_TELEMETRY_ON_OFFSET);
    status = ltc4162_read_register(LTC4162_CONFIG_BITS_REG, &data);
    if (status == kStatus_Success)
        if (data != result)
            return 1;
    ltc4162_error_inc(status);

    result = (0u << LTC4162_EN_JEITA_OFFSET);
    status = ltc4162_read_register(LTC4162_CHARGER_CONFIG_BITS_REG, &data);
    if (status == kStatus_Success)
        if (data != result)
            return 1;
    ltc4162_error_inc(status);

    result = LTC4162_VCHARGE_SETTING_ENUM_VCHARGE_LIFEPO4_3P4V;
    status = ltc4162_read_register(LTC4162_VCHARGE_SETTING_REG, &data);
    if (status == kStatus_Success)
        if (data != result)
            return 1;
    ltc4162_error_inc(status);

    return ltc4162_error_sum();
}

static void ltc4162_validate_temperature(ltc_data_t *ltc)
{
    float temp;
    uint16_t data;

    data = ltc->config_bits;

    temp = LTC4162_NTCS0402E3103FLT_I2R(ltc->thermistor_voltage);
    if (temp > LTC4162_TEMP_CHARGE_OFF)
    {
        if (!(data & LTC4162_SUSPEND_CHARGER_MASK))
        {
            data |= (1u << LTC4162_SUSPEND_CHARGER_OFFSET);
            ltc4162_write_register(LTC4162_CONFIG_BITS_REG, data);
        }
    }
    else if (temp < LTC4162_TEMP_CHARGE_ON)
    {
        if (data & LTC4162_SUSPEND_CHARGER_MASK)
        {
            data &= ~LTC4162_SUSPEND_CHARGER_MASK;
            ltc4162_write_register(LTC4162_CONFIG_BITS_REG, data);
        }
    }
}

static int ltc4162_monitor(ltc_data_t *ltc)
{
    status_t status;
    ltc_data_t ltc_temp;

    memset(&ltc_temp, 0, sizeof(ltc_data_t));
    ltc4162_error_init();

    status = ltc4162_read_register(LTC4162_CHARGER_STATE_REG, &ltc_temp.charger_state);
    ltc4162_error_inc(status);

    status = ltc4162_read_register(LTC4162_CHARGE_STATUS_REG, &ltc_temp.charge_status);
    ltc4162_error_inc(status);

    status = ltc4162_read_register(LTC4162_SYSTEM_STATUS_REG, &ltc_temp.system_status);
    ltc4162_error_inc(status);

    status = ltc4162_read_register(LTC4162_VBAT_REG, &ltc_temp.vbat);
    ltc4162_error_inc(status);

    status = ltc4162_read_register(LTC4162_VIN_REG, &ltc_temp.vin);
    ltc4162_error_inc(status);

    status = ltc4162_read_register(LTC4162_VOUT_REG, &ltc_temp.vout);
    ltc4162_error_inc(status);

    status = ltc4162_read_register(LTC4162_IBAT_REG, &ltc_temp.ibat);
    ltc4162_error_inc(status);

    status = ltc4162_read_register(LTC4162_IIN_REG, &ltc_temp.iin);
    ltc4162_error_inc(status);

    status = ltc4162_read_register(LTC4162_DIE_TEMP_REG, &ltc_temp.die_temp);
    ltc4162_error_inc(status);

    status = ltc4162_read_register(LTC4162_THERMISTOR_VOLTAGE_REG, &ltc_temp.thermistor_voltage);
    ltc4162_error_inc(status);

    status = ltc4162_read_register(LTC4162_CHEM_CELLS_REG, &ltc_temp.chem_cells);
    ltc4162_error_inc(status);

    status = ltc4162_read_register(LTC4162_CONFIG_BITS_REG, &ltc_temp.config_bits);
    ltc4162_error_inc(status);

    if (ltc4162_error_sum() != 0)
        return -1;

    WriterLock(ltc4162_lock);
    *ltc = ltc_temp;
    WriterUnlock(ltc4162_lock);

    return 0;
}

static void ltc4162_print(ltc_data_t ltc)
{
    PRINTF("CHARGER_STATE = %u\r\n", ltc.charger_state);
    PRINTF("CHARGE_STATUS = %u\r\n", ltc.charge_status);
    PRINTF("SYSTEM_STATUS = %u\r\n", ltc.system_status);
    PRINTF("VBAT = %.2f\r\n", LTC4162_VBAT_FORMAT_I2R(ltc.vbat));
    PRINTF("VIN = %.2f\r\n", LTC4162_VIN_FORMAT_I2R(ltc.vin));
    PRINTF("VOUT = %.2f\r\n", LTC4162_VOUT_FORMAT_I2R(ltc.vout));
    PRINTF("IBAT = %.2f\r\n", LTC4162_IBAT_FORMAT_I2R(ltc.ibat));
    PRINTF("IIN = %.2f\r\n", LTC4162_IIN_FORMAT_I2R(ltc.iin));
    PRINTF("DIE_TEMP = %.2f\r\n", LTC4162_DIE_TEMP_FORMAT_I2R(ltc.die_temp));
    PRINTF("THERMISTOR_VOLTAGE = %.2f\r\n", LTC4162_NTCS0402E3103FLT_I2R(ltc.thermistor_voltage));
    PRINTF("CHEM_CELLS = %u\r\n", ltc.chem_cells);
    PRINTF("CONFIG_BITS = %u\r\n", ltc.config_bits);
}

static void ltc4162_restore(void)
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

static void ltc4162_reinit(void)
{
    LPI2C_RTOS_Deinit(&master_rtos_handle);
    ltc4162_restore();
    ltc4162_init();
}

void ltc4162_init(void)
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

void ltc4162_routine(void)
{
    ltc_status_t ltc_stat = LTC4162_STAT_CHECK;
    int error;

    while (1)
    {
        switch (ltc_stat) {
        case LTC4162_STAT_CHECK:
            error = ltc4162_is_configured();
            switch (error) {
            case 0:
                ltc_stat = LTC4162_STAT_DATA;
                break;
            case 1:
                ltc_stat = LTC4162_STAT_CONFIG;
                break;
            default:
                PRINTF("LTC4162_STAT_CHECK\r\n");
                break;
            }
            break;
        case LTC4162_STAT_CONFIG:
            error = ltc4162_config();
            if (error == 0)
                ltc_stat = LTC4162_STAT_DATA;
            else
                PRINTF("LTC4162_STAT_CONFIG\r\n");
            break;
        case LTC4162_STAT_DATA:
            error = ltc4162_monitor(&ltc_data);
            if (error == 0)
                ltc_stat = LTC4162_STAT_CHECK;
            else
                PRINTF("LTC4162_STAT_DATA\r\n");
            break;
        }

        DELAY_MS(300);
    }
}
