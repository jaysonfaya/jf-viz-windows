/* JF VIZ Desktop (JJ DA PLUG): a small step log for finding crashes in hosts we cannot run here (MPC 2 on Windows).
 * Writes Documents/JJ DA PLUG/JF VIZ/log.txt (kept under 1 MB). On Windows a vectored exception handler notes any crash
 * that happens inside this plug-in (code, offset in the DLL, 24 return addresses) before the host goes down. MIT. */
#pragma once

namespace jv
{
void logStep (const char* fmt, ...);
void installCrashNote();   // per plug-in instance (counted); Windows only, a no-op elsewhere
void removeCrashNote();
}
