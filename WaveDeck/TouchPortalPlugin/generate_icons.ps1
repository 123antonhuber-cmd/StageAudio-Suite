$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem

$code = @"
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Drawing.Text;
using System.IO;

public static class WaveDeckIconGenerator
{
    private static readonly Color Cyan = Color.FromArgb(56, 189, 248);
    private static readonly Color CyanDark = Color.FromArgb(14, 42, 68);
    private static readonly Color Emerald = Color.FromArgb(16, 185, 129);
    private static readonly Color EmeraldDark = Color.FromArgb(12, 46, 38);
    private static readonly Color Amber = Color.FromArgb(245, 158, 11);
    private static readonly Color AmberBright = Color.FromArgb(251, 191, 36);
    private static readonly Color AmberDark = Color.FromArgb(58, 34, 8);
    private static readonly Color Red = Color.FromArgb(244, 63, 94);
    private static readonly Color RedDark = Color.FromArgb(64, 16, 26);
    private static readonly Color Slate = Color.FromArgb(203, 213, 225);
    private static readonly Color SlateDark = Color.FromArgb(22, 28, 40);
    private static readonly Color Violet = Color.FromArgb(168, 85, 247);
    private static readonly Color VioletDark = Color.FromArgb(44, 22, 68);

    private static void AddIcon(
        List<KeyValuePair<string, string>> created,
        string outDir,
        string name,
        Color accent,
        Color bgTint,
        bool activeGlow,
        Action<Graphics, Color> drawSymbol,
        string badge)
    {
        string file = Path.Combine(outDir, name + ".png");
        using (var bmp = RenderTile(accent, bgTint, activeGlow, drawSymbol, badge))
        {
            bmp.Save(file, ImageFormat.Png);
        }
        created.Add(new KeyValuePair<string, string>(name, file));
    }

