//Rutina del robot de 6 GDL
#include <Wire.h>
#include <Adafruit_PWMServoDriver.h>

Adafruit_PWMServoDriver pca = Adafruit_PWMServoDriver(0x40);

#define NUM_SERVOS 6

// Canales de la PCA9685
int canales[NUM_SERVOS] = {
  0,  // servo 1
  1,  // servo 2
  2,  // servo 3
  3,  // servo 4
  4,  // servo 5
  5   // servo 6 - pinza
};

// Límites mecánicos en pulsos PWM según tu imagen
int limiteMin[NUM_SERVOS] = {
  150,  // servo 1
  150,  // servo 2
  150,  // servo 3
  215,  // servo 4
  140,  // servo 5
  110   // servo 6 - pinza
};

int limiteMax[NUM_SERVOS] = {
  500,  // servo 1
  500,  // servo 2
  500,  // servo 3
  510,  // servo 4
  500,  // servo 5
  230   // servo 6 - pinza
};

// Estados en grados
//Tomar el bloque en pos 1 y llevarlo a pos 2
int estado1[NUM_SERVOS] = {125, 132, 155, 125, 180, 0};    //posición 1 y abre pinza 
int estado2[NUM_SERVOS] = {125, 132, 155, 125, 180, 105};   //cierra pinza
int estado3[NUM_SERVOS] = {80, 80, 150, 120, 180, 105};    //posición 3
int estado4[NUM_SERVOS] = {0, 120, 155, 105, 180, 105};     //Posición 4
int estado5[NUM_SERVOS] = {0, 120, 155, 105, 180, 0};       //abre la pinza    
int estado6[NUM_SERVOS] = {90, 90, 90, 90, 90, 90};       //regresa a posición media

//Tomar el bloque de posicion 2 y llevarlo a mano
int estado7[NUM_SERVOS] = {0,120,155,105,180,0};    //posición 1 y abre pinza 
int estado8[NUM_SERVOS] = {0,135,155,120,180,0};   //cierra pinza
int estado9[NUM_SERVOS] = {0,135,155,120,180,110};    //posición 3
int estado10[NUM_SERVOS] = {180, 100, 100, 55, 180, 110};     //Posición 4
int estado11[NUM_SERVOS] = {180, 100, 100, 55, 180, 0};       //abre la pinza    
int estado12[NUM_SERVOS] = {90, 90, 90, 90, 90, 90};       //regresa a posición media

//mano
int estado13[NUM_SERVOS] = {60,80,10,105,180,0};    //posición 1 y abre pinza 
int estado14[NUM_SERVOS] = {110,130,60,180,180,180};   //cierra pinza
int estado15[NUM_SERVOS] = {60,80,160,105,180,0};     //posición 3
int estado16[NUM_SERVOS] = {10,130,60,180,180,180};     //Posición 4
int estado17[NUM_SERVOS] = {60,80,160,105,180,0};       //abre la pinza    
int estado18[NUM_SERVOS] = {60,80,160,105,180,180};
int estado19[NUM_SERVOS] = {60,80,160,105,180,0};
int estado20[NUM_SERVOS] = {60,80,160,105,180,180};
int estado21[NUM_SERVOS] = {60,80,160,105,180,0};

// Posición actual estimada
int posicionActual[NUM_SERVOS] = {90, 90, 90, 90, 90, 90};

// Velocidad del movimiento
// Mayor valor = más lento
int tiempoPaso = 12;

// Pausa entre estados
int pausaEstado = 700;
int pausaEstado2 = 200;

int anguloAPulso(int servo, int angulo) {
  angulo = constrain(angulo, 0, 180);
  int pulso = map(
    angulo,
    0, 180,
    limiteMin[servo],
    limiteMax[servo]
  );
  pulso = constrain(pulso, limiteMin[servo], limiteMax[servo]);
  return pulso;
}

void moverServo(int servo, int angulo) {
  int pulso = anguloAPulso(servo, angulo);
  pca.setPWM(canales[servo], 0, pulso);
}

