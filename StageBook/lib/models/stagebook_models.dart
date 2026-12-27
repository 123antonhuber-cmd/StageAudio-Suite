import 'dart:convert';

enum ViewMode {
  document,
  reflowText,
}

enum ContrastPreset {
  yellowOnBlack,
  whiteOnBlack,
  greenOnBlack,
  blackOnWhite,
}

enum AutoscrollMode {
  off,
  stagePlayerSync,
  timer,
}

enum MidiStepType {
  bankMsb,
  bankLsb,
  programChange,
  controlChange,
  delayMs,
}

enum DeviceProtocol {
  midi,
  osc,
}

enum StageThemePreset {
  stageDark,
  oledBlack,
  studioWarm,
  midnightBlue,
  daylightContrast,
}

enum StageDisplayDensity {
  compact,
  standard,
  stageLarge,
}

enum EmptySheetBackgroundMode {
  editPrompt,
  none,
  stageBookLogo,
  soundCelebrationLogo,
  songTitle,
}

enum PersonalNotesColorScheme {
  globalTheme,
  amber,
  cyan,
  green,
  red,
  neutral,
  yellowOnBlack,
  whiteOnBlack,
}

class NamedColorOption {
  NamedColorOption({
    required this.id,
    required this.name,
    required this.colorValue,
    List<String>? aliases,
  }) : aliases = aliases ?? <String>[];

  final String id;
  String name;
  int colorValue; // 0xAARRGGBB
  List<String> aliases;

  bool matches(String raw) {
    final cleaned = raw.trim().toLowerCase();
    if (cleaned.isEmpty) return false;
    final primary = cleaned.split(RegExp(r'[/,]')).first.trim();
    if (primary == name.trim().toLowerCase() ||
        cleaned == name.trim().toLowerCase()) {
      return true;
    }
    if (primary.contains(name.trim().toLowerCase())) return true;
    for (final a in aliases) {
      final al = a.trim().toLowerCase();
      if (al.isNotEmpty && (primary.contains(al) || cleaned.contains(al))) {
        return true;
      }
    }
    return false;
  }

  NamedColorOption copy() => NamedColorOption(
        id: id,
        name: name,
        colorValue: colorValue,
        aliases: List<String>.from(aliases),
      );

  Map<String, dynamic> toJson() => {
        'id': id,
        'name': name,
        'colorValue': colorValue,
        if (aliases.isNotEmpty) 'aliases': aliases,
      };

  factory NamedColorOption.fromJson(Map<String, dynamic> json) =>
      NamedColorOption(
        id: json['id'] as String? ?? '',
        name: json['name'] as String? ?? '',
        colorValue: (json['colorValue'] as num?)?.toInt() ?? 0xFF38BDF8,
        aliases: (json['aliases'] as List<dynamic>?)
                ?.map((e) => e.toString())
                .toList() ??
            <String>[],
      );
}

List<NamedColorOption> defaultSingerOptions() => [
      NamedColorOption(
        id: 'singer_frau',
        name: 'Frau',
        colorValue: 0xFFEC4899,
        aliases: ['Sängerin', 'Saengerin', 'Bianca', 'Kessy'],
      ),
      NamedColorOption(
        id: 'singer_toni',
        name: 'Toni',
        colorValue: 0xFF38BDF8,
      ),
      NamedColorOption(
        id: 'singer_joerg',
        name: 'Jörg',
        colorValue: 0xFFF59E0B,
        aliases: ['Joerg', 'Fuegi'],
      ),
      NamedColorOption(
        id: 'singer_wolfi',
        name: 'Wolfi',
        colorValue: 0xFF22C55E,
      ),
      NamedColorOption(
        id: 'singer_frank',
        name: 'Frank',
        colorValue: 0xFFA78BFA,
      ),
      NamedColorOption(
        id: 'singer_inst',
        name: 'Instrumental',
        colorValue: 0xFF94A3B8,
        aliases: ['Intrumental'],
      ),
    ];

List<NamedColorOption> defaultGuitarOptions() => [
      NamedColorOption(
        id: 'guitar_acoustik',
        name: 'Acoustik',
        colorValue: 0xFFF59E0B,
        aliases: ['Acoustic', 'Akustik', 'Akoustik'],
      ),
      NamedColorOption(
        id: 'guitar_12er',
        name: '12er',
        colorValue: 0xFFFF7A1A,
        aliases: ['12'],
      ),
      NamedColorOption(
        id: 'guitar_tele',
        name: 'Tele',
        colorValue: 0xFF38BDF8,
      ),
      NamedColorOption(
        id: 'guitar_strat',
        name: 'Strat',
        colorValue: 0xFFF87171,
      ),
      NamedColorOption(
        id: 'guitar_cort',
        name: 'Cort',
        colorValue: 0xFF2DD4BF,
      ),
      NamedColorOption(
        id: 'guitar_godin',
        name: 'Godin',
        colorValue: 0xFFC084FC,
      ),
    ];

List<NamedColorOption> defaultKeysOptions() => [
      NamedColorOption(id: 'keys_piano', name: 'Piano', colorValue: 0xFF38BDF8),
      NamedColorOption(id: 'keys_epiano', name: 'E-Piano', colorValue: 0xFF2DD4BF),
      NamedColorOption(id: 'keys_organ', name: 'Orgel', colorValue: 0xFFF59E0B),
      NamedColorOption(id: 'keys_synth', name: 'Synth', colorValue: 0xFFC084FC),
      NamedColorOption(id: 'keys_brass', name: 'Brass', colorValue: 0xFFF87171),
      NamedColorOption(id: 'keys_strings', name: 'Strings', colorValue: 0xFF4ADE80),
      NamedColorOption(id: 'keys_accordion', name: 'Akkordeon', colorValue: 0xFFF472B6),
    ];

