// heartbeat.c - Parpadeo del LED de estado en PH1 (LED externo en la protoboard) usando el TIM4 con interrupción
//
// ****Cómo funciona**************************************************************
//
//  TIM4 cuenta a 10 kHz (100 MHz / 10000). Cuando llega al ARR (2499 para 250 ms) se
//  desborda: pone UIF en 1 y, como UIE está habilitado, salta la interrupción TIM4_IRQn.
//
//   CNT: 0, 1, 2, ... 2499, 0, 1, ...      (2500 cuentas * 0.1 ms = 250 ms)
//                       ^ update -> IRQ -> se invierte el LED
//
//  El LED cambia cada 250 ms, o sea que un ciclo completo (prendido + apagado) dura 500 ms.
//  La CPU no hace nada entre interrupciones: el timer cuenta solo.
//
// *******************************************************************************
#include "stm32f4xx_hal.h" //Librería HAL
#include "heartbeat.h"
#include "system.h"        //Para Error_Handler()

#define HB_TICK_HZ   10000U     //El contador va a 10 kHz, o sea 1 tick = 0.1 ms
#define HB_LED_PORT  GPIOH      //Puerto del LED
#define HB_LED_PIN   GPIO_PIN_1 //PH1: LED externo con su resistencia, visible desde arriba

static TIM_HandleTypeDef htim4; //"Handle" del timer: la HAL guarda aquí toda la config

// 1. heartbeat_init(): configura el pin del LED y el TIM4, y arranca el parpadeo.
// toggle_ms = cada cuánto cambia el LED (el main le pasa 250). Con 10 kHz cabe hasta 6553 ms (ARR de 16 bits)
void heartbeat_init(uint32_t toggle_ms)
{
    GPIO_InitTypeDef gpio = {0};

    // 1. Relojes: GPIOH para el LED y TIM4 para el timer
    __HAL_RCC_GPIOH_CLK_ENABLE(); //RCC_AHB1ENR: GPIOHEN
    __HAL_RCC_TIM4_CLK_ENABLE();  //RCC_APB1ENR: TIM4EN

    // 2. Pin del LED
    gpio.Pin   = HB_LED_PIN;
    gpio.Mode  = GPIO_MODE_OUTPUT_PP; //Salida push-pull
    gpio.Pull  = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW; //Para un LED sobra
    HAL_GPIO_Init(HB_LED_PORT, &gpio); //GPIOH_MODER = 01 (salida), GPIOH_OTYPER = 0 (push-pull)

    // 3. Base de tiempo: 100 MHz / 10000 = 10 kHz, y cuenta toggle_ms * 10 ticks
    htim4.Instance               = TIM4;
    htim4.Init.Prescaler         = (100000000U / HB_TICK_HZ) - 1U;          //TIMx_PSC = 9999
    htim4.Init.CounterMode       = TIM_COUNTERMODE_UP;                      //TIMx_CR1: DIR = 0 (cuenta hacia arriba)
    htim4.Init.Period            = (toggle_ms * (HB_TICK_HZ / 1000U)) - 1U; //TIMx_ARR: 250 ms -> 2499
    htim4.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1;
    htim4.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;           //TIMx_CR1: ARPE
    if (HAL_TIM_Base_Init(&htim4) != HAL_OK) { //Escribe TIMx_PSC y TIMx_ARR
        Error_Handler();
    }

    // 4. Interrupción: primero el NVIC y luego se arranca el timer con su interrupción de actualización
    HAL_NVIC_SetPriority(TIM4_IRQn, 3, 0); //Prioridad 3: la más baja de las que se usan
    HAL_NVIC_EnableIRQ(TIM4_IRQn);
    if (HAL_TIM_Base_Start_IT(&htim4) != HAL_OK) { //TIMx_DIER: UIE; TIMx_CR1: CEN
        Error_Handler();
    }
}

// 2. TIM4_IRQHandler(): ISR del TIM4 (el nombre tiene que ser igual al de la tabla de vectores)
void TIM4_IRQHandler(void)
{
    HAL_TIM_IRQHandler(&htim4); //La HAL revisa TIMx_SR, baja UIF y llama al callback
}

// 3. HAL_TIM_PeriodElapsedCallback(): la HAL la llama cuando el timer desborda (cada toggle_ms).
// Es el único timer que usa interrupción. Se revisa Instance por si otro timer llegara a usar este mismo callback
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    if (htim->Instance == TIM4) {
        HAL_GPIO_TogglePin(HB_LED_PORT, HB_LED_PIN); //Invierte el LED (GPIOx_ODR)
    }
}
