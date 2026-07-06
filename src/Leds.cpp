#include "Leds.h"

#if MAX_LEDS > 1
bool Leds::begin() {
  _ticker = new Ticker();
  if (! _ticker)
    return false;
  analogWriteRange(255);
  return true;
}

void Leds::clear() {
  _ticker->detach();
  for (uint8_t i = 0; i < _count; ++i) {
    if ((_items[i].mode == LED_PWM) || (_items[i].mode >= LED_FADEIN)) {
      analogWrite(_items[i].pin, 0);
    }
    pinMode(_items[i].pin, INPUT);
  }
  _count = 0;
}

int8_t Leds::add(uint8_t pin, bool level, ledmode_t mode) {
  if (_count < MAX_LEDS) {
    _items[_count].pin = pin;
    _items[_count].level = level;
    _items[_count].mode = mode;
    _items[_count].duty = 0;
    pinMode(pin, OUTPUT);
    setMode(_count, mode, true);
    return _count++;
  }
  return -1;
}

void Leds::remove(uint8_t index) {
  if (index < _count) {
    if ((_items[index].mode == LED_PWM) || (_items[index].mode >= LED_FADEIN)) {
      analogWrite(_items[index].pin, 0);
    }
    pinMode(_items[index].pin, INPUT);
    if (index < _count - 1)
      memmove(&_items[index], &_items[index + 1], sizeof(led_t) * (_count - index - 1));
    --_count;
    if (! timerNeeded())
      _ticker->detach();
  }
}

int8_t Leds::find(uint8_t pin) const {
  for (uint8_t i = 0; i < _count; ++i) {
    if (_items[i].pin == pin)
      return i;
  }
  return -1;
}

void Leds::setMode(uint8_t index, ledmode_t mode, bool force) {
  if (index < _count) {
    if (force || (_items[index].mode != mode)) {
      if (mode == LED_OFF)
        digitalWrite(_items[index].pin, ! _items[index].level);
      else if (mode == LED_ON)
        digitalWrite(_items[index].pin, _items[index].level);
      else if (mode == LED_TOGGLE)
        digitalWrite(_items[index].pin, ! digitalRead(_items[index].pin));
      else if (mode == LED_PWM)
        analogWrite(_items[index].pin, _items[index].level ? _items[index].duty : 255 - _items[index].duty);
      _ticker->detach();
      _items[index].mode = mode;
      _pulses = 0;
      if (timerNeeded())
        _ticker->attach_ms(50, &Leds::tickerCallback, this); // 50 ms.
    } else if (mode == LED_TOGGLE) {
      digitalWrite(_items[index].pin, ! digitalRead(_items[index].pin));
    }
  }
}

uint8_t Leds::getDuty(uint8_t index) const {
  if ((index < _count) && (_items[index].mode == LED_PWM)) {
    return _items[index].duty;
  }
  return 0;
}

void Leds::setDuty(uint8_t index, uint8_t duty) {
  if ((index < _count) && (_items[index].mode == LED_PWM)) {
    analogWrite(_items[index].pin, _items[index].level ? duty : 255 - duty);
    _items[index].duty = duty;
  }
}

bool Leds::timerNeeded() {
  for (uint8_t i = 0; i < _count; ++i) {
    if (_items[i].mode >= LED_05HZ)
      return true;
  }
  return false;
}

