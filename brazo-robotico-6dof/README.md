# Brazo robótico 6-DOF — Cinemática y cosecha guiada por visión

**Fase 1 (completada, jun 2025):** análisis cinemático y ejecución física de rutinas
pick-and-place con un brazo robótico open-source de 6 grados de libertad.

**Fase 2 (en progreso):** extensión del sistema con visión artificial (YOLOv8) para
detección y cosecha autónoma de pepino en invernadero.

## Fase 1 — Cinemática directa e inversa (completada)

- Parámetros Denavit–Hartenberg definidos para las 6 articulaciones (l₁=95, l₂=104,
  l₃=97, l₄=40, l₅=28, l₆=137 mm); alcance máximo del efector ≈ 401 mm.
- Cinemática directa e inversa implementada en C++ sobre ESP32 + PCA9685 (6 servos, 50 Hz).
- Rutinas de pick-and-place ejecutadas y validadas en el robot físico: resolución
  angular ±1°, tiempo de movimiento suave (home → objetivo) ≈ 1.5 s.

## Fase 2 — Detección de madurez con YOLOv8 (en progreso)

Se integró un módulo de percepción para clasificar la etapa fenológica del pepino
(Cucumis sativus L.) y guiar la cosecha automática a partir de la posición del fruto.

| Métrica (YOLOv8n, 507 imágenes: 338 train / 169 val, 100 épocas) | Valor |
|---|---|
| mAP@50 global | 0.603 |
| mAP@50 — Etapa 3 (madurez comercial, clase objetivo) | 0.577 |
| Precisión global | 0.676 |
| Recall global | 0.558 |

Arquitectura: cámara fija (eye-to-hand) → detección YOLOv8n → transformación de
coordenadas imagen→robot (calibración intrínseca/extrínseca) → cinemática inversa →
ejecución del brazo vía protocolo serial JSON (Python ↔ ESP32).

**Estado real de la integración** (para que quede documentado con transparencia):

| Módulo | Estado |
|---|---|
| Hardware + firmware del brazo | ✅ Completado |
| Dataset y entrenamiento YOLOv8 | ✅ Completado |
| Interfaz gráfica de monitoreo | ✅ Completado |
| Calibración cámara-robot (intrínseca/extrínseca) | 🟡 En proceso (40–60%) |
| Módulo de cinemática inversa integrado al pipeline | 🟡 En proceso (70%) |
| Pipeline completo visión→robot | 🔴 Pendiente (20%) |
| Validación experimental en campo (invernadero) | 🔴 Pendiente |

## Stack técnico

C++ (ESP32/Arduino) · Python 3.11 · Ultralytics YOLOv8 · OpenCV · NumPy · PySerial ·
PCA9685 · CustomTkinter

📄 [Reporte técnico completo](./BrazoRobotico-VisionPorCompUtadora-FT.pdf)
