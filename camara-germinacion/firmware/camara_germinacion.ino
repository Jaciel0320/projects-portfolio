// =====================================================================
//  CAMARA DE GERMINACION AUTOMATIZADA - Programa integral (v2)
//  Automatizacion de Biosistemas - UACh 2026
//  (placa del psicrometro reutilizada, SPI compartido por hardware)
//
//  CONTROL (cada 2 s, con lecturas instantaneas):
//   - Temperatura del sustrato (termopar a 1 cm) con un PI y termoperiodo
//     (25 C de dia / 20 C de noche) -> cama caliente (PWM).
//   - Humedad relativa del aire (BME280) con histeresis 85-92 % -> nebulizador.
//   - Ventilador AUTOMATICO: apagado mientras el sustrato se calienta,
//     encendido cuando llega cerca del setpoint (menos perdidas al calentar).
//  SEGURIDAD: termopares (1 y 3 cm) y temperatura del aire (BME280).
//   El MLX90614 solo se registra: NO participa en el control.
//  REGISTRO (cada minuto): PROMEDIO de las lecturas del minuto (~30)
//   en /experimento_v2.csv (nunca se borra; solo se agrega).
//
//  CAMBIOS v2 (despues de la primera prueba):
//   1. MLX fuera del control y de la seguridad; lecturas imposibles = NA.
//   2. Alarma SIN_AGUA ya no es permanente: reintenta sola cada 30 min.
//   3. Ventilador automatico segun la temperatura del sustrato.
//   4. Validacion de la hora del RTC (ignora saltos falsos).
//   5. Bus I2C a 50 kHz.
//
//  ------------------------- CONEXIONES -------------------------------
//   SPI compartido (hardware): SCK 18, MISO 19, MOSI 23
//     microSD ........ CS 5
//     MAX31856 1 cm .. CS 17   (termopar J, calibrado)
//     MAX31856 3 cm .. CS 16   (termopar J, calibrado)
//     (CS 25 y 4 se dejan en alto por si hay modulos montados)
//   I2C (50 kHz): SDA 21, SCL 22 -> RTC DS3231 (0x68), BME280 (0x76/0x77),
//                                   MLX90614 (0x5A), OLED SSD1306 (0x3C)
//   Cama ........ Modulo 1 PWM1 -> 32
//   Ventilador .. Modulo 1 PWM2 -> 33
//   Nebulizador . Modulo 2 PWM1 -> 27
//
//  ------------------------- COMANDOS (Monitor Serie, 115200) ---------
//   estado            -> lecturas instantaneas y estado actual
//   cama auto | cama N-> PI automatico | PWM fijo N % (prueba de escalon)
//   neb auto|on|off   -> nebulizador (neb auto tambien borra SIN_AGUA)
//   vent auto|on|off  -> ventilador
// =====================================================================

#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <RTClib.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BME280.h>
#include <Adafruit_MLX90614.h>
#include <Adafruit_MAX31856.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// ------------------------- PANTALLA OLED -----------------------------
// OLED I2C 128x64 con controlador SSD1306 (la mas comun, 0.96").
// Si no enciende, prueba la direccion 0x3D.
const int     OLED_ANCHO = 128;
const int     OLED_ALTO  = 64;
const uint8_t OLED_DIR   = 0x3C;

// ----------------------------- PINES ---------------------------------
const int SPI_CLK = 18, SPI_MISO = 19, SPI_MOSI = 23;
const int SD_CS   = 5;
const int TC1_CS  = 17;     // sustrato 1 cm
const int TC2_CS  = 16;     // sustrato 3 cm
const int CS_SIN_USO[] = {25, 4};
const int PIN_SDA = 21, PIN_SCL = 22;
const uint32_t I2C_FRECUENCIA = 50000;
const int PIN_CAMA = 32, PIN_VENT = 33, PIN_NEBU = 27;

