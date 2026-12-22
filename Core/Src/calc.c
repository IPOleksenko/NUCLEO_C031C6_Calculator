#include "calc.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static uint8_t is_digit_ch(char c)
{
  return (c >= '0' && c <= '9') ? 1U : 0U;
}

static uint8_t is_alpha_ch(char c)
{
  return ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) ? 1U : 0U;
}

#define CALC_PI       3.14159265f
#define CALC_HALF_PI  1.57079633f
#define CALC_TWO_PI   6.28318531f
#define CALC_E        2.71828183f
#define CALC_LN2      0.69314718f
#define CALC_LN10     2.30258509f

typedef struct
{
  const char *p;
  Calc_Status err;
} Parser;

static float parse_expr(Parser *ps);
static float parse_term(Parser *ps);
static float parse_unary(Parser *ps);
static float parse_power(Parser *ps);
static float parse_primary(Parser *ps);

static float calc_fabsf(float x)
{
  return (x < 0.0f) ? -x : x;
}

static float calc_sqrtf(float x)
{
  if (x <= 0.0f)
  {
    return 0.0f;
  }
  float g = (x >= 1.0f) ? x : 1.0f;
  for (uint8_t i = 0U; i < 20U; i++)
  {
    float next = 0.5f * (g + x / g);
    if (calc_fabsf(next - g) <= 1e-7f * g)
    {
      g = next;
      break;
    }
    g = next;
  }
  return g;
}

static float calc_sinf(float x)
{
  /* Reduce to [-pi, pi] */
  int32_t k = (int32_t)(x / CALC_TWO_PI);
  x -= (float)k * CALC_TWO_PI;
  if (x > CALC_PI)
  {
    x -= CALC_TWO_PI;
  }
  else if (x < -CALC_PI)
  {
    x += CALC_TWO_PI;
  }

  /* Fold into [-pi/2, pi/2] */
  if (x > CALC_HALF_PI)
  {
    x = CALC_PI - x;
  }
  else if (x < -CALC_HALF_PI)
  {
    x = -CALC_PI - x;
  }

  float x2 = x * x;
  /* 9th-order Taylor series on [-pi/2, pi/2] */
  return x * (1.0f - x2 * (1.0f / 6.0f - x2 * (1.0f / 120.0f -
         x2 * (1.0f / 5040.0f - x2 / 362880.0f))));
}

static float calc_cosf(float x)
{
  return calc_sinf(x + CALC_HALF_PI);
}

static float calc_lnf(float x)
{
  int32_t exp2_shift = 0;
  while (x >= 1.5f)
  {
    x *= 0.5f;
    exp2_shift++;
  }
  while (x < 0.75f)
  {
    x *= 2.0f;
    exp2_shift--;
  }

  float u = (x - 1.0f) / (x + 1.0f);
  float u2 = u * u;
  float term = u;
  float sum = 0.0f;
  for (uint8_t n = 1U; n <= 13U; n += 2U)
  {
    sum += term / (float)n;
    term *= u2;
  }
  return 2.0f * sum + (float)exp2_shift * CALC_LN2;
}

static float calc_expf(float x)
{
  if (x > 88.0f)
  {
    return INFINITY;
  }
  if (x < -88.0f)
  {
    return 0.0f;
  }

  int32_t k = (int32_t)(x / CALC_LN2 + (x >= 0.0f ? 0.5f : -0.5f));
  float r = x - (float)k * CALC_LN2;

  float term = 1.0f;
  float sum = 1.0f;
  for (uint8_t i = 1U; i <= 10U; i++)
  {
    term *= r / (float)i;
    sum += term;
  }

  while (k > 0)
  {
    sum *= 2.0f;
    k--;
  }
  while (k < 0)
  {
    sum *= 0.5f;
    k++;
  }
  return sum;
}

