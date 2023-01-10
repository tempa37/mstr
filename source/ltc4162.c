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
#include "settings.h"

//#define DEBUG_READ

lpi2c_rtos_handle_t master_rtos_handle;
ltc_struct_t ltc;
ltc_error_t ltc_err;
extern ReadWriteLock_t *ltc4162_lock;
extern volatile uint64_t global_tick_counter;

static void ltc4162_reinit(uint8_t err);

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
    uint8_t err = 0;

    while (err++ < LTC4162_I2C_TRY_MAX)
    {
        status = i2c_read_word(cmd, data);
        switch (status) {
        case kStatus_Success:
            return status;
            break;
        case kStatus_LPI2C_Busy:
        case kStatus_LPI2C_ArbitrationLost:
        case kStatus_LPI2C_Timeout:
            ltc4162_reinit(err);
            break;
        }
    }
    return status;
}

static status_t ltc4162_write_register(uint16_t reg, uint16_t data)
{
    status_t status;
    uint8_t cmd = (uint8_t)(reg & 0xFF);
    uint8_t err = 0;

    while (err++ < LTC4162_I2C_TRY_MAX)
    {
        status = i2c_write_word(cmd, data);
        switch (status) {
        case kStatus_Success:
            return status;
            break;
        case kStatus_LPI2C_Busy:
        case kStatus_LPI2C_ArbitrationLost:
        case kStatus_LPI2C_Timeout:
            ltc4162_reinit(err);
            break;
        }
    }
    return status;
}

static void ltc4162_error_init(void)
{
    ltc_err.local_cnt = 0;
}

static void ltc4162_error_inc(status_t status)
{
    if (status == kStatus_Success)
    {
        ltc_err.error = false;
        ltc_err.glob_cnt = 0;
    }
    else
    {
        ltc_err.local_cnt++;
        if (ltc_err.glob_cnt++ > LTC4162_ERROR_MAX)
            ltc_err.error = true;
    }
}

static int ltc4162_error_sum(void)
{
    if (ltc_err.local_cnt > 0)
        return -1;

    return 0;
}

static int ltc4162_config(void)
{
    status_t status;

    ltc4162_error_init();
    // enable telemetry and fast speed
    status = ltc4162_write_register(LTC4162_CONFIG_BITS_REG,
                                    (1u << LTC4162_TELEMETRY_SPEED_OFFSET) |
                                    (1u << LTC4162_FORCE_TELEMETRY_ON_OFFSET));
    ltc4162_error_inc(status);
    // c_over_x_treshold applying ibat < 110mA
    status = ltc4162_write_register(LTC4162_C_OVER_X_THRESHOLD_REG,
                                    LTC4162_C_OVER_X_THRESHOLD_ENUM_C_OVER_3_3);
    ltc4162_error_inc(status);
    // disable jeita and enable c_over_x_term
    status = ltc4162_write_register(LTC4162_CHARGER_CONFIG_BITS_REG,
                                    (1u << LTC4162_EN_C_OVER_X_TERM_OFFSET) |
                                    (0u << LTC4162_EN_JEITA_OFFSET));
    ltc4162_error_inc(status);
    // set vcharge to 3.4125V
    status = ltc4162_write_register(LTC4162_VCHARGE_SETTING_REG,
                                    LTC4162_VCHARGE_SETTING_ENUM_VCHARGE_LIFEPO4_3P4V);
    ltc4162_error_inc(status);
    // disable max_cv_time
    status = ltc4162_write_register(LTC4162_MAX_CV_TIME_REG,
                                    LTC4162_MAX_CV_TIME_ENUM_CVTIMER_DISABLED);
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

    result = LTC4162_C_OVER_X_THRESHOLD_ENUM_C_OVER_3_3;
    status = ltc4162_read_register(LTC4162_C_OVER_X_THRESHOLD_REG, &data);
    if (status == kStatus_Success)
        if (data != result)
            return 1;
    ltc4162_error_inc(status);

    result = (1u << LTC4162_EN_C_OVER_X_TERM_OFFSET) | (0u << LTC4162_EN_JEITA_OFFSET);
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

    result = LTC4162_MAX_CV_TIME_ENUM_CVTIMER_DISABLED;
    status = ltc4162_read_register(LTC4162_MAX_CV_TIME_REG, &data);
    if (status == kStatus_Success)
        if (data != result)
            return 1;
    ltc4162_error_inc(status);

    return ltc4162_error_sum();
}

static int ltc4162_validate_temperature(ltc_struct_t *ltc)
{
    float temp;
    uint16_t data;
    status_t status = kStatus_Success;

    data = ltc->data.config_bits;
    ltc4162_error_init();

    temp = LTC4162_NTCS0402E3103FLT_I2R(ltc->data.thermistor_voltage);
    if (temp > LTC4162_TEMP_CHARGE_OFF)
    {
        if (!(data & LTC4162_SUSPEND_CHARGER_MASK))
        {
            data |= (1u << LTC4162_SUSPEND_CHARGER_OFFSET);
            status = ltc4162_write_register(LTC4162_CONFIG_BITS_REG, data);
        }
    }
    else if (temp < LTC4162_TEMP_CHARGE_ON)
    {
        if (data & LTC4162_SUSPEND_CHARGER_MASK)
        {
            data &= ~LTC4162_SUSPEND_CHARGER_MASK;
            status = ltc4162_write_register(LTC4162_CONFIG_BITS_REG, data);
        }
    }
    ltc4162_error_inc(status);

    return ltc4162_error_sum();
}

