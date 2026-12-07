/*
 * SPDX-License-Identifier: LicenseRef-HMS-INT-4-Clause-1.0
 * Copyright (c) 2026 HMS Industrial Networks AB
 *
 * This file is part of the HMS Anybus ONE SDK and must only be used with
 * HMS products. See the LICENSE.txt file in the root of this repository for
 * full license terms.
 *
 * File:        app_log.h
 * Description: Event lines with the time since the start, e.g.
 *              "[   12.3s] SPI online", and listing rules
 */

#ifndef APP_LOG_H
#define APP_LOG_H

/** @brief Starts the clock that event lines show. */
void AppLog_Start(void);

/** @brief Prints the time of an event line; the caller prints the rest and the newline. */
void AppLog_Time(void);

/** @brief Prints one event line, printf-style. The format has no newline: this function adds it. */
void AppLog_Event(const char* format, ...);

/** @brief Prints a line of dashes that separates the parts of a listing. */
void AppLog_Rule(void);

#endif /* APP_LOG_H */
