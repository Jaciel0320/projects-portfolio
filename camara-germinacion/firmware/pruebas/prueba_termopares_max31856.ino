// =============================================================
// Prueba de los 2 termopares tipo J con MAX31856
// Conexion (los dos modulos comparten SCK, SDO y SDI):
//   VIN/VCC -> 3V3     GND -> GND
//   SCK -> 25    SDO -> 26    SDI -> 13
//   CS modulo 1 (1 cm) -> 27
//   CS modulo 2 (3 cm) -> 14
// Libreria: "Adafruit MAX31856" (acepta tambien "Adafruit BusIO")
// Monitor Serie a 115200 baudios.
// =============================================================

#include <Adafruit_MAX31856.h>

const int TC_SCK = 25;
const int TC_SO  = 26;   // SDO del modulo
const int TC_SI  = 13;   // SDI del modulo
const int TC1_CS = 27;
const int TC2_CS = 14;

// Adafruit_MAX31856(CS, SDI, SDO, SCK)
Adafruit_MAX31856 tc1(TC1_CS, TC_SI, TC_SO, TC_SCK);
Adafruit_MAX31856 tc2(TC2_CS, TC_SI, TC_SO, TC_SCK);

bool ok1 = false, ok2 = false;

void imprimirFallas(uint8_t f) {
  if (f & MAX31856_FAULT_CJRANGE) Serial.print(" [union fria fuera de rango]");
  if (f & MAX31856_FAULT_TCRANGE) Serial.print(" [termopar fuera de rango]");
  if (f & MAX31856_FAULT_CJHIGH)  Serial.print(" [union fria alta]");
  if (f & MAX31856_FAULT_CJLOW)   Serial.print(" [union fria baja]");
  if (f & MAX31856_FAULT_TCHIGH)  Serial.print(" [termopar alto]");
  if (f & MAX31856_FAULT_TCLOW)   Serial.print(" [termopar bajo]");
  if (f & MAX31856_FAULT_OVUV)    Serial.print(" [sobre/bajo voltaje]");
  if (f & MAX31856_FAULT_OPEN)    Serial.print(" [TERMOPAR ABIERTO: revisa cables]");
}

void leer(const char* nombre, Adafruit_MAX31856 &tc, bool ok) {
  Serial.print(nombre);
  if (!ok) { Serial.println("NO INICIALIZADO"); return; }

  float t  = tc.readThermocoupleTemperature();
  float cj = tc.readCJTemperature();          // temperatura del chip (union fria)
  uint8_t f = tc.readFault();

  Serial.print("Termopar: ");   Serial.print(t, 2);
  Serial.print(" C   Chip: ");  Serial.print(cj, 2); Serial.print(" C");
  if (f) imprimirFallas(f);
  Serial.println();
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("\nPrueba de termopares tipo J (MAX31856)");

  ok1 = tc1.begin();
  ok2 = tc2.begin();
  Serial.print("Modulo 1 (1 cm): "); Serial.println(ok1 ? "OK" : "NO ENCONTRADO");
  Serial.print("Modulo 2 (3 cm): "); Serial.println(ok2 ? "OK" : "NO ENCONTRADO");

  if (ok1) tc1.setThermocoupleType(MAX31856_TCTYPE_J);
  if (ok2) tc2.setThermocoupleType(MAX31856_TCTYPE_J);
  Serial.println();
}

void loop() {
  leer("1 cm -> ", tc1, ok1);
  leer("3 cm -> ", tc2, ok2);
  Serial.println();
  delay(2000);
}
