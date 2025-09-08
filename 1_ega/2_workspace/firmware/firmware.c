//programa 1 sep, pid con tareas etc
// v4 pero con errores y oscilacion

#include <stdio.h>
#include <math.h> 
#include <string.h>
#include "pico/stdlib.h"
#include "hardware/i2c.h"
#include "hardware/gpio.h"
#include "hardware/adc.h"
#include "hardware/pwm.h"
#include "lcd.h"
#include "hardware/flash.h"
#include "hardware/sync.h"

// FreeRTOS includes
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"

// --- Configuracion de Hardware ---
#define I2C_PORT i2c0
#define I2C_SDA_PIN 4 //GP4 es la pata 6
#define I2C_SCL_PIN 5 //GP5 es la pata 7
#define LCD_ADDR 0x27 //Direccion del LCD

#define POT_PIN 26     //GP26 es la pata 31, ADC0, es la referecia para la salida que quiero 
#define SALIDA_PIN 27  //GP27 es la pata 32, ADC1, mido la salida mediante el divisor resistivo 

#define PWM_PIN 15     //GP15,es pata 20 es la salida PWM 
#define PWM_FREQ 50000 // Frecuencia del PWM, 50khz

#define BUZZER_PIN 14  //GP14, es pata 19 

#define B1_PIN 10      //GP10, es pata 14 
#define B2_PIN 11      //GP11, es pata 15
#define B3_PIN 12      //GP12, es pata 16
#define B4_PIN 13      //GP13, es pata 17

// --- Conversiones y limites ---
#define ADC_MAX 4095.0f
#define VOLTAJE_MAX_ADC 3.3f
#define VOLTAJE_SALIDA_MAX 24.0f
#define VOLTAJE_SALIDA_MIN 12.0f
#define DIVISOR_FACTOR 0.1282f

// --- Coeficientes de Control PID ---
//Todos obtenidos de manera manual
#define KP 36.0f         
#define KI 7.6f          
#define KD 0.6f         
#define UMBRAL_ERROR 3.5f   //es el liimite de error en volts que define is PI o PD

// --- ESTRUCTURAS Y LÓGICA DEL PID ---
typedef struct {
    float Kp, Ki, Kd;
    float integral;
    float previous_error;
    float dt;
} PIDController;

typedef struct {
    float v_referencia;
    float v_salida;
    float error;
    uint16_t duty_cycle;
} SystemData;

// Handlers de FreeRTOS
SemaphoreHandle_t xMutexData; //Semaforo Mutex, para la tarea de registros de valores
QueueHandle_t xQueueData;     // 

// Variables globales protegidas
PIDController voltage_pid;

