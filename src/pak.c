/*
 * PAK MAN MC-1000 - conversao para o CCE MC-1000
 * ---------------------------------------------------
 * Parte do conjunto "MC 1000 - VZ200" do Marcelo. Base
 * declarada: o titulo "Pak Man" do catalogo de software do
 * Dick Smith Electronics VZ-200 e as regras genericas do
 * genero labirinto com pontos e fantasmas (comer todos os
 * pontos, pilulas de energia invertem a caca, fruta de
 * bonus). Codigo, labirinto, desenhos e sons sao originais,
 * escritos em C (z88dk, alvo +mc1000); nenhum codigo,
 * grafico ou labirinto de nenhum programa original foi
 * copiado ou consultado.
 *
 * Duas versoes de video, do mesmo fonte (build.sh):
 *  - CG6 (principal): 128x192, 4 cores, 6 KB de VRAM.
 *  - GR (-DGR_MODE): o modo GR do MC-1000, CG2 128x64,
 *    4 cores, 2 KB de VRAM -- a mesma resolucao grafica do
 *    VZ-200. Labirinto 16x12 casas nas duas; na GR cada casa
 *    tem 8x4 px (pixels altos na tela) e o HUD e compacto.
 *    Regras, controles e sons identicos.
 *
 * Motor reaproveitado dos portes anteriores do Marcelo
 * (Freeway v2 / HERO / River Raid / Lunar Lander / Ghost
 * Hunter / Moon Patrol / Mousetrap, ja no aparelho): modo
 * de jogo do MC-1000 (fita principal com -subtype=gaming,
 * TLOAD, origem 0x0100, entrada 0x0200, pagina
 * 0x0100-0x01FF reinicializada, placar espelhado em
 * MC_SCOREA/MC_SCOREB, IRQ da ROM nao encadeada, IRQ
 * propria de 368 Hz so contando ticks), MC6847 com VRAM
 * direta em 0x8000 e CSS=0 (0=verde paredes, 1=amarelo
 * pontos/Pak/HUD, 2=azul fundo, 3=vermelho fantasmas e
 * fruta), desenho incremental (labirinto desenhado uma
 * vez; so as casas sob os bichos sao repintadas a cada
 * quadro), AY-3-8910 direto com reg7 reescrito a cada
 * varredura da matriz, e joystick 1 em paralelo a linha Y1
 * (sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9): quem
 * comeca escolhe o modo -- fogo = joystick, M/espaco =
 * teclado (Q sobe, A desce, O/P lados). Sem isso Q (mesmo
 * ponto do "baixo" do joystick) brigaria com o "sobe" do
 * teclado. O fogo so comeca/volta; no jogo nao tem acao.
 *
 * Regras (um jogador):
 *  - O Pak come os 82 pontos (10) e as 4 pilulas de
 *    energia dos cantos (50) do labirinto proprio 16x12,
 *    com tunel lateral na linha do meio (sai de um lado,
 *    entra do outro; fantasma anda devagar no tunel).
 *    Limpar tudo avanca de fase (bonus, fantasmas mais
 *    rapidos, pilula mais curta).
 *  - 4 fantasmas perseguem com personalidades
 *    (perseguidor, emboscador, flanqueador, timido) e
 *    periodos de dispersao para os cantos; a caca usa
 *    busca em largura no labirinto (contando o tunel).
 *    Um comeca fora da casa central; os outros saem um de
 *    cada vez pela porta da casa.
 *  - Pilula de energia inverte a caca por alguns segundos:
 *    fantasmas fogem, mudam de cor e valem
 *    200/400/800/1600 em cadeia; fantasma comido volta
 *    para a casa e sai de novo apos alguns segundos.
 *  - Fruta de bonus aparece sob a casa apos 30 e 60 itens
 *    comidos na fase, por ~9 s: 100/300/500/700 pontos
 *    conforme a fase.
 *  - Tocar num fantasma fora da pilula perde uma vida
 *    (3 vidas, extra a cada 5000; os pontos ja comidos
 *    ficam).
 */

#include <stdint.h>
#include <string.h>
#include <arch/z80.h>

#define IN_UP     1
#define IN_DOWN   2
#define IN_LEFT   4
#define IN_RIGHT  8
#define IN_FIRE   16

#define COL_GREEN   0           /* paredes */
#define COL_YELLOW  1           /* pontos, Pak, HUD */
#define COL_BLUE    2           /* fundo do labirinto */
#define COL_RED     3           /* fantasmas, fruta */

#define COLS 16
#define ROWS 12
#define NGHOSTS 4
#define TUNNEL_Y 6
#ifdef GR_MODE
/* GR: CG2 128x64, 2 KB de VRAM, porta 0x80 = 0x88 */
#define SCREEN_H    64
#define HUD_H       12
#define MAZE_Y      12
#define CELL_H      4
#define VIDEO_VAL   0x88
#define HUD_Y       1
#define BANNER_Y    18
#define BANNER_H    30
#define BANNER_T1   24
#define BANNER_T2   33
#define BANNER_SCALE 1
#define GO_Y        10
#define GO_H        46
#define GO_T        15
#define GO_SCALE    1
#define GO_R1       24
#define GO_R2       31
#define GO_R3       38
#define GO_F        47
#else
/* CG6: 128x192, 6 KB de VRAM, porta 0x80 = 0x98 */
#define SCREEN_H    192
#define HUD_H       20
#define MAZE_Y      22
#define CELL_H      14
#define VIDEO_VAL   0x98
#define HUD_Y       2
#define BANNER_Y    74
#define BANNER_H    44
#define BANNER_T1   84
#define BANNER_T2   100
#define BANNER_SCALE 2
#define GO_Y        58
#define GO_H        76
#define GO_T        68
#define GO_SCALE    2
#define GO_R1       94
#define GO_R2       104
#define GO_R3       114
#define GO_F        124
#endif

static void plot(int x, int y, unsigned char c);
static void rect_fast(int x, int y, int w, int h, unsigned char c);

/* estado exposto (o smoke test le pelo .map); bicho 0 = Pak,
 * 1..4 = fantasmas */
signed char ent_x[5], ent_y[5]; /* casa atual */
signed char ent_nx[5], ent_ny[5]; /* casa de destino */
signed char ent_dir[5], ent_prog[5]; /* direcao, avanco 0..15 */
signed char pak_want_dir;
int score;
int lives;
int level;
int dots_left;
int dots_eaten;                 /* itens comidos na fase */
int pills_eaten;
int ghosts_eaten;
int deaths;
int fruit_active;
int fruit_timer;
int fruit_eaten;
int fright_frames;
int scatter_mode;
signed char ghost_active[NGHOSTS]; /* 1 = cacando fora */
signed char ghost_state[NGHOSTS];  /* 0 casa 1 saindo 2 cacando */
unsigned char ghost_release[NGHOSTS];
int game_state;                 /* 0 titulo 1 jogo 2 morte 3 fim */
int control_joystick_mode;
#define TOTAL_DOTS 86           /* 82 pontos + 4 pilulas */
#define PAK_SX 8
#define PAK_SY 9
#define FRUIT_CX 6
#define FRUIT_CY 8
/* pontos empacotados, 2 bits por casa: 0 nada 1 ponto
 * 2 pilula (economia de RAM para caber nos 16 KB) */
static unsigned char dots[COLS * ROWS / 4];

#define dot_get(i) ((dots[(i) >> 2] >> (((i) & 3) << 1)) & 3)

static void dot_set(int i, int v)
{
    dots[i >> 2] = (unsigned char)
        ((dots[i >> 2] & ~(3 << ((i & 3) << 1))) |
         (v << ((i & 3) << 1)));
}

static int hi_score;
static int frame_no;
static int next_extra;
static unsigned char msg_timer;
static char msg_buf[19];
static int msg_i;
static signed char drawn_px[5];
static int drawn_py[5];
static unsigned char fright_chain;
static unsigned char mode_timer;

/* rect_fast em assembly, reaproveitado do Freeway v2 */
#asm
rect_set_pat:
    and 3
    ld b,a
    rlca
    rlca
    or b
    rlca
    rlca
    or b
    rlca
    rlca
    or b
    ld (rect_pat),a
    ret

