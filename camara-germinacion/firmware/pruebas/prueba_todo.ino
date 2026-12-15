// =====================================================================
//  PRUEBA DE TODO EL SISTEMA (sin logica de control)
//  Placa del psicrometro reutilizada.
//
//  ------------------------- CONEXIONES -------------------------------
//   SPI compartido (hardware): SCK 18, MISO 19, MOSI 23
//     microSD ........ CS 5
//     MAX31856 1 cm .. CS 17   (termopar J, calibrado)
//     MAX31856 3 cm .. CS 16   (termopar J, calibrado)
//     (CS 25 y 4 se dejan en alto por si hay modulos montados)
//   I2C: SDA 21, SCL 22  ->  RTC DS3231 (0x68), BME280 (0x76/0x77),
//                            MLX90614 (0x5A)
//   Cama ........ Modulo 1 PWM1 -> 32
//   Ventilador .. Modulo 1 PWM2 -> 33
//   Nebulizador . Modulo 2 PWM1 -> 27
//
//  Librerias: RTClib, Adafruit BME280 (+ Unified Sensor),
//             Adafruit MLX90614, Adafruit MAX31856
//
//  ------------------------- COMANDOS (115200, "Nueva linea") ---------
//   cama N     -> cama a N % (0-100)   (se apaga sola a los 10 min)
//   vent on/off
//   neb on/off
//   sd         -> escribe una linea de prueba en la SD
//   apagar     -> apaga todos los actuadores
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
const int SPI_CLK = 18, SPI_MISO = 19, SPI_MOSI = 23;
const int SD_CS   = 5;
const int TC1_CS  = 17;     // sustrato 1 cm
const int TC2_CS  = 16;     // sustrato 3 cm
const int CS_SIN_USO[] = {25, 4};
const int PIN_SDA = 21, PIN_SCL = 22;
const int PIN_CAMA = 32, PIN_VENT = 33, PIN_NEBU = 27;

// ---------------------- CALIBRACION (2 puntos) -----------------------
// T_real = (L - L0) * T_EBULLICION / (L1 - L0)
const float T_EBULLICION = 92.6;              // Chapingo
const float CAL1_L0 = 1.33, CAL1_L1 = 93.84;  // modulo CS 17
const float CAL2_L0 = 1.44, CAL2_L1 = 93.40;  // modulo CS 16

// ----------------------------- PWM -----------------------------------
const int PWM_FREQ = 100, PWM_RES = 10, PWM_MAX = (1 << PWM_RES) - 1;
const unsigned long CAMA_TIEMPO_MAX_MS = 10UL * 60UL * 1000UL;

// --------------------------- OBJETOS ---------------------------------
RTC_DS3231 rtc;
Adafruit_BME280 bme;
Adafruit_MLX90614 mlx = Adafruit_MLX90614();
Adafruit_MAX31856 tc1(TC1_CS, &SPI);
Adafruit_MAX31856 tc2(TC2_CS, &SPI);

bool okRTC, okBME, okMLX, okTC1, okTC2, okSD;
float camaPct = 0;
bool ventOn = false, nebOn = false;
unsigned long camaInicio = 0, tLectura = 0;

// =========================== ACTUADORES ==============================
void pwmIniciar() {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(PIN_CAMA, PWM_FREQ, PWM_RES);
#else
  ledcSetup(0, PWM_FREQ, PWM_RES);
  ledcAttachPin(PIN_CAMA, 0);
#endif
}

void fijarCama(float pct) {
  camaPct = constrain(pct, 0, 100);
  int v = (int)(camaPct / 100.0 * PWM_MAX);
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(PIN_CAMA, v);
#else
  ledcWrite(0, v);
#endif
  if (camaPct > 0) camaInicio = millis();
  Serial.print(">> Cama: "); Serial.print(camaPct, 0); Serial.println(" %");
}

void fijarVent(bool on) { ventOn = on; digitalWrite(PIN_VENT, on ? HIGH : LOW);
  Serial.println(on ? ">> Ventilador ON" : ">> Ventilador OFF"); }

void fijarNeb(bool on)  { nebOn = on;  digitalWrite(PIN_NEBU, on ? HIGH : LOW);
  Serial.println(on ? ">> Nebulizador ON" : ">> Nebulizador OFF"); }

// ============================ LECTURAS ===============================
String num(float v, int d) { return isnan(v) ? String("NA") : String(v, d); }

float calibrar(float L, float L0, float L1) {
  return (L - L0) * T_EBULLICION / (L1 - L0);
}

float leerTC(Adafruit_MAX31856 &tc, bool ok, float L0, float L1, String &estado) {
  if (!ok) { estado = "NO"; return NAN; }
  float L = tc.readThermocoupleTemperature();
  uint8_t f = tc.readFault();
  if (f == 0xFF)               { estado = "NO RESPONDE"; return NAN; }
  if (f & MAX31856_FAULT_OPEN) { estado = "ABIERTO";     return NAN; }
  if (f)                       { estado = "FALLA";       return NAN; }
  estado = "OK";
  return calibrar(L, L0, L1);
}

