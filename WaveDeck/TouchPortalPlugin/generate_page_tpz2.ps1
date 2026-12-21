$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem

$pluginRoot = 'C:\Users\123an\.gemini\antigravity\scratch\WaveDeck\TouchPortalPlugin'
$iconsDir = Join-Path $pluginRoot 'Icons'
$outTpz2 = Join-Path $pluginRoot 'WaveDeck_TouchPortal_Seiten.tpz2'

# Explicit Unicode chars so PowerShell 5.1 NEVER corrupts German umlauts!
$CapUe = [string][char]0x00DC  # Ü
$ae    = [string][char]0x00E4  # ä
$oe    = [string][char]0x00F6  # ö
$ue    = [string][char]0x00FC  # ü

$script:idCounter = 100
$script:usedIcons = New-Object 'System.Collections.Generic.HashSet[string]'

function New-BtnId {
    $script:idCounter++
    return "wd_btn_$($script:idCounter)_$(Get-Random -Minimum 1000 -Maximum 9999)"
}

function Argb([int]$a, [int]$r, [int]$g, [int]$b) {
    $u = ([uint32]$a -shl 24) -bor ([uint32]$r -shl 16) -bor ([uint32]$g -shl 8) -bor ([uint32]$b)
    return [System.BitConverter]::ToInt32([System.BitConverter]::GetBytes($u), 0)
}

$ColorPageBg     = Argb 255 13 17 24
$ColorCardDeck1  = Argb 255 16 36 56
$ColorCardDeck2  = Argb 255 14 42 34
$ColorCardDark   = Argb 255 24 30 42
$ColorWhite      = -1
$ColorCyanText   = Argb 255 125 211 252
$ColorGreenText  = Argb 255 110 231 183
$ColorAmberText  = Argb 255 253 224 71
$PluginColorDark = -15848889  # #0E2A47
$PluginColorLit  = -16612153  # #0284C7

function New-AutoUpdateEvent([string]$dynamicText) {
    return [ordered]@{
        kTxt     = $dynamicText
        kIEn     = $true
        KEY_TYPE = "AUTO_UPDATE_EVENT"
    }
}

function New-PluginAction($actionId, $name, $format, $dataDefs, $vals) {
    return [ordered]@{
        kPlugType = 2
        kmald     = ""
        kCTS      = ""
        kID       = $actionId
        kPrefix   = "WaveDeck:"
        kInline   = "false"
        kHHF      = "false"
        kcD       = $PluginColorDark
        kPID      = "wavedeck.tp.plugin"
        kData     = $dataDefs
        kVals     = $vals
        kmold     = ""
        kStatic   = "false"
        kcL       = $PluginColorLit
        kIEn      = $true
        kDesc     = ""
        kET       = 0
        KEY_TYPE  = "PLUGIN_ACTION"
        kFormat   = $format
        kName     = $name
        kCmd      = ""
        kpip      = ""
    }
}

function Act-PlayPause($inst) {
    $d = @([ordered]@{ default = "Instanz 1"; id = "wd_instance"; label = "Instanz"; valueChoices = @("Instanz 1","Instanz 2","Beide Instanzen"); type = "choice" })
    $v = @([ordered]@{ VAL = $inst; ID = "wd_instance"; TYPE = "choice" })
    return New-PluginAction "wd_act_playpause" "Play / Pause" 'Play / Pause auf {$wd_instance$}' $d $v
}

function Act-Crossfade($inst, $dur = "Aktuell") {
    $d = @(
        [ordered]@{ default = "Instanz 1"; id = "wd_instance"; label = "Instanz"; valueChoices = @("Instanz 1","Instanz 2","Beide Instanzen"); type = "choice" },
        [ordered]@{ default = "Aktuell"; id = "wd_cf_dur"; label = "Dauer"; valueChoices = @("Aktuell","1s","2s","3s","4s","6s","8s","10s"); type = "choice" }
    )
    $v = @(
        [ordered]@{ VAL = $inst; ID = "wd_instance"; TYPE = "choice" },
        [ordered]@{ VAL = $dur;  ID = "wd_cf_dur";   TYPE = "choice" }
    )
    return New-PluginAction "wd_act_crossfade" "${CapUe}berblenden (Crossfade)" "${CapUe}berblenden auf {`$wd_instance`$} (Dauer: {`$wd_cf_dur`$})" $d $v
}

