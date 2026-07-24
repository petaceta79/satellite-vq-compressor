import pandas as pd
import matplotlib.pyplot as plt

df = pd.read_csv("./eval_time/rendimiento.csv")

plt.figure(figsize=(8,4))
plt.hist(df["tiempo_desc_ms"], bins=30)

plt.xlabel("Tiempo de descompresión (ms)")
plt.ylabel("Número de imágenes")
plt.title("Distribución del tiempo de descompresión")

plt.grid(alpha=0.3)

plt.tight_layout()
plt.savefig("hist_tiempo_desc.png", dpi=300)
plt.close()