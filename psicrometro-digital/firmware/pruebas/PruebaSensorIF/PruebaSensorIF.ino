#include <Wire.h>
#include <Adafruit_MLX90614.h>

#define TCA9548A_ADDR 0x70

Adafruit_MLX90614 mlx = Adafruit_MLX90614();

void tcaSelect(uint8_t channel) {
  if (channel > 7) return;
  Wire.beginTransmission(TCA9548A_ADDR);
  Wire.write(1 << channel);
  Wire.endTransmission();
}

void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);
  Wire.setClock(50000);
  delay(100);

  tcaSelect(0);
  if (!mlx.begin()) Serial.println("Sensor 1 no detectado.");
  else Serial.println("Sensor 1 OK.");

  tcaSelect(1);
  if (!mlx.begin()) Serial.println("Sensor 2 no detectado.");
  else Serial.println("Sensor 2 OK.");
}

void loop() {
  tcaSelect(0);
  Serial.print("Sensor 1 - Temp ambiente: ");
  Serial.print(mlx.readAmbientTempC());
  Serial.print(" °C   Temp objeto: ");
  Serial.print(mlx.readObjectTempC());
  Serial.println(" °C");

  tcaSelect(1);
  Serial.print("Sensor 2 - Temp ambiente: ");
  Serial.print(mlx.readAmbientTempC());
  Serial.print(" °C   Temp objeto: ");
  Serial.print(mlx.readObjectTempC());
  Serial.println(" °C");

  Serial.println("--------------------------");
  delay(1000);
}