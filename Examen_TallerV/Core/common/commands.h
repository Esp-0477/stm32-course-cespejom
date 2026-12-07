// commands.h - Lo que hace cada comando
//
// El parser (cmd_parser.c) solo parte el texto y dice QUÉ comando es; este módulo es el que
// HACE cada cosa: llama al driver que toca (ds1307, adc, motor, RCC) y responde con printf().
// Todas las respuestas empiezan con "ok:", "error:" o "usage:" para que se entiendan fácil.
#ifndef COMMANDS_H
#define COMMANDS_H

#include "cmd_parser.h" //Para el tipo cmd_t

// Ejecuta 'cmd' e imprime la respuesta por la UART (con printf)
void commands_execute(const cmd_t *cmd);

#endif
