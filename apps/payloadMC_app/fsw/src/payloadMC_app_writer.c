#include "payloadMC_app.h"
#include "payloadMC_app_writer.h"
#include "payloadMC_app_payloadif.h"
#include "payload_if.h"

#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <arpa/inet.h>

/*
** TCP stream from the Payload card for one set (payload_if.h):
**   PayloadIf_SetHeader_t (Magic, SetId, OkMask, Size[4], Crc32[4])
**   then, for each camera i with bit i set in OkMask, Size[i] image bytes.
**
** Sequence for one set:
**   1. CAN "send set N" (0xAB)
**   2. connect to PAYLOADMC_PL_IP:PAYLOADMC_PL_DATA_PORT, read header + images
**   3. per camera: CRC check -> DS (own file per camera)
**   4. CAN "set N received" (0xAC) -> Payload card frees the set
*/

/* Static, not on the 16 KB task stack: one image (~1.5 MB) and one DS chunk */
static uint8                     PAYLOADMC_ImageBuf[PAYLOADMC_PL_MAX_IMAGE_BYTES];
static PAYLOADMC_PhotoChunkPkt_t PAYLOADMC_WriterChunkPkt;

/* ------------------------------------------------------------------ */
/* CRC-32                                                              */
/* ------------------------------------------------------------------ */

/*
** Same algorithm as apps/commMC_app/fsw/src/crc-32.c and zlib's crc32()
** (reflected, polynomial 0xEDB88320, init and final XOR 0xFFFFFFFF).
** Not linked from commMC: both apps would then export the same global
** symbols (crc32_init, ...), which clash when ES loads both modules.
*/
uint32 PAYLOADMC_Crc32(uint32 Crc, const uint8 *Data, size_t Len)
{
    static uint32 Table[256];
    static bool   TableReady = false;
    uint32        i;
    uint32        j;

    if (!TableReady)
    {
        for (i = 0; i < 256; i++)
        {
            uint32 c = i;
            for (j = 0; j < 8; j++)
            {
                c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            }
            Table[i] = c;
        }
        TableReady = true;
    }

    Crc = ~Crc;
    while (Len-- > 0)
    {
        Crc = Table[(Crc ^ *Data++) & 0xFFu] ^ (Crc >> 8);
    }

    return ~Crc;
}

/* ------------------------------------------------------------------ */
/* TCP                                                                 */
/* ------------------------------------------------------------------ */

/* Connect to the Payload card's data port. Returns the socket, or -1. */
static int PAYLOADMC_PlConnect(void)
{
    struct sockaddr_in Addr;
    struct timeval     Tv;
    int                Sock;

    Sock = socket(AF_INET, SOCK_STREAM, 0);
    if (Sock < 0)
    {
        CFE_EVS_SendEvent(PAYLOADMC_PL_XFER_ERR_EID, CFE_EVS_EventType_ERROR,
                          "PAYLOADMC: TCP socket() failed, errno=%d", errno);
        return -1;
    }

    /* Every connect/recv gives up after PAYLOADMC_PL_XFER_TIMEOUT_MS */
    Tv.tv_sec  = PAYLOADMC_PL_XFER_TIMEOUT_MS / 1000;
    Tv.tv_usec = (PAYLOADMC_PL_XFER_TIMEOUT_MS % 1000) * 1000;
    setsockopt(Sock, SOL_SOCKET, SO_RCVTIMEO, &Tv, sizeof(Tv));
    setsockopt(Sock, SOL_SOCKET, SO_SNDTIMEO, &Tv, sizeof(Tv));

    memset(&Addr, 0, sizeof(Addr));
    Addr.sin_family = AF_INET;
    Addr.sin_port   = htons(PAYLOADMC_PL_DATA_PORT);
    if (inet_pton(AF_INET, PAYLOADMC_PL_IP, &Addr.sin_addr) != 1)
    {
        CFE_EVS_SendEvent(PAYLOADMC_PL_XFER_ERR_EID, CFE_EVS_EventType_ERROR,
                          "PAYLOADMC: bad PAYLOADMC_PL_IP '%s'", PAYLOADMC_PL_IP);
        close(Sock);
        return -1;
    }

    if (connect(Sock, (struct sockaddr *)&Addr, sizeof(Addr)) != 0)
    {
        CFE_EVS_SendEvent(PAYLOADMC_PL_XFER_ERR_EID, CFE_EVS_EventType_ERROR,
                          "PAYLOADMC: TCP connect to %s:%d failed, errno=%d",
                          PAYLOADMC_PL_IP, PAYLOADMC_PL_DATA_PORT, errno);
        close(Sock);
        return -1;
    }

    return Sock;
}

