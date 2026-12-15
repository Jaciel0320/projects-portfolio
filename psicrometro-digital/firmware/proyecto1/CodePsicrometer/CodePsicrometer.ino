//            UNIVERSIDAD AUTÓNOMA CHAPINGO
//   DEPARTAMENTO DE INGENIERÍA MECATRÓNICA AGRÍCOLA
//           INGENIERÍA MECATRÓNICA AGRÍCOLA
//            AUTOMATIZACIÓN DE BIOSISTEMAS

// Psicrometro digital con ESP32
// Bulbo seco y humedo con termopares tipo J + MAX31856, DHT22 auxiliar,
// RTC DS3231, LCD 20x4 y SD

// ----------------------- CONEXIONES -----------------------
// Bus SPI compartido: SCK 18, MISO 19, MOSI 23
//   SD ............ CS 5
//   MAX31856 ...... CS 17  (termopar de bulbo seco)
//   MAX31856 ...... CS 16  (termopar de bulbo humedo)
// I2C (solo el RTC DS3231): SDA 21, SCL 22
// LCD 20x4: RS 13, E 14, D4 27, D5 26, D6 33, D7 32  (RW a GND)
// DHT22: datos 4
// Pines libres: 25, 34, 35, 36, 39 (solo entrada), 2, 12, 15 (strapping)
// ----------------------------------------------------------

//Librerías utilizadas
#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <math.h>
#include <Adafruit_MAX31856.h>
#include <LiquidCrystal.h>
#include <RTClib.h>
#include <DHT.h>

// pines del bus SPI (VSPI)
#define SPI_CLK  18
#define SPI_MISO 19
#define SPI_MOSI 23

// chip select de cada dispositivo SPI
#define SD_CS   5
#define TC1_CS  17   // bulbo seco
#define TC2_CS  16   // bulbo humedo

#define MUESTRAS_POR_PROMEDIO 600   // una muestra por segundo, 600 = 10 min
#define PERIODO_MUESTREO_MS 1000    // tiempo entre muestras
#define ARCHIVO_LOG "/psicrometria.csv"
#define SEGUNDOS_POR_PAGINA 3       // cada cuanto cambia la pagina de la LCD
#define NUM_PAGINAS 4

#define ALTITUD_LOCAL_M 2262.0      // Chapingo, para calcular la presion atmosferica

// RTC DS3231: en true se usa el reloj. Si no responde al arrancar, el programa
// NO se detiene: sigue con la hora de compilacion + tiempo encendido y avisa en la LCD.
#define USAR_RTC true

// ------------------- CALIBRACION DE LOS TERMOPARES -------------------
// Informe de calibracion del 28/09/2026, puntos fijos de hielo y ebullicion:
//   T_real = (L - L0) * T_EBULLICION / (L1 - L0)
//   L  = lectura sin corregir del sensor (C)
//   L0 = promedio del sensor en agua con hielo (referencia 0.0 C)
//   L1 = promedio del sensor en agua en ebullicion (referencia 92.6 C)
#define T_EBULLICION 92.6    // punto de ebullicion local en Chapingo (C)
// Cada ecuacion pertenece al conjunto termopar-modulo de su CS.
// Bulbo seco   = CS 17 (Sensor 2 del informe) -> T_real = (L - 1.33) * 1.0010
#define CAL_TBS_L0 1.33
#define CAL_TBS_L1 93.84
// Bulbo humedo = CS 16 (Sensor 1 del informe) -> T_real = (L - 1.44) * 1.0070
#define CAL_TBH_L0 1.44
#define CAL_TBH_L1 93.40
// ---------------------------------------------------------------------

// DHT22 auxiliar
#define DHT_PIN  4
#define DHT_TIPO DHT22
#define DHT_CADA_N_SEGUNDOS 2       // el DHT22 solo da una lectura nueva cada 2 s

Adafruit_MAX31856 tc1(TC1_CS, &SPI);   // bulbo seco
Adafruit_MAX31856 tc2(TC2_CS, &SPI);   // bulbo humedo
LiquidCrystal lcd(13,14,27,26,33,32);  // RS, E, D4, D5, D6, D7
RTC_DS3231 rtc;
DHT dht(DHT_PIN, DHT_TIPO);

