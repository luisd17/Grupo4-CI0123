#pragma once
//pagina del panel (/panel). todo va en un solo archivo, sin internet: en el lab no hay cdn
static const char* PAGINA_PANEL = R"HTML(<!DOCTYPE html>
<html lang="es">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>TicAmazon · Panel del intermediario</title>
<style>
:root{
  --bg:#f6f3ee; --surface:#ffffff; --ink:#1d2433; --muted:#6b7280; --line:#e7e2d9;
  --accent:#e8590c; --accent-soft:#fff0e6; --ok:#1f9d55; --ok-soft:#e6f6ec; --bad:#d64545; --bad-soft:#fdeaea;
  --shadow:0 1px 2px rgba(29,36,51,.06),0 8px 24px rgba(29,36,51,.06);
}
@media (prefers-color-scheme: dark){
  :root{
    --bg:#11141b; --surface:#1a1f2b; --ink:#e8ebf2; --muted:#98a1b3; --line:#283041;
    --accent:#ff8a3d; --accent-soft:#2b2018; --ok:#4cc784; --ok-soft:#14281e; --bad:#ff7a7a; --bad-soft:#2d1a1d;
    --shadow:0 1px 2px rgba(0,0,0,.4),0 8px 24px rgba(0,0,0,.3);
  }
}
*{box-sizing:border-box}
html{-webkit-text-size-adjust:100%}
body{margin:0;background:var(--bg);color:var(--ink);font:15px/1.5 system-ui,-apple-system,"Segoe UI",Roboto,"Helvetica Neue",Arial,sans-serif}
.wrap{max-width:1120px;margin:0 auto;padding:0 20px 56px}
header{display:flex;align-items:center;gap:16px;flex-wrap:wrap;padding:28px 0 20px}
.logo{width:46px;height:46px;border-radius:14px;background:var(--accent);display:grid;place-items:center;box-shadow:var(--shadow)}
.logo svg{width:26px;height:26px}
h1{font-size:22px;margin:0;letter-spacing:-.01em}
.sub{color:var(--muted);font-size:13px}
.grow{flex:1}
.pill{display:inline-flex;align-items:center;gap:8px;padding:6px 12px;border-radius:999px;background:var(--surface);border:1px solid var(--line);font-size:13px;color:var(--muted)}
.dot{width:9px;height:9px;border-radius:50%;background:var(--bad)}
.pill.live .dot{background:var(--ok);animation:pulso 1.8s infinite}
@keyframes pulso{0%{box-shadow:0 0 0 0 rgba(31,157,85,.5)}70%{box-shadow:0 0 0 9px rgba(31,157,85,0)}100%{box-shadow:0 0 0 0 rgba(31,157,85,0)}}
.stats{display:grid;grid-template-columns:repeat(4,1fr);gap:14px;margin-bottom:18px}
.stat{background:var(--surface);border:1px solid var(--line);border-radius:16px;padding:16px 18px;box-shadow:var(--shadow)}
.stat b{display:block;font-size:30px;line-height:1.1;letter-spacing:-.02em}
.stat span{color:var(--muted);font-size:13px}
.card{background:var(--surface);border:1px solid var(--line);border-radius:18px;box-shadow:var(--shadow);padding:20px;margin-bottom:18px}
.card h2{font-size:15px;margin:0 0 4px;letter-spacing:-.005em}
.card .hint{color:var(--muted);font-size:13px;margin:0 0 14px}
.cols{display:grid;grid-template-columns:1fr 1fr;gap:18px}
.cols .card{margin-bottom:0}
.cols{margin-bottom:18px}
table{width:100%;border-collapse:collapse;font-size:14px}
th{text-align:left;color:var(--muted);font-weight:500;font-size:12px;text-transform:uppercase;letter-spacing:.05em;padding:0 8px 8px}
td{padding:10px 8px;border-top:1px solid var(--line);vertical-align:top}
.mono{font-family:ui-monospace,SFMono-Regular,Menlo,Consolas,monospace;font-size:13px}
.tag{display:inline-block;padding:2px 9px;border-radius:999px;background:var(--accent-soft);color:var(--accent);font-size:12px;margin:2px 4px 2px 0;white-space:nowrap}
.tag.isla{background:var(--ok-soft);color:var(--ok)}
.est{display:inline-flex;align-items:center;gap:6px;font-size:12px;padding:3px 10px;border-radius:999px;font-weight:600}
.est.ok{background:var(--ok-soft);color:var(--ok)}
.est.mal{background:var(--bad-soft);color:var(--bad)}
.vacio{color:var(--muted);font-style:italic;padding:14px 8px}
.mapa{overflow-x:auto}
#topo{width:100%;min-width:620px;height:auto;display:block}
#topo text{font-family:system-ui,sans-serif}
.flujo{stroke-dasharray:6 6;animation:fluir 1.2s linear infinite}
@keyframes fluir{to{stroke-dashoffset:-12}}
.tabs{display:flex;gap:6px;border-bottom:1px solid var(--line);margin:-4px 0 16px}
.tabs button{appearance:none;background:none;border:0;padding:10px 14px;font:inherit;color:var(--muted);cursor:pointer;border-bottom:2px solid transparent;margin-bottom:-1px}
.tabs button[aria-selected=true]{color:var(--accent);border-bottom-color:var(--accent);font-weight:600}
.chips{display:flex;flex-wrap:wrap;gap:8px;margin-bottom:16px}
.chip{appearance:none;border:1px solid var(--line);background:var(--surface);color:var(--ink);padding:7px 14px;border-radius:999px;font:inherit;cursor:pointer}
.chip:hover{border-color:var(--accent)}
.chip[aria-pressed=true]{background:var(--accent);border-color:var(--accent);color:#fff}
.prods{display:grid;grid-template-columns:repeat(auto-fill,minmax(210px,1fr));gap:12px}
.prod{border:1px solid var(--line);border-radius:14px;padding:14px;display:flex;flex-direction:column;gap:6px}
.prod h3{margin:0;font-size:15px}
.prod .precio{font-size:20px;font-weight:700}
.prod .stock{color:var(--muted);font-size:12px}
.prod .acc{display:flex;gap:8px;margin-top:6px}
.prod input{width:64px;padding:7px 8px;border:1px solid var(--line);border-radius:10px;background:var(--bg);color:var(--ink);font:inherit}
button.btn{appearance:none;border:0;background:var(--accent);color:#fff;padding:8px 14px;border-radius:10px;font:inherit;font-weight:600;cursor:pointer}
button.btn:hover{filter:brightness(1.06)}
button.btn.sec{background:var(--accent-soft);color:var(--accent)}
.carrito{border-top:1px dashed var(--line);margin-top:18px;padding-top:16px}
.fila{display:flex;justify-content:space-between;gap:12px;padding:4px 0}
.log{max-height:360px;overflow:auto;font-family:ui-monospace,Menlo,Consolas,monospace;font-size:12.5px}
.log div{padding:5px 4px;border-bottom:1px solid var(--line);display:flex;gap:10px;flex-wrap:wrap}
.log .f{color:var(--muted)}
.log .t{font-weight:700;min-width:84px}
.filtro{margin-bottom:10px;padding:8px 12px;border:1px solid var(--line);border-radius:10px;background:var(--bg);color:var(--ink);font:inherit;width:100%;max-width:280px}
#toast{position:fixed;left:50%;bottom:24px;transform:translateX(-50%) translateY(20px);background:var(--ink);color:var(--bg);padding:10px 18px;border-radius:12px;opacity:0;transition:.25s;pointer-events:none;max-width:90vw;z-index:9}
#toast.on{opacity:1;transform:translateX(-50%)}
footer{color:var(--muted);font-size:12.5px;text-align:center;margin-top:28px}
a{color:var(--accent)}
@media (max-width:820px){.stats{grid-template-columns:repeat(2,1fr)}.cols{grid-template-columns:1fr}}
@media (prefers-reduced-motion:reduce){.flujo,.pill.live .dot{animation:none}}
</style>
</head>
<body>
<div class="wrap">
  <header>
    <div class="logo" aria-hidden="true"><svg viewBox="0 0 24 24" fill="none" stroke="#fff" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M6 6h15l-1.5 9h-12z"/><path d="M6 6 5 3H2"/><circle cx="9" cy="20" r="1.4"/><circle cx="18" cy="20" r="1.4"/></svg></div>
    <div>
      <h1>TicAmazon · <span id="idInt">INT_04</span></h1>
      <div class="sub" id="redes">Panel del intermediario · Isla 4</div>
    </div>
    <div class="grow"></div>
    <a class="sub" href="/">catálogo simple</a>
    <div class="pill" id="pill"><span class="dot"></span><span id="pillTxt">conectando…</span></div>
  </header>

  <section class="stats" aria-label="Resumen">
    <div class="stat"><b id="sSrv">–</b><span>servidores activos</span></div>
    <div class="stat"><b id="sIsl">–</b><span>islas conectadas</span></div>
    <div class="stat"><b id="sCat">–</b><span>categorías disponibles</span></div>
    <div class="stat"><b id="sRut">–</b><span>rutas en la tabla</span></div>
  </section>

  <section class="card">
    <h2>Mapa de la red</h2>
    <p class="hint">El intermediario en el centro, sus servidores de productos a la izquierda y los otros intermediarios a la derecha. Una línea roja es una ruta inhabilitada.</p>
    <div class="mapa"><svg id="topo" viewBox="0 0 900 260" role="img" aria-label="Mapa de la red"></svg></div>
  </section>

  <div class="cols">
    <section class="card">
      <h2>Servidores de productos</h2>
      <p class="hint">Los de esta isla, registrados en el intermediario.</p>
      <div id="tSrv"></div>
    </section>
    <section class="card">
      <h2>Otras islas</h2>
      <p class="hint">Intermediarios que se anunciaron por el 9090.</p>
      <div id="tIsl"></div>
    </section>
  </div>

  <section class="card">
    <h2>Tabla de rutas</h2>
    <p class="hint">A quién le pide el intermediario cada categoría.</p>
    <div id="tRut"></div>
  </section>

  <section class="card">
    <div class="tabs" role="tablist">
      <button role="tab" aria-selected="true" data-t="cat">Catálogo</button>
      <button role="tab" aria-selected="false" data-t="bit">Bitácora</button>
    </div>
    <div id="pCat">
      <div class="chips" id="chips"></div>
      <div class="prods" id="prods"><div class="vacio">Elige una categoría para ver sus productos.</div></div>
      <div class="carrito" id="carrito" hidden>
        <h2>Tu carrito</h2>
        <div id="lineas"></div>
        <div class="fila"><b>Total</b><b id="total">$0.00</b></div>
        <div style="display:flex;gap:8px;margin-top:10px"><button class="btn" id="facturar">Facturar</button></div>
      </div>
      <div id="factura"></div>
    </div>
    <div id="pBit" hidden>
      <input class="filtro" id="filtro" placeholder="Filtrar (ej. ERROR, RUTA, ISLA)">
      <div class="log" id="log"></div>
    </div>
  </section>

  <footer>Se actualiza sola cada 4 segundos · Isla 4 · CI-0123</footer>
</div>
<div id="toast" role="status"></div>

<script>
const $ = s => document.querySelector(s);
const esc = s => String(s).replace(/[&<>"']/g, c => ({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
let estado = null, catActual = null, carrito = [];
const cliente = 'CLI_' + (10 + Math.floor(Math.random() * 80));

function aviso(t){ const e = $('#toast'); e.textContent = t; e.classList.add('on'); clearTimeout(aviso.h); aviso.h = setTimeout(() => e.classList.remove('on'), 2600); }

async function pedir(cuerpo){
  const r = await fetch('/', {method:'POST', body: cliente + '|' + estado.id + '/' + cuerpo});
  const texto = (await r.text()).trim();
  const p = texto.split('/');
  return {http:r.status, tipo:p[1], campos:p.slice(2), texto};
}

async function cargar(){
  try{
    const r = await fetch('/api/estado', {cache:'no-store'});
    estado = await r.json();
    $('#pill').className = 'pill live';
    $('#pillTxt').textContent = 'en vivo · ' + new Date().toLocaleTimeString();
    pintar();
  }catch(e){
    $('#pill').className = 'pill';
    $('#pillTxt').textContent = 'sin conexión con el intermediario';
  }
}

function estadoPill(ok, a, b){ return '<span class="est ' + (ok?'ok':'mal') + '">' + (ok?a:b) + '</span>'; }
function tags(l, cls){ return l.length ? l.map(c => '<span class="tag ' + (cls||'') + '">' + esc(c) + '</span>').join('') : '<span class="sub">sin categorías</span>'; }

function pintar(){
  const e = estado;
  $('#idInt').textContent = e.id;
  $('#redes').textContent = 'Isla 4 · privada ' + e.ip_privada + ' · pública ' + e.ip_publica;
  const srvAct = e.servidores.filter(s => s.activo).length, islAct = e.islas.filter(i => i.activa).length;
  $('#sSrv').textContent = srvAct + ' / ' + e.servidores.length;
  $('#sIsl').textContent = islAct + ' / ' + e.islas.length;
  $('#sCat').textContent = e.categorias.length;
  $('#sRut').textContent = e.rutas.length;

  $('#tSrv').innerHTML = e.servidores.length ? '<table><tr><th>Servidor</th><th>Categorías</th><th>Estado</th></tr>' + e.servidores.map(s =>
    '<tr><td><b>' + esc(s.id) + '</b><div class="mono sub">' + esc(s.host) + ':' + s.puerto + '</div></td><td>' + tags(s.categorias) + '</td><td>' + estadoPill(s.activo,'activo','inhabilitado') + '</td></tr>').join('') + '</table>'
    : '<div class="vacio">Ningún servidor registrado todavía.</div>';

  $('#tIsl').innerHTML = e.islas.length ? '<table><tr><th>Isla</th><th>Categorías</th><th>Estado</th></tr>' + e.islas.map(i =>
    '<tr><td><b>' + esc(i.id) + '</b><div class="mono sub">' + esc(i.ip) + ':' + i.puerto + '</div></td><td>' + tags(i.categorias,'isla') + '</td><td>' + estadoPill(i.activa,'activa','inhabilitada') + '</td></tr>').join('') + '</table>'
    : '<div class="vacio">Ninguna isla se ha anunciado todavía.</div>';

  $('#tRut').innerHTML = e.rutas.length ? '<table><tr><th>Categoría</th><th>Se pide a</th></tr>' + e.rutas.map(r =>
    '<tr><td><b>' + esc(r.categoria) + '</b></td><td>' + r.destinos.map(d => '<span class="tag ' + (d.indexOf('INT_') === 0 ? 'isla' : '') + '">' + esc(d) + '</span>').join('') + '</td></tr>').join('') + '</table>'
    : '<div class="vacio">Sin rutas: no hay servidores ni islas con categorías.</div>';

  topologia(); chips(); bitacora();
}

function topologia(){
  const e = estado, W = 900, H = Math.max(220, 70 * Math.max(e.servidores.length, e.islas.length) + 50), cx = W/2, cy = H/2;
  $('#topo').setAttribute('viewBox', '0 0 ' + W + ' ' + H);
  const col = (n, x) => n.map((o, i) => ({...o, x, y: n.length === 1 ? cy : 40 + i * ((H - 80) / (n.length - 1))}));
  const izq = col(e.servidores.map(s => ({id:s.id, ok:s.activo, sub:s.categorias.length + ' cat.'})), 140);
  const der = col(e.islas.map(i => ({id:i.id, ok:i.activa, sub:i.ip})), W - 140);
  let svg = '';
  const nodo = (n, cls) => {
    const c = n.ok ? 'var(--ok)' : 'var(--bad)';
    svg += '<line class="' + (n.ok ? 'flujo' : '') + '" x1="' + cx + '" y1="' + cy + '" x2="' + n.x + '" y2="' + n.y + '" stroke="' + c + '" stroke-width="2" ' + (n.ok ? '' : 'stroke-dasharray="3 6"') + ' opacity=".7"/>';
  };
  izq.concat(der).forEach(nodo);
  const caja = (n, ic) => {
    const c = n.ok ? 'var(--ok)' : 'var(--bad)';
    svg += '<g><rect x="' + (n.x - 80) + '" y="' + (n.y - 26) + '" width="160" height="52" rx="14" fill="var(--surface)" stroke="' + c + '" stroke-width="2"/>'
      + '<circle cx="' + (n.x - 60) + '" cy="' + n.y + '" r="6" fill="' + c + '"/>'
      + '<text x="' + (n.x - 46) + '" y="' + (n.y - 3) + '" font-size="14" font-weight="700" fill="var(--ink)">' + esc(n.id) + '</text>'
      + '<text x="' + (n.x - 46) + '" y="' + (n.y + 14) + '" font-size="11.5" fill="var(--muted)">' + esc(n.sub) + '</text></g>';
  };
  izq.forEach(caja); der.forEach(caja);
  svg += '<circle cx="' + cx + '" cy="' + cy + '" r="52" fill="var(--accent)"/>'
    + '<text x="' + cx + '" y="' + (cy - 3) + '" text-anchor="middle" font-size="17" font-weight="800" fill="#fff">' + esc(e.id) + '</text>'
    + '<text x="' + cx + '" y="' + (cy + 17) + '" text-anchor="middle" font-size="12" fill="#fff" opacity=".9">intermediario</text>';
  svg += '<text x="140" y="16" text-anchor="middle" font-size="11" fill="var(--muted)" letter-spacing="1">PRODUCTOS</text>'
    + '<text x="' + (W - 140) + '" y="16" text-anchor="middle" font-size="11" fill="var(--muted)" letter-spacing="1">OTRAS ISLAS</text>';
  if (!izq.length) svg += '<text x="140" y="' + cy + '" text-anchor="middle" font-size="13" fill="var(--muted)">sin servidores</text>';
  if (!der.length) svg += '<text x="' + (W - 140) + '" y="' + cy + '" text-anchor="middle" font-size="13" fill="var(--muted)">sin islas</text>';
  $('#topo').innerHTML = svg;
}

function chips(){
  const cats = estado.categorias, box = $('#chips'), firma = cats.join('|') + '#' + catActual;
  if (box.dataset.f === firma) return;
  box.dataset.f = firma;
  box.innerHTML = cats.length ? cats.map(c => '<button class="chip" aria-pressed="' + (c === catActual) + '" data-c="' + esc(c) + '">' + esc(c) + '</button>').join('') : '<span class="sub">No hay categorías disponibles.</span>';
}

async function verCategoria(c){
  catActual = c; $('#chips').dataset.f = ''; chips();
  try{
    const r = await pedir('20/' + c);
    if (r.tipo !== '22'){ $('#prods').innerHTML = '<div class="vacio">No hay productos en «' + esc(c) + '».</div>'; return; }
    const items = (r.campos[1] || '').split(';').filter(Boolean).map(x => x.split(','));
    $('#prods').innerHTML = items.map(p => '<div class="prod"><h3>' + esc(p[0]) + '</h3><div class="precio">$' + esc(p[1]) + '</div><div class="stock">' + esc(p[2]) + ' en stock</div>'
      + '<div class="acc"><input type="number" min="1" max="' + esc(p[2]) + '" value="1" aria-label="Cantidad"><button class="btn" data-n="' + esc(p[0]) + '">Agregar</button></div></div>').join('');
  }catch(e){ aviso('No se pudo pedir la categoría'); }
}

async function agregar(nombre, cant){
  try{
    const r = await pedir('30/' + nombre + '/' + cant);
    if (r.tipo === '32' && parseInt(r.campos[2]) > 0){
      carrito.push({nombre:r.campos[0], precio:parseFloat(r.campos[1]), cant:parseInt(r.campos[2])});
      pintarCarrito(); aviso('Agregado: ' + r.campos[0] + ' ×' + r.campos[2]);
      if (catActual) verCategoria(catActual);
    } else if (r.tipo === '32'){ aviso('No hay stock suficiente de ' + nombre); }
    else { aviso(r.http === 502 ? 'No se pudo hablar con el servidor de ese producto' : 'El intermediario rechazó el pedido'); }
  }catch(e){ aviso('Error de red'); }
}

function pintarCarrito(){
  $('#carrito').hidden = !carrito.length;
  $('#lineas').innerHTML = carrito.map(i => '<div class="fila"><span>' + esc(i.nombre) + ' ×' + i.cant + '</span><span>$' + (i.precio * i.cant).toFixed(2) + '</span></div>').join('');
  $('#total').textContent = '$' + carrito.reduce((a, i) => a + i.precio * i.cant, 0).toFixed(2);
}

async function facturar(){
  try{
    const r = await pedir('40/' + carrito.length);
    if (r.tipo === '41'){
      const l = (r.campos[2] || '').split(';').filter(Boolean).map(x => x.split(','));
      $('#factura').innerHTML = '<div class="carrito"><h2>Factura</h2>' + l.map(x => '<div class="fila"><span>' + esc(x[0]) + ' ×' + esc(x[1]) + '</span><span>$' + esc(x[2]) + '</span></div>').join('')
        + '<div class="fila"><b>Total</b><b>$' + esc(r.campos[0]) + '</b></div></div>';
      carrito = []; pintarCarrito(); aviso('Compra realizada');
    } else { aviso('No se pudo facturar'); }
  }catch(e){ aviso('Error de red'); }
}

function bitacora(){
  const f = $('#filtro').value.toLowerCase();
  const lineas = estado.bitacora.slice().reverse().filter(l => !f || l.toLowerCase().includes(f));
  const color = t => ({ERROR:'var(--bad)', RUTA:'var(--accent)', ISLA:'var(--ok)'}[t] || 'var(--muted)');
  $('#log').innerHTML = lineas.length ? lineas.map(l => { const p = l.split('|'); return '<div><span class="f">' + esc(p[0] || '') + '</span><span class="t" style="color:' + color(p[1]) + '">' + esc(p[1] || '') + '</span><span>' + esc(p.slice(2).join('|')) + '</span></div>'; }).join('') : '<div class="vacio">Sin registros.</div>';
}

document.addEventListener('click', ev => {
  const t = ev.target.closest('button'); if (!t) return;
  if (t.dataset.c) verCategoria(t.dataset.c);
  else if (t.dataset.n) agregar(t.dataset.n, t.parentElement.querySelector('input').value || 1);
  else if (t.dataset.t){
    document.querySelectorAll('.tabs button').forEach(b => b.setAttribute('aria-selected', b === t));
    $('#pCat').hidden = t.dataset.t !== 'cat'; $('#pBit').hidden = t.dataset.t !== 'bit';
  }
});
$('#facturar').onclick = facturar;
$('#filtro').oninput = () => estado && bitacora();
cargar(); setInterval(cargar, 4000);
</script>
</body>
</html>
)HTML";
