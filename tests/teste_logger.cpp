#include "../src/metrics/logger.hpp"

#include <cassert>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

using namespace std;
namespace fs = std::filesystem;

namespace {

const vector<string> JOBS_PADRAO = {
    "tests/job1_soma.txt",
    "tests/job2_vetor.txt",
    "tests/job3_loop.txt"
};

bool quaseIgual(double a, double b, double eps = 1e-6) {
    return std::fabs(a - b) <= eps;
}

template <typename Inteiro>
Inteiro lerInteiroEstrito(string_view trecho) {
    Inteiro valor = 0;
    const char* inicio = trecho.data();
    const char* fim = inicio + trecho.size();
    const auto [ptr, ec] = std::from_chars(inicio, fim, valor);
    assert(ec == std::errc{} && ptr == fim);
    return valor;
}

string lerArquivoInteiro(const string& caminho) {
    ifstream arq(caminho, ios::in | ios::binary);
    assert(arq.is_open());
    ostringstream oss;
    oss << arq.rdbuf();
    return oss.str();
}

vector<string> lerLinhas(const string& caminho) {
    ifstream arq(caminho);
    assert(arq.is_open());
    vector<string> linhas;
    string linha;
    while (getline(arq, linha)) {
        if (!linha.empty() && linha.back() == '\r') {
            linha.pop_back();
        }
        linhas.push_back(linha);
    }
    return linhas;
}

vector<string> separarCsv(const string& linha) {
    vector<string> campos;
    string atual;
    bool entreAspas = false;
    for (size_t i = 0; i < linha.size(); ++i) {
        char c = linha[i];
        if (entreAspas) {
            if (c == '"' && i + 1 < linha.size() && linha[i + 1] == '"') {
                atual.push_back('"');
                ++i;
            } else if (c == '"') {
                entreAspas = false;
            } else {
                atual.push_back(c);
            }
        } else if (c == '"') {
            entreAspas = true;
        } else if (c == ',') {
            campos.push_back(atual);
            atual.clear();
        } else {
            atual.push_back(c);
        }
    }
    campos.push_back(atual);
    return campos;
}

void verificarOrdemCronologica(const vector<RegistroEvento>& eventos) {
    for (size_t i = 1; i < eventos.size(); ++i) {
        assert(eventos[i].tempo >= eventos[i - 1].tempo);
    }
}

// Garante que nenhum PID executa em dois núcleos no mesmo instante (RF-09)
void verificarExclusividadeNucleos(const vector<RegistroEvento>& eventos) {
    map<int, int> pidPorNucleo;
    map<int, int> nucleoPorPid;

    for (const RegistroEvento& ev : eventos) {
        if (ev.tipo == TipoEvento::DESPACHO) {
            assert(pidPorNucleo.find(ev.nucleo) == pidPorNucleo.end());
            assert(nucleoPorPid.find(ev.pid) == nucleoPorPid.end());
            pidPorNucleo[ev.nucleo] = ev.pid;
            nucleoPorPid[ev.pid]    = ev.nucleo;
        } else if (ev.tipo == TipoEvento::PREEMPCAO ||
                   ev.tipo == TipoEvento::FINALIZADO ||
                   ev.tipo == TipoEvento::ABORTADO) {
            auto itNucleo = pidPorNucleo.find(ev.nucleo);
            auto itPid    = nucleoPorPid.find(ev.pid);
            assert(itNucleo != pidPorNucleo.end() && itNucleo->second == ev.pid);
            assert(itPid != nucleoPorPid.end() && itPid->second == ev.nucleo);
            pidPorNucleo.erase(itNucleo);
            nucleoPorPid.erase(itPid);
        } else if (ev.tipo == TipoEvento::FALTA_PAGINA) {
            auto itPid = nucleoPorPid.find(ev.pid);
            assert(itPid != nucleoPorPid.end());
            assert(itPid->second == ev.nucleo);
        }
    }

    assert(pidPorNucleo.empty());
    assert(nucleoPorPid.empty());
}

JobData criarJobManual(const string& nome, const vector<uint16_t>& codigo) {
    JobData job;
    job.nomeArquivo   = nome;
    job.instrucoes    = codigo;
    job.prioridade    = PRIORIDADE_PADRAO;
    job.burstEstimado = static_cast<uint32_t>(codigo.size());
    return job;
}

} // namespace

