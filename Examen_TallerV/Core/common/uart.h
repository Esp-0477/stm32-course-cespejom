// uart.h - Consola de comandos por USART2 (PA2/PA3, va al ST-LINK por el USB)
// Recepción por DMA (como en la tarea 3) y transmisión bloqueante con printf()
//
// Cómo se usa:
//   uart_init();                      //Una vez
//   char *line = uart_get_line();     //Muchas veces (en el lazo): NULL o la línea completa
//   printf("hola %d\r\n", 5);         //Para responder: printf termina en __io_putchar() (uart.c)
#ifndef UART_H
#define UART_H

void  uart_init(void);     //Configura la USART2 y su DMA, y arranca la recepción
char *uart_get_line(void); //Devuelve la línea cuando llega el Enter; NULL si todavía no hay una línea completa

#endif
