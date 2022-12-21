#ifndef _ADC_CHANNEL_H_
#define _ADC_CHANNEL_H_

#include "task.h"

#define ADC_CHANNEL_STACKSIZE       1000

#define ADC_U_CHANNEL               2U
#define ADC_I_CHANNEL               3U

#define DELAY_MS(x)                 (vTaskDelay(pdMS_TO_TICKS(x)))

typedef struct adc_data_struct {
    float voltage;
    float current;
} adc_data_t;

void adc_channel_init(void);
void adc_channel_routine(void);

extern adc_data_t adc_data;

#endif /* _ADC_CHANNEL_H_ */
