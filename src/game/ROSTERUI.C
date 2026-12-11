// Declared ahead of the headers, which declare it again: without it, UpdateRosterButtons and UpdateRosterControls move.
#include "ROSTERUI.H"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern IpxHostNode *g_pIpxHostHead;
extern BYTE g_bHaveIpxHosts;
extern RosterNode *g_pSelectedRosterNode;
extern RosterNode *g_pRosterHead;
extern int g_nRosterHostFindMode;
extern IpxHostRecord g_CurrentIpxHostEdit;
extern HWND g_hRosterListView;
extern char g_szEmpty[];

// ProcessRosterEntry @ 0x00416690 -- __fastcall(ECX = received 0x39-byte packet).
// Identity is the complete 16-byte address. A status-3 packet removes an existing
// entry and is never inserted; other updates preserve the list link pNext.
// FUNCTION: ROADRASH 0x00416690
void __fastcall ProcessRosterEntry(const RosterPacket *pPacket)
{
    RosterNode *pNode;
    RosterNode *pPrevious = 0;
    LV_ITEM item;
    LV_FINDINFO find;

    pNode = g_pRosterHead;
    while (pNode) {
        if (!memcmp(pNode->packet.abAddress, pPacket->abAddress, sizeof(pPacket->abAddress))) {
            memcpy(&pNode->packet, pPacket, sizeof(RosterPacket));
            find.flags = LVFI_PARAM;
            find.lParam = (LPARAM)pNode;
            item.iItem = SendMessage(g_hRosterListView, LVM_FINDITEM, (WPARAM)-1, (LPARAM)&find);
            if (item.iItem == -1) return;
            if (pPacket->bStatus == 3) {
                SendMessage(g_hRosterListView, LVM_DELETEITEM, item.iItem, 0);
                RemoveRosterNode(pNode, pPrevious);
                return;
            }
            item.pszText = pNode->packet.szName;
            item.mask = LVIF_TEXT;
            item.iSubItem = 0;
            SendMessage(g_hRosterListView, LVM_SETITEM, 0, (LPARAM)&item);
            SendMessage(g_hRosterListView, LVM_REDRAWITEMS, item.iItem, item.iItem);
            return;
        }
        pPrevious = pNode;
        pNode = pNode->pNext;
    }
    if (pPacket->bStatus != 3) {
        item.lParam = (LPARAM)CreateRosterNode(pPacket);
        item.iSubItem = 0;
        item.iItem = 0;
        item.pszText = ((RosterNode *)item.lParam)->packet.szName;
        item.mask = LVIF_TEXT | LVIF_PARAM;
        SendMessage(g_hRosterListView, LVM_INSERTITEM, 0, (LPARAM)&item);
    }
}

// CreateRosterNode @ 0x004167c0 -- __fastcall(ECX = packet); EAX returns the allocation.
// FUNCTION: ROADRASH 0x004167c0
RosterNode *__fastcall CreateRosterNode(const RosterPacket *pPacket)
{
    RosterNode *pNode = malloc(sizeof(RosterNode));

    if (pNode) {
        memcpy(&pNode->packet, pPacket, sizeof(RosterPacket));
        pNode->pNext = g_pRosterHead;
        g_pRosterHead = pNode;
    }
    return pNode;
}

// RemoveRosterNode @ 0x004167f0 -- __fastcall(ECX = node, EDX = previous or zero).
// FUNCTION: ROADRASH 0x004167f0
void __fastcall RemoveRosterNode(RosterNode *pNode, RosterNode *pPrevious)
{
    if (pPrevious) pPrevious->pNext = pNode->pNext;
    else g_pRosterHead = pNode->pNext;
    free(pNode);
}

// RosterDialogProc @ 0x00416820 -- __stdcall(HWND, UINT, WPARAM, LPARAM), RET 16.
// The command handler's result is discarded, unlike initialization/notification.
// FUNCTION: ROADRASH 0x00416820
#if defined(_WIN64)
INT_PTR CALLBACK RosterDialogProc(HWND hWnd, UINT nMessage, WPARAM wParam, LPARAM lParam)
#else
BOOL CALLBACK RosterDialogProc(HWND hWnd, UINT nMessage, WPARAM wParam, LPARAM lParam)
#endif
{
    switch (nMessage) {
    case WM_NOTIFY: return HandleRosterNotify(hWnd, wParam, (NMHDR *)lParam);
    case WM_INITDIALOG: return InitRosterDialog(hWnd, wParam, lParam);
    case WM_COMMAND: HandleRosterCommand(hWnd, LOWORD(wParam), lParam, HIWORD(wParam));
    }
    return 0;
}

// InitRosterDialog @ 0x00416890 -- __fastcall(ECX = HWND, EDX = unused WPARAM).
// Transport is a stack argument, RET 4. The timer belongs to the ListView child.
// FUNCTION: ROADRASH 0x00416890
BOOL __fastcall InitRosterDialog(HWND hWnd, WPARAM wParam, int nTransport)
{
    g_pSelectedRosterNode = 0;
    g_hRosterListView = CreateRosterListView(hWnd, nTransport);
    if (nTransport == ROSTER_IPX) UpdateRosterButtons(hWnd, g_nRosterHostFindMode ? g_nRosterHostFindMode : ROSTER_DISCOVER);
    LoadIpxHosts(hWnd);
#if defined(_WIN64)
    SetTimer(g_hRosterListView, 0, 500, RosterTimerCallback);
#else
    SetTimer(g_hRosterListView, 0, 500, (TIMERPROC)RosterTimerCallback);
#endif
    SetFocus(g_hRosterListView);
    return 0;
}

