#!/usr/bin/env python3
"""Writes stm32_hal_types.h: ST's configuration structures (the `*_InitTypeDef` family) as one superset per type, so CubeMX-style code
that fills `huart.Init.OneBitSampling` or `RCC_OscInitStruct.PLL.PLLN` compiles whichever ST family it was written for. Fields are the
union over the families given, in the order of the first family that has them, then the later families' extra fields.
Only field names and types are read from ST's headers (a scratch clone, never kept in this repository).

  python3 gen_types.py <stm32f4xx_hal_driver/Inc> <stm32g0xx_hal_driver/Inc> ... > stm32_hal_types.h

Handle types (`*_HandleTypeDef`) are written by hand in stm32_hal_mspm0.h because their extra fields change what the layer does.
"""
import glob, os, re, sys

WANT = ["GPIO_InitTypeDef", "UART_InitTypeDef", "UART_AdvFeatureInitTypeDef", "UART_WakeUpTypeDef", "TIM_Base_InitTypeDef", "TIM_OC_InitTypeDef", "TIM_IC_InitTypeDef",
        "TIM_OnePulse_InitTypeDef", "TIM_Encoder_InitTypeDef", "TIM_MasterConfigTypeDef", "TIM_SlaveConfigTypeDef", "TIM_BreakDeadTimeConfigTypeDef",
        "TIM_BreakInputConfigTypeDef", "TIM_ClearInputConfigTypeDef", "TIM_ClockConfigTypeDef", "TIM_HallSensor_InitTypeDef", "TIMEx_BreakInputConfigTypeDef",
        "ADC_InitTypeDef", "ADC_ChannelConfTypeDef", "ADC_AnalogWDGConfTypeDef", "ADC_OversamplingTypeDef", "ADC_InjectionConfTypeDef", "ADC_MultiModeTypeDef",
        "RTC_InitTypeDef", "CRC_InitTypeDef", "I2C_InitTypeDef", "SPI_InitTypeDef", "I2S_InitTypeDef", "DMA_InitTypeDef", "IWDG_InitTypeDef", "WWDG_InitTypeDef",
        "RCC_PLLInitTypeDef", "RCC_OscInitTypeDef", "RCC_ClkInitTypeDef", "RCC_PeriphCLKInitTypeDef", "RCC_CRSInitTypeDef", "RCC_CRSSynchroInfoTypeDef",
        "PWR_PVDTypeDef", "FLASH_OBProgramInitTypeDef", "FLASH_EraseInitTypeDef", "DAC_ChannelConfTypeDef", "DAC_SampleAndHoldConfTypeDef", "COMP_InitTypeDef",
        "LPTIM_InitTypeDef", "MPU_Region_InitTypeDef", "SMBUS_InitTypeDef", "RTC_TimeTypeDef", "RTC_DateTypeDef", "RTC_AlarmTypeDef", "RTC_TamperTypeDef",
        "EXTI_ConfigTypeDef", "OPAMP_InitTypeDef", "ADC_ChannelConfTypeDef_",
        # structures nested inside the ones above: without them a field like Init.Clock.Source would be a bare word
        "LPTIM_ClockConfigTypeDef", "LPTIM_ULPClockConfigTypeDef", "LPTIM_TriggerConfigTypeDef", "ADC_InjOversamplingTypeDef",
        "RCC_PLL2InitTypeDef", "RCC_PLLI2SInitTypeDef", "RCC_PLLSAIInitTypeDef", "RCC_PLLSAI1InitTypeDef", "RCC_PLLSAI2InitTypeDef"]
