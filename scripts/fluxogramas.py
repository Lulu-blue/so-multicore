#!/usr/bin/env python3
"""Desenha os fluxogramas dos modulos do simulador (docs/artigo/figuras/fluxo_*.pdf)."""

from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.patches import FancyBboxPatch, Polygon, Rectangle

SAIDA = Path(__file__).resolve().parent.parent / "docs" / "artigo" / "figuras"
FONTE = 7.2
CORES = {"acao": "#E8F1F8", "decisao": "#FFF3D6", "terminal": "#E3E3E3"}


class Fluxo:
    """Coordenadas em polegadas, para o texto sair no tamanho final da coluna IEEE."""

    def __init__(self, largura: float, altura: float):
        self.fig = plt.figure(figsize=(largura, altura))
        self.ax = self.fig.add_axes((0, 0, 1, 1))
        self.ax.set_xlim(0, largura)
        self.ax.set_ylim(0, altura)
        self.ax.axis("off")

    def no(self, tipo: str, x: float, y: float, w: float, h: float, texto: str) -> None:
        estilo = dict(facecolor=CORES[tipo], edgecolor="#222222", linewidth=0.8, zorder=2)
        if tipo == "decisao":
            forma = Polygon([(x - w / 2, y), (x, y + h / 2), (x + w / 2, y), (x, y - h / 2)], **estilo)
        elif tipo == "terminal":
            r = h / 2
            forma = FancyBboxPatch((x - w / 2 + r, y - h / 2 + r), w - 2 * r, h - 2 * r,
                                   boxstyle=f"round,pad={r},rounding_size={r}", **estilo)
        else:
            forma = Rectangle((x - w / 2, y - h / 2), w, h, **estilo)
        self.ax.add_patch(forma)
        self.ax.text(x, y, texto, ha="center", va="center", fontsize=FONTE, zorder=3, linespacing=1.1)

    def seta(self, *pontos: tuple[float, float], rotulo: str = "", em: tuple[float, float] | None = None) -> None:
        xs, ys = zip(*pontos)
        self.ax.plot(xs[:-1], ys[:-1], color="#222222", linewidth=0.8, zorder=1)
        self.ax.annotate("", xy=pontos[-1], xytext=pontos[-2], zorder=1,
                         arrowprops=dict(arrowstyle="-|>", color="#222222", linewidth=0.8,
                                         shrinkA=0, shrinkB=0, mutation_scale=7))
        if rotulo and em:
            self.ax.text(*em, rotulo, fontsize=FONTE - 0.4, ha="center", va="center", style="italic")

    def salvar(self, nome: str) -> None:
        self.fig.savefig(SAIDA / f"{nome}.pdf")
        plt.close(self.fig)


def kernel() -> None:
    f = Fluxo(3.45, 4.75)
    x = 1.65
    f.no("terminal", x, 4.58, 2.3, 0.26, "Lote admitido, relógio = 0")
    f.no("acao", x, 4.08, 2.5, 0.42, "1. Concluir operações vencidas:\nfim, erro, limite de instruções ou quantum")
    f.no("decisao", x, 3.42, 1.8, 0.56, "Fila vazia e\nnúcleos ociosos?")
    f.no("terminal", 3.05, 2.9, 0.66, 0.26, "Métricas")
    f.no("acao", x, 2.76, 1.9, 0.42, "2. Para cada núcleo livre\nneste instante, em ordem de id")
    f.no("decisao", x, 2.12, 1.5, 0.5, "Tem processo?")
    f.no("acao", 0.85, 1.42, 1.4, 0.42, "Executar uma\ninstrução")
    f.no("acao", 2.5, 1.42, 1.5, 0.42, "Despachar o próximo\nda fila, se houver")
    f.no("acao", x, 0.78, 2.5, 0.3, "Marcar até quando o núcleo fica ocupado")
    f.no("acao", x, 0.25, 2.5, 0.42, "3. Avançar o relógio até a próxima\nconclusão e contar ociosidade")
    f.seta((x, 4.45), (x, 4.29))
    f.seta((x, 3.87), (x, 3.70))
    f.seta((x + 0.9, 3.42), (3.05, 3.42), (3.05, 3.03), rotulo="sim", em=(2.78, 3.50))
    f.seta((x, 3.14), (x, 2.97), rotulo="não", em=(x + 0.17, 3.06))
    f.seta((x, 2.55), (x, 2.37))
    f.seta((x - 0.75, 2.12), (0.85, 2.12), (0.85, 1.63), rotulo="sim", em=(0.70, 1.92))
    f.seta((x + 0.75, 2.12), (2.5, 2.12), (2.5, 1.63), rotulo="não", em=(2.67, 1.92))
    f.seta((0.85, 1.21), (0.85, 0.93))
    f.seta((2.5, 1.21), (2.5, 0.93))
    f.seta((x, 0.63), (x, 0.46))
    f.seta((x - 1.25, 0.25), (0.08, 0.25), (0.08, 4.08), (x - 1.25, 4.08))
    f.salvar("fluxo_kernel")


