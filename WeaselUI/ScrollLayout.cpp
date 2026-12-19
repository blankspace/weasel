#include "ScrollLayout.h"
#include <algorithm>

using namespace weasel;

ScrollLayout::ScrollLayout(const UIStyle& style,
                           const Context& context,
                           const Status& status,
                           an<D2D>& pD2D,
                           int& scroll_top)
    : StandardLayout(style, context, status, pD2D), _scrollTop(scroll_top) {
  // sizes the highlight mark for the panel, which draws it in the highlighted
  // candidate's left padding; unlike the horizontal layout, nothing is
  // reserved for it, so candidates stay put as the highlight moves
  _CalcMarkMetrics(false);
  // every cell reserves the widest label, in the grid labels show on one row
  // only
  _labelWidth = 0;
  int label_height = 0;
  for (const auto& size : _candidateLabelSizes) {
    _labelWidth = (std::max)(_labelWidth, (int)size.cx);
    label_height = (std::max)(label_height, (int)size.cy);
  }
  // reserve comments visible in either highlight state, for the same reason
  _commentVisible =
      cmtFontValid && ((_style.comment_text_color & 0xff000000) ||
                       (_style.hilited_comment_text_color & 0xff000000));
  CSize one_char(0, 0), two_chars(0, 0), one_comment(0, 0);
  if (textFontValid) {
    _pD2D->GetTextSize(L"中", 1, _pD2D->pTextFormat, &one_char);
    _pD2D->GetTextSize(L"中中", 2, _pD2D->pTextFormat, &two_chars);
  }
  if (_commentVisible)
    _pD2D->GetTextSize(L"中", 1, _pD2D->pCommentFormat, &one_comment);
  // row height from the fonts rather than the candidates: the single row and
  // the grid rows match, and a tall glyph in one row does not shift the others
  _rowHeight = MAX(label_height, one_char.cy, one_comment.cy);
  if (_style.scroll_unit_width > 0) {
    const float scale = pD2D ? pD2D->m_dpiScaleLayout : 1.0f;
    _unitWidth = (int)(_style.scroll_unit_width * scale);
  } else {
    // as on macOS, a cell fits a two-character word, spaced as on a single
    // row: single characters and the common two-character words line up in
    // one cell each, three characters take two
    _unitWidth =
        _labelWidth + _style.hilite_spacing + two_chars.cx + _CellGap();
  }
  _unitWidth = (std::max)(_unitWidth, 1);
  const int gap = _CellGap();
  std::vector<int> widths(candidates_count);
  for (int i = 0; i < candidates_count; ++i) {
    int width = _labelWidth + _style.hilite_spacing + _candidateTextSizes[i].cx;
    if (_commentVisible && !comments.at(i).str.empty())
      width += _style.hilite_spacing + _candidateCommentSizes[i].cx;
    // a candidate a little wider than its cells (an emoji in a cell sized for
    // a character) may take some of the gap rather than another cell
    widths[i] = width + gap - _CellOverflow();
  }
  // collapsed: the whole page on one row, however many cells it takes
  const int kOneRow = 1 << 16;
  _grid.Build(widths, _unitWidth,
              _context.cinfo.expanded ? _style.scroll_max_columns : kOneRow);
}

// horizontal room between the candidate rects of adjacent cells, the same as
// between candidates on a single row
int ScrollLayout::_CellGap() const {
  return _style.candidate_spacing;
}

// how far a candidate may run into the gap after its cells
int ScrollLayout::_CellOverflow() const {
  return _CellGap() / 2;
}

// one device pixel at the panel's scale
int ScrollLayout::_Hairline() const {
  const float scale = _pD2D ? _pD2D->m_dpiScaleLayout : 1.0f;
  return (std::max)(1, (int)(scale + 0.5f));
}

int ScrollLayout::GetCandidateLabelIndex(int id) const {
  if (id < 0 || id >= (int)_labelIndex.size())
    return -1;
  return _labelIndex[id];
}

