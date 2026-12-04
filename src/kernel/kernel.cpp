#include "kernel.hpp"

#include "../../loader/parser.hpp"

#include <limits>
#include <stdexcept>
#include <utility>

Kernel::Kernel(const ConfigKernel& config) : config_(config) {
    if (config_.numNucleos == 0) {
        throw std::invalid_argument("numero de nucleos deve ser maior que zero");
    }
    if (config_.limiteInstrucoesPorJob == 0) {
        throw std::invalid_argument("limite de instrucoes deve ser maior que zero");
    }
    if (config_.preemptivo && config_.quantum == 0) {
        throw std::invalid_argument("modo preemptivo exige quantum > 0");
    }

    escalonador_ = criarEscalonador(config_.politicaEscalonamento);
    if (!escalonador_) {
        throw std::invalid_argument("politica de escalonamento invalida: " +
                                    config_.politicaEscalonamento);
    }

    auto politicaMem = criarPolitica(config_.politicaMemoria);
    if (!politicaMem) {
        throw std::invalid_argument("politica de memoria invalida: " +
                                    config_.politicaMemoria);
    }

    mmu_ = std::make_unique<MMU>(config_.numFrames, std::move(politicaMem));

    for (uint32_t i = 0; i < config_.numNucleos; ++i) {
        nucleos_.emplace_back(static_cast<int>(i), *mmu_);
    }
    ocupadoAte_.assign(config_.numNucleos, 0);
}

bool Kernel::adicionarJob(const JobData& job, std::string& erro) {
    if (iniciado_) {
        throw std::logic_error("admissao de processos proibida apos o inicio do lote");
    }

    PCB pcb;
    if (!criarPCB(job, proximoPid_, pcb, erro)) {
        return false;
    }

    pcb.chegada = 0;
    processos_.push_back(std::move(pcb));
    escalonador_->adicionar(processos_.back());
    ++proximoPid_;
    return true;
}

std::size_t Kernel::carregarLote(const std::vector<std::string>& caminhos,
                                 std::vector<std::string>* erros) {
    if (iniciado_) {
        throw std::logic_error("admissao de processos proibida apos o inicio do lote");
    }

    std::size_t admitidos = 0;
    for (const std::string& caminho : caminhos) {
        JobData job;
        if (!JobParser::carregarArquivo(caminho, job)) {
            if (erros) {
                erros->push_back("falha ao ler o job '" + caminho + "'");
            }
            continue;
        }
        if (job.nomeArquivo.empty()) {
            job.nomeArquivo = caminho;
        }

        std::string erro;
        if (!adicionarJob(job, erro)) {
            if (erros) {
                erros->push_back("falha ao criar PCB para '" + caminho + "': " + erro);
            }
            continue;
        }
        ++admitidos;
    }
    return admitidos;
}

bool Kernel::loteConcluido() const {
    if (!escalonador_->vazio()) return false;
    for (const Core& core : nucleos_) {
        if (!core.ocioso()) return false;
    }
    return true;
}

void Kernel::registrarAborto(Core& core, const std::string& motivo) {
    PCB* abortado = core.abortarProcesso(relogio_);
    errosExecucao_.push_back({abortado->pid, abortado->nome, motivo});
}

void Kernel::executar() {
    if (iniciado_) {
        throw std::logic_error("execucao do kernel ja foi iniciada");
    }
    iniciado_ = true;

    const uint32_t quantumEfetivo = config_.preemptivo ? config_.quantum : 0;

    while (true) {
        // 1. Conclui operações que terminaram no instante `relogio_`
        for (std::size_t i = 0; i < nucleos_.size(); ++i) {
            Core& core = nucleos_[i];
            if (core.ocioso() || ocupadoAte_[i] > relogio_) continue;

            if (core.processoTerminou()) {
                core.retirarProcesso(relogio_);
            } else if (core.processoAtual()->instrucoesExecutadas >=
                       config_.limiteInstrucoesPorJob) {
                registrarAborto(core, "limite de instrucoes excedido sem HALT");
            } else if (core.quantumEsgotado()) {
                PCB* preemptado = core.retirarProcesso(relogio_);
                escalonador_->adicionar(*preemptado);
            }
        }

        if (loteConcluido()) break;

        // 2. Núcleos livres no instante atual executam uma instrução ou despacham
        for (std::size_t i = 0; i < nucleos_.size(); ++i) {
            Core& core = nucleos_[i];
            if (!core.ocioso() && ocupadoAte_[i] > relogio_) continue;

            if (!core.ocioso()) {
                try {
                    const uint32_t ciclos = core.executarInstrucao();
                    ocupadoAte_[i] = relogio_ + static_cast<int64_t>(ciclos);
                } catch (const std::runtime_error& e) {
                    registrarAborto(core, e.what());
                } catch (const std::out_of_range& e) {
                    registrarAborto(core, e.what());
                }
            }

            if (core.ocioso()) {
                if (PCB* proximo = escalonador_->proximo()) {
                    const uint32_t custo = core.despachar(*proximo, quantumEfetivo, relogio_);
                    ocupadoAte_[i] = relogio_ + static_cast<int64_t>(custo);
                }
            }
        }

        if (loteConcluido()) break;

        // 3. Avança o relógio global para a próxima conclusão e contabiliza ociosidade
        int64_t proximoEvento = std::numeric_limits<int64_t>::max();
        for (std::size_t i = 0; i < nucleos_.size(); ++i) {
            if (!nucleos_[i].ocioso() && ocupadoAte_[i] < proximoEvento) {
                proximoEvento = ocupadoAte_[i];
            }
        }

        const int64_t delta = proximoEvento - relogio_;
        for (Core& core : nucleos_) {
            if (core.ocioso()) {
                core.registrarOcioso(static_cast<uint32_t>(delta));
            }
        }
        relogio_ = proximoEvento;
    }
}

