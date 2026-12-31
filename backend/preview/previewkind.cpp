#include "preview/previewkind.h"

PreviewKind previewKind(FileCategory category)
{
    switch (category) {
    case FileCategory::Image: return PreviewKind::Image;
    case FileCategory::Text:
    case FileCategory::Code: return PreviewKind::Text;
    case FileCategory::Pdf: return PreviewKind::Pdf;
    case FileCategory::Video: return PreviewKind::Video;
    case FileCategory::Audio: return PreviewKind::Audio;
    default: return PreviewKind::None;
    }
}

const char* previewKindName(PreviewKind kind)
{
    switch (kind) {
    case PreviewKind::Image: return "image";
    case PreviewKind::Text: return "text";
    case PreviewKind::Pdf: return "pdf";
    case PreviewKind::Video: return "video";
    case PreviewKind::Audio: return "audio";
    case PreviewKind::None: break;
    }
    return "";
}
