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

#include "hal.h"

/**
 * @brief   Early initialization code.
 * @details Runs from Reset_Handler, on the platform's stack, before the
 *          platform has started the OS. Clocks are already set up by the
 *          platform.
 */
void __early_init(void) {

}

/**
 * @brief   Board-specific initialization code.
 * @note    Pads are left as the platform configured them for now. The
 *          keyboard matrix, LED and charger pads will be set up here once
 *          the drivers that use them exist.
 */
void boardInit(void) {

}
