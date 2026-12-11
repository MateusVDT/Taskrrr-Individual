#include "PdfWriter.h"

#include <cstdio>

namespace {

// Larguras da Helvetica (por 1000 unidades) para os códigos 32..126.
const int kWidths[95] = {
    278, 278, 355, 556, 556, 889, 667, 191, 333, 333, 389, 584, 278, 333, 278, 278,   // 32-47
    556, 556, 556, 556, 556, 556, 556, 556, 556, 556,                                  // 0-9
    278, 278, 584, 584, 584, 556, 1015,                                                // : ; < = > ? @
    667, 667, 722, 722, 667, 611, 778, 722, 278, 500, 667, 556, 833, 722, 778, 667, 778, 722, 667, 611, 722, 667, 944, 667, 667, 611,  // A-Z
    278, 278, 278, 469, 556, 333,                                                      // [ \ ] ^ _ `
    556, 556, 500, 556, 556, 278, 556, 556, 222, 222, 500, 222, 833, 556, 556, 556, 556, 333, 500, 278, 556, 500, 722, 500, 500, 500,  // a-z
    334, 260, 334, 584                                                                 // { | } ~
};

std::string Num(double v) {
    char buf[40];
    std::snprintf(buf, sizeof buf, "%.2f", v);
    return buf;
}

std::string Color(unsigned rgb) {
    return Num(((rgb >> 16) & 0xFF) / 255.0) + " " + Num(((rgb >> 8) & 0xFF) / 255.0) + " " +
           Num((rgb & 0xFF) / 255.0);
}

// UTF-8 -> bytes WinAnsi (Windows-1252) para os caracteres representáveis.
std::string ToWinAnsi(const std::string& s) {
    std::string out;
    for (std::size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        unsigned cp = c;
        int extra = 0;
        if (c >= 0xF0)      { cp = c & 0x07; extra = 3; }
        else if (c >= 0xE0) { cp = c & 0x0F; extra = 2; }
        else if (c >= 0xC0) { cp = c & 0x1F; extra = 1; }
        ++i;
        for (int k = 0; k < extra && i < s.size(); ++k, ++i) cp = (cp << 6) | (static_cast<unsigned char>(s[i]) & 0x3F);

        if (cp < 0x20)                      out += ' ';
        else if (cp < 0x7F)                 out += static_cast<char>(cp);
        else if (cp >= 0xA0 && cp <= 0xFF)  out += static_cast<char>(cp);
        else if (cp == 0x2022)              out += static_cast<char>(0x95);
        else if (cp == 0x2013)              out += static_cast<char>(0x96);
        else if (cp == 0x2014)              out += static_cast<char>(0x97);
        else if (cp == 0x2026)              out += static_cast<char>(0x85);
        else if (cp == 0x2018 || cp == 0x2019) out += static_cast<char>(cp == 0x2018 ? 0x91 : 0x92);
        else if (cp == 0x201C || cp == 0x201D) out += static_cast<char>(cp == 0x201C ? 0x93 : 0x94);
        else if (cp == 0x20AC)              out += static_cast<char>(0x80);
        else                                out += '?';
    }
    return out;
}

std::string EscapePdfString(const std::string& winAnsi) {
    std::string out;
    for (char c : winAnsi) {
        if (c == '(' || c == ')' || c == '\\') out += '\\';
        out += c;
    }
    return out;
}

double GlyphWidth(unsigned char c) {
    if (c >= 32 && c <= 126) return kWidths[c - 32];
    if (c == 0xE7) return 500;    // ç
    if (c == 0xC7) return 722;    // Ç
    if (c >= 0xC0 && c <= 0xDE) return 667;
    return 556;
}

} // namespace

PdfWriter::PdfWriter(double width, double height) : width_(width), height_(height) {}

void PdfWriter::NewPage() {
    if (open_) pages_.push_back(cur_);
    cur_.clear();
    open_ = true;
}

void PdfWriter::FillRect(double x, double y, double w, double h, unsigned rgb) {
    if (!open_) NewPage();
    cur_ += Color(rgb) + " rg\n" + Num(x) + " " + Num(Y(y + h)) + " " + Num(w) + " " + Num(h) + " re f\n";
}

void PdfWriter::StrokeRect(double x, double y, double w, double h, unsigned rgb, double lineWidth) {
    if (!open_) NewPage();
    cur_ += Color(rgb) + " RG\n" + Num(lineWidth) + " w\n" + Num(x) + " " + Num(Y(y + h)) + " " +
            Num(w) + " " + Num(h) + " re S\n";
}

void PdfWriter::FillPolygon(const std::vector<Pt>& pts, unsigned fillRgb, long strokeRgb,
                            double lineWidth) {
    if (pts.size() < 3) return;
    if (!open_) NewPage();
    cur_ += Color(fillRgb) + " rg\n";
    if (strokeRgb >= 0) cur_ += Color(static_cast<unsigned>(strokeRgb)) + " RG\n" + Num(lineWidth) + " w\n";
    for (std::size_t i = 0; i < pts.size(); ++i) {
        cur_ += Num(pts[i].first) + " " + Num(Y(pts[i].second)) + (i == 0 ? " m\n" : " l\n");
    }
    cur_ += strokeRgb >= 0 ? "h B\n" : "h f\n";
}

