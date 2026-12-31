#pragma once
#include "entry/entry.h"

// How quick look shows a file. Files of one kind are what its arrow keys go through.
enum class PreviewKind { None, Image, Text, Pdf, Video, Audio };

PreviewKind previewKind(FileCategory category);
const char* previewKindName(PreviewKind kind);      // for the front end: "image", "pdf" and so on, or empty
