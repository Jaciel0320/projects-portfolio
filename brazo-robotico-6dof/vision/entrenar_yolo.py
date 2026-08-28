from ultralytics import YOLO

# Cargar modelo base
model = YOLO("yolov8n.pt")

# Entrenar
model.train(
    data=r"C:\Users\braya\Downloads\Vision\Pepinos 2026\data.yaml",
    epochs=100,
    imgsz=640,
    batch=8,
    name="pepinos_2026"
)

print("Entrenamiento terminado")
