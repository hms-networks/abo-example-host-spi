/*
 * SPDX-License-Identifier: LicenseRef-HMS-INT-4-Clause-1.0
 * Copyright (c) 2026 HMS Industrial Networks AB
 *
 * This file is part of the HMS Anybus ONE SDK and must only be used with
 * HMS products. See the LICENSE.txt file in the root of this repository for
 * full license terms.
 *
 * File:        main.c
 * Description: Example drive on a PC: main loop, command line and events
 *
 * The SPI master is a USB device behind pc_port.h, an MCP2210 by default.
 * CMake's ONE_PORT selects the port.
 *
 * The application is a drive, written for the configuration in config/.
 * From the network it takes Control and Reference Speed (ControlDataSet); to
 * the network it gives Status and Actual Speed (StatusDataSet). Status is the
 * Control word; Actual Speed is the Reference Speed held within Min Speed and
 * Max Speed, and 0 stops the drive. The message channel runs in the same loop
 * (app_msgc.c) and serves the host parameters Min Speed, Max Speed and
 * Voltage.
 *
 * For a configuration of your own, replace config/ and anybus_studio/ with its
 * Anybus Studio run, and change the names in FillBeforeFirstCycle() and
 * UseTheFrame() and the host parameters in app_msgc.c.
 *
 * Each event gets a line: online or lost, a channel opened or closed, a new
 * command from the network, an SPI error, and the message channel's events
 * from app_msgc.c. --stats adds a status line each second.
 */

/* Before any system header: sigaction under -std=c99. */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include <ctype.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "abo_spi.h"
#include "app_log.h"
#include "app_msgc.h"
#include "pc_clock.h"
#include "pc_port.h"

/*******************************************************************************
** Private data
*******************************************************************************/

static ABO_SPI_Handle_t oneLink;
static bool wasOnline;
static bool verbose; /* --verbose */

/* How often events are looked for: a new command is printed at most this often. */
#define EVENT_CHECK_US (100000u)

static const char* const counterNames[ABO_SPI_COUNTER_COUNT] = {"acc", "xfer", "short", "layout", "crc",
                                                                "rep", "idle", "late",  "lost"};

/* Pause the SPI cycle every pauseEvery seconds for pauseFor seconds, to try a lost host. */
static double pauseEvery = 0.0;
static double pauseFor = 3.0;

static volatile sig_atomic_t stopRequested;

/*******************************************************************************
** The drive
*******************************************************************************/

/* Active protocol, the network protocol the ONE runs. The ONE reads it once, at its start. */
#define PROTOCOL_PROFINET   (0u)
#define PROTOCOL_ETHERNETIP (1u)

static uint8_t activeProtocol = PROTOCOL_PROFINET;

/* The host parameters at their configured defaults. Voltage has none; a real drive measures it. */
static DriveParameters_t parameters = {
   .minSpeed = 10u,
   .maxSpeed = 10000u,
   .voltage = 230u,
};

/* The command from the network, and whether it is live or the configured substitute. */
typedef struct
{
   uint16_t control;
   uint16_t referenceSpeed;
   bool isValid;
} Command_t;

/* The drive's state: the command, the speed it runs at, and its IO channels. */
typedef struct
{
   Command_t command;
   uint16_t actualSpeed;
   bool controlIsOpen;
   bool statusIsOpen;
   bool closedSince; /* A close event came since the last print. */
} Drive_t;

/* As of the last accepted frame. */
static Drive_t drive;

/* Print the whole state at the next report: at the start and after a loss. */
static bool printAll = true;

/* The counters as last printed, from when the device went online. */
static uint32_t printedCounters[ABO_SPI_COUNTER_COUNT];

/* The values to the network before the first command arrives. */
static void FillBeforeFirstCycle(void)
{
   ABO_SPI_Set_ACTIVE_PROTOCOL(&oneLink, activeProtocol);
   ABO_SPI_STATUSDATASET_Set_STATUS(&oneLink, 0u);
   ABO_SPI_STATUSDATASET_Set_ACTUAL_SPEED(&oneLink, 0u);
}

/* Returns the speed the drive runs at: 0 stops it, any other reference is held within Min Speed and Max Speed. */
static uint16_t LimitSpeed(uint16_t referenceSpeed)
{
   if (referenceSpeed == 0u)
   {
      return 0u;
   }

   if (referenceSpeed < parameters.minSpeed)
   {
      return parameters.minSpeed;
   }

   if (referenceSpeed > parameters.maxSpeed)
   {
      return parameters.maxSpeed;
   }

   return referenceSpeed;
}

