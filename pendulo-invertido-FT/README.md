# Chapinguino — Péndulo invertido de dos ruedas

Robot balanceador (tipo Segway) construido como plataforma didáctica de bajo
costo para la enseñanza de control automático, en contraste con equipos
comerciales equivalentes que superan los $10,000 USD.

![Prototipo terminado](./prototipo.png)

## Resultados clave

| Parámetro | Valor |
|---|---|
| Masa total del robot | 0.923 kg |
| Frecuencia de control | 100 Hz |
| Ganancias finales validadas | K1=751, K2=1.0, K3=1.5, K4=8.0 |
| Estabilización sostenida lograda | > 30 s de equilibrio continuo |

![Respuesta de estabilización simulada del controlador discreto](./estabilizacion-simulada.png)

## Diseño y desarrollo

- Modelado del sistema como péndulo invertido sobre base móvil, linealizado
  alrededor del punto de equilibrio; representación en espacio de estados con
  análisis de controlabilidad y observabilidad.
- Controlador discreto de 4 estados [θ, θ̇, x, ẋ] diseñado por asignación de
  polos, implementado en tiempo real sobre ESP32 a 100 Hz.
- Sensor de orientación BNO085 (fusión IMU), driver de motores TB6612FNG,
  encoders de cuadratura para posición/velocidad lineal.
- Filtro pasa-bajos sobre la velocidad angular del giroscopio para reducir
  ruido, con relación de ganancias K2/K1 ≈ 0.10 ajustada experimentalmente.
- Protecciones implementadas: detención por caída, saturación de PWM, zona
  muerta por motor/sentido, reset de odometría, límite de posición, arranque
  suave (3 s).
- Interfaz serial interactiva (115200 baud) para ajustar ganancias en tiempo
  real sin recompilar el firmware.

## Código

📂 [`firmware/controlador-2estados-v2.ino`](./firmware/controlador-2estados-v2.ino) —
controlador discreto de 2 estados con filtro pasa-bajos sobre el giroscopio,
protección por caída y zona muerta calibrada por motor.

## Stack técnico

ESP32 · C++ (Arduino) · BNO085 (IMU) · TB6612FNG · encoders de cuadratura ·
control discreto por asignación de polos · espacio de estados

📄 [Reporte técnico completo](./Pendulo-Invertido-FT.pdf)
