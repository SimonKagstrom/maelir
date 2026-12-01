#pragma once

#include "tile.hh"

#include <cstdint>

enum class ColorMode : uint8_t
{
    kColor,
    kBlackWhite,
    kBlackRed,

    kValueCount,
};
