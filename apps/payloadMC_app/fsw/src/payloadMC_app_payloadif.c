#include "payloadMC_app.h"
#include "payloadMC_app_payloadif.h"
#include "canIOMC_app_msg.h"
#include "canIOMC_app_msgids.h"
#include "canIOMC_app_header_defs.h"
#include "payload_if.h"

#include <stddef.h>
#include <string.h>

/*
** All three Payload -> OBC messages arrive as a CANIOMC_RouteTriggerPkt_t.
** Payload[] is a plain byte array, so the struct is copied out with memcpy
** (no direct cast: the bytes are not aligned for uint32 access).
*/

/* ------------------------------------------------------------------ */
/* Set table                                                           */
/* ------------------------------------------------------------------ */

/* Two tasks use this table: the PayloadMC main task (CAN messages, ground
 * commands) and the writer child task (payloadMC_app_writer.c). Every access
 * goes through PAYLOADMC_SetTableMutex. Lock only around table work, never
 * around a TCP transfer or a DS write. */
static PAYLOADMC_SetEntry_t PAYLOADMC_SetTable[PAYLOADMC_SET_TABLE_SIZE];
static osal_id_t            PAYLOADMC_SetTableMutex;

static void PAYLOADMC_SetTableLock(void)
{
    OS_MutSemTake(PAYLOADMC_SetTableMutex);
}

static void PAYLOADMC_SetTableUnlock(void)
{
    OS_MutSemGive(PAYLOADMC_SetTableMutex);
}

static void PAYLOADMC_SetReadyLocked(const PayloadIf_SetReady_t *MsgPtr);
static void PAYLOADMC_CaptureSetLocked(void);

static const char *PAYLOADMC_SetStateName(uint8 State)
{
    switch (State)
    {
        case PAYLOADMC_SET_FREE:      return "FREE";
        case PAYLOADMC_SET_REQUESTED: return "REQUESTED";
        case PAYLOADMC_SET_READY:     return "READY";
        case PAYLOADMC_SET_FETCHING:  return "FETCHING";
        case PAYLOADMC_SET_DONE:      return "DONE";
        case PAYLOADMC_SET_LOST:      return "LOST";
        default:                      return "?";
    }
}

/* REQUESTED / READY / FETCHING: the set still exists (or should) on the Payload card */
static bool PAYLOADMC_SetIsOpen(const PAYLOADMC_SetEntry_t *Entry)
{
    return (Entry->State == PAYLOADMC_SET_REQUESTED) || (Entry->State == PAYLOADMC_SET_READY) ||
           (Entry->State == PAYLOADMC_SET_FETCHING);
}

static PAYLOADMC_SetEntry_t *PAYLOADMC_FindSet(uint32 SetId)
{
    uint32 i;

    for (i = 0; i < PAYLOADMC_SET_TABLE_SIZE; i++)
    {
        if (PAYLOADMC_SetTable[i].State != PAYLOADMC_SET_FREE && PAYLOADMC_SetTable[i].SetId == SetId)
        {
            return &PAYLOADMC_SetTable[i];
        }
    }

    return NULL;
}

/*
** Pick a slot for a new set: a FREE slot if there is one, otherwise the
** DONE/LOST entry with the oldest state change. Returns NULL if every slot
** holds an open set (REQUESTED / READY / FETCHING).
*/
static PAYLOADMC_SetEntry_t *PAYLOADMC_AllocSet(void)
{
    PAYLOADMC_SetEntry_t *Oldest = NULL;
    uint32                i;

    for (i = 0; i < PAYLOADMC_SET_TABLE_SIZE; i++)
    {
        PAYLOADMC_SetEntry_t *Entry = &PAYLOADMC_SetTable[i];

        if (Entry->State == PAYLOADMC_SET_FREE)
        {
            return Entry;
        }

        if (!PAYLOADMC_SetIsOpen(Entry) && (Oldest == NULL || Entry->StateTime < Oldest->StateTime))
        {
            Oldest = Entry;
        }
    }

    return Oldest;
}

static void PAYLOADMC_SetSetState(PAYLOADMC_SetEntry_t *Entry, PAYLOADMC_SetState_t NewState)
{
    Entry->State     = (uint8)NewState;
    Entry->StateTime = CFE_TIME_GetTime().Seconds;
}

