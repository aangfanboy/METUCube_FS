/**
 * 
 * @file payloadMC_app_events.h
 * 
 * @brief PayloadMC Application Event IDs
 * 
 *  The Payload App Application - METUCube event id header file
 * structured as 0x<app_id>E<priority>000 to 0x<app_id>E<priority>999
 * 
 * For PayloadMC, the app_id is A 
 * The priority is 0 DEBUG, 1 INFORMATION, 2 ERROR, 3 CRITICAL
 */
#ifndef PAYLOADMC_EVENTS_H
#define PAYLOADMC_EVENTS_H

// PayloadMC Application Debug Event IDs
// -----------------------------------------

// PayloadMC Application Information Event IDs
#define PAYLOADMC_INIT_INF_EID                  100  // Housekeeping initialized
/**
 * * @brief Event ID for successful initialization of the PayloadMC application
 * 
 * Type: Information
 * 
 * Cause: NA
 * 
 * This event indicates that the PayloadMC application has been successfully initialized and is ready to process commands and telemetry.
 * It is logged when initialization routines complete without errors.
 */

#define PAYLOADMC_MSG_RECEIVED_EID             101  // Message received
/**
 * @brief Event ID for successful reception of a message from software bus in the PayloadMC application
 * 
 * Type: Information
 * 
 * Cause: NA
 * 
 * This event indicates that the PayloadMC application has successfully received a message from the software bus.
 * It is logged when a command or telemetry message is processed without errors.
 */

 #define PAYLOADMC_APP_HK_SEND_SUCCESS_EID      102  // Housekeeping packet sent successfully
/**
 * @brief Event ID for successful sending of a housekeeping packet in the PayloadMC application
 * 
 * Type: Information
 * 
 * Cause: NA
 * 
 * This event indicates that the PayloadMC application has successfully sent a housekeeping packet to the software bus.
 * It is logged when the housekeeping data is prepared and transmitted without errors.
 */

// -----------------------------------------

// PayloadMC Application Error Event IDs
#define PAYLOADMC_RCV_MSG_ERR_EID          200  // Error receiving message
/**
 * @brief Event ID for error in receiving a message in the PayloadMC application
 * 
 * Type: Error
 * 
 * Cause: Not found yet
 * 
 * Result: Application will break its main loop and exit. Might be restarted by the system if configured to do so.
 * 
 * This event indicates that the PayloadMC application encountered an error while trying to receive a message from software bus subscriptions.
 */

 #define PAYLOADMC_CREATE_PIPE_ERR_EID      201  // Error creating software bus pipe
/**
 * @brief Event ID for error in creating a software bus pipe in the PayloadMC application
 * 
 * Type: Error
 * 
 * Cause: Not found yet
 * 
 * Result: Application will break its main loop and exit. Might be restarted by the system if configured to do so.
 * This event indicates that the PayloadMC application encountered an error while trying to create a software bus pipe for communication.
 */

#define PAYLOADMC_SUBSCRIBE_ERR_EID         202  // Error subscribing to software bus messages
/**
 * @brief Event ID for error in subscribing to software bus messages in the PayloadMC application
 * 
 * Type: Error
 * 
 * Cause: Not found yet
 * 
 * Result: Application will break its main loop and exit. Might be restarted by the system if configured to do so.
 * 
 * This event indicates that the PayloadMC application encountered an error while trying to subscribe to software bus messages.
 */

 #define PAYLOADMC_TBL_REGISTER_ERR_EID   203  // Error registering to table
/**
 * @brief Event ID for error in registering to a table in the PayloadMC application
 * 
 * Type: Error
 * 
 * Cause: Not found yet
 * 
 * Result: Application will break its main loop and exit. Might be restarted by the system if configured to do so.
 * This event indicates that the PayloadMC application encountered an error while trying to register to a table for configuration or data storage.
 */

#define PAYLOADMC_TBL_LOAD_ERR_EID          204  // Error loading table
/**
 * @brief Event ID for error in loading a table in the PayloadMC application
 * 
 * Type: Error
 * 
 * Cause: Not found yet
 * 
 * Result: Application will break its main loop and exit. Might be restarted by the system if configured to do so.
 * This event indicates that the PayloadMC application encountered an error while trying to load a table, which is essential for its configuration or operation.
 */

#define PAYLOADMC_TBL_MANAGE_ERR_EID       205  // Error managing table
/**
 * @brief Event ID for error in managing a table in the PayloadMC application
 * 
 * Type: Error
 * 
 * Cause: Not found yet
 * 
 * Result: Application will break its main loop and exit. Might be restarted by the system if configured to do so.
 * This event indicates that the PayloadMC application encountered an error while trying to manage a table, which is essential for its configuration or operation.
 */

