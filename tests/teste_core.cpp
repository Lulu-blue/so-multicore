#include "../src/core/core.hpp"
#include "../loader/parser.hpp"
#include <cassert>
#include <iostream>
#include <stdexcept>

using namespace std;

PCB carregarPCB(const string& caminho, int pid) {
    JobData job;
    bool lido = JobParser::carregarArquivo(caminho, job);
    assert(lido);
    PCB p;
    string erro;
    bool criado = criarPCB(job, pid, p, erro);
    assert(criado);
    return p;
}

// Executa uma instrução e, se o processo acabou ou o quantum esgotou,
// devolve o processo (como o kernel faz no laço principal)
void passo(Core& c, int64_t& t) {
    t += c.executarInstrucao();
    if (c.processoTerminou() || c.quantumEsgotado()) c.retirarProcesso(t);
}

PCB rodarDireto(const string& caminho) {
    MMU mmu(4, criarPolitica("lru"));
    Core c(0, mmu);
    PCB p = carregarPCB(caminho, 1);
    int64_t t = 0;
    t += c.despachar(p, 0, t);
    while (!c.ocioso()) passo(c, t);
    return p;
}

void testeDespacho() {
    MMU mmu(4, criarPolitica("fifo"));
    Core c(3, mmu);
    PCB p = carregarPCB("tests/job1_soma.txt", 1);

    assert(c.ocioso());
    assert(c.despachar(p, 0, 100) == CICLOS_TROCA_CONTEXTO);
    assert(!c.ocioso() && c.processoAtual() == &p);
    assert(p.estado == EstadoProcesso::EXECUTANDO);
    assert(p.inicio == 100 && p.despachos == 1 && p.ultimoNucleo == 3);
    assert(c.estatisticas().ciclosTroca == CICLOS_TROCA_CONTEXTO);
    cout << "OK: despacho carrega o processo e custa " << CICLOS_TROCA_CONTEXTO << " ciclos\n";
}

void testeExecucaoCompleta() {
    MMU mmu(4, criarPolitica("fifo"));
    Core c(0, mmu);
    PCB p = carregarPCB("tests/job1_soma.txt", 1);
    int64_t t = 0;
    t += c.despachar(p, 0, t);
    while (!c.ocioso()) passo(c, t);

    assert(p.estado == EstadoProcesso::FINALIZADO && p.fim == t);
    assert(p.contexto.R[2] == 0x000C && p.contexto.PC == 5);
    assert(p.imagemDisco[0x0C] == 0x000C);
    assert(p.instrucoesExecutadas == 5 && c.estatisticas().instrucoes == 5);
    assert(p.ciclosExecutando == c.estatisticas().ciclosOcupado);
    assert(p.trocasContexto == 0);
    assert(mmu.framesLivres() == 4);
    cout << "OK: job executado ate o HALT, finalizado e frames devolvidos\n";
}

void testeQuantum() {
    MMU mmu(4, criarPolitica("fifo"));
    Core c(0, mmu);
    PCB p = carregarPCB("tests/job3_loop.txt", 1);
    int64_t t = 0;
    c.despachar(p, 2, t);
    c.executarInstrucao();
    assert(!c.quantumEsgotado());
    c.executarInstrucao();
    assert(c.quantumEsgotado());

    assert(c.retirarProcesso(t) == &p);
    assert(c.ocioso());
    assert(p.estado == EstadoProcesso::PRONTO && p.trocasContexto == 1);
    assert(p.contexto.PC == 2 && p.contexto.R[0] == 0 && p.contexto.R[1] == 1);

    c.despachar(p, 0, t);
    assert(!c.quantumEsgotado()); // quantum 0 = sem limite
    cout << "OK: quantum conta instrucoes e a preempcao devolve o processo a PRONTO\n";
}

