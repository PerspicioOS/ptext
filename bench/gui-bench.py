#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Perspicio OS
"""Medições do aplicativo de verdade (janela, QML, Perspicio UI).

Uso:  python3 bench/gui-bench.py CAMINHO_DO_TEXTUS PASTA_DOS_ARQUIVOS [repetições]

Precisa de uma tela (Wayland/X11 ou Xvfb). Cada medição roda N vezes; mostra a mediana.
- Inicialização: do exec até o primeiro quadro desenhado (TEXTUS_BENCH_PROBE=frame).
- Abrir arquivo: do exec até o documento aberto e desenhado (TEXTUS_BENCH_PROBE=loaded).
- Memória: RSS e PSS (/proc/PID/smaps_rollup) com o programa parado na tela.
- CPU ocioso: tempo de CPU gasto em 10 s sem mexer em nada.
"""
import os, subprocess, sys, time, statistics

textus, folder = sys.argv[1], sys.argv[2]
runs = int(sys.argv[3]) if len(sys.argv) > 3 else 5
base_env = dict(os.environ, TEXTUS_BENCH_LINGER="0")


def probe(args, mode, extra_env=None):
    env = dict(base_env, TEXTUS_BENCH_PROBE=mode, **(extra_env or {}))
    t0 = time.time()
    p = subprocess.Popen([textus, "--new-instance"] + args, cwd=folder, env=env,
                         stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
    for line in p.stdout:
        if line.startswith("PROBE "):
            ms = int(line.split()[1]) - t0 * 1000
            p.wait(timeout=30)
            return ms
    p.wait()
    return float("nan")


def median_probe(args, mode, extra_env=None):
    vals = [probe(args, mode, extra_env) for _ in range(runs)]
    return statistics.median(vals), vals


def mem_and_cpu(args, settle=4.0, idle=10.0, extra_env=None):
    env = dict(base_env, **(extra_env or {}))
    env.pop("TEXTUS_BENCH_PROBE", None)
    p = subprocess.Popen([textus, "--new-instance"] + args, cwd=folder, env=env,
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(settle)

    def cpu():
        f = open(f"/proc/{p.pid}/stat").read().rsplit(")", 1)[1].split()
        return (int(f[11]) + int(f[12])) / os.sysconf("SC_CLK_TCK")

    def mem():
        rss = pss = 0
        for l in open(f"/proc/{p.pid}/smaps_rollup"):
            if l.startswith("Rss:"): rss = int(l.split()[1]) / 1024
            if l.startswith("Pss:"): pss = int(l.split()[1]) / 1024
        return rss, pss

    rss, pss = mem()
    c0 = cpu()
    time.sleep(idle)
    c1 = cpu()
    p.terminate()
    p.wait(timeout=10)
    return rss, pss, (c1 - c0) / idle * 100


def report(label, value, vals=None, unit="ms"):
    extra = "" if vals is None else "   (execuções: " + ", ".join(f"{v:.0f}" for v in vals) + ")"
    print(f"{label:<52} {value:8.0f} {unit}{extra}", flush=True)


backends = [("OpenGL (Mesa llvmpipe, sem GPU)", {}), ("Renderização por software do Qt Quick", {"QT_QUICK_BACKEND": "software"})]
for name, env in backends:
    print(f"\n== {name} ==")
    m, v = median_probe([], "frame", env)
    report("Inicialização (até o primeiro quadro)", m, v)
    for mb in (1, 10, 50, 100):
        f = f"codigo-{mb}MB.cpp" if mb < 100 else "servidor-100MB.log"
        if not os.path.exists(os.path.join(folder, f)):
            continue
        m, v = median_probe([f], "loaded", env)
        report(f"Abrir {mb} MB (até aberto e desenhado)", m, v)

print("\n== Memória e CPU ocioso (OpenGL/llvmpipe; mediana de 3) ==")
cases = [("Documento vazio", []),
         ("5 documentos pequenos (~14 KB cada)", [f"pequeno{i}.cpp" for i in range(5)]),
         ("10 documentos pequenos (~14 KB cada)", [f"pequeno{i}.cpp" for i in range(10)]),
         ("Arquivo de 10 MB aberto para edição", ["codigo-10MB.cpp"]),
         ("Arquivo de 100 MB (modo de visualização)", ["servidor-100MB.log"])]
for label, args in cases:
    res = [mem_and_cpu(args) for _ in range(3)]
    rss = statistics.median(r[0] for r in res)
    pss = statistics.median(r[1] for r in res)
    cpu = statistics.median(r[2] for r in res)
    print(f"{label:<44} RSS {rss:6.0f} MB   PSS {pss:6.0f} MB   CPU ocioso {cpu:5.2f} %", flush=True)
