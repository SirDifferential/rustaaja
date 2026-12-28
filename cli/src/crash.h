#pragma once
#ifdef __cplusplus
extern "C" {
#endif
// Install once, before spawning threads. A null Qt version identifies the CLI.
void crash_install(const char *version, const char *revision, const char *qt);
void crash_panic(const char *file, unsigned line);
#ifdef __cplusplus
}
#endif
