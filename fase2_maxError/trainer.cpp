// trainer.cpp
// Fase offline: entrena el codebook a partir de un conjunto de imagenes de
// referencia. Los parametros estructurales (canales, tamano de ventana) se
// leen de config.hpp, NO se pasan por linea de comandos — asi el binario
// queda fijado a una unica mision y no hay riesgo de invocarlo con valores
// que no coincidan con lo que espera el encoder/decoder.
//
// FASE 2: cada bloque se normaliza (se le resta su offset/brillo, ver
// offset_codec.hpp) ANTES de entrar al clustering — asi el codebook aprende
// solo FORMAS, independientes del nivel de brillo de la escena. El offset
// no se guarda aqui: es una decision del codificador en cada compresion.
//
// Uso:
//   trainer <K> <salida.vqcb> <manifest.txt>
//
// <manifest.txt>: fichero de texto con una ruta de imagen por linea (por
// ejemplo, el list.txt que genera convert_to_vqim.py). Se lee dentro del
// programa en vez de pasarse como argumentos sueltos, porque con datasets
// grandes (miles de imagenes) el propio sistema operativo rechaza una linea
// de comandos tan larga ("La lista de argumentos es demasiado larga" /
// "Argument list too long", limite ARG_MAX del shell).
//
// Ejemplo (con config.hpp puesto a CHANNELS=3, WINDOW_SIZE=4, EuroSAT):
//   trainer 256 codebook.vqcb train_vqim/list.txt
//
// Para otra mision: edita config.hpp (canales, ventana), recompila, y usa
// exactamente el mismo comando.

#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include "config.hpp"
#include "common.hpp"
#include "vq.hpp"
#include "codebook.hpp"
#include "offset_codec.hpp"

static std::vector<std::string> readManifest(const std::string& manifestPath) {
    std::ifstream f(manifestPath);
    if (!f) throw std::runtime_error("No se pudo abrir el manifest: " + manifestPath);
    std::vector<std::string> paths;
    std::string line;
    while (std::getline(f, line)) {
        // quita espacios/retornos de carro sobrantes (ficheros generados en Windows
        // pueden traer \r al final de linea)
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t'))
            line.pop_back();
        if (!line.empty()) paths.push_back(line);
    }
    return paths;
}

int main(int argc, char** argv) {
    if (argc != 4) {
        std::cerr << "Uso: " << argv[0] << " <K> <salida.vqcb> <manifest.txt>\n";
        return 1;
    }

    try {
        uint32_t K            = (uint32_t)std::stoul(argv[1]);
        std::string outPath   = argv[2];
        std::string manifest  = argv[3];

        std::vector<std::string> imagePaths = readManifest(manifest);

        std::cout << "Entrenador VQ\n"
                  << "  ventana:  " << vqconfig::WINDOW_SIZE << "x" << vqconfig::WINDOW_SIZE << "\n"
                  << "  canales:  " << vqconfig::CHANNELS << "\n"
                  << "  K:        " << K << "\n"
                  << "  imagenes: " << imagePaths.size() << " (leidas de '" << manifest << "')\n\n";

        std::vector<Vec> trainingData;

        for (const auto& path : imagePaths) {
            Image img = loadImageAuto(path);
            if (img.channels != vqconfig::CHANNELS) {
                std::cerr << "Aviso: '" << path << "' tiene " << img.channels
                          << " canales, config.hpp espera " << vqconfig::CHANNELS << ". Se omite.\n";
                continue;
            }
            if (img.width != vqconfig::IMAGE_WIDTH || img.height != vqconfig::IMAGE_HEIGHT) {
                std::cerr << "Aviso: '" << path << "' es " << img.width << "x" << img.height
                          << ", config.hpp espera " << vqconfig::IMAGE_WIDTH << "x"
                          << vqconfig::IMAGE_HEIGHT << ". Se procesa igualmente.\n";
            }
            uint32_t bx, by;
            blockGrid(img, vqconfig::WINDOW_SIZE, bx, by);
            if (bx == 0 || by == 0) {
                std::cerr << "Aviso: '" << path << "' es mas pequena que la ventana. Se omite.\n";
                continue;
            }
            size_t before = trainingData.size();
            for (uint32_t y = 0; y < by; ++y)
                for (uint32_t x = 0; x < bx; ++x) {
                    Vec block = extractBlockVector(img, x, y, vqconfig::WINDOW_SIZE);
                    int32_t offset = computeOffset(block);
                    trainingData.push_back(normalizeBlock(block, offset));
                }
            (void)before;
        }
        std::cout << "Total de vectores de entrenamiento: " << trainingData.size() << "\n";

        if (trainingData.empty()) {
            std::cerr << "Error: no se ha extraido ningun bloque de entrenamiento.\n";
            return 1;
        }
        if (K > trainingData.size()) {
            std::cerr << "Error: K (" << K << ") es mayor que el numero de vectores disponibles ("
                      << trainingData.size() << ").\n";
            return 1;
        }

        std::cout << "Ejecutando k-means...\n";
        KMeansResult result = trainKMeans(trainingData, K, /*maxIters=*/50);

        Codebook cb;
        cb.windowSize = vqconfig::WINDOW_SIZE;
        cb.channels = vqconfig::CHANNELS;
        cb.K = K;
        cb.centroids = result.centroids;
        cb.freqs = result.counts;

        saveCodebook(outPath, cb);

        uint64_t used = 0;
        for (auto f : result.counts) if (f > 0) used++;
        std::cout << "Codebook guardado en '" << outPath << "'\n"
                  << "  centroides usados: " << used << " / " << K << "\n";

    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        return 1;
    }
    return 0;
}
