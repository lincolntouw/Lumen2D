// Lumen2D Studio entry point.
//   Lumen2DStudio.exe               shows the landing page
//   Lumen2DStudio.exe <folder>      opens that project directly

#include "EditorSettings.h"
#include "MainWindow.h"

#include "core/Theme.h"

#include <QApplication>

int main(int argc, char* argv[])
{
    Q_INIT_RESOURCE(editor);   // lumen_editor is a static library
    QApplication app(argc, argv);
    QApplication::setOrganizationName("Lumen2D");
    QApplication::setApplicationName("Lumen2D Studio");
    QApplication::setApplicationVersion(LUMEN_VERSION);
    lumen::EditorSettings::instance().load();
    lumen::theme::apply(app, lumen::EditorSettings::instance().theme);

    lumen::MainWindow window;
    window.show();

    const QStringList args = app.arguments();
    if (args.size() > 1)
        window.openProject(args.at(1));

    return app.exec();
}
