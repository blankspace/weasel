// Scroll mode: the macOS-style expanded candidate grid.
//
// The server sends the expanded candidate list (CandidateInfo::expanded) and
// highlights / selects by global index; everything about the grid itself —
// which keys browse it, its rows and columns — lives here, on the client that
// draws it. Keys handled here never reach Rime, and the server collapses the
// grid on any other key press, so the latest response always tells whether
// the grid is shown.
#include "stdafx.h"
#include "WeaselTSF.h"
#include "CandidateList.h"
#include "ResponseParser.h"
#include <algorithm>

using weasel::ScrollGrid;

namespace {
const UINT kModifierMask = ibus::SHIFT_MASK | ibus::CONTROL_MASK |
                           ibus::ALT_MASK | ibus::SUPER_MASK | ibus::META_MASK;

// whether `ke` is one of the schema's paging keys (KeyEvent values); Shift is
// part of typing a symbol, so it only counts for non-printable keys
bool IsPagingKey(const std::vector<unsigned int>& keys,
                 const weasel::KeyEvent& ke) {
  for (const unsigned int value : keys) {
    const weasel::KeyEvent key(value);
    UINT ignored = 0;
    if (key.keycode >= 0x20 && key.keycode < 0x7f)
      ignored = ibus::SHIFT_MASK;
    if (key.keycode == ke.keycode && (key.mask & kModifierMask & ~ignored) ==
                                         (ke.mask & kModifierMask & ~ignored))
      return true;
  }
  return false;
}
}  // namespace

bool WeaselTSF::_ScrollAvailable() {
  const weasel::UIStyle& style = _cand->style();
  return style.scroll_mode &&
         style.layout_type == weasel::UIStyle::LAYOUT_HORIZONTAL &&
         _status.composing && !_scrollCtx.cinfo.candies.empty();
}

bool WeaselTSF::_HandleScrollKey(const weasel::KeyEvent& ke) {
  if (ke.mask & ibus::RELEASE_MASK) {
    if (!_scrollKeys.erase(ke.keycode))
      return false;
    // still let the server see the release: it answers with a fresh response
    // for the edit session that follows, and Rime ignores the release
    m_client.ProcessKeyEvent(ke);
    return true;
  }
  _scrollResponded = false;
  if (!_ScrollAvailable() || !_ScrollKeyDown(ke))
    return false;
  _ScrollEnsureResponse();
  _scrollKeys.insert(ke.keycode);
  return true;
}

// The edit session after a handled key reads the latest response. A key that
// changed nothing (moving past the last row) made no request, and the buffer
// no longer holds a valid response by then: sending the input position after
// the previous edit session overwrote it. Ask for the current state instead.
void WeaselTSF::_ScrollEnsureResponse() {
  if (_scrollResponded)
    return;
  m_client.HighlightCandidate(
      (size_t)(std::max)(_scrollCtx.cinfo.highlighted, 0));
  _ScrollReadResponse();
}

bool WeaselTSF::_ScrollKeyDown(const weasel::KeyEvent& ke) {
  const UINT mods = ke.mask & kModifierMask;
  const weasel::CandidateInfo& cinfo = _scrollCtx.cinfo;
  if (!cinfo.expanded) {
    // on the last page there is nothing to expand into; leave the key to Rime
    if (cinfo.is_last_page)
      return false;
    if ((mods == 0 && (ke.keycode == ibus::Tab || ke.keycode == ibus::Down ||
                       ke.keycode == ibus::Page_Down)) ||
        IsPagingKey(cinfo.page_down_keys, ke)) {
      _ScrollExpand(true);
      return true;
    }
    return false;
  }
  // the schema's paging keys move by a row, like ↑ ↓
  if (IsPagingKey(cinfo.page_up_keys, ke)) {
    _ScrollMoveRows(-1, true);
    return true;
  }
  if (IsPagingKey(cinfo.page_down_keys, ke)) {
    _ScrollMoveRows(1, false);
    return true;
  }
  // Ctrl / Alt combinations go to Rime, which collapses the grid
  if (mods & ~ibus::SHIFT_MASK)
    return false;
  const bool shift = (mods & ibus::SHIFT_MASK) != 0;
  const int page_rows = (std::max)(_cand->style().scroll_max_rows, 1);
  switch (ke.keycode) {
    case ibus::Tab:
      _ScrollMoveRows(shift ? -1 : 1, true);
      return true;
    case ibus::Down:
      _ScrollMoveRows(1, false);
      return true;
    case ibus::Up:
      _ScrollMoveRows(-1, true);
      return true;
    case ibus::Page_Down:
      _ScrollMoveRows(page_rows, false);
      return true;
    case ibus::Page_Up:
      _ScrollMoveRows(-page_rows, true);
      return true;
    case ibus::Right:
      _ScrollMoveBy(1);
      return true;
    case ibus::Left:
      _ScrollMoveBy(-1);
      return true;
    case ibus::Escape:
      _ScrollCollapse();
      return true;
  }
  // selection keys pick from the highlighted row
  if (!shift && ke.keycode < 0x80) {
    const size_t key = cinfo.select_keys.find((wchar_t)ke.keycode);
    if (key != std::wstring::npos) {
      const ScrollGrid& grid = _ScrollGrid();
      const int row = grid.RowOf(cinfo.highlighted);
      if (row >= 0 && key < (size_t)grid.rows()[row].count)
        _ScrollSelect(grid.rows()[row].first + key);
      // a selection key past the row's end selects nothing
      return true;
    }
  }
  return false;
}