// Aqui se guardan las 9 propiedades que salen de Tbs y Tbh
struct PropiedadesPsicrometricas {
  float phi;  // humedad relativa (%)
  float Pvs;  // presion de saturacion a Tbs (kPa)
  float Pv;   // presion de vapor real (kPa)
  float Ws;   // humedad de saturacion a Tbs (kg/kg AS)
  float W;    // razon de humedad real (kg/kg AS)
  float mu;   // grado de saturacion
  float v;    // volumen especifico humedo (m3/kg AS)
  float h;    // entalpia (kJ/kg AS)
  float Tpr;  // temperatura de punto de rocio (C)
};

float presionAtmosferica_Pa = 0;

// acumuladores para el promedio de 10 min
float sumaTbs = 0, sumaTbh = 0;
PropiedadesPsicrometricas sumaProp = {0,0,0,0,0,0,0,0,0};
int contadorMuestras = 0;

// ultima lectura buena del DHT22, para que la LCD no se quede en "--"
// si una lectura sale mal
float Tbs2 = NAN;
float HR2  = NAN;

// el DHT22 lleva su propio contador porque a veces falla aunque los termopares esten bien
float sumaTbs2 = 0, sumaHR2 = 0;
int   contadorDHT = 0;

unsigned long tickCount = 0;       // cuenta los segundos, sirve para cambiar de pagina
unsigned long ultimoCiclo = 0;     // para muestrear cada segundo sin usar delay()

bool rtcOK = false;            // true solo si se usa el RTC y respondio
DateTime horaArranque;         // hora de compilacion, se usa si no hay RTC

bool sdOK = false;
int  totalRegistros = 0;
int  framesConfirmacion = 0;   // cuantos ciclos mas se muestra el aviso de guardado
bool guardadoConError = false;

// prototipos
DateTime horaActual();
float calibrar(float L, float L0, float L1);
void lcdPrintLinea(uint8_t fila, const String &texto);
float leerTermopar(Adafruit_MAX31856 &tc, const char *nombre);
void imprimirFallaTermopar(const char *nombre, uint8_t falla);
void configurarTermopar(Adafruit_MAX31856 &tc);
float presionSaturacionVapor(float T_C);
float presionAtmosfericaPorAltitud(float Z_m);
PropiedadesPsicrometricas calcularPsicrometria(float Tbs, float Tbh, float P_Pa);
PropiedadesPsicrometricas promediarPropiedades(const PropiedadesPsicrometricas &suma, int n);
void mostrarPaginaPsicrometrica(int pagina, const PropiedadesPsicrometricas &p, float tbs, float tbh);
bool inicializarSD();
int  contarRegistros();
String leerUltimaLinea(File &f);
bool guardarPromedioSD(const DateTime &t, float promTbs, float promTbh, const PropiedadesPsicrometricas &prom,
                       float promTbs2, float promHR2);
void mostrarArchivoCompleto();
void revisarComandoSerial();

