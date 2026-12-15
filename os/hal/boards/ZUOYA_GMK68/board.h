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

/*
 * ZUOYA GMK68 (and PMO P75, same PCB family): INGCHIPS ING9168x ("RDM91683").
 * Pin facts come from the keyboard's stock firmware and were checked on the
 * hardware.
 */

#ifndef BOARD_H
#define BOARD_H

#define BOARD_ZUOYA_GMK68
#define BOARD_NAME                  "ZUOYA GMK68"

/* Known pads (chip GPIO numbers).*/
#define GMK68_PAD_LED_DATA          28U     /* SPI data to the RGB LED chain.*/
#define GMK68_PAD_LED_PWR_A         18U     /* LED power control.*/
#define GMK68_PAD_LED_PWR_B         27U     /* LED power control.*/
#define GMK68_PAD_CHARGE_STATUS     23U     /* Charger status (P75: GPIO26).*/
#define GMK68_PAD_EXTRA_COLUMN      2U      /* 17th keyscan column (in_col 2).*/

#if !defined(_FROM_ASM_)
#ifdef __cplusplus
extern "C" {
#endif
  void boardInit(void);
#ifdef __cplusplus
}
#endif
#endif /* _FROM_ASM_ */

#endif /* BOARD_H */