void testeMigracaoEntreNucleos() {
    PCB referencia = rodarDireto("tests/job3_loop.txt");

    // job3 alterna entre os dois nucleos a cada 3 instrucoes, enquanto o
    // job2 usa o outro nucleo e "suja" os registradores daquela CPU
    MMU mmu(4, criarPolitica("lru"));
    Core c0(0, mmu), c1(1, mmu);
    Core* nucleos[2] = {&c0, &c1};
    PCB j3 = carregarPCB("tests/job3_loop.txt", 1);
    PCB j2 = carregarPCB("tests/job2_vetor.txt", 2);
    bool usouNucleo[2] = {false, false};
    int64_t t = 0;

    for (int rodada = 0; !j3.terminou(); ++rodada) {
        assert(rodada < 20);
        Core& a = *nucleos[rodada % 2];
        Core& b = *nucleos[(rodada + 1) % 2];
        t += a.despachar(j3, 3, t);
        usouNucleo[a.id()] = true;
        if (!j2.terminou()) t += b.despachar(j2, 3, t);

        while (!a.ocioso()) {
            passo(a, t);
            if (!b.ocioso()) passo(b, t);
        }
        if (!b.ocioso()) b.retirarProcesso(t);
    }

    assert(usouNucleo[0] && usouNucleo[1]);
    assert(j3.despachos == 6 && j3.trocasContexto == 5); // 17 instrucoes / quantum 3
    assert(j3.contexto.R == referencia.contexto.R);
    assert(j3.contexto.PC == referencia.contexto.PC);
    assert(j3.imagemDisco[0x0C] == referencia.imagemDisco[0x0C]);
    assert(j3.instrucoesExecutadas == referencia.instrucoesExecutadas);
    assert(j3.ciclosExecutando == referencia.ciclosExecutando);
    cout << "OK: processo interrompido e retomado em outro nucleo termina igual a execucao direta\n";
}

void testeDoisNucleosMemoriaCompartilhada() {
    PCB refJ1 = rodarDireto("tests/job1_soma.txt");
    PCB refJd = rodarDireto("tests/fixtures/job_diretivas.txt");

    MMU mmu(2, criarPolitica("fifo")); // 2 frames para 3 paginas: forca substituicao
    Core c0(0, mmu), c1(1, mmu);
    PCB j1 = carregarPCB("tests/job1_soma.txt", 1);
    PCB jd = carregarPCB("tests/fixtures/job_diretivas.txt", 2);
    int64_t t = 0;
    t += c0.despachar(j1, 0, t);
    t += c1.despachar(jd, 0, t);
    while (!c0.ocioso() || !c1.ocioso()) {
        if (!c0.ocioso()) passo(c0, t);
        if (!c1.ocioso()) passo(c1, t);
    }

    assert(mmu.estatisticas().substituicoes > 0);
    assert(j1.contexto.R == refJ1.contexto.R && j1.imagemDisco[0x0C] == 0x000C);
    assert(jd.contexto.R == refJd.contexto.R && jd.contexto.R[2] == 12);
    assert(mmu.framesLivres() == 2);
    cout << "OK: dois nucleos na mesma memoria, com substituicao, chegam aos resultados corretos\n";
}

void testeOciosidadeEErros() {
    MMU mmu(4, criarPolitica("fifo"));
    Core c(0, mmu);
    c.registrarOcioso(7);
    assert(c.estatisticas().ciclosOcioso == 7);
    assert(c.retirarProcesso(0) == nullptr);

    bool lancou = false;
    try { c.executarInstrucao(); } catch (const logic_error&) { lancou = true; }
    assert(lancou);

    PCB p = carregarPCB("tests/job1_soma.txt", 1);
    PCB q = carregarPCB("tests/job2_vetor.txt", 2);
    c.despachar(p, 0, 0);
    lancou = false;
    try { c.despachar(q, 0, 0); } catch (const logic_error&) { lancou = true; }
    assert(lancou);

    Core outro(1, mmu);
    lancou = false;
    try { outro.despachar(p, 0, 0); } catch (const logic_error&) { lancou = true; }
    assert(lancou); // p ja esta executando no nucleo 0

    int64_t t = 0;
    while (!c.ocioso()) passo(c, t);
    lancou = false;
    try { c.despachar(p, 0, 0); } catch (const logic_error&) { lancou = true; }
    assert(lancou);
    cout << "OK: ociosidade contada; nucleo ocupado, processo em outro nucleo ou finalizado e rejeitado\n";
}

int main() {
    testeDespacho();
    testeExecucaoCompleta();
    testeQuantum();
    testeMigracaoEntreNucleos();
    testeDoisNucleosMemoriaCompartilhada();
    testeOciosidadeEErros();
    cout << "\nTodos os testes do nucleo passaram.\n";
    return 0;
}
