#pragma once
#include <functional>
#include <string>
#include <vector>

struct PdfPage {
    double width = 0;          // in points, as the page is shown, turned upright
    double height = 0;
};

struct PdfFile {
    std::vector<PdfPage> pages;
    std::string problem;       // why there is nothing to show
};

// The pages of a PDF as pictures, made with poppler's pdfinfo and pdftoppm.
namespace PdfPages {

PdfFile read(const std::string& path, const std::function<bool()>& cancelled);
PdfFile locked();                  // the answers for a file that shows nothing
PdfFile unreadable();
std::vector<PdfPage> parse(const std::string& pdfinfoOutput);
// One page as a PPM picture that fits this size in pixels, empty if it failed. The first page is 1.
std::string picture(const std::string& path, int page, int width, int height, const std::function<bool()>& cancelled);
// A part of one page, for when the whole page would be `width` x `height` pixels.
std::string part(const std::string& path, int page, int width, int height, int x, int y, int partWidth, int partHeight,
                 const std::function<bool()>& cancelled);

} // namespace PdfPages