# fields left out of the small-chip build (FR_SMALL: 1 kB of RAM on the LP-MSPM0C1104). They belong to the F1 connectivity line, H7 and U5; with them
# RCC_OscInitTypeDef is 196 bytes and ST's SystemClock_Config, which holds one on its stack, overflowed the stack (logs/mspm0c1104/silent-cause-2026-12-12/).
SMALL_DROP = {"RCC_PLLInitTypeDef": ["PLLRGE", "PLLVCOSEL", "PLLFRACN", "PLLMBOOST"], "RCC_OscInitTypeDef": ["PLL2", "CSIState", "CSICalibrationValue", "MSIKClockRange", "SHSIState", "MSIKState", "LSI2CalibrationValue"]}
# RCC_PeriphCLKInitTypeDef is about 660 bytes as a union (127 fields); ST's HAL_LPTIM_MspInit holds one on its stack. The small-chip build keeps the fields of
# the G0, F0 and L0 families and leaves the rest out (the layer reads none of them: kernel clock choices change nothing).
SMALL_KEEP = {"RCC_PeriphCLKInitTypeDef": ["PeriphClockSelection", "RTCClockSelection", "CecClockSelection", "Usart1ClockSelection", "Usart2ClockSelection", "Usart3ClockSelection", "Lpuart1ClockSelection", "Lpuart2ClockSelection", "I2c1ClockSelection", "I2c2ClockSelection", "I2c3ClockSelection", "I2s1ClockSelection", "I2s2ClockSelection", "I2sClockSelection", "Lptim1ClockSelection", "Lptim2ClockSelection", "RngClockSelection", "AdcClockSelection", "Tim1ClockSelection", "Tim15ClockSelection", "UsbClockSelection", "FdcanClockSelection", "LCDClockSelection", "TIMPresSelection"]}
# types the layer defines by hand with a different meaning (kept out of the generated file)
HAND = {"GPIO_InitTypeDef", "FLASH_EraseInitTypeDef", "DMA_InitTypeDef", "IWDG_InitTypeDef", "CRC_InitTypeDef", "RTC_TimeTypeDef", "RTC_DateTypeDef", "RTC_AlarmTypeDef", "MPU_Region_InitTypeDef"}

types = {}      # name -> list of (ctype, fieldname, array)
order = {}
for inc in sys.argv[1:]:
    for path in sorted(glob.glob(os.path.join(inc, "stm32*xx_hal_*.h"))):
        t = open(path, errors="replace").read()
        t = re.sub(r"/\*.*?\*/", " ", t, flags=re.S)
        t = re.sub(r"//[^\n]*", " ", t)
        t = re.sub(r"(?m)^\s*#[^\n]*", " ", t)
        for m in re.finditer(r"typedef\s+struct\s*\w*\s*\{([^{}]*(?:\{[^{}]*\}[^{}]*)*)\}\s*([A-Za-z0-9_]+)\s*;", t):
            name, body = m.group(2), m.group(1)
            if name not in WANT: continue
            fields = types.setdefault(name, [])
            have = {f[1] for f in fields}
            for decl in body.split(";"):
                decl = re.sub(r"\s+", " ", decl).strip()
                if not decl or "{" in decl or "(" in decl: continue
                mm = re.match(r"^((?:volatile |const |struct |unsigned )*[A-Za-z_][A-Za-z0-9_]*(?: \*)?) ?(.+)$", decl)
                if not mm: continue
                ctype, names = mm.group(1).strip(), mm.group(2)
                for part in names.split(","):
                    part = part.strip()
                    pm = re.match(r"^(\*?)([A-Za-z_][A-Za-z0-9_]*)(\[[^\]]*\])?$", part)
                    if not pm: continue
                    fname = pm.group(2)
                    if fname in have: continue
                    have.add(fname)
                    fields.append((ctype + (" *" if pm.group(1) else ""), fname, pm.group(3) or ""))

BASIC = {"uint8_t", "uint16_t", "uint32_t", "int8_t", "int16_t", "int32_t", "FunctionalState", "FlagStatus", "uint64_t", "int"}
out = ["/* generated by gen_types.py from the field lists of ST's HAL structures (union over families). Do not edit; rerun the script. */",
       "#ifndef STM32_HAL_TYPES_H", "#define STM32_HAL_TYPES_H", "",
       "#ifdef FR_SMALL   /* fields of the F1 connectivity line, H7 and U5 are left out where RAM is 1 kB (gen_types.py SMALL_DROP) */", "#define FR_BIG(f)", "#else", "#define FR_BIG(f) f", "#endif", ""]
done = set(HAND)
def emit(n):
    if n in done or n not in types: return
    done.add(n)
    for ct, fn, arr in types[n]:
        base = ct.replace("*", "").replace("volatile", "").replace("const", "").strip()
        if base in types: emit(base)
    lines = []
    for ct, fn, arr in types[n]:
        base = ct.replace("*", "").replace("volatile", "").replace("const", "").replace("struct", "").strip()
        if base not in BASIC and base not in types and base not in ("RCC_PLLInitTypeDef",):
            ct = "void *" if "*" in ct else "uint32_t"   # a handle, callback or enumeration type the layer does not carry: a word holds a value, a pointer holds an address
        small_out = fn in SMALL_DROP.get(n, ()) or (n in SMALL_KEEP and fn not in SMALL_KEEP[n])
        lines.append(f"FR_BIG({ct} {fn}{arr};)" if small_out else f"{ct} {fn}{arr};")
    out.append(f"typedef struct {{ {' '.join(lines)} }} {n};")
for n in WANT: emit(n)
out += ["", "#endif"]
print("\n".join(out))
