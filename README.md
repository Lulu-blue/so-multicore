# Simulador RISC 16-bits com Processamento Batch
![C++](https://img.shields.io/badge/Linguagem-C++-green.svg)
![Make](https://img.shields.io/badge/Compilacao-Make-orange)
  


--- 

Simulador de uma máquina **RISC de 16 bits**, desenvolvido em **C++17**
para a disciplina de Sistemas Operacionais.

O projeto implementa uma CPU modular, memória RAM, processamento em lote
(*batch*), loader, clock, métricas e execução de programas em Assembly.

### Características

-   Arquitetura RISC de 16 bits
-   8 registradores gerais (`R0`--`R7`)
-   Registradores `PC` e `IR`
-   Memória de 65.536 palavras de 16 bits
    -   Área protegida do sistema: `0x0000`--`0x01FF`
    -   Área de usuário a partir de `0x0200`
-   Execução sequencial de Jobs
-   Simulação de clock e acessos à RAM/disco
-   Geração de métricas em `output.dat`

### Documentação

- [Documentação Final](docs/SO_Documentação.pdf)
- [Manual da Máquina — Assembly](docs/SO_ManualAssembly.pdf)


##  Estrutura

``` text
.
├── docs/           # Documentação
├── loader/         # Batch, clock, parser, métricas e relatório
├── src/
│   ├── core/       # Núcleo de processamento e troca de contexto
│   ├── cpu/        # CPU, ULA, controle e registradores
│   ├── kernel/     # Kernel lockstep multicore e relógio global
│   ├── memory/     # MMU paginada e políticas FIFO/LRU
│   ├── metrics/    # Cálculo de métricas, CSVs e log cronológico de eventos
│   ├── process/    # PCB e tabela de páginas
│   ├── sched/      # Escalonadores FCFS, SJN, RR e Prioridade
│   ├── memory.*    # Memória principal
│   └── so.*        # Sistema
├── tests/          # Testes
├── main.cpp
├── Makefile
├── output.dat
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

Com argumentos, executa o **kernel multicore** determinístico em laço *lockstep*:
``` bash
./simulador --cores 2 --sched rr --mode p --quantum 3 --frames 16 --mem lru tests/job1_soma.txt tests/job2_vetor.txt tests/job3_loop.txt
```

Opções disponíveis:
- `--cores N`: número de núcleos (`>= 1`, padrão `1`)
- `--sched fcfs|sjn|rr|prio`: política de escalonamento (padrão `fcfs`)
- `--mode np|nonpreemptive|p|preemptive`: modo não preemptivo ou preemptivo (padrão `np`)
- `--quantum Q`: quantum em instruções no modo preemptivo (padrão `5`)
- `--frames N`: número de frames na MMU (`1..4064`, padrão `32`)
- `--mem fifo|lru`: política de substituição de páginas (padrão `lru`)
- `--log-dir DIR`: diretório de saída para os CSVs e `eventos.log` (padrão `logs`)
- `--no-logs`: executa sem gravar arquivos em disco
- `-h`, `--help`: exibe a ajuda da linha de comando

#### Métricas e logs gerados

Ao final de cada execução via kernel (exceto com `--no-logs`), são gravados 3 arquivos em `logs/` (ou no diretório definido por `--log-dir`):

- `logs/<sched>_<mode>_<cores>c_<mem>.csv`: 1 linha por processo (`pid`, `nome`, `estado`, `chegada`, `inicio`, `fim`, `retorno`, `espera`, `ciclosExecutando`, `instrucoes`, `despachos`, `trocasContexto`, `faltasPagina`).
- `logs/resumo.csv` (em modo *append*): configuração da rodada, `tempoTotal`, `esperaMedia`, `retornoMedio`, `utilizacaoMediaCPU`, `eficienciaMediaCPU`, `throughput`, `totalFaltasPagina`, `taxaFaltas`, `totalTrocasContexto`, `eficienciaNucleos` e `contadoresNucleos`.
- `logs/eventos.log`: cabeçalho com a configuração e eventos cronológicos de despacho, preempção por quantum, faltas de página/substituições (`FIFO`/`LRU`), término e aborto.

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
```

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

Os programas executados pelo simulador são representados por arquivos .txt compostos por instruções hexadecimais de 16 bits. Os endereços carregados em memória são relativos à base de usuário (0x0200).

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

Os endereços dos Jobs são relativos à base `0x0200`.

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

 ![Contributors](https://readme-contribs.as93.net/contributors/msjujubr/OperationalSystem)


------------------------------------------------------------------------