static int ltc4162_validate_charger(ltc_struct_t *ltc)
{
    float ibat;
    status_t status = kStatus_Success;
    uint16_t data;

    data = ltc->data.config_bits;
    ltc4162_error_init();

    ibat = LTC4162_IBAT_FORMAT_I2R(ltc->data.ibat);
    if (ibat < LTC4162_IBAT_CHARGE_FULL)
    {
        if (!(data & LTC4162_SUSPEND_CHARGER_MASK))
        {
            data |= (1u << LTC4162_SUSPEND_CHARGER_OFFSET);
            status = ltc4162_write_register(LTC4162_CONFIG_BITS_REG, data);
        }
    }
    ltc4162_error_inc(status);

    return ltc4162_error_sum();
}

static uint32_t ltc4162_get_interval(void)
{
    static uint64_t prev_time = 0;
    uint32_t interval;
    uint64_t curr_time;

    curr_time = global_tick_counter;
    if ((prev_time == 0) || ((curr_time - prev_time) > LTC4162_INTERVAL_TIMEOUT))
        interval = 0;
    else
        interval = (uint32_t)(curr_time - prev_time);

    prev_time = curr_time;
    return interval;
}

static int ltc4162_ibat_average(float *ibat)
{
    static float ibat_sum = 0;
    static uint8_t ibat_idx = 0;

    ibat_sum += *ibat;
    ibat_idx++;

    if (ibat_idx == 10)
    {
        *ibat = ibat_sum / 10.0;
        ibat_sum = 0;
        ibat_idx = 0;

        return 0;
    }

    return -1;
}

static int ltc4162_vbat_average(float *vbat)
{
    static float vbat_sum = 0;
    static uint8_t vbat_idx = 0;

    vbat_sum += *vbat;
    vbat_idx++;

    if (vbat_idx == 10)
    {
        *vbat = vbat_sum / 10.0;
        vbat_sum = 0;
        vbat_idx = 0;

        return 0;
    }

    return -1;
}

static void ltc4162_calc_charge_level(ltc_struct_t *ltc)
{
    float ibat;
    uint32_t interval;

    ibat = LTC4162_IBAT_FORMAT_I2R(ltc->data.ibat);
    if (ltc4162_ibat_average(&ibat) != 0)
        return;

    interval = ltc4162_get_interval();

    ltc->charge.capacity += ((ibat * interval) / 3600.0);
    if (ltc->charge.capacity > calibr.capacity)
        ltc->charge.capacity = calibr.capacity;
    else if (ltc->charge.capacity < 0)
        ltc->charge.capacity = 0;

    ltc->charge.percent = (uint8_t)((ltc->charge.capacity / calibr.capacity) * 100);
}

static void ltc4162_get_charger_state(ltc_struct_t *ltc)
{
    ltc->charge.battery = true;
    ltc->charge.is_full = false;
    ltc->charge.charge = false;
    ltc->charge.power = false;

    switch (ltc->data.charger_state) {
    case LTC4162_CHARGER_STATE_ENUM_BAT_MISSING_FAULT:
        ltc->charge.battery = false;
        break;
    case LTC4162_CHARGER_STATE_ENUM_C_OVER_X_TERM:
        ltc->charge.is_full = true;
        break;
    case LTC4162_CHARGER_STATE_ENUM_CC_CV_CHARGE:
    case LTC4162_CHARGER_STATE_ENUM_BATTERY_DETECTION:
        ltc->charge.charge = true;
        break;
    }

    if (ltc->charge.is_full && !calibr.is_active)
    {
        ltc->charge.capacity = calibr.capacity;
    }

    if ((LTC4162_VIN_FORMAT_I2R(ltc->data.vin) > 27.0) &&
            (LTC4162_IBAT_FORMAT_I2R(ltc->data.ibat) > -0.05))
    {
        ltc->charge.power = true;
    }
}

static uint8_t ltc4162_vbat_to_cap(float vbat)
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

static int ltc4162_set_initial_capacity(ltc_struct_t *ltc)
{
    static bool icap_flag = false;
    float vbat;

    if (!icap_flag)
    {
        vbat = LTC4162_VBAT_FORMAT_I2R(ltc->data.vbat);
        if (ltc4162_vbat_average(&vbat) != 0)
            return -1;
        icap_flag = true;
    }

    if (ltc->charge.capacity == 0.0)
    {
        if (calibr.is_active)
            ltc->charge.capacity = 0.1;
        else
            ltc->charge.capacity = (float)(calibr.capacity * ltc4162_vbat_to_cap(vbat) / 100.0);
    }

    return 0;
}

