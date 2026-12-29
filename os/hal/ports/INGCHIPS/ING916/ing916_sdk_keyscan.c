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
 * @file    ING916/ing916_sdk_keyscan.c
 * @brief   Compiles the INGCHIPS SDK's peripheral_keyscan.c with its warnings off.
 * @details The SDK files in os/common/ext/INGCHIPS are kept unmodified. They
 *          trigger warnings that projects building with -Werror (QMK) turn
 *          into errors, so each one is compiled through a file like this,
 *          with only those warnings disabled. One file per SDK source: they
 *          define static helpers with the same names.
 */

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wparentheses"
#pragma GCC diagnostic ignored "-Wstrict-prototypes"
#pragma GCC diagnostic ignored "-Wold-style-declaration"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-parameter"

#include "peripheral_keyscan.c"

#pragma GCC diagnostic pop