void testeFormulasExatasBaseline() {
    ConfigKernel cfg;
    cfg.numNucleos            = 1;
    cfg.politicaEscalonamento = "fcfs";
    cfg.preemptivo            = false;
    cfg.quantum               = 0;
    cfg.numFrames             = 32;
    cfg.politicaMemoria       = "lru";

    Logger logger;
    Kernel kernel(cfg, &logger);
    assert(kernel.carregarLote(JOBS_PADRAO) == 3);
    kernel.executar();

    const ResumoMetricas m = Logger::calcularMetricas(kernel);
    assert(m.totalProcessos == 3);
    assert(m.processosFinalizados == 3);
    assert(m.processosAbortados == 0);
    assert(m.tempoTotal == 205);

    // Retorno: P1=63, P2=127, P3=205 -> 395/3 | Espera: P1=5, P2=68, P3=132 -> 205/3
    assert(quaseIgual(m.retornoMedio, 395.0 / 3.0));
    assert(quaseIgual(m.esperaMedia, 205.0 / 3.0));

    assert(m.nucleos.size() == 1);
    const MetricasNucleo& c0 = m.nucleos[0];
    assert(c0.estatisticas.ciclosOcupado == 190);
    assert(c0.estatisticas.ciclosTroca == 15);
    assert(c0.estatisticas.ciclosOcioso == 0);
    assert(c0.estatisticas.instrucoes == 28);
    assert(c0.estatisticas.despachos == 3);

    // RF-31 e RF-32: utilização não ociosa = 100%, eficiência útil = 190/205
    assert(quaseIgual(c0.utilizacaoAtiva, 100.0));
    assert(quaseIgual(m.utilizacaoMediaCPU, 100.0));
    assert(quaseIgual(c0.eficienciaUtil, 100.0 * 190.0 / 205.0));
    assert(quaseIgual(m.eficienciaMediaCPU, 100.0 * 190.0 / 205.0));

    assert(quaseIgual(m.throughput, 3.0 / 205.0));
    assert(m.memoria.faltasPagina == 3);
    assert(m.memoria.acessos > 0);
    assert(quaseIgual(m.taxaFaltas, 3.0 / static_cast<double>(m.memoria.acessos)));
    assert(m.totalTrocasContexto == 0);
    assert(m.totalDespachos == 3);

    verificarOrdemCronologica(logger.eventos());
    verificarExclusividadeNucleos(logger.eventos());
    map<int, int> despachosPorPid;
    for (const RegistroEvento& ev : logger.eventos()) {
        assert(ev.tipo != TipoEvento::PREEMPCAO);
        if (ev.tipo == TipoEvento::DESPACHO) {
            ++despachosPorPid[ev.pid];
        }
    }
    assert(despachosPorPid.size() == 3);
    assert(despachosPorPid[1] == 1 && despachosPorPid[2] == 1 && despachosPorPid[3] == 1);

    cout << "OK: formulas exatas de retorno, espera, utilizacao, eficiencia, throughput e RF-25\n";
}

