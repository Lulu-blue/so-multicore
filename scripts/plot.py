#!/usr/bin/env python3
"""Gera os graficos do artigo em results/graficos/ a partir dos CSVs de run_experiments.sh."""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
import pandas as pd


# Paleta acessivel (Okabe-Ito) com alto contraste em cor e escala de cinza
CORES_POLITICAS = {
    "fcfs": "#0072B2",  # azul
    "sjn":  "#009E73",  # verde
    "rr":   "#D55E00",  # laranja-avermelhado
    "prio": "#CC79A7",  # magenta
}

ROTULOS_POLITICAS = {
    "fcfs": "FCFS",
    "sjn":  "SJN",
    "rr":   "RR",
    "prio": "Prioridade",
}

MARCADORES_POLITICAS = {
    "fcfs": "o",
    "sjn":  "s",
    "rr":   "^",
    "prio": "D",
}

ESTILOS_POLITICAS = {
    "fcfs": "-",
    "sjn":  "--",
    "rr":   "-.",
    "prio": ":",
}

ORDEM_POLITICAS = ["fcfs", "sjn", "rr", "prio"]


def configurar_estilo_ieee() -> None:
    plt.rcParams.update({
        "font.family": "serif",
        "font.serif": ["DejaVu Serif", "Times New Roman", "Times"],
        "font.size": 8.5,
        "axes.titlesize": 9.5,
        "axes.titleweight": "bold",
        "axes.labelsize": 8.5,
        "xtick.labelsize": 8.0,
        "ytick.labelsize": 8.0,
        "legend.fontsize": 7.6,
        "legend.frameon": True,
        "legend.framealpha": 0.92,
        "legend.edgecolor": "#CCCCCC",
        "axes.edgecolor": "#333333",
        "axes.linewidth": 0.7,
        "axes.grid": True,
        "grid.color": "#CCCCCC",
        "grid.linestyle": "--",
        "grid.linewidth": 0.5,
        "grid.alpha": 0.7,
        "lines.linewidth": 1.5,
        "lines.markersize": 5.0,
        "pdf.fonttype": 42,   # TrueType embutido (compativel com IEEE PDF eXpress)
        "ps.fonttype": 42,
        "figure.dpi": 150,
        "savefig.dpi": 300,
        "savefig.bbox": "tight",
        "savefig.pad_inches": 0.06,
    })


def limpar_eixos(ax: plt.Axes, eixo_grid: str = "y") -> None:
    ax.spines["top"].set_visible(False)
    ax.spines["right"].set_visible(False)
    ax.set_axisbelow(True)
    ax.grid(axis=eixo_grid, linestyle="--", linewidth=0.5, alpha=0.65)
    if eixo_grid == "y":
        ax.grid(axis="x", visible=False)
    elif eixo_grid == "x":
        ax.grid(axis="y", visible=False)


def salvar_figura(fig: plt.Figure, out_dir: Path, nome_base: str) -> None:
    out_dir.mkdir(parents=True, exist_ok=True)
    fig.savefig(out_dir / f"{nome_base}.pdf", format="pdf")
    fig.savefig(out_dir / f"{nome_base}.png", format="png", dpi=300)
    plt.close(fig)


def parse_eficiencia_nucleos(texto: str) -> list[tuple[str, float]]:
    """Converte 'C0:98.10%;C1:92.30%' em [('C0', 98.10), ('C1', 92.30)]."""
    resultado: list[tuple[str, float]] = []
    if not isinstance(texto, str) or not texto.strip():
        return resultado
    for item in texto.split(";"):
        item = item.strip()
        if ":" not in item:
            continue
        rotulo, val = item.split(":", 1)
        val = val.strip().rstrip("%")
        resultado.append((rotulo.strip(), float(val)))
    return resultado


def ordenar_por_quantum(df: pd.DataFrame) -> pd.DataFrame:
    # quantum 0 = nao preemptivo: fica por ultimo
    return df.sort_values("quantum", key=lambda q: q.replace(0, np.inf))


