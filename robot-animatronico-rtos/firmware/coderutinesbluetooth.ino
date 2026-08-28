#include <Wire.h>
#include <Adafruit_PWMServoDriver.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>

Adafruit_PWMServoDriver pca = Adafruit_PWMServoDriver(0x40);

// ===================== UUIDs BLE =====================
// Usa los mismos UUIDs que en la app del iPhone
#define SERVICE_UUID                "8F0A0001-7D7E-4B2D-9C59-1B7A3B310001"
#define COMMAND_CHARACTERISTIC_UUID "8F0A0002-7D7E-4B2D-9C59-1B7A3B310001"

// ===================== CANALES =====================
const int canalOjoDer   = 0;
const int canalOjoIzq   = 1;
const int canalMiradaX  = 2;
const int canalMiradaY  = 3;
const int canalCuelloY  = 4;
const int canalCuelloX  = 5;

// ===================== POSICIONES CALIBRADAS =====================
// Parpados
const int ojoDerAbierto = 180;
const int ojoDerCerrado = 450;

const int ojoIzqAbierto = 450;
const int ojoIzqCerrado = 150;

// Movimiento horizontal de ojos
const int miradaXCentro     = 290;
const int miradaXIzquierda  = 190;
const int miradaXDerecha    = 390;

// Movimiento vertical de ojos
const int miradaYCentro     = 295;
const int miradaYArriba     = 350;
const int miradaYAbajo      = 240;

// Movimiento vertical del cuello
const int cuelloYCentro     = 290;
const int cuelloYArriba     = 350;
const int cuelloYAbajo      = 230;

// Movimiento horizontal del cuello
const int cuelloXCentro     = 310;
const int cuelloXIzquierda  = 200;
const int cuelloXDerecha    = 420;

// ===================== POSICIONES INTERMEDIAS SEGURAS =====================
// No cambian tus límites, solo usan un punto intermedio dentro del rango ya calibrado
const int ojoDerEntrecerrado = ojoDerAbierto + ((ojoDerCerrado - ojoDerAbierto) * 35) / 100;
const int ojoIzqEntrecerrado = ojoIzqAbierto + ((ojoIzqCerrado - ojoIzqAbierto) * 35) / 100;

// ===================== ESTRUCTURA DE SERVO =====================
struct ServoData {
  int canal;
  int actual;
  int objetivo;
  int minVal;
  int maxVal;
  int paso;
};

// Servo del ojo izquierdo
ServoData ojoIzq = {
  canalOjoIzq,
  ojoIzqAbierto,
  ojoIzqAbierto,
  150,
  450,
  5
};

// Servo del ojo derecho
ServoData ojoDer = {
  canalOjoDer,
  ojoDerAbierto,
  ojoDerAbierto,
  180,
  450,
  5
};

// Servo de mirada horizontal
ServoData miradaX = {
  canalMiradaX,
  miradaXCentro,
  miradaXCentro,
  190,
  390,
  3
};

// Servo de mirada vertical
ServoData miradaY = {
  canalMiradaY,
  miradaYCentro,
  miradaYCentro,
  200,
  360,
  3
};

// Servo de cuello vertical
ServoData cuelloY = {
  canalCuelloY,
  cuelloYCentro,
  cuelloYCentro,
  230,
  350,
  3
};

// Servo de cuello horizontal
ServoData cuelloX = {
  canalCuelloX,
  cuelloXCentro,
  cuelloXCentro,
  200,
  420,
  3
};

// ===================== ESTADOS =====================
enum EstadoAnimatronico {
  ESTADO_REPOSO = 0,
  ESTADO_RUTINA1 = 1,
  ESTADO_RUTINA2 = 2,
  ESTADO_RUTINA3 = 3,
  ESTADO_RUTINA4 = 4,
  ESTADO_RUTINA5 = 5
};

volatile int estadoSolicitado = ESTADO_REPOSO;

// ===================== BLE =====================
BLEServer *pServer = NULL;
BLECharacteristic *pCommandCharacteristic = NULL;
bool bleClienteConectado = false;
bool bleClienteConectadoAntes = false;