static float calc_powf(float base, float exp, Calc_Status *err)
{
  /* Check integer exponent fast path (handles negative bases cleanly) */
  int32_t ie = (int32_t)exp;
  if (calc_fabsf(exp - (float)ie) < 1e-6f && ie >= -1000 && ie <= 1000)
  {
    if (base == 0.0f && ie < 0)
    {
      *err = CALC_ERR_DIV_ZERO;
      return 0.0f;
    }
    uint32_t p = (uint32_t)(ie < 0 ? -ie : ie);
    float acc = 1.0f;
    float cur = base;
    while (p > 0U)
    {
      if ((p & 1U) != 0U)
      {
        acc *= cur;
      }
      cur *= cur;
      p >>= 1U;
    }
    return (ie < 0) ? (1.0f / acc) : acc;
  }

  if (base < 0.0f)
  {
    *err = CALC_ERR_DOMAIN;
    return 0.0f;
  }
  if (base == 0.0f)
  {
    if (exp < 0.0f)
    {
      *err = CALC_ERR_DIV_ZERO;
      return 0.0f;
    }
    return 0.0f;
  }
  return calc_expf(exp * calc_lnf(base));
}

static float calc_fmodf(float a, float b)
{
  int32_t q = (int32_t)(a / b);
  return a - (float)q * b;
}

static void skip_spaces(Parser *ps)
{
  while (*ps->p == ' ')
  {
    ps->p++;
  }
}

static uint8_t starts_implicit_mul(const char *p)
{
  while (*p == ' ')
  {
    p++;
  }
  return (*p == '(' || is_alpha_ch(*p)) ? 1U : 0U;
}

static float parse_number(Parser *ps)
{
  uint8_t has_digits = 0U;
  float int_part = 0.0f;
  float frac_part = 0.0f;
  float frac_scale = 0.1f;

  while (is_digit_ch(*ps->p))
  {
    has_digits = 1U;
    int_part = int_part * 10.0f + (float)(*ps->p - '0');
    ps->p++;
  }

  if (*ps->p == '.')
  {
    ps->p++;
    while (is_digit_ch(*ps->p))
    {
      has_digits = 1U;
      frac_part += (float)(*ps->p - '0') * frac_scale;
      frac_scale *= 0.1f;
      ps->p++;
    }
  }

  if (!has_digits)
  {
    ps->err = CALC_ERR_SYNTAX;
    return 0.0f;
  }

  return int_part + frac_part;
}

static float parse_primary(Parser *ps)
{
  skip_spaces(ps);
  if (ps->err != CALC_OK)
  {
    return 0.0f;
  }

  if (*ps->p == '(')
  {
    ps->p++;
    float val = parse_expr(ps);
    skip_spaces(ps);
    if (ps->err == CALC_OK && *ps->p != ')')
    {
      ps->err = CALC_ERR_SYNTAX;
      return 0.0f;
    }
    if (*ps->p == ')')
    {
      ps->p++;
    }
    return val;
  }

  if (is_digit_ch(*ps->p) || *ps->p == '.')
  {
    return parse_number(ps);
  }

  if (is_alpha_ch(*ps->p))
  {
    char ident[8];
    size_t len = 0U;
    while (is_alpha_ch(*ps->p) && len < sizeof(ident) - 1U)
    {
      ident[len++] = *ps->p++;
    }
    ident[len] = '\0';

    if (strcmp(ident, "pi") == 0)
    {
      return CALC_PI;
    }
    if (strcmp(ident, "e") == 0)
    {
      return CALC_E;
    }

    skip_spaces(ps);
    if (*ps->p != '(')
    {
      ps->err = CALC_ERR_SYNTAX;
      return 0.0f;
    }
    ps->p++;
    float arg = parse_expr(ps);
    skip_spaces(ps);
    if (ps->err != CALC_OK || *ps->p != ')')
    {
      if (ps->err == CALC_OK)
      {
        ps->err = CALC_ERR_SYNTAX;
      }
      return 0.0f;
    }
    ps->p++;

    float res = 0.0f;
    if (strcmp(ident, "sin") == 0)
    {
      res = calc_sinf(arg);
    }
    else if (strcmp(ident, "cos") == 0)
    {
      res = calc_cosf(arg);
    }
    else if (strcmp(ident, "tan") == 0)
    {
      float c = calc_cosf(arg);
      if (calc_fabsf(c) < 1e-6f)
      {
        ps->err = CALC_ERR_DOMAIN;
        return 0.0f;
      }
      res = calc_sinf(arg) / c;
    }
    else if (strcmp(ident, "sqrt") == 0)
    {
      if (arg < 0.0f)
      {
        ps->err = CALC_ERR_DOMAIN;
        return 0.0f;
      }
      res = calc_sqrtf(arg);
    }
    else if (strcmp(ident, "ln") == 0)
    {
      if (arg <= 0.0f)
      {
        ps->err = CALC_ERR_DOMAIN;
        return 0.0f;
      }
      res = calc_lnf(arg);
    }
    else if (strcmp(ident, "log") == 0)
    {
      if (arg <= 0.0f)
      {
        ps->err = CALC_ERR_DOMAIN;
        return 0.0f;
      }
      res = calc_lnf(arg) / CALC_LN10;
    }
    else
    {
      ps->err = CALC_ERR_SYNTAX;
      return 0.0f;
    }

    if (isnan(res) || isinf(res))
    {
      ps->err = CALC_ERR_OVERFLOW;
      return 0.0f;
    }
    return res;
  }

  ps->err = CALC_ERR_SYNTAX;
  return 0.0f;
}

