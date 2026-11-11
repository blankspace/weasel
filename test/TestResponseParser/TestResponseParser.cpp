// TestResponseParser.cpp : Defines the entry point for the console application.
//

#include "stdafx.h"
#include <boost/detail/lightweight_test.hpp>
#include <ResponseParser.h>
#include <KeyEvent.h>
#include <WeaselUtility.h>
#include <boost/archive/text_woarchive.hpp>
#include <sstream>
#include <string>

void test_1() {
  WCHAR resp[] = L"action=noop\n";
  DWORD len = wcslen(resp);
  std::wstring commit;
  weasel::Context ctx;
  weasel::Status status;
  weasel::ResponseParser parser(&commit, &ctx, &status);
  parser(resp, len);
  BOOST_TEST(commit.empty());
  BOOST_TEST(ctx.empty());
}

void test_2() {
  WCHAR resp[] =
      L"action=commit\n"
      L"commit=教這句話上屏=3.14\n";
  DWORD len = wcslen(resp);
  std::wstring commit;
  weasel::Context ctx;
  weasel::Status status;
  ctx.aux.str = L"從前的值";
  weasel::ResponseParser parser(&commit, &ctx, &status);
  parser(resp, len);
  BOOST_TEST(commit == L"教這句話上屏=3.14");
  BOOST_TEST(ctx.preedit.empty());
  BOOST_TEST(ctx.aux.str == L"從前的值");
  BOOST_TEST(ctx.cinfo.candies.empty());
}

void test_3() {
  WCHAR resp[] =
      L"action=ctx\n"
      L"ctx.preedit=寫作串=3.14\n"
      L"ctx.aux=sie'zuoh'chuan=3.14\n";
  DWORD len = wcslen(resp);
  std::wstring commit;
  weasel::Context ctx;
  weasel::Status status;
  weasel::ResponseParser parser(&commit, &ctx, &status);
  parser(resp, len);
  BOOST_TEST(commit.empty());
  BOOST_TEST(ctx.preedit.str == L"寫作串=3.14");
  BOOST_TEST(ctx.preedit.attributes.empty());
  BOOST_TEST(ctx.aux.str == L"sie'zuoh'chuan=3.14");
}

void test_4() {
  WCHAR resp[] =
      L"action=commit,ctx\n"
      L"ctx.preedit=候選乙=3.14\n"
      L"ctx.preedit.cursor=0,3\n"
      L"ctx.cand.length=2\n"
      L"ctx.cand.0=候選甲\n"
      L"ctx.cand.1=候選乙\n"
      L"ctx.cand.cursor=1\n"
      L"ctx.cand.page=0/1\n";
  DWORD len = wcslen(resp);
  std::wstring commit;
  weasel::Context ctx;
  weasel::Status status;
  weasel::ResponseParser parser(&commit, &ctx, &status);
  parser(resp, len);
  BOOST_TEST(commit.empty());
  BOOST_TEST(ctx.preedit.str == L"候選乙=3.14");
  BOOST_ASSERT(1 == ctx.preedit.attributes.size());
  weasel::TextAttribute attr0 = ctx.preedit.attributes[0];
  BOOST_TEST_EQ(weasel::HIGHLIGHTED, attr0.type);
  BOOST_TEST_EQ(0, attr0.range.start);
  BOOST_TEST_EQ(3, attr0.range.end);
  BOOST_TEST(ctx.aux.empty());
  weasel::CandidateInfo& c = ctx.cinfo;
  BOOST_ASSERT(2 == c.candies.size());
  BOOST_TEST(c.candies[0].str == L"候選甲");
  BOOST_TEST(c.candies[1].str == L"候選乙");
  BOOST_TEST_EQ(1, c.highlighted);
  BOOST_TEST_EQ(0, c.currentPage);
  BOOST_TEST_EQ(1, c.totalPages);
}

void test_5() {
  // expanded candidate info round trip, serialized like the server does
  weasel::CandidateInfo src;
  src.expanded = true;
  src.scroll_end = true;
  src.select_keys = L"asd";
  src.page_up_keys = {(UINT32)weasel::KeyEvent('-', 0),
                      (UINT32)weasel::KeyEvent(ibus::Tab, ibus::SHIFT_MASK)};
  src.page_down_keys = {(UINT32)weasel::KeyEvent('=', 0)};
  src.currentPage = 2;
  src.totalPages = 0;
  src.is_last_page = true;
  src.highlighted = 7;
  src.candies = {weasel::Text(L"候選甲"), weasel::Text(L"a\nb=c"),
                 weasel::Text(L"third")};
  src.comments = {weasel::Text(L""), weasel::Text(L"note\tx"),
                  weasel::Text(L"\\")};
  src.labels = {weasel::Text(L"a"), weasel::Text(L"s"), weasel::Text(L"d")};

  weasel::CandidateInfo wire = src;
  for (auto& t : wire.candies)
    t.str = escape_string(t.str);
  for (auto& t : wire.comments)
    t.str = escape_string(t.str);
  for (auto& t : wire.labels)
    t.str = escape_string(t.str);
  wire.select_keys = escape_string(wire.select_keys);
  std::wstringstream ss;
  {
    boost::archive::text_woarchive oa(ss);
    oa << wire;
  }
  std::wstring resp = L"action=ctx\nctx.cand=" + ss.str() + L"\n";

  std::wstring commit;
  weasel::Context ctx;
  weasel::Status status;
  weasel::ResponseParser parser(&commit, &ctx, &status);
  parser(resp.data(), (UINT)resp.size());
  const weasel::CandidateInfo& c = ctx.cinfo;
  BOOST_TEST(c.expanded);
  BOOST_TEST(c.scroll_end);
  BOOST_TEST(c.select_keys == L"asd");
  BOOST_TEST(c.page_up_keys == src.page_up_keys);
  BOOST_TEST(c.page_down_keys == src.page_down_keys);
  BOOST_TEST_EQ(2, c.currentPage);
  BOOST_TEST(c.is_last_page);
  BOOST_TEST_EQ(7, c.highlighted);
  BOOST_ASSERT(3 == c.candies.size());
  BOOST_ASSERT(3 == c.comments.size());
  BOOST_ASSERT(3 == c.labels.size());
  for (size_t i = 0; i < 3; ++i) {
    BOOST_TEST(c.candies[i].str == src.candies[i].str);
    BOOST_TEST(c.comments[i].str == src.comments[i].str);
    BOOST_TEST(c.labels[i].str == src.labels[i].str);
  }
  BOOST_TEST(c == src);
}

void test_6() {
  // scroll mode style fields round trip
  weasel::UIStyle src;
  src.scroll_mode = true;
  src.scroll_unit_width = 80;
  src.scroll_max_columns = 5;
  src.scroll_max_rows = 4;
  std::wstringstream ss;
  {
    boost::archive::text_woarchive oa(ss);
    oa << src;
  }
  std::wstring resp = L"action=style\nstyle=" + ss.str() + L"\n";

  std::wstring commit;
  weasel::UIStyle dst;
  weasel::ResponseParser parser(&commit, 0, 0, 0, &dst);
  parser(resp.data(), (UINT)resp.size());
  BOOST_TEST(dst.scroll_mode);
  BOOST_TEST_EQ(80, dst.scroll_unit_width);
  BOOST_TEST_EQ(5, dst.scroll_max_columns);
  BOOST_TEST_EQ(4, dst.scroll_max_rows);
}

int _tmain(int argc, _TCHAR* argv[]) {
  test_1();
  test_2();
  test_3();
  test_4();
  test_5();
  test_6();

  system("pause");
  return boost::report_errors();
}
