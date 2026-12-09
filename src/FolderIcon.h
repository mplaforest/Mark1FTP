#pragma once

#include <QIcon>

// Solid, flat, upright folder icon drawn with QPainterPath (not a font glyph - system icon
// fonts/theme icons render at inconsistent angles/styles across platforms, and the user
// specifically wanted a plain solid folder, not one "on its side"). Filled Goldenrod,
// matching ExifBatchEditor's remote folder color. fileIcon() is a plain flat page icon for
// non-directory entries, drawn the same way for visual consistency across OSes.
QIcon folderIcon();
QIcon fileIcon();