static int ltc4162_process(ltc_struct_t *ltc)
{
    static bool cflag = false;

    if (ltc4162_set_initial_capacity(ltc) == 0)
        ltc4162_calc_charge_level(ltc);
    ltc4162_get_charger_state(ltc);
    ltc4162_validate_temperature(ltc);

    if (ltc->charge.is_full && calibr.is_active && !cflag)
    {
        cflag = true;
        calibr.is_active = false;
        calibr.capacity = ltc->charge.capacity;
        settings_calibr_save(&calibr);
    }

    return 0;
}

static int ltc4162_monitor(ltc_struct_t *ltc)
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

    ltc->data = ltc_temp;

    return 0;
}

static void ltc4162_print(ltc_struct_t *ltc)
{
    PRINTF("CHARGER_STATE = %u\r\n", ltc->data.charger_state);
    PRINTF("CHARGE_STATUS = %u\r\n", ltc->data.charge_status);
    PRINTF("SYSTEM_STATUS = %u\r\n", ltc->data.system_status);
    PRINTF("VBAT = %.2f\r\n", LTC4162_VBAT_FORMAT_I2R(ltc->data.vbat));
    PRINTF("VIN = %.2f\r\n", LTC4162_VIN_FORMAT_I2R(ltc->data.vin));
    PRINTF("VOUT = %.2f\r\n", LTC4162_VOUT_FORMAT_I2R(ltc->data.vout));
    PRINTF("IBAT = %.2f\r\n", LTC4162_IBAT_FORMAT_I2R(ltc->data.ibat));
    PRINTF("IIN = %.2f\r\n", LTC4162_IIN_FORMAT_I2R(ltc->data.iin));
    PRINTF("DIE_TEMP = %.2f\r\n", LTC4162_DIE_TEMP_FORMAT_I2R(ltc->data.die_temp));
    PRINTF("THERMISTOR_VOLTAGE = %.2f\r\n", LTC4162_NTCS0402E3103FLT_I2R(ltc->data.thermistor_voltage));
    PRINTF("CHEM_CELLS = %u\r\n", ltc->data.chem_cells);
    PRINTF("CONFIG_BITS = %u\r\n", ltc->data.config_bits);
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

static void ltc4162_reinit(uint8_t err)
{
    LPI2C_RTOS_Deinit(&master_rtos_handle);
    if (err > 1)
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
    ltc_struct_t ltc_temp;
    ltc_status_t ltc_stat = LTC4162_STAT_CHECK;
    int error;
    uint8_t timer_check;

    memset(&ltc_temp, 0, sizeof(ltc_struct_t));

#ifdef DEBUG_READ
    DELAY_MS(2000);
    uint16_t data[66];
    uint16_t regs[66] = {
            0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A,
            0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10, 0x11, 0x14, 0x15, 0x16,
            0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F, 0x20, 0x21, 0x22,
            0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x2B, 0x2E,
            0x30, 0x31, 0x32, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3A,
            0x3B, 0x3C, 0x3D, 0x3E, 0x3F, 0x40, 0x41, 0x42, 0x43, 0x44,
            0x45, 0x46, 0x47, 0x48, 0x4A, 0x4B
    };

    memset(data, 0xFFFF, sizeof(data));
    for (int i = 0; i < 66; i++)
    {
        ltc4162_read_register(regs[i], &data[i]);
        PRINTF("[0x%02X] = %u\r\n", regs[i], data[i]);
    }
#endif

    while (1)
    {
        switch (ltc_stat) {
        case LTC4162_STAT_CHECK:
            timer_check = 0;
            error = ltc4162_is_configured();
            switch (error) {
            case 1:
                ltc_stat = LTC4162_STAT_CONFIG;
                break;
            case 0:
                ltc_stat = LTC4162_STAT_DATA;
                break;
            default:
                ltc_stat = LTC4162_STAT_PROC;
            }
            break;
        case LTC4162_STAT_CONFIG:
            error = ltc4162_config();
            switch (error) {
            case 0:
                ltc_stat = LTC4162_STAT_DATA;
                break;
            default:
                ltc_stat = LTC4162_STAT_PROC;
            }
            break;
        case LTC4162_STAT_DATA:
            error = ltc4162_monitor(&ltc_temp);
            switch (error) {
            default:
                ltc_stat = LTC4162_STAT_PROC;
            }
            break;
        case LTC4162_STAT_PROC:
            if (error == 0)
                ltc4162_process(&ltc_temp);
            ltc_temp.error = ltc_err;

            WriterLock(ltc4162_lock);
            ltc = ltc_temp;
            WriterUnlock(ltc4162_lock);

            if (timer_check > LTC4162_TIMES_ASEC)
            {
                ltc_stat = LTC4162_STAT_CHECK;
            }
            else
            {
                ltc_stat = LTC4162_STAT_DATA;
                DELAY_MS(1000 / LTC4162_TIMES_ASEC);
            }
            timer_check++;
            break;
        }
    }
}