// The registry names and address format are pooled literals at their readers.
// ROSTERUI.H retains the declarations because its compiler context is shared.
// LoadIpxHosts' four contiguous DWORD size slots are key, name, network and node.
enum { IPX_SIZE_KEY, IPX_SIZE_NAME, IPX_SIZE_NETWORK, IPX_SIZE_NODE, IPX_SIZE_COUNT };

// LoadIpxHosts @ 0x00416910 -- __fastcall(ECX = dialog).
// The reconnect query reads only its 16-byte registry key, not the whole record.
// Each enumerated host record is 0x68 bytes, followed by a separate list link.
// FUNCTION: ROADRASH 0x00416910
void __fastcall LoadIpxHosts(HWND hWnd)
{
    HKEY hGame, hHosts, hEntry;
    DWORD dwIndex, adwFieldSizes[IPX_SIZE_COUNT];
    char szKey[16];
    LRESULT nIndex;

    if (!RegOpenKeyEx(HKEY_LOCAL_MACHINE, "SOFTWARE\\Electronic Arts\\RoadRash 95", 0, KEY_ALL_ACCESS, &hGame)) {
        {
            DWORD dwReconnectSize = 16;
            RegQueryValueEx(hGame, "Reconnect", 0, 0, (BYTE *)&g_CurrentIpxHostEdit, &dwReconnectSize);
        }
        if (!RegCreateKeyEx(hGame, "IPX Hosts", 0, "RoadRash", 0, KEY_ALL_ACCESS, 0, &hHosts, 0)) {
            for (dwIndex = 0; adwFieldSizes[IPX_SIZE_KEY] = 16, !RegEnumKeyEx(hHosts, dwIndex, szKey, &adwFieldSizes[IPX_SIZE_KEY], 0, 0, 0, 0); ++dwIndex) {
                if (!RegOpenKeyEx(hHosts, szKey, 0, KEY_ALL_ACCESS, &hEntry)) {
                    IpxHostRecord host;

                    adwFieldSizes[IPX_SIZE_NAME] = 64;
                    RegQueryValueEx(hEntry, "Name", 0, 0, (BYTE *)host.szName, &adwFieldSizes[IPX_SIZE_NAME]);
                    adwFieldSizes[IPX_SIZE_NETWORK] = 10;
                    RegQueryValueEx(hEntry, "Net", 0, 0, (BYTE *)host.szNetwork, &adwFieldSizes[IPX_SIZE_NETWORK]);
                    adwFieldSizes[IPX_SIZE_NODE] = 14;
                    RegQueryValueEx(hEntry, "Node", 0, 0, (BYTE *)host.szNode, &adwFieldSizes[IPX_SIZE_NODE]);
                    RegCloseKey(hEntry);
                    strcpy(host.szKey, szKey);
                    nIndex = CreateIpxHostEntry(hWnd, &host, 0);
                    if (!strcmp(g_CurrentIpxHostEdit.szKey, szKey)) {
                        SendDlgItemMessage(hWnd, HOST_COMBO, CB_SETCURSEL, nIndex, 0);
                        SaveRosterConfig(hWnd, &host);
                    }
                }
            }
            RegCloseKey(hHosts);
        }
        RegCloseKey(hGame);
    }
    g_bHaveIpxHosts = g_pIpxHostHead != 0;
    UpdateRosterControls(hWnd, g_bHaveIpxHosts);
}

// SaveRosterConfig @ 0x00416b40 -- __fastcall(ECX = dialog, EDX = record or zero).
// Persists the selected key as REG_SZ after copying its complete in-memory record.
// FUNCTION: ROADRASH 0x00416b40
void __fastcall SaveRosterConfig(HWND hWnd, const IpxHostRecord *pHost)
{
    HKEY hKey;
    char szAddress[24];

    if (pHost) {
        sprintf(szAddress, "%s-%s", pHost->szNetwork, pHost->szNode);
        SendDlgItemMessage(hWnd, HOST_NODE, WM_SETTEXT, 0, (LPARAM)szAddress);
        if (pHost != &g_CurrentIpxHostEdit) memcpy(&g_CurrentIpxHostEdit, pHost, sizeof(g_CurrentIpxHostEdit));
    } else {
        memset(&g_CurrentIpxHostEdit, 0, sizeof(g_CurrentIpxHostEdit));
        SendDlgItemMessage(hWnd, HOST_NODE, WM_SETTEXT, 0, (LPARAM)g_szEmpty);
    }
    if (!RegOpenKeyEx(HKEY_LOCAL_MACHINE, "SOFTWARE\\Electronic Arts\\RoadRash 95", 0, KEY_ALL_ACCESS, &hKey)) {
        RegSetValueEx(hKey, "Reconnect", 0, REG_SZ, (const BYTE *)&g_CurrentIpxHostEdit, strlen(g_CurrentIpxHostEdit.szKey) + 1);
        RegCloseKey(hKey);
    }
}

