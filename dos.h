#ifndef ADDISSOS_DOS_H
#define ADDISSOS_DOS_H
#include <stdint.h>
int dos_run_com(const char *name);
int dos_run_exe(const char *name);
int dos_run_file(const char *name);
int dos_run_file_args(const char *name, const char *args);
int dos_run_file_upstream_args(const char *name, const char *args);
void pc_speaker_beep(uint32_t frequency_hz, uint32_t duration_ms);
#endif