void testeFormatoArquivosEAcumuloResumo(const fs::path& dirBase) {
    const fs::path dir = dirBase / "formato";

    ConfigKernel cfg1;
    cfg1.numNucleos            = 1;
    cfg1.politicaEscalonamento = "fcfs";
    cfg1.preemptivo            = false;
    cfg1.quantum               = 0;
    cfg1.numFrames             = 32;
    cfg1.politicaMemoria       = "lru";

    Logger logger1;
    Kernel k1(cfg1, &logger1);
    assert(k1.carregarLote(JOBS_PADRAO) == 3);
    k1.executar();
    const CaminhosLog cam1 = logger1.gravarLogs(k1, {dir.string(), true});
    assert(fs::exists(cam1.csvProcessos));
    assert(fs::exists(cam1.csvResumo));
    assert(fs::exists(cam1.logEventos));
    assert(fs::path(cam1.csvProcessos).filename() == "fcfs_np_1c_lru.csv");

    const vector<string> linhasProc1 = lerLinhas(cam1.csvProcessos);
    assert(linhasProc1.size() == 4);
    assert(linhasProc1[0] ==
           "pid,nome,estado,chegada,inicio,fim,retorno,espera,"
           "ciclosExecutando,instrucoes,despachos,trocasContexto,faltasPagina");
    const vector<string> colP1 = separarCsv(linhasProc1[1]);
    assert(colP1.size() == 13);
    assert(colP1[0] == "1" && colP1[2] == "FINALIZADO" && colP1[3] == "0");
    assert(colP1[6] == "63" && colP1[7] == "5" && colP1[8] == "58");

    // Segunda rodada no mesmo diretório para validar append em resumo.csv e vítimas FIFO
    ConfigKernel cfg2;
    cfg2.numNucleos            = 4;
    cfg2.politicaEscalonamento = "rr";
    cfg2.preemptivo            = true;
    cfg2.quantum               = 2;
    cfg2.numFrames             = 2;
    cfg2.politicaMemoria       = "fifo";

    Logger logger2;
    Kernel k2(cfg2, &logger2);
    assert(k2.carregarLote(JOBS_PADRAO) == 3);
    k2.executar();
    const CaminhosLog cam2 = logger2.gravarLogs(k2, {dir.string(), true});
    assert(fs::path(cam2.csvProcessos).filename() == "rr_p_4c_fifo.csv");
    assert(fs::path(cam2.logEventos).filename() == "rr_p_4c_fifo_eventos.log");
    assert(fs::exists(cam1.logEventos)); // a segunda rodada não apaga o log da primeira
    assert(cam1.csvProcessos != cam2.csvProcessos);

    const vector<string> linhasResumo = lerLinhas(cam2.csvResumo);
    assert(linhasResumo.size() == 3);
    const vector<string> cabResumo = separarCsv(linhasResumo[0]);
    const vector<string> linha1    = separarCsv(linhasResumo[1]);
    const vector<string> linha2    = separarCsv(linhasResumo[2]);
    assert(cabResumo.size() == 24);
    assert(linha1.size() == cabResumo.size());
    assert(linha2.size() == cabResumo.size());
    assert(linha1[0] == "fcfs" && linha1[1] == "np" && linha1[3] == "1" && linha1[12] == "100.00");
    assert(linha2[0] == "rr" && linha2[1] == "p" && linha2[2] == "2" && linha2[3] == "4" &&
           linha2[4] == "2" && linha2[5] == "fifo");
    assert(linha2[22].find("C3:") != string::npos);
    assert(linha2[23].find("C3:ocup=") != string::npos &&
           linha2[23].find("|ocio=") != string::npos &&
           linha2[23].find("|inst=") != string::npos);

    const vector<string> linhasEv = lerLinhas(cam2.logEventos);
    assert(linhasEv.size() > 5);
    assert(linhasEv[1].find("frames=2") != string::npos);
    assert(linhasEv[1].find("mem=fifo") != string::npos);

    bool achouPreempcao = false;
    bool achouPfVitima  = false;
    bool achouPfLivre   = false;
    int64_t ultimoT = -1;
    for (size_t i = 2; i < linhasEv.size(); ++i) {
        const string_view l(linhasEv[i]);
        assert(l.substr(0, 3) == "[t=");
        const size_t fecha = l.find(']');
        assert(fecha != string_view::npos);
        const int64_t t = lerInteiroEstrito<int64_t>(l.substr(3, fecha - 3));
        assert(t >= ultimoT);
        ultimoT = t;

        if (l.find("preemptado (quantum)") != string_view::npos) achouPreempcao = true;
        if (l.find("PF: P") != string_view::npos && l.find("(vitima P") != string_view::npos &&
            l.find(", FIFO") != string_view::npos) {
            achouPfVitima = true;
        }
        if (l.find("PF: P") != string_view::npos &&
            l.find("(frame livre, FIFO)") != string_view::npos) {
            achouPfLivre = true;
        }
    }
    assert(achouPreempcao);
    assert(achouPfVitima);
    assert(achouPfLivre);

    cout << "OK: formato de <sched>_<mode>_<cores>c_<mem>.csv, append em resumo.csv e eventos.log\n";
}

