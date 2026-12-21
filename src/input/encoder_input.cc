#include "encoder_input.hh"

EncoderInput::EncoderInput(RotaryEncoder& rotary_encoder, hal::IGpio& button)
{
    m_rotary_listener =
        rotary_encoder.AttachIrqListener([this](RotaryEncoder::Direction direction) {
            m_on_event(
                {direction == RotaryEncoder::Direction::kLeft ? EventType::kLeft : EventType::kRight,
                 0,
                 0});
        });

    m_button_listener = button.AttachIrqListener([this](bool state) {
        m_on_event({state ? EventType::kButtonDown : EventType::kButtonUp, 0, 0});
    });
}

ListenerCookie
EncoderInput::AttachListener(std::function<void(Event)> on_event)
{
    m_on_event = std::move(on_event);

    return ListenerCookie([this]() { m_on_event = [](auto) { /* NOP */ }; });
}
