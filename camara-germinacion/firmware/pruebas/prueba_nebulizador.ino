// =============================================================
// Prueba simple del nebulizador (sin sensor)
// Modulo D4184 N.2 alimentado a 5 V:
//   V+    -> 5 V del LM2596  y  + del nebulizador (BAT +)
//   V-    -> GND comun
//   LO1   -> - del nebulizador (BAT -)
//   PWM1  -> ESP32 pin 16
//   GND   -> GND del ESP32 (lado de control)
//
// Monitor Serie a 115200 baudios, con "Nueva linea".
// Comandos:
//   on   -> enciende
//   off  -> apaga
// =============================================================

const int PIN_NEBU = 16;

void setup() {
  Serial.begin(115200);
  delay(1000);
  pinMode(PIN_NEBU, OUTPUT);
  digitalWrite(PIN_NEBU, LOW);        // arranca APAGADO
  Serial.println("\nPrueba de nebulizador. Escribe: on / off");
}

void loop() {
  if (Serial.available()) {
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();
    cmd.toLowerCase();

    if (cmd == "on") {
      digitalWrite(PIN_NEBU, HIGH);
      Serial.println("Nebulizador ENCENDIDO");
    } else if (cmd == "off") {
      digitalWrite(PIN_NEBU, LOW);
      Serial.println("Nebulizador APAGADO");
    } else if (cmd.length() > 0) {
      Serial.println("Comando no reconocido. Usa: on / off");
    }
  }
}
