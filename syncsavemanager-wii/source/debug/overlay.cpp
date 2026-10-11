#include "debug/overlay.h"

#include <stdarg.h>
#include <stdio.h>

#include "app_state.h"

void overlayLog(const char* fmt, ...)
{
	char buf[200];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	publish([&](AppSnapshot& s) { s.message = buf; });
}
