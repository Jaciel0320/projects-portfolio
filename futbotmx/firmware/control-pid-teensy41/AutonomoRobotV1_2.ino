// =============================================================================
//  CONTROL PID DE VELOCIDAD — 4 MOTORES + 4 ENCODERS
//  TEENSY 4.1
//
//  Movimientos por monitor serial:
//    F = enfrente
//    B = atras
//    I = izquierda
//    D = derecha
//    G = girar
//    S = detener
//
//  Setpoint: 300 RPM
//  Salida serial: RPM y PWM por motor
// =============================================================================


// =============================================================================
// PINES
// =============================================================================

// Motor 1
const int M1_PWM  = 2;
const int M1_IN1  = 4;
const int M1_IN2  = 3;
const int M1_ENCA = 35;
const int M1_ENCB = 34;

// Motor 2
const int M2_PWM  = 8;
const int M2_IN1  = 6;
const int M2_IN2  = 7;
const int M2_ENCA = 37;
const int M2_ENCB = 36;

// Motor 3
const int M3_PWM  = 18;
const int M3_IN1  = 19;
const int M3_IN2  = 20;
const int M3_ENCA = 41;
const int M3_ENCB = 40;

// Motor 4
const int M4_PWM  = 23;
const int M4_IN1  = 22;
const int M4_IN2  = 21;
const int M4_ENCA = 39;
const int M4_ENCB = 38;


// =============================================================================
// ENCODERS
// =============================================================================

const float PPR1 = 202.0;
const float PPR2 = 210.0;
const float PPR3 = 208.0;
const float PPR4 = 204.0;

volatile long pulsos1 = 0;
volatile long pulsos2 = 0;
volatile long pulsos3 = 0;
volatile long pulsos4 = 0;


// =============================================================================
// TIEMPO DE MUESTREO
// =============================================================================

unsigned long tPrev = 0;
const unsigned long intervalo = 50;     // ms
const float Ts = intervalo / 1000.0;    // segundos


// =============================================================================
// SETPOINT
// =============================================================================

float rpmDeseada = 200.0;


// =============================================================================
// VARIABLES RPM
// =============================================================================

float rpm1 = 0;
float rpm2 = 0;
float rpm3 = 0;
float rpm4 = 0;


// =============================================================================
// PID POR MOTOR
// =============================================================================

float Kp = 0.65;
float Ki = 2.0;
float Kd = 0.020;

// Errores previos
float errorPrev1 = 0;
float errorPrev2 = 0;
float errorPrev3 = 0;
float errorPrev4 = 0;

// Integrales
float integral1 = 0;
float integral2 = 0;
float integral3 = 0;
float integral4 = 0;

// PWM calculados
float pwm1 = 0;
float pwm2 = 0;
float pwm3 = 0;
float pwm4 = 0;


// =============================================================================
// LÍMITES PWM
// =============================================================================

const int PWM_MAX = 240;
const int PWM_MIN = 40;

const float INTEGRAL_MAX = 200.0;


// =============================================================================
// MOVIMIENTOS
// =============================================================================
//
// Signo:
//   +1 = delante
//   -1 = reversa
//    0 = motor apagado
//

enum Movimiento {
  DETENIDO,
  ENFRENTE,
  ATRAS,
  IZQUIERDA,
  DERECHA,
  GIRAR
};

Movimiento movimientoActual = DETENIDO;

int dirM1 = 0;
int dirM2 = 0;
int dirM3 = 0;
int dirM4 = 0;


// =============================================================================
// INTERRUPCIONES ENCODER
// =============================================================================

void isrEncoder1() {
  if (digitalReadFast(M1_ENCB) == LOW) pulsos1++;
  else pulsos1--;
}

void isrEncoder2() {
  if (digitalReadFast(M2_ENCB) == LOW) pulsos2++;
  else pulsos2--;
}

void isrEncoder3() {
  if (digitalReadFast(M3_ENCB) == LOW) pulsos3++;
  else pulsos3--;
}

void isrEncoder4() {
  if (digitalReadFast(M4_ENCB) == LOW) pulsos4++;
  else pulsos4--;
}


// =============================================================================
// SETUP
// =============================================================================

void setup() {
  Serial.begin(115200);
  while (!Serial && millis() < 3000);

  configurarMotores();
  configurarEncoders();

  detenerMotores();

  Serial.println("=================================================");
  Serial.println(" CONTROL PID DE RPM - 4 MOTORES");
  Serial.println(" Setpoint: 300 RPM");
  Serial.println(" Comandos:");
  Serial.println("   F = enfrente");
  Serial.println("   B = atras");
  Serial.println("   I = izquierda");
  Serial.println("   D = derecha");
  Serial.println("   G = girar");
  Serial.println("   S = detener");
  Serial.println("=================================================");
  Serial.println("MOV\tRPM1\tPWM1\tRPM2\tPWM2\tRPM3\tPWM3\tRPM4\tPWM4");
}


