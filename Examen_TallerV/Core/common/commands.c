// commands.c - Lo que hace cada comando. Las respuestas salen directo por printf() (que termina en la USART2, ver uart.c)
//
// ****Lista de comandos (12) y a qué pregunta del examen corresponden***************
//
//   Comando                    Pregunta   Qué toca
//   -------------------------  ---------  ------------------------------------------
//   help                       3a         nada, solo imprime la lista
//   mco <hsi|lse|pll>          2b, 3b     RCC_CFGR: MCO1 (fuente del MCO1)
//   mcodiv <1..5>              2b, 3b     RCC_CFGR: MCO1PRE (prescaler del MCO1)
//   settime <hh> <mm> <ss>     3c, 4      registros 0x00-0x02 del DS1307 (I2C)
//   gettime                    3c, 4      lee los registros 0x00-0x02 del DS1307
//   setdate <dd> <mm> <yy>     3c, 4      registros 0x04-0x06 del DS1307
//   getdate                    3c, 4      lee los registros 0x04-0x06 del DS1307
//   adcfs <100..100000>        3d, 5b     TIM2_ARR (frecuencia de muestreo)
//   adcdata                    3d, 5d     imprime adc_vrx[] y adc_vry[] (512 c/u)
//   motor <0..100> <cw|ccw>    3e, 7      TIM3_CCR1 / TIM3_CCR2 (duty y sentido)
//   duty <0..100>              3e, 7      igual, pero deja el sentido que tenía
//   stop                       3e, 7      TIM3_CCR1 = TIM3_CCR2 = 0
//
//  Cada comando revisa sus argumentos antes de hacer algo. Si están mal, responde
//  "usage: ..." con la forma correcta y no cambia nada.
//
// *********************************************************************************
#include <stdio.h>  //printf()
#include <stdlib.h> //strtol()
#include <string.h> //strcmp()
#include "stm32f4xx_hal.h" //HAL_RCC_MCOConfig()
#include "commands.h"
#include "ds1307.h"
#include "adc.h"
#include "motor.h"

// Prototipos de las funciones privadas (static: solo existen dentro de este archivo)
static bool arg_num(const cmd_t *cmd, uint8_t i, long min, long max, long *value);
static void cmd_help(void);
static void cmd_mco(const cmd_t *cmd);
static void cmd_mcodiv(const cmd_t *cmd);
static void cmd_settime(const cmd_t *cmd);
static void cmd_gettime(void);
static void cmd_setdate(const cmd_t *cmd);
static void cmd_getdate(void);
static void cmd_adcfs(const cmd_t *cmd);
static void cmd_adcdata(void);
static void cmd_motor(const cmd_t *cmd);
static void cmd_duty(const cmd_t *cmd);

// 1. commands_execute(): ejecuta un comando ya parseado. Con el enum + switch cada llamada es directa (igual que en la tarea 3)
// La llama app_loop() cada vez que llega una línea. stop es tan corto que se resuelve aquí mismo, sin función aparte
void commands_execute(const cmd_t *cmd)
{
    if (cmd->too_many_args) { //El parser avisó que había demasiados argumentos
        printf("error: too many arguments\r\n");
        return;
    }
    switch (cmd->id) {
    case CMD_HELP:    cmd_help();       break;
    case CMD_MCO:     cmd_mco(cmd);     break;
    case CMD_MCODIV:  cmd_mcodiv(cmd);  break;
    case CMD_SETTIME: cmd_settime(cmd); break;
    case CMD_GETTIME: cmd_gettime();    break;
    case CMD_SETDATE: cmd_setdate(cmd); break;
    case CMD_GETDATE: cmd_getdate();    break;
    case CMD_ADCFS:   cmd_adcfs(cmd);   break;
    case CMD_ADCDATA: cmd_adcdata();    break;
    case CMD_MOTOR:   cmd_motor(cmd);   break;
    case CMD_DUTY:    cmd_duty(cmd);    break;
    case CMD_STOP:
        motor_stop();
        printf("ok: motor stopped\r\n");
        break;
    case CMD_UNKNOWN:
    default:
        printf("error: unknown command '%s' (type help)\r\n", cmd->name);
        break;
    }
}

