#ifndef FSM_H_
#define FSM_H_

// In fsm.h

// Definiamo i possibili filtri
typedef enum {
    FILTER_RAW,
    FILTER_MOVING_AVERAGE,
    FILTER_RANDOM_NOISE
} FilterMode_t;

// 1. Definiamo tutti gli stati possibili del nostro programma
typedef enum {
    STATE_INIT,
    STATE_WAIT_REQUEST,
    STATE_LISTENING,
    STATE_PAUSE,
    STATE_WARNING,
    STATE_ERROR
} FSM_State_t;

// 2. Dichiariamo la funzione principale che farà funzionare la FSM
void FSM_Run(void);

#endif /* FSM_H_ */