List<NamedColorOption> defaultGenreOptions() => [
      NamedColorOption(id: 'genre_tanz', name: 'Tanz', colorValue: 0xFF38BDF8),
      NamedColorOption(id: 'genre_fox', name: 'Fox', colorValue: 0xFFF59E0B),
      NamedColorOption(id: 'genre_walzer', name: 'Walzer', colorValue: 0xFFEC4899),
      NamedColorOption(id: 'genre_chacha', name: 'Chacha', colorValue: 0xFF2DD4BF),
      NamedColorOption(id: 'genre_rumba', name: 'Rumba', colorValue: 0xFFA78BFA),
      NamedColorOption(id: 'genre_jive', name: 'Jive', colorValue: 0xFFFF7A1A),
      NamedColorOption(id: 'genre_party', name: 'Party Hits', colorValue: 0xFF22C55E),
      NamedColorOption(id: 'genre_schlager', name: 'Schlager Aktuell', colorValue: 0xFFF472B6),
      NamedColorOption(id: 'genre_rock', name: 'Rock Klassiker', colorValue: 0xFFF87171),
      NamedColorOption(id: 'genre_dinner', name: 'Dinner', colorValue: 0xFF94A3B8),
      NamedColorOption(id: 'genre_alpenland', name: 'Alpenland', colorValue: 0xFF4ADE80),
      NamedColorOption(id: 'genre_balladen', name: 'Balladen', colorValue: 0xFF818CF8),
    ];

enum SetlistEntryType {
  song,
  setBreak,
  pause,
}

enum MidiInTriggerType {
  controlChange,
  noteOn,
  programChange,
}

class MidiIncomingMessage {
  const MidiIncomingMessage({
    required this.type,
    required this.channel,
    required this.number,
    required this.value,
    this.portName = '',
  });

  final MidiInTriggerType type;
  final int channel; // 1..16
  final int number; // 0..127
  final int value; // 0..127
  final String portName;

  String toDisplayString() {
    final portSuffix = portName.isNotEmpty ? ' ($portName)' : '';
    switch (type) {
      case MidiInTriggerType.controlChange:
        return 'CC #$number = $value • Ch $channel$portSuffix';
      case MidiInTriggerType.noteOn:
        return 'Note #$number (vel $value) • Ch $channel$portSuffix';
      case MidiInTriggerType.programChange:
        return 'PC #$number • Ch $channel$portSuffix';
    }
  }
}

class MidiSidebarTriggerConfig {
  MidiSidebarTriggerConfig({
    this.enabled = false,
    this.portName = '*ALL*',
    this.triggerType = MidiInTriggerType.controlChange,
    this.channel = 0, // 0 = alle Kanäle, 1..16 = spezifisch
    this.number = 64,
    this.minValue = 64,
  });

  bool enabled;
  String portName;
  MidiInTriggerType triggerType;
  int channel;
  int number;
  int minValue;

  bool matches(MidiIncomingMessage msg) {
    if (!enabled) return false;
    if (portName.isNotEmpty &&
        portName != '*ALL*' &&
        msg.portName.toLowerCase() != portName.toLowerCase()) {
      return false;
    }
    if (msg.type != triggerType) return false;
    if (channel >= 1 && channel <= 16 && msg.channel != channel) return false;
    if (msg.number != number) return false;
    if (triggerType == MidiInTriggerType.controlChange ||
        triggerType == MidiInTriggerType.noteOn) {
      return msg.value >= minValue;
    }
    return true;
  }

  MidiSidebarTriggerConfig copy() => MidiSidebarTriggerConfig(
        enabled: enabled,
        portName: portName,
        triggerType: triggerType,
        channel: channel,
        number: number,
        minValue: minValue,
      );

  Map<String, dynamic> toJson() => {
        'enabled': enabled,
        'portName': portName,
        'triggerType': triggerType.name,
        'channel': channel,
        'number': number,
        'minValue': minValue,
      };

  factory MidiSidebarTriggerConfig.fromJson(Map<String, dynamic> json) =>
      MidiSidebarTriggerConfig(
        enabled: json['enabled'] as bool? ?? false,
        portName: json['portName'] as String? ?? '*ALL*',
        triggerType: _enumByName(
          MidiInTriggerType.values,
          json['triggerType'],
          MidiInTriggerType.controlChange,
        ),
        channel: (json['channel'] as num?)?.toInt() ?? 0,
        number: (json['number'] as num?)?.toInt() ?? 64,
        minValue: (json['minValue'] as num?)?.toInt() ?? 64,
      );
}

T _enumByName<T extends Enum>(List<T> values, Object? raw, T fallback) {
  if (raw is String) {
    for (final v in values) {
      if (v.name == raw) return v;
    }
  }
  return fallback;
}

class BandUser {
  BandUser({
    required this.id,
    required this.displayName,
    this.role = 'admin',
    this.preferredViewMode = ViewMode.document,
    this.contrastPreset = ContrastPreset.whiteOnBlack,
    this.defaultFontSizePt = 28.0,
  });

  final String id;
  String displayName;
  String role;
  ViewMode preferredViewMode;
  ContrastPreset contrastPreset;
  double defaultFontSizePt;

  Map<String, dynamic> toJson() => {
        'id': id,
        'displayName': displayName,
        'role': role,
        'preferredViewMode': preferredViewMode.name,
        'contrastPreset': contrastPreset.name,
        'defaultFontSizePt': defaultFontSizePt,
      };

  factory BandUser.fromJson(Map<String, dynamic> json) => BandUser(
        id: json['id'] as String? ?? '',
        displayName: json['displayName'] as String? ?? '',
        role: json['role'] as String? ?? 'admin',
        preferredViewMode: _enumByName(
          ViewMode.values,
          json['preferredViewMode'],
          ViewMode.document,
        ),
        contrastPreset: _enumByName(
          ContrastPreset.values,
          json['contrastPreset'],
          ContrastPreset.whiteOnBlack,
        ),
        defaultFontSizePt: (json['defaultFontSizePt'] as num?)?.toDouble() ?? 28.0,
      );
}

class MidiDevice {
  MidiDevice({
    required this.id,
    required this.name,
    this.protocol = DeviceProtocol.midi,
    this.channel = 1,
    this.numbering = '1-128',
    this.portHint = '',
    this.host = '',
    this.port = 9000,
    List<String>? users,
    this.active = true,
  }) : users = users ?? <String>[];