// ---------------------- CALIBRACION (2 puntos) -----------------------
const float T_EBULLICION = 92.6;              // Chapingo
const float CAL1_L0 = 1.33, CAL1_L1 = 93.84;  // modulo CS 17
const float CAL2_L0 = 1.44, CAL2_L1 = 93.40;  // modulo CS 16

// ------------------------- TEMPERATURA -------------------------------
const float SP_DIA   = 25.0;
const float SP_NOCHE = 20.0;
const int   HORA_INICIO_DIA   = 7;
const int   HORA_INICIO_NOCHE = 19;

float Kp = 20.0;     // % de PWM por C de error
float Ki = 0.03;     // % de PWM por (C * s)
const float PWM_MAX_PCT = 100.0;

// --------------------------- SEGURIDAD -------------------------------
// Referencias: termopares (1 y 3 cm) y aire (BME280). El MLX ya no.
const float T_MAX_SUSTRATO = 35.0;   // cualquier termopar
const float T_MAX_AIRE     = 35.0;   // BME280

// ---------------------------- HUMEDAD --------------------------------
const float HR_ENCENDER = 85.0;
const float HR_APAGAR   = 92.0;
const unsigned long NEB_MIN_CAMBIO_MS = 10000;

// Falta de agua: si tras NEB_T_REVISION_MS encendido la HR no sube
// NEB_SUBIDA_MIN, el nebulizador descansa NEB_REINTENTO_MS y reintenta solo.
const bool  DETECTAR_SIN_AGUA = true;
const unsigned long NEB_T_REVISION_MS = 15UL * 60UL * 1000UL;   // 15 min
const float NEB_SUBIDA_MIN = 3.0;                                // % HR
const unsigned long NEB_REINTENTO_MS  = 30UL * 60UL * 1000UL;   // 30 min

// --------------------------- VENTILADOR ------------------------------
// AUTO: apagado mientras T1cm < SP - VENT_BANDA_OFF (calentando),
//       encendido cuando T1cm >= SP - VENT_BANDA_ON (cerca del objetivo).
const float VENT_BANDA_ON  = 0.5;    // C
const float VENT_BANDA_OFF = 1.5;    // C

// ------------------------------ MLX ----------------------------------
const float MLX_MIN = -10.0, MLX_MAX = 60.0;   // fuera de esto = lectura falsa

// ---------------------------- TIEMPOS --------------------------------
const unsigned long INTERVALO_CONTROL_MS = 2000;
const char* ARCHIVO = "/experimento_v2.csv";   // separado de la primera prueba

// ----------------------------- PWM -----------------------------------
const int PWM_FREQ = 100, PWM_RES = 10, PWM_MAX = (1 << PWM_RES) - 1;

// --------------------------- OBJETOS ---------------------------------
RTC_DS3231 rtc;
Adafruit_BME280 bme;
Adafruit_MLX90614 mlx = Adafruit_MLX90614();
Adafruit_MAX31856 tc1(TC1_CS, &SPI);
Adafruit_MAX31856 tc2(TC2_CS, &SPI);

Adafruit_SSD1306 oled(OLED_ANCHO, OLED_ALTO, &Wire, -1);

bool okRTC = false, okBME = false, okMLX = false, okSD = false;
bool okOLED = false;
int  registrosGuardados = 0;      // lineas escritas en la SD desde que encendio
bool ultimoGuardadoOK   = true;
bool okTC1 = false, okTC2 = false;

// --------------------------- ESTADO ----------------------------------
struct Lecturas {
  float tAire = NAN, hr = NAN, pres = NAN, vpd = NAN;
  float tSup = NAN, tS1 = NAN, tS3 = NAN;
} L;

bool  camaAuto = true;
float camaManualPct = 0;
float pwmCamaPct = 0;
float integral = 0;
float setpoint = SP_DIA;
String alarma = "OK";

enum Modo { M_AUTO, M_ON, M_OFF };
Modo modoNeb  = M_AUTO;
Modo modoVent = M_AUTO;

