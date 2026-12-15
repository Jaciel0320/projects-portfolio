// =============================================================
// Prueba conjunta: RTC DS3231 + BME280 + MLX90614 con ESP32
// Los tres comparten el bus I2C (SDA = 21, SCL = 22, a 3.3 V).
//   RTC DS3231 -> 0x68
//   BME280     -> 0x76
//   MLX90614   -> 0x5A
//
// Librerias necesarias (Herramientas > Administrar bibliotecas):
//   - RTClib                      (Adafruit)
//   - Adafruit BME280 Library     (instala tambien "Adafruit Unified Sensor")
//   - Adafruit MLX90614 Library
//
// Monitor Serie a 115200 baudios.
// Imprime una linea por lectura, separada por comas (formato CSV),
// para que despues sea facil guardarla en la microSD o pegarla en Excel.
// =============================================================

#include <Wire.h>
#include <RTClib.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BME280.h>
#include <Adafruit_MLX90614.h>

// ---------- Pines y direcciones ----------
const int PIN_SDA = 21;
const int PIN_SCL = 22;
const uint8_t DIR_BME280 = 0x76;

// ---------- Intervalo de lectura ----------
const unsigned long INTERVALO_MS = 2000;   // cada 2 segundos

// ---------- Objetos de los sensores ----------
RTC_DS3231 rtc;
Adafruit_BME280 bme;
Adafruit_MLX90614 mlx = Adafruit_MLX90614();

// Indicadores de que cada sensor arranco bien
bool okRTC = false;
bool okBME = false;
bool okMLX = false;

void setup() {
  Serial.begin(115200);
  delay(1000);
  Wire.begin(PIN_SDA, PIN_SCL);

  Serial.println("\n=== Prueba RTC + BME280 + MLX90614 ===");

  // --- RTC ---
  okRTC = rtc.begin();
  if (okRTC) {
    if (rtc.lostPower()) {
      Serial.println("RTC sin hora. Ajustando con la hora de compilacion...");
      rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
    }
    Serial.println("RTC .......... OK");
  } else {
    Serial.println("RTC .......... NO ENCONTRADO");
  }

  // --- BME280 ---
  okBME = bme.begin(DIR_BME280, &Wire);
  Serial.println(okBME ? "BME280 ....... OK" : "BME280 ....... NO ENCONTRADO (prueba 0x77?)");

  // --- MLX90614 ---
  okMLX = mlx.begin();
  Serial.println(okMLX ? "MLX90614 ..... OK" : "MLX90614 ..... NO ENCONTRADO");

  Serial.println();

  // Encabezado de columnas (CSV)
  Serial.println("fecha,hora,T_aire_C,HR_pct,P_hPa,T_superficie_C,T_mlx_amb_C,T_rtc_C");
}

void loop() {
  static unsigned long ultimo = 0;
  if (millis() - ultimo < INTERVALO_MS) return;
  ultimo = millis();

  // ---------- Fecha y hora ----------
  if (okRTC) {
    DateTime t = rtc.now();
    char fecha[11], hora[9];
    snprintf(fecha, sizeof(fecha), "%04d-%02d-%02d", t.year(), t.month(), t.day());
    snprintf(hora,  sizeof(hora),  "%02d:%02d:%02d", t.hour(), t.minute(), t.second());
    Serial.print(fecha); Serial.print(",");
    Serial.print(hora);  Serial.print(",");
  } else {
    Serial.print("NA,NA,");
  }

  // ---------- BME280: aire ----------
  if (okBME) {
    float tAire = bme.readTemperature();          // C
    float hr    = bme.readHumidity();             // %
    float pres  = bme.readPressure() / 100.0F;    // Pa -> hPa
    Serial.print(tAire, 2); Serial.print(",");
    Serial.print(hr, 1);    Serial.print(",");
    Serial.print(pres, 1);  Serial.print(",");

    // TAREA PARA TI (Unidad 1, psicrometria):
    // con tAire y hr calcula aqui el deficit de presion de vapor (VPD, en kPa)
    // y el punto de rocio. Pista: primero la presion de vapor de saturacion
    // con la ecuacion de Tetens. Despues agregalo como columna nueva.
  } else {
    Serial.print("NA,NA,NA,");
  }

  // ---------- MLX90614: superficie ----------
  if (okMLX) {
    Serial.print(mlx.readObjectTempC(), 2);  Serial.print(",");
    Serial.print(mlx.readAmbientTempC(), 2); Serial.print(",");
  } else {
    Serial.print("NA,NA,");
  }

  // ---------- Temperatura interna del RTC ----------
  if (okRTC) {
    Serial.println(rtc.getTemperature(), 2);
  } else {
    Serial.println("NA");
  }
}
