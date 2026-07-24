// common.hpp
// Estructuras y utilidades compartidas por trainer, encoder y decoder.
//
// Formato de imagen propio "VQIM" (RAW con cabecera mínima), pensado para
// admitir cualquier número de canales (1 = infrarrojo/gris, 3 = RGB, N = multiespectral):
//
//   offset 0:  magic "VQIM"          (4 bytes)
//   offset 4:  width   (uint32 LE)
//   offset 8:  height  (uint32 LE)
//   offset 12: channels(uint32 LE)
//   offset 16: datos, uint8 por muestra, orden: fila por fila,
//              y dentro de cada píxel los canales intercalados
//              (ej. RGB: R,G,B,R,G,B,...)
//
// También se incluyen lectores/escritores PGM (P5, 1 canal) y PPM (P6, 3 canales)
// solo para poder visualizar imágenes de prueba con un visor estándar.

#pragma once
#include <cstdint>
#include <vector>
#include <fstream>
#include <stdexcept>
#include <string>
#include <sstream>

struct Image {
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t channels = 0;
    std::vector<uint8_t> data; // (y*width+x)*channels + c

    uint8_t& at(uint32_t x, uint32_t y, uint32_t c) {
        return data[(size_t)(y * width + x) * channels + c];
    }
    uint8_t at(uint32_t x, uint32_t y, uint32_t c) const {
        return data[(size_t)(y * width + x) * channels + c];
    }
    void allocate(uint32_t w, uint32_t h, uint32_t c) {
        width = w; height = h; channels = c;
        data.assign((size_t)w * h * c, 0);
    }
};

inline void writeU32(std::ofstream& f, uint32_t v) {
    f.write(reinterpret_cast<const char*>(&v), sizeof(v));
}
inline uint32_t readU32(std::ifstream& f) {
    uint32_t v = 0;
    f.read(reinterpret_cast<char*>(&v), sizeof(v));
    return v;
}

// ---------- Formato propio VQIM ----------

inline void saveImageVQIM(const std::string& path, const Image& img) {
    std::ofstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("No se pudo crear el fichero de imagen: " + path);
    f.write("VQIM", 4);
    writeU32(f, img.width);
    writeU32(f, img.height);
    writeU32(f, img.channels);
    f.write(reinterpret_cast<const char*>(img.data.data()), (std::streamsize)img.data.size());
    if (!f) throw std::runtime_error("Error al escribir la imagen: " + path);
}

inline Image loadImageVQIM(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("No se pudo abrir el fichero de imagen: " + path);
    char magic[4];
    f.read(magic, 4);
    if (std::string(magic, 4) != "VQIM")
        throw std::runtime_error("Formato de imagen invalido (se esperaba VQIM): " + path);
    Image img;
    img.width = readU32(f);
    img.height = readU32(f);
    img.channels = readU32(f);
    size_t n = (size_t)img.width * img.height * img.channels;
    img.data.resize(n);
    f.read(reinterpret_cast<char*>(img.data.data()), (std::streamsize)n);
    if (!f) throw std::runtime_error("Fichero de imagen truncado: " + path);
    return img;
}

// ---------- PGM (P5, 1 canal) / PPM (P6, 3 canales) para inspección visual ----------

inline void skipPNMComments(std::ifstream& f) {
    while (true) {
        int c = f.peek();
        if (c == '#') { std::string line; std::getline(f, line); continue; }
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') { f.get(); continue; }
        break;
    }
}

inline Image loadPNM(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("No se pudo abrir: " + path);
    std::string magic;
    f >> magic;
    uint32_t channels;
    if (magic == "P5") channels = 1;
    else if (magic == "P6") channels = 3;
    else throw std::runtime_error("PNM no soportado (solo P5/P6): " + path);

    skipPNMComments(f);
    uint32_t w; f >> w;
    skipPNMComments(f);
    uint32_t h; f >> h;
    skipPNMComments(f);
    int maxval; f >> maxval;
    f.get(); // un único whitespace tras maxval

    Image img; img.allocate(w, h, channels);
    f.read(reinterpret_cast<char*>(img.data.data()), (std::streamsize)img.data.size());
    if (!f) throw std::runtime_error("Fichero PNM truncado: " + path);
    return img;
}

inline void savePNM(const std::string& path, const Image& img) {
    if (img.channels != 1 && img.channels != 3)
        throw std::runtime_error("savePNM solo admite 1 o 3 canales (usa VQIM para N canales)");
    std::ofstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("No se pudo crear: " + path);
    f << (img.channels == 1 ? "P5" : "P6") << "\n"
      << img.width << " " << img.height << "\n255\n";
    f.write(reinterpret_cast<const char*>(img.data.data()), (std::streamsize)img.data.size());
}

// Carga genérica: por extensión decide VQIM o PNM
inline Image loadImageAuto(const std::string& path) {
    if (path.size() >= 4 && (path.substr(path.size()-4) == ".pgm" || path.substr(path.size()-4) == ".ppm"))
        return loadPNM(path);
    return loadImageVQIM(path);
}

// ---------- FASE 3: padding a múltiplo de un tamaño dado ----------
//
// El quadtree necesita que la imagen sea múltiplo del tamaño de ventana
// MAS GRANDE (el nivel raíz) para poder recorrerla en tiles completos.
// Se rellena replicando el último píxel válido de cada fila/columna (borde
// extendido), que es la opción que menos distorsiona el contenido real
// cerca del borde. El decoder recorta de vuelta a las dimensiones
// originales (guardadas en la cabecera del .vqz), así que este relleno
// nunca llega a verse en la imagen final.
inline Image padToMultiple(const Image& img, uint32_t multiple) {
    uint32_t newW = ((img.width + multiple - 1) / multiple) * multiple;
    uint32_t newH = ((img.height + multiple - 1) / multiple) * multiple;
    if (newW == img.width && newH == img.height) return img;

    Image out;
    out.allocate(newW, newH, img.channels);
    for (uint32_t y = 0; y < newH; ++y) {
        uint32_t sy = (y < img.height) ? y : img.height - 1;
        for (uint32_t x = 0; x < newW; ++x) {
            uint32_t sx = (x < img.width) ? x : img.width - 1;
            for (uint32_t c = 0; c < img.channels; ++c)
                out.at(x, y, c) = img.at(sx, sy, c);
        }
    }
    return out;
}
