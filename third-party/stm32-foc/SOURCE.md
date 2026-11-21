# stm32-FOC (sirojudinMunir) math core and DRV8302 PWM driver, unmodified

Origin: https://github.com/sirojudinMunir/stm32-FOC, commit `307076901df3d39ada1242cd4817ea34a530f2d5` (2026-04-17), fetched 2026-11-13. License: MIT (`LICENSE`, copyright 2026 sirojudin munir).

Kept: the portable FOC math (`lib/FOC/FOC_math.*`, `FOC_config.*`), `lib/PID`, `lib/PLL`, `lib/SMO`, `lib/Digital_Filter`, and the STM32 HAL PWM driver `lib/DRV8302_Driver` (the file that calls `HAL_TIM_PWM_Start`, `HAL_TIMEx_PWMN_Start` and writes `TIMx->CCRn`). Left out: `FOC_utils.*` (the application state machine that needs the encoder, flash, CAN and FreeRTOS), the AS5047P encoder driver, HFI, MIDI, the HAL and FreeRTOS trees. No kept file is edited; `SHA256SUMS` lists them. Used by `ports/stm32-foc-c2000/`.
