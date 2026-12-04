#ifndef MMU_HPP
#define MMU_HPP

#include "substituicao.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

struct EstatisticasMemoria {
    uint64_t acessos        = 0;
    uint64_t faltasPagina   = 0;
    uint64_t substituicoes  = 0;
    uint64_t gravacoesDisco = 0; // páginas modificadas devolvidas ao disco
};

struct EventoFaltaPagina {
    int         pid          = 0;
    uint16_t    pagina       = 0;
    uint16_t    frame        = 0;
    bool        teveVitima   = false;
    int         pidVitima    = 0;
    uint16_t    paginaVitima = 0;
    bool        gravouDisco  = false;
    const char* politica     = "";
};

using CallbackFaltaPagina = std::function<void(const EventoFaltaPagina&)>;

// Traduz endereços lógicos (12 bits) de cada processo para a RAM física,
// carregando páginas sob demanda a partir de PCB::imagemDisco.
//
// A tabela de frames guarda ponteiros para os PCBs donos: o kernel precisa
// manter os PCBs em endereços estáveis enquanto a MMU existir.
class MMU {
public:
    MMU(uint32_t numFrames, std::unique_ptr<PoliticaSubstituicao> politica);

    // `ciclos` recebe o custo do acesso: 1 de RAM, +50 por falta de página
    // e +50 se a vítima precisou ser gravada no disco.
    // Lança std::out_of_range se o endereço passar de 12 bits.
    uint16_t ler(PCB& processo, uint16_t endLogico, uint32_t& ciclos);
    void     escrever(PCB& processo, uint16_t endLogico, uint16_t valor, uint32_t& ciclos);
    uint16_t traduzir(PCB& processo, uint16_t endLogico, uint32_t& ciclos);

    // Devolve os frames do processo, gravando na imagem as páginas modificadas
    // (sem custo: o processo já terminou; serve para inspecionar o resultado).
    void liberarProcesso(PCB& processo);

    // Callback opcional disparado em cada falta de página (MMU não faz I/O).
    void setCallbackFaltaPagina(CallbackFaltaPagina callback);

    uint32_t framesLivres() const;
    const EstatisticasMemoria& estatisticas() const { return stats_; }

private:
    void carregarPagina(PCB& processo, uint16_t pagina, uint32_t& ciclos);
    bool descarregarFrame(std::size_t indice); // true se gravou no disco
    uint16_t enderecoFisico(std::size_t frame, uint16_t deslocamento) const;

    std::vector<Frame> frames_;
    std::unique_ptr<PoliticaSubstituicao> politica_;
    CallbackFaltaPagina callbackFalta_;
    uint64_t relogio_ = 0; // nº do acesso; ordena carga e uso para FIFO/LRU
    EstatisticasMemoria stats_;
};

#endif
