// =============================================================
// Escáner I2C para ESP32
// Busca dispositivos en el bus I2C (SDA = 21, SCL = 22)
// y muestra la dirección de cada uno en el Monitor Serie.
// Monitor Serie a 115200 baudios.
// =============================================================

#include <Wire.h>

const int PIN_SDA = 21;
const int PIN_SCL = 22;

void setup() {
  Serial.begin(115200);
  delay(1000);                       // tiempo para abrir el Monitor Serie
  Wire.begin(PIN_SDA, PIN_SCL);      // inicia el bus I2C en esos pines
  Serial.println("\nEscaner I2C - ESP32");
}

void loop() {
  int encontrados = 0;
  Serial.println("Buscando dispositivos...");

  // Las direcciones I2C validas van de 1 a 126
  for (byte direccion = 1; direccion < 127; direccion++) {
    Wire.beginTransmission(direccion);
    byte error = Wire.endTransmission();   // 0 = alguien respondio

    if (error == 0) {
      Serial.print("  Dispositivo encontrado en 0x");
      if (direccion < 16) Serial.print("0");
      Serial.println(direccion, HEX);
      encontrados++;
    }
  }

  if (encontrados == 0) {
    Serial.println("  Ningun dispositivo. Revisa cables, alimentacion y SDA/SCL.");
  } else {
    Serial.print("  Total: ");
    Serial.println(encontrados);
  }

  Serial.println();
  delay(5000);                       // repite cada 5 segundos
}
