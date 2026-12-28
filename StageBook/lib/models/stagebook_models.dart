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

enum AnnotationTool {
  pen,
  highlighter,
  text,
  eraser,
}

class VectorAnnotationItem {
  VectorAnnotationItem({
    required this.id,
    required this.type, // 'stroke' | 'text'
    required this.tool, // 'pen' | 'highlighter' | 'text'
    required this.colorValue,
    this.opacity = 1.0,
    this.width = 0.004,
    List<List<double>>? points,
    this.x = 0.0,
    this.y = 0.0,
    this.text = '',
    this.fontScale = 0.022,
  }) : points = points ?? <List<double>>[];

  final String id;
  final String type;
  final String tool;
  int colorValue;
  double opacity;
  double width;
  List<List<double>> points;
  double x;
  double y;
  String text;
  double fontScale;

  VectorAnnotationItem copy() => VectorAnnotationItem(
        id: id,
        type: type,
        tool: tool,
        colorValue: colorValue,
        opacity: opacity,
        width: width,
        points: points.map((p) => List<double>.from(p)).toList(),
        x: x,
        y: y,
        text: text,
        fontScale: fontScale,
      );

  Map<String, dynamic> toJson() => {
        'id': id,
        'type': type,
        'tool': tool,
        'colorValue': colorValue,
        'opacity': opacity,
        'width': width,
        if (points.isNotEmpty) 'points': points,
        if (type == 'text') 'x': x,
        if (type == 'text') 'y': y,
        if (type == 'text') 'text': text,
        if (type == 'text') 'fontScale': fontScale,
      };

  factory VectorAnnotationItem.fromJson(Map<String, dynamic> json) {
    final rawPts = json['points'] as List<dynamic>?;
    final pts = <List<double>>[];
    if (rawPts != null) {
      for (final p in rawPts) {
        if (p is List && p.length >= 2) {
          pts.add([
            (p[0] as num?)?.toDouble() ?? 0.0,
            (p[1] as num?)?.toDouble() ?? 0.0,
          ]);
        }
      }
    }
    return VectorAnnotationItem(
      id: json['id']?.toString() ?? '',
      type: json['type']?.toString() ?? 'stroke',
      tool: json['tool']?.toString() ?? 'pen',
      colorValue: (json['colorValue'] as num?)?.toInt() ?? 0xFFFF4D4D,
      opacity: (json['opacity'] as num?)?.toDouble() ?? 1.0,
      width: (json['width'] as num?)?.toDouble() ?? 0.004,
      points: pts,
      x: (json['x'] as num?)?.toDouble() ?? 0.0,
      y: (json['y'] as num?)?.toDouble() ?? 0.0,
      text: json['text']?.toString() ?? '',
      fontScale: (json['fontScale'] as num?)?.toDouble() ?? 0.022,
    );
  }
}

class DocumentAnnotations {
  DocumentAnnotations({
    this.schemaVersion = 1,
    Map<String, List<VectorAnnotationItem>>? pages,
  }) : pages = pages ?? <String, List<VectorAnnotationItem>>{};

  int schemaVersion;
  Map<String, List<VectorAnnotationItem>> pages;

  List<VectorAnnotationItem> itemsForPage(int pageNumber) {
    return pages[pageNumber.toString()] ?? const <VectorAnnotationItem>[];
  }

  int get totalCount {
    var sum = 0;
    for (final list in pages.values) {
      sum += list.length;
    }
    return sum;
  }

  bool get isEmpty => totalCount == 0;

  DocumentAnnotations copy() => DocumentAnnotations(
        schemaVersion: schemaVersion,
        pages: {
          for (final entry in pages.entries)
            entry.key: entry.value.map((e) => e.copy()).toList(),
        },
      );

  Map<String, dynamic> toJson() => {
        'schemaVersion': schemaVersion,
        'pages': {
          for (final entry in pages.entries)
            if (entry.value.isNotEmpty)
              entry.key: entry.value.map((e) => e.toJson()).toList(),
        },
      };

