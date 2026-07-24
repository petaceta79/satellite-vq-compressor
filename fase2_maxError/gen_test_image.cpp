// gen_test_image.cpp
// Genera una imagen sintetica (formas simples + textura + ruido) para poder
// probar el pipeline entrenador/codificador/decodificador sin depender de
// fotos reales. Admite cualquier numero de canales.
//
// Uso:
//   gen_test_image <width> <height> <channels> <seed> <salida.vqim>

#include <iostream>
#include <cmath>
#include <random>
#include <string>
#include "common.hpp"

int main(int argc, char** argv) {
    if (argc != 6) {
        std::cerr << "Uso: " << argv[0] << " <width> <height> <channels> <seed> <salida.vqim>\n";
        return 1;
    }
    uint32_t w = (uint32_t)std::stoul(argv[1]);
    uint32_t h = (uint32_t)std::stoul(argv[2]);
    uint32_t c = (uint32_t)std::stoul(argv[3]);
    uint32_t seed = (uint32_t)std::stoul(argv[4]);
    std::string outPath = argv[5];

    Image img; img.allocate(w, h, c);
    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> noiseDist(-8.0, 8.0);

    // Un par de "manchas" circulares con distinto nivel por canal, mas un
    // gradiente de fondo y textura de bordes, para que haya patrones locales
    // repetibles (utiles para que el codebook tenga algo que aprender).
    struct Blob { double cx, cy, r; };
    std::vector<Blob> blobs;
    std::uniform_real_distribution<double> px(0, w), py(0, h), pr(w*0.05, w*0.18);
    for (int i = 0; i < 6; ++i) blobs.push_back({px(rng), py(rng), pr(rng)});

    for (uint32_t y = 0; y < h; ++y) {
        for (uint32_t x = 0; x < w; ++x) {
            double base = 60.0 + 120.0 * ((double)x / w) * 0.5 + 120.0 * ((double)y / h) * 0.5;
            double blobContribution = 0.0;
            for (auto& b : blobs) {
                double d = std::sqrt((x-b.cx)*(x-b.cx) + (y-b.cy)*(y-b.cy));
                if (d < b.r) blobContribution += (b.r - d) * 1.5;
            }
            for (uint32_t ch = 0; ch < c; ++ch) {
                double phase = (double)ch / (double)c;
                double val = base + blobContribution * (0.6 + 0.4 * std::sin(phase * 6.28))
                             + noiseDist(rng);
                if (val < 0) val = 0;
                if (val > 255) val = 255;
                img.at(x, y, ch) = (uint8_t)val;
            }
        }
    }

    saveImageVQIM(outPath, img);
    std::cout << "Generada '" << outPath << "' (" << w << "x" << h << ", " << c << " canal(es))\n";
    return 0;
}
