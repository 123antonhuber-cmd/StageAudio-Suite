import 'dart:convert';
import 'dart:io';

import 'package:path/path.dart' as p;

import '../data/stagebook_repository.dart';
import '../models/stagebook_models.dart';
import '../ui/theme/stage_theme.dart';
import '../utils/rich_lyrics_parser.dart';

class BandHelperImportReport {
  BandHelperImportReport({
    required this.jsonFileName,
    this.usersImported = 0,
    this.songsImported = 0,
    this.setlistsImported = 0,
    this.midiDevicesImported = 0,
    this.midiPresetsImported = 0,
    this.oscSongLinksExtracted = 0,
    this.documentRecordsTotal = 0,
    this.documentsMatched = 0,
    this.documentsMissing = 0,
    this.documentsDeduplicated = 0,
    this.totalBytesStored = 0,
    this.personalLyricsForFuegi = 0,
    this.personalLyricsForOtherUsers = 0,
    this.personalNotesForToni = 0,
    this.unnamedSetPlaceholdersAdded = 0,
    List<String>? missingSampleNames,
    List<String>? warnings,
  })  : missingSampleNames = missingSampleNames ?? <String>[],
        warnings = warnings ?? <String>[];

  final String jsonFileName;
  int usersImported;
  int songsImported;
  int setlistsImported;
  int midiDevicesImported;
  int midiPresetsImported;
  int oscSongLinksExtracted;
  int documentRecordsTotal;
  int documentsMatched;
  int documentsMissing;
  int documentsDeduplicated;
  int totalBytesStored;
  int personalLyricsForFuegi;
  int personalLyricsForOtherUsers;
  int personalNotesForToni;
  int unnamedSetPlaceholdersAdded;
  List<String> missingSampleNames;
  List<String> warnings;

  String get formattedStoredMb =>
      '${(totalBytesStored / (1024 * 1024)).toStringAsFixed(1)} MB';
}

class ParsedBandHelperBundle {
  const ParsedBandHelperBundle({
    required this.database,
    required this.oscLinksCount,
    required this.personalLyricsForFuegi,
    required this.personalLyricsForOtherUsers,
    required this.personalNotesForToni,
    required this.unnamedSetPlaceholdersAdded,
  });

  final StageBookDatabase database;
  final int oscLinksCount;
  final int personalLyricsForFuegi;
  final int personalLyricsForOtherUsers;
  final int personalNotesForToni;
  final int unnamedSetPlaceholdersAdded;
}

/// Normalizes filenames for resilient BandHelper matching:
/// - lowercased
/// - replaces Windows-forbidden filename chars with spaces/empty
/// - collapses spaces around `_` and `-`
/// - collapses multiple whitespace
String normalizeDocumentKey(String raw) {
  var s = raw.trim().toLowerCase();
  s = s.replaceAll(RegExp(r'[/\\:*?"<>|]'), ' ');
  s = s.replaceAll(RegExp(r'\s*_\s*'), '_');
  s = s.replaceAll(RegExp(r'\s*-\s*'), '-');
  s = s.replaceAll(RegExp(r'\s+\.'), '.');
  s = s.replaceAll(RegExp(r'\s+'), ' ');
  return s.trim();
}

/// Strips basic HTML tags (<p>, <br>, entities) from BandHelper notes.
String stripBandHelperHtml(String input) {
  if (input.isEmpty) return '';
  var s = input;
  s = s.replaceAll(RegExp(r'<br\s*/?>', caseSensitive: false), '\n');
  s = s.replaceAll(RegExp(r'</p\s*>', caseSensitive: false), '\n\n');
  s = s.replaceAll(RegExp(r'<p[^>]*>', caseSensitive: false), '');
  s = s.replaceAll(RegExp(r'</div\s*>', caseSensitive: false), '\n');
  s = s.replaceAll(RegExp(r'<[^>]+>'), '');
  s = s
      .replaceAll('&nbsp;', ' ')
      .replaceAll('&amp;', '&')
      .replaceAll('&lt;', '<')
      .replaceAll('&gt;', '>')
      .replaceAll('&quot;', '"')
      .replaceAll('&#39;', "'")
      .replaceAll('&apos;', "'");
  s = s.replaceAll(RegExp(r'\r\n?'), '\n');
  s = s.replaceAll(RegExp(r'\n{3,}'), '\n\n');
  return s.trim();
}

List<String> _splitCsv(String? raw) {
  if (raw == null || raw.trim().isEmpty) return <String>[];
  return raw
      .split(',')
      .map((e) => e.trim())
      .where((e) => e.isNotEmpty)
      .toList();
}

