#!/usr/bin/env python3
"""Notes PDF for the two J2 boards (Portuguese): python3 doc.py <out dir>  (runs boards.py first)."""
import csv, os, sys
from html import escape
import boards

out = sys.argv[1] if len(sys.argv) > 1 else 'out'
res = boards.write_all(out)

def svg(name):
    s = open(os.path.join(out, name)).read()
    return s.replace('<svg ', '<svg class="sheet" ', 1)

def bom_table(name):
    rows = list(csv.reader(open(os.path.join(out, name + '-bom.csv'))))
    h = '<table class="bom"><tr>' + ''.join('<th>%s</th>' % escape(c) for c in rows[0][:4]) + '</tr>'
    for r in rows[1:]:
        h += '<tr>' + ''.join('<td>%s</td>' % escape(c) for c in r[:4]) + '</tr>'
    return h + '</table>'

def box(x, y, w, h, t, sub=''):
    s = '<rect x="%d" y="%d" width="%d" height="%d" rx="4" fill="#f4f1e6" stroke="#333"/>' % (x, y, w, h)
    s += '<text x="%d" y="%d" text-anchor="middle" font-weight="bold">%s</text>' % (x + w / 2, y + h / 2 - (4 if sub else -4), t)
    if sub:
        s += '<text x="%d" y="%d" text-anchor="middle" font-size="10" fill="#555">%s</text>' % (x + w / 2, y + h / 2 + 11, sub)
    return s

def arrow(x1, y1, x2, y2, label='', dy=-5):
    s = '<line x1="%d" y1="%d" x2="%d" y2="%d" stroke="#333" stroke-width="1.3" marker-end="url(#ah)"/>' % (x1, y1, x2, y2)
    if label:
        s += '<text x="%d" y="%d" font-size="10.5" text-anchor="middle" fill="#0b3d91">%s</text>' % ((x1 + x2) / 2, (y1 + y2) / 2 + dy, label)
    return s

DEFS = '<defs><marker id="ah" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="7" markerHeight="7" orient="auto"><path d="M0 0L10 5L0 10z" fill="#333"/></marker></defs>'

def block_sram():
    s = ['<svg class="blk" viewBox="0 0 900 330" xmlns="http://www.w3.org/2000/svg" font-family="DejaVu Sans, sans-serif" font-size="12">', DEFS]
    s.append(box(20, 20, 110, 290, 'J2', 'main board'))
    s.append(box(250, 25, 150, 50, 'latch de linha', '74ACT573 x2, LE = RAS'))
    s.append(box(250, 95, 150, 50, 'latch de coluna', '74ACT573 x2, LE = CAS0'))
    s.append(box(250, 165, 150, 40, '74ACT139', 'MA10 + RAS'))
    s.append(box(250, 220, 150, 40, '74ACT32', 'GWE OR CAS0'))
    s.append(box(250, 272, 150, 40, '74ACT10', 'OE = CAS0 sem escrita'))
    s.append(box(600, 40, 270, 230, '4x AS6C4008', '2 pares (MA10) x 2 bytes'))
    s.append(arrow(130, 50, 250, 50, 'MA0-8'))
    s.append(arrow(130, 120, 250, 120, 'MA0-8'))
    s.append(arrow(400, 50, 600, 70, 'A9-A17'))
    s.append(arrow(400, 120, 600, 110, 'A0-A8'))
    s.append(arrow(130, 150, 600, 140, 'MA9 → A18', -4))
    s.append(arrow(130, 185, 250, 185, 'MA10, RAS'))
    s.append(arrow(400, 185, 600, 175, 'CE0 / CE1'))
    s.append(arrow(130, 240, 250, 240, 'UGWE, LGWE, CAS0'))
    s.append(arrow(400, 240, 600, 215, 'WE alto / baixo'))
    s.append(arrow(130, 292, 250, 292, 'CAS0, UGWE, LGWE'))
    s.append(arrow(400, 292, 600, 250, 'OE'))
    s.append('<line x1="130" y1="315" x2="735" y2="315" stroke="#0b3d91" stroke-width="3"/>')
    s.append('<line x1="735" y1="315" x2="735" y2="270" stroke="#0b3d91" stroke-width="3"/>')
    s.append('<text x="440" y="310" font-size="11" fill="#0b3d91" text-anchor="middle">DA4-DA19 (dados, direto)</text>')
    s.append('</svg>')
    return ''.join(s)

