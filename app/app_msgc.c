/*
 * SPDX-License-Identifier: LicenseRef-HMS-INT-4-Clause-1.0
 * Copyright (c) 2026 HMS Industrial Networks AB
 *
 * This file is part of the HMS Anybus ONE SDK and must only be used with
 * HMS products. See the LICENSE.txt file in the root of this repository for
 * full license terms.
 *
 * File:        app_msgc.c
 * Description: The message channel of the example: host parameters,
 *              Configuration ID check and link events
 */

#include "app_msgc.h"

#include <stdio.h>
#include <string.h>

#include "abo_msgc_channel.h"
#include "abo_spi_msgc.h"
#include "app_log.h"
#include "abo_param_server.h"

/*******************************************************************************
** Private data
*******************************************************************************/

static ABO_SPI_MSGC_t msgcLink;
static ABO_MSGC_Channel_t channel;
static bool printNotSent;
static bool wasLinkUp;
static bool versionRequested; /* Get Version is sent once each time the link comes up. */

/*******************************************************************************
** Host parameters
*******************************************************************************/

/* The host parameter group of abo_msgc_config.h (ABO_MSGC_HOST_GROUP_LIST), and its slot. */
#define HPAR0 (0x0Au)
#define SLOT  (0x00u)

/* The drive's host parameters: UINT16, little-endian. */
#define MIN_SPEED      (0x0004u)
#define MAX_SPEED      (0x0005u)
#define VOLTAGE        (0x0006u)
#define PARAMETER_SIZE (2u)

typedef struct
{
   uint16_t number;
   const char* name;
   bool isSettable;
} HostParameter_t;

static const HostParameter_t hostParameters[] = {
   {MIN_SPEED, "Min Speed", true},
   {MAX_SPEED, "Max Speed", true},
   {VOLTAGE, "Voltage", false},
};

#define HOST_PARAMETER_COUNT (sizeof hostParameters / sizeof hostParameters[0])

static ABO_PARAM_SERVER_t paramServer;

/* Returns the host parameter, or NULL if the drive has none by that number. */
static const HostParameter_t* FindHostParameter(uint8_t object, uint8_t slot, uint16_t parameter)
{
   size_t i;

   if ((object != HPAR0) || (slot != SLOT))
   {
      return NULL;
   }

   for (i = 0u; i < HOST_PARAMETER_COUNT; i++)
   {
      if (hostParameters[i].number == parameter)
      {
         return &hostParameters[i];
      }
   }

   return NULL;
}

static uint16_t ReadValue(const DriveParameters_t* drive, const HostParameter_t* hostParameter)
{
   switch (hostParameter->number)
   {
      case MIN_SPEED:
         return drive->minSpeed;

      case MAX_SPEED:
         return drive->maxSpeed;

      default:
         return drive->voltage;
   }
}

/* Voltage has no Set access, so only the speeds are written. */
static void WriteValue(DriveParameters_t* drive, const HostParameter_t* hostParameter, uint16_t value)
{
   if (hostParameter->number == MIN_SPEED)
   {
      drive->minSpeed = value;
   }
   else if (hostParameter->number == MAX_SPEED)
   {
      drive->maxSpeed = value;
   }
}

static uint16_t GetParameter(void* context,
                             uint8_t object,
                             uint8_t slot,
                             uint16_t parameter,
                             uint8_t* value,
                             uint16_t maxSize,
                             uint16_t* size)
{
   const DriveParameters_t* drive = context;
   const HostParameter_t* hostParameter = FindHostParameter(object, slot, parameter);
   uint16_t current;

   if (hostParameter == NULL)
   {
      AppLog_Event("GET %02X.%02X.%04X -> not found", (unsigned)object, (unsigned)slot, (unsigned)parameter);
      return MSGC_PARAMETERSERVICE_STATUS_NOT_FOUND;
   }

   if (maxSize < PARAMETER_SIZE)
   {
      return MSGC_PARAMETERSERVICE_STATUS_ERROR_OTHER;
   }

   current = ReadValue(drive, hostParameter);
   value[0] = (uint8_t)current;
   value[1] = (uint8_t)(current >> 8);
   *size = PARAMETER_SIZE;

   AppLog_Event("GET %s -> %u", hostParameter->name, (unsigned)current);
   return MSGC_PARAMETERSERVICE_STATUS_OK;
}