void setup() {
  Serial.begin(115200);

  // Los tres CS en alto ANTES de iniciar el bus, para que ningun dispositivo
  // responda mientras se inicializa otro
  pinMode(SD_CS,  OUTPUT); digitalWrite(SD_CS,  HIGH);
  pinMode(TC1_CS, OUTPUT); digitalWrite(TC1_CS, HIGH);
  pinMode(TC2_CS, OUTPUT); digitalWrite(TC2_CS, HIGH);
  SPI.begin(SPI_CLK, SPI_MISO, SPI_MOSI);

  dht.begin();

  lcd.begin(20, 4);
  lcd.print("Iniciando...");

  horaArranque = DateTime(F(__DATE__), F(__TIME__));

#if USAR_RTC
  Wire.begin(21, 22);   // solo el RTC
  Wire.setClock(100000);
  delay(100);
  rtcOK = rtc.begin(&Wire);
  lcd.clear();
  if (!rtcOK) {
    // no se detiene: sigue midiendo con la hora de compilacion
    Serial.println("AVISO: no se encontro el RTC DS3231. Se usa la hora de compilacion.");
    lcd.print("RTC: ERROR");
    lcd.setCursor(0, 1);
    lcd.print("Hora de compilacion");
  } else {
    // si el RTC perdio la hora se ajusta con la de la compilacion
    if (rtc.lostPower()) {
      rtc.adjust(horaArranque);
      Serial.println("El RTC perdio la hora: se ajusto a la de compilacion.");
    }
    lcd.print("RTC OK");
    Serial.println("RTC OK.");
  }
  delay(1500);
#else
  Serial.println("RTC desactivado: la hora es la de compilacion + tiempo encendido.");
  lcd.clear();
  lcd.print("RTC desactivado");
  delay(1500);
#endif

  // tarjeta SD (se inicia antes que los termopares, con los CS ya en alto)
  lcd.clear();
  lcd.print("Iniciando SD...");
  sdOK = inicializarSD();
  lcd.clear();
  if (sdOK) {
    totalRegistros = contarRegistros();
    lcd.print("SD OK  Reg:");
    lcd.print(totalRegistros);
    Serial.print("SD inicializada. Registros existentes: ");
    Serial.println(totalRegistros);
  } else {
    lcd.print("SD: ERROR!");
    Serial.println("ERROR: no se pudo inicializar la tarjeta SD.");
  }
  delay(1500);
  lcd.clear();

  // termopares tipo J con los MAX31856
  lcd.print("Iniciando termopares");
  tc1.begin();
  tc2.begin();
  configurarTermopar(tc1);
  configurarTermopar(tc2);
  delay(300);   // tiempo para la primera conversion en modo continuo

  // se revisa que cada modulo responda y que el termopar este conectado
  uint8_t falla1 = tc1.readFault();
  uint8_t falla2 = tc2.readFault();
  lcd.clear();
  if (falla1) {
    imprimirFallaTermopar("TC1 (Tbs)", falla1);
    lcd.print("TC1 (Tbs): ERROR");
    delay(1500); lcd.clear();
  }
  if (falla2) {
    imprimirFallaTermopar("TC2 (Tbh)", falla2);
    lcd.print("TC2 (Tbh): ERROR");
    delay(1500); lcd.clear();
  }
  if (!falla1 && !falla2) {
    Serial.println("Termopares OK.");
  }

  // presion atmosferica segun la altitud (se calcula una sola vez)
  presionAtmosferica_Pa = presionAtmosfericaPorAltitud(ALTITUD_LOCAL_M);
  lcd.print("Patm:");
  lcd.print(presionAtmosferica_Pa / 1000.0, 2);
  lcd.print("kPa");
  Serial.print("Altitud: "); Serial.print(ALTITUD_LOCAL_M, 0);
  Serial.print(" m  ->  Presion atmosferica: ");
  Serial.print(presionAtmosferica_Pa / 1000.0, 3);
  Serial.println(" kPa");
  delay(1500);
  lcd.clear();

  Serial.println("Envia 'L' por el Monitor Serial para ver el archivo de la SD.");
  ultimoCiclo = millis();
}

