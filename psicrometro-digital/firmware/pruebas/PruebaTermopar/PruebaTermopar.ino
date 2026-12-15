//Prueba Termopar 

#include <Adafruit_MAX31856.h>

Adafruit_MAX31856 termopar(4);  // pin CS en D5

void setup() {
  Serial.begin(115200);
  if (!termopar.begin()) {
    Serial.println("No se encontro el MAX31856, revisa conexiones");
    while (1);
  }
  termopar.setThermocoupleType(MAX31856_TCTYPE_J);
}

void loop() {
  float temp = termopar.readThermocoupleTemperature();
  Serial.print("Temperatura: ");
  Serial.print(temp);
  Serial.println(" C");

  uint8_t falla = termopar.readFault();
  if (falla) Serial.println("Falla: revisa el termopar (desconectado o invertido)");

  delay(1000);
}