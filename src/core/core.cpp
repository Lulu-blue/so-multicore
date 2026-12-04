#include "core.hpp"

#include <stdexcept>
#include <string>

Core::Core(int id, MMU& mmu) : id_(id), mmu_(mmu) {}

uint32_t Core::despachar(PCB& processo, uint32_t quantum, int64_t agora) {
    if (atual_) {
        throw std::logic_error("Core " + std::to_string(id_) + " ja esta ocupado");
    }
    if (processo.terminou() || processo.estado == EstadoProcesso::EXECUTANDO) {
        throw std::logic_error("processo " + std::to_string(processo.pid) +
                               " ja terminou ou esta em outro nucleo");
    }

    cpu_.getRegisterBank().setContext(processo.contexto);
    cpu_.getControlUnit().reset(); // halted é sempre false aqui
    cpu_.getControlUnit().usarMemoriaVirtual(&mmu_, &processo);

    atual_ = &processo;
    quantum_ = quantum;
    instrucoesNoQuantum_ = 0;

    processo.estado = EstadoProcesso::EXECUTANDO;
    processo.ultimoNucleo = id_;
    ++processo.despachos;
    if (processo.inicio == TEMPO_INDEFINIDO) processo.inicio = agora;

    ++stats_.despachos;
    stats_.ciclosTroca += CICLOS_TROCA_CONTEXTO;
    return CICLOS_TROCA_CONTEXTO;
}

uint32_t Core::executarInstrucao() {
    if (!atual_) {
        throw std::logic_error("Core " + std::to_string(id_) + " sem processo");
    }

    cpu_.step();
    const uint32_t ciclos = cpu_.getControlUnit().ciclosUltimoPasso();

    ++instrucoesNoQuantum_;
    ++stats_.instrucoes;
    stats_.ciclosOcupado += ciclos;
    ++atual_->instrucoesExecutadas;
    atual_->ciclosExecutando += ciclos;
    return ciclos;
}

bool Core::quantumEsgotado() const {
    return quantum_ > 0 && instrucoesNoQuantum_ >= quantum_;
}

PCB* Core::retirarProcesso(int64_t agora) {
    PCB* processo = atual_;
    if (!processo) return nullptr;

    processo->contexto = cpu_.getRegisterBank().getContext();
    processo->halted = cpu_.isHalted();

    if (processo->halted) {
        processo->estado = EstadoProcesso::FINALIZADO;
        processo->fim = agora;
        mmu_.liberarProcesso(*processo);
    } else {
        processo->estado = EstadoProcesso::PRONTO;
        ++processo->trocasContexto;
    }

    cpu_.getControlUnit().usarMemoriaVirtual(nullptr, nullptr);
    atual_ = nullptr;
    return processo;
}

PCB* Core::abortarProcesso(int64_t agora) {
    PCB* processo = atual_;
    if (!processo) return nullptr;

    processo->contexto = cpu_.getRegisterBank().getContext();
    processo->halted = false;
    processo->estado = EstadoProcesso::ABORTADO;
    processo->fim = agora;
    mmu_.liberarProcesso(*processo);

    cpu_.getControlUnit().usarMemoriaVirtual(nullptr, nullptr);
    atual_ = nullptr;
    return processo;
}

void Core::registrarOcioso(uint32_t ciclos) {
    stats_.ciclosOcioso += ciclos;
}
