#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <FastLED.h>
#include "driver/i2s.h"

// =====================
// WIFI PROPIO DEL ESP32
// =====================
const char* ap_ssid = "ESP32_LED_CONTROL";
const char* ap_password = "adrianalamejor";

WebServer server(80);

// =====================
// CONFIGURACION LEDS
// =====================
#define DATA_PIN 7
#define NUM_LEDS 16

CRGB leds[NUM_LEDS];

// =====================
// CONFIGURACION MICRO INMP441
// =====================
#define I2S_WS   8
#define I2S_SCK  9
#define I2S_SD   39

#define I2S_PORT I2S_NUM_0

// =====================
// VARIABLES DE CONTROL
// =====================
int colorIndex = 160;
int updateTime = 80;
int brightness = 25;

int noiseFloor = 3000;
int maxSound = 20000;
int smoothLevel = 0;

bool audioMode = true;
unsigned long lastUpdate = 0;

CRGB manualColor = CRGB::Blue;

// =====================
// COLORES FIJOS PARA MODO AUDIO
// =====================
CRGB ledColors[NUM_LEDS] = {
  CRGB::Green, CRGB::Green, CRGB::Green, CRGB::Green,
  CRGB::Yellow, CRGB::Yellow, CRGB::Yellow, CRGB::Yellow,
  CRGB::Orange, CRGB::Orange, CRGB::Orange, CRGB::Orange,
  CRGB::Red, CRGB::Red, CRGB::Red, CRGB::Red
};

// =====================
// UTILIDAD COLOR WEB
// =====================
String cssManualColor() {
  return "rgb(" + String(manualColor.r) + "," + String(manualColor.g) + "," + String(manualColor.b) + ")";
}

// =====================
// SETUP MICRO I2S
// =====================
void setupI2SMic() {
  i2s_config_t i2s_config = {};

  i2s_config.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX);
  i2s_config.sample_rate = 16000;
  i2s_config.bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT;
  i2s_config.channel_format = I2S_CHANNEL_FMT_ONLY_LEFT;
  i2s_config.communication_format = I2S_COMM_FORMAT_I2S;
  i2s_config.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
  i2s_config.dma_buf_count = 4;
  i2s_config.dma_buf_len = 256;
  i2s_config.use_apll = false;
  i2s_config.tx_desc_auto_clear = false;
  i2s_config.fixed_mclk = 0;

  i2s_pin_config_t pin_config = {};

  pin_config.bck_io_num = I2S_SCK;
  pin_config.ws_io_num = I2S_WS;
  pin_config.data_out_num = I2S_PIN_NO_CHANGE;
  pin_config.data_in_num = I2S_SD;

  i2s_driver_install(I2S_PORT, &i2s_config, 0, NULL);
  i2s_set_pin(I2S_PORT, &pin_config);
  i2s_zero_dma_buffer(I2S_PORT);
}

// =====================
// LEER NIVEL DE SONIDO
// =====================
int readSoundLevel() {
  int32_t samples[256];
  size_t bytesRead = 0;

  i2s_read(I2S_PORT, samples, sizeof(samples), &bytesRead, 10 / portTICK_PERIOD_MS);

  int samplesRead = bytesRead / sizeof(int32_t);

  if (samplesRead == 0) {
    return 0;
  }

  long long sum = 0;

  for (int i = 0; i < samplesRead; i++) {
    int32_t sample = samples[i] >> 14;
    sum += abs(sample);
  }

  int rawLevel = sum / samplesRead;
  int soundLevel = rawLevel - noiseFloor;

  if (soundLevel < 0) {
    soundLevel = 0;
  }

  Serial.print("Raw: ");
  Serial.print(rawLevel);
  Serial.print(" | Sonido real: ");
  Serial.println(soundLevel);

  return soundLevel;
}

// =====================
// MODO AUDIO
// =====================
void updateAudioMode() {
  int soundLevel = readSoundLevel();

  smoothLevel = (smoothLevel * 7 + soundLevel) / 8;

  int activeLeds = map(smoothLevel, 0, maxSound, 0, NUM_LEDS + 1);

  if (activeLeds < 0) activeLeds = 0;
  if (activeLeds > NUM_LEDS) activeLeds = NUM_LEDS;

  for (int i = 0; i < NUM_LEDS; i++) {
    if (i < activeLeds) {
      leds[i] = ledColors[i];
    } else {
      leds[i] = CRGB::Black;
    }
  }

  FastLED.show();
}

// =====================
// MODO MANUAL
// =====================
void updateManualMode() {
  for (int i = 0; i < NUM_LEDS; i++) {
    leds[i] = manualColor;
  }

  FastLED.show();
}

