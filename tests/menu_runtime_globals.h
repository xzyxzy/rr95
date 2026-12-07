#ifndef RR95_MENU_RUNTIME_GLOBALS_H
#define RR95_MENU_RUNTIME_GLOBALS_H

/* The focused views can share an owner with production screen tables. Let the
 * harness provide these globals without changing the imported function bodies. */
#pragma weak g_nSplashScrollStep
#pragma weak g_aMenuScreens
#pragma weak g_dwCurrentScreen
#pragma weak g_DialogTextParams
#pragma weak g_hSpaceDownButton
#pragma weak g_hReturnDownButton
#pragma weak g_hEscapeDownButton

#endif
