#pragma once

#include <Arduino.h>
#include <Ticker.h>

#define MAX_LEDS  1

class Leds {
public:
  enum ledmode_t { LED_OFF, LED_ON, LED_TOGGLE, LED_PWM, LED_05HZ, LED_1HZ, LED_2HZ, LED_4HZ, LED_FADEIN, LED_FADEOUT, LED_BREATH };

#if MAX_LEDS > 1
  Leds() : _ticker(nullptr), _count(0), _pulses(0) {}

  bool begin();
  void clear();
  uint8_t count() const {
    return _count;
  }
  int8_t add(uint8_t pin, bool level, ledmode_t mode = LED_OFF);
  void remove(uint8_t index);
  int8_t find(uint8_t pin) const;
  ledmode_t getMode(uint8_t index) const {
    return _items[index].mode;
  }
  void setMode(uint8_t index, ledmode_t mode, bool force = false);
  uint8_t getDuty(uint8_t index) const;
  void setDuty(uint8_t index, uint8_t duty);
#else
  Leds() : _ticker(nullptr), _pulses(0) {}

  bool begin(uint8_t pin, bool level, ledmode_t mode = LED_OFF);
  ledmode_t getMode() const {
    return _item.mode;
  }
  void setMode(ledmode_t mode, bool force = false);
  uint8_t getDuty() const {
    return _item.duty;
  }
  void setDuty(uint8_t duty);
#endif

protected:
  struct __attribute__((__packed__)) led_t {
    uint8_t pin : 7;
    bool level : 1;
    ledmode_t mode : 4;
    uint8_t duty;
  };

#if MAX_LEDS > 1
  bool timerNeeded();
#else
  bool timerNeeded() {
    return _item.mode >= LED_05HZ;
  }
#endif

  static void tickerCallback(Leds *_this);

#if MAX_LEDS > 1
  led_t _items[MAX_LEDS];
  Ticker *_ticker;
  uint8_t _count;
#else
  led_t _item;
  Ticker *_ticker;
#endif
  volatile uint8_t _pulses;
};