function Act-FadeOut($inst, $dur = "Aktuell") {
    $d = @(
        [ordered]@{ default = "Instanz 1"; id = "wd_instance"; label = "Instanz"; valueChoices = @("Instanz 1","Instanz 2","Beide Instanzen"); type = "choice" },
        [ordered]@{ default = "Aktuell"; id = "wd_fo_dur"; label = "Dauer"; valueChoices = @("Aktuell","1s","2s","3s","5s","8s","12s","15s"); type = "choice" }
    )
    $v = @(
        [ordered]@{ VAL = $inst; ID = "wd_instance"; TYPE = "choice" },
        [ordered]@{ VAL = $dur;  ID = "wd_fo_dur";   TYPE = "choice" }
    )
    return New-PluginAction "wd_act_fadeout" "Fade Out starten / abbrechen" 'Fade Out auf {$wd_instance$} (Dauer: {$wd_fo_dur$})' $d $v
}

function Act-Moderation($inst, $mode = "Umschalten") {
    $d = @(
        [ordered]@{ default = "Instanz 1"; id = "wd_instance"; label = "Instanz"; valueChoices = @("Instanz 1","Instanz 2","Beide Instanzen"); type = "choice" },
        [ordered]@{ default = "Umschalten"; id = "wd_mod_mode"; label = "Modus"; valueChoices = @("Umschalten","Reduziert (Moderation)","Normal"); type = "choice" }
    )
    $v = @(
        [ordered]@{ VAL = $inst; ID = "wd_instance"; TYPE = "choice" },
        [ordered]@{ VAL = $mode; ID = "wd_mod_mode"; TYPE = "choice" }
    )
    return New-PluginAction "wd_act_moderation" "Moderation / Lautst${ae}rkestufe" 'Moderation auf {$wd_instance$}: {$wd_mod_mode$}' $d $v
}

function Act-Transport($cmd, $inst) {
    $d = @(
        [ordered]@{ default = "Stopp"; id = "wd_transport_cmd"; label = "Befehl"; valueChoices = @("Play","Pause","Stopp","N${ae}chster Titel","Vorheriger Titel"); type = "choice" },
        [ordered]@{ default = "Instanz 1"; id = "wd_instance"; label = "Instanz"; valueChoices = @("Instanz 1","Instanz 2","Beide Instanzen"); type = "choice" }
    )
    $v = @(
        [ordered]@{ VAL = $cmd;  ID = "wd_transport_cmd"; TYPE = "choice" },
        [ordered]@{ VAL = $inst; ID = "wd_instance";      TYPE = "choice" }
    )
    return New-PluginAction "wd_act_transport" "Transport (Play/Pause/Stopp/Titel)" '{$wd_transport_cmd$} auf {$wd_instance$}' $d $v
}

function Act-Cue($cmd, $inst) {
    $d = @(
        [ordered]@{ default = "N${ae}chster Cue"; id = "wd_cue_cmd"; label = "Cue-Aktion"; valueChoices = @("N${ae}chster Cue","Vorheriger Cue","Zum Start-Cue","Cue hier setzen"); type = "choice" },
        [ordered]@{ default = "Instanz 1"; id = "wd_instance"; label = "Instanz"; valueChoices = @("Instanz 1","Instanz 2"); type = "choice" }
    )
    $v = @(
        [ordered]@{ VAL = $cmd;  ID = "wd_cue_cmd";  TYPE = "choice" },
        [ordered]@{ VAL = $inst; ID = "wd_instance"; TYPE = "choice" }
    )
    return New-PluginAction "wd_act_cue" "Cue-Steuerung" '{$wd_cue_cmd$} auf {$wd_instance$}' $d $v
}

function Act-Mute($inst, $mode = "Umschalten") {
    $d = @(
        [ordered]@{ default = "Instanz 1"; id = "wd_instance"; label = "Instanz"; valueChoices = @("Instanz 1","Instanz 2","Beide Instanzen"); type = "choice" },
        [ordered]@{ default = "Umschalten"; id = "wd_mute_mode"; label = "Modus"; valueChoices = @("Umschalten","Stumm","Ton ein"); type = "choice" }
    )
    $v = @(
        [ordered]@{ VAL = $inst; ID = "wd_instance";  TYPE = "choice" },
        [ordered]@{ VAL = $mode; ID = "wd_mute_mode"; TYPE = "choice" }
    )
    return New-PluginAction "wd_act_mute" "Stummschalten (Mute)" 'Mute auf {$wd_instance$}: {$wd_mute_mode$}' $d $v
}

