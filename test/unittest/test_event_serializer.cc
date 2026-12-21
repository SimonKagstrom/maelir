#include "event_serializer.hh"
#include "test.hh"

using namespace serializer;
using EventType = hal::IInput::EventType;

// https://stackoverflow.com/questions/208433/how-do-i-write-a-short-literal-in-c
inline std::uint8_t
operator""_u8(unsigned long long value)
{
    return static_cast<std::uint8_t>(value);
}

namespace
{

class IntrospectiveDeserializer : public serializer::Deserializer
{
public:
    void DoHandleEntry(std::span<const uint8_t> data)
    {
        HandleEntry(data);
    }
};

} // namespace

TEST_CASE("the deserializer handles entry data")
{
    IntrospectiveDeserializer d;

    THEN("too short is dropped")
    {
        d.DoHandleEntry(std::array {0x01_u8});
        auto v = d.Deserialize();

        REQUIRE_FALSE(std::holds_alternative<hal::RawGpsData>(v));
        REQUIRE_FALSE(std::holds_alternative<EventType>(v));
    }

    THEN("neither input nor gps data is dropped")
    {
        d.DoHandleEntry(std::array {0x01_u8, 0x02_u8, 0x03_u8});
        auto v = d.Deserialize();

        REQUIRE_FALSE(std::holds_alternative<hal::RawGpsData>(v));
        REQUIRE_FALSE(std::holds_alternative<EventType>(v));
    }

    WHEN("the input matches input events")
    {
        auto valid = std::array {std::to_underlying(EventType::kRight), 0_u8};
        auto valid_with_state = std::array {std::to_underlying(EventType::kButtonDown), 1_u8};
        auto invalid = std::array {std::to_underlying(EventType::kValueCount), 0_u8};

        AND_WHEN("the event is invalid")
        {
            d.DoHandleEntry(invalid);
            auto v = d.Deserialize();

            THEN("it dropped")
            {
                REQUIRE_FALSE(std::holds_alternative<EventType>(v));
            }
        }
        AND_WHEN("the input is valid")
        {
            d.DoHandleEntry(valid);
            auto v = d.Deserialize();

            THEN("it can be read")
            {
                REQUIRE_FALSE(std::holds_alternative<hal::RawGpsData>(v));
                REQUIRE(std::holds_alternative<EventType>(v));
                REQUIRE(std::get<EventType>(v) == EventType::kRight);
            }
        }
        AND_WHEN("an older IO board sends the button state in the reserved byte")
        {
            d.DoHandleEntry(valid_with_state);
            auto v = d.Deserialize();

            THEN("the event can be read, and the state is ignored")
            {
                REQUIRE(std::holds_alternative<EventType>(v));
                REQUIRE(std::get<EventType>(v) == EventType::kButtonDown);
            }
        }
    }

    WHEN("the input is matches gps events")
    {
        GpsPosition gps_pos {59.1f, 18.2f};
        float heading = 90.0f;
        float speed = 13.0f;

        std::array<uint8_t, 4 * sizeof(float) + 1> data {};
        memcpy(data.data() + 1, &gps_pos, sizeof(gps_pos));
        memcpy(data.data() + 1 + sizeof(gps_pos), &heading, sizeof(heading));
        memcpy(data.data() + 1 + sizeof(gps_pos) + sizeof(heading), &speed, sizeof(speed));

        WHEN("only the GPS position is valid")
        {
            data[0] = 0x01;
            d.DoHandleEntry(data);
            auto v = d.Deserialize();

            THEN("it's deserialized, but nothing else")
            {
                REQUIRE_FALSE(std::holds_alternative<EventType>(v));
                REQUIRE(std::holds_alternative<hal::RawGpsData>(v));

                auto gps_data = std::get<hal::RawGpsData>(v);
                REQUIRE(gps_data.position.has_value());
                REQUIRE(gps_data.heading == std::nullopt);
                REQUIRE(gps_data.speed == std::nullopt);
                REQUIRE(*gps_data.position == gps_pos);
            }
        }

        AND_THEN("heading can be deserialized")
        {
            data[0] = 0x02;
            d.DoHandleEntry(data);
            auto v = d.Deserialize();

            REQUIRE(std::holds_alternative<hal::RawGpsData>(v));

            auto gps_data = std::get<hal::RawGpsData>(v);
            REQUIRE(gps_data.position == std::nullopt);
            REQUIRE(gps_data.heading.has_value());
            REQUIRE(gps_data.speed == std::nullopt);
            REQUIRE(*gps_data.heading == heading);
        }

        AND_THEN("speed can be deserialized")
        {
            data[0] = 0x04;
            d.DoHandleEntry(data);
            auto v = d.Deserialize();

            REQUIRE(std::holds_alternative<hal::RawGpsData>(v));

            auto gps_data = std::get<hal::RawGpsData>(v);
            REQUIRE(gps_data.position == std::nullopt);
            REQUIRE(gps_data.heading == std::nullopt);
            REQUIRE(gps_data.speed.has_value());
            REQUIRE(*gps_data.speed == speed);
        }

        AND_WHEN("when nothing is valid")
        {
            d.DoHandleEntry(data);
            auto v = d.Deserialize();

            THEN("nothing is deserialized")
            {
                REQUIRE_FALSE(std::holds_alternative<hal::RawGpsData>(v));
                REQUIRE_FALSE(std::holds_alternative<EventType>(v));
            }
        }
    }
}