  final String id;
  String name;
  DeviceProtocol protocol;
  int channel;
  String numbering;
  String portHint;
  String host;
  int port;
  List<String> users;
  bool active;

  bool get isOsc => protocol == DeviceProtocol.osc;

  String get subtitleSummary {
    if (isOsc) {
      final endpoint = host.isNotEmpty ? '$host:$port' : 'UDP :$port';
      return 'OSC • $endpoint';
    }
    return 'MIDI • Kanal $channel • $numbering'
        '${portHint.isNotEmpty ? ' • $portHint' : ''}';
  }

  Map<String, dynamic> toJson() => {
        'id': id,
        'name': name,
        'protocol': protocol.name,
        'channel': channel,
        'numbering': numbering,
        'portHint': portHint,
        if (host.isNotEmpty) 'host': host,
        'port': port,
        'users': users,
        'active': active,
      };

  factory MidiDevice.fromJson(Map<String, dynamic> json) => MidiDevice(
        id: json['id'] as String? ?? '',
        name: json['name'] as String? ?? '',
        protocol: _enumByName(
          DeviceProtocol.values,
          json['protocol'],
          DeviceProtocol.midi,
        ),
        channel: (json['channel'] as num?)?.toInt() ?? 1,
        numbering: json['numbering'] as String? ?? '1-128',
        portHint: json['portHint'] as String? ?? '',
        host: json['host'] as String? ?? '',
        port: (json['port'] as num?)?.toInt() ?? 9000,
        users: (json['users'] as List<dynamic>?)?.map((e) => e.toString()).toList() ?? <String>[],
        active: json['active'] as bool? ?? true,
      );
}

class MidiCommandStep {
  const MidiCommandStep({
    required this.type,
    this.deviceId = '',
    this.deviceName = '',
    this.channel = 1,
    this.bankMsb,
    this.bankLsb,
    this.number = 0,
    this.value = 0,
    this.delayMs = 0,
  });

  final MidiStepType type;
  final String deviceId;
  final String deviceName;
  final int channel;
  final int? bankMsb;
  final int? bankLsb;
  final int number;
  final int value;
  final int delayMs;

  String toReadableString() {
    final target = deviceName.isNotEmpty ? deviceName : deviceId;
    final prefix = target.isNotEmpty ? '$target • Ch$channel • ' : 'Ch$channel • ';
    switch (type) {
      case MidiStepType.bankMsb:
        return '${prefix}MSB:$value';
      case MidiStepType.bankLsb:
        return '${prefix}LSB:$value';
      case MidiStepType.programChange:
        final parts = <String>[
          if (bankMsb != null) 'MSB:$bankMsb',
          if (bankLsb != null) 'LSB:$bankLsb',
          'PC:$number',
        ];
        return '$prefix${parts.join(' / ')}';
      case MidiStepType.controlChange:
        return '${prefix}CC#$number=$value';
      case MidiStepType.delayMs:
        return 'Pause ${delayMs}ms';
    }
  }

  Map<String, dynamic> toJson() => {
        'type': type.name,
        'deviceId': deviceId,
        'deviceName': deviceName,
        'channel': channel,
        if (bankMsb != null) 'bankMsb': bankMsb,
        if (bankLsb != null) 'bankLsb': bankLsb,
        'number': number,
        'value': value,
        'delayMs': delayMs,
      };

  factory MidiCommandStep.fromJson(Map<String, dynamic> json) => MidiCommandStep(
        type: _enumByName(MidiStepType.values, json['type'], MidiStepType.programChange),
        deviceId: json['deviceId'] as String? ?? '',
        deviceName: json['deviceName'] as String? ?? '',
        channel: (json['channel'] as num?)?.toInt() ?? 1,
        bankMsb: (json['bankMsb'] as num?)?.toInt(),
        bankLsb: (json['bankLsb'] as num?)?.toInt(),
        number: (json['number'] as num?)?.toInt() ?? 0,
        value: (json['value'] as num?)?.toInt() ?? 0,
        delayMs: (json['delayMs'] as num?)?.toInt() ?? 0,
      );
}

class MidiPreset {
  MidiPreset({
    required this.id,
    required this.name,
    List<String>? users,
    List<MidiCommandStep>? steps,
    this.deviceId = '',
    this.deviceName = '',
    this.oscAddress = '',
    this.oscArg = '',
    this.notes = '',
    this.active = true,
  })  : users = users ?? <String>[],
        steps = steps ?? <MidiCommandStep>[];

  final String id;
  String name;
  List<String> users;
  List<MidiCommandStep> steps;
  String deviceId;
  String deviceName;
  String oscAddress;
  String oscArg;
  String notes;
  bool active;

  bool appliesToUser(String userIdOrName) {
    if (users.isEmpty) return false;
    final lower = userIdOrName.toLowerCase();
    return users.any((u) => u.toLowerCase() == lower);
  }

  bool get isOscPreset => oscAddress.isNotEmpty;

  /// Returns all unique human-readable device names referenced by this preset.
  List<String> get referencedDeviceNames {
    final names = <String>[];
    if (deviceName.trim().isNotEmpty) {
      names.add(deviceName.trim());
    } else if (deviceId.trim().isNotEmpty) {
      names.add(deviceId.trim());
    }
    for (final s in steps) {
      if (s.type == MidiStepType.delayMs) continue;
      final n = s.deviceName.trim().isNotEmpty ? s.deviceName.trim() : s.deviceId.trim();
      if (n.isNotEmpty && !names.contains(n)) {
        names.add(n);
      }
    }
    if (names.isEmpty && isOscPreset) {
      names.add('StagePlayer Pro');
    }
    return names;
  }

  String toSummaryString() {
    if (isOscPreset) {
      final target = deviceName.isNotEmpty
          ? deviceName
          : (deviceId.isNotEmpty ? deviceId : 'StagePlayer Pro');
      return '$target • OSC $oscAddress ${oscArg.isNotEmpty ? '"$oscArg"' : ''}'.trim();
    }
    if (steps.isEmpty) return name;
    return steps.map((s) => s.toReadableString()).join(' → ');
  }

