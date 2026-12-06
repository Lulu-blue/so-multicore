#include "../src/kernel/kernel.hpp"
#include "../src/cpu/cpu.hpp"
#include "../src/memory.hpp"
#include "../loader/parser.hpp"
#include "../loader/ram_loader.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace std;

struct ResultadoBaseline {
    array<uint16_t, RegisterBank::NUM_REGISTERS> registradores{};
    uint16_t dado0C = 0;
    uint16_t dado0F = 0;
};

// Executa um job pelo caminho físico original do baseline (RAM + OS_RESERVED_MEM)
ResultadoBaseline executarNoBaseline(const string& caminho) {
    JobData job;
    bool ok = JobParser::carregarArquivo(caminho, job);
    assert(ok);

    CPU cpu;
    cpu.reset();
    cpu.setPC(OS_RESERVED_MEM);
    for (uint32_t endereco = 0; endereco < TAM_ESPACO_LOGICO; ++endereco) {
        RAM[OS_RESERVED_MEM + endereco] = 0;
    }
    bool carregado = RAMLoader::carregarNaRAM(job, RAM, TAM_RAM);
    assert(carregado);

    while (!cpu.isHalted()) {
        cpu.step();
    }

    ResultadoBaseline res;
    const vector<uint16_t> copiaRegs = cpu.getRegisterBank().getRegistersSnapshot();
    for (size_t i = 0; i < RegisterBank::NUM_REGISTERS; ++i) {
        res.registradores[i] = copiaRegs[i];
    }
    res.dado0C = RAM[OS_RESERVED_MEM + 0x0C];
    res.dado0F = RAM[OS_RESERVED_MEM + 0x0F];
    return res;
}

void verificarInvarianteNucleos(const Kernel& kernel) {
    const uint64_t total = static_cast<uint64_t>(kernel.tempoTotal());
    for (const Core& core : kernel.nucleos()) {
        const EstatisticasNucleo& s = core.estatisticas();
        assert(s.ciclosOcupado + s.ciclosTroca + s.ciclosOcioso == total);
    }
}

void testeReproducaoBaseline() {
    const vector<string> jobs = {
        "tests/job1_soma.txt",
        "tests/job2_vetor.txt",
        "tests/job3_loop.txt"
    };

    vector<ResultadoBaseline> esperado;
    for (const string& caminho : jobs) {
        esperado.push_back(executarNoBaseline(caminho));
    }

    ConfigKernel cfg;
    cfg.numNucleos            = 1;
    cfg.politicaEscalonamento = "fcfs";
    cfg.preemptivo            = false;
    cfg.quantum               = 0;
    cfg.numFrames             = 32;
    cfg.politicaMemoria       = "lru";

    Kernel kernel(cfg);
    assert(kernel.carregarLote(jobs) == 3);
    kernel.executar();

    assert(kernel.errosExecucao().empty());
    assert(kernel.mmu().framesLivres() == cfg.numFrames);
    verificarInvarianteNucleos(kernel);

    const deque<PCB>& procs = kernel.processos();
    assert(procs.size() == 3);
    for (size_t i = 0; i < 3; ++i) {
        assert(procs[i].pid == static_cast<int>(i) + 1);
        assert(procs[i].estado == EstadoProcesso::FINALIZADO);
        assert(procs[i].fim != TEMPO_INDEFINIDO);
        assert(procs[i].despachos == 1 && procs[i].trocasContexto == 0);
        assert(procs[i].contexto.R == esperado[i].registradores);
        assert(procs[i].imagemDisco[0x0C] == esperado[i].dado0C);
        assert(procs[i].imagemDisco[0x0F] == esperado[i].dado0F);
    }

    assert(procs[0].contexto.R[2] == 0x000C && procs[0].imagemDisco[0x0C] == 0x000C);
    assert(procs[1].contexto.R[2] == 0x000C && procs[1].imagemDisco[0x0F] == 0x000C);
    assert(procs[2].contexto.R[3] == 0 && procs[2].imagemDisco[0x0C] == 0);
    cout << "OK: --cores 1 --sched fcfs --mode np reproduz registradores e memoria do baseline\n";
}