  factory DocumentAnnotations.fromJson(Map<String, dynamic> json) {
    final pagesRaw = json['pages'] as Map<String, dynamic>? ?? const {};
    final parsed = <String, List<VectorAnnotationItem>>{};
    for (final entry in pagesRaw.entries) {
      if (entry.value is List) {
        parsed[entry.key] = (entry.value as List<dynamic>)
            .whereType<Map<String, dynamic>>()
            .map(VectorAnnotationItem.fromJson)
            .toList();
      }
    }
    return DocumentAnnotations(
      schemaVersion: (json['schemaVersion'] as num?)?.toInt() ?? 1,
      pages: parsed,
    );
  }
}

class ScrollAnchor {
  ScrollAnchor({
    required this.id,
    required this.timeSec,
    this.scrollRatio,
    this.pageNumber,
    this.label = '',
  });

  final String id;
  double timeSec;
  double? scrollRatio; // 0.0..1.0 for reflow text
  int? pageNumber; // >= 1 for PDF
  String label;

  ScrollAnchor copy() => ScrollAnchor(
        id: id,
        timeSec: timeSec,
        scrollRatio: scrollRatio,
        pageNumber: pageNumber,
        label: label,
      );

  Map<String, dynamic> toJson() => {
        'id': id,
        'timeSec': timeSec,
        if (scrollRatio != null) 'scrollRatio': scrollRatio,
        if (pageNumber != null) 'pageNumber': pageNumber,
        'label': label,
      };

  factory ScrollAnchor.fromJson(Map<String, dynamic> json) => ScrollAnchor(
        id: json['id']?.toString() ?? '',
        timeSec: (json['timeSec'] as num?)?.toDouble() ?? 0.0,
        scrollRatio: (json['scrollRatio'] as num?)?.toDouble(),
        pageNumber: (json['pageNumber'] as num?)?.toInt(),
        label: json['label']?.toString() ?? '',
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
    Map<String, DocumentAnnotations>? documentAnnotations,
    List<ScrollAnchor>? scrollAnchors,
    DateTime? updatedAt,
  })  : documentAnnotations =
            documentAnnotations ?? <String, DocumentAnnotations>{},
        scrollAnchors = scrollAnchors ?? <ScrollAnchor>[],
        updatedAt = updatedAt ?? DateTime.now().toUtc();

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
  Map<String, DocumentAnnotations> documentAnnotations;
  List<ScrollAnchor> scrollAnchors;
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
        if (documentAnnotations.isNotEmpty)
          'documentAnnotations': {
            for (final entry in documentAnnotations.entries)
              if (!entry.value.isEmpty) entry.key: entry.value.toJson(),
          },
        if (scrollAnchors.isNotEmpty)
          'scrollAnchors': scrollAnchors.map((a) => a.toJson()).toList(),
        'updatedAt': updatedAt.toUtc().toIso8601String(),
      };

  factory UserSongSettings.fromJson(Map<String, dynamic> json) {
    final annRaw = json['documentAnnotations'] as Map<String, dynamic>?;
    final parsedAnns = <String, DocumentAnnotations>{};
    if (annRaw != null) {
      for (final entry in annRaw.entries) {
        if (entry.value is Map<String, dynamic>) {
          parsedAnns[entry.key] = DocumentAnnotations.fromJson(
            entry.value as Map<String, dynamic>,
          );
        }
      }
    }
    return UserSongSettings(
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
      documentAnnotations: parsedAnns,
      scrollAnchors: (json['scrollAnchors'] as List<dynamic>?)
              ?.whereType<Map<String, dynamic>>()
              .map(ScrollAnchor.fromJson)
              .toList() ??
          <ScrollAnchor>[],
      updatedAt: DateTime.tryParse(json['updatedAt'] as String? ?? '')?.toUtc() ??
          DateTime.now().toUtc(),
    );
  }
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

class CloudSyncConfig {
  CloudSyncConfig({
    this.enabled = false,
    this.supabaseUrl = '',
    this.supabaseAnonKey = '',
    this.workspaceId = 'sound-celebration',
    this.userEmail = '',
    this.autoSyncOnStart = true,
    this.lastSyncedAt,
  });

  bool enabled;
  String supabaseUrl;
  String supabaseAnonKey;
  String workspaceId;
  String userEmail;
  bool autoSyncOnStart;
  DateTime? lastSyncedAt;