/* A frame was just accepted. Everything read here belongs to it. */
static void UseTheFrame(void)
{
   Command_t* command = &drive.command;

   /* A channel's values are read unconditionally: without a connection they are the configured substitute. */
   command->control = ABO_SPI_CONTROLDATASET_Get_CONTROL(&oneLink);
   command->referenceSpeed = ABO_SPI_CONTROLDATASET_Get_REFERENCE_SPEED(&oneLink);
   command->isValid = ABO_SPI_CONTROLDATASET_IsDataValid(&oneLink);

   /* A connection ended since the last call. A real drive stops what it was told to do. */
   if (ABO_SPI_CONTROLDATASET_TakeCloseEvent(&oneLink))
   {
      drive.closedSince = true;
   }
   if (ABO_SPI_STATUSDATASET_TakeCloseEvent(&oneLink))
   {
      drive.closedSince = true;
   }
   drive.controlIsOpen = ABO_SPI_CONTROLDATASET_IsOpen(&oneLink);
   drive.statusIsOpen = ABO_SPI_STATUSDATASET_IsOpen(&oneLink);

   drive.actualSpeed = LimitSpeed(command->referenceSpeed);

   /* Goes out with the next frame. */
   ABO_SPI_STATUSDATASET_Set_STATUS(&oneLink, command->control);
   ABO_SPI_STATUSDATASET_Set_ACTUAL_SPEED(&oneLink, drive.actualSpeed);

   /* Producer status starts bad at Init; until it is good the ONE does not use these values. */
   ABO_SPI_STATUSDATASET_SetProducerGood(&oneLink, true);
}

/* Prints a channel opening or closing. */
static void ReportOpen(const char* name, bool isOpen, bool* printedIsOpen)
{
   if (isOpen != *printedIsOpen)
   {
      AppLog_Event("%-14s %s", name, isOpen ? "opened" : "closed");
      *printedIsOpen = isOpen;
   }
}

/* Prints what changed since the last print: a channel opened or closed, a new command. */
static void ReportDrive(void)
{
   static Drive_t printedDrive;
   const Command_t* command = &drive.command;

   /* After a loss, a channel that is open prints as opened again. */
   if (printAll)
   {
      printedDrive.controlIsOpen = false;
      printedDrive.statusIsOpen = false;
   }

   /* Closed and opened again between two prints still shows as closed. */
   if (drive.closedSince)
   {
      ReportOpen("ControlDataSet", false, &printedDrive.controlIsOpen);
      ReportOpen("StatusDataSet", false, &printedDrive.statusIsOpen);
      drive.closedSince = false;
   }
   ReportOpen("ControlDataSet", drive.controlIsOpen, &printedDrive.controlIsOpen);
   ReportOpen("StatusDataSet", drive.statusIsOpen, &printedDrive.statusIsOpen);

   if (printAll || (command->control != printedDrive.command.control) ||
       (command->referenceSpeed != printedDrive.command.referenceSpeed) ||
       (command->isValid != printedDrive.command.isValid) || (drive.actualSpeed != printedDrive.actualSpeed))
   {
      AppLog_Event("Control 0x%04X, Reference Speed %u (%s), Actual Speed %u", (unsigned)command->control,
                   (unsigned)command->referenceSpeed, command->isValid ? "valid" : "substitute",
                   (unsigned)drive.actualSpeed);
      printedDrive.command = *command;
      printedDrive.actualSpeed = drive.actualSpeed;
   }

   printAll = false;
   fflush(stdout);
}

/* Prints the driver's error counters that went up since the last print, e.g. "SPI errors: crc +1 (3)". Repeated
** frames and late cycles, which are not errors, only with --verbose. */
static void ReportSpiErrors(void)
{
   unsigned i;
   bool any = false;

   for (i = ABO_SPI_COUNTER_TRANSFER; i < ABO_SPI_COUNTER_COUNT; i++)
   {
      uint32_t count = ABO_SPI_Counter(&oneLink, (ABO_SPI_Counter_t)i);

      if (((i == ABO_SPI_COUNTER_REPEATED) || (i == ABO_SPI_COUNTER_LATE)) && !verbose)
      {
         continue;
      }

      if (count != printedCounters[i])
      {
         if (!any)
         {
            AppLog_Time();
            printf("SPI errors:");
            any = true;
         }
         printf(" %s +%lu (%lu)", counterNames[i], (unsigned long)(count - printedCounters[i]), (unsigned long)count);
         printedCounters[i] = count;
      }
   }

   if (any)
   {
      printf("\n");
      fflush(stdout);
   }
}