void testeDeterminismo() {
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

    Kernel k1(cfg);
    assert(k1.carregarLote(jobs) == 4);
    k1.executar();

    Kernel k2(cfg);
    assert(k2.carregarLote(jobs) == 4);
    k2.executar();

    assert(k1.tempoTotal() == k2.tempoTotal());
    assert(k1.processos().size() == k2.processos().size());
    for (size_t i = 0; i < k1.processos().size(); ++i) {
        const PCB& a = k1.processos()[i];
        const PCB& b = k2.processos()[i];
        assert(a.pid == b.pid && a.estado == b.estado);
        assert(a.inicio == b.inicio && a.fim == b.fim);
        assert(a.ciclosExecutando == b.ciclosExecutando);
        assert(a.instrucoesExecutadas == b.instrucoesExecutadas);
        assert(a.despachos == b.despachos && a.trocasContexto == b.trocasContexto);
        assert(a.faltasPagina == b.faltasPagina && a.ultimoNucleo == b.ultimoNucleo);
        assert(a.contexto.R == b.contexto.R && a.contexto.PC == b.contexto.PC);
    }

    for (size_t i = 0; i < k1.nucleos().size(); ++i) {
        const EstatisticasNucleo& s1 = k1.nucleos()[i].estatisticas();
        const EstatisticasNucleo& s2 = k2.nucleos()[i].estatisticas();
        assert(s1.ciclosOcupado == s2.ciclosOcupado);
        assert(s1.ciclosTroca == s2.ciclosTroca);
        assert(s1.ciclosOcioso == s2.ciclosOcioso);
        assert(s1.instrucoes == s2.instrucoes);
        assert(s1.despachos == s2.despachos);
    }

    const EstatisticasMemoria& m1 = k1.mmu().estatisticas();
    const EstatisticasMemoria& m2 = k2.mmu().estatisticas();
    assert(m1.acessos == m2.acessos && m1.faltasPagina == m2.faltasPagina);
    assert(m1.substituicoes == m2.substituicoes && m1.gravacoesDisco == m2.gravacoesDisco);
    assert(k1.mmu().framesLivres() == cfg.numFrames);
    verificarInvarianteNucleos(k1);
    cout << "OK: duas execucoes identicas produzem exatamente o mesmo resultado\n";
}

void testeMaisNucleosQueProcessos() {
    const vector<string> jobs = {
        "tests/job1_soma.txt",
        "tests/job3_loop.txt"
    };

    // 4 núcleos para apenas 2 processos no modo não preemptivo
    ConfigKernel cfg;
    cfg.numNucleos            = 4;
    cfg.politicaEscalonamento = "fcfs";
    cfg.preemptivo            = false;
    cfg.numFrames             = 16;
    cfg.politicaMemoria       = "fifo";

    Kernel kNp(cfg);
    assert(kNp.carregarLote(jobs) == 2);
    kNp.executar();

    assert(kNp.processos()[0].estado == EstadoProcesso::FINALIZADO);
    assert(kNp.processos()[1].estado == EstadoProcesso::FINALIZADO);
    assert(kNp.processos()[0].despachos == 1 && kNp.processos()[1].despachos == 1);
    assert(kNp.processos()[0].ultimoNucleo == 0);
    assert(kNp.processos()[1].ultimoNucleo == 1);

    // Núcleos 2 e 3 nunca recebem processo algum e ficam 100% ociosos
    assert(kNp.nucleos()[2].estatisticas().despachos == 0);
    assert(kNp.nucleos()[2].estatisticas().instrucoes == 0);
    assert(kNp.nucleos()[2].estatisticas().ciclosOcioso ==
           static_cast<uint64_t>(kNp.tempoTotal()));
    assert(kNp.nucleos()[3].estatisticas().despachos == 0);
    assert(kNp.nucleos()[3].estatisticas().ciclosOcioso ==
           static_cast<uint64_t>(kNp.tempoTotal()));
    verificarInvarianteNucleos(kNp);

    cfg.politicaEscalonamento = "rr";
    cfg.preemptivo            = true;
    cfg.quantum               = 3;

    Kernel kP(cfg);
    assert(kP.carregarLote(jobs) == 2);
    kP.executar();

    uint64_t totalInstNucleos = 0, totalCiclosNucleos = 0;
    for (const Core& core : kP.nucleos()) {
        totalInstNucleos   += core.estatisticas().instrucoes;
        totalCiclosNucleos += core.estatisticas().ciclosOcupado;
    }
    uint64_t totalInstProcs = 0, totalCiclosProcs = 0;
    for (const PCB& p : kP.processos()) {
        assert(p.estado == EstadoProcesso::FINALIZADO);
        totalInstProcs   += p.instrucoesExecutadas;
        totalCiclosProcs += p.ciclosExecutando;
    }
    assert(totalInstNucleos == totalInstProcs);
    assert(totalCiclosNucleos == totalCiclosProcs);
    assert(kP.processos()[0].contexto.R[2] == 0x000C);
    assert(kP.processos()[1].contexto.R[3] == 0);
    assert(kP.mmu().framesLivres() == cfg.numFrames);
    verificarInvarianteNucleos(kP);
    cout << "OK: com mais nucleos que processos, nenhum processo roda em dois nucleos e extras ficam ociosos\n";
}

