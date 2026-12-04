#ifndef KERNEL_HPP
#define KERNEL_HPP

#include "../core/core.hpp"
#include "../memory/mmu.hpp"
#include "../process/pcb.hpp"
#include "../sched/escalonador.hpp"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <vector>

constexpr uint32_t FRAMES_PADRAO             = 32;
constexpr uint32_t QUANTUM_PADRAO_PREEMPTIVO = 5;
constexpr uint64_t LIMITE_INSTRUCOES_PADRAO  = 1000000;

struct ConfigKernel {
    uint32_t    numNucleos             = 1;
    std::string politicaEscalonamento  = "fcfs";
    bool        preemptivo             = false;
    uint32_t    quantum                = 0;
    uint32_t    numFrames              = FRAMES_PADRAO;
    std::string politicaMemoria        = "lru";
    uint64_t    limiteInstrucoesPorJob = LIMITE_INSTRUCOES_PADRAO;
};

struct ErroProcesso {
    int         pid;
    std::string nome;
    std::string motivo;
};

// Interface opcional para registrar eventos cronológicos sem acoplar o kernel a I/O.
class ObservadorKernel {
public:
    virtual ~ObservadorKernel() = default;
    virtual void aoDespachar(int64_t tempo, int nucleoId, int pid, uint32_t quantum) = 0;
    virtual void aoPreemptar(int64_t tempo, int nucleoId, int pid, uint32_t instrucoesNoTrecho) = 0;
    virtual void aoFinalizar(int64_t tempo, int nucleoId, int pid, uint32_t instrucoesNoTrecho) = 0;
    virtual void aoAbortar(int64_t tempo, int nucleoId, int pid, uint32_t instrucoesNoTrecho,
                           const std::string& motivo) = 0;
    virtual void aoFaltaPagina(int64_t tempo, int nucleoId, const EventoFaltaPagina& evento) = 0;
};

// Coordena os n núcleos, a fila única do escalonador e a MMU compartilhada sob
// um relógio global único em laço lockstep determinístico (sem threads).
class Kernel {
public:
    explicit Kernel(const ConfigKernel& config, ObservadorKernel* observador = nullptr);

    void setObservador(ObservadorKernel* observador);

    // Carrega os jobs em t = 0 antes do início (RF-02). Arquivos inválidos são
    // ignorados e reportados em `erros`, mantendo o restante do lote.
    std::size_t carregarLote(const std::vector<std::string>& caminhos,
                             std::vector<std::string>* erros = nullptr);

    // Admite um job já carregado em memória. Recusa após executar().
    bool adicionarJob(const JobData& job, std::string& erro);

    // Executa o lote até todos os processos atingirem FINALIZADO ou ABORTADO.
    void executar();

    int64_t tempoTotal() const { return relogio_; }
    const ConfigKernel& config() const { return config_; }
    const std::deque<PCB>& processos() const { return processos_; }
    const std::deque<Core>& nucleos() const { return nucleos_; }
    const MMU& mmu() const { return *mmu_; }
    const std::vector<ErroProcesso>& errosExecucao() const { return errosExecucao_; }

private:
    bool loteConcluido() const;
    void registrarAborto(Core& core, const std::string& motivo);

    ConfigKernel                 config_;
    std::unique_ptr<MMU>         mmu_;
    std::unique_ptr<Escalonador> escalonador_;

    // std::deque garante endereços estáveis para os ponteiros PCB* na MMU e
    // evita movimentação de Core (que guarda referência para a MMU).
    std::deque<PCB>           processos_;
    std::deque<Core>          nucleos_;
    std::vector<int64_t>      ocupadoAte_;
    std::vector<ErroProcesso> errosExecucao_;

    int               proximoPid_       = 1;
    int64_t           relogio_          = 0;
    bool              iniciado_         = false;
    ObservadorKernel* observador_       = nullptr;
    int               nucleoEmExecucao_ = -1;
};

#endif

