// Native atomic configuration replacement; portable store owns serialization.
#pragma once
#include <string>

namespace mag {
bool replace_config_file(const std::string& temporary, const std::string& target,
                         std::string& error);
}
