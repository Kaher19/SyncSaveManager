#include "app_state.h"

Mutex& snapshotLock()
{
	static Mutex m;
	return m;
}
AppSnapshot snapshotData;

AppSnapshot snapshot()
{
	MutexLock guard(snapshotLock());
	return snapshotData;
}
