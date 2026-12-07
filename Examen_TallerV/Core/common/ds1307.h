// ds1307.h - RTC DS1307 por I2C1, dirección 0x68 (pregunta 4)
//
// El DS1307 es un reloj con su propio cristal de 32.768 kHz: cuenta solo, aunque el STM32 esté
// apagado (si tiene pila). El micro solo escribe la hora una vez (settime) y después la lee.
// Necesita 5 V en VCC: con 3.3 V cree que está con pila y deja de responder por el I2C.
#ifndef DS1307_H
#define DS1307_H

#include <stdbool.h>
#include <stdint.h>

// Todas devuelven false si el RTC no respondió por el I2C. Los valores van en decimal (la conversión a BCD se hace adentro)
bool ds1307_set_time(uint8_t hh, uint8_t mm, uint8_t ss);
bool ds1307_get_time(uint8_t *hh, uint8_t *mm, uint8_t *ss);
bool ds1307_set_date(uint8_t dd, uint8_t mo, uint8_t yy);
bool ds1307_get_date(uint8_t *dd, uint8_t *mo, uint8_t *yy);

#endif
