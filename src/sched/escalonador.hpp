#ifndef ESCALONADOR_HPP
#define ESCALONADOR_HPP

#include "../process/pcb.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

// Fila de prontos única, compartilhada por todos os núcleos. Cada política
// define uma chave; sai primeiro o processo de menor chave. O PID entra como
// desempate para a ordem ser sempre a mesma (simulação determinística).
class Escalonador {
public:
    using Chave = std::pair<int64_t, int64_t>;

    virtual ~Escalonador() = default;
    virtual const char* nome() const = 0;

    // Coloca o processo na fila e o marca como PRONTO
    void adicionar(PCB& processo);

    // Remove e devolve o próximo processo; nullptr se a fila estiver vazia
    PCB* proximo();

    bool vazio() const { return fila_.empty(); }
    std::size_t tamanho() const { return fila_.size(); }

protected:
    // `ordemEntrada` cresce a cada adicionar(): é o que o RR usa
    virtual Chave chave(const PCB& processo, uint64_t ordemEntrada) const = 0;

private:
    struct Item {
        PCB*     processo;
        uint64_t ordemEntrada;
    };
    std::vector<Item> fila_;
    uint64_t contadorEntradas_ = 0;
};

// Ordem de chegada. No lote fechado todos chegam em t = 0 e o PID segue a
// ordem dos arquivos; um processo preemptado volta para a frente da fila.
class EscalonadorFCFS : public Escalonador {
public:
    const char* nome() const override { return "FCFS"; }
protected:
    Chave chave(const PCB& p, uint64_t) const override { return {p.chegada, p.pid}; }
};

class EscalonadorSJN : public Escalonador {
public:
    const char* nome() const override { return "SJN"; }
protected:
    Chave chave(const PCB& p, uint64_t) const override { return {p.burstEstimado, p.pid}; }
};

class EscalonadorPrioridade : public Escalonador {
public:
    const char* nome() const override { return "PRIO"; }
protected:
    Chave chave(const PCB& p, uint64_t) const override { return {p.prioridade, p.pid}; }
};

// Ordem de entrada na fila: o processo preemptado vai para o fim
class EscalonadorRR : public Escalonador {
public:
    const char* nome() const override { return "RR"; }
protected:
    Chave chave(const PCB&, uint64_t ordemEntrada) const override {
        return {static_cast<int64_t>(ordemEntrada), 0};
    }
};

// "fcfs", "sjn", "rr" ou "prio"; nullptr se desconhecido
std::unique_ptr<Escalonador> criarEscalonador(const std::string& nome);

#endif