/* Start a new entry in Slot for SetId (Slot comes from PAYLOADMC_AllocSet) */
static void PAYLOADMC_InitSet(PAYLOADMC_SetEntry_t *Slot, uint32 SetId, PAYLOADMC_SetState_t State)
{
    memset(Slot, 0, sizeof(*Slot));
    Slot->SetId = SetId;
    PAYLOADMC_SetSetState(Slot, State);
}

/* Keep NextSetId ahead of every ID the Payload card reports (matters after an OBC reboot) */
static void PAYLOADMC_SeenSetId(uint32 SetId)
{
    if (SetId >= PAYLOADMC_AppData.NextSetId)
    {
        PAYLOADMC_AppData.NextSetId = SetId + 1;
    }
}

CFE_Status_t PAYLOADMC_SetTableInit(void)
{
    int32 OsStatus;

    memset(PAYLOADMC_SetTable, 0, sizeof(PAYLOADMC_SetTable));

    OsStatus = OS_MutSemCreate(&PAYLOADMC_SetTableMutex, "PL_SETTBL", 0);
    if (OsStatus != OS_SUCCESS)
    {
        CFE_EVS_SendEvent(PAYLOADMC_WRITER_INIT_ERR_EID, CFE_EVS_EventType_ERROR,
                          "PAYLOADMC: set table mutex create failed, RC=%ld", (long)OsStatus);
        return CFE_STATUS_EXTERNAL_RESOURCE_FAIL;
    }

    return CFE_SUCCESS;
}

/*
** Writer task interface
*/

bool PAYLOADMC_SetTakeNextReady(PAYLOADMC_SetEntry_t *Copy)
{
    PAYLOADMC_SetEntry_t *Pick = NULL;
    uint32                i;

    PAYLOADMC_SetTableLock();

    /* Oldest READY set first */
    for (i = 0; i < PAYLOADMC_SET_TABLE_SIZE; i++)
    {
        PAYLOADMC_SetEntry_t *Entry = &PAYLOADMC_SetTable[i];

        if (Entry->State == PAYLOADMC_SET_READY && (Pick == NULL || Entry->StateTime < Pick->StateTime))
        {
            Pick = Entry;
        }
    }

    if (Pick != NULL)
    {
        PAYLOADMC_SetSetState(Pick, PAYLOADMC_SET_FETCHING);
        *Copy = *Pick;
    }

    PAYLOADMC_SetTableUnlock();

    return (Pick != NULL);
}

void PAYLOADMC_SetFetchDone(uint32 SetId, bool Success)
{
    PAYLOADMC_SetEntry_t *Entry;

    PAYLOADMC_SetTableLock();

    Entry = PAYLOADMC_FindSet(SetId);

    /* If the main task marked it LOST meanwhile (payload error / reboot),
     * leave it as it is. */
    if (Entry != NULL && Entry->State == PAYLOADMC_SET_FETCHING)
    {
        PAYLOADMC_SetSetState(Entry, Success ? PAYLOADMC_SET_DONE : PAYLOADMC_SET_READY);
    }

    PAYLOADMC_SetTableUnlock();
}

/* ------------------------------------------------------------------ */
/* Payload -> OBC                                                      */
/* ------------------------------------------------------------------ */

void PAYLOADMC_HandleSetReady(const CFE_SB_Buffer_t *SBBufPtr)
{
    const CANIOMC_RouteTriggerPkt_t *Pkt = (const CANIOMC_RouteTriggerPkt_t *)SBBufPtr;
    PayloadIf_SetReady_t             Msg;

    if (Pkt->PayloadLen < sizeof(Msg))
    {
        CFE_EVS_SendEvent(PAYLOADMC_PL_MSG_LEN_ERR_EID, CFE_EVS_EventType_ERROR,
                          "PAYLOADMC: SET_READY too short (%u < %u)",
                          (unsigned int)Pkt->PayloadLen, (unsigned int)sizeof(Msg));
        PAYLOADMC_AppData.ErrCounter++;
        return;
    }

    memcpy(&Msg, Pkt->Payload, sizeof(Msg));

    /* Any message from the Payload card proves it is alive */
    PAYLOADMC_AppData.PayloadMissCount = 0;

    CFE_EVS_SendEvent(PAYLOADMC_PL_SET_READY_EID, CFE_EVS_EventType_INFORMATION,
                      "PAYLOADMC: set %lu ready, mask=0x%X, size=%lu/%lu/%lu/%lu",
                      (unsigned long)Msg.SetId, (unsigned int)Msg.OkMask,
                      (unsigned long)Msg.Size[0], (unsigned long)Msg.Size[1],
                      (unsigned long)Msg.Size[2], (unsigned long)Msg.Size[3]);

    PAYLOADMC_SetTableLock();
    PAYLOADMC_SetReadyLocked(&Msg);
    PAYLOADMC_SetTableUnlock();
}

