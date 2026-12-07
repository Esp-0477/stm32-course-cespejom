// app.h - Las 2 funciones de la aplicación (Core/app_examen/app.c); el main solo conoce estas dos
//
// Por qué existe: así el main.c no tiene que saber nada de la UART, el ADC, el motor, etc.
// Si mañana cambia la aplicación (otro examen, otro sensor), se cambia app.c y el main queda igual.
//
// Uso (desde el main):
//     app_init();             //Una vez
//     while (1) { app_loop(); } //Para siempre
#ifndef APP_H //Guarda de inclusión: evita que el header se incluya 2 veces y salgan errores de redefinición
#define APP_H

void app_init(void);   //Se llama una sola vez, después de que el reloj y el LED de estado ya están corriendo
void app_loop(void);   //Se llama todo el tiempo desde el while(1) del main()

#endif
