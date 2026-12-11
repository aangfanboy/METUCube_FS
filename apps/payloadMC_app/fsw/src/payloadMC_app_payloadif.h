#ifndef PAYLOADMC_APP_PAYLOADIF_H
#define PAYLOADMC_APP_PAYLOADIF_H

#include "cfe.h"
#include "payloadMC_app_config.h"
#include "payload_if.h"

/*
** Set table: the OBC's view of every set it has asked the Payload card for.
**
**   FREE ------ "capture" sent ------> REQUESTED
**   REQUESTED -- "set ready" ---------> READY
**   READY ----- writer task fetches --> FETCHING
**   FETCHING -- written + "received" -> DONE
**   FETCHING -- transfer failed ------> READY      (writer retries later)
**   any open -- payload lost it ------> LOST
**
** DONE and LOST entries are kept for reference and reused when the table
** needs a slot. REQUESTED / READY / FETCHING entries are never overwritten.
*/
typedef enum
{
    PAYLOADMC_SET_FREE = 0,  /**< \brief Slot unused */
    PAYLOADMC_SET_REQUESTED, /**< \brief "capture" sent, waiting for "set ready" */
    PAYLOADMC_SET_READY,     /**< \brief Set is in the Payload card's RAM, not fetched yet */
    PAYLOADMC_SET_FETCHING,  /**< \brief Writer task is fetching it over Ethernet */
    PAYLOADMC_SET_DONE,      /**< \brief Written to DS and "received" sent */
    PAYLOADMC_SET_LOST       /**< \brief Payload no longer has it (reboot, RAM full, no camera) */
} PAYLOADMC_SetState_t;

typedef struct
{
    uint32 SetId;
    uint8  State;                               /**< \brief PAYLOADMC_SetState_t */
    uint8  OkMask;                              /**< \brief Bit i = camera i captured OK (from "set ready") */
    uint8  HaveInfo;                            /**< \brief 1 if Size/Crc32 came from a "set ready" message */
    uint8  Spare;
    uint32 StateTime;                           /**< \brief CFE time (seconds) of the last state change */
    uint32 Size[PAYLOAD_IF_NUM_CAMERAS];        /**< \brief Image size per camera, bytes */
    uint32 Crc32[PAYLOAD_IF_NUM_CAMERAS];       /**< \brief CRC-32 per camera */
} PAYLOADMC_SetEntry_t;

/** Clear the set table and create its mutex. Called once from PAYLOADMC_appInit(). */
CFE_Status_t PAYLOADMC_SetTableInit(void);

/*
** Writer task interface (payloadMC_app_writer.c). Both take the table mutex.
*/

/** Pick the oldest READY set, mark it FETCHING and copy it to *Copy. Returns false if none. */
bool PAYLOADMC_SetTakeNextReady(PAYLOADMC_SetEntry_t *Copy);

/** Fetch finished: Success -> DONE, otherwise back to READY. No change if no longer FETCHING. */
void PAYLOADMC_SetFetchDone(uint32 SetId, bool Success);

/*
** Handlers for Payload -> OBC messages (payload_if.h).
** CANIOMC routes each of them to PayloadMC as a CANIOMC_RouteTriggerPkt_t
** (SenderID, PayloadLen, Payload[]).
*/

/** "Set N ready" (0xAA): the Payload card holds set N in RAM, with size + CRC per camera. */
void PAYLOADMC_HandleSetReady(const CFE_SB_Buffer_t *SBBufPtr);

/** Error report (0xAD): RAM full, set not found, no camera, transfer failed. */
void PAYLOADMC_HandlePayloadError(const CFE_SB_Buffer_t *SBBufPtr);

/** Status / boot notice (0xAF): which sets the Payload card still holds in RAM. */
void PAYLOADMC_HandlePayloadStatus(const CFE_SB_Buffer_t *SBBufPtr);

/*
** OBC -> Payload messages
*/

/**
 * Send one message to the Payload card over CAN, through CANIOMC.
 * CanMsgId is a PAYLOAD_IF_MSGID_* value; Data/Len is the message body
 * (Len <= CANIOMC_SB_MAX_PAYLOAD, CANIOMC segments it into CAN frames).
 * Returns CFE_SUCCESS, or an error code (event already sent).
 */
CFE_Status_t PAYLOADMC_SendToPayload(uint16 CanMsgId, const void *Data, uint8 Len);

/** Ground command PAYLOADMC_CAPTURE_SET_CC: send "capture set N" with the next set ID. */
void PAYLOADMC_CaptureSetCmd(void);

/** Ground command PAYLOADMC_STATUS_QUERY_CC: ask the Payload card which sets it holds. */
void PAYLOADMC_StatusQueryCmd(void);

#endif /* PAYLOADMC_APP_PAYLOADIF_H */