static uint16_t SetParameter(void* context,
                             uint8_t object,
                             uint8_t slot,
                             uint16_t parameter,
                             const uint8_t* value,
                             uint16_t size)
{
   DriveParameters_t* drive = context;
   const HostParameter_t* hostParameter = FindHostParameter(object, slot, parameter);
   uint16_t newValue;

   if (hostParameter == NULL)
   {
      AppLog_Event("SET %02X.%02X.%04X -> not found", (unsigned)object, (unsigned)slot, (unsigned)parameter);
      return MSGC_PARAMETERSERVICE_STATUS_NOT_FOUND;
   }

   /* The device checks Set access and the configuration's limits before it forwards a Set. */
   if (!hostParameter->isSettable)
   {
      AppLog_Event("SET %s -> access denied", hostParameter->name);
      return MSGC_PARAMETERSERVICE_STATUS_ACCESS_DENIED;
   }

   if (size != PARAMETER_SIZE)
   {
      AppLog_Event("SET %s -> invalid size %u", hostParameter->name, (unsigned)size);
      return MSGC_PARAMETERSERVICE_STATUS_INVALID_SIZE;
   }

   newValue = (uint16_t)(value[0] | (value[1] << 8));

   /* A check of the host's own: the configuration cannot say that Min Speed must not exceed Max Speed. */
   if ((hostParameter->number == MIN_SPEED) && (newValue > drive->maxSpeed))
   {
      AppLog_Event("SET %s = %u -> above max, Max Speed is %u", hostParameter->name, (unsigned)newValue,
                   (unsigned)drive->maxSpeed);
      return MSGC_PARAMETERSERVICE_STATUS_ABOVE_MAX;
   }

   if ((hostParameter->number == MAX_SPEED) && (newValue < drive->minSpeed))
   {
      AppLog_Event("SET %s = %u -> below min, Min Speed is %u", hostParameter->name, (unsigned)newValue,
                   (unsigned)drive->minSpeed);
      return MSGC_PARAMETERSERVICE_STATUS_BELOW_MIN;
   }

   WriteValue(drive, hostParameter, newValue);

   AppLog_Event("SET %s = %u", hostParameter->name, (unsigned)newValue);
   return MSGC_PARAMETERSERVICE_STATUS_OK;
}

/* Starts the parameter server on the drive's parameters. Returns its service. */
static const MSGC_Service_t* StartParameterServer(DriveParameters_t* drive)
{
   ABO_PARAM_SERVER_Callbacks_t callbacks;

   memset(&callbacks, 0, sizeof callbacks);
   callbacks.get = GetParameter;
   callbacks.set = SetParameter;
   callbacks.context = drive;
   ABO_PARAM_SERVER_Init(&paramServer, &callbacks);

   return ABO_PARAM_SERVER_Service(&paramServer);
}

/*******************************************************************************
** Message channel
*******************************************************************************/

/* Get Version response: the protocol version, then a bit per message type the device supports. */
#define VERSION_OFFSET       (0u)
#define MESSAGE_TYPES_OFFSET (1u)

/* The answer to our Get Version request. */
static void OnResponse(void* context, const MSGC_Command_t* response)
{
   (void)context;

   if (response->isError)
   {
      AppLog_Event("Get Version: error 0x%02X", (unsigned)response->errorCode);
   }
   else if (response->payloadLength <= MESSAGE_TYPES_OFFSET)
   {
      AppLog_Event("Get Version: response of %u bytes, too short", (unsigned)response->payloadLength);
   }
   else
   {
      AppLog_Event("Message channel protocol version %u, message types 0x%02X",
                   (unsigned)response->payload[VERSION_OFFSET], (unsigned)response->payload[MESSAGE_TYPES_OFFSET]);
   }
}

/* Reports the Configuration ID check once it has a result. Returns false when the program must stop. */
static bool CheckConfiguration(ABO_MSGC_Check_t check)
{
   static ABO_MSGC_Check_t reported = ABO_MSGC_CHECK_NOT_DONE;
   bool isNew = (check != reported);

   switch (check)
   {
      case ABO_MSGC_CHECK_NOT_DONE:
      case ABO_MSGC_CHECK_PENDING:
         return true;

      case ABO_MSGC_CHECK_MATCH:
         if (isNew)
         {
            AppLog_Event("Configuration ID 0x%08lX: the device runs the configuration this program was built for",
                         (unsigned long)ABO_MSGC_CONFIGURATION_ID);
            reported = check;
         }
         return true;

      case ABO_MSGC_CHECK_MISMATCH:
         if (isNew)
         {
            fprintf(stderr, "Configuration ID mismatch: the device has 0x%08lX, this program was built for 0x%08lX.\n"
                            "Load anybus_studio/signed_hiff/anybus_one_0.5.1-signed-d1.hiff on the ONE, or take\n"
                            "the headers in config/ from the Anybus Studio run of the device's configuration.\n",
                    (unsigned long)ABO_MSGC_DeviceConfigurationId(&channel), (unsigned long)ABO_MSGC_CONFIGURATION_ID);
            reported = check;
         }
         return false;

      case ABO_MSGC_CHECK_FAILED:
         if (isNew)
         {
            AppLog_Event("Get Stream Configuration failed: the Configuration ID could not be checked");
            reported = check;
         }
         return true;

      default:
         return true;
   }
}

