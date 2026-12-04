#include "logger.hpp"

#include <filesystem>
#include <fstream>
#include <iomanip>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace fs = std::filesystem;

namespace {

std::string escaparCsv(const std::string& texto) {
    if (texto.find_first_of(",\"\n\r") == std::string::npos) return texto;

    std::string saida;
    saida.reserve(texto.size() + 2);
    saida.push_back('"');
    for (char c : texto) {
        if (c == '"') saida.push_back('"');
        saida.push_back(c);
    }
    saida.push_back('"');
    return saida;
}

const char* modoCurto(const ConfigKernel& config) {
    return config.preemptivo ? "p" : "np";
}

std::ofstream abrirSaida(const fs::path& caminho, std::ios::openmode modo) {
    std::ofstream arq(caminho, modo);
    if (!arq) {
        throw std::runtime_error("falha ao abrir '" + caminho.generic_string() + "'");
    }
    arq.imbue(std::locale::classic());
    return arq;
}

void verificarEscrita(const std::ofstream& arq, const fs::path& caminho) {
    if (!arq) {
        throw std::runtime_error("falha ao gravar '" + caminho.generic_string() + "'");
    }
}

std::string formatarEficienciaNucleos(const std::vector<MetricasNucleo>& nucleos) {
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << std::fixed << std::setprecision(2);
    for (std::size_t i = 0; i < nucleos.size(); ++i) {
        if (i > 0) oss << ';';
        oss << 'C' << nucleos[i].id << ':' << nucleos[i].eficienciaUtil << '%';
    }
    return oss.str();
}

std::string formatarContadoresNucleos(const std::vector<MetricasNucleo>& nucleos) {
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    for (std::size_t i = 0; i < nucleos.size(); ++i) {
        if (i > 0) oss << ';';
        const EstatisticasNucleo& s = nucleos[i].estatisticas;
        oss << 'C' << nucleos[i].id
            << ":ocup=" << s.ciclosOcupado
            << "|troca=" << s.ciclosTroca
            << "|ocio=" << s.ciclosOcioso
            << "|inst=" << s.instrucoes;
    }
    return oss.str();
}

void gravarCsvProcessos(const fs::path& caminho, const Kernel& kernel) {
    std::ofstream arq = abrirSaida(caminho, std::ios::out | std::ios::trunc);
    arq << "pid,nome,estado,chegada,inicio,fim,retorno,espera,"
           "ciclosExecutando,instrucoes,despachos,trocasContexto,faltasPagina\n";
    for (const PCB& p : kernel.processos()) {
        arq << p.pid << ','
            << escaparCsv(p.nome) << ','
            << estadoParaString(p.estado) << ','
            << p.chegada << ','
            << p.inicio << ','
            << p.fim << ','
            << p.tempoRetorno() << ','
            << p.tempoEspera() << ','
            << p.ciclosExecutando << ','
            << p.instrucoesExecutadas << ','
            << p.despachos << ','
            << p.trocasContexto << ','
            << p.faltasPagina << '\n';
    }
    verificarEscrita(arq, caminho);
}

void gravarCsvResumo(const fs::path& caminho, const ResumoMetricas& resumo, bool anexar) {
    bool escreverCabecalho = true;
    if (anexar) {
        std::error_code ecArq;
        const bool existe = fs::exists(caminho, ecArq);
        if (!ecArq && existe && fs::file_size(caminho, ecArq) > 0 && !ecArq) {
            escreverCabecalho = false;
        }
    }

    const std::ios::openmode modo =
        anexar ? (std::ios::out | std::ios::app) : (std::ios::out | std::ios::trunc);
    std::ofstream arq = abrirSaida(caminho, modo);

    if (escreverCabecalho) {
        arq << "sched,mode,quantum,cores,frames,mem,"
               "nProcessos,finalizados,abortados,tempoTotal,"
               "esperaMedia,retornoMedio,utilizacaoMediaCPU,eficienciaMediaCPU,"
               "throughput,acessosMemoria,totalFaltasPagina,taxaFaltas,"
               "substituicoes,gravacoesDisco,totalDespachos,totalTrocasContexto,"
               "eficienciaNucleos,contadoresNucleos\n";
    }

    arq << resumo.config.politicaEscalonamento << ','
        << modoCurto(resumo.config) << ','
        << resumo.config.quantum << ','
        << resumo.config.numNucleos << ','
        << resumo.config.numFrames << ','
        << resumo.config.politicaMemoria << ','
        << resumo.totalProcessos << ','
        << resumo.processosFinalizados << ','
        << resumo.processosAbortados << ','
        << resumo.tempoTotal << ','
        << std::fixed << std::setprecision(4)
        << resumo.esperaMedia << ','
        << resumo.retornoMedio << ','
        << std::setprecision(2)
        << resumo.utilizacaoMediaCPU << ','
        << resumo.eficienciaMediaCPU << ','
        << std::setprecision(6)
        << resumo.throughput << ','
        << resumo.memoria.acessos << ','
        << resumo.memoria.faltasPagina << ','
        << resumo.taxaFaltas << ','
        << resumo.memoria.substituicoes << ','
        << resumo.memoria.gravacoesDisco << ','
        << resumo.totalDespachos << ','
        << resumo.totalTrocasContexto << ','
        << formatarEficienciaNucleos(resumo.nucleos) << ','
        << formatarContadoresNucleos(resumo.nucleos) << '\n';
    verificarEscrita(arq, caminho);
}

void gravarLogEventos(const fs::path& caminho, const ConfigKernel& cfg,
                      const std::vector<RegistroEvento>& eventos) {
    std::ofstream arq = abrirSaida(caminho, std::ios::out | std::ios::trunc);
    arq << "# Simulador Multicore RISC 16-bits - Log de Eventos\n";
    arq << "# config: sched=" << cfg.politicaEscalonamento
        << " mode=" << modoCurto(cfg)
        << " quantum=" << cfg.quantum
        << " cores=" << cfg.numNucleos
        << " frames=" << cfg.numFrames
        << " mem=" << cfg.politicaMemoria << '\n';
    for (const RegistroEvento& ev : eventos) {
        arq << Logger::formatarEvento(ev) << '\n';
    }
    verificarEscrita(arq, caminho);
}

} // namespace