; span_small: retangulo pequeno com y/h ja validos; recorta so x.
; Entrada: span_x (dw, com sinal), span_y/w/h (db), rect_pat.
span_small:
    ld hl,(span_x)
    bit 7,h
    jr z,span_xok
    ld a,(span_w)
    ld e,a
    ld d,0
    add hl,de
    bit 7,h
    ret nz
    ld a,h
    or l
    ret z
    ld a,l
    ld (span_w),a
    ld hl,0
    ld (span_x),hl
span_xok:
    ld a,(span_x)
    cp 128
    ret nc
    ld b,a
    ld a,(span_w)
    or a
    ret z
    add a,b
    cp 129
    jr c,span_wok
    ld a,128
    sub b
    ld (span_w),a
span_wok:
    ld a,(span_x)
    ld b,a
    ld a,(span_w)
    add a,b
    dec a
    ld (span_x2),a
    ld a,b
    srl a
    srl a
    ld (span_bx),a
    ld a,(span_x2)
    srl a
    srl a
    ld c,a
    ld a,(span_bx)
    ld b,a
    ld a,c
    sub b
    ld (span_n),a
    ld a,(span_x)
    and 3
    ld e,a
    ld d,0
    ld hl,span_m1tab
    add hl,de
    ld a,(hl)
    ld (rect_m1v),a
    ld a,(span_x2)
    and 3
    ld e,a
    ld d,0
    ld hl,span_m2tab
    add hl,de
    ld a,(hl)
    ld (rect_m2v),a
    ld a,(rect_m1v)
    ld b,a
    cpl
    ld (rect_nm1),a
    ld a,(rect_pat)
    and b
    ld (rect_pat1),a
    ld a,(rect_m2v)
    ld b,a
    cpl
    ld (rect_nm2),a
    ld a,(rect_pat)
    and b
    ld (rect_pat2),a
    ld a,(rect_m1v)
    ld b,a
    ld a,(rect_m2v)
    and b
    ld b,a
    cpl
    ld (rect_nm),a
    ld a,(rect_pat)
    and b
    ld (rect_patm),a
    ld a,(span_y)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,$8000
    add hl,de
    ld a,(span_bx)
    ld e,a
    ld d,0
    add hl,de
    ld a,(span_h)
    ld (span_rows),a
span_row:
    push hl
    ld a,(span_n)
    or a
    jr z,span_single
    ld a,(rect_nm1)
    and (hl)
    ld b,a
    ld a,(rect_pat1)
    or b
    ld (hl),a
    inc hl
    ld a,(span_n)
    dec a
    jr z,span_last
    ld b,a
    ld a,(rect_pat)
span_mid:
    ld (hl),a
    inc hl
    djnz span_mid
span_last:
    ld a,(rect_nm2)
    and (hl)
    ld b,a
    ld a,(rect_pat2)
    or b
    ld (hl),a
    jr span_next
span_single:
    ld a,(rect_nm)
    and (hl)
    ld b,a
    ld a,(rect_patm)
    or b
    ld (hl),a
span_next:
    pop hl
    ld de,32
    add hl,de
    ld a,(span_rows)
    dec a
    ld (span_rows),a
    jr nz,span_row
    ret
rect_pat: db 0
rect_pat1: db 0
rect_pat2: db 0
rect_patm: db 0
rect_m1v: db 0
rect_m2v: db 0
rect_nm1: db 0
rect_nm2: db 0
rect_nm: db 0
span_m1tab: db $FF,$3F,$0F,$03
span_m2tab: db $C0,$F0,$FC,$FF
span_x: dw 0
span_y: db 0
span_w: db 0
span_h: db 0
span_bx: db 0
span_x2: db 0
span_n: db 0
span_rows: db 0

_rect_fast:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)
    call rect_set_pat
    ld a,(ix+6)
    ld (span_h),a
    ld a,(ix+8)
    ld (span_w),a
    ld a,(ix+10)
    ld (span_y),a
    ld l,(ix+12)
    ld h,(ix+13)
    ld (span_x),hl
    pop ix
    jp span_small
#endasm
/* ---------------- fonte 3x5 original ---------------- */
static const char font_ch[] =
    " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ-!";
static const unsigned int font_bits[] = {
    0x0000, 0x7B6F, 0x2C97, 0x73E7, 0x72CF, 0x5BC9, 0x79CF, 0x79EF, 0x7292, 0x7BEF, 0x7BCF, 0x2BED, 0x6BAE, 0x3923, 0x6B6E, 0x79A7, 0x79A4, 0x396B, 0x5BED, 0x7497, 0x126A, 0x5BAD, 0x4927, 0x5FED, 0x5FFD, 0x2B6A, 0x6BA4, 0x2B73, 0x6BAD, 0x388E, 0x7492, 0x5B6F, 0x5B6A, 0x5B7D, 0x5AAD, 0x5A92, 0x72A7, 0x01C0, 0x2482
};

static unsigned char dt_i, dt_r, dt_col, dt_run;
static unsigned int dt_bits, dt_mask;

static void draw_text(int x, int y, const char *str,
                      unsigned char c, int scale)
{
    for (; *str; str++, x += scale << 2) {
        for (dt_i = 0; font_ch[dt_i] && font_ch[dt_i] != *str;
             dt_i++)
            ;
        dt_bits = font_bits[dt_i];
        dt_mask = 0x4000;
        for (dt_r = 0; dt_r < 5; dt_r++) {
            dt_col = 0;
            while (dt_col < 3) {
                if (dt_bits & dt_mask) {
                    dt_run = 1;
                    if (dt_col < 2 && (dt_bits & (dt_mask >> 1)))
                        dt_run = 2;
                    if (dt_run == 2 && dt_col == 0 &&
                        (dt_bits & (dt_mask >> 2)))
                        dt_run = 3;
                    rect_fast(x + dt_col * scale,
                              y + dt_r * scale,
                              dt_run * scale, scale, c);
                    dt_mask >>= dt_run;
                    dt_col += dt_run;
                } else {
                    dt_mask >>= 1;
                    dt_col++;
                }
            }
        }
    }
}

static void draw_text_c(int y, const char *str, unsigned char c,
                        int scale)
{
    dt_i = 0;
    while (str[dt_i])
        dt_i++;
    draw_text((128 - (dt_i * 4 * scale - scale)) >> 1, y, str,
              c, scale);
}

static void draw_num(int x, int y, int value, int digits,
                     unsigned char c)
{
    static char buf[8];
    if (value < 0) value = 0;
    for (dt_i = digits - 1; dt_i != 255; dt_i--) {
        buf[dt_i] = (char)('0' + value % 10);
        value /= 10;
    }
    buf[digits] = 0;
    draw_text(x, y, buf, c, 1);
}

static void plot(int x, int y, unsigned char c)
{
    if (x >= 0 && x < 128 && y >= 0 && y < SCREEN_H)
        rect_fast(x, y, 1, 1, c);
}

/* ---------------- som (AY-3-8910) ----------------
 * Canal A: efeitos. Ruido no canal C: morte. Mixer 0x5C:
 * IOA saida, IOB entrada, tom A ligado, ruido so no C; a
 * varredura da matriz reescreve o mesmo valor, som e entrada
 * nao brigam. */
#define AY_MIXER 0x5C

static int sfx_frames;
static int sfx_kind; /* 1 ponto 2 pilula/fruta 3 fantasma
                        4 morte 6 fanfarra */

#define ay_write(reg, val) \
    do { z80_outp(0x20, (reg)); z80_outp(0x60, (val)); } while (0)

static void ay_tone(int chan, int period, int vol)
{
    ay_write((unsigned char)(chan * 2), (unsigned char)(period & 0xFF));
    ay_write((unsigned char)(chan * 2 + 1),
             (unsigned char)((period >> 8) & 0x0F));
    ay_write((unsigned char)(8 + chan), (unsigned char)vol);
}

static void ay_noise(int period, int vol)
{
    ay_write(6, (unsigned char)(period & 0x1F));
    ay_write(10, (unsigned char)vol);
}

