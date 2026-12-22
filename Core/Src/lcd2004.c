#include "lcd2004.h"
#include <stdio.h>

#define LCD_ADDR_PRIMARY    (0x27U << 1)
#define LCD_ADDR_SECONDARY  (0x3FU << 1)
#define LCD_I2C_TIMEOUT_MS  50U

/* PCF8574 pin mapping to HD44780 */
#define LCD_PIN_RS          (1U << 0)
#define LCD_PIN_RW          (1U << 1)
#define LCD_PIN_EN          (1U << 2)
#define LCD_PIN_BL          (1U << 3)

static I2C_HandleTypeDef *s_hi2c = NULL;
static uint16_t s_addr = LCD_ADDR_PRIMARY;
static uint8_t s_ready = 0U;

static HAL_StatusTypeDef lcd_write_i2c(uint8_t data)
{
  return HAL_I2C_Master_Transmit(s_hi2c, s_addr, &data, 1U, LCD_I2C_TIMEOUT_MS);
}

static HAL_StatusTypeDef lcd_write_nibble(uint8_t nibble, uint8_t rs_mask)
{
  if (s_hi2c == NULL)
  {
    return HAL_ERROR;
  }

  uint8_t base = (uint8_t)((nibble & 0xF0U) | rs_mask | LCD_PIN_BL);

  if (lcd_write_i2c(base) != HAL_OK)
  {
    return HAL_ERROR;
  }
  if (lcd_write_i2c((uint8_t)(base | LCD_PIN_EN)) != HAL_OK)
  {
    return HAL_ERROR;
  }
  return lcd_write_i2c(base);
}

static HAL_StatusTypeDef lcd_send_byte(uint8_t value, uint8_t rs_mask)
{
  if (lcd_write_nibble(value & 0xF0U, rs_mask) != HAL_OK)
  {
    return HAL_ERROR;
  }
  return lcd_write_nibble((uint8_t)(value << 4), rs_mask);
}

static void lcd_send_cmd(uint8_t cmd)
{
  if (!s_ready)
  {
    return;
  }
  if (lcd_send_byte(cmd, 0U) == HAL_OK)
  {
    if (cmd == 0x01U || cmd == 0x02U)
    {
      HAL_Delay(2U);
    }
  }
}

HAL_StatusTypeDef LCD2004_Init(I2C_HandleTypeDef *hi2c)
{
  s_ready = 0U;
  if (hi2c == NULL)
  {
    return HAL_ERROR;
  }

  s_hi2c = hi2c;

  if (HAL_I2C_IsDeviceReady(s_hi2c, LCD_ADDR_PRIMARY, 3U, LCD_I2C_TIMEOUT_MS) == HAL_OK)
  {
    s_addr = LCD_ADDR_PRIMARY;
  }
  else if (HAL_I2C_IsDeviceReady(s_hi2c, LCD_ADDR_SECONDARY, 3U, LCD_I2C_TIMEOUT_MS) == HAL_OK)
  {
    s_addr = LCD_ADDR_SECONDARY;
  }
  else
  {
    s_addr = LCD_ADDR_PRIMARY;
    return HAL_ERROR;
  }

  s_ready = 1U;

  /* HD44780 4-bit initialization sequence */
  HAL_Delay(50U);
  (void)lcd_write_nibble(0x30U, 0U);
  HAL_Delay(5U);
  (void)lcd_write_nibble(0x30U, 0U);
  HAL_Delay(1U);
  (void)lcd_write_nibble(0x30U, 0U);
  HAL_Delay(1U);
  (void)lcd_write_nibble(0x20U, 0U);
  HAL_Delay(1U);

  lcd_send_cmd(0x28U); /* 4-bit mode, 2+ lines, 5x8 font */
  lcd_send_cmd(0x0CU); /* Display ON, cursor OFF, blink OFF */
  lcd_send_cmd(0x06U); /* Entry mode: increment cursor */
  LCD2004_Clear();

  return HAL_OK;
}

void LCD2004_Clear(void)
{
  lcd_send_cmd(0x01U);
}

void LCD2004_SetCursor(uint8_t row, uint8_t col)
{
  static const uint8_t row_offsets[LCD2004_ROWS] = { 0x00U, 0x40U, 0x14U, 0x54U };

  if (!s_ready)
  {
    return;
  }

  if (row >= LCD2004_ROWS)
  {
    row = LCD2004_ROWS - 1U;
  }
  if (col >= LCD2004_COLS)
  {
    col = LCD2004_COLS - 1U;
  }

  lcd_send_cmd((uint8_t)(0x80U | (row_offsets[row] + col)));
}

void LCD2004_Print(const char *str)
{
  if (!s_ready || str == NULL)
  {
    return;
  }

  while (*str != '\0')
  {
    if (lcd_send_byte((uint8_t)*str, LCD_PIN_RS) != HAL_OK)
    {
      break;
    }
    str++;
  }
}

void LCD2004_PrintLine(uint8_t row, const char *str)
{
  char buf[LCD2004_COLS + 1U];
  uint8_t i = 0U;

  if (!s_ready)
  {
    return;
  }

  if (str != NULL)
  {
    while (i < LCD2004_COLS && str[i] != '\0')
    {
      buf[i] = str[i];
      i++;
    }
  }
  while (i < LCD2004_COLS)
  {
    buf[i] = ' ';
    i++;
  }
  buf[LCD2004_COLS] = '\0';

  LCD2004_SetCursor(row, 0U);
  LCD2004_Print(buf);
}

void LCD2004_PrintError(const char *str)
{
  char text[LCD2004_COLS+1];
  
  if (str != NULL) {
    snprintf(text, sizeof text, "ERROR: %s", str);
  } else {
    snprintf(text, sizeof text, "ERROR");
  }

  LCD2004_PrintLine(3, text);
}