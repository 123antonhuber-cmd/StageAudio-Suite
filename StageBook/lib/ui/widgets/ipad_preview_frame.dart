import 'package:flutter/material.dart';

import '../theme/stage_theme.dart';

enum IpadPreviewMode {
  off,
  landscape10,
  portrait10,
}

extension IpadPreviewModeExt on IpadPreviewMode {
  Size? get logicalSize {
    switch (this) {
      case IpadPreviewMode.off:
        return null;
      case IpadPreviewMode.landscape10:
        return const Size(1080, 810); // 10.2" iPad 4:3 Querformat
      case IpadPreviewMode.portrait10:
        return const Size(810, 1080); // 10.2" iPad 4:3 Hochformat
    }
  }

  String get label {
    switch (this) {
      case IpadPreviewMode.off:
        return 'Desktop / Vollbild';
      case IpadPreviewMode.landscape10:
        return 'iPad 10" Querformat (1080×810)';
      case IpadPreviewMode.portrait10:
        return 'iPad 10" Hochformat (810×1080)';
    }
  }
}

/// Optional desktop simulator frame constraining the entire app (including
/// all dialogs, menus, and MediaQuery metrics) to exact 10.2" iPad dimensions.
class IpadPreviewFrame extends StatelessWidget {
  const IpadPreviewFrame({
    super.key,
    required this.mode,
    required this.onChangeMode,
    required this.child,
  });

  final IpadPreviewMode mode;
  final ValueChanged<IpadPreviewMode> onChangeMode;
  final Widget child;

  @override
  Widget build(BuildContext context) {
    final targetSize = mode.logicalSize;
    if (targetSize == null) {
      return child;
    }

    final isLandscape = mode == IpadPreviewMode.landscape10;
    final outerTheme = buildStageDarkTheme();
    final parentMedia = MediaQuery.maybeOf(context) ?? const MediaQueryData();

    return Directionality(
      textDirection: TextDirection.ltr,
      child: Theme(
        data: outerTheme,
        child: Material(
          color: const Color(0xFF07090D),
          child: Column(
            children: [
              // Slim control bar outside the simulated iPad screen
              Container(
                width: double.infinity,
                padding: const EdgeInsets.symmetric(horizontal: 14, vertical: 6),
                decoration: const BoxDecoration(
                  color: Color(0xFF0F131A),
                  border: Border(
                    bottom: BorderSide(color: StageColors.border),
                  ),
                ),
                child: Row(
                  mainAxisAlignment: MainAxisAlignment.center,
                  children: [
                    const Icon(
                      Icons.tablet_mac,
                      size: 16,
                      color: StageColors.cyan,
                    ),
                    const SizedBox(width: 8),
                    Text(
                      mode.label,
                      style: const TextStyle(
                        fontSize: 12,
                        fontWeight: FontWeight.w700,
                        color: StageColors.textPrimary,
                      ),
                    ),
                    const SizedBox(width: 14),
                    _FrameBarButton(
                      icon: Icons.screen_rotation,
                      label: 'Drehen',
                      onTap: () => onChangeMode(
                        isLandscape
                            ? IpadPreviewMode.portrait10
                            : IpadPreviewMode.landscape10,
                      ),
                    ),
                    const SizedBox(width: 8),
                    _FrameBarButton(
                      icon: Icons.fullscreen_exit,
                      label: 'Beenden',
                      onTap: () => onChangeMode(IpadPreviewMode.off),
                    ),
                  ],
                ),
              ),
              // Centered scaled iPad bezel
              Expanded(
                child: Padding(
                  padding: const EdgeInsets.all(14),
                  child: Center(
                    child: FittedBox(
                      fit: BoxFit.contain,
                      child: Container(
                        padding: const EdgeInsets.all(22),
                        decoration: BoxDecoration(
                          color: const Color(0xFF14161A),
                          borderRadius: BorderRadius.circular(34),
                          border: Border.all(
                            color: const Color(0xFF333945),
                            width: 3,
                          ),
                          boxShadow: const [
                            BoxShadow(
                              color: Color(0xAA000000),
                              blurRadius: 36,
                              spreadRadius: 4,
                            ),
                          ],
                        ),
                        child: ClipRRect(
                          borderRadius: BorderRadius.circular(14),
                          child: SizedBox(
                            width: targetSize.width,
                            height: targetSize.height,
                            child: MediaQuery(
                              data: parentMedia.copyWith(
                                size: targetSize,
                                padding: EdgeInsets.zero,
                                viewPadding: EdgeInsets.zero,
                                viewInsets: EdgeInsets.zero,
                              ),
                              child: child,
                            ),
                          ),
                        ),
                      ),
                    ),
                  ),
                ),
              ),
            ],
          ),
        ),
      ),
    );
  }
}

class _FrameBarButton extends StatelessWidget {
  const _FrameBarButton({
    required this.icon,
    required this.label,
    required this.onTap,
  });

  final IconData icon;
  final String label;
  final VoidCallback onTap;

  @override
  Widget build(BuildContext context) {
    return InkWell(
      onTap: onTap,
      borderRadius: BorderRadius.circular(6),
      child: Container(
        padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 4),
        decoration: BoxDecoration(
          color: StageColors.bgElevated,
          borderRadius: BorderRadius.circular(6),
          border: Border.all(color: StageColors.border),
        ),
        child: Row(
          mainAxisSize: MainAxisSize.min,
          children: [
            Icon(icon, size: 14, color: StageColors.cyan),
            const SizedBox(width: 5),
            Text(
              label,
              style: const TextStyle(
                fontSize: 12,
                fontWeight: FontWeight.w600,
                color: StageColors.textPrimary,
              ),
            ),
          ],
        ),
      ),
    );
  }
}
