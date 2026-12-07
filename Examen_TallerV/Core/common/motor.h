// motor.h - Motor DC con el DRV8833: TIM3 a 20 kHz, PA7 = TIM3_CH2 -> IN1 y PA6 = TIM3_CH1 -> IN2 (pregunta 7)
//
// Tabla del DRV8833 (para un puente H, sacada del datasheet):
//
//   IN1   IN2    Motor
//   ---   ---    ----------------------------------------------
//   PWM    0     gira en un sentido (CW), más duty = más rápido
//    0    PWM    gira en el otro sentido (CCW)
//    0     0     libre (coast): se va frenando solo
//
// motor_set() y motor_set_duty() los usan los comandos; motor_get_duty() y motor_get_dir() la OLED.
#ifndef MOTOR_H
#define MOTOR_H

#include <stdbool.h>
#include <stdint.h>

void        motor_init(void);                   //Configura el TIM3 con los 2 canales en PWM y arranca parado
void        motor_set(uint32_t duty, bool cw);  //duty de 0 a 100 %; cw = true: IN1 con PWM, false: IN2 con PWM
void        motor_stop(void);                   //Los 2 canales en 0: el motor queda libre
bool        motor_set_duty(uint32_t duty);      //Cambia solo el duty y deja el sentido. false si el motor está parado
uint32_t    motor_get_duty(void);               //Último duty que se puso (%)
const char *motor_get_dir(void);                //"CW", "CCW" o "STOP"

#endif
