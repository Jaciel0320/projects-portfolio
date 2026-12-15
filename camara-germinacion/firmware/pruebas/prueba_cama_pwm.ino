// =============================================================
// Prueba de la cama caliente con PWM (modulo D4184, canal 1)
// Conexion:
//   ESP32 pin 32  -> PWM1 del modulo
//   ESP32 GND     -> GND del modulo (lado de control)
//   Fuente +      -> V+   y  + de la cama  (mismo borne)
//   Fuente -      -> V-
//   - de la cama  -> LO1
//
// USO: abre el Monitor Serie a 115200 baudios, con "Nueva linea".
//      Escribe un numero de 0 a 100 y presiona Enter:
//      ese sera el ciclo de trabajo (%) de la cama.
//      Escribe 0 para apagarla.
//
// SEGURIDAD:
//   - Ciclo maximo limitado a CICLO_MAX_PCT.
//   - La cama se APAGA SOLA despues de TIEMPO_MAX_MIN minutos.
//   - Sin fusible: solo con alguien presente.
// =============================================================

const int PIN_CAMA = 32;

// ---- Parametros del PWM ----
const int FREQ_HZ    = 100;   // frecuencia del PWM
const int RESOLUCION = 10;    // bits -> valores de 0 a 1023
const int MAX_DUTY   = (1 << RESOLUCION) - 1;

// ---- Limites de seguridad ----
const int CICLO_MAX_PCT        = 100;  // puedes bajarlo, ej. 60
const unsigned long TIEMPO_MAX_MIN = 10;   // apagado automatico

// ---- Datos de tu cama (de tus mediciones) ----
const float POTENCIA_MAX_W = 34.3;     // 12 V^2 / 4.2 ohm

int cicloActual = 0;                    // porcentaje 0-100
unsigned long inicioEncendido = 0;

// Compatibilidad con las dos versiones del nucleo ESP32 de Arduino
void pwmIniciar() {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(PIN_CAMA, FREQ_HZ, RESOLUCION);
#else
  ledcSetup(0, FREQ_HZ, RESOLUCION);
  ledcAttachPin(PIN_CAMA, 0);
#endif
}

void pwmEscribir(int valor) {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(PIN_CAMA, valor);
#else
  ledcWrite(0, valor);
#endif
}

void fijarCiclo(int pct) {
  pct = constrain(pct, 0, CICLO_MAX_PCT);
  cicloActual = pct;
  pwmEscribir(map(pct, 0, 100, 0, MAX_DUTY));
  if (pct > 0) inicioEncendido = millis();

  Serial.print("Ciclo de trabajo: ");
  Serial.print(pct);
  Serial.print(" %   ->  potencia promedio estimada: ");
  Serial.print(POTENCIA_MAX_W * pct / 100.0, 1);
  Serial.println(" W");
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  pwmIniciar();
  fijarCiclo(0);   // arranca APAGADA
  Serial.println("\nPrueba de cama con PWM");
  Serial.println("Escribe un numero de 0 a 100 y Enter. 0 = apagar.");
}

void loop() {
  // Leer comando del Monitor Serie
  if (Serial.available()) {
    String texto = Serial.readStringUntil('\n');
    texto.trim();
    if (texto.length() > 0) {
      fijarCiclo(texto.toInt());
    }
  }

  // Apagado automatico de seguridad
  if (cicloActual > 0 && millis() - inicioEncendido > TIEMPO_MAX_MIN * 60000UL) {
    Serial.println("Tiempo maximo alcanzado: apagando la cama por seguridad.");
    fijarCiclo(0);
  }
}