/// Appends [addition] to [existing] only if not already present (case-insensitive trim check).
String _appendUniqueBlock(String existing, String addition) {
  final cleanAdd = addition.trim();
  if (cleanAdd.isEmpty) return existing;
  final cleanExisting = existing.trim();
  if (cleanExisting.isEmpty) return cleanAdd;
  if (cleanExisting.toLowerCase().contains(cleanAdd.toLowerCase())) {
    return cleanExisting;
  }
  return '$cleanExisting\n\n$cleanAdd';
}

/// Strips trailing OSC type suffix like `(s)`, `(i)`, `(f)` from BandHelper OSC arg strings.
String stripOscTypeSuffix(String rawArg) {
  final trimmed = rawArg.trim();
  final match =
      RegExp(r'^(.*)\((s|i|f|t|b)\)$', caseSensitive: false).firstMatch(trimmed);
  if (match != null) {
    return match.group(1)!.trim();
  }
  return trimmed;
}

/// Finds a band user ID by preferred name (case-insensitive), falling back to [preferredName].
String _resolveBandUserId(List<BandUser> users, String preferredName) {
  for (final u in users) {
    if (u.id.toLowerCase() == preferredName.toLowerCase() ||
        u.displayName.toLowerCase() == preferredName.toLowerCase()) {
      return u.id;
    }
  }
  return preferredName;
}

