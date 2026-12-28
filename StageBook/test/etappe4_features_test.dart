import 'dart:convert';

import 'package:flutter_test/flutter_test.dart';
import 'package:stagebook/models/stagebook_models.dart';
import 'package:stagebook/ui/widgets/vector_annotation_overlay.dart';
import 'package:stagebook/utils/scroll_anchor_logic.dart';
import 'package:stagebook/utils/sync_invite_code.dart';

void main() {
  group('SyncInviteCode', () {
    test('round-trips URL, anon key and workspace without credentials', () {
      final code = encodeSyncInviteCode(
        supabaseUrl: 'https://abc123.supabase.co',
        supabaseAnonKey: 'sb_publishable_demo_key_123',
        workspaceId: 'sound-celebration',
      );
      expect(code.startsWith(kSyncInvitePrefix), isTrue);

      final rawJson = utf8.decode(
        base64Url.decode(
          base64Url.normalize(code.substring(kSyncInvitePrefix.length)),
        ),
      );
      expect(rawJson.contains('password'), isFalse);
      expect(rawJson.contains('email'), isFalse);

      final decoded = decodeSyncInviteCode(code);
      expect(decoded, isNotNull);
      expect(decoded!.supabaseUrl, 'https://abc123.supabase.co');
      expect(decoded.supabaseAnonKey, 'sb_publishable_demo_key_123');
      expect(decoded.workspaceId, 'sound-celebration');
    });

    test('extracts invite code embedded in chat text and rejects invalid inputs', () {
      final code = encodeSyncInviteCode(
        supabaseUrl: 'https://xyz.supabase.co',
        supabaseAnonKey: 'anon_key_xyz',
        workspaceId: 'band-1',
      );
      final chatMsg = 'Hey Band, hier ist unser Code:\n$code\nViel Spaß!';
      final parsed = decodeSyncInviteCode(chatMsg);
      expect(parsed, isNotNull);
      expect(parsed!.workspaceId, 'band-1');

      expect(decodeSyncInviteCode('not a code'), isNull);
      expect(
        decodeSyncInviteCode(
          encodeSyncInviteCode(
            supabaseUrl: 'ftp://invalid.local',
            supabaseAnonKey: 'abc',
            workspaceId: 'ws',
          ),
        ),
        isNull,
      );
      expect(
        decodeSyncInviteCode(
          encodeSyncInviteCode(
            supabaseUrl: 'https://valid.supabase.co',
            supabaseAnonKey: '',
            workspaceId: 'ws',
          ),
        ),
        isNull,
      );
    });
  });

  group('DocumentAnnotations & hit-testing', () {
    test('round-trips vector annotations and scroll anchors through StageBookDatabase JSON', () {
      final ann = DocumentAnnotations(
        pages: {
          '1': [
            VectorAnnotationItem(
              id: 'a1',
              type: 'stroke',
              tool: 'pen',
              colorValue: 0xFFFF4D4D,
              width: 0.004,
              points: [
                [0.1, 0.2],
                [0.3, 0.4],
              ],
            ),
            VectorAnnotationItem(
              id: 'a2',
              type: 'text',
              tool: 'text',
              colorValue: 0xFFFDE047,
              x: 0.5,
              y: 0.25,
              text: '2x Refrain',
            ),
          ],
        },
      );
      final uss = UserSongSettings(
        userId: 'toni',
        songId: 'song_1',
        documentAnnotations: {'doc_1': ann},
        scrollAnchors: [
          ScrollAnchor(id: 'anc_1', timeSec: 45, pageNumber: 2, label: 'Solo'),
          ScrollAnchor(
            id: 'anc_2',
            timeSec: 90,
            scrollRatio: 0.65,
            label: 'Bridge',
          ),
        ],
      );

      final db = StageBookDatabase(userSongSettings: {uss.compositeKey: uss});
      final roundTrip = StageBookDatabase.fromJson(
        jsonDecode(db.toPrettyJson()) as Map<String, dynamic>,
      );

      final restoredUss = roundTrip.userSongSettings['toni::song_1']!;
      final restoredAnn = restoredUss.documentAnnotations['doc_1']!;
      expect(restoredAnn.totalCount, 2);
      expect(restoredAnn.itemsForPage(1)[0].points.length, 2);
      expect(restoredAnn.itemsForPage(1)[1].text, '2x Refrain');
      expect(restoredUss.scrollAnchors.length, 2);
      expect(restoredUss.scrollAnchors[0].pageNumber, 2);
      expect(restoredUss.scrollAnchors[1].scrollRatio, 0.65);
    });

    test('findHitAnnotationIndex matches strokes and text boxes accurately', () {
      final items = [
        VectorAnnotationItem(
          id: 's1',
          type: 'stroke',
          tool: 'pen',
          colorValue: 0xFFFF0000,
          points: [
            [0.1, 0.1],
            [0.5, 0.1],
          ],
        ),
        VectorAnnotationItem(
          id: 't1',
          type: 'text',
          tool: 'text',
          colorValue: 0xFFFFFF00,
          x: 0.7,
          y: 0.6,
          text: 'Stop!',
        ),
      ];

      expect(findHitAnnotationIndex(items, const Offset(0.3, 0.11)), 0);
      expect(findHitAnnotationIndex(items, const Offset(0.71, 0.60)), 1);
      expect(findHitAnnotationIndex(items, const Offset(0.2, 0.85)), -1);
    });
  });

  group('ScrollAnchor logic', () {
    test('uses linear fallback when no scrollRatio anchors exist', () {
      final r = computeAnchoredScrollRatio(
        currentTimeSec: 55,
        totalDurationSec: 105,
        delaySec: 5,
        anchors: const [],
      );
      expect(r, closeTo(0.5, 0.001));
    });

    test('interpolates piecewise linearly across sorted scroll anchors', () {
      final anchors = [
        ScrollAnchor(id: '2', timeSec: 60, scrollRatio: 0.8),
        ScrollAnchor(id: '1', timeSec: 30, scrollRatio: 0.2),
      ];
      // Midpoint between (0, 0.0) and (30, 0.2) -> 0.1
      expect(
        computeAnchoredScrollRatio(
          currentTimeSec: 15,
          totalDurationSec: 100,
          delaySec: 0,
          anchors: anchors,
        ),
        closeTo(0.1, 0.001),
      );
      // Midpoint between (30, 0.2) and (60, 0.8) -> 0.5
      expect(
        computeAnchoredScrollRatio(
          currentTimeSec: 45,
          totalDurationSec: 100,
          delaySec: 0,
          anchors: anchors,
        ),
        closeTo(0.5, 0.001),
      );
      // Midpoint between (60, 0.8) and (100, 1.0) -> 0.9
      expect(
        computeAnchoredScrollRatio(
          currentTimeSec: 80,
          totalDurationSec: 100,
          delaySec: 0,
          anchors: anchors,
        ),
        closeTo(0.9, 0.001),
      );
    });

    test('computeAnchoredPdfPage returns latest reached page anchor', () {
      final anchors = [
        ScrollAnchor(id: 'p3', timeSec: 95, pageNumber: 3),
        ScrollAnchor(id: 'p2', timeSec: 40, pageNumber: 2),
      ];
      expect(computeAnchoredPdfPage(currentTimeSec: 10, anchors: anchors), isNull);
      expect(computeAnchoredPdfPage(currentTimeSec: 40, anchors: anchors), 2);
      expect(computeAnchoredPdfPage(currentTimeSec: 80, anchors: anchors), 2);
      expect(computeAnchoredPdfPage(currentTimeSec: 120, anchors: anchors), 3);
    });

    test('formatAnchorTime and parseAnchorTime round-trip', () {
      expect(formatAnchorTime(75), '01:15');
      expect(parseAnchorTime('01:15'), 75);
      expect(parseAnchorTime('42'), 42);
      expect(parseAnchorTime('bad'), isNull);
    });
  });

  group('Per-user MIDI page turn triggers', () {
    test('AppSettings stores and isolates MIDI page turn triggers per user', () {
      final settings = AppSettings(
        userMidiPageNext: {
          'Wolfi': MidiSidebarTriggerConfig(
            enabled: true,
            triggerType: MidiInTriggerType.controlChange,
            channel: 2,
            number: 80,
            minValue: 64,
          ),
        },
        userMidiPagePrev: {
          'Wolfi': MidiSidebarTriggerConfig(
            enabled: true,
            triggerType: MidiInTriggerType.noteOn,
            channel: 2,
            number: 60,
            minValue: 1,
          ),
        },
      );

      final roundTrip = AppSettings.fromJson(settings.toJson());
      expect(roundTrip.midiPageNextForUser('wolfi').enabled, isTrue);
      expect(roundTrip.midiPageNextForUser('wolfi').number, 80);
      expect(roundTrip.midiPagePrevForUser('Wolfi').number, 60);
      expect(roundTrip.midiPageNextForUser('toni').enabled, isFalse);
      expect(roundTrip.midiPagePrevForUser('toni').enabled, isFalse);
    });
  });
}
