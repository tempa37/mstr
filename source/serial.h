#ifndef _SERIAL_H_
#define _SERIAL_H_

#include "fsl_gpio.h"
#include "task.h"

#define SERIAL_STACKSIZE    1000

#define INPUT           0U
#define OUTPUT          1U

#define RS485(x)        (GPIO_WritePinOutput(GPIO1, 14U, x))
#define RS485(x)        (GPIO_WritePinOutput(GPIO1, 14U, x))

#define DELAY_MS(x)     (vTaskDelay(pdMS_TO_TICKS(x)))

void serial_routine(void);
void serial_init(void);

#endif /* _SERIAL_H_ */
