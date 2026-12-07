#ifndef RR95_LANGUAGE_BRIDGE_H
#define RR95_LANGUAGE_BRIDGE_H

#include <stdint.h>

uint32_t rr95_language_requested_locale(uint32_t system_locale);
uint32_t rr95_language_error_locale(uint32_t system_locale);
int rr95_language_report_fallback(int failed);
void *rr95_language_locale_loaded(uint32_t locale, void *module);
char **rr95_language_table_loaded(void *module, uint32_t base, char **table, char *buffer);
void *rr95_language_alloc(uint32_t base, uint32_t bytes);
void rr95_language_free(void *allocation);
void rr95_language_release_tables(void);

#endif
