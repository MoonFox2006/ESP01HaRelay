#include "HtmlHelper.h"

static const char APOS_PSTR[] PROGMEM = "&apos;";
static const char QUOT_PSTR[] PROGMEM = "&quot;";
static const char AMP_PSTR[] PROGMEM = "&amp;";
static const char LT_PSTR[] PROGMEM = "&lt;";
static const char GT_PSTR[] PROGMEM = "&gt;";

String escapeString(const char *str, uint16_t len) {
  String result;

  if (len)
    result.reserve(len);
  while (*str) {
    if (*str == '\'')
      result.concat(FPSTR(APOS_PSTR));
    else if (*str == '"')
      result.concat(FPSTR(QUOT_PSTR));
    else if (*str == '&')
      result.concat(FPSTR(AMP_PSTR));
    else if (*str == '<')
      result.concat(FPSTR(LT_PSTR));
    else if (*str == '>')
      result.concat(FPSTR(GT_PSTR));
    else
      result.concat(*str);
    if (len) {
      if (! --len)
        break;
    }
    ++str;
  }
  return result;
}

String escapeString_P(PGM_P str, uint16_t len) {
  String result;
  char c;

  if (len)
    result.reserve(len);
  while ((c = (char)pgm_read_byte(str)) != '\0') {
    if (c == '\'')
      result.concat(FPSTR(APOS_PSTR));
    else if (c == '"')
      result.concat(FPSTR(QUOT_PSTR));
    else if (c == '&')
      result.concat(FPSTR(AMP_PSTR));
    else if (c == '<')
      result.concat(FPSTR(LT_PSTR));
    else if (c == '>')
      result.concat(FPSTR(GT_PSTR));
    else
      result.concat(c);
    if (len) {
      if (! --len)
        break;
    }
    ++str;
  }
  return result;
}

void escapeStream(Stream &stream, const char *str, uint16_t len) {
  while (*str) {
    if (*str == '\'')
      stream.print(FPSTR(APOS_PSTR));
    else if (*str == '"')
      stream.print(FPSTR(QUOT_PSTR));
    else if (*str == '&')
      stream.print(FPSTR(AMP_PSTR));
    else if (*str == '<')
      stream.print(FPSTR(LT_PSTR));
    else if (*str == '>')
      stream.print(FPSTR(GT_PSTR));
    else
      stream.print(*str);
    if (len) {
      if (! --len)
        break;
    }
    ++str;
  }
}

void escapeStream_P(Stream &stream, PGM_P str, uint16_t len) {
  char c;

  while ((c = (char)pgm_read_byte(str)) != '\0') {
    if (c == '\'')
      stream.print(FPSTR(APOS_PSTR));
    else if (c == '"')
      stream.print(FPSTR(QUOT_PSTR));
    else if (c == '&')
      stream.print(FPSTR(AMP_PSTR));
    else if (c == '<')
      stream.print(FPSTR(LT_PSTR));
    else if (c == '>')
      stream.print(FPSTR(GT_PSTR));
    else
      stream.print(c);
    if (len) {
      if (! --len)
        break;
    }
    ++str;
  }
}
