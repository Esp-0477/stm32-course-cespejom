// adc.c - TIM2 (solo genera el TRGO) -> ADC1 (2 canales en modo scan) -> DMA2 circular -> 2 arreglos de 512
//
// ****La cadena completa (pregunta 5)*********************************************
//
//   TIM2 (100 MHz)        ADC1 (25 MHz)                 DMA2 stream 0          RAM
//   +------------+ TRGO  +----------------------+ DR   +-------------+   +----------------+
//   | CNT -> ARR |------>| rank 1: IN11 (VRx)   |----->| circular,   |-->| adc_dma_buf    |
//   | update     |       | rank 2: IN8  (VRy)   |      | 16 bits     |   | [1024]         |
//   +------------+       +----------------------+      +-------------+   +----------------+
//    sin interrupción     EXTEN = 01, EXTSEL = 0110      IRQ al llenarse         |
//                                                        (TC)                    v
//                                              HAL_ADC_ConvCpltCallback(): separa en
//                                              adc_vrx[512] (pares) y adc_vry[512] (impares)
//
//  Cada flanco del TRGO convierte los 2 canales (modo scan). La CPU no participa en el
//  muestreo: solo despierta cuando el buffer se llena (cada 512 pares) para separar los canales.
//
//  Tiempo de conversión: (84 ciclos de muestreo + 12 de conversión) / 25 MHz = 3.84 us por
//  canal, 7.68 us los 2 -> como máximo ~130 kHz. Por eso el comando acepta hasta 100 kHz.
//
//  Con la señal del generador (800 a 3000 Hz) a 30 kHz quedan 10 a 37 muestras por ciclo,
//  bastante más que las 2 que pide Nyquist.
//
// *********************************************************************************
#include "stm32f4xx_hal.h"
#include "adc.h"
#include "system.h" //Para Error_Handler()

#define TIM2_CLK_HZ    100000000U  //TIM2 está en el APB1: 2 x 50 MHz = 100 MHz
#define ADC_FS_DEFAULT 30000U      //30 kHz al arrancar: 10 muestras por ciclo a 3 kHz
#define ADC_BUF_LEN    (2U * ADC_N) //La DMA guarda los 2 canales intercalados: VRx, VRy, VRx, VRy...

volatile uint16_t adc_vrx[ADC_N];
volatile uint16_t adc_vry[ADC_N];
volatile bool     adc_hold = false;

static uint16_t adc_dma_buf[ADC_BUF_LEN]; //Aquí escribe la DMA
static ADC_HandleTypeDef hadc1;
static DMA_HandleTypeDef hdma_adc1;
static TIM_HandleTypeDef htim2;

