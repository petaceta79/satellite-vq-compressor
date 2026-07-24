import pandas as pd
import matplotlib.pyplot as plt

df = pd.read_csv("./eval_time/rendimiento.csv")

plt.figure(figsize=(6,6))

plt.scatter(
    df["tiempo_comp_ms"],
    df["tiempo_desc_ms"],
    s=10,
    alpha=0.5
)

plt.xlabel("Tiempo de compresión (ms)")
plt.ylabel("Tiempo de descompresión (ms)")
plt.title("Compresión frente a descompresión")

plt.grid(alpha=0.3)

plt.tight_layout()
plt.savefig("comp_vs_desc.png", dpi=300)
plt.close()