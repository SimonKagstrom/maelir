#pragma once

#include "display_qt.hh"
#include "hal/i_input.hh"

#include <QGraphicsPixmapItem>
#include <QGraphicsScene>
#include <QImage>
#include <QMainWindow>

namespace Ui
{
class MainWindow;
}

class MainWindow final : public QMainWindow, public hal::IInput
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() final;

    hal::IDisplay& GetDisplay();

private slots:


private:
    // From IInput
    ListenerCookie AttachListener(std::function<void(Event)> on_event) final;

    void ButtonEvent(hal::IInput::EventType type);

    Ui::MainWindow* m_ui {nullptr};

    std::unique_ptr<QGraphicsScene> m_scene;
    std::unique_ptr<DisplayQt> m_display;
    std::function<void(Event)> m_on_event {[](auto) { /* NOP */ }};
};