function Act-TrackEnd($inst, $mode) {
    $d = @(
        [ordered]@{ default = "Instanz 1"; id = "wd_instance"; label = "Instanz"; valueChoices = @("Instanz 1","Instanz 2","Beide Instanzen"); type = "choice" },
        [ordered]@{ default = "N${ae}chsten abspielen"; id = "wd_trackend_mode"; label = "Verhalten"; valueChoices = @("N${ae}chsten abspielen","Am Ende stoppen","N${ae}chster (ohne Start)"); type = "choice" }
    )
    $v = @(
        [ordered]@{ VAL = $inst; ID = "wd_instance";      TYPE = "choice" },
        [ordered]@{ VAL = $mode; ID = "wd_trackend_mode"; TYPE = "choice" }
    )
    return New-PluginAction "wd_act_trackend" "Titelende-Verhalten w${ae}hlen" 'Titelende auf {$wd_instance$}: {$wd_trackend_mode$}' $d $v
}

function Act-SetTime($type, $inst, $sec) {
    $d = @(
        [ordered]@{ default = "Crossfade"; id = "wd_time_type"; label = "Typ"; valueChoices = @("Crossfade","Fade Out"); type = "choice" },
        [ordered]@{ default = "Instanz 1"; id = "wd_instance"; label = "Instanz"; valueChoices = @("Instanz 1","Instanz 2","Beide Instanzen"); type = "choice" },
        [ordered]@{ default = "4.0"; id = "wd_time_sec"; label = "Sekunden"; type = "text" }
    )
    $v = @(
        [ordered]@{ VAL = $type; ID = "wd_time_type"; TYPE = "choice" },
        [ordered]@{ VAL = $inst; ID = "wd_instance";  TYPE = "choice" },
        [ordered]@{ VAL = $sec;  ID = "wd_time_sec";  TYPE = "text" }
    )
    return New-PluginAction "wd_act_set_times" "Crossfade- / Fade-Out-Zeit setzen" '{$wd_time_type$}-Zeit auf {$wd_instance$} auf {$wd_time_sec$} s setzen' $d $v
}

function Act-GotoPage($pageFile) {
    return [ordered]@{
        KEY_PAGE_NAME = $pageFile
        kIEn          = $true
        KEY_TYPE      = "GOTO_PAGE_ACTION"
    }
}

function New-TPButton {
    param(
        [string]$Title = "",
        [string]$DynamicText = "",
        [string]$IconFile = "",
        [array]$Actions = @(),
        [int]$BgColor = -13684944,
        [bool]$TransparentBg = $true,
        [int]$TextColor = -1,
        [int]$TextSize = -1,
        [int]$TextPos = 2,
        [bool]$FullIcon = $false
    )

    if (-not [string]::IsNullOrEmpty($IconFile)) {
        [void]$script:usedIcons.Add($IconFile)
    }

    $events = @()
    if (-not [string]::IsNullOrEmpty($DynamicText)) {
        $events = @(New-AutoUpdateEvent $DynamicText)
    }

    return [ordered]@{
        kSCM           = 25
        kIAPBKC        = -14803426
        ITS            = ($TextSize -le 0)
        kWvKA          = 0
        kKnZinT        = $false
        IiS            = $FullIcon
        kSCC           = -4611631
        id             = (New-BtnId)
        GUdata         = ""
        kCT            = 1
        TELS           = 5
        kSCI           = ""
        kKnRotIImg2    = [ordered]@{ a = @(); f = ""; fe = "" }
        kIAs           = @()
        GUid           = -1
        kKnSt          = 0
        kKnBGT         = 0
        kSVP           = 0
        kSVAC          = -10575407
        inB            = $false
        kSCTM          = 0
        inC            = 0
        FF             = "Default"
        A              = $Actions
        kMB            = 0
        kWvZ           = 1
        BD             = 1
        kKnFC3         = -7951228
        C              = @()
        BE             = $BgColor
        BG             = $BgColor
        E              = $events
        I              = $IconFile
        BiR            = $true
        kSCTY          = 0
        kML            = 0
        BiT            = $TransparentBg
        kSCHS          = $false
        kKnFC1         = -11040415
        kKnFC2         = -4073532
        kKnRotIS       = 5
        inS            = ""
        kMR            = 0
        kMT            = 0
        T              = $Title
        kKnMR          = "360"
        kKnS           = "18.0"
        kSCAC          = -14145496
        kWvRB          = 0
        kKnT           = 0
        kSCHRC         = $false
        THO            = 4
        kWvU           = ""
        kSCIUFATS      = $false
        kKnIStV        = $false
        kSIP           = 0
        kKnRotTh       = "10.0"
        Ialt           = ""
        kKnRIS         = "100"
        kKnRE          = "100"
        kKnRS          = "0"
        kSCIIVA        = $true
        kKnSca         = "100"
        kKnRP          = 0
        COLS           = 1
        TA             = 5
        kKnM           = 2
        TC             = $TextColor
        kSTP           = 0
        kKnRAO         = "0"
        kKnSC          = "10"
        TO             = 4
        kKnFT          = 2
        TP             = $TextPos
        kKnBgI         = [ordered]@{ a = @(); f = ""; fe = "" }
        kSD            = 0
        TS             = $TextSize
        ROWS           = 1
    }
}

