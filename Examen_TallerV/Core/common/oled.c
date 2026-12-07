// oled.c - SSD1306: buffer de 128 x 64 (1 bit por pixel) y una fuente de 5x7 con solo las letras que se usan
// Memoria del SSD1306: 8 "páginas" de 8 pixeles de alto. Cada byte es una columna de 8 pixeles (bit 0 arriba)
//
// ****Cómo está organizada la pantalla**********************************************
//
//          columna 0   1   2  ...  127
//   página 0  [byte][byte][byte] ... [byte]     <- filas de pixeles 0 a 7
//   página 1  [byte][byte][byte] ... [byte]     <- filas 8 a 15
//     ...
//   página 7  [byte][byte][byte] ... [byte]     <- filas 56 a 63
//
//   Un byte = una columna de 8 pixeles:  bit 0 = pixel de arriba ... bit 7 = pixel de abajo
//   Pixel (x, y) -> oled_buf[x + (y / 8) * 128], bit (y % 8)
//
//  Por I2C, cada envío empieza con un byte de control: 0x00 = lo que sigue son comandos,
//  0x40 = lo que sigue son pixeles. La HAL lo manda como si fuera el "registro" (Mem_Write).
//
// ***********************************************************************************
#include <string.h> //memset(), memcpy(), memcmp(), strchr()
#include "oled.h"
#include "i2c1.h"   //hi2c1

#define OLED_ADDR   (0x3CU << 1) //Dirección de 7 bits corrida 1 a la izquierda (así la pide la HAL)
#define OLED_W      128U
#define OLED_CMD    0x00U        //Byte de control: lo que sigue son comandos
#define OLED_DATA   0x40U        //Byte de control: lo que sigue son pixeles

static uint8_t oled_buf[OLED_W * 8U];  //1024 bytes = 128 columnas x 8 páginas. Aquí se dibuja
static uint8_t oled_sent[OLED_W * 8U]; //Lo que ya tiene la pantalla: así solo se mandan las páginas que cambian

// Fuente: font[i] es el dibujo de font_chars[i], 5 columnas por letra
static const char font_chars[] = " 0123456789:/%-ACDEFHIJLMNOPRSTUWXY";
static const uint8_t font[][5] = {
    {0x00, 0x00, 0x00, 0x00, 0x00}, // ' '
    {0x3E, 0x51, 0x49, 0x45, 0x3E}, // 0
    {0x00, 0x42, 0x7F, 0x40, 0x00}, // 1
    {0x42, 0x61, 0x51, 0x49, 0x46}, // 2
    {0x21, 0x41, 0x45, 0x4B, 0x31}, // 3
    {0x18, 0x14, 0x12, 0x7F, 0x10}, // 4
    {0x27, 0x45, 0x45, 0x45, 0x39}, // 5
    {0x3C, 0x4A, 0x49, 0x49, 0x30}, // 6
    {0x01, 0x71, 0x09, 0x05, 0x03}, // 7
    {0x36, 0x49, 0x49, 0x49, 0x36}, // 8
    {0x06, 0x49, 0x49, 0x29, 0x1E}, // 9
    {0x00, 0x36, 0x36, 0x00, 0x00}, // :
    {0x20, 0x10, 0x08, 0x04, 0x02}, // /
    {0x23, 0x13, 0x08, 0x64, 0x62}, // %
    {0x08, 0x08, 0x08, 0x08, 0x08}, // -
    {0x7E, 0x11, 0x11, 0x11, 0x7E}, // A
    {0x3E, 0x41, 0x41, 0x41, 0x22}, // C
    {0x7F, 0x41, 0x41, 0x22, 0x1C}, // D
    {0x7F, 0x49, 0x49, 0x49, 0x41}, // E
    {0x7F, 0x09, 0x09, 0x01, 0x01}, // F
    {0x7F, 0x08, 0x08, 0x08, 0x7F}, // H
    {0x00, 0x41, 0x7F, 0x41, 0x00}, // I
    {0x20, 0x40, 0x41, 0x3F, 0x01}, // J
    {0x7F, 0x40, 0x40, 0x40, 0x40}, // L
    {0x7F, 0x02, 0x0C, 0x02, 0x7F}, // M
    {0x7F, 0x04, 0x08, 0x10, 0x7F}, // N
    {0x3E, 0x41, 0x41, 0x41, 0x3E}, // O
    {0x7F, 0x09, 0x09, 0x09, 0x06}, // P
    {0x7F, 0x09, 0x19, 0x29, 0x46}, // R
    {0x46, 0x49, 0x49, 0x49, 0x31}, // S
    {0x01, 0x01, 0x7F, 0x01, 0x01}, // T
    {0x3F, 0x40, 0x40, 0x40, 0x3F}, // U
    {0x3F, 0x40, 0x38, 0x40, 0x3F}, // W
    {0x63, 0x14, 0x08, 0x14, 0x63}, // X
    {0x07, 0x08, 0x70, 0x08, 0x07}, // Y
};

