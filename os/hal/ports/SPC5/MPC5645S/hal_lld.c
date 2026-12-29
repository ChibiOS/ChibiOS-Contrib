/*
    SPC5 HAL - Copyright (C) 2013 STMicroelectronics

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
 * @file    MPC5645S/hal_lld.c
 * @brief   MPC5645S HAL subsystem low level driver source.
 *
 * @addtogroup HAL
 * @{
 */

#include "hal.h"

/*===========================================================================*/
/* Driver local definitions.                                                 */
/*===========================================================================*/

/**
 * @brief   Size in words of the code to be copied in RAM.
 */
#define STORE_FUNC_WORDS            8

/*===========================================================================*/
/* Driver exported variables.                                                */
/*===========================================================================*/

/*===========================================================================*/
/* Driver local variables and types.                                         */
/*===========================================================================*/

#if !SPC5_NO_INIT || defined(__DOXYGEN__)
typedef void (*storefunc_t)(volatile uint32_t *p, uint32_t w);

/**
 * @brief   RAM buffer for the store function, it takes one cache line.
 */
static uint32_t store_func[STORE_FUNC_WORDS] __attribute__((aligned(32)));
#endif

/*===========================================================================*/
/* Driver local functions.                                                   */
/*===========================================================================*/

#if !SPC5_NO_INIT || defined(__DOXYGEN__)
/*
 * Special function to be copied in RAM, the read makes sure that the write
 * is completed before returning to the flash.
 */
static void do_word_store(volatile uint32_t *p, uint32_t w) {

  *p = w;
  (void)*p;
}

/**
 * @brief   Flash controller setup.
 * @note    The PFCRx registers cannot be written by code running from the
 *          flash memory.
 */
static void flash_setup(void) {
  const volatile uint32_t *sp = (const volatile uint32_t *)(uint32_t)do_word_store;
  storefunc_t storefunc;
  unsigned i;

  /* Copying the store function in RAM, the instructions cache is not
     coherent with the RAM.*/
  for (i = 0U; i < STORE_FUNC_WORDS; i++) {
    store_func[i] = sp[i];
  }
  asm volatile ("msync" : : : "memory");
  asm volatile ("icbi    0, %0" : : "r" (store_func));
  asm volatile ("msync" : : : "memory");

  /* The address is hidden to the compiler, it would use a relative branch
     but the RAM is too far from the flash.*/
  asm volatile ("" : "=r" (storefunc) : "0" (store_func));
  storefunc(&CFLASH_0.PFCR0, SPC5_CFLASH_PFCR0);
  storefunc(&CFLASH_0.PFCR1, SPC5_CFLASH_PFCR1);
}
#endif /* !SPC5_NO_INIT */

/*===========================================================================*/
/* Driver interrupt handlers.                                                */
/*===========================================================================*/

/*===========================================================================*/
/* Driver exported functions.                                                */
/*===========================================================================*/

/**
 * @brief   Low level HAL driver initialization.
 *
 * @notapi
 */
void hal_lld_init(void) {
  uint32_t n;

#if !SPC5_NO_INIT
  /* The system is switched to the RUN0 mode, the default for normal
     operations.*/
  if (halSPCSetRunMode(SPC5_RUNMODE_RUN0) == OSAL_FAILED) {
    SPC5_CLOCK_FAILURE_HOOK();
  }
#endif

  /* Decrementer timer initialized for system tick use, note, it is
     initialized here because in the OSAL layer the system clock frequency
     is not yet known.*/
  n = halSPCGetSystemClock() / OSAL_ST_FREQUENCY;
  port_write_spr(22, n);                            /* Init. DEC register.  */
  port_write_spr(54, n);                            /* Init. DECAR register.*/
  n = 0x04400000;                                   /* DIE ARE bits.        */
  port_write_spr(340, n);                           /* TCR register.        */

  /* TB counter enabled for debug and measurements.*/
  n = 0x4000;                                       /* TBEN bit.            */
  port_write_spr(1008, n);                          /* HID0 register.       */
}

/**
 * @brief   MPC5645S clocks and PLL initialization.
 * @note    All the involved constants come from the file @p board.h and
 *          @p hal_lld.h
 * @note    This function must be invoked only after the system reset.
 * @note    This function is executed before the BSS and DATA segments
 *          initialization.
 *
 * @special
 */