// 2. arg_num(): convierte el argumento i en un número entero. Devuelve false si falta, si no es un número
// (ej. "12abc") o si se sale del rango [min, max]
static bool arg_num(const cmd_t *cmd, uint8_t i, long min, long max, long *value)
{
    char *end = NULL; //strtol deja aquí dónde se detuvo de leer

    if (i >= cmd->argc) {
        return false;
    }
    *value = strtol(cmd->argv[i], &end, 10); //Texto -> número en base 10
    return (end != cmd->argv[i]) && (*end == '\0') && (*value >= min) && (*value <= max);
}

// 3. cmd_help(): "help". Imprime la lista de comandos (un solo printf con todo el texto)
static void cmd_help(void)
{
    printf("commands:\r\n"
           "  help                     this list\r\n"
           "  mco <hsi|lse|pll>        MCO1 (PA8) source\r\n"
           "  mcodiv <1..5>            MCO1 prescaler\r\n"
           "  settime <hh> <mm> <ss>   set RTC time (24 h)\r\n"
           "  gettime                  read RTC time\r\n"
           "  setdate <dd> <mm> <yy>   set RTC date\r\n"
           "  getdate                  read RTC date\r\n"
           "  adcfs <100..100000>      ADC sample rate in Hz\r\n"
           "  adcdata                  print the 512 samples of VRx and VRy\r\n"
           "  motor <0..100> <cw|ccw>  motor duty (%%) and direction\r\n"
           "  duty <0..100>            change the duty, keep the direction\r\n"
           "  stop                     stop the motor\r\n");
}

// 4. cmd_mco(): "mco <hsi|lse|pll>": cambia la fuente del MCO1 y deja el prescaler que ya tenía
static void cmd_mco(const cmd_t *cmd)
{
    uint32_t source;

    if (cmd->argc != 1U) {
        printf("usage: mco <hsi|lse|pll>\r\n");
        return;
    }
    if (strcmp(cmd->argv[0], "hsi") == 0) {
        source = RCC_MCO1SOURCE_HSI;    //MCO1 = 00
    } else if (strcmp(cmd->argv[0], "lse") == 0) {
        source = RCC_MCO1SOURCE_LSE;    //MCO1 = 01
    } else if (strcmp(cmd->argv[0], "pll") == 0) {
        source = RCC_MCO1SOURCE_PLLCLK; //MCO1 = 11
    } else {
        printf("usage: mco <hsi|lse|pll>\r\n");
        return;
    }
    HAL_RCC_MCOConfig(RCC_MCO1, source, RCC->CFGR & RCC_CFGR_MCO1PRE); //RCC_CFGR: MCO1 nuevo; MCO1PRE se lee y se deja igual
    printf("ok: mco1 source %s\r\n", cmd->argv[0]);
}

// 5. cmd_mcodiv(): "mcodiv <1..5>": cambia el prescaler del MCO1 y deja la fuente que ya tenía
static void cmd_mcodiv(const cmd_t *cmd)
{
    static const uint32_t div_bits[5] = { RCC_MCODIV_1, RCC_MCODIV_2, RCC_MCODIV_3,
                                          RCC_MCODIV_4, RCC_MCODIV_5 }; //MCO1PRE: 000, 100, 101, 110, 111
    long div;

    if (!arg_num(cmd, 0U, 1L, 5L, &div)) {
        printf("usage: mcodiv <1..5>\r\n");
        return;
    }
    HAL_RCC_MCOConfig(RCC_MCO1, RCC->CFGR & RCC_CFGR_MCO1, div_bits[div - 1L]); //RCC_CFGR: MCO1PRE nuevo; MCO1 se deja igual
    printf("ok: mco1 prescaler /%ld\r\n", div);
}

// 6. cmd_settime(): "settime <hh> <mm> <ss>": hora en formato de 24 h. Los rangos (0..23, 0..59) se revisan antes de mandar nada al RTC
static void cmd_settime(const cmd_t *cmd)
{
    long hh, mm, ss;

    if (!arg_num(cmd, 0U, 0L, 23L, &hh) || !arg_num(cmd, 1U, 0L, 59L, &mm) || !arg_num(cmd, 2U, 0L, 59L, &ss)) {
        printf("usage: settime <hh> <mm> <ss>\r\n");
        return;
    }
    if (ds1307_set_time((uint8_t)hh, (uint8_t)mm, (uint8_t)ss)) {
        printf("ok: time %02ld:%02ld:%02ld\r\n", hh, mm, ss);
    } else {
        printf("error: RTC does not answer\r\n");
    }
}

