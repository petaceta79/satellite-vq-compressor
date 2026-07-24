import pandas as pd
import matplotlib.pyplot as plt

df = pd.read_csv("./eval_time/rendimiento.csv")

plt.figure(figsize=(6,6))

plt.scatter(
    df["ratio"],
    df["tiempo_comp_ms"],
    s=10,
    alpha=0.5
)

plt.xlabel("Ratio de compresión")
plt.ylabel("Tiempo de compresión (ms)")
plt.title("Tiempo de compresión frente al ratio")

plt.grid(alpha=0.3)

plt.tight_layout()
plt.savefig("tiempo_vs_ratio.png", dpi=300)
plt.close()