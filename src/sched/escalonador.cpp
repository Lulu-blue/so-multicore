#include "escalonador.hpp"

#include <stdexcept>

void Escalonador::adicionar(PCB& processo) {
    if (processo.terminou()) {
        throw std::logic_error("processo " + std::to_string(processo.pid) +
                               " ja terminou e nao pode voltar a fila");
    }
    processo.estado = EstadoProcesso::PRONTO;
    fila_.push_back({&processo, contadorEntradas_++});
}

// Busca linear: o lote tem poucos processos e assim a ordem fica explícita
PCB* Escalonador::proximo() {
    if (fila_.empty()) return nullptr;

    std::size_t escolhido = 0;
    Chave menor = chave(*fila_[0].processo, fila_[0].ordemEntrada);
    for (std::size_t i = 1; i < fila_.size(); ++i) {
        const Chave atual = chave(*fila_[i].processo, fila_[i].ordemEntrada);
        if (atual < menor) {
            menor = atual;
            escolhido = i;
        }
    }

    PCB* processo = fila_[escolhido].processo;
    fila_.erase(fila_.begin() + static_cast<std::ptrdiff_t>(escolhido));
    return processo;
}

std::unique_ptr<Escalonador> criarEscalonador(const std::string& nome) {
    if (nome == "fcfs") return std::make_unique<EscalonadorFCFS>();
    if (nome == "sjn")  return std::make_unique<EscalonadorSJN>();
    if (nome == "rr")   return std::make_unique<EscalonadorRR>();
    if (nome == "prio") return std::make_unique<EscalonadorPrioridade>();
    return nullptr;
}