/* Returns true when the request was sent. With --verbose, prints why it was not, once per reason. */
static bool SendGetVersion(void)
{
   static MSGC_Status_t printed = MSGC_STATUS_OK;
   uint8_t sourceId;
   MSGC_Status_t status = MSGC_SendRequest(ABO_MSGC_State(&channel), ABO_MSGC_STREAM_CHANNEL_SERVICE,
                                           MSGC_SERVICE_CHANNEL, MSGC_COMMAND_GET_VERSION, MSGC_HANDLE_NONE, NULL, 0u,
                                           &sourceId);

   if ((status != MSGC_STATUS_OK) && (status != printed) && printNotSent)
   {
      AppLog_Event("Get Version not sent: status %d", (int)status);
   }

   printed = status;

   return status == MSGC_STATUS_OK;
}

/* Prints the link coming up or going down, and asks for the device's version once it is up. */
static void FollowTheLink(void)
{
   bool isLinkUp = ABO_SPI_MSGC_IsLinkUp(&msgcLink);

   if (isLinkUp != wasLinkUp)
   {
      AppLog_Event("Message channel %s", isLinkUp ? "up" : "down");
      wasLinkUp = isLinkUp;
      versionRequested = false;
   }

   /* On failure (no slot, no space yet) it is tried again after the next cycle. */
   if (isLinkUp && !versionRequested)
   {
      versionRequested = SendGetVersion();
   }
}

/*******************************************************************************
** Public services
*******************************************************************************/

void AppMsgc_PrintStatus(void)
{
   MSGC_SPILINK_Statistics_t link;
   MSGC_Statistics_t messages;

   (void)ABO_SPI_MSGC_GetStatistics(&msgcLink, &link);
   (void)MSGC_GetStatistics(ABO_MSGC_State(&channel), &messages);

   printf("         msgc link %-4s | segs sent/acc/retx %lu/%lu/%lu dup %lu gap %lu perr %lu | frames rx/disc %lu/%lu"
          " | req sent/rcvd %lu/%lu resp rcvd %lu\n",
          ABO_SPI_MSGC_IsLinkUp(&msgcLink) ? "UP" : "down", (unsigned long)link.transport.dataSegmentsSent,
          (unsigned long)link.transport.dataSegmentsAccepted, (unsigned long)link.transport.dataSegmentsRetransmitted,
          (unsigned long)link.transport.duplicatesDiscarded, (unsigned long)link.transport.gapsDiscarded,
          (unsigned long)link.transport.protocolErrors, (unsigned long)link.framesReceived,
          (unsigned long)link.framesDiscarded, (unsigned long)messages.requestsSent,
          (unsigned long)messages.requestsReceived, (unsigned long)messages.responsesReceived);
   fflush(stdout);
}

bool AppMsgc_Init(ABO_SPI_Handle_t* spi, DriveParameters_t* parameters, bool verbose)
{
   const MSGC_Service_t* services = StartParameterServer(parameters);

   printNotSent = verbose;

   /* Streams, buffers and memory come from abo_msgc_config.h; the program gives its service. */
   if ((ABO_MSGC_Init(&channel, services, 1u, OnResponse, NULL) != MSGC_STATUS_OK) ||
       (ABO_SPI_MSGC_Init(&msgcLink, spi, ABO_MSGC_State(&channel)) != MSGC_STATUS_OK))
   {
      return false;
   }

   return true;
}

void AppMsgc_PrintConfiguration(const DriveParameters_t* parameters)
{
   size_t i;

   printf("\nMessage channel: area %u bytes at offset %u, Configuration ID 0x%08lX\n",
          (unsigned)ABO_SPI_MSGC_AREA_SIZE, (unsigned)ABO_SPI_MSGC_AREA_OFFSET,
          (unsigned long)ABO_MSGC_CONFIGURATION_ID);

   printf("\nHost parameters\n");
   AppLog_Rule();
   for (i = 0u; i < HOST_PARAMETER_COUNT; i++)
   {
      printf("%02X.%02X.%04X  %-9s UINT16 = %u%s\n", (unsigned)HPAR0, (unsigned)SLOT,
             (unsigned)hostParameters[i].number, hostParameters[i].name,
             (unsigned)ReadValue(parameters, &hostParameters[i]),
             hostParameters[i].isSettable ? "" : " (read only)");
   }
   AppLog_Rule();
}

bool AppMsgc_AfterCycle(ABO_SPI_Result_t result)
{
   ABO_SPI_MSGC_AfterCycle(&msgcLink, result);
   FollowTheLink();
   return CheckConfiguration(ABO_MSGC_Poll(&channel, ABO_SPI_MSGC_IsLinkUp(&msgcLink)));
}
