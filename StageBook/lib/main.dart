import 'package:flutter/material.dart';

import 'data/stagebook_repository.dart';
import 'ui/screens/live_stage_screen.dart';
import 'ui/theme/stage_theme.dart';
import 'ui/widgets/ipad_preview_frame.dart';

Future<void> main() async {
  WidgetsFlutterBinding.ensureInitialized();
  final repository = StageBookRepository();
  await repository.initialize();
  runApp(StageBookApp(repository: repository));
}

class StageBookApp extends StatefulWidget {
  const StageBookApp({
    super.key,
    required this.repository,
    this.enableNetworking = true,
    this.initialPreviewMode = IpadPreviewMode.off,
  });

  final StageBookRepository repository;
  final bool enableNetworking;
  final IpadPreviewMode initialPreviewMode;

  @override
  State<StageBookApp> createState() => _StageBookAppState();
}

class _StageBookAppState extends State<StageBookApp> {
  late IpadPreviewMode _previewMode;

  @override
  void initState() {
    super.initState();
    _previewMode = widget.initialPreviewMode;
    widget.repository.addListener(_onRepoChanged);
  }

  void _onRepoChanged() {
    if (mounted) setState(() {});
  }

  @override
  void dispose() {
    widget.repository.removeListener(_onRepoChanged);
    super.dispose();
  }

  void _setPreviewMode(IpadPreviewMode mode) {
    setState(() => _previewMode = mode);
  }

  @override
  Widget build(BuildContext context) {
    final settings = widget.repository.db.settings;
    final app = MaterialApp(
      title: 'StageBook — StageAudio Suite',
      debugShowCheckedModeBanner: false,
      theme: buildStageTheme(settings.themePreset),
      home: LiveStageScreen(
        repository: widget.repository,
        enableNetworking: widget.enableNetworking,
        previewMode: _previewMode,
        onChangePreviewMode: _setPreviewMode,
      ),
    );

    return IpadPreviewFrame(
      mode: _previewMode,
      onChangeMode: _setPreviewMode,
      child: app,
    );
  }
}
