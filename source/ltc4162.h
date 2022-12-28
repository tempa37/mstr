#ifndef _LTC4162_H_
#define _LTC4162_H_

#include "task.h"
#include "LTC4162-FAD_formats.h"
#include "LTC4162-FAD_reg_defs.h"

#define LTC4162_STACKSIZE   1000

#define LTC4162_ADDR        0x68

#define LPI2C1_PERIPHERAL   LPI2C1
#define LPI2C1_CLOCK_FREQ   60000000UL

#define LTC4162_TEMP_CHARGE_OFF     (60.0)
#define LTC4162_TEMP_CHARGE_ON      (50.0)

#define LTC4162_IBAT_CHARGE_FULL    (0.2)

#define LTC4162_ERROR_MAX           10
#define LTC4162_I2C_TRY_MAX         5
#define LTC4162_TIMES_ASEC          10
#define LTC4162_INTERVAL_TIMEOUT    2000

#define LTC4162_DEF_CAPACITY        (24000.0)

#define DELAY_MS(x)         (vTaskDelay(pdMS_TO_TICKS(x)))

typedef struct ltc_data_struct {
    uint16_t charger_state;
    uint16_t charge_status;
    uint16_t system_status;
    uint16_t vbat;
    uint16_t vin;
    uint16_t vout;
    uint16_t ibat;
    uint16_t iin;
    uint16_t die_temp;
    uint16_t thermistor_voltage;
    uint16_t chem_cells;
    uint16_t config_bits;
} ltc_data_t;

typedef struct ltc_error_struct {
    uint32_t local_cnt;
    uint32_t glob_cnt;
    bool error;
} ltc_error_t;

typedef struct ltc_charge_struct {
    float capacity;
    uint8_t percent;
    bool charge;
    bool is_full;
    bool battery;
    bool power;
} ltc_charge_t;

typedef struct ltc_struct {
    ltc_data_t data;
    ltc_error_t error;
    ltc_charge_t charge;
} ltc_struct_t;

typedef enum ltc_status_enum {
    LTC4162_STAT_CHECK,
    LTC4162_STAT_CONFIG,
    LTC4162_STAT_DATA,
    LTC4162_STAT_PROC
} ltc_status_t;

extern ltc_struct_t ltc;

void ltc4162_init(void);
void ltc4162_routine(void);

#endif /* _LTC4162_H_ */