/* Read exactly Len bytes. False on timeout, error or early close. */
static bool PAYLOADMC_PlRecvAll(int Sock, void *Buf, size_t Len)
{
    uint8 *Ptr = (uint8 *)Buf;
    size_t Got = 0;

    while (Got < Len)
    {
        ssize_t n = recv(Sock, Ptr + Got, Len - Got, 0);

        if (n > 0)
        {
            Got += (size_t)n;
        }
        else if (n < 0 && errno == EINTR)
        {
            continue;
        }
        else
        {
            CFE_EVS_SendEvent(PAYLOADMC_PL_XFER_ERR_EID, CFE_EVS_EventType_ERROR,
                              "PAYLOADMC: TCP recv stopped at %lu/%lu bytes, errno=%d",
                              (unsigned long)Got, (unsigned long)Len, (n == 0) ? 0 : errno);
            return false;
        }
    }

    return true;
}

/* ------------------------------------------------------------------ */
/* DS                                                                  */
/* ------------------------------------------------------------------ */

/*
** Write one image to DS in PAYLOADMC_PHOTO_CHUNK_MAX_PAYLOAD pieces on
** PAYLOADMC_PHOTO_CHUNK_MID, then close the DS file so every camera ends up
** in its own .ds file. Paced, because the SB buffer pool (512 KB) is shared
** and DS frees a chunk only when it gets CPU time to drain its pipe.
*/
static bool PAYLOADMC_WriteImageToDs(const uint8 *Image, uint32 Len)
{
    PAYLOADMC_PhotoChunkPkt_t *Pkt = &PAYLOADMC_WriterChunkPkt;
    uint32                     Offset;
    uint32                     Dropped = 0;

    for (Offset = 0; Offset < Len; Offset += PAYLOADMC_PHOTO_CHUNK_MAX_PAYLOAD)
    {
        uint32 Remaining = Len - Offset;
        uint16 ThisLen   = (uint16)((Remaining < PAYLOADMC_PHOTO_CHUNK_MAX_PAYLOAD) ? Remaining
                                                                                    : PAYLOADMC_PHOTO_CHUNK_MAX_PAYLOAD);
        CFE_Status_t Status;
        uint32       Retry;

        /* CFE_MSG_Init clears the whole packet: fill the data after it */
        CFE_MSG_Init(CFE_MSG_PTR(Pkt->TelemetryHeader), CFE_SB_ValueToMsgId(PAYLOADMC_PHOTO_CHUNK_MID), sizeof(*Pkt));
        Pkt->ChunkLen = ThisLen;
        memcpy(Pkt->ChunkData, Image + Offset, ThisLen);
        CFE_SB_TimeStampMsg(CFE_MSG_PTR(Pkt->TelemetryHeader));

        Status = CFE_SB_TransmitMsg(CFE_MSG_PTR(Pkt->TelemetryHeader), true);
        for (Retry = 0; Status != CFE_SUCCESS && Retry < PAYLOADMC_DS_CHUNK_MAX_RETRIES; Retry++)
        {
            OS_TaskDelay(PAYLOADMC_DS_CHUNK_DELAY_MS);
            Status = CFE_SB_TransmitMsg(CFE_MSG_PTR(Pkt->TelemetryHeader), true);
        }

        if (Status != CFE_SUCCESS)
        {
            Dropped++;
        }

        OS_TaskDelay(PAYLOADMC_DS_CHUNK_DELAY_MS);
    }

    PAYLOADMC_APP_CLOSE_DS_PHOTO_FILE();

    if (Dropped > 0)
    {
        CFE_EVS_SendEvent(PAYLOADMC_PL_DS_WRITE_ERR_EID, CFE_EVS_EventType_ERROR,
                          "PAYLOADMC: DS write lost %lu chunk(s), file incomplete", (unsigned long)Dropped);
        return false;
    }

    return true;
}

/* ------------------------------------------------------------------ */
/* One set                                                             */
/* ------------------------------------------------------------------ */