void moverSuave(int destino[NUM_SERVOS]) {
  int pasosMax = 0;

  // Buscar el mayor cambio entre servos
  for (int i = 0; i < NUM_SERVOS; i++) {
    int diferencia = abs(destino[i] - posicionActual[i]);
    if (diferencia > pasosMax) {
      pasosMax = diferencia;
    }
  }

  // Evitar división entre cero
  if (pasosMax == 0) {
    return;
  }

  // Movimiento interpolado
  for (int paso = 1; paso <= pasosMax; paso++) {
    for (int i = 0; i < NUM_SERVOS; i++) {
      float progreso = (float)paso / pasosMax;
      int anguloIntermedio = posicionActual[i] + 
        (destino[i] - posicionActual[i]) * progreso;
      moverServo(i, anguloIntermedio);
    }
    delay(tiempoPaso);
  }

  // Actualizar posición actual
  for (int i = 0; i < NUM_SERVOS; i++) {
    posicionActual[i] = destino[i];
  }
}

void ejecutarRutina() {
  Serial.println("Iniciando rutina...");

  Serial.println("Estado 6: posicion media");
  moverSuave(estado6);
  delay(pausaEstado);

  Serial.println("Estado 1: posicion para tomar bloque");
  moverSuave(estado1);
  delay(pausaEstado);

  Serial.println("Estado 2: cerrar pinza");
  moverSuave(estado2);
  delay(pausaEstado);

  Serial.println("Estado 3: levantar/mover bloque");
  moverSuave(estado3);
  delay(pausaEstado);

  Serial.println("Estado 4: posicion para dejar bloque");
  moverSuave(estado4);
  delay(pausaEstado);

  Serial.println("Estado 5: abrir pinza y soltar bloque");
  moverSuave(estado5);
  delay(pausaEstado);

  Serial.println("Estado 6: regresar a posicion media");
  moverSuave(estado6);
  delay(pausaEstado);

  Serial.println("Estado 6: regresar a posicion media");
  moverSuave(estado7);
  delay(pausaEstado);

  Serial.println("Estado 6: regresar a posicion media");
  moverSuave(estado8);
  delay(pausaEstado);

  Serial.println("Estado 6: regresar a posicion media");
  moverSuave(estado9);
  delay(pausaEstado);

  Serial.println("Estado 6: regresar a posicion media");
  moverSuave(estado10);
  delay(pausaEstado);

  Serial.println("Estado 6: regresar a posicion media");
  moverSuave(estado11);
  delay(pausaEstado);

  Serial.println("Estado 6: regresar a posicion media");
  moverSuave(estado12);
  delay(pausaEstado);
  
  Serial.println("Estado 6: regresar a posicion media");
  moverSuave(estado13);
  delay(pausaEstado2);

  Serial.println("Estado 6: regresar a posicion media");
  moverSuave(estado14);
  delay(pausaEstado2);

  Serial.println("Estado 6: regresar a posicion media");
  moverSuave(estado15);
  delay(pausaEstado2);

  Serial.println("Estado 6: regresar a posicion media");
  moverSuave(estado16);
  delay(pausaEstado2);

  Serial.println("Estado 6: regresar a posicion media");
  moverSuave(estado17);
  delay(pausaEstado2);

  Serial.println("Estado 6: regresar a posicion media");
  moverSuave(estado18);
  delay(pausaEstado2);

  Serial.println("Estado 6: regresar a posicion media");
  moverSuave(estado19);
  delay(pausaEstado2);

  Serial.println("Estado 6: regresar a posicion media");
  moverSuave(estado20);
  delay(pausaEstado2);

  Serial.println("Estado 6: regresar a posicion media");
  moverSuave(estado21);
  delay(pausaEstado2);

  Serial.println("Rutina terminada.");
}

int iniciar = 0;

void setup() {
  Serial.begin(115200);
  Wire.begin();

  pca.begin();
  pca.setPWMFreq(50);
  delay(1000);

  Serial.println("Sistema iniciado.");
  Serial.println("Moviendo a posicion media...");

  for (int i = 0; i < NUM_SERVOS; i++) {
    moverServo(i, posicionActual[i]);
  }

  iniciar = 1;
  delay(2000);
  Serial.println("Presiona 'r' en el monitor serial para ejecutar la rutina.");
}

void loop() {
  delay(5000);
  if (iniciar == 1) {
    ejecutarRutina();
  }
  iniciar = 0;
}