void Logger::aoDespachar(int64_t tempo, int nucleoId, int pid, uint32_t quantum) {
    RegistroEvento ev;
    ev.tipo    = TipoEvento::DESPACHO;
    ev.tempo   = tempo;
    ev.nucleo  = nucleoId;
    ev.pid     = pid;
    ev.quantum = quantum;
    eventos_.push_back(std::move(ev));
}

void Logger::aoPreemptar(int64_t tempo, int nucleoId, int pid, uint32_t instrucoesNoTrecho) {
    RegistroEvento ev;
    ev.tipo       = TipoEvento::PREEMPCAO;
    ev.tempo      = tempo;
    ev.nucleo     = nucleoId;
    ev.pid        = pid;
    ev.instrucoes = instrucoesNoTrecho;
    eventos_.push_back(std::move(ev));
}

void Logger::aoFinalizar(int64_t tempo, int nucleoId, int pid, uint32_t instrucoesNoTrecho) {
    RegistroEvento ev;
    ev.tipo       = TipoEvento::FINALIZADO;
    ev.tempo      = tempo;
    ev.nucleo     = nucleoId;
    ev.pid        = pid;
    ev.instrucoes = instrucoesNoTrecho;
    eventos_.push_back(std::move(ev));
}

void Logger::aoAbortar(int64_t tempo, int nucleoId, int pid, uint32_t instrucoesNoTrecho,
                       const std::string& motivo) {
    RegistroEvento ev;
    ev.tipo       = TipoEvento::ABORTADO;
    ev.tempo      = tempo;
    ev.nucleo     = nucleoId;
    ev.pid        = pid;
    ev.instrucoes = instrucoesNoTrecho;
    ev.motivo     = motivo;
    eventos_.push_back(std::move(ev));
}

void Logger::aoFaltaPagina(int64_t tempo, int nucleoId, const EventoFaltaPagina& evento) {
    RegistroEvento ev;
    ev.tipo        = TipoEvento::FALTA_PAGINA;
    ev.tempo       = tempo;
    ev.nucleo      = nucleoId;
    ev.pid         = evento.pid;
    ev.faltaPagina = evento;
    eventos_.push_back(std::move(ev));
}

std::string Logger::prefixoExecucao(const ConfigKernel& config) {
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << config.politicaEscalonamento << '_'
        << modoCurto(config) << '_'
        << config.numNucleos << "c_"
        << config.politicaMemoria;
    return oss.str();
}

