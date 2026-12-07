/*
 * SPDX-License-Identifier: LicenseRef-HMS-INT-4-Clause-1.0
 * Copyright (c) 2026 HMS Industrial Networks AB
 *
 * This file is part of the HMS Anybus ONE SDK and must only be used with
 * HMS products. See the LICENSE.txt file in the root of this repository for
 * full license terms.
 *
 * File:        pc_port.c
 * Description: What every PC port offers on top of abo_port.h
 */

#include "pc_port.h"

#include <stdarg.h>
#include <stdio.h>

/* Long enough for every event a port prints. */
#define PORT_LINE_SIZE (256u)

static Port_Printer_t portPrinter;

void Port_SetPrinter(Port_Printer_t printer)
{
   portPrinter = printer;
}

void Port_Print(const char* format, ...)
{
   char line[PORT_LINE_SIZE];
   va_list arguments;

   va_start(arguments, format);
   (void)vsnprintf(line, sizeof line, format, arguments);
   va_end(arguments);

   if (portPrinter != NULL)
   {
      portPrinter("%s", line);
   }
   else
   {
      fprintf(stderr, "%s\n", line);
   }
}
