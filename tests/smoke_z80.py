#!/usr/bin/env python3
"""Smoke test do binario do Pak Man num emulador Z80 generico
(sem BIOS): carrega em 0x0100, entra em 0x0200 (modo
gaming/TLOAD do z88dk), simula AY-3-8910 e porta 0x80,
dispara a IRQ de 368 Hz e confere a VRAM CG6 128x192 ou
GR 128x64. Variaveis lidas pelos enderecos do .map (-m);
ent_*/ghost_* sao signed/unsigned char (leitura byte a byte).

A simulacao do AY impoe a direcao do reg7, comecando com
reg7=0xFF (errada de proposito): o latch de linha (reg14) so
vale com IOA saida e a matriz (reg15) so le com IOB entrada.

Matriz (bits ativos em 0):
  Y1 (0xFD): A=01 I/joy-sobe=02 Q/joy-desce=04 Y/joy-esq=08
             1/joy-dir=10 9/fogo=20
  Y0 (0xFE): P=04   Y5 (0xDF): M=02   Y7 (0x7F): O=02
  Y4 (0xEF): espaco=08
Teclado: Q sobe, A desce, O esquerda, P direita, M comeca.
Joystick: direcoes; fogo comeca/volta.

Cenarios, cada um numa maquina fresca:
  0. labirinto (lido de src/pak.c): todo ponto/pilula e a
     fruta alcancaveis a partir da saida do Pak, com o tunel
     ligando os lados; casa e porta nao sao alcancaveis.
  1. titulo -> M comeca (teclado): Pak anda e come pontos,
     Q/A/O/P mudam a direcao, tunel atravessa para o outro
     lado, fruta aparece aos 30 itens e e comida, pilula
     assusta os fantasmas e fantasma plantado e comido,
     limpar a fase avanca.
  2. fantasma da casa sai pela porta e comeca a cacar.
  3. fantasma plantado no Pak sem pilula: perde vida.
  4. fogo do joystick comeca (modo joystick): direcoes andam.
  5. ultima vida perdida: fim de jogo e volta ao titulo.
  6. cena do preview (maquina fresca, fruta na tela).
Previews: preview-<modo>.png e preview-title-<modo>.png.
Uso: smoke_z80.py [pak|pak-gr]  (modo inferido do nome)
"""
import re
import sys
from collections import deque
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "pak"
GR = "-gr" in BIN or (len(sys.argv) > 2 and sys.argv[2] == "gr")
SCREEN_H = 64 if GR else 192
VIDEO_VAL = 0x88 if GR else 0x98
MODE = "gr" if GR else "cg6"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_ent_x", "_ent_y", "_ent_nx", "_ent_ny",
             "_ent_dir", "_ent_prog", "_pak_want_dir",
             "_score", "_lives", "_level", "_dots_left",
             "_dots_eaten", "_pills_eaten", "_ghosts_eaten",
             "_deaths", "_fruit_active", "_fruit_timer",
             "_fruit_eaten", "_fright_frames", "_ghost_active",
             "_ghost_state", "_ghost_release", "_game_state",
             "_control_joystick_mode", "_ticks"):
    if name not in symbols:
        print("SMOKE TEST: FALHOU (sem simbolo", name,
              "no .map; rode ./build.sh)")
        sys.exit(1)


