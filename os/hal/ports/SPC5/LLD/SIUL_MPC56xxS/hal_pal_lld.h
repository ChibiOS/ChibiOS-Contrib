/*
    ChibiOS - Copyright (C) 2026 Fabien Poussin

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
 * @file    SIUL_MPC56xxS/hal_pal_lld.h
 * @brief   MPC56xxS SIUL low level driver header.
 * @details The MPC5606S and MPC5645S share the same pads numbering, the ports
 *          following the port K only exist on the MPC5645S.
 *
 * @addtogroup PAL
 * @{
 */

#ifndef HAL_PAL_LLD_H
#define HAL_PAL_LLD_H

#if HAL_USE_PAL || defined(__DOXYGEN__)

/*===========================================================================*/
/* Unsupported modes and specific modes                                      */
/*===========================================================================*/

#undef PAL_MODE_RESET
#undef PAL_MODE_UNCONNECTED
#undef PAL_MODE_INPUT
#undef PAL_MODE_INPUT_PULLUP
#undef PAL_MODE_INPUT_PULLDOWN
#undef PAL_MODE_INPUT_ANALOG
#undef PAL_MODE_OUTPUT_PUSHPULL
#undef PAL_MODE_OUTPUT_OPENDRAIN

/**
 * @name    SIUL-specific PAL modes
 * @{
 */
#define PAL_SPC5_SMC                (1U << 14)
#define PAL_SPC5_APC                (1U << 13)
#define PAL_SPC5_PA_MASK            (3U << 10)
#define PAL_SPC5_PA(n)              ((n) << 10)
#define PAL_SPC5_OBE                (1U << 9)
#define PAL_SPC5_IBE                (1U << 8)
#define PAL_SPC5_ODE                (1U << 5)
#define PAL_SPC5_SRC_MASK           (3U << 2)
#define PAL_SPC5_SRC(n)             ((n) << 2)
#define PAL_SPC5_WPE                (1U << 1)
#define PAL_SPC5_WPS                (1U << 0)
/** @} */

/**
 * @name    Pads mode constants
 * @{
 */
/**
 * @brief   After reset state.
 */
#define PAL_MODE_RESET                  0U

/**
 * @brief   Safe state for <b>unconnected</b> pads.
 */
#define PAL_MODE_UNCONNECTED            (PAL_SPC5_WPE | PAL_SPC5_WPS)

/**
 * @brief   Regular input high-Z pad.
 */
#define PAL_MODE_INPUT                  (PAL_SPC5_IBE)

/**
 * @brief   Input pad with weak pull up resistor.
 */
#define PAL_MODE_INPUT_PULLUP           (PAL_SPC5_IBE | PAL_SPC5_WPE |      \
                                         PAL_SPC5_WPS)

/**
 * @brief   Input pad with weak pull down resistor.
 */
#define PAL_MODE_INPUT_PULLDOWN         (PAL_SPC5_IBE | PAL_SPC5_WPE)

/**
 * @brief   Analog input mode.
 */
#define PAL_MODE_INPUT_ANALOG           PAL_SPC5_APC

/**
 * @brief   Push-pull output pad.
 */
#define PAL_MODE_OUTPUT_PUSHPULL        (PAL_SPC5_IBE | PAL_SPC5_OBE)

/**
 * @brief   Open-drain output pad.
 */
#define PAL_MODE_OUTPUT_OPENDRAIN       (PAL_SPC5_IBE | PAL_SPC5_OBE |      \
                                         PAL_SPC5_ODE)

/**
 * @brief   Alternate "n" output pad.
 * @note    Both the IBE and OBE bits are specified in this mask, the OBE
 *          bit is not required for some PCRs but in that case it is
 *          ignored.
 */
#define PAL_MODE_OUTPUT_ALTERNATE(n)    (PAL_SPC5_IBE | PAL_SPC5_OBE |      \
                                         PAL_SPC5_PA(n))
/** @} */

/*===========================================================================*/
/* I/O Ports Types and constants.                                            */
/*===========================================================================*/

