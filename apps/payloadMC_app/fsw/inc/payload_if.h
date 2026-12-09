/**
 * @file payload_if.h
 * @brief OBC <-> Payload kartı arayüzü: CAN mesajları ve Ethernet set formatı.
 *
 * Hem OBC (cFS payloadMC_app) hem de Payload kartının yazılımı bu dosyayı kullanır.
 * Bu yüzden yalnızca <stdint.h>'ye bağımlıdır, cFE başlıklarını içermez.
 *
 * Çok baytlı alanlar little-endian'dır (OBC ve Payload işlemcisi ikisi de LE).
 */
#ifndef PAYLOAD_IF_H
#define PAYLOAD_IF_H

#include <stdint.h>

#define PAYLOAD_IF_NUM_CAMERAS   4

/* ------------------------------------------------------------------------
 * CAN mesaj kimlikleri (canIOMC başlığındaki 10 bitlik MessageID alanı)
 * TODO: 0xA9 dışındakiler yer tutucu, ekiple kesinleştirilecek.
 * ---------------------------------------------------------------------- */
#define PAYLOAD_IF_MSGID_CAPTURE       0xA9  /* OBC -> PL : set N'yi çek          */
#define PAYLOAD_IF_MSGID_SET_READY     0xAA  /* PL -> OBC : set N hazır            */
#define PAYLOAD_IF_MSGID_SET_SEND      0xAB  /* OBC -> PL : set N'yi gönder        */
#define PAYLOAD_IF_MSGID_SET_RECEIVED  0xAC  /* OBC -> PL : set N alındı           */
#define PAYLOAD_IF_MSGID_ERROR         0xAD  /* PL -> OBC : hata                   */
#define PAYLOAD_IF_MSGID_STATUS_QUERY  0xAE  /* OBC -> PL : durum sorgula          */
#define PAYLOAD_IF_MSGID_STATUS        0xAF  /* PL -> OBC : durum / açılış bildirimi */

/* ------------------------------------------------------------------------
 * Hata kodları (PAYLOAD_IF_MSGID_ERROR)
 * ---------------------------------------------------------------------- */
#define PAYLOAD_IF_ERR_RAM_FULL        0x01  /* RAM dolu, yeni set alınamadı      */
#define PAYLOAD_IF_ERR_SET_NOT_FOUND   0x02  /* istenen set RAM'de yok             */
#define PAYLOAD_IF_ERR_NO_CAMERA       0x03  /* hiçbir kamera görüntü vermedi      */
#define PAYLOAD_IF_ERR_XFER_FAILED     0x04  /* Ethernet aktarımı başarısız        */

#pragma pack(push, 1)

/* OBC -> PL : set N'yi çek */
typedef struct
{
    uint32_t SetId;
} PayloadIf_Capture_t;

/* PL -> OBC : set N hazır (37 bayt, canIOMC bölümleme ile gider) */
typedef struct
{
    uint32_t SetId;
    uint8_t  OkMask;                              /* bit i = kamera i görüntü verdi */
    uint32_t Size[PAYLOAD_IF_NUM_CAMERAS];        /* görüntü boyutu (bayt)          */
    uint32_t Crc32[PAYLOAD_IF_NUM_CAMERAS];       /* görüntü CRC-32'si              */
} PayloadIf_SetReady_t;

/* OBC -> PL : set N'yi gönder / set N alındı */
typedef struct
{
    uint32_t SetId;
} PayloadIf_SetRef_t;

/* PL -> OBC : hata */
typedef struct
{
    uint32_t SetId;                               /* ilgili set (yoksa 0)           */
    uint8_t  ErrorCode;                           /* PAYLOAD_IF_ERR_*               */
} PayloadIf_Error_t;

/* PL -> OBC : durum. Açılışta IsBoot = 1 ve SetCount = 0 ile kendiliğinden gönderilir. */
#define PAYLOAD_IF_MAX_SETS_REPORTED  16
typedef struct
{
    uint8_t  IsBoot;                              /* 1 = açılış bildirimi ("boşum") */
    uint8_t  SetCount;                            /* RAM'deki set sayısı            */
    uint32_t SetIds[PAYLOAD_IF_MAX_SETS_REPORTED];
} PayloadIf_Status_t;

/* ------------------------------------------------------------------------
 * Ethernet: bir set, bu başlık + kamera sırasıyla görüntü verileri olarak gönderilir.
 * ---------------------------------------------------------------------- */
#define PAYLOAD_IF_SET_MAGIC  0x4C503353u          /* "S3PL" (little-endian)        */

typedef struct
{
    uint32_t Magic;                               /* PAYLOAD_IF_SET_MAGIC           */
    uint32_t SetId;
    uint8_t  OkMask;
    uint32_t Size[PAYLOAD_IF_NUM_CAMERAS];        /* 0 = bu kameranın verisi yok    */
    uint32_t Crc32[PAYLOAD_IF_NUM_CAMERAS];
} PayloadIf_SetHeader_t;

#pragma pack(pop)

#endif /* PAYLOAD_IF_H */
