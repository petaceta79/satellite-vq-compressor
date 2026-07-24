// vq.hpp
// Extracción de vectores a partir de ventanas de la imagen (con soporte para
// N canales) y clustering k-means (con inicialización k-means++) para construir
// el codebook.
//
// Un vector = todos los píxeles de una ventana window x window, con sus
// "channels" componentes cada uno, aplanados en orden fila->columna->canal.
// Ej: ventana 4x4, 3 canales (RGB) -> vector de 48 valores.
//     ventana 4x4, 1 canal (IR)    -> vector de 16 valores.

#pragma once
#include <cstdint>
#include <vector>
#include <random>
#include <limits>
#include <stdexcept>
#include "common.hpp"

using Vec = std::vector<float>;

inline uint32_t vectorDim(uint32_t windowSize, uint32_t channels) {
    return windowSize * windowSize * channels;
}

// Numero de bloques completos que caben en la imagen (se descarta el resto
// sobrante en los bordes; esta version simple no hace padding).
inline void blockGrid(const Image& img, uint32_t windowSize, uint32_t& blocksX, uint32_t& blocksY) {
    blocksX = img.width  / windowSize;
    blocksY = img.height / windowSize;
}

inline Vec extractBlockVector(const Image& img, uint32_t bx, uint32_t by, uint32_t windowSize) {
    Vec v;
    v.reserve(vectorDim(windowSize, img.channels));
    uint32_t x0 = bx * windowSize, y0 = by * windowSize;
    for (uint32_t dy = 0; dy < windowSize; ++dy)
        for (uint32_t dx = 0; dx < windowSize; ++dx)
            for (uint32_t c = 0; c < img.channels; ++c)
                v.push_back((float)img.at(x0 + dx, y0 + dy, c));
    return v;
}

inline void writeBlockFromVector(Image& img, uint32_t bx, uint32_t by, uint32_t windowSize, const Vec& v) {
    uint32_t x0 = bx * windowSize, y0 = by * windowSize;
    size_t idx = 0;
    for (uint32_t dy = 0; dy < windowSize; ++dy)
        for (uint32_t dx = 0; dx < windowSize; ++dx)
            for (uint32_t c = 0; c < img.channels; ++c) {
                float val = v[idx++];
                if (val < 0) val = 0;
                if (val > 255) val = 255;
                img.at(x0 + dx, y0 + dy, c) = (uint8_t)(val + 0.5f);
            }
}

inline double sqDistance(const Vec& a, const Vec& b) {
    double s = 0.0;
    for (size_t i = 0; i < a.size(); ++i) {
        double d = (double)a[i] - (double)b[i];
        s += d * d;
    }
    return s;
}

// Devuelve el indice del centroide mas cercano
inline int nearestCentroid(const Vec& v, const std::vector<Vec>& centroids) {
    int best = 0;
    double bestDist = std::numeric_limits<double>::max();
    for (size_t k = 0; k < centroids.size(); ++k) {
        double d = sqDistance(v, centroids[k]);
        if (d < bestDist) { bestDist = d; best = (int)k; }
    }
    return best;
}

struct KMeansResult {
    std::vector<Vec> centroids;
    std::vector<uint64_t> counts; // nº de vectores de entrenamiento asignados a cada centroide
};

// k-means++ init + iteraciones de Lloyd. Semilla fija -> resultado reproducible.
inline KMeansResult trainKMeans(const std::vector<Vec>& data, uint32_t K, int maxIters, uint32_t seed = 42) {
    if (data.empty()) throw std::runtime_error("trainKMeans: no hay vectores de entrenamiento");
    if (K == 0) throw std::runtime_error("trainKMeans: K debe ser > 0");
    if (K > data.size())
        throw std::runtime_error("trainKMeans: K (" + std::to_string(K) +
                                  ") es mayor que el numero de vectores de entrenamiento (" +
                                  std::to_string(data.size()) + ")");

    std::mt19937 rng(seed);
    size_t dim = data[0].size();
    std::vector<Vec> centroids;
    centroids.reserve(K);

    // --- Inicializacion k-means++ ---
    std::uniform_int_distribution<size_t> uniform(0, data.size() - 1);
    centroids.push_back(data[uniform(rng)]);

    std::vector<double> distSq(data.size(), std::numeric_limits<double>::max());
    for (uint32_t k = 1; k < K; ++k) {
        double total = 0.0;
        for (size_t i = 0; i < data.size(); ++i) {
            double d = sqDistance(data[i], centroids.back());
            if (d < distSq[i]) distSq[i] = d;
            total += distSq[i];
        }
        if (total <= 0.0) {
            // todos los puntos restantes coinciden con centroides ya elegidos
            centroids.push_back(data[uniform(rng)]);
            continue;
        }
        std::uniform_real_distribution<double> ud(0.0, total);
        double target = ud(rng);
        double acc = 0.0;
        size_t chosen = data.size() - 1;
        for (size_t i = 0; i < data.size(); ++i) {
            acc += distSq[i];
            if (acc >= target) { chosen = i; break; }
        }
        centroids.push_back(data[chosen]);
    }

    // --- Iteraciones de Lloyd ---
    std::vector<int> assignment(data.size(), -1);
    for (int iter = 0; iter < maxIters; ++iter) {
        bool changed = false;
        // Paso 1: asignar cada vector a su centroide mas cercano
        for (size_t i = 0; i < data.size(); ++i) {
            int best = nearestCentroid(data[i], centroids);
            if (best != assignment[i]) { assignment[i] = best; changed = true; }
        }
        // Paso 2: recalcular centroides como la media de los vectores asignados
        std::vector<Vec> sums(K, Vec(dim, 0.0f));
        std::vector<uint64_t> counts(K, 0);
        for (size_t i = 0; i < data.size(); ++i) {
            int a = assignment[i];
            counts[a]++;
            for (size_t d = 0; d < dim; ++d) sums[a][d] += data[i][d];
        }
        for (uint32_t k = 0; k < K; ++k) {
            if (counts[k] == 0) {
                // centroide "muerto": reiniciarlo en el vector con mayor error actual
                size_t worst = 0;
                double worstDist = -1;
                for (size_t i = 0; i < data.size(); ++i) {
                    double d = sqDistance(data[i], centroids[assignment[i]]);
                    if (d > worstDist) { worstDist = d; worst = i; }
                }
                centroids[k] = data[worst];
                continue;
            }
            for (size_t d = 0; d < dim; ++d) centroids[k][d] = (float)(sums[k][d] / (double)counts[k]);
        }
        if (!changed && iter > 0) break;
    }

    // Recuento final de asignaciones (para las frecuencias que alimentan Huffman)
    std::vector<uint64_t> finalCounts(K, 0);
    for (size_t i = 0; i < data.size(); ++i) {
        int a = nearestCentroid(data[i], centroids);
        finalCounts[a]++;
    }

    return {centroids, finalCounts};
}
