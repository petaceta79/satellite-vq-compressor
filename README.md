# Compresión de imágenes de satélite mediante Cuantización Vectorial + Huffman

Compresor de imágenes con pérdida controlada, diseñado específicamente para aplicarse a bordo de un satélite, entrenado con datos del propio sensor/misión en vez de ser un compresor de propósito general. Implementado en C++, sin dependencias externas, en tres fases incrementales.

---

## 1. La idea

La compresión clásica de propósito general (Huffman, LZ77...) trata los datos como una secuencia de símbolos independientes y explota la frecuencia con la que aparece cada símbolo. Este proyecto explota, además, dos tipos de redundancia que un compresor genérico no puede aprovechar:

- **Redundancia espacial dentro de una misma imagen** (zonas planas, bordes, texturas que se repiten).
- **Redundancia entre imágenes distintas de la misma fuente** (mismo sensor, misma misión), que suelen compartir el mismo tipo de patrones locales aunque muestren escenas diferentes.

En vez de comprimir píxel a píxel, se comprime por **bloques de píxeles contiguos**. Cada bloque se sustituye por el patrón más parecido de un diccionario (*codebook*) entrenado de antemano con imágenes representativas de la misión, y se transmite solo el código de ese patrón. Es una técnica conocida en la literatura como **Cuantización Vectorial (VQ)**, combinada con **codificación entrópica (Huffman)** sobre los índices del diccionario. Lo específico de este proyecto es entrenar el diccionario con datos del propio sensor y misión — no un diccionario genérico — lo cual permite superar a un compresor de propósito general para ese caso concreto.

### Los dos componentes

- **VQ (con pérdida):** agrupa bloques de píxeles parecidos y los sustituye por un único representante (centroide). Aquí es donde se pierde algo de calidad, de forma controlada y acotada.
- **Huffman (sin pérdida adicional):** una vez que cada bloque es solo un índice dentro del diccionario, se codifican esos índices con longitud variable según su frecuencia de aparición — los patrones más comunes ocupan menos bits.

### Generalización a N canales y N dimensiones

El vector de cada bloque se define como `(window_size ^ D) × channels`, donde `D` son las dimensiones espaciales del sensor (2 para una imagen normal) y `channels` el número de bandas (1 = infrarrojo/gris, 3 = RGB, N = multiespectral). El algoritmo de fondo —extraer vectores, agrupar con *k-means*, codificar con Huffman— es idéntico sea cual sea `channels`; cambiar de sensor es solo cambiar un parámetro de configuración, no rehacer el código.

### Las dos fases de operación

| | Cuándo | Qué hace |
|---|---|---|
| **Offline (entrenamiento)** | Una única vez, en tierra, sin restricción de tiempo | Se recopila un corpus representativo, se extraen bloques, se agrupan con *k-means* en `K` centroides, y se construye la tabla de Huffman a partir de sus frecuencias de uso. |
| **Online (operación)** | Cada imagen nueva | **Compresión (a bordo):** buscar el centroide más parecido a cada bloque y emitir su código Huffman. **Descompresión (en tierra):** decodificar Huffman y hacer *lookup* directo del centroide — sin búsquedas, prácticamente instantáneo. |

---

## 2. Dónde se aplica: la misión de satélite

El diseño está pensado explícitamente para un satélite con **ventanas de contacto limitadas** (no hay conexión permanente con tierra) y hardware de a bordo modesto:

- El coste computacional caro (entrenar el *codebook*) se paga **una sola vez, en tierra**, sin restricción de tiempo real.
- La compresión a bordo es barata (búsqueda en un *codebook* de tamaño fijo por bloque), asumible por hardware limitado.
- La descompresión en tierra es prácticamente instantánea, lo que permite procesar muchas imágenes en poco tiempo de contacto.
- El *codebook* se sube una única vez al satélite; no hace falta retransmitirlo en cada ventana de contacto, así que todo el ancho de banda disponible se dedica a datos de imagen.
- Se descartó explícitamente el diferencial temporal entre fotos consecutivas (como en vídeo): al haber desplazamiento orbital entre capturas, las escenas no comparten píxeles alineados, y registrar geométricamente las imágenes sería más caro que todo el esquema de VQ. El propio VQ ya explota "similitud entre fotos", pero a nivel de patrones estadísticos (formas, texturas típicas del sensor) en vez de píxeles literales alineados — funciona igual de bien entre fotos separadas por minutos, horas o días.

