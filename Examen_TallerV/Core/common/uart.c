// uart.c - USART2 a 115200 8N1. RX: DMA circular + interrupción de IDLE. TX: bloqueante, por printf()
//
// ****Recepción: buffer circular que llena la DMA*********************************
//
//  La DMA copia cada byte que llega (USART_DR) a rx_buf[] sin que la CPU haga nada, y al
//  llegar al final vuelve a empezar (modo circular). Hay 2 "punteros" (índices):
//
//    rx_buf:  [ h | o | l | a | \r |   |   | ... |   ]   (64 bytes)
//               ^                    ^
//            rx_tail              rx_head
//         (hasta dónde ya       (hasta dónde escribió la DMA; lo actualiza
//          se leyó)              el callback cuando la línea queda quieta = IDLE)
//
//  uart_get_line() lee desde rx_tail hasta rx_head, arma la línea letra por letra y la
//  devuelve cuando ve el Enter. Si rx_tail == rx_head, no hay nada nuevo.
//
//  ¿Por qué IDLE? Sin IDLE, la HAL solo avisaría en la mitad (HT) y al final (TC) del buffer.
//  Un comando corto como "help" nunca llenaría la mitad y no nos enteraríamos. El IDLE avisa
//  cuando la línea RX lleva un byte entero de tiempo sin actividad, o sea, apenas terminas de escribir.
//
// ****Transmisión******************************************************************
//
//  printf() -> _write() (syscall.c) -> __io_putchar() por cada letra -> HAL_UART_Transmit().
//  Es bloqueante: espera a que salga cada letra (~87 us a 115200). Para respuestas cortas sobra.
//
// *********************************************************************************
#include <stdio.h> //printf(), setvbuf()
#include "stm32f4xx_hal.h"
#include "uart.h"
#include "system.h" //Para Error_Handler()

#define RX_SIZE   64U //Buffer circular donde escribe la DMA
#define LINE_MAX  40U //Línea de comando más larga, sin el '\0'

static UART_HandleTypeDef huart2;
static DMA_HandleTypeDef hdma_usart2_rx; //static (global) porque la HAL se queda con un puntero a él
static uint8_t rx_buf[RX_SIZE];          //La DMA escribe aquí los bytes que llegan, sin que la CPU haga nada
static volatile uint16_t rx_head = 0U;   //Hasta dónde ha escrito la DMA (lo actualiza el callback)
static volatile uint16_t rx_tail = 0U;   //Hasta dónde ya se leyó (lo avanza uart_get_line())

// 1. uart_init(): configura USART2 (PA2/PA3), su DMA (DMA1 stream 5, canal 4) y las interrupciones,
// y deja la recepción corriendo. Después de esto la CPU ya no tiene que estar pendiente de cada byte
void uart_init(void)
{
    GPIO_InitTypeDef gpio = {0};

    // 1. Relojes: USART2, sus pines (GPIOA) y el DMA1
    __HAL_RCC_USART2_CLK_ENABLE(); //RCC_APB1ENR: USART2EN
    __HAL_RCC_GPIOA_CLK_ENABLE();  //RCC_AHB1ENR: GPIOAEN
    __HAL_RCC_DMA1_CLK_ENABLE();   //RCC_AHB1ENR: DMA1EN

    // 2. Pines: PA2 = TX, PA3 = RX, con la AF7
    gpio.Pin       = GPIO_PIN_2 | GPIO_PIN_3;
    gpio.Mode      = GPIO_MODE_AF_PP;
    gpio.Pull      = GPIO_PULLUP;
    gpio.Speed     = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF7_USART2;
    HAL_GPIO_Init(GPIOA, &gpio); //GPIOA_MODER = 10 (función alterna), GPIOA_AFRL = 0111 (AF7)

    // 3. DMA1 stream 5, canal 4 = USART2_RX. En modo circular: al llegar al final vuelve a empezar solita
    hdma_usart2_rx.Instance                 = DMA1_Stream5;
    hdma_usart2_rx.Init.Channel             = DMA_CHANNEL_4;
    hdma_usart2_rx.Init.Direction           = DMA_PERIPH_TO_MEMORY; //De USART_DR a rx_buf
    hdma_usart2_rx.Init.PeriphInc           = DMA_PINC_DISABLE;     //Siempre se lee el mismo USART_DR
    hdma_usart2_rx.Init.MemInc              = DMA_MINC_ENABLE;      //En la memoria sí se avanza
    hdma_usart2_rx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;
    hdma_usart2_rx.Init.MemDataAlignment    = DMA_MDATAALIGN_BYTE;
    hdma_usart2_rx.Init.Mode                = DMA_CIRCULAR;         //Nunca se detiene, así no hay que rearrancarla
    hdma_usart2_rx.Init.Priority            = DMA_PRIORITY_HIGH;
    hdma_usart2_rx.Init.FIFOMode            = DMA_FIFOMODE_DISABLE;
    if (HAL_DMA_Init(&hdma_usart2_rx) != HAL_OK) { //DMA_SxCR: CHSEL, DIR, MINC, PSIZE, MSIZE, CIRC, PL
        Error_Handler();
    }
    __HAL_LINKDMA(&huart2, hdmarx, hdma_usart2_rx); //Une los 2 handles: la UART ya sabe cuál es su DMA

    // 4. USART2: 115200 baudios, 8 bits, sin paridad, 1 stop
    huart2.Instance          = USART2;
    huart2.Init.BaudRate     = 115200U;
    huart2.Init.WordLength   = UART_WORDLENGTH_8B;
    huart2.Init.StopBits     = UART_STOPBITS_1;
    huart2.Init.Parity       = UART_PARITY_NONE;
    huart2.Init.Mode         = UART_MODE_TX_RX;
    huart2.Init.HwFlowCtl    = UART_HWCONTROL_NONE;
    huart2.Init.OverSampling = UART_OVERSAMPLING_16;
    if (HAL_UART_Init(&huart2) != HAL_OK) { //USART_BRR (50 MHz / 115200); USART_CR1: UE, M, PCE, TE, RE; USART_CR2: STOP
        Error_Handler();
    }

    // 5. NVIC: el stream de la DMA (HT, TC) y la USART2 (IDLE, errores)
    HAL_NVIC_SetPriority(DMA1_Stream5_IRQn, 2, 0);
    HAL_NVIC_EnableIRQ(DMA1_Stream5_IRQn);
    HAL_NVIC_SetPriority(USART2_IRQn, 2, 0);
    HAL_NVIC_EnableIRQ(USART2_IRQn);

    // 6. Arrancar la recepción: el callback avisa cuando la línea queda quieta (IDLE) o en la mitad/final del buffer
    (void)HAL_UARTEx_ReceiveToIdle_DMA(&huart2, rx_buf, RX_SIZE); //USART_CR3: DMAR; USART_CR1: IDLEIE; DMA_SxNDTR = 64

    // 7. printf() sin buffer: cada letra sale de una vez (si no, el "> " y el borrado del backspace esperarían a un \n)
    setvbuf(stdout, NULL, _IONBF, 0);
}

