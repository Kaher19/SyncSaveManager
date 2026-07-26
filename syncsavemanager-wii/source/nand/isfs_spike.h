#pragma once

// T2 spike: probes NAND save access and logs findings to
// sd:/apps/syncsavemanager/isfs-spike.txt. Never modifies existing save files:
// it backs up one save to SD, then creates, reads back and deletes a new marker file.
// Returns true if the marker round trip worked. Throwaway code; replaced by source/nand in T10.
bool runIsfsSpike();
