/*
 *  ======== ti_drivers_config.h ========
 *  Configured TI-Drivers module declarations
 *
 *  The macros defines herein are intended for use by applications which
 *  directly include this header. These macros should NOT be hard coded or
 *  copied into library source code.
 *
 *  Symbols declared as const are intended for use with libraries.
 *  Library source code must extern the correct symbol--which is resolved
 *  when the application is linked.
 *
 *  DO NOT EDIT - This file is generated for the LP_EM_CC2340R5
 *  by the SysConfig tool.
 */
#ifndef ti_drivers_config_h
#define ti_drivers_config_h

#define CONFIG_SYSCONFIG_PREVIEW

#define CONFIG_LP_EM_CC2340R5
#ifndef DeviceFamily_CC23X0R5
#define DeviceFamily_CC23X0R5
#endif

#include <ti/devices/DeviceFamily.h>

#include <stdint.h>

/* support C++ sources */
#ifdef __cplusplus
extern "C" {
#endif


/*
 *  ======== ADC ========
 */

extern const uint_least8_t              CONFIG_ADC_0_CONST;
#define CONFIG_ADC_0                    0
extern const uint_least8_t              CONFIG_ADC_1_CONST;
#define CONFIG_ADC_1                    1
extern const uint_least8_t              CONFIG_ADC_2_CONST;
#define CONFIG_ADC_2                    2
extern const uint_least8_t              CONFIG_ADC_3_CONST;
#define CONFIG_ADC_3                    3
extern const uint_least8_t              CONFIG_ADC_4_CONST;
#define CONFIG_ADC_4                    4
#define CONFIG_TI_DRIVERS_ADC_COUNT     5


/*
 *  ======== GPIO ========
 */
#include <ti/drivers/GPIO.h>

#define GPIO_NUMBER_OF_CONFIGS 26

extern const uint_least8_t CONFIG_GPIO_S1_CONST;
#define CONFIG_GPIO_S1 10

/* Owned by CONFIG_UART2_0 as TX */
extern const uint_least8_t CONFIG_GPIO_UART2_0_TX_CONST;
#define CONFIG_GPIO_UART2_0_TX 20

/* Owned by CONFIG_UART2_0 as RX */
extern const uint_least8_t CONFIG_GPIO_UART2_0_RX_CONST;
#define CONFIG_GPIO_UART2_0_RX 22

/* Owned by CONFIG_I2C_0 as SDA */
extern const uint_least8_t CONFIG_GPIO_I2C_0_SDA_CONST;
#define CONFIG_GPIO_I2C_0_SDA 0

/* Owned by CONFIG_I2C_0 as SCL */
extern const uint_least8_t CONFIG_GPIO_I2C_0_SCL_CONST;
#define CONFIG_GPIO_I2C_0_SCL 24

/* Owned by CONFIG_SPI_0 as SCLK */
extern const uint_least8_t CONFIG_GPIO_SPI_0_SCLK_CONST;
#define CONFIG_GPIO_SPI_0_SCLK 18

/* Owned by CONFIG_SPI_0 as POCI */
extern const uint_least8_t CONFIG_GPIO_SPI_0_POCI_CONST;
#define CONFIG_GPIO_SPI_0_POCI 12

/* Owned by CONFIG_SPI_0 as PICO */
extern const uint_least8_t CONFIG_GPIO_SPI_0_PICO_CONST;
#define CONFIG_GPIO_SPI_0_PICO 13

/* Owned by CONFIG_ADC_0_CHANNEL as ADC_0_CHANNEL */
extern const uint_least8_t CONFIG_GPIO_ADC_0_CHANNEL_CONST;
#define CONFIG_GPIO_ADC_0_CHANNEL 5

/* Owned by CONFIG_ADC_1_CHANNEL as ADC_1_CHANNEL */
extern const uint_least8_t CONFIG_GPIO_ADC_1_CHANNEL_CONST;
#define CONFIG_GPIO_ADC_1_CHANNEL 2

/* Owned by CONFIG_ADC_2_CHANNEL as ADC_2_CHANNEL */
extern const uint_least8_t CONFIG_GPIO_ADC_2_CHANNEL_CONST;
#define CONFIG_GPIO_ADC_2_CHANNEL 1

/* Owned by CONFIG_ADC_3_CHANNEL as ADC_3_CHANNEL */
extern const uint_least8_t CONFIG_GPIO_ADC_3_CHANNEL_CONST;
#define CONFIG_GPIO_ADC_3_CHANNEL 25

/* Owned by CONFIG_ADC_4_CHANNEL as ADC_4_CHANNEL */
extern const uint_least8_t CONFIG_GPIO_ADC_4_CHANNEL_CONST;
#define CONFIG_GPIO_ADC_4_CHANNEL 23

/* Owned by CONFIG_LGPTIMER_0 as CH2 */
extern const uint_least8_t CONFIG_GPIO_LGPTIMER_0_CH2_CONST;
#define CONFIG_GPIO_LGPTIMER_0_CH2 14

/* Owned by CONFIG_LGPTIMER_1 as CH0N */
extern const uint_least8_t CONFIG_GPIO_LGPTIMER_1_CH0N_CONST;
#define CONFIG_GPIO_LGPTIMER_1_CH0N 15

/* Owned by CONFIG_LGPTIMER_2 as CH0 */
extern const uint_least8_t CONFIG_GPIO_LGPTIMER_2_CH0_CONST;
#define CONFIG_GPIO_LGPTIMER_2_CH0 11

/* Owned by CONFIG_LGPTIMER_3 as CH1N */
extern const uint_least8_t CONFIG_GPIO_LGPTIMER_3_CH1N_CONST;
#define CONFIG_GPIO_LGPTIMER_3_CH1N 21



/* The range of pins available on this device */
extern const uint_least8_t GPIO_pinLowerBound;
extern const uint_least8_t GPIO_pinUpperBound;

/* LEDs are active high */
#define CONFIG_GPIO_LED_ON  (1)
#define CONFIG_GPIO_LED_OFF (0)

#define CONFIG_LED_ON  (CONFIG_GPIO_LED_ON)
#define CONFIG_LED_OFF (CONFIG_GPIO_LED_OFF)


/*
 *  ======== I2C ========
 */

/*
 *  SCL: DIO4_A7
 *  SDA: DIO_A5
 */
extern const uint_least8_t              CONFIG_I2C_0_CONST;
#define CONFIG_I2C_0                    0
#define CONFIG_TI_DRIVERS_I2C_COUNT     1

/* ======== I2C Addresses and Speeds ======== */
#include <ti/drivers/I2C.h>

/* ---- CONFIG_I2C_0 I2C bus components ---- */

/* no components connected to CONFIG_I2C_0 */

/* max speed unspecified, defaulting to 100 kbps */
#define CONFIG_I2C_0_MAXSPEED   (100U) /* kbps */
#define CONFIG_I2C_0_MAXBITRATE ((I2C_BitRate)I2C_100kHz)


/*
 *  ======== LGPTimer ========
 */

/*
 *  CH2: DIO14
 *  CH2N: Unassigned
 */
extern const uint_least8_t                  CONFIG_LGPTIMER_0_CONST;
#define CONFIG_LGPTIMER_0                   0
/*
 *  CH2: Unassigned
 *  CH2N: Unassigned
 */
extern const uint_least8_t                  CONFIG_LGPTIMER_1_CONST;
#define CONFIG_LGPTIMER_1                   1
/*
 *  CH2: Unassigned
 *  CH2N: Unassigned
 */
extern const uint_least8_t                  CONFIG_LGPTIMER_2_CONST;
#define CONFIG_LGPTIMER_2                   2
/*
 *  CH2: Unassigned
 *  CH2N: Unassigned
 */
extern const uint_least8_t                  CONFIG_LGPTIMER_3_CONST;
#define CONFIG_LGPTIMER_3                   3
#define CONFIG_TI_DRIVERS_LGPTIMER_COUNT    4


/*
 *  ======== NVS ========
 */

extern const uint_least8_t              CONFIG_NVS_0_CONST;
#define CONFIG_NVS_0                    0
#define CONFIG_TI_DRIVERS_NVS_COUNT     1


/*
 *  ======== PWM ========
 */

extern const uint_least8_t              CONFIG_PWM_0_CONST;
#define CONFIG_PWM_0                    0
extern const uint_least8_t              CONFIG_PWM_1_CONST;
#define CONFIG_PWM_1                    1
extern const uint_least8_t              CONFIG_PWM_2_CONST;
#define CONFIG_PWM_2                    2
extern const uint_least8_t              CONFIG_PWM_3_CONST;
#define CONFIG_PWM_3                    3
#define CONFIG_TI_DRIVERS_PWM_COUNT     4


/*
 *  ======== SPI ========
 */

/*
 *  PICO: DIO13
 *  POCI: DIO12
 *  SCLK: DIO18
 */
extern const uint_least8_t              CONFIG_SPI_0_CONST;
#define CONFIG_SPI_0                    0
#define CONFIG_TI_DRIVERS_SPI_COUNT     1


/*
 *  ======== UART2 ========
 */

/*
 *  TX: DIO20A11
 *  RX: DIO22A9
 *  XDS110 UART
 */
extern const uint_least8_t                  CONFIG_UART2_0_CONST;
#define CONFIG_UART2_0                      0
#define CONFIG_TI_DRIVERS_UART2_COUNT       1


/*
 *  ======== Board_init ========
 *  Perform all required TI-Drivers initialization
 *
 *  This function should be called once at a point before any use of
 *  TI-Drivers.
 */
extern void Board_init(void);

/*
 *  ======== Board_initGeneral ========
 *  (deprecated)
 *
 *  Board_initGeneral() is defined purely for backward compatibility.
 *
 *  All new code should use Board_init() to do any required TI-Drivers
 *  initialization _and_ use <Driver>_init() for only where specific drivers
 *  are explicitly referenced by the application.  <Driver>_init() functions
 *  are idempotent.
 */
#define Board_initGeneral Board_init

#ifdef __cplusplus
}
#endif

#endif /* include guard */
