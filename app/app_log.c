/*
 * SPDX-License-Identifier: LicenseRef-HMS-INT-4-Clause-1.0
 * Copyright (c) 2026 HMS Industrial Networks AB
 *
 * This file is part of the HMS Anybus ONE SDK and must only be used with
 * HMS products. See the LICENSE.txt file in the root of this repository for
 * full license terms.
 *
 * File:        app_log.c
 * Description: Event lines with the time since the start, e.g.
 *              "[   12.3s] SPI online", and listing rules
 */

#include "app_log.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>

#include "pc_clock.h"

static uint64_t startUs;

void AppLog_Start(void)
{
   startUs = PcClock_NowUs();
}

static double Seconds(void)
{
   return (double)(PcClock_NowUs() - startUs) / 1e6;
}

void AppLog_Time(void)
{
   printf("[%7.1fs] ", Seconds());
}

void AppLog_Rule(void)
{
   printf("------------------------------------------------------------------------\n");
}

void AppLog_Event(const char* format, ...)
{
   va_list arguments;

   AppLog_Time();
   va_start(arguments, format);
   vprintf(format, arguments);
   va_end(arguments);
   printf("\n");
   fflush(stdout);
}