static float parse_power(Parser *ps)
{
  float base = parse_primary(ps);
  skip_spaces(ps);
  if (ps->err == CALC_OK && *ps->p == '^')
  {
    ps->p++;
    float exp = parse_unary(ps);
    if (ps->err != CALC_OK)
    {
      return 0.0f;
    }
    float res = calc_powf(base, exp, &ps->err);
    if (ps->err != CALC_OK)
    {
      return 0.0f;
    }
    if (isnan(res) || isinf(res))
    {
      ps->err = CALC_ERR_OVERFLOW;
      return 0.0f;
    }
    return res;
  }
  return base;
}

static float parse_unary(Parser *ps)
{
  skip_spaces(ps);
  if (*ps->p == '+')
  {
    ps->p++;
    return parse_unary(ps);
  }
  if (*ps->p == '-')
  {
    ps->p++;
    return -parse_unary(ps);
  }
  return parse_power(ps);
}

static float parse_term(Parser *ps)
{
  float val = parse_unary(ps);

  while (ps->err == CALC_OK)
  {
    skip_spaces(ps);
    char op = *ps->p;
    if (op == '*' || op == '/' || op == '%')
    {
      ps->p++;
      float rhs = parse_unary(ps);
      if (ps->err != CALC_OK)
      {
        return 0.0f;
      }
      if (op == '*')
      {
        val *= rhs;
      }
      else if (op == '/')
      {
        if (calc_fabsf(rhs) < 1e-12f)
        {
          ps->err = CALC_ERR_DIV_ZERO;
          return 0.0f;
        }
        val /= rhs;
      }
      else
      {
        if (calc_fabsf(rhs) < 1e-12f)
        {
          ps->err = CALC_ERR_DIV_ZERO;
          return 0.0f;
        }
        val = calc_fmodf(val, rhs);
      }
    }
    else if (starts_implicit_mul(ps->p))
    {
      float rhs = parse_unary(ps);
      if (ps->err != CALC_OK)
      {
        return 0.0f;
      }
      val *= rhs;
    }
    else
    {
      break;
    }
  }

  return val;
}

static float parse_expr(Parser *ps)
{
  float val = parse_term(ps);

  while (ps->err == CALC_OK)
  {
    skip_spaces(ps);
    char op = *ps->p;
    if (op == '+' || op == '-')
    {
      ps->p++;
      float rhs = parse_term(ps);
      if (ps->err != CALC_OK)
      {
        return 0.0f;
      }
      val = (op == '+') ? (val + rhs) : (val - rhs);
    }
    else
    {
      break;
    }
  }

  return val;
}

static Calc_Status eval_expression(const char *expr, float *out_val)
{
  if (expr == NULL || expr[0] == '\0')
  {
    return CALC_ERR_EMPTY;
  }

  Parser ps = { .p = expr, .err = CALC_OK };
  float val = parse_expr(&ps);
  skip_spaces(&ps);

  if (ps.err != CALC_OK)
  {
    return ps.err;
  }
  if (*ps.p != '\0')
  {
    return CALC_ERR_SYNTAX;
  }
  if (isnan(val) || isinf(val))
  {
    return CALC_ERR_OVERFLOW;
  }

  *out_val = val;
  return CALC_OK;
}

static const char *status_error_text(Calc_Status st)
{
  switch (st)
  {
    case CALC_ERR_EMPTY:    return "EMPTY";
    case CALC_ERR_DIV_ZERO: return "DIV BY 0";
    case CALC_ERR_DOMAIN:   return "DOMAIN";
    case CALC_ERR_OVERFLOW: return "OVERFLOW";
    case CALC_ERR_FULL:     return "BUFFER FULL";
    default:                return "SYNTAX";
  }
}

