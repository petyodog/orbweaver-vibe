"""The sixteen factory patterns, named by the Chairman. Writes the table into seq.h."""
import re
import sys
P = sys.argv[1] if len(sys.argv) > 1 else 'orbweaver/seq.h'
DIV = {'1BAR': 0, '1/2': 1, '1/4': 2, '1/8': 3, '1/8T': 4, '1/16': 5, '1/32': 6}
NOTE = {'C': 0, 'C#': 1, 'D': 2, 'D#': 3, 'E': 4, 'F': 5, 'F#': 6, 'G': 7, 'G#': 8, 'A': 9, 'A#': 10, 'B': 11}

def n(s):                      # 'A1' -> 33
    m = re.match(r'([A-G]#?)(-?\d)', s); return NOTE[m.group(1)] + 12 * (int(m.group(2)) + 1)

def step(tok):
    """'.' rest; 'A1' note; '-' tie (holds the note before); 'A1~' slide into it; '!' accent; '?','??','???' chance 75/50/25;
       '@40' morph to 40 on this step; ',' soft."""
    if tok == '.': return (33, 0, 0, 0)
    how, vel, morph, ch = 0, 96, 0, 0
    m = re.search(r'@(\d+)', tok)
    if m: morph = int(m.group(1)) + 1; tok = tok.replace(m.group(0), '')
    ch = tok.count('?'); tok = tok.replace('?', '')
    if '!' in tok: vel = 116; tok = tok.replace('!', '')
    if ',' in tok: vel = 64; tok = tok.replace(',', '')
    if tok.startswith('-'): how = 1; tok = tok[1:] or 'A1'
    if tok.endswith('~'): how = 2; tok = tok[:-1]
    return (n(tok), vel, how | ch << 2, morph)

PATS = [
 # name, div, bpm, gate, swing, steps
 ('STANDING ORDER', '1/8', 72, 95, 0,   'A1!@20 -A1 -A1 -A1 A2 -A2 A1 -A1 E2@45 -E2 -E2 A1 D2~ C2~ A1@20 -A1'),
 ('MOTION CARRIED', '1/16', 84, 92, 0,  'A1! A1~ E2~ D2 C2~ C2 G1~ G1 A1! A1~ A2~ G2 E2~ E2 E1~ E1'),
 ('SLOW AGENDA', '1/2', 60, 100, 0,     'A1!@10 -A1 F1@55 -F1 G1~@80 -G1 D1@35 -D1'),
 ('ROUND TABLE', '1/16', 96, 45, 0,     'A2! E3 A3 C4 E4 C4 A3 E3 F2! C3 F3 A3 C4 A3 F3 C3'),
 ('SEVEN, NOT EIGHT', '1/16', 108, 50, 0, 'A1! . A2 A1 C2?? E2 G2'),
 ('IN TRIPLICATE', '1/8T', 80, 70, 0,   'A1! E2 A2 A1! E2 B2 A1! F2 A2 G1! D2 G2'),
 ('POINT OF ORDER', '1/32', 70, 30, 0,  'A2! A2, A2, . . . . . E3! E3, . . . . C3 .'),
 ('TABLED, AGAIN', '1/8', 76, 60, 0,    'A4!? . . E5?? . . . C5? . G4?? . . . . D5??? .'),
 ('QUORUM CALL', '1/8', 90, 60, 0,      'A1! A1 C2 . . . . . A3! G3 E3 . . . D3~ C3'),
 ('AMENDMENT', '1/4', 76, 100, 0,       'A1!@0 -A1@15 -A1@30 -A1@45 -A1@60 -A1@75 -A1@90 -A1@100 -A1@85 -A1@70 -A1@55 -A1@40 -A1@25 -A1@10 -A1@5 -A1@0'),
 ('THIRTEEN MINUTES', '1/16', 100, 55, 0, 'A1! . A1 A2 . E2 . A1! D2 . G2 . C2~'),
 ('AT DISCRETION', '1/16', 92, 40, 0,   'A3!? C4?? D4? E4?? G4? A4??? C5?? E4? D4?? C4? A3?? G3??? E3? G3?? A3? .'),
 ('LATE ARRIVAL', '1/16', 88, 55, 45,   '. A1! . A1, . A2 A1 . . A1! . C2 . D2 E2 .'),
 ('ONE BAR ONLY', '1BAR', 70, 100, 0,   'A1!@20 F1~@60 D1~@40 E1~@80'),
 ('ANNUAL GENERAL', '1/8', 84, 80, 0,
  'A1!@20 -A1 E2 -E2 C2 -C2 D2~ -D2 A1@40 -A1 G1~ -G1 F1 -F1 E1~ -E1 '
  'A1!@60 -A1 A2 -A2 G2~ -G2 E2 -E2 F2@80 -F2 E2~ -E2 D2 C2~ A1@20 -A1'),
 ('CLOSING REMARKS', '1/8', 66, 95, 0,  'A2! G2 F2 E2 D2 C2 B1 A1~! -A1 -A1 -A1 -A1 E1~ -E1 A1@0 -A1'),
]

rows, names = [], []
for name, div, bpm, gate, swing, txt in PATS:
    assert len(name) <= 16, name
    st = [step(t) for t in txt.split()]
    assert 1 <= len(st) <= 32, (name, len(st))
    prev = None
    fixed = []
    for s in st:                         # a tie holds the note before it
        if s[2] & 3 == 1 and prev is not None: s = (prev, s[1], s[2], s[3])
        if s[1]: prev = s[0]
        fixed.append(s)
    st = fixed + [(33, 0, 0, 0)] * (32 - len(fixed))
    names.append(name)
    rows.append('    {%d, %d, %d, %d, %d, {%s}}' % (len(fixed), DIV[div], swing, gate, bpm, ', '.join('{%d,%d,%d,%d}' % s for s in st)))

table = ('/* The factory patterns, named by the Chairman: len, div, swing, gate, bpm, then 32 steps {note, vel, how, morph}. */\n'
         'static const char *const QNAME[NPAT] = {%s};\n' % ', '.join('"%s"' % x for x in names) +
         'typedef struct { uint8_t len, div, swing, gate, bpm; step_t s[NSTEP]; } fpat_t;\n'
         'static const fpat_t QFAC[NPAT] = {\n' + ',\n'.join(rows) + '\n};\n')

s = open(P).read()
a = s.index('static void seq_defaults(void)'); b = s.index('static void seq_check(void)')
DEF = '''static void seq_defaults(void)
{
    uint32_t i, k;
    for (i = 0; i < sizeof SB; i++) ((uint8_t *)&SB)[i] = 0;
    SB.magic = SEQ_MAGIC;
    for (i = 0; i < NPAT; i++) {
        pat_t *p = &SB.p[i]; const fpat_t *q = &QFAC[i];
        p->len = q->len; p->div = q->div; p->swing = q->swing; p->gate = q->gate; p->bpm = q->bpm;
        for (k = 0; k < NSTEP; k++) p->s[k] = q->s[k];
    }
}
'''
s = s[:a] + table + DEF + s[b:]
s = s.replace('#define SEQ_MAGIC 0x31514553u', '#define SEQ_MAGIC 0x32514553u               /* 2: the Chairman\'s patterns */')
open(P, 'w').write(s)
print('ok', len(names))
