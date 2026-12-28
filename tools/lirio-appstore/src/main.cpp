// SPDX-License-Identifier: BSD-3-Clause

#include "icons.h"
#include "installer.h"
#include "storewindow.h"

#include "base/i18n.h"
#include "ui/application.h"
#include "ui/icon.h"

#include <string>

int main(int argc, char** argv)
{
    cutefish::ui::Application application(argc, argv);
    application.setApplicationId("lirio-appstore");
    cutefish::i18n::setDomain("lirio-appstore");

    for (const auto& [name, svg] : embeddedIcons())
        cutefish::ui::Icon::registerGlyph(std::string(name), std::string(svg));

    if (argc >= 2 && argv[1] && argv[1][0] != '\0' && argv[1][0] != '-') {
        const std::string arg = argv[1];
        if (store::InstallerWindow::isSupportedFile(arg)) {
            store::InstallerWindow installer(arg, {}, true);
            installer.show();
            return application.run();
        }
    }

    store::StoreWindow store;
    store.show();
    return application.run();
}
