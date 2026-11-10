#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include "driver/gpio.h"

// ---------- Pines ----------
const int pinNTC = 6;           // NTC (ADC1_CH5)

#define LED_RGB     38          // LED RGB direccionable (WS2812)
#define RELAY_FAN   1           // Relay ventilador (enfriar)
#define RELAY_HEAT  2           // Relay resistencia (calentar)

// Ajusta segun tu modulo: algunos relays son activos en LOW
#define RELAY_ON    HIGH
#define RELAY_OFF   LOW

// ---------- Wi-Fi ----------
const char *ssid     = "grupo2esp";
const char *password = "ehu12345";   // 8+ caracteres obligatorio en WPA2

WebServer server(80);

// ---------- Modo de operacion ----------
enum Modo { MODO_AUTO, MODO_FAN, MODO_HEAT, MODO_OFF };
Modo modoActual = MODO_AUTO;

// ---------- Mediciones y estado ----------
int   Medida_NTC  = 0;
float temperatura = 0.0f;
float tempMax     = -999.0f;
float tempMin     =  999.0f;

bool ventiladorOn   = false;
bool resistenciaOn  = false;

unsigned long ultimaLectura = 0;

// ---------- Umbrales con histeresis ----------
const float T_FAN_ON   = 30.0f;
const float T_FAN_OFF  = 28.0f;
const float T_HEAT_ON  = 20.0f;
const float T_HEAT_OFF = 22.0f;

// ---------- Prototipos ----------
void actualizarLED();
void color(uint8_t verde, uint8_t rojo, uint8_t azul);
void envia_uno();
void envia_cero();
void controlarActuadores();
void handleSet();
void handleReset();
String nombreModo();

