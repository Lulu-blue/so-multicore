#ifndef DEFINES_HPP
#define DEFINES_HPP

#include <cstdint>

// Processos 
enum Opcodes {
    OP_LOAD  = 0x1, // Traz dado da Memória -> Registrador
    OP_ADD   = 0x2, // Soma
    OP_STORE = 0x3, // Salva Registrador -> Memória
    OP_SUB   = 0x4, // Subtração
    OP_AND   = 0x5, // Lógica AND
    OP_OR    = 0x6, // Lógica OR
    OP_BEQ   = 0x7, // Branch if Equal
    OP_JUMP  = 0x8, // Salto incondicional
    OP_HALT  = 0xF  // Fim do job
};

const uint32_t TAM_RAM          = 65536;
const uint16_t OS_RESERVED_MEM  = 512; // Primeiros 512 endereços são do SO

// Memória paginada: endereço lógico de 12 bits (limite do campo do JUMP)
//   [ 11 ...... 4 | 3 ... 0 ]
//      página        deslocamento   -> 256 páginas de 16 palavras
constexpr uint16_t BITS_ENDERECO_LOGICO = 12;
constexpr uint16_t BITS_DESLOCAMENTO    = 4;
constexpr uint16_t BITS_PAGINA          = BITS_ENDERECO_LOGICO - BITS_DESLOCAMENTO;

constexpr uint32_t TAM_ESPACO_LOGICO = 1u << BITS_ENDERECO_LOGICO;
constexpr uint32_t TAM_PAGINA        = 1u << BITS_DESLOCAMENTO;
constexpr uint32_t NUM_PAGINAS       = 1u << BITS_PAGINA;

// Frames ficam na RAM física logo após a área do SO
constexpr uint32_t MAX_FRAMES = (TAM_RAM - OS_RESERVED_MEM) / TAM_PAGINA;

constexpr uint32_t CICLOS_ACESSO_RAM   = 1;
constexpr uint32_t CICLOS_ACESSO_DISCO = 50;
constexpr uint32_t CICLOS_TROCA_CONTEXTO = 5;

constexpr uint16_t paginaDe(uint16_t endereco) {
    return static_cast<uint16_t>((endereco >> BITS_DESLOCAMENTO) & (NUM_PAGINAS - 1));
}

constexpr uint16_t deslocamentoDe(uint16_t endereco) {
    return static_cast<uint16_t>(endereco & (TAM_PAGINA - 1));
}

#endif // DEFINES_HPP
