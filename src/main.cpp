#include <Arduino.h>
#include <Ticker.h>
#include <ESP8266WiFi.h>
#include <DNSServer.h>
#include <ESP8266WebServer.h>
#include <PubSubClient.h>
#include "Parameters.h"
#include "Leds.h"
#include "HtmlHelper.h"

#define LED_PIN     2
#define LED_LEVEL   LOW

#define RELAY_PIN   0
#define RELAY_LEVEL HIGH

#define UID_PREFIX  "HARELAY_"

#define CP_SSID     UID_PREFIX
#define CP_PSWD     "1029384756"
#define CP_CHANNEL  11

//#define WIFI_SSID   "******"
//#define WIFI_PSWD   "******"

//#define MQTT_SERVER "******"
#define MQTT_PORT   1883
#define MQTT_SECURE false
#define MQTT_RETAIN true
#define MQTT_QOS    0

static const char* const BOOLS[] PROGMEM = {
  "false", "true"
};
static const char* const FAIL_OK[] PROGMEM = {
  "FAIL!", "OK"
};

#define CP_BLINK    Leds::LED_4HZ
#define WIFI_BLINK  Leds::LED_2HZ
#define MQTT_BLINK  Leds::LED_FADEIN
#define WORK_BLINK  Leds::LED_BREATH

#define ROOT_URL    "/"
#define WIFI_URL    "/wifi"
#define RESTART_URL "/restart"

#define PARAM_WIDTH 20U

#define SET_STR_PARAM(p, v) strlcpy_P(p, v, sizeof(p))

#define PARAM_WIFI_SSID     "wifi_ssid"
#define PARAM_WIFI_PSWD     "wifi_pswd"

#define PARAM_MQTT_SERVER   "mqtt_server"
#define PARAM_MQTT_PORT     "mqtt_port"
#define PARAM_MQTT_SECURE   "mqtt_ssl"
#define PARAM_MQTT_RETAIN   "mqtt_retain"
#define PARAM_MQTT_QOS      "mqtt_qos"
#define PARAM_MQTT_CLIENT   "mqtt_client"
#define PARAM_MQTT_USER     "mqtt_user"
#define PARAM_MQTT_PSWD     "mqtt_pswd"

struct __attribute__((__packed__)) config_t {
  char wifi_ssid[32];
  char wifi_pswd[32];

  char mqtt_server[64];
  uint16_t mqtt_port;
  bool mqtt_secure;
  bool mqtt_retain;
  uint8_t mqtt_qos;
  char mqtt_client[32];
  char mqtt_user[32];
  char mqtt_pswd[32];
};

Parameters<config_t> config;
char uid[6 + 1];
Leds led;
String mqttCommandTopic;
WiFiClient *tcp;
PubSubClient *mqtt;
ESP8266WebServer *www;
uint16_t restarts;

static inline uint32_t getUID() {
  return ESP.getChipId() & 0x00FFFFFF;
}

template<typename T>
static constexpr T min_of(T a, T b) {
  return a <= b ? a : b;
}

static void strlcpy_P(char *dest, PGM_P src, size_t maxlen) {
  memset(dest, 0, maxlen);
  strncpy_P(dest, src, maxlen - 1);
}

static uint16_t getRestartCount() {
  uint32_t count;

  ESP.rtcUserMemoryRead(0, &count, sizeof(count));
  if ((~count >> 16) != (uint16_t)count)
    count = 0;
  return (uint16_t)count;
}

static void setRestartCount(uint16_t count) {
  uint32_t _count;

  _count = (~count << 16) | count;
  ESP.rtcUserMemoryWrite(0, &_count, sizeof(_count));
}

static bool wifiConnect(uint32_t timeout = 30000) {
  uint32_t start;

  WiFi.begin(config->wifi_ssid, config->wifi_pswd);
  start = millis();
  Serial.print(F("Connecting to WiFi \""));
  Serial.print(config->wifi_ssid);
  Serial.print('"');
  led.setMode(WIFI_BLINK);
  while ((! WiFi.isConnected()) && (millis() - start < timeout)) {
    Serial.print('.');
    delay(500);
  }
  led.setMode(Leds::LED_OFF);
  if (WiFi.isConnected()) {
    Serial.print(F(" OK (IP "));
    Serial.print(WiFi.localIP());
    Serial.println(')');
    return true;
  } else {
    WiFi.disconnect();
    Serial.println(F(" FAIL!"));
    return false;
  }
}