    public static List<string> GenerateAll(string outDir, string previewPath)
    {
        Directory.CreateDirectory(outDir);
        var created = new List<KeyValuePair<string, string>>();

        // --- 1. PLAY / PAUSE / STOP / TRANSPORT (Cyan = Instanz 1, Gruen = Instanz 2, Aktiv) ---
        AddIcon(created, outDir, "01_play_cyan",        Cyan,    CyanDark,    false, DrawPlay, "1");
        AddIcon(created, outDir, "01_play_gruen",       Emerald, EmeraldDark, false, DrawPlay, "2");
        AddIcon(created, outDir, "01_play_aktiv",       Emerald, EmeraldDark, true,  DrawPlay, "ON");

        AddIcon(created, outDir, "02_pause_cyan",       Cyan,    CyanDark,    false, DrawPause, "1");
        AddIcon(created, outDir, "02_pause_gruen",      Emerald, EmeraldDark, false, DrawPause, "2");
        AddIcon(created, outDir, "02_pause_aktiv",      Amber,   AmberDark,   true,  DrawPause, "II");

        AddIcon(created, outDir, "03_playpause_cyan",   Cyan,    CyanDark,    false, DrawPlayPause, "1");
        AddIcon(created, outDir, "03_playpause_gruen",  Emerald, EmeraldDark, false, DrawPlayPause, "2");

        AddIcon(created, outDir, "04_stop_cyan",        Cyan,    CyanDark,    false, DrawStop, "1");
        AddIcon(created, outDir, "04_stop_gruen",       Emerald, EmeraldDark, false, DrawStop, "2");
        AddIcon(created, outDir, "04_stop_rot",         Red,     RedDark,     false, DrawStop, null);

        AddIcon(created, outDir, "05_prev_track_cyan",  Cyan,    CyanDark,    false, DrawPrevTrack, "1");
        AddIcon(created, outDir, "05_prev_track_gruen", Emerald, EmeraldDark, false, DrawPrevTrack, "2");
        AddIcon(created, outDir, "06_next_track_cyan",  Cyan,    CyanDark,    false, DrawNextTrack, "1");
        AddIcon(created, outDir, "06_next_track_gruen", Emerald, EmeraldDark, false, DrawNextTrack, "2");

        // --- 2. UEBERBLENDEN (CROSSFADE) & FADE OUT ---
        AddIcon(created, outDir, "07_crossfade_cyan",   Cyan,    CyanDark,    false, DrawCrossfade, "1");
        AddIcon(created, outDir, "07_crossfade_gruen",  Emerald, EmeraldDark, false, DrawCrossfade, "2");
        AddIcon(created, outDir, "07_crossfade_aktiv",  Cyan,    CyanDark,    true,  DrawCrossfade, "XF");

        AddIcon(created, outDir, "08_fadeout_amber",    Amber,       AmberDark, false, DrawFadeOut, null);
        AddIcon(created, outDir, "08_fadeout_aktiv",    AmberBright, AmberDark, true,  DrawFadeOut, "FADE");

        // --- 3. MODERATION (NORMAL / REDUZIERT) & MUTE ---
        AddIcon(created, outDir, "09_moderation_normal", Slate,       SlateDark, false, DrawMicrophoneNormal, "NORM");
        AddIcon(created, outDir, "09_moderation_aktiv",  AmberBright, AmberDark, true,  DrawMicrophoneDuck,   "MOD");
        AddIcon(created, outDir, "10_mute_ton_ein",      Cyan,        CyanDark,  false, DrawSpeakerOn,        null);
        AddIcon(created, outDir, "10_mute_stumm_aktiv",  Red,         RedDark,   true,  DrawSpeakerMuted,     "MUTE");

        // --- 4. CUE-STEUERUNG ---
        AddIcon(created, outDir, "11_cue_prev",  AmberBright, AmberDark, false, DrawCuePrev,  "CUE");
        AddIcon(created, outDir, "11_cue_next",  AmberBright, AmberDark, false, DrawCueNext,  "CUE");
        AddIcon(created, outDir, "11_cue_start", AmberBright, AmberDark, false, DrawCueStart, "START");
        AddIcon(created, outDir, "11_cue_add",   AmberBright, AmberDark, true,  DrawCueAdd,   "+CUE");

        // --- 5. TITELENDE-MODI ---
        AddIcon(created, outDir, "12_ende_auto_weiter",     Emerald, EmeraldDark, false, DrawEndAutoNext,  "AUTO");
        AddIcon(created, outDir, "12_ende_stopp",           Red,     RedDark,     false, DrawEndStop,      "STOP");
        AddIcon(created, outDir, "12_ende_naechster_pause", Amber,   AmberDark,   false, DrawEndNextPause, "WAIT");

        // --- 6. LAUTSTAERKE, GAIN, EQ ---
        AddIcon(created, outDir, "13_volume_plus",   Cyan,   CyanDark,   false, DrawVolumePlus,  "+");
        AddIcon(created, outDir, "13_volume_minus",  Cyan,   CyanDark,   false, DrawVolumeMinus, "-");
        AddIcon(created, outDir, "13_slider_volume", Cyan,   CyanDark,   false, DrawFader,       "VOL");
        AddIcon(created, outDir, "13_slider_gain",   Violet, VioletDark, false, DrawGainKnob,    "GAIN");
        AddIcon(created, outDir, "13_equalizer",     Cyan,   CyanDark,   false, DrawEqualizer,   "EQ");

        // --- 7. RESTZEIT-WARNUNGEN & INFO-KACHELN ---
        AddIcon(created, outDir, "14_restzeit_normal",       Cyan,        CyanDark,    false, DrawClock,      null);
        AddIcon(created, outDir, "14_restzeit_warnung_gelb", AmberBright, AmberDark,   true,  DrawClockAlert, "<20s");
        AddIcon(created, outDir, "14_restzeit_kritisch_rot", Red,         RedDark,     true,  DrawClockAlert, "<10s");
        AddIcon(created, outDir, "15_info_aktueller_titel",  Cyan,        CyanDark,    false, DrawMusicNote,  "NOW");
        AddIcon(created, outDir, "15_info_naechster_titel",  AmberBright, AmberDark,   false, DrawUpNext,     "NEXT");
        AddIcon(created, outDir, "15_info_playlist",         Emerald,     EmeraldDark, false, DrawPlaylist,   "LIST");

        // --- 8. INSTANZ-BADGES & LOGO ---
        AddIcon(created, outDir, "16_deck_1_cyan",   Cyan,    CyanDark,    true, delegate(Graphics g, Color c) { DrawBigText(g, "1", c); }, "DECK 1");
        AddIcon(created, outDir, "16_deck_2_gruen",  Emerald, EmeraldDark, true, delegate(Graphics g, Color c) { DrawBigText(g, "2", c); }, "DECK 2");
        AddIcon(created, outDir, "16_deck_beide",    Violet,  VioletDark,  true, DrawDualDeck, "1 + 2");
        AddIcon(created, outDir, "16_wavedeck_logo", Cyan,    CyanDark,    true, DrawWaveLogo, "WD");

        BuildPreviewSheet(created, previewPath);

        var paths = new List<string>();
        foreach (var item in created) paths.Add(item.Value);
        return paths;
    }