function New-EmptyMatrix {
    $mat = New-Object System.Collections.ArrayList
    for ($r = 0; $r -lt 15; $r++) {
        $row = New-Object System.Collections.ArrayList
        for ($c = 0; $c -lt 15; $c++) {
            [void]$row.Add([ordered]@{})
        }
        [void]$mat.Add($row)
    }
    return $mat
}

function Build-PageObject($title, $keyId, $cols, $rows, $matrix) {
    return [ordered]@{
        kATO        = ""
        BG          = $ColorPageBg
        MAX         = $false
        BGI         = ""
        kPL         = 0
        kGB         = $false
        GUid        = -1
        KEY_ID      = $keyId
        kATY        = 0
        BUTTONS     = $matrix
        KEY_COLUMNS = $cols
        kFM         = 0
        kBN         = $false
        VERSION     = 2
        kENA        = 0
        GUdata      = ""
        KEY_TITLE   = $title
        KEY_ROWS    = $rows
        BTN_MARGIN  = 2
        PO          = 1
    }
}

# ==============================================================================
# PAGE 1: WaveDeck Live (7x4 Dual-Deck Broadcast Control Page: Deck 1 + Deck 2)
# ==============================================================================
$m1 = New-EmptyMatrix

# --- ROW 0: INSTANZ 1 (CYAN) HAUPTSTEUERUNG ---
$m1[0][0] = New-TPButton -Title "DECK 1`n-00:00`nBereit" -DynamicText "DECK 1`n`${value:wd_i1_remaining_time}`n`${value:wd_i1_current_track}" -Actions @(Act-Cue "Zum Start-Cue" "Instanz 1") -BgColor $ColorCardDeck1 -TransparentBg $false -TextColor $ColorCyanText -TextSize 15 -TextPos 1
$m1[0][1] = New-TPButton -Title "Play / Pause" -DynamicText "`${value:wd_i1_play_state}" -IconFile "03_playpause_cyan.png" -Actions @(Act-PlayPause "Instanz 1")
$m1[0][2] = New-TPButton -Title "${CapUe}berblenden" -IconFile "07_crossfade_cyan.png" -Actions @(Act-Crossfade "Instanz 1" "Aktuell")
$m1[0][3] = New-TPButton -Title "Fade Out" -IconFile "08_fadeout_amber.png" -Actions @(Act-FadeOut "Instanz 1" "Aktuell")
$m1[0][4] = New-TPButton -Title "Moderation" -DynamicText "Mod: `${value:wd_i1_moderation_state}" -IconFile "09_moderation_normal.png" -Actions @(Act-Moderation "Instanz 1" "Umschalten")
$m1[0][5] = New-TPButton -Title "Mute" -DynamicText "`${value:wd_i1_mute_state}" -IconFile "10_mute_ton_ein.png" -Actions @(Act-Mute "Instanz 1" "Umschalten")
$m1[0][6] = New-TPButton -Title "Titelende" -DynamicText "Ende:`n`${value:wd_i1_trackend_mode}" -IconFile "12_ende_auto_weiter.png" -Actions @(Act-TrackEnd "Instanz 1" "N${ae}chsten abspielen")