// --- Funciones auxiliares ---
float adc_a_voltaje_placa(uint16_t adc_raw) {
    return (float)adc_raw / ADC_MAX * VOLTAJE_MAX_ADC;
}
float pot_a_voltaje_referencia(uint16_t adc_pot) {
    float v_pot = adc_a_voltaje_placa(adc_pot);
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
void PID_Init(PIDController* pid, float Kp, float Ki, float Kd, float dt) {
    pid->Kp = Kp;
    pid->Ki = Ki;
    pid->Kd = Kd;
    pid->integral = 0.0f;
    pid->previous_error = 0.0f;
    pid->dt = dt;
}
float PID_Compute(PIDController* pid, float setpoint, float process_variable, uint16_t pwm_wrap) {
    float error = setpoint - process_variable;
    if (error < 0) {
        pid->integral = 0;
        pid->previous_error = 0;
        return 0; 
    }
    float proportional_term = pid->Kp * error;
    float integral_term = 0.0f;
    float derivative_term = 0.0f;
    float output_unclipped = 0.0f;
    if (fabs(error) > UMBRAL_ERROR) {
        derivative_term = pid->Kd * ((error - pid->previous_error) / pid->dt);
        output_unclipped = proportional_term + derivative_term;
        pid->integral = 0.0f; 
    } else {
        pid->integral += error * pid->dt;
        integral_term = pid->Ki * pid->integral;
        output_unclipped = proportional_term + integral_term;
    }
    float temp_output = proportional_term + integral_term;
    if (temp_output > pwm_wrap || temp_output < 0) {
        pid->integral -= error * pid->dt;
    }
    pid->previous_error = error;
    if (output_unclipped > pwm_wrap) {
        return (float)pwm_wrap;
    } else if (output_unclipped < 0) {
        return 0.0f;
    }
    return output_unclipped;
}

// --- TAREAS DE FREERTOS ---
void Task_Inicializar_Perifericos(void *pvParameters) {
    i2c_init(I2C_PORT, 100 * 1000);
    gpio_set_function(I2C_SDA_PIN, GPIO_FUNC_I2C);
    gpio_set_function(I2C_SCL_PIN, GPIO_FUNC_I2C);
    gpio_pull_up(I2C_SDA_PIN);
    gpio_pull_up(I2C_SCL_PIN);
    lcd_init(I2C_PORT, LCD_ADDR);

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
    lcd_string(" TD3: LEITH E ");

    vTaskDelete(NULL);
}

void Task_Control_PID(void *pvParameters) {
    const TickType_t xDelay = pdMS_TO_TICKS(50); 
    uint slice_num = pwm_gpio_to_slice_num(PWM_PIN);
    uint16_t wrap = 125000000 / PWM_FREQ - 1;
    
    voltage_pid.dt = (float)xDelay / 1000.0f;

    while (true) {
        adc_select_input(0);
        uint16_t adc_pot = adc_read();
        float v_referencia = pot_a_voltaje_referencia(adc_pot);

        adc_select_input(1);
        uint16_t adc_salida_raw = adc_read();
        float v_salida = adc_a_voltaje_salida(adc_salida_raw);

        float duty_cycle_float = PID_Compute(&voltage_pid, v_referencia, v_salida, wrap);

        uint16_t duty_cycle = (uint16_t)duty_cycle_float;
        pwm_set_chan_level(slice_num, pwm_gpio_to_channel(PWM_PIN), duty_cycle);

        SystemData data_to_send;
        data_to_send.v_referencia = v_referencia;
        data_to_send.v_salida = v_salida;
        data_to_send.error = v_referencia - v_salida;
        data_to_send.duty_cycle = duty_cycle;

        xQueueSend(xQueueData, &data_to_send, 0);
        
        vTaskDelay(xDelay);
    }
}

void Task_Display_LCD(void *pvParameters) {
    SystemData received_data;
    const TickType_t xDelay = pdMS_TO_TICKS(500); 
    char lcd_str[16];

    while (true) {
        if (xQueueReceive(xQueueData, &received_data, portMAX_DELAY) == pdPASS) {
            if (received_data.v_salida > VOLTAJE_SALIDA_MAX || received_data.v_salida < VOLTAJE_SALIDA_MIN) {
                gpio_put(BUZZER_PIN, 1);
                sprintf(lcd_str, "ALERTA: %.2f V", received_data.v_salida);
            } else {
                gpio_put(BUZZER_PIN, 0);
                sprintf(lcd_str, "Salida: %.2f V", received_data.v_salida);
            }
            lcd_set_cursor(1, 0);
            lcd_string(lcd_str);

            printf("Ref: %.2f V | Salida: %.2f V | Error: %.2f V | Duty: %d\n",
                received_data.v_referencia, received_data.v_salida, received_data.error, received_data.duty_cycle);
            fflush(stdout);
        }
        vTaskDelay(xDelay);
    }
}

int main() {
    stdio_init_all();
    sleep_ms(2000); 
    printf("Fuente SW\n");
    fflush(stdout);

    adc_init();
    adc_gpio_init(POT_PIN);
    adc_gpio_init(SALIDA_PIN);

    PID_Init(&voltage_pid, KP, KI, KD, 0.05f); 

    xMutexData = xSemaphoreCreateMutex();
    xQueueData = xQueueCreate(1, sizeof(SystemData));

    if (xMutexData != NULL && xQueueData != NULL) {
        xTaskCreate(Task_Inicializar_Perifericos, "InitPeripherals", 2048, NULL, 1, NULL); 
        xTaskCreate(Task_Control_PID, "ControlPID", 1024, NULL, 2, NULL); // Prioridad más alta para la tarea PID
        xTaskCreate(Task_Display_LCD, "DisplayLCD", 1024, NULL, 0, NULL);

        vTaskStartScheduler();
    } else {
        printf("Error\n");
        fflush(stdout);
    }

    while (1) {}
    
    return 0;
}