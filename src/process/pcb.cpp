#include "pcb.hpp"

#include <algorithm>
#include <cstdio>
#include <utility>

const char* estadoParaString(EstadoProcesso estado) {
    switch (estado) {
        case EstadoProcesso::NOVO:       return "NOVO";
        case EstadoProcesso::PRONTO:     return "PRONTO";
        case EstadoProcesso::EXECUTANDO: return "EXECUTANDO";
        case EstadoProcesso::FINALIZADO: return "FINALIZADO";
        case EstadoProcesso::ABORTADO:   return "ABORTADO";
    }
    return "?";
}

bool PCB::terminou() const {
    return estado == EstadoProcesso::FINALIZADO || estado == EstadoProcesso::ABORTADO;
}

int64_t PCB::tempoRetorno() const {
    return fim == TEMPO_INDEFINIDO ? TEMPO_INDEFINIDO : fim - chegada;
}

int64_t PCB::tempoEspera() const {
    const int64_t retorno = tempoRetorno();
    return retorno == TEMPO_INDEFINIDO ? TEMPO_INDEFINIDO
                                       : retorno - static_cast<int64_t>(ciclosExecutando);
}

bool criarPCB(const JobData& job, int pid, PCB& saida, std::string& erro) {
    if (job.instrucoes.empty()) {
        erro = "job sem instrucoes";
        return false;
    }
    if (job.instrucoes.size() > TAM_ESPACO_LOGICO) {
        erro = "codigo maior que o espaco logico";
        return false;
    }

    PCB pcb;
    pcb.pid           = pid;
    pcb.nome          = job.nomeArquivo;
    pcb.prioridade    = job.prioridade;
    pcb.burstEstimado = job.burstEstimado;

    // Mesmo layout do baseline (código a partir de 0, .data nos endereços
    // relativos), só que sem somar OS_RESERVED_MEM
    pcb.imagemDisco.assign(TAM_ESPACO_LOGICO, 0);
    std::copy(job.instrucoes.begin(), job.instrucoes.end(), pcb.imagemDisco.begin());

    for (const auto& [endereco, valor] : job.variaveis) {
        if (endereco >= TAM_ESPACO_LOGICO) {
            char msg[64];
            std::snprintf(msg, sizeof(msg), "variavel em 0x%X fora do espaco logico", endereco);
            erro = msg;
            return false;
        }
        pcb.imagemDisco[endereco] = valor;
    }

    pcb.tabelaPaginas.assign(NUM_PAGINAS, EntradaPagina{});

    saida = std::move(pcb);
    return true;
}