    private static Bitmap RenderTile(Color accent, Color bgTint, bool activeGlow, Action<Graphics, Color> drawSymbol, string badge)
    {
        const int sz = 256;
        var bmp = new Bitmap(sz, sz, PixelFormat.Format32bppArgb);
        using (var g = Graphics.FromImage(bmp))
        {
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.PixelOffsetMode = PixelOffsetMode.HighQuality;
            g.TextRenderingHint = TextRenderingHint.AntiAliasGridFit;
            g.Clear(Color.Transparent);

            var rect = new RectangleF(10, 10, sz - 20, sz - 20);
            using (var path = RoundedRect(rect, 38))
            {
                Color topCol = activeGlow ? Blend(bgTint, accent, 0.34f) : Blend(bgTint, Color.FromArgb(30, 38, 52), 0.35f);
                Color botCol = Blend(bgTint, Color.FromArgb(8, 10, 15), 0.55f);
                using (var bgBrush = new LinearGradientBrush(rect, topCol, botCol, LinearGradientMode.Vertical))
                {
                    g.FillPath(bgBrush, path);
                }

                if (activeGlow)
                {
                    using (var gp = new GraphicsPath())
                    {
                        gp.AddEllipse(24, 24, sz - 48, sz - 48);
                        using (var pgb = new PathGradientBrush(gp))
                        {
                            pgb.CenterColor = Color.FromArgb(95, accent);
                            pgb.SurroundColors = new Color[] { Color.FromArgb(0, accent) };
                            g.SetClip(path);
                            g.FillPath(pgb, gp);
                            g.ResetClip();
                        }
                    }
                }

                var glassRect = new RectangleF(14, 14, sz - 28, 90);
                using (var glassPath = RoundedRect(glassRect, 32))
                using (var glassBrush = new LinearGradientBrush(glassRect, Color.FromArgb(26, 255, 255, 255), Color.FromArgb(0, 255, 255, 255), LinearGradientMode.Vertical))
                {
                    g.SetClip(path);
                    g.FillPath(glassBrush, glassPath);
                    g.ResetClip();
                }

                float borderW = activeGlow ? 7f : 4.5f;
                Color borderCol = activeGlow ? accent : Color.FromArgb(185, accent);
                using (var pen = new Pen(borderCol, borderW))
                {
                    g.DrawPath(pen, path);
                }
            }

            Color symCol = activeGlow ? Color.White : accent;
            drawSymbol(g, symCol);

            if (!string.IsNullOrEmpty(badge))
            {
                using (var font = new Font("Segoe UI", 19, FontStyle.Bold, GraphicsUnit.Pixel))
                {
                    var textSz = g.MeasureString(badge, font);
                    float pw = Math.Max(38, textSz.Width + 14);
                    float ph = 28;
                    var pillRect = new RectangleF(sz - pw - 22, sz - ph - 20, pw, ph);
                    using (var pillPath = RoundedRect(pillRect, 9))
                    using (var fill = new SolidBrush(activeGlow ? accent : Color.FromArgb(220, 12, 16, 24)))
                    using (var border = new Pen(accent, 2.2f))
                    using (var txtBrush = new SolidBrush(activeGlow ? Color.FromArgb(12, 16, 24) : accent))
                    {
                        g.FillPath(fill, pillPath);
                        g.DrawPath(border, pillPath);
                        var sf = new StringFormat { Alignment = StringAlignment.Center, LineAlignment = StringAlignment.Center };
                        g.DrawString(badge, font, txtBrush, pillRect, sf);
                    }
                }
            }
        }
        return bmp;
    }