// =====================
// PAGINA WEB
// =====================
void handleRoot() {
  String modeText = audioMode ? "Audio reactivo" : "Color manual";
  String checkedAudio = audioMode ? "checked" : "";
  String checkedManual = !audioMode ? "checked" : "";
  String currentColor = cssManualColor();

  String html = R"====(
<!DOCTYPE html>
<html lang="es">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0">
  <title>Control LED</title>

  <style>
    * {
      box-sizing: border-box;
    }

    body {
      margin: 0;
      min-height: 100vh;
      font-family: "Segoe UI", Verdana, sans-serif;
      display: flex;
      justify-content: center;
      align-items: center;
      text-align: center;
      color: white;
      background:
        radial-gradient(circle at top left, rgba(0, 255, 160, 0.18), transparent 30%),
        radial-gradient(circle at bottom right, rgba(255, 80, 180, 0.18), transparent 32%),
        linear-gradient(135deg, #11112b, #1b1740, #090914);
      padding: 18px;
    }

    .page {
      width: 100%;
      max-width: 620px;
    }

    .card {
      background: rgba(255,255,255,0.12);
      border: 1px solid rgba(255,255,255,0.22);
      border-radius: 24px;
      padding: 24px;
      box-shadow: 0 18px 40px rgba(0,0,0,0.35);
    }

    h1 {
      margin: 0;
      font-size: 30px;
      color: #ffe15d;
      letter-spacing: 0.5px;
    }

    .subtitle {
      margin: 8px 0 18px 0;
      opacity: 0.82;
      font-size: 15px;
    }

    .mini-leds {
      display: flex;
      justify-content: center;
      gap: 8px;
      margin: 18px 0;
    }

    .mini-led {
      width: 15px;
      height: 15px;
      border-radius: 50%;
      box-shadow: 0 0 12px currentColor;
    }

    .l1 { background: #00ff84; color: #00ff84; }
    .l2 { background: #ffe600; color: #ffe600; }
    .l3 { background: #ff8c00; color: #ff8c00; }
    .l4 { background: #ff1744; color: #ff1744; }
    .l5 { background: #00ccff; color: #00ccff; }

    .status {
      display: flex;
      justify-content: center;
      gap: 8px;
      flex-wrap: wrap;
      margin-bottom: 16px;
    }

    .pill {
      background: rgba(0,0,0,0.22);
      padding: 7px 12px;
      border-radius: 999px;
      font-size: 13px;
      border: 1px solid rgba(255,255,255,0.12);
    }

    .section {
      background: rgba(0,0,0,0.18);
      border-radius: 18px;
      padding: 16px;
      margin-top: 14px;
    }

    .section-title {
      font-weight: 700;
      color: #ffe15d;
      margin-bottom: 10px;
      font-size: 17px;
    }

    label {
      display: block;
      margin-top: 8px;
      font-weight: 600;
      font-size: 14px;
    }

    input[type=number] {
      width: 105px;
      padding: 9px;
      margin: 7px;
      border-radius: 10px;
      border: none;
      text-align: center;
      font-size: 15px;
    }

    input[type=radio] {
      margin: 8px;
      transform: scale(1.1);
    }

    input[type=submit] {
      padding: 9px 16px;
      border: none;
      border-radius: 999px;
      background: #ffe15d;
      color: #151525;
      font-weight: 800;
      cursor: pointer;
      margin: 8px;
    }

    input[type=submit]:hover {
      background: #ff9f1c;
    }

    .color-preview {
      width: 60px;
      height: 60px;
      margin: 10px auto;
      border-radius: 50%;
      background: %CURRENT_COLOR%;
      border: 3px solid white;
      box-shadow: 0 0 20px %CURRENT_COLOR%;
    }

    .footer {
      margin-top: 14px;
      font-size: 13px;
      opacity: 0.75;
    }

    @media (max-width: 560px) {
      .card {
        padding: 18px;
      }

      h1 {
        font-size: 25px;
      }
    }
  </style>

  <script>
    function updateColor() {
      let v = document.getElementById("colorInput").value;
      let h = Math.round(v * 360 / 255);
      document.getElementById("preview").style.background = "hsl(" + h + ",100%,50%)";
      document.getElementById("preview").style.boxShadow = "0 0 20px hsl(" + h + ",100%,50%)";
    }
  </script>
</head>

<body>
  <div class="page">
    <div class="card">
      <h1>Control LED</h1>
      <div class="subtitle">ESP32-S3 · Micro INMP441 · 16 LEDs</div>

      <div class="mini-leds">
        <span class="mini-led l1"></span>
        <span class="mini-led l2"></span>
        <span class="mini-led l3"></span>
        <span class="mini-led l4"></span>
        <span class="mini-led l5"></span>
      </div>

      <div class="status">
        <div class="pill">Modo: <b>%MODE_TEXT%</b></div>
        <div class="pill">IP: <b>192.168.4.1</b></div>
      </div>

      <div class="section">
        <form action="/setMode">
          <div class="section-title">Modo</div>
          <input type="radio" name="m" value="audio" %CHECKED_AUDIO%> Audio reactivo
          <br>
          <input type="radio" name="m" value="manual" %CHECKED_MANUAL%> Color manual
          <br>
          <input type="submit" value="Cambiar">
        </form>
      </div>

      <div class="section">
        <form action="/setColor">
          <div class="section-title">Color manual</div>
          <label>Color 0-255</label>
          <input type="number" id="colorInput" name="c" min="0" max="255" value="%COLOR_INDEX%" onchange="updateColor()">
          <input type="submit" value="Aplicar">
          <div id="preview" class="color-preview"></div>
        </form>
      </div>

      <div class="section">
        <form action="/setSettings">
          <div class="section-title">Ajustes</div>

          <label>Velocidad ms</label>
          <input type="number" name="t" min="10" max="2000" value="%UPDATE_TIME%">

          <label>Brillo 1-255</label>
          <input type="number" name="b" min="1" max="255" value="%BRIGHTNESS%">

          <br>
          <input type="submit" value="Guardar ajustes">
        </form>
      </div>

      <div class="footer">
        En modo Audio, los LEDs reaccionan al sonido. En modo Manual, eliges el color.
      </div>
    </div>
  </div>
</body>
</html>
)====";

  html.replace("%MODE_TEXT%", modeText);
  html.replace("%CHECKED_AUDIO%", checkedAudio);
  html.replace("%CHECKED_MANUAL%", checkedManual);
  html.replace("%COLOR_INDEX%", String(colorIndex));
  html.replace("%UPDATE_TIME%", String(updateTime));
  html.replace("%BRIGHTNESS%", String(brightness));
  html.replace("%CURRENT_COLOR%", currentColor);

  server.send(200, "text/html; charset=UTF-8", html);
}

// =====================
// HANDLERS WEB
// =====================
void handleSetColor() {
  if (server.hasArg("c")) {
    colorIndex = server.arg("c").toInt();

    if (colorIndex < 0) colorIndex = 0;
    if (colorIndex > 255) colorIndex = 255;

    manualColor = CHSV(colorIndex, 255, 255);
    audioMode = false;
  }

  server.sendHeader("Location", "/");
  server.send(303);
}

void handleSetSettings() {
  if (server.hasArg("t")) {
    updateTime = server.arg("t").toInt();

    if (updateTime < 10) updateTime = 10;
    if (updateTime > 2000) updateTime = 2000;
  }

  if (server.hasArg("b")) {
    brightness = server.arg("b").toInt();

    if (brightness < 1) brightness = 1;
    if (brightness > 255) brightness = 255;

    FastLED.setBrightness(brightness);
  }

  server.sendHeader("Location", "/");
  server.send(303);
}

void handleSetMode() {
  if (server.hasArg("m")) {
    String mode = server.arg("m");

    if (mode == "audio") {
      audioMode = true;
    }

    if (mode == "manual") {
      audioMode = false;
    }
  }

  server.sendHeader("Location", "/");
  server.send(303);
}

// =====================
// SETUP
// =====================
void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println("Iniciando sistema LED + Web + Micro...");

  FastLED.addLeds<NEOPIXEL, DATA_PIN>(leds, NUM_LEDS);
  FastLED.setBrightness(brightness);
  FastLED.clear();
  FastLED.show();

  setupI2SMic();

  WiFi.mode(WIFI_AP);
  WiFi.softAP(ap_ssid, ap_password);

  Serial.println();
  Serial.println("=================================");
  Serial.println("WIFI PROPIO CREADO");
  Serial.print("Nombre WiFi: ");
  Serial.println(ap_ssid);
  Serial.print("Contrasena: ");
  Serial.println(ap_password);
  Serial.print("Entra a: http://");
  Serial.println(WiFi.softAPIP());
  Serial.println("=================================");

  server.on("/", handleRoot);
  server.on("/setColor", handleSetColor);
  server.on("/setSettings", handleSetSettings);
  server.on("/setMode", handleSetMode);

  server.begin();

  Serial.println("Servidor web iniciado");
}

// =====================
// LOOP
// =====================
void loop() {
  server.handleClient();

  unsigned long now = millis();

  if (now - lastUpdate >= updateTime) {
    lastUpdate = now;

    if (audioMode) {
      updateAudioMode();
    } else {
      updateManualMode();
    }
  }
}