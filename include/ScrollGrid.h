#pragma once
#include <vector>

namespace weasel {

// Grid model of the expanded ("scroll mode") candidate panel.
//
// Candidates are packed into rows of fixed-width cells, the way the macOS
// expanded candidate panel does it: a candidate spans ceil(width / unit_width)
// cells (at most max_columns), a candidate that does not fit into the cells
// left in the current row starts a new row, and the last candidate of every
// closed row stretches to fill that row. The row being filled (the last one)
// is left as is, since more candidates may still be appended to it.
//
// Packing is greedy from the first candidate, so appending candidates never
// changes rows that are already closed.
struct ScrollCell {
  int row = 0;
  int column = 0;
  int span = 1;
};

struct ScrollRow {
  int first = 0;
  int count = 0;
};

class ScrollGrid {
 public:
  // widths: rendered width of each candidate cell content, in pixels.
  // An invalid unit_width or max_columns yields an empty grid.
  void Build(const std::vector<int>& widths, int unit_width, int max_columns);
  void Clear();

  bool empty() const { return cells_.empty(); }
  int max_columns() const { return max_columns_; }
  const std::vector<ScrollCell>& cells() const { return cells_; }
  const std::vector<ScrollRow>& rows() const { return rows_; }

  // Row of candidate `index`, or -1 if `index` is out of range.
  int RowOf(int index) const;

  // Candidate `row_delta` rows away from `index` whose cells cover the
  // horizontal midpoint of `index` (the last candidate of a shorter row
  // otherwise). Returns -1 if `index` or the target row does not exist.
  int Neighbor(int index, int row_delta) const;

  // First visible row after scrolling the window [top, top + visible_rows)
  // as little as possible so that it contains `row`.
  static int ScrollTop(int top, int row, int visible_rows);

 private:
  int max_columns_ = 0;
  std::vector<ScrollCell> cells_;
  std::vector<ScrollRow> rows_;
};

}  // namespace weasel