def plot_espera_retorno(df_principal: pd.DataFrame, out_dir: Path) -> None:
    df = df_principal[df_principal["mem"] == "lru"].copy()

    cenarios = [
        (1, "np", "1 núcleo (NP)",       "#0072B2", ""),
        (1, "p",  "1 núcleo (Preemp.)",  "#56B4E9", "//"),
        (4, "np", "4 núcleos (NP)",      "#009E73", ""),
        (4, "p",  "4 núcleos (Preemp.)", "#E69F00", "//"),
    ]

    fig, axes = plt.subplots(1, 2, figsize=(7.16, 3.25), sharey=False)
    x = np.arange(len(ORDEM_POLITICAS))
    largura = 0.19

    metricas = [
        ("esperaMedia",  "(a) Tempo médio de espera",  "Tempo médio de espera (ciclos)"),
        ("retornoMedio", "(b) Tempo médio de retorno", "Tempo médio de retorno (ciclos)"),
    ]

    for ax, (col, titulo, ylabel) in zip(axes, metricas):
        limpar_eixos(ax, "y")
        ymax = 0.0
        for idx, (cores, mode, rotulo, cor, hatch) in enumerate(cenarios):
            valores = []
            for pol in ORDEM_POLITICAS:
                sub = df[(df["sched"] == pol) & (df["cores"] == cores) & (df["mode"] == mode)]
                valores.append(float(sub[col].iloc[0]) if not sub.empty else 0.0)
            desloc = (idx - 1.5) * largura
            barras = ax.bar(
                x + desloc,
                valores,
                width=largura * 0.94,
                label=rotulo,
                color=cor,
                edgecolor="#222222",
                linewidth=0.5,
                hatch=hatch,
            )
            ymax = max(ymax, max(valores) if valores else 0.0)
            for b, v in zip(barras, valores):
                ax.annotate(
                    f"{v:,.0f}".replace(",", "."),
                    xy=(b.get_x() + b.get_width() / 2.0, v),
                    xytext=(0, 2),
                    textcoords="offset points",
                    ha="center",
                    va="bottom",
                    fontsize=5.8,
                    rotation=90,
                )

        ax.set_title(titulo, pad=8)
        ax.set_ylabel(ylabel)
        ax.set_xticks(x)
        ax.set_xticklabels([ROTULOS_POLITICAS[p] for p in ORDEM_POLITICAS])
        ax.set_ylim(0, ymax * 1.24)

    handles, labels = axes[0].get_legend_handles_labels()
    fig.legend(
        handles,
        labels,
        loc="upper center",
        bbox_to_anchor=(0.5, 1.03),
        ncol=4,
        columnspacing=1.1,
        handletextpad=0.5,
    )
    fig.tight_layout(rect=[0, 0, 1, 0.92])
    salvar_figura(fig, out_dir, "espera_retorno_politicas")


def plot_speedup(df_comp: pd.DataFrame, out_dir: Path) -> None:
    df = df_comp[df_comp["mem"] == "lru"].copy()
    nucleos = sorted(df["cores"].unique())

    fig, axes = plt.subplots(1, 2, figsize=(7.16, 3.15), sharey=True)
    modos_info = [
        ("np", "(a) Modo não preemptivo (NP)"),
        ("p",  "(b) Modo preemptivo (Q = 5)"),
    ]

    for ax, (mode, titulo) in zip(axes, modos_info):
        limpar_eixos(ax, "both")
        ax.plot(
            nucleos,
            nucleos,
            color="#555555",
            linestyle="--",
            linewidth=1.1,
            label="Ideal (S = n)",
        )
        ax.axhline(
            1.0,
            color="#888888",
            linestyle=":",
            linewidth=1.1,
            label="Baseline (1 núcleo, FCFS NP)",
        )

        sub_m = df[df["mode"] == mode]
        anotacoes: list[tuple[float, str, str]] = []
        for pol in ORDEM_POLITICAS:
            sub = sub_m[sub_m["sched"] == pol].sort_values("cores")
            ax.plot(
                sub["cores"],
                sub["speedup"],
                color=CORES_POLITICAS[pol],
                marker=MARCADORES_POLITICAS[pol],
                linestyle=ESTILOS_POLITICAS[pol],
                label=ROTULOS_POLITICAS[pol],
            )
            if not sub.empty:
                if mode == "np" and pol == "rr":
                    continue  # RR NP coincide exatamente com FCFS NP
                ultimo = sub.iloc[-1]
                anotacoes.append((float(ultimo["speedup"]), f"{ultimo['speedup']:.2f}×", CORES_POLITICAS[pol]))

        # Posiciona rotulos no maior n em ordem crescente sem sobreposicao
        anotacoes.sort(key=lambda item: item[0])
        min_gap = 0.42
        y_pos = [a[0] for a in anotacoes]
        for i in range(1, len(y_pos)):
            if y_pos[i] - y_pos[i - 1] < min_gap:
                y_pos[i] = y_pos[i - 1] + min_gap
        for (y_real, texto, cor), y_lbl in zip(anotacoes, y_pos):
            ax.annotate(
                texto,
                xy=(max(nucleos), y_real),
                xytext=(max(nucleos) + 0.28, y_lbl),
                fontsize=6.8,
                color=cor,
                fontweight="bold",
                va="center",
            )

        ax.set_title(titulo, pad=7)
        ax.set_xlabel("Número de núcleos (n)")
        ax.set_xticks(nucleos)
        ax.set_xlim(0.6, max(nucleos) + 1.55)
        ax.set_ylim(0, max(nucleos) + 0.5)

    axes[0].set_ylabel("Speedup ($T_1 / T_n$)")
    handles, labels = axes[0].get_legend_handles_labels()
    fig.legend(
        handles,
        labels,
        loc="upper center",
        bbox_to_anchor=(0.5, 1.04),
        ncol=3,
        columnspacing=1.2,
    )
    fig.tight_layout(rect=[0, 0, 1, 0.89])
    salvar_figura(fig, out_dir, "speedup_nucleos")