void loop() {
  revisarComandoSerial();

  // Se muestrea cada PERIODO_MUESTREO_MS con millis() en vez de delay(1000),
  // asi el tiempo de lectura y de escritura en la SD no alarga el periodo
  // y 600 muestras siguen siendo 10 minutos reales.
  if (millis() - ultimoCiclo < PERIODO_MUESTREO_MS) return;
  ultimoCiclo += PERIODO_MUESTREO_MS;

  DateTime now = horaActual();

  // lectura de los termopares (con el ajuste de calibracion de cada uno)
  float crudoBS = leerTermopar(tc1, "TC1 (Tbs)");
  float crudoBH = leerTermopar(tc2, "TC2 (Tbh)");
  float tempBS = isnan(crudoBS) ? NAN : calibrar(crudoBS, CAL_TBS_L0, CAL_TBS_L1);
  float tempBH = isnan(crudoBH) ? NAN : calibrar(crudoBH, CAL_TBH_L0, CAL_TBH_L1);

  // fila 0 de la LCD: fecha y hora, siempre visible
  char buf[21];
  snprintf(buf, sizeof(buf), "%02d/%02d/%04d %02d:%02d:%02d",
           now.day(), now.month(), now.year(), now.hour(), now.minute(), now.second());
  lcdPrintLinea(0, buf);

  bool lecturaValida = !isnan(tempBS) && !isnan(tempBH);
  PropiedadesPsicrometricas p = {0,0,0,0,0,0,0,0,0};

  if (lecturaValida) {
    p = calcularPsicrometria(tempBS, tempBH, presionAtmosferica_Pa);

    // se suma todo para sacar el promedio despues
    sumaTbs += tempBS;
    sumaTbh += tempBH;
    sumaProp.phi += p.phi;
    sumaProp.Pvs += p.Pvs;
    sumaProp.Pv  += p.Pv;
    sumaProp.Ws  += p.Ws;
    sumaProp.W   += p.W;
    sumaProp.mu  += p.mu;
    sumaProp.v   += p.v;
    sumaProp.h   += p.h;
    sumaProp.Tpr += p.Tpr;
    contadorMuestras++;

    Serial.print(buf);
    Serial.print(" | Tbs:"); Serial.print(tempBS, 2);
    Serial.print(" (crudo "); Serial.print(crudoBS, 2); Serial.print(")");
    Serial.print(" | Tbh:"); Serial.print(tempBH, 2);
    Serial.print(" (crudo "); Serial.print(crudoBH, 2); Serial.print(")");
    Serial.print(" | HR:"); Serial.print(p.phi, 1);
    Serial.print("% | Pvs:"); Serial.print(p.Pvs, 3);
    Serial.print(" | Pv:"); Serial.print(p.Pv, 3);
    Serial.print(" | Ws:"); Serial.print(p.Ws, 5);
    Serial.print(" | W:"); Serial.print(p.W, 5);
    Serial.print(" | mu:"); Serial.print(p.mu, 3);
    Serial.print(" | Veh:"); Serial.print(p.v, 3);
    Serial.print(" | h:"); Serial.print(p.h, 2);
    Serial.print(" | Tpr:"); Serial.println(p.Tpr, 1);
  } else {
    Serial.println("Lectura invalida de algun termopar, se omite esta muestra.");
  }

  // lectura del DHT22 cada 2 s (no da lecturas nuevas mas seguido):
  // se muestra en la LCD y en Serial, y se acumula para la SD
  if (tickCount % DHT_CADA_N_SEGUNDOS == 0) {
    float humedadDHT = dht.readHumidity();
    float tempDHT = dht.readTemperature();
    Serial.print("DHT22 -> ");
    if (!isnan(humedadDHT) && !isnan(tempDHT)) {
      HR2  = humedadDHT;
      Tbs2 = tempDHT;
      sumaTbs2 += Tbs2;
      sumaHR2  += HR2;
      contadorDHT++;
      Serial.print("Tbs2: "); Serial.print(Tbs2, 1); Serial.print(" C");
      Serial.print(" | HR2: "); Serial.print(HR2, 1); Serial.println(" %");
    } else {
      Serial.println("lectura invalida (NaN).");
    }
  }

  // al juntar las 600 muestras se calcula el promedio y se guarda en la SD
  if (contadorMuestras >= MUESTRAS_POR_PROMEDIO) {
    float promTbs = sumaTbs / contadorMuestras;
    float promTbh = sumaTbh / contadorMuestras;
    PropiedadesPsicrometricas prom = promediarPropiedades(sumaProp, contadorMuestras);

    // si el DHT22 no dio ninguna lectura buena en estos 10 min queda en NAN
    float promTbs2 = (contadorDHT > 0) ? sumaTbs2 / contadorDHT : NAN;
    float promHR2  = (contadorDHT > 0) ? sumaHR2  / contadorDHT : NAN;

    bool guardadoOK = guardarPromedioSD(now, promTbs, promTbh, prom, promTbs2, promHR2);
    framesConfirmacion = 3;   // el aviso dura 3 ciclos (unos 3 s)

    if (guardadoOK) {
      totalRegistros++;
      guardadoConError = false;
      Serial.println(">> Promedio de 10 min guardado y verificado en la SD.");
    } else {
      guardadoConError = true;
      Serial.println(">> ERROR: el promedio de 10 min no se pudo guardar en la SD.");
    }

    // se reinician los acumuladores para el siguiente periodo
    sumaTbs = 0; sumaTbh = 0;
    sumaProp = (PropiedadesPsicrometricas){0,0,0,0,0,0,0,0,0};
    contadorMuestras = 0;
    sumaTbs2 = 0; sumaHR2 = 0;
    contadorDHT = 0;
  }

  // filas 1 a 3: primero el aviso de guardado si toca, si no las paginas normales
  if (framesConfirmacion > 0) {
    if (guardadoConError) {
      lcdPrintLinea(1, "  >> ERROR AL <<");
      lcdPrintLinea(2, "  >> GUARDAR!! <<");
      lcdPrintLinea(3, " (promedio 10 min)");
    } else {
      char l2[21];
      snprintf(l2, sizeof(l2), "   Registro #%d", totalRegistros);
      lcdPrintLinea(1, "  >> GUARDADO <<");
      lcdPrintLinea(2, l2);
      lcdPrintLinea(3, " (promedio 10 min)");
    }
    framesConfirmacion--;
  } else {
    int pagina = (tickCount / SEGUNDOS_POR_PAGINA) % NUM_PAGINAS;
    mostrarPaginaPsicrometrica(pagina, p, lecturaValida ? tempBS : NAN, lecturaValida ? tempBH : NAN);
  }

  tickCount++;
}