static bool mqttConnect() {
  bool result;

  Serial.print(F("Connecting to MQTT \""));
  Serial.print(config->mqtt_server);
  Serial.print(F("\"... "));
  led.setMode(MQTT_BLINK);
  result = mqtt->connect(config->mqtt_client, *config->mqtt_user ? config->mqtt_user : nullptr, *config->mqtt_pswd ? config->mqtt_pswd : nullptr);
  Serial.println(FPSTR(FAIL_OK[result]));
  if (result) {
    led.setMode(WORK_BLINK);
    Serial.print(F("Subscribing to command topic \""));
    Serial.print(mqttCommandTopic);
    Serial.print(F("\" "));
    Serial.println(FPSTR(FAIL_OK[mqtt->subscribe(mqttCommandTopic.c_str())]));

    String topic, payload;

    topic = F("homeassistant/device/");
    topic.concat(uid);
    topic.concat(F("/config"));
    payload = F("{\"dev\":{" \
      "\"name\":\"HA Relay\"," \
      "\"identifiers\":[\"");
    payload.concat(uid);
    payload.concat(F("\"]" \
      "}," \
      "\"o\":{" \
      "\"name\":\"MQTT subentry import\"" \
      "}," \
      "\"cmps\":{" \
      "\"relay_comp\":{" \
      "\"p\":\"switch\"," \
      "\"command_topic\":\""));
    payload.concat(mqttCommandTopic);
    payload.concat(F("\"," \
      "\"payload_off\":\"0\"," \
      "\"payload_on\":\"1\"," \
      "\"unique_id\":\"harelay_"));
    payload.concat(uid);
    payload.concat(F("\"," \
      "\"qos\":"));
    payload.concat(config->mqtt_qos);
    payload.concat(F("," \
      "\"retain\":"));
    payload.concat(FPSTR(BOOLS[config->mqtt_retain]));
    payload.concat(F("}" \
      "}" \
      "}"));
    Serial.print(F("Publishing autodiscover topic \""));
    Serial.print(topic);
    Serial.print(F("\" "));
    Serial.println(FPSTR(FAIL_OK[mqtt->publish(topic.c_str(), payload.c_str())]));
  } else {
    led.setMode(Leds::LED_OFF);
    Serial.print(F("Error state: "));
    Serial.println(mqtt->state());
  }
  return result;
}

static void mqttCallback(char* topic, byte* payload, unsigned int length) {
  Serial.print(F("MQTT topic \""));
  Serial.print(topic);
  Serial.print(F("\" with payload \""));
  for (unsigned int i = 0; i < length; ++i) {
    Serial.print((char)payload[i]);
  }
  Serial.println('"');

  if (mqttCommandTopic.equals(topic)) {
    if (*payload == '0') {
      digitalWrite(RELAY_PIN, ! RELAY_LEVEL);
      Serial.println(F("Relay turns OFF"));
    } else if (*payload == '1') {
      digitalWrite(RELAY_PIN, RELAY_LEVEL);
      Serial.println(F("Relay turns ON"));
    } else {
      Serial.println(F("Unexpected command!"));
    }
  } else {
    Serial.println(F("Unexpected topic!"));
  }
}

static void wwwNotFound() {
  if ((WiFi.getMode() == WIFI_AP) && (! www->hostHeader().equals(WiFi.softAPIP().toString()))) { // Captive portal
    www->sendHeader(F("Location"), F("http://") + WiFi.softAPIP().toString(), true);
    www->send_P(302, TEXT_PLAIN, PSTR(""), 0);
  } else
    www->send_P(404, TEXT_PLAIN, PSTR("Page not found!"));
}

