#ifndef _INA260_H_
#define _INA260_H_

#include "task.h"

#define INA260_STACKSIZE   1000

#define INA260_BATT_ADDR    0x40
#define INA260_LOAD_ADDR    0x45

#define INA260_CONFIG_REG   0x00
#define INA260_CURRENT_REG  0x01
#define INA260_VOLTAGE_REG  0x02
#define INA260_POWER_REG    0x03

#define INA260_CONFIG_DEFAULT   0x6127

#define INA260_CONF_READ_ONLY   (6 << 12)
#define INA260_CONF_AVG_64      (3 << 9)
#define INA260_CONF_VBUSCT_1MS  (4 << 6)
#define INA260_CONF_VBUSCT_4MS  (6 << 6)
#define INA260_CONF_ISHCT_4MS   (6 << 3)
#define INA260_CONF_ISHCT_8MS   (7 << 3)
#define INA260_CONF_MODE_ALL    (7 << 0)

#define INA260_CELL_NUM             7
#define INA260_CURR_VOLT_LSB        1.25
#define INA260_POWER_LSB            10.0
#define INA260_CURRENT_FORMAT(x)    ((double)(INA260_CURR_VOLT_LSB * (int16_t)(x)) / 1000.0)
#define INA260_VOLTAGE_FORMAT(x)    ((double)(INA260_CURR_VOLT_LSB * (uint16_t)(x)) / 1000.0)
#define INA260_VOLT_BATT_FORMAT(x)  ((double)(INA260_CURR_VOLT_LSB * (uint16_t)(x)) / 1000.0 / INA260_CELL_NUM)
#define INA260_POWER_FORMAT(x)      ((double)(INA260_POWER_LSB * (uint16_t)(x)) / 1000.0)

#define LPI2C1_PERIPHERAL   LPI2C1
#define LPI2C1_CLOCK_FREQ   60000000UL

#define INA260_IBAT_CHARGE_FULL     (0.1)
#define INA260_IBAT_ERROR           (0.002)

#define INA260_ERROR_MAX            10
#define INA260_I2C_TRY_MAX          5
#define INA260_INTERVAL_TIMEOUT     2000
#define INA260_CHECK_TIMEOUT        10
#define INA260_ROUTINE_DELAY        600

#define INA260_DEF_CAPACITY        (24000.0)

#define DELAY_MS(x)         (vTaskDelay(pdMS_TO_TICKS(x)))

typedef struct ina_data_struct {
    uint16_t config;
    uint16_t current;
    uint16_t voltage;
    uint16_t power;
} ina_data_t;

typedef struct ina_error_struct {
    uint32_t local_cnt;
    uint32_t glob_cnt;
    bool error;
} ina_error_t;

typedef struct ina_charge_struct {
    float capacity;
    uint8_t percent;
    bool charge;
    bool is_full;
    bool battery;
    bool power;
} ina_charge_t;

typedef enum ina_source_enum {
    INA260_SOURCE_BATT,
    INA260_SOURCE_INPUT
} ina_source_t;

typedef enum ina_mode_enum {
    INA260_MODE_DISCHARGE,
    INA260_MODE_CHARGING,
    INA260_MODE_CHARGED,
    INA260_MODE_NOBATT,
    INA260_MODE_FAULT
} ina_mode_t;

typedef struct ina_info_struct {
    ina_source_t source;
    ina_mode_t mode;
    uint16_t level;
} ina_info_t;

typedef struct ina_struct {
    ina_data_t batt_data;
    ina_data_t load_data;
    ina_error_t batt_error;
    ina_error_t load_error;
    ina_charge_t charge;
    ina_info_t info;
} ina_struct_t;

typedef enum ina_status_enum {
    INA260_STAT_CHECK,
    INA260_STAT_CONFIG,
    INA260_STAT_DATA,
    INA260_STAT_PROC
} ina_status_t;

extern ina_struct_t ina;

void ina260_init(void);
void ina260_routine(void);

#endif /* _INA260_H_ */
