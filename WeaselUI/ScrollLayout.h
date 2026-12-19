#pragma once
#include "StandardLayout.h"
#include <ScrollGrid.h>

namespace weasel {

// Layout of the scroll mode panel, in both of its states, on the same grid of
// fixed-width cells (see ScrollGrid), the way the macOS candidate panel lays
// out its expanded state:
//
// - collapsed: the current page on a single row of cells;
// - expanded: all candidates packed into rows of `scroll_max_columns` cells,
//   long candidates spanning several cells, `scroll_max_rows` rows visible at
//   a time, rows divided by separators.
//
// A candidate sits in the same cells in both states, so the grid unrolls
// downwards from the single row and rolls back up into it. A button at the
// right end of the first row, past the cells, toggles the two states.
//
// In the grid only the highlighted row shows labels; every cell still reserves
// the widest label so that moving the highlight never reflows the grid.
class ScrollLayout : public StandardLayout {
 public:
  // `scroll_top` is the first visible row; DoLayout() adjusts it to keep the
  // highlighted row visible, so the caller keeps it across layouts.
  ScrollLayout(const UIStyle& style,
               const Context& context,
               const Status& status,
               an<D2D>& pD2D,
               int& scroll_top);
  virtual void DoLayout();
  virtual int GetCandidateLabelIndex(int id) const;
  virtual const std::vector<CRect>* GetRowSeparators() const {
    return &_separators;
  }
  virtual CRect GetExpandButtonRect() const { return _expandRect; }
  virtual CRect GetExpandDividerRect() const { return _dividerRect; }

  // Grid of the candidates measured in the constructor.
  const ScrollGrid& grid() const { return _grid; }

 private:
  int _CellGap() const;
  int _CellOverflow() const;
  int _Hairline() const;
  // lays out candidate `i` from `x` on the row at `y`, its text and comment
  // ending by `limit`, with the label `_labelIndex[i]` if `label`; returns
  // where its content ends
  int _LayoutCandidate(int i, int x, int y, int limit, bool label);
  // returns the right and bottom edges of the cells
  void _LayoutCells(int left, int top, int& right, int& bottom);

  int& _scrollTop;
  int _unitWidth;
  int _labelWidth;
  int _rowHeight;
  bool _commentVisible;
  ScrollGrid _grid;
  std::vector<int> _labelIndex;
  // y of the separators below the visible rows but the last; turned into
  // rects once the background width is known
  std::vector<int> _separatorYs;
  std::vector<CRect> _separators;
  CRect _expandRect;
  CRect _dividerRect;
};

}  // namespace weasel