// --------------------------------------------------
// Pagina web
// --------------------------------------------------
void handleRoot() {
  String html = R"rawliteral(<!DOCTYPE html>
<html lang="es">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Monitor ESP32</title>
<style>
  * { box-sizing: border-box; }
  body {
    margin: 0;
    min-height: 100vh;
    font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, sans-serif;
    background: linear-gradient(135deg, #667eea 0%, #764ba2 100%);
    display: flex;
    align-items: center;
    justify-content: center;
    padding: 20px;
    color: #1f2937;
  }
  .card {
    background: #fff;
    border-radius: 20px;
    padding: 30px;
    max-width: 480px;
    width: 100%;
    box-shadow: 0 20px 60px rgba(0,0,0,0.3);
  }
  h1 {
    margin: 0 0 10px 0;
    font-size: 1.4rem;
    text-align: center;
    color: #1f2937;
    font-weight: 700;
  }
  .temp { text-align: center; margin: 15px 0 25px; }
  .temp .value {
    font-size: 4.5rem;
    font-weight: 800;
    background: linear-gradient(135deg, #667eea, #764ba2);
    -webkit-background-clip: text;
    -webkit-text-fill-color: transparent;
    background-clip: text;
    line-height: 1;
  }
  .temp .unit { font-size: 1.5rem; color: #6b7280; font-weight: 600; }
  .info {
    display: grid;
    grid-template-columns: 1fr 1fr;
    gap: 10px;
    margin: 20px 0;
  }
  .info .item {
    background: #f3f4f6;
    padding: 14px 10px;
    border-radius: 14px;
    text-align: center;
  }
  .info .label {
    font-size: 0.7rem;
    text-transform: uppercase;
    color: #6b7280;
    letter-spacing: 0.7px;
    margin-bottom: 6px;
    font-weight: 600;
  }
  .info .val { font-size: 1.1rem; font-weight: 700; color: #1f2937; }
  .val.tmax { color: #ef4444; }
  .val.tmin { color: #3b82f6; }
  .badge {
    display: inline-block;
    padding: 5px 14px;
    border-radius: 20px;
    font-size: 0.85rem;
    font-weight: 700;
    letter-spacing: 0.5px;
  }
  .badge.ok   { background: #d1fae5; color: #065f46; }
  .badge.cold { background: #dbeafe; color: #1e40af; }
  .badge.hot  { background: #fee2e2; color: #991b1b; }
  .badge.on   { background: #10b981; color: #fff; }
  .badge.off  { background: #e5e7eb; color: #6b7280; }
  .buttons {
    display: grid;
    grid-template-columns: 1fr 1fr;
    gap: 12px;
    margin-top: 10px;
  }
  .buttons button {
    padding: 18px 10px;
    border: none;
    border-radius: 14px;
    font-size: 1rem;
    font-weight: 700;
    cursor: pointer;
    transition: transform 0.15s, box-shadow 0.15s, outline 0.15s;
    color: #fff;
    box-shadow: 0 4px 12px rgba(0,0,0,0.15);
    font-family: inherit;
  }
  .buttons button:hover  { transform: translateY(-2px); box-shadow: 0 6px 16px rgba(0,0,0,0.25); }
  .buttons button:active { transform: translateY(0); }
  .btn-auto { background: #10b981; }
  .btn-fan  { background: #3b82f6; }
  .btn-heat { background: #ef4444; }
  .btn-off  { background: #6b7280; }
  .buttons button.active {
    outline: 3px solid #1f2937;
    outline-offset: 3px;
  }
  .btn-reset {
    background: transparent;
    border: 1px solid #d1d5db;
    color: #6b7280;
    padding: 8px 18px;
    border-radius: 20px;
    font-size: 0.8rem;
    font-weight: 600;
    cursor: pointer;
    font-family: inherit;
    transition: all 0.15s;
  }
  .btn-reset:hover { background: #f3f4f6; color: #1f2937; }
</style>
</head>
<body>
  <div class="card">
    <h1>Monitor de Temperatura</h1>
    <div class="temp">
      <span class="value" id="t">--</span><span class="unit"> °C</span>
    </div>
    <div class="info">
      <div class="item">
        <div class="label">Estado</div>
        <div class="val"><span class="badge off" id="e">--</span></div>
      </div>
      <div class="item">
        <div class="label">NTC (ADC)</div>
        <div class="val" id="n">--</div>
      </div>
      <div class="item">
        <div class="label">Ventilador</div>
        <div class="val"><span class="badge off" id="v">--</span></div>
      </div>
      <div class="item">
        <div class="label">Resistencia</div>
        <div class="val"><span class="badge off" id="r">--</span></div>
      </div>
      <div class="item">
        <div class="label">Máx</div>
        <div class="val tmax"><span id="tmax">--</span> °C</div>
      </div>
      <div class="item">
        <div class="label">Mín</div>
        <div class="val tmin"><span id="tmin">--</span> °C</div>
      </div>
    </div>
    <div style="text-align: center; margin: 10px 0 20px;">
      <button class="btn-reset" onclick="resetear()">↺ Resetear máx/mín</button>
    </div>
    <div class="buttons">
      <button class="btn-auto" onclick="modo('auto')">Auto</button>
      <button class="btn-off"  onclick="modo('off')">Apagar</button>
      <button class="btn-fan"  onclick="modo('fan')">Forzar ventilador</button>
      <button class="btn-heat" onclick="modo('heat')">Forzar resistencia</button>
    </div>
  </div>
  <script>
    function setBadge(id, on, txtOn, txtOff) {
      var el = document.getElementById(id);
      el.textContent = on ? txtOn : txtOff;
      el.className = 'badge ' + (on ? 'on' : 'off');
    }
    function setEstado(id, val) {
      var el = document.getElementById(id);
      el.textContent = val;
      var cls = 'off';
      if (val === 'OK') cls = 'ok';
      else if (val === 'ENFRIANDO') cls = 'cold';
      else if (val === 'CALENTANDO') cls = 'hot';
      el.className = 'badge ' + cls;
    }
    function updateActiveButton(modo) {
      var map = { 'AUTO': 'auto', 'MANUAL-VENT': 'fan', 'MANUAL-RES': 'heat', 'FORZADO-OFF': 'off' };
      document.querySelectorAll('.buttons button').forEach(function(b){ b.classList.remove('active'); });
      var cls = '.btn-' + (map[modo] || '');
      var el = document.querySelector(cls);
      if (el) el.classList.add('active');
    }
    async function actualizar() {
      try {
        var r = await fetch('/data');
        var d = await r.json();
        document.getElementById('t').textContent = d.t.toFixed(1);
        document.getElementById('n').textContent = d.n;
        setEstado('e', d.estado);
        setBadge('v', d.fan, 'ON', 'OFF');
        setBadge('r', d.heat, 'ON', 'OFF');
        document.getElementById('tmax').textContent = d.tmax.toFixed(1);
        document.getElementById('tmin').textContent = d.tmin.toFixed(1);
        updateActiveButton(d.modo);
      } catch(e) { console.error(e); }
    }
    async function modo(m) {
      try { await fetch('/set?mode=' + m); actualizar(); } catch(e) { console.error(e); }
    }
    async function resetear() {
      try { await fetch('/reset'); actualizar(); } catch(e) { console.error(e); }
    }
    actualizar(); setInterval(actualizar, 2000);
  </script>
</body>
</html>)rawliteral";

  server.send(200, "text/html; charset=utf-8", html);
}

// --------------------------------------------------
// Datos JSON
// --------------------------------------------------
void handleData() {
  const char* estado = "OK";
  if (ventiladorOn && !resistenciaOn)       estado = "ENFRIANDO";
  else if (resistenciaOn && !ventiladorOn)  estado = "CALENTANDO";

  String json = "{";
  json += "\"t\":"    + String(temperatura, 2);
  json += ",\"n\":"   + String(Medida_NTC);
  json += ",\"fan\":"  + String(ventiladorOn  ? "true" : "false");
  json += ",\"heat\":" + String(resistenciaOn ? "true" : "false");
  json += ",\"estado\":\"" + String(estado) + "\"";
  json += ",\"modo\":\"" + nombreModo() + "\"";
  json += ",\"tmax\":" + String(tempMax, 2);
  json += ",\"tmin\":" + String(tempMin, 2);
  json += "}";
  server.send(200, "application/json", json);
}

// --------------------------------------------------
// Cambio de modo desde la web
// --------------------------------------------------
void handleSet() {
  String m = server.arg("mode");
  if      (m == "auto") modoActual = MODO_AUTO;
  else if (m == "fan")  modoActual = MODO_FAN;
  else if (m == "heat") modoActual = MODO_HEAT;
  else if (m == "off")  modoActual = MODO_OFF;
  else { server.send(400, "text/plain", "modo invalido"); return; }

  controlarActuadores();
  actualizarLED();
  server.send(200, "application/json", "{\"ok\":true}");
}

// --------------------------------------------------
// Reset del record de temperatura
// --------------------------------------------------
void handleReset() {
  tempMax = temperatura;
  tempMin = temperatura;
  server.send(200, "application/json", "{\"ok\":true}");
}

String nombreModo() {
  switch (modoActual) {
    case MODO_AUTO: return "AUTO";
    case MODO_FAN:  return "MANUAL-VENT";
    case MODO_HEAT: return "MANUAL-RES";
    case MODO_OFF:  return "FORZADO-OFF";
  }
  return "?";
}

// --------------------------------------------------
// Setup
// --------------------------------------------------
void setup() {
  Serial.begin(115200);

  // Relays: apagados al arrancar
  pinMode(RELAY_FAN,  OUTPUT);
  pinMode(RELAY_HEAT, OUTPUT);
  digitalWrite(RELAY_FAN,  RELAY_OFF);
  digitalWrite(RELAY_HEAT, RELAY_OFF);

  // LED RGB
  gpio_config_t conf = {};
  conf.pin_bit_mask  = (1ULL << LED_RGB);
  conf.mode          = GPIO_MODE_OUTPUT;
  conf.pull_up_en    = GPIO_PULLUP_DISABLE;
  conf.pull_down_en  = GPIO_PULLDOWN_DISABLE;
  conf.intr_type     = GPIO_INTR_DISABLE;
  gpio_config(&conf);
  gpio_set_level((gpio_num_t)LED_RGB, 0);

  // Wi-Fi
  WiFi.mode(WIFI_AP);
  if (!WiFi.softAP(ssid, password)) {
    Serial.println("ERROR: softAP fallo");
    while (true) delay(1000);
  }
  Serial.print("Conectate a "); Serial.print(ssid);
  Serial.print(". Abri: http://"); Serial.println(WiFi.softAPIP());

  // Servidor
  server.on("/",      HTTP_GET, handleRoot);
  server.on("/data",  HTTP_GET, handleData);
  server.on("/set",   HTTP_GET, handleSet);
  server.on("/reset", HTTP_GET, handleReset);
  server.begin();

  // Primera lectura
  Medida_NTC  = analogRead(pinNTC);
  temperatura = 78.733f - 0.029333f * Medida_NTC;
  tempMax = temperatura;
  tempMin = temperatura;

  controlarActuadores();
  actualizarLED();
}

// --------------------------------------------------
// Loop
// --------------------------------------------------
void loop() {
  server.handleClient();

  if (millis() - ultimaLectura >= 500) {
    ultimaLectura = millis();

    Medida_NTC  = analogRead(pinNTC);
    temperatura = 78.733f - 0.029333f * Medida_NTC;

    if (temperatura > tempMax) tempMax = temperatura;
    if (temperatura < tempMin) tempMin = temperatura;

    controlarActuadores();
    actualizarLED();

    Serial.print("ADC="); Serial.print(Medida_NTC);
    Serial.print("  T=");  Serial.print(temperatura, 1);
    Serial.print(" C  fan="); Serial.print(ventiladorOn);
    Serial.print("  heat=");  Serial.print(resistenciaOn);
    Serial.print("  modo=");  Serial.println(nombreModo());
  }
}

// --------------------------------------------------
// Logica de actuadores: modo manual manda, auto usa histeresis
// --------------------------------------------------
void controlarActuadores() {
  // Modos manuales
  if (modoActual == MODO_FAN) {
    digitalWrite(RELAY_FAN,  RELAY_ON);
    digitalWrite(RELAY_HEAT, RELAY_OFF);
    ventiladorOn  = true;
    resistenciaOn = false;
    return;
  }
  if (modoActual == MODO_HEAT) {
    digitalWrite(RELAY_FAN,  RELAY_OFF);
    digitalWrite(RELAY_HEAT, RELAY_ON);
    ventiladorOn  = false;
    resistenciaOn = true;
    return;
  }
  if (modoActual == MODO_OFF) {
    digitalWrite(RELAY_FAN,  RELAY_OFF);
    digitalWrite(RELAY_HEAT, RELAY_OFF);
    ventiladorOn  = false;
    resistenciaOn = false;
    return;
  }

  // MODO_AUTO: histeresis original
  if (!ventiladorOn && temperatura >= T_FAN_ON) {
    ventiladorOn = true;
    digitalWrite(RELAY_FAN, RELAY_ON);
  } else if (ventiladorOn && temperatura <= T_FAN_OFF) {
    ventiladorOn = false;
    digitalWrite(RELAY_FAN, RELAY_OFF);
  }

  if (!resistenciaOn && temperatura <= T_HEAT_ON) {
    resistenciaOn = true;
    digitalWrite(RELAY_HEAT, RELAY_ON);
  } else if (resistenciaOn && temperatura >= T_HEAT_OFF) {
    resistenciaOn = false;
    digitalWrite(RELAY_HEAT, RELAY_OFF);
  }

  if (ventiladorOn && resistenciaOn) {
    ventiladorOn  = false;
    resistenciaOn = false;
    digitalWrite(RELAY_FAN,  RELAY_OFF);
    digitalWrite(RELAY_HEAT, RELAY_OFF);
  }
}

// --------------------------------------------------
// LED segun estado (apagado en FORZADO-OFF)
// --------------------------------------------------
void actualizarLED() {
  if (modoActual == MODO_OFF) {
    color(0, 0, 0);
    return;
  }

  uint8_t rojo, verde, azul;
  if (resistenciaOn) {
    rojo = 255; verde = 0; azul = 0;   // calentando -> rojo
  } else if (ventiladorOn) {
    rojo = 0; verde = 0; azul = 255;   // enfriando  -> azul
  } else {
    rojo = 0; verde = 255; azul = 0;   // ok         -> verde
  }
  color(verde, rojo, azul);   // protocolo GRB
}

// --------------------------------------------------
// Driver WS2812 (bit-bang)
// --------------------------------------------------
void color(uint8_t verde, uint8_t rojo, uint8_t azul) {
  for (int i = 0; i < 8; i++) ((verde >> (7 - i)) & 1) ? envia_uno() : envia_cero();
  for (int i = 0; i < 8; i++) ((rojo  >> (7 - i)) & 1) ? envia_uno() : envia_cero();
  for (int i = 0; i < 8; i++) ((azul  >> (7 - i)) & 1) ? envia_uno() : envia_cero();
  delayMicroseconds(80);
}

void envia_cero() {
  gpio_set_level((gpio_num_t)LED_RGB, 1);
  gpio_set_level((gpio_num_t)LED_RGB, 0);
  gpio_set_level((gpio_num_t)LED_RGB, 0);
  gpio_set_level((gpio_num_t)LED_RGB, 0);
}

void envia_uno() {
  gpio_set_level((gpio_num_t)LED_RGB, 1);
  gpio_set_level((gpio_num_t)LED_RGB, 1);
  gpio_set_level((gpio_num_t)LED_RGB, 1);
  gpio_set_level((gpio_num_t)LED_RGB, 0);
  gpio_set_level((gpio_num_t)LED_RGB, 0);
}