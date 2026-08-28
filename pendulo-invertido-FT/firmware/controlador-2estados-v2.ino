/**
 * ============================================================
 *  CONTROLADOR DISCRETO 2 ESTADOS — PÉNDULO INVERTIDO v2
 *  ESP32 + BNO085 + TB6612FNG
 * ============================================================
 *  Estado:   x = [theta, thetaDot_filtrado]
 *  Control:  u[k] = -(K1*theta[k] + K2*thetaDotF[k])
 *
 *  CAMBIOS v2 respecto a v1:
 *    - Filtro pasa-bajos sobre thetaDot (elimina ruido del gyro)
 *    - Ganancias reescaladas con relación K2/K1 correcta (~0.10)
 *    - Impresión serial incluye thetaDotFiltered para diagnóstico
 *
 *  Ts = 0.01 s  (100 Hz)
 *  PWM: 20 kHz, 8 bits, 0–255
 * ============================================================
 *  AJUSTE RÁPIDO:
 *
 *  PASO 1 — Probar K1=500, K2=50, ALPHA=0.7
 *  PASO 2 — Si oscila: bajar K1 a 450, K2 a 55 (más amortiguamiento)
 *  PASO 3 — Si responde lento: subir K1 a 550, mantener K2/K1≈0.10
 *  PASO 4 — Si el gyro sigue ruidoso: subir ALPHA a 0.85
 *  PASO 5 — Si el control responde lento a patadas: bajar ALPHA a 0.5
 *
 *  RELACIÓN CLAVE: K2 ≈ K1 * 0.10
 *  Nunca ajustar K1 y K2 independientemente sin mantener esa relación
 * ============================================================
 */

#include <Wire.h>
#include "SparkFun_BNO080_Arduino_Library.h"

// ─────────────────────────────────────────────────────────────
//  GANANCIAS DEL CONTROLADOR  ← EDITAR AQUÍ
// ─────────────────────────────────────────────────────────────
float K1 = 750.0f;   // Ganancia proporcional al ángulo     [PWM/rad]
float K2 =  1.0f;   // Ganancia proporcional a vel. angular [PWM/(rad/s)]
//
// Relación objetivo: K2/K1 ≈ 0.10
// Pares sugeridos para explorar:
//   K1=600, K2=40   → más rígido, menos amortiguado
//   K1=500, K2=50   → punto de partida recomendado
//   K1=450, K2=55   → más amortiguado
//   K1=400, K2=60   → máximo amortiguamiento práctico

// ─────────────────────────────────────────────────────────────
//  FILTRO PASA-BAJOS SOBRE thetaDot
// ─────────────────────────────────────────────────────────────
// alpha = 0.0 → sin filtro (respuesta máxima, más ruido)
// alpha = 0.5 → balance (recomendado si hay ruido moderado)
// alpha = 0.7 → más suave (recomendado para empezar)
// alpha = 0.9 → muy suave (respuesta lenta a perturbaciones)
//
// Si con K2=50 el robot vibra a alta frecuencia → sube alpha
// Si con K2=50 el robot no reacciona a la patada → baja alpha
const float ALPHA_GYRO = 0.5f;

// ─────────────────────────────────────────────────────────────
//  SENTIDO Y OFFSET
// ─────────────────────────────────────────────────────────────
// +1 o -1: cambia si el robot corrige en dirección opuesta a la caída
const int motorSign = 1;

// Offset angular medido en equilibrio real (grados)
// Ajusta ±0.5° si el robot tiene tendencia a irse a un lado
float thetaOffsetDeg = 2.0f;

// ─────────────────────────────────────────────────────────────
//  PROTECCIÓN POR CAÍDA
// ─────────────────────────────────────────────────────────────
const float FALL_ANGLE_DEG   = 35.0f;  // Detiene motores si |θ| > este valor
const float RECOVER_ANGLE_DEG =  5.0f; // Reanuda control si |θ| < este valor

// ─────────────────────────────────────────────────────────────
//  PARÁMETROS PWM
// ─────────────────────────────────────────────────────────────
const int PWM_MAX  = 255;
const int PWM_FREQ = 20000;  // Hz
const int PWM_RES  = 8;      // bits

// Zona muerta medida por motor y sentido
const int DEAD_LEFT_FWD  = 17;
const int DEAD_LEFT_REV  = 18;
const int DEAD_RIGHT_FWD = 17;
const int DEAD_RIGHT_REV = 17;

// ─────────────────────────────────────────────────────────────
//  PINES — NO MODIFICAR
// ─────────────────────────────────────────────────────────────
// Motor izquierdo (canal A)
#define PWMA_PIN  18
#define AIN1_PIN  17
#define AIN2_PIN   5
#define CH_A       0

