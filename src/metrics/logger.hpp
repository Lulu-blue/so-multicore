#ifndef LOGGER_HPP
#define LOGGER_HPP

#include "../kernel/kernel.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

enum class TipoEvento {
    DESPACHO,
    PREEMPCAO,
    FINALIZADO,
    ABORTADO,
    FALTA_PAGINA
};

struct RegistroEvento {
    TipoEvento        tipo       = TipoEvento::DESPACHO;
    int64_t           tempo      = 0;
    int               nucleo     = -1;
    int               pid        = 0;
    uint32_t          quantum    = 0;
    uint32_t          instrucoes = 0; // instruções executadas no trecho encerrado
    EventoFaltaPagina faltaPagina{};
    std::string       motivo;
};

struct MetricasNucleo {
    int                id              = 0;
    EstatisticasNucleo estatisticas{};
    double             eficienciaUtil  = 0.0; // em %
    double             utilizacaoAtiva = 0.0; // em %
};

// Utilização = tempo não ocioso (execução + troca de contexto).
// Eficiência = só o tempo executando instruções.
struct ResumoMetricas {
    ConfigKernel        config;
    std::size_t         totalProcessos       = 0;
    std::size_t         processosFinalizados = 0;
    std::size_t         processosAbortados   = 0;
    int64_t             tempoTotal           = 0;
    double              esperaMedia          = 0.0;
    double              retornoMedio         = 0.0;
    double              utilizacaoMediaCPU   = 0.0;
    double              eficienciaMediaCPU   = 0.0;
    double              throughput           = 0.0;
    EstatisticasMemoria memoria{};
    double              taxaFaltas           = 0.0;
    uint64_t            totalDespachos       = 0;
    uint64_t            totalTrocasContexto  = 0;
    std::vector<MetricasNucleo> nucleos;
};

struct OpcoesLog {
    std::string diretorio    = "logs";
    bool        anexarResumo = true;
};

struct CaminhosLog {
    std::string csvProcessos; // <dir>/<sched>_<mode>_<cores>c_<mem>.csv
    std::string csvResumo;    // <dir>/resumo.csv
    std::string logEventos;   // <dir>/<sched>_<mode>_<cores>c_<mem>_eventos.log
};

class Logger : public ObservadorKernel {
public:
    void aoDespachar(int64_t tempo, int nucleoId, int pid, uint32_t quantum) override;
    void aoPreemptar(int64_t tempo, int nucleoId, int pid, uint32_t instrucoesNoTrecho) override;
    void aoFinalizar(int64_t tempo, int nucleoId, int pid, uint32_t instrucoesNoTrecho) override;
    void aoAbortar(int64_t tempo, int nucleoId, int pid, uint32_t instrucoesNoTrecho,
                   const std::string& motivo) override;
    void aoFaltaPagina(int64_t tempo, int nucleoId, const EventoFaltaPagina& evento) override;

    const std::vector<RegistroEvento>& eventos() const { return eventos_; }

    static std::string prefixoExecucao(const ConfigKernel& config);
    static std::string formatarEvento(const RegistroEvento& evento);
    static ResumoMetricas calcularMetricas(const Kernel& kernel);

    CaminhosLog gravarLogs(const Kernel& kernel, const OpcoesLog& opcoes = OpcoesLog{}) const;

private:
    std::vector<RegistroEvento> eventos_;
};

#endif
