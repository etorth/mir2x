// main() of servergui, the server with its FLTK GUI, see ServerGUI
// the GUI is only the frontend, the game core is the same as the headless server's

#include <memory>
#include "server.hpp"
#include "servergui.hpp"
#include "mainwindow.hpp"
#include "servermain.hpp"
#include "serverargparser.hpp"

extern std::unique_ptr<Server> g_server;

// created once, never deleted, see ServerGUI
ServerGUI *g_gui = nullptr;

namespace
{
    class ServerGUIFrontend final: public ServerFrontend
    {
        public:
            ServerObserver *createObserver(const ServerArgParser &argParser, ServerConfigHolder *configHolder) override
            {
                // a slave has no GUI, it runs as the headless server
                if(argParser.slave){
                    return nullptr;
                }

                // before g_server, the GUI is not part of the game, every log line of the server goes to its log browser
                g_gui = new ServerGUI(argParser, *configHolder);
                return g_gui;
            }

            int run(const ServerArgParser &argParser) override
            {
                if(!g_gui){
                    return g_server->mainLoop(); // a slave never launches itself
                }

                if(argParser.masterConfig().textFont >= 0){
                    g_gui->mainWindow->setGUIFont(argParser.masterConfig().textFont);
                }

                g_gui->mainWindow->showAll();
                if(argParser.masterConfig().autoLaunch){
                    g_server->launch();
                    MainWindow::setLaunched(true);
                }

                return g_gui->mainLoop();
            }
    };
}

int main(int argc, char *argv[])
{
    ServerGUIFrontend frontend;
    return standaloneServerMain(argc, argv, &frontend);
}
