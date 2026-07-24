// offset_codec.hpp
// FASE 2: separar el PATRON (forma) del NIVEL DE BRILLO (offset) de cada
// bloque, para que el codebook aprenda formas independientes de cuan claro
// u oscuro esta el bloque en la escena.
//
// Este fichero es intencionadamente independiente de escape.hpp: los
// bloques en modo escape siguen transmitiendo sus valores absolutos tal
// cual (ya son exactos, no necesitan offset). El offset solo interviene en
// el camino de los bloques QUE SI se comprimen contra el codebook.
//
// DISEÑO:
//   offset(bloque) = min(bloque)              -- un unico escalar por bloque,
//                                                 calculado sobre TODOS los
//                                                 componentes (todas las
//                                                 posiciones y canales a la vez)
//   forma(bloque)  = bloque - offset            -- vector que entra al codebook
//
// El offset de cada bloque comprimido se transmite en DIFERENCIAL (DPCM)
// respecto al offset del bloque comprimido anterior (bloques en escape no
// participan de esta cadena, porque no transmiten offset). Como zonas
// contiguas de una escena real suelen tener brillo parecido, esa diferencia
// suele ser pequeña, y se codifica con Rice (Golomb-Rice), eficiente para
// distribuciones concentradas alrededor de cero, sin necesitar ninguna tabla
// de frecuencias ni depender del entrenamiento.

#pragma once
#include <cstdint>
#include "config.hpp"
#include "vq.hpp"
#include "huffman.hpp" // BitWriter / BitReader

// --- Normalizacion: separar forma de brillo ---

inline int32_t computeOffset(const Vec& block) {
    float m = block[0];
    for (float v : block) if (v < m) m = v;
    return (int32_t)(m + 0.5f);
}

inline Vec normalizeBlock(const Vec& block, int32_t offset) {
    Vec out(block.size());
    for (size_t i = 0; i < block.size(); ++i) out[i] = block[i] - (float)offset;
    return out;
}

inline Vec denormalizeBlock(const Vec& shapeBlock, int32_t offset) {
    Vec out(shapeBlock.size());
    for (size_t i = 0; i < shapeBlock.size(); ++i) {
        float v = shapeBlock[i] + (float)offset;
        if (v < 0) v = 0;
        if (v > (float)vqconfig::MAX_SAMPLE_VALUE) v = (float)vqconfig::MAX_SAMPLE_VALUE;
        out[i] = v;
    }
    return out;
}

// --- Codificacion Rice (Golomb-Rice) del offset, en diferencial ---
//
// zigzag: convierte un entero con signo en uno sin signo, intercalando los
// negativos entre los positivos (0,-1,1,-2,2,...), para poder codificar con
// Rice (que solo trabaja con enteros sin signo) sin perder el signo.

inline uint32_t zigzagEncode(int32_t v) {
    return (uint32_t)((v << 1) ^ (v >> 31));
}
inline int32_t zigzagDecode(uint32_t u) {
    return (int32_t)(u >> 1) ^ -(int32_t)(u & 1);
}

// k (vqconfig::OFFSET_RICE_K) controla el compromiso: mas bajo favorece
// diferencias muy pequeñas (cerca de 0) pero penaliza fuerte las grandes;
// mas alto es mas "plano" ante diferencias mayores. Ver config.hpp.
inline void writeRice(BitWriter& w, int32_t delta, uint8_t k) {
    uint32_t u = zigzagEncode(delta);
    uint32_t q = u >> k;
    for (uint32_t i = 0; i < q; ++i) w.writeBits(1, 1); // parte unaria: q unos...
    w.writeBits(0, 1);                                   // ...seguidos de un cero
    if (k > 0) w.writeBits(u & ((1u << k) - 1), k);       // resto de k bits
}

inline int32_t readRice(BitReader& r, uint8_t k) {
    uint32_t q = 0;
    while (r.readBit() == 1) q++;
    uint32_t rem = (k > 0) ? r.readBits(k) : 0;
    uint32_t u = (q << k) | rem;
    return zigzagDecode(u);
}
