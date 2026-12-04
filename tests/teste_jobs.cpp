#include "../loader/parser.hpp"
#include "../src/defines.hpp"
#include "../src/kernel/kernel.hpp"

#include <cassert>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace std;

namespace {

struct InfoJob {
    string                             caminho;
    string                             nome;
    string                             tipo;
    uint16_t                           enderecoSaida;
    vector<pair<uint16_t, uint16_t>>   memoriaEsperada;
};

const vector<InfoJob> CARGA_TRABALHO = {
    {"tests/jobs/job01_longo_sem_burst.txt",         "job01_longo_sem_burst",         "Longo (100 it., sem burst)",   0x14, {{0x14, 0x13BA}}},
    {"tests/jobs/job02_mem_localidade.txt",          "job02_mem_localidade",          "Memoria (localidade temporal)",0x20, {{0x20, 0x0048}, {0x40, 0x0060}}},
    {"tests/jobs/job03_curto_soma.txt",              "job03_curto_soma",              "Curto (baixa prio)",           0x0C, {{0x0C, 0x001C}}},
    {"tests/jobs/job04_mem_sequencial.txt",          "job04_mem_sequencial",          "Memoria (varredura seq.)",     0xF0, {{0xF0, 0x0023}}},
    {"tests/jobs/job05_longo_burst_subestimado.txt", "job05_longo_burst_subestimado", "Longo (75 it., burst subest.)",0x22, {{0x22, 0x004B}}},
    {"tests/jobs/job06_mem_escritas_espalhadas.txt", "job06_mem_escritas_espalhadas", "Memoria (escritas espalh.)",   0xF0, {{0x30, 6}, {0x50, 6}, {0x60, 6}, {0x80, 6}, {0x90, 6}, {0xA0, 6}, {0xC0, 6}, {0xF0, 6}}},
    {"tests/jobs/job07_curto_logica.txt",            "job07_curto_logica",            "Curto (baixa prio)",           0x23, {{0x22, 0x0030}, {0x23, 0x00CC}}},
    {"tests/jobs/job08_medio_misto.txt",             "job08_medio_misto",             "Medio misto (25 it.)",         0xB1, {{0xB1, 0x007D}}},
    {"tests/jobs/job09_longo_burst_real.txt",        "job09_longo_burst_real",        "Longo (60 it., burst real)",   0x44, {{0x44, 0x0726}}},
    {"tests/jobs/job10_mem_duas_fases.txt",          "job10_mem_duas_fases",          "Memoria (duas fases)",         0x30, {}},
    {"tests/jobs/job11_curto_aritmetica.txt",        "job11_curto_aritmetica",        "Curto (media prio)",           0x34, {{0x33, 0x0023}, {0x34, 0x002B}}},
    {"tests/jobs/job12_medio_alta_prio.txt",         "job12_medio_alta_prio",         "Medio memoria (alta prio)",    0x23, {{0x23, 0x0048}}}
};

class RastreadorPaginas : public ObservadorKernel {
public:
    set<uint16_t> paginas;

