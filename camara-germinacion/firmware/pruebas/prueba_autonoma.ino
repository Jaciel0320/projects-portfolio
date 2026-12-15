// =====================================================================
//  PRUEBA AUTONOMA DEL SISTEMA (sin computadora)
//  Se ejecuta sola al encender. Te avisa con:
//    - el LED azul de la placa ESP32 (pin 2)
//    - los propios actuadores (los ves y escuchas funcionar)
//    - un reporte en la microSD: /prueba_sistema.txt
//
//  SECUENCIA
//   0. Inicio ............ 3 parpadeos rapidos
//   1. Sensores (en este orden): RTC, BME280, MLX90614,
//      termopar 1 cm, termopar 3 cm, microSD
//        - 1 destello LARGO (1 s)  = OK
//        - 6 destellos RAPIDOS     = FALLA
//      (pausa de 1.5 s entre cada sensor)
//   2. Ventilador ......... 8 s encendido
//   3. Nebulizador ........ 10 s encendido
//   4. Cama caliente ...... 60 s al 100 %  (LED azul fijo mientras calienta)
//   5. Fin ................ LED parpadea lento (1 vez cada 2 s)
//                           Todo queda APAGADO.
//
//  Placa del psicrometro: SPI 18/19/23, SD CS 5, MAX31856 CS 17 y 16,
//  I2C 21/22, cama 32, ventilador 33, nebulizador 27.
// =====================================================================

#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <RTClib.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BME280.h>
#include <Adafruit_MLX90614.h>
#include <Adafruit_MAX31856.h>

// ----------------------------- PINES ---------------------------------
const int LED = 2;                               // LED azul de la placa
const int SPI_CLK = 18, SPI_MISO = 19, SPI_MOSI = 23;
const int SD_CS = 5, TC1_CS = 17, TC2_CS = 16;
const int CS_SIN_USO[] = {25, 4};
const int PIN_SDA = 21, PIN_SCL = 22;
const int PIN_CAMA = 32, PIN_VENT = 33, PIN_NEBU = 27;

// ------------------------- CALIBRACION -------------------------------
const float T_EBULLICION = 92.6;
const float CAL1_L0 = 1.33, CAL1_L1 = 93.84;   // CS 17
const float CAL2_L0 = 1.44, CAL2_L1 = 93.40;   // CS 16

// --------------------------- TIEMPOS ---------------------------------
const unsigned long T_VENT_MS = 8000;
const unsigned long T_NEB_MS  = 10000;
const unsigned long T_CAMA_MS = 60000;

// ----------------------------- PWM -----------------------------------
const int PWM_FREQ = 100, PWM_RES = 10, PWM_MAX = (1 << PWM_RES) - 1;

RTC_DS3231 rtc;
Adafruit_BME280 bme;
Adafruit_MLX90614 mlx = Adafruit_MLX90614();
Adafruit_MAX31856 tc1(TC1_CS, &SPI);
Adafruit_MAX31856 tc2(TC2_CS, &SPI);

bool okRTC, okBME, okMLX, okTC1, okTC2, okSD;
String reporte = "";

// ======================= LED Y REPORTE ===============================
void parpadear(int veces, int encendido_ms, int apagado_ms) {
  for (int i = 0; i < veces; i++) {
    digitalWrite(LED, HIGH); delay(encendido_ms);
    digitalWrite(LED, LOW);  delay(apagado_ms);
  }
}

void senalSensor(bool ok) {
  if (ok) parpadear(1, 1000, 200);   // largo = OK
  else    parpadear(6, 100, 100);    // rapidos = FALLA
  delay(1500);
}

void anotar(const String &s) {
  reporte += s + "\n";
  Serial.println(s);                 // por si hay computadora conectada
}

void guardarReporte() {
  if (!okSD) return;
  File f = SD.open("/prueba_sistema.txt", FILE_APPEND);
  if (!f) return;
  f.print(reporte);
  f.println("--------------------------------------------");
  f.close();
}

// ======================= ACTUADORES ==================================
void pwmIniciar() {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(PIN_CAMA, PWM_FREQ, PWM_RES);
#else
  ledcSetup(0, PWM_FREQ, PWM_RES);
  ledcAttachPin(PIN_CAMA, 0);
#endif
}

void pwmCama(float pct) {
  int v = (int)(constrain(pct, 0, 100) / 100.0 * PWM_MAX);
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(PIN_CAMA, v);
#else
  ledcWrite(0, v);
#endif
}

void apagarTodo() {
  pwmCama(0);
  digitalWrite(PIN_VENT, LOW);
  digitalWrite(PIN_NEBU, LOW);
}

// ======================= LECTURAS ====================================
String num(float v, int d) { return isnan(v) ? String("NA") : String(v, d); }

float leerTC(Adafruit_MAX31856 &tc, bool ok, float L0, float L1) {
  if (!ok) return NAN;
  float Lr = tc.readThermocoupleTemperature();
  if (tc.readFault()) return NAN;
  return (Lr - L0) * T_EBULLICION / (L1 - L0);
}

String fechaHora() {
  if (!okRTC) return "sin RTC";
  DateTime t = rtc.now();
  char b[24];
  snprintf(b, sizeof(b), "%04d-%02d-%02d %02d:%02d:%02d",
           t.year(), t.month(), t.day(), t.hour(), t.minute(), t.second());
  return String(b);
}