  Map<String, dynamic> toJson() => {
        'id': id,
        'name': name,
        'users': users,
        'steps': steps.map((s) => s.toJson()).toList(),
        if (deviceId.isNotEmpty) 'deviceId': deviceId,
        if (deviceName.isNotEmpty) 'deviceName': deviceName,
        'oscAddress': oscAddress,
        'oscArg': oscArg,
        'notes': notes,
        'active': active,
      };

  factory MidiPreset.fromJson(Map<String, dynamic> json) => MidiPreset(
        id: json['id'] as String? ?? '',
        name: json['name'] as String? ?? '',
        users: (json['users'] as List<dynamic>?)?.map((e) => e.toString()).toList() ?? <String>[],
        steps: (json['steps'] as List<dynamic>?)
                ?.whereType<Map<String, dynamic>>()
                .map(MidiCommandStep.fromJson)
                .toList() ??
            <MidiCommandStep>[],
        deviceId: json['deviceId'] as String? ?? '',
        deviceName: json['deviceName'] as String? ?? '',
        oscAddress: json['oscAddress'] as String? ?? '',
        oscArg: json['oscArg'] as String? ?? '',
        notes: json['notes'] as String? ?? '',
        active: json['active'] as bool? ?? true,
      );
}

class DocumentAsset {
  DocumentAsset({
    required this.id,
    this.sha256 = '',
    required this.name,
    required this.format,
    this.originalFilename = '',
    this.localRelPath = '',
    this.byteSize = 0,
    List<String>? users,
    this.active = true,
  }) : users = users ?? <String>[];

  final String id;
  String sha256;
  String name;
  String format; // pdf, jpg, jpeg, png, txt
  String originalFilename;
  String localRelPath;
  int byteSize;
  List<String> users;
  bool active;

  bool get hasLocalFile => localRelPath.isNotEmpty;

  bool appliesToUser(String userIdOrName) {
    if (users.isEmpty) return false;
    final lower = userIdOrName.toLowerCase();
    return users.any((u) => u.toLowerCase() == lower);
  }

  Map<String, dynamic> toJson() => {
        'id': id,
        'sha256': sha256,
        'name': name,
        'format': format,
        'originalFilename': originalFilename,
        'localRelPath': localRelPath,
        'byteSize': byteSize,
        'users': users,
        'active': active,
      };

  factory DocumentAsset.fromJson(Map<String, dynamic> json) => DocumentAsset(
        id: json['id'] as String? ?? '',
        sha256: json['sha256'] as String? ?? '',
        name: json['name'] as String? ?? '',
        format: (json['format'] as String? ?? '').toLowerCase(),
        originalFilename: json['originalFilename'] as String? ?? '',
        localRelPath: json['localRelPath'] as String? ?? '',
        byteSize: (json['byteSize'] as num?)?.toInt() ?? 0,
        users: (json['users'] as List<dynamic>?)?.map((e) => e.toString()).toList() ?? <String>[],
        active: json['active'] as bool? ?? true,
      );
}

class Song {
  Song({
    required this.id,
    required this.title,
    this.artist = '',
    this.color = '',
    this.musicalKey = '',
    this.timeSignature = '',
    this.tempo = '',
    this.durationSec = 0,
    List<String>? tags,
    Map<String, String>? customFields,
    this.stagePlayerSongName = '',
    this.stagePlayerSongId,
    this.sharedLyrics = '',
    this.sharedNotes = '',
    List<String>? documentIds,
    List<String>? midiPresetIds,
    this.active = true,
    DateTime? updatedAt,
    this.updatedBy = '',
    this.deletedAt,
  })  : tags = tags ?? <String>[],
        customFields = customFields ?? <String, String>{},
        documentIds = documentIds ?? <String>[],
        midiPresetIds = midiPresetIds ?? <String>[],
        updatedAt = updatedAt ?? DateTime.now().toUtc();

  final String id;
  String title;
  String artist;
  String color;
  String musicalKey;
  String timeSignature;
  String tempo;
  int durationSec;
  List<String> tags;
  Map<String, String> customFields;
  String stagePlayerSongName;
  int? stagePlayerSongId;
  String sharedLyrics;
  String sharedNotes;
  List<String> documentIds;
  List<String> midiPresetIds;
  bool active;
  DateTime updatedAt;
  String updatedBy;
  DateTime? deletedAt;

  bool get isDeleted => deletedAt != null;

  String get primarySinger => customFields['Sänger']?.trim() ?? '';

  String get secondarySinger => customFields['Sänger 2']?.trim() ?? '';

  String get primaryGenre => tags.isNotEmpty ? tags.first.trim() : '';

  String get genreSummary =>
      tags.map((t) => t.trim()).where((t) => t.isNotEmpty).join(', ');

  String get formattedDuration {
    if (durationSec <= 0) return '';
    final m = durationSec ~/ 60;
    final s = durationSec % 60;
    return '$m:${s.toString().padLeft(2, '0')}';
  }

  Map<String, dynamic> toJson() => {
        'id': id,
        'title': title,
        'artist': artist,
        'color': color,
        'musicalKey': musicalKey,
        'timeSignature': timeSignature,
        'tempo': tempo,
        'durationSec': durationSec,
        'tags': tags,
        'customFields': customFields,
        'stagePlayerSongName': stagePlayerSongName,
        'stagePlayerSongId': stagePlayerSongId,
        'sharedLyrics': sharedLyrics,
        'sharedNotes': sharedNotes,
        'documentIds': documentIds,
        'midiPresetIds': midiPresetIds,
        'active': active,
        'updatedAt': updatedAt.toUtc().toIso8601String(),
        'updatedBy': updatedBy,
        'deletedAt': deletedAt?.toUtc().toIso8601String(),
      };