/* The device answers again. Called once per start. */
static void WhenTheDeviceIsOnline(void)
{
   unsigned i;

   /* The errors of connecting are not reported. */
   for (i = 0u; i < ABO_SPI_COUNTER_COUNT; i++)
   {
      printedCounters[i] = ABO_SPI_Counter(&oneLink, (ABO_SPI_Counter_t)i);
   }

   AppLog_Event("SPI online");
}

/* The device has just stopped answering. Called once per loss. */
static void WhenTheDeviceIsLost(void)
{
   AppLog_Event("SPI offline: device lost");
   printAll = true;
}

/* Lists what the configuration in config/ gives the drive. */
static void PrintConfiguration(void)
{
   printf("Layout 0x%04X: frame %u bytes, cycle %u us, host loss %u cycles, SPI mode %d\n",
          (unsigned)ABO_SPI_LAYOUT_ID, (unsigned)ABO_SPI_FRAME_LENGTH, (unsigned)ABO_SPI_CYCLE_TIME_US,
          (unsigned)ABO_SPI_HOST_LOSS_CYCLES, ABO_SPI_MODE);

   printf("\nIO channels\n");
   AppLog_Rule();
   printf("ControlDataSet from the network: Control, Reference Speed\n");
   printf("StatusDataSet  to the network:   Status, Actual Speed\n");
   AppLog_Rule();

   AppMsgc_PrintConfiguration(&parameters);
}

/*******************************************************************************
** Console plumbing
*******************************************************************************/

static void OnSignal(int signalNumber)
{
   (void)signalNumber;
   stopRequested = 1;
}

static const char* DescribeProtocol(uint8_t protocol)
{
   return (protocol == PROTOCOL_PROFINET) ? "PROFINET" : "EtherNet/IP";
}

/* Returns false if the name is not a protocol. */
static bool ParseProtocol(const char* name)
{
   if (strcmp(name, "profinet") == 0)
   {
      activeProtocol = PROTOCOL_PROFINET;
      return true;
   }

   if (strcmp(name, "ethernetip") == 0)
   {
      activeProtocol = PROTOCOL_ETHERNETIP;
      return true;
   }

   return false;
}

/* Asks until the answer is P or E. Returns false at the end of input or on Ctrl+C. */
static bool AskForProtocol(void)
{
   char line[64];

   for (;;)
   {
      printf("Network protocol, [P]ROFINET or [E]therNet/IP: ");
      fflush(stdout);

      if ((fgets(line, sizeof line, stdin) == NULL) || stopRequested)
      {
         return false;
      }

      switch (tolower((unsigned char)line[0]))
      {
         case 'p':
            activeProtocol = PROTOCOL_PROFINET;
            return true;

         case 'e':
            activeProtocol = PROTOCOL_ETHERNETIP;
            return true;

         default:
            break;
      }
   }
}

/* The ONE reads Active protocol and synchronises the message channel only at its start, so the program clocks
** nothing until the ONE has been reset. A host that controls the ONE's reset releases it here instead.
** Returns false at the end of input or on Ctrl+C. */
static bool WaitForResetOfTheOne(void)
{
   char line[64];

   printf("Reset the ONE, then press Enter.");
   fflush(stdout);

   return (fgets(line, sizeof line, stdin) != NULL) && !stopRequested;
}

static void PrintUsage(const char* program)
{
   printf("Usage: %s [options]\n", program);
   Port_PrintUsage();
   printf("  --protocol <name>    profinet or ethernetip (default: ask)\n"
          "  --seconds <n>        stop after n seconds (default: run until Ctrl+C)\n"
          "  --stats              print the driver's counters and the USB times each second\n"
          "  --dump               as --stats, and the to-host / from-host images\n"
          "  --pause-every <s>    stop the SPI cycle every s seconds, to try a lost host\n"
          "  --pause-for <s>      how long each pause lasts (default 3 s)\n"
          "  --verbose            print every transfer error\n");
}