/// Pure parser for BandHelper Project JSON (+ optional TSV lyrics/notes text).
///
/// Band-specific ownership rules:
/// - **`personal_lyrics_<User>`** (e.g. `personal_lyrics_Fuegi` = 144 songs,
///   `personal_lyrics_Wolfi` = 21 songs) are imported **with HTML formatting preserved**
///   exclusively for that specific user!
/// - **`song.lyrics`** (fallback) & **`personal_lyrics`** are assigned strictly to **Fuegi** (Jörg).
/// - **`song.notes`**, **`personal_notes`**, and custom field **`Notiz`** are assigned strictly to **toni**.
/// - **`midi_programs`** (`deviceId|bankMsb|bankLsb|pc`) are imported as **ONE unified
///   `MidiStepType.programChange` step** carrying `bankMsb`, `bankLsb`, and `number` (PC).
/// - **Documents** keep their explicit `users` list from BandHelper (never auto-shared).
/// - **Setlists** preserve named `set_list_set_name` / `set_list_pause_name` markers AND
///   convert bare `-` tokens into editable numbered `Set N` placeholders and `~` into `Pause`.
ParsedBandHelperBundle parseBandHelperJson(
  Map<String, dynamic> root, {
  String? optionalSongsTsvContent,
  int fm9AutoDelayMs = 40,
}) {
  final usersSet = <String>{};

  void collectUsers(Map<String, dynamic> section) {
    for (final entry in section.values) {
      if (entry is Map<String, dynamic>) {
        usersSet.addAll(_splitCsv(entry['users']?.toString()));
      }
    }
  }

  final docSection = root['document'] as Map<String, dynamic>? ?? const {};
  final midiDevSection = root['midi_device'] as Map<String, dynamic>? ?? const {};
  final midiPresetSection = root['midi_preset'] as Map<String, dynamic>? ?? const {};
  final setListSection = root['set_list'] as Map<String, dynamic>? ?? const {};
  final setNamesSection = root['set_list_set_name'] as Map<String, dynamic>? ?? const {};
  final pauseNamesSection = root['set_list_pause_name'] as Map<String, dynamic>? ?? const {};
  final customFieldSection = root['custom_field'] as Map<String, dynamic>? ?? const {};
  final tagSection = root['tag'] as Map<String, dynamic>? ?? const {};
  final songSection = root['song'] as Map<String, dynamic>? ?? const {};

  collectUsers(docSection);
  collectUsers(midiDevSection);
  collectUsers(midiPresetSection);
  collectUsers(setListSection);
  collectUsers(customFieldSection);

  // Also discover users from `personal_lyrics_<User>` keys on songs
  for (final songObj in songSection.values) {
    if (songObj is Map<String, dynamic>) {
      for (final key in songObj.keys) {
        if (key.startsWith('personal_lyrics_') && key.length > 16) {
          final suffix = key.substring(16).trim();
          if (suffix.isNotEmpty) usersSet.add(suffix);
        }
      }
    }
  }

  // Build ordered BandUser list; configure Fuegi (Jörg / drummer) for high-contrast reflow lyrics.
  final sortedUserNames = usersSet.toList()
    ..sort((a, b) => a.toLowerCase().compareTo(b.toLowerCase()));
  final users = sortedUserNames.map((name) {
    final isDrummer = name.toLowerCase() == 'fuegi';
    return BandUser(
      id: name,
      displayName: name,
      role: 'admin',
      preferredViewMode: isDrummer ? ViewMode.reflowText : ViewMode.document,
      contrastPreset:
          isDrummer ? ContrastPreset.yellowOnBlack : ContrastPreset.whiteOnBlack,
      defaultFontSizePt: isDrummer ? 34.0 : 28.0,
    );
  }).toList();

  final fuegiUserId = _resolveBandUserId(users, 'Fuegi');
  final toniUserId = _resolveBandUserId(users, 'toni');

  // Custom field ID -> Name map
  final customFieldNames = <String, String>{};
  for (final e in customFieldSection.entries) {
    if (e.value is Map<String, dynamic>) {
      final name = (e.value as Map<String, dynamic>)['name']?.toString().trim() ?? '';
      if (name.isNotEmpty) customFieldNames[e.key] = name;
    }
  }

  // Tag ID -> Name map
  final tagNames = <String, String>{};
  for (final e in tagSection.entries) {
    if (e.value is Map<String, dynamic>) {
      final name = (e.value as Map<String, dynamic>)['name']?.toString().trim() ?? '';
      if (name.isNotEmpty) tagNames[e.key] = name;
    }
  }

  // MIDI devices
  final midiDevices = <String, MidiDevice>{};
  for (final e in midiDevSection.entries) {
    if (e.value is! Map<String, dynamic>) continue;
    final m = e.value as Map<String, dynamic>;
    final numberingRaw = m['numbering']?.toString() ?? '1';
    midiDevices[e.key] = MidiDevice(
      id: e.key,
      name: m['name']?.toString().trim() ?? e.key,
      channel: int.tryParse(m['channel']?.toString() ?? '') ?? 1,
      numbering: numberingRaw == '0' ? '0-127' : '1-128',
      portHint: m['port']?.toString().trim() ?? '',
      users: _splitCsv(m['users']?.toString()),
      active: m['active']?.toString() != '0',
    );
  }

  // MIDI presets (UNIFIED MSB/LSB/PC + OSC extraction)
  final midiPresets = <String, MidiPreset>{};
  for (final e in midiPresetSection.entries) {
    if (e.value is! Map<String, dynamic>) continue;
    final m = e.value as Map<String, dynamic>;
    final steps = <MidiCommandStep>[];
    final devicesWithPc = <String>{};

    // midi_programs: "deviceId|bankMsb|bankLsb|pc,..." -> ONE unified command step
    for (final rawProg in _splitCsv(m['midi_programs']?.toString())) {
      final parts = rawProg.split('|');
      if (parts.length < 4) continue;
      final devId = parts[0].trim();
      final dev = midiDevices[devId];
      final devName = dev?.name ?? devId;
      final ch = dev?.channel ?? 1;
      final msbStr = parts[1].trim();
      final lsbStr = parts[2].trim();
      final pcStr = parts[3].trim();

      final msb = msbStr.isNotEmpty ? int.tryParse(msbStr) : null;
      final lsb = lsbStr.isNotEmpty ? int.tryParse(lsbStr) : null;
      final pc = pcStr.isNotEmpty ? int.tryParse(pcStr) : null;

      if (pc != null || msb != null || lsb != null) {
        steps.add(MidiCommandStep(
          type: MidiStepType.programChange,
          deviceId: devId,
          deviceName: devName,
          channel: ch,
          bankMsb: msb,
          bankLsb: lsb,
          number: pc ?? 0,
        ));
        if (pc != null) {
          devicesWithPc.add(devId);
        }
      }
    }

    // midi_controllers: "deviceId|cc|val,..."
    final insertedDelayForDev = <String>{};
    for (final rawCc in _splitCsv(m['midi_controllers']?.toString())) {
      final parts = rawCc.split('|');
      if (parts.length < 3) continue;
      final devId = parts[0].trim();
      final dev = midiDevices[devId];
      final devName = dev?.name ?? devId;
      final ch = dev?.channel ?? 1;
      final ccNum = int.tryParse(parts[1].trim());
      final ccVal = int.tryParse(parts[2].trim()) ?? 0;
      if (ccNum == null) continue;

      // Insert safety delay between Program Change and Scene/CC on the same device (e.g. FM9)
      if (devicesWithPc.contains(devId) &&
          !insertedDelayForDev.contains(devId) &&
          fm9AutoDelayMs > 0) {
        steps.add(MidiCommandStep(
          type: MidiStepType.delayMs,
          deviceId: devId,
          deviceName: devName,
          delayMs: fm9AutoDelayMs,
        ));
        insertedDelayForDev.add(devId);
      }

      steps.add(MidiCommandStep(
        type: MidiStepType.controlChange,
        deviceId: devId,
        deviceName: devName,
        channel: ch,
        number: ccNum,
        value: ccVal,
      ));
    }

    // osc_messages: "deviceId|/stageplayer/song|Song Name(s)"
    var oscAddress = '';
    var oscArg = '';
    final rawOscList = _splitCsv(m['osc_messages']?.toString());
    if (rawOscList.isNotEmpty) {
      final oscParts = rawOscList.first.split('|');
      if (oscParts.length >= 2) {
        oscAddress = oscParts[1].trim();
      }
      if (oscParts.length >= 3) {
        oscArg = stripOscTypeSuffix(oscParts.sublist(2).join('|'));
      }
    }

    midiPresets[e.key] = MidiPreset(
      id: e.key,
      name: m['name']?.toString().trim() ?? e.key,
      users: _splitCsv(m['users']?.toString()),
      steps: steps,
      oscAddress: oscAddress,
      oscArg: oscArg,
      notes: m['notes']?.toString().trim() ?? '',
      active: m['active']?.toString() != '0',
    );
  }

  // Document records
  final documents = <String, DocumentAsset>{};
  for (final e in docSection.entries) {
    if (e.value is! Map<String, dynamic>) continue;
    final m = e.value as Map<String, dynamic>;
    final name = m['name']?.toString().trim() ?? '';
    final format = (m['format']?.toString().trim() ?? '').toLowerCase();
    documents[e.key] = DocumentAsset(
      id: e.key,
      name: name,
      format: format,
      byteSize: int.tryParse(m['filesize']?.toString() ?? '') ?? 0,
      users: _splitCsv(m['users']?.toString()),
      active: m['active']?.toString() != '0',
    );
  }

  // Songs + personal_lyrics_<User> (HTML preserved!) + personal notes (toni)
  final songs = <String, Song>{};
  final userSongSettings = <String, UserSongSettings>{};
  var oscLinksCount = 0;

  UserSongSettings ensureUserSong(String userId, String songId) {
    final key = '$userId::$songId';
    return userSongSettings.putIfAbsent(
      key,
      () => UserSongSettings(userId: userId, songId: songId),
    );
  }

  for (final e in songSection.entries) {
    if (e.value is! Map<String, dynamic>) continue;
    final m = e.value as Map<String, dynamic>;

    final resolvedTags = _splitCsv(m['tags']?.toString())
        .map((id) => tagNames[id] ?? '')
        .where((name) => name.isNotEmpty)
        .toList();

    final customFields = <String, String>{};
    var toniCustomNotiz = '';
    for (final cf in customFieldNames.entries) {
      final val = m['custom_${cf.key}']?.toString().trim() ?? '';
      if (val.isEmpty) continue;
      if (cf.value.toLowerCase() == 'notiz') {
        toniCustomNotiz = val;
      } else {
        customFields[cf.value] = val;
      }
    }

    final docIds = _splitCsv(m['documents']?.toString());
    final presetIds = _splitCsv(m['midi_presets']?.toString());

    var stagePlayerSongName = '';
    for (final pid in presetIds) {
      final preset = midiPresets[pid];
      if (preset != null &&
          preset.oscAddress.toLowerCase().startsWith('/stageplayer/song') &&
          preset.oscArg.isNotEmpty) {
        stagePlayerSongName = preset.oscArg;
        oscLinksCount++;
        break;
      }
    }

    final updatedRaw = m['date_updated']?.toString().replaceFirst(' ', 'T');
    final updatedAt = DateTime.tryParse('${updatedRaw ?? ''}Z')?.toUtc() ??
        DateTime.now().toUtc();

    // 1. Dynamic `personal_lyrics_<UserName>` (KEEP HTML FORMATTING!)
    for (final entry in m.entries) {
      if (entry.key.startsWith('personal_lyrics_') && entry.key.length > 16) {
        final rawHtml = cleanBandHelperHtmlKeepFormatting(
          entry.value?.toString() ?? '',
        );
        if (rawHtml.isEmpty) continue;
        final rawUser = entry.key.substring(16).trim();
        final resolvedUser = _resolveBandUserId(users, rawUser);
        final uss = ensureUserSong(resolvedUser, e.key);
        uss.reflowLyricsText = rawHtml;
      }
    }

    // 2. Fallback: generic `personal_lyrics`, `lyrics`, & `chords` -> strictly Fuegi (Jörg), keep HTML
    final genericPersonalLyrics = cleanBandHelperHtmlKeepFormatting(
      m['personal_lyrics']?.toString() ?? '',
    );
    final genericLyrics = cleanBandHelperHtmlKeepFormatting(
      m['lyrics']?.toString() ?? '',
    );
    final genericChords = cleanBandHelperHtmlKeepFormatting(
      m['chords']?.toString() ?? '',
    );
    if (genericPersonalLyrics.isNotEmpty) {
      final fuegiUss = ensureUserSong(fuegiUserId, e.key);
      if (fuegiUss.reflowLyricsText.trim().isEmpty) {
        fuegiUss.reflowLyricsText = genericPersonalLyrics;
      }
    }
    if (genericLyrics.isNotEmpty) {
      final fuegiUss = ensureUserSong(fuegiUserId, e.key);
      if (fuegiUss.reflowLyricsText.trim().isEmpty) {
        fuegiUss.reflowLyricsText = genericLyrics;
      }
    }
    if (genericChords.isNotEmpty) {
      final fuegiUss = ensureUserSong(fuegiUserId, e.key);
      if (fuegiUss.reflowLyricsText.trim().isEmpty) {
        fuegiUss.reflowLyricsText = genericChords;
      }
    }

    // Preserve BandHelper `auto_scroll_pre_roll` (> 0) for Fuegi if set
    final preRollSec = double.tryParse(m['auto_scroll_pre_roll']?.toString() ?? '') ?? 0.0;
    if (preRollSec > 0) {
      final fuegiUss = ensureUserSong(fuegiUserId, e.key);
      fuegiUss.autoscrollDelaySec = preRollSec;
    }

    // 3. Notes (`song.notes` + `personal_notes` + custom `Notiz`) -> strictly toni
    final cleanedNotes = stripBandHelperHtml(m['notes']?.toString() ?? '');
    final cleanedPersonalNotes =
        stripBandHelperHtml(m['personal_notes']?.toString() ?? '');
    if (cleanedNotes.isNotEmpty ||
        cleanedPersonalNotes.isNotEmpty ||
        toniCustomNotiz.isNotEmpty) {
      final toniUss = ensureUserSong(toniUserId, e.key);
      toniUss.personalNotes =
          _appendUniqueBlock(toniUss.personalNotes, cleanedNotes);
      toniUss.personalNotes =
          _appendUniqueBlock(toniUss.personalNotes, cleanedPersonalNotes);
      toniUss.personalNotes =
          _appendUniqueBlock(toniUss.personalNotes, toniCustomNotiz);
    }

    songs[e.key] = Song(
      id: e.key,
      title: m['name']?.toString().trim() ?? 'Unbenannt',
      artist: m['artist']?.toString().trim() ?? '',
      color: m['color']?.toString().trim() ?? '',
      musicalKey: m['key']?.toString().trim() ?? '',
      timeSignature: m['time_signature']?.toString().trim() ?? '',
      tempo: m['tempo']?.toString().trim() ?? '',
      durationSec: int.tryParse(m['duration']?.toString() ?? '') ?? 0,
      tags: resolvedTags,
      customFields: customFields,
      stagePlayerSongName: stagePlayerSongName,
      sharedLyrics: '',
      sharedNotes: '',
      documentIds: docIds,
      midiPresetIds: presetIds,
      active: m['active']?.toString() != '0',
      updatedAt: updatedAt,
      updatedBy: 'BandHelper Import',
    );
  }

  // Optional merge of songs_*.txt TSV (only fills empty personal lyrics/notes)
  if (optionalSongsTsvContent != null && optionalSongsTsvContent.trim().isNotEmpty) {
    _mergeSongsTsvPersonalText(
      optionalSongsTsvContent,
      songs,
      fuegiUserId,
      toniUserId,
      userSongSettings,
    );
  }

  final personalLyricsForFuegi = userSongSettings.values
      .where((u) =>
          u.userId.toLowerCase() == fuegiUserId.toLowerCase() &&
          u.reflowLyricsText.trim().isNotEmpty)
      .length;
  final personalLyricsForOtherUsers = userSongSettings.values
      .where((u) =>
          u.userId.toLowerCase() != fuegiUserId.toLowerCase() &&
          u.reflowLyricsText.trim().isNotEmpty)
      .length;
  final personalNotesForToni = userSongSettings.values
      .where((u) =>
          u.userId.toLowerCase() == toniUserId.toLowerCase() &&
          u.personalNotes.trim().isNotEmpty)
      .length;

  // Setlists (preserving named sets AND turning bare '-' into Set N placeholders and '~' into Pause)
  final setlists = <Setlist>[];
  var unnamedSetPlaceholdersAdded = 0;

  for (final e in setListSection.entries) {
    if (e.value is! Map<String, dynamic>) continue;
    final m = e.value as Map<String, dynamic>;
    final entries = <SetlistEntry>[];
    final tokens = _splitCsv(m['songs']?.toString());
    var unnamedSetCounter = 0;

    for (var i = 0; i < tokens.length; i++) {
      final token = tokens[i];
      if (token == '-') {
        unnamedSetCounter++;
        unnamedSetPlaceholdersAdded++;
        entries.add(SetlistEntry(
          id: '${e.key}_m_$i',
          entryType: SetlistEntryType.setBreak,
          label: 'Set $unnamedSetCounter',
        ));
        continue;
      }
      if (token == '~') {
        entries.add(SetlistEntry(
          id: '${e.key}_m_$i',
          entryType: SetlistEntryType.pause,
          label: 'Pause',
        ));
        continue;
      }
      if (token.startsWith('~') && token.length > 1) {
        final markerId = token.substring(1);
        final pauseObj = pauseNamesSection[markerId];
        final label = pauseObj is Map<String, dynamic>
            ? (pauseObj['name']?.toString().trim() ?? 'Pause')
            : 'Pause';
        entries.add(SetlistEntry(
          id: '${e.key}_m_$i',
          entryType: SetlistEntryType.pause,
          label: label.isNotEmpty ? label : 'Pause',
        ));
        continue;
      }
      if (token.startsWith('-') && token.length > 1) {
        final markerId = token.substring(1);
        final setObj = setNamesSection[markerId];
        if (setObj is Map<String, dynamic>) {
          entries.add(SetlistEntry(
            id: '${e.key}_m_$i',
            entryType: SetlistEntryType.setBreak,
            label: setObj['name']?.toString().trim() ?? 'Set',
          ));
          continue;
        }
        final pauseObj = pauseNamesSection[markerId];
        if (pauseObj is Map<String, dynamic>) {
          entries.add(SetlistEntry(
            id: '${e.key}_m_$i',
            entryType: SetlistEntryType.pause,
            label: pauseObj['name']?.toString().trim() ?? 'Pause',
          ));
          continue;
        }
        unnamedSetCounter++;
        unnamedSetPlaceholdersAdded++;
        entries.add(SetlistEntry(
          id: '${e.key}_m_$i',
          entryType: SetlistEntryType.setBreak,
          label: 'Set $unnamedSetCounter',
        ));
        continue;
      }
      if (songs.containsKey(token)) {
        entries.add(SetlistEntry(
          id: '${e.key}_s_$i',
          entryType: SetlistEntryType.song,
          songId: token,
        ));
      }
    }

    final updatedRaw = m['date_updated']?.toString().replaceFirst(' ', 'T');
    final updatedAt = DateTime.tryParse('${updatedRaw ?? ''}Z')?.toUtc() ??
        DateTime.now().toUtc();

    setlists.add(Setlist(
      id: e.key,
      name: m['name']?.toString().trim() ?? 'Setlist',
      users: _splitCsv(m['users']?.toString()),
      entries: entries,
      notes: stripBandHelperHtml(m['notes']?.toString() ?? ''),
      isFavorite: m['favorite']?.toString() == '1',
      updatedAt: updatedAt,
      updatedBy: 'BandHelper Import',
    ));
  }

  final distinctTagNames = tagNames.values
      .map((t) => t.trim())
      .where((t) => t.isNotEmpty)
      .toSet()
      .toList()
    ..sort((a, b) => a.toLowerCase().compareTo(b.toLowerCase()));
  final importedGenres = [
    for (var i = 0; i < distinctTagNames.length; i++)
      NamedColorOption(
        id: 'genre_${distinctTagNames[i].toLowerCase().replaceAll(RegExp(r'[^a-z0-9]+'), '_')}_$i',
        name: distinctTagNames[i],
        colorValue:
            kConfigurableColorSwatches[i % kConfigurableColorSwatches.length]
                .toARGB32(),
      ),
  ];

  final db = StageBookDatabase(
    users: users,
    genres: importedGenres,
    songs: songs,
    setlists: setlists,
    documents: documents,
    midiDevices: midiDevices,
    midiPresets: midiPresets,
    userSongSettings: userSongSettings,
    settings: AppSettings(
      activeUserId: users.any((u) => u.id == 'toni')
          ? 'toni'
          : (users.isNotEmpty ? users.first.id : ''),
      activeSetlistId: setlists.isNotEmpty ? setlists.first.id : '',
    ),
  );

  return ParsedBandHelperBundle(
    database: db,
    oscLinksCount: oscLinksCount,
    personalLyricsForFuegi: personalLyricsForFuegi,
    personalLyricsForOtherUsers: personalLyricsForOtherUsers,
    personalNotesForToni: personalNotesForToni,
    unnamedSetPlaceholdersAdded: unnamedSetPlaceholdersAdded,
  );
}

