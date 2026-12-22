#ifndef __LCD2004_H
#define __LCD2004_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32c0xx_hal.h"
#include <stdint.h>

#define LCD2004_COLS 20U
#define LCD2004_ROWS 4U

/**
 * @brief Initializes the HD44780 20x4 LCD via PCF8574 I2C backpack.
 * @param hi2c Pointer to initialized I2C handle.
 * @return HAL_OK if initialization succeeded.
 */
HAL_StatusTypeDef LCD2004_Init(I2C_HandleTypeDef *hi2c);

/**
 * @brief Clears the LCD screen and returns cursor to (0, 0).
 */
void LCD2004_Clear(void);

/**
 * @brief Moves the cursor to the specified row (0..3) and column (0..19).
 */
void LCD2004_SetCursor(uint8_t row, uint8_t col);

/**
 * @brief Writes a null-terminated ASCII string at the current cursor position.
 */
void LCD2004_Print(const char *str);

/**
 * @brief Writes a string to the given row (0..3), padded with spaces to 20 chars.
 */
void LCD2004_PrintLine(uint8_t row, const char *str);

/**
 * @brief Displays an error message on the LCD.
 */
void LCD2004_PrintError(const char *str);

#ifdef __cplusplus
}
#endif

#endif /* __LCD2004_H */