def plot_throughput(df_comp: pd.DataFrame, out_dir: Path) -> None:
    df = df_comp[df_comp["mem"] == "lru"].copy()
    df["tp_mil"] = df["throughput"] * 1000.0
    tp_base = float(df["throughputBaseline"].iloc[0]) * 1000.0
    nucleos = sorted(df["cores"].unique())

    fig, axes = plt.subplots(1, 2, figsize=(7.16, 3.10), sharey=True)
    modos_info = [
        ("np", "(a) Modo não preemptivo (NP)"),
        ("p",  "(b) Modo preemptivo (Q = 5)"),
    ]

    ymax = df["tp_mil"].max() * 1.16

    for ax, (mode, titulo) in zip(axes, modos_info):
        limpar_eixos(ax, "both")
        ax.axhline(
            tp_base,
            color="#666666",
            linestyle=":",
            linewidth=1.2,
            label=f"Baseline single-core ({tp_base:.2f})",
        )

        sub_m = df[df["mode"] == mode]
        for pol in ORDEM_POLITICAS:
            sub = sub_m[sub_m["sched"] == pol].sort_values("cores")
            ax.plot(
                sub["cores"],
                sub["tp_mil"],
                color=CORES_POLITICAS[pol],
                marker=MARCADORES_POLITICAS[pol],
                linestyle=ESTILOS_POLITICAS[pol],
                label=ROTULOS_POLITICAS[pol],
            )

        ax.set_title(titulo, pad=7)
        ax.set_xlabel("Número de núcleos (n)")
        ax.set_xticks(nucleos)
        ax.set_xlim(0.7, max(nucleos) + 0.4)
        ax.set_ylim(0, ymax)

    axes[0].set_ylabel("Throughput (processos / 1.000 ciclos)")
    handles, labels = axes[0].get_legend_handles_labels()
    fig.legend(
        handles,
        labels,
        loc="upper center",
        bbox_to_anchor=(0.5, 1.04),
        ncol=5,
        columnspacing=0.9,
        handletextpad=0.4,
    )
    fig.tight_layout(rect=[0, 0, 1, 0.90])
    salvar_figura(fig, out_dir, "throughput_nucleos")


def plot_eficiencia_nucleos(df_principal: pd.DataFrame, out_dir: Path) -> None:
    df = df_principal[df_principal["mem"] == "lru"].copy()

    fig, axes = plt.subplots(
        1,
        3,
        figsize=(7.16, 2.95),
        sharey=True,
        gridspec_kw={"width_ratios": [1.0, 1.5, 2.5]},
    )

    series = [
        ("sjn", "np", "SJN (NP)",        "#009E73", ""),
        ("rr",  "p",  "RR (Preemp. Q=5)", "#D55E00", "//"),
    ]

    for ax, n_cores in zip(axes, [2, 4, 8]):
        limpar_eixos(ax, "y")
        x = np.arange(n_cores)
        largura = 0.36

        for idx, (pol, mode, rotulo, cor, hatch) in enumerate(series):
            sub = df[(df["sched"] == pol) & (df["mode"] == mode) & (df["cores"] == n_cores)]
            if sub.empty:
                continue
            pares = parse_eficiencia_nucleos(sub["eficienciaNucleos"].iloc[0])
            vals = [v for _, v in pares]
            media = float(sub["eficienciaMediaCPU"].iloc[0])
            desloc = (idx - 0.5) * largura

            barras = ax.bar(
                x + desloc,
                vals,
                width=largura * 0.92,
                color=cor,
                edgecolor="#222222",
                linewidth=0.5,
                hatch=hatch,
                label=rotulo,
            )
            ax.axhline(media, color=cor, linestyle="--", linewidth=0.9, alpha=0.8)

            if n_cores <= 4:
                for b, v in zip(barras, vals):
                    ax.annotate(
                        f"{v:.0f}%",
                        xy=(b.get_x() + b.get_width() / 2.0, v),
                        xytext=(0, 3),
                        textcoords="offset points",
                        ha="center",
                        va="bottom",
                        fontsize=5.7,
                        bbox=dict(facecolor="white", alpha=0.78, edgecolor="none", pad=0.5),
                    )

        ax.set_title(f"{n_cores} núcleos", pad=7)
        ax.set_xticks(x)
        ax.set_xticklabels([f"C{i}" for i in range(n_cores)])
        ax.set_ylim(0, 112)

    axes[0].set_ylabel("Eficiência útil por núcleo (%)")
    handles, labels = axes[0].get_legend_handles_labels()
    fig.legend(
        handles,
        labels,
        loc="upper center",
        bbox_to_anchor=(0.5, 1.04),
        ncol=2,
        columnspacing=1.5,
    )
    fig.tight_layout(rect=[0, 0, 1, 0.90])
    salvar_figura(fig, out_dir, "eficiencia_nucleos")


