// The daftars' own covers: Golden night (a gold rosette over a night of
// strapwork, an ivory cartouche for the details), and three in the look of
// the printed Moroccan daftars — a light page with the school's header, a big
// title, the subject on a ribbon, a drawn monument or arch with a verse in
// calligraphy, the teacher's label and the school year in a band.
#pragma once

#include <QString>
#include <vector>

#include "Covers.h"

class Canvas;

namespace draw {

/// The daftars' designs (offered for daftars only; the others' are coverDesigns).
const std::vector<CoverDesign>& daftarCoverDesigns();
/// Whether a design is one of the printed-daftar ones (poster layout).
bool isPosterCover(const QString& design);
/// Draws a daftar-only design; false when `design` isn't one.
bool drawDaftarCover(Canvas& c, const QString& design, double w, double h, const QString& color);

/// Where a poster cover's pieces go, in a 794 × 1123 page (scaled to others).
struct PosterLayout {
  double titleY;            ///< the title's baseline
  double ribbonY;           ///< the subject ribbon's centre
  Box label;                ///< the teacher's label
};
PosterLayout posterLayout(const QString& design);
/// Golden night's cartouche (the details go inside it).
Box nightPanel(double w, double h);

}  // namespace draw