// Motor derecho (canal B)
#define PWMB_PIN  15
#define BIN1_PIN   4
#define BIN2_PIN  16
#define CH_B       1

// I²C BNO085
#define SDA_PIN   21
#define SCL_PIN   22

// ─────────────────────────────────────────────────────────────
//  CONSTANTES
// ─────────────────────────────────────────────────────────────
const float TS_MS   = 10.0f;
const float DEG2RAD = M_PI / 180.0f;
const float RAD2DEG = 180.0f / M_PI;

// ─────────────────────────────────────────────────────────────
//  OBJETOS Y VARIABLES GLOBALES
// ─────────────────────────────────────────────────────────────
BNO080 imu;

float angleDeg           = 0.0f;
float angularVelocityDeg = 0.0f;
float theta              = 0.0f;   // rad
float thetaDot           = 0.0f;   // rad/s  (crudo del gyro)
float thetaDotFiltered   = 0.0f;   // rad/s  (filtrado, usado en control)
float u_control          = 0.0f;
int   pwm_out            = 0;
bool  fallen             = false;

unsigned long lastControlTime = 0;

// ─────────────────────────────────────────────────────────────
//  FUNCIONES DE MOTOR
// ─────────────────────────────────────────────────────────────
/**
 * Aplica zona muerta por sentido y satura.
 * Entrada: pwmRaw con signo (−255 a +255)
 * Salida:  pwm con zona muerta aplicada, mismo rango
 *
 * La zona muerta se suma al valor absoluto para que
 * cualquier señal distinta de cero supere la fricción estática.
 * Esto evita que el motor reciba un PWM demasiado bajo para girar.
 */
int applyDeadband(int pwmRaw, int deadFwd, int deadRev) {
  if (pwmRaw == 0) return 0;
  if (pwmRaw > 0) {
    // Mapear [1..255] → [deadFwd..255]
    return map(pwmRaw, 1, 255, deadFwd, 255);
  } else {
    return -map(-pwmRaw, 1, 255, deadRev, 255);
  }
}

void setMotorLeft(int pwmSigned) {
  int pwmAbs = constrain(abs(pwmSigned), 0, PWM_MAX);
  if (pwmSigned > 0) {
    digitalWrite(AIN1_PIN, HIGH);
    digitalWrite(AIN2_PIN, LOW);
  } else if (pwmSigned < 0) {
    digitalWrite(AIN1_PIN, LOW);
    digitalWrite(AIN2_PIN, HIGH);
  } else {
    digitalWrite(AIN1_PIN, LOW);
    digitalWrite(AIN2_PIN, LOW);
  }
  ledcWrite(CH_A, pwmAbs);
}

void setMotorRight(int pwmSigned) {
  int pwmAbs = constrain(abs(pwmSigned), 0, PWM_MAX);
  if (pwmSigned > 0) {
    digitalWrite(BIN1_PIN, HIGH);
    digitalWrite(BIN2_PIN, LOW);
  } else if (pwmSigned < 0) {
    digitalWrite(BIN1_PIN, LOW);
    digitalWrite(BIN2_PIN, HIGH);
  } else {
    digitalWrite(BIN1_PIN, LOW);
    digitalWrite(BIN2_PIN, LOW);
  }
  ledcWrite(CH_B, pwmAbs);
}

void stopMotors() {
  setMotorLeft(0);
  setMotorRight(0);
}

void driveMotors(float uRaw) {
  int uInt = (int)roundf(uRaw);
  uInt = constrain(uInt, -PWM_MAX, PWM_MAX);

  int pwmLeft  = applyDeadband(uInt, DEAD_LEFT_FWD,  DEAD_LEFT_REV);
  int pwmRight = applyDeadband(uInt, DEAD_RIGHT_FWD, DEAD_RIGHT_REV);

  setMotorLeft(pwmLeft);
  setMotorRight(pwmRight);

  pwm_out = uInt;
}

// ─────────────────────────────────────────────────────────────
//  LECTURA DEL BNO085 (sin bloqueo)
// ─────────────────────────────────────────────────────────────
bool readIMU() {
  if (!imu.dataAvailable()) return false;

  // BNO montado boca abajo → invertir pitch y gyroY
  float pitchRaw = -imu.getPitch();    // rad
  float gyroRaw  = -imu.getGyroY();   // rad/s

  float pitchDeg = pitchRaw * RAD2DEG;
  float gyroDeg  = gyroRaw  * RAD2DEG;

  angleDeg           = pitchDeg - thetaOffsetDeg;
  angularVelocityDeg = gyroDeg;

  theta    = angleDeg           * DEG2RAD;
  thetaDot = angularVelocityDeg * DEG2RAD;

  return true;
}