// Fecha y hora: del RTC si esta activo; si no, la de compilacion mas
// los segundos que lleva encendido el ESP32
DateTime horaActual() {
  if (rtcOK) return rtc.now();
  return horaArranque + TimeSpan((int32_t)(millis() / 1000));
}

// ---- Termopares (MAX31856) ----

// Correccion de dos puntos (hielo y ebullicion) del informe de calibracion:
// T_real = (L - L0) * T_EBULLICION / (L1 - L0)
float calibrar(float L, float L0, float L1) {
  return (L - L0) * T_EBULLICION / (L1 - L0);
}

// Tipo J, filtro de 60 Hz (red electrica de Mexico) y conversion continua,
// para que leer la temperatura no bloquee el programa ~250 ms por sensor
void configurarTermopar(Adafruit_MAX31856 &tc) {
  tc.setThermocoupleType(MAX31856_TCTYPE_J);
  tc.setNoiseFilter(MAX31856_NOISE_FILTER_60HZ);
  tc.setConversionMode(MAX31856_CONTINUOUS);
}

// Lee la temperatura del termopar. Si el MAX31856 reporta una falla
// (termopar abierto, en corto, fuera de rango...) regresa NAN
float leerTermopar(Adafruit_MAX31856 &tc, const char *nombre) {
  float t = tc.readThermocoupleTemperature();
  uint8_t falla = tc.readFault();
  if (falla) {
    imprimirFallaTermopar(nombre, falla);
    return NAN;
  }
  return t;
}

// Explica por Serial que falla reporto el MAX31856
void imprimirFallaTermopar(const char *nombre, uint8_t falla) {
  Serial.print("Falla en "); Serial.print(nombre); Serial.print(": ");
  if (falla == 0xFF) {
    Serial.println("el modulo no responde (revisa SPI, CS y alimentacion).");
    return;
  }
  if (falla & MAX31856_FAULT_CJRANGE) Serial.print("[union fria fuera de rango] ");
  if (falla & MAX31856_FAULT_TCRANGE) Serial.print("[termopar fuera de rango] ");
  if (falla & MAX31856_FAULT_CJHIGH)  Serial.print("[union fria alta] ");
  if (falla & MAX31856_FAULT_CJLOW)   Serial.print("[union fria baja] ");
  if (falla & MAX31856_FAULT_TCHIGH)  Serial.print("[termopar alto] ");
  if (falla & MAX31856_FAULT_TCLOW)   Serial.print("[termopar bajo] ");
  if (falla & MAX31856_FAULT_OVUV)    Serial.print("[sobre/bajo voltaje] ");
  if (falla & MAX31856_FAULT_OPEN)    Serial.print("[termopar abierto/desconectado] ");
  Serial.println();
}

// ---- LCD ----

// Escribe una linea completa en la LCD, rellena con espacios para borrar lo anterior
void lcdPrintLinea(uint8_t fila, const String &texto) {
  String t = texto;
  while (t.length() < 20) t += ' ';
  if (t.length() > 20) t = t.substring(0, 20);
  lcd.setCursor(0, fila);
  lcd.print(t);
}