/* Table part of PAYLOADMC_HandleSetReady(); caller holds the table mutex */
static void PAYLOADMC_SetReadyLocked(const PayloadIf_SetReady_t *MsgPtr)
{
    PayloadIf_SetReady_t  Msg = *MsgPtr;
    PAYLOADMC_SetEntry_t *Entry;

    PAYLOADMC_SeenSetId(Msg.SetId);

    Entry = PAYLOADMC_FindSet(Msg.SetId);

    if (Entry == NULL)
    {
        /* Not in the table, e.g. the OBC rebooted after sending "capture".
         * The images are on the Payload card, so take the set over. */
        Entry = PAYLOADMC_AllocSet();
        if (Entry == NULL)
        {
            CFE_EVS_SendEvent(PAYLOADMC_PL_SET_TABLE_FULL_EID, CFE_EVS_EventType_ERROR,
                              "PAYLOADMC: set table full, set %lu ready but not recorded",
                              (unsigned long)Msg.SetId);
            PAYLOADMC_AppData.ErrCounter++;
            return;
        }
        PAYLOADMC_InitSet(Entry, Msg.SetId, PAYLOADMC_SET_READY);
        CFE_EVS_SendEvent(PAYLOADMC_PL_SET_UPDATE_EID, CFE_EVS_EventType_INFORMATION,
                          "PAYLOADMC: set %lu was not in table, added as READY", (unsigned long)Msg.SetId);
    }
    else if (Entry->State == PAYLOADMC_SET_FETCHING || Entry->State == PAYLOADMC_SET_DONE)
    {
        /* Duplicate "ready" for a set already being fetched or finished: nothing to do */
        CFE_EVS_SendEvent(PAYLOADMC_PL_SET_UPDATE_EID, CFE_EVS_EventType_DEBUG,
                          "PAYLOADMC: set %lu ready ignored, state %s",
                          (unsigned long)Msg.SetId, PAYLOADMC_SetStateName(Entry->State));
        return;
    }
    else
    {
        /* REQUESTED (normal case), READY (duplicate) or LOST (payload has it after all) */
        PAYLOADMC_SetSetState(Entry, PAYLOADMC_SET_READY);
    }

    Entry->OkMask   = Msg.OkMask;
    Entry->HaveInfo = 1;
    memcpy(Entry->Size, Msg.Size, sizeof(Entry->Size));
    memcpy(Entry->Crc32, Msg.Crc32, sizeof(Entry->Crc32));

    if (Msg.OkMask == 0)
    {
        /* Kept as READY: the writer task sends "received" without fetching,
         * so the Payload card frees the slot. */
        CFE_EVS_SendEvent(PAYLOADMC_PL_ERROR_EID, CFE_EVS_EventType_ERROR,
                          "PAYLOADMC: set %lu ready but no camera captured", (unsigned long)Msg.SetId);
    }
}

