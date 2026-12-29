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
 * @file    MPC5606S/hal_lld.c
 * @brief   MPC5606S HAL subsystem low level driver source.
 *
 * @addtogroup HAL
 * @{
 */

#include "hal.h"

/*===========================================================================*/
/* Driver local definitions.                                                 */
/*===========================================================================*/

/*===========================================================================*/
/* Driver exported variables.                                                */
/*===========================================================================*/

/*===========================================================================*/
/* Driver local variables and types.                                         */
/*===========================================================================*/

/*===========================================================================*/
/* Driver local functions.                                                   */
/*===========================================================================*/

/*===========================================================================*/
/* Driver interrupt handlers.                                                */
/*===========================================================================*/

/**
 * @brief   PIT channel 0 interrupt handler.
 *
 * @isr
 */
OSAL_IRQ_HANDLER(SPC5_PIT0_HANDLER) {

  OSAL_IRQ_PROLOGUE();

  /* Resets the PIT channel 0 IRQ flag.*/
  PIT.CH[0].TFLG = SPC5_PIT_TFLG_TIF;

  osalSysLockFromISR();
  osalOsTimerHandlerI();
  osalSysUnlockFromISR();

  OSAL_IRQ_EPILOGUE();
}

/*===========================================================================*/
/* Driver exported functions.                                                */
/*===========================================================================*/

/**
 * @brief   Low level HAL driver initialization.
 *
 * @notapi
 */
void hal_lld_init(void) {

#if !SPC5_NO_INIT
  /* The system is switched to the RUN0 mode, the default for normal
     operations.*/
  if (halSPCSetRunMode(SPC5_RUNMODE_RUN0) == OSAL_FAILED) {
    SPC5_CLOCK_FAILURE_HOOK();
  }
#endif

  /* PIT channel 0 initialization for Kernel ticks, the PIT is clocked in the
     DRUN, RUN0...RUN3 and HALT modes. It is initialized here because in the
     OSAL layer the system clock frequency is not yet known.*/
  halSPCSetPeripheralClockMode(SPC5_PIT_PCTL,
                               SPC5_ME_PCTL_RUN(2) | SPC5_ME_PCTL_LP(2));
  PIT.MCR         = SPC5_PIT_MCR_FRZ;   /* Enabled, stopped while debugging.*/
  PIT.CH[0].TCTRL = 0;
  PIT.CH[0].LDVAL = (halSPCGetSystemClock() / OSAL_ST_FREQUENCY) - 1U;
  PIT.CH[0].TFLG  = SPC5_PIT_TFLG_TIF;
  PIT.CH[0].TCTRL = SPC5_PIT_TCTRL_TIE | SPC5_PIT_TCTRL_TEN;
  INTC_PSR(SPC5_PIT0_NUMBER) = INTC_PSR_ENABLE(INTC_PSR_CORE0,
                                               SPC5_PIT0_IRQ_PRIORITY);
}

/**
 * @brief   MPC5606S clocks and PLL initialization.
 * @note    All the involved constants come from the file @p board.h and
 *          @p hal_lld.h
 * @note    This function must be invoked only after the system reset.
 * @note    This function is executed before the BSS and DATA segments
 *          initialization.
 * @note    The flash controller is not reprogrammed, its reset values are
 *          those recommended for the maximum system clock.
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
    return SPC5_FMPLL0_CLK;
  default:
    return 0;
  }
}
#endif /* !SPC5_NO_INIT */

/** @} */