    private static void DrawPlay(Graphics g, Color c)
    {
        var pts = new PointF[] { new PointF(94, 68), new PointF(186, 128), new PointF(94, 188) };
        using (var b = new SolidBrush(c)) g.FillPolygon(b, pts);
    }

    private static void DrawPause(Graphics g, Color c)
    {
        using (var b = new SolidBrush(c))
        using (var p1 = RoundedRect(new RectangleF(80, 68, 34, 120), 9))
        using (var p2 = RoundedRect(new RectangleF(142, 68, 34, 120), 9))
        {
            g.FillPath(b, p1);
            g.FillPath(b, p2);
        }
    }

    private static void DrawPlayPause(Graphics g, Color c)
    {
        using (var b = new SolidBrush(c))
        using (var p1 = RoundedRect(new RectangleF(146, 78, 20, 100), 6))
        using (var p2 = RoundedRect(new RectangleF(176, 78, 20, 100), 6))
        {
            g.FillPolygon(b, new PointF[] { new PointF(64, 78), new PointF(132, 128), new PointF(64, 178) });
            g.FillPath(b, p1);
            g.FillPath(b, p2);
        }
    }

    private static void DrawStop(Graphics g, Color c)
    {
        using (var b = new SolidBrush(c))
        using (var p = RoundedRect(new RectangleF(76, 76, 104, 104), 16))
            g.FillPath(b, p);
    }

    private static void DrawNextTrack(Graphics g, Color c)
    {
        using (var b = new SolidBrush(c))
        using (var bar = RoundedRect(new RectangleF(162, 74, 24, 108), 7))
        {
            g.FillPolygon(b, new PointF[] { new PointF(70, 74), new PointF(152, 128), new PointF(70, 182) });
            g.FillPath(b, bar);
        }
    }

    private static void DrawPrevTrack(Graphics g, Color c)
    {
        using (var b = new SolidBrush(c))
        using (var bar = RoundedRect(new RectangleF(70, 74, 24, 108), 7))
        {
            g.FillPath(b, bar);
            g.FillPolygon(b, new PointF[] { new PointF(186, 74), new PointF(104, 128), new PointF(186, 182) });
        }
    }

    private static void DrawCrossfade(Graphics g, Color c)
    {
        using (var penFadeOut = new Pen(Color.FromArgb(145, c), 13) { StartCap = LineCap.Round, EndCap = LineCap.Round })
        using (var penFadeIn = new Pen(c, 15) { StartCap = LineCap.Round, EndCap = LineCap.Round })
        using (var b = new SolidBrush(c))
        {
            g.DrawBezier(penFadeOut, 56, 84, 118, 84, 138, 172, 198, 172);
            g.DrawBezier(penFadeIn, 56, 172, 118, 172, 138, 84, 194, 84);
            g.FillPolygon(b, new PointF[] { new PointF(176, 64), new PointF(208, 84), new PointF(176, 104) });
        }
    }

    private static void DrawFadeOut(Graphics g, Color c)
    {
        int[] hs = new int[] { 104, 82, 62, 42, 24, 12 };
        for (int i = 0; i < hs.Length; i++)
        {
            int alpha = 255 - i * 32;
            float x = 56 + i * 24;
            float h = hs[i];
            using (var b = new SolidBrush(Color.FromArgb(Math.Max(70, alpha), c)))
            using (var r = RoundedRect(new RectangleF(x, 184 - h, 15, h), 4))
                g.FillPath(b, r);
        }
        using (var pen = new Pen(c, 10) { StartCap = LineCap.Round, EndCap = LineCap.Round })
        using (var bFull = new SolidBrush(c))
        {
            g.DrawLine(pen, 62, 66, 188, 146);
            g.FillPolygon(bFull, new PointF[] { new PointF(196, 152), new PointF(166, 152), new PointF(182, 124) });
        }
    }

    private static void DrawMicrophoneNormal(Graphics g, Color c)
    {
        using (var pen = new Pen(c, 11) { StartCap = LineCap.Round, EndCap = LineCap.Round })
        using (var b = new SolidBrush(c))
        using (var capsule = RoundedRect(new RectangleF(102, 54, 52, 84), 26))
        {
            g.FillPath(b, capsule);
            g.DrawArc(pen, 84, 78, 88, 78, 10, 160);
            g.DrawLine(pen, 128, 156, 128, 188);
            g.DrawLine(pen, 96, 188, 160, 188);
        }
    }

