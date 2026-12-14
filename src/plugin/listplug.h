// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Michal Růžička <ruzicka.mich@gmail.com>

// Total Commander Lister plugin interface (the subset TCCalCardView exports).
//
// The values follow the interface as Total Commander implements it; they
// were checked against Double Commander's wlxplugin.pas, which mirrors
// Ghisler's listplug.h. Note lcp_fitlargeronly = 32 and lcp_center = 64:
// some copies of the header in circulation have them one bit off, where
// 128 is lcp_darkmode.

#ifndef TCCV_LISTPLUG_H
#define TCCV_LISTPLUG_H

#include <windows.h>

// ListLoad / ListLoadNext / ListSendCommand(lc_newparams) flags
#define lcp_wraptext        1
#define lcp_fittowindow     2
#define lcp_ansi            4
#define lcp_ascii           8
#define lcp_variable        12
#define lcp_forceshow       16
#define lcp_fitlargeronly   32
#define lcp_center          64
#define lcp_darkmode        128   // Total Commander runs in dark mode
#define lcp_darkmodenative  256   // ... and the plugin may use native dark controls

// ListSendCommand commands
#define lc_copy         1
#define lc_newparams    2
#define lc_selectall    3
#define lc_setpercent   4

// ListSearchText flags
#define lcs_findfirst   1
#define lcs_matchcase   2
#define lcs_wholewords  4
#define lcs_backwards   8

#define LISTPLUGIN_OK     0
#define LISTPLUGIN_ERROR  1

typedef struct {
    int   size;
    DWORD PluginInterfaceVersionLow;
    DWORD PluginInterfaceVersionHi;
    char  DefaultIniName[MAX_PATH];
} ListDefaultParamStruct;

#ifdef __cplusplus
extern "C" {
#endif

HWND    __stdcall ListLoad(HWND ParentWin, char* FileToLoad, int ShowFlags);
HWND    __stdcall ListLoadW(HWND ParentWin, wchar_t* FileToLoad, int ShowFlags);
int     __stdcall ListLoadNext(HWND ParentWin, HWND ListWin, char* FileToLoad, int ShowFlags);
int     __stdcall ListLoadNextW(HWND ParentWin, HWND ListWin, wchar_t* FileToLoad, int ShowFlags);
void    __stdcall ListCloseWindow(HWND ListWin);
void    __stdcall ListGetDetectString(char* DetectString, int maxlen);
int     __stdcall ListSearchText(HWND ListWin, char* SearchString, int SearchParameter);
int     __stdcall ListSearchTextW(HWND ListWin, wchar_t* SearchString, int SearchParameter);
int     __stdcall ListSendCommand(HWND ListWin, int Command, int Parameter);
int     __stdcall ListPrint(HWND ListWin, char* FileToPrint, char* DefPrinter, int PrintFlags, RECT* Margins);
int     __stdcall ListPrintW(HWND ListWin, wchar_t* FileToPrint, wchar_t* DefPrinter, int PrintFlags, RECT* Margins);
void    __stdcall ListSetDefaultParams(ListDefaultParamStruct* dps);
HBITMAP __stdcall ListGetPreviewBitmap(char* FileToLoad, int width, int height, char* contentbuf, int contentbuflen);
HBITMAP __stdcall ListGetPreviewBitmapW(wchar_t* FileToLoad, int width, int height, char* contentbuf, int contentbuflen);

#ifdef __cplusplus
}
#endif

#endif  // TCCV_LISTPLUG_H
