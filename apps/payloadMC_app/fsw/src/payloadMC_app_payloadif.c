#include "payloadMC_app.h"
#include "payloadMC_app_payloadif.h"
#include "canIOMC_app_msg.h"
#include "canIOMC_app_msgids.h"
#include "canIOMC_app_header_defs.h"
#include "payload_if.h"

#include <stddef.h>
#include <string.h>

/*
** All three messages arrive as a CANIOMC_RouteTriggerPkt_t. Payload[] is a
** plain byte array, so the struct is copied out with memcpy (no direct cast:
** the bytes are not aligned for uint32 access).
*/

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

    /* 3a: log only. 3c will record the set; 3d will fetch it over Ethernet. */
    CFE_EVS_SendEvent(PAYLOADMC_PL_SET_READY_EID, CFE_EVS_EventType_INFORMATION,
                      "PAYLOADMC: set %lu ready, mask=0x%X, size=%lu/%lu/%lu/%lu",
                      (unsigned long)Msg.SetId, (unsigned int)Msg.OkMask,
                      (unsigned long)Msg.Size[0], (unsigned long)Msg.Size[1],
                      (unsigned long)Msg.Size[2], (unsigned long)Msg.Size[3]);
}

void PAYLOADMC_HandlePayloadError(const CFE_SB_Buffer_t *SBBufPtr)
{
    const CANIOMC_RouteTriggerPkt_t *Pkt = (const CANIOMC_RouteTriggerPkt_t *)SBBufPtr;
    PayloadIf_Error_t                Msg;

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

    /* 3a: log only. Step 4 adds the reaction (retry / give up) per error code. */
    CFE_EVS_SendEvent(PAYLOADMC_PL_ERROR_EID, CFE_EVS_EventType_ERROR,
                      "PAYLOADMC: payload error 0x%02X for set %lu",
                      (unsigned int)Msg.ErrorCode, (unsigned long)Msg.SetId);
}

void PAYLOADMC_HandlePayloadStatus(const CFE_SB_Buffer_t *SBBufPtr)
{
    const CANIOMC_RouteTriggerPkt_t *Pkt = (const CANIOMC_RouteTriggerPkt_t *)SBBufPtr;
    PayloadIf_Status_t               Msg;
    size_t                           MinLen;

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

    if (Msg.SetCount > PAYLOAD_IF_MAX_SETS_REPORTED)
    {
        Msg.SetCount = PAYLOAD_IF_MAX_SETS_REPORTED;
    }

    PAYLOADMC_AppData.PayloadMissCount = 0;

    /* 3a: log only. 3c will compare this list with the OBC's own set table. */
    CFE_EVS_SendEvent(PAYLOADMC_PL_STATUS_EID, CFE_EVS_EventType_INFORMATION,
                      "PAYLOADMC: payload %s, %u set(s) in RAM",
                      Msg.IsBoot ? "booted" : "status",
                      (unsigned int)Msg.SetCount);
}


/*
** OBC -> Payload
*/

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
    PayloadIf_Capture_t Msg;

    Msg.SetId = PAYLOADMC_AppData.NextSetId;

    if (PAYLOADMC_SendToPayload(PAYLOAD_IF_MSGID_CAPTURE, &Msg, sizeof(Msg)) != CFE_SUCCESS)
    {
        /* Not sent: keep the same set ID for the next attempt */
        return;
    }

    /* 3c will record this set as "requested" in the OBC's set table */
    PAYLOADMC_AppData.NextSetId++;
    PAYLOADMC_AppData.CmdCounter++;

    CFE_EVS_SendEvent(PAYLOADMC_PL_CAPTURE_SENT_EID, CFE_EVS_EventType_INFORMATION,
                      "PAYLOADMC: capture set %lu sent to payload", (unsigned long)Msg.SetId);
}