def block_dram():
    s = ['<svg class="blk" viewBox="0 0 900 300" xmlns="http://www.w3.org/2000/svg" font-family="DejaVu Sans, sans-serif" font-size="12">', DEFS]
    s.append(box(20, 20, 110, 260, 'J2', 'main board'))
    s.append(box(230, 30, 170, 80, '2x 74ACT244', '+ 22 Ω (2x 4116R)'))
    s.append(box(230, 150, 170, 60, '74F139', '+ 4x 22 Ω'))
    s.append(box(580, 20, 290, 210, '16x DRAM 256K x 4', '4 linhas x 4 nibbles (como a ME-16)'))
    s.append(arrow(130, 50, 230, 50, 'MA0-10, RAS'))
    s.append(arrow(130, 90, 230, 90, 'CAS0, U/LGWE'))
    s.append(arrow(400, 55, 580, 55, 'BMA0-8, BRAS → todas'))
    s.append(arrow(400, 95, 580, 95, 'BUGWE / BLGWE'))
    s.append(arrow(330, 110, 330, 150, ''))
    s.append('<text x="338" y="135" font-size="10.5" fill="#0b3d91">BCAS0, BMA9, BMA10</text>')
    s.append(arrow(400, 180, 580, 180, 'CASR0-3 → CAS e OE de cada linha'))
    s.append('<line x1="130" y1="262" x2="725" y2="262" stroke="#0b3d91" stroke-width="3"/>')
    s.append('<line x1="725" y1="262" x2="725" y2="230" stroke="#0b3d91" stroke-width="3"/>')
    s.append('<text x="430" y="256" font-size="11" fill="#0b3d91" text-anchor="middle">DA4-DA19 (dados, direto)</text>')
    s.append('</svg>')
    return ''.join(s)

j2rows = ''
for a in range(1, 51, 2):
    def cell(p):
        n = boards.J2[p]
        cls = ' class="unused"' if n in boards.J2_UNUSED else ''
        return '<td class="pn">%d</td><td%s>%s</td>' % (p, cls, escape(n.replace('~', '/')))
    j2rows += '<tr>%s%s</tr>' % (cell(a), cell(a + 1))

