import csv
import pathlib

root = pathlib.Path(__file__).resolve().parent
out = root.parent / "sections" / "gen"
out.mkdir(parents=True, exist_ok=True)

CORES = ["SP", "SPSP", "SD1", "SD2"]
BITS = ["8", "7", "6", "4"]
STYLE = {"SP": "blue, mark=o", "SPSP": "red, mark=square", "SD1": "teal, mark=triangle", "SD2": "black, mark=*"}


def load(name):
    with open(root / "results" / name) as f:
        return list(csv.DictReader(f))


def table(name, caption, label, header, rows):
    cols = "ll" + "r" * (len(header) - 2)
    body = []
    for i, row in enumerate(rows):
        if i and i % len(BITS) == 0:
            body.append("\\midrule")
        body.append(" & ".join(row) + " \\\\")
    text = [
        "\\begin{table}[tbp]",
        "\\caption{" + caption + "}",
        "\\label{" + label + "}",
        "\\centering",
        "\\setlength{\\tabcolsep}{4pt}",
        "\\begin{tabular}{" + cols + "}",
        "\\toprule",
        " & ".join(header) + " \\\\",
        "\\midrule",
        *body,
        "\\bottomrule",
        "\\end{tabular}",
        "\\end{table}",
    ]
    (out / name).write_text("\n".join(text) + "\n")


def index(rows, extra=None):
    return {(r["core"], r["bits"]) + ((r[extra],) if extra else ()): r for r in rows}


def figure(name, caption, label, axis, series):
    text = [
        "\\begin{figure}[tbp]",
        "\\centering",
        "\\begin{tikzpicture}",
        "\\begin{axis}[width=\\columnwidth, height=0.72\\columnwidth, " + axis +
        ", grid=major, legend pos=south east, legend style={font=\\footnotesize}]",
    ]
    for core, points in series:
        coords = " ".join(f"({x},{y})" for x, y in points)
        text.append("\\addplot[" + STYLE[core] + "] coordinates {" + coords + "};")
        text.append("\\addlegendentry{" + core + "}")
    text += ["\\end{axis}", "\\end{tikzpicture}", "\\caption{" + caption + "}", "\\label{" + label + "}", "\\end{figure}"]
    (out / name).write_text("\n".join(text) + "\n")


av = index(load("avalanche.csv"), "rounds")
table(
    "tab_avalanche.tex",
    "Avalanche effect (\\%) after $r$ rounds when one plaintext bit or one key bit is flipped",
    "tab:avalanche",
    ["F", "$b$", "P, $r{=}2$", "P, $r{=}3$", "P, $r{=}4$", "K, $r{=}1$", "K, $r{=}2$", "K, $r{=}3$"],
    [
        [c, b]
        + [f"{float(av[c, b, r]['plaintext_pct']):.2f}" for r in ("2", "3", "4")]
        + [f"{float(av[c, b, r]['key_pct']):.2f}" for r in ("1", "2", "3")]
        for c in CORES
        for b in BITS
    ],
)

for b, name, label in (("8", "fig_avalanche8.tex", "fig:av8"), ("4", "fig_avalanche4.tex", "fig:av4")):
    figure(
        name,
        f"Plaintext avalanche effect per round for $b={b}$",
        label,
        "xlabel={Rounds}, ylabel={Changed output bits (\\%)}, xmin=1, xmax=8, ymin=0, ymax=55",
        [(c, [(r, av[c, b, str(r)]["plaintext_pct"]) for r in range(1, 9)]) for c in CORES],
    )

sac = index(load("sac.csv"), "rounds")
table(
    "tab_sac.tex",
    "Number of SAC cells, out of 16\\,384, deviating from 0.5 by more than $4\\sigma$",
    "tab:sac",
    ["F", "$b$", "$r{=}3$", "$r{=}4$", "$r{=}5$", "$r{=}6$", "$r{=}16$"],
    [[c, b] + [sac[c, b, r]["cells_over_4sigma"] for r in ("3", "4", "5", "6", "16")] for c in CORES for b in BITS],
)

col = index(load("collisions.csv"))
table(
    "tab_collisions.tex",
    "Output collisions of the 64-bit round function",
    "tab:collisions",
    ["F", "$b$", "Colliding outputs", "Max. $p_0$", "Mean $p_0$"],
    [
        [c, b, col[c, b]["colliding_outputs"]]
        + [f"{float(col[c, b][k]):.4f}" for k in ("max_byte_diff_collision_prob", "mean_byte_diff_collision_prob")]
        for c in CORES
        for b in BITS
    ],
)

diff = index(load("differential.csv"))
table(
    "tab_differential.tex",
    "Exhaustive results on the 16-bit scaled-down round function, averaged over 8 keys",
    "tab:differential",
    ["F", "$b$", "Image fraction", "Max. DP", "Max. DP, $\\delta'{=}0$"],
    [
        [c, b, f"{float(diff[c, b]['image_fraction']):.4f}"]
        + [f"{float(diff[c, b][k]):.4f}" for k in ("max_dp", "max_collision_dp")]
        for c in CORES
        for b in BITS
    ],
)

figure(
    "fig_differential.tex",
    "Maximum differential probability of the scaled-down round function against the quantizer resolution $b$",
    "fig:dp",
    "xlabel={Quantizer resolution $b$ (bits)}, ylabel={Maximum DP}, ymode=log, xtick={4,5,6,7,8}",
    [(c, [(b, diff[c, b]["max_dp"]) for b in ("4", "6", "7", "8")]) for c in CORES],
)
