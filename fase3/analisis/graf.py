import pandas as pd
import matplotlib.pyplot as plt
import numpy as np

# Leer resultados
df = pd.read_csv("../eval_tmp/registro.csv")

# -------------------------
# Histograma del ratio
# -------------------------
plt.figure(figsize=(8,4.5))

plt.hist(df["ratio"], bins=25)

plt.xlabel("Ratio de compresión")
plt.ylabel("Número de imágenes")
plt.title("Distribución del ratio de compresión")

xmin = np.floor(df["ratio"].min() * 10) / 10
xmax = np.ceil(df["ratio"].max() * 10) / 10

# Limitar eje X entre 0.90 y 5
plt.xlim(0.9, 5)

# Marcas cada 0.1, verticales y con letra pequeña
plt.xticks(
    np.arange(0.9, 5.1, 0.1),
    rotation=90,
    fontsize=7
)

plt.grid(alpha=0.3)
plt.tight_layout()
plt.savefig("hist_ratio.png", dpi=300)
plt.close()

# -------------------------
# Histograma del PSNR
# -------------------------
plt.figure(figsize=(8,4.5))

plt.hist(df["psnr"], bins=25)

plt.xlabel("PSNR (dB)")
plt.ylabel("Número de imágenes")
plt.title("Distribución del PSNR")

xmin = np.floor(df["psnr"].min())
xmax = np.ceil(df["psnr"].max())

plt.xticks(
    np.arange(xmin, xmax + 0.5, 0.5),
    rotation=90,
    fontsize=7
)

plt.grid(alpha=0.3)
plt.tight_layout()
plt.savefig("hist_psnr.png", dpi=300)
plt.close()

print("Histogramas guardados.")