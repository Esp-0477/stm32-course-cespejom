// heartbeat.h - LED de estado en PH1 parpadeando con la interrupción del TIM4 (pregunta 1)
//
// "Heartbeat" = latido: si el LED parpadea, el programa está vivo. Si se queda quieto, la CPU
// se trabó (por ejemplo, en Error_Handler(), que apaga las interrupciones).
// Funciona solo, sin el lazo principal: lo maneja la interrupción del TIM4.
#ifndef HEARTBEAT_H
#define HEARTBEAT_H

#include <stdint.h> //Para uint32_t

void heartbeat_init(uint32_t toggle_ms); //Configura el LED y el TIM4, y arranca el parpadeo (el LED cambia cada toggle_ms)

#endif