static void PrintHex(const char* label, const uint8_t* bytes, unsigned length)
{
   unsigned i;

   printf("  %-9s", label);

   for (i = 0u; i < length; i++)
   {
      printf(" %02X", bytes[i]);
   }

   printf("\n");
}

/* Prints the driver's counters, e.g. " acc=12 xfer=0 ...". */
static void PrintCounters(void)
{
   unsigned i;

   for (i = 0u; i < ABO_SPI_COUNTER_COUNT; i++)
   {
      printf(" %s=%lu", counterNames[i], (unsigned long)ABO_SPI_Counter(&oneLink, (ABO_SPI_Counter_t)i));
   }
}

static void PrintStatus(double seconds, bool dump)
{
   static uint32_t lastAccepted;
   Port_Stats_t stats;
   uint32_t accepted = ABO_SPI_Counter(&oneLink, ABO_SPI_COUNTER_ACCEPTED);

   Port_GetStats(&stats, true);

   printf("%7.1fs %-7s %4lu fr/s | usb %4.1f/%4.1f/%4.1f ms |", seconds,
          ABO_SPI_IsOnline(&oneLink) ? "ONLINE" : "offline", (unsigned long)(accepted - lastAccepted),
          stats.count ? stats.minUs / 1000.0 : 0.0, stats.count ? (double)stats.totalUs / stats.count / 1000.0 : 0.0,
          stats.maxUs / 1000.0);
   PrintCounters();
   printf("\n");

   if (dump)
   {
      PrintHex("to-host", ABO_SPI_WireToHost(&oneLink), ABO_SPI_FRAME_LENGTH);
      PrintHex("from-host", ABO_SPI_WireFromHost(&oneLink), ABO_SPI_FRAME_LENGTH);
   }

   fflush(stdout);
   lastAccepted = accepted;
}

/*******************************************************************************
** The command line
*******************************************************************************/

/* ParseArguments: the program goes on. Any other value is the exit code. */
#define KEEP_RUNNING (-1)

/* What the command line asks for. --verbose, --pause-every and --pause-for set the globals of the same name. */
typedef struct
{
   Port_Options_t port;
   double runSeconds;  /* 0: until Ctrl+C. */
   bool list;
   bool stats;
   bool dump;
   bool protocolGiven; /* --protocol, which sets activeProtocol. */
} Arguments_t;

/* Reads a whole decimal, or hexadecimal after 0x, number. */
static bool ParseNumber(const char* text, int base, unsigned long max, unsigned long* value)
{
   char* end = NULL;

   if ((text[0] == '\0') || (text[0] == '-'))
   {
      return false;
   }

   *value = strtoul(text, &end, base);

   return (*end == '\0') && (*value <= max);
}

static bool ParseSeconds(const char* text, double* seconds)
{
   char* end = NULL;

   *seconds = strtod(text, &end);

   return (end != text) && (*end == '\0') && (*seconds >= 0.0);
}