static void wwwRoot() {
  StreamString page;

  if (page.reserve(www->method() == HTTP_GET ? 4096 : 512)) {
    if (www->method() == HTTP_GET) {
      page.print(F("<!DOCTYPE html>\n"
        "<html>\n"
        "<head>\n"
        "<title>HA Relay Setup</title>\n"
        "<meta charset=\"utf-8\">\n"
        "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">\n"
        "<style>\n"
        "body{background-color:#eee}\n"
        "td:first-child{text-align:right}\n"
        "</style>\n"
        "<script>\n"
        "function trim(field){\n"
        "field.value=field.value.trim();\n"
        "}\n"
        "function refreshWiFi(btn){\n"
        "let x=new XMLHttpRequest();\n"
        "x.open('GET','" WIFI_URL "?dummy='+Date.now(),true);\n"
        "x.onreadystatechange=function(){\n"
        "if((x.readyState==4)&&(x.status==200)){\n"
        "let d=JSON.parse(x.responseText);\n"
        "if(Array.isArray(d.wifi)){\n"
        "let list=document.getElementById('wifi');\n"
        "list.innerHTML='';\n"
        "for(let i=0;i<d.wifi.length;++i){\n"
        "let option=document.createElement('option');\n"
        "option.value=d.wifi[i];\n"
        "list.appendChild(option);\n"
        "}\n"
        "}\n"
        "btn.disabled=false;\n"
        "}\n"
        "}\n"
        "x.send(null);\n"
        "btn.disabled=true;\n"
        "}\n"
        "function validateInt(field,minval,maxval){\n"
        "let val=parseInt(field.value);\n"
        "if(isNaN(val)||(val<minval))\n"
        "field.value=minval;\n"
        "else if(val>maxval)\n"
        "field.value=maxval;\n"
        "}\n"
        "</script>\n"
        "</head>\n"
        "<body>\n"
        "<h2>HA Relay Setup</h2>\n"
        "<form method=\"POST\">\n"
        "<table>\n"
        "<tr><th colspan=2>WiFi</th></tr>\n"
        "<tr><td>WiFi SSID:</td><td><input type=\"text\" name=\"" PARAM_WIFI_SSID "\" value=\""));
      escapeStream(page, config->wifi_ssid);
      page.printf_P(PSTR("\" size=%u maxlength=%u"), min_of(PARAM_WIDTH, (unsigned int)sizeof(config->wifi_ssid) - 1), sizeof(config->wifi_ssid) - 1);
      page.print(F(" list=\"wifi\" onblur=\"trim(this)\">\n"
        "<input type=\"button\" value=\"Refresh\" onclick=\"refreshWiFi(this)\">\n"
        "<datalist id=\"wifi\"></datalist></td></tr>\n"
        "<tr><td>WiFi password:</td><td><input type=\"password\" name=\"" PARAM_WIFI_PSWD "\" value=\""));
      escapeStream(page, config->wifi_pswd);
      page.printf_P(PSTR("\" size=%u maxlength=%u"), min_of(PARAM_WIDTH, (unsigned int)sizeof(config->wifi_pswd) - 1), sizeof(config->wifi_pswd) - 1);
      page.print(F("></td></tr>\n"
        "<tr><th colspan=2>MQTT</th></tr>\n"
        "<tr><td>MQTT broker:</td><td><input type=\"text\" name=\"" PARAM_MQTT_SERVER "\" value=\""));
      escapeStream(page, config->mqtt_server);
      page.printf_P(PSTR("\" size=%u maxlength=%u"), min_of(PARAM_WIDTH, (unsigned int)sizeof(config->mqtt_server) - 1), sizeof(config->mqtt_server) - 1);
      page.print(F(" onblur=\"trim(this)\"></td></tr>\n"
        "<tr><td>MQTT port:</td><td><input type=\"text\" name=\"" PARAM_MQTT_PORT "\" value=\""));
      page.print(config->mqtt_port);
      page.print(F("\" size=5 maxlength=5 onblur=\"validateInt(this,1,65535)\"></td></tr>\n"
        "<tr><td>SSL?</td><td><input type=\"checkbox\" name=\"" PARAM_MQTT_SECURE "\" value=\"1\""));
      if (config->mqtt_secure)
        page.print(F(" checked"));
      page.print(F("></td></tr>\n"
        "<tr><td>MQTT client:</td><td><input type=\"text\" name=\"" PARAM_MQTT_CLIENT "\" value=\""));
      escapeStream(page, config->mqtt_client);
      page.printf_P(PSTR("\" size=%u maxlength=%u"), min_of(PARAM_WIDTH, (unsigned int)sizeof(config->mqtt_client) - 1), sizeof(config->mqtt_client) - 1);
      page.print(F(" onblur=\"trim(this)\"></td></tr>\n"
        "<tr><td>MQTT user:</td><td><input type=\"text\" name=\"" PARAM_MQTT_USER "\" value=\""));
      escapeStream(page, config->mqtt_user);
      page.printf_P(PSTR("\" size=%u maxlength=%u"), min_of(PARAM_WIDTH, (unsigned int)sizeof(config->mqtt_user) - 1), sizeof(config->mqtt_user) - 1);
      page.print(F(" onblur=\"trim(this)\"></td></tr>\n"
        "<tr><td>MQTT password:</td><td><input type=\"password\" name=\"" PARAM_MQTT_PSWD "\" value=\""));
      escapeStream(page, config->mqtt_pswd);
      page.printf_P(PSTR("\" size=%u maxlength=%u"), min_of(PARAM_WIDTH, (unsigned int)sizeof(config->mqtt_pswd) - 1), sizeof(config->mqtt_pswd) - 1);
      page.print(F("></td></tr>\n"
        "<tr><td>QOS:</td><td><select name=\"" PARAM_MQTT_QOS "\" size=1>\n"));
      for (uint8_t i = 0; i <= 2; ++i) {
        page.printf_P(PSTR("<option value=\"%u\"%S>%u</option>\n"), i, config->mqtt_qos == i ? PSTR(" selected") : PSTR(""), i);
      }
      page.print(F("</select></td></tr>\n"
        "<tr><td>Retain?</td><td><input type=\"checkbox\" name=\"" PARAM_MQTT_RETAIN "\" value=\"1\""));
      if (config->mqtt_retain)
        page.print(F(" checked"));
      page.print(F("></td></tr>\n"
        "</table>\n"
        "<p/>\n"
        "<input type=\"submit\" value=\"OK\">\n"
        "<button onclick=\"if(confirm('Are you sure?')) location.href='" RESTART_URL "';return false;\">Restart!</button>\n"
        "</form>\n"
        "</body>\n"
        "</html>"));
      www->send_P(200, TEXT_HTML, page.c_str(), page.length());
    } else if (www->method() == HTTP_POST) {
      bool success = true;

      /* Checkbox workarounds */
      config->mqtt_secure = false;
      config->mqtt_retain = false;

      for (auto i = 0; i < www->args(); ++i) {
        const String &name = www->argName(i);
        const String &value = www->arg(i);

        if (name.equals(F(PARAM_WIFI_SSID))) {
          SET_STR_PARAM(config->wifi_ssid, value.c_str());
        } else if (name.equals(F(PARAM_WIFI_PSWD))) {
          SET_STR_PARAM(config->wifi_pswd, value.c_str());
        } else if (name.equals(F(PARAM_MQTT_SERVER))) {
          SET_STR_PARAM(config->mqtt_server, value.c_str());
        } else if (name.equals(F(PARAM_MQTT_PORT))) {
          config->mqtt_port = value.toInt();
        } else if (name.equals(F(PARAM_MQTT_SECURE))) {
          config->mqtt_secure = value.equals(F("1"));
        } else if (name.equals(F(PARAM_MQTT_CLIENT))) {
          SET_STR_PARAM(config->mqtt_client, value.c_str());
        } else if (name.equals(F(PARAM_MQTT_USER))) {
          SET_STR_PARAM(config->mqtt_user, value.c_str());
        } else if (name.equals(F(PARAM_MQTT_PSWD))) {
          SET_STR_PARAM(config->mqtt_pswd, value.c_str());
        } else if (name.equals(F(PARAM_MQTT_QOS))) {
          config->mqtt_qos = value.toInt();
        } else if (name.equals(F(PARAM_MQTT_RETAIN))) {
          config->mqtt_retain = value.equals(F("1"));
        }
      }
      if (! config) {
        success = config.store();
        if (success) {
          Serial.println(F("Configuration successfully stored"));
        } else {
          Serial.println(F("Store configuration fail!"));
        }
      }
      page.print(F("<!DOCTYPE html>\n"
        "<html>\n"
        "<head>\n"
        "<title>HA Relay Configuration</title>\n"
        "<meta charset=\"utf-8\">\n"
        "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">\n"
        "<meta http-equiv=\"refresh\" content=\"3;URL=" ROOT_URL "\">\n"
        "<style>\n"
        "body{background-color:#eee"));
      if (! success) {
        page.print(F(";color:red"));
      }
      page.print(F("}\n"
        "</style>\n"
        "</head>\n"
        "<body>\n"));
      if (success) {
        page.print(F("Configuration sucessfully stored\n"));
      } else {
        page.print(F("Store configuration fail!\n"));
      }
      page.print(F("</body>\n"
        "</html>"));
      www->send_P(200, TEXT_HTML, page.c_str(), page.length());
    } else {
      www->send_P(405, TEXT_PLAIN, PSTR("Method not allowed!"));
    }
  } else {
    www->send_P(500, TEXT_PLAIN, PSTR("Internal server error!"));
  }
}

