// =============================================================
// Prueba del modulo microSD con ESP32
// Conexion:
//   VCC  -> VIN (5 V) si el modulo trae regulador; si no, 3V3
//   GND  -> GND
//   SCK  -> 18
//   MISO (DO / SDO) -> 19
//   MOSI (DI / SDI) -> 23
//   CS   -> 5
// La tarjeta debe estar formateada en FAT32.
// Monitor Serie a 115200 baudios.
// =============================================================

#include <SPI.h>
#include <SD.h>

const int SD_CS = 5;
const char* ARCHIVO = "/prueba.csv";

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("\nPrueba de microSD");

  if (!SD.begin(SD_CS)) {
    Serial.println("ERROR: no se pudo iniciar la SD.");
    Serial.println("Revisa: tarjeta insertada, FAT32, cables MISO/MOSI, alimentacion.");
    while (true) delay(10);
  }

  // Informacion de la tarjeta
  uint8_t tipo = SD.cardType();
  Serial.print("Tipo de tarjeta: ");
  if (tipo == CARD_MMC)       Serial.println("MMC");
  else if (tipo == CARD_SD)   Serial.println("SD");
  else if (tipo == CARD_SDHC) Serial.println("SDHC");
  else                        Serial.println("desconocido");
  Serial.print("Tamano: ");
  Serial.print(SD.cardSize() / (1024 * 1024));
  Serial.println(" MB");

  // Escribir
  File f = SD.open(ARCHIVO, FILE_WRITE);
  if (!f) { Serial.println("ERROR al crear el archivo."); while (true) delay(10); }
  f.println("n,milisegundos");
  for (int i = 1; i <= 5; i++) {
    f.print(i); f.print(","); f.println(millis());
    delay(100);
  }
  f.close();
  Serial.println("Archivo escrito.");

  // Leer de regreso
  f = SD.open(ARCHIVO);
  if (!f) { Serial.println("ERROR al leer el archivo."); while (true) delay(10); }
  Serial.println("Contenido de " + String(ARCHIVO) + ":");
  while (f.available()) Serial.write(f.read());
  f.close();

  Serial.println("\nPrueba de SD completada correctamente.");
}

void loop() {}
