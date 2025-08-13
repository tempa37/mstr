#ifndef _CHARGER_H_
#define _CHARGER_H_

#include "settings.h"

#define CHARGER_IBAT_FULL           (0.1)
#define CHARGER_VBAT_LIM            (2500)
#define CHARGER_VBAT_UPPER          (3350)

#define CHARGER_IBAT_FULL_ATTEMPTS  10
#define CHARGER_BAT_ERR_ATTEMPTS    10

typedef struct ina_data_struct {
    uint16_t conf;
    uint16_t voltage;
    uint16_t current;
    uint16_t power;
} ina_data_t;

typedef struct bq_data_struct {
    uint16_t status;
    uint16_t balance;
    uint16_t cell_volt[10];
    uint16_t voltage;
    uint16_t current;
    uint16_t ship_mode;
} bq_data_t;

typedef struct {
    struct {
        uint16_t curr_x[2]; // chip measurement
        uint16_t curr_y[2]; // actual value
    } bq;
    struct {
        uint16_t curr_x[2]; // chip measurement
        uint16_t curr_y[2]; // actual value
        uint16_t volt_x[2]; // chip measurement
        uint16_t volt_y[2]; // actual value
    } ina;
} charger_calibr_t;

typedef struct charger_data_struct {
    ina_data_t ina;
    bq_data_t bq;
    uint16_t capacity;
    uint16_t soc;
    uint16_t soc_addr;
    uint16_t error;
    uint16_t version;
    uint16_t bq_curr_raw;
    charger_calibr_t cal;
} charger_data_t;

typedef struct charger_stat_struct {
    bool charge;
    bool is_full;
    bool battery;
    bool power;
    bool error;
} charger_stat_t;

typedef enum charger_source_enum {
    CHARGER_SOURCE_BATT,
    CHARGER_SOURCE_INPUT
} charger_source_t;

typedef enum charger_mode_enum {
    CHARGER_MODE_DISCHARGE,
    CHARGER_MODE_CHARGING,
    CHARGER_MODE_CHARGED,
    CHARGER_MODE_NOBATT,
    CHARGER_MODE_FAULT
} charger_mode_t;

typedef struct charger_info_struct {
    charger_source_t source;
    charger_mode_t mode;
    uint16_t level;
} charger_info_t;

typedef struct charger_struct {
    charger_data_t data;
    charger_stat_t stat;
    charger_info_t info;
    bool bq_calibr_active;
    bool ina_calibr_active;
    uint16_t calibr_val[12];
    bool update_active;
} charger_struct_t;

extern charger_struct_t charger;

void charger_routine(void);
double charger_calc_voltage(uint16_t val, charger_calibr_t cal);
double charger_calc_current(int16_t val, charger_calibr_t cal);

#endif /* _CHARGER_H_ */
