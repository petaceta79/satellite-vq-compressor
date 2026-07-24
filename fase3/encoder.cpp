// encoder.cpp
// FASE 3: comprime una imagen con un esquema quadtree multi-resolucion.
//
// Para cada tile del nivel raiz (el mas grande, WINDOW_SIZES[0]) se evalua
// si comprime bien contra el codebook de ese nivel. Si el error esta
// dentro del umbral de ese nivel, se comprime ahi mismo (con offset+Huffman,
// igual que en la Fase 2). Si no, se subdivide en 4 cuadrantes y se repite
// el proceso con el siguiente nivel (mas pequeño). En el ULTIMO nivel (el
// mas pequeño, la hoja) ya no hay subdivision posible: si el error sigue
// sin caber en su umbral, el bloque va a modo escape (igual que en las
// Fases 1 y 2).
//
// Uso:
//   encoder <codebook_base.vqcb> <entrada> <salida.vqz> <umbral_nivel0> [umbral_nivel1 ...]
//
// Se espera un umbral por cada nivel configurado en config.hpp
// (vqconfig::NUM_LEVELS), en el mismo orden que vqconfig::WINDOW_SIZES
// (del mas grande al mas pequeño). Ejemplo con WINDOW_SIZES={8,4,2}:
//
//   encoder codebook.vqcb foto.vqim foto.vqz 4 5 8
//   (umbral 4 para 8x8, 5 para 4x4, 8 para 2x2 -> mas tolerancia en los
//    bloques mas pequeños, que afectan a un area menor de la imagen)
//
// La metrica de error usada para decidir es el ERROR MAXIMO por componente
// (blockMaxError, ver escape.hpp), no el MSE — decision tomada tras el
// analisis de la Fase 2 (protege mejor contra un unico pixel muy desviado).
//
// Formato del fichero comprimido (.vqz), FASE 3:
//   offset 0:  magic "VQE3"        (4 bytes)
//   offset 4:  origWidth  (uint32 LE)
//   offset 8:  origHeight (uint32 LE)
//   offset 12: channels   (uint32 LE)
//   offset 16: flujo de bits (estructura autodescrita por los propios bits
//              de subdivision — no hace falta guardar un numero de bloques,
//              el propio arbol se delimita solo)

#include <iostream>
#include <fstream>
#include <string>
#include <cmath>
#include <array>
#include "config.hpp"
#include "common.hpp"
#include "vq.hpp"
#include "codebook.hpp"
#include "huffman.hpp"
#include "escape.hpp"
#include "offset_codec.hpp"
#include "multilevel.hpp"

struct EncodeStats {
    uint64_t compressedByLevel[vqconfig::NUM_LEVELS] = {};
    uint64_t escapedLeaf = 0;
    double sumSqErrorCompressed = 0.0; // acumulado sobre TODOS los niveles comprimidos
    uint64_t compressedComponents = 0;  // para el MSE global (denominador)
};

// Codifica recursivamente el nodo (x0,y0) de tamaño WINDOW_SIZES[level].
static void encodeNode(BitWriter& writer,
                        std::array<LevelData, vqconfig::NUM_LEVELS>& levels,
                        const std::vector<double>& thresholds,
                        const Image& img,
                        uint32_t x0, uint32_t y0, int level,
                        int32_t& lastOffset,
                        EncodeStats& stats) {
    uint32_t ws = vqconfig::WINDOW_SIZES[level];
    uint32_t bx = x0 / ws, by = y0 / ws;

    Vec block = extractBlockVector(img, bx, by, ws);
    int32_t offset = computeOffset(block);
    Vec shape = normalizeBlock(block, offset);

    int idx = nearestCentroid(shape, levels[level].cb.centroids);
    double err = blockMaxError(shape, levels[level].cb.centroids[idx]);
    double mse = blockMSE(shape, levels[level].cb.centroids[idx]); // solo para estadisticas

    bool isLeafLevel = (level == vqconfig::NUM_LEVELS - 1);

    if (!isLeafLevel) {
        if (err <= thresholds[level]) {
            writer.writeBits(NO_SUBDIVIDIR, SUBDIVIDE_FLAG_BITS);
            writeRice(writer, offset - lastOffset, vqconfig::OFFSET_RICE_K);
            lastOffset = offset;
            const HuffmanCode& code = levels[level].tree.codes[idx];
            writer.writeBits(code.bits, code.length);

            stats.compressedByLevel[level]++;
            stats.sumSqErrorCompressed += mse * shape.size();
            stats.compressedComponents += shape.size();
        } else {
            writer.writeBits(SUBDIVIDIR, SUBDIVIDE_FLAG_BITS);
            uint32_t half = ws / 2;
            encodeNode(writer, levels, thresholds, img, x0,        y0,        level+1, lastOffset, stats);
            encodeNode(writer, levels, thresholds, img, x0+half,   y0,        level+1, lastOffset, stats);
            encodeNode(writer, levels, thresholds, img, x0,        y0+half,   level+1, lastOffset, stats);
            encodeNode(writer, levels, thresholds, img, x0+half,   y0+half,   level+1, lastOffset, stats);
        }
    } else {
        // Nivel hoja: mismo esquema de escape que las Fases 1 y 2.
        if (err <= thresholds[level]) {
            writer.writeBits(FLAG_COMPRIMIDO, ESCAPE_FLAG_BITS);
            writeRice(writer, offset - lastOffset, vqconfig::OFFSET_RICE_K);
            lastOffset = offset;
            const HuffmanCode& code = levels[level].tree.codes[idx];
            writer.writeBits(code.bits, code.length);

            stats.compressedByLevel[level]++;
            stats.sumSqErrorCompressed += mse * shape.size();
            stats.compressedComponents += shape.size();
        } else {
            writer.writeBits(FLAG_ESCAPE, ESCAPE_FLAG_BITS);
            writeRawBlock(writer, block); // valores absolutos, sin offset
            stats.escapedLeaf++;
        }
    }
}