int ScrollLayout::_LayoutCandidate(int i, int x, int y, int limit, bool label) {
  const auto offset_of = [&](int h) {
    if (_style.align_type == UIStyle::ALIGN_CENTER)
      return (_rowHeight - h) / 2;
    if (_style.align_type == UIStyle::ALIGN_BOTTOM)
      return _rowHeight - h;
    return 0;
  };
  int cx = x;
  /* Label: labels describe one page, the rows hold candidates of any page */
  if (label) {
    const auto& size = _candidateLabelSizes[_labelIndex[i]];
    const int ly = y + offset_of(size.cy);
    _candidateLabelRects[i].SetRect(cx, ly, cx + size.cx, ly + size.cy);
  }
  cx += _labelWidth + _style.hilite_spacing;
  /* Text, clipped to `limit`; the panel draws an ellipsis */
  const int text_width = _candidateTextSizes[i].cx;
  const int text_height = _candidateTextSizes[i].cy;
  const int ty = y + offset_of(text_height);
  _candidateTextRects[i].SetRect(cx, ty, (std::min)(cx + text_width, limit),
                                 ty + text_height);
  cx += text_width;
  /* Comment */
  if (_commentVisible && !comments.at(i).str.empty() &&
      cx + _style.hilite_spacing < limit) {
    cx += _style.hilite_spacing;
    const int comment_width = _candidateCommentSizes[i].cx;
    const int comment_height = _candidateCommentSizes[i].cy;
    const int cy = y + offset_of(comment_height);
    _candidateCommentRects[i].SetRect(
        cx, cy, (std::min)(cx + comment_width, limit), cy + comment_height);
    cx += comment_width;
  }
  return cx;
}

// The cells of either state, scrolled to keep the highlighted row visible,
// followed on the first row by the button toggling the states.
void ScrollLayout::_LayoutCells(int left, int top, int& right, int& bottom) {
  const int gap = _CellGap();
  right = left;
  bottom = top + _rowHeight;
  const auto& rows = _grid.rows();
  if (rows.empty())
    return;
  const bool expanded = _context.cinfo.expanded;
  // the same as between wrapped rows of the horizontal layout
  const int pitch = _rowHeight + _style.candidate_spacing;
  const int row_count = (int)rows.size();
  const int max_rows = (std::max)(_style.scroll_max_rows, 1);
  const int hilite_row = (std::max)(_grid.RowOf(id), 0);
  _scrollTop = ScrollGrid::ScrollTop(_scrollTop, hilite_row, max_rows);
  // fill the window instead of leaving empty rows below the last one
  _scrollTop = (std::min)(_scrollTop, (std::max)(row_count - max_rows, 0));
  const int visible_rows = (std::min)(max_rows, row_count - _scrollTop);
  const ScrollRow& hilite = rows[hilite_row];

  int columns = _style.scroll_max_columns;
  for (int i = 0; i < candidates_count; ++i) {
    const ScrollCell& cell = _grid.cells()[i];
    columns = (std::max)(columns, cell.column + cell.span);
    const int visible_row = cell.row - _scrollTop;
    if (visible_row < 0 || visible_row >= visible_rows)
      continue;
    const int x = left + cell.column * _unitWidth;
    const int y = top + visible_row * pitch;
    const int cell_right = left + (cell.column + cell.span) * _unitWidth - gap;
    const int limit = cell_right + _CellOverflow();
    // labels on the highlighted row only
    const int label = i - hilite.first;
    const bool labeled = cell.row == hilite_row && label < (int)labels.size();
    if (labeled)
      _labelIndex[i] = label;
    const int end = _LayoutCandidate(i, x, y, limit, labeled);
    // the highlight covers the cells, and the content if it runs over
    _candidateRects[i].SetRect(
        x, y, (std::max)(cell_right, (std::min)(end, limit)), y + _rowHeight);
  }
  // The toggle button, past the cells on the first row, a divider before it.
  // Its room is kept in both states so the width never changes; it shows
  // while there is more to expand into, and always in the grid to collapse it.
  const int button_left = left + columns * _unitWidth;
  right = button_left + _rowHeight;
  if (expanded || !_context.cinfo.is_last_page) {
    _expandRect.SetRect(button_left, top, right, top + _rowHeight);
    const int inset = _rowHeight / 5;
    _dividerRect.SetRect(button_left - gap / 2, top + inset,
                         button_left - gap / 2 + _Hairline(),
                         top + _rowHeight - inset);
  }
  // separators halfway between the rows, laid out across the whole panel once
  // its width is known
  const int hairline = _Hairline();
  for (int r = 0; r + 1 < visible_rows; ++r)
    _separatorYs.push_back(top + r * pitch + _rowHeight +
                           (_style.candidate_spacing - hairline) / 2);
  bottom = top + (visible_rows - 1) * pitch + _rowHeight;
}