    private static void DrawMicrophoneDuck(Graphics g, Color c)
    {
        using (var pen = new Pen(c, 10) { StartCap = LineCap.Round, EndCap = LineCap.Round })
        using (var arrowPen = new Pen(c, 12) { StartCap = LineCap.Round, EndCap = LineCap.Round })
        using (var b = new SolidBrush(c))
        using (var capsule = RoundedRect(new RectangleF(74, 58, 44, 76), 22))
        {
            g.FillPath(b, capsule);
            g.DrawArc(pen, 58, 78, 76, 70, 10, 160);
            g.DrawLine(pen, 96, 148, 96, 180);
            g.DrawLine(pen, 70, 180, 122, 180);
            g.DrawLine(arrowPen, 174, 72, 174, 152);
            g.FillPolygon(b, new PointF[] { new PointF(148, 138), new PointF(200, 138), new PointF(174, 174) });
        }
    }

    private static void DrawSpeakerOn(Graphics g, Color c)
    {
        using (var b = new SolidBrush(c))
        using (var pen = new Pen(c, 11) { StartCap = LineCap.Round })
        {
            g.FillPolygon(b, new PointF[] {
                new PointF(58, 104), new PointF(92, 104), new PointF(132, 68),
                new PointF(132, 188), new PointF(92, 152), new PointF(58, 152)
            });
            g.DrawArc(pen, 128, 92, 42, 72, -55, 110);
            g.DrawArc(pen, 140, 72, 62, 112, -55, 110);
        }
    }

    private static void DrawSpeakerMuted(Graphics g, Color c)
    {
        using (var b = new SolidBrush(c))
        using (var pen = new Pen(c, 13) { StartCap = LineCap.Round })
        {
            g.FillPolygon(b, new PointF[] {
                new PointF(54, 104), new PointF(88, 104), new PointF(126, 70),
                new PointF(126, 186), new PointF(88, 152), new PointF(54, 152)
            });
            g.DrawLine(pen, 150, 100, 200, 156);
            g.DrawLine(pen, 200, 100, 150, 156);
        }
    }

    private static void DrawFlag(Graphics g, Color c, float x, float topY, float height)
    {
        using (var pen = new Pen(c, 11) { StartCap = LineCap.Round })
        using (var b = new SolidBrush(c))
        {
            g.DrawLine(pen, x, topY, x, topY + height);
            g.FillPolygon(b, new PointF[] {
                new PointF(x, topY),
                new PointF(x + 56, topY + 24),
                new PointF(x, topY + 52)
            });
        }
    }

    private static void DrawCueNext(Graphics g, Color c)
    {
        DrawFlag(g, c, 140, 68, 118);
        using (var b = new SolidBrush(c))
            g.FillPolygon(b, new PointF[] { new PointF(58, 92), new PointF(114, 128), new PointF(58, 164) });
    }

    private static void DrawCuePrev(Graphics g, Color c)
    {
        DrawFlag(g, c, 64, 68, 118);
        using (var b = new SolidBrush(c))
            g.FillPolygon(b, new PointF[] { new PointF(196, 92), new PointF(140, 128), new PointF(196, 164) });
    }

    private static void DrawCueStart(Graphics g, Color c)
    {
        using (var b = new SolidBrush(c))
        using (var bar = RoundedRect(new RectangleF(62, 68, 18, 118), 6))
            g.FillPath(b, bar);
        DrawFlag(g, c, 106, 68, 118);
    }

    private static void DrawCueAdd(Graphics g, Color c)
    {
        DrawFlag(g, c, 74, 66, 122);
        using (var pen = new Pen(c, 13) { StartCap = LineCap.Round })
        {
            g.DrawLine(pen, 156, 126, 202, 126);
            g.DrawLine(pen, 179, 103, 179, 149);
        }
    }

    private static void DrawEndAutoNext(Graphics g, Color c)
    {
        using (var pen = new Pen(c, 12) { StartCap = LineCap.Round })
        using (var b = new SolidBrush(c))
        {
            g.DrawLine(pen, 54, 128, 118, 128);
            g.FillPolygon(b, new PointF[] { new PointF(108, 98), new PointF(142, 128), new PointF(108, 158) });
            g.FillPolygon(b, new PointF[] { new PointF(150, 86), new PointF(206, 128), new PointF(150, 170) });
        }
    }

