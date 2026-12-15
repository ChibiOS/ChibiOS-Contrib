/*
    ChibiOS port for INGCHIPS ING916 - Copyright (C) 2026 Ricardo Arcos

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0

    Unless required by applicable law or agreed to in writing, software
    distributed under the License is distributed on an "AS IS" BASIS,
    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
    See the License for the specific language governing permissions and
    limitations under the License.
*/

/**
 * @file    ING916/hal_pal_lld.h
 * @brief   ING916 PAL low level driver header.
 * @details The 42 GPIO pads are split over two GPIO blocks: GPIO0 holds pads
 *          0..20 (IOPORT1) and GPIO1 pads 21..41 (IOPORT2, pad 0 = GPIO21).
 *          PAL_LINE_GPIO(n) gives the line of chip pad GPIOn.
 *
 * @addtogroup PAL
 * @{
 */

#ifndef HAL_PAL_LLD_H
#define HAL_PAL_LLD_H

#if (HAL_USE_PAL == TRUE) || defined(__DOXYGEN__)

#define PAL_NEW_INIT

/*===========================================================================*/
/* Unsupported modes and specific modes                                      */
/*===========================================================================*/

/**
 * @name    ING916-specific mode bits
 * @{
 */
#define PAL_ING916_MODE_MASK            0x0FU
#define PAL_ING916_DRIVE_SHIFT          4U
#define PAL_ING916_DRIVE_MASK           (3U << PAL_ING916_DRIVE_SHIFT)
/** Drive strength, n = 0 (2 mA), 1 (4 mA), 2 (8 mA), 3 (12 mA).*/
#define PAL_ING916_DRIVE(n)             (((n) << PAL_ING916_DRIVE_SHIFT) | 0x40U)
#define PAL_ING916_DRIVE_SET            0x40U
/** @} */

/*===========================================================================*/
/* I/O Ports Types and constants.                                            */
/*===========================================================================*/

/**
 * @name    Port related definitions
 * @{
 */
/**
 * @brief   Width, in bits, of an I/O port.
 */
#define PAL_IOPORTS_WIDTH               32U

/**
 * @brief   Whole port mask (21 pads per port).
 */
#define PAL_WHOLE_PORT                  ((ioportmask_t)0x001FFFFFU)
/** @} */

/**
 * @name    Line handling macros
 * @{
 */
/**
 * @brief   Forms a line identifier.
 * @details A line is the port base address ORed with the pad number. The
 *          GPIO blocks are 4 kB aligned so the low bits are free.
 */
#define PAL_LINE(port, pad)                                                 \
  ((ioline_t)((uint32_t)(port)) | ((uint32_t)(pad)))

/**
 * @brief   Decodes a port identifier from a line identifier.
 */
#define PAL_PORT(line)                                                      \
  ((GIO_TypeDef *)(((uint32_t)(line)) & 0xFFFFFFE0U))

/**
 * @brief   Decodes a pad identifier from a line identifier.
 */
#define PAL_PAD(line)                                                       \
  ((uint32_t)((uint32_t)(line) & 0x0000001FU))

/**
 * @brief   Value identifying an invalid line.
 */
#define PAL_NOLINE                      0U

/**
 * @brief   Line of chip pad GPIOn (n = 0..41).
 */
#define PAL_LINE_GPIO(n)                                                    \
  (((n) < ING916_GPIO1_FIRST_PAD) ? PAL_LINE(IOPORT1, (n)) :                \
                                    PAL_LINE(IOPORT2, (n) - ING916_GPIO1_FIRST_PAD))
/** @} */

/**
 * @brief   Generic I/O ports static initializer (unused, PAL_NEW_INIT).
 */
typedef struct {
  uint32_t              dummy;
} PALConfig;

/**
 * @brief   Digital I/O port sized unsigned type.
 */
typedef uint32_t ioportmask_t;

/**
 * @brief   Digital I/O modes.
 */
typedef uint32_t iomode_t;

/**
 * @brief   Type of an I/O line.
 */
typedef uint32_t ioline_t;

/**
 * @brief   Type of an event mode.
 */
typedef uint32_t iopadevent_t;

/**
 * @brief   Port Identifier.
 */
typedef GIO_TypeDef *ioportid_t;

/**
 * @brief   Type of an pad identifier.
 */