// Muestra en las filas 1 a 3 la pagina que toca (0 a 3)
void mostrarPaginaPsicrometrica(int pagina, const PropiedadesPsicrometricas &p, float tbs, float tbh) {
  char l1[21], l2[21], l3[21];
  switch (pagina) {
    case 0:
      snprintf(l1, sizeof(l1), "HR: %.1f %%", p.phi);
      snprintf(l2, sizeof(l2), "Pvs: %.3f kPa", p.Pvs);
      snprintf(l3, sizeof(l3), "Pv: %.3f kPa", p.Pv);
      break;
    case 1:
      snprintf(l1, sizeof(l1), "Ws: %.5f kg/kg", p.Ws);
      snprintf(l2, sizeof(l2), "W: %.5f kg/kg", p.W);
      snprintf(l3, sizeof(l3), "mu: %.3f", p.mu);
      break;
    case 2:
      snprintf(l1, sizeof(l1), "Veh: %.3f m3/kgAS", p.v);
      snprintf(l2, sizeof(l2), "h: %.2f kJ/kgAS", p.h);
      snprintf(l3, sizeof(l3), "Tpr: %.1f C", p.Tpr);
      break;
    default:
      // temperaturas de los termopares y datos del DHT22 ("--" si no hay lectura)
      if (isnan(tbs) || isnan(tbh)) snprintf(l1, sizeof(l1), "Tbs:-- Tbh:--");
      else                          snprintf(l1, sizeof(l1), "Tbs:%.1f Tbh:%.1f", tbs, tbh);
      if (isnan(Tbs2)) snprintf(l2, sizeof(l2), "Tbs2: --");
      else             snprintf(l2, sizeof(l2), "Tbs2: %.1f C", Tbs2);
      if (isnan(HR2))  snprintf(l3, sizeof(l3), "HR2: --");
      else             snprintf(l3, sizeof(l3), "HR2: %.1f %%", HR2);
      break;
  }
  lcdPrintLinea(1, l1);
  lcdPrintLinea(2, l2);
  lcdPrintLinea(3, l3);
}

// ---- Ecuaciones de ASHRAE ----

// Presion de saturacion del vapor de agua en Pa a partir de T en C.
// Sobre agua liquida (T >= 0) usa la Ec. 6, sobre hielo (T < 0) la Ec. 5.
float presionSaturacionVapor(float T_C) {
  double T = (double)T_C + 273.15;   // las ecuaciones usan Kelvin
  double lnPws;

  if (T_C >= 0.0) {
    // Ec. 6
    const double C8  = -5800.2206;
    const double C9  =  1.3914993;
    const double C10 = -0.048640239;
    const double C11 =  4.1764768e-5;
    const double C12 = -1.4452093e-8;
    const double C13 =  6.5459673;
    lnPws = C8/T + C9 + C10*T + C11*T*T + C12*T*T*T + C13*log(T);
  } else {
    // Ec. 5
    const double C1 = -5674.5359;
    const double C2 =  6.3925247;
    const double C3 = -0.0096778430;
    const double C4 =  6.2215701e-7;
    const double C5 =  2.0747825e-9;
    const double C6 = -9.4840240e-13;
    const double C7 =  4.1635019;
    lnPws = C1/T + C2 + C3*T + C4*T*T + C5*T*T*T + C6*T*T*T*T + C7*log(T);
  }
  return (float)exp(lnPws);
}

// Presion atmosferica en Pa segun la altitud en m (Ec. 3)
float presionAtmosfericaPorAltitud(float Z_m) {
  double p_kPa = 101.325 * pow(1.0 - 2.25577e-5 * (double)Z_m, 5.2559);
  return (float)(p_kPa * 1000.0);
}

