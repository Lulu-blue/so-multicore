#ifndef CORE_HPP
#define CORE_HPP

#include "../cpu/cpu.hpp"
#include "../memory/mmu.hpp"
#include "../process/pcb.hpp"

#include <cstdint>

struct EstatisticasNucleo {
    uint64_t ciclosOcupado = 0; // executando instruções
    uint64_t ciclosOcioso  = 0; // sem processo
    uint64_t ciclosTroca   = 0; // carregando contexto
    uint64_t instrucoes    = 0;
    uint32_t despachos     = 0;
};

// Um núcleo de processamento: uma CPU própria que executa, um de cada vez,
// processos vindos da fila de prontos. Todos os núcleos usam a mesma MMU.
//
// O núcleo não conhece o relógio global: o kernel informa o instante em
// despachar/retirarProcesso e soma os ciclos que cada chamada devolve.
class Core {
public:
    Core(int id, MMU& mmu);

    int  id() const { return id_; }
    bool ocioso() const { return atual_ == nullptr; }
    PCB* processoAtual() const { return atual_; }
    const EstatisticasNucleo& estatisticas() const { return stats_; }

    // Troca de contexto: restaura registradores e PC do PCB na CPU.
    // quantum = nº de instruções antes da preempção (0 = sem limite).
    // Devolve o custo em ciclos (CICLOS_TROCA_CONTEXTO).
    uint32_t despachar(PCB& processo, uint32_t quantum, int64_t agora);

    // Executa uma instrução do processo atual e devolve os ciclos gastos.
    // Exceções da CPU (opcode inválido, endereço fora do espaço) sobem para
    // o kernel, que aborta o processo depois de ciclosUltimoPasso() ciclos.
    uint32_t executarInstrucao();
    uint32_t ciclosUltimoPasso() const { return cpu_.getControlUnit().ciclosUltimoPasso(); }

    bool     processoTerminou() const { return cpu_.isHalted(); }
    bool     quantumEsgotado() const;
    uint32_t instrucoesNoTrecho() const { return instrucoesNoQuantum_; }

    // Salva o contexto no PCB e libera o núcleo. Se o processo executou HALT
    // ele é finalizado (e seus frames devolvidos); senão volta a PRONTO.
    PCB* retirarProcesso(int64_t agora);

    PCB* abortarProcesso(int64_t agora);

    void registrarOcioso(uint32_t ciclos);

private:
    uint32_t contarCiclosUltimoPasso();
    PCB*     desocupar(EstadoProcesso novoEstado, int64_t agora);

    int  id_;
    MMU& mmu_;
    CPU  cpu_;
    PCB* atual_ = nullptr;
    uint32_t quantum_ = 0;
    uint32_t instrucoesNoQuantum_ = 0;
    EstatisticasNucleo stats_;
};

#endif
