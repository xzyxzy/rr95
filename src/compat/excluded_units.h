#ifndef RR95_EXCLUDED_UNITS_H
#define RR95_EXCLUDED_UNITS_H

#ifdef __cplusplus
extern "C" {
#endif

/* Logs that an excluded serial, modem or TAPI entry point was reached, then aborts. */
void rr95_excluded_transport(const char *function);

#ifdef __cplusplus
}
#endif

#endif