std::string Logger::formatarEvento(const RegistroEvento& ev) {
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << "[t=" << ev.tempo << "] ";

    switch (ev.tipo) {
        case TipoEvento::DESPACHO:
            oss << "Core" << ev.nucleo << ": P" << ev.pid << " despachado";
            if (ev.quantum > 0) {
                oss << " (quantum=" << ev.quantum << ")";
            }
            break;

        case TipoEvento::PREEMPCAO:
            oss << "Core" << ev.nucleo << ": P" << ev.pid
                << " preemptado (quantum) [" << ev.instrucoes << " inst]";
            break;

        case TipoEvento::FINALIZADO:
            oss << "Core" << ev.nucleo << ": P" << ev.pid
                << " finalizado [" << ev.instrucoes << " inst]";
            break;

        case TipoEvento::ABORTADO:
            oss << "Core" << ev.nucleo << ": P" << ev.pid
                << " abortado (" << ev.motivo << ") [" << ev.instrucoes << " inst]";
            break;

        case TipoEvento::FALTA_PAGINA: {
            const EventoFaltaPagina& pf = ev.faltaPagina;
            const char* politica = pf.politica ? pf.politica : "";
            oss << "PF: P" << pf.pid << " pag " << pf.pagina
                << " -> frame " << pf.frame << " (";
            if (pf.teveVitima) {
                oss << "vitima P" << pf.pidVitima << " pag " << pf.paginaVitima
                    << ", " << politica;
                if (pf.gravouDisco) {
                    oss << ", write-back";
                }
            } else {
                oss << "frame livre, " << politica;
            }
            oss << ")";
            break;
        }
    }

    return oss.str();
}

ResumoMetricas Logger::calcularMetricas(const Kernel& kernel) {
    ResumoMetricas res;
    res.config         = kernel.config();
    res.tempoTotal     = kernel.tempoTotal();
    res.totalProcessos = kernel.processos().size();

    double somaEspera  = 0.0;
    double somaRetorno = 0.0;
    std::size_t processosComTempo = 0;

    for (const PCB& p : kernel.processos()) {
        if (p.estado == EstadoProcesso::FINALIZADO) {
            ++res.processosFinalizados;
        } else if (p.estado == EstadoProcesso::ABORTADO) {
            ++res.processosAbortados;
        }
        if (p.terminou()) {
            somaRetorno += static_cast<double>(p.tempoRetorno());
            somaEspera  += static_cast<double>(p.tempoEspera());
            ++processosComTempo;
        }
        res.totalDespachos      += p.despachos;
        res.totalTrocasContexto += p.trocasContexto;
    }

    if (processosComTempo > 0) {
        res.retornoMedio = somaRetorno / static_cast<double>(processosComTempo);
        res.esperaMedia  = somaEspera / static_cast<double>(processosComTempo);
    }

    const double totalCiclos = static_cast<double>(res.tempoTotal);
    if (res.tempoTotal > 0) {
        res.throughput = static_cast<double>(res.processosFinalizados) / totalCiclos;
    }

    res.nucleos.reserve(kernel.nucleos().size());
    double somaEficiencia = 0.0;
    double somaUtilizacao = 0.0;

    for (const Core& core : kernel.nucleos()) {
        MetricasNucleo m;
        m.id           = core.id();
        m.estatisticas = core.estatisticas();

        if (res.tempoTotal > 0) {
            m.eficienciaUtil =
                100.0 * static_cast<double>(m.estatisticas.ciclosOcupado) / totalCiclos;
            m.utilizacaoAtiva =
                100.0 * static_cast<double>(m.estatisticas.ciclosOcupado + m.estatisticas.ciclosTroca) /
                totalCiclos;
        }
        somaEficiencia += m.eficienciaUtil;
        somaUtilizacao += m.utilizacaoAtiva;
        res.nucleos.push_back(m);
    }

    if (!res.nucleos.empty()) {
        const double n = static_cast<double>(res.nucleos.size());
        res.eficienciaMediaCPU = somaEficiencia / n;
        res.utilizacaoMediaCPU = somaUtilizacao / n;
    }

    res.memoria = kernel.mmu().estatisticas();
    if (res.memoria.acessos > 0) {
        res.taxaFaltas =
            static_cast<double>(res.memoria.faltasPagina) /
            static_cast<double>(res.memoria.acessos);
    }

    return res;
}

CaminhosLog Logger::gravarLogs(const Kernel& kernel, const OpcoesLog& opcoes) const {
    const fs::path dir(opcoes.diretorio.empty() ? "logs" : opcoes.diretorio);
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec) {
        throw std::runtime_error("falha ao criar diretorio de logs '" +
                                 dir.generic_string() + "': " + ec.message());
    }

    const ResumoMetricas resumo = calcularMetricas(kernel);
    const fs::path caminhoProcessos = dir / (prefixoExecucao(resumo.config) + ".csv");
    const fs::path caminhoResumo    = dir / "resumo.csv";
    const fs::path caminhoEventos   = dir / "eventos.log";

    gravarCsvProcessos(caminhoProcessos, kernel);
    gravarCsvResumo(caminhoResumo, resumo, opcoes.anexarResumo);
    gravarLogEventos(caminhoEventos, resumo.config, eventos_);

    return {
        caminhoProcessos.generic_string(),
        caminhoResumo.generic_string(),
        caminhoEventos.generic_string()
    };
}
