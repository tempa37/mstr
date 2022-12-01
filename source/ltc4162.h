#ifndef _LTC4162_H_
#define _LTC4162_H_

#include "task.h"
#include "LTC4162-FAD_formats.h"
#include "LTC4162-FAD_reg_defs.h"

#define LTC4162_STACKSIZE   1000

#define LTC4162_ADDR        0x68

#define LPI2C1_PERIPHERAL   LPI2C1
#define LPI2C1_CLOCK_FREQ   60000000UL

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
} ltc_data_t;

extern ltc_data_t ltc_data;

void ltc4162_init(void);
void ltc4162_routine(void);

#endif /* _LTC4162_H_ */
