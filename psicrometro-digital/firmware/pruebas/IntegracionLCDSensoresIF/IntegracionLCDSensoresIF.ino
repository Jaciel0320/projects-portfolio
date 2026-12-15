#include <Wire.h>
#include <Adafruit_MLX90614.h>
#include <LiquidCrystal.h>

#define TCA9548A_ADDR 0x70

Adafruit_MLX90614 mlx = Adafruit_MLX90614();
LiquidCrystal lcd(19, 23, 13, 26, 14, 27); // RS, E, D4, D5, D6, D7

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

  lcd.begin(20, 4);
  lcd.print("Iniciando sensores...");

  tcaSelect(0);
  bool s1ok = mlx.begin();

  tcaSelect(1);
  bool s2ok = mlx.begin();

  lcd.clear();
  if (!s1ok) { lcd.setCursor(0, 0); lcd.print("Sensor 1: ERROR"); }
  if (!s2ok) { lcd.setCursor(0, 1); lcd.print("Sensor 2: ERROR"); }
  if (!s1ok || !s2ok) delay(2000);

  lcd.clear();
}

void loop() {
  tcaSelect(0);
  float amb1 = mlx.readAmbientTempC();
  float obj1 = mlx.readObjectTempC();

  tcaSelect(1);
  float amb2 = mlx.readAmbientTempC();
  float obj2 = mlx.readObjectTempC();

  // Fila 0: Sensor 1 - ambiente
  lcd.setCursor(0, 0);
  lcd.print("S1 Amb: ");
  lcd.print(amb1, 1);
  lcd.print(" C   ");

  // Fila 1: Sensor 1 - objeto
  lcd.setCursor(0, 1);
  lcd.print("S1 Obj: ");
  lcd.print(obj1, 1);
  lcd.print(" C   ");

  // Fila 2: Sensor 2 - ambiente
  lcd.setCursor(0, 2);
  lcd.print("S2 Amb: ");
  lcd.print(amb2, 1);
  lcd.print(" C   ");

  // Fila 3: Sensor 2 - objeto
  lcd.setCursor(0, 3);
  lcd.print("S2 Obj: ");
  lcd.print(obj2, 1);
  lcd.print(" C   ");

  Serial.print("S1 Amb: "); Serial.print(amb1);
  Serial.print(" Obj: "); Serial.println(obj1);
  Serial.print("S2 Amb: "); Serial.print(amb2);
  Serial.print(" Obj: "); Serial.println(obj2);

  delay(1000);
}