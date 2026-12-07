// motor.c - TIM3 canales 1 y 2 en PWM a 20 kHz para las entradas IN2 e IN1 del DRV8833
//
// ****PWM modo 1 con ARR = 999 (1000 cuentas)***************************************
//
//   CNT:  0 ........ CCR ........ 999 | 0 ........
//   pin:  ‾‾‾‾‾‾‾‾‾‾‾‾|_____________| ‾‾‾‾‾‾‾‾‾...
//         alto mientras CNT < CCR       (periodo = 1000 / 20 MHz = 50 us -> 20 kHz)
//
//   duty (%) -> CCR = duty * 10.  Ej: 60 % -> CCR = 600;  100 % -> CCR = 1000 (siempre en alto)
//
//  20 kHz porque está por encima de lo que se oye: a 1 kHz el motor "chilla".
//  El timer genera la PWM solo; la CPU solo escribe CCRx cuando llega un comando.
//
// **********************************************************************************
// Un sentido: PWM en un canal y 0 en el otro. Parar: los 2 en 0.
#include "stm32f4xx_hal.h"
#include "motor.h"
#include "system.h" //Para Error_Handler()

#define MOTOR_PERIOD_TICKS 1000U //Con el contador a 20 MHz, 1000 ticks = 50 us -> 20 kHz (no se oye)

static TIM_HandleTypeDef htim3;
static uint32_t motor_duty = 0U;          //Último duty (%)
static const char *motor_dir = "STOP";    //Último sentido, en texto (para la UART y la OLED)
static bool motor_on = false;             //false después de motor_stop(): no hay sentido que mantener
static bool motor_cw = true;              //Último sentido elegido con motor_set()

// 1. motor_init(): configura PA6/PA7 y el TIM3 con los 2 canales en PWM, y arranca con duty 0 (parado)
void motor_init(void)
{
    GPIO_InitTypeDef gpio = {0};
    TIM_OC_InitTypeDef channel = {0};

    // 1. Relojes
    __HAL_RCC_GPIOA_CLK_ENABLE(); //RCC_AHB1ENR: GPIOAEN
    __HAL_RCC_TIM3_CLK_ENABLE();  //RCC_APB1ENR: TIM3EN

    // 2. Pines: PA6 = TIM3_CH1 (IN2) y PA7 = TIM3_CH2 (IN1), los 2 con la AF2
    gpio.Pin       = GPIO_PIN_6 | GPIO_PIN_7;
    gpio.Mode      = GPIO_MODE_AF_PP;
    gpio.Pull      = GPIO_NOPULL;
    gpio.Speed     = GPIO_SPEED_FREQ_LOW;
    gpio.Alternate = GPIO_AF2_TIM3;
    HAL_GPIO_Init(GPIOA, &gpio); //GPIOA_MODER = 10 (función alterna), GPIOA_AFRL = 0010 (AF2)

    // 3. Base de tiempo: 100 MHz / 5 = 20 MHz, y cuenta hasta 999 -> 20 kHz
    htim3.Instance               = TIM3;
    htim3.Init.Prescaler         = 4U;                        //TIMx_PSC = 4 (divide por 5)
    htim3.Init.CounterMode       = TIM_COUNTERMODE_UP;        //TIMx_CR1: DIR = 0
    htim3.Init.Period            = MOTOR_PERIOD_TICKS - 1U;   //TIMx_ARR = 999
    htim3.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1;
    htim3.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE; //TIMx_CR1: ARPE
    if (HAL_TIM_PWM_Init(&htim3) != HAL_OK) {
        Error_Handler();
    }

    // 4. Canales 1 y 2 en PWM modo 1: la salida está en alto mientras CNT < CCRx. Arrancan en 0 %
    channel.OCMode     = TIM_OCMODE_PWM1;
    channel.Pulse      = 0U;
    channel.OCPolarity = TIM_OCPOLARITY_HIGH;
    channel.OCFastMode = TIM_OCFAST_DISABLE;
    if (HAL_TIM_PWM_ConfigChannel(&htim3, &channel, TIM_CHANNEL_1) != HAL_OK) { //TIMx_CCMR1: OC1M = 110, OC1PE; TIMx_CCR1 = 0
        Error_Handler();
    }
    if (HAL_TIM_PWM_ConfigChannel(&htim3, &channel, TIM_CHANNEL_2) != HAL_OK) { //TIMx_CCMR1: OC2M = 110, OC2PE; TIMx_CCR2 = 0
        Error_Handler();
    }

    // 5. Arrancar: el timer mueve los pines solito, no hace falta interrupción
    if (HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_1) != HAL_OK) { //TIMx_CCER: CC1E; TIMx_CR1: CEN
        Error_Handler();
    }
    if (HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_2) != HAL_OK) { //TIMx_CCER: CC2E
        Error_Handler();
    }
}

// 2. motor_set(): pone el duty en el canal del sentido elegido y el otro canal en 0.
// Los 2 CCR se escriben seguidos y tienen precarga (OCxPE = 1): los valores nuevos entran juntos al
// empezar el siguiente periodo de la PWM (casi siempre en el mismo). Y aunque un periodo quedaran los 2
// en PWM, en el DRV8833 IN1 = IN2 = 1 solo frena el motor: no hay corto
void motor_set(uint32_t duty, bool cw)
{
    uint32_t ccr = duty * (MOTOR_PERIOD_TICKS / 100U); //1 % = 10 ticks. Ej: 60 % -> 600 de 1000

    if (cw) {
        __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_2, ccr); //TIMx_CCR2: IN1 con PWM
        __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, 0U);  //TIMx_CCR1: IN2 = 0
        motor_dir = "CW";
    } else {
        __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_2, 0U);  //TIMx_CCR2: IN1 = 0
        __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, ccr); //TIMx_CCR1: IN2 con PWM
        motor_dir = "CCW";
    }
    motor_duty = duty;
    motor_on = true;
    motor_cw = cw;
}

// 3. motor_stop(): los 2 canales en 0 -> IN1 = IN2 = 0 -> el motor queda libre (coast)
void motor_stop(void)
{
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, 0U); //TIMx_CCR1 = 0
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_2, 0U); //TIMx_CCR2 = 0
    motor_duty = 0U;
    motor_dir = "STOP";
    motor_on = false;
}

// 4. motor_set_duty(): cambia la velocidad sin tocar el sentido: vuelve a llamar a motor_set() con el último sentido
bool motor_set_duty(uint32_t duty)
{
    if (!motor_on) {
        return false; //Parado no hay sentido: primero hay que usar motor_set()
    }
    motor_set(duty, motor_cw);
    return true;
}

// 5. motor_get_duty(): último duty que se puso (%), para la OLED
uint32_t motor_get_duty(void)
{
    return motor_duty;
}

// 6. motor_get_dir(): último sentido en texto ("CW", "CCW" o "STOP"), para la OLED y la UART
const char *motor_get_dir(void)
{
    return motor_dir;
}
