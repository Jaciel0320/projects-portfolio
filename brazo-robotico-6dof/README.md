# Brazo robótico 6-DOF — Cinemática y cosecha guiada por visión

**Fase 1 (completada, jun 2025):** análisis cinemático y ejecución física de rutinas
pick-and-place con un brazo robótico open-source de 6 grados de libertad.

**Fase 2 (parcialmente completada):** extensión del sistema con un módulo de visión
artificial (YOLOv8) para detección de madurez de pepino. El subsistema de visión está
terminado y validado por separado; la integración física completa cámara→robot para
cosecha autónoma en campo sigue en desarrollo.

## Fase 1 — Cinemática directa e inversa (completada)

- Parámetros Denavit–Hartenberg definidos para las 6 articulaciones (l₁=95, l₂=104,
  l₃=97, l₄=40, l₅=28, l₆=137 mm); alcance máximo del efector ≈ 401 mm.
- Cinemática directa e inversa implementada en C++ sobre ESP32 + PCA9685 (6 servos, 50 Hz).
- Rutinas de pick-and-place ejecutadas y validadas en el robot físico: resolución
  angular ±1°, tiempo de movimiento suave (home → objetivo) ≈ 1.5 s.

📂 Código: [`firmware/cinematica-inversa.ino`](./firmware/cinematica-inversa.ino) ·
[`firmware/rutina-pickandplace.ino`](./firmware/rutina-pickandplace.ino)

## Fase 2 — Detección de madurez con YOLOv8

Módulo de percepción para clasificar la etapa fenológica del pepino (Cucumis sativus
L.) a partir de imágenes capturadas en el Campo Experimental La Cerona, UACh.

![Interfaz de detección en tiempo real](./vision/interfaz-deteccion.png)

| Métrica (YOLOv8n, ~550 imágenes propias, 100 épocas) | Valor |
|---|---|
| mAP@50 global | 0.603 |
| mAP@50 — Etapa 2 (mejor clase) | 0.690 |
| mAP@50 — Etapa 3 (madurez comercial) | 0.577 |
| Precisión global | 0.676 |
| Recall global | 0.558 |

**El subsistema de visión, por sí solo, está terminado y validado:** dataset propio
etiquetado (Label Studio), entrenamiento con transferencia de aprendizaje, y una
interfaz gráfica (CustomTkinter) que procesa imagen/video/cámara en tiempo real,
clasifica y cuenta los frutos por etapa.

<table>
<tr>
<td><img src="./vision/etiquetado-dataset.png" alt="Etiquetado del dataset en Label Studio" width="400"/></td>
<td><img src="./vision/ejemplo-deteccion.png" alt="Ejemplo de detección sobre imagen real" width="400"/></td>
</tr>
<tr>
<td align="center">Etiquetado del dataset propio (Label Studio)</td>
<td align="center">Detección sobre imagen de invernadero</td>
</tr>
</table>

**Lo que falta (integración física para cosecha autónoma):**

| Módulo | Estado |
|---|---|
| Hardware + firmware del brazo | ✅ Completado |
| Dataset, entrenamiento e interfaz de visión | ✅ Completado |
| Calibración cámara-robot (intrínseca/extrínseca) | 🟡 En proceso (40–60%) |
| Módulo de cinemática inversa integrado al pipeline de visión | 🟡 En proceso (70%) |
| Pipeline completo visión→robot | 🔴 Pendiente (20%) |
| Validación experimental en campo (cosecha autónoma real) | 🔴 Pendiente |

Arquitectura planeada de integración: cámara fija (eye-to-hand) → detección YOLOv8n →
transformación de coordenadas imagen→robot → cinemática inversa → ejecución del brazo
vía protocolo serial JSON (Python ↔ ESP32).

📂 Código: [`vision/interfaz_deteccion.py`](./vision/interfaz_deteccion.py) (interfaz
de detección en tiempo real) · [`vision/entrenar_yolo.py`](./vision/entrenar_yolo.py)
(entrenamiento del modelo)

📄 [Reporte de integración visión-robot](./BrazoRobotico-VisionPorCompUtadora-FT.pdf) ·
[Reporte del subsistema de visión (curso Visión por Computadora)](./vision/Reporte-VisionPorComputadora.docx)

## Stack técnico

C++ (ESP32/Arduino) · Python 3.11 · Ultralytics YOLOv8 · OpenCV · NumPy · PySerial ·
PCA9685 · CustomTkinter · Label Studio