static void sound_off(void)
{
    ay_tone(0, 0, 0);
    ay_tone(1, 0, 0);
    ay_noise(16, 0);
    sfx_frames = 0;
}

static void ay_init(void)
{
    ay_write(7, AY_MIXER);
    sound_off();
}

static void sfx_start(int kind)
{
    if (kind == 1 && sfx_frames > 0 && sfx_kind != 1)
        return;                     /* nao corta efeito maior */
    if (sfx_frames > 0 && sfx_kind == 4 && kind != 4)
        return;
    sfx_kind = kind;
    sfx_frames = (kind == 1) ? 3 : (kind == 2) ? 18 :
                 (kind == 3) ? 16 : (kind == 4) ? 40 : 44;
}

static const unsigned char sfx_notes[6] =
    { 255, 191, 152, 127, 95, 95 };
static int sfx_period;
static unsigned char sfx_vol;

static void sfx_tick(int dt)
{
    if (sfx_frames > 0) {
        sfx_period = 95; sfx_vol = 10;
        sfx_frames -= dt;
        if (sfx_kind == 1) {        /* ponto: bip alternado */
            sfx_period = (dots_eaten & 1) ? 190 : 143;
            sfx_vol = 7;
        } else if (sfx_kind == 2) { /* pilula/fruta: sobe */
            sfx_period = sfx_notes[(18 - sfx_frames) >> 2 > 3 ? 3 :
                                   (18 - sfx_frames) >> 2];
            sfx_vol = 11;
        } else if (sfx_kind == 3) { /* fantasma comido: varredura */
            sfx_period = 480 - (16 - sfx_frames) * 26;
            sfx_vol = 11;
        } else if (sfx_kind == 4) { /* morte: desce */
            sfx_period = 160 + (40 - sfx_frames) * 18;
            sfx_vol = 12;
        } else {                    /* fanfarra */
            sfx_period = sfx_notes[(44 - sfx_frames) >> 3 > 5 ? 5 :
                                   (44 - sfx_frames) >> 3];
            sfx_vol = 11;
        }
        ay_tone(0, sfx_frames <= 0 ? 0 : sfx_period,
                sfx_frames <= 0 ? 0 : sfx_vol);
    }
    if (sfx_kind == 4 && sfx_frames > 0)
        ay_noise(9, 11);
    else
        ay_noise(16, 0);
}

/* ---------------- entrada: matriz direta pelo AY ----------------
 * Y1 (0xFD): A=01 I/joy-sobe=02 Q/joy-desce=04 Y/joy-esq=08
 *            1/joy-dir=10 9/fogo=20
 * Y0 (0xFE): P=04   Y5 (0xDF): M=02   Y7 (0x7F): O=02
 * Y4 (0xEF): espaco=08
 * Teclado: Q sobe, A desce, O esquerda, P direita, M/espaco
 * fogo (comeca). Joystick: direcoes e fogo. */
static unsigned char scan_line(unsigned char latch)
{
    z80_outp(0x20, 7);
    z80_outp(0x60, AY_MIXER);
    z80_outp(0x20, 14);
    z80_outp(0x60, latch);
    z80_outp(0x20, 15);
    return (unsigned char)~z80_inp(0x40);
}


static int input_fire_joy;
static int input_fire_key;
static int ri_input;
static unsigned char ri_y1;
static const unsigned char *ri_kp;

static int read_input(void)
{
    static const unsigned char keys[12] = {
        0x7F, 0x02, IN_LEFT,        /* O */
        0xFE, 0x04, IN_RIGHT,       /* P */
        0xDF, 0x02, IN_FIRE,        /* M */
        0xEF, 0x08, IN_FIRE         /* espaco */
    };
    ri_input = 0;
    ri_y1 = scan_line(0xFD);
    if (ri_y1 & 0x02) ri_input |= IN_UP;     /* joystick sobe ou I */
    if (ri_y1 & 0x04)                /* Q = desce do joystick */
        ri_input |= control_joystick_mode ? IN_DOWN : IN_UP;
    if (ri_y1 & 0x01) ri_input |= IN_DOWN;   /* A */
    if (ri_y1 & 0x08) ri_input |= IN_LEFT;   /* joystick esq ou Y */
    if (ri_y1 & 0x10) ri_input |= IN_RIGHT;  /* joystick dir ou 1 */
    input_fire_joy = (ri_y1 & 0x20) != 0;   /* fogo ou 9 */
    if (input_fire_joy) ri_input |= IN_FIRE;
    input_fire_key = 0;
    for (ri_kp = keys; ri_kp < keys + 12; ri_kp += 3)
        if (scan_line(ri_kp[0]) & ri_kp[1]) {
            ri_input |= ri_kp[2];
            if (ri_kp[2] == IN_FIRE)
                input_fire_key = 1;
        }
    return ri_input;
}

/* IRQ propria de 368 Hz, sem encadear a da ROM */
volatile unsigned int ticks;
static unsigned int next_frame;

extern void tick_isr(void);
#asm
_tick_isr:
    push    hl
    ld      hl, (_ticks)
    inc     hl
    ld      (_ticks), hl
    pop     hl
    ei
    reti
#endasm

static unsigned int fw_guard;
static unsigned int fw_now;
static int fw_dt;

/* espera o proximo quadro (~20 fps) e devolve quantos quadros
 * se passaram (1..3), para compensar a fisica pelo dt */
static int frame_wait(void)
{
    fw_guard = 0;
    fw_now = ticks;
    fw_dt = (int)(fw_now - next_frame);
    fw_dt = fw_dt >= 54 ? 3 : fw_dt >= 36 ? 2 : 1;
    next_frame += 18;
    if ((int)(ticks - next_frame) > 18)
        next_frame = ticks;
    while ((int)(ticks - next_frame) < 0) {
        if (++fw_guard > 20000U) {
            next_frame = ticks;
            break;
        }
    }
    if (fw_dt < 1) fw_dt = 1;
    if (fw_dt > 3) fw_dt = 3;
    return fw_dt;
}


/* ---------------- placar espelhado no modo de jogo ------- */
#define MC_SCOREA  ((volatile unsigned char *)0x0123)
#define MC_SCOREB  ((volatile unsigned char *)0x0124)

static void mirror_score(void)
{
    *MC_SCOREA = (unsigned char)(score / 10 > 255 ? 255 :
                                 score / 10);
    *MC_SCOREB = (unsigned char)(hi_score / 10 > 255 ? 255 :
                                 hi_score / 10);
}

static void set_msg(const char *s)
{
    for (msg_i = 0; msg_i < (int)sizeof(msg_buf) - 1 && s[msg_i];
         msg_i++)
        msg_buf[msg_i] = s[msg_i];
    msg_buf[msg_i] = 0;
    msg_timer = 60;
}

static void add_score(int pts)
{
    score += pts;
    if (score > 30000) score = 30000;
    if (score >= next_extra) {
        next_extra += 5000;
        if (lives < 5) lives++;
        set_msg("VIDA EXTRA!");
        sfx_start(6);
    }
    mirror_score();
}


/* ---------------- labirinto (original) ----------------
 * # parede  . ponto  o pilula de energia  - porta da casa
 * H/G casa dos fantasmas (G = vaga)  F fruta  S saida do
 * Pak. Linha 6 e o tunel: espacos nas pontas ligam um lado
 * ao outro. Todo ponto e alcancavel (conferido no smoke
 * test por busca em largura, com o tunel). */
static const char *maze_map[ROWS] = {
    "################",
    "#......##......#",
    "#.####.##.####.#",
    "#o#..........#o#",
    "#.##.#....#.##.#",
    "#....##--##....#",
    "  ..#HGGGGH#..  ",
    "#....######....#",
    "#.#..#F...#..#.#",
    "#o......S.....o#",
    "#.##...##...##.#",
    "################"
};

static const signed char dir_dx[4] = { 0, 0, -1, 1 };
static const signed char dir_dy[4] = { -1, 1, 0, 0 };
#define DIR_UP 0
#define DIR_DOWN 1
#define DIR_LEFT 2
#define DIR_RIGHT 3