// ─────────────────────────────────────────────────────────────
//  SETUP
// ─────────────────────────────────────────────────────────────
void setup() {
  Serial.begin(115200);
  delay(500);

  Serial.println("\n=== PENDULO INVERTIDO 2 ESTADOS v2 ===");
  Serial.printf("K1=%.1f  K2=%.1f  K2/K1=%.3f\n", K1, K2, K2/K1);
  Serial.printf("ALPHA_GYRO=%.2f  motorSign=%d  offset=%.2f deg\n",
                ALPHA_GYRO, motorSign, thetaOffsetDeg);

  // Pines de dirección
  pinMode(AIN1_PIN, OUTPUT);
  pinMode(AIN2_PIN, OUTPUT);
  pinMode(BIN1_PIN, OUTPUT);
  pinMode(BIN2_PIN, OUTPUT);
  stopMotors();

  // Canales PWM
  ledcSetup(CH_A, PWM_FREQ, PWM_RES);
  ledcAttachPin(PWMA_PIN, CH_A);
  ledcSetup(CH_B, PWM_FREQ, PWM_RES);
  ledcAttachPin(PWMB_PIN, CH_B);

  // I²C y BNO085
  Wire.begin(SDA_PIN, SCL_PIN);
  Wire.setClock(400000);

  if (!imu.begin()) {
    Serial.println("ERROR: BNO085 no encontrado.");
    while (true) delay(1000);
  }

  // 5 ms → 200 Hz internos, asegura dato fresco cada ciclo de 10 ms
  imu.enableRotationVector(5);
  imu.enableGyro(5);

  Serial.println("BNO085 OK");
  Serial.println("angleDeg\tomega_raw\tomega_filt\tu\tpwm");

  // Warm-up: inicializar el filtro con la primera lectura válida
  unsigned long t0 = millis();
  while (millis() - t0 < 1200) {
    if (imu.dataAvailable()) {
      float pitchRaw = -imu.getPitch();
      float gyroRaw  = -imu.getGyroY();
      angleDeg = pitchRaw * RAD2DEG - thetaOffsetDeg;
      thetaDot = gyroRaw;
      thetaDotFiltered = thetaDot;  // Inicializar filtro sin transiente
    }
    delay(5);
  }

  lastControlTime = millis();
}

// ─────────────────────────────────────────────────────────────
//  LOOP
// ─────────────────────────────────────────────────────────────
void loop() {
  unsigned long now = millis();

  // Leer IMU lo más rápido posible, fuera del tick de control
  readIMU();

  // Tick de control cada Ts = 10 ms
  if (now - lastControlTime >= (unsigned long)TS_MS) {
    lastControlTime = now;

    // ── Detección de caída ────────────────────────────────────
    if (fabsf(angleDeg) > FALL_ANGLE_DEG) {
      if (!fallen) {
        fallen = true;
        stopMotors();
        // Reiniciar filtro para evitar transiente al recuperar
        thetaDotFiltered = 0.0f;
        Serial.println(">>> CAIDA — motores detenidos <<<");
      }
      return;
    }

    if (fallen) {
      if (fabsf(angleDeg) < RECOVER_ANGLE_DEG) {
        fallen = false;
        thetaDotFiltered = thetaDot;  // Reiniciar filtro con valor actual
        Serial.println(">>> RECUPERADO — control activo <<<");
      } else {
        stopMotors();
        return;
      }
    }

    // ── Filtro pasa-bajos sobre thetaDot ─────────────────────
    // Ecuación: y[k] = alpha*y[k-1] + (1-alpha)*x[k]
    // alpha alto → más suavizado, menos sensible a perturbaciones rápidas
    // alpha bajo → más ruidoso, pero responde más rápido a patadas
    thetaDotFiltered = ALPHA_GYRO * thetaDotFiltered
                     + (1.0f - ALPHA_GYRO) * thetaDot;

    // ── Ley de control ────────────────────────────────────────
    // u = -(K1*theta + K2*thetaDotFiltrado)
    u_control  = -(K1 * theta + K2 * thetaDotFiltered);
    u_control *= motorSign;
    u_control  = constrain(u_control, -(float)PWM_MAX, (float)PWM_MAX);

    // ── Envío a motores ───────────────────────────────────────
    driveMotors(u_control);

    // ── Telemetría serial ─────────────────────────────────────
    // Columnas: angleDeg | omega_crudo | omega_filtrado | u | pwm_entero
    Serial.printf("%.3f\t%.3f\t%.3f\t%.2f\t%d\n",
                  angleDeg,
                  angularVelocityDeg,
                  thetaDotFiltered * RAD2DEG,
                  u_control,
                  pwm_out);
  }
}
