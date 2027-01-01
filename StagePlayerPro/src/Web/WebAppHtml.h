#pragma once

#include <string>

namespace stage
{

inline const char* getStageWebAppHtml()
{
    static const std::string html =
        std::string(R"STAGEHTML(<!DOCTYPE html>
<html lang="de">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0, maximum-scale=1.0, user-scalable=no">
<meta name="apple-mobile-web-app-capable" content="yes">
<meta name="apple-mobile-web-app-status-bar-style" content="black-translucent">
<title>StagePlayer Remote</title>
<style>
  :root {
    --bg: #0b0f17;
    --panel: #131b27;
    --card: #1b2535;
    --border: #2c3a4f;
    --text: #f1f5f9;
    --muted: #94a3b8;
    --cyan: #38bdf8;
    --green: #10b981;
    --red: #ef4444;
    --amber: #f59e0b;
    --yellow: #eab308;
  }
  * { box-sizing: border-box; -webkit-tap-highlight-color: transparent; user-select: none; }
  input { user-select: text; -webkit-user-select: text; }
  html, body {
    margin: 0; padding: 0; width: 100%; height: 100%;
    background: #070b12; color: var(--text);
    font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, sans-serif;
    touch-action: manipulation; overflow: hidden; overscroll-behavior: none;
  }
  .shell {
    max-width: 1280px; height: 100%; height: 100dvh; margin: 0 auto; padding: 10px;
    display: flex; flex-direction: column; gap: 10px; overflow: hidden;
  }

  /* Kopfzeile mit Status-LEDs (fixiert oben) */
  .topbar {
    flex-shrink: 0;
    display: flex; flex-wrap: wrap; align-items: center; justify-content: space-between;
    gap: 8px; background: var(--panel); border: 1px solid var(--border);
    border-radius: 10px; padding: 7px 12px;
  }
  .brand { font-weight: 800; font-size: 1.02rem; letter-spacing: 0.06em; display: flex; align-items: center; gap: 8px; }
  .pill-row { display: flex; flex-wrap: wrap; align-items: center; gap: 6px; }
  .pill {
    display: inline-flex; align-items: center; gap: 6px; font-size: 0.78rem; font-weight: 700;
    background: var(--card); border: 1px solid var(--border); border-radius: 999px; padding: 4px 10px;
  }
  .led { width: 9px; height: 9px; border-radius: 50%; background: #334155; transition: background 0.1s; }
  .led.on-green { background: var(--green); box-shadow: 0 0 8px var(--green); }
  .led.on-cyan  { background: var(--cyan);  box-shadow: 0 0 8px var(--cyan); }
  .led.on-red   { background: var(--red);   box-shadow: 0 0 8px var(--red); }
  .led.on-amber { background: var(--amber); box-shadow: 0 0 8px var(--amber); }

  /* Deutlich abgesetzter, oben fixierter Song- & Player-Bereich */
  .hero {
    flex-shrink: 0;
    background: linear-gradient(180deg, #1d2b44 0%, #121b2d 100%);
    border: 2px solid rgba(56,189,248,0.62);
    border-top: 4px solid var(--cyan);
    border-radius: 14px;
    padding: 12px 14px;
    display: flex; flex-direction: column; gap: 10px;
    box-shadow: 0 10px 26px rgba(0,0,0,0.62);
    position: relative; z-index: 5;
  }
  .hero.playing {
    border-color: #22c55e;
    border-top-color: #4ade80;
    box-shadow: 0 10px 30px rgba(16,185,129,0.28);
  }
  .song-head { display: flex; align-items: center; justify-content: space-between; gap: 14px; }
  .song-title-wrap { display: flex; flex-direction: column; gap: 4px; min-width: 0; flex: 1 1 auto; }
  .song-title {
    font-size: clamp(1.25rem, 2.8vw, 1.9rem); font-weight: 800; line-height: 1.18;
    display: -webkit-box; -webkit-line-clamp: 2; -webkit-box-orient: vertical;
    overflow: hidden; word-break: break-word;
  }
  .song-badges { display: flex; gap: 6px; margin-top: 2px; flex-wrap: wrap; }
  .mini-badge {
    font-size: 0.72rem; font-weight: 700; padding: 2px 7px; border-radius: 5px;
    background: var(--card); color: var(--muted); border: 1px solid var(--border);
  }
  .mini-badge.lock { color: var(--amber); border-color: var(--amber); background: rgba(245,158,11,0.18); }
  .mini-badge.speed { color: var(--cyan); border-color: var(--cyan); }

  .time-cluster { flex-shrink: 0; display: flex; align-items: baseline; gap: 12px; font-variant-numeric: tabular-nums; }
  .time-elapsed { font-size: clamp(1.8rem, 4vw, 2.5rem); font-weight: 800; }
  .time-rem { font-size: clamp(1.3rem, 3vw, 1.8rem); font-weight: 700; color: var(--muted); }

  .wave-box {
    width: 100%; height: 74px; background: #070b12; border: 1px solid #30425c;
    border-radius: 8px; overflow: hidden; position: relative;
  }
  #waveCanvas { width: 100%; height: 100%; display: block; }

  /* Große Touch-Transport-Buttons mit kräftigen grünen/roten Rahmen */
  .transport-grid {
    display: grid; grid-template-columns: 1fr 1fr; gap: 9px;
    padding-top: 8px; border-top: 1px solid rgba(148,163,184,0.18);
  }
  @media (max-width: 640px) {
    .shell { padding: 8px; gap: 8px; }
    .topbar { padding: 5px 10px; gap: 6px; }
    .hero { padding: 10px 12px; gap: 7px; }
    .song-head { flex-direction: column; align-items: stretch; gap: 5px; }
    .song-title { font-size: clamp(1.18rem, 5vw, 1.5rem); }
    .time-cluster { justify-content: flex-start; gap: 12px; }
    .time-elapsed { font-size: 1.45rem; }
    .time-rem { font-size: 1.08rem; }
    .wave-box { height: 50px; }
    .btn-start, .btn-stop { min-height: 52px !important; font-size: 1.12rem !important; }
  }
  button.btn {
    border: 1.5px solid var(--border); border-radius: 11px; color: var(--text);
    background: var(--card); font-weight: 800; cursor: pointer; min-height: 54px;
    padding: 8px 14px; font-size: 1rem; transition: transform 0.06s, background 0.12s;
  }
  button.btn:active { transform: scale(0.97); }
  .btn-start {
    background: #0c3828; border: 3.5px solid #22c55e !important; color: #f0fdf4;
    font-size: 1.28rem; min-height: 64px;
    box-shadow: 0 0 15px rgba(34,197,94,0.42), inset 0 0 12px rgba(34,197,94,0.22);
  }
  .btn-start.active {
    background: #16a34a; border: 3.5px solid #bbf7d0 !important; color: #041d12;
    box-shadow: 0 0 24px rgba(34,197,94,0.78);
  }
  .btn-start.armed {
    background: #16a34a; border: 3.5px solid #fef08a !important; color: #041d12;
    box-shadow: 0 0 24px rgba(34,197,94,0.85);
    animation: pulseStop 0.6s infinite alternate;
  }
  .btn-stop {
    background: #3f1218; border: 3.5px solid #ff3b3b !important; color: #fef2f2;
    font-size: 1.28rem; min-height: 64px;
    box-shadow: 0 0 15px rgba(239,68,68,0.44), inset 0 0 12px rgba(239,68,68,0.24);
  }
  .btn-stop.armed {
    background: #ef4444; border: 3.5px solid #fef08a !important; color: #fff;
    box-shadow: 0 0 24px rgba(239,68,68,0.85);
    animation: pulseStop 0.6s infinite alternate;
  }
  .stop-arm-banner {
    display: none; align-items: center; justify-content: center; gap: 8px;
    padding: 8px 12px; border-radius: 9px; font-weight: 800; font-size: 0.96rem;
    background: rgba(239,68,68,0.28); border: 2px solid #fef08a; color: #fff;
    box-shadow: 0 0 18px rgba(239,68,68,0.45);
    animation: pulseStop 0.55s infinite alternate;
  }
  .stop-arm-banner.show { display: flex; }
  @keyframes pulseStop { from { opacity: 1; } to { opacity: 0.72; } }
  .btn-panic { color: var(--amber); }
  .btn-mic-boost {
    width: 100%; min-height: 46px; font-size: 0.98rem; letter-spacing: 0.01em;
    display: flex; align-items: center; justify-content: center; gap: 8px;
  }
  .btn-mic-boost.hidden { display: none; }
  .btn-mic-boost.normal {
    background: rgba(16,185,129,0.16); border: 2px solid #22c55e !important; color: #dcfce7;
  }
  .btn-mic-boost.active {
    background: #f59e0b; border: 2.5px solid #fef3c7 !important; color: #0f172a;
    box-shadow: 0 0 20px rgba(245,158,11,0.55);
  }
  .btn-mic-boost.error {
    background: rgba(239,68,68,0.28); border: 2.5px solid #ef4444 !important; color: #fee2e2;
    animation: pulseStop 0.65s infinite alternate;
  }

  /* Hauptbereich: füllt exakt den Rest des Bildschirms; nur Listen scrollen intern! */
  .main-grid {
    flex: 1; min-height: 0; overflow: hidden;
    display: grid; grid-template-columns: 1.15fr 1fr; grid-template-rows: minmax(0, 1fr); gap: 10px;
  }
  .main-grid.mixer-collapsed {
    grid-template-columns: 1fr; grid-template-rows: minmax(0, 1fr) auto;
  }
  @media (max-width: 900px), (max-height: 760px) {
    html, body {
      height: auto; min-height: 100%;
      overflow-x: hidden; overflow-y: auto;
      -webkit-overflow-scrolling: touch; overscroll-behavior-y: auto;
    }
    .shell {
      height: auto; min-height: 100dvh; overflow: visible;
      padding-bottom: 76px;
    }
    .main-grid, .main-grid.mixer-collapsed {
      flex: none; overflow: visible;
      grid-template-columns: 1fr; grid-template-rows: auto;
    }
    .playlist-panel {
      height: clamp(420px, 82dvh, 760px); max-height: 86dvh; overflow: hidden;
    }
    .round-bar {
      max-height: 92px; overflow-y: auto; -webkit-overflow-scrolling: touch;
    }
    .song-list {
      flex: 1; min-height: 0; overflow-y: auto;
      -webkit-overflow-scrolling: touch; overscroll-behavior-y: auto;
    }
    .mixer-panel.collapsed { height: auto; }
    .mixer-panel:not(.collapsed) { height: auto; max-height: 70dvh; overflow: hidden; }
    .mixer-list {
      flex: 1; min-height: 0; overflow-y: auto;
      -webkit-overflow-scrolling: touch; overscroll-behavior-y: auto;
    }
  }

  .card-panel {
    background: #101724; border: 1px solid #243144; border-radius: 12px;
    padding: 11px 12px; display: flex; flex-direction: column; gap: 8px;
    min-height: 0; height: 100%; overflow: hidden;
  }
  .mixer-panel.collapsed { height: auto; gap: 0; }
  .mixer-head-toggle {
    flex-shrink: 0; cursor: pointer; user-select: none; -webkit-user-select: none;
    padding: 2px 0;
  }
  .mixer-toggle-btn {
    border: 1px solid var(--border); background: var(--card); color: var(--cyan);
    border-radius: 8px; padding: 6px 12px; font-weight: 800; font-size: 0.82rem; cursor: pointer;
  }
  .mixer-panel.collapsed .mixer-list { display: none; }
  .sec-head { flex-shrink: 0; display: flex; align-items: center; justify-content: space-between; gap: 8px; flex-wrap: wrap; }
  .sec-title { font-size: 0.88rem; font-weight: 800; letter-spacing: 0.05em; color: var(--muted); text-transform: uppercase; }

  .tab-bar {
    display: flex; gap: 4px; background: var(--bg); border: 1px solid var(--border);
    border-radius: 10px; padding: 3px;
  }
  .tab-btn {
    border: 1px solid transparent; background: transparent; color: var(--muted);
    border-radius: 7px; padding: 7px 12px; font-weight: 800; font-size: 0.85rem; cursor: pointer;
    transition: background 0.14s, color 0.14s, border-color 0.14s;
  }
  .tab-btn.active-cyan  { background: rgba(56,189,248,0.22); border-color: var(--cyan); color: var(--cyan); }
  .tab-btn.active-green { background: rgba(16,185,129,0.24); border-color: var(--green); color: #6ee7b7; }

  .pl-picker-row { flex-shrink: 0; display: flex; }
  .pl-picker-row.hidden { display: none; }
  .pl-picker-btn {
    width: 100%; display: flex; align-items: center; justify-content: space-between; gap: 10px;
    background: linear-gradient(135deg, rgba(16,185,129,0.16) 0%, rgba(27,37,53,0.96) 100%);
    border: 1.5px solid rgba(16,185,129,0.58); border-radius: 10px; padding: 9px 12px;
    color: var(--text); cursor: pointer; text-align: left;
    transition: transform 0.06s, border-color 0.14s, background 0.14s;
  }
  .pl-picker-btn:active { transform: scale(0.99); }
  .pl-picker-btn:disabled { opacity: 0.6; cursor: default; }
  .pl-picker-left { display: flex; align-items: center; gap: 10px; min-width: 0; flex: 1; }
  .pl-picker-icon {
    width: 34px; height: 34px; border-radius: 8px; flex-shrink: 0;
    display: flex; align-items: center; justify-content: center;
    background: rgba(16,185,129,0.2); border: 1px solid rgba(16,185,129,0.45); color: #4ade80;
  }
  .pl-picker-info { min-width: 0; flex: 1; display: flex; flex-direction: column; gap: 2px; }
  .pl-picker-eyebrow { font-size: 0.66rem; font-weight: 800; letter-spacing: 0.08em; color: #6ee7b7; text-transform: uppercase; }
  .pl-picker-name { font-size: 1.02rem; font-weight: 800; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
  .pl-picker-meta { font-size: 0.76rem; font-weight: 600; color: var(--muted); }
  .pl-picker-action {
    flex-shrink: 0; font-size: 0.8rem; font-weight: 800; color: #6ee7b7;
    background: rgba(16,185,129,0.18); border: 1px solid rgba(16,185,129,0.45);
    border-radius: 8px; padding: 6px 10px; white-space: nowrap;
  }

  .round-bar { flex-shrink: 0; display: flex; flex-wrap: wrap; gap: 6px; }
  .round-chip {
    background: rgba(245,158,11,0.16); border: 1px solid var(--amber); color: #fcd34d;
    border-radius: 8px; padding: 7px 11px; font-weight: 800; font-size: 0.84rem; cursor: pointer;
  }

  .search-row { flex-shrink: 0; display: flex; align-items: center; gap: 6px; }
  .search-input {
    flex: 1; min-width: 0; background: var(--bg); color: var(--text); border: 1px solid var(--border);
    border-radius: 8px; padding: 9px 12px; font-size: 0.95rem;
  }
  .search-clear-btn {
    flex-shrink: 0; min-width: 44px; min-height: 40px; border-radius: 8px;
    border: 1px solid var(--cyan); background: rgba(56,189,248,0.18); color: #fff;
    font-size: 1.25rem; font-weight: 800; line-height: 1; cursor: pointer;
    transition: opacity 0.14s, background 0.14s, border-color 0.14s;
  }
  .search-clear-btn:active { transform: scale(0.96); }
  .search-clear-btn:disabled {
    opacity: 0.35; border-color: var(--border); background: var(--card); color: var(--muted); cursor: default;
  }
  .song-list {
    flex: 1; min-height: 0; overflow-y: auto; display: flex; flex-direction: column; gap: 5px;
    -webkit-overflow-scrolling: touch; overscroll-behavior: contain; padding-right: 2px;
  }
  .song-row {
    display: flex; align-items: center; gap: 10px; padding: 11px 12px;
    background: var(--card); border: 1px solid transparent; border-radius: 8px; cursor: pointer;
  }
  .song-row.active {
    background: rgba(16,185,129,0.28); border: 1.5px solid #22c55e; border-left: 4px solid #4ade80;
    box-shadow: 0 0 14px rgba(16,185,129,0.22);
  }
  .song-row.active-dup {
    background: rgba(16,185,129,0.11); border: 1px solid rgba(16,185,129,0.42);
  }
  .song-row.queued { background: rgba(245,158,11,0.18); border-color: var(--amber); }
  .song-row-nr { color: var(--cyan); font-weight: 800; font-size: 0.9rem; width: 38px; flex-shrink: 0; }
  .song-row.active .song-row-nr { color: #4ade80; }
  .song-row.active-dup .song-row-nr { color: rgba(74,222,128,0.82); }
  .song-row.queued .song-row-nr { color: var(--amber); }
  .song-row-name { flex: 1; font-weight: 600; font-size: 0.98rem; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
  .song-row.active .song-row-name { font-weight: 800; color: #fff; }
  .dup-badge {
    font-size: 0.72rem; font-weight: 800; padding: 2px 7px; border-radius: 5px;
    background: rgba(16,185,129,0.14); border: 1px solid rgba(16,185,129,0.48); color: #86efac; flex-shrink: 0;
  }
  .dup-badge.focus {
    background: rgba(16,185,129,0.34); border-color: #4ade80; color: #ecfdf5;
  }
  .queue-badge {
    font-size: 0.70rem; font-weight: 800; padding: 2px 7px; border-radius: 5px;
    background: rgba(245,158,11,0.24); border: 1px solid var(--amber); color: #fde68a; flex-shrink: 0;
  }
  .round-banner {
    text-align: center; padding: 8px 10px; border-radius: 7px; font-weight: 800; font-size: 0.85rem;
    background: rgba(245,158,11,0.18); border: 1px solid var(--amber); color: #fcd34d; cursor: pointer;
  }
)STAGEHTML")
      + R"STAGEHTML(
  /* Monitoring-Spuren (scrollt intern unabhängig von der Playlist) */
  .mixer-list {
    flex: 1; min-height: 0; overflow-y: auto; display: flex; flex-direction: column; gap: 8px;
    -webkit-overflow-scrolling: touch; overscroll-behavior: contain; padding-right: 2px;
  }
  .mon-subhead {
    font-size: 0.74rem; font-weight: 800; letter-spacing: 0.06em; text-transform: uppercase;
    color: var(--muted); padding: 2px 2px 0;
  }
  .track-strip {
    background: var(--card); border: 1px solid var(--border); border-radius: 9px;
    padding: 9px 11px; display: flex; flex-direction: column; gap: 6px;
  }
  .track-strip.unloaded { opacity: 0.62; }
  .track-top { display: flex; align-items: center; justify-content: space-between; gap: 8px; flex-wrap: wrap; }
  .track-name { font-weight: 800; font-size: 0.96rem; display: flex; align-items: center; gap: 6px; min-width: 0; }
  .track-type { font-size: 0.66rem; font-weight: 800; padding: 2px 6px; border-radius: 4px; background: rgba(56,189,248,0.18); color: var(--cyan); }
  .mon-badges { display: flex; align-items: center; gap: 5px; flex-wrap: wrap; }
  .mon-badge {
    font-size: 0.68rem; font-weight: 800; padding: 2px 6px; border-radius: 4px;
    background: rgba(148,163,184,0.14); border: 1px solid var(--border); color: var(--muted);
  }
  .mon-badge.mute { background: rgba(239,68,68,0.24); border-color: var(--red); color: #fecaca; }
  .mon-badge.solo { background: rgba(234,179,8,0.24); border-color: var(--yellow); color: #fef08a; }
  .mon-badge.trim { background: rgba(56,189,248,0.18); border-color: var(--cyan); color: #bae6fd; }
  .mon-badge.ok   { background: rgba(16,185,129,0.18); border-color: rgba(16,185,129,0.55); color: #86efac; }

  .meter-stack { display: flex; flex-direction: column; gap: 3px; }
  .meter-bg { width: 100%; height: 9px; background: #070b11; border-radius: 4px; overflow: hidden; border: 1px solid #222d3e; }
  .meter-fill { height: 100%; width: 0%; background: var(--green); transition: width 0.04s linear; }

  .midi-mon-grid { display: flex; flex-direction: column; gap: 5px; }
  .midi-strip {
    background: var(--card); border: 1px solid var(--border); border-radius: 8px;
    padding: 7px 10px; display: flex; align-items: center; justify-content: space-between; gap: 8px;
  }
  .midi-strip.unloaded { opacity: 0.62; }
  .midi-strip-left { display: flex; align-items: center; gap: 8px; min-width: 0; }
  .midi-tag {
    font-size: 0.65rem; font-weight: 800; padding: 2px 6px; border-radius: 4px;
    background: rgba(16,185,129,0.18); color: var(--green); flex-shrink: 0;
  }
  .midi-strip-name { font-weight: 700; font-size: 0.92rem; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }

  /* Aufklappbarer Song-Mix (Einzelspuren pro Song) */
  .songmix-box {
    background: #0d1522; border: 1px solid #2d3e57; border-radius: 10px;
    padding: 8px 10px; display: flex; flex-direction: column; gap: 8px; margin-top: 2px;
  }
  .songmix-head {
    width: 100%; display: flex; align-items: center; justify-content: space-between; gap: 8px;
    background: transparent; border: none; padding: 3px 0; color: var(--text); cursor: pointer; text-align: left;
  }
  .songmix-head-left { display: flex; align-items: center; gap: 7px; flex-wrap: wrap; }
  .songmix-title { font-size: 0.84rem; font-weight: 800; letter-spacing: 0.04em; text-transform: uppercase; color: var(--cyan); }
  .songmix-toggle-pill {
    font-size: 0.76rem; font-weight: 800; padding: 4px 10px; border-radius: 7px;
    background: var(--card); border: 1px solid var(--border); color: var(--cyan); white-space: nowrap;
  }
  .songmix-body { display: flex; flex-direction: column; gap: 7px; padding-top: 6px; border-top: 1px solid rgba(148,163,184,0.18); }
  .songmix-body.hidden { display: none; }
  .songmix-toolbar { display: flex; align-items: center; justify-content: space-between; gap: 8px; flex-wrap: wrap; }
  .songmix-hint { font-size: 0.74rem; color: var(--muted); }
  .songmix-reset-all {
    min-height: 34px; padding: 5px 11px; border-radius: 7px; border: 1px solid var(--cyan);
    background: rgba(56,189,248,0.16); color: #e0f2fe; font-weight: 800; font-size: 0.78rem; cursor: pointer;
  }
  .songmix-reset-all:disabled { opacity: 0.4; border-color: var(--border); color: var(--muted); cursor: default; }
  .songmix-row {
    background: var(--card); border: 1px solid var(--border); border-radius: 8px;
    padding: 8px 10px; display: flex; flex-direction: column; gap: 5px;
  }
  .songmix-row.unloaded { opacity: 0.58; }
  .songmix-row-top { display: flex; align-items: center; justify-content: space-between; gap: 8px; }
  .songmix-row-name { font-weight: 700; font-size: 0.92rem; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
  .songmix-row-ctrl { display: flex; align-items: center; gap: 8px; }
  .songmix-row-ctrl input[type=range] { flex: 1; accent-color: var(--cyan); height: 28px; min-width: 0; }
  .songmix-step-row { display: grid; grid-template-columns: 1fr auto 1fr; gap: 6px; margin-top: 2px; }
  .trim-step-btn {
    min-height: 36px; padding: 4px 10px; border-radius: 7px; border: 1px solid var(--border);
    background: var(--bg); color: var(--text); font-weight: 800; font-size: 0.84rem; cursor: pointer;
  }
  .trim-step-btn:active { transform: scale(0.97); }
  .trim-step-btn:disabled { opacity: 0.35; cursor: default; }
  .db-val { width: 64px; text-align: right; font-size: 0.82rem; font-weight: 800; color: var(--muted); font-variant-numeric: tabular-nums; flex-shrink: 0; }
  .db-val.active { color: var(--cyan); }
  .trim-zero-btn {
    min-width: 56px; min-height: 36px; padding: 4px 10px; border-radius: 7px; border: 1px solid var(--cyan);
    background: rgba(56,189,248,0.16); color: #e0f2fe; font-weight: 800; font-size: 0.84rem; cursor: pointer; flex-shrink: 0;
  }
  .trim-zero-btn:disabled { opacity: 0.38; border-color: var(--border); background: var(--bg); color: var(--muted); cursor: default; }

  .scroll-top-btn {
    position: fixed; right: 16px; bottom: max(18px, env(safe-area-inset-bottom, 18px)); z-index: 95;
    min-height: 46px; padding: 0 16px; border-radius: 999px;
    background: rgba(15, 23, 42, 0.94); border: 2px solid var(--cyan); color: #e0f2fe;
    font-weight: 800; font-size: 0.9rem; cursor: pointer;
    box-shadow: 0 8px 24px rgba(0,0,0,0.55);
    opacity: 0; pointer-events: none; transform: translateY(14px);
    transition: opacity 0.18s, transform 0.18s;
  }
  .scroll-top-btn.visible { opacity: 1; pointer-events: auto; transform: translateY(0); }
  .scroll-top-btn:active { transform: scale(0.96); }

  .toast {
    position: fixed; bottom: 16px; left: 50%; transform: translateX(-50%);
    background: #1e293b; border: 1px solid var(--amber); color: #fef3c7;
    padding: 10px 18px; border-radius: 10px; font-weight: 700; font-size: 0.9rem;
    opacity: 0; pointer-events: none; transition: opacity 0.2s; z-index: 99;
  }
  .toast.show { opacity: 1; }

  /* Touch-Overlay / Bottom-Sheet fuer Playlist-Auswahl */
  .pl-modal-backdrop {
    position: fixed; inset: 0; background: rgba(4,7,14,0.78);
    backdrop-filter: blur(4px); -webkit-backdrop-filter: blur(4px);
    display: none; align-items: center; justify-content: center; padding: 16px; z-index: 120;
  }
  .pl-modal-backdrop.open { display: flex; }
  .pl-modal-sheet {
    width: 100%; max-width: 480px; max-height: 78dvh;
    background: #111927; border: 1.5px solid rgba(16,185,129,0.55); border-radius: 16px;
    box-shadow: 0 20px 50px rgba(0,0,0,0.72);
    display: flex; flex-direction: column; overflow: hidden;
  }
  .pl-modal-handle {
    display: none; width: 42px; height: 4px; border-radius: 999px;
    background: rgba(148,163,184,0.45); margin: 9px auto 2px;
  }
  .pl-modal-head {
    display: flex; align-items: center; justify-content: space-between; gap: 10px;
    padding: 14px 16px 12px; border-bottom: 1px solid var(--border);
  }
  .pl-modal-title { font-size: 1.08rem; font-weight: 800; color: var(--text); }
  .pl-modal-close {
    min-width: 44px; min-height: 44px; border-radius: 10px; border: 1px solid var(--border);
    background: var(--card); color: var(--text); font-size: 1.15rem; font-weight: 800; cursor: pointer;
  }
  .pl-modal-list {
    flex: 1; min-height: 0; overflow-y: auto; padding: 12px;
    display: flex; flex-direction: column; gap: 8px; -webkit-overflow-scrolling: touch;
  }
  .pl-option {
    width: 100%; min-height: 58px; display: flex; align-items: center; justify-content: space-between; gap: 12px;
    padding: 12px 14px; border-radius: 11px; border: 1.5px solid var(--border);
    background: var(--card); color: var(--text); cursor: pointer; text-align: left;
  }
  .pl-option:active { transform: scale(0.99); }
  .pl-option.active {
    background: rgba(16,185,129,0.22); border-color: #22c55e;
    box-shadow: 0 0 14px rgba(16,185,129,0.2);
  }
  .pl-option-info { min-width: 0; flex: 1; display: flex; flex-direction: column; gap: 3px; }
  .pl-option-name { font-size: 1.02rem; font-weight: 800; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
  .pl-option-meta { font-size: 0.78rem; font-weight: 600; color: var(--muted); }
  .pl-option-badge {
    flex-shrink: 0; font-size: 0.75rem; font-weight: 800; padding: 4px 9px; border-radius: 999px;
    background: rgba(16,185,129,0.26); border: 1px solid #4ade80; color: #bbf7d0;
  }
  @media (max-width: 640px) {
    .pl-modal-backdrop { align-items: flex-end; padding: 0; }
    .pl-modal-sheet { max-width: 100%; max-height: 82dvh; border-radius: 18px 18px 0 0; border-bottom: none; }
    .pl-modal-handle { display: block; }
  }
)STAGEHTML"
      + R"STAGEHTML(
  /* Paket B: Unübersehbares Offline-Banner & Hardware-Warnbanner */
  .offline-banner {
    display: none; position: fixed; top: 0; left: 0; right: 0; z-index: 250;
    background: linear-gradient(90deg, #991b1b 0%, #dc2626 50%, #991b1b 100%);
    border-bottom: 3px solid #fef08a; color: #fff;
    padding: 12px 16px; box-shadow: 0 12px 32px rgba(0,0,0,0.75);
    align-items: center; justify-content: space-between; gap: 12px; flex-wrap: wrap;
  }
  .offline-banner.show { display: flex; }
  .offline-left { display: flex; align-items: center; gap: 11px; min-width: 0; flex: 1; }
  .offline-pulse {
    width: 14px; height: 14px; border-radius: 50%; background: #fef08a; flex-shrink: 0;
    box-shadow: 0 0 12px #fef08a; animation: pulseStop 0.6s infinite alternate;
  }
  .offline-text { display: flex; flex-direction: column; gap: 2px; min-width: 0; }
  .offline-title { font-size: 1rem; font-weight: 900; letter-spacing: 0.03em; }
  .offline-sub { font-size: 0.82rem; font-weight: 700; color: #fee2e2; }
  .offline-retry-btn {
    flex-shrink: 0; min-height: 42px; padding: 8px 14px; border-radius: 9px;
    background: #fef08a; border: 2px solid #fff; color: #7f1d1d;
    font-weight: 900; font-size: 0.88rem; cursor: pointer;
  }
  .offline-retry-btn:active { transform: scale(0.97); }
  body.is-offline .shell { padding-top: 78px; }
  body.is-offline .hero { border-color: #ef4444; box-shadow: 0 0 28px rgba(239,68,68,0.45); opacity: 0.84; }

  .hw-alert-banner {
    display: none; flex-shrink: 0;
    background: rgba(220,38,38,0.24); border: 2px solid #ef4444; color: #fee2e2;
    border-radius: 10px; padding: 8px 12px; font-weight: 800; font-size: 0.88rem;
    align-items: center; gap: 8px;
  }
  .hw-alert-banner.show { display: flex; }
  .pill.warn-amber { border-color: var(--amber); color: #fde68a; background: rgba(245,158,11,0.18); }
  .pill.warn-red   { border-color: var(--red); color: #fecaca; background: rgba(239,68,68,0.22); }
</style>
</head>
<body>
<div class="offline-banner" id="offlineBanner" role="alert" aria-live="assertive">
  <div class="offline-left">
    <span class="offline-pulse"></span>
    <div class="offline-text">
      <div class="offline-title">VERBINDUNG ZUM AUDIO-PC UNTERBROCHEN</div>
      <div class="offline-sub" id="offlineSub">WLAN pr&uuml;fen &ndash; automatischer Reconnect l&auml;uft...</div>
    </div>
  </div>
  <button type="button" class="offline-retry-btn" id="btnReconnectNow">Jetzt neu verbinden</button>
</div>
<div class="shell">
  <div class="topbar">
    <div class="brand">
      <span class="led" id="ledWs"></span>
      <span>STAGEPLAYER REMOTE</span>
    </div>
    <div class="pill-row">
      <div class="pill"><span class="led" id="ledAudio"></span><span id="lblAudio">Audio</span></div>
      <div class="pill"><span class="led" id="ledMidiIn"></span>MIDI-IN</div>
      <div class="pill"><span class="led" id="ledMidiOut"></span>MIDI-OUT</div>
      <div class="pill warn-amber" id="pillLiveLock" style="display:none">LIVE-LOCK</div>
      <div class="pill warn-amber" id="pillRedundancy" style="display:none">SYNC</div>
      <div class="pill warn-red" id="pillDiag" style="display:none">CLIP</div>
      <div class="pill" id="lblMode">MIDI: 2&times; STOPP</div>
    </div>
  </div>
  <div class="hw-alert-banner" id="hwAlertBanner"></div>
  <div class="hw-alert-banner" id="redAlertBanner" style="border-color:var(--amber);background:rgba(245,158,11,0.22);color:#fef3c7"></div>

  <div class="hero" id="heroCard">
    <div class="song-head">
      <div class="song-title-wrap">
        <div class="song-title" id="songTitle">Verbinde mit StagePlayer...</div>
        <div class="song-badges" id="songBadges"></div>
      </div>
      <div class="time-cluster">
        <div class="time-elapsed" id="timeElapsed">00:00</div>
        <div class="time-rem" id="timeRem">-00:00</div>
      </div>
    </div>

    <div class="stop-arm-banner" id="midiStopBanner">MIDI-STOPP BEREIT &ndash; NOCHMAL TRIGGERN (<span id="midiStopSec">5.0</span>s)</div>

    <div class="wave-box"><canvas id="waveCanvas"></canvas></div>

    <div class="transport-grid">
      <button class="btn btn-start" id="btnStart">START</button>
      <button class="btn btn-stop"  id="btnStop">STOPP (00:00)</button>
    </div>
    <button type="button" class="btn btn-mic-boost hidden" id="btnMicBoost">MIC NORMAL</button>
  </div>

  <div class="main-grid mixer-collapsed" id="mainGrid">
    <div class="card-panel playlist-panel">
      <div class="sec-head">
        <span class="sec-title">Song-Auswahl &amp; Runden</span>
        <div class="tab-bar">
          <button class="tab-btn active-green" id="tabPlaylist">Playlist</button>
          <button class="tab-btn" id="tabLibrary">Bibliothek</button>
        </div>
      </div>
      <div class="pl-picker-row hidden" id="plPickerRow">
        <button type="button" class="pl-picker-btn" id="plPickerBtn">
          <span class="pl-picker-left">
            <span class="pl-picker-icon" aria-hidden="true">
              <svg width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round"><line x1="8" y1="6" x2="21" y2="6"/><line x1="8" y1="12" x2="21" y2="12"/><line x1="8" y1="18" x2="21" y2="18"/><circle cx="3.5" cy="6" r="1"/><circle cx="3.5" cy="12" r="1"/><circle cx="3.5" cy="18" r="1"/></svg>
            </span>
            <span class="pl-picker-info">
              <span class="pl-picker-eyebrow">Aktive Playlist</span>
              <span class="pl-picker-name" id="plPickerName">Keine Playlist</span>
              <span class="pl-picker-meta" id="plPickerMeta"></span>
            </span>
          </span>
          <span class="pl-picker-action" id="plPickerAction">Wechseln &#9662;</span>
        </button>
      </div>
      <div class="round-bar" id="roundBar"></div>
      <div class="search-row">
        <input class="search-input" id="searchInput" type="text" inputmode="search" autocomplete="off" placeholder="Song suchen...">
        <button type="button" class="search-clear-btn" id="btnClearSearch" aria-label="Suche l&ouml;schen" title="Suche l&ouml;schen" disabled>&times;</button>
      </div>
      <div class="song-list" id="songList"></div>
    </div>

    <div class="card-panel mixer-panel collapsed" id="mixerPanel">
      <div class="sec-head mixer-head-toggle" id="mixerHeaderToggle">
        <span class="sec-title">Monitoring <span style="font-weight:600;color:var(--muted)" id="mixerSub"></span></span>
        <button class="mixer-toggle-btn" id="btnToggleMixer" type="button">Ausklappen &#9662;</button>
      </div>
      <div class="mixer-list" id="mixerList"></div>
    </div>
  </div>
</div>

<div class="pl-modal-backdrop" id="plModal" role="dialog" aria-modal="true" aria-labelledby="plModalTitle">
  <div class="pl-modal-sheet" id="plModalSheet">
    <div class="pl-modal-handle"></div>
    <div class="pl-modal-head">
      <span class="pl-modal-title" id="plModalTitle">Playlist w&auml;hlen</span>
      <button type="button" class="pl-modal-close" id="plModalClose" aria-label="Schlie&szlig;en">&times;</button>
    </div>
    <div class="pl-modal-list" id="plModalList"></div>
  </div>
</div>

<button type="button" class="scroll-top-btn" id="btnScrollTop" aria-label="Nach oben scrollen" title="Nach oben">&#9650; Oben</button>

<div class="toast" id="toast"></div>
)STAGEHTML"
      + R"STAGEHTML(
<script>
(() => {
  let ws = null;
  let state = null;
  let viewTab = 'playlist';
  let startArmedUntil = 0;
  let startArmTimer = null;
  let stopArmedUntil = 0;
  let stopArmTimer = null;
  let lastWebSongTitle = '';
  let draggingTrimTrackId = null;
  let mixerOpen = false;
  let songMixOpen = false;
  let hasRenderedPlaylistOnce = false;
  try { mixerOpen = localStorage.getItem('sp_mixer_open') === '1'; } catch(e) {}

  const $ = id => document.getElementById(id);

  function syncMixerCollapseUi() {
    $('mixerPanel').classList.toggle('collapsed', !mixerOpen);
    $('mainGrid').classList.toggle('mixer-collapsed', !mixerOpen);
    $('btnToggleMixer').innerHTML = mixerOpen ? 'Einklappen &#9652;' : 'Ausklappen &#9662;';
  }
  syncMixerCollapseUi();
  $('mixerHeaderToggle').onclick = () => {
    mixerOpen = !mixerOpen;
    try { localStorage.setItem('sp_mixer_open', mixerOpen ? '1' : '0'); } catch(e) {}
    syncMixerCollapseUi();
  };

  function fmtTime(sec, minus) {
    const s = Math.max(0, Math.floor(sec + 0.001));
    const m = Math.floor(s / 60);
    const r = s % 60;
    return (minus ? '-' : '') + String(m).padStart(2, '0') + ':' + String(r).padStart(2, '0');
  }

  function showToast(msg) {
    const el = $('toast');
    el.textContent = msg;
    el.classList.add('show');
    clearTimeout(el._t);
    el._t = setTimeout(() => el.classList.remove('show'), 2600);
  }

  function sendCmd(obj) {
    if (ws && ws.readyState === WebSocket.OPEN) {
      ws.send(JSON.stringify(obj));
    } else {
      showToast('Keine Verbindung zum Audio-PC');
    }
  }

  function drawWaveform(posSec) {
    const canvas = $('waveCanvas');
    const ctx = canvas.getContext('2d');
    const dpr = window.devicePixelRatio || 1;
    const w = canvas.clientWidth;
    const h = canvas.clientHeight;
    if (canvas.width !== Math.floor(w * dpr) || canvas.height !== Math.floor(h * dpr)) {
      canvas.width = Math.floor(w * dpr);
      canvas.height = Math.floor(h * dpr);
    }
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    ctx.clearRect(0, 0, w, h);

    if (!state || !state.duration || state.duration <= 0) return;

    const peaks = state.waveform || [];
    const dur = state.duration;
    const prog = Math.max(0, Math.min(1, posSec / dur));
    const startNorm = state.hasStartCue ? (state.startCue / dur) : 0;
    const endNorm   = (state.hasEndCue && state.endCue > 0) ? Math.min(1, state.endCue / dur) : 1;

    const mid = h * 0.5;
    const halfH = h * 0.44;
    const bars = Math.max(1, Math.floor(w / 3));
    const step = w / bars;

    for (let i = 0; i < bars; i++) {
      const nx = i / bars;
      const idx = peaks.length ? Math.min(peaks.length - 1, Math.floor(nx * peaks.length)) : 0;
      const amp = peaks.length ? Math.max(0.05, peaks[idx]) : 0.06;
      const bh = amp * halfH;
      const inCue = nx >= startNorm && nx <= endNorm;
      if (nx <= prog) ctx.fillStyle = inCue ? '#38bdf8' : 'rgba(56,189,248,0.28)';
      else ctx.fillStyle = inCue ? 'rgba(148,163,184,0.38)' : 'rgba(148,163,184,0.14)';
      ctx.fillRect(i * step, mid - bh, Math.max(1.5, step - 1), bh * 2);
    }

    if (state.hasStartCue) {
      const sx = startNorm * w;
      ctx.fillStyle = 'rgba(16,185,129,0.16)';
      ctx.fillRect(0, 0, sx, h);
      ctx.fillStyle = '#10b981';
      ctx.fillRect(sx - 1, 0, 2.5, h);
    }
    if (state.hasEndCue && state.endCue > 0) {
      const ex = endNorm * w;
      ctx.fillStyle = 'rgba(239,68,68,0.16)';
      ctx.fillRect(ex, 0, w - ex, h);
      ctx.fillStyle = '#ef4444';
      ctx.fillRect(ex - 1, 0, 2.5, h);
    }

    const px = prog * w;
    ctx.fillStyle = '#f59e0b';
    ctx.fillRect(px - 1.5, 0, 3, h);
  }
)STAGEHTML"
      + R"STAGEHTML(
  function fmtTrimDb(db) {
    const v = Number(db) || 0;
    if (Math.abs(v) < 0.05) return '0.0 dB';
    return (v > 0 ? '+' : '') + v.toFixed(1) + ' dB';
  }

  function renderMixerStructure() {
    if (!state) return;
    const list = $('mixerList');
    const tracks = state.tracks || [];
    const midiTracks = state.midiTracks || [];
    const subParts = [];
    if (tracks.length) subParts.push(`${tracks.length} Audio`);
    if (midiTracks.length) subParts.push(`${midiTracks.length} MIDI`);
    $('mixerSub').textContent = subParts.length ? `(${subParts.join(' \u2022 ')})` : '';
    list.innerHTML = '';

    if (tracks.length) {
      const aHead = document.createElement('div');
      aHead.className = 'mon-subhead';
      aHead.textContent = 'Audiospuren (Monitoring)';
      list.appendChild(aHead);
    }

    tracks.forEach((tr, idx) => {
      const div = document.createElement('div');
      const isLoaded = tr.loaded !== false;
      const trimVal = Number(tr.trimDb) || 0;
      const hasTrim = Math.abs(trimVal) >= 0.05;
      div.className = 'track-strip' + (isLoaded ? '' : ' unloaded');

      let badges = `<span class="track-type">${tr.stereo ? 'STEREO' : 'MONO'}</span>`;
      if (!isLoaded) badges += '<span class="mon-badge">LEER</span>';
      if (tr.muted)  badges += '<span class="mon-badge mute">MUTE</span>';
      if (tr.solo)   badges += '<span class="mon-badge solo">SOLO</span>';
      if (hasTrim)   badges += `<span class="mon-badge trim" id="monTrim_${idx}">${escHtml(fmtTrimDb(trimVal))}</span>`;

      div.innerHTML = `
        <div class="track-top">
          <div class="track-name"><span>${escHtml(tr.name)}</span></div>
          <div class="mon-badges">${badges}</div>
        </div>
        <div class="meter-stack">
          <div class="meter-bg"><div class="meter-fill" id="mL_${idx}"></div></div>
          ${tr.stereo ? `<div class="meter-bg"><div class="meter-fill" id="mR_${idx}"></div></div>` : ''}
        </div>
      `;
      list.appendChild(div);
    });

    if (midiTracks.length) {
      const mHead = document.createElement('div');
      mHead.className = 'mon-subhead';
      mHead.textContent = 'MIDI-Spuren';
      list.appendChild(mHead);

      const mGrid = document.createElement('div');
      mGrid.className = 'midi-mon-grid';
      midiTracks.forEach((mt, idx) => {
        const row = document.createElement('div');
        row.className = 'midi-strip' + (mt.loaded ? '' : ' unloaded');
        row.innerHTML = `
          <div class="midi-strip-left">
            <span class="led" id="midiLed_${idx}"></span>
            <span class="midi-tag">MIDI</span>
            <span class="midi-strip-name">${escHtml(mt.name)}</span>
          </div>
          <span class="mon-badge ${mt.loaded ? 'ok' : ''}">${mt.loaded ? 'GELADEN' : 'LEER'}</span>
        `;
        mGrid.appendChild(row);
      });
      list.appendChild(mGrid);
    }
)STAGEHTML"
      + R"STAGEHTML(
    if (tracks.length) {
      const mixBox = document.createElement('div');
      mixBox.className = 'songmix-box';
      mixBox.id = 'songMixBox';

      const activeTrimCount = tracks.filter(t => Math.abs(Number(t.trimDb) || 0) >= 0.05).length;
      const headBtn = document.createElement('button');
      headBtn.type = 'button';
      headBtn.className = 'songmix-head';
      headBtn.id = 'songMixToggle';
      headBtn.innerHTML = `
        <span class="songmix-head-left">
          <span class="songmix-title">Song-Mix (Einzelspuren)</span>
          <span class="mon-badge trim" id="songMixActiveBadge" style="${activeTrimCount > 0 ? '' : 'display:none'}">${activeTrimCount} aktiv</span>
        </span>
        <span class="songmix-toggle-pill" id="songMixToggleLbl">${songMixOpen ? 'Einklappen &#9652;' : 'Aufklappen &#9662;'}</span>
      `;
      mixBox.appendChild(headBtn);

      const body = document.createElement('div');
      body.className = 'songmix-body' + (songMixOpen ? '' : ' hidden');
      body.id = 'songMixBody';

      const toolbar = document.createElement('div');
      toolbar.className = 'songmix-toolbar';
      toolbar.innerHTML = `
        <span class="songmix-hint">Additiv zum Mixer (-12 bis +12 dB)</span>
        <button type="button" class="songmix-reset-all" id="btnResetAllTrims" ${activeTrimCount > 0 ? '' : 'disabled'}>Alle 0 dB</button>
      `;
      body.appendChild(toolbar);

      const syncMixSummaryUi = () => {
        const cnt = tracks.filter(t => Math.abs(Number(t.trimDb) || 0) >= 0.05).length;
        const badge = $('songMixActiveBadge');
        if (badge) {
          badge.textContent = `${cnt} aktiv`;
          badge.style.display = cnt > 0 ? '' : 'none';
        }
        const resetAll = $('btnResetAllTrims');
        if (resetAll) resetAll.disabled = (cnt === 0);
      };

      tracks.forEach((tr, idx) => {
        const isLoaded = tr.loaded !== false;
        const trimVal = Math.max(-12, Math.min(12, Number(tr.trimDb) || 0));
        const isAct = Math.abs(trimVal) >= 0.05;
        const row = document.createElement('div');
        row.className = 'songmix-row' + (isLoaded ? '' : ' unloaded');
        row.innerHTML = `
          <div class="songmix-row-top">
            <span class="songmix-row-name">${escHtml(tr.name)}${isLoaded ? '' : ' (leer)'}</span>
            <span class="db-val ${isAct ? 'active' : ''}" id="trimDb_${idx}">${escHtml(fmtTrimDb(trimVal))}</span>
          </div>
          <div class="songmix-row-ctrl">
            <input type="range" min="-12" max="12" step="0.5" value="${trimVal}" id="trim_${idx}">
          </div>
          <div class="songmix-step-row">
            <button type="button" class="trim-step-btn" id="btnTrimMinus_${idx}" ${trimVal <= -11.99 ? 'disabled' : ''}>&minus;0,5 dB</button>
            <button type="button" class="trim-zero-btn" id="btnTrimZero_${idx}" ${isAct ? '' : 'disabled'}>0 dB</button>
            <button type="button" class="trim-step-btn" id="btnTrimPlus_${idx}" ${trimVal >= 11.99 ? 'disabled' : ''}>+0,5 dB</button>
          </div>
        `;
        body.appendChild(row);

        const rng = row.querySelector(`#trim_${idx}`);
        const minusBtn = row.querySelector(`#btnTrimMinus_${idx}`);
        const zeroBtn = row.querySelector(`#btnTrimZero_${idx}`);
        const plusBtn = row.querySelector(`#btnTrimPlus_${idx}`);
        const dbLbl = row.querySelector(`#trimDb_${idx}`);

        const applyLocalTrimUi = val => {
          const clamped = Math.max(-12, Math.min(12, Number(val) || 0));
          const norm = Math.abs(clamped) < 0.05 ? 0 : clamped;
          const active = Math.abs(norm) >= 0.05;
          tr.trimDb = norm;
          if (dbLbl) {
            dbLbl.textContent = fmtTrimDb(norm);
            dbLbl.classList.toggle('active', active);
          }
          if (zeroBtn) zeroBtn.disabled = !active;
          if (minusBtn) minusBtn.disabled = (norm <= -11.99);
          if (plusBtn) plusBtn.disabled = (norm >= 11.99);
          syncMixSummaryUi();
        };

        const stepTrim = delta => {
          draggingTrimTrackId = null;
          const cur = Math.max(-12, Math.min(12, Number(tr.trimDb) || 0));
          const next = Math.max(-12, Math.min(12, Math.round((cur + delta) * 2) / 2));
          rng.value = String(next);
          applyLocalTrimUi(next);
          if (tr.id) sendCmd({ cmd: 'setSongTrim', trackId: tr.id, db: tr.trimDb, commit: true });
        };

        rng.addEventListener('pointerdown', () => { draggingTrimTrackId = tr.id || String(idx); });
        rng.addEventListener('touchstart',  () => { draggingTrimTrackId = tr.id || String(idx); }, { passive: true });
        rng.addEventListener('pointerup',   () => { draggingTrimTrackId = null; });
        rng.addEventListener('pointercancel', () => { draggingTrimTrackId = null; });
        rng.addEventListener('touchend',    () => { draggingTrimTrackId = null; });
        rng.addEventListener('input', e => {
          const val = parseFloat(e.target.value);
          applyLocalTrimUi(val);
          if (tr.id) sendCmd({ cmd: 'setSongTrim', trackId: tr.id, db: tr.trimDb, commit: false });
        });
        rng.addEventListener('change', e => {
          draggingTrimTrackId = null;
          const val = parseFloat(e.target.value);
          applyLocalTrimUi(val);
          rng.value = String(tr.trimDb);
          if (tr.id) sendCmd({ cmd: 'setSongTrim', trackId: tr.id, db: tr.trimDb, commit: true });
        });
        rng.addEventListener('dblclick', () => {
          draggingTrimTrackId = null;
          rng.value = '0';
          applyLocalTrimUi(0);
          if (tr.id) sendCmd({ cmd: 'setSongTrim', trackId: tr.id, db: 0, commit: true });
        });
        minusBtn.onclick = () => stepTrim(-0.5);
        plusBtn.onclick  = () => stepTrim(0.5);
        zeroBtn.onclick = () => {
          draggingTrimTrackId = null;
          rng.value = '0';
          applyLocalTrimUi(0);
          if (tr.id) sendCmd({ cmd: 'setSongTrim', trackId: tr.id, db: 0, commit: true });
        };
      });

      mixBox.appendChild(body);
      list.appendChild(mixBox);

      headBtn.onclick = () => {
        songMixOpen = !songMixOpen;
        body.classList.toggle('hidden', !songMixOpen);
        const lbl = $('songMixToggleLbl');
        if (lbl) lbl.innerHTML = songMixOpen ? 'Einklappen &#9652;' : 'Aufklappen &#9662;';
      };
      toolbar.querySelector('#btnResetAllTrims').onclick = () => {
        draggingTrimTrackId = null;
        sendCmd({ cmd: 'resetSongTrims' });
      };
    }
  }

  function escHtml(s) {
    return String(s || '').replace(/[&<>"']/g, c => ({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
  }

  function isContainerScrollable(container) {
    if (!container) return false;
    const style = window.getComputedStyle(container);
    return (style.overflowY === 'auto' || style.overflowY === 'scroll')
        && container.scrollHeight > container.clientHeight + 4;
  }

  function scrollContainerToEl(container, el, alignTop) {
    if (!container || !el) return;
    if (isContainerScrollable(container)) {
      const cRect = container.getBoundingClientRect();
      const eRect = el.getBoundingClientRect();
      const relTop = (eRect.top - cRect.top) + container.scrollTop;
      const targetTop = alignTop
        ? Math.max(0, relTop - 4)
        : Math.max(0, relTop - (container.clientHeight * 0.30));
      container.scrollTo({ top: targetTop, behavior: 'smooth' });
    } else {
      const eRect = el.getBoundingClientRect();
      const absTop = eRect.top + window.scrollY;
      const targetTop = alignTop
        ? Math.max(0, absTop - 12)
        : Math.max(0, absTop - (window.innerHeight * 0.30));
      window.scrollTo({ top: targetTop, behavior: 'smooth' });
    }
  }

  function updateScrollTopButton() {
    const btn = $('btnScrollTop');
    if (!btn) return;
    const list = $('songList');
    const pageScrolled = window.scrollY > 100;
    const listScrolledOnly = !pageScrolled
      && document.documentElement.scrollHeight <= window.innerHeight + 8
      && list && list.scrollTop > 180;
    btn.classList.toggle('visible', !!(pageScrolled || listScrolledOnly));
  }

  function syncSearchClearBtn() {
    const inp = $('searchInput');
    const btn = $('btnClearSearch');
    if (inp && btn) btn.disabled = inp.value.length === 0;
  }

  function formatPlaylistMeta(songs, rounds) {
    const s = songs || 0;
    const r = rounds || 0;
    const sTxt = s + (s === 1 ? ' Song' : ' Songs');
    const rTxt = r > 0 ? (' \u2022 ' + r + (r === 1 ? ' Runde' : ' Runden')) : '';
    return sTxt + rTxt;
  }

  function renderPlaylistModal() {
    if (!state) return;
    const listEl = $('plModalList');
    const pls = state.playlists || [];
    listEl.innerHTML = '';
    if (!pls.length) {
      listEl.innerHTML = '<div style="color:var(--muted);padding:16px;text-align:center">Keine Playlists vorhanden.</div>';
      return;
    }
    pls.forEach(p => {
      const isCur = (typeof state.activePlaylistIndex === 'number' && p.index === state.activePlaylistIndex);
      const btn = document.createElement('button');
      btn.type = 'button';
      btn.className = 'pl-option' + (isCur ? ' active' : '');
      const meta = formatPlaylistMeta(p.songCount, p.roundCount);
      btn.innerHTML = `
        <span class="pl-option-info">
          <span class="pl-option-name">${escHtml(p.name)}</span>
          <span class="pl-option-meta">${escHtml(meta)}</span>
        </span>
        ${isCur ? '<span class="pl-option-badge">AKTIV &#10003;</span>' : ''}
      `;
      btn.onclick = () => {
        $('songList')._lastScrolledSig = '';
        closePlaylistModal();
        if (!isCur) sendCmd({ cmd: 'selectActivePlaylist', index: p.index });
      };
      listEl.appendChild(btn);
    });
  }

  function openPlaylistModal() {
    if (!state || !(state.playlists || []).length) return;
    renderPlaylistModal();
    $('plModal').classList.add('open');
  }

  function closePlaylistModal() {
    $('plModal').classList.remove('open');
  }
)STAGEHTML"
      + R"STAGEHTML(
  function renderSongList() {
    if (!state) return;
    const q = $('searchInput').value.trim().toLowerCase();
    const list = $('songList');
    const rBar = $('roundBar');
    list.innerHTML = '';
    rBar.innerHTML = '';

    $('tabPlaylist').className = 'tab-btn ' + (viewTab === 'playlist' ? 'active-green' : '');
    $('tabLibrary').className  = 'tab-btn ' + (viewTab === 'library'  ? 'active-cyan'  : '');
    $('tabLibrary').textContent = `Bibliothek (${(state.library || []).length})`;
    $('tabPlaylist').textContent = 'Playlist';

    const pls = state.playlists || [];
    const plRow = $('plPickerRow');
    if (viewTab === 'playlist') {
      plRow.classList.remove('hidden');
      if (pls.length > 0) {
        const activePl = pls.find(p => p.index === state.activePlaylistIndex) || pls[0];
        $('plPickerName').textContent = activePl.name || state.activePlaylistName || 'Playlist';
        $('plPickerMeta').textContent = formatPlaylistMeta(activePl.songCount, activePl.roundCount);
        $('plPickerBtn').disabled = false;
        $('plPickerAction').style.display = '';
      } else {
        $('plPickerName').textContent = 'Keine Playlist';
        $('plPickerMeta').textContent = 'Am StagePlayer-PC eine Playlist anlegen';
        $('plPickerBtn').disabled = true;
        $('plPickerAction').style.display = 'none';
      }
    } else {
      plRow.classList.add('hidden');
    }

    if (viewTab === 'playlist') {
      (state.rounds || []).forEach((rd, idx) => {
        const btn = document.createElement('button');
        btn.className = 'round-chip';
        btn.textContent = rd.title;
        btn.onclick = () => {
          sendCmd({ cmd: 'jumpRound', roundIndex: idx });
          const target = document.getElementById('roundRow_' + rd.uid);
          if (target) scrollContainerToEl(list, target, true);
        };
        rBar.appendChild(btn);
      });

      const rows = state.playlistRows || [];
      if (!rows.length) {
        list.innerHTML = '<div style="color:var(--muted);padding:16px;text-align:center">Keine Einträge in der aktiven Playlist.</div>';
        return;
      }
      const libMatchCount = (!state.activePlaylistUid && state.folderKey)
        ? rows.filter(r => !r.isRound && r.folder === state.folderKey).length
        : 0;
      const hasExplicitFocus = !state.activePlaylistUid && !!state.focusedPlaylistUid &&
        rows.some(r => !r.isRound && r.folder === state.folderKey && r.uid === state.focusedPlaylistUid);
      let assignedFallbackFocus = false;
      let targetScrollEl = null;

      rows.forEach(row => {
        if (row.isRound) {
          if (q && !row.roundTitle.toLowerCase().includes(q)) return;
          const b = document.createElement('div');
          b.className = 'round-banner';
          b.id = 'roundRow_' + row.uid;
          b.textContent = '━━  ' + row.roundTitle.toUpperCase() + '  ━━';
          b.onclick = () => {
            const idx = (state.rounds || []).findIndex(r => r.uid === row.uid);
            if (idx >= 0) sendCmd({ cmd: 'jumpRound', roundIndex: idx });
          };
          list.appendChild(b);
          return;
        }
        if (q && !row.title.toLowerCase().includes(q) && !String(row.ordinal).includes(q)) return;
        const isExact = !!(state.activePlaylistUid && row.uid === state.activePlaylistUid);
        const isLibMatch = !!(!state.activePlaylistUid && state.folderKey && row.folder === state.folderKey);
        const isFocusedTarget = isExact || (isLibMatch && (hasExplicitFocus ? (row.uid === state.focusedPlaylistUid) : !assignedFallbackFocus));
        if (isLibMatch && !hasExplicitFocus && !assignedFallbackFocus) assignedFallbackFocus = true;
        const isSecondaryDup = isLibMatch && !isFocusedTarget;
        const isActiveAny = isFocusedTarget || isSecondaryDup;

        const isQueuedExact = !!(state.queuedUid && row.uid === state.queuedUid);
        const isQueuedByFolder = !!(!state.queuedUid && state.queuedFolder && row.folder === state.queuedFolder);
        const isQueued = !isActiveAny && (isQueuedExact || isQueuedByFolder);

        const el = document.createElement('div');
        el.className = 'song-row' + (isFocusedTarget ? ' active' : (isSecondaryDup ? ' active-dup' : (isQueued ? ' queued' : '')));
        let badgeHtml = '';
        if (isQueued) {
          badgeHtml = '<span class="queue-badge">VORGEMERKT</span>';
        } else if (isFocusedTarget && isLibMatch && libMatchCount > 1) {
          badgeHtml = `<span class="dup-badge focus">AKTIV &bull; ${libMatchCount}&times;</span>`;
        } else if (isSecondaryDup && libMatchCount > 1) {
          badgeHtml = `<span class="dup-badge">${libMatchCount}&times;</span>`;
        }
        el.innerHTML = `<span class="song-row-nr">${String(row.ordinal).padStart(3,'0')}</span><span class="song-row-name">${escHtml(row.title)}</span>${badgeHtml}`;
        el.onclick = () => {
          if (state.playing && state.switchMode === 2) { showToast('Songwechsel gesperrt (erst STOPP drücken)'); return; }
          sendCmd({ cmd: 'selectPlaylist', folder: row.folder, uid: row.uid, ordinal: row.ordinal });
        };
        list.appendChild(el);
        if (isFocusedTarget) targetScrollEl = el;
        else if (isActiveAny && !targetScrollEl) targetScrollEl = el;
      });

      if (targetScrollEl && !q) {
        const plIdxStr = (typeof state.activePlaylistIndex === 'number') ? String(state.activePlaylistIndex) : '-1';
        const keySig = plIdxStr + '|' + (state.activePlaylistUid || '') + '|' + (state.focusedPlaylistUid || '') + '|' + (state.folderKey || '');
        if (list._lastScrolledSig !== keySig) {
          list._lastScrolledSig = keySig;
          if (hasRenderedPlaylistOnce || isContainerScrollable(list)) {
            scrollContainerToEl(list, targetScrollEl, false);
          }
        }
      }
      hasRenderedPlaylistOnce = true;
)STAGEHTML"
      + R"STAGEHTML(    } else {
      const lib = state.library || [];
      lib.forEach(item => {
        if (q && !item.title.toLowerCase().includes(q) && !String(item.id).includes(q)) return;
        const isActive = !state.activePlaylistUid && item.folder === state.folderKey;
        const isQueued = !isActive && state.queuedFolder && item.folder === state.queuedFolder;
        const el = document.createElement('div');
        el.className = 'song-row' + (isActive ? ' active' : (isQueued ? ' queued' : ''));
        const qHtml = isQueued ? '<span class="queue-badge">VORGEMERKT</span>' : '';
        el.innerHTML = `<span class="song-row-name">${escHtml(item.title)}</span>${qHtml}`;
        el.onclick = () => {
          if (state.playing && state.switchMode === 2) { showToast('Songwechsel gesperrt (erst STOPP drücken)'); return; }
          sendCmd({ cmd: 'selectLibrary', folder: item.folder });
        };
        list.appendChild(el);
      });
    }
    updateScrollTopButton();
  }

  function disarmWebStart() {
    startArmedUntil = 0;
    if (startArmTimer) {
      clearTimeout(startArmTimer);
      startArmTimer = null;
    }
    const b = $('btnStart');
    if (b) {
      b.className = 'btn btn-start' + (state && state.playing ? ' active' : '');
      b.textContent = 'START';
    }
  }

  function applyFullState(newState) {
    const nextTitle = newState.songTitle || '';
    const songChanged = (lastWebSongTitle !== '' && lastWebSongTitle !== nextTitle);
    lastWebSongTitle = nextTitle;
    state = newState;
    if (state.playing || !state.liveLock || songChanged) {
      disarmWebStart();
    }
    $('ledAudio').className = 'led ' + (state.audioActive ? 'on-green' : 'on-red');
    $('lblAudio').textContent = state.audioSummary || 'Audio';
    const lockPill = $('pillLiveLock');
    if (lockPill) lockPill.style.display = state.liveLock ? 'inline-flex' : 'none';
    const hwEl = $('hwAlertBanner');
    if (hwEl) {
      const msg = String(state.hwAlert || '').trim();
      hwEl.textContent = msg ? ('HARDWARE-WARNUNG: ' + msg) : '';
      hwEl.classList.toggle('show', msg.length > 0);
    }
    const redPill = $('pillRedundancy');
    if (redPill) {
      const rRole = String(state.redundancyRole || '').trim();
      redPill.style.display = rRole.length > 0 ? 'inline-flex' : 'none';
      redPill.textContent = rRole;
      redPill.className = 'pill ' + (state.redundancyAlert ? 'warn-red' : 'warn-amber');
    }
    const redBanner = $('redAlertBanner');
    if (redBanner) {
      const rMsg = String(state.redundancyBanner || '').trim();
      const showRed = !!(state.redundancyAlert && rMsg.length > 0);
      redBanner.textContent = showRed ? rMsg : '';
      redBanner.classList.toggle('show', showRed);
    }
    if (!state.playing) {
      $('midiStopBanner').classList.remove('show');
      $('lblMode').textContent = 'MIDI: 2\u00d7 STOPP';
      $('lblMode').style.color = 'var(--green)';
    }

    $('heroCard').classList.toggle('playing', !!state.playing);
    $('songTitle').textContent = state.songTitle || 'Kein Song geladen';

    const badges = $('songBadges');
    badges.innerHTML = '';
    if (state.queuedTitle) {
      badges.innerHTML += `<span class="mini-badge lock">N&auml;chster Song: ${escHtml(state.queuedTitle)}</span>`;
    }
    if (state.switchMode === 2) badges.innerHTML += '<span class="mini-badge lock">GESPERRT IM LAUF</span>';
    else if (state.switchMode === 1) badges.innerHTML += '<span class="mini-badge speed">NACH STOPP (QUEUE)</span>';
    if (Math.abs((state.speed || 1) - 1) >= 0.005)
      badges.innerHTML += `<span class="mini-badge speed">Tempo ${Math.round(state.speed * 100)}%</span>`;
    if (state.hasStartCue) badges.innerHTML += `<span class="mini-badge">IN ${state.startCue.toFixed(2)}s</span>`;
    if (state.hasEndCue)   badges.innerHTML += `<span class="mini-badge">OUT ${state.endCue.toFixed(2)}s</span>`;

    if (Date.now() > startArmedUntil) {
      $('btnStart').className = 'btn btn-start' + (state.playing ? ' active' : '');
      $('btnStart').textContent = 'START';
    }
    if (Date.now() > stopArmedUntil) {
      $('btnStop').className = 'btn btn-stop';
      $('btnStop').textContent = state.hasStartCue ? 'STOPP (IN)' : 'STOPP (00:00)';
    }

    const micBtn = $('btnMicBoost');
    if (micBtn) {
      if (!state.micBoostConfigured) {
        micBtn.className = 'btn btn-mic-boost hidden';
      } else if (state.micBoostError) {
        micBtn.className = 'btn btn-mic-boost error';
        micBtn.textContent = 'WING-FEHLER! Tippen zum Wiederholen (' + (state.micBoostChannels || '') + ')';
      } else if (state.micBoostActive) {
        const dbTxt = Number(state.micBoostDb || 0).toFixed(1);
        micBtn.className = 'btn btn-mic-boost active';
        micBtn.textContent = `ANSAGE +${dbTxt} dB (${state.micBoostChannels || ''}) \u2013 Tippen f\u00fcr NORMAL`;
      } else {
        const autoTxt = state.micBoostAuto ? 'Auto' : 'Manuell';
        micBtn.className = 'btn btn-mic-boost normal';
        micBtn.textContent = `MIC NORMAL (${state.micBoostChannels || ''}, ${autoTxt}) \u2013 Tippen f\u00fcr ANSAGE`;
      }
    }

    if (!draggingTrimTrackId) renderMixerStructure();
    renderSongList();
    if ($('plModal').classList.contains('open')) renderPlaylistModal();
    drawWaveform(state.pos || 0);
  }

  function linToPct(v) {
    if (v <= 0.0005) return 0;
    const db = 20 * Math.log10(v);
    return Math.max(0, Math.min(100, ((db + 60) / 60) * 100));
  }

  function applyTelemetry(t) {
    if (!state) return;
    state.pos = t.pos;
    state.playing = t.playing;

    $('timeElapsed').textContent = fmtTime(t.pos, false);
    $('timeRem').textContent = fmtTime(t.rem, true);
    $('heroCard').classList.toggle('playing', !!t.playing);
    if (t.playing && startArmedUntil > 0) {
      disarmWebStart();
    }
    if (Date.now() > startArmedUntil) {
      $('btnStart').className = 'btn btn-start' + (t.playing ? ' active' : '');
    }

    $('ledMidiIn').className  = 'led ' + (t.midiIn  > 0.15 ? 'on-cyan'  : '');
    $('ledMidiOut').className = 'led ' + (t.midiOut > 0.15 ? 'on-green' : '');

    const diagPill = $('pillDiag');
    if (diagPill) {
      const hasX = (t.xruns || 0) > 0;
      const hasC = !!t.clip;
      if (hasC || hasX) {
        diagPill.style.display = 'inline-flex';
        diagPill.textContent = (hasC && hasX) ? `CLIP • XRUN ${t.xruns}` : (hasC ? 'CLIP' : `XRUN ${t.xruns}`);
      } else {
        diagPill.style.display = 'none';
      }
    }

    const stopArm = (t.playing && t.stopArm > 0) ? t.stopArm : 0;
    if (stopArm > 0) {
      $('midiStopSec').textContent = stopArm.toFixed(1);
      $('midiStopBanner').classList.add('show');
      $('lblMode').textContent = 'STOPP? ' + stopArm.toFixed(1) + 's';
      $('lblMode').style.color = 'var(--amber)';
    } else {
      $('midiStopBanner').classList.remove('show');
      $('lblMode').textContent = 'MIDI: 2\u00d7 STOPP';
      $('lblMode').style.color = 'var(--green)';
    }

    const mL = t.mL || [];
    const mR = t.mR || [];
    for (let i = 0; i < mL.length; i++) {
      const pL = linToPct(mL[i]);
      const pR = linToPct(mR[i] || 0);
      const elL = $(`mL_${i}`);
      const elR = $(`mR_${i}`);
      if (elL) {
        elL.style.width = pL + '%';
        elL.style.background = pL > 94 ? 'var(--red)' : (pL > 78 ? 'var(--amber)' : 'var(--green)');
      }
      if (elR) {
        elR.style.width = pR + '%';
        elR.style.background = pR > 94 ? 'var(--red)' : (pR > 78 ? 'var(--amber)' : 'var(--green)');
      }
    }
    const midiLeds = t.midiLeds || [];
    for (let i = 0; i < midiLeds.length; i++) {
      const mEl = $(`midiLed_${i}`);
      if (mEl) mEl.className = 'led' + (midiLeds[i] > 0.12 ? ' on-cyan' : '');
    }
    drawWaveform(t.pos);
  }

  $('btnStart').onclick = () => {
    if (state && state.liveLock && !state.playing) {
      const now = Date.now();
      if (now > startArmedUntil) {
        startArmedUntil = now + 2600;
        $('btnStart').className = 'btn btn-start armed';
        $('btnStart').textContent = 'TIPPE ZUM STARTEN!';
        clearTimeout(startArmTimer);
        startArmTimer = setTimeout(() => {
          disarmWebStart();
        }, 2650);
        return;
      }
    }
    disarmWebStart();
    sendCmd({ cmd: 'start' });
  };
  $('btnStop').onclick = () => {
    disarmWebStart();
    if (state && state.playing) {
      const now = Date.now();
      if (now > stopArmedUntil) {
        stopArmedUntil = now + 2600;
        $('btnStop').className = 'btn btn-stop armed';
        $('btnStop').textContent = 'TIPPE ZUM STOPPEN!';
        clearTimeout(stopArmTimer);
        stopArmTimer = setTimeout(() => {
          stopArmedUntil = 0;
          $('btnStop').className = 'btn btn-stop';
          $('btnStop').textContent = (state && state.hasStartCue) ? 'STOPP (IN)' : 'STOPP (00:00)';
        }, 2650);
        return;
      }
    }
    stopArmedUntil = 0;
    $('btnStop').className = 'btn btn-stop';
    sendCmd({ cmd: 'stop' });
  };
  if ($('btnMicBoost')) {
    $('btnMicBoost').onclick = () => sendCmd({ cmd: 'toggleMicBoost' });
  }
  $('plPickerBtn').onclick = () => openPlaylistModal();
  $('plModalClose').onclick = () => closePlaylistModal();
  $('plModal').onclick = e => { if (e.target === $('plModal')) closePlaylistModal(); };
  document.addEventListener('keydown', e => { if (e.key === 'Escape') closePlaylistModal(); });

  $('tabPlaylist').onclick = () => { viewTab = 'playlist'; renderSongList(); };
  $('tabLibrary').onclick  = () => { viewTab = 'library';  renderSongList(); };
  $('searchInput').oninput = () => { syncSearchClearBtn(); renderSongList(); };
  $('btnClearSearch').onclick = () => {
    $('searchInput').value = '';
    syncSearchClearBtn();
    renderSongList();
  };
  $('btnScrollTop').onclick = () => {
    if (window.scrollY > 10) {
      window.scrollTo({ top: 0, behavior: 'smooth' });
    } else {
      const list = $('songList');
      if (list && list.scrollTop > 0) list.scrollTo({ top: 0, behavior: 'smooth' });
    }
  };
  window.addEventListener('scroll', updateScrollTopButton, { passive: true });
  window.addEventListener('resize', updateScrollTopButton);
  $('songList').addEventListener('scroll', updateScrollTopButton, { passive: true });
  syncSearchClearBtn();
  updateScrollTopButton();

  let wsConnected = false;
  let wasOffline = false;
  let reconnectAttempt = 0;
  let reconnectTimer = null;
  let lastServerMsgAt = Date.now();

  function setOfflineState(offline, reason) {
    const banner = $('offlineBanner');
    if (offline) {
      wasOffline = true;
      document.body.classList.add('is-offline');
      if (banner) banner.classList.add('show');
      const sub = $('offlineSub');
      if (sub) {
        const tryTxt = reconnectAttempt > 0 ? ` (Versuch #${reconnectAttempt})` : '';
        sub.textContent = (reason || 'WLAN prüfen – automatischer Reconnect läuft') + tryTxt;
      }
      $('ledWs').className = 'led on-red';
    } else {
      document.body.classList.remove('is-offline');
      if (banner) banner.classList.remove('show');
      $('ledWs').className = 'led on-green';
      if (wasOffline) {
        wasOffline = false;
        showToast('Verbindung zum Audio-PC wiederhergestellt');
      }
      reconnectAttempt = 0;
    }
  }

  function scheduleReconnect() {
    if (reconnectTimer) return;
    reconnectAttempt += 1;
    setOfflineState(true, 'WLAN prüfen – automatischer Reconnect läuft');
    reconnectTimer = setTimeout(() => {
      reconnectTimer = null;
      connect();
    }, 1400);
  }

  function forceReconnect() {
    if (reconnectTimer) {
      clearTimeout(reconnectTimer);
      reconnectTimer = null;
    }
    try { if (ws) ws.close(); } catch(e) {}
    connect();
  }

  if ($('btnReconnectNow')) $('btnReconnectNow').onclick = () => forceReconnect();
  window.addEventListener('offline', () => setOfflineState(true, 'Gerät ist offline (kein WLAN)'));
  window.addEventListener('online',  () => forceReconnect());
  setInterval(() => {
    if (wsConnected && (Date.now() - lastServerMsgAt > 3500)) {
      wsConnected = false;
      setOfflineState(true, 'Keine Antwort vom Audio-PC (Timeout)');
      try { if (ws) ws.close(); } catch(e) {}
    }
  }, 1000);

  function connect() {
    if (reconnectTimer) {
      clearTimeout(reconnectTimer);
      reconnectTimer = null;
    }
    const proto = location.protocol === 'https:' ? 'wss:' : 'ws:';
    try {
      ws = new WebSocket(`${proto}//${location.host}/ws`);
    } catch(e) {
      scheduleReconnect();
      return;
    }
    ws.onopen = () => {
      wsConnected = true;
      lastServerMsgAt = Date.now();
      setOfflineState(false);
    };
    ws.onclose = () => {
      wsConnected = false;
      scheduleReconnect();
    };
    ws.onerror = () => { try { ws.close(); } catch(e){} };
    ws.onmessage = ev => {
      lastServerMsgAt = Date.now();
      try {
        const msg = JSON.parse(ev.data);
        if (msg.type === 'state') applyFullState(msg);
        else if (msg.type === 'telemetry') applyTelemetry(msg);
        else if (msg.type === 'notice' && msg.text) showToast(msg.text);
      } catch (e) {}
    };
  }
  connect();
})();
</script>
</body>
</html>
)STAGEHTML";
    return html.c_str();
}

} // namespace stage