bool nebEncendido = false;
unsigned long nebUltimoCambio = 0;
bool sinAgua = false;
unsigned long sinAguaDesde = 0;
unsigned long nebInicioRevision = 0;
float hrInicioRevision = NAN;

bool ventEncendido = false;

unsigned long tControl = 0;

// ----------------------- RELOJ VALIDADO ------------------------------
uint32_t rtcUltimoValido = 0;        // unixtime
unsigned long rtcMillisValido = 0;
int erroresRTC = 0;

// ---------------------- PROMEDIOS DEL MINUTO -------------------------
enum { V_TS1, V_TS3, V_TSUP, V_TAIRE, V_HR, V_VPD, V_PRES, V_SP, V_PWM, NUM_V };
float suma[NUM_V];
int   cuenta[NUM_V];
int   muestrasMinuto = 0, muestrasNebOn = 0, muestrasVentOn = 0;
bool  minutoManual = false;
String alarmaMinuto = "OK";
uint32_t minutoEnCurso = 0;

void reiniciarPromedios() {
  for (int i = 0; i < NUM_V; i++) { suma[i] = 0; cuenta[i] = 0; }
  muestrasMinuto = muestrasNebOn = muestrasVentOn = 0;
  minutoManual = false; alarmaMinuto = "OK";
}
void acumular(int i, float v) { if (!isnan(v)) { suma[i] += v; cuenta[i]++; } }
float promedio(int i) { return cuenta[i] > 0 ? suma[i] / cuenta[i] : NAN; }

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
  pct = constrain(pct, 0, PWM_MAX_PCT);
  pwmCamaPct = pct;
  int v = (int)(pct / 100.0 * PWM_MAX);
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(PIN_CAMA, v);
#else
  ledcWrite(0, v);
#endif
}

void fijarNeb(bool on) {
  if (on == nebEncendido) return;
  nebEncendido = on;
  digitalWrite(PIN_NEBU, on ? HIGH : LOW);
  nebUltimoCambio = millis();
  if (on) { nebInicioRevision = millis(); hrInicioRevision = L.hr; }
}

void fijarVent(bool on) {
  ventEncendido = on;
  digitalWrite(PIN_VENT, on ? HIGH : LOW);
}

// ======================= LECTURAS ====================================
String num(float v, int d) { return isnan(v) ? String("NA") : String(v, d); }

float calibrar(float Lr, float L0, float L1) { return (Lr - L0) * T_EBULLICION / (L1 - L0); }

float leerTC(Adafruit_MAX31856 &tc, bool ok, float L0, float L1) {
  if (!ok) return NAN;
  float Lr = tc.readThermocoupleTemperature();
  if (tc.readFault()) return NAN;
  float t = calibrar(Lr, L0, L1);
  if (t < -10.0 || t > 200.0) return NAN;
  return t;
}

float leerMLX() {
  if (!okMLX) return NAN;
  float t = mlx.readObjectTempC();
  if (isnan(t) || t < MLX_MIN || t > MLX_MAX) return NAN;   // lectura falsa
  return t;
}

float calcularVPD(float t, float hr) {
  if (isnan(t) || isnan(hr)) return NAN;
  float es = 0.6108 * exp(17.27 * t / (t + 237.3));
  return es * (1.0 - hr / 100.0);
}

void leerSensores() {
  L.tAire = L.hr = L.pres = L.vpd = NAN;
  if (okBME) {
    float t = bme.readTemperature();
    float h = bme.readHumidity();
    float p = bme.readPressure() / 100.0;
    if (!isnan(t) && t > -40 && t < 85)   L.tAire = t;
    if (!isnan(h) && h >= 0 && h <= 100)  L.hr = h;
    if (!isnan(p) && p > 600 && p < 1100) L.pres = p;
    L.vpd = calcularVPD(L.tAire, L.hr);
  }
  L.tSup = leerMLX();
  L.tS1 = leerTC(tc1, okTC1, CAL1_L0, CAL1_L1);
  L.tS3 = leerTC(tc2, okTC2, CAL2_L0, CAL2_L1);
}

