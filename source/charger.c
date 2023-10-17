/*
 * Copyright (c) 2023, Transmash-Tomsk, Ltd.
 * All rights reserved.
 *
 *
 * Author: Ildar Valetov
 */
#include "peripherals.h"
#include "fsl_debug_console.h"
#include "FreeRTOS.h"
#include "portable.h"
#include "semphr.h"
#include "read_write_lock.h"
#include "fsl_gpio.h"
#include "charger.h"

charger_struct_t charger;
extern ReadWriteLock_t *charger_lock;

static void charger_get_state(charger_struct_t *chg)
{
    double current;
    bool input_power;
    static uint8_t charge_full = 0;
    static uint8_t battery_fault = 0;
    static double current_prev = 0;

    chg->stat.charge = false;
    chg->stat.power = false;

    current = (double)(chg->data.bq.current / 1000.0);
    input_power = GPIO_PinRead(GPIO2, 28U);
    if (input_power)
    {
        chg->stat.power = true;
        chg->stat.charge = true;

        if (current_prev == 0)
        {
            current_prev = current;
        }
        else
        {
            if ((((uint16_t)(current * 1000) - (uint16_t)(current_prev * 1000)) == 0) &&
                    ((current > 0) && (current < CHARGER_IBAT_ERROR)))
            {
                if (battery_fault++ >= 10)
                {
                    battery_fault = 0;
                    //ina->charge.battery = false;
                    chg->stat.battery = true;
                }
            }
            else
            {
                battery_fault = 0;
                chg->stat.battery = true;
            }
            current_prev = current;
        }

        if (current <= CHARGER_IBAT_FULL)
        {
            if (charge_full++ >= 10)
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
    charger = chg_tmp;
    WriterUnlock(charger_lock);
}

double charger_calc_voltage(double val, chg_calibr_t chg)
{
    double k, b;
    double result;

    if (chg.volt_x[1] - chg.volt_x[0] == 0)
        return val;

    k = (double)(chg.volt_y[1] - chg.volt_y[0]) / (double)(chg.volt_x[1] - chg.volt_x[0]);
    b = (double)((double)(chg.volt_x[1] * chg.volt_y[0]) - (double)(chg.volt_x[0] * chg.volt_y[1])) / (double)(chg.volt_x[1] - chg.volt_x[0]);

    result = val * k + b;
    if (result < 1.0)
        result = val;

    return result;
}

double charger_calc_current(double val, chg_calibr_t chg)
{
    double k, b;

    if (chg.curr_x[1] - chg.curr_x[0] == 0)
        return val;

    if ((val > -10.0) && (val < 10.0))
        return val;

    k = (double)(chg.curr_y[1] - chg.curr_y[0]) / (double)(chg.curr_x[1] - chg.curr_x[0]);
    b = (double)((double)(chg.curr_x[1] * chg.curr_y[0]) - (double)(chg.curr_x[0] * chg.curr_y[1])) / (double)(chg.curr_x[1] - chg.curr_x[0]);

    return (val * k + b);
}
