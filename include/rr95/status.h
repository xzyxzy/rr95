#ifndef RR95_STATUS_H
#define RR95_STATUS_H

#ifdef __cplusplus
extern "C" {
#endif

typedef enum RRStatus {
    RR_OK = 0,
    RR_ERROR_ARGUMENT,
    RR_ERROR_MEMORY,
    RR_ERROR_IO,
    RR_ERROR_NOT_FOUND,
    RR_ERROR_BUFFER_SIZE,
    RR_ERROR_STATE,
    RR_ERROR_UNSUPPORTED,
    RR_ERROR_BACKEND,
    RR_ERROR_CORRUPT_DATA
} RRStatus;

#ifdef __cplusplus
}
#endif

#endif
