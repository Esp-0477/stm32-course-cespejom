// cmd_parser.c - Aquí no hay nada de hardware, entonces este archivo también compila en un PC normal (se puede probar sin la Nucleo)
//
// ****Cómo se parte la línea "en el sitio" (sin copiarla)**************************
//
//   Antes:  m o t o r ␣ 6 0 ␣ c w \0
//   Después: m o t o r \0 6 0 \0 c w \0
//            ^           ^       ^
//          words[0]    words[1] words[2]
//
//  Cada separador se cambia por '\0' y se guarda un puntero al inicio de cada palabra.
//  Así cada palabra ya es un string de C sin gastar más memoria.
//
// *********************************************************************************
#include <string.h> //Para strcmp()
#include "cmd_parser.h"

// Cada fila de la tabla relaciona el texto del comando con su número del enum
typedef struct {
    const char *name; //Texto que se escribe
    cmd_id_t    id; //Su número
} cmd_entry_t;

static const cmd_entry_t cmd_table[] = { //Tabla de comandos; es const, entonces queda en la flash y no gasta RAM
    { "help",    CMD_HELP    },
    { "mco",     CMD_MCO     },
    { "mcodiv",  CMD_MCODIV  },
    { "settime", CMD_SETTIME },
    { "gettime", CMD_GETTIME },
    { "setdate", CMD_SETDATE },
    { "getdate", CMD_GETDATE },
    { "adcfs",   CMD_ADCFS   },
    { "adcdata", CMD_ADCDATA },
    { "motor",   CMD_MOTOR   },
    { "duty",    CMD_DUTY    },
    { "stop",    CMD_STOP    },
};

#define CMD_TABLE_LEN  (sizeof cmd_table / sizeof cmd_table[0]) //Número de filas: tamaño total de la tabla / tamaño de una fila

static bool is_separator(char c); //Prototipo, la función está al final

// 1. cmd_parse(): parte la línea en palabras sin copiarla: cada separador se vuelve '\0'.
// La primera palabra se busca en cmd_table y las demás son los argumentos.
// Devuelve false si la línea está vacía.
bool cmd_parse(char *line, cmd_t *cmd)
{
    const char *words[CMD_MAX_ARGS + 1U]; //Punteros al inicio de cada palabra (nombre + argumentos)
    uint8_t word_count = 0U; //Cuántas palabras van
    char *cursor = line; //Puntero que va recorriendo la línea letra por letra

    cmd->too_many_args = false; //Se arranca suponiendo que todo está bien

    // 1. Partir la línea en palabras: cada separador se vuelve '\0'
    while (*cursor != '\0') { //Hasta el final del string
        if (is_separator(*cursor)) { //Si es espacio, tab o enter...
            *cursor = '\0'; //...se cambia por '\0', así la palabra anterior queda cerrada como un string
            cursor++;
        } else if (word_count == (CMD_MAX_ARGS + 1U)) { //Ya no caben más palabras
            cmd->too_many_args = true;
            break;
        } else { //Empieza una palabra nueva
            words[word_count] = cursor; //Se guarda dónde empieza
            word_count++;
            while ((*cursor != '\0') && !is_separator(*cursor)) { //Se salta el resto de la palabra
                cursor++;
            }
        }
    }
    if (word_count == 0U) {
        return false;                          //Línea vacía (o puros espacios)
    }

    // 2. Buscar la primera palabra en la tabla
    cmd->name = words[0]; //El nombre siempre es la primera palabra
    cmd->id = CMD_UNKNOWN; //Si no se encuentra, se queda como desconocido
    for (size_t i = 0U; i < CMD_TABLE_LEN; i++) { //Recorre toda la tabla
        if (strcmp(words[0], cmd_table[i].name) == 0) { //strcmp devuelve 0 cuando los 2 textos son igules
            cmd->id = cmd_table[i].id;
            break; //Ya se encontró, no hay que seguir buscando
        }
    }

    // 3. Las palabras que quedan son los argumentos
    cmd->argc = (uint8_t)(word_count - 1U); //Se le resta 1 por el nombre
    for (uint8_t i = 0U; i < cmd->argc; i++) {
        cmd->argv[i] = words[i + 1U]; //Se corren una posición
    }
    return true;
}

// 2. is_separator(): true para los caracteres que separan palabras: espacio, tab y los finales de línea (\r y \n)
static bool is_separator(char c)
{
    return (c == ' ') || (c == '\t') || (c == '\r') || (c == '\n');
}