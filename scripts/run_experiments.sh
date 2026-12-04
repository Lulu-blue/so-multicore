#!/usr/bin/env bash
# ==============================================================================
# run_experiments.sh — Bateria automatizada de experimentos do Simulador Multicore
#
# Executa:
#   1. Compilacao do simulador via Make
#   2. Baseline single-core original (modo legado BatchManager -> results/baseline/output.dat)
#      e baseline equivalente via Kernel (--cores 1 --sched fcfs --mode np)
#   3. Matriz principal: 4 politicas x 2 modos (np, p Q=5) x {1,2,4,8} nucleos x {fifo,lru}
#      com 32 frames (padrao DP-04; forca substituicoes reais de pagina) sobre tests/jobs/*.txt
#   4. Variacao de frames: {4,8,12,16,24,32} comparando FIFO vs LRU
#   5. Variacao de quantum no RR: Q in {2,5,10,20} (+ referencia np / Q=inf)
#   6. Consolidacao e tabela comparativa frente ao baseline em results/
# ==============================================================================

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
cd "${ROOT_DIR}"

# ------------------------------------------------------------------------------
# Parametros configuraveis dos experimentos
# (DP-04: 32 frames = 512 palavras de usuario; forca substituicoes reais em multicore/RR
#  sem mascarar o speedup por thrashing severo)
# ------------------------------------------------------------------------------
FRAMES_PADRAO="${FRAMES_PADRAO:-32}"
QUANTUM_PADRAO="${QUANTUM_PADRAO:-5}"

POLITICAS=(fcfs sjn rr prio)
MODOS=(np p)
NUCLEOS=(1 2 4 8)
POLITICAS_MEM=(fifo lru)
LISTA_FRAMES=(4 8 12 16 24 32)
LISTA_QUANTUMS=(2 5 10 20)

RESULTS_DIR="results"
BASELINE_DIR="${RESULTS_DIR}/baseline"
LOGS_PRINCIPAL_DIR="${RESULTS_DIR}/logs_principal"
LOGS_FRAMES_DIR="${RESULTS_DIR}/logs_frames"
LOGS_QUANTUM_DIR="${RESULTS_DIR}/logs_quantum"

JOBS_LEGADO=(
    "tests/job1_soma.txt"
    "tests/job2_vetor.txt"
    "tests/job3_loop.txt"
)

# Ordem deterministica dos jobs da carga de trabalho (job01..job12)
JOBS_LOTE=()
while IFS= read -r job_path; do
    JOBS_LOTE+=("${job_path}")
