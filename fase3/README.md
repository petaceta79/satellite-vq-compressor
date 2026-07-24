# Fase 3 — Quadtree multi-resolución (versión completa)

Implementación completa del compresor: VQ + Huffman (Fase 1) + modo de escape (Fase 1) + normalización por offset con DPCM/Rice (Fase 2) + esquema quadtree multi-resolución con umbral de error independiente por nivel (Fase 3).

Por defecto: **8×8 → 4×4 → 2×2**, configurable en `config.hpp`.

---

## Compilación

```bash
g++ -std=c++17 -O2 -o trainer trainer.cpp
g++ -std=c++17 -O2 -o encoder encoder.cpp
g++ -std=c++17 -O2 -o decoder decoder.cpp
g++ -std=c++17 -O2 -o compare tools/compare.cpp -I.
g++ -std=c++17 -O2 -o gen_test_image tools/gen_test_image.cpp -I.
chmod +x evaluate.sh
```

## Preparar el dataset

Igual que en fases anteriores — convierte tus carpetas `train`/`test` a formato VQIM:

```bash
python3 convert_to_vqim.py "../fotos ejemplo/train" ./train_vqim
python3 convert_to_vqim.py "../fotos ejemplo/test"  ./test_vqim
```

## Entrenar — genera los 3 codebooks en una sola ejecución

```bash
./trainer 256 codebook.vqcb train_vqim/list.txt
```

Esto crea `codebook_w8.vqcb`, `codebook_w4.vqcb`, `codebook_w2.vqcb` (uno por nivel configurado en `config.hpp`), cada uno entrenado sobre bloques ya normalizados (offset restado, como en la Fase 2).

## Comprimir — un umbral por nivel, del más grande al más pequeño

```bash
./encoder codebook.vqcb foto.vqim foto.vqz 3 3 5
```

El último argumento son **N números** (N = `vqconfig::NUM_LEVELS`, 3 por defecto), en el mismo orden que `WINDOW_SIZES` en `config.hpp`. En el ejemplo: umbral 3 para 8×8, 3 para 4×4, 5 para 2×2 — más tolerancia en los bloques más pequeños, que afectan a menos superficie de la imagen si se equivocan. El umbral se mide con **error máximo por componente** (no MSE — ver `idea_principal.txt`, sección 9.1 de `fases_desarrollo.txt`).

## Descomprimir — no necesita los umbrales

```bash
./decoder codebook.vqcb foto.vqz reconstruida.vqim
```

La estructura del árbol ya quedó codificada en los propios bits del fichero; el decoder solo repite la misma recursión leyendo esos bits. Puedes ponerlo .ppm para ver la decodificada.

## Evaluar sobre un conjunto de test

```bash
./evaluate.sh codebook.vqcb test_vqim/list.txt 3 3 5
```

Acepta tantos umbrales como pases (reenviados tal cual al `encoder`), así que sigue funcionando si cambias el número de niveles en `config.hpp` sin tocar el script. Genera el resumen agregado (ratio medio, PSNR medio, % de escape medio) sobre todo el conjunto — es lo que se usó para los informes en `analisis/`.

## Comparar visualmente una imagen concreta

```bash
python3 ver_comparacion.py original.jpg reconstruida.ppm comparacion.png
```

---

## Qué hace cada fichero

### `config.hpp` — configuración de la misión

Punto único de configuración. Define `CHANNELS`, `IMAGE_WIDTH`/`IMAGE_HEIGHT`, `BITS_PER_SAMPLE`, `OFFSET_RICE_K` (heredados de fases anteriores), y lo nuevo de esta fase:

```cpp
constexpr int NUM_LEVELS = 3;
constexpr uint32_t WINDOW_SIZES[NUM_LEVELS] = {8, 4, 2};
```

Cambiar la profundidad o los tamaños del quadtree es tocar solo estas dos líneas (deben tener siempre la misma longitud, y cada tamaño debe ser la mitad exacta del anterior).

### `multilevel.hpp` — módulo nuevo de esta fase

