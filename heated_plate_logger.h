#pragma once

#include "heated_plate.h"

#include <string>
#include <string_view>

class HeatedPlateLogger
{
  public:
    [[nodiscard]] static bool write_csv(const std::string &path, std::string_view implementation,
                                        const HeatedPlate::Result &result);
};