// Hora validada: si el RTC "salta" mas de 10 s respecto a lo esperado,
// se descarta esa lectura y se usa la hora calculada con millis().
DateTime horaActual() {
  unsigned long ahora = millis();
  uint32_t esperado = rtcUltimoValido + (ahora - rtcMillisValido) / 1000;
  if (!okRTC) return DateTime(esperado);

  DateTime r = rtc.now();
  uint32_t u = r.unixtime();
  long diferencia = (long)u - (long)esperado;
  if (rtcUltimoValido == 0 || (diferencia <= 10 && diferencia >= -10)) {
    rtcUltimoValido = u;
    rtcMillisValido = ahora;
    return r;
  }
  erroresRTC++;
  return DateTime(esperado);
}

float setpointActual() {
  int h = horaActual().hour();
  return (h >= HORA_INICIO_DIA && h < HORA_INICIO_NOCHE) ? SP_DIA : SP_NOCHE;
}

// ======================= CONTROL =====================================
void controlTemperatura(float dt) {
  setpoint = setpointActual();
  alarma = sinAgua ? "SIN_AGUA" : "OK";

  String a = "";
  if (isnan(L.tS1)) a = "TC1_FALLA";
  else if (L.tS1 > T_MAX_SUSTRATO || (!isnan(L.tS3) && L.tS3 > T_MAX_SUSTRATO)) a = "T_SUSTRATO_ALTA";
  else if (!isnan(L.tAire) && L.tAire > T_MAX_AIRE) a = "T_AIRE_ALTA";

  if (a.length() > 0) { alarma = a; pwmCama(0); integral = 0; return; }

  if (!camaAuto) { pwmCama(camaManualPct); return; }

  // PI con anti-windup
  float error = setpoint - L.tS1;
  float u = Kp * error + Ki * integral;
  bool satArriba = (u >= PWM_MAX_PCT && error > 0);
  bool satAbajo  = (u <= 0 && error < 0);
  if (!satArriba && !satAbajo) integral += error * dt;
  pwmCama(Kp * error + Ki * integral);
}

void controlHumedad() {
  // Reintento automatico despues de SIN_AGUA
  if (sinAgua && millis() - sinAguaDesde >= NEB_REINTENTO_MS) {
    sinAgua = false;
    Serial.println(">> Reintentando nebulizador despues de SIN_AGUA");
  }

  if (modoNeb == M_ON)  { fijarNeb(true);  return; }
  if (modoNeb == M_OFF) { fijarNeb(false); return; }
  if (sinAgua)          { fijarNeb(false); return; }
  if (!okBME || isnan(L.hr)) { fijarNeb(false); return; }

  if (DETECTAR_SIN_AGUA && nebEncendido &&
      millis() - nebInicioRevision >= NEB_T_REVISION_MS) {
    if (!isnan(hrInicioRevision) && (L.hr - hrInicioRevision) < NEB_SUBIDA_MIN) {
      sinAgua = true;
      sinAguaDesde = millis();
      fijarNeb(false);
      Serial.println("!! SIN_AGUA: la HR no sube. Pausa de 30 min y reintento automatico.");
      return;
    }
    nebInicioRevision = millis();
    hrInicioRevision = L.hr;
  }

  if (millis() - nebUltimoCambio < NEB_MIN_CAMBIO_MS) return;
  if (L.hr < HR_ENCENDER)     fijarNeb(true);
  else if (L.hr > HR_APAGAR)  fijarNeb(false);
}

void controlVentilador() {
  if (modoVent == M_ON)  { fijarVent(true);  return; }
  if (modoVent == M_OFF) { fijarVent(false); return; }
  if (isnan(L.tS1)) { fijarVent(true); return; }   // sin dato: mezcla por defecto
  if (L.tS1 >= setpoint - VENT_BANDA_ON)       fijarVent(true);
  else if (L.tS1 <  setpoint - VENT_BANDA_OFF) fijarVent(false);
  // entre las dos bandas: conserva su estado (histeresis)
}

