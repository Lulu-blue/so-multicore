#include "../src/sched/escalonador.hpp"
#include "../src/core/core.hpp"
#include "../loader/parser.hpp"
#include <cassert>
#include <iostream>
#include <stdexcept>
#include <vector>

using namespace std;

PCB processo(int pid, uint32_t burst, int prioridade) {
    JobData job;
    job.instrucoes = {0xF000};
    job.burstEstimado = burst;
    job.prioridade = prioridade;
    PCB p;
    string erro;
    criarPCB(job, pid, p, erro);
    return p;
}

vector<int> ordemDeSaida(Escalonador& esc) {
    vector<int> ordem;
    while (PCB* p = esc.proximo()) ordem.push_back(p->pid);
    return ordem;
}

// Lote usado nos testes com núcleo:
//   PID 1 job3_loop      burst 9   prio 5   (17 instrucoes executadas)
//   PID 2 job_diretivas  burst 40  prio 2   (4)
//   PID 3 job1_soma      burst 5   prio 5   (5)
//   PID 4 job2_vetor     burst 6   prio 5   (6)
vector<PCB> loteDeTeste() {
    const vector<string> arquivos = {"tests/job3_loop.txt", "tests/fixtures/job_diretivas.txt",
                                     "tests/job1_soma.txt", "tests/job2_vetor.txt"};
    vector<PCB> lote(arquivos.size());
    for (size_t i = 0; i < arquivos.size(); ++i) {
        JobData job;
        bool lido = JobParser::carregarArquivo(arquivos[i], job);
        assert(lido);
        string erro;
        bool criado = criarPCB(job, static_cast<int>(i) + 1, lote[i], erro);
        assert(criado);
    }
    return lote;
}

struct Ordem {
    vector<int> inicio;
    vector<int> fim;
};

// Um núcleo puxando da fila de prontos (o laço do kernel em miniatura)
Ordem executar(const string& politica, uint32_t quantum, vector<PCB>& lote) {
    MMU mmu(16, criarPolitica("lru"));
    Core nucleo(0, mmu);
    auto esc = criarEscalonador(politica);
    for (PCB& p : lote) esc->adicionar(p);

    Ordem ordem;
    int64_t t = 0;
    while (!esc->vazio() || !nucleo.ocioso()) {
        if (nucleo.ocioso()) {
            PCB* p = esc->proximo();
            if (p->despachos == 0) ordem.inicio.push_back(p->pid);
            t += nucleo.despachar(*p, quantum, t);
        }
        t += nucleo.executarInstrucao();
        if (nucleo.processoTerminou()) {
            ordem.fim.push_back(nucleo.retirarProcesso(t)->pid);
        } else if (nucleo.quantumEsgotado()) {
            esc->adicionar(*nucleo.retirarProcesso(t));
        }
    }
    return ordem;
}

void testeFilaVazia() {
    EscalonadorFCFS esc;
    assert(esc.vazio() && esc.tamanho() == 0);
    assert(esc.proximo() == nullptr);
    cout << "OK: fila vazia devolve nullptr\n";
}

void testeOrdemDeCadaPolitica() {
    // Inseridos fora da ordem de PID para provar que a chave manda
    PCB a = processo(3, 5, 5), b = processo(1, 9, 5), c = processo(4, 6, 1), d = processo(2, 40, 2);

    EscalonadorFCFS fcfs;
    EscalonadorSJN sjn;
    EscalonadorPrioridade prio;
    EscalonadorRR rr;
    Escalonador* todos[] = {&fcfs, &sjn, &prio, &rr};
    for (Escalonador* esc : todos) {
        for (PCB* p : {&a, &b, &c, &d}) esc->adicionar(*p);
    }

    assert(ordemDeSaida(fcfs) == vector<int>({1, 2, 3, 4}));
    assert(ordemDeSaida(sjn)  == vector<int>({3, 4, 1, 2}));
    assert(ordemDeSaida(prio) == vector<int>({4, 2, 1, 3}));
    assert(ordemDeSaida(rr)   == vector<int>({3, 1, 4, 2}));
    cout << "OK: FCFS por chegada, SJN por burst, PRIO por prioridade, RR por entrada na fila\n";
}

