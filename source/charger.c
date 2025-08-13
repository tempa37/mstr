/*
 * Copyright (c) 2023, Transmash-Tomsk, Ltd.
 * All rights reserved.
 *
 *
 * Author: Ildar Valetov
 */
#include <math.h>

#include "peripherals.h"
#include "fsl_debug_console.h"
#include "FreeRTOS.h"
#include "portable.h"
#include "semphr.h"
#include "read_write_lock.h"
#include "fsl_gpio.h"
#include "charger.h"

charger_struct_t charger = {
        .stat.battery = true,
};
extern ReadWriteLock_t *charger_lock;

static void charger_get_state(charger_struct_t *chg)
{
    bool input_power;
    static uint8_t charge_full = 0;
    static uint8_t battery_fault = 0;

    chg->stat.charge = false;
    chg->stat.power = false;

    input_power = GPIO_PinRead(GPIO2, 28U);
    if (input_power)
    {
        chg->stat.power = true;
        chg->stat.charge = true;

        if (chg->data.bq.cell_volt[0] < CHARGER_VBAT_LIM ||
            chg->data.bq.cell_volt[1] < CHARGER_VBAT_LIM ||
            chg->data.bq.cell_volt[4] < CHARGER_VBAT_LIM ||
            chg->data.bq.cell_volt[5] < CHARGER_VBAT_LIM ||
            chg->data.bq.cell_volt[6] < CHARGER_VBAT_LIM ||
            chg->data.bq.cell_volt[9] < CHARGER_VBAT_LIM)
        {
            if (battery_fault++ >= CHARGER_BAT_ERR_ATTEMPTS)
            {
                battery_fault = 0;
                chg->stat.battery = false;
            }
        }
        else
        {
            battery_fault = 0;
            chg->stat.battery = true;
        }

        if (chg->data.bq.cell_volt[0] > CHARGER_VBAT_UPPER &&
            chg->data.bq.cell_volt[1] > CHARGER_VBAT_UPPER &&
            chg->data.bq.cell_volt[4] > CHARGER_VBAT_UPPER &&
            chg->data.bq.cell_volt[5] > CHARGER_VBAT_UPPER &&
            chg->data.bq.cell_volt[6] > CHARGER_VBAT_UPPER &&
            chg->data.bq.cell_volt[9] > CHARGER_VBAT_UPPER)
        {
            if (charge_full++ >= CHARGER_IBAT_FULL_ATTEMPTS)
            {
                charge_full = 0;
                chg->stat.is_full = true;
            }
        }
        else
        {
            charge_full = 0;
            chg->stat.is_full = false;
        }
    }
    else
    {
        charge_full = 0;
        chg->stat.is_full = false;

        battery_fault = 0;
        chg->stat.battery = true;
    }
}

static void charger_get_info(charger_struct_t *chg)
{
    chg->info.mode = CHARGER_MODE_DISCHARGE;
    chg->info.source = CHARGER_SOURCE_BATT;

    if (chg->data.error & 0x01)
    {
        chg->info.mode = CHARGER_MODE_FAULT;
    }
    else
    {
        if (!chg->stat.battery)
        {
            chg->info.mode = CHARGER_MODE_NOBATT;
        }
        else
        {
            if (chg->stat.charge)
            {
                chg->info.mode = CHARGER_MODE_CHARGING;
                if (chg->stat.is_full)
                    chg->info.mode = CHARGER_MODE_CHARGED;
            }
        }
    }

    switch (chg->info.mode) {
    case CHARGER_MODE_FAULT:
    case CHARGER_MODE_NOBATT:
        chg->info.level = 0;
        break;
    default:
        chg->info.level = chg->data.soc;
    }

    if (chg->stat.power)
        chg->info.source = CHARGER_SOURCE_INPUT;
}

static void charger_process(charger_struct_t *chg)
{
    charger_get_state(chg);
    charger_get_info(chg);
}

void charger_routine(void)
{
    charger_struct_t chg_tmp;

    ReaderLock(charger_lock);
    chg_tmp = charger;
    ReaderUnlock(charger_lock);

    charger_process(&chg_tmp);

    WriterLock(charger_lock);
    charger.stat = chg_tmp.stat;
    charger.info = chg_tmp.info;
    WriterUnlock(charger_lock);
}

double charger_calc_voltage(uint16_t val, charger_calibr_t cal)
{
    double k, b;
    double result;
    charger_struct_t chg_tmp;

    ReaderLock(charger_lock);
    chg_tmp = charger;
    ReaderUnlock(charger_lock);

    if (chg_tmp.stat.error || (chg_tmp.data.error & 0x02))
        return 0;

    if (cal.ina.volt_x[1] - cal.ina.volt_x[0] == 0)
        return (double)val;

    k = (double)(cal.ina.volt_y[1] - cal.ina.volt_y[0]) /
        (double)(cal.ina.volt_x[1] - cal.ina.volt_x[0]);

    b = (double)((double)(cal.ina.volt_x[1] * cal.ina.volt_y[0]) -
                 (double)(cal.ina.volt_x[0] * cal.ina.volt_y[1])) /
        (double)(cal.ina.volt_x[1] - cal.ina.volt_x[0]);

    result = (double)val * k + b;
    if (result < 10.0)
        result = 0;

    return result;
}

double charger_calc_current(int16_t val, charger_calibr_t cal)
{
    double k, b;
    double result;
    charger_struct_t chg_tmp;

    ReaderLock(charger_lock);
    chg_tmp = charger;
    ReaderUnlock(charger_lock);

    if (chg_tmp.stat.error || (chg_tmp.data.error & 0x02))
        return 0;

    if ((int16_t)cal.ina.curr_x[1] - (int16_t)cal.ina.curr_x[0] == 0)
        return (double)val;

    k = (double)((int16_t)cal.ina.curr_y[1] - (int16_t)cal.ina.curr_y[0]) /
        (double)((int16_t)cal.ina.curr_x[1] - (int16_t)cal.ina.curr_x[0]);

    b = (double)((double)((int16_t)cal.ina.curr_x[1] * (int16_t)cal.ina.curr_y[0]) -
                 (double)((int16_t)cal.ina.curr_x[0] * (int16_t)cal.ina.curr_y[1])) /
        (double)((int16_t)cal.ina.curr_x[1] - (int16_t)cal.ina.curr_x[0]);

    result = (double)val * k + b;
    if (result < 10.0)
        result = 0;

    return result;
}
