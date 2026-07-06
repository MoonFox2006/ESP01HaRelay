#pragma once

#include <pgmspace.h>
#include <Stream.h>

static const char TEXT_PLAIN[] PROGMEM = "text/plain";
static const char TEXT_HTML[] PROGMEM = "text/html";
static const char TEXT_CSS[] PROGMEM = "text/css";
static const char TEXT_JS[] PROGMEM = "text/javascript";
static const char TEXT_JSON[] PROGMEM = "application/json";

String escapeString(const char *str, uint16_t len = 0);
String escapeString_P(PGM_P, uint16_t len = 0);
void escapeStream(Stream &stream, const char *str, uint16_t len = 0);
void escapeStream_P(Stream &stream, PGM_P str, uint16_t len = 0);
