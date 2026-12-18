#include "keypad.h"
#include <stdint.h>

#define KEYPAD_ROWS        4U
#define KEYPAD_COLS        8U
#define KEYPAD_NONE        0xFFU
#define KEYPAD_DEBOUNCE_MS 25U

typedef struct
{
  GPIO_TypeDef *port;
  uint16_t pin;
} Keypad_Pin;

static const Keypad_Pin s_row_pins[KEYPAD_ROWS] = {
  { GPIOA, GPIO_PIN_0 },
  { GPIOA, GPIO_PIN_1 },
  { GPIOA, GPIO_PIN_4 },
  { GPIOA, GPIO_PIN_6 }
};

static const Keypad_Pin s_col_pins[KEYPAD_COLS] = {
  { GPIOB, GPIO_PIN_0 }, /* keypad1 C1 */
  { GPIOB, GPIO_PIN_1 }, /* keypad1 C2 */
  { GPIOB, GPIO_PIN_2 }, /* keypad1 C3 */
  { GPIOB, GPIO_PIN_3 }, /* keypad1 C4 */
  { GPIOB, GPIO_PIN_4 }, /* keypad2 C1 */
  { GPIOB, GPIO_PIN_5 }, /* keypad2 C2 */
  { GPIOB, GPIO_PIN_6 }, /* keypad2 C3 */
  { GPIOB, GPIO_PIN_7 }  /* keypad2 C4 */
};

static const char *const s_keymap[KEYPAD_ROWS][KEYPAD_COLS] = {
  { "sin", "cos", "tan", "sqrt", "7", "8", "9", "/" },
  { "(",   ")",   "^",   "%",    "4", "5", "6", "*" },
  { "ln",  "log", "pi",  "e",    "1", "2", "3", "-" },
  { "AC",  "DEL", "+/-", "M+",   "0", ".", "=", "+" }
};

static uint8_t s_last_raw_id = KEYPAD_NONE;
static uint8_t s_stable_id = KEYPAD_NONE;
static uint32_t s_last_change_tick = 0U;

static void keypad_all_rows_high(void)
{
  for (uint8_t r = 0U; r < KEYPAD_ROWS; r++)
  {
    HAL_GPIO_WritePin(s_row_pins[r].port, s_row_pins[r].pin, GPIO_PIN_SET);
  }
}

static uint8_t keypad_scan_raw(void)
{
  uint8_t detected = KEYPAD_NONE;

  for (uint8_t r = 0U; r < KEYPAD_ROWS; r++)
  {
    HAL_GPIO_WritePin(s_row_pins[r].port, s_row_pins[r].pin, GPIO_PIN_RESET);

    /* Short settle time for pull-up/capacitance */
    for (volatile uint32_t d = 0U; d < 64U; d++)
    {
    }

    for (uint8_t c = 0U; c < KEYPAD_COLS; c++)
    {
      if (HAL_GPIO_ReadPin(s_col_pins[c].port, s_col_pins[c].pin) == GPIO_PIN_RESET)
      {
        detected = (uint8_t)(r * KEYPAD_COLS + c);
        break;
      }
    }

    HAL_GPIO_WritePin(s_row_pins[r].port, s_row_pins[r].pin, GPIO_PIN_SET);

    if (detected != KEYPAD_NONE)
    {
      break;
    }
  }

  return detected;
}

void Keypad_Init(void)
{
  keypad_all_rows_high();
  s_last_raw_id = KEYPAD_NONE;
  s_stable_id = KEYPAD_NONE;
  s_last_change_tick = HAL_GetTick();
}

const char *Keypad_Poll(void)
{
  uint32_t now = HAL_GetTick();
  uint8_t raw_id = keypad_scan_raw();

  if (raw_id != s_last_raw_id)
  {
    s_last_raw_id = raw_id;
    s_last_change_tick = now;
    return NULL;
  }

  if ((now - s_last_change_tick) < KEYPAD_DEBOUNCE_MS)
  {
    return NULL;
  }

  if (raw_id != s_stable_id)
  {
    s_stable_id = raw_id;
    if (s_stable_id != KEYPAD_NONE)
    {
      uint8_t r = s_stable_id / KEYPAD_COLS;
      uint8_t c = s_stable_id % KEYPAD_COLS;
      return s_keymap[r][c];
    }
  }

  return NULL;
}
