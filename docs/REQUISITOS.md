# Requisitos — Simulador Multicore (Trabalho Final de SO)

> **Fonte:** Especificação do Trabalho Final — Prof. Michel Pires da Silva (DECOM-DV / CEFET-MG), arquivo `pratica-2.pdf`.
> **Baseline:** simulador single-core RISC 16 bits (`./simulador` sem argumentos -> `BatchManager`, referência salva em `results/baseline/output.dat` e equivalente no kernel em `results/baseline/baseline_kernel_{3,12}jobs.csv`).
> **Entrega:** 06/12/2026 · **Valor:** 20 pontos
> **Formato:** versão enxuta inspirada na ISO/IEC/IEEE 29148:2018 — cada requisito tem ID único, origem rastreável e critério de aceitação verificável.

**Legenda de status:** ⬜ Pendente · 🟨 Em andamento · ✅ Implementado e verificado

---

## 1. Decisões de projeto (premissas)

Valores fixados pela equipe onde o PDF deixa a escolha em aberto. 

| ID | Decisão | Valor adotado | Justificativa |
|----|---------|---------------|---------------|
| DP-01 | Tamanho da palavra | 16 bits | Herdado do baseline (RISC 16 bits). |
| DP-02 | Espaço de endereçamento lógico por processo | 12 bits (4096 palavras) | Maior campo de endereço do ISA (`JUMP`, bits [11:0]). |
| DP-03 | Divisão do endereço lógico | 8 bits de página + 4 bits de deslocamento | Página de 16 palavras: granularidade pequena o bastante para os jobs ocuparem várias páginas. |
| DP-04 | Memória física de usuário | Nº de frames configurável (padrão 32 frames × 16 palavras = 512 palavras) | Memória pequena força substituição de páginas e torna FIFO × LRU comparáveis. |
| DP-05 | Custos em ciclos | Acesso à RAM = 1 · Falta de página (disco) = 50 · Gravação de página modificada no disco = 50 · Troca de contexto = 5 | RAM e disco herdados do baseline; custo de troca torna o overhead da preempção mensurável. |
| DP-06 | Nº de núcleos | Configurável (experimentos com 1, 2, 4 e 8) | O PDF delega a quantidade à equipe. |
| DP-07 | Modelo de execução multicore | Simulação discreta em passo único (*lockstep*) dos n núcleos, sem threads do SO hospedeiro | Garante determinismo (RNF-01). |
| DP-08 | Instante de chegada | Todos os processos chegam em t = 0 | Lote fechado (RF-02). |
| DP-09 | Prioridade | Inteiro; menor valor = maior prioridade; desempate por PID | Convenção usual (Tanenbaum/Silberschatz). |

---

## 2. Requisitos funcionais — Carga e processos

| ID | Requisito | Origem (PDF) | Critério de aceitação | Status |
|----|-----------|--------------|-----------------------|--------|
| RF-01 | O sistema deve ler o lote inicial de programas a partir de arquivos em disco informados na linha de comando. | §2 | Executar `./simulador job1.txt job2.txt` carrega exatamente 2 processos, cada um com PID distinto. | ✅ |
| RF-02 | O sistema deve rejeitar a admissão de novos processos após o início da execução do lote. | §2 (“estritamente proibida”) | O código não expõe nenhum caminho de admissão após o início do laço do kernel; o nº de PCBs criados é igual ao nº de arquivos válidos. | ✅ |
| RF-03 | O sistema deve executar o lote até que todos os processos atinjam o estado FINALIZADO. | §2 | O simulador termina somente quando o nº de processos finalizados é igual ao nº carregado; cada processo tem `fim` registrado. | ✅ |
| RF-04 | Cada processo deve possuir um PCB com PID, estado, prioridade, burst estimado, contexto (R0–R7, PC, IR) e tabela de páginas. | §2 (troca de contexto) | Inspeção de `pcb.hpp` confirma todos os campos. | ✅ |
| RF-05 | O arquivo de job deve aceitar as diretivas opcionais `.priority N` e `.burst N`; na ausência de `.burst`, o burst estimado deve ser o nº de instruções do arquivo. | Derivado de §2 (SJN e Prioridade) | Um job com `.priority 2` gera um PCB com prioridade 2; um job sem `.burst`, com 9 instruções, gera burst estimado 9. | ✅ |

## 3. Requisitos funcionais — Arquitetura multicore

