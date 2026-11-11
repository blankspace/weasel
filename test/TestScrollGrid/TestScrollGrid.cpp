// Unit tests for weasel::ScrollGrid. Dependency-free so they can be built and
// run without the rest of the Weasel toolchain:
//   cl /nologo /std:c++17 /EHsc /utf-8 /I include
//      test\TestScrollGrid\TestScrollGrid.cpp WeaselUI\ScrollGrid.cpp
#include <ScrollGrid.h>
#include <cstdio>
#include <vector>

static int failures = 0;

#define CHECK(expr)                                                        \
  do {                                                                     \
    if (!(expr)) {                                                         \
      std::printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #expr); \
      ++failures;                                                          \
    }                                                                      \
  } while (0)

using weasel::ScrollGrid;

static const int kUnit = 65;
static const int kColumns = 6;

static void CheckCell(const ScrollGrid& grid,
                      int index,
                      int row,
                      int column,
                      int span) {
  const auto& cell = grid.cells().at(index);
  CHECK(cell.row == row);
  CHECK(cell.column == column);
  CHECK(cell.span == span);
}

static void test_short_candidates_fill_rows_evenly() {
  ScrollGrid grid;
  grid.Build(std::vector<int>(13, 40), kUnit, kColumns);
  CHECK(grid.rows().size() == 3);
  CHECK(grid.rows()[0].first == 0 && grid.rows()[0].count == 6);
  CHECK(grid.rows()[1].first == 6 && grid.rows()[1].count == 6);
  CHECK(grid.rows()[2].first == 12 && grid.rows()[2].count == 1);
  // full rows need no stretching
  CheckCell(grid, 5, 0, 5, 1);
  CheckCell(grid, 11, 1, 5, 1);
  // the open last row is not stretched
  CheckCell(grid, 12, 2, 0, 1);
}

static void test_long_candidates_span_cells_and_rows_are_filled() {
  ScrollGrid grid;
  // spans: 1, 3 (140px), 1, 5 (300px), 1
  grid.Build({40, 140, 40, 300, 40}, kUnit, kColumns);
  CHECK(grid.rows().size() == 2);
  CheckCell(grid, 0, 0, 0, 1);
  CheckCell(grid, 1, 0, 1, 3);
  // 5 of 6 cells used when the 5-cell candidate arrives: closes the row and
  // stretches its last candidate by the remaining cell
  CheckCell(grid, 2, 0, 4, 2);
  CheckCell(grid, 3, 1, 0, 5);
  CheckCell(grid, 4, 1, 5, 1);
}

static void test_span_rounding() {
  ScrollGrid grid;
  grid.Build({0, 1, 65, 66, 130, 131}, kUnit, 20);
  CheckCell(grid, 0, 0, 0, 1);  // empty text still takes a cell
  CHECK(grid.cells()[1].span == 1);
  CHECK(grid.cells()[2].span == 1);  // exact multiple does not round up
  CHECK(grid.cells()[3].span == 2);
  CHECK(grid.cells()[4].span == 2);
  CHECK(grid.cells()[5].span == 3);
}

static void test_overlong_candidate_takes_a_whole_row() {
  ScrollGrid grid;
  grid.Build({40, 1000, 40}, kUnit, kColumns);
  CHECK(grid.rows().size() == 3);
  CheckCell(grid, 0, 0, 0, 6);  // stretched when the long one wraps
  CheckCell(grid, 1, 1, 0, 6);  // capped at max_columns
  CheckCell(grid, 2, 2, 0, 1);
}

static void test_appending_keeps_closed_rows() {
  const std::vector<int> widths = {40, 140, 40, 300, 40, 90, 200, 40, 40, 400};
  ScrollGrid full;
  full.Build(widths, kUnit, kColumns);
  for (size_t n = 1; n < widths.size(); ++n) {
    ScrollGrid prefix;
    prefix.Build(std::vector<int>(widths.begin(), widths.begin() + n), kUnit,
                 kColumns);
    // every row except the open last one must match the full grid
    for (size_t r = 0; r + 1 < prefix.rows().size(); ++r) {
      const auto& row = prefix.rows()[r];
      CHECK(row.first == full.rows()[r].first);
      CHECK(row.count == full.rows()[r].count);
      for (int i = row.first; i < row.first + row.count; ++i) {
        CHECK(prefix.cells()[i].column == full.cells()[i].column);
        CHECK(prefix.cells()[i].span == full.cells()[i].span);
      }
    }
  }
}