  bool get isConfigured =>
      supabaseUrl.trim().isNotEmpty &&
      supabaseAnonKey.trim().isNotEmpty &&
      workspaceId.trim().isNotEmpty;

  CloudSyncConfig copy() => CloudSyncConfig(
        enabled: enabled,
        supabaseUrl: supabaseUrl,
        supabaseAnonKey: supabaseAnonKey,
        workspaceId: workspaceId,
        userEmail: userEmail,
        autoSyncOnStart: autoSyncOnStart,
        lastSyncedAt: lastSyncedAt,
      );

  Map<String, dynamic> toJson() => {
        'enabled': enabled,
        'supabaseUrl': supabaseUrl,
        'supabaseAnonKey': supabaseAnonKey,
        'workspaceId': workspaceId,
        'userEmail': userEmail,
        'autoSyncOnStart': autoSyncOnStart,
        'lastSyncedAt': lastSyncedAt?.toUtc().toIso8601String(),
      };

  factory CloudSyncConfig.fromJson(Map<String, dynamic> json) =>
      CloudSyncConfig(
        enabled: json['enabled'] as bool? ?? false,
        supabaseUrl: json['supabaseUrl'] as String? ?? '',
        supabaseAnonKey: json['supabaseAnonKey'] as String? ?? '',
        workspaceId: json['workspaceId'] as String? ?? 'sound-celebration',
        userEmail: json['userEmail'] as String? ?? '',
        autoSyncOnStart: json['autoSyncOnStart'] as bool? ?? true,
        lastSyncedAt: json['lastSyncedAt'] is String
            ? DateTime.tryParse(json['lastSyncedAt'] as String)?.toUtc()
            : null,
      );
}

class ConflictCopy {
  ConflictCopy({
    required this.id,
    required this.entityType,
    required this.entityId,
    required this.originalTitle,
    required this.payload,
    DateTime? createdAt,
    this.conflictWithUser = '',
    this.resolved = false,
  }) : createdAt = createdAt ?? DateTime.now().toUtc();

  final String id;
  final String entityType; // 'song', 'setlist', 'userSongSettings'
  final String entityId;
  String originalTitle;
  Map<String, dynamic> payload;
  DateTime createdAt;
  String conflictWithUser;
  bool resolved;

  Map<String, dynamic> toJson() => {
        'id': id,
        'entityType': entityType,
        'entityId': entityId,
        'originalTitle': originalTitle,
        'payload': payload,
        'createdAt': createdAt.toUtc().toIso8601String(),
        'conflictWithUser': conflictWithUser,
        'resolved': resolved,
      };