void testeDeterminismoLogsByteAByte(const fs::path& dirBase) {
    const vector<string> jobs = {
        "tests/job3_loop.txt",
        "tests/fixtures/job_diretivas.txt",
        "tests/job1_soma.txt",
        "tests/job2_vetor.txt"
    };

    ConfigKernel cfg;
    cfg.numNucleos            = 2;
    cfg.politicaEscalonamento = "rr";
    cfg.preemptivo            = true;
    cfg.quantum               = 3;
    cfg.numFrames             = 4;
    cfg.politicaMemoria       = "lru";

    auto executarEGravar = [&](const fs::path& dir) -> CaminhosLog {
        Logger logger;
        Kernel kernel(cfg, &logger);
        assert(kernel.carregarLote(jobs) == jobs.size());
        kernel.executar();
        return logger.gravarLogs(kernel, {dir.string(), false});
    };

    const CaminhosLog a = executarEGravar(dirBase / "det_a");
    const CaminhosLog b = executarEGravar(dirBase / "det_b");

    assert(lerArquivoInteiro(a.csvProcessos) == lerArquivoInteiro(b.csvProcessos));
    assert(lerArquivoInteiro(a.csvResumo) == lerArquivoInteiro(b.csvResumo));
    assert(lerArquivoInteiro(a.logEventos) == lerArquivoInteiro(b.logEventos));

    cout << "OK: determinismo byte a byte dos CSVs e eventos.log (RNF-01)\n";
}

void testeInvariantesEventos(const fs::path& dirBase) {
    for (bool preemptivo : {false, true}) {
        ConfigKernel cfg;
        cfg.numNucleos            = 4;
        cfg.politicaEscalonamento = preemptivo ? "rr" : "fcfs";
        cfg.preemptivo            = preemptivo;
        cfg.quantum               = preemptivo ? 2 : 0;
        cfg.numFrames             = 8;
        cfg.politicaMemoria       = "lru";

        Logger logger;
        Kernel kernel(cfg, &logger);
        assert(kernel.carregarLote({"tests/job1_soma.txt", "tests/job3_loop.txt"}) == 2);
        kernel.executar();

        verificarOrdemCronologica(logger.eventos());
        verificarExclusividadeNucleos(logger.eventos());
    }

    {
        constexpr uint32_t Q = 3;
        ConfigKernel cfg;
        cfg.numNucleos            = 2;
        cfg.politicaEscalonamento = "rr";
        cfg.preemptivo            = true;
        cfg.quantum               = Q;
        cfg.numFrames             = 2;
        cfg.politicaMemoria       = "lru";

        Logger logger;
        Kernel kernel(cfg, &logger);
        assert(kernel.carregarLote(JOBS_PADRAO) == 3);
        kernel.executar();

        verificarOrdemCronologica(logger.eventos());
        verificarExclusividadeNucleos(logger.eventos());

        map<int, int> despachosPorPid;
        map<int, int> ultimoNucleoPid;
        bool vitimaEntreNucleos = false;

        for (const RegistroEvento& ev : logger.eventos()) {
            if (ev.tipo == TipoEvento::DESPACHO) {
                ++despachosPorPid[ev.pid];
                ultimoNucleoPid[ev.pid] = ev.nucleo;
            } else if (ev.tipo == TipoEvento::PREEMPCAO) {
                assert(ev.instrucoes > 0 && ev.instrucoes <= Q);
            } else if (ev.tipo == TipoEvento::FINALIZADO || ev.tipo == TipoEvento::ABORTADO) {
                assert(ev.instrucoes <= Q);
            } else if (ev.tipo == TipoEvento::FALTA_PAGINA && ev.faltaPagina.teveVitima) {
                const int vitima = ev.faltaPagina.pidVitima;
                if (vitima != ev.pid &&
                    ultimoNucleoPid.count(vitima) &&
                    ultimoNucleoPid[vitima] != ev.nucleo) {
                    vitimaEntreNucleos = true;
                }
            }
        }

        // job3_loop tem 17 instruções (> Q=3) -> exige >= 2 despachos (RF-26)
        assert(despachosPorPid[3] >= 2);
        assert(vitimaEntreNucleos);

        const CaminhosLog cam =
            logger.gravarLogs(kernel, {(dirBase / "invariantes").string(), false});
        for (const string& linha : lerLinhas(cam.logEventos)) {
            const string_view sv(linha);
            const size_t pos = sv.find(" inst]");
            if (pos != string_view::npos) {
                const size_t abre = sv.rfind('[', pos);
                assert(abre != string_view::npos);
                const uint32_t inst = lerInteiroEstrito<uint32_t>(sv.substr(abre + 1, pos - abre - 1));
                assert(inst <= Q);
            }
        }
    }

    auto rodarComQuantum = [](uint32_t q) -> ResumoMetricas {
        ConfigKernel cfg;
        cfg.numNucleos            = 2;
        cfg.politicaEscalonamento = "rr";
        cfg.preemptivo            = true;
        cfg.quantum               = q;
        cfg.numFrames             = 16;
        cfg.politicaMemoria       = "lru";

        Kernel kernel(cfg);
        assert(kernel.carregarLote(JOBS_PADRAO) == 3);
        kernel.executar();
        return Logger::calcularMetricas(kernel);
    };

    const ResumoMetricas q2  = rodarComQuantum(2);
    const ResumoMetricas q10 = rodarComQuantum(10);
    assert(q2.totalTrocasContexto > q10.totalTrocasContexto);
    assert(q2.tempoTotal > q10.tempoTotal);

    cout << "OK: invariantes de eventos (RF-07, RF-09, RF-21, RF-26 e RF-28)\n";
}