class Sim:
    def __init__(self):
        self.m = z80.Z80Machine()
        self.m.set_memory_block(0x0100, open(BIN, "rb").read())
        self.m.set_memory_block(0x0038,
                                bytes([0xC3, 0x3B, 0x00, 0xED, 0x4D]))
        self.m.pc = 0x0200
        self.m.sp = 0x3FFF
        self.ay_reg = 0
        self.ay_regs = [0] * 16
        self.ay_regs[7] = 0xFF      # direcao errada de proposito
        self.keylatch = 0xFF
        self.video_mode = None
        self.pressed = {line: 0 for line in range(8)}
        self.reg7_writes = 0
        self.latches_seen = set()
        self.direction_violations = 0
        self.m.set_output_callback(self.on_output)
        self.m.set_input_callback(self.on_input)

    def on_output(self, port, value):
        port &= 0xFF
        if port == 0x80:
            self.video_mode = value
        elif port == 0x20:
            self.ay_reg = value & 0x0F
        elif port == 0x60:
            reg = self.ay_reg
            if reg == 7:
                self.reg7_writes += 1
            if reg == 14:
                if self.ay_regs[7] & 0x40:
                    self.keylatch = value
                    self.latches_seen.add(value)
                else:
                    self.direction_violations += 1
            self.ay_regs[reg] = value

    def on_input(self, port):
        port &= 0xFF
        if port == 0x40:
            if self.ay_reg == 15:
                if self.ay_regs[7] & 0x80:
                    self.direction_violations += 1
                    return self.ay_regs[15]
                data = 0xFF
                for line, mask in self.pressed.items():
                    if not (self.keylatch >> line) & 1:
                        data &= ~mask
                return data & 0xFF
            return self.ay_regs[self.ay_reg]
        return 0xFF

    def run(self, sec):
        for _ in range(int(sec * 368)):
            self.m.ticks_to_stop = 3579545 // 368
            self.m.run()
            self.m.on_handle_active_int()

    def press(self, line, mask, sec=0.3):
        self.pressed[line] = mask
        self.run(sec)
        self.pressed[line] = 0
        self.run(0.3)

    def hold(self, line, mask, sec):
        self.pressed[line] = mask
        self.run(sec)
        self.pressed[line] = 0

    def var(self, name, idx=0):
        addr = symbols[name] + idx * 2
        value = self.m.memory[addr] | (self.m.memory[addr + 1] << 8)
        return value - 0x10000 if value & 0x8000 else value

    def poke(self, name, value, idx=0):
        addr = symbols[name] + idx * 2
        self.m.memory[addr] = value & 0xFF
        self.m.memory[addr + 1] = (value >> 8) & 0xFF

    def var_b(self, name, idx=0):
        value = self.m.memory[symbols[name] + idx]
        return value - 0x100 if value & 0x80 else value

    def poke_b(self, name, value, idx=0):
        self.m.memory[symbols[name] + idx] = value & 0xFF

    def colors(self):
        counts = [0, 0, 0, 0]
        for i in range(0x8000, 0x8000 + SCREEN_H * 32):
            b = self.m.memory[i]
            for shift in (6, 4, 2, 0):
                counts[(b >> shift) & 3] += 1
        return counts

    def pixel(self, x, y):
        b = self.m.memory[0x8000 + y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


def save_png_best(sim, png, sec=0.4):
    # captura o quadro com mais vermelho+amarelo (objetos
    # desenhados, nao o meio do apagar/redesenhar)
    best = None
    best_red = -1
    for _ in range(int(sec / 0.003)):
        sim.run(0.003)
        red = sim.colors()[3] + sim.colors()[1]
        if red > best_red:
            best_red = red
            best = bytes(sim.m.memory[0x8000:
                                      0x8000 + SCREEN_H * 32])
    sim.m.memory[0x8000:0x8000 + SCREEN_H * 32] = best
    save_png(sim, png)


def save_png(sim, png):
    palette = [(0, 200, 0), (240, 220, 0), (0, 60, 220),
               (220, 30, 30)]
    from PIL import Image
    img = Image.new("RGB", (128, SCREEN_H))
    img.putdata([palette[sim.pixel(x, y)]
                 for y in range(SCREEN_H) for x in range(128)])
    # 512x768 nos dois modos: no GR os pixels ficam altos,
    # como na tela de verdade (64 linhas esticadas)
    img = img.resize((512, 768), Image.NEAREST)
    img.save(png)


checks = []


def check(name, ok, detail=""):
    checks.append(ok)
    print(("OK  " if ok else "FALHA"), name, detail)


def freeze_ghosts(sim):
    for i in range(4):
        sim.poke_b("_ghost_state", 0, i)
        sim.poke_b("_ghost_active", 0, i)
        sim.poke_b("_ghost_release", 250, i)


def put_pak(sim, x, y):
    sim.poke_b("_ent_x", x, 0)
    sim.poke_b("_ent_y", y, 0)
    sim.poke_b("_ent_nx", x, 0)
    sim.poke_b("_ent_ny", y, 0)
    sim.poke_b("_ent_prog", 0, 0)


def plant_ghost_on_pak(sim):
    sim.poke_b("_ent_x", sim.var_b("_ent_x", 0), 1)
    sim.poke_b("_ent_y", sim.var_b("_ent_y", 0), 1)
    sim.poke_b("_ent_nx", sim.var_b("_ent_x", 0), 1)
    sim.poke_b("_ent_ny", sim.var_b("_ent_y", 0), 1)
    sim.poke_b("_ent_prog", 0, 1)
    sim.poke_b("_ghost_state", 2, 0)
    sim.poke_b("_ghost_active", 1, 0)
    sim.poke_b("_ghost_release", 0, 0)


def start_keyboard(sim):
    sim.run(2.2)
    sim.press(5, 0x02)              # M comeca (teclado)
    sim.run(3.4)                    # banner PREPARE-SE


# ---------- cenario 0: labirinto alcancavel, com tunel
rows = re.findall(r'"([#\.o\-HGSF ]{16})"', open("src/pak.c").read())
check("labirinto 16x12 lido do fonte", len(rows) == 12,
      "%d linhas" % len(rows))
start = [(x, y) for y, r in enumerate(rows)
         for x, c in enumerate(r) if c == 'S'][0]
seen = {start}
queue = deque([start])
while queue:
    x, y = queue.popleft()
    for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        nx, ny = x + dx, y + dy
        if ny == 6 and nx < 0:
            nx = 15                 # tunel
        if ny == 6 and nx > 15:
            nx = 0
        if (nx, ny) in seen or not (0 <= nx < 16 and 0 <= ny < 12):
            continue
        if rows[ny][nx] in '#-HG':
            continue
        seen.add((nx, ny))
        queue.append((nx, ny))
missing = [(x, y) for y, r in enumerate(rows)
           for x, c in enumerate(r)
           if c in '.oF' and (x, y) not in seen]
check("pontos, pilulas e fruta alcancaveis (com tunel)",
      not missing, "faltando %s" % missing)
check("casa e porta nao alcancaveis pelo Pak",
      (7, 6) not in seen and (7, 5) not in seen
      and (0, 6) in seen and (15, 6) in seen)
n_dots = sum(r.count('.') + r.count('o') for r in rows)
check("86 itens (82 pontos + 4 pilulas)", n_dots == 86,
      str(n_dots))

# ---------- cenario 1: titulo, M comeca, controles, tunel,
# fruta, pilula
sim = Sim()
sim.run(2.2)
check("video %s (porta 0x80=0x%02x)" % (MODE.upper(), VIDEO_VAL),
      sim.video_mode == VIDEO_VAL,
      hex(sim.video_mode or 0))
check("reg7 configurado no titulo (IOA saida, IOB entrada)",
      (sim.ay_regs[7] & 0xC0) == 0x40, hex(sim.ay_regs[7]))
check("sem violacao de direcao do AY",
      sim.direction_violations == 0, str(sim.direction_violations))
check("linhas varridas Y0/Y1/Y4/Y5/Y7",
      {0xFE, 0xFD, 0xEF, 0xDF, 0x7F} <= sim.latches_seen,
      str(sorted(hex(x) for x in sim.latches_seen)))
mem = sim.m.memory
check("modo de jogo: variaveis 0x0100 inicializadas",
      mem[0x103] == 0xFF and mem[0x104] == 0x01 and mem[0x106] == 0x00
      and mem[0x11B] == 0xFF and mem[0x120] == 0xC9
      and mem[0x125] == 0xFF and mem[0x130] == 0xC9
      and mem[0x163] == 0x00 and mem[0x164] == 0x80
      and mem[0x165] == 0x00 and mem[0x166] == 0x82)
check("vetor IM1 aponta para a IRQ propria",
      mem[0x38] == 0xC3 and (mem[0x39] | (mem[0x3A] << 8)) != 0x003B,
      hex(mem[0x39] | (mem[0x3A] << 8)))
check("titulo desenhado (paredes verdes + fundo azul + vermelho)",
      sim.colors()[0] > SCREEN_H * 8 and sim.colors()[2] > SCREEN_H * 8
      and sim.colors()[3] > 30, str(sim.colors()))
check("estado titulo", sim.var("_game_state") == 0,
      str(sim.var("_game_state")))
save_png_best(sim, "preview-title-%s.png" % MODE)
print("preview-title-%s.png atualizado" % MODE)

sim.press(5, 0x02)                  # M comeca (teclado)
sim.run(3.4)
freeze_ghosts(sim)
check("M comeca no modo teclado, fase 1, 86 itens",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_game_state") == 1
      and sim.var("_lives") == 3 and sim.var("_level") == 1
      and sim.var("_dots_left") + sim.var("_dots_eaten") == 86,
      "vidas=%d fase=%d itens=%d+%d" % (
      sim.var("_lives"), sim.var("_level"),
      sim.var("_dots_left"), sim.var("_dots_eaten")))
sim.run(1.0)
check("Pak anda sozinho e come pontos (+10 cada)",
      sim.var("_dots_eaten") >= 1 and sim.var("_score") >= 10,
      "comidos=%d pontos=%d casa=(%d,%d)" % (
      sim.var("_dots_eaten"), sim.var("_score"),
      sim.var_b("_ent_x", 0), sim.var_b("_ent_y", 0)))
# direcoes do teclado, a partir de casas conhecidas
put_pak(sim, 6, 9)
sim.poke_b("_ent_dir", 3, 0)
sim.poke_b("_pak_want_dir", 0)      # quer subir
sim.hold(1, 0x04, 0.8)              # Q sobe (para na fruta)
check("Q sobe", sim.var_b("_ent_y", 0) == 8,
      "casa=(%d,%d)" % (sim.var_b("_ent_x", 0),
                        sim.var_b("_ent_y", 0)))
sim.hold(1, 0x01, 0.8)              # A desce (para no muro)
check("A desce", sim.var_b("_ent_y", 0) == 10,
      "casa=(%d,%d)" % (sim.var_b("_ent_x", 0),
                        sim.var_b("_ent_y", 0)))
put_pak(sim, 8, 9)
sim.poke_b("_ent_dir", 3, 0)
x0 = sim.var_b("_ent_x", 0)
sim.hold(7, 0x02, 0.8)              # O esquerda
check("O anda para a esquerda", sim.var_b("_ent_x", 0) < x0,
      "x %d -> %d" % (x0, sim.var_b("_ent_x", 0)))
x0 = sim.var_b("_ent_x", 0)
sim.hold(0, 0x04, 0.8)              # P direita
check("P anda para a direita", sim.var_b("_ent_x", 0) > x0,
      "x %d -> %d" % (x0, sim.var_b("_ent_x", 0)))
# tunel: entra pela esquerda, sai pela direita
freeze_ghosts(sim)
put_pak(sim, 2, 6)
sim.poke_b("_ent_dir", 2, 0)
sim.poke_b("_pak_want_dir", 2)
sim.hold(7, 0x02, 1.2)              # O pelo tunel
check("tunel atravessa para o outro lado",
      sim.var_b("_ent_y", 0) == 6 and sim.var_b("_ent_x", 0) >= 12,
      "casa=(%d,%d)" % (sim.var_b("_ent_x", 0),
                        sim.var_b("_ent_y", 0)))
# fruta aparece aos 30 itens e pode ser comida
freeze_ghosts(sim)
sim.poke("_dots_eaten", 29)
sim.poke("_fruit_active", 0)
put_pak(sim, 1, 1)
sim.poke_b("_ent_dir", 3, 0)
sim.poke_b("_pak_want_dir", 3)
sim.hold(0, 0x04, 0.5)              # P come o 30o item
check("fruta aparece aos 30 itens",
      sim.var("_fruit_active") == 1
      and sim.var("_fruit_timer") > 0,
      "ativa=%d timer=%d comidos=%d" % (
      sim.var("_fruit_active"), sim.var("_fruit_timer"),
      sim.var("_dots_eaten")))
put_pak(sim, 6, 9)
sim.poke_b("_ent_dir", 3, 0)
sim.poke_b("_pak_want_dir", 0)
s0 = sim.var("_score")
sim.hold(1, 0x04, 0.5)              # Q sobe ate a fruta
check("fruta comida vale +100 na fase 1",
      sim.var("_fruit_eaten") >= 1
      and sim.var("_fruit_active") == 0
      and sim.var("_score") >= s0 + 100,
      "frutas=%d pontos %d -> %d" % (
      sim.var("_fruit_eaten"), s0, sim.var("_score")))
# pilula do canto inferior esquerdo (1,9)
freeze_ghosts(sim)
put_pak(sim, 2, 9)
sim.poke_b("_ent_dir", 2, 0)
sim.poke_b("_pak_want_dir", 2)
s0 = sim.var("_score")
sim.hold(7, 0x02, 0.5)              # O: come a pilula
check("pilula: +50 e fantasmas assustados",
      sim.var("_pills_eaten") >= 1
      and sim.var("_fright_frames") > 0
      and sim.var("_score") >= s0 + 50,
      "pilulas=%d susto=%d pontos %d -> %d" % (
      sim.var("_pills_eaten"), sim.var("_fright_frames"), s0,
      sim.var("_score")))
# fantasma plantado no Pak assustado e comido
plant_ghost_on_pak(sim)
s0 = sim.var("_score")
sim.run(0.5)
check("fantasma assustado tocando o Pak e comido (+200)",
      sim.var("_ghosts_eaten") >= 1
      and sim.var("_score") >= s0 + 200
      and sim.var("_deaths") == 0,
      "fantasmas=%d pontos %d -> %d mortes=%d" % (
      sim.var("_ghosts_eaten"), s0, sim.var("_score"),
      sim.var("_deaths")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))
check("nao travou (halted=False)", not sim.m.halted)
# limpar a fase avanca
freeze_ghosts(sim)
sim.poke("_dots_left", 0)
sim.run(5.2)
check("limpar os pontos avanca de fase e repoe o labirinto",
      sim.var("_level") >= 2 and sim.var("_dots_left") >= 78,
      "fase=%d itens=%d" % (sim.var("_level"),
                            sim.var("_dots_left")))

# ---------- cenario 2: fantasma sai da casa e caca
sim2 = Sim()
start_keyboard(sim2)
check("um fantasma ja comeca cacando fora da casa",
      sim2.var_b("_ghost_active", 0) == 1
      or sim2.var_b("_ghost_state", 0) == 2,
      "estado=%d ativo=%d" % (sim2.var_b("_ghost_state", 0),
                              sim2.var_b("_ghost_active", 0)))
saiu = False
for _ in range(40):                 # ate 10 s, em passos
    sim2.run(0.25)
    if sim2.var_b("_ghost_active", 1) == 1:
        saiu = True
        break
check("segundo fantasma sai da casa pela porta e caca", saiu,
      "estado=%d casa=(%d,%d)" % (
      sim2.var_b("_ghost_state", 1), sim2.var_b("_ent_x", 2),
      sim2.var_b("_ent_y", 2)))
check("nao travou na caca (halted=False)", not sim2.m.halted)

# ---------- cenario 3: fantasma no Pak perde vida
sim3 = Sim()
start_keyboard(sim3)
freeze_ghosts(sim3)
put_pak(sim3, 4, 5)                 # parede a direita: parado
sim3.poke_b("_ent_dir", 3, 0)
sim3.poke_b("_pak_want_dir", 3)
sim3.poke("_fright_frames", 0)
plant_ghost_on_pak(sim3)
sim3.run(3.4)
check("fantasma tocando o Pak perde uma vida",
      sim3.var("_deaths") >= 1 and sim3.var("_lives") == 2,
      "mortes=%d vidas=%d" % (sim3.var("_deaths"),
                              sim3.var("_lives")))

# ---------- cenario 4: joystick
sim4 = Sim()
sim4.run(2.2)
sim4.press(1, 0x20)                 # fogo / tecla 9
sim4.run(3.4)
freeze_ghosts(sim4)
check("fogo comeca no modo joystick",
      sim4.var("_control_joystick_mode") == 1
      and sim4.var("_game_state") == 1
      and sim4.var("_lives") == 3)
put_pak(sim4, 6, 9)
sim4.poke_b("_ent_dir", 3, 0)
sim4.poke_b("_pak_want_dir", 0)     # quer subir
sim4.hold(1, 0x02, 0.8)             # joystick cima
check("joystick cima sobe", sim4.var_b("_ent_y", 0) == 8,
      "casa=(%d,%d)" % (sim4.var_b("_ent_x", 0),
                        sim4.var_b("_ent_y", 0)))
sim4.hold(1, 0x04, 0.8)             # joystick baixo (Q)
check("joystick baixo desce", sim4.var_b("_ent_y", 0) == 10,
      "casa=(%d,%d)" % (sim4.var_b("_ent_x", 0),
                        sim4.var_b("_ent_y", 0)))
x0 = sim4.var_b("_ent_x", 0)
sim4.hold(1, 0x08, 0.8)             # joystick esquerda
check("joystick esquerda anda", sim4.var_b("_ent_x", 0) < x0,
      "x %d -> %d" % (x0, sim4.var_b("_ent_x", 0)))
x0 = sim4.var_b("_ent_x", 0)
sim4.hold(1, 0x10, 0.8)             # joystick direita
check("joystick direita anda", sim4.var_b("_ent_x", 0) > x0,
      "x %d -> %d" % (x0, sim4.var_b("_ent_x", 0)))
check("nao travou no joystick (halted=False)", not sim4.m.halted)

# ---------- cenario 5: fim de jogo volta ao titulo
sim5 = Sim()
start_keyboard(sim5)
freeze_ghosts(sim5)
sim5.poke("_lives", 1)
put_pak(sim5, 4, 5)
sim5.poke_b("_ent_dir", 3, 0)
sim5.poke_b("_pak_want_dir", 3)
sim5.poke("_fright_frames", 0)
plant_ghost_on_pak(sim5)
sim5.run(4.6)
check("perder a ultima vida e fim de jogo",
      sim5.var("_lives") == 0 and sim5.var("_game_state") == 3,
      "vidas=%d estado=%d" % (sim5.var("_lives"),
                              sim5.var("_game_state")))
sim5.press(5, 0x02)                 # M volta
sim5.run(0.4)
check("fogo no fim de jogo volta ao titulo",
      sim5.var("_game_state") == 0, str(sim5.var("_game_state")))

# ---------- cenario 6: cena do preview
sim6 = Sim()
start_keyboard(sim6)
sim6.run(0.6)
freeze_ghosts(sim6)
put_pak(sim6, 8, 9)
sim6.poke_b("_ent_dir", 3, 0)
sim6.poke_b("_pak_want_dir", 3)
for idx, (gx, gy) in enumerate([(10, 4), (7, 5), (8, 6), (6, 6)]):
    sim6.poke_b("_ent_x", gx, idx + 1)
    sim6.poke_b("_ent_y", gy, idx + 1)
    sim6.poke_b("_ent_nx", gx, idx + 1)
    sim6.poke_b("_ent_ny", gy, idx + 1)
    sim6.poke_b("_ent_prog", 0, idx + 1)
    sim6.poke_b("_ent_dir", 2, idx + 1)
sim6.poke("_fruit_active", 1)
sim6.poke("_fruit_timer", 9000)
sim6.poke("_fright_frames", 0)
sim6.run(0.6)                       # assenta a cena
check("cena do preview montada (fruta na tela, sem travar)",
      sim6.var("_fruit_active") == 1 and not sim6.m.halted)
save_png_best(sim6, "preview-%s.png" % MODE, sec=0.25)
print("preview-%s.png atualizado" % MODE)

ok = all(checks)
print("SMOKE TEST (%s):" % MODE.upper(), "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
