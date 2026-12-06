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

    try {
        cpu_.step();
    } catch (...) {
        contarCiclosUltimoPasso(); // a busca aconteceu, mesmo que a instrução tenha falhado
        throw;
    }

    ++instrucoesNoQuantum_;
    ++stats_.instrucoes;
    ++atual_->instrucoesExecutadas;
    return contarCiclosUltimoPasso();
}

uint32_t Core::contarCiclosUltimoPasso() {
    const uint32_t ciclos = ciclosUltimoPasso();
    stats_.ciclosOcupado += ciclos;
    atual_->ciclosExecutando += ciclos;
    return ciclos;
}

bool Core::quantumEsgotado() const {
    return quantum_ > 0 && instrucoesNoQuantum_ >= quantum_;
}

PCB* Core::retirarProcesso(int64_t agora) {
    if (!atual_) return nullptr;
    if (cpu_.isHalted()) return desocupar(EstadoProcesso::FINALIZADO, agora);

    ++atual_->trocasContexto;
    return desocupar(EstadoProcesso::PRONTO, agora);
}

PCB* Core::abortarProcesso(int64_t agora) {
    return atual_ ? desocupar(EstadoProcesso::ABORTADO, agora) : nullptr;
}

PCB* Core::desocupar(EstadoProcesso novoEstado, int64_t agora) {
    PCB* processo = atual_;
    processo->contexto = cpu_.getRegisterBank().getContext();
    processo->halted = cpu_.isHalted();
    processo->estado = novoEstado;

    if (processo->terminou()) {
        processo->fim = agora;
        mmu_.liberarProcesso(*processo);
    }

    cpu_.getControlUnit().usarMemoriaVirtual(nullptr, nullptr);
    atual_ = nullptr;
    return processo;
}

void Core::registrarOcioso(uint32_t ciclos) {
    stats_.ciclosOcioso += ciclos;
}
