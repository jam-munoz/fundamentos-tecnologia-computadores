
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include "driver/gpio.h"

// Sensores
const int pinAnalog1 = 5;    // LDR
const int pinAnalog2 = 17;   // NTC

// LED RGB direccionable
#define LED_RGB 38

// Wi-Fi
const char* ssid = "MuseoESP32";
const char* password = "sensor123";

WebServer server(80);

// Mediciones
int Medida_LDR = 0;
int Medida_NTC = 0;
float temperatura = 0;
float lux = 0;

unsigned long ultimaLectura = 0;

// Prototipos
void actualizarLED();
void color(uint8_t verde, uint8_t rojo, uint8_t azul);
void envia_uno();
void envia_cero();

// --------------------------------------------------
// Pagina web
// --------------------------------------------------

void handleRoot() {
  String html = "<!DOCTYPE html><html><head>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1'>";
  html += "<meta charset='UTF-8'><title>Monitor ESP32</title></head>";
  html += "<body style='font-family:Arial;margin:30px'>";
  html += "<h1>Monitor Ambiental</h1>";
  html += "<p>Temperatura: <span id='t'>--</span> &deg;C</p>";
  html += "<p>Iluminacion: <span id='l'>--</span> lux</p>";
  html += "<p>NTC: <span id='n'>--</span></p>";
  html += "<p>LDR: <span id='a'>--</span></p>";
  html += "<script>";
  html += "async function actualizar(){";
  html += "try{let r=await fetch('/data');let d=await r.json();";
  html += "document.getElementById('t').textContent=d.t.toFixed(1);";
  html += "document.getElementById('l').textContent=d.l.toFixed(0);";
  html += "document.getElementById('n').textContent=d.n;";
  html += "document.getElementById('a').textContent=d.a;";
  html += "}catch(e){}";
  html += "}";
  html += "actualizar();setInterval(actualizar,2000);";
  html += "</script></body></html>";

  server.send(200, "text/html; charset=utf-8", html);
}

// --------------------------------------------------
// Datos para la pagina web
// --------------------------------------------------

void handleData() {
  String json = "{\"t\":" + String(temperatura, 2);
  json += ",\"l\":" + String(lux, 2);
  json += ",\"n\":" + String(Medida_NTC);
  json += ",\"a\":" + String(Medida_LDR) + "}";

  server.send(200, "application/json", json);
}

// --------------------------------------------------
// Configuracion
// --------------------------------------------------

void setup() {
  Serial.begin(115200);

  // Configurar GPIO del LED RGB
  gpio_config_t conf = {};
  conf.pin_bit_mask = (1ULL << LED_RGB);
  conf.mode = GPIO_MODE_OUTPUT;
  conf.pull_up_en = GPIO_PULLUP_DISABLE;
  conf.pull_down_en = GPIO_PULLDOWN_DISABLE;
  conf.intr_type = GPIO_INTR_DISABLE;

  gpio_config(&conf);
  gpio_set_level((gpio_num_t)LED_RGB, 0);

  // Crear red Wi-Fi
  WiFi.mode(WIFI_AP);
  WiFi.softAP(ssid, password);

  Serial.print("Conectate a MuseoESP32. Abri: http://");
  Serial.println(WiFi.softAPIP());

  // Iniciar servidor web
  server.on("/", HTTP_GET, handleRoot);
  server.on("/data", HTTP_GET, handleData);
  server.begin();

  // Primera lectura
  Medida_LDR = analogRead(pinAnalog1);
  Medida_NTC = analogRead(pinAnalog2);

  temperatura = 78.733 - 0.029333 * Medida_NTC;
  lux = 12536.1 - 5.2174 * Medida_LDR;

  if (lux < 0) lux = 0;

  actualizarLED();
}

// --------------------------------------------------
// Bucle principal
// --------------------------------------------------

void loop() {
  server.handleClient();

  if (millis() - ultimaLectura >= 500) {
    ultimaLectura = millis();

    Medida_LDR = analogRead(pinAnalog1);
    Medida_NTC = analogRead(pinAnalog2);

    // Calcular temperatura
    temperatura = 78.733 - 0.029333 * Medida_NTC;

    // Calcular iluminacion aproximada
    lux = 12536.1 - 5.2174 * Medida_LDR;
    if (lux < 0) lux = 0;

    // Actualizar color del LED
    actualizarLED();

    Serial.print("Temperatura: ");
    Serial.print(temperatura, 1);
    Serial.print(" C | Luz: ");
    Serial.print(lux, 0);
    Serial.println(" lux");
  }
}

// --------------------------------------------------
// Color segun temperatura y brillo segun iluminacion
// --------------------------------------------------


void actualizarLED() {
  // Temperatura calculada desde la lectura ADC del NTC
  float temperatura = 78.733 - 0.029333 * Medida_NTC;

  // Brillo directamente desde el ADC del LDR
  // ADC 2403 = oscuro; ADC 678 = iluminacion maxima
  float brillo = (2403.0 - Medida_LDR) / 1725.0;
  brillo = constrain(brillo, 0.0, 1.0);

  // Calcular el color exclusivamente con la temperatura
  float t = (temperatura - 22.0) / 12.0;
  t = constrain(t, 0.0, 1.0);

  uint8_t rojo = (uint8_t)(255.0 * t);
  uint8_t verde = 0;
  uint8_t azul = (uint8_t)(255.0 * (1.0 - t));

  // Aplicar el brillo exclusivamente con la luz
  rojo  = (uint8_t)(rojo * brillo);
  verde = (uint8_t)(verde * brillo);
  azul  = (uint8_t)(azul * brillo);

  // Mantener el protocolo GRB de la ruleta
  color(verde, rojo, azul);
}


void color(uint8_t verde, uint8_t rojo, uint8_t azul) {
  // Canal verde
  for (int i = 0; i < 8; i++) {
    if ((verde >> (7 - i)) & 1) envia_uno();
    else envia_cero();
  }

  // Canal rojo
  for (int i = 0; i < 8; i++) {
    if ((rojo >> (7 - i)) & 1) envia_uno();
    else envia_cero();
  }

  // Canal azul
  for (int i = 0; i < 8; i++) {
    if ((azul >> (7 - i)) & 1) envia_uno();
    else envia_cero();
  }

  delayMicroseconds(80);
}

// --------------------------------------------------
// Envio de bit 0
// --------------------------------------------------

void envia_cero() {
  gpio_set_level((gpio_num_t)LED_RGB, 1);
  gpio_set_level((gpio_num_t)LED_RGB, 0);
  gpio_set_level((gpio_num_t)LED_RGB, 0);
  gpio_set_level((gpio_num_t)LED_RGB, 0);
}

// --------------------------------------------------
// Envio de bit 1
// --------------------------------------------------

void envia_uno() {
  gpio_set_level((gpio_num_t)LED_RGB, 1);
  gpio_set_level((gpio_num_t)LED_RGB, 1);
  gpio_set_level((gpio_num_t)LED_RGB, 1);
  gpio_set_level((gpio_num_t)LED_RGB, 0);
  gpio_set_level((gpio_num_t)LED_RGB, 0);
}