void PAYLOADMC_HandlePayloadError(const CFE_SB_Buffer_t *SBBufPtr)
{
    const CANIOMC_RouteTriggerPkt_t *Pkt = (const CANIOMC_RouteTriggerPkt_t *)SBBufPtr;
    PayloadIf_Error_t                Msg;
    PAYLOADMC_SetEntry_t            *Entry = NULL;

    if (Pkt->PayloadLen < sizeof(Msg))
    {
        CFE_EVS_SendEvent(PAYLOADMC_PL_MSG_LEN_ERR_EID, CFE_EVS_EventType_ERROR,
                          "PAYLOADMC: ERROR msg too short (%u < %u)",
                          (unsigned int)Pkt->PayloadLen, (unsigned int)sizeof(Msg));
        PAYLOADMC_AppData.ErrCounter++;
        return;
    }

    memcpy(&Msg, Pkt->Payload, sizeof(Msg));

    PAYLOADMC_AppData.PayloadMissCount = 0;

    CFE_EVS_SendEvent(PAYLOADMC_PL_ERROR_EID, CFE_EVS_EventType_ERROR,
                      "PAYLOADMC: payload error 0x%02X for set %lu",
                      (unsigned int)Msg.ErrorCode, (unsigned long)Msg.SetId);

    PAYLOADMC_SetTableLock();

    Entry = PAYLOADMC_FindSet(Msg.SetId);

    switch ((Entry != NULL) ? Msg.ErrorCode : 0)
    {
        case PAYLOAD_IF_ERR_RAM_FULL:      /* capture refused, nothing was stored */
        case PAYLOAD_IF_ERR_NO_CAMERA:     /* capture failed on every camera      */
        case PAYLOAD_IF_ERR_SET_NOT_FOUND: /* payload does not have this set      */
            if (PAYLOADMC_SetIsOpen(Entry))
            {
                PAYLOADMC_SetSetState(Entry, PAYLOADMC_SET_LOST);
                CFE_EVS_SendEvent(PAYLOADMC_PL_SET_UPDATE_EID, CFE_EVS_EventType_INFORMATION,
                                  "PAYLOADMC: set %lu marked LOST", (unsigned long)Msg.SetId);
            }
            break;

        case PAYLOAD_IF_ERR_XFER_FAILED:
            /* Set is still on the Payload card: state unchanged.
             * The writer task retries it (PAYLOADMC_PL_FETCH_MAX_TRIES). */
        default:
            break;
    }

    PAYLOADMC_SetTableUnlock();
}

