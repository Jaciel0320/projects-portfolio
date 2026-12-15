# Psicrómetro digital aspirado — efecto de la radiación en la medición de temperatura

Sistema autónomo de adquisición de datos con ESP32 que mide de forma simultánea
la temperatura del aire en tres escenarios (sensor expuesto al sol, sensor con
escudo y ventilación natural, y psicrómetro digital con escudo y aspiración
forzada) para cuantificar cuánto se equivoca un sensor por la radiación y cuánto
lo corrigen la protección y la aspiración. El escenario aspirado es además un
psicrómetro de bulbo seco y bulbo húmedo que calcula las propiedades
psicrométricas del aire. Proyecto de la materia Automatización de Biosistemas
(Universidad Autónoma Chapingo, octubre–noviembre de 2026), desarrollado en
equipo.

<p align="center">
  <img src="./img/escenarios.jpg" alt="Los tres escenarios instalados en campo" width="48%">
  <img src="./img/gabinete.jpg" alt="Gabinete de la electrónica en campo" width="48%">
</p>

## Resultados clave

| Métrica | Valor |
|---|---|
| Registro continuo | 9 997 promedios de 1 min sin interrupciones (23–30 oct), 30 lecturas válidas por minuto |
| Error diurno del sensor expuesto (vs. aspirado) | MBE +3.82 °C, RMSE 4.58 °C, máximo 11.34 °C |
| Error diurno con escudo pasivo | MBE +1.14 °C, RMSE 1.38 °C (≈ 70 % menos error) |
| Sensibilidad del error a la radiación | +0.72 °C por cada 100 W/m² (r = 0.79) |
| HR del psicrómetro vs. estación meteorológica | MBE +2.48 puntos, RMSE 3.44 puntos, R² = 0.983 |
| Temperatura aspirada vs. BME280 (noche) | Diferencia media de 0.04 °C |

![Temperaturas de los tres escenarios](./img/registro_temperaturas.png)

## Los tres escenarios

| Escenario | Variables | Protección contra radiación | Ventilación |
|---|---|---|---|
| 1. Expuesto | Tbs1 | Ninguna | Natural (viento) |
| 2. Protegido | Tbs2 | Tubos concéntricos forrados de aluminio, abiertos al aire | Natural (viento) |
| 3. Psicrómetro aspirado | Tbs3, Tbh3, T/HR/P del BME280 | Tubo de PVC de 6 in con estructura interior impresa y forro de aluminio | Forzada, 3.7 m/s |

Los cuatro sensores de bulbo seco y húmedo son termopares tipo J del mismo
alambre (24 AWG) y con la misma unión de 0.5 mm, así que las diferencias entre
escenarios se deben a la exposición y no al sensor.

## Diseño y desarrollo

- **Electrónica:** ESP32, cuatro convertidores MAX31856 en un bus SPI compartido,
  BME280 y RTC DS3231 por I²C (50 kHz), microSD y pantalla LCD 20 × 4; todo en
  un gabinete con tubo flexible metálico, funcionando sin internet.
- **Adquisición:** lectura cada 2 s controlada con `millis()`, un acumulador
  por sensor (una falla no hace perder los demás datos), descarte de lecturas
  con falla del MAX31856 o fuera de rango y promedio de 1 min con la hora de
  cierre del intervalo para alinearlo con la estación meteorológica.
- **Psicrometría:** ecuaciones de ASHRAE (2021) programadas en el ESP32 —
  presión de saturación de Hyland y Wexler, ecuación psicrométrica, HR, razón
  de humedad, grado de saturación, volumen específico, entalpía, punto de rocío
  y DPV— con la presión medida por el BME280 y la presión por altitud como
  respaldo.
- **Calibración:** dos puntos fijos (hielo y ebullición local a 92.6 °C,
  calculada con la ecuación de Antoine para la presión de Chapingo) para cada
  conjunto termopar–convertidor, más una verificación a temperatura ambiente.
  Los errores sin corregir fueron de +0.01 a +1.44 °C; sin la corrección, la
  diferencia entre escenarios habría tenido un sesgo de ~0.9 °C ajeno a la
  radiación.
- **Análisis:** programa en Python (pandas, NumPy, Matplotlib) que une el
  registro con la estación meteorológica minuto a minuto y calcula MBE, MAE,
  RMSE, r y R² por escenario, de día y de noche.

## Resultados

![Ciclo diario promedio del error](./img/ciclo_diario_error.png)

El sensor expuesto empezó a desviarse hacia las 7:00, llegó a +6.2 °C en
promedio al mediodía y volvió a cero hacia las 18:00. De noche casi coincidió
con el aspirado, con un ligero enfriamiento radiativo (hasta −1.25 °C) en las
madrugadas despejadas. El escudo pasivo quitó cerca del 70 % del error, pero
falló con poco viento y con el sol bajo entrando por las bocas del tubo.

![Radiación solar y error de los escenarios](./img/radiacion_vs_error.png)

![Error contra radiación, coloreado por viento](./img/dispersion_radiacion.png)

El viento ayudó poco: con más de 500 W/m², el error del sensor expuesto solo
bajó de 6.1 °C (viento < 0.5 m/s) a 5.3 °C (viento > 2 m/s). Solo la
aspiración midió la temperatura del aire sin influencia apreciable de la
radiación.

![Carta psicrométrica](./img/carta_psicrometrica.png)

**Limitaciones:** 40 minutos con HR calculada mayor de 100 % al amanecer
(depresión del bulbo húmedo comparable al error residual de calibración), un
desfase de ~0.74 °C entre Tbs2 y Tbs3 por calibraciones en fechas distintas y
la compensación de unión fría afectada por el calentamiento del gabinete (hasta
55.7 °C al mediodía).

## Código

📂 [`firmware/proyecto1/`](./firmware/proyecto1) — psicrómetro de la primera
versión (bulbo seco y húmedo con dos termopares tipo J, DHT22 auxiliar, RTC,
LCD 20 × 4 y microSD).

📂 [`firmware/pruebas/`](./firmware/pruebas) — programas de prueba e
integración por subsistema (termopar, LCD, microSD, sensores infrarrojos).

📂 [`cad/`](./cad) — piezas del escudo del psicrómetro (SolidWorks y STL para
impresión 3D).

📂 [`simulacion/`](./simulacion) — circuito en Proteus.

📂 [`docs/`](./docs) — registro de la calibración de los termopares.

## Stack técnico

ESP32 · C++ (Arduino) · termopares tipo J + MAX31856 · BME280 · RTC DS3231 ·
microSD · LCD 20 × 4 · SolidWorks · impresión 3D · Proteus · Python (pandas,
NumPy, Matplotlib) · psicrometría (ASHRAE) · análisis estadístico de error

## Equipo

- Emmanuel Chacón Hernández
- Gerardo Jaciel Ibarra Garrido
- Dennise Anaidee José Montiel

Profesor: Dr. Efrén Fitz Rodríguez · Universidad Autónoma Chapingo

📄 [Reporte técnico completo](./Psicrometro-Digital-FT.pdf)
