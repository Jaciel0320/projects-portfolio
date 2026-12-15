/*
  Estacion de temperatura con 2x MLX90614 + RTC DS3231 + LCD 20x4 + SD (SPI)
  ---------------------------------------------------------------------------
  - Muestrea los 2 sensores cada 1 s.
  - Cada 10 muestras (~10 s) calcula el PROMEDIO y lo guarda en la SD junto
    con fecha y hora, en /datos_temp.csv
  - Cada guardado se VERIFICA de verdad: se vuelve a abrir el archivo, se
    compara su tamano antes/despues y se relee la ultima linea para
    confirmar que coincide con lo que se queria guardar.
  - La fila 3 de la LCD muestra el resultado del guardado ("Guardado OK" o
    error) y un contador de registros guardados (persiste entre reinicios,
    porque al arrancar se cuentan las lineas que ya hay en el archivo).
  - Por Serial, si envias el caracter 'L' (Monitor Serial, 115200 baudios),
    se vuelca todo el contenido del archivo para revisarlo desde la PC.

  Conexion de la SD (modulo SPI):
    CS   -> GPIO 5
    CLK  -> GPIO 18
    MISO -> GPIO 19
    MOSI -> GPIO 23
  (Estos son justo los pines default de VSPI en el ESP32, no chocan con el
   I2C de los sensores/RTC en 21,22 ni con los pines de la LCD.)
*/

#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <Adafruit_MLX90614.h>
#include <LiquidCrystal.h>
#include <RTClib.h>

#define TCA9548A_ADDR 0x70

// ---- Pines de la SD ----
#define SD_CS   5
#define SD_CLK  18
#define SD_MISO 19
#define SD_MOSI 23

#define MUESTRAS_POR_PROMEDIO 10        // 10 muestras de 1s = promedio cada 10s
#define ARCHIVO_LOG "/datos_temp.csv"

Adafruit_MLX90614 mlx = Adafruit_MLX90614();
LiquidCrystal lcd(32, 33, 13, 26, 14, 27); // RS, E, D4, D5, D6, D7
RTC_DS3231 rtc;

// ---- Acumuladores para el promedio de 10 s ----
float sumaBS = 0;
float sumaBH = 0;
int contadorMuestras = 0;

// ---- Estado de la SD / log ----
bool sdOK = false;
int  totalRegistros = 0;
int  framesConfirmacion = 0;   // cuantos ciclos (segundos) mas se muestra el mensaje de guardado
bool guardadoConError = false;

// ---- Prototipos ----
void tcaSelect(uint8_t channel);
void lcdPrintLinea(uint8_t fila, const String &texto);
bool inicializarSD();
int  contarRegistros();
String leerUltimaLinea(File &f);
bool guardarPromedioSD(const DateTime &t, float promBS, float promBH);
void mostrarArchivoCompleto();
void revisarComandoSerial();

void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);
  Wire.setClock(50000);
  delay(100);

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

