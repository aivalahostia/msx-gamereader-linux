#!/usr/bin/env python3
"""Proves de la lògica de la interfície amb un msxdump fals i Tkinter simulat (sense pantalla)."""
import os, sys, time, tempfile, types
from unittest import mock

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, os.pardir, "gui"))

# --- Tkinter simulat ---
class Var:
    def __init__(self, value=""): self.v = value
    def get(self): return self.v
    def set(self, v): self.v = v
fake_tk = mock.MagicMock(); fake_tk.StringVar = Var; fake_tk.BooleanVar = Var
fake_ttk = mock.MagicMock(); fake_fd = mock.MagicMock(); fake_mb = mock.MagicMock()
fake_tk.ttk = fake_ttk; fake_tk.filedialog = fake_fd; fake_tk.messagebox = fake_mb
sys.modules.update({"tkinter": fake_tk, "tkinter.ttk": fake_ttk, "tkinter.filedialog": fake_fd, "tkinter.messagebox": fake_mb})
import msxdump_gui as g

fails = 0
def check(name, cond):
    global fails
    print("%-62s %s" % (name, "OK" if cond else "FAIL"))
    if not cond: fails += 1

# --- parse_line amb línies reals ---
check("parse reader", g.parse_line("Reader: enabled=1 inserted=1") == ("reader", True, True))
check("parse mapper", g.parse_line("Mapper: Konami SCC (8KB banks)") == ("mapper", "Konami SCC (8KB banks)"))
check("parse size", g.parse_line("Size: 16 banks x 8 KB = 128 KB") == ("size", 16, 8, 128))
ev = g.parse_line("Reading bank  14/32 @ ROM offset 0x01A000 | data: 66 00 06 66 DD 00 66 D6 [= ref]   ")
check("parse bank (= ref)", ev == ("bank", 14, 32, "0x01A000", "66 00 06 66 DD 00 66 D6", "same"))
ev = g.parse_line("Reading bank   1/16 @ ROM offset 0x000000 | data: 41 42 90 40 00 00 00 00")
check("parse bank (sense referència)", ev[0] == "bank" and ev[5] is None and ev[3] == "0x000000")
ev = g.parse_line("Reading bank  12/32 @ ROM offset 0x016000 | data: C3 33 60 C3 D4 60 00 F5 [DIFFERS] ")
check("parse bank (DIFFERS)", ev[0] == "bank" and ev[5] == "diff")
ev = g.parse_line("Wrote 131072 bytes (128 KB, Konami SCC (8KB banks)) to nemesis2.rom  CRC32=32ABA4E3")
check("parse done", ev == ("done", 131072, 128, "Konami SCC (8KB banks)", "nemesis2.rom", "32ABA4E3"))
check("parse error no_reader", g.parse_line("No MSX Game Reader found or it could not be opened")[1] == "no_reader")
check("parse error unknown mapper", g.parse_line("Mapper not recognised (best match 0/9). Use -m")[1] == "unknown_mapper")
check("parse log", g.parse_line("Discarded 3 stale byte(s) from the reader: 01 FF 00")[0] == "log")
check("parse refcheck", g.parse_line("Reference check: 29 of 32 banks identical.") == ("refcheck", 29, 32))
check("parse refend DIFFERS", g.parse_line("Reference CRC32=243215E9, size 262144 bytes: the dump DIFFERS from the reference") == ("refend", "243215E9", False))
check("parse refend IDENTICAL", g.parse_line("Reference CRC32=243215E9, size 262144 bytes: the dump is IDENTICAL to the reference") == ("refend", "243215E9", True))

# --- build_command ---
check("cmd auto", g.build_command("x", out_path="o.rom") == ["x", "-g", "o.rom"])
check("cmd forçat", g.build_command("x", "o.rom", "ascii8", 256, "r.rom", True, True) ==
      ["x", "-g", "-r", "-v", "-m", "ascii8", "-s", "256", "-R", "r.rom", "o.rom"])
check("cmd probe", g.build_command("x", probe=True) == ["x", "-g", "-t"])

# --- Runner + App amb el msxdump fals ---
FAKE = os.path.join(HERE, "fake_msxdump.py")
def run_app(scenario, mapper_label="Automàtic", size="Automàtica", probe=False):
    os.environ["FAKE_SCENARIO"] = scenario
    fake_mb.reset_mock(); fake_mb.askyesno.return_value = True
    root = mock.MagicMock()
    app = g.App(root)
    tmp = tempfile.mkdtemp(); out = os.path.join(tmp, "prova.rom")
    app.exe.set(FAKE); app.out.set(out); app.mapper.set(mapper_label); app.size.set(size)
    (app.start_probe if probe else app.start_read)()
    t0 = time.time()
    while app.runner.running() or not app.runner.q.empty():
        app.poll(); time.sleep(0.03)
        if time.time() - t0 > 20: break
    app.poll()
    return app, out

app, out = run_app("ok")
check("lectura: fitxer creat de 256 KB", os.path.isfile(out) and os.path.getsize(out) == 262144)
check("lectura: mapper i mida capturats", app.info.get("mapper") == "ASCII8 (8KB banks)" and app.info.get("size_kb") == 256)
check("lectura: 3 bancs diferents comptats", app.info.get("diff_banks") == 3)
check("lectura: resum amb CRC mostrat", fake_mb.showinfo.called and "CRC32" in fake_mb.showinfo.call_args[0][1])
check("lectura: referència detectada com a diferent", app.info.get("refend", (None, True))[1] is False)

app, out = run_app("noreader")
check("error: cap lector -> missatge d'error amb pista", fake_mb.showerror.called and "udev" in fake_mb.showerror.call_args[0][1])

app, out = run_app("ok", probe=True)
check("diagnòstic: s'executa sense crear fitxer", not os.path.exists(out) and app.mode == "probe")

# cancel·lació
os.environ["FAKE_SCENARIO"] = "slow"; fake_mb.reset_mock()
root = mock.MagicMock(); app = g.App(root)
app.exe.set(FAKE); app.out.set(os.path.join(tempfile.mkdtemp(), "c.rom"))
app.start_read(); time.sleep(0.5); app.poll(); app.cancel()
t0 = time.time()
while (app.runner.running() or not app.runner.q.empty()) and time.time() - t0 < 10:
    app.poll(); time.sleep(0.03)
app.poll()
check("cancel·lació: procés aturat", not app.runner.running() and app.runner.cancelled)
check("cancel·lació: no mostra error ni èxit", not fake_mb.showerror.called and not fake_mb.showinfo.called)

# mida invàlida
os.environ["FAKE_SCENARIO"] = "ok"; fake_mb.reset_mock()
root = mock.MagicMock(); app = g.App(root); app.exe.set(FAKE); app.out.set(os.path.join(tempfile.mkdtemp(), "z.rom")); app.size.set("abc")
app.start_read()
check("mida invàlida: avís i no s'inicia", fake_mb.showerror.called and app.runner is None)

print("TOT CORRECTE" if not fails else "HI HA ERRORS (%d)" % fails)
sys.exit(1 if fails else 0)