void Calc_FormatFloat(float value, char *buf, size_t buf_size)
{
  if (buf == NULL || buf_size == 0U)
  {
    return;
  }
  if (isnan(value))
  {
    snprintf(buf, buf_size, "NaN");
    return;
  }
  if (isinf(value))
  {
    snprintf(buf, buf_size, (value < 0.0f) ? "-INF" : "INF");
    return;
  }

  if (calc_fabsf(value) < 1e-7f)
  {
    snprintf(buf, buf_size, "0");
    return;
  }

  uint8_t neg = 0U;
  if (value < 0.0f)
  {
    neg = 1U;
    value = -value;
  }

  if (value >= 1e7f || value < 1e-4f)
  {
    int32_t exp10 = 0;
    while (value >= 10.0f && exp10 < 38)
    {
      value *= 0.1f;
      exp10++;
    }
    while (value < 1.0f && exp10 > -38)
    {
      value *= 10.0f;
      exp10--;
    }

    int32_t scaled = (int32_t)(value * 1000.0f + 0.5f);
    if (scaled >= 10000)
    {
      scaled /= 10;
      exp10++;
    }
    int32_t whole = scaled / 1000;
    int32_t frac = scaled % 1000;
    while (frac > 0 && (frac % 10) == 0)
    {
      frac /= 10;
    }
    if (frac == 0)
    {
      snprintf(buf, buf_size, "%s%ldE%ld", neg ? "-" : "", (long)whole, (long)exp10);
    }
    else
    {
      snprintf(buf, buf_size, "%s%ld.%ldE%ld", neg ? "-" : "", (long)whole, (long)frac, (long)exp10);
    }
    return;
  }

  const uint32_t scale = 100000UL;
  uint32_t int_part = (uint32_t)value;
  float rem_f = (value - (float)int_part) * (float)scale + 0.5f;
  uint32_t frac_part = (rem_f >= 0.0f) ? (uint32_t)rem_f : 0UL;

  if (frac_part >= scale)
  {
    int_part++;
    frac_part -= scale;
  }

  if (frac_part == 0UL)
  {
    snprintf(buf, buf_size, "%s%lu", neg ? "-" : "", (unsigned long)int_part);
    return;
  }

  char frac_str[12];
  snprintf(frac_str, sizeof(frac_str), "%05lu", (unsigned long)frac_part);
  size_t flen = strlen(frac_str);
  while (flen > 0U && frac_str[flen - 1U] == '0')
  {
    frac_str[--flen] = '\0';
  }

  snprintf(buf, buf_size, "%s%lu.%s", neg ? "-" : "", (unsigned long)int_part, frac_str);
}

static void format_result_status(Calc_State *calc, float val)
{
  char num[16];
  Calc_FormatFloat(val, num, sizeof(num));
  if (calc_fabsf(calc->memory) >= 1e-7f)
  {
    snprintf(calc->status_line, sizeof(calc->status_line), "= %-15s M", num);
  }
  else
  {
    snprintf(calc->status_line, sizeof(calc->status_line), "= %s", num);
  }
}

static void restore_status_line(Calc_State *calc)
{
  if (calc->has_result)
  {
    format_result_status(calc, calc->last_result);
  }
  else if (calc_fabsf(calc->memory) >= 1e-7f)
  {
    char mstr[14];
    Calc_FormatFloat(calc->memory, mstr, sizeof(mstr));
    snprintf(calc->status_line, sizeof(calc->status_line), "M = %s", mstr);
  }
  else
  {
    calc->status_line[0] = '\0';
  }
}

static uint8_t append_text(Calc_State *calc, const char *text)
{
  size_t cur = strlen(calc->expr);
  size_t add = strlen(text);
  if (cur + add > CALC_EXPR_MAX_LEN)
  {
    calc->has_error = 1U;
    snprintf(calc->status_line, sizeof(calc->status_line), "ERROR: %s", status_error_text(CALC_ERR_FULL));
    return 0U;
  }
  memcpy(calc->expr + cur, text, add + 1U);
  calc->has_error = 0U;
  restore_status_line(calc);
  return 1U;
}

