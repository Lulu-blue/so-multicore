# ==============================================================================
# Makefile - Simulador de Sistema Operacional & CPU RISC 16-bits (Integração)
# Integra o Loader (clock-loader) com a CPU modular (RegisterBank/ULA/UC).
# ==============================================================================

# Compilador e Flags
CXX       := g++
CXXFLAGS  := -std=c++17 -Wall -Wextra -Wpedantic -O2 -I. -Isrc
LDFLAGS   :=

# Diretórios
SRC_DIR     := src
CPU_DIR     := $(SRC_DIR)/cpu
REG_DIR     := $(CPU_DIR)/registers
ULA_DIR     := $(CPU_DIR)/ula
CONTROL_DIR := $(CPU_DIR)/control
LOADER_DIR  := loader
PROCESS_DIR := $(SRC_DIR)/process
MEMORY_DIR  := $(SRC_DIR)/memory
CORE_DIR    := $(SRC_DIR)/core
SCHED_DIR   := $(SRC_DIR)/sched
KERNEL_DIR  := $(SRC_DIR)/kernel
METRICS_DIR := $(SRC_DIR)/metrics
TESTS_DIR   := src/cpu/test
BUILD_DIR   := build

# Executável principal
TARGET    := simulador

# Fontes dos módulos (excluindo main.cpp)
COMMON_SRCS := \
    $(SRC_DIR)/so.cpp \
    $(SRC_DIR)/memory.cpp \
    $(PROCESS_DIR)/pcb.cpp \
    $(MEMORY_DIR)/mmu.cpp \
    $(MEMORY_DIR)/substituicao.cpp \
    $(CORE_DIR)/core.cpp \
    $(SCHED_DIR)/escalonador.cpp \
    $(KERNEL_DIR)/kernel.cpp \
    $(METRICS_DIR)/logger.cpp \
    $(CONTROL_DIR)/control_unit.cpp \
    $(CPU_DIR)/cpu.cpp \
    $(REG_DIR)/register_bank.cpp \
    $(REG_DIR)/register_table.cpp \
    $(ULA_DIR)/ula.cpp \
    $(LOADER_DIR)/batch_manager.cpp \
    $(LOADER_DIR)/clock_core.cpp \
    $(LOADER_DIR)/metrics.cpp \
    $(LOADER_DIR)/parser.cpp \
    $(LOADER_DIR)/ram_loader.cpp \
    $(LOADER_DIR)/reporter.cpp

# Objetos correspondentes em build/
COMMON_OBJS := $(patsubst %.cpp, $(BUILD_DIR)/%.o, $(COMMON_SRCS))
MAIN_OBJ    := $(BUILD_DIR)/main.o

# Objetos específicos para testes
TEST_ULA_BIN     := $(BUILD_DIR)/test_ula
TEST_REG_BIN     := $(BUILD_DIR)/test_registers
TEST_CPU_BIN     := $(BUILD_DIR)/test_cpu
TEST_CONTROL_BIN := $(BUILD_DIR)/test_control_unit
TEST_MEM_BIN     := $(BUILD_DIR)/test_memoria
TEST_CPU_MEM_BIN := $(BUILD_DIR)/test_cpu_memoria
TEST_PCB_BIN     := $(BUILD_DIR)/test_pcb
TEST_MMU_BIN     := $(BUILD_DIR)/test_mmu
TEST_CORE_BIN    := $(BUILD_DIR)/test_core
TEST_SCHED_BIN   := $(BUILD_DIR)/test_escalonador
TEST_KERNEL_BIN  := $(BUILD_DIR)/test_kernel
TEST_LOGGER_BIN  := $(BUILD_DIR)/test_logger
TEST_JOBS_BIN    := $(BUILD_DIR)/test_jobs

# A ControlUnit acessa a memória paginada pela MMU
MMU_OBJS := $(BUILD_DIR)/$(MEMORY_DIR)/mmu.o \
            $(BUILD_DIR)/$(MEMORY_DIR)/substituicao.o \
            $(BUILD_DIR)/$(PROCESS_DIR)/pcb.o

.PHONY: all run test test_ula test_registers test_cpu test_control_unit test_memoria test_cpu_memoria test_pcb test_mmu test_core test_escalonador test_kernel test_logger test_jobs clean help

# Target padrão
all: $(TARGET)

# ------------------------------------------------------------------------------
# Regra de Ligação do Executável Principal
# ------------------------------------------------------------------------------
$(TARGET): $(MAIN_OBJ) $(COMMON_OBJS)
	@echo "==> Ligando executável: $@"
	$(CXX) $(CXXFLAGS) $^ -o $@ $(LDFLAGS)
	@echo "==> Compilação concluída com sucesso: ./$(TARGET)"

