#include <Wire.h>
#include <Adafruit_MLX90614.h>
#include <LiquidCrystal.h>
#include <RTClib.h>

#define TCA9548A_ADDR 0x70

Adafruit_MLX90614 mlx = Adafruit_MLX90614();
LiquidCrystal lcd(32, 33, 13, 26, 14, 27); // RS, E, D4, D5, D6, D7
RTC_DS3231 rtc;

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
  lcd.print("Iniciando...");

  if (!rtc.begin()) {
    Serial.println("No se encontro el RTC DS3231");
    lcd.clear();
    lcd.print("Error RTC");
    while (1) delay(10);
  }

  if (rtc.lostPower()) {
    // Ajusta la hora a la de compilacion (solo la primera vez, o si se quito la pila)
    rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
  }

  tcaSelect(0);
  bool s1ok = mlx.begin();

  tcaSelect(1);
  bool s2ok = mlx.begin();

  lcd.clear();
  if (!s1ok) { lcd.print("Sensor 1: ERROR"); delay(1500); lcd.clear(); }
  if (!s2ok) { lcd.print("Sensor 2: ERROR"); delay(1500); lcd.clear(); }
}

void loop() {
  DateTime now = rtc.now();

  tcaSelect(0);
  float tempBS = mlx.readAmbientTempC(); // Temp. bs = ambiente del sensor 1

  tcaSelect(1);
  float tempBH = mlx.readObjectTempC(); // Temp bh = objeto del sensor 2

  // Fila 0: fecha y hora
  char buf[21];
  snprintf(buf, sizeof(buf), "%02d/%02d/%04d %02d:%02d",
           now.day(), now.month(), now.year(), now.hour(), now.minute());
  lcd.setCursor(0, 0);
  lcd.print(buf);

  // Fila 1: Temp. bs
  lcd.setCursor(0, 1);
  lcd.print("Temp. bs: ");
  lcd.print(tempBS, 1);
  lcd.print(" C   ");

  // Fila 2: Temp bh
  lcd.setCursor(0, 2);
  lcd.print("Temp bh: ");
  lcd.print(tempBH, 1);
  lcd.print(" C   ");

  Serial.print(buf);
  Serial.print(" | Temp. bs: "); Serial.print(tempBS);
  Serial.print(" | Temp bh: "); Serial.println(tempBH);

  delay(1000);
}