void spc_clock_init(void) {

#if !SPC5_NO_INIT
#if SPC5_DISABLE_WATCHDOG
  /* SWT disabled, this is done as first thing because the timeout is short.*/
  SWT.SR = 0xC520;
  SWT.SR = 0xD928;
  SWT.CR = 0x8000010A;
#endif

  /* Waiting for IRC stabilization before attempting anything else.*/
  while ((ME.GS & SPC5_ME_GS_FIRC) == 0U)
    ;

  /* SSCM initialization. Setting up the most restrictive handling of
     invalid accesses to peripherals.*/
  SSCM.ERROR = 3;                               /* PAE and RAE bits.        */

  /* RGM errors clearing.*/
  RGM.FES = 0xFFFF;
  RGM.DES = 0xFFFF;

  /* The system must be in DRUN mode on entry, if this is not the case then
     it is considered a serious anomaly.*/
  if ((ME.GS & SPC5_ME_GS_MODE_MASK) != SPC5_ME_GS_MODE(SPC5_RUNMODE_DRUN)) {
    SPC5_CLOCK_FAILURE_HOOK();
  }

  /* Oscillator divider setup.*/
  CGM.FXOSC_CTL = (CGM.FXOSC_CTL & ~SPC5_FXOSC_CTL_OSCDIV_MASK) |
                  SPC5_FXOSC_CTL_OSCDIV(SPC5_XOSCDIV_VALUE - 1U);

#if defined(SPC5_OSC_BYPASS)
  /* If the board is equipped with an oscillator instead of a xtal then the
     bypass must be activated.*/
  CGM.FXOSC_CTL |= SPC5_FXOSC_CTL_OSCBYP;
#endif /* SPC5_OSC_BYPASS */

  /* Setting the various dividers.*/
  CGM.SC_DC[0] = SPC5_CGM_SC_DC0;
  CGM.SC_DC[1] = SPC5_CGM_SC_DC1;
  CGM.SC_DC[2] = SPC5_CGM_SC_DC2;

  /* Initialization of the FMPLLs settings, frequency modulation is not
     used. The system clock is progressively switched to FMPLL0.*/
  CGM.FMPLL[0].CR = SPC5_FMPLL_IDF(SPC5_FMPLL0_IDF_VALUE) |
                    SPC5_FMPLL0_ODF |
                    SPC5_FMPLL_NDIV(SPC5_FMPLL0_NDIV_VALUE) |
                    SPC5_FMPLL_EN_PLL_SW |
                    SPC5_FMPLL_PLL_FAIL_MASK;
  CGM.FMPLL[0].MR = 0;
  CGM.FMPLL[1].CR = SPC5_FMPLL_IDF(SPC5_FMPLL1_IDF_VALUE) |
                    SPC5_FMPLL1_ODF |
                    SPC5_FMPLL_NDIV(SPC5_FMPLL1_NDIV_VALUE) |
                    SPC5_FMPLL_PLL_FAIL_MASK;
  CGM.FMPLL[1].MR = 0;

  /* Run modes initialization.*/
  ME.IS      = SPC5_ME_IS_ICONF;                /* Resetting I_ICONF status.*/
  ME.MER     = SPC5_ME_ME_BITS |                /* Enabled run modes.       */
               SPC5_ME_ME_RESET | SPC5_ME_ME_SAFE |
               SPC5_ME_ME_DRUN  | SPC5_ME_ME_RUN0;
  ME.TEST    = SPC5_ME_TEST_MC_BITS;            /* TEST run mode.           */
  ME.SAFE    = SPC5_ME_SAFE_MC_BITS;            /* SAFE run mode.           */
  ME.DRUN    = SPC5_ME_DRUN_MC_BITS;            /* DRUN run mode.           */
  ME.RUN[0]  = SPC5_ME_RUN0_MC_BITS;            /* RUN0 run mode.           */
  ME.RUN[1]  = SPC5_ME_RUN1_MC_BITS;            /* RUN1 run mode.           */
  ME.RUN[2]  = SPC5_ME_RUN2_MC_BITS;            /* RUN2 run mode.           */
  ME.RUN[3]  = SPC5_ME_RUN3_MC_BITS;            /* RUN3 run mode.           */
  ME.HALT    = SPC5_ME_HALT_MC_BITS;            /* HALT run mode.           */
  ME.STOP    = SPC5_ME_STOP_MC_BITS;            /* STOP run mode.           */
  ME.STANDBY = SPC5_ME_STANDBY_MC_BITS;         /* STANDBY run mode.        */
  if ((ME.IS & SPC5_ME_IS_ICONF) != 0U) {
    /* Configuration rejected.*/
    SPC5_CLOCK_FAILURE_HOOK();
  }

  /* Peripherals run and low power modes initialization.*/
  ME.RUNPC[0] = SPC5_ME_RUN_PC0_BITS;
  ME.RUNPC[1] = SPC5_ME_RUN_PC1_BITS;
  ME.RUNPC[2] = SPC5_ME_RUN_PC2_BITS;
  ME.RUNPC[3] = SPC5_ME_RUN_PC3_BITS;
  ME.RUNPC[4] = SPC5_ME_RUN_PC4_BITS;
  ME.RUNPC[5] = SPC5_ME_RUN_PC5_BITS;
  ME.RUNPC[6] = SPC5_ME_RUN_PC6_BITS;
  ME.RUNPC[7] = SPC5_ME_RUN_PC7_BITS;
  ME.LPPC[0]  = SPC5_ME_LP_PC0_BITS;
  ME.LPPC[1]  = SPC5_ME_LP_PC1_BITS;
  ME.LPPC[2]  = SPC5_ME_LP_PC2_BITS;
  ME.LPPC[3]  = SPC5_ME_LP_PC3_BITS;
  ME.LPPC[4]  = SPC5_ME_LP_PC4_BITS;
  ME.LPPC[5]  = SPC5_ME_LP_PC5_BITS;
  ME.LPPC[6]  = SPC5_ME_LP_PC6_BITS;
  ME.LPPC[7]  = SPC5_ME_LP_PC7_BITS;

  /* CFLASH settings.*/
  flash_setup();

  /* RAM settings, one wait state is required for the higher frequencies. The
     setting must not be changed while the RAM is being accessed.*/
#if SPC5_FMPLL0_SYSCLK > SPC5_RAM_0WS_CLK_MAX
  asm volatile ("msync" : : : "memory");
  ECSM.MUDCR |= SPC5_ECSM_MUDCR_RAM_WS;
  asm volatile ("msync" : : : "memory");
#endif

  /* Switches again to DRUN mode (current mode) in order to update the
     settings.*/
  if (halSPCSetRunMode(SPC5_RUNMODE_DRUN) == OSAL_FAILED) {
    SPC5_CLOCK_FAILURE_HOOK();
  }
#endif /* !SPC5_NO_INIT */
}