/**
 * @brief   Width, in bits, of an I/O port.
 * @note    This is the maximum width, some ports are narrower.
 */
#define PAL_IOPORTS_WIDTH               16

/**
 * @brief   Whole port mask.
 * @brief   This macro specifies all the valid bits into a port.
 */
#define PAL_WHOLE_PORT                  ((ioportmask_t)0xFFFF)

/**
 * @brief   Digital I/O port sized unsigned type.
 */
typedef uint16_t ioportmask_t;

/**
 * @brief   Digital I/O modes.
 */
typedef uint16_t iomode_t;

/**
 * @brief   Type of an I/O line.
 */
typedef uint32_t ioline_t;

/**
 * @brief   Port Identifier.
 * @details This type can be a scalar or some kind of pointer, do not make
 *          any assumption about it, use the provided macros when populating
 *          variables of this type.
 */
typedef uint32_t ioportid_t;

/**
 * @brief   Type of an pad identifier.
 */
typedef uint32_t iopadid_t;

/**
 * @brief   SIUL register initializer type.
 */
typedef struct {
  int32_t                   pcr_index;
  uint8_t                   gpdo_value;
  iomode_t                  pcr_value;
} spc_siu_init_t;

/**
 * @brief   Generic I/O ports static initializer.
 * @details An instance of this structure must be passed to @p palInit() at
 *          system startup time in order to initialized the digital I/O
 *          subsystem. This represents only the initial setup, specific pads
 *          or whole ports can be reprogrammed at later time.
 */
typedef struct {
  /**
   * @brief   Mode for the pads not listed in @p inits.
   * @note    Pads are left untouched if @p PAL_MODE_RESET is specified.
   * @note    It is never applied to the JTAG pads.
   */
  iomode_t                  default_mode;
  /**
   * @brief   List of pads settings terminated by an index of -1.
   */
  const spc_siu_init_t      *inits;
  /**
   * @brief   PSMI registers values, @p SPC5_SIUL_NUM_PADSELS elements.
   */
  const uint8_t             *padsels;
} PALConfig;

/*===========================================================================*/
/* I/O Ports Identifiers.                                                    */
/*===========================================================================*/

/**
 * @name    Ports encoding
 * @details The ports have different widths and the pads are numbered without
 *          gaps, the first pad of a port is not aligned to 16. The port
 *          identifiers encode the PCR index of the first pad and the mask of
 *          the implemented pads.
 * @{
 */
#define PAL_SPC5_PORT(first, width)                                         \
  (((first) << 16) | ((0xFFFF0000U >> (width)) & 0xFFFFU))
#define PAL_SPC5_PORT_FIRST(port)       ((port) >> 16)
#define PAL_SPC5_PORT_MASK(port)        ((port) & 0xFFFFU)
/** @} */

/**
 * @brief   PCR index of a pad.
 *
 * @param[in] port      port identifier
 * @param[in] pad       pad number within the port
 */
#define PAL_SPC5_PCR(port, pad)         (PAL_SPC5_PORT_FIRST(port) + (pad))

/**
 * @brief   I/O port A identifier.
 */
#define PORT_A                          PAL_SPC5_PORT(0U, 16U)

/**
 * @brief   I/O port B identifier.
 */
#define PORT_B                          PAL_SPC5_PORT(16U, 14U)

/**
 * @brief   I/O port C identifier.
 */
#define PORT_C                          PAL_SPC5_PORT(30U, 16U)

/**
 * @brief   I/O port D identifier.
 */
#define PORT_D                          PAL_SPC5_PORT(46U, 16U)

/**
 * @brief   I/O port E identifier.
 */
#define PORT_E                          PAL_SPC5_PORT(62U, 8U)

/**
 * @brief   I/O port F identifier.
 */
#define PORT_F                          PAL_SPC5_PORT(70U, 16U)

/**
 * @brief   I/O port G identifier.
 */
#define PORT_G                          PAL_SPC5_PORT(86U, 13U)

/**
 * @brief   I/O port H identifier.
 */
#define PORT_H                          PAL_SPC5_PORT(99U, 6U)