/* Reads the command line. Returns KEEP_RUNNING, or the exit code after --list, --help or a wrong argument. */
static int ParseArguments(int argc, char** argv, Arguments_t* arguments)
{
   unsigned long number;
   int i;

   memset(arguments, 0, sizeof *arguments);
   arguments->port.csPin = -1;

   for (i = 1; i < argc; i++)
   {
      const char* arg = argv[i];
      const char* value = (i + 1 < argc) ? argv[i + 1] : NULL;

      if (strcmp(arg, "--list") == 0)
      {
         arguments->list = true;
      }
      else if ((strcmp(arg, "--serial") == 0) && value)
      {
         arguments->port.serial = value;
         i++;
      }
      else if ((strcmp(arg, "--cs") == 0) && value && ParseNumber(value, 10, 255u, &number))
      {
         arguments->port.csPin = (int)number;
         i++;
      }
      else if ((strcmp(arg, "--bitrate") == 0) && value && ParseNumber(value, 0, UINT32_MAX, &number))
      {
         arguments->port.bitRateHz = (uint32_t)number;
         arguments->port.bitRateGiven = true;
         i++;
      }
      else if ((strcmp(arg, "--vid") == 0) && value && ParseNumber(value, 16, 0xFFFFu, &number))
      {
         arguments->port.vid = (uint16_t)number;
         i++;
      }
      else if ((strcmp(arg, "--pid") == 0) && value && ParseNumber(value, 16, 0xFFFFu, &number))
      {
         arguments->port.pid = (uint16_t)number;
         i++;
      }
      else if ((strcmp(arg, "--seconds") == 0) && value && ParseSeconds(value, &arguments->runSeconds))
      {
         i++;
      }
      else if (strcmp(arg, "--stats") == 0)
      {
         arguments->stats = true;
      }
      else if (strcmp(arg, "--dump") == 0)
      {
         arguments->dump = true;
         arguments->stats = true;
      }
      else if ((strcmp(arg, "--pause-every") == 0) && value && ParseSeconds(value, &pauseEvery))
      {
         i++;
      }
      else if ((strcmp(arg, "--pause-for") == 0) && value && ParseSeconds(value, &pauseFor))
      {
         i++;
      }
      else if (strcmp(arg, "--verbose") == 0)
      {
         arguments->port.verbose = true;
         verbose = true;
      }
      else if ((strcmp(arg, "--protocol") == 0) && value && ParseProtocol(value))
      {
         arguments->protocolGiven = true;
         i++;
      }
      else
      {
         PrintUsage(argv[0]);
         return (strcmp(arg, "--help") == 0 || strcmp(arg, "-h") == 0) ? 0 : 2;
      }
   }

   if ((pauseEvery > 0.0) && ((pauseFor <= 0.0) || (pauseFor >= pauseEvery)))
   {
      fprintf(stderr, "--pause-for must be above 0 and below --pause-every\n");
      return 2;
   }

   /* After every option, so that the device settings are those the program would use. */
   if (arguments->list)
   {
      Port_Configure(&arguments->port);

      if (Port_PrintDevices() == 0)
      {
         printf("  none found\n");
      }
      return 0;
   }

   return KEEP_RUNNING;
}

/*******************************************************************************
** The loop
*******************************************************************************/

/* Opens the SPI master and starts the driver and the message channel. Returns false on failure, the port closed. */
static bool Start(const Port_Options_t* options)
{
   ABO_SPI_Port_t port;

   /* From here on, the program and the port print events. */
   AppLog_Start();
   Port_SetPrinter(AppLog_Event);
   Port_Configure(options);

   if (!ABO_PORT_OpenSpi(&port) || (ABO_SPI_Init(&oneLink, &port) != ABO_SPI_OK))
   {
      fprintf(stderr, "ABO_PORT_OpenSpi or ABO_SPI_Init failed\n");
      ABO_PORT_CloseSpi();
      return false;
   }

   FillBeforeFirstCycle();

   /* After ABO_SPI_Init(), which zeroes the images, and before the first cycle, which carries the link's SYN. */
   if (!AppMsgc_Init(&oneLink, &parameters, verbose))
   {
      fprintf(stderr, "Message channel initialisation failed\n");
      ABO_PORT_CloseSpi();
      return false;
   }

   if (!Port_IsReady())
   {
      AppLog_Event("Waiting for the %s (retrying every second; Ctrl+C to quit)", Port_GetName());
   }

   return true;
}

/* Returns whether the SPI cycle is in a --pause-every pause, and reports a pause starting or ending. At the end of a
** pause, *nextPrintUs skips the status lines missed during it. */
static bool IsPaused(uint64_t startUs, uint64_t* nextPrintUs)
{
   static bool paused;
   double elapsed;
   double intoPeriod;
   bool pausedNow;

   if (pauseEvery <= 0.0)
   {
      return false;
   }

   elapsed = (double)(PcClock_NowUs() - startUs) / 1e6;
   intoPeriod = elapsed - pauseEvery * (double)(uint64_t)(elapsed / pauseEvery);
   pausedNow = (elapsed >= pauseEvery) && (intoPeriod < pauseFor);

   if (pausedNow != paused)
   {
      paused = pausedNow;

      if (paused)
      {
         AppLog_Event("Pause: SPI stopped for %.1f s, the ONE will find the host lost", pauseFor);
      }
      else
      {
         AppLog_Event("Pause over: SPI running again");
         *nextPrintUs = PcClock_NowUs() + 1000000u;
      }

      fflush(stdout);
   }

   return paused;
}

