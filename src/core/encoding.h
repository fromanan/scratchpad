/*
   ▄████████  ▄██████▄     ▄████████  ▄█        ▄██████▄   ▄██████▄     ▄███████▄
  ███    ███ ███    ███   ███    ███ ███       ███    ███ ███    ███   ███    ███
  ███    █▀  ███    ███   ███    ███ ███       ███    ███ ███    ███   ███    ███
 ▄███▄▄▄     ███    ███  ▄███▄▄▄▄██▀ ███       ███    ███ ███    ███   ███    ███
▀▀███▀▀▀     ███    ███ ▀▀███▀▀▀▀▀   ███       ███    ███ ███    ███ ▀█████████▀
  ███        ███    ███ ▀███████████ ███       ███    ███ ███    ███   ███
  ███        ███    ███   ███    ███ ███▌    ▄ ███    ███ ███    ███   ███
  ███         ▀██████▀    ███    ███ █████▄▄██  ▀██████▀   ▀██████▀   ▄████▀
                          ███    ███ ▀

  Text encoding detection and conversion (UTF-8, UTF-8 with BOM, UTF-16 LE/BE, ANSI).
  Pure functions with no dependency on windows, globals or language strings.
*/

#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include <utility>
#include "core/types.h"

// Detects the encoding from the byte order mark (or, without one, UTF-8 unless the bytes are not
// valid UTF-8, then ANSI) and the line ending from the first line break (CRLF when there is none).
std::pair<Encoding, LineEnding> DetectEncoding(const std::vector<BYTE> &data);

// Decodes the bytes, skipping the byte order mark. Embedded NULs become spaces, and a trailing odd
// byte of UTF-16 is dropped.
std::wstring DecodeText(const std::vector<BYTE> &data, Encoding enc);

// Encodes the text, writing a byte order mark where the encoding has one, and converts every line
// break (CRLF, LF or CR) to the given line ending.
std::vector<BYTE> EncodeText(const std::wstring &text, Encoding enc, LineEnding le);

// True when every character survives conversion to the ANSI code page, without "?" or best-fit
// substitutes. If the code page cannot report that, assumes it fits.
bool FitsAnsiCodePage(const std::wstring &text);