| ID | Requisito | Origem (PDF) | Critério de aceitação | Status |
|----|-----------|--------------|-----------------------|--------|
| RF-06 | O sistema deve possuir n núcleos de processamento, com n definido por parâmetro (`--cores n`). | §2 Multicore | `--cores 4` produz métricas para os núcleos 0 a 3 no log. | ✅ |
| RF-07 | Todos os núcleos devem compartilhar uma única memória principal. | §2 Multicore | Existe uma única instância da tabela de frames; o log mostra processos de núcleos diferentes ocupando frames da mesma memória. | ✅ |
| RF-08 | Cada núcleo deve manter contadores próprios de ciclos ocupados, ciclos ociosos e instruções executadas. | §2 (eficiência por núcleo) | O log de resumo apresenta os 3 contadores por núcleo. | ✅ |
| RF-09 | Um mesmo processo não deve executar em mais de um núcleo no mesmo ciclo. | Consistência | Teste com n > nº de processos: nenhum PID aparece em dois núcleos no mesmo instante do log de eventos. | ✅ |

## 4. Requisitos funcionais — Gerenciamento de memória (5 pts)

| ID | Requisito | Origem (PDF) | Critério de aceitação | Status |
|----|-----------|--------------|-----------------------|--------|
| RF-10 | A memória deve ser acessada por palavras de 16 bits. | §2 Memória | Inspeção: tipo `uint16_t` em todas as interfaces de leitura/escrita. | ✅ |
| RF-11 | O endereço lógico deve ser dividido em número de página (bits [11:4]) e deslocamento (bits [3:0]). | §2 Memória | Teste unitário: o endereço lógico `0x0A7` resulta em página `0x0A` e deslocamento `0x7`. | ✅ |
| RF-12 | Todo acesso da CPU à memória (busca, LOAD, STORE) deve passar pela MMU, que traduz o endereço lógico do processo em endereço físico (`frame × 16 + deslocamento`). | §2 Memória | Teste: página `0x0A` carregada no frame 0 → endereço lógico `0x0A7` vira o físico `0x200 + 0×16 + 7`; página 1 no frame 1 → `0x023` vira `0x200 + 1×16 + 3` | ✅ |
| RF-13 | O acesso a uma página não presente deve gerar falta de página, carregar a página da imagem do processo em disco e cobrar 50 ciclos. | §2 Memória | O primeiro acesso a uma página incrementa o contador de faltas em 1 e o relógio do núcleo em ≥ 50. | ✅ |
| RF-14 | Ao expulsar uma página modificada, o sistema deve gravá-la de volta na imagem do processo (write-back). | Corretude | Teste com 1 frame: o valor escrito por STORE persiste na imagem após a página ser expulsa e é lido de volta ao recarregá-la | ✅ |
| RF-15 | O sistema deve implementar a política de substituição FIFO (vítima = página carregada há mais tempo). | §2 Memória | Sequência do Silberschatz (7,0,1,2,0,3,0,4,2,3,0,3,2,1,2,0,1,7,0,1) com 3 frames → 15 faltas; sequência de Belady (1,2,3,4,1,2,5,1,2,3,4,5) → 9 faltas com 3 frames e 10 com 4 | ✅ |
| RF-16 | O sistema deve implementar a política de substituição LRU (vítima = página usada há mais tempo). | §2 Memória | Mesma sequência do Silberschatz com 3 frames → 12 faltas; sequência de Belady → 10 faltas com 3 frames e 8 com 4 | ✅ |
| RF-17 | A política de substituição e o nº de frames devem ser selecionáveis por parâmetro (`--mem fifo\|lru`, `--frames N`). | §2 Memória / experimentos | Executar com `--mem lru --frames 8` registra esses valores no cabeçalho do log. | ✅ |
| RF-18 | Ao expulsar uma página, a tabela de páginas do processo dono deve ser invalidada. | Corretude | Após a substituição, o próximo acesso do processo dono àquela página gera nova falta. | ✅ |

## 5. Requisitos funcionais — Escalonamento (5 pts)