// `step_down`: a key expanded the grid, and moves on to the next row as it
// does in the grid
void WeaselTSF::_ScrollExpand(bool step_down) {
  const weasel::UIStyle& style = _cand->style();
  // enough for one more row than fits, every candidate taking at least a cell
  const size_t count =
      (size_t)(style.scroll_max_rows + 1) * style.scroll_max_columns;
  m_client.ExpandCandidates(count);
  _ScrollReadResponse();
  if (step_down && _scrollCtx.cinfo.expanded)
    _ScrollMoveRows(1, false);
}

void WeaselTSF::_ScrollCollapse() {
  m_client.ExpandCandidates(0);
  _ScrollReadResponse();
}

// Moving above the first row collapses the grid when `collapse_above_top`;
// from a lower row the move stops at the first row.
void WeaselTSF::_ScrollMoveRows(int delta, bool collapse_above_top) {
  const int highlighted = _scrollCtx.cinfo.highlighted;
  int row = _ScrollGrid().RowOf(highlighted);
  if (row < 0)
    return;
  if (row + delta < 0) {
    if (row == 0 && collapse_above_top) {
      _ScrollCollapse();
      return;
    }
    delta = -row;
  }
  // keep a full window of rows ahead of the highlight
  const int page_rows = (std::max)(_cand->style().scroll_max_rows, 1);
  if (row + delta + page_rows >= (int)_ScrollGrid().rows().size())
    _ScrollFetchMore();
  const ScrollGrid& grid = _ScrollGrid();
  row = grid.RowOf(highlighted);
  if (row < 0)
    return;
  const int last_row = (int)grid.rows().size() - 1;
  const int target_row = (std::min)(row + delta, last_row);
  if (target_row == row)
    return;
  const int target = grid.Neighbor(highlighted, target_row - row);
  if (target >= 0)
    _ScrollHighlight(target);
}

void WeaselTSF::_ScrollMoveBy(int delta) {
  const int target = _scrollCtx.cinfo.highlighted + delta;
  if (target < 0)
    return;
  if (target >= (int)_scrollCtx.cinfo.candies.size() - 1)
    _ScrollFetchMore();
  if (target < (int)_scrollCtx.cinfo.candies.size())
    _ScrollHighlight(target);
}

void WeaselTSF::_ScrollSelect(size_t index) {
  m_client.SelectCandidate(index);
  _ScrollReadResponse();
}

void WeaselTSF::_ScrollHighlight(size_t index) {
  m_client.HighlightCandidate(index);
  _ScrollReadResponse();
}

void WeaselTSF::_ScrollFetchMore() {
  const weasel::CandidateInfo& cinfo = _scrollCtx.cinfo;
  const size_t have = cinfo.candies.size();
  if (cinfo.scroll_end || have >= (size_t)weasel::SCROLL_MAX_CANDIDATES)
    return;
  const weasel::UIStyle& style = _cand->style();
  const size_t more =
      (size_t)(std::max)(style.scroll_max_rows, 1) * style.scroll_max_columns;
  m_client.ExpandCandidates(have + more);
  _ScrollReadResponse();
}

// The edit session that follows a handled key reads the same response again;
// only the candidates are taken from it here.
void WeaselTSF::_ScrollReadResponse() {
  std::wstring commit;
  weasel::Context ctx;
  weasel::Status status;
  weasel::Config config;
  weasel::UIStyle style;
  weasel::ResponseParser parser(&commit, &ctx, &status, &config, &style);
  _scrollResponded = true;
  if (m_client.GetResponseData(std::ref(parser)))
    _ScrollSetContext(ctx);
}

void WeaselTSF::_ScrollSetContext(const weasel::Context& ctx) {
  _scrollCtx = ctx;
  _scrollGridValid = false;
}

const ScrollGrid& WeaselTSF::_ScrollGrid() {
  if (!_scrollGridValid) {
    if (_scrollCtx.cinfo.expanded)
      _cand->BuildScrollGrid(_scrollCtx, _scrollGrid);
    else
      _scrollGrid.Clear();
    _scrollGridValid = true;
  }
  return _scrollGrid;
}