// Calcula las 9 propiedades con Tbs, Tbh (en C) y la presion atmosferica (en Pa)
PropiedadesPsicrometricas calcularPsicrometria(float Tbs, float Tbh, float P_Pa) {
  PropiedadesPsicrometricas r;

  float Pvs_Pa    = presionSaturacionVapor(Tbs);   // saturacion a bulbo seco
  float Pws_bh_Pa = presionSaturacionVapor(Tbh);   // saturacion a bulbo humedo

  // humedad de saturacion a la temperatura de bulbo humedo (Ec. 23)
  float Ws_bh = 0.621945 * Pws_bh_Pa / (P_Pa - Pws_bh_Pa);

  // razon de humedad real con la ecuacion del psicrometro (Ec. 35)
  float W = ((2501.0 - 2.326 * Tbh) * Ws_bh - 1.006 * (Tbs - Tbh))
             / (2501.0 + 1.86 * Tbs - 4.186 * Tbh);
  if (W < 0) W = 0;   // por si el ruido de los sensores da un valor negativo

  // humedad de saturacion a bulbo seco (Ec. 23)
  float Ws = 0.621945 * Pvs_Pa / (P_Pa - Pvs_Pa);

  // presion de vapor real despejada de la definicion de W (Ec. 22)
  float Pv_Pa = (W * P_Pa) / (0.621945 + W);
  if (Pv_Pa < 1.0) Pv_Pa = 1.0;   // evita log(0) en el punto de rocio

  // humedad relativa (Ec. 24)
  float phi = (Pv_Pa / Pvs_Pa) * 100.0;

  // grado de saturacion (Ec. 12)
  float mu = W / Ws;

  // volumen especifico humedo (Ec. 28), R del aire seco = 287.055 J/(kg K)
  float T_db_K = Tbs + 273.15;
  float v = 287.055 * T_db_K * (1.0 + 1.6078 * W) / P_Pa;

  // entalpia (Ec. 32)
  float h = 1.006 * Tbs + W * (2501.0 + 1.86 * Tbs);

  // punto de rocio: Ec. 37 si Pv esta por arriba de la presion de saturacion a 0 C,
  // Ec. 38 si esta por debajo
  float Pv_kPa  = Pv_Pa / 1000.0;
  float Pv0_kPa = presionSaturacionVapor(0.0) / 1000.0;
  float alpha   = log(Pv_kPa);
  float Tpr;
  if (Pv_kPa >= Pv0_kPa) {
    Tpr = 6.54 + 14.526*alpha + 0.7389*alpha*alpha + 0.09486*alpha*alpha*alpha
          + 0.4569 * pow(Pv_kPa, 0.1984);
  } else {
    Tpr = 6.09 + 12.608*alpha + 0.4959*alpha*alpha;
  }

  r.phi = phi;
  r.Pvs = Pvs_Pa / 1000.0;   // se pasan a kPa
  r.Pv  = Pv_Pa  / 1000.0;
  r.Ws  = Ws;
  r.W   = W;
  r.mu  = mu;
  r.v   = v;
  r.h   = h;
  r.Tpr = Tpr;
  return r;
}

// Divide las sumas entre el numero de muestras para sacar el promedio
PropiedadesPsicrometricas promediarPropiedades(const PropiedadesPsicrometricas &suma, int n) {
  PropiedadesPsicrometricas r;
  r.phi = suma.phi / n;
  r.Pvs = suma.Pvs / n;
  r.Pv  = suma.Pv  / n;
  r.Ws  = suma.Ws  / n;
  r.W   = suma.W   / n;
  r.mu  = suma.mu  / n;
  r.v   = suma.v   / n;
  r.h   = suma.h   / n;
  r.Tpr = suma.Tpr / n;
  return r;
}

// ---- Tarjeta SD ----

// Inicia la SD y crea el archivo con su encabezado si todavia no existe.
// El bus SPI ya se inicio en setup() porque lo comparte con los MAX31856.
bool inicializarSD() {
  if (!SD.begin(SD_CS, SPI)) {
    return false;
  }

  if (!SD.exists(ARCHIVO_LOG)) {
    File f = SD.open(ARCHIVO_LOG, FILE_WRITE);
    if (!f) return false;
    f.println("Fecha,Hora,TBS_C,TBH_C,HR_pct,Pvs_kPa,Pv_kPa,Ws_kgkg,W_kgkg,mu,Veh_m3_kgAS,h_kJ_kgAS,Tpr_C,Tbs2_C,HR2_pct");
    f.close();
  }
  return true;
}

// Cuenta los registros del archivo (las lineas menos el encabezado)
int contarRegistros() {
  File f = SD.open(ARCHIVO_LOG, FILE_READ);
  if (!f) return 0;

  int lineas = 0;
  while (f.available()) {
    if ((char)f.read() == '\n') lineas++;
  }
  f.close();

  return (lineas > 0) ? lineas - 1 : 0;
}