// ============================ REGISTRO ===============================
const char* ENCABEZADO =
  "fecha,hora,modo_cama,setpoint_C,T_sust1cm_C,T_sust3cm_C,T_superficie_C,"
  "T_aire_C,HR_pct,VPD_kPa,P_hPa,pwm_cama_pct,nebulizador_pct_tiempo,"
  "ventilador_pct_tiempo,alarma,n_muestras";

void guardarSD(const String &linea) {
  if (!okSD) { ultimoGuardadoOK = false; return; }
  bool nuevo = !SD.exists(ARCHIVO);
  File f = SD.open(ARCHIVO, FILE_APPEND);
  if (!f) { Serial.println("!! Error al escribir en la SD"); ultimoGuardadoOK = false; return; }
  if (nuevo) f.println(ENCABEZADO);
  f.println(linea);
  f.close();
  ultimoGuardadoOK = true;
  registrosGuardados++;
}

// ======================= PANTALLA OLED ===============================
// 8 renglones de 21 caracteres. Se actualiza cada ciclo de control (2 s).
String txt(float v, int d) { return isnan(v) ? String("--") : String(v, d); }

void actualizarOLED() {
  if (!okOLED) return;
  DateTime t = horaActual();
  char b[24];

  oled.clearDisplay();
  oled.setTextSize(1);
  oled.setTextColor(SSD1306_WHITE);
  oled.setCursor(0, 0);

  // 1. Fecha, hora y setpoint
  snprintf(b, sizeof(b), "%02d/%02d %02d:%02d  SP%s", t.day(), t.month(),
           t.hour(), t.minute(), txt(setpoint, 0).c_str());
  oled.println(b);
  // 2-3. Temperaturas
  oled.println("T1:" + txt(L.tS1, 1) + " T3:" + txt(L.tS3, 1));
  oled.println("Sup:" + txt(L.tSup, 1) + " Air:" + txt(L.tAire, 1));
  // 4. Humedad
  oled.println("HR:" + txt(L.hr, 1) + "% VPD:" + txt(L.vpd, 2));
  // 5. Cama
  oled.println("Cama:" + String(pwmCamaPct, 0) + "% " + (camaAuto ? "AUTO" : "MANUAL"));
  // 6. Nebulizador y ventilador
  oled.println(String("Neb:") + (nebEncendido ? "ON " : "OFF") +
               "  Vent:" + (ventEncendido ? "ON" : "OFF"));
  // 7. Alarma ("Est:" corto para que T_SUSTRATO_ALTA quepa en 21 caracteres)
  oled.println("Est:" + alarma);
  // 8. Estado de la SD
  oled.println(String("SD:") + (!okSD ? "ERROR" : (ultimoGuardadoOK ? "OK" : "FALLA")) +
               " Reg:" + String(registrosGuardados));

  oled.display();
}

void cerrarMinuto(const DateTime &marca) {
  if (muestrasMinuto == 0) { reiniciarPromedios(); return; }
  char fh[24];
  snprintf(fh, sizeof(fh), "%04d-%02d-%02d,%02d:%02d:00",
           marca.year(), marca.month(), marca.day(), marca.hour(), marca.minute());
  String s = fh;
  s += ","; s += minutoManual ? "MANUAL" : "AUTO";
  s += ","; s += num(promedio(V_SP), 1);
  s += ","; s += num(promedio(V_TS1), 2);
  s += ","; s += num(promedio(V_TS3), 2);
  s += ","; s += num(promedio(V_TSUP), 2);
  s += ","; s += num(promedio(V_TAIRE), 2);
  s += ","; s += num(promedio(V_HR), 1);
  s += ","; s += num(promedio(V_VPD), 3);
  s += ","; s += num(promedio(V_PRES), 1);
  s += ","; s += num(promedio(V_PWM), 1);
  s += ","; s += String(100.0 * muestrasNebOn  / muestrasMinuto, 0);
  s += ","; s += String(100.0 * muestrasVentOn / muestrasMinuto, 0);
  s += ","; s += alarmaMinuto;
  s += ","; s += String(muestrasMinuto);
  guardarSD(s);
  Serial.print(">> Minuto guardado: "); Serial.println(s);
  reiniciarPromedios();
}