static void delete_last_token(Calc_State *calc)
{
  static const char *const multi_tokens[] = {
    "sqrt(", "sin(", "cos(", "tan(", "log(", "ln(", "pi"
  };

  size_t len = strlen(calc->expr);
  if (len == 0U)
  {
    return;
  }

  for (size_t i = 0U; i < sizeof(multi_tokens) / sizeof(multi_tokens[0]); i++)
  {
    size_t tlen = strlen(multi_tokens[i]);
    if (len >= tlen && strcmp(calc->expr + len - tlen, multi_tokens[i]) == 0)
    {
      calc->expr[len - tlen] = '\0';
      return;
    }
  }

  calc->expr[len - 1U] = '\0';
}

static uint8_t current_number_has_dot(const char *expr)
{
  size_t len = strlen(expr);
  while (len > 0U)
  {
    char ch = expr[len - 1U];
    if (ch == '.')
    {
      return 1U;
    }
    if (!is_digit_ch(ch))
    {
      break;
    }
    len--;
  }
  return 0U;
}

static void toggle_sign(Calc_State *calc)
{
  size_t len = strlen(calc->expr);
  if (len == 0U)
  {
    (void)append_text(calc, "-");
    return;
  }

  if (calc->just_evaluated && calc->has_result)
  {
    calc->last_result = -calc->last_result;
    Calc_FormatFloat(calc->last_result, calc->expr, sizeof(calc->expr));
    format_result_status(calc, calc->last_result);
    return;
  }

  /* Find start of trailing number */
  size_t num_start = len;
  while (num_start > 0U &&
         (is_digit_ch(calc->expr[num_start - 1U]) || calc->expr[num_start - 1U] == '.'))
  {
    num_start--;
  }

  if (num_start == len)
  {
    if (len >= 3U && calc->expr[len - 1U] == ')')
    {
      /* Check if expression ends with "(-<digits>)" */
      size_t inner_start = len - 1U;
      while (inner_start > 0U &&
             (is_digit_ch(calc->expr[inner_start - 1U]) || calc->expr[inner_start - 1U] == '.'))
      {
        inner_start--;
      }
      if (inner_start < len - 1U && inner_start >= 2U &&
          calc->expr[inner_start - 2U] == '(' && calc->expr[inner_start - 1U] == '-')
      {
        size_t digits_len = (len - 1U) - inner_start;
        memmove(calc->expr + inner_start - 2U, calc->expr + inner_start, digits_len);
        calc->expr[inner_start - 2U + digits_len] = '\0';
        return;
      }
    }

    if (calc->expr[len - 1U] == '-')
    {
      calc->expr[len - 1U] = '\0';
    }
    else
    {
      (void)append_text(calc, "-");
    }
    return;
  }

  if (num_start >= 2U && calc->expr[num_start - 2U] == '(' && calc->expr[num_start - 1U] == '-')
  {
    /* Unwrap "(-X" -> "X" */
    memmove(calc->expr + num_start - 2U, calc->expr + num_start, len - num_start + 1U);
    return;
  }

  if (num_start == 1U && calc->expr[0] == '-')
  {
    /* Unwrap leading "-X" -> "X" */
    memmove(calc->expr, calc->expr + 1U, len);
    return;
  }

  if (num_start == 0U)
  {
    /* Wrap "X" -> "-X" */
    if (len + 1U <= CALC_EXPR_MAX_LEN)
    {
      memmove(calc->expr + 1U, calc->expr, len + 1U);
      calc->expr[0] = '-';
    }
    return;
  }

  /* Wrap trailing number "X" -> "(-X)" */
  if (len + 3U <= CALC_EXPR_MAX_LEN)
  {
    memmove(calc->expr + num_start + 2U, calc->expr + num_start, len - num_start);
    calc->expr[num_start] = '(';
    calc->expr[num_start + 1U] = '-';
    calc->expr[len + 2U] = ')';
    calc->expr[len + 3U] = '\0';
  }
}

static uint8_t is_binary_op(const char *key)
{
  return (strcmp(key, "+") == 0 || strcmp(key, "-") == 0 ||
          strcmp(key, "*") == 0 || strcmp(key, "/") == 0 ||
          strcmp(key, "^") == 0 || strcmp(key, "%") == 0) ? 1U : 0U;
}

