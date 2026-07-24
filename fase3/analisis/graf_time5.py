import pandas as pd
import matplotlib.pyplot as plt

df = pd.read_csv("./eval_time/rendimiento.csv")

plt.figure(figsize=(5,5))

plt.boxplot(df["tiempo_comp_ms"])

plt.ylabel("Tiempo de compresión (ms)")
plt.title("Distribución del tiempo de compresión")

plt.grid(alpha=0.3)

plt.tight_layout()
plt.savefig("boxplot_compresion.png", dpi=300)
plt.close()