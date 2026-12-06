# Simulador Multicore RISC 16-bits
![C++](https://img.shields.io/badge/Linguagem-C++17-green.svg)
![Make](https://img.shields.io/badge/Compilacao-Make-orange)
![Python](https://img.shields.io/badge/Graficos-Python%20%7C%20Matplotlib-blue)


---

Simulador determinístico de arquitetura **multicore RISC de 16 bits**, desenvolvido em **C++17**
para a disciplina de Sistemas Operacionais (Trabalho Final).

O projeto expande o simulador *single-core* em lote (*baseline*) com múltiplos núcleos em
execução *lockstep*, gerenciamento de memória paginada no modelo Tanenbaum (MMU com substituição
`FIFO` e `LRU` + *write-back*), quatro políticas de escalonamento (`FCFS`, `SJN`, `RR`, `Prioridade`)
em modos não preemptivo e preemptivo, coleta estruturada de métricas em CSV/log e pipeline
automatizado de experimentos e gráficos para o artigo científico (formato IEEE).

### Características

-   Arquitetura RISC de 16 bits com 8 registradores gerais (`R0`--`R7`), `PC` e `IR`
-   Arquitetura **multicore** configurável (`--cores N`, ex.: 1, 2, 4 e 8 núcleos) com memória unificada
-   **MMU paginada (Tanenbaum)**: espaço lógico de 12 bits (8 bits de página + 4 bits de deslocamento,
    páginas de 16 palavras), nº de frames configurável (padrão 32 frames = 512 palavras de usuário)
    e substituição `FIFO` e `LRU` com *write-back*
-   **Escalonadores** sobre fila de prontos compartilhada: `FCFS`, `SJN`, `RR` e `Prioridade`
-   **Modos de execução**: não preemptivo (`np`) e preemptivo com *quantum* configurável (`p`) e
    troca de contexto explícita (custo de 5 ciclos)
-   Modo **baseline legado** preservado (`./simulador` sem argumentos -> `BatchManager` + `output.dat`)
-   Exportação de métricas (espera, retorno, utilização, eficiência por núcleo, *throughput*,
    faltas de página, trocas de contexto) e pipeline automatizado de gráficos IEEE

### Documentação

- [Especificação do Trabalho Final](docs/pratica-2.pdf)
- [Requisitos e Decisões de Projeto](docs/REQUISITOS.md)
- [Documentação Final (Baseline)](docs/SO_Documentação.pdf)
- [Manual da Máquina — Assembly](docs/SO_ManualAssembly.pdf)


##  Estrutura

``` text
.
├── docs/               # Especificação, requisitos e manuais
├── loader/             # Baseline (BatchManager), clock, parser, métricas e relatório
├── results/            # Saídas dos experimentos (baseline, CSVs e gráficos IEEE)
│   ├── baseline/       # output.dat legado e CSVs de referência single-core
│   └── graficos/       # Figuras PDF vetorial e PNG 300 dpi para o artigo
├── scripts/            # Automação de experimentos (run_experiments.sh) e gráficos (plot.py)
├── src/
│   ├── core/           # Núcleo de processamento e troca de contexto
│   ├── cpu/            # CPU, ULA, controle e registradores
│   ├── kernel/         # Kernel lockstep multicore e relógio global
│   ├── memory/         # MMU paginada e políticas FIFO/LRU
│   ├── metrics/        # Cálculo de métricas, CSVs e log cronológico de eventos
│   ├── process/        # PCB e tabela de páginas
│   ├── sched/          # Escalonadores FCFS, SJN, RR e Prioridade
│   ├── memory.*        # Memória principal
│   └── so.*            # Sistema
├── tests/              # Suítes unitárias, jobs originais e carga de trabalho (tests/jobs/)
├── main.cpp
├── Makefile
└── simulador
```


## Instruções

  Instrução     Opcode Descrição
  ----------- -------- ---------------------
  `LOAD`         `0x1` Carrega da memória
  `ADD`          `0x2` Soma
  `STORE`        `0x3` Armazena na memória
  `SUB`          `0x4` Subtração
  `AND`          `0x5` AND bit a bit
  `OR`           `0x6` OR bit a bit
  `BEQ`          `0x7` Desvio condicional
  `JUMP`         `0x8` Salto incondicional
  `HALT`         `0xF` Finaliza o Job


## Execução
Este projeto utiliza o **Make** para gerenciar o fluxo de build e testes.

### Pré-requisitos
- Compilador **g++** com suporte a **C++17**
- **GNU Make** (`make`)
- *(Opcional, para gerar os gráficos)* **Python 3** com `pandas` e `matplotlib`

### Compilar

``` bash
make
```

### Executar

Sem argumentos, executa o lote padrão no modo **baseline** (`BatchManager`):
``` bash
make run
# ou
./simulador
```

Para executar outros jobs no modo baseline (o `output.dat` acumula as execuções):
``` bash
./simulador --baseline tests/jobs/*.txt
```

Com argumentos, executa o **kernel multicore** determinístico em laço *lockstep*:
``` bash
./simulador --cores 2 --sched rr --mode p --quantum 3 --frames 16 --mem lru tests/job1_soma.txt tests/job2_vetor.txt tests/job3_loop.txt
```

Opções disponíveis:
- `--cores N`: número de núcleos (`1..64`, padrão `1`)
- `--sched fcfs|sjn|rr|prio`: política de escalonamento (padrão `fcfs`)
- `--mode np|nonpreemptive|p|preemptive`: modo não preemptivo ou preemptivo (padrão `np`)
- `--quantum Q`: quantum em instruções no modo preemptivo (padrão `5`)
- `--frames N`: número de frames na MMU (`1..4064`, padrão `32`)
- `--mem fifo|lru`: política de substituição de páginas (padrão `lru`)
- `--log-dir DIR`: diretório de saída para os CSVs e o log de eventos (padrão `logs`)
- `--no-logs`: executa sem gravar arquivos em disco
- `-h`, `--help`: exibe a ajuda da linha de comando

#### Métricas e logs gerados

Ao final de cada execução via kernel (exceto com `--no-logs`), são gravados 3 arquivos em `logs/` (ou no diretório definido por `--log-dir`):

- `logs/<sched>_<mode>_<cores>c_<mem>.csv`: 1 linha por processo (`pid`, `nome`, `estado`, `chegada`, `inicio`, `fim`, `retorno`, `espera`, `ciclosExecutando`, `instrucoes`, `despachos`, `trocasContexto`, `faltasPagina`).
- `logs/resumo.csv` (em modo *append*): configuração da rodada, `tempoTotal`, `esperaMedia`, `retornoMedio`, `utilizacaoMediaCPU`, `eficienciaMediaCPU`, `throughput`, `totalFaltasPagina`, `taxaFaltas`, `totalTrocasContexto`, `eficienciaNucleos` e `contadoresNucleos`.
- `logs/<sched>_<mode>_<cores>c_<mem>_eventos.log`: cabeçalho com a configuração e eventos cronológicos de despacho, preempção por quantum, faltas de página/substituições (`FIFO`/`LRU`), término e aborto.

**Nota sobre utilização e eficiência (RF-31 / RF-32):** como `Core` contabiliza `ciclosTroca` separadamente de `ciclosOcupado` (`ciclosOcupado + ciclosTroca + ciclosOcioso == tempoTotal`), o resumo reporta tanto a **utilização média da CPU** (fração não ociosa: `(ciclosOcupado + ciclosTroca) / tempoTotal`, igual a `100%` com 1 núcleo sem ociosidade) quanto a **eficiência útil** (`ciclosOcupado / tempoTotal`, por núcleo e média, descontando o *overhead* de troca de contexto).

### Testes
Para executar toda a suíte de testes:
``` bash
make test
```

Para executar testes de módulos específicos:
``` bash
make test_ula
make test_registers
make test_control_unit
make test_cpu
make test_memoria
make test_cpu_memoria
make test_pcb
make test_mmu
make test_core
make test_escalonador
make test_kernel
make test_logger
make test_jobs
```

### Experimentos Automatizados e Gráficos (Artigo IEEE)

O conjunto principal de carga de trabalho contém 12 jobs heterogêneos em `tests/jobs/` (jobs curtos,
longos e intensivos em memória com localidade temporal, varredura sequencial, escritas espalhadas e
duas fases, além de `.priority` e `.burst` variados).

#### 1. Executar a bateria completa de experimentos

``` bash
./scripts/run_experiments.sh
```

O script compila o simulador (`make`) e gera automaticamente em `results/`:
- `results/baseline/output.dat` e `results/baseline/baseline_legado.csv`: referência *single-core*
  original (`./simulador` sem argumentos, modo `BatchManager` sobre os 3 jobs originais);
- `results/baseline/baseline_legado_12jobs.csv`: o mesmo modo original sobre os 12 jobs da carga;
- `results/baseline/baseline_kernel_3jobs.csv` e `results/baseline/baseline_kernel_12jobs.csv`:
  referências equivalentes no kernel (`--cores 1 --sched fcfs --mode np`);
- `results/experimentos_principal.csv`: matriz completa com **64 combinações** — 4 políticas
  (`fcfs`, `sjn`, `rr`, `prio`) × 2 modos (`np`, `p` com `Q = 5`) × `{1, 2, 4, 8}` núcleos ×
  `{fifo, lru}` com `32` frames (`DP-04`, configurável via `FRAMES_PADRAO`);
- `results/experimentos_frames.csv`: variação de `--frames` em `{4, 8, 12, 16, 24, 32}` comparando
  `FIFO` vs `LRU` (4 núcleos `RR` preemptivo `Q = 5` e 1 núcleo `FCFS` não preemptivo);
- `results/experimentos_quantum.csv`: variação de `--quantum` no `RR` (`Q ∈ {2, 5, 10, 20}` +
  referência `NP`) em 1 e 4 núcleos;
- `results/experimentos_memoria_ampla.csv`: núcleos e *quantum* com 128 frames, sem substituição de páginas;
- `results/comparacao_baseline.csv`: tabela consolidada com *speedup* ($T_1 / T_n$) e ganhos
  percentuais frente ao *baseline* *single-core*.

#### 2. Gerar os gráficos IEEE e tabelas-resumo

Requer Python 3 com `pandas` e `matplotlib`:

``` bash
python3 scripts/plot.py
# (no Windows: python scripts/plot.py)
```

Os 8 gráficos são salvos em `results/graficos/` em **PDF vetorial** e **PNG 300 dpi**, prontos
para inclusão no template IEEE de 2 colunas:
1. `espera_retorno_politicas.{pdf,png}` — tempo médio de espera e retorno por política (1 vs 4 núcleos, NP vs preemptivo);
2. `speedup_nucleos.{pdf,png}` — *speedup* ($T_1 / T_n$) vs nº de núcleos com curva ideal e linha de referência *baseline*;
3. `throughput_nucleos.{pdf,png}` — *throughput* global vs nº de núcleos;
4. `eficiencia_nucleos.{pdf,png}` — eficiência útil individual por núcleo (`C0..C7`) para 2, 4 e 8 núcleos;
5. `page_faults_frames.{pdf,png}` — faltas de página `FIFO` vs `LRU` variando o nº de frames;
6. `impacto_quantum_rr.{pdf,png}` — trocas de contexto, retorno médio e espera média no `RR` variando o *quantum*;
7. `baseline_original.{pdf,png}` — tempo total e retorno médio contra o simulador *single-core* original;
8. `memoria_ampla.{pdf,png}` — *speedup* e efeito do *quantum* com 32 e 128 frames.

O artigo está em `docs/artigo/`; `python3 scripts/fluxogramas.py` redesenha os fluxogramas.

Além das figuras, o script imprime no terminal um resumo tabular completo dos principais números.

### Limpar
Para remover arquivos compilados e temporários:
``` bash
make clean
```

Para consultar todos os comandos disponíveis:

``` bash
make help
```

## Jobs

Os programas executados pelo simulador são representados por arquivos .txt compostos por instruções hexadecimais de 16 bits.

Exemplo:

``` text
100A
110B
2201
320C
F000

.data
0A 0005
0B 0007
0C 0000
```

Os endereços são relativos ao início do job: no baseline, a base física é `0x0200`; no kernel multicore, são endereços lógicos traduzidos pela MMU.

### Diretivas de escalonamento (opcionais)

Um job pode declarar, em qualquer linha (de preferência no topo):

``` text
.priority 2   // prioridade do processo (inteiro; MENOR valor = MAIOR prioridade). Padrão: 5
.burst 40     // estimativa de duração em instruções, usada pelo SJN (inteiro > 0).
              // Padrão: nº de instruções do arquivo
```

Uma diretiva desconhecida ou com valor inválido faz o job ser rejeitado pelo parser.

Consulte o [Manual da Máquina --- Assembly](docs/SO_ManualAssembly.pdf)
para o formato completo dos programas e a codificação das instruções.

## Colaboradores

![Contributors](https://readme-contribs.as93.net/contributors/Lulu-blue/so-multicore)


------------------------------------------------------------------------