static signed char gm_x, gm_y;
static unsigned char gm_i;

/* parede, porta ou casa dos fantasmas */
#define is_wall(c) ((c) == '#' || (c) == '-' || \
                    (c) == 'H' || (c) == 'G')

static int passable(int x, int y)
{
    if (y == TUNNEL_Y && (x == -1 || x == COLS))
        return 1;                   /* boca do tunel */
    if (x < 0 || x >= COLS || y < 0 || y >= ROWS)
        return 0;
    return !is_wall(maze_map[y][x]);
}

static int wrap_x(int x)
{
    return x < 0 ? COLS - 1 : x >= COLS ? 0 : x;
}


/* formas como tabelas de retangulos (x,y,w,h relativos,
 * -1 termina): menos codigo que dezenas de rect_fast */
static void draw_shape(int px, int py, const signed char *t,
                       unsigned char c)
{
    for (; t[0] >= 0; t += 4)
        rect_fast(px + t[0], py + t[1], t[2], t[3], c);
}

#ifdef GR_MODE
static const signed char sh_pak[] =
    { 2,0,4,1, 1,1,6,2, 2,3,4,1, -1 };
static const signed char sh_mouth_u[] = { 3,0,2,2, -1 };
static const signed char sh_mouth_d[] = { 3,2,2,2, -1 };
static const signed char sh_mouth_l[] = { 1,1,2,2, -1 };
static const signed char sh_mouth_r[] = { 5,1,2,2, -1 };
static const signed char sh_ghost[] =
    { 2,0,4,1, 1,1,6,3, -1 };
static const signed char sh_skirt[] =
    { 3,3,1,1, 5,3,1,1, -1 };
static const signed char sh_fright[] =
    { 2,1,1,1, 5,1,1,1, 3,2,1,1, -1 };
static const signed char sh_pill[] =
    { 1,1,6,2, 3,0,1,1, 4,3,1,1, -1 };
static const signed char sh_fruit[] = { 2,1,4,2, -1 };
#else
static const signed char sh_pak[] =
    { 2,1,4,2, 1,3,6,8, 2,11,4,2, -1 };
static const signed char sh_mouth_u[] =
    { 3,1,2,3, 2,1,1,1, 5,1,1,1, -1 };
static const signed char sh_mouth_d[] =
    { 3,10,2,3, 2,12,1,1, 5,12,1,1, -1 };
static const signed char sh_mouth_l[] =
    { 0,5,3,1, 0,6,4,2, 0,8,3,1, -1 };
static const signed char sh_mouth_r[] =
    { 5,5,3,1, 4,6,4,2, 5,8,3,1, -1 };
static const signed char sh_ghost[] =
    { 2,1,4,2, 1,3,6,10, -1 };
static const signed char sh_skirt[] =
    { 2,12,1,1, 5,12,1,1, -1 };
static const signed char sh_fright[] =
    { 2,5,1,2, 5,5,1,2, 2,9,2,1, 4,8,2,1, -1 };
static const signed char sh_eyes[] =
    { 2,5,2,3, 5,5,2,3, -1 };
static const signed char sh_crest0[] = { 3,0,2,1, -1 };
static const signed char sh_crest1[] =
    { 1,0,1,2, 6,0,1,2, -1 };
static const signed char sh_crest2[] = { 5,0,3,2, -1 };
static const signed char sh_crest3[] = { 3,0,2,1, -1 };
static const signed char sh_pill[] =
    { 2,3,4,2, 1,5,6,4, 2,9,4,2, -1 };
static const signed char sh_fruit[] =
    { 2,7,4,2, 1,9,6,3, 2,12,4,1, -1 };
static const signed char sh_stem[] =
    { 4,6,1,1, 5,5,1,1, 6,4,1,1, 5,2,3,2, -1 };
#endif
static const signed char *sh_mouth[4] = {
    sh_mouth_u, sh_mouth_d, sh_mouth_l, sh_mouth_r
};
#ifndef GR_MODE
static const signed char *sh_crest[4] = {
    sh_crest0, sh_crest1, sh_crest2, sh_crest3
};
#endif

/* ---------------- desenho das casas ---------------- */
static unsigned char dc_px, dc_py;

static void draw_cell(int cx, int cy)
{
    char c = maze_map[cy][cx];
    dc_px = cx << 3;
#ifdef GR_MODE
    dc_py = MAZE_Y + (cy << 2);
#else
    dc_py = MAZE_Y + (cy << 3) + (cy << 2) + (cy << 1);
#endif
    gm_i = cy * COLS + cx;
    if (c == '#') {                 /* parede com fenda */
        rect_fast(dc_px, dc_py, 8, CELL_H, COL_GREEN);
#ifdef GR_MODE
        rect_fast(dc_px + 1, dc_py + 1, 6, 2, COL_BLUE);
#else
        rect_fast(dc_px + 1, dc_py + 6, 6, 2, COL_BLUE);
        plot(dc_px + ((cx + cy) & 1 ? 2 : 5), dc_py + 11,
             COL_BLUE);
#endif
        return;
    }
    rect_fast(dc_px, dc_py, 8, CELL_H, COL_BLUE);
    if (c == '-') {                 /* porta da casa */
#ifdef GR_MODE
        rect_fast(dc_px, dc_py + 1, 8, 1, COL_RED);
#else
        rect_fast(dc_px, dc_py + 6, 8, 2, COL_RED);
        plot(dc_px + 3, dc_py + 5, COL_YELLOW);
        plot(dc_px + 4, dc_py + 8, COL_YELLOW);
#endif
        return;
    }
    if (c == 'H' || c == 'G')       /* interior da casa */
        return;
    if (cx == FRUIT_CX && cy == FRUIT_CY && fruit_active) {
        /* fruta: cereja vermelha com cabinho verde */
        draw_shape(dc_px, dc_py, sh_fruit, COL_RED);
#ifdef GR_MODE
        plot(dc_px + 5, dc_py, COL_GREEN);
        plot(dc_px + 3, dc_py + 1, COL_YELLOW);
#else
        draw_shape(dc_px, dc_py, sh_stem, COL_GREEN);
        plot(dc_px + 2, dc_py + 9, COL_YELLOW);
#endif
        return;
    }
    if (dot_get(gm_i) == 1) {
#ifdef GR_MODE
        rect_fast(dc_px + 3, dc_py + 1, 2, 2, COL_YELLOW);
#else
        rect_fast(dc_px + 3, dc_py + 6, 2, 2, COL_YELLOW);
#endif
    } else if (dot_get(gm_i) == 2) {   /* pilula: pisca */
        if (!((frame_no >> 3) & 1))
            draw_shape(dc_px, dc_py, sh_pill, COL_YELLOW);
    }
}

static void draw_maze(void)
{
    rect_fast(0, MAZE_Y, 128, ROWS * CELL_H, COL_BLUE);
    for (gm_y = 0; gm_y < ROWS; gm_y++)
        for (gm_x = 0; gm_x < COLS; gm_x++) {
            gm_i = gm_y * COLS + gm_x;
            if (maze_map[gm_y][gm_x] == '#' ||
                maze_map[gm_y][gm_x] == '-' ||
                dot_get(gm_i) == 2 ||
                (gm_x == FRUIT_CX && gm_y == FRUIT_CY &&
                 fruit_active))
                draw_cell(gm_x, gm_y);
            else if (dot_get(gm_i) == 1)
#ifdef GR_MODE
                rect_fast((gm_x << 3) + 3,
                          MAZE_Y + (gm_y << 2) + 1,
                          2, 2, COL_YELLOW);
#else
                rect_fast((gm_x << 3) + 3,
                          MAZE_Y + gm_y * CELL_H + 6,
                          2, 2, COL_YELLOW);
#endif
        }
}

/* ---------------- desenhos dos bichos (originais) ------- */
static void draw_pak(int px, int py, int dir)
{
    draw_shape(px, py, sh_pak, COL_YELLOW);
    if ((frame_no >> 2) & 1)        /* boca abre e fecha */
        draw_shape(px, py, sh_mouth[dir], COL_BLUE);
}