static uint8_t is_function_key(const char *key)
{
  return (strcmp(key, "sin") == 0 || strcmp(key, "cos") == 0 ||
          strcmp(key, "tan") == 0 || strcmp(key, "sqrt") == 0 ||
          strcmp(key, "ln") == 0 || strcmp(key, "log") == 0) ? 1U : 0U;
}

void Calc_Init(Calc_State *calc)
{
  if (calc == NULL)
  {
    return;
  }
  memset(calc, 0, sizeof(*calc));
}

void Calc_HandleKey(Calc_State *calc, const char *key)
{
  if (calc == NULL || key == NULL)
  {
    return;
  }

  if (strcmp(key, "AC") == 0)
  {
    if (calc->expr[0] == '\0' && !calc->has_result && !calc->has_error)
    {
      /* Second AC on empty input clears stored memory */
      calc->memory = 0.0f;
    }
    calc->expr[0] = '\0';
    calc->just_evaluated = 0U;
    calc->has_result = 0U;
    calc->has_error = 0U;
    if (calc_fabsf(calc->memory) >= 1e-7f)
    {
      char mstr[14];
      Calc_FormatFloat(calc->memory, mstr, sizeof(mstr));
      snprintf(calc->status_line, sizeof(calc->status_line), "M = %s", mstr);
    }
    else
    {
      calc->status_line[0] = '\0';
    }
    return;
  }

  if (strcmp(key, "DEL") == 0)
  {
    calc->just_evaluated = 0U;
    calc->has_error = 0U;
    delete_last_token(calc);
    restore_status_line(calc);
    return;
  }

  if (strcmp(key, "=") == 0)
  {
    float res = 0.0f;
    Calc_Status st = eval_expression(calc->expr, &res);
    if (st == CALC_OK)
    {
      calc->last_result = res;
      calc->has_result = 1U;
      calc->just_evaluated = 1U;
      calc->has_error = 0U;
      format_result_status(calc, res);
    }
    else
    {
      calc->just_evaluated = 0U;
      calc->has_error = 1U;
      snprintf(calc->status_line, sizeof(calc->status_line), "ERROR: %s", status_error_text(st));
    }
    return;
  }

  if (strcmp(key, "+/-") == 0)
  {
    calc->has_error = 0U;
    toggle_sign(calc);
    if (!calc->just_evaluated)
    {
      restore_status_line(calc);
    }
    calc->just_evaluated = 0U;
    return;
  }

  if (strcmp(key, "M+") == 0)
  {
    if (calc->expr[0] == '\0')
    {
      if (calc_fabsf(calc->memory) >= 1e-7f)
      {
        char mstr[16];
        Calc_FormatFloat(calc->memory, mstr, sizeof(mstr));
        (void)append_text(calc, mstr);
      }
      return;
    }

    float val = 0.0f;
    Calc_Status st = eval_expression(calc->expr, &val);
    if (st == CALC_OK)
    {
      calc->memory += val;
      calc->last_result = val;
      calc->has_result = 1U;
      calc->just_evaluated = 1U;
      calc->has_error = 0U;
      char mstr[14];
      Calc_FormatFloat(calc->memory, mstr, sizeof(mstr));
      snprintf(calc->status_line, sizeof(calc->status_line), "M = %s", mstr);
    }
    else
    {
      calc->has_error = 1U;
      snprintf(calc->status_line, sizeof(calc->status_line), "ERROR: %s", status_error_text(st));
    }
    return;
  }

  /* Post-evaluation input continuation */
  if (calc->just_evaluated)
  {
    calc->just_evaluated = 0U;
    if (is_binary_op(key) && calc->has_result)
    {
      Calc_FormatFloat(calc->last_result, calc->expr, sizeof(calc->expr));
    }
    else
    {
      calc->expr[0] = '\0';
    }
  }

  if (strcmp(key, ".") == 0)
  {
    if (current_number_has_dot(calc->expr))
    {
      return;
    }
    size_t len = strlen(calc->expr);
    if (len == 0U || !is_digit_ch(calc->expr[len - 1U]))
    {
      (void)append_text(calc, "0.");
      return;
    }
  }

  if (is_function_key(key))
  {
    char fn_tok[8];
    snprintf(fn_tok, sizeof(fn_tok), "%s(", key);
    (void)append_text(calc, fn_tok);
    return;
  }

  (void)append_text(calc, key);
}