    private static void DrawEndStop(Graphics g, Color c)
    {
        using (var pen = new Pen(c, 12) { StartCap = LineCap.Round })
        using (var b = new SolidBrush(c))
        using (var sq = RoundedRect(new RectangleF(146, 94, 58, 68), 10))
        {
            g.DrawLine(pen, 54, 128, 118, 128);
            g.FillPolygon(b, new PointF[] { new PointF(106, 102), new PointF(134, 128), new PointF(106, 154) });
            g.FillPath(b, sq);
        }
    }

    private static void DrawEndNextPause(Graphics g, Color c)
    {
        using (var pen = new Pen(c, 12) { StartCap = LineCap.Round })
        using (var b = new SolidBrush(c))
        using (var p1 = RoundedRect(new RectangleF(146, 86, 20, 84), 6))
        using (var p2 = RoundedRect(new RectangleF(178, 86, 20, 84), 6))
        {
            g.DrawLine(pen, 54, 128, 112, 128);
            g.FillPolygon(b, new PointF[] { new PointF(100, 102), new PointF(130, 128), new PointF(100, 154) });
            g.FillPath(b, p1);
            g.FillPath(b, p2);
        }
    }

    private static void DrawVolumePlus(Graphics g, Color c)
    {
        using (var b = new SolidBrush(c))
        using (var pen = new Pen(c, 13) { StartCap = LineCap.Round })
        {
            g.FillPolygon(b, new PointF[] { new PointF(52, 106), new PointF(84, 106), new PointF(122, 72), new PointF(122, 184), new PointF(84, 150), new PointF(52, 150) });
            g.DrawLine(pen, 148, 128, 204, 128);
            g.DrawLine(pen, 176, 100, 176, 156);
        }
    }

    private static void DrawVolumeMinus(Graphics g, Color c)
    {
        using (var b = new SolidBrush(c))
        using (var pen = new Pen(c, 13) { StartCap = LineCap.Round })
        {
            g.FillPolygon(b, new PointF[] { new PointF(52, 106), new PointF(84, 106), new PointF(122, 72), new PointF(122, 184), new PointF(84, 150), new PointF(52, 150) });
            g.DrawLine(pen, 148, 128, 204, 128);
        }
    }

    private static void DrawFader(Graphics g, Color c)
    {
        using (var trackPen = new Pen(Color.FromArgb(120, c), 12) { StartCap = LineCap.Round })
        using (var activePen = new Pen(c, 12) { StartCap = LineCap.Round })
        using (var b = new SolidBrush(c))
        using (var cap = RoundedRect(new RectangleF(86, 94, 84, 34), 10))
        using (var slit = new Pen(Color.FromArgb(15, 20, 30), 4))
        {
            g.DrawLine(trackPen, 128, 56, 128, 198);
            g.DrawLine(activePen, 128, 114, 128, 198);
            g.FillPath(b, cap);
            g.DrawLine(slit, 98, 111, 158, 111);
        }
    }

    private static void DrawGainKnob(Graphics g, Color c)
    {
        using (var arcPen = new Pen(Color.FromArgb(110, c), 10) { StartCap = LineCap.Round })
        using (var activeArc = new Pen(c, 10) { StartCap = LineCap.Round })
        using (var fill = new SolidBrush(Color.FromArgb(40, c)))
        using (var ring = new Pen(c, 7))
        using (var ptr = new Pen(c, 9) { StartCap = LineCap.Round })
        {
            g.DrawArc(arcPen, 60, 58, 136, 136, 135, 270);
            g.DrawArc(activeArc, 60, 58, 136, 136, 135, 195);
            g.FillEllipse(fill, 84, 82, 88, 88);
            g.DrawEllipse(ring, 84, 82, 88, 88);
            g.DrawLine(ptr, 128, 126, 154, 100);
        }
    }

