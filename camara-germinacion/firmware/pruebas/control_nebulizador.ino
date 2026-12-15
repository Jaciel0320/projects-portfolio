// =============================================================
// Control de humedad: nebulizador con histeresis (ON/OFF)
// Sensor: BME280 (I2C, 0x76)   Actuador: nebulizador 5 V
//
// Conexion:
//   BME280:  VCC -> 3V3, GND -> GND, SDA -> 21, SCL -> 22
//   Modulo D4184 N.2 (alimentado a 5 V):
//     V+    -> 5 V del LM2596  y  + del nebulizador
//     V-    -> GND comun
//     LO1   -> - del nebulizador
//     PWM1  -> ESP32 pin 16
//     GND   -> GND del ESP32 (lado de control)
//
// Monitor Serie a 115200 baudios, con "Nueva linea".
// Comandos:
//   auto  -> control automatico por humedad (por defecto)
//   on    -> nebulizador encendido manual
//   off   -> nebulizador apagado manual
//
// Requiere: Adafruit BME280 Library (+ Adafruit Unified Sensor)
// =============================================================

#include <Wire.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BME280.h>

// ---------- Pines ----------
const int PIN_SDA  = 21;
const int PIN_SCL  = 22;
const int PIN_NEBU = 16;

// ---------- Histeresis de humedad (%) ----------
const float HR_ENCENDER = 85.0;   // por debajo de esto, enciende
const float HR_APAGAR   = 92.0;   // por encima de esto, apaga

// ---------- Tiempos ----------
const unsigned long INTERVALO_LECTURA_MS = 2000;   // leer cada 2 s
const unsigned long TIEMPO_MIN_CAMBIO_MS = 10000;  // minimo 10 s entre cambios

Adafruit_BME280 bme;
bool okBME = false;

enum Modo { AUTO, MANUAL_ON, MANUAL_OFF };
Modo modo = AUTO;

bool nebuEncendido = false;
unsigned long ultimoCambio = 0;
unsigned long ultimaLectura = 0;

void fijarNebulizador(bool encender) {
  if (encender == nebuEncendido) return;          // sin cambio
  nebuEncendido = encender;
  digitalWrite(PIN_NEBU, encender ? HIGH : LOW);
  ultimoCambio = millis();
  Serial.println(encender ? ">> Nebulizador ENCENDIDO" : ">> Nebulizador APAGADO");
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  pinMode(PIN_NEBU, OUTPUT);
  digitalWrite(PIN_NEBU, LOW);                    // arranca APAGADO

  Wire.begin(PIN_SDA, PIN_SCL);
  okBME = bme.begin(0x76, &Wire);
  if (!okBME) {
    Serial.println("BME280 no encontrado. Sin sensor, el modo AUTO queda apagado.");
  }

  Serial.println("\nControl de humedad con histeresis");
  Serial.print("Enciende bajo "); Serial.print(HR_ENCENDER, 0);
  Serial.print(" %, apaga sobre "); Serial.print(HR_APAGAR, 0); Serial.println(" %");
  Serial.println("Comandos: auto / on / off\n");
}

void loop() {
  // ---------- Comandos del Monitor Serie ----------
  if (Serial.available()) {
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();
    cmd.toLowerCase();
    if (cmd == "auto")      { modo = AUTO;       Serial.println("Modo: AUTO"); }
    else if (cmd == "on")   { modo = MANUAL_ON;  Serial.println("Modo: MANUAL ON");  fijarNebulizador(true); }
    else if (cmd == "off")  { modo = MANUAL_OFF; Serial.println("Modo: MANUAL OFF"); fijarNebulizador(false); }
  }

  // ---------- Lectura y control ----------
  if (millis() - ultimaLectura < INTERVALO_LECTURA_MS) return;
  ultimaLectura = millis();

  float t  = NAN;
  float hr = NAN;
  if (okBME) {
    t  = bme.readTemperature();
    hr = bme.readHumidity();
  }

  if (modo == AUTO) {
    bool puedeCambiar = (millis() - ultimoCambio) >= TIEMPO_MIN_CAMBIO_MS;

    if (!okBME || isnan(hr)) {
      fijarNebulizador(false);                    // sin dato: por seguridad, apagado
    } else if (puedeCambiar) {
      if (hr < HR_ENCENDER)      fijarNebulizador(true);
      else if (hr > HR_APAGAR)   fijarNebulizador(false);
      // entre los dos limites: no cambia (banda de histeresis)
    }
  }

  // ---------- Reporte ----------
  Serial.print("T aire: ");
  Serial.print(t, 2);
  Serial.print(" C   HR: ");
  Serial.print(hr, 1);
  Serial.print(" %   Nebulizador: ");
  Serial.print(nebuEncendido ? "ON " : "OFF");
  Serial.print("   Modo: ");
  Serial.println(modo == AUTO ? "AUTO" : (modo == MANUAL_ON ? "MANUAL ON" : "MANUAL OFF"));
}
