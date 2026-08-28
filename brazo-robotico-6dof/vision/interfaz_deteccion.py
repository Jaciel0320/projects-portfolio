from ultralytics import YOLO
import customtkinter as ctk
from PIL import Image, ImageTk
import cv2

# =====================================
# CONFIGURACION
# =====================================
ctk.set_appearance_mode("dark")
ctk.set_default_color_theme("blue")

URL_STREAM = "http://172.20.10.2:81/stream"

# =====================================
# MODELO
# =====================================
modelo = YOLO("best.pt")

cap = None
camara_activa = False

# =====================================
# FUNCIONES
# =====================================
def conectar_camara():
    global cap
    cap = cv2.VideoCapture(URL_STREAM)
    if cap.isOpened():
        lbl_estado.configure(
            text="Estado: ESP32 Conectada"
        )
    else:
        lbl_estado.configure(
            text="Estado: Error de conexión"
        )


def iniciar_deteccion():
    global camara_activa
    if cap is None:
        conectar_camara()
    camara_activa = True
    actualizar_video()


def detener():
    global camara_activa
    camara_activa = False
    lbl_estado.configure(
        text="Estado: Detenido"
    )


def mostrar_imagen(img):
    img_rgb = cv2.cvtColor(
        img,
        cv2.COLOR_BGR2RGB
    )
    img_pil = Image.fromarray(
        img_rgb
    )
    img_tk = ImageTk.PhotoImage(
        img_pil
    )
    panel_video.configure(
        image=img_tk,
        text=""
    )
    panel_video.image = img_tk


def actualizar_video():
    global camara_activa
    global cap

    if not camara_activa:
        return

    ret, frame = cap.read()

    if not ret:
        lbl_estado.configure(
            text="Estado: Sin stream"
        )
        ventana.after(
            100,
            actualizar_video
        )
        return

    resultados = modelo.predict(
        frame,
        conf=0.25,
        verbose=False
    )

    etapa1 = 0
    etapa2 = 0
    etapa3 = 0

    clase_txt = "-"
    confianza_txt = "-"
    x_txt = "-"
    y_txt = "-"
    mejor_conf = 0

    for box in resultados[0].boxes:
        clase = int(box.cls[0])
        confianza = float(box.conf[0])
        x1, y1, x2, y2 = box.xyxy[0]
        cx = int((x1 + x2) / 2)
        cy = int((y1 + y2) / 2)

        if clase == 0:
            etapa1 += 1
        elif clase == 1:
            etapa2 += 1
        elif clase == 2:
            etapa3 += 1

        if confianza > mejor_conf:
            mejor_conf = confianza
            confianza_txt = f"{confianza*100:.1f}%"
            x_txt = str(cx)
            y_txt = str(cy)
            if clase == 0:
                clase_txt = "Pepino Etapa 1"
            elif clase == 1:
                clase_txt = "Pepino Etapa 2"
            elif clase == 2:
                clase_txt = "Pepino Etapa 3"

    lbl_etapa1.configure(
        text=f"Etapa 1: {etapa1}"
    )
    lbl_etapa2.configure(
        text=f"Etapa 2: {etapa2}"
    )
    lbl_etapa3.configure(
        text=f"Etapa 3: {etapa3}"
    )
    lbl_clase.configure(
        text=f"Clase: {clase_txt}"
    )
    lbl_confianza.configure(
        text=f"Confianza: {confianza_txt}"
    )
    lbl_x.configure(
        text=f"X: {x_txt}"
    )
    lbl_y.configure(
        text=f"Y: {y_txt}"
    )

    frame_resultado = resultados[0].plot()
    mostrar_imagen(
        frame_resultado
    )

    ventana.after(
        30,
        actualizar_video
    )


# =====================================
# INTERFAZ
# =====================================
ventana = ctk.CTk()
ventana.title(
    "Sistema de Cosecha Automática de Pepinos"
)
ventana.geometry(
    "1400x850"
)

titulo = ctk.CTkLabel(
    ventana,
    text="Sistema de Cosecha Automática con IA",
    font=("Arial", 28, "bold")
)
titulo.pack(
    pady=15
)

# -------------------------------------
frame_botones = ctk.CTkFrame(
    ventana
)
frame_botones.pack(
    fill="x",
    padx=10,
    pady=10
)

btn_conectar = ctk.CTkButton(
    frame_botones,
    text="Conectar ESP32",
    command=conectar_camara
)
btn_conectar.pack(
    side="left",
    padx=10
)

btn_iniciar = ctk.CTkButton(
    frame_botones,
    text="Iniciar Detección",
    fg_color="green",
    command=iniciar_deteccion
)
btn_iniciar.pack(
    side="left",
    padx=10
)

btn_detener = ctk.CTkButton(
    frame_botones,
    text="Detener",
    fg_color="red",
    command=detener
)
btn_detener.pack(
    side="left",
    padx=10
)

lbl_estado = ctk.CTkLabel(
    frame_botones,
    text="Estado: Desconectado"
)
lbl_estado.pack(
    side="left",
    padx=20
)

# -------------------------------------
panel_video = ctk.CTkLabel(
    ventana,
    text=""
)
panel_video.pack(
    expand=True,
    fill="both",
    padx=15,
    pady=15
)

# -------------------------------------
frame_info = ctk.CTkFrame(
    ventana
)
frame_info.pack(
    fill="x",
    padx=10,
    pady=10
)

lbl_etapa1 = ctk.CTkLabel(
    frame_info,
    text="Etapa 1: 0",
    font=("Arial",16)
)
lbl_etapa1.pack(
    side="left",
    padx=20
)

lbl_etapa2 = ctk.CTkLabel(
    frame_info,
    text="Etapa 2: 0",
    font=("Arial",16)
)
lbl_etapa2.pack(
    side="left",
    padx=20
)

lbl_etapa3 = ctk.CTkLabel(
    frame_info,
    text="Etapa 3: 0",
    font=("Arial",16)
)
lbl_etapa3.pack(
    side="left",
    padx=20
)

lbl_clase = ctk.CTkLabel(
    frame_info,
    text="Clase: -",
    font=("Arial",16)
)
lbl_clase.pack(
    side="left",
    padx=20
)

lbl_confianza = ctk.CTkLabel(
    frame_info,
    text="Confianza: -",
    font=("Arial",16)
)
lbl_confianza.pack(
    side="left",
    padx=20
)

lbl_x = ctk.CTkLabel(
    frame_info,
    text="X: -",
    font=("Arial",16)
)
lbl_x.pack(
    side="left",
    padx=20
)

lbl_y = ctk.CTkLabel(
    frame_info,
    text="Y: -",
    font=("Arial",16)
)
lbl_y.pack(
    side="left",
    padx=20
)

ventana.mainloop()