    void aoDespachar(int64_t, int, int, uint32_t) override {}
    void aoPreemptar(int64_t, int, int, uint32_t) override {}
    void aoFinalizar(int64_t, int, int, uint32_t) override {}
    void aoAbortar(int64_t, int, int, uint32_t, const string&) override {}
    void aoFaltaPagina(int64_t, int, const EventoFaltaPagina& evento) override {
        paginas.insert(evento.pagina);
    }
};

struct PerfilJob {
    int           prioridade    = 0;
    uint32_t      burstEstimado = 0;
    uint64_t      instReais     = 0;
    set<uint16_t> paginas;
    uint16_t      saidaFinal    = 0;
};

vector<string> caminhosDoLote() {
    vector<string> caminhos;
    caminhos.reserve(CARGA_TRABALHO.size());
    for (const InfoJob& info : CARGA_TRABALHO) {
        caminhos.push_back(info.caminho);
    }
    return caminhos;
}

void verificarInvarianteNucleos(const Kernel& kernel) {
    const uint64_t total = static_cast<uint64_t>(kernel.tempoTotal());
    for (const Core& core : kernel.nucleos()) {
        const EstatisticasNucleo& s = core.estatisticas();
        assert(s.ciclosOcupado + s.ciclosTroca + s.ciclosOcioso == total);
    }
}

void validarInstrucoesIsa(const JobData& job) {
    for (const auto& dado : job.variaveis) {
        assert(dado.first >= job.instrucoes.size());
        assert(dado.first < TAM_ESPACO_LOGICO);
    }

    for (uint16_t ir : job.instrucoes) {
        const uint16_t op = (ir >> 12) & 0xF;
        const uint16_t rd = (ir >> 8) & 0xF;
        const uint16_t f1 = (ir >> 4) & 0xF;
        const uint16_t f2 = ir & 0xF;
        const bool opValido = (op == OP_LOAD || op == OP_ADD || op == OP_STORE ||
                               op == OP_SUB  || op == OP_AND || op == OP_OR ||
                               op == OP_BEQ  || op == OP_JUMP || op == OP_HALT);
        assert(opValido);

        if (op == OP_LOAD || op == OP_STORE) {
            assert(rd < RegisterBank::NUM_REGISTERS);
        } else if (op == OP_ADD || op == OP_SUB || op == OP_AND || op == OP_OR) {
            assert(rd < RegisterBank::NUM_REGISTERS);
            assert(f1 < RegisterBank::NUM_REGISTERS);
            assert(f2 < RegisterBank::NUM_REGISTERS);
        } else if (op == OP_BEQ) {
            assert(rd < RegisterBank::NUM_REGISTERS);
            assert(f1 < RegisterBank::NUM_REGISTERS);
            const uint16_t destino = ir & 0xFF;
            if (f1 == 0) assert(destino < 0x10);
            assert(destino < job.instrucoes.size());
        } else if (op == OP_JUMP) {
            assert((ir & 0x0FFF) < job.instrucoes.size());
        }
    }
}

void executarLoteEVerificar(uint32_t nucleos, const string& politica,
                            bool preemptivo, uint32_t quantum,
                            uint32_t frames, const string& politicaMem,
                            const vector<PerfilJob>& perfis) {
    ConfigKernel cfg;
    cfg.numNucleos             = nucleos;
    cfg.politicaEscalonamento  = politica;
    cfg.preemptivo             = preemptivo;
    cfg.quantum                = preemptivo ? quantum : 0;
    cfg.numFrames              = frames;
    cfg.politicaMemoria        = politicaMem;
    cfg.limiteInstrucoesPorJob = 2000;

    Kernel kernel(cfg);
    vector<string> erros;
    const vector<string> caminhos = caminhosDoLote();
    assert(kernel.carregarLote(caminhos, &erros) == caminhos.size());
    assert(erros.empty());

    kernel.executar();

    assert(kernel.errosExecucao().empty());
    assert(kernel.processos().size() == caminhos.size());
    assert(kernel.mmu().framesLivres() == cfg.numFrames);
    verificarInvarianteNucleos(kernel);

    for (size_t i = 0; i < CARGA_TRABALHO.size(); ++i) {
        const PCB& pcb = kernel.processos()[i];
        assert(pcb.estado == EstadoProcesso::FINALIZADO);
        assert(pcb.fim != TEMPO_INDEFINIDO);
        assert(pcb.instrucoesExecutadas == perfis[i].instReais);
        assert(pcb.imagemDisco[CARGA_TRABALHO[i].enderecoSaida] == perfis[i].saidaFinal);
    }
}

void imprimirResumo(const vector<PerfilJob>& perfis) {
    cout << "\nResumo da carga de trabalho (tests/jobs/):\n";
    cout << left
         << setw(31) << "Job"
         << setw(31) << "Tipo"
         << right
         << setw(5)  << "Prio"
         << setw(7)  << "Burst"
         << setw(9)  << "InstReal"
         << setw(6)  << "Pags"
         << "  Paginas\n";
    cout << string(106, '-') << "\n";

    for (size_t i = 0; i < CARGA_TRABALHO.size(); ++i) {
        const InfoJob& info = CARGA_TRABALHO[i];
        const PerfilJob& perfil = perfis[i];
        cout << left
             << setw(31) << info.nome
             << setw(31) << info.tipo
             << right
             << setw(5)  << perfil.prioridade
             << setw(7)  << perfil.burstEstimado
             << setw(9)  << perfil.instReais
             << setw(6)  << perfil.paginas.size()
             << "  ";
        bool primeiro = true;
        for (uint16_t p : perfil.paginas) {
            if (!primeiro) cout << ",";
            cout << p;
            primeiro = false;
        }
        cout << "\n";
    }
}

} // namespace