// ===================== MUTEX PCA =====================
SemaphoreHandle_t mutexPCA;

// ===================== BLE CALLBACKS =====================
class MyServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer *pServer) override {
    bleClienteConectado = true;
    Serial.println("BLE: iPhone conectado");
  }

  void onDisconnect(BLEServer *pServer) override {
    bleClienteConectado = false;
    Serial.println("BLE: iPhone desconectado");
  }
};

class MyCommandCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *pCharacteristic) override {
    String rxValue = pCharacteristic->getValue();

    if (rxValue.length() == 0) return;

    Serial.print("BLE recibido: ");
    Serial.println(rxValue);

    // Buscar el primer comando válido entre '0' y '5'
    for (int i = 0; i < rxValue.length(); i++) {
      char c = rxValue[i];
      if (c >= '0' && c <= '5') {
        estadoSolicitado = c - '0';
        Serial.print("Nuevo estado solicitado: ");
        Serial.println(estadoSolicitado);
        break;
      }
    }
  }
};

// ===================== FUNCIÓN SEGURA DE ESCRITURA =====================
void escribirServoSeguro(int canal, int pulso) {
  if (xSemaphoreTake(mutexPCA, pdMS_TO_TICKS(20)) == pdTRUE) {
    pca.setPWM(canal, 0, pulso);
    xSemaphoreGive(mutexPCA);
  }
}

// ===================== ACTUALIZAR SERVO SUAVEMENTE =====================
void actualizarServo(ServoData &s) {
  if (s.actual < s.objetivo) {
    s.actual += s.paso;
    if (s.actual > s.objetivo) s.actual = s.objetivo;
  } 
  else if (s.actual > s.objetivo) {
    s.actual -= s.paso;
    if (s.actual < s.objetivo) s.actual = s.objetivo;
  }

  if (s.actual < s.minVal) s.actual = s.minVal;
  if (s.actual > s.maxVal) s.actual = s.maxVal;

  escribirServoSeguro(s.canal, s.actual);
}

// ===================== TAREA DE MOVIMIENTO GENERAL =====================
void taskMoverServos(void *pvParameters) {
  TickType_t xLastWakeTime = xTaskGetTickCount();

  while (1) {
    actualizarServo(ojoIzq);
    actualizarServo(ojoDer);
    actualizarServo(miradaX);
    actualizarServo(miradaY);
    actualizarServo(cuelloY);
    actualizarServo(cuelloX);

    vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(5));
  }
}

