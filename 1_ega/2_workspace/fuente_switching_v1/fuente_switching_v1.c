/* 
Inicializo todos los periféricos (I2C, ADC, PWM, GPIO).

0.Configuro el PWM para controlar el MOSFET de la fuente, y el ADC para leer la salida.

1.Lee el potenciómetro con el ADC0 para obtener el valor de ajuste.

2.Actualiza el ciclo de trabajo del PWM (duty cycle) en función del valor del potenciómetro.

3.Lee el divisor resistivo con el ADC1 para obtener el voltaje de salida real.

4.Muestra el voltaje en el LCD.

5.Verifica si el voltaje está fuera de rango (menor a 12V o mayor a 24V).

6.Activa el buzzer a través del GPIO en caso de alarma.

7.Reservo pines para los  botones, que usare en la siguiente version.

*/
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/i2c.h"
#include "hardware/gpio.h"
#include "hardware/adc.h"
#include "hardware/pwm.h"
#include "lcd.h"

// --- Configuracion de Hardware ---

// LCD
#define I2C_PORT i2c0
#define I2C_SDA_PIN 4
#define I2C_SCL_PIN 5
#define LCD_ADDR 0x27

// ADC
#define POT_PIN 26      // ADC0
#define SALIDA_PIN 27   // ADC1

// PWM
#define PWM_PIN 15      // GPIO para la salida PWM
#define PWM_FREQ 500000 // Frecuencia del PWM (500kHz)

// ALARMA
#define BUZZER_PIN 14   // GPIO para el buzzer

// BOTONES (Reservados para un futuro menu)
#define B1_PIN 10
#define B2_PIN 11
#define B3_PIN 12
#define B4_PIN 13

// --- Conversiones y limites ---
#define ADC_MAX 4095.0f
#define VOLTAJE_MAX_ADC 3.3f
#define VOLTAJE_SALIDA_MAX 24.0f
#define VOLTAJE_SALIDA_MIN 12.0f

// Relacion de conversion del divisor resistivo (debe ser calculada)
// Usando R1 = 68k y R2 = 10k: 10/(68+10) = 0.1282
#define DIVISOR_FACTOR 0.1282f

// --- Funciones auxiliares ---
float adc_a_voltaje(uint16_t adc_raw) {
    return (float)adc_raw / ADC_MAX * VOLTAJE_MAX_ADC;
}

float adc_a_salida(uint16_t adc_raw) {
    float v_adc = adc_a_voltaje(adc_raw);
    return v_adc / DIVISOR_FACTOR;
}

void init_gpio_buttons() {
    gpio_init(B1_PIN);
    gpio_set_dir(B1_PIN, GPIO_IN);
    gpio_init(B2_PIN);
    gpio_set_dir(B2_PIN, GPIO_IN);
    gpio_init(B3_PIN);
    gpio_set_dir(B3_PIN, GPIO_IN);
    gpio_init(B4_PIN);
    gpio_set_dir(B4_PIN, GPIO_IN);
}

int main() {
    stdio_init_all();
    printf("Iniciando la fuente switching...\n");

    // --- Inicializacion de Perifericos ---

    // I2C para LCD
    i2c_init(I2C_PORT, 100 * 1000);
    gpio_set_function(I2C_SDA_PIN, GPIO_FUNC_I2C);
    gpio_set_function(I2C_SCL_PIN, GPIO_FUNC_I2C);
    gpio_pull_up(I2C_SDA_PIN);
    gpio_pull_up(I2C_SCL_PIN);
    lcd_init(I2C_PORT, LCD_ADDR);

    // ADC
    adc_init();
    adc_gpio_init(POT_PIN);
    adc_gpio_init(SALIDA_PIN);

    // PWM
    gpio_set_function(PWM_PIN, GPIO_FUNC_PWM);
    uint slice_num = pwm_gpio_to_slice_num(PWM_PIN);
    pwm_set_wrap(slice_num, 255); // Wrap de 0 a 255 (resolucion de 8 bits)
    pwm_set_enabled(slice_num, true);

    // GPIO para Buzzer y Botones
    gpio_init(BUZZER_PIN);
    gpio_set_dir(BUZZER_PIN, GPIO_OUT);
    init_gpio_buttons(); // Reservamos los pines para los botones

    lcd_clear();
    lcd_set_cursor(0, 0);
    lcd_string("Fuente SW: OK");

    // --- Bucle principal ---
    while (true) {
        // --- 1. Lectura del Potenciometro y control del PWM ---
        adc_select_input(0); // Seleccionamos el pin ADC0
        uint16_t adc_pot = adc_read();
        
        // Convertimos el valor del ADC a un duty cycle para el PWM
        // El valor del duty cycle va de 0 a 255, igual que el wrap
        uint8_t duty_cycle = (uint8_t)((float)adc_pot / ADC_MAX * 255.0f);
        pwm_set_chan_level(slice_num, pwm_gpio_to_channel(PWM_PIN), duty_cycle);

        // --- 2. Medicion del voltaje de salida ---
        adc_select_input(1); // Seleccionamos el pin ADC1
        uint16_t adc_salida = adc_read();
        float voltaje_real = adc_a_salida(adc_salida);

        // --- 3. Alarma y feedback visual ---
        char lcd_str[16];
        bool alarma = false;

        if (voltaje_real > VOLTAJE_SALIDA_MAX || voltaje_real < VOLTAJE_SALIDA_MIN) {
            alarma = true;
            gpio_put(BUZZER_PIN, 1); // Activamos el buzzer
            sprintf(lcd_str, "ALERTA: %.2f V", voltaje_real);
        } else {
            gpio_put(BUZZER_PIN, 0); // Apagamos el buzzer
            sprintf(lcd_str, "Salida: %.2f V", voltaje_real);
        }

        // --- 4. Mostrar en LCD y Monitor Serie ---
        lcd_set_cursor(1, 0);
        lcd_string(lcd_str);
        
        printf("Potenciometro: %d | Duty Cycle: %d | Voltaje Salida: %.2f V\n", 
            adc_pot, duty_cycle, voltaje_real);

        sleep_ms(500); // Pausa de 500ms
    }

    return 0;
}