void acumularMuestra() {
  acumular(V_TS1, L.tS1);   acumular(V_TS3, L.tS3);   acumular(V_TSUP, L.tSup);
  acumular(V_TAIRE, L.tAire); acumular(V_HR, L.hr);   acumular(V_VPD, L.vpd);
  acumular(V_PRES, L.pres); acumular(V_SP, setpoint); acumular(V_PWM, pwmCamaPct);
  if (nebEncendido)  muestrasNebOn++;
  if (ventEncendido) muestrasVentOn++;
  if (!camaAuto) minutoManual = true;
  if (alarma != "OK") alarmaMinuto = alarma;
  muestrasMinuto++;
}

// ============================ COMANDOS ===============================
void procesarComando(String c) {
  c.trim(); c.toLowerCase();
  if (c == "estado") {
    Serial.print("SP "); Serial.print(setpoint, 1);
    Serial.print(" | T1cm ");  Serial.print(num(L.tS1, 2));
    Serial.print(" | T3cm ");  Serial.print(num(L.tS3, 2));
    Serial.print(" | Tsup ");  Serial.print(num(L.tSup, 2));
    Serial.print(" | Taire "); Serial.print(num(L.tAire, 2));
    Serial.print(" | HR ");    Serial.print(num(L.hr, 1));
    Serial.print(" | PWM ");   Serial.print(pwmCamaPct, 1);
    Serial.print(" | Neb ");   Serial.print(nebEncendido ? "ON" : "OFF");
    Serial.print(" | Vent ");  Serial.print(ventEncendido ? "ON" : "OFF");
    Serial.print(" | ");       Serial.print(alarma);
    Serial.print(" | errores RTC: "); Serial.println(erroresRTC);
  }
  else if (c == "cama auto") { camaAuto = true; integral = 0; Serial.println("Cama: AUTO (PI)"); }
  else if (c.startsWith("cama ")) {
    camaAuto = false;
    camaManualPct = constrain(c.substring(5).toFloat(), 0, 100);
    Serial.print("Cama: MANUAL "); Serial.print(camaManualPct, 0); Serial.println(" %");
  }
  else if (c == "neb auto")  { modoNeb = M_AUTO; sinAgua = false; Serial.println("Nebulizador: AUTO"); }
  else if (c == "neb on")    { modoNeb = M_ON;   Serial.println("Nebulizador: ON"); }
  else if (c == "neb off")   { modoNeb = M_OFF;  Serial.println("Nebulizador: OFF"); }
  else if (c == "vent auto") { modoVent = M_AUTO; Serial.println("Ventilador: AUTO"); }
  else if (c == "vent on")   { modoVent = M_ON;   Serial.println("Ventilador: ON"); }
  else if (c == "vent off")  { modoVent = M_OFF;  Serial.println("Ventilador: OFF"); }
  else if (c.length() > 0)
    Serial.println("Comandos: estado | cama auto | cama N | neb auto/on/off | vent auto/on/off");
}