typedef uint32_t iopadid_t;

/*===========================================================================*/
/* I/O Ports Identifiers.                                                    */
/*===========================================================================*/

/**
 * @brief   GPIO0, pads 0..20.
 */
#define IOPORT1                         APB_GPIO0

/**
 * @brief   GPIO1, pads 21..41.
 */
#define IOPORT2                         APB_GPIO1

/*===========================================================================*/
/* Implementation, some of the following macros could be implemented as     */
/* functions, if so please put them in pal_lld.c.                           */
/*===========================================================================*/

/**
 * @brief   Low level PAL subsystem initialization.
 *
 * @notapi
 */
#define pal_lld_init() _pal_lld_init()

/**
 * @brief   Reads the physical I/O port states.
 *
 * @notapi
 */
#define pal_lld_readport(port) ((ioportmask_t)((port)->DataIn))

/**
 * @brief   Reads the output latch.
 *
 * @notapi
 */
#define pal_lld_readlatch(port) ((ioportmask_t)((port)->DataOut))

/**
 * @brief   Writes a bits mask on a I/O port.
 *
 * @notapi
 */
#define pal_lld_writeport(port, bits) ((port)->DataOut = (uint32_t)(bits))

/**
 * @brief   Sets a bits mask on a I/O port.
 * @note    DoutSet is a write-1-to-set register.
 *
 * @notapi
 */
#define pal_lld_setport(port, bits) ((port)->DoutSet = (uint32_t)(bits))

/**
 * @brief   Clears a bits mask on a I/O port.
 * @note    DoutClear is a write-1-to-clear register.
 *
 * @notapi
 */
#define pal_lld_clearport(port, bits) ((port)->DoutClear = (uint32_t)(bits))

/**
 * @brief   Reads a logical state from an I/O pad.
 *
 * @notapi
 */
#define pal_lld_readpad(port, pad)                                          \
  ((((port)->DataIn) >> (pad)) & 1U)

/**
 * @brief   Writes a logical state on an output pad.
 *
 * @notapi
 */
#define pal_lld_writepad(port, pad, bit)                                    \
  do {                                                                      \
    if ((bit) != PAL_LOW)                                                   \
      pal_lld_setpad(port, pad);                                            \
    else                                                                    \
      pal_lld_clearpad(port, pad);                                          \
  } while (false)

/**
 * @brief   Sets a pad logical state to @p PAL_HIGH.
 *
 * @notapi
 */
#define pal_lld_setpad(port, pad) ((port)->DoutSet = (1U << (pad)))

/**
 * @brief   Clears a pad logical state to @p PAL_LOW.
 *
 * @notapi
 */
#define pal_lld_clearpad(port, pad) ((port)->DoutClear = (1U << (pad)))

/**
 * @brief   Toggles a pad logical state.
 *
 * @notapi
 */
#define pal_lld_togglepad(port, pad)                                        \
  do {                                                                      \
    if ((((port)->DataOut) >> (pad)) & 1U)                                  \
      pal_lld_clearpad(port, pad);                                          \
    else                                                                    \
      pal_lld_setpad(port, pad);                                            \
  } while (false)

/**
 * @brief   Pads group mode setup.
 *
 * @notapi
 */
#define pal_lld_setgroupmode(port, mask, offset, mode)                      \
  _pal_lld_setgroupmode(port, (mask) << (offset), mode)

/**
 * @brief   Pad mode setup.
 *
 * @notapi
 */
#define pal_lld_setpadmode(port, pad, mode)                                 \
  _pal_lld_setgroupmode(port, 1U << (pad), mode)

#if (PAL_USE_CALLBACKS == TRUE) || (PAL_USE_WAIT == TRUE)
#error "ING916 PAL: pad events are not implemented yet, set PAL_USE_CALLBACKS and PAL_USE_WAIT to FALSE"
#endif

#if !defined(__DOXYGEN__)
#endif

#ifdef __cplusplus
extern "C" {
#endif
  void _pal_lld_init(void);
  void _pal_lld_setgroupmode(ioportid_t port,
                             ioportmask_t mask,
                             iomode_t mode);
#ifdef __cplusplus
}
#endif

#endif /* HAL_USE_PAL == TRUE */

#endif /* HAL_PAL_LLD_H */

/** @} */