void _mergeSongsTsvPersonalText(
  String tsvContent,
  Map<String, Song> songs,
  String fuegiUserId,
  String toniUserId,
  Map<String, UserSongSettings> userSongSettings,
) {
  final lines = const LineSplitter().convert(tsvContent);
  if (lines.length < 2) return;

  final headers = lines.first.split('\t').map((h) => h.trim().toUpperCase()).toList();
  int colIndex(List<String> candidates) {
    for (final c in candidates) {
      final idx = headers.indexOf(c);
      if (idx >= 0) return idx;
    }
    return -1;
  }

  final titleCol = colIndex(['TITEL', 'NAME', 'TITLE']);
  final personalLyricsHtmlCol = colIndex(['PERSÖNLICHER SONGTEXT (HTML)']);
  final sharedLyricsHtmlCol = colIndex(['GEMEINSAMER SONGTEXT (HTML)']);
  final personalLyricsCol = colIndex(['PERSÖNLICHER SONGTEXT', 'PERSONAL LYRICS']);
  final sharedLyricsCol = colIndex(['GEMEINSAMER SONGTEXT', 'SHARED LYRICS']);
  final customNotizCol = colIndex(['NOTIZ']);
  final sharedNotesCol = colIndex(['GEMEINSAME NOTIZEN', 'SHARED NOTES']);
  final personalNotesCol = colIndex(['PERSÖNLICHE NOTIZEN', 'PERSONAL NOTES']);
  if (titleCol < 0) return;

  final songsByTitle = <String, Song>{};
  for (final s in songs.values) {
    songsByTitle[s.title.trim().toLowerCase()] = s;
  }

  UserSongSettings ensure(String userId, String songId) {
    final key = '$userId::$songId';
    return userSongSettings.putIfAbsent(
      key,
      () => UserSongSettings(userId: userId, songId: songId),
    );
  }

  for (var i = 1; i < lines.length; i++) {
    final cols = lines[i].split('\t');
    if (cols.length <= titleCol) continue;
    final title = cols[titleCol].trim().toLowerCase();
    final song = songsByTitle[title];
    if (song == null) continue;

    String rawCol(int idx) => (idx >= 0 && cols.length > idx) ? cols[idx].trim() : '';

    // Only fill Fuegi's lyrics if not already imported from personal_lyrics_Fuegi JSON
    final existingFuegi = userSongSettings['$fuegiUserId::${song.id}'];
    if (existingFuegi == null || existingFuegi.reflowLyricsText.trim().isEmpty) {
      final lyr = cleanBandHelperHtmlKeepFormatting(rawCol(personalLyricsHtmlCol)).isNotEmpty
          ? cleanBandHelperHtmlKeepFormatting(rawCol(personalLyricsHtmlCol))
          : (cleanBandHelperHtmlKeepFormatting(rawCol(sharedLyricsHtmlCol)).isNotEmpty
              ? cleanBandHelperHtmlKeepFormatting(rawCol(sharedLyricsHtmlCol))
              : (rawCol(personalLyricsCol).isNotEmpty
                  ? rawCol(personalLyricsCol)
                  : rawCol(sharedLyricsCol)));
      if (lyr.isNotEmpty) {
        final fuegi = ensure(fuegiUserId, song.id);
        fuegi.reflowLyricsText = lyr;
      }
    }

    // All notes belong exclusively to toni
    final pNotes = stripBandHelperHtml(rawCol(personalNotesCol));
    final sNotes = stripBandHelperHtml(rawCol(sharedNotesCol));
    final cNotiz = stripBandHelperHtml(rawCol(customNotizCol));
    if (pNotes.isNotEmpty || sNotes.isNotEmpty || cNotiz.isNotEmpty) {
      final toni = ensure(toniUserId, song.id);
      toni.personalNotes = _appendUniqueBlock(toni.personalNotes, sNotes);
      toni.personalNotes = _appendUniqueBlock(toni.personalNotes, pNotes);
      toni.personalNotes = _appendUniqueBlock(toni.personalNotes, cNotiz);
    }
  }
}

