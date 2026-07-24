import pandas as pd
import matplotlib.pyplot as plt
import numpy as np

# Leer el registro
df = pd.read_csv("../eval_tmp/registro.csv")

# Calcular recta de regresión
m, b = np.polyfit(df["ratio"], df["psnr"], 1)

# Coeficiente de correlación
r = df["ratio"].corr(df["psnr"])

# Crear figura
plt.figure(figsize=(7,5))

# Puntos
plt.scatter(
    df["ratio"],
    df["psnr"],
    s=18,
    alpha=0.65,
    label="Imágenes"
)

# Recta de tendencia
x = np.linspace(df["ratio"].min(), df["ratio"].max(), 100)
plt.plot(
    x,
    m*x + b,
    color="red",
    linewidth=2,
    label=f"Tendencia (r = {r:.3f})"
)

# Etiquetas
plt.xlabel("Ratio de compresión")
plt.ylabel("PSNR (dB)")
plt.title("Relación entre el ratio de compresión y el PSNR")
plt.grid(True, linestyle="--", alpha=0.4)
plt.legend()

plt.tight_layout()
plt.savefig("ratio_vs_psnr.png", dpi=300)
plt.show()