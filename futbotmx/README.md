# FutbotMx — Chasis y control de tracción del robot de fútbol autónomo

Prototipo de robot de fútbol autónomo para la competencia **FutbotMx** (equipo de 5).
Esta carpeta documenta mi aporte individual dentro del equipo: el **diseño mecánico
del chasis** y el **control de velocidad de las 4 ruedas**. La percepción por visión
y LiDAR del robot fue desarrollada por el resto del equipo y se integra sobre esta
misma plataforma.

![Piezas del chasis diseñadas en CAD](./cad-preview.png)

## Diseño mecánico (CAD)

- Chasis completo de 18 cm y estructura de montaje de componentes diseñada en
  SolidWorks (base, tapas, soportes de cámara, LiDAR y Raspberry Pi, portamotores).
- Plataforma mecánica fabricada por impresión 3D a partir de las piezas exportadas
  en `/stl`.
- Archivos fuente completos (ensambles y piezas) en `/cad`.

## Control de tracción (firmware)

Controlador PID de velocidad para las 4 ruedas con retroalimentación de encoder,
implementado en C++ para Teensy 4.1 (`/firmware/control-pid-teensy41`).

- 4 motores independientes, cada uno con su propio lazo PID (Kp = 0.65, Ki = 2.0,
  Kd = 0.02) y lectura de encoder por interrupciones.
- Movimiento controlado por comandos seriales: `F` adelante, `B` atrás, `I`
  izquierda, `D` derecha, `G` girar, `S` detener.
- Validado en pruebas de banco: velocidad de rueda regulada alrededor de un
  objetivo de 250 rpm, manteniéndose dentro de ±3 rpm.

## Estructura de la carpeta

```
futbotmx/
├── cad/        → ensambles y piezas SolidWorks (.SLDASM / .SLDPRT)
├── stl/        → piezas exportadas para impresión 3D
├── firmware/   → control PID de velocidad (Teensy 4.1, C++)
└── cad-preview.png
```

## Stack técnico

SolidWorks · impresión 3D · Teensy 4.1 · C++ · control PID · encoders de cuadratura