/*
** One transfer attempt. Cameras already written in an earlier attempt
** (bit set in *WrittenMask) are read from the stream but not written again.
** On the last attempt an image with a wrong CRC is still written (flagged
** by an event), so the ground gets the data instead of nothing.
** Returns true when every camera in the set is written.
*/
static bool PAYLOADMC_FetchSetOnce(const PAYLOADMC_SetEntry_t *Set, uint8 *WrittenMask, bool LastTry)
{
    PayloadIf_SetRef_t    Ref;
    PayloadIf_SetHeader_t Hdr;
    int                   Sock;
    uint32                Cam;
    bool                  AllWritten = true;

    Ref.SetId = Set->SetId;
    if (PAYLOADMC_SendToPayload(PAYLOAD_IF_MSGID_SET_SEND, &Ref, sizeof(Ref)) != CFE_SUCCESS)
    {
        return false;
    }

    /* The Payload card is always listening, so the connection is accepted
     * by its kernel even if it has not processed the CAN message yet. */
    Sock = PAYLOADMC_PlConnect();
    if (Sock < 0)
    {
        return false;
    }

    if (!PAYLOADMC_PlRecvAll(Sock, &Hdr, sizeof(Hdr)))
    {
        close(Sock);
        return false;
    }

    if (Hdr.Magic != PAYLOAD_IF_SET_MAGIC || Hdr.SetId != Set->SetId)
    {
        CFE_EVS_SendEvent(PAYLOADMC_PL_XFER_ERR_EID, CFE_EVS_EventType_ERROR,
                          "PAYLOADMC: bad set header (magic 0x%08lX, set %lu, expected %lu)",
                          (unsigned long)Hdr.Magic, (unsigned long)Hdr.SetId, (unsigned long)Set->SetId);
        close(Sock);
        return false;
    }

    for (Cam = 0; Cam < PAYLOAD_IF_NUM_CAMERAS; Cam++)
    {
        if ((Hdr.OkMask & (1u << Cam)) != 0 && Hdr.Size[Cam] > PAYLOADMC_PL_MAX_IMAGE_BYTES)
        {
            CFE_EVS_SendEvent(PAYLOADMC_PL_XFER_ERR_EID, CFE_EVS_EventType_ERROR,
                              "PAYLOADMC: set %lu cam %lu size %lu > max %lu",
                              (unsigned long)Set->SetId, (unsigned long)Cam, (unsigned long)Hdr.Size[Cam],
                              (unsigned long)PAYLOADMC_PL_MAX_IMAGE_BYTES);
            close(Sock);
            return false;
        }
    }

    /* "set ready" and the TCP header should agree; the TCP header is used */
    if (Set->HaveInfo && (Hdr.OkMask != Set->OkMask || memcmp(Hdr.Size, Set->Size, sizeof(Hdr.Size)) != 0 ||
                          memcmp(Hdr.Crc32, Set->Crc32, sizeof(Hdr.Crc32)) != 0))
    {
        CFE_EVS_SendEvent(PAYLOADMC_PL_XFER_ERR_EID, CFE_EVS_EventType_INFORMATION,
                          "PAYLOADMC: set %lu TCP header differs from SET_READY, using TCP header",
                          (unsigned long)Set->SetId);
    }

    for (Cam = 0; Cam < PAYLOAD_IF_NUM_CAMERAS; Cam++)
    {
        uint8  Bit = (uint8)(1u << Cam);
        uint32 Crc;

        if ((Hdr.OkMask & Bit) == 0)
        {
            continue; /* camera failed on the Payload card: nothing in the stream */
        }

        if (!PAYLOADMC_PlRecvAll(Sock, PAYLOADMC_ImageBuf, Hdr.Size[Cam]))
        {
            close(Sock);
            return false;
        }

        if ((*WrittenMask & Bit) != 0)
        {
            continue; /* written in an earlier attempt */
        }

        Crc = PAYLOADMC_Crc32(0, PAYLOADMC_ImageBuf, Hdr.Size[Cam]);
        if (Crc != Hdr.Crc32[Cam])
        {
            CFE_EVS_SendEvent(PAYLOADMC_PL_CRC_ERR_EID, CFE_EVS_EventType_ERROR,
                              "PAYLOADMC: set %lu cam %lu CRC 0x%08lX != 0x%08lX%s",
                              (unsigned long)Set->SetId, (unsigned long)Cam, (unsigned long)Crc,
                              (unsigned long)Hdr.Crc32[Cam], LastTry ? ", written anyway" : ", will retry");
            if (!LastTry)
            {
                AllWritten = false;
                continue; /* keep reading the stream; this camera is fetched again */
            }
        }

        PAYLOADMC_WriteImageToDs(PAYLOADMC_ImageBuf, Hdr.Size[Cam]);
        *WrittenMask |= Bit;
        PAYLOADMC_AppData.NumberOfTakenPhotos++;

        CFE_EVS_SendEvent(PAYLOADMC_PL_IMAGE_WRITTEN_EID, CFE_EVS_EventType_INFORMATION,
                          "PAYLOADMC: set %lu cam %lu written to DS (%lu bytes)",
                          (unsigned long)Set->SetId, (unsigned long)Cam, (unsigned long)Hdr.Size[Cam]);
    }

    close(Sock);

    return AllWritten;
}

