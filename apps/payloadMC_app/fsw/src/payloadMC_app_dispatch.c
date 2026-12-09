#include "payloadMC_app.h"
#include "payloadMC_app_dispatch.h"
#include "canIOMC_app_msgids.h"
#include "canIOMC_app_msg.h"
#include "payloadMC_app_payloadif.h"

void PAYLOADMC_appTaskPipe(const CFE_SB_Buffer_t *SBBufPtr)
{
    CFE_SB_MsgId_t MsgId    = CFE_SB_INVALID_MSG_ID;

    CFE_MSG_GetMsgId(&SBBufPtr->Msg, &MsgId);

    switch (CFE_SB_MsgIdToValue(MsgId))
    {
        case PAYLOADMC_CMD_MID:
            CFE_EVS_SendEvent(PAYLOADMC_MSG_RECEIVED_EID, CFE_EVS_EventType_INFORMATION,
                              "PAYLOADMC: Received command packet");

            PAYLOADMC_AppData.CmdCounter++;
            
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
