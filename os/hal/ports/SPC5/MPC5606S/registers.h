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
 * @file    MPC5606S/registers.h
 * @brief   MPC5606S registers used by the HAL.
 * @note    Only the modules handled by this platform are defined.
 *
 * @addtogroup HAL
 * @{
 */

#ifndef REGISTERS_H
#define REGISTERS_H

#include <stdint.h>

/*===========================================================================*/
/* Registers blocks.                                                         */
/*===========================================================================*/

/**
 * @brief   System Integration Unit Lite.
 */
typedef struct {
  volatile uint32_t         reserved0000;       /* 0x0000 */
  volatile uint32_t         MIDR1;              /* 0x0004 */
  volatile uint32_t         MIDR2;              /* 0x0008 */
  volatile uint32_t         reserved000C[2];
  volatile uint32_t         ISR;                /* 0x0014 */
  volatile uint32_t         IRER;               /* 0x0018 */
  volatile uint32_t         reserved001C[3];
  volatile uint32_t         IREER;              /* 0x0028 */
  volatile uint32_t         IFEER;              /* 0x002C */
  volatile uint32_t         IFER;               /* 0x0030 */
  volatile uint32_t         reserved0034[3];
  volatile uint16_t         PCR[133];           /* 0x0040 */
  volatile uint16_t         reserved014A;
  volatile uint32_t         reserved014C[237];
  volatile uint8_t          PSMI[44];           /* 0x0500 */
  volatile uint32_t         reserved052C[53];
  volatile uint8_t          GPDO[136];          /* 0x0600 */
  volatile uint32_t         reserved0688[94];
  volatile uint8_t          GPDI[136];          /* 0x0800 */
  volatile uint32_t         reserved0888[222];
  volatile uint32_t         PGPDO[5];           /* 0x0C00 */
  volatile uint32_t         reserved0C14[11];
  volatile uint32_t         PGPDI[5];           /* 0x0C40 */
  volatile uint32_t         reserved0C54[11];
  volatile uint32_t         MPGPDO[9];          /* 0x0C80 */
} spc5_siul_t;

/**
 * @brief   System Status and Configuration Module.
 */
typedef struct {
  volatile uint16_t         STATUS;             /* 0x0000 */
  volatile uint16_t         MEMCONFIG;          /* 0x0002 */
  volatile uint16_t         reserved0004;
  volatile uint16_t         ERROR;              /* 0x0006 */
} spc5_sscm_t;

/**
 * @brief   Mode Entry module.
 */
typedef struct {
  volatile uint32_t         GS;                 /* 0x0000 */
  volatile uint32_t         MCTL;               /* 0x0004 */
  volatile uint32_t         MER;                /* 0x0008 */
  volatile uint32_t         IS;                 /* 0x000C */
  volatile uint32_t         IM;                 /* 0x0010 */
  volatile uint32_t         IMTS;               /* 0x0014 */
  volatile uint32_t         DMTS;               /* 0x0018 */
  volatile uint32_t         reserved001C[2];
  volatile uint32_t         TEST;               /* 0x0024 */
  volatile uint32_t         SAFE;               /* 0x0028 */
  volatile uint32_t         DRUN;               /* 0x002C */
  volatile uint32_t         RUN[4];             /* 0x0030 */
  volatile uint32_t         HALT;               /* 0x0040 */
  volatile uint32_t         reserved0044;
  volatile uint32_t         STOP;               /* 0x0048 */
  volatile uint32_t         reserved004C[2];
  volatile uint32_t         STANDBY;            /* 0x0054 */
  volatile uint32_t         reserved0058[2];
  volatile uint32_t         PS[4];              /* 0x0060 */
  volatile uint32_t         reserved0070[4];
  volatile uint32_t         RUNPC[8];           /* 0x0080 */
  volatile uint32_t         LPPC[8];            /* 0x00A0 */
  volatile uint8_t          PCTL[144];          /* 0x00C0 */
} spc5_me_t;

/**
 * @brief   Clock Generation Module.
 */
typedef struct {
  volatile uint32_t         FXOSC_CTL;          /* 0x0000 */
  volatile uint32_t         reserved0004[23];
  volatile uint32_t         FIRC_CTL;           /* 0x0060 */
  volatile uint32_t         reserved0064[15];
  struct {
    volatile uint32_t       CR;                 /* 0x00A0, 0x00C0 */
    volatile uint32_t       MR;                 /* 0x00A4, 0x00C4 */
    volatile uint32_t       reserved0008[6];
  } FMPLL[2];
  volatile uint32_t         reserved00E0[164];
  volatile uint32_t         OC_EN;              /* 0x0370 */
  volatile uint8_t          OCDS_SC;            /* 0x0374 */
  volatile uint8_t          reserved0375[3];
  volatile uint8_t          SC_SS;              /* 0x0378 */
  volatile uint8_t          reserved0379[3];
  volatile uint8_t          SC_DC[4];           /* 0x037C */
  struct {
    volatile uint32_t       SC;                 /* 0x0380 + n * 8 */
    volatile uint8_t        DC;                 /* 0x0384 + n * 8 */
    volatile uint8_t        reserved0005[3];
  } AC[4];
} spc5_cgm_t;

/**
 * @brief   Reset Generation Module.
 */
typedef struct {
  volatile uint16_t         FES;                /* 0x0000 */
  volatile uint16_t         DES;                /* 0x0002 */
} spc5_rgm_t;

/**
 * @brief   Software Watchdog Timer.
 */
typedef struct {
  volatile uint32_t         CR;                 /* 0x0000 */
  volatile uint32_t         IR;                 /* 0x0004 */
  volatile uint32_t         TO;                 /* 0x0008 */
  volatile uint32_t         WN;                 /* 0x000C */
  volatile uint32_t         SR;                 /* 0x0010 */
  volatile uint32_t         CO;                 /* 0x0014 */
} spc5_swt_t;

/**
 * @brief   Periodic Interrupt Timer.
 */
typedef struct {
  volatile uint32_t         MCR;                /* 0x0000 */
  volatile uint32_t         reserved0004[63];
  struct {
    volatile uint32_t       LDVAL;              /* 0x0100 + n * 16 */
    volatile uint32_t       CVAL;               /* 0x0104 + n * 16 */
    volatile uint32_t       TCTRL;              /* 0x0108 + n * 16 */
    volatile uint32_t       TFLG;               /* 0x010C + n * 16 */
  } CH[4];
} spc5_pit_t;

/*===========================================================================*/
/* Modules.                                                                  */
/*===========================================================================*/

#define SIU                     (*(spc5_siul_t *)0xC3F90000U)
#define SSCM                    (*(spc5_sscm_t *)0xC3FD8000U)
#define ME                      (*(spc5_me_t *)0xC3FDC000U)
#define CGM                     (*(spc5_cgm_t *)0xC3FE0000U)
#define RGM                     (*(spc5_rgm_t *)0xC3FE4000U)
#define PIT                     (*(spc5_pit_t *)0xC3FF0000U)
#define SWT                     (*(spc5_swt_t *)0xFFF38000U)

#endif /* REGISTERS_H */

/** @} */
