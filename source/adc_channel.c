/*
 * Copyright (c) 2022, Transmash-Tomsk, Ltd.
 * All rights reserved.
 *
 *
 * Author: Ildar Valetov
 */
#include "FreeRTOS.h"
#include "portable.h"
#include "semphr.h"

#include "peripherals.h"
#include "adc_channel.h"
#include "read_write_lock.h"

SemaphoreHandle_t adc_event = NULL;
adc_data_t adc_data;
volatile uint32_t adc_value;
extern ReadWriteLock_t *adc_lock;

void ADC2_IRQHandler(void)
{
    BaseType_t reschedule = pdFALSE;

    adc_value = ADC_GetChannelConversionValue(ADC2_PERIPHERAL, ADC2_CH0_CONTROL_GROUP);

    (void)xSemaphoreGiveFromISR(adc_event, &reschedule);
    portYIELD_FROM_ISR(reschedule);

    SDK_ISR_EXIT_BARRIER;
}

static uint32_t adc_channel_read(uint32_t channel)
{
    uint32_t value;
    adc_channel_config_t conf;

    conf.channelNumber = channel;
    conf.enableInterruptOnConversionCompleted = true;

    ADC_SetChannelConfig(ADC2_PERIPHERAL, ADC2_CH0_CONTROL_GROUP, &conf);
    if (xSemaphoreTake(adc_event, portMAX_DELAY) != pdTRUE)
        return 0;

    return adc_value;
}

void adc_channel_init(void)
{
    adc_event = xSemaphoreCreateBinary();
}

void adc_channel_routine(void)
{
    uint32_t adc_volt, adc_curr;

    while (1)
    {
        adc_volt = adc_channel_read(ADC_U_CHANNEL);
        adc_curr = adc_channel_read(ADC_I_CHANNEL);
        WriterLock(adc_lock);
        adc_data.voltage = (float)((adc_volt * 3.3) / 4096);
        adc_data.current = (float)((adc_curr * 3.3) / 4096);
        WriterUnlock(adc_lock);
        DELAY_MS(500);
    }
}
