// ds1307.c - Lee y escribe la hora y la fecha del DS1307 (polling)
//
// ****Mapa de registros que se usan (todo en BCD)************************************
//
//   Dir.   bit7   bit6   bit5   bit4   bit3   bit2   bit1   bit0     Qué es
//   0x00   CH     |-- decenas seg --|  |---- unidades seg ----|      segundos (CH = 1 -> reloj parado)
//   0x01   0      |-- decenas min --|  |---- unidades min ----|      minutos
//   0x02   0      12/24  |- dec. h -|  |---- unidades h ------|      horas (bit6 = 0 -> 24 h)
//   0x04   0      0      |dec. día |   |---- unidades día ----|      día del mes
//   0x05   0      0      0     |d.m|   |---- unidades mes ----|      mes
//   0x06   |---- decenas año ------|   |---- unidades año ----|      año (00..99)
//
//  HAL_I2C_Mem_Write/Read hacen la secuencia completa: START, dirección, número de registro,
//  y luego los datos. El DS1307 avanza solo al siguiente registro, así que se leen 3 de una.
//
// ***********************************************************************************
// Registros: 0x00 segundos (bit 7 = CH), 0x01 minutos, 0x02 horas (bit 6 = 12/24 h),
//            0x03 día de la semana (no se usa), 0x04 día, 0x05 mes, 0x06 año. Todo en BCD.
#include "ds1307.h"
#include "i2c1.h" //hi2c1

#define DS1307_ADDR  (0x68U << 1) //La HAL pide la dirección de 7 bits corrida 1 a la izquierda
#define DS1307_TIME  0x00U        //Primer registro de la hora
#define DS1307_DATE  0x04U        //Primer registro de la fecha
#define DS1307_TIMEOUT_MS 50U

// 1. to_bcd() / from_bcd(): BCD = cada cifra decimal en 4 bits. Ej: 59 -> 0x59 (0101 1001)
static uint8_t to_bcd(uint8_t value)
{
    return (uint8_t)(((value / 10U) << 4) | (value % 10U));
}

static uint8_t from_bcd(uint8_t bcd)
{
    return (uint8_t)(((bcd >> 4) * 10U) + (bcd & 0x0FU));
}

// 2. ds1307_set_time(): escribe segundos, minutos y horas desde el registro 0x00.
// Como ss < 60, to_bcd(ss) tiene el bit 7 en 0: así se limpia CH y el reloj arranca.
// Como hh < 24, to_bcd(hh) tiene el bit 6 en 0: modo 24 h.
bool ds1307_set_time(uint8_t hh, uint8_t mm, uint8_t ss)
{
    uint8_t regs[3] = { to_bcd(ss), to_bcd(mm), to_bcd(hh) };

    return HAL_I2C_Mem_Write(&hi2c1, DS1307_ADDR, DS1307_TIME, I2C_MEMADD_SIZE_8BIT,
                             regs, 3U, DS1307_TIMEOUT_MS) == HAL_OK; //I2C_DR: dirección, registro y los 3 datos
}

// 3. ds1307_get_time(): lee los 3 registros de la hora y los pasa a decimal. Devuelve false si el RTC no respondió
bool ds1307_get_time(uint8_t *hh, uint8_t *mm, uint8_t *ss)
{
    uint8_t regs[3];

    if (HAL_I2C_Mem_Read(&hi2c1, DS1307_ADDR, DS1307_TIME, I2C_MEMADD_SIZE_8BIT,
                         regs, 3U, DS1307_TIMEOUT_MS) != HAL_OK) {
        return false;
    }
    *ss = from_bcd(regs[0] & 0x7FU); //Se quita el bit CH
    *mm = from_bcd(regs[1]);
    *hh = from_bcd(regs[2] & 0x3FU); //Se quita el bit de 12/24 h
    return true;
}

// 4. ds1307_set_date(): escribe día, mes y año desde el registro 0x04 (el 0x03, día de la semana, no se usa)
bool ds1307_set_date(uint8_t dd, uint8_t mo, uint8_t yy)
{
    uint8_t regs[3] = { to_bcd(dd), to_bcd(mo), to_bcd(yy) };

    return HAL_I2C_Mem_Write(&hi2c1, DS1307_ADDR, DS1307_DATE, I2C_MEMADD_SIZE_8BIT,
                             regs, 3U, DS1307_TIMEOUT_MS) == HAL_OK;
}

// 5. ds1307_get_date(): lee día, mes y año. Devuelve false si el RTC no respondió
bool ds1307_get_date(uint8_t *dd, uint8_t *mo, uint8_t *yy)
{
    uint8_t regs[3];

    if (HAL_I2C_Mem_Read(&hi2c1, DS1307_ADDR, DS1307_DATE, I2C_MEMADD_SIZE_8BIT,
                         regs, 3U, DS1307_TIMEOUT_MS) != HAL_OK) {
        return false;
    }
    *dd = from_bcd(regs[0]);
    *mo = from_bcd(regs[1]);
    *yy = from_bcd(regs[2]);
    return true;
}