#define PAYLOADMC_TBL_GET_ADDR_ERR_EID     206  // Error getting table address
/**
 * @brief Event ID for error in getting a table address in the PayloadMC application
 * 
 * Type: Error
 * 
 * Cause: Not found yet
 * 
 * Result: Application will break its main loop and exit. Might be restarted by the system if configured to do so.
 * This event indicates that the PayloadMC application encountered an error while trying to get the address of a table, which is essential for its configuration or operation.
 */

 #define PAYLOADMC_TBL_RELEASE_ADDR_ERR_EID  207  // Error releasing table address
/**
 * @brief Event ID for error in releasing a table address in the PayloadMC application
 * 
 * Type: Error
 * 
 * Cause: Not found yet
 * 
 * Result: Application will break its main loop and exit. Might be restarted by the system if configured to do so.
 * This event indicates that the PayloadMC application encountered an error while trying to release the address of a table, which is essential for its configuration or operation.
 */

 #define PAYLOADMC_HK_PREP_ERR_EID      208  // Error preparing housekeeping packet
/**
 * @brief Event ID for error in preparing a housekeeping packet in the PayloadMC application
 * 
 * Type: Error
 * 
 * Cause: Not found yet
 * 
 * Result: Application will break its main loop and exit. Might be restarted by the system if configured to do so.
 * This event indicates that the PayloadMC application encountered an error while trying to prepare a housekeeping packet
 * for transmission, which is essential for monitoring the application's health and status.
 */

#define PAYLOADMC_HK_SEND_ERR_EID       209  // Error sending housekeeping packet
/**
 * @brief Event ID for error in sending a housekeeping packet in the PayloadMC application
 * 
 * Type: Error
 * 
 * Cause: Not found yet
 * 
 * Result: Application will break its main loop and exit. Might be restarted by the system if configured to do so.
 * This event indicates that the PayloadMC application encountered an error while trying to send a housekeeping packet
 * to the software bus, which is essential for monitoring the application's health and status.
 */

 #define PAYLOADMC_UNKNOWN_MSG_ERR_EID  210  // Unknown message received
/**
 * @brief Event ID for receiving an unknown message in the PayloadMC application
 * 
 * Type: Error
 * 
 * Cause: Not found yet
 * 
 * Result: Application will break its main loop and exit. Might be restarted by the system if configured to do so.
 * This event indicates that the PayloadMC application received a message that it does not recognize or cannot process.
 * It is logged when an unexpected message is received on the software bus, which may indicate a configuration or communication issue.
 */

#define PAYLOADMC_INIT_HK_ERR_EID          211  // Command error
/**
 * @brief Event ID for error in initializing housekeeping data in the PayloadMC application
 * 
 * Type: Error
 * 
 * Cause: Not found yet
 * 
 * Result: Application will break its main loop and exit. Might be restarted by the system if configured to do so.
 * This event indicates that the PayloadMC application encountered an error while trying to initialize the housekeeping data,
 * which is essential for monitoring the application's health and status.
 * It is logged when the initialization routines fail to complete successfully.
 * This may occur due to issues with memory allocation, data structure initialization, or other critical setup tasks.
 */



// -----------------------------------------

// PayloadMC Application Critical Event IDs
// -----------------------------------------
/* Payload card interface (payload_if.h) */
#define PAYLOADMC_PL_SET_READY_EID          103  // Payload: set N ready (info)
#define PAYLOADMC_PL_STATUS_EID             104  // Payload: status / boot notice (info)
#define PAYLOADMC_PL_ERROR_EID              212  // Payload reported an error
#define PAYLOADMC_PL_MSG_LEN_ERR_EID        213  // Payload message shorter than expected

#define PAYLOADMC_PL_CAPTURE_SENT_EID       105  // OBC -> Payload: capture command sent (info)
#define PAYLOADMC_PL_CAN_SEND_ERR_EID       214  // OBC -> Payload: CAN request could not be sent to CANIOMC
#define PAYLOADMC_CMD_ERR_EID               215  // Ground command: unknown code or wrong length

#define PAYLOADMC_PL_SET_UPDATE_EID         106  // Set table: set added / marked LOST (info)
#define PAYLOADMC_PL_QUERY_SENT_EID         107  // OBC -> Payload: status query sent (info)
#define PAYLOADMC_PL_SET_TABLE_FULL_EID     216  // Set table full: capture refused / set not recorded

#endif /* PAYLOADMC_EVENTS_H */
