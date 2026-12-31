#include "preview/pdfpages.h"

#include "process/process.h"

#include <algorithm>
#include <cstdio>
#include <sstream>
#include <utility>

namespace PdfPages {

PdfFile locked() { return {{}, "This PDF needs a password."}; }
PdfFile unreadable() { return {{}, "This PDF cannot be read."}; }

std::vector<PdfPage> parse(const std::string& pdfinfoOutput)
{
    std::vector<PdfPage> pages;
    std::istringstream lines(pdfinfoOutput);
    std::string line;
    while (std::getline(lines, line)) {
        int number = 0, turn = 0;
        PdfPage page;
        if (std::sscanf(line.c_str(), "Page %d size: %lf x %lf", &number, &page.width, &page.height) == 3) {
            if (page.width > 0 && page.height > 0) pages.push_back(page);
        } else if (std::sscanf(line.c_str(), "Page %d rot: %d", &number, &turn) == 2) {
            if (!pages.empty() && turn % 180 != 0) std::swap(pages.back().width, pages.back().height);
        }
    }
    return pages;
}

PdfFile read(const std::string& path, const std::function<bool()>& cancelled)
{
    if (Process::findProgram("pdfinfo").empty() || Process::findProgram("pdftoppm").empty())
        return {{}, "PDF files need pdfinfo and pdftoppm (poppler), which are not installed."};
    const auto result = Process::run({"pdfinfo", "-f", "1", "-l", "-1", "--", path}, cancelled);
    if (result.errors.find("Incorrect password") != std::string::npos) return locked();
    PdfFile file {parse(result.output), {}};
    return file.pages.empty() ? unreadable() : file;
}

std::string picture(const std::string& path, int page, int width, int height, const std::function<bool()>& cancelled)
{
    const std::string number = std::to_string(page);
    const auto result = Process::run({"pdftoppm", "-f", number, "-l", number, "-cropbox",
                                      "-scale-to", std::to_string(std::max(width, height)), "--", path}, cancelled);
    return result.exitCode == 0 ? result.output : std::string();
}

std::string part(const std::string& path, int page, int width, int height, int x, int y, int partWidth, int partHeight,
                 const std::function<bool()>& cancelled)
{
    const std::string number = std::to_string(page);
    const auto result = Process::run({"pdftoppm", "-f", number, "-l", number, "-cropbox",
                                      "-scale-to", std::to_string(std::max(width, height)),
                                      "-x", std::to_string(x), "-y", std::to_string(y),
                                      "-W", std::to_string(partWidth), "-H", std::to_string(partHeight), "--", path}, cancelled);
    return result.exitCode == 0 ? result.output : std::string();
}

} // namespace PdfPages