static void draw_ghost(int px, int py, int dir, int fright,
                       int idx)
{
    unsigned char body = fright ?
        ((fright_frames < 40 && (frame_no & 4)) ?
         COL_YELLOW : COL_GREEN) : COL_RED;
    int ex = dir == DIR_LEFT ? -1 : dir == DIR_RIGHT ? 1 : 0;
    draw_shape(px, py, sh_ghost, body);
    draw_shape(px, py, sh_skirt, COL_BLUE);
    if (fright)
        draw_shape(px, py, sh_fright, COL_YELLOW);
#ifdef GR_MODE
    else {
        plot(px + 2 + ex, py + 1, COL_YELLOW);  /* olhos */
        plot(px + 5 + ex, py + 1, COL_YELLOW);
    }
    /* enfeite de cada fantasma */
    plot(px + (idx == 0 ? 3 : idx == 1 ? 1 :
               idx == 2 ? 5 : 4), py, COL_YELLOW);
    if (idx == 1 || idx == 2)
        plot(px + 6, py, COL_YELLOW);
#else
    else {
        draw_shape(px + ex, py, sh_eyes, COL_YELLOW);
        plot(px + (ex < 0 ? 2 : 3), py + 6, COL_BLUE);
        plot(px + (ex < 0 ? 5 : 6), py + 6, COL_BLUE);
    }
    /* enfeite: antena, chifres, laco, crista */
    draw_shape(px, py, sh_crest[idx], COL_YELLOW);
    if (idx == 2)
        plot(px + 6, py + 1, COL_RED);
#endif
}

static int ent_px(int e)
{
    return (ent_x[e] << 3) + dir_dx[ent_dir[e]] * (ent_prog[e] >> 1);
}

static int ent_py(int e)
{
#ifdef GR_MODE
    return MAZE_Y + (ent_y[e] << 2) +
           dir_dy[ent_dir[e]] * (ent_prog[e] >> 2);
#else
    return MAZE_Y + (ent_y[e] << 3) + (ent_y[e] << 2) +
           (ent_y[e] << 1) +
           dir_dy[ent_dir[e]] *
           ((ent_prog[e] << 3) + (ent_prog[e] << 2) +
            (ent_prog[e] << 1)) / 16;
#endif
}

/* apaga um bicho repintando as casas sob o desenho dele */
static signed char er_cx0, er_cx1, er_cy0, er_cy1;
static int er_x, er_y;

static void erase_ent(int e)
{
    er_cx0 = drawn_px[e] >> 3;
    er_cx1 = (drawn_px[e] + 7) >> 3;
#ifdef GR_MODE
    er_cy0 = (drawn_py[e] - MAZE_Y) >> 2;
    er_cy1 = (drawn_py[e] + CELL_H - 1 - MAZE_Y) >> 2;
#else
    er_cy0 = 0;
    er_x = drawn_py[e] - MAZE_Y;
    while (er_x >= CELL_H) {
        er_x -= CELL_H;
        er_cy0++;
    }
    er_cy1 = er_cy0 + (er_x > 0 ? 1 : 0);
#endif
    if (er_cx0 < 0) er_cx0 = 0;
    if (er_cx1 >= COLS) er_cx1 = COLS - 1;
    if (er_cy0 < 0) er_cy0 = 0;
    if (er_cy1 >= ROWS) er_cy1 = ROWS - 1;
    for (er_y = er_cy0; er_y <= er_cy1; er_y++)
        for (er_x = er_cx0; er_x <= er_cx1; er_x++)
            draw_cell(er_x, er_y);
}

static void draw_ents(void)
{
    for (gm_i = 1; gm_i <= NGHOSTS; gm_i++) {
        drawn_px[gm_i] = ent_px(gm_i);
        drawn_py[gm_i] = ent_py(gm_i);
        draw_ghost(drawn_px[gm_i], drawn_py[gm_i],
                   ent_dir[gm_i], fright_frames > 0 &&
                   ghost_state[gm_i - 1] == 2, gm_i - 1);
    }
    drawn_px[0] = ent_px(0);
    drawn_py[0] = ent_py(0);
    draw_pak(drawn_px[0], drawn_py[0], ent_dir[0]);
}

static signed char er_e;

static void erase_ents(void)
{
    /* variavel propria: draw_cell usa gm_i por dentro */
    for (er_e = 0; er_e <= NGHOSTS; er_e++)
        erase_ent(er_e);
}

/* pilulas piscam e a fruta pulsa: repinta de tempos em
 * tempos (antes de desenhar os bichos) */
static unsigned char bl_i;

static void blink_cells(void)
{
    if (frame_no & 7)
        return;
    for (bl_i = 0; bl_i < COLS * ROWS; bl_i++)
        if (dot_get(bl_i) == 2)
            draw_cell(bl_i & 15, bl_i >> 4);
    if (fruit_active)
        draw_cell(FRUIT_CX, FRUIT_CY);
}

/* ---------------- HUD ---------------- */
static unsigned char hud_i;
static int hud_last_score;
static signed char hud_last_level, hud_last_lives, hud_last_msg;
static unsigned char hud_last_bar;

static void draw_hud_frame(void)
{
    rect_fast(0, 0, 128, HUD_H, COL_BLUE);
    rect_fast(0, HUD_H - 1, 128, 1, COL_GREEN);
#ifdef GR_MODE
    draw_text(2, 1, "PONTOS", COL_YELLOW, 1);
    draw_text(58, 1, "FASE", COL_YELLOW, 1);
    rect_fast(0, 60, 128, 4, COL_BLUE);
#else
    draw_text(2, 2, "PONTOS", COL_YELLOW, 1);
    draw_text(58, 2, "FASE", COL_YELLOW, 1);
    draw_text(2, 11, "RECORDE", COL_GREEN, 1);
    draw_num(32, 11, hi_score, 5, COL_GREEN);
    rect_fast(0, 190, 128, 2, COL_BLUE);
#endif
    hud_last_score = hud_last_level = hud_last_lives = -1;
    hud_last_msg = -1;
    hud_last_bar = 255;
}

static void draw_hud(void)
{
    if (score != hud_last_score) {
        hud_last_score = score;
        rect_fast(26, HUD_Y, 22, 5, COL_BLUE);
        draw_num(26, HUD_Y, score, 5, COL_YELLOW);
    }
    if (level != hud_last_level) {
        hud_last_level = level;
        rect_fast(76, HUD_Y, 10, 5, COL_BLUE);
        draw_num(76, HUD_Y, level, 2, COL_RED);
    }
    if (lives != hud_last_lives) {
        hud_last_lives = lives;
        rect_fast(94, HUD_Y, 32, 5, COL_BLUE);
        for (hud_i = 0; hud_i < lives && hud_i < 5; hud_i++) {
            rect_fast(94 + hud_i * 7, HUD_Y + 1, 5, 3,
                      COL_YELLOW);
            rect_fast(97 + hud_i * 7, HUD_Y + 2, 2, 1,
                      COL_BLUE);    /* boca do icone */
        }
    }
    /* barra embaixo: progresso da fase */
    hud_i = hud_last_bar;
    if ((frame_no & 7) == 0)
        hud_i = (TOTAL_DOTS - dots_left) * 128 / TOTAL_DOTS;
    if (hud_i != hud_last_bar) {
        hud_last_bar = hud_i;
#ifdef GR_MODE
        rect_fast(0, 62, 128, 2, COL_BLUE);
        rect_fast(0, 62, hud_i, 2, COL_YELLOW);
#else
        rect_fast(0, 190, 128, 2, COL_BLUE);
        rect_fast(0, 190, hud_i, 2, COL_YELLOW);
#endif
    }
#ifndef GR_MODE
    hud_i = msg_timer > 0 ? 1 : 0;
    if (hud_i != hud_last_msg) {
        hud_last_msg = hud_i;
        rect_fast(2, 11, 124, 5, COL_BLUE);
        if (hud_i)
            draw_text(2, 11, msg_buf, COL_YELLOW, 1);
        else {
            draw_text(2, 11, "RECORDE", COL_GREEN, 1);
            draw_num(32, 11, hi_score, 5, COL_GREEN);
        }
    }
#endif
}