void PAYLOADMC_HandlePayloadStatus(const CFE_SB_Buffer_t *SBBufPtr)
{
    const CANIOMC_RouteTriggerPkt_t *Pkt = (const CANIOMC_RouteTriggerPkt_t *)SBBufPtr;
    PayloadIf_Status_t               Msg;
    size_t                           MinLen;
    uint32                           i;
    uint32                           j;
    uint32                           LostCount  = 0;
    uint32                           AddedCount = 0;
    uint32                           Declared;     /* SetCount as sent by the payload */
    uint32                           Arrived;      /* set IDs that actually fit in the message */
    bool                             ListComplete;

    /* Status is variable length: 2 header bytes + 4 bytes per reported set */
    MinLen = offsetof(PayloadIf_Status_t, SetIds);
    if (Pkt->PayloadLen < MinLen)
    {
        CFE_EVS_SendEvent(PAYLOADMC_PL_MSG_LEN_ERR_EID, CFE_EVS_EventType_ERROR,
                          "PAYLOADMC: STATUS too short (%u < %u)",
                          (unsigned int)Pkt->PayloadLen, (unsigned int)MinLen);
        PAYLOADMC_AppData.ErrCounter++;
        return;
    }

    memset(&Msg, 0, sizeof(Msg));
    memcpy(&Msg, Pkt->Payload, (Pkt->PayloadLen < sizeof(Msg)) ? Pkt->PayloadLen : sizeof(Msg));

    /* Use only the IDs that really arrived (at most PAYLOAD_IF_MAX_SETS_REPORTED).
     * If the payload holds more than that, the list is incomplete: a set missing
     * from it may still be on the card, so nothing is marked LOST below. */
    Declared = Msg.SetCount;
    Arrived  = (uint32)(Pkt->PayloadLen - MinLen) / sizeof(uint32);
    if (Arrived > PAYLOAD_IF_MAX_SETS_REPORTED)
    {
        Arrived = PAYLOAD_IF_MAX_SETS_REPORTED;
    }
    if (Msg.SetCount > Arrived)
    {
        Msg.SetCount = (uint8)Arrived;
    }
    ListComplete = (Msg.SetCount == Declared);

    PAYLOADMC_AppData.PayloadMissCount = 0;

    CFE_EVS_SendEvent(PAYLOADMC_PL_STATUS_EID, CFE_EVS_EventType_INFORMATION,
                      "PAYLOADMC: payload %s, %lu set(s) in RAM, %u listed",
                      Msg.IsBoot ? "booted" : "status",
                      (unsigned long)Declared, (unsigned int)Msg.SetCount);

    PAYLOADMC_SetTableLock();

    if (Msg.IsBoot)
    {
        /* Payload card restarted: its RAM is empty, every open set is gone */
        for (i = 0; i < PAYLOADMC_SET_TABLE_SIZE; i++)
        {
            if (PAYLOADMC_SetIsOpen(&PAYLOADMC_SetTable[i]))
            {
                PAYLOADMC_SetSetState(&PAYLOADMC_SetTable[i], PAYLOADMC_SET_LOST);
                LostCount++;
            }
        }
    }
    else
    {
        /* 1) Sets the payload holds but the OBC does not know as READY:
         *    the "set ready" message was missed (or the OBC rebooted). */
        for (j = 0; j < Msg.SetCount; j++)
        {
            PAYLOADMC_SetEntry_t *Entry = PAYLOADMC_FindSet(Msg.SetIds[j]);

            PAYLOADMC_SeenSetId(Msg.SetIds[j]);

            if (Entry == NULL)
            {
                Entry = PAYLOADMC_AllocSet();
                if (Entry == NULL)
                {
                    CFE_EVS_SendEvent(PAYLOADMC_PL_SET_TABLE_FULL_EID, CFE_EVS_EventType_ERROR,
                                      "PAYLOADMC: set table full, set %lu not recorded",
                                      (unsigned long)Msg.SetIds[j]);
                    PAYLOADMC_AppData.ErrCounter++;
                    continue;
                }
                /* HaveInfo = 0: size/CRC come from the set header over Ethernet */
                PAYLOADMC_InitSet(Entry, Msg.SetIds[j], PAYLOADMC_SET_READY);
                AddedCount++;
            }
            else if (Entry->State == PAYLOADMC_SET_REQUESTED || Entry->State == PAYLOADMC_SET_LOST)
            {
                PAYLOADMC_SetSetState(Entry, PAYLOADMC_SET_READY);
                AddedCount++;
            }
        }

        /* 2) Sets the OBC thinks are READY but the payload no longer has.
         *    Skipped if the list is incomplete (see ListComplete above).
         *    REQUESTED sets are left alone (capture may still be running);
         *    the Step 4 timeout handles them. */
        if (ListComplete)
        {
            for (i = 0; i < PAYLOADMC_SET_TABLE_SIZE; i++)
            {
                PAYLOADMC_SetEntry_t *Entry = &PAYLOADMC_SetTable[i];
                bool                  Found = false;

                if (Entry->State != PAYLOADMC_SET_READY)
                {
                    continue;
                }

                for (j = 0; j < Msg.SetCount; j++)
                {
                    if (Msg.SetIds[j] == Entry->SetId)
                    {
                        Found = true;
                        break;
                    }
                }

                if (!Found)
                {
                    PAYLOADMC_SetSetState(Entry, PAYLOADMC_SET_LOST);
                    LostCount++;
                }
            }
        }
    }

    PAYLOADMC_SetTableUnlock();

    if (LostCount > 0 || AddedCount > 0)
    {
        CFE_EVS_SendEvent(PAYLOADMC_PL_SET_UPDATE_EID, CFE_EVS_EventType_INFORMATION,
                          "PAYLOADMC: set table synced, %lu now READY, %lu marked LOST",
                          (unsigned long)AddedCount, (unsigned long)LostCount);
    }
}

/* ------------------------------------------------------------------ */
/* OBC -> Payload                                                      */
/* ------------------------------------------------------------------ */