def plot_page_faults_frames(df_frames: pd.DataFrame, out_dir: Path) -> None:
    fig, axes = plt.subplots(1, 2, figsize=(7.16, 3.15), sharey=False)

    paineis = [
        (4, "rr",   "p",  "(a) Multicore (4 núcleos, RR Preemp., Q = 5)"),
        (1, "fcfs", "np", "(b) Single-core (1 núcleo, FCFS NP)"),
    ]

    cores_mem = {"fifo": "#D55E00", "lru": "#0072B2"}
    marc_mem = {"fifo": "s", "lru": "o"}
    estilo_mem = {"fifo": "--", "lru": "-"}

    for ax, (cores, sched, mode, titulo) in zip(axes, paineis):
        limpar_eixos(ax, "both")
        sub = df_frames[
            (df_frames["cores"] == cores)
            & (df_frames["sched"] == sched)
            & (df_frames["mode"] == mode)
        ].sort_values("frames")

        frames_vals = sorted(sub["frames"].unique())
        fifo_s = sub[sub["mem"] == "fifo"].set_index("frames")["totalFaltasPagina"]
        lru_s = sub[sub["mem"] == "lru"].set_index("frames")["totalFaltasPagina"]

        for mem in ["fifo", "lru"]:
            s_mem = sub[sub["mem"] == mem].sort_values("frames")
            ax.plot(
                s_mem["frames"],
                s_mem["totalFaltasPagina"],
                color=cores_mem[mem],
                marker=marc_mem[mem],
                linestyle=estilo_mem[mem],
                label=mem.upper(),
            )

        # Destaca a area de ganho do LRU sobre FIFO onde LRU < FIFO
        comuns = [f for f in frames_vals if f in fifo_s.index and f in lru_s.index]
        if comuns:
            y_fifo = np.array([fifo_s[f] for f in comuns], dtype=float)
            y_lru = np.array([lru_s[f] for f in comuns], dtype=float)
            ax.fill_between(
                comuns,
                y_lru,
                y_fifo,
                where=(y_fifo > y_lru),
                color="#0072B2",
                alpha=0.10,
                interpolate=True,
            )
            diffs = (y_fifo - y_lru) / np.where(y_fifo > 0, y_fifo, 1.0) * 100.0
            idx_max = int(np.argmax(diffs))
            if diffs[idx_max] > 0.5:
                f_best = comuns[idx_max]
                if f_best >= max(comuns):
                    desloc_xy = (-84, -8)
                elif f_best <= min(comuns):
                    desloc_xy = (22, 6)
                else:
                    desloc_xy = (10, -16)
                ax.annotate(
                    f"LRU: −{diffs[idx_max]:.1f}%",
                    xy=(f_best, y_lru[idx_max]),
                    xytext=desloc_xy,
                    textcoords="offset points",
                    fontsize=7.0,
                    fontweight="bold",
                    color="#0072B2",
                    bbox=dict(facecolor="white", alpha=0.82, edgecolor="none", pad=0.8),
                    arrowprops=dict(arrowstyle="->", color="#0072B2", lw=0.8),
                )

        ax.set_title(titulo, pad=7)
        ax.set_xlabel("Número de frames físicos na MMU")
        ax.set_xticks(frames_vals)
        ax.set_ylim(0, max(sub["totalFaltasPagina"].max(), 1) * 1.15)

    axes[0].set_ylabel("Total de faltas de página")
    handles, labels = axes[0].get_legend_handles_labels()
    fig.legend(
        handles,
        labels,
        loc="upper center",
        bbox_to_anchor=(0.5, 1.04),
        ncol=2,
        columnspacing=1.6,
    )
    fig.tight_layout(rect=[0, 0, 1, 0.90])
    salvar_figura(fig, out_dir, "page_faults_frames")