  factory Song.fromJson(Map<String, dynamic> json) => Song(
        id: json['id'] as String? ?? '',
        title: json['title'] as String? ?? '',
        artist: json['artist'] as String? ?? '',
        color: json['color'] as String? ?? '',
        musicalKey: json['musicalKey'] as String? ?? '',
        timeSignature: json['timeSignature'] as String? ?? '',
        tempo: json['tempo'] as String? ?? '',
        durationSec: (json['durationSec'] as num?)?.toInt() ?? 0,
        tags: (json['tags'] as List<dynamic>?)?.map((e) => e.toString()).toList() ?? <String>[],
        customFields: (json['customFields'] as Map<String, dynamic>?)
                ?.map((k, v) => MapEntry(k, v?.toString() ?? '')) ??
            <String, String>{},
        stagePlayerSongName: json['stagePlayerSongName'] as String? ?? '',
        stagePlayerSongId: (json['stagePlayerSongId'] as num?)?.toInt(),
        sharedLyrics: json['sharedLyrics'] as String? ?? '',
        sharedNotes: json['sharedNotes'] as String? ?? '',
        documentIds:
            (json['documentIds'] as List<dynamic>?)?.map((e) => e.toString()).toList() ?? <String>[],
        midiPresetIds: (json['midiPresetIds'] as List<dynamic>?)
                ?.map((e) => e.toString())
                .toList() ??
            <String>[],
        active: json['active'] as bool? ?? true,
        updatedAt: DateTime.tryParse(json['updatedAt'] as String? ?? '')?.toUtc() ??
            DateTime.now().toUtc(),
        updatedBy: json['updatedBy'] as String? ?? '',
        deletedAt: json['deletedAt'] is String
            ? DateTime.tryParse(json['deletedAt'] as String)?.toUtc()
            : null,
      );
}

class SetlistEntry {
  SetlistEntry({
    required this.id,
    required this.entryType,
    this.songId,
    this.label = '',
  });

  final String id;
  SetlistEntryType entryType;
  String? songId;
  String label;

  Map<String, dynamic> toJson() => {
        'id': id,
        'entryType': entryType.name,
        'songId': songId,
        'label': label,
      };

  factory SetlistEntry.fromJson(Map<String, dynamic> json) => SetlistEntry(
        id: json['id'] as String? ?? '',
        entryType: _enumByName(SetlistEntryType.values, json['entryType'], SetlistEntryType.song),
        songId: json['songId'] as String?,
        label: json['label'] as String? ?? '',
      );
}

class Setlist {
  Setlist({
    required this.id,
    required this.name,
    List<String>? users,
    List<SetlistEntry>? entries,
    this.notes = '',
    this.isFavorite = false,
    DateTime? updatedAt,
    this.updatedBy = '',
    this.deletedAt,
  })  : users = users ?? <String>[],
        entries = entries ?? <SetlistEntry>[],
        updatedAt = updatedAt ?? DateTime.now().toUtc();

  final String id;
  String name;
  List<String> users;
  List<SetlistEntry> entries;
  String notes;
  bool isFavorite;
  DateTime updatedAt;
  String updatedBy;
  DateTime? deletedAt;

  bool get isDeleted => deletedAt != null;

  int get songCount => entries.where((e) => e.entryType == SetlistEntryType.song).length;

  Map<String, dynamic> toJson() => {
        'id': id,
        'name': name,
        'users': users,
        'entries': entries.map((e) => e.toJson()).toList(),
        'notes': notes,
        'isFavorite': isFavorite,
        'updatedAt': updatedAt.toUtc().toIso8601String(),
        'updatedBy': updatedBy,
        'deletedAt': deletedAt?.toUtc().toIso8601String(),
      };

  factory Setlist.fromJson(Map<String, dynamic> json) => Setlist(
        id: json['id'] as String? ?? '',
        name: json['name'] as String? ?? '',
        users: (json['users'] as List<dynamic>?)?.map((e) => e.toString()).toList() ?? <String>[],
        entries: (json['entries'] as List<dynamic>?)
                ?.whereType<Map<String, dynamic>>()
                .map(SetlistEntry.fromJson)
                .toList() ??
            <SetlistEntry>[],
        notes: json['notes'] as String? ?? '',
        isFavorite: json['isFavorite'] as bool? ?? false,
        updatedAt: DateTime.tryParse(json['updatedAt'] as String? ?? '')?.toUtc() ??
            DateTime.now().toUtc(),
        updatedBy: json['updatedBy'] as String? ?? '',
        deletedAt: json['deletedAt'] is String
            ? DateTime.tryParse(json['deletedAt'] as String)?.toUtc()
            : null,
      );
}

class UserSongSettings {
  UserSongSettings({
    required this.userId,
    required this.songId,
    this.viewModeOverride,
    this.selectedDocumentId,
    this.reflowLyricsText = '',
    this.fontSizePt,
    this.contrastPreset,
    this.autoscrollMode = AutoscrollMode.stagePlayerSync,
    this.autoscrollDelaySec = 5.0,
    this.personalNotes = '',
    DateTime? updatedAt,
  }) : updatedAt = updatedAt ?? DateTime.now().toUtc();

  final String userId;
  final String songId;
  ViewMode? viewModeOverride;
  String? selectedDocumentId;
  String reflowLyricsText;
  double? fontSizePt;
  ContrastPreset? contrastPreset;
  AutoscrollMode autoscrollMode;
  double autoscrollDelaySec;
  String personalNotes;
  DateTime updatedAt;

  String get compositeKey => '$userId::$songId';

  Map<String, dynamic> toJson() => {
        'userId': userId,
        'songId': songId,
        'viewModeOverride': viewModeOverride?.name,
        'selectedDocumentId': selectedDocumentId,
        'reflowLyricsText': reflowLyricsText,
        'fontSizePt': fontSizePt,
        'contrastPreset': contrastPreset?.name,
        'autoscrollMode': autoscrollMode.name,
        'autoscrollDelaySec': autoscrollDelaySec,
        'personalNotes': personalNotes,
        'updatedAt': updatedAt.toUtc().toIso8601String(),
      };

