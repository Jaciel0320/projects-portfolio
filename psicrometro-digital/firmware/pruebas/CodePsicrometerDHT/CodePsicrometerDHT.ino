/*
  Psicrometro digital ESP32
  ---------------------------------------------------------------------------
  Hardware: 2x MLX90614 (via TCA9548A) + RTC DS3231 + LCD 20x4 + SD (SPI) + DHT22
    - Sensor 1 (canal 0 del TCA9548A): temperatura ambiente -> BULBO SECO (Tbs)
    - Sensor 2 (canal 1 del TCA9548A): temperatura de objeto (mecha humeda)
                                        -> BULBO HUMEDO (Tbh). Se sigue
                                        midiendo y guardando, pero YA NO se
                                        usa para calcular la psicrometria.
    - DHT22 (pin D4): su humedad relativa (HR) se usa junto con Tbs para
      calcular las propiedades psicrometricas (en vez de usar Tbh).

  A partir de Tbs y la HR del DHT22 se calculan las propiedades psicrometricas
  con las ecuaciones de ASHRAE Handbook - Fundamentals (2017), Capitulo 1:
  "Psychrometrics". Numeros de ecuacion citados en los comentarios.

  Propiedades calculadas (unidades de la tabla):
    phi  - Humedad relativa                         (%)
    Pvs  - Presion de saturacion a Tbs               (kPa)
    Pv   - Presion de vapor parcial real             (kPa)
    Ws   - Humedad de saturacion a Tbs               (kg vapor / kg aire seco)
    W    - Razon de humedad real                     (kg vapor / kg aire seco)
    mu   - Grado de saturacion                       (adimensional)
    Veh  - Volumen especifico humedo                 (m3 / kg aire seco)
    h    - Entalpia especifica                       (kJ / kg aire seco)
    Tpr  - Temperatura de punto de rocio              (C)

  Comportamiento:
    - Se muestrea cada 1 s.
    - LCD fila 0: fecha y hora, SIEMPRE visible.
    - LCD filas 1-3: van alternando de 3 en 3 entre las 9 propiedades,
      cambiando de "pagina" cada 3 s (hay 3 paginas -> ciclo completo 9 s).
    - DHT22 en el pin D4 (GPIO4): su lectura cruda (temp. y HR ambiental) solo
      se imprime por Serial (no se guarda en SD ni se muestra en LCD), pero su
      HR SI se usa como entrada para el calculo psicrometrico (junto con Tbs).
    - Cada 600 muestras validas (~10 min) se promedian TODAS las propiedades
      (y Tbs/Tbh) y se guardan en la SD, con fecha y hora, VERIFICANDO que
      la escritura realmente quedo en el archivo.
    - Justo despues de guardar, las filas 1-3 muestran "GUARDADO OK" (o el
      error) durante ~3 s, y despues la pantalla regresa a ciclar las
      propiedades donde se habia quedado.
    - Por Serial (115200 baudios): cada segundo se imprime todo el detalle,
      y enviando 'L' se vuelca el archivo completo de la SD para revisarlo.

  Conexion de la SD (modulo SPI):
    CS -> GPIO 5   CLK -> GPIO 18   MISO -> GPIO 19   MOSI -> GPIO 23
*/

#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <math.h>
#include <Adafruit_MLX90614.h>
#include <LiquidCrystal.h>
#include <RTClib.h>
#include <DHT.h>          // Libreria "DHT sensor library" de Adafruit (necesita "Adafruit Unified Sensor")

#define TCA9548A_ADDR 0x70

// ---- Pines de la SD ----
#define SD_CS   5
#define SD_CLK  18
#define SD_MISO 19
#define SD_MOSI 23

#define MUESTRAS_POR_PROMEDIO 600     // 600 muestras de 1 s = promedio cada 10 min
#define ARCHIVO_LOG "/psicrometria.csv"
#define SEGUNDOS_POR_PAGINA 3         // cuanto tiempo se muestra cada pagina en la LCD

// ---- Ubicacion (para la presion atmosferica local) ----
#define ALTITUD_LOCAL_M 2262.0        // Chapingo, Texcoco, Edo. Mex.