def plot_impacto_quantum(df_quantum: pd.DataFrame, out_dir: Path) -> None:
    fig, axes = plt.subplots(1, 2, figsize=(7.16, 3.25))

    frames_q = int(df_quantum["frames"].iloc[0])
    paineis = [
        (1, f"(a) Single-core (1 núcleo, LRU, {frames_q} frames)"),
        (4, f"(b) Multicore (4 núcleos, LRU, {frames_q} frames)"),
    ]

    for ax, (cores, titulo) in zip(axes, paineis):
        sub = df_quantum[df_quantum["cores"] == cores].copy()
        sub = ordenar_por_quantum(sub)

        rotulos = [
            "NP\n(∞)" if int(q) == 0 else f"Q={int(q)}"
            for q in sub["quantum"]
        ]
        x = np.arange(len(rotulos))
        trocas = sub["totalTrocasContexto"].to_numpy(dtype=float)
        retorno = sub["retornoMedio"].to_numpy(dtype=float)
        espera = sub["esperaMedia"].to_numpy(dtype=float)

        ax.spines["top"].set_visible(False)
        ax.set_axisbelow(True)
        ax.grid(axis="y", linestyle="--", linewidth=0.5, alpha=0.55)
        ax.grid(axis="x", visible=False)

        barras = ax.bar(
            x,
            trocas,
            width=0.48,
            color="#56B4E9",
            edgecolor="#222222",
            linewidth=0.6,
            alpha=0.82,
            label="Trocas de contexto",
        )
        for b, v in zip(barras, trocas):
            if v >= 160:
                ax.annotate(
                    f"{int(v)}",
                    xy=(b.get_x() + b.get_width() / 2.0, v * 0.42),
                    ha="center",
                    va="center",
                    fontsize=6.6,
                    color="#003355",
                    fontweight="bold",
                    bbox=dict(facecolor="white", alpha=0.78, edgecolor="none", pad=0.8),
                )
            else:
                ax.annotate(
                    f"{int(v)}",
                    xy=(b.get_x() + b.get_width() / 2.0, v),
                    xytext=(0, 3),
                    textcoords="offset points",
                    ha="center",
                    va="bottom",
                    fontsize=6.6,
                    color="#005280",
                    fontweight="bold",
                )

        ax.set_title(titulo, pad=7)
        ax.set_xticks(x)
        ax.set_xticklabels(rotulos)
        ax.set_xlabel("Quantum do Round Robin (instruções)")
        ax.set_ylabel("Trocas de contexto", color="#005280")
        ax.tick_params(axis="y", labelcolor="#005280")
        ax.set_ylim(0, max(trocas.max(), 1.0) * 1.18)

        ax2 = ax.twinx()
        ax2.spines["top"].set_visible(False)
        ax2.plot(
            x,
            retorno,
            color="#D55E00",
            marker="o",
            linestyle="-",
            linewidth=1.6,
            label="Retorno médio",
        )
        ax2.plot(
            x,
            espera,
            color="#009E73",
            marker="s",
            linestyle="--",
            linewidth=1.4,
            label="Espera média",
        )
        ax2.set_ylabel("Tempo médio (ciclos)", color="#A04000")
        ax2.tick_params(axis="y", labelcolor="#A04000")
        ax2.set_ylim(0, max(retorno.max(), 1.0) * 1.24)

        if cores == 1:
            h1, lab1 = ax.get_legend_handles_labels()
            h2, lab2 = ax2.get_legend_handles_labels()
            leg_handles = h1 + h2
            leg_labels = lab1 + lab2

    fig.legend(
        leg_handles,
        leg_labels,
        loc="upper center",
        bbox_to_anchor=(0.5, 1.04),
        ncol=3,
        columnspacing=1.4,
    )
    fig.tight_layout(rect=[0, 0, 1, 0.90])
    salvar_figura(fig, out_dir, "impacto_quantum_rr")


def plot_baseline_original(df_principal: pd.DataFrame, df_legado: pd.DataFrame, out_dir: Path) -> None:
    total = df_legado[df_legado["job"] == "TOTAL_LOTE"].iloc[0]
    lru = df_principal[df_principal["mem"] == "lru"]
    series = [("fcfs", "np", "FCFS NP"), ("sjn", "np", "SJN NP"),
              ("prio", "np", "Prioridade NP"), ("rr", "p", "RR Q=5")]
    paineis = [("tempoTotal", float(total["clockJob"]), "(a) Tempo total do lote"),
               ("retornoMedio", float(total["retorno"]), "(b) Tempo médio de retorno")]

    fig, eixos = plt.subplots(1, 2, figsize=(7.1, 2.6))
    for ax, (coluna, referencia, titulo) in zip(eixos, paineis):
        for sched, mode, rotulo in series:
            d = lru[(lru["sched"] == sched) & (lru["mode"] == mode)].sort_values("cores")
            ax.plot(d["cores"], d[coluna], color=CORES_POLITICAS[sched],
                    marker=MARCADORES_POLITICAS[sched], linestyle=ESTILOS_POLITICAS[sched],
                    label=rotulo)
        ax.axhline(referencia, color="black", linewidth=1.3,
                   label="Baseline original (single-core)")
        ax.set_title(titulo)
        ax.set_xscale("log", base=2)
        ax.set_yscale("log")
        marcas = [1000, 2000, 5000, 10000, 20000]
        ax.set_yticks(marcas, [str(m) for m in marcas])
        ax.minorticks_off()
        ax.set_xticks([1, 2, 4, 8], ["1", "2", "4", "8"])
        ax.set_xlabel("Número de núcleos")
        ax.set_ylabel("Ciclos (escala log)")
        limpar_eixos(ax)
    alcas, rotulos = eixos[0].get_legend_handles_labels()
    fig.legend(alcas, rotulos, loc="upper center", ncol=5, bbox_to_anchor=(0.5, 1.02))
    fig.tight_layout(rect=(0, 0, 1, 0.92))
    salvar_figura(fig, out_dir, "baseline_original")