class BandHelperImporter {
  /// Imports a BandHelper backup folder (read-only!) into [repo].
  /// Optionally set [copyAssetsToCache] = false for fast dry-run/test verification.
  static Future<BandHelperImportReport> importFromDirectory(
    Directory backupDir,
    StageBookRepository repo, {
    bool copyAssetsToCache = true,
    void Function(String status, double progress)? onProgress,
  }) async {
    if (!await backupDir.exists()) {
      throw ArgumentError('Backup-Ordner existiert nicht: ${backupDir.path}');
    }

    onProgress?.call('Suche BandHelper-Projektdateien...', 0.05);

    Future<({File? json, File? tsv, Directory? docs})> scanDir(
      Directory dir,
    ) async {
      File? foundJson;
      File? foundTsv;
      Directory? foundDocs;
      await for (final entity in dir.list(followLinks: false)) {
        final base = p.basename(entity.path).toLowerCase();
        if (entity is File && base.endsWith('.json')) {
          if (foundJson == null ||
              (await entity.length()) > (await foundJson.length())) {
            foundJson = entity;
          }
        } else if (entity is File &&
            base.startsWith('songs') &&
            base.endsWith('.txt')) {
          foundTsv = entity;
        } else if (entity is Directory && base.startsWith('documents')) {
          foundDocs = entity;
        }
      }
      return (json: foundJson, tsv: foundTsv, docs: foundDocs);
    }

    var scanned = await scanDir(backupDir);

    // If the user selected a parent folder (e.g. "Bandhelper Sicherung" containing
    // a dated subfolder "24.12.2026"), automatically check immediate child folders.
    if (scanned.json == null) {
      final subDirs = <Directory>[];
      await for (final entity in backupDir.list(followLinks: false)) {
        if (entity is Directory) subDirs.add(entity);
      }
      subDirs.sort((a, b) => b.path.compareTo(a.path));
      for (final sub in subDirs) {
        final subScan = await scanDir(sub);
        if (subScan.json != null) {
          scanned = subScan;
          break;
        }
      }
    }

    final jsonFile = scanned.json;
    final songsTsvFile = scanned.tsv;
    final documentsDir = scanned.docs;

    if (jsonFile == null) {
      throw StateError(
        'Keine BandHelper-Projektdatei (*.json) gefunden in:\n${backupDir.path}',
      );
    }

    onProgress?.call('Lese ${p.basename(jsonFile.path)}...', 0.15);
    final rawJson = await jsonFile.readAsString(encoding: utf8);
    final decoded = jsonDecode(rawJson) as Map<String, dynamic>;

    String? tsvContent;
    if (songsTsvFile != null) {
      try {
        tsvContent = await songsTsvFile.readAsString(encoding: utf8);
      } catch (_) {}
    }

    onProgress?.call('Analysiere Songs, Setlists & MIDI/OSC...', 0.25);
    final bundle = parseBandHelperJson(
      decoded,
      optionalSongsTsvContent: tsvContent,
    );
    final db = bundle.database;

    final report = BandHelperImportReport(
      jsonFileName: p.basename(jsonFile.path),
      usersImported: db.users.length,
      songsImported: db.songs.length,
      setlistsImported: db.setlists.length,
      midiDevicesImported: db.midiDevices.length,
      midiPresetsImported: db.midiPresets.length,
      oscSongLinksExtracted: bundle.oscLinksCount,
      documentRecordsTotal: db.documents.length,
      personalLyricsForFuegi: bundle.personalLyricsForFuegi,
      personalLyricsForOtherUsers: bundle.personalLyricsForOtherUsers,
      personalNotesForToni: bundle.personalNotesForToni,
      unnamedSetPlaceholdersAdded: bundle.unnamedSetPlaceholdersAdded,
    );

    // Index physical document files
    final exactFiles = <String, File>{};
    final normalizedFiles = <String, File>{};
    if (documentsDir != null && await documentsDir.exists()) {
      onProgress?.call('Indiziere Dokumenten-Ordner...', 0.35);
      await for (final entity in documentsDir.list(followLinks: false)) {
        if (entity is! File) continue;
        final fileName = p.basename(entity.path);
        exactFiles[fileName.toLowerCase()] = entity;
        normalizedFiles[normalizeDocumentKey(fileName)] = entity;
      }
    } else {
      report.warnings.add(
        'Kein "documents_*"-Ordner gefunden — Dokumente konnten nicht kopiert werden.',
      );
    }

    // Match & optionally deduplicate-copy documents
    final docEntries = db.documents.values.toList();
    final seenHashes = <String>{};
    for (var i = 0; i < docEntries.length; i++) {
      final doc = docEntries[i];
      if (doc.name.trim().isEmpty && doc.format.trim().isEmpty) {
        report.documentsMissing++;
        continue;
      }

      final candidateWithExt =
          doc.format.isNotEmpty ? '${doc.name}.${doc.format}' : doc.name;
      File? matched = exactFiles[candidateWithExt.toLowerCase()] ??
          exactFiles[doc.name.toLowerCase()] ??
          normalizedFiles[normalizeDocumentKey(candidateWithExt)] ??
          normalizedFiles[normalizeDocumentKey(doc.name)];

      if (matched == null) {
        report.documentsMissing++;
        if (report.missingSampleNames.length < 15) {
          report.missingSampleNames.add(candidateWithExt);
        }
        continue;
      }

      report.documentsMatched++;
      doc.originalFilename = p.basename(matched.path);
      if (doc.format.isEmpty) {
        doc.format = p.extension(matched.path).toLowerCase().replaceAll('.', '');
      }

      if (copyAssetsToCache) {
        final stored = await repo.storeAssetFile(matched, doc.format);
        doc.sha256 = stored.sha256Hex;
        doc.localRelPath = stored.relPath;
        doc.byteSize = stored.byteSize;
        if (seenHashes.contains(stored.sha256Hex) || stored.wasDeduplicated) {
          report.documentsDeduplicated++;
        } else {
          seenHashes.add(stored.sha256Hex);
          report.totalBytesStored += stored.byteSize;
        }
      }

      if (i % 25 == 0 || i == docEntries.length - 1) {
        final pct = 0.35 + 0.60 * ((i + 1) / docEntries.length);
        onProgress?.call(
          'Dokumente abgleichen (${i + 1}/${docEntries.length})...',
          pct,
        );
      }
    }

    onProgress?.call('Speichere StageBook-Datenbank...', 0.96);
    await repo.replaceDatabase(db);
    onProgress?.call('Import abgeschlossen!', 1.0);
    return report;
  }
}
