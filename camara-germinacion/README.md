# Cámara de germinación automatizada

Cámara de germinación de bajo costo que controla de forma automática la
**temperatura del sustrato** con un **termoperiodo día/noche** y la **humedad
relativa del aire**, con registro continuo de datos. Se validó con rábano
(*Raphanus sativus* L.) contra un testigo a temperatura ambiente. Proyecto final
de la materia Automatización de Biosistemas (Universidad Autónoma Chapingo,
diciembre de 2026), desarrollado en equipo.

<p align="center">
  <img src="./img/prototipo.jpg" alt="Cámara de germinación terminada" width="45%">
  <img src="./img/interior.jpg" alt="Interior de la cámara con las plántulas" width="45%">
</p>

## Resultados clave

| Métrica | Valor |
|---|---|
| Germinación a los 5.7 días | **88.1 % en la cámara (37/42) vs. 64.3 % en el testigo (27/42)** |
| Significancia | Prueba exacta de Fisher, p = 0.020 |
| Temperatura del sustrato (prueba 2) | 23.8 °C de día y 19.0 °C de noche (setpoints de 25 / 20 °C) |
| Error medio respecto al setpoint | 6.6 → 1.2 °C de día y 2.8 → 1.0 °C de noche (prueba 1 → prueba 2) |
| Tiempo dentro de ±1 °C | ~0 % → 36 % de día y 43 % de noche |
| Registro de datos | 78.7 h en dos pruebas continuas (47.7 h y 31.0 h), promedio por minuto |
| Costo en componentes comprados | ≈ $1 415 MXN (vs. > 6 000 € de una cámara de crecimiento comercial) |

![Plántulas de la cámara y del testigo](./img/charolas.jpg)

*Charolas de la cámara (a, c) y del testigo (b, d) a los 5.0 y 5.7 días de la
siembra. En la cámara las plántulas emergieron antes y crecieron más; se ven
amarillas y alargadas por etiolación, porque la cámara no tiene iluminación.*

## Arquitectura de control

Dos lazos cerrados acoplados: calentar baja la HR del aire y nebulizar lo
enfría.

![Lazos de control](./img/lazos_control.png)

```mermaid
flowchart LR
    TC1[Termopar J 1 cm<br/>MAX31856] -->|SPI| ESP
    TC3[Termopar J 3 cm<br/>MAX31856] -->|SPI| ESP
    BME[BME280<br/>T, HR, P] -->|I2C| ESP
    MLX[MLX90614<br/>T superficie] -->|I2C| ESP
    RTC[RTC DS3231] -->|I2C| ESP
    ESP[ESP32<br/>PI + histéresis<br/>cada 2 s]
    ESP -->|PWM| CAMA[Cama MK2B 34 W<br/>MOSFET D4184]
    ESP -->|on/off| NEB[Nebulizador ultrasónico<br/>MOSFET D4184]
    ESP -->|on/off| VENT[Ventilador 80 mm<br/>MOSFET D4184]
    ESP -->|SPI| SD[microSD<br/>CSV por minuto]
    ESP -->|I2C| PANT[Pantalla]
```

## Diseño y desarrollo

- **Estructura:** caja de unicel (interior de 37 × 33 × 31 cm) sobre una
  estructura de MDF, forrada con aluminio, con puerta frontal con ventana y un
  compartimento inferior separado para la electrónica, fuera del aire húmedo.
- **Calefacción y riego por subirrigación:** base de madera aislante → cama
  calefactora MK2B → charola de aluminio con agua y tapete capilar → charola de
  42 celdas. El agua sube por capilaridad por los orificios de drenaje, de modo
  que se riega sin mojar las semillas, y la lámina de agua reparte el calor de
  forma uniforme.
- **Potencia:** fuente de 12 V / 10 A con fusible de 5 A; cama MK2B cableada en
  modo 24 V y alimentada a 12 V (4.2 Ω medidos → 2.9 A, 34 W, dentro de la
  capacidad de la fuente); regulador LM2596 a 5 V; módulos MOSFET D4184
  optoacoplados.
- **Instrumentación:** dos termopares tipo J con MAX31856 a 1 y 3 cm de
  profundidad, calibrados a dos puntos (agua con hielo y ebullición local a
  92.6 °C en Chapingo, a ~2 250 m); BME280 para T, HR y presión del aire;
  MLX90614 para la temperatura de la superficie.
- **Control de temperatura:** PI sobre el termopar a 1 cm (profundidad de la
  semilla), con setpoint por RTC (25 °C de 7:00 a 19:00, 20 °C de noche),
  Kp = 20 %/°C y Ki = 0.03 (Ti ≈ 11 min), integración condicional como
  anti-windup, muestreo de 2 s y PWM de 100 Hz / 10 bits. Se usó PI y no PID
  porque la acción derivativa amplificaría el ruido del termopar en un proceso
  térmico lento.