    private static void DrawEqualizer(Graphics g, Color c)
    {
        int[] ys = new int[] { 82, 128, 68, 112, 90 };
        using (var track = new Pen(Color.FromArgb(100, c), 8) { StartCap = LineCap.Round })
        using (var b = new SolidBrush(c))
        {
            for (int i = 0; i < 5; i++)
            {
                float x = 66 + i * 31;
                g.DrawLine(track, x, 60, x, 192);
                g.FillEllipse(b, x - 11, ys[i] - 11, 22, 22);
            }
        }
    }

    private static void DrawClock(Graphics g, Color c)
    {
        using (var pen = new Pen(c, 12) { StartCap = LineCap.Round })
        {
            g.DrawEllipse(pen, 66, 64, 124, 124);
            g.DrawLine(pen, 128, 126, 128, 86);
            g.DrawLine(pen, 128, 126, 162, 144);
        }
    }

    private static void DrawClockAlert(Graphics g, Color c)
    {
        using (var pen = new Pen(c, 13) { StartCap = LineCap.Round })
        using (var b = new SolidBrush(c))
        {
            g.DrawEllipse(pen, 64, 60, 128, 128);
            g.DrawLine(pen, 128, 86, 128, 132);
            g.FillEllipse(b, 120, 148, 16, 16);
        }
    }

    private static void DrawMusicNote(Graphics g, Color c)
    {
        using (var pen = new Pen(c, 12) { StartCap = LineCap.Round })
        using (var b = new SolidBrush(c))
        {
            g.DrawLine(pen, 104, 158, 104, 78);
            g.DrawLine(pen, 174, 144, 174, 66);
            g.DrawLine(pen, 104, 78, 174, 66);
            g.FillEllipse(b, 72, 142, 40, 30);
            g.FillEllipse(b, 142, 128, 40, 30);
        }
    }

    private static void DrawUpNext(Graphics g, Color c)
    {
        using (var pen = new Pen(c, 12) { StartCap = LineCap.Round })
        using (var b = new SolidBrush(c))
        {
            g.DrawLine(pen, 60, 78, 188, 78);
            g.DrawLine(pen, 60, 114, 148, 114);
            g.DrawLine(pen, 60, 150, 122, 150);
            g.FillPolygon(b, new PointF[] { new PointF(146, 124), new PointF(198, 154), new PointF(146, 184) });
        }
    }

    private static void DrawPlaylist(Graphics g, Color c)
    {
        using (var pen = new Pen(c, 12) { StartCap = LineCap.Round })
        {
            g.DrawLine(pen, 62, 82, 194, 82);
            g.DrawLine(pen, 62, 120, 194, 120);
            g.DrawLine(pen, 62, 158, 150, 158);
        }
    }

    private static void DrawBigText(Graphics g, string txt, Color c)
    {
        using (var font = new Font("Segoe UI", 112, FontStyle.Bold, GraphicsUnit.Pixel))
        using (var b = new SolidBrush(c))
        {
            var sf = new StringFormat { Alignment = StringAlignment.Center, LineAlignment = StringAlignment.Center };
            g.DrawString(txt, font, b, new RectangleF(0, -10, 256, 256), sf);
        }
    }

    private static void DrawDualDeck(Graphics g, Color c)
    {
        using (var font = new Font("Segoe UI", 74, FontStyle.Bold, GraphicsUnit.Pixel))
        using (var b1 = new SolidBrush(Cyan))
        using (var b2 = new SolidBrush(Emerald))
        {
            var sf = new StringFormat { Alignment = StringAlignment.Center, LineAlignment = StringAlignment.Center };
            g.DrawString("1", font, b1, new RectangleF(24, 24, 100, 180), sf);
            g.DrawString("2", font, b2, new RectangleF(132, 24, 100, 180), sf);
        }
    }

    private static void DrawWaveLogo(Graphics g, Color c)
    {
        int[] hs = new int[] { 34, 72, 118, 60, 134, 86, 46 };
        for (int i = 0; i < hs.Length; i++)
        {
            float x = 56 + i * 23;
            float h = hs[i];
            using (var b = new SolidBrush(i == 4 ? AmberBright : c))
            using (var r = RoundedRect(new RectangleF(x, 122 - h / 2f, 14, h), 6))
                g.FillPath(b, r);
        }
    }

