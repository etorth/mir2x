// main() of the headless server, a master launches at once and logs to the terminal
// servergui is the same server with a GUI, see server/gui/src/main.cpp

#include "servermain.hpp"

int main(int argc, char *argv[])
{
    return standaloneServerMain(argc, argv, nullptr);
}