/* Runs the SPI cycle when it is due, then the message channel, and acts on the result. Returns false when the program
** must stop: the device runs another configuration than the one this program was built for. */
static bool RunOneCycle(void)
{
   ABO_SPI_Result_t result;
   bool online;
   uint32_t wait = ABO_SPI_UsUntilDue(&oneLink);

   /* Sleep until the cycle is due. */
   if (wait > 0u)
   {
      PcClock_SleepUs(wait);
   }

   result = ABO_SPI_RunCycle(&oneLink);
   online = ABO_SPI_IsOnline(&oneLink);

   /* Right after every cycle: the message channel takes its area of the frame and composes the next. */
   if (!AppMsgc_AfterCycle(result))
   {
      return false;
   }

   /* The ONE started or stopped answering: act once, on the change (abo-host README: "Outside the loop"). */
   if (!wasOnline && online)
   {
      WhenTheDeviceIsOnline();
   }
   else if (wasOnline && !online)
   {
      WhenTheDeviceIsLost();
   }

   wasOnline = online;

   if (result == ABO_SPI_OK)
   {
      UseTheFrame();
   }
   else if ((result != ABO_SPI_NOT_DUE) && verbose)
   {
      AppLog_Event("RunCycle: result %d", (int)result);
   }

   return true;
}

/* Prints the driver's counters and the port's transfer totals, and closes the port. */
static void Stop(void)
{
   Port_Stats_t stats;

   Port_GetStats(&stats, false);

   printf("\nSPI counters:");
   PrintCounters();
   printf("\n%s transfers %lu, failed %lu, reconnects %lu\n", Port_GetName(), (unsigned long)stats.transfers,
          (unsigned long)stats.failures, (unsigned long)stats.reconnects);

   ABO_PORT_CloseSpi();
}

/* Ctrl+C and SIGTERM stop the program, also at a prompt. */
static void CatchStopSignals(void)
{
#if defined(_WIN32)
   signal(SIGINT, OnSignal);
   signal(SIGTERM, OnSignal);
#else
   struct sigaction action;

   /* No SA_RESTART: a prompt's fgets returns instead of waiting for Enter. */
   memset(&action, 0, sizeof action);
   action.sa_handler = OnSignal;
   sigemptyset(&action.sa_mask);
   (void)sigaction(SIGINT, &action, NULL);
   (void)sigaction(SIGTERM, &action, NULL);
#endif
}

/*******************************************************************************
** Public services
*******************************************************************************/

int main(int argc, char** argv)
{
   Arguments_t arguments;
   int exitCode = ParseArguments(argc, argv, &arguments);
   uint64_t startUs;
   uint64_t nextPrintUs;
   uint64_t nextCheckUs;

   if (exitCode != KEEP_RUNNING)
   {
      return exitCode;
   }

   printf("Anybus ONE Fast SPI driver %s over %s\n", ABO_SPI_DRIVER_VERSION, Port_GetName());
   PrintConfiguration();
   printf("\n");
   fflush(stdout);

   CatchStopSignals();

   if (!arguments.protocolGiven && !AskForProtocol())
   {
      return 0;
   }

   printf("Active protocol: %s\n", DescribeProtocol(activeProtocol));

   if (!WaitForResetOfTheOne())
   {
      return 0;
   }

   if (!Start(&arguments.port))
   {
      return 1;
   }

   startUs = PcClock_NowUs();
   nextPrintUs = startUs + 1000000u;
   nextCheckUs = startUs + EVENT_CHECK_US;

   while (!stopRequested)
   {
      uint64_t now;

      if (IsPaused(startUs, &nextPrintUs))
      {
         PcClock_SleepUs(10000u);
         continue;
      }

      if (!RunOneCycle())
      {
         Stop();
         return 1;
      }

      now = PcClock_NowUs();

      if (now >= nextCheckUs)
      {
         if (ABO_SPI_IsOnline(&oneLink))
         {
            ReportDrive();
            ReportSpiErrors();
         }
         nextCheckUs = now + EVENT_CHECK_US;
      }

      if (now >= nextPrintUs)
      {
         if (arguments.stats)
         {
            PrintStatus((double)(now - startUs) / 1e6, arguments.dump);
            AppMsgc_PrintStatus();
         }
         nextPrintUs += 1000000u;
      }

      if ((arguments.runSeconds > 0.0) && ((double)(now - startUs) / 1e6 >= arguments.runSeconds))
      {
         break;
      }
   }

   Stop();

   return 0;
}