/* ---------------- busca em largura (caca) --------------- */
static unsigned char bfs_dist[COLS * ROWS];
static unsigned char bfs_q[96];  /* so transitaveis (92) */
static unsigned char bfs_head, bfs_tail, bfs_cur, bfs_x, bfs_d;

static void bfs_push(int idx)
{
    char c = maze_map[idx >> 4][idx & 15];
    if (!is_wall(c) && bfs_dist[idx] == 255) {
        bfs_dist[idx] = (unsigned char)bfs_d;
        bfs_q[bfs_tail++] = (unsigned char)idx;
    }
}

static void bfs_from(int tx, int ty)
{
    for (bfs_cur = 0; bfs_cur < COLS * ROWS; bfs_cur++)
        bfs_dist[bfs_cur] = 255;
    if (tx < 0 || tx >= COLS || ty < 0 || ty >= ROWS ||
        is_wall(maze_map[ty][tx])) { /* alvo em parede */
        tx = ent_x[0];
        ty = ent_y[0];
    }
    bfs_head = bfs_tail = 0;
    bfs_q[bfs_tail++] = (unsigned char)(ty * COLS + tx);
    bfs_dist[ty * COLS + tx] = 0;
    while (bfs_head < bfs_tail) {
        bfs_cur = bfs_q[bfs_head++];
        bfs_x = bfs_cur & 15;
        bfs_d = bfs_dist[bfs_cur] + 1;
        if (bfs_cur >= COLS)
            bfs_push(bfs_cur - COLS);
        if (bfs_cur < COLS * (ROWS - 1))
            bfs_push(bfs_cur + COLS);
        if (bfs_x > 0)
            bfs_push(bfs_cur - 1);
        else if ((bfs_cur >> 4) == TUNNEL_Y)
            bfs_push(bfs_cur + COLS - 1);   /* tunel */
        if (bfs_x < COLS - 1)
            bfs_push(bfs_cur + 1);
        else if ((bfs_cur >> 4) == TUNNEL_Y)
            bfs_push(bfs_cur - COLS + 1);   /* tunel */
    }
}

/* ---------------- logica ---------------- */
static unsigned char pl_input, pl_dt, pl_step;
static signed char pl_i;
static int pl_j;
static int pl_dead, pl_level_done;
static signed char ch_x, ch_y, ch_best, ch_d, ch_nx, ch_ny;
static signed char ch_rev;
static int ch_bestd, ch_tx, ch_ty;

static int fruit_value(void)
{
    return level <= 1 ? 100 : level == 2 ? 300 :
           level == 3 ? 500 : 700;
}

static void eat_at_pak(void)
{
    gm_i = ent_y[0] * COLS + wrap_x(ent_x[0]);
    if (dot_get(gm_i) == 1) {
        dot_set(gm_i, 0);
        dots_left--;
        dots_eaten++;
        add_score(10);
        sfx_start(1);
    } else if (dot_get(gm_i) == 2) {
        dot_set(gm_i, 0);
        dots_left--;
        dots_eaten++;
        pills_eaten++;
        add_score(50);
        fright_frames = 140 - level * 12;
        if (fright_frames < 60) fright_frames = 60;
        fright_chain = 0;
        set_msg("PILULA!");
        sfx_start(2);
        /* fantasmas invertem a direcao ao comecar a fuga */
        for (pl_i = 1; pl_i <= NGHOSTS; pl_i++)
            if (ghost_state[pl_i - 1] == 2 &&
                ent_prog[pl_i] > 0) {
                pl_j = ent_x[pl_i];
                ent_x[pl_i] = ent_nx[pl_i];
                ent_nx[pl_i] = pl_j;
                pl_j = ent_y[pl_i];
                ent_y[pl_i] = ent_ny[pl_i];
                ent_ny[pl_i] = pl_j;
                ent_prog[pl_i] = 16 - ent_prog[pl_i];
                ent_dir[pl_i] ^= 1; /* inverte a direcao */
            }
    }
    /* fruta de bonus apos 30 e 60 itens da fase */
    if ((dots_eaten == 30 || dots_eaten == 60) &&
        dots_left > 0) {
        fruit_active = 1;
        fruit_timer = 180;          /* ~9 s */
        draw_cell(FRUIT_CX, FRUIT_CY);
        set_msg("FRUTA BONUS!");
        sfx_start(2);
    }
    if (fruit_active && ent_x[0] == FRUIT_CX &&
        ent_y[0] == FRUIT_CY) {
        fruit_active = 0;
        fruit_timer = 0;
        fruit_eaten++;
        add_score(fruit_value());
        set_msg(level <= 1 ? "FRUTA! +100" :
                level == 2 ? "FRUTA! +300" :
                level == 3 ? "FRUTA! +500" : "FRUTA! +700");
        sfx_start(2);
    }
}

/* escolhe a proxima casa do fantasma c (0..3) cacando */
static void ghost_choose(int c)
{
    int e = c + 1;
    ch_x = ent_x[e];
    ch_y = ent_y[e];
    if (fright_frames > 0) {
        bfs_from(ent_x[0], ent_y[0]);   /* foge: maior distancia */
    } else if (scatter_mode) {
        bfs_from(c == 1 || c == 2 ? 14 : 1, c >= 2 ? 10 : 1);
    } else if (c == 0) {                /* perseguidor */
        bfs_from(ent_x[0], ent_y[0]);
    } else if (c == 1) {                /* emboscador */
        ch_tx = ent_x[0] + dir_dx[ent_dir[0]] * 3;
        ch_ty = ent_y[0] + dir_dy[ent_dir[0]] * 3;
        bfs_from(ch_tx, ch_ty);
    } else if (c == 2) {                /* flanqueador */
        ch_tx = ent_x[0] + dir_dx[ent_dir[0]] * 2;
        ch_ty = ent_y[0] + dir_dy[ent_dir[0]] * 2;
        bfs_from(ch_tx * 2 - ent_x[1], ch_ty * 2 - ent_y[1]);
    } else {                            /* timido */
        ch_tx = ent_x[0] - ch_x;
        ch_ty = ent_y[0] - ch_y;
        if (ch_tx * ch_tx + ch_ty * ch_ty > 25)
            bfs_from(ent_x[0], ent_y[0]);
        else
            bfs_from(1, 10);
    }
    ch_rev = ent_dir[e] ^ 1;    /* direcao oposta */
    ch_best = -1;
    ch_bestd = fright_frames > 0 ? -1 : 999;
    for (ch_d = 0; ch_d < 4; ch_d++) {
        if (ch_d == ch_rev)
            continue;
        ch_nx = ch_x + dir_dx[ch_d];
        ch_ny = ch_y + dir_dy[ch_d];
        if (!passable(ch_nx, ch_ny))
            continue;
        pl_j = bfs_dist[ch_ny * COLS + wrap_x(ch_nx)];
        if (pl_j == 255)
            pl_j = 200;
        if (fright_frames > 0 ? (pl_j > ch_bestd) :
                                (pl_j < ch_bestd)) {
            ch_bestd = pl_j;
            ch_best = ch_d;
        }
    }
    if (ch_best < 0) {              /* beco sem saida: volta */
        ch_best = ch_rev;
        if (!passable(ch_x + dir_dx[ch_best],
                      ch_y + dir_dy[ch_best]))
            return;                 /* preso: fica parado */
    }
    ent_dir[e] = ch_best;
    ent_nx[e] = ch_x + dir_dx[ch_best];
    ent_ny[e] = ch_y + dir_dy[ch_best];
}

/* fantasma saindo da casa: vai a coluna da porta e sobe */
static void ghost_exit_choose(int c)
{
    int e = c + 1;
    int door_x = ent_x[e] <= 7 ? 7 : 8;
    if (ent_y[e] == TUNNEL_Y && ent_x[e] != door_x)
        ent_dir[e] = ent_x[e] < door_x ? DIR_RIGHT : DIR_LEFT;
    else
        ent_dir[e] = DIR_UP;
    ent_nx[e] = ent_x[e] + dir_dx[ent_dir[e]];
    ent_ny[e] = ent_y[e] + dir_dy[ent_dir[e]];
}

