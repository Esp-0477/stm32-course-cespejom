// app.c - Examen Taller V: ADC (joystick) + motor DC + RTC + OLED, con consola de comandos por la UART
//
// ****Qué hace este archivo*****************************************************
//
// Es el que junta todo. No configura registros "a mano" (eso lo hacen los drivers de
// Core/common); aquí solo se decide QUÉ se hace y CUÁNDO:
//
//  - app_init():  llama a los init de cada módulo, en orden, y saluda por la UART.
//  - app_loop():  dos tareas que se repiten para siempre:
//      1. Si llegó una línea por la UART, la parsea y ejecuta el comando.
//      2. Cada 50 ms redibuja la pantalla de la OLED que esté seleccionada.
//  - El botón del joystick (PA4) entra por la interrupción EXTI4 y solo cambia la
//    variable 'screen'. El dibujo se hace después, en el lazo, no dentro de la ISR.
//
// ****Pantallas de la OLED (las cambia el botón)*********************************
//
//   screen = 0  ->  RELOJ RTC DS1307: hora y fecha leídas del RTC
//   screen = 1  ->  MOTOR DC: duty (%) y sentido (CW, CCW o STOP)
//   screen = 2  ->  joystick: marco con una pelotita que se mueve con VRx/VRy
//
//   0 -> 1 -> 2 -> 0 -> ...  (con el operador % 3)
//
// ****Tiempos del lazo***********************************************************
//
//  El lazo no tiene delays. Usa HAL_GetTick() (milisegundos desde el arranque, lo cuenta
//  el SysTick) para saber si ya pasaron 50 ms desde el último dibujo. Así la consola se
//  sigue atendiendo mientras tanto.
//
// *******************************************************************************
#include <stdio.h> //printf(), snprintf()
#include "stm32f4xx_hal.h"
#include "app.h"
#include "uart.h"        //uart_init(), uart_get_line()
#include "cmd_parser.h"  //cmd_parse() y el tipo cmd_t
#include "commands.h"    //commands_execute()
#include "i2c1.h"        //i2c1_init(): el bus que comparten el RTC y la OLED
#include "ds1307.h"      //Lectura de la hora y la fecha para la pantalla 0
#include "oled.h"        //Dibujo en la OLED
#include "adc.h"         //adc_vrx[] y adc_vry[] para la pantalla 2
#include "motor.h"       //motor_get_duty() y motor_get_dir() para la pantalla 1

#define OLED_PERIOD_MS  50U  //Cada cuánto se redibuja la OLED (hasta 20 cuadros por segundo)
#define FRAME_W         128U //Marco de la pelotita: todo el ancho...
#define FRAME_H         48U  //...y las páginas 0 a 5 (la 7 queda para los números)
#define BALL            5U   //Lado de la pelotita en pixeles

static volatile uint8_t screen = 0U; //Pantalla de la OLED: 0 = RTC, 1 = motor, 2 = joystick. La cambia el botón (EXTI4)
                                     //Es volatile porque la escribe una ISR y la lee el lazo principal: así el compilador
                                     //siempre la vuelve a leer de la RAM y no se queda con una copia vieja en un registro

// Prototipos de las funciones privadas (static = solo se pueden usar dentro de este archivo)
static void button_init(void);
static void draw_rtc(void);
static void draw_motor(void);
static void draw_joystick(void);

/*************************************************************************************/
// 1. app_init(): corre una vez al inicio, después del reloj y del LED de estado.
// El orden importa: la UART va primero (así cualquier printf ya sale), y el I2C antes que la
// OLED (la OLED se configura por el I2C). El ADC y el motor arrancan solos con sus timers.

void app_init(void)
{
    uart_init();   //USART2 + DMA: la consola
    i2c1_init();   //Bus I2C1 (PB8/PB9) a 100 kHz
    oled_init();   //Secuencia de arranque del SSD1306 (por el I2C)
    adc_init();    //TIM2 -> ADC1 -> DMA2: desde aquí ya se está muestreando
    motor_init();  //TIM3 en PWM, el motor arranca parado (duty 0)
    button_init(); //PA4 con interrupción EXTI4
    printf("\r\nExamen Taller V - ADC + motor DC. Type help\r\n> "); //Saludo y el primer prompt
}

/*************************************************************************************/
// 2. app_loop(): corre para siempre desde el main(). Nunca se queda esperando:
// si no hay línea nueva ni toca redibujar, sale enseguida y el main la vuelve a llamar.

void app_loop(void)
{
    static uint32_t last_oled_ms = 0U; //static: conserva su valor entre llamadas (es el tiempo del último dibujo)
    char *line = uart_get_line(); //NULL si todavía no ha llegado un Enter
    cmd_t cmd; //Aquí deja el parser el comando ya partido

    // 1. Si llegó una línea completa, se parsea y se ejecuta
    if (line != NULL) {
        if (cmd_parse(line, &cmd)) { //false = línea vacía, no se hace nada
            commands_execute(&cmd);
        }
        printf("> "); //Prompt para el siguiente comando
    }

    // 2. Cada 50 ms se redibuja la pantalla seleccionada. oled_update() solo manda las páginas que cambiaron
    if ((HAL_GetTick() - last_oled_ms) >= OLED_PERIOD_MS) { //La resta funciona aunque el contador de ms dé la vuelta (unsigned)
        last_oled_ms = HAL_GetTick();
        oled_clear(); //Se dibuja desde cero en el buffer de la RAM...
        if (screen == 0U) {
            draw_rtc();
        } else if (screen == 1U) {
            draw_motor();
        } else {
            draw_joystick();
        }
        oled_update(); //...y luego se manda a la pantalla solo lo que cambió
    }
}

/* Botón del joystick ---------------------------------------------------------- */

