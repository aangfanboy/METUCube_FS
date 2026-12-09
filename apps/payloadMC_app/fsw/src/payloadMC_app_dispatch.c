#include "payloadMC_app.h"
#include "payloadMC_app_dispatch.h"
#include "canIOMC_app_msgids.h"
#include "canIOMC_app_msg.h"
#include "payloadMC_app_payloadif.h"

/*
** Ground commands on PAYLOADMC_CMD_MID, selected by the function code
** in the command header (PAYLOADMC_*_CC in payloadMC_app_msg.h).
*/
static void PAYLOADMC_ProcessGroundCmd(const CFE_SB_Buffer_t *SBBufPtr)
{
    CFE_MSG_FcnCode_t CommandCode  = 0;
    CFE_MSG_Size_t    ActualLength = 0;

    CFE_MSG_GetFcnCode(&SBBufPtr->Msg, &CommandCode);
    CFE_MSG_GetSize(&SBBufPtr->Msg, &ActualLength);

    switch (CommandCode)
    {
        case PAYLOADMC_NOOP_CC:
            CFE_EVS_SendEvent(PAYLOADMC_MSG_RECEIVED_EID, CFE_EVS_EventType_INFORMATION,
                              "PAYLOADMC: NOOP command received");
            PAYLOADMC_AppData.CmdCounter++;
            break;

        case PAYLOADMC_CAPTURE_SET_CC:
            if (ActualLength != sizeof(PAYLOADMC_CaptureSetCmd_t))
            {
                CFE_EVS_SendEvent(PAYLOADMC_CMD_ERR_EID, CFE_EVS_EventType_ERROR,
                                  "PAYLOADMC: CAPTURE_SET bad length %lu, expected %lu",
                                  (unsigned long)ActualLength,
                                  (unsigned long)sizeof(PAYLOADMC_CaptureSetCmd_t));
                PAYLOADMC_AppData.ErrCounter++;
                break;
            }
            PAYLOADMC_CaptureSetCmd();
            break;

        
        case PAYLOADMC_STATUS_QUERY_CC:
            if (ActualLength != sizeof(PAYLOADMC_StatusQueryCmd_t))
            {
                CFE_EVS_SendEvent(PAYLOADMC_CMD_ERR_EID, CFE_EVS_EventType_ERROR,
                                  "PAYLOADMC: STATUS_QUERY bad length %lu, expected %lu",
                                  (unsigned long)ActualLength,
                                  (unsigned long)sizeof(PAYLOADMC_StatusQueryCmd_t));
                PAYLOADMC_AppData.ErrCounter++;
                break;
            }
            PAYLOADMC_StatusQueryCmd();
            break;

        default:
            CFE_EVS_SendEvent(PAYLOADMC_CMD_ERR_EID, CFE_EVS_EventType_ERROR,
                              "PAYLOADMC: unknown command code %u", (unsigned int)CommandCode);
            PAYLOADMC_AppData.ErrCounter++;
            break;
    }
}


void PAYLOADMC_appTaskPipe(const CFE_SB_Buffer_t *SBBufPtr)
{
    CFE_SB_MsgId_t MsgId    = CFE_SB_INVALID_MSG_ID;

    CFE_MSG_GetMsgId(&SBBufPtr->Msg, &MsgId);

    switch (CFE_SB_MsgIdToValue(MsgId))
    {
        case PAYLOADMC_CMD_MID:
            PAYLOADMC_ProcessGroundCmd(SBBufPtr);
            break;

        case PAYLOADMC_SEND_HK_MID:
            CFE_EVS_SendEvent(PAYLOADMC_MSG_RECEIVED_EID, CFE_EVS_EventType_INFORMATION,
                              "PAYLOADMC: Received HK request");

            PAYLOADMC_APP_SEND_HK_TO_SB();
            break;

        case CANIOMC_PAYLOAD_TLM_MID:
            PAYLOADMC_ProcessPayloadTlm(SBBufPtr);
            break;

        case CANIOMC_PAYLOAD_HEARTBEAT_MID:
            PAYLOADMC_ProcessPayloadHeartbeat(SBBufPtr);
            break;

        case CANIOMC_PAYLOAD_TAKEPHOTO_MID:
        {
            const CANIOMC_RouteTriggerPkt_t *TriggerPkt = (const CANIOMC_RouteTriggerPkt_t *)SBBufPtr;
            PAYLOADMC_takePhoto(TriggerPkt->SenderID, TriggerPkt->Payload, TriggerPkt->PayloadLen);
            break;
        }

        case PAYLOADMC_SEND_GVCP_HEARTBEAT_MID:
            PAYLOADMC_SendGvcpHeartbeatIfImaging();
            break;

        case CANIOMC_PAYLOAD_CAPTURE_FRAME_MID:
        {
            const CANIOMC_RouteTriggerPkt_t *TriggerPkt = (const CANIOMC_RouteTriggerPkt_t *)SBBufPtr;
            PAYLOADMC_captureFrame(TriggerPkt->SenderID, TriggerPkt->Payload, TriggerPkt->PayloadLen);
            break;
        }
                case CANIOMC_PAYLOAD_SET_READY_MID:
            PAYLOADMC_HandleSetReady(SBBufPtr);
            break;

        case CANIOMC_PAYLOAD_ERROR_MID:
            PAYLOADMC_HandlePayloadError(SBBufPtr);
            break;

        case CANIOMC_PAYLOAD_STATUS_MID:
            PAYLOADMC_HandlePayloadStatus(SBBufPtr);
            break;

        default:
            CFE_EVS_SendEvent(PAYLOADMC_UNKNOWN_MSG_ERR_EID, CFE_EVS_EventType_ERROR,
                              "PAYLOADMC: invalid packet,MID = 0x%x", (unsigned int)CFE_SB_MsgIdToValue(MsgId));
            break;
    }
}
