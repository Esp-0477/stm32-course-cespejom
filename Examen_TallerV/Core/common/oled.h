// oled.h - Driver mínimo de la OLED SSD1306 de 128x64 por I2C1, dirección 0x3C (pregunta 8)
// Se dibuja en un buffer en RAM y oled_update() manda a la pantalla solo las páginas que cambiaron
//
// Uso típico (cada cuadro):
//   oled_clear();                     //Borra el buffer
//   oled_text(0, 0, "HOLA");          //Dibuja en el buffer (todavía no se ve nada)
//   oled_box(10, 20, 5, 5);
//   oled_update();                    //Ahora sí: manda a la pantalla lo que cambió
//
// OJO: es para la SSD1306 de 128x64 (0.96"). La de 1.3" trae otro chip (SH1106) y no funciona igual.
#ifndef OLED_H
#define OLED_H

#include <stdint.h>

void oled_init(void);   //Secuencia de arranque del SSD1306
void oled_clear(void);  //Borra el buffer (no la pantalla)
void oled_box(uint8_t x, uint8_t y, uint8_t w, uint8_t h);   //Rectángulo relleno de w x h pixeles desde (x, y)
void oled_text(uint8_t x, uint8_t page, const char *text);   //Texto de 5x7 en la fila 'page' (0..7, cada una de 8 pixeles)
void oled_update(void); //Manda a la pantalla las páginas del buffer que cambiaron desde el último envío

#endif