// ---- DHT22: solo se reporta por Serial (no se guarda en SD ni se ve en LCD) ----
#define DHT_PIN  4
#define DHT_TIPO DHT22

Adafruit_MLX90614 mlx = Adafruit_MLX90614();
LiquidCrystal lcd(13,14,27,26,33,32);//(32, 33, 26, 27, 14, 13); // RS, E, D4, D5, D6, D7
RTC_DS3231 rtc;
DHT dht(DHT_PIN, DHT_TIPO);

// ======================================================
//  Estructura con las 9 propiedades psicrometricas
// ======================================================
struct PropiedadesPsicrometricas {
  float phi;  // Humedad relativa (%)
  float Pvs;  // Presion de saturacion a Tbs (kPa)
  float Pv;   // Presion de vapor parcial real (kPa)
  float Ws;   // Humedad de saturacion a Tbs (kg vp/kg AS)
  float W;    // Razon de humedad real (kg vp/kg AS)
  float mu;   // Grado de saturacion (adimensional)
  float v;    // Volumen especifico humedo (m3/kg AS)
  float h;    // Entalpia especifica (kJ/kg AS)
  float Tpr;  // Temperatura de punto de rocio (C)
};

// ---- Variables globales de estado ----
float presionAtmosferica_Pa = 0;

float sumaTbs = 0, sumaTbh = 0;
PropiedadesPsicrometricas sumaProp = {0,0,0,0,0,0,0,0,0};
int contadorMuestras = 0;

unsigned long tickCount = 0;   // se incrementa 1 vez por segundo, mueve el paginado

bool sdOK = false;
int  totalRegistros = 0;
int  framesConfirmacion = 0;
bool guardadoConError = false;

// ---- Prototipos ----
void tcaSelect(uint8_t channel);
void lcdPrintLinea(uint8_t fila, const String &texto);
float presionSaturacionVapor(float T_C);
float presionAtmosfericaPorAltitud(float Z_m);
PropiedadesPsicrometricas calcularPsicrometria(float Tbs, float HR_pct, float P_Pa);
PropiedadesPsicrometricas promediarPropiedades(const PropiedadesPsicrometricas &suma, int n);
void mostrarPaginaPsicrometrica(int pagina, const PropiedadesPsicrometricas &p);
bool inicializarSD();
int  contarRegistros();
String leerUltimaLinea(File &f);
bool guardarPromedioSD(const DateTime &t, float promTbs, float promTbh, const PropiedadesPsicrometricas &prom);
void mostrarArchivoCompleto();
void revisarComandoSerial();

// ======================================================
//  SETUP
// ======================================================
void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);
  Wire.setClock(50000);
  delay(100);

  dht.begin(); // DHT22 en el pin D4 (solo se reporta por Serial)

  lcd.begin(20, 4);
  lcd.print("Iniciando...");

  if (!rtc.begin()) {
    Serial.println("No se encontro el RTC DS3231");
    lcd.clear();
    lcd.print("Error RTC");
    while (1) delay(10);
  }

  if (rtc.lostPower()) {
    rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
  }

  tcaSelect(0);
  bool s1ok = mlx.begin();

  tcaSelect(1);
  bool s2ok = mlx.begin();

  lcd.clear();
  if (!s1ok) { lcd.print("Sensor 1: ERROR"); delay(1500); lcd.clear(); }
  if (!s2ok) { lcd.print("Sensor 2: ERROR"); delay(1500); lcd.clear(); }

  // ---- Presion atmosferica local (ASHRAE Fundamentals, Ec. 3) ----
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

  // ---- Inicializar la SD ----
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

  Serial.println("Envia 'L' por el Monitor Serial para volcar el archivo de log completo.");
}

