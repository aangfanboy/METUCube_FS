#ifndef PAYLOADMC_APP_WRITER_H
#define PAYLOADMC_APP_WRITER_H

#include "cfe.h"

/*
** Writer child task: fetches READY sets from the Payload card over Ethernet
** (TCP, the Payload card listens, the OBC connects), checks the CRC-32 of
** every image, writes each camera to its own DS file and sends "received".
**
** Runs at PAYLOADMC_WRITER_PRIORITY, below DS and the main task, so it only
** uses CPU time the rest of the OBC does not need.
*/

/** Create the writer child task. Called once from PAYLOADMC_appInit(). */
CFE_Status_t PAYLOADMC_WriterInit(void);

/** Child task entry point (do not call directly). */
void PAYLOADMC_WriterTaskMain(void);

/** CRC-32 (IEEE 802.3 / zlib) of Len bytes, continuing from Crc (start with 0). */
uint32 PAYLOADMC_Crc32(uint32 Crc, const uint8 *Data, size_t Len);

#endif /* PAYLOADMC_APP_WRITER_H */
