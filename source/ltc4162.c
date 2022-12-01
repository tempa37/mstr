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
#include "fsl_lpi2c_freertos.h"
#include "ltc4162.h"
#include "read_write_lock.h"

lpi2c_rtos_handle_t master_rtos_handle;
ltc_data_t ltc_data;
extern ReadWriteLock_t *ltc4162_lock;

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
    return status;
}

static status_t ltc4162_write_register(uint16_t reg, uint16_t data)
{
    status_t status;
    uint8_t cmd = (uint8_t)(reg & 0xFF);

    status = i2c_write_word(cmd, data);
    return status;
}

static void ltc4162_config(void)
{
    ltc4162_write_register(LTC4162_CONFIG_BITS_REG,
                            (1u << LTC4162_TELEMETRY_SPEED_OFFSET) |
                            (1u << LTC4162_FORCE_TELEMETRY_ON_OFFSET));
}

static bool ltc4162_is_configured(void)
{
    uint16_t data = 0;

    ltc4162_read_register(LTC4162_CONFIG_BITS_REG, &data);
    if (data & 0x0C)
        return true;

    return false;
}

static void ltc4162_monitor(ltc_data_t *ltc)
{
    ltc_data_t ltc_temp;
    memset(&ltc_temp, 0, sizeof(ltc_data_t));

    ltc4162_read_register(LTC4162_CHARGER_STATE_REG, &ltc_temp.charger_state);
    ltc4162_read_register(LTC4162_CHARGE_STATUS_REG, &ltc_temp.charge_status);
    ltc4162_read_register(LTC4162_SYSTEM_STATUS_REG, &ltc_temp.system_status);
    ltc4162_read_register(LTC4162_VBAT_REG, &ltc_temp.vbat);
    ltc4162_read_register(LTC4162_VIN_REG, &ltc_temp.vin);
    ltc4162_read_register(LTC4162_VOUT_REG, &ltc_temp.vout);
    ltc4162_read_register(LTC4162_IBAT_REG, &ltc_temp.ibat);
    ltc4162_read_register(LTC4162_IIN_REG, &ltc_temp.iin);
    ltc4162_read_register(LTC4162_DIE_TEMP_REG, &ltc_temp.die_temp);
    ltc4162_read_register(LTC4162_THERMISTOR_VOLTAGE_REG, &ltc_temp.thermistor_voltage);
    ltc4162_read_register(LTC4162_CHEM_CELLS_REG, &ltc_temp.chem_cells);

    WriterLock(ltc4162_lock);
    *ltc = ltc_temp;
    WriterUnlock(ltc4162_lock);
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
    ltc4162_config();

    while (1)
    {
        if (!ltc4162_is_configured())
            ltc4162_config();

        ltc4162_monitor(&ltc_data);
        DELAY_MS(1000);
    }
}
