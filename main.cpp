#include "loader/batch_manager.hpp"
#include "src/kernel/kernel.hpp"
#include "src/metrics/logger.hpp"

#include <cctype>
#include <charconv>
#include <cstdint>
#include <exception>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

namespace {

const std::vector<std::string> JOBS_PADRAO = {
    "tests/job1_soma.txt",
    "tests/job2_vetor.txt",
    "tests/job3_loop.txt"
};

std::string paraMinusculas(std::string texto) {
    for (char& c : texto) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return texto;
}

bool lerInteiroPositivo(const std::string& texto, uint32_t& saida, bool permitirZero = false) {
    uint32_t valor = 0;
    const char* inicio = texto.data();
    const char* fim = inicio + texto.size();
    const auto [ptr, ec] = std::from_chars(inicio, fim, valor);
    if (ec != std::errc{} || ptr != fim) return false;
    if (!permitirZero && valor == 0) return false;
    saida = valor;
    return true;
}

void exibirAjuda(const char* programa) {
    std::cout
        << "Uso:\n"
        << "  " << programa << "                     Executa o lote padrao no modo baseline (BatchManager)\n"
        << "  " << programa << " --baseline jobs...  Executa os jobs informados no modo baseline\n"
        << "  " << programa << " [opcoes] [jobs...]  Executa o simulador multicore (Kernel)\n\n"
        << "Opcoes:\n"
        << "  --cores N          Numero de nucleos (1.." << MAX_NUCLEOS << "; padrao: 1)\n"
        << "  --sched POLITICA   Escalonador: fcfs | sjn | rr | prio (padrao: fcfs)\n"
        << "  --mode MODO        np | nonpreemptive | p | preemptive (padrao: np)\n"
        << "  --quantum Q        Quantum em instrucoes no modo preemptivo (padrao: "
        << QUANTUM_PADRAO_PREEMPTIVO << ")\n"
        << "  --frames N         Frames fisicos na MMU (1.." << MAX_FRAMES << "; padrao: "
        << FRAMES_PADRAO << ")\n"
        << "  --mem POLITICA     Substituicao de paginas: fifo | lru (padrao: lru)\n"
        << "  --log-dir DIR      Diretorio de saida para CSVs e log de eventos (padrao: logs)\n"
        << "  --no-logs          Nao grava arquivos de log/CSV em disco\n"
        << "  -h, --help         Exibe esta ajuda\n";
}

void exibirResumoKernel(const Kernel& kernel, const CaminhosLog* caminhosLog) {
    const ResumoMetricas m = Logger::calcularMetricas(kernel);
    const ConfigKernel& cfg = m.config;
    const int64_t total = m.tempoTotal;

    std::cout << "=================================================================\n";
    std::cout << "[SIMULADOR MULTICORE RISC 16-BITS] - RESUMO DA EXECUCAO\n";
    std::cout << "=================================================================\n";
    std::cout << "Configuracao: nucleos=" << cfg.numNucleos
              << " | escalonador=" << cfg.politicaEscalonamento
              << " | modo=" << (cfg.preemptivo ? "preemptivo" : "nao-preemptivo");
    if (cfg.preemptivo) {
        std::cout << " (quantum=" << cfg.quantum << ")";
    }
    std::cout << " | frames=" << cfg.numFrames
              << " | memoria=" << cfg.politicaMemoria << "\n";
    std::cout << "Tempo total : " << total << " ciclos\n";

    std::cout << std::fixed << std::setprecision(2)
              << "Metricas    : retornoMedio=" << m.retornoMedio
              << " | esperaMedia=" << m.esperaMedia
              << " | utilizacaoCPU=" << m.utilizacaoMediaCPU << "%"
              << " | eficienciaCPU=" << m.eficienciaMediaCPU << "%"
              << std::setprecision(6)
              << " | throughput=" << m.throughput << " proc/ciclo\n";

    if (!kernel.errosExecucao().empty()) {
        std::cout << "\nProcessos abortados por erro de execucao:\n";
        for (const ErroProcesso& err : kernel.errosExecucao()) {
            std::cout << "  - PID " << err.pid << " (" << err.nome << "): " << err.motivo << "\n";
        }
    }

    std::cout << "\nProcessos:\n";
    for (const PCB& p : kernel.processos()) {
        std::cout << "  PID " << p.pid << " [" << estadoParaString(p.estado) << "] " << p.nome
                  << " | retorno=" << p.tempoRetorno()
                  << " | espera=" << p.tempoEspera()
                  << " | exec=" << p.ciclosExecutando
                  << " | inst=" << p.instrucoesExecutadas
                  << " | despachos=" << p.despachos
                  << " | trocas=" << p.trocasContexto
                  << " | faltas=" << p.faltasPagina << "\n";
        std::cout << "    PC=0x" << std::hex << std::uppercase << std::setw(4) << std::setfill('0')
                  << p.contexto.PC;
        for (std::size_t r = 0; r < p.contexto.R.size(); ++r) {
            std::cout << " R" << std::dec << r << "=0x" << std::hex << std::setw(4)
                      << std::setfill('0') << p.contexto.R[r];
        }
        std::cout << std::dec << std::setfill(' ') << "\n";
    }

    std::cout << "\nNucleos:\n";
    std::cout << std::fixed << std::setprecision(2);
    for (const MetricasNucleo& n : m.nucleos) {
        const EstatisticasNucleo& s = n.estatisticas;
        std::cout << "  Nucleo " << n.id
                  << " | ocupado=" << s.ciclosOcupado
                  << " | troca=" << s.ciclosTroca
                  << " | ocioso=" << s.ciclosOcioso
                  << " | inst=" << s.instrucoes
                  << " | despachos=" << s.despachos
                  << " | eficiencia=" << n.eficienciaUtil << "%"
                  << " | utilizacao=" << n.utilizacaoAtiva << "%\n";
    }

    std::cout << "\nMemoria (MMU):\n"
              << "  acessos=" << m.memoria.acessos
              << " | faltas=" << m.memoria.faltasPagina
              << " | taxaFaltas=" << std::setprecision(4) << (100.0 * m.taxaFaltas) << "%"
              << " | substituicoes=" << m.memoria.substituicoes
              << " | gravacoesDisco=" << m.memoria.gravacoesDisco
              << " | framesLivres=" << kernel.mmu().framesLivres() << "/" << cfg.numFrames << "\n";
    if (caminhosLog) {
        std::cout << "\nLogs gravados:\n"
                  << "  processos: " << caminhosLog->csvProcessos << "\n"
                  << "  resumo   : " << caminhosLog->csvResumo << "\n"
                  << "  eventos  : " << caminhosLog->logEventos << "\n";
    }
    std::cout << "=================================================================\n";
}

} // namespace

