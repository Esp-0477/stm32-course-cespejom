// system.c - Reloj a 100 MHz, LSE, MCO1 y manejador de errores
//
// ****Árbol de reloj que queda configurado**************************************
//
//   HSI 16 MHz --/M=8--> 2 MHz --xN=100--> VCO 200 MHz --/P=2--> PLLCLK 100 MHz = SYSCLK
//                                                                   |
//                         AHB /1 = HCLK 100 MHz (CPU, DMA, GPIO) <--+
//                         APB1 /2 = PCLK1 50 MHz  (USART2, I2C1, TIM2/3/4 -> x2 = 100 MHz)
//                         APB2 /1 = PCLK2 100 MHz (ADC1 -> /4 = 25 MHz)
//
//   LSE 32.768 kHz (cristal X2 de la Nucleo): solo se enciende para poder verlo en el MCO1.
//   MCO1 (PA8): sale una de las señales (HSI, LSE o PLL) dividida por 1 a 5.
//
// *******************************************************************************
#include "stm32f4xx_hal.h" //Librería HAL
#include "system.h"        //Prototipos de este archivo

// 1. SystemClock_Config(): reloj del micro (pregunta 2). La llama el main una sola vez, después de HAL_Init()
//   HSI (16 MHz) -> PLL -> SYSCLK = 100 MHz
//   AHB = 100 MHz, APB1 = 50 MHz (su máximo), APB2 = 100 MHz
//   Los timers del APB1 (TIM2, TIM3, TIM4) reciben 2 x 50 = 100 MHz porque el prescaler del APB1 no es 1
void SystemClock_Config(void)
{
    RCC_OscInitTypeDef osc = {0}; //Config de los osciladores y del PLL, en 0 para que no quede basura
    RCC_ClkInitTypeDef clk = {0}; //Config de los buses
    RCC_OscInitTypeDef lse = {0}; //Config solo del LSE (va aparte, ver el paso 4)

    // 1. Regulador en escala 1: es obligatorio para pasar de 84 MHz
    __HAL_RCC_PWR_CLK_ENABLE();                                    //RCC_APB1ENR: PWREN
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1); //PWR_CR: VOS = 11 (escala 1)

    // 2. PLL desde el HSI: 16 MHz / 8 * 100 / 2 = 100 MHz
    osc.OscillatorType      = RCC_OSCILLATORTYPE_HSI;
    osc.HSIState            = RCC_HSI_ON;
    osc.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
    osc.PLL.PLLState        = RCC_PLL_ON;
    osc.PLL.PLLSource       = RCC_PLLSOURCE_HSI;
    osc.PLL.PLLM            = 8U;            //16 MHz / 8 = 2 MHz a la entrada del VCO (debe estar entre 1 y 2 MHz)
    osc.PLL.PLLN            = 100U;          //2 MHz * 100 = 200 MHz en el VCO (debe estar entre 100 y 432 MHz)
    osc.PLL.PLLP            = RCC_PLLP_DIV2; //200 MHz / 2 = 100 MHz -> SYSCLK
    osc.PLL.PLLQ            = 4U;            //Salida para USB/SDIO, aquí no se usa
    if (HAL_RCC_OscConfig(&osc) != HAL_OK) { //RCC_CR: HSION, PLLON; RCC_PLLCFGR: PLLSRC, PLLM, PLLN, PLLP, PLLQ
        Error_Handler();
    }

    // 3. Buses y flash: entre 90 y 100 MHz (a 3.3 V) la flash necesita 3 wait states
    clk.ClockType      = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    clk.SYSCLKSource   = RCC_SYSCLKSOURCE_PLLCLK; //El PLL pasa a ser el reloj del sistema
    clk.AHBCLKDivider  = RCC_SYSCLK_DIV1;         //HCLK = 100 MHz
    clk.APB1CLKDivider = RCC_HCLK_DIV2;           //PCLK1 = 50 MHz (el APB1 no puede pasar de 50 MHz)
    clk.APB2CLKDivider = RCC_HCLK_DIV1;           //PCLK2 = 100 MHz
    if (HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_3) != HAL_OK) { //FLASH_ACR: LATENCY = 3; RCC_CFGR: SW, HPRE, PPRE1, PPRE2
        Error_Handler();
    }

    // 4. LSE: el cristal de 32.768 kHz de la Nucleo (X2). Va en una llamada aparte para que,
    //    si la tarjeta no lo trae, solo se ignore (el MCO1 con LSE queda sin señal) y el resto siga funcionando
    lse.OscillatorType = RCC_OSCILLATORTYPE_LSE;
    lse.LSEState       = RCC_LSE_ON;
    (void)HAL_RCC_OscConfig(&lse); //PWR_CR: DBP (permiso para escribir el dominio de backup); RCC_BDCR: LSEON

    // 5. MCO1 en PA8, activo desde el arranque: PLL / 4 = 25 MHz (con comandos se cambia la fuente y el prescaler)
    HAL_RCC_MCOConfig(RCC_MCO1, RCC_MCO1SOURCE_PLLCLK, RCC_MCODIV_4); //RCC_CFGR: MCO1 = 11, MCO1PRE = 110; PA8: GPIOA_MODER = 10, GPIOA_AFRH = AF0
}

// 2. Error_Handler(): a dónde se va el programa si una función de configuración de la HAL falla.
// Se queda trabado a propósito: así el error no pasa desapercibido (el LED deja de parpadear)
void Error_Handler(void)
{
    __disable_irq(); //Apaga todas las interrupciones: el LED de estado se congela y así se ve que la CPU se quedó pegada
    while (1) {
        //Se queda aquí para siempre; con el depurador se puede ver en qué parte terminó
    }
}
