#include <Wire.h>
#include <Adafruit_PWMServoDriver.h>
#include <math.h>

Adafruit_PWMServoDriver pca = Adafruit_PWMServoDriver(0x40);

const int SERVO_FREQ = 50;
const int NUM_SERVOS = 6;

// ===============================
// CANALES DEL PCA9685
// ===============================

int canal[NUM_SERVOS] = {0, 1, 2, 3, 4, 5};

// ===============================
// LÍMITES MECÁNICOS SEGUROS EN PWM
// Estos son tus límites calibrados
// ===============================

int limiteMin[NUM_SERVOS] = {
  150,  // Servo 1
  150,  // Servo 2
  150,  // Servo 3
  215,  // Servo 4
  140,  // Servo 5
  110   // Servo 6 - pinza
};

int limiteMax[NUM_SERVOS] = {
  500,  // Servo 1
  500,  // Servo 2
  500,  // Servo 3
  510,  // Servo 4
  500,  // Servo 5
  240   // Servo 6 - pinza
};

int posicionActual[NUM_SERVOS];

// Más grande = más lento
int velocidad = 10;

// ===============================
// MEDIDAS DEL ROBOT EN mm
// CAMBIA ESTAS MEDIDAS POR LAS REALES
// ===============================

float L1 = 83.0;      // Altura desde base/suelo al primer eje
float L2 = 11.0;      // Altura hasta el eje del hombro
float L3 = 105.0;      // Hombro a codo
float L4 = 100.0;      // Codo a muñeca

// Distancia desde la muñeca hasta la punta del efector final
float Ltool = 130.0;

// Eslabones principales para IK simplificada
float A = L3;
float B = L4;

// ===============================
// CALIBRACIÓN DE SENTIDO Y OFFSET
// Si un servo se mueve al revés, cambia false por true.
// Si una posición queda desfasada, ajusta offsetServo.
// ===============================

bool invertirServo[NUM_SERVOS] = {
  false,  // Servo 1 base
  false,  // Servo 2 hombro
  false,  // Servo 3 codo
  false,  // Servo 4 muñeca
  false,  // Servo 5 orientación muñeca
  false   // Servo 6 pinza
};

float offsetServo[NUM_SERVOS] = {
  90,   // Servo 1
  90,   // Servo 2
  90,   // Servo 3
  90,   // Servo 4
  90,   // Servo 5
  90    // Servo 6
};

// ===============================
// ÁNGULOS DE PINZA
// Ajusta estos dos valores según tu mecanismo.
// Siempre se respetan tus límites PWM.
// ===============================

float anguloPinzaAbierta = 20;
float anguloPinzaCerrada = 90;

// ===============================
// SETUP
// ===============================

void setup() {
  Serial.begin(115200);
  delay(1000);

  Wire.begin(21, 22);   // SDA = 21, SCL = 22 para ESP32

  pca.begin();
  pca.setPWMFreq(SERVO_FREQ);

  delay(500);

  // Colocar todos los servos al centro seguro
  for (int i = 0; i < NUM_SERVOS; i++) {
    posicionActual[i] = (limiteMin[i] + limiteMax[i]) / 2;
    pca.setPWM(canal[i], 0, posicionActual[i]);
    delay(300);
  }

  imprimirMenu();
}

// ===============================
// LOOP
// ===============================

void loop() {
  if (Serial.available()) {
    String entrada = Serial.readStringUntil('\n');
    entrada.trim();
    entrada.toLowerCase();

    if (entrada == "menu") {
      imprimirMenu();
      return;
    }

    if (entrada.startsWith("xyz")) {
      procesarXYZ(entrada);
      return;
    }

    if (entrada == "abrir" || entrada == "pinza abrir") {
      abrirPinza();
      return;
    }

    if (entrada == "cerrar" || entrada == "pinza cerrar") {
      cerrarPinza();
      return;
    }

    if (entrada.startsWith("pinza")) {
      procesarPinza(entrada);
      return;
    }

    // Control manual: "servo angulo"
    procesarEntradaServoManual(entrada);
  }
}

// ===============================
// MENÚ
// ===============================

void imprimirMenu() {
  Serial.println();
  Serial.println("===== ROBOT 6 GDL - CINEMATICA INVERSA SIMPLE =====");
  Serial.println();
  Serial.println("Comando por coordenada:");
  Serial.println("  xyz x y z");
  Serial.println("Ejemplo:");
  Serial.println("  xyz 200 0 120");
  Serial.println();
  Serial.println("Control manual de servos:");
  Serial.println("  servo angulo");
  Serial.println("Ejemplo:");
  Serial.println("  1 90");
  Serial.println("  6 40");
  Serial.println();
  Serial.println("Control de pinza:");
  Serial.println("  abrir");
  Serial.println("  cerrar");
  Serial.println("  pinza 50");
  Serial.println();
  Serial.println("IMPORTANTE:");
  Serial.println("  Las coordenadas estan en mm.");
  Serial.println("  Cambia L1, L2, L3 y L4 por las medidas reales.");
  Serial.println("  Ltool ya esta como 130 mm.");
  Serial.println();
  mostrarLimites();
  Serial.println("===================================================");
  Serial.println();
}