El prototipo se ha desarrollado y validado sobre **EuroSAT** (imágenes RGB de 64×64), como banco de pruebas accesible, pero el diseño (canales configurables, geometría de ventana parametrizable) está pensado para adaptarse a un sensor real de la misión (p. ej. infrarrojo de 1 canal) sin rehacer el algoritmo.

---

## 3. Fases de desarrollo

El proyecto se construyó de forma incremental, cada fase validada de extremo a extremo antes de pasar a la siguiente. La descripción completa está en [`fases_desarrollo.txt`](./fases_desarrollo.txt) y [`idea_principal.txt`](./idea_principal.txt); resumen aquí:

### Fase 1 — Versión simple + modo de escape

VQ + Huffman básico, con ventana de tamaño fijo, sin normalización. Incluye desde el principio el **modo de escape**: como ningún corpus de entrenamiento cubre absolutamente todos los casos, si un bloque no se parece lo suficiente a ningún centroide (según un umbral de error), se transmite **sin comprimir**, en vez de forzarlo a un patrón que no le corresponde. El coste de este mecanismo está acotado matemáticamente: en el peor caso (todo el bloque escapa), el fichero comprimido crece muy poco sobre el original (overhead medido de ~0.5% en el peor caso de prueba), gracias a codificar el flag de escape con el mínimo número de bits posible.

### Fase 2 — Normalización por bloque (offset)

Antes de comparar o entrenar, a cada bloque se le resta su valor mínimo (*offset*), separando la **forma** del patrón (textura, borde) de su **nivel de brillo absoluto**. Esto permite que el *codebook* generalice mucho mejor: dos bloques con la misma textura pero distinto brillo (una zona a plena luz frente a una en sombra) ahora colapsan al mismo centroide, en vez de necesitar uno distinto cada uno. El *offset* se transmite en diferencial (DPCM) respecto al del bloque comprimido anterior, codificado con **Rice** — eficiente para números pequeños y sin necesitar ninguna tabla de frecuencias.

### Fase 3 — Quadtree multi-resolución

No toda la imagen necesita el mismo nivel de detalle. Se sustituye el tamaño de ventana único por varios niveles anidados (por defecto **8×8 → 4×4 → 2×2**), cada uno con su propio *codebook* entrenado y su propio umbral de error configurable de forma independiente. Para cada región: se prueba primero el bloque más grande; si el error no cabe en su umbral, se subdivide en 4 cuadrantes y se repite con el nivel siguiente, hasta llegar al tamaño mínimo, donde si tampoco encaja, se recurre al modo de escape de la Fase 1. Esto concentra el gasto de bits donde realmente hace falta detalle y ahorra mucho en zonas homogéneas.

Como refinamiento adicional, tras comparar experimentalmente el criterio de error, se sustituyó el **MSE** (error cuadrático medio, que puede esconder un único píxel muy mal reconstruido si el resto del bloque compensa el promedio) por el **error máximo por componente** (norma L∞ / Chebyshev), que garantiza que ningún valor individual se desvíe más de lo permitido, sin importar cómo compensen los demás — relevante para análisis cuantitativos posteriores (p. ej. índices de vegetación tipo NDVI) donde un solo píxel puede desplazar una clasificación.

---

## 4. Resultados experimentales (Fase 3)

Evaluación sobre el dataset EuroSAT: **25.746 imágenes de entrenamiento** y **1.255 imágenes de test** (conjuntos separados, para que los resultados sean representativos de generalización real). Configuración: quadtree 8×8→4×4→2×2 con umbrales de error máximo de **3, 3 y 5** respectivamente, *codebook* de **256 centroides** por nivel. Los análisis completos están en [`fase3/analisis/`](./fase3/analisis/).

### Calidad de compresión

