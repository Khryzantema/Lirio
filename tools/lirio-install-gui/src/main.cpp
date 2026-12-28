// SPDX-License-Identifier: BSD-3-Clause

#include "window.h"

#include "ui/application.h"

int main(int argc, char** argv)
{
    cutefish::ui::Application app(argc, argv);
    app.setApplicationId("lirio-install");

    installer::InstallerAppWindow window;
    window.show();
    return app.run();
}
