"""
Grafica un registro de la camara de germinacion (CSV generado por el firmware).

Uso:
    python graficar_experimento.py ../datos/prueba1_2026-12-05.csv salida.png

Paneles:
    1) Temperaturas del sustrato (1 cm y 3 cm), aire y setpoint.
    2) Humedad relativa con la banda de histeresis (85-92 %).
    3) Actuadores: PWM de la cama y % de tiempo encendido del nebulizador.
"""
import sys

import matplotlib.dates as mdates
import matplotlib.pyplot as plt
import pandas as pd


def cargar(ruta):
    df = pd.read_csv(ruta, na_values=["NA", "nan"])
    df["t"] = pd.to_datetime(df["fecha"] + " " + df["hora"])
    # El RTC pudo dar saltos hacia atras en la prueba 1: ordenar por tiempo
    return df.sort_values("t").reset_index(drop=True)


def graficar(df, salida):
    fig, ax = plt.subplots(3, 1, figsize=(11, 8), sharex=True,
                           gridspec_kw={"height_ratios": [3, 2, 2]})

    a = ax[0]
    a.plot(df["t"], df["setpoint_C"], "k--", lw=1.2, label="Setpoint")
    a.plot(df["t"], df["T_sust1cm_C"], lw=1.2, label="Sustrato 1 cm (control)")
    a.plot(df["t"], df["T_sust3cm_C"], lw=1.0, alpha=0.8, label="Sustrato 3 cm")
    a.plot(df["t"], df["T_aire_C"], lw=1.0, alpha=0.8, label="Aire (BME280)")
    a.set_ylabel("Temperatura (°C)")
    a.legend(loc="upper right", fontsize=8, ncol=2)
    a.grid(alpha=0.3)

    a = ax[1]
    a.axhspan(85, 92, color="tab:blue", alpha=0.12, label="Banda 85–92 %")
    a.plot(df["t"], df["HR_pct"], color="tab:blue", lw=1.2, label="HR del aire")
    a.set_ylabel("HR (%)")
    a.set_ylim(0, 100)
    a.legend(loc="lower right", fontsize=8)
    a.grid(alpha=0.3)

    a = ax[2]
    a.plot(df["t"], df["pwm_cama_pct"], color="tab:red", lw=1.0, label="PWM cama (%)")
    a.plot(df["t"], df["nebulizador_pct_tiempo"], color="tab:cyan", lw=0.8,
           alpha=0.8, label="Nebulizador (% del minuto)")
    a.set_ylabel("Actuadores (%)")
    a.set_ylim(-5, 105)
    a.legend(loc="upper right", fontsize=8)
    a.grid(alpha=0.3)
    a.xaxis.set_major_formatter(mdates.DateFormatter("%d-%b\n%H:%M"))

    fig.tight_layout()
    fig.savefig(salida, dpi=130)
    print(f"Figura guardada en {salida} ({len(df)} minutos de registro)")


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    salida = sys.argv[2] if len(sys.argv) > 2 else "experimento.png"
    graficar(cargar(sys.argv[1]), salida)
