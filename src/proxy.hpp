#pragma once
#include <windows.h>

namespace mg {

FARPROC system_function(const char* name);
HMODULE module_handle();

}