void testeAbortoIsoladoELiberacaoFrames() {
    ConfigKernel cfg;
    cfg.numNucleos             = 2;
    cfg.politicaEscalonamento  = "rr";
    cfg.preemptivo             = true;
    cfg.quantum                = 4;
    cfg.numFrames              = 4;
    cfg.politicaMemoria        = "lru";
    cfg.limiteInstrucoesPorJob = 50;

    Kernel kernel(cfg);

    assert(kernel.carregarLote({"tests/job1_soma.txt"}) == 1);

    // Opcode 0x9 não existe na ISA
    JobData jobOpcodeInvalido;
    jobOpcodeInvalido.nomeArquivo   = "job_opcode_invalido";
    jobOpcodeInvalido.instrucoes    = {0x9000};
    jobOpcodeInvalido.burstEstimado = 1;
    string erro;
    assert(kernel.adicionarJob(jobOpcodeInvalido, erro));

    // Salto para o último endereço lógico (0x0FFF) com ADD lá; na instrução
    // seguinte o PC avança para 0x1000 (fora do espaço de 12 bits)
    JobData jobForaEspaco;
    jobForaEspaco.nomeArquivo      = "job_fora_espaco";
    jobForaEspaco.instrucoes       = {0x8FFF};
    jobForaEspaco.variaveis.push_back({0x0FFF, 0x2000}); // ADD R0, R0, R0
    jobForaEspaco.burstEstimado    = 2;
    assert(kernel.adicionarJob(jobForaEspaco, erro));

    // Laço infinito sem HALT (JUMP 0)
    JobData jobLacoInfinito;
    jobLacoInfinito.nomeArquivo   = "job_laco_infinito";
    jobLacoInfinito.instrucoes    = {0x8000};
    jobLacoInfinito.burstEstimado = 10;
    assert(kernel.adicionarJob(jobLacoInfinito, erro));

    assert(kernel.carregarLote({"tests/job2_vetor.txt"}) == 1);

    kernel.executar();

    const deque<PCB>& procs = kernel.processos();
    assert(procs.size() == 5);
    assert(procs[0].estado == EstadoProcesso::FINALIZADO);
    assert(procs[0].contexto.R[2] == 0x000C && procs[0].imagemDisco[0x0C] == 0x000C);

    assert(procs[1].estado == EstadoProcesso::ABORTADO && procs[1].fim != TEMPO_INDEFINIDO);
    // Opcode inválido paga a busca: 1 falta de página (50) + 1 acesso à RAM
    assert(procs[1].ciclosExecutando == 51 && procs[1].instrucoesExecutadas == 0);
    assert(procs[2].estado == EstadoProcesso::ABORTADO && procs[2].fim != TEMPO_INDEFINIDO);
    assert(procs[3].estado == EstadoProcesso::ABORTADO && procs[3].fim != TEMPO_INDEFINIDO);
    assert(procs[3].instrucoesExecutadas == cfg.limiteInstrucoesPorJob);

    assert(procs[4].estado == EstadoProcesso::FINALIZADO);
    assert(procs[4].contexto.R[2] == 0x000C && procs[4].imagemDisco[0x0F] == 0x000C);

    assert(kernel.errosExecucao().size() == 3);
    assert(kernel.mmu().framesLivres() == cfg.numFrames);
    verificarInvarianteNucleos(kernel);
    cout << "OK: jobs com erro sao abortados isoladamente sem derrubar o lote e devolvem frames a MMU\n";
}

void testeAdmissaoFechadaEValidacoes() {
    auto esperarInvalido = [](const ConfigKernel& cfg) {
        bool lancou = false;
        try { Kernel k(cfg); } catch (const invalid_argument&) { lancou = true; }
        assert(lancou);
    };

    ConfigKernel ruim;
    ruim.numNucleos = 0;
    esperarInvalido(ruim);
    ruim.numNucleos = MAX_NUCLEOS + 1;
    esperarInvalido(ruim);

    ruim = ConfigKernel{};
    ruim.preemptivo = true;
    ruim.quantum    = 0;
    esperarInvalido(ruim);

    ruim = ConfigKernel{};
    ruim.politicaEscalonamento = "inexistente";
    esperarInvalido(ruim);

    ruim = ConfigKernel{};
    ruim.politicaMemoria = "inexistente";
    esperarInvalido(ruim);

    // Arquivo ausente é ignorado sem derrubar o lote; admissão após executar() é proibida (RF-02)
    ConfigKernel okCfg;
    Kernel kernel(okCfg);
    vector<string> errosCarga;
    assert(kernel.carregarLote({"tests/nao_existe.txt", "tests/job1_soma.txt"}, &errosCarga) == 1);
    assert(errosCarga.size() == 1);
    kernel.executar();

    bool bloqueou = false;
    try {
        kernel.carregarLote({"tests/job2_vetor.txt"});
    } catch (const logic_error&) {
        bloqueou = true;
    }
    assert(bloqueou);
    cout << "OK: configuracoes invalidas rejeitadas e admissao bloqueada apos inicio do lote\n";
}

int main() {
    testeReproducaoBaseline();
    testeDeterminismo();
    testeMaisNucleosQueProcessos();
    testeAbortoIsoladoELiberacaoFrames();
    testeAdmissaoFechadaEValidacoes();
    cout << "\nTodos os testes do kernel passaram.\n";
    return 0;
}

