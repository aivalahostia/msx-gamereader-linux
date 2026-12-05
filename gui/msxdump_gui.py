#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Interfície gràfica (Tkinter) per a msxdump, el bolcador de cartutxos MSX amb l'ASCII/Sunrise MSX Game Reader.

La part USB continua sent al programa en C (msxdump); aquesta finestra només el llença amb l'opció -g,
n'interpreta la sortida i mostra el progrés.

Requisits: Python 3 amb Tkinter (Debian/Ubuntu: sudo apt install python3-tk; Windows: el Python de python.org
ja el porta) i l'executable msxdump (msxdump.exe a Windows) a la mateixa carpeta, al PATH o a la carpeta pare.
Llicència: GPL-2.0, com la resta del projecte.
"""
import os
import re
import sys
import shutil
import queue
import threading
import subprocess

try:
    import tkinter as tk
    from tkinter import ttk, filedialog, messagebox
except ImportError:  # es tracta a main()
    tk = ttk = filedialog = messagebox = None

MAPPERS = [
    ("Automàtic", "auto"),
    ("Sense mapper (8/16/32 KB)", "plain"),
    ("Konami", "konami"),
    ("Konami SCC", "scc"),
    ("ASCII8", "ascii8"),
    ("ASCII16", "ascii16"),
    ("ASCII8F8 (Taito)", "ascii8f8"),
    ("ASCII16F8 (Taito)", "ascii16f8"),
]
AUTO_SIZE = "Automàtica"
SIZES = [AUTO_SIZE, "8", "16", "32", "64", "128", "256", "512", "1024", "2048"]

HINTS = {
    "no_reader": ("No s'ha trobat el lector (VID 1125, PID AC01/AC02) o no s'ha pogut obrir.\n"
                  "Comprova la connexió. A Linux, que la regla udev estigui instal·lada; a Windows, "
                  "el driver WinUSB (Zadig)."),
    "no_cart": "El lector no detecta cap cartutx. Comprova que està ben encaixat.",
    "unknown_mapper": "No s'ha reconegut el mapper. Tria'l manualment i, si cal, indica també la mida.",
    "unknown_size": "No s'ha pogut determinar la mida. Indica-la manualment.",
    "unstable": ("Les lectures no són repetibles. Desconnecta i torna a connectar el lector, "
                 "reposiciona el cartutx i torna-ho a provar."),
}


# ----------------------------------------------------------------------------------------------
# Lògica pura (sense interfície): es pot provar sense pantalla
# ----------------------------------------------------------------------------------------------
def exe_name():
    return "msxdump.exe" if os.name == "nt" else "msxdump"


def find_msxdump():
    """Busca msxdump a la carpeta del script, a la carpeta pare, al directori actual i al PATH."""
    here = os.path.dirname(os.path.abspath(__file__))
    for d in (here, os.path.join(here, os.pardir), os.getcwd()):
        p = os.path.join(d, exe_name())
        if os.path.isfile(p):
            return os.path.abspath(p)
    return shutil.which("msxdump") or ""


def build_command(exe, out_path=None, mapper="auto", size_kb=None, ref=None,
                  reset=False, verbose=False, probe=False):
    cmd = [exe, "-g"]
    if reset:
        cmd.append("-r")
    if verbose:
        cmd.append("-v")
    if probe:
        cmd.append("-t")
        return cmd
    if mapper and mapper != "auto":
        cmd += ["-m", mapper]
    if size_kb:
        cmd += ["-s", str(int(size_kb))]
    if ref:
        cmd += ["-R", ref]
    cmd.append(out_path)
    return cmd


_RE_READER = re.compile(r"^Reader: enabled=(\d+) inserted=(\d+)")
_RE_MAPPER = re.compile(r"^Mapper: (.+)$")
_RE_SIZE = re.compile(r"^Size: (\d+) banks x (\d+) KB = (\d+) KB")
_RE_BANK = re.compile(r"Reading bank\s+(\d+)/(\d+) @ ROM offset (0x[0-9A-Fa-f]+) \| data: ([0-9A-F ]+?)\s*(\[= ref\]|\[DIFFERS\])?\s*$")
_RE_DONE = re.compile(r"^Wrote (\d+) bytes \((\d+) KB, (.+?)\) to (.+?)\s+CRC32=([0-9A-Fa-f]{8})\s*$")
_RE_REFCHK = re.compile(r"^Reference check: (\d+) of (\d+) banks identical")
_RE_REFEND = re.compile(r"^Reference CRC32=([0-9A-Fa-f]{8}).*: the dump (?:is )?(IDENTICAL|DIFFERS)")

_ERRORS = [
    ("No MSX Game Reader found", "no_reader"),
    ("No cartridge detected", "no_cart"),
    ("Mapper not recognised", "unknown_mapper"),
    ("Could not determine the ROM size", "unknown_size"),
    ("Reads are not repeatable", "unstable"),
]


def parse_line(line):
    """Converteix una línia de msxdump en un esdeveniment (tipus, ...) o ('log', línia)."""
    m = _RE_BANK.search(line)
    if m:
        state = {"[= ref]": "same", "[DIFFERS]": "diff"}.get(m.group(5), None)
        return ("bank", int(m.group(1)), int(m.group(2)), m.group(3), m.group(4).strip(), state)
    m = _RE_READER.match(line)
    if m:
        return ("reader", m.group(1) == "1", m.group(2) == "1")
    m = _RE_MAPPER.match(line)
    if m:
        return ("mapper", m.group(1))
    m = _RE_SIZE.match(line)
    if m:
        return ("size", int(m.group(1)), int(m.group(2)), int(m.group(3)))
    m = _RE_DONE.match(line)
    if m:
        return ("done", int(m.group(1)), int(m.group(2)), m.group(3), m.group(4), m.group(5).upper())
    m = _RE_REFCHK.match(line)
    if m:
        return ("refcheck", int(m.group(1)), int(m.group(2)))
    m = _RE_REFEND.match(line)
    if m:
        return ("refend", m.group(1).upper(), m.group(2) == "IDENTICAL")
    for needle, code in _ERRORS:
        if needle in line:
            return ("error", code, line)
    return ("log", line)


class Runner:
    """Executa msxdump en un fil i deixa les línies en una cua."""

    def __init__(self, cmd):
        self.cmd = cmd
        self.q = queue.Queue()
        self.proc = None
        self.thread = None
        self.cancelled = False

    def start(self):
        kwargs = {}
        if os.name == "nt":
            kwargs["creationflags"] = 0x08000000  # CREATE_NO_WINDOW
        try:
            self.proc = subprocess.Popen(self.cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                         stdin=subprocess.DEVNULL, **kwargs)
        except OSError as e:
            self.q.put(("start_error", str(e)))
            return False
        self.thread = threading.Thread(target=self._pump, daemon=True)
        self.thread.start()
        return True

    def _pump(self):
        for raw in iter(self.proc.stdout.readline, b""):
            self.q.put(("line", raw.decode("utf-8", "replace").rstrip("\r\n")))
        self.q.put(("exit", self.proc.wait()))

    def cancel(self):
        self.cancelled = True
        if self.proc is not None and self.proc.poll() is None:
            try:
                self.proc.terminate()
            except OSError:
                pass

    def running(self):
        return self.proc is not None and self.proc.poll() is None

    def drain(self):
        items = []
        while True:
            try:
                items.append(self.q.get_nowait())
            except queue.Empty:
                return items


def open_folder(path):
    try:
        if os.name == "nt":
            os.startfile(path)  # noqa
        elif sys.platform == "darwin":
            subprocess.Popen(["open", path])
        else:
            subprocess.Popen(["xdg-open", path])
    except Exception:
        pass


# ----------------------------------------------------------------------------------------------
# Finestra
# ----------------------------------------------------------------------------------------------
class App:
    def __init__(self, root):
        self.root = root
        self.runner = None
        self.mode = None            # "read" o "probe"
        self.info = {}
        self.last_error = None
        root.title("MSX Game Reader – bolcat de cartutxos")
        root.minsize(720, 560)

        self.exe = tk.StringVar(value=find_msxdump())
        self.out = tk.StringVar(value="")
        self.ref = tk.StringVar(value="")
        self.mapper = tk.StringVar(value=MAPPERS[0][0])
        self.size = tk.StringVar(value=AUTO_SIZE)
        self.reset = tk.BooleanVar(value=False)
        self.verbose = tk.BooleanVar(value=False)

        frm = ttk.Frame(root, padding=10)
        frm.grid(row=0, column=0, sticky="nsew")
        root.columnconfigure(0, weight=1)
        root.rowconfigure(0, weight=1)
        frm.columnconfigure(1, weight=1)
        frm.rowconfigure(8, weight=1)

        def row_entry(r, label, var, button_text, command):
            ttk.Label(frm, text=label).grid(row=r, column=0, sticky="w", pady=2)
            ttk.Entry(frm, textvariable=var).grid(row=r, column=1, sticky="ew", padx=6, pady=2)
            ttk.Button(frm, text=button_text, command=command).grid(row=r, column=2, sticky="ew", pady=2)

        row_entry(0, "Programa msxdump:", self.exe, "Cerca…", self.pick_exe)
        row_entry(1, "Fitxer de sortida (.rom):", self.out, "Desa com a…", self.pick_out)
        row_entry(2, "ROM de referència (opcional):", self.ref, "Cerca…", self.pick_ref)

        ttk.Label(frm, text="Mapper:").grid(row=3, column=0, sticky="w", pady=2)
        ttk.Combobox(frm, textvariable=self.mapper, values=[m[0] for m in MAPPERS],
                     state="readonly").grid(row=3, column=1, sticky="w", padx=6, pady=2)
        ttk.Label(frm, text="Mida (KB):").grid(row=4, column=0, sticky="w", pady=2)
        ttk.Combobox(frm, textvariable=self.size, values=SIZES).grid(row=4, column=1, sticky="w", padx=6, pady=2)

        opts = ttk.Frame(frm)
        opts.grid(row=5, column=0, columnspan=3, sticky="w", pady=2)
        ttk.Checkbutton(opts, text="Reinicia el dispositiu USB abans de llegir",
                        variable=self.reset).pack(side="left", padx=(0, 14))
        ttk.Checkbutton(opts, text="Mostra tots els missatges USB (detallat)",
                        variable=self.verbose).pack(side="left")

        btns = ttk.Frame(frm)
        btns.grid(row=6, column=0, columnspan=3, sticky="ew", pady=8)
        self.btn_read = ttk.Button(btns, text="Llegeix el cartutx", command=self.start_read)
        self.btn_read.pack(side="left", padx=(0, 6))
        self.btn_cancel = ttk.Button(btns, text="Cancel·la", command=self.cancel, state="disabled")
        self.btn_cancel.pack(side="left", padx=(0, 6))
        self.btn_probe = ttk.Button(btns, text="Diagnòstic USB", command=self.start_probe)
        self.btn_probe.pack(side="left", padx=(0, 6))
        ttk.Button(btns, text="Esborra el registre", command=self.clear_log).pack(side="right")

        self.bar = ttk.Progressbar(frm, mode="determinate", maximum=100)
        self.bar.grid(row=7, column=0, columnspan=2, sticky="ew", pady=(0, 2))
        self.progress_label = ttk.Label(frm, text="")
        self.progress_label.grid(row=7, column=2, sticky="e")

        logframe = ttk.Frame(frm)
        logframe.grid(row=8, column=0, columnspan=3, sticky="nsew")
        logframe.columnconfigure(0, weight=1)
        logframe.rowconfigure(0, weight=1)
        self.log = tk.Text(logframe, height=14, wrap="none", state="disabled")
        self.log.grid(row=0, column=0, sticky="nsew")
        sb = ttk.Scrollbar(logframe, orient="vertical", command=self.log.yview)
        sb.grid(row=0, column=1, sticky="ns")
        self.log.configure(yscrollcommand=sb.set)

        self.summary = tk.StringVar(value="Llest. Connecta el lector, posa-hi un cartutx i prem «Llegeix el cartutx».")
        ttk.Label(frm, textvariable=self.summary, wraplength=680, justify="left").grid(
            row=9, column=0, columnspan=3, sticky="w", pady=(8, 0))

        root.protocol("WM_DELETE_WINDOW", self.on_close)

    # --- diàlegs de fitxers ---
    def pick_exe(self):
        p = filedialog.askopenfilename(title="Selecciona msxdump")
        if p:
            self.exe.set(p)

    def pick_out(self):
        initial = os.path.join(os.path.expanduser("~"), "roms")
        if not os.path.isdir(initial):
            initial = os.path.expanduser("~")
        p = filedialog.asksaveasfilename(title="Desa la ROM com a", defaultextension=".rom",
                                         initialdir=initial,
                                         filetypes=[("ROM MSX", "*.rom"), ("Tots els fitxers", "*.*")])
        if p:
            self.out.set(p)

    def pick_ref(self):
        p = filedialog.askopenfilename(title="ROM de referència",
                                       filetypes=[("ROM MSX", "*.rom"), ("Tots els fitxers", "*.*")])
        if p:
            self.ref.set(p)

    # --- registre ---
    def log_line(self, text):
        self.log.configure(state="normal")
        self.log.insert("end", text + "\n")
        self.log.see("end")
        self.log.configure(state="disabled")

    def clear_log(self):
        self.log.configure(state="normal")
        self.log.delete("1.0", "end")
        self.log.configure(state="disabled")

    # --- execució ---
    def _mapper_code(self):
        label = self.mapper.get()
        for text, code in MAPPERS:
            if text == label:
                return code
        return "auto"

    def _size_value(self):
        txt = self.size.get().strip()
        if not txt or txt == AUTO_SIZE:
            return None
        try:
            v = int(txt)
        except ValueError:
            raise ValueError("La mida ha de ser un nombre de KB (per exemple 128) o «%s»." % AUTO_SIZE)
        if v <= 0:
            raise ValueError("La mida ha de ser més gran que 0.")
        return v

    def _set_running(self, running):
        self.btn_read.configure(state="disabled" if running else "normal")
        self.btn_probe.configure(state="disabled" if running else "normal")
        self.btn_cancel.configure(state="normal" if running else "disabled")

    def _begin(self, cmd, mode):
        self.info = {}
        self.last_error = None
        self.mode = mode
        self.bar.stop()
        self.bar.configure(mode="indeterminate")
        self.bar.start(20)
        self.progress_label.configure(text="")
        self.log_line("$ " + " ".join(cmd))
        self.runner = Runner(cmd)
        if not self.runner.start():
            self.bar.stop()
            self.bar.configure(mode="determinate", value=0)
            msg = self.runner.drain()[0][1]
            messagebox.showerror("No s'ha pogut executar msxdump", msg)
            return
        self._set_running(True)
        self.summary.set("Llegint…" if mode == "read" else "Executant el diagnòstic USB…")
        self.root.after(100, self.poll)

    def _check_exe(self):
        exe = self.exe.get().strip()
        if not exe or not os.path.isfile(exe):
            messagebox.showerror("Falta msxdump", "No trobo el programa msxdump. Indica'n la ruta amb «Cerca…».")
            return None
        return exe

    def start_read(self):
        exe = self._check_exe()
        if exe is None:
            return
        out = self.out.get().strip()
        if not out:
            self.pick_out()
            out = self.out.get().strip()
            if not out:
                return
        if os.path.exists(out) and not messagebox.askyesno("Fitxer existent", "«%s» ja existeix. El sobreescric?" % out):
            return
        ref = self.ref.get().strip() or None
        if ref and not os.path.isfile(ref):
            messagebox.showerror("ROM de referència", "No existeix el fitxer de referència.")
            return
        try:
            size = self._size_value()
        except ValueError as e:
            messagebox.showerror("Mida no vàlida", str(e))
            return
        cmd = build_command(exe, out_path=out, mapper=self._mapper_code(), size_kb=size, ref=ref,
                            reset=self.reset.get(), verbose=self.verbose.get())
        self._begin(cmd, "read")

    def start_probe(self):
        exe = self._check_exe()
        if exe is None:
            return
        cmd = build_command(exe, reset=self.reset.get(), verbose=self.verbose.get(), probe=True)
        self._begin(cmd, "probe")

    def cancel(self):
        if self.runner is not None and self.runner.running():
            self.runner.cancel()
            self.summary.set("Cancel·lant…")

    def on_close(self):
        if self.runner is not None and self.runner.running():
            if not messagebox.askyesno("Surt", "Hi ha una lectura en curs. Vols cancel·lar-la i sortir?"):
                return
            self.runner.cancel()
        self.root.destroy()

    # --- procés de la sortida ---
    def poll(self):
        for kind, payload in self.runner.drain():
            if kind == "line":
                self.handle_line(payload)
            elif kind == "exit":
                self.finish(payload)
                return
        self.root.after(100, self.poll)

    def handle_line(self, line):
        ev = parse_line(line)
        kind = ev[0]
        self.log_line(line)
        if kind == "bank":
            _, i, n, offset, data, state = ev
            if str(self.bar.cget("mode")) != "determinate":
                self.bar.stop()
                self.bar.configure(mode="determinate")
            self.bar.configure(maximum=n, value=i)
            self.progress_label.configure(text="Banc %d/%d" % (i, n))
            if state == "diff":
                self.info["diff_banks"] = self.info.get("diff_banks", 0) + 1
        elif kind == "reader":
            self.info["reader"] = ev[1:]
        elif kind == "mapper":
            self.info["mapper"] = ev[1]
            self.summary.set("Mapper detectat: %s" % ev[1])
        elif kind == "size":
            self.info["size_kb"] = ev[3]
            self.summary.set("%s – %d KB (%d bancs de %d KB)" % (self.info.get("mapper", ""), ev[3], ev[1], ev[2]))
        elif kind == "done":
            self.info["done"] = ev
        elif kind == "refcheck":
            self.info["refcheck"] = ev[1:]
        elif kind == "refend":
            self.info["refend"] = ev[1:]
        elif kind == "error":
            self.last_error = ev[1]

    def finish(self, rc):
        self.bar.stop()
        self.bar.configure(mode="determinate")
        self._set_running(False)
        cancelled = self.runner.cancelled
        if cancelled:
            self.bar.configure(value=0)
            self.progress_label.configure(text="")
            self.summary.set("Lectura cancel·lada. Si has interromput una transferència, desconnecta i "
                             "torna a connectar el lector abans de tornar-ho a provar.")
            return
        if self.mode == "probe":
            self.summary.set("Diagnòstic acabat (vegeu el registre).")
            return
        if rc == 0 and "done" in self.info:
            _, nbytes, kb, mapper, path, crc = self.info["done"]
            self.bar.configure(value=self.bar.cget("maximum"))
            text = "Fet: %d bytes (%d KB, %s)\nCRC32: %s\nFitxer: %s" % (nbytes, kb, mapper, crc, path)
            if "refend" in self.info:
                text += "\nReferència: %s" % ("idèntica" if self.info["refend"][1] else "DIFERENT")
            if "refcheck" in self.info:
                text += " (%d de %d bancs idèntics)" % self.info["refcheck"]
            self.summary.set(text.replace("\n", "  |  "))
            messagebox.showinfo("Cartutx bolcat", text)
            return
        hint = HINTS.get(self.last_error, "Mira el registre per veure el detall; prova «Mostra tots els missatges USB».")
        self.summary.set("Error. " + hint)
        messagebox.showerror("No s'ha pogut llegir el cartutx", hint)


def main():
    if tk is None:
        sys.stderr.write("Falta Tkinter. A Debian/Ubuntu: sudo apt install python3-tk\n")
        return 1
    root = tk.Tk()
    App(root)
    root.mainloop()
    return 0


if __name__ == "__main__":
    sys.exit(main())
