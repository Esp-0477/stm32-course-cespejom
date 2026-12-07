// i2c1.h - Bus I2C1 en PB8 (SCL) y PB9 (SDA), compartido por el RTC (0x68) y la OLED (0x3C)
//
// Un solo bus para los 2 dispositivos: cada uno responde solo a su dirección. El handle hi2c1
// se comparte (extern) para que ds1307.c y oled.c llamen a HAL_I2C_Mem_Write/Read con él.
// Va en polling (la función espera a que termine), que el enunciado permite para el I2C.
#ifndef I2C1_H
#define I2C1_H

#include "stm32f4xx_hal.h"

extern I2C_HandleTypeDef hi2c1; //Lo usan ds1307.c y oled.c

void i2c1_init(void); //Configura los pines y el I2C1 a 100 kHz (el DS1307 no soporta más)

#endif
