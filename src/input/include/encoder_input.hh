#pragma once

#include "hal/i_gpio.hh"
#include "hal/i_input.hh"
#include "rotary_encoder.hh"

class EncoderInput : public hal::IInput
{
public:
    EncoderInput(RotaryEncoder& rotary_encoder, hal::IGpio& button);

private:
    // From IInput. The callback can be called from an IRQ
    ListenerCookie AttachListener(std::function<void(Event)> on_event) final;

    std::function<void(Event)> m_on_event {[](auto) { /* NOP */ }};

    ListenerCookie m_button_listener;
    ListenerCookie m_rotary_listener;
};
