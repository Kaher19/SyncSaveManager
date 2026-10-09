#include "app_state.h"

Mutex snapshotMutex;
AppSnapshot snapshotData;

AppSnapshot snapshot()
{
	MutexLock guard(snapshotMutex);
	return snapshotData;
}