// Regresa la ultima linea del archivo. Solo lee los ultimos 250 bytes
// para no recorrer todo el archivo cada vez.
String leerUltimaLinea(File &f) {
  size_t tam = f.size();
  size_t inicio = (tam > 250) ? tam - 250 : 0;
  f.seek(inicio);

  String contenido = "";
  while (f.available()) contenido += (char)f.read();

  // quita los saltos de linea del final
  while (contenido.endsWith("\n") || contenido.endsWith("\r")) {
    contenido.remove(contenido.length() - 1);
  }
  // se queda con lo que hay despues del ultimo salto de linea
  int pos = contenido.lastIndexOf('\n');
  if (pos >= 0) contenido = contenido.substring(pos + 1);
  contenido.trim();
  return contenido;
}

// Guarda el promedio en la SD y despues revisa que de verdad se haya escrito:
// que el archivo haya crecido y que la ultima linea sea igual a la que se mando
bool guardarPromedioSD(const DateTime &t, float promTbs, float promTbh, const PropiedadesPsicrometricas &prom,
                       float promTbs2, float promHR2) {
  if (!sdOK) return false;

  char fecha[11], hora[9], linea[220];

  // si el DHT22 no tuvo lecturas validas la celda queda vacia en el CSV
  char sTbs2[12] = "", sHR2[12] = "";
  if (!isnan(promTbs2)) snprintf(sTbs2, sizeof(sTbs2), "%.1f", promTbs2);
  if (!isnan(promHR2))  snprintf(sHR2,  sizeof(sHR2),  "%.1f", promHR2);

  snprintf(fecha, sizeof(fecha), "%02d/%02d/%04d", t.day(), t.month(), t.year());
  snprintf(hora, sizeof(hora), "%02d:%02d:%02d", t.hour(), t.minute(), t.second());
  snprintf(linea, sizeof(linea),
           "%s,%s,%.2f,%.2f,%.1f,%.3f,%.3f,%.5f,%.5f,%.3f,%.3f,%.2f,%.1f,%s,%s",
           fecha, hora, promTbs, promTbh,
           prom.phi, prom.Pvs, prom.Pv, prom.Ws, prom.W, prom.mu, prom.v, prom.h, prom.Tpr,
           sTbs2, sHR2);

  // tamano del archivo antes de escribir
  uint32_t tamanoAntes = 0;
  File fAntes = SD.open(ARCHIVO_LOG, FILE_READ);
  if (fAntes) { tamanoAntes = fAntes.size(); fAntes.close(); }

  File f = SD.open(ARCHIVO_LOG, FILE_APPEND);
  if (!f) {
    Serial.println("ERROR: no se pudo abrir el archivo para escribir.");
    return false;
  }
  size_t bytesEscritos = f.println(linea);
  f.close();

  if (bytesEscritos == 0) {
    Serial.println("ERROR: se escribieron 0 bytes en la SD.");
    return false;
  }

  // se vuelve a abrir el archivo para comprobar lo que quedo
  File fDespues = SD.open(ARCHIVO_LOG, FILE_READ);
  if (!fDespues) {
    Serial.println("ERROR: no se pudo reabrir el archivo para verificar.");
    return false;
  }
  uint32_t tamanoDespues = fDespues.size();
  String ultimaLinea = leerUltimaLinea(fDespues);
  fDespues.close();

  bool crecio   = (tamanoDespues > tamanoAntes);
  bool coincide = ultimaLinea.equals(String(linea));

  Serial.print("Verificacion -> escrito: \""); Serial.print(linea);
  Serial.print("\" | leido de la SD: \""); Serial.print(ultimaLinea);
  Serial.println("\"");

  return crecio && coincide;
}

// Manda todo el archivo por Serial (comando 'L')
void mostrarArchivoCompleto() {
  File f = SD.open(ARCHIVO_LOG, FILE_READ);
  if (!f) {
    Serial.println("No se pudo abrir el archivo de log.");
    return;
  }
  Serial.println("----- Contenido de " ARCHIVO_LOG " -----");
  while (f.available()) Serial.write(f.read());
  Serial.println("\n----- Fin del archivo -----");
  f.close();
}

void revisarComandoSerial() {
  if (Serial.available()) {
    char cmd = Serial.read();
    if (cmd == 'L' || cmd == 'l') {
      mostrarArchivoCompleto();
    }
  }
}