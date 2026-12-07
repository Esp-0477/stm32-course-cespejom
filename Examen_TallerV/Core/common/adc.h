// adc.h - ADC1 con 2 canales (joystick VRx en PC1, VRy en PB0), disparado por el TRGO del TIM2, con DMA (pregunta 5)
//
// Lo que otros archivos pueden usar:
//   - adc_vrx[] y adc_vry[]: la última captura completa (512 datos de cada canal). La lee
//     app.c (pantalla del joystick) y commands.c (comando adcdata).
//   - adc_hold: commands.c lo pone en true mientras imprime, para que no cambien a la mitad.
//   - adc_set_fs() / adc_get_fs(): cambiar o consultar la frecuencia de muestreo.
//
// ¿Por qué uint16_t? El ADC da 12 bits (0..4095); no cabe en uint8_t (máx. 255) y uint32_t
// gastaría el doble de RAM sin necesidad: 512 * 2 bytes = 1 KB por arreglo.
#ifndef ADC_H
#define ADC_H

#include <stdbool.h>
#include <stdint.h>

#define ADC_N           512U   //Datos por canal
#define ADC_FS_MIN_HZ   100U   //Frecuencia de muestreo mínima que acepta el comando
#define ADC_FS_MAX_HZ   100000U //Máxima: cada par de conversiones tarda ~7.7 us, así que 100 kHz todavía cabe

extern volatile uint16_t adc_vrx[ADC_N]; //Última captura de VRx (PC1, ADC1_IN11). 12 bits caben en uint16_t
extern volatile uint16_t adc_vry[ADC_N]; //Última captura de VRy (PB0, ADC1_IN8)
extern volatile bool     adc_hold;       //true = no se actualizan los arreglos (mientras se imprimen)

void     adc_init(void);            //Configura TIM2, ADC1 y DMA2, y arranca el muestreo
uint32_t adc_set_fs(uint32_t hz);   //Cambia la frecuencia de muestreo (TIM2_ARR); devuelve la que quedó de verdad
uint32_t adc_get_fs(void);          //Frecuencia de muestreo actual en Hz

#endif