void loop() {
  revisarComandoSerial();

  DateTime now = rtc.now();

  tcaSelect(0);
  float tempBS = mlx.readAmbientTempC(); // Temp. bs = ambiente del sensor 1

  tcaSelect(1);
  float tempBH = mlx.readObjectTempC();  // Temp bh = objeto del sensor 2

  // Solo acumulamos si la lectura es valida (evita que un error I2C
  // (NaN) arruine el promedio de los 10s completos)
  if (!isnan(tempBS) && !isnan(tempBH)) {
    sumaBS += tempBS;
    sumaBH += tempBH;
    contadorMuestras++;
  } else {
    Serial.println("Lectura invalida (NaN), no se cuenta para el promedio.");
  }

  // ---- Filas 0-2: lectura en vivo ----
  char buf[21];
  snprintf(buf, sizeof(buf), "%02d/%02d/%04d %02d:%02d:%02d",
           now.day(), now.month(), now.year(), now.hour(), now.minute(), now.second());
  lcdPrintLinea(0, buf);

  char lineaBS[21];
  snprintf(lineaBS, sizeof(lineaBS), "Temp. bs: %.1f C", tempBS);
  lcdPrintLinea(1, lineaBS);

  char lineaBH[21];
  snprintf(lineaBH, sizeof(lineaBH), "Temp bh: %.1f C", tempBH);
  lcdPrintLinea(2, lineaBH);

  Serial.print(buf);
  Serial.print(" | Temp. bs: "); Serial.print(tempBS);
  Serial.print(" | Temp bh: "); Serial.println(tempBH);

  // ---- Cada 10 muestras validas (~10 s): promediar y guardar en SD ----
  if (contadorMuestras >= MUESTRAS_POR_PROMEDIO) {
    float promBS = sumaBS / contadorMuestras;
    float promBH = sumaBH / contadorMuestras;

    bool guardadoOK = guardarPromedioSD(now, promBS, promBH);
    framesConfirmacion = 3; // el mensaje se muestra 3 ciclos (~3 s)

    if (guardadoOK) {
      totalRegistros++;
      guardadoConError = false;
      Serial.println(">> Promedio guardado y VERIFICADO en la SD.");
    } else {
      guardadoConError = true;
      Serial.println(">> ERROR: el promedio NO se pudo guardar/verificar en la SD.");
    }

    sumaBS = 0;
    sumaBH = 0;
    contadorMuestras = 0;
  }

  // ---- Fila 3: confirmacion de guardado / estado ----
  char msg[21];
  if (framesConfirmacion > 0) {
    if (guardadoConError) {
      snprintf(msg, sizeof(msg), "ERROR AL GUARDAR!");
    } else {
      snprintf(msg, sizeof(msg), "Guardado OK Reg:%d", totalRegistros);
    }
    framesConfirmacion--;
  } else {
    snprintf(msg, sizeof(msg), "SD:%s Reg:%d", sdOK ? "OK" : "ERR", totalRegistros);
  }
  lcdPrintLinea(3, msg);

  delay(1000);
}

// ======================================================
//  LCD: imprime una linea completa (rellena/corta a 20 col)
//  para que nunca queden caracteres viejos pegados
// ======================================================
void lcdPrintLinea(uint8_t fila, const String &texto) {
  String t = texto;
  while (t.length() < 20) t += ' ';
  if (t.length() > 20) t = t.substring(0, 20);
  lcd.setCursor(0, fila);
  lcd.print(t);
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
    f.println("Fecha,Hora,TempBS_prom_C,TempBH_prom_C");
    f.close();
  }
  return true;
}

// Cuenta cuantos registros (lineas, sin contar el encabezado) ya hay
// guardados. Se usa al arrancar para que el contador de la LCD siga
// creciendo aunque el ESP32 se reinicie, y sirve como primera prueba
// de que los datos anteriores realmente sobrevivieron en la SD.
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

// Lee solo el final del archivo (para no tener que leerlo completo cada
// vez) y devuelve la ultima linea completa que contiene.
String leerUltimaLinea(File &f) {
  size_t tam = f.size();
  size_t inicio = (tam > 200) ? tam - 200 : 0;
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

// Guarda una linea con el promedio y VERIFICA que realmente quedo escrita:
//  1) Mide el tamano del archivo antes de escribir.
//  2) Escribe la linea (append) y revisa que se hayan escrito bytes.
//  3) Vuelve a abrir el archivo, mide el tamano de nuevo (debe haber
//     crecido) y relee la ultima linea para comparar que sea EXACTAMENTE
//     la que se acaba de guardar.
bool guardarPromedioSD(const DateTime &t, float promBS, float promBH) {
  if (!sdOK) return false;

  char fecha[11], hora[9], linea[64];
  snprintf(fecha, sizeof(fecha), "%02d/%02d/%04d", t.day(), t.month(), t.year());
  snprintf(hora, sizeof(hora), "%02d:%02d:%02d", t.hour(), t.minute(), t.second());
  snprintf(linea, sizeof(linea), "%s,%s,%.2f,%.2f", fecha, hora, promBS, promBH);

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

  bool crecio    = (tamanoDespues > tamanoAntes);
  bool coincide  = ultimaLinea.equals(String(linea));

  Serial.print("Verificacion -> escrito: \""); Serial.print(linea);
  Serial.print("\" | leido de la SD: \""); Serial.print(ultimaLinea);
  Serial.println("\"");

  return crecio && coincide;
}

// Vuelca por Serial el contenido completo del archivo de log, para
// revisarlo desde el Monitor Serial (enviando 'L') sin tener que sacar
// la tarjeta SD.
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