void testeEventoAborto(const fs::path& dirBase) {
    ConfigKernel cfg;
    cfg.numNucleos            = 2;
    cfg.politicaEscalonamento = "fcfs";
    cfg.preemptivo            = false;
    cfg.numFrames             = 8;
    cfg.politicaMemoria       = "lru";

    Logger logger;
    Kernel kernel(cfg, &logger);
    assert(kernel.carregarLote({"tests/job1_soma.txt"}) == 1);

    string erro;
    const JobData invalido = criarJobManual("job_opcode_invalido", {0x9000, 0xF000});
    assert(kernel.adicionarJob(invalido, erro));

    kernel.executar();

    const ResumoMetricas m = Logger::calcularMetricas(kernel);
    assert(m.totalProcessos == 2);
    assert(m.processosFinalizados == 1);
    assert(m.processosAbortados == 1);

    bool achouAborto = false;
    for (const RegistroEvento& ev : logger.eventos()) {
        if (ev.tipo == TipoEvento::ABORTADO) {
            assert(ev.pid == 2);
            achouAborto = true;
        }
    }
    assert(achouAborto);

    const CaminhosLog cam = logger.gravarLogs(kernel, {(dirBase / "aborto").string(), false});
    const string conteudoEv = lerArquivoInteiro(cam.logEventos);
    assert(conteudoEv.find("P2 abortado (") != string::npos);

    cout << "OK: registro de processo ABORTADO nos logs e metricas\n";
}

int main() {
    const fs::path dirBase = "build/test_logs";
    std::error_code ec;
    fs::remove_all(dirBase, ec);

    testeFormulasExatasBaseline();
    testeFormatoArquivosEAcumuloResumo(dirBase);
    testeDeterminismoLogsByteAByte(dirBase);
    testeInvariantesEventos(dirBase);
    testeEventoAborto(dirBase);

    fs::remove_all(dirBase, ec);
    cout << "Todos os testes de metricas e logs passaram!\n";
    return 0;
}
