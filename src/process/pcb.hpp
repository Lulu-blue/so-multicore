#ifndef PCB_HPP
#define PCB_HPP

#include "../defines.hpp"
#include "../cpu/registers/register_bank.hpp"
#include "../../loader/clock_types.hpp"

#include <cstdint>
#include <string>
#include <vector>

// Bloco de Controle de Processo: tudo que o kernel precisa para escalonar,
// suspender/retomar e medir um processo do lote.

enum class EstadoProcesso { NOVO, PRONTO, EXECUTANDO, FINALIZADO, ABORTADO };

const char* estadoParaString(EstadoProcesso estado);

struct EntradaPagina {
    bool     presente     = false;
    bool     modificada   = false; // houve STORE: precisa voltar para o disco ao ser expulsa
    uint16_t frame        = 0;
    uint64_t tempoCarga   = 0;     // FIFO
    uint64_t ultimoAcesso = 0;     // LRU
};

constexpr int64_t TEMPO_INDEFINIDO = -1;

struct PCB {
    int            pid = 0;
    std::string    nome;
    EstadoProcesso estado = EstadoProcesso::NOVO;

    int      prioridade    = PRIORIDADE_PADRAO; // menor valor = maior prioridade
    uint32_t burstEstimado = 0;

    // PC é lógico: 0 = primeira instrução do job
    CPUContext contexto{};
    bool       halted = false;

    // Espaço lógico inteiro do processo em disco; as páginas são copiadas
    // daqui para a RAM sob demanda
    std::vector<uint16_t>      imagemDisco;
    std::vector<EntradaPagina> tabelaPaginas;

    int64_t chegada = 0; // lote fechado: todos chegam em t = 0
    int64_t inicio  = TEMPO_INDEFINIDO;
    int64_t fim     = TEMPO_INDEFINIDO;

    uint64_t ciclosExecutando     = 0;
    uint64_t ciclosEsperando      = 0;
    uint64_t instrucoesExecutadas = 0;
    uint32_t despachos            = 0;
    uint32_t trocasContexto       = 0;
    uint32_t faltasPagina         = 0;
    int      ultimoNucleo         = -1;

    int64_t tempoRetorno() const;
    int64_t tempoEspera() const;
    bool    terminou() const;
};

// Retorna false (com a mensagem em `erro`) se o job não tiver instruções ou
// não couber no espaço lógico de TAM_ESPACO_LOGICO palavras.
bool criarPCB(const JobData& job, int pid, PCB& saida, std::string& erro);

#endif
