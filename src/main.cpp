#define SDL_MAIN_HANDLED
#include "Engine.h"

int main(int argc, char** argv) {
    Engine engine;
    engine.ConfigureFromArgs(argc, argv);
    engine.Init();
    engine.Run();
    return 0;
}
