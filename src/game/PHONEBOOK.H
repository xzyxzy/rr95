#ifndef PHONEBOOK_H
#define PHONEBOOK_H

#include <windows.h>

#ifndef STATIC_ASSERT
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define STATIC_ASSERT(cond, name) _Static_assert(cond, #name)
#else
#define STATIC_ASSERT(cond, name) typedef char name[(cond) ? 1 : -1]
#endif
#endif

enum { PHONEBOOK_DIALOG = 402, PHONEBOOK_NAME = 4001, PHONEBOOK_AREA = 4002,
       PHONEBOOK_NUMBER = 4003, PHONEBOOK_COUNTRY = 4004, PHONEBOOK_ADD = 4005,
       PHONEBOOK_EDIT = 4006, PHONEBOOK_DELETE = 4007 };

#if defined(_WIN64)
#pragma pack(push, 8)
#else
#pragma pack(push, 1)
#endif
// CreatePhonebookEntry @ 0x00412f00 copies 0x1d0 bytes before the list link.
typedef struct PhonebookRecord {
    char szKey[16]; // 0x000
    char szName[64]; // 0x010
    char szCountry[128]; // 0x050
    char szAreaCode[128]; // 0x0d0
    char szNumber[128]; // 0x150
} PhonebookRecord;
typedef struct PhonebookNode {
    PhonebookRecord entry; // 0x000
    struct PhonebookNode *pNext; // 0x1d0
} PhonebookNode;
// NetworkDialogProc @ 0x00411c60 and PhonebookDialogProc @ 0x00413700 use a 0x10 stride.
typedef struct TapiControlLayout {
    WORD wX, wY, wWidth, wHeight; // 0x00, 0x02, 0x04, 0x06
    int nId; // 0x08
    int nTextId; // 0x0c
} TapiControlLayout;
#pragma pack(pop)
STATIC_ASSERT(sizeof(PhonebookRecord) == 0x1d0, PhonebookRecordSize);
#if defined(_WIN64)
STATIC_ASSERT(sizeof(PhonebookNode) == 0x1d8 && offsetof(PhonebookNode, pNext) == 0x1d0, PhonebookNodeSize);
#else
STATIC_ASSERT(sizeof(PhonebookNode) == 0x1d4, PhonebookNodeSize);
#endif
STATIC_ASSERT(sizeof(TapiControlLayout) == 0x10, TapiControlLayoutSize);

extern PhonebookNode *g_pPhonebookHead;
extern PhonebookRecord g_CurrentPhonebookEntry;
extern TapiControlLayout g_aDialDialogLayout[24], g_aAnswerDialogLayout[6], g_aPhonebookDialogLayout[11];
extern char g_szRegRedial[], g_szRegCountry[], g_szRegNumber[], g_szRegAreaCode[], g_szRegPhonebook[];
extern char g_szRegName[], g_szRegKeyClass[], g_szRegEntryFormat[];
extern char **g_pLocaleStrings;
extern HWND g_dwMainWindow, g_hActiveDialog;

char *GetSelectedPhonebookName(void);
void __fastcall UpdateRedialFields(HWND hWnd, const PhonebookRecord *pEntry);
LRESULT __fastcall CreatePhonebookEntry(HWND hWnd, PhonebookRecord *pEntry, char bPersist);
void __fastcall EnablePhonebookControls(HWND hWnd, BYTE bEnabled);
PhonebookNode *__fastcall FindPhonebookEntry(const char *pszName);
void __fastcall SavePhonebookEntry(const char *pszName);
void __fastcall DeletePhonebookEntry(HWND hWnd, const char *pszName);
void FreePhonebookEntries(void);
void __fastcall LoadPhonebookRegistry(HWND hWnd);
BOOL CALLBACK PhonebookDialogProc(HWND hWnd, UINT nMessage, WPARAM wParam, LPARAM lParam);
void __fastcall TranslatePhoneNumber(HWND hWnd);

#endif