/* avanca um bicho um passo de logica (1/20 s) */
static void ent_step(int e, int speed)
{
    if (ent_prog[e] == 0) {
        ent_nx[e] = ent_x[e];
        ent_ny[e] = ent_y[e];
        if (e == 0) {
            if (passable(ent_x[0] + dir_dx[pak_want_dir],
                         ent_y[0] + dir_dy[pak_want_dir]))
                ent_dir[0] = pak_want_dir;
            if (!passable(ent_x[0] + dir_dx[ent_dir[0]],
                          ent_y[0] + dir_dy[ent_dir[0]]))
                return;             /* parede: parado */
            ent_nx[0] = ent_x[0] + dir_dx[ent_dir[0]];
            ent_ny[0] = ent_y[0] + dir_dy[ent_dir[0]];
        } else if (ghost_state[e - 1] == 0) {
            return;                 /* esperando na casa */
        } else if (ghost_state[e - 1] == 1) {
            ghost_exit_choose(e - 1);
        } else {
            ghost_choose(e - 1);
            if (ent_nx[e] == ent_x[e] && ent_ny[e] == ent_y[e])
                return;
        }
    }
    ent_prog[e] += speed;
    if (ent_prog[e] >= 16) {
        ent_prog[e] -= 16;
        ent_x[e] = wrap_x(ent_nx[e]);   /* tunel */
        ent_y[e] = ent_ny[e];
        if (e == 0)
            eat_at_pak();
        else if (ghost_state[e - 1] == 1 && ent_y[e] == 4) {
            ghost_state[e - 1] = 2;     /* saiu da casa */
            ghost_active[e - 1] = 1;
        }
        /* o resto do avanco continua no proximo passo, ja
         * com a nova direcao escolhida na chegada */
        if (ent_prog[e] > 0) {
            int keep = ent_prog[e];
            ent_prog[e] = 0;
            ent_step(e, keep);
        }
    }
}

static int sub_x(int e)
{
    return ent_x[e] * 16 + dir_dx[ent_dir[e]] * ent_prog[e];
}

static int sub_y(int e)
{
    return ent_y[e] * 16 + dir_dy[ent_dir[e]] * ent_prog[e];
}

static void check_collisions(void)
{
    for (pl_i = 0; pl_i < NGHOSTS; pl_i++) {
        if (!ghost_active[pl_i])
            continue;
        pl_j = sub_x(0) - sub_x(pl_i + 1);
        if (pl_j < 0) pl_j = -pl_j;
        if (pl_j > 9)
            continue;
        pl_j = sub_y(0) - sub_y(pl_i + 1);
        if (pl_j < 0) pl_j = -pl_j;
        if (pl_j > 9)
            continue;
        if (fright_frames > 0) {
            ghosts_eaten++;
            add_score(200 << fright_chain);
            if (fright_chain < 3) fright_chain++;
            set_msg("FANTASMA!");
            sfx_start(3);
            ghost_active[pl_i] = 0;
            ghost_state[pl_i] = 0;      /* volta para a casa */
            ghost_release[pl_i] = 70;
            ent_x[pl_i + 1] = ent_nx[pl_i + 1] = 6 + pl_i;
            ent_y[pl_i + 1] = ent_ny[pl_i + 1] = TUNNEL_Y;
            ent_prog[pl_i + 1] = 0;
            ent_dir[pl_i + 1] = DIR_UP;
        } else {
            pl_dead = 1;
        }
    }
}

/* um passo de logica; poe pl_dead / pl_level_done */
static void update_logic(void)
{
    if (msg_timer > 0) msg_timer--;
    if (fright_frames > 0)
        fright_frames--;
    if (fruit_active && --fruit_timer <= 0) {
        fruit_active = 0;
        draw_cell(FRUIT_CX, FRUIT_CY);
    }
    if (--mode_timer <= 0) {
        scatter_mode = !scatter_mode;
        mode_timer = scatter_mode ? 80 : 240;
    }
    for (pl_i = 0; pl_i < NGHOSTS; pl_i++)
        if (ghost_state[pl_i] == 0 && ghost_release[pl_i] > 0) {
            ghost_release[pl_i]--;
            if (ghost_release[pl_i] == 0)
                ghost_state[pl_i] = 1;  /* comeca a sair */
        }
    /* Pak: virar para tras no meio da casa */
    if (ent_prog[0] > 0 &&
        (pak_want_dir ^ ent_dir[0]) == 1) {
        pl_j = ent_x[0];
        ent_x[0] = ent_nx[0];
        ent_nx[0] = pl_j;
        pl_j = ent_y[0];
        ent_y[0] = ent_ny[0];
        ent_ny[0] = pl_j;
        ent_prog[0] = 16 - ent_prog[0];
        ent_dir[0] = pak_want_dir;
    }
    ent_step(0, 4);
    for (pl_i = 1; pl_i <= NGHOSTS; pl_i++) {
        pl_j = 3 + (level > 2 ? 1 : 0) + (level > 5 ? 1 : 0);
        if (fright_frames > 0 && ghost_state[pl_i - 1] == 2)
            pl_j = 2;
        if (ent_y[pl_i] == TUNNEL_Y &&
            (ent_x[pl_i] < 2 || ent_x[pl_i] > 13) && pl_j > 2)
            pl_j = 2;               /* devagar no tunel */
        ent_step(pl_i, pl_j);
    }
    check_collisions();
    if (dots_left <= 0)
        pl_level_done = 1;
}

static void reset_positions(void)
{
    ent_x[0] = ent_nx[0] = PAK_SX;
    ent_y[0] = ent_ny[0] = PAK_SY;
    ent_dir[0] = DIR_RIGHT;
    pak_want_dir = DIR_RIGHT;
    ent_prog[0] = 0;
    for (pl_i = 0; pl_i < NGHOSTS; pl_i++) {
        ent_prog[pl_i + 1] = 0;
        if (pl_i == 0) {            /* um ja comeca fora */
            ent_x[1] = ent_nx[1] = 7;
            ent_y[1] = ent_ny[1] = 4;
            ent_dir[1] = DIR_LEFT;
            ghost_state[0] = 2;
            ghost_active[0] = 1;
            ghost_release[0] = 0;
        } else {
            ent_x[pl_i + 1] = ent_nx[pl_i + 1] = 6 + pl_i;
            ent_y[pl_i + 1] = ent_ny[pl_i + 1] = TUNNEL_Y;
            ent_dir[pl_i + 1] = DIR_UP;
            ghost_state[pl_i] = 0;
            ghost_active[pl_i] = 0;
            ghost_release[pl_i] = pl_i * 80 - 40;
        }
    }
    fright_frames = 0;
    fright_chain = 0;
    scatter_mode = 0;
    mode_timer = 240;
    fruit_active = 0;
    fruit_timer = 0;
    draw_maze();
    draw_ents();
}

static void setup_level(int with_hud)
{
    dots_left = 0;
    dots_eaten = 0;
    for (gm_y = 0; gm_y < ROWS; gm_y++)
        for (gm_x = 0; gm_x < COLS; gm_x++) {
            char c = maze_map[gm_y][gm_x];
            gm_i = gm_y * COLS + gm_x;
            dot_set(gm_i, (c == '.') ? 1 : (c == 'o') ? 2 : 0);
            if (dot_get(gm_i))
                dots_left++;
        }
    if (with_hud)
        draw_hud_frame();
    reset_positions();
    if (with_hud)
        draw_hud();
}

static void draw_box(int y, int h)
{
    rect_fast(14, y, 100, h, COL_GREEN);
    rect_fast(16, y + 2, 96, h - 4, COL_BLUE);
}

static void banner(const char *line1, const char *line2)
{
    draw_box(BANNER_Y, BANNER_H);
    draw_text_c(BANNER_T1, line1, COL_YELLOW, BANNER_SCALE);
    draw_text_c(BANNER_T2, line2, COL_GREEN, 1);
}

