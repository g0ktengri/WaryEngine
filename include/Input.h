#ifndef INPUT_H
#define INPUT_H

#if defined(_WIN32) && !defined(_WIN32_WINNT)
#define _WIN32_WINNT 0x0601
#endif
#include <SDL.h>

class Input {
public:
    static bool keys[SDL_NUM_SCANCODES];
    static bool pressed[SDL_NUM_SCANCODES];
    static bool released[SDL_NUM_SCANCODES];

    static int mouseX;
    static int mouseY;
    static int mouseDeltaX;
    static int mouseDeltaY;
    static bool mouseLeft;
    static bool mouseRight;
    static bool mouseMiddle;
    static bool mouseLeftPressed;
    static bool mouseRightPressed;
    static bool mouseMiddlePressed;

    static void BeginFrame();
    static void Reset();
    static void Update(const SDL_Event& e);

    static bool IsKeyDown(SDL_Scancode key);
    static bool IsKeyPressed(SDL_Scancode key);
    static bool IsKeyReleased(SDL_Scancode key);

private:
    static bool hasMousePos;
};

#endif
