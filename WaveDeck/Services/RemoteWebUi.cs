namespace WaveDeck.Services;

/// <summary>
/// Self-contained, zero-dependency, touch-optimized HTML5/CSS3/JS Tablet Web Remote for WaveDeck.
/// Supports Dual-Deck live control (Instanz 1 & 2 side by side), remaining-time countdown warnings,
/// expandable Crossfade & Fade-Out time selectors, Moderation ducking, tappable Cue lists, and Playlist control.
/// </summary>
public static class RemoteWebUi
{
    public const string Html = """
<!DOCTYPE html>
<html lang="de">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1, maximum-scale=1, user-scalable=no, viewport-fit=cover">
<meta name="apple-mobile-web-app-capable" content="yes">
<meta name="apple-mobile-web-app-status-bar-style" content="black-translucent">
<meta name="mobile-web-app-capable" content="yes">
<title>WaveDeck — Tablet Remote</title>
<style>
:root {
  --bg: #0b0f17;
  --panel: #131926;
  --panel2: #192233;
  --inset: #0b0f18;
  --border: #26344a;
  --text: #f1f5f9;
  --muted: #94a3b8;
  --amber: #f59e0b;
  --amber-bright: #fbbf24;
  --red: #f43f5e;
  --green: #10b981;
}
* { box-sizing: border-box; -webkit-tap-highlight-color: transparent; user-select: none; }
html, body {
  margin: 0; padding: 0; width: 100%; min-height: 100%;
  background: var(--bg); color: var(--text);
  font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, sans-serif;
  touch-action: manipulation;
}
.topbar {
  position: sticky; top: 0; z-index: 50;
  display: flex; flex-wrap: wrap; align-items: center; justify-content: space-between; gap: 8px;
  padding: 10px 14px; background: #101622; border-bottom: 1px solid var(--border);
}
.brand { display: flex; align-items: center; gap: 10px; font-weight: 800; letter-spacing: 0.5px; }
.brand-badge {
  background: #0284c7; color: #fff; padding: 4px 8px; border-radius: 6px; font-size: 13px;
}
.view-tabs, .master-actions { display: flex; align-items: center; gap: 6px; flex-wrap: wrap; }
.tab-btn, .master-btn {
  border: 1px solid #334155; background: #1a2335; color: #e2e8f0;
  border-radius: 8px; padding: 8px 12px; font-size: 13px; font-weight: 700; cursor: pointer;
}
.tab-btn.active { background: #0284c7; border-color: #38bdf8; color: #fff; }
.dot { display: inline-block; width: 9px; height: 9px; border-radius: 50%; margin-right: 5px; background: #475569; }
.dot.on { background: #10b981; box-shadow: 0 0 8px #10b981; }

.decks-grid {
  display: grid; gap: 12px; padding: 12px;
  grid-template-columns: repeat(2, minmax(0, 1fr));
}
.decks-grid.single { grid-template-columns: 1fr; max-width: 960px; margin: 0 auto; }
@media (max-width: 860px) {
  .decks-grid { grid-template-columns: 1fr; }
}

.deck {
  --accent: #38bdf8; --accent-dark: #0284c7; --accent-soft: #133554; --accent2: #2dd4bf; --accent2-soft: #113435; --deck-bg: #121824; --deck-border: #243850;
  background: var(--deck-bg); border: 1.5px solid var(--deck-border); border-radius: 14px;
  overflow: hidden; display: flex; flex-direction: column;
}
.deck.offline { opacity: 0.58; }
.deck.neon { box-shadow: 0 0 18px color-mix(in srgb, var(--accent) 32%, transparent), inset 0 0 14px color-mix(in srgb, var(--accent) 10%, transparent); }
.deck-stripe { height: 4px; background: var(--accent); }
.deck.neon .deck-stripe { box-shadow: 0 0 12px var(--accent); }
.deck.neon .countdown-val { text-shadow: 0 0 12px color-mix(in srgb, var(--accent) 65%, transparent); }
.deck.neon .btn-play { box-shadow: 0 0 16px color-mix(in srgb, var(--accent) 45%, transparent); }
.deck-body { padding: 12px; display: flex; flex-direction: column; gap: 10px; }

.deck-header { display: flex; align-items: center; justify-content: space-between; gap: 8px; }
.deck-title { font-size: 14px; font-weight: 800; color: var(--accent); letter-spacing: 0.4px; display: flex; align-items: center; gap: 6px; }
.status-pill {
  font-size: 11px; font-weight: 700; padding: 3px 9px; border-radius: 999px;
  background: #1e293b; color: #94a3b8; border: 1px solid #334155;
}
.status-pill.playing { background: rgba(16,185,129,.2); color: #34d399; border-color: #10b981; }
.status-pill.fading { background: rgba(245,158,11,.25); color: #fbbf24; border-color: #f59e0b; }

/* Broadcast Track + Countdown Card (Hero) */
.now-card {
  background: var(--inset); border: 1.5px solid var(--accent); border-radius: 10px; padding: 10px 12px;
}
.deck.neon .now-card { box-shadow: 0 0 14px color-mix(in srgb, var(--accent) 28%, transparent); }
.now-top { display: flex; align-items: center; justify-content: space-between; gap: 10px; }
.now-meta { min-width: 0; flex: 1; }
.now-label { font-size: 10px; font-weight: 800; color: var(--accent); letter-spacing: 0.6px; }
.now-track { font-size: 17px; font-weight: 700; color: #f8fafc; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; margin-top: 2px; }
.countdown-box {
  background: #0d1320; border: 1.5px solid var(--deck-border); border-radius: 9px;
  padding: 6px 12px; text-align: right; min-width: 118px;
}
.countdown-box.warn { border-color: #f59e0b; background: #2c1c06; }
.countdown-box.crit { border-color: #f43f5e; background: #3b0d19; animation: pulseCrit 0.9s infinite alternate; }
@keyframes pulseCrit { from { box-shadow: 0 0 0 rgba(244,63,94,0); } to { box-shadow: 0 0 14px rgba(244,63,94,.7); } }
.countdown-lbl { font-size: 9px; font-weight: 800; color: var(--muted); }
.countdown-val { font-family: ui-monospace, Consolas, monospace; font-size: 26px; font-weight: 800; color: var(--accent); line-height: 1.1; }
.countdown-box.warn .countdown-val { color: #fbbf24; }
.countdown-box.crit .countdown-val { color: #fb7185; }

.prog-wrap { height: 6px; background: #1e293b; border-radius: 99px; overflow: hidden; margin-top: 8px; }
.prog-fill { height: 100%; width: 0%; background: var(--accent); transition: width 0.2s linear; }

.upnext-row {
  display: flex; justify-content: space-between; align-items: center; gap: 8px;
  margin-top: 8px; padding-top: 8px; border-top: 1px solid #1e293b; font-size: 12.5px;
}
.upnext-title { color: #cbd5e1; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; flex: 1; }
.upnext-tag { color: var(--accent2); font-weight: 800; font-size: 11px; margin-right: 4px; }
.pl-rem { font-family: ui-monospace, Consolas, monospace; color: var(--muted); font-size: 12px; white-space: nowrap; }

/* GIANT HERO LIVE BUTTONS */
.hero-play-row { display: grid; grid-template-columns: 1fr; }
.hero-actions-row { display: grid; grid-template-columns: repeat(3, minmax(0, 1fr)); gap: 7px; align-items: stretch; }
.action-col { display: flex; flex-direction: column; gap: 4px; min-width: 0; }
.hero-btn {
  min-height: 62px; border-radius: 12px; border: 2px solid var(--deck-border);
  background: var(--panel2); color: #f8fafc; font-weight: 800; font-size: 14px;
  padding: 6px 4px; text-align: center;
  display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 2px;
  cursor: pointer; transition: transform 0.06s ease, filter 0.1s;
}
.hero-btn:active { transform: scale(0.97); filter: brightness(1.18); }
.hero-sub { font-size: 11px; font-weight: 600; opacity: 0.85; font-family: ui-monospace, Consolas, monospace; }

.sl-actions-row { display: grid; grid-template-columns: repeat(2, minmax(0, 1fr)); gap: 8px; }
.btn-sl-start {
  min-height: 68px; font-size: 15px; letter-spacing: 0.3px;
  background: #3b2510; border-color: #f59e0b; color: #fef3c7;
}
.btn-sl-start .hero-sub { color: #fcd34d; }
.btn-sl-pause {
  min-height: 68px; font-size: 15px; letter-spacing: 0.3px;
  background: #102c3d; border-color: #38bdf8; color: #e0f2fe;
}
.btn-sl-pause .hero-sub { color: #7dd3fc; }
.sl-time-row { display: flex; flex-wrap: wrap; gap: 5px; align-items: center; }
.sl-status-line { font-size: 11px; color: var(--muted); font-family: ui-monospace, Consolas, monospace; }
.sl-status-line.on { color: #34d399; }

.btn-play {
  min-height: 76px; font-size: 21px; letter-spacing: 0.6px;
  background: var(--accent-dark); border-color: var(--accent);
}
.btn-play .hero-sub { font-size: 12px; }
.btn-play.playing { background: #059669; border-color: #34d399; box-shadow: 0 0 16px rgba(16,185,129,.4); }
.btn-xf { background: var(--accent-soft); border-color: var(--accent); flex: 1; }
.btn-fade { background: var(--accent2-soft); border-color: var(--accent2); color: #f8fafc; flex: 1; }
.btn-fade.active { background: var(--accent2); color: #0b0f17; }
.btn-mod { background: #1e2636; border-color: #475569; height: 100%; }
.btn-mod.active { background: var(--accent2-soft); border-color: var(--accent2); color: #fff; box-shadow: 0 0 14px color-mix(in srgb, var(--accent2) 45%, transparent); }

.time-btn {
  min-height: 30px; border-radius: 8px; border: 1px solid var(--deck-border);
  background: var(--inset); color: #cbd5e1; font-weight: 700; font-size: 12px;
  font-family: ui-monospace, Consolas, monospace; cursor: pointer;
  display: flex; align-items: center; justify-content: center; gap: 4px; padding: 2px 6px;
}
.time-btn:active { transform: scale(0.97); }
.time-drawer {
  display: none; background: var(--inset); border: 1px solid var(--deck-border);
  border-radius: 10px; padding: 8px; gap: 6px; flex-wrap: wrap; align-items: center;
}
.time-drawer.open { display: flex; }
.preset-chip {
  flex: 1; min-width: 44px; padding: 10px 6px; border-radius: 8px;
  border: 1px solid #334155; background: #1c2537; color: #f1f5f9;
  font-family: ui-monospace, Consolas, monospace; font-weight: 700; font-size: 13px; cursor: pointer;
}
.preset-chip.active { background: var(--accent-dark); border-color: var(--accent); }

/* Secondary Transport & Track-End */
.sec-row { display: grid; grid-template-columns: repeat(3, 1fr) 1.8fr; gap: 6px; }
.sec-btn {
  min-height: 44px; border-radius: 9px; border: 1px solid var(--deck-border);
  background: var(--panel2); color: #e2e8f0; font-size: 14px; font-weight: 700; cursor: pointer;
}
.sec-btn:active { transform: scale(0.96); }
.end-select {
  min-height: 44px; border-radius: 9px; border: 1px solid var(--deck-border);
  background: var(--inset); color: #f1f5f9; font-size: 12.5px; font-weight: 700; padding: 0 8px; width: 100%;
}

/* Volume Slider */
.sliders-box {
  background: var(--inset); border: 1px solid var(--deck-border); border-radius: 10px;
  padding: 8px 12px; display: grid; grid-template-columns: 1fr; gap: 6px;
}
.slider-item label { display: flex; justify-content: space-between; font-size: 11px; font-weight: 700; color: var(--muted); margin-bottom: 4px; }
.slider-item label span { color: var(--accent); font-family: ui-monospace, Consolas, monospace; }
input[type=range] { width: 100%; height: 28px; accent-color: var(--accent); cursor: pointer; }

/* Collapsible Sections (Steuerung, Cue-Liste, Playlist) */
.section-box {
  background: var(--inset); border: 1px solid var(--deck-border); border-radius: 10px; padding: 8px 10px;
}
.section-hdr { display: flex; align-items: center; justify-content: space-between; gap: 6px; flex-wrap: wrap; }
.section-hdr.clickable { cursor: pointer; }
.section-title { font-size: 11px; font-weight: 800; color: var(--accent2); letter-spacing: 0.5px; display: inline-flex; align-items: center; gap: 6px; }
.hdr-meta { font-family: ui-monospace, Consolas, monospace; font-size: 11px; font-weight: 700; color: var(--muted); }
.hdr-meta.mod-on { color: var(--accent2); }
.collapse-body { display: none; flex-direction: column; gap: 8px; margin-top: 8px; }
.collapse-body.open { display: flex; }
.cue-nav { display: flex; gap: 5px; flex-wrap: wrap; }
.mini-btn {
  padding: 7px 10px; border-radius: 7px; border: 1px solid #334155; background: #1c2537;
  color: #e2e8f0; font-size: 12px; font-weight: 700; cursor: pointer;
}
.mini-btn.amber { border-color: var(--accent2); background: var(--accent2-soft); color: #f8fafc; }
.mini-btn:active { transform: scale(0.96); }

.cue-list { display: flex; flex-wrap: wrap; gap: 6px; max-height: 150px; overflow-y: auto; }
.cue-chip {
  padding: 9px 12px; border-radius: 9px; border: 1.5px solid var(--accent2); background: var(--accent2-soft);
  color: #f8fafc; font-size: 13px; font-weight: 700; cursor: pointer;
  display: inline-flex; align-items: center; gap: 7px;
}
.cue-chip.active { background: var(--accent2); border-color: #ffffff; color: #0b0f17; }
.cue-chip .ctime { font-family: ui-monospace, Consolas, monospace; font-size: 12px; opacity: 0.9; }
.empty-hint { font-size: 12px; color: #64748b; padding: 4px 2px; }

/* Playlist Accordion */
.pl-list { display: flex; flex-direction: column; gap: 5px; max-height: 220px; overflow-y: auto; }
.pl-item {
  display: flex; align-items: center; gap: 8px; padding: 7px 8px;
  border-radius: 8px; background: #151c2b; border: 1px solid #243046;
}
.pl-item.playing { border-color: var(--accent); background: var(--accent-soft); }
.pl-info { flex: 1; min-width: 0; }
.pl-t { font-size: 13px; font-weight: 700; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.pl-a { font-size: 11px; color: var(--muted); white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.pl-act { display: flex; gap: 5px; }
.pl-btn { padding: 7px 10px; border-radius: 7px; border: 1px solid var(--accent); background: var(--accent-dark); color: #fff; font-weight: 800; font-size: 12px; cursor: pointer; }
.pl-btn.xf { background: var(--accent-soft); color: var(--accent); }
</style>
</head>
<body>
<div class="topbar">
  <div class="brand">
    <span class="brand-badge">WD</span>
    <span>WAVEDECK REMOTE</span>
  </div>
  <div class="view-tabs">
    <button class="tab-btn active" id="tab-dual" onclick="setView('dual')">Deck 1 + 2</button>
    <button class="tab-btn" id="tab-1" onclick="setView('1')"><span class="dot" id="dot-1"></span>Deck 1</button>
    <button class="tab-btn" id="tab-2" onclick="setView('2')"><span class="dot" id="dot-2"></span>Deck 2</button>
  </div>
  <div class="master-actions">
    <button class="master-btn" onclick="toggleFullscreen()">⛶ Vollbild</button>
  </div>
</div>

<div class="decks-grid" id="decks-grid"></div>

<script>
const THEME_MAP = {
  Cyan:        { accent:'#38bdf8', dark:'#0284c7', soft:'#143858', accent2:'#2dd4bf', soft2:'#113435', bg:'#111826', border:'#253a54', glow:false },
  Emerald:     { accent:'#34d399', dark:'#059669', soft:'#0f4032', accent2:'#a3e635', soft2:'#20350d', bg:'#0f1e1b', border:'#204a3e', glow:false },
  Amber:       { accent:'#fbbf24', dark:'#d97706', soft:'#4a2e0e', accent2:'#fb923c', soft2:'#3d200d', bg:'#1d1610', border:'#523a1e', glow:false },
  Crimson:     { accent:'#fb7185', dark:'#e11d48', soft:'#52162a', accent2:'#f472b6', soft2:'#44132e', bg:'#1e1217', border:'#582636', glow:false },
  Violet:      { accent:'#c084fc', dark:'#9333ea', soft:'#3a1c5e', accent2:'#38bdf8', soft2:'#122d44', bg:'#181326', border:'#423062', glow:false },
  Cobalt:      { accent:'#cbd5e1', dark:'#475569', soft:'#333d4d', accent2:'#60a5fa', soft2:'#182a45', bg:'#181b22', border:'#474f5e', glow:false },
  NeonCyan:    { accent:'#00f5ff', dark:'#0099b8', soft:'#073445', accent2:'#7b61ff', soft2:'#1c1545', bg:'#0a0f1c', border:'#00b8d4', glow:true },
  NeonMagenta: { accent:'#ff2ef5', dark:'#c000b8', soft:'#3b0a3e', accent2:'#00e5ff', soft2:'#08313d', bg:'#140a1c', border:'#d61fcf', glow:true },
  NeonLime:    { accent:'#39ff14', dark:'#16a310', soft:'#0c380e', accent2:'#00ffc8', soft2:'#07362e', bg:'#0a140d', border:'#22c51b', glow:true },
  NeonOrange:  { accent:'#ff8800', dark:'#c85000', soft:'#3f1c05', accent2:'#ffe600', soft2:'#3a3405', bg:'#180e08', border:'#e66a00', glow:true },
  NeonViolet:  { accent:'#bf40ff', dark:'#7e22ce', soft:'#2d0e4a', accent2:'#ff3cac', soft2:'#3d0f2b', bg:'#100a1d', border:'#9d35e8', glow:true },
  NeonRed:     { accent:'#ff1e4d', dark:'#b90028', soft:'#420816', accent2:'#ff7a00', soft2:'#3d1c05', bg:'#190a0e', border:'#d9143e', glow:true }
};

let currentView = 'dual';
const stateCache = { 1: null, 2: null };
const openDrawers = {
  1: { cf:false, fo:false, sl:false, ctrl:false, cue:false, pl:false },
  2: { cf:false, fo:false, sl:false, ctrl:false, cue:false, pl:false }
};
try {
  const saved = JSON.parse(localStorage.getItem('wavedeck_remote_sections') || 'null');
  if (saved) {
    [1,2].forEach(i => ['sl','ctrl','cue','pl'].forEach(k => { if (typeof saved[i]?.[k] === 'boolean') openDrawers[i][k] = saved[i][k]; }));
  }
} catch {}
const draggingSlider = { 1: { vol:false }, 2: { vol:false } };
const lastCueSig = { 1: '', 2: '' };
const lastPlSig = { 1: '', 2: '' };

function buildDeckMarkup(id) {
  return `
  <section class="deck" id="deck-${id}">
    <div class="deck-stripe"></div>
    <div class="deck-body">
      <div class="deck-header">
        <div class="deck-title"><span class="dot" id="d${id}-dot"></span>WAVEDECK INSTANZ ${id}</div>
        <span class="status-pill" id="d${id}-pill">Verbinde …</span>
      </div>

      <div class="now-card">
        <div class="now-top">
          <div class="now-meta">
            <div class="now-label">AKTUELLER TITEL</div>
            <div class="now-track" id="d${id}-track">Kein Track geladen</div>
          </div>
          <div class="countdown-box" id="d${id}-cdbox">
            <div class="countdown-lbl">RESTZEIT</div>
            <div class="countdown-val" id="d${id}-rem">-00:00</div>
          </div>
        </div>
        <div class="prog-wrap"><div class="prog-fill" id="d${id}-prog"></div></div>
        <div class="upnext-row">
          <div class="upnext-title"><span class="upnext-tag">NÄCHSTER:</span><span id="d${id}-next">—</span></div>
          <div class="pl-rem">Playlist-Rest: <strong id="d${id}-plrem">00:00</strong></div>
        </div>
      </div>

      <div class="hero-play-row">
        <button class="hero-btn btn-play" id="d${id}-play" onclick="cmd(${id},'/api/playpause')">
          <span id="d${id}-play-txt">▶ PLAY</span>
          <span class="hero-sub" id="d${id}-play-sub">Start / Pause</span>
        </button>
      </div>

      <div class="section-box">
        <div class="section-hdr clickable" onclick="toggleSection(${id},'sl')">
          <span class="section-title" style="color:#fbbf24"><span class="dot" id="d${id}-sl-dot"></span>☀ PAUSE / SET ENDE <span class="hdr-meta" id="d${id}-sl-meta">4.0s</span></span>
          <button class="mini-btn" id="d${id}-sl-toggle" type="button">Anzeigen ▾</button>
        </div>
        <div class="collapse-body" id="d${id}-sl-body">
          <div class="sl-actions-row">
            <button class="hero-btn btn-sl-start" onclick="cmd(${id},'/api/stagelight/pause-end')">
              <span>☀ PAUSE ENDE</span>
              <span class="hero-sub" id="d${id}-sl-start-sub">Fade-Out + Set-Start</span>
            </button>
            <button class="hero-btn btn-sl-pause" onclick="cmd(${id},'/api/stagelight/set-end')">
              <span>🎵 SET ENDE</span>
              <span class="hero-sub" id="d${id}-sl-pause-sub">Fade-In + Pause-Licht</span>
            </button>
          </div>
          <div class="sl-time-row">
            <span style="font-size:11px;font-weight:800;color:#94a3b8;margin-right:4px">Übergang:</span>
            ${[2,3,4,6,8,10].map(s=>`<button class="preset-chip" id="d${id}-slt-${s}" onclick="cmd(${id},'/api/stagelight/transition?seconds=${s}')">${s}s</button>`).join('')}
          </div>
          <div class="sl-status-line" id="d${id}-sl-status">StageLight: prüfe Verbindung …</div>
        </div>
      </div>

      <div class="section-box">
        <div class="section-hdr clickable" onclick="toggleSection(${id},'ctrl')">
          <span class="section-title" style="color:var(--accent)">🎛 STEUERUNG <span class="hdr-meta" id="d${id}-ctrl-meta">85%</span></span>
          <button class="mini-btn" id="d${id}-ctrl-toggle" type="button">Anzeigen ▾</button>
        </div>
        <div class="collapse-body" id="d${id}-ctrl-body">
          <div class="hero-actions-row">
            <div class="action-col">
              <button class="hero-btn btn-xf" onclick="cmd(${id},'/api/crossfade')">
                <span>↦ ÜBERBLENDEN</span>
                <span class="hero-sub" id="d${id}-xf-sub">4.0 s</span>
              </button>
              <button class="time-btn" onclick="toggleDrawer(${id},'cf')">
                <span>⏱</span><span id="d${id}-cf-btn">4.0s ▾</span>
              </button>
            </div>

            <div class="action-col">
              <button class="hero-btn btn-fade" id="d${id}-fade" onclick="cmd(${id},'/api/fadeout')">
                <span id="d${id}-fade-txt">↘ FADE OUT</span>
                <span class="hero-sub" id="d${id}-fade-sub">3.0 s</span>
              </button>
              <button class="time-btn" onclick="toggleDrawer(${id},'fo')">
                <span>⏱</span><span id="d${id}-fo-btn">3.0s ▾</span>
              </button>
            </div>

            <button class="hero-btn btn-mod" id="d${id}-mod" onclick="cmd(${id},'/api/moderation/toggle')">
              <span id="d${id}-mod-txt">🎙 MODERATION</span>
              <span class="hero-sub" id="d${id}-mod-sub">Normal</span>
            </button>
          </div>

          <div class="time-drawer" id="d${id}-drawer-cf">
            <span style="font-size:11px;font-weight:800;color:var(--accent);width:100%">Crossfade-Zeit wählen:</span>
            ${[1,2,3,4,6,8,10].map(s=>`<button class="preset-chip" onclick="setCfTime(${id},${s})">${s}s</button>`).join('')}
          </div>

          <div class="time-drawer" id="d${id}-drawer-fo">
            <span style="font-size:11px;font-weight:800;color:#fbbf24;width:100%">Fade-Out-Zeit wählen:</span>
            ${[1,2,3,5,8,12,15].map(s=>`<button class="preset-chip" onclick="setFoTime(${id},${s})">${s}s</button>`).join('')}
          </div>

          <div class="sec-row">
            <button class="sec-btn" onclick="cmd(${id},'/api/prev')" title="Vorheriger Titel">⏮</button>
            <button class="sec-btn" onclick="cmd(${id},'/api/stop')" title="Stopp">⏹</button>
            <button class="sec-btn" onclick="cmd(${id},'/api/next')" title="Nächster Titel">⏭</button>
            <select class="end-select" id="d${id}-end" onchange="cmd(${id},'/api/trackend?mode='+this.value)">
              <option value="0">▶ Auto-Weiter</option>
              <option value="1">⏹ Ende: Stopp</option>
              <option value="2">⏭ Ende: Pause</option>
            </select>
          </div>

          <div class="sliders-box">
            <div class="slider-item">
              <label>LAUTSTÄRKE <span id="d${id}-vol-val">85%</span></label>
              <input type="range" min="0" max="100" value="85" id="d${id}-vol"
                     onpointerdown="draggingSlider[${id}].vol=true"
                     onpointerup="draggingSlider[${id}].vol=false"
                     ontouchstart="draggingSlider[${id}].vol=true"
                     ontouchend="draggingSlider[${id}].vol=false"
                     oninput="onVolInput(${id},this.value)">
            </div>
          </div>
        </div>
      </div>

      <div class="section-box">
        <div class="section-hdr clickable" onclick="toggleSection(${id},'cue')">
          <span class="section-title">⚑ CUE-LISTE (<span id="d${id}-cue-cnt">0</span>) <span class="hdr-meta" id="d${id}-cue-meta"></span></span>
          <button class="mini-btn" id="d${id}-cue-toggle" type="button">Anzeigen ▾</button>
        </div>
        <div class="collapse-body" id="d${id}-cue-body">
          <div class="cue-nav">
            <button class="mini-btn" onclick="cmd(${id},'/api/cue/prev')">◀ Vorh.</button>
            <button class="mini-btn" onclick="cmd(${id},'/api/cue/next')">Nächst. ▶</button>
            <button class="mini-btn" onclick="cmd(${id},'/api/cue/start')">⏮ Start</button>
            <button class="mini-btn amber" onclick="cmd(${id},'/api/cue/add')">+ Cue</button>
          </div>
          <div class="cue-list" id="d${id}-cues"><span class="empty-hint">Keine Cues für diesen Track gesetzt.</span></div>
        </div>
      </div>

      <div class="section-box">
        <div class="section-hdr clickable" onclick="toggleSection(${id},'pl')">
          <span class="section-title" style="color:var(--accent)">🎵 PLAYLIST (<span id="d${id}-pl-cnt">0</span>)</span>
          <button class="mini-btn" id="d${id}-pl-toggle" type="button">Anzeigen ▾</button>
        </div>
        <div class="collapse-body" id="d${id}-pl-body">
          <div class="pl-list" id="d${id}-pl"></div>
        </div>
      </div>
    </div>
  </section>`;
}

document.getElementById('decks-grid').innerHTML = buildDeckMarkup(1) + buildDeckMarkup(2);

function setView(v) {
  currentView = v;
  const grid = document.getElementById('decks-grid');
  grid.classList.toggle('single', v !== 'dual');
  document.getElementById('deck-1').style.display = (v === 'dual' || v === '1') ? '' : 'none';
  document.getElementById('deck-2').style.display = (v === 'dual' || v === '2') ? '' : 'none';
  ['dual','1','2'].forEach(k => document.getElementById('tab-'+k).classList.toggle('active', k === v));
}

function toggleDrawer(id, which) {
  openDrawers[id][which] = !openDrawers[id][which];
  document.getElementById(`d${id}-drawer-${which}`).classList.toggle('open', openDrawers[id][which]);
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

[1,2].forEach(i => ['sl','ctrl','cue','pl'].forEach(k => applySectionState(i, k)));

function toggleFullscreen() {
  if (!document.fullscreenElement) document.documentElement.requestFullscreen?.();
  else document.exitFullscreen?.();
}

async function cmd(inst, endpoint) {
  try { await fetch(`/proxy/${inst}${endpoint}`, { cache: 'no-store' }); } catch {}
  pollDeck(inst);
}

function setCfTime(id, secs) {
  cmd(id, `/api/crossfade-time?seconds=${secs}`);
  toggleDrawer(id, 'cf');
}

function setFoTime(id, secs) {
  cmd(id, `/api/fadeout-time?seconds=${secs}`);
  toggleDrawer(id, 'fo');
}

let volTimers = { 1: null, 2: null };
function onVolInput(id, val) {
  document.getElementById(`d${id}-vol-val`).textContent = val + '%';
  clearTimeout(volTimers[id]);
  volTimers[id] = setTimeout(() => cmd(id, `/api/volume?value=${val}`), 45);
}

function applyDeckTheme(id, themeKey) {
  const t = THEME_MAP[themeKey] || (id === 2 ? THEME_MAP.Emerald : THEME_MAP.Cyan);
  const el = document.getElementById(`deck-${id}`);
  el.classList.toggle('neon', !!t.glow);
  el.style.setProperty('--accent', t.accent);
  el.style.setProperty('--accent-dark', t.dark);
  el.style.setProperty('--accent-soft', t.soft);
  el.style.setProperty('--accent2', t.accent2);
  el.style.setProperty('--accent2-soft', t.soft2);
  el.style.setProperty('--deck-bg', t.bg);
  el.style.setProperty('--deck-border', t.border);
}

function esc(s) {
  return String(s ?? '').replace(/[&<>"']/g, m => ({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[m]));
}

function renderDeck(id, s) {
  const deckEl = document.getElementById(`deck-${id}`);
  const online = !!(s && s.connected);
  deckEl.classList.toggle('offline', !online);
  document.getElementById(`dot-${id}`).classList.toggle('on', online);
  document.getElementById(`d${id}-dot`).classList.toggle('on', online);

  const pill = document.getElementById(`d${id}-pill`);
  if (!online) {
    pill.textContent = 'Nicht gestartet';
    pill.className = 'status-pill';
    applyDeckTheme(id, id === 2 ? 'Emerald' : 'Cyan');
    return;
  }

  applyDeckTheme(id, s.theme);
  pill.textContent = s.isFadingOut ? 'FADE OUT' : (s.isPlaying ? 'SPIELT' : 'PAUSIERT');
  pill.className = 'status-pill' + (s.isFadingOut ? ' fading' : (s.isPlaying ? ' playing' : ''));

  document.getElementById(`d${id}-track`).textContent = s.currentDisplay || 'Kein Track geladen';
  document.getElementById(`d${id}-rem`).textContent = s.remainingPreciseDisplay || s.remainingDisplay || '-00:00';

  const cdBox = document.getElementById(`d${id}-cdbox`);
  cdBox.classList.toggle('warn', s.isPlaying && s.remainingSeconds > 10 && s.remainingSeconds <= 20);
  cdBox.classList.toggle('crit', s.isPlaying && s.remainingSeconds > 0 && s.remainingSeconds <= 10);

  const pct = s.durationSeconds > 0 ? Math.min(100, Math.max(0, (s.positionSeconds / s.durationSeconds) * 100)) : 0;
  document.getElementById(`d${id}-prog`).style.width = pct.toFixed(1) + '%';

  document.getElementById(`d${id}-next`).textContent = s.nextTitle || '—';
  document.getElementById(`d${id}-plrem`).textContent = s.playlistRemainingDisplay || '00:00';

  const playBtn = document.getElementById(`d${id}-play`);
  playBtn.classList.toggle('playing', !!s.isPlaying);
  document.getElementById(`d${id}-play-txt`).textContent = s.isPlaying ? '⏸ PAUSE' : '▶ PLAY';
  document.getElementById(`d${id}-play-sub`).textContent = `${s.elapsedDisplay} / ${s.totalDisplay}`;

  document.getElementById(`d${id}-xf-sub`).textContent = `${s.crossfadeSeconds.toFixed(1)} s${s.crossfadeAuto ? ' · Auto' : ''}`;
  document.getElementById(`d${id}-cf-btn`).textContent = `${s.crossfadeSeconds.toFixed(1)}s ▾`;

  const fadeBtn = document.getElementById(`d${id}-fade`);
  fadeBtn.classList.toggle('active', !!s.isFadingOut);
  document.getElementById(`d${id}-fade-txt`).textContent = s.isFadingOut ? '↘ FADING …' : '↘ FADE OUT';
  document.getElementById(`d${id}-fade-sub`).textContent = `${s.fadeOutSeconds.toFixed(1)} s`;
  document.getElementById(`d${id}-fo-btn`).textContent = `${s.fadeOutSeconds.toFixed(1)}s ▾`;

  const modBtn = document.getElementById(`d${id}-mod`);
  modBtn.classList.toggle('active', !!s.isModeration);
  document.getElementById(`d${id}-mod-txt`).textContent = s.isModeration ? '🎙 REDUZIERT' : '🎙 MODERATION';
  document.getElementById(`d${id}-mod-sub`).textContent = s.isModeration ? `Aktiv (${s.moderationDuckDb} dB)` : `Normal (→ ${s.moderationDuckDb} dB)`;

  const endMap = { AutoPlayNext: '0', StopAtEnd: '1', LoadNextPaused: '2' };
  const endSel = document.getElementById(`d${id}-end`);
  if (document.activeElement !== endSel) endSel.value = endMap[s.trackEndAction] ?? '0';

  if (!draggingSlider[id].vol) {
    document.getElementById(`d${id}-vol`).value = s.volume;
    document.getElementById(`d${id}-vol-val`).textContent = s.volume + '%';
  }

  // Cue list (only rebuild DOM when cues changed!)
  const cues = s.cues || [];
  document.getElementById(`d${id}-cue-cnt`).textContent = cues.length;
  const cueSig = JSON.stringify(cues);
  if (cueSig !== lastCueSig[id]) {
    lastCueSig[id] = cueSig;
    const el = document.getElementById(`d${id}-cues`);
    if (cues.length === 0) {
      el.innerHTML = '<span class="empty-hint">Keine Cues gesetzt — tippe auf „+ Cue“ oder setze sie in WaveDeck.</span>';
    } else {
      el.innerHTML = cues.map(c =>
        `<button class="cue-chip${c.isActive ? ' active' : ''}" onclick="cmd(${id},'/api/cue/jump?id=${encodeURIComponent(c.id)}')">
          <span>⚑ ${esc(c.name)}</span><span class="ctime">${esc(c.timeDisplay)}</span>
        </button>`).join('');
    }
  }

  // Playlist items (only rebuild DOM when playlist changed!)
  const pl = s.playlist || [];
  document.getElementById(`d${id}-pl-cnt`).textContent = pl.length;
  const plSig = JSON.stringify(pl);
  if (plSig !== lastPlSig[id]) {
    lastPlSig[id] = plSig;
    const plEl = document.getElementById(`d${id}-pl`);
    if (pl.length === 0) {
      plEl.innerHTML = '<span class="empty-hint">Playlist ist leer.</span>';
    } else {
      plEl.innerHTML = pl.map(t =>
        `<div class="pl-item${t.isPlaying ? ' playing' : ''}">
          <div class="pl-info">
            <div class="pl-t">${t.number}. ${esc(t.title)}</div>
            <div class="pl-a">${esc(t.artist)} · ${esc(t.durationDisplay)}${t.cueDisplay !== '00:00.0' ? ' · ⚑ ' + esc(t.cueDisplay) : ''}</div>
          </div>
          <div class="pl-act">
            <button class="pl-btn" onclick="cmd(${id},'/api/track/play?index=${t.index}')" title="Sofort abspielen">▶</button>
            <button class="pl-btn xf" onclick="cmd(${id},'/api/track/crossfade?index=${t.index}')" title="Mit Crossfade starten">↦</button>
          </div>
        </div>`).join('');
    }
  }

  const ctrlMeta = document.getElementById(`d${id}-ctrl-meta`);
  ctrlMeta.textContent = s.isModeration ? `🎙 MOD · ${s.volume}%` : `${s.volume}%`;
  ctrlMeta.classList.toggle('mod-on', !!s.isModeration);

  const cueMeta = document.getElementById(`d${id}-cue-meta`);
  cueMeta.textContent = (s.cueCount > 0 && s.activeCueName && s.activeCueName !== '—') ? `· ${s.activeCueName}` : '';

  const slOn = !!s.stageLightConnected;
  const slSecs = Number(s.stageLightTransitionSeconds || 4.0);
  document.getElementById(`d${id}-sl-dot`).classList.toggle('on', slOn);
  document.getElementById(`d${id}-sl-meta`).textContent = `${slSecs.toFixed(1)}s`;
  const slStatus = document.getElementById(`d${id}-sl-status`);
  slStatus.classList.toggle('on', slOn);
  const startScene = s.stageLightSetStartScene || 'dmxc3_21_song_setstart';
  const pauseScene = s.stageLightPauseScene || 'dmxc3_20_song_setpause';
  slStatus.textContent = slOn
    ? `StageLight verbunden · Start: ${startScene} · Pause: ${pauseScene}`
    : `StageLight offline · Audio-Fade läuft trotzdem (${slSecs.toFixed(1)} s)`;
  [2,3,4,6,8,10].forEach(sec => {
    const chip = document.getElementById(`d${id}-slt-${sec}`);
    if (chip) chip.classList.toggle('active', Math.abs(slSecs - sec) < 0.05);
  });
}

async function pollDeck(id) {
  try {
    const res = await fetch(`/proxy/${id}/api/status`, { cache: 'no-store' });
    const data = await res.json();
    stateCache[id] = data;
    renderDeck(id, data);
  } catch {
    stateCache[id] = { connected: false };
    renderDeck(id, stateCache[id]);
  }
}

async function pollLoop() {
  await Promise.all([pollDeck(1), pollDeck(2)]);
  setTimeout(pollLoop, 280);
}
pollLoop();
</script>
</body>
</html>
""";
}
