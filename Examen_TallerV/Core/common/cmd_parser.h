// cmd_parser.h - Parte una línea de texto en el comando y sus argumentos
//
// Ejemplo: la línea "settime 14 30 00" queda así en el cmd_t:
//
//   id   = CMD_SETTIME
//   name = "settime"
//   argc = 3
//   argv = { "14", "30", "00" }
//
// El parser NO convierte los números ni revisa si tienen sentido: eso lo hace cada comando
// en commands.c (con arg_num()). Así el parser sirve para cualquier lista de comandos.
#ifndef CMD_PARSER_H
#define CMD_PARSER_H

#include <stdbool.h>
#include <stdint.h>

#define CMD_MAX_ARGS  4U //Máximo de argumentos que se aceptan después del nombre del comando

// Lista de comandos que se conocen. Cada uno es un número, así el switch de commands.c queda directo
typedef enum {
    CMD_HELP,    //"help": muestra la lista de comandos
    CMD_MCO,     //"mco <hsi|lse|pll>": fuente del MCO1
    CMD_MCODIV,  //"mcodiv <1..5>": prescaler del MCO1
    CMD_SETTIME, //"settime <hh> <mm> <ss>": pone la hora del RTC
    CMD_GETTIME, //"gettime": lee la hora del RTC
    CMD_SETDATE, //"setdate <dd> <mm> <aa>": pone la fecha del RTC
    CMD_GETDATE, //"getdate": lee la fecha del RTC
    CMD_ADCFS,   //"adcfs <hz>": frecuencia de muestreo del ADC
    CMD_ADCDATA, //"adcdata": imprime los 512 datos de cada canal
    CMD_MOTOR,   //"motor <0..100> <cw|ccw>": duty y sentido del motor
    CMD_DUTY,    //"duty <0..100>": cambia el duty y deja el sentido
    CMD_STOP,    //"stop": para el motor
    CMD_UNKNOWN  //No está en la tabla
} cmd_id_t;

// Lo que queda después de parsear una línea
typedef struct {
    cmd_id_t    id;                   //Cuál comando es; CMD_UNKNOWN si no está en la tabla
    const char *name;                 //La primera palabra, tal cual se escribió
    uint8_t     argc;                 //Número de argumentos después del nombre
    const char *argv[CMD_MAX_ARGS];   //Los argumentos, cada uno termina en '\0' (apuntan dentro de la misma línea)
    bool        too_many_args; //true si se escribieron más argumentos de los permitidos
} cmd_t;

// Parte la línea "en el sitio": los separadores se vuelven '\0'. Devuelve false si la línea está vacía.
bool cmd_parse(char *line, cmd_t *cmd);

#endif