/*
  Unit tests for src/core/encoding.cpp: encoding and line ending detection, decoding, encoding and
  the ANSI code page check. Plain C++ with no test framework, and no windows: each failed check
  prints its location and the program exits with a non-zero status.
*/

#include "core/encoding.h"
#include <cstdio>
#include <initializer_list>
#include <string>
#include <vector>

static int g_checks = 0;
static int g_failures = 0;

#define CHECK(condition)                                                                   \
    do                                                                                     \
    {                                                                                      \
        ++g_checks;                                                                        \
        if (!(condition))                                                                  \
        {                                                                                  \
            ++g_failures;                                                                  \
            std::printf("%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition);    \
        }                                                                                  \
    } while (0)

static std::vector<BYTE> Bytes(std::initializer_list<int> values)
{
    std::vector<BYTE> result;
    for (int value : values)
        result.push_back(static_cast<BYTE>(value));
    return result;
}

static std::vector<BYTE> Bytes(const char *text)
{
    std::vector<BYTE> result;
    for (const char *p = text; *p; ++p)
        result.push_back(static_cast<BYTE>(*p));
    return result;
}

static const Encoding kEncodings[] = {Encoding::UTF8, Encoding::UTF8BOM, Encoding::UTF16LE, Encoding::UTF16BE,
                                      Encoding::ANSI};
static const LineEnding kLineEndings[] = {LineEnding::CRLF, LineEnding::LF, LineEnding::CR};

static const wchar_t *Break(LineEnding le)
{
    switch (le)
    {
    case LineEnding::CRLF:
        return L"\r\n";
    case LineEnding::LF:
        return L"\n";
    case LineEnding::CR:
        return L"\r";
    }
    return L"";
}

static void TestBomDetection()
{
    CHECK(DetectEncoding(Bytes({0xEF, 0xBB, 0xBF, 'a'})).first == Encoding::UTF8BOM);
    CHECK(DetectEncoding(Bytes({0xEF, 0xBB, 0xBF})).first == Encoding::UTF8BOM);
    CHECK(DetectEncoding(Bytes({0xFF, 0xFE, 'a', 0})).first == Encoding::UTF16LE);
    CHECK(DetectEncoding(Bytes({0xFF, 0xFE})).first == Encoding::UTF16LE);
    CHECK(DetectEncoding(Bytes({0xFE, 0xFF, 0, 'a'})).first == Encoding::UTF16BE);
    CHECK(DetectEncoding(Bytes({0xFE, 0xFF})).first == Encoding::UTF16BE);
    CHECK(DetectEncoding(Bytes("plain ascii")).first == Encoding::UTF8);
    CHECK(DetectEncoding(Bytes({0xC3, 0xA9})).first == Encoding::UTF8); // "é" in UTF-8, no BOM
    CHECK(DetectEncoding(std::vector<BYTE>()).first == Encoding::UTF8);
}

static void TestInvalidUtf8IsAnsi()
{
    CHECK(DetectEncoding(Bytes({'c', 'a', 'f', 0xE9})).first == Encoding::ANSI); // "café" in Windows-1252
    CHECK(DetectEncoding(Bytes({0xC3})).first == Encoding::ANSI);                // truncated sequence
    CHECK(DetectEncoding(Bytes({0xC0, 0xAF})).first == Encoding::ANSI);          // overlong encoding
    CHECK(DetectEncoding(Bytes({'a', 0xFF, 'b'})).first == Encoding::ANSI);
}

static void TestLineEndingDetection()
{
    CHECK(DetectEncoding(Bytes("a\r\nb\r\n")).second == LineEnding::CRLF);
    CHECK(DetectEncoding(Bytes("a\nb\n")).second == LineEnding::LF);
    CHECK(DetectEncoding(Bytes("a\rb\r")).second == LineEnding::CR);
    CHECK(DetectEncoding(Bytes("no line break")).second == LineEnding::CRLF);
    CHECK(DetectEncoding(std::vector<BYTE>()).second == LineEnding::CRLF);
    CHECK(DetectEncoding(Bytes("a\r")).second == LineEnding::CR);
    // The first line break decides.
    CHECK(DetectEncoding(Bytes("a\nb\r\n")).second == LineEnding::LF);
    CHECK(DetectEncoding(Bytes("a\r\nb\n")).second == LineEnding::CRLF);
    // UTF-16 is read in code units.
    CHECK(DetectEncoding(Bytes({0xFF, 0xFE, 'a', 0, '\r', 0, '\n', 0})).second == LineEnding::CRLF);
    CHECK(DetectEncoding(Bytes({0xFF, 0xFE, 'a', 0, '\n', 0})).second == LineEnding::LF);
    CHECK(DetectEncoding(Bytes({0xFF, 0xFE, 'a', 0, '\r', 0, 'b', 0})).second == LineEnding::CR);
    CHECK(DetectEncoding(Bytes({0xFE, 0xFF, 0, 'a', 0, '\r', 0, '\n'})).second == LineEnding::CRLF);
    CHECK(DetectEncoding(Bytes({0xFE, 0xFF, 0, '\n'})).second == LineEnding::LF);
    CHECK(DetectEncoding(Bytes({0xFE, 0xFF, 0, '\r'})).second == LineEnding::CR);
    CHECK(DetectEncoding(Bytes({0xFF, 0xFE, 0x0D, 0x0A})).second == LineEnding::CRLF); // U+0A0D, not a break
}

static void TestRoundTrips()
{
    const bool ansiIs1252 = GetACP() == 1252;
    for (Encoding enc : kEncodings)
    {
        for (LineEnding le : kLineEndings)
        {
            std::wstring text;
            if (enc == Encoding::ANSI)
                text = ansiIs1252 ? L"Caf\u00E9 au lait" : L"Plain text";
            else
                text = L"Hello, w\u00F6rld \u20AC \u4E2D\u6587 \U0001F600";
            text += Break(le);
            text += L"second line";
            text += Break(le);

            const std::vector<BYTE> bytes = EncodeText(text, enc, le);
            const auto detected = DetectEncoding(bytes);
            if (enc != Encoding::ANSI)
                CHECK(detected.first == enc);
            CHECK(detected.second == le);
            CHECK(DecodeText(bytes, enc) == text);
        }
        CHECK(EncodeText(L"", enc, LineEnding::CRLF).size() ==
              (enc == Encoding::UTF8BOM ? 3u : (enc == Encoding::UTF16LE || enc == Encoding::UTF16BE) ? 2u : 0u));
        CHECK(DecodeText(EncodeText(L"", enc, LineEnding::LF), enc).empty());
    }
    // Byte order marks and byte order.
    CHECK(EncodeText(L"A", Encoding::UTF8BOM, LineEnding::CRLF) == Bytes({0xEF, 0xBB, 0xBF, 'A'}));
    CHECK(EncodeText(L"A", Encoding::UTF16LE, LineEnding::CRLF) == Bytes({0xFF, 0xFE, 'A', 0}));
    CHECK(EncodeText(L"A", Encoding::UTF16BE, LineEnding::CRLF) == Bytes({0xFE, 0xFF, 0, 'A'}));
    CHECK(EncodeText(L"A", Encoding::UTF8, LineEnding::CRLF) == Bytes("A"));
    CHECK(EncodeText(L"A", Encoding::ANSI, LineEnding::CRLF) == Bytes("A"));
}

static void TestMixedLineEndings()
{
    const std::wstring mixed = L"a\r\nb\nc\rd\r\r\ne\n\rf";
    CHECK(EncodeText(mixed, Encoding::UTF8, LineEnding::CRLF) == Bytes("a\r\nb\r\nc\r\nd\r\n\r\ne\r\n\r\nf"));
    CHECK(EncodeText(mixed, Encoding::UTF8, LineEnding::LF) == Bytes("a\nb\nc\nd\n\ne\n\nf"));
    CHECK(EncodeText(mixed, Encoding::UTF8, LineEnding::CR) == Bytes("a\rb\rc\rd\r\re\r\rf"));
    CHECK(EncodeText(L"x\n", Encoding::UTF16LE, LineEnding::CRLF) == Bytes({0xFF, 0xFE, 'x', 0, '\r', 0, '\n', 0}));
    CHECK(EncodeText(L"x\r\n", Encoding::UTF16BE, LineEnding::LF) == Bytes({0xFE, 0xFF, 0, 'x', 0, '\n'}));
    for (Encoding enc : kEncodings)
    {
        for (LineEnding le : kLineEndings)
        {
            const std::wstring b = Break(le);
            const std::wstring expected = L"a" + b + L"b" + b + L"c" + b + L"d" + b + b + L"e" + b + b + L"f";
            CHECK(DecodeText(EncodeText(mixed, enc, le), enc) == expected);
        }
    }
}

static void TestUtf16OddTrailingByte()
{
    CHECK(DecodeText(Bytes({0xFF, 0xFE, 'a', 0, 'b', 0, 'c'}), Encoding::UTF16LE) == L"ab");
    CHECK(DecodeText(Bytes({0xFE, 0xFF, 0, 'a', 0, 'b', 0}), Encoding::UTF16BE) == L"ab");
    CHECK(DecodeText(Bytes({0xFF, 0xFE, 'a'}), Encoding::UTF16LE).empty());
    CHECK(DecodeText(Bytes({0xFE, 0xFF, 0}), Encoding::UTF16BE).empty());
    CHECK(DetectEncoding(Bytes({0xFF, 0xFE, 'a', 0, '\n'})).second == LineEnding::CRLF); // half a unit is no break
    // Data too short for its byte order mark decodes to nothing instead of reading past the end.
    CHECK(DecodeText(Bytes({0xFF}), Encoding::UTF16LE).empty());
    CHECK(DecodeText(Bytes({0xEF, 0xBB}), Encoding::UTF8BOM).empty());
    CHECK(DecodeText(std::vector<BYTE>(), Encoding::UTF8).empty());
}

static void TestEmbeddedNuls()
{
    CHECK(DetectEncoding(Bytes({'a', 0, 'b'})).first == Encoding::UTF8);
    CHECK(DecodeText(Bytes({'a', 0, 'b'}), Encoding::UTF8) == L"a b");
    CHECK(DecodeText(Bytes({0xEF, 0xBB, 0xBF, 0, 'x', 0}), Encoding::UTF8BOM) == L" x ");
    CHECK(DecodeText(Bytes({'a', 0, 'b'}), Encoding::ANSI) == L"a b");
    CHECK(DecodeText(Bytes({0xFF, 0xFE, 'a', 0, 0, 0, 'b', 0}), Encoding::UTF16LE) == L"a b");
    CHECK(DecodeText(Bytes({0xFE, 0xFF, 0, 'a', 0, 0, 0, 'b'}), Encoding::UTF16BE) == L"a b");
}

static void TestFitsAnsiCodePage()
{
    CHECK(FitsAnsiCodePage(L""));
    CHECK(FitsAnsiCodePage(L"Plain ASCII text, 0123456789 !?\r\n\t"));

    // Characters outside the code page depend on this machine's ANSI code page.
    const UINT acp = GetACP();
    const bool singleByteWindows = acp == 874 || (acp >= 1250 && acp <= 1258);
    const bool doubleByteWindows = acp == 932 || acp == 936 || acp == 949 || acp == 950;
    if (singleByteWindows || doubleByteWindows)
    {
        CHECK(!FitsAnsiCodePage(L"\U0001F600"));         // an emoji is in no ANSI code page
        CHECK(!FitsAnsiCodePage(L"ascii \U0001F600 ascii"));
        if (singleByteWindows)
            CHECK(!FitsAnsiCodePage(L"\u4E2D"));         // a CJK character is in no single-byte code page
        if (acp == 1252)
        {
            CHECK(FitsAnsiCodePage(L"caf\u00E9 \u20AC"));
            CHECK(!FitsAnsiCodePage(L"\u0100"));          // best fit would turn it into "A"
        }
    }
    else
    {
        std::printf("  skipped characters outside the code page: ANSI code page %u\n", acp);
    }
}

int main()
{
    struct Test
    {
        const char *name;
        void (*run)();
    };
    const Test tests[] = {
        {"BOM detection", TestBomDetection},
        {"invalid UTF-8 is ANSI", TestInvalidUtf8IsAnsi},
        {"line ending detection", TestLineEndingDetection},
        {"round trips", TestRoundTrips},
        {"mixed line endings", TestMixedLineEndings},
        {"UTF-16 odd trailing byte", TestUtf16OddTrailingByte},
        {"embedded NULs", TestEmbeddedNuls},
        {"FitsAnsiCodePage", TestFitsAnsiCodePage},
    };
    for (const Test &test : tests)
    {
        const int failuresBefore = g_failures;
        std::printf("%s\n", test.name);
        test.run();
        if (g_failures != failuresBefore)
            std::printf("  FAILED\n");
    }
    std::printf("%d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
