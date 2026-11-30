#include "Input.h"
#include <cstring>

bool Input::keys[SDL_NUM_SCANCODES] = {false};
bool Input::pressed[SDL_NUM_SCANCODES] = {false};
bool Input::released[SDL_NUM_SCANCODES] = {false};

int Input::mouseX = 0;
int Input::mouseY = 0;
int Input::mouseDeltaX = 0;
int Input::mouseDeltaY = 0;
bool Input::mouseLeft = false;
bool Input::mouseRight = false;
bool Input::mouseMiddle = false;
bool Input::mouseLeftPressed = false;
bool Input::mouseRightPressed = false;
bool Input::mouseMiddlePressed = false;
bool Input::hasMousePos = false;

void Input::BeginFrame() {
    std::memset(pressed, 0, sizeof(pressed));
    std::memset(released, 0, sizeof(released));
    mouseDeltaX = 0;
    mouseDeltaY = 0;
    mouseLeftPressed = false;
    mouseRightPressed = false;
    mouseMiddlePressed = false;
}

void Input::Reset() {
    std::memset(keys, 0, sizeof(keys));
    std::memset(pressed, 0, sizeof(pressed));
    std::memset(released, 0, sizeof(released));
    mouseDeltaX = 0;
    mouseDeltaY = 0;
    mouseLeft = false;
    mouseRight = false;
    mouseMiddle = false;
    mouseLeftPressed = false;
    mouseRightPressed = false;
    mouseMiddlePressed = false;
    hasMousePos = false;
}

void Input::Update(const SDL_Event& e) {
    if (e.type == SDL_KEYDOWN) {
        const int sc = static_cast<int>(e.key.keysym.scancode);
        if (sc >= 0 && sc < SDL_NUM_SCANCODES) {
            if (e.key.repeat == 0 && !keys[sc]) {
                pressed[sc] = true;
            }
            keys[sc] = true;
        }
    } else if (e.type == SDL_KEYUP) {
        const int sc = static_cast<int>(e.key.keysym.scancode);
        if (sc >= 0 && sc < SDL_NUM_SCANCODES) {
            if (keys[sc]) {
                released[sc] = true;
            }
            keys[sc] = false;
        }
    } else if (e.type == SDL_MOUSEMOTION) {
        if (hasMousePos) {
            mouseDeltaX += e.motion.x - mouseX;
            mouseDeltaY += e.motion.y - mouseY;
        }
        mouseX = e.motion.x;
        mouseY = e.motion.y;
        hasMousePos = true;
    } else if (e.type == SDL_MOUSEBUTTONDOWN) {
        if (e.button.button == SDL_BUTTON_LEFT) {
            if (!mouseLeft) mouseLeftPressed = true;
            mouseLeft = true;
        } else if (e.button.button == SDL_BUTTON_RIGHT) {
            if (!mouseRight) mouseRightPressed = true;
            mouseRight = true;
        } else if (e.button.button == SDL_BUTTON_MIDDLE) {
            if (!mouseMiddle) mouseMiddlePressed = true;
            mouseMiddle = true;
        }
        mouseX = e.button.x;
        mouseY = e.button.y;
        hasMousePos = true;
    } else if (e.type == SDL_MOUSEBUTTONUP) {
        if (e.button.button == SDL_BUTTON_LEFT) {
            mouseLeft = false;
        } else if (e.button.button == SDL_BUTTON_RIGHT) {
            mouseRight = false;
        } else if (e.button.button == SDL_BUTTON_MIDDLE) {
            mouseMiddle = false;
        }
        mouseX = e.button.x;
        mouseY = e.button.y;
        hasMousePos = true;
    }
}

bool Input::IsKeyDown(SDL_Scancode key) {
    const int sc = static_cast<int>(key);
    return (sc >= 0 && sc < SDL_NUM_SCANCODES) ? keys[sc] : false;
}

bool Input::IsKeyPressed(SDL_Scancode key) {
    const int sc = static_cast<int>(key);
    return (sc >= 0 && sc < SDL_NUM_SCANCODES) ? pressed[sc] : false;
}

bool Input::IsKeyReleased(SDL_Scancode key) {
    const int sc = static_cast<int>(key);
    return (sc >= 0 && sc < SDL_NUM_SCANCODES) ? released[sc] : false;
}