# --- ROW 1: INSTANZ 1 (CYAN) TRANSPORT, CUES & NAECHSTER TITEL ---
$m1[1][0] = New-TPButton -Title "N${ae}chster (1):`n---`nRest: 00:00" -DynamicText "N${ae}chster (1):`n`${value:wd_i1_next_track}`nRest: `${value:wd_i1_playlist_remaining}" -Actions @(Act-Transport "N${ae}chster Titel" "Instanz 1") -BgColor $ColorCardDark -TransparentBg $false -TextColor $ColorAmberText -TextSize 13 -TextPos 1
$m1[1][1] = New-TPButton -Title "Stopp" -IconFile "04_stop_cyan.png" -Actions @(Act-Transport "Stopp" "Instanz 1")
$m1[1][2] = New-TPButton -Title "Vorh. Titel" -IconFile "05_prev_track_cyan.png" -Actions @(Act-Transport "Vorheriger Titel" "Instanz 1")
$m1[1][3] = New-TPButton -Title "N${ae}chst. Titel" -IconFile "06_next_track_cyan.png" -Actions @(Act-Transport "N${ae}chster Titel" "Instanz 1")
$m1[1][4] = New-TPButton -Title "Vorh. Cue" -IconFile "11_cue_prev.png" -Actions @(Act-Cue "Vorheriger Cue" "Instanz 1")
$m1[1][5] = New-TPButton -Title "N${ae}chst. Cue" -IconFile "11_cue_next.png" -Actions @(Act-Cue "N${ae}chster Cue" "Instanz 1")
$m1[1][6] = New-TPButton -Title "Zeiten & Cues" -IconFile "13_equalizer.png" -Actions @(Act-GotoPage "\WaveDeck Zeiten.tml")

# --- ROW 2: INSTANZ 2 (GRUEN) HAUPTSTEUERUNG ---
$m1[2][0] = New-TPButton -Title "DECK 2`n-00:00`nBereit" -DynamicText "DECK 2`n`${value:wd_i2_remaining_time}`n`${value:wd_i2_current_track}" -Actions @(Act-Cue "Zum Start-Cue" "Instanz 2") -BgColor $ColorCardDeck2 -TransparentBg $false -TextColor $ColorGreenText -TextSize 15 -TextPos 1
$m1[2][1] = New-TPButton -Title "Play / Pause" -DynamicText "`${value:wd_i2_play_state}" -IconFile "03_playpause_gruen.png" -Actions @(Act-PlayPause "Instanz 2")
$m1[2][2] = New-TPButton -Title "${CapUe}berblenden" -IconFile "07_crossfade_gruen.png" -Actions @(Act-Crossfade "Instanz 2" "Aktuell")
$m1[2][3] = New-TPButton -Title "Fade Out" -IconFile "08_fadeout_amber.png" -Actions @(Act-FadeOut "Instanz 2" "Aktuell")
$m1[2][4] = New-TPButton -Title "Moderation" -DynamicText "Mod: `${value:wd_i2_moderation_state}" -IconFile "09_moderation_normal.png" -Actions @(Act-Moderation "Instanz 2" "Umschalten")
$m1[2][5] = New-TPButton -Title "Mod BEIDE" -IconFile "16_deck_beide.png" -Actions @(Act-Moderation "Beide Instanzen" "Umschalten")
$m1[2][6] = New-TPButton -Title "Mute" -DynamicText "`${value:wd_i2_mute_state}" -IconFile "10_mute_ton_ein.png" -Actions @(Act-Mute "Instanz 2" "Umschalten")

# --- ROW 3: INSTANZ 2 (GRUEN) TRANSPORT, CUES & NAECHSTER TITEL ---
$m1[3][0] = New-TPButton -Title "N${ae}chster (2):`n---`nRest: 00:00" -DynamicText "N${ae}chster (2):`n`${value:wd_i2_next_track}`nRest: `${value:wd_i2_playlist_remaining}" -Actions @(Act-Transport "N${ae}chster Titel" "Instanz 2") -BgColor $ColorCardDark -TransparentBg $false -TextColor $ColorAmberText -TextSize 13 -TextPos 1
$m1[3][1] = New-TPButton -Title "Stopp" -IconFile "04_stop_gruen.png" -Actions @(Act-Transport "Stopp" "Instanz 2")
$m1[3][2] = New-TPButton -Title "Vorh. Titel" -IconFile "05_prev_track_gruen.png" -Actions @(Act-Transport "Vorheriger Titel" "Instanz 2")
$m1[3][3] = New-TPButton -Title "N${ae}chst. Titel" -IconFile "06_next_track_gruen.png" -Actions @(Act-Transport "N${ae}chster Titel" "Instanz 2")
$m1[3][4] = New-TPButton -Title "Vorh. Cue" -IconFile "11_cue_prev.png" -Actions @(Act-Cue "Vorheriger Cue" "Instanz 2")
$m1[3][5] = New-TPButton -Title "N${ae}chst. Cue" -IconFile "11_cue_next.png" -Actions @(Act-Cue "N${ae}chster Cue" "Instanz 2")
$m1[3][6] = New-TPButton -Title "Hauptmen${ue}" -IconFile "16_wavedeck_logo.png" -Actions @(Act-GotoPage "\(main).tml")

