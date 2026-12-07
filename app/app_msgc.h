/*
 * SPDX-License-Identifier: LicenseRef-HMS-INT-4-Clause-1.0
 * Copyright (c) 2026 HMS Industrial Networks AB
 *
 * This file is part of the HMS Anybus ONE SDK and must only be used with
 * HMS products. See the LICENSE.txt file in the root of this repository for
 * full license terms.
 *
 * File:        app_msgc.h
 * Description: The message channel of the example: host parameters,
 *              Configuration ID check and link events
 *
 * This part of the program
 *   - serves the drive's host parameters of the configuration in
 *     config/, Min Speed, Max Speed and Voltage (HPAR0), and prints each
 *     Get and Set;
 *   - checks the device's Configuration ID against abo_msgc_config.h once the
 *     link is up, and has the program stop if they differ;
 *   - prints the link coming up or going down, and the device's version from
 *     a Get Version sent once the link is up.
 */

#ifndef APP_MSGC_H
#define APP_MSGC_H

#include <stdbool.h>

#include <stdint.h>

#include "abo_spi.h"

/** The drive's host parameters. The network reads and writes them through the message channel. */
typedef struct
{
   uint16_t minSpeed;
   uint16_t maxSpeed;
   uint16_t voltage;
} DriveParameters_t;

/** @brief Prints the message channel and the host parameters with their values. */
void AppMsgc_PrintConfiguration(const DriveParameters_t* parameters);

/**
 * @brief Starts the message channel on the driver handle. Call after
 *        ABO_SPI_Init(), before the first cycle.
 * @param parameters Served to the network; a Set writes them.
 * @param verbose Print requests that could not be sent.
 * @return false when the channel could not be initialised.
 */
bool AppMsgc_Init(ABO_SPI_Handle_t* spi, DriveParameters_t* parameters, bool verbose);

/**
 * @brief Runs the message channel after a cycle. Call right after every ABO_SPI_RunCycle(), with its result.
 * @return false when the program must stop: the device runs another configuration.
 */
bool AppMsgc_AfterCycle(ABO_SPI_Result_t result);

/** @brief Prints the message channel's counters on one line. */
void AppMsgc_PrintStatus(void);

#endif /* APP_MSGC_H */
