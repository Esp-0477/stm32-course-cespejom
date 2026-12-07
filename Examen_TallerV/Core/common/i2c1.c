// i2c1.c - I2C1 maestro a 100 kHz, en modo polling (bloqueante)
//
// ****El bus**********************************************************************
//
//   STM32 (maestro)         DS1307 (0x68)        OLED SSD1306 (0x3C)
//   PB8 SCL ----+-------------- SCL ------------------ SCL
//   PB9 SDA ----|---+---------- SDA ------------------ SDA
//               |   |
//          pull-ups de los módulos (el RTC a 5 V, la OLED a 3.3 V)
//
//  Open-drain: los dispositivos solo pueden bajar la línea a 0; la suben las resistencias
//  de pull-up. Por eso el pin se configura GPIO_MODE_AF_OD. PB8 y PB9 aguantan 5 V (FT).
//  OJO: si un módulo se queda sin alimentación, sus pull-ups jalan el bus a 0 y se cae todo
//  el I2C (RTC y OLED a la vez).
//
// *********************************************************************************
#include "i2c1.h"
#include "system.h" //Para Error_Handler()

I2C_HandleTypeDef hi2c1;

// 1. i2c1_init(): configura PB8/PB9 y el I2C1. La llama app_init() antes de oled_init()
void i2c1_init(void)
{
    GPIO_InitTypeDef gpio = {0};

    // 1. Relojes
    __HAL_RCC_GPIOB_CLK_ENABLE(); //RCC_AHB1ENR: GPIOBEN
    __HAL_RCC_I2C1_CLK_ENABLE();  //RCC_APB1ENR: I2C1EN

    // 2. Pines: PB8 = SCL, PB9 = SDA, AF4 y open-drain. Las pull-ups ya vienen en los módulos
    gpio.Pin       = GPIO_PIN_8 | GPIO_PIN_9;
    gpio.Mode      = GPIO_MODE_AF_OD;
    gpio.Pull      = GPIO_NOPULL;
    gpio.Speed     = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF4_I2C1;
    HAL_GPIO_Init(GPIOB, &gpio); //GPIOB_MODER = 10, GPIOB_OTYPER = 1 (open-drain), GPIOB_AFRH = 0100 (AF4)

    // 3. I2C1 en modo estándar (100 kHz), direcciones de 7 bits
    hi2c1.Instance             = I2C1;
    hi2c1.Init.ClockSpeed      = 100000U;
    hi2c1.Init.DutyCycle       = I2C_DUTYCYCLE_2;
    hi2c1.Init.OwnAddress1     = 0U;
    hi2c1.Init.AddressingMode  = I2C_ADDRESSINGMODE_7BIT;
    hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
    hi2c1.Init.OwnAddress2     = 0U;
    hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    hi2c1.Init.NoStretchMode   = I2C_NOSTRETCH_DISABLE;
    if (HAL_I2C_Init(&hi2c1) != HAL_OK) { //I2C_CR2: FREQ = 50 (MHz del APB1); I2C_CCR = 250; I2C_TRISE = 51; I2C_CR1: PE
        Error_Handler();
    }
}