void mostrarLimites() {
  Serial.println("Limites seguros PWM:");

  for (int i = 0; i < NUM_SERVOS; i++) {
    int centro = (limiteMin[i] + limiteMax[i]) / 2;

    Serial.print("Servo ");
    Serial.print(i + 1);
    Serial.print(" | Min: ");
    Serial.print(limiteMin[i]);
    Serial.print(" | Centro: ");
    Serial.print(centro);
    Serial.print(" | Max: ");
    Serial.println(limiteMax[i]);
  }
}

// ===============================
// CONTROL MANUAL
// Formato: "1 90"
// ===============================

void procesarEntradaServoManual(String entrada) {
  int espacio = entrada.indexOf(' ');

  if (espacio == -1) {
    Serial.println("Error: usa formato correcto.");
    Serial.println("Ejemplos: 1 90, xyz 200 0 120, abrir, cerrar");
    return;
  }

  int numeroServo = entrada.substring(0, espacio).toInt();
  float angulo = entrada.substring(espacio + 1).toFloat();

  if (numeroServo < 1 || numeroServo > NUM_SERVOS) {
    Serial.println("Error: el servo debe ser del 1 al 6.");
    return;
  }

  if (angulo < 0 || angulo > 180) {
    Serial.println("Error: el angulo debe estar entre 0 y 180 grados.");
    return;
  }

  moverServoAGrados(numeroServo - 1, angulo);
}

// ===============================
// CONTROL DE PINZA
// ===============================

void abrirPinza() {
  Serial.println("Abriendo pinza...");
  moverServoAGrados(5, anguloPinzaAbierta);
}

void cerrarPinza() {
  Serial.println("Cerrando pinza...");
  moverServoAGrados(5, anguloPinzaCerrada);
}

void procesarPinza(String entrada) {
  entrada.replace("pinza", "");
  entrada.trim();

  float angulo = entrada.toFloat();

  if (angulo < 0 || angulo > 180) {
    Serial.println("Error: usa pinza con angulo entre 0 y 180.");
    Serial.println("Ejemplo: pinza 60");
    return;
  }

  Serial.print("Moviendo pinza a ");
  Serial.print(angulo);
  Serial.println(" grados.");

  moverServoAGrados(5, angulo);
}

// ===============================
// PROCESAR XYZ
// Formato: "xyz 200 0 120"
// ===============================

void procesarXYZ(String entrada) {
  entrada.replace("xyz", "");
  entrada.trim();

  int e1 = entrada.indexOf(' ');
  int e2 = entrada.indexOf(' ', e1 + 1);

  if (e1 == -1 || e2 == -1) {
    Serial.println("Error: usa formato xyz x y z.");
    Serial.println("Ejemplo: xyz 200 0 120");
    return;
  }

  float x = entrada.substring(0, e1).toFloat();
  float y = entrada.substring(e1 + 1, e2).toFloat();
  float z = entrada.substring(e2 + 1).toFloat();

  Serial.println();
  Serial.println("Calculando cinematica inversa...");
  Serial.print("X objetivo: "); Serial.println(x);
  Serial.print("Y objetivo: "); Serial.println(y);
  Serial.print("Z objetivo: "); Serial.println(z);

  calcularIK(x, y, z);
}

// ===============================
// CINEMÁTICA INVERSA SIMPLIFICADA
// Objetivo: llevar la punta del efector a x,y,z
// La herramienta mide Ltool = 130 mm
// ===============================