// =============================================================================
// LOOP PRINCIPAL
// =============================================================================

void loop() {
  leerComandoSerial();

  if (millis() - tPrev >= intervalo) {
    tPrev = millis();

    leerRPM();

    if (movimientoActual == DETENIDO) {
      detenerMotores();
      reiniciarPID();
    } else {
      calcularPID();
      aplicarMovimiento();
    }

    imprimirDatos();
  }
}


// =============================================================================
// CONFIGURACIÓN
// =============================================================================

void configurarMotores() {
  pinMode(M1_PWM, OUTPUT);
  pinMode(M1_IN1, OUTPUT);
  pinMode(M1_IN2, OUTPUT);

  pinMode(M2_PWM, OUTPUT);
  pinMode(M2_IN1, OUTPUT);
  pinMode(M2_IN2, OUTPUT);

  pinMode(M3_PWM, OUTPUT);
  pinMode(M3_IN1, OUTPUT);
  pinMode(M3_IN2, OUTPUT);

  pinMode(M4_PWM, OUTPUT);
  pinMode(M4_IN1, OUTPUT);
  pinMode(M4_IN2, OUTPUT);
}

void configurarEncoders() {
  pinMode(M1_ENCA, INPUT_PULLUP);
  pinMode(M1_ENCB, INPUT_PULLUP);

  pinMode(M2_ENCA, INPUT_PULLUP);
  pinMode(M2_ENCB, INPUT_PULLUP);

  pinMode(M3_ENCA, INPUT_PULLUP);
  pinMode(M3_ENCB, INPUT_PULLUP);

  pinMode(M4_ENCA, INPUT_PULLUP);
  pinMode(M4_ENCB, INPUT_PULLUP);

  attachInterrupt(digitalPinToInterrupt(M1_ENCA), isrEncoder1, RISING);
  attachInterrupt(digitalPinToInterrupt(M2_ENCA), isrEncoder2, RISING);
  attachInterrupt(digitalPinToInterrupt(M3_ENCA), isrEncoder3, RISING);
  attachInterrupt(digitalPinToInterrupt(M4_ENCA), isrEncoder4, RISING);
}


// =============================================================================
// LECTURA SERIAL
// =============================================================================

void leerComandoSerial() {
  if (Serial.available()) {
    char c = Serial.read();

    if (c == 'F' || c == 'f') {
      setMovimiento(ENFRENTE);
    }

    else if (c == 'B' || c == 'b') {
      setMovimiento(ATRAS);
    }

    else if (c == 'I' || c == 'i') {
      setMovimiento(IZQUIERDA);
    }

    else if (c == 'D' || c == 'd') {
      setMovimiento(DERECHA);
    }

    else if (c == 'G' || c == 'g') {
      setMovimiento(GIRAR);
    }

    else if (c == 'S' || c == 's') {
      setMovimiento(DETENIDO);
    }
  }
}


// =============================================================================
// SELECCIÓN DE MOVIMIENTO
// =============================================================================

void setMovimiento(Movimiento mov) {
  movimientoActual = mov;

  reiniciarPID();

  switch (movimientoActual) {
    case ENFRENTE:
      // M1 delante, M2 reversa, M3 reversa, M4 delante
      dirM1 =  1;
      dirM2 =  1;
      dirM3 =  1;
      dirM4 =  1;
      Serial.println("Movimiento: ENFRENTE");
      break;

    case ATRAS:
      // Opuesto a enfrente
      dirM1 = -1;
      dirM2 = -1;
      dirM3 = -1;
      dirM4 = -1;
      Serial.println("Movimiento: ATRAS");
      break;

    case IZQUIERDA:
      // M1 delante, M2 delante, M3 reversa, M4 reversa
      dirM1 =  1;
      dirM2 = -1;
      dirM3 =  1;
      dirM4 = -1;
      Serial.println("Movimiento: IZQUIERDA");
      break;

    case DERECHA:
      // Opuesto a izquierda
      dirM1 = -1;
      dirM2 =  1;
      dirM3 = -1;
      dirM4 =  1;
      Serial.println("Movimiento: DERECHA");
      break;

    case GIRAR:
      // Giro usado en el código anterior
      dirM1 = -1;
      dirM2 = -1;
      dirM3 =  1;
      dirM4 =  1;
      Serial.println("Movimiento: GIRAR");
      break;

    case DETENIDO:
      dirM1 = 0;
      dirM2 = 0;
      dirM3 = 0;
      dirM4 = 0;
      detenerMotores();
      Serial.println("Movimiento: DETENIDO");
      break;
  }
}


// =============================================================================
// LECTURA DE RPM
// =============================================================================