static void wwwWiFi() {
  StreamString page;

  if (page.reserve(1024)) {
    int8_t n;
    bool sta;
  
    sta = WiFi.getMode() == WIFI_STA;
    if (! sta)
      WiFi.enableSTA(true);
    n = WiFi.scanNetworks();
    page.print(F("{\"wifi\":["));
    if (n > 0) {
      for (int8_t i = 0; i < n; ++i) {
        if (i)
          page.print(',');
        page.print('"');
        escapeStream(page, WiFi.SSID(i).c_str());
        page.print('"');
      }
    }
    WiFi.scanDelete();
    page.print(F("]}"));
    www->send_P(200, TEXT_JSON, page.c_str(), page.length());
    if (! sta)
      WiFi.enableSTA(false);
  } else {
    www->send_P(500, TEXT_PLAIN, PSTR("Internal server error!"));
  }
}

static void wwwRestart() {
  www->sendHeader(F("Connection"), F("close"));
  www->send_P(200, TEXT_HTML, PSTR("<!DOCTYPE html>\n"
    "<html>\n"
    "<head>\n"
    "<title>Restart</title>\n"
    "<meta charset=\"utf-8\">\n"
    "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">\n"
    "<meta http-equiv=\"refresh\" content=\"5;URL=" ROOT_URL "\">\n"
    "<style>\n"
    "body{background-color:#eee}\n"
    "</style>\n"
    "</head>\n"
    "<body>\n"
    "Restarting...\n"
    "</body>\n"
    "</html>"));
  delay(500);
  Serial.println(F("Restarting..."));
  Serial.flush();
  ESP.restart();;
}