def plot_memoria_ampla(df_principal: pd.DataFrame, df_quantum: pd.DataFrame,
                       df_ampla: pd.DataFrame, out_dir: Path) -> None:
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(7.1, 2.6))
    lru = df_principal[df_principal["mem"] == "lru"]
    base = float(lru[(lru["sched"] == "fcfs") & (lru["mode"] == "np") & (lru["cores"] == 1)]["tempoTotal"].iloc[0])

    for df, frames, estilo in [(lru, 32, "--"), (df_ampla, 128, "-")]:
        for sched, mode, rotulo in [("fcfs", "np", "FCFS NP"), ("rr", "p", "RR Q=5")]:
            d = df[(df["sched"] == sched) & (df["mode"] == mode) & (df["quantum"].isin([0, 5]))]
            d = d.sort_values("cores")
            ax1.plot(d["cores"], base / d["tempoTotal"], linestyle=estilo,
                     color=CORES_POLITICAS[sched], marker=MARCADORES_POLITICAS[sched],
                     label=f"{rotulo}, {frames} frames")
    ax1.plot([1, 8], [1, 8], color="#555555", linestyle=":", linewidth=1.0, label="Ideal")
    ax1.set_title("(a) Speedup sobre o kernel com 1 núcleo")
    ax1.set_xticks([1, 2, 4, 8])
    ax1.set_xlabel("Número de núcleos")
    ax1.set_ylabel("Speedup")
    ax1.set_ylim(0, 12.5)
    ax1.set_yticks([0, 2, 4, 6, 8])
    ax1.legend(loc="upper left", ncol=2, fontsize=6.3, handlelength=3.2)

    quantums = [2, 5, 10, 20]
    for df, frames, estilo, cor in [(df_quantum, 32, "--", "#D55E00"), (df_ampla, 128, "-", "#0072B2")]:
        d = df[(df["sched"] == "rr") & (df["mode"] == "p") & (df["cores"] == 4)].sort_values("quantum")
        ax2.plot(range(len(quantums)), d["tempoTotal"], linestyle=estilo, marker="o", color=cor,
                 label=f"{frames} frames")
        for i, valor in enumerate(d["tempoTotal"]):
            ax2.annotate(str(valor), (i, valor), textcoords="offset points", xytext=(0, 6),
                         ha="center", fontsize=7)
    ax2.set_title("(b) RR com 4 núcleos: efeito do quantum")
    ax2.set_xticks(range(len(quantums)), [str(q) for q in quantums])
    ax2.set_ylim(0, 7200)
    ax2.set_xlabel("Quantum (instruções)")
    ax2.set_ylabel("Tempo total (ciclos)")
    ax2.legend(loc="lower left")
    for ax in (ax1, ax2):
        limpar_eixos(ax)
    fig.tight_layout()
    salvar_figura(fig, out_dir, "memoria_ampla")


