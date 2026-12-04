#ifndef TEST_HAL_H
#define TEST_HAL_H

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef uint32_t systime_t;
typedef struct BaseSequentialStream BaseSequentialStream;
#define CH_CFG_ST_FREQUENCY 1000U
#define osalDbgCheck(c) assert(c)
#define osalDbgAssert(c, msg) assert(c)
#define IMX23_DRIVE_3V3 0U
#define IMX23_DRIVE_4MA 0U
#define IMX23_DRIVE_12MA 0U

systime_t chVTGetSystemTimeX(void);
void *chHeapAlloc(void *heap, size_t size);
void chHeapFree(void *p);
size_t streamWrite(BaseSequentialStream *stream, const uint8_t *data,
                   size_t size);
void imx23_iomux_set_pad(uint32_t bank, uint32_t pin, uint32_t function,
                         uint32_t drive);

#endif
