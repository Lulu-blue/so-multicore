#ifndef SUBSTITUICAO_HPP
#define SUBSTITUICAO_HPP

#include "../process/pcb.hpp"

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

// Entrada da tabela de frames (memória física compartilhada pelos núcleos)
struct Frame {
    PCB*     dono   = nullptr;
    uint16_t pagina = 0;

    bool livre() const { return dono == nullptr; }
};

class PoliticaSubstituicao {
public:
    virtual ~PoliticaSubstituicao() = default;
    virtual const char* nome() const = 0;

    // Chamada só com todos os frames ocupados; empate fica com o menor índice
    virtual std::size_t escolherVitima(const std::vector<Frame>& frames) const = 0;
};

// Sai a página carregada há mais tempo
class SubstituicaoFIFO : public PoliticaSubstituicao {
public:
    const char* nome() const override { return "FIFO"; }
    std::size_t escolherVitima(const std::vector<Frame>& frames) const override;
};

// Sai a página usada há mais tempo
class SubstituicaoLRU : public PoliticaSubstituicao {
public:
    const char* nome() const override { return "LRU"; }
    std::size_t escolherVitima(const std::vector<Frame>& frames) const override;
};

// "fifo" ou "lru"; nullptr se desconhecida
std::unique_ptr<PoliticaSubstituicao> criarPolitica(const std::string& nome);

#endif
