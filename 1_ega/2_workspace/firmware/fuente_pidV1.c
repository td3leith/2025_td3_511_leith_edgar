/*version del 31/3 */
/*version del 25/3 */
/*version del 25/3 - Mejorada con PID modular y corrección del error de compilación*/
/*version del 25/3 - Mejorada con PID modular y corrección del error de compilación*/
#include <stdio.h>
#include <math.h> 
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
#define POT_PIN 26      // ADC0 (Potenciometro de referencia)
#define SALIDA_PIN 27   // ADC1 (Medicion de salida)

// PWM
#define PWM_PIN 15      // GPIO para la salida PWM al driver del mosfet
#define PWM_FREQ 50000 // Frecuencia del PWM (100kHz)

// ALARMA
#define BUZZER_PIN 14   // GPIO para el buzzer

// BOTONES (Reservados para un futuro)
#define B1_PIN 10
#define B2_PIN 11
#define B3_PIN 12
#define B4_PIN 13

// --- Conversiones y limites ---
#define ADC_MAX 4095.0f
#define VOLTAJE_MAX_ADC 3.3f
#define VOLTAJE_SALIDA_MAX 24.0f
#define VOLTAJE_SALIDA_MIN 12.0f
#define DIVISOR_FACTOR 0.1282f

// --- Coeficientes de Control PID (deben ser ajustados experimentalmente) ---
#define KP 34.0f         // Coeficiente Proporcional
#define KI 7.6f          // Coeficiente Integral
#define KD 0.6f         // Coeficiente Derivativo
#define UMBRAL_ERROR 3.5f   // Umbral de error para cambiar entre PD y PI (0.5V)

// --- ESTRUCTURA Y LÓGICA DEL PID MODULAR ---

// Estructura para almacenar los parámetros y el estado del PID
typedef struct {
    float Kp, Ki, Kd;
    float integral;
    float previous_error;
    float dt;
} PIDController;

// Inicializa el controlador PID
void PID_Init(PIDController* pid, float Kp, float Ki, float Kd, float dt) {
    pid->Kp = Kp;
    pid->Ki = Ki;
    pid->Kd = Kd;
    pid->integral = 0.0f;
    pid->previous_error = 0.0f;
    pid->dt = dt;
}

// La función principal de cálculo del PID (con lógica PD/PI integrada)
float PID_Compute(PIDController* pid, float setpoint, float process_variable, uint16_t pwm_wrap) {
    // 1. Calcula el error
    float error = setpoint - process_variable;
    
    // Si el error es negativo, no hay acción de control para bajar el voltaje
    if (error < 0) {
        pid->integral = 0;
        pid->previous_error = 0;
        return 0; // PWM en 0
    }

    // 2. Lógica de control PD/PI (Control por estados)
    float proportional_term = pid->Kp * error;
    float integral_term = 0.0f;
    float derivative_term = 0.0f;
    float output_unclipped = 0.0f;
    
    if (fabs(error) > UMBRAL_ERROR) {
        // Transitorio: Usar solo control PD
        derivative_term = pid->Kd * ((error - pid->previous_error) / pid->dt);
        output_unclipped = proportional_term + derivative_term;
        pid->integral = 0.0f; // Resetear la integral para anti-windup
    } else {
        // Regimen permanente: Usar control PI para eliminar error estacionario
        pid->integral += error * pid->dt;
        integral_term = pid->Ki * pid->integral;
        output_unclipped = proportional_term + integral_term;
    }
    
    // 3. Implementación de Anti-Windup
    // Si la salida excede el rango, no seguir acumulando el error integral
    float temp_output = proportional_term + integral_term;
    if (temp_output > pwm_wrap || temp_output < 0) {
        pid->integral -= error * pid->dt;
    }
    
    // 4. Actualizar el error para la próxima iteración
    pid->previous_error = error;
    
    // 5. Limitar la salida del controlador al rango del PWM
    if (output_unclipped > pwm_wrap) {
        return (float)pwm_wrap;
    } else if (output_unclipped < 0) {
        return 0.0f;
    }

    return output_unclipped;
}

// --- Funciones auxiliares ---
float adc_a_voltaje_placa(uint16_t adc_raw) {
    return (float)adc_raw / ADC_MAX * VOLTAJE_MAX_ADC;
}