  factory UserSongSettings.fromJson(Map<String, dynamic> json) => UserSongSettings(
        userId: json['userId'] as String? ?? '',
        songId: json['songId'] as String? ?? '',
        viewModeOverride: json['viewModeOverride'] is String
            ? _enumByName(ViewMode.values, json['viewModeOverride'], ViewMode.document)
            : null,
        selectedDocumentId: json['selectedDocumentId'] as String?,
        reflowLyricsText: json['reflowLyricsText'] as String? ?? '',
        fontSizePt: (json['fontSizePt'] as num?)?.toDouble(),
        contrastPreset: json['contrastPreset'] is String
            ? _enumByName(
                ContrastPreset.values,
                json['contrastPreset'],
                ContrastPreset.yellowOnBlack,
              )
            : null,
        autoscrollMode: _enumByName(
          AutoscrollMode.values,
          json['autoscrollMode'],
          AutoscrollMode.stagePlayerSync,
        ),
        autoscrollDelaySec: (json['autoscrollDelaySec'] as num?)?.toDouble() ?? 5.0,
        personalNotes: json['personalNotes'] as String? ?? '',
        updatedAt: DateTime.tryParse(json['updatedAt'] as String? ?? '')?.toUtc() ??
            DateTime.now().toUtc(),
      );
}

const List<String> kDefaultBottomBarFields = [
  'clock',
  'setRemaining',
  'setlistRemaining',
  'autoscroll',
];

const List<String> kAllSetlistRowFields = [
  'singer',
  'key',
  'tempo',
  'duration',
  'genre',
  'guitar',
  'keys',
];

const Map<String, String> kSetlistRowFieldLabels = {
  'singer': 'Sänger',
  'key': 'Tonart',
  'tempo': 'Tempo (BPM)',
  'duration': 'Dauer',
  'genre': 'Genre',
  'guitar': 'Gitarre',
  'keys': 'Keys',
};

const int kDefaultSongDurationSec = 195; // 3:15 min

List<String> defaultSetlistFieldsForUser(String userId) {
  final lower = userId.trim().toLowerCase();
  return [
    'singer',
    'key',
    'tempo',
    'duration',
    if (lower == 'toni') 'guitar',
    if (lower == 'wolfi') 'keys',
  ];
}

class AppSettings {
  AppSettings({
    this.activeUserId = '',
    this.activeSetlistId = '',
    this.stagePlayerHost = '127.0.0.1',
    this.stagePlayerOscPort = 9000,
    this.stagePlayerWebPort = 8080,
    this.lanBroadcastPort = 45460,
    this.deviceName = 'StageBook PC',
    this.sendOscWhenMaster = true,
    this.sendMidiOnSongSelect = true,
    this.startAsMaster = false,
    this.sidebarWidth = 260.0,
    this.autoSidebarOnStagePlayerPlay = false,
    this.defaultSongDurationSec = kDefaultSongDurationSec,
    this.targetSetDurationMin = 45,
    this.themePreset = StageThemePreset.stageDark,
    this.displayDensity = StageDisplayDensity.compact,
    this.emptySheetBackground = EmptySheetBackgroundMode.editPrompt,
    this.personalNotesFontSizePt = 14.0,
    this.personalNotesColorScheme = PersonalNotesColorScheme.globalTheme,
    this.userSwitchPinHash = '',
    this.userSwitchRecoveryHash = '',
    Map<String, List<String>>? userSetlistFields,
    Map<String, bool>? userAutoSidebarOnStagePlayerPlay,
    Map<String, MidiSidebarTriggerConfig>? userMidiSidebarToggle,
    MidiSidebarTriggerConfig? midiSidebarToggle,
    List<String>? bottomBarFields,
  })  : userSetlistFields = userSetlistFields ?? <String, List<String>>{},
        userAutoSidebarOnStagePlayerPlay =
            userAutoSidebarOnStagePlayerPlay ?? <String, bool>{},
        userMidiSidebarToggle =
            userMidiSidebarToggle ?? <String, MidiSidebarTriggerConfig>{},
        midiSidebarToggle = midiSidebarToggle ?? MidiSidebarTriggerConfig(),
        bottomBarFields =
            bottomBarFields ?? List<String>.from(kDefaultBottomBarFields);

  String activeUserId;
  String activeSetlistId;
  String stagePlayerHost;
  int stagePlayerOscPort;
  int stagePlayerWebPort;
  int lanBroadcastPort;
  String deviceName;
  bool sendOscWhenMaster;
  bool sendMidiOnSongSelect;
  bool startAsMaster;
  double sidebarWidth;
  bool autoSidebarOnStagePlayerPlay;
  int defaultSongDurationSec;
  int targetSetDurationMin;
  StageThemePreset themePreset;
  StageDisplayDensity displayDensity;
  EmptySheetBackgroundMode emptySheetBackground;
  double personalNotesFontSizePt;
  PersonalNotesColorScheme personalNotesColorScheme;
  String userSwitchPinHash;
  String userSwitchRecoveryHash;
  Map<String, List<String>> userSetlistFields;

  bool get hasUserSwitchPin => userSwitchPinHash.isNotEmpty;
  Map<String, bool> userAutoSidebarOnStagePlayerPlay;
  Map<String, MidiSidebarTriggerConfig> userMidiSidebarToggle;
  MidiSidebarTriggerConfig midiSidebarToggle;
  List<String> bottomBarFields;

  bool autoSidebarOnStagePlayerPlayForUser(String userId) {
    final exact = userAutoSidebarOnStagePlayerPlay[userId];
    if (exact != null) return exact;
    final lower = userId.toLowerCase();
    for (final entry in userAutoSidebarOnStagePlayerPlay.entries) {
      if (entry.key.toLowerCase() == lower) {
        return entry.value;
      }
    }
    if (userAutoSidebarOnStagePlayerPlay.isEmpty &&
        (activeUserId.isEmpty || activeUserId.toLowerCase() == lower)) {
      return autoSidebarOnStagePlayerPlay;
    }
    return false;
  }

  MidiSidebarTriggerConfig midiSidebarToggleForUser(String userId) {
    final exact = userMidiSidebarToggle[userId];
    if (exact != null) return exact.copy();
    final lower = userId.toLowerCase();
    for (final entry in userMidiSidebarToggle.entries) {
      if (entry.key.toLowerCase() == lower) {
        return entry.value.copy();
      }
    }
    if (userMidiSidebarToggle.isEmpty &&
        (activeUserId.isEmpty || activeUserId.toLowerCase() == lower)) {
      return midiSidebarToggle.copy();
    }
    return MidiSidebarTriggerConfig();
  }

