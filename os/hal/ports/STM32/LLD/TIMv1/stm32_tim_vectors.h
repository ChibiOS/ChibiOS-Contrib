/*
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
 * @file    TIMv1/stm32_tim_vectors.h
 * @brief   Per-timer names for the vectors shared between timers.
 * @note    Two timers sharing a vector cannot be used at the same time.
 */

#ifndef STM32_TIM_VECTORS_H
#define STM32_TIM_VECTORS_H

#if !defined(STM32_TIM1_UP_HANDLER)
#if defined(STM32_TIM1_UP_TIM10_HANDLER)
#define STM32_TIM1_UP_HANDLER               STM32_TIM1_UP_TIM10_HANDLER
#define STM32_TIM1_UP_NUMBER                STM32_TIM1_UP_TIM10_NUMBER
#elif defined(STM32_TIM1_UP_TIM16_HANDLER)
#define STM32_TIM1_UP_HANDLER               STM32_TIM1_UP_TIM16_HANDLER
#define STM32_TIM1_UP_NUMBER                STM32_TIM1_UP_TIM16_NUMBER
#endif
#endif

#if !defined(STM32_TIM8_UP_HANDLER)
#if defined(STM32_TIM8_UP_TIM13_HANDLER)
#define STM32_TIM8_UP_HANDLER               STM32_TIM8_UP_TIM13_HANDLER
#define STM32_TIM8_UP_NUMBER                STM32_TIM8_UP_TIM13_NUMBER
#endif
#endif

#if !defined(STM32_TIM9_HANDLER)
#if defined(STM32_TIM1_BRK_TIM9_HANDLER)
#define STM32_TIM9_HANDLER                  STM32_TIM1_BRK_TIM9_HANDLER
#define STM32_TIM9_NUMBER                   STM32_TIM1_BRK_TIM9_NUMBER
#endif
#endif

#if !defined(STM32_TIM10_HANDLER)
#if defined(STM32_TIM1_UP_TIM10_HANDLER)
#define STM32_TIM10_HANDLER                 STM32_TIM1_UP_TIM10_HANDLER
#define STM32_TIM10_NUMBER                  STM32_TIM1_UP_TIM10_NUMBER
#endif
#endif

#if !defined(STM32_TIM11_HANDLER)
#if defined(STM32_TIM1_TRGCO_TIM11_HANDLER)
#define STM32_TIM11_HANDLER                 STM32_TIM1_TRGCO_TIM11_HANDLER
#define STM32_TIM11_NUMBER                  STM32_TIM1_TRGCO_TIM11_NUMBER
#endif
#endif

#if !defined(STM32_TIM12_HANDLER)
#if defined(STM32_TIM8_BRK_TIM12_HANDLER)
#define STM32_TIM12_HANDLER                 STM32_TIM8_BRK_TIM12_HANDLER
#define STM32_TIM12_NUMBER                  STM32_TIM8_BRK_TIM12_NUMBER
#endif
#endif

#if !defined(STM32_TIM13_HANDLER)
#if defined(STM32_TIM8_UP_TIM13_HANDLER)
#define STM32_TIM13_HANDLER                 STM32_TIM8_UP_TIM13_HANDLER
#define STM32_TIM13_NUMBER                  STM32_TIM8_UP_TIM13_NUMBER
#endif
#endif

#if !defined(STM32_TIM14_HANDLER)
#if defined(STM32_TIM8_TRGCO_TIM14_HANDLER)
#define STM32_TIM14_HANDLER                 STM32_TIM8_TRGCO_TIM14_HANDLER
#define STM32_TIM14_NUMBER                  STM32_TIM8_TRGCO_TIM14_NUMBER
#endif
#endif

#endif /* STM32_TIM_VECTORS_H */