$page1 = Build-PageObject "WaveDeck Live" "1795800001001" 7 4 $m1

# ==============================================================================
# PAGE 2: WaveDeck Zeiten (6x4 Presets fuer Crossfade, Fade Out, Titelende & Cues)
# ==============================================================================
$m2 = New-EmptyMatrix

$m2[0][0] = New-TPButton -Title "Zur${ue}ck Live" -IconFile "16_wavedeck_logo.png" -Actions @(Act-GotoPage "\WaveDeck Live.tml")
$m2[0][1] = New-TPButton -Title "Crossfade 2s" -IconFile "07_crossfade_cyan.png" -Actions @(Act-SetTime "Crossfade" "Beide Instanzen" "2.0")
$m2[0][2] = New-TPButton -Title "Crossfade 4s" -IconFile "07_crossfade_cyan.png" -Actions @(Act-SetTime "Crossfade" "Beide Instanzen" "4.0")
$m2[0][3] = New-TPButton -Title "Crossfade 6s" -IconFile "07_crossfade_cyan.png" -Actions @(Act-SetTime "Crossfade" "Beide Instanzen" "6.0")
$m2[0][4] = New-TPButton -Title "Crossfade 8s" -IconFile "07_crossfade_cyan.png" -Actions @(Act-SetTime "Crossfade" "Beide Instanzen" "8.0")
$m2[0][5] = New-TPButton -Title "Mod BEIDE" -IconFile "09_moderation_aktiv.png" -Actions @(Act-Moderation "Beide Instanzen" "Umschalten")

$m2[1][0] = New-TPButton -Title "Fade Out 2s" -IconFile "08_fadeout_amber.png" -Actions @(Act-SetTime "Fade Out" "Beide Instanzen" "2.0")
$m2[1][1] = New-TPButton -Title "Fade Out 3s" -IconFile "08_fadeout_amber.png" -Actions @(Act-SetTime "Fade Out" "Beide Instanzen" "3.0")
$m2[1][2] = New-TPButton -Title "Fade Out 5s" -IconFile "08_fadeout_amber.png" -Actions @(Act-SetTime "Fade Out" "Beide Instanzen" "5.0")
$m2[1][3] = New-TPButton -Title "Fade Out 10s" -IconFile "08_fadeout_amber.png" -Actions @(Act-SetTime "Fade Out" "Beide Instanzen" "10.0")
$m2[1][4] = New-TPButton -Title "Fade BEIDE" -IconFile "08_fadeout_aktiv.png" -Actions @(Act-FadeOut "Beide Instanzen" "Aktuell")
$m2[1][5] = New-TPButton -Title "Mute BEIDE" -IconFile "10_mute_stumm_aktiv.png" -Actions @(Act-Mute "Beide Instanzen" "Umschalten")

$m2[2][0] = New-TPButton -Title "D1: Auto-Weiter" -IconFile "12_ende_auto_weiter.png" -Actions @(Act-TrackEnd "Instanz 1" "N${ae}chsten abspielen")
$m2[2][1] = New-TPButton -Title "D1: Ende Stopp" -IconFile "12_ende_stopp.png" -Actions @(Act-TrackEnd "Instanz 1" "Am Ende stoppen")
$m2[2][2] = New-TPButton -Title "D1: Ende Pause" -IconFile "12_ende_naechster_pause.png" -Actions @(Act-TrackEnd "Instanz 1" "N${ae}chster (ohne Start)")
$m2[2][3] = New-TPButton -Title "D2: Auto-Weiter" -IconFile "12_ende_auto_weiter.png" -Actions @(Act-TrackEnd "Instanz 2" "N${ae}chsten abspielen")
$m2[2][4] = New-TPButton -Title "D2: Ende Stopp" -IconFile "12_ende_stopp.png" -Actions @(Act-TrackEnd "Instanz 2" "Am Ende stoppen")
$m2[2][5] = New-TPButton -Title "D2: Ende Pause" -IconFile "12_ende_naechster_pause.png" -Actions @(Act-TrackEnd "Instanz 2" "N${ae}chster (ohne Start)")