float pot_a_voltaje_referencia(uint16_t adc_pot) {
    float v_pot = adc_a_voltaje_placa(adc_pot);
    // Mapeo lineal: y = mx + b
    // m = (24.0 - 12.0) / (3.3 - 0.3) = 12.0 / 3.0 = 4.0
    // b = 12.0 - 4.0 * 0.3 = 10.8
    float v_referencia = 4.0f * v_pot + 10.8f;

    if (v_referencia < VOLTAJE_SALIDA_MIN) {
        return VOLTAJE_SALIDA_MIN;
    }
    if (v_referencia > VOLTAJE_SALIDA_MAX) {
        return VOLTAJE_SALIDA_MAX;
    }
    return v_referencia;
}

float adc_a_voltaje_salida(uint16_t adc_raw) {
    float v_adc = adc_a_voltaje_placa(adc_raw);
    if (DIVISOR_FACTOR == 0) return 0.0f;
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
    printf("Iniciando monitor de fuente switching v1 con PID...\n");

    // --- Inicializacion de Perifericos ---
    i2c_init(I2C_PORT, 100 * 1000);
    gpio_set_function(I2C_SDA_PIN, GPIO_FUNC_I2C);
    gpio_set_function(I2C_SCL_PIN, GPIO_FUNC_I2C);
    gpio_pull_up(I2C_SDA_PIN);
    gpio_pull_up(I2C_SCL_PIN);
    lcd_init(I2C_PORT, LCD_ADDR);

    adc_init();
    adc_gpio_init(POT_PIN);
    adc_gpio_init(SALIDA_PIN);

    gpio_set_function(PWM_PIN, GPIO_FUNC_PWM);
    uint slice_num = pwm_gpio_to_slice_num(PWM_PIN);
    uint16_t wrap = 125000000 / PWM_FREQ - 1;
    pwm_set_wrap(slice_num, wrap);
    pwm_set_enabled(slice_num, true);

    gpio_init(BUZZER_PIN);
    gpio_set_dir(BUZZER_PIN, GPIO_OUT);
    init_gpio_buttons();

    lcd_clear();
    lcd_set_cursor(0, 0);
    lcd_string("Fuente SW: OK");

    // --- Instancia y inicializacion del controlador PID ---
    PIDController voltage_pid;
    // La variable dt debe ser declarada en este ámbito
    float dt = 0.05f; 
    PID_Init(&voltage_pid, KP, KI, KD, dt);

    // --- Bucle principal del sistema de control ---
    while (true) {
        // 1. Lectura de las entradas del sistema
        adc_select_input(0);
        uint16_t adc_pot = adc_read();
        float v_referencia = pot_a_voltaje_referencia(adc_pot);

        adc_select_input(1);
        uint16_t adc_salida = adc_read();
        float v_salida = adc_a_voltaje_salida(adc_salida);
        
        // 2. Calculo de la salida de control con la nueva funcion
        float duty_cycle_float = PID_Compute(&voltage_pid, v_referencia, v_salida, wrap);

        // 3. Ajustamos el duty cycle del PWM
        uint16_t duty_cycle = (uint16_t)duty_cycle_float;
        pwm_set_chan_level(slice_num, pwm_gpio_to_channel(PWM_PIN), duty_cycle);

        // 4. Logica de alarma y feedback visual
        char lcd_str[16];

        if (v_salida > VOLTAJE_SALIDA_MAX || v_salida < VOLTAJE_SALIDA_MIN) {
            gpio_put(BUZZER_PIN, 1);
            sprintf(lcd_str, "ALERTA: %.2f V", v_salida);
        } else {
            gpio_put(BUZZER_PIN, 0);
            sprintf(lcd_str, "Salida: %.2f V", v_salida);
        }

        lcd_set_cursor(1, 0);
        lcd_string(lcd_str);

        printf("Ref: %.2f V | Salida: %.2f V | Error: %.2f V | Duty: %d\n",
            v_referencia, v_salida, v_referencia - v_salida, duty_cycle);

        // Pausa entre mediciones del controlador
        sleep_ms((uint32_t)(voltage_pid.dt * 1000));
    }

    return 0;
}