/**
 * @brief   I/O port J identifier.
 */
#define PORT_J                          PAL_SPC5_PORT(105U, 16U)

/**
 * @brief   I/O port K identifier.
 */
#define PORT_K                          PAL_SPC5_PORT(121U, 12U)

#if (SPC5_SIUL_NUM_GPIOS > 133) || defined(__DOXYGEN__)
/**
 * @brief   I/O port L identifier.
 */
#define PORT_L                          PAL_SPC5_PORT(133U, 14U)

/**
 * @brief   I/O port M identifier.
 */
#define PORT_M                          PAL_SPC5_PORT(147U, 14U)

/**
 * @brief   I/O port N identifier.
 */
#define PORT_N                          PAL_SPC5_PORT(161U, 16U)

/**
 * @brief   I/O port P identifier.
 */
#define PORT_P                          PAL_SPC5_PORT(177U, 8U)
#endif /* SPC5_SIUL_NUM_GPIOS > 133 */

/*===========================================================================*/
/* Line handling macros.                                                     */
/*===========================================================================*/

/**
 * @name    Line handling macros
 * @{
 */
/**
 * @brief   Forms a line identifier.
 * @details A port/pad pair are encoded into an @p ioline_t type.
 */
#define PAL_LINE(port, pad)             ((ioline_t)(((port) << 4) | (pad)))

/**
 * @brief   Decodes a port identifier from a line identifier.
 */
#define PAL_PORT(line)                  ((ioportid_t)((line) >> 4))

/**
 * @brief   Decodes a pad identifier from a line identifier.
 */
#define PAL_PAD(line)                   ((iopadid_t)((line) & 15U))

/**
 * @brief   Value identifying an invalid line.
 */
#define PAL_NOLINE                      ((ioline_t)0xFFFFFFFFU)
/** @} */

/*===========================================================================*/
/* Implementation, some of the following macros could be implemented as      */
/* functions, if so please put them in pal_lld.c.                            */
/*===========================================================================*/

#if (PAL_USE_WAIT == TRUE) || (PAL_USE_CALLBACKS == TRUE)
#error "PAL events not supported by this driver"
#endif

/**
 * @brief   Port bit helper macro.
 * @note    Overrides the one in @p pal.h, the pad zero is associated to the
 *          most significant bit.
 *
 * @param[in] n         bit position within the port
 *
 * @return              The bit mask.
 */
#define PAL_PORT_BIT(n) ((ioportmask_t)(0x8000U >> (n)))

/**
 * @brief   Low level PAL subsystem initialization.
 *
 * @param[in] config    architecture-dependent ports configuration
 *
 * @notapi
 */
#define pal_lld_init(config) _pal_lld_init(config)

/**
 * @brief   Reads the physical I/O port states.
 *
 * @param[in] port      port identifier
 * @return              The port bits.
 *
 * @notapi
 */
#define pal_lld_readport(port) _pal_lld_read(SIU.PGPDI, port)

/**
 * @brief   Reads the output latch.
 * @details The purpose of this function is to read back the latched output
 *          value.
 *
 * @param[in] port      port identifier
 * @return              The latched logical states.
 *
 * @notapi
 */
#define pal_lld_readlatch(port) _pal_lld_read(SIU.PGPDO, port)

/**
 * @brief   Writes a bits mask on a I/O port.
 *
 * @param[in] port      port identifier
 * @param[in] bits      bits to be written on the specified port
 *
 * @notapi
 */
#define pal_lld_writeport(port, bits)                                       \
  _pal_lld_write(port, PAL_WHOLE_PORT, bits)

/**
 * @brief   Sets a bits mask on a I/O port.
 *
 * @param[in] port      port identifier
 * @param[in] bits      bits to be ORed on the specified port
 *
 * @notapi
 */
#define pal_lld_setport(port, bits)                                         \
  _pal_lld_write(port, bits, PAL_WHOLE_PORT)

/**
 * @brief   Clears a bits mask on a I/O port.
 *
 * @param[in] port      port identifier
 * @param[in] bits      bits to be cleared on the specified port
 *
 * @notapi
 */
