#include "Net/RemoteServer.h"

#include <cstring>
#include <string>

namespace wavedeck
{

namespace
{

constexpr const char* kWebRemoteHtmlPart1 = R"HTML(<!DOCTYPE html>
<html lang="de">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1, maximum-scale=1, user-scalable=no, viewport-fit=cover">
<title>WaveDeck — Tablet Remote (Linux)</title>
<style>
:root { --bg:#0b0f17; --panel:#131926; --panel2:#192233; --inset:#0b0f18; --border:#26344a; --text:#f1f5f9; --muted:#94a3b8; }
* { box-sizing:border-box; -webkit-tap-highlight-color:transparent; user-select:none; }
html, body { margin:0; padding:0; background:var(--bg); color:var(--text); font-family:system-ui,-apple-system,"Segoe UI",Roboto,sans-serif; }
.topbar { position:sticky; top:0; z-index:50; display:flex; flex-wrap:wrap; align-items:center; justify-content:space-between; gap:8px; padding:10px 14px; background:#101622; border-bottom:1px solid var(--border); }
.brand { display:flex; align-items:center; gap:10px; font-weight:800; }
.brand-badge { background:#0284c7; color:#fff; padding:4px 8px; border-radius:6px; font-size:13px; }
.tab-btn, .master-btn { border:1px solid #334155; background:#1a2335; color:#e2e8f0; border-radius:8px; padding:8px 12px; font-size:13px; font-weight:700; cursor:pointer; }
.tab-btn.active { background:#0284c7; border-color:#38bdf8; color:#fff; }
.dot { display:inline-block; width:9px; height:9px; border-radius:50%; margin-right:5px; background:#475569; }
.dot.on { background:#10b981; box-shadow:0 0 8px #10b981; }
.decks-grid { display:grid; gap:12px; padding:12px; grid-template-columns:repeat(2,minmax(0,1fr)); }
.decks-grid.single { grid-template-columns:1fr; max-width:960px; margin:0 auto; }
@media (max-width:860px) { .decks-grid { grid-template-columns:1fr; } }
.deck { --accent:#38bdf8; --accent-dark:#0284c7; --accent-soft:#133554; --accent2:#2dd4bf; --accent2-soft:#113435; --deck-bg:#121824; --deck-border:#243850; background:var(--deck-bg); border:1.5px solid var(--deck-border); border-radius:14px; overflow:hidden; }
.deck.offline { opacity:0.58; }
.deck-stripe { height:4px; background:var(--accent); }
.deck-body { padding:12px; display:flex; flex-direction:column; gap:10px; }
.deck-header { display:flex; align-items:center; justify-content:space-between; }
.deck-title { font-size:14px; font-weight:800; color:var(--accent); }
.status-pill { font-size:11px; font-weight:700; padding:3px 9px; border-radius:999px; background:#1e293b; color:#94a3b8; border:1px solid #334155; }
.status-pill.playing { background:rgba(16,185,129,.2); color:#34d399; border-color:#10b981; }
.status-pill.fading { background:rgba(245,158,11,.25); color:#fbbf24; border-color:#f59e0b; }
.now-card { background:var(--inset); border:1.5px solid var(--accent); border-radius:10px; padding:10px 12px; }
.now-top { display:flex; align-items:center; justify-content:space-between; gap:10px; }
.now-label { font-size:10px; font-weight:800; color:var(--accent); }
.now-track { font-size:17px; font-weight:700; color:#f8fafc; white-space:nowrap; overflow:hidden; text-overflow:ellipsis; }
.countdown-box { background:#0d1320; border:1.5px solid var(--deck-border); border-radius:9px; padding:6px 12px; text-align:right; min-width:118px; }
.countdown-val { font-family:ui-monospace,Consolas,monospace; font-size:25px; font-weight:800; color:var(--accent); }
.prog-wrap { height:6px; background:#1e293b; border-radius:99px; overflow:hidden; margin-top:8px; }
.prog-fill { height:100%; width:0%; background:var(--accent); }
.hero-btn { min-height:62px; border-radius:12px; border:2px solid var(--deck-border); background:var(--panel2); color:#f8fafc; font-weight:800; font-size:14px; padding:6px; display:flex; flex-direction:column; align-items:center; justify-content:center; gap:2px; cursor:pointer; }
.hero-sub { font-size:11px; font-weight:600; opacity:0.85; font-family:ui-monospace,Consolas,monospace; }
.btn-play { width:100%; min-height:74px; font-size:20px; background:var(--accent-dark); border-color:var(--accent); }
.btn-play.playing { background:#059669; border-color:#34d399; }
.sl-actions-row { display:grid; grid-template-columns:repeat(2,minmax(0,1fr)); gap:8px; }
.btn-sl-start { min-height:68px; background:#3b2510; border-color:#f59e0b; color:#fef3c7; }
.btn-sl-start .hero-sub { color:#fcd34d; }
.btn-sl-pause { min-height:68px; background:#102c3d; border-color:#38bdf8; color:#e0f2fe; }
.btn-sl-pause .hero-sub { color:#7dd3fc; }
.hero-actions-row { display:grid; grid-template-columns:repeat(3,minmax(0,1fr)); gap:7px; }
.btn-xf { background:var(--accent-soft); border-color:var(--accent); }
.btn-fade { background:var(--accent2-soft); border-color:var(--accent2); }
.btn-mod.active { background:var(--accent2-soft); border-color:var(--accent2); }
.section-box { background:var(--inset); border:1px solid var(--deck-border); border-radius:10px; padding:8px 10px; }
.section-hdr { display:flex; align-items:center; justify-content:space-between; cursor:pointer; }
.section-title { font-size:11px; font-weight:800; letter-spacing:0.5px; display:inline-flex; align-items:center; gap:6px; }
.hdr-meta { font-family:ui-monospace,Consolas,monospace; font-size:11px; color:var(--muted); }
.collapse-body { display:none; flex-direction:column; gap:8px; margin-top:8px; }
.collapse-body.open { display:flex; }
.mini-btn, .preset-chip { padding:7px 10px; border-radius:7px; border:1px solid #334155; background:#1c2537; color:#e2e8f0; font-size:12px; font-weight:700; cursor:pointer; }
.preset-chip { flex:1; min-width:44px; font-family:ui-monospace,Consolas,monospace; }
.preset-chip.active { background:#0284c7; border-color:#38bdf8; }
.sl-time-row { display:flex; flex-wrap:wrap; gap:5px; align-items:center; }
.sl-status-line { font-size:11px; color:var(--muted); font-family:ui-monospace,Consolas,monospace; }
.sl-status-line.on { color:#34d399; }
.sec-row { display:grid; grid-template-columns:repeat(3,1fr); gap:6px; }
.sec-btn { min-height:42px; border-radius:9px; border:1px solid var(--deck-border); background:var(--panel2); color:#e2e8f0; font-weight:700; cursor:pointer; }
.pl-list { display:flex; flex-direction:column; gap:5px; max-height:220px; overflow-y:auto; }
.pl-item { display:flex; align-items:center; gap:8px; padding:7px 8px; border-radius:8px; background:#151c2b; border:1px solid #243046; }
.pl-item.playing { border-color:var(--accent); background:var(--accent-soft); }
.pl-info { flex:1; min-width:0; }
.pl-t { font-size:13px; font-weight:700; white-space:nowrap; overflow:hidden; text-overflow:ellipsis; }
.pl-a { font-size:11px; color:var(--muted); }
.pl-btn { padding:7px 10px; border-radius:7px; border:1px solid var(--accent); background:var(--accent-dark); color:#fff; font-weight:800; cursor:pointer; }
</style>
</head>)HTML";

constexpr const char* kWebRemoteHtmlPart2 = R"HTML(
<body>
<div class="topbar">
  <div class="brand"><span class="brand-badge">WD</span><span>WAVEDECK REMOTE</span></div>
  <div>
    <button class="tab-btn active" id="tab-dual" onclick="setView('dual')">Deck 1 + 2</button>
    <button class="tab-btn" id="tab-1" onclick="setView('1')"><span class="dot" id="dot-1"></span>Deck 1</button>
    <button class="tab-btn" id="tab-2" onclick="setView('2')"><span class="dot" id="dot-2"></span>Deck 2</button>
  </div>
  <button class="master-btn" onclick="if(!document.fullscreenElement)document.documentElement.requestFullscreen?.();else document.exitFullscreen?.();">⛶ Vollbild</button>
</div>
<div class="decks-grid" id="decks-grid"></div>
<script>
const openDrawers = { 1:{sl:false,ctrl:false,pl:false}, 2:{sl:false,ctrl:false,pl:false} };
try {
  const saved = JSON.parse(localStorage.getItem('wavedeck_remote_sections') || 'null');
  if (saved) [1,2].forEach(i => ['sl','ctrl','pl'].forEach(k => { if (typeof saved[i]?.[k]==='boolean') openDrawers[i][k]=saved[i][k]; }));
} catch {}
const lastPlSig = { 1:'', 2:'' };

function buildDeckMarkup(id) {
  return `<section class="deck" id="deck-${id}"><div class="deck-stripe"></div><div class="deck-body">
    <div class="deck-header"><div class="deck-title"><span class="dot" id="d${id}-dot"></span>WAVEDECK INSTANZ ${id}</div><span class="status-pill" id="d${id}-pill">Verbinde …</span></div>
    <div class="now-card"><div class="now-top"><div style="min-width:0;flex:1"><div class="now-label">AKTUELLER TITEL</div><div class="now-track" id="d${id}-track">Kein Track geladen</div></div><div class="countdown-box"><div style="font-size:9px;color:#94a3b8;font-weight:800">RESTZEIT</div><div class="countdown-val" id="d${id}-rem">-00:00</div></div></div><div class="prog-wrap"><div class="prog-fill" id="d${id}-prog"></div></div></div>
    <button class="hero-btn btn-play" id="d${id}-play" onclick="cmd(${id},'/api/playpause')"><span id="d${id}-play-txt">▶ PLAY</span><span class="hero-sub" id="d${id}-play-sub">Start / Pause</span></button>
    <div class="section-box">
      <div class="section-hdr" onclick="toggleSection(${id},'sl')">
        <span class="section-title" style="color:#fbbf24"><span class="dot" id="d${id}-sl-dot"></span>☀ PAUSE / SET ENDE <span class="hdr-meta" id="d${id}-sl-meta">4.0s</span></span>
        <button class="mini-btn" id="d${id}-sl-toggle" type="button">Anzeigen ▾</button>
      </div>
      <div class="collapse-body" id="d${id}-sl-body">
        <div class="sl-actions-row">
          <button class="hero-btn btn-sl-start" onclick="cmd(${id},'/api/stagelight/pause-end')"><span>☀ PAUSE ENDE</span><span class="hero-sub">Fade-Out + Set-Start</span></button>
          <button class="hero-btn btn-sl-pause" onclick="cmd(${id},'/api/stagelight/set-end')"><span>🎵 SET ENDE</span><span class="hero-sub">Fade-In + Pause-Licht</span></button>
        </div>
        <div class="sl-time-row"><span style="font-size:11px;font-weight:800;color:#94a3b8;margin-right:4px">Übergang:</span>${[2,3,4,6,8,10].map(s=>`<button class="preset-chip" id="d${id}-slt-${s}" onclick="cmd(${id},'/api/stagelight/transition?seconds=${s}')">${s}s</button>`).join('')}</div>
        <div class="sl-status-line" id="d${id}-sl-status">StageLight: prüfe Verbindung …</div>
      </div>
    </div>
    <div class="section-box">
      <div class="section-hdr" onclick="toggleSection(${id},'ctrl')">
        <span class="section-title" style="color:#38bdf8">🎛 STEUERUNG <span class="hdr-meta" id="d${id}-ctrl-meta">85%</span></span>
        <button class="mini-btn" id="d${id}-ctrl-toggle" type="button">Anzeigen ▾</button>
      </div>
      <div class="collapse-body" id="d${id}-ctrl-body">
        <div class="hero-actions-row">
          <button class="hero-btn btn-xf" onclick="cmd(${id},'/api/crossfade')"><span>↦ ÜBERBLENDEN</span><span class="hero-sub" id="d${id}-xf-sub">4.0 s</span></button>
          <button class="hero-btn btn-fade" onclick="cmd(${id},'/api/fadeout')"><span id="d${id}-fade-txt">↘ FADE OUT</span><span class="hero-sub" id="d${id}-fade-sub">3.0 s</span></button>
          <button class="hero-btn btn-mod" id="d${id}-mod" onclick="cmd(${id},'/api/moderation/toggle')"><span id="d${id}-mod-txt">🎙 MODERATION</span><span class="hero-sub">Normal</span></button>
        </div>
        <div class="sec-row"><button class="sec-btn" onclick="cmd(${id},'/api/prev')">⏮</button><button class="sec-btn" onclick="cmd(${id},'/api/stop')">⏹</button><button class="sec-btn" onclick="cmd(${id},'/api/next')">⏭</button></div>
        <input type="range" min="0" max="100" value="85" id="d${id}-vol" oninput="cmd(${id},'/api/volume?value='+this.value)">
      </div>
    </div>
    <div class="section-box">
      <div class="section-hdr" onclick="toggleSection(${id},'pl')">
        <span class="section-title" style="color:#38bdf8">🎵 PLAYLIST (<span id="d${id}-pl-cnt">0</span>)</span>
        <button class="mini-btn" id="d${id}-pl-toggle" type="button">Anzeigen ▾</button>
      </div>
      <div class="collapse-body" id="d${id}-pl-body"><div class="pl-list" id="d${id}-pl"></div></div>
    </div>
  </div></section>`;
}
document.getElementById('decks-grid').innerHTML = buildDeckMarkup(1) + buildDeckMarkup(2);
function setView(v) {
  document.getElementById('decks-grid').classList.toggle('single', v !== 'dual');
  document.getElementById('deck-1').style.display = (v==='dual'||v==='1') ? '' : 'none';
  document.getElementById('deck-2').style.display = (v==='dual'||v==='2') ? '' : 'none';
  ['dual','1','2'].forEach(k => document.getElementById('tab-'+k).classList.toggle('active', k===v));
}
function applySectionState(id, key) {
  const open = !!openDrawers[id][key];
  document.getElementById(`d${id}-${key}-body`).classList.toggle('open', open);
  document.getElementById(`d${id}-${key}-toggle`).textContent = open ? 'Ausblenden ▴' : 'Anzeigen ▾';
}
function toggleSection(id, key) {
  openDrawers[id][key] = !openDrawers[id][key];
  applySectionState(id, key);
  try { localStorage.setItem('wavedeck_remote_sections', JSON.stringify(openDrawers)); } catch {}
}
[1,2].forEach(i => ['sl','ctrl','pl'].forEach(k => applySectionState(i, k)));
async function cmd(inst, ep) { try { await fetch(`/proxy/${inst}${ep}`, { cache:'no-store' }); } catch {} pollDeck(inst); }
function esc(s) { return String(s??'').replace(/[&<>"']/g, m => ({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[m])); }
function renderDeck(id, s) {
  const on = !!(s && s.connected);
  document.getElementById(`deck-${id}`).classList.toggle('offline', !on);
  document.getElementById(`dot-${id}`).classList.toggle('on', on);
  document.getElementById(`d${id}-dot`).classList.toggle('on', on);
  const pill = document.getElementById(`d${id}-pill`);
  if (!on) { pill.textContent = 'Nicht gestartet'; pill.className = 'status-pill'; return; }
  pill.textContent = s.isFadingOut ? 'FADE OUT' : (s.isPlaying ? 'SPIELT' : 'PAUSIERT');
  pill.className = 'status-pill' + (s.isFadingOut ? ' fading' : (s.isPlaying ? ' playing' : ''));
  document.getElementById(`d${id}-track`).textContent = s.currentDisplay || 'Kein Track geladen';
  document.getElementById(`d${id}-rem`).textContent = s.remainingPreciseDisplay || '-00:00';
  const pct = s.durationSeconds > 0 ? Math.min(100, Math.max(0, (s.positionSeconds / s.durationSeconds) * 100)) : 0;
  document.getElementById(`d${id}-prog`).style.width = pct.toFixed(1) + '%';
  document.getElementById(`d${id}-play`).classList.toggle('playing', !!s.isPlaying);
  document.getElementById(`d${id}-play-txt`).textContent = s.isPlaying ? '⏸ PAUSE' : '▶ PLAY';
  document.getElementById(`d${id}-play-sub`).textContent = `${s.elapsedDisplay} / ${s.totalDisplay}`;
  document.getElementById(`d${id}-xf-sub`).textContent = `${Number(s.crossfadeSeconds||4).toFixed(1)} s`;
  document.getElementById(`d${id}-fade-sub`).textContent = `${Number(s.fadeOutSeconds||3).toFixed(1)} s`;
  document.getElementById(`d${id}-mod`).classList.toggle('active', !!s.isModeration);
  document.getElementById(`d${id}-ctrl-meta`).textContent = s.isModeration ? `🎙 MOD · ${s.volume}%` : `${s.volume}%`;
  const slOn = !!s.stageLightConnected;
  const slSecs = Number(s.stageLightTransitionSeconds || 4.0);
  document.getElementById(`d${id}-sl-dot`).classList.toggle('on', slOn);
  document.getElementById(`d${id}-sl-meta`).textContent = `${slSecs.toFixed(1)}s`;
  const slStatus = document.getElementById(`d${id}-sl-status`);
  slStatus.classList.toggle('on', slOn);
  slStatus.textContent = slOn
    ? `StageLight verbunden · Start: ${s.stageLightSetStartScene||''} · Pause: ${s.stageLightPauseScene||''}`
    : `StageLight offline · Audio-Fade läuft trotzdem (${slSecs.toFixed(1)} s)`;
  [2,3,4,6,8,10].forEach(sec => {
    const chip = document.getElementById(`d${id}-slt-${sec}`);
    if (chip) chip.classList.toggle('active', Math.abs(slSecs - sec) < 0.05);
  });
  const pl = s.playlist || [];
  document.getElementById(`d${id}-pl-cnt`).textContent = pl.length;
  const sig = JSON.stringify(pl);
  if (sig !== lastPlSig[id]) {
    lastPlSig[id] = sig;
    const el = document.getElementById(`d${id}-pl`);
    el.innerHTML = pl.length ? pl.map(t => `<div class="pl-item${t.isPlaying?' playing':''}"><div class="pl-info"><div class="pl-t">${t.number}. ${esc(t.title)}</div><div class="pl-a">${esc(t.artist)} · ${esc(t.durationDisplay)}</div></div><button class="pl-btn" onclick="cmd(${id},'/api/track/play?index=${t.index}')">▶</button></div>`).join('') : '<div style="font-size:12px;color:#64748b">Playlist ist leer.</div>';
  }
}
async function pollDeck(id) {
  try { const r = await fetch(`/proxy/${id}/api/status`, { cache:'no-store' }); renderDeck(id, await r.json()); }
  catch { renderDeck(id, { connected:false }); }
}
async function pollLoop() { await Promise.all([pollDeck(1), pollDeck(2)]); setTimeout(pollLoop, 300); }
pollLoop();
</script>
</body>
</html>)HTML";

juce::StringPairArray parseQueryParams(const juce::String& queryString)
{
    juce::StringPairArray params;
    for (const auto& pair : juce::StringArray::fromTokens(queryString, "&", ""))
    {
        if (pair.isEmpty()) continue;
        const int eq = pair.indexOfChar('=');
        if (eq < 0)
            params.set(juce::URL::removeEscapeChars(pair), {});
        else
            params.set(juce::URL::removeEscapeChars(pair.substring(0, eq)),
                       juce::URL::removeEscapeChars(pair.substring(eq + 1)));
    }
    return params;
}

} // namespace

juce::String RemoteStatusSnapshot::toJsonString() const
{
    auto* obj = new juce::DynamicObject();
    obj->setProperty("instance", instance);
    obj->setProperty("connected", true);
    obj->setProperty("theme", theme);
    obj->setProperty("isPlaying", isPlaying);
    obj->setProperty("isFadingOut", isFadingOut);
    obj->setProperty("isCrossfading", isCrossfading);
    obj->setProperty("isModeration", isModeration);
    obj->setProperty("isMuted", isMuted);
    obj->setProperty("volume", volume);
    obj->setProperty("moderationDuckDb", moderationDuckDb);
    obj->setProperty("fadeOutSeconds", fadeOutSeconds);
    obj->setProperty("crossfadeSeconds", crossfadeSeconds);
    obj->setProperty("crossfadeAuto", crossfadeAuto);
    obj->setProperty("trackEndAction", trackEndAction);
    obj->setProperty("currentTitle", currentTitle);
    obj->setProperty("currentArtist", currentArtist);
    obj->setProperty("currentDisplay", currentDisplay);
    obj->setProperty("positionSeconds", positionSeconds);
    obj->setProperty("durationSeconds", durationSeconds);
    obj->setProperty("elapsedDisplay", elapsedDisplay);
    obj->setProperty("remainingDisplay", remainingDisplay);
    obj->setProperty("remainingPreciseDisplay", remainingPreciseDisplay);
    obj->setProperty("remainingSeconds", remainingSeconds);
    obj->setProperty("totalDisplay", totalDisplay);
    obj->setProperty("nextTitle", nextTitle);
    obj->setProperty("playlistRemainingDisplay", playlistRemainingDisplay);
    obj->setProperty("playlistCount", playlistCount);
    obj->setProperty("stageLightConnected", stageLightConnected);
    obj->setProperty("stageLightTransitionSeconds", stageLightTransitionSeconds);
    obj->setProperty("stageLightSetStartScene", stageLightSetStartScene);
    obj->setProperty("stageLightPauseScene", stageLightPauseScene);
    obj->setProperty("cueCount", static_cast<int>(cues.size()));

    juce::Array<juce::var> cueArr;
    for (const auto& c : cues)
    {
        auto* co = new juce::DynamicObject();
        co->setProperty("id", c.id);
        co->setProperty("name", c.name);
        co->setProperty("timeDisplay", c.timeDisplay);
        co->setProperty("positionSeconds", c.positionSeconds);
        co->setProperty("isActive", c.isActive);
        cueArr.add(juce::var(co));
    }
    obj->setProperty("cues", cueArr);

    juce::Array<juce::var> plArr;
    for (const auto& t : playlist)
    {
        auto* to = new juce::DynamicObject();
        to->setProperty("index", t.index);
        to->setProperty("number", t.number);
        to->setProperty("title", t.title);
        to->setProperty("artist", t.artist);
        to->setProperty("durationDisplay", t.durationDisplay);
        to->setProperty("cueDisplay", t.cueDisplay);
        to->setProperty("isPlaying", t.isPlaying);
        plArr.add(juce::var(to));
    }
    obj->setProperty("playlist", plArr);
    return juce::JSON::toString(juce::var(obj), true);
}

const char* RemoteServer::getWebRemoteHtml()
{
    static const std::string kCombined = std::string(kWebRemoteHtmlPart1) + std::string(kWebRemoteHtmlPart2);
    return kCombined.c_str();
}

RemoteServer::RemoteServer(int instanceNumber, StatusProvider statusProvider, CommandHandler commandHandler)
    : juce::Thread("WaveDeckRemoteServer"),
      instanceNumber_(juce::jmax(1, instanceNumber)),
      port_(kBasePort + juce::jmax(1, instanceNumber)),
      statusProvider_(std::move(statusProvider)),
      commandHandler_(std::move(commandHandler))
{
}

RemoteServer::~RemoteServer()
{
    stop();
}

bool RemoteServer::start(bool allowLan)
{
    stop();
    serverSocket_ = std::make_unique<juce::StreamingSocket>();
    const juce::String bindAddr = allowLan ? "0.0.0.0" : "127.0.0.1";
    if (!serverSocket_->createListener(port_, bindAddr))
    {
        if (allowLan && serverSocket_->createListener(port_, "127.0.0.1"))
        {
            lanBound_.store(false);
        }
        else
        {
            serverSocket_.reset();
            return false;
        }
    }
    else
    {
        lanBound_.store(allowLan);
    }

    running_.store(true);
    startThread();
    return true;
}

void RemoteServer::stop()
{
    running_.store(false);
    if (serverSocket_ != nullptr)
        serverSocket_->close();
    stopThread(1500);
    serverSocket_.reset();
    lanBound_.store(false);
}

void RemoteServer::run()
{
    while (!threadShouldExit() && running_.load() && serverSocket_ != nullptr)
    {
        if (serverSocket_->waitUntilReady(true, 150) <= 0)
            continue;
        std::unique_ptr<juce::StreamingSocket> client(serverSocket_->waitForNextConnection());
        if (client != nullptr)
            handleClient(std::move(client));
    }
}

void RemoteServer::writeHttpResponse(juce::StreamingSocket& client,
                                     int statusCode,
                                     const juce::String& contentType,
                                     const juce::String& body)
{
    const auto bodyUtf8 = body.toRawUTF8();
    const int bodyLen = static_cast<int>(std::strlen(bodyUtf8));
    const juce::String statusText = (statusCode == 200) ? "OK" : (statusCode == 404 ? "Not Found" : "Service Unavailable");
    juce::String header;
    header << "HTTP/1.1 " << statusCode << " " << statusText << "\r\n"
           << "Content-Type: " << contentType << "\r\n"
           << "Content-Length: " << bodyLen << "\r\n"
           << "Access-Control-Allow-Origin: *\r\n"
           << "Cache-Control: no-store\r\n"
           << "Connection: close\r\n\r\n";

    const auto hdrUtf8 = header.toRawUTF8();
    client.write(hdrUtf8, static_cast<int>(std::strlen(hdrUtf8)));
    if (bodyLen > 0)
        client.write(bodyUtf8, bodyLen);
}

void RemoteServer::proxyRequest(juce::StreamingSocket& client, int targetInst, const juce::String& subPathAndQuery)
{
    juce::StreamingSocket upstream;
    const int targetPort = kBasePort + targetInst;
    if (!upstream.connect("127.0.0.1", targetPort, 400))
    {
        writeHttpResponse(client, 503, "application/json; charset=utf-8", "{\"connected\":false}");
        return;
    }

    juce::String req;
    req << "GET " << subPathAndQuery << " HTTP/1.1\r\nHost: 127.0.0.1:" << targetPort << "\r\nConnection: close\r\n\r\n";
    const auto reqUtf8 = req.toRawUTF8();
    upstream.write(reqUtf8, static_cast<int>(std::strlen(reqUtf8)));

    juce::MemoryBlock respData;
    char buf[4096];
    const auto startMs = juce::Time::getMillisecondCounter();
    while (static_cast<int>(juce::Time::getMillisecondCounter() - startMs) < 800)
    {
        const int ready = upstream.waitUntilReady(true, 100);
        if (ready < 0) break;
        if (ready == 0) continue;
        const int n = upstream.read(buf, sizeof(buf), false);
        if (n <= 0) break;
        respData.append(buf, static_cast<size_t>(n));
    }
    upstream.close();

    if (respData.getSize() > 0)
        client.write(respData.getData(), static_cast<int>(respData.getSize()));
    else
        writeHttpResponse(client, 503, "application/json; charset=utf-8", "{\"connected\":false}");
}

void RemoteServer::handleClient(std::unique_ptr<juce::StreamingSocket> client)
{
    char buf[4096];
    if (client->waitUntilReady(true, 300) <= 0)
        return;
    const int n = client->read(buf, sizeof(buf) - 1, false);
    if (n <= 0)
        return;
    buf[n] = '\0';

    const juce::String raw(buf);
    const auto firstLine = raw.upToFirstOccurrenceOf("\r\n", false, false);
    const auto tokens = juce::StringArray::fromTokens(firstLine, " ", "");
    if (tokens.size() < 2)
        return;

    const auto fullTarget = tokens[1];
    const int qIdx = fullTarget.indexOfChar('?');
    const juce::String path = (qIdx >= 0) ? fullTarget.substring(0, qIdx) : fullTarget;
    const juce::String queryStr = (qIdx >= 0) ? fullTarget.substring(qIdx + 1) : juce::String();
    const auto query = parseQueryParams(queryStr);

    if (path == "/" || path == "/index.html")
    {
        writeHttpResponse(*client, 200, "text/html; charset=utf-8", getWebRemoteHtml());
        return;
    }

    if (path.startsWithIgnoreCase("/proxy/"))
    {
        const auto rest = path.substring(7);
        const int slash = rest.indexOfChar('/');
        if (slash > 0)
        {
            const int targetInst = rest.substring(0, slash).getIntValue();
            const juce::String subPath = rest.substring(slash);
            const juce::String subTarget = queryStr.isNotEmpty() ? (subPath + "?" + queryStr) : subPath;
            if (targetInst >= 1 && targetInst <= 9 && targetInst != instanceNumber_)
            {
                proxyRequest(*client, targetInst, subTarget);
                return;
            }
            if (targetInst == instanceNumber_)
            {
                if (subPath.equalsIgnoreCase("/api/status"))
                {
                    writeHttpResponse(*client, 200, "application/json; charset=utf-8", statusProvider_().toJsonString());
                    return;
                }
                if (subPath.startsWithIgnoreCase("/api/"))
                {
                    const auto cmd = subPath.substring(5).trimCharactersAtEnd("/").toLowerCase();
                    const bool ok = commandHandler_(cmd, query);
                    writeHttpResponse(*client, ok ? 200 : 404, "application/json; charset=utf-8",
                                      ok ? "{\"ok\":true}" : "{\"ok\":false}");
                    return;
                }
            }
        }
        writeHttpResponse(*client, 503, "application/json; charset=utf-8", "{\"connected\":false}");
        return;
    }

    if (path.equalsIgnoreCase("/api/status"))
    {
        writeHttpResponse(*client, 200, "application/json; charset=utf-8", statusProvider_().toJsonString());
        return;
    }

    if (path.startsWithIgnoreCase("/api/"))
    {
        const auto cmd = path.substring(5).trimCharactersAtEnd("/").toLowerCase();
        const bool ok = commandHandler_(cmd, query);
        writeHttpResponse(*client, ok ? 200 : 404, "application/json; charset=utf-8",
                          ok ? "{\"ok\":true}" : "{\"ok\":false}");
        return;
    }

    writeHttpResponse(*client, 404, "text/plain; charset=utf-8", "Not Found");
}

} // namespace wavedeck
