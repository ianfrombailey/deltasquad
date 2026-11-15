// the vita's log file, ux0:data/deltasquad/log.txt; the previous boot's log is kept as log_prev.txt.
#pragma once

// one line, with the seconds since boot in front; also sent to the kernel tty
void VitaLog(const char* Format, ...) __attribute__((format(printf, 1, 2)));
// a line from the engine's log, with its event name
extern "C" void VitaLogLine(const char* Prefix, const char* Text);
// counts a presented frame and where its time went; the first one is logged with its time
// BeforeUs: frame start to first draw (game logic); SceneUs: first draw to present; DrawUs: inside the backend's draws;
// SwapUs: waiting on the gpu at present
void VitaLogFrame(unsigned long long BeforeUs, unsigned long long SceneUs, unsigned long long DrawUs, unsigned long long SwapUs, unsigned Draws);
// one frame's Draw time by stage (program, state, uniforms, textures, vertices, indices and draw call)
void VitaLogDrawStages(const unsigned long long* StageUs);
// a shader program built, for the heartbeat's count
void VitaLogCompile(unsigned long long Us);
// a frame the display flipped to (from vitaGL's display queue callback)
void VitaLogDisplayed();
// a draw that passed 32 bit indices to vitaGL
void VitaLogWideIndexDraw();
// frames presented by the game and frames flipped to by the display so far
void VitaLogFrameCounts(unsigned& Presented, unsigned& Displayed);
// a status line: frames and rate since the last one, heap in use, seconds since the last other log line
void VitaLogHeartbeat();
