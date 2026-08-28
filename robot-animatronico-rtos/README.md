# AgroSentinel — Cabeza robótica animatrónica sobre RTOS

Primer prototipo de una plataforma animatrónica de 6 grados de libertad
(párpados, mirada horizontal/vertical, inclinación y giro de cuello), pensada
como interfaz amigable para guía y vigilancia en cultivos e invernaderos
(enfoque AgroIoT). El diseño mecánico (carcasa) es un modelo open-source
adaptado por el equipo; el aporte propio es la selección de componentes, el
sistema de alimentación, el firmware completo y la comunicación BLE.

![Prototipo terminado](./prototipo.png)

## Resultados clave

- Firmware en **FreeRTOS** sobre ESP32: tareas concurrentes para actualización
  suave de servomotores, gestión del enlace BLE y ejecución de rutinas.
- Servidor **Bluetooth Low Energy** en el ESP32, operado desde una app móvil
  (LightBlue): conexión, envío de comandos y reconexión automática validados.
- 6 servomotores controlados vía PCA9685, alimentación portátil regulada
  (batería de litio 7.4 V → 5 V estable).
- 5 rutinas de comportamiento validadas (parpadeo, exploración lateral,
  recorrido perimetral, inspección con guiño, gesto de saludo).

## Limitaciones actuales (documentadas con transparencia)

Este primer prototipo es la base electrónica/mecánica sobre la cual se
integrarán, en una siguiente etapa, sensores ambientales y cámaras: hoy no
tiene sensores ni cámaras, y el robot es estático (sin locomoción).

## Código

📂 [`firmware/coderutinesbluetooth.ino`](./firmware/coderutinesbluetooth.ino) — firmware completo: tareas FreeRTOS, servidor BLE y máquina de estados de las rutinas.

## Stack técnico

ESP32 · FreeRTOS · Bluetooth Low Energy · PCA9685 (PWM/I2C) · 6 servomotores ·
impresión 3D · baterías de litio con regulador step-down

📄 [Reporte técnico completo](./Animatrónico-FT.pdf)
