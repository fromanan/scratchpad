#pragma once

#include "lang.h"

// Each string is assigned by name, so adding or reordering fields in LangStrings can't shift values.
inline LangStrings g_langEN = []
{
    using namespace std::string_literals;
    LangStrings s;
    s.appName = L"Scratchpad";
    s.untitled = L"Untitled";
    // %1 is the document name (with * in front when modified), %2 the app name.
    s.titleFormat = L"%1 - %2";
    // %1 is the app name, %2 the dialog name.
    s.dialogTitleFormat = L"%1 - %2";

    s.menuFile = L"&File";
    s.menuNew = L"&New\tCtrl+N";
    s.menuOpen = L"&Open...\tCtrl+O";
    s.menuSave = L"&Save\tCtrl+S";
    s.menuSaveAs = L"Save &As...\tCtrl+Shift+S";
    s.menuPrint = L"&Print...\tCtrl+P";
    s.menuPageSetup = L"Page Set&up...";
    s.menuExit = L"E&xit";
    s.menuRecentFiles = L"Recent Files";
    s.menuRecoverDraft = L"&Recover Draft...";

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
    s.menuIcon = L"&Icon";
    s.menuIconChange = L"&Change Icon...";
    s.menuIconReset = L"&Reset to Default";

    s.menuHelp = L"&Help";
    s.menuAbout = L"&About Scratchpad";
    s.menuCheckUpdates = L"Check for &Updates";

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
    s.dialogRecoverDraft = L"Recover Draft";
    s.dialogRecover = L"Recover";

    s.msgCannotFindFormat = L"Cannot find \"%1\"";
    s.msgLineBeyondTotal = L"The line number is beyond the total number of lines.";
    s.msgSaveChangesFormat = L"Do you want to save changes to %1?";
    s.msgCannotOpenFile = L"Cannot open file.";
    s.msgCannotSaveFile = L"Cannot save file.";
    // %1 is msgCannotSaveFile, %2 the path of the copy that holds the file's previous contents.
    s.msgCannotSaveKeptPreviousFormat = L"%1\n\nThe file's previous contents could not be put back. They were kept in:\n%2";
    s.msgAnsiDataLoss = L"This document contains characters that cannot be saved in ANSI. They will be replaced with \"?\".\n\nSave as UTF-8 instead?";
    s.msgError = L"Error";
    s.msgAbout = L"Scratchpad v1.2.0\n\nA fast, lightweight text editor.\n\nBuilt with C++ and Win32 API.\n"; //\nModify by 0x2o.net",

    s.msgCannotPrint = L"The document could not be printed.";
    s.msgCannotLoadIcon = L"Failed to load icon file.";
    s.msgCannotLoadRichEdit = L"Cannot load RichEdit control.\n";

    // One row of Recover Draft: %1 is the date, %2 the time, %3 the document name, %4 recoveryEntryClosed
    // for a draft whose window was closed (empty otherwise). A preview of the text follows the row.
    s.recoveryEntryFormat = L"%1 %2   %3%4";
    s.recoveryEntryClosed = L" (closed)";
    s.msgRecoveryDraftInUse = L"The selected draft is in use.";
    s.msgRecoveryDraftUnreadable = L"The selected draft could not be read. Its file was kept.";
    s.msgRecoveryCannotReopen = L"The selected draft could not be reopened.";
    s.msgRecoverySomeUnreadable = L"Some drafts could not be read. Their files were kept in the recovery folder.";
    s.msgRecoveryNoFolder = L"Could not create the recovery folder. Unsaved changes cannot be backed up automatically.";
    s.msgRecoveryCannotSetAside = L"The draft could not be moved to recovery.";
    s.msgRecoveryCannotRemove = L"The document was saved, but its recovery snapshot could not be removed.";
    s.msgRecoveryNoDrafts = L"No drafts are available to recover.";
    // Shown by Windows beside the window when it holds up signing out or restarting.
    s.recoveryShutdownReason = L"Unsaved changes could not be backed up for recovery.";

    // The "s" suffix keeps the embedded \0 separators; c_str() adds the final \0 of the pair.
    s.filterText = L"Text Documents (*.txt)\0*.txt\0All Files (*.*)\0*.*\0"s;
    s.filterImages = L"Image Files (*.png;*.jpg;*.jpeg;*.bmp;*.gif)\0*.png;*.jpg;*.jpeg;*.bmp;*.gif\0All Files (*.*)\0*.*\0"s;
    s.filterIcons = L"Icon Sources (*.ico;*.exe;*.dll;*.icl;*.mun)\0*.ico;*.exe;*.dll;*.icl;*.mun\0Icon Files (*.ico)\0*.ico\0Icon Libraries (*.exe;*.dll;*.icl;*.mun)\0*.exe;*.dll;*.icl;*.mun\0All Files (*.*)\0*.*\0"s;

    // %1 is the line, %2 the column.
    s.statusLnColFormat = L" Ln %1, Col %2 ";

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
