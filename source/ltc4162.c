/*
 * Copyright (c) 2022, Transmash-Tomsk, Ltd.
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
#include "ltc4162.h"

void LPI2C1_MasterUserCallback(LPI2C_Type *base, lpi2c_master_edma_handle_t *handle, status_t completionStatus, void *userData)
{

}