- **Ratio de compresión medio: 2.16:1** — reduce el tamaño a menos de la mitad, de media.
- **PSNR medio: 46.22 dB** — calidad alta, diferencias visuales poco apreciables. La distribución se concentra fuertemente entre 43-47 dB, con muy pocas imágenes por debajo de 41 dB.
- **541 bloques en modo escape**, de media, por imagen.
- La distribución del ratio de compresión es asimétrica con cola larga: la mayoría de imágenes se sitúan entre 1 y 2, pero un subconjunto con más redundancia espacial alcanza ratios de hasta 23:1 sin apenas pérdida de PSNR (45-47 dB) — el algoritmo se adapta al contenido de cada imagen, no aplica una compresión uniforme.
- Correlación ratio-calidad: **r = −0.385** (negativa, débil-moderada). Más compresión tiende a implicar algo menos de calidad, pero la relación dista de ser fuerte ni determinista — el contenido de cada imagen importa más que el ratio en sí.

### Eficiencia (tiempo de compresión)

- Compresión: **10-13 ms por imagen** de forma típica (pico marcado en 12 ms), con una cola pequeña de casos hasta 16-20 ms.
- La descompresión no se incluye como variable de interés: al ser solo *lookup* de tabla tras Huffman, su coste es marginal y prácticamente constante.
- El tiempo de compresión **no depende del PSNR** obtenido, pero sí muestra una relación débil con el ratio: las imágenes más homogéneas (más bloques grandes sin subdividir) se comprimen ligeramente más rápido, al procesar menos bloques en total.
- Coste teórico confirmado empíricamente: `coste_por_imagen = número_de_bloques × K × D` — lineal en el número de bloques y en `K`, sin comportamientos cuadráticos ni casos degenerados.
- El coste caro del sistema (entrenar con *k-means* sobre 25.746 imágenes) es exclusivamente offline y no condiciona en absoluto la velocidad de operación real.

---

## 5. Conclusión

Los resultados confirman que el diseño cumple su objetivo: **calidad alta y estable** (PSNR medio 46 dB, con muy baja dispersión) junto a una **reducción de tamaño apreciable** (2.16:1 de media, con casos puntuales muy superiores según el contenido), a un **coste computacional bajo y predecible** en la fase que de verdad importa para el caso de uso — la compresión a bordo, del orden de milisegundos por imagen, muy por debajo de cualquier restricción razonable de una ventana de contacto de satélite.

El comportamiento observado es coherente con la teoría en la que se basa el diseño: la variabilidad del ratio de compresión refleja directamente cuánta redundancia espacial y entre imágenes tiene cada escena — el algoritmo no impone una compresión artificial uniforme, se adapta al contenido, y cuando no encuentra un patrón adecuado, el modo de escape garantiza que la calidad nunca se degrada por debajo del umbral fijado, a un coste de tamaño acotado y conocido de antemano.

### Honestidad sobre el estado del arte

El concepto base (VQ + Huffman entrenado con imágenes de satélite) no es nuevo — existen trabajos publicados que hacen algo equivalente desde los años 90 (codebooks LBG sobre imágenes Landsat, VQ a bordo del satélite ENVISAT). El valor de este proyecto no está en inventar una técnica nueva, sino en la **especialización completa para un sensor y misión concretos** (geometría de ventana adaptable, canales configurables, normalización, quadtree con umbrales por nivel, modo de escape con coste acotado), combinados e implementados de una forma ajustada al caso de uso real y validados con datos y métricas reales, no solo teóricamente.

### Trabajo futuro

- **Optimización de la búsqueda de centroide** (única parte del sistema con margen de mejora real en velocidad): la búsqueda actual es por fuerza bruta, `O(K)` por bloque. La vía con mejor relación esfuerzo/beneficio es **TSVQ** (codebook organizado en árbol binario), que baja el coste a `O(log K)` — con K=256, de 256 comparaciones a unas 8 por bloque. También caben paralelización/SIMD (cada bloque es independiente) y terminación temprana por desigualdad triangular.
- **Métrica de error híbrida**: comparar MSE vs. error máximo de forma más sistemática, o combinar ambos criterios, ya evaluado parcialmente pero pendiente de un análisis exhaustivo con métricas de tarea real (p. ej. impacto en clasificación NDVI), no solo PSNR genérico.
- **Codebooks posicionales** (opcional, no implementado): entrenar diccionarios distintos según la zona de la imagen, si el contenido esperado varía de forma consistente entre franjas (relevante en órbitas fijas donde, por ejemplo, el horizonte siempre aparece en la misma zona del encuadre).

