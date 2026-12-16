#include "audio/AudioEngine.hpp"
#include "core/ArrangerCore.hpp"
#include "ui/MainWindow.hpp"

#include <QApplication>

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);

    prosound::core::ArrangerCore core;
    prosound::audio::AudioEngine audio(core);
    audio.initialize(48000, 2);

    prosound::ui::MainWindow window(core, audio);
    window.showMaximized();

    const int exitCode = app.exec();
    audio.shutdown();
    return exitCode;
}
