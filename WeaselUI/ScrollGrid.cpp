#include <ScrollGrid.h>
#include <algorithm>

using namespace weasel;

void ScrollGrid::Clear() {
  max_columns_ = 0;
  cells_.clear();
  rows_.clear();
}

void ScrollGrid::Build(const std::vector<int>& widths,
                       int unit_width,
                       int max_columns) {
  Clear();
  if (unit_width <= 0 || max_columns <= 0)
    return;
  max_columns_ = max_columns;
  cells_.reserve(widths.size());
  int used = 0;
  for (int i = 0; i < (int)widths.size(); ++i) {
    const int width = (std::max)(widths[i], 0);
    const int span =
        (std::clamp)((width + unit_width - 1) / unit_width, 1, max_columns);
    if (rows_.empty() || used + span > max_columns) {
      if (!rows_.empty())
        cells_.back().span += max_columns - used;
      rows_.push_back({i, 0});
      used = 0;
    }
    cells_.push_back({(int)rows_.size() - 1, used, span});
    ++rows_.back().count;
    used += span;
  }
}

int ScrollGrid::RowOf(int index) const {
  if (index < 0 || index >= (int)cells_.size())
    return -1;
  return cells_[index].row;
}

int ScrollGrid::Neighbor(int index, int row_delta) const {
  const int row = RowOf(index);
  if (row < 0)
    return -1;
  const int target = row + row_delta;
  if (target < 0 || target >= (int)rows_.size())
    return -1;
  const ScrollCell& from = cells_[index];
  // doubled to keep the midpoint of odd spans on the integer grid
  const int mid2 = 2 * from.column + from.span;
  const ScrollRow& to = rows_[target];
  const int end = to.first + to.count;
  for (int i = to.first; i < end; ++i) {
    const ScrollCell& cell = cells_[i];
    if (mid2 < 2 * (cell.column + cell.span))
      return i;
  }
  return end - 1;
}

int ScrollGrid::ScrollTop(int top, int row, int visible_rows) {
  if (visible_rows <= 0)
    return (std::max)(row, 0);
  if (row < top)
    return (std::max)(row, 0);
  if (row >= top + visible_rows)
    return row - visible_rows + 1;
  return (std::max)(top, 0);
}