// UpdateRosterControls @ 0x00416c20 -- __fastcall(ECX = dialog, DL = enabled).
// FUNCTION: ROADRASH 0x00416c20
void __fastcall UpdateRosterControls(HWND hWnd, BYTE bEnabled)
{
    if (g_nNetworkTransport == ROSTER_IPX && g_nRosterHostFindMode == ROSTER_MANUAL)
        EnableWindow(GetDlgItem(hWnd, IDOK), bEnabled);
    else bEnabled = 0;
    EnableWindow(GetDlgItem(hWnd, HOST_COMBO), bEnabled);
    EnableWindow(GetDlgItem(hWnd, HOST_EDIT), bEnabled);
    EnableWindow(GetDlgItem(hWnd, HOST_DELETE), bEnabled);
}

// CreateIpxHostEntry @ 0x00416cb0 -- __fastcall(ECX = dialog, EDX = writable record), persist on stack.
// Allocates and links before registry work. A failed persistence attempt still
// inserts the supplied in-memory record into the combo box, as in the binary.
// FUNCTION: ROADRASH 0x00416cb0
LRESULT __fastcall CreateIpxHostEntry(HWND hWnd, IpxHostRecord *pHost, char bPersist)
{
    HKEY hGame, hHosts, hEntry;
    IpxHostNode *pNode;
    // The registry search index is dead before the combo-box result is assigned.
    // Sharing this local preserves the declaration context after pooling the names.
    LRESULT nIndex = -1;

    pNode = malloc(sizeof(IpxHostNode));
    if (pNode) {
        pNode->pNext = g_pIpxHostHead;
        g_pIpxHostHead = pNode;
        if (bPersist && !RegOpenKeyEx(HKEY_LOCAL_MACHINE, "SOFTWARE\\Electronic Arts\\RoadRash 95", 0, KEY_ALL_ACCESS, &hGame)) {
            if (!RegOpenKeyEx(hGame, "IPX Hosts", 0, KEY_ALL_ACCESS, &hHosts)) {
                for (nIndex = 0; ; ) {
                    sprintf(pHost->szKey, "Entry%04d", nIndex++);
                    if (RegOpenKeyEx(hHosts, pHost->szKey, 0, KEY_ALL_ACCESS, &hEntry)) break;
                    RegCloseKey(hEntry);
                }
                if (!RegCreateKeyEx(hHosts, pHost->szKey, 0, "RoadRash", 0, KEY_ALL_ACCESS, 0, &hEntry, 0)) {
                    RegSetValueEx(hEntry, "Name", 0, REG_SZ, (BYTE *)pHost->szName, strlen(pHost->szName) + 1);
                    RegSetValueEx(hEntry, "Net", 0, REG_SZ, (BYTE *)pHost->szNetwork, strlen(pHost->szNetwork) + 1);
                    RegSetValueEx(hEntry, "Node", 0, REG_SZ, (BYTE *)pHost->szNode, strlen(pHost->szNode) + 1);
                    RegCloseKey(hEntry);
                }
                RegCloseKey(hHosts);
            }
            RegCloseKey(hGame);
        }
        memcpy(&pNode->host, pHost, sizeof(*pHost));
        g_bHaveIpxHosts = 1;
        UpdateRosterControls(hWnd, 1);
        nIndex = SendMessage(GetDlgItem(hWnd, HOST_COMBO), CB_ADDSTRING, 0, (LPARAM)pHost->szName);
    }
    return nIndex;
}

// RosterTimerCallback @ 0x00416e80 -- __stdcall TIMERPROC; arguments unused, RET 16.
// The receive result is tested in AL, not as the unrelated integer packet API.
// FUNCTION: ROADRASH 0x00416e80
#if defined(_WIN64)
void CALLBACK RosterTimerCallback(HWND hWnd, UINT nMessage, UINT_PTR nTimer, DWORD dwTime)
#else
void CALLBACK RosterTimerCallback(HWND hWnd, UINT nMessage, UINT nTimer, DWORD dwTime)
#endif
{
    RosterPacket packet;

    if (ReceiveBroadcastPacket(&packet, sizeof(packet))) ProcessRosterEntry(&packet);
}

// UpdateRosterButtons @ 0x00416eb0 -- __fastcall(ECX = dialog, EDX = radio id).
// FUNCTION: ROADRASH 0x00416eb0
void __fastcall UpdateRosterButtons(HWND hWnd, int nId)
{
    BYTE bManual;

    g_nRosterHostFindMode = nId;
    bManual = nId == ROSTER_MANUAL;
    EnableWindow(GetDlgItem(hWnd, ROSTER_LIST), !bManual);
    EnableWindow(GetDlgItem(hWnd, HOST_NAME_LABEL), bManual);
    EnableWindow(GetDlgItem(hWnd, HOST_ADDRESS_LABEL), bManual);
    EnableWindow(GetDlgItem(hWnd, HOST_NODE), bManual);
    EnableWindow(GetDlgItem(hWnd, HOST_COMBO), bManual && g_bHaveIpxHosts);
    EnableWindow(GetDlgItem(hWnd, HOST_ADD), bManual);
    EnableWindow(GetDlgItem(hWnd, HOST_EDIT), bManual && g_bHaveIpxHosts);
    EnableWindow(GetDlgItem(hWnd, HOST_DELETE), bManual && g_bHaveIpxHosts);
    CheckRadioButton(hWnd, ROSTER_DISCOVER, ROSTER_MANUAL, g_nRosterHostFindMode);
}