def imprimir_resumo_terminal(
    results_dir: Path,
    df_principal: pd.DataFrame,
    df_comp: pd.DataFrame,
    df_frames: pd.DataFrame,
    df_quantum: pd.DataFrame,
) -> None:
    linha = "=" * 96
    sublinha = "-" * 96

    print(linha)
    print("  RESUMO CONSOLIDADO DOS EXPERIMENTOS — SIMULADOR MULTICORE RISC 16-BITS")
    print(linha)

    # 1. Baseline legado vs Kernel equivalente (3 jobs originais)
    arq_legado = results_dir / "baseline" / "baseline_legado.csv"
    arq_k3 = results_dir / "baseline" / "baseline_kernel_3jobs.csv"
    if arq_legado.exists() and arq_k3.exists():
        df_leg = pd.read_csv(arq_legado)
        df_k3 = pd.read_csv(arq_k3)
        tot_leg = df_leg[df_leg["job"] == "TOTAL_LOTE"].iloc[0]
        k3 = df_k3.iloc[0]
        print("\n1) VALIDACAO DE BASELINE — LOTE ORIGINAL (3 JOBS: job1_soma, job2_vetor, job3_loop)")
        print(sublinha)
        print(
            f"  {'Versao':<34} {'TempoTotal':>10} {'EsperaMed':>11} {'RetornoMed':>11} "
            f"{'Throughput/1k':>14} {'Disco/PF':>10}"
        )
        print(
            f"  {'Baseline legado (BatchManager)':<34} {int(tot_leg['clockJob']):>10d} "
            f"{float(tot_leg['espera']):>11.2f} {float(tot_leg['retorno']):>11.2f} "
            f"{float(tot_leg['throughput']) * 1000:>14.4f} {int(tot_leg['acessosDisco']):>10d}"
        )
        print(
            f"  {'Kernel 1c FCFS NP (32f, LRU)':<34} {int(k3['tempoTotal']):>10d} "
            f"{float(k3['esperaMedia']):>11.2f} {float(k3['retornoMedio']):>11.2f} "
            f"{float(k3['throughput']) * 1000:>14.4f} {int(k3['totalFaltasPagina']):>10d}"
        )

    frames_p = int(df_comp["frames"].iloc[0])
    frames_q = int(df_quantum["frames"].iloc[0])

    # 2. Tabela principal: 12 jobs, LRU
    print(f"\n2) MATRIZ PRINCIPAL — LOTE COMPLETO (12 JOBS, {frames_p} FRAMES, LRU, Q=5 NO PREEMPTIVO)")
    print(sublinha)
    print(
        f"  {'Pol':<5} {'Modo':<4} {'N':>2} {'Tempo':>7} {'Speedup':>8} {'Espera':>9} "
        f"{'Retorno':>9} {'TP/1k':>7} {'Util%':>7} {'Efic%':>7} {'PF':>5} {'Trocas':>6}"
    )
    sub_lru = df_comp[df_comp["mem"] == "lru"].copy()
    sub_lru["ord_pol"] = sub_lru["sched"].map({p: i for i, p in enumerate(ORDEM_POLITICAS)})
    sub_lru["ord_modo"] = sub_lru["mode"].map({"np": 0, "p": 1})
    sub_lru = sub_lru.sort_values(["ord_modo", "ord_pol", "cores"])
    for _, r in sub_lru.iterrows():
        print(
            f"  {r['sched'].upper():<5} {r['mode'].upper():<4} {int(r['cores']):>2d} "
            f"{int(r['tempoTotal']):>7d} {float(r['speedup']):>7.2f}x "
            f"{float(r['esperaMedia']):>9.1f} {float(r['retornoMedio']):>9.1f} "
            f"{float(r['throughput']) * 1000:>7.3f} {float(r['utilizacaoMediaCPU']):>6.2f}% "
            f"{float(r['eficienciaMediaCPU']):>6.2f}% {int(r['totalFaltasPagina']):>5d} "
            f"{int(r['totalTrocasContexto']):>6d}"
        )

    # 3. Destaques comparativos (FIFO vs LRU na matriz principal)
    print(f"\n3) RESUMO DE DESTAQUES (LOTE COMPLETO, {frames_p} FRAMES, LRU)")
    print(sublinha)
    base_1c = sub_lru[(sub_lru["sched"] == "fcfs") & (sub_lru["mode"] == "np") & (sub_lru["cores"] == 1)].iloc[0]
    melhor_sp = sub_lru.loc[sub_lru["speedup"].idxmax()]
    melhor_esp_1c = sub_lru[sub_lru["cores"] == 1].loc[sub_lru[sub_lru["cores"] == 1]["esperaMedia"].idxmin()]
    melhor_esp_4c = sub_lru[sub_lru["cores"] == 4].loc[sub_lru[sub_lru["cores"] == 4]["esperaMedia"].idxmin()]
    print(
        f"  Baseline 1c (FCFS NP, LRU, {frames_p}f): tempo={int(base_1c['tempoTotal'])} ciclos | "
        f"espera={float(base_1c['esperaMedia']):.1f} | retorno={float(base_1c['retornoMedio']):.1f} | "
        f"TP={float(base_1c['throughput']) * 1000:.3f} proc/1k"
    )
    print(
        f"  Maior speedup observado        : {melhor_sp['sched'].upper()} {melhor_sp['mode'].upper()} "
        f"({int(melhor_sp['cores'])}c) -> {float(melhor_sp['speedup']):.2f}x "
        f"(tempo={int(melhor_sp['tempoTotal'])} ciclos, -{float(melhor_sp['ganhoTempoPct']):.1f}%)"
    )
    print(
        f"  Menor espera media (1 nucleo)  : {melhor_esp_1c['sched'].upper()} {melhor_esp_1c['mode'].upper()} "
        f"-> {float(melhor_esp_1c['esperaMedia']):.1f} ciclos "
        f"(-{float(melhor_esp_1c['reducaoEsperaPct']):.1f}% vs baseline)"
    )
    print(
        f"  Menor espera media (4 nucleos) : {melhor_esp_4c['sched'].upper()} {melhor_esp_4c['mode'].upper()} "
        f"-> {float(melhor_esp_4c['esperaMedia']):.1f} ciclos "
        f"(-{float(melhor_esp_4c['reducaoEsperaPct']):.1f}% vs baseline)"
    )

    # 4. Eficiencia por nucleo (2, 4 e 8 nucleos)
    print(f"\n4) EFICIENCIA INDIVIDUAL POR NUCLEO (LRU, {frames_p} FRAMES)")
    print(sublinha)
    for pol, mode in [("sjn", "np"), ("rr", "p")]:
        for nc in [2, 4, 8]:
            row = df_principal[
                (df_principal["sched"] == pol)
                & (df_principal["mode"] == mode)
                & (df_principal["cores"] == nc)
                & (df_principal["mem"] == "lru")
            ].iloc[0]
            print(
                f"  {pol.upper():<4} {mode.upper():<2} ({nc}c) | Media={float(row['eficienciaMediaCPU']):6.2f}% | "
                f"{row['eficienciaNucleos']}"
            )

    # 5. Variacao de frames: FIFO vs LRU
    print("\n5) SUBSTITUICAO DE PAGINAS — FIFO vs LRU VARIANDO FRAMES (4c RR P Q=5 e 1c FCFS NP)")
    print(sublinha)
    for cores, sched, mode, titulo in [
        (4, "rr",   "p",  "4 nucleos (RR Preemp. Q=5)"),
        (1, "fcfs", "np", "1 nucleo  (FCFS NP)"),
    ]:
        print(f"  [{titulo}]")
        print(
            f"  {'Frames':>6} {'PF_FIFO':>8} {'PF_LRU':>8} {'Dif':>7} {'RedLRU%':>9} "
            f"{'TaxaFIFO%':>10} {'TaxaLRU%':>9} {'TempoFIFO':>10} {'TempoLRU':>10}"
        )
        sub = df_frames[
            (df_frames["cores"] == cores)
            & (df_frames["sched"] == sched)
            & (df_frames["mode"] == mode)
        ]
        for fr in sorted(sub["frames"].unique()):
            rf = sub[(sub["frames"] == fr) & (sub["mem"] == "fifo")].iloc[0]
            rl = sub[(sub["frames"] == fr) & (sub["mem"] == "lru")].iloc[0]
            pf_f = int(rf["totalFaltasPagina"])
            pf_l = int(rl["totalFaltasPagina"])
            dif = pf_l - pf_f
            red = ((pf_f - pf_l) / pf_f * 100.0) if pf_f > 0 else 0.0
            print(
                f"  {int(fr):>6d} {pf_f:>8d} {pf_l:>8d} {dif:>+7d} {red:>8.2f}% "
                f"{float(rf['taxaFaltas']) * 100:>9.3f}% {float(rl['taxaFaltas']) * 100:>8.3f}% "
                f"{int(rf['tempoTotal']):>10d} {int(rl['tempoTotal']):>10d}"
            )

    # 6. Variacao de quantum no RR
    print(f"\n6) IMPACTO DO QUANTUM NO ROUND ROBIN (LRU, {frames_q} FRAMES)")
    print(sublinha)
    print(
        f"  {'N':>2} {'Quantum':>8} {'Trocas':>7} {'Tempo':>7} {'Espera':>9} "
        f"{'Retorno':>9} {'Util%':>7} {'Efic%':>7} {'PF':>5}"
    )
    for cores in [1, 4]:
        sub = df_quantum[df_quantum["cores"] == cores].copy()
        sub = ordenar_por_quantum(sub)
        for _, r in sub.iterrows():
            q_lbl = "NP(inf)" if int(r["quantum"]) == 0 else f"Q={int(r['quantum'])}"
            print(
                f"  {int(r['cores']):>2d} {q_lbl:>8} {int(r['totalTrocasContexto']):>7d} "
                f"{int(r['tempoTotal']):>7d} {float(r['esperaMedia']):>9.1f} "
                f"{float(r['retornoMedio']):>9.1f} {float(r['utilizacaoMediaCPU']):>6.2f}% "
                f"{float(r['eficienciaMediaCPU']):>6.2f}% {int(r['totalFaltasPagina']):>5d}"
            )
    print(linha)


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Gera graficos IEEE (PDF e PNG 300 dpi) e tabelas a partir de results/."
    )
    parser.add_argument(
        "--results-dir",
        type=Path,
        default=Path("results"),
        help="Diretorio com os CSVs consolidados (padrao: results)",
    )
    parser.add_argument(
        "--out-dir",
        type=Path,
        default=None,
        help="Diretorio de saida dos graficos (padrao: <results-dir>/graficos)",
    )
    args = parser.parse_args()

    results_dir: Path = args.results_dir
    out_dir: Path = args.out_dir if args.out_dir is not None else results_dir / "graficos"

    arquivos_obrigatorios = {
        "principal": results_dir / "experimentos_principal.csv",
        "comp":      results_dir / "comparacao_baseline.csv",
        "frames":    results_dir / "experimentos_frames.csv",
        "quantum":   results_dir / "experimentos_quantum.csv",
        "ampla":     results_dir / "experimentos_memoria_ampla.csv",
        "legado":    results_dir / "baseline" / "baseline_legado_12jobs.csv",
    }
    faltantes = [str(p) for p in arquivos_obrigatorios.values() if not p.exists()]
    if faltantes:
        print("Erro: arquivos CSV nao encontrados. Execute ./scripts/run_experiments.sh antes:", file=sys.stderr)
        for f in faltantes:
            print(f"  - {f}", file=sys.stderr)
        return 1

    df_principal = pd.read_csv(arquivos_obrigatorios["principal"])
    df_comp = pd.read_csv(arquivos_obrigatorios["comp"])
    df_frames = pd.read_csv(arquivos_obrigatorios["frames"])
    df_quantum = pd.read_csv(arquivos_obrigatorios["quantum"])
    df_ampla = pd.read_csv(arquivos_obrigatorios["ampla"])
    df_legado = pd.read_csv(arquivos_obrigatorios["legado"])

    configurar_estilo_ieee()

    plot_espera_retorno(df_principal, out_dir)
    plot_speedup(df_comp, out_dir)
    plot_throughput(df_comp, out_dir)
    plot_eficiencia_nucleos(df_principal, out_dir)
    plot_page_faults_frames(df_frames, out_dir)
    plot_impacto_quantum(df_quantum, out_dir)
    plot_baseline_original(df_principal, df_legado, out_dir)
    plot_memoria_ampla(df_principal, df_quantum, df_ampla, out_dir)

    imprimir_resumo_terminal(results_dir, df_principal, df_comp, df_frames, df_quantum)

    print(f"\nGraficos gerados em: {out_dir}/")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

