// the vita's log file, ux0:data/deltasquad/log.txt; the previous boot's log is kept as log_prev.txt.
#pragma once

// one line, with the seconds since boot in front; also sent to the kernel tty
void VitaLog(const char* Format, ...) __attribute__((format(printf, 1, 2)));
// a line from the engine's log, with its event name
extern "C" void VitaLogLine(const char* Prefix, const char* Text);
// counts a presented frame; the first one is logged with its time
void VitaLogFrame();
// a status line: frames and rate since the last one, heap in use, seconds since the last other log line
void VitaLogHeartbeat();