// CreateRosterListView @ 0x00416fb0 -- __fastcall(ECX = dialog, EDX = transport).
// Six ANSI ListView columns precede the image-driven pixel layout. A leading '+'
// on a locale string extends its control eight pixels upward, as in the binary.
// FUNCTION: ROADRASH 0x00416fb0
HWND __fastcall CreateRosterListView(HWND hWnd, int nTransport)
{
    LV_COLUMN column;
    char szTitle[64];
    RosterControlLayout *pLayout;
    HWND hControl;
    HWND hList = GetDlgItem(hWnd, ROSTER_LIST);
    const char *pszText;

    column.mask = LVCF_FMT | LVCF_WIDTH | LVCF_TEXT | LVCF_SUBITEM;
    column.iSubItem = 0;
    column.pszText = g_pLocaleStrings[413];
    column.cx = 0x86;
    column.fmt = LVCFMT_LEFT;
    SendMessage(hList, LVM_INSERTCOLUMN, 0, (LPARAM)&column);
    column.iSubItem = 1;
    column.pszText = g_pLocaleStrings[414];
    column.cx = 0x3a;
    column.fmt = LVCFMT_CENTER;
    SendMessage(hList, LVM_INSERTCOLUMN, 1, (LPARAM)&column);
    column.iSubItem = 2;
    column.pszText = g_pLocaleStrings[415];
    column.cx = 0x52;
    column.fmt = LVCFMT_CENTER;
    SendMessage(hList, LVM_INSERTCOLUMN, 2, (LPARAM)&column);
    column.iSubItem = 3;
    column.pszText = g_pLocaleStrings[500];
    column.cx = 0x68;
    column.fmt = LVCFMT_LEFT;
    SendMessage(hList, LVM_INSERTCOLUMN, 3, (LPARAM)&column);
    column.iSubItem = 4;
    column.pszText = g_pLocaleStrings[319];
    column.cx = 0x3c;
    column.fmt = LVCFMT_LEFT;
    SendMessage(hList, LVM_INSERTCOLUMN, 4, (LPARAM)&column);
    column.iSubItem = 5;
    column.pszText = g_pLocaleStrings[416];
    column.cx = 0x62;
    column.fmt = LVCFMT_LEFT;
    SendMessage(hList, LVM_INSERTCOLUMN, 5, (LPARAM)&column);

    pLayout = nTransport == ROSTER_IPX ? g_aIpxRosterLayout : g_aTcpIpRosterLayout;
    do {
        hControl = pLayout->nId ? GetDlgItem(hWnd, pLayout->nId) : hWnd;
        SetControlFont(hControl);
        if (pLayout->wWidth) {
            if (pLayout->nTextId) {
                pszText = g_pLocaleStrings[pLayout->nTextId];
                if (*pszText == '+') {
                    SetWindowText(hControl, pszText + 1);
                    MoveWindow(hControl, pLayout->wX, pLayout->wY - 8, pLayout->wWidth, pLayout->wHeight + 8, 0);
                    ShowWindow(hControl, SW_SHOWNORMAL);
                    continue;
                }
                SetWindowText(hControl, pszText);
            }
            MoveWindow(hControl, pLayout->wX, pLayout->wY, pLayout->wWidth, pLayout->wHeight, 0);
            ShowWindow(hControl, SW_SHOWNORMAL);
        } else ShowWindow(hControl, SW_HIDE);
    } while ((pLayout++)->nId);
    sprintf(szTitle, g_pLocaleStrings[412], g_pLocaleStrings[nTransport]);
    SetWindowText(hWnd, szTitle);
    return hList;
}

