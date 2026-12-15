// =============================================================
// Prueba del sensor infrarrojo MLX90614 con ESP32
// Lee la temperatura del OBJETO (lo que "ve" el sensor)
// y la temperatura AMBIENTE (la del propio sensor).
// Requiere la libreria "Adafruit MLX90614 Library"
// (Herramientas > Administrar bibliotecas > buscar "MLX90614").
// Conexion: VIN -> 3V3, GND -> GND, SDA -> 21, SCL -> 22
// Direccion I2C: 0x5A
// Monitor Serie a 115200 baudios.
// =============================================================

#include <Wire.h>
#include <Adafruit_MLX90614.h>

const int PIN_SDA = 21;
const int PIN_SCL = 22;

Adafruit_MLX90614 mlx = Adafruit_MLX90614();

void setup() {
  Serial.begin(115200);
  delay(1000);
  Wire.begin(PIN_SDA, PIN_SCL);

  if (!mlx.begin()) {
    Serial.println("No se encontro el MLX90614. Revisa conexiones.");
    while (true) delay(10);          // se detiene aqui
  }

  Serial.print("MLX90614 listo. Emisividad configurada: ");
  Serial.println(mlx.readEmissivity());
  Serial.println();
}

void loop() {
  float tObjeto   = mlx.readObjectTempC();    // superficie que apunta el sensor
  float tAmbiente = mlx.readAmbientTempC();   // temperatura del propio sensor

  Serial.print("Objeto: ");
  Serial.print(tObjeto, 2);
  Serial.print(" C   |   Ambiente (sensor): ");
  Serial.print(tAmbiente, 2);
  Serial.print(" C   |   Diferencia: ");
  Serial.print(tObjeto - tAmbiente, 2);
  Serial.println(" C");

  delay(1000);
}