  List<String> setlistFieldsForUser(String userId) {
    final exact = userSetlistFields[userId];
    if (exact != null) return List<String>.from(exact);
    final lower = userId.toLowerCase();
    for (final entry in userSetlistFields.entries) {
      if (entry.key.toLowerCase() == lower) {
        return List<String>.from(entry.value);
      }
    }
    return defaultSetlistFieldsForUser(userId);
  }

  Map<String, dynamic> toJson() => {
        'activeUserId': activeUserId,
        'activeSetlistId': activeSetlistId,
        'stagePlayerHost': stagePlayerHost,
        'stagePlayerOscPort': stagePlayerOscPort,
        'stagePlayerWebPort': stagePlayerWebPort,
        'lanBroadcastPort': lanBroadcastPort,
        'deviceName': deviceName,
        'sendOscWhenMaster': sendOscWhenMaster,
        'sendMidiOnSongSelect': sendMidiOnSongSelect,
        'startAsMaster': startAsMaster,
        'sidebarWidth': sidebarWidth,
        'autoSidebarOnStagePlayerPlay': autoSidebarOnStagePlayerPlay,
        'defaultSongDurationSec': defaultSongDurationSec,
        'targetSetDurationMin': targetSetDurationMin,
        'themePreset': themePreset.name,
        'displayDensity': displayDensity.name,
        'emptySheetBackground': emptySheetBackground.name,
        'personalNotesFontSizePt': personalNotesFontSizePt,
        'personalNotesColorScheme': personalNotesColorScheme.name,
        'userSwitchPinHash': userSwitchPinHash,
        'userSwitchRecoveryHash': userSwitchRecoveryHash,
        'userSetlistFields': userSetlistFields.map(
          (k, v) => MapEntry(k, List<String>.from(v)),
        ),
        'userAutoSidebarOnStagePlayerPlay':
            Map<String, bool>.from(userAutoSidebarOnStagePlayerPlay),
        'userMidiSidebarToggle': userMidiSidebarToggle.map(
          (k, v) => MapEntry(k, v.toJson()),
        ),
        'midiSidebarToggle': midiSidebarToggle.toJson(),
        'bottomBarFields': bottomBarFields,
      };

  factory AppSettings.fromJson(Map<String, dynamic> json) => AppSettings(
        activeUserId: json['activeUserId'] as String? ?? '',
        activeSetlistId: json['activeSetlistId'] as String? ?? '',
        stagePlayerHost: json['stagePlayerHost'] as String? ?? '127.0.0.1',
        stagePlayerOscPort: (json['stagePlayerOscPort'] as num?)?.toInt() ?? 9000,
        stagePlayerWebPort: (json['stagePlayerWebPort'] as num?)?.toInt() ?? 8080,
        lanBroadcastPort: (json['lanBroadcastPort'] as num?)?.toInt() ?? 45460,
        deviceName: json['deviceName'] as String? ?? 'StageBook PC',
        sendOscWhenMaster: json['sendOscWhenMaster'] as bool? ?? true,
        sendMidiOnSongSelect: json['sendMidiOnSongSelect'] as bool? ?? true,
        startAsMaster: json['startAsMaster'] as bool? ?? false,
        sidebarWidth:
            ((json['sidebarWidth'] as num?)?.toDouble() ?? 260.0).clamp(155.0, 380.0),
        autoSidebarOnStagePlayerPlay:
            json['autoSidebarOnStagePlayerPlay'] as bool? ?? false,
        defaultSongDurationSec:
            ((json['defaultSongDurationSec'] as num?)?.toInt() ??
                    kDefaultSongDurationSec)
                .clamp(30, 1800),
        targetSetDurationMin:
            ((json['targetSetDurationMin'] as num?)?.toInt() ?? 45)
                .clamp(0, 180),
        themePreset: _enumByName(
          StageThemePreset.values,
          json['themePreset'],
          StageThemePreset.stageDark,
        ),
        displayDensity: _enumByName(
          StageDisplayDensity.values,
          json['displayDensity'],
          StageDisplayDensity.compact,
        ),
        emptySheetBackground: _enumByName(
          EmptySheetBackgroundMode.values,
          json['emptySheetBackground'],
          EmptySheetBackgroundMode.editPrompt,
        ),
        personalNotesFontSizePt:
            ((json['personalNotesFontSizePt'] as num?)?.toDouble() ?? 14.0)
                .clamp(10.0, 36.0),
        personalNotesColorScheme: _enumByName(
          PersonalNotesColorScheme.values,
          json['personalNotesColorScheme'],
          PersonalNotesColorScheme.globalTheme,
        ),
        userSwitchPinHash: json['userSwitchPinHash'] as String? ?? '',
        userSwitchRecoveryHash: json['userSwitchRecoveryHash'] as String? ?? '',
        userSetlistFields: (json['userSetlistFields'] as Map<String, dynamic>?)
                ?.map(
                  (k, v) => MapEntry(
                    k,
                    (v as List<dynamic>?)
                            ?.map((e) => e.toString())
                            .where((f) => kAllSetlistRowFields.contains(f))
                            .toList() ??
                        <String>[],
                  ),
                ) ??
            <String, List<String>>{},
        userAutoSidebarOnStagePlayerPlay:
            (json['userAutoSidebarOnStagePlayerPlay'] as Map<String, dynamic>?)
                    ?.map((k, v) => MapEntry(k, v as bool? ?? false)) ??
                <String, bool>{},
        userMidiSidebarToggle:
            (json['userMidiSidebarToggle'] as Map<String, dynamic>?)?.map(
                  (k, v) => MapEntry(
                    k,
                    v is Map<String, dynamic>
                        ? MidiSidebarTriggerConfig.fromJson(v)
                        : MidiSidebarTriggerConfig(),
                  ),
                ) ??
                <String, MidiSidebarTriggerConfig>{},
        midiSidebarToggle: json['midiSidebarToggle'] is Map<String, dynamic>
            ? MidiSidebarTriggerConfig.fromJson(
                json['midiSidebarToggle'] as Map<String, dynamic>,
              )
            : MidiSidebarTriggerConfig(),
        bottomBarFields: (json['bottomBarFields'] as List<dynamic>?)
            ?.map((e) => e.toString())
            .where((k) => k != 'midiPreview')
            .toList(),
      );
}