// HandleRosterCommand @ 0x00417220 -- __fastcall(ECX = dialog, EDX = command id).
// LPARAM and notification code are stack arguments, RET 8. A manual IPX host
// supplies the peer address directly; discovered entries copy the full packet.
// FUNCTION: ROADRASH 0x00417220
BOOL __fastcall HandleRosterCommand(HWND hWnd, int nId, LPARAM lParam, int nNotify)
{
    char szName[44];
    char szMessage[256];

    switch (nId) {
    case IDOK:
        if (g_nNetworkTransport == ROSTER_IPX && g_nRosterHostFindMode == ROSTER_MANUAL) {
            if (g_bHaveIpxHosts) {
                DecodeHexString((char *)g_SelectedHostEntry.abAddress + 2, g_CurrentIpxHostEdit.szNetwork, 4);
                DecodeHexString((char *)g_SelectedHostEntry.abAddress + 6, g_CurrentIpxHostEdit.szNode, 6);
                strcpy(g_SelectedHostEntry.szName, g_CurrentIpxHostEdit.szName);
                memset(g_SelectedHostEntry.awPorts, 0, sizeof(g_SelectedHostEntry.awPorts));
                FormatNetworkAddress(*(union PeerAddress *)g_SelectedHostEntry.abAddress);
            } else nId = IDCANCEL;
        } else if (g_pSelectedRosterNode) {
            if (g_pSelectedRosterNode->packet.bStatus) {
                ShowErrorMessage(0, g_pLocaleStrings[417]);
                return 1;
            }
            memcpy(&g_SelectedHostEntry, &g_pSelectedRosterNode->packet, sizeof(g_SelectedHostEntry));
        } else nId = IDCANCEL;
        // Both successful selection and cancellation use the same teardown.
    case IDCANCEL:
        KillTimer(g_hRosterListView, 0);
        CloseBroadcastSocket();
        EndDialog(hWnd, nId == IDOK);
        break;
    case ROSTER_DISCOVER:
        if (g_nRosterHostFindMode != nId) UpdateRosterButtons(hWnd, nId);
        EnableWindow(GetDlgItem(hWnd, IDOK), g_pSelectedRosterNode != 0);
        break;
    case ROSTER_MANUAL:
        if (g_nRosterHostFindMode != nId) UpdateRosterButtons(hWnd, nId);
        EnableWindow(GetDlgItem(hWnd, IDOK), g_bHaveIpxHosts);
        break;
    case HOST_COMBO:
        if (nNotify == CBN_SELENDOK) {
            SendDlgItemMessage(hWnd, HOST_COMBO, WM_GETTEXT, 40, (LPARAM)szMessage);
            SaveRosterConfig(hWnd, (IpxHostRecord *)FindIpxHostEntry(szMessage));
            EnableWindow(GetDlgItem(hWnd, IDOK), 1);
        }
        break;
    case HOST_ADD:
        if (DialogBoxParam(0, MAKEINTRESOURCE(HOST_ENTRY_DIALOG), hWnd, HostEntryDialogProc, 0) == IDOK) {
            SendMessage(GetDlgItem(hWnd, HOST_COMBO), CB_SETCURSEL, CreateIpxHostEntry(hWnd, &g_CurrentIpxHostEdit, 1), 0);
            SaveRosterConfig(hWnd, &g_CurrentIpxHostEdit);
        }
        break;
    case HOST_EDIT:
        if (DialogBoxParam(0, MAKEINTRESOURCE(HOST_ENTRY_DIALOG), hWnd, HostEntryDialogProc, 1) == IDOK) {
            SaveIpxHostEntry(g_CurrentIpxHostEdit.szName);
            SaveRosterConfig(hWnd, &g_CurrentIpxHostEdit);
        }
        break;
    case HOST_DELETE:
        SendDlgItemMessage(hWnd, HOST_COMBO, WM_GETTEXT, 40, (LPARAM)szName);
        sprintf(szMessage, g_pLocaleStrings[306], szName);
        if (MessageBox(g_dwMainWindow, szMessage, g_pLocaleStrings[425], MB_OKCANCEL) == IDOK)
            DeleteRosterEntry(hWnd, szName);
    }
    return 1;
}

// FindIpxHostEntry @ 0x00417590 -- __fastcall(ECX = display name); exact case-sensitive match.
// FUNCTION: ROADRASH 0x00417590
IpxHostNode *__fastcall FindIpxHostEntry(const char *pszName)
{
    IpxHostNode *pNode = g_pIpxHostHead;

    while (pNode) {
        if (!strcmp(pszName, pNode->host.szName)) return pNode;
        pNode = pNode->pNext;
    }
    return 0;
}

// SaveIpxHostEntry @ 0x004175e0 -- __fastcall(ECX = display name to find).
// Uses the live edited record g_CurrentIpxHostEdit for both memory and registry updates.
// FUNCTION: ROADRASH 0x004175e0
void __fastcall SaveIpxHostEntry(const char *pszName)
{
    HKEY hGame, hHosts, hEntry;
    IpxHostNode *pNode = FindIpxHostEntry(pszName);

    if (pNode) {
        memcpy(&pNode->host, &g_CurrentIpxHostEdit, sizeof(g_CurrentIpxHostEdit));
        if (!RegOpenKeyEx(HKEY_LOCAL_MACHINE, "SOFTWARE\\Electronic Arts\\RoadRash 95", 0, KEY_ALL_ACCESS, &hGame)) {
            if (!RegOpenKeyEx(hGame, "IPX Hosts", 0, KEY_ALL_ACCESS, &hHosts)) {
                if (!RegOpenKeyEx(hHosts, pNode->host.szKey, 0, KEY_ALL_ACCESS, &hEntry)) {
                    RegSetValueEx(hEntry, "Name", 0, REG_SZ, (BYTE *)g_CurrentIpxHostEdit.szName, strlen(g_CurrentIpxHostEdit.szName) + 1);
                    RegSetValueEx(hEntry, "Net", 0, REG_SZ, (BYTE *)g_CurrentIpxHostEdit.szNetwork, strlen(g_CurrentIpxHostEdit.szNetwork) + 1);
                    RegSetValueEx(hEntry, "Node", 0, REG_SZ, (BYTE *)g_CurrentIpxHostEdit.szNode, strlen(g_CurrentIpxHostEdit.szNode) + 1);
                    RegCloseKey(hEntry);
                }
                RegCloseKey(hHosts);
            }
            RegCloseKey(hGame);
        }
    }
}