static void pause_frames(int n)
{
    for (pl_i = 0; pl_i < n; pl_i++) {
        pl_dt = frame_wait();
        frame_no++;
        sfx_tick(pl_dt);
        (void)read_input();
    }
}

static void show_banner(const char *l1, const char *l2, int n)
{
    banner(l1, l2);
    pause_frames(n);
    draw_maze();
    draw_ents();
}

/* partida inteira; devolve quando acabam as vidas */
static void play_game(void)
{
    score = 0;
    lives = 3;
    level = 1;
    pills_eaten = 0;
    ghosts_eaten = 0;
    fruit_eaten = 0;
    deaths = 0;
    next_extra = 5000;
    msg_timer = 0;
    mirror_score();
    game_state = 1;
    setup_level(1);
    set_msg("COMA OS PONTOS");
    show_banner("PREPARE-SE", "COMA OS PONTOS", 36);

    while (lives > 0) {
        pl_dt = frame_wait();
        frame_no++;
        pl_input = read_input();
        if (pl_input & IN_UP) pak_want_dir = DIR_UP;
        if (pl_input & IN_DOWN) pak_want_dir = DIR_DOWN;
        if (pl_input & IN_LEFT) pak_want_dir = DIR_LEFT;
        if (pl_input & IN_RIGHT) pak_want_dir = DIR_RIGHT;

        erase_ents();
        pl_dead = 0;
        pl_level_done = 0;
        for (pl_step = 0; pl_step < pl_dt &&
             !pl_dead && !pl_level_done; pl_step++)
            update_logic();
        blink_cells();
        draw_ents();
        draw_hud();
        sfx_tick(pl_dt);

        if (pl_dead) {
            game_state = 2;
            deaths++;
            lives--;
            /* explosaozinha no Pak */
            erase_ent(0);
            rect_fast(drawn_px[0], drawn_py[0], 8, CELL_H,
                      COL_RED);
            rect_fast(drawn_px[0] + 2, drawn_py[0] + 1, 4,
                      CELL_H - 2, COL_YELLOW);
            sfx_start(4);
            draw_hud();
            pause_frames(50);
            sound_off();
            if (lives > 0) {
                game_state = 1;
                draw_hud_frame();
                reset_positions();
                draw_hud();
                show_banner("PREPARE-SE", "FUJA DELES", 30);
            }
            continue;
        }
        if (pl_level_done) {
            add_score(250 + level * 50);
            sfx_start(6);
            banner("FASE COMPLETA!", "BONUS");
            pause_frames(60);
            level++;
            setup_level(1);
            show_banner("PREPARE-SE", "MAIS RAPIDOS", 30);
        }
    }
    game_state = 3;
}

/* ---------------- telas ---------------- */
static unsigned char scr_input, scr_prev, scr_i;

static void title_screen(void)
{
    scr_prev = 0xFF;
    game_state = 0;
    level = 1;
    score = 0;
    lives = 3;
    setup_level(0);
#ifdef GR_MODE
    rect_fast(0, 0, 128, 24, COL_BLUE);
    draw_text_c(1, "PAK MAN", COL_YELLOW, 2);
    draw_text_c(13, "PONTOS E FANTASMAS", COL_GREEN, 1);
    rect_fast(0, 23, 128, 1, COL_GREEN);
    rect_fast(0, 56, 128, 8, COL_BLUE);
    draw_text_c(57, "M TECLADO FOGO JOYSTICK", COL_YELLOW, 1);
#else
    rect_fast(0, 0, 128, 52, COL_BLUE);
    draw_text_c(4, "PAK MAN", COL_YELLOW, 3);
    draw_text_c(24, "PONTOS E FANTASMAS", COL_GREEN, 1);
    rect_fast(0, 42, 128, 1, COL_GREEN);
    draw_text_c(45, "Q A O P ANDA", COL_YELLOW, 1);
    rect_fast(0, 176, 128, 16, COL_BLUE);
    draw_text_c(181, "M TECLADO FOGO JOYSTICK", COL_YELLOW, 1);
#endif
    scr_i = 0;
    for (;;) {
        scr_input = read_input();
        if ((scr_input & IN_FIRE) && !(scr_prev & IN_FIRE)) {
            control_joystick_mode = input_fire_joy && !input_fire_key;
            sound_off();
            return;
        }
        scr_prev = scr_input;
        if (++scr_i >= 8) {         /* pilulas piscam, boca mexe */
            scr_i = 0;
            blink_cells();
            draw_ents();
        }
        frame_wait();
        frame_no++;
    }
}

static void game_over_screen(void)
{
    scr_prev = 0xFF;
    draw_box(GO_Y, GO_H);
    draw_text_c(GO_T, "FIM DE JOGO", COL_YELLOW, GO_SCALE);
    draw_text(30, GO_R1, "PONTOS", COL_GREEN, 1);
    draw_num(58, GO_R1, score, 5, COL_YELLOW);
    draw_text(30, GO_R2, "RECORDE", COL_GREEN, 1);
    draw_num(58, GO_R2, hi_score, 5, COL_YELLOW);
    draw_text(30, GO_R3, "FASE", COL_GREEN, 1);
    draw_num(58, GO_R3, level, 2, COL_YELLOW);
    draw_text_c(GO_F, "FOGO VOLTA", COL_GREEN, 1);
    for (;;) {
        scr_input = read_input();
        if ((scr_input & IN_FIRE) && !(scr_prev & IN_FIRE))
            return;
        scr_prev = scr_input;
        frame_wait();
        frame_no++;
    }
}

/* ---------------- modo de jogo e partida ---------------- */
#define MC_PLAY    ((volatile unsigned char *)0x0104)
#define MC_PLAYMX  ((volatile unsigned char *)0x0105)
#define MC_HEAD    ((volatile unsigned char *)0x0106)
#define MC_RCRDPT  ((volatile unsigned int *)0x0109)
#define MC_RECORD  ((volatile unsigned char *)0x010B)
#define MC_KEY0    ((volatile unsigned char *)0x011B)
#define MC_JOB     ((volatile unsigned char *)0x0120)
#define MC_SHAPE0  ((volatile unsigned char *)0x0125)
#define MC_JOBM    ((volatile unsigned char *)0x0130)
#define MC_DSNAM   ((volatile unsigned int *)0x0163)
#define MC_DENAM   ((volatile unsigned int *)0x0165)

static int gmode_i;
static volatile unsigned char *gm_page;

static void gaming_mode_init(void)
{
    gm_page = (volatile unsigned char *)0x0100;
    for (gmode_i = 0; gmode_i < 256; gmode_i++)
        gm_page[gmode_i] = 0xFF;       /* musica/shape/etc. desligados */
    *MC_PLAY = 0x01;
    *MC_PLAYMX = 0x01;
    *MC_HEAD = 0x00;
    *MC_RCRDPT = 0x010B;
    for (gmode_i = 0; gmode_i < 16; gmode_i++)
        MC_RECORD[gmode_i] = 0;
    for (gmode_i = 0; gmode_i < 4; gmode_i++)
        MC_KEY0[gmode_i] = 0xFF;
    *MC_JOB = 0xC9;                 /* RET */
    *MC_SCOREA = 0;
    *MC_SCOREB = 0;
    *MC_SHAPE0 = 0xFF;
    *MC_JOBM = 0xC9;                /* RET */
    gm_page[0x39] = 0;
    gm_page[0x42] = 0;
    gm_page[0x4B] = 0;
    gm_page[0x5E] = 0;
    *MC_DSNAM = 0x8000;
    *MC_DENAM = 0x8200;
}

int main(void)
{
    hi_score = 0;
    __asm__("\tdi\n");
    gaming_mode_init();
    z80_outp(0x80, VIDEO_VAL);      /* MC6847 CG6/GR, CSS=0 */
    ay_init();
    *(unsigned char *)0x0038 = 0xC3;
    *(unsigned int *)0x0039 = (unsigned int)tick_isr;
    ticks = 0;
    next_frame = 0;
    __asm__("\tei\n");
    for (;;) {
        title_screen();
        play_game();
        if (score > hi_score)
            hi_score = score;
        mirror_score();
        game_over_screen();
    }
    return 0;
}
