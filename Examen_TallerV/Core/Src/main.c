/**

 TALLER 5 - EXAMEN 2026-S2 (ADC + MOTOR DC) - CAMILO ESPEJO :D


 ****Idea general************************************************************

 * El main.c queda cortísimo: inicia la HAL, el reloj y el LED de estado, y el resto lo
 * hace Core/app_examen/app.c. Cada periférico está en su propio archivo de Core/common
 * (uart, adc, motor, i2c1, ds1307, oled, heartbeat, system, parser y comandos).

 ****Reloj*******************************************************************

 * HSI 16 MHz -> PLL -> SYSCLK = HCLK = 100 MHz, PCLK1 = 50 MHz, PCLK2 = 100 MHz.
 * Los timers del APB1 (TIM2, TIM3, TIM4) cuentan a 100 MHz. LSE (32.768 kHz) encendido.

 ****Pines y periféricos****************************************************

 * - PH1            LED de estado (externo), lo conmuta la interrupción del TIM4 cada 250 ms
 * - PA8   (AF0)    MCO1: HSI, LSE o PLL, con prescaler de 1 a 5 (por comandos)
 * - PA2/PA3 (AF7)  USART2 al ST-LINK, 115200 8N1, RX por DMA1 stream 5
 * - PC1 / PB0      ADC1_IN11 (VRx) / ADC1_IN8 (VRy), disparo por TIM2 TRGO, DMA2 stream 0
 * - PA7 / PA6 (AF2) TIM3_CH2 -> IN1 / TIM3_CH1 -> IN2 del DRV8833, PWM de 20 kHz
 * - PB8/PB9 (AF4)  I2C1 a 100 kHz: RTC DS1307 (0x68) y OLED SSD1306 (0x3C)
 * - PA4            SW del joystick, pull-up + EXTI4: cambia la pantalla de la OLED

 ******************************************************************************
 *                      DOCUMENTACIÓN DEL PROYECTO
 ******************************************************************************
 *
 * DESCRIPCIÓN GENERAL
 * -------------------
 * Consola de comandos por el puerto serial (USART2 -> ST-LINK -> PC, 115200 8N1)
 * sobre la NUCLEO-F411RE a 100 MHz. Con los comandos se maneja todo lo del examen:
 *
 *  - Pregunta 1: LED de estado en PH1 que cambia cada 250 ms, solito, con el TIM4.
 *  - Pregunta 2: MCO1 (PA8) siempre activo; con "mco" se elige HSI, LSE o PLL y
 *    con "mcodiv" el prescaler (1 a 5). Se mide con el osciloscopio.
 *  - Pregunta 3: 12 comandos (help, mco, mcodiv, settime, gettime, setdate,
 *    getdate, adcfs, adcdata, motor, duty, stop). La recepción va por DMA.
 *  - Pregunta 4: RTC DS1307 por I2C: poner y leer la hora y la fecha.
 *  - Pregunta 5: ADC de 12 bits en 2 canales (VRx y VRy del joystick, o el
 *    generador de señales), disparado por el TRGO del TIM2, con DMA, guardando
 *    512 datos por canal. "adcfs" cambia la frecuencia y "adcdata" imprime los datos.
 *  - Pregunta 7: motor DC con el DRV8833: "motor <duty> <cw|ccw>", "duty" y "stop".
 *  - Pregunta 8: OLED con 3 pantallas (RTC, motor y joystick). El botón del
 *    joystick pasa de una a otra.
 *
 *
 * PERIFÉRICOS Y CONFIGURACIÓN
 * ---------------------------
 *  Periférico  Función            Configuración clave                     Archivo
 *  ----------  -----------------  --------------------------------------  -------------
 *  RCC/PLL     Reloj 100 MHz      HSI/8*100/2. APB1 /2, APB2 /1.          system.c
 *                                 FLASH: 3 wait states. LSE encendido.
 *  MCO1        Salida de reloj    PA8 (AF0). Fuente y prescaler en         system.c,
 *              (PA8)              RCC_CFGR (MCO1 y MCO1PRE).               commands.c
 *  TIM4        LED de estado      PSC = 9999 -> 10 kHz; ARR = 2499 ->      heartbeat.c
 *              (PH1)              250 ms. IRQ de actualización (UIE).
 *  USART2      Consola            115200 8N1. RX: DMA1 stream 5 circular   uart.c
 *              (PA2/PA3, AF7)     + IRQ de IDLE. TX: bloqueante (printf).
 *  TIM2        Disparo del ADC    PSC = 0, ARR = 100 MHz / fs - 1.         adc.c
 *                                 MMS = 010: el update sale por TRGO.
 *                                 SIN interrupción.
 *  ADC1        2 canales, 12 bits RES = 00, SCAN, EXTEN = 01 (subida),     adc.c
 *              (PC1, PB0)         EXTSEL = 0110 (TIM2 TRGO). 84 ciclos.
 *  DMA2        ADC -> RAM         Stream 0 canal 0, circular, 16 bits,     adc.c
 *                                 IRQ cuando se llena el buffer (TC).
 *  TIM3        PWM del motor      PSC = 4 -> 20 MHz; ARR = 999 -> 20 kHz.  motor.c
 *              (PA6, PA7, AF2)    CH1 -> IN2, CH2 -> IN1. PWM modo 1.
 *  I2C1        RTC + OLED         100 kHz, modo polling (bloqueante).      i2c1.c
 *              (PB8, PB9, AF4)
 *  EXTI4       Botón (PA4)        Pull-up, flanco de bajada.               app.c
 *
 *
 * ARQUITECTURA DEL SOFTWARE
 * -------------------------
 *  Tres capas, cada una con UNA responsabilidad:
 *
 *    main.c                ->  arranca la HAL, el reloj y el LED, y se queda
 *                              llamando a app_loop() para siempre.
 *    app.c                 ->  la "aplicación": junta los módulos, atiende los
 *                              comandos que llegan y redibuja la OLED.
 *    Core/common/          ->  un archivo por periférico (los "drivers"). Cada
 *                              uno tiene su .h con lo que los demás pueden usar.
 *
 *  Lo que trabaja solo, sin la CPU (hardware + DMA): el muestreo del ADC, la
 *  recepción de la UART y la PWM del motor. Lo que usa interrupción: el TIM4
 *  (LED), la DMA del ADC (separa los canales), la UART (IDLE) y el botón (EXTI4).
 *  El while(1) nunca se queda esperando nada, salvo el I2C y el printf, que son
 *  bloqueantes pero cortos.
 *
 *
 * FLUJO DE UN COMANDO
 * -------------------
 *  Teclado del PC -> USART2 -> DMA1 escribe rx_buf (sin la CPU)
 *    -> IRQ de IDLE: la HAL avisa hasta dónde escribió la DMA (rx_head)
 *    -> uart_get_line() arma la línea hasta el Enter
 *    -> cmd_parse() la parte en palabras y busca el comando en la tabla
 *    -> commands_execute() hace un switch y llama a la función del comando
 *    -> la respuesta sale con printf() -> __io_putchar() -> USART2 -> PC
 *
 *
 * FLUJO DEL ADC
 * -------------
 *  TIM2 desborda -> TRGO -> ADC1 convierte VRx y luego VRy -> DMA2 los guarda
 *  intercalados en adc_dma_buf (VRx, VRy, VRx, VRy...) -> cuando se llenan los
 *  1024 datos, la IRQ de la DMA llama a HAL_ADC_ConvCpltCallback(), que los
 *  separa en adc_vrx[512] y adc_vry[512].
 *
 *      fs = 100 MHz / (TIM2_ARR + 1)        (por defecto 30 kHz, de 100 Hz a 100 kHz)
 *
 *
 * PRIORIDADES DE LAS INTERRUPCIONES (NVIC, 0 = la más urgente)
 * ------------------------------------------------------------
 *    1  DMA2 stream 0 (ADC)   -> la copia de los arreglos no puede esperar
 *    2  DMA1 stream 5 y USART2 (consola)
 *    3  TIM4 (LED) y EXTI4 (botón)
 *    15 SysTick (lo deja así HAL_Init(), para HAL_GetTick())
 *
 ******************************************************************************/

#include "stm32f4xx_hal.h" //Librería HAL: GPIO, TIM, UART, DMA, NVIC, etc. Es como la madre de todo
#include "system.h" //Para SystemClock_Config() (el reloj del micro) y Error_Handler()
#include "heartbeat.h" //Trae el "latido" del LED
#include "app.h" //app_init() y app_loop()

/*************************************************************************************/
// main(): punto de entrada. El startup (startup_stm32f411xx.S) copia las variables a la RAM,
// llama a SystemInit() y después salta aquí. El orden importa: primero la HAL (SysTick),
// después el reloj (todo lo demás depende de los 100 MHz) y al final los periféricos.

int main(void)
{
    HAL_Init(); //Inicia la HAL: configura el SysTick para que interrumpa cada 1 ms (de ahí sale HAL_GetTick())
    SystemClock_Config(); //Reloj del micro a 100 MHz (HSI + PLL), LSE y MCO1
    heartbeat_init(250U);   //LED de estado: cambia cada 250 ms (TIM4 con interrupción)
    app_init();             //UART, I2C, OLED, ADC, motor y botón

    while (1) {
        app_loop();         //Atiende los comandos y redibuja la OLED, nunca se sale de aquí
    }
}