html = '''<!doctype html><html lang="pt"><head><meta charset="utf-8"><title>Placas de memória J2 (EPS-16 PLUS)</title>
<style>
@page { size: A4; margin: 14mm 13mm; }
@page land { size: A4 landscape; margin: 9mm; }
.land { page: land; break-before: page; }
.land .sheet { display: block; width: auto; height: 160mm; max-width: 100%; margin: 0 auto; }
h2, h3 { break-after: avoid; }
.cols { break-inside: avoid; }
.j2 { break-inside: avoid; }
body { font-family: "DejaVu Sans", sans-serif; font-size: 10.2pt; line-height: 1.42; color: #1a1a1a; }
h1 { font-size: 19pt; margin: 0 0 4px; } h2 { font-size: 13.5pt; margin: 20px 0 6px; border-bottom: 1.5px solid #333; padding-bottom: 2px; }
h3 { font-size: 11pt; margin: 14px 0 4px; }
.sub { color: #555; margin-bottom: 14px; }
table { border-collapse: collapse; margin: 6px 0; } td, th { border: 1px solid #bbb; padding: 2px 6px; font-size: 9pt; vertical-align: top; }
th { background: #eee; text-align: left; }
.j2 td { font-family: "DejaVu Sans Mono", monospace; font-size: 8.4pt; padding: 1px 6px; } .j2 .pn { color: #777; text-align: right; }
.j2 .unused { color: #999; }
.bom td { font-size: 8.4pt; }
.warn { border-left: 4px solid #c60; background: #fff5ea; padding: 6px 10px; margin: 8px 0; }
.blk { width: 100%; height: auto; margin: 6px 0; }
.page { break-before: page; }
.sheet { width: 100%; height: auto; }
.cols { display: flex; gap: 18px; } .cols > div { flex: 1; }
code { font-family: "DejaVu Sans Mono", monospace; font-size: 9pt; }
</style></head><body>
<h1>Placas de memória para o J2 do EPS-16 PLUS</h1>
<div class="sub">Mod de 4 MB, passo 4: dois modelos para pôr 2 MB no banco 0 do OTIS ($400000–$5FFFFF). Uso pessoal.</div>

<p>As duas placas ligam-se ao J2 da main board ("Non Volatile Memory Expansion", o conector do FlashBank) e
dão 1M palavras de 16 bits ao banco 0. As duas precisam da ROM com o mod (<code>tools/memmod</code>). Sem a
placa, essa ROM funciona como a de origem. O FB-1/FB-2 deixa de poder estar montado.</p>

<table><tr><th></th><th>Modelo SRAM</th><th>Modelo DRAM</th></tr>
<tr><td>Memória</td><td>4x AS6C4008-55 (512K x 8, DIP-32)</td><td>16x 256K x 4 DRAM, 70 ns ou mais rápida (DIP-20)</td></tr>
<tr><td>Lógica</td><td>4x 74ACT573, 74ACT139, 74ACT32, 74ACT10</td><td>2x 74ACT244, 74F139, 2x 4116R (22 Ω), 4x 22 Ω</td></tr>
<tr><td>Circuitos</td><td>11</td><td>19 (+ 2 redes de resistências)</td></tr>
<tr><td>Consumo (estimado)</td><td>baixo: ~50–80 mA</td><td>alto: ~0,3–0,6 A (como mais duas ME-16)</td></tr>
<tr><td>Peças</td><td>novas, à venda</td><td>DRAM antiga (NOS/usada): KM44C256, MSM514256, HY514256, TMS44C256</td></tr>
<tr><td>Tempos</td><td>dependem do ciclo do OTIS: <b>medir antes</b> (ver abaixo)</td><td>os mesmos da main board e da ME-16 (o desenho da Ensoniq)</td></tr>
<tr><td>Refresh</td><td>não precisa</td><td>o da main board (RAS para todas as linhas)</td></tr>
</table>
<p>O modelo DRAM é o mais seguro: é o circuito da main board e da ME-16, com os tempos que a Ensoniq já
provou. O modelo SRAM é mais pequeno, gasta menos e usa peças novas, mas a leitura chega mais tarde do que
numa DRAM (a SRAM só começa quando tem a coluna), por isso o ciclo do OTIS tem de ser medido primeiro.</p>

<h2>O conector J2</h2>
<div class="cols"><div>
<table class="j2"><tr><th colspan="2">ímpares</th><th colspan="2">pares</th></tr>''' + j2rows + '''</table>
</div><div>
<p>Lido do esquema da main board (4010013501 rev G, folha 1). <span style="color:#999">A cinzento</span>: não
usados por estas placas (sinais do FlashBank: <code>/URD</code>, <code>/LRD</code>, <code>D0</code>,
<code>/DTACK</code>, <code>/EXTCS2</code>, <code>/RES</code>, <code>+VD</code>, <code>+VA</code>).</p>
<p>Os sinais da memória são os da DRAM do banco 1: <code>MA0-8</code> multiplexados (linha com /RAS, coluna com
/CAS), <code>MA9/MA10</code> fixos durante o ciclo (escolhem uma das 4 linhas de 256K palavras, como o U9/A faz
com /CAS1), <code>/CAS0</code> (só o banco 0), <code>/UGWE</code> e <code>/LGWE</code> (escrita do byte alto e do
baixo), dados em <code>DA4-DA19</code>.</p>
<div class="warn"><b>Confirmar com o multímetro antes de ligar:</b> no esquema, o pino 1 vai para +5 V e os pinos
2, 5, 8, 18, 37, 39, 43 e 45 aparecem como ligações à massa. Confirma também o género do conector, onde fica o
pino 1 e se os ímpares e os pares estão em filas opostas (2x25, 2,54 mm), comparando com uma placa FB ou com as
pistas.</div>
<div class="warn"><b>Placas Rev A, B e C:</b> o pino 38 (DA14) precisa do corte de pista do service manual
(Figura 10), tal como para o FlashBank.</div>
<p><code>/DTACK</code> e <code>/EXTCS2</code> não são precisos: a ROM de origem já lê o banco 0 no arranque (para
procurar o FlashBank) em máquinas sem nada no J2, e não fica à espera. A main board termina sozinha os ciclos do
banco 0.</p>
</div></div>

<h2 class="page">Modelo 1: SRAM</h2>
''' + block_sram() + '''
<ul>
<li><b>Endereço:</b> a SRAM precisa do endereço inteiro. A linha (MA0-8) é guardada quando /RAS desce (74ACT573,
LE = /RAS, transparente enquanto está alto). A coluna é guardada quando /CAS0 desce. A0-A8 = coluna, A9-A17 =
linha, A18 = MA9.</li>
<li><b>Seleção:</b> o 74ACT139 liga um par (U8/U9 ou U10/U11) segundo MA10, só com /RAS em baixo. Num refresh
CAS-antes-de-RAS (/RAS alto) nada fica selecionado. Num refresh só com RAS, ou num acesso ao banco 1, /CAS0
fica alto e por isso não há leitura nem escrita.</li>
<li><b>Escrita:</b> <code>/WE = /xGWE OR /CAS0</code>. Só escreve com /CAS0 em baixo, quando a coluna já está
guardada.</li>
<li><b>Leitura:</b> <code>/OE = NAND(CAS0, /UGWE, /LGWE)</code>. As saídas só ligam com /CAS0 em baixo e sem
escrita, por isso não lutam com o barramento se /WE chegar depois de /CAS (late write).</li>
</ul>
<h3>Tempos (o ponto a verificar)</h3>
<table>
<tr><th>Leitura</th><td>dados válidos ≈ coluna em MA + 9 ns (latch) + 55 ns (tAA) ≈ <b>/CAS0 + ~65 ns</b>. /OE:
/CAS0 + 15 ns + 30 ns (tOE).</td></tr>
<tr><th>Comparação</th><td>uma DRAM de 80 ns dá os dados a /CAS + 20 ns (tCAC). Se o OTIS lê os dados no fim de
/CAS e /CAS0 fica em baixo ≥ 70–80 ns, a SRAM de 55 ns serve. Se não, é preciso uma SRAM rápida de 5 V (12–15 ns,
por exemplo AS7C4096A, outro encapsulamento) ou o modelo DRAM.</td></tr>
<tr><th>Escrita</th><td>a SRAM guarda os dados quando /WE sobe: os dados em DA têm de ficar válidos até /CAS0 subir
(tDW 25 ns antes). As escritas vêm do CPU, que mantém os dados até ao fim do ciclo, mas isto também tem de ser
medido.</td></tr>
</table>
<h3>Lista de peças</h3>''' + bom_table('sram') + '''

<h2 class="page">Modelo 2: DRAM</h2>
''' + block_dram() + '''
<ul>
<li>É o circuito do banco 1: 4 linhas de 4 DRAM 256K x 4, com /CAS de cada linha a sair de um 74x139 com
MA9/MA10 e /CAS0 (como o U9/A com /CAS1), resistências de 22 Ω, /OE ligado ao /CAS da linha, /WE = /UGWE
(DA12-19) ou /LGWE (DA4-11), e /RAS comum. Os dados ligam diretos ao DA.</li>
<li><b>Buffers:</b> esta placa junta 16 cargas a MA, /RAS e /WE (32, com a main board e a ME-16). Os
74HCT253 da main board não chegam para isso, por isso todos os sinais de controlo e de endereço passam por
dois 74ACT244 (com 22 Ω em série). Como passam todos pelo mesmo buffer, os tempos entre eles mantêm-se. Os
dados chegam ~7 ns mais tarde: usa DRAM pelo menos 10 ns mais rápida do que a da main board (vê a marcação dos
uPD424256: com -80 ou -10, as -70/-60 servem).</li>
<li><b>Refresh:</b> /RAS vai para todas as linhas e o /CAS é decodificado, por isso a main board faz refresh só com
RAS. As DRAM desta placa são refrescadas com as outras (512 ciclos / 8 ms, como os uPD424256).</li>
<li><b>Consumo:</b> todas as DRAM fazem um ciclo de linha em cada /RAS. Confirma que a fonte de +5 V aguenta mais
~0,5 A.</li>
<li>Pinagem DIP-20 dos 256K x 4 (JEDEC): 1 DQ1, 2 DQ2, 3 /WE, 4 /RAS, 6–9 A0–A3, 10 VCC, 11–15 A4–A8, 16 /OE,
17 /CAS, 18 DQ3, 19 DQ4, 20 VSS. Confirma na folha de dados das que comprares (em SOJ ou ZIP a pinagem é
outra).</li>
</ul>
<h3>Lista de peças</h3>''' + bom_table('dram') + '''

<h2 class="page">Verificação</h2>
<h3>Já feito (no computador)</h3>
<ul>
<li><code>boards.py</code> confirma cada netlist: nenhum pino usado duas vezes, nenhuma net com um só pino,
alimentação em todos os circuitos.</li>
<li><code>sim.py</code> corre as duas netlists com modelos lógicos dos circuitos e faz de controlador de DRAM.
Escreve 608 palavras, incluindo escritas de byte, endereços nos limites das linhas, refresh só com RAS,
refresh CAS-antes-de-RAS e acessos ao banco 1, e depois lê tudo outra vez: <b>0 erros e 0 conflitos no
barramento, nos dois modelos</b>. Com um erro de ligação metido de propósito (um /WE trocado, um /CAS de linha
trocado, MA9 no lugar de MA10), o teste falha. Os tempos não são simulados.</li>
<li>O emulador já tem esta memória (Options, "J2 memory connector"), e a ROM com o mod foi testada nele.</li>
</ul>
<h3>Na máquina real, por esta ordem</h3>
<ol>
<li>Multímetro no J2: +5 V, massas, orientação e numeração dos pinos.</li>
<li>Rev A–C: o corte do pino 38.</li>
<li>Montar a placa sem as memórias (em socket), com a ROM de origem: a máquina tem de arrancar normalmente.</li>
<li>Osciloscópio (com a ROM de origem, que lê o banco 0 no arranque, e depois com a ROM do mod a carregar
instrumentos):
  <ul><li>/CAS0: largura do impulso, tempo desde /RAS; MA9/MA10 estáveis quando /CAS0 desce;</li>
  <li>MA0-8: coluna válida antes de /CAS0 descer e quanto tempo fica depois;</li>
  <li>escrita: /UGWE e /LGWE descem antes de /CAS0 (early write) e os dados em DA ficam válidos até /CAS0 subir;</li>
  <li>refresh: só RAS (/CAS0 parado) ou CAS antes de RAS.</li></ul>
  Estes valores decidem se o modelo SRAM de 55 ns serve.</li>
<li>Pôr as memórias e a ROM do mod (U28 par / U27 ímpar, 27C512): carregar 8 instrumentos grandes e tocá-los,
samplar, apagar e recarregar, e ver se a memória livre mostra ~4 MB.</li>
</ol>

<div class="land"><h2>Esquema: modelo SRAM</h2>
''' + svg('sram-1.svg') + '''</div>
<div class="land"><h2>Esquema: modelo DRAM (1/2)</h2>
''' + svg('dram-1.svg') + '''</div>
<div class="land"><h2>Esquema: modelo DRAM (2/2)</h2>
''' + svg('dram-2.svg') + '''
<p style="font-size:9pt;color:#555">Os condensadores de 100 nF (um junto a cada circuito) e os de 10 µF não estão desenhados: estão
na netlist e na lista de peças. Para o PCB: no KiCad, em Pcbnew, usa File &gt; Import &gt; Netlist com
<code>sram.net</code> ou <code>dram.net</code>. As footprints são THT da biblioteca padrão.</p></div>
</body></html>'''

open(os.path.join(out, 'placas-j2.html'), 'w').write(html)
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    br = p.chromium.launch()
    pg = br.new_page()
    pg.goto('file://' + os.path.abspath(os.path.join(out, 'placas-j2.html')))
    pg.pdf(path=os.path.join(out, 'placas-j2.pdf'), print_background=True, prefer_css_page_size=True)
    br.close()
print('wrote', os.path.join(out, 'placas-j2.pdf'))
