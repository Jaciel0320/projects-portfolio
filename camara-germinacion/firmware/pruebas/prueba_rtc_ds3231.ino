// =============================================================
// Prueba del RTC DS3231 con ESP32
// Lee fecha, hora y la temperatura interna del DS3231.
// Requiere la libreria "RTClib" de Adafruit
// (Herramientas > Administrar bibliotecas > buscar "RTClib").
// Conexion: VCC -> 3V3, GND -> GND, SDA -> 21, SCL -> 22
// Monitor Serie a 115200 baudios.
// =============================================================

#include <Wire.h>
#include <RTClib.h>

const int PIN_SDA = 21;
const int PIN_SCL = 22;

RTC_DS3231 rtc;

const char* diasSemana[7] = {"Domingo", "Lunes", "Martes", "Miercoles",
                             "Jueves", "Viernes", "Sabado"};

void setup() {
  Serial.begin(115200);
  delay(1000);
  Wire.begin(PIN_SDA, PIN_SCL);

  if (!rtc.begin()) {
    Serial.println("No se encontro el RTC. Revisa conexiones.");
    while (true) delay(10);          // se detiene aqui
  }

  // Si el RTC perdio la hora (pila nueva, sin pila o primera vez),
  // lo ajusta con la fecha y hora en que se COMPILO este programa.
  if (rtc.lostPower()) {
    Serial.println("El RTC perdio la hora. Ajustando con la hora de compilacion...");
    rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
  }

  // Para forzar el ajuste aunque no haya perdido la hora,
  // quita las // de la linea siguiente, sube el programa una vez,
  // y despues vuelve a ponerlas y sube de nuevo:
  // rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));

  Serial.println("RTC listo.\n");
}

void loop() {
  DateTime ahora = rtc.now();

  // Fecha: dd/mm/aaaa
  Serial.print(diasSemana[ahora.dayOfTheWeek()]);
  Serial.print(" ");
  imprimir2(ahora.day());   Serial.print("/");
  imprimir2(ahora.month()); Serial.print("/");
  Serial.print(ahora.year());

  // Hora: hh:mm:ss
  Serial.print("  ");
  imprimir2(ahora.hour());   Serial.print(":");
  imprimir2(ahora.minute()); Serial.print(":");
  imprimir2(ahora.second());

  // Temperatura interna del DS3231 (resolucion 0.25 C)
  Serial.print("   Temp RTC: ");
  Serial.print(rtc.getTemperature());
  Serial.println(" C");

  delay(1000);
}

// Imprime numeros con dos digitos (ej. 7 -> 07)
void imprimir2(int numero) {
  if (numero < 10) Serial.print("0");
  Serial.print(numero);
}