void imprimirLecturas() {
  if (okRTC) {
    DateTime t = rtc.now();
    char b[24];
    snprintf(b, sizeof(b), "%04d-%02d-%02d %02d:%02d:%02d",
             t.year(), t.month(), t.day(), t.hour(), t.minute(), t.second());
    Serial.print(b);
  } else Serial.print("RTC: NO");

  Serial.print(" | Aire: ");
  if (okBME) { Serial.print(num(bme.readTemperature(), 1)); Serial.print(" C, ");
               Serial.print(num(bme.readHumidity(), 1));   Serial.print(" %"); }
  else Serial.print("NO");

  Serial.print(" | Superficie: ");
  Serial.print(okMLX ? num(mlx.readObjectTempC(), 1) + " C" : String("NO"));

  String e1, e2;
  float t1 = leerTC(tc1, okTC1, CAL1_L0, CAL1_L1, e1);
  float t3 = leerTC(tc2, okTC2, CAL2_L0, CAL2_L1, e2);
  Serial.print(" | 1cm: "); Serial.print(e1 == "OK" ? num(t1, 1) + " C" : e1);
  Serial.print(" | 3cm: "); Serial.print(e2 == "OK" ? num(t3, 1) + " C" : e2);

  Serial.print(" | Cama "); Serial.print(camaPct, 0); Serial.print("%");
  Serial.print(" Vent ");  Serial.print(ventOn ? "ON" : "OFF");
  Serial.print(" Neb ");   Serial.println(nebOn ? "ON" : "OFF");
}

// ============================ COMANDOS ===============================
void comando(String c) {
  c.trim(); c.toLowerCase();
  if (c.startsWith("cama "))  fijarCama(c.substring(5).toFloat());
  else if (c == "vent on")    fijarVent(true);
  else if (c == "vent off")   fijarVent(false);
  else if (c == "neb on")     fijarNeb(true);
  else if (c == "neb off")    fijarNeb(false);
  else if (c == "apagar")     { fijarCama(0); fijarVent(false); fijarNeb(false); }
  else if (c == "sd") {
    if (!okSD) { Serial.println(">> SD no disponible"); return; }
    File f = SD.open("/prueba.csv", FILE_APPEND);
    if (f) { f.print("prueba,"); f.println(millis()); f.close();
             Serial.println(">> Linea escrita en /prueba.csv"); }
    else Serial.println(">> ERROR al escribir en la SD");
  }
  else if (c.length() > 0)
    Serial.println("Comandos: cama N | vent on/off | neb on/off | sd | apagar");
}

// ============================== SETUP ================================
void setup() {
  // Actuadores apagados lo antes posible
  pinMode(PIN_VENT, OUTPUT); digitalWrite(PIN_VENT, LOW);
  pinMode(PIN_NEBU, OUTPUT); digitalWrite(PIN_NEBU, LOW);
  pwmIniciar();

  // Todos los CS en alto antes de iniciar el bus SPI
  pinMode(SD_CS, OUTPUT);  digitalWrite(SD_CS, HIGH);
  pinMode(TC1_CS, OUTPUT); digitalWrite(TC1_CS, HIGH);
  pinMode(TC2_CS, OUTPUT); digitalWrite(TC2_CS, HIGH);
  for (int cs : CS_SIN_USO) { pinMode(cs, OUTPUT); digitalWrite(cs, HIGH); }
  SPI.begin(SPI_CLK, SPI_MISO, SPI_MOSI);

  Serial.begin(115200);
  delay(1000);
  Serial.println("\n========= PRUEBA DE TODO EL SISTEMA =========");

  Wire.begin(PIN_SDA, PIN_SCL);
  okRTC = rtc.begin();
  if (okRTC && rtc.lostPower()) rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
  okBME = bme.begin(0x76, &Wire);
  if (!okBME) okBME = bme.begin(0x77, &Wire);
  okMLX = mlx.begin();

  okSD = SD.begin(SD_CS, SPI);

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
  delay(300);

  Serial.print("RTC DS3231 ......... "); Serial.println(okRTC ? "OK" : "NO");
  Serial.print("BME280 ............. "); Serial.println(okBME ? "OK" : "NO");
  Serial.print("MLX90614 ........... "); Serial.println(okMLX ? "OK" : "NO");
  Serial.print("Termopar 1 cm (J) .. "); Serial.println(okTC1 ? "OK" : "NO");
  Serial.print("Termopar 3 cm (J) .. "); Serial.println(okTC2 ? "OK" : "NO");
  Serial.print("microSD ............ "); Serial.println(okSD  ? "OK" : "NO");

  fijarCama(0);
  Serial.println("\nComandos: cama N | vent on/off | neb on/off | sd | apagar\n");
}

// =============================== LOOP ================================
void loop() {
  if (Serial.available()) comando(Serial.readStringUntil('\n'));

  if (camaPct > 0 && millis() - camaInicio > CAMA_TIEMPO_MAX_MS) {
    Serial.println("Tiempo maximo de cama alcanzado: apagando.");
    fijarCama(0);
  }

  if (millis() - tLectura >= 2000) {
    tLectura = millis();
    imprimirLecturas();
  }
}