class StageBookDatabase {
  StageBookDatabase({
    this.schemaVersion = 2,
    List<BandUser>? users,
    List<NamedColorOption>? singers,
    List<NamedColorOption>? guitars,
    List<NamedColorOption>? keysOptions,
    List<NamedColorOption>? genres,
    Map<String, Song>? songs,
    List<Setlist>? setlists,
    Map<String, DocumentAsset>? documents,
    Map<String, MidiDevice>? midiDevices,
    Map<String, MidiPreset>? midiPresets,
    Map<String, UserSongSettings>? userSongSettings,
    AppSettings? settings,
  })  : users = users ?? <BandUser>[],
        singers = singers ?? defaultSingerOptions(),
        guitars = guitars ?? defaultGuitarOptions(),
        keysOptions = keysOptions ?? defaultKeysOptions(),
        genres = genres ?? <NamedColorOption>[],
        songs = songs ?? <String, Song>{},
        setlists = setlists ?? <Setlist>[],
        documents = documents ?? <String, DocumentAsset>{},
        midiDevices = midiDevices ?? <String, MidiDevice>{},
        midiPresets = midiPresets ?? <String, MidiPreset>{},
        userSongSettings = userSongSettings ?? <String, UserSongSettings>{},
        settings = settings ?? AppSettings();

  int schemaVersion;
  List<BandUser> users;
  List<NamedColorOption> singers;
  List<NamedColorOption> guitars;
  List<NamedColorOption> keysOptions;
  List<NamedColorOption> genres;
  Map<String, Song> songs;
  List<Setlist> setlists;
  Map<String, DocumentAsset> documents;
  Map<String, MidiDevice> midiDevices;
  Map<String, MidiPreset> midiPresets;
  Map<String, UserSongSettings> userSongSettings;
  AppSettings settings;

  Map<String, dynamic> toJson() => {
        'schemaVersion': schemaVersion,
        'users': users.map((u) => u.toJson()).toList(),
        'singers': singers.map((s) => s.toJson()).toList(),
        'guitars': guitars.map((g) => g.toJson()).toList(),
        'keysOptions': keysOptions.map((k) => k.toJson()).toList(),
        'genres': genres.map((g) => g.toJson()).toList(),
        'songs': songs.map((k, v) => MapEntry(k, v.toJson())),
        'setlists': setlists.map((s) => s.toJson()).toList(),
        'documents': documents.map((k, v) => MapEntry(k, v.toJson())),
        'midiDevices': midiDevices.map((k, v) => MapEntry(k, v.toJson())),
        'midiPresets': midiPresets.map((k, v) => MapEntry(k, v.toJson())),
        'userSongSettings': userSongSettings.map((k, v) => MapEntry(k, v.toJson())),
        'settings': settings.toJson(),
      };

  String toPrettyJson() => const JsonEncoder.withIndent('  ').convert(toJson());

  factory StageBookDatabase.fromJson(Map<String, dynamic> json) {
    final songsRaw = json['songs'] as Map<String, dynamic>? ?? const {};
    final docsRaw = json['documents'] as Map<String, dynamic>? ?? const {};
    final devRaw = json['midiDevices'] as Map<String, dynamic>? ?? const {};
    final preRaw = json['midiPresets'] as Map<String, dynamic>? ?? const {};
    final ussRaw = json['userSongSettings'] as Map<String, dynamic>? ?? const {};

    final singersRaw = json['singers'] as List<dynamic>?;
    final guitarsRaw = json['guitars'] as List<dynamic>?;
    final keysRaw = json['keysOptions'] as List<dynamic>?;
    final genresRaw = json['genres'] as List<dynamic>?;

    return StageBookDatabase(
      schemaVersion: (json['schemaVersion'] as num?)?.toInt() ?? 2,
      users: (json['users'] as List<dynamic>?)
              ?.whereType<Map<String, dynamic>>()
              .map(BandUser.fromJson)
              .toList() ??
          <BandUser>[],
      singers: singersRaw != null && singersRaw.isNotEmpty
          ? singersRaw
              .whereType<Map<String, dynamic>>()
              .map(NamedColorOption.fromJson)
              .toList()
          : defaultSingerOptions(),
      guitars: guitarsRaw != null && guitarsRaw.isNotEmpty
          ? guitarsRaw
              .whereType<Map<String, dynamic>>()
              .map(NamedColorOption.fromJson)
              .toList()
          : defaultGuitarOptions(),
      keysOptions: keysRaw != null && keysRaw.isNotEmpty
          ? keysRaw
              .whereType<Map<String, dynamic>>()
              .map(NamedColorOption.fromJson)
              .toList()
          : defaultKeysOptions(),
      genres: genresRaw != null && genresRaw.isNotEmpty
          ? genresRaw
              .whereType<Map<String, dynamic>>()
              .map(NamedColorOption.fromJson)
              .toList()
          : <NamedColorOption>[],
      songs: songsRaw.map(
        (k, v) => MapEntry(k, Song.fromJson(v as Map<String, dynamic>)),
      ),
      setlists: (json['setlists'] as List<dynamic>?)
              ?.whereType<Map<String, dynamic>>()
              .map(Setlist.fromJson)
              .toList() ??
          <Setlist>[],
      documents: docsRaw.map(
        (k, v) => MapEntry(k, DocumentAsset.fromJson(v as Map<String, dynamic>)),
      ),
      midiDevices: devRaw.map(
        (k, v) => MapEntry(k, MidiDevice.fromJson(v as Map<String, dynamic>)),
      ),
      midiPresets: preRaw.map(
        (k, v) => MapEntry(k, MidiPreset.fromJson(v as Map<String, dynamic>)),
      ),
      userSongSettings: ussRaw.map(
        (k, v) => MapEntry(k, UserSongSettings.fromJson(v as Map<String, dynamic>)),
      ),
      settings: json['settings'] is Map<String, dynamic>
          ? AppSettings.fromJson(json['settings'] as Map<String, dynamic>)
          : AppSettings(),
    );
  }
}