$m2[3][0] = New-TPButton -Title "D1: Start-Cue" -IconFile "11_cue_start.png" -Actions @(Act-Cue "Zum Start-Cue" "Instanz 1")
$m2[3][1] = New-TPButton -Title "D1: + Cue hier" -IconFile "11_cue_add.png" -Actions @(Act-Cue "Cue hier setzen" "Instanz 1")
$m2[3][2] = New-TPButton -Title "D1 Cue" -DynamicText "D1 Cue:`n`${value:wd_i1_active_cue}" -Actions @(Act-Cue "N${ae}chster Cue" "Instanz 1") -BgColor $ColorCardDeck1 -TransparentBg $false -TextColor $ColorCyanText -TextSize 13 -TextPos 1
$m2[3][3] = New-TPButton -Title "D2: Start-Cue" -IconFile "11_cue_start.png" -Actions @(Act-Cue "Zum Start-Cue" "Instanz 2")
$m2[3][4] = New-TPButton -Title "D2: + Cue hier" -IconFile "11_cue_add.png" -Actions @(Act-Cue "Cue hier setzen" "Instanz 2")
$m2[3][5] = New-TPButton -Title "D2 Cue" -DynamicText "D2 Cue:`n`${value:wd_i2_active_cue}" -Actions @(Act-Cue "N${ae}chster Cue" "Instanz 2") -BgColor $ColorCardDeck2 -TransparentBg $false -TextColor $ColorGreenText -TextSize 13 -TextPos 1

$page2 = Build-PageObject "WaveDeck Zeiten" "1795800001002" 6 4 $m2

$page1Json = ($page1 | ConvertTo-Json -Depth 20 -Compress)
$page2Json = ($page2 | ConvertTo-Json -Depth 20 -Compress)

$dataWrapper = [ordered]@{
    pages  = @($page1Json, $page2Json)
    flows  = @()
    values = @()
}
$dataJson = ($dataWrapper | ConvertTo-Json -Depth 5 -Compress)
$versionJson = '{"version":2}'

# Verify roundtrip & UTF-8 umlauts + AUTO_UPDATE_EVENT
$parsedWrapper = $dataJson | ConvertFrom-Json
$vp1 = $parsedWrapper.pages[0] | ConvertFrom-Json
$vp2 = $parsedWrapper.pages[1] | ConvertFrom-Json
if ($vp1.BUTTONS[0][0].E[0].KEY_TYPE -ne 'AUTO_UPDATE_EVENT') { throw 'Missing AUTO_UPDATE_EVENT!' }

if (Test-Path $outTpz2) { Remove-Item -Force $outTpz2 }
$zip = [System.IO.Compression.ZipFile]::Open($outTpz2, [System.IO.Compression.ZipArchiveMode]::Create)
try {
    $utf8NoBom = New-Object System.Text.UTF8Encoding($false)

    $vEntry = $zip.CreateEntry('version.json', [System.IO.Compression.CompressionLevel]::Optimal)
    $sw = New-Object System.IO.StreamWriter($vEntry.Open(), $utf8NoBom)
    $sw.Write($versionJson)
    $sw.Close()

    $dEntry = $zip.CreateEntry('data.json', [System.IO.Compression.CompressionLevel]::Optimal)
    $sw2 = New-Object System.IO.StreamWriter($dEntry.Open(), $utf8NoBom)
    $sw2.Write($dataJson)
    $sw2.Close()

    foreach ($iconName in $script:usedIcons) {
        $src = Join-Path $iconsDir $iconName
        if (-not (Test-Path $src)) { throw "Icon not found: $src" }
        [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
            $zip, $src, "img\$iconName", [System.IO.Compression.CompressionLevel]::Optimal) | Out-Null
    }
} finally {
    $zip.Dispose()
}

Write-Host "Updated $outTpz2 ($((Get-Item $outTpz2).Length) bytes)"
Write-Host "B[0,0].E[0] = $($vp1.BUTTONS[0][0].E[0].KEY_TYPE) -> $($vp1.BUTTONS[0][0].E[0].kTxt -replace "`n",' | ')"
Write-Host "B[0,2].T    = $($vp1.BUTTONS[0][2].T)"
