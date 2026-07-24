// trainer.cpp
// FASE 3: entrena UN codebook por cada nivel del quadtree (ver config.hpp,
// vqconfig::WINDOW_SIZES), en una sola ejecucion sobre el mismo manifest de
// imagenes. Genera, para cada tamaño W configurado:
//
//   <salida_base>_wW.vqcb
//
// Igual que en la Fase 2, cada bloque se normaliza (se le resta su offset)
// ANTES de entrar al clustering — el codebook de cada nivel aprende formas,
// no niveles de brillo.
//
// Uso:
//   trainer <K> <salida_base.vqcb> <manifest.txt>
//
// Ejemplo (config.hpp con WINDOW_SIZES = {8,4,2}):
//   trainer 256 codebook.vqcb train_vqim/list.txt
//   -> genera codebook_w8.vqcb, codebook_w4.vqcb, codebook_w2.vqcb
//
// Nota: se usa el mismo K para los tres niveles por simplicidad. Si en el
// futuro interesa un K distinto por nivel (ej. menos patrones para 2x2,
// que tiene un espacio de formas mucho mas pequeño), es un cambio pequeño:
// aceptar un K por nivel en vez de uno solo.

#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include "config.hpp"
#include "common.hpp"
#include "vq.hpp"
#include "codebook.hpp"
#include "offset_codec.hpp"
#include "multilevel.hpp"

static std::vector<std::string> readManifest(const std::string& manifestPath) {
    std::ifstream f(manifestPath);
    if (!f) throw std::runtime_error("No se pudo abrir el manifest: " + manifestPath);
    std::vector<std::string> paths;
    std::string line;
    while (std::getline(f, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t'))
            line.pop_back();
        if (!line.empty()) paths.push_back(line);
    }
    return paths;
}

int main(int argc, char** argv) {
    if (argc != 4) {
        std::cerr << "Uso: " << argv[0] << " <K> <salida_base.vqcb> <manifest.txt>\n";
        return 1;
    }

    try {
        uint32_t K              = (uint32_t)std::stoul(argv[1]);
        std::string outBase     = argv[2];
        std::string manifest    = argv[3];

        std::vector<std::string> imagePaths = readManifest(manifest);
        std::cout << "Entrenador VQ (Fase 3, multi-nivel)\n"
                  << "  niveles:  " << vqconfig::NUM_LEVELS << "\n"
                  << "  canales:  " << vqconfig::CHANNELS << "\n"
                  << "  K:        " << K << " (igual para todos los niveles)\n"
                  << "  imagenes: " << imagePaths.size() << " (leidas de '" << manifest << "')\n\n";

        // Cargamos todas las imagenes una sola vez; se reextraen bloques de
        // cada tamaño a partir del mismo conjunto en cada iteracion de nivel.
        std::vector<Image> images;
        for (const auto& path : imagePaths) {
            Image img = loadImageAuto(path);
            if (img.channels != vqconfig::CHANNELS) {
                std::cerr << "Aviso: '" << path << "' tiene " << img.channels
                          << " canales, config.hpp espera " << vqconfig::CHANNELS << ". Se omite.\n";
                continue;
            }
            images.push_back(std::move(img));
        }
        if (images.empty()) {
            std::cerr << "Error: no se cargo ninguna imagen valida.\n";
            return 1;
        }

        for (int lvl = 0; lvl < vqconfig::NUM_LEVELS; ++lvl) {
            uint32_t ws = vqconfig::WINDOW_SIZES[lvl];
            std::cout << "--- Nivel " << lvl << " (ventana " << ws << "x" << ws << ") ---\n";

            std::vector<Vec> trainingData;
            for (const auto& img : images) {
                uint32_t bx, by;
                blockGrid(img, ws, bx, by);
                if (bx == 0 || by == 0) continue; // imagen mas pequeña que esta ventana
                for (uint32_t y = 0; y < by; ++y)
                    for (uint32_t x = 0; x < bx; ++x) {
                        Vec block = extractBlockVector(img, x, y, ws);
                        int32_t offset = computeOffset(block);
                        trainingData.push_back(normalizeBlock(block, offset));
                    }
            }
            std::cout << "  vectores de entrenamiento: " << trainingData.size() << "\n";

            if (trainingData.empty()) {
                std::cerr << "  Error: sin bloques para este nivel, se omite.\n";
                continue;
            }
            uint32_t levelK = K;
            if (levelK > trainingData.size()) {
                std::cerr << "  Aviso: K (" << levelK << ") > vectores disponibles ("
                          << trainingData.size() << "), se reduce K para este nivel.\n";
                levelK = (uint32_t)trainingData.size();
            }

            KMeansResult result = trainKMeans(trainingData, levelK, /*maxIters=*/50);

            Codebook cb;
            cb.windowSize = ws;
            cb.channels = vqconfig::CHANNELS;
            cb.K = levelK;
            cb.centroids = result.centroids;
            cb.freqs = result.counts;

            std::string outPath = makeLevelPath(outBase, ws);
            saveCodebook(outPath, cb);

            uint64_t used = 0;
            for (auto f : result.counts) if (f > 0) used++;
            std::cout << "  guardado en '" << outPath << "' (centroides usados: "
                      << used << " / " << levelK << ")\n\n";
        }

        std::cout << "Entrenamiento completo.\n";

    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        return 1;
    }
    return 0;
}