done < <(LC_ALL=C ls -1 tests/jobs/*.txt)

if [[ ${#JOBS_LOTE[@]} -eq 0 ]]; then
    echo "Erro: nenhum arquivo encontrado em tests/jobs/*.txt" >&2
    exit 1
fi

# ------------------------------------------------------------------------------
# Deteccao portavel de Make, C++ e Python (Linux, macOS, WSL e Git Bash/MinGW)
# ------------------------------------------------------------------------------
detectar_ferramentas() {
    if command -v make >/dev/null 2>&1; then
        MAKE_CMD="make"
    elif command -v mingw32-make >/dev/null 2>&1; then
        MAKE_CMD="mingw32-make"
    else
        echo "Erro: nem 'make' nem 'mingw32-make' foram encontrados no PATH." >&2
        exit 1
    fi

    if command -v g++ >/dev/null 2>&1; then
        CXX_CMD="g++"
    elif command -v x86_64-w64-mingw32-g++ >/dev/null 2>&1; then
        CXX_CMD="x86_64-w64-mingw32-g++"
    else
        echo "Erro: compilador g++ nao encontrado no PATH." >&2
        exit 1
    fi

    # Garante que as bibliotecas runtime do compilador escolhido tenham precedencia no PATH
    CXX_BIN_DIR="$(dirname "$(command -v "${CXX_CMD}")")"
    export PATH="${CXX_BIN_DIR}:${PATH}"

    PYTHON_CMD=""
    for cand in python3 python; do
        if command -v "${cand}" >/dev/null 2>&1 && "${cand}" -c "import sys" >/dev/null 2>&1; then
            PYTHON_CMD="${cand}"
            break
        fi
    done
}

extrair_metricas_baseline_legado() {
    local output_dat="$1"
    local csv_saida="$2"

    awk '
        BEGIN {
            job = 0
            soma_inst = 0
            soma_ram = 0
            soma_disco = 0
            soma_clock = 0
            soma_espera = 0
            soma_retorno = 0
            clock_acumulado = 0
            print "job,instrucoes,acessosRAM,acessosDisco,clockJob,inicio,fim,retorno,espera,throughput"
        }
        /^Instrucoes Executadas:/ { inst = $3 + 0 }
        /^Acessos a Memoria \(RAM\):/ { ram = $5 + 0 }
        /^Acessos ao Disco \(I\/O\):/ { disco = $5 + 0 }
        /^CLOCK TOTAL DESTE JOB:/ {
            clock_job = $5 + 0
            job++
            inicio = clock_acumulado
            fim = inicio + clock_job
            retorno = fim
            espera = inicio
            clock_acumulado = fim

            soma_inst += inst
            soma_ram += ram
            soma_disco += disco
            soma_clock += clock_job
            soma_espera += espera
            soma_retorno += retorno

            printf "job%d,%d,%d,%d,%d,%d,%d,%d,%d,%.6f\n",
                job, inst, ram, disco, clock_job, inicio, fim, retorno, espera,
                (clock_job > 0 ? 1.0 / clock_job : 0.0)
        }
        END {
            if (job > 0) {
                printf "TOTAL_LOTE,%d,%d,%d,%d,0,%d,%.4f,%.4f,%.6f\n",
                    soma_inst, soma_ram, soma_disco, soma_clock, soma_clock,
                    soma_retorno / job, soma_espera / job,
                    (soma_clock > 0 ? job / soma_clock : 0.0)
            }
        }
    ' "${output_dat}" > "${csv_saida}"
}

gerar_comparacao_baseline() {
    local csv_principal="$1"
    local csv_saida="$2"

    awk -F',' '
        BEGIN {
            OFS = ","
            print "sched,mode,quantum,cores,frames,mem,tempoTotal,tempoBaseline,speedup,eficienciaSpeedupPct,ganhoTempoPct,esperaMedia,esperaBaseline,reducaoEsperaPct,retornoMedio,retornoBaseline,reducaoRetornoPct,throughput,throughputBaseline,ganhoThroughput,utilizacaoMediaCPU,eficienciaMediaCPU,totalFaltasPagina,taxaFaltas,totalTrocasContexto"
        }
        NR == 1 { next }
        {
            # Guarda as linhas na primeira passagem em memoria
            n++
            linhas[n] = $0
            sched = $1; mode = $2; cores = $4 + 0; mem = $6
            if (sched == "fcfs" && mode == "np" && cores == 1) {
                base_tempo[mem]   = $10 + 0
                base_espera[mem]  = $11 + 0
                base_retorno[mem] = $12 + 0
                base_tp[mem]      = $15 + 0
            }
        }
        END {
            for (i = 1; i <= n; i++) {
                split(linhas[i], c, ",")
                sched = c[1]; mode = c[2]; quantum = c[3]; cores = c[4] + 0
                frames = c[5]; mem = c[6]
                tempo = c[10] + 0; espera = c[11] + 0; retorno = c[12] + 0
                util = c[13] + 0; efic = c[14] + 0; tp = c[15] + 0
                faltas = c[17] + 0; taxa = c[18] + 0; trocas = c[22] + 0

                bt = base_tempo[mem]
                be = base_espera[mem]
                br = base_retorno[mem]
                btp = base_tp[mem]

                speedup = (tempo > 0 ? bt / tempo : 0.0)
                ef_sp   = (cores > 0 ? (speedup / cores) * 100.0 : 0.0)
                ganho_t = (bt > 0 ? ((bt - tempo) / bt) * 100.0 : 0.0)
                red_esp = (be > 0 ? ((be - espera) / be) * 100.0 : 0.0)
                red_ret = (br > 0 ? ((br - retorno) / br) * 100.0 : 0.0)
                ganho_tp = (btp > 0 ? tp / btp : 0.0)

                printf "%s,%s,%s,%d,%s,%s,%d,%d,%.4f,%.2f,%.2f,%.4f,%.4f,%.2f,%.4f,%.4f,%.2f,%.6f,%.6f,%.4f,%.2f,%.2f,%d,%.6f,%d\n",
                    sched, mode, quantum, cores, frames, mem,
                    tempo, bt, speedup, ef_sp, ganho_t,
                    espera, be, red_esp,
                    retorno, br, red_ret,
                    tp, btp, ganho_tp,
                    util, efic, faltas, taxa, trocas
            }
        }
    ' "${csv_principal}" > "${csv_saida}"
}

echo "========================================================================="
echo "  SIMULADOR MULTICORE RISC 16-BITS — BATERIA DE EXPERIMENTOS (PASSO 8)"
echo "========================================================================="

detectar_ferramentas

# ------------------------------------------------------------------------------
# 1. Compilacao
# ------------------------------------------------------------------------------
echo "[1/6] Compilando o simulador (${MAKE_CMD}, CXX=${CXX_CMD})..."
if [[ "${CXX_CMD}" == "g++" ]]; then
    "${MAKE_CMD}"
else
    "${MAKE_CMD}" CXX="${CXX_CMD}"
fi

if [[ -x "./simulador" ]]; then
    SIM="./simulador"
elif [[ -x "./simulador.exe" ]]; then
    SIM="./simulador.exe"
else
    echo "Erro: executavel ./simulador nao encontrado apos a compilacao." >&2
    exit 1
fi
echo "      Executavel pronto: ${SIM}"

# ------------------------------------------------------------------------------
# Preparacao dos diretorios de resultados
# ------------------------------------------------------------------------------
mkdir -p "${RESULTS_DIR}" "${BASELINE_DIR}" "${RESULTS_DIR}/graficos"
rm -rf "${LOGS_PRINCIPAL_DIR}" "${LOGS_FRAMES_DIR}" "${LOGS_QUANTUM_DIR}"
mkdir -p "${LOGS_PRINCIPAL_DIR}" "${LOGS_FRAMES_DIR}" "${LOGS_QUANTUM_DIR}"

# ------------------------------------------------------------------------------
# 2. Baseline single-core original (legado) e baseline equivalente via Kernel
# ------------------------------------------------------------------------------
echo "[2/6] Gerando baseline single-core em ${BASELINE_DIR}/..."
rm -f output.dat "${BASELINE_DIR}/output.dat" \
      "${BASELINE_DIR}/baseline_legado.csv" \
      "${BASELINE_DIR}/resumo.csv" \
      "${BASELINE_DIR}/baseline_kernel_3jobs.csv" \
      "${BASELINE_DIR}/baseline_kernel_12jobs.csv"

# 2a) Modo legado (BatchManager) sobre os 3 jobs originais
"${SIM}" > "${BASELINE_DIR}/baseline_legado.stdout.txt"
if [[ ! -f output.dat ]]; then
    echo "Erro: modo legado nao gerou output.dat." >&2
    exit 1
fi
cp output.dat "${BASELINE_DIR}/output.dat"
extrair_metricas_baseline_legado "${BASELINE_DIR}/output.dat" "${BASELINE_DIR}/baseline_legado.csv"

# 2b) Baseline equivalente via Kernel sobre os mesmos 3 jobs originais
rm -rf "${BASELINE_DIR}/logs_3jobs"
"${SIM}" --cores 1 --sched fcfs --mode np --frames 32 --mem lru \
    --log-dir "${BASELINE_DIR}/logs_3jobs" "${JOBS_LEGADO[@]}" \
    > "${BASELINE_DIR}/baseline_kernel_3jobs.stdout.txt"
cp "${BASELINE_DIR}/logs_3jobs/resumo.csv" "${BASELINE_DIR}/baseline_kernel_3jobs.csv"

# 2c) Baseline equivalente via Kernel sobre o lote completo (12 jobs, 16 frames)
rm -rf "${BASELINE_DIR}/logs_12jobs"
for mem in "${POLITICAS_MEM[@]}"; do
    "${SIM}" --cores 1 --sched fcfs --mode np --frames "${FRAMES_PADRAO}" --mem "${mem}" \
        --log-dir "${BASELINE_DIR}/logs_12jobs" "${JOBS_LOTE[@]}" >/dev/null
done
cp "${BASELINE_DIR}/logs_12jobs/resumo.csv" "${BASELINE_DIR}/baseline_kernel_12jobs.csv"
echo "      Baseline salvo em ${BASELINE_DIR}/ (output.dat, legado e equivalentes 3/12 jobs)."

# ------------------------------------------------------------------------------
# 3. Matriz principal: 4 politicas x 2 modos x {1,2,4,8} nucleos x {fifo,lru}
# ------------------------------------------------------------------------------
TOTAL_PRINCIPAL=$(( ${#POLITICAS[@]} * ${#MODOS[@]} * ${#NUCLEOS[@]} * ${#POLITICAS_MEM[@]} ))
echo "[3/6] Executando matriz principal (${TOTAL_PRINCIPAL} combinacoes, frames=${FRAMES_PADRAO}, Q=${QUANTUM_PADRAO})..."

CONTADOR=0
for sched in "${POLITICAS[@]}"; do
    for mode in "${MODOS[@]}"; do
        for cores in "${NUCLEOS[@]}"; do
            for mem in "${POLITICAS_MEM[@]}"; do
                CONTADOR=$((CONTADOR + 1))
                ARGS=(
                    --cores "${cores}"
                    --sched "${sched}"
                    --mode "${mode}"
                    --frames "${FRAMES_PADRAO}"
                    --mem "${mem}"
                    --log-dir "${LOGS_PRINCIPAL_DIR}"
                )
                if [[ "${mode}" == "p" ]]; then
                    ARGS+=(--quantum "${QUANTUM_PADRAO}")
                fi

                "${SIM}" "${ARGS[@]}" "${JOBS_LOTE[@]}" >/dev/null

                # Salva um log de eventos representativo (multicore preemptivo LRU)
                if [[ "${sched}" == "rr" && "${mode}" == "p" && "${cores}" == "4" && "${mem}" == "lru" ]]; then
                    cp "${LOGS_PRINCIPAL_DIR}/eventos.log" "${RESULTS_DIR}/eventos_rr_p_4c_lru.log"
                fi
            done
        done
    done
done
cp "${LOGS_PRINCIPAL_DIR}/resumo.csv" "${RESULTS_DIR}/experimentos_principal.csv"
echo "      Concluido: ${CONTADOR}/${TOTAL_PRINCIPAL} execucoes -> ${RESULTS_DIR}/experimentos_principal.csv"

# ------------------------------------------------------------------------------
# 4. Bateria de variacao de frames: FIFO vs LRU
# ------------------------------------------------------------------------------
TOTAL_FRAMES=$(( ${#LISTA_FRAMES[@]} * ${#POLITICAS_MEM[@]} * 2 ))
echo "[4/6] Executando variacao de frames (${TOTAL_FRAMES} execucoes: frames={${LISTA_FRAMES[*]}})..."

# 4a) Cenario multicore principal: 4 nucleos, RR preemptivo Q=5
for frames in "${LISTA_FRAMES[@]}"; do
    for mem in "${POLITICAS_MEM[@]}"; do
        "${SIM}" --cores 4 --sched rr --mode p --quantum "${QUANTUM_PADRAO}" \
            --frames "${frames}" --mem "${mem}" \
            --log-dir "${LOGS_FRAMES_DIR}" "${JOBS_LOTE[@]}" >/dev/null
    done
done

# 4b) Cenario single-core de referencia: 1 nucleo, FCFS nao preemptivo
for frames in "${LISTA_FRAMES[@]}"; do
    for mem in "${POLITICAS_MEM[@]}"; do
        "${SIM}" --cores 1 --sched fcfs --mode np \
            --frames "${frames}" --mem "${mem}" \
            --log-dir "${LOGS_FRAMES_DIR}" "${JOBS_LOTE[@]}" >/dev/null
    done
done

cp "${LOGS_FRAMES_DIR}/resumo.csv" "${RESULTS_DIR}/experimentos_frames.csv"
echo "      Concluido -> ${RESULTS_DIR}/experimentos_frames.csv"

# ------------------------------------------------------------------------------
# 5. Bateria de variacao de quantum no RR
# ------------------------------------------------------------------------------
echo "[5/6] Executando variacao de quantum no RR (Q={${LISTA_QUANTUMS[*]}} + ref. NP, cores={1,4})..."

for cores in 1 4; do
    for q in "${LISTA_QUANTUMS[@]}"; do
        "${SIM}" --cores "${cores}" --sched rr --mode p --quantum "${q}" \
            --frames "${FRAMES_PADRAO}" --mem lru \
            --log-dir "${LOGS_QUANTUM_DIR}" "${JOBS_LOTE[@]}" >/dev/null
    done
    # Referencia nao preemptiva (quantum infinito = FCFS)
    "${SIM}" --cores "${cores}" --sched rr --mode np \
        --frames "${FRAMES_PADRAO}" --mem lru \
        --log-dir "${LOGS_QUANTUM_DIR}" "${JOBS_LOTE[@]}" >/dev/null
done

cp "${LOGS_QUANTUM_DIR}/resumo.csv" "${RESULTS_DIR}/experimentos_quantum.csv"
echo "      Concluido -> ${RESULTS_DIR}/experimentos_quantum.csv"

# ------------------------------------------------------------------------------
# 6. Consolidacao da tabela comparativa com o baseline single-core
# ------------------------------------------------------------------------------
echo "[6/6] Gerando comparacao consolidada com o baseline..."
gerar_comparacao_baseline \
    "${RESULTS_DIR}/experimentos_principal.csv" \
    "${RESULTS_DIR}/comparacao_baseline.csv"

echo "      Concluido -> ${RESULTS_DIR}/comparacao_baseline.csv"
echo ""
echo "Resumo dos arquivos gerados em ${RESULTS_DIR}/:"
echo "  - ${BASELINE_DIR}/output.dat"
echo "  - ${BASELINE_DIR}/baseline_legado.csv"
echo "  - ${BASELINE_DIR}/baseline_kernel_3jobs.csv"
echo "  - ${BASELINE_DIR}/baseline_kernel_12jobs.csv"
echo "  - ${RESULTS_DIR}/experimentos_principal.csv"
echo "  - ${RESULTS_DIR}/experimentos_frames.csv"
echo "  - ${RESULTS_DIR}/experimentos_quantum.csv"
echo "  - ${RESULTS_DIR}/comparacao_baseline.csv"
echo "  - ${RESULTS_DIR}/eventos_rr_p_4c_lru.log"
echo ""
if [[ -n "${PYTHON_CMD}" ]]; then
    echo "Proximo passo: ${PYTHON_CMD} scripts/plot.py"
else
    echo "Proximo passo: python3 scripts/plot.py"
fi
echo "========================================================================="

