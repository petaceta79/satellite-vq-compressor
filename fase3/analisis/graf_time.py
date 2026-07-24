import pandas as pd
import matplotlib.pyplot as plt

df = pd.read_csv("./eval_time/rendimiento.csv")

plt.figure(figsize=(8,4))
plt.hist(df["tiempo_comp_ms"], bins=30)

plt.xlabel("Tiempo de compresión (ms)")
plt.ylabel("Número de imágenes")
plt.title("Distribución del tiempo de compresión")

plt.grid(alpha=0.3)

plt.tight_layout()
plt.savefig("hist_tiempo_comp.png", dpi=300)
plt.close()