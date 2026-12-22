#ifndef __CALC_H
#define __CALC_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stddef.h>
#include <stdint.h>

#define CALC_EXPR_MAX_LEN 60U

typedef enum
{
  CALC_OK = 0,
  CALC_ERR_EMPTY,
  CALC_ERR_SYNTAX,
  CALC_ERR_DIV_ZERO,
  CALC_ERR_DOMAIN,
  CALC_ERR_OVERFLOW,
  CALC_ERR_FULL
} Calc_Status;

typedef struct
{
  char expr[CALC_EXPR_MAX_LEN + 1U];
  float last_result;
  float memory;
  uint8_t has_result;
  uint8_t just_evaluated;
  uint8_t has_error;
  char status_line[21];
} Calc_State;

/**
 * @brief Resets calculator expression, result, and memory state.
 */
void Calc_Init(Calc_State *calc);

/**
 * @brief Processes a key press string from Keypad_Poll().
 */
void Calc_HandleKey(Calc_State *calc, const char *key);

/**
 * @brief Formats a float cleanly into buf (no printf float dependency).
 */
void Calc_FormatFloat(float value, char *buf, size_t buf_size);

#ifdef __cplusplus
}
#endif

#endif /* __CALC_H */