// ===================== FUNCIONES AUXILIARES =====================
void esperarServo(ServoData &s) {
  while (s.actual != s.objetivo) {
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}

void esperarOjos() {
  while (ojoIzq.actual != ojoIzq.objetivo || ojoDer.actual != ojoDer.objetivo) {
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}

void esperarCabezaYOjos() {
  while (
    miradaX.actual != miradaX.objetivo ||
    miradaY.actual != miradaY.objetivo ||
    cuelloX.actual != cuelloX.objetivo ||
    cuelloY.actual != cuelloY.objetivo
  ) {
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}

void abrirOjos() {
  ojoIzq.objetivo = ojoIzqAbierto;
  ojoDer.objetivo = ojoDerAbierto;
  esperarOjos();
}

void cerrarOjos() {
  ojoIzq.objetivo = ojoIzqCerrado;
  ojoDer.objetivo = ojoDerCerrado;
  esperarOjos();
}

void entrecerrarOjos(unsigned long mantenerMs = 350) {
  ojoDer.objetivo = ojoDerEntrecerrado;
  ojoIzq.objetivo = ojoIzqEntrecerrado;
  esperarOjos();
  vTaskDelay(pdMS_TO_TICKS(mantenerMs));
}

void parpadear(unsigned long cerradoMs = 120) {
  cerrarOjos();
  vTaskDelay(pdMS_TO_TICKS(cerradoMs));
  abrirOjos();
  vTaskDelay(pdMS_TO_TICKS(80));
}

void indicarFinRutina(unsigned long cerradoMs = 450) {
  cerrarOjos();
  vTaskDelay(pdMS_TO_TICKS(cerradoMs));
  abrirOjos();
  vTaskDelay(pdMS_TO_TICKS(120));
}

void guinoOjoDerecho(unsigned long cerradoMs = 260) {
  ojoIzq.objetivo = ojoIzqAbierto;
  ojoDer.objetivo = ojoDerCerrado;
  esperarOjos();

  vTaskDelay(pdMS_TO_TICKS(cerradoMs));

  ojoDer.objetivo = ojoDerAbierto;
  ojoIzq.objetivo = ojoIzqAbierto;
  esperarOjos();

  vTaskDelay(pdMS_TO_TICKS(120));
}

void moverMiradaYCuello(int mx, int my, int cx, int cy) {
  miradaX.objetivo = mx;
  miradaY.objetivo = my;
  cuelloX.objetivo = cx;
  cuelloY.objetivo = cy;
  esperarCabezaYOjos();
}

void irAReposo() {
  moverMiradaYCuello(miradaXCentro, miradaYCentro, cuelloXCentro, cuelloYCentro);
  abrirOjos();
  vTaskDelay(pdMS_TO_TICKS(150));
}

// ===================== RUTINA 1 =====================
void rutina1() {
  moverMiradaYCuello(miradaXCentro, miradaYCentro, cuelloXCentro, cuelloYCentro);
  abrirOjos();
  vTaskDelay(pdMS_TO_TICKS(300));

  parpadear();

  moverMiradaYCuello(miradaXDerecha, miradaYCentro, cuelloXDerecha, cuelloYCentro);
  vTaskDelay(pdMS_TO_TICKS(500));
  parpadear();

  moverMiradaYCuello(miradaXIzquierda, miradaYCentro, cuelloXIzquierda, cuelloYCentro);
  vTaskDelay(pdMS_TO_TICKS(500));
  parpadear();

  indicarFinRutina();

  moverMiradaYCuello(miradaXCentro, miradaYCentro, cuelloXCentro, cuelloYCentro);
  vTaskDelay(pdMS_TO_TICKS(500));
}

// ===================== RUTINA 2 =====================
void rutina2() {
  moverMiradaYCuello(miradaXCentro, miradaYCentro, cuelloXCentro, cuelloYCentro);
  abrirOjos();
  vTaskDelay(pdMS_TO_TICKS(300));

  parpadear();

  moverMiradaYCuello(miradaXCentro,    miradaYArriba,   cuelloXCentro,    cuelloYArriba);
  vTaskDelay(pdMS_TO_TICKS(250));

  moverMiradaYCuello(miradaXDerecha,   miradaYArriba,   cuelloXDerecha,   cuelloYArriba);
  vTaskDelay(pdMS_TO_TICKS(250));

  moverMiradaYCuello(miradaXDerecha,   miradaYCentro,   cuelloXDerecha,   cuelloYCentro);
  vTaskDelay(pdMS_TO_TICKS(250));

  moverMiradaYCuello(miradaXDerecha,   miradaYAbajo,    cuelloXDerecha,   cuelloYAbajo);
  vTaskDelay(pdMS_TO_TICKS(250));

  moverMiradaYCuello(miradaXCentro,    miradaYAbajo,    cuelloXCentro,    cuelloYAbajo);
  vTaskDelay(pdMS_TO_TICKS(250));

  moverMiradaYCuello(miradaXIzquierda, miradaYAbajo,    cuelloXIzquierda, cuelloYAbajo);
  vTaskDelay(pdMS_TO_TICKS(250));

  moverMiradaYCuello(miradaXIzquierda, miradaYCentro,   cuelloXIzquierda, cuelloYCentro);
  vTaskDelay(pdMS_TO_TICKS(250));

  moverMiradaYCuello(miradaXIzquierda, miradaYArriba,   cuelloXIzquierda, cuelloYArriba);
  vTaskDelay(pdMS_TO_TICKS(250));

  moverMiradaYCuello(miradaXCentro,    miradaYCentro,   cuelloXCentro,    cuelloYCentro);
  vTaskDelay(pdMS_TO_TICKS(300));

  parpadear();

  indicarFinRutina();

  moverMiradaYCuello(miradaXCentro, miradaYCentro, cuelloXCentro, cuelloYCentro);
  vTaskDelay(pdMS_TO_TICKS(500));
}

// ===================== RUTINA 3 =====================
void rutina3() {
  moverMiradaYCuello(miradaXCentro, miradaYCentro, cuelloXCentro, cuelloYCentro);
  abrirOjos();
  vTaskDelay(pdMS_TO_TICKS(300));

  miradaY.objetivo = miradaYArriba;
  esperarServo(miradaY);
  vTaskDelay(pdMS_TO_TICKS(500));

  miradaY.objetivo = miradaYAbajo;
  esperarServo(miradaY);
  vTaskDelay(pdMS_TO_TICKS(500));

  miradaY.objetivo = miradaYCentro;
  esperarServo(miradaY);
  vTaskDelay(pdMS_TO_TICKS(300));

  guinoOjoDerecho(280);

  indicarFinRutina();

  moverMiradaYCuello(miradaXCentro, miradaYCentro, cuelloXCentro, cuelloYCentro);
  vTaskDelay(pdMS_TO_TICKS(500));
}

// ===================== RUTINA 4 =====================
void rutina4() {
  moverMiradaYCuello(miradaXCentro, miradaYCentro, cuelloXCentro, cuelloYCentro);
  abrirOjos();
  vTaskDelay(pdMS_TO_TICKS(200));

  moverMiradaYCuello(miradaXCentro, miradaYArriba, cuelloXCentro, cuelloYArriba);
  vTaskDelay(pdMS_TO_TICKS(650));

  moverMiradaYCuello(miradaXDerecha, miradaYArriba, cuelloXDerecha, cuelloYArriba);
  vTaskDelay(pdMS_TO_TICKS(350));

  moverMiradaYCuello(miradaXIzquierda, miradaYArriba, cuelloXIzquierda, cuelloYArriba);
  vTaskDelay(pdMS_TO_TICKS(350));

  moverMiradaYCuello(miradaXCentro, miradaYArriba, cuelloXCentro, cuelloYCentro);
  vTaskDelay(pdMS_TO_TICKS(350));

  moverMiradaYCuello(miradaXCentro, miradaYCentro, cuelloXCentro, cuelloYCentro);
  vTaskDelay(pdMS_TO_TICKS(250));

  parpadear(90);
  vTaskDelay(pdMS_TO_TICKS(120));
  parpadear(90);

  indicarFinRutina();

  moverMiradaYCuello(miradaXCentro, miradaYCentro, cuelloXCentro, cuelloYCentro);
  vTaskDelay(pdMS_TO_TICKS(600));
}

// ===================== RUTINA 5 =====================
void rutina5() {
  moverMiradaYCuello(miradaXCentro, miradaYCentro, cuelloXCentro, cuelloYCentro);
  abrirOjos();
  vTaskDelay(pdMS_TO_TICKS(250));

  entrecerrarOjos(450);

  miradaX.objetivo = miradaXDerecha;
  miradaY.objetivo = miradaYAbajo;
  cuelloX.objetivo = cuelloXDerecha;
  cuelloY.objetivo = cuelloYArriba;
  esperarCabezaYOjos();
  vTaskDelay(pdMS_TO_TICKS(900));

  entrecerrarOjos(350);

  miradaX.objetivo = miradaXCentro;
  miradaY.objetivo = miradaYCentro;
  cuelloX.objetivo = cuelloXCentro;
  cuelloY.objetivo = cuelloYCentro;
  esperarCabezaYOjos();
  vTaskDelay(pdMS_TO_TICKS(300));

  abrirOjos();
  vTaskDelay(pdMS_TO_TICKS(200));

  indicarFinRutina();

  moverMiradaYCuello(miradaXCentro, miradaYCentro, cuelloXCentro, cuelloYCentro);
  vTaskDelay(pdMS_TO_TICKS(600));
}

// ===================== TAREA DE CONTROL DE RUTINAS =====================
void taskControlRutinas(void *pvParameters) {
  bool reposoAplicado = false;

  while (1) {
    int comando = estadoSolicitado;

    if (comando == ESTADO_REPOSO) {
      if (!reposoAplicado) {
        irAReposo();
        reposoAplicado = true;
      }
      vTaskDelay(pdMS_TO_TICKS(20));
      continue;
    }

    reposoAplicado = false;

    // Consumir el comando actual.
    // Si llega otro durante la rutina, quedará guardado para después.
    estadoSolicitado = ESTADO_REPOSO;

    switch (comando) {
      case ESTADO_RUTINA1:
        Serial.println("Ejecutando rutina 1");
        rutina1();
        break;

      case ESTADO_RUTINA2:
        Serial.println("Ejecutando rutina 2");
        rutina2();
        break;

      case ESTADO_RUTINA3:
        Serial.println("Ejecutando rutina 3");
        rutina3();
        break;

      case ESTADO_RUTINA4:
        Serial.println("Ejecutando rutina 4");
        rutina4();
        break;

      case ESTADO_RUTINA5:
        Serial.println("Ejecutando rutina 5");
        rutina5();
        break;

      default:
        break;
    }

    vTaskDelay(pdMS_TO_TICKS(20));
  }
}

// ===================== TAREA BLE MANTENIMIENTO =====================
void taskBLE(void *pvParameters) {
  while (1) {
    // Si se desconectó, volver a anunciar
    if (!bleClienteConectado && bleClienteConectadoAntes) {
      vTaskDelay(pdMS_TO_TICKS(300));
      pServer->startAdvertising();
      Serial.println("BLE: anunciando nuevamente...");
      bleClienteConectadoAntes = false;
    }

    if (bleClienteConectado && !bleClienteConectadoAntes) {
      bleClienteConectadoAntes = true;
    }

    vTaskDelay(pdMS_TO_TICKS(100));
  }
}

// ===================== CONFIGURAR BLE =====================
void setupBLE() {
  BLEDevice::init("AnimatronicoESP32");

  pServer = BLEDevice::createServer();
  pServer->setCallbacks(new MyServerCallbacks());

  BLEService *pService = pServer->createService(SERVICE_UUID);

  pCommandCharacteristic = pService->createCharacteristic(
    COMMAND_CHARACTERISTIC_UUID,
    BLECharacteristic::PROPERTY_WRITE
  );

  pCommandCharacteristic->setCallbacks(new MyCommandCallbacks());

  pService->start();
  pServer->getAdvertising()->start();

  Serial.println("BLE listo. Esperando iPhone...");
}

// ===================== SETUP =====================
void setup() {
  Serial.begin(115200);

  Wire.begin();
  pca.begin();
  pca.setPWMFreq(50);
  delay(500);

  mutexPCA = xSemaphoreCreateMutex();

  escribirServoSeguro(ojoIzq.canal, ojoIzq.actual);
  escribirServoSeguro(ojoDer.canal, ojoDer.actual);
  escribirServoSeguro(miradaX.canal, miradaX.actual);
  escribirServoSeguro(miradaY.canal, miradaY.actual);
  escribirServoSeguro(cuelloY.canal, cuelloY.actual);
  escribirServoSeguro(cuelloX.canal, cuelloX.actual);

  delay(1000);

  setupBLE();

  xTaskCreatePinnedToCore(
    taskMoverServos,
    "MoverServos",
    4096,
    NULL,
    2,
    NULL,
    1
  );

  xTaskCreatePinnedToCore(
    taskControlRutinas,
    "ControlRutinas",
    4096,
    NULL,
    1,
    NULL,
    1
  );

  xTaskCreatePinnedToCore(
    taskBLE,
    "BLE",
    3072,
    NULL,
    1,
    NULL,
    0
  );
}

void loop() {
  vTaskDelay(pdMS_TO_TICKS(1000));
}