def nucleo() -> None:
    f = Fluxo(3.45, 4.35)
    x = 1.65
    f.no("terminal", x, 4.18, 2.3, 0.26, "Processo despachado")
    f.no("acao", x, 3.70, 2.7, 0.42, "Restaurar R0–R7 e PC do PCB\n(5 ciclos) e zerar o contador do quantum")
    f.no("acao", x, 3.12, 2.5, 0.42, "Buscar a instrução pela MMU,\ndecodificar e executar")
    f.no("acao", x, 2.60, 2.5, 0.3, "Somar os ciclos e contar a instrução")
    f.no("decisao", x, 2.06, 1.4, 0.46, "HALT?")
    f.no("decisao", x, 1.38, 1.7, 0.56, "Quantum\nesgotado?")
    f.no("acao", x, 0.76, 2.2, 0.3, "Salvar o contexto no PCB")
    f.no("terminal", x, 0.25, 2.2, 0.28, "PRONTO: volta à fila")
    f.no("terminal", 2.93, 1.62, 0.96, 0.4, "FINALIZADO:\nlibera frames")
    f.seta((x, 4.05), (x, 3.91))
    f.seta((x, 3.49), (x, 3.33))
    f.seta((x, 2.91), (x, 2.75))
    f.seta((x, 2.45), (x, 2.29))
    f.seta((x + 0.7, 2.06), (2.93, 2.06), (2.93, 1.82), rotulo="sim", em=(2.62, 2.14))
    f.seta((x, 1.83), (x, 1.66), rotulo="não", em=(x + 0.17, 1.75))
    f.seta((x, 1.10), (x, 0.91), rotulo="sim", em=(x + 0.17, 1.01))
    f.seta((x, 0.61), (x, 0.39))
    f.seta((x - 0.85, 1.38), (0.12, 1.38), (0.12, 3.12), (x - 1.25, 3.12), rotulo="não", em=(0.50, 1.46))
    f.salvar("fluxo_nucleo")