void ScrollLayout::DoLayout() {
  int width = offsetX + real_margin_x, height = offsetY + real_margin_y;
  int w = offsetX + real_margin_x;

  int pgw = 0, pgh = 0;
  _CalcPageIndicator(false, pgw, pgh);

  /* Preedit */
  if (!IsInlinePreedit() && !_context.preedit.str.empty()) {
    _LayoutInlineRect(_preeditSize, false, true, pgw, pgh, w, width, height,
                      _preeditRect);
  }

  /* Auxiliary */
  if (!_context.aux.str.empty()) {
    _LayoutInlineRect(_auxSize, false, false, pgw, pgh, w, width, height,
                      _auxiliaryRect);
  }

  _labelIndex.assign(candidates_count, -1);
  _separatorYs.clear();
  _separators.clear();
  _expandRect.SetRectEmpty();
  _dividerRect.SetRectEmpty();
  for (int i = 0; i < candidates_count; ++i) {
    _candidateRects[i].SetRectEmpty();
    _candidateLabelRects[i].SetRectEmpty();
    _candidateTextRects[i].SetRectEmpty();
    _candidateCommentRects[i].SetRectEmpty();
  }
  if (candidates_count) {
    const int left = offsetX + real_margin_x;
    int right = left, bottom = height;
    _LayoutCells(left, height, right, bottom);
    width = MAX(width, right);
    height = bottom - offsetY;
  } else {
    height -= _style.spacing + offsetY;
    width += _style.hilite_spacing + _style.border;
  }

  width += real_margin_x;
  height += real_margin_y;

  if (candidates_count) {
    width = MAX(width, _style.min_width);
    height = MAX(height, _style.min_height);
  }
  _highlightRect = _candidateRects[id];
  _UpdateStatusIconLayout(&width, &height);
  _contentSize.SetSize(width + offsetX, height + 2 * offsetY);
  _contentRect.SetRect(0, 0, _contentSize.cx, _contentSize.cy);

  // calc page indicator
  if (_pageEnabled && candidates_count && !_style.inline_preedit) {
    int _prex = _contentSize.cx - offsetX - real_margin_x +
                _style.hilite_padding_x - pgw;
    int _prey =
        (_preeditRect.top + _preeditRect.bottom) / 2 - _pagePrevSize.cy / 2;
    _prePageRect.SetRect(_prex, _prey, _prex + _pagePrevSize.cx,
                         _prey + _pagePrevSize.cy);
    _nextPageRect.SetRect(
        _prePageRect.right + _style.hilite_spacing, _prey,
        _prePageRect.right + _style.hilite_spacing + _pageNextSize.cx,
        _prey + _pageNextSize.cy);
    if (ShouldDisplayStatusIcon()) {
      _prePageRect.OffsetRect(-STATUS_ICON_SIZE, 0);
      _nextPageRect.OffsetRect(-STATUS_ICON_SIZE, 0);
    }
  }

  CopyRect(_bgRect, _contentRect);
  _bgRect.DeflateRect(offsetX + 1, offsetY + 1);
  // for the preedit highlight; the horizontal layout's rules for candidates
  // do not fit a grid, so candidates keep all corners rounded
  _PrepareRoundInfo();
  for (int i = 0; i < candidates_count; ++i)
    _roundInfo[i] = IsToRoundStruct();

  _PrecomputePreeditRects(_preeditRect, _context.preedit, _preeditBeforeRect,
                          _preeditHiliteRect, _preeditAfterRect);
  _PrecomputePreeditRects(_auxiliaryRect, _context.aux, _auxBeforeRect,
                          _auxHiliteRect, _auxAfterRect);

  _contentRect.DeflateRect(offsetX, offsetY);

  // edge to edge of the background, inside its border
  for (const int y : _separatorYs)
    _separators.emplace_back(_contentRect.left + _style.border, y,
                             _contentRect.right - _style.border,
                             y + _Hairline());
}