- **Control de humedad:** on/off con histéresis 85–92 % y un mínimo de 10 s
  entre cambios; detección de falta de agua con reintento automático.
- **Seguridad:** la cama se apaga si algún termopar o el aire supera 35 °C, o
  si falla el termopar de control.
- **Registro:** promedio de cada minuto (~30 lecturas) en microSD con fecha y
  hora; lecturas imposibles guardadas como `NA`.

## De la prueba 1 a la prueba 2

![Temperatura del sustrato en las dos pruebas](./img/temperatura_pruebas.png)

La primera prueba (47.7 h) sirvió para depurar el sistema. Con sus datos se
rediseñaron la cámara y el programa:

- **Pérdidas de calor:** con la cámara sin sellar y el ventilador siempre
  encendido, la cama trabajó casi al 100 % sin alcanzar el setpoint. Se selló
  la cámara y el ventilador pasó a encenderse solo cerca del setpoint.
- **Lecturas falsas del MLX90614** (140 min con valores de 51 a 250 °C)
  disparaban falsas alarmas y reiniciaban la integral del PI → el MLX salió del
  control y solo se registra.
- **Saltos de hora del RTC** → validación contra `millis()` y bus I²C a 50 kHz.
- **Alarma de falta de agua permanente** → reintento automático cada 30 min.

![Comparación del desempeño entre pruebas](./img/mejora_pruebas.png)

**Lo que no se logró y por qué** (prueba 2):

- **La HR quedó en 67 % de media**, por debajo de la banda de 85–92 %. Según la
  carta psicrométrica corregida para la presión de Chapingo, faltaron unos
  3.3 g de agua por kg de aire seco: el nebulizador es chico para el volumen de
  la cámara.
- **La cama trabajó saturada** (PWM medio de 99.6 %): sus 34 W apenas
  compensan las pérdidas, por eso el sustrato quedó ~1 °C abajo del setpoint.
- **El ventilador fue la mayor perturbación:** al encenderse, el sustrato a
  1 cm bajó de 23.7 a 18.6 °C en 7 min.

  ![Efecto del ventilador en los cambios de setpoint](./img/transiciones.png)

- **La prueba de escalón para identificar un modelo FOPDT no se completó**, así
  que las ganancias del PI son estimaciones físicas iniciales.

![Humedad relativa en la prueba 2](./img/hr_prueba2.jpg)

## Código

📂 [`firmware/camara_germinacion.ino`](./firmware/camara_germinacion.ino) —
programa integral v2: PI con termoperiodo, histéresis de HR, ventilador
automático, protecciones, registro en microSD y comandos por monitor serie
(`estado`, `cama auto | cama N`, `neb auto|on|off`, `vent auto|on|off`) para
hacer pruebas de escalón sin recompilar. En las pruebas se usó una LCD 16 × 2;
esta versión muestra los datos en una OLED SSD1306. La versión exacta con LCD
está en el Anexo A del reporte.

📂 [`firmware/pruebas/`](./firmware/pruebas) — programas de prueba por
subsistema usados durante la integración (escáner I²C, RTC, BME280, MLX90614,
termopares, microSD, cama PWM, nebulizador y prueba autónoma sin PC).

📂 [`analisis/graficar_experimento.py`](./analisis/graficar_experimento.py) —
grafica cualquier registro CSV del sistema.

📂 [`datos/`](./datos) — registros crudos de las dos pruebas (promedio por
minuto): `prueba1_programa_v1.csv` (2 867 min) y `prueba2_programa_v2.csv`
(1 859 min).

## Stack técnico

ESP32 · C++ (Arduino) · MAX31856 + termopares tipo J · BME280 · MLX90614 ·
RTC DS3231 · microSD · MOSFET D4184 · LM2596 · cama MK2B · control PI ·
control on/off con histéresis · psicrometría · subirrigación capilar ·
Python (pandas, matplotlib)

## Trabajo futuro

- Más potencia de calefacción y mejor sellado para que la cama no trabaje
  saturada.
- Deflector para el ventilador y control de su velocidad por PWM.
- Prueba de escalón al 50 % de PWM, modelo FOPDT y sintonía formal del PI.
- Nebulizador de mayor capacidad con sensor de nivel; extractor para poder
  bajar la HR y la temperatura (control bidireccional).
- Iluminación LED con fotoperiodo para evitar la etiolación.
- Repetir el experimento con varias charolas por tratamiento y conteos diarios
  de emergencia.

## Equipo

- Emmanuel Chacón Hernández
- Gerardo Jaciel Ibarra Garrido
- Dennise Anaidee José Montiel

Profesor: Dr. Efrén Fitz Rodríguez · Universidad Autónoma Chapingo

📄 [Reporte técnico completo](./Camara-de-germinacion-FT.pdf)