# ------------------------------------------------------------------------------
# Regra Genérica para Objetos C++ (.cpp -> .o)
# ------------------------------------------------------------------------------
$(BUILD_DIR)/%.o: %.cpp
	@mkdir -p $(dir $@)
	@echo "==> Compilando: $<"
	$(CXX) $(CXXFLAGS) -c $< -o $@

# ------------------------------------------------------------------------------
# Execução do Simulador (lote com os jobs padrão de tests/)
# ------------------------------------------------------------------------------
run: $(TARGET)
	@echo "==> Executando $(TARGET)..."
	@./$(TARGET)

# ------------------------------------------------------------------------------
# Testes Automatizados (suítes unitárias da CPU modular)
# ------------------------------------------------------------------------------
$(TEST_ULA_BIN): $(BUILD_DIR)/$(TESTS_DIR)/test_ula.o $(BUILD_DIR)/$(ULA_DIR)/ula.o
	@mkdir -p $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(TEST_REG_BIN): $(BUILD_DIR)/$(TESTS_DIR)/test_registers.o $(BUILD_DIR)/$(REG_DIR)/register_bank.o $(BUILD_DIR)/$(REG_DIR)/register_table.o
	@mkdir -p $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(TEST_CPU_BIN): $(BUILD_DIR)/$(TESTS_DIR)/test_cpu_integration.o $(COMMON_OBJS)
	@mkdir -p $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(TEST_CONTROL_BIN): $(BUILD_DIR)/$(TESTS_DIR)/test_control_unit.o \
                      $(BUILD_DIR)/$(CONTROL_DIR)/control_unit.o \
                      $(BUILD_DIR)/$(SRC_DIR)/memory.o \
                      $(BUILD_DIR)/$(REG_DIR)/register_bank.o \
                      $(BUILD_DIR)/$(ULA_DIR)/ula.o \
                      $(MMU_OBJS)
	@mkdir -p $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(TEST_MEM_BIN): $(BUILD_DIR)/tests/teste_memoria.o $(BUILD_DIR)/$(SRC_DIR)/memory.o
	@mkdir -p $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(TEST_CPU_MEM_BIN): $(BUILD_DIR)/tests/teste_cpu_memoria.o \
                      $(BUILD_DIR)/$(SRC_DIR)/memory.o \
                      $(BUILD_DIR)/$(CPU_DIR)/cpu.o \
                      $(BUILD_DIR)/$(CONTROL_DIR)/control_unit.o \
                      $(BUILD_DIR)/$(REG_DIR)/register_bank.o \
                      $(BUILD_DIR)/$(REG_DIR)/register_table.o \
                      $(BUILD_DIR)/$(ULA_DIR)/ula.o \
                      $(MMU_OBJS)
	@mkdir -p $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

# Passo 1 (Trabalho Final): PCB + diretivas do parser + geometria de paginação
$(TEST_PCB_BIN): $(BUILD_DIR)/tests/teste_pcb.o \
                  $(BUILD_DIR)/$(PROCESS_DIR)/pcb.o \
                  $(BUILD_DIR)/$(LOADER_DIR)/parser.o \
                  $(BUILD_DIR)/$(LOADER_DIR)/clock_core.o \
                  $(BUILD_DIR)/$(LOADER_DIR)/metrics.o \
                  $(BUILD_DIR)/$(REG_DIR)/register_bank.o
	@mkdir -p $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

# Passo 2: MMU, paginação sob demanda e substituição FIFO/LRU
$(TEST_MMU_BIN): $(BUILD_DIR)/tests/teste_mmu.o $(COMMON_OBJS)
	@mkdir -p $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

# Passo 3: núcleo e troca de contexto
$(TEST_CORE_BIN): $(BUILD_DIR)/tests/teste_core.o $(COMMON_OBJS)
	@mkdir -p $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

# Passo 4: escalonadores FCFS, SJN, RR e Prioridade
$(TEST_SCHED_BIN): $(BUILD_DIR)/tests/teste_escalonador.o $(COMMON_OBJS)
	@mkdir -p $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

# Passo 5: kernel lockstep multicore e isolamento de falhas
$(TEST_KERNEL_BIN): $(BUILD_DIR)/tests/teste_kernel.o $(COMMON_OBJS)
	@mkdir -p $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

# Passo 6: métricas, CSVs e log cronológico de eventos
$(TEST_LOGGER_BIN): $(BUILD_DIR)/tests/teste_logger.o $(COMMON_OBJS)
	@mkdir -p $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

# Passo 7: carga de trabalho (jobs em tests/jobs/)
$(TEST_JOBS_BIN): $(BUILD_DIR)/tests/teste_jobs.o $(COMMON_OBJS)
	@mkdir -p $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