static bool captivePortal() {
  char ssid[sizeof(CP_SSID) + 6];
  DNSServer dns;

  snprintf_P(ssid, sizeof(ssid), PSTR(CP_SSID "%06X"), getUID());
  WiFi.mode(WIFI_AP);
  if (WiFi.softAP(ssid, F(CP_PSWD), CP_CHANNEL)) {
    led.setMode(CP_BLINK);
    Serial.print(F("Please connect to CP \""));
    Serial.print(ssid);
    Serial.print(F("\" with password \""));
    Serial.print(F(CP_PSWD));
    Serial.println('"');

    dns.setErrorReplyCode(DNSReplyCode::NoError);
    dns.start(53, F("*"), WiFi.softAPIP());

    www = new ESP8266WebServer();
    assert(www);
    www->onNotFound(wwwNotFound);
    www->on(F(ROOT_URL), wwwRoot);
    www->on(F(WIFI_URL), HTTP_GET, wwwWiFi);
    www->on(F(RESTART_URL), HTTP_GET, wwwRestart);
    www->begin();

    while (true) {
      dns.processNextRequest();
      www->handleClient();
      delay(1);
    }
  }
  return false;
}

void setup() {
  restarts = getRestartCount();
  setRestartCount(++restarts);

  Serial.begin(115200);
  Serial.println();

  led.begin(LED_PIN, LED_LEVEL);

  pinMode(RELAY_PIN, OUTPUT);
  digitalWrite(RELAY_PIN, ! RELAY_LEVEL);

  snprintf_P(uid, sizeof(uid), PSTR("%06X"), getUID());

  config.onClear([](config_t *cfg) {
#ifdef WIFI_SSID
    strlcpy_P(cfg->wifi_ssid, PSTR(WIFI_SSID), sizeof(cfg->wifi_ssid));
#endif
#ifdef WIFI_PSWD
    strlcpy_P(cfg->wifi_pswd, PSTR(WIFI_PSWD), sizeof(cfg->wifi_pswd));
#endif

#ifdef MQTT_SERVER
    strlcpy_P(cfg->mqtt_server, PSTR(MQTT_SERVER), sizeof(cfg->mqtt_server));
#endif
#ifdef MQTT_PORT
    cfg->mqtt_port = MQTT_PORT;
#else
    cfg->mqtt_port = 1883;
#endif
#ifdef MQTT_SECURE
    cfg->mqtt_secure = MQTT_SECURE;
#else
    cfg->mqtt_secure = false;
#endif
#ifdef MQTT_RETAIN
    cfg->mqtt_retain = MQTT_RETAIN;
#else
    cfg->mqtt_retain = true;
#endif
#ifdef MQTT_QOS
    cfg->mqtt_qos = MQTT_QOS;
#else
    cfg->mqtt_qos = 0;
#endif
    snprintf_P(cfg->mqtt_client, sizeof(cfg->mqtt_client), PSTR(UID_PREFIX "%06X"), getUID());
  });
  config.begin();

  WiFi.persistent(false);

  if ((restarts >= 3) || (! *config->wifi_ssid) || (! *config->mqtt_server) || (! *config->mqtt_client)) {
    restarts = 0;
    setRestartCount(restarts);
    if (! captivePortal()) {
      Serial.println(F("Captive portal fail!"));
      Serial.flush();
      ESP.restart();
    }
  }

  WiFi.mode(WIFI_STA);

  if (config->mqtt_secure) {
    tcp = new WiFiClientSecure();
    assert(tcp);
    ((WiFiClientSecure*)tcp)->setInsecure();
  } else {
    tcp = new WiFiClient();
    assert(tcp);
  }
  mqtt = new PubSubClient(*tcp);
  assert(mqtt);
  mqtt->setBufferSize(512);
  mqtt->setServer(config->mqtt_server, config->mqtt_port);
  mqtt->setCallback(mqttCallback);

  mqttCommandTopic = F("Relay/");
  mqttCommandTopic.concat(uid);
  mqttCommandTopic.concat(F("/switch"));
}

void loop() {
  if (restarts && (millis() > 5000)) { // 5 sec.
    restarts = 0;
    setRestartCount(restarts);
  }

  if (! WiFi.isConnected()) {
    constexpr uint32_t WIFI_RETRY_PERIOD = 15000; // 15 sec.

    static uint32_t lastTry = 0;

    if ((! lastTry) || (millis() - lastTry > WIFI_RETRY_PERIOD)) {
      if (wifiConnect())
        lastTry = 0;
      else
        lastTry = millis();
    }
  } else {
    constexpr uint32_t MQTT_RETRY_PERIOD = 5000; // 5 sec.

    static uint32_t lastTry = 0;

    if (! mqtt->connected()) {
      if ((! lastTry) || (millis() - lastTry > MQTT_RETRY_PERIOD)) {
        if (mqttConnect())
          lastTry = 0;
        else
          lastTry = millis();
      }
    } else {
      mqtt->loop();
    }
  }
  delay(1);
}
