/*
 * SPDX-License-Identifier: LicenseRef-HMS-INT-4-Clause-1.0
 * Copyright (c) 2026 HMS Industrial Networks AB
 *
 * This file is part of the HMS Anybus ONE SDK and must only be used with
 * HMS products. See the LICENSE.txt file in the root of this repository for
 * full license terms.
 *
 * File:        pc_port.h
 * Description: What every PC port offers on top of abo_port.h
 *
 * Each PC port implements it, e.g. port/mcp2210 (Microchip MCP2210). CMake
 * builds the one ONE_PORT names.
 *
 * Settings are resolved in this order, last wins:
 *   1. compile-time defaults (CMake cache variables of the port)
 *   2. the port's environment variables
 *   3. Port_Configure(), called before ABO_PORT_OpenSpi()
 */

#ifndef PC_PORT_H
#define PC_PORT_H

#include <stdbool.h>
#include <stdint.h>

#include "abo_port.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Overrides for ABO_PORT_OpenSpi. Zero / NULL / -1 / false fields keep the default. */
typedef struct Port_Options
{
   const char* serial;   /**< USB serial number of the device; NULL keeps the default. */
   int csPin;            /**< MCP2210 GP pin 0..8; -1 keeps the default. Not used by every port. */
   bool bitRateGiven;    /**< true: use bitRateHz; false keeps the default. */
   uint32_t bitRateHz;   /**< SPI clock in Hz, used when bitRateGiven; 0 = the port's automatic choice. */
   uint16_t vid;         /**< MCP2210 USB vendor ID; 0 keeps the default. Not used by every port. */
   uint16_t pid;         /**< MCP2210 USB product ID; 0 keeps the default. Not used by every port. */
   bool verbose;         /**< Print every transfer error, not only changes. */
} Port_Options_t;

/** @brief Transfer timing, measured around each exchange. */
typedef struct Port_Stats
{
   uint32_t transfers;   /**< Transfers attempted. */
   uint32_t failures;    /**< Transfers that returned an error. */
   uint32_t reconnects;  /**< Times the device was reopened after an error. */
   uint32_t minUs;       /**< Fastest transfer since the last reset. */
   uint32_t maxUs;       /**< Slowest transfer since the last reset. */
   uint64_t totalUs;     /**< Sum, for the average. */
   uint32_t count;       /**< Transfers timed since the last reset. */
} Port_Stats_t;

/** @brief Returns the name of the SPI master, e.g. "MCP2210". */
const char* Port_GetName(void);

/** @brief Prints the port's command-line options and environment variables. */
void Port_PrintUsage(void);

/** @brief Prints the attached devices the port can use, with the settings of Port_Configure. Returns how many. */
int Port_PrintDevices(void);

/** @brief Sets overrides. Call before ABO_PORT_OpenSpi. */
void Port_Configure(const Port_Options_t* options);

/** @brief Returns whether the device is open and set up. */
bool Port_IsReady(void);

/** @brief Copies the statistics, optionally restarting the min/max/average window. */
void Port_GetStats(Port_Stats_t* stats, bool resetWindow);

/** @brief Prints one line, printf-style. The format has no newline. */
typedef void (*Port_Printer_t)(const char* format, ...);

/** @brief Sets what prints the port's events, e.g. "[mcp2210] opened ...". Without one they go to stderr. */
void Port_SetPrinter(Port_Printer_t printer);

/** @brief Prints an event of the port with the printer Port_SetPrinter() set. The format has no newline. */
void Port_Print(const char* format, ...);

#ifdef __cplusplus
}
#endif

#endif /* PC_PORT_H */