// ======================================================
//  LOOP
// ======================================================
void loop() {
  revisarComandoSerial();

  DateTime now = rtc.now();

  tcaSelect(0);
  float tempBS = mlx.readAmbientTempC()+1; // Bulbo seco (Tbs)

  tcaSelect(1);
  float tempBH = mlx.readObjectTempC()+0.45;  // Bulbo humedo (Tbh) - ya no se usa en el calculo, solo se sigue registrando

  // ---- DHT22 (pin D4): su lectura cruda solo se imprime por Serial, pero
  //      la HR SI se usa mas abajo para el calculo psicrometrico ----
  float humedadDHT = dht.readHumidity();
  float tempDHT = dht.readTemperature();
  Serial.print("DHT22 -> ");
  if (!isnan(humedadDHT) && !isnan(tempDHT)) {
    Serial.print("Temp amb: "); Serial.print(tempDHT, 1); Serial.print(" C");
    Serial.print(" | HR amb: "); Serial.print(humedadDHT, 1); Serial.println(" %");
  } else {
    Serial.println("lectura invalida (NaN).");
  }

  // ---- Fila 0: fecha y hora (siempre) ----
  char buf[21];
  snprintf(buf, sizeof(buf), "%02d/%02d/%04d %02d:%02d:%02d",
           now.day(), now.month(), now.year(), now.hour(), now.minute(), now.second());
  lcdPrintLinea(0, buf);

  bool lecturaValida = !isnan(tempBS) && !isnan(tempBH) && !isnan(humedadDHT);
  PropiedadesPsicrometricas p = {0,0,0,0,0,0,0,0,0};

  if (lecturaValida) {
    p = calcularPsicrometria(tempBS, humedadDHT, presionAtmosferica_Pa);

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
    Serial.print(" | Tbh:"); Serial.print(tempBH, 2);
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
    Serial.println("Lectura invalida (NaN) de algun sensor, se omite esta muestra.");
  }

  // ---- Cada 600 muestras validas (~10 min): promediar y guardar en SD ----
  if (contadorMuestras >= MUESTRAS_POR_PROMEDIO) {
    float promTbs = sumaTbs / contadorMuestras;
    float promTbh = sumaTbh / contadorMuestras;
    PropiedadesPsicrometricas prom = promediarPropiedades(sumaProp, contadorMuestras);

    bool guardadoOK = guardarPromedioSD(now, promTbs, promTbh, prom);
    framesConfirmacion = 3; // el aviso se muestra 3 ciclos (~3 s)

    if (guardadoOK) {
      totalRegistros++;
      guardadoConError = false;
      Serial.println(">> Promedio de 10 min guardado y VERIFICADO en la SD.");
    } else {
      guardadoConError = true;
      Serial.println(">> ERROR: el promedio de 10 min NO se pudo guardar/verificar en la SD.");
    }

    sumaTbs = 0; sumaTbh = 0;
    sumaProp = (PropiedadesPsicrometricas){0,0,0,0,0,0,0,0,0};
    contadorMuestras = 0;
  }

  // ---- Filas 1-3: aviso de guardado (temporal) o paginado normal ----
  if (framesConfirmacion > 0) {
    if (guardadoConError) {
      lcdPrintLinea(1, "  >> ERROR AL <<");
      lcdPrintLinea(2, "  >> GUARDAR!! <<");
      lcdPrintLinea(3, "  (promedio 10 min)");
    } else {
      char l2[21];
      snprintf(l2, sizeof(l2), "   Registro #%d", totalRegistros);
      lcdPrintLinea(1, "  >> GUARDADO <<");
      lcdPrintLinea(2, l2);
      lcdPrintLinea(3, "  (promedio 10 min)");
    }
    framesConfirmacion--;
  } else {
    int pagina = (tickCount / SEGUNDOS_POR_PAGINA) % 3; // cambia de pagina cada SEGUNDOS_POR_PAGINA
    mostrarPaginaPsicrometrica(pagina, p);
  }

  tickCount++;
  delay(1000);
}

// ======================================================
//  LCD: imprime una linea completa (rellena/corta a 20 col)
// ======================================================
void lcdPrintLinea(uint8_t fila, const String &texto) {
  String t = texto;
  while (t.length() < 20) t += ' ';
  if (t.length() > 20) t = t.substring(0, 20);
  lcd.setCursor(0, fila);
  lcd.print(t);
}

