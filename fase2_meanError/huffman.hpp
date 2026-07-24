// huffman.hpp
// Construcción determinista de un árbol de Huffman a partir de un vector de
// frecuencias (una por símbolo/centroide del codebook), más BitWriter/BitReader
// para empaquetar y desempaquetar el flujo de bits resultante.
//
// IMPORTANTE: el codebook solo almacena las frecuencias, no los códigos en si.
// Tanto el encoder como el decoder reconstruyen el mismo árbol a partir de esas
// frecuencias con exactamente el mismo algoritmo y el mismo criterio de
// desempate, por lo que el árbol resultante es idéntico en ambos lados.

#pragma once
#include <cstdint>
#include <vector>
#include <queue>
#include <stdexcept>

struct HuffmanNode {
    uint64_t freq = 0;
    int symbol = -1; // -1 = nodo interno
    int left = -1;
    int right = -1;
};

struct HuffmanCode {
    uint32_t bits = 0;
    uint8_t length = 0;
};

struct HuffmanTree {
    std::vector<HuffmanNode> nodes;
    int root = -1;
    std::vector<HuffmanCode> codes; // indexado por símbolo (índice de centroide)

    static HuffmanTree build(const std::vector<uint64_t>& freqs) {
        HuffmanTree tree;
        const size_t K = freqs.size();
        if (K == 0) throw std::runtime_error("HuffmanTree::build: no hay simbolos");
        tree.codes.resize(K);

        struct QItem { uint64_t freq; uint64_t order; int node; };
        struct Cmp {
            bool operator()(const QItem& a, const QItem& b) const {
                if (a.freq != b.freq) return a.freq > b.freq; // min-heap por frecuencia
                return a.order > b.order;                     // desempate determinista
            }
        };
        std::priority_queue<QItem, std::vector<QItem>, Cmp> pq;

        uint64_t orderCounter = 0;
        tree.nodes.reserve(2 * K);
        for (size_t i = 0; i < K; ++i) {
            HuffmanNode n;
            n.freq = freqs[i] == 0 ? 1 : freqs[i]; // evita simbolos con probabilidad 0
            n.symbol = (int)i;
            tree.nodes.push_back(n);
            pq.push({n.freq, orderCounter++, (int)tree.nodes.size() - 1});
        }

        if (K == 1) {
            tree.root = 0;
            tree.codes[0] = {0, 1}; // un unico simbolo: 1 bit fijo
            return tree;
        }

        while (pq.size() > 1) {
            QItem a = pq.top(); pq.pop();
            QItem b = pq.top(); pq.pop();
            HuffmanNode parent;
            parent.freq = a.freq + b.freq;
            parent.symbol = -1;
            parent.left = a.node;
            parent.right = b.node;
            tree.nodes.push_back(parent);
            int idx = (int)tree.nodes.size() - 1;
            pq.push({parent.freq, orderCounter++, idx});
        }
        tree.root = pq.top().node;

        // Recorrido iterativo para asignar codigos (bits, longitud) a cada simbolo
        std::vector<std::pair<int, HuffmanCode>> stack;
        stack.push_back({tree.root, {0, 0}});
        while (!stack.empty()) {
            auto [nodeIdx, code] = stack.back();
            stack.pop_back();
            const HuffmanNode& n = tree.nodes[nodeIdx];
            if (n.symbol >= 0) {
                tree.codes[n.symbol] = code;
            } else {
                stack.push_back({n.left,  {code.bits << 1,       (uint8_t)(code.length + 1)}});
                stack.push_back({n.right, {(code.bits << 1) | 1, (uint8_t)(code.length + 1)}});
            }
        }
        return tree;
    }
};

class BitWriter {
    std::vector<uint8_t> buffer;
    uint8_t current = 0;
    int bitsFilled = 0;
public:
    void writeBits(uint32_t bits, uint8_t length) {
        for (int i = length - 1; i >= 0; --i) {
            uint8_t bit = (bits >> i) & 1u;
            current = (uint8_t)((current << 1) | bit);
            bitsFilled++;
            if (bitsFilled == 8) {
                buffer.push_back(current);
                current = 0;
                bitsFilled = 0;
            }
        }
    }
    void flush() {
        if (bitsFilled > 0) {
            current = (uint8_t)(current << (8 - bitsFilled));
            buffer.push_back(current);
            current = 0;
            bitsFilled = 0;
        }
    }
    const std::vector<uint8_t>& data() const { return buffer; }
};

class BitReader {
    const std::vector<uint8_t>& buffer;
    size_t bytePos = 0;
    int bitPos = 0; // 0..7 desde el MSB
public:
    explicit BitReader(const std::vector<uint8_t>& buf) : buffer(buf) {}
    int readBit() {
        if (bytePos >= buffer.size())
            throw std::runtime_error("BitReader: fin de flujo inesperado (fichero corrupto o truncado)");
        uint8_t byte = buffer[bytePos];
        int bit = (byte >> (7 - bitPos)) & 1;
        bitPos++;
        if (bitPos == 8) { bitPos = 0; bytePos++; }
        return bit;
    }
    // Lee un campo de ancho fijo (ej. una muestra de pixel en crudo de
    // BITS_PER_SAMPLE bits), MSB primero. Simetrico con BitWriter::writeBits.
    uint32_t readBits(uint8_t length) {
        uint32_t v = 0;
        for (uint8_t i = 0; i < length; ++i) v = (v << 1) | (uint32_t)readBit();
        return v;
    }
};

// Decodifica un simbolo caminando el arbol bit a bit desde la raiz
inline int decodeSymbol(const HuffmanTree& tree, BitReader& reader) {
    int node = tree.root;
    if (tree.nodes[node].symbol >= 0) return tree.nodes[node].symbol; // caso K==1
    while (tree.nodes[node].symbol < 0) {
        int bit = reader.readBit();
        node = bit ? tree.nodes[node].right : tree.nodes[node].left;
    }
    return tree.nodes[node].symbol;
}
