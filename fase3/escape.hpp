// escape.hpp
// Modo de escape: para bloques que no se parecen lo suficiente a ningun
// centroide del codebook, se transmiten sin comprimir en vez de forzarlos
// a un patron que no les corresponde.
//
// DISEÑO: un unico bit de flag precede a cada bloque.
//   0 -> ESCAPE: le siguen los valores en crudo del bloque, bit a bit,
//        con el ancho nativo del sensor (vqconfig::BITS_PER_SAMPLE).
//   1 -> COMPRIMIDO: le sigue el codigo Huffman del centroide.
//
// Esto garantiza que el escape sea, literalmente, el codigo mas corto
// posible (1 bit) — no puede haber nada mas corto — sin depender de
// ninguna estimacion de frecuencia hecha durante el entrenamiento. El
// umbral que decide cuando escapar es una decision exclusiva del
// codificador (no afecta al entrenador ni al codebook).
//
// Este fichero es intencionadamente independiente de huffman.hpp/vq.hpp
// salvo por los tipos basicos: si en el futuro se quiere cambiar la
// estrategia de escape (por ejemplo, codificar el crudo con Rice en vez
// de bits fijos), el cambio queda contenido aqui.

#pragma once
#include <cstdint>
#include "config.hpp"
#include "vq.hpp"
#include "huffman.hpp"

constexpr uint32_t ESCAPE_FLAG_BITS = 1;
constexpr uint32_t FLAG_ESCAPE     = 0;
constexpr uint32_t FLAG_COMPRIMIDO = 1;

// Error cuadratico medio por componente entre un bloque y su centroide
// mas cercano. Es la metrica que se compara contra el umbral de escape.
inline double blockMSE(const Vec& block, const Vec& centroid) {
    return sqDistance(block, centroid) / (double)block.size();
}

// Error MAXIMO por componente (norma L-infinito / Chebyshev), en vez de la
// media (MSE). Protege contra un solo componente muy mal reconstruido
// aunque el resto compense el promedio — la metrica que se decidio usar
// para las decisiones de escape/subdivision tras el analisis de la Fase 2.
inline double blockMaxError(const Vec& block, const Vec& centroid) {
    double maxDiff = 0.0;
    for (size_t i = 0; i < block.size(); ++i) {
        double d = (double)block[i] - (double)centroid[i];
        if (d < 0) d = -d;
        if (d > maxDiff) maxDiff = d;
    }
    return maxDiff;
}

inline void writeRawBlock(BitWriter& writer, const Vec& block) {
    for (float v : block) {
        int32_t iv = (int32_t)(v + 0.5f);
        if (iv < 0) iv = 0;
        if ((uint32_t)iv > vqconfig::MAX_SAMPLE_VALUE) iv = (int32_t)vqconfig::MAX_SAMPLE_VALUE;
        writer.writeBits((uint32_t)iv, (uint8_t)vqconfig::BITS_PER_SAMPLE);
    }
}

inline Vec readRawBlock(BitReader& reader, uint32_t dim) {
    Vec block(dim);
    for (uint32_t i = 0; i < dim; ++i)
        block[i] = (float)reader.readBits((uint8_t)vqconfig::BITS_PER_SAMPLE);
    return block;
}
