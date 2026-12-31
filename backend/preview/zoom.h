#pragma once

// One direction of what is looked at, in the units of the content, which is drawn `level` times larger.
struct ZoomAxis {
    double offset = 0;         // the content's part before the view
    double view = 0;           // the view's length on screen
    double content = 0;
    bool endless = false;      // a list, which keeps to its own ends; anything else stays in the middle while it fits
};

struct PixelSize {
    int width = 0;
    int height = 0;
    bool operator==(const PixelSize&) const = default;
};

struct PixelSpan {
    int start = 0;
    int length = 0;
    bool operator==(const PixelSpan&) const = default;
};

// How far a picture or a PDF page is zoomed in, and what is seen of it.
class Zoom {
public:
    double level() const { return m_level; }
    bool zoomed() const { return m_level > 1; }

    void by(double factor);
    void step(double steps);
    void toggle();                                 // a double tap
    void reset() { m_level = 1; }

    // the content's length with the room beside it, while it is smaller than the view
    static double extent(double content, double view, double level);
    // the new offset, so that what is at this point of the view stays there when the level changes
    static double offset(const ZoomAxis& axis, double point, double from, double to);
    // the part of a page inside the view, in the page's pixels when `scale` of them make one unit
    static PixelSpan part(double pageStart, double pageLength, double viewStart, double viewLength, double scale);
    // the size to load a picture at once it is zoomed in, 0 x 0 if the one on screen has every pixel already
    static PixelSize sharpSize(PixelSize original, PixelSize shown, bool vector);

private:
    double m_level = 1;
};