// 2. uart_get_line(): pasa a la línea los bytes nuevos (desde rx_tail hasta rx_head). No devuelve las letras (eco): el Serial
// Monitor de VS Code ya las muestra al teclearlas. El Enter (\r o \n) termina la línea; las líneas vacías se
// ignoran (así el \r\n cuenta como un solo Enter). El backspace borra la última letra.
char *uart_get_line(void)
{
    static char line[LINE_MAX + 1U]; //+1 para el '\0'
    static uint8_t len = 0U;         //Letras que lleva la línea

    while (rx_tail != rx_head) { //Mientras haya bytes sin leer
        char c = (char)rx_buf[rx_tail];
        rx_tail = (uint16_t)((rx_tail + 1U) % RX_SIZE); //Avanza y al final del buffer vuelve a 0 (circular)

        if ((c == '\r') || (c == '\n')) { //Enter
            if (len > 0U) {
                line[len] = '\0'; //Todo string de C termina en '\0'
                len = 0U;         //La siguiente línea empieza de cero
                printf("\r\n");
                return line;
            }
        } else if ((c == '\b') || (c == '\x7F')) { //Backspace (según la terminal llega como 0x08 o 0x7F)
            if (len > 0U) {
                len--;           //Se olvida la última letra...
                printf("\b \b"); //...y se borra en la terminal: atrás, un espacio encima, atrás otra vez
            }
        } else if (len < LINE_MAX) { //Si la línea se llena, las letras que sobran se botan
            line[len] = c;
            len++;
        }
    }
    return NULL;
}

// 3. __io_putchar(): printf() termina llamando a esta función por cada letra (ver _write() en syscall.c)
int __io_putchar(int ch)
{
    uint8_t byte_aux = (uint8_t)ch;
    (void)HAL_UART_Transmit(&huart2, &byte_aux, 1U, 10U); //Escribe USART_DR y espera TXE/TC (bloqueante)
    return ch;
}

/* Parte de las interrupciones ----------------------------------------------- */

// 4. USART2_IRQHandler(): ISR de la USART2: aquí llegan el IDLE y los errores de recepción
void USART2_IRQHandler(void)
{
    HAL_UART_IRQHandler(&huart2);
}

// 5. DMA1_Stream5_IRQHandler(): ISR del DMA1 stream 5: aquí llegan la mitad (HT) y el final (TC) del buffer
void DMA1_Stream5_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_usart2_rx);
}

// 6. HAL_UARTEx_RxEventCallback(): la HAL la llama (dentro de una interrupción) con IDLE, HT o TC.
// Size = hasta qué posición del buffer ha escrito la DMA (en TC vale 64, que es la posición 0 otra vez)
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
{
    if (huart->Instance == USART2) {
        rx_head = (uint16_t)(Size % RX_SIZE);
    }
}

// 7. HAL_UART_ErrorCallback(): la HAL la llama si hubo un error de recepción (ruido, framing...). Con DMA el error detiene
// la recepción, entonces se vacía el buffer y se vuelve a arrancar desde el principio
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2) {
        rx_head = 0U;
        rx_tail = 0U;
        (void)HAL_UARTEx_ReceiveToIdle_DMA(&huart2, rx_buf, RX_SIZE);
    }
}