// DeleteRosterEntry @ 0x00417710 -- __fastcall(ECX = dialog, EDX = host display name).
// Combo-box selection and reconnect persistence are updated before deleting the
// registry key; if the combo lookup fails, only the in-memory node is removed.
// FUNCTION: ROADRASH 0x00417710
void __fastcall DeleteRosterEntry(HWND hWnd, const char *pszName)
{
    IpxHostNode *pNode;
    IpxHostNode *pPrevious = 0;
    HWND hCombo = GetDlgItem(hWnd, HOST_COMBO);
    int nCount, nIndex;
    char szName[64];
    HKEY hGame;

    pNode = g_pIpxHostHead;
    while (pNode) {
        if (!strcmp(pszName, pNode->host.szName)) {
            nIndex = SendMessage(hCombo, CB_FINDSTRING, (WPARAM)-1, (LPARAM)pszName);
            if (pPrevious) pPrevious->pNext = pNode->pNext;
            else g_pIpxHostHead = pNode->pNext;
            if (nIndex != -1) {
                nCount = SendMessage(hCombo, CB_DELETESTRING, nIndex, 0);
                if (nIndex < nCount) SendMessage(hCombo, CB_SETCURSEL, nIndex, 0);
                else if (nIndex) SendMessage(hCombo, CB_SETCURSEL, nIndex - 1, 0);
                else {
                    SendMessage(hCombo, CB_RESETCONTENT, 0, 0);
                    g_bHaveIpxHosts = 0;
                    UpdateRosterControls(hWnd, 0);
                }
                SendDlgItemMessage(hWnd, HOST_COMBO, WM_GETTEXT, 63, (LPARAM)szName);
                SaveRosterConfig(hWnd, (IpxHostRecord *)FindIpxHostEntry(szName));
                if (!RegOpenKeyEx(HKEY_LOCAL_MACHINE, "SOFTWARE\\Electronic Arts\\RoadRash 95", 0, KEY_ALL_ACCESS, &hGame)) {
                    HKEY hHosts;

                    if (!RegOpenKeyEx(hGame, "IPX Hosts", 0, KEY_ALL_ACCESS, &hHosts)) {
                        RegDeleteKey(hHosts, pNode->host.szKey);
                        RegCloseKey(hHosts);
                    }
                    RegCloseKey(hGame);
                }
            }
            free(pNode);
            return;
        }
        pPrevious = pNode;
        pNode = pNode->pNext;
    }
}

#include <ctype.h>




// HostEntryDialogProc @ 0x004178b0 -- __stdcall(HWND, UINT, WPARAM, LPARAM), RET 16.
// The edit controls cap network/node text at eight/twelve hex characters.
// FUNCTION: ROADRASH 0x004178b0
#if defined(_WIN64)
INT_PTR CALLBACK HostEntryDialogProc(HWND hWnd, UINT nMessage, WPARAM wParam, LPARAM lParam)
#else
BOOL CALLBACK HostEntryDialogProc(HWND hWnd, UINT nMessage, WPARAM wParam, LPARAM lParam)
#endif
{
    char szName[64];
    RosterControlLayout *pLayout;
    HWND hControl;
    const char *pszText;

    switch (nMessage) {
    case WM_INITDIALOG:
        pLayout = g_aHostEntryLayout;
        do {
            hControl = pLayout->nId ? GetDlgItem(hWnd, pLayout->nId) : hWnd;
            SetControlFont(hControl);
            if (pLayout->wWidth) {
                if (pLayout->nTextId) {
                    pszText = g_pLocaleStrings[pLayout->nTextId];
                    if (*pszText == '+') {
                        SetWindowText(hControl, pszText + 1);
                        MoveWindow(hControl, pLayout->wX, pLayout->wY - 8, pLayout->wWidth, pLayout->wHeight + 8, 0);
                        ShowWindow(hControl, SW_SHOWNORMAL);
                        continue;
                    }
                    SetWindowText(hControl, pszText);
                }
                MoveWindow(hControl, pLayout->wX, pLayout->wY, pLayout->wWidth, pLayout->wHeight, 0);
                ShowWindow(hControl, SW_SHOWNORMAL);
            } else ShowWindow(hControl, SW_HIDE);
        } while ((pLayout++)->nId);
        if (lParam) {
            GetDlgItem(hWnd, HOST_UNUSED);
            SendDlgItemMessage(hWnd, HOST_COMBO, WM_SETTEXT, 0, (LPARAM)g_CurrentIpxHostEdit.szName);
            SendDlgItemMessage(hWnd, HOST_NETWORK, WM_SETTEXT, 0, (LPARAM)g_CurrentIpxHostEdit.szNetwork);
            SendDlgItemMessage(hWnd, HOST_NODE, WM_SETTEXT, 0, (LPARAM)g_CurrentIpxHostEdit.szNode);
            SetWindowText(hWnd, g_pLocaleStrings[423]);
            hControl = GetDlgItem(hWnd, HOST_COMBO);
            EnableWindow(hControl, 0);
        } else {
            SetWindowText(hWnd, g_pLocaleStrings[424]);
            hControl = GetDlgItem(hWnd, HOST_COMBO);
            EnableWindow(hControl, 1);
            SendMessage(hControl, EM_LIMITTEXT, 63, 0);
        }
        SendMessage(GetDlgItem(hWnd, HOST_NETWORK), EM_LIMITTEXT, 8, 0);
        SendMessage(GetDlgItem(hWnd, HOST_NODE), EM_LIMITTEXT, 12, 0);
        g_hActiveDialog = hWnd;
        return 1;
    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case IDOK:
            if (SendDlgItemMessage(hWnd, HOST_COMBO, WM_GETTEXT, 63, (LPARAM)szName)) {
                strcpy(g_CurrentIpxHostEdit.szName, szName);
                SendDlgItemMessage(hWnd, HOST_NETWORK, WM_GETTEXT, 9, (LPARAM)g_CurrentIpxHostEdit.szNetwork);
                SendDlgItemMessage(hWnd, HOST_NODE, WM_GETTEXT, 13, (LPARAM)g_CurrentIpxHostEdit.szNode);
                if (ValidateIpxAddress(&g_CurrentIpxHostEdit)) {
                    EndDialog(hWnd, IDOK);
                    return 1;
                }
                ShowErrorMessage(0, "The IP/X address you specified is invalid.");
                return 1;
            }
            ShowErrorMessage(0, "The name field must be non-NULL");
            return 1;
        case IDCANCEL:
            EndDialog(hWnd, IDCANCEL);
            return 1;
        }
    }
    return 0;
}

