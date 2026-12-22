// the windows host's own interface between its parts: the window is made by the graphics backend but its events are
// served by WinApp.cpp. SDL needs both on the thread that started it, which is not the game thread.
#pragma once

struct SDL_Window;

namespace port::win {

// runs fn(arg) on the thread that serves the window's events and waits until it has run. runs it at once when called from
// that thread. the graphics backend uses this to make, resize and close the window.
void RunOnMainThread(void (*fn)(void*), void* arg);

// the window the graphics backend made, so the app can turn pointer positions into positions on the game image
void SetWindow(SDL_Window* window);
SDL_Window* GetWindow();

// the part of the window the game image covers, each as a share of the window (0 to 1): left, top, width, height.
// the whole window until the backend says otherwise.
void SetImageRect(float left, float top, float width, float height);

}