void Leds::tickerCallback(Leds *_this) {
  static const uint8_t SINUS[] PROGMEM = { 0, 1, 2, 8, 17, 30, 46, 64, 84, 105, 128, 150, 171, 191, 209, 225, 238, 247, 253, 255 };

  for (uint8_t i = 0; i < _this->_count; ++i) {
    if (_this->_items[i].mode >= LED_05HZ) {
      if (_this->_items[i].mode == LED_05HZ) {
        digitalWrite(_this->_items[i].pin, (_this->_pulses == 0) == _this->_items[i].level);
      } else if (_this->_items[i].mode == LED_1HZ) {
        digitalWrite(_this->_items[i].pin, ((_this->_pulses % 20) == 0) == _this->_items[i].level);
      } else if (_this->_items[i].mode == LED_2HZ) {
        digitalWrite(_this->_items[i].pin, ((_this->_pulses % 10) == 0) == _this->_items[i].level);
      } else if (_this->_items[i].mode == LED_4HZ) {
        digitalWrite(_this->_items[i].pin, ((_this->_pulses % 5) == 0) == _this->_items[i].level);
      } else {
        if (_this->_items[i].mode == LED_FADEIN)
          _this->_items[i].duty = pgm_read_byte(&SINUS[_this->_pulses % 20]);
        else if (_this->_items[i].mode == LED_FADEOUT)
          _this->_items[i].duty = pgm_read_byte(&SINUS[19 - _this->_pulses % 20]);
        else if (_this->_items[i].mode == LED_BREATH)
          _this->_items[i].duty = _this->_pulses >= 20 ? pgm_read_byte(&SINUS[19 - _this->_pulses % 20]) : pgm_read_byte(&SINUS[_this->_pulses % 20]);
        analogWrite(_this->_items[i].pin, _this->_items[i].level ? _this->_items[i].duty : 255 - _this->_items[i].duty);
      }
    }
  }
  if (++_this->_pulses >= 40)
    _this->_pulses = 0;
}

#else
bool Leds::begin(uint8_t pin, bool level, ledmode_t mode) {
  _ticker = new Ticker();
  if (! _ticker)
    return false;
  analogWriteRange(255);
  _item.pin = pin;
  _item.level = level;
  _item.mode = mode;
  _item.duty = 0;
  pinMode(pin, OUTPUT);
  setMode(mode, true);
  return true;
}

void Leds::setMode(ledmode_t mode, bool force) {
  if (force || (_item.mode != mode)) {
    if (mode == LED_OFF)
      digitalWrite(_item.pin, ! _item.level);
    else if (mode == LED_ON)
      digitalWrite(_item.pin, _item.level);
    else if (mode == LED_TOGGLE)
      digitalWrite(_item.pin, ! digitalRead(_item.pin));
    else if (mode == LED_PWM)
      analogWrite(_item.pin, _item.level ? _item.duty : 255 - _item.duty);
    _ticker->detach();
    _item.mode = mode;
    _pulses = 0;
    if (timerNeeded())
      _ticker->attach_ms(50, &Leds::tickerCallback, this); // 50 ms.
  } else if (mode == LED_TOGGLE) {
    digitalWrite(_item.pin, ! digitalRead(_item.pin));
  }
}

void Leds::setDuty(uint8_t duty) {
  if (_item.mode == LED_PWM) {
    analogWrite(_item.pin, _item.level ? duty : 255 - duty);
    _item.duty = duty;
  }
}

void Leds::tickerCallback(Leds *_this) {
  static const uint8_t SINUS[] PROGMEM = { 0, 1, 2, 8, 17, 30, 46, 64, 84, 105, 128, 150, 171, 191, 209, 225, 238, 247, 253, 255 };

  if (_this->_item.mode >= LED_05HZ) {
    if (_this->_item.mode == LED_05HZ) {
      digitalWrite(_this->_item.pin, (_this->_pulses == 0) == _this->_item.level);
    } else if (_this->_item.mode == LED_1HZ) {
      digitalWrite(_this->_item.pin, ((_this->_pulses % 20) == 0) == _this->_item.level);
    } else if (_this->_item.mode == LED_2HZ) {
      digitalWrite(_this->_item.pin, ((_this->_pulses % 10) == 0) == _this->_item.level);
    } else if (_this->_item.mode == LED_4HZ) {
      digitalWrite(_this->_item.pin, ((_this->_pulses % 5) == 0) == _this->_item.level);
    } else {
      if (_this->_item.mode == LED_FADEIN)
        _this->_item.duty = pgm_read_byte(&SINUS[_this->_pulses % 20]);
      else if (_this->_item.mode == LED_FADEOUT)
        _this->_item.duty = pgm_read_byte(&SINUS[19 - _this->_pulses % 20]);
      else if (_this->_item.mode == LED_BREATH)
        _this->_item.duty = _this->_pulses >= 20 ? pgm_read_byte(&SINUS[19 - _this->_pulses % 20]) : pgm_read_byte(&SINUS[_this->_pulses % 20]);
      analogWrite(_this->_item.pin, _this->_item.level ? _this->_item.duty : 255 - _this->_item.duty);
    }
  }
  if (++_this->_pulses >= 40)
    _this->_pulses = 0;
}
#endif
