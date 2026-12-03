#include "../src/memory/mmu.hpp"
#include "../src/cpu/cpu.hpp"
#include "../loader/parser.hpp"
#include <cassert>
#include <iostream>
#include <stdexcept>
#include <vector>

using namespace std;

PCB processoVazio(int pid) {
    JobData job;
    job.instrucoes = {0xF000};
    PCB p;
    string erro;
    criarPCB(job, pid, p, erro);
    return p;
}

uint64_t contarFaltas(const string& politica, uint32_t frames, const vector<uint16_t>& paginas) {
    MMU mmu(frames, criarPolitica(politica));
    PCB p = processoVazio(1);
    uint32_t ciclos = 0;
    for (uint16_t pag : paginas) mmu.ler(p, pag * TAM_PAGINA, ciclos);
    return mmu.estatisticas().faltasPagina;
}

struct Execucao {
    PCB pcb;
    EstatisticasMemoria stats;
    uint64_t ciclos = 0;
};

// Roda um job inteiro na CPU em modo paginado
Execucao executarPaginado(const string& caminho, uint32_t frames, const string& politica) {
    JobData job;
    bool lido = JobParser::carregarArquivo(caminho, job);
    assert(lido);

    Execucao ex;
    string erro;
    bool criado = criarPCB(job, 1, ex.pcb, erro);
    assert(criado);

    MMU mmu(frames, criarPolitica(politica));
    CPU cpu;
    cpu.getRegisterBank().setContext(ex.pcb.contexto);
    cpu.getControlUnit().usarMemoriaVirtual(&mmu, &ex.pcb);

    for (int passos = 0; !cpu.isHalted(); ++passos) {
        assert(passos < 10000);
        cpu.step();
        ex.ciclos += cpu.getControlUnit().ciclosUltimoPasso();
    }

    ex.pcb.contexto = cpu.getRegisterBank().getContext();
    mmu.liberarProcesso(ex.pcb);
    ex.stats = mmu.estatisticas();
    return ex;
}

void testeTraducao() {
    MMU mmu(4, criarPolitica("fifo"));
    PCB p = processoVazio(1);
    uint32_t ciclos = 0;

    uint16_t fisico = mmu.traduzir(p, 0x0A7, ciclos);
    assert(ciclos == CICLOS_ACESSO_DISCO + CICLOS_ACESSO_RAM);
    assert(p.tabelaPaginas[0x0A].presente && p.tabelaPaginas[0x0A].frame == 0);
    assert(fisico == OS_RESERVED_MEM + 0 * TAM_PAGINA + 0x7);

    ciclos = 0;
    assert(mmu.traduzir(p, 0x0A3, ciclos) == OS_RESERVED_MEM + 0x3);
    assert(ciclos == CICLOS_ACESSO_RAM);

    ciclos = 0;
    assert(mmu.traduzir(p, 0x023, ciclos) == OS_RESERVED_MEM + 1 * TAM_PAGINA + 0x3);
    assert(mmu.estatisticas().faltasPagina == 2 && p.faltasPagina == 2);
    cout << "OK: endereco logico -> frame * 16 + deslocamento, falta custa 50 ciclos\n";
}

void testeCargaDaImagem() {
    MMU mmu(2, criarPolitica("fifo"));
    PCB p = processoVazio(1);
    p.imagemDisco[0x35] = 0xABCD;
    uint32_t ciclos = 0;
    assert(mmu.ler(p, 0x35, ciclos) == 0xABCD);
    cout << "OK: pagina copiada da imagem em disco na falta\n";
}

void testeFifoLruSilberschatz() {
    vector<uint16_t> refs = {7, 0, 1, 2, 0, 3, 0, 4, 2, 3, 0, 3, 2, 1, 2, 0, 1, 7, 0, 1};
    assert(contarFaltas("fifo", 3, refs) == 15);
    assert(contarFaltas("lru", 3, refs) == 12);
    cout << "OK: sequencia do Silberschatz com 3 frames -> FIFO 15 faltas, LRU 12\n";
}

void testeAnomaliaBelady() {
    vector<uint16_t> refs = {1, 2, 3, 4, 1, 2, 5, 1, 2, 3, 4, 5};
    assert(contarFaltas("fifo", 3, refs) == 9);
    assert(contarFaltas("fifo", 4, refs) == 10); // mais frames, mais faltas
    assert(contarFaltas("lru", 3, refs) == 10);
    assert(contarFaltas("lru", 4, refs) == 8);
    cout << "OK: anomalia de Belady aparece no FIFO e nao no LRU\n";
}

void testeGravacaoNoDisco() {
    MMU mmu(1, criarPolitica("fifo"));
    PCB p = processoVazio(1);
    uint32_t ciclos = 0;

    mmu.escrever(p, 0x05, 0x1234, ciclos);
    assert(p.tabelaPaginas[0].modificada);
    assert(p.imagemDisco[0x05] == 0); // ainda so na RAM

    ciclos = 0;
    mmu.ler(p, 0x15, ciclos); // pagina 1 expulsa a pagina 0, que esta modificada
    assert(ciclos == 2 * CICLOS_ACESSO_DISCO + CICLOS_ACESSO_RAM);
    assert(p.imagemDisco[0x05] == 0x1234);
    assert(mmu.estatisticas().gravacoesDisco == 1);

    ciclos = 0;
    mmu.ler(p, 0x25, ciclos); // pagina 1 nao foi modificada: sem gravacao
    assert(ciclos == CICLOS_ACESSO_DISCO + CICLOS_ACESSO_RAM);
    assert(mmu.ler(p, 0x05, ciclos) == 0x1234);
    assert(mmu.estatisticas().gravacoesDisco == 1);
    cout << "OK: pagina modificada volta para o disco ao ser expulsa\n";
}

