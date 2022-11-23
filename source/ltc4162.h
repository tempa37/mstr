#ifndef _LTC4162_H_
#define _LTC4162_H_

#include "fsl_gpio.h"
#include "task.h"

#define LTC4162_STACKSIZE    1000

#define DELAY_MS(x)     (vTaskDelay(pdMS_TO_TICKS(x)))

#endif /* _LTC4162_H_ */
