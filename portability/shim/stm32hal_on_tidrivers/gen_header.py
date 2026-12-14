#!/usr/bin/env python3
"""Writes stm32_hal_tidrivers.h from the MSPM0 layer's stm32_hal_mspm0.h: ST's constants and prototypes are carried over where they do not
name MSPM0 registers; the instance types, the interrupt names and the DriverLib macros are this layer's own (tidrivers_head.h / tidrivers_tail.h).
  gen_header.py <path to stm32_hal_mspm0.h> > stm32_hal_tidrivers.h"""
import re, sys, os
HERE = os.path.dirname(os.path.abspath(__file__))
S = open(sys.argv[1]).read().split("\n")
def cut(a, b, drop=()):
    i = next(n for n, l in enumerate(S) if a in l); j = next(n for n, l in enumerate(S) if n >= i and b in l)
    return [l for l in S[i:j + 1] if "DL_" not in l and not any(d in l for d in drop)]
o = [open(os.path.join(HERE, "tidrivers_head.h")).read()]
o += ["/* ---- system and time ---- */"] + cut("HAL_StatusTypeDef HAL_Init(void)", "void HAL_Delay(uint32_t ms)")
o += ["void HAL_NVIC_SetPriority(int irq, uint32_t preempt, uint32_t sub);", "void fr_nvic_enable(int irq);", "void fr_nvic_disable(int irq);",
      "#define HAL_NVIC_EnableIRQ(i)  fr_nvic_enable((int)(i))", "#define HAL_NVIC_DisableIRQ(i) fr_nvic_disable((int)(i))", "#define HAL_NVIC_SystemReset() NVIC_SystemReset()"]
# every ST interrupt name is accepted: TI Drivers own the vectors and call the HAL callbacks themselves
irq = []
for l in S:
    m = re.match(r"#define\s+(\w+_IRQn)\b", l)
    if m: irq.append(m.group(1))
o += ["/* ST interrupt names: accepted with no effect; the TI Drivers own the vectors and call the HAL callbacks */"] + ["#define %s FR_IRQ_NONE" % n for n in sorted(set(irq))]
o += ["", "/* ---- GPIO and EXTI ---- */"] + cut("typedef enum { GPIO_PIN_RESET", "void HAL_GPIO_EXTI_Falling_Callback")
o += ["", "/* ---- UART ---- */"] + cut("#define UART_WORDLENGTH_8B", "#define HAL_UART_GetState")
o += ["", "/* ---- I2C ---- */"] + cut("#define I2C_MEMADD_SIZE_8BIT", "#define HAL_I2C_GetError")
o += ["", "/* ---- SPI ---- */"] + cut("#define SPI_MODE_MASTER", "#define HAL_SPI_GetError")
o += ["", "/* ---- ADC ---- */"] + cut("#define ADC_RESOLUTION_12B", "#define HAL_ADC_GetError")
o += ["", "/* ---- TIM ---- */"] + cut("#define TIM_CHANNEL_1 ", "void HAL_TIM_IC_MspInit")
o += ["", "/* ---- DMA ---- */"] + cut("#define DMA_MEMORY_TO_MEMORY", "#define DMA2_Stream7")
o += cut("HAL_StatusTypeDef HAL_DMA_Init", "uint32_t HAL_DMA_GetError") + ["#define HAL_DMA_GetState(h) ((h)->State)"]
o += ["", "/* ---- flash and IWDG ---- */"] + cut("#define FLASH_PAGE_SIZE", "uint32_t HAL_FLASH_GetError") + cut("typedef struct { uint32_t Prescaler, Reload, Window; } IWDG_InitTypeDef", "HAL_StatusTypeDef HAL_IWDG_Refresh")
o += [open(os.path.join(HERE, "tidrivers_tail.h")).read()]
print("\n".join(o))