void PdfWriter::Line(double x1, double y1, double x2, double y2, unsigned rgb, double lineWidth) {
    if (!open_) NewPage();
    cur_ += Color(rgb) + " RG\n" + Num(lineWidth) + " w\n" + Num(x1) + " " + Num(Y(y1)) + " m " +
            Num(x2) + " " + Num(Y(y2)) + " l S\n";
}

void PdfWriter::Text(double x, double baselineY, double size, const std::string& utf8, unsigned rgb,
                     bool bold) {
    if (!open_) NewPage();
    cur_ += Color(rgb) + " rg\nBT /" + (bold ? "F2 " : "F1 ") + Num(size) + " Tf " + Num(x) + " " +
            Num(Y(baselineY)) + " Td (" + EscapePdfString(ToWinAnsi(utf8)) + ") Tj ET\n";
}

void PdfWriter::TextRight(double xRight, double baselineY, double size, const std::string& utf8,
                          unsigned rgb, bool bold) {
    Text(xRight - TextWidth(utf8, size, bold), baselineY, size, utf8, rgb, bold);
}

void PdfWriter::TextCentered(double xCenter, double baselineY, double size, const std::string& utf8,
                             unsigned rgb, bool bold) {
    Text(xCenter - TextWidth(utf8, size, bold) / 2.0, baselineY, size, utf8, rgb, bold);
}

double PdfWriter::TextWidth(const std::string& utf8, double size, bool bold) const {
    double w = 0;
    for (char c : ToWinAnsi(utf8)) w += GlyphWidth(static_cast<unsigned char>(c));
    return w / 1000.0 * size * (bold ? 1.05 : 1.0);
}

std::string PdfWriter::FitText(const std::string& utf8, double size, double maxWidth, bool bold) const {
    if (TextWidth(utf8, size, bold) <= maxWidth) return utf8;
    const std::string ell = "...";
    // Remove caracteres (inteiros em UTF-8) do fim até caber.
    std::string s = utf8;
    while (!s.empty() && TextWidth(s + ell, size, bold) > maxWidth) {
        std::size_t cut = s.size() - 1;
        while (cut > 0 && (static_cast<unsigned char>(s[cut]) & 0xC0) == 0x80) --cut;
        s.erase(cut);
    }
    return s + ell;
}

std::string PdfWriter::Finish() {
    if (open_) {
        pages_.push_back(cur_);
        cur_.clear();
        open_ = false;
    }
    if (pages_.empty()) pages_.push_back(std::string());

    const std::size_t pageCount = pages_.size();
    const std::size_t lastObj   = 4 + 2 * pageCount;
    std::vector<std::size_t> offset(lastObj + 1, 0);

    std::string out = "%PDF-1.4\n%\xE2\xE3\xCF\xD3\n";
    auto begin = [&](std::size_t n) {
        offset[n] = out.size();
        out += std::to_string(n) + " 0 obj\n";
    };

    begin(1);
    out += "<< /Type /Catalog /Pages 2 0 R >>\nendobj\n";

    begin(2);
    out += "<< /Type /Pages /Count " + std::to_string(pageCount) + " /Kids [";
    for (std::size_t i = 0; i < pageCount; ++i) out += " " + std::to_string(5 + 2 * i) + " 0 R";
    out += " ] >>\nendobj\n";

    begin(3);
    out += "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>\nendobj\n";
    begin(4);
    out += "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Bold /Encoding /WinAnsiEncoding >>\nendobj\n";

    for (std::size_t i = 0; i < pageCount; ++i) {
        const std::size_t pageObj = 5 + 2 * i;
        const std::size_t contObj = 6 + 2 * i;
        begin(pageObj);
        out += "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 " + Num(width_) + " " + Num(height_) +
               "] /Resources << /Font << /F1 3 0 R /F2 4 0 R >> >> /Contents " +
               std::to_string(contObj) + " 0 R >>\nendobj\n";
        begin(contObj);
        out += "<< /Length " + std::to_string(pages_[i].size()) + " >>\nstream\n" + pages_[i] +
               "\nendstream\nendobj\n";
    }

    const std::size_t xrefPos = out.size();
    out += "xref\n0 " + std::to_string(lastObj + 1) + "\n0000000000 65535 f \n";
    for (std::size_t n = 1; n <= lastObj; ++n) {
        char buf[32];
        std::snprintf(buf, sizeof buf, "%010llu 00000 n \n", static_cast<unsigned long long>(offset[n]));
        out += buf;
    }
    out += "trailer\n<< /Size " + std::to_string(lastObj + 1) + " /Root 1 0 R >>\nstartxref\n" +
           std::to_string(xrefPos) + "\n%%EOF\n";
    return out;
}