Evita duplicar entre `encoder.cpp` y `decoder.cpp` la lógica de nombrar y cargar los 3 codebooks. Contiene:
- `makeLevelPath(base, windowSize)`: la convención de nombres (`"codebook.vqcb"` + `4` → `"codebook_w4.vqcb"`).
- `LevelData` / `loadAllLevels(base)`: carga los N codebooks y construye el árbol de Huffman de cada uno, validando que cada uno coincida con lo que `config.hpp` espera para ese nivel.
- Las constantes `SUBDIVIDIR`/`NO_SUBDIVIDIR`: la semántica del bit que se usa en los nodos interiores del árbol (distinta de `FLAG_ESCAPE`/`FLAG_COMPRIMIDO`, que solo se usa en la hoja).

### `trainer.cpp` — entrena los N codebooks en una sola pasada

Carga todas las imágenes del manifest una única vez en memoria y, para cada nivel configurado, extrae los bloques de ese tamaño, los normaliza (resta su offset, igual que en la Fase 2) y corre *k-means* por separado, guardando cada resultado con `makeLevelPath`. Usa el mismo `K` para los tres niveles por simplicidad (ampliable a un `K` distinto por nivel si hiciera falta).

### `encoder.cpp` — la recursión del quadtree

La pieza con más lógica nueva. `encodeNode(x0, y0, level)` es la función recursiva: extrae el bloque de ese tamaño y posición, lo normaliza, busca su centroide más cercano en el codebook de ese nivel, y mide su error máximo (`blockMaxError`, de `escape.hpp`). Si no es la hoja: compara contra `thresholds[level]` para decidir "no subdividir" (comprime ahí, escribe offset+Huffman) o "subdividir" (recursión en los 4 cuadrantes). Si es la hoja: aplica el mismo mecanismo de escape que en la Fase 1. Antes de recorrer la imagen, la rellena (`padToMultiple`) hasta que sea múltiplo del tamaño del nivel raíz.

### `decoder.cpp` — el espejo exacto

`decodeNode(x0, y0, level)` recorre el árbol en el mismo orden que el encoder, leyendo primero el bit de subdivisión (en nodos interiores) o el flag de escape (en la hoja), y reconstruyendo cada bloque según corresponda. Al final recorta la imagen reconstruida a las dimensiones originales (guardadas en la cabecera), descartando el relleno de padding.

### Ficheros heredados sin cambios desde la Fase 2

- **`common.hpp`**: formato de imagen VQIM/PGM/PPM. Se le añadió únicamente `padToMultiple` (necesaria en esta fase por el nivel raíz más grande).
- **`huffman.hpp`**: construcción del árbol de Huffman + `BitWriter`/`BitReader`. Sin cambios — ya operaba sobre alfabetos de tamaño genérico.
- **`vq.hpp`**: extracción de bloques, distancia euclídea, *k-means*. Sin cambios — las funciones ya recibían el tamaño de ventana como parámetro, nunca lo tuvieron fijo.
- **`codebook.hpp`**: formato del fichero `.vqcb`. Sin cambios — el mismo formato de siempre, simplemente instanciado tres veces.
- **`escape.hpp`**: modo de escape + `blockMSE`/`blockMaxError`. Sin cambios — se sigue usando exactamente igual, solo que ahora se invoca en cada nivel del árbol en vez de una única vez.
- **`offset_codec.hpp`**: normalización + Rice/DPCM. Sin cambios — funciones genéricas por tamaño de vector, reutilizadas tal cual en los tres niveles.

### `tools/gen_test_image.cpp`, `tools/compare.cpp`

Herramientas auxiliares de prueba: generador de imágenes sintéticas y comparador MSE/PSNR independiente del que reporta el propio `encoder`. No forman parte del algoritmo.

### `convert_to_vqim.py`, `evaluate.sh`, `ver_comparacion.py`

Scripts de soporte: conversión de un dataset ya organizado en carpetas a formato VQIM, evaluación agregada sobre un conjunto de test (adaptado en esta fase para aceptar N umbrales), y comparación visual lado a lado de una imagen concreta.

### `analisis/`

Los dos informes de evaluación sobre el dataset EuroSAT completo (calidad de compresión y eficiencia/tiempos), con la configuración exacta usada (umbrales 3/3/5, K=256, 25.746 imágenes de entrenamiento, 1.255 de test) documentada en cada uno.
