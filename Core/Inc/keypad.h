#ifndef __KEYPAD_H
#define __KEYPAD_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32c0xx_hal.h"

/**
 * @brief Initializes the 4x8 paired keypad matrix driver state.
 */
void Keypad_Init(void);

/**
 * @brief Scans the 4x8 keypad matrix with debouncing.
 * @return Label of newly pressed key on rising press edge, or NULL if none.
 */
const char *Keypad_Poll(void);

#ifdef __cplusplus
}
#endif

#endif /* __KEYPAD_H */
