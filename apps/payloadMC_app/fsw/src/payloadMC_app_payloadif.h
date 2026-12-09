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

#endif /* PAYLOADMC_APP_PAYLOADIF_H */