test_ula: $(TEST_ULA_BIN)
	@echo ""
	@echo "--- Executando Testes da ULA ---"
	@./$(TEST_ULA_BIN)

test_registers: $(TEST_REG_BIN)
	@echo ""
	@echo "--- Executando Testes dos Registradores ---"
	@./$(TEST_REG_BIN)

test_cpu: $(TEST_CPU_BIN)
	@echo ""
	@echo "--- Executando Teste de Integração da CPU ---"
	@./$(TEST_CPU_BIN)

test_control_unit: $(TEST_CONTROL_BIN)
	@echo ""
	@echo "--- Executando Testes da Unidade de Controle ---"
	@./$(TEST_CONTROL_BIN)

test_memoria: $(TEST_MEM_BIN)
	@echo ""
	@echo "--- Executando Testes de Memoria ---"
	@./$(TEST_MEM_BIN)

test_cpu_memoria: $(TEST_CPU_MEM_BIN)
	@echo ""
	@echo "--- Executando Testes CPU + Memoria ---"
	@./$(TEST_CPU_MEM_BIN)

test_pcb: $(TEST_PCB_BIN)
	@echo ""
	@echo "--- Executando Testes do PCB (Passo 1) ---"
	@./$(TEST_PCB_BIN)

test_mmu: $(TEST_MMU_BIN)
	@echo ""
	@echo "--- Executando Testes da MMU (Passo 2) ---"
	@./$(TEST_MMU_BIN)

test_core: $(TEST_CORE_BIN)
	@echo ""
	@echo "--- Executando Testes do Nucleo (Passo 3) ---"
	@./$(TEST_CORE_BIN)

test_escalonador: $(TEST_SCHED_BIN)
	@echo ""
	@echo "--- Executando Testes dos Escalonadores (Passo 4) ---"
	@./$(TEST_SCHED_BIN)

test_kernel: $(TEST_KERNEL_BIN)
	@echo ""
	@echo "--- Executando Testes do Kernel (Passo 5) ---"
	@./$(TEST_KERNEL_BIN)

test_logger: $(TEST_LOGGER_BIN)
	@echo ""
	@echo "--- Executando Testes de Metricas e Logs (Passo 6) ---"
	@./$(TEST_LOGGER_BIN)

test_jobs: $(TEST_JOBS_BIN)
	@echo ""
	@echo "--- Executando Testes da Carga de Trabalho (Passo 7) ---"
	@./$(TEST_JOBS_BIN)

# Executa todos os testes
test: test_registers test_ula test_control_unit test_cpu test_memoria test_cpu_memoria test_pcb test_mmu test_core test_escalonador test_kernel test_logger test_jobs
	@echo ""
	@echo "=========================================="
	@echo "  TODOS OS TESTES PASSARAM COM SUCESSO!   "
	@echo "=========================================="

# ------------------------------------------------------------------------------
# Limpeza
# ------------------------------------------------------------------------------
clean:
	@echo "==> Limpando arquivos de build..."
	rm -rf $(BUILD_DIR) $(TARGET) output.dat log
	@echo "==> Limpeza concluída."

# ------------------------------------------------------------------------------
# Ajuda
# ------------------------------------------------------------------------------
help:
	@echo "Comandos disponíveis no Makefile:"
	@echo "  make                - Compila o simulador (loader + CPU modular)"
	@echo "  make run            - Compila e executa o lote de jobs padrão"
	@echo "  make test           - Compila e executa todas as suítes de teste"
	@echo "  make test_ula       - Executa apenas os testes unitários da ULA"
	@echo "  make test_registers - Executa apenas os testes dos Registradores"
	@echo "  make test_control_unit - Executa apenas os testes da Unidade de Controle"
	@echo "  make test_cpu       - Executa o teste de integração da CPU"
	@echo "  make test_memoria   - Executa os testes unitários de Memória"
	@echo "  make test_cpu_memoria - Executa os testes de integração CPU + Memória"
	@echo "  make test_pcb       - Executa os testes do PCB, diretivas e paginacao (Passo 1)"
	@echo "  make test_mmu       - Executa os testes da MMU e de FIFO/LRU (Passo 2)"
	@echo "  make test_core      - Executa os testes do nucleo e da troca de contexto (Passo 3)"
	@echo "  make test_escalonador - Executa os testes dos escalonadores (Passo 4)"
	@echo "  make test_kernel    - Executa os testes do kernel multicore (Passo 5)"
	@echo "  make test_logger    - Executa os testes de metricas e logs (Passo 6)"
	@echo "  make test_jobs      - Executa os testes da carga de trabalho (Passo 7)"
	@echo "  make clean          - Remove os binários e diretório de build"
	@echo "  make help           - Exibe esta mensagem de ajuda"