void calcularIK(float x, float y, float z) {
  A = L3;
  B = L4;

  // Servo 1: giro de base
  float theta1 = atan2(y, x) * 180.0 / PI;

  // Distancia radial al objetivo
  float rObjetivo = sqrt(x * x + y * y);

  // Centro de muñeca.
  // Asumimos herramienta apuntando horizontalmente hacia adelante.
  float rMuneca = rObjetivo - Ltool;

  // Altura de muñeca respecto al eje del hombro
  float zMuneca = z - (L1 + L2);

  // Distancia hombro-muñeca
  float D = sqrt(rMuneca * rMuneca + zMuneca * zMuneca);

  Serial.print("r objetivo: "); Serial.println(rObjetivo);
  Serial.print("r muneca: "); Serial.println(rMuneca);
  Serial.print("z muneca: "); Serial.println(zMuneca);
  Serial.print("D hombro-muneca: "); Serial.println(D);

  if (rMuneca < 0) {
    Serial.println("ERROR: el punto esta demasiado cerca.");
    Serial.println("La distancia radial debe ser mayor que Ltool = 130 mm.");
    return;
  }

  if (D > (A + B)) {
    Serial.println("ERROR: punto fuera de alcance. Esta demasiado lejos.");
    return;
  }

  if (D < fabs(A - B)) {
    Serial.println("ERROR: punto fuera de alcance. Esta demasiado cerca.");
    return;
  }

  // Ley de cosenos para el codo
  float cosTheta3 = (D * D - A * A - B * B) / (2.0 * A * B);
  cosTheta3 = limitarFloat(cosTheta3, -1.0, 1.0);

  float theta3Rad = acos(cosTheta3);

  // Hombro
  float alpha = atan2(zMuneca, rMuneca);
  float beta = atan2(B * sin(theta3Rad), A + B * cos(theta3Rad));

  float theta2Rad = alpha - beta;

  float theta2 = theta2Rad * 180.0 / PI;
  float theta3 = theta3Rad * 180.0 / PI;

  // Muñeca para mantener aproximadamente horizontal el efector
  float theta4 = -(theta2 + theta3);

  // Conversión a ángulos de servo
  float servo1 = theta1 + 90.0;
  float servo2 = theta2 + 90.0;
  float servo3 = theta3;
  float servo4 = theta4 + 90.0;

  // Servo 5 se deja centrado por ahora.
  // Más adelante puede usarse para orientar la muñeca.
  float servo5 = 90.0;

  Serial.println();
  Serial.println("Angulos calculados antes de mover:");
  Serial.print("Servo 1 base: "); Serial.println(servo1);
  Serial.print("Servo 2 hombro: "); Serial.println(servo2);
  Serial.print("Servo 3 codo: "); Serial.println(servo3);
  Serial.print("Servo 4 muneca: "); Serial.println(servo4);
  Serial.print("Servo 5 orientacion: "); Serial.println(servo5);
  Serial.println("Servo 6 pinza: no cambia en xyz");

  // Validar ángulos antes de mover
  if (!anguloServoValido(servo1) ||
      !anguloServoValido(servo2) ||
      !anguloServoValido(servo3) ||
      !anguloServoValido(servo4) ||
      !anguloServoValido(servo5)) {

    Serial.println("ERROR: la coordenada produce angulos fuera de 0 a 180.");
    Serial.println("No se movera el robot para proteger los servos.");
    return;
  }

  // Movimiento del robot hacia la coordenada
  if (!moverServoAGrados(0, servo1)) return;
  if (!moverServoAGrados(1, servo2)) return;
  if (!moverServoAGrados(2, servo3)) return;
  if (!moverServoAGrados(3, servo4)) return;
  if (!moverServoAGrados(4, servo5)) return;

  // Servo 6 no se mueve aquí porque es la pinza.
  // Para agarrar usa: cerrar
  // Para soltar usa: abrir

  Serial.println("Movimiento XYZ terminado.");
}

// ===============================
// VALIDACIONES
// ===============================

bool anguloServoValido(float angulo) {
  if (angulo < 0.0 || angulo > 180.0) {
    return false;
  }
  return true;
}

float limitarFloat(float valor, float minimo, float maximo) {
  if (valor < minimo) return minimo;
  if (valor > maximo) return maximo;
  return valor;
}

// ===============================
// MOVIMIENTO SEGURO DE SERVOS
// Respeta siempre limiteMin y limiteMax
// ===============================

bool moverServoAGrados(int servo, float angulo) {
  if (servo < 0 || servo >= NUM_SERVOS) {
    Serial.println("ERROR: servo inexistente.");
    return false;
  }

  if (invertirServo[servo]) {
    angulo = 180.0 - angulo;
  }

  angulo = angulo + offsetServo[servo] - 90.0;

  if (angulo < 0.0 || angulo > 180.0) {
    Serial.print("ERROR: Servo ");
    Serial.print(servo + 1);
    Serial.print(" fuera de rango despues de offset/inversion. Angulo = ");
    Serial.println(angulo);
    Serial.println("No se movera este servo.");
    return false;
  }

  int objetivoPWM = convertirGradosAPWM(servo, angulo);

  Serial.print("Moviendo Servo ");
  Serial.print(servo + 1);
  Serial.print(" a ");
  Serial.print(angulo);
  Serial.print(" grados -> PWM ");
  Serial.println(objetivoPWM);

  moverServoSuave(servo, objetivoPWM);
  return true;
}

int convertirGradosAPWM(int servo, float angulo) {
  int pwm = map((int)angulo, 0, 180, limiteMin[servo], limiteMax[servo]);

  // Protección final: nunca salir de los límites mecánicos PWM
  if (pwm < limiteMin[servo]) {
    pwm = limiteMin[servo];
  }

  if (pwm > limiteMax[servo]) {
    pwm = limiteMax[servo];
  }

  return pwm;
}

void moverServoSuave(int servo, int objetivo) {
  // Protección extra
  if (objetivo < limiteMin[servo]) {
    objetivo = limiteMin[servo];
  }

  if (objetivo > limiteMax[servo]) {
    objetivo = limiteMax[servo];
  }

  while (posicionActual[servo] != objetivo) {
    if (posicionActual[servo] < objetivo) {
      posicionActual[servo]++;
    }
    else if (posicionActual[servo] > objetivo) {
      posicionActual[servo]--;
    }

    // Última protección antes de mandar PWM
    if (posicionActual[servo] < limiteMin[servo]) {
      posicionActual[servo] = limiteMin[servo];
    }

    if (posicionActual[servo] > limiteMax[servo]) {
      posicionActual[servo] = limiteMax[servo];
    }

    pca.setPWM(canal[servo], 0, posicionActual[servo]);
    delay(velocidad);
  }
}