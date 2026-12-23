#pragma once

#include "lang.h"

// Each string is assigned by name, so adding or reordering fields in LangStrings can't shift values.
inline LangStrings g_langEN = []
{
    LangStrings s;
    s.appName = L"Notepad";
    s.untitled = L"Untitled";

    s.menuFile = L"&File";
    s.menuNew = L"&New\tCtrl+N";
    s.menuOpen = L"&Open...\tCtrl+O";
    s.menuSave = L"&Save\tCtrl+S";
    s.menuSaveAs = L"Save &As...\tCtrl+Shift+S";
    s.menuPrint = L"&Print...\tCtrl+P";
    s.menuPageSetup = L"Page Set&up...";
    s.menuExit = L"E&xit";
    s.menuRecentFiles = L"Recent Files";

    s.menuEdit = L"&Edit";
    s.menuUndo = L"&Undo\tCtrl+Z";
    s.menuRedo = L"&Redo\tCtrl+Y";
    s.menuCut = L"Cu&t\tCtrl+X";
    s.menuCopy = L"&Copy\tCtrl+C";
    s.menuPaste = L"&Paste\tCtrl+V";
    s.menuDelete = L"De&lete\tDel";
    s.menuFind = L"&Find...\tCtrl+F";
    s.menuFindNext = L"Find &Next\tF3";
    s.menuFindPrev = L"Find Pre&vious\tShift+F3";
    s.menuReplace = L"&Replace...\tCtrl+H";
    s.menuGoTo = L"&Go To...\tCtrl+G";
    s.menuSelectAll = L"Select &All\tCtrl+A";
    s.menuTimeDate = L"Time/&Date\tF5";

    s.menuFormat = L"F&ormat";
    s.menuWordWrap = L"&Word Wrap";
    s.menuFont = L"&Font...";

    s.menuView = L"&View";
    s.menuZoomIn = L"Zoom &In\tCtrl+Plus";
    s.menuZoomOut = L"Zoom &Out\tCtrl+Minus";
    s.menuZoomDefault = L"&Restore Default Zoom\tCtrl+0";
    s.menuStatusBar = L"&Status Bar";
    s.menuDarkMode = L"&Dark Mode";
    s.menuBackground = L"&Background";
    s.menuBgSelect = L"&Select Image...";
    s.menuBgClear = L"&Clear Background";
    s.menuBgOpacity = L"&Opacity...";
    s.menuBgPosition = L"&Position";
    s.menuBgPosTopLeft = L"Top Left";
    s.menuBgPosTopCenter = L"Top Center";
    s.menuBgPosTopRight = L"Top Right";
    s.menuBgPosCenterLeft = L"Center Left";
    s.menuBgPosCenter = L"Center";
    s.menuBgPosCenterRight = L"Center Right";
    s.menuBgPosBottomLeft = L"Bottom Left";
    s.menuBgPosBottomCenter = L"Bottom Center";
    s.menuBgPosBottomRight = L"Bottom Right";
    s.menuBgPosTile = L"Tile";
    s.menuBgPosStretch = L"Stretch";
    s.menuBgPosFit = L"Fit";
    s.menuBgPosFill = L"Fill";
    s.menuTransparency = L"Window &Transparency...";
    s.menuAlwaysOnTop = L"Always on &Top";

    s.menuHelp = L"&Help";
    s.menuAbout = L"&About Notepad";
    s.menuCheckUpdates = L"&Check for Updates";

    s.dialogFind = L"Find";
    s.dialogFindReplace = L"Find and Replace";
    s.dialogGoTo = L"Go To Line";
    s.dialogTransparency = L"Window Transparency";
    s.dialogFindLabel = L"Find:";
    s.dialogReplaceLabel = L"Replace:";
    s.dialogFindNext = L"Find Next";
    s.dialogReplace = L"Replace";
    s.dialogReplaceAll = L"Replace All";
    s.dialogClose = L"Close";
    s.dialogLineNumber = L"Line number:";
    s.dialogOK = L"OK";
    s.dialogCancel = L"Cancel";
    s.dialogOpacityLabel = L"Opacity (10-100%):";
    s.dialogBgOpacity = L"Background Opacity";
    s.dialogBgOpacityLabel = L"Opacity (0-100%):";
    s.dialogMatchCase = L"Match &case";

    s.msgCannotFind = L"Cannot find \"";
    s.msgCannotFindSuffix = L"\"";
    s.msgLineBeyondTotal = L"The line number is beyond the total number of lines.";
    s.msgSaveChanges = L"Do you want to save changes to ";
    s.msgCannotOpenFile = L"Cannot open file.";
    s.msgCannotSaveFile = L"Cannot save file.";
    s.msgAnsiDataLoss = L"This document contains characters that cannot be saved in ANSI. They will be replaced with \"?\".\n\nSave as UTF-8 instead?";
    s.msgError = L"Error";
    s.msgAbout = L"Legacy Notepad v1.2.0\n\nA fast, lightweight text editor.\n\nBuilt with C++ and Win32 API.\n"; //\nModify by 0x2o.net",

    s.statusLn = L" Ln ";
    s.statusCol = L", Col ";

    s.encodingUTF8 = L"UTF-8";
    s.encodingUTF8BOM = L"UTF-8 with BOM";
    s.encodingUTF16LE = L"UTF-16 LE";
    s.encodingUTF16BE = L"UTF-16 BE";
    s.encodingANSI = L"ANSI";

    s.lineEndingCRLF = L"Windows (CRLF)";
    s.lineEndingLF = L"Unix (LF)";
    s.lineEndingCR = L"Macintosh (CR)";
    return s;
}();