// 3. button_init(): SW del joystick en PA4: entrada con pull-up e interrupción por flanco de bajada (al presionar va a GND)
// El pin EXTI4 es de uso exclusivo de la línea 4, así que tiene su propio vector (EXTI4_IRQHandler)

static void button_init(void)
{
    GPIO_InitTypeDef gpio = {0}; //En 0 para que no quede basura en los campos que no se usan

    __HAL_RCC_GPIOA_CLK_ENABLE(); //RCC_AHB1ENR: GPIOAEN
    gpio.Pin  = GPIO_PIN_4;
    gpio.Mode = GPIO_MODE_IT_FALLING; //Entrada + interrupción en el flanco de bajada
    gpio.Pull = GPIO_PULLUP;          //Suelto se lee 1; al presionar, el SW lo lleva a 0
    HAL_GPIO_Init(GPIOA, &gpio); //GPIOA_MODER = 00, GPIOA_PUPDR = 01; SYSCFG_EXTICR2: EXTI4 = 0000 (PA); EXTI_IMR: MR4; EXTI_FTSR: TR4

    HAL_NVIC_SetPriority(EXTI4_IRQn, 3, 0); //Prioridad 3: baja, cambiar de pantalla no es urgente
    HAL_NVIC_EnableIRQ(EXTI4_IRQn);         //NVIC_ISER: habilita la línea del EXTI4
}

// 4. EXTI4_IRQHandler(): ISR de la línea 4 del EXTI. El nombre tiene que ser igual al de la tabla de vectores del startup
void EXTI4_IRQHandler(void)
{
    HAL_GPIO_EXTI_IRQHandler(GPIO_PIN_4); //Baja EXTI_PR: PR4 y llama al callback
}

// 5. HAL_GPIO_EXTI_Callback(): pasa a la siguiente pantalla. Los rebotes de los 200 ms siguientes se ignoran
// (el botón mecánico "rebota" varias veces al presionarlo; sin esto saltaría 2 o 3 pantallas de una)
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
    static uint32_t last_press_ms = 0U; //Momento de la última pulsación aceptada

    if ((GPIO_Pin == GPIO_PIN_4) && ((HAL_GetTick() - last_press_ms) > 200U)) {
        last_press_ms = HAL_GetTick();
        screen = (uint8_t)((screen + 1U) % 3U); //0 -> 1 -> 2 -> 0...
    }
}

/* Pantallas de la OLED -------------------------------------------------------- */
// La OLED tiene 8 "páginas" (filas de 8 pixeles). El texto va en una página; la fuente es de 5x7.

// 6. draw_rtc(): pantalla 0, hora y fecha leídas del RTC. Si el RTC no responde se ven guiones
static void draw_rtc(void)
{
    char text[24]; //Texto ya armado, con espacio de sobra (16 letras caben en los 128 pixeles)
    uint8_t hh, mm, ss, dd, mo, yy;

    oled_text(0U, 0U, "RELOJ RTC DS1307"); //Título en la página 0
    if (ds1307_get_time(&hh, &mm, &ss)) {
        (void)snprintf(text, sizeof text, "HORA   %02u:%02u:%02u", hh, mm, ss); //%02u: 2 cifras con cero adelante (9 -> 09)
        oled_text(0U, 3U, text);
    } else {
        oled_text(0U, 3U, "HORA   --:--:--"); //El RTC no respondió
    }
    if (ds1307_get_date(&dd, &mo, &yy)) {
        (void)snprintf(text, sizeof text, "FECHA  %02u/%02u/%02u", dd, mo, yy);
        oled_text(0U, 5U, text);
    } else {
        oled_text(0U, 5U, "FECHA  --/--/--");
    }
}

// 7. draw_motor(): pantalla 1, duty y sentido del motor (los últimos que se pusieron por comando)
static void draw_motor(void)
{
    char text[24];

    oled_text(0U, 0U, "MOTOR DC");
    (void)snprintf(text, sizeof text, "DUTY    %lu%%", (unsigned long)motor_get_duty()); //%% imprime un % de verdad
    oled_text(0U, 3U, text);
    (void)snprintf(text, sizeof text, "SENTIDO %s", motor_get_dir()); //"CW", "CCW" o "STOP"
    oled_text(0U, 5U, text);
}

// 8. draw_joystick(): pantalla 2, marco con una pelotita cuya posición es el último dato de VRx/VRy, y los números abajo
// La cuenta escala 0..4095 (12 bits) al espacio libre dentro del marco: 1 + valor * (ancho_libre) / 4095
static void draw_joystick(void)
{
    char text[24];
    uint16_t vrx = adc_vrx[ADC_N - 1U]; //Último dato de cada canal (0..4095)
    uint16_t vry = adc_vry[ADC_N - 1U];
    uint8_t x = (uint8_t)(1U + ((vrx * (FRAME_W - 2U - BALL)) / 4095U)); //0..4095 -> 1..122 (dentro del marco)
    uint8_t y = (uint8_t)(1U + ((vry * (FRAME_H - 2U - BALL)) / 4095U)); //0..4095 -> 1..42

    oled_box(0U, 0U, FRAME_W, 1U);           //Marco: arriba
    oled_box(0U, FRAME_H - 1U, FRAME_W, 1U); //abajo
    oled_box(0U, 0U, 1U, FRAME_H);           //izquierda
    oled_box(FRAME_W - 1U, 0U, 1U, FRAME_H); //derecha
    oled_box(x, y, BALL, BALL);              //Pelotita
    (void)snprintf(text, sizeof text, "X %4u    Y %4u", vrx, vry); //%4u: siempre 4 espacios, así los números no "bailan"
    oled_text(0U, 7U, text); //Página 7: la última fila de la pantalla
}
