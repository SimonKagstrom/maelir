#include "uart_event_listener.hh"

UartEventListener::UartEventListener(hal::IUart& uart)
    : m_uart(uart)
{
}

std::optional<milliseconds>
UartEventListener::OnActivation()
{
    auto s = m_uart.Read(m_buffer, 1h);

    m_deserializer.PushData(s);
    while (true)
    {
        auto v = m_deserializer.Deserialize();

        if (std::holds_alternative<hal::RawGpsData>(v))
        {
            const auto& gps_data = std::get<hal::RawGpsData>(v);

            m_gps_queue.push(gps_data);
            m_gps_semaphore.release();
        }
        else if (std::holds_alternative<EventType>(v))
        {
            m_on_event({std::get<EventType>(v), 0, 0});
        }
        else
        {
            // std::monostate
            break;
        }
    }

    return 0ms;
}


ListenerCookie
UartEventListener::AttachListener(std::function<void(Event)> on_event)
{
    m_on_event = std::move(on_event);

    return ListenerCookie([this]() { m_on_event = [](auto) { /* NOP */ }; });
}


std::optional<hal::RawGpsData>
UartEventListener::WaitForData(IEventNotifier& notifier)
{
    if (m_gps_queue.empty())
    {
        // Otherwise no need to wait
        m_gps_semaphore.acquire();
    }

    std::optional<hal::RawGpsData> data;
    if (hal::RawGpsData d; m_gps_queue.pop(d))
    {
        data = d;
    }

    notifier.Notify();
    return data;
}