String temperaturas() {
  String s = "T1cm=" + num(leerTC(tc1, okTC1, CAL1_L0, CAL1_L1), 2) +
             " T3cm=" + num(leerTC(tc2, okTC2, CAL2_L0, CAL2_L1), 2);
  if (okMLX) s += " Tsup=" + num(mlx.readObjectTempC(), 2);
  if (okBME) s += " Taire=" + num(bme.readTemperature(), 2) +
                  " HR=" + num(bme.readHumidity(), 1);
  return s;
}

// ============================== SETUP ================================
void setup() {
  // Actuadores apagados lo antes posible
  pinMode(PIN_VENT, OUTPUT); digitalWrite(PIN_VENT, LOW);
  pinMode(PIN_NEBU, OUTPUT); digitalWrite(PIN_NEBU, LOW);
  pwmIniciar(); pwmCama(0);
  pinMode(LED, OUTPUT); digitalWrite(LED, LOW);

  // CS en alto e inicio del SPI
  pinMode(SD_CS, OUTPUT);  digitalWrite(SD_CS, HIGH);
  pinMode(TC1_CS, OUTPUT); digitalWrite(TC1_CS, HIGH);
  pinMode(TC2_CS, OUTPUT); digitalWrite(TC2_CS, HIGH);
  for (int cs : CS_SIN_USO) { pinMode(cs, OUTPUT); digitalWrite(cs, HIGH); }
  SPI.begin(SPI_CLK, SPI_MISO, SPI_MOSI);

  Serial.begin(115200);
  delay(2000);                                   // tiempo para que todo se estabilice

  // ---------- 0. Inicio ----------
  parpadear(3, 150, 150);
  delay(1500);

  // ---------- 1. Sensores ----------
  Wire.begin(PIN_SDA, PIN_SCL);
  okRTC = rtc.begin();
  if (okRTC && rtc.lostPower()) rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
  okBME = bme.begin(0x76, &Wire);
  if (!okBME) okBME = bme.begin(0x77, &Wire);
  okMLX = mlx.begin();
  okSD  = SD.begin(SD_CS, SPI);

  okTC1 = tc1.begin();
  okTC2 = tc2.begin();
  Adafruit_MAX31856* tcs[2] = {&tc1, &tc2};
  bool oks[2] = {okTC1, okTC2};
  for (int i = 0; i < 2; i++) {
    if (!oks[i]) continue;
    tcs[i]->setThermocoupleType(MAX31856_TCTYPE_J);
    tcs[i]->setNoiseFilter(MAX31856_NOISE_FILTER_60HZ);
    tcs[i]->setConversionMode(MAX31856_CONTINUOUS);
  }
  delay(500);
  // Un termopar "inicia" aunque este desconectado: se valida con una lectura real
  if (okTC1) okTC1 = !isnan(leerTC(tc1, true, CAL1_L0, CAL1_L1));
  if (okTC2) okTC2 = !isnan(leerTC(tc2, true, CAL2_L0, CAL2_L1));

  anotar("=== PRUEBA AUTONOMA: " + fechaHora() + " ===");
  anotar(String("RTC .......... ") + (okRTC ? "OK" : "FALLA")); senalSensor(okRTC);
  anotar(String("BME280 ....... ") + (okBME ? "OK" : "FALLA")); senalSensor(okBME);
  anotar(String("MLX90614 ..... ") + (okMLX ? "OK" : "FALLA")); senalSensor(okMLX);
  anotar(String("Termopar 1 cm  ") + (okTC1 ? "OK" : "FALLA")); senalSensor(okTC1);
  anotar(String("Termopar 3 cm  ") + (okTC2 ? "OK" : "FALLA")); senalSensor(okTC2);
  anotar(String("microSD ...... ") + (okSD  ? "OK" : "FALLA")); senalSensor(okSD);
  anotar("Lecturas iniciales: " + temperaturas());

  // ---------- 2. Ventilador ----------
  anotar("Ventilador: ON " + String(T_VENT_MS / 1000) + " s");
  digitalWrite(PIN_VENT, HIGH);
  delay(T_VENT_MS);
  digitalWrite(PIN_VENT, LOW);
  delay(2000);

  // ---------- 3. Nebulizador ----------
  anotar("Nebulizador: ON " + String(T_NEB_MS / 1000) + " s. HR antes: " +
         (okBME ? num(bme.readHumidity(), 1) : String("NA")));
  digitalWrite(PIN_NEBU, HIGH);
  delay(T_NEB_MS);
  digitalWrite(PIN_NEBU, LOW);
  anotar("Nebulizador: OFF. HR despues: " + (okBME ? num(bme.readHumidity(), 1) : String("NA")));
  delay(2000);

  // ---------- 4. Cama ----------
  anotar("Cama: 100 % por " + String(T_CAMA_MS / 1000) + " s. Antes: " + temperaturas());
  digitalWrite(LED, HIGH);                       // LED fijo = cama calentando
  pwmCama(100);
  delay(T_CAMA_MS);
  pwmCama(0);
  digitalWrite(LED, LOW);
  anotar("Cama: OFF. Despues: " + temperaturas());

  // ---------- 5. Fin ----------
  apagarTodo();
  anotar("Prueba terminada. Todo apagado.");
  guardarReporte();
}

void loop() {
  // Fin de la prueba: parpadeo lento
  parpadear(1, 200, 1800);
}