  factory ConflictCopy.fromJson(Map<String, dynamic> json) => ConflictCopy(
        id: json['id'] as String? ?? '',
        entityType: json['entityType'] as String? ?? 'song',
        entityId: json['entityId'] as String? ?? '',
        originalTitle: json['originalTitle'] as String? ?? '',
        payload: json['payload'] is Map<String, dynamic>
            ? Map<String, dynamic>.from(json['payload'] as Map<String, dynamic>)
            : <String, dynamic>{},
        createdAt:
            DateTime.tryParse(json['createdAt'] as String? ?? '')?.toUtc() ??
                DateTime.now().toUtc(),
        conflictWithUser: json['conflictWithUser'] as String? ?? '',
        resolved: json['resolved'] as bool? ?? false,
      );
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
    CloudSyncConfig? cloudSync,
    Map<String, List<String>>? userSetlistFields,
    Map<String, bool>? userAutoSidebarOnStagePlayerPlay,
    Map<String, MidiSidebarTriggerConfig>? userMidiSidebarToggle,
    Map<String, MidiSidebarTriggerConfig>? userMidiPageNext,
    Map<String, MidiSidebarTriggerConfig>? userMidiPagePrev,
    MidiSidebarTriggerConfig? midiSidebarToggle,
    List<String>? bottomBarFields,
  })  : cloudSync = cloudSync ?? CloudSyncConfig(),
        userSetlistFields = userSetlistFields ?? <String, List<String>>{},
        userAutoSidebarOnStagePlayerPlay =
            userAutoSidebarOnStagePlayerPlay ?? <String, bool>{},
        userMidiSidebarToggle =
            userMidiSidebarToggle ?? <String, MidiSidebarTriggerConfig>{},
        userMidiPageNext =
            userMidiPageNext ?? <String, MidiSidebarTriggerConfig>{},
        userMidiPagePrev =
            userMidiPagePrev ?? <String, MidiSidebarTriggerConfig>{},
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
  CloudSyncConfig cloudSync;
  Map<String, List<String>> userSetlistFields;

  bool get hasUserSwitchPin => userSwitchPinHash.isNotEmpty;
  Map<String, bool> userAutoSidebarOnStagePlayerPlay;
  Map<String, MidiSidebarTriggerConfig> userMidiSidebarToggle;
  Map<String, MidiSidebarTriggerConfig> userMidiPageNext;
  Map<String, MidiSidebarTriggerConfig> userMidiPagePrev;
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

  MidiSidebarTriggerConfig midiPageNextForUser(String userId) {
    final exact = userMidiPageNext[userId];
    if (exact != null) return exact.copy();
    final lower = userId.toLowerCase();
    for (final entry in userMidiPageNext.entries) {
      if (entry.key.toLowerCase() == lower) {
        return entry.value.copy();
      }
    }
    return MidiSidebarTriggerConfig(number: 66);
  }

  MidiSidebarTriggerConfig midiPagePrevForUser(String userId) {
    final exact = userMidiPagePrev[userId];
    if (exact != null) return exact.copy();
    final lower = userId.toLowerCase();
    for (final entry in userMidiPagePrev.entries) {
      if (entry.key.toLowerCase() == lower) {
        return entry.value.copy();
      }
    }
    return MidiSidebarTriggerConfig(number: 67);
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
        'cloudSync': cloudSync.toJson(),
        'userSetlistFields': userSetlistFields.map(
          (k, v) => MapEntry(k, List<String>.from(v)),
        ),
        'userAutoSidebarOnStagePlayerPlay':
            Map<String, bool>.from(userAutoSidebarOnStagePlayerPlay),
        'userMidiSidebarToggle': userMidiSidebarToggle.map(
          (k, v) => MapEntry(k, v.toJson()),
        ),
        'userMidiPageNext': userMidiPageNext.map(
          (k, v) => MapEntry(k, v.toJson()),
        ),
        'userMidiPagePrev': userMidiPagePrev.map(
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
        cloudSync: json['cloudSync'] is Map<String, dynamic>
            ? CloudSyncConfig.fromJson(
                json['cloudSync'] as Map<String, dynamic>,
              )
            : CloudSyncConfig(),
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
        userMidiPageNext:
            (json['userMidiPageNext'] as Map<String, dynamic>?)?.map(
                  (k, v) => MapEntry(
                    k,
                    v is Map<String, dynamic>
                        ? MidiSidebarTriggerConfig.fromJson(v)
                        : MidiSidebarTriggerConfig(number: 66),
                  ),
                ) ??
                <String, MidiSidebarTriggerConfig>{},
        userMidiPagePrev:
            (json['userMidiPagePrev'] as Map<String, dynamic>?)?.map(
                  (k, v) => MapEntry(
                    k,
                    v is Map<String, dynamic>
                        ? MidiSidebarTriggerConfig.fromJson(v)
                        : MidiSidebarTriggerConfig(number: 67),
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
    List<ConflictCopy>? conflictCopies,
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
        conflictCopies = conflictCopies ?? <ConflictCopy>[],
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
  List<ConflictCopy> conflictCopies;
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
        'conflictCopies': conflictCopies.map((c) => c.toJson()).toList(),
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
      conflictCopies: (json['conflictCopies'] as List<dynamic>?)
              ?.whereType<Map<String, dynamic>>()
              .map(ConflictCopy.fromJson)
              .toList() ??
          <ConflictCopy>[],
      settings: json['settings'] is Map<String, dynamic>
          ? AppSettings.fromJson(json['settings'] as Map<String, dynamic>)
          : AppSettings(),
    );
  }
}