// 1. oled_cmd(): manda n comandos seguidos (byte de control 0x00). Si la OLED no responde no pasa nada
static void oled_cmd(uint8_t *cmds, uint16_t n)
{
    (void)HAL_I2C_Mem_Write(&hi2c1, OLED_ADDR, OLED_CMD, I2C_MEMADD_SIZE_8BIT, cmds, n, 50U);
}

// 2. oled_init(): secuencia de arranque del SSD1306. Lo demás (contraste, multiplex...) se deja con los valores de fábrica
void oled_init(void)
{
    uint8_t cmds[] = {
        0xAE,       //Pantalla apagada mientras se configura
        0x20, 0x00, //Direccionamiento horizontal: los 1024 bytes entran seguidos, página por página
        0xA1,       //Columnas en espejo y...
        0xC8,       //...filas de abajo hacia arriba: así el módulo se lee derecho
        0x8D, 0x14, //Charge pump encendida (genera el voltaje del panel desde los 3.3 V)
        0xAF        //Pantalla encendida
    };
    oled_cmd(cmds, sizeof cmds);
    memset(oled_sent, 0xFF, sizeof oled_sent); //Distinto a cualquier dibujo: el primer refresco manda las 8 páginas
}

// 3. oled_clear(): pone todo el buffer en 0 (pixeles apagados). No toca la pantalla hasta el siguiente oled_update()
void oled_clear(void)
{
    memset(oled_buf, 0, sizeof oled_buf);
}

// 4. oled_box(): prende los pixeles de un rectángulo. Sirve para el marco (rectángulos de 1 pixel de grueso) y la pelotita
void oled_box(uint8_t x, uint8_t y, uint8_t w, uint8_t h)
{
    for (uint32_t col = x; col < (uint32_t)(x + w); col++) {
        for (uint32_t row = y; row < (uint32_t)(y + h); row++) {
            oled_buf[col + ((row / 8U) * OLED_W)] |= (uint8_t)(1U << (row % 8U)); //Byte de la página, bit de la fila
        }
    }
}

// 5. oled_text(): copia las letras al buffer: cada una ocupa 5 columnas + 1 de espacio. Las que no están en la fuente quedan en blanco
void oled_text(uint8_t x, uint8_t page, const char *text)
{
    for (; (*text != '\0') && (x <= (OLED_W - 6U)); text++) {
        const char *found = strchr(font_chars, *text); //Busca la letra en la lista
        if (found != NULL) {
            memcpy(&oled_buf[(page * OLED_W) + x], font[found - font_chars], 5U);
        }
        x = (uint8_t)(x + 6U);
    }
}

// 6. oled_update(): manda solo las páginas que cambiaron desde el último envío. Cada página son 128 bytes: ~12 ms a 100 kHz
// (las 8 juntas tardarían ~100 ms y en ese tiempo el lazo principal no hace nada más)
void oled_update(void)
{
    for (uint8_t page = 0U; page < 8U; page++) {
        uint8_t *now  = &oled_buf[page * OLED_W];
        uint8_t *sent = &oled_sent[page * OLED_W];

        if (memcmp(now, sent, OLED_W) != 0) { //La página cambió
            uint8_t window[] = { 0x21, 0, OLED_W - 1U, //Columnas 0 a 127...
                                 0x22, page, page };   //...solo de esta página
            oled_cmd(window, sizeof window);
            if (HAL_I2C_Mem_Write(&hi2c1, OLED_ADDR, OLED_DATA, I2C_MEMADD_SIZE_8BIT, now, OLED_W, 50U) == HAL_OK) {
                memcpy(sent, now, OLED_W); //Ya quedó en la pantalla (si falló, se repite en el siguiente refresco)
            }
        }
    }
}