// 1. adc_init(): configura los pines, la DMA, el ADC y el TIM2, y arranca el muestreo (lo llama app_init())
void adc_init(void)
{
    GPIO_InitTypeDef gpio = {0};
    ADC_ChannelConfTypeDef channel = {0};
    TIM_MasterConfigTypeDef master = {0};

    // 1. Relojes
    __HAL_RCC_GPIOB_CLK_ENABLE(); //RCC_AHB1ENR: GPIOBEN
    __HAL_RCC_GPIOC_CLK_ENABLE(); //RCC_AHB1ENR: GPIOCEN
    __HAL_RCC_DMA2_CLK_ENABLE();  //RCC_AHB1ENR: DMA2EN
    __HAL_RCC_ADC1_CLK_ENABLE();  //RCC_APB2ENR: ADC1EN
    __HAL_RCC_TIM2_CLK_ENABLE();  //RCC_APB1ENR: TIM2EN

    // 2. Pines en modo analógico
    gpio.Mode = GPIO_MODE_ANALOG;
    gpio.Pull = GPIO_NOPULL;
    gpio.Pin  = GPIO_PIN_1;
    HAL_GPIO_Init(GPIOC, &gpio); //PC1 = ADC1_IN11 (VRx): GPIOC_MODER = 11 (analógico)
    gpio.Pin  = GPIO_PIN_0;
    HAL_GPIO_Init(GPIOB, &gpio); //PB0 = ADC1_IN8 (VRy): GPIOB_MODER = 11

    // 3. DMA2 stream 0, canal 0 = ADC1. De a 16 bits y circular: cuando llena el buffer vuelve a empezar
    hdma_adc1.Instance                 = DMA2_Stream0;
    hdma_adc1.Init.Channel             = DMA_CHANNEL_0;
    hdma_adc1.Init.Direction           = DMA_PERIPH_TO_MEMORY; //De ADC_DR a adc_dma_buf
    hdma_adc1.Init.PeriphInc           = DMA_PINC_DISABLE;     //Siempre el mismo ADC_DR
    hdma_adc1.Init.MemInc              = DMA_MINC_ENABLE;
    hdma_adc1.Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD;
    hdma_adc1.Init.MemDataAlignment    = DMA_MDATAALIGN_HALFWORD;
    hdma_adc1.Init.Mode                = DMA_CIRCULAR;
    hdma_adc1.Init.Priority            = DMA_PRIORITY_HIGH;
    hdma_adc1.Init.FIFOMode            = DMA_FIFOMODE_DISABLE;
    if (HAL_DMA_Init(&hdma_adc1) != HAL_OK) { //DMA_SxCR: CHSEL, DIR, MINC, PSIZE = MSIZE = 01 (16 bits), CIRC, PL
        Error_Handler();
    }
    __HAL_LINKDMA(&hadc1, DMA_Handle, hdma_adc1); //El ADC ya sabe cuál es su DMA

    // 4. ADC1: 12 bits, 2 canales en scan, cada flanco del TRGO del TIM2 convierte la secuencia una vez
    hadc1.Instance                   = ADC1;
    hadc1.Init.ClockPrescaler        = ADC_CLOCK_SYNC_PCLK_DIV4;         //ADC_CCR: ADCPRE = 01 -> 100 MHz / 4 = 25 MHz (máx. 36)
    hadc1.Init.Resolution            = ADC_RESOLUTION_12B;               //ADC_CR1: RES = 00 (12 bits)
    hadc1.Init.ScanConvMode          = ENABLE;                           //ADC_CR1: SCAN = 1 (convierte toda la secuencia)
    hadc1.Init.ContinuousConvMode    = DISABLE;                          //ADC_CR2: CONT = 0 (espera el siguiente disparo)
    hadc1.Init.DiscontinuousConvMode = DISABLE;                          //ADC_CR1: DISCEN = 0
    hadc1.Init.ExternalTrigConv      = ADC_EXTERNALTRIGCONV_T2_TRGO;     //ADC_CR2: EXTSEL = 0110 (TIM2 TRGO)
    hadc1.Init.ExternalTrigConvEdge  = ADC_EXTERNALTRIGCONVEDGE_RISING;  //ADC_CR2: EXTEN = 01 (flanco de subida)
    hadc1.Init.DataAlign             = ADC_DATAALIGN_RIGHT;              //ADC_CR2: ALIGN = 0 (a la derecha)
    hadc1.Init.NbrOfConversion       = 2U;                               //ADC_SQR1: L = 0001 (2 conversiones)
    hadc1.Init.DMAContinuousRequests = ENABLE;                           //ADC_CR2: DDS = 1 (pide DMA siempre, para el modo circular)
    hadc1.Init.EOCSelection          = ADC_EOC_SEQ_CONV;                 //ADC_CR2: EOCS = 0 (EOC al final de la secuencia)
    if (HAL_ADC_Init(&hadc1) != HAL_OK) {
        Error_Handler();
    }

    // Secuencia: primero VRx y luego VRy. 84 ciclos de muestreo: (84 + 12) / 25 MHz = 3.84 us por canal
    channel.Channel      = ADC_CHANNEL_11;
    channel.Rank         = 1U;
    channel.SamplingTime = ADC_SAMPLETIME_84CYCLES;
    if (HAL_ADC_ConfigChannel(&hadc1, &channel) != HAL_OK) { //ADC_SQR3: SQ1 = 11; ADC_SMPR1: SMP11 = 100
        Error_Handler();
    }
    channel.Channel      = ADC_CHANNEL_8;
    channel.Rank         = 2U;
    if (HAL_ADC_ConfigChannel(&hadc1, &channel) != HAL_OK) { //ADC_SQR3: SQ2 = 8; ADC_SMPR2: SMP8 = 100
        Error_Handler();
    }

    // 5. TIM2: no usa interrupción, cada desborde (update) sale por el TRGO y dispara el ADC
    htim2.Instance               = TIM2;
    htim2.Init.Prescaler         = 0U;                                   //TIMx_PSC = 0: cuenta a 100 MHz (1 tick = 10 ns)
    htim2.Init.CounterMode       = TIM_COUNTERMODE_UP;
    htim2.Init.Period            = (TIM2_CLK_HZ / ADC_FS_DEFAULT) - 1U; //TIMx_ARR: 100 MHz / 30 kHz - 1 = 3332
    htim2.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1;
    htim2.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;        //TIMx_CR1: ARPE (un ARR nuevo entra al final del periodo)
    if (HAL_TIM_Base_Init(&htim2) != HAL_OK) {
        Error_Handler();
    }
    master.MasterOutputTrigger = TIM_TRGO_UPDATE;              //TIMx_CR2: MMS = 010 (el update sale por el TRGO)
    master.MasterSlaveMode     = TIM_MASTERSLAVEMODE_DISABLE;  //TIMx_SMCR: MSM = 0
    if (HAL_TIMEx_MasterConfigSynchronization(&htim2, &master) != HAL_OK) {
        Error_Handler();
    }

    // 6. NVIC: solo la interrupción de la DMA (buffer lleno). Prioridad 1: la más alta, la copia no puede esperar
    HAL_NVIC_SetPriority(DMA2_Stream0_IRQn, 1, 0);
    HAL_NVIC_EnableIRQ(DMA2_Stream0_IRQn);

    // 7. Arrancar: primero el ADC con su DMA (queda esperando el disparo) y luego el timer
    if (HAL_ADC_Start_DMA(&hadc1, (uint32_t *)adc_dma_buf, ADC_BUF_LEN) != HAL_OK) { //ADC_CR2: ADON, DMA; DMA_SxNDTR = 1024; DMA_SxCR: EN
        Error_Handler();
    }
    __HAL_DMA_DISABLE_IT(&hdma_adc1, DMA_IT_HT); //DMA_SxCR: HTIE = 0 (la mitad del buffer no se usa)
    if (HAL_TIM_Base_Start(&htim2) != HAL_OK) {   //TIMx_CR1: CEN (sin UIE: no hay interrupción del TIM2)
        Error_Handler();
    }
}

