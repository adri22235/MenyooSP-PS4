#include "macros.h"
#include "main.h"
#include "Memory/GTAmemory.h"
#include "Menu/Routine.h"
#include "Util/keyboard.h"
#include "Util/FileLogger.h"

BOOL APIENTRY_MenyooSP_Init(HMODULE hModule)
{
	DisableThreadLibraryCalls(hModule);

	GTAmemory::Init();

	scriptRegister(hModule, ThreadMenyooMain);
	scriptRegisterAdditionalThread(hModule, Thread_menu_loops2);
	keyboardHandlerRegister(OnKeyboardMessage);

	return TRUE;
}

void APIENTRY_MenyooSP_Shutdown(HMODULE hModule)
{
	keyboardHandlerUnregister(OnKeyboardMessage);
	scriptUnregister(hModule);
}