static void test_neighbor_follows_horizontal_midpoint() {
  ScrollGrid grid;
  grid.Build({40, 140, 40, 300, 40}, kUnit, kColumns);
  // row 0: [0] [1 1 1] [2 2]   row 1: [3 3 3 3 3] [4]
  CHECK(grid.Neighbor(1, +1) == 3);
  CHECK(grid.Neighbor(2, +1) == 4);  // midpoint 5.0 lies in the last cell
  CHECK(grid.Neighbor(3, -1) == 1);  // midpoint 2.5 lies in [1, 4)
  CHECK(grid.Neighbor(4, -1) == 2);
}

static void test_neighbor_midpoint_on_boundary_picks_right_cell() {
  ScrollGrid grid;
  // row 0: [0 0] [1] [2] [3] [4]   row 1: [5] [6] ...
  grid.Build({100, 40, 40, 40, 40, 40, 40, 40}, kUnit, kColumns);
  CHECK(grid.Neighbor(0, +1) == 6);  // midpoint 1.0: boundary of 5 and 6
}

static void test_neighbor_into_shorter_row_clamps_to_last() {
  ScrollGrid grid;
  grid.Build(std::vector<int>(8, 40), kUnit, kColumns);
  CHECK(grid.Neighbor(5, +1) == 7);
  CHECK(grid.Neighbor(1, +1) == 7);
  CHECK(grid.Neighbor(0, +1) == 6);
  CHECK(grid.Neighbor(7, -1) == 1);
}

static void test_neighbor_out_of_range() {
  ScrollGrid grid;
  grid.Build(std::vector<int>(8, 40), kUnit, kColumns);
  CHECK(grid.Neighbor(0, -1) == -1);
  CHECK(grid.Neighbor(7, +1) == -1);
  CHECK(grid.Neighbor(-1, +1) == -1);
  CHECK(grid.Neighbor(8, -1) == -1);
  CHECK(grid.Neighbor(0, +2) == -1);
  CHECK(grid.RowOf(8) == -1);
  CHECK(grid.RowOf(7) == 1);
}

static void test_invalid_parameters_give_empty_grid() {
  ScrollGrid grid;
  grid.Build({40, 40}, 0, kColumns);
  CHECK(grid.empty() && grid.rows().empty());
  grid.Build({40, 40}, kUnit, 0);
  CHECK(grid.empty() && grid.rows().empty());
  grid.Build({}, kUnit, kColumns);
  CHECK(grid.empty() && grid.rows().empty());
  CHECK(grid.Neighbor(0, 1) == -1);
}

static void test_scroll_top_moves_minimally() {
  CHECK(ScrollGrid::ScrollTop(0, 3, 6) == 0);  // already visible
  CHECK(ScrollGrid::ScrollTop(0, 6, 6) == 1);  // one past the bottom
  CHECK(ScrollGrid::ScrollTop(2, 9, 6) == 4);
  CHECK(ScrollGrid::ScrollTop(4, 2, 6) == 2);  // above the top
  CHECK(ScrollGrid::ScrollTop(4, 4, 6) == 4);
  CHECK(ScrollGrid::ScrollTop(-3, 0, 6) == 0);
  CHECK(ScrollGrid::ScrollTop(5, 3, 0) == 3);
}

int main() {
  test_short_candidates_fill_rows_evenly();
  test_long_candidates_span_cells_and_rows_are_filled();
  test_span_rounding();
  test_overlong_candidate_takes_a_whole_row();
  test_appending_keeps_closed_rows();
  test_neighbor_follows_horizontal_midpoint();
  test_neighbor_midpoint_on_boundary_picks_right_cell();
  test_neighbor_into_shorter_row_clamps_to_last();
  test_neighbor_out_of_range();
  test_invalid_parameters_give_empty_grid();
  test_scroll_top_moves_minimally();
  if (failures)
    std::printf("%d check(s) failed\n", failures);
  else
    std::printf("all ScrollGrid tests passed\n");
  return failures ? 1 : 0;
}