// 7. cmd_gettime(): "gettime". Lee la hora del RTC y la imprime como hh:mm:ss
static void cmd_gettime(void)
{
    uint8_t hh, mm, ss;

    if (ds1307_get_time(&hh, &mm, &ss)) {
        printf("time %02u:%02u:%02u\r\n", hh, mm, ss);
    } else {
        printf("error: RTC does not answer\r\n");
    }
}

// 8. cmd_setdate(): "setdate <dd> <mm> <yy>": el año va de 00 a 99 (el DS1307 solo guarda 2 cifras)
static void cmd_setdate(const cmd_t *cmd)
{
    long dd, mo, yy;

    if (!arg_num(cmd, 0U, 1L, 31L, &dd) || !arg_num(cmd, 1U, 1L, 12L, &mo) || !arg_num(cmd, 2U, 0L, 99L, &yy)) {
        printf("usage: setdate <dd> <mm> <yy>\r\n");
        return;
    }
    if (ds1307_set_date((uint8_t)dd, (uint8_t)mo, (uint8_t)yy)) {
        printf("ok: date %02ld/%02ld/%02ld\r\n", dd, mo, yy);
    } else {
        printf("error: RTC does not answer\r\n");
    }
}

// 9. cmd_getdate(): "getdate". Lee la fecha del RTC y la imprime como dd/mm/yy
static void cmd_getdate(void)
{
    uint8_t dd, mo, yy;

    if (ds1307_get_date(&dd, &mo, &yy)) {
        printf("date %02u/%02u/%02u\r\n", dd, mo, yy);
    } else {
        printf("error: RTC does not answer\r\n");
    }
}

// 10. cmd_adcfs(): "adcfs <hz>": cambia la frecuencia de muestreo (el ARR del TIM2) y muestra la que quedó de verdad
static void cmd_adcfs(const cmd_t *cmd)
{
    long hz;

    if (!arg_num(cmd, 0U, (long)ADC_FS_MIN_HZ, (long)ADC_FS_MAX_HZ, &hz)) {
        printf("usage: adcfs <%u..%u>\r\n", ADC_FS_MIN_HZ, ADC_FS_MAX_HZ);
        return;
    }
    printf("ok: fs %lu Hz\r\n", (unsigned long)adc_set_fs((uint32_t)hz));
}

// 11. cmd_adcdata(): "adcdata": imprime la última captura, una línea por muestra: n VRx VRy
// Es bloqueante a propósito (~0.7 s); mientras tanto el LED y la DMA siguen funcionando
static void cmd_adcdata(void)
{
    adc_hold = true; //Se congela la captura para que no cambie a la mitad de la impresión
    printf("adc: fs %lu Hz, %u samples per channel\r\n", (unsigned long)adc_get_fs(), ADC_N);
    printf("n vrx vry\r\n");
    for (uint32_t i = 0U; i < ADC_N; i++) {
        printf("%lu %u %u\r\n", (unsigned long)i, adc_vrx[i], adc_vry[i]);
    }
    adc_hold = false; //El callback del ADC vuelve a actualizar los arreglos
}

// 12. cmd_motor(): "motor <0..100> <cw|ccw>": duty en % y sentido. Aquí se elige el sentido (cw = IN1 con PWM, ccw = IN2 con PWM)
static void cmd_motor(const cmd_t *cmd)
{
    long duty;

    if ((cmd->argc != 2U) || !arg_num(cmd, 0U, 0L, 100L, &duty)) {
        printf("usage: motor <0..100> <cw|ccw>\r\n");
        return;
    }
    if (strcmp(cmd->argv[1], "cw") == 0) {
        motor_set((uint32_t)duty, true);
    } else if (strcmp(cmd->argv[1], "ccw") == 0) {
        motor_set((uint32_t)duty, false);
    } else {
        printf("usage: motor <0..100> <cw|ccw>\r\n");
        return;
    }
    printf("ok: motor %ld %% %s\r\n", duty, motor_get_dir());
}

// 13. cmd_duty(): "duty <0..100>": cambia solo la velocidad, sirve igual en CW y en CCW. Si el motor está parado, avisa
static void cmd_duty(const cmd_t *cmd)
{
    long duty;

    if ((cmd->argc != 1U) || !arg_num(cmd, 0U, 0L, 100L, &duty)) {
        printf("usage: duty <0..100>\r\n");
        return;
    }
    if (!motor_set_duty((uint32_t)duty)) {
        printf("error: motor stopped, first use motor <0..100> <cw|ccw>\r\n");
        return;
    }
    printf("ok: motor %ld %% %s\r\n", duty, motor_get_dir());
}