#define pal_lld_clearport(port, bits)                                       \
  _pal_lld_write(port, bits, 0U)

/**
 * @brief   Writes a group of bits.
 *
 * @param[in] port      port identifier
 * @param[in] mask      group mask
 * @param[in] offset    group bit offset within the port
 * @param[in] bits      bits to be written. Values exceeding the group width
 *                      are masked.
 *
 * @notapi
 */
#define pal_lld_writegroup(port, mask, offset, bits)                        \
  _pal_lld_write(port, (mask) << (offset), (bits) << (offset))

/**
 * @brief   Pads group mode setup.
 * @details This function programs a pads group belonging to the same port
 *          with the specified mode.
 *
 * @param[in] port      port identifier
 * @param[in] mask      group mask
 * @param[in] offset    group bit offset within the port
 * @param[in] mode      group mode
 *
 * @notapi
 */
#define pal_lld_setgroupmode(port, mask, offset, mode)                      \
  _pal_lld_setgroupmode(port, (mask) << (offset), mode)

/**
 * @brief   Reads a logical state from an I/O pad.
 *
 * @param[in] port      port identifier
 * @param[in] pad       pad number within the port
 * @return              The logical state.
 * @retval PAL_LOW      low logical state.
 * @retval PAL_HIGH     high logical state.
 *
 * @notapi
 */
#define pal_lld_readpad(port, pad)                                          \
  (SIU.GPDI[PAL_SPC5_PCR(port, pad)])

/**
 * @brief   Writes a logical state on an output pad.
 *
 * @param[in] port      port identifier
 * @param[in] pad       pad number within the port
 * @param[in] bit       logical value, the value must be @p PAL_LOW or
 *                      @p PAL_HIGH
 *
 * @notapi
 */
#define pal_lld_writepad(port, pad, bit)                                    \
  (SIU.GPDO[PAL_SPC5_PCR(port, pad)] = (uint8_t)(bit))

/**
 * @brief   Sets a pad logical state to @p PAL_HIGH.
 *
 * @param[in] port      port identifier
 * @param[in] pad       pad number within the port
 *
 * @notapi
 */
#define pal_lld_setpad(port, pad) pal_lld_writepad(port, pad, PAL_HIGH)

/**
 * @brief   Clears a pad logical state to @p PAL_LOW.
 *
 * @param[in] port      port identifier
 * @param[in] pad       pad number within the port
 *
 * @notapi
 */
#define pal_lld_clearpad(port, pad) pal_lld_writepad(port, pad, PAL_LOW)

/**
 * @brief   Toggles a pad logical state.
 *
 * @param[in] port      port identifier
 * @param[in] pad       pad number within the port
 *
 * @notapi
 */
#define pal_lld_togglepad(port, pad)                                        \
  pal_lld_writepad(port, pad, SIU.GPDO[PAL_SPC5_PCR(port, pad)] ^ 1U)

/**
 * @brief   Pad mode setup.
 * @details This function programs a pad with the specified mode.
 *
 * @param[in] port      port identifier
 * @param[in] pad       pad number within the port
 * @param[in] mode      pad mode
 *
 * @notapi
 */
#define pal_lld_setpadmode(port, pad, mode)                                 \
  (SIU.PCR[PAL_SPC5_PCR(port, pad)] = (mode))

#if !defined(__DOXYGEN__)
extern const PALConfig pal_default_config;
#endif

#ifdef __cplusplus
extern "C" {
#endif
  void _pal_lld_init(const PALConfig *config);
  ioportmask_t _pal_lld_read(const volatile uint32_t *regs, ioportid_t port);
  void _pal_lld_write(ioportid_t port, uint32_t mask, uint32_t bits);
  void _pal_lld_setgroupmode(ioportid_t port, uint32_t mask, iomode_t mode);
#ifdef __cplusplus
}
#endif

#endif /* HAL_USE_PAL */

#endif /* HAL_PAL_LLD_H */

/** @} */