void leerRPM() {
  long c1, c2, c3, c4;

  noInterrupts();

  c1 = pulsos1;
  c2 = pulsos2;
  c3 = pulsos3;
  c4 = pulsos4;

  pulsos1 = 0;
  pulsos2 = 0;
  pulsos3 = 0;
  pulsos4 = 0;

  interrupts();

  rpm1 = (abs(c1) * 60.0) / (PPR1 * Ts);
  rpm2 = (abs(c2) * 60.0) / (PPR2 * Ts);
  rpm3 = (abs(c3) * 60.0) / (PPR3 * Ts);
  rpm4 = (abs(c4) * 60.0) / (PPR4 * Ts);
}


// =============================================================================
// PID
// =============================================================================

float calcularPIDMotor(float rpmReal, float &errorPrev, float &integral) {
  float error = rpmDeseada - rpmReal;

  integral += error * Ts;
  integral = constrain(integral, -INTEGRAL_MAX, INTEGRAL_MAX);

  float derivada = (error - errorPrev) / Ts;

  float salida = Kp * error + Ki * integral + Kd * derivada;

  errorPrev = error;

  salida = constrain(salida, 0, PWM_MAX);

  if (rpmReal < rpmDeseada - 5) {
    if (salida > 0 && salida < PWM_MIN) {
      salida = PWM_MIN;
    }
  }

  return salida;
}

void calcularPID() {
  pwm1 = calcularPIDMotor(rpm1, errorPrev1, integral1);
  pwm2 = calcularPIDMotor(rpm2, errorPrev2, integral2);
  pwm3 = calcularPIDMotor(rpm3, errorPrev3, integral3);
  pwm4 = calcularPIDMotor(rpm4, errorPrev4, integral4);
}

void reiniciarPID() {
  errorPrev1 = 0;
  errorPrev2 = 0;
  errorPrev3 = 0;
  errorPrev4 = 0;

  integral1 = 0;
  integral2 = 0;
  integral3 = 0;
  integral4 = 0;

  pwm1 = 0;
  pwm2 = 0;
  pwm3 = 0;
  pwm4 = 0;
}


// =============================================================================
// CONTROL DE MOTORES
// =============================================================================

void setMotor(int pwmPin, int in1, int in2, float pwm, int direccion) {
  pwm = constrain(pwm, 0, 255);

  if (direccion == 0 || pwm < 5) {
    digitalWrite(in1, LOW);
    digitalWrite(in2, LOW);
    analogWrite(pwmPin, 0);
    return;
  }

  if (direccion > 0) {
    digitalWrite(in1, HIGH);
    digitalWrite(in2, LOW);
  } else {
    digitalWrite(in1, LOW);
    digitalWrite(in2, HIGH);
  }

  analogWrite(pwmPin, (int)pwm);
}

void aplicarMovimiento() {
  setMotor(M1_PWM, M1_IN1, M1_IN2, pwm1, dirM1);
  setMotor(M2_PWM, M2_IN1, M2_IN2, pwm2, dirM2);
  setMotor(M3_PWM, M3_IN1, M3_IN2, pwm3, dirM3);
  setMotor(M4_PWM, M4_IN1, M4_IN2, pwm4, dirM4);
}

void detenerMotores() {
  setMotor(M1_PWM, M1_IN1, M1_IN2, 0, 0);
  setMotor(M2_PWM, M2_IN1, M2_IN2, 0, 0);
  setMotor(M3_PWM, M3_IN1, M3_IN2, 0, 0);
  setMotor(M4_PWM, M4_IN1, M4_IN2, 0, 0);
}


// =============================================================================
// MONITOR SERIAL
// =============================================================================

void imprimirDatos() {
  imprimirNombreMovimiento();
  Serial.print("\t");

  Serial.print(rpm1, 1);
  Serial.print("\t");
  Serial.print(pwm1, 0);
  Serial.print("\t");

  Serial.print(rpm2, 1);
  Serial.print("\t");
  Serial.print(pwm2, 0);
  Serial.print("\t");

  Serial.print(rpm3, 1);
  Serial.print("\t");
  Serial.print(pwm3, 0);
  Serial.print("\t");

  Serial.print(rpm4, 1);
  Serial.print("\t");
  Serial.println(pwm4, 0);
}

void imprimirNombreMovimiento() {
  switch (movimientoActual) {
    case DETENIDO:
      Serial.print("STOP");
      break;

    case ENFRENTE:
      Serial.print("FWD");
      break;

    case ATRAS:
      Serial.print("BACK");
      break;

    case IZQUIERDA:
      Serial.print("LEFT");
      break;

    case DERECHA:
      Serial.print("RIGHT");
      break;

    case GIRAR:
      Serial.print("TURN");
      break;
  }
}