void testeMemoriaCompartilhada() {
    MMU mmu(2, criarPolitica("fifo"));
    PCB p1 = processoVazio(1);
    PCB p2 = processoVazio(2);
    uint32_t ciclos = 0;

    mmu.escrever(p1, 0x05, 111, ciclos);
    mmu.escrever(p2, 0x05, 222, ciclos);
    assert(mmu.ler(p1, 0x05, ciclos) == 111);
    assert(mmu.ler(p2, 0x05, ciclos) == 222);
    assert(mmu.framesLivres() == 0);

    mmu.ler(p1, 0x10, ciclos); // FIFO expulsa a pagina 0 de P1 (carregada primeiro)
    assert(!p1.tabelaPaginas[0].presente);
    assert(p2.tabelaPaginas[0].presente);
    assert(p1.imagemDisco[0x05] == 111);
    cout << "OK: processos isolados no mesmo endereco logico e vitima invalidada no dono\n";
}

void testeLiberarProcesso() {
    MMU mmu(4, criarPolitica("lru"));
    PCB p = processoVazio(1);
    uint32_t ciclos = 0;
    mmu.escrever(p, 0x00, 7, ciclos);
    mmu.ler(p, 0x40, ciclos);
    assert(mmu.framesLivres() == 2);

    mmu.liberarProcesso(p);
    assert(mmu.framesLivres() == 4);
    assert(p.imagemDisco[0] == 7);
    for (const auto& e : p.tabelaPaginas) assert(!e.presente);
    cout << "OK: frames devolvidos e paginas modificadas salvas ao liberar o processo\n";
}

void testeErros() {
    PCB p = processoVazio(1);
    MMU mmu(1, criarPolitica("lru"));
    uint32_t ciclos = 0;

    bool lancou = false;
    try { mmu.ler(p, 0x1000, ciclos); } catch (const out_of_range&) { lancou = true; }
    assert(lancou);

    lancou = false;
    try { MMU invalida(0, criarPolitica("fifo")); } catch (const invalid_argument&) { lancou = true; }
    assert(lancou);

    lancou = false;
    try { MMU invalida(MAX_FRAMES + 1, criarPolitica("fifo")); } catch (const invalid_argument&) { lancou = true; }
    assert(lancou);

    assert(criarPolitica("otimo") == nullptr);
    assert(string(criarPolitica("lru")->nome()) == "LRU");
    cout << "OK: endereco fora de 12 bits, nº de frames e politica invalidos sao rejeitados\n";
}

void testeJobsDoBaselinePaginados() {
    Execucao j1 = executarPaginado("tests/job1_soma.txt", 4, "fifo");
    assert(j1.pcb.contexto.R[2] == 0x000C);
    assert(j1.pcb.imagemDisco[0x0C] == 0x000C);
    assert(j1.pcb.contexto.PC == 5); // PC logico apos o HALT

    Execucao j2 = executarPaginado("tests/job2_vetor.txt", 4, "lru");
    assert(j2.pcb.contexto.R[2] == 0x000C && j2.pcb.contexto.R[3] == 0);
    assert(j2.pcb.imagemDisco[0x0F] == 0x000C);

    Execucao j3 = executarPaginado("tests/job3_loop.txt", 4, "lru");
    assert(j3.pcb.contexto.R[3] == 0 && j3.pcb.contexto.R[1] == 1);
    assert(j3.pcb.contexto.PC == 9);
    assert(j3.pcb.imagemDisco[0x0C] == 0);
    cout << "OK: jobs do baseline rodam paginados com os mesmos resultados\n";
}

void testeJobComPoucaMemoria() {
    // Codigo na pagina 0 e dado na pagina 3: com 1 frame as duas brigam
    Execucao um   = executarPaginado("tests/fixtures/job_diretivas.txt", 1, "fifo");
    Execucao dois = executarPaginado("tests/fixtures/job_diretivas.txt", 2, "fifo");
    assert(um.pcb.contexto.R[2] == 12 && dois.pcb.contexto.R[2] == 12);
    assert(um.stats.faltasPagina == 3);
    assert(dois.stats.faltasPagina == 2);
    assert(um.ciclos > dois.ciclos);

    Execucao repetido = executarPaginado("tests/fixtures/job_diretivas.txt", 1, "fifo");
    assert(repetido.ciclos == um.ciclos && repetido.stats.faltasPagina == um.stats.faltasPagina);
    cout << "OK: resultado correto com 1 frame, mais faltas e execucao deterministica\n";
}

int main() {
    testeTraducao();
    testeCargaDaImagem();
    testeFifoLruSilberschatz();
    testeAnomaliaBelady();
    testeGravacaoNoDisco();
    testeMemoriaCompartilhada();
    testeLiberarProcesso();
    testeErros();
    testeJobsDoBaselinePaginados();
    testeJobComPoucaMemoria();
    cout << "\nTodos os testes da MMU passaram.\n";
    return 0;
}