// The two local-buffer initializers below emit distinct pooled strings. The
// eight-zero string is not the suffix of the twelve-zero one in the retail image;
// SendBroadcastPacket @ 0x00442330 shares its separate literal at 0x00467eb0.

// ValidateIpxAddress @ 0x00417ba0 -- __fastcall(ECX = record); only AL is consumed.
// Pads on the left without changing case. Both strtol calls intentionally check
// the network field; the original never tests the numeric value of the node field.
// FUNCTION: ROADRASH 0x00417ba0
char __fastcall ValidateIpxAddress(IpxHostRecord *pHost)
{
    // STRING: ROADRASH 0x00467eb0
    char szNetwork[9] = "00000000";
    // STRING: ROADRASH 0x00467ea0
    char szNode[13] = "000000000000";
    char *pDest;
    const char *pSource;

    pDest = szNetwork + 8 - strlen(pHost->szNetwork);
    pSource = pHost->szNetwork;

    for (; *pSource; ++pSource) {
        if (!isxdigit(*pSource)) return 0;
        *pDest++ = *pSource;
    }
    pDest = szNode + 12 - strlen(pHost->szNode);
    pSource = pHost->szNode;
    for (; *pSource; ++pSource) {
        if (!isxdigit(*pSource)) return 0;
        *pDest++ = *pSource;
    }
    if (!strtol(szNetwork, 0, 16) || !strtol(szNetwork, 0, 16)) return 0;
    strcpy(pHost->szNetwork, szNetwork);
    strcpy(pHost->szNode, szNode);
    return 1;
}

// HandleRosterNotify @ 0x00417d60 -- __fastcall(ECX = HWND, EDX = unused WPARAM).
// NMHDR is a stack argument, RET 4. LVN_GETDISPINFO fills non-name columns lazily.
// FUNCTION: ROADRASH 0x00417d60
BOOL __fastcall HandleRosterNotify(HWND hWnd, WPARAM wParam, NMHDR *pNotify)
{
    LV_DISPINFO *pDisplay;
    NM_LISTVIEW *pList;
    RosterPacket *pPacket;

    switch (pNotify->code) {
    case LVN_GETDISPINFO:
        pDisplay = (LV_DISPINFO *)pNotify;
        if (pDisplay->item.mask & LVIF_TEXT) {
            pPacket = (RosterPacket *)pDisplay->item.lParam;
            switch (pDisplay->item.iSubItem) {
            case ROSTER_COLUMN_NAME: pDisplay->item.pszText = pPacket->szName; break;
            case ROSTER_COLUMN_LEVEL: sprintf(pDisplay->item.pszText, g_szIntFormat, pPacket->bLevel + 1); break;
            case ROSTER_COLUMN_FREE: sprintf(pDisplay->item.pszText, g_szIntFormat, pPacket->bFreeSlots); break;
            case ROSTER_COLUMN_MODE: pDisplay->item.pszText = g_pLocaleStrings[g_anRosterAiBikersLocaleIds[pPacket->bMode]]; break;
            case ROSTER_COLUMN_CARS: pDisplay->item.pszText = g_pLocaleStrings[g_anRosterCarsLocaleIds[pPacket->bCars]]; break;
            case ROSTER_COLUMN_STATUS: pDisplay->item.pszText = g_pLocaleStrings[g_anRosterStatusLocaleIds[pPacket->bStatus]]; break;
            }
        }
        break;
    case LVN_COLUMNCLICK:
        SendMessage(pNotify->hwndFrom, LVM_SORTITEMS, ((NM_LISTVIEW *)pNotify)->iSubItem, (LPARAM)CompareRosterEntries);
        break;
    case LVN_DELETEALLITEMS:
        FreeRosterList();
        FreeIpxHostList();
        break;
    case LVN_ITEMCHANGED:
        pList = (NM_LISTVIEW *)pNotify;
        if (pList->uChanged & LVIF_STATE) {
            g_pSelectedRosterNode = (RosterNode *)pList->lParam;
            if (g_pSelectedRosterNode) EnableWindow(GetDlgItem(hWnd, IDOK), 1);
        }
        break;
    case NM_DBLCLK:
        if (g_pSelectedRosterNode) HandleRosterCommand(hWnd, IDOK, 0, 0);
    }
    return 1;
}

