/* ssd1306_conf.h: the library's own configuration file (afiskon/stm32-ssd1306 asks every project to provide one). */
#ifndef __SSD1306_CONF_H__
#define __SSD1306_CONF_H__

#define STM32G0

#define SSD1306_USE_I2C

#define SSD1306_I2C_PORT        hi2c1
#define SSD1306_I2C_ADDR        (0x3C << 1)

#define SSD1306_INCLUDE_FONT_6x8
#define SSD1306_INCLUDE_FONT_7x10
#define SSD1306_INCLUDE_FONT_11x18

#endif /* __SSD1306_CONF_H__ */