def mmu() -> None:
    f = Fluxo(3.45, 4.75)
    x = 1.2
    d = 2.75
    f.no("terminal", x, 4.58, 2.1, 0.26, "Endereço lógico (12 bits)")
    f.no("acao", x, 4.10, 2.1, 0.42, "Página = 8 bits altos\nDeslocamento = 4 bits baixos")
    f.no("decisao", x, 3.44, 1.5, 0.56, "Página\npresente?")
    f.no("acao", d, 3.44, 1.2, 0.42, "Falta de página\n(+50 ciclos)")
    f.no("decisao", d, 2.72, 1.25, 0.56, "Há frame\nlivre?")
    f.no("acao", d, 2.02, 1.3, 0.42, "Escolher vítima\n(FIFO ou LRU)")
    f.no("decisao", d, 1.32, 1.25, 0.56, "Vítima\nmodificada?")
    f.no("acao", d, 0.62, 1.2, 0.42, "Gravar no disco\n(+50 ciclos)")
    f.no("acao", x, 2.02, 1.35, 0.56, "Carregar a página\ne atualizar\na tabela")
    f.no("acao", x, 1.12, 1.36, 0.42, "Atualizar último uso\n(+1 ciclo de RAM)")
    f.no("terminal", x - 0.1, 0.25, 1.6, 0.42, "Físico = 0x200 +\nframe × 16 + desloc.")
    f.seta((x, 4.45), (x, 4.31))
    f.seta((x, 3.89), (x, 3.72))
    f.seta((x + 0.75, 3.44), (d - 0.6, 3.44), rotulo="não", em=(2.04, 3.53))
    f.seta((d, 3.23), (d, 3.00))
    f.seta((d - 0.625, 2.72), (x, 2.72), (x, 2.30), rotulo="sim", em=(1.95, 2.80))
    f.seta((d, 2.44), (d, 2.23), rotulo="não", em=(d + 0.18, 2.34))
    f.seta((d, 1.81), (d, 1.60))
    f.seta((d, 1.04), (d, 0.83), rotulo="sim", em=(d + 0.18, 0.94))
    f.seta((d - 0.625, 1.32), (2.05, 1.32), (2.05, 2.10), (x + 0.675, 2.10), rotulo="não", em=(2.20, 1.47))
    f.seta((d - 0.6, 0.62), (1.96, 0.62), (1.96, 1.92), (x + 0.675, 1.92))
    f.seta((x, 1.74), (x, 1.33))
    f.seta((x, 0.91), (x, 0.46))
    f.seta((x - 0.75, 3.44), (0.15, 3.44), (0.15, 1.12), (x - 0.68, 1.12), rotulo="sim", em=(0.30, 3.53))
    f.salvar("fluxo_mmu")


def escalonador() -> None:
    f = Fluxo(3.45, 3.3)
    x = 1.65
    f.no("terminal", x, 3.13, 2.3, 0.26, "Núcleo ocioso pede processo")
    f.no("decisao", x, 2.62, 1.6, 0.46, "Fila vazia?")
    f.no("terminal", 3.02, 2.1, 0.78, 0.4, "Núcleo\nocioso")
    f.no("acao", x, 1.83, 1.9, 0.82,
         "Chave de cada processo\nFCFS: (chegada, pid)\nSJN: (burst, pid)\n"
         "Prioridade: (prioridade, pid)\nRR: (ordem de entrada, 0)")
    f.no("acao", x, 1.13, 2.1, 0.3, "Retirar o de menor chave")
    f.no("acao", x, 0.68, 2.1, 0.3, "Despachar e executar")
    f.no("decisao", x, 0.2, 1.5, 0.38, "Preemptado?")
    f.no("terminal", 3.02, 0.2, 0.7, 0.26, "Fim")
    f.seta((x, 3.00), (x, 2.85))
    f.seta((x + 0.8, 2.62), (3.02, 2.62), (3.02, 2.30), rotulo="sim", em=(2.70, 2.70))
    f.seta((x, 2.39), (x, 2.24), rotulo="não", em=(x + 0.17, 2.32))
    f.seta((x, 1.42), (x, 1.28))
    f.seta((x, 0.98), (x, 0.83))
    f.seta((x, 0.53), (x, 0.39))
    f.seta((x + 0.75, 0.2), (2.67, 0.2), rotulo="não", em=(2.52, 0.29))
    f.seta((x - 0.75, 0.2), (0.15, 0.2), (0.15, 2.62), (x - 0.8, 2.62), rotulo="sim: volta\nà fila", em=(0.50, 0.38))
    f.salvar("fluxo_escalonador")


if __name__ == "__main__":
    plt.rcParams.update({"font.family": "serif", "pdf.fonttype": 42})
    SAIDA.mkdir(parents=True, exist_ok=True)
    for desenhar in (kernel, nucleo, mmu, escalonador):
        desenhar()