TEST_CASE("serialized data can be deserialized")
{
    IntrospectiveDeserializer d;

    WHEN("an input event is serialized")
    {
        auto input_event = EventType::kLeft;
        auto data = Serialize(input_event);

        THEN("the format is the one older firmware expects")
        {
            // Start, length, event, reserved and checksum
            REQUIRE(data.size() == 5);
            REQUIRE(data[0] == 0xff);
            REQUIRE(data[1] == 2);
            REQUIRE(data[2] == 3);
            REQUIRE(data[3] == 0);
            REQUIRE(data[4] == (0xff ^ 2 ^ 3));
        }

        THEN("it can be deserialized")
        {

            d.PushData(data);
            auto v = d.Deserialize();

            REQUIRE(std::holds_alternative<EventType>(v));
            REQUIRE(std::get<EventType>(v) == input_event);

            AND_THEN("no more events are deserialized")
            {
                auto v2 = d.Deserialize();
                REQUIRE_FALSE(std::holds_alternative<EventType>(v2));
                REQUIRE_FALSE(std::holds_alternative<hal::RawGpsData>(v2));
            }
        }

        AND_WHEN("the checksum is incorrect")
        {
            data[data.size() - 1]++;

            d.PushData(data);
            auto v = d.Deserialize();

            THEN("it is dropped")
            {
                REQUIRE_FALSE(std::holds_alternative<EventType>(v));
            }
        }

        AND_WHEN("the length is incorrect")
        {
            data[1]++;
            d.PushData(data);
            auto v = d.Deserialize();

            THEN("it is dropped")
            {
                REQUIRE_FALSE(std::holds_alternative<EventType>(v));
            }
        }

        AND_WHEN("the start code is incorrect")
        {
            data[0]++;
            d.PushData(data);
            auto v = d.Deserialize();

            THEN("it is dropped")
            {
                REQUIRE_FALSE(std::holds_alternative<EventType>(v));
            }
        }

        AND_WHEN("additional data is added before and after")
        {
            d.PushData(std::array {0x01_u8, 0x02_u8});
            d.PushData(data);
            auto v = d.Deserialize();
            d.PushData(std::array {0x01_u8, 0x02_u8});

            THEN("the event is deserialized")
            {
                REQUIRE(std::holds_alternative<EventType>(v));
            }
        }
    }

    WHEN("an gps event is serialized")
    {
        auto gps_pos = GpsPosition {59.1f, 18.2f};
        auto heading = 90.0f;
        auto speed = 13.0f;

        hal::RawGpsData gps_data;
        gps_data.position = gps_pos;
        gps_data.heading = heading;
        gps_data.speed = speed;

        THEN("it can be deserialized")
        {
            auto data = Serialize(gps_data);

            d.PushData(data);
            auto v = d.Deserialize();

            REQUIRE(std::holds_alternative<hal::RawGpsData>(v));
            auto ev = std::get<hal::RawGpsData>(v);
            REQUIRE(ev.position.has_value());
            REQUIRE(ev.heading.has_value());
            REQUIRE(ev.speed.has_value());
            REQUIRE(*ev.position == gps_pos);
            REQUIRE(*ev.heading == heading);
            REQUIRE(*ev.speed == speed);
        }

        AND_THEN("partial events are handled")
        {
            gps_data.heading = std::nullopt;

            auto data = Serialize(gps_data);

            d.PushData(data);
            auto v = d.Deserialize();

            REQUIRE(std::holds_alternative<hal::RawGpsData>(v));
            auto ev = std::get<hal::RawGpsData>(v);
            REQUIRE(ev.position.has_value());
            REQUIRE_FALSE(ev.heading.has_value());
            REQUIRE(ev.speed.has_value());
        }
    }


    WHEN("a string of events are sent")
    {
        auto i0 = EventType::kLeft;
        auto i1 = EventType::kButtonDown;
        hal::RawGpsData g0 {.position = std::nullopt, .heading = std::nullopt, .speed = 13.0f};

        std::vector<uint8_t> all_data;
        auto gps_data = Serialize(g0);
        auto i0_data = Serialize(i0);
        auto i1_data = Serialize(i1);

        std::ranges::copy(i0_data, std::back_inserter(all_data));
        std::ranges::copy(gps_data, std::back_inserter(all_data));
        std::ranges::copy(i1_data, std::back_inserter(all_data));

        THEN("all are handled, with input events prioritized")
        {
            d.PushData(all_data);
            auto v0 = d.Deserialize();
            auto v1 = d.Deserialize();
            auto v2 = d.Deserialize();

            REQUIRE(std::holds_alternative<EventType>(v0));
            REQUIRE(std::holds_alternative<EventType>(v1));
            REQUIRE(std::holds_alternative<hal::RawGpsData>(v2));

            REQUIRE(std::get<EventType>(v0) == i0);
            REQUIRE(std::get<EventType>(v1) == i1);
            REQUIRE(std::get<hal::RawGpsData>(v2).position == std::nullopt);
            REQUIRE(std::get<hal::RawGpsData>(v2).heading == std::nullopt);
            REQUIRE(std::get<hal::RawGpsData>(v2).speed.has_value());
        }
    }
}
