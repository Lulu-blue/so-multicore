#include "mmu.hpp"
#include "../memory.hpp"

#include <cstdio>
#include <stdexcept>
#include <utility>

MMU::MMU(uint32_t numFrames, std::unique_ptr<PoliticaSubstituicao> politica)
    : frames_(numFrames), politica_(std::move(politica)) {
    if (numFrames == 0 || numFrames > MAX_FRAMES) {
        throw std::invalid_argument("MMU: numero de frames deve estar entre 1 e " +
                                    std::to_string(MAX_FRAMES));
    }
    if (!politica_) {
        throw std::invalid_argument("MMU: politica de substituicao nao informada");
    }
}

uint16_t MMU::ler(PCB& processo, uint16_t endLogico, uint32_t& ciclos) {
    return RAM[traduzir(processo, endLogico, ciclos)];
}

void MMU::escrever(PCB& processo, uint16_t endLogico, uint16_t valor, uint32_t& ciclos) {
    const uint16_t fisico = traduzir(processo, endLogico, ciclos);
    RAM[fisico] = valor;
    processo.tabelaPaginas[paginaDe(endLogico)].modificada = true;
}

uint16_t MMU::traduzir(PCB& processo, uint16_t endLogico, uint32_t& ciclos) {
    if (endLogico >= TAM_ESPACO_LOGICO) {
        char msg[80];
        std::snprintf(msg, sizeof(msg), "MMU: endereco logico 0x%X fora do espaco do processo %d",
                      endLogico, processo.pid);
        throw std::out_of_range(msg);
    }

    ++relogio_;
    ++stats_.acessos;

    const uint16_t pagina = paginaDe(endLogico);
    EntradaPagina& entrada = processo.tabelaPaginas[pagina];
    if (!entrada.presente) {
        carregarPagina(processo, pagina, ciclos);
    }
    entrada.ultimoAcesso = relogio_;
    ciclos += CICLOS_ACESSO_RAM;

    return enderecoFisico(entrada.frame, deslocamentoDe(endLogico));
}

void MMU::carregarPagina(PCB& processo, uint16_t pagina, uint32_t& ciclos) {
    ++stats_.faltasPagina;
    ++processo.faltasPagina;
    ciclos += CICLOS_ACESSO_DISCO;

    std::size_t indice = frames_.size();
    for (std::size_t i = 0; i < frames_.size(); ++i) {
        if (frames_[i].livre()) {
            indice = i;
            break;
        }
    }

    bool teveVitima = false;
    int pidVitima = 0;
    uint16_t paginaVitima = 0;
    bool gravouDisco = false;

    if (indice == frames_.size()) {
        indice = politica_->escolherVitima(frames_);
        teveVitima   = true;
        pidVitima    = frames_[indice].dono->pid;
        paginaVitima = frames_[indice].pagina;
        ++stats_.substituicoes;
        if (descarregarFrame(indice)) {
            gravouDisco = true;
            ++stats_.gravacoesDisco;
            ciclos += CICLOS_ACESSO_DISCO;
        }
    }

    const uint32_t base = pagina * TAM_PAGINA;
    for (uint16_t d = 0; d < TAM_PAGINA; ++d) {
        RAM[enderecoFisico(indice, d)] = processo.imagemDisco[base + d];
    }

    frames_[indice] = Frame{&processo, pagina};

    EntradaPagina& entrada = processo.tabelaPaginas[pagina];
    entrada.presente   = true;
    entrada.modificada = false;
    entrada.frame      = static_cast<uint16_t>(indice);
    entrada.tempoCarga = relogio_;

    if (callbackFalta_) {
        EventoFaltaPagina evento;
        evento.pid          = processo.pid;
        evento.pagina       = pagina;
        evento.frame        = static_cast<uint16_t>(indice);
        evento.teveVitima   = teveVitima;
        evento.pidVitima    = pidVitima;
        evento.paginaVitima = paginaVitima;
        evento.gravouDisco  = gravouDisco;
        evento.politica     = politica_->nome();
        callbackFalta_(evento);
    }
}

void MMU::setCallbackFaltaPagina(CallbackFaltaPagina callback) {
    callbackFalta_ = std::move(callback);
}

bool MMU::descarregarFrame(std::size_t indice) {
    Frame& frame = frames_[indice];
    EntradaPagina& entrada = frame.dono->tabelaPaginas[frame.pagina];

    const bool gravar = entrada.modificada;
    if (gravar) {
        const uint32_t base = frame.pagina * TAM_PAGINA;
        for (uint16_t d = 0; d < TAM_PAGINA; ++d) {
            frame.dono->imagemDisco[base + d] = RAM[enderecoFisico(indice, d)];
        }
    }

    entrada.presente   = false;
    entrada.modificada = false;
    frame = Frame{};
    return gravar;
}

void MMU::liberarProcesso(PCB& processo) {
    for (std::size_t i = 0; i < frames_.size(); ++i) {
        if (frames_[i].dono == &processo) descarregarFrame(i);
    }
}

uint32_t MMU::framesLivres() const {
    uint32_t livres = 0;
    for (const Frame& f : frames_) {
        if (f.livre()) ++livres;
    }
    return livres;
}

uint16_t MMU::enderecoFisico(std::size_t frame, uint16_t deslocamento) const {
    return static_cast<uint16_t>(OS_RESERVED_MEM + frame * TAM_PAGINA + deslocamento);
}
