#include "../src/process/pcb.hpp"
#include "../loader/parser.hpp"
#include <cassert>
#include <iostream>

using namespace std;

JobData carregar(const string& caminho) {
    JobData job;
    bool ok = JobParser::carregarArquivo(caminho, job);
    assert(ok);
    return job;
}

void testeDivisaoEndereco() {
    assert(TAM_PAGINA == 16 && NUM_PAGINAS == 256 && TAM_ESPACO_LOGICO == 4096);
    assert(paginaDe(0x0A7) == 0x0A && deslocamentoDe(0x0A7) == 0x7);
    assert(paginaDe(0x010) == 0x01 && deslocamentoDe(0x010) == 0x0);
    assert(paginaDe(0xFFF) == 0xFF && deslocamentoDe(0xFFF) == 0xF);
    cout << "OK: endereco logico dividido em pagina (8 bits) + deslocamento (4 bits)\n";
}

void testeValoresPadrao() {
    JobData j1 = carregar("tests/job1_soma.txt");
    assert(j1.prioridade == PRIORIDADE_PADRAO);
    assert(j1.burstEstimado == 5); // 5 instrucoes no arquivo
    assert(carregar("tests/job3_loop.txt").burstEstimado == 9);
    cout << "OK: sem diretivas -> prioridade padrao e burst = nº de instrucoes\n";
}

void testeDiretivas() {
    JobData j = carregar("tests/fixtures/job_diretivas.txt");
    assert(j.prioridade == 2);
    assert(j.burstEstimado == 40);
    assert(j.instrucoes.size() == 4);
    cout << "OK: .priority e .burst lidos do arquivo\n";
}

void testeDiretivasInvalidas() {
    JobData j;
    assert(!JobParser::carregarArquivo("tests/fixtures/job_diretiva_invalida.txt", j));
    assert(!JobParser::carregarArquivo("tests/fixtures/job_diretiva_desconhecida.txt", j));
    assert(!JobParser::interpretarDiretiva(".priority 3x", j));
    assert(!JobParser::interpretarDiretiva(".burst", j));
    assert(!JobParser::interpretarDiretiva(".burst 4 5", j));
    assert(JobParser::interpretarDiretiva(".PRIORITY -1", j) && j.prioridade == -1);
    cout << "OK: diretivas invalidas ou desconhecidas sao rejeitadas\n";
}

void testeCriarPCB() {
    PCB p;
    string erro;
    assert(criarPCB(carregar("tests/job1_soma.txt"), 7, p, erro));
    assert(p.pid == 7 && p.estado == EstadoProcesso::NOVO);
    assert(p.burstEstimado == 5);
    assert(p.contexto.PC == 0 && !p.halted);
    for (uint16_t r : p.contexto.R) assert(r == 0);

    assert(p.imagemDisco.size() == TAM_ESPACO_LOGICO);
    assert(p.imagemDisco[0] == 0x100A && p.imagemDisco[4] == 0xF000);
    assert(p.imagemDisco[0x0A] == 5 && p.imagemDisco[0x0B] == 7);

    assert(p.tabelaPaginas.size() == NUM_PAGINAS);
    for (const auto& e : p.tabelaPaginas) assert(!e.presente);
    cout << "OK: PCB criado com imagem em disco e tabela de paginas vazia\n";
}

void testeCriarPCBInvalido() {
    PCB p;
    string erro;
    assert(!criarPCB(carregar("tests/fixtures/job_fora_espaco.txt"), 1, p, erro));
    assert(!erro.empty());
    assert(!criarPCB(JobData{}, 2, p, erro));
    cout << "OK: job vazio ou fora do espaco logico e rejeitado\n";
}

void testeTempos() {
    PCB p;
    assert(p.tempoRetorno() == TEMPO_INDEFINIDO && !p.terminou());
    p.fim = 100;
    p.ciclosExecutando = 30;
    p.estado = EstadoProcesso::FINALIZADO;
    assert(p.tempoRetorno() == 100);
    assert(p.tempoEspera() == 70);
    assert(p.terminou());
    cout << "OK: retorno = fim - chegada, espera = retorno - executando\n";
}

void testeSalvarRestaurarContexto() {
    RegisterBank cpu;
    for (size_t i = 0; i < RegisterBank::NUM_REGISTERS; ++i) cpu.write(i, 0x1100 + i);
    cpu.setPC(0x023);
    cpu.setIR(0x4331);

    PCB p;
    p.contexto = cpu.getContext();
    cpu.reset();
    cpu.write(3, 0xBEEF);
    cpu.setContext(p.contexto);

    assert(cpu.getPC() == 0x023 && cpu.getIR() == 0x4331);
    for (size_t i = 0; i < RegisterBank::NUM_REGISTERS; ++i) assert(cpu.read(i) == 0x1100 + i);
    cout << "OK: contexto salvo no PCB e restaurado sem perdas\n";
}

int main() {
    testeDivisaoEndereco();
    testeValoresPadrao();
    testeDiretivas();
    testeDiretivasInvalidas();
    testeCriarPCB();
    testeCriarPCBInvalido();
    testeTempos();
    testeSalvarRestaurarContexto();
    cout << "\nTodos os testes do PCB passaram.\n";
    return 0;
}