    private static void BuildPreviewSheet(List<KeyValuePair<string, string>> items, string previewPath)
    {
        int cols = 8;
        int rows = (int)Math.Ceiling(items.Count / (double)cols);
        int cellW = 148;
        int cellH = 166;
        using (var sheet = new Bitmap(cols * cellW + 20, rows * cellH + 20))
        using (var g = Graphics.FromImage(sheet))
        using (var font = new Font("Segoe UI", 10.5f, FontStyle.Regular, GraphicsUnit.Pixel))
        using (var txtBrush = new SolidBrush(Color.FromArgb(203, 213, 225)))
        {
            g.Clear(Color.FromArgb(12, 15, 22));
            g.InterpolationMode = InterpolationMode.HighQualityBicubic;
            g.TextRenderingHint = TextRenderingHint.AntiAliasGridFit;
            var sf = new StringFormat { Alignment = StringAlignment.Center };

            for (int i = 0; i < items.Count; i++)
            {
                int col = i % cols;
                int row = i / cols;
                int x = 10 + col * cellW;
                int y = 10 + row * cellH;
                using (var img = Image.FromFile(items[i].Value))
                {
                    g.DrawImage(img, x + 14, y + 6, 120, 120);
                }
                g.DrawString(items[i].Key, font, txtBrush, new RectangleF(x, y + 130, cellW, 30), sf);
            }

            Directory.CreateDirectory(Path.GetDirectoryName(previewPath));
            sheet.Save(previewPath, ImageFormat.Png);
        }
    }

    private static GraphicsPath RoundedRect(RectangleF r, float radius)
    {
        float d = radius * 2;
        var p = new GraphicsPath();
        p.AddArc(r.X, r.Y, d, d, 180, 90);
        p.AddArc(r.Right - d, r.Y, d, d, 270, 90);
        p.AddArc(r.Right - d, r.Bottom - d, d, d, 0, 90);
        p.AddArc(r.X, r.Bottom - d, d, d, 90, 90);
        p.CloseFigure();
        return p;
    }

    private static Color Blend(Color a, Color b, float t)
    {
        return Color.FromArgb(
            255,
            (int)(a.R + (b.R - a.R) * t),
            (int)(a.G + (b.G - a.G) * t),
            (int)(a.B + (b.B - a.B) * t));
    }
}
"@

Add-Type -TypeDefinition $code -ReferencedAssemblies System.Drawing

$iconsDir = 'C:\Users\123an\.gemini\antigravity\scratch\WaveDeck\TouchPortalPlugin\Icons'
$tpiPath = 'C:\Users\123an\.gemini\antigravity\scratch\WaveDeck\TouchPortalPlugin\WaveDeckIcons.tpi'
$previewPath = 'C:\Users\123an\.gemini\antigravity\brain\c839c1d9-281a-4815-bd1a-6e9a8bcfed7b\scratch\icon_preview_sheet.png'

if (Test-Path $iconsDir) { Remove-Item -Recurse -Force $iconsDir }
$files = [WaveDeckIconGenerator]::GenerateAll($iconsDir, $previewPath)

# Write Touch Portal icon pack info.txt (required at root of .tpi flat ZIP!)
$infoPath = Join-Path $iconsDir 'info.txt'
$infoContent = "name=WaveDeck Pro Audio Icons`r`nauthor=WaveDeck`r`nlink=https://www.touch-portal.com`r`nbgcolor=#0D1118`r`n"
[System.IO.File]::WriteAllText($infoPath, $infoContent, (New-Object System.Text.UTF8Encoding($false)))

# Pack FLAT ZIP (no root subfolder!) into WaveDeckIcons.tpi
if (Test-Path $tpiPath) { Remove-Item -Force $tpiPath }
$zip = [System.IO.Compression.ZipFile]::Open($tpiPath, [System.IO.Compression.ZipArchiveMode]::Create)
try {
    [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, $infoPath, 'info.txt', [System.IO.Compression.CompressionLevel]::Optimal) | Out-Null
    foreach ($f in $files) {
        $name = [System.IO.Path]::GetFileName($f)
        [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, $f, $name, [System.IO.Compression.CompressionLevel]::Optimal) | Out-Null
    }
} finally {
    $zip.Dispose()
}

Write-Host "Generated $($files.Count) icons (256x256 PNG) and packaged: $tpiPath ($((Get-Item $tpiPath).Length) bytes)"
