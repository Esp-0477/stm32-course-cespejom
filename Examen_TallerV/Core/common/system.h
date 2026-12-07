// system.h - Funciones generales del sistema (reloj y manejo de errores)
//
// SystemClock_Config() la llama el main una sola vez, justo después de HAL_Init().
// Error_Handler() la llaman todos los módulos cuando una función de la HAL devuelve algo
// distinto de HAL_OK al configurar (eso solo pasa si hay un parámetro mal puesto).
#ifndef SYSTEM_H //Guarda de inclusión: evita que el header se incluya 2 veces
#define SYSTEM_H

void SystemClock_Config(void); //SYSCLK a 100 MHz (HSI + PLL), LSE encendido y MCO1 activo en PA8
void Error_Handler(void);      //Apaga las interrupciones y se queda en un ciclo infinito (el micro queda "trabado" a propósito)

#endif