/**
 * @brief   Switches the system to the specified run mode.
 *
 * @param[in] mode      one of the possible run modes
 *
 * @return              The operation status.
 * @retval OSAL_SUCCESS   if the switch operation has been completed.
 * @retval OSAL_FAILED    if the switch operation failed.
 */
bool halSPCSetRunMode(spc5_runmode_t mode) {

  /* Clearing the status register bits.*/
  ME.IS = SPC5_ME_IS_IMODE | SPC5_ME_IS_MTC;

  /* Starts a transition process.*/
  ME.MCTL = SPC5_ME_MCTL_MODE((uint32_t)mode) | SPC5_ME_MCTL_KEY;
  ME.MCTL = SPC5_ME_MCTL_MODE((uint32_t)mode) | SPC5_ME_MCTL_KEY_INV;

  /* Waits for the mode switch or an error condition.*/
  while (true) {
    uint32_t r = ME.IS;
    if ((r & SPC5_ME_IS_MTC) != 0U) {
      return OSAL_SUCCESS;
    }
    if ((r & SPC5_ME_IS_IMODE) != 0U) {
      return OSAL_FAILED;
    }
  }
}

/**
 * @brief   Changes the clock mode of a peripheral.
 * @note    The new setting is active on return.
 *
 * @param[in] n         index of the @p PCTL register
 * @param[in] pctl      new value for the @p PCTL register
 *
 * @notapi
 */
void halSPCSetPeripheralClockMode(uint32_t n, uint32_t pctl) {
  /* The setting is applied by a transition to the current mode.*/
  ME.PCTL[n] = (uint8_t)pctl;
  (void)halSPCSetRunMode((spc5_runmode_t)(ME.MCTL >> 28));
}

#if !SPC5_NO_INIT || defined(__DOXYGEN__)
/**
 * @brief   Returns the system clock under the current run mode.
 * @note    The application must provide this function if @p SPC5_NO_INIT is
 *          enabled.
 *
 * @return              The system clock in Hertz.
 */
uint32_t halSPCGetSystemClock(void) {

  switch (ME.GS & SPC5_ME_GS_SYSCLK_MASK) {
  case SPC5_ME_GS_SYSCLK_IRC:
    return SPC5_IRC_CLK;
  case SPC5_ME_GS_SYSCLK_DIVXOSC:
    return SPC5_XOSC_CLK / SPC5_XOSCDIV_VALUE;
  case SPC5_ME_GS_SYSCLK_FMPLL0:
    return SPC5_FMPLL0_SYSCLK;
  default:
    return 0;
  }
}
#endif /* !SPC5_NO_INIT */

/** @} */