vector<PerfilJob> testeCargaEExecucaoIsolada() {
    vector<PerfilJob> perfis;
    perfis.reserve(CARGA_TRABALHO.size());

    for (const InfoJob& info : CARGA_TRABALHO) {
        JobData job;
        assert(JobParser::carregarArquivo(info.caminho, job));
        assert(!job.instrucoes.empty());
        validarInstrucoesIsa(job);

        ConfigKernel cfg;
        cfg.numNucleos             = 1;
        cfg.politicaEscalonamento  = "fcfs";
        cfg.preemptivo             = false;
        cfg.numFrames              = 32;
        cfg.politicaMemoria        = "lru";
        cfg.limiteInstrucoesPorJob = 2000;

        RastreadorPaginas rastreador;
        Kernel kernel(cfg, &rastreador);
        vector<string> erros;
        assert(kernel.carregarLote({info.caminho}, &erros) == 1);
        assert(erros.empty());

        kernel.executar();
        assert(kernel.errosExecucao().empty());

        const PCB& pcb = kernel.processos()[0];
        assert(pcb.estado == EstadoProcesso::FINALIZADO);
        assert(pcb.instrucoesExecutadas < cfg.limiteInstrucoesPorJob);
        assert(kernel.mmu().framesLivres() == cfg.numFrames);
        verificarInvarianteNucleos(kernel);

        if (info.memoriaEsperada.empty()) {
            assert(pcb.imagemDisco[info.enderecoSaida] > 0);
        } else {
            for (const auto& esperado : info.memoriaEsperada) {
                assert(pcb.imagemDisco[esperado.first] == esperado.second);
            }
        }

        PerfilJob perfil;
        perfil.prioridade    = job.prioridade;
        perfil.burstEstimado = job.burstEstimado;
        perfil.instReais     = pcb.instrucoesExecutadas;
        perfil.paginas       = rastreador.paginas;
        perfil.saidaFinal    = pcb.imagemDisco[info.enderecoSaida];
        perfis.push_back(perfil);
    }

    cout << "OK: " << CARGA_TRABALHO.size()
         << " jobs validados no parser, na ISA e em execucao isolada\n";
    return perfis;
}

void testeCombinacoesMulticore(const vector<PerfilJob>& perfis) {
    int combinacoes = 0;
    for (uint32_t nucleos : {1u, 4u}) {
        for (const char* politicaMem : {"fifo", "lru"}) {
            for (const char* politica : {"fcfs", "sjn", "prio"}) {
                executarLoteEVerificar(nucleos, politica, false, 0, 32, politicaMem, perfis);
                ++combinacoes;
            }
            for (const char* politica : {"fcfs", "sjn", "prio", "rr"}) {
                executarLoteEVerificar(nucleos, politica, true, 5, 32, politicaMem, perfis);
                ++combinacoes;
            }
        }
    }

    cout << "OK: " << combinacoes
         << " combinacoes (1 e 4 nucleos, NP e P, FIFO e LRU) sem erros ou abortos\n";
}