// Muestra en las filas 1-3 la pagina de propiedades que corresponda (0,1,2)
void mostrarPaginaPsicrometrica(int pagina, const PropiedadesPsicrometricas &p) {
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
    default:
      snprintf(l1, sizeof(l1), "Veh: %.3f m3/kgAS", p.v);
      snprintf(l2, sizeof(l2), "h: %.2f kJ/kgAS", p.h);
      snprintf(l3, sizeof(l3), "Tpr: %.1f C", p.Tpr);
      break;
  }
  lcdPrintLinea(1, l1);
  lcdPrintLinea(2, l2);
  lcdPrintLinea(3, l3);
}

// ======================================================
//  Ecuaciones ASHRAE (Fundamentals 2017, Cap. 1: Psychrometrics)
// ======================================================

// Presion de saturacion del vapor de agua puro. Ec. 5 (hielo) y Ec. 6 (agua).
// Entrada: temperatura en C. Salida: presion en Pa.
float presionSaturacionVapor(float T_C) {
  double T = (double)T_C + 273.15; // Kelvin
  double lnPws;

  if (T_C >= 0.0) {
    // Ec. 6: sobre agua liquida, 0 a 200 C
    const double C8  = -5800.2206;
    const double C9  =  1.3914993;
    const double C10 = -0.048640239;
    const double C11 =  4.1764768e-5;
    const double C12 = -1.4452093e-8;
    const double C13 =  6.5459673;
    lnPws = C8/T + C9 + C10*T + C11*T*T + C12*T*T*T + C13*log(T);
  } else {
    // Ec. 5: sobre hielo, -100 a 0 C
    const double C1 = -5674.5359;
    const double C2 =  6.3925247;
    const double C3 = -0.0096778430;
    const double C4 =  6.2215701e-7;
    const double C5 =  2.0747825e-9;
    const double C6 = -9.4840240e-13;
    const double C7 =  4.1635019;
    lnPws = C1/T + C2 + C3*T + C4*T*T + C5*T*T*T + C6*T*T*T*T + C7*log(T);
  }
  return (float)exp(lnPws); // Pa
}

// Presion atmosferica estandar en funcion de la altitud. Ec. 3.
// Entrada: altitud en m. Salida: presion en Pa.
float presionAtmosfericaPorAltitud(float Z_m) {
  double p_kPa = 101.325 * pow(1.0 - 2.25577e-5 * (double)Z_m, 5.2559);
  return (float)(p_kPa * 1000.0);
}

// Calcula las 9 propiedades psicrometricas a partir de bulbo seco (Tbs, C),
// la humedad relativa medida por el DHT22 (HR_pct, %) y la presion
// atmosferica local (P_Pa, Pa).
PropiedadesPsicrometricas calcularPsicrometria(float Tbs, float HR_pct, float P_Pa) {
  PropiedadesPsicrometricas r;

  float Pvs_Pa = presionSaturacionVapor(Tbs); // saturacion a bulbo seco, Ec. 5/6

  // Presion de vapor parcial real, directo de la definicion de humedad
  // relativa (Ec. 24: HR = Pv/Pvs  ->  Pv = HR*Pvs)
  float Pv_Pa = (HR_pct / 100.0) * Pvs_Pa;
  if (Pv_Pa < 1.0) Pv_Pa = 1.0; // evita log(0) mas adelante (punto de rocio)

  // Razon de humedad real W, Ec. 22
  float W = 0.621945 * Pv_Pa / (P_Pa - Pv_Pa);
  if (W < 0) W = 0; // proteccion ante ruido del sensor

  // Humedad de saturacion a bulbo seco (Ws), Ec. 23 -> columna "Ws" de la tabla
  float Ws = 0.621945 * Pvs_Pa / (P_Pa - Pvs_Pa);

  // Humedad relativa: ya es el dato medido, se reporta igual que las demas
  float phi = HR_pct;

  // Grado de saturacion, Ec. 12
  float mu = W / Ws;

  // Volumen especifico humedo, Ec. 28 (R_da = 287.055 J/(kg*K))
  float T_db_K = Tbs + 273.15;
  float v = 287.055 * T_db_K * (1.0 + 1.6078 * W) / P_Pa;

  // Entalpia especifica, Ec. 32
  float h = 1.006 * Tbs + W * (2501.0 + 1.86 * Tbs);

  // Temperatura de punto de rocio, Ec. 37 (0 a 93 C) y Ec. 38 (-60 a 0 C)
  float Pv_kPa  = Pv_Pa / 1000.0;
  float Pv0_kPa = presionSaturacionVapor(0.0) / 1000.0; // ~0.6112 kPa
  float alpha   = log(Pv_kPa);
  float Tpr;
  if (Pv_kPa >= Pv0_kPa) {
    Tpr = 6.54 + 14.526*alpha + 0.7389*alpha*alpha + 0.09486*alpha*alpha*alpha
          + 0.4569 * pow(Pv_kPa, 0.1984);
  } else {
    Tpr = 6.09 + 12.608*alpha + 0.4959*alpha*alpha;
  }

  r.phi = phi;
  r.Pvs = Pvs_Pa / 1000.0; // Pa -> kPa
  r.Pv  = Pv_Pa  / 1000.0; // Pa -> kPa
  r.Ws  = Ws;
  r.W   = W;
  r.mu  = mu;
  r.v   = v;
  r.h   = h;
  r.Tpr = Tpr;
  return r;
}

