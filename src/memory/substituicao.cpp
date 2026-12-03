#include "substituicao.hpp"

namespace {

const EntradaPagina& entradaDe(const Frame& frame) {
    return frame.dono->tabelaPaginas[frame.pagina];
}

template <typename Criterio>
std::size_t menorPor(const std::vector<Frame>& frames, Criterio criterio) {
    std::size_t escolhido = 0;
    for (std::size_t i = 1; i < frames.size(); ++i) {
        if (criterio(frames[i]) < criterio(frames[escolhido])) escolhido = i;
    }
    return escolhido;
}

} // namespace

std::size_t SubstituicaoFIFO::escolherVitima(const std::vector<Frame>& frames) const {
    return menorPor(frames, [](const Frame& f) { return entradaDe(f).tempoCarga; });
}

std::size_t SubstituicaoLRU::escolherVitima(const std::vector<Frame>& frames) const {
    return menorPor(frames, [](const Frame& f) { return entradaDe(f).ultimoAcesso; });
}

std::unique_ptr<PoliticaSubstituicao> criarPolitica(const std::string& nome) {
    if (nome == "fifo") return std::make_unique<SubstituicaoFIFO>();
    if (nome == "lru")  return std::make_unique<SubstituicaoLRU>();
    return nullptr;
}
