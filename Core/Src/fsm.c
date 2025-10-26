#include "fsm.h"
#include "main.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

//buffer e contatori filtro a media mobile
#define MOVING_AVG_SIZE 150
static uint16_t avg_buffer[MOVING_AVG_SIZE] = {0};
static uint32_t avg_sum = 0;
static uint16_t avg_index = 0;

static _Bool listening_first_entry = 1;
static uint32_t last_action_time = 0;
static GPIO_PinState prev_button_state = GPIO_PIN_SET;

// stato fsm
static FSM_State_t currentState = STATE_INIT;
// stato filtro
static volatile FilterMode_t currentFilter = FILTER_RAW;

extern char rx_buffer[];
extern _Bool command_ready;
extern UART_HandleTypeDef huart2;

extern volatile _Bool hall_digital_state;
extern volatile uint16_t adc_dma_buffer[];
extern uint16_t hall_analog_value;

//funzione reset filtro media mobile
void reset_moving_average() {
    memset(avg_buffer, 0, sizeof(avg_buffer));
    avg_sum = 0;
    avg_index = 0;
}

void CLI_Process(void)
{
  if (command_ready)
  {
    if (strcmp(rx_buffer, "raw") == 0)
    {
      currentFilter = FILTER_RAW;
      HAL_UART_Transmit(&huart2, (uint8_t*)"-> Filtro RAW attivato\r\n", 24, 100);
    }
    else if (strcmp(rx_buffer, "moving average") == 0)
    {
      currentFilter = FILTER_MOVING_AVERAGE;
      reset_moving_average();
      HAL_UART_Transmit(&huart2, (uint8_t*)"-> Filtro MEDIA MOBILE attivato\r\n", 32, 100);
    }
    else if (strcmp(rx_buffer, "random noise") == 0)
    {
      currentFilter = FILTER_RANDOM_NOISE;
      HAL_UART_Transmit(&huart2, (uint8_t*)"-> Aggiungo RUMORE casuale\r\n", 28, 100);
    }
    else
    {
      HAL_UART_Transmit(&huart2, (uint8_t*)"-> Comando non valido\r\n", 22, 100);
    }

    command_ready = 0;
    memset(rx_buffer, 0, RX_BUFFER_SIZE);
  }
}

void FSM_Run(void) {
    
    char buffer[100];
    _Bool software_digital_state = 0;

    uint32_t current_time = HAL_GetTick(); // ora attuale in ms
    _Bool button_pressed_event = 0;        //flag pulsante premuto

    // stato pulsante
    GPIO_PinState current_button_state = HAL_GPIO_ReadPin(B1_GPIO_Port, B1_Pin);

    // check evento:
    // pulsante premuto = reset
    if (current_button_state == GPIO_PIN_RESET && prev_button_state == GPIO_PIN_SET) {
        button_pressed_event = 1;
        HAL_Delay(50); // delay per debounce
    }
    //salva stato per prossimo ciclo
    prev_button_state = current_button_state;

    switch (currentState) {
        case STATE_INIT:
            srand(HAL_GetTick());
            currentState = STATE_WAIT_REQUEST;
            break;

        case STATE_WAIT_REQUEST:
            HAL_GPIO_WritePin(LD4_GPIO_Port, LD4_Pin, GPIO_PIN_RESET); //LED spento
            CLI_Process();

            if (button_pressed_event) {
                currentState = STATE_LISTENING;
                last_action_time = current_time; //timer reset per nuovo stato
            }
            break;

        case STATE_LISTENING:
            if (listening_first_entry) {
                HAL_UART_Transmit(&huart2, (uint8_t*)"Entro in Listening: Avvio ADC...\r\n", 32, 100);
                HAL_ADC_Start_DMA(&hadc1, (uint32_t*)adc_dma_buffer, ADC_BUFFER_SIZE);
                listening_first_entry = 0;
            }
          
            HAL_GPIO_WritePin(LD4_GPIO_Port, LD4_Pin, GPIO_PIN_SET); //LED acceso
          
            // Logica di invio dati NON BLOCCANTE
            if (current_time - last_action_time >= 50) {
            
                // CALCOLO VALORE GREZZO ADC
                uint32_t adc_sum = 0;
                for (int i = 0; i < ADC_BUFFER_SIZE; i++) {
                    adc_sum += adc_dma_buffer[i];
                }
                // hall_analog_value contiene il valore GREZZO istantaneo
                hall_analog_value = adc_sum / ADC_BUFFER_SIZE;
                // ---------------------------------------------
              
                // CALCOLO STATO DIGITALE SOFTWARE
                if (hall_analog_value > 3000 || hall_analog_value < 1000) {
                    software_digital_state = 1;
                } else {
                    software_digital_state = 0;
                }
                // ----------------------------------------------------
              
                // check filtro scelto
                volatile FilterMode_t filter_to_use = currentFilter;
              
                // --- DEBUG ---
                sprintf(buffer, "DEBUG: Filtro Letto = %d\r\n", filter_to_use);
                HAL_UART_Transmit(&huart2, (uint8_t*)buffer, strlen(buffer), 100);
                // -----------------------------------
              
                uint16_t final_analog_value = 0; // Valore da inviare dopo il filtro
                const char* filter_name = "";
              
                //APPLICA IL FILTRO SELEZIONATO
                switch (filter_to_use) {
                    case FILTER_RAW:
                        final_analog_value = hall_analog_value; // Usa il valore grezzo
                        filter_name = "RAW";
                        break;
                
                    case FILTER_MOVING_AVERAGE:
                        // Logica del filtro media mobile
                        avg_sum -= avg_buffer[avg_index];
                        avg_buffer[avg_index] = hall_analog_value;
                        avg_sum += hall_analog_value;
                        final_analog_value = avg_sum / MOVING_AVG_SIZE;
                        avg_index = (avg_index + 1) % MOVING_AVG_SIZE;
                        filter_name = "AVG";
                        break;
                
                    case FILTER_RANDOM_NOISE:
                        // Logica del rumore
                        int16_t noise = (rand() % 201) - 100;
                        if ((int32_t)hall_analog_value + noise > 4095) { final_analog_value = 4095; }
                        else if ((int32_t)hall_analog_value + noise < 0) { final_analog_value = 0; }
                        else { final_analog_value = hall_analog_value + noise; }
                        filter_name = "NOISE";
                        break;
                }
                // ------------------------------------------------
              
                // Invia i dati (ora con il valore analogico calcolato)
                sprintf(buffer, "[%s] %d,%d\r\n", filter_name, final_analog_value, software_digital_state);
                HAL_UART_Transmit(&huart2, (uint8_t*)buffer, strlen(buffer), 100);
              
                last_action_time = current_time; // Resetta il timer dell'invio
            }
          
            // evento transizione stato
            if (button_pressed_event) {
                HAL_UART_Transmit(&huart2, (uint8_t*)"Esco da Listening: Fermo ADC...\r\n", 32, 100);
                HAL_ADC_Stop_DMA(&hadc1);
                listening_first_entry = 1;
                currentState = STATE_PAUSE;
                last_action_time = current_time; // Resetta il timer per il nuovo stato
            }
            break;


        case STATE_PAUSE:
            CLI_Process();

            // 2000ms lampeggio led
            if (current_time - last_action_time >= 2000) {
                HAL_GPIO_TogglePin(LD4_GPIO_Port, LD4_Pin);
                last_action_time = current_time; // Resetta il timer
            }

            // evento per transizione stato
            if (button_pressed_event) {
                currentState = STATE_LISTENING;
                last_action_time = current_time; // Resetta il timer
            }
            break;
    }
}