// FreeIpxHostList @ 0x00417fa0 -- __cdecl; reads each pNext link before freeing.
// FUNCTION: ROADRASH 0x00417fa0
void FreeIpxHostList(void)
{
    IpxHostNode *pNext;

    while (g_pIpxHostHead) {
        pNext = g_pIpxHostHead->pNext;
        free(g_pIpxHostHead);
        g_pIpxHostHead = pNext;
    }
}

// FreeRosterList @ 0x00417fd0 -- __cdecl; reads each pNext link before freeing.
// FUNCTION: ROADRASH 0x00417fd0
void FreeRosterList(void)
{
    RosterNode *pNext;

    while (g_pRosterHead) {
        pNext = g_pRosterHead->pNext;
        free(g_pRosterHead);
        g_pRosterHead = pNext;
    }
}

// CompareRosterEntries @ 0x00418000 -- __stdcall(ListView LPARAM, LPARAM, column), RET 12.
// Installed by HandleRosterNotify's LVM_SORTITEMS; only columns 0..5 are supplied.
// The original falls through without a return for an invalid column.
#pragma warning(disable: 4715)

// FUNCTION: ROADRASH 0x00418000
int CALLBACK CompareRosterEntries(LPARAM lFirst, LPARAM lSecond, LPARAM nColumn)
{
    const RosterPacket *pFirst = (const RosterPacket *)lFirst;
    const RosterPacket *pSecond = (const RosterPacket *)lSecond;

    switch (nColumn) {
    case ROSTER_COLUMN_NAME: return strcmp(pFirst->szName, pSecond->szName);
    case ROSTER_COLUMN_LEVEL: return pFirst->bLevel - pSecond->bLevel;
    case ROSTER_COLUMN_FREE: return pFirst->bFreeSlots - pSecond->bFreeSlots;
    case ROSTER_COLUMN_MODE: return pFirst->bMode - pSecond->bMode;
    case ROSTER_COLUMN_CARS: return pFirst->bCars - pSecond->bCars;
    case ROSTER_COLUMN_STATUS: return pFirst->bStatus - pSecond->bStatus;
    }
}

#pragma warning(default: 4715)

// Native lobby, address-editor geometry and column text ids from the original image.
// GLOBAL: ROADRASH 0x00467b90
int g_anRosterStatusLocaleIds[4] = {409, 410, 411, 0};
// GLOBAL: ROADRASH 0x00467ba0
int g_anRosterCarsLocaleIds[2] = {387, 386};
// GLOBAL: ROADRASH 0x00467ba8
int g_anRosterAiBikersLocaleIds[3] = {501, 502, 503};
// GLOBAL: ROADRASH 0x00467bb8
RosterControlLayout g_aIpxRosterLayout[14] = {
    {8, 32, 540, 160, 1001, 0},
    {8, 8, 120, 16, 1002, 426},
    {8, 206, 120, 16, 1003, 421},
    {8, 222, 540, 96, 4019, 0},
    {16, 248, 68, 24, 4013, 301},
    {88, 246, 244, 24, 4001, 0},
    {16, 280, 68, 24, 4015, 309},
    {88, 280, 242, 24, 4003, 0},
    {342, 246, 60, 24, 4006, 237},
    {408, 246, 60, 24, 4007, 224},
    {474, 246, 60, 24, 4005, 238},
    {80, 330, 120, 24, 1, 205},
    {370, 330, 120, 24, 2, 204},
    {36, 46, 568, 388, 0, 0}
};
// GLOBAL: ROADRASH 0x00467c98
RosterControlLayout g_aTcpIpRosterLayout[14] = {
    {8, 10, 540, 160, 1001, 0},
    {0, 0, 0, 0, 1002, 0},
    {0, 0, 0, 0, 1003, 0},
    {0, 0, 0, 0, 4019, 0},
    {0, 0, 0, 0, 4013, 0},
    {0, 0, 0, 0, 4001, 0},
    {0, 0, 0, 0, 4015, 0},
    {0, 0, 0, 0, 4003, 0},
    {0, 0, 0, 0, 4006, 0},
    {0, 0, 0, 0, 4007, 0},
    {0, 0, 0, 0, 4005, 0},
    {80, 186, 120, 24, 1, 205},
    {370, 186, 120, 24, 2, 204},
    {36, 112, 568, 248, 0, 0}
};
// GLOBAL: ROADRASH 0x00467d78
RosterControlLayout g_aHostEntryLayout[11] = {
    {8, 10, 68, 24, 4013, 301},
    {80, 8, 220, 24, 4001, 0},
    {8, 42, 68, 24, 4015, 309},
    {172, 40, 128, 24, 4003, 0},
    {0, 0, 0, 0, 4014, 0},
    {80, 40, 88, 24, 4002, 0},
    {0, 0, 0, 0, 4016, 0},
    {0, 0, 0, 0, 4004, 0},
    {80, 72, 100, 24, 1, 205},
    {200, 72, 100, 24, 2, 204},
    {158, 176, 324, 128, 0, 0}
};