// ============================== SETUP ================================
void setup() {
  pinMode(PIN_NEBU, OUTPUT); digitalWrite(PIN_NEBU, LOW);
  pinMode(PIN_VENT, OUTPUT); digitalWrite(PIN_VENT, LOW);
  pwmIniciar(); pwmCama(0);

  pinMode(SD_CS, OUTPUT);  digitalWrite(SD_CS, HIGH);
  pinMode(TC1_CS, OUTPUT); digitalWrite(TC1_CS, HIGH);
  pinMode(TC2_CS, OUTPUT); digitalWrite(TC2_CS, HIGH);
  for (int cs : CS_SIN_USO) { pinMode(cs, OUTPUT); digitalWrite(cs, HIGH); }
  SPI.begin(SPI_CLK, SPI_MISO, SPI_MOSI);

  Serial.begin(115200);
  delay(1000);
  Serial.println("\n=== Camara de germinacion v2 ===");

  Wire.begin(PIN_SDA, PIN_SCL);
  Wire.setClock(I2C_FRECUENCIA);
  okRTC = rtc.begin(&Wire);
  if (okRTC && rtc.lostPower()) rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
  okBME = bme.begin(0x76, &Wire);
  if (!okBME) okBME = bme.begin(0x77, &Wire);
  okMLX = mlx.begin();

  okOLED = oled.begin(SSD1306_SWITCHCAPVCC, OLED_DIR);
  if (okOLED) {
    oled.clearDisplay();
    oled.setTextSize(1);
    oled.setTextColor(SSD1306_WHITE);
    oled.setCursor(0, 0);
    oled.println("Camara de");
    oled.println("germinacion v2");
    oled.println();
    oled.println("Iniciando...");
    oled.display();
  }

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

  // Hora inicial de referencia para la validacion del RTC
  DateTime base = okRTC ? rtc.now() : DateTime(F(__DATE__), F(__TIME__));
  rtcUltimoValido = base.unixtime();
  rtcMillisValido = millis();

  Serial.print("RTC: ");           Serial.println(okRTC ? "OK" : "NO");
  Serial.print("BME280: ");        Serial.println(okBME ? "OK" : "NO");
  Serial.print("MLX90614: ");      Serial.println(okMLX ? "OK (solo registro)" : "NO");
  Serial.print("Termopar 1 cm: "); Serial.println(okTC1 ? num(leerTC(tc1, okTC1, CAL1_L0, CAL1_L1), 2) : "NO");
  Serial.print("Termopar 3 cm: "); Serial.println(okTC2 ? num(leerTC(tc2, okTC2, CAL2_L0, CAL2_L1), 2) : "NO");
  Serial.print("microSD: ");       Serial.println(okSD ? "OK" : "NO (no se guardaran datos)");
  Serial.print("OLED: ");          Serial.println(okOLED ? "OK" : "NO");

  // Resumen de arranque en la OLED (3 s)
  if (okOLED) {
    oled.clearDisplay();
    oled.setCursor(0, 0);
    oled.println(String("RTC ......... ") + (okRTC ? "OK" : "NO"));
    oled.println(String("BME280 ...... ") + (okBME ? "OK" : "NO"));
    oled.println(String("MLX90614 .... ") + (okMLX ? "OK" : "NO"));
    oled.println(String("Termopar 1cm  ") + (okTC1 ? "OK" : "NO"));
    oled.println(String("Termopar 3cm  ") + (okTC2 ? "OK" : "NO"));
    oled.println(String("microSD ..... ") + (okSD  ? "OK" : "NO"));
    oled.display();
    delay(3000);
  }

  reiniciarPromedios();
  minutoEnCurso = horaActual().unixtime() / 60;
  tControl = millis();

  Serial.println("\nComandos: estado | cama auto | cama N | neb auto/on/off | vent auto/on/off");
  Serial.print("Registro por minuto en "); Serial.println(ARCHIVO);
}

// =============================== LOOP ================================
void loop() {
  if (Serial.available()) procesarComando(Serial.readStringUntil('\n'));

  unsigned long ahora = millis();
  if (ahora - tControl < INTERVALO_CONTROL_MS) return;
  float dt = (ahora - tControl) / 1000.0;
  tControl = ahora;

  DateTime t = horaActual();
  uint32_t minutoAhora = t.unixtime() / 60;
  if (minutoAhora > minutoEnCurso) {               // solo avanza hacia adelante
    cerrarMinuto(DateTime(minutoEnCurso * 60));
    minutoEnCurso = minutoAhora;
  }

  leerSensores();
  controlTemperatura(dt);
  controlHumedad();
  controlVentilador();
  acumularMuestra();
  actualizarOLED();
}
