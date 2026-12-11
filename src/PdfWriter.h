#pragma once
#include <string>
#include <utility>
#include <vector>

// Gerador mínimo de PDF (sem bibliotecas): páginas com formas e texto (Helvetica, WinAnsi).
// Coordenadas em pontos (1/72"), origem no canto SUPERIOR esquerdo.
class PdfWriter {
public:
    typedef std::pair<double, double> Pt;

    explicit PdfWriter(double width = 595.28, double height = 841.89);

    void NewPage();
    void FillRect(double x, double y, double w, double h, unsigned rgb);
    void StrokeRect(double x, double y, double w, double h, unsigned rgb, double lineWidth = 0.5);
    // strokeRgb < 0: sem contorno.
    void FillPolygon(const std::vector<Pt>& pts, unsigned fillRgb, long strokeRgb = -1,
                     double lineWidth = 0.6);
    void Line(double x1, double y1, double x2, double y2, unsigned rgb, double lineWidth = 0.5);

    // baselineY = linha de base do texto. UTF-8 na entrada; caracteres fora do WinAnsi viram '?'.
    void Text(double x, double baselineY, double size, const std::string& utf8, unsigned rgb,
              bool bold = false);
    void TextRight(double xRight, double baselineY, double size, const std::string& utf8,
                   unsigned rgb, bool bold = false);
    void TextCentered(double xCenter, double baselineY, double size, const std::string& utf8,
                      unsigned rgb, bool bold = false);

    double      TextWidth(const std::string& utf8, double size, bool bold = false) const;
    std::string FitText(const std::string& utf8, double size, double maxWidth, bool bold = false) const;

    double Width() const { return width_; }
    double Height() const { return height_; }
    int    PageCount() const { return static_cast<int>(pages_.size()) + (open_ ? 1 : 0); }

    // Gera os bytes do arquivo PDF (a página aberta é encerrada).
    std::string Finish();

private:
    double Y(double y) const { return height_ - y; }

    double                   width_;
    double                   height_;
    std::vector<std::string> pages_;
    std::string              cur_;
    bool                     open_ = false;
};