CFE_Status_t PAYLOADMC_SendToPayload(uint16 CanMsgId, const void *Data, uint8 Len)
{
    CANIOMC_CanPacketSB_t Pkt;
    CFE_Status_t          status;

    if (Len > CANIOMC_SB_MAX_PAYLOAD || (Data == NULL && Len > 0))
    {
        CFE_EVS_SendEvent(PAYLOADMC_PL_CAN_SEND_ERR_EID, CFE_EVS_EventType_ERROR,
                          "PAYLOADMC: bad CAN msg 0x%03X to payload (len %u)",
                          (unsigned int)CanMsgId, (unsigned int)Len);
        PAYLOADMC_AppData.ErrCounter++;
        return CFE_SB_BAD_ARGUMENT;
    }

    memset(&Pkt, 0, sizeof(Pkt));

    /* Same pattern as PAYLOADMC_APP_SEND_INIT_COMPLETE_ACK_TO_SB():
     * CANIOMC takes this SB packet and transmits Header + Payload on CAN. */
    CFE_MSG_Init(CFE_MSG_PTR(Pkt.MessageHeader), CFE_SB_ValueToMsgId(CANIOMC_CMD_MID), sizeof(Pkt));

    /* SeqType/SeqCount are filled in by CANIOMC's segmentation engine */
    Pkt.Header.Priority   = PAYLOADMC_PL_CMD_CAN_PRIORITY;
    Pkt.Header.SenderID   = CANIOMC_OBC_ID;
    Pkt.Header.ReceiverID = CANIOMC_PAYLOAD_ID;
    Pkt.Header.MessageID  = CanMsgId;

    Pkt.PayloadLen = Len;
    if (Len > 0)
    {
        memcpy(Pkt.Payload, Data, Len);
    }

    CFE_SB_TimeStampMsg(CFE_MSG_PTR(Pkt.MessageHeader));
    status = CFE_SB_TransmitMsg(CFE_MSG_PTR(Pkt.MessageHeader), true);

    if (status != CFE_SUCCESS)
    {
        CFE_EVS_SendEvent(PAYLOADMC_PL_CAN_SEND_ERR_EID, CFE_EVS_EventType_ERROR,
                          "PAYLOADMC: CAN msg 0x%03X to payload not sent, RC=0x%08X",
                          (unsigned int)CanMsgId, (unsigned int)status);
        PAYLOADMC_AppData.ErrCounter++;
    }

    return status;
}

void PAYLOADMC_CaptureSetCmd(void)
{
    PAYLOADMC_SetTableLock();
    PAYLOADMC_CaptureSetLocked();
    PAYLOADMC_SetTableUnlock();
}

/* Body of PAYLOADMC_CaptureSetCmd(); caller holds the table mutex */
static void PAYLOADMC_CaptureSetLocked(void)
{
    PayloadIf_Capture_t   Msg;
    PAYLOADMC_SetEntry_t *Slot;

    /* Reserve a table slot first: if every slot holds an open set, the
     * Payload card's RAM is most likely full too, so do not ask for more. */
    Slot = PAYLOADMC_AllocSet();
    if (Slot == NULL)
    {
        CFE_EVS_SendEvent(PAYLOADMC_PL_SET_TABLE_FULL_EID, CFE_EVS_EventType_ERROR,
                          "PAYLOADMC: capture refused, %u sets still open",
                          (unsigned int)PAYLOADMC_SET_TABLE_SIZE);
        PAYLOADMC_AppData.ErrCounter++;
        return;
    }

    Msg.SetId = PAYLOADMC_AppData.NextSetId;

    if (PAYLOADMC_SendToPayload(PAYLOAD_IF_MSGID_CAPTURE, &Msg, sizeof(Msg)) != CFE_SUCCESS)
    {
        /* Not sent: slot stays as it was, same set ID for the next attempt */
        return;
    }

    PAYLOADMC_InitSet(Slot, Msg.SetId, PAYLOADMC_SET_REQUESTED);

    PAYLOADMC_AppData.NextSetId++;
    PAYLOADMC_AppData.CmdCounter++;

    CFE_EVS_SendEvent(PAYLOADMC_PL_CAPTURE_SENT_EID, CFE_EVS_EventType_INFORMATION,
                      "PAYLOADMC: capture set %lu sent to payload", (unsigned long)Msg.SetId);
}

void PAYLOADMC_StatusQueryCmd(void)
{
    /* Empty body; the answer arrives as a status message (0xAF) */
    if (PAYLOADMC_SendToPayload(PAYLOAD_IF_MSGID_STATUS_QUERY, NULL, 0) != CFE_SUCCESS)
    {
        return;
    }

    PAYLOADMC_AppData.CmdCounter++;

    CFE_EVS_SendEvent(PAYLOADMC_PL_QUERY_SENT_EID, CFE_EVS_EventType_INFORMATION,
                      "PAYLOADMC: status query sent to payload");
}
