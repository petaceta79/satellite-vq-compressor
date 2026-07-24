import argparse
import matplotlib.pyplot as plt
from PIL import Image

# 1. Configurar los argumentos de la línea de comandos
parser = argparse.ArgumentParser(
    description="Compara dos imágenes lado a lado en una ventana."
)
parser.add_argument("imagen1", help="Ruta de la primera imagen (ej: .jpg)")
parser.add_argument("imagen2", help="Ruta de la segunda imagen (ej: .ppm)")

args = parser.parse_args()

# Asignar los argumentos recibidos
ruta_img1 = args.imagen1
ruta_img2 = args.imagen2

try:
    # 2. Cargar las imágenes usando Pillow
    img1 = Image.open(ruta_img1)
    img2 = Image.open(ruta_img2)

    # 3. Crear la ventana con 1 fila y 2 columnas
    fig, axes = plt.subplots(1, 2, figsize=(12, 6))
    fig.canvas.manager.set_window_title("Comparador de Imágenes")

    # Mostrar la primera imagen
    axes[0].imshow(img1)
    axes[0].set_title(f"{ruta_img1}\n({img1.size[0]}x{img1.size[1]} px)", fontsize=10)
    axes[0].axis("off")

    # Mostrar la segunda imagen
    axes[1].imshow(img2)
    axes[1].set_title(f"{ruta_img2}\n({img2.size[0]}x{img2.size[1]} px)", fontsize=10)
    axes[1].axis("off")

    plt.tight_layout()

    # 4. Mostrar la ventana
    plt.show()

except FileNotFoundError as e:
    print(f"Error: No se encontró el archivo '{e.filename}'. Verifica la ruta.")
except Exception as e:
    print(f"Ocurrió un error al abrir las imágenes: {e}")