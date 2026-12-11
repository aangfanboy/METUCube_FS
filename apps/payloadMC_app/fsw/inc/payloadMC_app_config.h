/**
 * 
 * @file       payloadMC_app_config.h
 * 
 * @brief      PayloadMC Application Configuration Header
 * 
 * This header file contains configuration definitions for the PayloadMC application.
 * It includes definitions for the application name, version, and other configuration parameters.
 * 
 */

#ifndef PAYLOADMC_CONFIG_H
#define PAYLOADMC_CONFIG_H

#define PAYLOADMC_NAME                      "PayloadMC"  /**< \brief Name of the PayloadMC application */
#define PAYLOADMC_MAJOR_VERSION             1           /**< \brief Major version of the PayloadMC application */
#define PAYLOADMC_MINOR_VERSION             0           /**< \brief Minor version of the PayloadMC application, needs to be updated from config table  */
#define PAYLOADMC_REVISION                  0           /**< \brief Revision of the PayloadMC application, needs to be updated from config table */

#define PAYLOADMC_PERFORMANCE_ID            0xE001     /**< \brief Performance ID for PayloadMC application performance monitoring */

#define PAYLOADMC_SB_TIMEOUT                5000        /**< \brief Software bus timeout in milliseconds for PayloadMC application */
// Set to CFE_SB_PEND_FOREVER if you want to wait indefinitely for a message, note that cfe.h needs to be included for this definition

#define PAYLOADMC_MAX_COMBINED_PACKET_SIZE  1024       /**< \brief Maximum size of combined packets in bytes for PayloadMC application */
#define PAYLOADMC_PIPE_DEPTH                12          /**< \brief Depth of the software bus pipe for PayloadMC application */

#define PAYLOADMC_CONFIG_TABLE_NAME        "PayloadMC_Cfg" /**< \brief Name of the configuration table for PayloadMC application */
#define PAYLOADMC_CONFIG_TABLE_FILENAME    "/cf/payloadMC_Cfg.tbl"  /**< \brief Filename of the configuration table for PayloadMC application */

#define PAYLOADMC_NUM_BYTES_IN_MEM_POOL     (1024 * 1024) /**< \brief Number of bytes in the memory pool for PayloadMC application, set to 1MB */

/* Number of HK cycles without a Payload response before PayloadStale flag is set */
#define PAYLOADMC_PAYLOAD_STALE_THRESHOLD       5

/* DS destination-file-table index for the photo dump (PHOTO_DATA_FILE in
 * apps/DS/fsw/tables/ds_filter_tbl.c / ds_file_tbl.c). PayloadMC commands DS
 * to close this file after every capture so each image is its own .ds file. */
#define PAYLOADMC_DS_PHOTO_FILE_INDEX           1

/* GVCP imaging camera network config -- 4 cameras on the payload's Eth switch. */
#define PAYLOADMC_NUM_CAMERAS    4              /**< \brief Number of cameras on the payload's Eth switch */
#define PAYLOADMC_OBC_IP         "192.168.1.50" /**< \brief OBC IP address (GVSP stream destination) */
#define PAYLOADMC_GVCP_PORT      3956           /**< \brief GVCP control port (fixed by GigE Vision spec) */
#define PAYLOADMC_STREAM_PORT    50001          /**< \brief GVSP stream destination port on the OBC */

/** Per-camera static IP addresses (set via MVS), index = camera number 0..3 */
#define PAYLOADMC_CAM_IPS { "192.168.1.11", "192.168.1.12", "192.168.1.13", "192.168.1.14" }
/* CAN priority for OBC -> Payload interface commands (payload_if.h).
 * 2-bit field: 0 = Critical, 1 = High, 2 = Medium, 3 = Low.
 * "Capture" is time critical, so High instead of the HK priority (3). */
#define PAYLOADMC_PL_CMD_CAN_PRIORITY           0x01

/* Number of sets the OBC tracks (set table in payloadMC_app_payloadif.c).
 * Same as the most set IDs one Payload status message can report. */
#define PAYLOADMC_SET_TABLE_SIZE                16


/* Payload card data link (Ethernet, TCP). The Payload card listens on
 * PAYLOADMC_PL_DATA_PORT, the OBC's writer task connects when it is free. */
#define PAYLOADMC_PL_IP                         "192.168.1.20" /* placeholder: Payload card IP not fixed yet */
#define PAYLOADMC_PL_DATA_PORT                  50200
#define PAYLOADMC_PL_XFER_TIMEOUT_MS            5000   /* connect / each recv gives up after this */
#define PAYLOADMC_PL_FETCH_MAX_TRIES            3      /* per set: CRC error or broken transfer -> fetch again */

/* Largest image accepted: 1440 x 1080 Mono8 + room for the PGM header */
#define PAYLOADMC_PL_MAX_IMAGE_BYTES            (1440u * 1080u + 1024u)

/* Writer child task. cFE priority: lower number = higher priority.
 * PayloadMC main task 50, DS 60, writer 70: DS must be able to drain its
 * pipe while the writer is feeding it, and the writer never delays the
 * main task (capture commands, CAN messages). */
#define PAYLOADMC_WRITER_PRIORITY               70
#define PAYLOADMC_WRITER_STACK_SIZE             16384
#define PAYLOADMC_WRITER_IDLE_MS                1000   /* no READY set: look again after this */
#define PAYLOADMC_WRITER_FAIL_BACKOFF_MS        10000  /* fetch failed: wait before the next set */

/* DS write pacing (same values as the old captureFrame path) */
#define PAYLOADMC_DS_CHUNK_MAX_RETRIES          20
#define PAYLOADMC_DS_CHUNK_DELAY_MS             10

#endif /* PAYLOADMC_CONFIG_H */
