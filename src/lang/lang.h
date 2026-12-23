#pragma once

#include <initializer_list>
#include <string>

// Strings named ...Format are templates: %1, %2 and so on stand for the values filled in by
// FormatLang, in any order, and %% is a literal percent sign. Strings named filter... are file
// dialog filters: description and pattern pairs, each ended by \0, with one more \0 at the end.

struct LangStrings
{
    std::wstring appName;
    std::wstring untitled;
    std::wstring titleFormat;
    std::wstring dialogTitleFormat;

    std::wstring menuFile;
    std::wstring menuNew;
    std::wstring menuOpen;
    std::wstring menuSave;
    std::wstring menuSaveAs;
    std::wstring menuPrint;
    std::wstring menuPageSetup;
    std::wstring menuExit;
    std::wstring menuRecentFiles;
    std::wstring menuRecoverDraft;

    std::wstring menuEdit;
    std::wstring menuUndo;
    std::wstring menuRedo;
    std::wstring menuCut;
    std::wstring menuCopy;
    std::wstring menuPaste;
    std::wstring menuDelete;
    std::wstring menuFind;
    std::wstring menuFindNext;
    std::wstring menuFindPrev;
    std::wstring menuReplace;
    std::wstring menuGoTo;
    std::wstring menuSelectAll;
    std::wstring menuTimeDate;

    std::wstring menuFormat;
    std::wstring menuWordWrap;
    std::wstring menuFont;

    std::wstring menuView;
    std::wstring menuZoomIn;
    std::wstring menuZoomOut;
    std::wstring menuZoomDefault;
    std::wstring menuStatusBar;
    std::wstring menuDarkMode;
    std::wstring menuBackground;
    std::wstring menuBgSelect;
    std::wstring menuBgClear;
    std::wstring menuBgOpacity;
    std::wstring menuBgPosition;
    std::wstring menuBgPosTopLeft;
    std::wstring menuBgPosTopCenter;
    std::wstring menuBgPosTopRight;
    std::wstring menuBgPosCenterLeft;
    std::wstring menuBgPosCenter;
    std::wstring menuBgPosCenterRight;
    std::wstring menuBgPosBottomLeft;
    std::wstring menuBgPosBottomCenter;
    std::wstring menuBgPosBottomRight;
    std::wstring menuBgPosTile;
    std::wstring menuBgPosStretch;
    std::wstring menuBgPosFit;
    std::wstring menuBgPosFill;
    std::wstring menuTransparency;
    std::wstring menuAlwaysOnTop;
    std::wstring menuIcon;
    std::wstring menuIconChange;
    std::wstring menuIconReset;

    std::wstring menuHelp;
    std::wstring menuAbout;
    std::wstring menuCheckUpdates;

    std::wstring dialogFind;
    std::wstring dialogFindReplace;
    std::wstring dialogGoTo;
    std::wstring dialogTransparency;
    std::wstring dialogFindLabel;
    std::wstring dialogReplaceLabel;
    std::wstring dialogFindNext;
    std::wstring dialogReplace;
    std::wstring dialogReplaceAll;
    std::wstring dialogClose;
    std::wstring dialogLineNumber;
    std::wstring dialogOK;
    std::wstring dialogCancel;
    std::wstring dialogOpacityLabel;
    std::wstring dialogBgOpacity;
    std::wstring dialogBgOpacityLabel;
    std::wstring dialogMatchCase;
    std::wstring dialogRecoverDraft;
    std::wstring dialogRecover;

    std::wstring msgCannotFindFormat;
    std::wstring msgLineBeyondTotal;
    std::wstring msgSaveChangesFormat;
    std::wstring msgCannotOpenFile;
    std::wstring msgCannotSaveFile;
    std::wstring msgCannotSaveKeptPreviousFormat;
    std::wstring msgAnsiDataLoss;
    std::wstring msgError;
    std::wstring msgAbout;
    std::wstring msgCannotPrint;
    std::wstring msgCannotLoadIcon;
    std::wstring msgCannotLoadRichEdit;

    std::wstring recoveryEntryFormat;
    std::wstring recoveryEntryClosed;
    std::wstring msgRecoveryDraftInUse;
    std::wstring msgRecoveryDraftUnreadable;
    std::wstring msgRecoveryCannotReopen;
    std::wstring msgRecoverySomeUnreadable;
    std::wstring msgRecoveryNoFolder;
    std::wstring msgRecoveryCannotSetAside;
    std::wstring msgRecoveryCannotRemove;
    std::wstring msgRecoveryNoDrafts;
    std::wstring recoveryShutdownReason;

    std::wstring filterText;
    std::wstring filterImages;
    std::wstring filterIcons;

    std::wstring statusLnColFormat;

    std::wstring encodingUTF8;
    std::wstring encodingUTF8BOM;
    std::wstring encodingUTF16LE;
    std::wstring encodingUTF16BE;
    std::wstring encodingANSI;

    std::wstring lineEndingCRLF;
    std::wstring lineEndingLF;
    std::wstring lineEndingCR;
};

const LangStrings &GetLangStrings();
// Fills in a ...Format template: %1 becomes the first value, %2 the second, and so on up to %9.
std::wstring FormatLang(const std::wstring &format, std::initializer_list<std::wstring> values);