| ID | Requisito | Origem (PDF) | Critério de aceitação | Status |
|----|-----------|--------------|-----------------------|--------|
| RF-19 | O sistema deve implementar o escalonamento FCFS. | §2 Escalonamento | Com 1 núcleo, a ordem de início dos processos é igual à ordem dos arquivos. | ✅ |
| RF-20 | O sistema deve implementar o escalonamento SJN (menor burst estimado primeiro). | §2 Escalonamento | Com 1 núcleo, a ordem de início é crescente por burst estimado. | ✅ |
| RF-21 | O sistema deve implementar o escalonamento Round Robin com quantum configurável (`--quantum Q`). | §2 Escalonamento | Com Q = 3, nenhum trecho contínuo de execução de um processo excede 3 instruções antes de uma preempção registrada no log. | ✅ |
| RF-22 | O sistema deve implementar o escalonamento por Prioridade. | §2 Escalonamento | Com 1 núcleo, a ordem de início é crescente pelo valor de prioridade (DP-09). | ✅ |
| RF-23 | A política de escalonamento deve ser selecionável por parâmetro (`--sched fcfs\|sjn\|rr\|prio`). | §2 Escalonamento | Cada valor gera um log com nome distinto. | ✅ |
| RF-24 | Os núcleos devem obter processos de uma fila de prontos única e compartilhada. | §2 Multicore | Ao ficar ocioso, um núcleo recebe o próximo processo segundo a política ativa. | ✅ |
| RF-25 | No modo não preemptivo, um processo deve executar até o HALT sem ser interrompido. | §2 Modos (1) | Com `--mode np`, cada processo apresenta exatamente 1 despacho no log de eventos. | ✅ |
| RF-26 | No modo preemptivo, ao esgotar o quantum, o processo deve ser interrompido e devolvido à fila de prontos. | §2 Modos (2) | Com `--mode p`, um processo com burst > Q tem ≥ 2 despachos no log. | ✅ |
| RF-27 | A troca de contexto deve salvar R0–R7, PC, IR e o estado de HALT no PCB e restaurá-los no próximo despacho. | §2 Modos (2) / §4 | Os registradores finais de cada job em modo preemptivo são idênticos aos do modo não preemptivo. | ✅ |
| RF-28 | Cada troca de contexto deve ser contabilizada e cobrar o custo definido em DP-05. | §4 (“trocas de contexto adequadas”) | O nº de trocas aparece no log; o tempo total aumenta conforme o quantum diminui. | ✅ |

## 6. Requisitos funcionais — Métricas e logs

Fórmulas (chegada = 0, DP-08; com `ciclosOcupado_k + ciclosTroca_k + ciclosOcioso_k == tempoTotal` em `src/core/core.cpp`):
- **Retorno (turnaround)** de *i* = `fim_i − chegada_i`
- **Espera** de *i* = `retorno_i − ciclosExecutando_i`
- **Eficiência útil do núcleo** *k* = `ciclosOcupado_k / tempoTotal` (desconta `ciclosTroca_k`; média reportada em `eficienciaMediaCPU`)
- **Utilização média da CPU** = média de `(ciclosOcupado_k + ciclosTroca_k) / tempoTotal` (tempo não ocioso; resulta em 100% com 1 núcleo e lote sem ociosidade, atendendo RF-31)
- **Throughput** = `nºProcessosFinalizados / tempoTotal` (processos por ciclo)

| ID | Requisito | Origem (PDF) | Critério de aceitação | Status |
|----|-----------|--------------|-----------------------|--------|
| RF-29 | O sistema deve registrar o tempo médio de espera. | §2 Métricas | O valor no log é igual ao calculado manualmente para um lote de 3 jobs com 1 núcleo em FCFS. | ✅ |
| RF-30 | O sistema deve registrar o tempo médio de execução (retorno). | §2 Métricas | Idem RF-29. | ✅ |
| RF-31 | O sistema deve registrar a utilização média da CPU. | §2 Métricas | Com 1 núcleo e lote sem ociosidade, o valor é 100%. | ✅ |
| RF-32 | O sistema deve registrar a eficiência de cada núcleo. | §2 Métricas | O log contém um valor por núcleo, todos entre 0 e 100%. | ✅ |
| RF-33 | O sistema deve registrar a taxa de throughput global. | §2 Métricas | O valor no log é igual a nº de processos ÷ tempo total. | ✅ |
| RF-34 | O sistema deve registrar o nº de faltas de página e de trocas de contexto. | Suporte ao artigo (§4) | Os campos estão presentes no resumo. | ✅ |
| RF-35 | Cada execução deve gerar arquivos de log em `logs/`: um CSV por processo, um CSV de resumo e um log textual de eventos (despacho, preempção, falta de página, substituição, término). | §2 Métricas | Após a execução, os 3 arquivos existem com nomes que identificam a política, o modo, o nº de núcleos e a política de memória. | ✅ |