int main(int argc, char* argv[]) {
    // Sem argumentos: mantém o comportamento original do baseline
    if (argc == 1) {
        BatchManager::executarLote(JOBS_PADRAO);
        return 0;
    }
    if (std::string(argv[1]) == "--baseline") {
        const std::vector<std::string> jobs(argv + 2, argv + argc);
        BatchManager::executarLote(jobs.empty() ? JOBS_PADRAO : jobs);
        return 0;
    }

    ConfigKernel config;
    OpcoesLog opcoesLog;
    bool gerarLogs = true;
    bool quantumInformado = false;
    bool apenasPosicionais = false;
    std::vector<std::string> listaJobs;

    auto obterValor = [&](int& i, const std::string& arg, std::string& valor) -> bool {
        const std::size_t igual = arg.find('=');
        if (igual != std::string::npos) {
            valor = arg.substr(igual + 1);
            return !valor.empty();
        }
        if (i + 1 >= argc) return false;
        valor = argv[++i];
        return !valor.empty();
    };

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (apenasPosicionais || arg.empty() || arg[0] != '-') {
            listaJobs.push_back(arg);
            continue;
        }
        if (arg == "--") {
            apenasPosicionais = true;
            continue;
        }
        if (arg == "-h" || arg == "--help") {
            exibirAjuda(argv[0]);
            return 0;
        }

        const std::size_t igual = arg.find('=');
        const std::string chave = igual != std::string::npos ? arg.substr(0, igual) : arg;

        if (chave == "--cores") {
            std::string val;
            if (!obterValor(i, arg, val) || !lerInteiroPositivo(val, config.numNucleos)) {
                std::cerr << "Erro: valor invalido para --cores (esperado 1.." << MAX_NUCLEOS << ").\n";
                return 1;
            }
        } else if (chave == "--sched") {
            std::string val;
            if (!obterValor(i, arg, val)) {
                std::cerr << "Erro: faltou o valor de --sched (fcfs|sjn|rr|prio).\n";
                return 1;
            }
            config.politicaEscalonamento = paraMinusculas(val);
        } else if (chave == "--mode") {
            std::string val;
            if (!obterValor(i, arg, val)) {
                std::cerr << "Erro: faltou o valor de --mode (np|nonpreemptive|p|preemptive).\n";
                return 1;
            }
            const std::string modo = paraMinusculas(val);
            if (modo == "np" || modo == "nonpreemptive") {
                config.preemptivo = false;
            } else if (modo == "p" || modo == "preemptive") {
                config.preemptivo = true;
            } else {
                std::cerr << "Erro: modo desconhecido '" << val
                          << "' (use np, nonpreemptive, p ou preemptive).\n";
                return 1;
            }
        } else if (chave == "--quantum") {
            std::string val;
            if (!obterValor(i, arg, val) || !lerInteiroPositivo(val, config.quantum, true)) {
                std::cerr << "Erro: valor invalido para --quantum (esperado inteiro >= 0).\n";
                return 1;
            }
            quantumInformado = true;
        } else if (chave == "--frames") {
            std::string val;
            if (!obterValor(i, arg, val) || !lerInteiroPositivo(val, config.numFrames)) {
                std::cerr << "Erro: valor invalido para --frames (esperado 1.." << MAX_FRAMES
                          << ").\n";
                return 1;
            }
        } else if (chave == "--mem") {
            std::string val;
            if (!obterValor(i, arg, val)) {
                std::cerr << "Erro: faltou o valor de --mem (fifo|lru).\n";
                return 1;
            }
            config.politicaMemoria = paraMinusculas(val);
        } else if (chave == "--log-dir") {
            std::string val;
            if (!obterValor(i, arg, val)) {
                std::cerr << "Erro: faltou o valor de --log-dir.\n";
                return 1;
            }
            opcoesLog.diretorio = val;
        } else if (arg == "--no-logs") {
            gerarLogs = false;
        } else {
            std::cerr << "Erro: opcao desconhecida '" << arg << "'. Use --help para ver o uso.\n";
            return 1;
        }
    }

    if (config.preemptivo && !quantumInformado) {
        config.quantum = QUANTUM_PADRAO_PREEMPTIVO;
    } else if (!config.preemptivo) {
        config.quantum = 0;
    }

    if (listaJobs.empty()) {
        listaJobs = JOBS_PADRAO;
    }

    try {
        Logger logger;
        Kernel kernel(config, gerarLogs ? &logger : nullptr);
        std::vector<std::string> errosCarga;
        const std::size_t admitidos = kernel.carregarLote(listaJobs, &errosCarga);
        for (const std::string& err : errosCarga) {
            std::cerr << "[LOTE] " << err << "\n";
        }
        if (admitidos == 0) {
            std::cerr << "Erro: nenhum job valido foi carregado.\n";
            return 1;
        }

        kernel.executar();
        if (gerarLogs) {
            const CaminhosLog caminhos = logger.gravarLogs(kernel, opcoesLog);
            exibirResumoKernel(kernel, &caminhos);
        } else {
            exibirResumoKernel(kernel, nullptr);
        }
    } catch (const std::exception& e) {
        std::cerr << "Erro: " << e.what() << "\n";
        return 1;
    }

    return 0;
}
