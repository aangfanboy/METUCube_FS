#ifndef PAYLOADMC_APP_PAYLOADIF_H
#define PAYLOADMC_APP_PAYLOADIF_H

#include "cfe.h"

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


#endif /* PAYLOADMC_APP_PAYLOADIF_H */