void testeDesempatePorPid() {
    PCB a = processo(7, 10, 3), b = processo(2, 10, 3), c = processo(5, 10, 3);
    EscalonadorSJN sjn;
    EscalonadorPrioridade prio;
    for (PCB* p : {&a, &b, &c}) {
        sjn.adicionar(*p);
        prio.adicionar(*p);
    }
    assert(ordemDeSaida(sjn)  == vector<int>({2, 5, 7}));
    assert(ordemDeSaida(prio) == vector<int>({2, 5, 7}));
    cout << "OK: empate de burst ou prioridade resolvido pelo menor PID\n";
}

void testeEstadoEProtecao() {
    EscalonadorRR rr;
    PCB p = processo(1, 1, 1);
    rr.adicionar(p);
    assert(p.estado == EstadoProcesso::PRONTO && rr.tamanho() == 1);

    PCB fim = processo(2, 1, 1);
    fim.estado = EstadoProcesso::FINALIZADO;
    bool lancou = false;
    try { rr.adicionar(fim); } catch (const logic_error&) { lancou = true; }
    assert(lancou);

    assert(criarEscalonador("fcfs") && criarEscalonador("sjn") &&
           criarEscalonador("rr") && criarEscalonador("prio"));
    assert(string(criarEscalonador("prio")->nome()) == "PRIO");
    assert(criarEscalonador("srtf") == nullptr);
    cout << "OK: adicionar marca PRONTO, recusa processo finalizado; fabrica conhece as 4 politicas\n";
}

void testeNaoPreemptivoComNucleo() {
    vector<PCB> lote = loteDeTeste();
    Ordem fcfs = executar("fcfs", 0, lote);
    assert(fcfs.inicio == vector<int>({1, 2, 3, 4}) && fcfs.fim == fcfs.inicio);
    for (const PCB& p : lote) assert(p.despachos == 1 && p.trocasContexto == 0);

    lote = loteDeTeste();
    assert(executar("sjn", 0, lote).inicio == vector<int>({3, 4, 1, 2}));

    lote = loteDeTeste();
    assert(executar("prio", 0, lote).inicio == vector<int>({2, 1, 3, 4}));

    lote = loteDeTeste();
    assert(executar("rr", 0, lote).fim == vector<int>({1, 2, 3, 4})); // sem quantum = FCFS
    cout << "OK: nao preemptivo com 1 nucleo inicia na ordem de cada politica, 1 despacho por processo\n";
}

void testePreemptivoComNucleo() {
    // RR com quantum 3: todos comecam na ordem da fila e os curtos terminam antes
    vector<PCB> lote = loteDeTeste();
    Ordem rr = executar("rr", 3, lote);
    assert(rr.inicio == vector<int>({1, 2, 3, 4}));
    assert(rr.fim == vector<int>({2, 3, 4, 1}));
    assert(lote[0].despachos == 6 && lote[0].trocasContexto == 5); // 17 instrucoes / 3
    assert(lote[0].contexto.R[3] == 0 && lote[2].contexto.R[2] == 0x000C);

    // FCFS com quantum: o processo preemptado volta para a frente (chegou antes)
    lote = loteDeTeste();
    Ordem fcfs = executar("fcfs", 3, lote);
    assert(fcfs.fim == vector<int>({1, 2, 3, 4}));
    assert(lote[0].despachos == 6);

    // Prioridade com quantum: P2 (prio 2) termina primeiro, depois o desempate por PID
    lote = loteDeTeste();
    assert(executar("prio", 3, lote).fim == vector<int>({2, 1, 3, 4}));
    cout << "OK: preemptivo -> RR faz rodizio; FCFS e PRIO mantem a ordem e pagam as trocas\n";
}

int main() {
    testeFilaVazia();
    testeOrdemDeCadaPolitica();
    testeDesempatePorPid();
    testeEstadoEProtecao();
    testeNaoPreemptivoComNucleo();
    testePreemptivoComNucleo();
    cout << "\nTodos os testes dos escalonadores passaram.\n";
    return 0;
}