void testeSubstituicaoFifoVsLru() {
    auto rodarIsolado = [](const string& caminho, uint32_t frames, const string& politicaMem) {
        ConfigKernel cfg;
        cfg.numNucleos            = 1;
        cfg.politicaEscalonamento = "fcfs";
        cfg.preemptivo            = false;
        cfg.numFrames             = frames;
        cfg.politicaMemoria       = politicaMem;
        Kernel kernel(cfg);
        assert(kernel.carregarLote({caminho}) == 1);
        kernel.executar();
        assert(kernel.processos()[0].estado == EstadoProcesso::FINALIZADO);
        return kernel.mmu().estatisticas();
    };

    const EstatisticasMemoria j02Fifo = rodarIsolado("tests/jobs/job02_mem_localidade.txt", 6, "fifo");
    const EstatisticasMemoria j02Lru  = rodarIsolado("tests/jobs/job02_mem_localidade.txt", 6, "lru");
    assert(j02Fifo.substituicoes > 0 && j02Lru.substituicoes > 0);
    assert(j02Lru.faltasPagina < j02Fifo.faltasPagina);

    // A fase 2 do job10 usa 7 paginas ativas; com 7 frames o LRU descarta a fase 1 e mantem a pag 3.
    const EstatisticasMemoria j10Fifo = rodarIsolado("tests/jobs/job10_mem_duas_fases.txt", 7, "fifo");
    const EstatisticasMemoria j10Lru  = rodarIsolado("tests/jobs/job10_mem_duas_fases.txt", 7, "lru");
    assert(j10Fifo.substituicoes > 0 && j10Lru.substituicoes > 0);
    assert(j10Lru.faltasPagina < j10Fifo.faltasPagina);

    const EstatisticasMemoria j06Lru = rodarIsolado("tests/jobs/job06_mem_escritas_espalhadas.txt", 6, "lru");
    assert(j06Lru.gravacoesDisco > 0);

    auto rodarLote = [](const string& politicaMem, uint32_t frames) {
        ConfigKernel cfg;
        cfg.numNucleos            = 4;
        cfg.politicaEscalonamento = "rr";
        cfg.preemptivo            = true;
        cfg.quantum               = 5;
        cfg.numFrames             = frames;
        cfg.politicaMemoria       = politicaMem;
        Kernel kernel(cfg);
        assert(kernel.carregarLote(caminhosDoLote()) == CARGA_TRABALHO.size());
        kernel.executar();
        return kernel.mmu().estatisticas();
    };

    const EstatisticasMemoria loteFifo32 = rodarLote("fifo", 32);
    const EstatisticasMemoria loteLru32  = rodarLote("lru", 32);
    assert(loteFifo32.substituicoes > 0 && loteLru32.substituicoes > 0);
    assert(loteFifo32.gravacoesDisco > 0 && loteLru32.gravacoesDisco > 0);

    const EstatisticasMemoria loteFifo16 = rodarLote("fifo", 16);
    const EstatisticasMemoria loteLru16  = rodarLote("lru", 16);
    assert(loteLru16.faltasPagina < loteFifo16.faltasPagina);

    cout << "OK: FIFO vs LRU (job02/6f: " << j02Fifo.faltasPagina << " vs " << j02Lru.faltasPagina
         << "; job10/7f: " << j10Fifo.faltasPagina << " vs " << j10Lru.faltasPagina
         << "; lote 4c/16f: " << loteFifo16.faltasPagina << " vs " << loteLru16.faltasPagina
         << "; lote 4c/32f: " << loteFifo32.faltasPagina << " vs " << loteLru32.faltasPagina << ")\n";
}

int main() {
    const vector<PerfilJob> perfis = testeCargaEExecucaoIsolada();
    testeCombinacoesMulticore(perfis);
    testeSubstituicaoFifoVsLru();
    imprimirResumo(perfis);
    cout << "\nTodos os testes da carga de trabalho passaram.\n";
    return 0;
}
