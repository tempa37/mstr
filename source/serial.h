#ifndef _SERIAL_H_
#define _SERIAL_H_

#include "fsl_gpio.h"
#include "fsl_lpuart.h"
#include "task.h"

#define SERIAL_STACKSIZE        1000
#define DELAY_MS(x)             (vTaskDelay(pdMS_TO_TICKS(x)))

#define INPUT                   0U
#define OUTPUT                  1U

#define RS1                     0
#define RS2                     1

#define RS485(port,val)         ((port == RS1) ? GPIO_WritePinOutput(GPIO1, 3U, val) : GPIO_WritePinOutput(GPIO1, 14U, val))

#define LPUART_TRANSFER_SIZE    320

typedef struct edma_buff_struct {
    uint8_t rx[LPUART_TRANSFER_SIZE];
    uint8_t tx[LPUART_TRANSFER_SIZE];
} edma_buff_t;

typedef struct xfer_struct {
    lpuart_transfer_t rx;
    lpuart_transfer_t tx;
} xfer_t;

void serial_routine(uint32_t port);
void serial_init(uint32_t port);
void serial_stm32_write(const uint8_t *pData, size_t Size);
void serial_stm32_read(uint8_t *pData, size_t Size);

#endif /* _SERIAL_H_ */
