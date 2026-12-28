import 'dart:convert';

const String kSyncInvitePrefix = 'STAGEBOOK-SYNC:v1:';

class SyncInvitePayload {
  const SyncInvitePayload({
    required this.supabaseUrl,
    required this.supabaseAnonKey,
    required this.workspaceId,
  });

  final String supabaseUrl;
  final String supabaseAnonKey;
  final String workspaceId;
}

/// Encodes only public Cloud-Sync project settings (URL, public anon key,
/// workspace ID) into a shareable invite string. Strictly excludes email,
/// password, or session tokens.
String encodeSyncInviteCode({
  required String supabaseUrl,
  required String supabaseAnonKey,
  required String workspaceId,
}) {
  final payload = <String, dynamic>{
    'v': 1,
    'u': supabaseUrl.trim(),
    'k': supabaseAnonKey.trim(),
    'w': workspaceId.trim().isEmpty ? 'sound-celebration' : workspaceId.trim(),
  };
  final encoded = base64Url.encode(utf8.encode(jsonEncode(payload)));
  return '$kSyncInvitePrefix$encoded';
}

/// Extracts and validates a [SyncInvitePayload] from a raw invite string,
/// even if surrounded by chat/AirDrop text or whitespace. Also supports a
/// plain JSON fallback with `supabaseUrl`/`u`, `supabaseAnonKey`/`k`, and
/// `workspaceId`/`w`.
SyncInvitePayload? decodeSyncInviteCode(String raw) {
  final trimmed = raw.trim();
  if (trimmed.isEmpty) return null;

  final match = RegExp(r'STAGEBOOK-SYNC:v1:([A-Za-z0-9\-_=]+)')
      .firstMatch(trimmed);
  if (match != null) {
    final token = match.group(1)!;
    try {
      final normalized = base64Url.normalize(token);
      final jsonStr = utf8.decode(base64Url.decode(normalized));
      final map = jsonDecode(jsonStr);
      if (map is Map<String, dynamic>) {
        return _validateInviteMap(map);
      }
    } catch (_) {
      return null;
    }
  }

  try {
    final map = jsonDecode(trimmed);
    if (map is Map<String, dynamic>) {
      return _validateInviteMap(map);
    }
  } catch (_) {}

  return null;
}

SyncInvitePayload? _validateInviteMap(Map<String, dynamic> map) {
  final url = (map['u'] ?? map['supabaseUrl'])?.toString().trim() ?? '';
  final key = (map['k'] ?? map['supabaseAnonKey'])?.toString().trim() ?? '';
  final ws = (map['w'] ?? map['workspaceId'])?.toString().trim() ?? '';

  final lowerUrl = url.toLowerCase();
  if (!lowerUrl.startsWith('http://') && !lowerUrl.startsWith('https://')) {
    return null;
  }
  if (key.isEmpty || ws.isEmpty) return null;

  return SyncInvitePayload(
    supabaseUrl: url,
    supabaseAnonKey: key,
    workspaceId: ws,
  );
}
