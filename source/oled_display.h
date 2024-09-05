#ifndef _OLED_DISPLAY_H_
#define _OLED_DISPLAY_H_

#include "fsl_gpio.h"
#include "task.h"

#define OLED_DISPLAY_STACKSIZE  1000

#define SET     1
#define RESET   0

#define OLED_RESET(x)   (GPIO_WritePinOutput(GPIO3, 17U, x))
#define OLED_DATA(x)    (GPIO_WritePinOutput(GPIO3, 16U, x))

#define OLED_WIDTH      128
#define OLED_HEIGHT     128

#define OLED_SLEEP_ON   0xAE
#define OLED_SLEEP_OFF  0xAF

#define DELAY_MS(x)     (vTaskDelay(pdMS_TO_TICKS(x)))

enum reg_type { REG_CMD, REG_DATA };

typedef struct oled_write {
    enum reg_type reg;
    uint8_t *data;
    size_t data_size;
} oled_write_t;

void oled_display_routine(void);
void oled_display_init(void);
void oled_display_shutdown(void);
void oled_display_update(void);

#endif /* _OLED_DISPLAY_H_ */