// Divide cada campo acumulado entre n muestras para obtener el promedio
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

// ======================================================
//  Funciones de la tarjeta SD
// ======================================================

bool inicializarSD() {
  SPI.begin(SD_CLK, SD_MISO, SD_MOSI, SD_CS);
  if (!SD.begin(SD_CS)) {
    return false;
  }

  if (!SD.exists(ARCHIVO_LOG)) {
    File f = SD.open(ARCHIVO_LOG, FILE_WRITE);
    if (!f) return false;
    f.println("Fecha,Hora,TBS_C,TBH_C,HR_pct,Pvs_kPa,Pv_kPa,Ws_kgkg,W_kgkg,mu,Veh_m3_kgAS,h_kJ_kgAS,Tpr_C");
    f.close();
  }
  return true;
}

int contarRegistros() {
  File f = SD.open(ARCHIVO_LOG, FILE_READ);
  if (!f) return 0;

  int lineas = 0;
  while (f.available()) {
    if ((char)f.read() == '\n') lineas++;
  }
  f.close();

  return (lineas > 0) ? lineas - 1 : 0; // se resta el encabezado
}

String leerUltimaLinea(File &f) {
  size_t tam = f.size();
  size_t inicio = (tam > 250) ? tam - 250 : 0;
  f.seek(inicio);

  String contenido = "";
  while (f.available()) contenido += (char)f.read();

  while (contenido.endsWith("\n") || contenido.endsWith("\r")) {
    contenido.remove(contenido.length() - 1);
  }
  int pos = contenido.lastIndexOf('\n');
  if (pos >= 0) contenido = contenido.substring(pos + 1);
  contenido.trim();
  return contenido;
}

// Guarda el promedio de 10 minutos y VERIFICA que realmente quedo escrito
bool guardarPromedioSD(const DateTime &t, float promTbs, float promTbh, const PropiedadesPsicrometricas &prom) {
  if (!sdOK) return false;

  char fecha[11], hora[9], linea[200];
  snprintf(fecha, sizeof(fecha), "%02d/%02d/%04d", t.day(), t.month(), t.year());
  snprintf(hora, sizeof(hora), "%02d:%02d:%02d", t.hour(), t.minute(), t.second());
  snprintf(linea, sizeof(linea),
           "%s,%s,%.2f,%.2f,%.1f,%.3f,%.3f,%.5f,%.5f,%.3f,%.3f,%.2f,%.1f",
           fecha, hora, promTbs, promTbh,
           prom.phi, prom.Pvs, prom.Pv, prom.Ws, prom.W, prom.mu, prom.v, prom.h, prom.Tpr);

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

// ======================================================
//  Multiplexor I2C (TCA9548A)
// ======================================================
void tcaSelect(uint8_t channel) {
  if (channel > 7) return;
  Wire.beginTransmission(TCA9548A_ADDR);
  Wire.write(1 << channel);
  Wire.endTransmission();
}