// 2. adc_set_fs(): cambia la frecuencia de muestreo cambiando el periodo del TIM2.
// ARR = 100 MHz / hz - 1. Como la división es entera, la fs real puede quedar un poquito distinta
// (30000 Hz -> ARR = 3332 -> 30003 Hz); por eso devuelve la que quedó de verdad
uint32_t adc_set_fs(uint32_t hz)
{
    __HAL_TIM_SET_AUTORELOAD(&htim2, (TIM2_CLK_HZ / hz) - 1U); //TIMx_ARR
    return adc_get_fs();
}

// 3. adc_get_fs(): la frecuencia real sale del ARR: fs = 100 MHz / (ARR + 1)
uint32_t adc_get_fs(void)
{
    return TIM2_CLK_HZ / (__HAL_TIM_GET_AUTORELOAD(&htim2) + 1U); //Lee TIMx_ARR
}

/* Parte de las interrupciones ----------------------------------------------- */

// 4. DMA2_Stream0_IRQHandler(): ISR del DMA2 stream 0: llega cuando la DMA terminó una vuelta del buffer (TC)
void DMA2_Stream0_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_adc1); //Baja DMA_LISR: TCIF0 y llama al callback del ADC
}

// 5. HAL_ADC_ConvCpltCallback(): la HAL la llama cuando el buffer se llenó (512 pares). Separa los 2 canales en sus arreglos.
// La DMA sigue escribiendo desde el inicio, pero la copia es mucho más rápida que el muestreo
void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc)
{
    if (!adc_hold) { //Mientras se imprimen los datos no se tocan, para que salga una sola captura
        for (uint32_t i = 0U; i < ADC_N; i++) {
            adc_vrx[i] = adc_dma_buf[2U * i];        //Posiciones pares: rank 1 = VRx
            adc_vry[i] = adc_dma_buf[(2U * i) + 1U]; //Posiciones impares: rank 2 = VRy
        }
    }
}
