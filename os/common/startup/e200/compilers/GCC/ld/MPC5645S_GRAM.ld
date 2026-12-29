/*
    ChibiOS - Copyright (C) 2006..2026 Giovanni Di Sirio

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
 * MPC5645S memory setup, everything in the RAMs. The image is loaded and
 * started by a debugger, the flash is not used.
 */
MEMORY
{
    flash     : org = 0x60000000, len = 512k    /* Graphics RAM, code.*/
    ram       : org = 0x40000000, len = 64k
    gram      : org = 0x60080000, len = 512k    /* Graphics RAM.*/
}

INCLUDE rules_z4.ld

/* Graphics RAM section, it is neither loaded nor cleared by the startup
   code.*/
SECTIONS
{
    .gram (NOLOAD) : ALIGN(8)
    {
        __gram_base__ = .;
        *(.gram)
        *(.gram.*)
        . = ALIGN(8);
        __gram_free__ = .;
    } > gram
}

__gram_end__            = ORIGIN(gram) + LENGTH(gram);