/* Fetch, check and write one set, then send "received". False = try again later. */
static bool PAYLOADMC_ProcessSet(const PAYLOADMC_SetEntry_t *Set)
{
    PayloadIf_SetRef_t Ref;
    uint8              WrittenMask = 0;
    uint32             Try;
    bool               Done = (Set->HaveInfo && Set->OkMask == 0); /* no camera: nothing to fetch */

    for (Try = 1; Try <= PAYLOADMC_PL_FETCH_MAX_TRIES && !Done; Try++)
    {
        Done = PAYLOADMC_FetchSetOnce(Set, &WrittenMask, (Try == PAYLOADMC_PL_FETCH_MAX_TRIES));
    }

    if (!Done)
    {
        CFE_EVS_SendEvent(PAYLOADMC_PL_XFER_ERR_EID, CFE_EVS_EventType_ERROR,
                          "PAYLOADMC: set %lu not fetched after %u tries, back to READY",
                          (unsigned long)Set->SetId, (unsigned int)PAYLOADMC_PL_FETCH_MAX_TRIES);
        return false;
    }

    Ref.SetId = Set->SetId;
    if (PAYLOADMC_SendToPayload(PAYLOAD_IF_MSGID_SET_RECEIVED, &Ref, sizeof(Ref)) != CFE_SUCCESS)
    {
        /* Images are on disk; the Payload card keeps the set until a status
         * sync or the next "received". Still counted as done. */
    }

    CFE_EVS_SendEvent(PAYLOADMC_PL_SET_DONE_EID, CFE_EVS_EventType_INFORMATION,
                      "PAYLOADMC: set %lu done, cameras written mask=0x%X",
                      (unsigned long)Set->SetId, (unsigned int)WrittenMask);

    return true;
}

/* ------------------------------------------------------------------ */
/* Task                                                                */
/* ------------------------------------------------------------------ */

void PAYLOADMC_WriterTaskMain(void)
{
    PAYLOADMC_SetEntry_t Set;
    bool                 Ok;

    while (PAYLOADMC_AppData.RunStatus == CFE_ES_RunStatus_APP_RUN)
    {
        if (!PAYLOADMC_SetTakeNextReady(&Set))
        {
            /* Nothing to do: sleep (uses no CPU) and look again */
            OS_TaskDelay(PAYLOADMC_WRITER_IDLE_MS);
            continue;
        }

        Ok = PAYLOADMC_ProcessSet(&Set);
        PAYLOADMC_SetFetchDone(Set.SetId, Ok);

        if (!Ok)
        {
            /* Payload card unreachable or link bad: wait before the next try */
            OS_TaskDelay(PAYLOADMC_WRITER_FAIL_BACKOFF_MS);
        }
    }
}

CFE_Status_t PAYLOADMC_WriterInit(void)
{
    CFE_ES_TaskId_t TaskId;
    CFE_Status_t    Status;

    Status = CFE_ES_CreateChildTask(&TaskId, "PL_WRITER", PAYLOADMC_WriterTaskMain, CFE_ES_TASK_STACK_ALLOCATE,
                                    PAYLOADMC_WRITER_STACK_SIZE, PAYLOADMC_WRITER_PRIORITY, 0);
    if (Status != CFE_SUCCESS)
    {
        CFE_EVS_SendEvent(PAYLOADMC_WRITER_INIT_ERR_EID, CFE_EVS_EventType_ERROR,
                          "PAYLOADMC: writer task create failed, RC=0x%08X", (unsigned int)Status);
    }

    return Status;
}