## 7. Requisitos não funcionais

| ID | Requisito | Origem (PDF) | Critério de aceitação | Status |
|----|-----------|--------------|-----------------------|--------|
| RNF-01 | A simulação deve ser determinística. | §2 (“ambiente controlado e determinístico”) | Duas execuções com os mesmos parâmetros produzem CSVs idênticos (`diff` vazio). | ✅ |
| RNF-02 | O código deve ser modular (escalonadores, memória, núcleo e kernel em módulos separados) e comentado. | §3 item 1 | Inspeção da estrutura de diretórios; cada política de escalonamento e de substituição implementa uma interface comum. | ✅ |
| RNF-03 | O código deve compilar com `make` em C++17 sem erros. | §3 item 1 | `make clean && make` termina com código 0. | ✅ |
| RNF-04 | A configuração `--cores 1 --sched fcfs --mode np` deve produzir os mesmos registradores finais do baseline para os jobs originais. | §3 item 2 (comparação) | Os valores de R0–R7 dos jobs 1 a 3 coincidem com os do `output.dat` do baseline. | ✅ |
| RNF-05 | O simulador deve abortar apenas o processo que gerar erro (opcode inválido, acesso fora do espaço lógico, laço sem HALT acima do limite), mantendo o lote em execução. | Herdado do baseline | Um job inválido no lote não impede a finalização dos demais. | ✅ |

## 8. Entregáveis

| ID | Entregável | Origem (PDF) | Critério de aceitação | Status |
|----|------------|--------------|-----------------------|--------|
| ENT-01 | Repositório **público** no GitHub com o código-fonte completo. | §3 item 1 | O link abre sem login. | ⬜ |
| ENT-02 | README com instruções exatas de compilação e execução. | §3 item 1 | Uma pessoa externa compila e roda seguindo só o README. | ✅ |
| ENT-03 | Script que executa todos os experimentos (4 políticas × 2 modos × {1,2,4,8} núcleos × {FIFO, LRU}). | §3 item 2 | `scripts/run_experiments.sh` gera todos os resumos em `results/` e salva o baseline em `results/baseline/`. | ✅ |
| ENT-04 | Script que gera os gráficos a partir dos CSVs. | §3 item 2 | `scripts/plot.py` gera os 6 gráficos (PDF vetorial + PNG 300 dpi) em `results/graficos/` e imprime resumo tabular. | ✅ |
| ENT-05 | Artigo no template IEEE (Overleaf) com o link do repositório e as instruções de compilação na Introdução. | §3 item 2 | Inspeção do PDF. | ⬜ |
| ENT-06 | Fluxogramas dos módulos (Kernel, Núcleo/CPU, MMU, Escalonador). | §3 item 2 | ≥ 1 figura por módulo no artigo. | ⬜ |
| ENT-07 | Pseudocódigo dos 4 escalonadores. | §3 item 2 | 4 blocos `algorithm` no artigo. | ⬜ |
| ENT-08 | Seção de Resultados e Discussão com gráficos comparando multicore × baseline single-core. | §3 item 2 | ≥ 1 gráfico contém explicitamente a série “baseline”. | ⬜ |
| ENT-09 | Submissão do PDF do artigo no AVA até 06/12/2026. | §3 | Comprovante de envio. | ⬜ |

---

## 9. Rastreabilidade com os critérios de avaliação

| Critério (PDF §4) | Pontos | Requisitos que o atendem |
|-------------------|--------|--------------------------|
| Implementação: Escalonamento | 5 | RF-19 a RF-28, RF-29 a RF-35 |
| Implementação: Memória | 5 | RF-10 a RF-18 |
| Artigo Científico IEEE | 10 | ENT-03 a ENT-09, RNF-04 |

## 10. Itens definidos (ex-TBD)

| ID | Descrição | Decisão adotada | Status |
|----|-----------|-----------------|--------|
| TBD-01 | Valor do quantum usado nos experimentos. | `Q = 5` instruções na matriz principal; bateria específica avalia `Q ∈ {2, 5, 10, 20}` + referência `NP` (`∞`) em `scripts/run_experiments.sh`. | ✅ |
| TBD-02 | Conjunto final de jobs de teste (8 a 12, com bursts, prioridades e padrões de acesso à memória variados). | 12 jobs em `tests/jobs/job01..job12` validados por `make test_jobs` (curtos, longos, localidade temporal, varredura sequencial, escritas espalhadas, duas fases e burst subestimado). | ✅ |