#include "storage.hh"

#include <cstddef>
#include <ranges>
#include <string_view>
#include <utility>

using Conf = AS::configuration;

enum class Key
{
    kHome,
    kSpeedometer,
    kColorMode,
    kLatitudeAdjustment,
    kLongitudeAdjustment,
    kRoute0,
    kRoute1,
    kRoute2,
    kRoute3,

    kValueCount,
};

constexpr auto kKeyToString = std::array {
    std::pair {
        Key::kHome,
        "H",
    },
    std::pair {
        Key::kSpeedometer,
        "S",
    },
    std::pair {
        Key::kColorMode,
        "C",
    },
    std::pair {
        Key::kLatitudeAdjustment,
        "Y",
    },
    std::pair {
        Key::kLongitudeAdjustment,
        "X",
    },
    std::pair {
        Key::kRoute0,
        "0",
    },
    std::pair {
        Key::kRoute1,
        "1",
    },
    std::pair {
        Key::kRoute2,
        "2",
    },
    std::pair {
        Key::kRoute3,
        "3",
    },
};

static_assert(kKeyToString.size() == std::to_underlying(Key::kValueCount));

consteval bool
KeysAreUnique()
{
    auto cpy = kKeyToString;
    std::ranges::sort(cpy, [](const auto& a, const auto& b) { return a.second[0] < b.second[0]; });

    auto [begin, end] = std::ranges::unique(
        cpy, [](const auto& a, const auto& b) { return a.second[0] == b.second[0]; });

    return begin == end;
}
static_assert(KeysAreUnique(), "Keys must be unique in their string representation");

constexpr auto
KeyToString(Key key)
{
    return std::find_if(kKeyToString.begin(),
                        kKeyToString.end(),
                        [key](const auto& pair) { return pair.first == key; })
        ->second;
}

Storage::Storage(hal::INvm& nvm,
                 ApplicationState& application_state,
                 std::unique_ptr<IRouteListener> route_listener)
    : m_nvm(nvm)
    , m_application_state(application_state)
    , m_state_listener(
          application_state.AttachListener<AS::configuration, AS::stored_positions>(GetNotifier()))
    , m_route_listener(std::move(route_listener))
    , m_state_cache(application_state)
{
    auto qw = m_application_state.CheckoutQueuedWriter<AS::configuration, AS::stored_positions>();

    auto color_mode =
        m_nvm.Get<ColorMode>(KeyToString(Key::kColorMode)).value_or(ColorMode::kColor);
    if (std::to_underlying(color_mode) >= std::to_underlying(ColorMode::kValueCount))
    {
        // E.g., a corrupt NVM
        color_mode = ColorMode::kColor;
    }
    qw.Set<Conf::color_mode>(color_mode);

    qw.Set<Conf::home_position>(m_nvm.Get<IndexType>(KeyToString(Key::kHome)).value_or(0));
    qw.Set<Conf::latitude_adjustment>(
        m_nvm.Get<int8_t>(KeyToString(Key::kLatitudeAdjustment)).value_or(0));
    qw.Set<Conf::longitude_adjustment>(
        m_nvm.Get<int8_t>(KeyToString(Key::kLongitudeAdjustment)).value_or(0));
    qw.Set<Conf::show_speedometer>(
        m_nvm.Get<bool>(KeyToString(Key::kSpeedometer)).value_or(true));

    StoredPositions stored_positions;
    for (unsigned i = 0; i < kMaxStoredPositions; i++)
    {
        auto key = KeyToString(static_cast<Key>(std::to_underlying(Key::kRoute0) + i));
        auto position = m_nvm.Get<IndexType>(key);

        if (position)
        {
            stored_positions.positions.push_back(*position);
        }
    }
    qw.Set<AS::stored_positions>(std::move(stored_positions));

    m_route_listener->AwakeOn(GetNotifier());
}


void
Storage::OnStartup()
{
    m_state_cache.Pull();
}

std::optional<milliseconds>
Storage::OnActivation()
{
    auto& co = m_state_cache.Pull();

    co.OnNewValue<Conf::home_position>(
        [this](auto value) { m_nvm.Set<IndexType>(KeyToString(Key::kHome), value); });
    co.OnNewValue<Conf::latitude_adjustment>(
        [this](auto value) { m_nvm.Set<int8_t>(KeyToString(Key::kLatitudeAdjustment), value); });
    co.OnNewValue<Conf::longitude_adjustment>(
        [this](auto value) { m_nvm.Set<int8_t>(KeyToString(Key::kLongitudeAdjustment), value); });
    co.OnNewValue<Conf::show_speedometer>(
        [this](auto value) { m_nvm.Set<bool>(KeyToString(Key::kSpeedometer), value); });
    co.OnNewValue<Conf::color_mode>(
        [this](auto value) { m_nvm.Set<ColorMode>(KeyToString(Key::kColorMode), value); });

    co.OnNewValue<AS::stored_positions>([this](const auto& new_stored_positions) {
        for (unsigned i = 0; i < kMaxStoredPositions; i++)
        {
            auto key = KeyToString(static_cast<Key>(std::to_underlying(Key::kRoute0) + i));

            if (i < new_stored_positions.positions.size())
            {
                m_nvm.Set<IndexType>(key, new_stored_positions.positions[i]);
            }
        }
    });

    m_nvm.Commit();

    return std::nullopt;
}