int main(int argc, char** argv) {
    int expectedArgs = 4 + vqconfig::NUM_LEVELS; // programa + codebook + entrada + salida + N umbrales
    if (argc != expectedArgs) {
        std::cerr << "Uso: " << argv[0] << " <codebook_base.vqcb> <entrada> <salida.vqz>";
        for (int i = 0; i < vqconfig::NUM_LEVELS; ++i)
            std::cerr << " <umbral_" << vqconfig::WINDOW_SIZES[i] << "x" << vqconfig::WINDOW_SIZES[i] << ">";
        std::cerr << "\n(" << vqconfig::NUM_LEVELS << " umbrales esperados, del nivel mas grande al mas pequeño)\n";
        return 1;
    }

    try {
        std::string cbBase = argv[1];
        std::string inPath = argv[2];
        std::string outPath = argv[3];
        std::vector<double> thresholds;
        for (int i = 0; i < vqconfig::NUM_LEVELS; ++i)
            thresholds.push_back(std::stod(argv[4 + i]));

        auto levels = loadAllLevels(cbBase);

        Image imgOrig = loadImageAuto(inPath);
        if (imgOrig.channels != vqconfig::CHANNELS) {
            std::cerr << "Error: la imagen tiene " << imgOrig.channels
                      << " canales pero config.hpp espera " << vqconfig::CHANNELS << ".\n";
            return 1;
        }

        uint32_t rootSize = vqconfig::WINDOW_SIZES[0];
        Image img = padToMultiple(imgOrig, rootSize);
        if (img.width != imgOrig.width || img.height != imgOrig.height) {
            std::cerr << "Aviso: " << imgOrig.width << "x" << imgOrig.height
                      << " no es multiplo de " << rootSize << "; se rellena a "
                      << img.width << "x" << img.height << " (borde replicado).\n";
        }

        BitWriter writer;
        int32_t lastOffset = 0;
        EncodeStats stats;

        uint32_t tilesX = img.width / rootSize;
        uint32_t tilesY = img.height / rootSize;
        for (uint32_t ty = 0; ty < tilesY; ++ty)
            for (uint32_t tx = 0; tx < tilesX; ++tx)
                encodeNode(writer, levels, thresholds, img,
                           tx * rootSize, ty * rootSize, /*level=*/0,
                           lastOffset, stats);
        writer.flush();

        std::ofstream f(outPath, std::ios::binary);
        if (!f) throw std::runtime_error("No se pudo crear el fichero de salida: " + outPath);
        f.write("VQE3", 4);
        writeU32(f, imgOrig.width);
        writeU32(f, imgOrig.height);
        writeU32(f, vqconfig::CHANNELS);
        const auto& bytes = writer.data();
        f.write(reinterpret_cast<const char*>(bytes.data()), (std::streamsize)bytes.size());

        // --- Estadisticas ---
        size_t originalBytes = (size_t)imgOrig.width * imgOrig.height * vqconfig::CHANNELS;
        size_t compressedBytes = 16 + bytes.size();
        double ratio = (double)originalBytes / (double)compressedBytes;
        double mseGlobal = stats.compressedComponents > 0
            ? stats.sumSqErrorCompressed / (double)stats.compressedComponents
            : 0.0;
        double psnr = mseGlobal > 0 ? 10.0 * std::log10(255.0 * 255.0 / mseGlobal) : 99.99;

        uint64_t totalCompressed = stats.escapedLeaf;
        for (int i = 0; i < vqconfig::NUM_LEVELS; ++i) totalCompressed += stats.compressedByLevel[i];

        std::cout << "Comprimido '" << inPath << "' -> '" << outPath << "'\n";
        for (int i = 0; i < vqconfig::NUM_LEVELS; ++i)
            std::cout << "  comprimidos en " << vqconfig::WINDOW_SIZES[i] << "x" << vqconfig::WINDOW_SIZES[i]
                      << ": " << stats.compressedByLevel[i] << "\n";
        std::cout << "  en escape (hoja " << vqconfig::WINDOW_SIZES[vqconfig::NUM_LEVELS-1] << "x"
                  << vqconfig::WINDOW_SIZES[vqconfig::NUM_LEVELS-1] << "): " << stats.escapedLeaf << "\n"
                  << "  tamano original:     " << originalBytes << " bytes\n"
                  << "  tamano comprimido:   " << compressedBytes << " bytes\n"
                  << "  ratio de compresion: " << ratio << ":1\n"
                  << "  MSE (bloques comprimidos): " << mseGlobal << "\n"
                  << "  PSNR (bloques comprimidos): " << psnr << " dB\n";

    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        return 1;
    }
    return 0;
}
